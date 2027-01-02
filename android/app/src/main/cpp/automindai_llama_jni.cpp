#include <jni.h>
#include <llama.h>
#if defined(__ANDROID__)
#include <android/log.h>
#define LOG_TAG "AutoMindAI-Llama"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#else
#include <cstdio>
#define LOGE(...) do { std::fprintf(stderr, "AutoMindAI-Llama: "); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
#endif
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <mutex>
#include <limits>
#include <exception>
#include <memory>
#include <fstream>
#include <string>
#include <vector>

namespace {
std::mutex g_mutex;
llama_model * g_model = nullptr;
llama_context * g_context = nullptr;
llama_adapter_lora * g_adapter = nullptr;
uint32_t g_context_size = 0;
bool g_backend_initialized = false;

void unload_adapter_locked() {
    if (!g_adapter) return;
    if (g_context) {
        const int32_t result = llama_rm_adapter_lora(g_context, g_adapter);
        if (result != 0) {
            LOGE("Could not detach active LoRA adapter cleanly: %d", result);
        }
    }
    llama_adapter_lora_free(g_adapter);
    g_adapter = nullptr;
}

void unload_locked() {
    unload_adapter_locked();
    if (g_context) { llama_free(g_context); g_context = nullptr; }
    if (g_model) { llama_model_free(g_model); g_model = nullptr; }
    g_context_size = 0;
}

void append_utf8(std::string & out, uint32_t cp) {
    if (cp <= 0x7F) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

struct JavaCharsGuard {
    JNIEnv * env;
    jstring value;
    const jchar * chars;
    ~JavaCharsGuard() {
        if (chars) env->ReleaseStringChars(value, chars);
    }
};

std::string from_java(JNIEnv * env, jstring value) {
    if (!value) return {};
    const jsize length = env->GetStringLength(value);
    const jchar * chars = env->GetStringChars(value, nullptr);
    if (!chars) return {};
    JavaCharsGuard chars_guard{env, value, chars};
    std::string result;
    result.reserve(static_cast<size_t>(length) * 3);
    for (jsize i = 0; i < length; ++i) {
        uint32_t cp = chars[i];
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < length) {
                const uint32_t low = chars[i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                } else {
                    cp = 0xFFFD;
                }
            } else {
                // A trailing high surrogate is malformed UTF-16 as well.
                cp = 0xFFFD;
            }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        append_utf8(result, cp);
    }
    return result;
}

jstring to_java(JNIEnv * env, const std::string & value) {
    std::vector<jchar> utf16;
    utf16.reserve(value.size());
    for (size_t i = 0; i < value.size();) {
        const size_t start = i;
        const uint8_t lead = static_cast<uint8_t>(value[i++]);
        uint32_t cp = 0xFFFD;
        size_t extra = 0;
        uint32_t minimum = 0;
        if (lead < 0x80) cp = lead;
        else if ((lead & 0xE0) == 0xC0) { cp = lead & 0x1F; extra = 1; minimum = 0x80; }
        else if ((lead & 0xF0) == 0xE0) { cp = lead & 0x0F; extra = 2; minimum = 0x800; }
        else if ((lead & 0xF8) == 0xF0) { cp = lead & 0x07; extra = 3; minimum = 0x10000; }
        else { utf16.push_back(static_cast<jchar>(0xFFFD)); continue; }

        bool valid = i + extra <= value.size();
        size_t consumed = 0;
        while (valid && consumed < extra) {
            const uint8_t next = static_cast<uint8_t>(value[i + consumed]);
            if ((next & 0xC0) != 0x80) { valid = false; break; }
            cp = (cp << 6) | (next & 0x3F);
            ++consumed;
        }
        if (valid) i += extra;
        if (!valid || (extra != 0 && cp < minimum) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            i = start + 1 + (valid ? extra : consumed);
            utf16.push_back(static_cast<jchar>(0xFFFD));
            continue;
        }
        if (cp <= 0xFFFF) utf16.push_back(static_cast<jchar>(cp));
        else {
            cp -= 0x10000;
            utf16.push_back(static_cast<jchar>(0xD800 + (cp >> 10)));
            utf16.push_back(static_cast<jchar>(0xDC00 + (cp & 0x3FF)));
        }
    }
    if (utf16.size() > static_cast<size_t>(std::numeric_limits<jsize>::max())) return nullptr;
    // JNI requires a valid pointer even for implementations that do not
    // tolerate a null vector::data() when the requested length is zero.
    if (utf16.empty()) return env->NewStringUTF("");
    return env->NewString(utf16.data(), static_cast<jsize>(utf16.size()));
}

// Defense in depth: user input must never inject ChatML turn delimiters.
void strip_chat_markers(std::string & text) {
    for (bool changed = true; changed;) {
        changed = false;
        for (const char * marker : {"<|im_start|>", "<|im_end|>"}) {
            const std::string token(marker);
            const auto position = text.find(token);
            if (position != std::string::npos) {
                text.erase(position, token.size());
                changed = true;
                break;
            }
        }
    }
}

bool token_piece(const llama_vocab * vocab, llama_token token, std::string & out) {
    char small[128];
    int32_t n = llama_token_to_piece(vocab, token, small, sizeof(small), 0, true);
    if (n >= 0) {
        out.append(small, static_cast<size_t>(n));
        return true;
    }
    if (n == std::numeric_limits<int32_t>::min()) return false;
    const size_t required = static_cast<size_t>(-n);
    // A single token piece should be small; reject corrupt or hostile sizes.
    if (required == 0 || required > 1024 * 1024) return false;
    std::vector<char> large(required);
    n = llama_token_to_piece(vocab, token, large.data(),
                             static_cast<int32_t>(large.size()), 0, true);
    if (n < 0) return false;
    out.append(large.data(), static_cast<size_t>(n));
    return true;
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeVersion(JNIEnv * env, jobject) {
    return env->NewStringUTF(llama_print_system_info());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeLoadModel(
    JNIEnv * env, jobject, jstring model_path, jint threads, jint context_size) {
    try {
    const std::string path = from_java(env, model_path);
    if (path.empty() || threads < 1 || threads > 8 ||
        context_size < 256 || context_size > 4096) return JNI_FALSE;

    // Defense in depth: JNI must reject arbitrary files even if a future
    // Kotlin caller bypasses the normal GGUF policy checks.
    {
        std::ifstream model_file(path, std::ios::binary);
        char magic[4] = {};
        if (!model_file.read(magic, sizeof(magic)) ||
            magic[0] != 'G' || magic[1] != 'G' ||
            magic[2] != 'U' || magic[3] != 'F') {
            LOGE("Rejected model with an invalid GGUF header");
            return JNI_FALSE;
        }
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    unload_locked();
    if (!g_backend_initialized) {
        llama_backend_init();
        g_backend_initialized = true;
    }

    auto model_params = llama_model_default_params();
    model_params.n_gpu_layers = 0; // CPU-only until Android accelerator is validated.
    g_model = llama_model_load_from_file(path.c_str(), model_params);
    if (!g_model) {
        LOGE("Failed to load GGUF model: %s", path.c_str());
        return JNI_FALSE;
    }

    auto context_params = llama_context_default_params();
    context_params.n_ctx = static_cast<uint32_t>(context_size);
    context_params.n_batch = static_cast<uint32_t>(context_size);
    context_params.n_threads = threads;
    context_params.n_threads_batch = threads;
    g_context = llama_init_from_model(g_model, context_params);
    if (!g_context) {
        LOGE("Failed to create llama context");
        unload_locked();
        return JNI_FALSE;
    }
    g_context_size = static_cast<uint32_t>(context_size);
    return JNI_TRUE;

    } catch (const std::exception & e) {
        LOGE("nativeLoadModel failed: %s", e.what());
        try {
            std::lock_guard<std::mutex> lock(g_mutex);
            unload_locked();
        } catch (...) {
            LOGE("nativeLoadModel cleanup failed");
        }
        return JNI_FALSE;
    } catch (...) {
        LOGE("nativeLoadModel failed with an unknown native exception");
        try {
            std::lock_guard<std::mutex> lock(g_mutex);
            unload_locked();
        } catch (...) {
            LOGE("nativeLoadModel cleanup failed");
        }
        return JNI_FALSE;
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeLoadAdapter(
    JNIEnv * env, jobject, jstring adapter_path, jfloat scale) {
    try {
        const std::string path = from_java(env, adapter_path);
        if (path.empty() || !std::isfinite(scale) || scale < 0.0f || scale > 2.0f) {
            return JNI_FALSE;
        }

        // Accept only a GGUF container. The Kotlin installer additionally checks
        // the pinned SHA-256, exact byte count and supported base-model identity.
        {
            std::ifstream adapter_file(path, std::ios::binary | std::ios::ate);
            if (!adapter_file.is_open()) return JNI_FALSE;
            const std::streamoff size = adapter_file.tellg();
            if (size < 4 || size > static_cast<std::streamoff>(1024LL * 1024LL * 1024LL)) {
                LOGE("Rejected LoRA adapter with an unsupported file size");
                return JNI_FALSE;
            }
            adapter_file.seekg(0, std::ios::beg);
            char magic[4] = {};
            if (!adapter_file.read(magic, sizeof(magic)) ||
                magic[0] != 'G' || magic[1] != 'G' ||
                magic[2] != 'U' || magic[3] != 'F') {
                LOGE("Rejected LoRA adapter with an invalid GGUF header");
                return JNI_FALSE;
            }
        }

        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_model || !g_context) {
            LOGE("Cannot apply LoRA adapter before a base model is loaded");
            return JNI_FALSE;
        }

        llama_adapter_lora * candidate = llama_adapter_lora_init(g_model, path.c_str());
        if (!candidate) {
            LOGE("Failed to load GGUF LoRA adapter: %s", path.c_str());
            return JNI_FALSE;
        }

        const int32_t attach_result = llama_set_adapter_lora(g_context, candidate, scale);
        if (attach_result != 0) {
            LOGE("Failed to attach GGUF LoRA adapter: %d", attach_result);
            llama_adapter_lora_free(candidate);
            return JNI_FALSE;
        }

        // Attach the candidate before detaching the previous adapter. If the
        // old adapter cannot be removed, remove the candidate and keep the old
        // adapter active; never leave the context in an ambiguous mixed state.
        if (g_adapter) {
            const int32_t detach_result = llama_rm_adapter_lora(g_context, g_adapter);
            if (detach_result != 0) {
                LOGE("Could not replace the previous LoRA adapter: %d", detach_result);
                llama_rm_adapter_lora(g_context, candidate);
                llama_adapter_lora_free(candidate);
                return JNI_FALSE;
            }
            llama_adapter_lora_free(g_adapter);
        }
        g_adapter = candidate;
        return JNI_TRUE;
    } catch (const std::exception & e) {
        LOGE("nativeLoadAdapter failed: %s", e.what());
        return JNI_FALSE;
    } catch (...) {
        LOGE("nativeLoadAdapter failed with an unknown native exception");
        return JNI_FALSE;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeUnloadAdapter(JNIEnv *, jobject) {
    try {
        std::lock_guard<std::mutex> lock(g_mutex);
        unload_adapter_locked();
    } catch (const std::exception & e) {
        LOGE("nativeUnloadAdapter failed: %s", e.what());
    } catch (...) {
        LOGE("nativeUnloadAdapter failed with an unknown native exception");
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeGenerate(
    JNIEnv * env, jobject, jstring prompt_value, jint max_tokens) {
    try {
    std::string user_text = from_java(env, prompt_value);
    if (user_text.empty() || user_text.size() > 32768 || max_tokens < 1 || max_tokens > 256) {
        return nullptr;
    }
    strip_chat_markers(user_text);
    if (user_text.empty()) return nullptr;

    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_model || !g_context || g_context_size == 0) return nullptr;

    // Qwen3's official GGUF template is Jinja. llama_chat_apply_template()
    // in the pinned C API only supports its legacy built-in templates (not
    // arbitrary Jinja), so render the verified system/user/generation subset
    // used by this single-turn JNI interface. Tool routing is not exposed here.
    const std::string system_text =
        "Ты — AutoMindAI, русскоязычный универсальный ИИ-помощник с углублённой специализацией "
        "по автомобильной диагностике, ремонту двигателей, автоэлектрике и ECU. "
        "Помогай и по другим темам. Для автомобильных задач отделяй подтверждённые измерения, "
        "коды и факты от гипотез; предлагай безопасные пошаговые проверки и не утверждай, "
        "что проверка выполнена без результатов. Не выдумывай факты.";
    const std::string prompt =
        "<|im_start|>system\n" + system_text + "<|im_end|>\n" +
        "<|im_start|>user\n" + user_text + "<|im_end|>\n" +
        "<|im_start|>assistant\n";

    const llama_vocab * vocab = llama_model_get_vocab(g_model);
    const int32_t prompt_bytes = static_cast<int32_t>(prompt.size());
    const int32_t tokenize_result = llama_tokenize(
        vocab, prompt.c_str(), prompt_bytes, nullptr, 0, true, true);
    if (tokenize_result == std::numeric_limits<int32_t>::min()) {
        LOGE("Prompt tokenization returned an invalid required-size value");
        return nullptr;
    }
    const int32_t needed = -tokenize_result;
    if (needed <= 0 || static_cast<uint32_t>(needed) + static_cast<uint32_t>(max_tokens) >
                           g_context_size) {
        LOGE("Prompt and generation budget exceed context window");
        return nullptr;
    }

    std::vector<llama_token> prompt_tokens(static_cast<size_t>(needed));
    const int32_t tokenized = llama_tokenize(vocab, prompt.c_str(), prompt_bytes,
        prompt_tokens.data(), static_cast<int32_t>(prompt_tokens.size()), true, true);
    if (tokenized < 0 || tokenized != needed) {
        LOGE("Prompt tokenization failed");
        return nullptr;
    }

    llama_kv_self_clear(g_context);
    llama_batch batch = llama_batch_init(needed, 0, 1);
    if (!batch.token || !batch.pos || !batch.n_seq_id || !batch.seq_id || !batch.logits) {
        llama_batch_free(batch);
        return nullptr;
    }
    struct BatchGuard {
        llama_batch value;
        ~BatchGuard() { llama_batch_free(value); }
    } batch_guard{batch};
    std::unique_ptr<llama_sampler, decltype(&llama_sampler_free)> sampler(
        llama_sampler_chain_init(llama_sampler_chain_default_params()), &llama_sampler_free);
    if (!sampler) return nullptr;
    llama_sampler * greedy = llama_sampler_init_greedy();
    if (!greedy) return nullptr;
    llama_sampler_chain_add(sampler.get(), greedy);

    for (int32_t i = 0; i < needed; ++i) {
        batch.token[i] = prompt_tokens[static_cast<size_t>(i)];
        batch.pos[i] = i;
        batch.n_seq_id[i] = 1;
        batch.seq_id[i][0] = 0;
        batch.logits[i] = (i == needed - 1) ? 1 : 0;
    }
    batch.n_tokens = needed;

    std::string output;
    int32_t position = needed;
    if (llama_decode(g_context, batch) != 0) {
        LOGE("llama_decode prompt failed");
        return nullptr;
    }
    for (int32_t generated = 0; generated < max_tokens; ++generated) {
        const llama_token token = llama_sampler_sample(sampler.get(), g_context, -1);
        if (llama_vocab_is_eog(vocab, token)) break;
        llama_sampler_accept(sampler.get(), token);
        if (!token_piece(vocab, token, output)) {
            LOGE("Failed to convert generated token to UTF-8 piece");
            return nullptr;
        }
        if (generated + 1 >= max_tokens) break;

        batch.n_tokens = 1;
        batch.token[0] = token;
        batch.pos[0] = position++;
        batch.n_seq_id[0] = 1;
        batch.seq_id[0][0] = 0;
        batch.logits[0] = 1;
        if (llama_decode(g_context, batch) != 0) {
            LOGE("llama_decode generation step failed");
            return nullptr;
        }
    }
    return to_java(env, output);

    } catch (const std::exception & e) {
        LOGE("nativeGenerate failed: %s", e.what());
        return nullptr;
    } catch (...) {
        LOGE("nativeGenerate failed with an unknown native exception");
        return nullptr;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeUnloadModel(JNIEnv *, jobject) {
    try {
        std::lock_guard<std::mutex> lock(g_mutex);
        unload_locked();
    } catch (const std::exception & e) {
        LOGE("nativeUnloadModel failed: %s", e.what());
    } catch (...) {
        LOGE("nativeUnloadModel failed with an unknown native exception");
    }
}

#include <jni.h>
#include <android/log.h>
#include <llama.h>
#include <memory>
#include <mutex>
#include <string>

#define LOG_TAG "AutoMindAI-Llama"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
std::mutex g_mutex;
llama_model * g_model = nullptr;
llama_context * g_context = nullptr;
bool g_backend_initialized = false;

void unload_locked() {
    if (g_context) { llama_free(g_context); g_context = nullptr; }
    if (g_model) { llama_model_free(g_model); g_model = nullptr; }
}

std::string from_java(JNIEnv * env, jstring value) {
    if (!value) return {};
    const char * chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeVersion(JNIEnv * env, jobject) {
    return env->NewStringUTF(llama_version());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeLoadModel(
    JNIEnv * env, jobject, jstring model_path, jint threads, jint context_size) {
    const std::string path = from_java(env, model_path);
    if (path.empty() || threads < 1 || threads > 8 ||
        context_size < 256 || context_size > 4096) return JNI_FALSE;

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
    context_params.n_threads = threads;
    context_params.n_threads_batch = threads;
    g_context = llama_init_from_model(g_model, context_params);
    if (!g_context) {
        LOGE("Failed to create llama context");
        unload_locked();
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_automindai_ai_EmbeddedLlamaRuntime_nativeUnloadModel(JNIEnv *, jobject) {
    std::lock_guard<std::mutex> lock(g_mutex);
    unload_locked();
}

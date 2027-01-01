#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <chrono>

#if !defined(_WIN32)
#include <unistd.h>
extern char** environ;
#endif

// Deterministic test-only executable. It never invokes a shell.
// All filesystem operations are constrained by the parent sandbox policy.
int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "sleep") == 0) {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "disk") == 0) {
        std::FILE* output = std::fopen("disk-budget-probe.bin", "wb");
        if (output == nullptr) return 5;
        std::array<char, 4096> block{};
        std::size_t remaining = 512U * 1024U;
        while (remaining > 0) {
            const std::size_t amount = std::min(remaining, block.size());
            if (std::fwrite(block.data(), 1, amount, output) != amount) {
                std::fclose(output);
                return 6;
            }
            remaining -= amount;
        }
        return std::fclose(output) == 0 ? 0 : 7;
    }
    if (argc == 2 && std::strcmp(argv[1], "flood") == 0) {
        std::array<char, 4096> block{};
        for (int index = 0; index < 64; ++index) {
            if (std::fwrite(block.data(), 1, block.size(), stdout) != block.size()) return 8;
        }
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "false") == 0) return 1;
    if (argc == 3 && std::strcmp(argv[1], "touch") == 0) {
        std::FILE* output = std::fopen(argv[2], "wb");
        if (output == nullptr) return 9;
        return std::fclose(output) == 0 ? 0 : 10;
    }
    if (argc == 3 && std::strcmp(argv[1], "read") == 0) {
        std::FILE* input = std::fopen(argv[2], "rb");
        if (input == nullptr) return 11;
        std::array<char, 256> buffer{};
        const std::size_t count = std::fread(buffer.data(), 1, buffer.size(), input);
        const bool read_failed = std::ferror(input) != 0;
        const bool close_failed = std::fclose(input) != 0;
        if (read_failed || close_failed || count == 0) return 12;
        return std::fwrite(buffer.data(), 1, count, stdout) == count ? 0 : 13;
    }
    if (argc == 2 && std::strcmp(argv[1], "env") == 0) {
#if defined(_WIN32)
        const char* const value = std::getenv("SAFE_VALUE");
        if (value == nullptr) return 4;
        std::fputs("SAFE_VALUE=", stdout);
        std::fputs(value, stdout);
        std::fputc('\n', stdout);
#else
        for (char** entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
            std::fputs(*entry, stdout);
            std::fputc('\n', stdout);
        }
#endif
        return std::ferror(stdout) == 0 ? 0 : 14;
    }
#if !defined(_WIN32)
    if (argc == 3 && std::strcmp(argv[1], "exec-unlisted") == 0) {
        char* const arguments[] = {argv[2], nullptr};
        char* const environment[] = {nullptr};
        ::execve(argv[2], arguments, environment);
        return 15;
    }
#endif
    if (argc == 1) {
        // This helper copy is deliberately not in the executor allowlist. If
        // Landlock incorrectly permits its execution, it leaves a marker in
        // the writable workspace so the parent test can detect the violation.
        std::FILE* output = std::fopen("unlisted-child-ran.txt", "wb");
        if (output == nullptr) return 17;
        return std::fclose(output) == 0 ? 0 : 18;
    }
    if (argc == 3 && std::strcmp(argv[1], "printf") == 0) {
        const std::size_t length = std::strlen(argv[2]);
        return std::fwrite(argv[2], 1, length, stdout) == length ? 0 : 16;
    }
    return 2;
}

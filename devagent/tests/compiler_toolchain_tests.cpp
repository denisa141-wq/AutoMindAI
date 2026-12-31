#include "automindai/compiler_toolchain.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>

namespace {

void verify_gcc_driver_helpers_are_resolved_without_version_assumptions() {
    std::string error;
    const auto toolchain = automindai::discover_gnu_cpp_toolchain("/usr/bin/g++", error);
    if (!toolchain) {
        std::cout << "SKIP: GNU C++ compiler is unavailable: " << error << '\n';
        return;
    }

    assert(toolchain->compiler.is_absolute());
    assert(std::filesystem::is_regular_file(toolchain->compiler));
    assert(toolchain->helper_executables.size() == 4);

    std::set<std::filesystem::path> unique;
    for (const auto& helper : toolchain->helper_executables) {
        assert(helper.is_absolute());
        assert(std::filesystem::is_regular_file(helper));
        assert(helper.string().rfind("/usr/", 0U) == 0U);
        unique.insert(helper);
    }
    assert(unique.size() == toolchain->helper_executables.size());
}

void verify_invalid_compiler_fails_with_a_reason() {
    std::string error;
    const auto toolchain = automindai::discover_gnu_cpp_toolchain(
        "/definitely/not/a/real/compiler", error);
    assert(!toolchain.has_value());
    assert(!error.empty());
}

} // namespace

int main() {
    verify_invalid_compiler_fails_with_a_reason();
    verify_gcc_driver_helpers_are_resolved_without_version_assumptions();
    return 0;
}

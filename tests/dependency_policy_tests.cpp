#include "installer/dependency_policy.hpp"

#include <cassert>
#include <string>

using namespace automind::installer;

namespace {

Candidate candidate() {
    Candidate value;
    value.id = "onnxruntime";
    value.version = "1.22.0";
    value.artifact_url = "https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/package.zip";
    value.sha256 = std::string(64, 'a');
    value.allowed_hosts = {"github.com"};
    value.platforms = {Platform::Windows, Platform::Linux};
    value.architectures = {"x86_64", "aarch64"};
    value.minimum_ram_mb = 2048;
    value.minimum_free_disk_mb = 1024;
    value.feature_enabled = true;
    value.digest_verified = true;
    return value;
}

Environment environment() {
    Environment value;
    value.platform = Platform::Windows;
    value.architecture = "AMD64";
    value.available_ram_mb = 8192;
    value.memory_known = true;
    value.free_disk_mb = 4096;
    value.disk_known = true;
    return value;
}

} // namespace

int main() {
    auto package = candidate();
    auto machine = environment();

    assert(evaluate_dependency(package, machine).decision == Decision::Install);

    auto disabled = package;
    disabled.feature_enabled = false;
    assert(evaluate_dependency(disabled, machine).decision == Decision::SkipFeatureDisabled);

    auto bad_host = package;
    bad_host.artifact_url = "https://evil.invalid/package.zip";
    assert(evaluate_dependency(bad_host, machine).decision == Decision::RejectUnverifiedArtifact);

    auto bad_digest = package;
    bad_digest.digest_verified = false;
    assert(evaluate_dependency(bad_digest, machine).decision == Decision::RejectUnverifiedArtifact);

    auto unsigned_package = package;
    unsigned_package.signature_required = true;
    assert(evaluate_dependency(unsigned_package, machine).decision == Decision::RejectUnverifiedArtifact);

    auto prerelease = package;
    prerelease.prerelease = true;
    assert(evaluate_dependency(prerelease, machine).decision == Decision::RejectPrerelease);

    auto unsupported_platform = machine;
    unsupported_platform.platform = Platform::MacOS;
    assert(evaluate_dependency(package, unsupported_platform).decision == Decision::SkipUnsupportedPlatform);

    auto unsupported_arch = machine;
    unsupported_arch.architecture = "riscv64";
    assert(evaluate_dependency(package, unsupported_arch).decision == Decision::SkipUnsupportedArchitecture);

    auto unknown_memory = machine;
    unknown_memory.memory_known = false;
    assert(evaluate_dependency(package, unknown_memory).decision == Decision::RejectInsufficientMemory);

    auto low_disk = machine;
    low_disk.free_disk_mb = 512;
    assert(evaluate_dependency(package, low_disk).decision == Decision::RejectInsufficientDisk);

    InstalledComponent installed{true, "1.21.0", true};
    assert(evaluate_dependency(package, machine, installed).decision == Decision::Update);

    installed.version = "1.22.0";
    assert(evaluate_dependency(package, machine, installed).decision == Decision::Keep);

    installed.version = "1.23.0";
    assert(evaluate_dependency(package, machine, installed).decision == Decision::KeepNewerInstalled);

    installed.version = "unknown";
    assert(evaluate_dependency(package, machine, installed).decision == Decision::ManualReview);

    installed = InstalledComponent{true, "1.0.0", false};
    assert(evaluate_dependency(package, machine, installed).decision == Decision::KeepUserManaged);

    auto malformed = package;
    malformed.artifact_url = "https://user:pass@github.com/package.zip";
    assert(evaluate_dependency(malformed, machine).decision == Decision::RejectUnverifiedArtifact);

    // Reject malformed DNS authorities even when a permissive allowlist
    // accidentally contains the same malformed host string.
    for (const std::string url : {
             "https://-github.com/package.zip",
             "https://github-.com/package.zip",
             "https://github..com/package.zip",
             "https://github.com./package.zip",
             "https://github_com/package.zip",
             "https://github.com\\\\evil/package.zip",
             "https://github.com:444/package.zip",
             "https://github.com:443:443/package.zip",
             "https://github.com /package.zip",
             "https://.github.com/package.zip"}) {
        auto malformed_host = package;
        malformed_host.artifact_url = url;
        malformed_host.allowed_hosts = {url.substr(8, url.find('/', 8) - 8)};
        assert(evaluate_dependency(malformed_host, machine).decision ==
               Decision::RejectUnverifiedArtifact);
    }

    auto standard_https_port = package;
    standard_https_port.artifact_url =
        "https://github.com:443/microsoft/onnxruntime/package.zip";
    assert(evaluate_dependency(standard_https_port, machine).decision == Decision::Install);

    auto non_semver = package;
    non_semver.version = "1.22";
    assert(evaluate_dependency(non_semver, machine).decision == Decision::RejectInvalidCandidate);

    return 0;
}

#include "ai/diagnostics_agent.hpp"

#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void decodes_multiple_standard_codes() {
    auto agent = automind::ai::create_diagnostics_agent();
    const auto result = agent->execute({"dtc-1", "decode-dtc: 0301  P0100"});
    CHECK(result.success);
    CHECK(result.output.find("P0301") != std::string::npos);
    CHECK(result.output.find("P0100") != std::string::npos);
}

void rejects_ambiguous_or_malformed_input() {
    auto agent = automind::ai::create_diagnostics_agent();
    CHECK(!agent->execute({"dtc-2", "decode-dtc: 301"}).success);
    CHECK(!agent->execute({"dtc-3", "decode-dtc: 03XZ"}).success);
    CHECK(!agent->execute({"dtc-4", "read ECU and clear codes"}).success);
    CHECK(!agent->execute({"dtc-5", "decode-dtc:"}).success);
}

void treats_padding_as_no_code() {
    auto agent = automind::ai::create_diagnostics_agent();
    const auto result = agent->execute({"dtc-6", "decode-dtc: 0000"});
    CHECK(result.success);
    CHECK(result.output.find("No diagnostic trouble codes") != std::string::npos);
}
}

int main() {
    decodes_multiple_standard_codes();
    rejects_ambiguous_or_malformed_input();
    treats_padding_as_no_code();
    if (failures != 0) return 1;
    std::cout << "All diagnostics agent tests passed\n";
    return 0;
}

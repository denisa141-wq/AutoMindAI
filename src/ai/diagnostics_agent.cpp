#include "ai/diagnostics_agent.hpp"

#include "diagnostics/obd2.hpp"

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace automind::ai {
namespace {

class DiagnosticsAgent final : public IAgent {
public:
    AgentRole role() const noexcept override { return AgentRole::Diagnostics; }

    AgentResult execute(const AgentTask& task) override {
        constexpr std::string_view marker = "decode-dtc:";
        const auto marker_position = task.description.find(marker);
        if (marker_position == std::string::npos) {
            return {false, {}, "Diagnostics agent currently supports only explicit decode-dtc: requests"};
        }

        std::string_view input(task.description);
        input.remove_prefix(marker_position + marker.size());
        std::vector<std::uint8_t> bytes;
        std::string token;

        const auto flush_token = [&]() -> bool {
            if (token.empty()) return true;
            if (token.size() != 4) return false;
            unsigned value = 0;
            for (const unsigned char ch : token) {
                unsigned digit = 0;
                if (ch >= '0' && ch <= '9') digit = ch - '0';
                else if (ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10U;
                else if (ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10U;
                else return false;
                value = value * 16U + digit;
            }
            bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
            bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
            token.clear();
            return true;
        };

        for (const unsigned char ch : input) {
            if (std::isxdigit(ch)) {
                token.push_back(static_cast<char>(ch));
                if (token.size() > 4) {
                    return {false, {}, "Each raw DTC must contain exactly four hexadecimal digits"};
                }
            } else if (std::isspace(ch) || ch == ',' || ch == ';') {
                if (!flush_token()) {
                    return {false, {}, "Invalid raw DTC list; use four hexadecimal digits per code"};
                }
            } else {
                return {false, {}, "Unexpected character in raw DTC list"};
            }
        }
        if (!flush_token()) {
            return {false, {}, "Invalid raw DTC list; use four hexadecimal digits per code"};
        }
        if (bytes.empty()) return {false, {}, "No raw DTC values were supplied"};
        if (bytes.size() > 128U) return {false, {}, "DTC request exceeds the 64-code safety limit"};

        const auto decoded = diagnostics::decode_dtc_payload(bytes);
        if (!decoded) return {false, {}, decoded.error().message};
        if (decoded.value().empty()) return {true, "No diagnostic trouble codes found in supplied payload.", {}};

        std::string output = "Decoded standard OBD-II DTCs (local decode only):";
        for (const auto& dtc : decoded.value()) {
            output += "\n- ";
            output += dtc.code;
        }
        return {true, std::move(output), {}};
    }
};

} // namespace

std::shared_ptr<IAgent> create_diagnostics_agent() {
    return std::make_shared<DiagnosticsAgent>();
}

} // namespace automind::ai

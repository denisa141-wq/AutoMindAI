#include "ai/agent_orchestrator.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <mutex>
#include <utility>

namespace automind::ai {
namespace {

std::string utf8_case_fold(std::string_view value) {
    std::string result;
    result.reserve(value.size());

    for (std::size_t i = 0; i < value.size();) {
        const auto first = static_cast<unsigned char>(value[i]);
        std::uint32_t codepoint = 0;
        std::uint32_t minimum = 0;
        std::size_t length = 0;

        if (first < 0x80) {
            codepoint = first;
            length = 1;
        } else if ((first & 0xE0) == 0xC0) {
            codepoint = first & 0x1F;
            minimum = 0x80;
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            codepoint = first & 0x0F;
            minimum = 0x800;
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            codepoint = first & 0x07;
            minimum = 0x10000;
            length = 4;
        } else {
            result.push_back(value[i++]);
            continue;
        }

        if (i + length > value.size()) {
            result.push_back(value[i++]);
            continue;
        }

        bool valid = true;
        for (std::size_t j = 1; j < length; ++j) {
            const auto next = static_cast<unsigned char>(value[i + j]);
            if ((next & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            codepoint = (codepoint << 6) | (next & 0x3F);
        }

        if (!valid || (length > 1 &&
            (codepoint < minimum || codepoint > 0x10FFFF ||
             (codepoint >= 0xD800 && codepoint <= 0xDFFF)))) {
            result.push_back(value[i++]);
            continue;
        }

        if (codepoint >= 'A' && codepoint <= 'Z') {
            codepoint += 0x20;
        } else if (codepoint >= 0x0410 && codepoint <= 0x042F) {
            codepoint += 0x20;
        } else if (codepoint == 0x0401) {
            codepoint = 0x0451;
        }

        if (codepoint <= 0x7F) {
            result.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7FF) {
            result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint <= 0xFFFF) {
            result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
        i += length;
    }

    return result;
}

bool contains_any(const std::string& text,
                  std::initializer_list<std::string_view> words) {
    return std::any_of(words.begin(), words.end(),
        [&text](std::string_view word) { return text.find(word) != std::string::npos; });
}

} // namespace

std::string_view agent_role_name(AgentRole role) noexcept {
    switch (role) {
    case AgentRole::Coordinator: return "coordinator";
    case AgentRole::Diagnostics: return "diagnostics";
    case AgentRole::EcuFlashEeprom: return "ecu_flash_eeprom";
    case AgentRole::WinolsDamosA2l: return "winols_damos_a2l";
    case AgentRole::CppDeveloper: return "cpp_developer";
    case AgentRole::ResearchLearning: return "research_learning";
    case AgentRole::QaSecurity: return "qa_security";
    case AgentRole::AvatarVoice: return "avatar_voice";
    }
    return "unknown";
}

bool AgentRegistry::add(std::shared_ptr<IAgent> agent) {
    if (!agent) return false;
    const AgentRole role = agent->role();
    std::unique_lock lock(mutex_);
    return agents_.emplace(role, std::move(agent)).second;
}

std::shared_ptr<IAgent> AgentRegistry::find(AgentRole role) const {
    std::shared_lock lock(mutex_);
    const auto it = agents_.find(role);
    return it == agents_.end() ? nullptr : it->second;
}

std::size_t AgentRegistry::size() const {
    std::shared_lock lock(mutex_);
    return agents_.size();
}

AgentOrchestrator::AgentOrchestrator(std::shared_ptr<AgentRegistry> registry)
    : registry_(std::move(registry)) {}

AgentPlan AgentOrchestrator::plan(std::string_view description) const {
    const std::string text = utf8_case_fold(description);
    AgentPlan result;
    result.reviewers = {AgentRole::QaSecurity};

    if (contains_any(text, {"qa", "security", "санитайзер", "уязвим", "безопасност", "аудит", "регрессион"})) {
        result.primary = AgentRole::QaSecurity;
        result.rationale = "Detected QA, security or audit terminology.";
    } else if (contains_any(text, {"winols", "damos", "a2l", "map pack", "карты winols"})) {
        result.primary = AgentRole::WinolsDamosA2l;
        result.reviewers.push_back(AgentRole::EcuFlashEeprom);
        result.rationale = "Detected calibration-map or DAMOS/A2L terminology.";
    } else if (contains_any(text, {"eeprom", "flash dump", "ecu", "эбу", "дамп"})) {
        result.primary = AgentRole::EcuFlashEeprom;
        result.reviewers.push_back(AgentRole::Diagnostics);
        result.rationale = "Detected ECU, Flash, EEPROM or dump terminology.";
    } else if (contains_any(text, {"obd", "dtc", "p-code", "engine", "двигатель",
                                   "ошибк", "диагност", "elm327"})) {
        result.primary = AgentRole::Diagnostics;
        result.rationale = "Detected automotive diagnostic terminology.";
    } else if (contains_any(text, {"c++", "cmake", "compiler", "compile", "код",
                                   "программ", "сборк", "github", "bug", "тест"})) {
        result.primary = AgentRole::CppDeveloper;
        result.rationale = "Detected software-development terminology.";
    } else if (contains_any(text, {"research", "source", "learn", "обучен",
                                   "исслед", "найди информацию"})) {
        result.primary = AgentRole::ResearchLearning;
        result.rationale = "Detected research or controlled-learning terminology.";
    } else if (contains_any(text, {"avatar", "3d", "morph", "lip-sync", "voice",
                                   "голос", "аватар", "мимик"})) {
        result.primary = AgentRole::AvatarVoice;
        result.rationale = "Detected avatar, voice or animation terminology.";
    } else {
        result.primary = AgentRole::Coordinator;
        result.rationale = "No specialist keywords matched; coordinator fallback selected.";
    }

    if (result.primary == AgentRole::QaSecurity) result.reviewers.clear();
    return result;
}

AgentResult AgentOrchestrator::dispatch(const AgentTask& task,
                                        AgentRole* selected_role) const {
    if (task.id.empty()) return {false, {}, "Agent task id must not be empty"};
    if (task.description.empty()) return {false, {}, "Agent task description must not be empty"};
    if (!registry_) return {false, {}, "Agent registry is not configured"};

    const AgentPlan selected = plan(task.description);
    if (selected_role) *selected_role = selected.primary;
    const auto agent = registry_->find(selected.primary);
    if (!agent) {
        return {false, {}, "No agent registered for role: " +
            std::string(agent_role_name(selected.primary))};
    }

    try {
        return agent->execute(task);
    } catch (const std::exception& error) {
        return {false, {}, std::string("Agent threw an exception: ") + error.what()};
    } catch (...) {
        return {false, {}, "Agent threw an unknown exception"};
    }
}

} // namespace automind::ai

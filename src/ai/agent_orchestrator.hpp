#pragma once

#include <cstddef>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>
#include <map>

namespace automind::ai {

enum class AgentRole {
    Coordinator,
    Diagnostics,
    EcuFlashEeprom,
    WinolsDamosA2l,
    CppDeveloper,
    ResearchLearning,
    QaSecurity,
    AvatarVoice
};

std::string_view agent_role_name(AgentRole role) noexcept;

struct AgentTask {
    std::string id;
    std::string description;
};

struct AgentResult {
    bool success{false};
    std::string output;
    std::string error;
};

struct AgentPlan {
    AgentRole primary{AgentRole::Coordinator};
    std::vector<AgentRole> reviewers;
    std::string rationale;
};

class IAgent {
public:
    virtual ~IAgent() = default;
    virtual AgentRole role() const noexcept = 0;
    virtual AgentResult execute(const AgentTask& task) = 0;
};

class AgentRegistry final {
public:
    bool add(std::shared_ptr<IAgent> agent);
    std::shared_ptr<IAgent> find(AgentRole role) const;
    std::size_t size() const;

private:
    mutable std::shared_mutex mutex_;
    std::map<AgentRole, std::shared_ptr<IAgent>> agents_;
};

class AgentOrchestrator final {
public:
    explicit AgentOrchestrator(std::shared_ptr<AgentRegistry> registry);

    AgentPlan plan(std::string_view description) const;
    AgentResult dispatch(const AgentTask& task,
                         AgentRole* selected_role = nullptr) const;

private:
    std::shared_ptr<AgentRegistry> registry_;
};

} // namespace automind::ai

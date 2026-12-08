#include "ai/agent_orchestrator.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

using namespace automind::ai;

namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class FakeAgent final : public IAgent {
public:
    explicit FakeAgent(AgentRole value) : value_(value) {}
    AgentRole role() const noexcept override { return value_; }
    AgentResult execute(const AgentTask& task) override {
        ++calls;
        last_task = task.id;
        if (throws) throw std::runtime_error("agent test exception");
        return {true, "handled:" + task.description, {}};
    }
    AgentRole value_;
    int calls{0};
    bool throws{false};
    std::string last_task;
};

void registry_rejects_invalid_and_duplicate_agents() {
    AgentRegistry registry;
    CHECK(!registry.add(nullptr));
    auto first = std::make_shared<FakeAgent>(AgentRole::Diagnostics);
    auto duplicate = std::make_shared<FakeAgent>(AgentRole::Diagnostics);
    CHECK(registry.add(first));
    CHECK(!registry.add(duplicate));
    CHECK(registry.size() == 1);
    CHECK(registry.find(AgentRole::Diagnostics) == first);
    CHECK(!registry.find(AgentRole::QaSecurity));
}

void planner_routes_specialist_domains() {
    auto registry = std::make_shared<AgentRegistry>();
    AgentOrchestrator orchestrator(registry);
    CHECK(orchestrator.plan("Проверь двигатель и ошибки").primary == AgentRole::Diagnostics);
    CHECK(orchestrator.plan("ПРОВЕРЬ ДВИГАТЕЛЬ И ОШИБКИ").primary == AgentRole::Diagnostics);
    CHECK(orchestrator.plan("ИССЛЕДУЙ ИСТОЧНИКИ").primary == AgentRole::ResearchLearning);
    CHECK(orchestrator.plan("ПРОВЕРЬ БЕЗОПАСНОСТЬ").primary == AgentRole::QaSecurity);
    CHECK(orchestrator.plan("НАСТРОЙ ГОЛОС АВАТАРА").primary == AgentRole::AvatarVoice);
    CHECK(orchestrator.plan("Анализ EEPROM дампа ECU").primary == AgentRole::EcuFlashEeprom);
    CHECK(orchestrator.plan("Проверь WinOLS DAMOS A2L").primary == AgentRole::WinolsDamosA2l);
    CHECK(orchestrator.plan("Исправь C++ код и тесты").primary == AgentRole::CppDeveloper);
    CHECK(orchestrator.plan("Исследуй источники для обучения").primary == AgentRole::ResearchLearning);
    CHECK(orchestrator.plan("Настрой 3D аватар и голос").primary == AgentRole::AvatarVoice);
    const auto general = orchestrator.plan("Привет, поговорим");
    CHECK(general.primary == AgentRole::Coordinator);
    CHECK(!general.reviewers.empty());
    CHECK(general.reviewers.front() == AgentRole::QaSecurity);
}

void dispatch_calls_only_registered_primary_agent() {
    auto registry = std::make_shared<AgentRegistry>();
    auto diagnostics = std::make_shared<FakeAgent>(AgentRole::Diagnostics);
    CHECK(registry->add(diagnostics));
    AgentOrchestrator orchestrator(registry);
    AgentRole selected = AgentRole::Coordinator;
    const AgentTask task{"task-1", "Проверь двигатель"};
    const auto result = orchestrator.dispatch(task, &selected);
    CHECK(result.success);
    CHECK(result.output == "handled:Проверь двигатель");
    CHECK(selected == AgentRole::Diagnostics);
    CHECK(diagnostics->calls == 1);
    CHECK(diagnostics->last_task == "task-1");
}

void missing_agent_fails_closed() {
    auto registry = std::make_shared<AgentRegistry>();
    AgentOrchestrator orchestrator(registry);
    const auto result = orchestrator.dispatch({"task-2", "Проверь двигатель"});
    CHECK(!result.success);
    CHECK(result.error.find("No agent registered") != std::string::npos);
}

void invalid_tasks_are_rejected() {
    auto registry = std::make_shared<AgentRegistry>();
    AgentOrchestrator orchestrator(registry);
    CHECK(!orchestrator.dispatch({"", "task"}).success);
    CHECK(!orchestrator.dispatch({"id", ""}).success);
}

void agent_exceptions_are_contained() {
    auto registry = std::make_shared<AgentRegistry>();
    auto diagnostics = std::make_shared<FakeAgent>(AgentRole::Diagnostics);
    diagnostics->throws = true;
    CHECK(registry->add(diagnostics));
    AgentOrchestrator orchestrator(registry);
    const auto result = orchestrator.dispatch({"task-3", "OBD DTC"});
    CHECK(!result.success);
    CHECK(result.error.find("agent test exception") != std::string::npos);
}
} // namespace

int main() {
    registry_rejects_invalid_and_duplicate_agents();
    planner_routes_specialist_domains();
    dispatch_calls_only_registered_primary_agent();
    missing_agent_fails_closed();
    invalid_tasks_are_rejected();
    agent_exceptions_are_contained();
    if (failures != 0) {
        std::cerr << failures << " agent orchestrator tests failed\n";
        return 1;
    }
    std::cout << "All agent orchestrator tests passed\n";
    return 0;
}

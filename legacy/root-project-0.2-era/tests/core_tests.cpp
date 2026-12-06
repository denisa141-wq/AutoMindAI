#include "core/application.hpp"
#include "core/config.hpp"
#include "modules/module_registry.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
namespace {
class TestModule final : public automind::modules::IModule {
public:
    TestModule(std::string name, std::vector<std::string>& events, bool fail = false) : name_(std::move(name)), events_(events), fail_(fail) {}
    std::string_view id() const noexcept override { return name_; }
    automind::common::Result<void> initialize() override {
        events_.push_back("init:" + name_);
        if (fail_) return automind::common::Result<void>::failure(automind::common::Error::make(automind::common::ErrorCode::Internal, "test failure"));
        return automind::common::Result<void>::success();
    }
    void shutdown() noexcept override { events_.push_back("stop:" + name_); }
private: std::string name_; std::vector<std::string>& events_; bool fail_;
};
}
int main() {
    using namespace automind;
    core::Application app("AutoMindAI-Test"); assert(std::string(app.name()) == "AutoMindAI-Test");
    const auto path = std::filesystem::temp_directory_path() / "automindai-test.ini";
    { std::ofstream out(path); out << "# test\napp.name = AutoMindAI\nlogging.level=debug\n"; }
    auto cfg = core::Config::load(path); assert(cfg); assert(cfg.value().get("app.name") == "AutoMindAI"); assert(cfg.value().get("missing", "fallback") == "fallback");
    std::filesystem::remove(path);
    std::vector<std::string> events; modules::ModuleRegistry registry;
    assert(registry.add(std::make_unique<TestModule>("first", events)));
    assert(registry.add(std::make_unique<TestModule>("second", events)));
    assert(!registry.add(std::make_unique<TestModule>("first", events)));
    assert(registry.initialize_all()); registry.shutdown_all();
    assert((events == std::vector<std::string>{"init:first", "init:second", "stop:second", "stop:first"}));
    std::vector<std::string> failed; modules::ModuleRegistry broken;
    assert(broken.add(std::make_unique<TestModule>("ok", failed)));
    assert(broken.add(std::make_unique<TestModule>("broken", failed, true)));
    assert(!broken.initialize_all());
    assert((failed == std::vector<std::string>{"init:ok", "init:broken", "stop:ok"}));
}

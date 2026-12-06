#include "core/application.hpp"
#include "core/config.hpp"
#include "modules/module_registry.hpp"
#include "plugins/plugin_loader.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class TestModule final : public automind::modules::IModule {
public:
    TestModule(
        std::string name,
        std::vector<std::string>& events,
        bool fail = false,
        bool throws = false,
        std::vector<std::string> dependencies = {})
        : name_(std::move(name)),
          events_(events),
          fail_(fail),
          throws_(throws),
          dependencies_(std::move(dependencies)) {}

    std::string_view id() const noexcept override { return name_; }

    std::vector<std::string> dependencies() const override {
        return dependencies_;
    }

    automind::common::Result<void> initialize() override {
        events_.push_back("init:" + name_);
        if (throws_) {
            throw std::runtime_error("intentional test exception");
        }
        if (fail_) {
            return automind::common::Result<void>::failure(
                automind::common::Error::make(
                    automind::common::ErrorCode::Internal, "test failure"));
        }
        return automind::common::Result<void>::success();
    }

    void shutdown() noexcept override {
        events_.push_back("stop:" + name_);
    }

private:
    std::string name_;
    std::vector<std::string>& events_;
    bool fail_;
    bool throws_;
    std::vector<std::string> dependencies_;
};

std::filesystem::path make_temp_file(const std::string& name, const std::string& text) {
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream out(path);
    out << text;
    out.close();
    return path;
}

void test_config_success() {
    const auto path = make_temp_file(
        "automindai-config-valid.ini",
        "# comment\napplication.name = AutoMindAI Test\nlogging.level=debug\n");
    auto config = automind::core::Config::load(path);
    CHECK(config);
    if (config) {
        CHECK(config.value().get("application.name") == "AutoMindAI Test");
        CHECK(config.value().get("logging.level") == "debug");
        CHECK(config.value().get("missing", "fallback") == "fallback");
        CHECK(config.value().contains("application.name"));
    }
    std::filesystem::remove(path);
}

void test_config_errors() {
    const auto malformed = make_temp_file(
        "automindai-config-malformed.ini", "not-a-pair\n");
    auto bad = automind::core::Config::load(malformed);
    CHECK(!bad);
    if (!bad) CHECK(bad.error().code == automind::common::ErrorCode::Parse);
    std::filesystem::remove(malformed);

    const auto duplicate = make_temp_file(
        "automindai-config-duplicate.ini", "key=one\nkey=two\n");
    auto dup = automind::core::Config::load(duplicate);
    CHECK(!dup);
    std::filesystem::remove(duplicate);

    auto missing = automind::core::Config::load(
        std::filesystem::temp_directory_path() / "automindai-does-not-exist.ini");
    CHECK(!missing);
    if (!missing) CHECK(missing.error().code == automind::common::ErrorCode::Io);
}

void test_module_registry_success() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;

    CHECK(registry.add(std::make_unique<TestModule>("first", events)));
    CHECK(registry.add(std::make_unique<TestModule>("second", events)));
    CHECK(registry.size() == 2);
    CHECK(!registry.add(std::make_unique<TestModule>("first", events)));

    CHECK(registry.initialize_all());
    CHECK(registry.started());
    CHECK(!registry.add(std::make_unique<TestModule>("late", events)));
    registry.shutdown_all();

    CHECK(events == std::vector<std::string>{
        "init:first", "init:second", "stop:second", "stop:first"});
    CHECK(!registry.initialize_all());
}

void test_module_registry_dependency_order() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;

    // Register consumers before providers: dependencies must control startup order.
    CHECK(registry.add(std::make_unique<TestModule>(
        "diagnostics", events, false, false,
        std::vector<std::string>{"ecu", "database"})));
    CHECK(registry.add(std::make_unique<TestModule>(
        "ecu", events, false, false,
        std::vector<std::string>{"database"})));
    CHECK(registry.add(std::make_unique<TestModule>("database", events)));

    CHECK(registry.initialize_all());
    CHECK(events == std::vector<std::string>{
        "init:database", "init:ecu", "init:diagnostics"});
    registry.shutdown_all();
    CHECK(events == std::vector<std::string>{
        "init:database", "init:ecu", "init:diagnostics",
        "stop:diagnostics", "stop:ecu", "stop:database"});
}

void test_module_registry_missing_dependency() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;
    CHECK(registry.add(std::make_unique<TestModule>(
        "diagnostics", events, false, false,
        std::vector<std::string>{"ecu"})));

    auto result = registry.initialize_all();
    CHECK(!result);
    if (!result) CHECK(result.error().code == common::ErrorCode::NotFound);
    CHECK(events.empty());
}

void test_module_registry_circular_dependency() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;
    CHECK(registry.add(std::make_unique<TestModule>(
        "ecu", events, false, false,
        std::vector<std::string>{"diagnostics"})));
    CHECK(registry.add(std::make_unique<TestModule>(
        "diagnostics", events, false, false,
        std::vector<std::string>{"ecu"})));

    auto result = registry.initialize_all();
    CHECK(!result);
    if (!result) CHECK(result.error().code == common::ErrorCode::InvalidArgument);
    CHECK(events.empty());
}

void test_module_registry_failure_rolls_back() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;

    CHECK(registry.add(std::make_unique<TestModule>("ok", events)));
    CHECK(registry.add(std::make_unique<TestModule>("broken", events, true)));

    auto result = registry.initialize_all();
    CHECK(!result);
    CHECK(events == std::vector<std::string>{
        "init:ok", "init:broken", "stop:ok"});
}

void test_module_registry_exception_rolls_back() {
    using namespace automind;
    std::vector<std::string> events;
    modules::ModuleRegistry registry;

    CHECK(registry.add(std::make_unique<TestModule>("ok", events)));
    CHECK(registry.add(std::make_unique<TestModule>("throws", events, false, true)));

    auto result = registry.initialize_all();
    CHECK(!result);
    CHECK(result.error().code == common::ErrorCode::Internal);
    CHECK(events == std::vector<std::string>{
        "init:ok", "init:throws", "stop:ok"});
}

void test_plugin_loader() {
    using namespace automind;
    modules::ModuleRegistry registry;
    plugins::PluginLoader loader;

    const std::filesystem::path plugin_path = AUTOMINDAI_TEST_PLUGIN_PATH;
    auto loaded = loader.load_file(plugin_path, registry);
    CHECK(loaded);
    CHECK(registry.size() == 1);
    CHECK(registry.initialize_all());
    registry.shutdown_all();

    modules::ModuleRegistry directory_registry;
    auto directory_count = loader.load_directory(
        plugin_path.parent_path(), directory_registry);
    CHECK(directory_count);
    if (directory_count) CHECK(directory_count.value() == 1);
    CHECK(directory_registry.size() == 1);
    CHECK(directory_registry.initialize_all());
    directory_registry.shutdown_all();

    modules::ModuleRegistry bad_registry;
    auto missing = loader.load_file(
        plugin_path.parent_path() / "missing-plugin-library.so", bad_registry);
    CHECK(!missing);
    CHECK(bad_registry.size() == 0);
    auto missing_directory = loader.load_directory(
        plugin_path.parent_path() / "missing-directory", bad_registry);
    CHECK(!missing_directory);

    auto incompatible = loader.load_file(
        std::filesystem::path(AUTOMINDAI_BAD_TEST_PLUGIN_PATH), bad_registry);
    CHECK(!incompatible);
    CHECK(bad_registry.size() == 0);
}

void test_application_plugin_autoload() {
    const std::filesystem::path plugin_path = AUTOMINDAI_TEST_PLUGIN_PATH;
    const auto config_path = plugin_path.parent_path() / "autoload-relative.ini";
    {
        std::ofstream config_file(config_path);
        config_file << "application.name=Plugin Autoload Test\n"
                    << "modules.autoload=true\n"
                    << "modules.directory=.\n";
    }
    automind::core::Application app("Default", config_path);

    std::thread stopper([&app] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        app.request_stop();
    });
    const int result = app.run();
    stopper.join();

    CHECK(result == 0);
    CHECK(app.name() == "Plugin Autoload Test");
    std::filesystem::remove(config_path);
}

void test_application_stop() {
    const auto config_path = make_temp_file(
        "automindai-app-test.ini",
        "application.name=AutoMindAI Test Runner\n");
    automind::core::Application app("Default", config_path);

    std::thread stopper([&app] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        app.request_stop();
    });

    const int result = app.run();
    stopper.join();

    CHECK(result == 0);
    CHECK(app.name() == "AutoMindAI Test Runner");
    std::filesystem::remove(config_path);
}

} // namespace

int main() {
    test_config_success();
    test_config_errors();
    test_module_registry_success();
    test_module_registry_dependency_order();
    test_module_registry_missing_dependency();
    test_module_registry_circular_dependency();
    test_module_registry_failure_rolls_back();
    test_module_registry_exception_rolls_back();
    test_plugin_loader();
    test_application_plugin_autoload();
    test_application_stop();

    if (failures != 0) {
        std::cerr << failures << " test assertion(s) failed\n";
        return 1;
    }

    std::cout << "All AutoMindAI core tests passed\n";
    return 0;
}

#include "core/application.hpp"
#include "core/config.hpp"
#include "core/assistant_profile.hpp"
#include "diagnostics/obd2.hpp"
#include "diagnostics/elm327.hpp"
#include "diagnostics/elm327_client.hpp"
#include "modules/module_registry.hpp"
#include "plugins/plugin_loader.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <deque>
#include <span>
#include <string_view>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "test_temp_directory.hpp"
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
    const auto path = automindai::test_support::unique_temp_path(name);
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
    CHECK(config.value().validate());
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

    const auto invalid_value = make_temp_file(
        "automindai-config-invalid-value.ini", "modules.autoload=maybe\n");
    auto invalid_config = automind::core::Config::load(invalid_value);
    CHECK(invalid_config);
    if (invalid_config) {
        auto validation = invalid_config.value().validate();
        CHECK(!validation);
        if (!validation) CHECK(validation.error().message.find("modules.autoload") != std::string::npos);
    }
    std::filesystem::remove(invalid_value);

    auto missing = automind::core::Config::load(
        automindai::test_support::unique_temp_path("automindai-does-not-exist.ini"));
    CHECK(!missing);
    if (!missing) CHECK(missing.error().code == automind::common::ErrorCode::Io);
}


void test_assistant_profile_customization() {
    using namespace automind;
    const auto path = make_temp_file(
        "automindai-assistant-profile.ini",
        "assistant.name = Diagnost\n"
        "assistant.language = ru-RU\n"
        "assistant.avatar_gender = male\n"
        "assistant.avatar_style = realistic-3d\n"
        "assistant.voice_id = ru-RU-male-2\n"
        "assistant.voice_style = neutral\n"
        "assistant.communication_style = detailed\n"
        "assistant.speech_enabled = false\n");
    auto config = core::Config::load(path);
    CHECK(config);
    if (config) {
        auto profile = core::AssistantProfile::from_config(config.value());
        CHECK(profile);
        if (profile) {
            CHECK(profile.value().name == "Diagnost");
            CHECK(profile.value().avatar_gender == "male");
            CHECK(profile.value().avatar_style == "realistic-3d");
            CHECK(profile.value().voice_id == "ru-RU-male-2");
            CHECK(profile.value().communication_style == "detailed");
            CHECK(!profile.value().speech_enabled);
        }
    }
    std::filesystem::remove(path);
}

void test_assistant_profile_validation() {
    using namespace automind;
    const auto path = make_temp_file(
        "automindai-assistant-profile-invalid.ini",
        "assistant.avatar_style = unknown-renderer\n");
    auto config = core::Config::load(path);
    CHECK(config);
    if (config) {
        auto profile = core::AssistantProfile::from_config(config.value());
        CHECK(!profile);
        if (!profile) CHECK(profile.error().code == common::ErrorCode::InvalidArgument);
    }
    std::filesystem::remove(path);

    const auto bool_path = make_temp_file(
        "automindai-assistant-profile-bool.ini",
        "assistant.speech_enabled = maybe\n");
    auto bool_config = core::Config::load(bool_path);
    CHECK(bool_config);
    if (bool_config) CHECK(!core::AssistantProfile::from_config(bool_config.value()));
    std::filesystem::remove(bool_path);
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

    auto throwing_destroy = loader.load_file(
        std::filesystem::path(AUTOMINDAI_THROWING_DESTROY_PLUGIN_PATH), bad_registry);
    CHECK(!throwing_destroy);
    CHECK(bad_registry.size() == 0);
}

void test_application_plugin_autoload() {
    const std::filesystem::path plugin_path = AUTOMINDAI_TEST_PLUGIN_PATH;
    const auto config_path = make_temp_file(
        "automindai-plugin-autoload.ini",
        "application.name=Plugin Autoload Test\nmodules.autoload=true\nmodules.directory=" +
            plugin_path.parent_path().string() + "\n");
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


void test_application_resolves_relative_plugin_directory_from_config() {
    const auto temp_root = automindai::test_support::unique_temp_path("automindai-relative-plugin-path-test");
    const auto plugin_directory = temp_root / "modules";
    const auto unrelated_working_directory = temp_root / "elsewhere";
    std::error_code error;
    std::filesystem::remove_all(temp_root, error);
    std::filesystem::create_directories(plugin_directory);
    std::filesystem::create_directories(unrelated_working_directory);

    const std::filesystem::path plugin_path = AUTOMINDAI_TEST_PLUGIN_PATH;
    std::filesystem::copy_file(
        plugin_path, plugin_directory / plugin_path.filename(),
        std::filesystem::copy_options::overwrite_existing);
    const auto config_path = temp_root / "app.ini";
    {
        std::ofstream out(config_path);
        out << "application.name=Relative Plugin Path Test\n"
            << "modules.autoload=true\n"
            << "modules.directory=modules\n";
    }

    const auto original_working_directory = std::filesystem::current_path();
    std::filesystem::current_path(unrelated_working_directory);
    automind::core::Application app("Default", config_path);
    std::thread stopper([&app] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        app.request_stop();
    });
    const int result = app.run();
    stopper.join();
    std::filesystem::current_path(original_working_directory);

    CHECK(result == 0);
    CHECK(app.name() == "Relative Plugin Path Test");
    std::filesystem::remove_all(temp_root, error);
}

void test_application_rejects_invalid_autoload() {
    const auto config_path = make_temp_file(
        "automindai-invalid-autoload.ini", "modules.autoload=maybe\n");
    automind::core::Application app("Default", config_path);
    CHECK(app.run() != 0);
    std::filesystem::remove(config_path);
}

void test_application_rejects_invalid_assistant_profile() {
    const auto config_path = make_temp_file(
        "automindai-invalid-assistant-profile.ini",
        "assistant.avatar_style=invalid-style\n");
    automind::core::Application app("Default", config_path);
    CHECK(app.run() != 0);
    std::filesystem::remove(config_path);
}


void test_obd2_dtc_decoder() {
    using namespace automind::diagnostics;
    auto p0301 = decode_dtc(0x03, 0x01);
    CHECK(p0301);
    CHECK(p0301.value().has_value());
    if (p0301 && p0301.value()) {
        CHECK(p0301.value()->code == "P0301");
        CHECK(p0301.value()->system == DtcSystem::Powertrain);
    }

    auto c1234 = decode_dtc(0x52, 0x34);
    CHECK(c1234);
    CHECK(c1234.value().has_value());
    if (c1234 && c1234.value()) {
        CHECK(c1234.value()->code == "C1234");
        CHECK(c1234.value()->system == DtcSystem::Chassis);
    }

    auto empty = decode_dtc(0x00, 0x00);
    CHECK(empty);
    CHECK(!empty.value().has_value());
    CHECK(!decode_dtc(0xFF, 0xFF));

    auto list = decode_dtc_payload({0x03, 0x01, 0x00, 0x00, 0x52, 0x34});
    CHECK(list);
    if (list) {
        CHECK(list.value().size() == 2);
        CHECK(list.value()[0].code == "P0301");
        CHECK(list.value()[1].code == "C1234");
    }
    CHECK(!decode_dtc_payload({0x03}));
    auto padded = decode_dtc_payload({0x03, 0x01, 0xFF, 0xFF, 0x52, 0x34, 0xFF, 0xFF});
    CHECK(padded);
    if (padded) {
        CHECK(padded.value().size() == 2);
        CHECK(padded.value()[0].code == "P0301");
        CHECK(padded.value()[1].code == "C1234");
    }
    auto padding_only = decode_dtc_payload({0xFF, 0xFF, 0xFF, 0xFF});
    CHECK(padding_only);
    if (padding_only) CHECK(padding_only.value().empty());
}

void test_obd2_mode01_pid_decoder() {
    using namespace automind::diagnostics;
    auto rpm = decode_mode01_pid(0x0C, {0x1A, 0xF8});
    CHECK(rpm);
    if (rpm) {
        CHECK(rpm.value().name == "Engine speed");
        CHECK(rpm.value().unit == MeasurementUnit::Rpm);
        CHECK(rpm.value().value == 1726.0);
    }

    auto coolant = decode_mode01_pid(0x05, {0x7B});
    CHECK(coolant);
    if (coolant) CHECK(coolant.value().value == 83.0);

    auto speed = decode_mode01_pid(0x0D, {0x64});
    CHECK(speed);
    if (speed) CHECK(speed.value().value == 100.0);

    auto load = decode_mode01_pid(0x04, {0xFF});
    CHECK(load);
    if (load) CHECK(load.value().value == 100.0);

    CHECK(!decode_mode01_pid(0x0C, {0x10}));
    CHECK(!decode_mode01_pid(0x99, {0x00}));
}


void test_obd2_supported_pid_ranges() {
    using namespace automind::diagnostics;
    auto first = decode_mode01_supported_pid_range(0x00, {0x18, 0x18, 0x00, 0x01});
    CHECK(first);
    if (first) {
        CHECK(first.value().first_pid == 0x01);
        CHECK(first.value().supported_pids == std::vector<std::uint8_t>({0x04, 0x05, 0x0C, 0x0D}));
        CHECK(first.value().next_range_available);
    }
    auto second = decode_mode01_supported_pid_range(0x20, {0xC0, 0x00, 0x00, 0x00});
    CHECK(second);
    if (second) {
        CHECK(second.value().supported_pids == std::vector<std::uint8_t>({0x21, 0x22}));
        CHECK(!second.value().next_range_available);
    }
    CHECK(!decode_mode01_supported_pid_range(0x01, {0, 0, 0, 0}));
    CHECK(!decode_mode01_supported_pid_range(0x00, {0, 0, 0}));
}

void test_elm327_response_parser() {
    using namespace automind::diagnostics;

    auto compact = parse_elm327_response("410C1AF8\r>");
    CHECK(compact);
    if (compact) {
        CHECK(compact.value().size() == 1U);
        CHECK(compact.value()[0].data == std::vector<std::uint8_t>({0x41, 0x0C, 0x1A, 0xF8}));
        CHECK(compact.value()[0].header.empty());
    }

    auto spaced = parse_elm327_response("SEARCHING...\r\n41 0C 1A F8\r\n>");
    CHECK(spaced);
    if (spaced) CHECK(spaced.value().size() == 1U);

    auto can = parse_elm327_response("7E8 04 41 0C 1A F8\r\n7E9 04 41 0C 1A F0\r\n>");
    CHECK(can);
    if (can) {
        CHECK(can.value().size() == 2U);
        CHECK(can.value()[0].header == "7E8");
        CHECK(can.value()[0].data == std::vector<std::uint8_t>({0x41, 0x0C, 0x1A, 0xF8}));
    }

    auto extended_can = parse_elm327_response("18DAF110 04 41 0C 1A F8\r\n");
    CHECK(extended_can);
    if (extended_can) {
        CHECK(extended_can.value().size() == 1U);
        CHECK(extended_can.value()[0].header == "18DAF110");
        CHECK(extended_can.value()[0].data.size() == 4U);
    }

    CHECK(!parse_elm327_response("NO DATA\r\n>"));
    CHECK(!parse_elm327_response("41 0C GG F8"));
    CHECK(!parse_elm327_response("410C1AF"));
}

void test_elm327_service_decoders() {
    using namespace automind::diagnostics;
    auto rpm_frames = parse_elm327_response("7E8 04 41 0C 1A F8\r\n");
    CHECK(rpm_frames);
    if (rpm_frames) {
        auto rpm = decode_elm327_mode01_response(0x0C, rpm_frames.value());
        CHECK(rpm);
        if (rpm) CHECK(rpm.value().value == 1726.0);
        CHECK(!decode_elm327_mode01_response(0x05, rpm_frames.value()));
    }

    auto supported_frames = parse_elm327_response("41 00 18 18 00 01\r\n");
    CHECK(supported_frames);
    if (supported_frames) {
        auto supported = decode_elm327_supported_pid_response(0x00, supported_frames.value());
        CHECK(supported);
        if (supported) CHECK(supported.value().next_range_available);
    }
    auto dtc_frames = parse_elm327_response("43 03 01 52 34 00 00\r\n");
    CHECK(dtc_frames);
    if (dtc_frames) {
        auto dtcs = decode_elm327_dtc_response(dtc_frames.value());
        CHECK(dtcs);
        if (dtcs) {
            CHECK(dtcs.value().size() == 2U);
            CHECK(dtcs.value()[0].code == "P0301");
            CHECK(dtcs.value()[1].code == "C1234");
        }
    }
}


class FakeElmChannel final : public automind::diagnostics::IByteChannel {
public:
    automind::common::Result<void> write_all(std::string_view bytes) override {
        writes.emplace_back(bytes);
        std::string command(bytes);
        if (!command.empty() && command.back() == '\r') command.pop_back();
        if (suppress_next_response) {
            suppress_next_response = false;
            pending.clear();
        } else if (command == "ATZ") pending = "ELM327 v1.5\r>";
        else if (command.rfind("AT", 0) == 0) pending = "OK\r>";
        else if (command == "0100") pending = "41 00 18 18 00 01\r>";
        else if (command == "0120") pending = "41 20 C0 00 00 00\r>";
        else if (command == "010C") pending = "7E8 04 41 0C 1A F8\r>";
        else if (command == "03") pending = "43 03 01 52 34 00 00\r>";
        else pending = "NO DATA\r>";
        return automind::common::Result<void>::success();
    }
    automind::common::Result<std::size_t> read_some(std::span<char> buffer, std::chrono::milliseconds) override {
        if (pending.empty()) return automind::common::Result<std::size_t>::success(0U);
        const auto count = std::min(buffer.size(), pending.size());
        std::copy_n(pending.begin(), count, buffer.begin());
        pending.erase(0, count);
        return automind::common::Result<std::size_t>::success(count);
    }
    void close() noexcept override { closed = true; }
    std::vector<std::string> writes;
    std::string pending;
    bool closed{false};
    bool suppress_next_response{false};
};

void test_elm327_client_command_flow() {
    using namespace automind::diagnostics;
    auto channel = std::make_shared<FakeElmChannel>();
    Elm327Settings settings;
    settings.retries = 0;
    Elm327Client client(channel, settings);
    CHECK(!client.read_pid(0x0C));
    auto initialized = client.initialize();
    CHECK(initialized);
    CHECK(channel->writes.size() == 7U);
    auto rpm = client.read_pid(0x0C);
    CHECK(rpm);
    if (rpm) CHECK(rpm.value().value == 1726.0);
    CHECK(!client.read_pid(0x0D)); // adapter reports NO DATA for this fake PID
    auto supported = client.read_supported_pids();
    CHECK(supported);
    if (supported) {
        CHECK(supported.value() == std::vector<std::uint8_t>({0x04, 0x05, 0x0C, 0x0D, 0x21, 0x22}));
    }
    auto dtcs = client.read_dtcs();
    CHECK(dtcs);
    if (dtcs) CHECK(dtcs.value().size() == 2U);
    CHECK(!client.command("01 0C"));
    CHECK(!client.command("010C", std::chrono::milliseconds(-1)));
    client.close();
    CHECK(channel->closed);
}

void test_elm327_client_retry_limit_is_bounded() {
    using namespace automind::diagnostics;
    auto channel = std::make_shared<FakeElmChannel>();
    Elm327Settings settings;
    settings.retries = 100000U;
    Elm327Client client(channel, settings);
    CHECK(client.initialize());

    auto unavailable = client.read_pid(0x0D);
    CHECK(!unavailable);
    const auto request_count = static_cast<std::size_t>(std::count(
        channel->writes.begin(), channel->writes.end(), "010D\r"));
    CHECK(request_count == 4U); // one initial request plus at most three retries
    client.close();
}

void test_elm327_client_timeout_desynchronizes_channel() {
    using namespace automind::diagnostics;
    auto channel = std::make_shared<FakeElmChannel>();
    Elm327Settings settings;
    settings.command_timeout = std::chrono::milliseconds(10);
    settings.inter_byte_timeout = std::chrono::milliseconds(2);
    settings.retries = 0;
    Elm327Client client(channel, settings);
    CHECK(client.initialize());

    // Make the next request receive no bytes. Once it times out, a later
    // command must not consume a delayed response as if it belonged to it.
    channel->suppress_next_response = true;
    const auto writes_before_timeout = channel->writes.size();
    auto timeout_result = client.command("010C", std::chrono::milliseconds(10));
    CHECK(!timeout_result);
    const auto writes_after_timeout = channel->writes.size();
    CHECK(writes_after_timeout == writes_before_timeout + 1U);

    auto blocked = client.command("ATZ");
    CHECK(!blocked);
    CHECK(channel->writes.size() == writes_after_timeout);
    client.close();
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
    test_assistant_profile_customization();
    test_assistant_profile_validation();
    test_obd2_dtc_decoder();
    test_obd2_mode01_pid_decoder();
    test_obd2_supported_pid_ranges();
    test_elm327_response_parser();
    test_elm327_service_decoders();
    test_elm327_client_command_flow();
    test_elm327_client_retry_limit_is_bounded();
    test_elm327_client_timeout_desynchronizes_channel();
    test_module_registry_success();
    test_module_registry_dependency_order();
    test_module_registry_missing_dependency();
    test_module_registry_circular_dependency();
    test_module_registry_failure_rolls_back();
    test_module_registry_exception_rolls_back();
    test_plugin_loader();
    test_application_plugin_autoload();
    test_application_resolves_relative_plugin_directory_from_config();
    test_application_rejects_invalid_autoload();
    test_application_rejects_invalid_assistant_profile();
    test_application_stop();

    if (failures != 0) {
        std::cerr << failures << " test assertion(s) failed\n";
        return 1;
    }

    std::cout << "All AutoMindAI core tests passed\n";
    return 0;
}

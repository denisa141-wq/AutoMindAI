#include "ai/hybrid_model_provider.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace automind::ai;

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class FakeProvider final : public IModelProvider {
public:
    explicit FakeProvider(std::string name) : name_(std::move(name)) {}
    std::string_view id() const noexcept override { return name_; }
    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) override {
        ++calls;
        last_messages = messages;
        last_options = options;
        if (throws) throw std::runtime_error("simulated provider exception");
        return result;
    }
    std::string name_;
    GenerationResult result{true, "answer", {}};
    int calls{0};
    bool throws{false};
    std::vector<ChatMessage> last_messages;
    GenerationOptions last_options;
};

void local_provider_is_primary_by_default() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    HybridModelProvider hybrid(local, cloud);
    const auto result = hybrid.generate({{MessageRole::User, "private question"}}, {});
    CHECK(result.success);
    CHECK(result.content == "answer");
    CHECK(hybrid.id() == "hybrid");
    CHECK(local->calls == 1);
    CHECK(cloud->calls == 0);
}

void cloud_fallback_requires_explicit_opt_in() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    local->result = {false, {}, "local model unavailable"};
    HybridModelProvider hybrid(local, cloud);
    const auto result = hybrid.generate({{MessageRole::User, "question"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("local model unavailable") != std::string::npos);
    CHECK(local->calls == 1);
    CHECK(cloud->calls == 0);
}

void enabled_cloud_fallback_reuses_request() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    local->result = {false, {}, "local model unavailable"};
    HybridProviderSettings settings;
    settings.allow_cloud_fallback = true;
    HybridModelProvider hybrid(local, cloud, settings);
    const std::vector<ChatMessage> messages{{MessageRole::User, "question"}};
    GenerationOptions options;
    options.temperature = 0.25;
    const auto result = hybrid.generate(messages, options);
    CHECK(result.success);
    CHECK(local->calls == 1);
    CHECK(cloud->calls == 1);
    CHECK(cloud->last_messages.size() == 1);
    CHECK(cloud->last_messages.front().content == "question");
    CHECK(cloud->last_options.temperature == 0.25);
}

void cloud_primary_can_fall_back_to_local() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    cloud->result = {false, {}, "cloud unavailable"};
    HybridProviderSettings settings;
    settings.primary = HybridPrimary::Cloud;
    HybridModelProvider hybrid(local, cloud, settings);
    const auto result = hybrid.generate({{MessageRole::User, "question"}}, {});
    CHECK(result.success);
    CHECK(local->calls == 1);
    CHECK(cloud->calls == 1);
}


void cloud_primary_can_disable_local_fallback_under_resource_pressure() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    cloud->result = {false, {}, "cloud unavailable"};
    HybridProviderSettings settings;
    settings.primary = HybridPrimary::Cloud;
    settings.allow_local_fallback = false;
    HybridModelProvider hybrid(local, cloud, settings);
    const auto result = hybrid.generate({{MessageRole::User, "question"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("cloud unavailable") != std::string::npos);
    CHECK(cloud->calls == 1);
    CHECK(local->calls == 0);
}

void runtime_cloud_fallback_policy_can_be_enabled_explicitly() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    local->result = {false, {}, "local model unavailable"};
    HybridModelProvider hybrid(local, cloud);
    const auto blocked = hybrid.generate({{MessageRole::User, "private"}}, {});
    CHECK(!blocked.success);
    CHECK(cloud->calls == 0);

    HybridProviderSettings opted_in;
    opted_in.allow_cloud_fallback = true;
    hybrid.set_settings(opted_in);
    const auto allowed = hybrid.generate({{MessageRole::User, "private"}}, {});
    CHECK(allowed.success);
    CHECK(cloud->calls == 1);
}

void reports_both_failures_without_secrets_or_exceptions_escaping() {
    auto local = std::make_shared<FakeProvider>("local");
    auto cloud = std::make_shared<FakeProvider>("cloud");
    local->throws = true;
    cloud->result = {false, {}, "cloud unavailable"};
    HybridProviderSettings settings;
    settings.allow_cloud_fallback = true;
    HybridModelProvider hybrid(local, cloud, settings);
    const auto result = hybrid.generate({{MessageRole::User, "question"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("simulated provider exception") != std::string::npos);
    CHECK(result.error.find("cloud unavailable") != std::string::npos);
}

void missing_primary_is_reported_without_cloud_leakage() {
    auto cloud = std::make_shared<FakeProvider>("cloud");
    HybridModelProvider hybrid(nullptr, cloud);
    const auto result = hybrid.generate({{MessageRole::User, "private"}}, {});
    CHECK(!result.success);
    CHECK(cloud->calls == 0);
}
}

int main() {
    local_provider_is_primary_by_default();
    cloud_fallback_requires_explicit_opt_in();
    enabled_cloud_fallback_reuses_request();
    cloud_primary_can_fall_back_to_local();
    cloud_primary_can_disable_local_fallback_under_resource_pressure();
    runtime_cloud_fallback_policy_can_be_enabled_explicitly();
    reports_both_failures_without_secrets_or_exceptions_escaping();
    missing_primary_is_reported_without_cloud_leakage();
    if (failures) {
        std::cerr << failures << " hybrid provider tests failed\n";
        return 1;
    }
    std::cout << "All hybrid provider tests passed\n";
    return 0;
}

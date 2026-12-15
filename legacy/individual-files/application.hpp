#pragma once
#include <string>
#include <string_view>

namespace automind::core {
class Application {
public:
    explicit Application(std::string name = "AutoMindAI");
    int run();
    [[nodiscard]] std::string_view name() const noexcept;
private:
    std::string name_;
};
}

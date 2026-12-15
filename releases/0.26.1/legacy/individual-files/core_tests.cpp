#include "core/application.hpp"
#include <cassert>
#include <string>

int main() {
    automind::core::Application app("AutoMindAI-Test");
    assert(std::string(app.name()) == "AutoMindAI-Test");
    return 0;
}

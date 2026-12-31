#include "avatar/activity_arbiter.hpp"

#include <cstdlib>
#include <iostream>

namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
    if (condition) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << expression << '\n';
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void idle_and_listening_states() {
    using automind::avatar::Activity;
    using automind::avatar::resolve_activity;
    CHECK(resolve_activity(false, false, false, false) == Activity::Idle);
    CHECK(resolve_activity(false, false, false, true) == Activity::Listening);
}

void thinking_and_synthesis_states() {
    using automind::avatar::Activity;
    using automind::avatar::resolve_activity;
    CHECK(resolve_activity(false, false, true, false) == Activity::Thinking);
    CHECK(resolve_activity(false, true, false, false) == Activity::Thinking);
    CHECK(resolve_activity(false, true, true, true) == Activity::Thinking);
}

void speaking_has_highest_priority() {
    using automind::avatar::Activity;
    using automind::avatar::resolve_activity;
    CHECK(resolve_activity(true, false, false, false) == Activity::Speaking);
    CHECK(resolve_activity(true, true, true, true) == Activity::Speaking);
}
} // namespace

int main() {
    idle_and_listening_states();
    thinking_and_synthesis_states();
    speaking_has_highest_priority();
    if (failures != 0) return EXIT_FAILURE;
    std::cout << "Avatar activity arbiter tests passed\n";
    return EXIT_SUCCESS;
}

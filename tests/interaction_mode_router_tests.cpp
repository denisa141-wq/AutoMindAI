#include "ai/interaction_mode_router.hpp"

#include <iostream>
#include <string>

using namespace automind::ai;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void starts_in_diagnostics() {
    InteractionModeRouter router;
    CHECK(router.current() == InteractionMode::Diagnostics);
}
void switches_to_social_and_stays_there() {
    InteractionModeRouter router;
    CHECK(router.update("Привет, как дела?") == InteractionMode::Social);\n    CHECK(router.update("ПРИВЕТ, КАК ДЕЛА?") == InteractionMode::Social);
    CHECK(router.update("Расскажи что-нибудь смешное") == InteractionMode::Social);
}
void switches_to_programming() {
    InteractionModeRouter router;
    CHECK(router.update("Помоги исправить код и тесты") == InteractionMode::Programming);
}
void diagnostics_override_social() {
    InteractionModeRouter router;
    CHECK(router.update("Привет, давай проверим двигатель и ошибки ЭБУ") == InteractionMode::Diagnostics);
}
void ambiguous_text_keeps_current_mode() {
    InteractionModeRouter router;
    router.update("Привет");
    CHECK(router.update("Хорошо") == InteractionMode::Social);
}
}
int main() {
    starts_in_diagnostics();
    switches_to_social_and_stays_there();
    switches_to_programming();
    diagnostics_override_social();
    ambiguous_text_keeps_current_mode();
    if (failures) return 1;
    std::cout << "Interaction mode router tests passed\n";
    return 0;
}

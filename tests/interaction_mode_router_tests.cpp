#include "ai/interaction_mode_router.hpp"

#include <iostream>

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
    CHECK(router.update("Привет, как дела?") == InteractionMode::Social);
    CHECK(router.update("ПРИВЕТ, КАК ДЕЛА?") == InteractionMode::Social);
    CHECK(router.update("Расскажи что-нибудь смешное") == InteractionMode::Social);
}
void switches_to_programming_with_uppercase_cyrillic() {
    InteractionModeRouter router;
    CHECK(router.update("ОТКРОЙ РЕПОЗИТОРИЙ И ПОМОГИ ИСПРАВИТЬ КОД") == InteractionMode::Programming);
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
void manual_mode_can_be_set() {
    InteractionModeRouter router;
    router.set_current(InteractionMode::Programming);
    CHECK(router.current() == InteractionMode::Programming);
    CHECK(InteractionModeRouter::id(router.current()) == "programming");
    CHECK(InteractionModeRouter::system_instruction(router.current()).find("программирование") != std::string_view::npos);
}
}
int main() {
    starts_in_diagnostics();
    switches_to_social_and_stays_there();
    switches_to_programming_with_uppercase_cyrillic();
    diagnostics_override_social();
    ambiguous_text_keeps_current_mode();
    manual_mode_can_be_set();
    if (failures) return 1;
    std::cout << "Interaction mode router tests passed\n";
    return 0;
}

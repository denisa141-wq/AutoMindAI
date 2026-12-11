#include "ai/conversation_turn_coordinator.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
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
#define CHECK(expression) check((expression), #expression, __LINE__)

void valid_lifecycle() {
    ConversationTurnCoordinator turns;
    CHECK(turns.begin("turn-1"));
    CHECK(turns.transition("turn-1", ConversationTurnState::Transcribing));
    CHECK(turns.transition("turn-1", ConversationTurnState::Thinking));
    CHECK(turns.transition("turn-1", ConversationTurnState::Speaking));
    CHECK(turns.complete("turn-1"));
    CHECK(!turns.is_current("turn-1"));
    CHECK(turns.cancellation_requested("turn-1"));
    CHECK(turns.snapshot().state == ConversationTurnState::Completed);
}

void rejects_invalid_transitions_and_duplicate_ids() {
    ConversationTurnCoordinator turns;
    CHECK(!turns.begin(""));
    CHECK(turns.begin("turn-1"));
    CHECK(!turns.begin("turn-2"));
    CHECK(!turns.transition("turn-1", ConversationTurnState::Speaking));
    CHECK(!turns.transition("stale-turn", ConversationTurnState::Transcribing));
    CHECK(turns.fail("turn-1"));
    CHECK(!turns.transition("turn-1", ConversationTurnState::Thinking));
    CHECK(turns.begin("turn-2"));
}

void interruption_rejects_stale_events() {
    ConversationTurnCoordinator turns;
    CHECK(turns.begin("turn-old"));
    CHECK(turns.transition("turn-old", ConversationTurnState::Transcribing));
    CHECK(turns.transition("turn-old", ConversationTurnState::Thinking));
    CHECK(turns.transition("turn-old", ConversationTurnState::Speaking));
    CHECK(turns.interrupt("turn-old"));
    CHECK(turns.cancellation_requested("turn-old"));
    CHECK(!turns.accept_event("turn-old", 1));
    CHECK(turns.begin("turn-new"));
    CHECK(!turns.accept_event("turn-old", 2));
    CHECK(!turns.is_current("turn-old"));
    CHECK(turns.is_current("turn-new"));
}

void event_sequences_are_monotonic() {
    ConversationTurnCoordinator turns;
    CHECK(turns.begin("turn-seq"));
    CHECK(turns.accept_event("turn-seq", 1));
    CHECK(turns.accept_event("turn-seq", 3));
    CHECK(!turns.accept_event("turn-seq", 3));
    CHECK(!turns.accept_event("turn-seq", 2));
    CHECK(!turns.accept_event("turn-seq", 0));
    CHECK(turns.snapshot().last_event_sequence == 3);
}

void concurrent_snapshot_and_events() {
    ConversationTurnCoordinator turns;
    CHECK(turns.begin("turn-concurrent"));
    std::vector<std::thread> readers;
    for (int i = 0; i < 6; ++i) {
        readers.emplace_back([&turns] {
            for (int n = 0; n < 1000; ++n) {
                (void)turns.snapshot();
                (void)turns.is_current("turn-concurrent");
            }
        });
    }
    for (auto& reader : readers) reader.join();
    CHECK(turns.snapshot().state == ConversationTurnState::Listening);
}
}

int main() {
    valid_lifecycle();
    rejects_invalid_transitions_and_duplicate_ids();
    interruption_rejects_stale_events();
    event_sequences_are_monotonic();
    concurrent_snapshot_and_events();
    if (failures != 0) {
        std::cerr << failures << " conversation turn tests failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All conversation turn coordinator tests passed\n";
    return EXIT_SUCCESS;
}

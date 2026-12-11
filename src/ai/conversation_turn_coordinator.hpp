#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace automind::ai {

enum class ConversationTurnState {
    Idle,
    Listening,
    Transcribing,
    Thinking,
    Speaking,
    Interrupted,
    Cancelled,
    Completed,
    Failed
};

struct ConversationTurnSnapshot {
    std::string turn_id;
    ConversationTurnState state{ConversationTurnState::Idle};
    std::uint64_t last_event_sequence{0};
    std::uint64_t revision{0};
    bool cancellation_requested{false};
};

// Thread-safe authority for one active conversational turn.
// It deliberately contains no Qt, model-provider or transport dependencies.
class ConversationTurnCoordinator final {
public:
    bool begin(std::string turn_id);
    bool transition(const std::string& turn_id, ConversationTurnState next);
    bool interrupt(const std::string& turn_id);
    bool cancel(const std::string& turn_id);
    bool complete(const std::string& turn_id);
    bool fail(const std::string& turn_id);

    // Accepts only strictly increasing event sequence numbers for the active turn.
    bool accept_event(const std::string& turn_id, std::uint64_t sequence);
    bool is_current(const std::string& turn_id) const;
    bool cancellation_requested(const std::string& turn_id) const;
    ConversationTurnSnapshot snapshot() const;

    static bool is_terminal(ConversationTurnState state) noexcept;

private:
    static bool can_transition(ConversationTurnState from,
                               ConversationTurnState to) noexcept;

    mutable std::mutex mutex_;
    ConversationTurnSnapshot current_;
};

} // namespace automind::ai

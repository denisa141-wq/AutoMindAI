#include "ai/conversation_turn_coordinator.hpp"

#include <utility>

namespace automind::ai {

bool ConversationTurnCoordinator::is_terminal(ConversationTurnState state) noexcept {
    return state == ConversationTurnState::Interrupted ||
           state == ConversationTurnState::Cancelled ||
           state == ConversationTurnState::Completed ||
           state == ConversationTurnState::Failed;
}

bool ConversationTurnCoordinator::can_transition(
    ConversationTurnState from, ConversationTurnState to) noexcept {
    if (is_terminal(from) || from == ConversationTurnState::Idle) return false;
    if (to == ConversationTurnState::Interrupted ||
        to == ConversationTurnState::Cancelled ||
        to == ConversationTurnState::Failed) return true;

    switch (from) {
    case ConversationTurnState::Listening:
        return to == ConversationTurnState::Transcribing;
    case ConversationTurnState::Transcribing:
        return to == ConversationTurnState::Thinking;
    case ConversationTurnState::Thinking:
        return to == ConversationTurnState::Speaking ||
               to == ConversationTurnState::Completed;
    case ConversationTurnState::Speaking:
        return to == ConversationTurnState::Completed;
    case ConversationTurnState::Idle:
    case ConversationTurnState::Interrupted:
    case ConversationTurnState::Cancelled:
    case ConversationTurnState::Completed:
    case ConversationTurnState::Failed:
        return false;
    }
    return false;
}

bool ConversationTurnCoordinator::begin(std::string turn_id) {
    if (turn_id.empty()) return false;
    std::lock_guard lock(mutex_);
    if (current_.state != ConversationTurnState::Idle &&
        !is_terminal(current_.state)) return false;

    current_.turn_id = std::move(turn_id);
    current_.state = ConversationTurnState::Listening;
    current_.last_event_sequence = 0;
    current_.cancellation_requested = false;
    ++current_.revision;
    return true;
}

bool ConversationTurnCoordinator::transition(
    const std::string& turn_id, ConversationTurnState next) {
    std::lock_guard lock(mutex_);
    if (turn_id.empty() || turn_id != current_.turn_id ||
        !can_transition(current_.state, next)) return false;
    current_.state = next;
    if (is_terminal(next)) current_.cancellation_requested = true;
    ++current_.revision;
    return true;
}

bool ConversationTurnCoordinator::interrupt(const std::string& turn_id) {
    return transition(turn_id, ConversationTurnState::Interrupted);
}

bool ConversationTurnCoordinator::cancel(const std::string& turn_id) {
    return transition(turn_id, ConversationTurnState::Cancelled);
}

bool ConversationTurnCoordinator::complete(const std::string& turn_id) {
    return transition(turn_id, ConversationTurnState::Completed);
}

bool ConversationTurnCoordinator::fail(const std::string& turn_id) {
    return transition(turn_id, ConversationTurnState::Failed);
}

bool ConversationTurnCoordinator::accept_event(
    const std::string& turn_id, std::uint64_t sequence) {
    std::lock_guard lock(mutex_);
    if (turn_id.empty() || turn_id != current_.turn_id ||
        is_terminal(current_.state) || sequence == 0 ||
        sequence <= current_.last_event_sequence) return false;
    current_.last_event_sequence = sequence;
    ++current_.revision;
    return true;
}

bool ConversationTurnCoordinator::is_current(const std::string& turn_id) const {
    std::lock_guard lock(mutex_);
    return !turn_id.empty() && turn_id == current_.turn_id &&
           !is_terminal(current_.state);
}

bool ConversationTurnCoordinator::cancellation_requested(
    const std::string& turn_id) const {
    std::lock_guard lock(mutex_);
    return !turn_id.empty() && turn_id == current_.turn_id &&
           current_.cancellation_requested;
}

ConversationTurnSnapshot ConversationTurnCoordinator::snapshot() const {
    std::lock_guard lock(mutex_);
    return current_;
}

} // namespace automind::ai

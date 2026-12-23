#include "backup/backup_operation_gate.hpp"

#include <cassert>
#include <atomic>
#include <thread>

using automind::backup::BackupOperationGate;

namespace {
void verify_recursive_acquisition(BackupOperationGate& gate) {
    auto nested = gate.try_acquire();
    assert(nested.has_value());
    assert(nested->owns_lock());
}
} // namespace

int main() {
    BackupOperationGate gate;
    auto first = gate.acquire();
    assert(first.owns_lock());

    std::atomic<bool> other_thread_was_blocked{false};
    std::thread contender([&] {
        auto attempt = gate.try_acquire();
        other_thread_was_blocked.store(!attempt.has_value());
    });
    contender.join();
    assert(other_thread_was_blocked.load());

    // Recursive acquisition supports nested manager calls such as restore -> verify.
    verify_recursive_acquisition(gate);
    first.unlock();

    auto after_release = gate.try_acquire();
    assert(after_release.has_value());
    assert(after_release->owns_lock());
    return 0;
}

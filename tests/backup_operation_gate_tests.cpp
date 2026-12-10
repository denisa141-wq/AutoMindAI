#include "backup/backup_operation_gate.hpp"

#include <cassert>

using automind::backup::BackupOperationGate;

int main() {
    BackupOperationGate gate;
    auto first = gate.acquire();
    assert(first.owns_lock());

    // Recursive acquisition supports nested manager calls such as restore -> verify.
    auto nested = gate.try_acquire();
    assert(nested.has_value());
    assert(nested->owns_lock());

    nested.reset();
    first.unlock();

    auto after_release = gate.try_acquire();
    assert(after_release.has_value());
    assert(after_release->owns_lock());
    return 0;
}

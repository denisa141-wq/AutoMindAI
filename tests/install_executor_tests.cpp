#include "installer/install_executor.hpp"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <vector>

using namespace automind::installer;

static InstallOperations successful(std::vector<int>& calls) {
    return {
        [&] { calls.push_back(1); return true; },
        [&] { calls.push_back(2); return true; },
        [&] { calls.push_back(3); return true; },
        [&] { calls.push_back(4); return true; },
        [&] { calls.push_back(5); return true; },
        [&] { calls.push_back(6); return true; },
        [&] { calls.push_back(7); return true; },
        [&] { calls.push_back(8); return true; }
    };
}

int main() {
    InstallExecutor executor;
    {
        InstallTransaction tx;
        std::vector<int> calls;
        auto ops = successful(calls);
        assert(executor.execute(tx, ops) == InstallResult::Committed);
        assert(tx.stage() == TransactionStage::Committed);
        assert((calls == std::vector<int>{1, 2, 3, 4, 5, 6, 7}));
    }
    for (int fail_at = 1; fail_at <= 7; ++fail_at) {
        InstallTransaction tx;
        std::vector<int> calls;
        auto ops = successful(calls);
        auto fail = [&, fail_at](int step) {
            calls.push_back(step);
            return step != fail_at;
        };
        ops.resolve = [&] { return fail(1); };
        ops.download = [&] { return fail(2); };
        ops.verify = [&] { return fail(3); };
        ops.stage = [&] { return fail(4); };
        ops.install = [&] { return fail(5); };
        ops.health_check = [&] { return fail(6); };
        ops.commit = [&] { return fail(7); };
        ops.rollback = [&] { calls.push_back(8); return true; };
        assert(executor.execute(tx, ops) == InstallResult::OperationFailed);
        assert(tx.stage() == TransactionStage::RolledBack);
        assert(calls.back() == 8);
    }
    {
        InstallTransaction tx;
        std::vector<int> calls;
        auto ops = successful(calls);
        ops.commit = []() -> bool { throw std::runtime_error("commit failed"); };
        ops.rollback = [&] { calls.push_back(8); return true; };
        assert(executor.execute(tx, ops) == InstallResult::OperationFailed);
        assert(tx.stage() == TransactionStage::RolledBack);
        assert(calls.back() == 8);
        assert(std::count(calls.begin(), calls.end(), 8) == 1);
    }
    {
        InstallTransaction tx;
        std::vector<int> calls;
        auto ops = successful(calls);
        ops.verify = []() -> bool { throw std::runtime_error("verify failed"); };
        ops.rollback = [&] { calls.push_back(8); return false; };
        assert(executor.execute(tx, ops) == InstallResult::RollbackFailed);
        assert(tx.stage() == TransactionStage::Failed);
        assert(std::count(calls.begin(), calls.end(), 8) == 1);
    }
    {
        InstallTransaction tx;
        std::vector<int> calls;
        auto ops = successful(calls);
        ops.stage = {};
        assert(executor.execute(tx, ops) == InstallResult::InvalidOperations);
        assert(tx.stage() == TransactionStage::Created);
        assert(calls.empty());
    }
    return 0;
}

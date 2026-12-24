#pragma once
#include "sync/sync_event.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace automind::sync {
struct SyncQueueResult { bool success{false}; std::string error; };
// Persistent single-process outbox for already-signed events. Remote acknowledgement
// removes an event only after durable server acceptance; sequence numbers never rewind.
class DurableSyncQueue final {
public:
 DurableSyncQueue(std::filesystem::path file_path, std::string device_id,
                  std::shared_ptr<const SyncEventSecurityVerifier> verifier);
 SyncQueueResult load();
 SyncQueueResult enqueue(SyncEvent event);
 SyncQueueResult acknowledge(const std::vector<std::string>& event_ids);
 [[nodiscard]] std::vector<SyncEvent> pending(std::size_t limit=100) const;
 [[nodiscard]] std::uint64_t last_sequence() const;
 [[nodiscard]] std::size_t pending_count() const;
private:
 SyncQueueResult save_locked() const;
 std::filesystem::path file_path_;
 std::string device_id_;
 std::shared_ptr<const SyncEventSecurityVerifier> verifier_;
 mutable std::mutex mutex_;
 std::uint64_t last_sequence_{0};
 std::vector<SyncEvent> pending_;
};
} // namespace automind::sync

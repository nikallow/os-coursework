#include "server/messages.hpp"

#include <cstring>

#include "ipc/synchronization.hpp"

namespace messenger {

ErrorCode MessageStore::add(uint32_t sender, uint32_t recipient, const Request& request) {
    for (auto& entry : entries_) {
        if (entry.occupied) {
            continue;
        }

        const uint64_t deadline_ms = now_ms() + request.delay_ms + (request.delay_ms != 0 ? 1 : 0);

        entry.id = next_id_++;
        entry.sender = sender;
        entry.recipient = recipient;
        entry.deadline_ms = deadline_ms;
        entry.text_size = request.text_size;
        std::memcpy(entry.text, request.text, request.text_size);
        entry.occupied = true;

        return ErrorCode::Ok;
    }

    return ErrorCode::GlobalPendingFull;
}

uint32_t MessageStore::find_earliest_ready_for_recipient(uint32_t recipient, uint64_t cutoff_ms) const {
    uint32_t best = kMaxPendingMessages;

    for (uint32_t i = 0; i < kMaxPendingMessages; ++i) {
        const auto& message = entries_[i];

        if (!message.occupied || message.recipient != recipient || message.deadline_ms > cutoff_ms) {
            continue;
        }

        if (best == kMaxPendingMessages || message.deadline_ms < entries_[best].deadline_ms ||
            (message.deadline_ms == entries_[best].deadline_ms && message.id < entries_[best].id)) {
            best = i;
        }
    }

    return best;
}

uint64_t MessageStore::next_deadline(uint64_t cutoff_ms, uint64_t wake_ms) const {
    for (const auto& message : entries_) {
        if (message.occupied && message.deadline_ms > cutoff_ms && message.deadline_ms < wake_ms) {
            wake_ms = message.deadline_ms;
        }
    }

    return wake_ms;
}

void MessageStore::remove_at(uint32_t idx) { entries_[idx].occupied = false; }

}

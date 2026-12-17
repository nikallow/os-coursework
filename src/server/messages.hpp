#pragma once

#include "ipc/protocol.hpp"

namespace messenger {

struct PendingMessage {
    bool occupied;
    uint64_t id;
    uint32_t sender;
    uint32_t recipient;
    uint64_t deadline_ms;
    uint32_t text_size;
    char text[kMaxMessageSize];
};

class MessageStore {
   public:
    ErrorCode add(uint32_t sender, uint32_t recipient, const Request& request);
    uint32_t find_earliest_ready_for_recipient(uint32_t recipient, uint64_t cutoff_ms) const;
    uint64_t next_deadline(uint64_t cutoff_ms, uint64_t wake_ms) const;
    void remove_at(uint32_t idx);

    const PendingMessage& at(uint32_t idx) const { return entries_[idx]; }

   private:
    PendingMessage entries_[kMaxPendingMessages]{};
    uint64_t next_id_{1U};
};

}

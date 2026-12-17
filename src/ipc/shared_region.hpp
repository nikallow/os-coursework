#pragma once

#include <pthread.h>
#include <semaphore.h>

#include <cstdint>

#include "ipc/protocol.hpp"

namespace messenger {

struct InboxQueue {
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    InboxMessage items[kInboxCapacity];
};

struct ClientSlot {
    pthread_mutex_t mutex;
    sem_t reply_sem;
    sem_t inbox_sem;
    SlotState state;
    uint64_t generation;
    MailboxState mailbox;
    Request request;
    ErrorCode reply;
    InboxQueue inbox;
};

struct SharedRegion {
    bool ready;
    sem_t server_notification;
    ClientSlot slots[kMaxClients];
};

inline bool is_valid_inbox(const InboxQueue& q) {
    return q.head < kInboxCapacity && q.tail < kInboxCapacity && q.count <= kInboxCapacity &&
           q.tail == (q.head + q.count) % kInboxCapacity;
}

inline bool inbox_push(InboxQueue& q, const InboxMessage& message) {
    if (!is_valid_inbox(q) || q.count == kInboxCapacity) {
        return false;
    }

    q.items[q.tail] = message;
    q.tail = (q.tail + 1U) % kInboxCapacity;
    ++q.count;

    return true;
}

inline bool inbox_pop(InboxQueue& q, InboxMessage& message) {
    if (!is_valid_inbox(q) || q.count == 0) {
        return false;
    }

    message = q.items[q.head];
    q.head = (q.head + 1U) % kInboxCapacity;
    --q.count;

    return true;
}

inline void reset_slot_data(ClientSlot& slot) {
    slot.mailbox = MailboxState::Empty;
    slot.request = {};
    slot.reply = ErrorCode::Ok;
    slot.inbox = {};
}

inline void recycle_slot(ClientSlot& slot) {
    reset_slot_data(slot);
    ++slot.generation;
    slot.state = SlotState::Free;
}

inline void publish_reply(ClientSlot& slot, ErrorCode reply) {
    slot.reply = reply;
    slot.mailbox = MailboxState::Reply;
}

}

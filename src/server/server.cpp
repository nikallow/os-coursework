#include "server/server.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace messenger {

Server::~Server() { shutdown(); }

bool Server::start() {
    for (auto& user : slot_users_) {
        user = kMaxUsers;
    }

    return shm_.create();
}

bool Server::lock_slot(uint32_t idx, SlotMutexGuard& guard) {
    ClientSlot& slot = shm_.region()->slots[idx];
    const int rc = guard.try_lock(slot);

    if (rc == EBUSY) {
        return false;
    }

    if (rc != 0 && rc != EOWNERDEAD) {
        std::_Exit(1);
    }

    if (slot.state == SlotState::Broken ||
        (slot.state != SlotState::Free && !shm_.slot_has_client(idx))) {
        slot_users_[idx] = kMaxUsers;
        recycle_slot(slot);
    }

    return true;
}

bool Server::deliver_messages(uint64_t cutoff) {
    auto& region = *shm_.region();
    bool progress = false;

    for (uint32_t idx = 0; idx < kMaxClients; ++idx) {
        const uint32_t recipient = slot_users_[idx];

        if (recipient == kMaxUsers) {
            continue;
        }

        ClientSlot& slot = region.slots[idx];
        SlotMutexGuard guard;

        if (!lock_slot(idx, guard) || slot.state != SlotState::Active) {
            continue;
        }

        bool published = false;

        while (slot.inbox.count < kInboxCapacity) {
            const uint32_t pos = messages_.find_earliest_ready_for_recipient(recipient, cutoff);

            if (pos == kMaxPendingMessages) {
                break;
            }

            const PendingMessage& pending = messages_.at(pos);
            InboxMessage message{};
            const char* const sender = users_.get_login(pending.sender);

            if (sender == nullptr) {
                std::fprintf(stderr, "Invalid sender in message store\n");
                break;
            }

            std::memcpy(message.sender, sender, kLoginSize);
            message.text_size = pending.text_size;
            std::memcpy(message.text, pending.text, pending.text_size);

            if (!inbox_push(slot.inbox, message)) {
                break;
            }

            messages_.remove_at(pos);
            published = true;
        }

        guard.unlock();

        if (published) {
            progress = true;
            notify(slot.inbox_sem);
        }
    }

    return progress;
}

bool Server::run(const volatile sig_atomic_t* stop_flag) {
    auto& region = *shm_.region();

    while (!*stop_flag) {
        if (!sem_drain(region.server_notification)) {
            return false;
        }

        const bool requests = process_requests();
        const uint64_t cutoff = now_ms();
        const bool delivered = deliver_messages(cutoff);

        if (!requests && !delivered) {
            const uint64_t wake = messages_.next_deadline(cutoff, cutoff + kServerPollMs);

            if (!sem_wait_until(region.server_notification, wake)) {
                return false;
            }
        }
    }

    return true;
}

void Server::shutdown() {
    auto* const region = shm_.region();

    if (region == nullptr) {
        return;
    }

    for (auto& slot : region->slots) {
        SlotMutexGuard guard;
        const int rc = guard.lock_until(slot, now_ms() + kLockTimeoutMs);

        if (rc != 0 && rc != EOWNERDEAD) {
            continue;
        }

        if (slot.state != SlotState::Free) {
            if (slot.state != SlotState::Closing) {
                slot.state = SlotState::Closing;
                slot.mailbox = MailboxState::Empty;
            }

            guard.unlock();
            notify(slot.reply_sem);
            notify(slot.inbox_sem);
        }
    }

    shm_.shutdown();
}

}

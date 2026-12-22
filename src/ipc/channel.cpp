#include "ipc/channel.hpp"

#include <algorithm>
#include <cerrno>

#include "ipc/shared_region.hpp"
#include "ipc/synchronization.hpp"
#include "ipc/validation.hpp"

namespace messenger {

namespace {

constexpr CallResult kUnknown{.error = "Request outcome unknown; closing", .fatal = true};
constexpr CallResult kBroken{.error = "IPC channel broken", .fatal = true};

bool stopped(const volatile sig_atomic_t* flag) { return flag != nullptr && *flag != 0; }

}

bool ClientChannel::attach() { return memory_.attach(); }

CallResult ClientChannel::connect(const char* login, const volatile sig_atomic_t* stop) {
    auto& region = *memory_.region();
    const uint64_t deadline = now_ms() + kRequestTimeoutMs;

    for (uint32_t i = 0; i < kMaxClients; ++i) {
        if (stopped(stop)) {
            return {.error = "Interrupted"};
        }

        ClientSlot& slot = region.slots[i];
        SlotMutexGuard guard;
        const int rc = guard.try_lock(slot);

        if (rc != 0 || slot.state != SlotState::Free || !memory_.claim_slot(i)) {
            continue;
        }

        reset_slot_data(slot);
        ++slot.generation;
        slot.state = SlotState::Connecting;
        handle_ = {.slot_index = i, .generation = slot.generation};

        slot.request.type = RequestType::Connect;
        copy_login(slot.request.login, login);
        slot.mailbox = MailboxState::Request;

        guard.unlock();
        notify(region.server_notification);

        return wait_reply(RequestType::Connect, deadline, stop);
    }

    return {.error = "No free client slots"};
}

CallResult ClientChannel::call(const Request& request, uint64_t timeout_ms) {
    auto& region = *memory_.region();
    ClientSlot& slot = region.slots[handle_.slot_index];
    const uint64_t deadline = now_ms() + timeout_ms;

    SlotMutexGuard guard;
    const int rc = guard.lock_until(slot, deadline);

    if (rc == ETIMEDOUT) {
        return {.error = "Timed out before publishing request (not sent)"};
    }

    if (rc != 0 || slot.generation != handle_.generation || slot.state != SlotState::Active ||
        slot.mailbox != MailboxState::Empty) {
        return kBroken;
    }

    if (now_ms() >= deadline) {
        return {.error = "Timed out before publishing request (not sent)"};
    }

    slot.request = request;
    slot.mailbox = MailboxState::Request;

    guard.unlock();
    notify(region.server_notification);

    return wait_reply(request.type, deadline, nullptr);
}

CallResult ClientChannel::wait_reply(RequestType type, uint64_t deadline, const volatile sig_atomic_t* stop) {
    ClientSlot& slot = memory_.region()->slots[handle_.slot_index];
    const SlotState waiting = type == RequestType::Connect ? SlotState::Connecting : SlotState::Active;
    const SlotState expected = type == RequestType::Disconnect ? SlotState::Closing : SlotState::Active;

    while (true) {
        if (!sem_drain(slot.reply_sem)) {
            return kUnknown;
        }

        {
            SlotMutexGuard guard;
            const int rc = guard.lock_until(slot, std::min(deadline, now_ms() + kLockTimeoutMs));

            if (rc == 0) {
                if (slot.generation != handle_.generation) {
                    return kUnknown;
                }

                if (slot.mailbox == MailboxState::Reply) {
                    const ErrorCode reply = slot.reply;
                    slot.mailbox = MailboxState::Empty;

                    if (reply != ErrorCode::Ok) {
                        return {.error = error_code_to_string(reply)};
                    }

                    return slot.state == expected ? CallResult{} : kUnknown;
                }

                if (slot.state != waiting || slot.mailbox != MailboxState::Request) {
                    return kUnknown;
                }
            } else if (rc != ETIMEDOUT) {
                return kUnknown;
            }
        }

        const uint64_t now = now_ms();

        if (now >= deadline || stopped(stop)) {
            return kUnknown;
        }

        if (!sem_wait_until(slot.reply_sem, std::min(deadline, now + kInboxPollMs))) {
            return kUnknown;
        }
    }
}

ReceiveResult ClientChannel::receive() {
    auto& region = *memory_.region();
    ClientSlot& slot = region.slots[handle_.slot_index];

    if (!sem_drain(slot.inbox_sem)) {
        return {.status = ReceiveStatus::Broken};
    }

    ReceiveResult result{};
    bool was_full = false;

    {
        SlotMutexGuard guard;
        const int rc = guard.lock_until(slot, now_ms() + kLockTimeoutMs);

        if (rc == 0) {
            if (slot.generation != handle_.generation) {
                return {.status = ReceiveStatus::Broken};
            }

            if (slot.state == SlotState::Closing) {
                return {.status = ReceiveStatus::Closed};
            }

            if (slot.state != SlotState::Active) {
                return {.status = ReceiveStatus::Broken};
            }

            if (slot.inbox.count > 0) {
                was_full = slot.inbox.count == kInboxCapacity;

                if (!inbox_pop(slot.inbox, result.message)) {
                    return {.status = ReceiveStatus::Broken};
                }

                result.status = ReceiveStatus::Message;
            }
        } else if (rc != ETIMEDOUT) {
            return {.status = ReceiveStatus::Broken};
        }
    }

    if (result.status == ReceiveStatus::Message) {
        if (was_full) {
            notify(region.server_notification);
        }

        return result;
    }

    if (!sem_wait_until(slot.inbox_sem, now_ms() + kInboxPollMs)) {
        return {.status = ReceiveStatus::Broken};
    }

    return result;
}

void ClientChannel::wake_receiver() {
    if (handle_.slot_index < kMaxClients) {
        notify(memory_.region()->slots[handle_.slot_index].inbox_sem);
    }
}

void ClientChannel::release_slot() {
    if (handle_.slot_index >= kMaxClients) {
        return;
    }

    auto& region = *memory_.region();
    ClientSlot& slot = region.slots[handle_.slot_index];
    SlotMutexGuard guard;
    const int rc = guard.lock_until(slot, now_ms() + kRequestTimeoutMs);

    if (rc == 0 && slot.generation == handle_.generation) {
        if (slot.state == SlotState::Closing) {
            recycle_slot(slot);
        } else if (slot.state != SlotState::Free) {
            // The server clears its user mapping before making this slot reusable.
            slot.state = SlotState::Broken;
        }
    }

    guard.unlock();
    notify(region.server_notification);
}

void ClientChannel::detach() {
    memory_.detach();
    handle_ = {.slot_index = kMaxClients, .generation = 0};
}

}

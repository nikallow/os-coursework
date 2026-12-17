#include "server/server.hpp"

#include "ipc/validation.hpp"

namespace messenger {

ErrorCode Server::connect_request(uint32_t idx, ClientSlot& slot) {
    const Request& request = slot.request;

    if (request.type != RequestType::Connect || !validate_login(request.login)) {
        return ErrorCode::InvalidLogin;
    }

    uint32_t user_id = users_.find_by_login(request.login);

    if (user_id != kMaxUsers) {
        for (const uint32_t active : slot_users_) {
            if (active == user_id) {
                return ErrorCode::LoginInUse;
            }
        }
    } else {
        user_id = users_.add(request.login);

        if (user_id == kMaxUsers) {
            return ErrorCode::UserRegistryFull;
        }
    }

    slot_users_[idx] = user_id;
    slot.state = SlotState::Active;

    return ErrorCode::Ok;
}

ErrorCode Server::handle_request(uint32_t idx, ClientSlot& slot) {
    const Request& request = slot.request;

    if (slot.state == SlotState::Connecting) {
        const ErrorCode reply = connect_request(idx, slot);

        if (reply != ErrorCode::Ok) {
            slot.state = SlotState::Closing;
        }

        return reply;
    }

    if (request.type == RequestType::Disconnect) {
        slot_users_[idx] = kMaxUsers;
        slot.state = SlotState::Closing;

        return ErrorCode::Ok;
    }

    if (request.type != RequestType::Send || slot_users_[idx] == kMaxUsers) {
        return ErrorCode::InvalidRequest;
    }

    if (!validate_login(request.recipient)) {
        return ErrorCode::InvalidLogin;
    }

    if (request.text_size == 0) {
        return ErrorCode::EmptyMessage;
    }

    if (request.text_size > kMaxMessageSize) {
        return ErrorCode::MessageTooLarge;
    }

    if (request.delay_ms > kMaxDelayMs) {
        return ErrorCode::DelayTooLarge;
    }

    const uint32_t recipient = users_.find_by_login(request.recipient);

    if (recipient == kMaxUsers) {
        return ErrorCode::UnknownRecipient;
    }

    return messages_.add(slot_users_[idx], recipient, request);
}

bool Server::process_requests() {
    auto& region = *shm_.region();
    bool progress = false;

    for (uint32_t idx = 0; idx < kMaxClients; ++idx) {
        ClientSlot& slot = region.slots[idx];
        SlotMutexGuard guard;

        if (!lock_slot(idx, guard) || slot.mailbox != MailboxState::Request ||
            (slot.state != SlotState::Connecting && slot.state != SlotState::Active)) {
            continue;
        }

        const ErrorCode reply = handle_request(idx, slot);
        const bool closing = slot.state == SlotState::Closing;

        publish_reply(slot, reply);
        progress = true;

        guard.unlock();
        notify(slot.reply_sem);

        if (closing) {
            notify(slot.inbox_sem);
        }
    }

    return progress;
}

}

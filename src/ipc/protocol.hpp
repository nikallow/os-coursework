#pragma once

#include <cstdint>

#include "ipc/config.hpp"

namespace messenger {

enum class RequestType : uint32_t { None, Connect, Disconnect, Send };
enum class SlotState : uint32_t { Free, Connecting, Active, Closing, Broken };
enum class MailboxState : uint32_t { Empty, Request, Reply };

enum class ErrorCode : uint32_t {
    Ok,
    InvalidRequest,
    InvalidLogin,
    LoginInUse,
    UserRegistryFull,
    UnknownRecipient,
    MessageTooLarge,
    EmptyMessage,
    DelayTooLarge,
    GlobalPendingFull,
};

struct Request {
    RequestType type;
    char login[kLoginSize];
    char recipient[kLoginSize];
    uint64_t delay_ms;
    uint32_t text_size;
    char text[kMaxMessageSize];
};

struct InboxMessage {
    char sender[kLoginSize];
    uint32_t text_size;
    char text[kMaxMessageSize];
};

struct SessionHandle {
    uint32_t slot_index;
    uint64_t generation;
};

inline const char* error_code_to_string(ErrorCode code) {
    switch (code) {
        case ErrorCode::Ok:
            return "Ok";
        case ErrorCode::InvalidRequest:
            return "Invalid request";
        case ErrorCode::InvalidLogin:
            return "Invalid login";
        case ErrorCode::LoginInUse:
            return "Login is already in use";
        case ErrorCode::UserRegistryFull:
            return "User registry is full";
        case ErrorCode::UnknownRecipient:
            return "Unknown recipient";
        case ErrorCode::MessageTooLarge:
            return "Message exceeds maximum size";
        case ErrorCode::EmptyMessage:
            return "Message text is empty";
        case ErrorCode::DelayTooLarge:
            return "Delay exceeds 24 hours";
        case ErrorCode::GlobalPendingFull:
            return "Server pending message store is full";
    }

    return "Unknown error";
}

}

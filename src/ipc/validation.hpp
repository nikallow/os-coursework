#pragma once

#include <cstring>

#include "ipc/protocol.hpp"

namespace messenger {

inline bool is_login_char(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
}

inline bool validate_login(const char* login) {
    if (login == nullptr) {
        return false;
    }

    size_t len = 0;

    while (len < kLoginSize && login[len] != '\0') {
        if (!is_login_char(login[len])) {
            return false;
        }

        ++len;
    }

    return len > 0 && len < kLoginSize;
}

// The caller has validated the source login.
inline void copy_login(char (&dst)[kLoginSize], const char* src) {
    std::memset(dst, 0, sizeof(dst));
    std::memcpy(dst, src, std::strlen(src));
}

}

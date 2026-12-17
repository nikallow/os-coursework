#include "server/users.hpp"

#include <cstring>

#include "ipc/validation.hpp"

namespace messenger {

uint32_t UserRegistry::find_by_login(const char* login) const {
    for (uint32_t i = 0; i < count_; ++i) {
        if (std::strcmp(users_[i], login) == 0) {
            return i;
        }
    }

    return kMaxUsers;
}

uint32_t UserRegistry::add(const char* login) {
    if (count_ == kMaxUsers) {
        return kMaxUsers;
    }

    const uint32_t user_id = count_;
    copy_login(users_[user_id], login);
    ++count_;

    return user_id;
}

const char* UserRegistry::get_login(uint32_t user_id) const {
    return user_id < count_ ? users_[user_id] : nullptr;
}

}

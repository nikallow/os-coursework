#pragma once

#include "ipc/config.hpp"

namespace messenger {

class UserRegistry {
   public:
    uint32_t find_by_login(const char* login) const;
    uint32_t add(const char* login);
    const char* get_login(uint32_t user_id) const;

   private:
    char users_[kMaxUsers][kLoginSize]{};
    uint32_t count_{0};
};

}

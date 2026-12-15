#pragma once

#include <cstdint>
#include <string>

namespace api {
void registerExchangeEvents();
void exchangeChanged(const std::string &book, const std::string &owner, const std::string &partner,
                     const std::string &sender = {}, std::int64_t messageId = 0, bool entry = false);
}

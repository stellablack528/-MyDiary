#include "Api.h"

#include <strings.h>

using namespace api;

class AuthFilter final : public HttpCoroFilter<AuthFilter, false> {
public:
    Task<HttpResponsePtr> doFilter(const HttpRequestPtr &request) override {
        const auto &header = request->getHeader("authorization");
        if (header.size() != 71 || strncasecmp(header.c_str(), "Bearer ", 7) != 0 ||
            !lowerHex(std::string_view(header).substr(7), 64)) {
            co_return problem(k401Unauthorized, "invalid_token");
        }
        const auto hash = tokenHash(std::string_view(header).substr(7));
        const auto rows = co_await db()->execSqlCoro(
            "SELECT id, expires_at FROM guests WHERE token_hash = ? AND expires_at > unixepoch()", hash);
        if (rows.empty()) co_return problem(k401Unauthorized, "invalid_token");
        request->attributes()->insert("guestId", rows[0]["id"].as<std::string>());
        request->attributes()->insert("guestExpires", rows[0]["expires_at"].as<std::int64_t>());
        co_return HttpResponsePtr{};
    }
};

void api::registerAuthFilter() {
    app().registerFilter(std::make_shared<AuthFilter>());
}

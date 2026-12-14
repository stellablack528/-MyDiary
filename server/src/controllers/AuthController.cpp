#include "Api.h"

using namespace api;

class AuthController final : public HttpController<AuthController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AuthController::createGuest, "/api/v1/auth/guest", Post);
    METHOD_LIST_END

    Task<HttpResponsePtr> createGuest(HttpRequestPtr request) {
        static RateLimit limiter;
        limiter.check(request->getPeerAddr().toIp(), 24);

        const auto id = randomHex<16>();
        const auto token = randomHex<32>();
        const auto hash = tokenHash(token);
        const auto rows = co_await db()->execSqlCoro(
            "INSERT INTO guests(id, token_hash, expires_at) VALUES(?, ?, unixepoch() + 7776000)"
            " RETURNING expires_at", id, hash);

        Json::Value data;
        data["guestId"] = id;
        data["token"] = token;
        data["expiresAt"] = Json::Int64(rows[0]["expires_at"].as<std::int64_t>());
        co_return json(data, k201Created);
    }
};

void api::registerAuth() {
    app().registerController(std::make_shared<AuthController>());
}

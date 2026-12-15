#include "Api.h"
#include "ExchangeEvents.h"

#include <drogon/WebSocketController.h>
#include <algorithm>
#include <atomic>
#include <vector>

namespace {
using namespace api;
using namespace std::chrono;

struct Session {
    std::string guest;
    std::int64_t expires;
    steady_clock::time_point lastTyping;
    steady_clock::time_point lastPing;
    std::atomic<bool> checking = false;
    trantor::TimerId expirationTimer = 0;
};

bool valid(const Session &session) {
    return session.expires > duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::mutex connectionsMutex;
std::unordered_map<std::string, std::vector<std::weak_ptr<WebSocketConnection>>> connections;

void notify(const std::string &user, const Json::Value &data) {
    if (user.empty()) return;
    std::vector<WebSocketConnectionPtr> targets;
    {
        std::lock_guard lock(connectionsMutex);
        const auto it = connections.find(user);
        if (it == connections.end()) return;
        for (const auto &weak : it->second) {
            if (auto socket = weak.lock()) targets.push_back(std::move(socket));
        }
    }
    for (const auto &socket : targets) {
        if (valid(socket->getContextRef<Session>())) socket->sendJson(data);
        else socket->shutdown();
    }
}

class ExchangeEvents final : public WebSocketController<ExchangeEvents, false> {
public:
    WS_PATH_LIST_BEGIN
    WS_PATH_ADD("/api/v1/exchange/events", Get, "AuthFilter");
    WS_PATH_LIST_END

    void handleNewConnection(const HttpRequestPtr &request, const WebSocketConnectionPtr &socket) override {
        auto session = std::make_shared<Session>();
        session->guest = guest(request);
        session->expires = request->attributes()->get<std::int64_t>("guestExpires");
        socket->setContext(session);
        bool admitted = false;
        {
            std::lock_guard lock(connectionsMutex);
            auto &sessions = connections[session->guest];
            std::erase_if(sessions, [](const auto &weak) { return weak.expired(); });
            if (sessions.size() < 8) {
                sessions.emplace_back(socket);
                admitted = true;
            }
        }
        if (!admitted) {
            socket->shutdown();
            return;
        }
        socket->setPingMessage("exchange", seconds(30));
        const auto lifetime = session->expires -
            duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
        session->expirationTimer = trantor::EventLoop::getEventLoopOfCurrentThread()->runAfter(
            static_cast<double>(std::max<std::int64_t>(1, lifetime)),
            [weak = std::weak_ptr<WebSocketConnection>(socket)] {
                if (const auto connection = weak.lock()) connection->shutdown();
            });
    }

    void handleNewMessage(const WebSocketConnectionPtr &socket, std::string &&text,
                          const WebSocketMessageType &type) override {
        if (type != WebSocketMessageType::Text || text.size() > 160) return;
        const auto session = socket->getContext<Session>();
        if (!valid(*session)) {
            socket->shutdown();
            return;
        }
        const auto now = steady_clock::now();
        Json::Value data;
        Json::Reader reader;
        if (!reader.parse(text, data, false) || !data.isObject() || !data["type"].isString()) return;
        const auto messageType = data["type"].asString();
        if (messageType == "ping") {
            if (!data["nonce"].isString() || !lowerHex(data["nonce"].asString(), 32) ||
                now - session->lastPing < seconds(1)) return;
            session->lastPing = now;
            Json::Value pong;
            pong["type"] = "pong";
            pong["nonce"] = data["nonce"];
            socket->sendJson(pong);
            return;
        }
        if (messageType != "typing" || !data["bookId"].isString() ||
            session->checking || now - session->lastTyping < milliseconds(700)) return;
        const auto book = data["bookId"].asString();
        if (!lowerHex(book, 32)) return;
        session->lastTyping = now;
        session->checking = true;
        async_run([socket, session, book]() -> Task<> {
            try {
                const auto rows = co_await db()->execSqlCoro(
                    "SELECT CASE WHEN owner_id = ?2 THEN partner_id ELSE owner_id END AS peer"
                    " FROM books WHERE id = ?1 AND (owner_id = ?2 OR partner_id = ?2)"
                    " AND partner_id IS NOT NULL AND archived_at IS NULL", book, session->guest);
                if (!rows.empty() && socket->connected() && valid(*session)) {
                    Json::Value event;
                    event["type"] = "typing";
                    event["bookId"] = book;
                    notify(rows[0]["peer"].as<std::string>(), event);
                }
            } catch (const std::exception &) {
                LOG_WARN << "Exchange typing lookup failed";
            }
            session->checking = false;
        });
    }

    void handleConnectionClosed(const WebSocketConnectionPtr &socket) override {
        const auto session = socket->getContext<Session>();
        if (!session) return;
        if (session->expirationTimer)
            trantor::EventLoop::getEventLoopOfCurrentThread()->invalidateTimer(session->expirationTimer);
        std::lock_guard lock(connectionsMutex);
        const auto it = connections.find(session->guest);
        if (it == connections.end()) return;
        std::erase_if(it->second, [&socket](const auto &weak) {
            const auto other = weak.lock();
            return !other || other == socket;
        });
        if (it->second.empty()) connections.erase(it);
    }
};
}

void api::registerExchangeEvents() {
    app().registerController(std::make_shared<ExchangeEvents>());
}

void api::exchangeChanged(const std::string &book, const std::string &owner, const std::string &partner,
                          const std::string &sender, std::int64_t messageId, bool entry) {
    Json::Value event;
    event["type"] = "changed";
    event["bookId"] = book;
    if (messageId) {
        event["messageId"] = Json::Int64(messageId);
        event["kind"] = entry ? "entry" : "note";
    }
    event["incoming"] = !sender.empty() && sender != owner;
    notify(owner, event);
    event["incoming"] = !sender.empty() && sender != partner;
    notify(partner, event);
}

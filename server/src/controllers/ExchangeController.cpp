#include "Api.h"
#include "ExchangeEvents.h"
#include "WordFilter.h"

#include <algorithm>
#include <charconv>

using namespace api;

namespace {
constexpr char memberBook[] = "SELECT * FROM books WHERE id = ?1 AND (owner_id = ?2 OR partner_id = ?2)";

void notifyBook(const orm::Row &row) {
    exchangeChanged(row["id"].as<std::string>(), row["owner_id"].as<std::string>(),
                    row["partner_id"].isNull() ? std::string{} : row["partner_id"].as<std::string>());
}

Json::Value describeBook(const orm::Row &row, const std::string &user) {
    Json::Value value;
    const bool archived = !row["archived_at"].isNull();
    const bool paired = !row["partner_id"].isNull();
    const bool owner = row["owner_id"].as<std::string>() == user;
    value["id"] = row["id"].as<std::string>();
    value["mode"] = row["mode"].as<std::string>();
    value["mood"] = row["mood"].as<std::string>();
    value["state"] = archived ? "archived" : paired ? "active" : "waiting";
    value["myTurn"] = paired && !archived && row["turn_id"].as<std::string>() == user;
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    if (owner && !paired && !archived && !row["invite"].isNull()) {
        const auto expires = row["invite_until"].as<std::int64_t>();
        value["inviteExpired"] = expires <= now;
        if (expires > now) value["invite"] = row["invite"].as<std::string>();
    }
    return value;
}

Task<HttpResponsePtr> matchState(std::string user) {
    const auto rows = co_await db()->execSqlCoro(
        "SELECT q.book_id, q.mood FROM match_queue q LEFT JOIN books b ON b.id = q.book_id"
        " WHERE q.guest_id = ? AND ((q.book_id IS NULL AND q.queued_at > unixepoch() - 900)"
        " OR (q.book_id IS NOT NULL AND b.archived_at IS NULL))", user);
    Json::Value data;
    if (rows.empty()) {
        data["state"] = "idle";
    } else {
        data["mood"] = rows[0]["mood"].as<std::string>();
        if (rows[0]["book_id"].isNull()) {
            data["state"] = "queued";
        } else {
            data["state"] = "matched";
            data["bookId"] = rows[0]["book_id"].as<std::string>();
        }
    }
    co_return json(data);
}

void requireBookId(const std::string &id) {
    if (!lowerHex(id, 32)) throw Error(k404NotFound, "book_not_found");
}

Task<HttpResponsePtr> sendMessage(HttpRequestPtr request, std::string id, bool note) {
    requireBookId(id);
    const auto &data = body(request);
    const auto text = field(data, "body", note ? 480 : 20000);
    const auto operation = field(data, "operationId", 32);
    if (!lowerHex(operation, 32)) throw Error(k400BadRequest, "invalid_input");
    const auto color = note ? field(data, "color", 8) : std::string{};
    if (note && color != "peach" && color != "sage" && color != "cream" && color != "lilac") {
        throw Error(k400BadRequest, "invalid_input");
    }
    const auto user = guest(request);
    const std::string kind = note ? "note" : "entry";
    const int blocked = matchesAnonymousWord(text) ? 1 : 0;

    // The INSERT and turn trigger run in one statement. Duplicate requests retain
    // the original message and do not advance the turn twice.
    const auto inserted = co_await db()->execSqlCoro(
        "INSERT INTO messages(book_id, guest_id, operation_id, kind, body, color)"
        " SELECT id, ?2, ?3, ?4, ?5, ?6 FROM books WHERE id = ?1 AND archived_at IS NULL"
        " AND partner_id IS NOT NULL AND (owner_id = ?2 OR partner_id = ?2)"
        " AND (?4 = 'note' OR turn_id = ?2) AND (?7 = 0 OR mode <> 'anonymous')"
        " ON CONFLICT(book_id, guest_id, operation_id) DO NOTHING RETURNING id,"
        " (SELECT owner_id FROM books WHERE books.id = ?1) AS owner,"
        " (SELECT partner_id FROM books WHERE books.id = ?1) AS partner",
        id, user, operation, kind, text, color, blocked);
    Json::Value reply;
    if (!inserted.empty()) {
        const auto messageId = inserted[0]["id"].as<std::int64_t>();
        reply["id"] = Json::Int64(messageId);
        exchangeChanged(id, inserted[0]["owner"].as<std::string>(),
                        inserted[0]["partner"].as<std::string>(), user, messageId, !note);
        co_return json(reply, k201Created);
    }

    const auto prior = co_await db()->execSqlCoro(
        "SELECT id, kind, body, color FROM messages WHERE book_id = ? AND guest_id = ? AND operation_id = ?",
        id, user, operation);
    if (!prior.empty()) {
        const auto row = prior[0];
        if (row["kind"].as<std::string>() != kind || row["body"].as<std::string>() != text ||
            row["color"].as<std::string>() != color) {
            throw Error(k409Conflict, "operation_reused");
        }
        reply["id"] = Json::Int64(row["id"].as<std::int64_t>());
        co_return json(reply);
    }

    const auto book = co_await db()->execSqlCoro(memberBook, id, user);
    if (book.empty()) throw Error(k404NotFound, "book_not_found");
    if (!book[0]["archived_at"].isNull()) throw Error(k409Conflict, "archived");
    if (book[0]["partner_id"].isNull()) throw Error(k409Conflict, "waiting_for_partner");
    if (!note && book[0]["turn_id"].as<std::string>() != user)
        throw Error(k409Conflict, "not_your_turn");
    if (blocked && book[0]["mode"].as<std::string>() == "anonymous")
        throw Error(k422UnprocessableEntity, "anonymous_content_blocked");
    // A concurrent state change can invalidate the original insert predicate.
    throw Error(k503ServiceUnavailable, "try_again");
}
} // namespace

class ExchangeController final : public HttpController<ExchangeController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ExchangeController::create, "/api/v1/exchange/create", Post, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::join, "/api/v1/exchange/join", Post, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::list, "/api/v1/exchange/books", Get, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::enqueue, "/api/v1/exchange/match", Post, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::match, "/api/v1/exchange/match", Get, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::cancelMatch, "/api/v1/exchange/match", Delete, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::messages, "/api/v1/exchange/{1}/messages", Get, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::submit, "/api/v1/exchange/{1}/entries", Post, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::notes, "/api/v1/exchange/notes", Post, "AuthFilter");
    ADD_METHOD_TO(ExchangeController::archive, "/api/v1/exchange/{1}/archive", Post, "AuthFilter");
    METHOD_LIST_END

    Task<HttpResponsePtr> create(HttpRequestPtr request) {
        static RateLimit limiter;
        const auto user = guest(request);
        limiter.check(user, 12);
        std::string operation = randomHex<16>();
        if (!request->body().empty()) {
            const auto &data = body(request);
            if (data.isMember("operationId")) {
                operation = field(data, "operationId", 32);
                if (!lowerHex(operation, 32)) throw Error(k400BadRequest, "invalid_input");
            }
        }
        const auto id = randomHex<16>();
        co_await db()->execSqlCoro(
            "UPDATE books SET invite = NULL WHERE invite IS NOT NULL AND invite_until <= unixepoch()");
        for (int attempt = 0; attempt < 8; ++attempt) {
            const auto invite = inviteCode();
            const auto rows = co_await db()->execSqlCoro(
                "INSERT INTO books(id, owner_id, turn_id, mode, invite, invite_until, create_operation_id)"
                " VALUES(?1, ?2, ?2, 'friends', ?3, unixepoch() + 86400, ?4)"
                " ON CONFLICT DO NOTHING RETURNING *", id, user, invite, operation);
            if (!rows.empty()) {
                notifyBook(rows[0]);
                co_return json(describeBook(rows[0], user), k201Created);
            }
            const auto prior = co_await db()->execSqlCoro(
                "SELECT * FROM books WHERE owner_id = ? AND create_operation_id = ?", user, operation);
            if (!prior.empty()) co_return json(describeBook(prior[0], user));
        }
        throw Error(k503ServiceUnavailable, "try_again");
    }

    Task<HttpResponsePtr> join(HttpRequestPtr request) {
        const auto invite = field(body(request), "code", 6);
        if (invite.size() != 6 || invite.find_first_not_of("0123456789") != invite.npos) {
            throw Error(k400BadRequest, "invalid_invite_format");
        }
        static RateLimit byUser, byPeer;
        const auto user = guest(request);
        byUser.check(user, 8);
        byPeer.check(request->getPeerAddr().toIp(), 30);
        const auto rows = co_await db()->execSqlCoro(
            "UPDATE books SET partner_id = ?2 WHERE invite = ?1 AND owner_id <> ?2"
            " AND invite_until > unixepoch() AND archived_at IS NULL"
            " AND (partner_id IS NULL OR partner_id = ?2) RETURNING *", invite, user);
        if (rows.empty()) throw Error(k404NotFound, "invite_unavailable");
        notifyBook(rows[0]);
        co_return json(describeBook(rows[0], user));
    }

    Task<HttpResponsePtr> list(HttpRequestPtr request) {
        const auto user = guest(request);
        const auto rows = co_await db()->execSqlCoro(
            "SELECT b.*, COALESCE((SELECT MAX(m.id) FROM messages m WHERE m.book_id = b.id"
            " AND m.guest_id <> ?1 AND m.kind = 'entry'), 0) AS latest_incoming"
            " FROM books b WHERE owner_id = ?1 OR partner_id = ?1"
            " ORDER BY (archived_at IS NOT NULL), created_at DESC, id", user);
        Json::Value data;
        data["books"] = Json::Value(Json::arrayValue);
        for (const auto &row : rows) {
            auto book = describeBook(row, user);
            book["latestIncomingEntryId"] = Json::Int64(row["latest_incoming"].as<std::int64_t>());
            data["books"].append(std::move(book));
        }
        co_return json(data);
    }

    Task<HttpResponsePtr> enqueue(HttpRequestPtr request) {
        const auto mood = field(body(request), "mood", 16);
        constexpr std::array<std::string_view, 6> moods = {
            "happy", "calm", "hopeful", "tired", "sad", "ordinary"
        };
        if (std::ranges::find(moods, mood) == moods.end()) throw Error(k400BadRequest, "invalid_mood");
        const auto user = guest(request);
        static RateLimit limiter;
        limiter.check(user, 12);
        co_await db()->execSqlCoro(
            "INSERT INTO match_queue(guest_id, mood, queued_at) VALUES(?1, ?2, unixepoch())"
            " ON CONFLICT(guest_id) DO UPDATE SET mood = excluded.mood,"
            " queued_at = CASE WHEN match_queue.mood = excluded.mood"
            " AND match_queue.book_id IS NULL AND match_queue.queued_at > unixepoch() - 900"
            " THEN match_queue.queued_at ELSE excluded.queued_at END, book_id = NULL"
            " WHERE match_queue.book_id IS NULL OR EXISTS"
            " (SELECT 1 FROM books WHERE id = match_queue.book_id AND archived_at IS NOT NULL)",
            user, mood);

        // Both candidates must still be queued when the INSERT executes.
        // The trigger reserves both candidates atomically with creating the book.
        const auto id = randomHex<16>();
        const auto made = co_await db()->execSqlCoro(
            "INSERT INTO books(id, owner_id, partner_id, turn_id, mode, mood)"
            " SELECT ?1, other.guest_id, mine.guest_id, other.guest_id, 'anonymous', mine.mood"
            " FROM match_queue mine JOIN match_queue other ON other.mood = mine.mood"
            " JOIN guests g ON other.guest_id = g.id"
            " WHERE mine.guest_id = ?2 AND mine.book_id IS NULL AND other.book_id IS NULL"
            " AND other.guest_id <> ?2 AND other.queued_at > unixepoch() - 900"
            " AND mine.queued_at > unixepoch() - 900 AND g.expires_at > unixepoch()"
            " ORDER BY other.queued_at, other.guest_id LIMIT 1 RETURNING *", id, user);
        if (!made.empty()) notifyBook(made[0]);
        co_return co_await matchState(user);
    }

    Task<HttpResponsePtr> match(HttpRequestPtr request) {
        co_return co_await matchState(guest(request));
    }

    Task<HttpResponsePtr> cancelMatch(HttpRequestPtr request) {
        const auto user = guest(request);
        co_await db()->execSqlCoro("DELETE FROM match_queue WHERE guest_id = ? AND book_id IS NULL", user);
        co_return co_await matchState(user);
    }

    Task<HttpResponsePtr> messages(HttpRequestPtr request, std::string id) {
        requireBookId(id);
        const auto user = guest(request);
        const auto value = request->getParameter("after");
        std::int64_t after = 0;
        if (!value.empty()) {
            const auto end = value.data() + value.size();
            const auto [ptr, error] = std::from_chars(value.data(), end, after);
            if (error != std::errc{} || ptr != end || after < 0) throw Error(k400BadRequest, "invalid_cursor");
        }
        const auto book = co_await db()->execSqlCoro(memberBook, id, user);
        if (book.empty()) throw Error(k404NotFound, "book_not_found");
        const auto rows = co_await db()->execSqlCoro(
            "SELECT id, guest_id, kind, body, color, created_at, operation_id FROM messages"
            " WHERE book_id = ? AND id > ? ORDER BY id LIMIT 101", id, after);
        Json::Value data;
        data["book"] = describeBook(book[0], user);
        data["messages"] = Json::Value(Json::arrayValue);
        data["hasMore"] = rows.size() > 100;
        const auto size = std::min<std::size_t>(rows.size(), 100);
        for (std::size_t i = 0; i < size; ++i) {
            const auto row = rows[i];
            Json::Value message;
            after = row["id"].as<std::int64_t>();
            message["id"] = Json::Int64(after);
            message["mine"] = row["guest_id"].as<std::string>() == user;
            if (message["mine"].asBool()) message["operationId"] = row["operation_id"].as<std::string>();
            message["kind"] = row["kind"].as<std::string>();
            message["body"] = row["body"].as<std::string>();
            message["color"] = row["color"].as<std::string>();
            message["createdAt"] = Json::Int64(row["created_at"].as<std::int64_t>());
            data["messages"].append(std::move(message));
        }
        data["cursor"] = Json::Int64(after);
        co_return json(data);
    }

    Task<HttpResponsePtr> submit(HttpRequestPtr request, std::string id) {
        co_return co_await sendMessage(request, std::move(id), false);
    }

    Task<HttpResponsePtr> notes(HttpRequestPtr request) {
        co_return co_await sendMessage(request, field(body(request), "bookId", 32), true);
    }

    Task<HttpResponsePtr> archive(HttpRequestPtr request, std::string id) {
        requireBookId(id);
        const auto user = guest(request);
        const auto rows = co_await db()->execSqlCoro(
            "UPDATE books SET archived_at = COALESCE(archived_at, unixepoch()), invite = NULL"
            " WHERE id = ?1 AND (owner_id = ?2 OR partner_id = ?2) RETURNING *", id, user);
        if (rows.empty()) throw Error(k404NotFound, "book_not_found");
        notifyBook(rows[0]);
        co_return json(describeBook(rows[0], user));
    }
};

void api::registerExchange() {
    app().registerController(std::make_shared<ExchangeController>());
}

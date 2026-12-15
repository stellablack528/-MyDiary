#include "Api.h"
#include "CapsuleVault.h"
#include "crypto/AesGcm.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <openssl/crypto.h>

namespace {
using namespace api;
using namespace std::chrono;
std::string masterKey;

struct File {
    int fd;
    ~File() { if (fd >= 0) close(fd); }
};

void writeKeyFile(const std::filesystem::path &path) {
    const auto key = aes_gcm::randomBytes(aes_gcm::keySize);
    auto temporary = path.string() + ".XXXXXX";
    File file{mkstemp(temporary.data())};
    if (file.fd < 0) throw std::runtime_error("Cannot create the capsule vault key file");

    std::size_t offset = 0;
    while (offset < key.size()) {
        const auto n = write(file.fd, key.data() + offset, key.size() - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        offset += static_cast<std::size_t>(n);
    }
    const bool complete = offset == key.size() && fsync(file.fd) == 0;
    const bool installed = complete && (link(temporary.c_str(), path.c_str()) == 0 || errno == EEXIST);
    unlink(temporary.c_str());
    if (!installed) throw std::runtime_error("Cannot persist the capsule vault key");
    File directory{::open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
    if (directory.fd < 0 || fsync(directory.fd) != 0)
        throw std::runtime_error("Cannot sync the capsule vault key directory");
}

std::string fromHex(std::string_view text) {
    const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    std::string bytes(text.size() / 2, '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(nibble(text[2 * i]) * 16 + nibble(text[2 * i + 1]));
    return bytes;
}

std::int64_t unlockTime(const std::string &date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-')
        throw Error(k400BadRequest, "invalid_capsule_date");
    const auto digits = [&date](std::size_t start, std::size_t count) {
        unsigned value = 0;
        for (const char c : std::string_view(date).substr(start, count)) {
            if (c < '0' || c > '9') throw Error(k400BadRequest, "invalid_capsule_date");
            value = value * 10 + (c - '0');
        }
        return value;
    };
    const auto y = digits(0, 4);
    const year_month_day day{year(static_cast<int>(y)), month(digits(5, 2)), std::chrono::day(digits(8, 2))};
    if (y < 2000 || !day.ok()) throw Error(k400BadRequest, "invalid_capsule_date");
    // Calendar dates use midnight at UTC+08:00.
    return duration_cast<seconds>((sys_days(day) - hours(8)).time_since_epoch()).count();
}

std::string wrapContext(const std::string &id, const std::string &claimHash, std::int64_t unlockAt) {
    return "soulharbor:capsule-key:v1:" + id + ":" + claimHash + ":" + std::to_string(unlockAt);
}

std::string claimFor(const Json::Value &data, const std::string &id) {
    if (!lowerHex(id, 32)) throw Error(k404NotFound, "capsule_not_found");
    const auto claim = field(data, "claim", 64);
    if (!lowerHex(claim, 64)) throw Error(k400BadRequest, "invalid_input");
    return tokenHash(claim);
}

std::string unwrap(const std::string &wrapped, const std::string &context) {
    if (!lowerHex(wrapped, (aes_gcm::nonceSize + aes_gcm::keySize + aes_gcm::tagSize) * 2))
        throw std::runtime_error("invalid wrapped capsule key");
    const auto key = aes_gcm::open(masterKey, fromHex(wrapped), context);
    if (!key || key->size() != aes_gcm::keySize) throw std::runtime_error("capsule key authentication failed");
    return *key;
}

void requireVaultTransport(const HttpRequestPtr &request) {
    if (!request->isOnSecureConnection() && !request->getPeerAddr().isLoopbackIp())
        throw Error(k403Forbidden, "capsule_requires_tls");
}

class CapsuleController final : public HttpController<CapsuleController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(CapsuleController::deposit, "/api/v1/capsules/{1}/seal", Post);
    ADD_METHOD_TO(CapsuleController::release, "/api/v1/capsules/{1}/release", Post);
    METHOD_LIST_END

    Task<HttpResponsePtr> deposit(HttpRequestPtr request, std::string id) {
        requireVaultTransport(request);
        static RateLimit limiter;
        limiter.check(request->getPeerAddr().toIp(), 60);
        const auto &data = body(request);
        if (data.size() != 3) throw Error(k400BadRequest, "invalid_input");
        const auto claimHash = claimFor(data, id);
        const auto unlockAt = unlockTime(field(data, "unlockOn", 10));
        const auto encoded = field(data, "key", 64);
        if (!lowerHex(encoded, 64)) throw Error(k400BadRequest, "invalid_input");
        const auto key = fromHex(encoded);
        const auto context = wrapContext(id, claimHash, unlockAt);
        const auto wrapped = aes_gcm::seal(masterKey, key, context);
        const auto inserted = co_await db()->execSqlCoro(
            "INSERT INTO capsule_keys(id, claim_hash, unlock_at, wrapped_key)"
            " SELECT ?1, ?2, ?3, ?4 WHERE ?3 > unixepoch()"
            " ON CONFLICT(id) DO NOTHING RETURNING id",
            id, claimHash, unlockAt, hex(reinterpret_cast<const unsigned char *>(wrapped.data()), wrapped.size()));
        Json::Value result;
        result["unlockAt"] = Json::Int64(unlockAt);
        if (!inserted.empty()) co_return json(result, k201Created);

        const auto prior = co_await db()->execSqlCoro(
            "SELECT unlock_at, wrapped_key FROM capsule_keys WHERE id = ? AND claim_hash = ?", id, claimHash);
        if (prior.empty()) {
            const auto now = system_clock::to_time_t(system_clock::now());
            if (unlockAt <= now) throw Error(k400BadRequest, "invalid_capsule_date");
            throw Error(k409Conflict, "capsule_conflict");
        }
        if (prior[0]["unlock_at"].as<std::int64_t>() != unlockAt)
            throw Error(k409Conflict, "capsule_conflict");
        const auto previous = unwrap(prior[0]["wrapped_key"].as<std::string>(), context);
        if (CRYPTO_memcmp(previous.data(), key.data(), aes_gcm::keySize) != 0)
            throw Error(k409Conflict, "capsule_conflict");
        co_return json(result);
    }

    Task<HttpResponsePtr> release(HttpRequestPtr request, std::string id) {
        requireVaultTransport(request);
        static RateLimit limiter;
        limiter.check(request->getPeerAddr().toIp(), 120);
        const auto &data = body(request);
        if (data.size() != 1) throw Error(k400BadRequest, "invalid_input");
        const auto claimHash = claimFor(data, id);
        const auto rows = co_await db()->execSqlCoro(
            "SELECT unlock_at, wrapped_key, unixepoch() AS now FROM capsule_keys"
            " WHERE id = ? AND claim_hash = ?", id, claimHash);
        if (rows.empty()) throw Error(k404NotFound, "capsule_not_found");
        const auto unlockAt = rows[0]["unlock_at"].as<std::int64_t>();
        if (rows[0]["now"].as<std::int64_t>() < unlockAt)
            throw Error(k423Locked, "capsule_locked");
        const auto key = unwrap(rows[0]["wrapped_key"].as<std::string>(), wrapContext(id, claimHash, unlockAt));
        Json::Value result;
        result["key"] = hex(reinterpret_cast<const unsigned char *>(key.data()), key.size());
        result["unlockAt"] = Json::Int64(unlockAt);
        result["utcMs"] = Json::Int64(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
        co_return json(result);
    }
};
}

void api::initializeCapsuleVault(const std::filesystem::path &keyFile, bool existingCapsules) {
    if (!std::filesystem::exists(keyFile) && !existingCapsules) writeKeyFile(keyFile);
    File file{::open(keyFile.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
    struct stat info{};
    if (file.fd < 0 || fstat(file.fd, &info) != 0 || !S_ISREG(info.st_mode) ||
        (info.st_mode & 0077) != 0 || info.st_size != aes_gcm::keySize)
        throw std::runtime_error("Capsule vault requires its original 32-byte key with private permissions");
    masterKey.resize(aes_gcm::keySize);
    std::size_t offset = 0;
    while (offset < masterKey.size()) {
        const auto n = read(file.fd, masterKey.data() + offset, masterKey.size() - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error("Cannot read capsule vault key");
        offset += static_cast<std::size_t>(n);
    }
}

void api::registerCapsuleVault() {
    app().registerController(std::make_shared<CapsuleController>());
}

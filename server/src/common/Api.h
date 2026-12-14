#pragma once

#include <drogon/drogon.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace api {
using namespace drogon;

class Error : public std::runtime_error {
public:
    Error(HttpStatusCode status, std::string code)
        : std::runtime_error(std::move(code)), status(status) {}
    HttpStatusCode status;
};

inline HttpResponsePtr json(const Json::Value &data, HttpStatusCode status = k200OK) {
    auto response = HttpResponse::newHttpJsonResponse(data);
    response->setStatusCode(status);
    response->addHeader("Cache-Control", "no-store");
    return response;
}

inline HttpResponsePtr problem(HttpStatusCode status, const std::string &code) {
    Json::Value data;
    data["error"] = code;
    auto response = json(data, status);
    if (status == k401Unauthorized) {
        response->addHeader("WWW-Authenticate", "Bearer");
    }
    return response;
}

inline const Json::Value &body(const HttpRequestPtr &request) {
    const auto &data = request->getJsonObject();
    if (!data || !data->isObject()) throw Error(k400BadRequest, "invalid_json");
    return *data;
}

inline std::string field(const Json::Value &data, const char *name, std::size_t limit) {
    auto value = data[name];
    if (!value.isString()) throw Error(k400BadRequest, "invalid_input");
    auto text = value.asString();
    if (text.size() > limit || text.find('\0') != std::string::npos ||
        text.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw Error(k400BadRequest, "invalid_input");
    }
    return text;
}

inline std::string hex(const unsigned char *bytes, std::size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        result.push_back(digits[bytes[i] >> 4]);
        result.push_back(digits[bytes[i] & 15]);
    }
    return result;
}

inline bool lowerHex(std::string_view text, std::size_t size) {
    return text.size() == size && text.find_first_not_of("0123456789abcdef") == text.npos;
}

inline void randomBytes(unsigned char *buffer, int count) {
    if (RAND_bytes(buffer, count) != 1) throw std::runtime_error("secure RNG failed");
}

template <std::size_t N> std::string randomHex() {
    std::array<unsigned char, N> bytes;
    randomBytes(bytes.data(), bytes.size());
    return hex(bytes.data(), bytes.size());
}

inline std::string tokenHash(std::string_view token) {
    std::array<unsigned char, 32> bytes;
    if (!EVP_Digest(token.data(), token.size(), bytes.data(), nullptr, EVP_sha256(), nullptr)) {
        throw std::runtime_error("SHA-256 failed");
    }
    return hex(bytes.data(), bytes.size());
}

inline std::string inviteCode() {
    std::uint32_t number;
    do {
        randomBytes(reinterpret_cast<unsigned char *>(&number), sizeof(number));
    } while (number >= 4'294'000'000U);
    return std::to_string(1'000'000 + number % 1'000'000).substr(1);
}

inline auto db() { return app().getDbClient(); }

inline std::string guest(const HttpRequestPtr &request) {
    return request->attributes()->get<std::string>("guestId");
}

// Limit requests from the actual peer. Forwarded headers are not trusted.
class RateLimit {
public:
    void check(const std::string &key, int maximum) {
        using namespace std::chrono;
        const auto now = steady_clock::now();
        std::lock_guard lock(mutex_);
        if (now >= nextCleanup_) {
            std::erase_if(hits_, [now](const auto &entry) { return entry.second.until <= now; });
            nextCleanup_ = now + seconds(30);
        }
        if (hits_.size() >= 16384 && !hits_.contains(key)) {
            throw Error(k429TooManyRequests, "rate_limited");
        }
        auto &bucket = hits_[key];
        if (bucket.until <= now) bucket = {now + minutes(1), 0};
        if (bucket.count >= maximum) throw Error(k429TooManyRequests, "rate_limited");
        ++bucket.count;
    }

private:
    using Clock = std::chrono::steady_clock;
    struct Bucket { Clock::time_point until; int count = 0; };
    std::mutex mutex_;
    Clock::time_point nextCleanup_;
    std::unordered_map<std::string, Bucket> hits_;
};

void registerAuthFilter();
void registerAuth();
void registerExchange();
} // namespace api

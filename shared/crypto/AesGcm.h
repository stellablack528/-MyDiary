#pragma once

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace aes_gcm {
inline constexpr std::size_t keySize = 32, nonceSize = 12, tagSize = 16;

inline std::string randomBytes(std::size_t size) {
    if (size > std::numeric_limits<int>::max()) throw std::length_error("random data too large");
    std::string data(size, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char *>(data.data()), static_cast<int>(size)) != 1)
        throw std::runtime_error("secure RNG failed");
    return data;
}

// Version 1 envelope: 96-bit nonce, ciphertext, 128-bit authentication tag.
inline std::string seal(std::string_view key, std::string_view plaintext, std::string_view aad) {
    if (key.size() != keySize || plaintext.size() > std::numeric_limits<int>::max() - EVP_MAX_BLOCK_LENGTH ||
        aad.size() > std::numeric_limits<int>::max())
        throw std::invalid_argument("invalid AES-GCM input");
    const auto *keyBytes = reinterpret_cast<const unsigned char *>(key.data());
    const auto *plainBytes = reinterpret_cast<const unsigned char *>(plaintext.data());
    const auto *aadBytes = reinterpret_cast<const unsigned char *>(aad.data());
    auto nonce = randomBytes(nonceSize);
    auto output = nonce;
    output.resize(nonceSize + plaintext.size() + EVP_MAX_BLOCK_LENGTH + tagSize);
    auto *cipher = reinterpret_cast<unsigned char *>(output.data() + nonceSize);
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int ignored = 0, written = 0, finalSize = 0;
    if (!ctx ||
        EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, keyBytes,
                           reinterpret_cast<const unsigned char *>(nonce.data())) != 1 ||
        EVP_EncryptUpdate(ctx.get(), nullptr, &ignored, aadBytes, static_cast<int>(aad.size())) != 1 ||
        EVP_EncryptUpdate(ctx.get(), cipher, &written, plainBytes, static_cast<int>(plaintext.size())) != 1 ||
        EVP_EncryptFinal_ex(ctx.get(), cipher + written, &finalSize) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, tagSize, cipher + written + finalSize) != 1)
        throw std::runtime_error("AES-GCM encryption failed");
    output.resize(nonceSize + written + finalSize + tagSize);
    return output;
}

inline std::optional<std::string> open(std::string_view key, std::string_view envelope, std::string_view aad) {
    if (key.size() != keySize || envelope.size() < nonceSize + tagSize ||
        envelope.size() > std::numeric_limits<int>::max() - EVP_MAX_BLOCK_LENGTH ||
        aad.size() > std::numeric_limits<int>::max()) return std::nullopt;
    const auto *bytes = reinterpret_cast<const unsigned char *>(envelope.data());
    const auto cipherSize = static_cast<int>(envelope.size() - nonceSize - tagSize);
    std::string tag(envelope.substr(envelope.size() - tagSize));
    std::string plaintext(cipherSize + EVP_MAX_BLOCK_LENGTH, '\0');
    auto *out = reinterpret_cast<unsigned char *>(plaintext.data());
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int ignored = 0, written = 0, finalSize = 0;
    if (!ctx ||
        EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr,
                           reinterpret_cast<const unsigned char *>(key.data()), bytes) != 1 ||
        EVP_DecryptUpdate(ctx.get(), nullptr, &ignored, reinterpret_cast<const unsigned char *>(aad.data()),
                          static_cast<int>(aad.size())) != 1 ||
        EVP_DecryptUpdate(ctx.get(), out, &written, bytes + nonceSize, cipherSize) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, tagSize, tag.data()) != 1 ||
        EVP_DecryptFinal_ex(ctx.get(), out + written, &finalSize) != 1) {
        OPENSSL_cleanse(plaintext.data(), plaintext.size());
        return std::nullopt;
    }
    plaintext.resize(written + finalSize);
    return plaintext;
}
}

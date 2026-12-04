#pragma once
#include <opendaw/bridge/Protocol.h>
#include <mbedtls/entropy.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <array>

namespace opendaw::bridge::httpIdentity
{
inline constexpr auto header = "X-OpenDAW-Client-Key";
inline constexpr auto variable = "OPENDAW_MCP_CLIENT_KEY";

inline bool isDigest(const juce::String& value)
{ return value.length() == 64 && value.containsOnly("0123456789abcdef"); }

inline bool isReference(const juce::String& value)
{
    return value.startsWith("token-") && value.length() == 38
        && value.substring(6).containsOnly("0123456789abcdef");
}

inline juce::String randomKey()
{
    std::array<unsigned char, 32> bytes{};
    mbedtls_entropy_context entropy;
    mbedtls_entropy_init(&entropy);
    const auto rc = mbedtls_entropy_func(&entropy, bytes.data(), bytes.size());
    mbedtls_entropy_free(&entropy);
    const auto key = rc == 0 ? juce::String::toHexString(bytes.data(), bytes.size(), 0) : juce::String{};
    mbedtls_platform_zeroize(bytes.data(), bytes.size());
    return key;
}

inline juce::String verifier(const juce::String& key)
{
    if (!isDigest(key)) return {};
    std::array<unsigned char, 32> hash{};
    if (mbedtls_sha256(reinterpret_cast<const unsigned char*>(key.toRawUTF8()), 64, hash.data(), 0))
        return {};
    return juce::String::toHexString(hash.data(), hash.size(), 0);
}
}

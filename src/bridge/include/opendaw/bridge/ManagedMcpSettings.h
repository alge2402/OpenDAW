#pragma once
#include <opendaw/bridge/Protocol.h>
#include <array>
#include <charconv>
#include <string_view>

namespace opendaw::bridge::managedMcp
{
enum Mode { local = 1, lan, remote };
enum Transport { automatic = 1, http, https };
inline constexpr auto endpoint = "/qa/streamable-mcp";
inline constexpr auto tokenVariable = "OPENDAW_MCP_HTTP_TOKEN";
inline constexpr auto readinessCommand = "managed_mcp_readiness";

inline bool privateAddress(std::string_view value, bool& loopback)
{
    std::array<unsigned,4> octets{};
    for (std::size_t i = 0; i < octets.size(); ++i)
    {
        const auto dot = value.find('.');
        const auto part = value.substr(0, dot);
        const auto parsed = std::from_chars(part.data(), part.data() + part.size(), octets[i]);
        if (part.empty() || (part.size() > 1 && part.front() == '0') ||
            (dot == value.npos) != (i == 3) || parsed.ec != std::errc{} ||
            parsed.ptr != part.data() + part.size() || octets[i] > 255) return false;
        if (dot != value.npos) value.remove_prefix(dot + 1);
    }
    loopback = octets[0] == 127;
    return loopback || octets[0] == 10 || (octets[0] == 192 && octets[1] == 168) ||
           (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31);
}

inline bool validToken(const juce::String& value)
{
    return value.length() == 64 && value.containsOnly("0123456789abcdef");
}

struct Settings
{
    int mode = local, transport = automatic, port = 48160;
    bool enabled{}, autoStart{}, authentication = true, writable{};
    juce::String address = "127.0.0.1", serverName, certificate, key;

    bool tls() const { return transport == https || (transport == automatic && mode != local); }
    juce::String bind() const { return mode == local ? juce::String("127.0.0.1") : address; }
    juce::String host() const { return serverName.isEmpty() ? bind() : serverName.toLowerCase(); }
    juce::String url() const
    {
        return juce::String(tls() ? "https://" : "http://") + host() + ":" + juce::String(port) + endpoint;
    }

    const char* validate() const
    {
        bool loopback = false;
        if (mode < local || mode > remote || transport < automatic || transport > https ||
            port < 1 || port > 65535) return "CONFIG";
        if (!privateAddress(bind().toStdString(), loopback) || (mode != local && loopback)) return "ADDRESS";
        if (host().length() > 253 || host().isEmpty() ||
            !host().containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.")) return "ADDRESS";
        if (mode == local && !tls() && host() != bind()) return "ADDRESS";
        if (mode == remote && !tls()) return "TLS_REQUIRED";
        if (!authentication && (!loopback || mode != local || tls())) return "AUTH_REQUIRED";
        if (writable && mode != local && (!tls() || !authentication)) return "WRITES_TLS";
        if (tls() && (certificate.isEmpty() || key.isEmpty() || certificate.length() > 1024 ||
                      key.length() > 1024 || !juce::File::isAbsolutePath(certificate) ||
                      !juce::File::isAbsolutePath(key))) return "TLS_FILES";
        return nullptr;
    }

    Json json() const
    {
        return object({{"version",1},{"enabled",enabled},{"autoStart",autoStart},{"mode",mode},
            {"transport",transport},{"port",port},{"address",address},{"serverName",serverName},
            {"authentication",authentication},{"writable",writable},{"certificate",certificate},
            {"key",key},{"tokenReference","profile:mcp-server/token"}});
    }

    static bool parse(const Json& value, Settings& out)
    {
        if (!value.isObject() || !value["version"].isInt() || int(value["version"]) != 1) return false;
        for (const auto* n : {"mode","transport","port"}) if (!value[n].isInt()) return false;
        for (const auto* n : {"enabled","autoStart","authentication","writable"}) if (!value[n].isBool()) return false;
        for (const auto* n : {"address","serverName","certificate","key"})
            if (!value[n].isString() || value[n].toString().length() > 1024) return false;
        out.mode = int(value["mode"]); out.transport = int(value["transport"]); out.port = int(value["port"]);
        out.enabled = bool(value["enabled"]); out.autoStart = bool(value["autoStart"]);
        out.authentication = bool(value["authentication"]); out.writable = bool(value["writable"]);
        out.address = value["address"].toString(); out.serverName = value["serverName"].toString();
        out.certificate = value["certificate"].toString(); out.key = value["key"].toString();
        return true;
    }
};
}

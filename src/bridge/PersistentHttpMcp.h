#pragma once
#include "ClusterSecurity.h"
#include "McpHttpIdentity.h"
#include "McpProfiles.h"
#include <map>

namespace opendaw::bridge
{
// The client keeps the random key. This store holds a verifier and scoped grants.
class PersistentMcpCredentials
{
public:
    static constexpr auto stdioReference = "stdio";
    explicit PersistentMcpCredentials(bool stdio = false) : stdio_(stdio) {}

    void initialise(std::filesystem::path file, juce::String node)
    {
        file_ = std::move(file);
        node_ = std::move(node);
        try
        {
            if (!std::filesystem::exists(file_)) return;
            const auto payload = cluster::detail::readPrivate(file_, true, maxBytes + 4096);
            Json doc;
            if (!decode(juce::String::fromUTF8(payload.data(), int(payload.size())), doc)
                || !doc["version"].isInt() || int(doc["version"]) != 1
                || doc["node"].toString() != node_ || !doc["clients"].isArray() || doc["clients"].size() > maxClients)
                throw std::runtime_error("Invalid MCP client authorization store");
            for (const auto& row : *doc["clients"].getArray())
            {
                if (!valid(row) || findVerifier(row["verifier"].toString()) != records_.end()
                    || !records_.emplace(row["id"].toString(), row).second)
                    throw std::runtime_error("Invalid MCP client authorization record");
            }
        }
        catch (...)
        {
            records_.clear();
            readable_ = false;
        }
    }

    juce::String issue(const juce::String& reference)
    {
        if (!validReference(reference)) return {};
        const auto key = httpIdentity::randomKey();
        const auto verifier = httpIdentity::verifier(key);
        if (verifier.isEmpty())
        {
            error_ = "Secure randomness is unavailable";
            return {};
        }
        auto next = records_;
        if (next.size() >= maxClients)
        {
            const auto stale = std::find_if(next.begin(), next.end(), [&](const auto& item)
            {
                const auto state = credentialState(item.second, reference);
                return state == "revoked" || state == "rotated" || state == "expired";
            });
            if (stale == next.end())
            {
                error_ = "MCP client authorization limit reached";
                return {};
            }
            next.erase(stale);
        }
        const auto id = juce::Uuid().toString();
        next.emplace(id, object({{"id",id},{"verifier",verifier},{"authReference",reference},
            {"label",""},{"status","pending"},{"groups",0},{"profile",McpProfile::make(McpProfile::custom,0,{})},
            {"destructive",false},{"external",false},{"issuedAt",now()},{"approvedAt",juce::int64(0)},
            {"lastUsedAt",juce::int64(0)},{"revokedAt",juce::int64(0)}}));
        return commit(std::move(next)) ? key : juce::String{};
    }

    Json identify(const juce::String& verifier, const juce::String& reference) const
    {
        const auto at = findVerifier(verifier);
        if (at == records_.end())
            return object({{"credentialState",readable_ ? "unknown" : "store_error"}});
        return display(at->second, reference);
    }

    Json status(const juce::String& reference) const
    {
        auto out = array();
        for (const auto& [id,row] : records_) out.append(display(row, reference));
        return out;
    }

    bool saveGrant(const juce::String& id, const juce::String& reference, const juce::String& label,
                   unsigned groups, Json profile, bool destructive, bool external)
    {
        auto next = records_;
        const auto at = next.find(id);
        if (at == next.end() || groups == 0 || (groups & ~191u) || !McpProfile::valid(profile))
            return fail("Select a valid MCP client and at least one action group");
        const auto state = credentialState(at->second, reference);
        if (state != "pending" && state != "active") return fail("MCP client key is no longer valid");
        auto row = at->second.clone();
        auto* fields = row.getDynamicObject();
        if (state == "pending") fields->setProperty("label", label.substring(0,96));
        fields->setProperty("status", "active");
        fields->setProperty("groups", int(groups));
        fields->setProperty("profile", profile);
        fields->setProperty("destructive", destructive);
        fields->setProperty("external", external);
        fields->setProperty("approvedAt", now());
        at->second = row;
        return commit(std::move(next));
    }

    bool revoke(const juce::String& id)
    {
        auto next = records_;
        const auto at = next.find(id);
        if (at == next.end()) return fail("Unknown MCP client authorization");
        markRevoked(at->second);
        return commit(std::move(next));
    }

    bool revokeAll()
    {
        if (records_.empty()) return readable_;
        auto next = records_;
        for (auto& [id,row] : next) markRevoked(row);
        return commit(std::move(next));
    }

    void touch(const juce::String& id)
    {
        const auto at = records_.find(id);
        const auto time = now();
        if (at == records_.end() || time - juce::int64(at->second["lastUsedAt"]) < 60000) return;
        auto next = records_;
        auto row = at->second.clone();
        row.getDynamicObject()->setProperty("lastUsedAt", time);
        next.at(id) = row;
        (void)commit(std::move(next));
    }

    const juce::String& error() const { return error_; }

private:
    using Records = std::map<juce::String, Json>;
    static constexpr int maxClients = 32;
    static constexpr std::size_t maxBytes = 262144;
    static juce::int64 now() { return juce::Time::currentTimeMillis(); }

    Records::const_iterator findVerifier(const juce::String& verifier) const
    {
        if (!httpIdentity::isDigest(verifier)) return records_.end();
        return std::find_if(records_.begin(), records_.end(),
                            [&](const auto& item) { return item.second["verifier"].toString() == verifier; });
    }

    static juce::String credentialState(const Json& row, const juce::String& reference)
    {
        const auto state = row["status"].toString();
        if (state == "revoked") return state;
        if (reference.isEmpty()) return "offline";
        if (row["authReference"].toString() != reference) return "rotated";
        if (state == "pending" && now() - juce::int64(row["issuedAt"]) >= 15 * 60 * 1000)
            return "expired";
        return state;
    }

    static Json display(const Json& row, const juce::String& reference)
    {
        auto publicRow = row.clone();
        publicRow.getDynamicObject()->removeProperty("verifier");
        publicRow.getDynamicObject()->removeProperty("authReference");
        publicRow.getDynamicObject()->setProperty("credentialState", credentialState(row,reference));
        return publicRow;
    }

    bool validReference(const juce::String& value) const
    { return stdio_ ? value == stdioReference : httpIdentity::isReference(value); }

    bool valid(const Json& row) const
    {
        if (!row.isObject() || !row["id"].isString() || juce::Uuid(row["id"].toString()).isNull()
            || !row["verifier"].isString() || !httpIdentity::isDigest(row["verifier"].toString())
            || !row["authReference"].isString() || !validReference(row["authReference"].toString())
            || !row["label"].isString() || row["label"].toString().length() > 96
            || !row["groups"].isInt() || (unsigned(int(row["groups"])) & ~191u)
            || !McpProfile::valid(row["profile"]) || !row["destructive"].isBool() || !row["external"].isBool())
            return false;
        const auto state = row["status"].toString();
        if (state != "pending" && state != "active" && state != "revoked") return false;
        if ((state == "active") != (int(row["groups"]) > 0)) return false;
        for (const auto* key : {"issuedAt","approvedAt","lastUsedAt","revokedAt"})
            if ((!row[key].isInt64() && !row[key].isInt()) || juce::int64(row[key]) < 0) return false;
        return true;
    }

    static void markRevoked(Json& entry)
    {
        if (entry["status"].toString() == "revoked") return;
        entry = entry.clone();
        auto* fields = entry.getDynamicObject();
        fields->setProperty("status", "revoked");
        fields->setProperty("revokedAt", now());
        fields->setProperty("groups", 0);
        fields->setProperty("profile", McpProfile::make(McpProfile::custom,0,{}));
        fields->setProperty("destructive", false);
        fields->setProperty("external", false);
    }

    bool fail(const juce::String& error) { error_ = error; return false; }

    bool commit(Records next)
    {
        if (!readable_) return fail("MCP client authorization store could not be read");
        if (file_.empty()) return fail("No local profile directory");
        auto list = array();
        for (const auto& [id,row] : next) list.append(row);
        const auto bytes = encode(object({{"version",1},{"node",node_},{"clients",list}}));
        if (bytes.getNumBytesAsUTF8() > maxBytes) return fail("MCP client authorization store limit exceeded");
        try
        {
            cluster::detail::secureDirectory(file_.parent_path());
            cluster::detail::writePrivate(file_, bytes.toStdString(), true);
        }
        catch (const std::exception& e) { return fail(juce::String::fromUTF8(e.what())); }
        records_ = std::move(next);
        error_.clear();
        return true;
    }

    std::filesystem::path file_;
    juce::String node_, error_;
    Records records_;
    bool readable_ = true;
    bool stdio_{};
};
}

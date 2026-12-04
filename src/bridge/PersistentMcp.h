#pragma once
#include "ClusterSecurity.h"
#include <opendaw/bridge/Protocol.h>
#include <opendaw/model/ProjectState.h>
#include <map>
#include "McpProfiles.h"
namespace opendaw::bridge
{
// Local GUI is the only mutator. No secret or session capability is persisted.
class PersistentMcp
{
public:
    void initialise(std::filesystem::path path,juce::String node)
    {
        path_=std::move(path);node_=std::move(node);clients_.clear();peers_.clear();automatic_=false;options_=Json{};present_=std::filesystem::exists(path_);
        if(!present_)return;
        try
        {
            Json value;if(!decode(juce::String::fromUTF8(cluster::detail::readPrivate(path_,false,60000).c_str()),value) || int(value["version"])!=1 || value["node"].toString()!=node_ || !value["automatic"].isBool() || !value["clients"].isArray() || !value["peers"].isArray() || value["clients"].size()>16 || value["peers"].size()>64)return;
            std::map<juce::String,Json> clients,peers;
            for(const auto& row:*value["clients"].getArray()){const auto key=clientKey(row);if(key.isEmpty() || !groups(row) || !clients.emplace(key,row.clone()).second)return;}
            for(const auto& row:*value["peers"].getArray()){if(!peerValid(row) || !groups(row) || !peers.emplace(row["peer"].toString(),row.clone()).second)return;}
            if(value.hasProperty("options") && !validOptions(value["options"]))return;
            clients_=std::move(clients);peers_=std::move(peers);automatic_=bool(value["automatic"]);options_=value["options"].clone();
        }catch(...){clients_.clear();peers_.clear();automatic_=false;}
    }
    static juce::String clientKey(const Json& identity)
    {
        for(const auto* field:{"server_path","server_sha256","application_path","application_sha256"})if(!identity[field].isString() || identity[field].toString().isEmpty() || identity[field].toString().length()>4096)return {};
        for(const auto* field:{"server_sha256","application_sha256"})if(identity[field].toString().length()!=64 || !identity[field].toString().containsOnly("abcdef0123456789"))return {};
        return encode(object({{"server",identity["server_path"]},{"server_hash",identity["server_sha256"]},{"app",identity["application_path"]},{"app_hash",identity["application_sha256"]}}));
    }
    bool hasClient(const Json& identity) const
    { return bool(identity["verified"]) && clients_.contains(clientKey(identity)); }
    unsigned clientGroups(const Json& identity)const
    {if(!bool(identity["verified"]))return 0;const auto at=clients_.find(clientKey(identity));return at==clients_.end()?0:unsigned(int(at->second["groups"]));}
    Json clientProfile(const Json& identity)const
    {if(!bool(identity["verified"]))return {};const auto at=clients_.find(clientKey(identity));return at==clients_.end()?Json{}:at->second["profile"].clone();}
    bool saveClientProfile(const Json& identity,unsigned mask,const Json& profile,bool automatic,Json options)
    {
        const auto key=clientKey(identity);if(key.isEmpty() || !bool(identity["verified"]) || (mask&~191u) || !McpProfile::valid(profile) || !validOptions(options) || clients_.size()>=16 && !clients_.contains(key)){lastError_="Invalid client identity, profile, or client limit";return false;}
        const auto before=clients_;const auto priorOptions=options_;const auto priorAutomatic=automatic_;
        auto row=object({{"groups",int(mask)},{"profile",profile.clone()}});for(const auto* f:{"server_path","server_sha256","application_path","application_sha256"})row.getDynamicObject()->setProperty(f,identity[f]);
        clients_[key]=row;options_=options.clone();automatic_=automatic;if(save())return true;clients_=before;options_=priorOptions;automatic_=priorAutomatic;return false;
    }
    bool revokeClient(const Json& identity)
    {lastError_.clear();const auto before=clients_;if(!clients_.erase(clientKey(identity)))return true;if(save())return true;clients_=before;return false;}
    unsigned peerGroups(const juce::String& peer,const juce::String& fingerprint)const
    {const auto at=peers_.find(peer);return at!=peers_.end() && at->second["fingerprint"].toString()==fingerprint?unsigned(int(at->second["groups"])):0;}
    const juce::String& lastError()const{return lastError_;}
    bool revokePeer(const juce::String& peer)
    {const auto before=peers_;if(!peers_.erase(peer)){lastError_.clear();return true;}if(save())return true;peers_=before;return false;}
    bool saveClient(const Json& identity,unsigned groups,bool automatic,Json options={})
    {
        const auto key=clientKey(identity);if(key.isEmpty() || !bool(identity["verified"]) || !groups || (groups&~191u) || clients_.size()>=16 && !clients_.contains(key)){lastError_="Invalid client identity, action groups or client limit";return false;}
        auto row=object({});for(const auto* field:{"server_path","server_sha256","application_path","application_sha256"})row.getDynamicObject()->setProperty(field,identity[field]);row.getDynamicObject()->setProperty("groups",int(groups));
        if(!options.isVoid() && !validOptions(options)){lastError_="Invalid saved file-access options";return false;}
        const auto previous=clients_;const auto oldAutomatic=automatic_;const auto oldOptions=options_;clients_[key]=row;automatic_=automatic;if(!options.isVoid())options_=options.clone();if(save())return true;clients_=previous;automatic_=oldAutomatic;options_=oldOptions;return false;
    }
    bool savePeer(const juce::String& peer,const juce::String& fingerprint,unsigned groups,bool automatic,Json options={})
    {
        lastError_.clear();const auto row=object({{"peer",peer},{"fingerprint",fingerprint},{"groups",int(groups)}});if(!peerValid(row) || !groups || (groups&~191u) || peers_.size()>=64 && !peers_.contains(peer)){lastError_="Invalid host identity, action groups or host limit";return false;}
        if(!options.isVoid() && !validOptions(options)){lastError_="Invalid saved file-access options";return false;}
        const auto previous=peers_;const auto oldAutomatic=automatic_;const auto oldOptions=options_;peers_[peer]=row;automatic_=automatic;if(!options.isVoid())options_=options.clone();if(save())return true;peers_=previous;automatic_=oldAutomatic;options_=oldOptions;return false;
    }
    bool revoke()
    {clients_.clear();peers_.clear();automatic_=false;options_=Json{};return save();}
    bool automatic()const{return automatic_;}
    bool present()const{return present_;}
    Json options()const{return options_;}
    bool configured()const{return !clients_.empty() || !peers_.empty();}
    Json status()const{return object({{"clients",rows(clients_)},{"peers",rows(peers_)},{"automatic",automatic_},{"configured",configured()}});}
private:
    static bool validOptions(const Json& value)
    {
        if(!value.isObject() || !value["destructive"].isBool() || !value["external"].isBool() || !value["directories"].isArray() || value["directories"].size()>16)return false;
        for(const auto& p:*value["directories"].getArray())if(!p.isString() || p.toString().isEmpty() || p.toString().length()>4096)return false;return true;
    }
    static bool groups(const Json& r){return r["groups"].isInt() && int(r["groups"])>=0 && (int(r["groups"])>0 || r.hasProperty("profile")) && !(static_cast<unsigned>(int(r["groups"]))&~191u) && (!r.hasProperty("profile") || McpProfile::valid(r["profile"]));}
    static bool peerValid(const Json& r){return model::projectUuid(r["peer"].toString().toStdString()) && r["fingerprint"].isString() && r["fingerprint"].toString().length()==64 && r["fingerprint"].toString().containsOnly("abcdef0123456789");}
    static Json rows(const std::map<juce::String,Json>& values){auto out=array();for(const auto& [key,row]:values)out.append(row);return out;}
    bool save()
    {
        lastError_.clear();if(path_.empty()){lastError_="No persistent MCP settings path";return false;}auto value=object({{"version",1},{"node",node_},{"automatic",automatic_},{"clients",rows(clients_)},{"peers",rows(peers_)}});if(!options_.isVoid())value.getDynamicObject()->setProperty("options",options_);const auto data=encode(value);if(data.getNumBytesAsUTF8()>60000){lastError_="MCP trust file exceeds 60000 bytes";return false;}
        try{cluster::detail::secureDirectory(path_.parent_path());cluster::detail::writePrivate(path_,data.toStdString());present_=true;return true;}catch(const std::exception& e){lastError_=juce::String::fromUTF8(e.what());return false;}catch(...){lastError_="Cannot write private MCP trust file";return false;}
    }
    std::filesystem::path path_;juce::String node_,lastError_;bool automatic_{},present_{};Json options_;std::map<juce::String,Json> clients_,peers_;
};
}

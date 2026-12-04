#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/model/ProjectState.h>
#include "ClusterSecurity.h"
#include <map>
#include <set>

namespace opendaw::bridge
{
// Local GUI permissions are independent of TLS pairing and project content.
// The certificate pin is always obtained from the local paired configuration.
class BindingPermissions
{
public:
    struct Grant {bool create{};std::set<juce::String> bindings;};
    void initialise(std::filesystem::path path,juce::String node)
    {
        path_=std::move(path);node_=std::move(node);grants_.clear();
        if(!std::filesystem::exists(path_))return;
        try
        {
            Json value;if(!decode(juce::String::fromUTF8(cluster::detail::readPrivate(path_,false,60000).c_str()),value)
                || int(value["version"])!=1 || value["node"].toString()!=node_ || !value["grants"].isArray() || value["grants"].size()>64)return;
            std::map<juce::String,Grant> parsed;std::size_t total{};
            for(const auto& row:*value["grants"].getArray())
            {
                const auto peer=row["peer"].toString(),pin=row["fingerprint"].toString();
                if(!valid(peer,pin) || !row["create"].isBool() || !row["bindings"].isArray() || row["bindings"].size()>64)return;
                Grant grant;grant.create=bool(row["create"]);
                for(const auto& binding:*row["bindings"].getArray())
                {
                    const auto key=binding.toString();if(!binding.isString() || key.length()>96 || !key.containsOnly("abcdefABCDEF0123456789-/") || ++total>256)return;
                    grant.bindings.insert(key);
                }
                if(!parsed.emplace(peer+":"+pin,std::move(grant)).second)return;
            }
            grants_=std::move(parsed);
        }
        catch(...){grants_.clear();}
    }
    bool allows(const juce::String& peer,const juce::String& pin,const model::ClusterMasterLink& link,bool fresh) const
    {
        if(!valid(peer,pin) || link.masterNode!=peer.toStdString() || link.workerNode!=node_.toStdString())return false;
        const auto at=grants_.find(peer+":"+pin);return at!=grants_.end() && (fresh?at->second.create:at->second.bindings.contains(bindingKey(link)));
    }
    bool createAllowed(const juce::String& peer,const juce::String& pin) const
    {const auto at=grants_.find(peer+":"+pin);return valid(peer,pin) && at!=grants_.end() && at->second.create;}
    bool setCreate(const juce::String& peer,const juce::String& pin,bool allow)
    {
        if(!valid(peer,pin) || grants_.size()>=64 && !grants_.contains(peer+":"+pin))return false;
        const auto previous=grants_;grants_[peer+":"+pin].create=allow;if(save())return true;grants_=previous;return false;
    }
    bool remember(const juce::String& peer,const juce::String& pin,const model::ClusterMasterLink& link)
    {
        if(!valid(peer,pin) || link.masterNode!=peer.toStdString() || link.workerNode!=node_.toStdString() || link.id.empty() || (grants_.size()>=64 && !grants_.contains(peer+":"+pin)))return false;
        auto& grant=grants_[peer+":"+pin];if(grant.bindings.size()>=64)return false;grant.bindings.insert(bindingKey(link));return save();
    }
    bool revoke(){grants_.clear();return save();}
private:
    static juce::String bindingKey(const model::ClusterMasterLink& link){return juce::String(link.id)+"/"+juce::String(link.masterTrack);}
    static bool valid(const juce::String& peer,const juce::String& pin)
    {return !juce::Uuid(peer).isNull() && pin.length()==64 && pin.containsOnly("abcdef0123456789");}
    bool save()
    {
        if(path_.empty())return false;
        auto rows=array();std::size_t total{};
        for(const auto& [key,grant]:grants_)
        {
            auto bindings=array();for(const auto& id:grant.bindings){if(++total>256)return false;bindings.append(id);}
            rows.append(object({{"peer",key.upToFirstOccurrenceOf(":",false,false)},{"fingerprint",key.fromFirstOccurrenceOf(":",false,false)},{"create",grant.create},{"bindings",bindings}}));
        }
        const auto bytes=encode(object({{"version",1},{"node",node_},{"grants",rows}}));if(bytes.getNumBytesAsUTF8()>60000)return false;
        try{cluster::detail::secureDirectory(path_.parent_path());cluster::detail::writePrivate(path_,bytes.toStdString());return true;}catch(...){return false;}
    }
    std::filesystem::path path_;juce::String node_;std::map<juce::String,Grant> grants_;
};
}

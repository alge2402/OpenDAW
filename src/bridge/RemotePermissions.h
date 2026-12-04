#pragma once
#include "ClusterSecurity.h"
#include <opendaw/model/ProjectState.h>
#include <map>

namespace opendaw::bridge
{
// Only the local GUI mutates these grants. TLS pins come from paired configuration.
// MCP clients and musical binding permissions have separate stores and checks.
class RemotePermissions
{
public:
    void initialise(std::filesystem::path path,juce::String node)
    {
        path_=std::move(path);node_=std::move(node);saved_.clear();active_.clear();present_=std::filesystem::exists(path_);
        if(!present_)return;
        try
        {
            Json data;if(!decode(juce::String::fromUTF8(cluster::detail::readPrivate(path_,false,60000).c_str()),data)
                || int(data["version"])!=1 || data["node"].toString()!=node_ || !data["grants"].isArray() || data["grants"].size()>64)return;
            std::map<juce::String,Json> parsed;
            for(const auto& row:*data["grants"].getArray())
            {
                if(!valid(row["peer"].toString(),row["fingerprint"].toString()) || !row["view"].isBool() || !row["groups"].isInt()
                    || (unsigned(int(row["groups"]))&~255u) || !row["restore"].isBool() || (!bool(row["view"]) && int(row["groups"]))
                    || !parsed.emplace(row["peer"].toString(),row.clone()).second)return;
            }
            saved_=std::move(parsed);
            for(const auto& [peer,row]:saved_)
            {
                auto active=row.clone();if(!bool(row["restore"]))active.getDynamicObject()->setProperty("groups",0);
                // A saved deny remains a deny even if automatic edit restoration is off.
                active_[peer]=active;
            }
        }catch(...){saved_.clear();active_.clear();}
    }
    bool finishMigration(){return present_ || save();}
    bool present()const{return present_;}
    bool has(const juce::String& peer)const{return active_.contains(peer);}
    bool view(const juce::String& peer,const juce::String& pin)const
    {
        if(!valid(peer,pin))return false;
        const auto at=active_.find(peer);
        // Preserve authenticated read-only discovery for an unconfigured peer.
        return at==active_.end() || (at->second["fingerprint"].toString()==pin && bool(at->second["view"]));
    }
    bool allows(const juce::String& peer,const juce::String& pin,unsigned groups)const
    {
        if(!view(peer,pin) || (groups&~255u))return false;
        const auto at=active_.find(peer);return !groups || (at!=active_.end() && (unsigned(int(at->second["groups"]))&groups)==groups);
    }
    bool set(const juce::String& peer,const juce::String& pin,bool view,unsigned groups,bool persist,bool restore)
    {
        if(!valid(peer,pin) || (groups&~255u) || (!view && groups) || active_.size()>=64 && !active_.contains(peer))return false;
        auto row=object({{"peer",peer},{"fingerprint",pin},{"view",view},{"groups",int(groups)},{"restore",persist&&restore}});
        const auto previous=saved_;if(persist)saved_[peer]=row;else saved_.erase(peer);
        if(!save()){saved_=previous;return false;}active_[peer]=row;return true;
    }
    bool revoke(const juce::String& peer,const juce::String& pin)
    {
        if(!valid(peer,pin))return false;
        auto row=object({{"peer",peer},{"fingerprint",pin},{"view",false},{"groups",0},{"restore",true}});
        active_[peer]=row;saved_[peer]=row;return save();
    }
    Json status()const
    {
        auto rows=array();for(const auto& [peer,row]:active_){auto r=row.clone();r.getDynamicObject()->setProperty("saved",saved_.contains(peer));rows.append(r);}return rows;
    }
private:
    static bool valid(const juce::String& peer,const juce::String& pin)
    {return model::projectUuid(peer.toStdString()) && pin.length()==64 && pin.containsOnly("abcdef0123456789");}
    bool save()
    {
        if(path_.empty())return false;auto rows=array();for(const auto& [peer,row]:saved_)rows.append(row);
        const auto bytes=encode(object({{"version",1},{"node",node_},{"grants",rows}}));if(bytes.getNumBytesAsUTF8()>60000)return false;
        try{cluster::detail::secureDirectory(path_.parent_path());cluster::detail::writePrivate(path_,bytes.toStdString());present_=true;return true;}catch(...){return false;}
    }
    std::filesystem::path path_;juce::String node_;bool present_{};std::map<juce::String,Json> saved_,active_;
};
}

#include "ClusterStatePatch.h"
#include "ClusterAudioJson.h"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <map>
#include <set>
#include <limits>
namespace opendaw::bridge::cluster
{
juce::String stateDigest(const Json& value)
{
    const auto data=detail::encodeJson(value,17);std::array<unsigned char,32> hash{};
    if(mbedtls_sha256(reinterpret_cast<const unsigned char*>(data.toRawUTF8()),data.getNumBytesAsUTF8(),hash.data(),0)!=0)return {};
    return juce::String::toHexString(hash.data(),int(hash.size()),0);
}
namespace
{
constexpr int maxOperations=1024,maxPath=16;
struct Invalid {};
void require(bool b){if(!b)throw Invalid{};}
bool equal(const Json& a,const Json& b)
{
    if(const auto* p=a.getDynamicObject();p && p==b.getDynamicObject())return true;
    if(const auto* p=a.getArray();p && p==b.getArray())return true;
    return detail::encodeJson(a,17)==detail::encodeJson(b,17);
}
juce::String key(const Json& v)
{
    if(v.getDynamicObject() && v["id"].isString())return v["id"].toString();
    if(v.isArray() && v.size()>0 && v[0].isString())return v[0].toString();return {};
}
using Path=juce::Array<Json>;
Path child(Path path,Json part){require(path.size()<maxPath);path.add(std::move(part));return path;}
struct Builder
{
    Json ops=array();
    void add(Json op){require(ops.size()<maxOperations);ops.append(std::move(op));}
    void set(const Path& path,const Json& old,const Json& value,bool existed=true){add(object({{"op","set"},{"path",Json(path)},{"value",value},{"existed",existed},{"old",stateDigest(old)}}));}
    void diff(const Json& before,const Json& after,const Path& path)
    {
        if(equal(before,after))return;
        if(before.getDynamicObject() && after.getDynamicObject())
        {
            std::set<juce::String> names;
            for(const auto* v:{&before,&after}){const auto& p=v->getDynamicObject()->getProperties();for(int i=0;i<p.size();++i)names.insert(p.getName(i).toString());}
            for(const auto& name:names)
            {
                const juce::Identifier id(name);const auto nested=child(path,name);
                if(!after.hasProperty(id))add(object({{"op","property-remove"},{"path",Json(nested)},{"old",stateDigest(before[id])}}));
                else if(!before.hasProperty(id))set(nested,{},after[id],false);else diff(before[id],after[id],nested);
            }
            return;
        }
        if(before.isArray() && after.isArray())
        {
            std::map<juce::String,Json> oldRows,newRows;std::vector<juce::String> order,target;bool keyed=true;
            for(const auto& v:*before.getArray()){const auto id=key(v);if(id.isEmpty() || !oldRows.emplace(id,v).second){keyed=false;break;}order.push_back(id);}
            for(const auto& v:*after.getArray()){const auto id=key(v);if(id.isEmpty() || !newRows.emplace(id,v).second){keyed=false;break;}target.push_back(id);}
            if(keyed)
            {
                for(const auto& [id,value]:oldRows)if(!newRows.contains(id))add(object({{"op","remove"},{"path",Json(path)},{"id",id},{"old",stateDigest(value)}}));
                std::erase_if(order,[&](const auto& id){return !newRows.contains(id);});
                for(const auto& [id,value]:newRows)if(oldRows.contains(id))diff(oldRows.at(id),value,child(path,object({{"id",id}})));
                for(std::size_t at=target.size();at-->0;)
                {
                    const auto& id=target[at];if(oldRows.contains(id))continue;const auto next=at+1<target.size()?target[at+1]:juce::String{};
                    add(object({{"op","add"},{"path",Json(path)},{"id",id},{"before",next},{"value",newRows.at(id)}}));
                    const auto position=next.isEmpty()?order.end():std::find(order.begin(),order.end(),next);require(next.isEmpty() || position!=order.end());order.insert(position,id);
                }
                if(order!=target)
                {
                    // Keep the longest already ordered subsequence. A piano-roll move
                    // across 65k notes sends one move, never 65k indices or copied notes.
                    std::map<juce::String,std::size_t> rank;for(std::size_t i=0;i<order.size();++i)rank.emplace(order[i],i);
                    std::vector<std::size_t> tails,previous(target.size(),target.size());
                    for(std::size_t i=0;i<target.size();++i)
                    {
                        const auto pos=std::lower_bound(tails.begin(),tails.end(),rank.at(target[i]),[&](std::size_t index,std::size_t r){return rank.at(target[index])<r;});
                        const auto n=std::size_t(pos-tails.begin());if(n)previous[i]=tails[n-1];if(pos==tails.end())tails.push_back(i);else *pos=i;
                    }
                    std::set<std::size_t> kept;if(!tails.empty())for(auto at=tails.back();at<target.size();at=previous[at])kept.insert(at);
                    require(target.size()-kept.size()<=std::size_t(maxOperations-ops.size()));
                    for(std::size_t at=target.size();at-->0;)if(!kept.contains(at))
                    {
                        const auto position=std::find(order.begin(),order.end(),target[at]);require(position!=order.end());const auto oldNext=std::next(position)==order.end()?juce::String{}:*std::next(position);
                        const auto next=at+1<target.size()?target[at+1]:juce::String{};
                        add(object({{"op","move"},{"path",Json(path)},{"id",target[at]},{"before",next},{"oldNext",oldNext}}));
                        order.erase(position);const auto destination=next.isEmpty()?order.end():std::find(order.begin(),order.end(),next);require(next.isEmpty() || destination!=order.end());order.insert(destination,target[at]);
                    }
                }
                return;
            }
            if(before.size()==after.size()){for(int i=0;i<before.size();++i)diff(before[i],after[i],child(path,i));return;}
        }
        set(path,before,after);
    }
};
int index(const juce::Array<Json>& rows,const juce::String& id)
{for(int i=0;i<rows.size();++i)if(key(rows[i])==id)return i;return -1;}
Json* locate(Json& root,const Path& path,int length)
{
    Json* value=&root;
    for(int i=0;i<length;++i)
    {
        const auto& part=path[i];
        if(part.isString())
        {auto* object=value->getDynamicObject();require(object!=nullptr);value=object->getProperties().getVarPointer(juce::Identifier(part.toString()));require(value!=nullptr);}
        else if(part.isInt())
        {auto* rows=value->getArray();const auto n=int(part);require(rows && n>=0 && n<rows->size());value=&rows->getReference(n);}
        else
        {require(part.getDynamicObject() && part["id"].isString());auto* rows=value->getArray();require(rows!=nullptr);const auto n=index(*rows,part["id"].toString());require(n>=0);value=&rows->getReference(n);}
    }
    return value;
}
}
std::optional<Json> makeStatePatch(const Json& base,const Json& next)
{
    try{Builder builder;builder.diff(base,next,{});return object({{"base",stateDigest(base)},{"ops",builder.ops}});}catch(const Invalid&){return {};}
}
bool applyStatePatch(const Json& base,const Json& patch,Json& result,bool rebase)
{
    try
    {
        require(patch.getDynamicObject() && patch["base"].isString() && (rebase || patch["base"].toString()==stateDigest(base)));const auto ops=patch["ops"];require(ops.isArray() && ops.size()<=maxOperations);
        auto candidate=base.clone();
        for(const auto& op:*ops.getArray())
        {
            const auto p=op["path"];require(p.isArray() && p.size()<=maxPath);const auto& path=*p.getArray();const auto action=op["op"].toString();
            if(action=="set" || action=="property-remove")
            {
                if(path.isEmpty()){require(action=="set" && (stateDigest(candidate)==op["old"].toString() || rebase && equal(candidate,op["value"])));candidate=op["value"].clone();continue;}
                auto* parent=locate(candidate,path,path.size()-1);const auto& last=path.getLast();
                if(last.isString())
                {
                    auto* object=parent->getDynamicObject();require(object!=nullptr);const juce::Identifier name(last.toString());const auto* value=object->getProperties().getVarPointer(name);
                    if(action=="set")
                    {
                        require(op["existed"].isBool());
                        require(value && stateDigest(*value)==op["old"].toString() || !value && !bool(op["existed"]) || rebase && value && equal(*value,op["value"]));object->setProperty(name,op["value"].clone());
                    }
                    else{require(value && stateDigest(*value)==op["old"].toString() || rebase && !value);object->removeProperty(name);}
                }
                else
                {require(action=="set");auto* value=locate(candidate,path,path.size());require(stateDigest(*value)==op["old"].toString() || rebase && equal(*value,op["value"]));*value=op["value"].clone();}
            }
            else
            {
                auto* rows=locate(candidate,path,path.size())->getArray();require(rows && op["id"].isString());const auto id=op["id"].toString();auto at=index(*rows,id);
                if(action=="remove"){if(at<0 && rebase)continue;require(at>=0 && stateDigest(rows->getReference(at))==op["old"].toString());rows->remove(at);continue;}
                require((action=="add" || action=="move") && op["before"].isString());const auto next=op["before"].toString();Json row;
                if(action=="add"){if(at>=0 && rebase && equal(rows->getReference(at),op["value"]))continue;require(at<0 && key(op["value"])==id);row=op["value"].clone();}
                else
                {
                    require(at>=0 && op["oldNext"].isString());const auto currentNext=at+1<rows->size()?key(rows->getReference(at+1)):juce::String{};
                    if(rebase && currentNext==next)continue;require(currentNext==op["oldNext"].toString());row=rows->getReference(at);rows->remove(at);
                }
                at=next.isEmpty()?rows->size():index(*rows,next);require(at>=0);rows->insert(at,row);
            }
        }
        result=std::move(candidate);return true;
    }
    catch(const Invalid&){return false;}
}
}

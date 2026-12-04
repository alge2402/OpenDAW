#pragma once
#include "ClusterSecurity.h"
#include <opendaw/engine/MixerState.h>
#include <set>

namespace opendaw::bridge::cluster
{
// Optional, lossy display data. No MIDI/PCM/control queue shares this storage.
inline constexpr double meterIntervalMs=40, meterExpiryMs=250;
inline bool meterEnvelope(const Json& v)
{
    const auto* o=v.getDynamicObject();if(!o || o->getProperties().size()!=14)return false;
    const auto stringId=[](const Json& x){return x.isString() && x.toString().length()==32 && x.toString().containsOnly("0123456789abcdef");};
    const auto finite=[](const Json& x,double lo,double hi){return (x.isInt() || x.isInt64() || x.isDouble()) && std::isfinite(double(x)) && double(x)>=lo && double(x)<=hi;};
    std::uint64_t n{};
    if(!v["version"].isInt() || int(v["version"])!=1 || v["kind"].toString()!="track-meters" || !stringId(v["origin"]) || !stringId(v["generation"]) || !unsignedId(v["sequence"],n) || !v["request"].isString() || v["request"].toString().isNotEmpty())return false;
    const auto link=v["link"];if(!link.isObject() || link.getDynamicObject()->getProperties().size()!=4 || !stringId(link["id"]) || !stringId(link["master"]) || !stringId(link["worker"]) || !unsignedId(link["track"],n) || !n)return false;
    if(!unsignedId(v["epoch"],n) || !n || !unsignedId(v["frame"],n) || n%512 || n>UINT64_MAX-512 || !finite(v["measuredMs"],0,1e15) || !v["valid"].isBool() || !v["part"].isInt() || int(v["part"])<0 || int(v["part"])>=16 || !v["state"].isString() || v["state"].toString().length()!=64 || !v["state"].toString().containsOnly("0123456789abcdef"))return false;
    const auto rows=v["rows"];if(!rows.isArray() || rows.size()>16)return false;std::set<juce::String> keys;
    for(const auto& row:*rows.getArray())
    {
        if(!row.isArray() || row.size()!=9 || !row[0].isString())return false;const auto key=row[0].toString();const auto origin=key.upToFirstOccurrenceOf(":",false,false),suffix=key.fromFirstOccurrenceOf(":",false,false);
        if(origin!=link["master"].toString() && origin!=link["worker"].toString() || !unsignedId(Json(suffix),n) || !n || suffix!=id(n).toString() || !keys.insert(key).second)return false;
        for(int i=1;i<=6;++i)if(!finite(row[i],0,64))return false;
        if(!row[7].isBool() || !row[8].isBool())return false;
    }
    return true;
}
}

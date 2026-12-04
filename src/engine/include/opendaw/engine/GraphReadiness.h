#pragma once
#include <opendaw/model/ProjectState.h>
#include <string>
#include <vector>
namespace opendaw::engine
{
// Off-thread build evidence, independent of translated UI warning text. A full
// diagnostic buffer must never hide a fatal condition. No paths enter this data.
inline std::string graphAssetName(std::string value)
{
    const auto separator=value.find_last_of("/\\");if(separator!=std::string::npos)value.erase(0,separator+1);
    if(value.size()>128)value.resize(128);for(auto& c:value)if(static_cast<unsigned char>(c)<32)c='?';return value;
}
struct GraphIssue
{
    model::ObjectId track{},resource{};std::string type,asset,category;bool fatal{},fallback{};
};
struct GraphReadiness
{
    std::vector<GraphIssue> issues;std::string failure;std::size_t omitted{};
    bool ready() const noexcept{return failure.empty();}
    void add(model::ObjectId track,model::ObjectId resource,std::string type,std::string asset,std::string category,bool fatal,bool fallback=false)
    {
        if(fatal && failure.empty())failure=category;
        if(issues.size()<128)issues.push_back({track,resource,std::move(type),graphAssetName(std::move(asset)),std::move(category),fatal,fallback});else ++omitted;
    }
};
}

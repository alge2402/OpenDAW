#include <opendaw/model/ProjectState.h>
namespace opendaw::model
{
std::uint32_t pluginStateCrc(const std::vector<std::uint8_t>& data) noexcept
{
    std::uint32_t crc=0xffffffff;
    for(auto b:data){crc^=b;for(int bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1)));}
    return ~crc;
}
bool validPluginDescription(const PluginDescription& d) noexcept
{
    return validName(d.key) && validName(d.name) && validName(d.vendor) && validSourcePath(d.path)
        && (d.category.empty() || validName(d.category)) && (d.version.empty() || validName(d.version)) && d.inputs>=0 && d.inputs<=64 && d.outputs>=0 && d.outputs<=64;
}
}

#include <opendaw/BuildInfo.h>
#include <opendaw/bridge/Cluster.h>
#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_MAC
#include <mach/mach.h>
#include <sys/sysctl.h>
#elif JUCE_LINUX
#include <fstream>
#endif
namespace opendaw::bridge::cluster
{
Node localNode(const juce::String& persistentId)
{
    Node n;n.id=persistentId;n.hostname=juce::SystemStats::getComputerName();n.os=juce::SystemStats::getOperatingSystemName();n.applicationVersion=build::productVersion;
   #if defined(_M_X64) || defined(__x86_64__)
    n.architecture="x86_64";
   #elif defined(_M_ARM64) || defined(__aarch64__)
    n.architecture="arm64";
   #else
    n.architecture="unknown";
   #endif
    n.resources.cpuCores=static_cast<unsigned>(juce::SystemStats::getNumCpus());n.resources.totalRam=std::uint64_t(juce::SystemStats::getMemorySizeInMegabytes())*1024*1024;
   #if JUCE_WINDOWS
    MEMORYSTATUSEX info{};info.dwLength=sizeof(info);if(GlobalMemoryStatusEx(&info)){n.resources.totalRam=info.ullTotalPhys;n.resources.availableRam=info.ullAvailPhys;}
   #elif JUCE_MAC
    std::uint64_t physical{};std::size_t size=sizeof(physical);if(sysctlbyname("hw.memsize",&physical,&size,nullptr,0)==0)n.resources.totalRam=physical;
    vm_statistics64_data_t vm{};mach_msg_type_number_t count=HOST_VM_INFO64_COUNT;vm_size_t page{};const auto host=mach_host_self();
    if(host_page_size(host,&page)==KERN_SUCCESS&&host_statistics64(host,HOST_VM_INFO64,reinterpret_cast<host_info64_t>(&vm),&count)==KERN_SUCCESS)n.resources.availableRam=std::min(n.resources.totalRam,std::uint64_t(vm.free_count+vm.inactive_count)*page);
    mach_port_deallocate(mach_task_self(),host);
   #elif JUCE_LINUX
    std::ifstream memory("/proc/meminfo");std::string line;while(std::getline(memory,line)){if(line.starts_with("MemAvailable:")){const auto value=std::stoull(line.substr(13));n.resources.availableRam=std::min(n.resources.totalRam,std::uint64_t(value)*1024);break;}}
   #endif
    n.audioFormats={"internal Float32 stereo"};n.pluginFormats={"VST3"};n.diagnostics={"Cluster Mode: Disabled; no remote nodes or remote execution"};return n;
}
Json serialize(const Node& n)
{
    auto list=[](const auto& values){auto a=array();for(const auto& s:values)a.append(s);return a;};
    auto plugins=array();for(const auto& p:n.plugins)plugins.append(object({{"id",p.id},{"version",p.version},{"platform",p.platform},{"architecture",p.architecture},{"format",p.format},{"loadable",p.loadable},{"licenseKnown",p.licenseKnown},{"presets",list(p.presets)}}));
    return object({{"nodeId",n.id},{"hostname",n.hostname},{"os",n.os},{"architecture",n.architecture},{"applicationVersion",n.applicationVersion},{"protocolMajor",n.major},{"protocolMinor",n.minor},{"cpuCores",int(n.resources.cpuCores)},{"totalRam",id(n.resources.totalRam)},{"availableRam",id(n.resources.availableRam)},{"status",int(n.status)},{"connected",n.connected},{"heartbeatSequence",id(n.heartbeatSequence)},{"lastHeartbeatMs",id(n.lastHeartbeatMs)},{"audioFormats",list(n.audioFormats)},{"pluginFormats",list(n.pluginFormats)},{"services",list(n.services)},{"diagnostics",list(n.diagnostics)},{"plugins",plugins},{"clusterEnabled",false},{"remoteAudio",false},{"remoteVst3",false}});
}
bool deserialize(const Json& j,Node& destination)
{
    if(!j.isObject()||encode(j).getNumBytesAsUTF8()>32768)return false;Node n;
    auto text=[&](const char* k,juce::String& s){if(!j[k].isString()||j[k].toString().isEmpty()||j[k].toString().getNumBytesAsUTF8()>256)return false;s=j[k].toString();return true;};
    if(!text("nodeId",n.id)||!text("hostname",n.hostname)||!text("os",n.os)||!text("architecture",n.architecture)||!text("applicationVersion",n.applicationVersion))return false;
    if(!j["protocolMajor"].isInt()||!j["protocolMinor"].isInt()||int(j["protocolMajor"])<1||int(j["protocolMinor"])<0||!j["cpuCores"].isInt()||int(j["cpuCores"])<1||int(j["cpuCores"])>65536||!j["status"].isInt()||int(j["status"])<0||int(j["status"])>4||!j["connected"].isBool())return false;
    n.major=j["protocolMajor"];n.minor=j["protocolMinor"];n.resources.cpuCores=unsigned(int(j["cpuCores"]));n.status=NodeStatus(int(j["status"]));n.connected=j["connected"];
    if(!unsignedId(j["totalRam"],n.resources.totalRam)||!unsignedId(j["availableRam"],n.resources.availableRam)||n.resources.availableRam>n.resources.totalRam||!unsignedId(j["heartbeatSequence"],n.heartbeatSequence)||!unsignedId(j["lastHeartbeatMs"],n.lastHeartbeatMs))return false;
    auto list=[](const Json& a,std::vector<juce::String>& out){if(!a.isArray()||a.size()>64)return false;for(const auto& s:*a.getArray()){if(!s.isString()||s.toString().getNumBytesAsUTF8()>256)return false;out.push_back(s.toString());}return true;};
    if(!list(j["audioFormats"],n.audioFormats)||!list(j["pluginFormats"],n.pluginFormats)||!list(j["services"],n.services)||!list(j["diagnostics"],n.diagnostics)||!j["plugins"].isArray()||j["plugins"].size()>32)return false;
    for(const auto& v:*j["plugins"].getArray())
    {
        Plugin p;for(auto pair:{std::pair{"id",&p.id},{"version",&p.version},{"platform",&p.platform},{"architecture",&p.architecture},{"format",&p.format}}){if(!v[pair.first].isString()||v[pair.first].toString().getNumBytesAsUTF8()>256)return false;*pair.second=v[pair.first].toString();}
        if(p.id.isEmpty()||!v["loadable"].isBool()||!v["licenseKnown"].isBool()||!list(v["presets"],p.presets))return false;p.loadable=v["loadable"];p.licenseKnown=v["licenseKnown"];n.plugins.push_back(std::move(p));
    }
    destination=std::move(n);return true;
}
bool compatible(const Node& n)noexcept{return n.major==protocolMajor&&n.minor<=protocolMinor;}
NodeStatus heartbeatStatus(bool connected,std::uint64_t now,std::uint64_t last)noexcept{if(!connected||now<last||now-last>5000)return NodeStatus::offline;if(now-last>2000)return NodeStatus::stale;return NodeStatus::ready;}
bool pluginMatches(const Plugin& p,const Node& n)noexcept{return p.platform==n.os&&p.architecture==n.architecture&&p.format=="VST3"&&p.loadable;}
}

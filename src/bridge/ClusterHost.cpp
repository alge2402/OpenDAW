#include <opendaw/bridge/ClusterHost.h>
namespace opendaw::bridge::cluster
{
Json computeReadiness(const Json& node,const Json& caps)
{
    const bool connected=bool(node["online"]);
    const bool authenticated=connected && bool(node["registered"]) && bool(node["trusted"])
        && node["pairingState"].toString()=="Trusted" && node["nodeId"].toString().isNotEmpty()
        && node["authenticatedNodeId"].toString()==node["nodeId"].toString();
    const bool worker=authenticated && node["authorizedRole"].toString()=="worker" && node["authenticatedRole"].toString()=="worker";
    const bool complete=caps["worker"].isBool() && caps["version"].isInt() && caps["engineRevision"].isString() && caps["engineRevision"].toString().isNotEmpty();
    const bool compatible=worker && complete && bool(caps["worker"]) && int(caps["version"])==jobVersion && caps["engineRevision"].toString()==jobEngineRevision();
    const auto reason=!connected?"offline":!authenticated?"authenticationPending":!worker?"role":!complete?"capabilitiesPending":!bool(caps["worker"])?"workerRoleMismatch":int(caps["version"])!=jobVersion?"jobVersion":caps["engineRevision"].toString()!=jobEngineRevision()?"engineRevision":"";
    const auto state=!connected?"Offline":!authenticated?"Authenticating":!worker?"NotWorker":!complete?"Pending":compatible?"Compatible":"Incompatible";
    return object({{"connected",connected},{"authenticated",authenticated},{"computeCompatible",compatible},{"computeState",state},{"computeReason",reason},{"expectedCompute",object({{"version",jobVersion},{"engineRevision",jobEngineRevision()},{"worker",true}})}});
}
const char* hostRoleName(HostRole r) noexcept
{
    switch(r){case HostRole::standalone:return "standalone";case HostRole::master:return "master";case HostRole::worker:return "worker";}return "standalone";
}
Json hostSettingsJson(const HostSettings& s)
{
    return object({{"version",1},{"role",hostRoleName(s.role)},{"generation",id(s.generation)},{"limits",jobLimitsJson(s.limits)},{"workerAudioOutput",s.workerAudioOutput},{"couplingStrategy",s.couplingStrategy}});
}
bool parseHostSettings(const Json& j,HostSettings& out)
{
    if(!j.isObject()||encode(j).getNumBytesAsUTF8()>4096||!j["version"].isInt()||int(j["version"])!=1)return false;
    HostSettings s;const auto r=j["role"].toString();
    if(j.hasProperty("couplingStrategy")){if(!j["couplingStrategy"].isInt() || int(j["couplingStrategy"])<0 || int(j["couplingStrategy"])>2)return false;s.couplingStrategy=int(j["couplingStrategy"]);}
    if(j.hasProperty("workerAudioOutput")){if(!j["workerAudioOutput"].isInt() || int(j["workerAudioOutput"])<0 || int(j["workerAudioOutput"])>2)return false;s.workerAudioOutput=int(j["workerAudioOutput"]);}
    if(r=="standalone")s.role=HostRole::standalone;else if(r=="master")s.role=HostRole::master;else if(r=="worker")s.role=HostRole::worker;else return false;
    if(!unsignedId(j["generation"],s.generation)||!s.generation)return false;
    const auto l=j["limits"];
    for(const auto* k:{"slots","cpuPercent","maxSeconds"})if(!l[k].isInt())return false;
    if(int(l["slots"])<1||int(l["slots"])>4||int(l["cpuPercent"])<1||int(l["cpuPercent"])>75||int(l["maxSeconds"])<1||int(l["maxSeconds"])>1800)return false;
    s.limits.slots=unsigned(int(l["slots"]));s.limits.cpuPercent=unsigned(int(l["cpuPercent"]));s.limits.maxSeconds=unsigned(int(l["maxSeconds"]));
    for(auto [k,v]:{std::pair{"ramPerJob",&s.limits.ramPerJob},{"totalRam",&s.limits.totalRam},{"tempBytes",&s.limits.tempBytes},{"transferBytes",&s.limits.transferBytes},{"cacheBytes",&s.limits.cacheBytes}})if(!unsignedId(l[k],*v))return false;
    if(s.limits.ramPerJob<(64ull<<20)||s.limits.ramPerJob>(4ull<<30)||s.limits.totalRam<s.limits.ramPerJob||s.limits.totalRam>(16ull<<30)||!s.limits.transferBytes||s.limits.transferBytes>(512ull<<20)||s.limits.tempBytes<s.limits.transferBytes||s.limits.tempBytes>(64ull<<30)||s.limits.cacheBytes>(16ull<<30))return false;
    out=s;return true;
}
}

#include <opendaw/bridge/HostResources.h>
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/instruments/Sf2Writer.h>
#include <opendaw/instruments/SoundFont.h>
#include <opendaw/model/DirectoryAccess.h>
#include "ClusterSecurity.h"
#include "HostPluginResources.h"
#include "HostEditorStreams.h"
#include <opendaw/bridge/ClusterNetwork.h>
#include <opendaw/bridge/ClusterHost.h>
#include <algorithm>
#include <condition_variable>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace opendaw::bridge::cluster
{
namespace
{
constexpr std::size_t maxFiles=8192,maxRows=65536,pageSize=64;
std::string utf8(const std::filesystem::path& path){const auto p=path.u8string();return {reinterpret_cast<const char*>(p.data()),p.size()};}
juce::String label(const std::string& s){return juce::String::fromUTF8(s.data(),int(s.size())).substring(0,256);}
bool uuid(const Json& v){return v.isString() && model::projectUuid(v.toString().toStdString());}
bool kind(const juce::String& s){return s=="soundfonts" || s=="tracks" || pluginResourceType(s);}
bool integer(const Json& v,int lo,int hi){return v.isInt() && int(v)>=lo && int(v)<=hi;}
struct Scan
{
    std::vector<std::filesystem::path> roots;
    Json rows=array();std::map<std::string,std::string> paths;
    std::atomic<std::size_t> files{},errors{},presets{};
    std::atomic<bool> done{};juce::String error;std::uint64_t generation{};
};
struct Load
{
    juce::String peer,session,request,hash;std::uint64_t connection{},revision{},generation{};
    std::string song,path;model::ObjectId track{};int bank{},program{};
    std::shared_ptr<instruments::SoundFontBank> font;juce::String error;std::atomic<bool> done{};bool cancelled{};unsigned permission{};
};
void scan(Scan& out,const juce::String& node,std::stop_token stop)
{
    std::set<std::filesystem::path> seen;
    for(const auto& root:out.roots)
    {
        std::error_code ec;
        std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;
        if(ec){out.error="Bibliotheksordner ist nicht lesbar: "+label(utf8(root));continue;}
        while(it!=end && !stop.stop_requested())
        {
            const auto entry=*it;it.increment(ec);if(ec){out.error="Ein Bibliotheksverzeichnis ist nicht lesbar";ec.clear();}
            if(!entry.is_regular_file(ec) || entry.is_symlink(ec))continue;
            const auto ext=juce::String(utf8(entry.path().extension())).toLowerCase();if(ext!=".sf2" && ext!=".sf3")continue;
            auto path=std::filesystem::weakly_canonical(entry.path(),ec);if(ec || !seen.insert(path).second)continue;
            const auto relative=path.lexically_relative(root);if(relative.empty() || relative.is_absolute() || *relative.begin()=="..")continue;
            if(out.files>=maxFiles){out.error="Dateilimit erreicht (8192)";break;}++out.files;
            auto row=object({{"host",node},{"library",label(utf8(root.filename()))},{"category",label(utf8(path.parent_path().lexically_relative(root)))},
                {"file",label(utf8(path.filename()))},{"name",""},{"bank",-1},{"program",-1},{"preset",""},{"bytes","0"},{"sha256",""},{"status","error"},{"available",false}});
            try
            {
                auto pin=model::DirectoryAccess::pinRead(path);const auto before=std::filesystem::last_write_time(path);const auto size=std::filesystem::file_size(path);
                row.getDynamicObject()->setProperty("bytes",id(size));
                std::vector<instruments::Preset> presets;std::string name;
                if(ext==".sf2")
                {
                    const auto info=instruments::inspectSf2(path,stop);if(!info.status.ok())throw std::runtime_error(info.status.detail);
                    name=info.name;for(const auto& p:info.presets)presets.push_back({p.bank,p.program,p.name});
                }
                else
                {
                    // The existing SF3 decoder is the authority for compressed
                    // banks. Only one bank is decoded at a time on this worker.
                    const auto info=instruments::loadSoundFont(path,false);if(!info.bank)throw std::runtime_error(info.error);
                    presets=info.bank->presets;name=utf8(path.stem());
                }
                if(presets.empty() || presets.size()>instruments::maxFontPresets)throw std::runtime_error("Keine unterstützten Presets");
                for(const auto& p:presets)if(p.bank<0 || p.bank>16383 || p.program<0 || p.program>127)throw std::runtime_error("Ungültige Bank-/Programmnummer");
                const auto hash=contentHash(path,instruments::maxFontFileBytes,stop);
                if(before!=std::filesystem::last_write_time(path) || size!=std::filesystem::file_size(path))throw std::runtime_error("Datei wurde während des Scans geändert");
                if(std::size_t(out.rows.size())+presets.size()>maxRows)throw std::runtime_error("Katalog-Presetlimit erreicht");
                out.paths.emplace(hash.toStdString(),utf8(path));
                for(const auto& p:presets)
                {
                    auto preset=row.clone();auto* o=preset.getDynamicObject();o->setProperty("name",label(name));o->setProperty("bank",p.bank);o->setProperty("program",p.program);o->setProperty("preset",label(p.name));o->setProperty("sha256",hash);o->setProperty("status","metadataVerified");o->setProperty("available",true);out.rows.append(preset);++out.presets;
                }
            }
            catch(const std::exception& e){row.getDynamicObject()->setProperty("status",label(e.what()));out.rows.append(row);++out.errors;}
        }
        if(stop.stop_requested() || out.files>=maxFiles)break;
    }
    if(stop.stop_requested())out.error="Scan abgebrochen";
    out.done.store(true,std::memory_order_release);
}
}
std::string resolveLocalSoundFont(const std::string& host,const std::string& hash)
{return instruments::soundFontLocation(host,hash);}

struct HostResources::Impl
{
    control::CommandService& commands;juce::String node;std::filesystem::path storage;Sender send;Authorizer authorized;
    std::function<bool(const juce::String&,unsigned)> commandAllowed;
    HostPluginResources plugins;
    HostEditorStreams editors;
    std::vector<std::filesystem::path> roots;Json rows=array();std::map<std::string,std::string> paths;
    std::shared_ptr<Scan> scanning;std::shared_ptr<Load> loading;std::jthread worker;
    std::uint64_t catalogGeneration{1};juce::String scanError;
    struct Client
    {
        juce::String session=juce::Uuid().toString(),query,type,error,grant;std::uint64_t connection{},generation{},revision{},projectGeneration{};
        juce::String song;Json rows=array(),pendingRows=array();std::size_t offset{},total{},bytes{},publishedBytes{};bool busy{},scanning{},firstLoad{};double sent{},started{};
    };
    struct Server {juce::String session,grant=juce::Uuid().toString();std::uint64_t connection{};std::map<juce::String,Json> results;std::deque<juce::String> order;};
    std::map<std::pair<juce::String,juce::String>,Client> clients;
    std::map<juce::String,Server> servers;
    std::map<juce::String,Json> operations;std::deque<juce::String> operationOrder;
    struct Pending {juce::String host;std::uint64_t connection{};Json message;double sent{},started{};};
    std::map<juce::String,Pending> pending;
    std::set<std::pair<juce::String,juce::String>> executing;
    Impl(control::CommandService& c,juce::String n,std::filesystem::path p,Sender s,Authorizer a):commands(c),node(std::move(n)),storage(std::move(p)),send(std::move(s)),authorized(std::move(a)),plugins(commands,node,storage/"plugin-presets"),editors(commands,node,send,[this](const juce::String& peer){return !commandAllowed || commandAllowed(peer,8)?authorized(peer):0;})
    {
        instruments::registerSoundFontLocations(node.toStdString(),{});
        try
        {
            const auto file=storage/"soundfont-sources.json";if(std::filesystem::is_regular_file(file) && std::filesystem::file_size(file)<65536)
            {
                const auto config=juce::JSON::parse(juce::File(juce::String(utf8(file))));
                if(config["directories"].isArray() && config["directories"].size()<=32)for(const auto& path:*config["directories"].getArray())if(path.isString() && path.toString().getNumBytesAsUTF8()<=4096)roots.push_back(std::filesystem::u8path(path.toString().toStdString()));
            }
            const auto catalog=storage/"soundfont-catalog.json";
            if(!roots.empty() && std::filesystem::is_regular_file(catalog) && std::filesystem::file_size(catalog)<=32*1024*1024)
            {
                const auto cache=juce::JSON::parse(juce::File(juce::String(utf8(catalog))));
                if(cache["host"].toString()==node && cache["rows"].isArray() && cache["rows"].size()<=int(maxRows) && cache["paths"].isObject())
                {
                    rows=cache["rows"];
                    for(const auto& item:cache["paths"].getDynamicObject()->getProperties())if(validContentHash(item.name.toString()) && item.value.isString() && item.value.toString().getNumBytesAsUTF8()<=4096)
                    {
                        const auto path=std::filesystem::u8path(item.value.toString().toStdString());
                        if(std::any_of(roots.begin(),roots.end(),[&](const auto& root){const auto r=path.lexically_relative(root);return !r.empty() && !r.is_absolute() && *r.begin()!="..";}))paths[item.name.toString().toStdString()]=item.value.toString().toStdString();
                    }
                    auto retained=array();for(const auto& row:*rows.getArray())if(!bool(row["available"]) || paths.contains(row["sha256"].toString().toStdString()))retained.append(row);rows=retained;
                    publishLocations();
                }
            }
        }
        catch(...){scanError="Katalogcache konnte nicht gelesen werden; erneuter Scan erforderlich";}
        commands.setSoundFontResolver([this](const model::SoundFontReference& f)
        {
            if(f.hostId!=node.toStdString() || f.contentHash.empty())return f.path;
            const auto candidate=resolveLocalSoundFont(f.hostId,f.contentHash);
            for(const auto& path:{candidate,f.path})if(!path.empty())
                try{if(instruments::soundFontContentHash(std::filesystem::u8path(path))==f.contentHash)return path;}catch(...){}
            return f.path; // Preserved reference; the graph reports the missing identity and stays silent.
        });
    }
    ~Impl(){commands.setSoundFontResolver({});worker.request_stop();if(worker.joinable())worker.join();}
    void publishLocations()
    {
        instruments::registerSoundFontLocations(node.toStdString(),paths);
    }
    Json header() const
    {const auto p=commands.clusterProject();return object({{"revision",id(commands.snapshot().revision)},{"projectGeneration",id(commands.projectGeneration())},{"song",juce::String(p->identity.songId)}});}
    Configuration pairingConfiguration() const
    {
        const auto folder=storage.parent_path();HostSettings host;Json json;
        const auto settings=folder/"host-settings.json";
        if(std::filesystem::exists(settings) && (!decode(juce::String(detail::readPrivate(settings,false,4096)),json) || !parseHostSettings(json,host)))return {};
        const auto file=folder/(host.role==HostRole::worker?"worker-configuration.json":"configuration.json");Configuration result;
        if(decode(juce::String(detail::readPrivate(file,false,131072)),json) && parseConfiguration(json,result))return result;return {};
    }
    Json local(const juce::String& type) const
    {
        auto result=header();auto* o=result.getDynamicObject();o->setProperty("host",node);o->setProperty("type",type);o->setProperty("generation",id(catalogGeneration));o->setProperty("online",true);o->setProperty("busy",false);o->setProperty("scanning",type=="soundfonts" && bool(scanning));o->setProperty("error",type=="soundfonts"?scanError:juce::String{});
        if(type=="soundfonts")o->setProperty("rows",rows);
        else if(pluginResourceType(type))
        {
            const auto catalog=plugins.catalog(type);
            for(const auto& property:catalog.getDynamicObject()->getProperties())o->setProperty(property.name,property.value);
        }
        else
        {
            const auto build=commands.audioBuildStatus();auto tracks=array();
            for(const auto& t:commands.clusterProject()->tracks)
            {
                juce::String loadState=t.instrument.kind==model::InstrumentKind::soundFont?"loading":"";
                if(t.instrument.kind==model::InstrumentKind::soundFont && build->revision==commands.snapshot().revision && !build->building)
                {
                    loadState="unavailable";for(const auto& f:build->fonts)if(f.id==t.instrument.soundFontId)loadState=f.error.empty()?"ready":"failed: "+label(f.error);
                }
                juce::String fontHost,hash;for(const auto& font:commands.clusterProject()->soundFonts)if(font.id==t.instrument.soundFontId){fontHost=juce::String(font.hostId);hash=juce::String(font.contentHash);}
                tracks.append(object({{"id",id(t.id)},{"name",label(t.name)},{"kind",int(t.kind)},{"font",id(t.instrument.soundFontId)},{"bank",t.instrument.bank},{"program",t.instrument.program},{"loadState",loadState},{"soundfontHost",fontHost},{"sha256",hash},{"verified",loadState=="ready" && hash.isNotEmpty()}}));
            }
            o->setProperty("rows",tracks);
        }
        return result;
    }
    void request(const juce::String& peer,Client& c)
    {
        auto v=object({{"kind","resource-query"},{"origin",node},{"session",c.session},{"request",c.query},{"type",c.type},{"offset",int(c.offset)},{"generation",id(c.generation)}});
        if(send(peer,v))c.sent=juce::Time::getMillisecondCounterHiRes();
    }
    void remember(const juce::String& request,Json result)
    {
        if(!operations.contains(request)){operationOrder.push_back(request);if(operationOrder.size()>128){operations.erase(operationOrder.front());operationOrder.pop_front();}}
        operations[request]=std::move(result);
    }
    void reply(const juce::String& peer,const juce::String& session,const juce::String& request,Json result)
    {
        result.getDynamicObject()->setProperty("kind","resource-result");result.getDynamicObject()->setProperty("origin",node);result.getDynamicObject()->setProperty("host",node);result.getDynamicObject()->setProperty("session",session);result.getDynamicObject()->setProperty("request",request);
        if(peer==node){remember(request,result);return;}
        const auto at=servers.find(peer);if(at==servers.end() || at->second.session!=session || authorized(peer)!=at->second.connection)return;
        auto& s=at->second;if(!s.results.contains(request)){s.order.push_back(request);if(s.order.size()>32){s.results.erase(s.order.front());s.order.pop_front();}}s.results[request]=result;send(peer,result);
    }
    void fail(const juce::String& peer,const juce::String& session,const juce::String& request,const juce::String& error)
    {reply(peer,session,request,object({{"state","failed"},{"error",error}}));}
    void execute(const juce::String& peer,std::uint64_t connection,const Json& v)
    {
        const auto session=v["session"].toString(),request=v["request"].toString();std::uint64_t revision{},generation{};model::ObjectId track{};
        if(!uuid(v["request"]) || !uuid(v["session"]) || v["targetHost"].toString()!=node)return;
        const auto resourceOp=v["action"]["op"].toString();
        const bool instrumentEdit=resourceOp=="assignSoundFont" && commandAllowed && commandAllowed(peer,8u|128u);
        const unsigned permission=8u|(instrumentEdit?128u:(resourceOp=="pluginRemove" || resourceOp=="pluginAutomationDelete" || resourceOp=="assignSoundFont")?64u:0u);
        if(peer!=node && commandAllowed && !commandAllowed(peer,permission)){fail(peer,session,request,"worker_permission_denied");return;}
        if(peer!=node)
        {
            const auto at=servers.find(peer);if(at==servers.end() || at->second.connection!=connection || at->second.session!=session || at->second.grant!=v["grant"].toString())return;
            if(const auto old=at->second.results.find(request);old!=at->second.results.end()){send(peer,old->second);return;}
        }
        if(executing.contains({peer,request}))return;
        if(!unsignedId(v["revision"],revision) || !unsignedId(v["projectGeneration"],generation) || generation!=commands.projectGeneration() || v["song"].toString()!=juce::String(commands.clusterProject()->identity.songId) || revision!=commands.snapshot().revision){fail(peer,session,request,"staleRevision");return;}
        if(commands.projectLifecycleLocked()){fail(peer,session,request,"projectBusy");return;}
        const auto action=v["action"];
        if(action["op"].toString()=="scanSoundFonts")
        {
            if(scanning || loading || roots.empty()){fail(peer,session,request,"scanBusyOrNoSources");return;}
            if(worker.joinable())worker.join();auto job=std::make_shared<Scan>();job->roots=roots;job->generation=catalogGeneration+1;scanning=job;
            worker=std::jthread([job,host=node](std::stop_token stop){scan(*job,host,stop);});
            reply(peer,session,request,object({{"state","assigned"},{"scanning",true}}));return;
        }
        if(action["op"].toString()=="pluginEditorOpen")
        {
            model::ObjectId slot{};
            if(peer==node)
            {const auto result=unsignedId(action["slot"],slot)?commands.execute(control::PluginAction{control::PluginActionKind::editor,slot}):control::Result{control::Error::invalidPlugin};reply(peer,session,request,object({{"state",result.ok()?"assigned":"failed"},{"error",juce::String::fromUTF8(control::errorMessage(result.error))}}));return;}
            if(!unsignedId(action["slot"],slot) || !slot){fail(peer,session,request,"invalidPlugin");return;}
            if(action.hasProperty("track"))
            {
                model::ObjectId track{};
                const auto project=commands.clusterProject();
                if(!unsignedId(action["track"],track) || std::none_of(project->plugins.begin(),project->plugins.end(),[&](const auto& plugin){return plugin.id==slot && plugin.channel==track;}))
                {fail(peer,session,request,"pluginTrackMismatch");return;}
            }
            const auto key=std::pair{peer,request};executing.insert(key);
            struct Guard{Impl& owner;std::pair<juce::String,juce::String> key;~Guard(){owner.executing.erase(key);}} guard{*this,key};
            // The pin is local; the current TLS connection authenticated it.
            juce::String fingerprint,hostName;
            try{for(const auto& paired:pairingConfiguration().peers)if(paired.id==peer && paired.enabled){fingerprint=paired.fingerprint;hostName=paired.name;break;}}catch(...){}
            reply(peer,session,request,editors.open(peer,connection,slot,fingerprint,hostName));return;
        }
        if(action["op"].toString().startsWith("plugin"))
        {
            const auto key=std::pair{peer,request};executing.insert(key);
            struct Guard {Impl& owner;std::pair<juce::String,juce::String> key;~Guard(){owner.executing.erase(key);}} guard{*this,key};
            reply(peer,session,request,plugins.execute(action));return;
        }
        if(action["op"].toString()!="assignSoundFont"){fail(peer,session,request,"unsupportedOperation");return;}
        if(loading){if(loading->peer!=peer || loading->request!=request)fail(peer,session,request,"busy");return;}
        const auto hash=action["sha256"].toString();
        if(!validContentHash(hash) || !integer(action["bank"],0,16383) || !integer(action["program"],0,127) || !unsignedId(action["track"],track) || !track || !paths.contains(hash.toStdString())){fail(peer,session,request,"fontUnavailable");return;}
        const auto project=commands.clusterProject();
        if(std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==track && t.kind==model::TrackKind::midi;})){fail(peer,session,request,"midiTrackRequired");return;}
        auto job=std::make_shared<Load>();job->peer=peer;job->connection=connection;job->session=session;job->request=request;job->hash=hash;job->revision=revision;job->generation=generation;job->song=v["song"].toString().toStdString();job->track=track;job->bank=int(action["bank"]);job->program=int(action["program"]);job->path=paths.at(hash.toStdString());
        job->permission=permission;
        if(scanning){fail(peer,session,request,"scanBusy");return;}
        if(worker.joinable())worker.join();loading=job;
        worker=std::jthread([job](std::stop_token stop)
        {
            try
            {
                const auto path=std::filesystem::u8path(job->path);auto pin=model::DirectoryAccess::pinRead(path);
                if(contentHash(path,instruments::maxFontFileBytes,stop)!=job->hash)throw std::runtime_error("SoundFont-Identität wurde geändert; neu scannen");
                auto loaded=instruments::loadSoundFont(path);if(!loaded.bank)throw std::runtime_error(loaded.error);
                if(std::none_of(loaded.bank->presets.begin(),loaded.bank->presets.end(),[&](const auto& p){return p.bank==job->bank && p.program==job->program;}))throw std::runtime_error("Bank/Programm fehlt in dieser SoundFont");
                if(contentHash(path,instruments::maxFontFileBytes,stop)!=job->hash)throw std::runtime_error("SoundFont während des Ladens geändert");
                job->font=std::move(loaded.bank);
            }
            catch(const std::exception& e){job->error=label(e.what());}
            job->done.store(true,std::memory_order_release);
        });
    }
    void pump()
    {
        editors.pump();
        const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto it=pending.begin();it!=pending.end();)
        {
            auto& p=it->second;
            if(authorized(p.host)!=p.connection || now-p.started>30000)
            {remember(it->first,object({{"host",p.host},{"state","failed"},{"error",authorized(p.host)!=p.connection?"offline":"commandTimeout"}}));it=pending.erase(it);continue;}
            if(now-p.sent>1000 && send(p.host,p.message))p.sent=now;
            ++it;
        }
        if(scanning && scanning->done.load(std::memory_order_acquire))
        {
            auto job=std::move(scanning);if(worker.joinable())worker.join();rows=job->rows;paths=job->paths;scanError=job->error;++catalogGeneration;publishLocations();
            try
            {
                detail::secureDirectory(storage);auto mapping=object({});for(const auto& [hash,path]:paths)mapping.getDynamicObject()->setProperty(juce::Identifier(juce::String(hash)),juce::String(path));
                // Persist only local catalogue metadata. Never samples or keys.
                detail::writePrivate(storage/"soundfont-catalog.json",juce::JSON::toString(object({{"host",node},{"rows",rows},{"paths",mapping}}),true).toStdString());
            }
            catch(...){scanError="Katalog gelesen, Cache konnte nicht gespeichert werden";}
        }
        for(auto& [key,c]:clients)
        {
            if(c.connection!=authorized(key.first)){c.busy=false;c.error="offline";continue;}
            if(c.busy && now-c.started>30000){c.busy=false;c.error="catalogueTimeout";continue;}
            if(c.busy && now-c.sent>1000)request(key.first,c);
        }
        std::erase_if(servers,[&](const auto& s){return authorized(s.first)!=s.second.connection;});
        if(!loading || !loading->done.load(std::memory_order_acquire))return;
        auto job=std::move(loading);if(worker.joinable())worker.join();
        if(job->peer!=node && authorized(job->peer)!=job->connection)return;
        if(job->cancelled || job->peer!=node && commandAllowed && !commandAllowed(job->peer,job->permission)){fail(job->peer,job->session,job->request,"worker_permission_denied");return;}
        if(job->error.isNotEmpty()){fail(job->peer,job->session,job->request,job->error);return;}
        if(commands.projectGeneration()!=job->generation || commands.snapshot().revision!=job->revision || commands.clusterProject()->identity.songId!=job->song || commands.projectLifecycleLocked()){fail(job->peer,job->session,job->request,"staleRevision");return;}
        const auto project=commands.clusterProject();model::ObjectId font{};
        std::string previousPath;
        for(const auto& f:project->soundFonts)if(std::filesystem::u8path(f.path).lexically_normal()==std::filesystem::u8path(job->path).lexically_normal() || f.hostId==node.toStdString() && f.contentHash==job->hash.toStdString()){font=f.id;previousPath=f.path;break;}
        control::SessionTransaction tx;
        if(!font){font=project->nextId;tx.edits.push_back(control::LoadSoundFont{std::filesystem::u8path(job->path),utf8(std::filesystem::u8path(job->path).stem())});}
        else if(previousPath!=job->path)tx.edits.push_back(control::RelinkSoundFont{font,std::filesystem::u8path(job->path)});
        tx.edits.push_back(control::BindSoundFontIdentity{font,node.toStdString(),job->hash.toStdString()});
        tx.edits.push_back(control::AssignInstrument{job->track,{model::InstrumentKind::soundFont,font,job->bank,job->program}});
        const auto applied=commands.execute(tx,job->revision);
        if(!applied.ok()){fail(job->peer,job->session,job->request,juce::String::fromUTF8(control::errorMessage(applied.error)));return;}
        reply(job->peer,job->session,job->request,object({{"state","assigned"},{"error",""},{"track",id(job->track)},{"font",id(font)},{"sha256",job->hash},{"bank",job->bank},{"program",job->program},{"revision",id(commands.snapshot().revision)},{"loadState","verified; engine graph loading"}}));
    }
};
HostResources::HostResources(control::CommandService& c,juce::String n,std::filesystem::path p,Sender s,Authorizer a):impl_(std::make_unique<Impl>(c,std::move(n),std::move(p),std::move(s),std::move(a))){}
HostResources::~HostResources()=default;
void HostResources::pump(){impl_->pump();}
void HostResources::cancelLocalSoundFontAssignment(){if(impl_->loading && impl_->loading->peer==impl_->node)impl_->loading->cancelled=true;}
juce::String HostResources::localNode() const{return impl_->node;}
juce::String HostResources::addSoundFontDirectory(const std::filesystem::path& path)
{
    auto& s=*impl_;if(s.scanning || s.loading)return "busy";
    try
    {
        const auto root=std::filesystem::canonical(path);const auto name=utf8(root);
        if(!root.is_absolute() || !std::filesystem::is_directory(root) || name.starts_with("\\\\") || name.starts_with("//") || s.roots.size()>=32)return "Lokaler Bibliotheksordner erforderlich (maximal 32)";
        if(std::find(s.roots.begin(),s.roots.end(),root)!=s.roots.end())return {};
        auto roots=s.roots;roots.push_back(root);auto directories=array();for(const auto& r:roots)directories.append(juce::String(utf8(r)));
        detail::secureDirectory(s.storage);detail::writePrivate(s.storage/"soundfont-sources.json",juce::JSON::toString(object({{"version",1},{"directories",directories}}),true).toStdString());s.roots=std::move(roots);return {};
    }
    catch(...){return "Bibliotheksordner konnte nicht registriert werden";}
}
juce::String HostResources::scanSoundFonts()
{
    auto& s=*impl_;if(s.scanning || s.loading)return "busy";if(s.roots.empty())return "Keine lokalen SoundFont-Quellen registriert";
    if(s.worker.joinable())s.worker.join();auto job=std::make_shared<Scan>();job->roots=s.roots;job->generation=s.catalogGeneration+1;s.scanning=job;
    s.worker=std::jthread([job,node=s.node](std::stop_token stop){scan(*job,node,stop);});return {};
}
juce::String HostResources::removeSoundFontDirectory(std::size_t index)
{
    auto& s=*impl_;if(s.scanning || s.loading)return "busy";if(index>=s.roots.size())return "sourceNotFound";
    try
    {
        auto roots=s.roots;roots.erase(roots.begin()+index);auto directories=array();for(const auto& root:roots)directories.append(juce::String(utf8(root)));
        detail::secureDirectory(s.storage);detail::writePrivate(s.storage/"soundfont-sources.json",juce::JSON::toString(object({{"version",1},{"directories",directories}}),true).toStdString());
        s.roots=std::move(roots);s.rows=array();s.paths.clear();++s.catalogGeneration;s.publishLocations();
        if(!s.roots.empty())return scanSoundFonts();return {};
    }
    catch(...){return "Quelle konnte nicht entfernt werden";}
}
Json HostResources::localSoundFontSources() const
{
    const auto& s=*impl_;auto dirs=array();for(const auto& p:s.roots)dirs.append(juce::String(utf8(p)));
    return object({{"directories",dirs},{"scanning",bool(s.scanning)},{"files",int(s.scanning?s.scanning->files.load():s.paths.size())},{"errors",int(s.scanning?s.scanning->errors.load():0)},{"presets",int(s.scanning?s.scanning->presets.load():s.rows.size())},{"error",s.scanError}});
}
Json HostResources::catalog(const juce::String& host,const juce::String& type) const
{
    const auto& s=*impl_;if(host==s.node)return s.local(type);
    const auto at=s.clients.find({host,type});if(at==s.clients.end())return object({{"host",host},{"online",s.authorized(host)!=0},{"rows",array()},{"error","Katalog noch nicht abgefragt"}});
    const auto& c=at->second;return object({{"host",host},{"type",type},{"rows",c.rows},{"busy",c.busy},{"scanning",c.scanning},{"online",c.connection==s.authorized(host) && c.connection!=0},{"error",c.error},{"generation",id(c.generation)},{"revision",id(c.revision)},{"projectGeneration",id(c.projectGeneration)},{"song",c.song}});
}
juce::String HostResources::refresh(const juce::String& host,const juce::String& type)
{
    auto& s=*impl_;if(!kind(type))return "unsupportedCatalog";if(host==s.node)return {};
    const auto connection=s.authorized(host);if(!connection)return juce::String::fromUTF8("Host offline oder C3.8-Ressourcensteuerung nicht unterstützt");
    if(!s.clients.contains({host,type}) && s.clients.size()>=128)
    {
        auto oldest=s.clients.end();
        for(auto it=s.clients.begin();it!=s.clients.end();++it)if(it->first.second!="tracks" && !it->second.busy && (oldest==s.clients.end() || it->second.sent<oldest->second.sent))oldest=it;
        if(oldest==s.clients.end())return "catalogueViewLimit";s.clients.erase(oldest);
    }
    auto& c=s.clients[{host,type}];if(c.busy && c.connection==connection)return {};
    const auto session=c.connection==connection?c.session:juce::Uuid().toString();const auto previous=c.rows;const auto previousBytes=c.publishedBytes;
    c={};c.session=session;c.rows=previous;c.publishedBytes=previousBytes;c.firstLoad=previous.size()==0;c.connection=connection;c.type=type;c.query=juce::Uuid().toString();c.busy=true;c.started=juce::Time::getMillisecondCounterHiRes();s.request(host,c);return {};
}
juce::String HostResources::command(const juce::String& host,const Json& action)
{
    auto& s=*impl_;if(!action.isObject() || encode(action).getNumBytesAsUTF8()>1024)return {};
    const auto request=juce::Uuid().toString();auto message=s.header();auto* o=message.getDynamicObject();
    if(host!=s.node)
    {
        const auto at=s.clients.find({host,"tracks"});if(at==s.clients.end() || at->second.busy || at->second.error.isNotEmpty() || at->second.connection!=s.authorized(host) || !at->second.connection)return {};
        const auto& c=at->second;o->setProperty("revision",id(c.revision));o->setProperty("projectGeneration",id(c.projectGeneration));o->setProperty("song",c.song);o->setProperty("session",c.session);o->setProperty("grant",c.grant);
    }
    else o->setProperty("session",juce::Uuid().toString());
    o->setProperty("kind","resource-command");o->setProperty("origin",s.node);o->setProperty("targetHost",host);o->setProperty("request",request);o->setProperty("action",action);
    s.remember(request,object({{"host",host},{"state","pending"},{"request",request}}));
    if(host==s.node)s.execute(host,0,message);
    else
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();s.pending[request]={host,s.authorized(host),message,0,now};
        if(s.send(host,message))s.pending[request].sent=now;
    }
    return request;
}
Json HostResources::operation(const juce::String& request) const
{const auto& s=*impl_;const auto at=s.operations.find(request);return at==s.operations.end()?Json():at->second;}
bool HostResources::watchEditor(const juce::String& host,const juce::String& request,const juce::String& session){return impl_->editors.watch(host,request,session);}
control::RemotePluginPreferences& HostResources::preferences(){return impl_->commands.remotePluginPreferences;}
juce::String HostResources::hostLabel(const juce::String& host) const
{
    if(host==impl_->node)return juce::SystemStats::getComputerName();
    try{for(const auto& peer:impl_->pairingConfiguration().peers)if(peer.id==host)return peer.name;}catch(...){}
    return host;
}
Json HostResources::editorStatus(const juce::String& request) const{return impl_->editors.status(request);}
std::shared_ptr<const control::EditorFrame> HostResources::editorFrame(const juce::String& request) const{return impl_->editors.frame(request);}
control::Result HostResources::submitEditorInput(const juce::String& request,const control::EditorInput& input){return impl_->editors.input(request,input);}
void HostResources::closeEditor(const juce::String& request){impl_->editors.close(request);}
void HostResources::receive(const juce::String& peer,std::uint64_t connection,const Json& v)
{
    if(v["kind"].toString().startsWith("editor-")){impl_->editors.receive(peer,connection,v);return;}
    auto& s=*impl_;if(!connection || s.authorized(peer)!=connection || v["origin"].toString()!=peer || !uuid(v["session"]) || !uuid(v["request"]) || encode(v).getNumBytesAsUTF8()>65536)return;
    const auto session=v["session"].toString(),request=v["request"].toString(),type=v["type"].toString(),message=v["kind"].toString();
    if(message=="resource-query")
    {
        if(!kind(type) || !integer(v["offset"],0,int(maxRows)))return;
        auto& server=s.servers[peer];if(server.connection!=connection){server={};server.connection=connection;}
        // Independent catalogue clients have separate sessions. Only the tracks
        // session grants revision-bound commands; browsing fonts cannot replace it.
        if(type=="tracks")server.session=session;
        const auto catalog=s.local(type),rows=catalog["rows"];const int offset=int(v["offset"]),total=rows.size();if(offset>total)return;
        auto result=s.header();auto* o=result.getDynamicObject();o->setProperty("kind","resource-page");o->setProperty("origin",s.node);o->setProperty("session",session);o->setProperty("request",request);o->setProperty("grant",server.grant);o->setProperty("type",type);o->setProperty("generation",type=="tracks"?id(s.commands.snapshot().revision):catalog["generation"]);o->setProperty("offset",offset);o->setProperty("total",total);o->setProperty("scanning",catalog["scanning"]);o->setProperty("error",catalog["error"]);
        auto page=array();std::size_t bytes{};
        for(int i=offset;i<std::min(total,offset+int(pageSize));++i){const auto rowBytes=encode(rows[i]).getNumBytesAsUTF8()+1;if(bytes+rowBytes>48000)break;bytes+=rowBytes;page.append(rows[i]);}
        o->setProperty("rows",page);s.send(peer,result);return;
    }
    if(message=="resource-command"){s.execute(peer,connection,v);return;}
    if(message=="resource-page")
    {
        const auto at=s.clients.find({peer,type});if(at==s.clients.end())return;auto& c=at->second;
        std::uint64_t generation{},revision{},projectGeneration{};
        if(c.session!=session || c.query!=request || c.connection!=connection || !c.busy || !uuid(v["grant"]) || !integer(v["offset"],0,int(maxRows)) || std::size_t(int(v["offset"]))!=c.offset || !integer(v["total"],0,int(maxRows)) || !v["rows"].isArray() || v["rows"].size()>int(pageSize) || !unsignedId(v["generation"],generation) || !unsignedId(v["revision"],revision) || !unsignedId(v["projectGeneration"],projectGeneration))return;
        const bool projectScope=type=="tracks" || type=="slots" || type.startsWith("parameters:") || type.startsWith("parameter:") || type.startsWith("automation:");
        if(c.offset && (generation!=c.generation || projectScope && (revision!=c.revision || projectGeneration!=c.projectGeneration || v["song"].toString()!=c.song) || std::size_t(int(v["total"]))!=c.total)){c.busy=false;c.error=juce::String::fromUTF8("Katalog oder Song während der Abfrage geändert; Aktualisieren");return;}
        if(c.offset && c.grant!=v["grant"].toString()){c.busy=false;c.error="staleScope";return;}
        c.grant=v["grant"].toString();c.generation=generation;c.revision=revision;c.projectGeneration=projectGeneration;c.song=v["song"].toString();c.total=std::size_t(int(v["total"]));c.scanning=bool(v["scanning"]);
        if(c.offset+std::size_t(v["rows"].size())>c.total || v["rows"].size()==0 && c.offset<c.total){c.busy=false;c.error="invalidPage";return;}
        const auto bytes=encode(v["rows"]).getNumBytesAsUTF8();
        std::size_t totalBytes{};for(const auto& [key,client]:s.clients)totalBytes+=std::max(client.bytes,client.publishedBytes);
        if(c.bytes+bytes>32*1024*1024 || totalBytes+bytes>64*1024*1024){c.busy=false;c.error="catalogueLimit";return;}c.bytes+=bytes;
        for(const auto& row:*v["rows"].getArray())
        {
            if(!row.isObject() || row.getDynamicObject()->getProperties().size()>16){c.busy=false;c.error="invalidRow";return;}
            if(type=="soundfonts")
            {
                bool valid=row["host"].toString()==peer && row["available"].isBool() && integer(row["bank"],-1,16383) && integer(row["program"],-1,127);
                for(const auto* field:{"library","category","file","name","preset","status"})valid&=row[field].isString() && row[field].toString().length()<=256;
                valid&=!bool(row["available"]) || validContentHash(row["sha256"].toString());
                if(!valid){c.busy=false;c.error="invalidSoundFontRow";return;}
            }
            else if(pluginResourceType(type))
            {
                if(!validPluginResourceRow(type,row,peer)){c.busy=false;c.error="invalidPluginRow";return;}
            }
            else
            {
                std::uint64_t id{};if(!unsignedId(row["id"],id) || !id || !row["name"].isString() || row["name"].toString().length()>256 || !integer(row["kind"],0,3)){c.busy=false;c.error="invalidTrackRow";return;}
            }
            c.pendingRows.append(row.clone());
        }
        c.offset+=std::size_t(v["rows"].size());
        c.busy=c.offset<c.total;c.error=v["error"].toString().substring(0,512);
        if(c.firstLoad || !c.busy)c.rows=c.pendingRows;
        if(!c.busy){c.publishedBytes=c.bytes;c.pendingRows=array();}
        if(c.busy)s.request(peer,c);return;
    }
    if(message=="resource-result")
    {
        const auto at=s.operations.find(request);const auto client=s.clients.find({peer,"tracks"});
        if(at==s.operations.end() || client==s.clients.end() || client->second.session!=session || client->second.connection!=connection || at->second["host"].toString()!=peer)return;
        s.pending.erase(request);s.remember(request,v.clone());
    }
}
void HostResources::setCommandAuthorization(std::function<bool(const juce::String&,unsigned)> check){impl_->commandAllowed=std::move(check);}

}

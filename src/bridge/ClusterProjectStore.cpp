#include "ClusterProjectStore.h"
#include "ClusterSecurity.h"
#include <opendaw/bridge/HostResources.h>
#include <opendaw/instruments/SoundFont.h>
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/ExclusiveOutput.h>
#include <mbedtls/sha256.h>
#include <fstream>
#include <map>
#include <set>
#include <thread>

namespace opendaw::bridge::cluster
{
namespace
{
void require(bool b,const char* error){if(!b)throw std::runtime_error(error);}
std::set<std::string> resources(const model::ProjectState& p)
{
    std::set<std::string> paths;const auto add=[&](const std::string& s){if(!s.empty())paths.insert(s);};
    for(const auto& font:p.soundFonts)add(font.path);
    for(const auto& t:p.tracks)
    {
        for(const auto& c:t.audioClips)add(c.sourcePath);
        if(t.instrument.kind==model::InstrumentKind::sampler){add(t.instrument.sampler.path);for(const auto& z:t.instrument.sampler.zones)add(z.path);}
        if(t.clusterPlayback.rendered)add(t.clusterPlayback.rendered->path);
    }
    require(paths.size()<=1024,"Zu viele externe Medienreferenzen");return paths;
}
Json manifest(const model::ProjectState& p,std::stop_token stop)
{
    auto rows=array();for(const auto& source:resources(p))
    {
        const auto path=std::filesystem::u8path(source);require(path.is_absolute() && !source.starts_with("\\\\") && !source.starts_with("//"),"Lokale Medienreferenz erforderlich");
        auto pin=model::DirectoryAccess::pinRead(path);const auto hash=contentHash(path,512ull<<20,stop);const auto bytes=std::filesystem::file_size(path);
        require(bytes>0,"Leere externe Mediendatei");rows.append(object({{"path",juce::String(source)},{"sha256",hash},{"bytes",id(bytes)}}));
    }
    return rows;
}
void validateManifest(const model::ProjectState& p,const std::string& data,bool local,std::stop_token stop)
{
    require(data.size()<=1024*1024,"Medienmanifest zu groß");const auto rows=juce::JSON::parse(juce::String::fromUTF8(data.data(),int(data.size())));
    require(rows.isArray() && rows.size()<=1024,"Ungültiges Medienmanifest");std::set<std::string> seen;
    for(const auto& row:*rows.getArray())
    {
        std::uint64_t bytes{};require(row.isObject() && row["path"].isString() && row["path"].toString().getNumBytesAsUTF8()<=model::maxSourcePathBytes && validContentHash(row["sha256"].toString()) && unsignedId(row["bytes"],bytes) && bytes>0 && bytes<=512ull<<20,"Ungültige Medienidentität");
        const auto source=row["path"].toString().toStdString();require(seen.insert(source).second,"Doppelte Medienreferenz");
        if(local)
        {
            const auto path=std::filesystem::u8path(source);require(path.is_absolute() && !source.starts_with("\\\\") && !source.starts_with("//"),"Medienpfad nicht lokal zugeordnet");auto pin=model::DirectoryAccess::pinRead(path);
            require(std::filesystem::file_size(path)==bytes && contentHash(path,512ull<<20,stop)==row["sha256"].toString(),"Externes Medium fehlt oder seine Identität hat sich geändert");
        }
    }
    require(seen==resources(p),"Medienmanifest deckt die Projektressourcen nicht exakt ab");
}
struct Temporary
{
    std::filesystem::path path;
    ~Temporary(){std::error_code ec;std::filesystem::remove(path,ec);}
};
template<class F>std::shared_ptr<CheckpointTask> task(F work)
{
    static std::atomic<unsigned> running{0};
    auto result=std::make_shared<CheckpointTask>();const auto access=model::DirectoryAccess::current();
    if(running.fetch_add(1)>=20){--running;result->error="Checkpoint-Aufgabenlimit erreicht";result->done.store(true);return result;}
    std::thread([result,access,work=std::move(work)]() mutable
    {
        try{model::DirectoryAccess::Scope scope(access);work(*result);}
        catch(const std::exception& e){result->error=juce::String::fromUTF8(e.what());}
        catch(...){result->error="Projekt-Checkpoint konnte nicht verarbeitet werden.";}
        result->done.store(true,std::memory_order_release);
        --running;
    }).detach();return result;
}
}
juce::String checkpointHash(const std::string& data,const std::string& assets)
{
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);std::array<unsigned char,32> digest{};
    const auto add=[&](const std::string& s){return mbedtls_sha256_update(&ctx,reinterpret_cast<const unsigned char*>(s.data()),s.size())==0;};
    const bool ok=mbedtls_sha256_starts(&ctx,0)==0 && add(data) && add("\n") && add(assets) && mbedtls_sha256_finish(&ctx,digest.data())==0;
    mbedtls_sha256_free(&ctx);require(ok,"Checkpoint-Prüfsumme fehlgeschlagen");return juce::String::toHexString(digest.data(),int(digest.size()),0);
}
Json checkpointJson(const model::ClusterCheckpoint& c)
{return object({{"node",juce::String(c.nodeId)},{"revision",id(c.localRevision)},{"sha256",juce::String(c.sha256)},{"data",juce::String::fromUTF8(c.data.data(),int(c.data.size()))},{"assets",juce::String::fromUTF8(c.assets.data(),int(c.assets.size()))}});}
bool parseCheckpoint(const Json& v,model::ClusterCheckpoint& c)
{
    if(!v.isObject() || !v["node"].isString() || !model::projectUuid(v["node"].toString().toStdString()) || !unsignedId(v["revision"],c.localRevision) || !validContentHash(v["sha256"].toString()) || !v["data"].isString() || !v["assets"].isString() || v["data"].toString().getNumBytesAsUTF8()>model::maxClusterCheckpointBytes || v["assets"].toString().getNumBytesAsUTF8()>1024*1024)return false;
    c.nodeId=v["node"].toString().toStdString();c.sha256=v["sha256"].toString().toStdString();c.data=v["data"].toString().toStdString();c.assets=v["assets"].toString().toStdString();return !c.data.empty();
}
std::shared_ptr<CheckpointTask> captureCheckpoint(std::shared_ptr<const model::ProjectState> source,const juce::String& node,const model::ProjectIdentity& identity,std::uint64_t revision,const std::filesystem::path& scratch)
{
    return task([source=std::move(source),node,identity,revision,scratch](CheckpointTask& out)
    {
        require(bool(source),"Projektzustand fehlt");auto project=std::make_shared<model::ProjectState>(*source);project->identity=identity;project->clusterCheckpoints.clear();project->clusterSaveRevision.clear();
        require(model::validProject(*project),"Ungültiger Projektzustand");const auto assets=manifest(*project,out.stop.get_token());
        detail::secureDirectory(scratch);Temporary file{scratch/(juce::Uuid().toString().toStdString()+".opendaw")};
        {model::DirectoryAccess::Scope internal(nullptr);require(control::writeProjectFile(file.path,*project,project->nextId).ok(),"Projekt-Checkpoint konnte nicht atomar geschrieben werden");}
        const auto size=std::filesystem::file_size(file.path);require(size<=model::maxClusterCheckpointBytes,"Worker-Checkpoint überschreitet 8 MiB");
        std::ifstream in(file.path,std::ios::binary);std::string data((std::istreambuf_iterator<char>(in)),{});require(in.eof() || !in.fail(),"Checkpoint-Lesefehler");
        const auto media=juce::JSON::toString(assets,true,17).toStdString();out.checkpoint={node.toStdString(),checkpointHash(data,media).toStdString(),std::move(data),media,revision};out.project=std::move(project);
    });
}
std::shared_ptr<CheckpointTask> verifyCheckpoint(model::ClusterCheckpoint checkpoint,const model::ProjectIdentity& identity,const std::filesystem::path& scratch,bool local)
{
    return task([checkpoint=std::move(checkpoint),identity,scratch,local](CheckpointTask& out) mutable
    {
        require(checkpoint.data.size()<=model::maxClusterCheckpointBytes && checkpointHash(checkpoint.data,checkpoint.assets).toStdString()==checkpoint.sha256,"Checkpoint-Prüfsumme stimmt nicht");
        detail::secureDirectory(scratch);Temporary file{scratch/(juce::Uuid().toString().toStdString()+".opendaw")};
        {model::ExclusiveOutput output(file.path);output.write(checkpoint.data.data(),std::streamsize(checkpoint.data.size()));output.close();require(bool(output),"Privater Checkpoint konnte nicht exklusiv geschrieben werden");}
        auto project=std::make_shared<model::ProjectState>();require(control::readProjectFile(file.path,*project).ok(),"Worker-Projekt konnte nicht validiert werden");
        require(project->identity==identity && project->clusterCheckpoints.empty() && project->clusterSaveRevision.empty(),"Fremde Generation oder verschachtelter Worker-Checkpoint");
        validateManifest(*project,checkpoint.assets,false,out.stop.get_token());
        if(local)
        {
            auto rows=juce::JSON::parse(juce::String(checkpoint.assets));
            for(auto& font:project->soundFonts)if(!font.contentHash.empty())
            {
                require(font.hostId==checkpoint.nodeId,"SoundFont gehört zu einem anderen Host");
                const auto resolved=resolveLocalSoundFont(font.hostId,font.contentHash);
                const auto path=resolved.empty()?font.path:resolved;
                require(instruments::soundFontContentHash(std::filesystem::u8path(path))==font.contentHash,"Gespeicherte SoundFont fehlt oder hat eine andere Identität");
                for(auto& row:*rows.getArray())if(row["path"].toString().toStdString()==font.path)
                {require(row["sha256"].toString().toStdString()==font.contentHash,"SoundFont-Manifestidentität stimmt nicht");row.getDynamicObject()->setProperty("path",juce::String(path));}
                font.path=path;
            }
            validateManifest(*project,juce::JSON::toString(rows,true).toStdString(),true,out.stop.get_token());
        }
        out.checkpoint=std::move(checkpoint);out.project=std::move(project);
    });
}
}

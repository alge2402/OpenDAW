#include "ClusterSharedAssets.h"
#include "ClusterSecurity.h"
#include "../engine/AudioFileDecoder.h"
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#include <chrono>
#include <algorithm>
namespace opendaw::bridge::cluster
{
namespace
{
void require(bool b){if(!b)throw std::runtime_error("assetUnavailable");}
std::uint64_t whole(const Json& v){std::uint64_t n{};require(unsignedId(v,n));return n;}
std::string utf8(const std::filesystem::path& p){const auto s=p.u8string();return {s.begin(),s.end()};}
std::string digest(const Json& d){require(d.isObject() && validContentHash(d["sha256"].toString()));return d["sha256"].toString().toStdString();}
Json mediaDescriptor(const std::filesystem::path& path,const std::string& hash,std::uint64_t bytes,std::stop_token stop)
{
    auto opened=engine::openAudioFile(path,stop);require(bool(opened.decoder));const auto& info=opened.decoder->info;
    require(info.frames>0 && info.channels>=1 && info.channels<=2);
    return object({{"sha256",juce::String(hash)},{"bytes",id(bytes)},{"frames",id(info.frames)},{"rate",id(info.sampleRate)},{"channels",id(info.channels)}});
}
}
SharedAssets::SharedAssets(std::filesystem::path p):root_(std::move(p)),thread_([this](std::stop_token s){run(s);}){}
SharedAssets::~SharedAssets(){thread_.request_stop();wake_.notify_all();if(thread_.joinable())thread_.join();}
Json SharedAssets::prepare(const std::string& path,const std::string& token,const Json& expected)
{
    std::lock_guard lock(mutex_);if(paused_.contains(token))return {};const auto at=paths_.find(path);
    if(at!=paths_.end())
    {
        if(expected.isObject() && digest(expected)==digest(at->second.descriptor) || !expected.isObject() && at->second.fresh)
        {at->second.fresh=false;allowed_[token].insert(digest(at->second.descriptor));return at->second.descriptor.clone();}
    }
    if(expected.isObject() && validContentHash(expected["sha256"].toString()))
    {
        const auto cached=hashes_.find(expected["sha256"].toString().toStdString());
        if(cached!=hashes_.end() && whole(cached->second.descriptor["bytes"])==whole(expected["bytes"]))
        {paths_[path]=cached->second;allowed_[token].insert(digest(expected));return cached->second.descriptor.clone();}
    }
    if(work_.size()<128 && preparing_.insert(path).second){work_.push_back({token,path,expected});wake_.notify_one();}
    return {};
}
std::string SharedAssets::resolve(const Json& descriptor,const std::string& token)
{
    try
    {
        const auto hash=digest(descriptor);const auto bytes=whole(descriptor["bytes"]);require(bytes && bytes<=maxAsset);
        std::lock_guard lock(mutex_);if(paused_.contains(token))return {};const auto at=hashes_.find(hash);
        if(at!=hashes_.end() && allowed_.contains(token) && allowed_.at(token).contains(hash))
        {
            require(whole(at->second.descriptor["bytes"])==bytes);
            for(const auto* field:{"frames","rate","channels"})if(descriptor.hasProperty(field))require(whole(descriptor[field])==whole(at->second.descriptor[field]));
            return at->second.path;
        }
        const auto key=token+":"+hash;
        if(work_.size()<128 && (!retryAfter_.contains(key) || juce::Time::getMillisecondCounterHiRes()>=retryAfter_.at(key)) && requested_.insert(key).second){work_.push_back({token,{},object({{"op","fetch"},{"sha256",juce::String(hash)},{"bytes",id(bytes)}})});wake_.notify_one();}
    }
    catch(...){std::lock_guard lock(mutex_);errors_[token]="assetUnavailable";}
    return {};
}
void SharedAssets::receive(const std::string& token,const Json& packet)
{
    const auto rejected=[&]{std::lock_guard lock(mutex_);errors_[token]="assetUnavailable";};
    const auto* body=packet.getDynamicObject();if(!body || body->getProperties().size()>5){rejected();return;}
    for(const auto& field:body->getProperties())if(!juce::StringArray{"op","sha256","bytes","offset","data"}.contains(field.name.toString())){rejected();return;}
    const auto op=packet["op"].toString();if(op!="ask" && op!="part" && op!="complete" || !validContentHash(packet["sha256"].toString()))return;
    if(op=="part" && (!packet["data"].isString() || packet["data"].toString().length()>int(chunkBytes*4/3+4)))return;
    std::lock_guard lock(mutex_);if(!paused_.contains(token) && work_.size()<128){work_.push_back({token,{},packet.clone()});wake_.notify_one();}
}
bool SharedAssets::recover(const Json& descriptor,const std::string& token,bool fetchMissing)
{
    try
    {
        const auto hash=digest(descriptor);const auto bytes=whole(descriptor["bytes"]);require(bytes && bytes<=maxAsset);
        std::lock_guard lock(mutex_);const auto key=token+":"+hash;
        if(verified_.contains(key))return true;
        if(!fetchMissing && missing_.contains(key) && !hashes_.contains(hash))return false;
        if(!paused_.contains(token) && work_.size()<128 && (!retryAfter_.contains(key) || juce::Time::getMillisecondCounterHiRes()>=retryAfter_.at(key)) && restoring_.insert(key).second)
        {auto packet=descriptor.clone();packet.getDynamicObject()->setProperty("op","restore");packet.getDynamicObject()->setProperty("fetchMissing",fetchMissing);requested_.insert(key);work_.push_back({token,{},std::move(packet)});wake_.notify_one();}
    }
    catch(...){std::lock_guard lock(mutex_);errors_[token]="assetUnavailable";}
    return false;
}
bool SharedAssets::missing(const Json& descriptor,const std::string& token) const
{try{const auto hash=digest(descriptor);std::lock_guard lock(mutex_);return missing_.contains(token+":"+hash);}catch(...){return false;}}
std::vector<SharedAssets::Packet> SharedAssets::drain()
{std::lock_guard lock(mutex_);std::vector<Packet> result;while(!output_.empty()){result.push_back(std::move(output_.front()));output_.pop_front();}return result;}
juce::String SharedAssets::error(const std::string& token) const
{std::lock_guard lock(mutex_);const auto at=errors_.find(token);if(at!=errors_.end())return at->second;const auto global=errors_.find({});return global==errors_.end()?juce::String{}:global->second;}
void SharedAssets::pause(const std::string& token,bool value)
{std::lock_guard lock(mutex_);if(value)paused_.insert(token);else paused_.erase(token);wake_.notify_one();}
void SharedAssets::update(const std::string& token,const std::string& hash,const std::string& name,const char* direction,const char* state,std::uint64_t done,std::uint64_t total)
{
    const auto now=juce::Time::getMillisecondCounterHiRes();std::lock_guard lock(mutex_);
    const auto key=token+":"+direction+":"+hash;
    if(!progress_.contains(key) && progress_.size()>=128)progress_.erase(std::min_element(progress_.begin(),progress_.end(),[](const auto& a,const auto& b){return a.second.updated<b.second.updated;}));
    auto& p=progress_[key];if(p.state==state && done!=total && now-p.updated<100)return;
    if(!p.started || done<p.done)p.started=now;
    p.token=token;p.hash=hash;if(!name.empty())p.name=juce::String(name).substring(0,128).toStdString();
    p.direction=direction;p.state=state;if(total || !p.total){p.done=done;p.total=total;}p.updated=now;
}
Json SharedAssets::progress() const
{
    auto rows=array();const auto now=juce::Time::getMillisecondCounterHiRes();std::lock_guard lock(mutex_);
    for(const auto& [key,p]:progress_)
    {
        if(p.state=="complete" && now-p.updated>3000)continue;
        rows.append(object({{"token",juce::String(p.token)},{"sha256",juce::String(p.hash)},{"name",juce::String(p.name.empty()?p.hash:p.name)},
            {"direction",juce::String(p.direction)},{"state",juce::String(paused_.contains(p.token)?"paused":p.state)},
            {"bytes",id(p.done)},{"total",id(p.total)},{"fraction",p.total?double(p.done)/p.total:0.},
            {"bytesPerSecond",now>p.started?p.done*1000./(now-p.started):0.}}));
    }
    return rows;
}
void SharedAssets::revoke()
{std::lock_guard lock(mutex_);allowed_.clear();work_.clear();output_.clear();preparing_.clear();requested_.clear();retryAfter_.clear();errors_.clear();paused_.clear();progress_.clear();restoring_.clear();verified_.clear();missing_.clear();revoke_=true;wake_.notify_one();}
void SharedAssets::revoke(const std::string& token)
{
    std::lock_guard lock(mutex_);allowed_.erase(token);errors_.erase(token);
    paused_.erase(token);std::erase_if(progress_,[&](const auto& p){return p.second.token==token;});
    std::erase_if(restoring_,[&](const auto& key){return key.starts_with(token+":");});std::erase_if(verified_,[&](const auto& key){return key.starts_with(token+":");});
    std::erase_if(missing_,[&](const auto& key){return key.starts_with(token+":");});
    std::erase_if(output_,[&](const auto& p){return p.token==token;});
    std::erase_if(work_,[&](const auto& w){if(w.token!=token)return false;preparing_.erase(w.path);return true;});
    std::erase_if(requested_,[&](const auto& key){return key.starts_with(token+":");});
    std::erase_if(retryAfter_,[&](const auto& entry){return entry.first.starts_with(token+":");});
    work_.push_front({token,{},object({{"op","_cancel"}})});wake_.notify_one();
}
void SharedAssets::emit(const std::string& token,Json body)
{std::lock_guard lock(mutex_);if(output_.size()<128)output_.push_back({token,std::move(body)});}
void SharedAssets::ask(Transfer& t)
{{std::lock_guard lock(mutex_);if(paused_.contains(t.token))return;}emit(t.token,object({{"op","ask"},{"sha256",juce::String(t.hash)},{"bytes",id(t.bytes)},{"offset",id(t.offset)}}));t.asked=juce::Time::getMillisecondCounterHiRes();}
void SharedAssets::prepareFile(const Work& work,std::stop_token stop)
{
    const auto label=utf8(std::filesystem::u8path(work.path).filename());update(work.token,work.path,label,"import","preparing",0,0);
    const auto source=std::filesystem::u8path(work.path);const auto hash=contentHash(source,maxAsset,stop).toStdString();const auto bytes=std::filesystem::file_size(source);require(bytes>0);
    update(work.token,work.path,label,"import","verifying",0,bytes);
    if(work.packet.isObject())require(digest(work.packet)==hash && whole(work.packet["bytes"])==bytes);
    Json descriptor;const auto destination=root_/hash;
    bool known{};{std::lock_guard lock(mutex_);const auto at=hashes_.find(hash);known=at!=hashes_.end();if(known){descriptor=at->second.descriptor;require(whole(descriptor["bytes"])==bytes);}}
    if(!known)
    {
        require(cacheBytes_<=maxCache-bytes && reserved_<=maxCache-cacheBytes_-bytes);
        const auto part=root_/(juce::Uuid().toString().toStdString()+".part");
        try
        {
            std::filesystem::copy_file(source,part,std::filesystem::copy_options::none);require(std::filesystem::file_size(part)==bytes && contentHash(part,maxAsset,stop).toStdString()==hash);
            descriptor=mediaDescriptor(part,hash,bytes,stop);
            std::filesystem::create_hard_link(part,destination);std::filesystem::remove(part);cacheBytes_+=bytes;
        }
        catch(...){std::error_code ignored;std::filesystem::remove(part,ignored);throw;}
    }
    {std::lock_guard lock(mutex_);Ready ready{descriptor,utf8(destination),true};hashes_[hash]=ready;paths_[ready.path]=ready;paths_[work.path]=ready;allowed_[work.token].insert(hash);preparing_.erase(work.path);errors_.erase(work.token);}
    update(work.token,work.path,label,"import","complete",bytes,bytes);
}
void SharedAssets::packet(const Work& work,std::stop_token stop)
{
    const auto& v=work.packet;const auto hash=digest(v);const auto bytes=whole(v["bytes"]);require(bytes && bytes<=maxAsset);const auto op=v["op"].toString();const auto key=work.token+":"+hash;
    if(op=="restore")
    {
        const auto path=root_/hash;update(work.token,hash,"Audio","check","verifying",0,bytes);
        std::error_code ec;
        if(std::filesystem::is_regular_file(std::filesystem::symlink_status(path,ec)) && !ec && std::filesystem::file_size(path)==bytes && contentHash(path,maxAsset,stop).toStdString()==hash)
        {
            const auto descriptor=mediaDescriptor(path,hash,bytes,stop);
            for(const auto* field:{"frames","rate","channels"})require(whole(descriptor[field])==whole(v[field]));
            {std::lock_guard lock(mutex_);Ready ready{descriptor,utf8(path)};hashes_[hash]=ready;paths_[ready.path]=ready;allowed_[work.token].insert(hash);verified_.insert(key);missing_.erase(key);errors_.erase(work.token);}
            update(work.token,hash,{},"check","complete",bytes,bytes);return;
        }
        // Restore only into the private hash cache. Never write a peer-supplied path.
        if(!bool(v["fetchMissing"]))
        {
            {std::lock_guard lock(mutex_);hashes_.erase(hash);std::erase_if(paths_,[&](const auto& p){return digest(p.second.descriptor)==hash;});missing_.insert(key);restoring_.erase(key);}
            update(work.token,hash,{},"check","missing",0,bytes);return;
        }
        if(std::filesystem::exists(std::filesystem::symlink_status(path,ec)) && !ec)
            std::filesystem::rename(path,root_/(juce::Uuid().toString().toStdString()+".invalid"));
        {std::lock_guard lock(mutex_);hashes_.erase(hash);std::erase_if(paths_,[&](const auto& p){return digest(p.second.descriptor)==hash;});}
        auto fetch=v.clone();fetch.getDynamicObject()->setProperty("op","fetch");packet({work.token,{},fetch},stop);return;
    }
    if(op=="complete")
    {
        {std::lock_guard lock(mutex_);require(allowed_.contains(work.token) && allowed_.at(work.token).contains(hash));}
        update(work.token,hash,{},"send","complete",bytes,bytes);return;
    }
    if(op=="fetch")
    {
        if(transfers_.contains(key))return;
        {std::lock_guard lock(mutex_);if(hashes_.contains(hash) && allowed_.contains(work.token) && allowed_.at(work.token).contains(hash))return;}
        require(transfers_.size()<64 && cacheBytes_<=maxCache-bytes && reserved_<=maxCache-cacheBytes_-bytes);
        Transfer t{work.token,hash,root_/(juce::Uuid().toString().toStdString()+".part"),bytes};reserved_+=bytes;auto at=transfers_.emplace(key,std::move(t)).first;update(work.token,hash,"Audio","receive","preparing",0,bytes);ask(at->second);return;
    }
    const auto offset=whole(v["offset"]);require(offset<bytes && offset%chunkBytes==0);
    if(op=="ask")
    {
        Ready ready;{std::lock_guard lock(mutex_);const auto at=hashes_.find(hash);require(at!=hashes_.end() && allowed_.contains(work.token) && allowed_.at(work.token).contains(hash));ready=at->second;}
        require(whole(ready.descriptor["bytes"])==bytes);std::ifstream file(std::filesystem::u8path(ready.path),std::ios::binary);file.seekg(std::streamoff(offset));std::array<char,chunkBytes> block{};const auto count=std::size_t(std::min<std::uint64_t>(chunkBytes,bytes-offset));file.read(block.data(),std::streamsize(count));require(std::size_t(file.gcount())==count);
        emit(work.token,object({{"op","part"},{"sha256",juce::String(hash)},{"bytes",id(bytes)},{"offset",id(offset)},{"data",juce::Base64::toBase64(block.data(),count)}}));
        update(work.token,hash,"Audio","send",offset+count==bytes?"verifying":"transferring",offset+count,bytes);return;
    }
    require(op=="part");const auto at=transfers_.find(key);if(at==transfers_.end())return;auto& t=at->second;require(t.bytes==bytes);
    if(offset!=t.offset){ask(t);return;}
    const auto data=v["data"];require(data.isString() && data.toString().length()<=int(chunkBytes*4/3+4));juce::MemoryOutputStream decoded;require(juce::Base64::convertFromBase64(decoded,data.toString()) && decoded.getDataSize()==std::min<std::uint64_t>(chunkBytes,bytes-offset));
    std::ofstream file(t.part,std::ios::binary|std::ios::app);file.write(static_cast<const char*>(decoded.getData()),std::streamsize(decoded.getDataSize()));file.close();require(bool(file));t.offset+=decoded.getDataSize();
    update(work.token,hash,{},"receive",t.offset==bytes?"verifying":"transferring",t.offset,bytes);
    if(t.offset<bytes){ask(t);return;}
    require(contentHash(t.part,maxAsset,stop).toStdString()==hash);const auto descriptor=mediaDescriptor(t.part,hash,bytes,stop);const auto destination=root_/hash;
    if(std::filesystem::exists(destination))require(contentHash(destination,maxAsset,stop).toStdString()==hash);
    else{std::filesystem::create_hard_link(t.part,destination);cacheBytes_+=bytes;}
    std::filesystem::remove(t.part);reserved_-=bytes;transfers_.erase(at);
    {std::lock_guard lock(mutex_);Ready ready{descriptor,utf8(destination)};hashes_[hash]=ready;paths_[ready.path]=ready;allowed_[work.token].insert(hash);errors_.erase(work.token);verified_.insert(key);missing_.erase(key);}
    update(work.token,hash,{},"receive","complete",bytes,bytes);
    emit(work.token,object({{"op","complete"},{"sha256",juce::String(hash)},{"bytes",id(bytes)}}));
}
void SharedAssets::run(std::stop_token stop)
{
    try
    {
        std::filesystem::create_directories(root_.parent_path());
        detail::secureDirectory(root_);
        for(const auto& entry:std::filesystem::directory_iterator(root_))
        {
            if(stop.stop_requested())return;const auto hash=entry.path().filename().string();
            if(!std::filesystem::is_regular_file(entry.symlink_status()))continue;const auto bytes=std::filesystem::file_size(entry.path());
            const auto available=maxCache-cacheBytes_;cacheBytes_+=std::min<std::uint64_t>(available,bytes);
            if(!validContentHash(hash) || !bytes || bytes>maxAsset)continue;
            if(contentHash(entry.path(),maxAsset,stop).toStdString()!=hash)continue;
            const auto descriptor=mediaDescriptor(entry.path(),hash,bytes,stop);
            std::lock_guard lock(mutex_);Ready ready{descriptor,utf8(entry.path())};hashes_[hash]=ready;paths_[ready.path]=ready;
        }
        while(!stop.stop_requested())
        {
            Work work;bool have{},reset{};
            {std::unique_lock lock(mutex_);wake_.wait_for(lock,std::chrono::milliseconds(25),[&]{return stop.stop_requested() || !work_.empty() || revoke_;});reset=revoke_;revoke_=false;if(!work_.empty()){work=std::move(work_.front());work_.pop_front();have=true;}}
            if(reset){for(const auto& [key,t]:transfers_){std::error_code ignored;std::filesystem::remove(t.part,ignored);}transfers_.clear();reserved_=0;}
            if(have)
            {
                try
                {
                    if(work.packet["op"].toString()=="_cancel")
                    {
                        for(auto it=transfers_.begin();it!=transfers_.end();)if(it->second.token==work.token){std::error_code ignored;std::filesystem::remove(it->second.part,ignored);reserved_-=it->second.bytes;it=transfers_.erase(it);}else ++it;
                        std::lock_guard lock(mutex_);allowed_.erase(work.token);
                    }
                    else if(!work.path.empty())prepareFile(work,stop);else packet(work,stop);
                }
                catch(...)
                {
                    // A failed final hash/decode must release its reservation and partial
                    // file. Otherwise offset==bytes is retried forever and cannot recover.
                    const auto key=work.token+":"+work.packet["sha256"].toString().toStdString();
                    if(const auto at=transfers_.find(key);at!=transfers_.end())
                    {std::error_code ignored;std::filesystem::remove(at->second.part,ignored);reserved_-=at->second.bytes;transfers_.erase(at);}
                    update(work.token,work.path.empty()?work.packet["sha256"].toString().toStdString():work.path,{},work.path.empty()?"receive":"import","error",0,0);
                    diagnostics::record("cluster_assets","TRANSFER_FAILED",{},"assetUnavailable");
                    std::lock_guard lock(mutex_);errors_[work.token]="assetUnavailable";
                    if(work.packet["op"].toString()=="restore" && !bool(work.packet["fetchMissing"]))missing_.insert(key);
                    if(validContentHash(work.packet["sha256"].toString()))
                    {requested_.erase(key);restoring_.erase(key);if(retryAfter_.size()>=128)retryAfter_.erase(retryAfter_.begin());retryAfter_[key]=juce::Time::getMillisecondCounterHiRes()+1000;}
                    if(!work.path.empty())preparing_.erase(work.path);
                }
            }
            const auto now=juce::Time::getMillisecondCounterHiRes();for(auto& [key,t]:transfers_)if(now-t.asked>1000)ask(t);
        }
    }
    catch(...){std::lock_guard lock(mutex_);errors_[{}]="assetUnavailable";}
    for(const auto& [key,t]:transfers_){std::error_code ignored;std::filesystem::remove(t.part,ignored);}
}
}

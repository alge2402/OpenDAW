#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/ExclusiveOutput.h>
#include <opendaw/engine/DjSession.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_core/juce_core.h>
#include <cmath>
#include <set>
#include <fstream>
#include <opendaw/model/FilePublication.h>
namespace opendaw::engine
{
namespace
{
juce::var obj(){return new juce::DynamicObject;}
void put(juce::var& v,const char* key,const juce::var& value){v.getDynamicObject()->setProperty(key,value);}
juce::String text(const std::string& value){return juce::String::fromUTF8(value.data(),int(value.size()));}
juce::String pathText(const std::filesystem::path& path){const auto value=path.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(value.data()),int(value.size()));}
bool finite(double x,double lo,double hi){return std::isfinite(x) && x>=lo && x<=hi;}
bool pathOk(const std::filesystem::path& path,bool empty=false){return (empty && path.empty()) || (!path.empty() && path.is_absolute() && path.u8string().size()<=4096 && path.native().find(std::filesystem::path::value_type{})==path.native().npos);}
bool stringOk(const std::string& value,std::size_t size){return value.size()<=size && value.find('\0')==std::string::npos && juce::CharPointer_UTF8::isValidString(value.data(),int(value.size()));}
void require(bool test){if(!test)throw std::runtime_error("dj_session_invalid");}
void keys(const juce::var& v,std::initializer_list<const char*> expected)
{require(v.getDynamicObject()!=nullptr);std::set<juce::String> names;for(auto* name:expected)names.insert(name);require(v.getDynamicObject()->getProperties().size()==int(names.size()));for(const auto& p:v.getDynamicObject()->getProperties())require(names.contains(p.name.toString()));}
double num(const juce::var& v,const char* key){const auto value=v[key];require(value.isDouble() || value.isInt() || value.isInt64());const double x=double(value);require(std::isfinite(x));return x;}
int integer(const juce::var& v,const char* key,int lo,int hi){const auto x=num(v,key);require(x>=lo && x<=hi && x==std::floor(x));return int(x);}
bool flag(const juce::var& v,const char* key){require(v[key].isBool());return bool(v[key]);}
std::string str(const juce::var& v,const char* key,std::size_t max=4096){require(v[key].isString());const auto value=v[key].toString().toStdString();require(stringOk(value,max));return value;}
std::filesystem::path path(const juce::var& v,const char* key){const auto value=str(v,key);return std::filesystem::u8path(value);}
const juce::Array<juce::var>& array(const juce::var& v,const char* key,int min,int max){const auto* a=v[key].getArray();require(a && a->size()>=min && a->size()<=max);return *a;}
void structure(const std::string& bytes)
{
    struct Level{char kind;std::set<juce::String> keys;unsigned commas{};};std::vector<Level> levels;bool quoted=false,escape=false;std::size_t first=0;
    for(std::size_t n=0;n<bytes.size();++n)
    {
        const auto c=bytes[n];if(quoted)
        {
            if(escape)escape=false;else if(c=='\\')escape=true;else if(c=='"')
            {
                quoted=false;auto next=n+1;while(next<bytes.size() && (bytes[next]==' ' || bytes[next]=='\t' || bytes[next]=='\r' || bytes[next]=='\n'))++next;
                if(next<bytes.size() && bytes[next]==':'){require(!levels.empty() && levels.back().kind=='{' && n-first<=512 && levels.back().keys.size()<32);const auto key=juce::JSON::fromString(text(bytes.substr(first,n-first+1)));require(key.isString() && levels.back().keys.insert(key.toString()).second);}
            }
        }
        else if(c=='"'){quoted=true;first=n;}
        else if(c=='{' || c=='['){require(levels.size()<16);levels.push_back({c,{}});}
        else if(c==',' && !levels.empty() && levels.back().kind=='[')require(++levels.back().commas<64);
        else if(c=='}' || c==']'){require(!levels.empty() && levels.back().kind==(c=='}'?'{':'['));levels.pop_back();}
    }
    require(levels.empty() && !quoted);
}
juce::var effectJson(const DjEffectSlot& fx)
{
    auto v=obj();put(v,"id",juce::String(fx.id));put(v,"kind",int(fx.kind));put(v,"bypass",fx.bypassed);const auto& p=fx.plugin;const auto& d=p.description;
    auto descriptor=obj();put(descriptor,"key",text(d.key));put(descriptor,"name",text(d.name));put(descriptor,"vendor",text(d.vendor));put(descriptor,"path",text(d.path));put(descriptor,"category",text(d.category));put(descriptor,"uid",d.uid);put(descriptor,"inputs",d.inputs);put(descriptor,"outputs",d.outputs);put(v,"description",descriptor);
    put(v,"classId",text(p.classId));put(v,"inputs",p.inputs);put(v,"outputs",p.outputs);put(v,"enabled",p.enabled);
    put(v,"state",juce::Base64::toBase64(p.state.data(),p.state.size()));put(v,"crc",double(p.stateCrc));juce::Array<juce::var> parameters;
    for(const auto& parameter:p.parameters){auto x=obj();put(x,"id",text(parameter.id));put(x,"name",text(parameter.name));put(x,"value",parameter.value);parameters.add(x);}put(v,"parameters",parameters);return v;
}
DjEffectSlot effect(const juce::var& v,std::size_t& bytes)
{
    keys(v,{"id","kind","bypass","description","classId","inputs","outputs","enabled","state","crc","parameters"});DjEffectSlot fx;const auto id=str(v,"id",20);
    require(!id.empty() && id.find_first_not_of("0123456789")==std::string::npos);try{fx.id=std::stoull(id);}catch(...){require(false);}require(std::to_string(fx.id)==id);
    fx.kind=DjEffectKind(integer(v,"kind",0,3));fx.bypassed=flag(v,"bypass");auto& p=fx.plugin;p.id=fx.id;p.inputs=integer(v,"inputs",1,2);p.outputs=integer(v,"outputs",1,2);p.enabled=flag(v,"enabled");p.classId=str(v,"classId",128);
    const auto d=v["description"];keys(d,{"key","name","vendor","path","category","uid","inputs","outputs"});auto& desc=p.description;desc.key=str(d,"key");desc.name=str(d,"name");desc.vendor=str(d,"vendor");desc.path=str(d,"path");desc.category=str(d,"category");const auto uid=num(d,"uid");require(uid>=INT32_MIN && uid<=INT32_MAX && uid==std::floor(uid));desc.uid=std::int32_t(uid);desc.inputs=integer(d,"inputs",0,128);desc.outputs=integer(d,"outputs",0,128);
    const auto encoded=str(v,"state",((DjEffects::maxStateBytes+2)/3)*4);juce::MemoryOutputStream decoded;require(juce::Base64::convertFromBase64(decoded,text(encoded)));require(decoded.getDataSize()<=DjEffects::maxStateBytes && juce::Base64::toBase64(decoded.getData(),decoded.getDataSize())==text(encoded));
    p.state.assign(static_cast<const std::uint8_t*>(decoded.getData()),static_cast<const std::uint8_t*>(decoded.getData())+decoded.getDataSize());bytes+=p.state.size();require(bytes<=DjEffects::maxSessionStateBytes);const auto crc=num(v,"crc");require(crc>=0 && crc<=UINT32_MAX && crc==std::floor(crc));p.stateCrc=std::uint32_t(crc);
    for(const auto& x:array(v,"parameters",0,DjEffects::maxControls)){keys(x,{"id","name","value"});p.parameters.push_back({str(x,"id",128),str(x,"name",256),num(x,"value"),{}});}return fx;
}
juce::var collectionsJson(const DjCollections& c)
{
    auto v=obj();put(v,"activePlaylist",juce::String(c.activePlaylist));put(v,"queueCursor",int(c.queueCursor));
    const auto list=[](const std::vector<DjListEntry>& entries){juce::Array<juce::var> out;for(const auto& e:entries){auto x=obj();put(x,"id",juce::String(e.id));put(x,"path",pathText(e.path));put(x,"mixIn",e.mixIn);put(x,"mixOut",e.mixOut);out.add(x);}return out;};
    juce::Array<juce::var> playlists;for(const auto& p:c.playlists){auto x=obj();put(x,"id",juce::String(p.id));put(x,"name",text(p.name));put(x,"tracks",list(p.tracks));playlists.add(x);}put(v,"playlists",playlists);
    put(v,"preparation",list(c.preparation));put(v,"queue",list(c.queue));put(v,"history",list(c.history));const auto& a=c.automix;auto settings=obj();
    put(settings,"profile",int(a.profile));put(settings,"beats",int(a.beats));put(settings,"seconds",a.seconds);put(settings,"tempoLimit",a.tempoLimit);put(settings,"secondsMode",a.secondsMode);put(settings,"beatSync",a.beatSync);put(settings,"matchTempo",a.matchTempo);put(settings,"matchEnergy",a.matchEnergy);put(v,"automix",settings);return v;
}
DjCollections collectionsFromJson(const juce::var& v)
{
    keys(v,{"activePlaylist","queueCursor","playlists","preparation","queue","history","automix"});DjCollections c;
    const auto id=[](const juce::var& x,const char* key){const auto t=str(x,key,20);require(!t.empty() && t.find_first_not_of("0123456789")==std::string::npos);std::uint64_t value=std::stoull(t);require(std::to_string(value)==t);return value;};
    const auto list=[&](const juce::var& x,const char* key){std::vector<DjListEntry> entries;for(const auto& e:array(x,key,0,DjCollections::maxEntries)){keys(e,{"id","path","mixIn","mixOut"});entries.push_back({id(e,"id"),path(e,"path"),num(e,"mixIn"),num(e,"mixOut")});}return entries;};
    c.activePlaylist=id(v,"activePlaylist");c.queueCursor=unsigned(integer(v,"queueCursor",0,DjCollections::maxEntries));for(const auto& p:array(v,"playlists",0,DjCollections::maxPlaylists)){keys(p,{"id","name","tracks"});c.playlists.push_back({id(p,"id"),str(p,"name",256),list(p,"tracks")});}
    c.preparation=list(v,"preparation");c.queue=list(v,"queue");c.history=list(v,"history");const auto a=v["automix"];keys(a,{"profile","beats","seconds","tempoLimit","secondsMode","beatSync","matchTempo","matchEnergy"});c.automix={DjTransitionProfile(integer(a,"profile",0,4)),unsigned(integer(a,"beats",4,32)),num(a,"seconds"),num(a,"tempoLimit"),flag(a,"secondsMode"),flag(a,"beatSync"),flag(a,"matchTempo"),flag(a,"matchEnergy")};return c;
}

}
bool validateDjSession(const DjSessionData& s,std::string& error)
{
    bool ok=finite(s.crossfader,0,1) && finite(s.masterVolume,0,1.5) && finite(s.headphoneVolume,0,1.5) && s.tempoMaster<2 && s.masterPair<16 && s.cuePair<16 && s.masterPair!=s.cuePair && (s.curve==DjCurve::linear || s.curve==DjCurve::equalPower) && s.libraryRoots.size()<=64 && s.midiChannel<=16 && s.midiController>=-1 && s.midiController<=127;
    std::size_t bytes=0;for(unsigned n=0;n<2;++n)
    {
        const auto& d=s.decks[n];ok &= pathOk(d.path,true) && finite(d.position,0,86400) && finite(d.bpm,0,400) && (d.bpm==0 || d.bpm>=20) && (!d.manualBpm || d.bpm>0) && finite(d.firstBeat,-60,86400) && finite(d.gain,0,4) && finite(d.volume,0,1) && d.syncMaster>=-1 && d.syncMaster<2 && d.syncMaster!=int(n);
        ok &= (d.tempoMode==DjTempoMode::varispeed && finite(d.speed,.5,2)) || (d.tempoMode==DjTempoMode::preservePitch && finite(d.speed,.75,1.5));for(auto eq:d.eq)ok &= finite(eq,0,4);
        for(const auto& cue:d.cues)ok &= finite(cue.seconds,0,86400) && stringOk(cue.name,256);
        ok &= finite(d.loop.inSeconds,0,86400) && finite(d.loop.outSeconds,0,86400) && (!d.loop.enabled || d.loop.outSeconds>d.loop.inSeconds);
        ok &= s.effects[n].size()<=DjEffects::maxSlots;std::set<std::uint64_t> ids;
        for(const auto& fx:s.effects[n])
        {
            const auto& p=fx.plugin;bytes+=p.state.size();ok &= fx.id>0 && ids.insert(fx.id).second && fx.kind>=DjEffectKind::filter && fx.kind<=DjEffectKind::vst3 && p.state.size()<=DjEffects::maxStateBytes && p.stateCrc==model::pluginStateCrc(p.state) && p.parameters.size()<=DjEffects::maxControls;
            ok &= !p.instrument && !p.description.instrument && p.inputs>=1 && p.inputs<=2 && p.outputs>=1 && p.outputs<=2 && stringOk(p.classId,128) && p.description.inputs>=0 && p.description.inputs<=128 && p.description.outputs>=0 && p.description.outputs<=128;
            for(const auto* value:{&p.description.key,&p.description.name,&p.description.vendor,&p.description.path,&p.description.category})ok &= stringOk(*value,4096);
            if(fx.kind==DjEffectKind::vst3)ok &= !p.instrument && !p.description.instrument && model::validPluginDescription(p.description) && p.inputs>=1 && p.inputs<=2 && p.outputs>=1 && p.outputs<=2;
            std::set<std::string> names;for(const auto& p:p.parameters)ok &= !p.id.empty() && stringOk(p.id,128) && stringOk(p.name,256) && names.insert(p.id).second && finite(p.value,0,1) && p.automation.points.empty();
        }
    }
    ok &= bytes<=DjEffects::maxSessionStateBytes && !(s.decks[0].syncMaster==1 && s.decks[1].syncMaster==0);
    for(unsigned n=0;n<2;++n)if(s.decks[n].syncMaster>=0 && s.decks[n].syncMaster<2)
    {const auto& slave=s.decks[n];const auto master=unsigned(slave.syncMaster);const auto& source=s.decks[master];const auto ratio=source.bpm*source.speed/std::max(1.,slave.bpm);ok &= !slave.path.empty() && !source.path.empty() && slave.bpm>=20 && source.bpm>=20 && s.tempoMaster==master && finite(ratio,slave.tempoMode==DjTempoMode::preservePitch?.75:.5,slave.tempoMode==DjTempoMode::preservePitch?1.5:2);}
    for(const auto& root:s.libraryRoots)ok &= pathOk(root);
    std::string collectionError;ok &= validateDjCollections(s.collections,collectionError);
    if(!ok)error="dj_session_invalid";else error.clear();return ok;
}
bool writeDjSession(const std::filesystem::path& destination,const DjSessionData& s,bool overwrite,std::string& error,std::stop_token stop)
{
    if(stop.stop_requested()){error="dj_job_cancelled";return false;}
    if(diagnostics::isRealtimeThread() || !pathOk(destination) || destination.extension()!=L".odj" || !validateDjSession(s,error)){if(error.empty())error="dj_session_path";return false;}
    auto v=obj();put(v,"version",s.collections==DjCollections{} && !s.automixHeadroom?1:2);if(s.collections!=DjCollections{} || s.automixHeadroom){put(v,"collections",collectionsJson(s.collections));put(v,"automixHeadroom",s.automixHeadroom);}put(v,"midiChannel",int(s.midiChannel));put(v,"midiController",s.midiController);put(v,"midiReversed",s.midiReversed);put(v,"crossfader",s.crossfader);put(v,"master",s.masterVolume);put(v,"curve",int(s.curve));put(v,"tempoMaster",int(s.tempoMaster));put(v,"phones",s.headphoneVolume);put(v,"masterPair",int(s.masterPair));put(v,"cuePair",int(s.cuePair));juce::Array<juce::var> decks;
    for(unsigned n=0;n<2;++n)
    {
        const auto& d=s.decks[n];auto x=obj();put(x,"path",pathText(d.path));put(x,"position",d.position);put(x,"speed",d.speed);put(x,"bpm",d.bpm);put(x,"firstBeat",d.firstBeat);put(x,"manualBpm",d.manualBpm);put(x,"manualGrid",d.manualGrid);put(x,"quantize",d.quantize);put(x,"mode",int(d.tempoMode));put(x,"syncMaster",d.syncMaster);put(x,"gain",d.gain);put(x,"volume",d.volume);put(x,"headphoneCue",s.headphoneCue[n]);juce::Array<juce::var> eq;for(auto value:d.eq)eq.add(value);put(x,"eq",eq);
        juce::Array<juce::var> cues;for(const auto& cue:d.cues){auto c=obj();put(c,"set",cue.set);put(c,"seconds",cue.seconds);put(c,"name",text(cue.name));put(c,"colour",double(cue.colour));cues.add(c);}put(x,"cues",cues);auto loop=obj();put(loop,"enabled",d.loop.enabled);put(loop,"in",d.loop.inSeconds);put(loop,"out",d.loop.outSeconds);put(x,"loop",loop);
        juce::Array<juce::var> effects;for(const auto& fx:s.effects[n])effects.add(effectJson(fx));put(x,"effects",effects);decks.add(x);
    }
    put(v,"decks",decks);juce::Array<juce::var> roots;for(const auto& root:s.libraryRoots)roots.add(pathText(root));put(v,"libraryRoots",roots);
    const auto encoded=juce::JSON::toString(v,true);if(encoded.getNumBytesAsUTF8()>16*1024*1024){error="dj_session_limit";return false;}
    const juce::File file(pathText(destination));if(!overwrite && file.exists()){error="dj_session_exists";return false;}model::DirectoryAccess::require(destination);juce::TemporaryFile temporary(file);
    {model::ExclusiveOutput stream(std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()));stream.write(encoded.toRawUTF8(),encoded.getNumBytesAsUTF8());stream.close();if(!stream){error="dj_session_write";return false;}}
    if(stop.stop_requested()){error="dj_job_cancelled";return false;}
    // JUCE's replace operation is used only after an explicit overwrite choice.
    if(overwrite && file.existsAsFile()){const auto backup=file.getSiblingFile(file.getFileName()+".backup-"+juce::Uuid().toString());const auto pin=model::DirectoryAccess::pinRead(destination);if(!model::copyFileExclusive(destination,std::filesystem::u8path(backup.getFullPathName().toStdString()))){error="dj_session_backup";return false;}}
    auto publication=model::DirectoryAccess::publication(destination);
    const bool ok=model::publishStagedFile(std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()),destination,overwrite);
    if(!ok){error="dj_session_publish";return false;}error.clear();return true;
}
std::optional<DjSessionData> readDjSession(const std::filesystem::path& source,std::string& error)
{
    try
    {
        require(!diagnostics::isRealtimeThread() && pathOk(source) && source.extension()==L".odj");std::ifstream file(source,std::ios::binary|std::ios::ate);require(bool(file));const auto size=file.tellg();require(size>0 && size<=16*1024*1024);std::string bytes(std::size_t(size),'\0');file.seekg(0);file.read(bytes.data(),size);require(bool(file) && stringOk(bytes,16*1024*1024));
        structure(bytes);
        const auto v=juce::JSON::parse(text(bytes));const auto version=integer(v,"version",1,2);if(version==1)keys(v,{"midiChannel","midiController","midiReversed","version","crossfader","master","curve","tempoMaster","phones","masterPair","cuePair","decks","libraryRoots"});else if(v.hasProperty("automixHeadroom"))keys(v,{"midiChannel","midiController","midiReversed","version","crossfader","master","curve","tempoMaster","phones","masterPair","cuePair","decks","libraryRoots","collections","automixHeadroom"});else keys(v,{"midiChannel","midiController","midiReversed","version","crossfader","master","curve","tempoMaster","phones","masterPair","cuePair","decks","libraryRoots","collections"});DjSessionData s;if(version==2){s.collections=collectionsFromJson(v["collections"]);if(v.hasProperty("automixHeadroom"))s.automixHeadroom=flag(v,"automixHeadroom");}s.midiChannel=integer(v,"midiChannel",0,16);s.midiController=integer(v,"midiController",-1,127);s.midiReversed=flag(v,"midiReversed");s.crossfader=num(v,"crossfader");s.masterVolume=num(v,"master");s.curve=DjCurve(integer(v,"curve",0,1));s.tempoMaster=integer(v,"tempoMaster",0,1);s.headphoneVolume=num(v,"phones");s.masterPair=integer(v,"masterPair",0,15);s.cuePair=integer(v,"cuePair",0,15);std::size_t stateBytes=0;
        const auto& decks=array(v,"decks",2,2);for(unsigned n=0;n<2;++n)
        {
            const auto& x=decks[int(n)];keys(x,{"path","position","speed","bpm","firstBeat","manualBpm","manualGrid","quantize","mode","syncMaster","gain","volume","headphoneCue","eq","cues","loop","effects"});auto& d=s.decks[n];d.path=path(x,"path");d.position=num(x,"position");d.speed=num(x,"speed");d.bpm=num(x,"bpm");d.firstBeat=num(x,"firstBeat");d.manualBpm=flag(x,"manualBpm");d.manualGrid=flag(x,"manualGrid");d.quantize=flag(x,"quantize");d.tempoMode=DjTempoMode(integer(x,"mode",0,1));d.syncMaster=integer(x,"syncMaster",-1,1);d.gain=num(x,"gain");d.volume=num(x,"volume");s.headphoneCue[n]=flag(x,"headphoneCue");const auto& eq=array(x,"eq",3,3);for(int b=0;b<3;++b){require(eq[b].isDouble() || eq[b].isInt());d.eq[b]=double(eq[b]);}
            const auto& cues=array(x,"cues",8,8);for(int c=0;c<8;++c){const auto& y=cues[c];keys(y,{"set","seconds","name","colour"});const auto colour=num(y,"colour");require(colour>=0 && colour<=UINT32_MAX && colour==std::floor(colour));d.cues[c]={flag(y,"set"),num(y,"seconds"),str(y,"name",256),std::uint32_t(colour)};}
            const auto loop=x["loop"];keys(loop,{"enabled","in","out"});d.loop={flag(loop,"enabled"),num(loop,"in"),num(loop,"out")};for(const auto& fx:array(x,"effects",0,DjEffects::maxSlots))s.effects[n].push_back(effect(fx,stateBytes));
        }
        for(const auto& root:array(v,"libraryRoots",0,64)){require(root.isString());s.libraryRoots.push_back(std::filesystem::u8path(root.toString().toStdString()));}require(validateDjSession(s,error));error.clear();return s;
    }catch(...){if(error.empty())error="dj_session_invalid";return {};}
}
}

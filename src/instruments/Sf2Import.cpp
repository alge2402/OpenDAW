#include <opendaw/instruments/Sf2Import.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#define STB_VORBIS_HEADER_ONLY
#include <stb/stb_vorbis.c>
namespace opendaw::instruments
{
namespace
{
using Bytes=std::vector<std::uint8_t>;
void need(bool value,const char* message){if(!value)throw std::runtime_error(message);}
unsigned u16(const Bytes& b,std::size_t at){need(at+2<=b.size(),"Truncated SoundFont word");return b[at]|(unsigned(b[at+1])<<8);}
std::uint32_t u32(const Bytes& b,std::size_t at){return u16(b,at)|(std::uint32_t(u16(b,at+2))<<16);}
void put(Bytes& b,std::size_t at,std::uint64_t v,unsigned n){need(at+n<=b.size(),"Invalid patch boundary");for(unsigned i=0;i<n;++i)b[at+i]=std::uint8_t(v>>(8*i));}
void number(Bytes& b,std::uint64_t v,unsigned n){const auto at=b.size();b.resize(at+n);put(b,at,v,n);}
std::string label(const Bytes& b,std::size_t at,std::size_t n){need(at+n<=b.size(),"Truncated SoundFont label");return {b.begin()+at,std::find(b.begin()+at,b.begin()+at+n,0)};}
void text(Bytes& b,std::size_t at,const std::string& s,std::size_t n){need(!s.empty() && s.size()<=n,"Imported SF2 name exceeds original field capacity");for(std::size_t i=0;i<n;++i)b[at+i]=i<s.size()?std::uint8_t(s[i]):0;}
struct Chunk{std::string tag,type;Bytes data;std::vector<Chunk> children;};
std::vector<Chunk> chunks(const Bytes& b,std::size_t first,std::size_t last,unsigned depth=0,std::size_t* budget=nullptr)
{
    std::size_t localBudget{};if(!budget)budget=&localBudget;
    need(depth<=2 && last<=b.size(),"Invalid RIFF hierarchy");std::vector<Chunk> out;
    while(first<last){need(last-first>=8 && ++*budget<=4096,"Invalid RIFF chunk count/boundary");Chunk c;c.tag=label(b,first,4);const auto size=std::size_t(u32(b,first+4)),start=first+8;need(size<=last-start && start+size+(size&1)<=last,"Truncated/aligned RIFF chunk");if(c.tag=="LIST"){need(size>=4,"Invalid LIST");c.type=label(b,start,4);c.children=chunks(b,start+4,start+size,depth+1,budget);}else c.data.assign(b.begin()+start,b.begin()+start+size);out.push_back(std::move(c));first=start+size+(size&1);}
    return out;
}
std::vector<Chunk> parse(const Bytes& b){need(b.size()>=12 && b.size()<=maxSf2OutputBytes && label(b,0,4)=="RIFF" && label(b,8,4)=="sfbk" && std::uint64_t(u32(b,4))+8==b.size(),"Invalid or oversized SF2/SF3 RIFF");return chunks(b,12,b.size());}
Chunk& list(std::vector<Chunk>& cs,const char* type){Chunk* out=nullptr;for(auto& c:cs)if(c.tag=="LIST" && c.type==type){need(!out,"Duplicate SoundFont LIST");out=&c;}need(out,"Missing SoundFont LIST");return *out;}
Bytes& data(std::vector<Chunk>& cs,const char* type,const char* tag){Bytes* out=nullptr;for(auto& c:list(cs,type).children)if(c.tag==tag){need(!out,"Duplicate SoundFont table");out=&c.data;}need(out,"Missing SoundFont table");return *out;}
void serialize(Bytes& b,const Chunk& c){Bytes payload=c.data;if(c.tag=="LIST"){payload.assign(c.type.begin(),c.type.end());for(const auto& child:c.children)serialize(payload,child);}b.insert(b.end(),c.tag.begin(),c.tag.end());number(b,payload.size(),4);b.insert(b.end(),payload.begin(),payload.end());if(payload.size()&1)b.push_back(0);}
Bytes encode(const std::vector<Chunk>& cs){Bytes b{'R','I','F','F',0,0,0,0,'s','f','b','k'};for(const auto& c:cs)serialize(b,c);need(b.size()<=maxSf2OutputBytes,"Preserved SF2 output exceeds 256 MiB");put(b,4,b.size()-8,4);return b;}
void info(std::vector<Chunk>& cs,const char* tag,const std::string& value){auto& children=list(cs,"INFO").children;for(auto& c:children)if(c.tag==tag){if(label(c.data,0,c.data.size())==value)return;c.data.assign(value.begin(),value.end());c.data.push_back(0);return;}Chunk c;c.tag=tag;c.data.assign(value.begin(),value.end());c.data.push_back(0);children.push_back(std::move(c));}
std::string info(std::vector<Chunk>& cs,const char* tag){for(auto& c:list(cs,"INFO").children)if(c.tag==tag)return label(c.data,0,c.data.size());return {};}
void table(const Bytes& b,std::size_t stride,std::size_t minimum){need(b.size()%stride==0 && b.size()/stride>=minimum && b.size()/stride<=65536,"Invalid HYDRA table dimensions");}
using Gens=std::map<int,int>;
Gens generators(const Bytes& bags,const Bytes& mods,const Bytes& gens,std::size_t bag)
{
    need((bag+1)*4<bags.size(),"Invalid bag index");const auto begin=u16(bags,bag*4),end=u16(bags,(bag+1)*4);need(begin<=end && end<gens.size()/4,"Invalid generator interval");const auto mb=u16(bags,bag*4+2),me=u16(bags,(bag+1)*4+2);need(mb<=me && me<mods.size()/10,"Invalid modulator interval");Gens out;
    for(auto n=begin;n<end;++n){const int kind=int(u16(gens,n*4)),raw=int(u16(gens,n*4+2));need(!out.contains(kind),"Duplicate generator in one zone");out[kind]=(kind==41 || kind==43 || kind==44 || kind==53)?raw:int(std::int16_t(raw));}return out;
}
int get(const Gens& g,int kind,int fallback){const auto i=g.find(kind);return i==g.end()?fallback:i->second;}
bool advanced(int n){switch(n){case 5:case 6:case 7:case 8:case 9:case 10:case 11:case 13:case 15:case 16:case 21:case 22:case 23:case 24:case 25:case 26:case 27:case 28:case 29:case 30:case 31:case 32:case 39:case 40:case 46:case 47:case 56:case 57:return true;default:return false;}}
Sf2Project project(std::vector<Chunk>& cs,const std::string& source,std::shared_ptr<Sf2Archive> archive,bool decode,std::stop_token stop,Sf2ImportProgress progress={})
{
    auto& ph=data(cs,"pdta","phdr");auto& pb=data(cs,"pdta","pbag");auto& pm=data(cs,"pdta","pmod");auto& pg=data(cs,"pdta","pgen");auto& inst=data(cs,"pdta","inst");auto& ib=data(cs,"pdta","ibag");auto& im=data(cs,"pdta","imod");auto& ig=data(cs,"pdta","igen");auto& sh=data(cs,"pdta","shdr");auto& smpl=data(cs,"sdta","smpl");auto& version=data(cs,"INFO","ifil");
    need(version.size()==4 && (u16(version,0)==2 || u16(version,0)==3),"Unsupported SoundFont version");
    table(ph,38,2);table(pb,4,1);table(pm,10,1);table(pg,4,1);table(inst,22,2);table(ib,4,1);table(im,10,1);table(ig,4,1);table(sh,46,2);
    need(label(ph,ph.size()-38,20)=="EOP" && label(inst,inst.size()-22,20)=="EOI" && label(sh,sh.size()-46,20)=="EOS","Missing HYDRA terminal records");
    need(u16(ph,ph.size()-14)==pb.size()/4-1 && u16(inst,inst.size()-2)==ib.size()/4-1 && u16(pb,pb.size()-4)==pg.size()/4-1 && u16(pb,pb.size()-2)==pm.size()/10-1 && u16(ib,ib.size()-4)==ig.size()/4-1 && u16(ib,ib.size()-2)==im.size()/10-1,"Invalid terminal HYDRA references");
    need(sh.size()/46-1<=maxSf2EditorSamples && inst.size()/22-1<=maxSf2EditorInstruments && ph.size()/38-1<=maxSf2EditorPresets,"SoundFont exceeds editable object limits; inspection remains available");
    bool anyCompressed=false,anyRaw=false;for(std::size_t at=0;at+46<sh.size();at+=46){if(u16(sh,at+44)&0x10)anyCompressed=true;else anyRaw=true;}need(!(anyCompressed && anyRaw),"Mixed compressed and uncompressed sample pools are not supported for editable import");need(u16(version,0)!=3 || anyCompressed,"SF3 version requires compressed sample headers");
    Sf2Project p;p.name=info(cs,"INAM");if(p.name.empty())p.name="Imported SoundFont";p.author=info(cs,"IENG");p.description=info(cs,"ICMT");std::uint64_t pcmBytes=0;bool compressed=false;Bytes decodedPool;
    if(pm.size()>10 || im.size()>10)archive->warnings.push_back("Modulators are preserved verbatim; modulator editing is unavailable.");
    archive->warnings.push_back("Foreign preset/global generators, stereo links and unknown chunks are preserved. Structural edits are limited to prevent data loss.");
    for(std::size_t n=0;n+46<sh.size();n+=46)
    {
        if(stop.stop_requested())throw std::runtime_error("SoundFont import cancelled");const auto start=u32(sh,n+20),end=u32(sh,n+24),rate=u32(sh,n+36),type=u16(sh,n+44);need(!(type&0x8000),"ROM sample cannot be made into an editable PCM copy");need(start<end && rate>=400 && rate<=384000,"Invalid sample extent or rate");
        if(type&6){const auto link=u16(sh,n+42);need(link<sh.size()/46-1 && link!=n/46 && u16(sh,link*46+42)==n/46,"Invalid reciprocal stereo link");}
        auto pcm=std::make_shared<Sf2Pcm>();pcm->sampleRate=rate;pcm->channels=1;
        if(type&0x10)
        {
            need(decode && end<=smpl.size() && end-start<=2147483647,"Invalid compressed sample extent");compressed=true;int error{};auto* decoder=stb_vorbis_open_memory(smpl.data()+start,int(end-start),&error,nullptr);need(decoder,"Invalid SF3 Vorbis stream");
            struct Close{stb_vorbis* p;~Close(){stb_vorbis_close(p);}} close{decoder};const auto details=stb_vorbis_get_info(decoder);pcm->frames=stb_vorbis_stream_length_in_samples(decoder);need(details.channels==1 && details.sample_rate==rate && pcm->frames>=1 && pcm->frames<=(maxSf2EditorPcmBytes-pcmBytes)/2,"SF3 decoded PCM exceeds 128 MiB or has incompatible channel layout");pcm->interleaved.resize(std::size_t(pcm->frames));std::size_t at=0;
            while(at<pcm->frames){if(stop.stop_requested())throw std::runtime_error("SF3 decode cancelled");const int count=stb_vorbis_get_samples_short_interleaved(decoder,1,pcm->interleaved.data()+at,int(std::min<std::uint64_t>(4096,pcm->frames-at)));need(count>0,"Truncated SF3 PCM stream");at+=std::size_t(count);}
            const auto offset=decodedPool.size()/2;for(auto v:pcm->interleaved)number(decodedPool,std::uint16_t(v),2);decodedPool.resize(decodedPool.size()+92);const auto ls=u32(sh,n+28),le=u32(sh,n+32);need(ls<=le && le<=pcm->frames,"Invalid SF3 loop bounds");put(sh,n+20,offset,4);put(sh,n+24,offset+pcm->frames,4);put(sh,n+28,offset+ls,4);put(sh,n+32,offset+le,4);put(sh,n+44,type&~0x10u,2);
        }
        else
        {
            need(!compressed && smpl.size()%2==0 && end<=smpl.size()/2,"Mixed SF2/SF3 pools or invalid PCM bounds");pcm->frames=end-start;need(pcm->frames>=1 && pcm->frames<=(maxSf2EditorPcmBytes-pcmBytes)/2,"Decoded PCM exceeds 128 MiB editing budget");
            if(decode){pcm->interleaved.resize(std::size_t(pcm->frames));for(std::size_t frame=0;frame<pcm->frames;++frame){if((frame&4095)==0 && stop.stop_requested())throw std::runtime_error("SoundFont import cancelled");pcm->interleaved[frame]=std::int16_t(u16(smpl,(start+frame)*2));}}
        }
        pcmBytes+=pcm->frames*2;Sf2Sample sample;sample.id=p.nextId++;sample.name=label(sh,n,20);if(sample.name.empty())sample.name="Sample "+std::to_string(n/46);sample.sourcePath=source;
        if(decode){for(std::size_t frame=0;frame<pcm->frames;++frame){const auto v=pcm->interleaved[frame]/32768.f;auto& peak=sample.peaks[std::min<std::size_t>(511,frame*512/pcm->frames)];peak[0]=std::min(peak[0],v);peak[1]=std::max(peak[1],v);}sample.pcm=pcm;}
        archive->sampleIds.push_back(sample.id);p.samples.push_back(std::move(sample));if(progress)progress(10+unsigned((n/46+1)*65/(sh.size()/46-1)));
    }
    if(compressed){smpl=std::move(decodedPool);put(version,0,2,2);put(version,2,1,2);archive->warnings.push_back("SF3 decoded once into a separate 16-bit SF2 PCM copy; original compressed bytes remain untouched.");}
    for(std::size_t n=0;n+22<inst.size();n+=22)
    {
        Sf2Instrument i;i.id=p.nextId++;i.name=label(inst,n,20);need(!i.name.empty(),"Empty instrument name");const auto begin=u16(inst,n+20),end=u16(inst,n+42);need(begin<=end && end<ib.size()/4,"Invalid instrument interval");Gens global;
        for(auto bag=begin;bag<end;++bag)
        {
            auto local=generators(ib,im,ig,bag);if(!local.contains(53)){need(bag==begin,"Only first instrument bag may be global");global=std::move(local);continue;}Gens g=global;for(const auto& [k,v]:local)g[k]=v;const int sid=get(g,53,-1);need(sid>=0 && std::size_t(sid)<p.samples.size(),"Invalid sample mapping");const auto at=std::size_t(sid)*46;const auto start=u32(sh,at+20),endSample=u32(sh,at+24);Sf2Zone z;z.id=p.nextId++;z.sampleId=p.samples[std::size_t(sid)].id;z.name=p.samples[std::size_t(sid)].name;
            const auto keys=get(g,43,0x7f00),vel=get(g,44,0x7f00);z.keyLow=keys&255;z.keyHigh=(keys>>8)&255;z.velocityLow=vel&255;z.velocityHigh=(vel>>8)&255;z.rootKey=get(g,58,sh[at+40]<128?sh[at+40]:60);const auto fine=get(g,52,0)+int(std::int8_t(sh[at+41]));z.coarseTune=get(g,51,0)+fine/100;z.fineTune=fine%100;z.attenuation=get(g,48,0);z.pan=get(g,17,0);z.loopMode=get(g,54,0)&3;
            const auto signedOffset=[&](int fine,int coarse){return std::int64_t(get(g,fine,0))+std::int64_t(get(g,coarse,0))*32768;};
            const auto zs=signedOffset(0,4),ze=std::int64_t(endSample-start)+signedOffset(1,12),ls=std::int64_t(u32(sh,at+28))-start+signedOffset(2,45),le=std::int64_t(u32(sh,at+32))-start+signedOffset(3,50);
            need(zs>=0 && ze>zs && ze<=endSample-start,"Address-offset zone extends outside editable sample; inspect source instead");z.start=std::uint64_t(zs);z.end=std::uint64_t(ze);z.loopStart=std::uint64_t(std::max<std::int64_t>(0,ls));z.loopEnd=std::uint64_t(std::max<std::int64_t>(0,le));
            z.envelope={std::max(-12000,get(g,33,-12000)),std::max(-12000,get(g,34,-12000)),std::max(-12000,get(g,35,-12000)),std::max(-12000,get(g,36,-12000)),get(g,37,0),std::max(-12000,get(g,38,-12000))};
            for(const auto& [kind,value]:g)if(advanced(kind))z.generators.push_back({kind,value});else if(kind!=53 && kind!=43 && kind!=44 && kind!=58 && kind!=51 && kind!=52 && kind!=48 && kind!=17 && kind!=54 && (kind<33 || kind>38))archive->warnings.push_back("Generator "+std::to_string(kind)+" is preserved in the original table; no dedicated editor field.");
            archive->bags.emplace_back(z.id,bag);i.zones.push_back(std::move(z));need(archive->bags.size()<=maxSf2EditorZones,"Editable zone budget exceeded");
        }
        p.instruments.push_back(std::move(i));
    }
    for(std::size_t n=0;n+38<ph.size();n+=38)
    {
        Sf2Preset preset;preset.id=p.nextId++;preset.name=label(ph,n,20);preset.program=int(u16(ph,n+20));preset.bank=int(u16(ph,n+22));const auto begin=u16(ph,n+24),end=u16(ph,n+62);need(begin<=end && end<pb.size()/4,"Invalid preset interval");
        for(auto bag=begin;bag<end;++bag){const auto g=generators(pb,pm,pg,bag);if(!g.contains(41)){need(bag==begin,"Only first preset bag may be global");continue;}const auto index=get(g,41,-1);need(index>=0 && std::size_t(index)<p.instruments.size(),"Invalid preset instrument");const auto id=p.instruments[std::size_t(index)].id;if(std::find(preset.instruments.begin(),preset.instruments.end(),id)==preset.instruments.end())preset.instruments.push_back(id);}
        p.presets.push_back(std::move(preset));
    }
    archive->instruments=p.instruments;archive->presets=p.presets;std::sort(archive->warnings.begin(),archive->warnings.end());archive->warnings.erase(std::unique(archive->warnings.begin(),archive->warnings.end()),archive->warnings.end());if(progress)progress(90);return p;
}
Sf2Status failure(std::stop_token stop,const std::exception& e){return {stop.stop_requested()?Sf2Error::cancelled:Sf2Error::unsupported,e.what()};}
}
Sf2Status importSf2(const std::filesystem::path& file,Sf2Project& out,std::stop_token stop,Sf2ImportProgress progress)
{
    if(diagnostics::isRealtimeThread())return {Sf2Error::unsupported,"SoundFont import is forbidden in the audio callback"};
    try
    {
        std::error_code ec;const auto size=std::filesystem::file_size(file,ec);if(ec)return {Sf2Error::io,"Cannot open SoundFont"};if(size>maxSf2OutputBytes || size<12)return {Sf2Error::limit,"Editable source limit is 256 MiB; metadata inspection supports larger banks"};
        auto archive=std::make_shared<Sf2Archive>();archive->bytes.resize(std::size_t(size));std::ifstream in(file,std::ios::binary);for(std::size_t at=0;at<size;){if(stop.stop_requested())return {Sf2Error::cancelled,"SoundFont import cancelled"};const auto count=std::min<std::size_t>(1024*1024,std::size_t(size)-at);need(bool(in.read(reinterpret_cast<char*>(archive->bytes.data()+at),count)),"Cannot read complete SoundFont");at+=count;}if(progress)progress(5);
        auto cs=parse(archive->bytes);const auto utf8=file.u8string();auto p=project(cs,{utf8.begin(),utf8.end()},archive,true,stop,progress);archive->bytes=encode(cs);p.archive=std::move(archive);const auto valid=validateSf2Project(p);if(!valid.ok())return valid;if(stop.stop_requested())return {Sf2Error::cancelled,"SoundFont import cancelled"};out=std::move(p);if(progress)progress(100);return {};
    }
    catch(const std::bad_alloc&){return {Sf2Error::limit,"SoundFont import memory budget exhausted"};}catch(const std::exception& e){return failure(stop,e);}
}
Sf2Status restoreSf2Archive(Bytes bytes,Sf2Project& p,std::stop_token stop)
{
    try{auto archive=std::make_shared<Sf2Archive>();archive->bytes=std::move(bytes);auto cs=parse(archive->bytes);project(cs,{},archive,false,stop);p.archive=std::move(archive);return validateSf2ArchiveEdits(p);}catch(const std::exception& e){return failure(stop,e);}
}
Sf2Status validateSf2ArchiveEdits(const Sf2Project& p)
{
    if(!p.archive)return {};const auto& a=*p.archive;const auto fail=[]{return Sf2Status{Sf2Error::unsupported,"Imported SoundFont structural edits are unsupported. Original tables are preserved; edit existing zones, names and preset addresses, or create a new native project."};};
    if(p.samples.size()!=a.sampleIds.size() || p.instruments.size()!=a.instruments.size() || p.presets.size()!=a.presets.size())return fail();
    for(std::size_t n=0;n<p.samples.size();++n)if(p.samples[n].id!=a.sampleIds[n])return fail();
    for(std::size_t n=0;n<p.instruments.size();++n){const auto& i=p.instruments[n];const auto& old=a.instruments[n];if(i.id!=old.id || i.zones.size()!=old.zones.size())return fail();for(std::size_t z=0;z<i.zones.size();++z){const auto& x=i.zones[z];const auto& y=old.zones[z];if(x.id!=y.id || x.sampleId!=y.sampleId || !x.enabled || x.generators.size()!=y.generators.size())return fail();for(std::size_t g=0;g<x.generators.size();++g)if(x.generators[g].kind!=y.generators[g].kind)return fail();}}
    for(std::size_t n=0;n<p.presets.size();++n)if(p.presets[n].id!=a.presets[n].id || p.presets[n].instruments!=a.presets[n].instruments)return fail();return {};
}
Sf2Encoded encodeImportedSf2(const Sf2Project& p,std::stop_token stop)
{
    if(const auto valid=validateSf2ArchiveEdits(p);!valid.ok())return {valid,{}};
    try
    {
        auto cs=parse(p.archive->bytes);info(cs,"INAM",p.name);info(cs,"IENG",p.author);info(cs,"ICMT",p.description);auto& ph=data(cs,"pdta","phdr");auto& inst=data(cs,"pdta","inst");auto& sh=data(cs,"pdta","shdr");auto& ib=data(cs,"pdta","ibag");auto& ig=data(cs,"pdta","igen");auto& smpl=data(cs,"sdta","smpl");
        for(std::size_t n=0;n<p.samples.size();++n){const auto& sample=p.samples[n];const auto start=u32(sh,n*46+20),end=u32(sh,n*46+24);need(sample.pcm && sample.pcm->channels==1 && sample.pcm->sampleRate==u32(sh,n*46+36) && sample.pcm->frames==end-start && sample.pcm->interleaved.size()==end-start,"Imported sample replacement is unsupported");for(std::size_t f=0;f<end-start;++f){if((f&4095)==0 && stop.stop_requested())return {{Sf2Error::cancelled,"SF2 export cancelled"},{}};need(std::uint16_t(sample.pcm->interleaved[f])==u16(smpl,(start+f)*2),"Imported sample PCM was changed; preserved export rejected");}text(sh,n*46,sample.name,20);}
        std::map<std::size_t,Gens> updates;
        for(std::size_t n=0;n<p.instruments.size();++n)
        {
            const auto& i=p.instruments[n];text(inst,n*22,i.name,20);
            for(std::size_t z=0;z<i.zones.size();++z)
            {
                const auto& x=i.zones[z];const auto& old=p.archive->instruments[n].zones[z];const auto at=std::find_if(p.archive->bags.begin(),p.archive->bags.end(),[&](const auto& b){return b.first==x.id;});need(at!=p.archive->bags.end(),"Imported zone bag missing");auto& patch=updates[at->second];const auto changed=[&](int kind,int value,int before){if(value!=before)patch[kind]=value;};
                changed(43,x.keyLow|(x.keyHigh<<8),old.keyLow|(old.keyHigh<<8));changed(44,x.velocityLow|(x.velocityHigh<<8),old.velocityLow|(old.velocityHigh<<8));changed(58,x.rootKey,old.rootKey);if(x.coarseTune!=old.coarseTune || x.fineTune!=old.fineTune){const auto sid=std::find(p.archive->sampleIds.begin(),p.archive->sampleIds.end(),x.sampleId)-p.archive->sampleIds.begin();patch[51]=x.coarseTune;patch[52]=x.fineTune-int(std::int8_t(sh[std::size_t(sid)*46+41]));}changed(48,x.attenuation,old.attenuation);changed(17,x.pan,old.pan);changed(54,x.loopMode,old.loopMode);
                const auto& e=x.envelope;const auto& o=old.envelope;changed(33,e.delay,o.delay);changed(34,e.attack,o.attack);changed(35,e.hold,o.hold);changed(36,e.decay,o.decay);changed(37,e.sustain,o.sustain);changed(38,e.release,o.release);for(std::size_t g=0;g<x.generators.size();++g)changed(x.generators[g].kind,x.generators[g].amount,old.generators[g].amount);
                const auto sampleIndex=std::find(p.archive->sampleIds.begin(),p.archive->sampleIds.end(),x.sampleId)-p.archive->sampleIds.begin();const auto sampleAt=std::size_t(sampleIndex)*46;const auto sampleStart=u32(sh,sampleAt+20);const auto adjust=[&](int fine,int coarse,std::uint64_t now,std::uint64_t before,std::int64_t origin){if(now==before)return;const auto delta=std::int64_t(now)-origin;need(delta>=-1073741824 && delta<=1073741823,"Sample offset exceeds SF2 generator range");patch[fine]=int(delta%32768);patch[coarse]=int(delta/32768);};adjust(0,4,x.start,old.start,0);adjust(1,12,x.end,old.end,std::int64_t(u32(sh,sampleAt+24))-sampleStart);adjust(2,45,x.loopStart,old.loopStart,std::int64_t(u32(sh,sampleAt+28))-sampleStart);adjust(3,50,x.loopEnd,old.loopEnd,std::int64_t(u32(sh,sampleAt+32))-sampleStart);
            }
        }
        Bytes rewritten;
        for(std::size_t bag=0;bag+1<ib.size()/4;++bag)
        {
            auto g=generators(ib,data(cs,"pdta","imod"),ig,bag);for(const auto& [k,v]:updates[bag])g[k]=v;need(rewritten.size()/4<65535,"SF2 generator table overflow");put(ib,bag*4,rewritten.size()/4,2);
            const auto emit=[&](int k,int v){number(rewritten,unsigned(k),2);number(rewritten,std::uint16_t(v),2);};for(const int k:{43,44})if(g.contains(k)){emit(k,g[k]);g.erase(k);}const auto sid=g.contains(53)?g[53]:-1;g.erase(53);for(const auto& [k,v]:g)emit(k,v);if(sid>=0)emit(53,sid);
        }
        need(rewritten.size()/4<65535,"SF2 generator table overflow");put(ib,ib.size()-4,rewritten.size()/4,2);number(rewritten,0,4);ig=std::move(rewritten);
        for(std::size_t n=0;n<p.presets.size();++n){text(ph,n*38,p.presets[n].name,20);put(ph,n*38+20,unsigned(p.presets[n].program),2);put(ph,n*38+22,unsigned(p.presets[n].bank),2);}
        return {{},encode(cs)};
    }
    catch(const std::bad_alloc&){return {{Sf2Error::limit,"Preserved export memory budget exhausted"},{}};}catch(const std::exception& e){return {failure(stop,e),{}};}
}
}

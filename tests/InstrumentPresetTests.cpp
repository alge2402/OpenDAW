#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>

namespace
{
using namespace opendaw;using namespace control;using namespace model;
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
const std::string classId="5653544F44514153696E650000000000";
PluginDescription description(){return {"vst3:1234:qa","QA instrument","OpenDAW QA","qa.vst3","Instrument",1234,true,0,2};}
InstrumentPreset preset(const std::string& name="Test piano",std::uint8_t level=64)
{InstrumentPreset p;p.name=name;p.library="QA library";p.plugin=description();p.identity={classId,"1.0"};p.state={level,0,255,42};return p;}
std::vector<std::uint8_t> bytes(const std::filesystem::path& path)
{std::ifstream in(path,std::ios::binary);return {(std::istreambuf_iterator<char>(in)),{}};}
void write(const std::filesystem::path& path,const std::vector<std::uint8_t>& b)
{std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(b.data()),b.size());}
struct Processor final:engine::PluginProcessor
{
    explicit Processor(std::vector<std::uint8_t> b):state(std::move(b)){}
    std::vector<std::uint8_t> state;bool on{};double phase{};std::atomic<int> pitch{};
    int parameterIndex(const std::string&) const override{return -1;}
    void parameter(int,double) noexcept override{}
    void midi(std::uint8_t s,std::span<const std::uint8_t> data) noexcept override
    {if((s&0xf0)==0x90 && data.size()>1 && data[1]){on=true;pitch=data[0];}else if((s&0xf0)==0x80 || (s&0xf0)==0xb0)on=false;}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override
    {phase+=.03;l=r=on?static_cast<float>(std::sin(phase)*state.front()/255.0):0;}
    void stop() noexcept override{on=false;}
    int latency() const noexcept override{return 0;}
};
struct Backend final:PluginController,engine::PluginFactory
{
    std::atomic<bool> fail{},delay{},started{};bool missing{};std::mutex mutex;
    std::map<ObjectId,std::shared_ptr<Processor>> nodes;
    std::vector<PluginEntry> catalog() const override{if(missing)return {};PluginEntry entry;entry.description=description();entry.status="OK";entry.metadataValidated=entry.processValidated=true;return {entry};}
    std::uint64_t generation() const noexcept override{return 1;}
    std::string scanStatus() const override{return {};}
    Result action(const PluginAction&,std::uint64_t) override{return {};}
    std::vector<PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(ObjectId) const override{return 0;}
    std::vector<PluginParameterInfo> parameters(ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<PluginParameterInfo> parameterInfo(ObjectId,const std::string&) const override{return {};}
    Result capture(ObjectId id,std::vector<std::uint8_t>& out) override{std::lock_guard lock(mutex);if(!nodes.contains(id))return {Error::pluginUnavailable};out=nodes[id]->state;return {};}
    Result capturePresetState(ObjectId id,std::vector<std::uint8_t>& out) override{return capture(id,out);}
    Result instrumentIdentity(ObjectId,InstrumentPluginIdentity& out) override{out={classId,"1.0"};return {};}
    std::vector<PluginWriteResult> pollWrites() override{return {};}
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot& slot,double,std::string&,std::stop_token) override
    {std::lock_guard lock(mutex);auto found=nodes.find(slot.id);if(found!=nodes.end() && found->second->state==slot.state)return found->second;auto p=std::make_shared<Processor>(slot.state.empty()?std::vector<std::uint8_t>{32}:slot.state);nodes[slot.id]=p;return p;}
    std::shared_ptr<engine::PluginProcessor> createVerified(const PluginSlot& slot,double rate,std::string& error,std::stop_token stop,const std::string& expected) override
    {
        started=true;while(delay && !stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(stop.stop_requested() || fail || expected!=classId){error="Controlled incomplete/native initialization or identity failure";return {};}
        return create(slot,rate,error,stop);
    }
};
template<class F> void until(F done,int ms=5000)
{const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);while(!done() && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(done(),"Preset operation timed out");}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService api;std::shared_ptr<Backend> backend=std::make_shared<Backend>();ObjectId track{},clip{};
    explicit Fixture(const std::filesystem::path& root):api(*audio,root)
    {
        api.setPluginController(backend.get());audio->setPluginFactory(backend);audio->prepare(48000);
        track=api.execute(AddTrack{TrackKind::midi,"Existing MIDI"}).id;clip=api.execute(AddMidiClip{track,{1,1,0},3840}).id;
        check(api.execute(CreateNotes{clip,{{60,0,1920,100,1}}}).ok(),"MIDI setup");settle();
    }
    ~Fixture(){api.setPluginController(nullptr);audio->setPluginFactory({});audio->shutdown();}
    void settle(){check(audio->waitForGraph(api.snapshot().revision),"Core graph failed");until([&]{std::array<float,128> l{},r{};audio->render(l.data(),r.data(),128);return audio->telemetry().activeRevision==api.snapshot().revision;});}
    InstrumentPresetStatus wait(bool render=true)
    {until([&]{api.pollInstrumentPresets();if(render){std::array<float,128> l{},r{};audio->render(l.data(),r.data(),128);}return !api.instrumentPresetBusy();});return api.instrumentPresetStatus();}
    void load(const InstrumentPreset& p){check(api.execute(LoadInstrumentPreset{p.id,track}).ok(),"Load request");check(wait().result.ok(),"Load completion");}
};
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Expected mode and isolated data directory");const std::string mode=argv[1];
        const auto root=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(root);
        // Unique per run, so regressions cannot overwrite prior test evidence.
        const auto directory=root/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());InstrumentPresetStore store(directory);
        auto a=preset();check(store.save(a).ok(),"Store save failed");const auto path=directory/(a.id+".odipreset");
        if(mode=="roundtrip")
        {
            InstrumentPreset b;check(store.read(a.id,b).ok() && b.state==a.state && b.stateCrc==pluginStateCrc(a.state) && b.stateBytes==4,"Exact state roundtrip");
            check(b.schemaVersion==1 && b.identity.classId==classId && b.identity.version=="1.0" && b.plugin==a.plugin && b.library==a.library && b.savedUtc.size()==20,"Metadata roundtrip");
            check(store.list().size()==1 && store.list()[0].preset.state.empty(),"List must omit state bytes");
            for(const auto& e:std::filesystem::directory_iterator(directory))check(e.path().extension()==".odipreset","Atomic write left temporary files");
        }
        else if(mode=="corruption")
        {
            const auto original=bytes(path);
            for(const auto at:{std::size_t(0),std::size_t(20),original.size()-5,original.size()-1})
            {auto bad=original;bad[at]^=1;write(path,bad);InstrumentPreset untouched;untouched.name="untouched";check(!store.read(a.id,untouched).ok() && untouched.name=="untouched","Corruption accepted or destination modified");}
            write(path,{original.begin(),original.end()-1});InstrumentPreset b;check(!store.read(a.id,b).ok(),"Truncation accepted");
            auto extra=original;extra.push_back(0);write(path,extra);check(!store.read(a.id,b).ok(),"Trailing payload accepted");
            check(store.list().size()==1 && !store.list()[0].result.ok(),"Corrupt entry hidden");
            check(store.remove({a.id,a.id}).ok(),"Corrupt entry cannot be deleted safely");
        }
        else if(mode=="names")
        {
            auto b=preset();check(store.save(b).ok() && a.id!=b.id && store.list().size()==2,"Duplicate names overwrite state");
            check(store.rename({a.id,"Renamed",a.name}).ok(),"Rename failed");
            check(store.remove({a.id,a.name}).error==Error::staleRevision,"Stale delete confirmation accepted");
            check(store.rename({a.id,"Other",a.name}).error==Error::staleRevision,"Stale rename confirmation accepted");
            check(store.remove({a.id,"Renamed"}).ok(),"Delete failed");InstrumentPreset remaining;check(store.read(b.id,remaining).ok() && remaining.name==b.name,"Duplicate entry damaged");
        }
        else if(mode=="limits")
        {
            auto large=preset();large.state.resize(maxPluginStateBytes,7);check(store.save(large).ok(),"Existing 2 MiB boundary rejected");
            InstrumentPreset read;check(store.read(large.id,read).ok() && read.state.size()==maxPluginStateBytes,"Boundary truncated");
            large.state.push_back(0);check(store.save(large).error==Error::limitExceeded,"State limit increased");
            auto invalid=preset();invalid.identity.classId="123";check(!store.save(invalid).ok(),"Partial class ID accepted");
            invalid.identity.classId=std::string(32,'0');check(!store.save(invalid).ok(),"Null FUID accepted");
            check(!validVst3ClassId("5653544e44514153696E65000000000000"),"Noncanonical class ID accepted");
        }
        else if(mode=="permissions")
        {
            InstrumentPreset b;check(store.read("../../escape",b).error==Error::invalidPresetId,"Traversal permitted");
            check(store.remove({"../escape","x"}).error==Error::invalidPresetId,"Delete escaped root");
            check(store.read(std::string(32,'b'),b).error==Error::presetNotFound,"Missing preset classification");
            check(store.rename({a.id,"","Test piano"}).error==Error::invalidName,"Empty rename allowed");
            std::stop_source stop;stop.request_stop();auto cancelled=preset();check(store.save(cancelled,stop.get_token()).error==Error::operationCancelled,"Cancelled write committed");
            check(store.list().size()==1,"Cancelled save changed library");
        }
        else
        {
            Fixture f(directory);auto b=preset("Second piano",192);check(store.save(b).ok(),"Second fixture save");
            if(mode=="missing")
            {
                const auto revision=f.api.snapshot().revision;f.backend->missing=true;
                check(f.api.execute(LoadInstrumentPreset{a.id,f.track}).ok(),"Missing request ack");check(f.wait().result.error==Error::pluginUnavailable && f.api.snapshot().revision==revision,"Missing plugin changed song or succeeded");
                const auto audio=f.api.execute(AddTrack{TrackKind::audio,"Audio"}).id;check(f.api.execute(LoadInstrumentPreset{a.id,audio}).error==Error::midiTrackRequired,"Non-MIDI target accepted");
                check(f.api.execute(LoadInstrumentPreset{a.id,99999}).error==Error::trackNotFound,"Unstable target accepted");
                auto mismatch=preset("Wrong class");mismatch.identity.classId[0]='A';check(store.save(mismatch).ok(),"Mismatched ID fixture");f.backend->missing=false;f.settle();
                check(f.api.execute(LoadInstrumentPreset{mismatch.id,f.track}).ok(),"Mismatch request");check(!f.wait().result.ok() && f.api.pluginSlots().items.empty(),"Wrong class applied");
            }
            else if(mode=="commands")
            {
                const auto revision=f.api.snapshot().revision;check(f.api.execute(ListSavedInstrumentPresets{}).ok() && f.wait().result.ok(),"Command list");
                check(f.api.savedInstrumentPresets().items.size()==2 && f.api.snapshot().revision==revision,"Library list changes project history");
                f.load(a);const auto slot=f.api.pluginSlots().items.front().id;
                check(f.api.execute(SaveInstrumentPreset{slot,"Captured piano","Captured library"}).ok(),"Capture request");check(f.wait().result.ok(),"Capture completion");const auto id=f.api.instrumentPresetStatus().presetId;
                InstrumentPreset captured;check(store.read(id,captured).ok() && captured.state==a.state,"Capture not persisted");
                check(f.api.execute(RenameInstrumentPreset{id,"Changed","Captured piano"}).ok() && f.wait().result.ok(),"Rename command");
                check(f.api.execute(DeleteInstrumentPreset{id,"Changed"}).ok() && f.wait().result.ok(),"Delete command");
            }
            else if(mode=="adoption")
            {
                const auto revision=f.api.snapshot().revision;check(f.api.execute(LoadInstrumentPreset{a.id,f.track}).ok(),"Load request");
                until([&]{f.api.pollInstrumentPresets();return f.api.instrumentPresetStatus().phase=="PRESET_GRAPH_UPDATE";});
                check(f.api.instrumentPresetBusy() && f.api.instrumentPresetStatus().state!=PluginOperationState::completed && f.audio->telemetry().activeRevision==revision,"False success before audio adoption");
                check(f.wait().result.ok() && f.audio->telemetry().activeRevision==f.api.snapshot().revision,"Audio adoption not confirmed");
                check(f.api.notes(f.clip).items.front().pitch==60,"Preset changed MIDI notes");
            }
            else if(mode=="history")
            {
                f.load(a);auto slot=f.api.pluginSlots().items.front().id;check(f.api.execute(SetPluginMidiTranspose{slot,12}).ok(),"Transpose setup");f.settle();check(f.api.execute(SaveProject{directory/"before-preset.opendaw"}).ok(),"Saved marker setup");
                f.load(b);slot=f.api.pluginSlots().items.front().id;check(f.api.pluginState(slot).items==b.state && f.api.pluginSlots().items.front().midiTranspose==12,"Replacement state or transpose wrong");
                check(f.api.execute(Undo{}).ok(),"Undo");f.settle();check(!f.api.snapshot().dirty,"Undo did not restore saved marker");check(f.api.pluginState(f.api.pluginSlots().items.front().id).items==a.state,"Undo restored wrong state");
                check(f.api.execute(Redo{}).ok(),"Redo");f.settle();check(f.api.pluginState(f.api.pluginSlots().items.front().id).items==b.state,"Redo restored wrong state");
                check(f.api.execute(SaveProject{directory/"roundtrip.opendaw"}).ok(),"Project save");
                check(f.api.execute(LoadProject{directory/"roundtrip.opendaw"}).ok(),"Project reload");f.settle();check(f.api.pluginState(f.api.pluginSlots().items.front().id).items==b.state && f.api.notes(f.clip).items.front().pitch==60,"Project state/clips lost");
            }
            else if(mode=="cancel" || mode=="failure")
            {
                f.load(a);const auto revision=f.api.snapshot().revision;const auto slot=f.api.pluginSlots().items.front().id;
                f.backend->delay=mode=="cancel";f.backend->fail=mode=="failure";f.backend->started=false;
                check(f.api.execute(LoadInstrumentPreset{b.id,f.track}).ok(),"Second load request");
                if(mode=="cancel")
                {
                    until([&]{f.api.pollInstrumentPresets();return f.backend->started.load();});
                    check(f.api.execute(RenameTrack{f.track,"Race"}).error==Error::busy,"Concurrent edit corrupted transaction");
                    check(f.api.execute(CancelInstrumentPreset{f.api.instrumentPresetStatus().operationId+1}).error==Error::staleRevision,"Stale cancel accepted");
                    check(f.api.execute(CancelInstrumentPreset{f.api.instrumentPresetStatus().operationId}).ok(),"Cancel request rejected");
                    check(f.wait().state==PluginOperationState::cancelled,"Cancel not confirmed");
                }
                else check(f.wait().state==PluginOperationState::failed,"Failed preparation succeeded");
                check(f.api.snapshot().revision==revision && f.api.pluginSlots().items.front().id==slot && f.api.pluginState(slot).items==a.state,"Failed/cancelled load changed project");
                check(f.audio->telemetry().activeRevision==revision,"Failed/cancelled graph published");
                f.backend->delay=false;f.backend->fail=false;f.load(b);
                check(f.api.execute(Undo{}).ok(),"Retry undo");f.settle();
                check(f.api.pluginState(f.api.pluginSlots().items.front().id).items==a.state,"Retry after failure/cancel lost previous native state");
            }
            else if(mode=="audio")
            {
                f.load(a);auto slot=f.api.pluginSlots().items.front().id;check(f.api.execute(SetTrackMidiTranspose{f.track,12}).ok(),"Track transpose");check(f.api.execute(SetPluginMidiTranspose{slot,12}).ok(),"Plugin transpose");f.settle();check(f.api.execute(SaveProject{directory/"before-preset.opendaw"}).ok(),"Saved marker setup");
                f.load(b);slot=f.api.pluginSlots().items.front().id;
                check(f.api.execute(Play{}).ok(),"Play");std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),256);
                check(std::any_of(l.begin(),l.end(),[](float x){return std::isfinite(x) && std::abs(x)>1e-5f;}),"Restored MIDI/audio is silent");
                std::shared_ptr<Processor> processor;
                {std::lock_guard lock(f.backend->mutex);processor=f.backend->nodes.at(slot);}
                check(processor->pitch==84 && processor->on,"Restored note and transpose");
                const auto lastLeft=l.back(),lastRight=r.back();
                check(f.api.execute(Stop{}).ok(),"Stop");f.audio->render(l.data(),r.data(),256);
                check(!processor->on && !f.audio->isPlaying() && f.audio->telemetry().activeVoices==0,"Stop releases the plugin and clears held notes");
                constexpr std::size_t fadeFrames=240; // Five milliseconds at 48 kHz.
                for(std::size_t i=0;i<fadeFrames;++i)
                {
                    const auto gain=float(fadeFrames-i)/float(fadeFrames);
                    check(std::abs(l[i]-gain*lastLeft)<1e-6f && std::abs(r[i]-gain*lastRight)<1e-6f,"Stop de-click ramp");
                }
                const auto silent=[](float sample){return sample==0;};
                check(std::all_of(l.begin()+fadeFrames,l.end(),silent) && std::all_of(r.begin()+fadeFrames,r.end(),silent),"Exact silence after the stop ramp");
                f.audio->render(l.data(),r.data(),256);
                check(std::all_of(l.begin(),l.end(),silent) && std::all_of(r.begin(),r.end(),silent),"Stop cannot leave sounding notes");
            }
            else throw std::runtime_error("Unknown test mode");
        }
        std::cout<<"PASS instrument_presets."<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}

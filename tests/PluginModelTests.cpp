#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>
using namespace opendaw;using namespace control;using namespace model;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct OversizedCapture final:PluginController
{
    ObjectId slot{};
    std::vector<PluginEntry> catalog() const override{return {};}
    std::uint64_t generation() const noexcept override{return 0;}
    std::string scanStatus() const override{return {};}
    Result action(const PluginAction&,std::uint64_t) override{return {};}
    std::vector<PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(ObjectId) const override{return 0;}
    std::vector<PluginParameterInfo> parameters(ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<PluginParameterInfo> parameterInfo(ObjectId,const std::string&) const override{return {};}
    std::vector<PluginWriteResult> pollWrites() override{return {};}
    Result capture(ObjectId id,std::vector<std::uint8_t>& out) override
    {
        if(id!=slot)return {Error::pluginUnavailable};
        out.resize(maxPluginStateBytes+1);
        return {};
    }
    Result capturePresetState(ObjectId id,std::vector<std::uint8_t>& out) override{return capture(id,out);}
};
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"fixture directory");const std::filesystem::path dir=argv[1];std::filesystem::create_directories(dir);
        auto engine=std::make_unique<engine::AudioEngine>();CommandService api(*engine);
        PluginDescription effect{"vst3:012345:stable","QA gain","OpenDAW QA","missing.vst3","Fx",123,false,2,2};
        auto instrument=effect;instrument.key="vst3:012346:stable";instrument.instrument=true;instrument.inputs=0;instrument.name="QA keys";
        const auto track=api.execute(AddTrack{TrackKind::midi,"Keys"}).id;const auto clip=api.execute(AddMidiClip{track,{1,1,0},3840}).id;check(api.execute(CreateNotes{clip,{{69,0,960,100,1}}}).ok(),"Existing notes");
        const auto synth=api.execute(PluginTransaction{{LoadPlugin{track,0,true,instrument}}}).id;
        const auto fx=api.execute(PluginTransaction{{LoadPlugin{track,0,false,effect}}}).id;
        const auto master=api.execute(PluginTransaction{{LoadPlugin{0,0,false,effect}}}).id;
        check(synth && fx && master && api.pluginSlots().items.size()==3,"Instrument, track and master assignments");
        const auto revision=api.snapshot().revision;
        check(api.execute(PluginTransaction{{SetPluginParameter{fx,"gain","Gain",.3},SetPluginParameter{master,"gain","Gain",2}}}).error==Error::invalidPluginParameter && api.snapshot().revision==revision,"Atomic plugin batch rollback");
        check(api.execute(PluginTransaction{{SetPluginParameter{fx,"gain","Gain",.3},SetPluginCurve{fx,"gain",true,true,{{0,0,.2},{0,1920,.8}}},SetPluginState{fx,{0,1,2,3,0xff}}}}).ok(),"Parameter, curve and binary state");
        const auto points=api.pluginPoints(fx,"gain").items;check(points.size()==2 && points[0].id && points[0].id!=points[1].id,"Stable unique point IDs");
        check(api.execute(Undo{}).ok() && api.pluginState(fx).items.empty() && api.execute(Redo{}).ok(),"State and curve undo/redo");
        check(api.pluginState(fx,0,2).nextOffset==2 && api.pluginState(fx,2,3).items==std::vector<std::uint8_t>({2,3,255}),"Bounded binary chunks");
        check(api.pluginState(fx,0,4097).result.error==Error::invalidPage && api.pluginSlots(0,128,0).result.error==Error::staleRevision,"Bounded and revision checked queries");
        check(api.execute(PluginTransaction{{SetPluginCurve{fx,"gain",true,true,{{0,0,.2},{0,0,.8}}}}}).error==Error::invalidAutomationPoint,"Duplicate ticks rejected");
        check(api.execute(PluginTransaction{{SetPluginCurve{fx,"gain",true,true,{{track,0,.2}}}}}).error==Error::pointNotFound,"Commands cannot reuse foreign/deleted object IDs");
        check(api.execute(PluginTransaction{{SetPluginState{fx,std::vector<std::uint8_t>(maxPluginStateBytes+1)}}}).error==Error::limitExceeded,"State limit");
        check(api.execute(SaveProject{dir/"plugin.odaw"}).ok(),"Save format9");
        const auto retryRevision=api.snapshot().revision;check(engine->waitForGraph(retryRevision),"Initial plugin graph settled");
        const auto retrySerial=engine->buildStatus()->serial;const auto undoBefore=api.snapshot().canUndo;
        check(api.execute(PluginTransaction{{RelinkPlugin{fx,effect}}}).ok() && api.snapshot().revision==retryRevision
            && !api.snapshot().dirty && api.snapshot().canUndo==undoBefore && engine->waitForGraph(retryRevision)
            && engine->buildStatus()->serial>retrySerial,"Explicit same-path relink retries runtime without a song/undo edit");
        ProjectState loaded;check(readProjectFile(dir/"plugin.odaw",loaded).ok() && loaded.plugins.size()==3 && validProject(loaded),"Load missing plugins, keeping state");
        {std::ifstream file(dir/"plugin.odaw",std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(file)),{});const auto at=bytes.find("00010203ff");check(at!=std::string::npos,"Binary fixture encoding");bytes[at]='1';std::ofstream(dir/"corrupted.odaw",std::ios::binary)<<bytes;ProjectState unchanged;unchanged.name="Destination preserved";check(readProjectFile(dir/"corrupted.odaw",unchanged).error==Error::pluginStateInvalid && unchanged.name=="Destination preserved","File corruption rejected atomically by CRC");}
        auto corrupted=loaded;corrupted.plugins[1].state[0]^=1;check(!validProject(corrupted),"CRC catches corrupted state");
        auto duplicate=loaded;duplicate.plugins[1].parameters[0].automation.points[0].id=track;check(!validProject(duplicate),"Global ID uniqueness");
        auto wrongBus=effect;wrongBus.outputs=8;check(api.execute(PluginTransaction{{LoadPlugin{track,0,false,wrongBus}}}).error==Error::unsupportedPluginBus,"Unsupported bus structured error");
        check(api.execute(PluginTransaction{{RemovePlugin{synth}}}).ok() && api.notes(clip).items.size()==1,"Removing instrument preserves notes");
        check(api.execute(MixerTransaction{{DeleteChannelEffect{track,fx}}}).ok() && api.pluginSlots().items.size()==1,"Legacy effect deletion removes live assignment");
        check(api.execute(Undo{}).ok() && api.pluginState(fx).items.size()==5,"Undo restores plugin state");
        check(api.execute(DeleteTrack{track}).ok() && api.pluginSlots().items.size()==1,"Track deletion cleans assignments");
        // Exact format8 boundary: remove only the appended version9 section.
        std::ifstream in(dir/"plugin.odaw",std::ios::binary);std::string text((std::istreambuf_iterator<char>(in)),{});const auto first=text.find("PLUGINS "),last=text.find("END_PROJECT",first);check(first!=std::string::npos,"Format9 section");text.erase(first,last-first);text.replace(text.find("OPENDAW_PROJECT 9"),17,"OPENDAW_PROJECT 8");std::ofstream(dir/"legacy8.odaw",std::ios::binary)<<text;
        ProjectState old;check(readProjectFile(dir/"legacy8.odaw",old).ok() && old.plugins.empty() && !old.tracks[0].effects.empty(),"Format8 migration keeps old insert metadata");

        auto large=loaded;
        std::size_t total=0;
        for(std::size_t index=0;index<2;++index)
        {
            auto& slot=large.plugins[index];
            slot.state.assign(maxPluginStateBytes,static_cast<std::uint8_t>(index+1));
            slot.state.back()=0xff;
            slot.stateCrc=pluginStateCrc(slot.state);
            total+=slot.state.size();
        }
        check(total==maxSongPluginStateBytes && validProject(large),"Exact decoded state budgets are valid");
        const auto largeFile=dir/"large.opendaw";
        check(writeProjectFile(largeFile,large,large.nextId).ok() && std::filesystem::file_size(largeFile)>32*1024*1024,
            "Hex serialization fits the raised file budget");
        ProjectState roundTrip;
        check(readProjectFile(largeFile,roundTrip).ok() && roundTrip==large,"Large instrument and FX state round-trip byte for byte");

        const auto oversized=dir/"oversized-state.opendaw";
        std::ifstream saved(dir/"plugin.odaw",std::ios::binary);
        std::string oversizedText((std::istreambuf_iterator<char>(saved)),{});
        const auto header=oversizedText.find("PLUGIN_STATE 0 0");
        check(header!=std::string::npos,"Empty slot in saved fixture");
        oversizedText.replace(header,std::string_view("PLUGIN_STATE 0 0").size(),
            "PLUGIN_STATE 0 "+std::to_string(maxPluginStateBytes+1));
        std::ofstream(oversized,std::ios::binary)<<oversizedText;
        const auto readError=readProjectFile(oversized,roundTrip);
        check(readError.error==Error::limitExceeded && readError.message.find("Keys / QA keys")!=std::string::npos
            && roundTrip==large,"Oversized length is rejected with slot context before decoding");

        large.plugins[2].state={1};
        large.plugins[2].stateCrc=pluginStateCrc(large.plugins[2].state);
        const auto failed=writeProjectFile(largeFile,large,large.nextId);
        check(failed.error==Error::limitExceeded && failed.message.find("Master / QA gain")!=std::string::npos,
            "Combined state limit reports the slot and rejects the save");
        ProjectState preserved;
        check(readProjectFile(largeFile,preserved).ok() && preserved==roundTrip,
            "A failed save preserves the existing project file");

        OversizedCapture backend;backend.slot=synth;
        check(api.execute(LoadProject{dir/"plugin.odaw"}).ok(),"Restore small project before capture checks");
        api.setPluginController(&backend);
        const auto beforeCapture=api.snapshot().revision;
        engine::AudioExportOptions options;options.path=dir/"rejected.wav";
        analyzer::Options diagnosis;diagnosis.signalDiagnosis=true;
        const auto exportError=api.startAudioExport(options);
        const auto diagnosisError=api.startAnalysis(diagnosis);
        const auto saveError=api.execute(SaveProject{largeFile});
        api.setPluginController(nullptr);
        for(const auto& failure:{exportError,diagnosisError,saveError})
            check(failure.error==Error::limitExceeded && failure.message.find("Keys / QA keys")!=std::string::npos
                && failure.message.find(std::to_string(maxPluginStateBytes+1))!=std::string::npos,
                "Capture errors name the track, plugin and actual size");
        check(api.snapshot().revision==beforeCapture && !api.audioExportStatus().id && !api.analyzer().status().id,
            "Rejected capture does not mutate the project or start a render");
        std::cout<<"Plugin model/API/state/CRC/atomicity/undo/missing/migration tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

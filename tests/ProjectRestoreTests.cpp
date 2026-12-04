#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ProjectRestoreTests.h"
#include "WaveFixtures.h"
#include "SoundFontFixtures.h"
#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/ui/MainComponent.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace opendaw;using namespace control;using namespace model;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void until(F condition,const char* message,int milliseconds=60000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
    do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(condition())return;}while(std::chrono::steady_clock::now()<end);
    throw std::runtime_error(message);
}
std::string utf8(const std::filesystem::path& p){const auto s=p.u8string();return {s.begin(),s.end()};}
struct Fixture
{
    std::shared_ptr<plugins::Vst3Host> host;
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService api;
    explicit Fixture(const std::filesystem::path& directory):api(*audio,directory/"presets",directory/"samplers")
    {
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");
        host=std::make_shared<plugins::Vst3Host>(directory/"registry",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
        host->connect(&api);api.setPluginController(host.get());audio->setPluginFactory(host);check(audio->prepare(48000),"Prepare independent audio engine");
    }
    ~Fixture(){host->connect(nullptr);api.setPluginController(nullptr);audio->setPluginFactory({});audio->shutdown();host->drainDisposals();}
    void ready(std::optional<std::uint64_t> afterSerial={})
    {
        const auto revision=api.snapshot().revision;
        until([&]{const auto s=audio->buildStatus();return s->revision==revision && !s->building && (!afterSerial || s->serial>*afterSerial);},"Restore graph deadline");
        check(audio->buildStatus()->error.empty(),"Restore graph error");std::array<float,128> l{},r{};until([&]{audio->render(l.data(),r.data(),128);return audio->telemetry().activeRevision==revision;},"Restore graph adoption");
    }
    void scan(const std::filesystem::path& plugin,bool wait=true)
    {
        check(api.execute(PluginAction{PluginActionKind::rescan,0,{utf8(plugin)}}).ok(),"Start isolated registry scan");
        if(wait)until([&]{return host->scanProgress().state==PluginOperationState::completed;},"Registry scan deadline");
    }
    double energy(ObjectId track)
    {
        for(const auto& t:api.tracks().items)check(api.execute(SetTrackMixerParameter{t.id,MixerParameter::mute,t.id==track?0.0:1.0}).ok(),"Isolate restored instrument");
        check(api.execute(Seek{0}).ok(),"Seek restored audio");ready();check(api.execute(Play{}).ok(),"Play restored audio");
        double result=0;std::array<float,256> l{},r{};
        for(int b=0;b<96;++b){audio->render(l.data(),r.data(),256);for(int i=0;i<256;++i)result+=std::abs(l[i])+std::abs(r[i]);}
        check(api.execute(Stop{}).ok(),"Stop restored audio");return result;
    }
};
void screenshot(juce::DocumentWindow& window,const std::filesystem::path& file)
{
    auto* main=window.getContentComponent();check(main!=nullptr,"MainWindow content");juce::PNGImageFormat png;
    juce::FileOutputStream output(juce::File(juce::String::fromUTF8(utf8(file).c_str())));check(output.openedOk()&&png.writeImageToStream(main->createComponentSnapshot(main->getLocalBounds()),output),"Write actual GUI snapshot");
}
void nativeTitle(juce::DocumentWindow& window,const std::string& name,bool dirty)
{
    const auto expected=juce::String::fromUTF8(name.c_str())+(dirty?" *":"");
    until([&]{return window.getName().endsWith(expected);},"Native MainWindow title update",3000);
    wchar_t caption[4096]{};check(window.getPeer()!=nullptr,"Native window peer");GetWindowTextW(static_cast<HWND>(window.getPeer()->getNativeHandle()),caption,4096);
    check(juce::String(caption).endsWith(expected),"Actual Windows caption matches project and modified marker");
}
void title(const std::filesystem::path& directory,const ProjectRestoreWindowFactory& factory)
{
    Fixture f(directory);auto& c=f.api;check(c.snapshot().filePath.empty()&&!c.snapshot().dirty,"New project state");
    auto window=factory(c,directory/"workspace");auto& main=*dynamic_cast<ui::MainComponent*>(window->getContentComponent());
    nativeTitle(*window,"Unbenannt",false);int notifications=0;const auto nativeChanged=main.onProjectChanged;main.onProjectChanged=[&,nativeChanged]{++notifications;nativeChanged();};
    const auto file=directory/std::filesystem::u8path(u8"Epic Symphonic Metal – Prüfüng 日本.opendaw");
    check(c.execute(AddTrack{TrackKind::midi,"Title"}).ok(),"Edit new project");
    check(c.execute(SaveProject{file}).ok(),"Save Unicode project");
    check(c.snapshot().projectDisplayName()==utf8(file.stem())&&!c.snapshot().dirty,"Central project name follows successful save");
    until([&]{return notifications>0;},"GUI observes MCP/control save without UI dispatch",3000);
    bool label=false;for(auto* child:main.getChildren())if(auto* l=dynamic_cast<juce::Label*>(child))label|=l->getText()=="Projekt: "+juce::String::fromUTF8(utf8(file.stem()).c_str());
    check(label,"GUI project label matches Unicode file stem");
    nativeTitle(*window,utf8(file.stem()),false);screenshot(*window,directory/"project-saved.png");
    check(c.execute(SetTempo{139}).ok()&&c.snapshot().dirty,"Modified star source");
    nativeTitle(*window,utf8(file.stem()),true);screenshot(*window,directory/"project-modified.png");
    check(c.execute(Undo{}).ok()&&!c.snapshot().dirty,"Undo to saved marker");
    check(c.execute(Redo{}).ok()&&c.snapshot().dirty,"Redo away from saved marker");
    const auto before=c.snapshot();
    check(!c.execute(SaveProject{directory/"absent-parent"/"failure.opendaw"}).ok(),"Save failure");
    check(c.snapshot().filePath==before.filePath&&c.snapshot().dirty,"Save failure preserves path and modified state");
    ProjectSaveSnapshot pending;check(c.prepareProjectSave(pending).ok(),"Prepare asynchronous save");
    check(c.execute(SetTempo{145}).ok(),"Edit during save");
    const auto second=directory/"Saved As.opendaw";check(writeProjectFile(second,*pending.project,pending.nextId).ok()&&c.finishProjectSave(second,pending).ok(),"Complete asynchronous Save As");
    check(c.snapshot().projectDisplayName()=="Saved As"&&c.snapshot().dirty,"Late save preserves newer edits");
    check(c.execute(Undo{}).ok()&&!c.snapshot().dirty,"Undo reaches asynchronous saved snapshot");
    check(c.execute(NewProject{}).ok(),"New project");
    check(c.finishProjectSave(second,pending).error==Error::staleRevision&&c.snapshot().filePath.empty(),"Late save cannot rename another project");
    check(main.runFileIoRegression(directory),"GUI asynchronous save cancellation and stale load");
}
void seed(const std::filesystem::path& directory,const std::filesystem::path& plugin,const ProjectRestoreWindowFactory& factory,const std::filesystem::path& source={},const std::filesystem::path& secondPlugin={})
{
    Fixture f(directory);auto window=factory(f.api,directory/"workspace");
    if(!source.empty()){std::filesystem::copy_file(source,directory/"user-original-copy.opendaw",std::filesystem::copy_options::overwrite_existing);check(f.api.execute(LoadProject{directory/"user-original-copy.opendaw"}).ok(),"Open separate user project copy");f.ready();}
    f.scan(plugin);const auto entries=f.host->catalog();
    const auto found=std::find_if(entries.begin(),entries.end(),[](const auto& e){return e.metadataValidated&&e.description.instrument;});
    check(found!=entries.end(),"Actual VST3 instrument discovered");
    check(found->classId.size()==32,"Registry indexes full VST3 class identity");
    const auto vst=f.api.execute(AddTrack{TrackKind::midi,"VST3 restored"}).id;
    const auto slot=f.api.execute(PluginTransaction{{LoadPlugin{vst,0,true,found->description}}}).id;check(slot!=0,"Assign real VST3");f.ready();
    {const auto statuses=f.host->statuses();check(std::any_of(statuses.begin(),statuses.end(),[](const auto& s){return s.loaded;}),"Actual VST3 loaded");}
    const auto params=f.api.pluginParameters(slot).items;const auto param=std::find_if(params.begin(),params.end(),[](const auto& p){return p.automatable&&p.name.find("Bypass")==std::string::npos;});
    check(param!=params.end(),"VST3 editable parameter");check(f.api.execute(PluginTransaction{{SetPluginParameter{slot,param->id,param->name,.37}}}).ok(),"Change native state parameter");
    std::vector<float> sample(4800);for(std::size_t i=0;i<sample.size();++i)sample[i]=float(.3*std::sin(i*.08));fixtures::wave(directory/"sample.wav",48000,1,sample);
    sfFixtures::write(directory/"bank.sf2",sfFixtures::font(false,directory));
    const auto sf=f.api.execute(AddTrack{TrackKind::midi,"SoundFont restored"}).id;
    const auto font=f.api.execute(SessionTransaction{{LoadSoundFont{directory/"bank.sf2","Restore bank"}}}).id;check(font!=0,"Load real SoundFont");
    check(f.api.execute(SessionTransaction{{AssignInstrument{sf,{InstrumentKind::soundFont,font,1,5}}}}).ok(),"Select SoundFont bank/program");
    const auto sampler=f.api.execute(AddTrack{TrackKind::midi,"Sampler restored"}).id;
    InstrumentState instrument;instrument.kind=InstrumentKind::sampler;
    check(f.api.execute(SessionTransaction{{AssignInstrument{sampler,instrument}}}).ok(),"Assign sampler");
    SamplerZone zone;zone.path=utf8(directory/"sample.wav");zone.frames=sample.size();zone.loopEnd=sample.size();zone.sampleRate=48000;zone.channels=1;zone.rootKey=60;zone.gain=.6;zone.pan=-.2;zone.fineTune=7;zone.keyLow=40;zone.keyHigh=90;zone.velocityLow=20;
    check(f.api.execute(SessionTransaction{{AddSamplerZone{sampler,zone},SetSamplerMapping{sampler,true,SamplerOverlap::layer}}}).ok(),"Assign sample mapping");
    std::vector<ObjectId> playbackTracks{vst,sf,sampler};
    if(!secondPlugin.empty())
    {
        f.scan(secondPlugin);const auto more=f.host->catalog();const auto other=std::find_if(more.begin(),more.end(),[&](const auto& e){return e.metadataValidated&&e.description.instrument&&e.description.key!=found->description.key;});check(other!=more.end(),"Second distinct VST3 instrument");
        const auto second=f.api.execute(AddTrack{TrackKind::midi,"VST3 second restored"}).id;check(f.api.execute(PluginTransaction{{LoadPlugin{second,0,true,other->description}}}).ok(),"Assign second distinct instrument");playbackTracks.push_back(second);
    }
    for(const auto track:playbackTracks)
    {
        const auto clip=f.api.execute(AddMidiClip{track,{1,1,0},3840}).id;check(f.api.execute(CreateNotes{clip,{{60,0,1920,100,1}}}).ok(),"Create playback reference");
        check(f.api.execute(SetTrackMixerParameter{track,MixerParameter::volume,.64}).ok()&&f.api.execute(SetTrackMixerParameter{track,MixerParameter::pan,.17}).ok(),"Mixer settings");
    }
    f.ready();check(f.api.execute(SaveProject{directory/"roundtrip.opendaw"}).ok(),"Save all instruments and actual VST3 state");
    ProjectState state;check(readProjectFile(directory/"roundtrip.opendaw",state).ok(),"Read saved project");check(state.plugins.front().classId.size()==32&&!state.plugins.front().state.empty(),"Full native identity and state saved");
    state.plugins.front().description.path=utf8(directory/"old-installation"/"instrument.vst3");
    state.plugins.front().description.key="vst3:previous-installation:renamed";
    check(writeProjectFile(directory/"relocated.opendaw",state,state.nextId).ok(),"Separate moved-plugin test copy");
    nativeTitle(*window,"roundtrip",false);screenshot(*window,directory/"seed-gui.png");
    if(!source.empty())std::filesystem::copy_file(directory/"relocated.opendaw",directory/std::filesystem::u8path(u8"Epic Symphonic Metal – Prototype 01 Restore-Test.opendaw"),std::filesystem::copy_options::overwrite_existing);
    std::ofstream(directory/"seed-pid.txt")<<GetCurrentProcessId();
}
void restore(const std::filesystem::path& directory,const std::filesystem::path& plugin,bool missing,const ProjectRestoreWindowFactory& factory,bool user=false)
{
    unsigned oldPid{};std::ifstream(directory/"seed-pid.txt")>>oldPid;check(oldPid!=GetCurrentProcessId(),"Restore must use a different process");
    Fixture f(directory/((missing?std::string("restart-missing-"):std::string("restart-"))+juce::Uuid().toString().toStdString()));auto window=factory(f.api,directory/"restart-workspace");
    const auto project=directory/(user?std::filesystem::u8path(u8"Epic Symphonic Metal – Prototype 01 Restore-Test.opendaw"):std::filesystem::path("relocated.opendaw"));
    ProjectState expected;check(readProjectFile(project,expected).ok(),"Read expected immutable saved state");
    if(!missing)f.scan(plugin,false);
    check(f.api.execute(LoadProject{project}).ok(),"Open project in new application state");f.ready();
    nativeTitle(*window,utf8(project.stem()),false);screenshot(*window,directory/(missing?"missing-gui.png":"restored-gui.png"));
    std::vector<std::uint8_t> loadedBytes;for(std::size_t offset=0;;){const auto page=f.api.pluginState(expected.plugins.front().id,offset,4096);check(page.result.ok(),"Read rebuilt project state bytes");loadedBytes.insert(loadedBytes.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}
    check(loadedBytes==expected.plugins.front().state,"Loaded model preserves every native state byte before recapture");
    ProjectSaveSnapshot saved;check(f.api.prepareProjectSave(saved).ok(),"Capture reopened model");
    check(saved.project->tracks==expected.tracks&&saved.project->soundFonts==expected.soundFonts,"Track mixer clips SoundFont and sample mapping roundtrip");
    check(saved.project->plugins.front().description==expected.plugins.front().description,"Keep original diagnostic path");
    check(saved.project->plugins.front().classId==expected.plugins.front().classId,"Full VST3 identity retained");
    if(missing)
    {
        check(saved.project->plugins.front().state==expected.plugins.front().state,"Unavailable VST3 preserves exact state");
        check(!f.audio->buildStatus()->warnings.empty(),"Unavailable VST3 reports restore error");
        check(f.energy(expected.tracks[0].id)<1e-8,"Unavailable VST3 is silent; no replacement instrument");
        f.scan(plugin);const auto beforeRetry=f.audio->buildStatus()->serial;
        check(f.api.execute(PluginTransaction{{RelinkPlugin{expected.plugins.front().id,expected.plugins.front().description}}}).ok(),"Explicit retry after plugin installation/scan");f.ready(beforeRetry);
    }
    const auto statuses=f.host->statuses();for(const auto& slot:expected.plugins)
    {
        check(std::any_of(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==slot.id && s.loaded;}),"Every restored native instance actually loaded");
        for(const auto& p:slot.parameters){const auto actual=f.host->parameterInfo(slot.id,p.id);check(actual&&std::abs(actual->value-p.value)<1e-5,"Restored native parameter value");}
    }
    for(const auto& t:expected.tracks)if(!user || t.name=="VST3 restored" || t.name=="VST3 second restored" || t.name=="SoundFont restored" || t.name=="Sampler restored")check(f.energy(t.id)>1e-4,"Recreated VST3 / SoundFont / sampler produces audio");
    if(user){check(f.api.execute(SetTempo{137}).ok(),"User-copy GUI edit");nativeTitle(*window,utf8(project.stem()),true);check(f.api.execute(SaveProject{project}).ok(),"Save only separate user test copy");nativeTitle(*window,utf8(project.stem()),false);screenshot(*window,directory/"user-copy-resaved-gui.png");}
}
void resources(const std::filesystem::path& directory)
{
    ProjectState original;check(readProjectFile(directory/"roundtrip.opendaw",original).ok(),"Read resource reference");
    auto broken=std::make_shared<ProjectState>(original);
    broken->soundFonts.front().path=utf8(directory/"missing-bank.sf2");
    broken->tracks.back().instrument.sampler.zones.front().path=utf8(directory/"missing-sample.wav");
    Fixture f(directory/"resources");check(f.api.installLoadedProject(directory/"resources.opendaw",broken,f.api.snapshot().revision).ok(),"Open missing resource copy");f.ready();
    check(f.api.tracks().items[1].instrument==broken->tracks[1].instrument && f.api.tracks().items[2].instrument==broken->tracks[2].instrument,"Missing resources retain bank program and all zone settings");
    check(!f.audio->buildStatus()->warnings.empty(),"Missing resource warnings");
    auto zone=original.tracks.back().instrument.sampler.zones.front();
    check(f.api.execute(SessionTransaction{{RelinkSoundFont{original.soundFonts.front().id,std::filesystem::u8path(original.soundFonts.front().path)},UpdateSamplerZone{original.tracks.back().id,zone}}}).ok(),"Relink font and sample keeping settings");f.ready();
    check(f.api.tracks().items[1].instrument==original.tracks[1].instrument && f.api.tracks().items[2].instrument==original.tracks[2].instrument,"Relink preserves complete instrument settings");
    check(f.energy(original.tracks[1].id)>1e-4 && f.energy(original.tracks[2].id)>1e-4,"Relinked resources actually play audio");
}
}
bool runProjectRestoreTests(const juce::StringArray& arguments,const ProjectRestoreWindowFactory& factory)
{
    try
    {
        check(arguments.size()>=3,"Restore test mode and directory");const auto mode=arguments[1];const auto directory=std::filesystem::u8path(arguments[2].unquoted().toStdString());std::filesystem::create_directories(directory);
        if(mode=="title")title(directory,factory);
        else {check(arguments.size()>=4,"Native plugin fixture");const auto plugin=std::filesystem::u8path(arguments[3].unquoted().toStdString());if(mode=="seed" || mode=="user-seed")seed(directory,plugin,factory,mode=="user-seed"?std::filesystem::u8path(arguments[4].unquoted().toStdString()):std::filesystem::path{},arguments.size()>5?std::filesystem::u8path(arguments[5].unquoted().toStdString()):std::filesystem::path{});else if(mode=="resources")resources(directory);else restore(directory,plugin,mode=="missing",factory,mode=="user-restore");}
        std::ofstream(directory/(arguments[1].toStdString()+"-result.txt"))<<"PASS independent process "<<GetCurrentProcessId()<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"Project restore: "<<e.what()<<'\n';return false;}
}

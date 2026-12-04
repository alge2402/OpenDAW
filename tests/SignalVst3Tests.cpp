#include "SignalVst3Tests.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/ui/SignalDiagnosisPanel.h>
#include <opendaw/control/ProjectFile.h>
#include <future>
#include <fstream>
#include <iostream>
namespace opendaw::ui
{
struct SignalVst3TestAccess
{static void start(SignalDiagnosisPanel& p){p.start_.onClick();}static void refresh(SignalDiagnosisPanel& p){p.timerCallback();}};
}
bool runSignalVst3Tests(const juce::StringArray& args)
{
    using namespace opendaw;using namespace model;using namespace control;
    try
    {
        auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
        auto until=[&](auto condition,const char* why){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);do{juce::MessageManager::getInstance()->runDispatchLoopUntil(3);if(condition())return;}while(std::chrono::steady_clock::now()<deadline);throw std::runtime_error(why);};
        check(args.size()==4,"Isolated directory, font manifest and native VST3 required");const auto root=std::filesystem::u8path(args[1].unquoted().toStdString());std::filesystem::create_directories(root);
        const auto manifest=juce::JSON::parse(juce::File(args[2].unquoted()).loadFileAsString());check(manifest.isArray() && manifest.size()>0,"Font manifest");
        auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio,root/"presets",root/"samplers");check(audio->prepare(48000),"Prepare isolated engine");
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(juce::SystemStats::getOperatingSystemType()&juce::SystemStats::Windows?"OpenDAWPluginScanner.exe":"OpenDAWPluginScanner");
        auto hostOwner=std::make_shared<plugins::Vst3Host>(root/"plugin-registry",std::filesystem::u8path(scanner.getFullPathName().toStdString()));auto& host=*hostOwner;host.connect(&api);api.setPluginController(&host);audio->setPluginFactory(hostOwner);
        auto execute=[&](const Command& c){auto result=api.execute(c);check(result.ok(),errorMessage(result.error));return result.id;};
        const auto generation=host.generation();execute(PluginAction{PluginActionKind::rescan,0,{args[3].unquoted().toStdString()}});until([&]{return host.generation()!=generation && api.pluginScanStatus().find("Scan beendet")!=std::string::npos;},"Native scan completion");
        const auto catalog=host.catalog();const auto entry=std::find_if(catalog.begin(),catalog.end(),[&](const auto& e){return e.status=="OK" && e.description.path==args[3].unquoted().toStdString();});check(entry!=catalog.end(),"Requested VST3 passed real scan");
        ProjectState p;p.nextId=1000;p.soundFonts.push_back({1,"Roland QA",manifest[0]["path"].toString().toStdString()});Track track;track.id=10;track.name="Hall tail QA";track.instrument={InstrumentKind::soundFont,1,int(manifest[0]["bank"]),int(manifest[0]["program"])};track.mixer.volume=.2;MidiClip clip;clip.id=20;clip.lengthTicks=1920;MidiNote note;note.id=30;note.pitch=60;note.velocity=90;note.lengthTicks=1800;clip.notes.push_back(note);track.clips.push_back(clip);p.tracks.push_back(track);
        const auto project=root/"isolated-tail.opendaw";check(writeProjectFile(project,p,p.nextId).ok(),"Write separate test project");execute(LoadProject{project});const auto slot=execute(PluginTransaction{{LoadPlugin{0,0,false,entry->description}}});
        until([&]{const auto states=host.statuses();return std::any_of(states.begin(),states.end(),[&](const auto& s){return s.slot==slot && s.loaded;});},"Native master effect loaded");
        auto parameters=host.parameters(slot);const auto mix=std::find_if(parameters.begin(),parameters.end(),[](const auto& p){return p.automatable && !p.discrete && (juce::String(p.name).containsIgnoreCase("mix") || juce::String(p.name).containsIgnoreCase("wet"));});check(mix!=parameters.end(),"Automatable native wet/mix parameter");
        execute(PluginTransaction{{SetPluginParameter{slot,mix->id,mix->name,.35},SetPluginCurve{slot,mix->id,true,true,{{0,0,.35},{0,1920,.6}}}}});ProjectSaveSnapshot snapshot;check(api.prepareProjectSave(snapshot).ok(),"Capture actual native plugin state and automation");
        auto factory=host.offlineFactory(true);check(bool(factory),"Independent native offline factory");juce::Array<juce::var> results;
        for(double tail:{0.,5.,10.})
        {
            engine::AudioExportOptions options;options.path=root/("tail-"+std::to_string(int(tail))+".wav");options.tailSeconds=tail;options.realtimePacing=true;
            auto job=std::async(std::launch::async,[&]{return engine::exportAudio(*snapshot.project,options,factory.get());});until([&]{return job.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},"Paced native export completion");const auto result=job.get();check(result.ok && result.peak>.00001,"Native effect export contains measured audio");const auto measured=analyzer::analyzeAudioFile(options.path,false);check(measured.frames==result.frames && measured.frames==std::uint64_t((1+tail)*48000) && measured.channels==2,"Read back actual WAV frame count including chosen tail");
            auto row=analyzer::metricsJson(measured);row.getDynamicObject()->setProperty("tail_seconds",tail);row.getDynamicObject()->setProperty("file",juce::String(options.path.filename().string()));results.add(row);
        }
        std::ofstream(root/"native-tail-metrics.json")<<juce::JSON::toString(juce::var(results)).toStdString();
        ui::SignalDiagnosisPanel panel(api);juce::DocumentWindow window("Signal diagnosis native QA",juce::Colours::black,juce::DocumentWindow::allButtons);window.setUsingNativeTitleBar(true);window.setContentNonOwned(&panel,false);window.centreWithSize(1040,720);window.setVisible(true);ui::SignalVst3TestAccess::start(panel);until([&]{return api.analyzer().status().done;},"Native signal diagnosis completes");ui::SignalVst3TestAccess::refresh(panel);const auto report=api.analyzer().status().report;check(report && report->signal && report->signal->complete && report->signal->pluginsHealthy && report->signal->probe.master.mixer.audible(),"Signal diagnosis captures live native effect independently");
        {juce::FileOutputStream out(juce::File(juce::String((root/"native-signal-gui.png").string())));check(out.openedOk() && juce::PNGImageFormat().writeImageToStream(panel.createComponentSnapshot(panel.getLocalBounds()),out),"Native signal GUI evidence");}
        window.clearContentComponent();api.analyzer().shutdown();factory.reset();host.closeEditors();audio->shutdown();audio->setPluginFactory({});api.setPluginController(nullptr);host.connect(nullptr);std::cout<<"PASS native VST3 0/5/10 tails and automated signal diagnosis\n";return true;
    }
    catch(const std::exception& e){std::cerr<<"FAIL native VST3 signal/tail: "<<e.what()<<'\n';return false;}
}

#include "TestPlatform.h"
#include "AnalyzerGuiTests.h"
#include "WaveFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AnalyzerPanel.h>
#include <opendaw/control/ProjectFile.h>
#include <fstream>
#include <iostream>

namespace
{
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F>void until(F condition,const char* why,int ms=120000){const auto end=juce::Time::getMillisecondCounterHiRes()+ms;do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(condition())return;}while(juce::Time::getMillisecondCounterHiRes()<end);throw std::runtime_error(why);}
struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW Analyzer QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{}};
struct Heartbeat:juce::Timer{double last=juce::Time::getMillisecondCounterHiRes(),maximum{};int count{};Heartbeat(){startTimer(10);}void timerCallback()override{const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;++count;}};
ProjectState fixture(const std::filesystem::path& font)
{
    check(std::filesystem::is_regular_file(font),"Existing QA SoundFont");ProjectState p;p.name="Epic Symphonic Metal - Analyzer QA";p.nextId=10000;p.soundFonts.push_back({1,"QA GM SoundFont",fixtures::utf8(font)});
    const char* names[]{"Piano","Bass","Drums","Violinen","Cello","French Horns","Brass Ensemble","Choir"};const int programs[]{0,33,0,40,42,60,61,52};const int pitches[]{60,36,36,72,48,60,60,60};
    for(int i=0;i<8;++i){Track t;t.id=10+i;t.name=names[i];t.instrument.kind=InstrumentKind::soundFont;t.instrument.soundFontId=1;t.instrument.program=programs[i];t.instrument.bank=i==2?128:0;t.mixer.volume=i==6?2:.18;MidiClip c;c.id=30+i;c.name=std::string(names[i])+" QA";c.lengthTicks=15360;
        for(int step=0;step<16;++step){MidiNote n;n.id=100+i*100+step;n.pitch=pitches[i];n.startTick=step*960;n.lengthTicks=i==2?200:850;n.velocity=i==6?120:75;n.channel=i==2?10:1;if(i==3 && step==4)n.pitch=78;if(i==3 && step==7){n.pitch=73;n.lengthTicks=120;}if(i==0 && step==5)n.startTick+=90;c.notes.push_back(n);if(i==0){auto third=n;third.id=8000+step*2;third.pitch=64;c.notes.push_back(third);auto fifth=n;fifth.id=8001+step*2;fifth.pitch=67;c.notes.push_back(fifth);}}t.clips.push_back(c);p.tracks.push_back(t);}
    p.songRegion={1920,13440,true};check(validProject(p),"QA project valid");return p;
}
void screenshot(juce::Component& view,const std::filesystem::path& path){juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String(fixtures::utf8(path))));check(out.openedOk() && png.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),out),"GUI screenshot");}
}
bool runAnalyzerGuiTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()==4,"Analyzer QA mode, isolated directory, SoundFont");const auto mode=args[1].unquoted().toStdString();const auto dir=std::filesystem::u8path(args[2].unquoted().toStdString());const auto font=std::filesystem::u8path(args[3].unquoted().toStdString());std::filesystem::create_directories(dir);
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX",{}).isEmpty())opendaw::test_platform::setEnvironment("OPENDAW_AI_PIPE_SUFFIX",("analyzer-gui-qa-"+std::to_string(opendaw::test_platform::processId())).c_str());
        auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio,dir/"presets",dir/"samplers");check(audio->prepare(48000),"Prepare");auto project=dir/"Epic-Symphonic-Metal-Analyzer-QA.opendaw";
        if(mode!="reopen"){auto p=fixture(font);check(writeProjectFile(project,p,p.nextId).ok(),"Create independent QA project");}
        check(api.execute(LoadProject{project}).ok(),"Load isolated QA project");ProjectSaveSnapshot before;check(api.prepareProjectSave(before).ok(),"Snapshot before analysis");const auto initial=api.snapshot();
        Window window;auto view=std::make_unique<ui::MainComponent>(api,dir/"view.workspace");window.setContentNonOwned(view.get(),false);window.centreWithSize(1280,1050);window.setVisible(true);view->showAnalyzer();auto* panel=view->analyzerPanelForTest();check(panel,"Real Tools analyzer window");
        Bridge bridge(api);bridge.setPolicy({true,mode!="opencode",mode!="opencode",mode!="opencode",dir});Heartbeat heartbeat;
        if(mode=="serve" || mode=="opencode")
        {
            std::ofstream(dir/"ready.txt")<<"READY";const auto end=juce::Time::getMillisecondCounterHiRes()+(mode=="opencode"?600000:180000);
            while(!std::filesystem::exists(dir/"stop.txt") && juce::Time::getMillisecondCounterHiRes()<end){bridge.pump();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(std::filesystem::exists(dir/"show.txt") && !std::filesystem::exists(dir/"shown.txt")){until([&]{return panel->displayedReport()!=nullptr;},"MCP report visible in GUI");check(panel->runInteractionTest(),"GUI category filtering and finding navigation");screenshot(*panel,dir/"mcp-analyzer.png");std::ofstream(dir/"shown.txt")<<"PASS";}}
            check(std::filesystem::exists(dir/"stop.txt"),"Serve deadline");
        }
        else if(mode=="interaction")
        {
            panel->start(analyzer::Mode::midi);until([&]{return api.analyzer().status().done;},"GUI start-button analysis");check(api.analyzer().status().report && api.analyzer().status().report->options.mode==analyzer::Mode::midi,"GUI options start actual MIDI analysis");analyzer::Options options;options.mode=analyzer::Mode::combined;options.keyRoot=0;auto started=api.startAnalysis(options);check(started.ok(),"Combined analysis starts");until([&]{return api.analyzer().status(started.id).done;},"Combined analysis deadline");auto status=api.analyzer().status(started.id);check(status.report && status.error.empty(),"Combined report ready");check(status.report->audio.size()==9,"Eight actual SoundFont stems plus master");check(std::any_of(status.report->findings.begin(),status.report->findings.end(),[](const auto& f){return f.code=="relative_loudness" && f.track==16 && !f.objective;}),"Brass loudness is a justified relative hint");check(std::any_of(status.report->findings.begin(),status.report->findings.end(),[](const auto& f){return f.code=="off_grid";}),"Controlled timing anomaly");check(std::any_of(status.report->findings.begin(),status.report->findings.end(),[](const auto& f){return f.code=="outside_key" && f.pitch==73 && f.confidence<=.3;}),"Intentional chromatic passing note never a certain error");for(const auto& m:status.report->audio)check(m.integratedLufs && m.samplePeakDb> -100,"Actual audible rendered source");
            until([&]{return panel->displayedReport() && panel->displayedReport()->id==started.id;},"GUI receives the completed combined report, not the earlier MIDI report");check(panel->runInteractionTest(),"Category filter and note navigation");auto finding=std::find_if(status.report->findings.begin(),status.report->findings.end(),[](const auto& f){return f.code=="outside_key" && f.note;});check(finding!=status.report->findings.end(),"Controlled violin harmonic anomaly");check(panel->navigateFinding(finding->id) && view->analysisNoteCurrentForTest(finding->clip),"Finding opens actual Piano Roll with selected note");screenshot(*panel,dir/"analyzer.png");screenshot(*view,dir/"finding-piano.png");
            auto text=juce::JSON::toString(analyzer::reportJson(*status.report,false));check(juce::File(juce::String(fixtures::utf8(dir/"analysis-report.json"))).replaceWithText(text),"Separate JSON report");
            check(heartbeat.count>5 && heartbeat.maximum<1500,"Responsive GUI heartbeat during worker analysis");std::ofstream(dir/"heartbeat.json")<<"{\"callbacks\":"<<heartbeat.count<<",\"maximum_gap_ms\":"<<heartbeat.maximum<<"}";
        }
        else if(mode=="reopen")
        {
            unsigned prior{};std::ifstream(dir/"seed-pid.txt")>>prior;check(prior && prior!=opendaw::test_platform::processId(),"Fresh app process");ProjectState loaded;check(readProjectFile(project,loaded).ok() && loaded==*before.project,"Independent reopen preserves full MIDI/instrument state");check(!api.analyzer().status().id,"Derived reports do not reappear as current after reopening");screenshot(*view,dir/"reopen.png");
        }
        else throw std::runtime_error("Unknown analyzer GUI case");
        ProjectSaveSnapshot after;check(api.prepareProjectSave(after).ok() && *after.project==*before.project && (mode=="serve" || api.snapshot().revision==initial.revision) && api.snapshot().dirty==initial.dirty,"No analysis changes to project or revision");
        if(mode=="interaction"){check(api.execute(SaveProject{project}).ok(),"Save QA project after analysis");std::ofstream(dir/"seed-pid.txt")<<opendaw::test_platform::processId();}
        bridge.shutdown();window.clearContentComponent();view.reset();std::cout<<"PASS analyzer GUI "<<mode<<'\n';return true;
    }
    catch(const std::exception& e){std::cerr<<"FAIL analyzer GUI: "<<e.what()<<'\n';return false;}
}

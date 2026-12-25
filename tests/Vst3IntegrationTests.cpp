#include "Vst3IntegrationTests.h"
#include "AccessibilityLifetimeTests.h"
#include "WaveFixtures.h"
#include "../src/engine/AudioFileDecoder.h"
#include "../src/plugins/PluginDescription.h"
#include <opendaw/ui/RangeValue.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/PluginAutomationLane.h>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <stdexcept>
using namespace opendaw;using namespace control;using namespace model;
namespace
{
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
void pump(int ms=2){juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);}
template<class F> bool until(F condition,int milliseconds=15000){const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);do{pump();if(condition())return true;}while(std::chrono::steady_clock::now()<end);return false;}
}
bool runVst3IntegrationTests(CommandService& api,engine::AudioEngine& engine,plugins::Vst3Host& host,const juce::StringArray& arguments,AccessibilityLifetimeAudit* shutdownAudit)
{
    std::filesystem::path directory;std::ofstream report;
    try
    {
        check(arguments.size()==6,"Expected gain/sine/crash/hang/data arguments");directory=std::filesystem::u8path(arguments[5].unquoted().toStdString());std::filesystem::create_directories(directory);report.open(directory/"vst3-results.txt",std::ios::trunc);
        auto pass=[&](const char* name){report<<"PASS "<<name<<'\n';report.flush();};
        host.scanTimeout(std::chrono::milliseconds(3000));const auto bad=directory/"invalid.vst3";std::ofstream(bad)<<"not a plugin";
        std::vector<std::string> paths;for(int i=1;i<=4;++i)paths.push_back(arguments[i].unquoted().toStdString());paths.push_back(fixtures::utf8(bad));
        const auto before=host.generation();check(api.execute(PluginAction{PluginActionKind::rescan,0,paths}).ok(),"Start isolated scan");
        {
            juce::DialogWindow::LaunchOptions options;options.dialogTitle="OpenDAW QA scanning browser";
            options.useNativeTitleBar=true;options.content.setOwned(new ui::PluginBrowser(api,0));
            juce::Component::SafePointer<juce::DialogWindow> browser=options.launchAsync();
            AccessibilityLifetimeAudit audit;audit.capture(*browser);
            browser->closeButtonPressed();
            check(until([&]{return browser==nullptr;}),"Browser closes during active scan");
            check(audit.verifyDestroyed(),"Scanning browser releases local providers");
        }
        check(until([&]{return host.generation()!=before && api.pluginScanStatus().find("Scan beendet")!=std::string::npos;},30000),"Scan timeout");
        const auto entries=host.catalog();
        auto find=[&](const std::string& name,int argument)
        {
            const auto requested=std::filesystem::u8path(arguments[argument].unquoted().toStdString());
            return std::find_if(entries.begin(),entries.end(),[&](const auto& e)
            {
                // The application's persistent QA catalog also contains copies
                // from other test cases/configurations. A matching display name
                // must never select one of those instead of this run's fixture.
                std::error_code ec;
                return e.description.name.find(name)!=std::string::npos && e.status=="OK"
                    && std::filesystem::equivalent(std::filesystem::u8path(e.description.path),requested,ec) && !ec;
            });
        };
        const auto gain=find("QA Gain",1),sine=find("QA Sine",2);check(gain!=entries.end() && sine!=entries.end(),"Requested real VST3 test plugins discovered at their exact native paths");
        report<<"Gain fixture: "<<gain->description.path<<"\nSine fixture: "<<sine->description.path<<'\n';report.flush();
        // Audit the real VST3 descriptors, including JUCE's program/bypass parameters.
        // VST3 values are already normalised; plain-value endpoints are not a range.
        {
            juce::AudioPluginFormatManager formats;formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
            for(const auto* entry:{&*gain,&*sine})
            {
                juce::String error;auto plugin=formats.createPluginInstance(plugins::nativeDescription(entry->description),48000,32,error);
                check(plugin!=nullptr,"Instantiate QA plugin for parameter audit: "+error.toStdString());
                int authored=0;
                for(auto* parameter:plugin->getParameters())
                {
                    const auto steps=parameter->getNumSteps();
                    check(steps>=2,"QA plugin parameter has valid step metadata");
                    const auto interval=steps==juce::AudioProcessor::getDefaultNumParameterSteps()?0.0:1.0/(steps-1.0);
                    const auto range=ui::makeVariableRange(0,1,interval);
                    check(range && range->start==0 && range->end==1,"VST3 normalised domain remains 0..1");
                    const auto initial=parameter->getValue(),defaultValue=parameter->getDefaultValue();
                    check(std::isfinite(initial) && initial>=0 && initial<=1 && std::isfinite(defaultValue) && defaultValue>=0 && defaultValue<=1,"Finite normalised current/default value");
                    const auto name=parameter->getName(100);
                    if(name=="Gain" || name=="Offset")
                    {
                        ++authored;check(interval==0,"QA float remains continuous");
                        check(defaultValue==(name=="Gain"?.5f:0.0f),"QA float default unchanged");
                    }
                    if(name=="Latency (16 samples)"){++authored;check(steps==2 && defaultValue==0,"QA boolean has exactly two states");}
                    for(const auto endpoint:{0.0f,1.0f})
                    {parameter->setValue(endpoint);check(parameter->getValue()==endpoint,"VST3 parameter endpoint roundtrip");}
                    parameter->setValue(initial);
                }
                check(authored==3,"All three authored QA parameters audited");
            }
        }
        pass("real Gain + Sine parameter bounds / defaults / continuous and boolean steps / normalised endpoints");
        check(std::count_if(entries.begin(),entries.end(),[](const auto& e){return e.status!="OK";})>=3,"Crash, hang and invalid plugins retained as failed");pass("isolated scanning / real Gain + Sine / crash / timeout / malformed file");
        check(api.execute(PluginAction{PluginActionKind::favourite,0,{},gain->description.key,1}).ok(),"Favourite");check(api.pluginCatalog(0,1,0).result.error==Error::staleRevision,"Registry generation check");
        const auto cancelledBefore=host.generation();check(api.execute(PluginAction{PluginActionKind::rescan,0,{paths[3]}}).ok(),"Start cancellable child");pump(80);check(api.execute(PluginAction{PluginActionKind::cancel}).ok(),"Cancel child");check(until([&]{return host.generation()!=cancelledBefore && api.pluginScanStatus().find("abgebrochen")!=std::string::npos;}),"Child cancelled");pass("scan cancellation / favourites / generation checks");
        const auto unicodeDirectory=directory/std::filesystem::path(u8"Überprüfung");std::filesystem::create_directories(unicodeDirectory);const auto original=std::filesystem::u8path(paths[0]);const auto relocated=unicodeDirectory/original.filename();std::filesystem::copy(original,relocated,std::filesystem::copy_options::recursive|std::filesystem::copy_options::overwrite_existing);
        const auto unicodeGeneration=host.generation();check(api.execute(PluginAction{PluginActionKind::rescan,0,{fixtures::utf8(relocated)}}).ok(),"Unicode scan");check(until([&]{return host.generation()!=unicodeGeneration && api.pluginScanStatus().find("Scan beendet")!=std::string::npos;}),"Unicode scan completion");const auto relocatedCatalog=host.catalog();check(std::any_of(relocatedCatalog.begin(),relocatedCatalog.end(),[&](const auto& e){return e.description.key==gain->description.key && e.status=="OK" && e.description.path.find("berpr")!=std::string::npos;}),"Relocation preserves class key and handles Unicode paths");pass("Unicode scan path / stable identity across installation paths");
        engine.prepare(48000);
        auto command=[&](const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;};
        auto captureEditor=[&](AccessibilityLifetimeAudit& audit,const char* name)
        {
            auto& desktop=juce::Desktop::getInstance();juce::DocumentWindow* found=nullptr;
            for(int i=0;i<desktop.getNumComponents();++i)
                if(auto* w=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));w && w->getName().contains(name))
                {check(found==nullptr,"Unique plugin editor window");found=w;}
            check(found && found->isVisible(),"Visible native plugin editor");audit.capture(*found);return juce::Component::SafePointer<juce::DocumentWindow>(found);
        };
        auto editorCycle=[&](ObjectId slot,const char* name)
        {
            command(PluginAction{PluginActionKind::editor,slot});pump(10);
            AccessibilityLifetimeAudit audit;auto window=captureEditor(audit,name);
            window->closeButtonPressed();check(window && !window->isVisible(),"Editor close button hides retained editor");
            command(PluginAction{PluginActionKind::editor,slot});check(window->isVisible(),"Same editor reopened");
            host.closeEditors();check(audit.verifyDestroyed(),"Editor / accessibility provider ownership after closeEditors");pump(10);
        };
        auto ready=[&]{const auto revision=api.snapshot().revision;check(until([&]{return engine.waitForGraph(revision,std::chrono::milliseconds(1));}),"Prepared graph did not arrive");float l=0,r=0;engine.render(&l,&r,0);};
        auto render=[&](int count){std::vector<float> l(count),r(count);engine.render(l.data(),r.data(),count);for(int n=0;n<count;++n)check(std::isfinite(l[n]) && std::isfinite(r[n]),"Finite PCM");return l;};
        auto param=[&](ObjectId id,const char* name,double value){const auto infos=host.parameters(id);const auto it=std::find_if(infos.begin(),infos.end(),[&](const auto& p){return p.name==name;});check(it!=infos.end(),std::string("Parameter missing: ")+name);command(PluginTransaction{{SetPluginParameter{id,it->id,it->name,value}}});return it->id;};
        if(const auto* mp3Path=std::getenv("OPENDAW_MP3_QA_SOURCE"))
        {
            const auto source=std::filesystem::u8path(mp3Path);auto reference=engine::readSamplerFile(source,std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,64*1024*1024}));check(reference.ok() && !reference.audio->stream,"MP3 independent RAM reference");
            const auto channel=command(AddTrack{TrackKind::audio,"MP3 insert QA"});const auto job=command(ImportWav{channel,source,{1,1,0}});
            check(until([&]{api.pollImports();const auto s=api.importStatus(job);return s && s->phase!=ImportPhase::queued;}),"MP3 VST3 import finished");
            const auto status=api.importStatus(job);check(status && status->phase==ImportPhase::complete,"MP3 VST3 import succeeded");
            command(TrimAudioClip{status->result.id,{1,1,0},1234,48000});command(SetAudioClip{status->result.id,.5,true});
            const auto effect=command(PluginTransaction{{LoadPlugin{channel,0,false,gain->description}}});ready();param(effect,"Gain",.25);ready();
            const auto prepared=engine.buildStatus();check(prepared->audioClips.size()==1 && prepared->audioClips[0].streaming && prepared->audioClips[0].format=="MP3","MP3 stream feeds actual VST3 insert");
            const auto stream=prepared->audioClips[0].streamResource.lock();check(bool(stream),"MP3 VST3 source alive");for(std::uint64_t frame=0;frame<reference.audio->frames;frame+=engine::streamBlockFrames)check(engine.streamingCache()->warm(*stream,frame),"warm accelerated offline MP3 DSP fixture");
            command(Seek{0});command(Play{});auto output=render(1024);for(int n=600;n<1024;++n)check(std::abs(output[n]-reference.audio->samples[(1234+n)*2]*.25)<.00002,"actual VST3 gain on trimmed decoded MP3 PCM");
            command(Seek{960});output=render(1024);for(int n=600;n<1024;++n)check(std::abs(output[n]-reference.audio->samples[(1234+24000+n)*2]*.25)<.00002,"VBR seek through actual VST3 insert");
            command(Stop{});render(32);command(DeleteTrack{channel});ready();command(Seek{0});pass("MP3 asynchronous arranger import / streaming / trim / source offset / actual VST3 PCM and seek");
        }
        if(const auto* oggPath=std::getenv("OPENDAW_OGG_QA_SOURCE"))
        {
            const auto source=std::filesystem::u8path(oggPath);auto reference=engine::readSamplerFile(source,std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,64*1024*1024}));check(reference.ok() && !reference.audio->stream,"OGG Vorbis independent RAM reference");
            const auto channel=command(AddTrack{TrackKind::audio,"OGG Vorbis insert QA"});const auto job=command(ImportWav{channel,source,{1,1,0}});
            check(until([&]{api.pollImports();const auto s=api.importStatus(job);return s && s->phase!=ImportPhase::queued;}),"OGG Vorbis VST3 import finished");
            const auto status=api.importStatus(job);check(status && status->phase==ImportPhase::complete,"OGG Vorbis VST3 import succeeded");
            command(TrimAudioClip{status->result.id,{1,1,0},1234,48000});command(SetAudioClip{status->result.id,.5,true});
            const auto effect=command(PluginTransaction{{LoadPlugin{channel,0,false,gain->description}}});ready();param(effect,"Gain",.25);ready();
            const auto prepared=engine.buildStatus();check(prepared->audioClips.size()==1 && prepared->audioClips[0].streaming && prepared->audioClips[0].format=="OGG Vorbis","OGG Vorbis stream feeds actual VST3 insert");
            const auto stream=prepared->audioClips[0].streamResource.lock();check(bool(stream),"OGG Vorbis VST3 source alive");for(std::uint64_t frame=0;frame<reference.audio->frames;frame+=engine::streamBlockFrames)check(engine.streamingCache()->warm(*stream,frame),"warm accelerated offline MP3 DSP fixture");
            command(Seek{0});command(Play{});auto output=render(1024);for(int n=600;n<1024;++n)check(std::abs(output[n]-reference.audio->samples[(1234+n)*2]*.25)<.00002,"actual VST3 gain on trimmed decoded MP3 PCM");
            command(Seek{960});output=render(1024);for(int n=600;n<1024;++n)check(std::abs(output[n]-reference.audio->samples[(1234+24000+n)*2]*.25)<.00002,"VBR seek through actual VST3 insert");
            command(Stop{});render(32);command(DeleteTrack{channel});ready();command(Seek{0});pass("OGG Vorbis asynchronous arranger import / streaming / trim / source offset / actual VST3 PCM and seek");
        }
        const auto track=command(AddTrack{TrackKind::audio,"VST3 waveform"});const auto wave=directory/"constant.wav";fixtures::wave(wave,48000,1,std::vector<float>(192000,.1f));
        AudioClip audio;audio.name="Constant";audio.sourcePath=fixtures::utf8(wave);audio.sourceFrames=192000;audio.sourceSampleRate=48000;audio.sourceChannels=1;audio.sourceOffsetFrames=8190;audio.sourceLengthFrames=180000;command(AttachAudioClip{track,audio});
        const auto first=command(PluginTransaction{{LoadPlugin{track,0,false,gain->description}}});ready();
        if(std::getenv("OPENDAW_ARRANGER_STREAM_QA"))
        {
            const auto status=engine.buildStatus();check(status->audioClips.size()==1 && status->audioClips[0].streaming,"actual VST3 input uses streaming audio clip");
            const auto stream=status->audioClips[0].streamResource.lock();check(bool(stream),"stream resource alive");
            // Offline VST3 tests render faster than wall time. Warm the controlled
            // small source once so disk scheduling does not affect DSP assertions.
            for(std::uint64_t frame=0;frame<192000;frame+=engine::streamBlockFrames)check(engine.streamingCache()->warm(*stream,frame),"warm offline VST3 source");
            pass("trimmed streaming clip / source offset / real VST3 inserts");
        }
        const auto gainId=param(first,"Gain",.25);ready();command(Play{});auto pcm=render(1024);check(std::abs(pcm[1000]-.05f)<.0001f,"VST3 gain must actually halve PCM");command(Undo{});ready();pcm=render(128);check(std::abs(pcm.back()-.1f)<.0001f,"Undo of first stored parameter restores live default");command(Redo{});ready();pcm=render(128);check(std::abs(pcm.back()-.05f)<.0001f,"Redo restores live parameter");pass("actual track insert PCM / stable parameter ID / mono source / live parameter undo-redo");
        param(first,"Offset",.5);const auto second=command(PluginTransaction{{LoadPlugin{track,0,false,gain->description}}});ready();param(second,"Gain",1);ready();pcm=render(1024);check(std::abs(pcm.back()-.2f)<.0001f,"Ordered gain + offset chain");
        command(MixerTransaction{{MoveChannelEffect{track,second,0}}});ready();pcm=render(1024);check(std::abs(pcm.back()-.15f)<.0001f,"Changing slot order changes actual PCM");
        const auto boundary=pcm.back();command(MixerTransaction{{EditChannelEffect{track,first,"QA Gain","vst3",true}}});ready();pcm=render(1024);check(std::abs(pcm.front()-boundary)<.003f,"Bypass must also be smooth across graph/device-block boundary");check(std::abs(pcm.back()-.2f)<.0001f,"Bypass returns dry signal");float jump=0;for(std::size_t i=1;i<pcm.size();++i)jump=std::max(jump,std::abs(pcm[i]-pcm[i-1]));check(jump<.003f,"Smoothed bypass transition");pass("noncommutative insert order / bypass PCM / transition slope");
        command(PluginTransaction{{RemovePlugin{second}}});command(MixerTransaction{{EditChannelEffect{track,first,"QA Gain","vst3",false}}});param(first,"Offset",0);ready();
        const auto master=command(PluginTransaction{{LoadPlugin{0,0,false,gain->description}}});ready();param(master,"Gain",.25);ready();pcm=render(1024);check(std::abs(pcm.back()-.025f)<.0001f,"Real master insert");command(PluginTransaction{{RemovePlugin{master}}});ready();pass("master insert affects summed PCM");
        param(first,"Latency (16 samples)",1);ready();render(16);check(until([&]{const auto statuses=host.statuses();return std::any_of(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==first && s.latency==16;});}),"Dynamic latency rebuild");ready();
        command(Stop{});render(32);command(Seek{0});command(Play{});pcm=render(128);check(std::all_of(pcm.begin(),pcm.begin()+16,[](float x){return x==0;}),"Actual VST3 latency is 16 samples");check(std::abs(pcm[16]-.05f)<.0001f,"Actual delayed PCM");param(first,"Latency (16 samples)",0);ready();render(16);check(until([&]{const auto statuses=host.statuses();return std::any_of(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==first && s.latency==0;});}),"Latency reset rebuild");ready();pass("real VST3 latency query / dynamic rebuild / exact delayed PCM");
        command(PluginTransaction{{SetPluginCurve{first,gainId,true,true,{{0,0,0},{0,960,1}}}}});ready();command(Seek{0});pcm=render(12000);check(std::abs(pcm[6000]-.05f)<.001f && pcm[11000]>pcm[6000],"Plugin automation follows global tick sample timing");pass("Read automation changes actual VST3 output at song ticks");
        command(MixerTransaction{{SetAutomationMode{track,AutomationMode::write}}});ready();const auto revision=api.snapshot().revision;command(PluginAction{PluginActionKind::beginWrite,first,{},gainId,.8});render(480);command(PluginAction{PluginActionKind::updateWrite,first,{},gainId,.2});render(480);command(PluginAction{PluginActionKind::endWrite,first,{},gainId,.2});render(1);check(api.pollPluginWrites() && api.snapshot().revision==revision+1,"Write gesture one atomic undo step");check(api.pluginPoints(first,gainId).items.size()>=3,"Write points retained");command(Undo{});command(Redo{});ready();pass("sample-clock Write / range merge / one undo step / redo");
        command(Stop{});render(32);command(PluginAction{PluginActionKind::capture,first});check(!api.pluginState(first).items.empty(),"Native binary state captured");const auto savedBlob=api.pluginState(first).items;const auto project=directory/"vst3-song.opendaw";command(SaveProject{project});command(LoadProject{project});ready();check(api.pluginState(first).items==savedBlob,"Format9 plugin-state roundtrip preserves actual binary bytes");pass("binary state capture / project save-load / state retained");
        for(int n=0;n<3;++n)editorCycle(first,"QA Gain");pass("generic editor / close button / reopen / destruction with retained native Toggle providers");
        // The original and the Unicode copy both match this class. Without a
        // valid saved path the host must request an unambiguous selection.
        auto absent=gain->description;absent.path=fixtures::utf8(directory/"absent.vst3");
        command(PluginTransaction{{RelinkPlugin{first,absent}}});ready();
        {
            const auto ambiguous=host.statuses();
            check(std::any_of(ambiguous.begin(),ambiguous.end(),[&](const auto& s)
                {return s.slot==first && s.missing && !s.loaded;}),"Ambiguous local VST3 path must not choose an instance");
            check(api.pluginState(first).items==savedBlob,"Ambiguous VST3 lookup preserves the saved state");
        }
        command(PluginTransaction{{RelinkPlugin{first,gain->description}}});ready();
        {
            const auto restored=host.statuses();
            check(std::any_of(restored.begin(),restored.end(),[&](const auto& s)
                {return s.slot==first && s.loaded && !s.missing;}),"Explicit VST3 path resolves the ambiguity");
            check(api.pluginState(first).items==savedBlob,"Explicit VST3 relink preserves the saved state");
        }
        // Exercise a genuinely absent identity as well, retaining its state.
        absent.key="vst3:unavailable:restore-regression";
        const auto missingSlot=command(PluginTransaction{{LoadPlugin{track,0,false,absent}}});
        command(PluginTransaction{{SetPluginState{missingSlot,savedBlob}}});ready();
        check(api.pluginState(missingSlot).items==savedBlob,"Missing plugin state preserved");
        const auto missing=host.statuses();check(std::any_of(missing.begin(),missing.end(),[&](const auto& s){return s.slot==missingSlot && s.missing && !s.loaded;}),"Missing runtime error visible");
        command(PluginTransaction{{RemovePlugin{missingSlot},RelinkPlugin{first,gain->description}}});ready();pass("missing plugin / retained state / relink / prepared graph swap");
        // MIDI events in a deliberately non-power-of-two device block sequence.
        command(DeleteTrack{track});const auto midiTrack=command(AddTrack{TrackKind::midi,"VST3 keys"});const auto clip=command(AddMidiClip{midiTrack,{1,1,0},3840});command(CreateNotes{clip,{{69,240,720,100,2}}});
        command(CreateMidiEvents{clip,{{MidiEventKind::pitchBend,480,2,0,16383},{MidiEventKind::cc,720,2,64,127},{MidiEventKind::cc,1440,2,64,0},{MidiEventKind::programChange,600,1,0,1},{MidiEventKind::sysEx,840,0,0xf0,0,0,{0x7d,1,64,0xf7}}}});const auto instrument=command(PluginTransaction{{LoadPlugin{midiTrack,0,true,sine->description}}});ready();command(Seek{0});command(Play{});
        std::vector<float> notePcm;for(int n=0;n<80;++n){const auto block=render(601);notePcm.insert(notePcm.end(),block.begin(),block.end());}
        check(std::all_of(notePcm.begin(),notePcm.begin()+6000,[](float x){return x==0;}),"Exact note-on sample: no early audio");check(std::any_of(notePcm.begin()+6001,notePcm.begin()+24000,[](float x){return std::abs(x)>.01f;}),"VST3 instrument generates actual MIDI-driven PCM");check(std::any_of(notePcm.begin()+24500,notePcm.begin()+35000,[](float x){return std::abs(x)>.01f;}),"Channel2 sustain crosses note-off");check(std::all_of(notePcm.begin()+38000,notePcm.end(),[](float x){return std::abs(x)<.0001f;}),"Sustain release and note-off terminate audio");auto frequency=[&](int start,int end){int first=-1,last=-1,count=0;for(int i=start+1;i<end;++i)if(notePcm[i-1]<=0 && notePcm[i]>0){if(first<0)first=i;last=i;++count;}return count>1?48000.0*(count-1)/(last-first):0.0;};check(frequency(14000,23000)>frequency(7500,11500)*1.10,"Pitch bend changes actual output frequency");auto rms=[&](int a,int b){double energy=0;for(int i=a;i<b;++i)energy+=notePcm[i]*notePcm[i];return std::sqrt(energy/(b-a));};check(rms(16000,20000)<rms(12500,14500)*.6 && rms(16000,20000)>rms(12500,14500)*.4,"Supported Program Change changes actual PCM");check(rms(22000,23000)<rms(16000,20000)*.6 && rms(22000,23000)>rms(16000,20000)*.4,"F0 SysEx reaches the real VST3 instrument");fixtures::wave(directory/"midi-render.wav",48000,1,notePcm);pass("real instrument MIDI / exact note-on offset / channel2 / measured pitch bend / Program Change / F0 SysEx / sustain / note-off across 601-sample blocks");
        command(Seek{300});render(2000);const auto heldRevision=api.snapshot().revision;param(instrument,"Gain",.5);ready();pcm=render(1);check(api.snapshot().revision==heldRevision+1 && std::abs(pcm[0])>.005f,"Unchanged instrument keeps oscillator/envelope across parameter graph edit");command(Stop{});auto tail=render(2000);check(std::all_of(tail.end()-500,tail.end(),[](float x){return std::abs(x)<.0001f;}),"Stop sends release, no stuck notes");
        for(int n=0;n<3;++n)editorCycle(instrument,"QA Sine");pass("instrument-provided editor / close button / reopen / provider lifecycle / transport release tail");
        // Read-only browser and arranger lane integration must construct with real descriptors.
        const auto instrumentGain=param(instrument,"Gain",.5);command(PluginTransaction{{SetPluginCurve{instrument,instrumentGain,true,true,{{0,0,.2},{0,7680,.8}}}}});ready();
        {ui::PluginBrowser browser(api,midiTrack);ui::PluginAutomationLane lane(api);lane.setSize(1000,200);lane.addToDesktop(0);lane.setVisible(true);lane.refresh(midiTrack,0);
        auto event=[&](juce::Point<float> p,bool drag){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,&lane,&lane,juce::Time::getCurrentTime(),p,juce::Time::getCurrentTime(),1,drag);};
        lane.mouseDoubleClick(event({240,100},false));check(api.pluginPoints(instrument,instrumentGain).items.size()==3,"Arranger plugin point created by mouse");const auto mouseRevision=api.snapshot().revision;lane.mouseDown(event({240,100},false));lane.mouseDrag(event({268,80},true));check(api.snapshot().revision==mouseRevision,"Arranger drag is a preview");lane.mouseUp(event({268,80},true));check(api.snapshot().revision==mouseRevision+1,"Arranger drag commits once");lane.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));check(api.pluginPoints(instrument,instrumentGain).items.size()==2,"Arranger plugin point deleted by keyboard");
        browser.setSize(1000,650);browser.setVisible(true);lane.setVisible(true);auto saveImage=[&](juce::Component& c,const char* name){const auto image=c.createComponentSnapshot(c.getLocalBounds());juce::FileOutputStream file(juce::File(juce::String((directory/name).u8string().c_str())));check(file.openedOk() && file.setPosition(0) && file.truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,file),"UI snapshot");};saveImage(browser,"plugin-browser.png");saveImage(lane,"plugin-automation.png");}pass("plugin browser / actual arranger mouse create-drag / keyboard delete / UI snapshots");
        engine.suspend();check(engine.prepare(44100),"Prepare changed sample rate");ready();command(Seek{240});command(Play{});pcm=render(1000);check(std::any_of(pcm.begin(),pcm.end(),[](float x){return std::abs(x)>.001f;}),"Plugin re-prepared for 44100 Hz");command(Stop{});render(2000);pass("engine suspend / sample-rate reprepare / restart with actual VST3 audio");
        command(PluginTransaction{{RemovePlugin{instrument}}});check(api.notes(clip).items.size()==1,"Instrument removal keeps MIDI");ready();command(Seek{240});command(Play{});pcm=render(1000);check(std::any_of(pcm.begin(),pcm.end(),[](float x){return std::abs(x)>.001f;}),"Sine fallback still plays after VST3 removal");command(Stop{});render(32);pass("instrument removal preserves MIDI and native sine fallback");
        {
            // Production offline exporter creates a separate host/processor namespace.
            const auto exportInstrument=command(PluginTransaction{{LoadPlugin{midiTrack,0,true,sine->description}}});ready();
            command(SetLoopRegion{0,1920});command(SetLoopEnabled{true});ready();command(Seek{0});command(Play{});render(128);
            const auto live=engine.telemetry();const auto liveSlots=host.statuses().size();
            engine::AudioExportOptions options;options.path=directory/"actual-vst3-offline.wav";std::filesystem::remove(options.path);options.region=true;options.encoding=engine::WaveEncoding::float32;options.sampleRate=44100;options.realtimePacing=true;
            check(api.startAudioExport(options).ok(),"Actual VST3 export starts");
            check(until([&]{return api.audioExportStatus().done;},30000),"Actual VST3 export terminal deadline");
            const auto status=api.audioExportStatus();check(status.result.ok,status.result.message);
            const auto exported=engine::readWaveFile(options.path);check(exported.ok() && exported.audio->frames==44100 && status.result.peak>.001,"Actual VST3 instrument/inserts and streaming master export at 44100 Hz");
            check(engine.telemetry().playing && engine.telemetry().positionTicks==live.positionTicks && host.statuses().size()==liveSlots,"Offline host never shares or replaces live plugin instances/transport");
            api.shutdownAudioExport();
            for(auto format:{engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3})
            {
                options.format=format;options.encoding=engine::WaveEncoding::pcm24;options.path=directory/("vst3-"+juce::Uuid().toString().toStdString()+engine::exportExtension(format));
                check(api.startAudioExport(options).ok(),"Actual VST3 compressed export starts");check(until([&]{return api.audioExportStatus().done;},30000),"Compressed VST3 export deadline");check(api.audioExportStatus().result.ok,api.audioExportStatus().result.message);
                auto decoded=engine::openAudioFile(options.path,{});check(decoded.decoder && decoded.decoder->info.frames==44100,"Actual VST3 compressed frame count");std::array<float,8192> block;double energy=0;for(std::uint64_t at=0;at<44100;){const auto count=std::size_t(std::min<std::uint64_t>(4096,44100-at));check(decoded.decoder->read(at,count,block.data(),{}),"Actual VST3 compressed decode");for(std::size_t i=0;i<count*2;++i)energy+=double(block[i])*block[i];at+=count;}check(energy>.01,"Actual VST3 compressed PCM non-silent");api.shutdownAudioExport();
            }
            for(auto processing:{engine::StemProcessing::dry,engine::StemProcessing::track,engine::StemProcessing::master})
            {
                options.format=engine::AudioExportFormat::flac;options.stems=true;options.tracks={midiTrack};options.stemProcessing=processing;options.path=directory/("vst3-stems-"+juce::Uuid().toString().toStdString());
                check(api.startAudioExport(options).ok(),"VST3 stem starts");check(until([&]{return api.audioExportStatus().done;},30000),"VST3 stem deadline");const auto status=api.audioExportStatus();check(status.result.ok && status.result.files.size()==1 && status.result.peak>.001,status.result.message);api.shutdownAudioExport();
            }
            check(engine.telemetry().playing && engine.telemetry().positionTicks==live.positionTicks && host.statuses().size()==liveSlots,"Compressed/stem hosts leave live transport/slots intact");
            command(Stop{});render(32);command(SetLoopEnabled{false});command(PluginTransaction{{RemovePlugin{exportInstrument}}});ready();
            pass("actual independent VST3 offline export / sample rate / streaming / exact length / live isolation");
        }
        if(shutdownAudit)
        {
            const auto gainSlot=command(PluginTransaction{{LoadPlugin{0,0,false,gain->description}}});ready();
            const auto sineSlot=command(PluginTransaction{{LoadPlugin{midiTrack,0,true,sine->description}}});ready();
            command(PluginAction{PluginActionKind::editor,gainSlot});captureEditor(*shutdownAudit,"QA Gain");
            command(PluginAction{PluginActionKind::editor,sineSlot});captureEditor(*shutdownAudit,"QA Sine");
            pass("generic and plugin-provided editors left open for actual Application::shutdown verification");
        }
        report<<"All actual VST3 integration assertions passed. No physical device or commercial plugin used.\n";return true;
    }
    catch(const std::exception& e){if(report)report<<"FAIL "<<e.what()<<'\n';std::cerr<<"VST3: "<<e.what()<<'\n';return false;}
}

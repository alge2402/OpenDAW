#include "Fm8IntegrationTests.h"
#include "WaveFixtures.h"
#include "../src/plugins/PluginDescription.h"
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#include <iostream>
#include <cmath>
#include <numbers>
#include <future>
#include <thread>
namespace
{
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class F> bool until(F condition,int milliseconds=30000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
    do{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);if(condition())return true;}while(std::chrono::steady_clock::now()<end);
    return condition();
}
}
bool runFm8IntegrationTests(opendaw::control::CommandService& api,opendaw::engine::AudioEngine& engine,
                           opendaw::plugins::Vst3Host& host,const juce::StringArray& args)
{
    using namespace opendaw;using namespace control;using namespace model;
    std::ofstream report;
    try
    {
        check(args.size()==4,"Expected class / plugin / data arguments");
        const auto directory=std::filesystem::u8path(args[3].unquoted().toStdString());std::filesystem::create_directories(directory);
        diagnostics::configure(directory/"diagnostics");report.open(directory/"fm8-results.txt",std::ios::trunc);
        auto pass=[&](const std::string& message){report<<"PASS "<<message<<std::endl;std::cout<<"PASS "<<message<<std::endl;};
        const auto name=args[1]=="fm8"?juce::String("FM8"):juce::String("FM8 FX");
        juce::OwnedArray<juce::PluginDescription> found;juce::VST3PluginFormat format;format.findAllTypesForFile(found,args[2].unquoted());
        juce::PluginDescription* description=nullptr;for(auto* candidate:found)if(candidate->name==name)description=candidate;
        check(description!=nullptr,"Requested FM8 class not discovered");
        const auto desc=plugins::description(*description);pass("discovered "+desc.name+" key="+desc.key);
        check(engine.prepare(48000),"Prepare engine");
        auto command=[&](const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;};
        auto ready=[&]
        {
            const auto revision=api.snapshot().revision;
            check(until([&]{return engine.waitForGraph(revision,std::chrono::milliseconds(1));}),"Graph preparation timeout");
            float l=0,r=0;engine.render(&l,&r,0);
        };
        auto available=[&](ObjectId slot)
        {
            const auto statuses=host.statuses();const auto it=std::find_if(statuses.begin(),statuses.end(),[&](const auto& s){return s.slot==slot;});
            check(it!=statuses.end() && it->loaded,"FM8 runtime unavailable"+(it==statuses.end()?std::string():": "+it->message));
            check(it->latency==2,"FM8 adapter latency must be reported to graph compensation");
        };
        auto render=[&](const char* label,int cycle)
        {
            command(Seek{0});command(Play{});std::vector<float> pcm;pcm.reserve(48000);double energy=0;float peak=0;
            for(int block=0;block<80;++block)
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil(2);
                std::array<float,601> l{},r{};engine.render(l.data(),r.data(),static_cast<int>(l.size()));
                for(std::size_t i=0;i<l.size();++i){check(std::isfinite(l[i]) && std::isfinite(r[i]),"Nonfinite FM8 PCM");energy+=l[i]*l[i]+r[i]*r[i];peak=std::max({peak,std::abs(l[i]),std::abs(r[i])});pcm.push_back(l[i]);}
            }
            command(Stop{});std::array<float,2048> l{},r{};engine.render(l.data(),r.data(),static_cast<int>(l.size()));
            const auto rms=std::sqrt(energy/(pcm.size()*2));
            report<<"PCM "<<label<<" cycle="<<cycle<<" peak="<<peak<<" rms="<<rms<<std::endl;
            check(peak>1e-5f,"FM8 produced no measurable audio");
            fixtures::wave(directory/(std::string(label)+"-"+std::to_string(cycle)+".wav"),48000,1,pcm);
        };
        for(int cycle=0;cycle<3;++cycle)
        {
            const auto track=command(AddTrack{desc.instrument?TrackKind::midi:TrackKind::audio,desc.name});
            if(desc.instrument)
            {
                const auto clip=command(AddMidiClip{track,{1,1,0},3840});command(CreateNotes{clip,{{60,0,960,100,1},{67,960,960,100,1}}});
            }
            else
            {
                std::vector<float> samples(96000);for(std::size_t i=0;i<samples.size();++i)samples[i]=static_cast<float>(.1*std::sin(2*std::numbers::pi*220*i/48000));
                const auto path=directory/"fx-input.wav";fixtures::wave(path,48000,1,samples);
                AudioClip clip;clip.name="FM8 FX sine input";clip.sourcePath=fixtures::utf8(path);clip.sourceFrames=samples.size();clip.sourceSampleRate=48000;clip.sourceChannels=1;command(AttachAudioClip{track,clip});
            }
            const auto slot=command(PluginTransaction{{LoadPlugin{track,0,desc.instrument,desc}}});ready();available(slot);
            const auto parameters=host.parameters(slot);
            check(parameters.size()==static_cast<std::size_t>(desc.instrument?1102:1103),"Unexpected quarantined parameter count");
            check(std::none_of(parameters.begin(),parameters.end(),[](const auto& p){return p.id=="25";}),"Malformed parameter exposed to host");
            for(const auto& p:parameters)check(std::isfinite(p.value) && p.value>=0 && p.value<=1,"Invalid parameter exposed to host UI");
            if(!desc.instrument)
            {
                // FM8's initial patch has Input disabled and no In->Out route.
                // Set up a deliberate FX patch; silence in the initial patch is valid.
                PluginTransaction tx;
                for(const auto& p:parameters)if(p.name.starts_with("Input On/Off ") || (p.name.starts_with("FM-Matrix In ") && p.name.find("-> Out")!=std::string::npos))
                    tx.edits.push_back(SetPluginParameter{slot,p.id,p.name,1});
                check(tx.edits.size()==8,"Missing FX input/matrix controls");command(tx);ready();
            }
            render("loaded",cycle);pass(desc.name+" MIDI/audio, finite nonzero PCM, excluded only ID25 cycle="+std::to_string(cycle));
            for(int n=0;n<3;++n)
            {
                command(PluginAction{PluginActionKind::editor,slot});juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
                bool visible=false;auto& desktop=juce::Desktop::getInstance();
                for(int i=0;i<desktop.getNumComponents();++i)if(auto* window=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));window && window->getName()==name && window->isVisible())visible=true;
                check(visible,"Native plugin window not visible");host.closeEditors();
            }
            // ID26 is the first native parameter after the quarantined ID25.
            const auto next=std::find_if(parameters.begin(),parameters.end(),[](const auto& p){return p.id=="26";});
            check(next!=parameters.end(),"Parameter after quarantine missing");
            const auto changed=next->value<.5?.75:.25;
            command(PluginTransaction{{SetPluginParameter{slot,next->id,next->name,changed}}});ready();
            render("changed",cycle);
            std::array<float,64> l{},r{};
            command(PluginAction{PluginActionKind::capture,slot});const auto state=api.pluginState(slot).items;check(!state.empty(),"No opaque state");
            const auto project=directory/("fm8-"+std::to_string(cycle)+".opendaw");command(SaveProject{project});
            command(DeleteTrack{track});ready();
            check(until([&]{return host.parameters(slot).empty();}),"Old instance was not retired before reopen");host.drainDisposals();
            command(LoadProject{project});ready();available(slot);check(api.pluginState(slot).items==state,"Project altered opaque plugin state");
            engine.render(l.data(),r.data(),static_cast<int>(l.size()));
            const auto restored=host.parameters(slot);const auto after=std::find_if(restored.begin(),restored.end(),[](const auto& p){return p.id=="26";});
            check(after!=restored.end() && std::abs(after->value-changed)<.02,"Native parameter index shifted after quarantine/state restore");
            // Test native state independently of the model's parameter override.
            PluginSlot native;native.id=slot+100000;native.description=desc;native.instrument=desc.instrument;native.inputs=desc.instrument?0:2;native.outputs=2;native.state=state;
            plugins::Vst3Host stateHost(directory/("state-only-"+std::to_string(cycle)),std::filesystem::u8path(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe").getFullPathName().toStdString()));
            std::promise<std::shared_ptr<engine::PluginProcessor>> promise;auto future=promise.get_future();std::string error;
            std::jthread worker([&](std::stop_token stop){promise.set_value(stateHost.create(native,48000,error,stop));});
            check(until([&]{return future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;}),"State-only reload timeout");auto instance=future.get();worker.join();check(instance!=nullptr,"State-only reload: "+error);
            const auto stateParameters=stateHost.parameters(native.id);const auto stateNext=std::find_if(stateParameters.begin(),stateParameters.end(),[](const auto& p){return p.id=="26";});
            report<<"STATE_ONLY id=26 expected="<<changed<<" actual="<<(stateNext!=stateParameters.end()?stateNext->value:-999)<<std::endl;
            check(stateNext!=stateParameters.end() && std::abs(stateNext->value-changed)<.02,"Wrong native parameter written behind quarantine");
            const std::array<std::uint8_t,2> on{60,100},off{60,0},cc{1,64};
            instance->midi(0x90,on);instance->midi(0xb0,cc);
            engine::PluginContext context;context.playing=true;float midiPeak=0;
            for(int i=0;i<4096;++i)
            {
                if(i==2048)instance->midi(0x80,off);
                float a=desc.instrument?0:static_cast<float>(.1*std::sin(2*std::numbers::pi*220*i/48000)),b=a;
                instance->process(a,b,context);check(std::isfinite(a) && std::isfinite(b),"Nonfinite PCM during MIDI on/off/CC processing");
                midiPeak=std::max({midiPeak,std::abs(a),std::abs(b)});++context.frame;
            }
            check(midiPeak>1e-5f,"No audio during actual MIDI processing");instance->stop();instance.reset();
            pass(desc.name+" MIDI note-on/off + CC with finite audio, latency=2 cycle="+std::to_string(cycle));
            render("reopened",cycle);pass(desc.name+" native editors x3, ID26 write/native state restore, project reopen cycle="+std::to_string(cycle));
            command(DeleteTrack{track});ready();host.closeEditors();host.drainDisposals();
        }
        return true;
    }
    catch(const std::exception& e){if(report)report<<"FAIL "<<e.what()<<std::endl;std::cerr<<"FM8 integration: "<<e.what()<<std::endl;return false;}
}

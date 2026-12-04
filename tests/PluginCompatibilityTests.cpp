#include "PluginTestFixtures.h"
#include <cstdlib>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "PluginCompatibilityTests.h"
#include <opendaw/engine/AudioEngine.h>
#include "../src/plugins/PluginScanner.h"
#include "../src/plugins/PluginDescription.h"
#include <opendaw/plugins/ParameterResources.h>
#include <opendaw/model/Diagnostics.h>
#include "WaveFixtures.h"
#include <future>
#include <fstream>
#include <set>
#include <cmath>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace
{
void check(bool value,const std::string& message){if(!value)throw std::runtime_error(message);}
template<class F> bool until(F ready,int milliseconds)
{
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
    do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(ready())return true;}while(std::chrono::steady_clock::now()<deadline);return ready();
}
struct GuiPulse:juce::Timer
{
    GuiPulse(){startTimer(10);}~GuiPulse() override{stopTimer();}
    double last{juce::Time::getMillisecondCounterHiRes()},gap{};unsigned ticks{};
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();gap=std::max(gap,now-last);last=now;++ticks;}
};
}
bool runPluginCompatibilityTests(opendaw::plugins::Vst3Host&,const juce::StringArray& args)
{
    using namespace opendaw;std::ofstream text;auto* report=new juce::DynamicObject;juce::var reportOwner(report);
    const auto directory=args.size()>3?std::filesystem::u8path(args[3].unquoted().toStdString()):std::filesystem::path{};
    auto save=[&]{if(!directory.empty()){std::ofstream file(directory/"result.json");file<<juce::JSON::toString(reportOwner,true).toStdString();}};
    struct QaReset{~QaReset(){
#if JUCE_WINDOWS
        SetEnvironmentVariableA("OPENDAW_QA_PARAMETER_COUNT",nullptr);
#elif JUCE_LINUX || JUCE_MAC
        unsetenv("OPENDAW_QA_PARAMETER_COUNT");
#endif
    }} reset;
    try
    {
        check(args.size()>=4,"Expected key/plugin/data/[interactive]");std::filesystem::create_directories(directory);text.open(directory/"checks.txt");diagnostics::configure(directory/"diagnostics");report->setProperty("plugin",args[1]);
        const bool qa=args[1]=="qa_large";
#if JUCE_WINDOWS
        if(qa)SetEnvironmentVariableA("OPENDAW_QA_PARAMETER_COUNT","12000");
#elif JUCE_LINUX || JUCE_MAC
        if(qa)setenv("OPENDAW_QA_PARAMETER_COUNT","12000",1);
#endif
        auto pass=[&](const char* key,bool value){report->setProperty(key,value);text<<key<<"="<<value<<std::endl;save();};
        const auto scanner=std::filesystem::u8path(fixtures::scannerExecutable().getFullPathName().toStdString());
        GuiPulse pulse;std::vector<control::PluginEntry> entries;
        if(args.size()==6 && args[4]=="cached")
        {
            // Explicit diagnostic mode exercises the production load/preflight
            // independently of a failing fresh scan. It never admits a plugin
            // without preflight and never writes to the user's registry.
            auto xml=juce::XmlDocument::parse(juce::File(args[5].unquoted()));
            auto* saved=xml?xml->getChildByName("ENTRY"):nullptr;
            auto* native=saved?saved->getChildByName("PLUGIN"):nullptr;juce::PluginDescription description;
            check(native && description.loadFromXml(*native),"cached diagnostic descriptor invalid");
            check(description.fileOrIdentifier==args[2].unquoted(),"cached diagnostic path mismatch");
            entries.push_back({plugins::description(description),"OK",false,false,false});
            report->setProperty("cached_metadata_only",true);save();
        }
        else
        {
            plugins::Scanner discovery(directory/"scan",scanner);discovery.setTimeout(std::chrono::seconds(60));
            check(discovery.start({args[2].unquoted().toStdString()},true).ok(),"scan start");check(until([&]{return !discovery.running();},70000),"scan did not finish");
            entries=discovery.entries();
        }
        const auto entry=std::find_if(entries.begin(),entries.end(),[](const auto& e){return e.status=="OK" && e.description.instrument;});
        report->setProperty("metadata_validated",std::any_of(entries.begin(),entries.end(),[](const auto& e){return e.metadataValidated;}));
        if(!entries.empty())report->setProperty("scan_status",juce::String::fromUTF8(entries.front().status.c_str()));
        if(!(args.size()==6 && args[4]=="cached"))pass("scan",entry!=entries.end());
        check(entry!=entries.end(),"Scanner did not fully validate plugin including exit status");
        model::PluginSlot slot;slot.id=1;slot.description=entry->description;slot.instrument=true;slot.inputs=0;slot.outputs=2;
        auto host=std::make_unique<plugins::Vst3Host>(directory/"host",scanner);host->preflightTimeout(std::chrono::seconds(60));host->instanceTimeout(std::chrono::seconds(60));
        auto create=[&](plugins::Vst3Host& owner)
        {
            std::string error;std::promise<std::shared_ptr<engine::PluginProcessor>> promise;auto future=promise.get_future();
            std::jthread worker([&](std::stop_token stop){try{promise.set_value(owner.create(slot,48000,error,stop));}catch(...){promise.set_exception(std::current_exception());}});
            const bool complete=until([&]{return future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},70000);
            if(!complete)worker.request_stop();check(complete,"instance creation deadline");auto result=future.get();worker.join();check(result!=nullptr,"instance creation: "+error);return result;
        };
        auto instance=create(*host);pass("load",true);
        const auto count=host->parameterCount(slot.id);report->setProperty("parameter_count",static_cast<juce::int64>(count));report->setProperty("reserved_parameter_bytes",static_cast<juce::int64>(plugins::parameterMemory(count)));
        engine::AudioEngine queryEngine;control::CommandService query(queryEngine);query.setPluginController(host.get());
        check(query.pluginParameters(slot.id,0,129).result.error==control::Error::invalidPage,"API page cap bypassed");
        std::set<std::string> ids;std::optional<control::PluginParameterInfo> late,roundtripTarget;
        for(std::size_t offset=0;offset<count;offset+=128)
        {
            const auto result=query.pluginParameters(slot.id,offset,128);check(result.result.ok(),"command page rejected");const auto& page=result.items;check(page.size()<=128,"unbounded parameter page");
            for(const auto& p:page)
            {
                check(ids.insert(p.id).second,"duplicate stable parameter ID");
                const auto name=juce::String::fromUTF8(p.name.c_str()).toLowerCase().removeCharacters(" _-");
                if(!roundtripTarget && p.automatable && (name=="mastervolume" || name=="outputvolume" || name=="outputlevel" || name=="mainvolume" || name=="gain"))roundtripTarget=p;
            }
            if(offset==4096 && !page.empty())late=page.front();
        }
        check(ids.size()==count,"parameter pagination lost entries");pass("parameter_pages",true);
        if(late){const auto index=instance->parameterIndex(late->id);check(index>=0,"late stable parameter not found");if(qa){instance->parameter(index,.75);late->value=.75;}}
        if(roundtripTarget)
        {
            roundtripTarget->value=roundtripTarget->value<.5?.6:.4;
            instance->parameter(instance->parameterIndex(roundtripTarget->id),roundtripTarget->value);
            report->setProperty("state_target_id",juce::String::fromUTF8(roundtripTarget->id.c_str()));report->setProperty("state_target_name",juce::String::fromUTF8(roundtripTarget->name.c_str()));
        }
        pass("editor",host->action({control::PluginActionKind::editor,slot.id},0).ok());juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        if(args.size()>4 && args[4]=="interactive")
        {
            report->setProperty("awaiting_content",true);save();
            check(until([&]{return std::filesystem::exists(directory/"continue");},300000),"interactive content load deadline");
            report->setProperty("awaiting_content",false);save();
        }
        auto render=[&](const char* key)
        {
            std::promise<bool> promise;auto future=promise.get_future();
            std::jthread worker([&]{try{
            engine::PluginContext context;context.playing=true;float peak=0;double energy=0;std::vector<float> pcm;pcm.reserve(48000);
            for(int frame=0;frame<48000;++frame)
            {
                if(frame%12000==0)for(const auto pitch:{36,48,60,72}){const std::array<std::uint8_t,2> note{static_cast<std::uint8_t>(pitch),100};instance->midi(0x90,note);}
                if(frame%12000==6000)for(const auto pitch:{36,48,60,72}){const std::array<std::uint8_t,2> note{static_cast<std::uint8_t>(pitch),0};instance->midi(0x80,note);}
                float left=0,right=0;{diagnostics::RealtimeScope rt;instance->process(left,right,context);}check(std::isfinite(left) && std::isfinite(right),"nonfinite PCM");
                peak=std::max({peak,std::abs(left),std::abs(right)});energy+=left*left+right*right;pcm.push_back(left);++context.frame;
            }
            instance->stop();report->setProperty(juce::Identifier(std::string(key)+"_peak"),peak);report->setProperty(juce::Identifier(std::string(key)+"_rms"),std::sqrt(energy/96000));
            fixtures::wave(directory/(std::string(key)+".wav"),48000,1,pcm);promise.set_value(peak>1e-5);
            }catch(...){promise.set_exception(std::current_exception());}});
            check(until([&]{return future.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},30000),"DSP render deadline");const auto sounding=future.get();worker.join();return sounding;
        };
        const auto sounding=render("initial");pass("finite_audio",true);pass("audio_nonzero",sounding);pass("midi_audible_response",sounding);
        std::vector<std::uint8_t> state;const auto captured=host->capture(slot.id,state);report->setProperty("state_bytes",static_cast<juce::int64>(state.size()));pass("state_capture",captured.ok() && !state.empty());
        check(captured.ok() && !state.empty(),"state capture unavailable or resource limit");slot.state=state;
        std::ofstream nativeState(directory/"private-native.state",std::ios::binary);nativeState.write(reinterpret_cast<const char*>(state.data()),state.size());nativeState.close();
        query.setPluginController(nullptr);host->closeEditors();instance.reset();host->drainDisposals();host.reset();
        host=std::make_unique<plugins::Vst3Host>(directory/"reload",scanner);instance=create(*host);pass("repeated_load",true);
        check(host->parameterCount(slot.id)==count,"parameter count changed after state restore");
        if(late){const auto restored=host->parameterInfo(slot.id,late->id);check(restored.has_value(),"late parameter ID lost after state restore");if(qa)check(std::abs(restored->value-late->value)<.01,"late parameter state/automation mapping shifted");}
        if(roundtripTarget)
        {
            const auto restored=host->parameterInfo(slot.id,roundtripTarget->id);
            const bool matches=restored && std::abs(restored->value-roundtripTarget->value)<.02;
            pass("state_value_roundtrip",matches);check(matches,"native state did not preserve changed level parameter without model overrides");
        }
        const auto restoredSound=render("restored");pass("state_audio_restored",sounding && restoredSound);pass("state_roundtrip",true);
        check(host->action({control::PluginActionKind::editor,slot.id},0).ok(),"editor after reload");juce::MessageManager::getInstance()->runDispatchLoopUntil(50);host->closeEditors();instance.reset();host->drainDisposals();host.reset();
        report->setProperty("max_message_gap_ms",pulse.gap);pass("gui_responsive",pulse.gap<1000);pass("completed",true);pass("fully_verified",sounding && restoredSound && pulse.gap<1000);
        if(qa)check(sounding && restoredSound && count>=12000,"large QA native parameter/audio regression");return true;
    }
    catch(const std::exception& error){report->setProperty("completed",false);report->setProperty("fully_verified",false);report->setProperty("failure",juce::String::fromUTF8(error.what()));save();if(text)text<<"FAIL "<<error.what()<<std::endl;return false;}
}

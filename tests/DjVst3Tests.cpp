#include "DjVst3Tests.h"
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/engine/DjEngine.h>
#include <opendaw/model/Diagnostics.h>
#include <future>
#include <iostream>
#include <algorithm>
#include <cmath>
bool runDjVst3Tests(const juce::StringArray& args)
{
    using namespace opendaw;
    try
    {
        const auto check=[](bool v,const std::string& text){if(!v)throw std::runtime_error(text);};
        check(args.size()==3,"DJ VST3 isolated directory and real gain fixture");const auto directory=std::filesystem::u8path(args[1].unquoted().toStdString());std::filesystem::create_directories(directory);
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#if JUCE_WINDOWS
            "OpenDAWPluginScanner.exe"
#else
            "OpenDAWPluginScanner"
#endif
        );check(scanner.existsAsFile(),"existing scanner executable");
        engine::AudioEngine audio;check(audio.prepare(48000),"prepare shared engine");control::CommandService commands(audio,directory/"presets",directory/"samplers");
        auto host=std::make_shared<plugins::Vst3Host>(directory/"catalog",std::filesystem::u8path(scanner.getFullPathName().toStdString()));host->connect(&commands);commands.setPluginController(host.get());audio.setPluginFactory(host);
        struct Cleanup{engine::AudioEngine& audio;control::CommandService& commands;std::shared_ptr<plugins::Vst3Host> host;~Cleanup(){commands.setPluginController(nullptr);host->connect(nullptr);audio.shutdown();audio.setPluginFactory({});host->drainDisposals();}} cleanup{audio,commands,host};
        const auto pumpUntil=[&](const auto& condition,int ms=30000){const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);do{juce::MessageManager::getInstance()->runDispatchLoopUntil(2);if(condition())return true;}while(std::chrono::steady_clock::now()<end);return false;};
        const auto generation=host->generation();const auto path=args[2].unquoted().toStdString();check(host->action({control::PluginActionKind::rescan,0,{path}},commands.snapshot().revision).ok(),"scan exact QA effect through existing registry");
        check(pumpUntil([&]{return host->generation()!=generation && host->scanStatus().find("Scan beendet")!=std::string::npos;}),"isolated registry scan completes");
        const auto catalog=host->catalog();const auto found=std::find_if(catalog.begin(),catalog.end(),[&](const auto& entry){std::error_code ec;return entry.status=="OK" && !entry.description.instrument && std::filesystem::equivalent(std::filesystem::u8path(entry.description.path),std::filesystem::u8path(path),ec) && !ec;});check(found!=catalog.end(),"validated effect at requested path");
        model::PluginSlot slot;slot.id=101;slot.description=found->description;slot.classId=found->classId;slot.inputs=found->description.inputs;slot.outputs=found->description.outputs;host->reservePresetSlot(slot,commands.snapshot().revision);
        const auto create=[&](bool independent){auto job=std::async(std::launch::async,[&]{std::string error;auto processor=independent?host->createIndependentEffect(slot,48000,error,{}):host->create(slot,48000,error,{});if(!processor)throw std::runtime_error(error);return processor;});check(pumpUntil([&]{return job.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;},45000),"native effect creation finishes on existing message owner");return job.get();};
        auto daw=create(false);slot.description.path=(directory/"untrusted-session-path.vst3").string();auto first=create(true),second=create(true);check(daw!=first && daw!=second && first!=second,"three physically independent processors in one VST3 host; session paths resolve through validated identity");
        auto unknown=slot;unknown.classId="00000000000000000000000000000000";unknown.description.key="unvalidated-dj-effect";std::string rejected;check(!host->createIndependentEffect(unknown,48000,rejected,{}) && rejected.find("validated local catalog")!=std::string::npos,"unknown serialized plugin identity never opens its nominated module path");
        const auto baseline=commands.snapshot();std::vector<std::uint8_t> before,after;std::string error;check(daw->captureEffectState(before,error),"capture original DAW effect state");
        const auto parameters=first->effectParameters(0,128);const auto gain=std::find_if(parameters.begin(),parameters.end(),[](const auto& p){return p.name=="Gain";});check(gain!=parameters.end(),"native normalized gain metadata");
        engine::PluginContext context;context.sampleRate=48000;float normal=0,muted=0,doubled=0;
        {diagnostics::RealtimeScope realtime;first->parameter(first->parameterIndex(gain->id),0);second->parameter(second->parameterIndex(gain->id),1);
            for(unsigned n=0;n<2048;++n){float dr=.25f,fr=.25f,sr=.25f;normal=muted=doubled=.25f;context.frame=n;daw->process(normal,dr,context);first->process(muted,fr,context);second->process(doubled,sr,context);}}
        check(std::abs(normal-.25f)<1e-5 && std::abs(muted)<1e-5 && std::abs(doubled-.5f)<1e-5,"independent real VST3 instances produce separate gains");
        check(daw->captureEffectState(after,error) && before==after,"DJ changes leave original DAW binary state unchanged");
        check(commands.snapshot().revision==baseline.revision && commands.snapshot().dirty==baseline.dirty,"no DJ parameter leaks into DAW revision or dirty state");
        const auto statuses=host->statuses();check(statuses.size()==1 && statuses[0].slot==slot.id,"independent DJ instances never enter DAW node/status maps");
        host->releasePresetSlot(slot.id);std::cout<<"DJ VST3 PASS DAW="<<normal<<" DJ_A="<<muted<<" DJ_B="<<doubled<<"\n";return true;
    }
    catch(const std::exception& e){std::cerr<<"DJ VST3 FAILED: "<<e.what()<<"\n";return false;}
}

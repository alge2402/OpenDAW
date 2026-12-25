#include "DeviceThreadTests.h"
#include <opendaw/devices/JuceAudioService.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AudioSettings.h>
#include <opendaw/ui/DspMonitor.h>
#include "DspMcpQa.h"
#if JUCE_WINDOWS
#include <windows.h>
#include <psapi.h>
#endif
#include <array>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace opendaw;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class AssertionLog final : public juce::Logger
{
public:
    AssertionLog():previous_(getCurrentLogger()){setCurrentLogger(this);}
    ~AssertionLog() override {setCurrentLogger(previous_);}
    std::atomic<int> assertions{};
private:
    void logMessage(const juce::String& message) override
    {
        if(message.containsIgnoreCase("Assertion failure"))++assertions;
        juce::Logger::outputDebugString(message);std::cerr<<message<<std::endl;
    }
    juce::Logger* previous_{};
};
template<class F> bool until(F condition,int timeout=4000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);
    do
    {
        if(condition())return true;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(2);
    }while(std::chrono::steady_clock::now()<end);
    return condition();
}
struct Audit
{
    void control(){if(!juce::MessageManager::getInstance()->isThisTheMessageThread())++wrongThread;}
    std::atomic<int> wrongThread{},renders{},liveDevices{},managers{},opens{},xruns{-1};
    std::atomic<bool> fail{},hold{},holding{};
    juce::CriticalSection* callbackLock{};
    bool input{},separate{true},mono{};
    juce::String backend{"Thread QA"};
    int forcedFrames{};
};
// Real AudioDeviceManager, MIDI connection, callback locking and change delivery;
// only the OS audio backend is replaced. The driver renders on a separate thread.
class Device final : public juce::AudioIODevice
{
public:
    Device(const juce::String& name,Audit& audit):AudioIODevice(name,audit.backend),audit_(audit)
    {audit_.control();++audit_.liveDevices;}
    ~Device() override {audit_.control();close();--audit_.liveDevices;}
    juce::StringArray getOutputChannelNames() override {audit_.control();return audit_.mono?juce::StringArray{"Mono"}:juce::StringArray{"Left","Right"};}
    juce::StringArray getInputChannelNames() override {audit_.control();return audit_.input?juce::StringArray{"Mic L","Mic R"}:juce::StringArray{};}
    juce::Array<double> getAvailableSampleRates() override {audit_.control();return {44100,48000};}
    juce::Array<int> getAvailableBufferSizes() override {audit_.control();return {64,128,256};}
    int getDefaultBufferSize() override {audit_.control();return 64;}
    juce::String open(const juce::BigInteger& inputs,const juce::BigInteger& outputs,double rate,int size) override
    {audit_.control();inputs_=inputs;outputs_=outputs;rate_=rate;size_=audit_.forcedFrames?audit_.forcedFrames:size;open_=true;++audit_.opens;return {};}
    void close() override {audit_.control();stop();open_=false;}
    bool isOpen() override {audit_.control();return open_;}
    void start(juce::AudioIODeviceCallback* callback) override
    {
        audit_.control();stop();failed_=false;if(!callback)return;
        callback_=callback;callback_->audioDeviceAboutToStart(this);
        thread_=std::jthread([this](std::stop_token stop)
        {
            std::array<float,256> left{},right{};float* channels[]{left.data(),right.data()};
            std::array<float,256> micL{},micR{};micL.fill(.125f);micR.fill(-.375f);
            const float* inputs[]{micL.data(),micR.data()};
            while(!stop.stop_requested())
            {
                {
                    const juce::ScopedLock lock(*audit_.callbackLock);
                    // A request arriving between two hold reads must not enter
                    // the wait without publishing the matching acknowledgement.
                    if(audit_.hold.load())
                    {
                        audit_.holding.store(true);
                        while(audit_.hold.load() && !stop.stop_requested())std::this_thread::yield();
                    }
                    audit_.holding.store(false);
                    if(audit_.fail.exchange(false))
                    {
                        // The pinned JUCE CallbackMaxSizeEnforcer drops this error.
                        // A driver can stop silently: the service must still notice.
                        callback_->audioDeviceError("Simulated disconnect");failed_=true;break;
                    }
                    const float* activeInputs[]{inputs_[0]?inputs[0]:inputs[1],inputs[1]};
                    callback_->audioDeviceIOCallbackWithContext(activeInputs,inputs_.countNumberOfSetBits(),channels,outputs_.countNumberOfSetBits(),size_,{});
                    ++audit_.renders;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
    }
    void stop() override
    {
        audit_.control();thread_.request_stop();if(thread_.joinable())thread_.join();
        if(auto* callback=std::exchange(callback_,nullptr))callback->audioDeviceStopped();
    }
    bool isPlaying() override {audit_.control();return callback_!=nullptr && !failed_;}
    juce::String getLastError() override {audit_.control();return {};}
    int getCurrentBufferSizeSamples() override {audit_.control();return size_;}
    double getCurrentSampleRate() override {audit_.control();return rate_;}
    int getCurrentBitDepth() override {audit_.control();return 32;}
    juce::BigInteger getActiveOutputChannels() const override {audit_.control();return outputs_;}
    juce::BigInteger getActiveInputChannels() const override {audit_.control();return inputs_;}
    int getOutputLatencyInSamples() override {audit_.control();return 0;}
    int getXRunCount() const noexcept override {return audit_.xruns.load();}
    int getInputLatencyInSamples() override {audit_.control();return 0;}
private:
    Audit& audit_;
    juce::BigInteger outputs_,inputs_;
    double rate_{48000};int size_{64};bool open_{};
    juce::AudioIODeviceCallback* callback_{};
    std::atomic<bool> failed_{};
    std::jthread thread_;
};
class Type final : public juce::AudioIODeviceType
{
public:
    explicit Type(Audit& audit):AudioIODeviceType(audit.backend),audit_(audit){audit_.control();}
    ~Type() override {audit_.control();}
    void scanForDevices() override {audit_.control();}
    juce::StringArray getDeviceNames(bool input=false) const override
    {audit_.control();return input?(audit_.input?(audit_.separate?juce::StringArray{"Microphone","Unsupported pair"}:names):juce::StringArray{}):names;}
    int getDefaultDeviceIndex(bool) const override {audit_.control();return 0;}
    int getIndexOfDevice(juce::AudioIODevice* device,bool) const override
    {audit_.control();return device?names.indexOf(device->getName()):-1;}
    bool hasSeparateInputsAndOutputs() const override {audit_.control();return audit_.separate;}
    juce::AudioIODevice* createDevice(const juce::String& output,const juce::String& input) override
    {audit_.control();if(input=="Unsupported pair" && !output.isEmpty())return nullptr;return names.contains(output) || (output.isEmpty() && audit_.input)?new Device(output.isEmpty()?input:output,audit_):nullptr;}
    void hotplug(juce::StringArray devices){audit_.control();names=std::move(devices);callDeviceChangeListeners();}
private:
    Audit& audit_;
    juce::StringArray names{"Output A","Output B"};
};
class Manager final : public juce::AudioDeviceManager
{
public:
    explicit Manager(Audit& audit):audit_(audit)
    {audit_.control();++audit_.managers;audit_.callbackLock=&getAudioCallbackLock();}
    ~Manager() override {audit_.control();--audit_.managers;}
    void createAudioDeviceTypes(juce::OwnedArray<juce::AudioIODeviceType>& types) override
    {audit_.control();type=new Type(audit_);types.add(type);}
    Type* type{};
private:
    Audit& audit_;
};
struct Fixture
{
    Audit audit;
    engine::AudioEngine engine;
    Manager* manager{};
    std::unique_ptr<devices::JuceAudioService> service;
    Fixture(bool input=false,bool separate=true,bool mono=false)
    {
        audit.input=input;audit.separate=separate;audit.mono=mono;
        auto owned=std::make_unique<Manager>(audit);manager=owned.get();
        service=std::make_unique<devices::JuceAudioService>(engine,std::move(owned));
    }
    void request(engine::DeviceAction action,engine::DevicePhase phase,engine::DeviceConfig config={})
    {
        const auto before=service->state()->requestId;
        check(service->request(action,config),"Request rejected");
        check(service->state()->requestId==before,"Request executed synchronously");
        check(until([&]{return service->state()->requestId>before;}),"Request timed out");
        if(service->state()->phase!=phase)throw std::runtime_error("Unexpected device phase: "+service->state()->error);
        check(audit.wrongThread==0,"Device operation escaped message thread");
    }
    void start(){request(engine::DeviceAction::start,engine::DevicePhase::running);check(engine.telemetry().prepared,"Engine not prepared");}
    void stopped(){check(!engine.telemetry().prepared && !engine.telemetry().playing,"Engine still prepared/playing");}
    void destroyed()
    {
        check(audit.managers==0 && audit.liveDevices==0,"Manager/device lifetime leaked");
        check(audit.wrongThread==0,"Destruction escaped message thread");
        stopped();
        const auto renders=audit.renders.load();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
        check(audit.renders==renders,"Callback survived service destruction");
    }
};
void directSoundTiming()
{
    using enum engine::DeviceAction;
    using enum engine::DevicePhase;
    Fixture fixture;
    fixture.audit.backend="DirectSound";
    engine::DeviceConfig config{"DirectSound","Output A",48000,64,0};
    for (const int frames : {64,128})
    {
        config.bufferSize=frames;
        fixture.request(configure,failed,config);
        check(fixture.audit.opens==0 && fixture.audit.renders==0 &&
              fixture.service->state()->error.find("DirectSound")!=std::string::npos,
              "Unreliable requested geometry is rejected before the callback starts");
    }
    config.bufferSize=256;
    fixture.audit.forcedFrames=128;
    fixture.request(configure,failed,config);
    check(fixture.engine.deviceCallbackStats().calls==0, "Unsafe negotiated geometry is rejected before engine attachment");
    fixture.audit.forcedFrames=0;
    fixture.request(configure,running,config);
    check(until([&]{return fixture.engine.deviceCallbackStats().calls>2;}), "Accepted DirectSound delivers callbacks");
    const auto stats=fixture.engine.deviceCallbackStats();
    check(stats.frames==256 && stats.budgetUs==5333 && fixture.engine.telemetry().sampleRate==48000,
          "Engine timing comes from device geometry and delivered frames");
    const auto project=std::make_shared<model::ProjectState>();
    project->songRegion={0,192,false};
    check(fixture.engine.submitProject(project,15) && fixture.engine.waitForGraph(15,std::chrono::seconds(4)), "Install OUT test graph");
    fixture.engine.setAutoStopAtOut(true);
    fixture.engine.setPlaying(true);
    check(until([&]{return fixture.engine.lastStopReason()==engine::TransportStopReason::outMarker;}) &&
          fixture.engine.telemetry().positionTicks==192, "Sample-clock playback reaches exact OUT");
}
void dspPreferences()
{
    const auto path=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("opendaw-dsp", ".json");
    auto save=[&](const juce::String& value)
    {
        juce::TemporaryFile tmp(path);
        check(tmp.getFile().replaceWithText(value) && tmp.overwriteTargetFileWithTemporary(), "Save DSP preferences");
    };
    struct Remove {juce::File path;~Remove(){path.deleteFile();}} remove{path};
    for (const auto mode:{"SERIAL","AUTO","MANUAL"})
    {
        save(juce::String(R"({"version":1,"offline_mode":"AUTO","vsti":false,"realtime_workers":2,"realtime_mode":")")
             +mode+R"("})");
        Fixture fixture;
        fixture.service->setDspPreferenceFile(path);
        fixture.start();
        const auto expected=juce::String(mode)=="AUTO"?engine::DspMode::automatic:
            juce::String(mode)=="MANUAL"?engine::DspMode::manual:engine::DspMode::serial;
        auto applied=[&]{return fixture.engine.dspStatus().appliedMode==expected &&
            fixture.engine.dspStatus().change==engine::DspChangeState::applied;};
        check(until(applied) && fixture.engine.dspConfiguration().offline.mode==engine::DspMode::automatic &&
            !fixture.engine.dspConfiguration().categories.vst3Instruments, "Restore realtime, offline and category settings");
        fixture.request(engine::DeviceAction::configure,engine::DevicePhase::running,
            {"Thread QA","Output B",44100,128,0});
        check(until(applied) && fixture.engine.telemetry().sampleRate==44100, "Rate, buffer and endpoint change");
        fixture.request(engine::DeviceAction::stop,engine::DevicePhase::closed);
        fixture.start();
        check(until(applied) && fixture.engine.telemetry().prepared, "Restart with restored mode");
        if (expected==engine::DspMode::manual)
        {
            const auto utf8=path.getFullPathName();
            const auto preferences=std::filesystem::path(reinterpret_cast<const char8_t*>(utf8.toRawUTF8()));
            const auto original=std::filesystem::last_write_time(preferences);
            const auto second=std::chrono::floor<std::chrono::seconds>(original);
            const auto tenMillis=std::chrono::milliseconds(10);
            const auto replacement=second+(original==second+tenMillis?tenMillis*2:tenMillis);
            save(R"({"version":1,"realtime_mode":"SERIAL","allow_live_change":true})");
            // POSIX JUCE file timestamps discard subsecond changes. Exercise an
            // atomic replacement in the same wall-clock second on all platforms.
            std::filesystem::last_write_time(preferences,replacement);
            check(until([&]{return fixture.engine.dspStatus().appliedMode==engine::DspMode::serial;}),
                "Reload DSP preferences after a same-second replacement while the device is open");
        }
        fixture.service.reset();
        fixture.destroyed();
    }
}
juce::DialogWindow* dspWindow(const char* contentId)
{
    auto& desktop=juce::Desktop::getInstance();
    for (int i=0;i<desktop.getNumComponents();++i)
        if (auto* dialog=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i)))
            if (dialog->getContentComponent() && dialog->getContentComponent()->findChildWithID(contentId))
                return dialog;
    return nullptr;
}

class Pulse final:private juce::Timer
{
public:
    Pulse(){startTimer(5);}unsigned count{};double maxGap{};
private:
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();if(last_)maxGap=std::max(maxGap,now-last_);last_=now;++count;}
    double last_{};
};

void dspGui()
{
    auto& localization=ui::l10n::Localization::instance();
    check(localization.setLanguage("de-DE"), "German catalog");
    const auto env=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_DSP_GUI_DIR",{});
    const auto output=env.isEmpty()?juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("opendaw-dsp-gui",{}):juce::File(env);
    check(output.createDirectory().wasOk(),"Create DSP GUI evidence directory");
    const auto settings=output.getChildFile("dsp.json");
    check(settings.deleteFile(),"Clear the isolated DSP GUI fixture");
    auto render=[&](juce::Component& content,const char* name,double scale)
    {
        const auto image=content.createComponentSnapshot(content.getLocalBounds(),true,float(scale));
        juce::FileOutputStream stream(output.getChildFile(name));
        check(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk() &&
              image.isValid() && juce::PNGImageFormat{}.writeImageToStream(image,stream),"Save DSP screenshot");
    };

    {
        Fixture fixture;
        fixture.service->setDspPreferenceFile(settings);
        fixture.start();
        control::CommandService commands(fixture.engine);
        commands.setDeviceController(fixture.service.get());
        juce::LookAndFeel_V4 look(juce::LookAndFeel_V4::getDarkColourScheme());
        auto* previousLook=&juce::LookAndFeel::getDefaultLookAndFeel();
        struct RestoreLook {juce::LookAndFeel* previous;~RestoreLook(){juce::LookAndFeel::setDefaultLookAndFeel(previous);}} restore{previousLook};
        juce::LookAndFeel::setDefaultLookAndFeel(&look);
        juce::DocumentWindow main("OpenDAW DSP QA",juce::Colours::black,0);
        auto* editor=new ui::MainComponent(commands);
        main.setContentOwned(editor,false);main.centreWithSize(1100,710);main.setVisible(true);
        auto openMenu=[&](int index,const ui::l10n::Text& label)
        {
            const auto menu=editor->getMenuForIndex(index,editor->getMenuBarNames()[index]);
            for (juce::PopupMenu::MenuItemIterator item(menu);item.next();)
                if (item.getItem().text==label.render())
                {
                    if (item.getItem().action) item.getItem().action();
                    else editor->menuItemSelected(item.getItem().itemID,index);
                    return;
                }
            check(false,"Expected menu entry");
        };
        openMenu(8,ui::l10n::tr("options.audio"));
        check(until([]{return dspWindow("dsp.tab.settings")!=nullptr;}),"Open Audio settings from the menu");
        auto* dialog=dspWindow("dsp.tab.settings");
        auto* content=dialog->getContentComponent();
        const auto find=[](auto&& self,juce::Component& parent,const char* id)->juce::Component*
        {
            if (parent.getComponentID()==id) return &parent;
            for (auto* child:parent.getChildren())
                if (auto* found=self(self,*child,id)) return found;
            return nullptr;
        };
        auto button=[&](const char* id)
        {
            auto* control=dynamic_cast<juce::Button*>(find(find,*content,id));
            check(control && control->onClick,"DSP control");
            return control;
        };
        auto combo=[&](const char* id)
        {
            auto* control=dynamic_cast<juce::ComboBox*>(find(find,*content,id));
            check(control!=nullptr,"DSP combo");
            return control;
        };
        double dpiScale=1.;
#if JUCE_WINDOWS
        const auto dpi=GetDpiForWindow(static_cast<HWND>(dialog->getWindowHandle()));
        check(dpi>=96,"Native settings window DPI");
        const auto wanted=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_DSP_NATIVE_DPI",{}).getIntValue();
        check(!wanted || dpi==unsigned(wanted),"Actual Windows DPI must match the requested test point");
        dpiScale=double(dpi)/96.;
        std::cout<<"NATIVE_DPI "<<dpi<<" JUCE_SCALE "<<juce::Desktop::getInstance().getGlobalScaleFactor()<<std::endl;
#endif
        button("dsp.tab.settings")->onClick();
        const auto rt=combo("dsp.realtime.mode");
        const auto off=combo("dsp.offline.mode");
        const auto workers=combo("dsp.realtime.workers");
        check(rt->getSelectedId()==1 && off->getSelectedId()==1 && !workers->isEnabled(),"SERIAL defaults disable manual workers");
        rt->setSelectedId(3,juce::sendNotificationSync);
        off->setSelectedId(2,juce::sendNotificationSync);
        workers->setSelectedId(2,juce::sendNotificationSync);
        check(button("dsp.apply")->isEnabled(),"Editable configuration before commit");
        button("dsp.cancel")->onClick();
        check(rt->getSelectedId()==1 && !settings.existsAsFile(),"Cancel discards edits");
        rt->setSelectedId(3,juce::sendNotificationSync);workers->setSelectedId(2,juce::sendNotificationSync);
        off->setSelectedId(2,juce::sendNotificationSync);button("dsp.apply")->onClick();
        check(until([&]{return commands.dspStatus().effectiveWorkers==2;}),"Apply live device configuration");
        auto stored=juce::JSON::parse(settings.loadFileAsString());
        check(stored["realtime_mode"]=="MANUAL" && int(stored["realtime_workers"])==2 &&
              stored["offline_mode"]=="AUTO","Persist independent modes in dsp.json");
        button("dsp.defaults")->onClick();
        check(rt->getSelectedId()==1 && off->getSelectedId()==1 && commands.dspStatus().effectiveWorkers==2,
            "Restore Defaults changes the draft");
        button("dsp.apply")->onClick();
        check(until([&]{return commands.dspStatus().appliedMode==engine::DspMode::serial;}),
            "Default mode reaches the running device");
        rt->setSelectedId(3,juce::sendNotificationSync);workers->setSelectedId(4,juce::sendNotificationSync);
        off->setSelectedId(2,juce::sendNotificationSync);button("dsp.apply")->onClick();
        check(until([&]{return commands.dspStatus().effectiveWorkers==4;}),"Update the saved manual worker count");
        auto loopProject=std::make_shared<model::ProjectState>();
        loopProject->songRegion={0,53,true};
        check(commands.installLoadedProject({},loopProject,commands.snapshot().revision).ok(), "Load private loop project");
        const auto revision=commands.snapshot().revision;
        check(until([&]{return fixture.engine.telemetry().activeRevision==revision;}), "Adopt loop project");
        fixture.engine.setPlaying(true);
        rt->setSelectedId(2,juce::sendNotificationSync);
        button("dsp.apply")->onClick();
        check(until([&]{return commands.dspStatus().change==engine::DspChangeState::awaitingStop;}),
            "Pending mode change during playback");
        button("dsp.allow_live")->setToggleState(true,juce::sendNotificationSync);
        button("dsp.apply")->onClick();
        check(until([&]{return commands.dspStatus().appliedMode==engine::DspMode::automatic && fixture.engine.isPlaying();}),
            "Deliberate live switch without restarting the device");
        auto* change=dynamic_cast<juce::Label*>(find(find,*content,"dsp.change"));
        check(change && until([&]{return change->getText()==ui::l10n::tr("dsp.applied").render();}),
            "Settings display the completed live mode change");
        render(*content,"multicore-dsp-settings.png",dpiScale);
        look.setColourScheme(juce::LookAndFeel_V4::getLightColourScheme());
        content->sendLookAndFeelChange();
        render(*content,"multicore-dsp-settings-light.png",dpiScale);
        dialog->closeButtonPressed();
        check(until([]{return !dspWindow("dsp.tab.settings");}),"Close settings");

        const auto automatic=commands.dspConfiguration();
        auto manual=automatic;
        manual.realtime={engine::DspMode::manual,4};
        check(commands.saveDspConfiguration(manual,true) &&
              until([&]{return commands.dspStatus().effectiveWorkers==4;}),"Use an active worker pool for monitor coverage");
        auto* indicator=dynamic_cast<juce::TextButton*>(editor->findChildWithID("dsp.indicator"));
        check(indicator && indicator->isVisible(),"DSP status in the main window");
        const auto discontinuities=fixture.engine.transportDiscontinuity();
        Pulse pulse;
        for (int round=0;round<8;++round)
        {
            if (round==0) openMenu(2,ui::l10n::tr("dsp.monitor"));
            else indicator->onClick();
            check(until([]{return dspWindow("dsp.history")!=nullptr;}),"Open the nonmodal monitor");
            auto* monitor=dspWindow("dsp.history");
            auto* panel=monitor->getContentComponent();
            auto* list=dynamic_cast<juce::ListBox*>(panel->findChildWithID("dsp.workers.list"));
            check(list && until([&]{return list->getRowContainingPosition(10,list->getRowPosition(3,true).getCentreY())==3;}),
                "Monitor shows each worker of an already active pool");
            auto* losses=dynamic_cast<juce::Label*>(panel->findChildWithID("dsp.monitor.losses"));
            check(losses!=nullptr,"Find separate dropouts row");
            fixture.audit.xruns=7;
            check(until([&]{return losses->getText().contains("Treiber-Dropouts 7");}),"Read driver dropouts independently");
            auto* range=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("dsp.history"));
            for (int rangeId:{10,30,60}) range->setSelectedId(rangeId,juce::sendNotificationSync);
            if (round==0) render(*panel,"dsp-monitor-light.png",dpiScale);
            const juce::Component::SafePointer<juce::Component> weakPanel(panel);
            monitor->closeButtonPressed();
            check(!weakPanel && until([]{return !dspWindow("dsp.history");}),
                "Monitor releases the panel and native window after close");
            auto prior=fixture.audit.renders.load();
            check(until([&]{return fixture.audit.renders.load()>prior+2;}),"Device callbacks continue after monitor close");
            std::array<engine::DspCallbackSample,128> closedSamples;
            while (commands.drainDeviceCallbacks(closedSamples)) {}
            prior=fixture.audit.renders.load();
            check(until([&]{return fixture.audit.renders.load()>prior+2;}) && !commands.drainDeviceCallbacks(closedSamples),
                "Closed monitor stops collecting callback samples");
#if JUCE_WINDOWS
            PROCESS_MEMORY_COUNTERS_EX memory{};
            if (K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))
                std::cout<<"DSP_MONITOR_CLOSED "<<round+1<<" WORKING_SET "<<memory.WorkingSetSize
                         <<" PRIVATE_BYTES "<<memory.PrivateUsage<<std::endl;
#endif
        }
        check(pulse.count>=5 && pulse.maxGap<500 && fixture.engine.transportDiscontinuity()>discontinuities,
              "JUCE heartbeat and loop transport advance during monitor polling");
        std::cout<<"DSP_LOOP_GUI_PULSES "<<pulse.count<<" MAX_GAP_MS "<<pulse.maxGap<<std::endl;
        check(commands.saveDspConfiguration(automatic,true) &&
              until([&]{return commands.dspStatus().appliedMode==engine::DspMode::automatic;}),"Restore AUTO before restart");
        check(fixture.engine.telemetry().prepared && fixture.engine.isPlaying(),"UI leaves device and transport running");
        render(*indicator,"dsp-statusleiste.png",dpiScale);
    }
    {
        Fixture restarted;
        restarted.service->setDspPreferenceFile(settings);
        restarted.start();
        check(until([&]{return restarted.engine.dspStatus().appliedMode==engine::DspMode::automatic;}) &&
              restarted.engine.allowsLiveDspChange(),"Reload applied GUI settings after service restart");
    }
}
void dspMcp()
{
    const auto root=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_DSP_MCP_DIR",{});
    check(root.isNotEmpty() && juce::SystemStats::getEnvironmentVariable("OPENDAW_TEST_MODE",{})=="1",
          "DSP MCP fixture requires an isolated test profile");
    const juce::File dir(root);
    Fixture fixture;
    fixture.service->setDspPreferenceFile(dir.getChildFile("dsp.json"));
    fixture.audit.xruns=7;
    fixture.start();
    control::CommandService commands(fixture.engine,dspMcpQa::path(dir.getChildFile("presets")));
    commands.setDeviceController(fixture.service.get());
    const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"MCP DSP fixture"});
    check(track.ok(),"Create the DSP test graph");
    check(until([&]{return commands.engineTelemetry().activeRevision==commands.snapshot().revision;}),"Publish the test graph");
    dspMcpQa::serve(dir,fixture.engine,commands);
}

void initialization()
{
    // Exercise the production constructor and native MIDI broadcaster repeatedly.
    engine::AudioEngine engine;
    for(int n=0;n<5;++n){devices::JuceAudioService service(engine);}
    bool rejected=false;
    std::jthread other([&]{try{devices::JuceAudioService service(engine);}catch(const std::logic_error&){rejected=true;}});
    other.join();check(rejected,"Off-thread construction not rejected before touching JUCE");
    Fixture f;
    std::atomic<bool> accepted{true};
    std::jthread producer([&]{accepted=f.service->request(engine::DeviceAction::start);});producer.join();
    check(!accepted,"Off-thread control request accepted");
    for(int n=0;n<8;++n)check(f.service->request(engine::DeviceAction::rescan),"Queue capacity lost");
    check(!f.service->request(engine::DeviceAction::start),"Unbounded request queue");
    check(f.audit.opens==0,"Request touched backend before message dispatch");
    check(until([&]{return f.service->state()->requestId==8;}),"Queue not drained");
    check(f.service->state()->devices.size()==2,"Rescan missing devices");
    f.start();check(until([&]{return f.audit.renders>3;}),"No live callback");
    f.request(engine::DeviceAction::stop,engine::DevicePhase::closed);f.stopped();
    f.service.reset();f.destroyed();
}
void changes()
{
    Fixture f;f.start();
    f.request(engine::DeviceAction::configure,engine::DevicePhase::running,{"Thread QA","Output B",44100,128,0});
    check(f.service->state()->config.outputDevice=="Output B" && f.engine.telemetry().sampleRate==44100,"Configuration not applied");
    // Native device-list notification: JUCE automatically replaces a lost output.
    f.manager->type->hotplug({"Output A"});
    check(until([&]{return f.service->state()->config.outputDevice=="Output A";}),"Hotplug state not published");
    check(f.service->state()->phase==engine::DevicePhase::running,"Hotplug failed to recover");
    check(f.service->state()->devices.size()==1,"Hotplug device list stale");
    // Spontaneous driver rate/buffer change without an OpenDAW request.
    auto setup=f.manager->getAudioDeviceSetup();setup.sampleRate=48000;setup.bufferSize=64;
    check(f.manager->setAudioDeviceSetup(setup,true).isEmpty(),"Native setup change failed");
    check(until([&]{return f.service->state()->config.sampleRate==48000 && f.service->state()->config.bufferSize==64;}),"Native setup change not published");
    f.audit.fail=true;
    check(until([&]{return f.service->state()->phase==engine::DevicePhase::failed;}),"Driver error not consumed");f.stopped();
    f.start();
    f.manager->type->hotplug({});
    check(until([&]{return f.service->state()->phase==engine::DevicePhase::failed;}),"Loss of all outputs not detected");f.stopped();
    f.manager->type->hotplug({"Output A","Output B"});
    f.request(engine::DeviceAction::configure,engine::DevicePhase::failed,{"Missing backend","Missing",48000,64,0});f.stopped();
    f.start();f.service.reset();f.destroyed();
}
void shutdown()
{
    Fixture f;f.start();check(until([&]{return f.audit.renders>3;}),"No callbacks before shutdown");
    f.audit.hold=true;
    // Do not pump messages while arranging an in-flight callback, so the timer
    // cannot try to remove it before the independent releaser has been started.
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(!f.audit.holding && std::chrono::steady_clock::now()<end)std::this_thread::yield();
    if(!f.audit.holding){f.audit.hold=false;check(false,"No in-flight callback");}
    std::jthread release([&]{std::this_thread::sleep_for(std::chrono::milliseconds(30));f.audit.hold=false;});
    // A queued request, native change delivery and driver error must not retain this.
    check(f.service->request(engine::DeviceAction::configure,{"Thread QA","Output B",44100,128,0}),"Pending request rejected");
    f.manager->sendChangeMessage();f.audit.fail=true;
    f.service.reset();release.join();f.destroyed();
    // Engine may be freed immediately after the adapter, before pending delivery.
    auto engine=std::make_unique<engine::AudioEngine>();
    auto service=std::make_unique<devices::JuceAudioService>(*engine);
    check(service->request(engine::DeviceAction::start),"Queued startup rejected");
    service.reset();engine.reset();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
}
void reopen()
{
    Fixture f;
    for(int n=0;n<20;++n)
    {
        f.start();
        check(until([&]{return f.audit.renders>n;}),"Reopened device did not render");
        f.request(engine::DeviceAction::configure,engine::DevicePhase::running,
            {"Thread QA",n%2?"Output A":"Output B",n%2?48000.0:44100.0,n%2?64:128,0});
        f.request(engine::DeviceAction::rescan,engine::DevicePhase::running);
        f.request(engine::DeviceAction::stop,engine::DevicePhase::closed);f.stopped();
    }
    f.service.reset();f.destroyed();
    for(int n=0;n<10;++n){Fixture next;next.start();next.service.reset();next.destroyed();}
}
juce::TextButton* button(juce::Component& root,const juce::String& text)
{
    if(auto* b=dynamic_cast<juce::TextButton*>(&root);b && b->getButtonText()==text)return b;
    for(auto* child:root.getChildren())if(auto* b=button(*child,text))return b;return nullptr;
}
template<class T> T* childOf(juce::Component& root)
{
    if(auto* v=dynamic_cast<T*>(&root))return v;
    for(auto* child:root.getChildren())if(auto* v=childOf<T>(*child))return v;return nullptr;
}
void inputTest(const juce::String& group)
{
    const auto dir=std::filesystem::current_path()/"out"/"audio-device-recording"/diagnostics::newOperationId();
    std::filesystem::create_directories(dir);
    if(group=="input_pairing")
    {
        Fixture f(true,false);f.request(engine::DeviceAction::rescan,engine::DevicePhase::closed);
        engine::DeviceConfig cfg{"Thread QA","Output A",48000,64,0,"Output B",0,1};
        f.request(engine::DeviceAction::configure,engine::DevicePhase::failed,cfg);
        check(f.service->state()->error.find("desselben")!=std::string::npos,"same-interface backend rejects cross-device pairing");
        cfg.inputDevice="Output A";f.request(engine::DeviceAction::configure,engine::DevicePhase::running,cfg);
        check(f.service->state()->activeInputs.size()==1,"same interface capture opened");
        Fixture separate(true);cfg.inputDevice="Unsupported pair";
        separate.request(engine::DeviceAction::configure,engine::DevicePhase::failed,cfg);
        check(separate.service->state()->error.find("Kombination")!=std::string::npos || separate.service->state()->error.find("kombination")!=std::string::npos,"unavailable pair diagnosed");return;
    }
    Fixture f(true,true,group=="input_gui");
    control::CommandService commands(f.engine);commands.setRecordingDirectory(dir);commands.setDeviceController(f.service.get());
    engine::DeviceConfig cfg{"Thread QA","Output A",44100,128,0,"Microphone",0,2,group=="input_gui"?1:2};
    f.request(engine::DeviceAction::rescan,engine::DevicePhase::closed);
    check(f.audit.opens==0,"input enumeration never opens device");
    check(std::any_of(f.service->state()->devices.begin(),f.service->state()->devices.end(),[](const auto& d){return d.input && d.inputs.size()==2 && d.separateInputsAndOutputs;}),"input capabilities enumerated");
    f.request(engine::DeviceAction::configure,engine::DevicePhase::running,cfg);
    const auto track=commands.execute(control::AddTrack{model::TrackKind::audio,"Synthetic microphone"});check(track.ok(),"audio track");
    check(until([&]{return f.engine.telemetry().activeRevision==commands.snapshot().revision;}),"callback adopted graph");
    std::unique_ptr<juce::DocumentWindow> window;ui::MainComponent* view=nullptr;Pulse pulse;
    if(group=="input_gui")
    {
        window=std::make_unique<juce::DocumentWindow>("OpenDAW Audio Recording QA",juce::Colours::black,0);
        view=new ui::MainComponent(commands,dir/"workspace.xml");window->setContentOwned(view,true);window->centreWithSize(1280,820);window->setVisible(true);
        auto* arranger=childOf<ui::ArrangerView>(*view);check(arranger!=nullptr,"arranger visible");arranger->selectTrack(track.id);
        auto* arm=button(*view,"Arm Audio");check(arm && arm->isEnabled(),"audio track arm UI enabled");arm->onClick();
        check(commands.audioRecordingStatus().armedTrack==track.id && !commands.audioRecordingStatus().monitor,"UI arm and monitor default");
        auto* rec=button(*view,"Record");check(rec && rec->isEnabled(),"transport Record ready");rec->onClick();
        ui::AudioSettings settings(commands);check(settings.getHeight()>=500,"input settings layout");
    }
    else
    {
        check(commands.execute(control::SetRecordArm{track.id}).ok(),"arm audio");
        check(commands.configureAudioRecording(track.id,0,2,false).ok(),"stereo input");
        check(commands.execute(control::Record{}).ok(),"record audio");
    }
    auto poll=[&]{if(!view){commands.pollImports();commands.pollAudioRecording();}};
    check(until([&]{poll();return commands.audioRecordingStatus().capture.capturedFrames>=(view?65536u:4096u);}),"native adapter forwards non-silent input");
    check(commands.audioRecordingStatus().capture.sampleRate==44100,"actual callback sample rate recorded");
    if(view)
    {
        const auto snapshot=view->createComponentSnapshot(view->getLocalBounds());juce::File file(juce::String((dir/"audio-recording-active.png").wstring().c_str()));
        juce::FileOutputStream output(file);juce::PNGImageFormat png;check(output.openedOk() && png.writeImageToStream(snapshot,output),"active recording screenshot");
    }
    if(group=="input_loss")
    {f.audit.fail=true;check(until([&]{return f.service->state()->phase==engine::DevicePhase::failed;}),"driver disconnect detected");}
    else if(view){auto* stop=button(*view,"Stop");check(stop!=nullptr,"Stop UI");stop->onClick();}
    else check(commands.execute(control::Stop{}).ok(),"stop");
    check(until([&]{poll();return !commands.audioRecordingStatus().busy;}),"writer and background waveform finish");
    const auto status=commands.audioRecordingStatus();check(status.clipId!=0,"recorded normal clip committed");
    check(status.capture.error==(group=="input_loss"?engine::RecordingError::inputLost:engine::RecordingError::none),"device loss status");
    const auto wave=engine::readWaveFile(status.file);check(wave.ok() && wave.audio->frames>=4096,"WAV finalized");
    check(wave.audio->samples[0]==.125f && (wave.audio->channels==1 || wave.audio->samples[1]==-.375f),"real callback input samples stored");
    if(view)
    {
        check(until([&]{auto* a=childOf<ui::ArrangerView>(*view);return a && a->hasSelectedClip();}),"new clip automatically selected in arranger");
        check(until([&]
        {
            const auto build=f.engine.buildStatus();if(build->building || build->revision!=commands.snapshot().revision)return false;
            for(const auto& c:build->audioClips)if(c.clipId==status.clipId)return c.error.empty() && c.peaks[1][1]>.01f;return false;
        }),"background graph publishes recorded waveform");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(80); // Deliver the existing waveform-view refresh.
        const auto image=view->createComponentSnapshot(view->getLocalBounds());juce::File file(juce::String((dir/"audio-recording-gui.png").wstring().c_str()));
        juce::FileOutputStream output(file);check(output.openedOk(),"GUI artifact");juce::PNGImageFormat png;check(png.writeImageToStream(image,output),"GUI screenshot");
        check(pulse.count>=5 && pulse.maxGap<500,"GUI heartbeat responsive through recording and finalization");
        std::cout<<"recording_gui_pulses="<<pulse.count<<" max_gap_ms="<<pulse.maxGap<<" screenshot="<<file.getFullPathName()<<std::endl;
        window.reset();
    }
    if(group=="input_recording")
    {
        cfg.sampleRate=48000;cfg.bufferSize=64;cfg.inputStart=1;cfg.inputChannels=1;
        f.request(engine::DeviceAction::configure,engine::DevicePhase::running,cfg);
        check(commands.configureAudioRecording(track.id,0,1,false).ok(),"second input route");
        check(until([&]{return commands.audioRecordingStatus().ready;}),"rate-change graph ready");
        check(commands.execute(control::Record{}).ok(),"second physical input mono recording");
        check(until([&]{poll();return commands.audioRecordingStatus().capture.capturedFrames>=2048;}),"mono 48k callback captured");
        check(commands.execute(control::Stop{}).ok(),"second native Stop");check(until([&]{poll();return !commands.audioRecordingStatus().busy;}),"second native finalized");
        const auto second=engine::readWaveFile(commands.audioRecordingStatus().file);
        check(second.ok() && second.audio->channels==1 && second.audio->sampleRate==48000 && second.audio->samples[0]==-.375f,"selected physical channel and actual changed rate/buffer");
    }
    commands.setDeviceController(nullptr);f.service.reset();f.destroyed();
}
}
bool runDeviceThreadTests(const juce::String& group)
{
    AssertionLog log;
    try
    {
        if(group=="initialization")initialization();
        else if(group=="changes")changes();
        else if(group=="shutdown")shutdown();
        else if(group=="reopen")reopen();
        else if(group=="directsound_timing")directSoundTiming();
        else if(group=="dsp_preferences")dspPreferences();
        else if(group=="dsp_gui")dspGui();
        else if(group=="dsp_mcp")dspMcp();
        else if(group.startsWith("input_"))inputTest(group);
        else check(false,"Unknown device test group");
        check(log.assertions==0,"JUCE assertion logged during device lifecycle");
        std::cout<<"PASS devices."<<group<<std::endl;return true;
    }
    catch(const std::exception& error){std::cerr<<"FAIL devices."<<group<<": "<<error.what()<<std::endl;return false;}
}

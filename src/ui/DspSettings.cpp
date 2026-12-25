#include <opendaw/ui/DspSettings.h>
#include <opendaw/ui/DspMonitor.h>

namespace opendaw::ui
{
namespace
{
juce::String count(unsigned n) {return n ? juce::String(n) : juce::String::fromUTF8("—");}
}

DspSettingsPanel::ModeControls::ModeControls(const char* label, const char* id)
    : heading({},l10n::tr(label))
{
    mode.addItemList({"SERIAL","AUTO","MANUAL"},1);
    mode.setComponentID(juce::String(id)+".mode");
    workers.setComponentID(juce::String(id)+".workers");
    mode.setTitle(l10n::tr("dsp.mode"));
    workers.setTitle(l10n::tr("dsp.workers"));
    heading.setFont(juce::FontOptions(16.f,juce::Font::bold));
}

engine::DspModeConfig DspSettingsPanel::ModeControls::value() const
{
    return {static_cast<engine::DspMode>(std::max(0, mode.getSelectedId()-1)),
            static_cast<unsigned>(std::max(0,workers.getSelectedId()))};
}

void DspSettingsPanel::ModeControls::load(engine::DspModeConfig config,unsigned limit)
{
    if (workers.getNumItems()!=int(limit))
    {
        workers.clear(juce::dontSendNotification);
        for (unsigned n=1;n<=limit;++n)
            workers.addItem(juce::String(n),int(n));
    }
    mode.setSelectedId(1+int(config.mode),juce::dontSendNotification);
    workers.setSelectedId(limit ? int(std::clamp(config.manualWorkers,1u,limit)) : 0,juce::dontSendNotification);
}

void DspSettingsPanel::ModeControls::resized(juce::Rectangle<int> area)
{
    heading.setBounds(area.removeFromTop(25));
    auto controls=area.removeFromTop(33);
    modeLabel.setBounds(controls.removeFromLeft(136));
    mode.setBounds(controls.removeFromLeft(125).reduced(2,2));
    controls.removeFromLeft(12);
    workerLabel.setBounds(controls.removeFromLeft(114));
    workers.setBounds(controls.removeFromLeft(90).reduced(2,2));
    active.setBounds(area.removeFromTop(42));
}

DspSettingsPanel::DspSettingsPanel(control::CommandService& commands)
    : commands_(commands),capabilities_(commands.dspCapabilities())
{
    viewport_.setViewedComponent(&body_,false);
    viewport_.setScrollBarsShown(true,false);
    addAndMakeVisible(viewport_);
    for (auto* component : std::initializer_list<juce::Component*>{
        &system_,&hardware_,&device_,&change_,&categories_,&clips_,&sampler_,&soundFont_,&vsti_,&fx_,
        &live_,&apply_,&cancel_,&defaults_})
        body_.addAndMakeVisible(component);
    for (auto* section : {&realtime_,&offline_})
    {
        for (auto* component : std::initializer_list<juce::Component*>{
            &section->heading,&section->modeLabel,&section->workerLabel,&section->mode,&section->workers,&section->active})
            body_.addAndMakeVisible(component);
        section->mode.onChange=[this]{refresh();};
        section->workers.onChange=[this]{refresh();};
    }
    for (auto* flag : {&clips_,&sampler_,&soundFont_,&vsti_,&fx_,&live_})
        flag->onClick=[this]{refresh();};
    system_.setFont(juce::FontOptions(16.f,juce::Font::bold));
    categories_.setFont(juce::FontOptions(16.f,juce::Font::bold));
    hardware_.setText(l10n::tr("dsp.cpu",{{"cpu",juce::SystemStats::getCpuModel()},
        {"physical",count(capabilities_.physicalCores)},{"logical",count(capabilities_.logicalProcessors)},
        {"groups",count(capabilities_.processorGroups)},{"coresFree",count(capabilities_.availableCores)},
        {"logicalFree",count(capabilities_.availableProcessors)},{"groupsFree",count(capabilities_.availableGroups)}}),
        juce::dontSendNotification);
    change_.setComponentID("dsp.change");
    apply_.setComponentID("dsp.apply");cancel_.setComponentID("dsp.cancel");
    defaults_.setComponentID("dsp.defaults");live_.setComponentID("dsp.allow_live");
    apply_.onClick=[this]
    {
        saveFailed_=!commands_.saveDspConfiguration(draft(),live_.getToggleState());
        if (!saveFailed_) revert();
        refresh();
    };
    cancel_.onClick=[this]{revert();refresh();};
    defaults_.onClick=[this]{saveFailed_=false;load({},false);refresh();};
    revert();
    refresh();
}

void DspSettingsPanel::load(engine::DspConfiguration cfg,bool allow)
{
    realtime_.load(cfg.realtime,capabilities_.realtimeWorkerLimit);
    offline_.load(cfg.offline,capabilities_.offlineWorkerLimit);
    const auto& c=cfg.categories;
    clips_.setToggleState(c.audioTracks,juce::dontSendNotification);
    sampler_.setToggleState(c.sampler,juce::dontSendNotification);
    soundFont_.setToggleState(c.soundFont,juce::dontSendNotification);
    vsti_.setToggleState(c.vst3Instruments,juce::dontSendNotification);
    fx_.setToggleState(c.vst3Effects,juce::dontSendNotification);
    live_.setToggleState(allow,juce::dontSendNotification);
}

engine::DspConfiguration DspSettingsPanel::draft() const
{
    return {realtime_.value(),offline_.value(),{clips_.getToggleState(),sampler_.getToggleState(),
        soundFont_.getToggleState(),vsti_.getToggleState(),fx_.getToggleState()}};
}

void DspSettingsPanel::revert()
{
    saveFailed_=false;
    load(commands_.dspConfiguration(),commands_.allowsLiveDspChange());
    saved_=draft();
    savedLive_=live_.getToggleState();
}

void DspSettingsPanel::refresh()
{
    const auto cfg=draft();
    const auto status=commands_.dspStatus();
    const auto device=commands_.deviceState();
    const auto pcm=commands_.deviceCallbackStats();
    const auto streamActive=device && device->phase==engine::DevicePhase::running;
    device_.setText(streamActive ? l10n::tr("dsp.geometry",{
        {"rate",juce::String(device->config.sampleRate,0)},{"frames",juce::String(device->config.bufferSize)},
        {"budget",juce::String(pcm.budgetUs ? pcm.budgetUs/1000.0 :
            device->config.sampleRate>0 ? 1000.*device->config.bufferSize/device->config.sampleRate : 0.,2)}})
        : l10n::tr("dsp.device_closed"),juce::dontSendNotification);
    realtime_.workers.setEnabled(cfg.realtime.mode==engine::DspMode::manual && capabilities_.realtimeWorkerLimit>0);
    offline_.workers.setEnabled(cfg.offline.mode==engine::DspMode::manual && capabilities_.offlineWorkerLimit>0);
    realtime_.active.setText(l10n::tr("dsp.current",{{"requested",dspModeName(status.requestedMode)},
        {"active",dspModeName(status.appliedMode)},{"workers",juce::String(status.effectiveWorkers)}}),juce::dontSendNotification);
    const auto rate=engine::AudioExportOptions{}.sampleRate;
    const auto preview=commands_.estimateOfflineDspWorkers(cfg,rate);
    const auto measured=commands_.effectiveOfflineDspWorkers();
    const auto expected=l10n::tr("dsp.offline_estimate",{{"workers",juce::String(preview)},{"rate",juce::String(rate)}});
    offline_.active.setText(measured<0 ? expected : expected + "\n" +
        l10n::tr("dsp.offline_measured",{{"workers",juce::String(measured)}}),juce::dontSendNotification);
    change_.setText(l10n::tr(saveFailed_?"dsp.save_failed":dspChangeLabel(status.change)),juce::dontSendNotification);
    const bool dirty=cfg!=saved_ || live_.getToggleState()!=savedLive_;
    apply_.setEnabled(dirty);
    cancel_.setEnabled(dirty || saveFailed_);
}

void DspSettingsPanel::timerCallback()
{
    const bool dirty=draft()!=saved_ || live_.getToggleState()!=savedLive_;
    auto external=commands_.dspConfiguration();
    if (capabilities_.realtimeWorkerLimit)
        external.realtime.manualWorkers=std::clamp(external.realtime.manualWorkers,1u,capabilities_.realtimeWorkerLimit);
    else external.realtime.manualWorkers=0;
    if (capabilities_.offlineWorkerLimit)
        external.offline.manualWorkers=std::clamp(external.offline.manualWorkers,1u,capabilities_.offlineWorkerLimit);
    else external.offline.manualWorkers=0;
    if (!dirty && (external!=saved_ || commands_.allowsLiveDspChange()!=savedLive_))
        revert();
    refresh();
}

void DspSettingsPanel::visibilityChanged()
{
    if (isShowing()) {timerCallback();startTimerHz(5);}
    else stopTimer();
}

void DspSettingsPanel::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void DspSettingsPanel::resized()
{
    viewport_.setBounds(getLocalBounds());
    body_.setSize(std::max(540,getWidth()-viewport_.getScrollBarThickness()),556);
    auto area=body_.getLocalBounds().reduced(18,10);
    system_.setBounds(area.removeFromTop(28));
    hardware_.setBounds(area.removeFromTop(67));
    device_.setBounds(area.removeFromTop(26));
    area.removeFromTop(10);
    realtime_.resized(area.removeFromTop(100));
    offline_.resized(area.removeFromTop(100));
    categories_.setBounds(area.removeFromTop(26));
    for (const auto& pair : {std::pair{&clips_,&sampler_},std::pair{&soundFont_,&vsti_},std::pair{&fx_,&live_}})
    {
        auto row=area.removeFromTop(32);
        pair.first->setBounds(row.removeFromLeft(row.getWidth()/2));
        pair.second->setBounds(row);
    }
    change_.setBounds(area.removeFromTop(40));
    auto buttons=area.removeFromTop(36);
    defaults_.setBounds(buttons.removeFromLeft(190).reduced(3));
    apply_.setBounds(buttons.removeFromRight(110).reduced(3));
    cancel_.setBounds(buttons.removeFromRight(110).reduced(3));
}
}

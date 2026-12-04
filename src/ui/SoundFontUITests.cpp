#include <opendaw/ui/InstrumentBrowser.h>
#include <iostream>
namespace opendaw::ui
{
bool InstrumentBrowser::runRealBankTest(control::CommandService& commands,engine::AudioEngine& audio,const std::filesystem::path& path,const std::filesystem::path& dir,bool defaultPreparation)
{
    auto check=[](bool b,const char* why){if(!b)std::cerr<<"FAIL SoundFont UI: "<<why<<'\n';return b;};
    const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"Real SoundFont"}).id;
    if(!check(track && audio.prepare(48000),"Prepare MIDI track"))return false;
    InstrumentBrowser browser(commands);
    struct Window:juce::DocumentWindow{Window():DocumentWindow("SoundFont QA",juce::Colours::black,closeButton){setUsingNativeTitleBar(true);}void closeButtonPressed()override{setVisible(false);}} window;
    window.setContentNonOwned(&browser,true);window.centreWithSize(browser.getWidth(),browser.getHeight());window.setVisible(true);
    // Complete initial native-window/font painting before measuring the load
    // operation itself. Startup painting is a separate GUI workload.
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    struct Heartbeat:juce::Timer
    {
        double previous=juce::Time::getMillisecondCounterHiRes(),maxGap{};int ticks{};
        void timerCallback()override{auto now=juce::Time::getMillisecondCounterHiRes();maxGap=std::max(maxGap,now-previous);previous=now;++ticks;}
    } heartbeat;
    heartbeat.startTimer(5);
    if(defaultPreparation)
    {
        std::filesystem::create_directories(dir);const auto started=juce::Time::getMillisecondCounterHiRes();
        if(!check(commands.configureDefaultSoundFont(dir/"default-preference.txt",path),"Configure startup default"))return false;
        if(!check(juce::Time::getMillisecondCounterHiRes()-started<250,"Startup queues preparation without waiting for decoding"))return false;
        const auto limit=started+60000;
        while(commands.defaultSoundFont().phase==control::DefaultFontPhase::loading && juce::Time::getMillisecondCounterHiRes()<limit)
        {juce::MessageManager::getInstance()->runDispatchLoopUntil(5);browser.refreshDefaultFont();}
        const auto standard=commands.defaultSoundFont();
        if(!check(standard.bank!=nullptr && heartbeat.ticks>0 && heartbeat.maxGap<250,"Default preparation GUI heartbeat"))return false;
        std::cout<<"default_font_startup_heartbeat_max_ms="<<heartbeat.maxGap<<" ticks="<<heartbeat.ticks<<'\n';
        browser.defaultAutomatic_.setToggleState(false,juce::sendNotificationSync);
        if(!check(!commands.defaultSoundFont().settings.automatic,"GUI automatic assignment toggle"))return false;
        browser.defaultAutomatic_.setToggleState(true,juce::sendNotificationSync);
        if(!check(commands.defaultSoundFont().settings.automatic,"GUI automatic assignment re-enable"))return false;
    }
    browser.beginFontFileLoad(path,0,commands.snapshot().revision);
    const auto end=juce::Time::getMillisecondCounterHiRes()+60000;
    bool ready=false;
    while(juce::Time::getMillisecondCounterHiRes()<end)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        const auto build=commands.audioBuildStatus();
        if(!browser.pendingFont_ && build->revision==commands.snapshot().revision && !build->building && !build->fonts.empty())
        {browser.refresh();ready=build->fonts[0].error.empty();break;}
    }
    heartbeat.stopTimer();
    if(!check(ready && !browser.presets_.empty() && heartbeat.ticks>0,"Background load and actual browser preset list"))return false;
    std::cout<<"soundfont_gui_heartbeat_max_ms="<<heartbeat.maxGap<<" ticks="<<heartbeat.ticks<<" presets="<<browser.presets_.size()<<'\n';
    if(!check(heartbeat.maxGap<250,"GUI heartbeat during large decode and graph handoff"))return false;
    browser.category_.setSelectedId(13,juce::sendNotificationSync);
    const auto drumCount=std::count_if(browser.presets_.begin(),browser.presets_.end(),[](auto& p){return instruments::isPercussionPreset(p);});
    if(!check(drumCount>0 && browser.visible_.size()==std::size_t(drumCount) && std::all_of(browser.visible_.begin(),browser.visible_.end(),[](auto& p){return instruments::isPercussionPreset(p);}),"Percussion category includes named bank-120 kit aliases"))return false;
    browser.category_.setSelectedId(1,juce::sendNotificationSync);
    auto choose=[&](int bank,int program)
    {
        for(std::size_t p=0;p<browser.visible_.size();++p)if(browser.visible_[p].bank==bank && browser.visible_[p].program==program)
        {browser.preset_.setSelectedId(int(p+1),juce::dontSendNotification);browser.assign_.onClick();return true;}
        return false;
    };
    for(auto program:{0,40})
    {
        if(!check(choose(0,program) && audio.waitForGraph(commands.snapshot().revision,std::chrono::seconds(30)),"Choose actual piano/violin presets"))return false;
        // Offline graph waits do not dispatch the browser's refresh timer.
        browser.refresh();
        std::array<float,256> l{},r{};audio.render(l.data(),r.data(),256);audio.sendLiveMidi(track,0x90,60,100,1);double peak=0;
        for(int block=0;block<40;++block){audio.render(l.data(),r.data(),256);for(auto x:l)peak=std::max(peak,double(std::abs(x)));}
        if(!check(peak>1e-6 && audio.telemetry().fontFallbackStarts==0,"Assigned browser preset generates SoundFont audio"))return false;
        audio.panicLiveMidi();audio.render(l.data(),r.data(),256);
    }
    std::filesystem::create_directories(dir);juce::FileOutputStream stream(juce::File(juce::String((dir/"browser.png").u8string().c_str())));
    juce::PNGImageFormat png;if(!check(stream.openedOk() && png.writeImageToStream(browser.createComponentSnapshot(browser.getLocalBounds()),stream),"Browser screenshot"))return false;
    window.clearContentComponent();std::cout<<"PASS real SoundFont browser selection and audio\n";return true;
}
}

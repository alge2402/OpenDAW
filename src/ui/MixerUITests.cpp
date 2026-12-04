#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/ChannelEffectsView.h>
#include <iostream>
namespace opendaw::ui
{
bool MainComponent::runMixerAutomationSmokeTest(engine::AudioEngine& audio,const std::filesystem::path& path)
{
    auto check=[](bool ok,const char* text){if(!ok)std::cerr<<"Mixer workspace: "<<text<<'\n';return ok;};
    auto snapshot=[&](juce::Component& component,const char* name)
    {
        const auto destination=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});if(destination.isEmpty())return true;
        juce::File dir(destination);if(!dir.createDirectory().wasOk())return false;juce::FileOutputStream out(dir.getChildFile(name));if(!out.openedOk() || !out.setPosition(0) || !out.truncate().wasOk())return false;juce::PNGImageFormat format;return format.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()),out);
    };
    const auto wave=engine::readWaveFile(path);if(!check(wave.ok(),"Offline WAV fixture"))return false;
    const auto track=dispatch(control::AddTrack{model::TrackKind::audio,"Automated Audio"}).id;
    auto utf=path.u8string();const std::string source(reinterpret_cast<const char*>(utf.data()),utf.size());
    if(!dispatch(control::AttachAudioClip{track,{0,"Real stereo source",{1,1,0},1,wave.audio->sampleRate,wave.audio->channels,wave.audio->frames,source}}).ok())return false;
    for(int n=0;n<12;++n)if(!dispatch(control::AddTrack{model::TrackKind::midi,"Instrument "+std::to_string(n+1)}).ok())return false;
    showChannelAutomation(track);auto* trackAutomation=arranger_.automationEditorForTest(track);
    if(!check(trackAutomation && trackAutomation->getWidth()>184 && trackAutomation->runSmokeTest(track),"Create, preview, move, copy and delete automation points in the actual inline editor"))return false;
    ChannelEffectsView effects(commands_,track);effects.onCommand=[this](const control::Command& c){return dispatch(c);};if(!check(effects.runSmokeTest(),"Insert metadata editor"))return false;
    if(!snapshot(effects,"channel-inserts.png"))return false;
    if(!check(mixer_.runAutomationSmokeTest(audio,track),"Mixer Read/Write and effective parameter synchronization"))return false;
    for(const auto action:{compactMixer,expandedMixer,toggleMixer,toggleMixer}){menuItemSelected(action,2);if(!check(hasValidLayout(),"Mixer menu/layout"))return false;}
    mixerResize_.onBegin();const auto before=commands_.snapshot().revision;const auto dirty=commands_.snapshot().dirty;const auto projectLayout=commands_.mixerLayout();
    mixerResize_.onResize(36,false);if(!check(commands_.snapshot().revision==before,"Resize preview does not edit song"))return false;
    mixerResize_.onResize(36,true);
    if(!check(commands_.snapshot().revision==before && commands_.snapshot().dirty==dirty && commands_.mixerLayout()==projectLayout,"Committed UI resize preserves project revision, dirty flag and legacy layout"))return false;
    if(!check(commands_.dawViewPreferences().mixerHeight==juce::jlimit(180,900,resizeStartHeight_+36),"Committed UI resize stores the actual preference"))return false;
    // Retain the original one-edit assertion for the supported project-layout
    // command. The new splitter intentionally edits only UI preferences.
    auto legacyResize=projectLayout;legacyResize.height=projectLayout.height<864?projectLayout.height+36:projectLayout.height-36;
    if(!dispatch(control::MixerTransaction{{control::SetMixerLayout{legacyResize}}}).ok())return false;
    if(!check(commands_.snapshot().revision==before+1,"Resize commits one layout edit"))return false;
    if(!audio.waitForGraph(commands_.snapshot().revision))return false;dispatch(control::Seek{900});dispatch(control::Play{});std::array<float,4096> l{},r{};audio.render(l.data(),r.data(),4096);mixer_.updateLive();
    trackAutomation=arranger_.automationEditorForTest(track);if(!check(trackAutomation && trackAutomation->channel()==track,"Inline automation editor retains the selected channel"))return false;
    if(!snapshot(*this,"mixer-expanded.png"))return false;
    if(const auto destination=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});destination.isNotEmpty()){juce::FileOutputStream out(juce::File(destination).getChildFile("mixer-dpi2.png"));juce::PNGImageFormat png;if(!out.openedOk() || !out.setPosition(0) || !out.truncate().wasOk() || !png.writeImageToStream(createComponentSnapshot(getLocalBounds(),true,2.0f),out))return false;}
    menuItemSelected(compactMixer,2);if(!snapshot(*this,"mixer-compact.png"))return false;menuItemSelected(expandedMixer,2);
    const auto revision=commands_.snapshot().revision;for(const auto workspace:{control::Workspace::pattern,control::Workspace::groups,control::Workspace::session,control::Workspace::classic}){setWorkspace(workspace,false);if(!check(commands_.snapshot().revision==revision && commands_.snapshot().playing,"Workspace preserves ongoing playback"))return false;}
    dispatch(control::Stop{});audio.render(l.data(),r.data(),64);return true;
}
}

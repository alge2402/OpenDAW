#include <opendaw/ui/MainComponent.h>
#include <iostream>
namespace opendaw::ui
{
namespace
{
bool snapshot(juce::Component& component,const char* name)
{
    const auto path=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});if(path.isEmpty())return true;juce::File dir(path);if(!dir.createDirectory().wasOk())return false;juce::FileOutputStream out(dir.getChildFile(name));if(!out.openedOk() || !out.setPosition(0) || !out.truncate().wasOk())return false;juce::PNGImageFormat png;return png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()),out);
}
}
bool InstrumentBrowser::runSmokeTest(const std::filesystem::path& path)
{
    auto check=[](bool b,const char* text){if(!b)std::cerr<<"Instrument UI: "<<text<<'\n';return b;};
    auto wait=[&](std::uint64_t minimumSerial=0){for(int i=0;i<600;++i){const auto b=commands_.audioBuildStatus();if(b->revision==commands_.snapshot().revision && b->serial>=minimumSerial && !b->building){refresh();return true;}juce::Thread::sleep(5);}return false;};
    auto loaded=edit(control::LoadSoundFont{path,"SF2 QA"});if(!check(loaded.ok(),"Load command"))return false;fontId_=loaded.id;revision_=~std::uint64_t{};if(!check(wait() && presets_.size()==130,"Asynchronous SF2 metadata"))return false;
    category_.setSelectedId(13,juce::sendNotificationSync);if(!check(visible_.size()==1 && visible_[0].bank==128,"Drums category"))return false;
    category_.setSelectedId(2,juce::sendNotificationSync);if(!check(!visible_.empty() && targetId_!=0,"Piano category and target"))return false;assign_.onClick();if(!check(commands_.tracks().items[0].instrument.kind==model::InstrumentKind::soundFont,"Assign preset to sound track"))return false;
    sine_.onClick();if(!check(commands_.tracks().items[0].instrument.kind==model::InstrumentKind::sine,"Explicit sine fallback"))return false;
    unload_.onClick();if(!check(commands_.soundFonts().items.empty(),"Unload through API"))return false;
    auto sf3=path;sf3.replace_extension("sf3");loaded=edit(control::LoadSoundFont{sf3,"SF3 QA"});if(!check(loaded.ok(),"SF3 command"))return false;fontId_=loaded.id;revision_=~std::uint64_t{};if(!check(wait() && presets_.size()==130,"SF3 browser presets"))return false;assign_.onClick();if(!wait())return false;
    const auto missingPath=path.parent_path()/"browser-missing.sf3";
    std::filesystem::copy_file(sf3,missingPath,std::filesystem::copy_options::overwrite_existing);
    if(!check(acceptFontFile(missingPath).ok() && wait() && fonts_.size()==2,"Multiple user-selected banks in browser"))return false;
    assign_.onClick();if(!wait())return false;
    const auto retainedId=fontId_;const auto retainedPreset=commands_.tracks().items[0].instrument;
    std::filesystem::remove(missingPath);
    const auto nextSerial=commands_.audioBuildStatus()->serial+1;reload_.onClick();
    if(!check(wait(nextSerial) && relink_.isEnabled() && relink_.getButtonText()=="Datei neu zuordnen..." && preset_.getNumItems()==0,"Missing file offers reassignment and sine fallback"))return false;
    if(!snapshot(*this,"instrument-browser-missing.png"))return false;
    const auto beforeRelink=commands_.snapshot().revision;
    if(!check(acceptFontFile(sf3,retainedId,beforeRelink-1).error==control::Error::staleRevision && commands_.snapshot().revision==beforeRelink,"Stale dialog result cannot relink another project/revision"))return false;
    if(!check(acceptFontFile(sf3,retainedId).ok() && wait() && fontId_==retainedId && fonts_.size()==2 && presets_.size()==130 && commands_.tracks().items[0].instrument==retainedPreset,"Relink through file-selection handler preserves preset and library ID"))return false;
    if(!check(relink_.getButtonText()=="Datei austauschen...","Available file supports replacement"))return false;
    const auto beforeFailedSelection=commands_.snapshot().revision;
    const auto badPath=path.parent_path()/"browser-invalid.sf2";
    {juce::File bad(juce::String(badPath.u8string().c_str()));if(!bad.replaceWithText("not a soundfont"))return false;}
    beginFontFileLoad(badPath,retainedId,beforeFailedSelection);
    for(int i=0;pendingFont_ && i<600;++i){timerCallback();juce::Thread::sleep(5);}
    if(!check(!pendingFont_ && commands_.snapshot().revision==beforeFailedSelection
        && commands_.tracks().items[0].instrument==retainedPreset && status_.getText().contains("bleibt erhalten"),"Invalid asynchronous selection preserves the existing instrument and displays a useful error"))return false;
    beginFontFileLoad(sf3,retainedId,beforeFailedSelection);
    for(int i=0;pendingFont_ && i<600;++i){timerCallback();juce::Thread::sleep(5);}
    if(!check(!pendingFont_ && wait(),"Valid asynchronous selection commits and rebuilds graph"))return false;
    return snapshot(*this,"instrument-browser.png");
}
bool SessionView::runSmokeTest(engine::AudioEngine& audio)
{
    auto check=[](bool b,const char* text){if(!b)std::cerr<<"Session UI: "<<text<<'\n';return b;};
    name_.setText("Intro",false);create_.onClick();assign_.onClick();if(!check(rows_.size()==1 && selectedSlot(),"Create scene and reference slot"))return false;const auto slot=selectedSlot()->id;
    duplicate_.onClick();if(!check(rows_.size()==2 && selectedSlot()->id!=slot,"Duplicate scene"))return false;remove_.onClick();if(!check(rows_.size()==1,"Delete copied scene"))return false;
    quant_.setSelectedId(2,juce::sendNotificationSync);if(!check(commands_.launchQuantization()==model::LaunchQuantization::quarter,"Quantization setting"))return false;
    if(!check(audio.waitForGraph(commands_.snapshot().revision),"Prepare graph"))return false;
    std::array<float,4096> left{},right{};audio.seek(100);audio.render(left.data(),right.data(),1);playScene_.onClick();audio.render(left.data(),right.data(),16);refresh();if(!check(!live_.empty() && live_[0].queuedSlot==slot,"Queued state"))return false;
    if(!snapshot(*this,"session-queued.png"))return false;double peak=0;
    for(int i=0;i<7;++i){audio.render(left.data(),right.data(),4096);for(const auto x:left)peak=std::max(peak,double(std::abs(x)));}
    refresh();if(!check(live_[0].activeSlot==slot && commands_.sessionStatus().mode==engine::PlaybackMode::session && peak>0.001,"Scene is active and produces audio"))return false;
    if(!snapshot(*this,"session-active.png"))return false;
    auto point=juce::Point<float>(240,164);mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),point,juce::Time::getCurrentTime(),1,false));
    audio.render(left.data(),right.data(),16);refresh();if(!check(live_[0].queuedStop,"Quantized stop state"))return false;
    for(int i=0;i<8;++i)audio.render(left.data(),right.data(),4096);refresh();if(!check(!live_[0].activeSlot,"Stopped slot"))return false;
    if(!snapshot(*this,"session-stopped.png"))return false;
    return true;
}
bool MainComponent::runSessionInstrumentSmokeTest(engine::AudioEngine& audio,const std::filesystem::path& font)
{
    auto check=[](bool b,const char* text){if(!b)std::cerr<<"Session workspace: "<<text<<'\n';return b;};
    const auto track=dispatch(control::AddTrack{model::TrackKind::midi,"GM instrument"});if(!track.ok())return false;
    const auto group=dispatch(control::PatternTransaction{{control::CreateGroup{"Sounds"}}});if(!group.ok())return false;
    if(!dispatch(control::PatternTransaction{{control::AddSoundSlot{group.id,track.id,"Piano",60,1}}}).ok())return false;
    const auto pattern=dispatch(control::PatternTransaction{{control::CreatePattern{"Pattern A",960,group.id}}});if(!pattern.ok())return false;
    const auto lane=commands_.patternLanes(pattern.id).items[0].sequenceId;if(!dispatch(control::CreateNotes{lane,{{60,0,480,120,1}}}).ok())return false;
    InstrumentBrowser browser(commands_);browser.onCommand=[this](const control::Command& c){return dispatch(c);};if(!browser.runSmokeTest(font))return false;
    menuItemSelected(workspaceSession,2);if(!check(workspace_==control::Workspace::session && hasValidLayout(),"Session view"))return false;
    if(!sessionView_.runSmokeTest(audio))return false;
    const auto revision=commands_.snapshot().revision;const auto playing=commands_.snapshot().playing;menuItemSelected(workspaceClassic,2);menuItemSelected(workspaceSession,2);
    if(!check(commands_.snapshot().revision==revision && commands_.snapshot().playing==playing && commands_.sessionStatus().mode==engine::PlaybackMode::session,"Views do not switch playback mode or transport"))return false;
    if(!snapshot(*this,"session-workspace.png"))return false;
    const auto returned=dispatch(control::ReturnToArranger{});if(!returned.ok())return false;std::array<float,4096> left{},right{};for(int i=0;i<8;++i)audio.render(left.data(),right.data(),4096);
    if(!check(commands_.sessionStatus().mode==engine::PlaybackMode::arranger,"Explicit arranger return"))return false;
    dispatch(control::Stop{});audio.render(left.data(),right.data(),16);return true;
}
}

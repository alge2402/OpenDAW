#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/AudioSettings.h>
#include <thread>
#include <iostream>

namespace opendaw::ui
{
bool ArrangerView::runAudioEditingSmokeTest(model::ObjectId id)
{
    selectClip(id);if(!audioClips_.contains(id))return false;
    const auto original=audioClips_.at(id);const auto count=commands_.audioClips(selectedTrack_).items.size();
    std::size_t row=0;for(;row<tracks_.size() && tracks_[row].info.id!=selectedTrack_;++row){}
    auto gesture=[&](juce::Point<int> from,juce::Point<int> to,bool copy=false)
    {
        auto event=[&](juce::Point<int> p,bool dragged)
        {return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|(copy?juce::ModifierKeys::commandModifier:0)),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),from.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
        mouseDown(event(from,false));const auto revision=commands_.snapshot().revision;mouseDrag(event(to,true));
        if(commands_.snapshot().revision!=revision)return false;mouseUp(event(to,true));return commands_.snapshot().revision==revision+1;
    };
    auto bounds=clipBounds(row,*selectedClip());auto from=juce::Point<int>(bounds.getRight()-2,bounds.getCentreY());
    if(!gesture(from,from.translated(-28,0)))return false;
    auto trimmed=audioClips_.at(id);if(model::audioClipFrames(trimmed)!=120000)return false;
    bounds=clipBounds(row,*selectedClip());from={bounds.getX()+2,bounds.getCentreY()};
    if(!gesture(from,from.translated(28,0)))return false;
    trimmed=audioClips_.at(id);if(trimmed.sourceOffsetFrames!=24000 || model::audioClipFrames(trimmed)!=96000)return false;
    const auto trimmedPosition=trimmed.position;
    bounds=clipBounds(row,*selectedClip());from=bounds.getCentre();
    if(!gesture(from,from.translated(28,0),true) || commands_.audioClips(selectedTrack_).items.size()!=count+1)return false;
    if(!send(control::Undo{}).ok() || commands_.audioClips(selectedTrack_).items.size()!=count)return false;
    selectClip(id);bounds=clipBounds(row,*selectedClip());from=bounds.getCentre();
    if(!gesture(from,from.translated(28,0)))return false;
    if(audioClips_.at(id).sourceOffsetFrames!=24000 || audioClips_.at(id).position==trimmedPosition)return false;
    if(!send(control::Undo{}).ok() || audioClips_.at(id).position!=trimmedPosition)return false;
    selectClip(id);deleteSelection();if(commands_.audioClips(selectedTrack_).items.size()!=count-1)return false;
    if(!send(control::Undo{}).ok() || audioClips_.at(id).sourceOffsetFrames!=24000)return false;
    return original.sourceOffsetFrames==0;
}
bool AudioSettings::runInteractionSmokeTest()
{
    if(!backend_.getSelectedId() || !device_.getSelectedId() || !apply_.isEnabled())return false;
    outputs_.setSelectedId(3,juce::dontSendNotification);rate_.setText("44100",juce::dontSendNotification);buffer_.setText("512",juce::dontSendNotification);
    apply_.onClick();timerCallback();const auto state=commands_.deviceState();
    if(!state || state->config.sampleRate!=44100 || state->config.bufferSize!=512 || state->config.outputStart!=2)return false;
    stop_.onClick();timerCallback();if(commands_.deviceState()->phase!=engine::DevicePhase::closed)return false;
    start_.onClick();timerCallback();return commands_.deviceState()->phase==engine::DevicePhase::running;
}
bool ArrangerView::runAudioSmokeTest(model::ObjectId id,model::ObjectId target)
{
    const auto fail=[](const char* stage){std::cerr<<"Audio arranger smoke: "<<stage<<'\n';return false;};
    selectClip(id);if(!hasSelectedClip() || selectedClipData() || !deleteClip_.isEnabled() || !copyClip_.isEnabled())return fail("audio selection actions");
    const auto* clip=selectedClip();const auto original=*clip;
    std::size_t sourceRow=0,targetRow=0;
    for(std::size_t i=0;i<tracks_.size();++i){if(tracks_[i].info.id==selectedTrack_)sourceRow=i;if(tracks_[i].info.id==target)targetRow=i;}
    const auto from=clipBounds(sourceRow,*clip).getCentre();const auto to=from.translated(28,static_cast<int>(targetRow-sourceRow)*rowHeight);
    auto event=[&](juce::Point<int> p,bool dragged)
    {return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),from.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
    const auto revision=commands_.snapshot().revision;mouseDown(event(from,false));mouseDrag(event(to,true));
    if(commands_.snapshot().revision!=revision)return fail("drag preview must not commit");
    mouseUp(event(to,true));const auto moved=commands_.audioClips(target).items;
    if(moved.size()!=1 || moved[0].id!=id || *model::toTicks(moved[0].position,meter_)!=*model::toTicks(original.position,meter_)+960)
    {std::cerr<<"drag from="<<from.toString()<<" to="<<to.toString()<<" viewport="<<timeline().toString()<<" target clips="<<moved.size()<<'\n';return fail("move audio clip one beat across tracks");}
    selectClip(id);deleteSelection();if(commands_.snapshot().clipCount!=0)return fail("delete audio clip");
    if(!send(control::Undo{}).ok() || commands_.audioClips(target).items.size()!=1)return fail("undo audio deletion");
    const auto point=juce::Point<int>(trackWidth+56,headerHeight+8);
    mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),point.toFloat(),juce::Time::getCurrentTime(),1,false));
    return commands_.engineTelemetry().positionTicks==1920 || fail("ruler seek two beats");
}
bool MainComponent::runAudioSmokeTest(const std::filesystem::path& path)
{
    if(menuEnabled(futureImport) || !menuEnabled(futureDevices))return false;
    const auto track=dispatch(control::AddTrack{model::TrackKind::audio,"WAV source"}).id;
    const auto target=dispatch(control::AddTrack{model::TrackKind::audio,"WAV target"}).id;
    arranger_.selectTrack(track);if(!menuEnabled(futureImport))return false;
    const auto job=dispatch(control::ImportWav{track,path,{1,1,0}});if(!job.ok())return false;
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(std::chrono::steady_clock::now()<end)
    {
        commands_.pollImports();auto status=commands_.importStatus(job.id);
        if(status && status->phase!=control::ImportPhase::queued)break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // Test harness only.
    }
    auto clips=commands_.audioClips(track).items;if(clips.size()!=1)return false;
    refresh();if(!arranger_.runAudioSmokeTest(clips[0].id,target))return false;
    refresh();arranger_.selectClip(clips[0].id);
    if(menuEnabled(openPianoAction) || !menuEnabled(copyClip) || !menuEnabled(deleteClip))return false;
    struct FakeDevice final : engine::DeviceController
    {
        std::shared_ptr<engine::DeviceState> value=std::make_shared<engine::DeviceState>();
        FakeDevice()
        {
            value->phase=engine::DevicePhase::running;value->config={"Test-Backend","Test-Interface",48000,256,0};
            value->devices.push_back({"Test-Backend","Test-Interface",{"Out 1","Out 2","Out 3","Out 4"},{44100,48000},{128,256,512}});
        }
        bool request(engine::DeviceAction action,const engine::DeviceConfig& config) override
        {
            value=std::make_shared<engine::DeviceState>(*value);++value->requestId;
            if(action==engine::DeviceAction::configure)value->config=config;
            value->phase=action==engine::DeviceAction::stop?engine::DevicePhase::closed:engine::DevicePhase::running;return true;
        }
        std::shared_ptr<const engine::DeviceState> state() const override{return value;}
    } fake;
    struct Restore {control::CommandService& api;engine::DeviceController* old;~Restore(){api.setDeviceController(old);}} restore{commands_,commands_.setDeviceController(&fake)};
    AudioSettings settings(commands_);if(!settings.runInteractionSmokeTest())return false;
    timerCallback();
    if(const auto folder=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});folder.isNotEmpty())
    {
        const juce::File dir(folder);dir.createDirectory();
        auto save=[&](juce::Component& component,const juce::String& name)
        {
            juce::FileOutputStream out(dir.getChildFile(name));juce::PNGImageFormat png;
            return out.openedOk() && out.setPosition(0) && out.truncate().wasOk() && png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()),out);
        };
        if(!save(*this,"audio-arranger.png"))return false;
        if(!save(settings,"audio-settings.png"))return false;
    }
    return hasValidLayout();
}
}

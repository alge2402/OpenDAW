#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/PianoRollView.h>
namespace opendaw::ui
{
void ArrangerView::updateTransport(double tick,bool playing)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
#if JUCE_LINUX
    const auto previousTick=playhead_,previousStart=viewStart_;
#endif
    if(follow)follow->playing=playing;
    playhead_=tick;
    for(auto& [id,panel]:automationPanels_)if(panel->isShowing())panel->view.setPlayhead(tick);
    if(follow)
    {
        const auto start=follow->start(tick,viewStart_,pixelsPerTick(),timeline().getWidth(),playing,dragging_ || regionDrag_ || dragMarker_.has_value());
        if(start!=viewStart_){viewStart_=start;updateScrollbars();}
    }
#if JUCE_LINUX
    // Software rendering must not redraw an unchanged timeline on every poll.
    if(previousTick!=playhead_ || previousStart!=viewStart_)repaint();
#else
    repaint();
#endif
}
void PianoRollView::updateTransport(double tick,bool playing)
{
    if(follow)follow->playing=playing;
    transportPlaying_=playing;
    if(auditionPitch_>=0){const auto state=commands_.auditionState();if(state!=engine::AuditionState::idle && state!=engine::AuditionState::playing)auditionStatus_.setText(l10n::tr(state==engine::AuditionState::sustainActive?"piano.audition_sustain":state==engine::AuditionState::noteOccupied?"piano.audition_occupied":state==engine::AuditionState::muted?"piano.audition_muted":"piano.audition_unavailable"),juce::dontSendNotification);}
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if(!hasClip())return;
    const auto absolute=model::toTicks(clip_.position,meter_);if(!absolute)return;
    playhead_=tick-clipOrigin();controllers_.setPlayhead(playhead_);
    if(follow)
    {
        const auto start=follow->start(tick,timeline_.start(),timeline_.scale(),timeline_.width(),playing,gesture_!=Gesture::none || velocityEditing_ || panning_);
        timeline_.setStart(start);
    }
    repaint();
}

bool ArrangerView::runFollowSmokeTest()
{
    FollowPlayhead state;auto* previous=follow;follow=&state;
    struct Restore{ArrangerView& v;FollowPlayhead* old;~Restore(){v.follow=old;}} restore{*this,previous};
    refresh();scrollY_=64;const auto y=scrollY_;
    for(const auto size:{juce::Point<int>{1000,400},juce::Point<int>{1600,600}})for(auto zoom:{7.,28.,224.})
    {
        setSize(size.x,size.y);pixelsPerQuarter=zoom;updateScrollbars();const auto vertical=scrollY_;
        for(auto tick:{0.,60000.,200000.,960.})
        {
            updateTransport(tick,true);const auto x=(tick-viewStart_)*pixelsPerTick();
            if(x<-.001 || x>=timeline().getWidth() || scrollY_!=vertical)return false;
        }
        const auto start=viewStart_;state.manual(true);updateTransport(1000000,true);if(viewStart_!=start)return false;
        state.click();dragging_=true;updateTransport(1000000,true);if(viewStart_!=start)return false;dragging_=false;
        updateTransport(1000000,true);if(viewStart_==start)return false;
        state.click();const auto frozen=viewStart_;updateTransport(0,true);if(viewStart_!=frozen)return false;state.click();
    }
    // Preview flag dragging commits exactly one history edit on mouse-up.
    if(!send(control::SetLoopRegion{960,3840}).ok())return false;
    const auto revision=commands_.snapshot().revision;regionDrag_=1;regionPreview_=commands_.loopRegion();regionPreview_.in=1920;
    if(commands_.snapshot().revision!=revision || !send(control::SetLoopRegion{regionPreview_.in,regionPreview_.out}).ok())return false;regionDrag_=0;
    pixelsPerQuarter=28;viewStart_=0;updateScrollbars();return commands_.loopRegion().in==1920;
}
bool PianoRollView::runFollowSmokeTest()
{
    if(!hasClip())return false;FollowPlayhead state;auto* previous=follow;follow=&state;
    struct Restore{PianoRollView& v;FollowPlayhead* old;~Restore(){v.follow=old;}} restore{*this,previous};
    for(const auto size:{juce::Point<int>{1000,500},juce::Point<int>{1700,900}})for(auto zoom:{12.,64.,192.})
    {
        const bool manualZoom=zoom_.getValue()!=zoom && transportPlaying_;
        setSize(size.x,size.y);zoom_.setValue(zoom,juce::sendNotificationSync);
        if(manualZoom && !state.suspended)return false; // A real manual zoom must pause follow.
        if(state.suspended)state.click(); // Explicit user resume before the following playback assertions.
        const auto vertical=scrollY_;
        const auto absolute=double(*model::toTicks(clip_.position,meter_));
        for(auto tick:{0.,60000.,200000.,960.})
        {
            updateTransport(absolute+tick,true);const auto x=(tick-viewStart_)*pixelsPerTick();
            if(x<-.001 || x>=grid().getWidth() || scrollY_!=vertical)return false;
        }
        auto start=viewStart_;state.manual(true);updateTransport(absolute+1000000,true);if(start!=viewStart_)return false;
        state.click();gesture_=Gesture::move;updateTransport(absolute+1000000,true);if(start!=viewStart_)return false;gesture_=Gesture::none;
        updateTransport(absolute+1000000,true);if(start==viewStart_)return false;
        state.click();start=viewStart_;updateTransport(absolute,true);if(start!=viewStart_)return false;state.click();
    }
    viewStart_=0;zoom_.setValue(64,juce::sendNotificationSync);updateScrollbars();return true;
}
}

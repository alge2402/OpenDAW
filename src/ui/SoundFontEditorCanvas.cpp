#include <opendaw/ui/SoundFontEditorCanvas.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <cmath>
namespace opendaw::ui
{
juce::Rectangle<float> SoundFontKeyMap::plot() const{return {34,6,float(std::max(1,getWidth()-42)),float(std::max(1,getHeight()-50))};}
juce::Rectangle<float> SoundFontKeyMap::zoneBounds(const instruments::Sf2Zone& z) const
{const auto r=plot();return {r.getX()+z.keyLow*r.getWidth()/128,r.getY()+(127-z.velocityHigh)*r.getHeight()/127,(z.keyHigh-z.keyLow+1)*r.getWidth()/128,std::max(2.f,(z.velocityHigh-z.velocityLow+1)*r.getHeight()/127)};}
void SoundFontKeyMap::setZones(const std::vector<instruments::Sf2Zone>& zones,model::ObjectId selected,std::uint64_t revision,int octave,bool editable)
{zones_=zones;selected_=selected;revision_=revision;octave_=octave;editable_=editable;draft_.reset();repaint();}
void SoundFontKeyMap::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);const auto r=plot();g.setFont(juce::FontOptions(10));
    for(int v:{1,64,127}){g.setColour(theme::muted);const auto y=r.getY()+(127-v)*r.getHeight()/127;g.drawText(juce::String(v),0,int(y)-5,30,12,juce::Justification::centredRight);g.setColour(theme::line);g.drawHorizontalLine(int(y),r.getX(),r.getRight());}
    const auto selected=std::find_if(zones_.begin(),zones_.end(),[&](const auto& z){return z.id==selected_;});
    for(const auto& zone:zones_)
    {
        const auto& z=draft_ && draft_->id==zone.id?*draft_:zone;const auto box=zoneBounds(z);const bool overlap=selected!=zones_.end() && selected->id!=z.id && selected->enabled && z.enabled && z.keyLow<=selected->keyHigh && z.keyHigh>=selected->keyLow && z.velocityLow<=selected->velocityHigh && z.velocityHigh>=selected->velocityLow;
        g.setColour((overlap?juce::Colour(0xffe8ac55):theme::accent).withAlpha(z.enabled?.4f:.12f));g.fillRect(box);g.setColour(z.id==selected_?theme::text:overlap?juce::Colour(0xffe8ac55):theme::accent);g.drawRect(box,z.id==selected_?2.f:1.f);
        if(box.getWidth()>65 && box.getHeight()>14)g.drawText(juce::String::fromUTF8(z.name.c_str()),box.toNearestInt().reduced(3,1),juce::Justification::centredLeft);
        if(z.id==selected_){const auto root=r.getX()+(z.rootKey+.5f)*r.getWidth()/128;g.setColour(theme::text);g.drawVerticalLine(int(root),r.getY(),r.getBottom());}
    }
    for(int n=0;n<128;++n){const auto p=n%12;const bool black=p==1 || p==3 || p==6 || p==8 || p==10;g.setColour(black?juce::Colour(0xff252a32):juce::Colour(0xffd3d8e1));g.fillRect(r.getX()+n*r.getWidth()/128,r.getBottom()+4,std::max(.5f,r.getWidth()/128-.5f),black?12.f:18.f);if(p==0){g.setColour(theme::muted);g.drawText(juce::String(model::midiNoteName(n,octave_)),int(r.getX()+n*r.getWidth()/128),int(r.getBottom()+23),54,14,juce::Justification::centredLeft);}}
}
void SoundFontKeyMap::mouseDown(const juce::MouseEvent& e)
{
    if(!editable_ || !plot().contains(e.position))return;
    const auto begin=[&](const instruments::Sf2Zone& chosen)
    {
        const auto z=chosen;const auto box=zoneBounds(z);selected_=z.id;if(onSelect)onSelect(z.id);original_=z;draft_=z;down_=e.position;gestureRevision_=revision_;
        handle_=std::abs(e.position.x-box.getX())<7?1:std::abs(e.position.x-box.getRight())<7?2:std::abs(e.position.y-box.getY())<7?3:std::abs(e.position.y-box.getBottom())<7?4:0;repaint();return;
    };
    for(const auto& z:zones_)if(z.id==selected_ && zoneBounds(z).contains(e.position)){begin(z);return;}
    for(auto i=zones_.rbegin();i!=zones_.rend();++i)if(zoneBounds(*i).contains(e.position)){begin(*i);return;}
}
void SoundFontKeyMap::mouseDrag(const juce::MouseEvent& e)
{
    if(!draft_)return;auto z=original_;const auto r=plot();const int key=juce::roundToInt((e.position.x-down_.x)*128/r.getWidth()),velocity=juce::roundToInt((down_.y-e.position.y)*127/r.getHeight());
    if(handle_==1)z.keyLow=std::clamp(original_.keyLow+key,0,z.keyHigh);
    else if(handle_==2)z.keyHigh=std::clamp(original_.keyHigh+key,z.keyLow,127);
    else if(handle_==3)z.velocityHigh=std::clamp(original_.velocityHigh+velocity,z.velocityLow,127);
    else if(handle_==4)z.velocityLow=std::clamp(original_.velocityLow+velocity,1,z.velocityHigh);
    else{const int dx=std::clamp(key,-z.keyLow,127-z.keyHigh),dy=std::clamp(velocity,1-z.velocityLow,127-z.velocityHigh);z.keyLow+=dx;z.keyHigh+=dx;z.velocityLow+=dy;z.velocityHigh+=dy;}
    draft_=z;repaint();
}
void SoundFontKeyMap::mouseUp(const juce::MouseEvent&)
{if(!draft_)return;const auto z=*draft_;draft_.reset();if(onCommit)onCommit(z,gestureRevision_);repaint();}
void SoundFontWaveform::setZone(const instruments::Sf2Zone* zone,const instruments::Sf2Sample* sample,std::uint64_t revision,bool editable)
{zone_=zone?std::optional<instruments::Sf2Zone>{*zone}:std::nullopt;pcm_=sample?sample->pcm:nullptr;peaks_=sample?sample->peaks:decltype(peaks_){};revision_=revision;editable_=editable;draft_.reset();repaint();}
float SoundFontWaveform::x(std::uint64_t frame) const{return 8+float(frame)*std::max(1,getWidth()-16)/float(pcm_?std::max<std::uint64_t>(1,pcm_->frames):1);}
void SoundFontWaveform::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);g.setColour(theme::line);g.drawRect(getLocalBounds());if(!pcm_ || !zone_){g.setColour(theme::muted);g.drawText(l10n::tr("sf.no_sample"),getLocalBounds(),juce::Justification::centred);return;}
    const auto centre=getHeight()/2.f,amplitude=std::max(1,getHeight()-38)/2.f;g.setColour(theme::accent);
    for(std::size_t n=0;n<peaks_.size();++n){const auto px=8+float(n)*std::max(1,getWidth()-16)/peaks_.size();g.drawVerticalLine(int(px),centre-peaks_[n][1]*amplitude,centre-peaks_[n][0]*amplitude);}
    const auto& z=draft_?*draft_:*zone_;g.setColour(theme::background.withAlpha(.75f));g.fillRect(8.f,20.f,std::max(0.f,x(z.start)-8),float(getHeight()-40));g.fillRect(x(z.end),20.f,std::max(0.f,getWidth()-8-x(z.end)),float(getHeight()-40));
    const std::array<l10n::Text,4> names{l10n::tr("sf.sample_start"),l10n::tr("sf.sample_end"),l10n::tr("sf.loop_start"),l10n::tr("sf.loop_end")};const std::array<std::uint64_t,4> frames{z.start,z.end,z.loopStart,z.loopEnd};
    for(int n=0;n<4;++n){g.setColour(n<2?theme::accent:z.loopMode?juce::Colour(0xff72b9ff):theme::muted);g.drawVerticalLine(int(x(frames[n])),4.f,float(getHeight()-18));g.setFont(juce::FontOptions(10));const int labelY=n==0?2:n==1?18:n==2?getHeight()-34:getHeight()-18;g.drawText(juce::String(names[n]),std::clamp(int(x(frames[n]))-32,4,std::max(4,getWidth()-110)),labelY,106,16,juce::Justification::centredLeft);}
    g.setColour(theme::muted);g.drawText(juce::String(pcm_->frames)+" / "+juce::String(pcm_->sampleRate)+" Hz",getWidth()-180,2,170,16,juce::Justification::centredRight);
}
void SoundFontWaveform::mouseDown(const juce::MouseEvent& e)
{
    if(!editable_ || !zone_ || !pcm_)return;const std::array<std::uint64_t,4> values{zone_->start,zone_->end,zone_->loopStart,zone_->loopEnd};handle_=-1;float distance=14;
    for(int n=0;n<4;++n)if(const auto d=std::abs(e.position.x-x(values[n]));d<distance){handle_=n;distance=d;}if(handle_>=0){draft_=*zone_;gestureRevision_=revision_;}
}
void SoundFontWaveform::mouseDrag(const juce::MouseEvent& e)
{
    if(handle_<0 || !draft_ || !pcm_)return;auto& z=*draft_;const auto frame=static_cast<std::uint64_t>(std::llround(std::clamp((e.position.x-8)/std::max(1,getWidth()-16),0.f,1.f)*pcm_->frames));
    if(handle_==0)z.start=std::min(frame,z.loopMode?std::min(z.end-48,z.loopStart-8):z.end-48);
    if(handle_==1)z.end=std::clamp(frame,z.loopMode?std::max(z.start+48,z.loopEnd+8):z.start+48,pcm_->frames);
    if(handle_>=2){if(z.loopStart<z.start+8 || z.loopEnd>z.end-8 || z.loopStart+32>z.loopEnd){z.loopStart=z.start+8;z.loopEnd=z.end-8;}if(handle_==2)z.loopStart=std::clamp(frame,z.start+8,z.loopEnd-32);else z.loopEnd=std::clamp(frame,z.loopStart+32,z.end-8);}repaint();
}
void SoundFontWaveform::mouseUp(const juce::MouseEvent&)
{if(!draft_)return;const auto z=*draft_;draft_.reset();handle_=-1;if(onCommit)onCommit(z,gestureRevision_);repaint();}
namespace
{
juce::MouseEvent canvasEvent(juce::Component& c,juce::Point<float> position,juce::Point<float> down,bool dragged)
{return {juce::Desktop::getInstance().getMainMouseSource(),position,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,&c,&c,juce::Time::getCurrentTime(),down,juce::Time::getCurrentTime(),1,dragged};}
}
bool SoundFontKeyMap::runGestureSmokeTest()
{
    const auto i=std::find_if(zones_.begin(),zones_.end(),[&](const auto& z){return z.id==selected_;});if(i==zones_.end() || !editable_ || i->keyHigh>120)return false;
    const auto original=*i;const auto centre=zoneBounds(original).getCentre(),to=centre+juce::Point<float>{plot().getWidth()*2/128,0};const auto before=revision_;mouseDown(canvasEvent(*this,centre,centre,false));mouseDrag(canvasEvent(*this,to,centre,true));if(revision_!=before)return false;mouseUp(canvasEvent(*this,to,centre,true));
    const auto changed=std::find_if(zones_.begin(),zones_.end(),[&](const auto& z){return z.id==original.id;});if(changed==zones_.end() || changed->keyLow!=original.keyLow+2 || changed->keyHigh!=original.keyHigh+2 || revision_!=before+1)return false;
    const auto box=zoneBounds(*changed);const auto right=juce::Point<float>{box.getRight()-1,box.getCentreY()},end=right+juce::Point<float>{plot().getWidth()*2/128,0};const auto previousHigh=changed->keyHigh;mouseDown(canvasEvent(*this,right,right,false));mouseDrag(canvasEvent(*this,end,right,true));mouseUp(canvasEvent(*this,end,right,true));
    const auto resized=std::find_if(zones_.begin(),zones_.end(),[&](const auto& z){return z.id==original.id;});if(resized==zones_.end() || resized->keyLow!=original.keyLow+2 || resized->keyHigh!=previousHigh+2 || resized->velocityHigh>120)return false;
    const auto high=resized->velocityHigh,low=resized->velocityLow;const auto velocityBox=zoneBounds(*resized);const auto top=juce::Point<float>{velocityBox.getCentreX(),velocityBox.getY()+1},higher=top-juce::Point<float>{0,plot().getHeight()*5/127};mouseDown(canvasEvent(*this,top,top,false));mouseDrag(canvasEvent(*this,higher,top,true));mouseUp(canvasEvent(*this,higher,top,true));const auto velocityChanged=std::find_if(zones_.begin(),zones_.end(),[&](const auto& z){return z.id==original.id;});return velocityChanged!=zones_.end() && velocityChanged->velocityHigh==high+5 && velocityChanged->velocityLow==low;
}
bool SoundFontWaveform::runGestureSmokeTest()
{
    if(!zone_ || !pcm_ || !editable_)return false;const auto original=*zone_;auto target=std::min(original.start+128,original.end-48);if(original.loopMode)target=std::min(target,original.loopStart-8);if(target<=original.start)return false;
    const auto from=juce::Point<float>{x(original.start),getHeight()/2.f},to=juce::Point<float>{x(target),getHeight()/2.f};const auto before=revision_;mouseDown(canvasEvent(*this,from,from,false));mouseDrag(canvasEvent(*this,to,from,true));if(revision_!=before)return false;mouseUp(canvasEvent(*this,to,from,true));if(!zone_ || zone_->start!=target || zone_->end!=original.end || zone_->loopStart!=original.loopStart || revision_!=before+1)return false;
    if(zone_->loopEnd<zone_->loopStart+160)return false;const auto loopEnd=zone_->loopEnd-128;const auto oldEnd=juce::Point<float>{x(zone_->loopEnd),getHeight()/2.f},newEnd=juce::Point<float>{x(loopEnd),getHeight()/2.f};mouseDown(canvasEvent(*this,oldEnd,oldEnd,false));mouseDrag(canvasEvent(*this,newEnd,oldEnd,true));mouseUp(canvasEvent(*this,newEnd,oldEnd,true));return zone_ && zone_->loopEnd==loopEnd && zone_->start==target;
}
}

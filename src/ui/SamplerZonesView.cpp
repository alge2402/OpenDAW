#include <opendaw/ui/Localization.h>
#include <opendaw/ui/SamplerZonesView.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
namespace opendaw::ui
{
using namespace model;using namespace control;
SamplerZonesView::SamplerZonesView(CommandService& commands,ObjectId track):commands_(commands),track_(track)
{
    for(auto* c:std::initializer_list<juce::Component*>{&list_,&add_,&remove_,&duplicate_,&apply_,&drum_,&enabled_,&overlap_,&overview_,&hint_,&error_})addAndMakeVisible(c);
    list_.setRowHeight(36);list_.setMultipleSelectionEnabled(false);list_.setComponentID("sampler-zones");
    add_.setComponentID("sampler-add-zones");remove_.setComponentID("sampler-remove-zone");duplicate_.setComponentID("sampler-duplicate-zone");apply_.setComponentID("sampler-zone-apply");drum_.setComponentID("sampler-drumkit");
    const juce::String names[]={"Key unten (MIDI)","Key oben (MIDI)","Velocity min","Velocity max","Pan (-1..1)","Fein (Cent)","RR-Gruppe (0=Layer)","RR-Variante",juce::String::fromUTF8("Priorität"),"Choke-Gruppe"};
    const char* ids[]={"zone-key-low","zone-key-high","zone-velocity-low","zone-velocity-high","zone-pan","zone-fine","zone-rr-group","zone-variant","zone-priority","zone-choke-group"};
    for(std::size_t i=0;i<fields_.size();++i)
    {
        auto& f=fields_[i];f.setComponentID(ids[i]);f.setSliderStyle(l10n::Slider::IncDecButtons);f.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,65,24);f.setRange(i==2 || i==3?1:0,127,1);
        labels_[i].setText(names[i],juce::dontSendNotification);addAndMakeVisible(labels_[i]);addAndMakeVisible(f);
    }
    fields_[4].setRange(-1,1,.01);fields_[5].setRange(-100,100,1);fields_[6].setRange(0,maxSamplerRoundRobinGroups,1);fields_[8].setRange(-128,127,1);
    overlap_.addItem("Layer: alle passenden Zonen",1);overlap_.addItem("Round Robin: eine Variante je Gruppe",2);overlap_.addItem(juce::String::fromUTF8("Exklusiv: höchste Priorität, dann ID"),3);overlap_.setComponentID("sampler-overlap");
    overlap_.onChange=[this]{if(!syncing_)send(SetSamplerMapping{track_,drum_.getToggleState(),static_cast<SamplerOverlap>(overlap_.getSelectedId()-1)});};
    drum_.onClick=[this]{send(SetSamplerMapping{track_,drum_.getToggleState(),settings_.overlap});};
    add_.onClick=[this]{if(onAdd)onAdd();};remove_.onClick=[this]{if(selected_)send(RemoveSamplerZone{track_,selected_});};duplicate_.onClick=[this]{if(selected_){const auto r=send(DuplicateSamplerZone{track_,selected_});if(r.ok())selectZone(r.id);}};
    apply_.onClick=[this]{apply();};hint_.setText("Root/Gain/Loop links. WAV/AIFF/FLAC/MP3/OGG hier ablegen.\nDuplikate starten deaktiviert. MIDI-Zahlen: 0..127.",juce::dontSendNotification);
    error_.setColour(l10n::Label::textColourId,juce::Colours::orange);setSize(500,640);
}
Result SamplerZonesView::send(SessionEdit e)
{
    Command c=SessionTransaction{{std::move(e)}};const auto result=onCommand?onCommand(c):commands_.execute(c);
    if(!result.ok())error_.setText(juce::String::fromUTF8(errorMessage(result.error)),juce::dontSendNotification);return result;
}
void SamplerZonesView::refresh(const SamplerSettings& settings,const engine::SamplerInfo* info)
{
    const bool changed=settings_!=settings;settings_=settings;info_=info?info->zones:std::vector<engine::SamplerZoneInfo>{};
    syncing_=true;drum_.setToggleState(settings.drumkit,juce::dontSendNotification);overlap_.setSelectedId(static_cast<int>(settings.overlap)+1,juce::dontSendNotification);
    if(std::none_of(settings.zones.begin(),settings.zones.end(),[&](const auto& z){return z.id==selected_;}))selected_=settings.zones.empty()?0:settings.zones.front().id;
    list_.updateContent();int row=-1;for(std::size_t i=0;i<settings.zones.size();++i)if(settings.zones[i].id==selected_)row=static_cast<int>(i);list_.selectRow(row);
    overview_.settings=settings;overview_.selected=selected_;overview_.repaint();if(changed || !selected_)editControls();syncing_=false;for(const auto& item:info_)if(item.zoneId==selected_)error_.setText(juce::String::fromUTF8(item.error.c_str()),juce::dontSendNotification);list_.repaint();
}
void SamplerZonesView::selectZone(ObjectId id)
{for(std::size_t i=0;i<settings_.zones.size();++i)if(settings_.zones[i].id==id){list_.selectRow(static_cast<int>(i));return;}}
void SamplerZonesView::selectedRowsChanged(int row)
{
    if(syncing_ || row<0 || row>=getNumRows())return;selected_=settings_.zones[row].id;overview_.selected=selected_;overview_.repaint();editControls();if(onSelection)onSelection(selected_);
}
void SamplerZonesView::editControls()
{
    const auto at=std::find_if(settings_.zones.begin(),settings_.zones.end(),[&](const auto& z){return z.id==selected_;});const bool valid=at!=settings_.zones.end();
    for(auto& f:fields_)f.setEnabled(valid);for(auto* c:std::initializer_list<juce::Component*>{&remove_,&duplicate_,&apply_,&enabled_})c->setEnabled(valid);
    error_.setText({},juce::dontSendNotification);if(!valid)return;const auto& z=*at;
    const double values[]={double(z.keyLow),double(z.keyHigh),double(z.velocityLow),double(z.velocityHigh),z.pan,z.fineTune,double(z.roundRobinGroup),double(z.variant),double(z.priority),double(z.chokeGroup)};
    for(std::size_t i=0;i<fields_.size();++i)fields_[i].setValue(values[i],juce::dontSendNotification);enabled_.setToggleState(z.enabled,juce::dontSendNotification);
    for(const auto& item:info_)if(item.zoneId==z.id)error_.setText(juce::String::fromUTF8(item.error.c_str()),juce::dontSendNotification);
    error_.setTooltip(juce::String::fromUTF8(z.path.c_str()));
}
bool SamplerZonesView::hasUnappliedChanges() const
{
 for(const auto& z:settings_.zones)if(z.id==selected_){const double values[]={double(z.keyLow),double(z.keyHigh),double(z.velocityLow),double(z.velocityHigh),z.pan,z.fineTune,double(z.roundRobinGroup),double(z.variant),double(z.priority),double(z.chokeGroup)};for(std::size_t i=0;i<fields_.size();++i)if(std::abs(fields_[i].getValue()-values[i])>1e-6)return true;return enabled_.getToggleState()!=z.enabled;}return false;
}
void SamplerZonesView::apply()
{
    const auto at=std::find_if(settings_.zones.begin(),settings_.zones.end(),[&](const auto& z){return z.id==selected_;});if(at==settings_.zones.end())return;auto z=*at;
    z.keyLow=static_cast<int>(fields_[0].getValue());z.keyHigh=static_cast<int>(fields_[1].getValue());z.velocityLow=static_cast<int>(fields_[2].getValue());z.velocityHigh=static_cast<int>(fields_[3].getValue());
    z.pan=fields_[4].getValue();z.fineTune=fields_[5].getValue();z.roundRobinGroup=static_cast<int>(fields_[6].getValue());z.variant=static_cast<int>(fields_[7].getValue());z.priority=static_cast<int>(fields_[8].getValue());z.chokeGroup=static_cast<int>(fields_[9].getValue());z.enabled=enabled_.getToggleState();send(UpdateSamplerZone{track_,z});
}
void SamplerZonesView::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if(row<0 || row>=getNumRows())return;const auto& z=settings_.zones[row];g.fillAll(selected?juce::Colour(0xff244a5d):theme::panel);bool missing=false;for(const auto& i:info_)if(i.zoneId==z.id)missing=!i.error.empty();
    g.setColour(!z.enabled?juce::Colours::grey:missing?juce::Colours::orange:juce::Colours::white);g.setFont(12.f);
    auto text=juce::File(juce::String::fromUTF8(z.path.c_str())).getFileName()+" | Root "+juce::String(z.rootKey)+" | Key "+juce::String(z.keyLow)+".."+juce::String(z.keyHigh)+" | Vel "+juce::String(z.velocityLow)+".."+juce::String(z.velocityHigh);
    g.drawFittedText(text,4,1,width-8,height-2,juce::Justification::centredLeft,2);
}
void SamplerZonesView::Overview::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111923));const float keyWidth=getWidth()/128.f;
    for(const auto& z:settings.zones)if(z.enabled){const auto colour=juce::Colour::fromHSV(static_cast<float>((z.id*37)%127)/127,.65f,.9f,.45f);g.setColour(colour);g.fillRect(z.keyLow*keyWidth,3.f,(z.keyHigh-z.keyLow+1)*keyWidth,36.f);if(z.id==selected){g.setColour(juce::Colours::white);g.drawRect(z.keyLow*keyWidth,3.f,(z.keyHigh-z.keyLow+1)*keyWidth,36.f,1.f);}}
    for(int n=0;n<128;++n){const int pitch=n%12;const bool black=pitch==1 || pitch==3 || pitch==6 || pitch==8 || pitch==10;g.setColour(black?juce::Colour(0xff27303b):juce::Colour(0xffbdc9d4));g.fillRect(n*keyWidth,40.f,std::max(.5f,keyWidth-.5f),black?10.f:15.f);}
    g.setColour(juce::Colours::grey);for(int n=0;n<128;n+=12){g.drawVerticalLine(static_cast<int>(n*keyWidth),40,50);g.drawText(juce::String(n),static_cast<int>(n*keyWidth),54,26,16,juce::Justification::left);}
    for(const auto& z:settings.zones)if(z.id==selected){g.setColour(juce::Colour(0xff4ad9bc));g.fillRect((z.velocityLow-1)*getWidth()/127.f,70.f,(z.velocityHigh-z.velocityLow+1)*getWidth()/127.f,8.f);g.setColour(juce::Colours::white);g.drawText("Velocity "+juce::String(z.velocityLow)+".."+juce::String(z.velocityHigh),4,80,getWidth()-8,18,juce::Justification::left);}
}
void SamplerZonesView::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void SamplerZonesView::resized()
{
    auto r=getLocalBounds().reduced(8);drum_.setBounds(r.removeFromTop(28));overlap_.setBounds(r.removeFromTop(28));r.removeFromTop(5);list_.setBounds(r.removeFromTop(std::clamp(getHeight()-520,58,125)));
    auto row=r.removeFromTop(30);add_.setBounds(row.removeFromLeft(row.getWidth()/2));duplicate_.setBounds(row.removeFromLeft(row.getWidth()/2));remove_.setBounds(row);overview_.setBounds(r.removeFromTop(100));
    for(std::size_t i=0;i<fields_.size();i+=2){row=r.removeFromTop(25);auto left=row.removeFromLeft(row.getWidth()/2);labels_[i].setBounds(left.removeFromLeft(std::max(80,left.getWidth()-105)));fields_[i].setBounds(left);if(i+1<fields_.size()){labels_[i+1].setBounds(row.removeFromLeft(std::max(80,row.getWidth()-105)));fields_[i+1].setBounds(row);}}
    row=r.removeFromTop(28);enabled_.setBounds(row.removeFromLeft(row.getWidth()/2));apply_.setBounds(row);hint_.setBounds(r.removeFromTop(36));error_.setBounds(r);
}
}

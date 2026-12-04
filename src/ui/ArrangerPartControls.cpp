#include <opendaw/ui/ArrangerPartControls.h>
#include <opendaw/ui/Theme.h>
#include <iostream>

namespace opendaw::ui
{
namespace
{
const char* const roleKeys[]{"parts.drums","parts.bass","parts.chord","parts.pad","parts.phrase","parts.melodic"};
}
ArrangerPartControls::ArrangerPartControls(control::CommandService& commands):commands_(commands)
{
    for(auto* component:std::initializer_list<juce::Component*>{&parts_,&name_,&role_,&add_,&duplicate_,&remove_,&up_,&down_,&enabled_,&channelLabel_,&channel_,&volumeLabel_,&volume_,&panLabel_,&pan_,&font_,&sampler_,&vst_})addAndMakeVisible(component);
    name_.setInputRestrictions(128);name_.setTooltip(l10n::tr("parts.name"));role_.setTooltip(l10n::tr("parts.role"));
    for(int n=0;n<6;++n)role_.addItem(l10n::tr(roleKeys[n]),n+1);
    parts_.onChange=[this]{if(syncing_)return;selected_=std::max(0,parts_.getSelectedId()-1);refresh();if(onSelect)onSelect(selected_);};
    name_.onFocusLost=[this]{if(!syncing_)update(true);};name_.onReturnKey=name_.onFocusLost;
    role_.onChange=[this]{if(!syncing_)update();};enabled_.onClick=[this]{update();};
    channelLabel_.setText(l10n::tr("style.channel"),juce::dontSendNotification);volumeLabel_.setText(l10n::tr("automation.volume"),juce::dontSendNotification);panLabel_.setText(l10n::tr("automation.pan"),juce::dontSendNotification);
    channel_.setRange(1,16,1);volume_.setRange(0,2,.01);pan_.setRange(-1,1,.01);
    for(auto* slider:{&channel_,&volume_,&pan_})
    {
        slider->setSliderStyle(juce::Slider::IncDecButtons);slider->setTextBoxStyle(juce::Slider::TextBoxLeft,false,70,26);
        slider->onValueChange=[this]{if(!syncing_ && !dragging_)update();};slider->onDragStart=[this]{dragging_=true;};slider->onDragEnd=[this]{dragging_=false;update();};
    }
    volume_.setNumDecimalPlacesToDisplay(2);pan_.setNumDecimalPlacesToDisplay(2);
    using A=control::ArrangerPartsEdit::Action;
    add_.onClick=[this]{structural(A::add);};duplicate_.onClick=[this]{structural(A::duplicate);};remove_.onClick=[this]{structural(A::remove);};up_.onClick=[this]{structural(A::move);};down_.onClick=[this]{control::ArrangerPartsEdit edit;edit.action=A::move;edit.part=selected_;edit.destination=selected_+1;finish(commands_.execute(edit,revision_),edit.destination);};
    const auto instrument=[this](const std::function<void(model::ObjectId)>& callback){const auto& cfg=commands_.arrangerSettings();if(selected_>=0 && selected_<int(cfg.style.parts.size()) && callback)callback(cfg.parts[selected_].trackId);};
    font_.onClick=[this,instrument]{instrument(onInstrument);};sampler_.onClick=[this,instrument]{instrument(onSampler);};vst_.onClick=[this,instrument]{instrument(onVst);};
    refresh();syncing_=false;
}
ArrangerPartControls::~ArrangerPartControls(){name_.onFocusLost={};name_.onReturnKey={};}
void ArrangerPartControls::refresh(int selected)
{
    if(dragging_)return;const juce::ScopedValueSetter<bool> guard(syncing_,true);const auto& cfg=commands_.arrangerSettings();revision_=commands_.snapshot().revision;
    if(selected>=0)selected_=selected;selected_=std::clamp(selected_,0,std::max(0,int(cfg.style.parts.size())-1));parts_.clear(juce::dontSendNotification);
    for(std::size_t n=0;n<cfg.style.parts.size();++n)parts_.addItem(juce::String::fromUTF8(cfg.style.parts[n].name.c_str()),int(n+1));
    parts_.setSelectedId(cfg.style.parts.empty()?0:selected_+1,juce::dontSendNotification);
    const auto status=commands_.arrangerStatus();const bool exists=!cfg.style.parts.empty(),editable=exists && !status.recording && !status.takeReady;
    for(auto* child:getChildren())child->setEnabled(editable);
    if(exists)
    {
        const auto& part=cfg.style.parts[selected_];const auto& route=cfg.parts[selected_];
        if(!name_.hasKeyboardFocus(true)){name_.setText(juce::String::fromUTF8(part.name.c_str()),false);nameRevision_=revision_;}
        role_.setSelectedId(int(part.role)+1,juce::dontSendNotification);channel_.setValue(part.channel,juce::dontSendNotification);volume_.setValue(route.volume,juce::dontSendNotification);pan_.setValue(route.pan,juce::dontSendNotification);enabled_.setToggleState(route.enabled,juce::dontSendNotification);
        for(auto* button:{&font_,&sampler_,&vst_})button->setEnabled(editable && route.trackId!=0);
    }
    add_.setEnabled(editable && cfg.style.parts.size()<model::maxArrangerParts);duplicate_.setEnabled(add_.isEnabled());remove_.setEnabled(editable && cfg.style.parts.size()>1);up_.setEnabled(editable && selected_>0);down_.setEnabled(editable && selected_+1<int(cfg.style.parts.size()));
}
void ArrangerPartControls::finish(const control::Result& result,int selected)
{
    refresh(result.ok()?selected:selected_);if(result.ok())nameRevision_=revision_;if(onResult)onResult(result);if(onSelect)onSelect(selected_);
}
void ArrangerPartControls::structural(control::ArrangerPartsEdit::Action action)
{
    control::ArrangerPartsEdit edit;edit.action=action;edit.part=selected_;edit.destination=selected_-1;
    if(action==control::ArrangerPartsEdit::Action::add){edit.name="Part "+std::to_string(commands_.arrangerSettings().style.parts.size()+1);edit.value.channel=int(commands_.arrangerSettings().style.parts.size()%16)+1;}
    const auto next=action==control::ArrangerPartsEdit::Action::add || action==control::ArrangerPartsEdit::Action::duplicate?int(commands_.arrangerSettings().style.parts.size()):action==control::ArrangerPartsEdit::Action::move?edit.destination:selected_;
    finish(commands_.execute(edit,revision_),next);
}
void ArrangerPartControls::update(bool nameOnly)
{
    if(syncing_)return;const auto& cfg=commands_.arrangerSettings();if(selected_<0 || selected_>=int(cfg.style.parts.size()))return;
    control::ArrangerPartsEdit edit;edit.action=control::ArrangerPartsEdit::Action::update;edit.part=selected_;edit.value=cfg.style.parts[selected_];edit.value.volume=cfg.parts[selected_].volume;edit.value.pan=cfg.parts[selected_].pan;edit.value.enabled=cfg.parts[selected_].enabled;
    if(nameOnly)edit.value.name=name_.getText().toStdString();
    else{edit.value.role=static_cast<model::ArrangerRole>(role_.getSelectedId()-1);edit.value.channel=int(channel_.getValue());edit.value.volume=volume_.getValue();edit.value.pan=pan_.getValue();edit.value.enabled=enabled_.getToggleState();}
    finish(commands_.execute(edit,nameOnly?nameRevision_:revision_),selected_);
}
void ArrangerPartControls::resized()
{
    auto first=getLocalBounds().removeFromTop(28);const int buttonWidth=84;
    down_.setBounds(first.removeFromRight(buttonWidth).reduced(2,0));up_.setBounds(first.removeFromRight(buttonWidth).reduced(2,0));remove_.setBounds(first.removeFromRight(buttonWidth).reduced(2,0));duplicate_.setBounds(first.removeFromRight(buttonWidth+15).reduced(2,0));add_.setBounds(first.removeFromRight(buttonWidth+20).reduced(2,0));
    const int third=first.getWidth()/3;parts_.setBounds(first.removeFromLeft(third).reduced(2,0));name_.setBounds(first.removeFromLeft(third).reduced(2,0));role_.setBounds(first.reduced(2,0));
    auto second=getLocalBounds().withTrimmedTop(34).removeFromTop(28);enabled_.setBounds(second.removeFromLeft(105));channelLabel_.setBounds(second.removeFromLeft(92));channel_.setBounds(second.removeFromLeft(108));volumeLabel_.setBounds(second.removeFromLeft(104));volume_.setBounds(second.removeFromLeft(108));panLabel_.setBounds(second.removeFromLeft(104));pan_.setBounds(second.removeFromLeft(108));font_.setBounds(second.removeFromLeft(110).reduced(3,0));sampler_.setBounds(second.removeFromLeft(100).reduced(3,0));vst_.setBounds(second.removeFromLeft(80).reduced(3,0));
}
bool ArrangerPartControls::runSmokeTest()
{
    if(commands_.arrangerSettings().style.parts.empty())return false;const auto original=commands_.arrangerSettings().style.parts.size();add_.onClick();if(commands_.arrangerSettings().style.parts.size()!=original+1)return false;
    name_.setText("QA Strings",false);name_.onReturnKey();role_.setSelectedId(int(model::ArrangerRole::phrase)+1,juce::sendNotificationSync);channel_.setValue(12,juce::sendNotificationSync);pan_.setValue(-.35,juce::sendNotificationSync);
    const auto edited=commands_.arrangerSettings().style.parts[selected_];if(edited.name!="QA Strings" || edited.role!=model::ArrangerRole::phrase || edited.channel!=12 || std::abs(edited.pan+.35)>1e-9){std::cerr<<"Part controls edited name="<<edited.name<<" role="<<int(edited.role)<<" channel="<<edited.channel<<" pan="<<edited.pan<<'\n';return false;}
    duplicate_.onClick();if(commands_.arrangerSettings().style.parts.size()!=original+2)return false;up_.onClick();if(selected_!=int(original))return false;remove_.onClick();if(commands_.arrangerSettings().style.parts.size()!=original+1)return false;
    return true;
}
}

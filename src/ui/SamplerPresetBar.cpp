#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/SamplerPresetBar.h>
namespace opendaw::ui
{
SamplerPresetBar::SamplerPresetBar(control::CommandService& api,model::ObjectId track):commands_(api),track_(track)
{
 for(auto* c:std::initializer_list<juce::Component*>{&presets_,&save_,&load_,&rename_,&remove_,&refresh_,&status_,&binding_})addAndMakeVisible(c);
 presets_.setComponentID("sampler-presets");status_.setComponentID("sampler-preset-status");binding_.setComponentID("sampler-preset-binding");
 presets_.onChange=[this]{auto i=presets_.getSelectedId()-1;selectedId_=i>=0 && i<static_cast<int>(entries_.size())?entries_[i].id:std::string{};};
 save_.onClick=[this]{prompt(false);};rename_.onClick=[this]{prompt(true);};remove_.onClick=[this]{remove();};
 load_.onClick=[this]{if(!selectedId_.empty())send(control::LoadSamplerPreset{selectedId_,track_});};refresh_.onClick=[this]{send(control::ListSamplerPresets{});};
 refresh();startTimerHz(10);
}
control::Result SamplerPresetBar::send(const control::Command& c)
{auto r=onCommand?onCommand(c):commands_.execute(c);localError_=r.ok()?std::string{}:l10n::errorText(r.error).render().toStdString();if(!r.ok())status_.setText(juce::String::fromUTF8(localError_.c_str()),juce::dontSendNotification);return r;}
void SamplerPresetBar::refresh()
{
 entries_.clear();for(std::size_t offset=0;;){auto page=commands_.savedSamplerPresets(offset);entries_.insert(entries_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}
 presets_.clear(juce::dontSendNotification);presets_.setTextWhenNothingSelected(juce::String::fromUTF8("Eigenes Sampler-Preset auswählen"));
 for(std::size_t i=0;i<entries_.size();++i){const auto& e=entries_[i];presets_.addItem(juce::String::fromUTF8(e.name.c_str())+" ["+e.id.substr(0,8)+"]"+(e.result.ok()?(e.missingFiles?" [WAV fehlt]":""):juce::String::fromUTF8(" [Beschädigt]")),static_cast<int>(i+1));if(e.id==selectedId_)presets_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);}
}
void SamplerPresetBar::prompt(bool rename)
{
 if(commands_.samplerPresetBusy())return;if(!rename && hasDraft && hasDraft()){localError_=std::string("Zonen-/Instrumentänderungen zuerst anwenden.");return;}std::string previous,id;
 if(rename){for(const auto& e:entries_)if(e.id==selectedId_){previous=e.name;id=e.id;}if(id.empty())return;}
 const auto binding=commands_.samplerPresetBinding(track_);auto* dialog=new juce::AlertWindow(rename?"Sampler-Preset umbenennen":"Sampler-Preset speichern unter", juce::String::fromUTF8("Speichert den angewendeten Samplerzustand unabhängig vom Projekt. WAVs werden extern referenziert."),juce::MessageBoxIconType::NoIcon,this);
 dialog->addTextEditor("name",juce::String::fromUTF8((rename?previous:binding.name).c_str()),"Presetname:");dialog->addButton(rename?l10n::tr("common.rename"):"Sampler-Preset speichern",1,juce::KeyPress(juce::KeyPress::returnKey));dialog->addButton(l10n::tr("common.cancel"),0,juce::KeyPress(juce::KeyPress::escapeKey));
 const juce::Component::SafePointer<SamplerPresetBar> safe(this);const juce::Component::SafePointer<juce::AlertWindow> alert(dialog);
 dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,alert,rename,previous,id](int result){if(!safe || !alert || result!=1)return;auto name=alert->getTextEditorContents("name").toStdString();if(rename)safe->send(control::RenameSamplerPreset{id,name,previous});else if(!safe->hasDraft || !safe->hasDraft())safe->send(control::SaveSamplerPreset{safe->track_,name});}),true);
}
void SamplerPresetBar::remove()
{
 for(const auto& e:entries_)if(e.id==selectedId_)
 {
  const juce::Component::SafePointer<SamplerPresetBar> safe(this);
  juce::AlertWindow::showAsync(juce::MessageBoxOptions().withAssociatedComponent(this).withIconType(juce::MessageBoxIconType::WarningIcon).withTitle(juce::String::fromUTF8("Sampler-Preset löschen"))
   .withMessage(juce::String::fromUTF8(e.name.c_str())+juce::String::fromUTF8(" dauerhaft löschen?\nID: ")+e.id+"\nWAV-Dateien und Projektinstrument bleiben erhalten.").withButton(l10n::tr("style.clear_ascii")).withButton(l10n::tr("common.cancel")),[safe,e](int result){if(safe && result==1)safe->send(control::DeleteSamplerPreset{e.id,e.name});});return;
 }
}
void SamplerPresetBar::timerCallback()
{
 if(initial_ && !commands_.samplerPresetBusy() && !commands_.instrumentPresetBusy()){initial_=false;send(control::ListSamplerPresets{});}
 commands_.pollSamplerPresets();auto s=commands_.samplerPresetStatus();
 if(s.operationId && (s.operationId!=operation_ || s.state!=state_)){operation_=s.operationId;state_=s.state;if(s.result.ok() && s.state==control::PluginOperationState::completed && !s.presetId.empty())selectedId_=s.presetId;refresh();}
 const bool draft=hasDraft && hasDraft();const auto b=commands_.samplerPresetBinding(track_);
 binding_.setText((b.id.empty()?juce::String("Eigenes Preset: noch nicht gespeichert"):juce::String::fromUTF8(b.name.c_str())+(b.dirty?" * (Preset ungespeichert)":" (Preset gespeichert)"))+(draft?" | Zone/Einstellungen zuerst anwenden":" | Projekt separat speichern"),juce::dontSendNotification);
 status_.setText(juce::String::fromUTF8((localError_.empty()?s.message:localError_).c_str()),juce::dontSendNotification);const auto directory=commands_.samplerPresetDirectory().u8string();status_.setTooltip(juce::String::fromUTF8(reinterpret_cast<const char*>(directory.data()),static_cast<int>(directory.size())));
 bool valid=false,selected=false,sampler=false;for(const auto& e:entries_)if(e.id==selectedId_){selected=true;valid=e.result.ok();}for(const auto& t:commands_.tracks().items)if(t.id==track_)sampler=t.instrument.kind==model::InstrumentKind::sampler;
 const bool busy=commands_.samplerPresetBusy() || commands_.instrumentPresetBusy();save_.setEnabled(!busy && sampler && !draft);load_.setEnabled(!busy && valid);rename_.setEnabled(!busy && valid);remove_.setEnabled(!busy && selected);refresh_.setEnabled(!busy);presets_.setEnabled(!busy);
}
void SamplerPresetBar::resized()
{auto r=getLocalBounds();auto row=r.removeFromTop(27);presets_.setBounds(row.removeFromLeft(280).reduced(2));save_.setBounds(row.removeFromLeft(250).reduced(2));load_.setBounds(row.removeFromLeft(110).reduced(2));rename_.setBounds(row.removeFromLeft(130).reduced(2));remove_.setBounds(row.removeFromLeft(110).reduced(2));refresh_.setBounds(row.reduced(2));binding_.setBounds(r.removeFromTop(20));status_.setBounds(r);}
}

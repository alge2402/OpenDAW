#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/InstrumentPresetPanel.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>

namespace opendaw::ui
{
InstrumentPresetPanel::InstrumentPresetPanel(control::CommandService& commands):commands_(commands),hostProgress_(commands,false)
{
    setName(l10n::tr("plugins.my_presets"));
    for(auto* c:std::initializer_list<juce::Component*>{&title_,&targetLabel_,&hint_,&details_,&progress_,&targetBox_,&pluginFilter_,&presets_,&name_,&library_,&search_,&save_,&load_,&rename_,&remove_,&refresh_,&cancel_,&hostProgress_})addAndMakeVisible(c);
    title_.setText(l10n::tr("plugins.my_presets"),juce::dontSendNotification);title_.setFont(juce::FontOptions(22));
    targetLabel_.setText("Ziel: MIDI-Instrumentenspur",juce::dontSendNotification);
    hint_.setText(juce::String::fromUTF8("Einmal im Plugin einrichten, dann den gesamten Zustand lokal speichern.\nLaden ersetzt das Instrument und dessen Parameterautomation; MIDI-Clips und Transposition bleiben erhalten.\nNative Plugin-Aufrufe können die GUI blockieren. Ein Signal für vollständig geladene Samples ist nicht verfügbar."),juce::dontSendNotification);
    name_.setTextToShowWhenEmpty(juce::String::fromUTF8("Presetname (auch für Umbenennen)"),theme::muted);library_.setTextToShowWhenEmpty("Instrument / Library (optional)",theme::muted);
    search_.setTextToShowWhenEmpty("Gespeicherte Presets nach Name / Library suchen",theme::muted);
    search_.setComponentID("preset-search");pluginFilter_.setComponentID("preset-plugin-filter");progress_.setComponentID("preset-progress");name_.setComponentID("preset-name");library_.setComponentID("preset-library");presets_.setComponentID("saved-presets");targetBox_.setComponentID("preset-target");
    search_.onTextChange=pluginFilter_.onChange=[this]{if(!refreshing_)filter();};presets_.onChange=[this]{selected();};
    targetBox_.onChange=[this]{const auto i=targetBox_.getSelectedId()-1;if(!refreshing_ && i>=0 && i<static_cast<int>(tracks_.size()))target_=tracks_[i];};
    refresh_.onClick=[this]{send(control::ListSavedInstrumentPresets{});};
    save_.onClick=[this]{model::ObjectId slot{};for(const auto& s:commands_.pluginSlots().items)if(s.channel==target_ && s.instrument)slot=s.id;
        send(control::SaveInstrumentPreset{slot,name_.getText().trim().toStdString(),library_.getText().trim().toStdString()});};
    load_.onClick=[this]{loadSelected();};
    rename_.onClick=[this]
    {
        const auto i=presets_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size()))return;
        const auto entry=filtered_[i];const auto next=name_.getText().trim().toStdString();
        const juce::Component::SafePointer<InstrumentPresetPanel> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Preset umbenennen")
            .withMessage(juce::String(entry.preset.name)+" in "+juce::String(next)+" umbenennen?\nID: "+entry.preset.id).withButton(l10n::tr("common.rename")).withButton(l10n::tr("common.cancel")),
            [safe,entry,next](int result){if(safe && result==1)safe->send(control::RenameInstrumentPreset{entry.preset.id,next,entry.preset.name});});
    };
    remove_.onClick=[this]
    {
        const auto i=presets_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size()))return;const auto entry=filtered_[i];
        const juce::Component::SafePointer<InstrumentPresetPanel> safe(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon).withTitle(juce::String::fromUTF8("Preset löschen"))
            .withMessage(juce::String(entry.preset.name)+juce::String::fromUTF8(" dauerhaft aus der lokalen Presetbibliothek löschen?\nID: ")+entry.preset.id+juce::String::fromUTF8("\nIm Projekt gespeicherte Zustände bleiben erhalten.")).withButton(l10n::tr("style.clear_ascii")).withButton(l10n::tr("common.cancel")),
            [safe,entry](int result){if(safe && result==1)safe->send(control::DeleteInstrumentPreset{entry.preset.id,entry.preset.name});});
    };
    cancel_.onClick=[this]{send(control::CancelInstrumentPreset{commands_.instrumentPresetStatus().operationId});};
    refresh();startTimerHz(10);
}
control::Result InstrumentPresetPanel::send(const control::Command& c)
{const auto r=onCommand?onCommand(c):commands_.execute(c);if(!r.ok())progress_.setText(l10n::errorText(r.error),juce::dontSendNotification);return r;}
void InstrumentPresetPanel::setTarget(model::ObjectId id){target_=id;revision_=~std::uint64_t{};refresh();}
void InstrumentPresetPanel::refresh()
{
    refreshing_=true;revision_=commands_.snapshot().revision;tracks_.clear();targetBox_.clear(juce::dontSendNotification);
    for(std::size_t offset=0;;){const auto page=commands_.tracks(offset);for(const auto& track:page.items)if(track.kind==model::TrackKind::midi){tracks_.push_back(track.id);targetBox_.addItem(juce::String(track.name)+" ["+juce::String(track.id)+"]",static_cast<int>(tracks_.size()));if(track.id==target_)targetBox_.setSelectedId(static_cast<int>(tracks_.size()),juce::dontSendNotification);}if(!page.nextOffset)break;offset=*page.nextOffset;}
    if(!targetBox_.getSelectedId()){target_=tracks_.empty()?0:tracks_.front();if(target_)targetBox_.setSelectedId(1,juce::dontSendNotification);}
    const auto oldKey=pluginFilter_.getSelectedId()>1 && pluginFilter_.getSelectedId()-2<static_cast<int>(pluginKeys_.size())?pluginKeys_[pluginFilter_.getSelectedId()-2]:std::string{};
    entries_.clear();for(std::size_t offset=0;;){auto page=commands_.savedInstrumentPresets(offset);entries_.insert(entries_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}
    pluginFilter_.clear(juce::dontSendNotification);pluginFilter_.addItem("Alle Plugins",1);pluginKeys_.clear();
    for(const auto& e:entries_)if(!e.preset.plugin.key.empty() && std::find(pluginKeys_.begin(),pluginKeys_.end(),e.preset.plugin.key)==pluginKeys_.end()){pluginKeys_.push_back(e.preset.plugin.key);pluginFilter_.addItem(e.preset.plugin.name,static_cast<int>(pluginKeys_.size()+1));}
    const auto old=std::find(pluginKeys_.begin(),pluginKeys_.end(),oldKey);pluginFilter_.setSelectedId(old==pluginKeys_.end()?1:static_cast<int>(old-pluginKeys_.begin()+2),juce::dontSendNotification);
    refreshing_=false;filter();
}
void InstrumentPresetPanel::filter()
{
    const auto i=presets_.getSelectedId()-1;const auto old=i>=0 && i<static_cast<int>(filtered_.size())?filtered_[i].preset.id:std::string{};
    filtered_.clear();presets_.clear(juce::dontSendNotification);
    const auto query=search_.getText().toLowerCase();const auto plugin=pluginFilter_.getSelectedId()-2;
    for(const auto& e:entries_)
    {
        if(!juce::String(e.preset.name+" "+e.preset.library).toLowerCase().contains(query))continue;
        if(plugin>=0 && plugin<static_cast<int>(pluginKeys_.size()) && e.preset.plugin.key!=pluginKeys_[plugin])continue;
        filtered_.push_back(e);presets_.addItem(juce::String(e.preset.name)+" | "+e.preset.plugin.name+" | "+e.preset.id.substr(0,8)+(e.result.ok()?(e.available?"":" [Plugin fehlt]"):juce::String::fromUTF8(" [Beschädigt]")),static_cast<int>(filtered_.size()));
        if(e.preset.id==old)presets_.setSelectedId(static_cast<int>(filtered_.size()),juce::dontSendNotification);
    }
    presets_.setTextWhenNothingSelected(juce::String::fromUTF8("Gespeichertes Preset auswählen (")+juce::String(static_cast<int>(filtered_.size()))+")");selected();
}
void InstrumentPresetPanel::selected()
{
    updateActions();
    const auto i=presets_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size())){details_.setText("Speicherort: "+juce::String(commands_.instrumentPresetDirectory().generic_string()),juce::dontSendNotification);return;}
    const auto& e=filtered_[i];name_.setText(e.preset.name,false);library_.setText(e.preset.library,false);
    details_.setText(juce::String(e.preset.library)+" | "+e.preset.plugin.vendor+" | Version "+e.preset.identity.version+"\nKlasse: "+e.preset.identity.classId+"\nID: "+e.preset.id+" | Schema "+juce::String(e.preset.schemaVersion)+" | "+e.preset.savedUtc+"\nState: "+juce::String(static_cast<juce::int64>(e.preset.stateBytes))+" Bytes | CRC32 "+juce::String::toHexString(static_cast<int>(e.preset.stateCrc))+"\n"+e.message,juce::dontSendNotification);
}
void InstrumentPresetPanel::loadSelected()
{
    const auto i=presets_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size()))return;
    const control::LoadInstrumentPreset command{filtered_[i].preset.id,target_};bool replacing=false;
    for(const auto& slot:commands_.pluginSlots().items)if(slot.instrument && slot.channel==target_)replacing=true;
    if(!replacing){send(command);return;}
    const juce::Component::SafePointer<InstrumentPresetPanel> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Instrument ersetzen")
        .withMessage(juce::String::fromUTF8("Das Instrument und seine Parameterautomation auf der ausgewählten MIDI-Spur ersetzen?\nMIDI-Clips bleiben erhalten. Ein erfolgreiches Laden kann per Undo rückgängig gemacht werden.")).withButton("Preset laden").withButton(l10n::tr("common.cancel")),
        [safe,command](int result){if(safe && result==1)safe->send(command);});
}
void InstrumentPresetPanel::updateActions()
{
    const auto status=commands_.instrumentPresetStatus();
    const bool busy=commands_.instrumentPresetBusy();const auto i=presets_.getSelectedId()-1;const bool valid=i>=0 && i<static_cast<int>(filtered_.size());
    bool instrument=false;for(const auto& slot:commands_.pluginSlots().items)if(slot.instrument && slot.channel==target_)instrument=true;
    save_.setEnabled(!busy && instrument);load_.setEnabled(!busy && target_ && valid && filtered_[i].result.ok() && filtered_[i].available);
    rename_.setEnabled(!busy && valid && filtered_[i].result.ok());remove_.setEnabled(!busy && valid);refresh_.setEnabled(!busy);targetBox_.setEnabled(!busy);cancel_.setEnabled(busy && status.phase!="PRESET_GRAPH_UPDATE");
}
void InstrumentPresetPanel::timerCallback()
{
    if(!isShowing())return;
    commands_.pollInstrumentPresets();const auto status=commands_.instrumentPresetStatus();
    if(commands_.snapshot().revision!=revision_ || status.finishedMs!=finished_){finished_=status.finishedMs;refresh();}
    updateActions();
    hostProgress_.setSlot(status.slotId);
    if(status.operationId){progress_.setText(juce::String(status.message)+"\n"+status.phase+" | "+pluginElapsed(status.startedMs,status.finishedMs)+(status.nativeCallActive?" | Nativer Aufruf: nicht sicher unterbrechbar":""),juce::dontSendNotification);}
}
void InstrumentPresetPanel::resized()
{
    auto r=getLocalBounds().reduced(16);title_.setBounds(r.removeFromTop(40));hint_.setBounds(r.removeFromTop(82));r.removeFromTop(12);
    auto row=r.removeFromTop(34);targetLabel_.setBounds(row.removeFromLeft(220));targetBox_.setBounds(row);r.removeFromTop(12);
    row=r.removeFromTop(34);name_.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(2));library_.setBounds(row.reduced(2));r.removeFromTop(8);
    row=r.removeFromTop(34);save_.setBounds(row.removeFromLeft(280));rename_.setBounds(row.removeFromLeft(170).reduced(2));remove_.setBounds(row.removeFromLeft(150).reduced(2));r.removeFromTop(24);
    row=r.removeFromTop(34);pluginFilter_.setBounds(row.removeFromRight(240).reduced(2));search_.setBounds(row.reduced(2));r.removeFromTop(8);presets_.setBounds(r.removeFromTop(36));details_.setBounds(r.removeFromTop(125));
    row=r.removeFromTop(34);load_.setBounds(row.removeFromLeft(250));refresh_.setBounds(row.removeFromLeft(180).reduced(2));cancel_.setBounds(row.removeFromLeft(190).reduced(2));r.removeFromTop(8);
    progress_.setBounds(r.removeFromTop(56));hostProgress_.setBounds(r.removeFromTop(70));
}
}

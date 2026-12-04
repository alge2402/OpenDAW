#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiControllerMappingsView.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
namespace opendaw::ui
{
using namespace control;
MidiControllerMappingsView::MidiControllerMappingsView(CommandService& commands,MidiControllers& controllers):commands_(commands),controllers_(controllers)
{
    assign_.setButtonText(l10n::tr("midi_learn.assign"));load_.setButtonText(l10n::tr("midi_learn.reload"));
    for(auto* c:std::initializer_list<juce::Component*>{&title_,&status_,&hint_,&channel_,&cc_,&kind_,&mode_,&track_,&slot_,&parameter_,&consume_,&learn_,&assign_,&cancel_,&remove_,&reset_,&save_,&load_,&adopt_,&previous_,&next_,&list_})addAndMakeVisible(c);
    for(auto* label:{&title_,&status_,&hint_}){label->setColour(l10n::Label::textColourId,theme::text);label->setFont(juce::FontOptions(12));}
    channel_.setComponentID("midi-learn-channel");cc_.setComponentID("midi-learn-cc");kind_.setComponentID("midi-learn-kind");mode_.setComponentID("midi-learn-mode");track_.setComponentID("midi-learn-track");slot_.setComponentID("midi-learn-slot");parameter_.setComponentID("midi-learn-parameter");list_.setComponentID("midi-learn-list");
    for(int i=1;i<=16;++i)channel_.addItem("Kanal "+juce::String(i),i);channel_.setSelectedId(1,juce::dontSendNotification);
    for(int i=0;i<128;++i)cc_.addItem("CC "+juce::String(i),i+1);cc_.setSelectedId(15,juce::dontSendNotification);
    for(int i=0;i<8;++i)kind_.addItem(controlKindName(static_cast<ControlKind>(i)),i+1);kind_.setSelectedId(1,juce::dontSendNotification);
    for(int i=0;i<4;++i)mode_.addItem(midiControlModeName(static_cast<MidiControlMode>(i)),i+1);mode_.setSelectedId(1,juce::dontSendNotification);
    kind_.onChange=[this]{if(updating_)return;const auto k=target().kind;mode_.setSelectedId(k==ControlKind::trackMute || k==ControlKind::trackSolo || k==ControlKind::pluginBypass?4:1,juce::dontSendNotification);slots();};
    track_.onChange=[this]{if(updating_)return;const auto i=track_.getSelectedId()-1;commands_.setControllerChannel(i>=0 && i<static_cast<int>(tracks_.size())?std::optional<model::ObjectId>(tracks_[i]):std::nullopt);slots();};
    slot_.onChange=[this]{if(!updating_){parameterOffset_=0;parameters();}};
    previous_.onClick=[this]{if(parameterOffset_>=128){parameterOffset_-=128;parameters();}};next_.onClick=[this]{if(more_){parameterOffset_+=128;parameters();}};
    learn_.onClick=[this]{controllers_.beginLearn();refresh();};cancel_.onClick=[this]{controllers_.cancelLearn();refresh();};
    assign_.onClick=[this]{MidiControlBinding b; b.channel=static_cast<std::uint8_t>(channel_.getSelectedId());b.cc=static_cast<std::uint8_t>(cc_.getSelectedId()-1);b.mode=static_cast<MidiControlMode>(mode_.getSelectedId()-1);b.consume=consume_.getToggleState();b.target=target();showResult(controllers_.assign(b),juce::String::fromUTF8("Zuordnung übernommen; Speichern schreibt das Benutzerprofil."));};
    remove_.onClick=[this]{showResult(controllers_.remove(static_cast<std::size_t>(list_.getSelectedRow())),"Zuordnung entfernt.");};
    reset_.onClick=[this]{showResult(controllers_.reset(),juce::String::fromUTF8("Standard ist eine leere Belegung. Speichern übernimmt sie dauerhaft."));};
    save_.onClick=[this]{showResult(controllers_.save(),"Benutzerprofil atomar gespeichert.");};load_.onClick=[this]{showResult(controllers_.reload(),"Benutzerprofil neu geladen.");};adopt_.onClick=[this]{showResult(controllers_.adoptDevice(),juce::String::fromUTF8("Profil bewusst mit dieser Gerätekennung verbunden; bitte speichern."));};
    hint_.setText(juce::String::fromUTF8("S61 MK2: Seite 1 CC14-21, Seite 2 CC22-29; Taster CC112-119 ohne Standardbelegung.\nAbsolut/Relativ bewusst prüfen und wählen. Spurziele folgen der Mixer-Zielspur."),juce::dontSendNotification);
    list_.setRowHeight(25);targets();refresh();
}
void MidiControllerMappingsView::targets()
{
    updating_=true;tracks_.clear();track_.clear(juce::dontSendNotification);tracks_.push_back(0);track_.addItem("Mixer-Ziel: MASTER",1);
    const auto selected=commands_.controllerChannel();selectedChannel_=selected;for(std::size_t at=0;;){auto page=commands_.tracks(at);for(const auto& t:page.items){tracks_.push_back(t.id);track_.addItem("Mixer-Ziel: "+juce::String::fromUTF8(t.name.c_str()),static_cast<int>(tracks_.size()));}if(!page.nextOffset)break;at=*page.nextOffset;}
    if(selected)for(std::size_t i=0;i<tracks_.size();++i)if(tracks_[i]==*selected)track_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);
    track_.setTextWhenNothingSelected(juce::String::fromUTF8("Mixer-Zielspur bewusst auswählen"));updating_=false;slots();
}
void MidiControllerMappingsView::slots()
{
    const auto old=slot_.getSelectedId()-1;const auto oldId=old>=0 && old<static_cast<int>(slots_.size())?slots_[old].id:0;slots_.clear();slot_.clear(juce::dontSendNotification);
    const auto selected=commands_.controllerChannel();if(selected)for(const auto& s:commands_.pluginSlots().items)if(s.channel==*selected){slots_.push_back(s);slot_.addItem(juce::String::fromUTF8(s.description.name.c_str())+" #"+juce::String(s.id),static_cast<int>(slots_.size()));if(s.id==oldId)slot_.setSelectedId(static_cast<int>(slots_.size()),juce::dontSendNotification);}
    if(!slot_.getSelectedId() && !slots_.empty())slot_.setSelectedId(1,juce::dontSendNotification);parameterOffset_=0;parameters();
}
void MidiControllerMappingsView::parameters()
{
    const auto previous=parameter_.getSelectedId()-1;const auto id=previous>=0 && previous<static_cast<int>(parameters_.size())?parameters_[previous].id:std::string{};parameters_.clear();parameter_.clear(juce::dontSendNotification);more_=false;
    const auto slot=slot_.getSelectedId()-1;if(slot>=0 && slot<static_cast<int>(slots_.size())){auto page=commands_.pluginParameters(slots_[slot].id,parameterOffset_,128);more_=page.nextOffset.has_value();for(const auto& p:page.items)if(p.automatable){parameters_.push_back(p);parameter_.addItem(juce::String::fromUTF8(p.name.c_str()),static_cast<int>(parameters_.size()));if(p.id==id)parameter_.setSelectedId(static_cast<int>(parameters_.size()),juce::dontSendNotification);}}
    if(!parameter_.getSelectedId() && !parameters_.empty())parameter_.setSelectedId(1,juce::dontSendNotification);
    const auto plugin=kind_.getSelectedId()==7 || kind_.getSelectedId()==8;slot_.setEnabled(plugin);parameter_.setEnabled(kind_.getSelectedId()==7);previous_.setEnabled(plugin && parameterOffset_>0);next_.setEnabled(plugin && more_);
}
MidiControlTarget MidiControllerMappingsView::target() const
{
    MidiControlTarget out;out.kind=static_cast<ControlKind>(kind_.getSelectedId()-1);const auto s=slot_.getSelectedId()-1,p=parameter_.getSelectedId()-1;
    if(out.kind==ControlKind::pluginParameter || out.kind==ControlKind::pluginBypass){if(s>=0 && s<static_cast<int>(slots_.size())){out.pluginKey=slots_[s].description.key;out.instrument=slots_[s].instrument;}if(out.kind==ControlKind::pluginParameter && p>=0 && p<static_cast<int>(parameters_.size()))out.parameter=parameters_[p].id;}return out;
}
void MidiControllerMappingsView::selectTarget(const ControlTarget& target)
{
    commands_.setControllerChannel(target.kind==ControlKind::masterVolume || target.kind==ControlKind::masterPan?0:target.object);kind_.setSelectedId(static_cast<int>(target.kind)+1,juce::dontSendNotification);targets();controllers_.beginLearn();refresh();
}
void MidiControllerMappingsView::showResult(Result result,const juce::String& message)
{status_.setText(result.ok()?message:juce::String(juce::String::fromUTF8("Nicht übernommen: "))+juce::String::fromUTF8(errorMessage(result.error))+(result.error==Error::busy?"; bestehende Kanal/CC-Zuordnung zuerst entfernen.":""),juce::dontSendNotification);list_.updateContent();list_.repaint();}
void MidiControllerMappingsView::refresh()
{
    const auto revision=commands_.snapshot().revision;if(revision!=revision_ || selectedChannel_!=commands_.controllerChannel()){revision_=revision;targets();}
    const auto& state=controllers_.status();title_.setText("Controller-Zuordnungen / MIDI Learn | "+juce::String::fromUTF8(state.name.c_str())+"\n"+(state.identityMatches?juce::String::fromUTF8("Gerätekennung passt"):juce::String::fromUTF8("Gerätekennung abweichend"))+" | "+(state.dirty?"Profil ungespeichert":juce::String::fromUTF8("Profil unverändert")),juce::dontSendNotification);
    if(received_!=state.received){received_=state.received;title_.setColour(l10n::Label::textColourId,theme::accent);status_.setText("Empfang #"+juce::String(state.received)+": Kanal "+juce::String(state.last.channel)+" CC "+juce::String(state.last.cc)+" = "+juce::String(state.last.value)+" | Queue "+juce::String(state.overflows)+" | Konf "+juce::String(state.contention)+" | Alt "+juce::String(state.stale)+" | Abg "+juce::String(state.rejected)+"\n"+juce::String::fromUTF8(state.message.c_str()),juce::dontSendNotification);}else title_.setColour(l10n::Label::textColourId,theme::text);
    if(state.candidate && candidateEpoch_!=state.learned.epoch){candidateEpoch_=state.learned.epoch;channel_.setSelectedId(state.learned.channel,juce::dontSendNotification);cc_.setSelectedId(state.learned.cc+1,juce::dontSendNotification);}
    if(status_.getText().isEmpty())status_.setText(juce::String::fromUTF8(state.message.c_str()),juce::dontSendNotification);
    learn_.setButtonText(state.learning?"Regler bewegen...":"MIDI Learn");cancel_.setEnabled(state.learning || state.candidate);adopt_.setEnabled(state.eligible && state.connected && !state.identityMatches);list_.updateContent();list_.repaint();
}
int MidiControllerMappingsView::getNumRows(){return static_cast<int>(controllers_.profile().bindings.size());}
void MidiControllerMappingsView::paintListBoxItem(int row,juce::Graphics& g,int w,int h,bool selected)
{
    if(row<0 || row>=getNumRows())return;const auto& b=controllers_.profile().bindings[row];g.fillAll(selected?theme::header:theme::panel);g.setColour(theme::text);g.setFont(juce::FontOptions(12));
    const auto valid=controllers_.resolve(b.target).has_value();g.drawText("Ch "+juce::String(b.channel)+" CC "+juce::String(b.cc)+" -> "+controlKindName(b.target.kind)+(b.target.parameter.empty()?"":" / "+juce::String::fromUTF8(b.target.parameter.c_str()))+" | "+midiControlModeName(b.mode)+" | "+(valid?"Ziel bereit":"Ziel fehlt / mehrdeutig")+(b.consume?" | exklusiv":" | MIDI weiterleiten"),5,0,w-10,h,juce::Justification::centredLeft);
}
void MidiControllerMappingsView::selectedRowsChanged(int row){remove_.setEnabled(row>=0 && row<getNumRows());}
void MidiControllerMappingsView::resized()
{
    const auto w=getWidth();title_.setBounds(0,0,w,42);track_.setBounds(0,44,w/2-5,27);kind_.setBounds(w/2,44,w/2,27);
    slot_.setBounds(0,77,w/2-5,27);parameter_.setBounds(w/2,77,w/2,27);previous_.setBounds(w/2,109,115,24);next_.setBounds(w/2+120,109,115,24);
    channel_.setBounds(0,139,105,27);cc_.setBounds(112,139,100,27);mode_.setBounds(220,139,w-220,27);consume_.setBounds(0,172,w,25);
    learn_.setBounds(0,202,145,28);assign_.setBounds(151,202,130,28);cancel_.setBounds(287,202,160,28);adopt_.setBounds(453,202,w-453,28);
    status_.setBounds(0,234,w,40);list_.setBounds(0,279,w,101);const int bw=(w-18)/4;
    remove_.setBounds(0,386,bw,26);reset_.setBounds(bw+6,386,bw,26);save_.setBounds(2*(bw+6),386,bw,26);load_.setBounds(3*(bw+6),386,bw,26);hint_.setBounds(0,417,w,40);
}
}

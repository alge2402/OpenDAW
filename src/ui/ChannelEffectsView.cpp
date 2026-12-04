#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ChannelEffectsView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/PluginUtilityWindow.h>
namespace opendaw::ui
{
ChannelEffectsView::ChannelEffectsView(control::CommandService& api,model::ObjectId channel):commands_(api),channel_(channel),automation_(api)
{
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);viewport_.setScrollBarsShown(true,true);
    for(auto* c:std::initializer_list<juce::Component*>{&list_,&name_,&identifier_,&bypass_,&add_,&apply_,&remove_,&up_,&down_,&plugins_,&editor_,&chain_,&status_,&flow_,&automation_})content_.addAndMakeVisible(c);
    chain_.setMultiLine(true);chain_.setReadOnly(true);chain_.setCaretVisible(false);chain_.setScrollbarsShown(true);
    name_.setTextToShowWhenEmpty(l10n::tr("fx.name_hint"),theme::muted);identifier_.setTextToShowWhenEmpty(l10n::tr("fx.id_hint"),theme::muted);name_.setInputRestrictions(128);identifier_.setInputRestrictions(128);
    list_.onChange=[this]{const auto n=list_.getSelectedId()-1;selected_=n>=0 && n<static_cast<int>(slots_.size())?slots_[n].id:0;select();};
    add_.setButtonText(l10n::tr("fx.add"));add_.onClick=[this]{showBrowser(true);};
    plugins_.setTooltip(juce::String::fromUTF8("Ausgewählten Insert ersetzen; neue Instanz-ID. Undo stellt Zustand und Automation wieder her."));
    apply_.onClick=[this]{send(control::EditChannelEffect{channel_,selected_,name_.getText().toStdString(),identifier_.getText().toStdString(),bypass_.getToggleState()});};
    name_.onReturnKey=apply_.onClick;identifier_.onReturnKey=apply_.onClick;
    bypass_.onClick=apply_.onClick;remove_.onClick=[this]{send(control::DeleteChannelEffect{channel_,selected_});};
    up_.onClick=[this]{const auto n=list_.getSelectedId()-1;if(n>0)send(control::MoveChannelEffect{channel_,selected_,static_cast<std::size_t>(n-1)});};
    down_.onClick=[this]{const auto n=list_.getSelectedId()-1;if(n>=0 && n+1<static_cast<int>(slots_.size()))send(control::MoveChannelEffect{channel_,selected_,static_cast<std::size_t>(n+1)});};
    plugins_.onClick=[this]{showBrowser(false);};
    automation_.onCommand=[this](const control::Command& c){const auto r=onCommand?onCommand(c):commands_.execute(c);if(!r.ok())status_.setText(l10n::errorText(r.error),juce::dontSendNotification);return r;};
    editor_.onClick=[this]{const juce::Component::SafePointer<ChannelEffectsView> safe(this);const auto r=commands_.execute(control::PluginAction{control::PluginActionKind::editor,selected_});if(safe && !r.ok())safe->status_.setText(l10n::errorText(r.error),juce::dontSendNotification);};
    flow_.setText(channel_?"Instrument / Audioclips / Monitoring -> FX-Inserts -> Gain / Pan -> Master":"Spursumme -> Master-FX-Inserts -> Master-Gain / Pan",juce::dontSendNotification);
    setSize(820,700);refresh();startTimerHz(5);
}
ChannelEffectsView::~ChannelEffectsView(){stopTimer();delete browser_.getComponent();viewport_.setViewedComponent(nullptr,false);}
void ChannelEffectsView::showBrowser(bool append)
{
    delete browser_.getComponent();auto view=std::make_unique<PluginBrowser>(commands_,channel_,append?0:selected_,true,append);
    const juce::Component::SafePointer<ChannelEffectsView> safe(this);
    view->onCommand=[safe](const control::Command& c){
        if(!safe)return control::Result{control::Error::pluginUnavailable};
        const auto handler=safe->onCommand;auto& commands=safe->commands_;const auto r=handler?handler(c):commands.execute(c);
        if(safe){if(r.ok() && r.id && std::holds_alternative<control::PluginTransaction>(c))safe->selected_=r.id;safe->refresh();}return r;
    };
    browser_=new PluginUtilityWindow(append?l10n::Text("VST3-FX hinzufügen"):l10n::Text("VST3-FX ersetzen / Parameter"),std::move(view),*this,true);
}
void ChannelEffectsView::send(control::MixerEdit e)
{
    const juce::Component::SafePointer<ChannelEffectsView> safe(this);const auto handler=onCommand;
    const control::Command c=control::MixerTransaction{{std::move(e)}};const auto r=handler?handler(c):commands_.execute(c);
    if(!safe)return;
    if(r.ok() && r.id)selected_=r.id;refresh();if(!r.ok())status_.setText(l10n::errorText(r.error),juce::dontSendNotification);
}
void ChannelEffectsView::refresh()
{
    revision_=commands_.snapshot().revision;runtime_=commands_.pluginRuntimeGeneration();const auto page=commands_.channelEffects(channel_);if(!page.result.ok()){status_.setText(l10n::errorText(page.result.error),juce::dontSendNotification);return;}
    slots_=page.items;list_.clear(juce::dontSendNotification);int selected=0;juce::String chain;
    for(std::size_t i=0;i<slots_.size();++i){auto label=juce::String(i+1)+". "+juce::String::fromUTF8(slots_[i].name.c_str())+" #"+juce::String(slots_[i].id)+(slots_[i].bypassed?" [Bypass]":"");list_.addItem(label,static_cast<int>(i+1));chain+=label+"\n";if(slots_[i].id==selected_)selected=static_cast<int>(i+1);}
    chain_.setText(chain.isEmpty()?juce::String::fromUTF8("Leere FX-Kette - FX hinzufügen"):chain,false);
    if(!selected && !slots_.empty()){selected=1;selected_=slots_[0].id;}if(!selected)selected_=0;list_.setSelectedId(selected,juce::dontSendNotification);automation_.refresh(channel_,0);select();
}
void ChannelEffectsView::select()
{
    const auto i=list_.getSelectedId()-1;const bool ok=i>=0 && i<static_cast<int>(slots_.size());
    if(ok){name_.setText(juce::String::fromUTF8(slots_[i].name.c_str()),false);identifier_.setText(juce::String::fromUTF8(slots_[i].identifier.c_str()),false);bypass_.setToggleState(slots_[i].bypassed,juce::dontSendNotification);automation_.selectPlugin(selected_);}
    for(auto* c:std::initializer_list<juce::Component*>{&apply_,&remove_,&bypass_,&plugins_})c->setEnabled(ok);up_.setEnabled(ok && i>0);down_.setEnabled(ok && i+1<static_cast<int>(slots_.size()));add_.setEnabled(slots_.size()<model::maxMasterEffects);
    bool loaded=false;juce::String status=ok?"Insert nicht geladen / alter Metadaten-Slot":"Leere FX-Kette";
    for(const auto& s:commands_.pluginStatuses())if(s.slot==selected_){loaded=s.loaded;status=juce::String::fromUTF8(s.message.c_str())+" | Latenz: "+juce::String(s.latency)+" Samples"+(s.missing?" | Plugin fehlt, State bleibt erhalten":"");}
    status_.setText(status,juce::dontSendNotification);editor_.setEnabled(loaded);automation_.setEnabled(ok);
}
void ChannelEffectsView::timerCallback(){if(commands_.snapshot().revision!=revision_ || commands_.pluginRuntimeGeneration()!=runtime_)refresh();}
void ChannelEffectsView::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void ChannelEffectsView::resized()
{
    viewport_.setBounds(getLocalBounds());content_.setSize(std::max(780,getWidth()-16),std::max(680,getHeight()-16));auto r=content_.getLocalBounds().reduced(16);
    flow_.setBounds(r.removeFromTop(30));chain_.setBounds(r.removeFromTop(110));r.removeFromTop(8);list_.setBounds(r.removeFromTop(30));r.removeFromTop(8);
    auto line=r.removeFromTop(30);name_.setBounds(line.removeFromLeft(line.getWidth()/2).reduced(0,2));identifier_.setBounds(line.reduced(4,2));
    line=r.removeFromTop(32);bypass_.setBounds(line.removeFromLeft(120));status_.setBounds(line);
    line=r.removeFromTop(32);for(auto* b:{&add_,&apply_,&remove_,&up_,&down_})b->setBounds(line.removeFromLeft(142).reduced(2));
    line=r.removeFromTop(34);plugins_.setBounds(line.removeFromLeft(300).reduced(2));editor_.setBounds(line.removeFromLeft(160).reduced(2));r.removeFromTop(8);automation_.setBounds(r);
}
bool ChannelEffectsView::runSmokeTest()
{
    // Legacy metadata slots remain editable; the add button now opens the FX browser.
    send(control::AddChannelEffect{channel_,"Insert A","future:insert"});send(control::AddChannelEffect{channel_,"Insert B","future:insert"});if(slots_.size()!=2)return false;up_.onClick();name_.setText("Renamed Insert",false);bypass_.setToggleState(true,juce::dontSendNotification);apply_.onClick();return slots_[0].name=="Renamed Insert" && slots_[0].bypassed;
}
}

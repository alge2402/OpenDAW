#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/HostResourceView.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/DiagnosticReports.h>
#include <algorithm>
#include <opendaw/model/Diagnostics.h>
namespace opendaw::ui
{
PluginBrowser::PluginBrowser(control::CommandService& c,model::ObjectId channel,model::ObjectId effect,bool effectsOnly,bool append):presetsPanel_(c),effectsOnly_(effectsOnly),append_(append),scanProgress_(c,true),loadProgress_(c,false),commands_(c),channel_(channel),effect_(effect),slot_(effect)
{
    for(auto* p:std::initializer_list<juce::Component*>{&scanProgress_,&loadProgress_,&rescanAll_,&previousParameters_,&nextParameters_,&search_,&paths_,&vendor_,&type_,&category_,&list_,&channelBox_,&slotBox_,&parameter_,&favourites_,&instrument_,&enabled_,&scan_,&directory_,&scanPath_,&cancel_,&rescan_,&favourite_,&load_,&remove_,&editor_,&state_,&value_,&status_,&details_})addAndMakeVisible(p);
    search_.setTextToShowWhenEmpty(l10n::tr("plugins.search_hint"),theme::muted);paths_.setTextToShowWhenEmpty(l10n::tr("plugins.path_hint"),theme::muted);
    slotBox_.setTextWhenNothingSelected(l10n::tr("plugins.none_channel"));parameter_.setTextWhenNothingSelected(l10n::tr("plugins.choose_parameter"));
    type_.addItem(l10n::tr("plugins.all_types"),1);type_.addItem(l10n::tr("plugins.instruments_type"),2);type_.addItem(l10n::tr("plugins.effects_type"),3);type_.setSelectedId(1);
    search_.onTextChange=[this]{filter();};vendor_.onChange=type_.onChange=category_.onChange=favourites_.onClick=[this]{filter();};
    list_.addMouseListener(this,true);
    list_.onChange=[this]{selection();};channelBox_.onChange=[this]{if(refreshing_)return;const auto i=channelBox_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(channels_.size()) && channel_!=channels_[i]){channel_=channels_[i];slot_=0;effect_=0;refresh();}};
    previousParameters_.onClick=[this]{if(parameterOffset_>=128){parameterOffset_-=128;parameterPage();}};
    nextParameters_.onClick=[this]{if(moreParameters_){parameterOffset_+=128;parameterPage();}};
    slotBox_.onChange=[this]
    {
        if(refreshing_)return;const auto i=slotBox_.getSelectedId()-1;
        const auto selected=i>=0 && i<static_cast<int>(slots_.size())?slots_[i]:0;
        if(selected!=slot_)parameterOffset_=0;slot_=selected;parameterPage();selection();
    };
    parameter_.onChange=[this]{const auto i=parameter_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(parameters_.size()))value_.setValue(parameters_[i].value,juce::dontSendNotification);};
    value_.setRange(0,1,.0001);value_.setTextBoxStyle(l10n::Slider::TextBoxRight,false,85,24);
    value_.onDragStart=[this]{const auto i=parameter_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(parameters_.size()))return;const auto mode=commands_.channelAutomation(channel_);dragging_=mode.result.ok() && mode.info.mode==model::AutomationMode::write && commands_.engineTelemetry().playing;if(dragging_)dragging_=send(control::PluginAction{control::PluginActionKind::beginWrite,slot_,{},parameters_[i].id,value_.getValue()}).ok();};
    value_.onValueChange=[this]{if(refreshing_)return;const auto i=parameter_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(parameters_.size()))return;const auto& p=parameters_[i];if(dragging_)(void)send(control::PluginAction{control::PluginActionKind::updateWrite,slot_,{},p.id,value_.getValue()});else (void)send(control::PluginTransaction{{control::SetPluginParameter{slot_,p.id,p.name,value_.getValue()}}});};
    value_.onDragEnd=[this]{if(!dragging_)return;const auto i=parameter_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(parameters_.size()))(void)send(control::PluginAction{control::PluginActionKind::endWrite,slot_,{},parameters_[i].id,value_.getValue()});dragging_=false;};
    scan_.onClick=[this]{send(control::PluginAction{control::PluginActionKind::scan});};scanPath_.onClick=[this]{if(paths_.getText().isNotEmpty())send(control::PluginAction{control::PluginActionKind::scan,0,{paths_.getText().toStdString()}});};cancel_.onClick=[this]{send(control::PluginAction{control::PluginActionKind::cancel});};
    directory_.onClick=[this]{chooser_=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("VST3-Ordner auswählen"),juce::File::getCurrentWorkingDirectory());juce::Component::SafePointer<PluginBrowser> safe(this);chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe](const auto& f){if(safe && f.getResult().isDirectory()){safe->paths_.setText(f.getResult().getFullPathName());safe->scanPath_.triggerClick();}});};
    rescan_.onClick=[this]{const auto i=list_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(filtered_.size()))send(control::PluginAction{control::PluginActionKind::rescan,0,{filtered_[i].description.path}});};
    rescanAll_.onClick=[this]{send(control::PluginAction{control::PluginActionKind::rescan});};
    rescanAll_.setTooltip(juce::String::fromUTF8("Standardordner und gespeicherte Scanpfade einschließlich fehlerhafter Plugins erneut isoliert validieren"));
    favourite_.onClick=[this]{const auto i=list_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(filtered_.size()))send(control::PluginAction{control::PluginActionKind::favourite,0,{},filtered_[i].description.key,filtered_[i].favourite?0.0:1.0});};
    load_.onClick=[this]{
        const juce::Component::SafePointer<PluginBrowser> safe(this);
        const auto i=list_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size()))return;const auto& entry=filtered_[i];const auto& d=entry.description;control::PluginTransaction tx;
        if(append_)tx.edits.push_back(control::LoadPlugin{channel_,0,false,d,entry.classId});
        else if(slot_){const auto slots=commands_.pluginSlots().items;const auto s=std::find_if(slots.begin(),slots.end(),[&](const auto& p){return p.id==slot_;});if(!effectsOnly_ && s!=slots.end() && s->description.key==d.key)tx.edits.push_back(control::RelinkPlugin{slot_,d});else tx.edits.push_back(control::LoadPlugin{channel_,s!=slots.end() && !s->instrument?s->id:effect_,effectsOnly_?false:instrument_.getToggleState(),d,entry.classId});}
        else tx.edits.push_back(control::LoadPlugin{channel_,effect_,effectsOnly_?false:instrument_.getToggleState(),d,entry.classId});
        const auto r=send(tx);if(r.ok() && safe){safe->slot_=r.id;safe->effect_=0;safe->append_=false;safe->refresh();}
    };
    remove_.onClick=[this]{const juce::Component::SafePointer<PluginBrowser> safe(this);const auto r=send(control::PluginTransaction{{control::RemovePlugin{slot_}}});if(r.ok() && safe){safe->slot_=0;safe->refresh();}};
    enabled_.onClick=[this]{send(control::PluginTransaction{{control::EnablePlugin{slot_,enabled_.getToggleState()}}});};editor_.onClick=[this]{
        if(!slot_ || pendingEditor_)return;const auto slot=pendingEditor_=slot_;commands_.pluginEditorQueued(slot);editor_.setEnabled(false);
        const juce::Component::SafePointer<PluginBrowser> safe(this);
        // Give the existing 10-Hz views a frame to display the queued phase.
        // Native construction still runs on the JUCE message thread.
        juce::Timer::callAfterDelay(200,[safe,slot]{
            if(!safe || safe->pendingEditor_!=slot)return;
            safe->pendingEditor_=0;
            if(safe->slot_!=slot){safe->commands_.pluginEditorQueued(slot,true);safe->editor_.setEnabled(safe->slot_!=0);return;}
            (void)safe->send(control::PluginAction{control::PluginActionKind::editor,slot});
            if(safe)safe->editor_.setEnabled(safe->slot_!=0);
        });
    };state_.onClick=[this]{send(control::PluginAction{control::PluginActionKind::capture,slot_});};
    addAndMakeVisible(pluginsTab_);addAndMakeVisible(presetsTab_);addChildComponent(presetsPanel_);
    pluginsTab_.onClick=[this]{showPresets(false);};presetsTab_.onClick=[this]{presetsPanel_.setTarget(channel_);showPresets(true);if(!commands_.instrumentPresetBusy())send(control::ListSavedInstrumentPresets{});};
    presetsPanel_.onCommand=[this](const control::Command& c){return send(c);};
    if(effectsOnly_){type_.setSelectedId(3,juce::dontSendNotification);type_.setEnabled(false);channelBox_.setEnabled(false);presetsTab_.setVisible(false);load_.setButtonText(append_?l10n::tr("fx.add").render():"FX ersetzen");}
    // Keep every control reachable on small displays, including the scanner
    // and parameter pages. content_ outlives the viewport's non-owning view.
    const auto children=getChildren();for(auto* child:children)content_.addChildComponent(child);
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);viewport_.setScrollBarsShown(true,true);
    setSize(980,820);refresh();startTimerHz(10);
}
PluginBrowser::~PluginBrowser(){stopTimer();viewport_.setViewedComponent(nullptr,false);if(pendingEditor_)commands_.pluginEditorQueued(pendingEditor_,true);}
control::Result PluginBrowser::send(const control::Command& c)
{
    const juce::Component::SafePointer<PluginBrowser> safe(this);const auto handler=onCommand;
    const auto r=handler?handler(c):commands_.execute(c);
    // A native editor constructor may pump messages and close its caller.
    if(safe && !r.ok())safe->status_.setText(l10n::errorText(r.error),juce::dontSendNotification);return r;
}
void PluginBrowser::refresh()
{
    diagnostics::GuiOperation operation("PLUGIN_BROWSER_REFRESH");
    refreshing_=true;revision_=commands_.snapshot().revision;generation_=commands_.pluginRuntimeGeneration();
    const auto catalogRevision=commands_.pluginCatalogGeneration();const bool catalogChanged=catalogRevision_!=catalogRevision;
    if(catalogChanged)
    {
    const auto oldVendor=vendor_.getText(),oldCategory=category_.getText();std::vector<control::PluginEntry> next;
    std::optional<std::uint64_t> expected;
    for(std::size_t at=0;;){auto p=commands_.pluginCatalog(at,128,expected);if(!p.result.ok()){refreshing_=false;return;}generation_=p.runtimeGeneration;expected=generation_;next.insert(next.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}
    entries_=std::move(next);catalogRevision_=catalogRevision;
    vendor_.clear();category_.clear();vendor_.addItem("Alle Hersteller",1);category_.addItem("Alle Kategorien",1);juce::StringArray vendors,categories;for(const auto& e:entries_){vendors.addIfNotAlreadyThere(e.description.vendor);categories.addIfNotAlreadyThere(e.description.category);}vendors.sort(true);categories.sort(true);for(int i=0;i<vendors.size();++i)vendor_.addItem(vendors[i],i+2);for(int i=0;i<categories.size();++i)category_.addItem(categories[i],i+2);vendor_.setSelectedId(vendors.indexOf(oldVendor)+2,juce::dontSendNotification);category_.setSelectedId(categories.indexOf(oldCategory)+2,juce::dontSendNotification);
    }
    // Rebuilding view data is not a user channel change. An async clear()
    // notification runs after refreshing_ is false and used to re-enter this
    // method indefinitely, starving native mouse input while timers still ran.
    channels_={0};channelBox_.clear(juce::dontSendNotification);channelBox_.addItem("MASTER",1);channelBox_.setSelectedId(1,juce::dontSendNotification);for(std::size_t at=0;;){auto p=commands_.tracks(at);for(const auto& t:p.items){channels_.push_back(t.id);channelBox_.addItem(t.name,static_cast<int>(channels_.size()));if(t.id==channel_)channelBox_.setSelectedId(static_cast<int>(channels_.size()),juce::dontSendNotification);}if(!p.nextOffset)break;at=*p.nextOffset;}
    // Preserve the former fallback when the selected track disappears, without
    // depending on an accidental asynchronous ComboBox callback to apply it.
    if(std::find(channels_.begin(),channels_.end(),channel_)==channels_.end()){channel_=0;slot_=0;effect_=0;}
    slots_.clear();slotBox_.clear(juce::dontSendNotification);for(const auto& s:commands_.pluginSlots().items)if(s.channel==channel_){slots_.push_back(s.id);slotBox_.addItem(juce::String(s.instrument?"Instrument: ":"Insert: ")+juce::String::fromUTF8(s.description.name.c_str())+" #"+juce::String(s.id),static_cast<int>(slots_.size()));if(s.id==slot_)slotBox_.setSelectedId(static_cast<int>(slots_.size()),juce::dontSendNotification);}
    if(!append_ && !slotBox_.getSelectedId() && !slots_.empty())slotBox_.setSelectedId(1,juce::dontSendNotification);
    refreshing_=false;if(catalogChanged)filter();slotBox_.onChange();status_.setText(commands_.pluginScanStatus(),juce::dontSendNotification);
}
void PluginBrowser::filter()
{
    if(refreshing_)return;const auto selected=list_.getSelectedId()-1;const auto key=selected>=0 && selected<static_cast<int>(filtered_.size())?filtered_[selected].description.key:std::string{};filtered_.clear();list_.clear(juce::dontSendNotification);const auto search=search_.getText().toLowerCase();juce::StringArray labels;
    for(const auto& e:entries_){const auto& d=e.description;if(effectsOnly_ && (d.instrument || d.inputs<1 || d.inputs>2 || d.outputs<1 || d.outputs>2))continue;const auto text=juce::String(d.name+" "+d.vendor+" "+d.category).toLowerCase();if(!text.contains(search) || (vendor_.getSelectedId()>1 && vendor_.getText()!=juce::String(d.vendor)) || (category_.getSelectedId()>1 && category_.getText()!=juce::String(d.category)) || (type_.getSelectedId()==2 && !d.instrument) || (type_.getSelectedId()==3 && d.instrument) || (favourites_.getToggleState() && !e.favourite))continue;filtered_.push_back(e);labels.add(juce::String(e.favourite?"* ":"")+d.name+" | "+d.vendor+" | "+e.status);}list_.addItemList(labels,1);list_.setTextWhenNothingSelected(juce::String::fromUTF8("Plugin auswählen (")+juce::String(filtered_.size())+juce::String::fromUTF8(" Einträge)"));for(std::size_t i=0;i<filtered_.size();++i)if(filtered_[i].description.key==key)list_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);selection();
}
void PluginBrowser::parameterPage()
{
    const auto selected=parameter_.getSelectedId()-1;
    const auto previousId=selected>=0 && selected<static_cast<int>(parameters_.size())?parameters_[selected].id:std::string{};
    parameters_.clear();parameter_.clear(juce::dontSendNotification);moreParameters_=false;
    if(slot_){auto page=commands_.pluginParameters(slot_,parameterOffset_,128);parameters_=std::move(page.items);moreParameters_=page.nextOffset.has_value();}
    for(std::size_t n=0;n<parameters_.size();++n)parameter_.addItem(juce::String(static_cast<int>(parameterOffset_+n+1))+": "+juce::String::fromUTF8(parameters_[n].name.c_str())+(parameters_[n].automatable?"":" [nicht automatisierbar]"),static_cast<int>(n+1));
    previousParameters_.setEnabled(parameterOffset_!=0);nextParameters_.setEnabled(moreParameters_);
    const auto old=std::find_if(parameters_.begin(),parameters_.end(),[&](const auto& p){return p.id==previousId;});
    if(!parameters_.empty())parameter_.setSelectedId(old==parameters_.end()?1:static_cast<int>(old-parameters_.begin()+1));
}
void PluginBrowser::selection()
{
    const auto i=list_.getSelectedId()-1;const auto valid=i>=0 && i<static_cast<int>(filtered_.size());load_.setEnabled(valid && filtered_[i].status=="OK" && (!effectsOnly_ || (filtered_[i].processValidated && filtered_[i].classId.size()==32)));if(effectsOnly_)load_.setButtonText(append_?l10n::tr("fx.add").render():"FX ersetzen");rescan_.setEnabled(valid);favourite_.setEnabled(valid);
    if(valid){const auto& d=filtered_[i].description;instrument_.setToggleState(d.instrument,juce::dontSendNotification);details_.setText(juce::String(d.name)+" | "+d.vendor+" | "+juce::String(d.inputs)+" Hauptbus-in / "+juce::String(d.outputs)+" out\n"+d.path+" | Fehler: "+juce::String(filtered_[i].failureCount)+" | Letzter Fehler: "+filtered_[i].lastFailureUtc+(filtered_[i].skipAutomatic?juce::String::fromUTF8(" | Automatische Scans: überspringen"):"")+(effectsOnly_ && filtered_[i].classId.empty()?juce::String::fromUTF8(" | Class-ID fehlt: Eintrag neu prüfen"):""),juce::dontSendNotification);}
    instrument_.setEnabled(false);remove_.setEnabled(slot_!=0);editor_.setEnabled(slot_!=0 && !pendingEditor_);state_.setEnabled(slot_!=0);enabled_.setEnabled(slot_!=0);
    for(const auto& s:commands_.pluginSlots().items)if(s.id==slot_)enabled_.setToggleState(s.enabled,juce::dontSendNotification);
}
void PluginBrowser::mouseDown(const juce::MouseEvent& event)
{
    if(!event.mods.isPopupMenu())return;const auto i=list_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(filtered_.size()))return;
    const auto entry=filtered_[i];juce::PopupMenu menu;
    menu.addItem(1,"Fehlerbericht anzeigen",!entry.reportId.empty());menu.addItem(2,"Bericht exportieren",!entry.reportId.empty());
    menu.addItem(3,u8"Erneut prüfen");menu.addItem(4,u8"Bei automatischen Scans überspringen",true,entry.skipAutomatic);
    juce::Component::SafePointer<PluginBrowser> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&list_),[safe,entry](int result){
        if(!safe)return;
        if(result==1)showDiagnosticReport(entry.reportId);
        if(result==2){safe->chooser_=std::make_unique<juce::FileChooser>("Bericht exportieren",juce::File::getCurrentWorkingDirectory().getChildFile("OpenDAW-plugin-report.json"),"*.json");
            safe->chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[entry](const auto& chooser){if(chooser.getResult()!=juce::File{})exportDiagnosticReport(entry.reportId,std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()));});}
        if(result==3)safe->send(control::PluginAction{control::PluginActionKind::rescan,0,{entry.description.path}});
        if(result==4)safe->send(control::PluginAction{control::PluginActionKind::skipAutomatic,0,{},entry.description.key,entry.skipAutomatic?0.0:1.0});
    });
}
void PluginBrowser::timerCallback()
{
    diagnostics::GuiOperation operation("PLUGIN_BROWSER_POLL");
    if(!dragging_ && (commands_.pluginCatalogGeneration()!=catalogRevision_ || commands_.snapshot().revision!=revision_))refresh();
    const auto selected=parameter_.getSelectedId()-1;if(!dragging_ && !value_.isMouseButtonDown() && selected>=0 && selected<static_cast<int>(parameters_.size())){const auto current=commands_.pluginParameters(slot_,parameterOffset_+static_cast<std::size_t>(selected),1);if(!current.items.empty()){value_.setValue(current.items[0].value,juce::dontSendNotification);parameters_[selected].value=current.items[0].value;}}
    loadProgress_.setSlot(slot_);
    if(const auto loads=commands_.pluginLoadProgress())for(const auto& p:*loads)if(p.slot==slot_ && p.state==control::PluginOperationState::completed && p.operationId!=parameterOperation_)
    {parameterOperation_=p.operationId;parameterPage();selection();}
    const auto scanState=commands_.pluginScanProgress().state;
    cancel_.setEnabled(scanState==control::PluginOperationState::running);cancel_.setButtonText(scanState==control::PluginOperationState::cancelling?"Abbruch angefordert":l10n::tr("plugins.scan_cancel"));
    scan_.setEnabled(!pluginOperationActive(scanState));scanPath_.setEnabled(!pluginOperationActive(scanState));rescanAll_.setEnabled(!pluginOperationActive(scanState));
    juce::String text=commands_.pluginScanStatus();for(const auto& s:commands_.pluginStatuses())if(s.slot==slot_)text+=" | "+juce::String(s.message)+" | Latenz "+juce::String(s.latency)+" | RT-Skips "+juce::String(s.skipped)+" | MIDI-Grenzen "+juce::String(s.droppedMidi);status_.setText(text,juce::dontSendNotification);
}
void PluginBrowser::setClusterBridge(bridge::Bridge& bridge,const juce::String& selectedHost)
{
    const auto host=selectedHost.isEmpty()?bridge.clusterMasterSync().hostResources().localNode():selectedHost;
    if(hostCatalog_){hostCatalog_->selectHost(host);return;}hostCatalog_=std::make_unique<HostResourceView>(bridge,commands_,"plugins");
    addAndMakeVisible(*hostCatalog_);addAndMakeVisible(hostTab_);addAndMakeVisible(localTab_);
    hostTab_.onClick=[this]{hostsVisible_=true;resized();};localTab_.onClick=[this]{hostsVisible_=false;resized();};
    hostCatalog_->selectHost(host);setSize(1150,850);resized();
}
void PluginBrowser::showPresets(bool show)
{
    showingPresets_=show;
    for(auto* child:content_.getChildren())if(child!=&pluginsTab_ && child!=&presetsTab_ && child!=&presetsPanel_)child->setVisible(!show);
    presetsPanel_.setVisible(show);pluginsTab_.setToggleState(!show,juce::dontSendNotification);presetsTab_.setToggleState(show,juce::dontSendNotification);resized();repaint();
}
void PluginBrowser::paint(juce::Graphics& g){g.fillAll(theme::panel);if(showingPresets_)return;g.setColour(theme::muted);g.setFont(juce::FontOptions(12));g.drawFittedText(juce::String::fromUTF8("Eigene VST3-Plugins werden lokal gescannt. Fehlerhafte Einträge bleiben sichtbar.\nAutomation: Kanal auf Read/Write stellen; Kurven im Arranger unter Pluginautomation bearbeiten.\nFehlendes Plugin: gespeicherten Slot wählen und dieselbe Plugin-Klasse am neuen Ort zuordnen."),getLocalBounds().reduced(12).removeFromBottom(72),juce::Justification::centredLeft,4);}
void PluginBrowser::resized()
{
    auto body=getLocalBounds();
    if(hostCatalog_)
    {
        auto tabs=body.removeFromTop(34);hostTab_.setBounds(tabs.removeFromLeft(250).reduced(2));localTab_.setBounds(tabs.removeFromLeft(310).reduced(2));
        hostCatalog_->setBounds(body);hostCatalog_->setVisible(hostsVisible_);viewport_.setVisible(!hostsVisible_);if(hostsVisible_)return;
    }
    viewport_.setBounds(body);content_.setSize(std::max(950,getWidth()-16),std::max(800,getHeight()-16));
    auto r=content_.getLocalBounds().reduced(12);auto tabs=r.removeFromTop(34);pluginsTab_.setBounds(tabs.removeFromLeft(170).reduced(2));presetsTab_.setBounds(tabs.removeFromLeft(260).reduced(2));r.removeFromTop(8);presetsPanel_.setBounds(r);
    auto row=r.removeFromTop(30);search_.setBounds(row.removeFromLeft(320));vendor_.setBounds(row.removeFromLeft(180).reduced(2));type_.setBounds(row.removeFromLeft(140).reduced(2));category_.setBounds(row.reduced(2));r.removeFromTop(6);row=r.removeFromTop(30);scan_.setBounds(row.removeFromLeft(300));cancel_.setBounds(row.removeFromLeft(140));favourites_.setBounds(row.removeFromLeft(140));favourite_.setBounds(row.removeFromLeft(100));rescan_.setBounds(row.reduced(2));r.removeFromTop(6);row=r.removeFromTop(30);rescanAll_.setBounds(row.removeFromRight(200).reduced(2));directory_.setBounds(row.removeFromRight(90));scanPath_.setBounds(row.removeFromRight(120));paths_.setBounds(row);r.removeFromTop(6);scanProgress_.setBounds(r.removeFromTop(70));r.removeFromTop(6);list_.setBounds(r.removeFromTop(36));details_.setBounds(r.removeFromTop(54));loadProgress_.setBounds(r.removeFromTop(70));r.removeFromTop(6);row=r.removeFromTop(34);channelBox_.setBounds(row.removeFromLeft(210));instrument_.setBounds(row.removeFromLeft(160));load_.setBounds(row.removeFromLeft(185));r.removeFromTop(8);row=r.removeFromTop(34);slotBox_.setBounds(row.removeFromLeft(350));enabled_.setBounds(row.removeFromLeft(150));remove_.setBounds(row.removeFromLeft(130));editor_.setBounds(row.removeFromLeft(150));state_.setBounds(row);r.removeFromTop(8);row=r.removeFromTop(30);previousParameters_.setBounds(row.removeFromLeft(110));nextParameters_.setBounds(row.removeFromRight(110));parameter_.setBounds(row);value_.setBounds(r.removeFromTop(38));status_.setBounds(r.removeFromTop(56));
}
}

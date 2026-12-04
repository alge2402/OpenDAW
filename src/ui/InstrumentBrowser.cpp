#include <opendaw/ui/Localization.h>
#include <opendaw/ui/InstrumentBrowser.h>
#include <opendaw/ui/HostResourceView.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <thread>
#include <opendaw/model/Diagnostics.h>
namespace opendaw::ui
{
using namespace control;using namespace model;
namespace
{
template<class T,class F> std::vector<T> pages(F query){std::vector<T> result;for(std::size_t at=0;;){auto p=query(at);if(!p.result.ok())break;result.insert(result.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}return result;}
}
InstrumentBrowser::InstrumentBrowser(CommandService& commands):commands_(commands)
{
    for(auto* c:std::initializer_list<juce::Component*>{&target_,&font_,&category_,&preset_,&load_,&relink_,&unload_,&reload_,&assign_,&sine_,&sampler_,&targetLabel_,&fontLabel_,&categoryLabel_,&presetLabel_,&status_,&hint_})addAndMakeVisible(c);
    targetLabel_.setText("MIDI-Spur / Group-Sound",juce::dontSendNotification);fontLabel_.setText("SoundFont-Bibliothek",juce::dontSendNotification);categoryLabel_.setText(l10n::tr("common.category"),juce::dontSendNotification);presetLabel_.setText("Bank / Program / Preset",juce::dontSendNotification);
    category_.addItem(l10n::tr("common.all"),1);int id=2;for(const char* s:{"Pianos","Chromatic Percussion","Organs","Guitars","Bass","Strings","Brass","Woodwinds","Synth Leads","Synth Pads","Sound Effects","Drums"})category_.addItem(s,id++);category_.setSelectedId(1,juce::dontSendNotification);
    category_.onChange=[this]{if(!syncing_)rebuildPresets();};
    target_.onChange=[this]{if(syncing_)return;const auto i=target_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(targets_.size()))selectTarget(targets_[i].id);};
    font_.onChange=[this]{if(syncing_)return;const auto i=font_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(fonts_.size())){fontId_=fonts_[i].id;revision_=~std::uint64_t{};refresh();}};
    load_.onClick=[this]{chooseFontFile(false);};
    relink_.onClick=[this]{chooseFontFile(true);};
    unload_.onClick=[this]{edit(UnloadSoundFont{fontId_,true});};reload_.onClick=[this]{send(ReloadSoundFonts{});revision_=~std::uint64_t{};refresh();};
    assign_.onClick=[this]{const auto i=preset_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(visible_.size())){const auto p=visible_[i];edit(AssignInstrument{targetId_,{InstrumentKind::soundFont,fontId_,p.bank,p.program}});}};
    sampler_.onClick=[this]{showSampler();};
    sine_.onClick=[this]{edit(AssignInstrument{targetId_,{}});};
    hint_.setText(juce::String::fromUTF8("Keine SoundFonts mitgeliefert. Eigene SF2/SF3 wählen. Group-Sounds teilen die Instrumentzuordnung ihrer MIDI-Spur. Program-Werte: 0..127."),juce::dontSendNotification);hint_.setColour(l10n::Label::textColourId,theme::muted);
    for(auto* c:std::initializer_list<juce::Component*>{&defaultChoose_,&defaultNone_,&defaultAutomatic_,&defaultStatus_,&defaultUsage_,&fileBudget_,&sampleBudget_,&ramBudget_,&budgetLabel_})addAndMakeVisible(c);
    defaultChoose_.onClick=[this]{chooseDefaultFont();};
    defaultNone_.onClick=[this]{auto s=commands_.defaultSoundFont().settings;s.path.clear();if(!commands_.setDefaultSoundFont(s))status_.setText("Einstellung konnte nicht gespeichert werden.",juce::dontSendNotification);refreshDefaultFont();};
    defaultAutomatic_.onClick=[this]{auto s=commands_.defaultSoundFont().settings;s.automatic=defaultAutomatic_.getToggleState();if(!commands_.setDefaultSoundFont(s))status_.setText("Einstellung konnte nicht gespeichert werden.",juce::dontSendNotification);refreshDefaultFont();};
    for(auto* box:{&fileBudget_,&sampleBudget_,&ramBudget_})
    {
        for(const auto n:{1,2,4,8,16,32})box->addItem(juce::String(n)+" GiB",n);
        box->onChange=[this]{if(syncing_)return;auto s=commands_.defaultSoundFont().settings;s.limits={std::uint64_t(fileBudget_.getSelectedId())*instruments::gib,std::uint64_t(sampleBudget_.getSelectedId())*instruments::gib,std::uint64_t(ramBudget_.getSelectedId())*instruments::gib};if(!commands_.setDefaultSoundFont(s))status_.setText("Budget nicht gesetzt: aktive Ressourcen belegen mehr Speicher oder Einstellung nicht schreibbar. Erst unbenutzte Banken entladen.",juce::dontSendNotification);refreshDefaultFont();};
    }
    budgetLabel_.setText("Budgets: Quelldateien gesamt / dekodierte Samples / RAM (kein Streamingcache)",juce::dontSendNotification);
    status_.setMinimumHorizontalScale(0.8f);setSize(920,570);refresh();refreshDefaultFont();startTimerHz(5);
}
InstrumentBrowser::~InstrumentBrowser(){stopTimer();}
void InstrumentBrowser::setClusterBridge(bridge::Bridge& bridge,const juce::String& selectedHost)
{
    const auto host=selectedHost.isEmpty()?bridge.clusterMasterSync().hostResources().localNode():selectedHost;
    if(hostCatalog_){hostCatalog_->selectHost(host);return;}hostCatalog_=std::make_unique<HostResourceView>(bridge,commands_);
    addAndMakeVisible(*hostCatalog_);addAndMakeVisible(catalogTab_);addAndMakeVisible(localTab_);
    catalogTab_.onClick=[this]{catalogVisible_=true;resized();};
    localTab_.onClick=[this]{catalogVisible_=false;resized();};
    hostCatalog_->selectHost(host);setSize(1100,720);resized();
}
void InstrumentBrowser::chooseDefaultFont()
{
    const auto s=commands_.defaultSoundFont();const auto u8=s.settings.path.u8string();
    chooser_=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Standard-SoundFont für MIDI wählen"),juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(u8.c_str()))),"*.sf2;*.sf3");
    juce::Component::SafePointer<InstrumentBrowser> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser)
    {
        if(!safe || chooser.getResult()==juce::File())return;
        auto settings=safe->commands_.defaultSoundFont().settings;settings.path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());
        if(!safe->commands_.setDefaultSoundFont(settings))safe->status_.setText("Einstellung konnte nicht gespeichert werden.",juce::dontSendNotification);
        safe->refreshDefaultFont();
    });
}
void InstrumentBrowser::refreshDefaultFont()
{
    const auto s=commands_.defaultSoundFont();const auto usage=instruments::fontUsage();const auto path=s.settings.path.u8string();
    defaultStatus_.setText(juce::String::fromUTF8(s.message.c_str()),juce::dontSendNotification);defaultStatus_.setTooltip(juce::String::fromUTF8(s.message.c_str())+"\n"+juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str())));
    auto mib=[](std::uint64_t n){return juce::String(double(n)/(1024*1024),1)+" MiB";};
    defaultUsage_.setText("Dateien: "+mib(usage.files)+" | Samples: "+mib(usage.samples)+" | RAM: "+mib(usage.ram)+" | "+juce::String(static_cast<int>(usage.banks))+" gemeinsame Banken",juce::dontSendNotification);
    syncing_=true;defaultAutomatic_.setToggleState(s.settings.automatic,juce::dontSendNotification);
    fileBudget_.setSelectedId(static_cast<int>(s.settings.limits.files/instruments::gib),juce::dontSendNotification);sampleBudget_.setSelectedId(static_cast<int>(s.settings.limits.samples/instruments::gib),juce::dontSendNotification);ramBudget_.setSelectedId(static_cast<int>(s.settings.limits.ram/instruments::gib),juce::dontSendNotification);syncing_=false;
}
void InstrumentBrowser::selectTarget(ObjectId track)
{
    if(!track)return;
    if(std::none_of(targets_.begin(),targets_.end(),[&](const auto& t){return t.id==track;}))return;
    targetId_=track;
    for(const auto& t:pages<TrackSummary>([&](auto at){return commands_.tracks(at,128);}))
        if(t.id==track && t.instrument.kind==InstrumentKind::soundFont)fontId_=t.instrument.soundFontId;
    revision_=~std::uint64_t{};refresh();
}
void InstrumentBrowser::showSampler()
{
    if(!targetId_)return;
    bool assigned=false;for(std::size_t at=0;;){const auto page=commands_.tracks(at,128);for(const auto& t:page.items)if(t.id==targetId_)assigned=t.instrument.kind==InstrumentKind::sampler;if(!page.nextOffset)break;at=*page.nextOffset;}
    bool pluginInstrument=false;
    for(std::size_t at=0;;){const auto page=commands_.pluginSlots(at,128);for(const auto& s:page.items)if(s.channel==targetId_ && s.instrument)pluginInstrument=true;if(!page.nextOffset)break;at=*page.nextOffset;}
    if(!assigned || pluginInstrument)
    {
        // A VST3 slot can mask the still-stored internal instrument. Reassign
        // its existing sample/settings while removing that slot transactionally.
        InstrumentState i;i.kind=InstrumentKind::sampler;
        if(assigned)for(std::size_t at=0;;){const auto page=commands_.tracks(at,128);for(const auto& t:page.items)if(t.id==targetId_)i=t.instrument;if(!page.nextOffset)break;at=*page.nextOffset;}
        if(!edit(AssignInstrument{targetId_,i}).ok())return;
    }
    if(onOpenSampler)onOpenSampler(targetId_);
}
Result InstrumentBrowser::send(const Command& c){const auto r=onCommand?onCommand(c):commands_.execute(c);revision_=~std::uint64_t{};refresh();if(!r.ok())status_.setText(juce::String::fromUTF8(errorMessage(r.error)),juce::dontSendNotification);return r;}
Result InstrumentBrowser::edit(SessionEdit e){return send(SessionTransaction{{std::move(e)}});}
Result InstrumentBrowser::acceptFontFile(const std::filesystem::path& path,ObjectId replaceId,std::optional<std::uint64_t> expectedRevision)
{
    // Dialog completion and command dispatch share the control/message thread.
    // Reject a result opened for an older project/revision, even if a loaded
    // project happens to reuse the same project-local library ID.
    if(expectedRevision && commands_.snapshot().revision!=*expectedRevision)
    {
        const Result rejected{Error::staleRevision};
        status_.setText(juce::String::fromUTF8(errorMessage(rejected.error)),juce::dontSendNotification);
        return rejected;
    }
    const auto result=replaceId?edit(RelinkSoundFont{replaceId,path}):edit(LoadSoundFont{path,{}});
    if(result.ok()){fontId_=result.id;revision_=~std::uint64_t{};refresh();}
    return result;
}
void InstrumentBrowser::chooseFontFile(bool relink)
{
    // Capture the chosen library's stable ID; later selection changes must not
    // redirect the result of the asynchronous dialog to a different library.
    const auto replaceId=relink?fontId_:ObjectId{};
    const auto expectedRevision=commands_.snapshot().revision;
    if(relink && !replaceId)return;
    auto initial=juce::File::getCurrentWorkingDirectory();
    if(relink)for(const auto& font:fonts_)if(font.id==replaceId)initial=juce::File(juce::String::fromUTF8(font.path.c_str()));
    chooser_=std::make_unique<juce::FileChooser>(relink?"SoundFont-Datei neu zuordnen / austauschen":"Eigene SoundFont-Datei laden",initial,"*.sf2;*.sf3");
    juce::Component::SafePointer<InstrumentBrowser> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe,replaceId,expectedRevision](const juce::FileChooser& chooser)
        {
            if(safe && chooser.getResult()!=juce::File())
                safe->beginFontFileLoad(std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()),replaceId,expectedRevision);
        });
}
void InstrumentBrowser::beginFontFileLoad(const std::filesystem::path& path,ObjectId replaceId,std::uint64_t revision)
{
    if(pendingFont_)return;
    auto job=std::make_shared<PendingFont>();job->path=path;job->replaceId=replaceId;job->revision=revision;
    pendingFont_=job;load_.setEnabled(false);relink_.setEnabled(false);
    status_.setText(juce::String::fromUTF8("SoundFont wird geprüft und vorbereitet..."),juce::dontSendNotification);
    try{std::thread([job]
    {
        // Only job owns these buffers; no borrowed UI/CommandService/engine pointer.
        job->result=instruments::loadSoundFont(job->path);job->ready.store(true,std::memory_order_release);
    }).detach();}
    catch(const std::system_error&)
    {
        pendingFont_.reset();load_.setEnabled(true);relink_.setEnabled(fontId_!=0);
        diagnostics::record("soundfont","FONT_WORKER_START_FAILED");
        status_.setText(juce::String::fromUTF8("SoundFont-Prüfung konnte nicht gestartet werden; bisheriges Instrument bleibt erhalten."),juce::dontSendNotification);
    }
}
void InstrumentBrowser::timerCallback()
{
    refreshDefaultFont();
    if(pendingFont_)
    {
        if(!pendingFont_->ready.load(std::memory_order_acquire))return;
        auto completed=std::move(pendingFont_);load_.setEnabled(true);relink_.setEnabled(fontId_!=0);
        if(!completed->result.bank)
        {
            status_.setText(juce::String::fromUTF8(completed->result.error.c_str())+"\nDie bisherige Instrumentzuordnung bleibt erhalten.",juce::dontSendNotification);
            return;
        }
        // The decoded bank is still alive here; command validation shares its
        // weak cache entry rather than decoding on the message thread again.
        // Keep the preflight alive until the graph worker acquires the weak
        // cache entry, rather than decoding a large bank a second time.
        preparedFont_=completed->result.bank;
        if(!acceptFontFile(completed->path,completed->replaceId,completed->revision).ok())preparedFont_.reset();
    }
    refresh();
}
void InstrumentBrowser::refresh()
{
    const auto snapshot=commands_.snapshot();const auto build=commands_.audioBuildStatus();if(revision_==snapshot.revision && serial_==build->serial && building_==build->building)return;
    revision_=snapshot.revision;serial_=build->serial;building_=build->building;syncing_=true;
    if(build->revision==revision_ && !build->building)preparedFont_.reset();
    const auto tracks=pages<TrackSummary>([&](auto at){return commands_.tracks(at,128,revision_);});targets_.clear();for(const auto& t:tracks)if(t.kind==TrackKind::midi)targets_.push_back({t.id,t.name});
    for(const auto& g:pages<GroupSummary>([&](auto at){return commands_.groups(at,128,revision_);}))for(const auto& slot:commands_.soundSlots(g.id,0,16,revision_).items)targets_.push_back({slot.trackId,g.name+" / "+slot.name});
    if(std::none_of(targets_.begin(),targets_.end(),[&](const auto& t){return t.id==targetId_;}))targetId_=targets_.empty()?0:targets_[0].id;
    target_.clear(juce::dontSendNotification);for(std::size_t i=0;i<targets_.size();++i){target_.addItem(juce::String::fromUTF8(targets_[i].name.c_str()),static_cast<int>(i+1));if(targets_[i].id==targetId_ && target_.getSelectedId()==0)target_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);}
    fonts_=pages<SoundFontReference>([&](auto at){return commands_.soundFonts(at,128,revision_);});if(std::none_of(fonts_.begin(),fonts_.end(),[&](const auto& f){return f.id==fontId_;}))fontId_=fonts_.empty()?0:fonts_[0].id;
    font_.clear(juce::dontSendNotification);for(std::size_t i=0;i<fonts_.size();++i){auto name=juce::String::fromUTF8(fonts_[i].name.c_str());if(build->revision==revision_ && !build->building)for(const auto& f:build->fonts)if(f.id==fonts_[i].id && !f.error.empty())name+=" (Dateifehler)";font_.addItem(name,static_cast<int>(i+1));if(fonts_[i].id==fontId_)font_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);}
    presets_.clear();if(build->revision==revision_ && !build->building)presets_=pages<instruments::Preset>([&](auto at){return commands_.soundFontPresets(fontId_,at,128,revision_);});
    juce::String message=fontId_?juce::String::fromUTF8("SoundFont wird geprüft und vorbereitet..."):"SoundFont laden oder Sinus-Fallback verwenden.";
    bool fileError=false;
    if(build->revision==revision_ && !build->building)for(const auto& f:build->fonts)if(f.id==fontId_){fileError=!f.error.empty();message=f.error.empty()?juce::String(static_cast<int>(f.presets.size()))+juce::String::fromUTF8(" Presets verfügbar. Auswahl einem Ziel zuweisen."):juce::String(u8"Instrument vorhanden \u2013 Quelldatei fehlt oder ist nicht lesbar.\n")+juce::String::fromUTF8(f.error.c_str())+"\nDatei neu zuordnen; Bank, Programm und Trackzuordnung bleiben erhalten. Sinus-Fallback aktiv.";}
    for(const auto& f:build->fonts)if(f.id==fontId_ && !f.warnings.empty())message+="\n"+juce::String::fromUTF8(f.warnings[0].c_str());
    auto details=message;
    for(const auto& f:build->fonts)if(f.id==fontId_)for(std::size_t n=1;n<f.warnings.size();++n)details+="\n"+juce::String::fromUTF8(f.warnings[n].c_str());
    status_.setTooltip(details);
    status_.setText(message,juce::dontSendNotification);relink_.setButtonText(fileError?"Datei neu zuordnen...":"Datei austauschen...");relink_.setEnabled(fontId_!=0);syncing_=false;rebuildPresets();unload_.setEnabled(fontId_!=0);sine_.setEnabled(targetId_!=0);reload_.setEnabled(fontId_!=0);
    for(const auto& t:tracks)if(t.id==targetId_ && t.instrument.kind==InstrumentKind::soundFont && t.instrument.soundFontId==fontId_)
        for(std::size_t n=0;n<visible_.size();++n)if(visible_[n].bank==t.instrument.bank && visible_[n].program==t.instrument.program)preset_.setSelectedId(int(n+1),juce::dontSendNotification);
}
void InstrumentBrowser::rebuildPresets()
{
    const auto selected=preset_.getSelectedId()-1;int bank=-1,program=-1;if(selected>=0 && selected<static_cast<int>(visible_.size())){bank=visible_[selected].bank;program=visible_[selected].program;}
    visible_.clear();preset_.clear(juce::dontSendNotification);const auto category=category_.getSelectedId()==1?juce::String():category_.getText();
    for(const auto& p:presets_){if(category.isNotEmpty() && category!=instruments::gmCategory(p.program,instruments::isPercussionPreset(p)))continue;visible_.push_back(p);const auto id=static_cast<int>(visible_.size());preset_.addItem(juce::String(p.bank)+" / "+juce::String(p.program)+"  "+juce::String::fromUTF8(p.name.c_str()),id);if(p.bank==bank && p.program==program)preset_.setSelectedId(id,juce::dontSendNotification);}
    if(!visible_.empty() && preset_.getSelectedId()==0)preset_.setSelectedId(1,juce::dontSendNotification);assign_.setEnabled(targetId_ && fontId_ && !visible_.empty());
}
void InstrumentBrowser::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void InstrumentBrowser::resized()
{
    auto body=getLocalBounds();
    if(hostCatalog_)
    {
        auto top=body.removeFromTop(34);catalogTab_.setBounds(top.removeFromLeft(280).reduced(2));localTab_.setBounds(top.removeFromLeft(340).reduced(2));
        for(auto* child:getChildren())if(child!=hostCatalog_.get() && child!=&catalogTab_ && child!=&localTab_)child->setVisible(!catalogVisible_);
        hostCatalog_->setVisible(catalogVisible_);hostCatalog_->setBounds(body);
        catalogTab_.setToggleState(catalogVisible_,juce::dontSendNotification);localTab_.setToggleState(!catalogVisible_,juce::dontSendNotification);
        if(catalogVisible_)return;
    }
    auto a=body.reduced(16);auto defaults=a.removeFromBottom(192);defaultStatus_.setBounds(defaults.removeFromTop(28));auto row=defaults.removeFromTop(32);defaultChoose_.setBounds(row.removeFromLeft(350).reduced(2));defaultNone_.setBounds(row.removeFromLeft(230).reduced(2));defaultAutomatic_.setBounds(defaults.removeFromTop(28));budgetLabel_.setBounds(defaults.removeFromTop(24));row=defaults.removeFromTop(30);fileBudget_.setBounds(row.removeFromLeft(175).reduced(2));sampleBudget_.setBounds(row.removeFromLeft(175).reduced(2));ramBudget_.setBounds(row.removeFromLeft(175).reduced(2));defaultUsage_.setBounds(defaults);auto line=a.removeFromTop(24);targetLabel_.setBounds(line.removeFromLeft(a.getWidth()/2));fontLabel_.setBounds(line);line=a.removeFromTop(32);target_.setBounds(line.removeFromLeft(a.getWidth()/2).reduced(0,2));font_.setBounds(line.reduced(4,2));a.removeFromTop(12);line=a.removeFromTop(32);for(auto* b:{&load_,&relink_,&unload_,&reload_})b->setBounds(line.removeFromLeft(170).reduced(2));a.removeFromTop(12);line=a.removeFromTop(24);categoryLabel_.setBounds(line.removeFromLeft(220));presetLabel_.setBounds(line);line=a.removeFromTop(32);category_.setBounds(line.removeFromLeft(220).reduced(0,2));preset_.setBounds(line.reduced(4,2));a.removeFromTop(14);line=a.removeFromTop(32);assign_.setBounds(line.removeFromLeft(210));sine_.setBounds(line.removeFromLeft(160).reduced(6,0));sampler_.setBounds(line.removeFromLeft(210).reduced(6,0));status_.setBounds(a.removeFromTop(50));hint_.setBounds(a);
}
}

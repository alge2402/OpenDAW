#include <opendaw/ui/Localization.h>
#include <opendaw/ui/SamplerEditor.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <thread>
namespace opendaw::ui
{
using namespace model;using namespace control;
SamplerEditor::SamplerEditor(CommandService& commands,ObjectId track):commands_(commands),track_(track),zonesView_(commands,track),presets_(commands,track)
{
    setOpaque(true);setWantsKeyboardFocus(true);addAndMakeVisible(zonesView_);addAndMakeVisible(presets_);
    presets_.onCommand=[this](const Command& c){return onCommand?onCommand(c):commands_.execute(c);};
    presets_.hasDraft=[this]{return loading() || hasUnappliedChanges();};
    zonesView_.onSelection=[this](ObjectId id){selectedZone_=id;revision_=~std::uint64_t{};refresh();};
    zonesView_.onAdd=[this]{choose(true);};
    zonesView_.onCommand=[this](const Command& c){const auto r=onCommand?onCommand(c):commands_.execute(c);revision_=~std::uint64_t{};refresh();return r;};
    for(auto* c:std::initializer_list<juce::Component*>{&load_,&apply_,&file_,&info_,&streamingStatus_,&status_,&root_,&tune_,&gain_,&start_,&end_,&voices_,&mode_,&loop_,&waveform_})addAndMakeVisible(c);
    const l10n::Text names[]={"Root Key (MIDI)",u8"Tonhöhe (Halbtöne)",l10n::tr("automation.volume"),"Spielmodus","Loop Start (Frame)","Loop Ende (exklusiv)","Stimmen"};
    for(std::size_t i=0;i<labels_.size();++i){labels_[i].setText(names[i],juce::dontSendNotification);addAndMakeVisible(labels_[i]);}
    root_.setRange(0,127,1);tune_.setRange(-48,48,1);gain_.setRange(0,2,.01);voices_.setRange(1,maxSamplerVoices,1);
    for(auto* s:{&root_,&tune_,&gain_,&voices_}){s->setSliderStyle(l10n::Slider::LinearHorizontal);s->setTextBoxStyle(l10n::Slider::TextBoxRight,false,100,24);}
    mode_.addItem("Gate",1);mode_.addItem("One Shot",2);mode_.onChange=[this]{const bool gate=mode_.getSelectedId()==1;loop_.setEnabled(valid_ && gate);if(!gate)loop_.setToggleState(false,juce::dontSendNotification);};
    root_.setComponentID("sampler-root");tune_.setComponentID("sampler-tune");gain_.setComponentID("sampler-gain");voices_.setComponentID("sampler-voices");mode_.setComponentID("sampler-mode");loop_.setComponentID("sampler-loop");start_.setComponentID("sampler-start");end_.setComponentID("sampler-end");status_.setComponentID("sampler-status");streamingStatus_.setComponentID("sampler-streaming-status");
    load_.onClick=[this]{choose();};apply_.onClick=[this]{apply();};status_.setMinimumHorizontalScale(.8f);setSize(1120,680);refresh();startTimerHz(30);
}
SamplerEditor::~SamplerEditor(){stopTimer();if(job_)job_->stop.request_stop();if(batch_)batch_->stop.request_stop();}
Result SamplerEditor::assign(const SamplerSettings& settings)
{
    InstrumentState i;i.kind=InstrumentKind::sampler;i.sampler=settings;Command c=SessionTransaction{{AssignInstrument{track_,std::move(i)}}};auto r=onCommand?onCommand(c):commands_.execute(c);
    if(!r.ok())status_.setText(juce::String::fromUTF8(errorMessage(r.error)),juce::dontSendNotification);else {revision_=~std::uint64_t{};refresh();}return r;
}
void SamplerEditor::choose(bool add)
{
    refresh();if(choosing_ || loading() || !valid_)return;
    focusFileSelection();choosing_=true;load_.setEnabled(false);
    const auto revision=commands_.snapshot().revision;const auto zone=selectedZone_;auto initial=settings_.path;for(const auto& z:settings_.zones)if(z.id==zone)initial=z.path;chooser_=std::make_unique<juce::FileChooser>(add?juce::String::fromUTF8("OpenDAW Sampler - Samples hinzufügen"):"OpenDAW Sampler - Audiodatei laden",juce::File(juce::String::fromUTF8(initial.c_str())),"*.wav;*.wave;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg;*.oga",true,false,this);juce::Component::SafePointer<SamplerEditor> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles|(add?juce::FileBrowserComponent::canSelectMultipleItems:0),[safe,revision,add,zone](const auto& chooser)
    {
        // Copy the result before returning; release the chooser after its own
        // completion callback/modal teardown, never from inside that callback.
        const auto files=chooser.getResults();
        juce::MessageManager::callAsync([safe,revision,files,add,zone]
        {
            if(!safe)return;
            safe->chooser_.reset();safe->choosing_=false;safe->load_.setEnabled(safe->valid_ && !safe->loading());
            if(!files.isEmpty())
            {
                if(safe->commands_.snapshot().revision!=revision)safe->status_.setText(juce::String::fromUTF8("Projekt wurde geändert. Datei erneut auswählen."),juce::dontSendNotification);
                else if(add){std::vector<std::filesystem::path> paths;for(const auto& f:files)paths.push_back(std::filesystem::u8path(f.getFullPathName().toStdString()));safe->beginZoneFiles(paths);}
                else safe->beginFileLoad(std::filesystem::u8path(files[0].getFullPathName().toStdString()),zone);
            }
            safe->focusFileSelection();
        });
    });
}
void SamplerEditor::focusFileSelection()
{
    if(!isShowing() || isCurrentlyBlockedByAnotherModalComponent())return;
    if(auto* window=findParentComponentOfClass<juce::ResizableWindow>()){window->setMinimised(false);window->toFront(true);}
    if(load_.isEnabled())load_.grabKeyboardFocus();else grabKeyboardFocus();
}
void SamplerEditor::beginFileLoad(const std::filesystem::path& path,std::optional<ObjectId> zone)
{
    refresh();if(loading() || !valid_)return;if(model::samplerHasMapping(settings_) && !zone.value_or(selectedZone_)){beginZoneFiles({path});return;}auto job=std::make_shared<Job>();job->path=path;job->zone=zone.value_or(selectedZone_);job->revision=commands_.snapshot().revision;job_=job;load_.setEnabled(false);apply_.setEnabled(false);status_.setText(juce::String::fromUTF8("Audiodatei wird im Hintergrund geprüft..."),juce::dontSendNotification);
    if(!commands_.prepareSamplerAudio([job](std::stop_token shutdown){std::stop_callback cancel(shutdown,[&]{job->stop.request_stop();});try{job->result=engine::inspectSamplerFile(job->path,job->stop.get_token());}catch(...){job->result.message="Audioheader konnte nicht vorbereitet werden.";}job->ready.store(true,std::memory_order_release);}))
    {job_.reset();load_.setEnabled(true);apply_.setEnabled(true);status_.setText("Audio-Ladewarteschlange ist voll.",juce::dontSendNotification);}

}
void SamplerEditor::beginZoneFiles(const std::vector<std::filesystem::path>& paths)
{
    refresh();if(loading() || choosing_ || !valid_ || paths.empty())return;
    const auto existing=settings_.zones.size()+(!model::samplerHasMapping(settings_) && !settings_.path.empty()?1:0);
    if(paths.size()>maxSamplerZones-existing){status_.setText("Maximal 128 Zonen je Instrument.",juce::dontSendNotification);return;}
    auto batch=std::make_shared<BatchJob>();batch->paths=paths;batch->revision=commands_.snapshot().revision;batch->drum=settings_.drumkit;std::array<bool,128> occupied{};for(const auto& z:settings_.zones)occupied[z.keyLow]=true;
    std::size_t keyCount=0;for(int n=0;n<128;++n){const int key=(36+n)%128;if(!occupied[key])batch->keys[keyCount++]=key;}batch_=batch;
    load_.setEnabled(false);apply_.setEnabled(false);status_.setText(juce::String::fromUTF8("Audiodateien werden nacheinander im Hintergrund geprüft..."),juce::dontSendNotification);
    if(!commands_.prepareSamplerAudio([batch](std::stop_token shutdown)
    {
        std::stop_callback cancel(shutdown,[&]{batch->stop.request_stop();});
        try{for(const auto& path:batch->paths)
        {
            if(batch->stop.stop_requested())break;
            auto result=engine::inspectSamplerFile(path,batch->stop.get_token());
            if(!result.ok() || result.audio->frames<2){const auto name=path.filename().u8string();batch->errors.append(reinterpret_cast<const char*>(name.data()),name.size());batch->errors+=": "+result.message+"; ";continue;}
            SamplerZone z;const auto u8=std::filesystem::absolute(path).u8string();z.path.assign(u8.begin(),u8.end());z.frames=result.audio->frames;z.sampleRate=result.audio->sampleRate;z.channels=result.audio->channels;z.loopEnd=z.frames;
            if(batch->drum){z.rootKey=z.keyLow=z.keyHigh=batch->keys[batch->zones.size()];z.mode=SamplerMode::oneShot;}
            batch->zones.push_back(std::move(z));
            // Only bounded decoder metadata is staged; graph preparation chooses RAM/streaming.
        }}catch(...){batch->errors="Import abgebrochen (Speicher-/Dateifehler).";}
        batch->ready.store(true,std::memory_order_release);
    })){batch_.reset();load_.setEnabled(true);apply_.setEnabled(true);status_.setText("Audio-Ladewarteschlange ist voll.",juce::dontSendNotification);}
}
bool SamplerEditor::isInterestedInFileDrag(const juce::StringArray& files)
{return !files.isEmpty() && std::all_of(files.begin(),files.end(),[](const auto& f){return f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".wave") || f.endsWithIgnoreCase(".aif") || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".aifc") || f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".ogg") || f.endsWithIgnoreCase(".oga");});}
void SamplerEditor::filesDropped(const juce::StringArray& files,int,int)
{if(!isInterestedInFileDrag(files))return;std::vector<std::filesystem::path> paths;for(const auto& f:files)paths.push_back(std::filesystem::u8path(f.toStdString()));beginZoneFiles(paths);}
void SamplerEditor::timerCallback()
{
    if(batch_ && batch_->ready.load(std::memory_order_acquire))
    {
        auto batch=std::move(batch_);load_.setEnabled(true);apply_.setEnabled(true);
        if(commands_.snapshot().revision!=batch->revision){status_.setText(juce::String::fromUTF8("Projekt wurde während des Imports geändert. WAVs erneut wählen."),juce::dontSendNotification);return;}
        auto mapping=settings_;if(!model::samplerHasMapping(mapping) && !mapping.path.empty()){auto z=legacySamplerZone(mapping);z.id=mapping.nextZoneId++;mapping.zones.push_back(std::move(z));}
        for(auto& z:batch->zones){z.id=mapping.nextZoneId++;mapping.zones.push_back(std::move(z));}
        // One central transaction/Undo step, also for batches over 64 zones.
        if(!batch->zones.empty()){const auto r=assign(mapping);if(!r.ok())return;}
        status_.setText(batch->errors.empty()?"Sample-Zonen vorbereitet. Bereiche bearbeiten und Zone anwenden.":juce::String::fromUTF8(batch->errors.c_str()),juce::dontSendNotification);
    }
    if(job_ && job_->ready.load(std::memory_order_acquire))
    {
        auto job=std::move(job_);load_.setEnabled(true);apply_.setEnabled(true);
        if(commands_.snapshot().revision!=job->revision){status_.setText(juce::String::fromUTF8("Projekt wurde während des Ladens geändert. Datei erneut auswählen."),juce::dontSendNotification);return;}
        if(!job->result.ok()){status_.setText(juce::String::fromUTF8(job->result.message.c_str()),juce::dontSendNotification);return;}
        const auto& audio=*job->result.audio;if(audio.frames<2){status_.setText("Sample muss mindestens zwei Frames enthalten.",juce::dontSendNotification);return;}
        auto s=settings_;auto u8=std::filesystem::absolute(job->path).u8string();s.path.assign(u8.begin(),u8.end());s.frames=audio.frames;s.sampleRate=audio.sampleRate;s.channels=audio.channels;s.loopStart=0;s.loopEnd=s.frames;s.loop=false;++s.loadSerial;
        if(job->zone)
        {
            const auto at=std::find_if(s.zones.begin(),s.zones.end(),[&](const auto& z){return z.id==job->zone;});if(at==s.zones.end())return;
            at->path=s.path;at->frames=audio.frames;at->sampleRate=audio.sampleRate;at->channels=audio.channels;at->loopStart=0;at->loopEnd=audio.frames;at->loop=false;++at->loadSerial;
            // Legacy fields stay intact when relinking a mapped zone.
            s.path=settings_.path;s.frames=settings_.frames;s.sampleRate=settings_.sampleRate;s.channels=settings_.channels;s.loopStart=settings_.loopStart;s.loopEnd=settings_.loopEnd;s.loop=settings_.loop;s.loadSerial=settings_.loadSerial;
        }
        assign(s);
    }
    refresh();refreshStreamingInfo();
}
void SamplerEditor::refresh()
{
    const auto snapshot=commands_.snapshot();const auto build=commands_.audioBuildStatus();if(revision_==snapshot.revision && serial_==build->serial && building_==build->building)return;
    revision_=snapshot.revision;serial_=build->serial;building_=build->building;valid_=false;
    for(std::size_t offset=0;;){const auto page=commands_.tracks(offset,128,revision_);for(const auto& t:page.items)if(t.id==track_ && t.instrument.kind==InstrumentKind::sampler){settings_=t.instrument.sampler;valid_=true;}if(!page.nextOffset)break;offset=*page.nextOffset;}
    load_.setEnabled(valid_ && !loading() && !choosing_);apply_.setEnabled(valid_ && !loading());for(auto* c:std::initializer_list<juce::Component*>{&root_,&tune_,&gain_,&start_,&end_,&voices_,&mode_,&loop_})c->setEnabled(valid_);
    if(!valid_){status_.setText(juce::String::fromUTF8("Die Zielspur enthält keinen OpenDAW Sampler mehr. Editor schließen und neu öffnen."),juce::dontSendNotification);return;}
    const engine::SamplerInfo* samplerInfo=nullptr;for(const auto& i:build->samplers)if(i.trackId==track_)samplerInfo=&i;
    zonesView_.refresh(settings_,samplerInfo);selectedZone_=zonesView_.selectedZone();
    auto display=legacySamplerZone(settings_);if(selectedZone_)for(const auto& z:settings_.zones)if(z.id==selectedZone_)display=z;
    if(model::samplerHasMapping(settings_) && !selectedZone_)display={};
    file_.setText(display.path.empty()?"Keine Audiodatei":juce::File(juce::String::fromUTF8(display.path.c_str())).getFileName(),juce::dontSendNotification);file_.setTooltip(juce::String::fromUTF8(display.path.c_str()));
    info_.setText(juce::String(display.sampleRate)+" Hz | "+juce::String(display.channels)+juce::String::fromUTF8(" Kanäle | ")+juce::String(static_cast<juce::int64>(display.frames))+" Frames | "+juce::String(display.sampleRate?static_cast<double>(display.frames)/display.sampleRate:0,2)+" s",juce::dontSendNotification);
    root_.setValue(display.rootKey,juce::dontSendNotification);tune_.setValue(display.semitones,juce::dontSendNotification);gain_.setValue(display.gain,juce::dontSendNotification);voices_.setValue(settings_.voices,juce::dontSendNotification);
    start_.setRange(0,static_cast<double>(display.frames?display.frames-2:0),1);end_.setRange(display.frames?2:0,static_cast<double>(display.frames),1);start_.setValue(static_cast<double>(display.loopStart),juce::dontSendNotification);end_.setValue(static_cast<double>(display.loopEnd),juce::dontSendNotification);
    mode_.setSelectedId(display.mode==SamplerMode::gate?1:2,juce::dontSendNotification);loop_.setToggleState(display.loop,juce::dontSendNotification);loop_.setEnabled(display.mode==SamplerMode::gate && display.frames>=2);
    status_.setText("Sample wird vorbereitet...",juce::dontSendNotification);waveform_.peaks={};
    if(build->revision==revision_ && !build->building)
    {for(const auto& i:build->samplers)if(i.trackId==track_){waveform_.peaks=i.peaks;if(selectedZone_)for(const auto& z:i.zones)if(z.zoneId==selectedZone_){waveform_.peaks=z.peaks;}status_.setText(i.error.empty()?juce::String::fromUTF8("Bereit. MIDI-Zielspur im MIDI-Fenster wählen. Änderungen mit Anwenden übernehmen."):juce::String::fromUTF8(i.error.c_str()),juce::dontSendNotification);}if(!build->error.empty())status_.setText(juce::String::fromUTF8(build->error.c_str()),juce::dontSendNotification);}
    waveform_.repaint();
}
void SamplerEditor::refreshStreamingInfo()
{
    const auto build=commands_.audioBuildStatus();const engine::SamplerZoneInfo* selected=nullptr;
    for(const auto& sampler:build->samplers)if(sampler.trackId==track_)for(const auto& zone:sampler.zones)if(zone.zoneId==selectedZone_ || (!selectedZone_ && !model::samplerHasMapping(settings_)))selected=&zone;
    const auto stats=commands_.samplerStreamingStats();juce::String description;
    if(selected && !selected->format.empty()){description=juce::String::fromUTF8(selected->format.c_str())+" | "+(selected->streaming?"Streaming (Vorschau)":"RAM")+" | PCM "+juce::String(selected->pcmBytes/1048576.0,2)+" MiB | Datei "+juce::String(selected->sourceBytes/1048576.0,2)+" MiB";if(const auto source=selected->streamResource.lock();source && source->failed())status_.setText("Streaming-Lesefehler: Zone bleibt bei Cache-Misses stumm. Datei neu zuordnen.",juce::dontSendNotification);}
    description+="\nCache "+juce::String(stats.residentBytes/1048576.0,1)+" / "+juce::String(stats.cacheBytes/1048576.0,0)+juce::String::fromUTF8(" MiB | Unterläufe ")+juce::String(static_cast<juce::int64>(stats.underruns))+" | Lesefehler "+juce::String(static_cast<juce::int64>(stats.decodeErrors));
    streamingStatus_.setText(description,juce::dontSendNotification);
}
void SamplerEditor::apply()
{
    if(commands_.snapshot().revision!=revision_){refresh();return;}auto s=settings_;s.voices=static_cast<int>(voices_.getValue());
    auto change=[&](auto& z){z.rootKey=static_cast<int>(root_.getValue());z.semitones=static_cast<int>(tune_.getValue());z.gain=gain_.getValue();z.mode=mode_.getSelectedId()==2?SamplerMode::oneShot:SamplerMode::gate;z.loop=loop_.getToggleState() && z.mode==SamplerMode::gate;if(z.frames){z.loopStart=static_cast<std::uint64_t>(start_.getValue());z.loopEnd=static_cast<std::uint64_t>(end_.getValue());}};
    if(selectedZone_){for(auto& z:s.zones)if(z.id==selectedZone_)change(z);}else change(s);
    if(!validSampler(s)){status_.setText(juce::String::fromUTF8("Ungültige Zonen- oder Loopwerte; bisheriges Instrument bleibt erhalten."),juce::dontSendNotification);return;}assign(s);
}
bool SamplerEditor::hasUnappliedChanges() const
{
 if(!valid_)return false;auto z=legacySamplerZone(settings_);if(selectedZone_)for(const auto& item:settings_.zones)if(item.id==selectedZone_)z=item;if(model::samplerHasMapping(settings_) && !selectedZone_)z={};
 return zonesView_.hasUnappliedChanges() || root_.getValue()!=z.rootKey || tune_.getValue()!=z.semitones || std::abs(gain_.getValue()-z.gain)>1e-6 || voices_.getValue()!=settings_.voices || mode_.getSelectedId()!=(z.mode==SamplerMode::gate?1:2) || loop_.getToggleState()!=z.loop || start_.getValue()!=z.loopStart || end_.getValue()!=z.loopEnd;
}
void SamplerEditor::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void SamplerEditor::Waveform::paint(juce::Graphics& g)
{g.fillAll(juce::Colour(0xff111923));g.setColour(juce::Colour(0xff4ad9bc));const auto h=getHeight()*.46f;for(std::size_t i=0;i<peaks.size();++i){const auto x=static_cast<float>(i*getWidth())/peaks.size();g.drawLine(x,getHeight()*.5f-peaks[i][1]*h,x,getHeight()*.5f-peaks[i][0]*h,1.5f);}}
void SamplerEditor::resized()
{
    auto a=getLocalBounds().reduced(16);presets_.setBounds(a.removeFromTop(67));zonesView_.setBounds(a.removeFromRight(a.getWidth()/2).reduced(6,0));a.removeFromRight(8);auto row=a.removeFromTop(32);load_.setBounds(row.removeFromLeft(235));file_.setBounds(row);info_.setBounds(a.removeFromTop(26));streamingStatus_.setBounds(a.removeFromTop(40));waveform_.setBounds(a.removeFromTop(60).reduced(0,6));
    std::array<juce::Component*,7> controls{&root_,&tune_,&gain_,&mode_,&start_,&end_,&voices_};for(std::size_t i=0;i<controls.size();++i){row=a.removeFromTop(32);labels_[i].setBounds(row.removeFromLeft(170));controls[i]->setBounds(row);}
    row=a.removeFromTop(32);loop_.setBounds(row.removeFromLeft(260));apply_.setBounds(row);status_.setBounds(a);
}
}

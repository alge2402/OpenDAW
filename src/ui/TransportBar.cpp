#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/TransportBar.h>
#include <opendaw/ui/Theme.h>

namespace opendaw::ui
{
TransportBar::TransportBar(control::CommandService& commands) : commands_(commands)
{
    for (auto* component : std::initializer_list<juce::Component*>
         { &brand_, &play_, &stop_, &record_, &tempoLabel_, &tempo_, &position_, &meterLabel_, &numerator_, &denominator_, &status_ })
        addAndMakeVisible(component);

    for(auto* c:{&metronome_,&clickOutput_,&followButton_})addAndMakeVisible(c);
    metronome_.onClick=[this]{const bool remote=synchronization_.hasProperty("metronome");dispatch(control::SetMetronome{!(remote?bool(synchronization_["metronome"]):commands_.metronomeEnabled())});};
    clickOutput_.onClick=[this]{const bool remote=synchronization_.hasProperty("metronomeLocalOutput");dispatch(control::SetMetronomeOutput{!(remote?bool(synchronization_["metronomeLocalOutput"]):commands_.metronomeLocalOutput())});};
    clickOutput_.setTooltip(l10n::tr("transport.click_hint"));
    followButton_.onClick=[this]{if(follow){follow->click();if(onFollowChanged)onFollowChanged();refresh();}};
    brand_.setText("OpenDAW", juce::dontSendNotification);
    brand_.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    brand_.setColour(l10n::Label::textColourId, theme::text);
    tempoLabel_.setText(l10n::tr("transport.tempo"), juce::dontSendNotification);
    tempoLabel_.setColour(l10n::Label::textColourId, theme::muted);
    tempo_.setRange(control::CommandService::minTempoBpm, control::CommandService::maxTempoBpm, 0.1);
    tempo_.setSliderStyle(l10n::Slider::IncDecButtons);
    tempo_.setTextBoxStyle(l10n::Slider::TextBoxLeft, false, 85, 28);
    tempo_.setTextValueSuffix(" BPM");
    tempo_.setNumDecimalPlacesToDisplay(1);
    tempo_.setTitle(l10n::tr("transport.tempo_title"));
    tempo_.setDescription("Tempo in beats per minute, 20 to 400");
    position_.setText("/", juce::dontSendNotification);
    meterLabel_.setText(l10n::tr("transport.meter"),juce::dontSendNotification);
    meterLabel_.setColour(l10n::Label::textColourId,theme::muted);
    position_.setFont(juce::FontOptions(19.0f));
    position_.setColour(l10n::Label::textColourId, theme::text);
    position_.setJustificationType(juce::Justification::centred);
    position_.setBorderSize(juce::BorderSize<int>(0));
    numerator_.setTitle(l10n::tr("transport.numerator"));
    denominator_.setTitle(l10n::tr("transport.denominator"));
    for (int value=1; value<=32; ++value) numerator_.addItem(juce::String(value),value);
    for (int value : {1,2,4,8,16,32}) denominator_.addItem(juce::String(value),value);
    auto meterChanged = [this]
    {
        dispatch(control::SetTimeSignature{{numerator_.getSelectedId(),denominator_.getSelectedId()}});
    };
    numerator_.onChange = meterChanged;
    denominator_.onChange = meterChanged;
    record_.setTooltip("Audio- oder MIDI-Spur im Arranger scharfschalten. Audioeingang: Optionen > Audio. Stop beendet den Take.");
    record_.onClick=[this]{if(!commands_.midiRecordingStatus().recording && !commands_.audioRecordingStatus().busy)dispatch(control::Record{});};
    status_.setColour(l10n::Label::textColourId, theme::muted);
    status_.setJustificationType(juce::Justification::centredRight);
    play_.onClick = [this] { dispatch(control::Play {}); };
    stop_.onClick = [this] { dispatch(control::Stop {}); };
    tempo_.onValueChange = [this] { dispatch(control::SetTempo { tempo_.getValue() }); };
    for(auto* c:std::initializer_list<juce::Component*>{&loop_,&setIn_,&setOut_,&goIn_,&goOut_,&selection_,&in_,&out_,&regionStatus_})addAndMakeVisible(c);
    in_.setTitle("IN Takt:Beat:Tick");out_.setTitle("OUT Takt:Beat:Tick");
    in_.setTooltip(juce::String::fromUTF8("IN Takt:Beat:Tick; Return übernimmt beide Grenzen"));out_.setTooltip(juce::String::fromUTF8("OUT muss hinter IN liegen; Return übernimmt beide Grenzen"));
    in_.onReturnKey=out_.onReturnKey=[this]{commitRegion();};
    const auto displayedRegion=[this]{const auto s=synchronization_["state"].toString();return s.isNotEmpty() && s!="inactive"?commands_.sharedTimeline().region:commands_.loopRegion();};
    loop_.setTitle(l10n::tr("transport.loop_toggle"));loop_.onClick=[this,displayedRegion]{dispatch(control::SetLoopEnabled{!displayedRegion().loop});};
    const auto displayedTick=[this]{const auto s=synchronization_["state"].toString();return static_cast<model::Tick>(s.isNotEmpty() && s!="inactive"?double(synchronization_["positionTicks"]):commands_.engineTelemetry().positionTicks);};
    setIn_.onClick=[this,displayedTick,displayedRegion]{const auto r=displayedRegion();dispatch(control::SetLoopRegion{displayedTick(),r.out});};
    setOut_.onClick=[this,displayedTick,displayedRegion]{const auto r=displayedRegion();dispatch(control::SetLoopRegion{r.in,displayedTick()});};
    goIn_.onClick=[this,displayedRegion]{dispatch(control::Seek{displayedRegion().in});};goOut_.onClick=[this,displayedRegion]{dispatch(control::Seek{displayedRegion().out});};
    selection_.onClick=[this]{if(onUseSelection)onUseSelection();};
    seek_.setText("1:1:0",false);seek_.setTitle("Songposition Takt:Beat:Tick");seek_.setTooltip("Position eingeben: Takt:Beat:Tick (960 PPQ), Return zum Springen");
    seek_.onReturnKey=[this]
    {
        const auto parts=juce::StringArray::fromTokens(seek_.getText(),":","");if(parts.size()!=3)return;
        const model::MusicalPosition position{parts[0].getLargeIntValue(),parts[1].getIntValue(),parts[2].getIntValue()};
        if(auto tick=commands_.musicalTick(position))dispatch(control::Seek{*tick});
    };
    addAndMakeVisible(seek_);refresh();
    for(auto* c:std::initializer_list<juce::Component*>{&previous_,&marker_,&next_,&markerList_,&timecode_,&fps_})addAndMakeVisible(c);
    previous_.setTitle(l10n::tr("transport.previous_marker"));previous_.setTooltip(juce::String::fromUTF8("Vorheriger Marker; ohne Vorgänger zum Songanfang 1:1:0"));
    marker_.setTitle(l10n::tr("transport.add_marker"));marker_.setTooltip("Benannten Marker an der aktuellen Songposition setzen");
    next_.setTitle(l10n::tr("transport.next_marker"));next_.setTooltip(juce::String::fromUTF8("Nächster Marker; ohne Nachfolger bleibt die Position erhalten"));
    previous_.onClick=[this]{dispatch(control::NavigateMarker{false});};next_.onClick=[this]{dispatch(control::NavigateMarker{true});};
    marker_.onClick=[this,displayedTick]{dispatch(control::AddMarker{displayedTick()});};
    markerList_.onClick=[this]{if(onOpenMarkers)onOpenMarkers();};
    timecode_.setTitle("Song-Timecode HH:MM:SS:FF");timecode_.setTooltip(juce::String::fromUTF8("Songzeit aus vollständiger Tempo-Map; ganze Frames, Non-Drop, ohne 24-Stunden-Umbruch"));
    for(int fps:{24,25,30})fps_.addItem(juce::String(fps)+" fps NDF",fps);
    fps_.setTitle("Timecode-Framerate Non-Drop");fps_.setSelectedId(commands_.timecodeRate(),juce::dontSendNotification);
    fps_.onChange=[this]{dispatch(control::SetTimecodeRate{fps_.getSelectedId()});};
    addAndMakeVisible(timeDisplay_);timeDisplay_.addItem("SMPTE (NDF)",1);timeDisplay_.addItem(l10n::tr("transport.seconds"),2);timeDisplay_.addItem(l10n::tr("transport.bbt"),3);
    timeDisplay_.setTitle(l10n::tr("transport.display_format"));timeDisplay_.setSelectedId(1,juce::dontSendNotification);
    timeDisplay_.onChange=[this]
    {
        const auto format=timeDisplay_.getSelectedId()-1;const auto state=synchronization_["state"].toString();
        if(state.isNotEmpty() && state!="inactive" && onTimeDisplay)
        {const auto result=onTimeDisplay(format);if(!result.ok())status_.setText(l10n::errorText(result.error),juce::dontSendNotification);}
        else localTimeDisplay_=format;
        refresh();
    };
}

void TransportBar::commitRegion()
{
    auto parse=[&](const juce::String& text)->std::optional<model::Tick>
    {
        const auto p=juce::StringArray::fromTokens(text,":","");if(p.size()!=3)return {};
        for(const auto& s:p)if(s.isEmpty() || s.containsAnyOf("-+. ") || !s.containsOnly("0123456789"))return {};
        return commands_.musicalTick({p[0].getLargeIntValue(),p[1].getIntValue(),p[2].getIntValue()});
    };
    const auto in=parse(in_.getText()),out=parse(out_.getText());
    if(in && out)dispatch(control::SetLoopRegion{*in,*out});else regionStatus_.setText(l10n::tr("transport.invalid_region"),juce::dontSendNotification);
}
void TransportBar::dispatch(const control::Command& command)
{
    const auto result = onCommand ? onCommand(command) : commands_.execute(command);
    refresh();
    if (!result.ok())
        status_.setText(l10n::errorText(result.error), juce::dontSendNotification);
}

void TransportBar::refresh()
{
    const bool remote=synchronization_.hasProperty("metronome");
    metronome_.setToggleState(remote?bool(synchronization_["metronome"]):commands_.metronomeEnabled(),juce::dontSendNotification);
    const bool output=remote?bool(synchronization_["metronomeLocalOutput"]):commands_.metronomeLocalOutput();
    clickOutput_.setToggleState(output,juce::dontSendNotification);clickOutput_.setButtonText(l10n::tr(output?"transport.click_owner":"transport.click_muted"));
    followButton_.setToggleState(follow && follow->active(),juce::dontSendNotification);
    followButton_.setButtonText(l10n::tr(follow && follow->suspended?"transport.follow_resume":follow && follow->enabled?"transport.follow_on":"transport.follow_off"));
    followButton_.setTooltip(l10n::tr("transport.follow_hint"));

    const auto regionState=synchronization_["state"].toString();const bool sharedRegion=regionState.isNotEmpty() && regionState!="inactive";
    const auto region=sharedRegion?commands_.sharedTimeline().region:commands_.loopRegion();
    auto text=[&](model::Tick tick){const auto p=commands_.musicalPosition(tick);return juce::String(p.bar)+":"+juce::String(p.beat)+":"+juce::String(p.tick);};
    if(!in_.hasKeyboardFocus(true))in_.setText(text(region.in),false);
    if(!out_.hasKeyboardFocus(true))out_.setText(region.out?text(region.out):juce::String{},false);
    const bool capture=commands_.midiRecordingStatus().recording || commands_.audioRecordingStatus().busy || sharedRegion && bool(synchronization_["recording"]);
    goOut_.setEnabled(region.out>region.in);
    loop_.setToggleState(region.loop,juce::dontSendNotification);loop_.setEnabled(!capture && region.out>region.in);
    regionStatus_.setText(capture && region.loop?"Loop bei Aufnahme ausgesetzt":region.out?"IN/OUT | Drag: Beat, Shift: Takt":"OUT: noch kein Songinhalt",juce::dontSendNotification);
    const auto state = commands_.snapshot();
    const auto recording=commands_.midiRecordingStatus();
    const auto audioRecording=commands_.audioRecordingStatus();
    record_.setEnabled(recording.ready || recording.recording || audioRecording.ready || audioRecording.busy);
    record_.setButtonText(recording.recording || audioRecording.busy?"REC":l10n::tr("transport.record_button"));
    record_.setTooltip(audioRecording.armedTrack?juce::String::fromUTF8("Audioaufnahme: Eingang unter Optionen > Audio wählen, Spur scharfschalten, Record / Stop. Monitoring separat schaltbar."):recording.recording?juce::String::fromUTF8("MIDI-Aufnahme läuft. Stop beendet den Take."):!recording.armedTrack?"Zuerst eine Audio- oder MIDI-Spur mit Arm oder Mixer R bereit schalten.":!recording.ready?juce::String::fromUTF8("MIDI-Aufnahme nicht bereit: Zielspur, Eingang und Arranger-Graph prüfen."):"MIDI-Aufnahme an der aktuellen Songposition starten.");
    record_.setColour(l10n::TextButton::buttonColourId,recording.recording || audioRecording.busy?juce::Colours::red:recording.ready || audioRecording.ready?juce::Colours::darkred:theme::header);
    const auto syncState=synchronization_["state"].toString();
    const auto currentTick=static_cast<model::Tick>(syncState.isNotEmpty() && syncState!="inactive"?double(synchronization_["positionTicks"]):commands_.engineTelemetry().positionTicks);
    const bool mappedTempo=!commands_.tempoMap(0,1).items.empty(),mappedMeter=!commands_.meterMap(0,1).items.empty();
    if(mappedTempo==tempo_.isEnabled())tempo_.setRange(mappedTempo?60000000.0/0xffffff:control::CommandService::minTempoBpm,mappedTempo?60000000.0:control::CommandService::maxTempoBpm,mappedTempo?0.0:0.1);
    tempo_.setValue(mappedTempo?commands_.musicalTempo(currentTick):state.project.tempoBpm, juce::dontSendNotification);
    tempo_.setEnabled(!mappedTempo);tempoLabel_.setText(mappedTempo?l10n::Text("MAP"):l10n::tr("transport.tempo"),juce::dontSendNotification);
    tempo_.setTooltip(l10n::tr(mappedTempo?"transport.tempo_map":"transport.tempo_base"));
    const auto meter=mappedMeter?commands_.musicalMeter(currentTick):state.project.timeSignature;
    numerator_.setSelectedId(meter.numerator,juce::dontSendNotification);
    denominator_.setSelectedId(meter.denominator,juce::dontSendNotification);
    numerator_.setEnabled(!mappedMeter);denominator_.setEnabled(!mappedMeter);
    play_.setColour(l10n::TextButton::buttonColourId,
                    state.playing ? theme::accent.darker(0.5f) : theme::header);
    const auto audio=commands_.engineTelemetry();const auto device=commands_.deviceState();
    timecode_.setText(juce::String::fromUTF8(commands_.timecode(audio.positionTicks).c_str()),juce::dontSendNotification);
    fps_.setSelectedId(commands_.timecodeRate(),juce::dontSendNotification);
    const auto pos=commands_.musicalPosition(static_cast<model::Tick>(audio.positionTicks));
    if(!seek_.hasKeyboardFocus(true))seek_.setText(juce::String(pos.bar)+":"+juce::String(pos.beat)+":"+juce::String(pos.tick),false);
    status_.setText(device && !device->error.empty()?l10n::Text(juce::String::fromUTF8(device->error.c_str())):l10n::tr(audio.prepared?(state.playing?"transport.playing":"transport.stopped"):"transport.engine_closed"),juce::dontSendNotification);
    if(audio.prepared && !commands_.tempoMap(0,1).items.empty())status_.setText(l10n::tr(state.playing?"transport.playing":"transport.stopped")+" | "+juce::String(commands_.musicalTempo(static_cast<model::Tick>(audio.positionTicks)),2)+" BPM (Map)",juce::dontSendNotification);
    if(audio.prepared)status_.setText(status_.getText()+" | "+l10n::tr(commands_.sessionStatus().mode==engine::PlaybackMode::session?"view.session":"view.arranger_only"),juce::dontSendNotification);
    if(recording.recording)status_.setText("REC MIDI | Spur "+juce::String(static_cast<juce::int64>(recording.armedTrack))+" | "+juce::String(static_cast<int>(recording.notes))+" Noten",juce::dontSendNotification);
    else if(recording.interrupted)
    {
        auto message=juce::String("MIDI-Aufnahme unterbrochen")+(recording.clipId?"; Teilaufnahme erhalten":"; keine MIDI-Daten");
        if(!recording.result.ok())message+=" | "+(recording.result.error==control::Error::busy?juce::String(juce::String::fromUTF8("MIDI-Eingang überlastet (Queue/Producer)")):juce::String(l10n::errorText(recording.result.error)));
        status_.setText(message,juce::dontSendNotification);
    }
    status_.setColour(l10n::Label::textColourId,recording.recording?juce::Colours::red:theme::muted);
    if(audioRecording.busy || !audioRecording.result.ok())
    {
        status_.setText(juce::String::fromUTF8(audioRecording.message.c_str())+(audioRecording.busy?" | "+juce::String(audioRecording.capture.sampleRate>0?audioRecording.capture.capturedFrames/audioRecording.capture.sampleRate:0,2)+" s":""),juce::dontSendNotification);
        status_.setColour(l10n::Label::textColourId,audioRecording.capture.error!=engine::RecordingError::none?juce::Colours::orange:juce::Colours::red);
    }
    if(audio.fault!=engine::RenderFault::none)status_.setText("Audio gestoppt: Render-Fehler (siehe Dokumentation)",juce::dontSendNotification);
    const auto sync=synchronization_["state"].toString();
    if(sync.isNotEmpty() && sync!="inactive")
    {
        const auto message=l10n::tr(sync=="synchronized"?"transport.synchronized":sync=="pending"?"transport.pending":sync=="offline"?"transport.offline":sync=="conflict"?"transport.conflict":"transport.resynchronizing").render();
        status_.setText(juce::String(message)+(bool(synchronization_["recording"])?" | REC ("+synchronization_["recordOwner"].toString().substring(0,8)+")":"")+(synchronization_["error"].toString().isEmpty()?"":" | "+synchronization_["error"].toString()),juce::dontSendNotification);
        status_.setColour(l10n::Label::textColourId,sync=="synchronized"?theme::accent:juce::Colours::orange);
        play_.setColour(l10n::TextButton::buttonColourId,bool(synchronization_["playing"])?theme::accent.darker(.5f):theme::header);
        record_.setButtonText(bool(synchronization_["recording"])?"REC":l10n::tr("transport.record_button"));
        const auto tick=double(synchronization_["positionTicks"]);const auto pos=commands_.musicalPosition(static_cast<model::Tick>(tick));
        if(!seek_.hasKeyboardFocus(true))seek_.setText(juce::String(pos.bar)+":"+juce::String(pos.beat)+":"+juce::String(pos.tick),false);
        timecode_.setText(juce::String::fromUTF8(commands_.timecode(tick).c_str()),juce::dontSendNotification);
    }
    const bool shared=sync.isNotEmpty() && sync!="inactive";const auto display=shared?int(synchronization_["display"]):localTimeDisplay_;
    const auto displayTick=shared?double(synchronization_["positionTicks"]):audio.positionTicks;
    timeDisplay_.setSelectedId(display+1,juce::dontSendNotification);fps_.setEnabled(display==0);
    if(display==1)timecode_.setText(juce::String(model::tickToSeconds(*commands_.clusterProject(),displayTick),3)+" s",juce::dontSendNotification);
    else if(display==2){const auto p=commands_.musicalPosition(static_cast<model::Tick>(displayTick));timecode_.setText(juce::String(p.bar)+":"+juce::String(p.beat)+":"+juce::String(p.tick),juce::dontSendNotification);}
}

void TransportBar::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);
    g.setColour(theme::line);
    g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));
}

void TransportBar::resized()
{
    const bool compact=getWidth()<1020;
    auto rows=getLocalBounds().reduced(10,5);auto row=rows.removeFromTop(27);rows.removeFromTop(5);
    brand_.setBounds(row.removeFromLeft(compact?90:124));
    play_.setBounds(row.removeFromLeft(compact?54:62).reduced(3, 0));
    stop_.setBounds(row.removeFromLeft(compact?54:62).reduced(3, 0));
    record_.setBounds(row.removeFromLeft(compact?54:70).reduced(3, 0));
    previous_.setBounds(row.removeFromLeft(compact?32:42).reduced(2,0));marker_.setBounds(row.removeFromLeft(compact?38:52).reduced(2,0));next_.setBounds(row.removeFromLeft(compact?32:42).reduced(2,0));
    row.removeFromLeft(compact?6:12);
    tempoLabel_.setBounds(row.removeFromLeft(compact?42:50));
    tempo_.setBounds(row.removeFromLeft(compact?100:125));
    row.removeFromLeft(compact?8:16);
    meterLabel_.setBounds(row.removeFromLeft(compact?46:56));
    numerator_.setBounds(row.removeFromLeft(58));
    position_.setBounds(row.removeFromLeft(compact?12:14));
    denominator_.setBounds(row.removeFromLeft(58));

    auto lower=rows.removeFromTop(27);
    seek_.setBounds(lower.removeFromLeft(compact?80:120).reduced(3,0));timecode_.setBounds(lower.removeFromLeft(compact?100:130));
    timeDisplay_.setBounds(lower.removeFromLeft(compact?105:125).reduced(3,0));fps_.setBounds(lower.removeFromLeft(compact?90:112).reduced(3,0));markerList_.setBounds(lower.removeFromLeft(compact?90:110).reduced(3,0));metronome_.setBounds(lower.removeFromLeft(compact?85:90).reduced(2,0));clickOutput_.setBounds(lower.removeFromLeft(compact?115:125).reduced(2,0));followButton_.setBounds(lower.removeFromLeft(compact?115:145).reduced(2,0));status_.setBounds(lower);
    rows.removeFromTop(5);auto region=rows.removeFromTop(27);
    loop_.setBounds(region.removeFromLeft(62).reduced(2,0));goIn_.setBounds(region.removeFromLeft(52).reduced(2,0));in_.setBounds(region.removeFromLeft(105).reduced(2,0));setIn_.setBounds(region.removeFromLeft(78).reduced(2,0));
    goOut_.setBounds(region.removeFromLeft(60).reduced(2,0));out_.setBounds(region.removeFromLeft(105).reduced(2,0));setOut_.setBounds(region.removeFromLeft(85).reduced(2,0));selection_.setBounds(region.removeFromLeft(compact?125:150).reduced(2,0));regionStatus_.setBounds(region);
}
bool TransportBar::runMarkerSmokeTest()
{
    marker_.onClick();if(commands_.markers().items.empty())return false;
    fps_.setSelectedId(30,juce::sendNotificationSync);refresh();
    bool ok=commands_.timecodeRate()==30 && timecode_.getText()==juce::String::fromUTF8(commands_.timecode(commands_.engineTelemetry().positionTicks).c_str())
        && getLocalBounds().contains(previous_.getBounds()) && getLocalBounds().contains(next_.getBounds()) && getLocalBounds().contains(fps_.getBounds()) && getLocalBounds().contains(timeDisplay_.getBounds());
    const auto command=onCommand;const auto display=onTimeDisplay;int echoes{};
    model::ObjectId localProbe{};
    if(!commands_.sharedTimeline().region.out)for(const auto& track:commands_.tracks().items)if(track.kind==model::TrackKind::midi)
    {const auto added=commands_.execute(control::AddMidiClip{track.id,{},960,"C35 local range probe"});if(added.ok())localProbe=added.id;break;}
    model::Tick requestedIn=-1,requestedMarker=-1;
    onCommand=[&](const control::Command& c){++echoes;if(const auto* r=std::get_if<control::SetLoopRegion>(&c))requestedIn=r->in;if(const auto* m=std::get_if<control::AddMarker>(&c))requestedMarker=m->tick;return control::Result{};};onTimeDisplay=[&](int){++echoes;return control::Result{};};
    int index{};
    for(const auto* state:{"synchronized","pending","offline","conflict","resynchronizing"})
    {
        auto* object=new juce::DynamicObject;object->setProperty("state",state);object->setProperty("display",index%3);object->setProperty("positionTicks",960.0);object->setProperty("playing",true);object->setProperty("recording",false);
        synchronization_=juce::var(object);refresh();ok=ok && timeDisplay_.getSelectedId()==index%3+1 && !status_.getText().isEmpty();++index;
        if(localProbe)ok=ok && commands_.loopRegion().out>0 && out_.getText().isEmpty();
    }
    ok=ok && echoes==0;setIn_.onClick();marker_.onClick();ok=ok && echoes==2 && requestedIn==960 && requestedMarker==960;
    synchronization_=juce::var{};onCommand=command;onTimeDisplay=display;if(localProbe)ok=commands_.execute(control::Undo{}).ok() && ok;refresh();return ok;
}
bool TransportBar::matchesMappedTempo(double bpm)
{refresh();return std::abs(tempo_.getValue()-bpm)<0.05 && !tempo_.isEnabled() && tempoLabel_.getText()=="MAP";}
}

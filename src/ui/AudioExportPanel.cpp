#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/AudioExportPanel.h>
#include <opendaw/ui/Theme.h>
#include <set>
namespace opendaw::ui
{
AudioExportPanel::AudioExportPanel(control::CommandService& commands):commands_(commands)
{
    for(auto* c:std::initializer_list<juce::Component*>{&range_,&rate_,&format_,&container_,&scope_,&channels_,&processing_,&selection_,&tail_,&compression_,&pacing_,&muteSolo_,&start_,&cancel_,&title_,&options_,&tailLabel_,&status_,&stemInfo_,&metadataInfo_,&metadata_,&cover_,&tracksList_,&compressionLabel_})addAndMakeVisible(c);
    title_.setText(l10n::tr("export.title"),juce::dontSendNotification);
    options_.setText(l10n::tr("export.headings"),juce::dontSendNotification);
    tailLabel_.setText(l10n::tr("export.tail"),juce::dontSendNotification);compressionLabel_.setText(l10n::tr("export.flac"),juce::dontSendNotification);
    for(auto* label:{&title_,&options_,&tailLabel_,&status_,&stemInfo_,&metadataInfo_,&compressionLabel_})label->setColour(l10n::Label::textColourId,theme::text);
    range_.addItem(l10n::tr("export.song"),1);range_.addItem(l10n::tr("export.between"),2);range_.setSelectedId(1);range_.setTitle(l10n::tr("export.range"));
    scope_.addItem(l10n::tr("export.master"),1);scope_.addItem(l10n::tr("export.stems"),2);scope_.setSelectedId(1);scope_.setTitle(l10n::tr("export.scope"));
    container_.addItem("WAV",1);container_.addItem("FLAC",2);container_.addItem(engine::mp3EncoderAvailable()?"MP3 / LAME":l10n::tr("export.no_encoder"),3);container_.setSelectedId(1);container_.setTitle(l10n::tr("export.format"));
    channels_.addItem("Mono",1);channels_.addItem("Stereo",2);channels_.setSelectedId(2);channels_.setTitle(l10n::tr("export.channels"));
    rate_.setTitle("Export-Samplerate");format_.setTitle(juce::String::fromUTF8("Bittiefe / MP3-Qualität"));
    tail_.setRange(0,60,.1);tail_.setValue(commands_.exportTailSeconds());tail_.setSliderStyle(l10n::Slider::IncDecButtons);tail_.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,80,25);tail_.setTitle(l10n::tr("export.tail"));
    tail_.onValueChange=[this]{if(!commands_.rememberExportTail(tail_.getValue()))startError_=l10n::tr("plugins.error");};
    compression_.setRange(0,8,1);compression_.setValue(5);compression_.setSliderStyle(l10n::Slider::IncDecButtons);compression_.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,45,25);compression_.setTitle("FLAC-Kompressionsstufe 0 bis 8");
    pacing_.setToggleState(!commands_.pluginSlots(0,1).items.empty(),juce::dontSendNotification);pacing_.setTooltip(juce::String::fromUTF8("Eigene Plugin-Instanzen bei etwa Echtzeitgeschwindigkeit verarbeiten. Keine Garantie für alle VST3-Plugins."));
    processing_.addItem(l10n::tr("export.dry"),1);processing_.addItem(l10n::tr("export.track_fx"),2);processing_.addItem(l10n::tr("export.master_fx"),3);processing_.setSelectedId(2);processing_.setTitle(l10n::tr("export.processing"));
    selection_.addItem(l10n::tr("export.all_tracks"),1);selection_.addItem(l10n::tr("export.selected_tracks"),2);selection_.setSelectedId(1);selection_.setTitle(l10n::tr("export.track_selection"));muteSolo_.setToggleState(true,juce::dontSendNotification);
    tracksList_.setMultipleSelectionEnabled(true);tracksList_.setRowHeight(25);tracksList_.setOutlineThickness(1);
    container_.onChange=[this]{optionsChanged();};scope_.onChange=[this]{resized();};selection_.onChange=[this]{resized();};processing_.onChange=[this]{resized();};
    metadata_.onClick=[this]{if(onMetadataRequested)onMetadataRequested();};cover_.onClick=[this]{if(onCoverRequested)onCoverRequested();};
    start_.onClick=[this]{choose();};cancel_.onClick=[this]{commands_.cancelAudioExport(operation_);};
    setSize(690,630);optionsChanged();refreshTracks();startTimerHz(10);timerCallback();
}
void AudioExportPanel::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void AudioExportPanel::optionsChanged()
{
    const auto previous=rate_.getSelectedId();const auto format=container_.getSelectedId();rate_.clear(juce::dontSendNotification);for(auto n:{44100,48000,96000})if(format!=3 || n<=48000)rate_.addItem(juce::String(n)+" Hz",n);rate_.setSelectedId(previous && (format!=3 || previous<=48000)?previous:48000,juce::dontSendNotification);
    format_.clear(juce::dontSendNotification);
    if(format==3){for(auto n:{128,192,256,320})format_.addItem("CBR "+juce::String(n)+" kbit/s",n);for(int q=0;q<=9;++q)format_.addItem("VBR Q"+juce::String(q)+(q==0?juce::String::fromUTF8(" (beste Qualität)"):""),1000+q);format_.setSelectedId(320,juce::dontSendNotification);channels_.setSelectedId(2,juce::dontSendNotification);}
    else{format_.addItem("16-Bit PCM / TPDF",1);format_.addItem("24-Bit PCM / TPDF",2);if(format==1)format_.addItem("32-Bit Float",3);format_.setSelectedId(2,juce::dontSendNotification);}
    resized();
}
void AudioExportPanel::resized()
{
    auto a=getLocalBounds().reduced(14);title_.setBounds(a.removeFromTop(28));options_.setBounds(a.removeFromTop(23));auto row=a.removeFromTop(28);range_.setBounds(row.removeFromLeft(280).reduced(2,0));scope_.setBounds(row.reduced(2,0));a.removeFromTop(8);
    row=a.removeFromTop(28);container_.setBounds(row.removeFromLeft(110).reduced(2,0));rate_.setBounds(row.removeFromLeft(140).reduced(2,0));channels_.setBounds(row.removeFromLeft(100).reduced(2,0));format_.setBounds(row.reduced(2,0));a.removeFromTop(8);
    row=a.removeFromTop(28);compressionLabel_.setBounds(row.removeFromLeft(140));compression_.setBounds(row.removeFromLeft(100));compression_.setVisible(container_.getSelectedId()==2);compressionLabel_.setVisible(compression_.isVisible());
    row=a.removeFromTop(28);tailLabel_.setBounds(row.removeFromLeft(340));tail_.setBounds(row.removeFromLeft(130));pacing_.setBounds(a.removeFromTop(30));
    const bool stems=scope_.getSelectedId()==2;
    for(auto* c:std::initializer_list<juce::Component*>{&processing_,&selection_,&muteSolo_,&tracksList_,&stemInfo_})c->setVisible(stems);
    if(stems)
    {
        processing_.setBounds(a.removeFromTop(28));row=a.removeFromTop(30);selection_.setBounds(row.removeFromLeft(220));muteSolo_.setBounds(row);tracksList_.setBounds(a.removeFromTop(100));tracksList_.setEnabled(selection_.getSelectedId()==2 && !commands_.audioExportStatus().running);
        stemInfo_.setText(processing_.getSelectedId()==3?juce::String(u8"Mastereffekte wirken je Stem separat. Ihre Summe kann vom Mastermix abweichen."):juce::String(u8"Gleicher Start und gleiche Länge für alle Dateien. Stille bleibt erhalten. Neuer Zielordner; Veröffentlichung erst nach vollständigem Erfolg."),juce::dontSendNotification);stemInfo_.setBounds(a.removeFromTop(44));
    }
    row=a.removeFromTop(30);metadata_.setBounds(row.removeFromLeft(230));cover_.setBounds(row.removeFromLeft(180));metadataInfo_.setBounds(a.removeFromTop(38));
    auto buttons=getLocalBounds().reduced(14).removeFromBottom(32);start_.setBounds(buttons.removeFromLeft(210));buttons.removeFromLeft(12);cancel_.setBounds(buttons.removeFromLeft(180));status_.setBounds(a.withBottom(buttons.getY()-5));
}
void AudioExportPanel::refreshTracks()
{
    std::set<model::ObjectId> selected;const auto rows=tracksList_.getSelectedRows();for(int i=0;i<rows.size();++i)if(rows[i]>=0 && std::size_t(rows[i])<tracks_.size())selected.insert(tracks_[std::size_t(rows[i])].id);
    tracks_.clear();for(std::size_t offset=0;;){auto page=commands_.tracks(offset,control::CommandService::maxPageSize);tracks_.insert(tracks_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}
    std::erase_if(tracks_,[&](const auto& track)
    {
        const auto host=commands_.clusterMasterTrack(track.kind==model::TrackKind::clusterHost?track.id:track.clusterHostId);
        if(!host)return track.kind==model::TrackKind::clusterHost;
        if(track.kind!=model::TrackKind::clusterHost)return !host->clusterMaster.id.empty();
        return host->clusterPlayback.mode==model::ClusterPlaybackMode::disabled ||
               !host->clusterPlayback.rendered || host->clusterPlayback.rendered->stale;
    });
    tracksList_.deselectAllRows();tracksList_.updateContent();for(std::size_t i=0;i<tracks_.size();++i)if(selected.contains(tracks_[i].id))tracksList_.selectRow(int(i),false,false);trackRevision_=commands_.snapshot().revision;
}
void AudioExportPanel::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if(row<0 || std::size_t(row)>=tracks_.size())return;const auto& t=tracks_[std::size_t(row)];g.fillAll(selected?theme::accent.withAlpha(.25f):theme::panel);g.setColour(theme::text);g.drawText(juce::String::fromUTF8(t.name.c_str())+(t.kind==model::TrackKind::clusterHost?"  [Cluster]":t.kind==model::TrackKind::audio?"  [Audio]":"  [MIDI]")+(t.mixer.mute?"  [Mute]":"")+(t.mixer.solo?"  [Solo]":""),8,0,width-16,height,juce::Justification::centredLeft);
}
void AudioExportPanel::choose()
{
    const bool stems=scope_.getSelectedId()==2;const auto container=static_cast<engine::AudioExportFormat>(container_.getSelectedId()-1);
    if(container==engine::AudioExportFormat::mp3 && !engine::mp3EncoderAvailable()){startError_=juce::String::fromUTF8("MP3-Encoder-DLL fehlt. Vollständiges Releasepaket verwenden.");timerCallback();return;}
    if(stems && selection_.getSelectedId()==2 && tracksList_.getNumSelectedRows()==0){startError_=l10n::tr("export.select_first");timerCallback();return;}
    engine::AudioExportOptions options;options.region=range_.getSelectedId()==2;options.format=container;options.sampleRate=static_cast<unsigned>(rate_.getSelectedId());options.channels=static_cast<unsigned>(channels_.getSelectedId());options.tailSeconds=tail_.getValue();options.realtimePacing=pacing_.getToggleState();options.flacCompression=static_cast<unsigned>(compression_.getValue());
    if(container==engine::AudioExportFormat::mp3){options.mp3Vbr=format_.getSelectedId()>=1000;options.mp3VbrQuality=options.mp3Vbr?unsigned(format_.getSelectedId()-1000):2;options.mp3Bitrate=options.mp3Vbr?320:unsigned(format_.getSelectedId());}
    else options.encoding=static_cast<engine::WaveEncoding>(format_.getSelectedId()-1);
    options.stems=stems;options.stemProcessing=static_cast<engine::StemProcessing>(processing_.getSelectedId()-1);options.respectMuteSolo=muteSolo_.getToggleState();
    if(stems && selection_.getSelectedId()==2){const auto rows=tracksList_.getSelectedRows();for(int i=0;i<rows.size();++i)if(rows[i]>=0 && std::size_t(rows[i])<tracks_.size())options.tracks.push_back(tracks_[std::size_t(rows[i])].id);}
    const auto extension=juce::String(engine::exportExtension(container));const auto home=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile(stems?"OpenDAW-Stems":"OpenDAW-Export"+extension);
    chooser_=std::make_unique<juce::FileChooser>(stems?juce::String(u8"Neuen Stem-Zielordner festlegen (Name darf noch nicht existieren)"):juce::String(u8"Audiodatei exportieren"),home,stems?juce::String{}:"*"+extension);juce::Component::SafePointer<AudioExportPanel> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe,options,extension](const juce::FileChooser& chooser) mutable
    {
        if(!safe || chooser.getResult()==juce::File())return;auto file=chooser.getResult();
        if(!options.stems){if(file.getFileExtension().isEmpty())file=file.withFileExtension(extension);if(file.getFileExtension().toLowerCase()!=extension){safe->startError_=l10n::tr("export.extension_error");safe->timerCallback();return;}}
        if(file.exists()){safe->startError_=l10n::tr("export.exists");safe->timerCallback();return;}
        options.path=std::filesystem::u8path(file.getFullPathName().toStdString());const auto result=safe->commands_.startAudioExport(options);
        safe->startError_=result.ok()?juce::String{}:l10n::errorText(result);
        safe->timerCallback();
    });
}
void AudioExportPanel::timerCallback()
{
    const auto s=commands_.audioExportStatus();if(s.id)operation_=s.id;start_.setEnabled(!s.running);cancel_.setEnabled(s.running);
    for(auto* c:std::initializer_list<juce::Component*>{&range_,&rate_,&format_,&container_,&scope_,&channels_,&processing_,&selection_,&tail_,&compression_,&pacing_,&muteSolo_,&metadata_,&cover_})c->setEnabled(!s.running);
    channels_.setEnabled(!s.running && container_.getSelectedId()!=3);tracksList_.setEnabled(!s.running && selection_.getSelectedId()==2);
    if(!s.running && trackRevision_!=commands_.snapshot().revision)refreshTracks();
    const auto& m=commands_.songMetadata();metadataInfo_.setText((m.title.empty()?juce::String(l10n::tr("export.no_title")):juce::String::fromUTF8(m.title.c_str()).substring(0,100))+(m.cover?" | Cover eingebettet":" | Kein Cover"),juce::dontSendNotification);
    if(startError_.isNotEmpty())status_.setText(startError_,juce::dontSendNotification);
    else if(s.running)status_.setText(s.totalFrames?"Export: "+juce::String(100.0*s.completedFrames/s.totalFrames,1)+" %":"Rendergraph und eigene Plugin-Instanzen werden vorbereitet...",juce::dontSendNotification);
    else if(s.done)status_.setText(juce::String::fromUTF8(s.result.message.c_str())+(s.result.ok?"\n"+juce::String(static_cast<juce::int64>(s.result.frames))+" Frames je Datei | "+juce::String(s.options.sampleRate)+" Hz | Peak "+juce::String(s.result.peak,6)+" | Clipping: "+juce::String(static_cast<juce::int64>(s.result.clippedSamples))+(s.options.stems?" | "+juce::String(int(s.result.files.size()))+" Stems":juce::String{}):juce::String{}),juce::dontSendNotification);
    else if(container_.getSelectedId()==1)status_.setText(u8"WAV: RIFF-INFO für Titel, Interpret, Album, Datum, Genre, Titelnummer, Kommentar und Copyright. Weitere Felder und Cover bleiben im Projekt. Unicode-Unterstützung hängt vom Player ab. Keine Normalisierung oder Überschreibung.",juce::dontSendNotification);
    else if(container_.getSelectedId()==2)status_.setText(u8"FLAC: verlustfreie 16/24-Bit-PCM-Daten, Vorbis-Comments und eingebettetes Cover. Kompression 0–8 verändert die PCM-Qualität nicht. Keine Normalisierung oder Überschreibung.",juce::dontSendNotification);
    else status_.setText(u8"MP3: verlustbehaftetes Stereo bei 44,1/48 kHz; CBR oder VBR. ID3v2.3 mit JPEG-Frontcover (600 × 600 Pixel). LAME-Tag für Encoder-Delay/Padding. Die Ausgabe wurde nicht automatisch normalisiert.",juce::dontSendNotification);
}
}

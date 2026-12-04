#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/AnalyzerPanel.h>
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace opendaw::ui
{
namespace
{
juce::String utf(const std::string& s){return juce::String::fromUTF8(s.c_str());}
juce::String measured(std::optional<double> value,const char* unit){return value?juce::String(*value,2)+" "+unit:juce::String(l10n::tr("analyzer.not_reliable"));}
constexpr const char* categories[]{"","level","clipping","frequency","harmony","timing","instrument","hint"};
juce::String trackName(const std::vector<control::TrackSummary>& rows,model::ObjectId id){for(const auto& row:rows)if(row.id==id)return utf(row.name);return id?"Spur "+juce::String(id):"Master / externe Datei";}
}
void AnalyzerPanel::Tracks::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if(row<0 || row>=int(rows.size()))return;if(selected)g.fillAll(juce::Colour(0xff324e66));g.setColour(juce::Colours::white);g.drawText(utf(rows[std::size_t(row)].name),8,0,width-16,height,juce::Justification::centredLeft);
}
AnalyzerPanel::AnalyzerPanel(control::CommandService& commands,model::ObjectId selected):commands_(commands)
{
    setSize(1080,880);setTitle("Audio & MIDI Analyzer");
    for(auto* c:std::initializer_list<juce::Component*>{&scope_,&key_,&timing_,&grid_,&category_,&signal_,&plot_,&title_,&status_,&toleranceLabel_,&trackLabel_,&optionsLabel_,&rangeLabel_,&audio_,&midi_,&combined_,&cancel_,&external_,&save_,&region_,&master_,&masterFx_,&pitch_,&range_,&tolerance_,&low_,&high_,&progressBar_,&tracks_,&findings_,&detail_})addAndMakeVisible(c);
    title_.setText(l10n::tr("analyzer.title"),juce::dontSendNotification);title_.setFont(juce::Font(juce::FontOptions(19)));
    scope_.addItemList({l10n::tr("analyzer.entire_song"),l10n::tr("analyzer.master_only"),l10n::tr("export.selected_tracks"),l10n::tr("analyzer.external_scope")},1);scope_.setSelectedId(1);
    key_.addItem(l10n::tr("analyzer.key_auto"),1);const l10n::Text names[]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};for(int minor=0;minor<2;++minor)for(int root=0;root<12;++root)key_.addItem(juce::String(names[root])+(minor?l10n::tr("analyzer.minor"):l10n::tr("analyzer.major")),2+minor*12+root);key_.setSelectedId(1);
    timing_.addItemList({l10n::tr("analyzer.quantized"),l10n::tr("analyzer.human"),"Swing 2:1",l10n::tr("analyzer.free")},1);timing_.setSelectedId(2);
    grid_.addItemList({l10n::tr("style.grid")+" 1/4",l10n::tr("style.grid")+" 1/8",l10n::tr("style.grid")+" 1/16",l10n::tr("style.grid")+" 1/32"},1);grid_.setSelectedId(3);
    toleranceLabel_.setText(l10n::tr("analyzer.tolerance"),juce::dontSendNotification);tolerance_.setRange(0,240,1);tolerance_.setValue(40);tolerance_.setTextBoxStyle(l10n::Slider::TextBoxRight,false,50,24);
    low_.setRange(0,127,1);high_.setRange(0,127,1);low_.setValue(0);high_.setValue(127);for(auto* s:{&low_,&high_})s->setTextBoxStyle(l10n::Slider::TextBoxRight,false,42,24);
    rangeLabel_.setText(l10n::tr("analyzer.midi_range"),juce::dontSendNotification);master_.setToggleState(true,juce::dontSendNotification);
    masterFx_.setTooltip("Einzelspur inklusive Mastereffekten. Bei nichtlinearer Masterbearbeitung ergeben diese Stems addiert nicht zwingend den Mastermix.");pitch_.setTooltip(juce::String::fromUTF8("Optional für isolierte monophone Quellen, 45-1200 Hz, höchstens 5 Minuten. Keine Extraktion aller Noten aus einem Mix."));region_.setTooltip("Analysiert IN bis OUT genau einmal. Die Transport-Loop-Einstellung erzeugt keine Wiederholung.");
    category_.addItemList({l10n::tr("analyzer.all_categories"),l10n::tr("analyzer.level"),"Clipping",l10n::tr("analyzer.frequencies"),l10n::tr("analyzer.harmony"),"Timing",l10n::tr("analyzer.instrument_problems"),l10n::tr("analyzer.hints")},1);category_.setSelectedId(1);category_.onChange=[this]{filter();};
    plot_.addItemList({l10n::tr("analyzer.level_plot"),l10n::tr("analyzer.loudness_plot"),l10n::tr("analyzer.spectrum"),l10n::tr("analyzer.stereo")},1);plot_.setSelectedId(1);plot_.onChange=[this]{repaint();};signal_.onChange=[this]{repaint();};
    tracks_.setMultipleSelectionEnabled(true);tracks_.setRowHeight(24);findings_.setRowHeight(31);detail_.setMultiLine(true);detail_.setReadOnly(true);detail_.setScrollbarsShown(true);detail_.setText(l10n::tr("analyzer.readonly_info"));
    for(std::size_t offset=0;;){auto page=commands_.tracks(offset,128);tracksModel_.rows.insert(tracksModel_.rows.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}tracks_.updateContent();for(std::size_t i=0;i<tracksModel_.rows.size();++i)if(tracksModel_.rows[i].id==selected)tracks_.selectRow(int(i));trackLabel_.setText(l10n::tr("analyzer.track_selection"),juce::dontSendNotification);
    optionsLabel_.setText("Bewertungen sind Hypothesen. Keine automatische Korrektur.",juce::dontSendNotification);
    audio_.onClick=[this]{start(analyzer::Mode::audio);};midi_.onClick=[this]{start(analyzer::Mode::midi);};combined_.onClick=[this]{start(analyzer::Mode::combined);};cancel_.onClick=[this]{commands_.analyzer().cancel();};external_.onClick=[this]{chooseExternal();};save_.onClick=[this]{exportReport();};
    startTimerHz(10);updateReport();
}
AnalyzerPanel::~AnalyzerPanel(){stopTimer();findings_.setModel(nullptr);tracks_.setModel(nullptr);}
void AnalyzerPanel::start(analyzer::Mode mode)
{
    analyzer::Options o;o.mode=mode;o.region=region_.getToggleState();o.pitch=pitch_.getToggleState();o.masterEffectsOnStems=masterFx_.getToggleState();o.timing=static_cast<analyzer::Timing>(timing_.getSelectedId()-1);o.gridTicks=960>>(grid_.getSelectedId()-1);o.toleranceTicks=model::Tick(tolerance_.getValue());
    auto key=key_.getSelectedId()-2;if(key>=0){o.keyRoot=key%12;o.minor=key>=12;}if(range_.getToggleState()){o.rangeLow=int(low_.getValue());o.rangeHigh=int(high_.getValue());}
    if(scope_.getSelectedId()==2){o.includeTracks=false;o.master=true;}
    else if(scope_.getSelectedId()==3){o.master=master_.getToggleState();auto rows=tracks_.getSelectedRows();for(int i=0;i<rows.size();++i){auto row=rows[i];if(row>=0 && row<int(tracksModel_.rows.size()))o.tracks.push_back(tracksModel_.rows[std::size_t(row)].id);}if(o.tracks.empty()){status_.setText(juce::String::fromUTF8("Bitte mindestens eine Spur auswählen."),juce::dontSendNotification);return;}}
    else if(scope_.getSelectedId()==4){if(mode!=analyzer::Mode::audio || externalFile_.empty()){status_.setText(juce::String::fromUTF8("Audiodatei auswählen und Audioanalyse starten."),juce::dontSendNotification);return;}o.externalFile=externalFile_;}
    const auto started=commands_.startAnalysis(o);
    if(!started.ok())
    {
        startError_="Analyse konnte nicht starten\n"+l10n::errorText(started);
        updateReport();return;
    }
    startError_.clear();displayedId_=0;report_.reset();filtered_.clear();findings_.updateContent();updateReport();
}
void AnalyzerPanel::chooseExternal()
{
    chooser_=std::make_unique<juce::FileChooser>("Audiodatei nur lesend analysieren",juce::File{},"*.wav;*.flac;*.mp3;*.ogg");juce::Component::SafePointer<AnalyzerPanel> safe(this);chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& c){if(!safe)return;auto file=c.getResult();if(!file.existsAsFile())return;safe->externalFile_=std::filesystem::u8path(file.getFullPathName().toStdString());safe->scope_.setSelectedId(4);safe->status_.setText("Datei: "+file.getFileName()+" (nur lesend)",juce::dontSendNotification);});
}
void AnalyzerPanel::exportReport()
{
    if(!report_)return;chooser_=std::make_unique<juce::FileChooser>("Separaten Analysebericht speichern",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getNonexistentChildFile("OpenDAW-Analyse",".json",false),"*.json");juce::Component::SafePointer<AnalyzerPanel> safe(this);auto report=report_;chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe,report](const juce::FileChooser& c){if(!safe)return;auto file=c.getResult();if(file==juce::File{})return;if(file.existsAsFile()){safe->status_.setText("Bericht nicht geschrieben: Ziel existiert bereits.",juce::dontSendNotification);return;}const auto stale=report->revision!=safe->commands_.snapshot().revision;const auto text=juce::JSON::toString(analyzer::reportJson(*report,stale));auto written=file.replaceWithText(text);safe->status_.setText(written?juce::String::fromUTF8("Separater JSON-Bericht gespeichert; Projekt unverändert."):"Analysebericht konnte nicht gespeichert werden.",juce::dontSendNotification);});
}
void AnalyzerPanel::timerCallback(){updateReport();}
void AnalyzerPanel::updateReport()
{
    const auto state=commands_.analyzer().status();progress_=state.progress;cancel_.setEnabled(state.running);save_.setEnabled(bool(report_));for(auto* b:{&audio_,&midi_,&combined_})b->setEnabled(!state.running);
    if(startError_.isNotEmpty()){status_.setText(startError_,juce::dontSendNotification);return;}
    if(!state.id){status_.setText(l10n::tr("analyzer.ready"),juce::dontSendNotification);return;}
    const auto stale=commands_.analysisStale(state);
    status_.setText(state.running?juce::String::fromUTF8("Analyse läuft im Hintergrund - Projektrevision ")+juce::String(state.revision):state.cancelled?juce::String::fromUTF8("Analyse abgebrochen; Projekt unverändert."):!state.error.empty()?"Analyse fehlgeschlagen: "+utf(state.error):juce::String(stale?"VERALTET - ":"")+"Analyse abgeschlossen: "+juce::String(state.report?state.report->findings.size():0)+" Hinweise | Revision "+juce::String(state.revision),juce::dontSendNotification);
    if(state.report && (displayedId_!=state.id || lastStale_!=stale)){report_=state.report;displayedId_=state.id;lastStale_=stale;signal_.clear(juce::dontSendNotification);for(std::size_t i=0;i<report_->audio.size();++i)signal_.addItem(utf(report_->audio[i].name),int(i+1));if(!report_->audio.empty())signal_.setSelectedId(1);filter();if(!report_->audio.empty()){const auto& m=report_->audio.front();detail_.setText(utf(m.name)+" | "+utf(m.processing)+"\nSample Peak: "+juce::String(m.samplePeakDb,2)+" dBFS | True Peak: "+juce::String(m.truePeakDb,2)+" dBTP | RMS: "+juce::String(m.rmsDb,2)+" dBFS\nIntegrated: "+measured(m.integratedLufs,"LUFS")+(m.loudnessReliable?"":juce::String::fromUTF8(" (nicht zuverlässig messbar)"))+" | Short-Term max: "+measured(m.shortTermMaxLufs,"LUFS")+" | LRA: "+measured(m.loudnessRange,"LU")+(m.lraReliable?"":juce::String::fromUTF8(" (nicht zuverlässig messbar)"))+"\nL/R-Korrelation: "+measured(m.correlation,"")+"\nMusikalische Bewertung und objektive Messung bleiben getrennt.");}repaint();}
    if(report_ && report_->id!=state.id){const auto old=commands_.analyzer().status(report_->id);status_.setText(status_.getText()+" | Sichtbarer vorheriger Bericht: Revision "+juce::String(report_->revision)+(commands_.analysisStale(old)?" (veraltet)":""),juce::dontSendNotification);}
    save_.setEnabled(bool(report_));progressBar_.repaint();
}
void AnalyzerPanel::filter()
{
    filtered_.clear();if(report_){const auto category=std::clamp(category_.getSelectedId()-1,0,7);for(std::size_t i=0;i<report_->findings.size();++i)if(!category || report_->findings[i].category==categories[category])filtered_.push_back(i);}findings_.updateContent();findings_.repaint();
}
void AnalyzerPanel::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if(!report_ || row<0 || row>=int(filtered_.size()))return;const auto& f=report_->findings[filtered_[std::size_t(row)]];if(selected)g.fillAll(juce::Colour(0xff324e66));g.setColour(f.objective?juce::Colour(0xffffc786):juce::Colours::white);auto label=trackName(tracksModel_.rows,f.track)+" | Takt "+juce::String(f.position.bar)+":"+juce::String(f.position.beat)+" | "+utf(f.message)+"  ("+juce::String(int(f.confidence*100))+"%)";g.drawText(label,7,0,width-14,height,juce::Justification::centredLeft);
}
bool AnalyzerPanel::navigateFinding(std::uint64_t id)
{
    if(!report_ || report_->external || commands_.analysisStale(commands_.analyzer().status(report_->id)))return false;auto found=std::find_if(report_->findings.begin(),report_->findings.end(),[&](const auto& f){return f.id==id;});if(found==report_->findings.end())return false;if(onNavigate)onNavigate(*found);return bool(onNavigate);
}
void AnalyzerPanel::selectedRowsChanged(int row)
{
    if(!report_ || row<0 || row>=int(filtered_.size()))return;const auto& f=report_->findings[filtered_[std::size_t(row)]];auto location=trackName(tracksModel_.rows,f.track)+(f.otherTrack?" / "+trackName(tracksModel_.rows,f.otherTrack):"")+" | Takt "+juce::String(f.position.bar)+", Beat "+juce::String(f.position.beat)+(f.pitch>=0?" | "+utf(model::midiNoteName(f.pitch,commands_.middleCOctave())):"");auto measuredBand=f.frequencyHigh>0?"\nFrequenzband: "+juce::String(f.frequencyLow,0)+" - "+juce::String(f.frequencyHigh,0)+juce::String::fromUTF8(" Hz; Überlagerungsanteil ")+juce::String(f.value,2):juce::String{};detail_.setText(location+"\n"+utf(f.message)+"\n"+utf(f.reason)+measuredBand+"\nKontext: "+utf(f.context)+"\nKonfidenz: "+juce::String(f.confidence,2)+(f.objective?" | objektiver Messbefund":" | musikalischer Hinweis, kein sicherer Fehler")+"\n"+utf(f.suggestion));navigateFinding(f.id);
}
void AnalyzerPanel::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1b222c));g.setColour(juce::Colour(0xff10151d));g.fillRect(plotBounds_);if(!report_ || report_->audio.empty() || plotBounds_.isEmpty())return;const auto index=std::size_t(std::clamp(signal_.getSelectedId()-1,0,int(report_->audio.size()-1)));const auto& m=report_->audio[index];auto area=plotBounds_.reduced(42,16).toFloat();
    g.setColour(juce::Colours::grey);g.drawRect(area);g.setColour(juce::Colours::white);g.setFont(12);g.drawText(plot_.getText(),plotBounds_.withHeight(18),juce::Justification::centred);
    auto y=[&](double db){return area.getBottom()-float(std::clamp((db+90)/96.,0.,1.))*area.getHeight();};
    if(plot_.getSelectedId()==3){juce::Path path;for(std::size_t i=0;i<128;++i){auto x=area.getX()+float(i/127.)*area.getWidth();if(!i)path.startNewSubPath(x,y(m.spectrumDb[i]));else path.lineTo(x,y(m.spectrumDb[i]));}g.setColour(juce::Colours::cyan);g.strokePath(path,juce::PathStrokeType(1.5));g.drawText("20 Hz                         logarithmisch                         24 kHz",plotBounds_.withY(plotBounds_.getBottom()-18).withHeight(18),juce::Justification::centred);}
    else if(plot_.getSelectedId()==4){g.setColour(juce::Colours::cyan);g.fillRect(area.withWidth(area.getWidth()*.4f).withY(y(m.channelRmsDb[0])).withBottom(area.getBottom()));if(m.channels==2){g.setColour(juce::Colours::orange);g.fillRect(area.withX(area.getX()+area.getWidth()*.6f).withWidth(area.getWidth()*.4f).withY(y(m.channelRmsDb[1])).withBottom(area.getBottom()));}g.setColour(juce::Colours::white);g.drawText("L / R RMS | Korrelation: "+measured(m.correlation,""),plotBounds_.withY(plotBounds_.getBottom()-18).withHeight(18),juce::Justification::centred);}
    else{juce::Path a,b;bool firstA=true,firstB=true;for(const auto& w:m.windows){const auto x=area.getX()+float(w.seconds/std::max(.001,m.duration))*area.getWidth();const auto first=plot_.getSelectedId()==2?w.momentary:w.rms>0?20*std::log10(w.rms):-160;const auto second=plot_.getSelectedId()==2?w.shortTerm:w.peak>0?20*std::log10(w.peak):-160;if(first> -159){if(firstA)a.startNewSubPath(x,y(first));else a.lineTo(x,y(first));firstA=false;}if(second> -159){if(firstB)b.startNewSubPath(x,y(second));else b.lineTo(x,y(second));firstB=false;}}g.setColour(juce::Colours::cyan);g.strokePath(a,juce::PathStrokeType(1.4));g.setColour(juce::Colours::orange);g.strokePath(b,juce::PathStrokeType(1.2));g.setColour(juce::Colour(0x80f4ce73));for(const auto& f:report_->findings)if(f.track==m.track){auto x=area.getX()+float((f.seconds-m.startSeconds)/std::max(.001,m.duration))*area.getWidth();if(x>=area.getX() && x<=area.getRight())g.drawVerticalLine(int(x),area.getY(),area.getBottom());}g.setColour(juce::Colours::white);g.drawText(plot_.getSelectedId()==2?"Momentary / Short-Term (LUFS) | Zeit im Analysebereich":"RMS / Sample Peak (dBFS) | Zeit im Analysebereich",plotBounds_.withY(plotBounds_.getBottom()-18).withHeight(18),juce::Justification::centred);}
}
void AnalyzerPanel::resized()
{
    auto area=getLocalBounds().reduced(12);title_.setBounds(area.removeFromTop(30));auto row=area.removeFromTop(32);scope_.setBounds(row.removeFromLeft(285).reduced(2));region_.setBounds(row.removeFromLeft(90));external_.setBounds(row.removeFromLeft(130).reduced(2));master_.setBounds(row.removeFromLeft(180));masterFx_.setBounds(row);
    row=area.removeFromTop(34);key_.setBounds(row.removeFromLeft(225).reduced(2));timing_.setBounds(row.removeFromLeft(200).reduced(2));grid_.setBounds(row.removeFromLeft(140).reduced(2));toleranceLabel_.setBounds(row.removeFromLeft(160));tolerance_.setBounds(row);
    row=area.removeFromTop(32);pitch_.setBounds(row.removeFromLeft(235));range_.setBounds(row.removeFromLeft(150));rangeLabel_.setBounds(row.removeFromLeft(120));low_.setBounds(row.removeFromLeft(160));high_.setBounds(row.removeFromLeft(160));
    row=area.removeFromTop(35);for(auto* b:{&audio_,&midi_,&combined_})b->setBounds(row.removeFromLeft(175).reduced(2));cancel_.setBounds(row.removeFromLeft(110).reduced(2));save_.setBounds(row.removeFromLeft(140).reduced(2));progressBar_.setBounds(row.reduced(3));
    status_.setBounds(area.removeFromTop(25));optionsLabel_.setBounds(area.removeFromTop(22));
    detail_.setBounds(area.removeFromBottom(140).reduced(1));plotBounds_=area.removeFromBottom(185).reduced(1);row=area.removeFromBottom(30);signal_.setBounds(row.removeFromLeft(240).reduced(2));plot_.setBounds(row.removeFromLeft(210).reduced(2));
    auto left=area.removeFromLeft(205);trackLabel_.setBounds(left.removeFromTop(29));tracks_.setBounds(left.reduced(2));category_.setBounds(area.removeFromTop(29).reduced(2));findings_.setBounds(area.reduced(2));
}
bool AnalyzerPanel::runInteractionTest()
{
    category_.setSelectedId(5);filter();if(!filtered_.empty())findings_.selectRow(0);plot_.setSelectedId(3);repaint();return report_ && !filtered_.empty();
}
}

#include <opendaw/model/NumberParsing.h>
#include <opendaw/ui/DjView.h>
#include <charconv>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/DjPanels.h>
#include <opendaw/ui/DjDeckMeter.h>
#include <opendaw/engine/DjWorkspace.h>
#include <cmath>
#include <fstream>

namespace opendaw::ui
{
namespace
{
juce::String clockText(double value)
{const auto seconds=std::max(0.0,value);return juce::String(int(seconds)/60)+":"+juce::String(int(seconds)%60).paddedLeft('0',2)+"."+juce::String(int(seconds*1000)%1000).paddedLeft('0',3);}
juce::String dbText(float value){return value>0.000001f?juce::String(20*std::log10(value),1)+" dBFS":"-inf dBFS";}
class DjWaveform final:public juce::Component
{
public:
    engine::DjDeckStatus state;juce::Colour colour;bool overview{};double zoomSeconds{12};
    std::function<void(double)> onSeek;
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff10151d));const auto area=getLocalBounds().toFloat();g.setColour(juce::Colour(0xff283747));g.drawHorizontalLine(getHeight()/2,0,float(getWidth()));
        if(!state.track){g.setColour(theme::muted);g.drawFittedText(l10n::tr("dj.load_hint"),getLocalBounds().reduced(10),juce::Justification::centred,3);return;}
        const double duration=state.track->duration;
        const double start=overview?0:std::max(0.0,state.positionSeconds-zoomSeconds*.25);
        const double length=overview?duration:zoomSeconds;
        if(state.loop.enabled)
        {
            const auto a=float((state.loop.inSeconds-start)/std::max(.001,length)*getWidth()),b=float((state.loop.outSeconds-start)/std::max(.001,length)*getWidth());
            g.setColour(colour.withAlpha(.15f));g.fillRect(juce::Rectangle<float>(a,0,b-a,float(getHeight())).getIntersection(area));
        }
        if(state.bpm>0)
        {
            const auto beat=60/state.bpm;auto number=std::int64_t(std::ceil((start-state.firstBeatSeconds)/beat));
            const auto stride=std::max(1,int(std::ceil(length/beat/std::max(1,getWidth()/5))));
            for(int lines=0;lines<1024;++lines,number+=stride)
            {
                const auto seconds=state.firstBeatSeconds+number*beat;if(seconds>start+length || seconds>duration)break;if(seconds<0)continue;
                g.setColour(theme::muted.withAlpha(number%4==0?.5f:.22f));g.drawVerticalLine(juce::roundToInt((seconds-start)/length*getWidth()),0,float(getHeight()));
            }
        }
        if(state.peaks && !state.peaks->bins.empty() && duration>0 && length>0)
        {
            g.setColour(colour.withAlpha(.85f));const auto& bins=state.peaks->bins;
            for(int x=0;x<getWidth();++x)
            {
                const auto a=(start+length*x/std::max(1,getWidth()))/duration,b=(start+length*(x+1)/std::max(1,getWidth()))/duration;
                if(a>=1)break;
                const auto first=std::min(bins.size()-1,static_cast<std::size_t>(std::max(0.0,a)*bins.size()));
                const auto end=std::min(bins.size(),std::max(first+1,static_cast<std::size_t>(std::max(0.0,b)*bins.size())));
                float low=0,high=0;for(auto n=first;n<end;++n){low=std::min(low,bins[n].minimum);high=std::max(high,bins[n].maximum);}
                const auto mid=area.getCentreY();g.drawVerticalLine(x,mid-std::min(1.f,high)*area.getHeight()*.45f,mid-std::max(-1.f,low)*area.getHeight()*.45f);
            }
        }
        else {g.setColour(theme::muted);g.drawFittedText(l10n::tr(state.waveformBusy?"dj.waveform_loading":"dj.waveform_waiting"),getLocalBounds().reduced(10),juce::Justification::centred,3);}
        const float x=float((state.positionSeconds-start)/std::max(.001,length)*getWidth());
        for(unsigned n=0;n<state.hotCues.size();++n)
        {
            const auto& cue=state.hotCues[n];if(!cue.set || cue.seconds<start || cue.seconds>start+length)continue;
            const int cx=juce::roundToInt((cue.seconds-start)/length*getWidth());g.setColour(juce::Colour(cue.colour));g.drawVerticalLine(cx,0,float(getHeight()));g.drawText(juce::String(n+1),cx+2,17,22,16,juce::Justification::left);
        }
        g.setColour(juce::Colours::white);g.drawVerticalLine(juce::roundToInt(x),0,float(getHeight()));
        g.setColour(theme::text);g.setFont(juce::FontOptions(11));g.drawText(clockText(start),4,2,90,16,juce::Justification::left);g.drawText(clockText(std::min(duration,start+length)),getWidth()-94,2,90,16,juce::Justification::right);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if(!state.track || !onSeek)return;
        const auto start=overview?0:std::max(0.0,state.positionSeconds-zoomSeconds*.25);
        const auto length=overview?state.track->duration:zoomSeconds;
        onSeek(std::clamp(start+length*e.position.x/std::max(1,getWidth()),0.0,state.track->duration));
    }
};
class DjCueButton final:public l10n::TextButton
{
public:
    std::function<void()> onContext;
    void mouseDown(const juce::MouseEvent& event) override
    {if(event.mods.isPopupMenu()){if(onContext)onContext();}else l10n::TextButton::mouseDown(event);}
};
}
class DjView::Splitter final:public juce::Component
{
public:
    bool horizontal{};std::function<void(int)> moved;int origin{};
    Splitter(){setWantsKeyboardFocus(true);setTitle(l10n::tr("dj4.resize"));}
    void paint(juce::Graphics& g) override{g.fillAll(hasKeyboardFocus(true)?theme::accent:theme::panel);g.setColour(theme::muted);auto a=getLocalBounds().reduced(horizontal?30:2,horizontal?2:30);g.fillRect(a);}
    void mouseDown(const juce::MouseEvent& e) override{origin=horizontal?e.getScreenY():e.getScreenX();grabKeyboardFocus();}
    void mouseDrag(const juce::MouseEvent& e) override{const int position=horizontal?e.getScreenY():e.getScreenX();if(moved)moved(position-origin);origin=position;}
    bool keyPressed(const juce::KeyPress& key) override{int delta=(key==juce::KeyPress::leftKey || key==juce::KeyPress::upKey)?-12:(key==juce::KeyPress::rightKey || key==juce::KeyPress::downKey)?12:0;if(!delta)return false;if(moved)moved(delta);return true;}
};
class DjView::Deck final:public juce::Component
{
public:
    Deck(engine::DjEngine& engine,unsigned index):engine_(engine),index_(index)
    {
        addAndMakeVisible(metadata_);addAndMakeVisible(jumpBack_);addAndMakeVisible(jumpForward_);
        jumpBack_.onClick=[this]{beatjump(-4);};jumpForward_.onClick=[this]{beatjump(4);};
        channelLabel_.setText(l10n::tr("dj.deck",{{"deck",index?"B":"A"}}),juce::dontSendNotification);
        filterLabel_.setText(l10n::tr("dj.filter"),juce::dontSendNotification);filter_.setTitle(l10n::tr("dj.filter"));filter_.setRange(0,1,.001);filter_.setTextBoxStyle(juce::Slider::TextBoxRight,false,58,22);
        filter_.setTooltip(l10n::tr("dj4.filter_slot"));filter_.onValueChange=[this]{if(updating_)return;const auto fx=engine_.effects().status();for(const auto& slot:fx.decks[index_])if(slot.slot.kind==engine::DjEffectKind::filter && slot.available){outcome(engine_.setEffectParameter(index_,slot.slot.id,"cutoff",filter_.getValue()));break;}};
        addAndMakeVisible(prelisten_);addAndMakeVisible(effects_);prelisten_.onClick=[this]{outcome(engine_.setHeadphoneCue(index_,prelisten_.getToggleState()));};effects_.onClick=[this]{if(onEffects)onEffects(index_);};
        title_.setText(l10n::tr("dj.deck",{{"deck",index?"B":"A"}}),juce::dontSendNotification);
        title_.setFont(juce::FontOptions(23).withStyle("Bold"));title_.setColour(juce::Label::textColourId,index?juce::Colour(0xffcc96ff):theme::accent);
        for(auto* c:std::initializer_list<juce::Component*>{&title_,&track_,&position_,&load_,&play_,&pause_,&cue_,&gain_,&volume_,&gainLabel_,&volumeLabel_,&meter_,&stereoMeter_,&overview_,&running_,&zoom_,&zoomLabel_,&error_})addAndMakeVisible(c);
        stereoMeter_.onReset=[this]{engine_.resetDeckMeters(index_);};
        for(auto* c:std::initializer_list<juce::Component*>{&bpmLabel_,&bpm_,&analyze_,&halfBpm_,&doubleBpm_,&sync_,&analysis_,&tempoLabel_,&tempo_,&tempoMode_,&grid_,&gridLeft_,&gridHere_,&gridRight_,&hotLabel_,&loopLabel_,&loopLength_,&quantize_,&loopIn_,&loopOut_,&loopOn_,&loopHalf_,&loopDouble_,&loopExit_})addAndMakeVisible(c);
        overview_.overview=true;overview_.colour=running_.colour=index?juce::Colour(0xffcc96ff):theme::accent;
        overview_.setTitle(l10n::tr("dj.overview"));running_.setTitle(l10n::tr("dj.running_waveform"));
        overview_.onSeek=running_.onSeek=[this](double seconds){engine_.seek(index_,seconds);};
        load_.onClick=[this]
        {
            chooser_=std::make_unique<juce::FileChooser>(l10n::tr("dj.load_dialog",{{"deck",index_?"B":"A"}}),juce::File{},"*.wav;*.flac;*.mp3");
            juce::Component::SafePointer<Deck> safe(this);
            chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser){if(safe && chooser.getResult().existsAsFile()){const auto path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());if(safe->engine_.status().decks[safe->index_].phase==engine::DjDeckPhase::failed)safe->engine_.relink(safe->index_,path);else safe->engine_.load(safe->index_,path,true);}});
        };
        play_.onClick=[this]{engine_.play(index_,true);};pause_.onClick=[this]{engine_.play(index_,false);};cue_.onClick=[this]{engine_.cue(index_);};
        bpmLabel_.setText("BPM",juce::dontSendNotification);bpm_.setTitle(l10n::tr("dj.manual_bpm"));bpm_.setTextToShowWhenEmpty("--",theme::muted);
        bpm_.setSelectAllWhenFocused(true);bpm_.setInputRestrictions(16,"0123456789.,");
        bpm_.onReturnKey=[this]{const auto text=bpm_.getText().replaceCharacter(',','.').toStdString();double value{};outcome(model::parseNumber(text,value) && engine_.setBpm(index_,value));};
        analyze_.onClick=[this]{outcome(engine_.analyzeBpm(index_));};
        halfBpm_.onClick=[this]{const auto s=engine_.status().decks[index_];outcome(engine_.setBpm(index_,s.bpm*.5));};
        doubleBpm_.onClick=[this]{const auto s=engine_.status().decks[index_];outcome(engine_.setBpm(index_,s.bpm*2));};
        halfBpm_.setTooltip(l10n::tr("dj.half_bpm"));doubleBpm_.setTooltip(l10n::tr("dj.double_bpm"));
        sync_.onClick=[this]{const auto s=engine_.status();outcome(engine_.setSync(index_,s.tempoMaster,sync_.getToggleState()));};sync_.setTooltip(l10n::tr("dj.sync_hint"));
        tempoLabel_.setText(l10n::tr("dj.tempo"),juce::dontSendNotification);tempo_.setTitle(l10n::tr("dj.tempo"));tempo_.setSliderStyle(juce::Slider::LinearHorizontal);tempo_.setTextBoxStyle(juce::Slider::TextBoxRight,false,62,24);tempo_.setRange(-50,100,.01);tempo_.setTextValueSuffix(" %");
        tempo_.onValueChange=[this]{if(!updating_)outcome(engine_.setSpeed(index_,1+tempo_.getValue()/100));};
        tempoMode_.addItem(l10n::tr("dj.varispeed"),1);tempoMode_.addItem(l10n::tr("dj.preserve_pitch"),2);tempoMode_.setTitle(l10n::tr("dj.tempo_mode"));tempoMode_.setTooltip(l10n::tr("dj.tempo_mode_hint"));tempoMode_.setSelectedId(1,juce::dontSendNotification);
        tempoMode_.onChange=[this]{if(!updating_)outcome(engine_.setTempoMode(index_,tempoMode_.getSelectedId()==2?engine::DjTempoMode::preservePitch:engine::DjTempoMode::varispeed));};
        gridLeft_.setTooltip(l10n::tr("dj.grid_earlier"));gridRight_.setTooltip(l10n::tr("dj.grid_later"));gridHere_.setTooltip(l10n::tr("dj.first_beat_here"));
        gridLeft_.onClick=[this]{const auto s=engine_.status().decks[index_];outcome(engine_.setFirstBeat(index_,s.firstBeatSeconds-.01));};
        gridRight_.onClick=[this]{const auto s=engine_.status().decks[index_];outcome(engine_.setFirstBeat(index_,s.firstBeatSeconds+.01));};
        gridHere_.onClick=[this]{outcome(engine_.setFirstBeat(index_,engine_.status().decks[index_].positionSeconds));};
        hotLabel_.setText(l10n::tr("dj.hot_cues"),juce::dontSendNotification);
        for(unsigned n=0;n<8;++n)
        {
            addAndMakeVisible(hot_[n]);hot_[n].setButtonText(juce::String(n+1));hot_[n].setTitle(l10n::tr("dj.hot_cue",{{"slot",juce::String(n+1)}}));
            hot_[n].onClick=[this,n]{const auto s=engine_.status().decks[index_];outcome(s.hotCues[n].set?(engine_.routing().deviceReady && engine_.triggerHotCue(index_,n)):engine_.setHotCue(index_,n,s.positionSeconds,{},running_.colour.getARGB()));};
            hot_[n].onContext=[this,n]{cueMenu(n);};
        }
        loopLabel_.setText(l10n::tr("dj.loop_beats"),juce::dontSendNotification);loopLength_.setTitle(l10n::tr("dj.loop_beats"));loopLength_.addItemList({"1/4","1/2","1","2","4","8","16","32"},1);
        loopLength_.onChange=[this]{if(!updating_){const int id=loopLength_.getSelectedId();constexpr std::array<double,8> beats{.25,.5,1,2,4,8,16,32};if(id>=1 && id<=8)outcome(engine_.setLoopBeats(index_,beats[std::size_t(id-1)]));}};
        quantize_.setToggleState(true,juce::dontSendNotification);quantize_.onClick=[this]{outcome(engine_.setQuantize(index_,quantize_.getToggleState()));};
        loopIn_.onClick=[this]{outcome(engine_.setLoopIn(index_,engine_.status().decks[index_].positionSeconds));};loopIn_.setTooltip(l10n::tr("dj.loop_in_hint"));
        loopOut_.onClick=[this]{outcome(engine_.setLoopOut(index_,engine_.status().decks[index_].positionSeconds));};loopOut_.setTooltip(l10n::tr("dj.loop_out_hint"));
        loopOn_.onClick=[this]{outcome(engine_.setLoopEnabled(index_,loopOn_.getToggleState()));};loopHalf_.onClick=[this]{outcome(engine_.scaleLoop(index_,.5));};loopDouble_.onClick=[this]{outcome(engine_.scaleLoop(index_,2));};loopExit_.onClick=[this]{outcome(engine_.setLoopEnabled(index_,false));};
        gainLabel_.setText(l10n::tr("dj.gain"),juce::dontSendNotification);volumeLabel_.setText(l10n::tr("automation.volume"),juce::dontSendNotification);zoomLabel_.setText(l10n::tr("dj.zoom"),juce::dontSendNotification);
        for(auto* slider:{&gain_,&volume_,&zoom_}){slider->setSliderStyle(juce::Slider::LinearHorizontal);slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);}
        gain_.setRange(-60,12,.1);gain_.setValue(0,juce::dontSendNotification);gain_.setTextValueSuffix(" dB");gain_.setTitle(l10n::tr("dj.gain"));
        volume_.setRange(0,1,.001);volume_.setValue(1,juce::dontSendNotification);volume_.setTitle(l10n::tr("automation.volume"));
        zoom_.setRange(2,60,1);zoom_.setValue(12,juce::dontSendNotification);zoom_.setTextValueSuffix(" s");zoom_.setTitle(l10n::tr("dj.zoom"));
        gain_.onValueChange=[this]{if(!updating_)engine_.setGain(index_,std::pow(10,gain_.getValue()/20));};
        volume_.onValueChange=[this]{if(!updating_)engine_.setVolume(index_,volume_.getValue());};zoom_.onValueChange=[this]{running_.zoomSeconds=zoom_.getValue();running_.repaint();};
        const std::array<const char*,3> keys{"dj.low","dj.mid","dj.high"};
        for(unsigned i=0;i<3;++i)
        {
            addAndMakeVisible(eq_[i]);addAndMakeVisible(eqLabel_[i]);addAndMakeVisible(kill_[i]);
            eqLabel_[i].setText(l10n::tr(keys[i]),juce::dontSendNotification);eq_[i].setTitle(l10n::tr(keys[i]));
            eq_[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);eq_[i].setTextBoxStyle(juce::Slider::TextBoxBelow,false,65,22);eq_[i].setRange(-60,12,.1);eq_[i].setValue(0,juce::dontSendNotification);eq_[i].setTextValueSuffix(" dB");
            kill_[i].setButtonText(l10n::tr("dj.kill"));kill_[i].onClick=[this,i]{engine_.setEq(index_,i,kill_[i].getToggleState()?0:std::pow(10,eq_[i].getValue()/20));};
            eq_[i].onValueChange=[this,i]{if(!updating_)engine_.setEq(index_,i,kill_[i].getToggleState()?0:std::pow(10,eq_[i].getValue()/20));};
        }
    }
    void refresh(const engine::DjDeckStatus& state,unsigned tempoMaster)
    {
        const juce::ScopedValueSetter<bool> update(updating_,true);
        stereoMeter_.update(state.meters);
        track_.setText(state.track?juce::String::fromUTF8(state.track->title.c_str())+(state.track->artist.empty()?juce::String{}:juce::String(u8" · ")+juce::String::fromUTF8(state.track->artist.c_str())):state.sourcePath.empty()?juce::String(l10n::tr("dj.no_track")):juce::String(state.sourcePath.filename().c_str()),juce::dontSendNotification);track_.setTooltip(track_.getText());
        metadata_.setText((state.track?juce::String::fromUTF8(state.track->album.c_str())+"  "+juce::String::fromUTF8(state.track->key.c_str()):juce::String{})+"  "+juce::String(l10n::tr(state.playing?"dj4.running":state.ended?"dj4.track_ended":state.phase==engine::DjDeckPhase::ready?"dj.pause":state.phase==engine::DjDeckPhase::loading?"dj.loading":"dj.no_track")),juce::dontSendNotification);
        bool filterAvailable=false;const auto fx=engine_.effects().status();for(const auto& slot:fx.decks[index_])if(slot.slot.kind==engine::DjEffectKind::filter && slot.available){for(const auto& parameter:slot.parameters)if(parameter.id=="cutoff"){filter_.setValue(parameter.value,juce::dontSendNotification);filterAvailable=true;}break;}filter_.setEnabled(filterAvailable);
        position_.setText(clockText(state.positionSeconds)+" / "+clockText(state.track?state.track->duration:0)+"  -"+clockText(state.track?state.track->duration-state.positionSeconds:0),juce::dontSendNotification);
        const auto all=engine_.status();prelisten_.setEnabled(all.routing.cueAvailable);prelisten_.setToggleState(all.headphoneCue[index_],juce::dontSendNotification);play_.setEnabled(state.phase==engine::DjDeckPhase::ready && all.routing.deviceReady && engine_.effects().ready());pause_.setEnabled(state.phase==engine::DjDeckPhase::ready);cue_.setEnabled(pause_.isEnabled());
        overview_.state=running_.state=state;overview_.repaint();running_.repaint();
        gain_.setValue(state.gain>0?20*std::log10(state.gain):-60,juce::dontSendNotification);volume_.setValue(state.volume,juce::dontSendNotification);
        for(unsigned b=0;b<3;++b){kill_[b].setToggleState(state.eq[b]==0,juce::dontSendNotification);if(state.eq[b]>0)eq_[b].setValue(20*std::log10(state.eq[b]),juce::dontSendNotification);}
        meter_.setText(dbText(std::max(state.peakLeft,state.peakRight)),juce::dontSendNotification);
        if(!bpm_.hasKeyboardFocus(true))bpm_.setText(state.bpm>0?juce::String(state.bpm,2):juce::String{},false);
        tempo_.setRange(state.tempoMode==engine::DjTempoMode::preservePitch?-25:-50,state.tempoMode==engine::DjTempoMode::preservePitch?50:100,.01);tempo_.setValue((state.speed-1)*100,juce::dontSendNotification);tempoMode_.setSelectedId(state.tempoMode==engine::DjTempoMode::preservePitch?2:1,juce::dontSendNotification);
        sync_.setEnabled(state.bpm>0 && tempoMaster!=index_);sync_.setButtonText(l10n::tr(tempoMaster==index_?"dj.tempo_master":"dj.sync"));sync_.setToggleState(state.syncMaster>=0,juce::dontSendNotification);
        if(state.manualBpm)analysis_.setText(l10n::tr("dj.bpm_manual"),juce::dontSendNotification);
        else if(state.analysis && state.analysis->bpm>0)analysis_.setText(l10n::tr(state.analysis->uncertain?"dj.analysis_uncertain":"dj.analysis_estimate",{{"bpm",juce::String(state.analysis->bpm,2)},{"score",juce::String(int(std::lround(state.analysis->confidence*100)))}}),juce::dontSendNotification);
        else analysis_.setText(l10n::tr(state.waveformBusy?"dj.analyzing":"dj.no_bpm"),juce::dontSendNotification);
        analysis_.setTooltip(state.analysis?juce::String(l10n::tr("dj.bpm_candidates",{{"values",juce::String(state.analysis->candidates[0],2)+" / "+juce::String(state.analysis->candidates[1],2)+" / "+juce::String(state.analysis->candidates[2],2)}})):juce::String{});
        grid_.setText(l10n::tr("dj.grid_origin",{{"seconds",juce::String(state.firstBeatSeconds,3)}}),juce::dontSendNotification);
        for(unsigned n=0;n<8;++n){const auto& c=state.hotCues[n];hot_[n].setColour(juce::TextButton::buttonColourId,c.set?juce::Colour(c.colour).darker(.65f):juce::Colour(0xff292e38));hot_[n].setTooltip(c.set?juce::String::fromUTF8(c.name.c_str())+"  "+clockText(c.seconds)+"\n"+juce::String(l10n::tr("dj.cue_menu_hint")):juce::String(l10n::tr("dj.cue_empty_hint")));}
        quantize_.setToggleState(state.quantize,juce::dontSendNotification);loopOn_.setToggleState(state.loop.enabled,juce::dontSendNotification);loopLength_.setEnabled(state.bpm>0);
        const double beats=(state.loop.outSeconds-state.loop.inSeconds)*state.bpm/60;
        constexpr std::array<double,8> lengths{.25,.5,1,2,4,8,16,32};int lengthId=0;
        for(unsigned n=0;n<lengths.size();++n)if(std::abs(beats-lengths[n])<.002)lengthId=int(n+1);
        loopLength_.setSelectedId(lengthId,juce::dontSendNotification);if(!lengthId && beats>0)loopLength_.setText(juce::String(beats,3),juce::dontSendNotification);
        error_.setText(state.phase==engine::DjDeckPhase::failed?l10n::tr("dj.load_failed"):state.phase==engine::DjDeckPhase::loading?l10n::tr("dj.loading"):localError_.isNotEmpty()?l10n::tr(localError_):state.preparing?l10n::tr("dj.preparing_audio"):state.syncAcquiring?l10n::tr("dj.sync_acquiring"):state.error=="dj_sync_tempo_limit"?l10n::tr("dj.tempo_limits"):state.underruns?l10n::tr("dj.underrun"):l10n::Text{},juce::dontSendNotification);
    }
    void mountMixer(juce::Component& channel)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&channelLabel_,&filterLabel_,&filter_,&gainLabel_,&gain_,&volumeLabel_,&volume_,&meter_,&prelisten_,&effects_})channel.addAndMakeVisible(c);
        for(unsigned n=0;n<3;++n){channel.addAndMakeVisible(eq_[n]);channel.addAndMakeVisible(eqLabel_[n]);channel.addAndMakeVisible(kill_[n]);}
        volume_.setSliderStyle(juce::Slider::LinearVertical);volume_.setTextBoxStyle(juce::Slider::TextBoxBelow,false,65,22);
    }
    void layoutMixer(juce::Rectangle<int> a)
    {
        channelLabel_.setBounds(a.removeFromTop(24));auto row=a.removeFromTop(24);gainLabel_.setBounds(row);gain_.setBounds(a.removeFromTop(34));
        for(int n=2;n>=0;--n){eqLabel_[unsigned(n)].setBounds(a.removeFromTop(20));eq_[unsigned(n)].setBounds(a.removeFromTop(64));kill_[unsigned(n)].setBounds(a.removeFromTop(24));}
        filterLabel_.setBounds(a.removeFromTop(20));filter_.setBounds(a.removeFromTop(30));effects_.setBounds(a.removeFromTop(32).reduced(2));
    }
    void mountFader(juce::Component& channel)
    {for(auto* c:std::initializer_list<juce::Component*>{&volumeLabel_,&volume_,&meter_,&prelisten_})channel.addAndMakeVisible(c);}
    void layoutFader(juce::Rectangle<int> a)
    {
        volumeLabel_.setBounds(a.removeFromTop(20));prelisten_.setBounds(a.removeFromBottom(24));meter_.setBounds(a.removeFromBottom(20));volume_.setBounds(a);
    }
    bool controlsFit() const
    {
        for(auto* child:getChildren())if(child->isVisible() && (child->getBounds().isEmpty() || !getLocalBounds().contains(child->getBounds())))return false;
        return true;
    }
    void paint(juce::Graphics& g) override {g.setColour(theme::panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),7);}
    void resized() override
    {
        auto a=getLocalBounds().reduced(12);auto row=a.removeFromTop(38);title_.setBounds(row.removeFromLeft(150));load_.setBounds(row.reduced(2));
        track_.setBounds(a.removeFromTop(28));metadata_.setBounds(a.removeFromTop(24));stereoMeter_.setBounds(a.removeFromTop(68));a.removeFromTop(4);overview_.setBounds(a.removeFromTop(48));a.removeFromTop(6);running_.setBounds(a.removeFromTop(100));
        position_.setBounds(a.removeFromTop(30));
        row=a.removeFromTop(34);play_.setBounds(row.removeFromLeft(row.getWidth()/3).reduced(2));pause_.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(2));cue_.setBounds(row.reduced(2));
        row=a.removeFromTop(32);bpmLabel_.setBounds(row.removeFromLeft(36));bpm_.setBounds(row.removeFromLeft(65).reduced(2));analyze_.setBounds(row.removeFromLeft(92).reduced(2));halfBpm_.setBounds(row.removeFromLeft(36).reduced(2));doubleBpm_.setBounds(row.removeFromLeft(36).reduced(2));sync_.setBounds(row.reduced(2));
        analysis_.setBounds(a.removeFromTop(30));
        row=a.removeFromTop(34);tempoLabel_.setBounds(row.removeFromLeft(66));tempoMode_.setBounds(row.removeFromRight(155).reduced(2));tempo_.setBounds(row);
        row=a.removeFromTop(32);grid_.setBounds(row.removeFromLeft(std::max(100,row.getWidth()-208)));gridLeft_.setBounds(row.removeFromLeft(64).reduced(2));gridHere_.setBounds(row.removeFromLeft(80).reduced(2));gridRight_.setBounds(row.reduced(2));
        row=a.removeFromTop(32);zoomLabel_.setBounds(row.removeFromLeft(92));zoom_.setBounds(row);
        hotLabel_.setBounds(a.removeFromTop(22));row=a.removeFromTop(32);for(unsigned n=0;n<8;++n)hot_[n].setBounds(row.removeFromLeft(row.getWidth()/int(8-n)).reduced(2));
        row=a.removeFromTop(32);loopLabel_.setBounds(row.removeFromLeft(110));loopLength_.setBounds(row.removeFromLeft(80).reduced(2));quantize_.setBounds(row.reduced(2));
        row=a.removeFromTop(34);for(auto* c:std::initializer_list<juce::Component*>{&loopIn_,&loopOut_,&loopOn_,&loopHalf_,&loopDouble_,&loopExit_}){const auto width=a.getWidth()/6;c->setBounds(row.removeFromLeft(width).reduced(2));}
        row=a.removeFromTop(30);jumpBack_.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(2));jumpForward_.setBounds(row.reduced(2));error_.setBounds(a.removeFromTop(40));
    }
    std::function<void(unsigned)> onEffects;
private:
    engine::DjEngine& engine_;unsigned index_;bool updating_{};
    l10n::Label metadata_,channelLabel_,filterLabel_;l10n::Slider filter_;
    l10n::TextButton jumpBack_{l10n::tr("dj4.jump_back")},jumpForward_{l10n::tr("dj4.jump_forward")};
    void beatjump(int beats){const auto d=engine_.status().decks[index_];if(d.track && d.bpm>0)outcome(engine_.seek(index_,std::clamp(d.positionSeconds+beats*60/d.bpm,0.,d.track->duration)));}
    juce::String localError_;
    void outcome(bool ok){localError_=ok?juce::String{}:juce::String("dj.invalid_parameter");}
    void cueMenu(unsigned);
    l10n::Label title_,track_,position_,gainLabel_,volumeLabel_,zoomLabel_,meter_,error_;
    DjDeckMeter stereoMeter_;
    l10n::TextButton load_{l10n::tr("dj.load")},play_{l10n::tr("transport.play")},pause_{l10n::tr("dj.pause")},cue_{l10n::tr("dj.cue")},effects_{l10n::tr("dj.fx")};
    l10n::ToggleButton prelisten_{l10n::tr("dj.prelisten")};
    l10n::Slider gain_,volume_,zoom_;
    std::array<l10n::Slider,3> eq_;
    std::array<l10n::Label,3> eqLabel_;
    std::array<l10n::ToggleButton,3> kill_;
    l10n::Label bpmLabel_,analysis_,tempoLabel_,grid_,hotLabel_,loopLabel_;
    l10n::TextEditor bpm_;
    l10n::TextButton analyze_{l10n::tr("dj.analyze")},halfBpm_{"/2"},doubleBpm_{"x2"},gridLeft_{"-10 ms"},gridHere_{l10n::tr("dj.grid_here")},gridRight_{"+10 ms"};
    l10n::ToggleButton sync_{l10n::tr("dj.sync")},quantize_{l10n::tr("dj.quantize")},loopOn_{l10n::tr("dj.loop")};
    l10n::Slider tempo_;
    l10n::ComboBox tempoMode_,loopLength_;
    std::array<DjCueButton,8> hot_;
    l10n::TextButton loopIn_{l10n::tr("dj.loop_in")},loopOut_{l10n::tr("dj.loop_out")},loopHalf_{"/2"},loopDouble_{"x2"},loopExit_{l10n::tr("dj.loop_exit")};
    DjWaveform overview_,running_;
    std::unique_ptr<juce::FileChooser> chooser_;
};
void DjView::Deck::cueMenu(unsigned slot)
{
    const auto state=engine_.status().decks[index_];const auto generation=state.generation;
    juce::PopupMenu menu;menu.addItem(1,l10n::tr("dj.cue_set_here"));menu.addItem(2,l10n::tr("common.delete"),state.hotCues[slot].set);menu.addItem(3,l10n::tr("common.rename"),state.hotCues[slot].set);
    static constexpr std::array<std::uint32_t,8> palette{0xff4ed6bf,0xffcc96ff,0xffffb45e,0xffe7cf56,0xffef6978,0xff87c56a,0xff76a5ff,0xffdce5ef};
    juce::PopupMenu colours;for(unsigned n=0;n<palette.size();++n)colours.addColouredItem(int(100+n),juce::String(l10n::tr("dj.colour"))+" "+juce::String(n+1),juce::Colour(palette[n]));menu.addSubMenu(l10n::tr("dj.colour"),colours,state.hotCues[slot].set);
    juce::Component::SafePointer<Deck> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&hot_[slot]),[safe,slot,generation](int choice)
    {
        if(!safe || !choice)return;
        const auto current=safe->engine_.status().decks[safe->index_];if(current.generation!=generation){safe->localError_="dj.state_changed";return;}
        if(choice==1)safe->outcome(safe->engine_.setHotCue(safe->index_,slot,current.positionSeconds,{},safe->running_.colour.getARGB()));
        else if(choice==2)safe->outcome(safe->engine_.clearHotCue(safe->index_,slot));
        else if(choice>=100 && choice<108)safe->outcome(safe->engine_.colourHotCue(safe->index_,slot,palette[std::size_t(choice-100)]));
        else if(choice==3)
        {
            auto* dialog=new juce::AlertWindow(l10n::tr("dj.rename_cue"),{},juce::MessageBoxIconType::NoIcon);
            dialog->addTextEditor("cue_name",juce::String::fromUTF8(current.hotCues[slot].name.c_str()),l10n::tr("common.name"));dialog->addButton(l10n::tr("common.apply"),1);dialog->addButton(l10n::tr("common.cancel"),0);
            if(auto* editor=dialog->getTextEditor("cue_name")){editor->setTitle(l10n::tr("common.name"));editor->setSelectAllWhenFocused(true);}
            juce::Component::SafePointer<juce::AlertWindow> prompt(dialog);
            dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,prompt,slot,generation](int result)
            {
                if(result!=1 || !safe || !prompt)return;
                if(safe->engine_.status().decks[safe->index_].generation!=generation){safe->localError_="dj.state_changed";return;}
                safe->outcome(safe->engine_.renameHotCue(safe->index_,slot,prompt->getTextEditorContents("cue_name").toStdString()));
            }),true);
        }
    });
}
DjView::DjView(engine::DjEngine& engine,control::CommandService* commands,std::filesystem::path preference):layoutPreference_(std::move(preference)),engine_(engine),commands_(commands),workspace_(commands?&commands->djWorkspace():nullptr)
{
    for(auto* c:std::initializer_list<juce::Component*>{&open_,&save_,&library_,&settings_,&record_,&stopRecord_,&export_,&routing_,&phones_,&phonesLabel_})addAndMakeVisible(c);
    open_.onClick=[this]{chooseSession(false);};save_.onClick=[this]{chooseSession(true);};library_.onClick=[this]{showPanel(0);};routing_.onClick=[this]{showPanel(1);};settings_.onClick=[this]{if(onAudioSettings)onAudioSettings();};record_.onClick=[this]{chooseRecording();};stopRecord_.onClick=[this]{engine_.stopRecording();};export_.onClick=[this]{chooseExport();};phonesLabel_.setText(l10n::tr("dj.phones"),juce::dontSendNotification);phones_.setTitle(l10n::tr("dj.phones"));phones_.setRange(0,1.5,.001);phones_.setSliderStyle(juce::Slider::LinearHorizontal);phones_.setTextBoxStyle(juce::Slider::TextBoxRight,false,60,24);phones_.onValueChange=[this]{if(!updating_)engine_.setHeadphoneVolume(phones_.getValue());};
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);
    for(auto* c:std::initializer_list<juce::Component*>{&title_,&crossLabel_,&masterLabel_,&meter_,&hint_,&daw_,&cross_,&master_,&curve_,&tempoMasterLabel_,&tempoMaster_})addAndMakeVisible(c);
    for(unsigned i=0;i<2;++i){decks_[i]=std::make_unique<Deck>(engine_,i);decks_[i]->onEffects=[this](unsigned deck){showPanel(2,deck);};content_.addAndMakeVisible(*decks_[i]);}
    title_.setText(l10n::tr("dj.mode"),juce::dontSendNotification);title_.setFont(juce::FontOptions(26).withStyle("Bold"));
    crossLabel_.setText(l10n::tr("dj.crossfader"),juce::dontSendNotification);masterLabel_.setText(l10n::tr("dj.master"),juce::dontSendNotification);hint_.setText(l10n::tr("dj.transport_hint"),juce::dontSendNotification);
    daw_.onClick=[this]{if(onDaw)onDaw();};daw_.setTooltip(l10n::tr("dj.return_daw"));
    for(auto* s:{&cross_,&master_}){s->setSliderStyle(juce::Slider::LinearHorizontal);s->setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);}
    cross_.setRange(0,1,.001);cross_.setValue(.5,juce::dontSendNotification);cross_.setTitle(l10n::tr("dj.crossfader"));cross_.onValueChange=[this]{if(!updating_)engine_.setCrossfader(cross_.getValue());};
    master_.setRange(0,1.5,.001);master_.setValue(.8,juce::dontSendNotification);master_.setTitle(l10n::tr("dj.master"));master_.onValueChange=[this]{if(!updating_)engine_.setMasterVolume(master_.getValue());};
    curve_.addItem(l10n::tr("dj.linear"),1);curve_.addItem(l10n::tr("dj.equal_power"),2);curve_.setSelectedId(2,juce::dontSendNotification);curve_.setTitle(l10n::tr("dj.curve"));curve_.onChange=[this]{if(!updating_)engine_.setCurve(curve_.getSelectedId()==1?engine::DjCurve::linear:engine::DjCurve::equalPower);};
    tempoMasterLabel_.setText(l10n::tr("dj.tempo_master"),juce::dontSendNotification);tempoMaster_.addItem(l10n::tr("dj.deck",{{"deck","A"}}),1);tempoMaster_.addItem(l10n::tr("dj.deck",{{"deck","B"}}),2);tempoMaster_.setSelectedId(1,juce::dontSendNotification);tempoMaster_.setTitle(l10n::tr("dj.tempo_master"));tempoMaster_.onChange=[this]{if(!updating_){if(!engine_.setTempoMaster(unsigned(tempoMaster_.getSelectedId()-1)))hint_.setText(l10n::tr("dj.tempo_limits"),juce::dontSendNotification);else hint_.setText(l10n::tr("dj.transport_hint"),juce::dontSendNotification);}};
    for(auto* c:std::initializer_list<juce::Component*>{&layout_,&keyboard_,&masterBpm_,&nowNext_})content_.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&open_,&save_,&library_,&settings_,&record_,&stopRecord_,&export_,&routing_,&phones_,&phonesLabel_,&title_,&hint_,&daw_,&tempoMasterLabel_,&tempoMaster_})content_.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&crossLabel_,&masterLabel_,&meter_,&cross_,&master_,&curve_})mixerPanel_.addAndMakeVisible(c);
    content_.addAndMakeVisible(mixerPanel_);mixerPanel_.addAndMakeVisible(mixerViewport_);mixerViewport_.setViewedComponent(&mixer_,false);
    for(unsigned n=0;n<2;++n){mixer_.addAndMakeVisible(channels_[n]);decks_[n]->mountMixer(channels_[n]);mixerPanel_.addAndMakeVisible(channelFaders_[n]);decks_[n]->mountFader(channelFaders_[n]);content_.addAndMakeVisible(deckViewport_[n]);deckViewport_[n].setViewedComponent(decks_[n].get(),false);}
    if(commands_){automixPanel_.reset(createDjAutomixPanel(*commands_));content_.addAndMakeVisible(*automixPanel_);browser_.reset(createDjLibraryPanel(*commands_));content_.addAndMakeVisible(*browser_);}
    for(unsigned n=0;n<3;++n){splitters_[n]=std::make_unique<Splitter>();content_.addAndMakeVisible(*splitters_[n]);}
    splitters_[0]->horizontal=true;
    splitters_[0]->moved=[this](int delta){setLayoutSplits(browserRatio_-double(delta)/std::max(1,content_.getHeight()-164),leftRatio_,mixerRatio_);};
    splitters_[1]->moved=[this](int delta){const double change=double(delta)/std::max(1,content_.getWidth());setLayoutSplits(browserRatio_,leftRatio_+change,mixerRatio_-change);};
    splitters_[2]->moved=[this](int delta){setLayoutSplits(browserRatio_,leftRatio_,mixerRatio_+double(delta)/std::max(1,content_.getWidth()));};
    layout_.setTitle(l10n::tr("dj4.layout"));layout_.addItem(l10n::tr("dj4.performance"),1);layout_.addItem(l10n::tr("dj4.library"),2);layout_.addItem(l10n::tr("dj4.mix"),3);
    layout_.onChange=[this]{if(!updating_)setLayoutMode(unsigned(layout_.getSelectedId()-1));};
    keyboard_.onClick=[this]{if(onKeyboard)onKeyboard();};
    loadLayout();layout_.setSelectedId(int(layoutMode_+1),juce::dontSendNotification);
    setSize(1280,900);startTimerHz(30);timerCallback();
}
DjView::~DjView(){stopTimer();saveLayout();for(auto& v:deckViewport_)v.setViewedComponent(nullptr,false);mixerViewport_.setViewedComponent(nullptr,false);for(auto& window:windows_)if(window)delete window.getComponent();viewport_.setViewedComponent(nullptr,false);}
void DjView::paint(juce::Graphics& g){g.fillAll(theme::background);}
void DjView::timerCallback()
{
    const juce::ScopedValueSetter<bool> update(updating_,true);const auto state=engine_.status();
    for(unsigned i=0;i<2;++i)decks_[i]->refresh(state.decks[i],state.tempoMaster);
    tempoMaster_.setSelectedId(int(state.tempoMaster+1),juce::dontSendNotification);
    cross_.setValue(state.crossfader,juce::dontSendNotification);master_.setValue(state.masterVolume,juce::dontSendNotification);curve_.setSelectedId(state.curve==engine::DjCurve::linear?1:2,juce::dontSendNotification);
    const auto peak=std::max(state.peakLeft,state.peakRight);meter_.setText(dbText(peak)+"  "+juce::String(l10n::tr(peak>=1?"dj4.clipping":"dj4.headroom")),juce::dontSendNotification);meter_.setColour(juce::Label::textColourId,peak>=1?juce::Colours::red:theme::text);if(state.fade.headroom)meter_.setText(dbText(peak)+"  "+juce::String(l10n::tr("dj4.automix_headroom")),juce::dontSendNotification);
    const auto& masterDeck=state.decks[state.tempoMaster];masterBpm_.setText(masterDeck.bpm>0?juce::String(masterDeck.bpm*masterDeck.speed,2)+" BPM":"-- BPM",juce::dontSendNotification);
    phones_.setValue(state.headphoneVolume,juce::dontSendNotification);phones_.setEnabled(state.routing.cueAvailable);
    const bool recording=state.recording.phase!=engine::RecordingPhase::idle && state.recording.phase!=engine::RecordingPhase::complete;
    stopRecord_.setEnabled(recording);record_.setEnabled(!recording && state.routing.deviceReady && engine_.effects().ready());export_.setEnabled(workspace_ && state.recording.phase==engine::RecordingPhase::complete && state.recording.writtenFrames>0 && !recording);
    open_.setEnabled(workspace_ && !recording);save_.setEnabled(workspace_ && !recording);library_.setEnabled(workspace_);routing_.setEnabled(commands_);
    if(state.recording.error!=engine::RecordingError::none){hint_.setText(l10n::tr("dj.record_failed"),juce::dontSendNotification);return;}
    if(workspace_)
    {
        const auto job=workspace_->status();const bool busy=job.phase==engine::DjJobPhase::running;open_.setEnabled(open_.isEnabled() && !busy);save_.setEnabled(save_.isEnabled() && !busy);export_.setEnabled(export_.isEnabled() && !busy);title_.setText(l10n::tr("dj.mode")+(job.dirty?" *":""),juce::dontSendNotification);nowNext_.setText(job.sessionPath.empty()?l10n::Text{}:l10n::Text(juce::String(job.sessionPath.stem().c_str())),juce::dontSendNotification);
        if(busy){hint_.setText(l10n::tr("dj.job_running",{{"percent",juce::String(int(job.progress*100))}}),juce::dontSendNotification);return;}
        if(job.phase==engine::DjJobPhase::failed || localError_){hint_.setText(l10n::tr("dj.job_failed"),juce::dontSendNotification);return;}
    }
    if(recording)hint_.setText(l10n::tr("dj.record_status",{{"seconds",juce::String(state.recording.sampleRate>0?state.recording.capturedFrames/state.recording.sampleRate:0,1)},{"frames",juce::String(state.recording.writtenFrames)}}),juce::dontSendNotification);
    else hint_.setText(l10n::tr(state.storageError?"dj.cache_error":!state.routing.deviceReady?"dj.device_required":state.routing.masterFallback?"dj.routing_fallback":!state.routing.cueAvailable?"dj.cue_stereo_limit":"dj.transport_hint"),juce::dontSendNotification);
}
void DjView::resized()
{
    viewport_.setBounds(getLocalBounds());
    content_.setSize(std::max(980,viewport_.getMaximumVisibleWidth()),std::max(960,viewport_.getMaximumVisibleHeight()));
    auto a=content_.getLocalBounds().reduced(12);auto row=a.removeFromTop(42);
    title_.setBounds(row.removeFromLeft(90));daw_.setBounds(row.removeFromRight(65).reduced(2));keyboard_.setBounds(row.removeFromRight(140).reduced(2));layout_.setBounds(row.removeFromRight(140).reduced(2));
    tempoMasterLabel_.setBounds(row.removeFromLeft(105));tempoMaster_.setBounds(row.removeFromLeft(100).reduced(2));masterBpm_.setBounds(row.removeFromLeft(110));
    row=a.removeFromTop(36);for(auto* button:{&open_,&save_,&library_,&settings_})button->setBounds(row.removeFromLeft(120).reduced(2));nowNext_.setBounds(row);
    row=a.removeFromTop(36);record_.setBounds(row.removeFromLeft(140).reduced(2));stopRecord_.setBounds(row.removeFromLeft(65).reduced(2));export_.setBounds(row.removeFromLeft(135).reduced(2));routing_.setBounds(row.removeFromLeft(140).reduced(2));phonesLabel_.setBounds(row.removeFromLeft(105));phones_.setBounds(row);
    hint_.setBounds(a.removeFromTop(34));a.removeFromTop(6);
    if(automixPanel_)automixPanel_->setBounds(a.removeFromTop(90));
    const int browserHeight=browser_?std::clamp(int(a.getHeight()*browserRatio_),300,a.getHeight()-330):0;
    if(browser_){browser_->setBounds(a.removeFromBottom(browserHeight));splitters_[0]->setBounds(a.removeFromBottom(8));}
    else splitters_[0]->setBounds(0,0,0,0);
    const int width=a.getWidth(),left=std::max(300,int(width*leftRatio_)),middle=std::max(270,int(width*mixerRatio_));
    deckViewport_[0].setBounds(a.removeFromLeft(std::min(left,width-600)));splitters_[1]->setBounds(a.removeFromLeft(8));
    mixerPanel_.setBounds(a.removeFromLeft(std::min(middle,a.getWidth()-308)));splitters_[2]->setBounds(a.removeFromLeft(8));deckViewport_[1].setBounds(a);
    for(unsigned n=0;n<2;++n)decks_[n]->setSize(std::max(400,deckViewport_[n].getMaximumVisibleWidth()),std::max(850,deckViewport_[n].getMaximumVisibleHeight()));
    auto mix=mixerPanel_.getLocalBounds().reduced(6);row=mix.removeFromBottom(32);masterLabel_.setBounds(row.removeFromLeft(65));master_.setBounds(row);
    meter_.setBounds(mix.removeFromBottom(24));curve_.setBounds(mix.removeFromBottom(30));row=mix.removeFromBottom(36);crossLabel_.setBounds(row.removeFromLeft(90));cross_.setBounds(row);
    auto faders=mix.removeFromBottom(150);const int faderWidth=(faders.getWidth()-8)/2;channelFaders_[0].setBounds(faders.removeFromLeft(faderWidth));faders.removeFromLeft(8);channelFaders_[1].setBounds(faders);for(unsigned n=0;n<2;++n)decks_[n]->layoutFader(channelFaders_[n].getLocalBounds());
    mixerViewport_.setBounds(mix);mixer_.setSize(std::max(270,mixerViewport_.getMaximumVisibleWidth()),std::max(535,mixerViewport_.getMaximumVisibleHeight()));mix=mixer_.getLocalBounds();
    const int channelWidth=(mix.getWidth()-8)/2;channels_[0].setBounds(mix.removeFromLeft(channelWidth));mix.removeFromLeft(8);channels_[1].setBounds(mix);
    for(unsigned n=0;n<2;++n)decks_[n]->layoutMixer(channels_[n].getLocalBounds());
}
void DjView::setLayoutMode(unsigned mode)
{
    if(mode>2)return;layoutMode_=mode;browserRatio_=mode==1?.55:mode==2?.24:.30;leftRatio_=mode==2?.33:.36;mixerRatio_=mode==2?.34:.28;
    layout_.setSelectedId(int(mode+1),juce::dontSendNotification);resized();saveLayout();
}
void DjView::setLayoutSplits(double browser,double left,double mixer)
{
    if(!std::isfinite(browser) || !std::isfinite(left) || !std::isfinite(mixer))return;
    browserRatio_=std::clamp(browser,.18,.60);leftRatio_=std::clamp(left,.25,.43);mixerRatio_=std::clamp(mixer,.24,.42);if(leftRatio_+mixerRatio_>.72)mixerRatio_=.72-leftRatio_;resized();saveLayout();
}
void DjView::saveLayout()
{
    if(layoutPreference_.empty())return;
    try{std::filesystem::create_directories(layoutPreference_.parent_path());if(std::filesystem::exists(layoutPreference_)){auto backup=layoutPreference_;backup+=".previous";if(!std::filesystem::exists(backup))std::filesystem::copy_file(layoutPreference_,backup);}auto temp=layoutPreference_;temp+=".tmp";std::ofstream out(temp);out<<layoutMode_<<' '<<browserRatio_<<' '<<leftRatio_<<' '<<mixerRatio_<<'\n';out.close();if(out)juce::File(juce::String(temp.c_str())).moveFileTo(juce::File(juce::String(layoutPreference_.c_str())));}catch(...){}
}
void DjView::loadLayout()
{
    if(layoutPreference_.empty())return;std::ifstream input(layoutPreference_);unsigned mode{};double browser{},left{},mixer{};
    if(input>>mode>>browser>>left>>mixer && mode<3 && std::isfinite(browser) && std::isfinite(left) && std::isfinite(mixer)){layoutMode_=mode;browserRatio_=std::clamp(browser,.18,.60);leftRatio_=std::clamp(left,.25,.43);mixerRatio_=std::clamp(mixer,.24,.42);}
}
bool DjView::layoutValid() const
{
    if(!getLocalBounds().contains(viewport_.getBounds()))return false;
    for(const auto* c:std::initializer_list<const juce::Component*>{&title_,&daw_,&keyboard_,&layout_,&deckViewport_[0],&deckViewport_[1],&mixerPanel_})if(c->getBounds().isEmpty() || !content_.getLocalBounds().contains(c->getBounds()))return false;
    if(deckViewport_[0].getBounds().intersects(mixerPanel_.getBounds()) || deckViewport_[1].getBounds().intersects(mixerPanel_.getBounds()))return false;
    if(browser_ && (!content_.getLocalBounds().contains(browser_->getBounds()) || browser_->getBounds().intersects(mixerPanel_.getBounds())))return false;
    for(unsigned n=0;n<2;++n){if(!decks_[n]->controlsFit())return false;for(auto* c:channels_[n].getChildren())if(c->getBounds().isEmpty() || !channels_[n].getLocalBounds().contains(c->getBounds()))return false;}
    if(mixerViewport_.getBounds().isEmpty() || !mixerPanel_.getLocalBounds().contains(mixerViewport_.getBounds()))return false;
    for(const auto& channel:channelFaders_){if(!mixerPanel_.getLocalBounds().contains(channel.getBounds()))return false;for(auto* c:channel.getChildren())if(c->getBounds().isEmpty() || !channel.getLocalBounds().contains(c->getBounds()))return false;}
    return true;
}
void DjView::showPanel(int kind,unsigned deck)
{
    if(!commands_ || kind<0 || kind>2 || deck>=2)return;const auto index=kind<2?kind:2+int(deck);auto& window=windows_[unsigned(index)];if(window){window->toFront(true);return;}
    juce::DialogWindow::LaunchOptions options;options.dialogTitle=l10n::tr(kind==0?"dj.library":kind==1?"dj.routing":"dj.fx");options.useNativeTitleBar=true;options.resizable=true;options.componentToCentreAround=this;
    options.content.setOwned(kind==0?createDjLibraryPanel(*commands_):kind==1?createDjRoutingPanel(*commands_):createDjEffectsPanel(*commands_,deck));window=options.launchAsync();
}
void DjView::chooseSession(bool save)
{
    if(!workspace_)return;localError_=false;const auto state=engine_.status();if(state.decks[0].playing || state.decks[1].playing){localError_=true;return;}
    const auto current=workspace_->status().sessionPath;const juce::File initial(current.empty()?juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenDAW DJ.odj"):juce::File(juce::String(current.c_str())));
    chooser_=std::make_unique<juce::FileChooser>(l10n::tr("dj.session"),initial,"*.odj");juce::Component::SafePointer<DjView> safe(this);
    chooser_->launchAsync((save?juce::FileBrowserComponent::saveMode:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles|(save?juce::FileBrowserComponent::warnAboutOverwriting:0),[safe,save](const juce::FileChooser& chooser)
    {
        if(!safe || chooser.getResult()==juce::File{})return;const auto path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());
        if(save){safe->localError_=!safe->workspace_->save(path,true);return;}
        const auto apply=[safe,path](int accepted){if(safe && accepted==1)safe->localError_=!safe->workspace_->open(path);};
        if(safe->workspace_->status().dirty)juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,l10n::tr("dj.session"),l10n::tr("dj.session_replace"),l10n::tr("common.open"),l10n::tr("common.cancel"),safe.getComponent(),juce::ModalCallbackFunction::create(apply));else apply(1);
    });
}
void DjView::chooseRecording()
{
    localError_=false;const auto initial=juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenDAW DJ "+juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S")+".wav");chooser_=std::make_unique<juce::FileChooser>(l10n::tr("dj.record_mix"),initial,"*.wav");juce::Component::SafePointer<DjView> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser){if(safe && chooser.getResult()!=juce::File{})safe->localError_=!safe->engine_.startRecording(std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()));});
}
void DjView::chooseExport()
{
    if(!workspace_)return;localError_=false;const auto source=engine_.recordingPath();juce::PopupMenu menu;menu.addItem(1,"FLAC");menu.addItem(2,"MP3");menu.addItem(3,"WAV");juce::Component::SafePointer<DjView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&export_),[safe,source](int choice)
    {
        if(!safe || choice<1 || choice>3)return;const auto format=choice==3?engine::AudioExportFormat::wave:choice==1?engine::AudioExportFormat::flac:engine::AudioExportFormat::mp3;const auto extension=choice==3?".wav":choice==1?".flac":".mp3";auto target=source;if(choice==3){auto name=source.stem();name+="-export.wav";target=source.parent_path()/name;}else target.replace_extension(extension);safe->chooser_=std::make_unique<juce::FileChooser>(l10n::tr("dj.export_mix"),juce::File(juce::String(target.c_str())),"*"+juce::String(extension));
        safe->chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe,source,format,extension=std::string(extension)](const juce::FileChooser& chooser){if(safe && chooser.getResult()!=juce::File{}){engine::AudioExportOptions options;options.path=std::filesystem::u8path(chooser.getResult().withFileExtension(juce::String(extension)).getFullPathName().toStdString());options.format=format;safe->localError_=!safe->workspace_->exportMix(source,options);}});
    });
}
}

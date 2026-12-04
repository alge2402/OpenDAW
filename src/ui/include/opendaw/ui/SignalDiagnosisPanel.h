#pragma once
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/Localization.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class SignalDiagnosisPanel final : public juce::Component, private juce::Timer
{
public:
    explicit SignalDiagnosisPanel(control::CommandService& commands):commands_(commands)
    {
        setSize(1040,720);
        for(auto* c:std::initializer_list<juce::Component*>{&title_,&scope_,&tickCaption_,&secondsCaption_,&startTick_,&seconds_,&start_,&cancel_,&status_,&details_})addAndMakeVisible(c);
        title_.setText(l10n::tr("signal.menu"),juce::dontSendNotification);
        scope_.setText(l10n::tr("signal.scope"),juce::dontSendNotification);
        tickCaption_.setText("Tick",juce::dontSendNotification);secondsCaption_.setText("s",juce::dontSendNotification);
        startTick_.setText("0");startTick_.setInputRestrictions(12,"0123456789.");startTick_.setTooltip("Start (Tick)");
        seconds_.setText("5");seconds_.setInputRestrictions(5,"0123456789.");seconds_.setTooltip("0.1-30 s");
        details_.setMultiLine(true);details_.setReadOnly(true);details_.setScrollbarsShown(true);details_.setFont(juce::FontOptions(13));
        start_.onClick=[this]{analyzer::Options o;o.signalDiagnosis=true;o.includeTracks=false;o.signalStartTick=startTick_.getText().getDoubleValue();o.signalSeconds=seconds_.getText().getDoubleValue();const auto result=commands_.startAnalysis(o);if(result.ok()){job_=result.id;shown_=false;}else status_.setText(l10n::tr("plugins.error").render()+": "+juce::String(control::errorMessage(result.error)),juce::dontSendNotification);};
        cancel_.onClick=[this]{if(job_)commands_.analyzer().cancel(job_);};startTimerHz(5);
    }
    void resized()override
    {
        auto r=getLocalBounds().reduced(14);title_.setBounds(r.removeFromTop(30));scope_.setBounds(r.removeFromTop(34));auto row=r.removeFromTop(34);
        tickCaption_.setBounds(row.removeFromLeft(40));startTick_.setBounds(row.removeFromLeft(110).reduced(2));seconds_.setBounds(row.removeFromLeft(70).reduced(2));secondsCaption_.setBounds(row.removeFromLeft(25));start_.setBounds(row.removeFromLeft(250).reduced(2));cancel_.setBounds(row.removeFromLeft(130).reduced(2));status_.setBounds(r.removeFromTop(30));details_.setBounds(r);
    }
private:
    friend struct ClusterC38LanAccess;
    friend struct SignalVst3TestAccess;
    void timerCallback()override
    {
        const auto state=commands_.analyzer().status(job_);start_.setEnabled(!commands_.analyzer().status().running);cancel_.setEnabled(job_ && state.running);
        if(!job_)return;
        status_.setText((state.running?juce::String(state.progress*100,0)+" %":state.cancelled?juce::String(l10n::tr("common.cancel")):(state.error.empty()?juce::String("100 %"):juce::String(state.error)))+" | R"+juce::String(state.revision)+(commands_.analysisStale(state)?" *":""),juce::dontSendNotification);
        if(shown_ || !state.report || !state.report->signal)return;shown_=true;
        const auto& report=*state.report->signal;auto labels=juce::StringArray::fromTokens(l10n::tr("signal.stages").render(),"|","");labels.trim();
        const auto device=commands_.deviceState();const bool deviceAvailable=device && device->phase==engine::DevicePhase::running && !device->activeOutputs.empty();
        juce::String text="R"+juce::String(report.revision)+" | "+juce::String(report.seconds,2)+" s | "+juce::String(report.sampleRate)+" Hz\n";
        for(size_t i=0;i<report.tracks.size();++i)
        {
            const auto& t=report.tracks[i];const auto& s=report.probe.tracks[i];text+="\n"+juce::String::fromUTF8(t.name.c_str())+" ["+juce::String(t.id)+"]\n";
            const bool stages[]{t.sourceNotes>0,t.instrumentLoaded,t.presetValid,s.notes+s.events>0,s.instrument.audible(),s.mixer.audible(),report.probe.master.instrument.audible(),deviceAvailable};
            for(int n=0;n<8;++n)text+=(n<labels.size()?labels[n]:juce::String(n+1))+": "+(stages[n]?"OK":"--")+(n==7?"\n":" | ");
            text+="MIDI "+juce::String(s.notes)+" / "+juce::String(s.acceptedNotes)+" | Bank/PC "+juce::String(t.bank)+"/"+juce::String(t.program)+" | Peak L/R "+juce::String(s.instrument.peak[0],7)+" / "+juce::String(s.instrument.peak[1],7)+" | Mixer "+juce::String(s.mixer.peak[0],7)+" / "+juce::String(s.mixer.peak[1],7)+"\n";
            for(const auto& issue:t.issues)text+="  "+juce::String::fromUTF8(issue.c_str())+"\n";
        }
        text+="\nMaster L/R: "+juce::String(report.probe.master.mixer.peak[0],7)+" / "+juce::String(report.probe.master.mixer.peak[1],7)+"\n"+juce::String::fromUTF8(report.error.c_str());
        if(device)text+="\nAudio: "+juce::String::fromUTF8(device->config.outputDevice.c_str())+" | "+juce::String::fromUTF8(device->error.c_str());details_.setText(text,false);
    }
    control::CommandService& commands_;std::uint64_t job_{};bool shown_{};
    l10n::Label title_,scope_,status_,tickCaption_,secondsCaption_;juce::TextEditor startTick_,seconds_;l10n::TextEditor details_;
    l10n::TextButton start_{l10n::tr("analyzer.combined")},cancel_{l10n::tr("common.cancel")};
};
}

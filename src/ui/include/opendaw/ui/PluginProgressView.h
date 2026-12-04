#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/DiagnosticReports.h>
#include <opendaw/ui/Theme.h>
#include <cmath>
namespace opendaw::ui
{
inline bool pluginOperationActive(control::PluginOperationState s)
{return s==control::PluginOperationState::running || s==control::PluginOperationState::cancelling;}
inline juce::String pluginPhaseText(const std::string& phase)
{
    if(phase=="SCAN_SEARCH" || phase=="SCAN_REQUESTED")return l10n::tr("plugins.search");
    if(phase=="SIGNATURE_STARTED")return l10n::tr("plugins.signature");
    if(phase=="PLUGIN_CACHE_HIT")return l10n::tr("plugins.cache");
    if(phase=="PLUGIN_SKIPPED")return l10n::tr("plugins.skipped");
    if(phase=="PLUGIN_VALIDATION")return l10n::tr("plugins.validate");
    if(phase=="REGISTRY_SAVE")return l10n::tr("plugins.registry");
    if(phase=="SCAN_FINALIZING")return l10n::tr("plugins.finalizing");
    if(phase=="SCAN_FINISHED")return l10n::tr("plugins.completed");
    if(phase=="SCAN_CANCELLED" || phase=="LOAD_CANCELLED")return l10n::tr("plugins.cancelled");
    if(phase=="INSTANCE_REQUESTED")return l10n::tr("plugins.prepare");
    if(phase=="PREFLIGHT_BEGIN" || phase=="PREFLIGHT_GATE_WAIT")return l10n::tr("plugins.preflight");
    if(phase=="MAIN_THREAD_QUEUED")return l10n::tr("plugins.queued");
    if(phase=="PLUGIN_CREATE_BEGIN")return l10n::tr("plugins.creating");
    if(phase=="GRAPH_HANDOFF" || phase=="GRAPH_NODE_READY")return l10n::tr("plugins.graph_handoff");
    if(phase=="GRAPH_PUBLISHED")return l10n::tr("plugins.graph_ready");
    if(phase=="EDITOR_REQUESTED" || phase=="NATIVE_EDITOR_CREATE")return l10n::tr("plugins.editor_start");
    if(phase=="EDITOR_READY")return l10n::tr("plugins.editor_ready");
    if(phase=="EDITOR_FAILED")return l10n::tr("plugins.editor_failed");
    if(phase=="EDITOR_CANCELLED")return l10n::tr("plugins.editor_cancelled");
    if(phase.empty())return l10n::tr("plugins.ready");
    if(phase=="SCAN_TERMINATION_UNCONFIRMED")return l10n::tr("plugins.termination_unconfirmed").render();
    if(phase=="SCAN_EXCEPTION" || phase=="GRAPH_FAILED")return l10n::tr("plugins.error");
    return "4/5 Audio/MIDI-Routing und Parameter: "+juce::String(phase);
}
inline juce::String pluginElapsed(std::uint64_t start,std::uint64_t finish)
{return start?juce::String(static_cast<double>((finish?finish:control::pluginProgressClock())-start)/1000.0,1)+" s":"0,0 s";}
// Both views project the existing coordinator/host snapshots. This component
// starts no work and performs no plugin, filesystem or worker-wait operations.
class PluginProgressView final:public juce::Component,private juce::Timer
{
public:
    PluginProgressView(control::CommandService& commands,bool scan):commands_(commands),scan_(scan)
    {
        addAndMakeVisible(title_);addAndMakeVisible(detail_);addChildComponent(report_);
        title_.setFont(juce::FontOptions(13));detail_.setFont(juce::FontOptions(12));
        report_.onClick=[this]{if(!reportId_.empty())showDiagnosticReport(reportId_);};
        setName(scan?"VST3-Scanfortschritt":"VST3-Ladefortschritt");poll();startTimerHz(10);
    }
    void setSlot(model::ObjectId slot){slot_=slot;}
    bool showsGlobalMessage() const noexcept{return globalMessage_;}
    void resized() override
    {auto r=getLocalBounds();auto top=r.removeFromTop(24);report_.setBounds(top.removeFromRight(125).reduced(2));title_.setBounds(top);detail_.setBounds(r.removeFromTop(32));}
    void paint(juce::Graphics& g) override
    {
        auto bar=getLocalBounds().removeFromBottom(8).toFloat();g.setColour(theme::panel.brighter(.15f));g.fillRoundedRectangle(bar,3);
        g.setColour(error_?juce::Colours::orangered:juce::Colour(0xff63b7df));
        if(fraction_>=0)g.fillRoundedRectangle(bar.withWidth(bar.getWidth()*static_cast<float>(fraction_)),3);
        else if(active_){const auto width=bar.getWidth()*.18f;const auto pos=(std::sin(control::pluginProgressClock()/450.0)+1)*.5;g.fillRoundedRectangle(bar.withX(bar.getX()+static_cast<float>(pos)*(bar.getWidth()-width)).withWidth(width),3);}
    }
private:
    void timerCallback() override{poll();}
    void poll()
    {
        using State=control::PluginOperationState;juce::String title,detail;reportId_.clear();fraction_=0;active_=error_=globalMessage_=false;
        if(scan_)
        {
            const auto p=commands_.pluginScanProgress();active_=pluginOperationActive(p.state);error_=p.state==State::failed;
            auto phase=p.state==State::cancelling?juce::String("Abbruch angefordert - Hilfsprozesse werden beendet"):pluginPhaseText(p.phase);
            title="Scan: "+juce::String(error_?"Fehler | ":"")+phase+" | "+juce::String(static_cast<int>(p.processed))+" / "+(p.totalKnown?juce::String(static_cast<int>(p.total)):"?");
            if(p.totalKnown){fraction_=p.total?std::clamp(static_cast<double>(p.processed)/p.total,0.0,1.0):(active_?0.0:1.0);title+=" | "+juce::String(fraction_*100,0)+" %";}else if(active_)fraction_=-1;
            detail=juce::String(p.currentPlugin)+" | OK "+juce::String(static_cast<int>(p.successful))+" | Fehler "+juce::String(static_cast<int>(p.failed))+juce::String::fromUTF8(" | Übersprungen ")+juce::String(static_cast<int>(p.skipped))+" | Cache "+juce::String(static_cast<int>(p.cached))+" | "+pluginElapsed(p.startedMs,p.finishedMs);
            if(p.searchLimited)detail+=" | Suchgrenze erreicht";reportId_=p.reportId;
        }
        else
        {
            const auto snapshot=commands_.pluginLoadProgress();const control::PluginLoadProgress* chosen=nullptr;
            if(snapshot)for(const auto& p:*snapshot)
            {
                if(slot_ && p.slot!=slot_)continue;
                auto rank=[](const control::PluginLoadProgress& value){return value.nativeCallActive || pluginOperationActive(value.editorState)?3:pluginOperationActive(value.state)?(value.phase=="INSTANCE_REQUESTED"?1:2):0;};
                if(!chosen || rank(p)>rank(*chosen) || (rank(p)==rank(*chosen) && p.startedMs>=chosen->startedMs))chosen=&p;
            }
            if(chosen)
            {
                const auto& p=*chosen;active_=pluginOperationActive(p.state);error_=p.state==State::failed;
                const auto phase=p.state==State::cancelling?juce::String(l10n::tr("plugins.cancel_confirming").render()):error_?juce::String("Fehler: ")+p.message:pluginPhaseText(p.phase);
                title="Laden: "+juce::String(p.name)+" | "+phase;detail="Zeit: "+pluginElapsed(p.startedMs,p.finishedMs);
                if(p.nativeCallActive)detail+=" | Nativer Aufruf: nicht sicher unterbrechbar";
                if(p.editorState!=State::idle){detail+=" | Editor: "+pluginPhaseText(p.editorPhase)+" | "+pluginElapsed(p.editorStartedMs,p.editorFinishedMs);active_|=pluginOperationActive(p.editorState);error_|=p.editorState==State::failed;}
                fraction_=active_?-1:p.state==State::completed?1:0;reportId_=p.reportId;
                const auto finished=std::max(p.finishedMs,p.editorFinishedMs);globalMessage_=active_ || error_ || (finished && control::pluginProgressClock()-finished<5000);
            }
            else{title="Laden: Bereit";detail=l10n::tr("plugins.independent_operations").render();}
        }
        title_.setText(title,juce::dontSendNotification);title_.setTooltip(title);detail_.setText(detail,juce::dontSendNotification);detail_.setTooltip(detail);
        report_.setVisible(!reportId_.empty());repaint();
    }
    control::CommandService& commands_;bool scan_{};model::ObjectId slot_{};double fraction_{};bool active_{},error_{},globalMessage_{};
    l10n::Label title_,detail_;l10n::TextButton report_{"Fehlerbericht..."};std::string reportId_;
};
}

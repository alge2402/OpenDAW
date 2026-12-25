#include <opendaw/ui/DspMonitor.h>
#include <algorithm>
#include <cmath>

namespace opendaw::ui
{
namespace
{
juce::String count(std::uint64_t value) {return juce::String(static_cast<juce::uint64>(value));}
juce::String ms(double micros) {return juce::String(micros/1000.,2);}
juce::String percent(double fraction) {return juce::String(fraction*100.,1)+" %";}
juce::String unavailable() {return juce::String::fromUTF8("—");}
constexpr std::array<const char*,4> graphLabels{"dsp.graph_load","dsp.graph_duration","dsp.graph_workers","dsp.graph_deadlines"};

std::array<juce::Rectangle<int>,7> workerColumns(juce::Rectangle<int> area)
{
    const auto width=area.getWidth();
    std::array<juce::Rectangle<int>,7> columns;
    columns[0]=area.removeFromLeft(54);
    columns[1]=area.removeFromLeft(width/7);
    columns[2]=area.removeFromLeft(width/4);
    const auto numericWidth=area.getWidth()/4;
    for (std::size_t col=3;col<6;++col)
        columns[col]=area.removeFromLeft(numericWidth);
    columns[6]=area;
    return columns;
}
}

const char* dspModeName(engine::DspMode mode) noexcept
{
    switch(mode)
    {
        case engine::DspMode::automatic: return "AUTO";
        case engine::DspMode::manual: return "MANUAL";
        case engine::DspMode::serial: return "SERIAL";
    }
    return "SERIAL";
}
const char* dspChangeLabel(engine::DspChangeState state) noexcept
{
    switch(state)
    {
        case engine::DspChangeState::applied: return "dsp.applied";
        case engine::DspChangeState::pending: return "dsp.pending";
        case engine::DspChangeState::awaitingStop: return "dsp.await_stop";
        case engine::DspChangeState::awaitingWorker: return "dsp.await_worker";
        case engine::DspChangeState::poolUnavailable: return "dsp.pool_failed";
        case engine::DspChangeState::deadlineMiss: return "dsp.deadline";
        case engine::DspChangeState::suspended: return "dsp.pool_suspended";
    }
    return "dsp.pending";
}

DspMonitor::DspMonitor(control::CommandService& commands) : commands_(commands)
{
    for (auto* component : std::initializer_list<juce::Component*>{
        &state_,&timing_,&counts_,&losses_,&rangeLabel_,&range_,&workerList_})
        addAndMakeVisible(component);
    state_.setFont(juce::FontOptions(17.f,juce::Font::bold));
    for (auto* label : {&timing_,&counts_,&losses_})
        label->setFont(juce::FontOptions(13.f));
    range_.addItem(l10n::tr("dsp.seconds",{{"n","10"}}),10);
    range_.addItem(l10n::tr("dsp.seconds",{{"n","30"}}),30);
    range_.addItem(l10n::tr("dsp.seconds",{{"n","60"}}),60);
    range_.setSelectedId(30,juce::dontSendNotification);
    range_.setComponentID("dsp.history");
    range_.onChange=[this]{repaint();};
    workerList_.setRowHeight(26);
    workerList_.setComponentID("dsp.workers.list");
    state_.setComponentID("dsp.monitor.state");
    losses_.setComponentID("dsp.monitor.losses");
    setSize(880,620);
    startTimerHz(10);
}

DspMonitor::~DspMonitor()
{
    stopTimer();
    subscribe(false);
    workerList_.setModel(nullptr);
}
void DspMonitor::subscribe(bool enable)
{
    if (subscribed_==enable)
        return;
    subscribed_=enable;
    commands_.monitorDeviceCallbacks(enable);
    if (enable)
    {
        workers_.snapshot=commands_.dspMonitorSnapshot();
        workerList_.updateContent();
        previousDeviceMisses_=commands_.deviceCallbackStats().deadlineMisses;
        previousSeconds_=0;
    }
}
void DspMonitor::visibilityChanged()
{
    subscribe(isShowing());
}
void DspMonitor::timerCallback()
{
    subscribe(isShowing());
    if (!subscribed_)
        return;

    const auto now=engine::AudioEngine::transportMicroseconds();
    const auto seconds=double(now)/1000000.;
    const auto& timing=commands_.dspTelemetry();
    const auto valid=timing.sampleCount!=0;
    const auto mean=timing.meanUs;
    const auto meanBudget=timing.budgetUs;
    const auto load=timing.load;
    const auto stats=commands_.dspMonitorSnapshot();
    const auto callbacks=commands_.deviceCallbackStats();
    const auto driver=commands_.audioDeviceDropouts();
    const auto fault=commands_.engineTelemetry().fault;
    const auto samePool=stats.poolId==workers_.snapshot.poolId;
    const auto delta=seconds-previousSeconds_;
    const auto differences=[](std::uint64_t a,std::uint64_t b){return a>=b?a-b:0;};
    workers_.load.fill(0.);
    double workerLoad=0.;
    if (samePool && previousSeconds_>0 && delta>0)
        for (unsigned index=0;index<stats.workers;++index)
        {
            const auto spent=differences(stats.worker[index].busyNanoseconds,workers_.snapshot.worker[index].busyNanoseconds);
            workers_.load[index]=std::clamp(double(spent)/(delta*1000000000.),0.,1.);
            workerLoad+=workers_.load[index];
        }

    const auto workerMisses=samePool?differences(stats.deadlineMisses,workers_.snapshot.deadlineMisses):0;
    const auto callbackMisses=differences(callbacks.deadlineMisses,previousDeviceMisses_);
    const auto critical=(fault!=engine::RenderFault::none && fault!=engine::RenderFault::dspDeadline) ||
        stats.status.change==engine::DspChangeState::poolUnavailable ||
        stats.status.change==engine::DspChangeState::awaitingWorker ||
        stats.status.change==engine::DspChangeState::suspended;
    const auto health=critical?"dsp.health.critical":workerMisses||callbackMisses?"dsp.health.deadline":
        load>=.8?"dsp.health.high":"dsp.health.normal";
    history_[next_]={seconds,load,mean,meanBudget,stats.workers?workerLoad/stats.workers:0.,callbackMisses,workerMisses};
    next_=(next_+1)%history_.size();
    used_=std::min(used_+1,history_.size());
    previousSeconds_=seconds;
    previousDeviceMisses_=callbacks.deadlineMisses;
    const auto oldRows=workers_.snapshot.workers;
    workers_.snapshot=stats;
    const auto background=findColour(juce::ResizableWindow::backgroundColourId);
    workers_.text=background.contrasting();
    workers_.muted=workers_.text.withAlpha(.72f);
    workers_.accent=background.getPerceivedBrightness()<.5f ? juce::Colour(0xff60cfaf) : juce::Colour(0xff127962);
    workerList_.setColour(juce::ListBox::backgroundColourId,background.contrasting(.06f));
    if (oldRows!=stats.workers)workerList_.updateContent();
    workerList_.repaint();
    state_.setText(l10n::tr("dsp.monitor_state",{{"mode",dspModeName(stats.status.appliedMode)},
        {"workers",count(stats.status.effectiveWorkers)},{"health",l10n::tr(health).render()},
        {"change",l10n::tr(dspChangeLabel(stats.status.change)).render()}}),juce::dontSendNotification);
    timing_.setText(l10n::tr("dsp.timing",{{"load",valid?percent(load):unavailable()},
        {"avg",valid?ms(mean):unavailable()},{"p95",valid?ms(timing.p95Us):unavailable()},
        {"p99",valid?ms(timing.p99Us):unavailable()},{"max",valid?ms(timing.maxUs):unavailable()},
        {"budget",valid?ms(meanBudget):unavailable()}}),juce::dontSendNotification);
    losses_.setText(l10n::tr("dsp.losses",{{"device",count(timing.callbackMisses)},
        {"worker",count(timing.workerMisses)},{"xruns",driver<0?l10n::tr("dsp.no_xruns").render():juce::String(driver)},
        {"late",count(timing.lateNodes)},{"discard",count(timing.discardedFrames)},{"muted",count(timing.mutedFrames)}}),
        juce::dontSendNotification);
    counts_.setText(l10n::tr("dsp.counts",{{"tasks",count(timing.tasks)},{"overlap",count(timing.parallelStarts)},
        {"peak",count(stats.peakParallelism)},{"lost",count(timing.missingSamples)}}),juce::dontSendNotification);
    repaint();
}

juce::String DspMonitor::Workers::getNameForRow(int row)
{
    if (row<0 || unsigned(row)>=snapshot.workers) return {};
    const auto& w=snapshot.worker[std::size_t(row)];
    const auto state=l10n::tr(w.active?"dsp.worker_busy":"dsp.worker_idle").render();
    return juce::String(row+1)+" | "+state+" | "+percent(load[std::size_t(row)])+" | "+
        count(w.tasks)+" | "+ms(w.tasks?double(w.busyNanoseconds)/w.tasks/1000.:0.)+" | "+ms(w.maxNanoseconds/1000.)+" | "+count(w.overdue);
}
void DspMonitor::Workers::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    if (row<0 || unsigned(row)>=snapshot.workers) return;
    if (selected) g.fillAll(accent.withAlpha(.18f));
    else if (row%2) g.fillAll(text.withAlpha(.035f));
    const auto index=std::size_t(row);
    const auto& w=snapshot.worker[index];
    const auto columns=workerColumns({8,0,width-16,height});
    g.setFont(juce::FontOptions(13.f));
    g.setColour(text);
    g.drawText(juce::String(row+1),columns[0],juce::Justification::centredLeft);
    g.drawText(l10n::tr(w.active?"dsp.worker_busy":"dsp.worker_idle").render(),columns[1],juce::Justification::centredLeft);
    auto bar=columns[2].reduced(5,5);
    g.setColour(muted.withAlpha(.18f));g.fillRoundedRectangle(bar.toFloat(),3.f);
    auto value=bar.withWidth(juce::roundToInt(bar.getWidth()*load[index]));
    g.setColour(accent.withAlpha(.34f));g.fillRoundedRectangle(value.toFloat(),3.f);
    g.setColour(text);g.drawText(percent(load[index]),bar,juce::Justification::centred);
    g.drawText(count(w.tasks),columns[3],juce::Justification::centredRight);
    g.drawText(ms(w.tasks?double(w.busyNanoseconds)/w.tasks/1000.:0.),columns[4],juce::Justification::centredRight);
    g.drawText(ms(w.maxNanoseconds/1000.),columns[5],juce::Justification::centredRight);
    g.setColour(w.overdue?accent:muted);g.drawText(count(w.overdue),columns[6],juce::Justification::centredRight);
}

void DspMonitor::resized()
{
    auto area=getLocalBounds().reduced(12,8);
    auto top=area.removeFromTop(34);
    range_.setBounds(top.removeFromRight(76).reduced(1,2));
    rangeLabel_.setBounds(top.removeFromRight(70));
    state_.setBounds(top);
    for (auto* label : {&timing_,&losses_,&counts_})
        label->setBounds(area.removeFromTop(32));
    const auto chartHeight=std::clamp(area.getHeight()*3/5,158,330);
    auto plots=area.removeFromTop(chartHeight);
    for (unsigned row=0;row<2;++row)
    {
        auto plotRow=plots.removeFromTop(chartHeight/2);
        graphs_[2*row]=plotRow.removeFromLeft(plotRow.getWidth()/2).reduced(3);
        graphs_[2*row+1]=plotRow.reduced(3);
    }
    workerHeader_=area.removeFromTop(25);
    workerList_.setBounds(area);
}
void DspMonitor::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
    const auto seconds=range_.getSelectedId()>0?range_.getSelectedId():30;
    for (unsigned i=0;i<graphs_.size();++i)
        drawGraph(g,graphs_[i],i,seconds);
    auto header=workerHeader_.reduced(8,0);
    if (workerList_.getVerticalScrollBar().isVisible())
        header.removeFromRight(workerList_.getVerticalScrollBar().getWidth());
    const auto columns=workerColumns(header);
    const auto labels=juce::StringArray::fromTokens(l10n::tr("dsp.worker_columns").render(),"|","");
    g.setColour(findColour(juce::ResizableWindow::backgroundColourId).contrasting());
    g.setFont(juce::FontOptions(13.f));
    for (int col=0;col<std::min(int(columns.size()),labels.size());++col)
        g.drawText(labels[col],columns[std::size_t(col)],col<2?juce::Justification::centredLeft:
            col==2?juce::Justification::centred:juce::Justification::centredRight);
}
void DspMonitor::drawGraph(juce::Graphics& g,juce::Rectangle<int> bounds,unsigned series,double seconds) const
{
    if (bounds.isEmpty())
        return;
    const auto background=findColour(juce::ResizableWindow::backgroundColourId);
    const auto foreground=background.contrasting();
    const auto dark=background.getPerceivedBrightness()<.5f;
    const auto primary=dark?juce::Colour(0xff60cfaf):juce::Colour(0xff137763);
    const auto reference=dark?juce::Colour(0xffffb86b):juce::Colour(0xff9b4600);
    g.setColour(background.contrasting(.08f));g.fillRoundedRectangle(bounds.toFloat(),4.f);
    auto area=bounds.reduced(8,3);
    auto title=area.removeFromTop(19);
    g.setColour(foreground);g.setFont(juce::FontOptions(13.f,juce::Font::bold));
    g.drawText(l10n::tr(graphLabels[series]).render(),title,juce::Justification::centredLeft);
    auto labels=area.removeFromBottom(15);
    g.setFont(juce::FontOptions(11.f));g.setColour(foreground.withAlpha(.7f));
    g.drawText("-"+juce::String(seconds,0)+" s",labels,juce::Justification::centredLeft);
    g.drawText("0 s",labels,juce::Justification::centredRight);
    if (!used_ || area.isEmpty())
        return;
    auto values=[series](const Point& p)
    {
        switch(series)
        {
            case 0: return std::pair{p.load,p.budget>0?1.:0.};
            case 1: return std::pair{p.duration,p.budget};
            case 2: return std::pair{p.workers,0.};
            default: return std::pair{double(p.deviceMisses),double(p.workerMisses)};
        }
    };
    const auto newest=history_[(next_+history_.size()-1)%history_.size()].seconds;
    const auto oldest=newest-seconds;
    const auto at=[&](std::size_t i)->const Point&{return history_[(next_+history_.size()-used_+i)%history_.size()];};
    double max=series==1?1000.:1.;
    for (std::size_t i=0;i<used_;++i)
        if (const auto& p=at(i);p.seconds>=oldest)
        {
            const auto [v,ref]=values(p);max=std::max({max,v,ref});
        }
    const auto width=area.getWidth();
    juce::Path value,ruler;
    bool started=false;
    for (std::size_t i=0;i<used_;++i)
    {
        const auto& p=at(i);
        if (p.seconds<oldest)continue;
        const auto x=area.getX()+float((p.seconds-oldest)/seconds*width);
        const auto y=[&](double v){return area.getBottom()-float(v/max*area.getHeight()*.93);};
        const auto [v,ref]=values(p);
        if (!started){value.startNewSubPath(x,y(v));ruler.startNewSubPath(x,y(ref));started=true;}
        else{value.lineTo(x,y(v));ruler.lineTo(x,y(ref));}
    }
    if (series!=2)
    {
        g.setColour(reference);
        if (series<2)
        {
            constexpr float dash[]{4.f,3.f};
            juce::Path dashed;
            juce::PathStrokeType(1.f).createDashedStroke(dashed,ruler,dash,2);
            g.fillPath(dashed);
        }
        else g.strokePath(ruler,juce::PathStrokeType(1.5f));
    }
    g.setColour(primary);g.strokePath(value,juce::PathStrokeType(1.5f));
}
}

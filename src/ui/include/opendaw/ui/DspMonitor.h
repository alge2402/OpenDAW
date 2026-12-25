#pragma once

#include <opendaw/control/CommandService.h>
#include <opendaw/ui/Localization.h>

namespace opendaw::ui
{
const char* dspModeName(engine::DspMode) noexcept;
const char* dspChangeLabel(engine::DspChangeState) noexcept;

class DspMonitor final : public juce::Component, private juce::Timer
{
public:
    explicit DspMonitor(control::CommandService&);
    ~DspMonitor() override;
    void resized() override;
    void visibilityChanged() override;
    void paint(juce::Graphics&) override;

private:
    struct Point
    {
        double seconds{}, load{}, duration{}, budget{}, workers{};
        std::uint64_t deviceMisses{}, workerMisses{};
    };
    class Workers final : public juce::ListBoxModel
    {
    public:
        int getNumRows() override {return int(snapshot.workers);}
        void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
        juce::String getNameForRow(int) override;
        engine::DspMonitorSnapshot snapshot;
        std::array<double,engine::DspWorkerPool::maxWorkers> load{};
        juce::Colour text, muted, accent;
    };
    void timerCallback() override;
    void drawGraph(juce::Graphics&,juce::Rectangle<int>,unsigned series,double seconds) const;
    void subscribe(bool);

    control::CommandService& commands_;
    bool subscribed_{};
    Workers workers_;
    juce::ListBox workerList_{"DSP",&workers_};
    l10n::Label state_, counts_, timing_, losses_;
    l10n::Label rangeLabel_{{},l10n::tr("dsp.history")};
    l10n::ComboBox range_;
    std::array<juce::Rectangle<int>,4> graphs_{};
    juce::Rectangle<int> workerHeader_;
    std::array<Point,600> history_{};
    std::size_t next_{}, used_{};
    double previousSeconds_{};
    std::uint64_t previousDeviceMisses_{};
};
}

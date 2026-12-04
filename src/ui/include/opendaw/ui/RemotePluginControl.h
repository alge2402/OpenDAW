#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::bridge::cluster {class HostResources;}
namespace opendaw::ui
{
class RemotePluginControl final:public juce::Component,private juce::Timer
{
public:
    explicit RemotePluginControl(bridge::cluster::HostResources&);
    ~RemotePluginControl() override;
    void selectHost(juce::String);
    void selectSlot(std::uint64_t);
    void refresh();
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    void timerCallback() override;
};
}

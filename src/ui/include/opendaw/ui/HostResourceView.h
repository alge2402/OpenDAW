#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::bridge {class Bridge;}
namespace opendaw::control {class CommandService;}
namespace opendaw::ui
{
class HostResourceView final:public juce::Component,private juce::Timer,private juce::ListBoxModel
{
public:
    HostResourceView(bridge::Bridge&,control::CommandService&,juce::String type="soundfonts");
    ~HostResourceView() override;
    void selectHost(const juce::String&);
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    void timerCallback() override;
    int getNumRows() override;
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void selectedRowsChanged(int) override;
};
}

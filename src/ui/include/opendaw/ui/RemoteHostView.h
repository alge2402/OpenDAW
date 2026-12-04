#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <filesystem>
namespace opendaw::bridge {class Bridge;}
namespace opendaw::ui
{
class RemoteHostView final:public juce::Component,private juce::Timer
{
public:
    RemoteHostView(bridge::Bridge&,juce::String peer,juce::String label);
    ~RemoteHostView() override;
    void setAutomationPreference(std::filesystem::path);
    juce::String hostId() const;
    std::function<void()> onChooseHost;
    void resized() override;
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    void timerCallback() override;
};
}

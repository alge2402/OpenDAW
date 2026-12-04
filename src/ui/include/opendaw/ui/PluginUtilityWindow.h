#pragma once
#include <opendaw/ui/Localization.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <opendaw/model/InputDiagnostics.h>

namespace opendaw::ui
{
// These utilities launch independent native editor windows, so neither the
// browser nor an insert-manager ancestor may enter JUCE modal state.
// The caller keeps a SafePointer and deletes any surviving window at teardown.
class PluginUtilityWindow final:public juce::DialogWindow,private juce::ChangeListener
{
public:
    PluginUtilityWindow(const l10n::Text& title,std::unique_ptr<juce::Component> content,juce::Component& parent,
                        bool resizable=juce::DialogWindow::LaunchOptions{}.resizable,diagnostics::InputWindowRole role=diagnostics::InputWindowRole::browser)
        :DialogWindow(title,juce::Colour(0xff20242c),false),title_(title)
    {
        l10n::Localization::instance().addChangeListener(this);
        setUsingNativeTitleBar(true);setContentOwned(content.release(),true);
        setResizable(resizable,juce::DialogWindow::LaunchOptions{}.useBottomRightCornerResizer);
        centreAroundComponent(&parent,getWidth(),getHeight());setVisible(true);
        if(auto* peer=getPeer())inputWindow_.set(reinterpret_cast<std::uintptr_t>(peer->getNativeHandle()),role);
    }
    void closeButtonPressed() override{delete this;}
    ~PluginUtilityWindow() override { l10n::Localization::instance().removeChangeListener(this); }
    bool keyPressed(const juce::KeyPress& key) override
    {if(key==juce::KeyPress::escapeKey){closeButtonPressed();return true;}return DialogWindow::keyPressed(key);}
private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { setName(title_.render()); }
    l10n::Text title_;
    diagnostics::InputWindowRegistration inputWindow_;
};
}

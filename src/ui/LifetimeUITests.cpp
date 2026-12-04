#include <opendaw/ui/MainComponent.h>
#include "AccessibilityLifetimeTests.h"
#include <iostream>
#include <thread>

namespace opendaw::ui
{
bool MainComponent::runLifetimeSmokeTest(AccessibilityLifetimeAudit& shutdownAudit,bool leaveOpen)
{
    auto pump=[] { juce::MessageManager::getInstance()->runDispatchLoopUntil(20); };
    for(int cycle=0;cycle<(leaveOpen?1:3);++cycle)
    {
        showInstrumentBrowser();
        menuItemSelected(pluginBrowserAction,0);
        menuItemSelected(futureDevices,0);
        if(!instrumentWindow_ || !pluginWindow_ || !settingsWindow_)return false;
        const auto revision=commands_.snapshot().revision;
        AccessibilityLifetimeAudit closed;
        auto& audit=leaveOpen?shutdownAudit:closed;
        for(auto* window:{instrumentWindow_.getComponent(),pluginWindow_.getComponent(),settingsWindow_.getComponent()})
        {
            audit.capture(*window);
            // Queue real AsyncUpdater work on the browser's local filter, then
            // exercise closing before/around its delivery. No plugin is loaded.
            std::function<void(juce::Component&)> visit=[&](juce::Component& c)
            {
                if(auto* button=dynamic_cast<juce::ToggleButton*>(&c))button->triggerClick();
                for(auto* child:c.getChildren())visit(*child);
            };
            visit(*window);
        }
        if(leaveOpen)return true;
        for(auto* window:{instrumentWindow_.getComponent(),pluginWindow_.getComponent(),settingsWindow_.getComponent()})
            window->closeButtonPressed();
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        do{pump();}while((instrumentWindow_ || pluginWindow_ || settingsWindow_) && std::chrono::steady_clock::now()<end);
        if(!closed.verifyDestroyed() || commands_.snapshot().revision!=revision)return false;
    }
    std::cerr<<"PASS UI lifetime: SoundFont / plugin / audio dialogs closed and reopened three times\n";
    return true;
}

bool InstrumentBrowser::runPendingLoadLifetimeTest(control::CommandService& commands,const std::filesystem::path& path)
{
    const auto revision=commands.snapshot().revision;
    auto browser=std::make_unique<InstrumentBrowser>(commands);
    browser->beginFontFileLoad(path,0,revision);
    auto pending=browser->pendingFont_;
    if(!pending)return false;
    const std::weak_ptr<PendingFont> weak=pending;
    browser.reset();
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!pending->ready.load() && std::chrono::steady_clock::now()<end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(2);
    const bool ok=pending->ready.load() && pending->result.bank && commands.snapshot().revision==revision;
    pending.reset();
    // The ready flag precedes worker-return by a few instructions.
    while(!weak.expired() && std::chrono::steady_clock::now()<end)std::this_thread::yield();
    if(!ok || !weak.expired()){std::cerr<<"FAIL pending SoundFont owner lifetime\n";return false;}
    std::cerr<<"PASS pending SoundFont decode: browser destroyed, job finished, result released, no command committed\n";
    return true;
}
}

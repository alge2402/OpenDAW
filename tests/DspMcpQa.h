#pragma once

#include <opendaw/ui/MainComponent.h>
#include <fstream>
#include <stdexcept>

namespace dspMcpQa
{
inline std::filesystem::path path(const juce::File& file)
{
    return std::filesystem::u8path(file.getFullPathName().toStdString());
}

inline void require(bool passed,const char* message)
{
    if(!passed)throw std::runtime_error(message);
}

inline void serve(const juce::File& directory,opendaw::engine::AudioEngine& engine,opendaw::control::CommandService& commands)
{
    using namespace opendaw;
    require(directory.isDirectory(),"Existing isolated DSP QA directory required");
    bridge::Bridge endpoint(commands,path(directory.getChildFile("identity.json")));
    bridge::Policy policy;
    policy.enabled=policy.allowEdit=policy.allowExternal=policy.sessionGate=true;
    policy.directory=path(directory);
    policy.writeMode=2;
    endpoint.setPolicy(policy);
    require(endpoint.policy().enabled,"Start an isolated MCP endpoint");
    require(endpoint.startMcpAccessPingListener(),"Reserve the QA bridge's isolated readiness channel");

    juce::DocumentWindow main("OpenDAW DSP MCP QA",juce::Colours::black,0);
    auto* editor=new ui::MainComponent(commands,path(directory.getChildFile("workspace.pref")));
    main.setContentOwned(editor,false);
    main.centreWithSize(1180,720);
    main.setVisible(true);
    auto* indicator=dynamic_cast<juce::TextButton*>(editor->findChildWithID("dsp.indicator"));
    require(indicator!=nullptr,"Find the production status indicator");
    const auto find=[](auto&& self,juce::Component& parent,const juce::String& id)->juce::Component*
    {
        if(parent.getComponentID()==id)return &parent;
        for(auto* child:parent.getChildren())
            if(auto* found=self(self,*child,id))return found;
        return nullptr;
    };
    const auto dialog=[&](const char* id)->juce::DialogWindow*
    {
        auto& desktop=juce::Desktop::getInstance();
        for(int i=0;i<desktop.getNumComponents();++i)
            if(auto* window=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i)))
                if(auto* content=window->getContentComponent())
                    if(find(find,*content,id))return window;
        return nullptr;
    };
    const auto settings=[&]()
    {
        if(auto* existing=dialog("dsp.tab.settings"))return existing;
        const auto menu=editor->getMenuForIndex(8,editor->getMenuBarNames()[8]);
        for(juce::PopupMenu::MenuItemIterator item(menu);item.next();)
            if(item.getItem().text==ui::l10n::tr("options.audio").render())
            {
                if(item.getItem().action)item.getItem().action();
                else editor->menuItemSelected(item.getItem().itemID,8);
                break;
            }
        auto* opened=dialog("dsp.tab.settings");
        require(opened!=nullptr,"Open the regular Audio Settings dialog");
        auto* tab=dynamic_cast<juce::Button*>(find(find,*opened->getContentComponent(),"dsp.tab.settings"));
        require(tab && tab->onClick,"Find the DSP tab");
        tab->onClick();
        return opened;
    };

    std::ofstream trace;
    std::uint64_t lastGuiUs{}, worstGuiUs{}, guiPulses{};
    engine.clusterStream().enableQaTrace();
    const auto input=directory.getChildFile("control.txt");
    require(directory.getChildFile("ready.txt").replaceWithText(endpoint.epoch()),"Publish fixture readiness");
    const auto until=std::chrono::steady_clock::now()+std::chrono::minutes(20);
    while(std::chrono::steady_clock::now()<until)
    {
        endpoint.pump();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(3);
        if(trace.is_open())
        {
            engine.clusterStream().drainQaTrace(trace);
            const auto now=engine::AudioEngine::transportMicroseconds();
            if(lastGuiUs)worstGuiUs=std::max(worstGuiUs,now-lastGuiUs);
            lastGuiUs=now;
            ++guiPulses;
        }
        if(!input.existsAsFile())continue;
        const auto command=input.loadFileAsString().trim();
        if(!input.deleteFile())continue;
        const auto action=command.upToFirstOccurrenceOf(" ",false,false);
        const auto value=command.fromFirstOccurrenceOf(" ",false,false);
        if(action=="stop")break;
        bool accepted=true;
        if(action=="approve" || action=="reject")
            accepted=endpoint.decideMcpOperation(value,action=="approve");
        else if(action=="music-profile")
            accepted=endpoint.grantMcpProfile(value,2,31,0,false,false);
        else if(action=="readonly-profile")
            accepted=endpoint.grantMcpProfile(value,1,0,0,false,false);
        else if(action=="monitor")
        {
            if(value=="open" && !dialog("dsp.history"))indicator->onClick();
            if(value=="close")if(auto* window=dialog("dsp.history"))window->closeButtonPressed();
        }
        else if(action=="gui-offline-auto")
        {
            auto* view=settings()->getContentComponent();
            auto* offline=dynamic_cast<juce::ComboBox*>(find(find,*view,"dsp.offline.mode"));
            auto* apply=dynamic_cast<juce::TextButton*>(find(find,*view,"dsp.apply"));
            require(offline && apply,"Find real offline DSP controls");
            offline->setSelectedId(2,juce::sendNotificationSync);
            apply->onClick();
        }
        else if(action=="gui-state")
        {
            auto* view=settings()->getContentComponent();
            auto* realtime=dynamic_cast<juce::ComboBox*>(find(find,*view,"dsp.realtime.mode"));
            auto* monitor=dialog("dsp.history");
            auto* state=monitor?dynamic_cast<juce::Label*>(find(find,*monitor->getContentComponent(),"dsp.monitor.state")):nullptr;
            require(directory.getChildFile("gui-state.json").replaceWithText(juce::JSON::toString(bridge::object({
                {"settings_realtime_mode",realtime?realtime->getText():juce::String{}},{"statusbar",indicator->getButtonText()},
                {"monitor",state?state->getText():juce::String{}}}))),"Save GUI proof");
        }
        else if(action=="settings-close")
        {if(auto* window=dialog("dsp.tab.settings"))window->closeButtonPressed();}
        else if(action=="trace-begin")
        {
            require(!trace.is_open() && value.isNotEmpty() && value.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789-"),"Safe fixture trace name");
            std::ofstream discarded(path(directory.getChildFile("warmup.csv")));
            engine.clusterStream().drainQaTrace(discarded);
            trace.open(path(directory.getChildFile(value+".csv")));
            require(bool(trace),"Open trace artifact");
            trace<<"start,"<<engine::AudioEngine::transportMicroseconds()<<'\n';
            lastGuiUs=worstGuiUs=guiPulses=0;
        }
        else if(action=="trace-end")
        {
            require(trace.is_open() && value.isNotEmpty() && value.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789-"),"Active fixture trace");
            trace<<"end,"<<engine::AudioEngine::transportMicroseconds()<<'\n';
            engine.clusterStream().drainQaTrace(trace);
            trace.close();
            require(directory.getChildFile(value+"-gui.json").replaceWithText(juce::JSON::toString(bridge::object({
                {"pulses",bridge::id(guiPulses)},{"worst_gap_us",bridge::id(worstGuiUs)}}))),"Save GUI heartbeat evidence");
        }
        else accepted=false;
        require(directory.getChildFile("control-result.txt").replaceWithText(accepted?"ok":"denied"),"Return QA owner decision");
    }
    endpoint.shutdown();
}
}

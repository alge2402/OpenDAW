#include <opendaw/ui/ArrangerView.h>
#include <opendaw/bridge/Protocol.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>

namespace opendaw::ui
{
namespace
{
juce::File preferenceFile(const std::filesystem::path& path)
{const auto bytes=path.u8string();return juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.c_str())));}
}
juce::Identifier ArrangerView::automationKey(model::ObjectId id) const
{return automationProjectKey_+":"+juce::String(id);}
void ArrangerView::prepareAutomationIdentity()
{
    const auto generation=commands_.projectGeneration();const bool changed=automationGeneration_!=generation;
    auto key=juce::String::fromUTF8(commands_.clusterProject()->identity.songId.c_str());
    if(key.isEmpty())
    {
        const auto path=commands_.snapshot().filePath.lexically_normal();
        if(!path.empty())
        {
            const auto bytes=path.u8string();auto text=juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.c_str()));
           #if JUCE_WINDOWS
            text=text.toLowerCase();
           #endif
            key=juce::SHA256(text.toRawUTF8(),text.getNumBytesAsUTF8()).toHexString();
        }
        else key=changed || automationProjectKey_.isEmpty()?juce::Uuid().toString():automationProjectKey_;
    }
    // Legacy local documents can have no song UUID. Their path hash gives
    // stable local presentation without modifying the project or its format.
    // Unsaved documents receive a private per-generation presentation UUID.
    bool migrated{};
    if(!changed && key!=automationProjectKey_ && automationPreferences_.isObject())
    {
        for(const auto& track:tracks_)
        {
            const auto previous=automationPreferences_[automationKey(track.info.id)];
            if(previous.isObject()){automationPreferences_.getDynamicObject()->setProperty(juce::Identifier(key+":"+juce::String(track.info.id)),previous.clone());migrated=true;}
        }
    }
    automationProjectKey_=std::move(key);
    if(changed){automationGeneration_=generation;automationPanels_.clear();}
    if(migrated)saveAutomationPreference();
}
int ArrangerView::trackTop(std::size_t row) const
{return row<rowOffsets_.size()?rowOffsets_[row]:static_cast<int>(row)*rowHeight;}
bool ArrangerView::automationExpanded(model::ObjectId id) const
{
    const auto state=automationPreferences_[automationKey(id)];if(state.isObject())return bool(state["open"]);
    const auto info=commands_.channelAutomation(id);return info.result.ok() && std::any_of(info.info.visible.begin(),info.info.visible.end(),[](bool v){return v;});
}
void ArrangerView::setAutomationPreference(std::filesystem::path path)
{
    automationPreference_=std::move(path);automationPreferences_=bridge::object({});
    if(!automationPreference_.empty())
    {
        const auto file=preferenceFile(automationPreference_);juce::var value;
        if(file.existsAsFile() && file.getSize()<=60000 && bridge::decode(file.loadFileAsString(),value) && value.isObject())
        {
            int count=0;for(const auto& p:value.getDynamicObject()->getProperties())
            {
                if(++count>512)break;const auto key=p.name.toString();const auto& v=p.value;
                if(key.length()>96 || !key.containsOnly("0123456789abcdefABCDEF-:") || !v.isObject() || !v["open"].isBool() || !v["height"].isInt())continue;
                auto row=bridge::object({{"open",bool(v["open"])},{"height",std::clamp(int(v["height"]),200,900)},{"plugins",bool(v["plugins"])}});
                for(const auto* lane:{"volume","pan","mute"})row.getDynamicObject()->setProperty(lane,v[lane].isBool()?bool(v[lane]):juce::String(lane)!="mute");
                automationPreferences_.getDynamicObject()->setProperty(p.name,row);
            }
        }
    }
    automationPanels_.clear();updateScrollbars();repaint();
}
void ArrangerView::saveAutomationPreference()
{
    if(automationPreference_.empty())return;
    auto* values=automationPreferences_.getDynamicObject();if(!values)return;
    while(values->getProperties().size()>512)values->removeProperty(values->getProperties().getName(0));
    const auto file=preferenceFile(automationPreference_);if(file.getParentDirectory().createDirectory().failed())return;
    juce::TemporaryFile temporary(file);
    if(!temporary.getFile().replaceWithText(juce::JSON::toString(automationPreferences_),false,false,"\n") || !temporary.overwriteTargetFileWithTemporary())
        diagnostics::record("ui","AUTOMATION_PREFERENCE_SAVE_FAILED");
}
void ArrangerView::setAutomationExpanded(model::ObjectId id,bool open)
{
    if(!id || !commands_.channelAutomation(id).result.ok())return;
    if(!automationPreferences_.isObject())automationPreferences_=bridge::object({});
    const auto key=automationKey(id);auto state=automationPreferences_[key];
    if(!state.isObject())state=bridge::object({{"height",280},{"volume",true},{"pan",true},{"mute",false},{"plugins",false}});
    state.getDynamicObject()->setProperty("open",open);automationPreferences_.getDynamicObject()->setProperty(key,state);
    saveAutomationPreference();updateScrollbars();repaint();
}
void ArrangerView::setAutomationHeight(model::ObjectId id,int height)
{
    if(!automationPreferences_[automationKey(id)].isObject())setAutomationExpanded(id,true);
    auto state=automationPreferences_[automationKey(id)];if(!state.isObject())return;
    state.getDynamicObject()->setProperty("height",std::clamp(height,200,900));saveAutomationPreference();updateScrollbars();repaint();
}
juce::Rectangle<int> ArrangerView::automationBounds(model::ObjectId id) const
{const auto at=automationPanels_.find(id);return at==automationPanels_.end()?juce::Rectangle<int>{}:at->second->getBounds().translated(0,timeline().getY());}
void ArrangerView::updateAutomationPanels()
{
    const auto present=[&](model::ObjectId id){return std::any_of(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.info.id==id;});};
    std::erase_if(automationPanels_,[&](const auto& p){return !present(p.first) || !automationExpanded(p.first);});
    std::erase_if(automationToggles_,[&](const auto& p){return !present(p.first);});
    automationViewport_.setBounds(0,timeline().getY(),getWidth()-scrollbarSize,timeline().getHeight());
    for(std::size_t n=0;n<tracks_.size();++n)
    {
        const auto id=tracks_[n].info.id;const auto open=automationExpanded(id);const auto top=trackTop(n)-juce::roundToInt(scrollY_);
        auto& toggle=automationToggles_[id];
        if(!toggle)
        {
            toggle=std::make_unique<l10n::TextButton>("A");toggle->setTooltip(l10n::tr("hotfix.automation.toggle"));
            toggle->onClick=[this,id]{setAutomationExpanded(id,!automationExpanded(id));};addAndMakeVisible(*toggle);
        }
        toggle->setToggleState(open,juce::dontSendNotification);toggle->setBounds(trackWidth-27,timeline().getY()+top+2,23,19);
        toggle->setVisible(top>=0 && top+21<=timeline().getHeight());toggle->toFront(false);
        if(!open)continue;
        auto state=automationPreferences_[automationKey(id)];auto& panel=automationPanels_[id];
        if(!panel)
        {
            panel=std::make_unique<AutomationPanel>(commands_);auto* pointer=panel.get();automationViewport_.addAndMakeVisible(*panel);
            panel->view.onWheel=[this](const auto& event,const auto& wheel){mouseWheelMove(event.getEventRelativeTo(this),wheel);};
            panel->view.onCommand=[this](const control::Command& command){return send(command);};
            panel->view.onClose=[safe=juce::Component::SafePointer<ArrangerView>(this),id]{juce::MessageManager::callAsync([safe,id]{if(safe)safe->setAutomationExpanded(id,false);});};
            panel->grip.onBegin=[this,id,pointer]{pointer->resizeStart=automationPreferences_[automationKey(id)]["height"].isInt()?int(automationPreferences_[automationKey(id)]["height"]):280;};
            panel->grip.onResize=[this,id,pointer](int delta,bool end)
            {
                auto state=automationPreferences_[automationKey(id)];if(!state.isObject()){setAutomationExpanded(id,true);state=automationPreferences_[automationKey(id)];}
                state.getDynamicObject()->setProperty("height",std::clamp(pointer->resizeStart-delta,200,900));
                updateScrollbars();repaint();if(end)saveAutomationPreference();
            };
            panel->view.onInlineViewChanged=[this,id](std::array<bool,3> visible,bool plugins)
            {
                auto state=automationPreferences_[automationKey(id)];if(!state.isObject()){setAutomationExpanded(id,true);state=automationPreferences_[automationKey(id)];}
                int at=0;for(const auto* key:{"volume","pan","mute"})state.getDynamicObject()->setProperty(key,visible[std::size_t(at++)]);
                state.getDynamicObject()->setProperty("plugins",plugins);if(plugins && int(state["height"])<360)state.getDynamicObject()->setProperty("height",360);
                saveAutomationPreference();updateScrollbars();repaint();
            };
        }
        const auto height=state["height"].isInt()?std::clamp(int(state["height"]),200,900):280;
        std::array<bool,3> visible{true,true,false};int i=0;for(const auto* key:{"volume","pan","mute"}){if(state[key].isBool())visible[std::size_t(i)]=bool(state[key]);++i;}
        panel->setBounds(0,top+rowHeight,getWidth()-scrollbarSize,height);
        panel->view.configureInline(id,visible,bool(state["plugins"]));panel->view.setTimelineScale(pixelsPerQuarter);panel->view.setTimeline(viewStart_);
    }
}
}

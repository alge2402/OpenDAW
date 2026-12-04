#include <opendaw/ui/Localization.h>
#include <opendaw/ui/RemotePluginControl.h>
#include <opendaw/bridge/HostResources.h>
#include <opendaw/ui/Theme.h>
#include "RemoteEditorView.h"
#include <algorithm>
namespace opendaw::ui
{
using bridge::Json;using bridge::object;using bridge::id;
struct RemotePluginControl::Impl
{
    RemotePluginControl& owner;bridge::cluster::HostResources& resources;juce::String host,request,pendingOp,slotSignature,parameterSignature,presetSignature,pointSignature;std::uint64_t minFeedbackRevision{};
    model::ObjectId slot{};std::vector<model::ObjectId> slots,pointIds;std::vector<Json> parameters,presets;bool autoEditorPending{};
    l10n::ComboBox slotBox,parameterBox,presetBox,pointsBox;
    juce::Slider value;l10n::ToggleButton bypass{"Bypass"};l10n::TextButton remove{"Entfernen"},apply{"Parameter setzen"},putPoint{"Punkt setzen"},deletePoint{l10n::tr("automation.delete_point")},savePreset{"Preset speichern"},loadPreset{"Preset laden"},refresh{l10n::tr("remote.feedback")},editor{"Remote-Fenster"};
    l10n::TextEditor tick,presetName;l10n::Label status,title;bool syncing{},valueDirty{},initialSlot{true};unsigned polls{};
    std::vector<std::unique_ptr<juce::DocumentWindow>> viewers;
    Impl(RemotePluginControl& o,bridge::cluster::HostResources& r):owner(o),resources(r)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&slotBox,&parameterBox,&presetBox,&pointsBox,&value,&bypass,&remove,&apply,&putPoint,&deletePoint,&savePreset,&loadPreset,&refresh,&editor,&tick,&presetName,&status,&title})owner.addAndMakeVisible(c);
        title.setText(l10n::tr("remote.instances_heading"),juce::dontSendNotification);
        value.setRange(0,1,.0001);value.setTextBoxStyle(juce::Slider::TextBoxRight,false,85,24);
        tick.setText("0");tick.setInputRestrictions(12,"0123456789");tick.setTextToShowWhenEmpty("Tick",theme::muted);presetName.setTextToShowWhenEmpty(l10n::tr("remote.preset_name").render(),theme::muted);
        slotBox.onChange=[this]
        {
            if(syncing)return;const auto at=slotBox.getSelectedId()-1;slot=at>=0 && at<int(slots.size())?slots[std::size_t(at)]:0;initialSlot=false;valueDirty=false;parameterSignature.clear();pointSignature.clear();presetSignature.clear();requestFeedback(true);
        };
        parameterBox.onChange=[this]
        {
            if(syncing)return;const auto at=parameterBox.getSelectedId()-1;if(at>=0 && at<int(parameters.size()))value.setValue(double(parameters[std::size_t(at)]["value"]),juce::dontSendNotification);
            valueDirty=false;pointSignature.clear();requestPoints();
        };
        apply.onClick=[this]{auto action=base("pluginParameter");action.getDynamicObject()->setProperty("value",value.getValue());issue(action);};
        value.onValueChange=[this]{if(!syncing)valueDirty=true;};
        bypass.onClick=[this]{if(syncing)return;auto action=base("pluginBypass");action.getDynamicObject()->setProperty("enabled",!bypass.getToggleState());issue(action);};
        remove.onClick=[this]{issue(base("pluginRemove"));};
        putPoint.onClick=[this]{auto action=base("pluginAutomationPut");action.getDynamicObject()->setProperty("tick",tick.getText());action.getDynamicObject()->setProperty("value",value.getValue());issue(action);};
        deletePoint.onClick=[this]{const auto at=pointsBox.getSelectedId()-1;if(at<0 || at>=int(pointIds.size()))return;auto action=base("pluginAutomationDelete");action.getDynamicObject()->setProperty("point",id(pointIds[std::size_t(at)]));issue(action);};
        savePreset.onClick=[this]{auto action=base("pluginPresetSave");action.getDynamicObject()->setProperty("name",presetName.getText().trim());issue(action);};
        loadPreset.onClick=[this]{const auto at=presetBox.getSelectedId()-1;if(at<0 || at>=int(presets.size()))return;auto action=base("pluginPresetLoad");action.getDynamicObject()->setProperty("preset",presets[std::size_t(at)]["id"]);issue(action);};
        refresh.onClick=[this]{requestFeedback(true);};editor.onClick=[this]{std::erase_if(viewers,[](const auto& window){return !window->isVisible();});if(viewers.size()<4)issue(base("pluginEditorOpen"));};
        editor.setTooltip(l10n::tr("remote.editor_hint"));
    }
    juce::String parameter() const
    {const auto at=parameterBox.getSelectedId()-1;return at>=0 && at<int(parameters.size())?parameters[std::size_t(at)]["id"].toString():juce::String{};}
    juce::String parameterType() const{return "parameters:"+id(slot).toString();}
    juce::String pointType() const{return "automation:"+id(slot).toString()+":"+parameter();}
    juce::String feedbackType() const{return "parameter:"+id(slot).toString()+":"+parameter();}
    Json base(const char* op) const{return object({{"op",op},{"slot",id(slot)},{"parameter",parameter()}});}
    void issue(const Json& action)
    {
        if(host.isEmpty() || !slot || !request.isEmpty())return;
        pendingOp=action["op"].toString();request=resources.command(host,action);status.setText(request.isEmpty()?l10n::tr("remote.stale_revision").render():"Befehl wartet auf Zielhost...",juce::dontSendNotification);
    }
    void requestPoints(){if(slot && parameter().isNotEmpty())(void)resources.refresh(host,pointType());}
    void requestFeedback(bool parametersToo)
    {
        if(host.isEmpty())return;
        for(const auto* type:{"tracks","slots","plugin-presets"})(void)resources.refresh(host,type);
        if(slot && parametersToo)(void)resources.refresh(host,parameterType());requestPoints();
    }
    void poll()
    {
        if(host.isEmpty())return;
        if(++polls%4==0 && request.isEmpty())requestFeedback(false);
        const auto scope=resources.catalog(host,"tracks"),catalog=resources.catalog(host,"slots"),rows=catalog["rows"];
        const auto next=bridge::encode(rows)+catalog["online"].toString();
        if(next!=slotSignature)
        {
            syncing=true;slotSignature=next;slots.clear();slotBox.clear(juce::dontSendNotification);
            if(rows.isArray())for(const auto& row:*rows.getArray())
            {
                std::uint64_t id{};if(!bridge::unsignedId(row["id"],id))continue;slots.push_back(id);slotBox.addItem(row["name"].toString()+" | Kanal "+row["channel"].toString()+" | "+(bool(row["loaded"])?"geladen":row["error"].toString()),int(slots.size()));
                if(id==slot){slotBox.setSelectedId(int(slots.size()),juce::dontSendNotification);bypass.setToggleState(!bool(row["enabled"]),juce::dontSendNotification);}
            }
            if(std::find(slots.begin(),slots.end(),slot)==slots.end()){slot=initialSlot && !slots.empty()?slots.front():0;if(slot){initialSlot=false;slotBox.setSelectedId(1,juce::dontSendNotification);}parameterSignature.clear();pointSignature.clear();presetSignature.clear();if(slot)(void)resources.refresh(host,parameterType());}
            syncing=false;
        }
        const auto params=slot?resources.catalog(host,parameterType())["rows"]:Json();
        const auto pSignature=bridge::encode(params);
        if(pSignature!=parameterSignature && !bool(slot?resources.catalog(host,parameterType())["busy"]:Json()))
        {
            const auto selected=parameter();syncing=true;parameters.clear();parameterBox.clear(juce::dontSendNotification);parameterSignature=pSignature;
            if(params.isArray())for(const auto& p:*params.getArray()){parameters.push_back(p);parameterBox.addItem(p["name"].toString(),int(parameters.size()));if(p["id"].toString()==selected)parameterBox.setSelectedId(int(parameters.size()),juce::dontSendNotification);}
            if(!parameterBox.getSelectedId() && !parameters.empty())parameterBox.setSelectedId(1,juce::dontSendNotification);
            const auto at=parameterBox.getSelectedId()-1;if(!valueDirty && !value.isMouseButtonDown() && at>=0 && at<int(parameters.size()))value.setValue(double(parameters[std::size_t(at)]["value"]),juce::dontSendNotification);syncing=false;requestPoints();
        }
        const auto pointRows=slot && parameter().isNotEmpty()?resources.catalog(host,pointType())["rows"]:Json();const auto pointNext=bridge::encode(pointRows);
        if(pointNext!=pointSignature)
        {
            const auto oldIndex=pointsBox.getSelectedId()-1;const auto oldPoint=oldIndex>=0 && oldIndex<int(pointIds.size())?pointIds[std::size_t(oldIndex)]:model::ObjectId{};
            pointSignature=pointNext;pointIds.clear();pointsBox.clear(juce::dontSendNotification);
            if(pointRows.isArray())for(const auto& p:*pointRows.getArray()){std::uint64_t id{};if(!bridge::unsignedId(p["id"],id))continue;pointIds.push_back(id);pointsBox.addItem("Tick "+p["tick"].toString()+" = "+p["value"].toString(),int(pointIds.size()));if(id==oldPoint)pointsBox.setSelectedId(int(pointIds.size()),juce::dontSendNotification);}
        }
        const auto feedback=slot && parameter().isNotEmpty()?resources.catalog(host,feedbackType()):Json();
        std::uint64_t feedbackRevision{};
        if(!valueDirty && !value.isMouseButtonDown() && request.isEmpty() && bridge::unsignedId(feedback["revision"],feedbackRevision) && feedbackRevision>=minFeedbackRevision && !bool(feedback["busy"]) && feedback["rows"].isArray() && feedback["rows"].size()==1 && feedback["rows"][0]["id"].toString()==parameter())
            value.setValue(double(feedback["rows"][0]["value"]),juce::dontSendNotification);
        const auto presetRows=resources.catalog(host,"plugin-presets")["rows"];const auto presetNext=id(slot).toString()+":"+bridge::encode(presetRows);
        if(presetNext!=presetSignature)
        {
            const auto oldIndex=presetBox.getSelectedId()-1;const auto old=oldIndex>=0 && oldIndex<int(presets.size())?presets[std::size_t(oldIndex)]["id"].toString():juce::String{};
            presetSignature=presetNext;presets.clear();presetBox.clear(juce::dontSendNotification);
            juce::String key; if(rows.isArray())for(const auto& row:*rows.getArray())if(row["id"].toString()==id(slot).toString())key=row["key"].toString();
            if(presetRows.isArray())for(const auto& p:*presetRows.getArray())if(p["key"].toString()==key){presets.push_back(p);presetBox.addItem(p["name"].toString()+" ["+p["id"].toString().substring(0,6)+"]",int(presets.size()));if(p["id"].toString()==old)presetBox.setSelectedId(int(presets.size()),juce::dontSendNotification);}if(!presetBox.getSelectedId() && !presets.empty() && old.isEmpty())presetBox.setSelectedId(1,juce::dontSendNotification);
        }
        if(request.isNotEmpty())
        {
            const auto result=resources.operation(request);const auto state=result["state"].toString();if(state.isNotEmpty() && state!="pending")
            {
                status.setText(state=="assigned"?juce::String::fromUTF8("Zielhost bestätigt | ")+result["loadState"].toString():result["error"].toString(),juce::dontSendNotification);
                if(state=="assigned")bridge::unsignedId(result["revision"],minFeedbackRevision);
                if(state=="assigned" && pendingOp=="pluginEditorOpen" && result["editor"].isString())
                    if(auto viewer=createRemoteEditorViewer(resources,host,result["editor"].toString(),result["editorSession"].toString(),slot))viewers.push_back(std::move(viewer));
                request.clear();valueDirty=false;slotSignature.clear();presetSignature.clear();pointSignature.clear();
                const bool all=pendingOp=="pluginPresetLoad";if(all)parameterSignature.clear();requestFeedback(all);
            }
        }
        const bool online=host==resources.localNode() || bool(scope["online"]);const bool enabled=online && !bool(scope["busy"]) && request.isEmpty() && slot;
        for(auto* c:std::initializer_list<juce::Component*>{&parameterBox,&value,&bypass,&remove,&apply,&putPoint,&deletePoint,&savePreset,&loadPreset,&presetBox,&presetName,&tick,&pointsBox})c->setEnabled(enabled);
        slotBox.setEnabled(online && request.isEmpty());refresh.setEnabled(online);if(!online)status.setText("Host offline | Steuerung gesperrt",juce::dontSendNotification);
        editor.setEnabled(enabled && viewers.size()<4);
        if(enabled && autoEditorPending && viewers.size()<4){autoEditorPending=false;issue(base("pluginEditorOpen"));}
        if(online && request.isEmpty() && slot && parameter().isNotEmpty())(void)resources.refresh(host,feedbackType());
    }
};
RemotePluginControl::RemotePluginControl(bridge::cluster::HostResources& r):impl_(std::make_unique<Impl>(*this,r)){startTimerHz(2);}
RemotePluginControl::~RemotePluginControl(){stopTimer();}
void RemotePluginControl::selectHost(juce::String host)
{
    auto& s=*impl_;if(s.host==host)return;s.host=std::move(host);s.slot=0;s.minFeedbackRevision=0;s.initialSlot=true;s.valueDirty=false;s.slots.clear();s.parameters.clear();s.slotSignature.clear();s.parameterSignature.clear();s.pointSignature.clear();s.presetSignature.clear();s.request.clear();s.requestFeedback(true);s.poll();
}
void RemotePluginControl::selectSlot(std::uint64_t id){auto& s=*impl_;s.slot=id;s.initialSlot=false;s.autoEditorPending=s.resources.preferences().autoOpen;s.slotSignature.clear();s.parameterSignature.clear();s.presetSignature.clear();s.pointSignature.clear();s.requestFeedback(true);}
void RemotePluginControl::refresh(){impl_->requestFeedback(true);}
void RemotePluginControl::timerCallback(){impl_->poll();}
void RemotePluginControl::paint(juce::Graphics& g){g.fillAll(theme::panel);g.setColour(theme::line);g.drawRect(getLocalBounds());}
void RemotePluginControl::resized()
{
    auto& s=*impl_;auto r=getLocalBounds().reduced(8);s.title.setBounds(r.removeFromTop(24));auto line=r.removeFromTop(32);s.editor.setBounds(line.removeFromRight(150).reduced(2));s.remove.setBounds(line.removeFromRight(110).reduced(2));s.bypass.setBounds(line.removeFromRight(100));s.slotBox.setBounds(line.reduced(2));
    line=r.removeFromTop(32);s.apply.setBounds(line.removeFromRight(155).reduced(2));s.value.setBounds(line.removeFromRight(std::min(260,line.getWidth()/2)).reduced(2));s.parameterBox.setBounds(line.reduced(2));
    line=r.removeFromTop(32);s.deletePoint.setBounds(line.removeFromRight(145).reduced(2));s.putPoint.setBounds(line.removeFromRight(135).reduced(2));s.tick.setBounds(line.removeFromRight(110).reduced(2));s.pointsBox.setBounds(line.reduced(2));
    line=r.removeFromTop(32);s.loadPreset.setBounds(line.removeFromRight(130).reduced(2));s.presetBox.setBounds(line.removeFromRight(std::min(220,line.getWidth()/2)).reduced(2));s.savePreset.setBounds(line.removeFromRight(150).reduced(2));s.presetName.setBounds(line.reduced(2));
    line=r.removeFromTop(32);s.refresh.setBounds(line.removeFromRight(150).reduced(2));s.status.setBounds(line);
}
}

#pragma once
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/Localization.h>
#include <algorithm>

namespace opendaw::ui
{
// Read-only projection of measured byte counts. The message thread polls at 10 Hz.
class ClusterTransferView final:public juce::Component
{
public:
    explicit ClusterTransferView(bridge::Bridge& bridge):bridge_(bridge)
    {
        addAndMakeVisible(title_);addAndMakeVisible(detail_);addAndMakeVisible(pause_);
        title_.setFont(juce::FontOptions(13));detail_.setFont(juce::FontOptions(12));
        pause_.onClick=[this]{paused_=!paused_;bridge_.clusterMasterSync().pauseAssetTransfers(paused_);pause_.setButtonText(paused_?"Fortsetzen":"Pausieren");};
        setName("Cluster-Dateifortschritt");
    }
    void poll()
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();if(now-lastPoll_<100)return;lastPoll_=now;
        const auto rows=bridge_.clusterAssetProgress();
        if(rows.size()==0 && !showing_)return;
        std::uint64_t bytes{},total{};unsigned count{};double speed{};bool error{},active{};juce::String name,state,source,target;
        if(rows.isArray())for(const auto& row:*rows.getArray())
        {
            std::uint64_t n{},size{};if(!bridge::unsignedId(row["bytes"],n) || !bridge::unsignedId(row["total"],size))continue;
            // Local preparation is shown until a network operation for the same bytes exists.
            bool network{};if(row["direction"].toString()=="import" || row["direction"].toString()=="check")for(const auto& other:*rows.getArray())if(other["direction"].toString()=="send" || other["direction"].toString()=="receive")network=true;
            if(network)continue;
            bytes+=n;total+=size;++count;speed+=double(row["bytesPerSecond"]);
            const auto phase=row["state"].toString();error|=phase=="error";active|=phase!="complete" && phase!="error";
            if(name.isEmpty() || phase!="complete"){name=row["name"].toString();state=phase;source=row["source"].toString();target=row["target"].toString();}
        }
        showing_=count!=0;error_=error;fraction_=total?std::clamp(double(bytes)/total,0.,1.):0.;
        const auto host=[&](const juce::String& id)
        {
            if(id==bridge_.localNodeId())return juce::SystemStats::getComputerName();
            const auto nodes=bridge_.clusterStatus()["nodes"];if(nodes.isArray())for(const auto& node:*nodes.getArray())if(node["nodeId"].toString()==id && node["name"].toString().isNotEmpty())return node["name"].toString();
            return id.substring(0,12);
        };
        const auto phase=state=="preparing"?"Vorbereiten":state=="missing"?"Fehlend - Nachladen":state=="transferring"?juce::String::fromUTF8("Übertragen"):state=="verifying"?juce::String::fromUTF8("Prüfen"):state=="paused"?"Pausiert":state=="error"?"Fehler":"Fertig";
        title_.setText(juce::String("Audio / Cluster-Dateien: ")+host(source)+juce::String::fromUTF8(" \xe2\x86\x92 ")+host(target)+" | "+phase,juce::dontSendNotification);
        detail_.setText(name+(count>1?" | "+juce::String(count)+juce::String::fromUTF8(" Vorgänge"):"")+" | "+juce::String(fraction_*100,0)+" % | "+juce::String(bytes/1048576.,2)+" / "+juce::String(total/1048576.,2)+" MiB | "+juce::String(speed/1048576.,2)+" MiB/s",juce::dontSendNotification);
        pause_.setEnabled(active);repaint();
    }
    bool showing() const{return showing_;}
    void resized() override{auto r=getLocalBounds();pause_.setBounds(r.removeFromRight(105).reduced(4,12));title_.setBounds(r.removeFromTop(24));detail_.setBounds(r.removeFromTop(26));}
    void paint(juce::Graphics& g) override
    {auto bar=getLocalBounds().removeFromBottom(7).toFloat();g.setColour(theme::panel.brighter(.15f));g.fillRoundedRectangle(bar,3);g.setColour(error_?juce::Colours::orangered:juce::Colour(0xff63b7df));g.fillRoundedRectangle(bar.withWidth(bar.getWidth()*float(fraction_)),3);}
private:
    bridge::Bridge& bridge_;juce::Label title_,detail_;juce::TextButton pause_{"Pausieren"};
    bool showing_{},paused_{},error_{};double fraction_{},lastPoll_{};
};
}

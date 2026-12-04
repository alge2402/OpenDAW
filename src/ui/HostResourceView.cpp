#include <opendaw/ui/HostResourceView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/RemotePluginControl.h>
#include <opendaw/bridge/Bridge.h>
#include <fstream>
#include <set>

namespace opendaw::ui
{
using bridge::Json;using bridge::object;using bridge::id;
struct HostResourceView::Impl
{
    HostResourceView& owner;bridge::Bridge& bridge;control::CommandService& commands;juce::String type,selectedHost,targetHost,request,requestOp,lastResult,signature;double lastScanRefresh{};
    juce::ComboBox hosts,targets;juce::Label hostLabel,targetLabel,status,legend;
    juce::TextEditor search;juce::TextButton refresh{"Aktualisieren"},sources{"Quellen..."},scan{"Lokal scannen"},exportButton{"CSV exportieren..."},assign{"Instrument zuweisen"};
    juce::ListBox list;std::vector<Json> rows;std::vector<model::ObjectId> tracks;
    std::vector<std::pair<juce::String,juce::String>> peers;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<RemotePluginControl> pluginControls;
    Impl(HostResourceView& o,bridge::Bridge& b,control::CommandService& c,juce::String t):owner(o),bridge(b),commands(c),type(std::move(t))
    {
        for(auto* component:std::initializer_list<juce::Component*>{&hosts,&targets,&hostLabel,&targetLabel,&status,&legend,&search,&refresh,&sources,&scan,&exportButton,&assign,&list})owner.addAndMakeVisible(component);
        list.setRowHeight(48);list.setColour(juce::ListBox::backgroundColourId,theme::panel);
        const bool plugins=type=="plugins";
        hostLabel.setText(plugins?"Plugins von:":"Instrumente von:",juce::dontSendNotification);
        if(plugins){pluginControls=std::make_unique<RemotePluginControl>(resources());owner.addAndMakeVisible(*pluginControls);sources.setVisible(false);exportButton.setVisible(false);assign.setButtonText(juce::String::fromUTF8("Plugin hinzufügen"));scan.setButtonText("Auf Host scannen");}
        search.setTextToShowWhenEmpty(plugins?"Pluginname oder Hersteller suchen":"Name, Kategorie, Datei oder Preset suchen",theme::muted);
        legend.setText(plugins?juce::String::fromUTF8("VST3-Instanzen, Plugin-Binaries und Zustandspresets bleiben auf ihrem Host. Native Scan-/Ladefehler werden zurückgemeldet."):juce::String::fromUTF8("Bank und Programm stammen aus der SoundFont. Dateien und Klangerzeugung bleiben auf dem ausgewählten Host."),juce::dontSendNotification);legend.setColour(juce::Label::textColourId,theme::muted);
        selectedHost=resources().localNode();rebuildHosts();
        hosts.onChange=[this]
        {
            const auto at=hosts.getSelectedId()-1;if(at<0 || at>=int(peers.size()))return;
            selectedHost=peers[std::size_t(at)].first;targetHost.clear();lastResult.clear();signature.clear();refreshCatalogs();
        };
        search.onTextChange=[this]{signature.clear();poll();};
        refresh.onClick=[this]{lastResult.clear();refreshCatalogs();};
        scan.onClick=[this]
        {
            if(type=="plugins"){requestOp="pluginScan";request=resources().command(selectedHost,object({{"op","pluginScan"}}));lastResult=request.isEmpty()?"Hostrevision nicht aktuell; Aktualisieren":"Scan auf Zielhost angefordert";}
            else{const auto error=resources().scanSoundFonts();if(error.isNotEmpty())lastResult=error;}
            signature.clear();
        };
        sources.onClick=[this]{chooseSource();};
        assign.onClick=[this]
        {
            const auto row=list.getSelectedRow(),target=targets.getSelectedId()-1;
            if(row<0 || row>=int(rows.size()) || target<0 || target>=int(tracks.size()))return;
            const auto& selected=rows[std::size_t(row)];
            if(selected["host"].toString()!=targetHost || !available(selected))return;
            requestOp=type=="plugins"?"pluginAdd":"assignSoundFont";
            request=type=="plugins"?resources().command(targetHost,object({{"op","pluginAdd"},{"channel",id(tracks[std::size_t(target)])},{"key",selected["key"]},{"classId",selected["classId"]}}))
                :resources().command(targetHost,object({{"op","assignSoundFont"},{"track",id(tracks[std::size_t(target)])},{"sha256",selected["sha256"]},{"bank",selected["bank"]},{"program",selected["program"]}}));
            lastResult=request.isEmpty()?"Keine aktuelle Host-/Songrevision. Bitte Aktualisieren.":juce::String::fromUTF8("Zielhost prüft und lädt sein lokales Instrument...");
        };
        exportButton.onClick=[this]{exportCsv();};
    }
    bridge::cluster::HostResources& resources(){return bridge.clusterMasterSync().hostResources();}
    void rebuildHosts()
    {
        std::vector<std::pair<juce::String,juce::String>> next{{resources().localNode(),"Lokal - "+juce::SystemStats::getComputerName()}};
        const auto nodes=bridge.clusterStatus()["nodes"];
        if(nodes.isArray())for(const auto& node:*nodes.getArray())if(bool(node["trusted"]) && bool(node["registered"]))
            next.emplace_back(node["nodeId"].toString(),node["name"].toString()+" ("+node["capabilities"]["os"].toString()+")"+(bool(node["online"])?"":" | Offline"));
        if(selectedHost.isNotEmpty() && selectedHost!="all" && std::none_of(next.begin(),next.end(),[&](const auto& p){return p.first==selectedHost;}))next.emplace_back(selectedHost,"Cluster: "+selectedHost+" | Offline");
        if(type=="soundfonts")next.emplace_back("all","Alle Hosts");if(next==peers)return;peers=std::move(next);
        hosts.clear(juce::dontSendNotification);for(std::size_t i=0;i<peers.size();++i){hosts.addItem(peers[i].second,int(i)+1);if(peers[i].first==selectedHost)hosts.setSelectedId(int(i)+1,juce::dontSendNotification);}
    }
    juce::String hostName(const juce::String& node) const
    {for(const auto& p:peers)if(p.first==node)return p.second;return node;}
    bool available(const Json& row)
    {const auto host=row["host"].toString();return bool(row["available"]) && (host==resources().localNode() || bool(resources().catalog(host,type)["online"]));}
    void refreshCatalogs()
    {
        for(const auto& [peer,label]:peers)if(peer!="all" && (selectedHost=="all" || selectedHost==peer))
        {
            const auto error=resources().refresh(peer,type);if(error.isNotEmpty())lastResult=error;
            (void)resources().refresh(peer,"tracks");
        }
        signature.clear();poll();
    }
    void chooseSource()
    {
        juce::PopupMenu menu;menu.addItem(1,juce::String::fromUTF8("Lokalen SoundFont-Ordner hinzufügen..."));
        const auto dirs=resources().localSoundFontSources()["directories"];
        if(dirs.isArray() && dirs.size()){menu.addSectionHeader("Registrierte lokale Quellen (Originaldateien bleiben erhalten)");for(int i=0;i<dirs.size();++i)menu.addItem(i+10,dirs[i].toString()+" | Quelle entfernen");}
        const juce::Component::SafePointer<HostResourceView> safe(&owner);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&sources),[safe](int choice)
        {
            if(!safe)return;auto& s=*safe->impl_;
            if(choice>=10){s.lastResult=s.resources().removeSoundFontDirectory(std::size_t(choice-10));s.signature.clear();return;}
            if(choice!=1)return;s.chooser=std::make_unique<juce::FileChooser>("Lokale SF2/SF3-Bibliothek registrieren",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
            s.chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe](const auto& chooser)
            {
                if(!safe || !chooser.getResult().isDirectory())return;auto& s=*safe->impl_;
                s.lastResult=s.resources().addSoundFontDirectory(std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()));
                if(s.lastResult.isEmpty())s.lastResult=s.resources().scanSoundFonts();s.signature.clear();
            });
        });
    }
    void exportCsv()
    {
        const auto data=rows;chooser=std::make_unique<juce::FileChooser>("Katalog als CSV exportieren",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("OpenDAW-SoundFont-Katalog.csv"),"*.csv");
        const juce::Component::SafePointer<HostResourceView> safe(&owner);
        chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe,data](const auto& chooser)
        {
            if(!safe || chooser.getResult()==juce::File{})return;
            const auto file=chooser.getResult().withFileExtension(".csv");juce::String csv=juce::String::fromUTF8("Host;Bibliothek;Kategorie;Datei;Interner Name;Bank;Programm;Preset;Bytes;SHA256;Scanstatus;Verfügbar\r\n");
            for(const auto& row:data){bool first=true;for(const auto* key:{"host","library","category","file","name","bank","program","preset","bytes","sha256","status","available"}){if(!first)csv+=";";first=false;csv+="\""+row[key].toString().replace("\"","\"\"")+"\"";}csv+="\r\n";}
            safe->impl_->lastResult=file.replaceWithText(csv,true,false)?"Katalog exportiert: "+file.getFullPathName():"Katalogexport fehlgeschlagen";
        });
    }
    void updateTargets()
    {
        const auto oldHost=targetHost;const auto oldIndex=targets.getSelectedId()-1;
        const auto oldTrack=oldIndex>=0 && oldIndex<int(tracks.size())?tracks[std::size_t(oldIndex)]:model::ObjectId{};
        tracks.clear();targets.clear(juce::dontSendNotification);
        const auto row=list.getSelectedRow();
        if(row>=0 && row<int(rows.size()))targetHost=rows[std::size_t(row)]["host"].toString();else targetHost.clear();
        targetLabel.setText(targetHost.isEmpty()?(type=="plugins"?"Plugin-Zielkanal:":"MIDI-Zielspur:"):(type=="plugins"?"Plugin-Zielkanal auf ":"MIDI-Zielspur auf ")+hostName(targetHost)+":",juce::dontSendNotification);
        if(targetHost.isNotEmpty())
        {
            const auto catalog=resources().catalog(targetHost,"tracks"),items=catalog["rows"];
            const bool instrument=type!="plugins" || row>=0 && row<int(rows.size()) && bool(rows[std::size_t(row)]["instrument"]);
            if(type=="plugins" && !instrument){tracks.push_back(0);targets.addItem(juce::String::fromUTF8("MASTER (tatsächlicher Host-Master)"),1);}
            if(items.isArray())for(const auto& t:*items.getArray())if(instrument?int(t["kind"])==int(model::TrackKind::midi):int(t["kind"])!=int(model::TrackKind::clusterHost))
            {tracks.push_back([&]{std::uint64_t id{};bridge::unsignedId(t["id"],id);return id;}());targets.addItem(t["name"].toString()+" | "+t["loadState"].toString(),int(tracks.size()));}
            if(oldHost==targetHost)for(std::size_t i=0;i<tracks.size();++i)if(tracks[i]==oldTrack)targets.setSelectedId(int(i)+1,juce::dontSendNotification);
            if(!targets.getSelectedId() && !tracks.empty() && (!oldTrack || oldHost!=targetHost))targets.setSelectedId(1,juce::dontSendNotification);
        }
        if(pluginControls)pluginControls->selectHost(targetHost.isNotEmpty()?targetHost:selectedHost=="all"?juce::String{}:selectedHost);
        assign.setEnabled(row>=0 && row<int(rows.size()) && !tracks.empty() && available(rows[std::size_t(row)]) && !bool(resources().catalog(targetHost,"tracks")["busy"]) && request.isEmpty());
    }
    void poll()
    {
        rebuildHosts();juce::String next=selectedHost+"|"+search.getText();std::vector<Json> all;bool busy=false;juce::String error;
        for(const auto& [peer,label]:peers)if(peer!="all" && (selectedHost=="all" || selectedHost==peer))
        {
            const auto catalog=resources().catalog(peer,type);next+="|"+peer+catalog["generation"].toString()+":"+juce::String(catalog["rows"].size())+":"+catalog["online"].toString();busy|=bool(catalog["busy"]);
            if(catalog["error"].toString().isNotEmpty())error=catalog["error"].toString();
            if(type=="plugins" && bool(catalog["scanning"]) && !bool(catalog["busy"]) && juce::Time::getMillisecondCounterHiRes()-lastScanRefresh>1000){lastScanRefresh=juce::Time::getMillisecondCounterHiRes();(void)resources().refresh(peer,type);}
            if(catalog["rows"].isArray())for(const auto& row:*catalog["rows"].getArray())all.push_back(row);
        }
        if(next!=signature)
        {
            const auto identity=[](const Json& row){return row["host"].toString()+":"+row["key"].toString()+":"+row["classId"].toString()+":"+row["sha256"].toString()+":"+row["bank"].toString()+":"+row["program"].toString()+":"+row["file"].toString();};
            const auto selected=list.getSelectedRow();const auto selectedIdentity=selected>=0 && selected<int(rows.size())?identity(rows[std::size_t(selected)]):juce::String{};
            signature=next;rows.clear();const auto query=search.getText().trim().toLowerCase();
            for(const auto& row:all){auto text=row["name"].toString()+" "+row["file"].toString()+" "+row["category"].toString()+" "+row["preset"].toString()+" "+row["vendor"].toString()+" "+row["status"].toString();if(query.isEmpty() || text.toLowerCase().contains(query))rows.push_back(row);}
            list.updateContent();list.deselectAllRows();for(std::size_t i=0;i<rows.size();++i)if(identity(rows[i])==selectedIdentity){list.selectRow(int(i));break;}list.repaint();
        }
        if(request.isNotEmpty())
        {
            const auto result=resources().operation(request);const auto state=result["state"].toString();
            if(state!="pending" && state.isNotEmpty())
            {
                const auto resultHost=result["host"].toString();
                lastResult=hostName(resultHost)+" | "+(state=="assigned"?juce::String::fromUTF8("Zielhost bestätigt | ")+result["loadState"].toString():result["error"].toString());
                if(pluginControls && requestOp=="pluginAdd" && state=="assigned" && resultHost==targetHost){std::uint64_t slot{};if(bridge::unsignedId(result["slot"],slot))pluginControls->selectSlot(slot);}
                request.clear();(void)resources().refresh(resultHost.isNotEmpty()?resultHost:targetHost.isNotEmpty()?targetHost:selectedHost,"tracks");
                if(requestOp=="pluginScan")refreshCatalogs();if(pluginControls)pluginControls->refresh();
            }
        }
        updateTargets();const auto local=resources().localSoundFontSources();
        scan.setEnabled(type=="plugins"?(selectedHost==resources().localNode() || bool(resources().catalog(selectedHost,"tracks")["online"])) && request.isEmpty():selectedHost==resources().localNode() && !bool(local["scanning"]));sources.setEnabled(selectedHost==resources().localNode());
        status.setText(juce::String(rows.size())+(type=="plugins"?" Plugins | ":" Presets/Dateimeldungen | ")+(bool(local["scanning"])?"Lokaler Scan: "+local["files"].toString()+" Dateien | ":busy?"Katalog wird abgefragt | ":"")+(lastResult.isNotEmpty()?lastResult:error),juce::dontSendNotification);
    }
};
HostResourceView::HostResourceView(bridge::Bridge& b,control::CommandService& c,juce::String type):impl_(std::make_unique<Impl>(*this,b,c,std::move(type))){impl_->list.setModel(this);impl_->refreshCatalogs();startTimerHz(5);}
HostResourceView::~HostResourceView(){stopTimer();impl_->list.setModel(nullptr);}
void HostResourceView::selectHost(const juce::String& host)
{
    if(host.isEmpty())return;auto& s=*impl_;s.selectedHost=host;s.rebuildHosts();
    for(std::size_t i=0;i<s.peers.size();++i)if(s.peers[i].first==host){s.hosts.setSelectedId(int(i)+1,juce::dontSendNotification);break;}
    s.targetHost.clear();s.signature.clear();s.refreshCatalogs();
}
void HostResourceView::timerCallback(){impl_->poll();}
int HostResourceView::getNumRows(){return int(impl_->rows.size());}
void HostResourceView::selectedRowsChanged(int){impl_->updateTargets();}
void HostResourceView::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected)
{
    auto& s=*impl_;if(row<0 || row>=int(s.rows.size()))return;const auto& item=s.rows[std::size_t(row)];
    g.fillAll(selected?theme::line:theme::panel);g.setColour(s.available(item)?theme::text:theme::muted);g.setFont(juce::FontOptions(14));
    if(s.type=="plugins")
    {
        g.drawText(item["name"].toString()+" | "+item["vendor"].toString()+" | "+s.hostName(item["host"].toString()),8,2,width-16,22,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(11));g.drawText((bool(item["instrument"])?"Instrument":"Effekt")+juce::String(" | VST3 | Version ")+(item["version"].toString().isEmpty()?"unbekannt":item["version"].toString())+" | "+(s.available(item)?item["status"].toString():juce::String::fromUTF8("Nicht verfügbar / ")+item["status"].toString()),8,24,width-16,height-24,juce::Justification::centredLeft);return;
    }
    g.drawText(item["preset"].toString()+" | Bank "+item["bank"].toString()+" / Programm "+item["program"].toString()+" | "+s.hostName(item["host"].toString()),8,2,width-16,22,juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(11));g.drawText(item["category"].toString()+" | "+item["file"].toString()+" | "+(s.available(item)?juce::String::fromUTF8("Verfügbar"):item["status"].toString()=="metadataVerified"?"Host offline":item["status"].toString()),8,24,width-16,height-24,juce::Justification::centredLeft);
}
void HostResourceView::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void HostResourceView::resized()
{
    auto& s=*impl_;auto r=getLocalBounds().reduced(10);auto line=r.removeFromTop(32);s.hostLabel.setBounds(line.removeFromLeft(135));s.hosts.setBounds(line.removeFromLeft(std::min(330,line.getWidth()/2)).reduced(2));s.refresh.setBounds(line.removeFromRight(130).reduced(2));s.search.setBounds(line.reduced(4));
    line=r.removeFromTop(32);s.sources.setBounds(line.removeFromLeft(150).reduced(2));s.scan.setBounds(line.removeFromLeft(155).reduced(2));s.exportButton.setBounds(line.removeFromLeft(170).reduced(2));s.legend.setBounds(r.removeFromTop(28));
    s.status.setBounds(r.removeFromBottom(42));if(s.pluginControls)s.pluginControls->setBounds(r.removeFromBottom(205).reduced(0,2));line=r.removeFromBottom(34);s.assign.setBounds(line.removeFromRight(190).reduced(2));s.targets.setBounds(line.reduced(2));s.targetLabel.setBounds(r.removeFromBottom(26));s.list.setBounds(r.reduced(0,3));
}
}

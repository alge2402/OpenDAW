#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <opendaw/ui/DiagnosticReports.h>
#include <fstream>
#include <thread>
#include <stdexcept>

namespace opendaw::ui
{
class SystemDiagnostics final:public juce::Component,private juce::Timer,private juce::ListBoxModel
{
public:
    explicit SystemDiagnostics(control::CommandService& commands):commands_(commands)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&level_,&component_,&search_,&pause_,&warnings_,&copy_,&export_,&reports_,&list_,&status_,&result_})addAndMakeVisible(c);
        level_.addItem("Alle Log-Level",1);level_.addItem("DEBUG",2);level_.addItem("INFO",3);level_.addItem("WARN",4);level_.addItem("ERROR",5);level_.setSelectedId(1);
        component_.addItem("Alle Komponenten",1);component_.setSelectedId(1);
        search_.setTextToShowWhenEmpty("Ereignistext / Operations-ID suchen",juce::Colours::grey);
        pause_.setButtonText("Anzeige pausieren");warnings_.setButtonText("Letzte Warnungen / Fehler");
        copy_.setButtonText("Auswahl kopieren");export_.setButtonText("Diagnosebericht exportieren...");
        list_.setModel(this);list_.setRowHeight(42);list_.setMultipleSelectionEnabled(true);
        level_.onChange=component_.onChange=search_.onTextChange=warnings_.onClick=[this]{filter();};
        pause_.onClick=[this]{if(!pause_.getToggleState())refresh();};
        copy_.onClick=[this]{juce::String text;const auto selection=list_.getSelectedRows();for(int i=0;i<selection.size();++i){const auto row=selection[i];if(row>=0 && row<static_cast<int>(rows_.size()))text+=rows_[row].json+"\n";}juce::SystemClipboard::copyTextToClipboard(text);};
        export_.onClick=[this]{chooseExport();};reports_.onClick=[]{showDiagnosticReports();};
        setSize(1120,670);refresh();startTimer(500);
    }
    ~SystemDiagnostics() override{stopTimer();list_.setModel(nullptr);}
    void resized() override
    {
        auto area=getLocalBounds().reduced(12);auto row=area.removeFromTop(30);
        level_.setBounds(row.removeFromLeft(145).reduced(2));component_.setBounds(row.removeFromLeft(200).reduced(2));search_.setBounds(row.reduced(2));
        row=area.removeFromTop(34);pause_.setBounds(row.removeFromLeft(170));warnings_.setBounds(row.removeFromLeft(220));copy_.setBounds(row.removeFromLeft(165));reports_.setBounds(row.removeFromRight(160));export_.setBounds(row);
        status_.setBounds(area.removeFromTop(42));result_.setBounds(area.removeFromBottom(30));list_.setBounds(area);
    }
    void paint(juce::Graphics& g) override{g.fillAll(juce::Colour(0xff20242d));}
private:
    struct Row {juce::String json,level,component,text;};
    int getNumRows() override{return static_cast<int>(rows_.size());}
    void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected) override
    {
        if(row<0 || row>=getNumRows())return;const auto& item=rows_[row];
        if(selected)g.fillAll(juce::Colour(0xff354d6a));
        g.setColour(item.level=="ERROR"?juce::Colours::salmon:item.level=="WARN"?juce::Colours::orange:juce::Colours::whitesmoke);
        g.setFont(juce::FontOptions(12));g.drawFittedText(item.text,4,1,width-8,height-2,juce::Justification::centredLeft,2);
    }
    void timerCallback() override{if(!pause_.getToggleState())refresh();}
    void refresh()
    {
        lines_=diagnostics::recent();
        for(const auto& line:lines_){const auto object=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));const auto name=object["component"].toString();if(name.isNotEmpty() && !components_.contains(name)){components_.add(name);component_.addItem(name,components_.size()+1);}}
        filter();status_.setText("Scanner: "+juce::String::fromUTF8(commands_.pluginScanStatus().c_str())+" | verlorene Meldungen: "+juce::String(static_cast<juce::int64>(diagnostics::dropped()))+" | Schreibfehler: "+juce::String(static_cast<juce::int64>(diagnostics::ioErrors()))+juce::String::fromUTF8("\nLetzte 1024 Host-Ereignisse; JSONL bleibt unabhängig vom Fenster extern lesbar."),juce::dontSendNotification);
    }
    void filter()
    {
        juce::StringArray selected;const auto selection=list_.getSelectedRows();
        for(int i=0;i<selection.size();++i)if(selection[i]<static_cast<int>(rows_.size()))selected.add(rows_[selection[i]].json);
        rows_.clear();const auto search=search_.getText();
        for(const auto& line:lines_)
        {
            const auto json=juce::String::fromUTF8(line.c_str());const auto object=juce::JSON::parse(json);
            const auto level=object["level"].toString(),component=object["component"].toString();
            if((level_.getSelectedId()>1 && level!=level_.getText()) || (component_.getSelectedId()>1 && component!=component_.getText()) || (warnings_.getToggleState() && level!="WARN" && level!="ERROR") || !json.containsIgnoreCase(search))continue;
            auto text=juce::Time(static_cast<juce::int64>(object["time_ms"])).formatted("%H:%M:%S")+"  "+level+"  "+component+"  "+object["code"].toString()+"  "+object["detail"].toString()+"\nOperation: "+object["operation_id"].toString()+" | Phase: "+object["phase"].toString()+" | "+object["duration_ms"].toString()+" ms";
            rows_.push_back({json,level,component,text});
        }
        list_.deselectAllRows();list_.updateContent();for(int i=0;i<getNumRows();++i)if(selected.contains(rows_[i].json))list_.selectRow(i,true,false);list_.repaint();
    }
    void chooseExport()
    {
        chooser_=std::make_unique<juce::FileChooser>("Diagnosebericht exportieren",juce::File::getCurrentWorkingDirectory().getChildFile("OpenDAW-diagnostics.jsonl"),"*.jsonl");
        juce::Component::SafePointer<SystemDiagnostics> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe](const juce::FileChooser& chooser)
        {
            if(!safe || chooser.getResult()==juce::File{})return;
            const auto target=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());
            const auto path=diagnostics::logPath();const auto status=safe->commands_.pluginScanStatus();
            safe->export_.setEnabled(false);safe->result_.setText("Bericht wird im Hintergrund geschrieben...",juce::dontSendNotification);
            std::thread([safe,target,path,status]
            {
                bool ok=false;
                try
                {
                    if(!diagnosticExportTargetAllowed(target))throw std::runtime_error("destination is an internal diagnostic source");
                    diagnostics::flush();std::error_code ec;std::vector<std::filesystem::path> sources;
                    const auto root=path.parent_path().parent_path();
                    // Only allowlisted JSONL diagnostics directories, never project
                    // states, registries, audio, presets or arbitrary user files.
                    for(const auto& directory:{path.parent_path(),root/"plugin-data"})
                    {
                        unsigned visited=0;
                        for(std::filesystem::recursive_directory_iterator it(directory,std::filesystem::directory_options::skip_permission_denied,ec),end;!ec && it!=end && ++visited<8192;it.increment(ec))
                        {
                            if(it->is_symlink(ec)){it.disable_recursion_pending();continue;}
                            const auto name=it->path().filename().string();
                            if(it->is_regular_file(ec) && it->path().parent_path().filename()=="diagnostics" && (name.starts_with("diagnostics.jsonl") || name.starts_with("scanner-")))
                            {
                                if(std::filesystem::equivalent(it->path(),target,ec))throw std::runtime_error("destination is a log source");ec.clear();
                                if(sources.size()<64)sources.push_back(it->path());
                            }
                        }ec.clear();
                    }
                    std::ofstream out(target,std::ios::binary|std::ios::trunc);
                    auto metadata=new juce::DynamicObject;metadata->setProperty("report","OpenDAW " OPENDAW_VERSION);metadata->setProperty("limit_bytes",32*1024*1024);
                    out<<juce::JSON::toString(juce::var(metadata),true).toStdString()<<'\n';
                    std::size_t bytes=0;for(const auto& source:sources)
                    {std::ifstream input(source,std::ios::binary);std::string line;while(bytes<32*1024*1024 && std::getline(input,line)){if(line.size()>16384)continue;const auto sanitized=sanitizedDiagnosticJson(line);if(!sanitized.empty() && bytes+sanitized.size()+1<=32*1024*1024){out<<sanitized<<'\n';bytes+=sanitized.size()+1;}}}
                    for(const auto& report:diagnostics::reportFiles()){
                        const auto sanitized=sanitizedDiagnosticJson(diagnostics::readReport(report.stem().string()));
                        if(!sanitized.empty() && bytes+sanitized.size()+1<=32*1024*1024){out<<sanitized<<'\n';bytes+=sanitized.size()+1;}}
                    out.flush();ok=out.good();
                }catch(...){}
                juce::MessageManager::callAsync([safe,ok]{if(safe){safe->export_.setEnabled(true);safe->result_.setText(ok?"Diagnosebericht exportiert (max. 32 MiB).":"Export fehlgeschlagen.",juce::dontSendNotification);}});
            }).detach();
        });
    }
    control::CommandService& commands_;
    l10n::ComboBox level_,component_;l10n::TextEditor search_;l10n::ToggleButton pause_,warnings_;l10n::TextButton reports_{"VST3-Fehlerberichte"};
    l10n::TextButton copy_,export_;
    juce::ListBox list_;l10n::Label status_,result_;juce::StringArray components_;
    std::vector<std::string> lines_;std::vector<Row> rows_;std::unique_ptr<juce::FileChooser> chooser_;
};
}

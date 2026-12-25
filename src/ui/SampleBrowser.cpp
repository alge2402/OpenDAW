#include <opendaw/engine/SampleCatalog.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/ui/Theme.h>

namespace opendaw::ui
{
namespace
{
juce::String displayPath(const std::filesystem::path& path)
{
    const auto bytes=path.u8string();
    return juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.c_str()));
}

class SampleBrowser final:public juce::Component,private juce::ListBoxModel,private juce::Timer
{
public:
    explicit SampleBrowser(bridge::Bridge& bridge):bridge_(bridge),list_({},this)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&library_,&query_,&format_,&scan_,&cancel_,&previous_,&next_,&list_,&status_})
            addAndMakeVisible(c);
        query_.setTextToShowWhenEmpty("Search samples",theme::muted);
        query_.setTitle("Search sample names and folders");
        format_.addItem("All formats",1);
        for(const auto* name:{"WAV","OGG","AIFF","FLAC","MP3"})format_.addItem(name,format_.getNumItems()+1);
        format_.setSelectedId(1,juce::dontSendNotification);
        format_.onChange=query_.onTextChange=library_.onChange=[this]{offset_=0;reload();};
        scan_.onClick=[this]
        {
            try{if(auto root=selectedRoot();!root.empty())
                ownOperation_=bridge_.sampleCatalog().scan(std::move(root),bridge_.sampleLibraryAccess());}
            catch(...){status_.setText("Sample index unavailable",juce::dontSendNotification);}
        };
        cancel_.onClick=[this]{if(ownOperation_)bridge_.sampleCatalog().cancel();};
        previous_.onClick=[this]{offset_=offset_>=pageSize?offset_-pageSize:0;reload();};
        next_.onClick=[this]{offset_+=pageSize;reload();};
        list_.setRowHeight(26);list_.addMouseListener(this,true);
        refreshLibraries();startTimer(300);setSize(760,480);
    }
    ~SampleBrowser() override{stopTimer();list_.removeMouseListener(this);list_.setModel(nullptr);}
    void paint(juce::Graphics& g) override{g.fillAll(theme::panel);}
    void resized() override
    {
        auto area=getLocalBounds().reduced(12);
        auto toolbar=area.removeFromTop(32);
        library_.setBounds(toolbar.removeFromLeft(210).reduced(2));
        format_.setBounds(toolbar.removeFromRight(110).reduced(2));
        query_.setBounds(toolbar.reduced(2));
        auto footer=area.removeFromBottom(32);
        next_.setBounds(footer.removeFromRight(66).reduced(2));previous_.setBounds(footer.removeFromRight(83).reduced(2));
        cancel_.setBounds(footer.removeFromLeft(67).reduced(2));scan_.setBounds(footer.removeFromLeft(93).reduced(2));
        status_.setBounds(footer.reduced(4,0));list_.setBounds(area.reduced(2));
    }
private:
    static constexpr unsigned pageSize=64;
    std::filesystem::path selectedRoot() const
    {
        const auto i=library_.getSelectedItemIndex();
        return i>=0 && std::size_t(i)<roots_.size()?roots_[std::size_t(i)]:std::filesystem::path{};
    }
    void refreshLibraries()
    {
        const auto access=bridge_.sampleLibraryAccess();
        const auto authorized=access && access->active()?access->roots():std::vector<std::filesystem::path>{};
        if(authorized==roots_)return;
        const auto old=selectedRoot();roots_=authorized;library_.clear(juce::dontSendNotification);
        for(const auto& root:roots_)library_.addItem(displayPath(root),library_.getNumItems()+1);
        const auto selected=std::find(roots_.begin(),roots_.end(),old);
        if(!roots_.empty())library_.setSelectedItemIndex(selected==roots_.end()?0:int(selected-roots_.begin()),juce::dontSendNotification);
        offset_=0;reload();
    }
    void reload()
    {
        rows_.clear();
        try
        {
            const auto root=selectedRoot();
            if(!root.empty())rows_=bridge_.sampleCatalog().search(root,query_.getText().toStdString(),
                format_.getSelectedId()>1?format_.getText().toStdString():std::string{},"",offset_,pageSize+1);
        }
        catch(...){status_.setText("Sample index unavailable",juce::dontSendNotification);}
        next_.setEnabled(rows_.size()>pageSize);
        if(rows_.size()>pageSize)rows_.resize(pageSize);
        previous_.setEnabled(offset_>0);
        list_.updateContent();list_.repaint();
    }
    void timerCallback() override
    {
        refreshLibraries();
        scan_.setEnabled(!roots_.empty());cancel_.setEnabled(false);
        if(roots_.empty())
        {
            status_.setText(juce::String::fromUTF8("Choose a directory in Options → KI / MCP"),juce::dontSendNotification);
            return;
        }
        try
        {
            const auto status=bridge_.sampleCatalog().status();
            const bool busy=status.state=="running";
            scan_.setEnabled(!busy);cancel_.setEnabled(busy && status.operation==ownOperation_);
            if(status.operation!=observedOperation_ || status.state!=observedState_)
            {observedOperation_=status.operation;observedState_=status.state;if(!busy){offset_=0;reload();}}
            const auto label=busy?"Indexing: "+juce::String(status.entries):status.error.empty()
                ?juce::String(rows_.size())+" samples":juce::String(status.error);
            status_.setText(label,juce::dontSendNotification);
        }
        catch(...){status_.setText("Sample index unavailable",juce::dontSendNotification);}
    }
    int getNumRows() override{return int(rows_.size());}
    void paintListBoxItem(int index,juce::Graphics& g,int width,int height,bool selected) override
    {
        if(index<0 || std::size_t(index)>=rows_.size())return;
        const auto& item=rows_[std::size_t(index)];
        if(selected)g.fillAll(theme::panel.brighter(.22f));
        g.setColour(theme::text);
        g.drawFittedText(juce::String::fromUTF8(item.name.c_str()),8,0,width/2-8,height,juce::Justification::centredLeft,1);
        g.setColour(theme::muted);
        const auto relative=item.path.lexically_relative(selectedRoot()).parent_path();
        g.drawFittedText(displayPath(relative),width/2,0,width/2-85,height,juce::Justification::centredLeft,1);
        g.drawFittedText(juce::String(item.format)+(item.previewFile?" preview":""),width-85,0,81,height,juce::Justification::centredRight,1);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if(dragging_ || event.getDistanceFromDragStart()<8)return;
        const auto relative=event.getEventRelativeTo(&list_);
        const auto row=list_.getRowContainingPosition(relative.getMouseDownX(),relative.getMouseDownY());
        if(row<0 || std::size_t(row)>=rows_.size())return;
        const auto path=rows_[std::size_t(row)].path;
        const auto access=bridge_.sampleLibraryAccess();
        if(!access || !access->allows(path))return;
        const juce::Component::SafePointer<SampleBrowser> self(this);
        dragging_=juce::DragAndDropContainer::performExternalDragDropOfFiles({displayPath(path)},false,&list_,
            [self]{if(self)self->dragging_=false;});
    }
    bridge::Bridge& bridge_;
    juce::ComboBox library_,format_;
    juce::TextEditor query_;
    juce::TextButton scan_{"Scan"},cancel_{"Cancel"},previous_{"Previous"},next_{"Next"};
    juce::ListBox list_;
    juce::Label status_;
    std::vector<std::filesystem::path> roots_;
    std::vector<engine::CatalogSample> rows_;
    unsigned offset_{};
    std::uint64_t ownOperation_{},observedOperation_{};
    std::string observedState_;
    bool dragging_{};
};
}

void MainComponent::showSampleBrowser()
{
    if(sampleBrowserWindow_){sampleBrowserWindow_->toFront(true);return;}
    sampleBrowserWindow_=new PluginUtilityWindow("Sample Browser",std::make_unique<SampleBrowser>(aiBridge_),*this,true);
    sampleBrowserWindow_->setResizeLimits(600,280,1800,1200);
}
}

#include <opendaw/ui/DjPanels.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/engine/DjWorkspace.h>
#include <opendaw/engine/DjAutomix.h>
#include <algorithm>
#include <numeric>
namespace opendaw::ui
{
namespace
{
juce::String utf(const std::string& s){return juce::String::fromUTF8(s.c_str());}
const char* parameterKey(const std::string& id)
{if(id=="cutoff")return "dj.fx_param_cutoff";if(id=="highpass")return "dj.fx_param_highpass";if(id=="mix")return "dj.fx_param_mix";if(id=="time")return "dj.fx_param_time";if(id=="feedback")return "dj.fx_param_feedback";if(id=="room")return "dj.fx_param_room";return "dj.fx_param_damping";}
juce::String pathText(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.data()),int(s.size()));}
l10n::Text operationMessage(const std::string& code)
{
    static constexpr std::pair<const char*,const char*> messages[]{
        {"empty_queue","dj5.empty_queue"},{"dj_mode_required","dj5.dj_mode_required"},{"audio_not_ready","dj5.audio_not_ready"},{"effects_not_ready","dj5.effects_not_ready"},{"already_running","dj5.already_running"},{"closing","dj5.closing"},{"deck_occupied","dj4.deck_occupied"},{"loading","dj5.loading"},{"path_denied","dj5.path_denied"},{"load_failed","dj5.load_failed"},{"queue_changed","dj5.queue_changed"},{"streaming_stall","dj5.streaming_stall"},{"manual_takeover","dj4.manual_priority"},{"device_unavailable","dj5.device_unavailable"},{"streaming_recovery","dj5.streaming_recovery"},{"plan_failed","dj5.transition_failed"},{"schedule_failed","dj5.transition_failed"},
        {"playlist_select","dj5.playlist_select"},{"playlist_short","dj5.playlist_short"},{"queue_busy","dj5.queue_busy"},{"queued","dj5.queued"},{"playlist_started","dj5.playlist_started"},{"playlist_saved","dj5.playlist_saved"},{"playlist_opened","dj5.playlist_opened"},
        {"dj_playlist_read","dj5.playlist_read"},{"dj_playlist_invalid","dj5.playlist_invalid"},{"dj_playlist_version","dj5.playlist_version"},{"dj_playlist_exists","dj5.playlist_exists"},{"dj_playlist_external_change","dj5.playlist_external_change"},{"dj_playlist_changed_during_load","dj5.playlist_changed"},{"dj_playlist_no_path","dj5.playlist_no_path"},{"dj_playlist_limit","dj5.playlist_limit"},{"dj_job_cancelled","dj5.cancelled"},{"dj_playlist_path","dj5.playlist_path"},{"dj_playlist_source","dj5.playlist_source"}};
    for(const auto& [value,key]:messages)if(code==value)return l10n::tr(key);
    return l10n::tr("dj5.operation_failed");
}
class LibraryPanel final:public juce::Component,private juce::TableListBoxModel,private juce::Timer,public juce::FileDragAndDropTarget,public juce::DragAndDropTarget,public juce::DragAndDropContainer
{
public:
    explicit LibraryPanel(control::CommandService& commands):commands_(commands),workspace_(commands.djWorkspace()),library_(workspace_.library())
    {
        for(auto* c:std::initializer_list<juce::Component*>{&search_,&roots_,&navigation_,&add_,&remove_,&refresh_,&loadA_,&loadB_,&table_,&status_,&create_,&rename_,&duplicate_,&delete_,&enqueue_,&prepare_,&append_,&up_,&down_,&erase_,&undo_,&redo_,&filter_})addAndMakeVisible(c);
        delete_.setComponentID("dj-playlist-delete");
        for(auto* c:{&openPlaylist_,&savePlaylist_,&savePlaylistAs_,&queuePlaylist_,&startPlaylist_})addAndMakeVisible(c);
        openPlaylist_.onClick=[this]{choosePlaylist(true);};savePlaylistAs_.onClick=[this]{choosePlaylist(false);};savePlaylist_.onClick=[this]{const auto id=selectedPlaylist();if(!id){messageCode_="playlist_select";return;}if(workspace_.playlistFileStatus(id).path.empty())choosePlaylist(false);else{messageCode_.clear();error_=!workspace_.savePlaylist(id,{},true);}};
        queuePlaylist_.onClick=[this]{usePlaylist(false);};startPlaylist_.onClick=[this]{usePlaylist(true);};queuePlaylist_.setTooltip(l10n::tr("dj5.use_queue_hint"));startPlaylist_.setTooltip(l10n::tr("dj5.start_playlist_hint"));
        search_.setTitle(l10n::tr("plugins.search"));search_.setTextToShowWhenEmpty(l10n::tr("plugins.search"),theme::muted);search_.onTextChange=[this]{reindex();};
        roots_.setTitle(l10n::tr("dj.library"));navigation_.setTitle(l10n::tr("dj4.playlists"));table_.setTitle(l10n::tr("dj.library"));
        constexpr const char* labels[]{"common.title","metadata.artist","metadata.album","dj.duration","dj.bpm","dj.key","export.format","metadata.genre","dj4.year","dj4.rating","dj4.comment","dj4.path","dj4.analysis"};
        constexpr int widths[]{200,140,130,80,85,100,80,100,70,65,180,320,130};
        for(int n=0;n<13;++n)table_.getHeader().addColumn(l10n::tr(labels[n]),n+1,widths[n],55,800,juce::TableHeaderComponent::defaultFlags);
        table_.setModel(this);table_.setRowHeight(26);table_.setMultipleSelectionEnabled(true);table_.getHeader().setSortColumnId(1,true);
        filter_.setTitle(l10n::tr("dj4.filter"));filter_.addItem(l10n::tr("dj4.all"),1);filter_.addItem(l10n::tr("dj4.analyzed"),2);filter_.addItem(l10n::tr("dj4.uncertain"),3);filter_.setSelectedId(1,juce::dontSendNotification);filter_.onChange=[this]{reindex();};
        navigation_.onChange=[this]{reindex();};
        add_.onClick=[this]{chooser_=std::make_unique<juce::FileChooser>(l10n::tr("dj.add_folder"));juce::Component::SafePointer<LibraryPanel> safe(this);chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe](const juce::FileChooser& c){if(safe && c.getResult().isDirectory()){safe->library_.addRoot(std::filesystem::u8path(c.getResult().getFullPathName().toStdString()));safe->updateRoots();}});};
        remove_.onClick=[this]{if(roots_.getSelectedId()>0)library_.removeRoot(unsigned(roots_.getSelectedId()-1));updateRoots();};refresh_.onClick=[this]{library_.rescan();};
        loadA_.onClick=[this]{load(0);};loadB_.onClick=[this]{load(1);};enqueue_.onClick=[this]{append(3);};prepare_.onClick=[this]{append(2);};append_.onClick=[this]{playlistMenu();};
        create_.onClick=[this]{nameDialog(false);};rename_.onClick=[this]{nameDialog(true);};
        duplicate_.onClick=[this]
        {
            const auto source=selectedPlaylist();std::uint64_t created{};outcome(workspace_.editCollections([&](auto& c)
            {
                const auto selected=std::find_if(c.playlists.begin(),c.playlists.end(),[&](const auto& entry){return entry.id==source;});if(selected==c.playlists.end() || c.playlists.size()>=engine::DjCollections::maxPlaylists)return false;
                auto copy=*selected;copy.id=created=engine::nextDjCollectionId(c);copy.name=juce::String(l10n::tr("dj4.copy",{{"name",utf(copy.name)}})).toStdString();auto id=copy.id+1;for(auto& entry:copy.tracks)entry.id=id++;c.activePlaylist=copy.id;c.playlists.push_back(std::move(copy));return true;
            }));if(!error_)selectPlaylist(created);
        };
        delete_.onClick=[this]{const auto selected=selectedPlaylist();outcome(workspace_.editCollections([&](auto& c){const auto found=std::find_if(c.playlists.begin(),c.playlists.end(),[&](const auto& entry){return entry.id==selected;});if(found==c.playlists.end())return false;if(c.activePlaylist==selected)c.activePlaylist=0;c.playlists.erase(found);return true;}));};
        erase_.onClick=[this]{const auto ids=selectedIds();outcome(workspace_.editCollections([&](auto& c){auto* entries=list(c);if(!entries)return false;for(auto it=entries->end();it!=entries->begin();){--it;if(std::find(ids.begin(),ids.end(),it->id)!=ids.end()){if(entries==&c.queue && unsigned(it-entries->begin())<c.queueCursor)--c.queueCursor;it=entries->erase(it);}}return true;}));};
        up_.onClick=[this]{move(-1);};down_.onClick=[this]{move(1);};undo_.onClick=[this]{outcome(workspace_.undoCollections());};redo_.onClick=[this]{outcome(workspace_.redoCollections());};
        updateRoots();updateNavigation();setSize(1040,600);startTimerHz(4);timerCallback();
    }
    ~LibraryPanel() override{stopTimer();table_.setModel(nullptr);}
    void paint(juce::Graphics& g) override{g.fillAll(theme::background);}
    void resized() override
    {
        auto a=getLocalBounds().reduced(8);auto row=a.removeFromTop(30);add_.setBounds(row.removeFromLeft(145).reduced(1));remove_.setBounds(row.removeFromLeft(90).reduced(1));refresh_.setBounds(row.removeFromRight(100).reduced(1));roots_.setBounds(row.reduced(1));
        row=a.removeFromTop(30);navigation_.setBounds(row.removeFromLeft(180).reduced(1));filter_.setBounds(row.removeFromRight(155).reduced(1));search_.setBounds(row.reduced(1));
        row=a.removeFromTop(30);for(auto* button:{&openPlaylist_,&savePlaylist_,&savePlaylistAs_,&queuePlaylist_,&startPlaylist_})button->setBounds(row.removeFromLeft(row.getWidth()/int(button==&openPlaylist_?5:button==&savePlaylist_?4:button==&savePlaylistAs_?3:button==&queuePlaylist_?2:1)).reduced(1));
        row=a.removeFromBottom(30);loadA_.setBounds(row.removeFromLeft(130).reduced(1));loadB_.setBounds(row.removeFromLeft(130).reduced(1));enqueue_.setBounds(row.removeFromLeft(100).reduced(1));prepare_.setBounds(row.removeFromLeft(110).reduced(1));append_.setBounds(row.removeFromLeft(115).reduced(1));status_.setBounds(row);
        row=a.removeFromBottom(30);for(auto* b:{&create_,&rename_,&duplicate_,&delete_})b->setBounds(row.removeFromLeft(105).reduced(1));for(auto* b:{&up_,&down_,&erase_,&undo_,&redo_})b->setBounds(row.removeFromLeft(std::max(50,row.getWidth()/int(b==&up_?5:b==&down_?4:b==&erase_?3:b==&undo_?2:1))).reduced(1));table_.setBounds(a.reduced(1));
    }
    bool isInterestedInFileDrag(const juce::StringArray& files) override{return !files.isEmpty() && files.size()<=64;}
    void filesDropped(const juce::StringArray& files,int,int) override
    {std::vector<std::filesystem::path> paths;for(const auto& file:files){juce::File f(file);if(f.hasFileExtension("wav;flac;mp3"))paths.push_back(std::filesystem::u8path(file.toStdString()));}const int target=navigation_.getSelectedId()==1?2:navigation_.getSelectedId();appendPaths(target,paths);}
    bool isInterestedInDragSource(const SourceDetails& source) override{return source.description.isArray();}
    void itemDropped(const SourceDetails& source) override
    {
        if(!source.description.isArray())return;std::vector<std::filesystem::path> paths;for(const auto& item:*source.description.getArray())paths.push_back(std::filesystem::u8path(item.toString().toStdString()));
        if((source.sourceComponent==&table_ || table_.isParentOf(source.sourceComponent)) && navigation_.getSelectedId()!=1){const auto selected=table_.getSelectedRow(),target=table_.getRowContainingPosition(source.localPosition.x-table_.getX(),source.localPosition.y-table_.getY());if(selected>=0 && target>=0 && std::size_t(target)<rows_.size()){const auto id=rows_[std::size_t(selected)].id,dest=rows_[std::size_t(target)].id;outcome(workspace_.editCollections([&](auto& c){auto* entries=list(c);if(!entries)return false;auto from=std::find_if(entries->begin(),entries->end(),[&](const auto& e){return e.id==id;}),to=std::find_if(entries->begin(),entries->end(),[&](const auto& e){return e.id==dest;});return engine::moveDjTrack(*entries,unsigned(from-entries->begin()),unsigned(to-entries->begin()));}));return;}}
        appendPaths(navigation_.getSelectedId()==1?2:navigation_.getSelectedId(),paths);
    }
private:
    control::CommandService& commands_;engine::DjWorkspace& workspace_;engine::DjLibrary& library_;
    l10n::TextEditor search_;l10n::ComboBox roots_,navigation_,filter_;
    l10n::TextButton add_{l10n::tr("dj.add_folder")},remove_{l10n::tr("common.remove")},refresh_{l10n::tr("common.refresh")},loadA_{l10n::tr("dj.load_a")},loadB_{l10n::tr("dj.load_b")};
    l10n::TextButton create_{l10n::tr("dj4.new")},rename_{l10n::tr("common.rename")},duplicate_{l10n::tr("dj4.duplicate")},delete_{l10n::tr("common.delete")},enqueue_{l10n::tr("dj4.automix")},prepare_{l10n::tr("dj4.preparation")},append_{l10n::tr("dj4.add_to")},up_{l10n::tr("dj4.up")},down_{l10n::tr("dj4.down")},erase_{l10n::tr("common.remove")},undo_{l10n::tr("edit.undo")},redo_{l10n::tr("edit.redo")};
    l10n::TextButton openPlaylist_{l10n::tr("dj5.open_playlist")},savePlaylist_{l10n::tr("dj5.save_playlist")},savePlaylistAs_{l10n::tr("dj5.save_playlist_as")},queuePlaylist_{l10n::tr("dj5.use_queue")},startPlaylist_{l10n::tr("dj5.start_playlist")};
    juce::TableListBox table_;l10n::Label status_;std::unique_ptr<juce::FileChooser> chooser_;
    struct Row{const engine::DjLibraryRow* source{};std::shared_ptr<const engine::DjLibraryRow> fallback;std::uint64_t id{};const engine::DjLibraryRow& track() const{return source?*source:*fallback;}};
    juce::String tableLocale_;std::shared_ptr<const engine::DjLibrarySnapshot> snapshot_;std::vector<Row> rows_;engine::DjCollections displayed_;int sort_{1};bool ascending_{true},error_{};
    std::string messageCode_;std::uint64_t seenPlaylistJob_{};std::vector<std::uint64_t> navigationPlaylistIds_;
    void outcome(bool ok){error_=!ok;messageCode_.clear();updateNavigation();reindex();}
    std::uint64_t selectedPlaylist() const{const auto index=navigation_.getSelectedId()-100;return index>=0 && std::size_t(index)<navigationPlaylistIds_.size()?navigationPlaylistIds_[std::size_t(index)]:0;}
    void selectPlaylist(std::uint64_t id){updateNavigation();for(std::size_t n=0;n<workspace_.collections().playlists.size();++n)if(workspace_.collections().playlists[n].id==id){navigation_.setSelectedId(int(n+100),juce::sendNotificationSync);break;}}
    void usePlaylist(bool start)
    {
        const auto id=selectedPlaylist();if(!id){messageCode_="playlist_select";return;}
        const auto& playlists=workspace_.collections().playlists;const auto playlist=std::find_if(playlists.begin(),playlists.end(),[&](const auto& entry){return entry.id==id;});
        if(playlist==playlists.end()){messageCode_="playlist_select";return;}
        if(start && playlist->tracks.size()<2){messageCode_="playlist_short";return;}
        const auto copied=workspace_.queuePlaylist(id);outcome(copied);if(!copied){messageCode_="queue_busy";return;}
        if(start){if(!workspace_.automix().start()){error_=true;messageCode_=workspace_.automix().status().reason;}else messageCode_="playlist_started";}
        else messageCode_="queued";
    }
    void choosePlaylist(bool open)
    {
        const auto id=selectedPlaylist();if(!open && !id){messageCode_="playlist_select";return;}
        const auto expected=commands_.dj().dataRevision();const auto current=id?workspace_.playlistFileStatus(id).path:std::filesystem::path{};
        chooser_=std::make_unique<juce::FileChooser>(l10n::tr(open?"dj5.open_playlist":"dj5.save_playlist_as"),current.empty()?juce::File{}:juce::File(pathText(current)),"*.odplaylist");juce::Component::SafePointer<LibraryPanel> safe(this);
        chooser_->launchAsync((open?juce::FileBrowserComponent::openMode:juce::FileBrowserComponent::saveMode)|juce::FileBrowserComponent::canSelectFiles|(open?0:juce::FileBrowserComponent::warnAboutOverwriting),[safe,open,id,expected](const auto& chooser)
        {
            if(!safe || chooser.getResult()==juce::File{})return;if(safe->commands_.dj().dataRevision()!=expected){safe->messageCode_="dj_playlist_changed_during_load";return;}
            const auto chosen=chooser.getResult();if(open){safe->messageCode_.clear();safe->error_=!safe->workspace_.openPlaylist(std::filesystem::u8path(chosen.getFullPathName().toStdString()));return;}
            const auto output=chosen.withFileExtension(".odplaylist");const auto save=[safe,id,output,expected]{if(!safe)return;if(safe->commands_.dj().dataRevision()!=expected){safe->messageCode_="dj_playlist_changed_during_load";return;}safe->messageCode_.clear();safe->error_=!safe->workspace_.savePlaylist(id,std::filesystem::u8path(output.getFullPathName().toStdString()),output.existsAsFile());};
            if(output.existsAsFile() && output!=chosen)juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon,l10n::tr("dj5.save_playlist"),l10n::tr("sf.confirm_replace"),l10n::tr("common.apply"),l10n::tr("common.cancel"),safe,juce::ModalCallbackFunction::create([save](int result){if(result)save();}));else save();
        });
    }
    void updatePlaylistFileUi()
    {
        const auto job=workspace_.status();const bool busy=job.phase==engine::DjJobPhase::running;const auto id=selectedPlaylist();openPlaylist_.setEnabled(!busy);for(auto* button:{&savePlaylist_,&savePlaylistAs_,&queuePlaylist_,&startPlaylist_})button->setEnabled(!busy && id!=0);
        if(job.job!=seenPlaylistJob_ && job.phase!=engine::DjJobPhase::running && (job.kind==engine::DjJobKind::openPlaylist || job.kind==engine::DjJobKind::savePlaylist))
        {seenPlaylistJob_=job.job;if(job.phase==engine::DjJobPhase::complete){messageCode_=job.kind==engine::DjJobKind::openPlaylist?"playlist_opened":"playlist_saved";if(job.kind==engine::DjJobKind::openPlaylist)selectPlaylist(job.playlistId);}else messageCode_=job.error;}
        juce::String text;if(!messageCode_.empty())text=operationMessage(messageCode_);
        const auto selected=selectedPlaylist();if(selected){const auto file=workspace_.playlistFileStatus(selected);if(text.isNotEmpty())text+="  |  ";text+=file.path.empty()?juce::String(l10n::tr("dj5.unsaved_playlist")):pathText(file.path.filename());if(file.dirty)text+=" *";}
        if(busy && (job.kind==engine::DjJobKind::openPlaylist || job.kind==engine::DjJobKind::savePlaylist))text=l10n::tr("dj5.playlist_working");if(text.isNotEmpty())status_.setText(text,juce::dontSendNotification);
    }
    void updateRoots(){const auto selected=roots_.getSelectedId();roots_.clear(juce::dontSendNotification);juce::StringArray names;for(const auto& root:library_.roots())names.add(pathText(root));roots_.addItemList(names,1);roots_.setSelectedId(names.isEmpty()?0:std::clamp(selected,1,names.size()),juce::dontSendNotification);}
    void updateNavigation()
    {
        const auto selected=navigation_.getSelectedId();const auto selectedId=selectedPlaylist();navigation_.clear(juce::dontSendNotification);navigationPlaylistIds_.clear();navigation_.addItem(l10n::tr("dj4.collection"),1);navigation_.addItem(l10n::tr("dj4.preparation"),2);navigation_.addItem(l10n::tr("dj4.automix"),3);navigation_.addItem(l10n::tr("dj4.history"),4);
        int index=100,chosen=selected>=1 && selected<=4?selected:1;for(const auto& playlist:workspace_.collections().playlists){navigationPlaylistIds_.push_back(playlist.id);navigation_.addItem(utf(playlist.name),index);if(playlist.id==selectedId)chosen=index;++index;}navigation_.setSelectedId(chosen,juce::dontSendNotification);displayed_=workspace_.collections();
    }
    std::vector<engine::DjListEntry>* list(engine::DjCollections& c) const
    {
        const auto id=navigation_.getSelectedId();if(id==2)return &c.preparation;if(id==3)return &c.queue;if(id==4)return &c.history;
        const auto selected=selectedPlaylist();for(auto& playlist:c.playlists)if(playlist.id==selected)return &playlist.tracks;return nullptr;
    }
    std::vector<std::uint64_t> selectedIds() const{std::vector<std::uint64_t> ids;const auto selected=table_.getSelectedRows();for(int n=0;n<selected.size();++n)if(selected[n]>=0 && std::size_t(selected[n])<rows_.size())ids.push_back(rows_[std::size_t(selected[n])].id);return ids;}
    std::vector<std::filesystem::path> selectedPaths() const{std::vector<std::filesystem::path> paths;const auto selected=table_.getSelectedRows();for(int n=0;n<selected.size();++n)if(selected[n]>=0 && std::size_t(selected[n])<rows_.size())paths.push_back(rows_[std::size_t(selected[n])].track().path);return paths;}
    void appendPaths(int target,const std::vector<std::filesystem::path>& paths)
    {
        const auto index=target-100;const auto playlistId=index>=0 && std::size_t(index)<navigationPlaylistIds_.size()?navigationPlaylistIds_[std::size_t(index)]:0;
        outcome(workspace_.editCollections([&](auto& c){auto* entries=target==2?&c.preparation:target==3?&c.queue:nullptr;if(!entries && playlistId)for(auto& playlist:c.playlists)if(playlist.id==playlistId)entries=&playlist.tracks;return entries && engine::addDjTracks(c,*entries,paths);}));
    }
    void append(int target){appendPaths(target,selectedPaths());}
    void playlistMenu()
    {
        juce::PopupMenu menu;std::vector<std::uint64_t> ids;for(const auto& playlist:workspace_.collections().playlists){ids.push_back(playlist.id);menu.addItem(int(ids.size()),utf(playlist.name));}juce::Component::SafePointer<LibraryPanel> safe(this);const auto paths=selectedPaths();
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&append_),[safe,paths,ids](int selected){if(!safe || selected<1 || std::size_t(selected)>ids.size())return;const auto id=ids[std::size_t(selected-1)];safe->outcome(safe->workspace_.editCollections([&](auto& c){for(auto& playlist:c.playlists)if(playlist.id==id)return engine::addDjTracks(c,playlist.tracks,paths);return false;}));});
    }
    void nameDialog(bool rename)
    {
        const auto selected=selectedPlaylist();if(rename && !selected)return;
        const auto& lists=workspace_.collections().playlists;const auto found=std::find_if(lists.begin(),lists.end(),[&](const auto& entry){return entry.id==selected;});
        auto* dialog=new juce::AlertWindow(l10n::tr(rename?"common.rename":"dj4.new"),{},juce::MessageBoxIconType::NoIcon);dialog->addTextEditor("name",rename?utf(found->name):juce::String{},l10n::tr("common.name"));dialog->addButton(l10n::tr("common.apply"),1);dialog->addButton(l10n::tr("common.cancel"),0);
        juce::Component::SafePointer<LibraryPanel> safe(this);juce::Component::SafePointer<juce::AlertWindow> prompt(dialog);const auto expected=commands_.dj().dataRevision();
        dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,prompt,selected,rename,expected](int result)
        {
            if(!safe || !prompt || result!=1)return;if(safe->commands_.dj().dataRevision()!=expected){safe->messageCode_="dj_playlist_changed_during_load";return;}
            const auto name=prompt->getTextEditorContents("name").trim().toStdString();std::uint64_t changed=selected;
            safe->outcome(safe->workspace_.editCollections([&](auto& collections)
            {
                if(name.empty())return false;if(rename){for(auto& playlist:collections.playlists)if(playlist.id==selected){playlist.name=name;return true;}return false;}
                if(collections.playlists.size()>=engine::DjCollections::maxPlaylists)return false;changed=engine::nextDjCollectionId(collections);collections.playlists.push_back({changed,name,{}});collections.activePlaylist=changed;return true;
            }));if(!safe->error_)safe->selectPlaylist(changed);
        }),true);
    }
    void move(int delta)
    {const auto ids=selectedIds();if(ids.size()!=1)return;outcome(workspace_.editCollections([&](auto& c){auto* entries=list(c);if(!entries)return false;const auto it=std::find_if(entries->begin(),entries->end(),[&](const auto& e){return e.id==ids[0];});const auto from=int(it-entries->begin());return engine::moveDjTrack(*entries,unsigned(from),unsigned(from+delta));}));}
    void load(unsigned deck){const auto selected=table_.getSelectedRow();if(selected>=0 && std::size_t(selected)<rows_.size())commands_.dj().load(deck,rows_[std::size_t(selected)].track().path,true);}
    void timerCallback() override{refreshLibrary();updatePlaylistFileUi();}
    void refreshLibrary(){setTitle(l10n::tr("dj.library"));const auto locale=l10n::Localization::instance().language();if(locale!=tableLocale_){tableLocale_=locale;constexpr const char* keys[]{"common.title","metadata.artist","metadata.album","dj.duration","dj.bpm","dj.key","export.format","metadata.genre","dj4.year","dj4.rating","dj4.comment","dj4.path","dj4.analysis"};for(int n=0;n<13;++n)table_.getHeader().setColumnName(n+1,l10n::tr(keys[n]));}auto current=library_.snapshot();bool changed=current!=snapshot_;snapshot_=std::move(current);if(displayed_!=workspace_.collections()){updateNavigation();changed=true;}if(changed)reindex();const bool selected=navigation_.getSelectedId()>=100;rename_.setEnabled(selected);duplicate_.setEnabled(selected);delete_.setEnabled(selected);if(snapshot_)status_.setText(l10n::tr(error_?"dj4.edit_failed":snapshot_->scanning?"dj.library_scanning":snapshot_->limited || snapshot_->unreadable || !snapshot_->error.empty()?"dj.library_partial":"dj.library_count",{{"count",juce::String(rows_.size())}}),juce::dontSendNotification);}
    juce::String cell(const engine::DjLibraryRow& r,int column) const
    {switch(column){case 1:return utf(r.title);case 2:return utf(r.artist);case 3:return utf(r.album);case 4:return juce::String(int(r.duration)/60)+":"+juce::String(int(r.duration)%60).paddedLeft('0',2);case 5:return r.bpm>0?juce::String(r.bpm,2)+(r.taggedBpm?" *":r.uncertain?" ?":""):"--";case 6:return r.key.empty()?"--":utf(r.key)+" *";case 7:return utf(r.format);case 8:return utf(r.genre);case 9:return utf(r.year);case 10:return juce::String(r.rating);case 11:return utf(r.comment);case 12:return pathText(r.path);default:return l10n::tr(r.manualBpm?"dj.bpm_manual":r.uncertain?"dj4.uncertain":"dj4.analyzed");}}
    void reindex()
    {
        const auto previouslySelected=selectedIds();rows_.clear();const auto needle=search_.getText().trim().toLowerCase();const auto accept=[&](const engine::DjLibraryRow& r){return (needle.isEmpty() || utf(r.title+" "+r.artist+" "+r.album+" "+r.genre+" "+r.key+" "+r.comment+" "+r.year).toLowerCase().contains(needle) || pathText(r.path).toLowerCase().contains(needle)) && (filter_.getSelectedId()!=2 || !r.uncertain) && (filter_.getSelectedId()!=3 || r.uncertain);};
        if(navigation_.getSelectedId()==1)
        {if(snapshot_)for(const auto& row:snapshot_->rows)if(accept(row))rows_.push_back({&row,{},row.id});}
        else
        {
            auto copy=workspace_.collections();if(const auto* entries=list(copy))for(const auto& entry:*entries)
            {
                const engine::DjLibraryRow* source=nullptr;if(snapshot_){const auto found=std::find_if(snapshot_->rows.begin(),snapshot_->rows.end(),[&](const auto& row){return row.path==entry.path;});if(found!=snapshot_->rows.end())source=&*found;}
                if(source){if(accept(*source))rows_.push_back({source,{},entry.id});}
                else{auto row=std::make_shared<engine::DjLibraryRow>();row->path=entry.path;row->title=pathText(entry.path.stem()).toStdString();if(accept(*row))rows_.push_back({nullptr,std::move(row),entry.id});}
            }
        }
        if(navigation_.getSelectedId()==1)std::stable_sort(rows_.begin(),rows_.end(),[this](const auto& a,const auto& b){const auto& x=a.track();const auto& y=b.track();const int order=sort_==4?(x.duration<y.duration?-1:x.duration>y.duration?1:0):sort_==5?(x.bpm<y.bpm?-1:x.bpm>y.bpm?1:0):cell(x,sort_).compareIgnoreCase(cell(y,sort_));return ascending_?order<0:order>0;});table_.updateContent();juce::SparseSet<int> selection;for(std::size_t n=0;n<rows_.size();++n)if(std::find(previouslySelected.begin(),previouslySelected.end(),rows_[n].id)!=previouslySelected.end())selection.addRange({int(n),int(n+1)});table_.setSelectedRows(selection,juce::dontSendNotification);table_.repaint();
    }
    int getNumRows() override{return int(rows_.size());}
    void paintRowBackground(juce::Graphics& g,int row,int,int,bool selected) override{g.fillAll(selected?theme::accent.withAlpha(.2f):row%2?theme::panel:theme::background);}
    void paintCell(juce::Graphics& g,int row,int column,int width,int height,bool) override{if(row<0 || std::size_t(row)>=rows_.size())return;g.setColour(theme::text);g.drawText(cell(rows_[std::size_t(row)].track(),column),4,0,width-8,height,juce::Justification::centredLeft,true);}
    void sortOrderChanged(int column,bool ascending) override{sort_=column;ascending_=ascending;reindex();}
    void cellDoubleClicked(int,int,const juce::MouseEvent&) override{load(0);}
    juce::var getDragSourceDescription(const juce::SparseSet<int>&) override{juce::Array<juce::var> paths;for(const auto& p:selectedPaths())paths.add(pathText(p));return paths;}
    void cellClicked(int row,int,const juce::MouseEvent& e) override
    {if(!e.mods.isPopupMenu())return;if(!table_.isRowSelected(row))table_.selectRow(row);juce::PopupMenu menu;menu.addItem(1,l10n::tr("dj.load_a"));menu.addItem(2,l10n::tr("dj.load_b"));menu.addItem(3,l10n::tr("dj4.automix"));menu.addItem(4,l10n::tr("dj4.preparation"));if(navigation_.getSelectedId()==3)menu.addItem(5,l10n::tr("dj4.select_next"));juce::Component::SafePointer<LibraryPanel> safe(this);menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&table_),[safe](int id){if(!safe)return;if(id==1 || id==2)safe->load(unsigned(id-1));else if(id==3)safe->append(3);else if(id==4)safe->append(2);else if(id==5){const auto ids=safe->selectedIds();if(ids.size()==1)safe->outcome(safe->workspace_.editCollections([&](auto& c){const auto it=std::find_if(c.queue.begin(),c.queue.end(),[&](const auto& e){return e.id==ids[0];});return it!=c.queue.end() && engine::moveDjTrack(c.queue,unsigned(it-c.queue.begin()),c.queueCursor+1);}));}});}
};

class AutomixPanel final:public juce::Component,private juce::Timer
{
public:
    explicit AutomixPanel(control::CommandService& commands):workspace_(commands.djWorkspace()),controller_(workspace_.automix())
    {
        for(auto* c:std::initializer_list<juce::Component*>{&start_,&pause_,&resume_,&stop_,&skip_,&takeover_,&profile_,&length_,&seconds_,&tempo_,&sync_,&energy_,&status_,&preview_})addAndMakeVisible(c);
        start_.onClick=[this]{failed_=!controller_.start();};start_.setTooltip(l10n::tr("dj5.start_queue_hint"));pause_.onClick=[this]{failed_=!controller_.pause();};resume_.onClick=[this]{failed_=!controller_.resume();};stop_.onClick=[this]{controller_.stop();};skip_.onClick=[this]{failed_=!controller_.skipNext();};takeover_.onClick=[this]{controller_.takeOver();};
        constexpr const char* profiles[]{"dj4.simple_fade","dj4.beatmatch","dj4.outro_intro","dj4.loop_transition","dj4.energy_transition"};for(int n=0;n<5;++n)profile_.addItem(l10n::tr(profiles[n]),n+1);profile_.setTitle(l10n::tr("dj4.profile"));
        for(int beats:{4,8,16,32})length_.addItem(l10n::tr("dj4.beats",{{"count",juce::String(beats)}}),beats);length_.addItem(l10n::tr("dj4.seconds"),100);length_.setTitle(l10n::tr("dj4.length"));
        seconds_.setTitle(l10n::tr("dj4.seconds"));seconds_.setRange(.1,120,.1);seconds_.setTextValueSuffix(" s");seconds_.setTextBoxStyle(juce::Slider::TextBoxLeft,false,75,22);
        profile_.onChange=length_.onChange=seconds_.onValueChange=tempo_.onClick=sync_.onClick=energy_.onClick=[this]{if(updating_)return;failed_=!workspace_.editCollections([this](auto& c){auto& s=c.automix;s.profile=engine::DjTransitionProfile(profile_.getSelectedId()-1);s.secondsMode=length_.getSelectedId()==100;if(!s.secondsMode)s.beats=unsigned(length_.getSelectedId());s.seconds=seconds_.getValue();s.matchTempo=tempo_.getToggleState();s.beatSync=sync_.getToggleState();s.matchEnergy=energy_.getToggleState();return true;});};
        preview_.setText(l10n::tr("dj4.preview_limit"),juce::dontSendNotification);setSize(1100,100);startTimerHz(10);timerCallback();
    }
    void resized() override
    {auto a=getLocalBounds();auto row=a.removeFromTop(30);for(auto* b:{&start_,&pause_,&resume_,&stop_,&skip_,&takeover_})b->setBounds(row.removeFromLeft(100).reduced(1));profile_.setBounds(row.removeFromLeft(180).reduced(1));length_.setBounds(row.removeFromLeft(115).reduced(1));seconds_.setBounds(row);row=a.removeFromTop(28);tempo_.setBounds(row.removeFromLeft(175));sync_.setBounds(row.removeFromLeft(130));energy_.setBounds(row.removeFromLeft(155));preview_.setBounds(row);status_.setBounds(a);}
private:
    engine::DjWorkspace& workspace_;engine::DjAutomixController& controller_;bool updating_{},failed_{};
    l10n::TextButton start_{l10n::tr("dj4.start")},pause_{l10n::tr("dj.pause")},resume_{l10n::tr("dj4.resume")},stop_{l10n::tr("dj4.stop")},skip_{l10n::tr("dj4.skip")},takeover_{l10n::tr("dj4.takeover")};
    l10n::ComboBox profile_,length_;l10n::Slider seconds_;l10n::ToggleButton tempo_{l10n::tr("dj4.match_tempo")},sync_{l10n::tr("dj.sync")},energy_{l10n::tr("dj4.match_energy")};l10n::Label status_,preview_;
    void timerCallback() override
    {
        const juce::ScopedValueSetter<bool> update(updating_,true);const auto& settings=workspace_.collections().automix;profile_.setSelectedId(int(settings.profile)+1,juce::dontSendNotification);length_.setSelectedId(settings.secondsMode?100:int(settings.beats),juce::dontSendNotification);seconds_.setValue(settings.seconds,juce::dontSendNotification);seconds_.setEnabled(settings.secondsMode);tempo_.setToggleState(settings.matchTempo,juce::dontSendNotification);sync_.setToggleState(settings.beatSync,juce::dontSendNotification);energy_.setToggleState(settings.matchEnergy,juce::dontSendNotification);
        const auto s=controller_.status();constexpr const char* phases[]{"dj4.stopped","dj.loading","dj4.running","dj4.preloading","dj.analyzing","dj4.armed","dj4.transitioning","dj4.paused","dj4.complete","dj4.failed"};
        const auto now=s.currentPath.empty()?juce::String("--"):pathText(s.currentPath.stem());const auto next=s.nextPath.empty()?juce::String("--"):pathText(s.nextPath.stem());
        juce::String text=l10n::tr(failed_?"dj4.edit_failed":phases[unsigned(s.phase)]);text+="  "+juce::String(l10n::tr("dj4.now_next",{{"current",now},{"next",next}}));
        if(!s.candidates.empty()){const auto& p=s.candidates.front();text+="  "+juce::String(l10n::tr("dj4.plan",{{"point",juce::String(p.outgoingSeconds,2)},{"seconds",juce::String(p.durationSeconds,2)},{"confidence",juce::String(int(p.confidence*100))},{"progress",juce::String(int(s.progress*100))}}));text+="  "+juce::String(l10n::tr("dj4.bpm_difference",{{"bpm",juce::String(p.bpmDifference,2)}}));if(!p.reason.empty()){const char* reason=p.reason=="analysis_unavailable"?"dj4.fallback_analysis":p.reason=="unreliable_grid"?"dj4.fallback_grid":p.reason=="tempo_difference"?"dj4.fallback_tempo":p.reason=="late_or_short_track"?"dj4.fallback_short":"dj4.fallback_audio";text+="  "+juce::String(l10n::tr("dj4.fallback"))+": "+juce::String(l10n::tr(reason));}}
        if(!s.reason.empty())text+="  "+juce::String(operationMessage(s.reason));text+="  |  "+juce::String(l10n::tr("dj5.queue_count",{{"count",juce::String(workspace_.collections().queue.size())}}));status_.setText(text,juce::dontSendNotification);
        const bool active=s.phase!=engine::DjAutomixPhase::stopped && s.phase!=engine::DjAutomixPhase::complete && s.phase!=engine::DjAutomixPhase::failed && s.phase!=engine::DjAutomixPhase::paused;start_.setEnabled(!active);pause_.setEnabled(active);resume_.setEnabled(s.phase==engine::DjAutomixPhase::paused && s.reason!="manual_takeover" && s.reason!="streaming_stall");profile_.setEnabled(!active);length_.setEnabled(!active);seconds_.setEnabled(!active && settings.secondsMode);tempo_.setEnabled(!active);sync_.setEnabled(!active);energy_.setEnabled(!active);
    }
};
class EffectsPanel final:public juce::Component,private juce::Timer
{
public:
    EffectsPanel(control::CommandService& commands,unsigned deck):commands_(commands),engine_(commands.dj()),deck_(deck)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&slots_,&type_,&add_,&remove_,&bypass_,&status_,&viewport_})addAndMakeVisible(c);viewport_.setViewedComponent(&parameters_,false);
        slots_.setTitle(l10n::tr("dj.fx"));type_.setTitle(l10n::tr("common.add"));
        type_.addItem(l10n::tr("dj.filter"),1);type_.addItem(l10n::tr("dj.delay"),2);type_.addItem(l10n::tr("dj.reverb"),3);
        juce::StringArray names;const auto generation=commands.pluginCatalogGeneration();for(std::size_t offset=0;offset<512;offset+=128){const auto page=commands.pluginCatalog(offset,128,generation);if(!page.result.ok())break;for(const auto& entry:page.items)if(!entry.description.instrument && entry.metadataValidated && entry.processValidated && !entry.skipAutomatic){plugins_.push_back(entry);names.add(utf(entry.description.name));}if(!page.nextOffset)break;}type_.addItemList(names,4);type_.setSelectedId(1,juce::dontSendNotification);
        slots_.onChange=[this]{rebuildParameters();};add_.onClick=[this]
        {
            auto current=engine_.effects().status();std::vector<engine::DjEffectSlot> next;std::uint64_t id=1;for(const auto& slot:current.decks[deck_]){next.push_back(slot.slot);id=std::max(id,slot.slot.id+1);}engine::DjEffectSlot slot;slot.id=id;const auto type=type_.getSelectedId();
            if(type>=1 && type<=3)slot.kind=engine::DjEffectKind(type-1);else if(type>=4 && std::size_t(type-4)<plugins_.size()){slot.kind=engine::DjEffectKind::vst3;slot.plugin.description=plugins_[std::size_t(type-4)].description;slot.plugin.classId=plugins_[std::size_t(type-4)].classId;}else return;next.push_back(std::move(slot));outcome(engine_.setEffects(deck_,std::move(next)));timerCallback();
        };
        remove_.onClick=[this]{const auto current=engine_.effects().status();std::vector<engine::DjEffectSlot> next;for(const auto& slot:current.decks[deck_])if(slot.slot.id!=selected())next.push_back(slot.slot);outcome(engine_.setEffects(deck_,std::move(next)));timerCallback();};
        bypass_.onClick=[this]{outcome(engine_.setEffectBypassed(deck_,selected(),bypass_.getToggleState()));};setSize(700,520);startTimerHz(4);timerCallback();
    }
    ~EffectsPanel() override{stopTimer();viewport_.setViewedComponent(nullptr,false);}
    void paint(juce::Graphics& g) override{g.fillAll(theme::background);}
    void resized() override{auto a=getLocalBounds().reduced(12);auto row=a.removeFromTop(34);add_.setBounds(row.removeFromRight(110).reduced(2));type_.setBounds(row.reduced(2));row=a.removeFromTop(34);remove_.setBounds(row.removeFromRight(110).reduced(2));bypass_.setBounds(row.removeFromRight(100));slots_.setBounds(row.reduced(2));status_.setBounds(a.removeFromBottom(58));viewport_.setBounds(a);parameters_.setSize(viewport_.getMaximumVisibleWidth(),int(controls_.size())*36);for(unsigned n=0;n<controls_.size();++n){labels_[n]->setBounds(0,int(n)*36,210,34);controls_[n]->setBounds(212,int(n)*36,std::max(100,parameters_.getWidth()-214),34);}}
private:
    control::CommandService& commands_;engine::DjEngine& engine_;unsigned deck_;std::vector<control::PluginEntry> plugins_;
    l10n::ComboBox slots_,type_;l10n::TextButton add_{l10n::tr("common.add")},remove_{l10n::tr("common.remove")};l10n::ToggleButton bypass_{l10n::tr("fx.bypass")};l10n::Label status_;juce::Viewport viewport_;juce::Component parameters_;
    std::vector<std::unique_ptr<l10n::Slider>> controls_;std::vector<std::unique_ptr<l10n::Label>> labels_;std::vector<std::uint64_t> ids_;std::uint64_t displayedRevision_{~std::uint64_t{}},prepared_{~std::uint64_t{}};bool error_{};
    std::uint64_t selected() const{const int selected=slots_.getSelectedId()-1;return selected>=0 && std::size_t(selected)<ids_.size()?ids_[std::size_t(selected)]:0;}
    void outcome(bool ok){error_=!ok;}
    void timerCallback() override
    {
        const auto current=engine_.effects().status();if(current.revision!=displayedRevision_ || current.preparedRevision!=prepared_){const auto chosen=selected();ids_.clear();slots_.clear(juce::dontSendNotification);int n=0,chosenId=1;for(const auto& fx:current.decks[deck_]){ids_.push_back(fx.slot.id);if(chosen==fx.slot.id)chosenId=n+1;const char* key=fx.slot.kind==engine::DjEffectKind::filter?"dj.filter":fx.slot.kind==engine::DjEffectKind::delay?"dj.delay":"dj.reverb";++n;slots_.addItem(juce::String(n)+juce::String(u8" · ")+(fx.slot.kind==engine::DjEffectKind::vst3?utf(fx.slot.plugin.description.name):juce::String(l10n::tr(key))),n);}slots_.setSelectedId(ids_.empty()?0:chosenId,juce::dontSendNotification);displayedRevision_=current.revision;prepared_=current.preparedRevision;rebuildParameters();}
        for(const auto& slot:current.decks[deck_])if(slot.slot.id==selected())bypass_.setToggleState(slot.slot.bypassed,juce::dontSendNotification);
        const auto transport=engine_.status();const bool paused=!transport.decks[0].playing && !transport.decks[1].playing;add_.setEnabled(paused && !current.preparing && current.decks[deck_].size()<engine::DjEffects::maxSlots);remove_.setEnabled(paused && !current.preparing && selected()!=0);bypass_.setEnabled(selected()!=0);
        status_.setText(l10n::tr(!current.error.empty() || current.fault?"dj.fx_failed":error_ || !paused?"dj.fx_pause_required":current.preparing?"dj.fx_preparing":"dj.fx_latency",{{"frames",juce::String(current.latency)}}),juce::dontSendNotification);
    }
    void rebuildParameters()
    {
        controls_.clear();labels_.clear();const auto current=engine_.effects().status();const auto id=selected();for(const auto& slot:current.decks[deck_])if(slot.slot.id==id)for(const auto& p:slot.parameters)
        {if(controls_.size()>=engine::DjEffects::maxControls)break;const l10n::Text name=slot.slot.kind==engine::DjEffectKind::vst3?l10n::Text(utf(p.name)):l10n::tr(parameterKey(p.id));auto label=std::make_unique<l10n::Label>();label->setText(name,juce::dontSendNotification);parameters_.addAndMakeVisible(*label);labels_.push_back(std::move(label));auto control=std::make_unique<l10n::Slider>();control->setTitle(name);control->setRange(0,1,p.discrete && p.steps>1?1./(p.steps-1):.0001);control->setSliderStyle(juce::Slider::LinearHorizontal);control->setTextBoxStyle(juce::Slider::TextBoxRight,false,70,24);control->setValue(p.value,juce::dontSendNotification);auto* slider=control.get();control->onValueChange=[this,id,parameter=p.id,slider]{outcome(engine_.setEffectParameter(deck_,id,parameter,slider->getValue()));};parameters_.addAndMakeVisible(*control);controls_.push_back(std::move(control));}resized();
    }
};
class RoutingPanel final:public juce::Component,private juce::Timer
{
public:
    explicit RoutingPanel(control::CommandService& commands):commands_(commands),engine_(commands.dj())
    {
        for(auto* c:std::initializer_list<juce::Component*>{&master_,&cue_,&masterLabel_,&cueLabel_,&status_,&channel_,&controller_,&midi_,&reverse_})addAndMakeVisible(c);
        masterLabel_.setText(l10n::tr("dj.master_outputs"),juce::dontSendNotification);cueLabel_.setText(l10n::tr("dj.cue_outputs"),juce::dontSendNotification);
        master_.setTitle(l10n::tr("dj.master_outputs"));cue_.setTitle(l10n::tr("dj.cue_outputs"));channel_.setTitle(l10n::tr("style.channel"));
        master_.onChange=cue_.onChange=[this]{if(!updating_)error_=!engine_.setOutputRouting(unsigned(master_.getSelectedId()-1),unsigned(cue_.getSelectedId()-1));};
        channel_.addItem(l10n::tr("dj.midi_omni"),1);for(int n=1;n<=16;++n)channel_.addItem(juce::String(n),n+1);controller_.setRange(-1,127,1);controller_.setTextBoxStyle(juce::Slider::TextBoxLeft,false,65,24);controller_.setTitle(l10n::tr("dj.midi_cc"));midi_.setText(l10n::tr("dj.midi_cc"),juce::dontSendNotification);const auto mapping=engine_.midiCrossfader();channel_.setSelectedId(mapping[0]+1,juce::dontSendNotification);controller_.setValue(mapping[1],juce::dontSendNotification);reverse_.setToggleState(mapping[2]!=0,juce::dontSendNotification);
        channel_.onChange=controller_.onValueChange=reverse_.onClick=[this]{if(!updating_)engine_.setMidiCrossfader(unsigned(channel_.getSelectedId()-1),int(controller_.getValue()),reverse_.getToggleState());};setSize(660,280);startTimerHz(2);timerCallback();
    }
    void paint(juce::Graphics& g) override{g.fillAll(theme::background);}
    void resized() override{auto a=getLocalBounds().reduced(12);for(auto pair:{std::pair{&masterLabel_,&master_},std::pair{&cueLabel_,&cue_}}){auto row=a.removeFromTop(38);pair.first->setBounds(row.removeFromLeft(180));pair.second->setBounds(row.reduced(2));}midi_.setBounds(a.removeFromTop(30));auto row=a.removeFromTop(38);channel_.setBounds(row.removeFromLeft(140).reduced(2));reverse_.setBounds(row.removeFromRight(160));controller_.setBounds(row);status_.setBounds(a);}
private:
    control::CommandService& commands_;engine::DjEngine& engine_;l10n::ComboBox master_,cue_,channel_;l10n::Slider controller_;l10n::Label masterLabel_,cueLabel_,midi_,status_;l10n::ToggleButton reverse_{l10n::tr("dj.midi_reverse")};bool updating_{},error_{};std::vector<std::string> outputs_;
    void timerCallback() override
    {
        const juce::ScopedValueSetter<bool> updating(updating_,true);const auto routing=engine_.routing();const auto device=commands_.deviceState();const auto outputs=device?device->activeOutputs:std::vector<std::string>{};if(outputs!=outputs_ || master_.getNumItems()==0){outputs_=outputs;master_.clear(juce::dontSendNotification);cue_.clear(juce::dontSendNotification);for(unsigned n=0;n<16;++n){const auto first=n*2;const auto name=first+1<outputs.size()?utf(outputs[first])+" / "+utf(outputs[first+1]):juce::String(first+1)+" / "+juce::String(first+2)+juce::String(u8" · ")+l10n::tr("dj.unavailable");master_.addItem(name,int(n+1));cue_.addItem(name,int(n+1));}}master_.setSelectedId(int(routing.masterPair+1),juce::dontSendNotification);cue_.setSelectedId(int(routing.cuePair+1),juce::dontSendNotification);status_.setText(l10n::tr(error_?"dj.routing_invalid":!routing.deviceReady?"dj.device_required":!routing.cueAvailable?"dj.cue_stereo_limit":routing.masterFallback?"dj.routing_fallback":"dj.routing_ready"),juce::dontSendNotification);
    }
};
}
juce::Component* createDjAutomixPanel(control::CommandService& commands){return new AutomixPanel(commands);}
juce::Component* createDjLibraryPanel(control::CommandService& commands){return new LibraryPanel(commands);}
juce::Component* createDjEffectsPanel(control::CommandService& commands,unsigned deck){return new EffectsPanel(commands,deck);}
juce::Component* createDjRoutingPanel(control::CommandService& commands){return new RoutingPanel(commands);}
}

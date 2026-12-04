#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ArrangerView.h>
namespace opendaw::ui {
void ArrangerView::copyClipsToClipboard(bool cut){if(!commands_.clipSelection().empty())send(control::ClipClipboard{cut?control::ClipClipboardKind::cut:control::ClipClipboardKind::copy,commands_.clipSelection()});}
void ArrangerView::pasteClips(){const auto tick=std::clamp(static_cast<model::Tick>(playhead_),model::Tick{0},model::maxTimelineTicks);send(control::ClipClipboard{control::ClipClipboardKind::paste,{},tick,selectedTrack_});}
bool ArrangerView::keyPressed(const juce::KeyPress& key)
{
    if(dynamic_cast<l10n::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))return false;
    const auto command=key.getModifiers().isCtrlDown() || key.getModifiers().isCommandDown();const auto letter=juce::CharacterFunctions::toLowerCase(juce::juce_wchar(key.getKeyCode()));
    if(command && letter=='c'){copyClipsToClipboard();return true;}if(command && letter=='x'){copyClipsToClipboard(true);return true;}if(command && letter=='v'){pasteClips();return true;}if(command && letter=='d'){copySelectedClip();return true;}
    if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){deleteSelection();return true;}return false;
}
void ArrangerView::finishGroupDrag()
{
    if(groupPreview_.empty())return;
    if(copying_ && !resizing_){
        // Existing copy commands preserve all clip parameters. One transaction snapshots a single-cluster paste.
        const auto first=std::min_element(groupPreview_.begin(),groupPreview_.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});
        send(control::ClipClipboard{control::ClipClipboardKind::duplicate,dragIds_,first->tick,groupPreview_.front().track});
    }else send(control::ClipTransaction{groupPreview_});
    groupPreview_.clear();
}
void ArrangerView::showClipMenu(juce::Point<int> point)
{
    juce::PopupMenu menu;const bool chosen=!commands_.clipSelection().empty();menu.addItem(1,"Ausschneiden (Strg+X)",chosen);menu.addItem(2,"Kopieren (Strg+C)",chosen);menu.addItem(3,juce::String::fromUTF8("Einfügen am Playhead (Strg+V)"),commands_.clipClipboardSize()>0);menu.addItem(4,"Duplizieren (Strg+D)",chosen);menu.addItem(5,juce::String::fromUTF8("Löschen (Entf)"),chosen);if(audioIds_.contains(selectedClip_))menu.addItem(6,"Audio-Einstellungen ...");
    if(audioIds_.contains(selectedClip_))
    {
        menu.addSeparator();menu.addItem(7,l10n::tr("cluster.arranger.analysis"));
        menu.addItem(8,l10n::tr("cluster.arranger.analysisLocal"));
        menu.addItem(9,l10n::tr("cluster.arranger.jobs"));
    }
    std::vector<model::ObjectId> overlapIds;juce::PopupMenu overlapping;for(std::size_t row=0;row<tracks_.size();++row)for(const auto& c:tracks_[row].clips)if(clipBounds(row,c).contains(point)){overlapping.addItem(100+int(overlapIds.size()),juce::String::fromUTF8(c.name.c_str())+" ["+juce::String(c.id)+"]");overlapIds.push_back(c.id);}if(overlapIds.size()>1)menu.addSubMenu(juce::String::fromUTF8("Clip an dieser Position wählen"),overlapping);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(juce::Rectangle<int>(point.x,point.y,1,1))),[safe=juce::Component::SafePointer<ArrangerView>(this),overlapIds,clip=selectedClip_,generation=commands_.projectGeneration()](int id){if(!safe || safe->commands_.projectGeneration()!=generation)return;if(id==9){safe->showClipClusterJobs(clip);return;}if(id==7 || id==8){safe->submitClusterAnalysis(clip,id==8);return;}if(id>=100 && std::size_t(id-100)<overlapIds.size()){safe->selectClip(overlapIds[std::size_t(id-100)]);return;}switch(id){case 1:safe->copyClipsToClipboard(true);break;case 2:safe->copyClipsToClipboard();break;case 3:safe->pasteClips();break;case 4:safe->copySelectedClip();break;case 5:safe->deleteSelection();break;case 6:safe->showAudioMenu(safe->selectedTrack_,model::Tick(safe->playhead_));break;}});
}
bool ArrangerView::matchesClipStateForTest() const {return revision_==commands_.snapshot().revision;}

bool ArrangerView::dragClipForTest(model::ObjectId id)
{
    refresh();selectClip(id);for(std::size_t row=0;row<tracks_.size();++row)for(const auto& c:tracks_[row].clips)if(c.id==id){auto from=clipBounds(row,c).getPosition().translated(20,rowHeight/2-3),to=from.translated(juce::roundToInt(pixelsPerQuarter),0);
        auto event=[&](auto point,bool drag){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),from.toFloat(),juce::Time::getCurrentTime(),1,drag);};
        const auto revision=commands_.snapshot().revision;mouseDown(event(from,false));mouseDrag(event(to,true));if(commands_.snapshot().revision!=revision)return false;mouseUp(event(to,true));return commands_.snapshot().revision==revision+1;
    }return false;
}
bool ArrangerView::runClipEditingSmokeTest()
{
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    refresh();pixelsPerQuarter=28;viewStart_=scrollY_=0;updateScrollbars();const auto all=commands_.tracks().items;require(all.size()==4,"Four QA tracks");const auto first=commands_.clips(all[0].id).items;require(first.size()==2,"Two MIDI clips");const auto midi=first[0].id,other=first[1].id;const auto audio=commands_.audioClips(all[2].id).items[0].id;
    auto point=[&](model::ObjectId id,bool right=false,bool left=false){for(std::size_t row=0;row<tracks_.size();++row)for(const auto& c:tracks_[row].clips)if(c.id==id){auto b=clipBounds(row,c);return juce::Point<int>(right?b.getRight()-std::min(2,b.getWidth()-1):left?b.getX()+1:b.getX()+20,b.getCentreY());}throw std::runtime_error("Visible test clip");};
    auto event=[&](juce::Point<int> p,juce::Point<int> down,bool drag,int mods){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|mods),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,drag);};
    auto click=[&](auto id,int mods=0){auto p=point(id);mouseDown(event(p,p,false,mods));mouseUp(event(p,p,false,mods));};
    auto drag=[&](auto from,int dx,int dy=0,int mods=0){require(timeline().contains(from),"Gesture starts inside visible timeline");auto to=from.translated(dx,dy);const auto revision=commands_.snapshot().revision;mouseDown(event(from,from,false,mods));mouseDrag(event(to,from,true,mods));require(commands_.snapshot().revision==revision,"Preview has no history mutation");mouseUp(event(to,from,true,mods));if(commands_.snapshot().revision!=revision+1)throw std::runtime_error("Gesture revision dx="+std::to_string(dx)+" dy="+std::to_string(dy)+" x="+std::to_string(from.x)+" y="+std::to_string(from.y)+" mods="+std::to_string(mods)+" count="+std::to_string(commands_.clipSelection().size()));};
    auto undo=[&]{require(send(control::Undo{}).ok(),"GUI Undo");};
    const auto original=commands_.notes(midi).items;
    click(midi);drag(point(midi),28);require(commands_.musicalTick(commands_.clip(midi).clip.position)==960,"Snapped horizontal move");undo();
    drag(point(midi),3,0,juce::ModifierKeys::altModifier);require(commands_.musicalTick(commands_.clip(midi).clip.position).value()%960!=0,"Alt free move");undo();
    drag(point(midi,true),-112);require(commands_.clip(midi).clip.lengthTicks==3840 && commands_.notes(midi).items==original,"Shorten retains hidden notes");
    drag(point(midi,true),112);require(commands_.clip(midi).clip.lengthTicks==7680 && commands_.notes(midi).items==original,"Extend restores source notes");
    send(control::ClipTransaction{{{control::ClipChangeKind::resize,midi,0,0,1}}});drag(point(midi,true),28);require(commands_.clip(midi).clip.lengthTicks>=960,"One-tick clip right edge can grow");undo();undo();
    drag(point(midi,false,true),28);require(commands_.clip(midi).clip.sourceOffsetTicks==960,"MIDI left edge trim");undo();
    click(midi);copyClipsToClipboard();setPlayhead(15360);pasteClips();require(commands_.snapshot().clipCount==4,"Copy and paste");copySelectedClip();require(commands_.snapshot().clipCount==5,"Duplicate");undo();undo();
    click(midi);click(other,juce::ModifierKeys::ctrlModifier);require(commands_.clipSelection().size()==2,"Control multi-selection");
    drag(point(midi),28,rowHeight);require(commands_.clips(all[1].id).items.size()==2 && commands_.clips(all[0].id).items.empty(),"Group vertical/horizontal move");undo();
    click(midi);click(other,juce::ModifierKeys::shiftModifier);require(commands_.clipSelection().size()==2,"Shift range selection");copyClipsToClipboard(true);require(commands_.snapshot().clipCount==1,"Group cut");undo();
    selectTrack(all[0].id);setPlayhead(15360);pasteClips();require(commands_.snapshot().clipCount==5,"Cut clipboard remains after undo; relative paste");deleteSelection();require(commands_.snapshot().clipCount==3,"Group delete");undo();undo();
    selectTrack(all[2].id);vertical_.setCurrentRangeStart(rowHeight*2);scrollBarMoved(&vertical_,vertical_.getCurrentRangeStart());click(audio);drag(point(audio,false,true),28);require(commands_.audioClips(all[2].id).items[0].sourceOffsetFrames==24000,"Audio left sample offset");undo();
    drag(point(audio,true),-112);require(model::audioClipFrames(commands_.audioClips(all[2].id).items[0])==96000,"Audio right edge");undo();
    drag(point(audio),28,rowHeight);require(commands_.audioClips(all[3].id).items[0].id==audio,"Audio compatible track move");undo();
    selectClip(midi);return true;
}
}

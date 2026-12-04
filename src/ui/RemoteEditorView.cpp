#include <opendaw/ui/Localization.h>
#include "RemoteEditorView.h"
#include "RemoteEditorGeometry.h"
#include <opendaw/ui/Theme.h>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
namespace opendaw::ui
{
namespace
{
class Decoder
{
public:
    struct Picture{juce::Image image;std::shared_ptr<const control::EditorFrame> frame;};
    Decoder():worker_([this](std::stop_token stop){while(!stop.stop_requested()){std::shared_ptr<const control::EditorFrame> frame;{std::unique_lock lock(mutex_);wake_.wait_for(lock,std::chrono::milliseconds(100),[&]{return stop.stop_requested() || bool(job_);});if(stop.stop_requested())break;frame=std::move(job_);}if(!frame || !control::editorJpegSize(frame->jpeg,frame->width,frame->height))continue;auto image=juce::ImageFileFormat::loadFrom(frame->jpeg.data(),frame->jpeg.size());if(!image.isValid() || image.getWidth()!=frame->width || image.getHeight()!=frame->height)continue;std::lock_guard lock(mutex_);picture_={image,frame};}}){}
    ~Decoder(){worker_.request_stop();wake_.notify_one();if(worker_.joinable())worker_.join();}
    void enqueue(std::shared_ptr<const control::EditorFrame> frame){std::lock_guard lock(mutex_);job_=std::move(frame);wake_.notify_one();}
    Picture picture() const{std::lock_guard lock(mutex_);return picture_;}
private:
    mutable std::mutex mutex_;std::condition_variable wake_;std::shared_ptr<const control::EditorFrame> job_;Picture picture_;std::jthread worker_;
};
int protocolKey(int code)
{
    if(code>='a' && code<='z')return code-32;if(code>=48 && code<=90)return code;
    if(code>=juce::KeyPress::F1Key && code<=juce::KeyPress::F12Key)return 0x70+code-juce::KeyPress::F1Key;
    if(code==juce::KeyPress::leftKey)return 37;if(code==juce::KeyPress::upKey)return 38;if(code==juce::KeyPress::rightKey)return 39;if(code==juce::KeyPress::downKey)return 40;
    if(code==juce::KeyPress::homeKey)return 36;if(code==juce::KeyPress::endKey)return 35;if(code==juce::KeyPress::pageUpKey)return 33;if(code==juce::KeyPress::pageDownKey)return 34;if(code==juce::KeyPress::deleteKey)return 46;if(code==juce::KeyPress::backspaceKey)return 8;if(code==juce::KeyPress::returnKey)return 13;if(code==juce::KeyPress::escapeKey)return 27;if(code==juce::KeyPress::tabKey)return 9;if(code==juce::KeyPress::spaceKey)return 32;return 0;
}
class Viewer final:public juce::Component,private juce::Timer
{
public:
    Viewer(bridge::cluster::HostResources& r,juce::String host,juce::String request,model::ObjectId slot)
        :resources_(r),host_(std::move(host)),request_(std::move(request)),slot_(slot)
    {
        setWantsKeyboardFocus(true);
        const auto rows=resources_.catalog(host_,"slots")["rows"];
        if(rows.isArray())for(const auto& row:*rows.getArray())if(row["id"].toString()==bridge::id(slot_).toString()){plugin_=row["key"].toString()+":"+row["classId"].toString();name_=row["name"].toString();}
        if(plugin_.isEmpty())plugin_="slot:"+bridge::id(slot_).toString();
        if(name_.isEmpty())name_="Remote-Plugin";
        zoom_=resources_.preferences().scale;
        for(auto* c:std::initializer_list<juce::Component*>{&zoomBox_,&smaller_,&larger_,&original_,&full_,&input_,&reconnect_,&end_,&back_})addAndMakeVisible(c);
        zoomBox_.addItem("An Fenster anpassen",1);for(int value:{100,125,150,175,200})zoomBox_.addItem(juce::String(value)+" %",value);
        zoomBox_.setSelectedId(zoom_,juce::dontSendNotification);
        zoomBox_.onChange=[this]{setZoom(zoomBox_.getSelectedId()==1?0:zoomBox_.getSelectedId());};
        smaller_.onClick=[this]{setZoom(std::max(100,(zoom_?zoom_:100)-25));};larger_.onClick=[this]{setZoom(std::min(200,(zoom_?zoom_:100)+25));};
        original_.onClick=[this]{setZoom(100);};
        full_.onClick=[this]{if(auto* w=findParentComponentOfClass<juce::DocumentWindow>()){w->setFullScreen(!w->isFullScreen());setZoom(0);}};
        input_.setToggleState(true,juce::dontSendNotification);input_.onClick=[this]{if(!input_.getToggleState())release();};
        reconnect_.onClick=[this]{release();resources_.closeEditor(request_);pending_=resources_.command(host_,bridge::object({{"op","pluginEditorOpen"},{"slot",bridge::id(slot_)}}));picture_={};};
        end_.onClick=[this]{release();resources_.closeEditor(request_);picture_={};};
        back_.onClick=[this]{close();if(auto* w=findParentComponentOfClass<juce::DocumentWindow>())w->setVisible(false);};
        const auto saved=resources_.preferences().window(host_,plugin_);
        restoredSize_=saved.isObject();if(saved.isObject()){zoom_=int(saved["scale"]);if(zoom_ && control::RemotePluginPreferences::validScale(zoom_)!=zoom_)zoom_=0;zoomBox_.setSelectedId(zoom_?zoom_:1,juce::dontSendNotification);}
        setSize(saved.isObject()?std::clamp(int(saved["width"]),360,8192):760,saved.isObject()?std::clamp(int(saved["height"]),240,8192):600);
        startTimerHz(30);
    }
    ~Viewer() override{close();}
    void close(){if(closed_)return;closed_=true;release();resources_.closeEditor(request_);stopTimer();(void)resources_.preferences().storeWindow(host_,plugin_,getWidth(),getHeight(),zoom_);}
    juce::String title()const{return name_+" | "+resources_.hostLabel(host_);}
    bool exerciseForTest(int zoom,double x,double y,int kind,double wheel)
    {
        if(!picture_.frame)return false;if(zoom_!=zoom)setZoom(zoom);
        const auto point=juce::Point<float>{display_.getX()+float(x/picture_.frame->logicalWidth)*display_.getWidth(),display_.getY()+float(y/picture_.frame->logicalHeight)*display_.getHeight()};
        const juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),point,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),point,juce::Time::getCurrentTime(),1,kind==0);
        if(kind==1)mouseDown(event);else if(kind==2)mouseUp(event);else if(kind==0)mouseDrag(event);else if(kind==3){juce::MouseWheelDetails details;details.deltaY=float(wheel);mouseWheelMove(event,details);}else return false;
        return true;
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(theme::panel);g.setColour(theme::text);g.setFont(14);g.drawText(title(),getLocalBounds().removeFromTop(28).reduced(10,0),juce::Justification::centredLeft);
        if(picture_.image.isValid()){juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(imageArea_.toNearestInt());g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(picture_.image,display_);g.setColour(theme::line);g.drawRect(display_);}
        g.setColour(theme::muted);g.setFont(12);g.drawFittedText(status_,getLocalBounds().removeFromBottom(54).reduced(10,2),juce::Justification::centredLeft,3);
    }
    void resized() override
    {
        auto r=getLocalBounds().withTrimmedTop(30).reduced(8,0);auto row=r.removeFromTop(30);
        zoomBox_.setBounds(row.removeFromLeft(180).reduced(2));smaller_.setBounds(row.removeFromLeft(35).reduced(2));larger_.setBounds(row.removeFromLeft(35).reduced(2));original_.setBounds(row.removeFromLeft(105).reduced(2));full_.setBounds(row.removeFromLeft(95).reduced(2));input_.setBounds(row);
        row=r.removeFromTop(30);reconnect_.setBounds(row.removeFromLeft(170).reduced(2));end_.setBounds(row.removeFromLeft(170).reduced(2));back_.setBounds(row.removeFromLeft(170).reduced(2));
        imageArea_=r.withTrimmedBottom(58).toFloat();
        display_=picture_.frame?remoteEditorBounds(imageArea_,picture_.frame->logicalWidth,picture_.frame->logicalHeight,zoom_):imageArea_;
    }
    void mouseMove(const juce::MouseEvent& e) override{if(position(e,false))send(control::EditorInputKind::move);}
    void mouseDown(const juce::MouseEvent& e) override{if(!position(e,false))return;grabKeyboardFocus();clicks_=std::clamp(e.getNumberOfClicks(),1,4);heldButton_=e.mods.isLeftButtonDown()?1:e.mods.isRightButtonDown()?2:3;send(control::EditorInputKind::down,heldButton_);}
    void mouseDrag(const juce::MouseEvent& e) override{if(heldButton_ && position(e,true))send(control::EditorInputKind::move);}
    void mouseUp(const juce::MouseEvent& e) override{if(heldButton_ && position(e,true))send(control::EditorInputKind::up,heldButton_);heldButton_=0;}
    void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& wheel) override{if(position(e,false))send(control::EditorInputKind::wheel,0,0,{},std::clamp(double(wheel.deltaX)*8,-10.0,10.0),std::clamp(double(wheel.deltaY)*8,-10.0,10.0));}
    bool keyPressed(const juce::KeyPress& key) override
    {
        if(!input_.getToggleState() || resources_.editorStatus(request_)["state"].toString()!="active")return false;
        const auto code=protocolKey(key.getKeyCode());if(!code)return false;keys_[key.getKeyCode()]=code;
        const auto mods=key.getModifiers();const auto text=mods.isCtrlDown() || mods.isAltDown() || mods.isCommandDown()?juce::String{}:juce::String::charToString(key.getTextCharacter());
        send(control::EditorInputKind::keyDown,0,code,text.toStdString());return true;
    }
    bool keyStateChanged(bool down) override
    {if(!down)for(auto at=keys_.begin();at!=keys_.end();)if(!juce::KeyPress::isKeyCurrentlyDown(at->first)){send(control::EditorInputKind::keyUp,0,at->second);at=keys_.erase(at);}else ++at;return true;}
    void focusLost(FocusChangeType) override{release();}
private:
    bridge::cluster::HostResources& resources_;juce::String host_,request_,status_,plugin_,name_,pending_;model::ObjectId slot_{};
    Decoder decoder_;Decoder::Picture picture_;juce::Rectangle<float> display_,imageArea_;
    l10n::ComboBox zoomBox_;l10n::TextButton smaller_{"-"},larger_{"+"},original_{"Original"},full_{"Vollbild"},reconnect_{"Wiederverbinden"},end_{"Freigabe beenden"},back_{"Zur Host-Auswahl"};l10n::ToggleButton input_{"Eingabe"};
    int zoom_{100},clicks_{1};bool closed_{},restoredSize_{},initialFrame_{true};std::uint64_t queued_{},sequence_{},shown_{};std::map<int,int> keys_;int heldButton_{};double x_{},y_{},lastHold_{};std::uint64_t frames_{};double started_=juce::Time::getMillisecondCounterHiRes(),fps_{};
    void setZoom(int zoom)
    {
        release();zoom_=zoom;zoomBox_.setSelectedId(zoom?zoom:1,juce::dontSendNotification);
        if(zoom && picture_.frame)if(auto* w=findParentComponentOfClass<juce::DocumentWindow>())if(!w->isFullScreen()){const auto b=w->getContentComponentBorder();w->setSize(std::max(560,picture_.frame->logicalWidth*zoom/100+16+b.getLeftAndRight()),std::max(280,picture_.frame->logicalHeight*zoom/100+148+b.getTopAndBottom()));}
        resized();repaint();
    }
    bool position(const juce::MouseEvent& e,bool dragging)
    {
        if(!picture_.frame || !input_.getToggleState() || (!dragging && !imageArea_.contains(e.position)))return false;
        const auto p=remoteEditorPosition(display_,e.position,picture_.frame->logicalWidth,picture_.frame->logicalHeight,dragging);if(!p)return false;x_=p->x;y_=p->y;return true;
    }
    void send(control::EditorInputKind kind,int button=0,int key=0,const std::string& text={},double wx=0,double wy=0)
    {
        if(!picture_.frame || !isShowing() || resources_.editorStatus(request_)["state"].toString()!="active" || (!input_.getToggleState() && kind!=control::EditorInputKind::release))return;
        const auto mods=juce::ModifierKeys::getCurrentModifiers();control::EditorInput input;input.kind=kind;input.sequence=++sequence_;input.frame=picture_.frame->sequence;input.width=picture_.frame->logicalWidth;input.height=picture_.frame->logicalHeight;input.x=x_;input.y=y_;input.button=button;input.clicks=clicks_;input.key=key;input.text=text;input.wheelX=wx;input.wheelY=wy;input.modifiers=(mods.isShiftDown()?1:0)|(mods.isCtrlDown()?2:0)|(mods.isAltDown()?4:0)|(mods.isCommandDown()?8:0);(void)resources_.editorInput(request_,input);
    }
    void release(){if(heldButton_ || !keys_.empty())send(control::EditorInputKind::release);heldButton_=0;keys_.clear();}
    void timerCallback() override
    {
        if(pending_.isNotEmpty())
        {
            const auto result=resources_.operation(pending_);if(result["state"].toString()!="pending")
            {
                if(result["state"].toString()=="assigned" && resources_.watchEditor(host_,result["editor"].toString(),result["editorSession"].toString())){request_=result["editor"].toString();queued_=shown_=sequence_=0;decoder_.enqueue({});}
                pending_.clear();
            }
        }
        const auto state=resources_.editorStatus(request_);const auto now=juce::Time::getMillisecondCounterHiRes();
        if(state["state"].toString()!="active"){release();picture_={};status_=state["state"].toString()+" | "+state["error"].toString()+l10n::tr("remote.parameter_available").render();repaint();return;}
        if(const auto frame=resources_.editorFrame(request_);frame && frame->sequence!=queued_){queued_=frame->sequence;decoder_.enqueue(frame);}
        const auto decoded=decoder_.picture();if(decoded.frame && decoded.frame==resources_.editorFrame(request_) && decoded.frame->sequence!=shown_){picture_=decoded;shown_=decoded.frame->sequence;++frames_;if(initialFrame_ && !restoredSize_)setZoom(zoom_);initialFrame_=false;resized();repaint();}
        if((heldButton_ || !keys_.empty()) && hasKeyboardFocus(true) && now-lastHold_>300){send(control::EditorInputKind::move);lastHold_=now;}
        if(now-started_>1000){fps_=double(frames_)*1000/(now-started_);frames_=0;started_=now;}
        const auto approval=state["approval"].toString();
        const auto scope=approval=="persistent"?"Dauerhaft":approval=="session"?"Sitzung":approval=="once"?"Einmalig":"Freigegeben";
        status_="Verbunden | "+juce::String(scope)+" | "+juce::String(fps_,1)+" FPS | Aufnahme "+juce::String(double(state["captureCostMs"]),1)+" ms | JPEG "+juce::String(double(state["encodeCostMs"]),1)+" ms\nFokus: "+juce::String(hasKeyboardFocus(true) && input_.getToggleState()?"dieses Fenster":"keine Eingabe")+" | "+state["error"].toString();repaint();
    }
};
class ViewerWindow final:public juce::DocumentWindow
{
public:
    ViewerWindow(bridge::cluster::HostResources& resources,const juce::String& host,const juce::String& request,model::ObjectId slot):DocumentWindow("Remote-Plugin",theme::panel,allButtons)
    {setUsingNativeTitleBar(true);auto* viewer=new Viewer(resources,host,request,slot);setName(viewer->title());setContentOwned(viewer,true);setResizable(true,false);setResizeLimits(560,280,16384,16384);centreWithSize(getWidth(),getHeight());setVisible(true);}
    void closeButtonPressed() override{static_cast<Viewer*>(getContentComponent())->close();setVisible(false);}
};
}
std::unique_ptr<juce::DocumentWindow> createRemoteEditorViewer(bridge::cluster::HostResources& resources,const juce::String& host,const juce::String& request,const juce::String& session,model::ObjectId slot)
{if(!resources.watchEditor(host,request,session))return {};return std::make_unique<ViewerWindow>(resources,host,request,slot);}
bool exerciseRemoteEditorViewerForTest(juce::DocumentWindow& window,int zoom,double x,double y,int kind,double wheel)
{auto* viewer=dynamic_cast<Viewer*>(window.getContentComponent());return viewer && viewer->exerciseForTest(zoom,x,y,kind,wheel);}
}

#include "NativeEditorSurface.h"
#include <opendaw/control/PluginProgress.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>
#include <set>
#include <map>
#include <cmath>
#include <tuple>
#include <mutex>
#include <atomic>
namespace opendaw::plugins
{
namespace
{
std::mutex errorMutex;std::map<Display*,std::atomic<int>*> ownDisplays;XErrorHandler previousHandler{};
int windowError(Display* display,XErrorEvent* event)
{
    XErrorHandler other{};
    {std::lock_guard lock(errorMutex);const auto at=ownDisplays.find(display);if(at!=ownDisplays.end()){at->second->store(event->error_code);return 0;}other=previousHandler;}
    return other?other(display,event):0;
}
class XSurface final:public NativeEditorSurface
{
public:
    explicit XSurface(juce::Component& editor)
    {
        root_=Window(reinterpret_cast<std::uintptr_t>(editor.getPeer()->getNativeHandle()));display_=XOpenDisplay(nullptr);
        if(!display_)return;
        {std::lock_guard lock(errorMutex);if(ownDisplays.empty())previousHandler=XSetErrorHandler(windowError);ownDisplays.emplace(display_,&error_);}
        library_=dlopen("libXcomposite.so.1",RTLD_NOW|RTLD_LOCAL);if(!library_)return;
        query_=reinterpret_cast<Query>(dlsym(library_,"XCompositeQueryVersion"));redirect_=reinterpret_cast<Redirect>(dlsym(library_,"XCompositeRedirectWindow"));unredirect_=reinterpret_cast<Redirect>(dlsym(library_,"XCompositeUnredirectWindow"));name_=reinterpret_cast<Name>(dlsym(library_,"XCompositeNameWindowPixmap"));
        int major{},minor{};if(!query_ || !redirect_ || !unredirect_ || !name_ || !query_(display_,&major,&minor) || (major==0 && minor<2))return;
        int event{},error{};if(!XQueryExtension(display_,"Composite",&event,&event,&error))return;
        // Automatic redirection of this owned window includes its child hierarchy.
        // No monitor/root-window screenshot, XTest or global pointer warp.
        redirect_(display_,root_,0);XSync(display_,False);ready_=error_.load()==0;
    }
    ~XSurface() override{if(display_){if(pixmap_)XFreePixmap(display_,pixmap_);if(ready_)unredirect_(display_,root_,0);XSync(display_,False);{std::lock_guard lock(errorMutex);ownDisplays.erase(display_);if(ownDisplays.empty())XSetErrorHandler(previousHandler);}XCloseDisplay(display_);}if(library_)dlclose(library_);}
    bool ready() const{return ready_;}
    juce::String name() const override{return "X11/XWayland Composite owned-window pixmap / scoped XSendEvent (experimental)";}
    NativeEditorCapture capture(juce::Component& editor) override
    {
        const auto begin=std::chrono::steady_clock::now();if(!ready_ || !valid(editor))return {{},0,0,0,0,juce::String::fromUTF8("X11-Fenster nicht verfügbar; Parametersteuerung verwenden")};
        if(error_.exchange(0))return {{},0,0,0,0,juce::String::fromUTF8("X11-Pixmap oder Unterfenster hat sich geändert; Aufnahme wird erneut versucht")};
        XWindowAttributes attrs{};if(!XGetWindowAttributes(display_,root_,&attrs) || attrs.map_state!=IsViewable)return {};
        if(!attrs.visual || attrs.visual->c_class!=TrueColor)return {{},0,0,0,0,juce::String::fromUTF8("X11-Visual nicht sicher unterstützt; Parametersteuerung verwenden")};
        if(attrs.width<1 || attrs.height<1 || std::uint64_t(attrs.width)*attrs.height>8*1024*1024)return {};
        if(pixmap_ && (width_!=attrs.width || height_!=attrs.height)){XFreePixmap(display_,pixmap_);pixmap_=0;}
        if(!pixmap_){pixmap_=name_(display_,root_);width_=attrs.width;height_=attrs.height;}if(!pixmap_)return {{},0,0,0,0,"XComposite-Pixmap fehlt; Parametersteuerung verwenden"};
        const auto scale=editor.getPeer()->getPlatformScaleFactor();const auto b=editor.getTopLevelComponent()->getLocalArea(&editor,editor.getLocalBounds());
        const int x=int(std::lround(b.getX()*scale)),y=int(std::lround(b.getY()*scale)),w=int(std::lround(b.getWidth()*scale)),h=int(std::lround(b.getHeight()*scale));
        if(x<0 || y<0 || w<1 || h<1 || x+w>width_ || y+h>height_)return {};
        auto* source=XGetImage(display_,pixmap_,x,y,unsigned(w),unsigned(h),AllPlanes,ZPixmap);if(!source)return {{},0,0,0,0,juce::String::fromUTF8("XComposite-Fensteraufnahme nicht möglich")};
        juce::Image image(juce::Image::RGB,w,h,false,juce::SoftwareImageType());
        {juce::Image::BitmapData dest(image,juce::Image::BitmapData::writeOnly);
            const auto channel=[](unsigned long v,unsigned long mask){if(!mask)return juce::uint8(0);while(!(mask&1)){mask>>=1;v>>=1;}return juce::uint8((v&mask)*255/mask);};
            // A named Composite pixmap has no associated Visual. XGetImage may
            // therefore return zero colour masks despite valid pixel bytes.
            // Use the explicitly owned window's TrueColor visual, never root pixels.
            for(int row=0;row<h;++row)for(int col=0;col<w;++col){const auto p=XGetPixel(source,col,row);dest.setPixelColour(col,row,juce::Colour(channel(p,attrs.visual->red_mask),channel(p,attrs.visual->green_mask),channel(p,attrs.visual->blue_mask)));}}
        XDestroyImage(source);return {image,editor.getWidth(),editor.getHeight(),double(control::pluginProgressClock()),std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count(),{}};
    }
    bool input(juce::Component& editor,const control::EditorInput& input,juce::String& error,control::Error&) override
    {
        if(input.kind==control::EditorInputKind::release)
        {if(editor.getPeer() && Window(reinterpret_cast<std::uintptr_t>(editor.getPeer()->getNativeHandle()))==root_)release();else{keys_.clear();buttons_.clear();targets_.clear();}return true;}
        if(!valid(editor)){error=juce::String::fromUTF8("Freigegebenes X11-Fenster nicht mehr gültig");return false;}
        Window focus{};int revert{};XGetInputFocus(display_,&focus,&revert);
        if(!descendant(focus)){error=juce::String::fromUTF8("X11-Tastaturfokus liegt außerhalb des freigegebenen Fensters");return false;}
        const auto scale=editor.getPeer()->getPlatformScaleFactor();const auto b=editor.getTopLevelComponent()->getLocalArea(&editor,editor.getLocalBounds());
        const int rootX=int(std::lround((b.getX()+input.x*b.getWidth()/std::max(1,editor.getWidth()))*scale)),rootY=int(std::lround((b.getY()+input.y*b.getHeight()/std::max(1,editor.getHeight()))*scale));
        Window target=root_,child{};int x=rootX,y=rootY;
        for(int i=0;i<32;++i){int tx{},ty{};if(!XTranslateCoordinates(display_,root_,target,rootX,rootY,&tx,&ty,&child))break;x=tx;y=ty;if(!child)break;target=child;}
        if(!descendant(target)){error=juce::String::fromUTF8("X11-Eingabeziel außerhalb des Plugins");return false;}
        if(input.kind==control::EditorInputKind::move && !targets_.empty()){target=targets_.begin()->second;if(!descendant(target))return false;XTranslateCoordinates(display_,root_,target,rootX,rootY,&x,&y,&child);}
        XEvent event{};unsigned state=(input.modifiers&1?ShiftMask:0)|(input.modifiers&2?ControlMask:0)|(input.modifiers&4?Mod1Mask:0)|(input.modifiers&8?Mod4Mask:0);
        for(auto button:buttons_)state|=button==1?Button1Mask:button==2?Button3Mask:Button2Mask;
        event.xany.display=display_;event.xany.window=target;event.xany.send_event=True;
        const auto kind=input.kind;
        if(kind==control::EditorInputKind::keyDown || kind==control::EditorInputKind::keyUp)
        {
            const auto sym=keySym(input.key);if(sym==NoSymbol){error=juce::String::fromUTF8("Taste auf X11 nicht unterstützt");return false;}
            const auto code=XKeysymToKeycode(display_,sym);if(!code)return false;
            event.type=kind==control::EditorInputKind::keyDown?KeyPress:KeyRelease;event.xkey.window=focus;event.xkey.root=DefaultRootWindow(display_);event.xkey.keycode=code;event.xkey.state=state;event.xkey.same_screen=True;
            if(!XSendEvent(display_,focus,False,kind==control::EditorInputKind::keyDown?KeyPressMask:KeyReleaseMask,&event))return false;
            if(kind==control::EditorInputKind::keyDown)keys_[input.key]={focus,code};else keys_.erase(input.key);XFlush(display_);return true;
        }
        const auto sendButton=[&](Window window,int button,bool down)
        {event.type=down?ButtonPress:ButtonRelease;event.xbutton.window=window;event.xbutton.root=DefaultRootWindow(display_);event.xbutton.x=x;event.xbutton.y=y;event.xbutton.button=unsigned(button);event.xbutton.state=state;event.xbutton.same_screen=True;XSendEvent(display_,window,False,down?ButtonPressMask:ButtonReleaseMask,&event);};
        if(kind==control::EditorInputKind::wheel)
        {for(auto [amount,positive,negative]:{std::tuple{input.wheelY,4,5},std::tuple{input.wheelX,7,6}})for(int i=0;i<std::min(10,int(std::ceil(std::abs(amount))));++i){sendButton(target,amount>0?positive:negative,true);sendButton(target,amount>0?positive:negative,false);}}
        else if(kind==control::EditorInputKind::down){buttons_.insert(input.button);targets_[input.button]=target;sendButton(target,input.button==1?1:input.button==2?3:2,true);}
        else if(kind==control::EditorInputKind::up){if(targets_.contains(input.button)){target=targets_[input.button];if(!descendant(target))return false;XTranslateCoordinates(display_,root_,target,rootX,rootY,&x,&y,&child);}sendButton(target,input.button==1?1:input.button==2?3:2,false);buttons_.erase(input.button);targets_.erase(input.button);}
        else {event.type=MotionNotify;event.xmotion.root=DefaultRootWindow(display_);event.xmotion.x=x;event.xmotion.y=y;event.xmotion.state=state;event.xmotion.same_screen=True;XSendEvent(display_,target,False,PointerMotionMask|ButtonMotionMask,&event);}
        XFlush(display_);return true;
    }
private:
    using Query=Status(*)(Display*,int*,int*);using Redirect=void(*)(Display*,Window,int);using Name=Pixmap(*)(Display*,Window);
    Query query_{};Redirect redirect_{},unredirect_{};Name name_{};Display* display_{};Window root_{};Pixmap pixmap_{};void* library_{};bool ready_{};int width_{},height_{};
    std::set<int> buttons_;std::map<int,Window> targets_;std::map<int,std::pair<Window,KeyCode>> keys_;
    std::atomic<int> error_{};
    bool valid(juce::Component& editor) const{return ready_ && editor.getPeer() && Window(reinterpret_cast<std::uintptr_t>(editor.getPeer()->getNativeHandle()))==root_ && editor.isShowing();}
    bool descendant(Window w) const
    {for(int i=0;i<64 && w && w!=PointerRoot;++i){if(w==root_)return true;Window root{},parent{},*children{};unsigned count{};if(!XQueryTree(display_,w,&root,&parent,&children,&count))return false;if(children)XFree(children);if(parent==w)return false;w=parent;}return false;}
    static KeySym keySym(int key)
    {if(key>=0x30 && key<=0x5a)return KeySym(key>=0x41?key+32:key);if(key>=0x70 && key<=0x87)return XK_F1+key-0x70;switch(key){case 8:return XK_BackSpace;case 9:return XK_Tab;case 13:return XK_Return;case 16:return XK_Shift_L;case 17:return XK_Control_L;case 18:return XK_Alt_L;case 27:return XK_Escape;case 32:return XK_space;case 33:return XK_Page_Up;case 34:return XK_Page_Down;case 35:return XK_End;case 36:return XK_Home;case 37:return XK_Left;case 38:return XK_Up;case 39:return XK_Right;case 40:return XK_Down;case 46:return XK_Delete;default:return NoSymbol;}}
    void release()
    {for(const auto& [button,target]:targets_)if(descendant(target)){XEvent leave{};leave.type=LeaveNotify;leave.xcrossing.display=display_;leave.xcrossing.window=target;leave.xcrossing.root=DefaultRootWindow(display_);leave.xcrossing.x=-32768;leave.xcrossing.y=-32768;leave.xcrossing.mode=NotifyNormal;leave.xcrossing.detail=NotifyNonlinear;leave.xcrossing.same_screen=True;XSendEvent(display_,target,False,LeaveWindowMask,&leave);XEvent event{};event.type=ButtonRelease;event.xbutton.display=display_;event.xbutton.window=target;event.xbutton.button=button==1?1:button==2?3:2;event.xbutton.x=-32768;event.xbutton.y=-32768;event.xbutton.same_screen=True;XSendEvent(display_,target,False,ButtonReleaseMask,&event);}for(const auto& [key,pair]:keys_)if(descendant(pair.first)){XEvent event{};event.type=KeyRelease;event.xkey.display=display_;event.xkey.window=pair.first;event.xkey.keycode=pair.second;event.xkey.same_screen=True;XSendEvent(display_,pair.first,False,KeyReleaseMask,&event);}buttons_.clear();targets_.clear();keys_.clear();XFlush(display_);}
};
}
std::unique_ptr<NativeEditorSurface> createNativeEditorSurface(juce::Component& editor)
{if(!editor.getPeer() || !juce::SystemStats::getEnvironmentVariable("WAYLAND_DISPLAY","").isEmpty() && juce::SystemStats::getEnvironmentVariable("DISPLAY","").isEmpty())return {};auto result=std::make_unique<XSurface>(editor);return result->ready()?std::move(result):nullptr;}
}

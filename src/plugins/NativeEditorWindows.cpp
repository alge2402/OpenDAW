#include "NativeEditorSurface.h"
#include <opendaw/control/PluginProgress.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <mutex>
#include <thread>
#include <set>
#include <map>
#include <cmath>
#include <algorithm>
#include <iostream>
namespace opendaw::plugins
{
namespace
{
using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;
struct Geometry {RECT crop{};int width{},height{};};
class WindowSurface final:public NativeEditorSurface
{
public:
    explicit WindowSurface(juce::Component& editor):root_(static_cast<HWND>(editor.getPeer()->getNativeHandle())),thread_(GetWindowThreadProcessId(root_,nullptr))
    {update(editor);worker_=std::jthread([this](std::stop_token stop){run(stop);});}
    ~WindowSurface() override {worker_.request_stop();if(worker_.joinable())worker_.join();}
    juce::String name() const override{return "Windows Graphics Capture / scoped HWND (experimental)";}
    NativeEditorCapture capture(juce::Component& editor) override
    {
        if(!valid(editor))return {{},0,0,0,0,"Plugin-HWND nicht mehr gültig"};
        update(editor);std::lock_guard lock(mutex_);
        auto result=latest_;if(result.capturedMs==delivered_)result.pixels={};else delivered_=result.capturedMs;
        if(!failure_.empty())result.error=juce::String(failure_);return result;
    }
    bool input(juce::Component& editor,const control::EditorInput& input,juce::String& error,control::Error& reason) override
    {
        using E=control::Error;
        using Kind=control::EditorInputKind;
        const auto reject=[&](E code)
        {
            reason=code;
            if(code==E::editorModalDialogBlocking || code==E::editorWindowHandleInvalid)
            {
                down_={};
                lastClick_={};
            }
            error=juce::String::fromUTF8(control::errorMessage(code));
            return false;
        };
        if(input.kind==Kind::release)
        {
            if(editor.getPeer() && editor.getPeer()->getNativeHandle()==root_ && scoped(root_)) release();
            else clearInput();
            return true;
        }
        if(!valid(editor)) return reject(E::editorWindowHandleInvalid);

        const auto foreground=GetForegroundWindow();
        const auto foregroundRoot=foreground?GetAncestor(foreground,GA_ROOT):nullptr;
        GUITHREADINFO ownerInfo{sizeof(ownerInfo)};
        if(!GetGUIThreadInfo(thread_,&ownerInfo)) return reject(E::editorWindowHandleInvalid);
        if(blocked(editor,foregroundRoot,ownerInfo)) return reject(E::editorModalDialogBlocking);
        const bool foregroundOwned=foregroundRoot==root_;
        const auto kind=input.kind;
        if(kind==Kind::keyDown || kind==Kind::keyUp)
        {
            // Keyboard focus is never created by a request from a background client.
            if(!foregroundOwned || !targetReady(ownerInfo.hwndFocus))
                return reject(E::editorTargetNotFocused);
            return keyboard(input,ownerInfo.hwndFocus,error);
        }
        if(!foregroundRoot) return reject(E::editorTargetNotFocused);

        // Hit-test only the approved editor's client area. Screen occlusion and
        // the cursor position cannot select an input target.
        const auto bounds=editor.getTopLevelComponent()->getLocalArea(&editor,editor.getLocalBounds());
        const auto scale=editor.getPeer()->getPlatformScaleFactor();
        const auto left=LONG(std::lround(bounds.getX()*scale)),top=LONG(std::lround(bounds.getY()*scale));
        const auto right=LONG(std::lround(bounds.getRight()*scale)),bottom=LONG(std::lround(bounds.getBottom()*scale));
        if(right<=left || bottom<=top) return reject(E::invalidPosition);
        const POINT point{
            std::clamp(LONG(std::lround((bounds.getX()+input.x)*scale)),left,right-1),
            std::clamp(LONG(std::lround((bounds.getY()+input.y)*scale)),top,bottom-1)};
        POINT local=point;
        auto target=root_;
        if(kind==Kind::move && !buttonTargets_.empty()) target=buttonTargets_.begin()->second;
        else if(kind==Kind::up && buttonTargets_.contains(input.button)) target=buttonTargets_.at(input.button);
        if(target!=root_)
        {
            if(!targetReady(target)) return reject(E::editorWindowHandleInvalid);
            MapWindowPoints(root_,target,&local,1);
        }
        else
        {
            RECT client{};
            if(!GetClientRect(root_,&client) || !PtInRect(&client,point)) return reject(E::invalidPosition);
            for(int depth=0;depth<32;++depth)
            {
                const auto child=ChildWindowFromPointEx(target,local,CWP_SKIPINVISIBLE);
                if(!child || child==target) break;
                if(!targetReady(child)) return reject(E::editorWindowHandleInvalid);
                MapWindowPoints(target,child,&local,1);
                target=child;
            }
        }
        if(!targetReady(target)) return reject(E::editorWindowHandleInvalid);
        if(ownerInfo.hwndCapture && std::none_of(buttonTargets_.begin(),buttonTargets_.end(),
                [&](const auto& entry){return entry.second==ownerInfo.hwndCapture;}))
            return reject(E::editorModalDialogBlocking);

        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_REMOTE_EDITOR_TRACE",{})=="1")
        {
            wchar_t name[256]{};GetClassNameW(target,name,256);
            std::cerr<<"EDITOR_INPUT kind="<<int(kind)<<" target="<<juce::String(name)
                <<" root="<<(target==root_)<<" foreground_owned="<<foregroundOwned
                <<" local="<<local.x<<","<<local.y<<" scale="<<scale<<std::endl;
        }
        if(kind==Kind::down && foregroundOwned && GetWindowThreadProcessId(target,nullptr)==GetCurrentThreadId())
        {
            const juce::Component::SafePointer<juce::Component> live(&editor);
            SetFocus(target);
            if(!live || !valid(*live) || !targetReady(target)) return reject(E::editorWindowHandleInvalid);
            GUITHREADINFO afterFocus{sizeof(afterFocus)};
            if(!GetGUIThreadInfo(thread_,&afterFocus) || blocked(editor,GetAncestor(GetForegroundWindow(),GA_ROOT),afterFocus))
                return reject(E::editorModalDialogBlocking);
        }
        if(kind==Kind::down){buttons_.insert(input.button);buttonTargets_[input.button]=target;}
        if(kind==Kind::up){buttons_.erase(input.button);buttonTargets_.erase(input.button);}
        const UINT flags=(buttons_.contains(1)?MK_LBUTTON:0)|(buttons_.contains(2)?MK_RBUTTON:0)|
            (buttons_.contains(3)?MK_MBUTTON:0)|(input.modifiers&1?MK_SHIFT:0)|(input.modifiers&2?MK_CONTROL:0);
        if(kind==Kind::wheel)
        {
            wchar_t renderer[256]{};GetClassNameW(target,renderer,256);
            if(juce::String(renderer).startsWith("JUCE_"))
            {
                error=juce::String::fromUTF8("Dieses native JUCE-Fenster verwendet beim Scrollen globale Mausdaten. Scoped Scroll nicht unterstützt; Parametersteuerung verwenden.");
                return false;
            }
            if(!ClientToScreen(target,&local)) return reject(E::editorWindowHandleInvalid);
            const auto wheel=[&](double steps,UINT message)
            {
                return steps==0 || (targetReady(target) && dispatch(target,message,
                    MAKEWPARAM(flags,SHORT(std::lround(steps*WHEEL_DELTA))),MAKELPARAM(local.x,local.y)));
            };
            // A vertical wheel message may synchronously open a modal window.
            const juce::Component::SafePointer<juce::Component> live(&editor);
            if(!wheel(input.wheelY,WM_MOUSEWHEEL)) return reject(E::pluginUnavailable);
            if(input.wheelX)
            {
                GUITHREADINFO afterWheel{sizeof(afterWheel)};
                if(!live || !valid(*live) || !GetGUIThreadInfo(thread_,&afterWheel) ||
                    blocked(editor,GetAncestor(GetForegroundWindow(),GA_ROOT),afterWheel))
                    return reject(E::editorModalDialogBlocking);
                if(!wheel(input.wheelX,WM_MOUSEHWHEEL)) return reject(E::pluginUnavailable);
            }
            return true;
        }

        UINT message=WM_MOUSEMOVE;
        if(kind==Kind::down)
        {
            const bool doubleClick=input.clicks%2==0 || followsClick(target,input.button,point);
            if(doubleClick && (GetClassLongPtrW(target,GCL_STYLE)&CS_DBLCLKS))
                message=input.button==1?WM_LBUTTONDBLCLK:input.button==2?WM_RBUTTONDBLCLK:WM_MBUTTONDBLCLK;
            else message=input.button==1?WM_LBUTTONDOWN:input.button==2?WM_RBUTTONDOWN:WM_MBUTTONDOWN;
            lastClick_={};
        }
        if(kind==Kind::up) message=input.button==1?WM_LBUTTONUP:input.button==2?WM_RBUTTONUP:WM_MBUTTONUP;
        if(!dispatch(target,message,flags,MAKELPARAM(local.x,local.y))) return reject(E::pluginUnavailable);
        if(kind==Kind::down) down_={target,input.button,point,GetTickCount64()};
        if(kind==Kind::up)
        {
            if(down_.target==target && down_.button==input.button && withinClickRadius(down_.point,point))
                lastClick_={target,input.button,point,GetTickCount64()};
            down_={};
        }
        return true;
    }
private:
    struct Click
    {
        HWND target{};
        int button{};
        POINT point{};
        ULONGLONG time{};
    };
    HWND root_{};
    DWORD thread_{};
    Click down_,lastClick_;
    std::set<int> keys_,buttons_;
    std::map<int,HWND> buttonTargets_,keyTargets_;
    std::jthread worker_;std::mutex mutex_;Geometry geometry_;NativeEditorCapture latest_;std::string failure_;double delivered_{};

    static bool dispatch(HWND target,UINT message,WPARAM wParam,LPARAM lParam)
    {
        if(GetWindowThreadProcessId(target,nullptr)==GetCurrentThreadId())
        {
            SendMessageW(target,message,wParam,lParam);
            return true;
        }
        DWORD_PTR result{};
        return SendMessageTimeoutW(target,message,wParam,lParam,SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,50,&result)!=0;
    }
    bool scoped(HWND window) const
    {
        if(!IsWindow(window) || (window!=root_ && !IsChild(root_,window))) return false;
        DWORD pid{};
        GetWindowThreadProcessId(window,&pid);
        return pid==GetCurrentProcessId();
    }
    bool targetReady(HWND window) const
    {
        for(auto target=window;scoped(target) && IsWindowVisible(target) && IsWindowEnabled(target);target=GetParent(target))
            if(target==root_) return true;
        return false;
    }
    bool valid(juce::Component& editor) const
    {
        return editor.getPeer() && editor.getPeer()->getNativeHandle()==root_ && scoped(root_)
            && GetWindowThreadProcessId(root_,nullptr)==thread_ && GetAncestor(root_,GA_ROOT)==root_
            && editor.isShowing() && !IsIconic(root_);
    }
    bool blocked(juce::Component& editor,HWND foreground,const GUITHREADINFO& info) const
    {
        if(!IsWindowEnabled(root_) || editor.isCurrentlyBlockedByAnotherModalComponent()
            || (info.flags&(GUI_INMENUMODE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE|GUI_INMOVESIZE))) return true;
        struct Search {HWND root,foreground,active;bool blocked{};} search{root_,foreground,info.hwndActive};
        EnumWindows([](HWND window,LPARAM data)->BOOL
        {
            auto& current=*reinterpret_cast<Search*>(data);
            if(window==current.root || !IsWindowVisible(window) || !IsWindowEnabled(window)) return TRUE;
            auto owner=GetWindow(window,GW_OWNER);
            for(int depth=0;owner && depth<64;++depth,owner=GetWindow(owner,GW_OWNER))
            {
                if(owner!=current.root) continue;
                wchar_t name[32]{};GetClassNameW(window,name,32);
                const auto style=GetWindowLongPtrW(window,GWL_EXSTYLE);
                const bool dialog=juce::String(name)=="#32770" || (style&WS_EX_DLGMODALFRAME);
                current.blocked=dialog || (!(style&WS_EX_NOACTIVATE) && (window==current.foreground || window==current.active));
                return current.blocked?FALSE:TRUE;
            }
            return TRUE;
        },reinterpret_cast<LPARAM>(&search));
        return search.blocked;
    }
    bool keyboard(const control::EditorInput& input,HWND focus,juce::String& error)
    {
        using Kind=control::EditorInputKind;
        if(input.kind==Kind::keyUp)
        {
            const auto target=keyTargets_.contains(input.key)?keyTargets_.at(input.key):focus;
            const auto delivered=targetReady(target) && dispatch(target,WM_KEYUP,WPARAM(input.key),LPARAM(0xc0000001));
            if(delivered){keys_.erase(input.key);keyTargets_.erase(input.key);}
            return delivered;
        }
        if(input.modifiers)
        {
            error="Native Tastenkombinationen mit globalem Tastaturstatus nicht sicher unterstuetzt";
            return false;
        }
        if(!input.text.empty())
        {
            if(GetWindowThreadProcessId(focus,nullptr)!=GetCurrentThreadId()) return false;
            // JUCE checks for queued text before synthesising a character from WM_KEYDOWN.
            const auto text=juce::String::fromUTF8(input.text.data(),int(input.text.size()));
            for(auto p=text.toWideCharPointer();*p;++p)
                if(!PostMessageW(focus,WM_CHAR,WPARAM(*p),1)) return false;
        }
        keys_.insert(input.key);keyTargets_[input.key]=focus;
        return dispatch(focus,WM_KEYDOWN,WPARAM(input.key),1);
    }
    static bool withinClickRadius(POINT a,POINT b)
    {
        return std::abs(a.x-b.x)<=GetSystemMetrics(SM_CXDOUBLECLK)/2 &&
            std::abs(a.y-b.y)<=GetSystemMetrics(SM_CYDOUBLECLK)/2;
    }
    bool followsClick(HWND target,int button,POINT point) const
    {
        return lastClick_.target==target && lastClick_.button==button && withinClickRadius(lastClick_.point,point)
            && GetTickCount64()-lastClick_.time<=GetDoubleClickTime();
    }
    void clearInput()
    {
        down_={};lastClick_={};
        keys_.clear();buttons_.clear();buttonTargets_.clear();keyTargets_.clear();
    }
    void release()
    {
        for(auto button:buttons_)if(const auto target=buttonTargets_.at(button);scoped(target))
        {
            PostMessageW(target,WM_MOUSELEAVE,0,0);
            PostMessageW(target,button==1?WM_LBUTTONUP:button==2?WM_RBUTTONUP:WM_MBUTTONUP,0,MAKELPARAM(-32768,-32768));
            PostMessageW(target,WM_CANCELMODE,0,0);
        }
        for(const auto& [key,target]:keyTargets_)
            if(scoped(target))PostMessageW(target,WM_KEYUP,WPARAM(key),LPARAM(0xc0000001));
        clearInput();
    }
    void update(juce::Component& editor)
    {
        RECT frame{};if(FAILED(DwmGetWindowAttribute(root_,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof(frame))))GetWindowRect(root_,&frame);
        POINT client{};ClientToScreen(root_,&client);const auto scale=editor.getPeer()->getPlatformScaleFactor();
        const auto b=editor.getTopLevelComponent()->getLocalArea(&editor,editor.getLocalBounds());
        Geometry g;g.crop={LONG(client.x-frame.left+std::lround(b.getX()*scale)),LONG(client.y-frame.top+std::lround(b.getY()*scale)),0,0};
        g.crop.right=g.crop.left+LONG(std::lround(b.getWidth()*scale));g.crop.bottom=g.crop.top+LONG(std::lround(b.getHeight()*scale));g.width=editor.getWidth();g.height=editor.getHeight();
        std::lock_guard lock(mutex_);geometry_=g;
    }
    void run(std::stop_token stop)
    {
        try
        {
            init_apartment(apartment_type::multi_threaded);
            com_ptr<ID3D11Device> device;com_ptr<ID3D11DeviceContext> context;
            check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
            auto dxgi=device.as<IDXGIDevice>();com_ptr<IInspectable> inspectable;
            check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(),inspectable.put()));
            auto direct=inspectable.as<IDirect3DDevice>();auto interop=get_activation_factory<GraphicsCaptureItem,IGraphicsCaptureItemInterop>();GraphicsCaptureItem item{nullptr};
            check_hresult(interop->CreateForWindow(root_,guid_of<GraphicsCaptureItem>(),put_abi(item)));
            auto size=item.Size();auto pool=Direct3D11CaptureFramePool::CreateFreeThreaded(direct,DirectXPixelFormat::B8G8R8A8UIntNormalized,2,size);
            auto session=pool.CreateCaptureSession(item);if(auto cursor=session.try_as<winrt::Windows::Graphics::Capture::IGraphicsCaptureSession2>())cursor.IsCursorCaptureEnabled(false);
            session.StartCapture();
            while(!stop.stop_requested())
            {
                auto frame=pool.TryGetNextFrame();if(!frame){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}
                const auto begin=std::chrono::steady_clock::now();const auto captured=double(frame.SystemRelativeTime().count())/10000.0;const auto content=frame.ContentSize();
                if(content.Width!=size.Width || content.Height!=size.Height){frame.Close();size=content;if(size.Width>0 && size.Height>0)pool.Recreate(direct,DirectXPixelFormat::B8G8R8A8UIntNormalized,2,size);continue;}
                if(content.Width<1 || content.Height<1 || std::uint64_t(content.Width)*content.Height>8*1024*1024){frame.Close();continue;}
                Geometry g;{std::lock_guard lock(mutex_);g=geometry_;}
                const auto crop=g.crop;if(crop.left<0 || crop.top<0 || crop.right>content.Width || crop.bottom>content.Height || crop.right<=crop.left || crop.bottom<=crop.top){frame.Close();continue;}
                auto access=frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();com_ptr<ID3D11Texture2D> source;
                check_hresult(access->GetInterface(guid_of<ID3D11Texture2D>(),source.put_void()));
                D3D11_TEXTURE2D_DESC desc{};source->GetDesc(&desc);desc.Width=crop.right-crop.left;desc.Height=crop.bottom-crop.top;desc.MipLevels=1;desc.ArraySize=1;desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
                com_ptr<ID3D11Texture2D> staging;check_hresult(device->CreateTexture2D(&desc,nullptr,staging.put()));
                D3D11_BOX box{UINT(crop.left),UINT(crop.top),0,UINT(crop.right),UINT(crop.bottom),1};context->CopySubresourceRegion(staging.get(),0,0,0,0,source.get(),0,&box);frame.Close();
                D3D11_MAPPED_SUBRESOURCE mapped{};check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
                juce::Image pixels(juce::Image::ARGB,int(desc.Width),int(desc.Height),true,juce::SoftwareImageType());{juce::Image::BitmapData bitmap(pixels,juce::Image::BitmapData::writeOnly);for(UINT y=0;y<desc.Height;++y)std::memcpy(bitmap.getLinePointer(int(y)),static_cast<const char*>(mapped.pData)+y*mapped.RowPitch,desc.Width*4);}
                context->Unmap(staging.get(),0);NativeEditorCapture result{pixels,g.width,g.height,captured,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count(),{}};
                {std::lock_guard lock(mutex_);latest_=std::move(result);}
                std::this_thread::sleep_for(std::chrono::milliseconds(75));
            }
            session.Close();pool.Close();
        }
        catch(const winrt::hresult_error& error){std::lock_guard lock(mutex_);failure_="Windows-Fensteraufnahme nicht verfügbar: "+winrt::to_string(error.message())+"; Parametersteuerung verwenden";}
        catch(...){std::lock_guard lock(mutex_);failure_="Windows-Fensteraufnahme fehlgeschlagen; Parametersteuerung verwenden";}
    }
};
}
std::unique_ptr<NativeEditorSurface> createNativeEditorSurface(juce::Component& editor)
{try{if(!editor.getPeer() || !GraphicsCaptureSession::IsSupported())return {};return std::make_unique<WindowSurface>(editor);}catch(...){return {};}}
}

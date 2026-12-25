#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "SamplerWindowTests.h"
#include "SamplerFixtures.h"
#include "SoundFontFixtures.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/SamplerEditor.h>
#include <opendaw/plugins/Vst3Host.h>
#include <deque>
#include <iostream>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#include "OwnedWindowActivation.h"
namespace
{
using namespace opendaw;
using samplerqa::check;
constexpr auto firstSample = "selected sample.wav";
constexpr auto secondSample = "second sample.wav";

std::wstring multiSampleInput(const std::filesystem::path& directory)
{
    return L"\"" + (directory / firstSample).wstring()
         + L"\" \"" + (directory / secondSample).wstring() + L"\"";
}

class DialogSamples
{
public:
    void create()
    {
        const auto temporary = std::filesystem::temp_directory_path();
        const auto fixture = std::filesystem::absolute(temporary /
            ("od-" + juce::Uuid().toString().substring(0, 12).toStdString()));
        check(multiSampleInput(fixture).size() <= 259,
              "Windows TEMP path is too long for the native sampler multi-select fixture");
        check(std::filesystem::create_directory(fixture), "Reserve isolated sampler dialog fixture");
        directory = fixture;
        samplerqa::wave(directory / firstSample, *samplerqa::tone());
        samplerqa::wave(directory / secondSample, *samplerqa::tone(44100, 2, 44100));
    }

    ~DialogSamples()
    {
        if (directory.empty()) return;
        std::error_code error;
        std::filesystem::remove(directory / firstSample, error);
        std::filesystem::remove(directory / secondSample, error);
        std::filesystem::remove(directory, error);
    }

    std::filesystem::path directory;
};

double now() { return juce::Time::getMillisecondCounterHiRes(); }
HWND native(juce::Component& c) { return c.getPeer() ? static_cast<HWND>(c.getPeer()->getNativeHandle()) : nullptr; }
bool nativeFocus(HWND window)
{
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(GetWindowThreadProcessId(window,nullptr),&info) && (info.hwndFocus==window || IsChild(window,info.hwndFocus));
}

bool hitsWindow(HWND target, HWND hit)
{
    return target && (target == hit || IsChild(target, hit));
}

void moveMouse(POINT point)
{
    INPUT move{};
    move.type = INPUT_MOUSE;
    move.mi.dx = MulDiv(point.x - GetSystemMetrics(SM_XVIRTUALSCREEN), 65535,
                        GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1);
    move.mi.dy = MulDiv(point.y - GetSystemMetrics(SM_YVIRTUALSCREEN), 65535,
                        GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1);
    move.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    check(SendInput(1, &move, sizeof(move)) == 1, "Raw mouse move failed");
}
template<class T> T* find(juce::Component& c)
{
    if (auto* result=dynamic_cast<T*>(&c)) return result;
    for (auto* child:c.getChildren()) if (auto* result=find<T>(*child)) return result;
    return nullptr;
}
juce::TextButton& button(juce::Component& c,const juce::String& text)
{
    for (auto* child:c.getChildren())
        if (auto* b=dynamic_cast<juce::TextButton*>(child); b && b->getButtonText()==text) return *b;
    throw std::runtime_error("Missing button: "+text.toStdString());
}
juce::DialogWindow* window(const juce::String& name)
{
    for (int i=0;i<juce::TopLevelWindow::getNumTopLevelWindows();++i)
        if (auto* w=dynamic_cast<juce::DialogWindow*>(juce::TopLevelWindow::getTopLevelWindow(i)); w && w->getName()==name) return w;
    return nullptr;
}
HWND fileDialog()
{
    HWND result{};
    EnumWindows([](HWND w,LPARAM p)->BOOL
    {
        DWORD pid{}; GetWindowThreadProcessId(w,&pid);
        wchar_t title[256]{},type[64]{}; GetWindowTextW(w,title,256); GetClassNameW(w,type,64);
        if (pid==GetCurrentProcessId() && IsWindowVisible(w) && std::wstring(type)==L"#32770"
            && (std::wstring(title)==L"OpenDAW Sampler - WAV laden" || std::wstring(title)==L"OpenDAW Sampler - Samples hinzufügen" || std::wstring(title)==L"OpenDAW Sampler - Audiodatei laden")) *reinterpret_cast<HWND*>(p)=w;
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    return result;
}
class Session final:public SamplerWindowTest,private juce::Timer
{
public:
    Session(juce::StringArray args,std::function<void(bool)> done):args_(std::move(args)),done_(std::move(done)) { startTimer(10); }
    ~Session() override
    {
        stopTimer(); release(); renderer_.request_stop(); if(renderer_.joinable())renderer_.join();router_.reset();main_.reset();
        if (host_) { host_->closeEditors(); host_->connect(nullptr); commands_->setPluginController(nullptr); audio_->setPluginFactory({}); audio_->shutdown(); host_->drainDisposals(); }
    }
private:
    void step(std::function<void()> action) { steps_.push_back([action=std::move(action)] { action(); return true; }); }
    void wait(std::function<bool()> ready) { steps_.push_back(std::move(ready)); }
    void pause(int ms) { wait([this,ms] { return now()-stepStart_>=ms; }); }
    void key(HWND target,WORD keyCode,WORD modifier=0)
    {
        check(IsWindow(target) && GetForegroundWindow()==target,"Keyboard target is not owned foreground");
        DWORD pid{};GetWindowThreadProcessId(target,&pid);check(pid==GetCurrentProcessId(),"Keyboard target is not this QA process");
        std::vector<INPUT> inputs;
        auto add=[&](WORD code,bool up){INPUT i{};i.type=INPUT_KEYBOARD;i.ki.wVk=code;i.ki.dwFlags=up?KEYEVENTF_KEYUP:0;inputs.push_back(i);};
        if(modifier)add(modifier,false);add(keyCode,false);add(keyCode,true);if(modifier)add(modifier,true);
        check(SendInput(static_cast<UINT>(inputs.size()),inputs.data(),sizeof(INPUT))==inputs.size(),"Raw keyboard input failed");
    }
    void reportInputWait(const char* reason, HWND target, POINT point, HWND hit)
    {
        const auto foreground = GetForegroundWindow();
        if (inputWait_ == reason && inputHit_ == hit && inputForeground_ == foreground) return;
        inputWait_ = reason;
        inputHit_ = hit;
        inputForeground_ = foreground;
        DWORD targetPid{}, hitPid{}, foregroundPid{};
        GetWindowThreadProcessId(target, &targetPid);
        GetWindowThreadProcessId(hit, &hitPid);
        GetWindowThreadProcessId(foreground, &foregroundPid);
        RECT bounds{};
        GetWindowRect(target, &bounds);
        report_ << "input_wait step=" << completedSteps_ + 1 << " reason=" << reason
                << " point=" << point.x << ',' << point.y << " target=" << target
                << " target_pid=" << targetPid << " dpi=" << GetDpiForWindow(target)
                << " bounds=" << bounds.left << ',' << bounds.top << ',' << bounds.right << ',' << bounds.bottom
                << " hit=" << hit << " hit_pid=" << hitPid << " foreground=" << foreground
                << " foreground_pid=" << foregroundPid << '\n';
        report_.flush();
    }

    bool deliverClick(HWND target, POINT point, bool& moved, juce::Component* activate)
    {
        DWORD pid{};
        GetWindowThreadProcessId(target, &pid);
        check(pid == GetCurrentProcessId(), "Mouse target is not this QA process");
        const auto hit = WindowFromPoint(point);
        if (GetAncestor(target, GA_ROOT) != GetForegroundWindow() || !hitsWindow(target, hit))
        {
            reportInputWait("target covered or not in foreground", target, point, hit);
            moved = false;
            if (activate && now() >= nextActivation_)
            {
                fixtures::requestOwnedForeground(*activate);
                nextActivation_ = now() + 250;
            }
            return false;
        }

        POINT cursor{};
        if (!moved || !GetCursorPos(&cursor)
            || std::abs(cursor.x - point.x) > 1 || std::abs(cursor.y - point.y) > 1
            || !hitsWindow(target, WindowFromPoint(cursor)))
        {
            if (moved) reportInputWait("cursor did not reach target", target, cursor, WindowFromPoint(cursor));
            moveMouse(point);
            moved = true;
            return false;
        }

        if (GetAsyncKeyState(VK_LBUTTON) & 0x8000)
        {
            reportInputWait("mouse already held", target, cursor, WindowFromPoint(cursor));
            return false;
        }
        INPUT down{};
        down.type = INPUT_MOUSE;
        down.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        check(SendInput(1, &down, sizeof(down)) == 1, "Raw mouse down failed");
        held_ = true;
        return false;
    }

    void nativeClick(std::function<HWND()> target)
    {
        wait([this, target = std::move(target), moved = false]() mutable
        {
            if (held_) { release(); ++clicks_; return true; }
            const auto h = target();
            check(IsWindow(h) && IsWindowVisible(h) && IsWindowEnabled(h), "Native button unavailable");
            RECT bounds{};
            check(GetWindowRect(h, &bounds), "Native button has no bounds");
            return deliverClick(h, {(bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2},
                                moved, nullptr);
        });
        pause(100);
    }
    void release()
    {
        if (!held_) return;
        INPUT up{}; up.type=INPUT_MOUSE; up.mi.dwFlags=MOUSEEVENTF_LEFTUP; SendInput(1,&up,sizeof(up)); held_=false;
    }
    void click(std::function<juce::Component*()> target,bool activate,bool waitForEnabled=false)
    {
        wait([this, target = std::move(target), activate, waitForEnabled, moved = false]() mutable
        {
            if (held_) { release(); ++clicks_; return true; }
            auto* c=target();
            // Preset CRUD becomes enabled after the asynchronous catalogue refresh.
            if(waitForEnabled && !moved && c && c->isShowing() && !c->isEnabled())return false;
            if(!c || !c->isShowing() || !c->isEnabled())
            {
                auto* b=dynamic_cast<juce::Button*>(c);
                std::cerr<<"QA_CLICK_TARGET text="<<(b?b->getButtonText():juce::String("missing"))<<" showing="<<(c&&c->isShowing())<<" enabled="<<(c&&c->isEnabled())<<std::endl;
                check(false,"Click target unavailable");
            }
            auto* root = c->getTopLevelComponent();
            const auto h = native(*root);
            RECT client{};
            check(GetClientRect(h, &client) && root->getWidth() > 0 && root->getHeight() > 0,
                  "Click target has no native client area");
            const auto local = root->getLocalPoint(c, c->getLocalBounds().getCentre());
            POINT point{MulDiv(local.x, client.right, root->getWidth()),
                        MulDiv(local.y, client.bottom, root->getHeight())};
            check(ClientToScreen(h, &point), "Unable to map click target to the screen");
            return deliverClick(h, point, moved, activate ? root : nullptr);
        });
        pause(100);
    }
    juce::DialogWindow* browser() { return window("OpenDAW - Instrumente / SoundFonts"); }
    juce::DialogWindow* sampler() { return window("OpenDAW Sampler"); }
    ui::SamplerEditor* editor() { auto* w=sampler(); return w ? find<ui::SamplerEditor>(*w) : nullptr; }
    void openBrowser()
    {
        auto* view=find<ui::MainComponent>(*main_); check(view,"MainComponent missing");
        for (int menuIndex=0;menuIndex<view->getMenuBarNames().size();++menuIndex)
        {
            const auto menu=view->getMenuForIndex(menuIndex,{}); juce::PopupMenu::MenuItemIterator item(menu,true);
            while (item.next()) if (item.getItem().text.contains("Instrumente")) { view->menuItemSelected(item.getItem().itemID,menuIndex); return; }
        }
        throw std::runtime_error("Instrument menu action missing");
    }
    void openSampler()
    {
        step([this] { openBrowser(); });
        // The browser now opens its host catalog. Exercise the actual local
        // tab with native input before targeting its formerly default controls.
        click([this] { return &button(*browser()->getContentComponent(),"Lokale Instrumente / Einstellungen"); },true);
        click([this] { return &button(*browser()->getContentComponent(),"OpenDAW Sampler..."); },true);
        wait([this] { return sampler()!=nullptr; });
        pause(350);
        step([this] { observe("sampler_open"); check(juce::Component::getNumCurrentlyModalComponents()==0,"Instrument browser left a JUCE modal ancestor");
            check(!sampler()->isCurrentlyBlockedByAnotherModalComponent(),"Sampler is modal-blocked");
            check(GetForegroundWindow()==native(*sampler()),"Sampler lost foreground to instrument browser");
            check(nativeFocus(native(*sampler())),"Sampler has no native keyboard focus");
            check(editor()->hasKeyboardFocus(true),"Sampler has no JUCE keyboard focus");
            check(!sampler()->isAlwaysOnTop() && !browser()->isAlwaysOnTop(),"Utilities must not be always on top"); });
    }
    void openFileDialog(bool multi=false)
    {
        click([this,multi]{return multi?&button(*find<ui::SamplerZonesView>(*editor()),juce::String::fromUTF8("Samples hinzufügen...")):&button(*editor(),juce::String::fromUTF8("Audiodatei auswählen..."));},false);
        wait([]{return fileDialog()!=nullptr;});pause(250);
        step([this]
        {
            observe("file_dialog_open");const auto dialog=fileDialog();check(GetForegroundWindow()==dialog,"Native WAV dialog is not foreground");
            check(IsWindowEnabled(dialog),"Native WAV dialog disabled");
            check(nativeFocus(dialog),"Native WAV dialog has no native focus");
            check(GetWindow(dialog,GW_OWNER)==native(*sampler()),"Native WAV dialog belongs to another window");
            check(sampler()->isCurrentlyBlockedByAnotherModalComponent(),"File chooser must block its sampler editor");
            report_<<"native_dialog_owner="<<GetWindow(dialog,GW_OWNER)<<" native_dialog_thread="<<GetWindowThreadProcessId(dialog,nullptr)<<'\n';
        });
    }
    void restored()
    {
        wait([this]{return !fileDialog() && sampler() && !sampler()->isCurrentlyBlockedByAnotherModalComponent()
            && GetForegroundWindow()==native(*sampler()) && nativeFocus(native(*sampler())) && editor()->hasKeyboardFocus(true);});
        pause(300);step([this]{observe("sampler_restored");check(GetForegroundWindow()==native(*sampler()),"Browser reactivated after chooser completion");});
    }
    void selectFile(bool multi=false)
    {
        // The standard Common Item Dialog exposes its filename control as 1148.
        // Use a real mouse click and Unicode SendInput, never WM_SETTEXT/Invoke.
        nativeClick([]{return GetDlgItem(fileDialog(),1148);});
        step([this,multi]
        {
            const auto dialog=fileDialog();GUITHREADINFO info{sizeof(info)};GetGUIThreadInfo(GetWindowThreadProcessId(dialog,nullptr),&info);
            wchar_t type[64]{};GetClassNameW(info.hwndFocus,type,64);check(std::wstring(type)==L"Edit","Filename edit did not receive native focus");
            key(dialog,'A',VK_CONTROL);
            const auto text = multi ? multiSampleInput(dialogSamples_.directory)
                : std::filesystem::absolute(selectedFile_.empty() ? directory_ / firstSample : selectedFile_).wstring();
            if (multi) report_ << "dialog_input_utf16=" << text.size() << '\n';
            std::vector<INPUT> input;
            for(auto c:text){INPUT i{};i.type=INPUT_KEYBOARD;i.ki.wScan=c;i.ki.dwFlags=KEYEVENTF_UNICODE;input.push_back(i);i.ki.dwFlags|=KEYEVENTF_KEYUP;input.push_back(i);}
            check(SendInput(static_cast<UINT>(input.size()),input.data(),sizeof(INPUT))==input.size(),"Native filename typing failed");
        });
        pause(150);nativeClick([]{return GetDlgItem(fileDialog(),IDOK);});
        wait([]{return !fileDialog();});
    }
    model::InstrumentState instrument()
    {
        for(const auto& t:commands_->tracks().items)if(t.id==track_)return t.instrument;
        throw std::runtime_error("Selected track missing");
    }
    void loaded()
    {
        wait([this]{return editor() && !editor()->loading() && !instrument().sampler.path.empty();});
        wait([this]{const auto b=audio_->buildStatus();return b->revision==commands_->snapshot().revision && !b->building;});
        step([this]{check(instrument().sampler.frames==96000,"Native chooser selected wrong WAV");
            const auto b=audio_->buildStatus();check(b->samplers.size()==1 && b->samplers[0].error.empty(),"WAV graph not prepared");});
    }
    void closeSampler()
    {
        step([this]{check(sampler(),"Sampler close target missing");closed_=sampler();key(native(*sampler()),VK_F4,VK_MENU);});
        wait([this]{return closed_==nullptr;});
    }
    ui::SamplerPresetBar& presetBar(){auto* p=find<ui::SamplerPresetBar>(*editor());check(p,"Preset bar missing");return *p;}
    juce::AlertWindow* presetPrompt(){for(int n=0;n<juce::Component::getNumCurrentlyModalComponents();++n)if(auto* w=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent(n)))return w;return nullptr;}
    void presetScenarios()
    {
        step([this]{renderer_=std::jthread([this](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){audio_->render(l.data(),r.data(),256);++blocks_;for(auto x:l)if(std::abs(x)>.001f)audible_=true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}});});
        wait([this]{return !commands_->samplerPresetBusy();});
        if(mode_=="preset_restore")
        {
            step([this]{std::ifstream in(directory_/"restart-id.txt");unsigned oldPid{};in>>presetId_>>oldPid;check(in.good() || in.eof(),"Restart marker missing");check(!presetId_.empty() && oldPid!=GetCurrentProcessId(),"Must restore in independent process");check(instrument().sampler.zones.empty() && commands_->clips(track_).items.empty(),"Restore must start in new project");report_<<"seed_pid="<<oldPid<<" restore_pid="<<GetCurrentProcessId()<<" original_project_opened=0\n";});
        }
        else
        {
            step([this]{auto state=instrument().sampler;state.drumkit=true;state.overlap=model::SamplerOverlap::roundRobin;state.nextZoneId=100;for(int n=0;n<3;++n){auto audio=samplerqa::tone(48000,1,48000);std::fill(audio->samples.begin(),audio->samples.end(),.05f*(n+1));auto path=directory_/("808-zone-"+std::to_string(n)+".wav");samplerqa::wave(path,*audio);auto z=model::legacySamplerZone(samplerqa::settings(*audio,path));z.id=10+n*10;z.rootKey=z.keyLow=z.keyHigh=36;z.velocityLow=n==2?64:1;z.velocityHigh=n<2?63:127;z.mode=model::SamplerMode::oneShot;z.roundRobinGroup=1;z.variant=n==1?1:0;state.zones.push_back(z);}model::InstrumentState i;i.kind=model::InstrumentKind::sampler;i.sampler=state;check(commands_->execute(control::SessionTransaction{{control::AssignInstrument{track_,i}}}).ok(),"Assign 808 zones");});
            wait([this]{return !audio_->buildStatus()->building && audio_->buildStatus()->revision==commands_->snapshot().revision;});pause(200);
            click([this]{return &button(presetBar(),"Sampler-Preset speichern unter...");},false);
            wait([this]{return presetPrompt()!=nullptr;});
            step([this]{auto* prompt=presetPrompt();check(prompt->isShowing() && !prompt->isCurrentlyBlockedByAnotherModalComponent(),"Preset name prompt blocked");prompt->getTextEditor("name")->setText("QA 808 eigener Name",true);});
            if(mode_=="preset_cancel")
            {click([this]{return &button(*presetPrompt(),"Abbrechen");},true);wait([this]{return !presetPrompt();});step([this]{check(commands_->samplerPresetBinding(track_).id.empty(),"Cancelled save persisted state");});return;}
            click([this]{return &button(*presetPrompt(),"Sampler-Preset speichern");},true);
            wait([this]{return !presetPrompt() && !commands_->samplerPresetBusy() && !commands_->samplerPresetBinding(track_).id.empty();});
            step([this]{presetId_=commands_->samplerPresetBinding(track_).id;check(!commands_->samplerPresetBinding(track_).dirty,"Fresh preset dirty");if(mode_=="preset_seed"){std::ofstream marker(directory_/"restart-id.txt",std::ios::trunc);marker<<presetId_<<" "<<GetCurrentProcessId()<<"\n";report_<<"seed_pid="<<GetCurrentProcessId()<<" preset="<<presetId_<<"\n";}});
            if(mode_=="preset_seed")return;
        }
        pause(200);
        step([this]{auto* box=find<juce::ComboBox>(presetBar());check(box,"Preset selector missing");int item=0;auto entries=commands_->savedSamplerPresets().items;for(std::size_t i=0;i<entries.size();++i)if(entries[i].id==presetId_)item=static_cast<int>(i+1);check(item>0,"Preset not discovered after restart");box->setSelectedId(item,juce::sendNotificationSync);});
        wait([this]{return button(presetBar(),"Preset laden").isEnabled();});
        click([this]{return &button(presetBar(),"Preset laden");},true);
        if(mode_=="preset_close")
        {
            wait([this]{return !commands_->samplerPresetBusy();});
            step([this]{check(commands_->execute(control::LoadSamplerPreset{presetId_,track_}).ok() && commands_->samplerPresetBusy(),"Close must overlap pending preset load");closed_=sampler();sampler()->closeButtonPressed();check(!closed_,"Editor stayed alive during preset load");report_<<"closed_while_preset_pending=1\n";});
        }
        wait([this]{return !commands_->samplerPresetBusy() && commands_->samplerPresetStatus().state==control::PluginOperationState::completed;});
        step([this]{check(instrument().sampler.zones.size()==3 && instrument().sampler.zones[1].id==20,"Restored 808 IDs");check(audio_->telemetry().activeRevision==commands_->snapshot().revision,"Success before audio adoption");audible_=false;check(commands_->sendLiveMidi(track_,0x90,36,100),"Restored MIDI route");});
        wait([this]{return audible_.load();});
        step([this]{report_<<"restored_zones=3 midi_pcm_audible=1 adopted_revision="<<audio_->telemetry().activeRevision<<"\n";});
        if(mode_=="preset_close")openSampler();
        openFileDialog();nativeClick([]{return GetDlgItem(fileDialog(),IDCANCEL);});restored();
        if(mode_=="preset_crud")
        {
            click([this]{return &button(presetBar(),"Umbenennen...");},true,true);wait([this]{return presetPrompt()!=nullptr;});
            step([this]{presetPrompt()->getTextEditor("name")->setText("QA 808 renamed",true);});click([this]{return &button(*presetPrompt(),"Umbenennen");},true);
            wait([this]{return !commands_->samplerPresetBusy() && commands_->samplerPresetBinding(track_).name=="QA 808 renamed";});
            click([this]{return &button(presetBar(),juce::String::fromUTF8("Löschen..."));},true);wait([this]{return presetPrompt()!=nullptr;});click([this]{return &button(*presetPrompt(),"Abbrechen");},true);wait([this]{return !presetPrompt();});
            step([this]{check(!commands_->samplerPresetBinding(track_).id.empty(),"Cancelled delete removed preset");});
            click([this]{return &button(presetBar(),juce::String::fromUTF8("Löschen..."));},true);wait([this]{return presetPrompt()!=nullptr;});click([this]{return &button(*presetPrompt(),juce::String::fromUTF8("Löschen"));},true);
            wait([this]{return !commands_->samplerPresetBusy() && commands_->samplerPresetBinding(track_).id.empty();});step([this]{check(instrument().sampler.zones.size()==3,"Preset deletion destroyed project sampler");});
        }
        step([this]{juce::FileOutputStream out(juce::File(juce::String((directory_/"preset-editor.png").string())));out.setPosition(0);out.truncate();juce::PNGImageFormat png;check(png.writeImageToStream(editor()->createComponentSnapshot(editor()->getLocalBounds()),out),"Preset screenshot");});
    }
    void streamingScenarios()
    {
        check(args_.size()==4,"Streaming GUI fixture path");selectedFile_=std::filesystem::u8path(args_[3].unquoted().toStdString());
        if(mode_=="c_close")
        {step([this]{saved_=instrument();editor()->beginFileLoad(selectedFile_);check(editor()->loading(),"pending metadata probe");closed_=sampler();sampler()->closeButtonPressed();check(!closed_,"probe editor closed");});pause(250);step([this]{check(instrument()==saved_,"closed metadata probe changed sampler");});openSampler();}
        openFileDialog();selectFile();restored();
        wait([this]{return editor() && !editor()->loading() && instrument().sampler.frames>0;});
        wait([this]{const auto b=audio_->buildStatus();return !b->building && b->revision==commands_->snapshot().revision;});
        step([this]{const auto b=audio_->buildStatus();check(b->samplers.size()==1 && b->samplers[0].error.empty() && b->samplers[0].decodedBytes==0 && b->samplers[0].zones[0].streaming,"large GUI sample uses streaming, not full PCM");renderer_=std::jthread([this](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){audio_->render(l.data(),r.data(),256);++blocks_;for(float x:l)if(std::abs(x)>.0001f)audible_=true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}});check(commands_->sendLiveMidi(track_,0x90,mode_=="c_underflow"?108:60,110),"stream GUI MIDI");});
        wait([this]{return audible_.load() && blocks_>50;});
        if(mode_=="c_mp3_multi" || mode_=="c_ogg_multi")
        {
            step([this]{juce::StringArray files;files.add(juce::String((selectedFile_.parent_path()/(mode_=="c_ogg_multi"?"gesture.ogg":"gesture.mp3")).wstring().c_str()));check(editor()->isInterestedInFileDrag(files),"sampler accepts MP3 drop");editor()->filesDropped(files,0,0);});
            wait([this]{return editor() && !editor()->loading() && instrument().sampler.zones.size()>=2 && !audio_->buildStatus()->building && audio_->buildStatus()->revision==commands_->snapshot().revision;});
        }
        if(mode_=="c_underflow")wait([this]{return commands_->samplerStreamingStats().underruns>0;});
        pause(200);step([this]{juce::Label* label=nullptr;for(auto* c:editor()->getChildren())if(c->getComponentID()=="sampler-streaming-status")label=dynamic_cast<juce::Label*>(c);check(label && label->getText().contains("Streaming") && label->getText().contains(juce::String::fromUTF8("Unterläufe")),"visible streaming status");if(mode_.startsWith("c_mp3"))check(label->getText().contains("MP3"),"visible MP3 sampler format");if(mode_.startsWith("c_ogg"))check(label->getText().contains("OGG Vorbis"),"visible Ogg Vorbis sampler format");report_<<"stream_status="<<label->getText().toStdString()<<"\n";});
        click([this]()->juce::Component*{for(auto* c:editor()->getChildren())if(c->getComponentID()=="sampler-root")return c;return nullptr;},false);
        openFileDialog();nativeClick([]{return GetDlgItem(fileDialog(),IDCANCEL);});restored();
        step([this]{const auto s=audio_->samplerStreamingStats();report_<<"cache_bytes="<<s.cacheBytes<<" resident_bytes="<<s.residentBytes<<" underruns="<<s.underruns<<" decoder_reads="<<s.decoderReads<<" disk_reads="<<s.diskReads<<" rt_io="<<engine::samplerIoThreadViolations()<<" blocks="<<blocks_<<"\n";check(s.residentBytes<=s.cacheBytes && !engine::samplerIoThreadViolations(),"GUI streaming budget and IO thread");juce::FileOutputStream out(juce::File(juce::String((directory_/"streaming-editor.png").string())));out.setPosition(0);out.truncate();juce::PNGImageFormat png;check(png.writeImageToStream(editor()->createComponentSnapshot(editor()->getLocalBounds()),out),"streaming screenshot");});
        closeSampler();pause(150);step([this]{check(!sampler() && instrument().sampler.frames>0,"closing editor retains streaming instrument");});
    }
    void scenarios()
    {
        if(mode_.startsWith("c_")){streamingScenarios();return;}
        if(mode_.startsWith("preset_")){presetScenarios();return;}
        if(mode_=="open")return;
        if(mode_=="multi_cancel")
        {
            openFileDialog(true);nativeClick([]{return GetDlgItem(fileDialog(),IDCANCEL);});restored();
            step([this]{check(instrument().sampler.zones.empty(),"Cancelled multi-file chooser changed mapping");});return;
        }
        if(mode_=="multi_load" || mode_=="multisample")
        {
            if(mode_=="multi_load"){openFileDialog(true);selectFile(true);restored();}
            else step([this]{juce::StringArray files;files.add((directory_/"selected sample.wav").string());files.add((directory_/"second sample.wav").string());files.add((directory_/"missing.wav").string());check(editor()->isInterestedInFileDrag(files),"WAV drag target rejected files");editor()->filesDropped(files,10,10);});
            wait([this]{return editor() && !editor()->loading() && instrument().sampler.zones.size()==2;});
            wait([this]{const auto b=audio_->buildStatus();return !b->building && b->revision==commands_->snapshot().revision;});
            step([this]
            {
                const auto state=instrument().sampler;check(state.zones[0].id!=state.zones[1].id && state.zones[0].frames==96000 && state.zones[1].sampleRate==44100,"Native multi-file metadata/IDs");
                router_=std::make_unique<ui::MidiInputRouter>(*commands_,directory_/"multi-midi.map");router_->setTrack(track_);
                renderer_=std::jthread([this](std::stop_token stop){std::array<float,256> l{},r{};while(!stop.stop_requested()){audio_->render(l.data(),r.data(),256);++blocks_;for(auto x:l)if(std::abs(x)>.001f)audible_=true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}});
                router_->handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(100)));
            });wait([this]{return audible_.load() && blocks_>40;});
            click([this]{return &button(*find<ui::SamplerZonesView>(*editor()),"Duplizieren");},false);
            wait([this]{const auto z=instrument().sampler.zones;return z.size()==3 && !z.back().enabled;});
            click([this]{return &button(*find<ui::SamplerZonesView>(*editor()),"Zone entfernen");},false);wait([this]{return instrument().sampler.zones.size()==2;});
            step([this]{auto* view=find<ui::SamplerZonesView>(*editor());view->selectZone(instrument().sampler.zones.front().id);});pause(100);
            step([this]
            {
                auto* view=find<ui::SamplerZonesView>(*editor());for(auto* c:view->getChildren())if(auto* field=dynamic_cast<juce::Slider*>(c))
                {if(field->getComponentID()=="zone-key-low" || field->getComponentID()=="zone-key-high")field->setValue(60,juce::dontSendNotification);if(field->getComponentID()=="zone-velocity-high")field->setValue(90,juce::dontSendNotification);if(field->getComponentID()=="zone-rr-group")field->setValue(1,juce::dontSendNotification);}
            });click([this]{return &button(*find<ui::SamplerZonesView>(*editor()),"Zone anwenden");},false);
            wait([this]{const auto state=instrument().sampler;const auto& z=state.zones.front();return z.keyLow==60 && z.keyHigh==60 && z.velocityHigh==90 && z.roundRobinGroup==1;});
            click([this]()->juce::Component*{for(auto* c:find<ui::SamplerZonesView>(*editor())->getChildren())if(c->getComponentID()=="sampler-drumkit")return c;return nullptr;},false);
            wait([this]{const auto state=instrument().sampler;return state.drumkit && std::all_of(state.zones.begin(),state.zones.end(),[](const auto& z){return z.keyLow==z.keyHigh;});});
            step([this]
            {
                auto* view=find<ui::SamplerZonesView>(*editor());for(auto* c:view->getChildren())if(auto* box=dynamic_cast<juce::ComboBox*>(c);box && box->getComponentID()=="sampler-overlap")box->setSelectedId(2,juce::sendNotificationSync);
            });wait([this]{const auto b=audio_->buildStatus();return !b->building && b->revision==commands_->snapshot().revision;});pause(100);
            step([this]
            {
                auto* view=find<ui::SamplerZonesView>(*editor());
                const auto file=juce::File(juce::String((directory_/"multisample-editor.png").string()));juce::FileOutputStream out(file);check(out.setPosition(0) && out.truncate().wasOk(),"Screenshot truncate");juce::PNGImageFormat png;check(png.writeImageToStream(editor()->createComponentSnapshot(editor()->getLocalBounds()),out),"Mapping screenshot");
                for(auto* c:view->getChildren())check(c->getBounds().getBottom()<=view->getHeight() && c->getHeight()>=0,"Zone controls overflow desktop layout");
                report_<<"multi_file_pcm_audible=1 zones=2 raw_mapping_clicks=1 drag_handler="<<(mode_=="multisample")<<"\n";
                router_->handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,60));
            });
            if(mode_=="multisample")
            {
                step([this]{auto state=instrument().sampler;auto z=state.zones.front();z.path=(directory_/"absent-relink.wav").string();check(commands_->execute(control::SessionTransaction{{control::UpdateSamplerZone{track_,z}}}).ok(),"Missing-zone fixture");find<ui::SamplerZonesView>(*editor())->selectZone(z.id);});
                wait([this]{const auto b=audio_->buildStatus();return !b->building && b->revision==commands_->snapshot().revision && !b->samplers[0].zones.front().error.empty();});pause(100);
                openFileDialog();selectFile();restored();
                wait([this]{const auto state=instrument().sampler;return !editor()->loading() && state.zones.size()==2 && state.zones.front().path.find("selected sample.wav")!=std::string::npos;});
                step([this]{report_<<"missing_zone_native_relink=1\n";});
                step([this]{saved_=instrument();closed_=sampler();editor()->beginZoneFiles({directory_/"selected sample.wav",directory_/"second sample.wav"});check(editor()->loading(),"Batch close has no outstanding worker");sampler()->closeButtonPressed();});
                wait([this]{return !closed_;});pause(300);step([this]{check(instrument()==saved_,"Destroyed batch editor committed late zones");});openSampler();
            }
            return;
        }
        if(mode_=="file_cancel")
        {
            for(int i=0;i<2;++i){openFileDialog();nativeClick([]{return GetDlgItem(fileDialog(),IDCANCEL);});restored();}
            step([this]{check(instrument().sampler.path.empty(),"Cancelling chooser changed the instrument");});
        }
        else if(mode_=="file_load" || mode_=="stale_dialog")
        {
            openFileDialog();
            if(mode_=="stale_dialog")step([this]{check(commands_->execute(control::RenameTrack{track_,"Changed while choosing"}).ok(),"Rename during dialog failed");});
            selectFile();restored();
            if(mode_=="stale_dialog")step([this]{check(instrument().sampler.path.empty(),"Stale native dialog result mutated project");});
            else
            {
                loaded();
                step([this]
                {
                    router_=std::make_unique<ui::MidiInputRouter>(*commands_,directory_/"midi.map");router_->setTrack(track_);
                    renderer_=std::jthread([this](std::stop_token stop)
                    {
                        std::array<float,256> l{},r{};while(!stop.stop_requested()){audio_->render(l.data(),r.data(),256);++blocks_;for(auto x:l)if(std::abs(x)>.001f)audible_=true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}
                    });
                    router_->handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(100)));
                });
                wait([this]{return audible_.load() && blocks_>40;});
                // Actual mouse input remains live while the selected WAV plays.
                click([this]{return &button(*editor(),"Einstellungen anwenden");},false);
                step([this]{router_->handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOff(1,60));report_<<"selected_wav_audible_via_midi_router=1 audio_blocks="<<blocks_<<" physical_midi=0\n";});
            }
        }
        else if(mode_=="lifetime")
        {
            step([this]{saved_=instrument();closed_=browser();browser()->toFront(true);key(native(*browser()),VK_F4,VK_MENU);});
            wait([this]{return closed_==nullptr;});
            step([this]{check(sampler() && instrument()==saved_,"Closing browser destroyed sampler state/editor");});
            for(int i=0;i<3;++i)
            {
                openSampler(); // Also proves reuse of an editor after its browser died.
                step([this]{savedWindow_=sampler();});openSampler();
                step([this]{check(sampler()==savedWindow_,"Repeated Open replaced a live sampler editor");});
                closeSampler();step([this]{check(instrument()==saved_,"Editor close changed sampler instrument");});
            }
        }
        else if(mode_=="close_loading")
        {
            step([this]
            {
                saved_=instrument();closed_=sampler();editor()->beginFileLoad(directory_/"selected sample.wav");
                check(editor()->loading(),"Close test did not have a pending sample job");sampler()->closeButtonPressed();
                check(!closed_,"Sampler editor/window survived close while loading");
            });
            pause(500);step([this]{check(instrument()==saved_,"Closed loader committed a late sample result");});openSampler();
            step([this]{editor()->beginFileLoad(directory_/"selected sample.wav");});loaded();
        }
        else if(mode_=="dialog_close")
        {
            openFileDialog();step([this]{saved_=instrument();closed_=sampler();sampler()->closeButtonPressed();});
            wait([this]{return !closed_ && !fileDialog() && juce::Component::getNumCurrentlyModalComponents()==0;});
            pause(300);step([this]{check(instrument()==saved_,"Closed chooser committed a late result");});openSampler();
            openFileDialog();nativeClick([]{return GetDlgItem(fileDialog(),IDCANCEL);});restored();
        }
        else if(mode_=="switches")
        {
            step([this]{check(commands_->execute(control::SessionTransaction{{control::LoadSoundFont{directory_/"fixture.sf2","QA"}}}).ok(),"Load QA SoundFont failed");});
            wait([this]{return !audio_->buildStatus()->building && audio_->buildStatus()->revision==commands_->snapshot().revision;});
            pause(250);
            click([this]{return &button(*browser()->getContentComponent(),"Instrument zuweisen");},true);
            wait([this]{return !sampler();});step([this]{check(instrument().kind==model::InstrumentKind::soundFont,"SoundFont assignment failed");});
            click([this]{return &button(*browser()->getContentComponent(),"Sinus-Fallback");},false);
            step([this]{check(instrument().kind==model::InstrumentKind::sine,"Sine assignment failed");});openSampler();
            step([this]{editor()->beginFileLoad(directory_/"selected sample.wav");});loaded();
            step([this]
            {
                saved_=instrument();const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");
                host_=std::make_shared<plugins::Vst3Host>(directory_/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
                host_->connect(commands_.get());commands_->setPluginController(host_.get());audio_->setPluginFactory(host_);
                check(args_.size()==4,"Switch test needs QA VST3 path");
                check(host_->action({control::PluginActionKind::scan,0,{args_[3].unquoted().toStdString()}},commands_->snapshot().revision).ok(),"QA scan failed");
            });
            wait([this]{for(const auto& e:host_->catalog())if(e.status=="OK" && e.description.instrument){plugin_=e.description;return true;}return false;});
            step([this]{check(commands_->execute(control::PluginTransaction{{control::LoadPlugin{track_,0,true,plugin_}}}).ok(),"QA VST3 load failed");});
            wait([this]{
                const auto build=audio_->buildStatus();
                return !sampler() && !build->building && !build->pluginsPending && build->revision==commands_->snapshot().revision;
            });
            step([this]{bool ready=false;for(const auto& s:host_->statuses())ready|=s.loaded;check(ready,"QA VST3 did not actually instantiate");});
            openSampler();
            step([this]{check(instrument()==saved_ && commands_->pluginSlots().items.empty(),"Returning from VST3 did not preserve/reassign stored sampler");});
            loaded();
        }
        else throw std::runtime_error("Unknown sampler window mode");
    }
    void observe(const char* phase)
    {
        GUITHREADINFO info{sizeof(info)}; GetGUIThreadInfo(GetCurrentThreadId(),&info);
        report_<<phase<<" modal="<<juce::Component::getNumCurrentlyModalComponents()<<" foreground="<<GetForegroundWindow()
               <<" focus="<<info.hwndFocus<<" main="<<native(*main_)<<" browser="<<(browser()?native(*browser()):nullptr)
               <<" sampler="<<(sampler()?native(*sampler()):nullptr)<<" dialog="<<fileDialog()<<'\n'; report_.flush();
    }
    void setup()
    {
        check(args_.size()>=3,"Expected sampler window mode/directory"); mode_=args_[1]; directory_=std::filesystem::u8path(args_[2].unquoted().toStdString());
        std::filesystem::create_directories(directory_); report_.open(directory_/(mode_.startsWith("preset_")?mode_.toStdString()+"-windows.txt":"windows.txt"),std::ios::trunc);
        engine::StreamingConfig streamConfig;if(mode_=="c_underflow")streamConfig.simulatedIoDelayMs=100;audio_=std::make_unique<engine::AudioEngine>(streamConfig); const auto samplerLibrary=directory_/"sampler-library";
        commands_=std::make_unique<control::CommandService>(*audio_,directory_/"presets",samplerLibrary);report_<<"sampler_library="<<samplerLibrary.string()<<"\n";
        const auto decoy=commands_->execute(control::AddTrack{model::TrackKind::midi,"Unselected MIDI track"}).id;
        track_=commands_->execute(control::AddTrack{model::TrackKind::midi,"Sampler window QA"}).id; audio_->prepare(48000);
        auto content=std::make_unique<ui::MainComponent>(*commands_,directory_/"workspace");
        find<ui::ArrangerView>(*content)->selectTrack(track_);
        main_=std::make_unique<juce::DocumentWindow>("OpenDAW sampler window QA",juce::Colours::darkgrey,juce::DocumentWindow::allButtons);
        main_->setUsingNativeTitleBar(true); main_->setContentOwned(content.release(),true); main_->centreWithSize(1100,820); main_->setVisible(true); main_->toFront(true);
        pause(250); openSampler();
        step([this,decoy] { check(instrument().kind==model::InstrumentKind::sampler,"Sampler assignment lost");
            for(const auto& t:commands_->tracks().items)if(t.id==decoy)check(t.instrument.kind==model::InstrumentKind::sine,"Browser changed an unselected MIDI track"); });
        // Fixture creation runs before interaction; actual application file loads
        // below always use the existing asynchronous decoder/graph workers.
        if (mode_ == "multi_load") dialogSamples_.create();
        else if (mode_ != "open" && !mode_.startsWith("c_")) samplerqa::wave(directory_ / firstSample, *samplerqa::tone());
        if (mode_ == "multisample") samplerqa::wave(directory_ / secondSample, *samplerqa::tone(44100, 2, 44100));
        if(mode_=="switches")sfFixtures::write(directory_/"fixture.sf2",sfFixtures::font(false,{}));
        scenarios();
    }
    void finish(bool ok,const char* error="")
    {
        stopTimer(); release();
        if(!ok && browser())
        {
            juce::FileOutputStream out(juce::File(juce::String((directory_/"failed-browser.png").string())));out.setPosition(0);out.truncate();juce::PNGImageFormat png;png.writeImageToStream(browser()->getContentComponent()->createComponentSnapshot(browser()->getContentComponent()->getLocalBounds()),out);
        }
        if(!ok && editor())
        {
            report_<<"selected_zone="<<find<ui::SamplerZonesView>(*editor())->selectedZone()<<"\n";
            for(const auto& z:instrument().sampler.zones)report_<<"zone="<<z.id<<" enabled="<<z.enabled<<" key="<<z.keyLow<<".."<<z.keyHigh<<" velocity="<<z.velocityLow<<".."<<z.velocityHigh<<" rr="<<z.roundRobinGroup<<"\n";
            juce::FileOutputStream out(juce::File(juce::String((directory_/"failed-editor.png").string())));out.setPosition(0);out.truncate();juce::PNGImageFormat png;png.writeImageToStream(editor()->createComponentSnapshot(editor()->getLocalBounds()),out);
        }
        report_<<"passed="<<ok<<" clicks="<<clicks_<<" ticks="<<gaps_.size()<<" max_gap_ms="<<maxGap_<<" error="<<error<<'\n'; report_.flush();
        std::ofstream metrics(directory_/(mode_.startsWith("preset_")?mode_.toStdString()+"-heartbeat.csv":"heartbeat.csv")); metrics<<"gap_ms\n"; for (auto gap:gaps_) metrics<<gap<<'\n';
        std::cout<<(ok?"PASS":"FAIL")<<" sampler.windows."<<mode_<<" raw_clicks="<<clicks_<<" max_gap_ms="<<maxGap_<<" "<<error<<std::endl; done_(ok);
    }
    void timerCallback() override
    {
        try
        {
            const auto t=now(); if (last_) { gaps_.push_back(t-last_); maxGap_=std::max(maxGap_,t-last_); } last_=t;
            if (!started_) { started_=true; setup(); stepStart_=now(); return; }
            if (now() - stepStart_ >= 20000)
                throw std::runtime_error("Sampler window step " + std::to_string(completedSteps_ + 1)
                    + " exceeded 20 seconds" + (inputWait_.empty() ? "" : ": " + inputWait_));
            if (steps_.empty()) { check(maxGap_<2000,"GUI heartbeat exceeded production hang threshold"); finish(true); return; }
            if (steps_.front()())
            {
                steps_.pop_front();
                ++completedSteps_;
                stepStart_ = now();
                nextActivation_ = 0;
                inputWait_.clear();
            }
        }
        catch (const std::exception& e) { finish(false,e.what()); }
    }
    juce::StringArray args_; juce::String mode_; std::filesystem::path directory_,selectedFile_; std::function<void(bool)> done_;
    DialogSamples dialogSamples_;
    std::unique_ptr<engine::AudioEngine> audio_; std::unique_ptr<control::CommandService> commands_; std::shared_ptr<plugins::Vst3Host> host_;
    std::unique_ptr<juce::DocumentWindow> main_; model::ObjectId track_{};
    juce::Component::SafePointer<juce::DialogWindow> closed_,savedWindow_;
    std::string presetId_;model::InstrumentState saved_;model::PluginDescription plugin_;
    std::unique_ptr<ui::MidiInputRouter> router_;std::jthread renderer_;std::atomic<bool> audible_{};std::atomic<unsigned> blocks_{};
    std::deque<std::function<bool()>> steps_; std::ofstream report_; std::vector<double> gaps_;
    std::string inputWait_;
    HWND inputHit_{}, inputForeground_{};
    double nextActivation_{};
    unsigned completedSteps_{};
    double stepStart_{},last_{},maxGap_{}; unsigned clicks_{}; bool started_{},held_{};
};
}
#endif
std::unique_ptr<SamplerWindowTest> startSamplerWindowTest(const juce::StringArray& args,std::function<void(bool)> done)
{
#if JUCE_WINDOWS
    return std::make_unique<Session>(args,std::move(done));
#else
    (void)args; done(false); return {};
#endif
}

#include "NativeEditorService.h"
#include <opendaw/control/PluginProgress.h>
#include <opendaw/model/Diagnostics.h>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <cmath>

namespace opendaw::plugins
{
namespace
{
constexpr std::size_t maxEncoded=64*1024,maxSessions=4;
double nowMs(){return double(control::pluginProgressClock());}
juce::String approvalName(const std::string& scope)
{
    if(scope=="persistent")return "Dauerhaft";
    if(scope=="session")return "Sitzung";
    return "Einmalig";
}

class ApprovalButton final:public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    bool keyPressed(const juce::KeyPress& key) override
    {
        if(key==juce::KeyPress::returnKey)return true;
        if(key==juce::KeyPress::spaceKey && isEnabled()){triggerClick();return true;}
        return juce::TextButton::keyPressed(key);
    }
};

class EditorApprovalDialog final:public juce::DialogWindow
{
public:
    EditorApprovalDialog(juce::Component& editor,const juce::String& host,const juce::String& identity,
                         const juce::String& plugin,model::ObjectId slot,bool session,bool persistent)
        :juce::DialogWindow("Remote-Pluginfenster freigeben",juce::LookAndFeel::getDefaultLookAndFeel()
                           .findColour(juce::ResizableWindow::backgroundColourId),false,true)
    {
        const auto bounds=juce::Desktop::getInstance().getDisplays().getDisplayForRect(editor.getScreenBounds());
        const auto width=bounds?std::clamp(int(bounds->userBounds.getWidth())-32,360,496):496;
        auto body=std::make_unique<Body>(*this,host,identity,plugin,slot,session,persistent);
        body->setSize(width,330);
        setContentOwned(body.release(),true);
        centreAroundComponent(&editor,getWidth(),getHeight());
    }
    void closeButtonPressed() override {exitModalState(0);}
    bool keyPressed(const juce::KeyPress& key) override
    {
        if(key==juce::KeyPress::escapeKey){exitModalState(0);return true;}
        if(key==juce::KeyPress::returnKey)return true;
        return juce::DialogWindow::keyPressed(key);
    }
    void focusDeny(){static_cast<Body*>(getContentComponent())->deny.grabKeyboardFocus();}

private:
    class Body final:public juce::Component
    {
    public:
        Body(EditorApprovalDialog& dialog,const juce::String& host,const juce::String& identity,
             const juce::String& plugin,model::ObjectId slot,bool session,bool persistent)
            :dialog_(dialog)
        {
            host_.setText("Host  "+host,juce::dontSendNotification);
            plugin_.setText("Plugin  "+plugin+"   |   Slot "+juce::String(juce::int64(slot)),juce::dontSendNotification);
            identity_.setText(identity.isEmpty()?"Lokale Anfrage":"Verifizierte Host-ID  "+identity.substring(0,12)+juce::String::fromUTF8("…"),
                              juce::dontSendNotification);
            idText_.setMultiLine(true);
            idText_.setReadOnly(true);
            idText_.setTextToShowWhenEmpty({},juce::Colours::transparentBlack);
            idText_.setTitle(juce::String::fromUTF8("Vollständige verifizierte Host-ID und TLS-Fingerabdruck"));
            idText_.setText(identity.replace(":","\n"),false);
            details_.setClickingTogglesState(true);
            details_.setEnabled(identity.isNotEmpty());
            details_.onClick=[this]
            {
                setSize(getWidth(),details_.getToggleState()?400:330);
                update();
            };
            once_.onClick=[this]{dialog_.exitModalState(1);};
            session_.onClick=[this]{dialog_.exitModalState(2);};
            persistent_.onClick=[this]{confirming_=true;update();deny.grabKeyboardFocus();};
            confirm_.onClick=[this]{dialog_.exitModalState(3);};
            back_.onClick=[this]{confirming_=false;update();deny.grabKeyboardFocus();};
            deny.onClick=[this]{dialog_.exitModalState(0);};
            session_.setEnabled(session);
            persistent_.setEnabled(persistent);
            session_.setTooltip(session?"Gilt bis zum Ende dieser Host-Sitzung.":juce::String::fromUTF8("Nur für eine verifizierte Cluster-Sitzung verfügbar."));
            persistent_.setTooltip(persistent?juce::String::fromUTF8("Gilt für diese verifizierte Host-ID und dieses Plugin."):juce::String::fromUTF8("In den Remote-Plugin-Einstellungen oder für diesen Host nicht verfügbar."));
            for(auto* c:std::initializer_list<juce::Component*>{&host_,&plugin_,&identity_,&details_,&idText_,&message_,
                                                              &once_,&session_,&persistent_,&confirm_,&back_,&deny})
                addAndMakeVisible(c);
            const auto background=getLookAndFeel().findColour(juce::TextButton::buttonColourId);
            once_.setColour(juce::TextButton::buttonColourId,background.interpolatedWith(juce::Colour(0xff557caf),0.28f));
            const auto persistentColour=background.interpolatedWith(juce::Colour(0xffa07b43),0.25f);
            persistent_.setColour(juce::TextButton::buttonColourId,persistentColour);
            confirm_.setColour(juce::TextButton::buttonColourId,persistentColour);
            host_.setFont(juce::Font(juce::FontOptions(17.0f).withStyle("Bold")));
            message_.setJustificationType(juce::Justification::centredLeft);
            for(auto* label:{&host_,&plugin_,&identity_,&message_})label->setMinimumHorizontalScale(1.0f);
            update();
        }

        ApprovalButton deny{"Ablehnen"};

        void resized() override
        {
            auto area=getLocalBounds().reduced(18,12);
            host_.setBounds(area.removeFromTop(34));
            plugin_.setBounds(area.removeFromTop(37));
            auto identity=area.removeFromTop(32);
            details_.setBounds(identity.removeFromRight(86));
            identity_.setBounds(identity);
            area.removeFromTop(5);
            if(details_.getToggleState())idText_.setBounds(area.removeFromTop(70));
            message_.setBounds(area.removeFromTop(52));
            auto row=[&area](juce::Component& c){c.setBounds(area.removeFromTop(31));area.removeFromTop(5);};
            if(confirming_){row(confirm_);row(back_);}
            else{row(once_);row(session_);row(persistent_);}
            deny.setBounds(area.removeFromBottom(31));
        }

    private:
        EditorApprovalDialog& dialog_;
        juce::Label host_,plugin_,identity_,message_;
        juce::TextEditor idText_;
        ApprovalButton details_{"Details"},once_{"Einmal zulassen"},session_{juce::String::fromUTF8("Für diese Sitzung zulassen")},
            persistent_{"Host + Plugin dauerhaft zulassen"},confirm_{juce::String::fromUTF8("Dauerhafte Freigabe bestätigen")},back_{juce::String::fromUTF8("Zurück")};
        bool confirming_{};

        void update()
        {
            idText_.setVisible(details_.getToggleState());
            for(auto* c:{&once_,&session_,&persistent_})c->setVisible(!confirming_);
            for(auto* c:{&confirm_,&back_})c->setVisible(confirming_);
            message_.setText(confirming_?
                juce::String::fromUTF8("Diese Host-ID darf dasselbe Plugin auch nach einer erneuten Verbindung bedienen. Widerruf unter Cluster → Remote-Plugins."):
                "Anfrage: Pluginbild ansehen und Maus- und Tastatureingaben an dieses Fenster senden. Das Fenster ist noch nicht freigegeben.",
                juce::dontSendNotification);
            resized();
        }
    };
};
class Encoder final
{
public:
    struct Job {std::string request,token;NativeEditorCapture capture;std::uint64_t sequence{},input{};};
    Encoder():thread_([this](std::stop_token stop){run(stop);}){}
    ~Encoder(){thread_.request_stop();wake_.notify_one();if(thread_.joinable())thread_.join();}
    void allow(const std::string& request,const std::string& token){std::lock_guard lock(mutex_);allowed_[request]=token;}
    void revoke(const std::string& request){std::lock_guard lock(mutex_);allowed_.erase(request);jobs_.erase(request);frames_.erase(request);}
    bool enqueue(Job job)
    {
        std::lock_guard lock(mutex_);if(!allowed_.contains(job.request) || allowed_[job.request]!=job.token)return false;
        const auto replaced=jobs_.contains(job.request);jobs_[job.request]=std::move(job);wake_.notify_one();return !replaced;
    }
    std::shared_ptr<const control::EditorFrame> frame(const std::string& request) const
    {std::lock_guard lock(mutex_);const auto at=frames_.find(request);return at==frames_.end()?nullptr:at->second;}
private:
    mutable std::mutex mutex_;std::condition_variable wake_;std::map<std::string,std::string> allowed_;
    std::map<std::string,Job> jobs_;std::map<std::string,std::shared_ptr<const control::EditorFrame>> frames_;std::jthread thread_;
    void run(std::stop_token stop)
    {
        while(!stop.stop_requested())
        {
            Job job;
            {std::unique_lock lock(mutex_);wake_.wait_for(lock,std::chrono::milliseconds(100),[&]{return stop.stop_requested() || !jobs_.empty();});if(stop.stop_requested())break;if(jobs_.empty())continue;auto at=jobs_.begin();job=std::move(at->second);jobs_.erase(at);}
            const auto begin=std::chrono::steady_clock::now();auto image=job.capture.pixels;
            if(!image.isValid() || image.getWidth()>8192 || image.getHeight()>8192 || std::uint64_t(image.getWidth())*image.getHeight()>8*1024*1024)continue;
            const auto scale=std::min({1.0,1200.0/image.getWidth(),900.0/image.getHeight()});
            if(scale<1)image=image.rescaled(std::max(1,int(image.getWidth()*scale)),std::max(1,int(image.getHeight()*scale)),juce::Graphics::mediumResamplingQuality);
            auto result=std::make_shared<control::EditorFrame>();bool encoded=false;
            for(float quality:{.75f,.5f,.25f})
            {
                juce::MemoryOutputStream output;juce::JPEGImageFormat format;format.setQuality(quality);
                if(format.writeImageToStream(image,output) && output.getDataSize()<=maxEncoded)
                {const auto* bytes=static_cast<const std::uint8_t*>(output.getData());result->jpeg.assign(bytes,bytes+output.getDataSize());encoded=true;break;}
            }
            if(!encoded)continue;
            result->sequence=job.sequence;result->inputSequence=job.input;result->width=image.getWidth();result->height=image.getHeight();result->logicalWidth=job.capture.logicalWidth;result->logicalHeight=job.capture.logicalHeight;result->capturedMs=job.capture.capturedMs;result->captureCostMs=job.capture.costMs;
            result->encodeCostMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            result->receivedMs=nowMs();
            {std::lock_guard lock(mutex_);const auto at=allowed_.find(job.request);if(at!=allowed_.end() && at->second==job.token)frames_[job.request]=std::move(result);}
        }
    }
};
}
struct NativeEditorService::Impl
{
    Finder find;SurfaceFactory makeSurface;Encoder encoder;
    struct Session
    {
        control::EditorStatus status;std::string peer;NativeEditorHandle handle;std::shared_ptr<NativeEditorSurface> surface;
        control::RemotePluginPreferences* preferences{};juce::String identity,connectionSession;std::uint64_t revocation{};
        std::function<bool()> stillAuthorized;
        juce::Component::SafePointer<EditorApprovalDialog> prompt;
        std::set<int> keys,buttons;double inputTime{},lastActivity{};std::uint64_t sequence{},lastEncoded{};double lastCapture{};unsigned calls{};bool stopping{},releasing{};
    };
    std::map<std::string,Session> sessions;std::shared_ptr<bool> alive=std::make_shared<bool>(true);
    explicit Impl(Finder f,SurfaceFactory factory):find(std::move(f)),makeSurface(std::move(factory)){}
    bool current(const Session& s) const
    {
        const auto handle=find(s.status.slot);
        return handle.instance && handle.instance==s.handle.instance && handle.editor && handle.editor==s.handle.editor && handle.editor->isShowing();
    }
    bool eligible(const Session& s) const
    {
        return (!s.stillAuthorized || s.stillAuthorized()) && (!s.preferences || s.preferences->revocation==s.revocation) && current(s);
    }
    void release(Session& s)
    {
        if(s.releasing)return;s.releasing=true;++s.calls;
        struct Guard{Session& session;~Guard(){--session.calls;session.releasing=false;}} guard{s};
        s.keys.clear();s.buttons.clear();
        const auto surface=s.surface;
        if(surface && s.handle.editor)
        {
            control::EditorInput input;input.kind=control::EditorInputKind::release;input.width=s.status.width;input.height=s.status.height;juce::String ignored;
            auto reason=control::Error::pluginUnavailable;
            (void)surface->input(*s.handle.editor,input,ignored,reason);
        }
    }
    void stop(Session& s,const std::string& state,const std::string& error)
    {
        if(s.stopping)return;s.stopping=true;++s.calls;
        if(s.status.state=="active" && s.handle.editor)
            if(auto* root=s.handle.editor->getTopLevelComponent())root->setName(juce::String(s.status.name));
        s.stillAuthorized={};
        s.status.state=state;s.status.error=error;s.status.token.clear();encoder.revoke(s.status.request);
        release(s);s.surface.reset();
        if(s.prompt){s.prompt->exitModalState(0);s.prompt=nullptr;}
        --s.calls;s.stopping=false;
    }
    void approve(const std::string& request,int decision,bool remember)
    {
        const auto at=sessions.find(request);
        if(at==sessions.end() || at->second.status.state!="pending")return;
        auto& s=at->second;
        s.prompt=nullptr;
        if(decision<1 || decision>3){stop(s,"denied","Fensterfreigabe auf Zielhost abgelehnt");return;}
        if(!eligible(s)){stop(s,"closed","Fenster, Host-Sitzung oder Freigabe nicht mehr aktuell");return;}
        ++s.calls;
        struct Guard{Session& session;~Guard(){--session.calls;}} guard{s};
        auto surface=makeSurface?makeSurface(*s.handle.editor):createNativeEditorSurface(*s.handle.editor);
        if(s.status.state!="pending")return;
        if(!eligible(s)){stop(s,"closed","Fenster, Host-Sitzung oder Freigabe nicht mehr aktuell");return;}
        if(!surface){stop(s,"unsupported","Sichere Fensteraufnahme nicht verfügbar. Parametersteuerung verwenden.");return;}
        if(remember && decision>=2 && (!s.preferences || !s.preferences->grant(s.identity,s.handle.pluginIdentity,s.connectionSession,decision==3)))
        {stop(s,"denied","Freigaberegel konnte nicht gespeichert werden");return;}
        s.surface=std::move(surface);
        s.status.approval=decision==3?"persistent":decision==2?"session":"once";
        s.status.token=juce::Uuid().toString().toStdString();s.status.state="active";s.status.backend=s.surface->name().toStdString();
        encoder.allow(request,s.status.token);
        if(auto* root=s.handle.editor->getTopLevelComponent())
        {
            root->setName(juce::String(s.status.name)+" | Remote: "+juce::String(s.status.host)+" | "+approvalName(s.status.approval));
#if JUCE_MAC
            if(juce::Process::isForegroundProcess())
#endif
                root->toFront(true);
        }
        s.lastActivity=nowMs();
    }
    void pump()
    {
        const auto now=nowMs();
        for(auto& [request,s]:sessions)
        {
            if(s.status.state!="active" && s.status.state!="pending")continue;
            if(!eligible(s)){stop(s,"closed","Fenster, Host-Sitzung oder Freigabe nicht mehr aktuell");continue;}
            if(s.status.state!="active")continue;
            if(now-s.lastCapture<1000.0/(s.preferences?s.preferences->fps:10)-3.0)continue;
            if(!current(s)){stop(s,"closed","Plugininstanz gewechselt oder Fenster geschlossen; erneut freigeben");continue;}
            if((!s.buttons.empty() || !s.keys.empty()) && now-s.lastActivity>1000)release(s);
            if(s.status.state!="active" || !current(s))continue;
            ++s.calls;
            struct Guard{Session& session;~Guard(){--session.calls;}} guard{s};
            const auto surface=s.surface;
            const auto capture=surface->capture(*s.handle.editor);
            if(s.status.state!="active" || !current(s))continue;
            s.status.width=s.handle.editor->getWidth();s.status.height=s.handle.editor->getHeight();
            if(capture.error.isNotEmpty()){s.status.error=capture.error.toStdString();continue;}
            if(!capture.pixels.isValid())continue;
            if(capture.logicalWidth!=s.status.width || capture.logicalHeight!=s.status.height)continue;
            ++s.status.captured;++s.sequence;s.lastCapture=now;s.status.captureCostMs=capture.costMs;
            if(!encoder.enqueue({request,s.status.token,capture,s.sequence,capture.capturedMs>=s.inputTime?s.status.inputSequence:0}))++s.status.dropped;
            if(const auto frame=encoder.frame(request);frame && frame->sequence!=s.lastEncoded){s.lastEncoded=frame->sequence;++s.status.encoded;s.status.encodeCostMs=frame->encodeCostMs;}
        }
    }
};
NativeEditorService::NativeEditorService(Finder find,SurfaceFactory factory):impl_(std::make_unique<Impl>(std::move(find),std::move(factory))){startTimerHz(30);}
NativeEditorService::~NativeEditorService(){stopTimer();*impl_->alive=false;closeAll();}
control::Result NativeEditorService::request(model::ObjectId slot,const std::string& request,const std::string& peer)
{return requestAuthorized(slot,request,peer,{},{},nullptr);}
control::Result NativeEditorService::requestAuthorized(model::ObjectId slot,const std::string& request,const std::string& peer,const std::string& fingerprint,const std::string& connectionSession,control::RemotePluginPreferences* preferences,control::EditorRequester requester)
{
    auto& s=*impl_;if(!model::projectUuid(request) || !model::projectUuid(peer))return {control::Error::invalidPlugin};
    if(s.sessions.contains(request))return {};
    std::size_t active{};for(const auto& [id,session]:s.sessions)if(session.status.state=="active" || session.status.state=="pending")++active;
    for(const auto& [id,session]:s.sessions)if(session.status.slot==slot && (session.status.state=="active" || session.status.state=="pending"))return {control::Error::busy};
    if(active>=maxSessions)return {control::Error::busy};
    while(s.sessions.size()>=16){const auto at=std::find_if(s.sessions.begin(),s.sessions.end(),[](const auto& p){return !p.second.calls && p.second.status.state!="active" && p.second.status.state!="pending";});if(at==s.sessions.end())return {control::Error::busy};s.sessions.erase(at);}
    auto handle=s.find(slot);if(!handle.instance || !handle.editor || !handle.editor->isShowing())return {control::Error::pluginUnavailable};
    auto& session=s.sessions[request];session.handle=std::move(handle);session.peer=peer;session.status.slot=slot;session.status.request=request;session.status.state="pending";session.status.name=session.handle.editor->getTopLevelComponent()->getName().upToFirstOccurrenceOf(" | Remote ",false,false).toStdString();session.status.width=session.handle.editor->getWidth();session.status.height=session.handle.editor->getHeight();
    session.preferences=preferences;session.identity=juce::String(peer)+":"+juce::String(fingerprint);session.connectionSession=connectionSession;session.revocation=preferences?preferences->revocation:0;
    session.stillAuthorized=std::move(requester.stillAuthorized);
    const bool verified=control::RemotePluginPreferences::validIdentity(session.identity);
    session.status.host=requester.hostName.empty()?(verified?juce::String(peer).substring(0,12).toStdString():"Lokaler MCP-Client"):requester.hostName;
    if(preferences)
    {
        const auto approval=preferences->approval(session.identity,session.handle.pluginIdentity,connectionSession);
        if(approval.isNotEmpty()){s.approve(request,approval=="persistent"?3:2,false);return {};}
    }
    const bool mayRemember=preferences && verified && !connectionSession.empty() && session.handle.pluginIdentity.isNotEmpty();
    auto* prompt=new EditorApprovalDialog(*session.handle.editor,juce::String(session.status.host),
        verified?session.identity:juce::String{},juce::String(session.status.name),slot,mayRemember,mayRemember && preferences->mode!=0);
    session.prompt=prompt;
    const std::weak_ptr<bool> alive=s.alive;
    prompt->enterModalState(true,juce::ModalCallbackFunction::create([this,alive,request](int result)
    {
        if(const auto a=alive.lock();a && *a)
        {
            const auto at=impl_->sessions.find(request);
            if(at==impl_->sessions.end() || at->second.status.state!="pending")return;
            at->second.prompt=nullptr;
#if JUCE_MAC
            // Restore the key window after AppKit has disposed the modal.
            juce::MessageManager::callAsync([this,alive,request,result]
            {
                if(const auto owner=alive.lock();owner && *owner)impl_->approve(request,result,true);
            });
#else
            impl_->approve(request,result,true);
#endif
        }
    }),true);
    prompt->focusDeny();
    return {};
}
control::EditorStatus NativeEditorService::status(const std::string& request) const
{
    const auto at=impl_->sessions.find(request);if(at==impl_->sessions.end()){control::EditorStatus s;s.error="Fensteranfrage nicht vorhanden";return s;}
    if((at->second.status.state=="active" || at->second.status.state=="pending") && !impl_->eligible(at->second))
        impl_->stop(at->second,"closed","Fenster, Host-Sitzung oder Freigabe nicht mehr aktuell");
    if(at->second.preferences && at->second.preferences->revocation!=at->second.revocation && (at->second.status.state=="active" || at->second.status.state=="pending"))impl_->stop(at->second,"closed","Freigabe lokal widerrufen");
    return at->second.status;
}
std::vector<control::EditorStatus> NativeEditorService::activeEditors() const
{
    std::vector<control::EditorStatus> rows;
    for(const auto& [request,session]:impl_->sessions)
        if(session.status.state=="active" && impl_->eligible(session))rows.push_back(session.status);
    return rows;
}
std::shared_ptr<const control::EditorFrame> NativeEditorService::frame(const std::string& request) const{return status(request).state=="active"?impl_->encoder.frame(request):nullptr;}
control::Result NativeEditorService::input(const std::string& request,const std::string& token,const control::EditorInput& input)
{
    auto& s=*impl_;
    const auto at=s.sessions.find(request);
    if(at==s.sessions.end()) return {control::Error::editorWindowClosed};
    auto& session=at->second;
    if(session.preferences && session.preferences->revocation!=session.revocation)
    {
        s.stop(session,"closed","Freigabe lokal widerrufen");
        return {control::Error::editorWindowNotAuthorized};
    }
    if(session.status.state=="closed") return {control::Error::editorWindowClosed};
    if(session.status.state!="active" || (session.stillAuthorized && !session.stillAuthorized()) || token.empty() || session.status.token!=token)
        return {control::Error::editorWindowNotAuthorized};
    if(!s.current(session)) return {control::Error::editorWindowHandleInvalid};
    if(session.releasing || !session.surface || session.lastCapture==0) return {control::Error::pluginUnavailable};
    if(input.sequence<=session.status.inputSequence)return {};
    if(input.width!=session.handle.editor->getWidth() || input.height!=session.handle.editor->getHeight() || input.frame>session.sequence || session.sequence-input.frame>20)return {control::Error::staleRevision};
    if(input.kind!=control::EditorInputKind::release && (input.x<0 || input.y<0 || input.x>=input.width || input.y>=input.height))return {control::Error::invalidPosition};
    if(input.clicks<1 || input.clicks>4 || input.text.size()>128 || input.modifiers<0 || input.modifiers>15 || input.button<0 || input.button>3 || !std::isfinite(input.x) || !std::isfinite(input.y) || !std::isfinite(input.wheelX) || !std::isfinite(input.wheelY) || std::abs(input.wheelX)>10 || std::abs(input.wheelY)>10)return {control::Error::invalidPluginParameter};
    if(int(input.kind)<0 || int(input.kind)>int(control::EditorInputKind::release) || ((input.kind==control::EditorInputKind::down || input.kind==control::EditorInputKind::up) && !input.button) || ((input.kind==control::EditorInputKind::keyDown || input.kind==control::EditorInputKind::keyUp) && (input.key<1 || input.key>255)) || session.keys.size()>=32 && input.kind==control::EditorInputKind::keyDown && !session.keys.contains(input.key))return {control::Error::invalidPluginParameter};
    ++session.calls;
    struct Guard{Impl::Session& session;~Guard(){--session.calls;}} guard{session};
    const auto surface=session.surface;
    juce::String error;
    auto reason=control::Error::pluginUnavailable;
    const auto accepted=surface->input(*session.handle.editor,input,error,reason);
    if(session.status.state!="active" || !s.current(session))return {control::Error::editorWindowClosed};
    if(!accepted)
    {
        session.status.error=error.toStdString();
        diagnostics::record("plugin_editor","REMOTE_INPUT_REJECTED",control::editorInputReason(reason));
        return {reason};
    }
    if(input.kind==control::EditorInputKind::down)session.buttons.insert(input.button);
    if(input.kind==control::EditorInputKind::up)session.buttons.erase(input.button);
    if(input.kind==control::EditorInputKind::keyDown)session.keys.insert(input.key);
    if(input.kind==control::EditorInputKind::keyUp)session.keys.erase(input.key);
    if(input.kind==control::EditorInputKind::release){session.buttons.clear();session.keys.clear();}
    session.status.error.clear();session.status.inputSequence=input.sequence;++session.status.inputs;session.inputTime=nowMs();session.lastActivity=session.inputTime;return {};
}
void NativeEditorService::close(const std::string& request,bool dismiss)
{
    const auto at=impl_->sessions.find(request);
    if(at==impl_->sessions.end()) return;
    auto& session=at->second;
    juce::Component::SafePointer<juce::DocumentWindow> window;
    if(dismiss && (session.status.state=="active" || session.status.state=="pending") && impl_->current(session))
        window=dynamic_cast<juce::DocumentWindow*>(session.handle.editor->getTopLevelComponent());
    impl_->stop(session,"closed","Freigabe beendet");
    if(window) window->closeButtonPressed();
}
void NativeEditorService::closeAll(){for(auto& [request,session]:impl_->sessions)impl_->stop(session,"closed","Freigabe beendet");}
bool NativeEditorService::approveForTest(const std::string& request)
{
    const auto at=impl_->sessions.find(request);if(at==impl_->sessions.end() || !at->second.prompt)return false;
#if JUCE_MAC
    // CTest starts the executable directly. Simulate local app activation as
    // well as the local approval; production remote RPC cannot enter this path.
    if(!activateNativeEditorTestApplication())return false;
    at->second.prompt->toFront(true);
#endif
    at->second.prompt->exitModalState(1);return true;
}
void NativeEditorService::timerCallback(){impl_->pump();}
}

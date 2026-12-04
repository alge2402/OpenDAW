#pragma once
#include "ClusterPerformanceNative.h"
#include "../src/bridge/ClusterProjectStore.h"
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace opendaw::tests::c34
{
inline bool nativeHostControl(const std::filesystem::path& root,const juce::String& instrument,const juce::String& effect,bool editorTest=false)
{
    Pair p(root);auto host=std::make_shared<plugins::Vst3Host>(root/"native-worker",std::filesystem::u8path(fixtures::scannerExecutable().getFullPathName().toStdString()));
    host->connect(&p.worker);p.worker.setPluginController(host.get());p.wa->setPluginFactory(host);
    struct Close
    {
        Pair& p;std::shared_ptr<plugins::Vst3Host> host;
        ~Close(){p.worker.setPluginController(nullptr);host->closeEditors();host->connect(nullptr);p.wa->setPlaying(false);p.wa->shutdown();host->drainDisposals();}
    } close{p,host};
    std::array<float,256> callbackLeft{},callbackRight{};
    auto wait=[&](auto predicate,const char* reason,int seconds=30)
    {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);
        while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(2);p.cycle();if(p.wa->telemetry().prepared)p.wa->render(callbackLeft.data(),callbackRight.data(),256);if(predicate())return;}
        throw std::runtime_error(reason);
    };
    p.link();check(p.wa->prepare(48000),"Prepare actual owner engine");
    run(p.worker,PluginAction{PluginActionKind::rescan,0,{instrument.toStdString(),effect.toStdString()}});
    wait([&]{return p.worker.pluginScanStatus().find("Scan beendet")!=std::string::npos;},"Scan native instrument/effect on owner");
    const auto track=run(p.worker,AddTrack{TrackKind::midi,"Native remote worker instrument"});
    const auto clip=run(p.worker,AddMidiClip{track,{},7680,"Native control A4"});run(p.worker,CreateNotes{clip,{{69,0,3840,100,1}}});
    auto& resources=p.ms.hostResources();
    check(resources.refresh(p.workerId,"plugins").isEmpty(),"Request native catalogue from controller");
    wait([&]{return !bool(resources.catalog(p.workerId,"plugins")["busy"]);},"Native catalogue TLS wire");
    const auto entries=resources.catalog(p.workerId,"plugins")["rows"];Json synth,fx;
    for(const auto& entry:*entries.getArray())if(bool(entry["available"])){if(bool(entry["instrument"]))synth=entry;else fx=entry;}
    check(synth.isObject() && fx.isObject(),"Both native formats were process validated locally");
    if(editorTest)check(synth["name"].toString()=="OpenDAW QA Sine" && synth["vendor"].toString()=="OpenDAW QA","Local automatic QA consent is restricted to the original QA instrument fixture");
    const auto send=[&](const Json& action)
    {
        for(int attempt=0;attempt<4;++attempt)
        {
        check(resources.refresh(p.workerId,"tracks").isEmpty(),"Refresh native owner CAS scope");wait([&]{return !bool(resources.catalog(p.workerId,"tracks")["busy"]);},"Actual owner revision");
        const auto request=resources.command(p.workerId,action);check(request.isNotEmpty(),"Enqueue authorized native command");
        wait([&]{return resources.operation(request)["state"].toString()!="pending";},"Native command result");
        const auto result=resources.operation(request);
        // Native UI gestures commit on the owner timer. A rejected pre-execution
        // CAS may be queried and explicitly retried by this QA controller.
        if(result["state"].toString()=="failed" && result["error"].toString()=="staleRevision")continue;
        if(result["state"].toString()!="assigned")std::cerr<<encode(result)<<'\n';check(result["state"].toString()=="assigned","Actual host accepted native command");return result;
        }
        throw std::runtime_error("Native owner revision did not settle within bounded QA CAS retries");
    };
    const auto add=[&](const Json& entry){return send(object({{"op","pluginAdd"},{"channel",id(track)},{"key",entry["key"]},{"classId",entry["classId"]}}));};
    const auto synthId=value(add(synth)["slot"]),fxId=value(add(fx)["slot"]);
    const auto loaded=[&]{const auto statuses=host->statuses();return std::count_if(statuses.begin(),statuses.end(),[](const auto& status){return status.loaded;})==2;};
    wait(loaded,"Instantiate both actual native plugins on worker");
    if(editorTest)
    {
        const auto opened=send(object({{"op","pluginEditorOpen"},{"slot",id(synthId)}}));
        const auto editor=opened["editor"].toString();check(resources.watchEditor(p.workerId,editor,opened["editorSession"].toString()),"Watch only newly authorized request");
        wait([&]{return resources.editorStatus(editor)["state"].toString()=="pending";},"Target-side consent pending");
        check(!resources.editorFrame(editor),"No pixels before explicit target-side approval");
        control::EditorInput event;event.sequence=1;event.frame=1;event.width=440;event.height=240;event.x=330;event.y=169;event.kind=control::EditorInputKind::down;event.button=1;
        check(!resources.editorInput(editor,event),"No input token before consent");
        check(host->approveRemoteEditorForTest(editor.toStdString()),"Local QA approval of original QA plugin only");
        wait([&]{return resources.editorStatus(editor)["state"].toString()=="active";},"Native backend activated after consent");
        wait([&]{return bool(resources.editorFrame(editor));},"Native window pixels captured and transferred",20);
        const auto first=resources.editorFrame(editor);const auto image=juce::ImageFileFormat::loadFrom(first->jpeg.data(),first->jpeg.size());
        check(image.isValid() && image.getWidth()==first->width && image.getHeight()==first->height && first->logicalWidth==440 && first->logicalHeight==240,"Decoded frame is actual scoped native pane");
#if JUCE_LINUX
        check(image.getPixelAt(2,2).getBlue()>10,"Original native QA pane contains actual coloured pixels, not a black pixmap conversion");
#endif
        {juce::FileOutputStream output(juce::File(juce::String((root/"native-editor.png").string())));juce::PNGImageFormat format;check(format.writeImageToStream(image,output),"Retain native pixel evidence");}
        {
            const auto project=p.worker.clusterProject();const auto actual=*std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& s){return s.id==synthId;});
            auto stale=actual;stale.state.push_back(0);stale.stateCrc=model::pluginStateCrc(stale.state);
            std::atomic<bool> ended{};std::jthread speculative([&](std::stop_token stop){std::string error;(void)host->create(stale,48000,error,stop);ended=true;});
            bool preparing=false;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
            // Keep the message queue still: the speculative request may stage
            // preflight, but can never install a replacement in this fixture.
            while(!preparing && !ended.load() && std::chrono::steady_clock::now()<deadline)
            {for(const auto& status:host->statuses())if(status.slot==synthId && !status.loaded)preparing=true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            const auto during=host->remoteEditorStatus(editor.toStdString()).state;
            speculative.request_stop();speculative.join();
            std::jthread reconcile([&]{std::string error;(void)host->create(actual,48000,error,{});});reconcile.join();
            check(preparing,"Stage a real cancelled preflight without replacing the owned plugin");
            check(during=="active" && host->remoteEditorStatus(editor.toStdString()).state=="active","Speculative graph preflight retains consent for the same healthy native instance");
        }
        const auto synthParams=host->parameters(synthId);const auto parameter=std::find_if(synthParams.begin(),synthParams.end(),[](const auto& p){return juce::String(p.name).containsIgnoreCase("Gain") && !p.discrete;});check(parameter!=synthParams.end(),"Native gain parameter present");
        const auto before=host->parameterInfo(synthId,parameter->id)->value;const double wanted=before>.5?.2:.8;
        std::uint64_t sequence{};
        const auto input=[&](control::EditorInputKind kind,int key=0,const char* text="")
        {const auto frame=resources.editorFrame(editor);check(bool(frame),"Fresh native frame before input");event.sequence=++sequence;event.frame=frame->sequence;event.width=frame->logicalWidth;event.height=frame->logicalHeight;event.kind=kind;event.key=key;event.text=text;check(resources.editorInput(editor,event),"Scoped authenticated input accepted into wire");};
        const auto focusReady=[&]
        {
            // Native activation is asynchronous, especially after hiding the
            // foreign-window fixture. A successful wire enqueue does not prove
            // that AppKit/Win32 has made the owned plugin the input target.
            try{wait([&]{const auto frame=resources.editorFrame(editor);if(!frame)return false;
                auto move=event;move.sequence=++sequence;move.frame=frame->sequence;move.width=frame->logicalWidth;move.height=frame->logicalHeight;move.kind=control::EditorInputKind::move;move.x=330;move.y=169;
                return host->remoteEditorInput(editor.toStdString(),host->remoteEditorStatus(editor.toStdString()).token,move).ok();},"Owned native window has actual input focus",5);}
            catch(...){const auto status=host->remoteEditorStatus(editor.toStdString());std::cerr<<"NATIVE_FOCUS state="<<status.state<<" error="<<status.error<<" foreground="<<juce::Process::isForegroundProcess()<<std::endl;throw;}
        };
        focusReady();
        const auto start=juce::Time::getMillisecondCounterHiRes();
        input(control::EditorInputKind::down);p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(20);input(control::EditorInputKind::up);
        try{wait([&]{return std::abs(host->parameterInfo(synthId,parameter->id)->value-wanted)<.001;},"Remote mouse clicked actual native QA button",5);}
        catch(...){const auto status=host->remoteEditorStatus(editor.toStdString());std::cerr<<"Native editor mouse diagnostics: "<<status.state<<" | "<<status.error<<" | inputs="<<status.inputs<<" | gain="<<host->parameterInfo(synthId,parameter->id)->value<<'\n';throw;}
        wait([&]{return resources.editorFrame(editor)->inputSequence>=sequence;},"New pixels echo processed input sequence");
        const auto imageLatency=juce::Time::getMillisecondCounterHiRes()-start;
        input(control::EditorInputKind::keyDown,32," ");p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(20);input(control::EditorInputKind::keyUp,32," ");
        wait([&]{return std::abs(host->parameterInfo(synthId,parameter->id)->value-(wanted>.5?.2:.8))<.001;},"Remote keyboard activates focused native QA button");
        const auto offset=std::find_if(synthParams.begin(),synthParams.end(),[](const auto& p){return juce::String(p.name).containsIgnoreCase("Offset") && !p.discrete;});check(offset!=synthParams.end(),"Native offset parameter present");
        event.x=280;input(control::EditorInputKind::down);p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        event.x=400;input(control::EditorInputKind::move);p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(5);input(control::EditorInputKind::up);
        wait([&]{return host->parameterInfo(synthId,offset->id)->value>.8;},"Remote dragging reaches actual native event control",5);
        std::vector<std::uint8_t> beforeProgram;check(host->capturePresetState(synthId,beforeProgram).ok(),"Capture native program baseline without promoting the runtime fingerprint");
        input(control::EditorInputKind::keyDown,80,"p");p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(20);input(control::EditorInputKind::keyUp,80,"p");
        wait([&]
        {
            std::vector<std::uint8_t> actual;if(!host->capturePresetState(synthId,actual).ok() || actual==beforeProgram)return false;
            for(const auto& slot:p.worker.clusterProject()->plugins)if(slot.id==synthId)return !slot.state.empty() && slot.state==actual;
            return false;
        },"Native preset state without a normal parameter notification reaches the stored owner project",5);
        juce::Component::SafePointer<juce::Component> approvedWindow;
        for(int i=0;i<juce::Desktop::getInstance().getNumComponents();++i)
            if(auto* window=juce::Desktop::getInstance().getComponent(i);window->getName().startsWith("OpenDAW QA Sine | Remote"))approvedWindow=window;
        check(bool(approvedWindow),"Identify specifically approved owner window");
        struct ForeignPane final:juce::Component
        {
            int mouseDowns{};
            void paint(juce::Graphics& g) override{g.fillAll(juce::Colours::magenta);}
            void mouseDown(const juce::MouseEvent&) override{++mouseDowns;}
        };
        struct ForeignWindow final:juce::DocumentWindow
        {
            ForeignWindow():DocumentWindow("OpenDAW QA unrelated window - never shared",juce::Colours::magenta,closeButton)
            {setUsingNativeTitleBar(true);setContentOwned(new ForeignPane,true);}
            void closeButtonPressed() override{setVisible(false);}
        } unrelated;
        unrelated.setBounds(approvedWindow->getBounds());unrelated.setVisible(true);unrelated.toFront(true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        auto forbidden=event;const auto originalStatus=host->remoteEditorStatus(editor.toStdString());forbidden.sequence=++sequence;forbidden.frame=resources.editorFrame(editor)->sequence;forbidden.kind=control::EditorInputKind::down;
#if JUCE_WINDOWS
        const auto editorRoot=static_cast<HWND>(approvedWindow->getPeer()->getNativeHandle());
        const auto foreign=static_cast<HWND>(unrelated.getPeer()->getNativeHandle());
        const auto makeBackground=[&]
        {
            unrelated.toFront(true);
            if(GetForegroundWindow()==editorRoot) SetActiveWindow(foreign);
            wait([&]{const auto foreground=GetForegroundWindow();return foreground && foreground!=editorRoot;},
                "Approved plugin is in the background",5);
        };
        makeBackground();
        const auto clickWhileOccluded=[&]
        {
            const auto prior=host->parameterInfo(synthId,parameter->id)->value;
            event.x=330;event.y=169;
            input(control::EditorInputKind::down);p.cycle();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(15);
            input(control::EditorInputKind::up);
            wait([&]{const auto frame=resources.editorFrame(editor);return frame && frame->inputSequence==sequence;},"Worker confirms exact scoped background input");
            check(std::abs(host->parameterInfo(synthId,parameter->id)->value-prior)>.1,"Actual native control receives background click");
            // The JUCE QA pad grabs keyboard focus in its own mouseDown handler.
            // Verify that the foreign window received none of the scoped clicks.
            check(static_cast<ForeignPane*>(unrelated.getContentComponent())->mouseDowns==0,
                "The scoped delivery does not target the unrelated window");
        };
        // This visible, enabled and owned popup met the old broad blocker.
        const auto popup=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"QA modeless helper",
            WS_POPUP|WS_VISIBLE,8,8,60,30,editorRoot,nullptr,GetModuleHandleW(nullptr),nullptr);
        check(popup && IsWindowVisible(popup) && IsWindowEnabled(popup) && GetWindow(popup,GW_OWNER)==editorRoot,
            "The original blanket popup guard would reject this modeless helper");
        struct PopupGuard{HWND handle;~PopupGuard(){DestroyWindow(handle);}} popupGuard{popup};
        clickWhileOccluded();
        makeBackground();
        auto keyAttempt=forbidden;keyAttempt.sequence=++sequence;keyAttempt.frame=resources.editorFrame(editor)->sequence;
        keyAttempt.kind=control::EditorInputKind::keyDown;keyAttempt.key=32;
        const bool keyboardBackground=GetForegroundWindow()!=editorRoot;
        const auto keyResult=host->remoteEditorInput(editor.toStdString(),originalStatus.token,keyAttempt);
        if(keyResult.error!=control::Error::editorTargetNotFocused)
            std::cerr<<"QA background keyboard: background="<<keyboardBackground<<" result="
                <<control::editorInputReason(keyResult.error)<<" ok="<<keyResult.ok()<<" state="
                <<host->remoteEditorStatus(editor.toStdString()).error<<std::endl;
        check(keyResult.error==control::Error::editorTargetNotFocused,
            "Background keyboard input remains subject to local focus");
        {
            juce::AlertWindow modal("QA modal","This separate dialog blocks the approved editor.",juce::MessageBoxIconType::InfoIcon,approvedWindow.getComponent());
            modal.enterModalState(false,nullptr,false);
            auto attempt=forbidden;
            attempt.sequence=++sequence;attempt.frame=resources.editorFrame(editor)->sequence;
            check(host->remoteEditorInput(editor.toStdString(),originalStatus.token,attempt).error==control::Error::editorModalDialogBlocking,
                "A genuine owned JUCE modal blocks native input");
            modal.exitModalState(0);
        }
        check(EnableWindow(editorRoot,FALSE)==FALSE && !IsWindowEnabled(editorRoot),"Simulate a Windows modal disabling its owner");
        auto blocked=forbidden;blocked.sequence=++sequence;blocked.frame=resources.editorFrame(editor)->sequence;
        const auto blockedResult=host->remoteEditorInput(editor.toStdString(),originalStatus.token,blocked);
        EnableWindow(editorRoot,TRUE);
        check(blockedResult.error==control::Error::editorModalDialogBlocking,"Disabled Win32 owner blocks mouse input");
#else
        check(!host->remoteEditorInput(editor.toStdString(),originalStatus.token,forbidden).ok(),"Another foreground window never receives approved plugin input");
#endif
        const auto previousFrame=resources.editorFrame(editor)->sequence;
        (void)send(object({{"op","pluginParameter"},{"slot",id(synthId)},{"parameter",juce::String(parameter->id)},{"value",.3}}));
        wait([&]{return std::abs(host->parameterInfo(synthId,parameter->id)->value-.3)<.001;},"Runtime parameter settled before cancellation baseline");
        wait([&]{const auto f=resources.editorFrame(editor);return f && f->sequence>previousFrame;},"Owned window capture remains separate from an occluding unrelated window",5);
        const auto occluded=resources.editorFrame(editor);const auto isolatedImage=juce::ImageFileFormat::loadFrom(occluded->jpeg.data(),occluded->jpeg.size());
        check(isolatedImage.isValid(),"Occluded native image decodes");const auto pixel=isolatedImage.getPixelAt(2,2);
        check(!(pixel.getRed()>180 && pixel.getBlue()>180 && pixel.getGreen()<80),"Unrelated magenta window is not included in plugin pixels");
        unrelated.setVisible(false);approvedWindow->toFront(true);juce::MessageManager::getInstance()->runDispatchLoopUntil(20);focusReady();
        const auto ownerStatus=host->remoteEditorStatus(editor.toStdString());
#if JUCE_WINDOWS
        auto scroll=event;scroll.sequence=++sequence;scroll.frame=resources.editorFrame(editor)->sequence;scroll.kind=control::EditorInputKind::wheel;scroll.wheelY=1;
        const auto scrollResult=host->remoteEditorInput(editor.toStdString(),ownerStatus.token,scroll);
        const auto scrollError=host->remoteEditorStatus(editor.toStdString()).error;
        if(scrollResult.ok() || scrollError.find("Scoped Scroll nicht unterstützt")==std::string::npos)std::cerr<<"NATIVE_WHEEL_REJECTION ok="<<scrollResult.ok()<<" message="<<scrollError<<std::endl;
        check(!scrollResult.ok() && scrollError.find("Scoped Scroll nicht unterstützt")!=std::string::npos,"Native JUCE global-cursor scrolling is explicitly unsupported with parameter fallback, never silently redirected");
#elif JUCE_MAC
        const auto offsetBeforeScroll=host->parameterInfo(synthId,offset->id)->value;
        event.x=330;event.y=169;event.wheelY=offsetBeforeScroll>.5?-1:1;input(control::EditorInputKind::wheel);event.wheelY=0;
        wait([&]{return std::abs(host->parameterInfo(synthId,offset->id)->value-offsetBeforeScroll)>.01;},"macOS scoped wheel changes the actual native plugin parameter",5);
#endif
        event.sequence=++sequence;event.frame=resources.editorFrame(editor)->sequence;event.width=441;event.height=240;event.kind=control::EditorInputKind::down;
        check(!host->remoteEditorInput(editor.toStdString(),ownerStatus.token,event).ok(),"Stale geometry rejected by native owner");
        event.width=440;check(!host->remoteEditorInput(editor.toStdString(),juce::Uuid().toString().toStdString(),event).ok(),"Wrong window token rejected by native owner");
        const auto gainBeforeCancel=host->parameterInfo(synthId,parameter->id)->value;event.x=350;event.y=169;input(control::EditorInputKind::down);p.cycle();juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        resources.closeEditor(editor);wait([&]{return host->remoteEditorStatus(editor.toStdString()).state=="closed";},"Viewer close revokes target grant");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);p.cycle();
        check(std::abs(host->parameterInfo(synthId,parameter->id)->value-gainBeforeCancel)<.001,"Revoking a held mouse cancels the gesture without completing a new click");
        check(!host->remoteEditorFrame(editor.toStdString()),"Revoked encoder drops cached pixels");
        std::ofstream(root/"native-editor-result.json")<<encode(object({{"passed",true},{"backend",juce::String(ownerStatus.backend)},{"captured",id(ownerStatus.captured)},{"encoded",id(ownerStatus.encoded)},{"captureCostMs",ownerStatus.captureCostMs},{"encodeCostMs",ownerStatus.encodeCostMs},{"inputToImageLoopbackMs",imageLatency},{"realNativeMouse",true},{"realNativeKeyboard",true},{"realNativeDrag",true},{"foreignCaptureExcluded",true},{"foreignInputBlocked",true},{"unapprovedBlocked",true},{"staleGeometryBlocked",true},{"wrongTokenBlocked",true},{"physicalLan",false}}));
        std::ofstream(root/"native-renderer-limits.json")<<encode(object({{"plugin","OpenDAW QA Sine / native event pad"},{"ordinaryJuceButtons","Global cursor polling: not claimed compatible"},{"scroll",
#if JUCE_WINDOWS
        "Explicitly unsupported for native JUCE windows; parameter fallback"
#elif JUCE_MAC
        "Scoped macOS scroll verified against actual native plugin parameter"
#else
        "Scoped backend implemented; actual native scroll response not yet asserted"
#endif
        },{"modifierCombinations","No global keyboard-state injection; renderer-dependent / not claimed complete"},{"universalPluginCompatibility",false}}));
        host->closeEditors();
    }
    const auto parameters=p.worker.pluginParameters(fxId).items;
    const auto gain=std::find_if(parameters.begin(),parameters.end(),[](const auto& p){return juce::String(p.name).containsIgnoreCase("Gain") && !p.discrete;});
    check(gain!=parameters.end(),"Read the actual native Gain parameter rather than assuming enumeration order");const auto parameter=*gain;
    (void)send(object({{"op","pluginParameter"},{"slot",id(fxId)},{"parameter",juce::String(parameter.id)},{"value",.25}}));
    wait([&]{const auto p=host->parameterInfo(fxId,parameter.id);return p && std::abs(p->value-.25)<.001;},"Actual native parameter changed through remote protocol");
    (void)send(object({{"op","pluginAutomationPut"},{"slot",id(fxId)},{"parameter",juce::String(parameter.id)},{"tick","0"},{"value",.25}}));
    (void)send(object({{"op","pluginAutomationPut"},{"slot",id(fxId)},{"parameter",juce::String(parameter.id)},{"tick","960"},{"value",.75}}));
    run(p.worker,MixerTransaction{{SetAutomationMode{track,AutomationMode::off}}});
    const auto preset=send(object({{"op","pluginPresetSave"},{"slot",id(fxId)},{"name","Native state"}}))["preset"];
    (void)send(object({{"op","pluginParameter"},{"slot",id(fxId)},{"parameter",juce::String(parameter.id)},{"value",.8}}));
    wait([&]{const auto p=host->parameterInfo(fxId,parameter.id);return p && std::abs(p->value-.8)<.001;},"Native state differs before preset restore");
    (void)send(object({{"op","pluginPresetLoad"},{"slot",id(fxId)},{"preset",preset}}));
    wait([&]{const auto p=host->parameterInfo(fxId,parameter.id);return p && std::abs(p->value-.25)<.001;},"Native preset restores base value");
    check(p.worker.pluginPoints(fxId,parameter.id).items.size()==2,"Native preset retains parameter automation");
    wait([&]{return p.wa->waitForGraph(p.worker.snapshot().revision,std::chrono::milliseconds(2));},"Final actual worker graph");
    run(p.worker,Play{});std::array<float,512> left{},right{};double energy{};
    for(int i=0;i<24;++i){p.wa->render(left.data(),right.data(),512);for(float sample:left)energy+=double(sample)*sample;}
    run(p.worker,Stop{});check(energy>1e-5 && p.wa->telemetry().fontFallbackStarts==0,"Remote native instrument/effect produce actual non-sine-fallback audio");
    (void)send(object({{"op","pluginBypass"},{"slot",id(fxId)},{"enabled",false}}));
    (void)send(object({{"op","pluginCapture"},{"slot",id(synthId)}}));(void)send(object({{"op","pluginCapture"},{"slot",id(fxId)}}));
    const auto original=p.worker.clusterProject();const ProjectIdentity identity{ProjectType::singleHost,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString()};
    auto saved=captureCheckpoint(original,p.workerId,identity,p.worker.snapshot().revision,root/"checkpoint");wait([&]{return saved->done.load();},"Capture actual plugin states");
    check(saved->error.isEmpty(),"Native checkpoint captures state bytes");auto restored=verifyCheckpoint(saved->checkpoint,identity,root/"restore",true);wait([&]{return restored->done.load();},"Validate native checkpoint");
    check(restored->error.isEmpty() && restored->project->plugins==original->plugins,"Centrally stored native states restore exact host/class/automation associations");
    check(p.master.clusterProject()->plugins.empty(),"Controller never instantiates a worker's native plugin binary");
    std::ofstream(root/"native-host-control.json")<<encode(object({{"passed",true},{"nativeInstrument",true},{"nativeEffect",true},{"parameter",true},{"automation",true},{"statePreset",true},{"centralCheckpoint",true},{"audioEnergy",energy},{"physicalLan",false}}));
    return true;
}
}

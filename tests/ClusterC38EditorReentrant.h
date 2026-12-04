#pragma once
#include "../src/plugins/NativeEditorService.h"
// Model-only native callback lifetime test, separate from real renderer tests.
inline bool runC38EditorReentrancyTest()
{
    using namespace opendaw;
    struct Window final:juce::DocumentWindow
    {
        juce::Component content;
        Window():DocumentWindow("C3.8 owned callback fixture",juce::Colours::navy,closeButton)
        {content.setSize(80,50);setUsingNativeTitleBar(true);setContentNonOwned(&content,false);centreWithSize(80,50);setVisible(true);}
        void closeButtonPressed() override{setVisible(false);}
    } window;
    plugins::NativeEditorService* owner{};auto instance=std::make_shared<int>(1);
    unsigned destroyed{};bool inInput{},destroyedDuringInput{},closeOnCapture{};std::string request;
    struct Surface final:plugins::NativeEditorSurface
    {
        std::function<void()> stop;unsigned& destroyed;bool& inInput;bool& bad;bool& closeOnCapture;
        Surface(std::function<void()> f,unsigned& d,bool& i,bool& b,bool& c):stop(std::move(f)),destroyed(d),inInput(i),bad(b),closeOnCapture(c){}
        ~Surface() override{++destroyed;if(inInput)bad=true;}
        juce::String name() const override{return "model-only callback lifetime";}
        plugins::NativeEditorCapture capture(juce::Component& c) override
        {if(closeOnCapture)stop();return {juce::Image(juce::Image::RGB,16,16,true,juce::SoftwareImageType()),c.getWidth(),c.getHeight(),double(control::pluginProgressClock()),0,{}};}
        bool input(juce::Component&,const control::EditorInput& input,juce::String&,control::Error&) override
        {if(input.kind==control::EditorInputKind::release){stop();return true;}inInput=true;stop();if(destroyed)bad=true;inInput=false;return true;}
    };
    plugins::NativeEditorService service([&](model::ObjectId)->plugins::NativeEditorHandle{return {instance,&window.content};},
        [&](juce::Component&)->std::unique_ptr<plugins::NativeEditorSurface>{return std::make_unique<Surface>([&]{owner->close(request);},destroyed,inInput,destroyedDuringInput,closeOnCapture);});
    owner=&service;
    const auto require=[](bool b,const char* message){if(!b)throw std::runtime_error(message);};
    const auto wait=[&](auto predicate)
    {const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(std::chrono::steady_clock::now()<end){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(predicate())return;}throw std::runtime_error("Reentrant fixture deadline");};
    request=juce::Uuid().toString().toStdString();require(service.request(1,request,juce::Uuid().toString().toStdString()).ok(),"Create owned model request");
    require(service.approveForTest(request),"Local model fixture approval");wait([&]{return bool(service.frame(request));});
    const auto status=service.status(request);const auto frame=service.frame(request);
    control::EditorInput input;input.kind=control::EditorInputKind::down;input.button=1;input.x=2;input.y=2;input.width=frame->logicalWidth;input.height=frame->logicalHeight;input.frame=frame->sequence;input.sequence=1;
    require(!service.input(request,status.token,input).ok(),"Close inside native input revokes the in-flight grant");
    if(service.status(request).state!="closed" || service.frame(request) || destroyed!=1 || destroyedDuringInput)
        std::cerr<<"Reentrant state="<<service.status(request).state<<" error="<<service.status(request).error<<" destroyed="<<destroyed<<" inCallback="<<destroyedDuringInput<<" geometry="<<input.width<<","<<input.height<<'\n';
    require(service.status(request).state=="closed" && !service.frame(request) && destroyed==1 && !destroyedDuringInput,"Surface survives until callback returns, recursive release is bounded, cached pixels revoked");
    closeOnCapture=true;request=juce::Uuid().toString().toStdString();require(service.request(1,request,juce::Uuid().toString().toStdString()).ok(),"Second owned model request");
    require(service.approveForTest(request),"Local capture fixture approval");wait([&]{return service.status(request).state=="closed";});
    require(!service.frame(request) && destroyed==2,"Closing during capture never queues revoked pixels");
    return true;
}

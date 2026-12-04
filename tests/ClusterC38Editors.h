#pragma once
#include "../src/bridge/HostEditorStreams.h"
// Protocol/authority model only; real native pixels/gestures have a separate test.
class C38EditorController final:public C38PluginController
{
public:
    using C38PluginController::C38PluginController;
    EditorStatus state;unsigned received{},closed{};
    Result requestRemoteEditor(ObjectId slot,const std::string& request,const std::string&) override
    {state={};state.state="pending";state.request=request;state.slot=slot;state.width=440;state.height=240;return {};}
    EditorStatus remoteEditorStatus(const std::string&) const override{return state;}
    Result remoteEditorInput(const std::string& request,const std::string& token,const EditorInput& input) override
    {if(state.state!="active" || request!=state.request || state.token!=token)return {Error::pluginUnavailable};if(input.sequence<=state.inputSequence)return {};state.inputSequence=input.sequence;++received;return {};}
    void closeRemoteEditor(const std::string&) override{state.state="closed";state.token.clear();++closed;}
};
inline void c38EditorProtocolCase(Pair& p)
{
    C38EditorController backend(p.worker,p.root);p.worker.setPluginController(&backend);
    struct Reset{CommandService& c;~Reset(){c.setPluginController(nullptr);}} reset{p.worker};
    std::uint64_t connection=1;std::deque<Json> toOwner,toViewer;bool capacity=true;
    HostEditorStreams owner(p.worker,p.workerId,[&](const auto& peer,const Json& v){check(peer==p.masterId,"Frames/status stay on exact creator peer");toViewer.push_back(v.clone());return true;},[&](const auto& peer){return peer==p.masterId?connection:0;});
    HostEditorStreams viewer(p.master,p.masterId,[&](const auto& peer,const Json& v){check(peer==p.workerId,"Inputs stay on selected owner");if(!capacity)return false;toOwner.push_back(v.clone());return true;},[&](const auto& peer){return peer==p.workerId?connection:0;});
    const auto opened=owner.open(p.masterId,connection,17);check(opened["state"].toString()=="assigned","Authenticated scoped open accepted");
    const auto request=opened["editor"].toString(),session=opened["editorSession"].toString();check(viewer.watch(p.workerId,request,session),"Watch exact newly minted window session");
    const auto receive=[&]{while(!toViewer.empty()){viewer.receive(p.workerId,connection,toViewer.front());toViewer.pop_front();}};
    owner.pump();receive();check(viewer.status(request)["state"].toString()=="pending" && !viewer.frame(request),"Pending consent exposes no pixels/token");
    EditorInput input;input.kind=EditorInputKind::down;input.width=440;input.height=240;input.x=20;input.y=20;input.button=1;input.sequence=1;input.frame=1;
    check(!viewer.input(request,input).ok(),"Cannot inject before target approval");
    backend.state.state="active";backend.state.token=juce::Uuid().toString().toStdString();owner.pump();receive();
    check(viewer.input(request,input).ok() && toOwner.size()==1,"Approved input uses bounded dedicated envelope");
    const auto valid=toOwner.front().clone();toOwner.clear();
    capacity=false;check(viewer.input(request,input).error==Error::editorInputQueueFull && toOwner.empty(),"Full editor queue rejects input without enqueue");capacity=true;
    auto forged=valid.clone();forged.getDynamicObject()->setProperty("session",juce::Uuid().toString());owner.receive(p.masterId,connection,forged);check(!backend.received,"Different window session rejected");
    forged=valid.clone();forged.getDynamicObject()->setProperty("token",juce::Uuid().toString());owner.receive(p.masterId,connection,forged);check(!backend.received,"Different native window token rejected");
    owner.receive(p.masterId,connection+1,valid);check(!backend.received,"Stale/future wire connection rejected");
    owner.receive(juce::Uuid().toString(),connection,valid);check(!backend.received,"Another trusted identity cannot use creator's grant");
    owner.receive(p.masterId,connection,valid);owner.receive(p.masterId,connection,valid);check(backend.received==1,"One actual native dispatch for repeated input sequence");
    ++connection;owner.pump();viewer.pump();check(backend.closed==1 && viewer.status(request)["state"].toString()=="closed","Reconnect revokes native window and viewer scope");
    owner.receive(p.masterId,connection,valid);check(backend.received==1,"Old session cannot cross a new connection");
    auto wire=std::make_shared<MasterSyncWire>(false);wire->connected(p.workerId,p.ww->capabilities());check(wire->editorSupported(p.workerId),"Explicit remote editor protocol negotiated");
    auto picture=object({{"kind","editor-frame"},{"request",request},{"part",0},{"count",1},{"data","abc"}});
    check(wire->send(p.workerId,picture),"Queue lossy image");auto close=object({{"kind","editor-close"},{"request",request}});check(wire->send(p.workerId,close),"Queue urgent window control");
    check(wire->outgoing(p.workerId)->operator[]("body")["kind"].toString()=="editor-close","Interactive control precedes images");
    check(wire->outgoing(p.workerId)->operator[]("body")["kind"].toString()=="editor-frame","Image uses idle connection capacity");
    const auto motion=[&](int kind,int sequence){return object({{"kind","editor-input"},{"request",request},{"input",object({{"kind",kind},{"sequence",sequence}})}});};
    check(wire->send(p.workerId,motion(0,1)) && wire->send(p.workerId,motion(0,2)) && wire->send(p.workerId,motion(1,3)) && wire->send(p.workerId,motion(0,4)) && wire->send(p.workerId,motion(0,5)) && wire->send(p.workerId,motion(2,6)),"Queue motion burst around a click");
    for(int expected:{2,3,5,6}){const auto packet=wire->outgoing(p.workerId);check(packet && int((*packet)["body"]["input"]["sequence"])==expected,"Coalesce only consecutive motion, preserving down/up order");}
    for(int sequence:{7,8})check(wire->receive(p.workerId,object({{"type","c38-editor"},{"body",motion(0,sequence)}})),"Receive motion burst");
    const auto coalesced=wire->drain();check(coalesced.size()==1 && int(coalesced[0].body["input"]["sequence"])==8,"Inbound motion cannot fill the control inbox with obsolete positions");
    auto old=p.ww->capabilities().clone();old["c34MasterSync"].getDynamicObject()->removeProperty("remoteEditorWire");wire->disconnected(p.workerId);wire->connected(p.workerId,old);
    check(!wire->editorSupported(p.workerId) && !wire->send(p.workerId,picture),"Old peer never silently receives new editor frames");
}

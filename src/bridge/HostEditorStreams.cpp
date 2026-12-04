#include "HostEditorStreams.h"
#include <opendaw/control/PluginProgress.h>
#include <algorithm>
#include <cmath>
#include <map>
namespace opendaw::bridge::cluster
{
namespace
{
bool uuid(const Json& value){return value.isString() && model::projectUuid(value.toString().toStdString());}
bool integer(const Json& v,int lo,int hi){return v.isInt() && int(v)>=lo && int(v)<=hi;}
bool finite(const Json& v,double lo,double hi){return (v.isDouble() || v.isInt() || v.isInt64()) && std::isfinite(double(v)) && double(v)>=lo && double(v)<=hi;}
Json statusJson(const control::EditorStatus& s)
{return object({{"state",juce::String(s.state)},{"token",juce::String(s.token)},{"error",juce::String(s.error).substring(0,512)},{"backend",juce::String(s.backend).substring(0,256)},{"name",juce::String(s.name).substring(0,256)},{"approval",juce::String(s.approval)},{"slot",id(s.slot)},{"width",s.width},{"height",s.height},{"captured",id(s.captured)},{"encoded",id(s.encoded)},{"dropped",id(s.dropped)},{"inputs",id(s.inputs)},{"inputSequence",id(s.inputSequence)},{"captureCostMs",s.captureCostMs},{"encodeCostMs",s.encodeCostMs}});}
}
struct HostEditorStreams::Impl
{
    control::CommandService& commands;juce::String node;HostResources::Sender send;HostResources::Authorizer authorized;
    struct Scope
    {
        juce::String peer,session,song;std::uint64_t connection{},generation{},sequence{};double last{},sent{};
    };
    struct Owner:Scope
    {
        juce::String state,rejection;
        control::Error rejectionReason{control::Error::none};
        std::uint64_t rejected{};
    };
    struct Viewer:Scope
    {
        Json status=object({{"state","pending"}});std::shared_ptr<const control::EditorFrame> frame;
        std::uint64_t assembling{};int next{},count{};juce::String data;double started{};Json header;
    };
    std::map<juce::String,Owner> owners;std::map<juce::String,Viewer> viewers;
    Json envelope(const Scope& s,const juce::String& request,const char* kind) const
    {return object({{"kind",kind},{"origin",node},{"request",request},{"session",s.session}});}
    bool current(const Scope& s) const
    {return authorized(s.peer)==s.connection && s.connection && commands.projectGeneration()==s.generation && juce::String(commands.clusterProject()->identity.songId)==s.song && !commands.projectLifecycleLocked();}
    Impl(control::CommandService& c,juce::String n,HostResources::Sender s,HostResources::Authorizer a):commands(c),node(std::move(n)),send(std::move(s)),authorized(std::move(a)){}
    void stop(const juce::String& request,Owner& o,const juce::String& error)
    {commands.closeRemoteEditor(request.toStdString());auto message=envelope(o,request,"editor-status");message.getDynamicObject()->setProperty("status",object({{"state","closed"},{"error",error}}));if(authorized(o.peer)==o.connection)send(o.peer,message);}
};
HostEditorStreams::HostEditorStreams(control::CommandService& c,juce::String n,HostResources::Sender s,HostResources::Authorizer a):impl_(std::make_unique<Impl>(c,std::move(n),std::move(s),std::move(a))){}
HostEditorStreams::~HostEditorStreams(){for(auto& [request,o]:impl_->owners)impl_->commands.closeRemoteEditor(request.toStdString());}
Json HostEditorStreams::open(const juce::String& peer,std::uint64_t connection,model::ObjectId slot,const juce::String& fingerprint,const juce::String& hostName)
{
    auto& s=*impl_;if(!connection || s.authorized(peer)!=connection || !slot || s.owners.size()>=4)return object({{"state","failed"},{"error","editorUnavailableOrLimit"}});
    const auto request=juce::Uuid().toString();Impl::Owner owner;owner.peer=peer;owner.connection=connection;owner.generation=s.commands.projectGeneration();owner.song=juce::String(s.commands.clusterProject()->identity.songId);owner.session=juce::Uuid().toString();owner.last=juce::Time::getMillisecondCounterHiRes();
    const auto result=s.commands.requestRemoteEditorAuthorized(slot,request.toStdString(),peer.toStdString(),fingerprint.toStdString(),
        id(connection).toString().toStdString(),{hostName.toStdString(),[&s,scope=owner]{return s.current(scope);}});
    if(!result.ok() || !s.current(owner)){s.commands.closeRemoteEditor(request.toStdString());return object({{"state","failed"},{"error",juce::String::fromUTF8(control::errorMessage(result.ok()?control::Error::staleRevision:result.error))}});}
    s.owners.emplace(request,owner);return object({{"state","assigned"},{"editor",request},{"editorSession",owner.session},{"slot",id(slot)}});
}
bool HostEditorStreams::watch(const juce::String& host,const juce::String& request,const juce::String& session)
{
    auto& s=*impl_;if(!uuid(request) || !uuid(session) || !s.authorized(host) || s.viewers.size()>=4 || s.viewers.contains(request))return false;
    Impl::Viewer viewer;viewer.peer=host;viewer.connection=s.authorized(host);viewer.session=session;viewer.generation=s.commands.projectGeneration();viewer.song=juce::String(s.commands.clusterProject()->identity.songId);viewer.last=juce::Time::getMillisecondCounterHiRes();s.viewers.emplace(request,std::move(viewer));return true;
}
Json HostEditorStreams::status(const juce::String& request) const
{
    const auto at=impl_->viewers.find(request);
    if(at==impl_->viewers.end() || !impl_->current(at->second)
        || juce::Time::getMillisecondCounterHiRes()-at->second.last>5000)
        return object({{"state","closed"},{"error","viewerClosed"}});
    return at->second.status;
}
std::shared_ptr<const control::EditorFrame> HostEditorStreams::frame(const juce::String& request) const
{return status(request)["state"].toString()=="active"?impl_->viewers.at(request).frame:nullptr;}
control::Result HostEditorStreams::input(const juce::String& request,const control::EditorInput& input)
{
    using E=control::Error;
    auto& s=*impl_;
    const auto at=s.viewers.find(request);
    if(at==s.viewers.end()) return {E::editorWindowClosed};
    auto& v=at->second;
    if(!s.current(v)) return {E::editorHostSessionMismatch};
    const auto state=status(request)["state"].toString();
    if(state=="closed") return {E::editorWindowClosed};
    if(state!="active" || !uuid(v.status["token"])) return {E::editorWindowNotAuthorized};
    auto message=s.envelope(v,request,"editor-input");auto* o=message.getDynamicObject();o->setProperty("token",v.status["token"]);
    o->setProperty("input",object({{"kind",int(input.kind)},{"sequence",id(input.sequence)},{"frame",id(input.frame)},{"width",input.width},{"height",input.height},{"x",input.x},{"y",input.y},{"button",input.button},{"key",input.key},{"modifiers",input.modifiers},{"text",juce::String::fromUTF8(input.text.data(),int(input.text.size()))},{"wheelX",input.wheelX},{"wheelY",input.wheelY}}));
    o->getProperty("input").getDynamicObject()->setProperty("clicks",input.clicks);
    if(s.send(v.peer,message)) return {};
    return {s.current(v)?E::editorInputQueueFull:E::editorHostSessionMismatch};
}
void HostEditorStreams::close(const juce::String& request)
{auto& s=*impl_;const auto at=s.viewers.find(request);if(at==s.viewers.end())return;if(s.current(at->second))s.send(at->second.peer,s.envelope(at->second,request,"editor-close"));s.viewers.erase(at);}
void HostEditorStreams::pump()
{
    auto& s=*impl_;const auto now=juce::Time::getMillisecondCounterHiRes();
    for(auto at=s.owners.begin();at!=s.owners.end();)
    {
        auto& o=at->second;const auto request=at->first;
        if(!s.current(o) || now-o.last>5000){s.stop(request,o,juce::String::fromUTF8("Verbindung/Projekt geändert oder Viewer abgelaufen"));at=s.owners.erase(at);continue;}
        const auto status=s.commands.remoteEditorStatus(request.toStdString());
        if(status.state!=o.state.toStdString() || now-o.sent>500)
        {
            auto message=s.envelope(o,request,"editor-status");
            auto details=statusJson(status);
            if(o.rejected)
            {
                details.getDynamicObject()->setProperty("rejectedInputSequence",id(o.rejected));
                details.getDynamicObject()->setProperty("inputError",o.rejection);
                details.getDynamicObject()->setProperty("inputReason",control::editorInputReason(o.rejectionReason));
            }
            message.getDynamicObject()->setProperty("status",details);
            if(s.send(o.peer,message)){o.sent=now;o.state=juce::String(status.state);}
        }
        if(status.state=="active")if(const auto frame=s.commands.remoteEditorFrame(request.toStdString());frame && frame->sequence>o.sequence)
        {
            const juce::MemoryBlock bytes(frame->jpeg.data(),frame->jpeg.size());const auto data=bytes.toBase64Encoding();constexpr int chunk=3500;const int count=(data.length()+chunk-1)/chunk;bool sent=count>0 && count<=26;
            for(int part=0;sent && part<count;++part)
            {
                auto message=s.envelope(o,request,"editor-frame");auto* m=message.getDynamicObject();m->setProperty("token",juce::String(status.token));m->setProperty("sequence",id(frame->sequence));m->setProperty("part",part);m->setProperty("count",count);m->setProperty("data",data.substring(part*chunk,(part+1)*chunk));
                m->setProperty("frame",object({{"inputSequence",id(frame->inputSequence)},{"width",frame->width},{"height",frame->height},{"logicalWidth",frame->logicalWidth},{"logicalHeight",frame->logicalHeight},{"capturedMs",frame->capturedMs},{"captureCostMs",frame->captureCostMs},{"encodeCostMs",frame->encodeCostMs}}));sent=s.send(o.peer,message);
            }
            if(sent)o.sequence=frame->sequence;
        }
        ++at;
    }
    for(auto& [request,v]:s.viewers)
    {
        if(!s.current(v) || now-v.last>5000){v.status=object({{"state","closed"},{"error",juce::String::fromUTF8("Verbindung/Projekt geändert oder Stream abgelaufen")}});v.frame.reset();continue;}
        if(now-v.sent>500 && s.send(v.peer,s.envelope(v,request,"editor-alive")))v.sent=now;
        if(v.next && now-v.started>1000){v.next=0;v.data.clear();}
    }
}
void HostEditorStreams::receive(const juce::String& peer,std::uint64_t connection,const Json& message)
{
    auto& s=*impl_;if(!connection || s.authorized(peer)!=connection || message["origin"].toString()!=peer || !uuid(message["request"]) || !uuid(message["session"]) || encode(message).getNumBytesAsUTF8()>6000)return;
    const auto request=message["request"].toString(),kind=message["kind"].toString();const auto now=juce::Time::getMillisecondCounterHiRes();
    if(kind=="editor-alive" || kind=="editor-input" || kind=="editor-close")
    {
        const auto at=s.owners.find(request);if(at==s.owners.end())return;auto& o=at->second;if(o.peer!=peer || o.connection!=connection || message["session"].toString()!=o.session || !s.current(o))return;
        o.last=now;if(kind=="editor-close"){s.stop(request,o,"Viewer geschlossen");s.owners.erase(at);return;}if(kind=="editor-alive")return;
        const auto v=message["input"];control::EditorInput input;std::uint64_t sequence{},frame{};
        if(!uuid(message["token"]) || !integer(v["kind"],0,int(control::EditorInputKind::release)) || !unsignedId(v["sequence"],sequence) || !sequence || !unsignedId(v["frame"],frame) || !integer(v["width"],1,8192) || !integer(v["height"],1,8192) || !finite(v["x"],0,8192) || !finite(v["y"],0,8192) || !integer(v["button"],0,3) || !integer(v["key"],0,255) || !integer(v["modifiers"],0,15) || !v["text"].isString() || v["text"].toString().getNumBytesAsUTF8()>128 || !finite(v["wheelX"],-10,10) || !finite(v["wheelY"],-10,10))return;
        input.kind=control::EditorInputKind(int(v["kind"]));input.sequence=sequence;input.frame=frame;input.width=int(v["width"]);input.height=int(v["height"]);input.x=double(v["x"]);input.y=double(v["y"]);input.wheelX=double(v["wheelX"]);input.wheelY=double(v["wheelY"]);input.button=int(v["button"]);input.key=int(v["key"]);input.modifiers=int(v["modifiers"]);input.text=v["text"].toString().toStdString();
        if(v.hasProperty("clicks")){if(!integer(v["clicks"],1,4))return;input.clicks=int(v["clicks"]);}
        const auto result=s.commands.remoteEditorInput(request.toStdString(),message["token"].toString().toStdString(),input);
        const auto current=s.owners.find(request);
        if(current==s.owners.end() || current->second.connection!=connection) return;
        auto& outcome=current->second;
        if(!result.ok())
        {
            outcome.rejected=input.sequence;
            outcome.rejection=juce::String::fromUTF8(control::errorMessage(result.error));
            outcome.rejectionReason=result.error;
        }
        outcome.sent=0; // Publish the exact sequence outcome at the next owner pump.
        return;
    }
    const auto at=s.viewers.find(request);if(at==s.viewers.end())return;auto& v=at->second;
    if(v.peer!=peer || v.connection!=connection || message["session"].toString()!=v.session || !s.current(v))return;
    if(kind=="editor-status")
    {
        const auto status=message["status"];const auto state=status["state"].toString();
        if(!status.isObject() || status["error"].toString().length()>512 || status["name"].toString().length()>256 || status["backend"].toString().length()>256 || (state=="active" && !uuid(status["token"])))return;
        if(state!="active" && state!="pending" && state!="denied" && state!="unsupported" && state!="closed")return;
        if(v.status["state"].toString()=="closed")return;
        v.status=status.clone();
        const auto approval=v.status["approval"].toString();
        if(approval!="once" && approval!="session" && approval!="persistent")
            v.status.getDynamicObject()->removeProperty("approval");
        const auto reason=v.status["inputReason"].toString();
        if(reason.length()>48 || !reason.containsOnly("abcdefghijklmnopqrstuvwxyz_"))
            v.status.getDynamicObject()->removeProperty("inputReason");
        if(v.status["inputError"].toString().length()>256) v.status.getDynamicObject()->removeProperty("inputError");
        v.last=now;if(state!="active")v.frame.reset();return;
    }
    if(kind!="editor-frame" || v.status["state"].toString()!="active" || message["token"]!=v.status["token"])return;
    std::uint64_t sequence{};if(!unsignedId(message["sequence"],sequence) || !sequence || sequence<=v.sequence || !integer(message["part"],0,25) || !integer(message["count"],1,26) || int(message["part"])>=int(message["count"]) || !message["data"].isString() || message["data"].toString().length()>3500)return;
    if(int(message["part"])==0){v.assembling=sequence;v.next=0;v.count=int(message["count"]);v.data.clear();v.started=now;v.header=message["frame"].clone();}
    if(v.assembling!=sequence || v.next!=int(message["part"]) || v.count!=int(message["count"]) || now-v.started>1000)return;
    v.data+=message["data"].toString();++v.next;
    if(v.next!=v.count)return;
    const auto h=v.header;juce::MemoryBlock bytes;std::uint64_t input{};
    if(v.data.length()>88000 || !bytes.fromBase64Encoding(v.data) || bytes.getSize()<4 || bytes.getSize()>maxEditorJpegBytes || !integer(h["width"],1,1200) || !integer(h["height"],1,900) || !integer(h["logicalWidth"],1,8192) || !integer(h["logicalHeight"],1,8192) || !unsignedId(h["inputSequence"],input) || !finite(h["capturedMs"],0,1e18) || !finite(h["captureCostMs"],0,1e8) || !finite(h["encodeCostMs"],0,1e8)){v.next=0;v.data.clear();return;}
    auto f=std::make_shared<control::EditorFrame>();f->sequence=sequence;f->inputSequence=input;f->width=int(h["width"]);f->height=int(h["height"]);f->logicalWidth=int(h["logicalWidth"]);f->logicalHeight=int(h["logicalHeight"]);f->capturedMs=double(h["capturedMs"]);f->captureCostMs=double(h["captureCostMs"]);f->encodeCostMs=double(h["encodeCostMs"]);const auto* p=static_cast<const std::uint8_t*>(bytes.getData());f->jpeg.assign(p,p+bytes.getSize());f->receivedMs=double(control::pluginProgressClock());v.frame=f;v.sequence=sequence;v.last=now;v.next=0;v.data.clear();
}
}

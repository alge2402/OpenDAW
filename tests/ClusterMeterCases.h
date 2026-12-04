#pragma once
#include "../src/bridge/ClusterMeters.h"
namespace
{
void hotfixMeterWireCase(Pair& p)
{
    auto rows=array(),row=array();row.append(p.workerId+":1");for(int i=0;i<6;++i)row.append(.25);row.append(false);row.append(false);rows.append(row);
    const auto link=object({{"id",juce::String(p.mt().clusterMaster.id)},{"master",p.masterId},{"worker",p.workerId},{"track",id(p.host)}});
    auto packet=object({{"version",1},{"kind","track-meters"},{"origin",p.workerId},{"link",link},{"generation",juce::Uuid().toString()},{"sequence","1"},{"request",""},{"epoch","1"},{"frame","512"},{"measuredMs",100.},{"valid",true},{"part",0},{"state",juce::String::repeatedString("a",64)},{"rows",rows}});
    check(meterEnvelope(packet),"Bounded meter schema accepts complete stereo measurements");
    auto sender=std::make_shared<MasterSyncWire>(true),receiver=std::make_shared<MasterSyncWire>(false);sender->connected(p.masterId,receiver->capabilities());receiver->connected(p.workerId,sender->capabilities());
    const auto connection=sender->connection(p.masterId);
    for(int i=0;i<1000;++i){auto v=packet.clone();v.getDynamicObject()->setProperty("frame",id(std::uint64_t(i)*512));check(sender->sendMeters(p.masterId,v,connection),"Latest telemetry replaces pending display sample");}
    auto frame=sender->outgoing(p.masterId);check(frame && (*frame)["type"].toString()=="c35-meters" && value((*frame)["body"]["frame"])==999*512,"Backpressure coalesces to one latest frame");check(!sender->outgoing(p.masterId),"No historical meter queue");
    check(receiver->receive(p.workerId,*frame) && receiver->receive(p.workerId,*frame),"Meter lane admits replacements without control backpressure");check(receiver->drainMeters().size()==1 && receiver->drain().empty(),"Meter inbox is separate from control/MIDI inbox");
    check(sender->sendMeters(p.masterId,packet,connection),"Queue optional data");check(sender->send(p.masterId,object({{"kind","qa-control"}})),"Queue existing control data");auto priority=sender->outgoing(p.masterId);check(priority && (*priority)["type"].toString()=="c34","Existing control sends before telemetry");(void)sender->outgoing(p.masterId);
    check(sender->sendMeters(p.masterId,packet,connection),"Queue expiring sample");std::this_thread::sleep_for(std::chrono::milliseconds(280));check(!sender->outgoing(p.masterId),"Stale outgoing telemetry is dropped");
    for(int i=0;i<256;++i){auto v=packet.clone();v["link"].getDynamicObject()->setProperty("id",juce::Uuid().toString());check(sender->sendMeters(p.masterId,v,connection),"Meter mailbox has fixed bounded capacity");}auto overflow=packet.clone();overflow["link"].getDynamicObject()->setProperty("id",juce::Uuid().toString());check(!sender->sendMeters(p.masterId,overflow,connection),"Optional telemetry over capacity is discarded");
    sender->disconnected(p.masterId);sender->connected(p.masterId,receiver->capabilities());check(!sender->sendMeters(p.masterId,packet,connection) && !sender->outgoing(p.masterId),"Reconnect rejects old connection and clears pending data");
    auto caps=receiver->capabilities().clone();caps["c34MasterSync"].getDynamicObject()->removeProperty("meters");sender->disconnected(p.masterId);sender->connected(p.masterId,caps);check(!sender->sendMeters(p.masterId,packet,sender->connection(p.masterId)),"Legacy performance peer never receives unnegotiated meter type");
    for(const auto key:{"valid","part","state","rows","measuredMs"}){auto v=packet.clone();v.getDynamicObject()->removeProperty(key);check(!meterEnvelope(v),"Missing meter field rejected");}
    auto extra=packet.clone();extra.getDynamicObject()->setProperty("unknown",juce::String::repeatedString("a",10000));check(!meterEnvelope(extra),"Unknown meter payload cannot bypass frame bound");
}
void hotfixMetersCase(Pair& p)
{
    // Deliberately different local IDs and real post-fader DSP, no velocity estimates.
    run(p.worker,AddTrack{TrackKind::midi,"Unrelated worker lane"});
    const auto child=p.shared(p.master,TrackKind::midi,"Meter instrument");
    p.wait([&]{return p.named(p.worker,"Meter instrument")!=0;},"Meter lane synchronized");const auto remote=p.named(p.worker,"Meter instrument");
    check(remote!=child,"Fixture uses distinct local track IDs");
    const auto clip=run(p.master,AddMidiClip{child,{},76800,"Meter sustain"});run(p.master,CreateNotes{clip,{{60,0,76800,100,1}}});
    p.wa->setPluginFactory(std::make_shared<PerformanceFactory>());
    run(p.worker,PluginTransaction{{LoadPlugin{remote,0,true,performancePlugin(true,0),"0123456789ABCDEF0123456789ABCDEF"}}});
    p.volume(p.master,child,.5);p.volume(p.master,p.host,.5);
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live).isEmpty(),"Meter Live enabled");
    p.wait([&]{return p.ws.channelState(p.bus)=="synchronized" && p.wt().clusterPlayback.mode==ClusterPlaybackMode::live;},"Meter content acknowledged");
    check(p.ma->prepare(48000),"Meter engine prepared");check(p.ma->waitForGraph(p.master.snapshot().revision),"Meter graph built");p.ma->render(nullptr,nullptr,0);
    run(p.master,Play{});std::array<float,512> left{},right{};Json last;
    p.direct=false;
    const auto exchange=[&]{p.ms.pump();p.ws.pump();p.transfer(p.mw,p.ww,p.workerId,p.masterId);
        for(int n=0;n<256;++n){auto v=p.ww->outgoing(p.masterId);if(!v)break;if((*v)["type"].toString()=="c35-meters")last=v->clone();check(p.mw->receive(p.workerId,*v),"Meter transport admits bounded optional frame");}p.ms.pump();};
    const auto advance=[&](int blocks){for(int n=0;n<blocks;++n){const auto before=p.ma->clusterStream().stats().received;p.ma->render(left.data(),right.data(),512);const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);do{exchange();std::this_thread::sleep_for(std::chrono::milliseconds(2));}while(p.ma->clusterStream().stats().received<=before && std::chrono::steady_clock::now()<end);check(p.ma->clusterStream().stats().received>before,"Meter run retains actual PCM");std::this_thread::sleep_for(std::chrono::milliseconds(11));exchange();}};
    const auto displayed=[&](ObjectId id){const auto page=p.master.mixerChannels();check(page.result.ok(),"Meter UI snapshot available");for(const auto& c:page.items)if(c.id==id)return c;throw std::runtime_error("Meter UI lane missing");};
    advance(48); // Let the unchanged 202 ms PCM buffer and 100 ms host RMS window settle.
    std::ofstream(p.root/"initial-meter-state.json")<<juce::JSON::toString(object({{"master",p.ms.status()},{"worker",p.ws.status()},{"packet",last},{"visiblePeak",displayed(child).meter.peak[0]},{"visibleRms",displayed(child).meter.rms[0]},{"streamFrame",id(p.ma->clusterStream().publishedFrame())}}),true,17);
    check(last.isObject(),"Worker emitted actual measured meter telemetry");
    check(std::abs(displayed(child).meter.peak[0]-.2f)<.01f && std::abs(displayed(child).meter.rms[0]-.2f)<1e-5,"Remote post-fader Peak and RMS reach exact mirrored lane");
    check(std::abs(displayed(p.host).meter.rms[0]-.1f)<1e-5 && std::abs(left.back()-.1f)<1e-5,"Host meter and PCM retain exactly one bus gain");
    engine::MixerChannelState raw;for(std::size_t i=0;i<p.ma->mixerChannelCount();++i)if(p.ma->mixerChannel(i,raw) && raw.id==child)check(raw.meter.peak[0]==0,"clusterExternal still excludes all local DSP and measurement");
    const auto controlChange=[&](const MixerTransaction& command){p.direct=true;run(p.master,command);p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Meter automation confirmed");check(p.ma->waitForGraph(p.master.snapshot().revision),"Meter automation graph built");p.ma->render(nullptr,nullptr,0);p.direct=false;advance(24);};
    controlChange({{SetAutomationMode{child,AutomationMode::read},AddAutomationPoint{child,AutomationTarget::volume,0,.25}}});
    check(std::abs(displayed(child).meter.rms[0]-.1f)<1e-5 && std::abs(left.back()-.05f)<1e-5,"Remote RMS and PCM follow volume Read automation once");
    const auto beforeMute=displayed(child).meter.peak[0];controlChange({{AddAutomationPoint{child,AutomationTarget::mute,0,1}}});
    check(displayed(child).meter.rms[0]==0 && displayed(child).meter.peak[0]<beforeMute,"Worker Peak decays and RMS clears during automated mute");
    controlChange({{SetAutomationLane{child,AutomationTarget::volume,false,true},SetAutomationLane{child,AutomationTarget::mute,false,true}}});
    check(std::abs(displayed(child).meter.rms[0]-.2f)<1e-5 && !displayed(child).mute && std::abs(displayed(child).volume-.5)<1e-5,"Remote display leaves confirmed manual controls untouched when automation is disabled");
    const auto original=last.clone();const auto inject=[&](Json frame){check(p.mw->receive(p.workerId,frame),"Optional malformed meters never fail connection");p.ms.pump();};
    const auto current=displayed(child).meter.rms[0];
    for(int field=1;field<=6;++field)for(const double bad:{-1.,65.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
    {auto v=original.clone();v["body"]["rows"].getArray()->getReference(0).getArray()->getReference(field)=bad;inject(v);check(displayed(child).meter.rms[0]==current,"Invalid numerical meter input rejected");}
    for(const auto key:{"origin","generation","state"}){auto v=original.clone();v["body"].getDynamicObject()->setProperty(key,juce::String::repeatedString("a",juce::String(key)=="state"?64:32));inject(v);check(displayed(child).meter.rms[0]==current,"Foreign origin/generation/configuration cannot overwrite meter");}
    {auto v=original.clone();v["body"].getDynamicObject()->setProperty("frame",id(0));v["body"]["rows"].getArray()->getReference(0).getArray()->getReference(3)=.7;inject(v);check(displayed(child).meter.rms[0]==current,"Replayed or reordered frame cannot replace latest meter");}
    {auto v=original.clone();v["body"]["rows"].getArray()->getReference(0).getArray()->getReference(0)=p.workerId+":99999";inject(v);check(displayed(child).meter.rms[0]==current,"Unmapped worker object cannot affect another lane");}
    std::this_thread::sleep_for(std::chrono::milliseconds(280));check(displayed(child).meter.peak[0]==0 && displayed(child).meter.rms[0]==0,"Expiry clears both Peak and RMS with stopped callback and pump");
    advance(4);check(displayed(child).meter.rms[0]>.1f,"Fresh telemetry recovers after expiry");
    p.mw->disconnected(p.workerId);check(displayed(child).meter.rms[0]==0,"Disconnect clears immediately before next pump");
    p.ww->disconnected(p.masterId);p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());p.direct=true;
    p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Reconnect keeps accepted identity");p.direct=false;
    advance(24);check(displayed(child).meter.rms[0]>.1f,"Reconnect resumes real lane meters");
    run(p.master,Stop{});p.ma->render(left.data(),right.data(),1);check(displayed(child).meter.rms[0]==0,"Stop clears immediately");
    advance(4);check(p.ma->sendLiveMidi(child,0x90,64,100,1),"Stopped remote MIDI input accepted");advance(48);
    check(std::abs(displayed(child).meter.rms[0]-.2f)<1e-5 && std::abs(left.back()-.1f)<1e-5,"Fresh measured live MIDI remains visible with transport stopped");
    check(p.ma->sendLiveMidi(child,0x80,64,0,1),"Stopped remote MIDI note-off accepted");advance(24);
    check(displayed(child).meter.rms[0]==0 && std::abs(left.back())<1e-7,"Stopped note-off clears actual remote RMS and PCM");
    run(p.master,Seek{0});run(p.master,Play{});p.ma->render(left.data(),right.data(),1);check(displayed(child).meter.rms[0]==0,"Seek invalidates previous stream epoch");
    advance(24);check(displayed(child).meter.rms[0]>.1f,"Seek obtains fresh measurements");
    run(p.master,SetLoopRegion{0,64});run(p.master,SetLoopEnabled{true});p.direct=true;
    p.wait([&]{return p.ws.channelState(p.bus)=="synchronized";},"Loop configuration confirmed");check(p.ma->waitForGraph(p.master.snapshot().revision),"Loop graph ready");p.ma->render(nullptr,nullptr,0);p.direct=false;
    const auto loopEpoch=p.ma->clusterStream().stats().epoch,loopWraps=p.ma->transportDiscontinuity(),loopFrame=p.ma->clusterStream().publishedFrame();advance(16);
    check(p.ma->transportDiscontinuity()>loopWraps && p.ma->clusterStream().stats().epoch==loopEpoch && p.ma->clusterStream().publishedFrame()>loopFrame,"Natural loop advances musical discontinuity while retaining the aligned PCM timeline");
    const auto loopMeter=displayed(child).meter;check(std::isfinite(loopMeter.rms[0]),"Loop meters remain finite on the continuous PCM epoch");
    p.direct=true;run(p.master,Stop{});p.ma->render(left.data(),right.data(),1);
    for(const auto mode:{ClusterPlaybackMode::render,ClusterPlaybackMode::disabled,ClusterPlaybackMode::live})
    {check(p.ms.setPlayback(p.host,mode).isEmpty(),"Meter mode transition accepted");p.wait([&]{return p.wt().clusterPlayback.mode==mode;},"Meter mode confirmed");check(p.ma->waitForGraph(p.master.snapshot().revision),"Meter mode graph built");p.ma->render(nullptr,nullptr,0);check(displayed(child).meter.rms[0]==0,"No old meter in Render/Off/Live while stopped");}
    run(p.master,DeleteTrack{child});p.wait([&]{return !p.named(p.worker,"Meter instrument");},"Meter lane deletion synchronized");
    const auto replacement=p.shared(p.master,TrackKind::midi,"Replacement meter lane");p.wait([&]{return p.named(p.worker,"Replacement meter lane")!=0;},"New MIDI lane synchronized");check(p.ma->waitForGraph(p.master.snapshot().revision),"New lane graph built");p.ma->render(left.data(),right.data(),1);check(displayed(replacement).meter.rms[0]==0,"New lane never inherits deleted meter");
    const auto report=object({{"passed",true},{"wire",p.ws.status()["meterTelemetry"]},{"lastActualFrame",original}});std::ofstream(p.root/"meter-evidence.json")<<juce::JSON::toString(report,true,17);
    run(p.master,NewProject{});p.cycle();check(p.master.snapshot().trackCount==0 && p.ms.status()["channels"].size()==0,"Project boundary clears all remote meter owners");inject(original);check(p.master.snapshot().trackCount==0,"Delayed meter cannot restore old project tracks");
}
}

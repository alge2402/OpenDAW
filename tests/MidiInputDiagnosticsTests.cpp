#include <opendaw/control/MidiInputDiagnostics.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>
#include <thread>

thread_local bool measuring=false;
std::atomic<unsigned> allocations{},frees{};
void* operator new(std::size_t n){if(measuring)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(measuring && p)++frees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw::control;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void send(MidiInputDiagnostics& d,std::initializer_list<std::uint8_t> bytes,MidiDiagnosticRoute route=MidiDiagnosticRoute::forwarded)
{d.observe({bytes.begin(),bytes.size()},12.5,route,d.generation());}
void messages()
{
    MidiInputDiagnostics d;send(d,{0x90,60,100});check(d.snapshot()->received==0,"disabled observer");d.setEnabled(true);
    send(d,{0x92,60,100});send(d,{0x82,60,32});send(d,{0x92,60,0});send(d,{0xb2,1,77});send(d,{0xb2,64,127});send(d,{0xb2,64,0});
    send(d,{0xe2,0,0});send(d,{0xe2,0,64});send(d,{0xe2,127,127});send(d,{0xd2,59});send(d,{0xa2,61,23});send(d,{0xc2,17});d.poll();
    const auto s=d.snapshot();check(s->events.size()==12 && s->received==12 && s->forwarded==12,"all channel events observed");
    const auto& e=s->events;check(e[0].kind==MidiDiagnosticKind::noteOn && e[0].number==60 && e[0].value==100 && e[0].channel==3,"note identity");
    check(e[1].kind==MidiDiagnosticKind::noteOff && e[1].value==32 && e[2].kind==MidiDiagnosticKind::noteOff,"release and velocity-zero off");
    check(e[3].kind==MidiDiagnosticKind::cc && e[3].number==1 && e[3].value==77,"CC value");
    check(e[4].number==64 && e[4].value==127 && e[5].value==0,"sustain edges");
    check(e[6].value==0 && e[7].value==8192 && e[8].value==16383,"14-bit bend with centre");
    check(e[9].kind==MidiDiagnosticKind::channelPressure && e[9].value==59 && e[10].kind==MidiDiagnosticKind::polyPressure && e[10].number==61,"pressure types");
    check(e[11].kind==MidiDiagnosticKind::programChange && e[11].value==17,"program value");
    for(std::size_t i=0;i<e.size();++i){check(e[i].sequence==i+1 && e[i].inputTimestamp==12.5,"arrival order not re-sorted");if(i)check(e[i].arrivalUs>=e[i-1].arrivalUs,"monotonic callback timestamp");}
}
void bounds()
{
    MidiInputDiagnostics d;d.setEnabled(true);std::array<std::uint8_t,8192> payload{};payload.fill(0x7f);payload[0]=0xf0;payload.back()=0xf7;
    d.observe(payload,-1,MidiDiagnosticRoute::unsupported,d.generation());send(d,{0xf8},MidiDiagnosticRoute::unsupported);send(d,{0x90,60});send(d,{0x90,60,255});send(d,{});d.poll();
    const auto s=d.snapshot();const auto& e=s->events;check(e[0].kind==MidiDiagnosticKind::sysEx && e[0].messageBytes==8192 && e[0].value==0 && e[0].number==0 && e[0].channel==0 && e[0].inputTimestamp==0,"SysEx length only, sanitized timestamp");
    check(e[1].kind==MidiDiagnosticKind::system && e[2].kind==MidiDiagnosticKind::invalid && e[3].kind==MidiDiagnosticKind::invalid && e[4].kind==MidiDiagnosticKind::invalid,"system and malformed packets");
    check(sizeof(MidiDiagnosticEvent)<96,"fixed POD, no variable payload storage");
}
void overflow()
{
    MidiInputDiagnostics d;d.setEnabled(true);for(unsigned i=0;i<1000;++i)send(d,{0xb0,1,77});d.poll();auto s=d.snapshot();
    check(s->received==1000 && s->queueOverflows==1000-d.queueCapacity && s->events.size()==d.historyCapacity,"bounded queue and history, observable losses");
    check(s->events.back().sequence==512 && s->events.front().sequence==385,"accepted events preserve FIFO");
    send(d,{0x90,60,100});d.poll();check(d.snapshot()->events.back().sequence==1001 && d.snapshot()->queueOverflows==488,"overflow recovers without panic/reset");
    check(s->events.back().sequence==512,"published snapshot remains immutable");
}
void epochs()
{
    MidiInputDiagnostics d;d.configure("first","id1",true,false);d.setEnabled(true);send(d,{0x90,60,100});
    d.configure("second","id2",false,true);auto s=d.snapshot();check(s->events.empty() && s->staleEvents==1 && s->deviceName=="second" && !s->connected && s->diagnosticOnly,"device switch drops old epoch events");
    send(d,{0xb0,11,64},MidiDiagnosticRoute::diagnosticOnly);d.poll();check(d.snapshot()->events.size()==1 && d.snapshot()->events[0].route==MidiDiagnosticRoute::diagnosticOnly,"role retained");
    d.clear();check(d.snapshot()->events.empty() && d.snapshot()->received==2,"clear preserves lifetime counts");d.setEnabled(false);send(d,{0x90,60,100});d.poll();check(d.snapshot()->received==2 && !d.snapshot()->enabled,"disable stops observation");
}
void concurrent()
{
    MidiInputDiagnostics d;d.setEnabled(true);const std::array<std::uint8_t,3> bytes{0xb0,1,80};std::atomic<int> done{};
    const auto produce=[&]{for(unsigned i=0;i<40000;++i)d.observe(bytes,0,MidiDiagnosticRoute::rejected,d.generation());++done;};
    std::jthread first(produce),second(produce);std::uint64_t last{};
    while(done.load()!=2){d.poll();const auto s=d.snapshot();check(s->events.size()<=d.historyCapacity,"bounded concurrent snapshot");if(!s->events.empty()){check(s->events.back().sequence>=last,"snapshots never regress");last=s->events.back().sequence;}}
    first.join();second.join();d.poll();const auto s=d.snapshot();check(s->received==80000 && s->rejected==80000,"all concurrent callbacks counted even if dropped");
    for(std::size_t i=1;i<s->events.size();++i)check(s->events[i].sequence>s->events[i-1].sequence,"serialized accepted producer order");
}
void realtime()
{
    MidiInputDiagnostics d;d.setEnabled(true);const std::array<std::uint8_t,3> bytes{0xe0,0,64};const auto start=std::chrono::steady_clock::now();
    measuring=true;for(unsigned i=0;i<200000;++i)d.observe(bytes,0,MidiDiagnosticRoute::forwarded,d.generation());measuring=false;
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    check(allocations==0 && frees==0,"observer callback allocates/frees nothing including overflow");d.poll();check(d.snapshot()->received==200000,"flood completes");
    std::cout<<"200000 observer callbacks: "<<elapsed<<" ms; allocations="<<allocations<<" frees="<<frees<<'\n';
}
}
int main(int argc,char** argv)
{
    try{const std::string mode=argc>1?argv[1]:"";if(mode=="messages")messages();else if(mode=="bounds")bounds();else if(mode=="overflow")overflow();else if(mode=="epochs")epochs();else if(mode=="concurrent")concurrent();else if(mode=="realtime")realtime();else throw std::runtime_error("Unknown group");std::cout<<"PASS MIDI diagnostics "<<mode<<'\n';return 0;}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}

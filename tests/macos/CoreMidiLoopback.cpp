#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace
{
struct Received
{
    std::array<UInt8,256> bytes{};
    std::atomic<unsigned> size{};
    std::atomic<bool> overflow{};
};
void receive(const MIDIPacketList* packets,void* context,void*)
{
    auto& result=*static_cast<Received*>(context);
    auto size=result.size.load(std::memory_order_relaxed);
    auto* packet=&packets->packet[0];
    for(UInt32 i=0;i<packets->numPackets;++i,packet=MIDIPacketNext(packet))
    {
        if(packet->length>result.bytes.size()-size){result.overflow.store(true);return;}
        std::memcpy(result.bytes.data()+size,packet->data,packet->length);size+=packet->length;
    }
    result.size.store(size,std::memory_order_release);
}
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void status(OSStatus result,const char* operation)
{
    if(result!=noErr){std::fprintf(stderr,"%s OSStatus=%d\n",operation,static_cast<int>(result));throw std::runtime_error(operation);}
}
struct Midi
{
    MIDIClientRef client{};MIDIPortRef input{};MIDIEndpointRef source{};bool connected{};
    bool close() noexcept
    {
        bool okay=true;
        if(connected){okay&=MIDIPortDisconnectSource(input,source)==noErr;connected=false;}
        if(input){okay&=MIDIPortDispose(input)==noErr;input=0;}
        if(source){okay&=MIDIEndpointDispose(source)==noErr;source=0;}
        if(client){okay&=MIDIClientDispose(client)==noErr;client=0;}
        return okay;
    }
    ~Midi(){close();}
};
}
int main()
{
    try
    {
        Received result;Midi midi; // Dispose the callback owner before its context.
        status(MIDIClientCreate(CFSTR("OpenDAW native MIDI QA"),nullptr,nullptr,&midi.client),"MIDIClientCreate");
        status(MIDIInputPortCreate(midi.client,CFSTR("OpenDAW QA input"),receive,&result,&midi.input),"MIDIInputPortCreate");
        status(MIDISourceCreate(midi.client,CFSTR("OpenDAW QA transient source"),&midi.source),"MIDISourceCreate");
        status(MIDIPortConnectSource(midi.input,midi.source,nullptr),"MIDIPortConnectSource");midi.connected=true;
        // Note/velocity, sustain, modulation, bend, program, bank MSB/LSB and release.
        const UInt8 expected[]{0x90,60,100,0xb0,64,127,0xb0,1,42,0xe0,0,96,
                               0xc0,10,0xb0,0,1,0xb0,32,2,0x80,60,0,0xb0,64,0};
        alignas(MIDIPacketList) std::array<UInt8,1024> storage{};
        auto* packets=reinterpret_cast<MIDIPacketList*>(storage.data());
        auto* packet=MIDIPacketListInit(packets);
        require(MIDIPacketListAdd(packets,storage.size(),packet,mach_absolute_time(),
                                 sizeof expected,expected)!=nullptr,"Build bounded MIDI packet");
        status(MIDIReceived(midi.source,packets),"MIDIReceived");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(result.size.load(std::memory_order_acquire)<sizeof expected
              && !result.overflow.load() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        require(!result.overflow.load() && result.size.load(std::memory_order_acquire)==sizeof expected,
                "CoreMIDI callback did not receive the complete bounded payload");
        require(std::memcmp(result.bytes.data(),expected,sizeof expected)==0,"CoreMIDI changed message bytes");
        require(midi.close(),"Dispose transient CoreMIDI endpoints and client");
        std::printf("PASS native CoreMIDI loopback: %zu bytes; note-on/off, velocity, CC64, CC1, pitch bend, program, bank MSB/LSB; transient ports disposed; no hardware claim\n",sizeof expected);
        return 0;
    }
    catch(const std::exception& error){std::fprintf(stderr,"FAIL CoreMIDI: %s\n",error.what());return 1;}
}

#include <opendaw/midi/MidiFile.h>
#include <opendaw/instruments/SoundFont.h>
#include <algorithm>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <tuple>

namespace opendaw::midi
{
namespace
{
std::string textBytes(const std::vector<std::uint8_t>& bytes)
{
    std::string out;
    constexpr char hex[]="0123456789ABCDEF";
    for(std::size_t i=0;i<bytes.size();)
    {
        const auto c=bytes[i];
        if(c>=32 && c<127){out+=char(c);++i;continue;}
        const auto count=c>=0xc2 && c<=0xdf?2:c>=0xe0 && c<=0xef?3:c>=0xf0 && c<=0xf4?4:0;
        if(count && i+count<=bytes.size())
        {
            std::string part(bytes.begin()+i,bytes.begin()+i+count);
            if(model::validName(part)){out+=part;i+=count;continue;}
        }
        out+="\\x";out+=hex[c>>4];out+=hex[c&15];++i;
    }
    return out.empty()?"(leer)":out;
}
const char* typeName(int type)
{
    switch(type){case 1:return "Text";case 2:return "Copyright";case 3:return "Trackname";case 4:return "Instrumentname";
        case 5:return "Lyrics";case 6:return "Marker";case 7:return "Cue";case 8:return "Programmname";case 9:return "Gerätename";default:return "Meta";}
}
std::string position(const model::ProjectState& p,model::Tick tick)
{const auto v=model::mappedPosition(p,tick);return std::to_string(v.bar)+":"+std::to_string(v.beat)+":"+std::to_string(v.tick);}
}
std::string channelProgramName(const model::MidiClip& clip,int channel)
{
    if(channel<1 || channel>16)return "MIDI";
    const auto prefix="Kanal "+std::to_string(channel)+" – ";
    int msb=0,lsb=0;model::Tick firstProgram=model::maxTimelineTicks,firstNote=model::maxTimelineTicks;
    std::set<std::tuple<int,int,int>> sounds;
    for(const auto& n:clip.notes)if(n.channel==channel)firstNote=std::min(firstNote,n.startTick);
    for(const auto& e:clip.events)if(e.channel==channel)
    {
        if(e.kind==model::MidiEventKind::rawChannel && e.number==0x90 && e.payload.size()==2 && e.payload[1])firstNote=std::min(firstNote,e.tick);
        if(e.kind==model::MidiEventKind::cc && e.number==0)msb=e.value;
        if(e.kind==model::MidiEventKind::cc && e.number==32)lsb=e.value;
        if(e.kind==model::MidiEventKind::programChange){sounds.emplace(msb,lsb,e.value);firstProgram=std::min(firstProgram,e.tick);}
    }
    if(sounds.size()>1 || (!sounds.empty() && firstProgram>firstNote))return prefix+(channel==10?"Drums / Programmwechsel":"Programmwechsel (keine feste Klangzuordnung)");
    if(channel==10)return prefix+"Drums";
    if(sounds.empty())return prefix+"MIDI (Programm nicht vorhanden)";
    const auto [bankMsb,bankLsb,program]=*sounds.begin();
    if(bankMsb || bankLsb)return prefix+"Programm "+std::to_string(program+1)+" (Bank "+std::to_string(bankMsb)+"/"+std::to_string(bankLsb)+", nicht GM)";
    return prefix+instruments::gmName(program);
}

std::string songInformation(const model::ProjectState& p)
{
    std::ostringstream out;out<<std::fixed<<std::setprecision(3);
    out<<"MIDI-Song-Informationen\n\nAktuelle Projekt-Zeitbasis (für Wiedergabe, Seek und Timecode):\n";
    out<<"Auflösung: "<<model::ticksPerQuarter<<" Ticks/Viertelnote; Timecode "<<p.timecodeFps<<" fps NDF\n";
    out<<"Basistempo: "<<p.tempoBpm<<" BPM; Basis-Taktart: "<<p.timeSignature.numerator<<'/'<<p.timeSignature.denominator<<"\n";
    out<<"Aktive Tempo-Map: "<<p.tempoMap.size()<<" Punkte\n";
    for(const auto& v:p.tempoMap)out<<"  Projekttick "<<v.tick<<" ("<<position(p,v.tick)<<"): "<<60000000.0/v.microseconds<<" BPM; "<<v.microseconds<<" µs/Viertelnote\n";
    out<<"Aktive Taktart-Map: "<<p.meterMap.size()<<" Punkte\n";
    for(const auto& v:p.meterMap)out<<"  Projekttick "<<v.tick<<": "<<v.meter.numerator<<'/'<<v.meter.denominator<<"\n";
    if(p.midiImports.empty())out<<"\nKeine gespeicherten MIDI-Herkunftsinformationen vorhanden. Ältere Projekte enthalten diese Angaben nicht.\n";
    for(std::size_t i=0;i<p.midiImports.size();++i)
    {
        const auto& info=p.midiImports[i];out<<"\n===== Import "<<i+1<<" =====\nOriginaldateiname: "<<info.filename<<"\nSMF-Format: "<<info.format<<"\nUrsprüngliche Tracks: "<<info.sourceTracks
            <<"\nErzeugte OpenDAW-Spuren beim Import: "<<info.tracks.size()<<"\nOriginal-PPQ: "<<info.ppq<<"\nMIDI-Kanäle (1–16): ";
        bool channel=false;for(int c=1;c<=16;++c)if(info.channelMask&(1u<<(c-1))){out<<(channel?", ":"")<<c;channel=true;}if(!channel)out<<"nicht vorhanden";
        out<<"\nImport-Offset (Projektticks): "<<info.offset<<"\nImportentscheidung: "<<(info.mapsImported?"Tempo/Taktart übernommen; Projekt-Maps können später bearbeitet worden sein.":"Projekttempo behalten; Original-Maps wurden NICHT aktiviert.")<<"\n";
        out<<"Original-Metadaten (historisch, keine zweite aktive Tempo-Map):\n";
        std::size_t tempos=0,meters=0,names=0,texts=0;
        for(const auto& e:info.events)
        {
            out<<"  SMF-Track "<<e.track<<", Originaltick "<<e.tick<<": ";
            if(e.type==0x51){++tempos;const auto us=(std::uint32_t(e.payload[0])<<16)|(e.payload[1]<<8)|e.payload[2];out<<"Tempo "<<60000000.0/us<<" BPM ("<<us<<" µs/Viertelnote)";}
            else if(e.type==0x58){++meters;out<<"Taktart "<<int(e.payload[0])<<" / 2^"<<int(e.payload[1])<<"; clocks="<<int(e.payload[2])<<", bb="<<int(e.payload[3]);}
            else {if(e.type==3)++names;else ++texts;out<<typeName(e.type)<<": "<<textBytes(e.payload);}
            out<<'\n';
        }
        out<<"Tempoereignisse: "<<tempos<<"\nExplizite Taktartinformationen: "<<(meters?std::to_string(meters):"nicht vorhanden (MIDI-Vorgabe 4/4 beim Übernehmen)")
           <<"\nExplizite Tracknamen: "<<(names?std::to_string(names):"nicht vorhanden")<<"\nWeitere Text-/Marker-/Cue-Ereignisse: "<<texts<<"\n";
        out<<"Zugehörige aktuelle Spurnamen (manuelle Änderungen bleiben erhalten):\n";
        for(auto id:info.tracks)
        {
            const auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& track){return track.id==id;});
            if(t==p.tracks.end()){out<<"  Spur-ID "<<id<<": nicht mehr im Projekt\n";continue;}
            out<<"  "<<t->name<<"\n";
            for(const auto& clip:t->clips)
            {
                int msb[17]{},lsb[17]{};
                for(const auto& e:clip.events)if(e.channel>=1 && e.channel<=16)
                {
                    if(e.kind==model::MidiEventKind::cc && e.number==0)msb[e.channel]=e.value;
                    if(e.kind==model::MidiEventKind::cc && e.number==32)lsb[e.channel]=e.value;
                    if(e.kind==model::MidiEventKind::programChange)out<<"    Kanal "<<e.channel<<", Cliptick "<<e.tick<<", Bank MSB/LSB "<<msb[e.channel]<<'/'<<lsb[e.channel]
                        <<", Programmindex "<<e.value<<" (Anzeige "<<e.value+1<<")\n";
                }
            }
        }
    }
    out<<"\nGM-Namen beschreiben Programme für Bank 0/0. Konkrete Instrumentzuweisungen stehen an den Spuren; automatische SoundFont-Zuweisungen im Importbericht. Kanal 10: Drums.\nVST3-Plugins werden nicht automatisch geladen.\n"
       <<"Nicht als gültiges UTF-8 darstellbare Bytes/Steuerzeichen erscheinen als \\xHH; Originalbytes bleiben erhalten.\n";
    return out.str();
}
}

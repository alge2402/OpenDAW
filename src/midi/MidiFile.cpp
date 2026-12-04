#include <opendaw/midi/MidiFile.h>
#include <opendaw/model/MidiPitch.h>
#include <opendaw/model/PatternPlayback.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <deque>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>
#include <tuple>
#include <limits>
#include <chrono>
#include <cmath>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::midi
{
using namespace model;
namespace
{
struct Failure {FileError error;const char* message;};
[[noreturn]] void fail(FileError error,const char* text){throw Failure{error,text};}
void warn(FileReport& r,const std::string& text){if(r.warnings.size()<32 && std::find(r.warnings.begin(),r.warnings.end(),text)==r.warnings.end())r.warnings.push_back(text);}
struct Reader
{
    std::span<const std::uint8_t> bytes;std::size_t at{};
    std::uint8_t byte(){if(at>=bytes.size())fail(FileError::invalid,"Abgeschnittenes MIDI-Ereignis");return bytes[at++];}
    std::uint32_t be(unsigned n){std::uint32_t value=0;while(n--)value=(value<<8)|byte();return value;}
    std::uint32_t vlq(){std::uint32_t value=0;for(int i=0;i<4;++i){const auto b=byte();value=(value<<7)|(b&127);if(!(b&128))return value;}fail(FileError::invalid,"MIDI-VLQ länger als vier Bytes");}
    std::span<const std::uint8_t> take(std::size_t n){if(n>bytes.size()-at)fail(FileError::invalid,"MIDI-Chunk/Payload abgeschnitten");auto result=bytes.subspan(at,n);at+=n;return result;}
    bool tag(const char* s){const auto v=take(4);return std::equal(v.begin(),v.end(),s);}
};
Tick scale(std::uint64_t value,unsigned from,unsigned to,FileReport& report)
{
    if(value>(std::numeric_limits<std::uint64_t>::max()-from/2)/to)fail(FileError::limit,"MIDI-Zeitüberlauf");
    const auto product=value*to;if(product%from)++report.roundedPositions;
    const auto result=(product+from/2)/from;
    if(result>static_cast<std::uint64_t>(maxTimelineTicks)*32767/960+32767)fail(FileError::limit,"MIDI-Timeline zu lang");
    return static_cast<Tick>(result);
}
struct Wire {Tick tick{};std::uint32_t order{};int priority{};std::size_t serial{};std::vector<std::uint8_t> bytes;};
void put(std::vector<std::uint8_t>& out,std::uint32_t n,unsigned bytes){for(unsigned i=bytes;i-->0;)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void vlq(std::vector<std::uint8_t>& out,std::uint64_t n)
{
    if(n>0x0fffffff)fail(FileError::limit,"SMF-Delta größer als vierbyte-VLQ (Export abbrechen statt Ereignisse erfinden)");
    std::array<std::uint8_t,4> bytes{};int count=0;bytes[count++]=static_cast<std::uint8_t>(n&127);
    while((n>>=7)!=0)bytes[count++]=static_cast<std::uint8_t>((n&127)|128);
    while(count)out.push_back(bytes[--count]);
}
std::vector<std::uint8_t> meta(int type,std::span<const std::uint8_t> data)
{std::vector<std::uint8_t> out{0xff,static_cast<std::uint8_t>(type)};vlq(out,data.size());out.insert(out.end(),data.begin(),data.end());return out;}
void add(std::vector<Wire>& out,Tick tick,std::uint32_t order,int priority,std::vector<std::uint8_t> bytes)
{out.push_back({tick,order,priority,out.size(),std::move(bytes)});}
void atomicWrite(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes)
{
    if(path.empty() || path.filename().empty())fail(FileError::io,"MIDI-Zielpfad fehlt");
    struct Stage {std::filesystem::path dir,file;~Stage(){std::error_code e;if(!file.empty())std::filesystem::remove(file,e);if(!dir.empty())std::filesystem::remove(dir,e);}} stage;
    static std::atomic<std::uint64_t> sequence{};
    for(int n=0;n<16 && stage.dir.empty();++n)
    {
        auto dir=path;dir+=".midi-saving-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence.fetch_add(1));
        std::error_code e;if(std::filesystem::create_directory(dir,e))stage.dir=std::move(dir);else if(e)fail(FileError::io,"MIDI-Zieldatei nicht anlegbar");
    }
    if(stage.dir.empty())fail(FileError::io,"MIDI-Staging nicht anlegbar");stage.file=stage.dir/"song.mid";
    std::ofstream file(stage.file,std::ios::binary);if(!file)fail(FileError::io,"MIDI-Staging nicht schreibbar");
    for(std::size_t at=0;at<bytes.size();at+=65536)file.write(reinterpret_cast<const char*>(bytes.data()+at),static_cast<std::streamsize>(std::min(std::size_t{65536},bytes.size()-at)));
    file.flush();file.close();if(!file)fail(FileError::io,"MIDI-Datei nicht vollständig geschrieben");
#ifdef _WIN32
    if(!MoveFileExW(stage.file.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))fail(FileError::io,"MIDI-Zieldatei nicht ersetzbar");
#else
    std::error_code e;std::filesystem::rename(stage.file,path,e);if(e)fail(FileError::io,"MIDI-Zieldatei nicht ersetzbar");
#endif
}
}
ImportResult readSmf(const std::filesystem::path& path,TrackLayout layout)
{
    ImportResult result;auto& report=result.report;auto& project=result.project;
    try
    {
        std::error_code ec;const auto size=std::filesystem::file_size(path,ec);if(ec)fail(FileError::io,"MIDI-Datei nicht lesbar");
        if(size>maxSmfBytes)fail(FileError::limit,"MIDI-Datei größer als 16 MiB");
        std::vector<std::uint8_t> data(static_cast<std::size_t>(size));std::ifstream file(path,std::ios::binary);
        for(std::size_t at=0;at<data.size();at+=65536)if(!file.read(reinterpret_cast<char*>(data.data()+at),static_cast<std::streamsize>(std::min(std::size_t{65536},data.size()-at))))fail(FileError::io,"MIDI-Datei abgeschnitten");
        Reader reader{data};if(!reader.tag("MThd"))fail(FileError::invalid,"SMF-MThd fehlt");
        if(reader.be(4)!=6)fail(FileError::unsupported,"SMF-Headererweiterung wird nicht verlustbehaftet importiert");
        report.format=reader.be(2);const auto tracks=reader.be(2),division=reader.be(2);report.ppq=division;
        if(report.format>1)fail(FileError::unsupported,"Nur SMF Typ 0 und 1 werden unterstützt");
        if((division&0x8000) || !division)fail(FileError::unsupported,"SMPTE-Division/PPQ 0 nicht unterstützt; PPQ erforderlich");
        if(!tracks || tracks>maxTracks || (report.format==0 && tracks!=1))fail(FileError::limit,"SMF-Spuranzahl ungültig oder größer als 256");
        MidiImportInfo sourceInfo;sourceInfo.format=report.format;sourceInfo.sourceTracks=tracks;sourceInfo.ppq=division;
        const auto filename=path.filename().u8string();sourceInfo.filename.assign(reinterpret_cast<const char*>(filename.data()),filename.size());
        std::vector<bool> sourceNames;std::size_t metadataBytes=sourceInfo.filename.size();
        auto name=path.stem().u8string();project.name.assign(reinterpret_cast<const char*>(name.data()),name.size());if(!validName(project.name))project.name="MIDI Import";
        std::map<Tick,std::uint32_t> tempos;std::map<Tick,ProjectState::MeterPoint> meters;
        std::size_t totalEvents=0,totalNotes=0,totalBytes=0;
        for(unsigned trackNumber=0;trackNumber<tracks;++trackNumber)
        {
            if(!reader.tag("MTrk"))fail(FileError::unsupported,"Unbekannter SMF-Chunk; kein stilles Verwerfen");
            const auto length=reader.be(4);Reader tr{reader.take(length)};
            Track track;track.id=project.nextId++;track.kind=TrackKind::midi;track.name="MIDI "+std::to_string(trackNumber+1);bool hadName=false;
            MidiClip clip;clip.id=project.nextId++;std::vector<MidiEvent> raw;
            std::array<std::deque<std::size_t>,16*128> pending;
            std::vector<bool> consumed;std::uint8_t running=0;std::uint64_t sourceTick=0;Tick end=0;bool ended=false;
            std::uint32_t order=0;std::size_t trackBytes=0;
            while(tr.at<tr.bytes.size())
            {
                if(++order>2*maxSongNotes+maxSongMidiEvents+maxMapPoints*2)fail(FileError::limit,"Zu viele SMF-Ereignisse");
                sourceTick+=tr.vlq();const auto tick=scale(sourceTick,division,960,report);if(tick>maxTimelineTicks)fail(FileError::limit,"MIDI-Timeline zu lang");end=std::max(end,tick);
                auto status=tr.byte();bool firstData=status<128;
                if(firstData){if(running<0x80 || running>=0xf0)fail(FileError::invalid,"Ungültiger Running Status");--tr.at;status=running;}
                MidiEvent event;event.id=project.nextId++;event.tick=tick;event.order=order;
                if(status==0xff || status==0xf0 || status==0xf7)
                {
                    running=0;event.channel=0;event.kind=status==0xff?MidiEventKind::meta:MidiEventKind::sysEx;
                    event.number=status==0xff?tr.byte():status;
                    if(event.number>127 && status==0xff)fail(FileError::invalid,"Meta-Typ außerhalb 7 Bit");
                    const auto count=tr.vlq();if(count>maxMidiPayload)fail(FileError::limit,"MIDI-Payload größer als 64 KiB");const auto payload=tr.take(count);event.payload.assign(payload.begin(),payload.end());
                    if(layout==TrackLayout::song && status==0xff && ((event.number>=1 && event.number<=9) || event.number==0x51 || event.number==0x58))
                    {
                        metadataBytes+=payload.size();
                        if(sourceInfo.events.size()>=maxImportMetaEvents || metadataBytes>maxImportMetadataBytes)fail(FileError::limit,"MIDI-Herkunftsmetadaten überschreiten das Projektbudget");
                        sourceInfo.events.push_back({trackNumber+1,static_cast<Tick>(sourceTick),event.number,event.payload});
                    }
                    if(status==0xff && event.number==0x2f)
                    {if(count || tr.at!=tr.bytes.size())fail(FileError::invalid,"EOT muss leer und am Track-Ende sein");clip.endOfTrackTick=tick;ended=true;break;}
                    if(status==0xff && event.number==0x51)
                    {
                        if(count!=3)fail(FileError::invalid,"Tempo-Meta braucht drei Bytes");const auto us=(std::uint32_t(payload[0])<<16)|(payload[1]<<8)|payload[2];if(!us)fail(FileError::invalid,"Tempo 0 ist ungültig");
                        if(tempos.contains(tick)){++report.mapConflicts;warn(report,"Mehrere Tempo-/Taktartwerte am selben Tick: letzter SMF-Track/Ereignis gewinnt");}tempos[tick]=us;
                        if(tempos.size()>maxMapPoints)fail(FileError::limit,"Tempo-Map größer als 1024 Punkte");continue;
                    }
                    if(status==0xff && event.number==0x58)
                    {
                        if(count!=4 || payload[0]==0)fail(FileError::invalid,"Taktart-Meta braucht vier Bytes und einen positiven Zähler");
                        if(payload[3]!=8)warn(report,"Nichtstandardisierte Notationsskalierung (bb != 8) bleibt erhalten; Taktraster verwendet MIDI-Viertelnoten");
                        if(payload[1]<=5 && validTimeSignature({payload[0],1<<payload[1]}))
                        {
                            if(meters.contains(tick)){++report.mapConflicts;warn(report,"Mehrere Tempo-/Taktartwerte am selben Tick: letzter SMF-Track/Ereignis gewinnt");}
                            meters[tick]={tick,{payload[0],1<<payload[1]},payload[2],payload[3]};if(meters.size()>maxMapPoints)fail(FileError::limit,"Taktart-Map größer als 1024 Punkte");continue;
                        }
                        warn(report,"Taktart außerhalb DAW-Grenzen: als unverändertes Meta-Ereignis erhalten, kein Taktrasterwechsel");
                    }
                    if(status==0xff && event.number==3)
                    {hadName=true;std::string title(payload.begin(),payload.end());if(validName(title))track.name=std::move(title);else warn(report,"Spurname ist kein gültiger UTF-8-Name: Ersatzname verwendet; Originalbytes bleiben als Meta-Ereignis erhalten");}
                    if(status==0xff){++report.opaqueEvents;warn(report,"Meta-Events werden erhalten/exportiert; Text/Port/SMPTE/Sequencer-Daten haben keine Synth-Wirkung");}
                    else warn(report,"SysEx F0/F7 bleibt bytegenau erhalten und wird samplegenau an den MIDI-Sink gegeben; der Testsynth interpretiert es nicht");
                }
                else
                {
                    if(status<0x80 || status>=0xf0)fail(FileError::unsupported,"Systemstatus außerhalb F0/F7/FF ist in SMF nicht unterstützt");
                    running=status;event.channel=(status&15)+1;const auto type=status&0xf0;const auto a=tr.byte();const auto b=type==0xc0 || type==0xd0?0:tr.byte();
                    sourceInfo.channelMask|=1u<<(event.channel-1);
                    if(a>127 || b>127)fail(FileError::invalid,"MIDI-Datenbyte mit gesetztem Statusbit");
                    if(type==0x80 || type==0x90)
                    {
                        event.kind=MidiEventKind::rawChannel;event.number=type;event.payload={a,static_cast<std::uint8_t>(b)};
                        if(raw.size()>=2*maxNotesPerClip+maxMidiEventsPerClip)fail(FileError::limit,"Zu viele rohe Notenereignisse pro SMF-Track");
                        const auto index=raw.size();raw.push_back(event);consumed.push_back(false);auto& queue=pending[static_cast<std::size_t>((event.channel-1)*128+a)];
                        if(type==0x90 && b>0)queue.push_back(index);
                        else if(!queue.empty())
                        {
                            if(queue.size()>1)warn(report,"Überlappende gleiche Pitch/Kanal-Noten werden FIFO gepaart (SMF besitzt keine Noten-IDs)");
                            const auto on=queue.front();queue.pop_front();const auto& start=raw[on];
                            if(tick>start.tick)
                            {
                                MidiNote note;note.id=start.id;note.pitch=a;note.startTick=start.tick;note.lengthTicks=tick-start.tick;note.velocity=start.payload[1];note.channel=event.channel;
                                note.onOrder=start.order;note.offOrder=order;note.releaseVelocity=b;note.zeroVelocityOff=type==0x90;
                                clip.notes.push_back(note);consumed[on]=consumed[index]=true;if(clip.notes.size()>maxNotesPerClip || ++totalNotes>maxSongNotes)fail(FileError::limit,"SMF-Notenlimit überschritten");
                            }
                            else warn(report,"Null-Längen-Noten nach PPQ-Konvertierung bleiben als rohe Note-On/Off erhalten; Testsynth spielt sie nicht");
                        }
                        continue;
                    }
                    if(type==0xb0){event.kind=MidiEventKind::cc;event.number=a;event.value=b;}
                    else if(type==0xe0){event.kind=MidiEventKind::pitchBend;event.value=a|(b<<7);}
                    else if(type==0xc0){event.kind=MidiEventKind::programChange;event.value=a;}
                    else if(type==0xd0){event.kind=MidiEventKind::channelPressure;event.value=a;}
                    else if(type==0xa0){event.kind=MidiEventKind::polyPressure;event.number=a;event.value=b;}
                }
                trackBytes+=event.payload.size();totalBytes+=event.payload.size();
                if(trackBytes>maxClipMidiBytes || totalBytes>maxSongMidiBytes)fail(FileError::limit,"MIDI-Payloadbudget überschritten");
                if(clip.events.size()>=maxMidiEventsPerClip || ++totalEvents>maxSongMidiEvents)fail(FileError::limit,"SMF-Controller-/Meta-Limit überschritten");
                clip.events.push_back(std::move(event));
            }
            if(!ended)fail(FileError::invalid,"End-of-Track fehlt");
            for(std::size_t i=0;i<raw.size();++i)if(!consumed[i])
            {
                if(clip.events.size()>=maxMidiEventsPerClip || ++totalEvents>maxSongMidiEvents)fail(FileError::limit,"SMF-Ereignislimit überschritten");
                trackBytes+=raw[i].payload.size();totalBytes+=raw[i].payload.size();if(trackBytes>maxClipMidiBytes || totalBytes>maxSongMidiBytes)fail(FileError::limit,"MIDI-Payloadbudget überschritten");
                clip.events.push_back(std::move(raw[i]));++report.unmatchedNotes;
            }
            if(report.unmatchedNotes)warn(report,"Ungepaarte Note-On/Off bleiben erhalten und gehen an den Sink; keine künstlichen Notenlängen im Testsynth");
            clip.name=track.name;clip.lengthTicks=std::max(Tick{1},end);
            for(const auto& event:clip.events)clip.lengthTicks=std::max(clip.lengthTicks,event.tick+1);
            if(clip.lengthTicks>maxTimelineTicks)fail(FileError::limit,"Clip-Ende außerhalb Timeline");
            std::sort(clip.events.begin(),clip.events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.id)<std::tie(b.tick,b.order,b.id);});
            sourceNames.push_back(hadName);track.clips.push_back(std::move(clip));project.tracks.push_back(std::move(track));
        }
        if(reader.at!=reader.bytes.size())fail(FileError::unsupported,"Unbekannte Daten nach SMF-Tracks werden nicht still verworfen");
        if(layout==TrackLayout::song)
        {
            std::vector<Track> musical;
            std::vector<MidiEvent> conductor;
            Tick conductorEnd=0;
            std::size_t sourceIndex=0;
            for(auto& track:project.tracks)
            {
                const auto named=sourceNames[sourceIndex++];
                auto& clip=track.clips.front();
                std::array<bool,17> channels{};
                for(const auto& n:clip.notes)channels[n.channel]=true;
                for(const auto& e:clip.events)if(e.channel>0)channels[e.channel]=true;
                const auto count=std::count(channels.begin()+1,channels.end(),true);
                if(!count)
                {
                    conductorEnd=std::max(conductorEnd,clip.endOfTrackTick.value_or(clip.lengthTicks));
                    for(auto& e:clip.events)
                    {
                        // A conductor title must not rename an instrument on re-export.
                        if(e.kind==MidiEventKind::meta && e.number==3){warn(report,"Name einer reinen Metadaten-Spur nicht als Instrumentname verwendet");continue;}
                        conductor.push_back(std::move(e));
                    }
                    continue;
                }
                if(report.format==1 || count==1)
                {
                    if(!named && count==1)for(int channel=1;channel<=16;++channel)if(channels[channel]){track.name=channelProgramName(clip,channel);clip.name=track.name;}
                    musical.push_back(std::move(track));continue;
                }
                bool first=true;
                for(int channel=1;channel<=16;++channel)if(channels[channel])
                {
                    Track lane;lane.id=first?track.id:project.nextId++;lane.kind=TrackKind::midi;
                    lane.name=named?track.name+" - "+(channel==10?"Drums / ":"")+"Kanal "+std::to_string(channel):channelProgramName(clip,channel);
                    if(!validName(lane.name))lane.name="MIDI "+std::to_string(musical.size()+1)+" / Kanal "+std::to_string(channel);
                    MidiClip sequence;sequence.id=first?clip.id:project.nextId++;sequence.name=lane.name;
                    sequence.position=clip.position;sequence.lengthTicks=clip.lengthTicks;sequence.endOfTrackTick=clip.endOfTrackTick;
                    for(const auto& n:clip.notes)if(n.channel==channel)sequence.notes.push_back(n);
                    for(auto e:clip.events)
                    {
                        if(e.channel==channel || (first && e.channel==0))
                        {
                            if(e.kind==MidiEventKind::meta && e.number==3)e.payload.assign(lane.name.begin(),lane.name.end());
                            sequence.events.push_back(std::move(e));
                        }
                    }
                    lane.clips.push_back(std::move(sequence));musical.push_back(std::move(lane));first=false;
                }
                warn(report,"SMF Typ 0 nach vorhandenen MIDI-Kanälen aufgeteilt; Kanal 10 bleibt Schlagzeugkanal");
            }
            project.tracks=std::move(musical);
            if(!conductor.empty() || conductorEnd)
            {
                if(project.tracks.empty())warn(report,"Datei enthält keine musikalische Kanalspur; nur Tempo-/Taktart-Maps werden importiert");
                else
                {
                    auto& clip=project.tracks.front().clips.front();
                    if(clip.events.size()+conductor.size()>maxMidiEventsPerClip)fail(FileError::limit,"Metadaten passen nicht in die erste musikalische Spur");
                    clip.events.insert(clip.events.end(),std::make_move_iterator(conductor.begin()),std::make_move_iterator(conductor.end()));
                    clip.endOfTrackTick=std::max(clip.endOfTrackTick.value_or(0),conductorEnd);
                    clip.lengthTicks=std::max(clip.lengthTicks,conductorEnd);
                    for(const auto& e:clip.events)clip.lengthTicks=std::max(clip.lengthTicks,e.tick+1);
                    std::stable_sort(clip.events.begin(),clip.events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.id)<std::tie(b.tick,b.order,b.id);});
                }
            }
            for(const auto& t:project.tracks)
            {
                std::array<int,17> msb{},lsb{};std::array<bool,17> shown{};
                for(const auto& e:t.clips.front().events)
                {
                    if(e.channel<1)continue;
                    if(e.kind==MidiEventKind::cc && e.number==0)msb[e.channel]=e.value;
                    if(e.kind==MidiEventKind::cc && e.number==32)lsb[e.channel]=e.value;
                    if(e.kind==MidiEventKind::programChange && !shown[e.channel] && report.programs.size()<maxTracks)
                    {report.programs.push_back({t.name,e.channel,msb[e.channel],lsb[e.channel],e.value});shown[e.channel]=true;}
                }
                if(!shown[10] && report.programs.size()<maxTracks && std::any_of(t.clips.front().notes.begin(),t.clips.front().notes.end(),[](const auto& n){return n.channel==10;}))
                    report.programs.push_back({t.name,10,msb[10],lsb[10],-1});
            }
            for(const auto& t:project.tracks)sourceInfo.tracks.push_back(t.id);
            project.midiImports.push_back(std::move(sourceInfo));
        }
        for(auto [tick,us]:tempos)project.tempoMap.push_back({tick,us});for(const auto& [tick,meter]:meters)project.meterMap.push_back(meter);
        if(!project.tempoMap.empty() && project.tempoMap[0].tick==0)
        {const auto bpm=60000000.0/project.tempoMap[0].microseconds;if(bpm>=20 && bpm<=400)project.tempoBpm=bpm;}
        if(!project.meterMap.empty() && project.meterMap[0].tick==0)project.timeSignature=project.meterMap[0].meter;
        if(report.roundedPositions)warn(report,"PPQ-Konvertierung rundet absolute Positionen auf den nächsten 960-PPQ-Tick; Gleichstand vorwärts, keine kumulative Delta-Rundung");
        warn(report,"Testsynth: CC7/10/11/64/120/121/123, Pitch Bend und Druck werden umgesetzt; andere CC/Programme nur an Sink (Sinus bleibt Testinstrument)");
        if(!validProject(project))fail(FileError::invalid,"Inkonsistentes MIDI-Projekt nach Import");
        report.message="SMF importiert";
    }
    catch(const Failure& e){report.error=e.error;report.message=e.message;}
    catch(const std::bad_alloc&){report.error=FileError::limit;report.message="Nicht genug Speicher für MIDI-Datei";}
    catch(...){report.error=FileError::io;report.message="MIDI-Dateizugriff fehlgeschlagen";}
    return result;
}
FileReport writeSmf(const std::filesystem::path& path,const ProjectState& original,unsigned format,unsigned ppq)
{
    FileReport report;report.format=format;report.ppq=ppq;
    if(!original.scenes.empty())warn(report,"Scenes und Live-Launches sind kein SMF-Inhalt; exportiert wird das Arrangement");
    if(!original.soundFonts.empty())warn(report,"SoundFont-Dateireferenzen und Spur-Preset-Zuordnungen sind kein SMF-Inhalt; gespeicherte MIDI-Bank-/Program-Events bleiben erhalten");
    try
    {
        PatternExpansion expanded;
        const auto channelData=std::any_of(original.tracks.begin(),original.tracks.end(),[](const auto& t){return !t.effects.empty() || std::any_of(t.automation.begin(),t.automation.end(),[](const auto& c){return !c.points.empty();});});
        if(channelData || !original.master.effects.empty() || std::any_of(original.master.automation.begin(),original.master.automation.end(),[](const auto& c){return !c.points.empty();}))
            warn(report,"Spurautomation, Master-Automation und Insert-Metadaten bleiben Projektinhalt; SMF exportiert nur gespeicherte MIDI-Ereignisse");
        if(!original.patterns.empty() || instanceCount(original)){expanded=expandPatterns(original);if(!expanded.project)fail(FileError::limit,"Pattern-Expansion für MIDI-Export überschreitet die Grenzen");warn(report,"Arrangierte Patterns expandiert; Pattern-/Group-Verlinkungen und unplatzierte Patterns sind nicht Bestandteil einer SMF-Datei");}
        const auto& p=expanded.project?*expanded.project:original;
        if(format>1 || ppq<1 || ppq>32767)fail(FileError::unsupported,"SMF braucht Typ 0/1 und PPQ 1..32767");
        if(!validProject(p))fail(FileError::invalid,"Ungültiger Song für MIDI-Export");
        std::vector<const Track*> midiTracks;for(const auto& t:p.tracks)if(t.kind==TrackKind::midi)midiTracks.push_back(&t);
        if(midiTracks.size()!=p.tracks.size())warn(report,"Audio-Spuren, Mixer und Master-Daten sind kein SMF-Inhalt und werden nicht exportiert");
        if(format==0 && midiTracks.size()>1)warn(report,"Typ 0 führt Spuren zusammen; gleiche MIDI-Kanäle teilen Controllerzustand auf externen Empfängern");
        if(std::abs(60000000.0/p.tempoBpm-std::llround(60000000.0/p.tempoBpm))>1e-8 && (p.tempoMap.empty() || p.tempoMap.front().tick!=0))warn(report,"Basis-Tempo auf ganze Mikrosekunden pro Viertelnote gerundet (SMF-Auflösung)");
        const auto trackCount=format==0?1:std::max(std::size_t{1},midiTracks.size());std::vector<std::vector<Wire>> tracks(trackCount);std::vector<Tick> ends(trackCount);
        auto tempo=[&](Tick tick,std::uint32_t us){std::array<std::uint8_t,3> bytes{static_cast<std::uint8_t>(us>>16),static_cast<std::uint8_t>(us>>8),static_cast<std::uint8_t>(us)};add(tracks[0],tick,0,-2,meta(0x51,bytes));};
        if(p.tempoMap.empty() || (p.tempoMap.front().tick!=0 && p.tempoBpm!=120))tempo(0,static_cast<std::uint32_t>(std::clamp(std::llround(60000000.0/p.tempoBpm),1LL,0xffffffLL)));
        for(const auto& v:p.tempoMap)tempo(v.tick,v.microseconds);
        auto meter=[&](const ProjectState::MeterPoint& v){unsigned power=0;while((1U<<power)<static_cast<unsigned>(v.meter.denominator))++power;const std::array<std::uint8_t,4> bytes{static_cast<std::uint8_t>(v.meter.numerator),static_cast<std::uint8_t>(power),static_cast<std::uint8_t>(v.clocks),static_cast<std::uint8_t>(v.thirtySeconds)};add(tracks[0],v.tick,0,-1,meta(0x58,bytes));};
        if(p.meterMap.empty() || (p.meterMap.front().tick!=0 && p.timeSignature!=TimeSignature{}))meter({0,p.timeSignature,24,8});for(const auto& v:p.meterMap)meter(v);
        for(std::size_t t=0;t<midiTracks.size();++t)
        {
            const auto& track=*midiTracks[t];auto& out=tracks[format==0?0:t];auto& end=ends[format==0?0:t];bool name=false;
            const auto transpose=effectiveMidiTranspose(p,track);std::size_t omitted=0;
            for(const auto& stored:track.clips)
            {
                const auto window=(stored.sourceOffsetTicks || stored.contentLengthTicks)?std::optional<model::MidiClip>(model::visibleMidiClip(stored)):std::nullopt;const auto& clip=window?*window:stored;
                const auto start=*toTicks(clip.position,p.timeSignature);end=std::max(end,start+clip.endOfTrackTick.value_or(clip.lengthTicks));
                for(const auto& note:clip.notes)
                {
                    const auto pitch=transposedMidiPitch(note.pitch,transpose);if(pitch<0){++omitted;continue;}
                    const auto on=start+note.startTick,off=on+note.lengthTicks;
                    FileReport scratch;if(scale(on,960,ppq,scratch)>=scale(off,960,ppq,scratch))fail(FileError::quantization,"Ziel-PPQ würde eine Note auf Länge 0 runden; höhere Auflösung wählen");
                    add(out,on,note.onOrder,2,{static_cast<std::uint8_t>(0x90+note.channel-1),static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(note.velocity)});
                    add(out,off,note.offOrder,0,{static_cast<std::uint8_t>((note.zeroVelocityOff?0x90:0x80)+note.channel-1),static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(note.zeroVelocityOff?0:note.releaseVelocity)});
                }
                for(const auto& e:clip.events)
                {
                    const auto pitch=e.kind==MidiEventKind::polyPressure?transposedMidiPitch(e.number,transpose)
                        :e.kind==MidiEventKind::rawChannel && e.payload.size()==2?transposedMidiPitch(e.payload[0],transpose):0;
                    if(pitch<0){++omitted;continue;}
                    std::vector<std::uint8_t> bytes;const auto ch=static_cast<std::uint8_t>(e.channel-1);
                    switch(e.kind)
                    {
                        case MidiEventKind::cc:bytes={static_cast<std::uint8_t>(0xb0|ch),static_cast<std::uint8_t>(e.number),static_cast<std::uint8_t>(e.value)};break;
                        case MidiEventKind::pitchBend:bytes={static_cast<std::uint8_t>(0xe0|ch),static_cast<std::uint8_t>(e.value&127),static_cast<std::uint8_t>(e.value>>7)};break;
                        case MidiEventKind::programChange:bytes={static_cast<std::uint8_t>(0xc0|ch),static_cast<std::uint8_t>(e.value)};break;
                        case MidiEventKind::channelPressure:bytes={static_cast<std::uint8_t>(0xd0|ch),static_cast<std::uint8_t>(e.value)};break;
                        case MidiEventKind::polyPressure:bytes={static_cast<std::uint8_t>(0xa0|ch),static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(e.value)};break;
                        case MidiEventKind::sysEx:bytes={static_cast<std::uint8_t>(e.number)};vlq(bytes,e.payload.size());bytes.insert(bytes.end(),e.payload.begin(),e.payload.end());break;
                        case MidiEventKind::meta:bytes=meta(e.number,e.payload);name=name || e.number==3;++report.opaqueEvents;break;
                        case MidiEventKind::rawChannel:bytes={static_cast<std::uint8_t>(e.number|ch)};bytes.insert(bytes.end(),e.payload.begin(),e.payload.end());if(bytes.size()==3)bytes[1]=static_cast<std::uint8_t>(pitch);++report.unmatchedNotes;break;
                    }
                    add(out,start+e.tick,e.order,1,std::move(bytes));
                }
            }
            if(transpose)warn(report,"MIDI-Transposition in exportierte Notennummern übernommen: "+track.name+" ("+std::to_string(transpose)+" HT); das Projekt bleibt unverändert");
            if(omitted)warn(report,"Außerhalb 0..127 nach Transposition ausgelassen: "+std::to_string(omitted));
            if(!name){const std::vector<std::uint8_t> bytes(track.name.begin(),track.name.end());add(out,0,0,-3,meta(3,bytes));}
        }
        std::vector<std::uint8_t> bytes{'M','T','h','d'};put(bytes,6,4);put(bytes,format,2);put(bytes,static_cast<std::uint32_t>(trackCount),2);put(bytes,ppq,2);
        for(std::size_t t=0;t<tracks.size();++t)
        {
            auto& events=tracks[t];std::stable_sort(events.begin(),events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.priority,a.serial)<std::tie(b.tick,b.order,b.priority,b.serial);});
            std::vector<std::uint8_t> body;Tick previous=0;for(const auto& e:events)
            {
                const auto tick=scale(e.tick,960,ppq,report);vlq(body,static_cast<std::uint64_t>(tick-previous));body.insert(body.end(),e.bytes.begin(),e.bytes.end());previous=tick;
                if(body.size()>maxSmfBytes)fail(FileError::limit,"SMF-Export größer als 16 MiB");
            }
            const auto end=std::max(previous,scale(ends[t],960,ppq,report));vlq(body,static_cast<std::uint64_t>(end-previous));body.insert(body.end(),{0xff,0x2f,0});
            bytes.insert(bytes.end(),{'M','T','r','k'});put(bytes,static_cast<std::uint32_t>(body.size()),4);bytes.insert(bytes.end(),body.begin(),body.end());if(bytes.size()>maxSmfBytes)fail(FileError::limit,"SMF-Export größer als 16 MiB");
        }
        if(report.roundedPositions)warn(report,"Ziel-PPQ rundet absolute Positionen; maximal ein halber Ziel-Tick pro Position, bis ein Ziel-Tick Längenfehler");
        atomicWrite(path,bytes);report.message="SMF exportiert";
    }
    catch(const Failure& e){report.error=e.error;report.message=e.message;}
    catch(const std::bad_alloc&){report.error=FileError::limit;report.message="Nicht genug Speicher für MIDI-Export";}
    catch(...){report.error=FileError::io;report.message="MIDI-Export fehlgeschlagen";}
    return report;
}
}

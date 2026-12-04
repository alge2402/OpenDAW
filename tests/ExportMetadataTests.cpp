#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/SongCover.h>
#include <opendaw/model/Diagnostics.h>
#include "../src/engine/AudioFileDecoder.h"
#include "../src/engine/AudioFileEncoder.h"
#include "SoundFontFixtures.h"
#include "WaveFixtures.h"
#include "SoundFontAllocationAudit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <thread>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
std::string utf(const char8_t* s){return reinterpret_cast<const char*>(s);}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio{std::make_unique<engine::AudioEngine>()};CommandService api{*audio};
    ObjectId send(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    ObjectId track(const char* name="Piano",int pitch=60,Tick first=0)
    {const auto t=send(AddTrack{TrackKind::midi,name}),c=send(AddMidiClip{t,{1,1,0},3840,name});send(CreateNotes{c,{{pitch,first,480,100,1},{pitch+7,1920,480,90,1}}});return t;}
    ProjectState state(){ProjectSaveSnapshot p;check(api.prepareProjectSave(p).ok(),"Snapshot");return *p.project;}
    void ready(){check(audio->prepare(48000) && audio->waitForGraph(api.snapshot().revision),"Live graph ready");audio->render(nullptr,nullptr,0);}
};
SongMetadata metadata(const std::filesystem::path& fixtures,bool cover=true)
{
    SongMetadata m;m.title=utf(u8"Grüße – 夜");m.artist=utf(u8"Künstler α");m.album=utf(u8"Überall / Album");m.albumArtist=utf(u8"Albumkünstler β");m.date="2026-11-08";m.genre="Jazz";m.trackNumber="2/12";m.discNumber="1/2";m.composer=utf(u8"Komponist Ω");m.comment=utf(u8"Zeile 1\nZeile 2 – Kommentar");m.copyright=utf(u8"© 2026 OpenDAW QA");m.isrc="DEODA2600001";
    if(cover){std::string error;m.cover=engine::readSongCover(fixtures/"metadata-cover.png",error);check(bool(m.cover),error);}check(validSongMetadata(m),"Valid test metadata");return m;
}
std::vector<float> decode(const std::filesystem::path& file,std::uint64_t frames,unsigned rate,unsigned channels)
{
    auto decoder=engine::openAudioFile(file,{});check(bool(decoder.decoder),decoder.message);const auto& info=decoder.decoder->info;
    check(info.frames==frames && info.sampleRate==rate && info.channels==channels,"Decoded exact frames/rate/channels: "+fixtures::utf8(file.filename()));
    std::vector<float> pcm(static_cast<std::size_t>(frames*channels));for(std::uint64_t at=0;at<frames;){const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(4096,frames-at));check(decoder.decoder->read(at,count,pcm.data()+at*channels,{}),"Decode all exported PCM in bounded existing decoder blocks");at+=count;}return pcm;
}
double energy(const std::vector<float>& pcm){double e=0;for(auto x:pcm){check(std::isfinite(x),"Finite PCM");e+=double(x)*x;}return e;}
engine::AudioExportOptions options(const std::filesystem::path& path,engine::AudioExportFormat format=engine::AudioExportFormat::wave)
{engine::AudioExportOptions o;o.path=path;o.format=format;return o;}
engine::AudioExportResult render(const ProjectState& p,const engine::AudioExportOptions& o)
{auto result=engine::exportAudio(p,o,nullptr);check(result.ok,result.message);return result;}
void metadataCases(const std::string& mode,const std::filesystem::path& dir,const std::filesystem::path& fixtures)
{
    Fixture f;f.track();auto m=metadata(fixtures);
    if(mode=="cover")
    {
        check(m.cover->mime()=="image/png" && m.cover->width()==128 && m.cover->height()==96 && m.cover->depth()==32,"PNG properties");
        std::string error;auto jpeg=engine::readSongCover(fixtures/"metadata-cover.jpg",error);check(jpeg && jpeg->mime()=="image/jpeg" && jpeg->depth()==24 && jpeg->width()==128,"JPEG properties");
        auto bad=m.cover->data();bad.back()^=1;check(!makeCoverImage(bad),"Bad PNG CRC rejected");bad.resize(maxCoverBytes+1);check(!makeCoverImage(std::move(bad)),"Cover byte budget");check(!makeCoverImage({1,2,3,4}),"Unknown image rejected");
        error.clear();check(!engine::readSongCover(dir/"missing.png",error) && !error.empty(),"Missing cover clearly reported");return;
    }
    if(mode=="metadata_limits")
    {
        m.comment.assign(maxMetadataCommentBytes,'x');check(validSongMetadata(m),"Full comment budget");m.comment.push_back('x');check(!validSongMetadata(m),"Comment over budget");
        m=metadata(fixtures);m.title=std::string("bad\0field",9);check(!validSongMetadata(m),"NUL rejected");m.title="\xc0\xaf";check(!validSongMetadata(m),"Overlong UTF-8 rejected");m.title="ok";m.trackNumber="2/x";check(!validSongMetadata(m),"Invalid track number");return;
    }
    check(emptySongMetadata(f.api.songMetadata()),"Old project metadata starts empty");const auto before=f.api.snapshot().revision;
    f.send(SetSongMetadata{m});check(f.api.songMetadata()==m && f.api.snapshot().revision==before+1,"Metadata committed atomically");
    if(mode=="history")
    {f.send(Undo{});check(emptySongMetadata(f.api.songMetadata()),"Metadata undo");f.send(Redo{});check(f.api.songMetadata()==m,"Metadata redo including cover");const auto rev=f.api.snapshot().revision;f.send(SetSongMetadata{m});check(f.api.snapshot().revision==rev,"No-op metadata preserves history");return;}
    f.send(SaveProject{dir/"song.opendaw"});ProjectState restored;check(readProjectFile(dir/"song.opendaw",restored).ok() && restored.songMetadata==m,"Metadata/cover project roundtrip");
    std::ifstream file(dir/"song.opendaw");std::string first;std::getline(file,first);check(first=="OPENDAW_PROJECT 18","Conditional metadata format18");
    f.send(NewProject{});f.send(LoadProject{dir/"song.opendaw"});check(f.api.songMetadata()==m,"Actual project reload");
    auto old=restored;old.songMetadata={};old.songRegion={0,3840,true};check(writeProjectFile(dir/"legacy17.opendaw",old,old.nextId).ok(),"Write unchanged region format17");
    std::ifstream legacy(dir/"legacy17.opendaw");std::getline(legacy,first);check(first=="OPENDAW_PROJECT 17","Empty metadata does not force upgrade");check(readProjectFile(dir/"legacy17.opendaw",restored).ok() && emptySongMetadata(restored.songMetadata),"Legacy defaults empty");
    if(mode=="metadata_unicode"){m.title=utf(u8"🎹");for(int i=0;i<9;++i)m.title+=m.title;check(validSongMetadata(m),"Long UTF-8 title within byte budget");f.send(SetSongMetadata{m});f.send(SaveProject{dir/"unicode.opendaw"});check(readProjectFile(dir/"unicode.opendaw",restored).ok() && restored.songMetadata==m,"Long Unicode persisted");}
}
void formats(const std::string& mode,const std::filesystem::path& dir,const std::filesystem::path& fixtures)
{
    Fixture f;f.track();auto p=f.state();p.songMetadata=metadata(fixtures);const auto wav=dir/"reference.wav";auto w=options(wav);render(p,w);const auto reference=decode(wav,96000,48000,2);check(energy(reference)>1,"Reference is non-silent");
    if(mode=="wav_tags")return;
    if(mode=="flac16" || mode=="flac24" || mode=="flac_rates" || mode=="flac_levels")
    {
        for(auto bits:mode=="flac16"?std::vector<unsigned>{16}:std::vector<unsigned>{24})for(auto rate:mode=="flac_rates"?std::vector<unsigned>{44100,48000,96000}:std::vector<unsigned>{48000})for(unsigned level=0;level<=(mode=="flac_levels"?8:0);++level)
        {
            const auto stem=std::to_string(bits)+"-"+std::to_string(rate)+"-"+std::to_string(level);auto o=options(dir/(stem+".wav"));o.encoding=bits==16?engine::WaveEncoding::pcm16:engine::WaveEncoding::pcm24;o.sampleRate=rate;render(p,o);
            const auto a=decode(o.path,rate*2,rate,2);o.format=engine::AudioExportFormat::flac;o.flacCompression=level;o.path=dir/(stem+".flac");render(p,o);const auto b=decode(o.path,rate*2,rate,2);check(a==b,"FLAC exactly preserves quantized PCM at all levels/rates/depths");
        }return;
    }
    if(mode=="mp3_cbr" || mode=="mp3_vbr" || mode=="mp3_gapless")
    {
        check(engine::mp3EncoderAvailable(),"Real LAME encoder available (decoding alone is insufficient)");
        for(auto rate:mode=="mp3_gapless"?std::vector<unsigned>{44100,48000}:std::vector<unsigned>{48000})for(auto quality:mode=="mp3_vbr"?std::vector<unsigned>{0,2,5,9}:mode=="mp3_cbr"?std::vector<unsigned>{128,192,256,320}:std::vector<unsigned>{320})
        {
            auto o=options(dir/(std::to_string(rate)+"-"+std::to_string(quality)+".mp3"),engine::AudioExportFormat::mp3);o.sampleRate=rate;o.mp3Bitrate=mode=="mp3_vbr"?320:quality;o.mp3Vbr=mode=="mp3_vbr";o.mp3VbrQuality=mode=="mp3_vbr"?quality:2;
            const auto result=render(p,o);check(result.encoderDelay>0 && result.encoderPadding>0,"Actual delay/padding retained in LAME tag");const auto pcm=decode(o.path,rate*2,rate,2);check(energy(pcm)>1,"Actual MP3 decodes non-silent after gapless trimming");
        }return;
    }
    if(mode=="tags" || mode=="covers")
    {
        for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3})
        {
            auto o=options(dir/(std::string("tags")+engine::exportExtension(format)),format);render(p,o);check(energy(decode(o.path,96000,48000,2))>1,"Tagged export audio valid");
            if(format!=engine::AudioExportFormat::wave){std::string error;p.songMetadata.cover=engine::readSongCover(fixtures/"metadata-cover.jpg",error);check(bool(p.songMetadata.cover),error);o.path=dir/(std::string("jpeg")+engine::exportExtension(format));render(p,o);p.songMetadata=metadata(fixtures);}
        }
        p.songMetadata.title=std::string(4000,'T')+utf(u8"夜");p.songMetadata.comment=std::string(16000,'C')+"\n"+utf(u8"Grüße – 夜");check(validSongMetadata(p.songMetadata),"Long tagged fields valid");
        for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3}){auto o=options(dir/(std::string("long")+engine::exportExtension(format)),format);render(p,o);}
        return;
    }
    if(mode=="mono")
    {
        for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac}){auto o=options(dir/(std::string("mono")+engine::exportExtension(format)),format);o.channels=1;render(p,o);check(energy(decode(o.path,96000,48000,1))>1,"Mono export non-silent");}return;
    }
    if(mode=="range")
    {p.tempoMap={{0,500000},{960,750000}};p.meterMap={{0,{4,4}},{960,{3,4}}};p.songRegion={960,2880,true};for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3}){auto o=options(dir/(std::string("range")+engine::exportExtension(format)),format);o.region=true;const auto result=render(p,o);check(result.frames==72000,"All formats use actual tempo-map range");decode(o.path,72000,48000,2);}return;}
    throw std::runtime_error("Unknown format case");
}
void stems(const std::string& mode,const std::filesystem::path& dir,const std::filesystem::path& fixtures)
{
    Fixture f;const auto piano=f.track("Piano",60),bass=f.track("Bass",36,960),drums=f.track("Drums",48,1920);auto p=f.state();p.songMetadata=metadata(fixtures);p.master.volume=.25;p.master.automationMode=AutomationMode::off;
    auto o=options(dir/"stems");o.stems=true;
    if(mode=="stem_patterns")
    {
        for(auto& track:p.tracks)track.clips.clear();Pattern pattern;pattern.id=p.nextId++;pattern.name="Shared carrier";
        for(std::size_t i=0;i<2;++i){PatternLane lane;lane.trackId=p.tracks[i].id;lane.sequence.id=p.nextId++;lane.sequence.name="Lane";MidiNote note;note.id=p.nextId++;note.pitch=i?36:60;note.lengthTicks=960;lane.sequence.notes.push_back(note);pattern.lanes.push_back(std::move(lane));}
        p.tracks[0].instances.push_back({p.nextId++,pattern.id,{1,1,0},7680});p.patterns.push_back(pattern);o.tracks={bass};
        const auto batch=render(p,o);check(batch.frames==192000 && batch.files.size()==1,"Pattern stem shares global carrier range");check(energy(decode(o.path/std::filesystem::u8path(batch.files[0]),192000,48000,2))>1,"Pattern carrier retained when exporting another routed lane");return;
    }
    if(mode=="stem_automation")
    {
        p.tracks[0].automation[0].points={{p.nextId++,0,0},{p.nextId++,1920,1}};
        const auto batch=render(p,o);const auto data=decode(o.path/std::filesystem::u8path(batch.files[0]),96000,48000,2);
        double first=0,second=0;for(std::size_t i=0;i<12000*2;++i){first+=double(data[i])*data[i];second+=double(data[48000*2+i])*data[48000*2+i];}check(second>first*4,"Default stem retains track volume automation");
        o.path=dir/"dry";o.stemProcessing=engine::StemProcessing::dry;const auto dry=render(p,o);const auto flat=decode(o.path/std::filesystem::u8path(dry.files[0]),96000,48000,2);double dryFirst=0;for(std::size_t i=0;i<12000*2;++i)dryFirst+=double(flat[i])*flat[i];check(dryFirst>first*4,"Dry stem bypasses track automation");return;
    }
    if(mode=="stem_selection")o.tracks={bass,drums};
    if(mode=="stem_unicode"){p.tracks[0].name=utf(u8"🎹 Klavier / Ä");p.tracks[1].name="CON";p.tracks[2].name="CON";}
    if(mode=="stem_dry"){p.tracks[0].mixer.volume=.25;o.stemProcessing=engine::StemProcessing::dry;}
    if(mode=="stem_master")o.stemProcessing=engine::StemProcessing::master;
    if(mode=="stem_mixer"){p.tracks[0].mixer.mute=true;p.tracks[1].mixer.solo=true;}
    const auto result=render(p,o);check(result.frames==96000 && result.files.size()==(mode=="stem_selection"?2:3),"Stem common full-song range/count");std::vector<std::vector<float>> pcm;
    for(const auto& name:result.files){check(name.find('/')==name.npos && name.find('\\')==name.npos,"No filename path escape");pcm.push_back(decode(o.path/std::filesystem::u8path(name),96000,48000,2));}
    if(mode=="stem_mixer"){check(energy(pcm[0])<1e-6 && energy(pcm[1])>1 && energy(pcm[2])<1e-6,"Original mute/solo honored without cross-track bleed");return;}
    for(const auto& data:pcm)check(energy(data)>1,"Actual individual instrument stem");
    if(mode!="stem_selection"){check(std::abs(pcm[1][0])<1e-6 && std::abs(pcm[2][0])<1e-6,"Leading silence preserved");check(pcm[0]!=pcm[1] && pcm[1]!=pcm[2],"Individual tracks are separated");}
    if(mode=="stem_master" || mode=="stem_dry")
    {
        auto reference=o;reference.path=dir/"track-stems";reference.stemProcessing=engine::StemProcessing::track;const auto base=render(p,reference);const auto raw=decode(reference.path/std::filesystem::u8path(base.files[0]),96000,48000,2);
        const auto ratio=std::sqrt(energy(pcm[0])/energy(raw));check(std::abs(ratio-(mode=="stem_master"?.25:4))<.002,"Stem processing modes use actual mixer/master gains");
    }
    if(mode=="stems_formats")for(auto format:{engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3}){auto next=o;next.path=dir/engine::exportExtension(format);next.format=format;const auto batch=render(p,next);check(batch.frames==96000 && batch.files.size()==3,"Compressed stems complete");for(const auto& name:batch.files)decode(next.path/std::filesystem::u8path(name),96000,48000,2);}
    auto collision=engine::exportAudio(p,o,nullptr);check(!collision.ok,"Existing stem directory never replaced");
}
void safety(const std::string& mode,const std::filesystem::path& dir,const std::filesystem::path& fixtures)
{
    Fixture f;f.track();f.track("Bass",36);auto p=f.state();p.songMetadata=metadata(fixtures);auto o=options(dir/"file.flac",engine::AudioExportFormat::flac);
    if(mode=="options")
    {o.encoding=engine::WaveEncoding::float32;check(!engine::exportAudio(p,o,nullptr).ok,"FLAC float32 rejected");o.encoding=engine::WaveEncoding::pcm24;o.format=engine::AudioExportFormat::mp3;o.sampleRate=96000;check(!engine::exportAudio(p,o,nullptr).ok,"MP3 96k rejected");o.sampleRate=48000;o.mp3Bitrate=200;check(!engine::exportAudio(p,o,nullptr).ok,"Unsupported CBR rejected");o.mp3Bitrate=320;o.channels=1;check(!engine::exportAudio(p,o,nullptr).ok,"MP3 stereo contract");return;}
    if(mode=="io")
    {std::ofstream(o.path)<<"Original";check(!engine::exportAudio(p,o,nullptr).ok,"No overwrite");std::ifstream file(o.path);std::string text;file>>text;check(text=="Original","Existing bytes retained");o.path=dir/"missing"/"bad.flac";check(!engine::exportAudio(p,o,nullptr).ok,"Missing destination parent reported");o.path=dir/"outside.flac";o.allowedDirectory=dir/"approved";std::filesystem::create_directory(o.allowedDirectory);check(!engine::exportAudio(p,o,nullptr).ok && !std::filesystem::exists(o.path),"Worker checks approved root");return;}
    if(mode=="cancel" || mode=="stem_cancel")
    {
        o.stems=mode=="stem_cancel";if(o.stems)o.path=dir/"batch";o.realtimePacing=true;f.send(SetSongMetadata{p.songMetadata});check(f.api.startAudioExport(o).ok(),"Cancellable export starts");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(std::chrono::steady_clock::now()<deadline && f.api.audioExportStatus().running && f.api.audioExportStatus().completedFrames<(o.stems?1100000:1000))std::this_thread::sleep_for(std::chrono::milliseconds(1));
        check(f.api.audioExportStatus().running,"Cancel while actually running (second stem for batch)");check(f.api.cancelAudioExport(),"Cancel accepted");f.api.shutdownAudioExport();check(!std::filesystem::exists(o.path),"No complete result after cancellation");
        for(const auto& item:std::filesystem::directory_iterator(dir))check(item.path().filename().string().find(".tmp")==std::string::npos,"Only owned staging fully cleaned");return;
    }
    if(mode=="jobs")
    {
        auto m=p.songMetadata;m.title="Snapshot original";f.send(SetSongMetadata{m});o.realtimePacing=true;check(f.api.startAudioExport(o).ok(),"Worker starts from immutable metadata");check(f.api.startAudioExport(o).error==Error::busy,"Bounded single export job");m.title="Snapshot changed";f.send(SetSongMetadata{m});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(f.api.audioExportStatus().running && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(f.api.audioExportStatus().result.ok,"Snapshot export completes");return;
    }
    if(mode=="realtime")
    {
        f.send(SetLoopRegion{0,24});f.send(SetLoopEnabled{true});f.ready();f.send(Play{});o.format=engine::AudioExportFormat::mp3;o.path=dir/"concurrent.mp3";check(f.api.startAudioExport(o).ok(),"Concurrent encoder worker");
        std::array<float,256> l{},r{};double maxMs=0;const auto violations=diagnostics::realtimeViolations();bool overlapped=false;
        for(int i=0;i<500;++i){overlapped|=f.api.audioExportStatus().running;const auto start=std::chrono::steady_clock::now();fontRealtime=true;f.audio->render(l.data(),r.data(),256);fontRealtime=false;maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
        check(overlapped && !fontAllocations && !fontFrees && diagnostics::realtimeViolations()==violations,"No callback heap/free/I/O with active export worker");check(maxMs<256000./48000,"Actual 256-frame audio deadline");std::cout<<"metadata_export_max_callback_ms="<<maxMs<<'\n';f.api.shutdownAudioExport();return;
    }
    throw std::runtime_error("Unknown safety case");
}
void encoderIo()
{
    struct FullDisk final:engine::EncoderOutput
    {
        std::vector<unsigned char> data;std::size_t at{};bool full{};
        bool write(const void* p,std::size_t n) override{if(full || at+n>4096){full=true;return false;}if(!n)return true;data.resize(std::max(data.size(),at+n));std::memcpy(data.data()+at,p,n);at+=n;return true;}
        std::int64_t position() override{return static_cast<std::int64_t>(at);}
        bool seek(std::uint64_t n) override{if(n>data.size())return false;at=static_cast<std::size_t>(n);return true;}
        bool failed() const override{return full;}
    };
    for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3})
    {
        FullDisk disk;engine::AudioExportOptions o;o.format=format;auto encoder=engine::makeAudioFileEncoder(disk,o,{},96000);check(bool(encoder),"Actual encoder initialized before disk-full condition");
        std::array<float,256> l{},r{};unsigned random=1234567;bool accepted=true;engine::AudioExportResult result;
        for(int block=0;block<375 && accepted;++block){for(int i=0;i<256;++i){random=random*1664525u+1013904223u;l[i]=float(random>>8)/16777216.f-.5f;random=random*1664525u+1013904223u;r[i]=float(random>>8)/16777216.f-.5f;}accepted=encoder->write(l.data(),r.data(),256,result);}
        const bool completed=accepted && encoder->finish(result);check(disk.full && !completed,"Full disk / short-write condition must fail every real encoder");
    }
}
void assets(const std::filesystem::path& dir,const std::filesystem::path& fixtures)
{
    Fixture f;f.track("SoundFont",60);f.track("Sampler",60);auto p=f.state();p.songMetadata=metadata(fixtures);
    const auto source=dir/"source.wav";std::vector<float> samples(44100*4);for(std::size_t i=0;i<samples.size();++i)samples[i]=.15f*std::sin(float(i)*.03f);fixtures::wave(source,44100,2,samples);
    const auto bank=dir/"instrument.sf2";sfFixtures::write(bank,sfFixtures::font(false,{}));const auto font=p.nextId++;p.soundFonts.push_back({font,"QA real SoundFont",fixtures::utf8(bank)});p.tracks[0].instrument={InstrumentKind::soundFont,font,0,0};
    auto& sampler=p.tracks[1].instrument;sampler.kind=InstrumentKind::sampler;sampler.sampler.path=fixtures::utf8(source);sampler.sampler.frames=88200;sampler.sampler.loopEnd=88200;sampler.sampler.sampleRate=44100;sampler.sampler.channels=2;sampler.sampler.rootKey=60;
    Track audio;audio.id=p.nextId++;audio.kind=TrackKind::audio;audio.name="Streaming audio";AudioClip clip;clip.id=p.nextId++;clip.name="Audio";clip.sourcePath=fixtures::utf8(source);clip.sourceSampleRate=44100;clip.sourceChannels=2;clip.sourceFrames=88200;clip.lengthTicks=3840;audio.audioClips.push_back(clip);p.tracks.push_back(audio);
    for(auto format:{engine::AudioExportFormat::wave,engine::AudioExportFormat::flac,engine::AudioExportFormat::mp3})
    {
        auto o=options(dir/(std::string("assets")+engine::exportExtension(format)),format);const auto mix=engine::exportAudio(p,o,nullptr,{}, {},engine::StreamingConfig{8*1024*1024,0});check(mix.ok && mix.peak>.01,mix.message);check(energy(decode(o.path,96000,48000,2))>1,"Actual SoundFont/sampler/audio mixed export");
        o.stems=true;o.path=dir/("stems"+std::to_string(int(format)));const auto batch=engine::exportAudio(p,o,nullptr,{}, {},engine::StreamingConfig{8*1024*1024,0});check(batch.ok && batch.files.size()==3,batch.message);
        for(const auto& file:batch.files)check(energy(decode(o.path/std::filesystem::u8path(file),96000,48000,2))>.0001,"Every actual resource-backed stem is non-silent");
    }
    p.soundFonts[0].path=fixtures::utf8(dir/"missing.sf2");auto o=options(dir/"missing.flac",engine::AudioExportFormat::flac);const auto failed=engine::exportAudio(p,o,nullptr);check(!failed.ok && !std::filesystem::exists(o.path),"Missing instrument never published as a successful sine fallback");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==4,"mode output fixtures");const std::string mode=argv[1];const auto base=std::filesystem::absolute(std::filesystem::u8path(argv[2])),fixtures=std::filesystem::absolute(std::filesystem::u8path(argv[3]));
        std::filesystem::create_directories(base);const auto dir=base/("run-"+diagnostics::newOperationId());check(std::filesystem::create_directory(dir),"Fresh isolated test directory");
        std::ofstream(base/"latest.txt")<<fixtures::utf8(dir);
        if(mode=="prepare_acceptance")
        {
            const auto original=std::filesystem::current_path()/"out/qa/ai-mcp-083/acceptance-projects/OpenCode-08b5db115ff44371ae61cba5430a6027.opendaw";
            ProjectState p;check(readProjectFile(original,p).ok() && p.tracks.size()==3,"Read actual existing KI arrangement");
            p.name="KI Piano Bass Drums – Exportabnahme";p.soundFonts.push_back({p.nextId++,"FluidR3 GM2-2",fixtures::utf8(fixtures/"FluidR3_GM2-2.SF2")});
            p.tempoMap={{0,500000},{15360,625000}};p.songRegion={0,15360,false};
            for(std::size_t i=0;i<3;++i)
            {
                auto& t=p.tracks[i];check(t.clips.empty(),"Original acceptance track has no clips");t.instrument={InstrumentKind::soundFont,p.soundFonts.back().id,i==2?128:0,i==1?32:0};t.mixer.volume=.35;
                MidiClip c;c.id=p.nextId++;c.name=t.name+" – QA 8 Takte";c.lengthTicks=30720;
                for(Tick at=0;at<30720;at+=(i==2?480:960))
                {
                    const int pitch=i==0?60+int((at/3840)%4)*2:i==1?36+int((at/7680)%2)*5:((at/480)%2?42:36);
                    c.notes.push_back({NoteData{pitch,at,i==2?160:720,i==2?85:90,i==2?10:1},p.nextId++});
                    if(i==0){c.notes.push_back({NoteData{pitch+4,at,720,75,1},p.nextId++});c.notes.push_back({NoteData{pitch+7,at,720,70,1},p.nextId++});}
                }
                t.clips.push_back(std::move(c));
            }
            check(writeProjectFile(base/"KI-Arrangement-FluidR3.opendaw",p,p.nextId).ok(),"Save isolated resource-backed acceptance copy");std::cout<<"Prepared "<<fixtures::utf8(base/"KI-Arrangement-FluidR3.opendaw")<<std::endl;return 0;
        }
        if(mode=="metadata" || mode=="metadata_unicode" || mode=="metadata_limits" || mode=="cover" || mode=="storage" || mode=="history")metadataCases(mode,dir,fixtures);
        else if(mode=="encoder_io")encoderIo();else if(mode=="assets")assets(dir,fixtures);
        else if(mode=="options" || mode=="io" || mode=="cancel" || mode=="stem_cancel" || mode=="jobs" || mode=="realtime")safety(mode,dir,fixtures);
        else if(mode.starts_with("stem"))stems(mode,dir,fixtures);
        else formats(mode,dir,fixtures);
        std::cout<<"PASS export_metadata."<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL export metadata: "<<e.what()<<'\n';return 1;}
}

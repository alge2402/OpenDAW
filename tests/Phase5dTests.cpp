#define main originalDjTestsEntry
#include "DjTests.cpp"
#undef main
#include <opendaw/engine/DjPlaylistFile.h>
#include <opendaw/engine/DjAutomix.h>
#include "../src/engine/DjMeterRuntime.h"
#include <limits>

namespace
{
std::string fileBytes(const std::filesystem::path& file)
{std::ifstream input(file,std::ios::binary);return {std::istreambuf_iterator<char>(input),{}};}
void waitPlaylist(DjWorkspace& workspace)
{const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(workspace.status().phase==DjJobPhase::running && std::chrono::steady_clock::now()<end){workspace.tick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(workspace.status().phase!=DjJobPhase::running,"bounded playlist worker completion");}
std::uint64_t playlist(DjWorkspace& workspace,const std::vector<std::filesystem::path>& paths)
{
    std::uint64_t id{};check(workspace.editCollections([&](auto& c){id=nextDjCollectionId(c);c.playlists.push_back({id,"Own QA playlist",{}});return addDjTracks(c,c.playlists.back().tracks,paths);}),"create playlist through common collection history");return id;
}
void meterMath()
{
    DjMeterRuntime meter;const auto render=[&](unsigned count,float l,float r){meter.beginBlock(48000);for(unsigned n=0;n<count;++n)meter.push(l,r);meter.endBlock(count);};
    render(48000,.5f,.25f);auto state=meter.snapshot();const double expected=.5*std::sqrt(1-std::exp(-1/.3));check(std::abs(state.rms[0]-expected)<1e-5 && std::abs(state.rms[1]-expected*.5)<1e-5,"RMS integrates actual squared stereo samples over 300 ms");check(state.peak[0]==.5f && state.peak[1]==.25f && state.hold[0]==.5f,"independent stereo peak and hold");
    render(48000,0,0);check(meter.snapshot().hold[0]==.5f && meter.snapshot().rms[0]<state.rms[0],"hold remains while RMS falls on silence");render(48000,0,0);check(meter.snapshot().hold[0]<.5f,"peak hold decays after hold duration");render(1,1.1f,.2f);check(meter.snapshot().clipped[0] && !meter.snapshot().clipped[1],"overload latch belongs to actual channel");render(512,0,0);check(meter.snapshot().clipped[0],"clipping indication is latched");meter.requestReset();render(512,0,0);state=meter.snapshot();check(!state.clipped[0] && state.peak[0]==0 && state.hold[0]==0 && state.rms[0]==0 && state.sampleFrames==512,"explicit reset clears complete meter state on audio owner");
    render(1,std::numeric_limits<float>::infinity(),std::nanf(""));state=meter.snapshot();check(std::isfinite(state.rms[0]) && state.peak[0]==0 && state.peak[1]==0,"non-finite samples cannot poison meters");
}
void meterEngine(const std::filesystem::path& dir,bool realtime)
{
    const auto source=dir/"stereo.wav";generated(source,8,[](double t){return std::array<float,2>{float(.4*std::sin(2*std::numbers::pi*220*t)),float(.1*std::sin(2*std::numbers::pi*440*t))};});const auto original=fileBytes(source);auto f=std::make_unique<Fixture>(dir);f->load(0,source);check(f->dj.setCrossfader(0) && f->dj.play(0,true),"play stereo meter source");f->blocks(200);auto state=f->dj.status().decks[0].meters;
    check(std::abs(state.peak[0]-.4)<.002 && std::abs(state.peak[1]-.1)<.002,"deck meter peaks come from actual stereo decoded PCM");check(std::abs(state.rms[0]-.4/std::sqrt(2.))<.002 && std::abs(state.rms[1]-.1/std::sqrt(2.))<.001,"actual sine RMS has expected dBFS relationship");check(!state.clipped[0] && !state.clipped[1],"normal source does not clip");
    check(f->dj.setVolume(0,0),"close channel fader");f->blocks(20);check(f->dj.status().decks[0].meters.peak[0]>.39 && f->rms()<.001,"PFL is explicitly before channel and cross faders");
    if(realtime)
    {
        const auto baseline=realtimeAllocations.load(),violations=diagnostics::realtimeViolations();double maximum{};
        for(unsigned n=0;n<200;++n){check(f->dj.waitForBuffered(0,512),"prepare meter block outside callback");const auto begin=std::chrono::steady_clock::now();f->block(false);maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());}
        check(realtimeAllocations.load()==baseline && diagnostics::realtimeViolations()==violations,"meter callback has no heap allocation or I/O");std::cout<<"meter_callback_max_ms="<<maximum<<'\n';check(maximum<512000./48000,"meter callback fits unchanged actual deadline");
    }
    else
    {
        check(f->dj.setGain(0,4),"raise actual deck gain");f->blocks(30);state=f->dj.status().decks[0].meters;check(state.clipped[0] && !state.clipped[1] && state.peak[0]>1.5,"meter sees post-gain overload on left only");check(f->dj.setGain(0,1),"restore gain");f->blocks(30);const auto revision=f->dj.dataRevision();check(f->dj.resetDeckMeters(0) && !f->dj.resetDeckMeters(2),"bounded reset request");f->block();check(!f->dj.status().decks[0].meters.clipped[0] && f->dj.dataRevision()==revision,"meter reset is outside musical session edits");check(f->dj.play(0,false),"pause source");f->blocks(300);state=f->dj.status().decks[0].meters;check(state.peak[0]<1e-5 && state.rms[0]<.005 && state.hold[0]<.4,"pause and silence release meters");
    }
    check(fileBytes(source)==original,"meter playback never modifies audio source");
}
void playlistFiles(const std::filesystem::path& dir,const std::string& mode)
{
    DjPlaylist original{1,"QA Grüße",{{2,dir/std::filesystem::u8path("Grüße-a.wav"),.1,1.5},{3,dir/"b.flac",-1,-1}}};const auto file=dir/"own.odplaylist";std::string error;std::uint64_t saved{};check(writeDjPlaylistFile(file,original,false,error,{}, {},&saved),"write real independent playlist container");const auto bytes=fileBytes(file);std::uint64_t loaded{};const auto copy=readDjPlaylistFile(file,error,{},&loaded);check(copy && *copy==original && saved==loaded && djPlaylistFileFingerprint(file)==saved,"playlist names, order and mix points roundtrip independently");
    if(mode=="playlist_files")
    {
        check(!writeDjPlaylistFile(file,original,false,error) && error=="dj_playlist_exists" && fileBytes(file)==bytes,"default save preserves existing playlist");auto changed=original;changed.name="Renamed";check(writeDjPlaylistFile(file,changed,true,error,{},saved),"explicit overwrite with checkpoint");check(readDjPlaylistFile(file,error)->name=="Renamed","overwritten file is new valid playlist");
        const auto current=djPlaylistFileFingerprint(file);check(current.has_value(),"current output fingerprint");{std::ofstream out(file,std::ios::app);out<<"external edit";}const auto external=fileBytes(file);
        check(!writeDjPlaylistFile(file,original,true,error,{},current) && error=="dj_playlist_external_change" && fileBytes(file)==external,"external modification cannot be silently replaced");
    }
    else if(mode=="playlist_invalid")
    {
        for(const auto& corrupt:std::vector<std::string>{"OPENDAW_DJ_PLAYLIST 99", "OPENDAW_DJ_PLAYLIST 1 NAME \"x\" TRACKS 999999999", "OPENDAW_DJ_PLAYLIST 1 NAME \"x\" TRACKS -1",bytes+"trailing",std::string(maxDjPlaylistFileBytes+1,'x')})
        {const auto bad=dir/"bad.odplaylist";{std::ofstream out(bad,std::ios::binary);out<<corrupt;}check(!readDjPlaylistFile(bad,error),"malformed and oversized playlist rejected");}
        std::stop_source cancel;cancel.request_stop();check(!writeDjPlaylistFile(dir/"cancel.odplaylist",original,false,error,cancel.get_token()) && !std::filesystem::exists(dir/"cancel.odplaylist"),"cancel before publication creates no file");check(!writeDjPlaylistFile(dir/"wrong.wav",original,false,error),"playlist output extension is distinct from audio");auto source=original;source.tracks[0].path=dir/"source.odplaylist";check(!writeDjPlaylistFile(source.tracks[0].path,source,true,error) && error=="dj_playlist_source","writer protects referenced source path");
    }
}
void workspaceFiles(const std::filesystem::path& dir,const std::string& mode)
{
    auto audio=std::make_unique<AudioEngine>();check(audio->prepare(48000),"prepare playlist owner");DjWorkspace workspace(audio->dj());const auto id=playlist(workspace,{dir/"a.wav",dir/"b.wav"});const auto file=dir/"workspace.odplaylist";
    check(workspace.savePlaylist(id,file),"queue playlist worker save");check(!workspace.openPlaylist(file),"one workspace file writer at a time");waitPlaylist(workspace);check(workspace.status().phase==DjJobPhase::complete && !workspace.playlistFileStatus(id).dirty,"save establishes playlist checkpoint");
    if(mode=="playlist_workspace")
    {
        check(workspace.editCollections([](auto& c){return moveDjTrack(c.playlists.front().tracks,0,1);}),"reorder playlist");check(workspace.playlistFileStatus(id).dirty && workspace.undoCollections() && !workspace.playlistFileStatus(id).dirty && workspace.redoCollections(),"playlist dirty and Undo follow actual content");
        check(workspace.savePlaylist(id,{},true),"save known playlist using guarded overwrite");waitPlaylist(workspace);check(workspace.status().phase==DjJobPhase::complete && !workspace.playlistFileStatus(id).dirty,"guarded Save updates checkpoint");
        auto reopenedAudio=std::make_unique<AudioEngine>();DjWorkspace reopened(reopenedAudio->dj());check(reopened.openPlaylist(file),"open independent playlist in fresh workspace");waitPlaylist(reopened);check(reopened.status().phase==DjJobPhase::complete && reopened.collections().playlists.size()==1 && reopened.collections().queue.empty() && !reopened.playlistFileStatus(reopened.status().playlistId).dirty,"reopen restores playlist without session or automatic playback");
    }
    else if(mode=="playlist_policy")
    {
        const auto before=workspace.collections();check(workspace.openPlaylist(file,[](const auto&,auto& error){error="policy_denied";return false;}),"queue validated open");waitPlaylist(workspace);check(workspace.status().phase==DjJobPhase::failed && workspace.collections()==before && workspace.status().error=="policy_denied","denied imported references leave current collections unchanged");
        check(workspace.openPlaylist(file,[&](const auto&,auto&){workspace.editCollections([](auto& c){c.playlists.front().name="Nested edit";return true;});return true;}),"queue nested revision check");waitPlaylist(workspace);check(workspace.status().phase==DjJobPhase::failed && workspace.collections().playlists.size()==1 && workspace.collections().playlists.front().name=="Nested edit","validation cannot overwrite a concurrent owner edit");
    }
    else if(mode=="playlist_identity")
    {
        check(workspace.savePlaylist(id,dir/"old-job.odplaylist"),"start snapshot save");check(workspace.editCollections([](auto& c){c.playlists.clear();return true;}),"remove original during save");const auto reused=playlist(workspace,{dir/"c.wav"});check(reused==id,"fixture deliberately reuses collection ID");waitPlaylist(workspace);check(workspace.playlistFileStatus(reused).path.empty(),"new playlist cannot inherit old in-flight file association");
    }
}
std::vector<float> readMix(const std::filesystem::path& path)
{
    auto opened=openAudioFile(path,{});check(bool(opened.decoder),"independent recording/export decoder");auto& decoder=*opened.decoder;check(decoder.info.channels==2 && decoder.info.sampleRate==48000,"stereo 48 kHz recording");std::vector<float> mono;mono.reserve(std::size_t(decoder.info.frames));std::array<float,8192> data{};
    for(std::uint64_t at=0;at<decoder.info.frames;at+=4096){const auto count=std::size_t(std::min<std::uint64_t>(4096,decoder.info.frames-at));check(decoder.read(at,count,data.data(),{}),"decode complete actual mix");for(std::size_t n=0;n<count;++n){check(std::isfinite(data[n*2]),"finite recorded PCM");mono.push_back(data[n*2]);}}
    return mono;
}
void automixPlaylist(const std::filesystem::path& dir,bool recording)
{
    auto f=std::make_unique<Fixture>(dir);auto workspace=std::make_unique<DjWorkspace>(f->dj);std::vector<std::filesystem::path> paths;std::vector<std::string> originals;
    const std::array<double,4> frequencies{220,330,440,550};for(unsigned n=0;n<4;++n){const auto path=dir/("Own title "+std::to_string(n+1)+".wav");tone(path,frequencies[n],3);paths.push_back(path);originals.push_back(fileBytes(path));}
    const auto id=playlist(*workspace,paths);check(workspace->editCollections([](auto& c){return moveDjTrack(c.playlists.front().tracks,3,1);}),"playlist order zero-three-one-two");
    check(workspace->collections().queue.empty() && !workspace->automix().start() && workspace->automix().status().reason=="empty_queue","reproduced playlist selection cannot imply a nonempty queue");
    check(workspace->savePlaylist(id,dir/"Four tracks.odplaylist"),"save independent source playlist");waitPlaylist(*workspace);check(workspace->status().phase==DjJobPhase::complete,"playlist file published");workspace.reset();workspace=std::make_unique<DjWorkspace>(f->dj);check(workspace->openPlaylist(dir/"Four tracks.odplaylist"),"reopen playlist without full DJ session");waitPlaylist(*workspace);const auto reopened=workspace->status().playlistId;check(workspace->queuePlaylist(reopened),"explicitly copy whole reopened playlist");
    const std::array<unsigned,4> order{0,3,1,2};std::set<std::uint64_t> ids;for(unsigned n=0;n<4;++n){check(workspace->collections().queue[n].path==paths[order[n]],"queue uses complete original playlist order");check(ids.insert(workspace->collections().queue[n].id).second,"queue entry IDs are unique");}
    check(!workspace->automix().start() && workspace->automix().status().reason=="audio_not_ready","start gives concrete missing-device reason");f->dj.setActive(false);check(!workspace->automix().start() && workspace->automix().status().reason=="dj_mode_required","start gives concrete mode reason");f->dj.setActive(true);f->engine.setAudioOutputCount(2,true);f->block(false);
    check(workspace->editCollections([](auto& c){c.automix.profile=DjTransitionProfile::simpleFade;c.automix.secondsMode=true;c.automix.seconds=.3;c.automix.matchTempo=false;c.automix.beatSync=false;return true;}),"bounded transition settings");
    const auto recorded=dir/"actual-master.wav";
    if(recording){check(f->dj.startRecording(recorded),"start actual master recorder");for(unsigned n=0;n<5000 && f->dj.recordingStatus().phase==RecordingPhase::opening;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));check(f->dj.recordingStatus().phase==RecordingPhase::ready,"record writer ready");}
    auto& controller=workspace->automix();check(controller.start(),"start queue after explicit playlist handoff");const auto baseline=realtimeAllocations.load(),violations=diagnostics::realtimeViolations();std::set<std::filesystem::path> played;double peak{},worst{};unsigned transitions{};
    for(unsigned n=0;n<20000 && controller.status().phase!=DjAutomixPhase::complete;++n)
    {
        workspace->tick();const auto status=controller.status();transitions=std::max(transitions,status.completedTransitions);played.insert(status.currentPath);check(status.phase!=DjAutomixPhase::failed && status.phase!=DjAutomixPhase::paused,"actual automix stays live");
        const auto decks=f->dj.status();for(unsigned deck=0;deck<2;++deck)if(decks.decks[deck].playing && !decks.decks[deck].ended && decks.decks[deck].track && decks.decks[deck].positionSeconds<decks.decks[deck].track->duration-.03)check(f->dj.waitForBuffered(deck,512,1000),"worker feeds current deck outside callback");
        const auto start=std::chrono::steady_clock::now();f->block(false);worst=std::max(worst,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());for(float value:f->l)peak=std::max(peak,double(std::abs(value)));std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(controller.status().phase==DjAutomixPhase::complete && transitions==3 && played.size()==4,"four playlist tracks complete exactly three actual fades");check(peak>.05 && peak<.4,"non-silent bounded master");check(realtimeAllocations.load()==baseline && diagnostics::realtimeViolations()==violations,"metered automix callback has no heap or I/O");std::cout<<"playlist_transitions="<<transitions<<" callback_ms="<<worst<<" master_peak="<<peak<<'\n';check(worst<512000./48000,"metered four-track callback meets unchanged actual deadline");
    if(recording)
    {
        f->dj.stopRecording();f->dj.waitForRecording();check(f->dj.recordingStatus().phase==RecordingPhase::complete,"actual master recording finalized");const auto pcm=readMix(recorded);check(pcm.size()>10*48000 && pcm.size()<13*48000,"recording contains entire four-track mix");
        for(unsigned n=0;n<4;++n){const auto at=std::size_t((1.2+n*2.7)*48000);check(at+12000<pcm.size(),"recorded title inspection window");std::vector<float> segment(pcm.begin()+at,pcm.begin()+at+12000);check(std::abs(measuredPitch(segment)-frequencies[order[n]])<2,"independent PCM readback confirms each title in saved order");}
        for(const auto format:{AudioExportFormat::wave,AudioExportFormat::flac})
        {AudioExportOptions options;options.format=format;options.path=dir/(format==AudioExportFormat::wave?"mix-export.wav":"mix-export.flac");options.sampleRate=48000;options.encoding=WaveEncoding::pcm24;const auto result=exportDjMix(recorded,options);check(result.ok,"export actual recording to WAV and FLAC");const auto exported=readMix(options.path);check(exported.size()==pcm.size(),"export preserves complete recorded length");double error{};for(std::size_t n=0;n<pcm.size();++n)error=std::max(error,double(std::abs(exported[n]-pcm[n])));check(error<2e-6,"WAV/FLAC readback matches actual recording PCM");}
    }
    for(unsigned n=0;n<4;++n)check(fileBytes(paths[n])==originals[n],"full playlist playback and export preserve every source byte");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"case directory");const std::string mode=argv[1];const auto dir=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(dir);
        if(mode=="meter_math")meterMath();else if(mode=="meter_engine" || mode=="meter_realtime")meterEngine(dir,mode=="meter_realtime");else if(mode=="playlist_files" || mode=="playlist_invalid")playlistFiles(dir,mode);else if(mode=="playlist_workspace" || mode=="playlist_policy" || mode=="playlist_identity")workspaceFiles(dir,mode);else if(mode=="playlist_automix" || mode=="playlist_record")automixPlaylist(dir,mode=="playlist_record");else throw std::runtime_error("unknown phase5d case");
        std::cout<<"PASS phase5d "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}

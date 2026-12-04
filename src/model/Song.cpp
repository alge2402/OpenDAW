#include <opendaw/model/ProjectState.h>

#include <cmath>
#include <limits>
#include <unordered_set>
#include <set>
#include <algorithm>

namespace opendaw::model
{
static bool validText(const std::string& name,std::size_t limit) noexcept
{
    if (name.empty() || name.size() > limit) return false;
    bool nonSpace = false;
    // Validate UTF-8 scalar values, rejecting control characters and overlong encodings.
    for (std::size_t i = 0; i < name.size();)
    {
        const auto first = static_cast<unsigned char>(name[i++]);
        if (first < 32 || first == 127) return false;
        nonSpace = nonSpace || first != ' ';
        if (first < 128) continue;
        int extra = first >= 0xc2 && first <= 0xdf ? 1
                  : first >= 0xe0 && first <= 0xef ? 2
                  : first >= 0xf0 && first <= 0xf4 ? 3 : -1;
        if (extra < 0 || i + static_cast<std::size_t>(extra) > name.size()) return false;
        std::uint32_t code = first & (0x7f >> (extra + 1));
        for (int j = 0; j < extra; ++j)
        {
            const auto next = static_cast<unsigned char>(name[i++]);
            if ((next & 0xc0) != 0x80) return false;
            code = (code << 6) | (next & 0x3f);
        }
        if ((extra == 1 && code < 0x80) || (extra == 2 && code < 0x800)
            || (extra == 3 && code < 0x10000) || code > 0x10ffff
            || (code >= 0xd800 && code <= 0xdfff) || (code >= 0x80 && code <= 0x9f)) return false;
    }
    return nonSpace;
}
bool validName(const std::string& name) noexcept{return validText(name,maxNameBytes);}
bool validSourcePath(const std::string& path) noexcept{return validText(path,maxSourcePathBytes);}
std::optional<Tick> audioDurationTicks(std::uint64_t frames,std::uint32_t rate,double tempo) noexcept
{
    if(!frames || rate<1 || rate>384000 || !std::isfinite(tempo) || tempo<20 || tempo>400)return {};
    const auto ticks=std::ceil(static_cast<long double>(frames)/rate*tempo*16.0L-1.0e-9L);
    if(ticks<1 || ticks>maxTimelineTicks)return {};return static_cast<Tick>(ticks);
}

bool validTimeSignature(TimeSignature meter) noexcept
{
    return meter.numerator >= 1 && meter.numerator <= 32 && meter.denominator >= 1
        && meter.denominator <= 32 && (meter.denominator & (meter.denominator - 1)) == 0;
}
Tick ticksPerBeat(TimeSignature meter) noexcept
{
    return validTimeSignature(meter) ? ticksPerQuarter * 4 / meter.denominator : 0;
}
Tick ticksPerBar(TimeSignature meter) noexcept { return ticksPerBeat(meter) * meter.numerator; }

std::optional<Tick> toTicks(MusicalPosition position, TimeSignature meter) noexcept
{
    const auto beatTicks = ticksPerBeat(meter);
    const auto barTicks = ticksPerBar(meter);
    if (barTicks == 0 || position.bar < 1 || position.bar > maxTimelineTicks / barTicks + 1
        || position.beat < 1 || position.beat > meter.numerator
        || position.tick < 0 || position.tick >= beatTicks) return {};
    const auto result = (position.bar - 1) * barTicks + (position.beat - 1) * beatTicks + position.tick;
    if (result > maxTimelineTicks) return {};
    return result;
}

MusicalPosition fromTicks(Tick ticks, TimeSignature meter) noexcept
{
    if (ticks < 0 || ticks > maxTimelineTicks || !validTimeSignature(meter)) return { 0, 0, 0 };
    const auto beatTicks = ticksPerBeat(meter);
    const auto barTicks = ticksPerBar(meter);
    return { ticks / barTicks + 1, static_cast<int>((ticks % barTicks) / beatTicks + 1),
             static_cast<int>(ticks % beatTicks) };
}

bool validClipRange(MusicalPosition position, Tick length, TimeSignature meter) noexcept
{
    const auto start = toTicks(position, meter);
    return start && length > 0 && length <= maxTimelineTicks - *start;
}

std::size_t clipCount(const ProjectState& project) noexcept
{
    std::size_t count = 0;
    for (const auto& track : project.tracks) count += track.clips.size()+track.audioClips.size()+track.instances.size();
    for(const auto& p:project.patterns)count+=p.lanes.size();
    return count;
}

bool validKeyboardPerformance(const KeyboardPerformance& k,const std::vector<Track>& tracks) noexcept
{
    if(!validName(k.name) || k.zones.size()>maxKeyboardZones)return false;
    for(std::size_t i=0;i<k.zones.size();++i)
    {
        const auto& z=k.zones[i];
        if(!z.id || !validName(z.name) || z.low<0 || z.high>127 || z.low>z.high
            || z.octave<-4 || z.octave>4 || z.transpose<-48 || z.transpose>48
            || z.velocityLow<1 || z.velocityHigh>127 || z.velocityLow>z.velocityHigh
            || unsigned(z.curve)>3 || z.velocityGain<1 || z.velocityGain>200 || z.fixedVelocity<1 || z.fixedVelocity>127
            || z.inputChannel<0 || z.inputChannel>16 || z.outputChannel<0 || z.outputChannel>16
            || !std::isfinite(z.volume) || z.volume<0 || z.volume>2 || !std::isfinite(z.pan) || z.pan<-1 || z.pan>1)return false;
        if(std::none_of(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==z.trackId && t.kind==TrackKind::midi;}))return false;
        for(std::size_t j=0;j<i;++j)if(k.zones[j].id==z.id || k.zones[j].trackId==z.trackId)return false;
    }
    return true;
}
int keyboardVelocity(const KeyboardZone& z,int velocity) noexcept
{
    if(velocity<z.velocityLow || velocity>z.velocityHigh)return 0;
    double v=velocity/127.0;
    if(z.curve==VelocityCurve::soft)v=std::sqrt(v);
    else if(z.curve==VelocityCurve::hard)v*=v;
    else if(z.curve==VelocityCurve::fixed)v=z.fixedVelocity/127.0;
    return std::clamp(int(std::lround(v*127*z.velocityGain/100.0)),1,127);
}
bool validProject(const ProjectState& project)
{
    if(!validProjectIdentity(project.identity))return false;
    if(!project.clusterCheckpoints.empty())
    {
        if(project.identity.type!=ProjectType::cluster || !projectUuid(project.clusterSaveRevision) || project.clusterCheckpoints.size()!=project.identity.participants.size())return false;
        std::vector<std::string> nodes;std::size_t bytes{};
        for(const auto& c:project.clusterCheckpoints)
        {
            if(!projectUuid(c.nodeId) || c.sha256.size()!=64 || c.sha256.find_first_not_of("0123456789abcdef")!=c.sha256.npos || c.data.empty() || c.data.size()>maxClusterCheckpointBytes || c.assets.size()>1024*1024)return false;
            bytes+=c.data.size()+c.assets.size();if(bytes>maxClusterCheckpointTotal)return false;nodes.push_back(c.nodeId);
        }
        auto expected=project.identity.participants;std::sort(nodes.begin(),nodes.end());std::sort(expected.begin(),expected.end());if(nodes!=expected)return false;
    }
    else if(!project.clusterSaveRevision.empty())return false;
    if(!validKeyboardPerformance(project.keyboard,project.tracks))return false;
    const auto& a=project.arranger;
    if(a.low<0||a.high>127||a.low>a.high||a.inputChannel<0||a.inputChannel>16||a.variation<0||a.variation>3||!std::isfinite(a.volume)||a.volume<0||a.volume>1)return false;
    if(!a.style.id.empty())
    {
        if(!validArrangerStyle(a.style))return false;
        for(std::size_t i=0;i<a.style.parts.size();++i)
        {
            const auto& part=a.parts[i];if(!std::isfinite(part.volume)||part.volume<0||part.volume>2||!std::isfinite(part.pan)||part.pan<-1||part.pan>1)return false;
            if(!part.trackId){if(part.enabled)return false;continue;}
            if(std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==part.trackId&&t.kind==TrackKind::midi;}))return false;
            for(std::size_t j=0;j<i;++j)if(a.parts[j].trackId==part.trackId)return false;
            for(const auto& z:project.keyboard.zones)if(z.trackId==part.trackId)return false;
        }
    }
    if (!validSongMetadata(project.songMetadata) || !validSongRegion(project.songRegion) || !validName(project.name) || !std::isfinite(project.tempoBpm) || project.tempoBpm < 20.0
        || project.tempoBpm > 400.0 || !validTimeSignature(project.timeSignature)
        || project.tracks.size() > maxTracks || clipCount(project) > maxClips || audioClipCount(project)>maxAudioClips || noteCount(project) > maxSongNotes || project.nextId == 0) return false;
    std::unordered_set<ObjectId> ids;
    if(project.midiImports.size()>maxMidiImports)return false;
    std::size_t importEvents=0,importBytes=0;
    for(const auto& info:project.midiImports)
    {
        if(!validSourcePath(info.filename) || info.format>1 || !info.sourceTracks || info.sourceTracks>maxTracks
           || (info.format==0 && info.sourceTracks!=1) || !info.ppq || info.ppq>32767 || info.channelMask>65535
           || info.offset<0 || info.offset>maxTimelineTicks || info.tracks.size()>maxTracks)return false;
        std::unordered_set<ObjectId> references;
        for(auto id:info.tracks)if(!id || id>=project.nextId || !references.insert(id).second)return false;
        importBytes+=info.filename.size();importEvents+=info.events.size();
        if(importEvents>maxImportMetaEvents)return false;
        for(const auto& e:info.events)
        {
            if(!e.track || e.track>info.sourceTracks || e.tick<0 || e.tick>(maxTimelineTicks*32767/960+32767)
               || (e.type<1 || (e.type>9 && e.type!=0x51 && e.type!=0x58)) || e.payload.size()>maxMidiPayload)return false;
            if(e.type==0x51 && (e.payload.size()!=3 || (e.payload[0]|e.payload[1]|e.payload[2])==0))return false;
            if(e.type==0x58 && (e.payload.size()!=4 || !e.payload[0]))return false;
            importBytes+=e.payload.size();
        }
        if(importBytes>maxImportMetadataBytes)return false;
    }
    for(const auto& z:project.keyboard.zones)if(!z.id || z.id>=project.nextId || !ids.insert(z.id).second)return false;
    const auto unique = [&](ObjectId id) { return id != 0 && id < project.nextId && ids.insert(id).second; };
    if(!validTimecodeRate(project.timecodeFps) || project.markers.size()>maxSongMarkers)return false;
    Tick markerTick=-1;ObjectId markerId=0;
    for(const auto& m:project.markers)
    {
        if(!unique(m.id) || !validName(m.name) || m.tick<0 || m.tick>maxTimelineTicks
           || m.tick<markerTick || (m.tick==markerTick && m.id<=markerId))return false;
        markerTick=m.tick;markerId=m.id;
    }
    if (!validMasterValue(MasterParameter::volume,project.master.volume)
        || !validMasterValue(MasterParameter::pan,project.master.pan)
        || project.master.effects.size() > maxMasterEffects) return false;
    for (const auto& effect : project.master.effects)
        if (!unique(effect.id) || !validName(effect.name) || !validName(effect.identifier)) return false;
    for (std::size_t lane=0; lane<2; ++lane)
    {
        const auto& points = project.master.automation[lane].points;
        if (points.size() > maxAutomationPointsPerCurve) return false;
        Tick previous = -1;
        for (const auto& point : points)
        {
            if (!validAutomationShape(point.curveType,point.curveAmount) || !unique(point.id) || point.tick <= previous || point.tick > maxTimelineTicks
                || !validMasterValue(static_cast<MasterParameter>(lane),point.value)) return false;
            previous = point.tick;
        }
    }
    if(static_cast<unsigned>(project.master.automationMode)>2 || project.mixerLayout.height<180 || project.mixerLayout.height>900)return false;
    std::size_t automationPoints=0;
    for(const auto& c:project.master.automation)automationPoints+=c.points.size();
    for(const auto& t:project.tracks)
    {
        if(static_cast<unsigned>(t.automationMode)>2 || (t.colour && (t.colour>>24)!=255) || t.effects.size()>maxMasterEffects)return false;
        for(const auto& e:t.effects)if(!unique(e.id) || !validName(e.name) || !validName(e.identifier))return false;
        for(std::size_t lane=0;lane<3;++lane)
        {
            const auto& c=t.automation[lane];if(c.points.size()>maxAutomationPointsPerCurve)return false;
            automationPoints+=c.points.size();Tick previous=-1;
            for(const auto& a:c.points){if(!validAutomationShape(a.curveType,a.curveAmount) || (lane==2 && a.curveType!=AutomationCurveType::linear) || !unique(a.id) || a.tick<=previous || a.tick>maxTimelineTicks || !validAutomationValue(static_cast<AutomationTarget>(lane),a.value))return false;previous=a.tick;}
        }
    }
    if(project.plugins.size()>maxPluginSlots)return false;
    std::unordered_set<ObjectId> pluginIds,instrumentChannels;
    std::size_t pluginBytes=0;
    for(const auto& p:project.plugins)
    {
        if(!p.classId.empty() && (p.classId.size()!=32 || !std::all_of(p.classId.begin(),p.classId.end(),[](char c){return (c>='0' && c<='9') || (c>='A' && c<='F');})))return false;
        if(p.midiTranspose < -48 || p.midiTranspose > 48 || (!p.instrument && p.midiTranspose))return false;
        if(!pluginIds.insert(p.id).second || !validPluginDescription(p.description) || p.description.instrument!=p.instrument
            || p.inputs!=(p.instrument?0:1) && p.inputs!=(p.instrument?0:2) || p.outputs<1 || p.outputs>2
            || p.state.size()>maxPluginStateBytes || (pluginBytes+=p.state.size())>maxSongPluginStateBytes
            || pluginStateCrc(p.state)!=p.stateCrc || p.parameters.size()>maxStoredPluginParameters)return false;
        const Track* track=nullptr;for(const auto& t:project.tracks)if(t.id==p.channel)track=&t;
        if(p.channel && !track)return false;
        if(p.instrument){if(!track || track->kind!=TrackKind::midi || !instrumentChannels.insert(p.channel).second || !unique(p.id))return false;}
        else {const auto& effects=track?track->effects:project.master.effects;if(std::none_of(effects.begin(),effects.end(),[&](const auto& e){return e.id==p.id;}))return false;}
        std::unordered_set<std::string> parameters;
        for(const auto& a:p.parameters)
        {
            if(!validName(a.id) || !validName(a.name) || !parameters.insert(a.id).second || !std::isfinite(a.value) || a.value<0 || a.value>1 || a.automation.points.size()>maxAutomationPointsPerCurve)return false;
            Tick previous=-1;automationPoints+=a.automation.points.size();
            for(const auto& point:a.automation.points){if(!validAutomationShape(point.curveType,point.curveAmount) || !unique(point.id) || point.tick<=previous || point.tick>maxTimelineTicks || !std::isfinite(point.value) || point.value<0 || point.value>1)return false;previous=point.tick;}
        }
    }
    if(automationPoints>maxSongAutomationPoints)return false;
    if(std::count_if(project.tracks.begin(),project.tracks.end(),[](const auto& t){return t.kind==TrackKind::clusterHost && t.clusterPlayback.mode==ClusterPlaybackMode::live;})>16)return false;
    if(!validMaps(project) || midiEventCount(project)>maxSongMidiEvents || midiPayloadBytes(project)>maxSongMidiBytes)return false;
    for (const auto& track : project.tracks)
    {
        if(!validClusterAssignment(track.cluster))return false;
        if(track.kind!=TrackKind::clusterHost && track.cluster!=ClusterAssignment{})return false;
        if(!validClusterMasterLink(track.clusterMaster))return false;
        if(static_cast<unsigned>(track.clusterPlayback.mode)>2 || track.clusterPlayback!=ClusterPlayback{} && track.kind!=TrackKind::clusterHost && track.kind!=TrackKind::submix)return false;
        if(track.clusterPlayback.rendered)
        {
            const auto& r=*track.clusterPlayback.rendered;const auto hash=[](const std::string& s){return s.size()==64 && std::all_of(s.begin(),s.end(),[](char c){return c>='0' && c<='9' || c>='a' && c<='f';});};
            if(!unique(r.id) || !validSourcePath(r.path) || !hash(r.hash) || !hash(r.sourceDigest) || !r.bytes || r.bytes>(512ull<<20) || !r.frames || r.frames>(512ull<<20)/8 || (r.sampleRate!=44100 && r.sampleRate!=48000 && r.sampleRate!=96000) || r.channels!=2)return false;
        }
        if(!track.clusterMaster.id.empty())
        {
            if(track.clusterMaster.worker ? track.kind!=TrackKind::submix : track.kind!=TrackKind::clusterHost || track.clusterMaster.masterTrack!=track.id || track.cluster.mode!=ClusterExecution::worker || track.cluster.nodeId!=track.clusterMaster.workerNode)return false;
            if(std::count_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.clusterMaster.id==track.clusterMaster.id;})!=1)return false;
        }
        if(track.kind==TrackKind::clusterHost && (track.submixId || track.clusterHostId || !track.clips.empty() || !track.audioClips.empty() || !track.instances.empty() || track.instrument!=InstrumentState{} || !track.effects.empty() || track.mixer.solo))return false;
        if(track.clusterHostId && ((track.kind!=TrackKind::audio && track.kind!=TrackKind::midi && track.kind!=TrackKind::submix) || std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& host){return host.id==track.clusterHostId && host.kind==TrackKind::clusterHost;})))return false;
        if(track.submixCollapsed && track.kind!=TrackKind::submix && track.kind!=TrackKind::clusterHost)return false;
        if(track.kind==TrackKind::submix && (!track.clips.empty() || !track.audioClips.empty() || !track.instances.empty() || track.instrument!=InstrumentState{}))return false;
        if(track.submixId && (track.submixId==track.id || std::none_of(project.tracks.begin(),project.tracks.end(),[&](const auto& g){return g.id==track.submixId && g.kind==TrackKind::submix;}) || trackDescendsFrom(project,track.submixId,track.id)))return false;
        if(track.arrangerControlData&&track.kind!=TrackKind::midi)return false;
        if(track.midiTranspose < -48 || track.midiTranspose > 48 || (track.kind!=TrackKind::midi && track.midiTranspose))return false;
        if (!unique(track.id) || !validName(track.name) || !validMixer(track.mixer)
            || (track.kind != TrackKind::audio && track.kind != TrackKind::midi && track.kind != TrackKind::submix && track.kind != TrackKind::clusterHost)
            || (track.kind == TrackKind::audio && !track.clips.empty()) || (track.kind==TrackKind::midi && !track.audioClips.empty())) return false;
        for (const auto& clip : track.clips)
        {
            if (!unique(clip.id) || !validName(clip.name)
                || !validClipRange(clip.position, clip.lengthTicks, project.timeSignature) || clip.notes.size() > maxNotesPerClip) return false;
            if(clip.contentLengthTicks<0 || clip.sourceOffsetTicks<0 || model::midiContentTicks(clip)>maxTimelineTicks || model::midiContentTicks(clip)<clip.lengthTicks || clip.sourceOffsetTicks>model::midiContentTicks(clip)-clip.lengthTicks)return false;
            if(clip.endOfTrackTick && (*clip.endOfTrackTick<0 || *clip.endOfTrackTick>model::midiContentTicks(clip)))return false;
            for (const auto& note : clip.notes)
                if (!unique(note.id) || !validMidiNote(note,midiContentTicks(clip))) return false;
            if(clip.events.size()>maxMidiEventsPerClip)return false;
            std::size_t bytes=0;for(const auto& e:clip.events){if(!unique(e.id) || !validMidiEvent(e,midiContentTicks(clip)))return false;bytes+=e.payload.size();}
            if(bytes>maxClipMidiBytes)return false;
        }
        for(const auto& clip:track.audioClips)
        {
            if(clip.mediaHash.empty()?clip.mediaBytes!=0:clip.mediaHash.size()!=64 || !clip.mediaBytes || clip.mediaBytes>(512ull<<20) || !std::all_of(clip.mediaHash.begin(),clip.mediaHash.end(),[](char c){return c>='0' && c<='9' || c>='a' && c<='f';}))return false;
            const auto length=audioDurationTicks(project,clip.position,audioClipFrames(clip),clip.sourceSampleRate);
            if(!unique(clip.id) || !validName(clip.name) || !validSourcePath(clip.sourcePath)
                || (clip.sourceChannels!=1 && clip.sourceChannels!=2) || !length || *length!=clip.lengthTicks
                || clip.sourceOffsetFrames>=clip.sourceFrames || audioClipFrames(clip)>clip.sourceFrames-clip.sourceOffsetFrames
                || !std::isfinite(clip.gain) || clip.gain<0 || clip.gain>16
                || !validClipRange(clip.position,clip.lengthTicks,project.timeSignature))return false;
        }
    }
    if(project.patterns.size()>maxPatterns || project.groups.size()>maxGroups || instanceCount(project)>maxPatternInstances)return false;
    auto midiTrack=[&](ObjectId id){return std::any_of(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==id && t.kind==TrackKind::midi;});};
    for(const auto& group:project.groups)
    {
        if(!unique(group.id) || !validName(group.name) || group.slots.size()>maxSoundSlots)return false;
        std::unordered_set<ObjectId> routes;
        for(const auto& slot:group.slots)if(!unique(slot.id) || !validName(slot.name) || !midiTrack(slot.trackId) || !routes.insert(slot.trackId).second || slot.pitch<0 || slot.pitch>127 || slot.channel<1 || slot.channel>16)return false;
    }
    for(const auto& pattern:project.patterns)
    {
        if(!unique(pattern.id) || !validName(pattern.name) || pattern.lengthTicks<1 || pattern.lengthTicks>maxTimelineTicks || !validStepTicks(pattern.stepTicks) || pattern.lanes.size()>maxPatternLanes)return false;
        const Group* group=nullptr;
        if(pattern.groupId){for(const auto& g:project.groups)if(g.id==pattern.groupId)group=&g;if(!group)return false;}
        std::unordered_set<ObjectId> routes;
        for(const auto& lane:pattern.lanes)
        {
            const auto& c=lane.sequence;
            if(lane.stepPitch<0 || lane.stepPitch>127 || lane.stepChannel<1 || lane.stepChannel>16 || !midiTrack(lane.trackId) || !routes.insert(lane.trackId).second || (group && std::none_of(group->slots.begin(),group->slots.end(),[&](const auto& slot){return slot.trackId==lane.trackId;})))return false;
            if(!unique(c.id) || !validName(c.name) || c.position!=MusicalPosition{} || c.lengthTicks!=pattern.lengthTicks || c.notes.size()>maxNotesPerClip || c.events.size()>maxMidiEventsPerClip || (c.endOfTrackTick && (*c.endOfTrackTick<0 || *c.endOfTrackTick>c.lengthTicks)))return false;
            for(const auto& n:c.notes)if(!unique(n.id) || !validMidiNote(n,c.lengthTicks))return false;
            std::size_t bytes=0;for(const auto& e:c.events){if(!unique(e.id) || !validMidiEvent(e,c.lengthTicks))return false;bytes+=e.payload.size();}if(bytes>maxClipMidiBytes)return false;
        }
    }
    for(const auto& track:project.tracks)
    {
        if(track.kind!=TrackKind::midi && !track.instances.empty())return false;
        for(const auto& instance:track.instances)
            if(!unique(instance.id) || !validClipRange(instance.position,instance.lengthTicks,project.timeSignature) || std::none_of(project.patterns.begin(),project.patterns.end(),[&](const auto& p){return p.id==instance.patternId;}))return false;
    }
    if(project.soundFonts.size()>maxSoundFonts || project.scenes.size()>maxScenes || static_cast<unsigned>(project.launchQuantization)>3)return false;
    for(const auto& font:project.soundFonts)if(!unique(font.id) || !validName(font.name) || !validSourcePath(font.path) || (!font.hostId.empty() || !font.contentHash.empty()) && (!projectUuid(font.hostId) || font.contentHash.size()!=64 || font.contentHash.find_first_not_of("0123456789abcdef")!=font.contentHash.npos))return false;
    std::size_t fontTracks=0,samplerTracks=0;
    for(const auto& t:project.tracks)
    {
        const auto& i=t.instrument;if(i.bank<0 || i.bank>16383 || i.program<0 || i.program>127)return false;
        if(i.kind==InstrumentKind::soundFont){if(t.kind!=TrackKind::midi || ++fontTracks>maxSoundFontTracks || std::none_of(project.soundFonts.begin(),project.soundFonts.end(),[&](const auto& f){return f.id==i.soundFontId;}))return false;}
        else if(i.kind==InstrumentKind::sampler){if(t.kind!=TrackKind::midi || ++samplerTracks>maxSamplerTracks || i.soundFontId || i.bank || i.program || !validSampler(i.sampler))return false;}
        else if(i.kind!=InstrumentKind::sine || i.soundFontId || i.bank || i.program)return false;
        if(i.kind!=InstrumentKind::sampler && i.sampler!=SamplerSettings{})return false;
    }
    std::size_t slots=0;
    for(const auto& scene:project.scenes)
    {
        if(!unique(scene.id) || !validName(scene.name) || scene.slots.size()>maxSceneSlots || (slots+=scene.slots.size())>maxSessionSlots)return false;
        std::unordered_set<ObjectId> routes;
        for(const auto& slot:scene.slots)
        {
            if(!unique(slot.id) || !routes.insert(slot.trackId).second || !midiTrack(slot.trackId))return false;
            const auto a=std::find_if(project.patterns.begin(),project.patterns.end(),[&](const auto& p){return p.id==slot.patternId;});
            if(a==project.patterns.end() || std::none_of(a->lanes.begin(),a->lanes.end(),[&](const auto& l){return l.trackId==slot.trackId;}))return false;
        }
    }
    return validPatternPlaybackBudget(project);
}

namespace
{
template<class S> bool validSamplerSample(const S& s) noexcept
{
    if(s.rootKey<0 || s.rootKey>127 || s.semitones<-48 || s.semitones>48 || !std::isfinite(s.gain) || s.gain<0 || s.gain>2 || static_cast<unsigned>(s.mode)>1)return false;
    if(s.path.empty())return s.frames==0 && s.sampleRate==0 && s.channels==0 && !s.loop && s.loopStart==0 && s.loopEnd==0;
    if(!validSourcePath(s.path) || s.frames<2 || s.sampleRate<1 || s.sampleRate>384000 || s.channels<1 || s.channels>2 || s.frames>maxSamplerDecodedBytes/(s.channels*sizeof(float)))return false;
    if(s.loopStart>=s.frames || s.loopEnd>s.frames || s.loopEnd<s.loopStart+2)return false;
    return !s.loop || s.mode==SamplerMode::gate;
}
}
bool samplerNeedsPhaseCFormat(const SamplerSettings& s) noexcept
{
 auto needed=[](const auto& z){if(z.channels && z.frames>(64ull*1024*1024)/(z.channels*sizeof(float)))return true;const auto dot=z.path.find_last_of('.');if(dot==std::string::npos)return false;auto equal=[&](const char* ext){std::size_t n=dot;for(;*ext;++ext,++n)if(n>=z.path.size() || (z.path[n]>='A' && z.path[n]<='Z'?z.path[n]+32:z.path[n])!=*ext)return false;return n==z.path.size();};return equal(".aif") || equal(".aiff") || equal(".aifc") || equal(".flac") || equal(".mp3") || equal(".ogg") || equal(".oga");};
 if(needed(s))return true;for(const auto& z:s.zones)if(needed(z))return true;return false;
}
bool validSamplerZone(const SamplerZone& z) noexcept
{
    return z.id && validSamplerSample(z) && z.keyLow>=0 && z.keyLow<=z.keyHigh && z.keyHigh<=127
        && z.velocityLow>=1 && z.velocityLow<=z.velocityHigh && z.velocityHigh<=127
        && std::isfinite(z.pan) && z.pan>=-1 && z.pan<=1 && std::isfinite(z.fineTune) && z.fineTune>=-100 && z.fineTune<=100
        && z.roundRobinGroup>=0 && z.roundRobinGroup<=static_cast<int>(maxSamplerRoundRobinGroups) && z.variant>=0 && z.variant<=127 && z.priority>=-128 && z.priority<=127;
}
bool validSampler(const SamplerSettings& s) noexcept
{
    if(!validSamplerSample(s) || s.voices<1 || s.voices>static_cast<int>(maxSamplerVoices) || s.zones.size()>maxSamplerZones || !s.nextZoneId || static_cast<unsigned>(s.overlap)>2)return false;
    for(std::size_t i=0;i<s.zones.size();++i)
    {
        const auto& z=s.zones[i];if(!validSamplerZone(z) || z.id>=s.nextZoneId || (s.drumkit && z.keyLow!=z.keyHigh))return false;
        for(std::size_t j=0;j<i;++j)if(s.zones[j].id==z.id)return false;
    }
    return true;
}
SamplerZone legacySamplerZone(const SamplerSettings& s)
{
    SamplerZone z;z.id=1;z.path=s.path;z.frames=s.frames;z.loopStart=s.loopStart;z.loopEnd=s.loopEnd;z.loadSerial=s.loadSerial;
    z.sampleRate=s.sampleRate;z.channels=s.channels;z.rootKey=s.rootKey;z.semitones=s.semitones;z.gain=s.gain;z.mode=s.mode;z.loop=s.loop;return z;
}

bool validClusterMasterLink(const ClusterMasterLink& link)
{
    if(link.id.empty())return link==ClusterMasterLink{};
    const auto uuid=[](const std::string& s){return s.size()==32 && std::all_of(s.begin(),s.end(),[](char c){return c>='0' && c<='9' || c>='a' && c<='f';});};
    if(link.version!=1 || !uuid(link.id) || !uuid(link.masterNode) || !uuid(link.workerNode) || link.masterNode==link.workerNode || !link.masterTrack || link.points.size()>3*maxAutomationPointsPerCurve)return false;
    for(std::size_t i=0;i<link.points.size();++i)
    {
        const auto& p=link.points[i];const auto split=p.key.find(':');
        if(!p.localId || split!=32 || p.key.size()<34 || p.key.size()>53 || (p.key.compare(0,32,link.masterNode)!=0 && p.key.compare(0,32,link.workerNode)!=0) || p.key[33]=='0' || !std::all_of(p.key.begin()+33,p.key.end(),[](char c){return c>='0' && c<='9';}))return false;
        for(std::size_t j=0;j<i;++j)if(link.points[j].localId==p.localId || link.points[j].key==p.key)return false;
    }
    if(link.objects.size()>maxClusterObjects)return false;
    std::set<ObjectId> locals;std::set<std::string> keys;
    for(const auto& p:link.objects)
    {
        if(!p.localId || p.key.size()<34 || p.key.size()>53 || p.key[32]!=':' || (p.key.substr(0,32)!=link.masterNode && p.key.substr(0,32)!=link.workerNode) || p.key[33]=='0' || !std::all_of(p.key.begin()+33,p.key.end(),[](char c){return c>='0' && c<='9';}) || !locals.insert(p.localId).second || !keys.insert(p.key).second)return false;
    }
    return true;
}
bool trackDescendsFrom(const ProjectState& p,ObjectId track,ObjectId ancestor) noexcept
{
    for(std::size_t depth=0;depth<p.tracks.size();++depth)
    {
        ObjectId parent{};for(const auto& t:p.tracks)if(t.id==track){parent=t.submixId;break;}
        if(!parent)return false;if(parent==ancestor)return true;track=parent;
    }
    return false;
}
bool validClusterAssignment(const ClusterAssignment& a) noexcept
{
    if(a.version!=1 || static_cast<unsigned>(a.mode)>2 || (!a.displayName.empty() && !validName(a.displayName)))return false;
    if(a.mode!=ClusterExecution::worker)return a.nodeId.empty() && a.displayName.empty();
    return a.nodeId.size()==32 && std::all_of(a.nodeId.begin(),a.nodeId.end(),[](char c){return (c>='0' && c<='9') || (c>='a' && c<='f');});
}
std::size_t estimatedBytes(const ProjectState& project) noexcept
{
    std::size_t bytes = sizeof(project) + project.name.capacity() + project.tracks.capacity() * sizeof(Track)+metadataBytes(project.songMetadata);
    bytes+=project.arranger.style.parts.capacity()*sizeof(StylePart);for(const auto& part:project.arranger.style.parts)bytes+=part.name.capacity()+part.instrumentHint.capacity();for(const auto& section:project.arranger.style.sections)bytes+=section.events.capacity()*sizeof(StyleEvent);
    bytes+=project.arranger.style.description.capacity()+project.arranger.style.tags.capacity();
    bytes+=project.keyboard.zones.capacity()*sizeof(KeyboardZone);
    bytes+=project.markers.capacity()*sizeof(SongMarker);for(const auto& m:project.markers)bytes+=m.name.capacity();
    bytes+=project.midiImports.capacity()*sizeof(MidiImportInfo);
    for(const auto& info:project.midiImports){bytes+=info.filename.capacity()+info.tracks.capacity()*sizeof(ObjectId)+info.events.capacity()*sizeof(MidiSourceMeta);for(const auto& e:info.events)bytes+=e.payload.capacity();}
    bytes+=project.plugins.capacity()*sizeof(PluginSlot);
    for(const auto& p:project.plugins){bytes+=p.classId.capacity()+p.state.capacity()+p.parameters.capacity()*sizeof(PluginParameter)+p.description.key.capacity()+p.description.name.capacity()+p.description.vendor.capacity()+p.description.path.capacity()+p.description.category.capacity();for(const auto& a:p.parameters)bytes+=a.id.capacity()+a.name.capacity()+a.automation.points.capacity()*sizeof(AutomationPoint);}
    bytes += project.master.effects.capacity() * sizeof(EffectSlot);
    for (const auto& effect : project.master.effects) bytes += effect.name.capacity() + effect.identifier.capacity();
    for (const auto& curve : project.master.automation) bytes += curve.points.capacity() * sizeof(AutomationPoint);
    for (const auto& track : project.tracks)
    {
        bytes += track.cluster.nodeId.capacity()+track.cluster.displayName.capacity();
        if(track.clusterPlayback.rendered){const auto& r=*track.clusterPlayback.rendered;bytes+=r.path.capacity()+r.hash.capacity()+r.sourceDigest.capacity();}
        bytes += track.clusterMaster.id.capacity()+track.clusterMaster.masterNode.capacity()+track.clusterMaster.workerNode.capacity()+track.clusterMaster.points.capacity()*sizeof(ClusterPointIdentity);
        for(const auto& p:track.clusterMaster.points)bytes+=p.key.capacity();
        bytes+=track.clusterMaster.objects.capacity()*sizeof(ClusterPointIdentity);for(const auto& p:track.clusterMaster.objects)bytes+=p.key.capacity();
        bytes += track.name.capacity() + track.clips.capacity() * sizeof(MidiClip)+track.instrument.sampler.path.capacity();
        bytes += track.instrument.sampler.zones.capacity()*sizeof(SamplerZone);
        for(const auto& zone:track.instrument.sampler.zones)bytes+=zone.path.capacity();
        for (const auto& clip : track.clips) bytes += clip.name.capacity() + clip.notes.capacity()*sizeof(MidiNote);
        bytes+=track.audioClips.capacity()*sizeof(AudioClip);
        for(const auto& clip:track.audioClips)bytes+=clip.name.capacity()+clip.sourcePath.capacity()+clip.mediaHash.capacity();
    }
    bytes+=project.tempoMap.capacity()*sizeof(ProjectState::TempoPoint)+project.meterMap.capacity()*sizeof(ProjectState::MeterPoint);
    for(const auto& t:project.tracks)for(const auto& c:t.clips){bytes+=c.events.capacity()*sizeof(MidiEvent);for(const auto& e:c.events)bytes+=e.payload.capacity();}
    bytes+=project.patterns.capacity()*sizeof(Pattern)+project.groups.capacity()*sizeof(Group);
    for(const auto& t:project.tracks)bytes+=t.instances.capacity()*sizeof(PatternInstance);
    for(const auto& g:project.groups){bytes+=g.name.capacity()+g.slots.capacity()*sizeof(SoundSlot);for(const auto& slot:g.slots)bytes+=slot.name.capacity();}
    for(const auto& p:project.patterns){bytes+=p.name.capacity()+p.lanes.capacity()*sizeof(PatternLane);for(const auto& lane:p.lanes){const auto& c=lane.sequence;bytes+=c.name.capacity()+c.notes.capacity()*sizeof(MidiNote)+c.events.capacity()*sizeof(MidiEvent);for(const auto& e:c.events)bytes+=e.payload.capacity();}}
    bytes+=project.soundFonts.capacity()*sizeof(SoundFontReference)+project.scenes.capacity()*sizeof(Scene);
    for(const auto& f:project.soundFonts)bytes+=f.name.capacity()+f.path.capacity();
    for(const auto& scene:project.scenes)bytes+=scene.name.capacity()+scene.slots.capacity()*sizeof(SceneSlot);
    for(const auto& t:project.tracks){for(const auto& c:t.automation)bytes+=c.points.capacity()*sizeof(AutomationPoint);bytes+=t.effects.capacity()*sizeof(EffectSlot);for(const auto& e:t.effects)bytes+=e.name.capacity()+e.identifier.capacity();}
    return bytes;
}

bool validMasterParameter(MasterParameter parameter) noexcept
{
    return parameter == MasterParameter::volume || parameter == MasterParameter::pan;
}
bool validMasterValue(MasterParameter parameter, double value) noexcept
{
    return validMasterParameter(parameter) && std::isfinite(value)
        && (parameter == MasterParameter::volume ? value >= 0.0 && value <= 2.0 : value >= -1.0 && value <= 1.0);
}
bool validMixer(const MixerState& mixer) noexcept
{
    return validMasterValue(MasterParameter::volume,mixer.volume) && validMasterValue(MasterParameter::pan,mixer.pan);
}
bool validNote(const NoteData& note, Tick clipLength) noexcept
{
    return clipLength > 0 && clipLength <= maxTimelineTicks && note.pitch >= 0 && note.pitch <= 127
        && note.velocity >= 1 && note.velocity <= 127 && note.channel >= 1 && note.channel <= 16
        && note.startTick >= 0 && note.startTick < clipLength && note.lengthTicks > 0
        && note.lengthTicks <= clipLength-note.startTick;
}
std::optional<Tick> quantizedStart(Tick start,Tick length,Tick clipLength,Tick grid) noexcept
{
    if (grid < 1 || grid > maxTimelineTicks || !validNote({60,start,length,100,1},clipLength)) return {};
    const auto nearest=((start+grid/2)/grid)*grid; // Ties advance. Tick ranges keep arithmetic bounded.
    const auto lastFitting=((clipLength-length)/grid)*grid;
    return std::min(nearest,lastFitting);
}
std::size_t noteCount(const ProjectState& project) noexcept
{
    std::size_t count=0;
    forEachSequence(project,[&](const auto& c){count+=c.notes.size();});
    return count;
}
std::size_t instanceCount(const ProjectState& p) noexcept{std::size_t n=0;for(const auto& t:p.tracks)n+=t.instances.size();return n;}
bool validStepTicks(Tick tick) noexcept{return tick==960 || tick==480 || tick==240 || tick==120;}
std::size_t audioClipCount(const ProjectState& project) noexcept
{
    std::size_t count=0;for(const auto& track:project.tracks)count+=track.audioClips.size();return count;
}
}

namespace opendaw::model {
MidiClip visibleMidiClip(const MidiClip& source)
{
    auto c=source;const auto first=source.sourceOffsetTicks,last=first+source.lengthTicks;
    std::erase_if(c.notes,[&](auto& n){const auto a=std::max(n.startTick,first),b=std::min(n.startTick+n.lengthTicks,last);if(b<=a)return true;n.startTick=a-first;n.lengthTicks=b-a;return false;});
    std::erase_if(c.events,[&](auto& e){if(e.tick<first || e.tick>=last)return true;e.tick-=first;return false;});
    if(c.endOfTrackTick)c.endOfTrackTick=std::clamp(*c.endOfTrackTick-first,Tick{0},c.lengthTicks);
    c.sourceOffsetTicks=c.contentLengthTicks=0;return c;
}
}

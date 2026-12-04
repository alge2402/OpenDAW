Result applyClipEdits(model::ProjectState& p,const ClipTransaction& tx,const std::function<Result(const Command&)>& legacy)
{
    using namespace model;
    if(tx.changes.size()+tx.insertions.size()>maxClipEditBatch)return {Error::batchTooLarge};
    if(tx.changes.empty() && tx.insertions.empty())return {Error::clipNotFound};
    std::unordered_set<ObjectId> seen;ObjectId first{};
    for(const auto& c:tx.changes)
    {
        if(!c.id || !seen.insert(c.id).second)return {Error::clipNotFound};
        MidiClip* midi=nullptr;AudioClip* audio=nullptr;ObjectId owner{};
        for(auto& t:p.tracks){for(auto& a:t.clips)if(a.id==c.id){midi=&a;owner=t.id;}for(auto& a:t.audioClips)if(a.id==c.id){audio=&a;owner=t.id;}}
        if(!midi && !audio)return {Error::clipNotFound};
        if(c.kind!=ClipChangeKind::remove && (c.tick<0 || c.tick>maxTimelineTicks))return {Error::invalidPosition};
        Result r;
        if(c.kind==ClipChangeKind::remove)r=midi?legacy(DeleteMidiClip{c.id}):legacy(DeleteAudioClip{c.id});
        else if(c.kind==ClipChangeKind::move)r=midi?legacy(MoveMidiClip{c.id,c.track,fromTicks(c.tick,p.timeSignature)}):legacy(MoveAudioClip{c.id,c.track,fromTicks(c.tick,p.timeSignature)});
        else if(c.kind==ClipChangeKind::resize && midi)
        {
            if(c.offsetFrames || c.frames || c.length<1 || !validClipRange(fromTicks(c.tick,p.timeSignature),c.length,p.timeSignature))return {Error::invalidLength};
            const auto offset=c.sourceOffset.value_or(midi->sourceOffsetTicks);if(offset<0 || offset>maxTimelineTicks-c.length)return {Error::invalidLength};const auto content=std::max(midiContentTicks(*midi),offset+c.length);
            if(offset<0 || offset>maxTimelineTicks || content>maxTimelineTicks)return {Error::invalidLength};
            midi->contentLengthTicks=offset==0 && content==c.length?0:content;midi->sourceOffsetTicks=offset;midi->position=fromTicks(c.tick,p.timeSignature);midi->lengthTicks=c.length;
            r={Error::none,c.id};
        }
        else if(c.kind==ClipChangeKind::resize && audio)
        {
            if(c.sourceOffset)return {Error::invalidLength};
            const auto offset=c.offsetFrames.value_or(audio->sourceOffsetFrames);
            std::uint64_t frames{};
            if(c.frames)frames=*c.frames;
            else{if(c.length<1 || c.length>maxTimelineTicks-c.tick)return {Error::invalidLength};const auto seconds=tickToSeconds(p,c.tick+c.length)-tickToSeconds(p,c.tick);const auto value=std::round(seconds*audio->sourceSampleRate);if(!std::isfinite(value) || value<1 || value>double(audio->sourceFrames))return {Error::invalidLength};frames=std::uint64_t(value);}
            r=legacy(TrimAudioClip{c.id,fromTicks(c.tick,p.timeSignature),offset,frames});
        }
        else return {Error::invalidLength};
        if(!r.ok())return r;if(!first)first=r.id;
    }
    for(const auto& insert:tx.insertions)
    {
        auto* track=findTrack(p,insert.track);if(!track)return {Error::trackNotFound};
        auto r=std::visit([&](auto clip)->Result{
            using T=std::decay_t<decltype(clip)>;
            if constexpr(std::is_same_v<T,AudioClip>)return legacy(AttachAudioClip{insert.track,[&]{clip.position=fromTicks(insert.tick,p.timeSignature);return clip;}()});
            else{
                if(track->kind!=TrackKind::midi)return {Error::midiTrackRequired};
                if(insert.tick<0 || !validClipRange(fromTicks(insert.tick,p.timeSignature),clip.lengthTicks,p.timeSignature))return {Error::invalidPosition};
                if(clipCount(p)>=maxClips || clip.notes.size()+clip.events.size()+1>std::numeric_limits<ObjectId>::max()-p.nextId)return {Error::limitExceeded};
                clip.id=p.nextId++;clip.position=fromTicks(insert.tick,p.timeSignature);for(auto& n:clip.notes)n.id=p.nextId++;for(auto& e:clip.events)e.id=p.nextId++;const auto id=clip.id;track->clips.push_back(std::move(clip));return {Error::none,id};
            }
        },insert.source.data);if(!r.ok())return r;if(!first)first=r.id;
    }
    return {Error::none,first};
}

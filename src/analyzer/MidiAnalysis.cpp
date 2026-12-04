#include <opendaw/analyzer/Analyzer.h>
#include <opendaw/model/MidiPitch.h>
#include <opendaw/model/PatternPlayback.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <numeric>
#include <queue>
#include <set>
#include <tuple>

namespace opendaw::analyzer
{
namespace
{
constexpr const char* pitchClasses[]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
struct Note
{
    model::ObjectId track{},clip{},id{};model::Tick start{},end{};int pitch{},sounding{},velocity{},channel{};bool drum{},generated{};const model::Track* source{};
};
unsigned rotate(unsigned mask,int root){return ((mask<<root)|(mask>>(12-root)))&4095;}
unsigned scale(int root,bool minor){return rotate(minor?0b010110101101:0b101010110101,root);}
Finding noteFinding(const model::ProjectState& p,const Note& n,const std::string& category,const std::string& code)
{
    Finding f;f.track=n.track;f.clip=n.generated?0:n.clip;f.note=n.generated?0:n.id;f.tick=n.start;f.endTick=n.end;f.position=model::mappedPosition(p,n.start);f.pitch=n.pitch;f.soundingPitch=n.sounding;f.seconds=model::tickToSeconds(p,double(n.start));f.endSeconds=model::tickToSeconds(p,double(n.end));f.category=category;f.code=code;return f;
}
std::pair<int,int> typicalRange(const model::Track& t,const Options& o)
{
    if(o.rangeLow>=0 && o.rangeHigh>=o.rangeLow)return {o.rangeLow,o.rangeHigh};
    if(t.instrument.kind!=model::InstrumentKind::soundFont || t.instrument.bank==128)return {0,127};
    switch(t.instrument.program){case 40:return {55,103};case 41:return {48,96};case 42:return {36,84};case 43:return {28,67};case 60:return {34,77};case 52:case 53:return {48,84};default:if(t.instrument.program>=32 && t.instrument.program<=39)return {28,72};return {0,127};}
}
}
void analyzeMidi(const model::ProjectState& original,Report& r,std::stop_token stop)
{
    auto expansion=model::expandPatterns(original);if(!expansion.project)throw std::runtime_error(expansion.error);const auto& p=*expansion.project;
    std::set<model::ObjectId> originalClips;for(const auto& t:original.tracks)for(const auto& c:t.clips)originalClips.insert(c.id);
    std::vector<Note> notes;
    for(const auto& t:p.tracks){if(!r.options.tracks.empty() && std::find(r.options.tracks.begin(),r.options.tracks.end(),t.id)==r.options.tracks.end())continue;
        for(const auto& c:t.clips){auto start=*model::toTicks(c.position,p.timeSignature);for(const auto& n:c.notes){const auto begin=start+std::max<model::Tick>(0,n.startTick-c.sourceOffsetTicks),end=start+std::min(c.lengthTicks,n.startTick+n.lengthTicks-c.sourceOffsetTicks);if(end<=begin || end<=r.inTick || begin>=r.outTick)continue;
            const bool drum=n.channel==10 || t.instrument.bank==128 || t.instrument.sampler.drumkit;const auto sounding=model::transposedMidiPitch(n.pitch,model::effectiveMidiTranspose(p,t));notes.push_back({t.id,c.id,n.id,std::max(begin,r.inTick),std::min(end,r.outTick),n.pitch,sounding,n.velocity,n.channel,drum,!originalClips.contains(c.id),&t});++r.notesAnalyzed;if(drum)++r.drumNotesExcluded;
        }}
    }
    std::sort(notes.begin(),notes.end(),[](const auto& a,const auto& b){return std::tie(a.start,a.track,a.pitch,a.id)<std::tie(b.start,b.track,b.pitch,b.id);});
    std::array<double,12> weights{};double total=0;for(const auto& n:notes)if(!n.drum && n.sounding>=0){auto w=double(n.end-n.start)*std::sqrt(n.velocity/127.);weights[n.sounding%12]+=w;total+=w;}
    if(r.options.keyRoot>=0)r.keys.push_back({r.options.keyRoot,r.options.minor,1,1});
    else if(total>0){for(int mode=0;mode<2;++mode)for(int root=0;root<12;++root){auto mask=scale(root,mode!=0);double score=0;for(int pitch=0;pitch<12;++pitch)if(mask&(1u<<pitch))score+=weights[pitch];score=(score+.08*weights[root]+.04*weights[(root+7)%12])/total;r.keys.push_back({root,mode!=0,score,0});}std::sort(r.keys.begin(),r.keys.end(),[](const auto& a,const auto& b){return a.score>b.score;});const auto gap=r.keys[0].score-r.keys[1].score;for(auto& k:r.keys)k.confidence=std::clamp(.3+gap*4-(r.keys[0].score-k.score),.1,.85);r.keys.resize(3);}
    if(!r.keys.empty() && r.options.keyRoot<0)r.limitations.emplace_back("Tonart ist eine gewichtete Dur-/Moll-Skalenhypothese. Modulation, Modi, chromatische Musik und relative Tonarten bleiben mehrdeutig.");
    std::vector<model::Tick> times;times.push_back(r.inTick);for(const auto& n:notes)if(!n.drum && n.sounding>=0){times.push_back(n.start);times.push_back(n.end);}std::sort(times.begin(),times.end());times.erase(std::unique(times.begin(),times.end()),times.end());
    if(times.size()>maxHarmonyFrames){const auto stride=(times.size()+maxHarmonyFrames-1)/maxHarmonyFrames;std::vector<model::Tick> reduced;for(std::size_t i=0;i<times.size();i+=stride)reduced.push_back(times[i]);times=std::move(reduced);r.truncated=true;r.limitations.emplace_back("Harmonieverlauf auf höchstens 4096 Zeitpunkte verdichtet; kurze Zwischenakkorde können fehlen.");}
    std::array<int,128> active{};using Ending=std::pair<model::Tick,int>;std::priority_queue<Ending,std::vector<Ending>,std::greater<Ending>> endings;std::size_t next=0;
    constexpr unsigned chordMasks[]{(1u<<0)|(1u<<4)|(1u<<7),(1u<<0)|(1u<<3)|(1u<<7),(1u<<0)|(1u<<4)|(1u<<7)|(1u<<11),(1u<<0)|(1u<<3)|(1u<<7)|(1u<<10),(1u<<0)|(1u<<4)|(1u<<7)|(1u<<10),(1u<<0)|(1u<<3)|(1u<<6),(1u<<0)|(1u<<4)|(1u<<8)};
    constexpr model::ChordType chordTypes[]{model::ChordType::major,model::ChordType::minor,model::ChordType::major7,model::ChordType::minor7,model::ChordType::dominant7,model::ChordType::diminished,model::ChordType::augmented};
    for(std::size_t index=0;index<times.size();++index){if(stop.stop_requested())return;const auto tick=times[index];if(tick>=r.outTick)break;while(next<notes.size() && notes[next].start<=tick){const auto& n=notes[next++];if(!n.drum && n.sounding>=0){++active[n.sounding];endings.emplace(n.end,n.sounding);}}while(!endings.empty() && endings.top().first<=tick){--active[endings.top().second];endings.pop();}
        std::array<bool,128> keys{};unsigned mask=0;int bass=-1;for(int pitch=0;pitch<128;++pitch)if(active[pitch]>0){keys[pitch]=true;mask|=1u<<(pitch%12);if(bass<0)bass=pitch%12;}if(std::popcount(mask)<2)continue;
        struct Candidate{int root,type;double score;};std::vector<Candidate> candidates;
        auto recognized=model::recognizeChord(keys,0,127);
        for(int type=0;type<7;++type)for(int root=0;root<12;++root){auto chord=rotate(chordMasks[type],root);const auto matching=std::popcount(chord&mask),missing=std::popcount(chord&~mask),extra=std::popcount(mask&~chord);double score=matching-.7*missing-.45*extra+(bass==root?.15:0);if(recognized.valid && recognized.root==root && recognized.type==chordTypes[type])score+=.15;candidates.push_back({root,type,score});}
        std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.score>b.score;});HarmonyFrame frame;frame.tick=tick;frame.endTick=index+1<times.size()?std::min(times[index+1],r.outTick):r.outTick;frame.root=candidates[0].root;frame.bass=bass;frame.ambiguous=candidates[0].score-candidates[1].score<.5;frame.confidence=frame.ambiguous?.45:.75;
        for(std::size_t i=0;i<3 && candidates[i].score>=candidates[0].score-.8;++i){const auto& c=candidates[i];auto name=std::string(pitchClasses[c.root])+model::chordSuffix(chordTypes[c.type]);if(c.root!=bass)name+="/"+std::string(pitchClasses[bass]);frame.candidates.push_back(name);}r.harmony.push_back(std::move(frame));
    }
    std::map<std::tuple<model::ObjectId,int,int>,const Note*> previousPitch;
    std::map<model::ObjectId,const Note*> previousTrack;
    std::array<std::vector<const Note*>,128> simultaneous;
    std::size_t generated=0;
    for(const auto& n:notes){if(stop.stop_requested())return;if(n.generated)++generated;
        auto context=std::upper_bound(r.harmony.begin(),r.harmony.end(),n.start,[](auto tick,const auto& frame){return tick<frame.tick;});const HarmonyFrame* frame=nullptr;if(context!=r.harmony.begin()){--context;if(n.start<context->endTick)frame=&*context;}
        std::string contextText;if(!r.keys.empty())contextText=std::string(pitchClasses[r.keys[0].root])+(r.keys[0].minor?" Moll":" Dur")+(r.options.keyRoot>=0?" (vorgegeben)":" (geschätzt)");if(frame && !frame->candidates.empty())contextText+="; Akkordhypothese "+frame->candidates[0]+(frame->ambiguous?" (mehrdeutig)":"");
        if(!n.drum && n.sounding>=0 && r.findings.size()<maxFindings)
        {
            for(int pitch=std::max(0,n.sounding-1);pitch<=std::min(127,n.sounding+1);++pitch){auto& activeNotes=simultaneous[std::size_t(pitch)];std::erase_if(activeNotes,[&](const auto* old){return old->end<=n.start;});auto other=std::find_if(activeNotes.begin(),activeNotes.end(),[&](const auto* old){return old->track!=n.track;});if(other!=activeNotes.end()){auto f=noteFinding(p,n,"harmony",pitch==n.sounding?"voice_doubling":"cross_track_semitone");f.otherTrack=(*other)->track;f.context=contextText;f.message=pitch==n.sounding?"Gleiche Tonhöhe in gleichzeitig aktiven Stimmen":"Halbtonreibung zwischen gleichzeitig aktiven Stimmen";f.reason=pitch==n.sounding?"Spuren spielen gleichzeitig dieselbe klingende Tonhöhe. Orchestrale Verdopplung kann erwünscht sein; ungewollte Dopplung nur im Kontext beurteilen.":"Tatsächlich überlappende Noten verschiedener Spuren liegen einen Halbton auseinander. Chromatik, Vorhalt und Spannung können beabsichtigt sein.";f.confidence=pitch==n.sounding?.3:.5;addFinding(r,f);}}
            simultaneous[std::size_t(n.sounding)].push_back(&n);
        }
        auto previous=previousTrack.find(n.track);const Note* prior=previous==previousTrack.end()?nullptr:previous->second;
        if(!n.drum && n.sounding>=0 && !r.keys.empty()){
            auto key=r.keys[0];if(!(scale(key.root,key.minor)&(1u<<(n.sounding%12)))){auto f=noteFinding(p,n,"harmony","outside_key");f.context=contextText;f.message=model::midiNoteName(n.pitch)+" fällt harmonisch auf";const bool passing=n.end-n.start<480;f.reason="Tonklasse liegt außerhalb der "+std::string(r.options.keyRoot>=0?"vorgegebenen":"geschätzten")+" Skala. Chromatische Durchgänge, Vorhalte, Blue Notes oder bewusste Spannung sind möglich.";f.confidence=passing?.25:std::min(.8,key.confidence*.85);f.suggestion="Prüfen, ob die chromatische Spannung beabsichtigt ist; bei Versehen benachbarte Skalentone im harmonischen Kontext vergleichen.";addFinding(r,f);}
            const auto [low,high]=typicalRange(*n.source,r.options);if(n.sounding<low || n.sounding>high){auto f=noteFinding(p,n,"instrument","register_hint");f.message="Note außerhalb des typischen beziehungsweise konfigurierten Registers";f.reason="Registerhinweis auf Basis der GM-Instrumentenfamilie oder Benutzervorgabe; das konkrete virtuelle Instrument kann einen anderen Spielbereich besitzen.";f.value=n.sounding;f.confidence=r.options.rangeLow>=0?.9:.55;f.context=contextText;addFinding(r,f);}
            if(prior && !prior->drum && prior->end<=n.start && n.start-prior->end<=1920 && std::abs(n.sounding-prior->sounding)>12){auto f=noteFinding(p,n,"harmony","melodic_leap");f.context=contextText;f.message="Großer Sprung in einer aufeinanderfolgenden Stimme";f.reason="Mehr als eine Oktave zwischen nicht überlappenden Noten derselben Spur. Mehrstimmige Spuren und gewollte Registerwechsel können diesen Befund erklären.";f.value=n.sounding-prior->sounding;f.confidence=.45;addFinding(r,f);}
        }
        if(n.sounding<0){auto f=noteFinding(p,n,"instrument","transpose_out_of_range");f.message="Transponierte Note außerhalb des MIDI-Bereichs";f.reason="Die vorhandene Wiedergabe verwirft Tonhöhen außerhalb 0–127.";f.objective=true;f.confidence=1;addFinding(r,f);}
        if(n.source->instrument.kind==model::InstrumentKind::sampler && !n.source->instrument.sampler.zones.empty() && n.sounding>=0)
        {
            const auto& zones=n.source->instrument.sampler.zones;const bool covered=std::any_of(zones.begin(),zones.end(),[&](const auto& z){return z.enabled && n.sounding>=z.keyLow && n.sounding<=z.keyHigh && n.velocity>=z.velocityLow && n.velocity<=z.velocityHigh;});if(!covered){auto f=noteFinding(p,n,"instrument","no_sampler_zone");f.message="Keine aktive Samplerzone für Tonhöhe und Velocity";f.reason="Vergleich mit den gespeicherten Key-/Velocity-Bereichen der aktivierten Samplerzonen. Die Analyse ändert keine Zone.";f.confidence=1;f.objective=true;addFinding(r,f);}
        }
        if(r.options.timing!=Timing::free){const auto position=model::mappedPosition(p,n.start);auto origin=model::mappedTick(p,{position.bar,1,0}).value_or(0);const auto local=n.start-origin;double nearest=std::round(double(local)/r.options.gridTicks)*r.options.gridTicks;
            if(r.options.timing==Timing::swing){const auto pair=2*r.options.gridTicks;const auto base=(local/pair)*pair;auto a=double(base),b=base+pair*2./3,c=double(base+pair);nearest=std::abs(local-a)<std::abs(local-b)?a:b;if(std::abs(local-c)<std::abs(local-nearest))nearest=c;}
            const auto delta=double(local)-nearest;if(std::abs(delta)>r.options.toleranceTicks){auto f=noteFinding(p,n,"timing","off_grid");f.message=delta<0?"Notenbeginn vor dem konfigurierten Raster":"Notenbeginn nach dem konfigurierten Raster";f.reason="Abweichung "+std::to_string(int(std::round(delta)))+" Ticks bei 960 PPQ; Toleranz "+std::to_string(r.options.toleranceTicks)+". Groove, Swing und freies Spiel können beabsichtigt sein.";f.value=delta;f.confidence=r.options.timing==Timing::quantized?.8:.4;f.suggestion="Mit der rhythmischen Funktion vergleichen; keine automatische Quantisierung.";addFinding(r,f);}
        }
        const auto identity=std::tuple{n.track,n.channel,n.pitch};auto same=previousPitch.find(identity);if(same!=previousPitch.end() && same->second->end>n.start){auto f=noteFinding(p,n,"timing",same->second->start==n.start?"duplicate_onset":"overlapping_note");f.message=same->second->start==n.start?"Gleichzeitiger Doppelschlag derselben Tonhöhe":"Überlappende gleiche Tonhöhe auf demselben MIDI-Kanal";f.reason="Note-On/Off-Bereiche derselben Spur schneiden sich. Layering oder Legato können beabsichtigt sein; MIDI-Off-Verhalten prüfen.";f.confidence=.8;addFinding(r,f);}previousPitch[identity]=&n;previousTrack[n.track]=&n;
        if(n.end-n.start<15){auto f=noteFinding(p,n,"timing","short_note");f.message="Sehr kurze Notendauer";f.reason="Unter 15 Ticks; Trigger oder perkussive Artikulation kann beabsichtigt sein.";f.confidence=.4;addFinding(r,f);}
    }
    if(generated)r.limitations.emplace_back("Patterninstanzen wurden mit der vorhandenen Wiedergabeprojektion expandiert. Synthetische Render-IDs werden nicht als editierbare Noten-/Clip-IDs ausgegeben; Track und Songposition bleiben navigierbar.");
    r.limitations.emplace_back("Harmonie-, Register-, Timing- und Mixhinweise sind musikalische Hypothesen, keine sicheren Fehler. Drum-Noten sind von Tonart und Harmonie ausgeschlossen.");
}
}

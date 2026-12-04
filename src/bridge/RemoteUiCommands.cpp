#include "RemoteUiCommands.h"
#include "McpPermissions.h"
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>
namespace opendaw::bridge
{
namespace
{
using namespace control;
template<class T> struct Fields;
#define FIELDS(T, ...) template<> struct Fields<T>{static constexpr const char* name=#T;template<class U>static auto fields(U& x){return std::tie(__VA_ARGS__);}};
FIELDS(model::MusicalPosition, x.bar, x.beat, x.tick);
FIELDS(model::TimeSignature, x.numerator, x.denominator);
FIELDS(model::NoteData, x.pitch, x.startTick, x.lengthTicks, x.velocity, x.channel);
FIELDS(model::MidiNote, x.pitch, x.startTick, x.lengthTicks, x.velocity, x.channel, x.id, x.onOrder, x.offOrder, x.releaseVelocity, x.zeroVelocityOff);
FIELDS(model::MidiEventData, x.kind, x.tick, x.channel, x.number, x.value, x.order, x.payload);
FIELDS(model::MidiEvent, x.kind, x.tick, x.channel, x.number, x.value, x.order, x.payload, x.id);
FIELDS(model::AutomationPoint, x.id, x.tick, x.value, x.curveType, x.curveAmount);
FIELDS(model::AudioClip, x.id, x.name, x.position, x.lengthTicks, x.sourceSampleRate, x.sourceChannels, x.sourceFrames, x.sourcePath, x.sourceOffsetFrames, x.sourceLengthFrames, x.gain, x.enabled, x.mediaHash, x.mediaBytes);
FIELDS(AddTrack, x.kind, x.name, x.parent);
FIELDS(RenameTrack, x.trackId, x.name);
FIELDS(DeleteTrack, x.trackId);
FIELDS(DuplicateTrack, x.trackId, x.name);
FIELDS(SetTrackMidiTranspose, x.trackId, x.semitones);
FIELDS(SetPluginMidiTranspose, x.slotId, x.semitones);
FIELDS(AddMidiClip, x.trackId, x.position, x.lengthTicks, x.name);
FIELDS(MoveMidiClip, x.clipId, x.targetTrackId, x.position);
FIELDS(CopyMidiClip, x.clipId, x.targetTrackId, x.position);
FIELDS(ResizeMidiClip, x.clipId, x.lengthTicks);
FIELDS(ScaleMidiClip, x.clipId, x.numerator, x.denominator);
FIELDS(DeleteMidiClip, x.clipId);
FIELDS(Play);
FIELDS(Stop);
FIELDS(Record);
FIELDS(Seek, x.tick);
FIELDS(SetTempo, x.bpm);
FIELDS(SetTimeSignature, x.value);
FIELDS(SetLoopRegion, x.in, x.out);
FIELDS(SetLoopEnabled, x.enabled);
FIELDS(SetTimecodeRate, x.fps);
FIELDS(NavigateMarker, x.forward);
FIELDS(AddMarker, x.tick, x.name, x.colour);
FIELDS(SetMetronome, x.enabled);
FIELDS(SetMetronomeOutput, x.local);
FIELDS(Undo);
FIELDS(Redo);
FIELDS(SetTrackMixerParameter, x.trackId, x.parameter, x.value);
FIELDS(SetMasterParameter, x.parameter, x.value);
FIELDS(SetMasterAutomationEnabled, x.parameter, x.enabled);
FIELDS(AddMasterAutomationPoint, x.parameter, x.tick, x.value);
FIELDS(EditMasterAutomationPoint, x.parameter, x.pointId, x.tick, x.value);
FIELDS(DeleteMasterAutomationPoint, x.parameter, x.pointId);
FIELDS(CreateNotes, x.clipId, x.notes);
FIELDS(UpdateNotes, x.clipId, x.notes);
FIELDS(DeleteNotes, x.clipId, x.noteIds);
FIELDS(TransformNotes, x.clipId, x.noteIds, x.tickDelta, x.pitchDelta);
FIELDS(QuantizeNotes, x.clipId, x.noteIds, x.gridTicks);
FIELDS(CreateMidiEvents, x.clipId, x.events);
FIELDS(UpdateMidiEvents, x.clipId, x.events);
FIELDS(DeleteMidiEvents, x.clipId, x.ids);
FIELDS(SetRecordArm, x.trackId, x.source);
FIELDS(AttachAudioClip, x.trackId, x.clip);
FIELDS(MoveAudioClip, x.clipId, x.targetTrackId, x.position);
FIELDS(CopyAudioClip, x.clipId, x.targetTrackId, x.position);
FIELDS(DeleteAudioClip, x.clipId);
FIELDS(TrimAudioClip, x.clipId, x.position, x.offsetFrames, x.lengthFrames);
FIELDS(SetAudioClip, x.clipId, x.gain, x.enabled);
FIELDS(SetAutomationMode, x.channel, x.mode);
FIELDS(SetAutomationLane, x.channel, x.target, x.enabled, x.visible);
FIELDS(AddAutomationPoint, x.channel, x.target, x.tick, x.value, x.curveType, x.curveAmount);
FIELDS(EditAutomationPoint, x.channel, x.target, x.point, x.tick, x.value);
FIELDS(DeleteAutomationPoint, x.channel, x.target, x.point);
FIELDS(CopyAutomationPoint, x.channel, x.target, x.point, x.tick);
FIELDS(SetAutomationSegmentCurve, x.channel, x.target, x.first, x.last, x.type, x.amount);
FIELDS(SetAutomationPointCurve, x.channel, x.target, x.point, x.type, x.amount);
FIELDS(WritePoint, x.tick, x.value, x.curveType, x.curveAmount);
FIELDS(ReplaceAutomationRange, x.channel, x.target, x.first, x.last, x.points, x.restoreAfter);
FIELDS(DeleteAutomationRange, x.channel, x.target, x.first, x.last);
FIELDS(SetChannelColour, x.channel, x.colour);
FIELDS(SetSubmixParent, x.track, x.group);
FIELDS(SetSubmixCollapsed, x.group, x.collapsed);
FIELDS(MoveTrack, x.track, x.index);
FIELDS(MixerTransaction, x.edits);
FIELDS(ClipChange, x.kind, x.id, x.track, x.tick, x.length, x.sourceOffset, x.offsetFrames, x.frames);
FIELDS(ClipTransaction, x.changes, x.insertions);
FIELDS(AutomationAddress, x.domain, x.channel, x.slot, x.clip, x.target, x.parameter, x.midiChannel, x.controller);
FIELDS(AutomationPointEdit, x.id, x.tick, x.value, x.curve);
FIELDS(AutomationPointsEdit, x.address, x.strategy, x.points, x.first, x.last, x.enabled, x.visible);
FIELDS(SetPluginParameter, x.slot, x.parameter, x.name, x.value);
FIELDS(EnablePlugin, x.slot, x.enabled);
FIELDS(RemovePlugin, x.slot, x.keepMetadata);
FIELDS(SetPluginCurve, x.slot, x.parameter, x.enabled, x.visible, x.points);
FIELDS(SetPluginSegmentCurve, x.slot, x.parameter, x.first, x.last, x.type, x.amount);
FIELDS(PluginParameterValue, x.id, x.name, x.value);
FIELDS(SetPluginParameterValues, x.slot, x.values);
FIELDS(PluginTransaction, x.edits);
FIELDS(SelectPreset, x.trackId, x.bank, x.program);
FIELDS(SessionTransaction, x.edits);
FIELDS(ConfigureSubmix, x.group, x.name, x.colour, x.index, x.members, x.volume, x.pan, x.mute, x.solo);
#undef FIELDS
template<class T> struct Optional:std::false_type{};
template<class T> struct Optional<std::optional<T>>:std::true_type{};
template<class T> struct Vector:std::false_type{};
template<class T> struct Vector<std::vector<T>>:std::true_type{};
template<class T> struct Variant:std::false_type{};
template<class... T> struct Variant<std::variant<T...>>:std::true_type{};
void require(bool ok){if(!ok)throw std::runtime_error("Invalid remote UI command");}
template<class T> Json pack(const T& x);
template<class T> void unpack(const Json& v,T& x);
template<class T> Json tagged(const T& x)
{if constexpr(requires{Fields<T>::fields(x);}){auto args=array();std::apply([&](const auto&... f){(args.append(pack(f)),...);},Fields<T>::fields(x));return object({{"type",Fields<T>::name},{"args",args}});}else throw std::runtime_error("Unsupported remote UI command");}
template<class T> void untag(const Json& v,T& x)
{
    if constexpr(requires{Fields<T>::fields(x);})
    {
        auto fields=Fields<T>::fields(x);require(v.isObject() && v.getDynamicObject()->getProperties().size()==2 && v["type"].isString() && v["type"].toString()==Fields<T>::name && v["args"].isArray() && v["args"].size()==int(std::tuple_size_v<decltype(fields)>));
        int index{};std::apply([&](auto&... f){(unpack(v["args"][index++],f),...);},fields);
    }
    else require(false);
}
template<class T,std::size_t I=0> bool unvariant(const Json& v,T& x)
{
    if constexpr(I<std::variant_size_v<T>)
    {using Item=std::variant_alternative_t<I,T>;if constexpr(requires{Fields<Item>::name;})if(v["type"].toString()==Fields<Item>::name){Item item{};untag(v,item);x=std::move(item);return true;}return unvariant<T,I+1>(v,x);}return false;
}
template<class T> Json pack(const T& x)
{
    if constexpr(std::is_same_v<T,bool>)return x;
    else if constexpr(std::is_enum_v<T>)return int(x);
    else if constexpr(std::is_integral_v<T>)return juce::String(std::to_string(x));
    else if constexpr(std::is_floating_point_v<T>){require(std::isfinite(x));return double(x);}
    else if constexpr(std::is_same_v<T,std::string>){require(x.size()<=4096 && x.find('\0')==x.npos);return juce::String::fromUTF8(x.data(),int(x.size()));}
    else if constexpr(Optional<T>::value){return x?pack(*x):Json();}
    else if constexpr(Vector<T>::value){require(x.size()<=4096);auto rows=array();for(const auto& f:x)rows.append(pack(f));return rows;}
    else if constexpr(Variant<T>::value)return std::visit([](const auto& f){return tagged(f);},x);
    else return tagged(x);
}
template<class T> void unpack(const Json& v,T& x)
{
    if constexpr(std::is_same_v<T,bool>){require(v.isBool());x=bool(v);}
    else if constexpr(std::is_enum_v<T>){require(v.isInt() && int(v)>=0 && int(v)<=7);x=static_cast<T>(int(v));}
    else if constexpr(std::is_integral_v<T>){require(v.isString());const auto s=v.toString().toStdString();const auto result=std::from_chars(s.data(),s.data()+s.size(),x);require(result.ec==std::errc() && result.ptr==s.data()+s.size());}
    else if constexpr(std::is_floating_point_v<T>){require((v.isDouble() || v.isInt() || v.isInt64()) && std::isfinite(double(v)));x=T(double(v));}
    else if constexpr(std::is_same_v<T,std::string>){require(v.isString());x=v.toString().toStdString();require(x.size()<=4096 && x.find('\0')==x.npos);}
    else if constexpr(Optional<T>::value){if(!v.isVoid()){typename T::value_type f{};unpack(v,f);x=std::move(f);}}
    else if constexpr(Vector<T>::value){require(v.isArray() && v.size()<=4096);for(const auto& row:*v.getArray()){typename T::value_type f{};unpack(row,f);x.push_back(std::move(f));}}
    else if constexpr(Variant<T>::value){require(unvariant(v,x));}
    else untag(v,x);
}
}
Json encodeRemoteUiCommand(const control::Command& command)
{
    try{auto out=std::visit([](const auto& c){return tagged(c);},command);out.getDynamicObject()->setProperty("version",1);return out;}catch(...){return {};}
}
std::optional<control::Command> decodeRemoteUiCommand(const Json& packet)
{
    try
    {
        require(packet.isObject() && packet.getDynamicObject()->getProperties().size()==3 && packet["version"].isInt() && int(packet["version"])==1 && encode(packet).getNumBytesAsUTF8()<=maxMessageBytes-2048);
        auto value=packet.clone();value.getDynamicObject()->removeProperty("version");control::Command command;
        require(unvariant(value,command));
        // Exact canonical round trip rejects narrowing, unknown fields and versions.
        require(encode(encodeRemoteUiCommand(command))==encode(packet));return command;
    }catch(...){return {};}
}
unsigned remoteUiCommandGroups(const control::Command& c)
{
    using namespace control;
    if(std::holds_alternative<SetMetronome>(c) || std::holds_alternative<SetMetronomeOutput>(c) || std::holds_alternative<Play>(c) || std::holds_alternative<Stop>(c) || std::holds_alternative<Record>(c) || std::holds_alternative<Seek>(c) || std::holds_alternative<SetTempo>(c) || std::holds_alternative<SetTimeSignature>(c) || std::holds_alternative<SetLoopRegion>(c) || std::holds_alternative<SetLoopEnabled>(c))return McpPermissions::tracks;
    if(std::holds_alternative<Undo>(c) || std::holds_alternative<Redo>(c))return 31;
    if(std::holds_alternative<DeleteTrack>(c))return McpPermissions::tracks|64;
    if(std::holds_alternative<DeleteMidiClip>(c) || std::holds_alternative<DeleteAudioClip>(c) || std::holds_alternative<DeleteNotes>(c) || std::holds_alternative<DeleteMidiEvents>(c))return McpPermissions::midi|64;
    if(const auto* tx=std::get_if<MixerTransaction>(&c))
    {unsigned groups=McpPermissions::mixer;for(const auto& edit:tx->edits)std::visit([&](const auto& e){using T=std::decay_t<decltype(e)>;if constexpr(std::is_same_v<T,DeleteAutomationPoint> || std::is_same_v<T,DeleteAutomationRange>)groups|=64;else if constexpr(std::is_same_v<T,SetSubmixParent> || std::is_same_v<T,MoveTrack>)groups|=McpPermissions::tracks|McpPermissions::cluster;},edit);return groups;}
    if(const auto* tx=std::get_if<ClipTransaction>(&c)){unsigned groups=McpPermissions::midi;for(const auto& e:tx->changes)if(e.kind==ClipChangeKind::remove)groups|=64;return groups;}
    if(const auto* tx=std::get_if<PluginTransaction>(&c)){unsigned groups=8;for(const auto& e:tx->edits)if(std::holds_alternative<RemovePlugin>(e))groups|=64;return groups;}
    if(std::holds_alternative<SessionTransaction>(c))return McpPermissions::instruments;
    if(const auto* e=std::get_if<AutomationPointsEdit>(&c))return (e->address.domain==AutomationDomain::plugin?8u:e->address.domain==AutomationDomain::channel?4u:2u)|(e->strategy==AutomationEditStrategy::remove?64u:0u);
    if(const auto* track=std::get_if<AddTrack>(&c))return McpPermissions::tracks|(track->kind==model::TrackKind::clusterHost?McpPermissions::cluster:0);
    if(std::holds_alternative<RenameTrack>(c) || std::holds_alternative<DuplicateTrack>(c) || std::holds_alternative<ConfigureSubmix>(c))return McpPermissions::tracks;
    if(std::holds_alternative<DeleteMasterAutomationPoint>(c))return McpPermissions::mixer|64;
    if(std::holds_alternative<SetRecordArm>(c))return McpPermissions::tracks;
    if(std::holds_alternative<SetTrackMidiTranspose>(c))return McpPermissions::tracks;
    if(std::holds_alternative<SetPluginMidiTranspose>(c))return McpPermissions::instruments;
    if(std::holds_alternative<AttachAudioClip>(c) || std::holds_alternative<ImportWav>(c))return McpPermissions::midi|McpPermissions::files;
    if(std::holds_alternative<SetMasterParameter>(c) || std::holds_alternative<SetTrackMixerParameter>(c) || std::holds_alternative<AddMasterAutomationPoint>(c) || std::holds_alternative<EditMasterAutomationPoint>(c) || std::holds_alternative<SetMasterAutomationEnabled>(c) || std::holds_alternative<SetRecordArm>(c))return McpPermissions::mixer;
    return McpPermissions::midi;
}
}

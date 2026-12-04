#include <opendaw/control/MidiControllers.h>
#include <algorithm>
#include <cmath>
#include <cctype>
namespace opendaw::control
{
namespace
{
bool binary(ControlKind k){return k==ControlKind::trackMute || k==ControlKind::trackSolo || k==ControlKind::pluginBypass;}
double normalized(ControlKind k,double value){return k==ControlKind::trackPan || k==ControlKind::masterPan?(value+1)*.5:k==ControlKind::trackVolume || k==ControlKind::masterVolume?value*.5:value;}
double actual(ControlKind k,double value){return k==ControlKind::trackPan || k==ControlKind::masterPan?value*2-1:k==ControlKind::trackVolume || k==ControlKind::masterVolume?value*2:value;}
}
const char* midiControlModeName(MidiControlMode m) noexcept
{switch(m){case MidiControlMode::absolute:return "Absolut 0..127";case MidiControlMode::relativeTwosComplement:return "Relativ 1/127 (Zweierkomplement)";case MidiControlMode::relativeOffset:return "Relativ 65/63 (Mitte 64)";case MidiControlMode::toggle:return "Schalten: steigende Flanke";}return "Ungültig";}
const char* controlKindName(ControlKind k) noexcept
{switch(k){case ControlKind::trackVolume:return "Spurlautstärke";case ControlKind::trackPan:return "Spur-Panorama";case ControlKind::masterVolume:return "Masterlautstärke";case ControlKind::masterPan:return "Master-Panorama";case ControlKind::trackMute:return "Spur-Mute";case ControlKind::trackSolo:return "Spur-Solo";case ControlKind::pluginParameter:return "VST3-Parameter";case ControlKind::pluginBypass:return "Plugin-Bypass";}return "Ungültig";}
bool validMidiBinding(const MidiControlBinding& b) noexcept
{
    if(b.channel<1 || b.channel>16 || b.cc>127 || static_cast<unsigned>(b.mode)>3 || static_cast<unsigned>(b.target.kind)>7)return false;
    if(binary(b.target.kind)!=(b.mode==MidiControlMode::toggle))return false;
    if(b.target.pluginKey.size()>1024 || b.target.parameter.size()>1024)return false;
    const bool plugin=b.target.kind==ControlKind::pluginParameter || b.target.kind==ControlKind::pluginBypass;
    if(!plugin && (!b.target.pluginKey.empty() || !b.target.parameter.empty()))return false;
    if(plugin && b.target.pluginKey.empty())return false;
    if(b.target.kind==ControlKind::pluginBypass && !b.target.parameter.empty())return false;
    return b.target.kind!=ControlKind::pluginParameter || !b.target.parameter.empty();
}
MidiControllers::MidiControllers(CommandService& commands,std::filesystem::path path):commands_(commands),path_(std::move(path)),projectGeneration_(commands.midiRouteGeneration())
{status_.result=readMidiControllerProfile(path_,profile_);if(!status_.result.ok())status_.message="Profil konnte nicht geladen werden; keine Zuordnung aktiviert.";}
bool MidiControllers::knownDevice(const std::string& name,const std::string& identifier) const
{
    std::string upper=name;std::transform(upper.begin(),upper.end(),upper.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
    if(upper.find("DAW")!=std::string::npos || upper.find("EXT")!=std::string::npos || identifier.empty())return false;
    return upper=="KOMPLETE KONTROL - 1" || (!profile_.identifier.empty() && profile_.identifier==identifier);
}
void MidiControllers::newEpoch(){active_.store(false,std::memory_order_release);epoch_.fetch_add(1,std::memory_order_acq_rel);}
void MidiControllers::updatePolicy()
{
    active_.store(false,std::memory_order_release);std::array<bool,16> sustainWasConsumed{};for(unsigned channel=0;channel<16;++channel)sustainWasConsumed[channel]=consume_[channel*128+64].load()!=0;for(auto& v:consume_)v.store(0,std::memory_order_relaxed);
    status_.identityMatches=profile_.identifier.empty() || profile_.identifier==status_.identifier;
    if(status_.eligible && status_.connected && status_.identityMatches)
    {for(const auto& b:profile_.bindings)consume_[(b.channel-1)*128+b.cc].store(b.consume,std::memory_order_relaxed);active_.store(true,std::memory_order_release);}
    for(unsigned channel=0;channel<16;++channel)if(!sustainWasConsumed[channel] && consume_[channel*128+64].load())commands_.panicLiveMidi();
}
void MidiControllers::configure(std::string name,std::string identifier,bool connected,bool diagnosticOnly)
{
    active_.store(false,std::memory_order_release);newEpoch();high_.fill(0);selectedChannel_=commands_.controllerChannel();status_.learning=status_.candidate=false;
    status_.eligible=!diagnosticOnly && knownDevice(name,identifier);status_.name=std::move(name);status_.identifier=std::move(identifier);status_.connected=connected;updatePolicy();
    status_.message=!status_.eligible?"Controllerzuordnung nur am musikalischen KOMPLETE KONTROL - 1.":!connected?"Eingang getrennt.":!status_.identityMatches?"Andere Gerätekennung: Profil bewusst neu verbinden.":"Bereit; CC-Belegung wird nicht automatisch vergeben.";
}
bool MidiControllers::receive(std::span<const std::uint8_t> bytes) noexcept
{
    const auto epoch=epoch_.load(std::memory_order_acquire);
    if(!active_.load(std::memory_order_acquire) || bytes.size()!=3 || (bytes[0]&0xf0)!=0xb0 || bytes[1]>127 || bytes[2]>127)return false;
    const auto channel=static_cast<std::uint8_t>((bytes[0]&15)+1);const auto consume=consume_[(channel-1)*128+bytes[1]].load(std::memory_order_relaxed)!=0;
    if(epoch_.load(std::memory_order_acquire)!=epoch)return false;received_.fetch_add(1,std::memory_order_relaxed);
    if(producer_.test_and_set(std::memory_order_acquire)){contention_.fetch_add(1,std::memory_order_relaxed);return consume;}
    if(!queue_.push({epoch,channel,bytes[1],bytes[2]}))overflows_.fetch_add(1,std::memory_order_relaxed);
    producer_.clear(std::memory_order_release);return consume;
}
void MidiControllers::beginLearn(){selectedChannel_=commands_.controllerChannel();newEpoch();updatePolicy();status_.candidate=false;status_.learning=status_.eligible && status_.connected && status_.identityMatches;status_.message=status_.learning?"Regler bewegen; danach Kanal/CC und Modus prüfen und Übernehmen klicken.":"Zuerst passenden musikalischen MIDI-Eingang verbinden.";}
void MidiControllers::cancelLearn(){status_.learning=false;status_.candidate=false;}
Result MidiControllers::assign(const MidiControlBinding& binding)
{
    if(!status_.eligible || !status_.connected || !status_.identityMatches)return {Error::engineUnavailable};
    if(!validMidiBinding(binding))return {Error::invalidMidiEvent};
    if(profile_.bindings.size()>=maxBindings)return {Error::limitExceeded};
    if(std::any_of(profile_.bindings.begin(),profile_.bindings.end(),[&](const auto& b){return b.channel==binding.channel && b.cc==binding.cc;}))return {Error::busy};
    if(!resolve(binding.target))return {Error::trackNotFound};
    profile_.identifier=status_.identifier;profile_.name=status_.name;profile_.bindings.push_back(binding);status_.dirty=true;status_.learning=status_.candidate=false;newEpoch();updatePolicy();return {};
}
Result MidiControllers::remove(std::size_t index){if(index>=profile_.bindings.size())return {Error::invalidPage};profile_.bindings.erase(profile_.bindings.begin()+index);status_.dirty=true;newEpoch();updatePolicy();return {};}
Result MidiControllers::reset(){profile_.bindings.clear();status_.dirty=true;newEpoch();updatePolicy();return {};}
Result MidiControllers::save(){auto result=writeMidiControllerProfile(path_,profile_);if(result.ok())status_.dirty=false;return result;}
Result MidiControllers::reload(){MidiControllerProfile next;auto result=readMidiControllerProfile(path_,next);if(result.ok()){profile_=std::move(next);status_.dirty=false;newEpoch();updatePolicy();}return result;}
Result MidiControllers::adoptDevice(){if(!status_.eligible || !status_.connected)return {Error::engineUnavailable};profile_.identifier=status_.identifier;profile_.name=status_.name;status_.dirty=true;newEpoch();updatePolicy();return {};}
std::optional<ControlTarget> MidiControllers::resolve(const MidiControlTarget& target) const
{
    using K=ControlKind;if(target.kind==K::masterVolume || target.kind==K::masterPan)return ControlTarget{target.kind};
    const auto selected=commands_.controllerChannel();if(!selected)return {};
    if(target.kind!=K::pluginParameter && target.kind!=K::pluginBypass)
    {if(!*selected)return {};ControlTarget resolved{target.kind,*selected};if(!commands_.controlValue(resolved).result.ok())return {};return resolved;}
    const auto slot=commands_.controllerPlugin(*selected,target.pluginKey,target.instrument);if(!slot)return {};
    ControlTarget resolved{target.kind,*slot,target.parameter};if(commands_.controlValue(resolved).result.ok())return resolved;return {};
}
ControlValue MidiControllers::targetValue(const MidiControlTarget& target) const
{if(const auto resolved=resolve(target))return commands_.controlValue(*resolved);return {{Error::trackNotFound}};}
void MidiControllers::poll(double now)
{
    if(projectGeneration_!=commands_.midiRouteGeneration()){projectGeneration_=commands_.midiRouteGeneration();newEpoch();updatePolicy();status_.learning=status_.candidate=false;}
    if(selectedChannel_!=commands_.controllerChannel()){selectedChannel_=commands_.controllerChannel();newEpoch();updatePolicy();}
    const auto lost=overflows_.load(),contended=contention_.load();const bool overflow=lost!=status_.overflows || contended!=status_.contention;
    const auto received=received_.load();if(received!=status_.received && commands_.controlGesturePending())lastChange_=now;
    status_.received=received;status_.overflows=lost;status_.contention=contended;
    std::array<double,maxBindings> values{};std::array<bool,maxBindings> changed{},initialized{};
    MidiControlPacket packet;std::size_t budget=queueCapacity;
    if(overflow){high_.fill(2);status_.message="CC-Queueverlust: relative Schritte verloren; Schalter erst loslassen.";}
    while(budget-- && queue_.pop(packet))
    {
        if(packet.epoch!=epoch_.load() || overflow){++status_.stale;continue;}status_.last=packet;
        const auto key=(packet.channel-1)*128+packet.cc;const auto previous=high_[key];const bool down=packet.value>=64;
        if(status_.learning){status_.learning=false;status_.candidate=true;status_.learned=packet;high_[key]=previous==2 && down?2:static_cast<std::uint8_t>(down);status_.message="CC erkannt. Absolute/relative Auswertung prüfen; explizit Übernehmen.";continue;}
        for(std::size_t i=0;i<profile_.bindings.size();++i)
        {
            const auto& b=profile_.bindings[i];if(packet.channel!=b.channel || packet.cc!=b.cc)continue;
            if(!initialized[i]){values[i]=targetValue(b.target).value;initialized[i]=true;}
            if(b.mode==MidiControlMode::toggle)
            {if(!down || previous)continue;values[i]=values[i]>=.5?0:1;changed[i]=true;}
            else
            {
                auto value=normalized(b.target.kind,values[i]);
                if(b.mode==MidiControlMode::absolute)value=packet.value/127.0;
                else {const int delta=b.mode==MidiControlMode::relativeOffset?int(packet.value)-64:packet.value<64?int(packet.value):int(packet.value)-128;if(!delta)continue;value=std::clamp(value+delta/127.0,0.0,1.0);}
                values[i]=b.mode==MidiControlMode::absolute && (b.target.kind==ControlKind::trackPan || b.target.kind==ControlKind::masterPan)?(packet.value<=64?(int(packet.value)-64)/64.0:(int(packet.value)-64)/63.0):actual(b.target.kind,value);changed[i]=true;
            }
            for(std::size_t alias=0;alias<profile_.bindings.size();++alias)if(alias!=i && profile_.bindings[alias].target==b.target){values[alias]=values[i];initialized[alias]=true;}
        }
        high_[key]=previous==2 && down?2:static_cast<std::uint8_t>(down);
    }
    for(std::size_t i=0;i<profile_.bindings.size();++i)if(changed[i])
    {
        const auto target=resolve(profile_.bindings[i].target);const auto result=target?commands_.execute(ControlGesture{ControlGestureAction::update,*target,values[i]}):Result{Error::trackNotFound};
        status_.result=result;if(result.ok()){++status_.applied;lastChange_=now;status_.message="Parameter-Vorschau aktiv; eine gemeinsame Undo-Geste.";}else{++status_.rejected;status_.message=errorMessage(result.error);}
    }
    if(commands_.controlGesturePending() && now-lastChange_>=.4 && !commands_.midiRecordingStatus().recording)
    {const auto result=commands_.execute(ControlGesture{ControlGestureAction::commit});status_.result=result;if(!result.ok())status_.message=errorMessage(result.error);}
}
}

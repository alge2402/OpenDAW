#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <istream>
#include <ostream>
namespace opendaw::model
{
namespace
{
constexpr std::array<unsigned,10> masks{(1u<<0)|(1u<<4)|(1u<<7),(1u<<0)|(1u<<3)|(1u<<7),(1u<<0)|(1u<<4)|(1u<<7)|(1u<<11),(1u<<0)|(1u<<3)|(1u<<7)|(1u<<10),(1u<<0)|(1u<<4)|(1u<<7)|(1u<<10),(1u<<0)|(1u<<2)|(1u<<7),(1u<<0)|(1u<<5)|(1u<<7),(1u<<0)|(1u<<3)|(1u<<6),(1u<<0)|(1u<<4)|(1u<<8),(1u<<0)|(1u<<7)};
unsigned rotate(unsigned mask,int root){return ((mask<<root)|(mask>>(12-root)))&4095;}
bool text(std::istream& in,std::string& s,bool optional=false){s.clear();in>>std::ws;if(in.get()!='"')return false;for(char c;in.get(c);){if(c=='"')return (optional&&s.empty())||validName(s);if(c=='\\' && (!in.get(c)||(c!='"'&&c!='\\')))return false;if(s.size()>=maxNameBytes)return false;s+=c;}return false;}
bool word(std::istream& in,const char* expected){char data[40]{};in>>std::setw(40)>>data;return in && std::string_view(data)==expected;}
}
Chord recognizeChord(const std::array<bool,128>& keys,int low,int high,Chord previous) noexcept
{
    Chord result;int count=0,lowest=-1;unsigned mask=0;
    for(int n=std::max(0,low);n<=std::min(127,high);++n)if(keys[n]){if(lowest<0)lowest=n;mask|=1u<<(n%12);++count;}
    if(count<2)return result;
    int candidates=0,best=100000;bool incomplete=false;
    for(int type=0;type<10;++type)for(int root=0;root<12;++root)
    {
        const auto full=rotate(masks[type],root);bool exact=mask==full;
        // The only incomplete voicings are root+third with doubled notes.
        const bool partial=count>=3 && (type==0 || type==1) && mask==rotate(1u|(1u<<(type?3:4)),root);
        if((!exact && !partial) || (type!=9 && count<3))continue;
        ++candidates;int rank=(partial?1000:0)+(previous.valid&&previous.root==root&&previous.type==static_cast<ChordType>(type)?0:200)+(lowest%12==root?0:100)+type*12+root;
        if(rank<best){best=rank;result={root,lowest%12,static_cast<ChordType>(type),static_cast<std::uint16_t>(mask),true,false};incomplete=partial;}
    }
    result.ambiguous=candidates>1 || incomplete;return result;
}
const char* chordSuffix(ChordType t) noexcept
{constexpr const char* names[]{"","m","maj7","m7","7","sus2","sus4","dim","aug","5"};return unsigned(t)<10?names[unsigned(t)]:"?";}
int harmonizePitch(Chord c,int degree,int registerRoot,int low,int high) noexcept
{
    if(!c.valid || degree<0 || degree>3 || low<0 || high>127 || low>high)return -1;
    int third=4,fifth=7,seventh=12;
    switch(c.type){case ChordType::minor:third=3;break;case ChordType::major7:seventh=11;break;case ChordType::minor7:third=3;seventh=10;break;case ChordType::dominant7:seventh=10;break;case ChordType::sus2:third=2;break;case ChordType::sus4:third=5;break;case ChordType::diminished:third=3;fifth=6;break;case ChordType::augmented:fifth=8;break;case ChordType::power:third=7;fifth=12;break;default:break;}
    const std::array<int,4> intervals{0,third,fifth,seventh};int pitch=registerRoot-registerRoot%12+c.root+intervals[degree];
    while(pitch>high)pitch-=12;while(pitch<low)pitch+=12;return pitch<=high?pitch:-1;
}
const char* arrangerSectionName(ArrangerSection s) noexcept
{constexpr const char* names[]{"Intro","Main A","Main B","Main C","Main D","Fill","Break","Ending"};return unsigned(s)<8?names[unsigned(s)]:"?";}
int harmonizeStylePitch(Chord c,int degree,int chromatic,int root,int low,int high) noexcept
{
    if(degree<4)return harmonizePitch(c,degree,root,low,high);
    if(degree==4)return harmonizePitch(c,0,root+12,low,high);
    if(degree!=5||!c.valid||chromatic<0||chromatic>11||low<0||high>127||low>high)return -1;
    int n=root-root%12+c.root+chromatic;while(n>high)n-=12;while(n<low)n+=12;return n<=high?n:-1;
}
int harmonizeArrangerPitch(Chord chord,ArrangerRole role,int degree,int chromatic,int root,int low,int high) noexcept
{
    if(role==ArrangerRole::drums)return degree>=0 && degree<128?degree:-1;
    const int pitch=harmonizeStylePitch(chord,degree,chromatic,root,low,high);
    // Phrase chromatic steps gravitate to the nearest chord tone. Melodic steps
    // keep their root-relative chromatic interval; chord degrees follow quality.
    if(role!=ArrangerRole::phrase || degree!=5 || pitch<0)return pitch;
    int best=-1,distance=128;
    for(int tone=0;tone<4;++tone)for(int octave=-1;octave<=1;++octave)
    {
        const int candidate=harmonizePitch(chord,tone,root+octave*12,low,high);
        if(candidate>=0 && (std::abs(candidate-pitch)<distance || (std::abs(candidate-pitch)==distance && candidate<best)))
        {best=candidate;distance=std::abs(candidate-pitch);}
    }
    return best;
}
ArrangerStyle editableStyle(ArrangerStyle s)
{
    s.version=s.version==3 || s.parts.size()<4 || s.parts.size()>legacyArrangerParts || std::any_of(s.parts.begin(),s.parts.end(),[](const auto& p){return unsigned(p.role)>3;})?3:2;std::uint64_t next=1;for(const auto& section:s.sections)for(const auto& e:section.events)next=std::max(next,e.id+1);
    for(auto& section:s.sections)for(auto& e:section.events)if(!e.id)e.id=next++;
    return s;
}
bool validArrangerStyle(const ArrangerStyle& s) noexcept
{
    if((s.version!=1&&s.version!=2&&s.version!=3)||!validName(s.id)||!validName(s.name)||!validName(s.category)||!validName(s.author)||!std::isfinite(s.tempo)||s.tempo<20||s.tempo>400||s.numerator!=4||s.denominator!=4||s.parts.size()<(s.version==3?1:4)||s.parts.size()>(s.version==3?maxArrangerParts:legacyArrangerParts))return false;
    if((!s.description.empty()&&!validName(s.description))||(!s.tags.empty()&&!validName(s.tags))||(s.version==1&&(!s.description.empty()||!s.tags.empty())))return false;
    for(const auto& p:s.parts){if(!validName(p.name)||unsigned(p.role)>(s.version==3?5:3)||p.bank<0||p.bank>16383||p.program<0||p.program>127||p.channel<1||p.channel>16||p.low<0||p.high>127||p.low>p.high||p.registerRoot<0||p.registerRoot>127||(s.version==1&&p.role==ArrangerRole::drums&&(p.bank!=128||p.channel!=10))||!std::isfinite(p.volume)||p.volume<0||p.volume>2||!std::isfinite(p.pan)||p.pan<-1||p.pan>1||(!p.instrumentHint.empty()&&!validName(p.instrumentHint)))return false;
        for(int n=0;n<128;++n)if(p.drumMap[n]<-1||p.drumMap[n]>127||(s.version==1&&p.drumMap[n]!=n))return false;
        if(s.version<3 && !p.enabled)return false;
        if(s.version==1&&(p.volume!=1||p.pan!=0||!p.instrumentHint.empty()))return false;
    }
    std::array<std::uint64_t,maxStyleEvents> ids{};std::size_t idCount=0,total=0;
    for(const auto& section:s.sections){
        if(section.bars<1||section.bars>8||section.events.size()>maxSectionEvents||(total+=section.events.size())>maxStyleEvents)return false;
        if(section.quantization!=120&&section.quantization!=240&&section.quantization!=480&&section.quantization!=960&&section.quantization!=1920&&section.quantization!=3840)return false;
        if(section.transition<0||section.transition>3||section.next<-1||section.next>7||(section.transition==3&&section.next<0))return false;
        if(s.version==1&&(section.quantization!=3840||section.transition||section.next!=-1))return false;
        for(std::size_t partIndex=0;partIndex<section.parts.size();++partIndex){const auto& p=section.parts[partIndex];if(partIndex>=(s.version==3?s.parts.size():legacyArrangerParts) && p!=StyleSectionPart{})return false;if(p.target<-1||p.target>=int(s.parts.size())||p.velocityPercent<1||p.velocityPercent>200||p.channel<0||p.channel>16||(s.version==1&&p!=StyleSectionPart{}))return false;}
        int previous=-1;std::array<int,30721> changes{};
        for(const auto& e:section.events){if(e.part<0||e.part>=int(s.parts.size())||e.tick<previous||e.tick<0||e.length<1||e.tick>=section.bars*3840||e.length>section.bars*3840-e.tick||e.octave<-2||e.octave>2||e.velocity<1||e.velocity>127||e.degree<0||e.degree>(s.parts[e.part].role==ArrangerRole::drums?127:s.version==1?3:5)||e.chromatic<0||e.chromatic>11||(s.version==1&&(e.chromatic||e.id)))return false;
            if(s.version>=2){if(!e.id||e.id>0x7fffffffffffffffull)return false;ids[idCount++]=e.id;}
            ++changes[e.tick];--changes[e.tick+e.length];previous=e.tick;
        }
        int active=0;for(auto n:changes){active+=n;if(active>int(maxArrangerActiveNotes))return false;}
        for(std::size_t i=0;i<section.events.size();){auto end=i+1;while(end<section.events.size()&&section.events[end].tick==section.events[i].tick)++end;if(end-i>64)return false;i=end;}
    }
    std::sort(ids.begin(),ids.begin()+idCount);for(std::size_t i=1;i<idCount;++i)if(ids[i]==ids[i-1])return false;return true;
}
bool readArrangerStyle(std::istream& in,ArrangerStyle& destination)
{
    ArrangerStyle s;std::size_t count{};
    if(!word(in,"OPENDAW_STYLE")||!(in>>s.version)||(s.version!=1&&s.version!=2&&s.version!=3)||!word(in,"STYLE")||!text(in,s.id)||!text(in,s.name)||!text(in,s.category)||!text(in,s.author)||!(in>>s.tempo>>s.numerator>>s.denominator))return false;
    if(s.version>=2&&(!word(in,"META")||!text(in,s.description,true)||!text(in,s.tags,true)))return false;
    if(!word(in,"PARTS")||!(in>>count)||count<(s.version==3?1:4)||count>(s.version==3?maxArrangerParts:legacyArrangerParts))return false;
    for(std::size_t i=0;i<count;++i){StylePart p;unsigned role{};if(!word(in,"PART")||!text(in,p.name)||!(in>>role>>p.bank>>p.program>>p.channel>>p.registerRoot>>p.low>>p.high)||role>(s.version==3?5:3))return false;p.role=static_cast<ArrangerRole>(role);
        if(s.version>=2){if(!word(in,"PART_EXT")||!(in>>p.volume>>p.pan)||!text(in,p.instrumentHint,true)||!word(in,"DRUM_MAP"))return false;for(auto& n:p.drumMap)if(!(in>>n))return false;}
        if(s.version==3){unsigned on{};if(!word(in,"PART_ENABLED")||!(in>>on)||on>1)return false;p.enabled=on!=0;}s.parts.push_back(std::move(p));}
    std::size_t total=0;for(int i=0;i<8;++i){int index{};auto& section=s.sections[i];if(!word(in,"SECTION")||!(in>>index>>section.bars>>count)||index!=i||count>maxSectionEvents||(total+=count)>maxStyleEvents)return false;
        if(s.version>=2){if(!word(in,"SECTION_EXT")||!(in>>section.quantization>>section.transition>>section.next))return false;for(int p=0;p<int(s.version==3?s.parts.size():legacyArrangerParts);++p){unsigned enabled{};int part{};auto& target=section.parts[p];if(!word(in,"SECTION_PART")||!(in>>part>>enabled>>target.target>>target.velocityPercent>>target.channel)||part!=p||enabled>1)return false;target.enabled=enabled!=0;}}
        for(std::size_t j=0;j<count;++j){StyleEvent e;if(!word(in,"EVENT")||!(in>>e.part>>e.tick>>e.length>>e.degree>>e.octave>>e.velocity))return false;if(s.version>=2&&!(in>>e.chromatic>>e.id))return false;section.events.push_back(e);}}
    if(!word(in,"END_STYLE")||!validArrangerStyle(s))return false;destination=std::move(s);return true;
}
bool writeArrangerStyle(std::ostream& out,const ArrangerStyle& s)
{
    if(!validArrangerStyle(s))return false;
    out<<"OPENDAW_STYLE "<<s.version<<"\nSTYLE "<<std::quoted(s.id)<<' '<<std::quoted(s.name)<<' '<<std::quoted(s.category)<<' '<<std::quoted(s.author)<<' '<<std::setprecision(17)<<s.tempo<<" 4 4\n";
    if(s.version>=2)out<<"META "<<std::quoted(s.description)<<' '<<std::quoted(s.tags)<<'\n';out<<"PARTS "<<s.parts.size()<<'\n';
    for(const auto& p:s.parts){out<<"PART "<<std::quoted(p.name)<<' '<<int(p.role)<<' '<<p.bank<<' '<<p.program<<' '<<p.channel<<' '<<p.registerRoot<<' '<<p.low<<' '<<p.high<<'\n';if(s.version>=2){out<<"PART_EXT "<<p.volume<<' '<<p.pan<<' '<<std::quoted(p.instrumentHint)<<"\nDRUM_MAP";for(auto n:p.drumMap)out<<' '<<n;out<<'\n';}if(s.version==3)out<<"PART_ENABLED "<<p.enabled<<'\n';}
    for(int i=0;i<8;++i){const auto& x=s.sections[i];out<<"SECTION "<<i<<' '<<x.bars<<' '<<x.events.size()<<'\n';if(s.version>=2){out<<"SECTION_EXT "<<x.quantization<<' '<<x.transition<<' '<<x.next<<'\n';for(int p=0;p<int(s.version==3?s.parts.size():legacyArrangerParts);++p){const auto& t=x.parts[p];out<<"SECTION_PART "<<p<<' '<<t.enabled<<' '<<t.target<<' '<<t.velocityPercent<<' '<<t.channel<<'\n';}}for(const auto& e:x.events){out<<"EVENT "<<e.part<<' '<<e.tick<<' '<<e.length<<' '<<e.degree<<' '<<e.octave<<' '<<e.velocity;if(s.version>=2)out<<' '<<e.chromatic<<' '<<e.id;out<<'\n';}}out<<"END_STYLE\n";return bool(out);
}
}

#include <opendaw/bridge/Protocol.h>
#include <charconv>
namespace opendaw::bridge
{
Json object(std::initializer_list<std::pair<juce::String,Json>> values){auto* p=new juce::DynamicObject;for(const auto& [k,v]:values)p->setProperty(k,v);return Json(p);}
Json array(){return Json(juce::Array<Json>{});}
Json id(std::uint64_t n){return juce::String(std::to_string(n));}
bool unsignedId(const Json& v,std::uint64_t& n){if(!v.isString())return false;const auto s=v.toString().toStdString();if(s.empty()||s.size()>20||(s.size()>1&&s[0]=='0'))return false;const auto r=std::from_chars(s.data(),s.data()+s.size(),n);return r.ec==std::errc{}&&r.ptr==s.data()+s.size();}
juce::String encode(const Json& v){return juce::JSON::toString(v,true);}
bool decode(const juce::String& s,Json& v,std::size_t limit){if(s.getNumBytesAsUTF8()>limit)return false;int depth=0;bool quoted=false,escaped=false;for(auto c:s){if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;}else if(c=='"')quoted=true;else if(c=='{'||c=='['){if(++depth>32)return false;}else if(c=='}'||c==']'){if(--depth<0)return false;}}if(depth||quoted)return false;return juce::JSON::parse(s,v).wasOk()&&v.isObject();}
Json failure(const juce::String& c,const juce::String& m){return object({{"ok",false},{"code",c},{"message",m}});}
}

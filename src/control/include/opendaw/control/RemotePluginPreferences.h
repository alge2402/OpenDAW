#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <set>
#include <algorithm>
namespace opendaw::control
{
// Message-thread settings only. A grant has exactly two capabilities: viewing
// the owned plugin surface and sending scoped input to that surface.
class RemotePluginPreferences
{
public:
    int mode{},fps{10},scale{100};bool autoOpen{true};std::uint64_t revocation{};
    void initialise(juce::File file)
    {
        file_=file;if(!file.existsAsFile() || file.getSize()>131072)return;
        const auto v=juce::JSON::parse(file);if(int(v["version"])!=1)return;
        mode=std::clamp(int(v["mode"]),0,2);fps=validFps(int(v["fps"]));scale=validScale(int(v["scale"]));autoOpen=bool(v["autoOpen"]);
        const auto rows=v["grants"];if(rows.isArray() && rows.size()<=256)for(const auto& row:*rows.getArray())
            if(validIdentity(row["identity"].toString()) && row["plugin"].isString() && row["plugin"].toString().length()<=512 && row["action"].toString()=="view_and_scoped_input")grants_.insert(key(row["identity"].toString(),row["plugin"].toString()));
        const auto windows=v["windows"];if(windows.isObject() && windows.getDynamicObject()->getProperties().size()<=256)windows_=windows.clone();
    }
    static bool validIdentity(const juce::String& identity)
    {const auto fingerprint=identity.fromLastOccurrenceOf(":",false,false);return identity.length()>65 && fingerprint.length()==64 && fingerprint.containsOnly("0123456789abcdef");}
    static int validFps(int value){return value==5 || value==15?value:10;}
    static int validScale(int value){return value==125 || value==150 || value==175 || value==200?value:100;}
    juce::String approval(const juce::String& identity,const juce::String& plugin,const juce::String& session) const
    {
        if(!validIdentity(identity) || plugin.isEmpty() || session.isEmpty())return {};
        const auto k=key(identity,plugin);
        if(mode!=0 && grants_.contains(k))return "persistent";
        return sessionGrants_.contains(k+"\n"+session)?juce::String("session"):juce::String{};
    }
    bool allows(const juce::String& identity,const juce::String& plugin,const juce::String& session) const
    {return approval(identity,plugin,session).isNotEmpty();}
    bool grant(const juce::String& identity,const juce::String& plugin,const juce::String& session,bool persistent)
    {
        if(!validIdentity(identity) || plugin.isEmpty() || session.isEmpty())return false;
        const auto k=key(identity,plugin);
        if(!persistent){sessionGrants_.insert(k+"\n"+session);return true;}
        if(mode==0 || grants_.size()>=256 && !grants_.contains(k))return false;
        const auto [entry,inserted]=grants_.insert(k);
        if(!inserted || save())return true;
        grants_.erase(entry);return false;
    }
    void endSession(const juce::String& identity,const juce::String& session)
    {std::erase_if(sessionGrants_,[&](const auto& k){return k.startsWith(identity+"\n") && k.endsWith("\n"+session);});}
    bool revoke(const juce::String& entry)
    {grants_.erase(entry);sessionGrants_.clear();++revocation;return save();}
    juce::StringArray entries() const{juce::StringArray rows;for(const auto& k:grants_)rows.add(k);return rows;}
    juce::var window(const juce::String& host,const juce::String& plugin) const{return windows_[juce::Identifier(windowKey(host,plugin))];}
    bool storeWindow(const juce::String& host,const juce::String& plugin,int width,int height,int zoom)
    {
        if(!windows_.isObject())windows_=juce::var(new juce::DynamicObject);
        const auto k=windowKey(host,plugin);if(windows_.getDynamicObject()->getProperties().size()>=256 && !windows_.hasProperty(k))return false;
        auto v=juce::var(new juce::DynamicObject);v.getDynamicObject()->setProperty("width",std::clamp(width,360,8192));v.getDynamicObject()->setProperty("height",std::clamp(height,240,8192));v.getDynamicObject()->setProperty("scale",zoom);
        windows_.getDynamicObject()->setProperty(k,v);return save();
    }
    bool save() const
    {
        if(file_==juce::File{})return false;
        if(file_.getParentDirectory().createDirectory().failed())return false;
        auto root=juce::var(new juce::DynamicObject);auto* o=root.getDynamicObject();o->setProperty("version",1);o->setProperty("mode",mode);o->setProperty("fps",fps);o->setProperty("scale",scale);o->setProperty("autoOpen",autoOpen);
        juce::Array<juce::var> rows;for(const auto& k:grants_){auto row=juce::var(new juce::DynamicObject);row.getDynamicObject()->setProperty("identity",k.upToFirstOccurrenceOf("\n",false,false));row.getDynamicObject()->setProperty("plugin",k.fromFirstOccurrenceOf("\n",false,false));row.getDynamicObject()->setProperty("action","view_and_scoped_input");row.getDynamicObject()->setProperty("scope","persistent");rows.add(row);}
        o->setProperty("grants",rows);o->setProperty("windows",windows_);
        juce::TemporaryFile temporary(file_);return temporary.getFile().replaceWithText(juce::JSON::toString(root)) && temporary.overwriteTargetFileWithTemporary();
    }
private:
    juce::File file_;std::set<juce::String> grants_,sessionGrants_;juce::var windows_;
    static juce::String key(const juce::String& identity,const juce::String& plugin){return identity+"\n"+plugin;}
    static juce::String windowKey(const juce::String& host,const juce::String& plugin){return host+"|"+plugin;}
};
}

#include <opendaw/ui/Localization.h>
#include <cctype>
#include <cstring>
#include "OpenDAWTranslations.h"

namespace opendaw::ui::l10n
{
Localization& Localization::instance() { static Localization service; return service; }
namespace
{
bool identifier(const juce::String& s, bool key)
{
    return s.isNotEmpty() && s.length()<=128
        && s.containsOnly(key?"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.":"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
}
}
bool Localization::placeholders(const juce::String& text,std::set<juce::String>& names)
{
    names.clear();
    for(int i=0;i<text.length();++i)
    {
        const auto c=text[i];
        if(c!='{' && c!='}')continue;
        if(i+1<text.length() && text[i+1]==c){++i;continue;}
        if(c=='}')return false;
        const int end=text.indexOfChar(i+1,'}');
        if(end<0)return false;
        const auto name=text.substring(i+1,end);if(!identifier(name,false))return false;
        names.insert(name);i=end;
    }
    return true;
}
juce::String Localization::format(const juce::String& text,const Arguments& args)
{
    if(!text.containsAnyOf("{}"))return text;
    juce::String result;
    for(int i=0;i<text.length();++i)
    {
        const auto c=text[i];
        if((c=='{' || c=='}') && i+1<text.length() && text[i+1]==c)
        {result+=juce::String::charToString(c);++i;continue;}
        if(c=='{')
        {
            const int end=text.indexOfChar(i+1,'}');
            if(end>=0){const auto name=text.substring(i+1,end);const auto at=args.find(name);result+=at==args.end()?text.substring(i,end+1):at->second;i=end;continue;}
        }
        result+=juce::String::charToString(c);
    }
    return result;
}
bool Localization::parseCatalog(const juce::MemoryBlock& bytes,Catalog& destination,juce::String& error)
{
    auto fail=[&](const char* message){error=message;return false;};
    if(bytes.getSize()==0 || bytes.getSize()>2*1024*1024)return fail("catalog_size");
    const auto* data=static_cast<const char*>(bytes.getData());
    if(!juce::CharPointer_UTF8::isValidString(data,static_cast<int>(bytes.getSize()))
        || std::memchr(data,0,bytes.getSize()))return fail("catalog_utf8");
    // JUCE's JSON parser recurses into containers. Bound nesting before calling
    // it so even a small damaged catalog cannot exhaust the Windows stack.
    // Quoted/escaped braces are text and do not contribute to the depth.
    int depth=0;bool quoted=false,escaped=false;
    for(size_t i=0;i<bytes.getSize();++i)
    {
        const char c=data[i];
        if(quoted)
        {
            if(escaped)escaped=false;
            else if(c=='\\')escaped=true;
            else if(c=='"')quoted=false;
        }
        else if(c=='"')quoted=true;
        else if(c=='{' || c=='['){if(++depth>16)return fail("catalog_depth");}
        else if(c=='}' || c==']'){if(--depth<0)return fail("catalog_json");}
    }
    juce::var value;const auto result=juce::JSON::parse(juce::String::fromUTF8(data,static_cast<int>(bytes.getSize())),value);
    if(result.failed() || !value.isObject())return fail("catalog_json");
    if(!value["version"].isInt() || int(value["version"])!=1)return fail("catalog_version");
    Catalog catalog;catalog.locale=value["locale"].toString();catalog.nativeName=value["nativeName"].toString();
    if(catalog.locale.length()>32 || !catalog.locale.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")
        || catalog.locale.isEmpty() || catalog.nativeName.isEmpty() || catalog.nativeName.length()>128)return fail("catalog_locale");
    const auto* entries=value["messages"].getArray();if(!entries || entries->isEmpty() || entries->size()>5000)return fail("catalog_entries");
    for(const auto& entry:*entries)
    {
        if(!entry.isObject() || !entry["key"].isString() || !entry["text"].isString())return fail("catalog_entry");
        const auto key=entry["key"].toString(),text=entry["text"].toString();std::set<juce::String> names;
        if(!identifier(key,true) || text.isEmpty() || text.length()>8192 || !placeholders(text,names))return fail("catalog_text");
        if(!catalog.messages.emplace(key,text).second)return fail("catalog_duplicate_key");
    }
    destination=std::move(catalog);error.clear();return true;
}
bool Localization::initialise(const juce::File& directory,const juce::File& preference)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    catalogs_.clear();diagnostics_.clear();missing_.clear();preference_=preference;persistenceFailed_=false;
    auto files=directory.findChildFiles(juce::File::findFiles,false,"*.json");files.sort();
    for(const auto& file:files)
    {
        Catalog catalog;juce::MemoryBlock bytes;juce::String error;
        if(file.getSize()>2*1024*1024 || !file.loadFileAsData(bytes) || !parseCatalog(bytes,catalog,error))
        {diagnostics_.add(file.getFileName()+": "+error);continue;}
        if(std::any_of(catalogs_.begin(),catalogs_.end(),[&](const auto& c){return c.locale==catalog.locale;}))
        {diagnostics_.add(file.getFileName()+": duplicate_locale");continue;}
        catalogs_.push_back(std::move(catalog));
    }
    // Bundled reference catalogs survive missing or damaged external files.
    for(const auto* locale:{"en-US","de-DE"})
    {
        const auto* data=juce::String(locale)=="en-US"?OpenDAWTranslations::enUS_json:OpenDAWTranslations::deDE_json;
        const auto size=juce::String(locale)=="en-US"?OpenDAWTranslations::enUS_jsonSize:OpenDAWTranslations::deDE_jsonSize;
        Catalog catalog;juce::String error;
        if(parseCatalog(juce::MemoryBlock(data,static_cast<size_t>(size)),catalog,error))
        {
            const auto external=std::find_if(catalogs_.begin(),catalogs_.end(),[&](const auto& c){return c.locale==locale;});
            if(external==catalogs_.end())catalogs_.push_back(std::move(catalog));
            else for(const auto& [key,text]:catalog.messages)
            {
                const auto at=external->messages.find(key);std::set<juce::String> expected,actual;
                placeholders(text,expected);
                if(at==external->messages.end() || !placeholders(at->second,actual) || actual!=expected)
                {external->messages[key]=text;diagnostics_.add(juce::String(locale)+": embedded_reference: "+key);}
            }
        }
    }
    const auto reference=std::find_if(catalogs_.begin(),catalogs_.end(),[](const auto& c){return c.locale=="en-US";});
    if(reference==catalogs_.end()){diagnostics_.add("missing_reference_en-US");return false;}
    for(auto& catalog:catalogs_)if(catalog.locale!="en-US")
        for(auto it=catalog.messages.begin();it!=catalog.messages.end();)
        {
            const auto base=reference->messages.find(it->first);std::set<juce::String> expected,actual;
            placeholders(it->second,actual);
            if(base==reference->messages.end() || !placeholders(base->second,expected) || actual!=expected)
            {diagnostics_.add(catalog.locale+": invalid_key_or_placeholders: "+it->first);it=catalog.messages.erase(it);}
            else ++it;
        }
    language_="de-DE";
    if(preference_.existsAsFile() && preference_.getSize()<=64)
    {
        const auto saved=preference_.loadFileAsString().trim();
        if(std::any_of(catalogs_.begin(),catalogs_.end(),[&](const auto& c){return c.locale==saved;}))language_=saved;
        else diagnostics_.add("invalid_saved_locale");
    }
    if(std::none_of(catalogs_.begin(),catalogs_.end(),[&](const auto& c){return c.locale==language_;}))language_="en-US";
    return true;
}
bool Localization::setLanguage(const juce::String& locale)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if(std::none_of(catalogs_.begin(),catalogs_.end(),[&](const auto& c){return c.locale==locale;}))return false;
    // Persist a short allowlisted locale, never project data. TemporaryFile
    // preserves an existing valid preference on write/replace failure.
    persistenceFailed_=false;
    if(preference_!=juce::File{})
    {
        if(preference_.getParentDirectory().createDirectory().failed())persistenceFailed_=true;
        else {juce::TemporaryFile temporary(preference_);persistenceFailed_=!temporary.getFile().replaceWithText(locale+"\n",false,false,"\n") || !temporary.overwriteTargetFileWithTemporary();}
    }
    // All callers and translated widgets belong to the message thread. Finish
    // their update before returning, so the selected locale and visible labels
    // cannot temporarily disagree while another UI callback is being handled.
    if(language_!=locale)
    {
        language_=locale;juce::Typeface::clearTypefaceCache();sendSynchronousChangeMessage();
        auto& desktop=juce::Desktop::getInstance();
        for(int i=0;i<desktop.getNumComponents();++i)desktop.getComponent(i)->sendLookAndFeelChange();
    }
    return !persistenceFailed_;
}
juce::String Localization::translate(const juce::String& key,const Arguments& args) const
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    for(const auto& locale:{language_,juce::String("en-US"),juce::String("de-DE")})
        for(const auto& catalog:catalogs_)if(catalog.locale==locale)
        {
            const auto at=catalog.messages.find(key);
            if(at!=catalog.messages.end())return format(at->second,args);
            if(locale==language_ && missing_.size()<5000)missing_.insert(locale+":"+key);
        }
    if(missing_.size()<5000)missing_.insert(key);
    return "["+key+"]";
}
}

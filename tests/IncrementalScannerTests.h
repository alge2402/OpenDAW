#pragma once
#include "PluginTestFixtures.h"
#include "../src/plugins/PluginScanner.h"
#include <opendaw/model/Diagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <fstream>
#include <stdexcept>
#include <set>

// Runs only against copies under the CTest data directory. Observe actual helper
// launches and registry reloads, rather than duplicating the cache algorithm.
inline void incrementalScannerTest(const juce::StringArray& args,const std::filesystem::path& directory,const std::filesystem::path& executable)
{
    using opendaw::plugins::Scanner;
    auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    std::set<std::string> observedLaunches;
    auto lastObservation=std::chrono::steady_clock::time_point{};
    auto observe=[&](bool force=false)
    {
        const auto now=std::chrono::steady_clock::now();
        if(!force && now-lastObservation<std::chrono::milliseconds(20))return;
        lastObservation=now;
        for(const auto& line:opendaw::diagnostics::recent())if(line.find("\"code\":\"HELPER_STARTED\"")!=line.npos)
        {
            const auto event=juce::JSON::parse(juce::String::fromUTF8(line.c_str()));
            observedLaunches.insert(event["operation_id"].toString().toStdString());
        }
        require(observedLaunches.size()<=4096,"Incremental test evidence exceeded its own bound");
    };
    auto wait=[&](auto condition,int ms=15000)
    {
        const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
        do{observe();if(condition()){observe(true);return;}juce::MessageManager::getInstance()->runDispatchLoopUntil(2);}while(std::chrono::steady_clock::now()<end);
        require(condition(),"Incremental scanner wait timed out");
    };
    auto utf8=[](const auto& p){const auto u=p.u8string();return std::string(reinterpret_cast<const char*>(u.data()),u.size());};
    const auto base=std::filesystem::weakly_canonical(directory);
    const auto data=base/"incremental-work";
    require(data.is_absolute() && data.parent_path()==base && data.filename()=="incremental-work","Unsafe incremental fixture directory");
    std::filesystem::remove_all(data);
    const auto root=data/"plugins",registry=data/"registry";
    std::filesystem::create_directories(root);
    auto copy=[&](const juce::String& source)
    {
        const auto src=std::filesystem::u8path(source.unquoted().toStdString());const auto dst=root/src.filename();
        std::filesystem::copy(src,dst,std::filesystem::copy_options::recursive);return dst;
    };
    const auto plugin=copy(args[1]);
    auto launches=[&]
    {
        // recent() may evict earlier scan phases. Preserve identities as the
        // test runs, rather than mistaking eviction for a cache regression.
        require(opendaw::diagnostics::flush(),"Incremental test evidence did not drain");observe(true);return observedLaunches.size();
    };
    auto scanner=std::make_unique<Scanner>(registry,executable);
    auto scan=[&](bool force=false)
    {
        require(scanner->start({utf8(root)},force).ok(),"Incremental scan request rejected");
        wait([&]{const auto before=std::chrono::steady_clock::now();(void)scanner->entries();(void)scanner->status();require(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(200),"Scanner snapshot blocked GUI");return !scanner->running();});
    };
    scan();require(launches()==1,"First scan must validate exactly one module");
    auto entries=scanner->entries();require(entries.size()==1 && entries.front().status=="OK","First scan failed");
    const auto key=entries.front().description.key,signature=entries.front().fileSignature,checked=entries.front().lastScanUtc;
    require(signature.size()==64 && !checked.empty(),"Persistent signature/timestamp missing");
    const auto mode=args[6];
    if(mode=="incremental_first")return;
    if(mode=="incremental_restart")
    {
        scanner.reset();scanner=std::make_unique<Scanner>(registry,executable);
        wait([&]{return !scanner->entries().empty();});require(launches()==1,"Registry reload instantiated a plugin");
        require(scanner->entries().front().description.key==key,"Registry reload changed plugin identity");
        scan();entries=scanner->entries();require(launches()==1 && entries.front().fileSignature==signature && entries.front().lastScanUtc==checked,"Unchanged restart did not reuse saved result");
    }
    else if(mode=="incremental_new")
    {
        require(args.size()>7,"Missing second QA plugin");copy(args[7]);scan();
        require(launches()==2 && scanner->entries().size()==2,"New module was not selectively validated");
    }
    else if(mode=="incremental_update")
    {
        const auto resource=std::filesystem::is_directory(plugin)?plugin/"incremental-fixture.json":root/"unused.json";
        require(std::filesystem::is_directory(plugin),"Update fixture requires bundled QA plugin");
        std::ofstream(resource)<<"one";scan();require(launches()==2,"Bundle resource addition not detected");
        const auto time=std::filesystem::last_write_time(resource);const auto previous=scanner->entries().front().fileSignature;
        std::ofstream(resource)<<"two";std::filesystem::last_write_time(resource,time);scan();
        require(launches()==3 && scanner->entries().front().fileSignature!=previous,"Same-size update with preserved timestamp was missed");
        require(scanner->entries().front().description.key==key,"Update changed stable plugin identity");
        scan();require(launches()==3,"Updated module was not cached");
    }
    else if(mode=="incremental_duplicate")
    {
        const auto duplicate=root/"second-installation"/plugin.filename();std::filesystem::create_directories(duplicate.parent_path());
        std::filesystem::copy(plugin,duplicate,std::filesystem::copy_options::recursive);scan();
        require(launches()==2 && scanner->entries().size()==2,"Second installation of same class was lost");
        scan();require(launches()==2,"Unchanged duplicate class instantiated again");
    }
    else if(mode=="incremental_paths")
    {
        scanner.reset();const auto file=juce::File(juce::String::fromUTF8(utf8(registry/"registry.xml").c_str()));auto xml=juce::XmlDocument::parse(file);require(xml!=nullptr,"Read path migration fixture");
        for(auto* m:xml->getChildIterator())
        {
            if(m->hasTagName("MODULE"))m->setAttribute("path",m->getStringAttribute("path").replaceCharacter('\\','/'));
            if(m->hasTagName("ENTRY"))
            {auto* p=m->getChildByName("PLUGIN");p->setAttribute("file",p->getStringAttribute("file").replaceCharacter('\\','/'));}
        }
        require(file.replaceWithText(xml->toString()),"Write path migration fixture");scanner=std::make_unique<Scanner>(registry,executable);
        require(scanner->start({juce::String::fromUTF8(utf8(root).c_str()).replaceCharacter('\\','/').toStdString(),utf8(root)}).ok(),"Alias paths rejected");
        wait([&]{return !scanner->running();});require(launches()==1 && scanner->entries().size()==1,"Separator alias invalidated cache or duplicated module");
#if JUCE_WINDOWS
        require(scanner->start({juce::String::fromUTF8(utf8(root).c_str()).toUpperCase().toStdString()}).ok(),"Case alias rejected");
        wait([&]{return !scanner->running();});require(launches()==1 && scanner->entries().size()==1,"Case alias invalidated cache");
#endif
    }
    else if(mode=="incremental_roots")
    {
        require(args.size()>7,"Missing QA synth for saved roots");std::vector<std::string> defaults,custom;
        for(int i=0;i<3;++i){const auto p=data/("default-"+std::to_string(i));std::filesystem::create_directories(p);defaults.push_back(utf8(p));}
        for(int i=0;i<15;++i){const auto p=data/("custom-"+std::to_string(i));std::filesystem::create_directories(p);custom.push_back(utf8(p));}
        const auto source=std::filesystem::u8path(args[7].unquoted().toStdString());const auto synth=std::filesystem::u8path(custom.back())/source.filename();
        std::filesystem::copy(source,synth,std::filesystem::copy_options::recursive);
        scanner.reset();scanner=std::make_unique<Scanner>(registry,executable,defaults);
        require(scanner->start(custom).ok(),"Saved-root scan rejected");wait([&]{return !scanner->running();});require(launches()==2,"Additional saved plugin not validated");
        std::ofstream(synth/"incremental-fixture.json")<<"changed";
        scanner.reset();scanner=std::make_unique<Scanner>(registry,executable,defaults);
        require(scanner->start({}).ok(),"Startup/default scan rejected");wait([&]{return !scanner->running();});require(launches()==3,"Defaults displaced one of the 16 saved paths");
        require(scanner->start({},true).ok(),"Full revalidation request rejected");wait([&]{return !scanner->running();});require(launches()==5,"Full scan did not validate every saved module");
    }
    else if(mode=="incremental_removed")
    {
        // Fixed, explicitly checked child of this test's private data directory.
        require(plugin.parent_path()==root,"Unsafe fixture removal");std::filesystem::remove_all(plugin);scan();
        require(launches()==1 && scanner->entries().front().status=="Datei fehlt" && !scanner->entries().front().processValidated,"Removed plugin was still loadable or disappeared");
        copy(args[1]);scan();require(scanner->entries().front().status=="OK","Reinstalled plugin did not recover");
    }
    else if(mode=="incremental_cache_errors")
    {
        scanner.reset();std::ofstream(registry/"registry.xml",std::ios::trunc)<<"<OPENDAW_PLUGINS><broken";
        scanner=std::make_unique<Scanner>(registry,executable);scan();
        require(launches()==2 && scanner->entries().front().status=="OK","Corrupt registry did not rebuild safely");
        scanner.reset();const auto file=juce::File(juce::String::fromUTF8(utf8(registry/"registry.xml").c_str()));auto xml=juce::XmlDocument::parse(file);
        require(xml!=nullptr,"Rebuilt registry is invalid");xml->setAttribute("cache_version",999);require(file.replaceWithText(xml->toString()),"Write unknown cache version");
        scanner=std::make_unique<Scanner>(registry,executable);scan();require(launches()==3,"Unknown signature version was trusted");
    }
    else if(mode=="incremental_cancel")
    {
        scanner->setTimeout(std::chrono::seconds(120));const auto hang=copy(args[3]);
        require(scanner->start({utf8(root)}).ok(),"Cancel scan rejected");wait([&]{return scanner->activeProcessId()!=0;});scanner->cancel();wait([&]{return !scanner->running();},5000);
        require(scanner->status().find("abgebrochen")!=std::string::npos,"Cancel not reported");
        const auto saved=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(utf8(registry/"registry.xml").c_str())));require(saved!=nullptr,"Cancel damaged registry");
        for(auto* m:saved->getChildIterator())if(m->hasTagName("MODULE"))require(m->getStringAttribute("status")!="interrupted","Cancel left crash quarantine");
        require(hang.parent_path()==root,"Unsafe hang fixture removal");std::filesystem::remove_all(hang);
        const auto before=launches();scanner.reset();scanner=std::make_unique<Scanner>(registry,executable);scan();require(launches()==before && scanner->entries().front().description.key==key,"Cancel invalidated prior healthy cache");
    }
    else if(mode=="incremental_legacy" || mode=="incremental_interrupted")
    {
        scanner.reset();const auto file=juce::File(juce::String::fromUTF8(utf8(registry/"registry.xml").c_str()));auto xml=juce::XmlDocument::parse(file);require(xml!=nullptr,"Read migration fixture");
        if(mode=="incremental_legacy")
        {xml->removeChildElement(xml->getChildByName("MODULE"),true);xml->removeAttribute("cache_version");xml->getChildByName("ENTRY")->setAttribute("favourite",true);}
        else
        {xml->getChildByName("MODULE")->setAttribute("status","interrupted");xml->removeChildElement(xml->getChildByName("ENTRY"),true);}
        require(file.replaceWithText(xml->toString()),"Write migration fixture");scanner=std::make_unique<Scanner>(registry,executable);scan();
        if(mode=="incremental_legacy")
        {require(launches()==2 && scanner->entries().front().favourite,"Legacy migration lost favourite or skipped validation");scan();require(launches()==2,"Migrated registry not reused");}
        else
        {require(launches()==1 && scanner->entries().size()==1 && !scanner->entries().front().processValidated && scanner->entries().front().status.find("Programmabbruch")!=std::string::npos,"Interrupted plugin silently accepted or retried");scan(true);require(launches()==2 && scanner->entries().front().status=="OK","Explicit retry after interruption failed");}
    }
    else if(mode=="incremental_force")
    {
        scan();require(launches()==1,"Unchanged ordinary scan launched helper");scan(true);require(launches()==2,"Full revalidation did not launch helper");
        require(scanner->status().find("zuletzt:")!=std::string::npos,"Last plugin missing from completed progress");
    }
    else if(mode=="incremental_failure")
    {
        const auto crash=copy(args[2]);scan();const auto count=launches();
        require(count==2 && scanner->entries().size()==2,"Failed plugin is not visible");scan();require(launches()==count,"Unchanged failed plugin retried");
        {std::ofstream changed(fixtures::vst3Binary(crash),std::ios::binary|std::ios::app);changed.put('\0');require(changed.good(),"Failed-plugin fixture modification failed");}
        scan();require(launches()==count+1,"Changed failed plugin not retried");
    }
    else require(false,"Unknown incremental scanner case");
}

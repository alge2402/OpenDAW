#pragma once
#include <juce_core/juce_core.h>
#include <filesystem>
#include <stdexcept>

namespace fixtures
{
inline std::filesystem::path vst3Binary(const std::filesystem::path& module)
{
#if JUCE_MAC
    if(std::filesystem::is_directory(module))
    {
        const auto plist=module/"Contents"/"Info.plist";
        const auto xml=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(plist.string().c_str())));
        const auto* dictionary=xml?xml->getChildByName("dict"):nullptr;
        for(auto* key=dictionary?dictionary->getFirstChildElement():nullptr;key;key=key->getNextElement())
        {
            if(!key->hasTagName("key") || key->getAllSubText()!="CFBundleExecutable")continue;
            const auto* value=key->getNextElement();
            const auto name=value?value->getAllSubText().toStdString():std::string{};
            if(name.empty() || name=="." || name==".." || std::filesystem::path(name).filename()!=name)break;
            const auto binary=module/"Contents"/"MacOS"/name;
            if(std::filesystem::is_regular_file(binary))return binary;
        }
        throw std::runtime_error("Native macOS VST3 fixture executable missing");
    }
#endif
#if JUCE_LINUX
    if(std::filesystem::is_directory(module))
    {
        for(const auto& entry:std::filesystem::directory_iterator(module/"Contents"))
        {
            if(!entry.is_directory() || !entry.path().filename().string().ends_with("-linux"))continue;
            const auto binary=entry.path()/(module.stem().string()+".so");
            if(std::filesystem::is_regular_file(binary))return binary;
        }
        throw std::runtime_error("Native VST3 fixture binary missing");
    }
#endif
    return module;
}
inline juce::File scannerExecutable()
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(
#if JUCE_WINDOWS
        "OpenDAWPluginScanner.exe"
#else
        "OpenDAWPluginScanner"
#endif
    );
}
// Linux derives the binary basename from the bundle basename. Preserve a
// loadable native fixture when a scanner test deliberately renames a bundle.
inline void renameCopiedVst3Binary(const std::filesystem::path& source,
                                   const std::filesystem::path& target)
{
#if JUCE_LINUX
    if(source.stem()!=target.stem() && std::filesystem::is_directory(target))
    {
        const auto contents=target/"Contents";
        for(const auto& entry:std::filesystem::directory_iterator(contents))
        {
            if(!entry.is_directory() || !entry.path().filename().string().ends_with("-linux"))continue;
            const auto binary=entry.path()/(source.stem().string()+".so");
            if(std::filesystem::is_regular_file(binary))
                std::filesystem::rename(binary,entry.path()/(target.stem().string()+".so"));
        }
    }
#else
    (void)source;(void)target;
#endif
}
inline void copyVst3Fixture(const std::filesystem::path& source,
                            const std::filesystem::path& target)
{
    std::filesystem::copy(source,target,std::filesystem::copy_options::recursive);
    renameCopiedVst3Binary(source,target);
}
}

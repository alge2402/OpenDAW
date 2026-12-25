function(opendaw_patch_discovery_checkpoint source)
    set(base "${source}/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatHeadless")
    file(READ "${base}.h" header)
    file(READ "${base}.cpp" implementation)
    if(header MATCHES "Reports discovered classes while their factory" AND implementation MATCHES "discovered [(]results[)]")
        return()
    endif()

    macro(replace_checkpoint_anchor variable)
        string(FIND "${${variable}}" "${anchor}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Pinned JUCE discovery checkpoint anchor changed")
        endif()
        string(REPLACE "${anchor}" "${replacement}" ${variable} "${${variable}}")
    endmacro()

    set(anchor [==[

    void findAllTypesForFile (OwnedArray<PluginDescription>&, const String& fileOrIdentifier) override;
    bool fileMightContainThisPluginType (const String& fileOrIdentifier) override;
    String getNameOfPluginFromIdentifier (const String& fileOrIdentifier) override;
]==])
    set(replacement [==[

    void findAllTypesForFile (OwnedArray<PluginDescription>&, const String& fileOrIdentifier) override;

    /** Reports discovered classes while their factory and module are still alive. */
    void findAllTypesForFile (OwnedArray<PluginDescription>&, const String& fileOrIdentifier,
                              const std::function<void (const OwnedArray<PluginDescription>&)>& discovered);
    bool fileMightContainThisPluginType (const String& fileOrIdentifier) override;
    String getNameOfPluginFromIdentifier (const String& fileOrIdentifier) override;
]==])
    replace_checkpoint_anchor(header)

    set(anchor [==[
void VST3PluginFormatHeadless::findAllTypesForFile (OwnedArray<PluginDescription>& results, const String& fileOrIdentifier)
{
    if (! fileMightContainThisPluginType (fileOrIdentifier))
        return;
]==])
    set(replacement [==[
void VST3PluginFormatHeadless::findAllTypesForFile (OwnedArray<PluginDescription>& results, const String& fileOrIdentifier)
{
    findAllTypesForFile (results, fileOrIdentifier, {});
}

void VST3PluginFormatHeadless::findAllTypesForFile (OwnedArray<PluginDescription>& results, const String& fileOrIdentifier,
                                                   const std::function<void (const OwnedArray<PluginDescription>&)>& discovered)
{
    if (! fileMightContainThisPluginType (fileOrIdentifier))
        return;
]==])
    replace_checkpoint_anchor(implementation)

    set(anchor [==[
        for (const auto& d : fast)
            results.add (new PluginDescription (d));

        return;
]==])
    set(replacement [==[
        for (const auto& d : fast)
            results.add (new PluginDescription (d));

        if (discovered)
            discovered (results);

        return;
]==])
    replace_checkpoint_anchor(implementation)

    set(anchor [==[
        for (const auto& d : DescriptionLister::findDescriptionsSlow (*host, *pluginFactory, File (file)))
            results.add (new PluginDescription (d));
    }
}
]==])
    set(replacement [==[
        for (const auto& d : DescriptionLister::findDescriptionsSlow (*host, *pluginFactory, File (file)))
            results.add (new PluginDescription (d));

        if (discovered)
            discovered (results);
    }
}
]==])
    replace_checkpoint_anchor(implementation)

    file(WRITE "${base}.h" "${header}")
    file(WRITE "${base}.cpp" "${implementation}")
endfunction()

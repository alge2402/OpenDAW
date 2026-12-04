#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/control/CommandService.h>
#include <functional>

namespace opendaw::bridge::cluster
{
// All public methods are message-thread methods. Scans, hashes and font loads
// run on a private worker. Public catalogues never contain executable paths.
class HostResources final
{
public:
    using Sender=std::function<bool(const juce::String&,const Json&)>;
    using Authorizer=std::function<std::uint64_t(const juce::String&)>;
    HostResources(control::CommandService&,juce::String node,std::filesystem::path,Sender,Authorizer);
    ~HostResources();
    void pump();
    void cancelLocalSoundFontAssignment();
    void receive(const juce::String&,std::uint64_t,const Json&);
    juce::String addSoundFontDirectory(const std::filesystem::path&);
    juce::String removeSoundFontDirectory(std::size_t index);
    juce::String scanSoundFonts();
    Json localSoundFontSources() const;
    Json catalog(const juce::String& host,const juce::String& type) const;
    juce::String refresh(const juce::String& host,const juce::String& type);
    juce::String command(const juce::String& host,const Json& action);
    Json operation(const juce::String& request) const;
    juce::String localNode() const;
    control::RemotePluginPreferences& preferences();
    juce::String hostLabel(const juce::String&) const;
    bool watchEditor(const juce::String& host,const juce::String& request,const juce::String& session);
    Json editorStatus(const juce::String& request) const;
    std::shared_ptr<const control::EditorFrame> editorFrame(const juce::String& request) const;
    control::Result submitEditorInput(const juce::String& request,const control::EditorInput&);
    bool editorInput(const juce::String& request,const control::EditorInput& input)
    {return submitEditorInput(request,input).ok();}
    void closeEditor(const juce::String& request);
    void setCommandAuthorization(std::function<bool(const juce::String&,unsigned)>);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Thread-safe verified local identity registry. Only local scanning registers
// paths. Incoming peer strings cannot register filesystem locations.
std::string resolveLocalSoundFont(const std::string& host,const std::string& hash);
}

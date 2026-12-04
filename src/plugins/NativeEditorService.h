#pragma once
#include "NativeEditorSurface.h"
#include <opendaw/control/Result.h>
#include <opendaw/control/RemotePluginPreferences.h>
#include <functional>
namespace opendaw::plugins
{
struct NativeEditorHandle
{
    std::shared_ptr<void> instance;juce::Component::SafePointer<juce::Component> editor;juce::String pluginIdentity;
};
class NativeEditorService final:private juce::Timer
{
public:
    using Finder=std::function<NativeEditorHandle(model::ObjectId)>;
    using SurfaceFactory=std::function<std::unique_ptr<NativeEditorSurface>(juce::Component&)>;
    explicit NativeEditorService(Finder,SurfaceFactory={});
    ~NativeEditorService() override;
    control::Result request(model::ObjectId,const std::string& request,const std::string& peer);
    control::Result requestAuthorized(model::ObjectId,const std::string&,const std::string&,const std::string&,const std::string&,control::RemotePluginPreferences*,control::EditorRequester={});
    std::vector<control::EditorStatus> activeEditors() const;
    control::EditorStatus status(const std::string&) const;
    std::shared_ptr<const control::EditorFrame> frame(const std::string&) const;
    control::Result input(const std::string&,const std::string& token,const control::EditorInput&);
    void close(const std::string&,bool dismiss=false);
    void closeAll();
    bool approveForTest(const std::string&); // Local C++ QA fixture only; no RPC can call this.
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    void timerCallback() override;
};
}

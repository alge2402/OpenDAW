#pragma once
#include <opendaw/control/RemoteEditor.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::plugins
{
struct NativeEditorCapture
{
    juce::Image pixels;int logicalWidth{},logicalHeight{};double capturedMs{},costMs{};juce::String error;
};
// GUI/control owner only. No monitor/desktop capture or global input injection.
class NativeEditorSurface
{
public:
    virtual ~NativeEditorSurface()=default;
    virtual NativeEditorCapture capture(juce::Component&)=0;
    virtual bool input(juce::Component&,const control::EditorInput&,juce::String& error,control::Error& reason)=0;
    virtual juce::String name() const=0;
};
std::unique_ptr<NativeEditorSurface> createNativeEditorSurface(juce::Component&);
#if JUCE_MAC
bool activateNativeEditorTestApplication();
#endif
}

#pragma once
#include <opendaw/bridge/HostResources.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
std::unique_ptr<juce::DocumentWindow> createRemoteEditorViewer(bridge::cluster::HostResources&,const juce::String& host,const juce::String& request,const juce::String& session,model::ObjectId slot=0);
// Direct C++ QA seam for an explicitly owned test window; never an MCP/RPC tool.
bool exerciseRemoteEditorViewerForTest(juce::DocumentWindow&,int zoom,double logicalX,double logicalY,int kind,double wheel=0);
}

#pragma once
#include <opendaw/bridge/HostResources.h>

namespace opendaw::bridge
{
// Shared by the MCP dispatcher and the reconnect regression. Mutations never
// use the explicit read-refresh path.
inline bool prepareHostCatalogTarget(cluster::HostResources& resources,
                                     const juce::String& host,
                                     bool explicitTrackReadRefresh)
{
    if(host.isEmpty())return false;
    if(bool(resources.catalog(host,"tracks")["online"]))return true;
    // refresh() verifies the current authenticated authorizer before replacing
    // the stale catalogue session. Only an explicit read may bootstrap it.
    return explicitTrackReadRefresh && resources.refresh(host,"tracks").isEmpty();
}
}

// Hotfix 2 appends to the immutable complete 393-definition baseline.
for(const auto* name:{"host_gateway_read","host_gateway_call"})
{
    add(name,juce::String(name)=="host_gateway_read"?read:edit,
        {str("host_id",true,64),ref("host_revision"),ref("host_generation"),Field{"song_id","string",true,0,64},Field{"song_generation","string",true,0,64},str("tool_name",true,96)},
        "Route one existing tool through the authenticated owner control channel. Select the exact host and use host_get_context.gateway_guards. arguments omit request/epoch/host guards; the owner supplies its own verified guards. Read accepts only existing read tools; call accepts mutations and inherits all nested action groups and critical confirmation. Poll the returned controller operation, then any explicit owner-operation poll hint; pending never means completed. No recursive gateway, third-host fallback, SSH or HTTP MCP.");
    out.back().schema["properties"].getDynamicObject()->setProperty("arguments",object({{"type","object"},{"properties",object({})},{"additionalProperties",true}}));
    out.back().schema["required"].getArray()->add("arguments");
}
add("cluster_get_gateway_status",read,{},"Read the central MCP entry, authenticated peers, locally saved rights and known actual worker authorization state. Unknown remote rights remain unknown until an owner view is ready. No private keys, permission changes or capability tokens.");

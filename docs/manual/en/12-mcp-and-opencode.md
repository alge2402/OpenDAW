# 12 MCP and OpenCode

[Previous](11-cluster.md) · [Contents](README.md) · [Next](13-settings.md) · [Deutsch](../de/12-mcp-und-opencode.md)

## 1. Choose a connection and prepare OpenDAW

MCP gives a client access to the running DAW. **stdio** starts the bundled MCP server locally under the same user as OpenDAW. **HTTPS** connects OpenCode to a separately launched TLS gateway, for example on the Windows master. The gateway uses the local DAW connection. Forwarding to the Linux worker also requires authenticated cluster connectivity and authorization on the target host.

For the graphical HTTP(S) listener controls, see [MCP Server – Setup and management](16-mcp-server.md).

![MCP server settings in an isolated Windows profile](../assets/mcp-settings.png)

1. Start OpenDAW. Open **Options → AI / MCP and Cluster Preparation…** and select **AI Bridge aktiv (lokales Lesen)** (enable the AI bridge for local reading).
2. Start in **Read only** mode. The status shows the local named pipe on Windows or the Unix socket on Linux.
3. For OpenCode **2.4.3**, use one of the linked examples as `opencode.json` in the OpenCode project folder. Use one connection initially. Edit the paths if you installed or unpacked the package elsewhere. Start OpenCode from the configuration folder and open a session. Use `/mcps` to see the connection status. With the OpenCode service running, you can also run `opencode mcp list` from that folder.

## 2. Local stdio

- [OpenCode example for Windows](../reference/opencode-stdio-windows.json). Replace the example path `X:/OpenDAW-QA/OpenDAW-MCP-Server.exe` with the server executable's absolute path. Setup defaults to `%LOCALAPPDATA%\Programs\OpenDAW`.
- [OpenCode example for Linux](../reference/opencode-stdio-linux.json). The path applies to the DEB package. Run the client in the same login session as OpenDAW so it uses the correct `XDG_RUNTIME_DIR`.

If you test OpenDAW with a custom IPC suffix, set `OPENDAW_AI_PIPE_SUFFIX` to the same value in the client. The example uses `OPENDAW_MCP_READ_ONLY=1` to start the transport in read-only mode.

## 3. Authenticated HTTPS on the Windows gateway

1. Obtain a trusted TLS certificate with a Subject Alternative Name (SAN) matching the hostname or IP you will use, plus the corresponding key. The following example binds to loopback. Both programs run on the Windows master and the certificate contains `127.0.0.1` as an IP SAN.
2. Provide `OPENDAW_MCP_HTTP_TOKEN` to the gateway and OpenCode processes from your secret store. The gateway expects 32 random bytes encoded as **64 lowercase hex characters**. Keep the key and token out of configuration files, session logs, and projects.
3. Start the gateway from the Windows installation folder. Substitute your certificate paths:

```powershell
.\OpenDAW-MCP-Server.exe --https --bind 127.0.0.1 --port 8443 --path /mcp --cert 'C:\certs\gateway.pem' --key 'C:\certs\gateway-key.pem'
```

4. Use the [OpenCode HTTPS configuration](../reference/opencode-https-windows.json). It sends the bearer header over TLS and uses `protocol: "legacy"` for the HTTP transport. Make the trusted issuing CA available to the OpenCode process, for example through `SSL_CERT_FILE` and `NODE_EXTRA_CA_CERTS` if required by the client. Keep certificate verification enabled.
5. For a client on another LAN computer, bind the gateway to its actual private interface address instead of `127.0.0.1`. Update the URL, certificate SAN, and gateway `--host` option if using DNS. Scope incoming TCP traffic to the intended client and port. OpenCode sends its token to the Windows gateway. Configure TLS authentication between OpenDAW hosts separately. [Cluster pairing](11-cluster.md)

## 4. Target hosts and permissions

| Task | Procedure |
| --- | --- |
| Read versions and project state | Begin at the gateway with `get_application_info` and `get_project_info`. Check the session name and status in the dialog. |
| Select a worker as the target | Read `cluster_list_hosts`. For remote calls, pass the exact `host_id` and use the appropriate wrapper, such as `host_gateway_read` or `host_gateway_call`. Obtain revision, epoch, and project values required by the schema from the correct host. Check the target's remote authorization. |
| Approve a write | For stdio, remove the read-only transport variable from the example. For HTTPS, explicitly start the gateway with `--allow-writes`. Then grant DAW permission. **Confirm each write** queues a specific action. Review it, click **Allow selected action once (60 seconds)**, and retry the same request with the same `request_id`. |
| Grant session groups | Select **Authorize action groups per client session**, the correct client, and only the groups it needs. Available groups are **Tracks / transport**, **MIDI / clips**, **Mixer / automation**, **Instruments / plugins**, **Cluster**, **Projects / files**, and **Edit instruments and SoundFonts**. Selecting a group still leaves any additional approvals in place. |
| Approve project file and folder access | Add the intended folder in the DAW, enable file access in approved folders if required, and approve the individual file action. Deleting, discarding, and overwriting also require **Allow deletion / discarding / overwriting**. The settings apply on the host that owns the file system being accessed. |
| Revoke permissions | Revoke the relevant client or peer and remove approved directories if needed. **Revoke saved and current permissions** clears saved and current grants. If a gateway token is disclosed, stop the listener and rotate it. |

For **401**, check the process variable and the Bearer header. For **403**, check the gateway's Host and Origin requirements. For a TLS failure, check the hostname, SAN, and CA. For `approval_required` or a denied write, check the transport mode, target, revision, and local DAW authorization. If MCP replies with the DAW unavailable, first check the named pipe suffix or Unix socket.

The [tool reference](../reference/README.md) links all 461 definitions including schemas and the status of the four unsupported commands retained for compatibility. [OpenCode documentation](https://opencode.ai/docs/mcp-servers/) · [MCP transport specification](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)

## 5. Prepare and load Kontakt 8 through MCP

On Windows x64, this workflow uses the local Kontakt 8 VST3 editor. The AI selects the track and files and prepares a specific load. You run the OpenDAW-generated request in Kontakt. OpenDAW checks the reply from Kontakt and captures the resulting state in the project.

To request access, ask the AI to call `mcp_access_ping`. OpenDAW opens the permissions dialog. [Access ping and session timeout](16-mcp-server.md#temporary-sessions-and-access-ping)

In ChatGPT Desktop, use the local STDIO server `opendaw` with the worker beside the running OpenDAW application. After changing the path, open a new local session and verify registration by calling `kontakt8_search_instruments`. OpenDAW serves all 461 tools over multiple pages. [ChatGPT Desktop and tool discovery](16-mcp-server.md#persistent-grants-over-stdio)

1. List existing tracks with `list_tracks` and use the unique ID of a MIDI track. Confirm the ID if tracks share the same name. `kontakt8_find_plugin` looks for the Kontakt 8 class validated by the VST3 scanner. `kontakt8_attach` attaches it to an empty MIDI instrument slot or reuses the track's existing Kontakt 8 instance. Check actual instantiation with `kontakt8_get_status`. Any other instrument already assigned to the track is preserved.
2. Under **Options → AI / MCP and Cluster Preparation**, approve the library folder for file access. `kontakt8_search_instruments` scans it for existing `.nki` files. Call the tool again after `scanning`. Filter by name, library or category. Categories are derived from library and path names. Use a narrower folder if the catalogue is truncated. `kontakt8_list_snapshots` lists `.nksn` files in matching snapshot subfolders.
3. Stop playback. `kontakt8_prepare_load` takes the track ID, instrument ID and optionally an associated snapshot ID. In Kontakt, enable developer features under **Options → Developer** if needed. In the opened editor for that track, use **Run Lua script…** (`F11`) to run the file provided by OpenDAW within five minutes. The script loads a new instrument into an empty rack. To change the snapshot of the same confirmed instrument later, use `snapshot_only: true`.
4. Call `kontakt8_finish_load` with the track and operation IDs. It reports `instrument_confirmed` after Kontakt returns an instrument name, the selected instance changes state and OpenDAW captures it into the project. `kontakt8_get_status` shows the most recent confirmation in the current project session. Save the project as usual, then check the sound by playing MIDI notes.

Attaching Kontakt requires **Instruments / Plugins**. Preparing a load and capturing it also require **Instrument and SoundFont editing**. A client with a persistent key grant needs an approved folder scope that includes the content. Use the existing OpenDAW dialog for temporary and persistent MCP grants.

Example prompt: “Use my existing Piano MIDI track and show its ID. Search the approved library folder for The Grandeur. Prepare it with Concert Hall and wait for me to run the generated file in Kontakt.”

| Message | Check |
| --- | --- |
| `kontakt_not_in_catalog` | Check installation, x64 architecture and the VST3 scan. |
| `kontakt8_search_instruments is not a function` or `Unknown tool` | Check the client's STDIO worker path. An older worker can connect to the current DAW while advertising only 401 tools. Use the bundled worker and open a new session. |
| `permission_denied` or `stdio_client_credential_invalid` | Check both instrument groups and the current session's STDIO credential. To use a temporary grant, open a new session without the expired key. |
| `path_denied` or `instrument_unavailable` | Check the approved folders and search again if a file moved. |
| `kontakt_not_ready` | Wait for instantiation and check the host message from `kontakt8_get_status`. |
| `kontakt_waiting_for_user` or `kontakt_receipt_incomplete` | Check developer options, the intended editor, and any Kontakt dialog about missing samples or licensing. |
| `kontakt_target_unconfirmed` | Check the track and the editor in which you ran the script. |

The catalogue describes accessible files. A `.nicnt` file registers a library. Use Kontakt's own browser for browser content without an accessible `.nki` file. A snapshot holds one instrument's settings. The VST3 state stored by OpenDAW can contain the entire rack. The Lua API reports completion of the snapshot call, and you can also check the snapshot name in the rack. Linux supports the file-based catalogue. The native Kontakt 8 load workflow requires Windows x64. Kontakt Library Browser](https://support.native-instruments.com/support/solutions/articles/69000879713-kontakt-how-to-load-kontakt-libraries) · [Kontakt Lua API · [Kontakt system requirements](https://www.native-instruments.com/products/kontakt)

## 6. VST3 instruments and presets through MCP

1. Use `list_tracks` and select the unique ID of an existing MIDI track. `list_vst3_instruments` filters the scanner catalogue by name, vendor, class, category, kind, and availability. `attach_vst3_instrument` takes the selected entry's `plugin_key`, `class_id`, and `version`. It reuses the matching slot or fills an empty instrument slot on the track.
2. Call `get_vst3_capabilities` with `track_id` and `slot_id`. If it returns `vst3_not_ready`, wait for the native host. Writes also need the current `instance_id`. `list_vst3_programs` returns the names and zero-based indices of the host's available programs.
3. For a file, call `search_vst3_presets` with an approved `root` and the `class_id`. Repeat the query without `refresh` until it returns `ready`. `query` searches names, available descriptions, and declared sound character. `category` filters on the instrument category in the file metadata. If metadata is absent, search by name and compare the sounds by ear. `get_vst3_preset_info` checks the chosen `preset_id` in the background. Once ready, it returns a short-lived `preset_token` for the validated file snapshot.
4. Stop playback. Use `load_vst3_program` with `program_index` or `load_vst3_preset` with `preset_token`. Both require write permission, the current project revision, the bridge epoch, and a unique request ID. The project change can be undone.
5. Check the program name reported by the plugin and `state_matches_project` with `get_vst3_current_preset`. For file presets, the load report distinguishes changed and identical native state. The active preset filename is unavailable through this interface. Save the project and check the sound if needed.

For The Grandeur and other Kontakt libraries, follow the Kontakt workflow in section 5. `instrument_browser` identifies the available adapter or reports missing integration for known internal browsers. For general VST3 programs, OpenDAW exposes the JUCE program selector. A plugin can manage additional lists for other internal units.

| Message | Check |
| --- | --- |
| `track_instrument_occupied` | Check the current assignment. Use the plugin browser for an intentional instrument replacement. |
| `preset_token_unavailable` or `plugin_identity_mismatch` | Refresh the active instance and validated file. Check the component ID. |
| `program_unavailable` or `preset_unconfirmed` | Check the available programs. You can check the sound in the editor if verification is unavailable. |
| `path_denied` or `permission_denied` | Check the approved folder and action groups. |
| `outcome_unknown` | Keep the request ID and check the current state before starting another change. |

[Grants and session changes](16-mcp-server.md#vst3-preset-grants-and-session-changes)

## 7. Control VST3 plugin windows through MCP

1. Find the exact host ID with `plugin_list_hosts`. Use `local_node` for a local editor. For a cluster editor, choose the paired worker. If a different worker is selected, switch to the intended host first. Get the host revision, project generation, and song ID with `cluster_list_tracks`. On a worker, start a catalogue refresh with `refresh: true`, then poll without requesting another refresh.
2. Find the loaded slot through `plugin_get_state`. The row's `id` is the slot ID and `channel` is its track ID. Call `plugin_request_remote_window` with the host, slot, track, and current project and write guards. Poll `plugin_get_remote_window_status`. When it reports `approval_required`, the person at the target host approves that window.
3. Call `plugin_remote_window_get_frame` with the `operation_id`. Verify that the client can actually display or interpret the JPEG image block. Send one input event at a time with a current `frame_id` and logical editor coordinates. Use `plugin_remote_window_frame_info` to confirm delivery of that event. Retrieve a new frame and check the plugin's response.
4. Use `plugin_capture_state` to capture the confirmed change, and poll `cluster_get_operation` for completion. To reuse the state, name it with `plugin_save_preset`. Get the `preset_id` from `plugin_list_presets` and restore it with `plugin_set_preset`. Check the completed operation and then inspect the editor or plugin state. Use current revisions for every write.
5. End the editor grant with `plugin_close_remote_window`. The plugin instance stays loaded on its track.

### FM8 and FM Rhodes example

Open FM8 on a test track. Find **FM Rhodes** in the built-in browser. The **FM7 Legacy**, **Piano/Keys**, and **Electric Piano** filters can narrow the list. Start with a click on a visible control and check its delivery sequence. Load the entry with the mouse gesture FM8 expects. If the editor expects a double-click, send two complete clicks at the same position within the Windows double-click interval. In a fresh frame, check the active sound name at the top of the plugin. Capture the state after confirming **FM Rhodes**. You can optionally save the state as **FM8 - FM Rhodes** in the OpenDAW preset catalogue. A highlighted result or a changed CRC cannot identify the loaded sound.

### Kontakt 8 and The Grandeur example

Open the Kontakt 8 instance on a test track. Find and load **The Grandeur**. Select **Concert Hall** if the installed library and Kontakt version supply that snapshot. Confirm the loaded instrument and snapshot in the editor, then capture state. The [Kontakt Lua workflow](#5-prepare-and-load-kontakt-8-through-mcp) remains available. Use separate file dialogs at the target host.

[Permissions, image format and troubleshooting](16-mcp-server.md#graphical-vst3-control-and-troubleshooting)

[Previous](11-cluster.md) · [Contents](README.md) · [Next](13-settings.md) · [Deutsch](../de/12-mcp-und-opencode.md)

## OpenCode CLI and Desktop

CLI connectivity to the local worker was checked on Windows and Ubuntu in a separate workspace. Copy the configuration snippet for your client version from **Options → MCP Server**. OpenCode 1.x and 2.x use different JSON structures. In the CLI, check the server with **/mcps** or `opencode mcp list`. `OPENDAW_MCP_READ_ONLY=1` makes the transport read-only. With `0`, local OpenDAW group grants and individual approvals determine write access.

In OpenCode Desktop, open the same workspace, use the appropriate server configuration and check the connection from that client. If launched through the desktop, check that any required environment variables are available to that process. The separate OpenCode Desktop end-to-end check remains open. The CLI results and personal cluster acceptance are recorded in the release report.

![MCP server settings on the Ubuntu QA VM](../assets/ubuntu-mcp.png)

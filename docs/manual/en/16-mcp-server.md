# 16 MCP Server – Setup and management

[Previous](15-reference.md) · [Contents](README.md) · [Next](17-keyboard.md) · [Deutsch](../de/16-mcp-server.md)

## Start and stop the server

The MCP server connects OpenCode and other clients to the running OpenDAW application. **Options → MCP Server** manages the bundled worker for **Streamable HTTP**. The client still starts its own local worker for **stdio**. Both transports use the local AI/MCP bridge to reach the DAW. Existing DAW and cluster permissions continue to apply. [MCP and OpenCode](12-mcp-and-opencode.md)

![Active loopback listener with write requests enabled in the QA profile](../assets/managed-mcp-settings.png)

1. Open **Options → MCP Server** and select a mode, protocol, and port. The initial setting is **Local**. The server stays disabled until you start it.
2. Generate a token if you use token authentication. For HTTPS, choose a certificate and key. **Check certificate** tests those files while the server is stopped and displays the expiry date.
3. Click **Start MCP Server**. **Active** appears after the listener and local bridge pass their checks. Then copy the connection details.
4. **Apply** saves the settings. When the server is active, it restarts the managed worker with the new settings. Update affected clients after changing the port, protocol, or token.
5. **Stop MCP Server** closes the managed listener and its sessions. Independently launched workers and the local bridge remain available. **Start with OpenDAW** takes effect when the option is enabled and you close OpenDAW with the server running. A manually stopped listener stays off the next time OpenDAW opens.

## Modes and settings

| Setting | Behaviour |
| --- | --- |
| **Local** | Binds to `127.0.0.1`. **Automatic** selects HTTP. Any local process that reaches the token-free endpoint can read. Each write requires approval. |
| **LAN** | Binds to an explicitly entered private IPv4 address. **Automatic** selects HTTPS. You can explicitly select HTTP, which requires a token. HTTP sends the token and data unencrypted. |
| **Remote** | Binds to an explicitly entered private IPv4 address, such as a VPN address. Requires HTTPS and a token. OpenDAW leaves public addresses, router forwarding, and firewall rules to the administrator. |
| **TCP port** | Defaults to `48160`. Values from 1 to 65535 are accepted. The endpoint is always `/qa/streamable-mcp`. |
| **Client hostname** | Optional DNS name used by the client. If empty, the bind address is used. The Host header and certificate name must match the endpoint used by the client. |
| **PEM certificate / private PEM key** | Supply your certificate with any required intermediates and the matching key file. You can reuse existing gateway files when they match the client endpoint. OpenDAW checks the format, key pair, name, and dates. Trust the issuing CA in the client and protect the private key file from other users. Cluster pairing and gateway TLS are separate configurations. |
| **Allow write requests** | Available for local HTTP and for HTTPS with a token. The default is read-only. Authorize writes under **Options → AI / MCP and Cluster Preparation**. |

For a local test without a certificate, use `http://127.0.0.1:48160/qa/streamable-mcp`. Turn off the token only when intended. For LAN HTTP choose **LAN**, **HTTP**, your private address, and a token. Replace the address in `http://LAN-ADDRESS:48160/qa/streamable-mcp` with the address of your OpenDAW computer. For LAN HTTPS or Remote, use **Automatic** or **HTTPS + certificate**. The certificate must cover the IP address or DNS name used by the client.

## Tokens and OpenCode

**Generate token** uses 32 random bytes encoded as 64 lowercase hex characters. The field is masked. **Show**, **Hide**, and **Copy token** act on explicit clicks. **Apply** or **Start** replaces a previous token with the new one. Existing clients must update their token. Windows uses DPAPI to protect the saved value. Linux uses a user-owned profile directory with mode 0700 and a token file with mode 0600. Settings store a reference. Protect profile backups and clipboard contents as well.

**Copy connection details** generates the configuration for the active HTTP(S) listener. Select **OpenCode 2.x** or **OpenCode 1.x** to match your client and save the output as `opencode.json` in your workspace. For authenticated endpoints, provide `OPENDAW_MCP_HTTP_TOKEN` to the OpenCode process on the client. The copied connection details include only the environment variable reference. In token-free local mode, the `headers` block is absent. Check the connection with **/mcps** in OpenCode 2.x or `opencode mcp list` in 1.x.

This example uses the 2.x format for token-free loopback HTTP. In 1.x, the server goes directly under `mcp`, and the `codemode` field is omitted. [OpenCode 1.x to 2.x migration](https://opencode.ai/docs/migrate-v1/)

```json
{
  "mcp": {
    "servers": {
      "opendaw-local": {
        "type": "remote",
        "url": "http://127.0.0.1:48160/qa/streamable-mcp",
        "oauth": false,
        "codemode": false
      }
    }
  }
}
```

For HTTP or HTTPS with a token, add `"headers": {"Authorization": "Bearer {env:OPENDAW_MCP_HTTP_TOKEN}"}`. For HTTPS, set `url` to the HTTPS endpoint, such as `https://daw.example.test:48160/qa/streamable-mcp`. The client must be able to resolve the name, and the certificate must cover it.

**Copy OpenCode stdio** uses the actual path of the bundled worker and the IPC suffix. The command ends in `.exe` on Windows. The Linux package can also supply its library search path. On both platforms, use the same login session as OpenDAW and enable the local AI/MCP bridge if needed. [Windows stdio example](../reference/opencode-stdio-windows.json) · [Linux stdio example](../reference/opencode-stdio-linux.json) · [HTTPS example](../reference/opencode-https-windows.json)

## Write over local HTTP

1. Choose **Options → MCP Server → Local** and **HTTP** or **Automatic**. The default endpoint is `http://127.0.0.1:48160/qa/streamable-mcp`. Enable **Allow write requests** and start the server or select **Apply**. Local HTTP needs no certificate.
2. Open **Options → AI / MCP and Cluster Preparation** and select **Confirm each write**. Without a token, each write still requires separate approval in group mode. With a token, choose **Authorize action groups per client session**, select the session, check **Tracks / Transport** and **MIDI / Clips**, for example, and select **Grant for session**.
3. Connect OpenCode and call `get_application_info`. The dialog shows the reported client name, the session identifier for selection in the DAW, transport, authentication status, active groups, and the time until expiry if idle. A display name does not verify the application.
4. Ask OpenCode to create a MIDI track named **MCP-Test**. If it receives `approval_required`, select the `create_midi_track` entry and check the client, session identifier and arguments in the details. Select **Allow selected action once (60 seconds)** or **Reject selected action**. Retry an approved request before expiry in the same session with identical arguments, `request_id`, revision and bridge epoch. The track appears in the Arranger. Approve a MIDI clip and its notes individually, or use the appropriate group grant.
5. Use **Revoke this session only** to remove its groups and pending approvals. A new request may need approval again. Temporary HTTP grants end on disconnect, inactivity, or restart. Under the conditions below, OpenDAW can restore groups for the verified client identity in a new session.

Token-free HTTP is limited to loopback. Keep the random HTTP session identifier private. The DAW shows a separate identifier for selection. When a token is configured, the listener checks the bearer header on every request. File and destructive operations continue to use folder, additional permission, and approval checks. LAN HTTP with a token remains read-only.

## Persistent write grants for local HTTP

### Prepare OpenDAW

Under **Options → MCP Server**, select **Local** mode, **HTTP** and port `48160`. The address is `127.0.0.1`. Enable **Token authentication** and **Allow write requests**. If a token hasn't been set up yet, click **Generate token**. Click **Start MCP Server**, or select **Apply** if the server is already running. Wait for **Active**. Enable **Start with OpenDAW** if the listener should come back when OpenDAW starts.

Under **Options → AI / MCP and Cluster Preparation**, enable the local bridge and **Allow grants by action group**. Use a separate key for each client and complete the initial grant within 15 minutes of issuing the key.

**Capture the client key first, then the bearer token.** The OpenDAW buttons replace the clipboard contents. **Create HTTP client key** copies the secret key once. Save it in your password manager as soon as you load it into the shell, before copying the token. **Copy OpenCode config with client key** copies a JSON configuration template with environment-variable references. If you want to use the template, copy it after you've captured both credentials.

### Windows – Load the key and token in PowerShell

1. Type the following line **without pressing Enter**.

   ```powershell
   $env:OPENDAW_MCP_CLIENT_KEY = (Get-Clipboard).Trim()
   ```

   In OpenDAW, open **Options → AI / MCP and Cluster Preparation** and click **Create HTTP client key**. Return to PowerShell, press Enter, and check the format.

   ```powershell
   $env:OPENDAW_MCP_CLIENT_KEY -cmatch '^[0-9a-f]{64}$'
   ```

2. In the same PowerShell session, type this line **without pressing Enter**.

   ```powershell
   $env:OPENDAW_MCP_HTTP_TOKEN = (Get-Clipboard).Trim()
   ```

   In OpenDAW, open **Options → MCP Server** and click **Copy token**. Press Enter in PowerShell and check the format.

   ```powershell
   $env:OPENDAW_MCP_HTTP_TOKEN -cmatch '^[0-9a-f]{64}$'
   ```

Both checks should return `True`. This confirms each value's format. Verify authentication in OpenCode in the next step.

### Linux – Load the key and token in Bash

Run Bash in the same graphical session as OpenDAW. The examples use `wl-paste` on Wayland. On X11, use `xclip -selection clipboard -o` in place of `wl-paste --no-newline` in both lines. If neither clipboard tool is available, use the hidden prompts under **Load credentials after a restart**.

1. Type the first line **without pressing Enter**. Under **Options → AI / MCP and Cluster Preparation**, click **Create HTTP client key**. Press Enter in Bash and check the format with the second line.

   ```bash
   export OPENDAW_MCP_CLIENT_KEY="$(wl-paste --no-newline)"
   [[ $OPENDAW_MCP_CLIENT_KEY =~ ^[0-9a-f]{64}$ ]] && printf 'OK\n' || printf 'Invalid\n'
   ```

2. Type the next assignment **without pressing Enter**. Under **Options → MCP Server**, click **Copy token**. Press Enter in Bash and check the format.

   ```bash
   export OPENDAW_MCP_HTTP_TOKEN="$(wl-paste --no-newline)"
   [[ $OPENDAW_MCP_HTTP_TOKEN =~ ^[0-9a-f]{64}$ ]] && printf 'OK\n' || printf 'Invalid\n'
   ```

`OK` confirms each value's format. Verify authentication in OpenCode in the next step.

### Configure and connect OpenCode 2.4.3

In `opencode.json` or `opencode.jsonc` in the OpenCode workspace, add `opendaw-local` under `mcp.servers`. If `mcp` or `servers` already exists, merge into that section and keep the other OpenCode entries. The entry needs both headers with the environment-variable references shown here.

```json
{
  "mcp": {
    "servers": {
      "opendaw-local": {
        "type": "remote",
        "url": "http://127.0.0.1:48160/qa/streamable-mcp",
        "oauth": false,
        "headers": {
          "Authorization": "Bearer {env:OPENDAW_MCP_HTTP_TOKEN}",
          "X-OpenDAW-Client-Key": "{env:OPENDAW_MCP_CLIENT_KEY}"
        }
      }
    }
  }
}
```

The bearer token authenticates access to the listener. The client key identifies the client to OpenDAW for the persistent grant. [OpenCode MCP server documentation](https://opencode.ai/docs/mcp-servers/)

Run these commands from the OpenCode workspace in the same PowerShell or Bash session where you set both variables. The new OpenCode background service can then inherit the variables from that shell.

```
opencode service stop
opencode
```

In OpenCode, open `/mcps`. The expected status is **`opendaw-local Connected`**. This confirms the MCP connection. To enable persistent write access, grant and test it next.

### Grant the client persistent write access

1. Run `get_application_info` in OpenCode.
2. In OpenDAW, open **Options → AI / MCP and Cluster Preparation** and use **Select a current MCP client session** to choose the connected **HTTP Loopback** session. Check the transport, authentication and public client ID.
3. Select the action groups you want, such as **Tracks / Transport** and **MIDI / Clips** for a MIDI test. Select any further groups and features individually.
4. Click **Authorize this client permanently**. Review the client ID, groups, features and folders in the dialog and confirm the grant.
5. Run `get_application_info` again. Then ask OpenCode to create a MIDI track called **MCP-Test** in a test project. Check that the track appears in the Arranger.

Use **Select a stored STDIO or HTTP client** to manage an existing grant even if the client is offline. Choose **Edit persistent grant** or **Revoke persistent HTTP grant**. Changes apply to existing and new sessions. After revocation, the client needs a newly issued key and a new grant.

### Load credentials after a restart

Save the two values in separate entries in a password manager. Keep both values out of the manual, test logs, JSON configuration, shell profiles and command history. Clear the clipboard after loading the values and remove the entries from clipboard history if it is enabled.

With the same client key and unchanged server token, OpenDAW can reapply the saved groups to a new session. Use the same OpenDAW user profile. After token rotation, use the new token, create a new key for each client and confirm its grant again.

**Windows.** When opening a new PowerShell session, paste each saved value at its hidden prompt. The commands set the variables for that PowerShell session and its child processes.

```powershell
$env:OPENDAW_MCP_CLIENT_KEY = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW client key' -AsSecureString))).Password.Trim()
$env:OPENDAW_MCP_HTTP_TOKEN = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW bearer token' -AsSecureString))).Password.Trim()
```

**Linux.** When opening a new Bash session, paste each saved value at its hidden prompt. `export` passes the variables to child processes of that Bash session. You can also use these commands during initial setup by pasting the client key before copying the token.

```bash
IFS= read -rs -p 'OpenDAW client key: ' OPENDAW_MCP_CLIENT_KEY
printf '\n'
IFS= read -rs -p 'OpenDAW bearer token: ' OPENDAW_MCP_HTTP_TOKEN
printf '\n'
export OPENDAW_MCP_CLIENT_KEY OPENDAW_MCP_HTTP_TOKEN
```

Check the formats as above. To restart, run `opencode service stop` followed by `opencode` from the same shell. Check the connection under `/mcps`.

Persistent grants contain the selected action groups and features. External file access and destructive operations have separate switches. File actions stay within allowed directories and require the appropriate save, export, create, or overwrite permissions. Overwriting an existing project file requires both the overwrite feature and the destructive permission. Critical actions still require approval of the exact request. Token-free HTTP supports individual confirmations. The new persistent grant applies exclusively to writable local HTTP with token authentication. HTTPS, LAN, and stdio use their respective transport permissions.

## Save and check AI/MCP permissions

Open **Options → AI / MCP and Cluster Preparation**. Under **General settings**, choose whether the local bridge runs, the write mode, and which folders and file operations are available to the bridge. **Allow grants by action group** selects group mode. The switch itself leaves each session and host awaiting authorization. **Save settings and grant** saves the general settings in the local OpenDAW profile. They apply when you reopen the window and restart the application.

**Reconnect paired cluster at startup** starts the already enabled cluster configuration the next time OpenDAW opens. The cluster uses its existing pairing and TLS authentication. **Recover cluster project at startup** controls recovery of the last saved cluster state on the master. Configure HTTP(S) listener startup separately under **Options → MCP Server**. For stdio, the client starts the worker.

1. Connect the client and call a tool such as `get_application_info` so the session appears in OpenDAW. Select the current client session or a paired host. Selection loads the target's permissions. The status line shows the effective write grant. The selection starts empty when you reopen the dialog.
2. For a client session, choose **Read only**, **Music editing**, **Production**, **Custom**, or **Action groups with per-operation approvals**. Groups cover tracks and transport, MIDI and clips, mixer and automation, instruments and plugins, cluster, projects and files, and instrument and SoundFont editing. The Custom profile also has separate options for effects, audio export, saving projects, creating files, and overwriting approved project files. Production includes effects, export, and saving, and has two separate options for file access. Folder scope and the checks for critical operations continue to apply.
3. Use **Grant for session** for a temporary grant. It applies to the selected session. For a persistent client grant, select a verified local program identity and use **Save settings and grant**. A matching session receives the grant on its next access. An updated client or worker program may require a new grant. Host grants save the action groups for the TLS identity authenticated at save time. A host whose fingerprint has changed needs a newly verified grant.
4. Check the message under **Persistent permissions**. With the selection empty, OpenDAW confirms which general settings were saved and explains which identity a persistent grant requires. Local HTTP with token authentication has dedicated controls for stored HTTP clients.
5. Use **Revoke this session only** to remove its current grant. A persistent grant can still apply to a new session. **Revoke selected client** also removes the persistent grant for the identified application. **Revoke host grant** removes the selected stored MCP host grant. **Revoke saved and current permissions** removes all MCP grants, disconnects cluster control, and resets the write mode, file options, and cluster startup options.

### Temporary sessions and access ping

Under **Options → AI / MCP and Cluster Preparation**, set **MCP session idle timeout (min)** to **1–60 minutes**. New and existing settings default to **5 minutes**. Changes apply immediately. **Save settings and permissions** keeps the setting for the next launch.

The timeout applies to HTTP(S) and local clients without a verified permission profile. An MCP tool call from the session resets its countdown. When the session expires, its temporary grants and related single-action decisions expire. A single-action approval remains valid for 60 seconds. An active local client with a verified identity and an assigned permission profile is exempt from the idle timeout.

Explicitly ask the AI to send an access ping. The MCP tool `mcp_access_ping` takes empty arguments `{}` and opens **AI / MCP and Cluster Preparation**. With the AI Bridge enabled, the requesting session is selected. You grant permissions in the dialog. With OpenDAW running and the AI Bridge disabled, the local STDIO worker running as the same operating system user can still open the dialog. Enable the bridge and repeat the call to register the session. HTTP(S) needs the bridge enabled and follows the regular access rules. JSON-RPC ping remains a connection check. Use the access ping when you need to request permission.

### Persistent grants over STDIO

A STDIO session belongs to its running worker. Restarting the worker changes its PID and session ID. OpenDAW recognizes the authorized client by a separately issued STDIO key. The displayed MCP client name helps you find the session. A key proves possession. Any process with the key and access to the local bridge can use the grant. Use a separate key per client.

1. Under **Options → AI / MCP and Cluster Preparation**, enable the local bridge and **Allow grants by action group**.
2. Click **Create STDIO client key**. Save the key that OpenDAW copies once in a password manager and pass it as `OPENDAW_MCP_STDIO_CLIENT_KEY` in the worker's environment before launching. OpenDAW issues HTTP and STDIO keys separately.
3. Start the bundled worker through your client. Use `OpenDAW-MCP-Server.exe` on Windows and `OpenDAW-MCP-Server` on Linux. Keep any existing IPC suffix settings. Call `get_application_info`.
4. Select the connected **STDIO** session. The dialog shows the client name, transport, PID, session, verification status, public client ID, current and saved groups, and the last successful key authentication.
5. Select the groups you want. Click **Authorize this client permanently** and confirm the scope. Complete the initial grant within 15 minutes of issuing the key. In a test project, try a read and an authorized edit, such as `create_midi_track` with **Tracks / Transport**.
6. Restart the worker with the same key. `get_application_info` should show the same `stdio_client_id` with a new `session_id`. Repeat the authorized write.

**Windows.** Use a hidden prompt when the trusted launcher inherits its environment from this PowerShell session.

```powershell
$env:OPENDAW_MCP_STDIO_CLIENT_KEY = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW STDIO client key' -AsSecureString))).Password.Trim()
```

**Linux.** Pass the key from Bash under the same user account to the trusted launcher.

```bash
IFS= read -rs -p 'OpenDAW STDIO client key: ' OPENDAW_MCP_STDIO_CLIENT_KEY
printf '\n'
export OPENDAW_MCP_STDIO_CLIENT_KEY
```

Keep the value out of configuration files, scripts, command arguments, chat history and logs. Clear the clipboard and any clipboard history afterwards. OpenDAW stores a verifier and action groups in the local profile. Windows protects the store with DPAPI. On Linux the profile folder uses mode `0700` and the store uses `0600`.

**ChatGPT Desktop.** In the local desktop environment, open **Settings → MCP servers**. Edit the existing `opendaw` entry or add a STDIO server with that name. Use the worker from the same package as the running OpenDAW application. When switching installations, update the command and any configured working directory together. The shared local `config.toml` entry can forward an environment variable for an existing persistent grant.

```toml
[mcp_servers.opendaw]
command = 'X:/OpenDAW-QA\OpenDAW-MCP-Server.exe'
env_vars = ["OPENDAW_MCP_STDIO_CLIENT_KEY"]
```

Adjust the path and start the local Codex host with the key in its environment. Existing STDIO configuration still works without a key. If the launcher cannot securely pass the key, use a temporary grant or the HTTP procedure above with OpenCode. [Official local MCP server documentation](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

After changing the configuration, start a new local chat session so the client launches the worker and loads its tools. The full OpenDAW catalogue contains 461 tools. Direct MCP clients follow every `nextCursor` in `tools/list`. The [multicore DSP tools](../reference/mcp-dsp.md) follow the Kontakt and VST3 entries. `get_application_info` reports the running DAW's tool count. Verify the function registered in the chat by calling `kontakt8_search_instruments`. If you configured an explicit tool selection in your client, check that it includes the call. A Kontakt load request needs both instrument action groups and an approved library folder. An expired STDIO key blocks writes. Remove it to use a temporary session grant or renew the persistent grant with a newly issued key. [Kontakt 8 workflow and Lua step](12-mcp-and-opencode.md#5-prepare-and-load-kontakt-8-through-mcp) · [OpenAI documentation on tool selection](https://learn.chatgpt.com/docs/extend/mcp)

**Dot through Desktop Commander.** The tested terminal route can start the local worker and make MCP calls. The terminal interface supplies no verifiable Dot or conversation identity. For the shared service, use **Grant for session** or confirm the exact operation. Persistent authorization tied to Dot through this access path remains unverified. It requires a trusted launcher that forwards a separate credential exclusively to the authorized caller's worker. [Desktop Commander terminal features](https://desktopcommander.app/help/getting-started/what-is-desktop-commander#what-it-can-do)

**Edit or revoke.** Use **Select a stored STDIO or HTTP client** and choose the public ID. To change the action groups and features, choose **Edit persistent grant** and explicitly confirm. **Revoke persistent grant** applies to running and new sessions. After revocation, issue a new client key. If `stdio_credential_state` shows `unknown`, `revoked` or `expired`, check how the launcher passes the key and issue a new key as needed. `transport_read_only: true` indicates a read-only worker, for example when it runs with `OPENDAW_MCP_READ_ONLY=1`.

External files must be within both an approved folder for the bridge and the scope confirmed for the client. Creating files, saving, exporting and overwriting require the corresponding features. Critical file and destructive operations also require approval of the exact request.

## Status icon and diagnostics

![Green MCP status icon with a ready listener](../assets/managed-mcp-indicator.png)

The lower-right icon is grey when the server is off, yellow/orange while starting or stopping, green when ready, and red on error. Click it for the current status, start/stop, settings, copied connection details, connection information, and diagnostics.

| Message or symptom | Check |
| --- | --- |
| **Failed to get tools** | Check the endpoint, the **Active** state, the connection in your client, and `protocol: "legacy"` for OpenCode 2.x over HTTP(S). |
| **401 Unauthorized** | Check the bearer token and client key in the OpenCode process and their mapping to `Authorization` and `X-OpenDAW-Client-Key`. After token rotation, update the credentials and restart OpenCode. An invalid client key may also surface when granting or testing write access. |
| **HTTP 400 from a plain GET request** | The server can reject a plain GET as an incomplete MCP request. Check the initialized connection under `/mcps`. |
| **`No MCP servers configured`** | Check the workspace, configuration file and `mcp.servers.opendaw-local`. Set both variables, then run `opencode service stop` and `opencode` from the same shell. |
| **Client-key check returns `False` or `Invalid`** | The clipboard may contain the JSON template or bearer token. Load the saved key or, if it was lost, issue a new one with **Create HTTP client key**. |
| **`ECONNREFUSED`** | Check that the listener shows **Active** under **Options → MCP Server** and that its address and port match the OpenCode URL. |
| **Persistent grant unavailable** | Run `get_application_info` and check that the current connected HTTP session is selected. Also check group mode, token authentication, the write setting and the session's association with the issued client key. |
| **TLS certificate error** | Check expiry, the hostname/IP, the PEM chain, and client CA trust. |
| **Port in use** | Choose a free port and copy a fresh configuration. Any other listener continues independently. |
| **Worker fails to start** | Check **Show diagnostics**, the bundled worker beside the executable, and the local IPC error. |
| **MCP connection drops** | Check status, network, and whether the worker restarted. Establish fresh sessions after a restart. |
| **Invalid token** | Enter or generate 64 lowercase hex characters without whitespace. |
| **Server is reachable but `tools/list` fails** | Check `initialize`, `notifications/initialized`, the current session ID, and client protocol mode. For tool calls, also check the local AI/MCP bridge and DAW permissions. |
| **A new tool is not callable in desktop chat** | Check the client's worker path, the complete paginated list, and any configured tool selection. Start a new local chat session after updating the path. |
| **Grant missing after reopening or restarting** | Check the save message and select the connected client or host again. A new session receives a persistent grant only when its verified identity matches. If saving fails, check the reported cause and whether the local profile can be written. |
| **HTTP client unknown, expired, or invalid after token change** | Check `X-OpenDAW-Client-Key`, the client ID, and the active OpenCode profile. When the key expires or is revoked, or after token rotation, create a new key and confirm its groups again. |
| **`transport_read_only: true`** | Check **Allow write requests** and reconnect after changing it. LAN HTTP is read-only. |
| **`write_authorized: false`** | This is normal on token-free HTTP. Approve the exact operation after `approval_required`. On authenticated HTTP in group mode, check the current session and its action groups. |

## VST3 preset grants and session changes

Catalogue and state queries are read-only. For preset files, approve the folder for file access under **AI / MCP**. A client with a persistent key grant needs a folder scope covering the source. Search runs in the background. A file token lasts up to 90 seconds and identifies the validated bytes. Loading checks the current folder grant again.

Attaching requires **Instruments / Plugins**. Program and file preset changes also require **Instrument and SoundFont editing**, with **Projects and files** required for a file preset. Depending on the grant mode, loading the file requires approval for that exact operation. Each write checks the current project revision, bridge epoch, and request ID. Temporary operations stay tied to their session. The same persistently verified client can resume a prepared Kontakt 8 operation within five minutes. The track, plugin instance, project revision, bridge epoch, and grants must still be valid. For `kontakt_operation_unavailable`, check these conditions and prepare the operation again if needed.

[Load programs and preset files](12-mcp-and-opencode.md#6-vst3-instruments-and-presets-through-mcp)

## Graphical VST3 control and troubleshooting

Opening and controlling the editor requires a writable MCP session, the **Instruments / Plugins** group, and **Effects and plugin parameters** when using permission profiles. Per-operation mode still requires local approval for each write. Approve the editor window separately at the target host. The operation belongs to the original MCP session and project session. A cluster call also depends on the worker's grants and authenticated TLS connection. After revocation, disconnect, target changes, or an editor close, obtain a new window authorization.

`plugin_remote_window_get_frame` returns an MCP content block of type `image` with `mimeType: image/jpeg`. Each JPEG is bounded to 64 KiB and 1200 × 900 image pixels. `width` and `height` are the editor's logical dimensions. Convert an image position using `x = image_x × width / image_width` and the corresponding formula for `y`. `frame_id` and input sequence values are decimal strings. Pass `after_frame_id` to request a newer frame. Poll again later after `frame_unchanged`.

`plugin_remote_window_input` supports `move`, `down`, `up`, `wheel`, `key_down`, `key_up`, and `release`. Supply `x` and `y` for pointer events, and the button for clicks (left 1, right 2, middle 3). Keyboard events take an explicit key code from 1 to 255. A `queued` reply confirms acceptance. Match the returned sequence against `delivered_input_sequence` when `input_status` is `delivered`. A frame with the matching `input_sequence` was captured after delivery. Verify the effect in the plugin. After `input_pending`, poll for the status. After `input_unconfirmed`, reopen the editor and inspect its state before attempting another input.

On Windows, pointer events address the approved window or its visible, enabled child windows in the same process. The client or cluster viewer may stay in the foreground. An individual plugin may request focus itself after a click. Keyboard input requires focus inside the approved editor on the target host. Windows Graphics Capture supplies the images. Editors that use the global cursor for wheel input may reject scoped scrolling. Linux supports X11 or XWayland with XComposite. The native backend's existing focus requirements apply on Linux.

For `window_input_rejected`, read `reason` for the cause. After asynchronous delivery to a worker, `plugin_remote_window_frame_info` reports a rejection as `input_status: rejected` with `input_reason`. `delivered_input_sequence` still identifies the last delivered event.

| Message | What to check |
| --- | --- |
| `target_window_not_focused` | Activate the approved editor on the target host for keyboard input. |
| `modal_dialog_blocking` | Close the blocking dialog or menu, or finish the local window operation on the target host. |
| `window_handle_invalid`, `window_closed`, `window_not_authorized` | Check the instance and its grant on the target host. Open a new editor operation if the window or grant changed. |
| `host_session_mismatch` | Check the authenticated connection and host selection. Reopen the editor operation on the correct host. |
| `stale_frame`, `frame_unavailable` | Retrieve a fresh image and check the coordinates again. |
| `input_queue_full`, `input_pending` | Check the input sequence and current frame first. Then decide whether the action is still needed. |
| `native_input_rejected` | Check whether the plugin supports the input type. For wheel or global shortcut issues, use available parameter controls or the local editor. |

If a client cannot interpret the MCP image block, use a client that decodes `ImageContent` or the built-in remote editor. `plugin_remote_window_frame_info` reports dimensions and sequences. This metadata alone provides no visual end-to-end verification in ChatGPT Desktop.

[Previous](15-reference.md) · [Contents](README.md) · [Next](17-keyboard.md) · [Deutsch](../de/16-mcp-server.md)

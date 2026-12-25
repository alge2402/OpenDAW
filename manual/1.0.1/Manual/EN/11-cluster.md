# 11 Windows–Linux cluster

[Previous](10-audio-export.md) · [Contents](README.md) · [Next](12-mcp-and-opencode.md) · [Deutsch](../DE/11-cluster.md)

## 1. Prepare both hosts

This example uses a Windows master called **windows-master** and a Linux worker called **linux-worker**. The addresses and port in the table are **examples for illustration only**. Enter the actual addresses of your own hosts.

| Setting | windows-master | linux-worker |
| --- | --- | --- |
| Role | Windows x64, Master-Host | Linux x64, Worker-Host |
| Local IPv4 | `192.0.2.20` | `192.0.2.21` |
| Allowed peer IP (/32 example) | `192.0.2.21/32` | `192.0.2.20/32` |
| TCP port | `48264` | `48264` |

1. Run the same OpenDAW build on both computers. Connect them over a private LAN with directly reachable physical IPv4 interfaces. Use one master per worker. Workers connect directly to their master.
2. On both hosts, open **Options → Cluster...**. Select **Master-Host** or **Worker-Host** and confirm the role and limits. Select the local LAN interface with its current address and enter the same TCP port on both hosts. OpenDAW defaults to `47500`.
3. Enable the cluster, confirm that you checked the LAN interface, direct route and local firewall, and enter the other host's exact IP as a `/32` where possible. Apply the settings and start the worker on the Linux host if it is stopped. Some controls retain German labels, including **Rolle / Limits bestätigen**, **Cluster aktivieren**, **Einstellungen anwenden**, and **Worker starten**.

> **Warning:** Keep both firewalls enabled. If a rule is needed, scope it to the relevant program, selected TCP port, private network profile, and exact peer IP. OpenDAW's allowlist and the operating system firewall are separate controls.

## 2. Authenticate both hosts and connect


1. On both sides, open **Pairing**. Under **This host**, use **Save pairing file …** to export each public JSON card. Use **Copy SHA-256** to provide your host certificate fingerprint to the other side through an independent trusted channel. For example, read it directly from the other computer. The card contains the public certificate.
2. On each host, use **Open pairing file …** to open the other computer's card. Check its actual Host LAN IP and enter the independently obtained SHA-256 value. Select **Verify certificate**, confirm the independent comparison, then confirm **Trust host …** locally. Repeat the confirmation on the other computer. Private keys stay on their respective hosts.
3. Switch to **Hosts and jobs**. Select the peer. If its IP is still blocked, confirm **Add selected IP to allowlist …** for the right address. Enable the link with **Verbinden** (Connect). Wait for authenticated connection status. Each side validates the other's certificate identity using mutual TLS.

## 3. Link a cluster track to a worker master track

![Cluster host track with host assignment and Live/Render controls](../assets/cluster-track.png)

1. Open a project on the master and add a **Cluster host track** from **Tracks**. Assign the authenticated worker in its track header or context menu.
2. Choose **Offer host master track for linking** in the context menu. On the worker, open **Options → Cluster... → Hosts and jobs** and confirm **Link an offered host master track…**. Select a suitable existing track or **Create a new worker master track**. Check binding and synchronization on both hosts. TLS authenticates the connection. Linking assigns the track.
3. To edit the worker from the master, select the worker in the cluster workspace. Grant viewing, editing, project file access, and critical actions separately on the target host in the **Remote-Steuerung** (Remote control) tab. You can also carry out the next steps directly on the worker.

## 4. Play MIDI, assign a remote instrument, and hear PCM

1. Create a MIDI track with a clip under the linked master track on the worker. If using the remote view with edit permission, check the target host before each change. The worker processes the clip notes and runs its instrument locally.
2. Scan or import the instrument on the worker. Select it in that host's instrument window and assign it to the MIDI track. When browsing from the master, select the worker in **Instruments from:** and refresh its catalogue. QA optionally used **B102 FS Strings** on Linux and **A002 ConcertPiano** on a local Windows MIDI track. Use them if you already have your own SoundFonts. [Instruments and plugins](07-instruments-and-plugins.md)
3. Select **Live** on the cluster host track and start the master's transport. Check the worker bus meter and then the cluster track meter on the master. The master mixer offers fader, pan, mute and solo for the incoming PCM. The worker controls its internal tracks and bus. [Mixer and automation](08-mixer-and-automation.md)

### Approve a remote plugin window

Open the VST3 editor through the remote viewer or MCP. The **Remote-Pluginfenster freigeben** dialog appears on the host running the plugin. It shows the hostname, verified host ID, plugin, slot, and the requested permission to view the plugin image and send pointer and keyboard input. Use **Details** to inspect and copy the full host ID and the TLS certificate SHA-256 fingerprint.

| Button | Scope |
| --- | --- |
| **Einmal zulassen** (Allow once) | This window operation. The next operation requires a new approval. |
| **Für diese Sitzung zulassen** (Allow for this session) | This host and plugin during the current authenticated connection. |
| **Host + Plugin dauerhaft zulassen** (Always allow this host and plugin) | The verified host ID, certificate, and plugin ID, including after reconnecting or restarting. A second confirmation is required. The button is available when the local policy permits saved approvals. |
| **Ablehnen** (Deny) | Ends the window request without approval. |

The dialog starts with focus on **Ablehnen**. Use Tab or Shift+Tab to move between controls and Space to activate the focused button. Escape denies the request. Enter grants no permission.

The window title on the worker and the remote viewer show the active scope. On the host running the plugin, **Options → Cluster… → Remote-Plugins** lists active approvals with host, plugin, and slot. The same tab lets you select and revoke saved rules. Revocation ends active grants and clears session approvals. Closing the editor ends its window operation. After a connection or plugin change, open a new operation. A changed certificate identity requires fresh approval.

On a Windows worker, pointer events can reach a valid plugin window in the background. Keyboard input requires focus inside the approved editor. Handle separate blocking dialogs on the worker. [Graphical VST3 control and troubleshooting](16-mcp-server.md#graphical-vst3-control-and-troubleshooting)

### Live audio startup and the sine instrument

After TLS authentication and track linking, the master prepares its audio backend and render graph. The worker loads the assigned instrument, restores its state, and builds a private render graph for returned PCM. The master requests blocks before playback. Once the Live returns on the current connection have enough buffered PCM, the master schedules the shared transport start.

The initial deadline is eight seconds. If all waiting tracks have confirmed graph preparation or a ready worker graph, the same request can wait for up to 16 seconds in total. **Stop**, a track binding change, or a disconnect can end the pending request. If the request expires, the PCM return can still recover in the background. Select Play again when it is ready.

The master needs a running output device for audible playback and its audio callbacks. The worker renders the Live return in a separate software render graph at the sample rate requested by the master. The Live return requires no local Windows playback device. Optional local worker playback uses its own device settings.

A track deliberately assigned to **Sine** plays a sine tone. If the sine tone is unexpected, check the worker's instrument assignment and VST3 slot. The Live graph reports a required plugin or media failure. The return stays silent while PCM is missing.

## 5. Save, export, and reconnect

1. Save a connected project on the master using **File → Save**. Choose the destination in the central save dialog. Wait for the participating hosts to report completion. When reopening the project, wait for a valid synchronized worker state. Back up the media and instruments on the hosts that use them.
2. Switch the cluster track to **Render**, start **Render**, and wait for an up-to-date worker render. Repeat it after changes on the worker. Export **Master Mix** in stereo or **Separate Tracks (Stems)** on the master. A cluster track stem contains its assigned worker bus. Export on the worker if you need separate files for individual worker tracks. [Audio export](10-audio-export.md)
3. After an interruption, select the worker in **Hosts and jobs** and use **Wiederverbinden** (Reconnect). If needed, use **Worker neu starten** (Restart worker) locally on the worker. Wait for TLS, track binding, and synchronization. Check the meter before resuming work.

| Message or symptom | Check |
| --- | --- |
| IP blocked or no direct route | Selected physical interface, actual private peer IP, host allowlist, and TCP firewall rules at both ends. |
| Certificate or fingerprint mismatch | Stop pairing. Verify the current SHA-256 fingerprint independently. Trust a confirmed replacement identity after repeating local confirmation. |
| Connected with no binding or synchronization | Role, accepted track link, project synchronization, and status under **Hosts and jobs**. |
| Live audio is starting or diagnostics show **clusterAudioStartTimeout** | Check the master output device, worker connection, and readiness of the affected Live track. The **LIVE_AUDIO_START** event in the **cluster_transport** diagnostic log includes the operation, track, target host, last phase, elapsed time, and deadline. **cluster_dsp** records worker graph startup and resource errors. |
| No returned PCM | Check **Live**, worker running state, instrument assignment, worker bus, and master mix. |
| Stale render or failed job | Restore worker and connection health, then render again. Check the export range before exporting. |

**Hosts and jobs** displays connection and job status. Use **Help → System Diagnostics…** to review local devices and OpenDAW status. [Troubleshooting](14-troubleshooting.md)

[Previous](10-audio-export.md) · [Contents](README.md) · [Next](12-mcp-and-opencode.md) · [Deutsch](../DE/11-cluster.md)

## Accepted cluster WAV workflow

1. Restore the connection and the track binding. Open the saved cluster project and check instruments, buses, and clips on the participating hosts.
2. Switch each required cluster track to **Render**, start the job, and wait for successful completion. Refresh the render after changing clips, routing, instruments, or automation.
3. Export the **master mix** to **WAV** on the master and check the file. The personal acceptance run used this sequence. Live PCM serves playback and does not replace the preparation render.

On restart, a trusted host can reconnect through its saved identity and connection. Full recovery depends on the same authorized peers and accessible project media. After opening, check the connection, tracks, instruments, clips, and MIDI notes. Use **Reconnect** and wait for synchronization when needed.

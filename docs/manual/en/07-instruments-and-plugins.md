# 07 Instruments and plugins

[Previous](06-midi-and-piano-roll.md) · [Contents](README.md) · [Next](08-mixer-and-automation.md) · [Deutsch](../de/07-instrumente-und-plugins.md)

## SoundFonts, built-in sounds, and presets

![SoundFont editor preset view](../assets/soundfont.png)

1. Open **Plugins → Instruments / SoundFonts**. Select the destination under **MIDI-Spur / Group-Sound** (MIDI track or group sound).
2. Choose **SF2/SF3 laden...** (load SF2/SF3) and open your file. Select the library and preset. **Instrument zuweisen** (assign instrument) applies the bank and program to the track. **Sinus-Fallback** selects the built-in sine.
3. Use **Datei austauschen...** (replace file) to relink a missing or moved bank. Check the bank, program, and sound afterwards. The default SoundFont option can supply MIDI tracks automatically. Large banks need sufficient file, sample, and RAM budgets. Unload unused banks before reducing a budget.
4. Use **OpenDAW Sampler...** to edit your own sample zones. In the [SoundFont editor](#soundfont-editor), edit your own SoundFont project separately from its original bank. Presets describe reusable instrument settings. Keep the referenced media available when restoring a preset.

**Optional examples:** A002 ConcertPiano for the local piano track and B102 FS Strings for a string track on the Linux worker. These are separately obtained Roland Fantom X SoundFonts. The package does not include them. Select the library and the preset shown by your file. QA used bank 0, program 0 in both tested individual files. For other files, follow the preset list they contain.

## SoundFont editor

1. Open **Tools → SoundFont Editor**. **Inspect SF2…** opens an SF2 or SF3 bank for inspection. Use **Als Bearbeitungskopie übernehmen** (make an editable copy) to work on a copy when the bank allows conversion.
2. In **Instruments and zones**, import your own samples and set the note range, velocity range, root note and loop as needed. In **Presets**, assign instruments to a bank and program.
3. Choose **Prepare preview** and audition the preset on the preview keys. Save the editable project as `.odsfproj`. Use **Export SF2…** to make a bank for the instrument browser.

## Scanning and using VST3 plugins

![VST3 browser from OpenDAW 1.0.1 QA](../assets/vst3-browser.png)

1. Install the native x64 plugin on the target host. Open **Plugins → VST3 Browser / Scan / Instruments** and start a scan or add a search path. Wait for the plugin status. Use the search, vendor, type, and category filters.
2. For a sound generator, choose a plugin marked as an instrument with status **OK**, select a MIDI target and the instrument option, then load it. Play a short MIDI clip.
3. For an insert, open the channel's effects area or **Plugins → Edit Master Insert Effects**. Add an effect or replace a particular slot. Slot order affects the signal. Bypass and removal have different effects on the chain.
4. Select the loaded slot and open its editor. If no editor is available, use the parameters exposed in the browser. Parameter automation is available where the plugin reports a suitable parameter.

![VST3 integration test on Windows](../assets/vst3-instrument.png)

If a scan times out, fails, or crashes, check the scanner and slot status. Rescan the plugin and check **Help → System Diagnostics**. For a project from another operating system, make sure the same plugin class is available natively. Check a worker's library and scan status on its target host or in that host's catalogue.

## VST3 programs and presets through MCP

Choose an existing MIDI track with `list_tracks` and an instrument from the scanner catalogue. OpenDAW can select named programs that the VST3 host exposes for the active instance. You can search an approved folder for compatible `.vstpreset` files. For file presets, OpenDAW checks the full VST3 component ID and captures the native state after loading.

Program selection can vary by plugin and version. Kontakt 8 uses its own adapter for libraries. Internal browsers such as those in FM8 and Battery 4 remain accessible in the plugin window. Save your project as usual so OpenDAW can restore the captured state when it reopens. [Workflow and load verification](12-mcp-and-opencode.md#6-vst3-instruments-and-presets-through-mcp)

## Control a plugin editor through MCP

Choose the existing track and loaded VST3 slot on the correct host. Local graphical control works without a cluster. A cluster worker must be paired and reachable. Approve the specific plugin window on the target host. The client can retrieve an image of that editor and click, scroll, or type within its logical dimensions. On Windows, scoped pointer events can reach the editor while the MCP client or remote viewer has the foreground. Keyboard input requires focus inside the approved editor. Handle blocking dialogs on the target host. Input support depends on the native plugin editor.

After the editor confirms the selection, use `plugin_capture_state` to store the sound in the project. To reuse it later, save a named OpenDAW state preset. The catalogue belongs to the target host. OpenDAW checks the plugin key, VST3 class ID, and checksum during restore. [Control FM8 and Kontakt 8](12-mcp-and-opencode.md#7-control-vst3-plugin-windows-through-mcp)

[Previous](06-midi-and-piano-roll.md) · [Contents](README.md) · [Next](08-mixer-and-automation.md) · [Deutsch](../de/07-instrumente-und-plugins.md)

## Sampler and sample libraries

Open **Tools → Sample Browser**, add an existing sample library, and wait for the scan. Filter the list and preview a file if needed. Assign a suitable file to the sampler on a MIDI track. In the sampler, set zones, root key, key and velocity ranges, start, loop, and playback mode. Sampler presets reference their source files. Keep those files accessible and relink missing files to the replacement path. The RAM budget and streaming settings affect memory usage and preload.

## Native and isolated VST3 processing

Native plugins process in the OpenDAW process. Isolated plugins process in the bundled scanner's worker mode. To try isolation in a separate profile, add the module file to `out/user-settings/plugin-timeouts.xml`. Use the XML root `OPENDAW_PLUGIN_TIMEOUTS` and an entry such as `<ISOLATED module="Name.vst3"/>`. Use the exact module filename and restart OpenDAW. Back up any existing settings file before editing it.

Test scanning, playback, automation, and state restoration with the actual plugin. Isolation can add block latency. Some remote editor controls are unavailable for local isolated instances. In transferred projects, compatible Class ID, version, native module, and state must be available on the target. Missing classes remain identifiable placeholders.

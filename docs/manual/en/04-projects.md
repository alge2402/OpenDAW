# 04 Projects

[Previous](03-user-interface.md) · [Contents](README.md) · [Next](05-tracks-and-clips.md) · [Deutsch](../de/04-projekte.md)

## New, open, and save

- **File → New Song** asks for **Single-Host** or **Cluster**. Single-Host works on the current computer. In Cluster mode the master coordinates the change with the participating workers.
- **File → Open** reads an `.opendaw` file. Open a cluster project from the master. Follow the central Open dialog and check the status of the participating hosts.
- **Save** updates the current destination or asks for a path on the first save. **Save As** creates a separate project file. Wait for file operations to finish before changing computers or host context.
- **File → Song Information** edits the title, other song metadata, and cover artwork for supported exports.

## Media and project copies

A project file stores tracks, clips, tempo, mixer settings, instrument assignments, and automation, among other data. Audio sources, samples, and SoundFonts can be external references. Restoring VST3 state requires the matching installed plugin. When moving a project, take the media it uses and open a copy on the destination computer first. Load or relink missing SoundFonts in the instrument browser. In a cluster, some resources stay on their owning worker. Check them there.

> **Important:** OpenDAW 1.0.0 writes up to format 33 depending on project content. It reads formats 1 through 33. Work on a copy of an earlier project if you still need it in an older build.

## Switching projects safely

Respond to prompts about unsaved changes before changing projects. In a cluster, watch states such as pending, conflict, and synchronized. The [cluster chapter](11-cluster.md) describes coordinated Save, Open, and Close. An audio export is a separate file containing the audible mix or an audible individual track.

[Previous](03-user-interface.md) · [Contents](README.md) · [Next](05-tracks-and-clips.md) · [Deutsch](../de/04-projekte.md)

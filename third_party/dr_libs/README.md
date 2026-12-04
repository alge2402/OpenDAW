# dr_mp3 for OpenDAW

- Upstream: https://github.com/mackron/dr_libs
- Commit: `aec2dd20667f54acfdb66031217df6d240f56c52`
- Component: `dr_mp3.h` 0.7.4, unchanged upstream source.
- SHA-256: `f5c8020eeebb79877184432efdd2651f24869f5bb8f379d45450fd0aed1ee915`
- Chosen library licence: MIT No Attribution (MIT-0), alternative 2 in the header.
- The embedded minimp3 code carries the CC0 dedication at the end of the header.
- `LICENSE` is the upstream repository licence; the header retains its component
  copyright/licence and minimp3 notice verbatim. `NOTICE.txt` accompanies binaries.

Only the decoder is compiled. No encoder, audio device backend, FFmpeg, external
DLL, network service or runtime download is required. The OpenDAW adapter uses
custom bounded allocation and existing cancellable file callbacks. See
`docs/MP3_SUPPORT.md` for indexing, gapless handling, limits and validation.

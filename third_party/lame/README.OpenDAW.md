# LAME 4.0 encoder dependency

Unmodified upstream snapshot, tag `RELEASE__4_0`, commit
`5a2d347159f9e6e441ee436407949e122ae802dc`, from LAME contributor Robert Kausch's
mirror: https://github.com/enzo1982/lame/releases/tag/RELEASE__4_0 .
GitHub source archive SHA-256:
`2e1b562d915b1fb36b14437cd6739837ee9df2e550920312c6da00616ad4a4b3`.
The upstream project identifies 4.0 as its current release:
https://lame.sourceforge.io/download.php .

The OpenDAW build adapter builds the encoder as a **separate replaceable DLL**.
The application loads the standard LAME C encoder API at runtime. No LAME code
is statically linked into OpenDAW. `HAVE_MPGLIB` is absent; GPL mpglib decoder,
command line frontend, ACM and Blade DLL wrappers are not built or linked.
MP3 decoding remains the existing independent dr_mp3 decoder.

Library licence: GNU Library GPL version 2 or later (LGPL-2.0-or-later), as
stated in `include/lame.h` and `COPYING`. Keep copyright/licence notices and
distribute the complete corresponding library source and this build adapter
alongside the DLL. The Windows package includes these in its encoder source
archive. Recipients may rebuild and replace the DLL using the same API.
Do not impose restrictions on replacement or debugging modifications to this
library. Existing OpenDAW/JUCE/dependency licence obligations remain separate.

Upstream licensing guidance: https://lame.sourceforge.io/license.txt .
No system installation, external encoder executable or encoder download is
required when running the packaged application. The build-time source files
are local and pinned; there is no build-time fetch.

Rebuild the supplied source archive independently using CMake and a Windows x64
C compiler (for example Visual Studio Build Tools). From the extracted directory:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

Close OpenDAW before replacing `OpenDAWMP3Encoder.dll` beside `OpenDAW.exe` with
`build/bin/Release/OpenDAWMP3Encoder.dll`. Keep a copy of the old DLL if desired.
There is no signature/hash check preventing replacement. The build adapter checks
only the pristine source snapshot against UPSTREAM_SHA256SUMS.txt. For modified
library development, update that local source manifest to match your changes.
The corresponding source archive includes every upstream source, COPYING and
this complete adapter; no OpenDAW source tree or JUCE is needed to rebuild it.

# FLAC and Opus decoders

`obj/` holds FFmpeg's FLAC and Opus decoders (revision 74e4393595cf2b5857f0da925c4e0dd74ea306e5, unmodified, LGPL 2.1 or
later, see `licenses/`), built scalar with RXDK clang and converted to objects the XDK linker takes.

- `mc.c`, `mc.h`: the file formats and 16 bit stereo output
- `shim.c`: the parts of libavutil, libavcodec and libswresample the decoders call
- `compat.cpp`: C library pieces on top of libcmt, memory from xam (built with the plugin)
- `elf2coff.py`: RXDK ELF object to XDK COFF object. Three functions of the Opus encoder are marked as replaceable; `compat.cpp` has empty ones

Rebuilding, from WSL, in an empty directory with FFmpeg's source at that revision in `src/` and a copy of `build/`'s
scripts next to it: `./configure.sh rx-o2`, then this folder's `build/objects.sh` with the path of `rx-o2`. It converts everything into `obj/`
and compiles `mc.c` and the parts of Opus where speed doesn't count once more for size. RXDK-360 has to be in `C:\Program Files\RXDK-360`.

Distributing the plugin: include the licence, FFmpeg's source at that revision, these files and the plugin's own objects
or source, so that it can be linked again with a changed FFmpeg.

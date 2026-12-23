# cdrip.xex

Rips the audio CD in the drive to `HDD:\Music` as WAV, FLAC or Opus, with names and cover from MusicBrainz
(CUETools' database lists the editions first and stands in while MusicBrainz is busy) and a check by AccurateRip.
NXEfix loads it only while it is needed; `cdrip.h` is the interface. The work is [lib360disc](https://github.com/GOffrier-DEV/lib360disc)'s.

## Building

`build.cmd` makes `build\cdrip.xex`. It needs, besides what NXEfix needs (the XDK, `XEDK`):

- RXDK-360 in `C:\Program Files\RXDK-360` (or `RXDK360`), Python 3
- lib360disc, the submodule `deps/lib360disc`, with two of its own:
  `git submodule update --init deps/lib360disc`, then in there `git submodule update --init deps/ffmpeg deps/bearssl`.
  `Lib360DiscRoot` or `--lib360disc DIR` for another checkout
- once, for FFmpeg: Ubuntu in WSL with `gcc make git python3`. The first run calls lib360disc's `tools/configure-ffmpeg-rxdk.sh --cd-extract`,
  which leaves `build/ffmpeg-rxdk-cd` in lib360disc. Delete that folder to build it again
- once, for libopus: the internet. The first run downloads `opus-1.6.1.tar.gz` from downloads.xiph.org into `opus\`, checks its SHA-256 and
  unpacks it there; a package already in that folder is taken instead. None of its scripts is run

Options: `--rebuild`; `--package` puts everything a release needs into `build\release`; `--timing` makes a module for a test that writes the
times of every track and what each thread used of its stack (`stacks.h`) to `HDD:\cdrip.log`, in `build\timing`. Before its first rip it
tries the drive for about two minutes (`measure.h`: speeds, C2).

The build stops when the image has a path or user name of this machine, C stdio, or GPL code of RXDK's runtime in it.

## How it is put together

- `cdrip.cpp`: the interface and one thread that leads through disc, lookup and ripping (the drive on hardware thread 5; Opus in pieces of six seconds on 2, 3 and 4); `names.h`: file names FATX takes
- `module.cpp`, `text.h`, `compat.h`: entry point, a heap that is created with the module and goes with it, and the few C library functions that
  the objects need. No thread local storage, no static constructors, no C stdio: files are only touched with CreateFile, WriteFile and so on
- clang objects are linked to one (`ld.lld -r`), converted by `../codec/elf2coff.py` and linked by the XDK as a DLL of the title at 9E000000:
  its memory is the dash's, not the system's. imagexex takes a title module at 9xxxxxxx only with 4 KB pages, which `/ALIGN:128,4096` at the
  link gives it; without that the image has 64 KB pages and belongs at 8xxxxxxx

## Releasing

Ship `cdrip.xex`, `NOTICE.txt` and `licenses\` together and offer the source and `cdrip-objects.zip` beside them (LGPL 2.1, section 6).
Raise `VERSION` in `build.py` with NXEfix's: it is in the User-Agent.

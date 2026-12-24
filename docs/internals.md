# How NXEfix is put together

Every patch is made in memory and is gone after power-off. With another kernel than 17559 the plugin doesn't load. A dash that isn't 9199's is left
alone, and each patch looks first whether the code there is what it was written for.

## Where things are

| Part | Files |
|---|---|
| Start, hooks into xam, a guard for files that crash their reader | `nxefix.cpp`, `plugin.h`, `barrier.h` |
| The dash: found when it starts and patched; no wait for Xbox LIVE at boot, signing in again when the network came late; calls 17559 no longer has | `dashftp.cpp`, `pages/dashcalls.inl` |
| "FTP Server" in My Xbox, after the settings. It runs only while its screen is open: port 21, user `xbox`, password `xbox` | `ftp.cpp`, `dashftp.cpp`, `ftpicon.h` |
| Game folders in the game library and in the Guide's Quick Launch | `packages.cpp`, `gameindex.inl`, `gamelib.inl`, `lzx.cpp`, `xbe.inl` for original Xbox games |
| Homebrew: what it is, names and pictures from xboxunity.net | `homebrew.inl`, `unity.cpp` (`unity.xex`, with BearSSL), `jpeg.inl` |
| WAV, FLAC and Opus in the player, and `HDD:\Music` in the music library | `music.cpp`, `library.cpp`, `tags.cpp`, `tagedit.cpp`, `pace.h`, [`codec`](../codec/README.md) |
| Names for the CD that plays (CUETools, MusicBrainz) | `cdinfo.cpp` |
| Rip CD to WAV, FLAC or Opus | `cdrip.cpp`, `ripcd.cpp`, [`cdrip`](../cdrip/README.md) |
| 9199's Guide, system pages and pop-ups, in games too while there is enough memory (17559's open there otherwise) | `guide.cpp`, `guide_pages.inl`, `pages`, [`guide`](../guide/README.md) |
| A log in memory | `notifylog.cpp` |

- Games: `HDD:\Games\<game>\default.xex`, or one level deeper in a group. The folders are only read. "Delete" in the library hides a game until the
  dash starts again. Quick Launch has the 96 folders with the latest dates, first level only: for those the plugin writes small packages named
  `PRISM_<number>` into `HDD:\Content\0000000000000000`, and deletes the ones it no longer needs.
- Original Xbox games have a `default.xbe`. For the dash and xam they are content of type 5000 instead of 7000, which 9199 has a label, a collection and a
  launch for; xam 17559 starts any path that ends in `.xbe` with `Compatibility\xbox.xex`. Their picture is a texture (XPR0) in the file and becomes a PNG of
  64 x 64. In the index they have the disc number 255; a path with a backslash in front is in the folder for them.
- Homebrew: no media id, and no resource named after its title id. With that resource (achievements) it is homebrew when the title id has no publisher's
  letters, when it is in the folder for homebrew, or when xboxunity.net has it. In the index it has the disc number 254 (253: not sure), a path with a slash
  in front is in the folder for homebrew and ends with the file. Installed packages are looked into the same way, their signature says nothing. The
  collection is the dash's number 1, which it has a place for everywhere but never offers.
- The library keeps 712 bytes for each of our games where the dash has 38 KB. So **every** loader of the dash that reads a package's head needs its hook, one
  for each type of content: without it the head goes over the other games. And its content manager may only be spoken to on the dash's own thread.
- Music: the folder is looked through each time home comes up and after a rip. "Delete Song" and "Delete Album" delete the files, after the dash has
  asked; folders and covers stay. "Edit Song Info" and "Edit Album Info" write into the tags of FLAC and MP3 files that have padding for it, without
  moving the audio. For all others, and for a song that is playing, the names go into `music.edt`: the console shows them, a PC doesn't.

- `folderwatch.inl` looks into all these folders every five seconds, names, sizes and dates only, and starts the scans above when something has changed and
  come to rest. It takes a fortieth of the time at most: a look of one second is followed by 40 seconds without.

## On the console

Everything is in `HDD:\NXEfix`. Only the plugin itself is needed; without one of the others that part is Microsoft's own again.

| File | |
|---|---|
| `NXEfix.xex` | the plugin, a line in DashLaunch's `launch.ini` |
| `dash.xex`, `shrdres.xzp` | the 9199 dashboard, Microsoft's own files; `Default` in `launch.ini` points to it |
| `cdrip.xex`, `ripcd.xex` | Rip CD. Both belong together: copy them, and the plugin, from the same build |
| `unity.xex` | names and icons of homebrew; loaded only while something is looked up |
| `guide.xex`, `skin.xex`, `toast.xex`, `friends.xex`, .. | made from Microsoft's files, see `guide\README.md`; or one set for a language in `<locale>\` |
| `XenonCLatin.xtt`, `.xttp1` | 9199's typeface; `XenonJKLatin` as well for Japanese, Korean and more signs |
| `FFFE07DF00000001`, `..6`, `..7` | 9199's own update packages: membership pictures, Friends channel and themes, the welcome video |
| `nxefix.ini` | the folder of the games, below; not needed for `HDD:\Games` |
| `music.edt` | names given to songs on the console that are not in the files themselves. Deleting it, or changing such a file, brings the file's own names back |
| `music.und` | only while tags are written: the old bytes, put back by the next look through the folder if the power went |
| `games.idx`, `games.icn`, `homebrew.dat`, `music.idx`, `cdinfo.dat`, `cdrip.ini` | written by the plugin: indexes, pictures, names of the last CDs, the last format. They may be deleted |

`nxefix.ini` has three settings, without spaces in front. The file is read when the dash starts.

    Games=HDD:\Folder     another folder than HDD:\Games
    Xbox=HDD:\Folder      another folder for original Xbox games than HDD:\Xbox1 or HDD:\Xbox
    Homebrew=HDD:\Folder  another folder for homebrew than HDD:\Homebrew

## Memory

The plugin is always in memory, 85 pages of 4 KB (with its section for relocations): `build\NXEfix.map` tells what a change costs.

While the dash runs, the Guide's program and its skin stay in memory as well, about 600 KB of the system's, so that it opens in 0.4 seconds. They go when a
game starts. The other part of that is time: the system's threads get only a moment of each frame while a title runs. `Fast` in `guide.cpp` gives the
Guide's thread more for building the frame and the first page. Never put it around something that waits in a loop: what it waits for may never run.

## The log

The last 224 entries (the first 64 stay) can be read over XBDM: look for `NXELOG1` in the plugin's data (`notifylog.cpp`). Each has time, id, a
value and the caller. Besides xam's own notifications: `E1` games and packages, `E2` the dash was found, `E4` and `E5` home and signing in,
`E6` calls of the dash and crashes in files, `E7` player, `E8` music library, `E9` Guide, `EA` Rip CD, `EB` names of a CD.

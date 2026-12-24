# NXEfix

Remember the Xbox 360 dashboard from 2009, with the channels, the big tiles and your avatar standing next to them? NXEfix brings it back on a
modern RGH/JTAG console.

**[Download the latest release](https://github.com/GOffrier-DEV/NXEFix/releases/latest)**

It's a DashLaunch plugin. Your console stays on system version 17559, so current games and tools keep working, but you boot into the old
**New Xbox Experience** (dashboard 2.0.9199), and the Guide button opens the Guide from that time too.

No system file is touched. All changes to the dashboard are made in memory while the console runs: take the plugin out of `launch.ini` and
everything is as before. On the hard drive it only keeps its own folder, and small shortcuts for your games so that Quick Launch can show them.

## What you get

**The real thing, working again.** This is Microsoft's own 9199 dashboard, not a skin that looks like it. The plugin repairs what broke when the
system underneath moved on, so signing in to Xbox LIVE, friends, messages, avatars, achievements and themes all work.

**The old Guide, in the dash and in games.** With its pages: friends, chat, profile, sign-in, keyboard, redeem code and pop-ups. If a game leaves
too little memory for it, the newer Guide opens instead.

**And a few things it never had:**

- **A Game Library for big collections:** every game folder on your hard drive, up to 20,000 of them, see below
- **Original Xbox games** in the same library, with their icons, started like any other game
- **Homebrew** with a label and a collection of its own, names and icons from XboxUnity
- **FLAC, Opus and WAV** in the music player, from a simple `Music` folder with up to 25,000 songs
- **CD ripping** to WAV, FLAC or Opus, with names and cover art from the internet
- **An FTP server** as a tile in My Xbox
- **A faster start:** the dash no longer waits for Xbox LIVE before it lets you in

## The new library

The original Game Library was made for the handful of games people had installed in 2009. With thousands of them it crawls and runs out of memory. So
the look stayed Microsoft's, and most of the work behind it was written again.

- **Just copy your games.** Put them in `HDD:\Games`, one folder each, and they appear with name and icon next to the games you installed the normal way.
  No shortcuts to make, nothing to convert, and your game folders are only ever read.
- **It scales.** We tested it with tens of thousands of made-up games. The library shows up to 20,000, and with that many it opens in about 11 seconds.
- **It remembers.** The first scan of 50,000 folders took 65 seconds, checking them again only 4.5. The list is kept in a small file, so after that
  only what's new or changed is read.
- **It uses far less memory:** under 1 KB for each of your games where the original needs 38 KB.
- **Installed games gain too,** because the slow parts were replaced for everything in the library.
- **Quick Launch** in the Guide has your 96 newest games, so you can go straight from one game to the next.

### Original Xbox games

Folders with a `default.xbe` work the same way. The dashboard already knew about original Xbox games, so they get everything it has for them: the label
"Xbox Originals Game", the "Xbox Originals" collection and the game's own icon. They are in Quick Launch too, and the old Guide opens while you play.

Put them in `HDD:\Xbox1` or `HDD:\Xbox`, or simply between your other games in `HDD:\Games`.

They run in Microsoft's own emulator, so two things are up to it: it has to be installed on your console (the `Compatibility` folder on the
hard drive's system partition), and it only runs the games it supports. We tested with Halo: Combat Evolved.

### Homebrew

Homebrew gets its own label and its own "Homebrew" collection, so it no longer sits between your games. It's in Quick Launch too.

Put it in `HDD:\Homebrew`: a folder for each program, or just the `.xex` file, whatever it is called. Homebrew in your games folder and homebrew you
installed as a package, such as XeXMenu, is recognised as well.

**Names and icons** come from [XboxUnity](https://xboxunity.net) if it knows the program. If it doesn't, you see the name of the folder or file. This
needs `unity.xex` in `HDD:\NXEfix`, and it asks once for each program. For that it sends the program's name to XboxUnity, and the same goes for a game that
has no media ID, such as a development build. Nothing else is sent. If you don't want that, leave out `unity.xex`.

**How it tells them apart:** every released game has a media ID, and homebrew doesn't. That is a good sign but not a perfect one, so now and then something
may end up under the wrong label. It starts all the same. If homebrew shows up as a game, move it to `HDD:\Homebrew`.

### Using another games folder

Your games don't have to be in `HDD:\Games`. If you already have them somewhere else on the hard drive, leave them there and tell the plugin where to
look:

1. Make a text file called `nxefix.ini` in `HDD:\NXEfix`.
2. Put this one line in it, with your own folder:

       Games=HDD:\Xbox360\MyGames

3. Restart the dash. It looks through the new folder and fills the library from there.

Start the line at the very left, without spaces in front. It has to be a folder on the internal hard drive (`HDD:\`), and it's one folder that is used
*instead of* `HDD:\Games`, not in addition to it. Inside, it works the same: one folder for each game, or groups with the games in them. To go
back, delete the line.

For original Xbox games there is a second line of the same kind: `Xbox=HDD:\YourFolder`, used instead of `HDD:\Xbox1` or `HDD:\Xbox`. And one for
homebrew: `Homebrew=HDD:\YourFolder`, used instead of `HDD:\Homebrew`.

### When a game folder is gone

You don't have to clean up after yourself. Delete, move or rename a game's folder and its entry goes away on its own:

- **Each time the dash starts,** it compares your games folder with its list in the background. A game whose folder is no longer there drops out of the
  Game Library, and its shortcut for Quick Launch is deleted. A folder that was moved or renamed comes back as a new entry.
- **While the dash is running,** it looks for changes about every 5 seconds, no matter how the files got there or went away: games, original Xbox games,
  homebrew and music. It waits until a copy is finished, so a change shows up after about 10 seconds. No restart needed. With thousands of games it looks
  less often, so that the dash stays quick.
- **If you start a game that has just gone,** you get the normal "Can't Play Game" message, and the list is checked again right away.
- **If the folder is still there but its `default.xex` or `default.xbe` isn't,** that is noticed too. It looks at 500 games per start, so in a very large collection
  this can take a few starts.

Only the plugin's own shortcuts are ever deleted, never a game or anything you installed. And if the hard drive can't be read properly, nothing
is removed: a disk that is slow to wake up won't empty your library.

Music works the same way: the songs in `HDD:\Music` are sorted into the albums, artists and genres you already have, and the index is saved, so only new
files are read the next time.

Tip: the console's file system gets very slow with more than about 3,500 folders in one place. Split a huge collection into groups, for
example `HDD:\Games\A-F\<game>`.

## What you need

- A console that runs DashLaunch, on system version **17559**. With another version the plugin simply doesn't load
- `dash.xex` and `shrdres.xzp` of dashboard **2.0.9199**, from your own copy. They belong to Microsoft, so they're not in this repository

## Setting it up

1. Download the [latest release](https://github.com/GOffrier-DEV/NXEFix/releases/latest) and copy what is in its `HDD` folder to the root of your hard
   drive: `NXEfix.xex` and the folder `NXEfix`.
2. The 9199 dashboard lives in the same folder: `dash.xex` and `shrdres.xzp` belong in `HDD:\NXEfix`.
3. Open DashLaunch's `launch.ini`. Add the plugin, and **set the 9199 `dash.xex` as the default**. Without that the console keeps starting the newer
   dashboard, and the plugin has nothing to do:

       [Paths]
       Default = Hdd:\NXEfix\dash.xex

       [Plugins]
       plugin1 = Hdd:\NXEfix.xex

   If `plugin1` is taken, use the next free number.
4. For the old Guide, make its files from your 9199 system files as described in [`guide/README.md`](guide/README.md), and put them in `HDD:\NXEfix`.
   Without them you still get the dashboard, with the newer Guide.
5. Restart.

Then, if you like:

- **Games** go in `HDD:\Games`, one folder each with its `default.xex`. Yours are somewhere else? See
  [Using another games folder](#using-another-games-folder).
- **Homebrew** goes in `HDD:\Homebrew`. For names and icons, `unity.xex` belongs in `HDD:\NXEfix`. It is in the release.
- **Music** goes in `HDD:\Music`.
- **CD ripping** needs `cdrip.xex` and `ripcd.xex` in `HDD:\NXEfix`. They are in the release.
- **FTP** only runs while its screen is open. User and password are both `xbox`.

## Good to know

- "Delete" on one of your own games only hides it until the dash starts again. "Delete" on a song in the `Music` folder really deletes the file.
- Creating or recovering an Xbox LIVE account, the avatar editor and the avatar marketplace still open the newer versions. The old ones either
  can't be had any more or could harm newer avatar items.
- Pages whose servers are gone, such as Zune, stay gone.
- It has been tested on one console so far. If something breaks on yours, please open an issue and say which page or game it was.

## Building it yourself

You need Microsoft's Xbox 360 SDK, with `XEDK` set by its setup.

    git clone https://github.com/GOffrier-DEV/NXEFix.git
    cd NXEFix
    git submodule update --init deps/lib360disc
    git -C deps/lib360disc submodule update --init deps/bearssl
    build.cmd

That makes `build\NXEfix.xex`, `build\ripcd.xex` and `build\unity.xex`. The CD ripper is built separately and uses
[lib360disc](https://github.com/GOffrier-DEV/lib360disc), which is included as a submodule: see [`cdrip/README.md`](cdrip/README.md).

Curious how it works inside, or want to change something? Start with [`docs/internals.md`](docs/internals.md).

## Thanks to

[FFmpeg](https://ffmpeg.org), [Opus](https://opus-codec.org), [BearSSL](https://www.bearssl.org) and
[picolibc](https://github.com/picolibc/picolibc) for the audio and network parts, and [MusicBrainz](https://musicbrainz.org),
[CUETools](http://cue.tools), the [Cover Art Archive](https://coverartarchive.org) and AccurateRip for everything it knows about your CDs, and
[XboxUnity](https://xboxunity.net) for the names and icons of homebrew. Their
licences are in [`cdrip/licenses`](cdrip/licenses) and [`codec/licenses`](codec/licenses).

## Licence

GPL-2.0-or-later: use it, change it and pass it on, as long as your version stays open too. The parts by others have their own licences, listed in
[`COPYING.md`](COPYING.md).

NXEfix is a hobby project. It has nothing to do with Microsoft.

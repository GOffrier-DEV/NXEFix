# NXEfix

Remember the Xbox 360 dashboard from 2009, with the channels, the big tiles and your avatar standing next to them? NXEfix brings it back on a
modern RGH/JTAG console.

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

- **Your games on the hard drive** show up in the Game Library and in Quick Launch, with their icons
- **FLAC, Opus and WAV** in the music player, from a simple `Music` folder. You can fix song and album names on the console
- **CD ripping** to WAV, FLAC or Opus, with names and cover art from the internet
- **An FTP server** as a tile in My Xbox
- **A faster start:** the dash no longer waits for Xbox LIVE before it lets you in

## What you need

- A console that runs DashLaunch, on system version **17559**. With another version the plugin simply doesn't load
- The files of dashboard **2.0.9199**, from your own copy. They belong to Microsoft, so they're not in here

## Setting it up

1. Build the plugin (see below) and copy `NXEfix.xex` to the root of your hard drive.
2. Add it as a plugin in DashLaunch's `launch.ini`, and set your 9199 `dash.xex` as the default dashboard.
3. For the old Guide, make its files from your 9199 system files as described in [`guide/README.md`](guide/README.md), and put them in `HDD:\NXEfix`.
   Without them you still get the dashboard, with the newer Guide.
4. Restart.

Then, if you like:

- **Games** go in `HDD:\Games`, one folder each with its `default.xex`. If yours are somewhere else, make a text file `HDD:\NXEfix\nxefix.ini` with the
  line `Games=HDD:\YourFolder`.
- **Music** goes in `HDD:\Music`.
- **CD ripping** needs `cdrip.xex` and `ripcd.xex` in `HDD:\NXEfix`.
- **FTP** only runs while its screen is open. User and password are both `xbox`.

## Good to know

- "Delete" on one of your own games only hides it until the dash starts again. "Delete" on a song in the `Music` folder really deletes the file.
- Creating or recovering an Xbox LIVE account, the avatar editor and the avatar marketplace still open the newer versions. The old ones either
  can't be had any more or could harm newer avatar items.
- Pages whose servers are gone, such as Zune, stay gone.
- It has been tested on one console so far. If something breaks on yours, please open an issue and say which page or game it was.

## Building

You need Microsoft's Xbox 360 SDK, with `XEDK` set by its setup.

    git clone https://github.com/GOffrier-DEV/NXEFix.git
    cd NXEFix
    build.cmd

That makes `build\NXEfix.xex` and `build\ripcd.xex`. The CD ripper is built separately and uses
[lib360disc](https://github.com/GOffrier-DEV/lib360disc), which is included as a submodule: see [`cdrip/README.md`](cdrip/README.md).

Curious how it works inside, or want to change something? Start with [`docs/internals.md`](docs/internals.md).

## Thanks to

[FFmpeg](https://ffmpeg.org), [Opus](https://opus-codec.org), [BearSSL](https://www.bearssl.org) and
[picolibc](https://github.com/picolibc/picolibc) for the audio and network parts, and [MusicBrainz](https://musicbrainz.org),
[CUETools](http://cue.tools), the [Cover Art Archive](https://coverartarchive.org) and AccurateRip for everything it knows about your CDs. Their
licences are in [`cdrip/licenses`](cdrip/licenses) and [`codec/licenses`](codec/licenses).

NXEfix is a hobby project. It has nothing to do with Microsoft.

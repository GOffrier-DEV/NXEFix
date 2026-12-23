# The 9199 (NXE) Guide on xam 17559

`HDD:\NXEfix\guide.xex` is built from Microsoft's own files, none of which are in this repository:

- `hud.xex` + `hud.xexp1`, `huduiskin.xex`, `xam.xex` + `xam.xexp1` of 2.0.9199
- `xenonclatin.xtt` + `.xttp1` (also copied to `HDD:\NXEfix`); `xenonjklatin.xtt` + `.xttp1`, 9199's own choice for every language but
  Traditional Chinese, are used when they are there too: 114 KB more memory while something is open, for Japanese, Korean and more signs

`..\guide.cpp` loads it when the Guide opens, connects its imports and lets it answer for the Guide button.
It is unloaded when the Guide closes. Without the file the stock Guide stays.

| Step | Script |
|---|---|
| unpack and patch a XEX | `xexp.py`, `pg1.py` (also lists the xam calls 17559 no longer has) |
| unpack a system update | `stfs.py` |
| XUR5 pages to XUR8 | XUIHelper with `xuihelper.patch` and `9199-XuiElements.xml`, run by `all.py`, `cl8.py` |
| xam's frame with 9199's animations (`HalfToFullNew` belongs to `..\pages\app.inl`: build and copy `skin.xex` with it) | `frame.py` |
| shared images, archives | `pack4.py`, then `check_fixed.py` (translation keys, shape sizes, unused styles; follows xam's loader exactly) |
| move the code to 0x91A00000, word patches | `mkmod.py`, then `imagexex /config:xex.xml` |

The scripts were written in a work folder and still have its relative paths.

What changed between 9199 and 17559 and is handled: `XUIClass` (two members), `AsyncTaskManager` (+4), the open parameters
(one more word in front), `XuiControl` (two properties in the middle), XUI message 5 is now 6, `XM_GET_CURSEL` has 28 bytes,
`XamFormatTimeString`/`XamFormatDateString` lost their first argument, the marketplace request 0x5804C is gone.

## The other system pages
`mkpage.py NAME` builds one of 9199's page programs (friends, gamerprofile, quickchat, voicemail, feedback, ..) into
`HDD:\NXEfix\name.xex`: same address, no imports, pages in 17559's format, the word patches from `patches\NAME.py`. The loader in
`..\guide.cpp` gives them to xam in place of 17559's programs (`..\guide_pages.inl`), with each page's changed calls in
`..\pages\`. `patches\NAME.md` has how a page is opened in both versions. A missing or failing file means 17559's page.
`mkpage.py skin` and `mkpage.py toast` build `skin.xex` (visuals, frame, sounds; loaded while something of 9199's is open and 30 seconds longer in the dash, three in a game; not compressed: it loads faster) and
`toast.xex` (pop-ups and message box icons; the only one that is always in memory, 36 KB).

`mkpage.py NAME lang` also builds one file per language into `<locale>\`, with that language's texts only (`..\pages\files.inl`).
Copy the folder of the console's language to `HDD:\NXEfix\<locale>\` (en-us, de-de, fr-fr, es-es, it-it, ja-jp, ko-kr, zh-tw, zh-chs,
pt-br, pl-pl, ru-ru); the files without a folder are taken for what isn't there. Always replace both together.
Party and XMsgr are services, not pages: 17559 runs its own party service, `..\pages\messenger.inl` answers for the messenger.

## In games
Off (17559's Guide opens there) unless `HDD:\NXEfix\nxefix.ini` has the line `InGames=1` (read once per power-on). `..\pages\games.inl` checks the free memory before
opening and leaves the Guide to 17559 when there is too little; it also sends the rows that start the dash to the 9199 dash, by its path.
`..\pages\memory.inl` keeps the last 32 measurements in memory, behind the marker `NXEMEM1`.

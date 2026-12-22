# The 9199 (NXE) Guide on xam 17559

`HDD:\NXEfix\guide.xex` is built from Microsoft's own files, none of which are in this repository:

- `hud.xex` + `hud.xexp1`, `huduiskin.xex`, `xam.xex` + `xam.xexp1` of 2.0.9199
- `xenonclatin.xtt` + `.xttp1` (also copied to `HDD:\NXEfix`)

`..\guide.cpp` loads it, connects its imports and lets it answer for the Guide button in the dash. Without the file
the stock Guide stays.

| Step | Script |
|---|---|
| unpack and patch a XEX | `xexp.py`, `pg1.py` (also lists the xam calls 17559 no longer has) |
| unpack a system update | `stfs.py` |
| XUR5 pages to XUR8 | XUIHelper with `xuihelper.patch` and `9199-XuiElements.xml`, run by `all.py`, `cl8.py` |
| xam's frame with 9199's animations | `frame.py` |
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
Party and XMsgr are services, not pages: 17559 runs its own party service, `..\pages\messenger.inl` answers for the messenger.

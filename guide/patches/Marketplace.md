# marketplace.xex
## 9199 (CONFIRMED)
XamShowMarketplaceUIEx (744, 81917658) -> message 2100Ah to app FEh, 160 bytes -> 81919534: XamAppLoad("marketplace.xex", user, p, 160, overlapped).
+00 user, +08 xuid, +10 type, +18 offer (8), +20 categories, +24 content types, +28 byte, +30 (8), +38 title (0: XNetLogonGetTitleID), +40 byte and
+44 pointer (types 10/11), +48 overlapped, completed by the page itself when it closes (9011356C).
The page copies all 160 bytes (90115C10) and picks the scene by type (table 90100DE0, code 9010CC88).
## 17559 (CONFIRMED)
744 (816C6168) -> 816C4BE0 -> same message, 216 bytes -> 816C77C8: program by type from 81A825B8 (816C7138, names can be overridden by the live hive).
+00 216, +04 FFFF0001h, +0C user, +10 xuid, +18 type, from there 9199's +8 each up to +50 overlapped; +54 Kinect.
| type | 17559 | here |
|---|---|---|
| 12 queue, 13 download details | Guide.MP.Download.xex | 9199 |
| 7 redeem code | Guide.MP.Payment.xex | 9199 |
| 0 1 4 5 8 9 1000 1001 (21) buy, download, gamertag | Guide.MP.Purchase.xex | 17559 |
| 2 3 15 memberships | Guide.MP.Subscriptions.xex | 17559 |
| 10 11 16 (24) card, terms | Guide.MP.Payment.xex | 17559 |
| 19 | Guide.MP.PaymentInst.xex | 17559 |
| 6 14 17 18 points | none | not reachable |
The names are 1:1 with types 12/13: `Guide.MP.Download.xex` is asked for with +18h = 12 or 13 and +54h = 0, `Guide.MP.Payment.xex` with 7, 10, 11, 16, 24. Xbox LIVE could name another program
(XSHOWMARKETPLACEUI_VIEWQUEUE in its settings); without an answer the table counts.
## Redeeming a code (type 7)
9199: Guide 913E73AC and the dash's account page 92254410 -> 744 type 7 -> 9010CD40 -> 90132A10: 1607_PrepaidCode.xur, class CPrepaidCode, whose first act is the
keyboard (90132B20, 25 letters). A code that isn't 25 letters and digits gets the page's own box without any request (90155150, 90132BB8 with 80154007h).
Then request 62Bh (90146098), which only asks what the code is for: the same in both schemas apart from renumbering. An error of any kind: the box with 9199's text for it (9010D1E0),
"try again" or back. An answer: 1435 (membership), 1433 (points), 1434 (download), or a box when it knows no such kind. Nothing is redeemed before the button there:
906h (membership, points; the same) or 92Bh (download). 92Bh got a number more: the schema of 17559 wants two in front of the xuid, 9199 sends one behind everything. 17559's own dash
sends 1 and 0 (9224BCE8, callers 923EA980 and 924386C4), the 1 is 9199's 1 (WORDS). Without that the page refuses its own request (90148420). CONFIRMED by reading, never sent.
Kinds of codes that are newer than 9199 (money instead of points) get its box or its points page: PLAUSIBLE, can't be tried without a code.
If the server wants the account's password first (8016ABA5h), PasswordVerificationScene.xur ends with an error: request 613h has a second argument in 17559.
Not connected to Xbox LIVE: 9199's Guide doesn't ask for the page; from elsewhere it would show the membership page (9010CC74), here 17559's opens.
## Why buying stays with 17559
The page builds requests to app FCh by xam's own schema (ordinal 459). schemacmp.py compares all 32 requests of the pages, 9199 against 17559:
all operations exist; most differences are renumbered constants, which are looked up at run time. Really changed, and the page passes the old arguments:
92Bh (see above), 613h (one more: account), 60Bh (order of two arguments). XamProfileSaveWindowsLiveCredentials (572) takes other arguments.
## Requests, dead servers
XMsgCancelIORequest(x, 1) in 17559 (816A26F8) waits as long as x[0] is 997, for ever if 17559 refused the request: that was 5804Ch. Checked here:
5800A, 58003, 58004, 58007, 58045, 58052, 7005D, 70062, 70069 and all schema requests are known to 17559; 5804C is caught by guide.cpp's StartRequest.
The two download scenes use only XamBackgroundDownload* (messages 26001h.., item 896 bytes, reply 2024 bytes per item, same in both).
THE LIST IS NOT LOCAL: both versions ask the server for it (9199 818E8CF8, 17559 8171A528, operation 1208h). Only the item being downloaded is.
Closing during the question waits until that request ends: XMsgCancelIORequest(x, 1) cancels the download task (816BA658), but the task has the
server request running inside it and doesn't pass the cancelling on (only with flag 8000h, 816B8028, which 8171A528 never sets). The request itself
polls every 16 ms (818CDBD0), its connection gives up with the console's network code. No fixed number of seconds: PLAUSIBLE under a minute, worst
case of xam's HTTP code 120000 polls (817725E8). Without a sign-in to LIVE there is no queue for the user and it ends at once (1413, 817122B8).
## What is seen
Active Downloads: 9199's scene, wait animation, then a box with an error text, "Status code: ...", OK. "Your active downloads appear here" only if a server answers
with an empty list. The change storage device page in Download Details is 17559's (the page loads
deviceselector.xex itself; pages\marketplace.inl hands it 17559's block, the keyboard goes through pages\keys.inl).
## Other
- File name has to be marketplace.xex (GetModuleHandleA for the section "parental" = RatingStrings.xus, texts of age ratings, used by the buying scenes only).
- Shared images other than LiveAll/LiveProfile are used by scenes that are not opened: left out.
- The page saves nothing (80000009 -> 0 bytes) and can't be reopened after another program was opened on top. 9199's own behaviour.
- Class names: none of its 56 is in xam 17559 or guide.xex; its AsyncTaskManager takes a free number.
## Size
9199: 1108 KB. All parts and languages 896 KB; with the nine scenes that are opened and without the age ratings 704 KB, with one language at most 468 KB
(code and data 376 KB, texts of one language about 60 KB). g_inGames stays off for it.
## The Guide's store rows
| row | 9199 | here |
|---|---|---|
| Game Marketplace, Video & Music | 957(user, 0 or 1) -> hud.xex page 7 | the same page (ShowStore, OpenHud) |
| Avatar Marketplace | AvatarEditor.xex with the page "Marketplace" | 17559's XamLaunchAvatarEditor with the same page (pages\host.inl) |
| Active Downloads | 744 type 12 | marketplace.xex |
| Redeem Code | 744 type 7 | marketplace.xex |
Page 7 asks xam for the store's departments (1900, 1901), which are gone from 17559 and from the servers. The request fails, and 9199's page does with a failed
request what it always did: nothing (913FAED0 only stops its timer), so both tabs keep their wait animation until B. Not signed in to LIVE: a box, OK closes the page (913EC1B8).

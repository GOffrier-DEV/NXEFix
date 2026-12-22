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
| 7 redeem code | Guide.MP.Payment.xex | 17559 |
| 0 1 4 5 8 9 1000 1001 (21) buy, download, gamertag | Guide.MP.Purchase.xex | 17559 |
| 2 3 15 memberships | Guide.MP.Subscriptions.xex | 17559 |
| 10 11 16 (24) card, terms | Guide.MP.Payment.xex | 17559 |
| 19 | Guide.MP.PaymentInst.xex | 17559 |
| 6 14 17 18 points | none | not reachable |
Program names are 1:1 with types 12/13, so agent 1's test on "Guide.MP.Download.xex" is enough.
## Why buying and redeeming stay with 17559
The page builds requests to app FCh by xam's own schema (ordinal 459). schemacmp.py compares all 32 requests of the pages, 9199 against 17559:
all operations exist; most differences are renumbered constants, which are looked up at run time. Really changed, and the page passes the old arguments:
92Bh (one argument more: buying several items), 613h (one more: account), 60Bh (order of two arguments).
XamProfileSaveWindowsLiveCredentials (572) takes other arguments. The redeem requests themselves (906h) are the same apart from renumbering (CONFIRMED),
but 17559 redeems money where 9199 knows only points (PLAUSIBLE) and nothing can be tried without using up a code. To open 7 with 9199's page: add it to
the condition in OpenMarketplace; the keyboard block is patched already.
## Requests, dead servers
XMsgCancelIORequest(x, 1) in 17559 (816A26F8) waits as long as x[0] is 997, for ever if 17559 refused the request: that was 5804Ch. Checked here:
5800A, 58003, 58004, 58007, 58045, 58052, 7005D, 70062, 70069 and all schema requests are known to 17559; 5804C is caught by guide.cpp's StartRequest.
The two download scenes use only XamBackgroundDownload* (messages 26001h.., item 896 bytes, reply 2024 bytes per item, same in both).
THE LIST IS NOT LOCAL: both versions ask the server for it (9199 818E8CF8, 17559 8171A528, operation 1208h). Only the item being downloaded is.
Closing during the question waits until that request ends, as in 9199. How long a dead address takes is not known; without a sign-in it ends at once
(no queue for the user: 1413).
## What is seen
Active Downloads: 9199's scene, wait animation, then a box with an error text, "Status code: ...", OK. "Your active downloads appear here" only if a server answers
with an empty list. The change storage device page in Download Details is 17559's (the page loads deviceselector.xex itself; block patched).
## Other
- File name has to be marketplace.xex (GetModuleHandleA for the section "parental" = RatingStrings.xus, texts of age ratings, used by the buying scenes only).
- Shared images other than LiveAll/LiveProfile are used by scenes that are not opened; leave them out while only 12 and 13 are.
- The page saves nothing (80000009 -> 0 bytes) and can't be reopened after another program was opened on top. 9199's own behaviour.
- Class names: none of its 56 is in xam 17559 or guide.xex; its AsyncTaskManager takes a free number.
## Size
Image 1,134,592 bytes: code and data 376 KB, media 670 KB, parental 59 KB. 505 KB of media are texts of 11 languages (French 61 KB). With the neutral files,
one language and without parental, .reloc and .idata: about 0.56 MB. In 9199 the whole file was loaded into the system's share, in games too.
Free system memory on 17559 is not in any file here: PLAUSIBLE that the dash copes, unknown in games. Trim it, keep g_inGames off for it, measure first.

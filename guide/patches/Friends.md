# Friends.xex: how it is opened
xam 9199 = 818D0000.., xam 17559 = 8167.... All CONFIRMED in code unless marked.

## Same request in both versions
XamShow...UI -> XMsgSystemProcessCall(254, message, block, 1616) -> loader. 9199: 81919420 -> 819194A8 `friends.xex`, 1616 bytes.
17559: 816C77C8 -> 816C784C XamAppLoad("Guide.Friends.xex", user = block[0], block, 1616, overlapped, 0).
Messages 21002, 21003, 21004, 21016 (party), 21017 (community sessions) go to this page in BOTH versions. App number 255.
17559 compares the running application's name with "Guide.Friends.xex" (816F07A0, kind of open page = 3): the record must keep that name.
Not this page in 17559: 21031..21036, 21038 Guide.NuiCommunity (Kinect), 2103E/2103F Guide.Beacons. 9199 has nothing for them: leave them alone.

## Block (1616 bytes): FriendsOpen() in shims.cpp
| offset | 9199 | 17559 | translation |
|---|---|---|---|
| +00 | user | user | |
| +04 | flags | flags | see below |
| +08 | **overlapped**, completed by the page at 90116130 | always 0 | = 17559's +0C |
| +0C | unused | **overlapped** (716..742: 816C2F18, 816C342C) | 0 |
| +10 | XUID, XUID list (100), session type, page text | same | |
| +18, 1C, 20 | session by id: 1, title, session id (787) | same | |
| +28 | join party: start game too (959) | 787's fifth argument | flag 80000: = 17559's +2C |
| +2C | - | join party: start game too (816C4468) | 0 |
| +330 | number of XUIDs | same, but missing for video chat | flag 1000 with a XUID: 1 |
| +334 | text, 256 characters | same | |
| +534..+64C | custom message | same | |
There is no extra word in front, unlike hud.xex's block. Only for a new page (80000004, a[0] bit 0). After 80000009 the block comes back
in 9199's form behind the page's own state (1616 + 11474 = 13090 bytes, the size the page asks for at 9011A028).

## Flags -> what the page starts with (9012A8C8). Tabs: 0 Party, 1 Friends, 2 Messages, 3 Players
| flag | request | start |
|---|---|---|
| 0 | XamShowFriendsUI 703 | Friends |
| 1 | XamShowMessagesUI 704/735 | Messages |
| 2 / 4 / 8 | message 716, game invite 717, friend request 718 | Messages, new message of kind 0 / 3 / 4 |
| 10 | XamShowPlayersUI 712 | Players |
| 20 | XamShowGamerCardUIForXUID(p) 725/771 | Friends, the profile on top; closing it closes the page |
| 40 | XamShowPartyUI 773, 21016 | Party |
| 100 (500) | private chat invite 731 | new message of kind 1 |
| 200 | XamShowRecentMessageUI(Ex) 733/734 | Messages, that message |
| 1000 | video chat invite 740 (17559: 1020) | kind 6; 20 is taken out |
| 2000 | custom message 741 | kind 7 |
| 4000 | custom player list 742 | Players, the list on top |
| 8020 | join session 769/787 | profile, joins |
| 20000 | party invite 774 | Party, message of kind 2 if allowed and not in a party yet, else the Party tab |
| 40000 | XamShowCommunitySessionsUI 779, 21017, kind in +10 | bit 1 of the kind: Friends; else Party with the sessions on top |
| 80020 | join party 959 (also from 788) | profile, joins the party |
| 100000 | XamShowFofUI 1572, new in 17559 | -> 20: the profile, which has "View Friends". 9199 has no direct request for it |

## Back to the caller
Page -> 90116118: XamAppUnloadSelf, then XMsgCompleteIORequest(overlapped, 0 or 1627, HRESULT, 0). Same call in 17559. Only 741 and 742 have an overlapped.

## Differences before the page is loaded
- 17559 (816C1718) loads the page only for a user signed in to Live (state 2). 9199 (81914F28) also loaded it without, and the page shows its own
  message (901177E8, texts 49 and 116). In 17559 nothing opens then (or 816F01B8 answers for the Xenon button).
- 17559 has `XamShowQuickChatUIp` 816C2060 with a block of 8 bytes {user, flags}; 9199's quick chat has 12 {user, flags, contact}. The page calls it
  with a contact at 90115D08, 90124BDC. The common shim for 766 drops the contact.

## Data: checked equal
- Friends: XFriendsCreateEnumerator with 100 (901384C8), entries of 196 bytes. 17559 refuses more than 100 too (818DE060). No 1000 friends here.
- Presence 164 bytes per user; recent players 50 x 48 bytes; internal party list {count, 32 x 128}, read alike by xam 17559 (819041C8) and
  9199 (81ADC368); public party list {count, 32 x 120}.
- Requests to 252: 04 0C 0D 0E 17 19 1C 1E 20 24 26 27 28 2A 2C 2D 2E 30 3F 44 47 (5800xx) are all there with the same arguments; every numbered
  request is in 17559's schema; only 1542, 1544, 1555 changed (1544 sizes itself). 253: 100001/3/4/5/C same. 251: B0019, B001B are the SDK's.
- Messenger, 247: 17559's own answers 200023, 20002B, 20002C only, everything else 80004001 at once (8199B430). The page never passes an
  overlapped there, so nothing waits: it takes that as "no messenger" and shows no contacts.
- Class names: only AsyncTaskManager0 exists in xam 17559 (renamed). MessageScene is also in both huds: the Guide must have unregistered (80000005).

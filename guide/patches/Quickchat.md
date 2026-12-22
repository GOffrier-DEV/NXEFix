# Quickchat 9199 (Chat & IM)

## Opening - CONFIRMED
| | 9199 | 17559 |
|---|---|---|
| calls | 706 (user), 766 (user, conversation), 965 | 706, 2871 (user, flags), 965; 766 is gone |
| request | FE/21006, 12 bytes {user, flags, conversation} (819153B8) | FE/21006, **8** bytes {user, flags} (816C2060) |
| application | quickchat.xex (819194E4) | Guide.ChatAndMessenger.xex (816C789C) |

| flags 9199 | flags 17559 | what opens |
|---|---|---|
| 0 | 0 | the page, chat channels first (706) |
| 1, conversation id or -1 | doesn't exist | the page on the Messenger tab (766; type 1 at 90103EF4) |
| 2 | 1 | only the question "multiplayer session requires the game chat channel" (text 25), user 255 (965) |
| 4 | 2 | only the question "there may be players in the game chat channel" (text 24), user 255 (965) |

`QuickchatParameters` (shims.cpp) makes the 12 bytes from the 8; passing 17559's block straight through would read past its end
and open the Messenger tab for a game's question. `ShowMessenger9199` replaces 766 of guide.cpp once this page is in place.
a[1] = parameters, a[3] = user, no dword in front. 80000009 saves 32 bytes (type, selection, id). No result, no overlapped.

## App FD (channels) - CONFIRMED same numbers and structures
100002 {user, xuid qword +8}, 100004 {user, channel +8, xuid +10, qword +18, flags +20} + overlapped (28h bytes; 81ADA5B8 / 81902EE0),
100006 {user, xuid +8}, 10000C {5 channels of 48 bytes, active channel of 24 bytes} (81AD9858 / 81901E18: same 240 bytes),
100015 {on}. Notification 82000006 (channels changed) is sent by both. The page calls 100004 without an overlapped of its own.
Party (2815 2819 2831 773 774), 731 and 734 have the same arguments. The invitations are read with FC/58004 and FC/58024, the same
library code as in both Guides (90111CD8 = 913FD750 = hud17559 913F9D60).
App F5 (400001-400005, ximecore) is only used while typing in a Messenger conversation: not compared, not reachable.

## App F7 (Messenger) - CONFIRMED
In 9199 xmsgr.xex is resident for it (table 818742A0) and always answers. 17559 has F7 inside xam ("Xam.LiveMessenger.xex", 81996FB8): it
answers only 200023, 20002B, 20002C (8199B430), 80004001 to all others. ..\messenger.inl gives XMsgr's answers instead (500 and 503).
The page looks at 9010C4C8, first from 9010CE94, then every 100 ms:
| 20001F | 20001A | page shows |
|---|---|---|
| 0 | 0, no Messenger account | state 2, "SignUp" with its button: what a 9199 console shows for such a profile |
| 0 | 1, account, 200002 = 0 | state 4, "SignedOut" with "Sign In" |
| 1 / 2 / 3 | any | "Disabled" with text 16 region / 15 blocked / 14 child account |
| < 0 | any | "Disabled" with text 16. This is what happens WITHOUT messenger.inl (80004001) |
Sign Up in the dash restarts it with launch data (90109B78): Prism's or 17559's answer to that was not checked. Sign In: see messenger.inl.
No call uses an overlapped (901139A0). The channel tab doesn't depend on any of this.

## Calls that are gone or changed
| ordinal | 9199 | here |
|---|---|---|
| 445 | text pad's Messenger light, kernel 688 | kernel 688, 0 if the kernel doesn't have it |
| 574 / 575 | profile setting 1004003D read / write | the same through 537 / 538 |
| 767 | keyboard with a conversation id at +0C, flag 40000000h | 705; not reachable without a conversation |
| 572 | (user, address, password, overlapped) | **changed** to (user, on, overlapped) at 816DEF78: password would be used as overlapped. Refused with 80004005; not reachable |

572 is also called by Friends (9013B68C) and Marketplace (90157CF4): they need the same look.

## Not solved
"Video Chat" in the list restarts into the dash with launch data {0, command 25, user, ..} (90104138, 90106B6C). Whether 17559's dash,
or Prism, takes command 25 was not checked; 9199's own answer is a page of its dash.

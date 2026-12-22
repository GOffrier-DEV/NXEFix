# Voicemail 9199 (recorder, player, camera) and the message pages

voicemail.xex is NOT the message list. List, details, compose and send are in friends.xex (strings 90101DB0 "Guide/Messages/MessageList",
90103C60 NewMessage.xur). voicemail.xex is opened by friends.xex (4 calls) and gamerprofile.xex (1 call) to record or play a
voice attachment and to take or show a photo.

## Voicemail: opening - CONFIRMED identical
| | 9199 | 17559 |
|---|---|---|
| call | 707 XamShowVoiceMailUI 819156C0 | 707, 816C2218 |
| request | FE/21007, 52 bytes | FE/21007, 52 bytes (816C2290) |
| application | voicemail.xex (81919504) | Guide.Voicemail.xex (816C78B0) |

Parameters, same offsets in both (page: 9010D1E0). No translation, no dword in front:
+00 user, +04 flags, +08 voice data, +0C room (6000 when recording), +10 bytes of voice, +14 word codec (2 = recording, 1 = old messages),
+18 / +1C photo pointers, +20 room, +24 bytes, +28 / +2A words width and height (320, 240), +2C word, +30 result {type, bytes}.
Flags: 1 or 2 = voice page (2: may record), 8 or 10h = camera, else photo display (9010D0B4, 9010D8D0).
Result (9010E780..9010E7E0): {3, bytes} recorded and accepted, {0, 0} not. No overlapped: the caller waits for the page to close.
Open (80000004) uses a[1] = parameters, a[3] = user.

## Recording and playing: app FD, uvbase - CONFIRMED same numbers and structures
| message | meaning | 9199 | 17559 |
|---|---|---|---|
| 100007 | begin {user, stream object}, no overlapped | 81ADA810 | 81903140 |
| 100008 | play, overlapped as r5 | 81AD9F20 | 819026C0 |
| 100009 | record, overlapped as r5 | 81AD9F28 | 819026C8 |
| 10000A | stop | 81AD9F30 | 819026D0 |
| 10000B | end | 81ADAC68 | 81903600 |
| 100013 | is there sound {out} | 81AD9F38 | 819026D8 |

xam calls four methods of the page's stream object: vtable +0, +4, +8, +C with the same arguments in both (81ADCF28/81904E74,
81ADCD8C/81904BDC, 81ADCE54/81904CA0, 81ADC0D0/81903F20). Codecs are inside the page. Nothing in it waits for a server.

## Camera
xboxkrnl 538-547 (XUsbcam*) all exist. 2110 has the same number and is another function in 17559 (9199: width, height, format, bits,
texture, pitch; 17559 8177E008: brush, width*, height*): without the shim the page writes through its own numbers.
2113-2115 create, release and draw the YUV picture. xam 17559 exports the D3D calls (2200-2268; the names of 2215 and 2216 in
ex17559.txt are wrong, they are SRCBLEND and DESTBLEND, see 816CA640). The page's shader containers are rewritten at load from its
own image; shader.py runs the same conversion and compares its headers with fxc 21256's. The microcode is unchanged.

## Messages (friends.xex, for the page agent of Friends)
All go through FE/21002, 1616 bytes: +00 user, +04 flags, +10 player or message id, +330 number of players (list at +10),
+334 text (256 characters). The translation is `FriendsOpen` in ag2\3\Friends\shims.cpp; the list here agrees with it.
| call | flags | 9199 | 17559 | translate |
|---|---|---|---|---|
| 704 / 735 messages | 1 (735 adds r4) | 81915138 | 816C1E40 | - |
| 734 open one message (flags, user, id qword, r6) | r3 or 200h; id +10, r6 +18 | 819151F0 | 816C1EC0 | - |
| 733 | 734 with flags 0 | 81916BC8 | same | - |
| 716 compose to players (user, list, count, text) | 2; list +10, count +330, text +334 | 81915DE8 | 816C2CD8 | - |
| 741 custom message | 2000h | overlapped +08 | overlapped +0C | +0C -> +08 |
| 742 custom player list | 4000h | overlapped +08 | +0C | +0C -> +08 |
| 717 game invitation | 4 | 81916100 | 816C2FB0 | - |
| 718 friend request | 8 | 819162C0 | 816C3118 | - |
| 731 private chat invitation | 500h, r4 +10 | 81916390 | 816C31A0 | - |
| 740 video chat invitation | 1000h, count 1 at +330 | 819161F0 | 1020h, no count (816C3060) | flags, count |
| 774 party invitation | 20000h | 81916450 | 816C3220 | - |
| 959 join party | r5 +28 | 81916E30 | r5 +2C (816C4408) | +2C -> +28 |
| 1572 friends of friends | - | doesn't exist | 100000h | stays with 17559's page |
Compose to one player: 716 with a list of one XUID. 17559 clears +08 everywhere else; 9199 reads it only for the custom calls (their senders).

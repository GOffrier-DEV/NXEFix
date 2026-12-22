# vk (on-screen keyboard)
All CONFIRMED in code unless marked.

| | 9199 | 17559 |
|---|---|---|
| call | XamShowKeyboardUI (705) 819152A0 | 816C1F38; branded (1232) 816C1FC0 |
| message to app 0xFE | 0x21005, 0x24 bytes | 0x21005, 0x20 bytes; branded 0x21010, 0x24 bytes |
| handler | 819194D0: XamAppLoad("vk.xex", user, p, 0x24, overlapped, 0) | 816C77C8: XamAppLoad("vk.xex", user, p, 0x20 / 0x24, overlapped, 0) |
| program id | 11, app 0xFF | same |

| 9199 | 17559 | |
|---|---|---|
| +00 | +00 | user |
| +04 | +04 | length of the result in characters, with the end (r9 / r10) |
| +08 | +08 | flags |
| +0C | - | Messenger conversation, only with flag 0x40000000: 0 |
| +10 +14 +18 | +0C +10 +14 | default text, title, description |
| +1C | +18 | result |
| +20 | +1C | overlapped |

`OpenKeyboard` in shims.cpp does it. The page copies 0x24 bytes (917DE708), so `room` may go away afterwards. A page opened again gets its own 0x24 bytes.

Flags: 0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80 (password, 8226 as bullets), 0x100 (product key in groups of five), 0x1000 Japanese, 0x2000 Korean, 0x4000
Traditional Chinese, 0x8000 Russian, 0x10000 Latin extended (Polish), 0x20000 Simplified Chinese, 0x40000/0x80000 hiragana/katakana only, 0x10000000 focus on Done,
0x20000000 text selected: the same bits in both. Left to 17559's page: 0x100000 Greek, 0x200000 Czech/Slovak/Hungarian, 0x400000 Turkish, 0x08000000 branded.
0x40000000 is ignored by 17559 and is cleared.

Return: result = lstrcpynW(result, text, length) on Done (917DD8F0), nothing written on B. Then XamAppUnloadSelf and XMsgCompleteIORequest(overlapped,
0 or 1627, 0 or 1223) (917DE838..60). 17559's page gives the same pair (917DEE98..ECC). Closed from outside (Guide button): the page completes nothing in either
xam; xam does, with 1223 (9199 8191A9D0, 17559 816C95B8, only while it is still 997). No hang.

Input methods: XMsgInProcessCall(0xF5, 0x400001..5): the same five messages, blocks and number tables in both pages (917D8740.. / 917D4098..). 0xF5 is
ximecore.xex in xam's table (815F9200), loaded on demand: 17559's engine answers. 17559 also reports clause kinds 7 and 8 (917D4510); 9199 knows 4 and 5.
17559 sends them for its prediction mode, which only its own page asks for (0x40000000 in the first message): PLAUSIBLE that they never come.

Chatpad, USB keyboard: XamInputGetKeystrokeHudEx, SetKeyLocks, ToggleKeyLocks, SetKeyboardTranslationHud with the same arguments. Not in 9199's page: Kinect,
SmartGlass text entry (XamLrcKeyboard*), word prediction, emoticons.

XUI: one message changed (patch.py). Received messages 14 19 29 36 37 39 2012 2015 2022: the same. Classes CKeyboardScene and ClauseList are not in xam 17559.

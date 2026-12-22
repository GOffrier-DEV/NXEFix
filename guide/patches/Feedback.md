# Feedback: opening (CONFIRMED unless marked)
9199: XMsgSystemProcessCall(0xFE, 0x21009, block, 0x18) -> XamAppLoad("feedback.xex"). 17559: the same message and block -> "Guide.PlayerFeedback.xex" (816C77C8 case 135177).
Block: `+00 user, +08 XUID, +10 type`: 0 player review (710), 1 complaint (723), 2 own reputation (724). Scenes 1830, 1820, 1834 (table 9010F824).
Translation: none (OpenFeedback refuses types above 2). No result, no overlapped.
Difference before it: 17559 (816C1718) opens it only when the user is connected to Xbox LIVE, else returns 5. 9199 asked only for how to open it.
ShowFeedback in gamerprofile/shims.cpp does what 9199 did; for the Friends page: 710 -> ShowFeedback(user, xuid, 0), 723 -> ShowFeedback(user, xuid, 1).

# Requests (app 0xFC)
0x58003, 4, 7, 17, 20 are handled by 17559 (table 8162A708). Tasks 0x1004, 0xB01, 0x1005, 0x1001, 0x206 are in 17559's schema with the same sizes; numbers are looked up at run time.
All need a connection. Without one starting them fails, so nothing is left running (PLAUSIBLE: read from the calls, not run). Code of Conduct is downloaded over HTTP from an address
that Xbox LIVE gives (0x58007): no text without it.
0xFC messages 17559 does NOT handle, for the other pages: 58009 5800A 58018 5802F 58036 5803E 5804C-58051 53 54 57 58 5E-63 65 6A-6F 71.

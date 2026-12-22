# gamerprofile.xex: opening (CONFIRMED unless marked)
Both xams: XMsgSystemProcessCall(0xFE, 0x21008, block, 0x220) -> XamAppLoad("gamerprofile.xex", block[0], block, 0x220, overlapped).
9199 handler 81919420 case 8191950C, 17559 816C77C8 case 135176. Same name, same block, no word in front:
`+00 user, +04 page, +08 XUID (0 = own), +10 title id, +14 achievement id, +18.. 0x200 bytes (738 only, behind it)`.
The page copies it to object+70h (9010E9B0; 17559's page the same). Message 0x80000004 and register call (0xFF, 0xD) the same.

| page | scene own / other XUID | 9199 | 17559 |
|---|---|---|---|
| 0 | GamerCardScene | 708 81916BF0 | 816C40F0 |
| 1 | 820 / 825 | 720 81917148 | 816C48A0 |
| 2 | 804 / 826-7 | 709, 962 81917010 | 816C4678 |
| 3 | 808 | 956 81917340 | 816C4B40 |
| 4 | 804, then 828 | 736 819170B0 | 816C4808 |
| 5 | 809 | 738 81916ED8 | 816C4540 |
| 6 | 837 games | 967 819171F0 | 816C49F0 |
| 7 | 837 awards | 966 81917298 | 816C4A98 |
| 8, 9 | none | - | 1134, 1148 (Kinect achievements, games): keep 17559's page (OpenProfile) |

Translation: none for 0-7. Nothing comes back: no result, no overlapped used. Return of the call 0, 5 (another one is open), 14, 1627, as in 9199.
Scene table 90122428 (page*2 + other XUID); saved state 0x80000009: 0x220 + 1 + 4 bytes, 17559's has one more field: not interchangeable.
Another person's card (771/725) is message 0x21003 (friends), not this page.

# What it starts
- Reputation row: 724, see ShowReputation (17559 refuses unless connected).
- Privacy settings: launch data {0, 11, user} to the dash; more pictures: {0, 17, user}. 17559's page sends 13 for the pictures and 63 for the
  gamertag, for a 17559 dash. The dash here is 9199's, so 11 and 17 stay.
- Avatar editor: 9199 searches the package and launches the file; now xam's own XamLaunchAvatarEditor, which is what 17559's page does. It is 17559's editor.
- Take a picture (ChangePersonalTile): only with a camera; needs voicemail (707, type 0x10). Looked up as Guide.Voicemail.xex. PLAUSIBLE: not known whether
  that name is in the package index; if not, the button is missing.
- Text fields: vk.xex inside the page. 9199's block {user, room, flags, branding, text, title, description, result, overlapped}; 17559's has no branding
  (9011DF98 against 90123D48): 17559's keyboard would read every text one place off. KeysCreate translates, or HDD:\NXEfix\vk.xex is used.

# Xbox LIVE
The state comes from 90119EE8: bit 4 online profile, 8 connected. Not connected: motto, name, bio, location, zone, gamertag, privacy, more pictures show the
page's own "not connected" box and send nothing. Sent only when connected: schema tasks 0xC, 0x611, 0x801, 0xA02. Their message numbers are looked up in xam's schema at
run time and all four are in 17559's with the same sizes (gamerprofile 17559 sends the same ones).
Automatic sign-in for Messenger: app 0xF7 of 17559 knows only 0x200023, 2B, 2C (8199B430) and answers 0x20001A with 0x80004001: the page hides that part, as without Messenger.
Xbox One titles: 17559's page has a picture for title 2A992D3A, 9199's asks XamReadImage and shows none.

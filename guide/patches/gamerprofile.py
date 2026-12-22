# gamerprofile.xex 9199 (90100000) for xam 17559. Checked by ..\check.py. Compared call by call with 17559's own gamerprofile.
_C = "XM_GET_CURSEL has 28 bytes of data in 17559 (its own page 90117E28, 901193D8): larger frame, message at 50h, data at 70h"
WORDS = [
 (0x9011F800, 0x38A00008, 0x38A0001C, _C), (0x9011E638, 0x9421FF70, 0x9421FF50, _C), (0x9011E644, 0x38810050, 0x38810070, _C),
 (0x9011E648, 0x38610060, 0x38610050, _C), (0x9011E650, 0x38810060, 0x38810050, _C), (0x9011E664, 0x81610054, 0x81610074, _C),
 (0x9011E66C, 0x80610050, 0x80610070, _C), (0x9011E670, 0x38210090, 0x382100B0, _C),
 (0x9011EEC8, 0x38A00014, 0x38A00018, "XM_SET_SMOOTHSCROLL has 24 bytes in 17559 (90124B1C), the last word 0; the caller's frame has the room"),
]
_S = 'sharedres://'
STRINGS = [(a, _S + n, n) for a, n in (     # other pictures under these names in 17559: 9199's go into the page's own section "gp"
 (0x90102258, 'secretAchievement.png'), (0x901022A0, 'unearnedAchievement.png'), (0x901022E8, 'ico_32x_Zone_Underground.png'),
 (0x90102340, 'ico_32x_Zone_Family.png'), (0x90102388, 'ico_32x_Zone_Pro.png'), (0x901023D0, 'ico_32x_Zone_RR.png'),
 (0x90102A50, 'unearnedAvatarAward.png'))]
# 9199's file (under hud\) -> name in "gp". The first three are asked by the scenes, whose names change with the conversion
IMAGES = {
 'GScore_white.png': 'w/x/s9_49180/GScore_white.png', 'ico_32x_camera.png': 'w/x/s9_49180/ico_32x_camera.PNG',
 'ico_64x_Gamertiles.png': 'ag/7/x9/424f00/ico_64x_Gamertiles.png',
 'secretAchievement.png': 'ag/7/x9/424f00/secretAchievement.png', 'unearnedAchievement.png': 'ag/7/x9/424f00/unearnedAchievement.png',
 'ico_32x_Zone_Underground.png': 'ag/7/x9/424f00/ico_32x_zone_Underground.png', 'ico_32x_Zone_Family.png': 'ag/7/x9/424f00/ico_32x_zone_Family.png',
 'ico_32x_Zone_Pro.png': 'ag/7/x9/424f00/ico_32x_zone_Pro.png', 'ico_32x_Zone_RR.png': 'ag/7/x9/424f00/ico_32x_zone_RR.png',
 'unearnedAvatarAward.png': 'w/x/s9_49180/unearnedAvatarAward.png'}
# xam's gamer card, for the section "skin" of guide.xex: 9199's gamercrd section (scene in 17559's format, its GScore_white.png by plain name)
CARD = ['w/v8/s9_0/GamerCard.xur', 'w/x/s9_0/Star.png', 'w/x/s9_0/<language>/GamerCard.xus', 'w/x/s9_49180/GScore_white.png']
NOTES = """sharedres://ico_32x_ConsoleType*.png and the 26 gamer pictures (64_fffe07d1*, 32_*) have the same pixels in 17559: they stay.
sharedres://LiveAll.xus and LiveProfile.xus: guide.cpp's LoadTexts takes them from guide.xex.
Not in the page: messages 5 and 6 (parent changed, bounds), numeric property ids, class objects imported from xam (its AsyncTaskManager is its own)."""

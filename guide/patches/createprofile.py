WORDS=[
 (0x90103AB0,0x4BFFF5D9,0x48007F25,'join Live: call the XamLoaderLaunchTitleEx stub with the scene in r3 -> CreateLaunchTitle (shims.cpp)'),
 (0x90104654,0x409A0020,0x48000020,'console setting (3,8), the profile signed in at power-on: 9199 sets it to the new profile if there is none, 17559s page does not. Left out for safety; drop this line for 9199s way'),
 # the structure given to the keyboard inside the page (vk.xex, ordinal 3): 17559 dropped the word behind the flags.
 # ONLY while that keyboard is 17559's vk.xex. With 9199's vk leave these five out (VK17).
 (0x9010AD04,0x911F0034,0x911F0030,'vk: default text +10 -> +0C'),
 (0x9010AD08,0x90DF0038,0x90DF0034,'vk: title +14 -> +10'),
 (0x9010AD0C,0x917F003C,0x917F0038,'vk: description +18 -> +14'),
 (0x9010ACF4,0x90BF0040,0x90BF003C,'vk: buffer +1C -> +18'),
 (0x9010AD10,0x913F0044,0x913F0040,'vk: overlapped +20 -> +1C'),
]
VK17=[0x9010AD04,0x9010AD08,0x9010AD0C,0x9010ACF4,0x9010AD10]
STRINGS=[]
IMAGES=['GScore_white.png']   # sharedres, Congratulations.xur; 17559's file is another one. ico_64x_Friend/livelogo_upsell: only RecoveryIntro.xur, not opened
NOTES='''AsyncTaskManager: the page registers a class of its own under the first free name AsyncTaskManager0..9 (90109FB8). Do NOT apply the +4 patch.
sharedres://LiveAll.xus, LiveProfile.xus and the ConsoleType/Zone/achievement pictures in .rdata have no code reference.
90101280 "vk.xex" is loaded from flash by the page itself (9010A988, XexLoadImage flags 40000008, ordinals 1..4).'''

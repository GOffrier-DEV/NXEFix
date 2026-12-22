WORDS=[
 (0x90103AB0,0x4BFFF5D9,0x48007F25,'join Live: call the XamLoaderLaunchTitleEx stub with the scene in r3 -> CreateLaunchTitle (shims.cpp)'),
 (0x90104654,0x409A0020,0x48000020,'console setting (3,8), the profile signed in at power-on: 9199 sets it to the new profile if there is none, 17559s page does not. Left out for safety; drop this line for 9199s way'),
]
STRINGS=[]
IMAGES=['GScore_white.png']   # sharedres, Congratulations.xur; 17559's file is another one. ico_64x_Friend/livelogo_upsell: only RecoveryIntro.xur, not opened
NOTES='''AsyncTaskManager: the page registers a class of its own under the first free name AsyncTaskManager0..9 (90109FB8). Do NOT apply the +4 patch.
sharedres://LiveAll.xus, LiveProfile.xus and the ConsoleType/Zone/achievement pictures in .rdata have no code reference.
90101280 "vk.xex" is loaded from flash by the page itself (9010A988, XexLoadImage flags 40000008, ordinals 1..4):
pages/keys.inl gives it 9199's, and turns the structure round for 17559's if ours is missing. No word patches for it.'''

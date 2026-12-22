# 9199 marketplace.xex (90100000) on xam 17559
WORDS=[
 # XM_GET_CURSEL (2007): 8 bytes of data became 28. Message at 50h, data at 70h, larger frame (as in the Guide)
 (0x9013D648,0x38A00008,0x38A0001C,'cbData 28'),
 (0x90123A40,0x9421FF70,0x9421FF50,'frame B0h'),
 (0x90123A4C,0x38810050,0x38810070,'data at 70h'),
 (0x90123A50,0x38610060,0x38610050,'message at 50h'),
 (0x90123A58,0x38810060,0x38810050,'message at 50h'),
 (0x90123A6C,0x81610054,0x81610074,'second result'),
 (0x90123A74,0x80610050,0x80610070,'first result'),
 (0x90123A78,0x38210090,0x382100B0,'frame B0h'),
 # It loads deviceselector.xex itself (XexLoadImage, exports 1-3) and hands over a parameter block, 17559's has one word
 # more in front: {0, user, type, flags, bytes, result, overlapped, 0}. The word before the block (+24h) is 0 at that moment.
 (0x9014CFC8,0x389F0028,0x389F0024,'block starts at +24h'),
 (0x9014D000,0x91440000,0x91440004,'user'),
 (0x9014CFF0,0xF91F0038,0xF91F0034,'bytes'),
 (0x9014CFF4,0x93DF0044,0x93DF0040,'overlapped, NULL'),
 (0x9014CFFC,0x917F0040,0x917F003C,'result pointer'),
 # The same with vk.xex: 17559's block has no word behind the flags. Its ninth word (+6Ch) stays 0 from the constructor
 (0x9014CBB4,0x911F005C,0x911F0058,'default text'),
 (0x9014CB9C,0x917F0060,0x917F005C,'title'),
 (0x9014CBB8,0x90FF0064,0x90FF0060,'description'),
 (0x9014CBBC,0x90DF0068,0x90DF0064,'buffer'),
 (0x9014CBA4,0x90BF006C,0x90BF0068,'overlapped'),
]
STRINGS=[]
IMAGES=['LiveAll.xus','LiveProfile.xus','LiveAddressStrings.xus','ico_32x_No.png','ico_96x_MSPoints.png','ccard_AmExp.png','ccard_Visa.png',
 'ico_32x_ConsoleTypeWinPC.png','ico_32x_ConsoleTypeXbox.png','ico_32x_ConsoleTypeXenon.png','ico_32x_Zone_Family.png','ico_32x_Zone_Pro.png',
 'ico_32x_Zone_RR.png','ico_32x_Zone_Underground.png','secretAchievement.png','unearnedAchievement.png']
NOTES='''No AsyncTaskManager patch: the page registers its own class (9014B660 picks a free digit). No handler for message 5.
Properties are set by name (840), none by number. Sections: media (scenes, texts), parental (RatingStrings.xus only).
The file has to be called marketplace.xex: 9014D308 finds the parental texts with GetModuleHandleA("marketplace.xex").'''

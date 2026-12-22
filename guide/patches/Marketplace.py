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
]
STRINGS=[]
IMAGES=['LiveAll.xus','LiveProfile.xus','LiveAddressStrings.xus']
# Only the download list and the details of one download are opened (pages\marketplace.inl). From their code (9011E428, 9010CD8C and the
# classes CActiveDownloadsScene, CPendingDownloadsList, CDownloadDetailsScene) no other scene, no age rating text and no shared
# picture can be reached. Take SCENES and NOSECTIONS out and put the pictures back (first version of this file) before opening more.
SCENES=['ActiveDownloads.xur','DownloadDetails.xur']
NOSECTIONS=['parental']
NOTES=r'''No AsyncTaskManager patch: the page registers its own class (9014B660 picks a free digit). No handler for message 5.
Properties are set by name (840), none by number. Sections: media (scenes, texts), parental (RatingStrings.xus only).
vk.xex and deviceselector.xex, which it loads itself, are handled in pages\keys.inl and pages\marketplace.inl, no words for them.
With the section parental the file has to be called marketplace.xex: 9014D308 finds the parental texts with GetModuleHandleA("marketplace.xex").'''

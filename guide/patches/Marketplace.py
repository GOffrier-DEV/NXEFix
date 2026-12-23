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
# Redeeming a code for a download (request 92Bh, 90144430): 17559's schema has two numbers in front of the xuid, 1 and 0 (its dash, 9224BCE8 and both of
# its callers, 923EA980 and 924386C4), 9199 has the 1 alone and at the end. With 9199's list the page refuses its own request before anything is sent.
# The eleven calls that make the list, 90144588..90144608, become 17559's list of twelve, written directly
OLD=[0x38810344,0x386100F0,0x4BFFFAF9,0x3881034C,0x386100F0,0x4BFFFAED,0x7F44D378,0x386100F0,
 0x4BFFFAE1,0x3881035C,0x386100F0,0x4BFFFAD5,0x7FA4EB78,0x386100F0,0x4BFFFAC9,0x7F84E378,
 0x386100F0,0x4BFFFABD,0x388100A8,0x386100F0,0x4BFFFAB1,0x388100B0,0x386100F0,0x4BFFFAA5,
 0x38810084,0x386100F0,0x4BFFFA99,0x3881008C,0x386100F0,0x4BFFFA8D,0x3881009C,0x386100F0,
 0x4BFFFA81]
NEW=[0x93C10088,0x3920000C,0x912102F0,0x7D2903A6,0x39600004,0x394100E0,0x956A0010,0x4200FFFC,
 0x38810344,0xF88100F8,0x3881034C,0xF8810108,0xFB410118,0x3881035C,0xF8810128,0xFBA10138,
 0xFB810148,0x3881009C,0xF8810158,0x38810088,0xF8810168,0x388100A8,0xF8810178,0x388100B0,
 0xF8810188,0x38810084,0xF8810198,0x3881008C,0xF88101A8,0x60000000,0x60000000,0x60000000,
 0x60000000]
WORDS+=[(0x90144588+4*i,o,n,'argument list of 92Bh') for i,(o,n) in enumerate(zip(OLD,NEW)) if o!=n]
STRINGS=[]
IMAGES=['LiveAll.xus','LiveProfile.xus','LiveAddressStrings.xus']
# Opened (pages\marketplace.inl): the download list, the details of one download, and the page for a code with the scenes that can follow it: from the
# classes of each scene through their calls and tables to the next ones. No age rating text and no shared picture can be reached from these.
# Not in it: the account's data (AccountInformation.xur and what follows), behind the password page. That page stops before with its own error: its request
# 613h has a second argument in 17559. Take SCENES and NOSECTIONS out and put the pictures back (first version of this file) before opening more.
SCENES=['ActiveDownloads.xur','DownloadDetails.xur','1607_PrepaidCode.xur','1433_CodeConfirmationPoints.xur','1434_CodeConfirmationContent.xur',
 '1435_CodeConfirmationMembership.xur','1443_DownloadScene.xur','1445_AboutTextScene.xur','PasswordVerificationScene.xur']
NOSECTIONS=['parental']
NOTES=r'''No AsyncTaskManager patch: the page registers its own class (9014B660 picks a free digit). No handler for message 5.
Properties are set by name (840), none by number. Sections: media (scenes, texts), parental (RatingStrings.xus only).
vk.xex and deviceselector.xex, which it loads itself, are handled in pages\keys.inl and pages\marketplace.inl, no words for them.
With the section parental the file has to be called marketplace.xex: 9014D308 finds the parental texts with GetModuleHandleA("marketplace.xex").'''

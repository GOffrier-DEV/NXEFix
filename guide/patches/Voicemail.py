# Voicemail.xex 2.0.9199 (voice recorder/player and the photo camera) on XUI and xam 17559. Base 90100000, stays there.
WORDS=[
 # XM_GET_CURSEL: data 8 -> 28 bytes. Same function and same change as the Guide's 913FB5B8
 (0x901138B8,0x38A00008,0x38A0001C,'XM_GET_CURSEL: size of the data'),
 (0x901139B0,0x9421FF70,0x9421FF50,'larger frame'),
 (0x901139BC,0x38810050,0x38810070,'data at 70h'),
 (0x901139C0,0x38610060,0x38610050,'message at 50h'),
 (0x901139C8,0x38810060,0x38810050,'message at 50h'),
 (0x901139DC,0x81610054,0x81610074,'second result'),
 (0x901139E4,0x80610050,0x80610070,'selection'),
 (0x901139E8,0x38210090,0x382100B0,'larger frame'),
 # XM_GET_BOUNDS is 6 in 9199 (818D15B8) and 7 in 17559 (817C7F68); 6 is PARENT_CHANGED there and reads 12 bytes
 (0x9010FE08,0x38800006,0x38800007,'XM_GET_BOUNDS 6 -> 7'),
]
STRINGS=[]
IMAGES=['ico_32x_camera.png','ico_64x_Themes.png','ico_64x_Gamertiles.png']   # sharedres://, all in PhotoOptions.xur
NOTES='''PARENT_CHANGED (5) is not handled by this page. Classes registered: VoiceMailScene PhotoDisplayScene PhotoOptionsScene
PhotoCaptureScene PhotoEffectScene PhotoEffectList CameraPreviewControl VideoFeedZoomControl PhotoCaptureZoomButton: none
exists in xam 17559. HUDScene is their base class name and is not in xam 17559 as a string: same as for the Guide.
Own section "media" (5 xur, 1 xma, 8 png, 67 xus). Resource lookups 9010D870 9010D8BC 9010E410 9011037C 901103C8 use 798 (common shim).'''

# minimediaplayer.xex 9199 (90100000) for xam 17559. Checked by ..\check.py. mkpage.py finds the same words by its pattern.
W = "XM_GET_CURSEL (2007) has 28 bytes of data in 17559, not 8: message at 50h, data at 70h, frame B0h"
WORDS = [
 (0x90109058, 0x38A00008, 0x38A0001C, W), (0x90109088, 0x9421FF70, 0x9421FF50, W), (0x90109094, 0x38810050, 0x38810070, W),
 (0x90109098, 0x38610060, 0x38610050, W), (0x901090A0, 0x38810060, 0x38810050, W), (0x901090B4, 0x81610054, 0x81610074, W),
 (0x901090BC, 0x80610050, 0x80610070, W), (0x901090C0, 0x38210090, 0x382100B0, W),
]
STRINGS = []            # sharedres://ico_32x_ZuneLogo.png at 90100688: mkpage.py renames it
IMAGES = ["ico_32x_ZuneLogo.png"]
VISUALS = """Label_BodyRight_1line_small Label_Body_V List_Fullwidth_2icon_1string List_media List_media_files List_media_songs btn_Arrow btn_Fullwidth_2icon_1string
 btn_media btn_media_files btn_media_songs Label_Head legend_A legend_B legend_X legend_Y btn_standard_list XuiLabelCenterJustify Loading_Large Metapane XuiLabel XuiList XuiButton""".split()
SKINFILES = []
NOTES = ""

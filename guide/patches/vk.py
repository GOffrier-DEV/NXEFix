# vk.xex 9199 (917D0000) for xam 17559. Checked by ..\check.py. mkpage.py finds the same word by its pattern.
WORDS = [
 (0x917D9428, 0x38800006, 0x38800007, "XM_GET_BOUNDS is message 7 in 17559 (6 there is XM_PARENT_CHANGED with 12 bytes of data in the place of 8). "
                                      "Used for the width of the first key (917DAA5C) and of each key tried on a cursor move (917DAAD8)"),
]
STRINGS = []            # no sharedres:// or xam:// name in the code
IMAGES = []             # its own section 'vk' has all its pictures
# what its scenes ask from 9199's skin (closure over nested visuals): keep these when the skin is trimmed
VISUALS = """Label_BodyRight Label_Body_small XuiCaret XuiEdit btn_KbrdChar btn_LeftImageJ btn_RightImage btn_RightImageJ btn_RightImageK btn_RightImageT
 btn_topImage btn_topImageJ edit_NoArrows scr_Edit legend_A legend_B legend_X legend_Y Label_Head Label_Body list_Common XuiButton XuiLabel""".split()
SKINFILES = "kbrd_1.png kbrd_2.png kbrd_3.png vk_Focus.xma vk_Select.xma".split()
NOTES = "strings.xus of this page is keyed by names (flag byte 0: string, id, string, id ..), not by numbers"

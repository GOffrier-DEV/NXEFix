# Friends.xex 2.0.9199 (image pg\Friends.bin, base 0x90100000) on xam 17559
# run it: checks every old word / old string against the image
WORDS=[
 # XUI: "parent changed" is message 6 in 17559 (5 is "child added"). The only handler that compares 5.
 (0x90110DD8,0x2B090005,0x2B090006,'XM parent changed 5 -> 6'),
 # XM_GET_CURSEL: data grew from 8 to 28 bytes. Constructor 90121A38, its only caller 90112E18: larger frame, message at 50h, data at 70h
 (0x90121A50,0x38A00008,0x38A0001C,'GET_CURSEL cbData 8 -> 28'),
 (0x90112E28,0x9421FF70,0x9421FF50,'frame 90h -> B0h'),
 (0x90112E34,0x38810050,0x38810070,'data at 70h'),
 (0x90112E38,0x38610060,0x38610050,'message at 50h'),
 (0x90112E40,0x38810060,0x38810050,'message at 50h'),
 (0x90112E54,0x81610054,0x81610074,'second result word'),
 (0x90112E5C,0x80610050,0x80610070,'selected index'),
 (0x90112E60,0x38210090,0x382100B0,'frame'),
 # Online request 1555 (Windows Live account of a profile, PassportVerification scene only) has a third argument in 17559's
 # schema (request 04 10 00 83 01 83 02 0c instead of 04 08 00 83 01 0c): the page would marshal an uninitialised stack slot.
 # The call answers "failed" instead; the state machine then stops with 80004005 (9013B414) and its overlapped stays idle.
 (0x9013B408,0x4BFF8A39,0x3860065B,'bl 90133E40 -> li r3,1627'),
]
# UTF-16 strings in place, never longer than the old ones
STRINGS=[
 # Own task manager class. xam 17559 owns the name and its object is laid out 4 bytes further on; under another name the page's own
 # class (registered at 9011A1D8, created at 9013C178, unregistered BY NAME at 90117D74: with the old name that would remove xam's class) is used, with the page's own layout.
 (0x90140730,'AsyncTaskManager0','AsyncTaskManagerF'),
 # shared pictures of 9199 go into the page's own archive (IMAGES)
 (0x901011E4,'sharedres://ico_32x_camera.PNG','ico_32x_camera.PNG'),
 (0x90140268,'sharedres://ico_32x_PC.png','ico_32x_PC.png'),
 (0x901043F8,'sharedres://ico_32x_ConsoleTypeWinPC.png','ico_32x_ConsoleTypeWinPC.png'),
 (0x90104450,'sharedres://ico_32x_ConsoleTypeXenon.png','ico_32x_ConsoleTypeXenon.png'),
 (0x901044A8,'sharedres://ico_32x_ConsoleTypeXbox.png','ico_32x_ConsoleTypeXbox.png'),
]
_H='w/x/s9_49180/'; _X='ag/7/x9/424f00/'          # huduiskin 9199's shared archive, xam 9199's shared archive (relative to hud\)
IMAGES=[(_H+n) for n in ('ico_32x_camera.PNG','ico_32x_PC.png','ico_32x_ConsoleTypeWinPC.png','ico_32x_ConsoleTypeXenon.png',
  'ico_32x_ConsoleTypeXbox.png','ico_32x_Players.png','tab_Switch.xma')]+[(_X+n) for n in ('ico_32x_Friend.png','ico_32x_Mail.png',
  'ico_64x_voiceChatInvite.png','livelogo.png')]
NOTES='''
- Referenced by the page's XURs as sharedres://: ico_32x_Friend, ico_32x_Mail (tabs, message list), ico_32x_Players, tab_Switch.xma,
  ico_64x_voiceChatInvite, livelogo. The converter has to turn those into plain names too (as pack4.py's own()).
- Not renamed: the 9199 gamercard library's zone and achievement pictures (901044F8, 90104540, 90104588..90104670) and LiveAll/LiveProfile
  (90104A20, 90104A58): only in data tables, no code refers to them.
- Skin: the Guide's trimmed skin (ag\\4\\visuals.txt, DROP) lacks visuals this page needs: Reputation, btn_party, btn_party1, List_CommunitySessions,
  btn_CommunitySessions, List_RecentPlayers, btn_RecentPlayers, List_twoline-2icon..., btn_itemSpinnerParty, btn_spinner_party,
  Label_MetaHead_1lineMsngr, edit_AutoScroll ... Use the full 9199 skin or trim against this page's own XURs.
- Online request 1542 (needs 2292 instead of 2164 bytes in 17559) only runs after 1555: unreachable, not patched.
- XUI property numbers and the .xus keys 0x108..0x10A: only in the archive, properties are looked up by name in code (840).
'''
if __name__=='__main__':
    import struct,sys,os
    H=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..')); b=open(H+'/pg/Friends.bin','rb').read(); B=0x90100000; bad=0
    for a,o,n,w in WORDS:
        v,=struct.unpack('>I',b[a-B:a-B+4])

        if v!=o: print('MISMATCH %08X %08X'%(a,v)); bad+=1
    for a,o,n in STRINGS:
        e=(o+'\0').encode('utf-16-be'); assert len(n)<=len(o)
        if b[a-B:a-B+len(e)]!=e: print('MISMATCH string %08X'%a); bad+=1
        c=b.count(o.encode('utf-16-be')+b'\0\0'); 
        if c!=1: print('note: %s occurs %d times'%(o,c))
    for f in IMAGES:
        if not os.path.exists(os.path.join(H,f)): print('no file',f); bad+=1
    print(len(WORDS),'words',len(STRINGS),'strings',len(IMAGES),'images, problems:',bad)

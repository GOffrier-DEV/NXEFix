# hudbkgnd for the 9199 Guide: 9199's scene and keys (frames 0-261, same named frames) + what 17559's frame class needs on top
import xml.etree.ElementTree as E,copy,os,sys
W=os.path.dirname(os.path.abspath(__file__))+'/'
P=lambda n:E.parse(W+n)
t9,t17=P('hb9.xui'),P('hb17.xui'); r=t9.getroot(); s9=r.find('XuiScene'); s17=t17.getroot().find('XuiScene')
Id=lambda e:e.findtext('Properties/Id')
kid=lambda s,i:next(k for k in s if k.tag not in('Properties','Timelines') and Id(k)==i)
def put(e,n,v):
    p=e.find('Properties'); x=p.find(n)
    if x is None: x=E.SubElement(p,n)
    x.text=v
at=list(s9).index(kid(s9,'Legend'))
for i in('Nui_Center','ErrorShader'): s9.insert(at if i=='Nui_Center' else 1,copy.deepcopy(kid(s17,i)))
end=[i for i,k in enumerate(s9) if k.tag not in('Properties','Timelines')][-1]+1
for i in('Gamertag','Spinner'): s9.insert(end,copy.deepcopy(kid(s17,i)))
# 17559 leaves 8 between two legend entries, 9199 16: 8 more inside each button, 7 in the first (its legend is 7 to the left)
L=kid(s9,'Legend')
for b,pad in(('AButton',7),('BButton',8),('XButton',8),('YButton',8)):
    g=kid(L,b); put(g,'Width','%f'%(18+pad)); put(kid(g,'Image'),'Position','%f,0.000000,0.000000'%pad); put(kid(g,'Text'),'Position','%f,0.000000,0.000000'%(pad+1)); put(kid(g,'Image'),'ImagePath',b[0]+'-Button.png')
put(kid(s9,'imgPlayTimerIcon'),'ImagePath','PlayTimerIconSmall.png')
T9,T17=s9.find('Timelines'),s17.find('Timelines'); CUT=261
line=lambda T,i:next((l for l in T.findall('Timeline') if l.findtext('Id')==i),None)
nf=T9.find('NamedFrames')
for x in T17.findall('NamedFrames/NamedFrame'):
    if int(x.findtext('Time'))>CUT: nf.append(copy.deepcopy(x))
props=lambda l:[x.text for x in l.findall('TimelineProp')]; time=lambda k:int(k.findtext('Time'))
ORDER=lambda k:(k.find('Time'),k.find('Interpolation'))
for l17 in T17.findall('Timeline'):
    i=l17.findtext('Id'); l9=line(T9,i); late=[copy.deepcopy(k) for k in l17.findall('KeyFrame') if time(k)>CUT]; p17=props(l17)
    if l9 is None:          # not in 9199: out of sight until the Kinect frames
        n=E.SubElement(T9,'Timeline'); E.SubElement(n,'Id').text=i
        for p in p17: E.SubElement(n,'TimelineProp').text=p
        k=copy.deepcopy(l17.find('KeyFrame')); k.find('Time').text='0'; k.find('Interpolation').text='1'
        for p,v in zip(p17,k.findall('Prop')):
            if p=='Show': v.text='false'
            if p=='Opacity': v.text='0.000000'
        n.append(k); [n.append(q) for q in late]; continue
    p9=props(l9)
    if p9!=p17:
        assert p17[:len(p9)]==p9 and p17[len(p9):]==['TextColor'],(i,p9,p17); x=E.Element('TimelineProp'); x.text='TextColor'; l9.insert(1+len(p9),x)
        for k in l9.findall('KeyFrame'): E.SubElement(k,'Prop').text='0xe1ebebeb'
    if i=='Legend':
        for k in l9.findall('KeyFrame'):
            v=k.findall('Prop')[2]; a=[float(q) for q in v.text.split(',')]; v.text='%f,%f,%f'%(a[0]-7,a[1],a[2])
    for k in l9.findall('KeyFrame'): assert time(k)<=CUT
    # the last 9199 key must not run into the first Kinect one
    l9.findall('KeyFrame')[-1].find('Interpolation').text='1'
    for q in late: l9.append(q)
    if i=='GuideSound':
        print('sounds',sorted({k.findall('Prop')[0].text or '' for k in l9.findall('KeyFrame')}))
        for k in l9.findall('KeyFrame'):
            v=k.findall('Prop')[0]
            if time(k)<=CUT and v.text: v.text=v.text.split('/')[-1]
# HalfToFull twice. 9199's keys keep what is in the half panel in sight for 20 frames: its tabs fold away in them (GuideMain's '1Open') when a
# page of the same program follows (Quick Launch, Preferences). When another program's page is what grows the panel, the old one is gone and
# the new one already sits in there: it would show, vanish and show again. 17559's keys for the page hide it, everything else is the same.
# guide.cpp's FrameName takes this one for a program's first page.
AT,FIRST,LAST=500,35,74
for name,t,stop in(('HalfToFullNew',AT,0),('EndHalfToFullNew',AT+LAST-FIRST,1)):
    x=copy.deepcopy(next(x for x in nf if x.findtext('Name')==('EndHalfToFull' if stop else 'HalfToFull'))); x.find('Name').text=name; x.find('Time').text=str(t); nf.append(x)
for l in T9.findall('Timeline'):
    K=(line(T17,'AppHostElementId') if l.findtext('Id')=='AppHostElementId' else l).findall('KeyFrame'); before=[k for k in K if time(k)<=FIRST][-1]
    new=[k for k in K if FIRST<time(k)<=LAST]
    if time(before)<FIRST: assert not new and (before.findtext('Interpolation')=='1' or all(a.text==b.text for a,b in zip(before.findall('Prop'),K[K.index(before)+1].findall('Prop')))),l.findtext('Id')
    l.findall('KeyFrame')[-1].find('Interpolation').text='1'
    for n,k in enumerate([before]+new):
        k=copy.deepcopy(k); k.find('Time').text=str(AT+max(time(k),FIRST)-FIRST); l.append(k)
        if n==len(new): k.find('Interpolation').text='1'
for l in list(T9.findall('Timeline')): assert [time(k) for k in l.findall('KeyFrame')]==sorted(time(k) for k in l.findall('KeyFrame'))
t9.write(W+'frame.xui',encoding='utf-8'); print('elements',[Id(k) for k in s9 if k.tag not in('Properties','Timelines')])

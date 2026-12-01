"""Print start-up milestones from Islands of Insight log files: engine start, time at the start screen,
map load, the freezes after it, and the time from the Play Offline click to control.

usage: ioi_start_timeline.py IslandsofInsight.log [more logs...]
"""
import re,sys,datetime
pat=re.compile(r'^\[(\d{4})\.(\d\d)\.(\d\d)-(\d\d)\.(\d\d)\.(\d\d):(\d{3})\]\[\s*(\d+)\](.*)')
for fn in sys.argv[1:]:
    first=None;prev=None;prevmsg='';xr=0;ev={};paks=[];cmd='';n_bound=0;after_load_gaps=[]
    for l in open(fn,errors='replace'):
        if 'Mounting pak file' in l: paks.append(l.rsplit('/',1)[-1].strip().rstrip('.'))
        if l.startswith('LogInit: Command Line:'): cmd=l.split(':',2)[2].strip()
        m=pat.match(l)
        if not m: continue
        t=datetime.datetime(*map(int,m.groups()[:6]),int(m.group(7))*1000)
        if first is None: first=t
        s=(t-first).total_seconds(); msg=m.group(9)
        if prev is not None and 'Failed to create an OpenXR' in msg: xr+=s-prev
        def mark(k,once=True):
            if k not in ev or not once: ev[k]=s
        if '(Engine Initialization) Total time' in msg: mark('init'); ev['initv']=float(msg.split(':')[-1].split()[0])
        if 'sign-in to Kraken succeeded' in msg: mark('signin')
        if 'LoadMap: /Game/ASophia/Maps/MainMap' in msg: mark('loadstart')
        if 'to LoadMap(/Game/ASophia/Maps/MainMap' in msg: mark('loadend')
        if 'loadend' in ev and 'control' not in ev:
            if prev is not None and s-prev>0.4: after_load_gaps.append((round(s-prev,1),prevmsg[:45]))
            if 'feed event bound' in msg: n_bound+=1; mark('bound1')
            if 'MouseLockMode Changed, DoNotLock -> LockOnCapture' in msg and 'bound1' in ev: mark('control')
        prev=s;prevmsg=msg
    g=lambda k:ev.get(k,float('nan'))
    print(f"== {fn[-27:-4]} paks={','.join(p for p in paks if 'pakchunk' not in p)} cmd='{cmd}'")
    print(f"   init {g('initv'):.1f}s (OpenXR {xr:.1f}s) | menu wait {g('signin')-g('init'):.1f}s | signin->load {g('loadstart')-g('signin'):.1f} | LoadMap {g('loadend')-g('loadstart'):.1f} | big frames {g('bound1')-g('loadend'):.1f} | per-frame phase {g('control')-g('bound1'):.1f} ({n_bound} binds) | click->control {g('control')-g('signin'):.1f} | launch->control {g('control'):.1f}")
    print('   gaps after load:',after_load_gaps)

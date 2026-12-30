# Drives one or two copies of the game through multiplayer, each with a virtual pad and
# both against a server of their own on this PC (docs/testing.md, "Multiplayer on one PC").
#
#   python3 itc_recomp/tools/multiplayer_drive/drive.py <label> <host's steps> [guest's steps]
#
# Steps are files in steps/, a step a line: rk_h with rk_g is a ranked match, pl_h with
# pl_g a player match and a rematch, two_h with two_g quitting and a killed game,
# flash_h and close_h one game against fake players. Everything goes to
# itc_recomp/out/multiplayer_drive/<label>: logs, frames, sheets of them, ranks.db's rows.
# Needs python-evdev, numpy and Pillow, write access to /dev/uinput, and sqlite3.
#
# env: PORT, LIFE (seconds a game may run), HX and GX (extra flags), KEEP=1 (keep the
#   server's data and the keys), BIN (game), SRV (server; itc-fake-player beside it),
#   NAMES=Host,Guest
# steps: press b [n] | gas v | steer v | wait s | mark m | meet m [s] | until rx @s |
#   mash b|rx|s | shot n | sub file | kill (SIGKILL) | stop (SIGTERM) | srv <command> |
#   sh <command> | do <command> | ranks | have rx (logs YES or NO) | begin
import subprocess,sys,time,re,os,shutil,threading,signal,hashlib
from evdev import UInput,AbsInfo,ecodes as E
HERE=os.path.dirname(os.path.abspath(__file__)); R=os.path.realpath(HERE+'/../../..'); P=R+'/itc_recomp/out/multiplayer_drive'
BUILD=R+'/itc_recomp/out/build/linux-amd64-release'
BIN=os.environ.get('BIN',BUILD+'/itc'); SRV=os.path.abspath(os.environ.get('SRV',R+'/itc_recomp/out/build/server-tests/itc-server'))
PORT=os.environ.get('PORT','21170'); LIFE=os.environ.get('LIFE','420'); KEEP=os.environ.get('KEEP')=='1'
label=sys.argv[1]; S=P+'/'+label; shutil.rmtree(S,ignore_errors=True); os.makedirs(S)
DATA=P+'/data'
if not KEEP: shutil.rmtree(DATA,ignore_errors=True)
absc=[(a,AbsInfo(0,-32768,32767,16,128,0)) for a in (E.ABS_X,E.ABS_Y,E.ABS_RX,E.ABS_RY)]+[(a,AbsInfo(0,0,1023,0,0,0)) for a in (E.ABS_Z,E.ABS_RZ)]+[(a,AbsInfo(0,-1,1,0,0,0)) for a in (E.ABS_HAT0X,E.ABS_HAT0Y)]
btn={'a':304,'b':305,'x':307,'y':308,'lb':310,'rb':311,'start':315,'back':314}
hat={'up':(E.ABS_HAT0Y,-1),'down':(E.ABS_HAT0Y,1),'left':(E.ABS_HAT0X,-1),'right':(E.ABS_HAT0X,1)}
marks={}; ml=threading.Lock(); t0=time.time(); out=open(S+'/drive.txt','w')
def log(*a):
    s=' '.join(str(x) for x in a); print(s,flush=True); out.write(s+'\n'); out.flush()
def mk(m):
    with ml: return marks.setdefault(m,threading.Event())
def sha(p): return hashlib.sha256(open(p,'rb').read()).hexdigest()[:12]
def pids(exe):
    r=[]
    for d in os.listdir('/proc'):
        if d.isdigit():
            try:
                if os.path.realpath('/proc/%s/exe'%d).split(' (')[0]==exe: r.append(int(d))
            except OSError: pass
    return r
def ranks(tag):
    f=DATA+'/ranks.db'
    if not os.path.exists(f): log('ranks',tag,'no file'); return
    r=subprocess.run(['sqlite3','-readonly','-header',f,'.dump'],capture_output=True,text=True)
    open(S+'/ranks-%s.sql'%tag,'w').write(r.stdout+r.stderr); log('ranks',tag); log('\n'.join(l for l in r.stdout.splitlines() if l.startswith('INSERT')))
class G:
    def __init__(s,name,prod,extra,player):
        s.n=name; s.k=P+'/keys/'+name; s.d=S+'/'+name; os.makedirs(s.d); os.makedirs(s.k,exist_ok=True)
        if not KEEP and os.path.exists(s.k+'/multiplayer.key'): os.remove(s.k+'/multiplayer.key')
        s.exe=os.path.realpath(s.k)+'/itc'
        shutil.copy2(BIN,s.exe)
        log(name,'game',sha(s.exe),'built',time.strftime('%H:%M:%S',time.localtime(os.path.getmtime(s.exe))))
        shutil.rmtree(s.k+'/saves',ignore_errors=True); shutil.copytree(BUILD+'/saves',s.k+'/saves')
        open(s.k+'/itc.toml','w').write('audio_mute = true\nenable_mods = false\nfullscreen = false\n')
        s.D=s.d+'/dump'; os.makedirs(s.D); s.L=s.d+'/game.log'; s.pos=0; s.ok=False; s.shots=set()
        s.pad=UInput({E.EV_KEY:[304,305,307,308,310,311,314,315,316,317,318],E.EV_ABS:absc},name='ITC pad '+name,vendor=0x045E,product=prod,version=0x0114,bustype=E.BUS_USB)
        env=dict(os.environ,SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT='0x045E/0x%04X'%prod,SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS='1',XDG_DATA_DIRS='/usr/local/share:/usr/share')
        s.p=subprocess.Popen(['timeout',LIFE,s.exe,'--game_data_root='+R+'/itc/Import Tuner Challenge (USA)','--renderer=vulkan','--audio_mute=true','--fullscreen=false','--enable_mods=false','--log_level=info','--skip_intro','--first_time_launch=false','--log_file='+s.L,'--native_renderer_dump='+s.D,'--multiplayer_server=127.0.0.1:'+PORT,'--player_name='+player,'--multiplayer_key_file='+s.k+'/multiplayer.key','--width=960','--height=540']+extra,cwd=R,env=env,stdout=subprocess.DEVNULL,stderr=open(s.d+'/err.txt','w'))
    def say(s,*a): log('%6.1f %-5s'%(time.time()-t0,s.n),*a)
    def w(s,t,c,v): s.pad.write(t,c,v); s.pad.syn()
    def press(s,b):
        t,c,v=(E.EV_KEY,btn[b],1) if b in btn else (E.EV_ABS,)+hat[b]
        s.w(t,c,v); time.sleep(.12); s.w(t,c,0); time.sleep(.35)
    def text(s): return open(s.L,errors='ignore').read()[s.pos:] if os.path.exists(s.L) else ''
    def until(s,rx,to,b=None):
        e=time.time()+to
        while time.time()<e and s.p.poll() is None:
            m=re.search(rx,s.text())
            if m: s.pos+=m.end(); return True
            if b: s.press(b); time.sleep(.8)
            else: time.sleep(.1)
        s.say('TIMEOUT',rx); return False
    def shot(s,r):
        while r in s.shots: r+='_'
        s.shots.add(r)
        n=set(os.listdir(s.D)); open(s.D+'/now','w').close()
        for _ in range(60):
            time.sleep(.1); new=[x for x in os.listdir(s.D) if x not in n and x!='now' and os.path.exists(s.D+'/'+x+'/shown.pfm')]
            if new: time.sleep(.4); os.rename(s.D+'/'+new[0],s.D+'/'+r); [os.remove(e.path) for e in os.scandir(s.D+'/'+r) if e.name!='shown.pfm' and e.is_file()]; return
        s.say('NO FRAME',r)
    def meet(s,m,to):
        e=time.time()+to
        while time.time()<e and s.p.poll() is None and not ('fail' in marks and marks['fail'].is_set()):
            if mk(m).wait(.2): return True
        return False
    def signal(s,sig):
        for p in pids(s.exe): os.kill(p,sig)
    def run(s,f):
        try: s.ok=s.steps(f)
        except Exception as e: s.say('SCRIPT ERROR',repr(e))
        if not s.ok:
            if s.p.poll() is None: s.shot('failed')
            mk('fail').set()
    def steps(s,f):
        for line in open(HERE+'/steps/'+f):
            line=line.strip()
            if not line or line[0]=='#': continue
            c,_,r=line.partition(' ')
            if s.p.poll() is not None and c not in ('mark','wait','srv','ranks','sh','meet'): s.say('GAME ENDED',s.p.returncode); return False
            s.say(line)
            if c=='press':
                q=r.split()
                for _ in range(int(q[1]) if len(q)>1 else 1): s.press(q[0])
            elif c=='sub':
                if not s.steps(r): return False
            elif c=='begin':
                while not os.path.exists(s.L) and s.p.poll() is None: time.sleep(.1)
                s.say('started')
            elif c=='gas': s.w(E.EV_ABS,E.ABS_RZ,int(r))
            elif c=='steer': s.w(E.EV_ABS,E.ABS_X,int(r))
            elif c=='wait': time.sleep(float(r))
            elif c=='mark': mk(r).set()
            elif c=='meet':
                q=r.split()
                if not s.meet(q[0],float(q[1]) if len(q)>1 else 200): s.say('NOT MET',q[0]); return False
            elif c=='until':
                rx,_,to=r.rpartition(' @')
                if not s.until(rx,float(to)): return False
            elif c=='mash':
                b,rx,to=r.split('|')
                if not s.until(rx,float(to),b): return False
            elif c=='shot': s.shot(r)
            elif c=='have': s.say('YES' if re.search(r,s.text()) else 'NO',r)
            elif c=='kill': s.signal(signal.SIGKILL); s.p.wait(); s.say('killed',s.p.returncode)
            elif c=='stop': s.signal(signal.SIGTERM); s.p.wait(); s.say('stopped',s.p.returncode)
            elif c=='srv': q=subprocess.run([SRV]+r.split()+['--data='+DATA],capture_output=True,text=True); s.say('>',q.stdout+q.stderr)
            elif c=='sh': kids.append(subprocess.Popen(r,shell=True,cwd=P,stdout=open(S+'/sh.txt','a'),stderr=subprocess.STDOUT,start_new_session=True))
            elif c=='do': s.say('>',subprocess.run(r,shell=True,cwd=P,capture_output=True,text=True,timeout=120).stdout[-1500:])
            elif c=='ranks': ranks(r or 'x')
            else: s.say('WHAT?',line)
        return True
    def end(s):
        if s.p.poll() is None: s.signal(signal.SIGTERM)
        try: s.p.wait(10)
        except subprocess.TimeoutExpired: s.say('HUNG AT EXIT'); s.signal(signal.SIGKILL); s.p.wait()
        s.pad.close(); s.say('done',s.ok,'exit',s.p.returncode)
def server(): return subprocess.Popen([SRV,'--port='+PORT,'--data='+DATA]+os.environ.get('SX','').split(),stdin=subprocess.DEVNULL,stdout=open(S+'/server.log','a'),stderr=subprocess.STDOUT)
os.environ['F']=os.path.dirname(SRV)+'/itc-fake-player --server=127.0.0.1:'+PORT; os.environ['K']=P+'/keys'; os.makedirs(P+'/keys',exist_ok=True); os.environ['O']=S
kids=[]; log('server',sha(SRV)); srv=server()
names=os.environ.get('NAMES','Host,Guest').split(',')
fs=sys.argv[2:]; gs=[]
try:
    gs.append(G('host',int(os.environ.get('PADS','0x0317,0x0318').split(',')[0],16),os.environ.get('HX','--delta_time=true --max_fps=144').split(),names[0]))
    if len(fs)>1: gs.append(G('guest',int(os.environ.get('PADS','0x0317,0x0318').split(',')[1],16),os.environ.get('GX','--delta_time=false').split(),names[1]))
    ts=[threading.Thread(target=g.run,args=(f,)) for g,f in zip(gs,fs)]
    [t.start() for t in ts]; [t.join() for t in ts]
finally:
    for g in gs: g.end()
    for k in kids:
        try: os.killpg(k.pid,signal.SIGTERM)
        except OSError: pass
    log('server alive',srv.poll() is None); ranks('end')
    srv.terminate(); srv.wait(); log('server exit',srv.returncode)
import numpy as np
from PIL import Image,ImageDraw
ims=[]
for g in gs:
    for n in os.listdir(g.D):
        p=g.D+'/'+n+'/shown.pfm'
        if not os.path.exists(p): continue
        f=open(p,'rb'); f.readline(); W,H=map(int,f.readline().split()); f.readline()
        a=np.fromfile(f,'<f4').reshape(H,W,-1)[::-1]; t=os.path.getmtime(p)
        im=Image.fromarray((np.clip(a,0,1)*255).astype('u1')).convert('RGB'); im.save(S+'/'+g.n+'-'+n+'.png')
        im=im.resize((800,450)); ImageDraw.Draw(im).text((5,5),g.n+' '+n,fill=(255,0,0)); ims.append((t,im))
    shutil.rmtree(g.D,ignore_errors=True)
ims=[i for _,i in sorted(ims,key=lambda x:x[0])]
for q in range(0,len(ims),6):
    part=ims[q:q+6]; sh=Image.new('RGB',(1600,450*((len(part)+1)//2)))
    for k,im in enumerate(part): sh.paste(im,(800*(k%2),450*(k//2)))
    sh.save(S+'/sheet%d.png'%(q//6))

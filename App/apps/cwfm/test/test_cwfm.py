#!/usr/bin/env python3
"""CW FM against a simulated radio: decodes what it keys, checks every stop."""
import os, re, subprocess, sys, tempfile
H=os.path.dirname(os.path.abspath(__file__)); APP=os.path.dirname(H)
M={v:k for k,v in {"A":".-","B":"-...","C":"-.-.","D":"-..","E":".","F":"..-.","G":"--.","H":"....","I":"..","J":".---","K":"-.-","L":".-..","M":"--","N":"-.","O":"---","P":".--.","Q":"--.-","R":".-.","S":"...","T":"-","U":"..-","V":"...-","W":".--","X":"-..-","Y":"-.--","Z":"--..","0":"-----","1":".----","2":"..---","3":"...--","4":"....-","5":".....","6":"-....","7":"--...","8":"---..","9":"----.","?":"..--..","/":"-..-."}.items()}
T=tempfile.mkdtemp(); X=T+"/t"
subprocess.run(["gcc","-std=gnu11","-D_Static_assert(...)=","-g","-Wall","-Wextra","-Wno-unused-parameter","-Wno-cast-function-type","-Wno-incompatible-pointer-types","-fsanitize=address,undefined",H+"/host.c","-o",X],check=True)
def run(keys,call="N0CALL",deny=0,wpm=18):
    p=subprocess.run([X,APP+"/cwfm_assets.bin",call,str(deny),str(wpm),keys],capture_output=True,text=True)
    assert p.returncode==0,(p.stdout[-300:],p.stderr[-800:])
    ev=[]
    for l in p.stdout.splitlines():
        m=re.match(r"(\d+) (.+) (-?\d+)$",l)
        if m: ev.append((int(m[1]),m[2],int(m[3])))
    return ev,p.stdout
def decode(ev,wpm):
    dot=1200//wpm; out="";ch="";on=False;car=False;last=None;n=0
    for t,e,v in ev:
        if e=="carrier": car=bool(v)
        if e=="mute" and car:
            if not v and not on:
                if last is not None:
                    g=round((t-last)/dot); assert g in (1,3,7),(g,t)
                    if g>1: out+=M[ch];ch=""
                    if g==7: out+=" "
                on=True;s=t
            elif v and on:
                d=(t-s)/dot; assert min(abs(d-1),abs(d-3))<.12,(d,t)
                ch+="-" if d>2 else ".";on=False;last=t;n+=1
    return out+(M[ch] if ch else "")
def ok(n,c):
    print("PASS" if c else "FAIL",n)
    if not c: sys.exit(1)
WANT=["CQ CQ CQ DE N0CALL N0CALL K","N0CALL","5NN 007","TU N0CALL","TU 73","QRZ?","UR RST 599 599","NAME","QTH"]
for w in (8,18,30):
    for i,txt in enumerate(WANT):
        ev,o=run(f"200:{i+1},300:19,80000:13,80100:19",wpm=w); ok(f"{w} WPM key {i+1}: {txt}",decode(ev,w)==txt)
        ok("  NR only moves after TU",("nr=8" if i==3 else "nr=7") in o)
        c=[t for t,e,v in ev if e=="carrier"]; e1=[t for t,e,v in ev if e=="end"]
        ok("  one carrier, lead-in 400 ms, closed",len(c)==len(e1)==1 and next(t for t,e,v in ev if e=="mute" and v==0)-c[0]>=399)
for key,n in ((13,"EXIT"),(16,"PTT"),(5,"another key"),(1,"same key again")):
    ev,o=run(f"200:1,300:19,3000:{key},3600:19,9000:13,9100:19"); e=[t for t,x,v in ev if x=="end"]
    ok(f"{n} stops within 20 ms, once, without quitting",len(e)==1 and 3000<=e[0]<=3020 and ev[-1][0]>=9000)
ev,o=run("200:1,300:19,3000:5,3001:19,40000:13,40100:19"); ok("a 1 ms key glitch does not stop",decode(ev,18)==WANT[0])
ev,o=run("200:1,60000:19,70000:13,70100:19"); ok("key held down: one message",decode(ev,18)==WANT[0])
ev,o=run("200:1,300:19,5000:13,5100:19",deny=1); ok("TX refused: no carrier, TX OFF",not any(e in("carrier","prepare") for _,e,_ in ev) and "title:TX OFF" in o)
ev,o=run("200:2,300:19,5000:13,5100:19",call=""); ok("no MyCall: nothing sent for key 2",not any(e=="carrier" for _,e,_ in ev))
ev,o=run("200:16,2000:19,5000:13,5100:19"); ok("PTT alone never transmits",not any(e=="carrier" for _,e,_ in ev))
ev,o=run("200:0,300:19"); ok("key 0 opens CW FM Edit","handoff CW FM Edit" in o)
ev,o=run("200:11,250:19,400:15,450:19,600:11,650:19,800:14,850:19,1000:13,1100:19"); ok("WPM, F+NR and speaker saved","wpm=19 nr=8 spk=0" in o)
ev,o=run("500:13,600:19",wpm=0); ok("first launch: no crash, defaults on first key","wpm=18 nr=1 spk=1" in o)
ev,o=run("200:1,300:19,100000:13,100100:19",call="0000000000",wpm=8); c=[t for t,e,v in ev if e in("carrier","end")]; ok("60 s limit",59900<=c[1]-c[0]<=60100)
print("ALL PASS")

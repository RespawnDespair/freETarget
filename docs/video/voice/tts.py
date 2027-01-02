# python3 tts.py <voice> <scene> ...        speaks the script; keeps the untouched take as sNN.raw.*
# python3 tts.py <voice> pauses <scene> ... only redoes the pauses, without using credits
# SCRIPT=teaser-script.md SET=-teaser TEMPO=1.17: another script, into audio/<voice>-teaser/
# audio/s01 and s03 (George, first proof) are only a timing reference; every voice gets audio/<voice>/
import sys,os,re,json,base64,subprocess,array,math
from el import call
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+"/"; who=sys.argv[1].lower(); args=sys.argv[2:]
only=args[0]=="pauses"; args=args[1:] if only else args
STRETCH=1/float(os.environ.get("TEMPO","1.1")); SENTENCE=.12; PARAGRAPH=.45      # extra silence in seconds; the v4 model has no speed setting
LONGER={5:{"shot.":1.5}} if os.environ.get("SET") else {3:{"hundredth.":2.2}}      # scene: word after which the picture needs more time
DIR=ROOT+"audio/"+who+os.environ.get("SET","")+"/"; os.makedirs(DIR,exist_ok=True)
if not only: VOICE=next(v["voice_id"] for v in call("/v1/voices")["voices"] if v["name"].lower().split(" ")[0]==who)
s=open(ROOT+os.environ.get("SCRIPT","explainer-script.md")).read()
sc={int(m[1]):m[2] for m in re.finditer(r"### (\d+)\. .*?\n(.*?)(?=\n### |\n## |\Z)",s,re.S)}
def paragraphs(n):
    out=[]
    for l in sc[n].split("\n"):
        if l.startswith("> "): out.append(l[2:])
    return out
def speak(n):
    text="\n\n".join(paragraphs(n))
    r=call(f"/v1/text-to-speech/{VOICE}/with-timestamps?output_format=mp3_44100_128",{"text":text,"model_id":"eleven_v4","seed":7,
      "voice_settings":{"stability":0.5,"similarity_boost":0.75,"use_speaker_boost":True}})
    if "HTTP" in r: raise SystemExit(f"{n} {r}")
    open(DIR+f"s{n:02d}.raw.mp3","wb").write(base64.b64decode(r["audio_base64"]))
    a=r["alignment"]; words=[];w="";t0=0
    for c,b,e in zip(a["characters"],a["character_start_times_seconds"],a["character_end_times_seconds"]):
        if c.isspace():
            if w: words.append([w,round(t0,3),round(e0,3)]); w=""
        else:
            if not w: t0=b
            w+=c; e0=e
    if w: words.append([w,round(t0,3),round(e0,3)])
    json.dump({"scene":n,"text":text,"end":a["character_end_times_seconds"][-1],"words":words},open(DIR+f"s{n:02d}.raw.json","w"))
def quiet(raw):      # real pauses in the recording (seconds); the word times of the v4 model are up to .3 s off
    a=array.array("h",raw); E=[10*math.log10(sum(x*x for x in a[i:i+240:3])/80+1) for i in range(0,len(a)-239,240)]; top=sorted(E)[int(len(E)*.9)]; out=[]; s=None
    for i,e in enumerate(E+[99]):
        if e<top-28: s=i if s is None else s
        elif s is not None:
            if i-s>=8: out.append((s*.005,i*.005))
            s=None
    return out
def quietest(raw,b,e):      # middle of the quietest 30 ms
    a=array.array("h",raw[int(b*48000)*2:int(e*48000)*2]); w=1440; k=min(range(0,max(1,len(a)-w),240),key=lambda k:sum(x*x for x in a[k:k+w:3])); return b+(k+min(w,len(a))/2)/48000
def soft(part,first,last,f=576):      # 12 ms fades, so the added silence does not click
    a=array.array("h",part)
    for i in range(min(f,len(a))):
        if not first: a[i]=int(a[i]*i/f)
        if not last: a[-1-i]=int(a[-1-i]*i/f)
    return a.tobytes()
def pauses(n):
    r=json.load(open(DIR+f"s{n:02d}.raw.json")); r["end"]*=STRETCH; W=[[w,a*STRETCH,b*STRETCH] for w,a,b in r["words"]]; ends=set(); k=0
    for p in r["text"].split("\n\n"): k+=len(p.split()); ends.add(k-1)
    cuts=[]; shift=0; out=[]
    raw=subprocess.run(["ffmpeg","-v","error","-i",DIR+f"s{n:02d}.raw.mp3","-af",f"atempo={1/STRETCH}","-ac","1","-ar","48000","-f","s16le","-"],capture_output=True,check=True).stdout; Q=quiet(raw)
    for i in range(len(W)-1):       # cut in the middle of the longest real pause around the end of the sentence
        if not re.search(r"[.?!]$",W[i][0]): continue
        c=(W[i][2]+W[i+1][1])/2; near=[q for q in Q if q[1]>c-.45 and q[0]<c+.3]
        if not near: print(f"  {n}: no pause after {W[i][0]} at {c:.2f}"); continue
        q=max(near,key=lambda q:q[1]-q[0]); W[i][2]=max(W[i][1]+.05,q[0]); W[i+1][1]=min(q[1],W[i+1][2]-.02); W[i].append(quietest(raw,*q))
        if q[1]-q[0]<.12: print(f"  {n}: short pause {q[1]-q[0]:.2f} after {W[i][0]} {W[i+1][0]} at {q[0]:.2f}, cut was {c:.2f}")
    for i,(w,a,b,*cut) in enumerate(W):
        out.append([w,round(a+shift,3),round(b+shift,3)])
        if cut: d=PARAGRAPH if i in ends else SENTENCE; d=LONGER.get(n,{}).get(w,d); cuts.append((cut[0],d)); shift+=d
    pcm=b"";at=0
    for t,d in cuts: j=int(t*48000)*2; pcm+=soft(raw[at:j],at==0,False)+bytes(int(d*48000)*2); at=j
    pcm+=soft(raw[at:],at==0,True)
    subprocess.run(["ffmpeg","-v","error","-y","-f","s16le","-ar","48000","-ac","1","-i","-","-b:a","192k",DIR+f"s{n:02d}.mp3"],input=pcm,check=True)
    json.dump({"scene":n,"end":round(r["end"]+shift,3),"words":out},open(DIR+f"s{n:02d}.json","w"))
    print(n,len(r["text"]),"chars",round(r["end"],1),"->",round(r["end"]+shift,1),"s",flush=True)
for n in map(int,args):
    if not only: speak(n)
    pauses(n)

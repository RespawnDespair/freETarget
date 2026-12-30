# python3 check_cuts.py <voice> <scene> ...   listens to the joints: is each added pause between the right two words, with no loose bit of sound?
import sys,re,json,subprocess,array,math
from concurrent.futures import ThreadPoolExecutor
from el import key
K='header = "xi-api-key: '+key()+'"'; nm=lambda w:re.sub(r"[^a-z0-9]","",w.lower())
def one(n):
    f=f"../audio/{sys.argv[1]}/s{int(n):02d}"; W=json.load(open(f+".json"))["words"]; say=[]
    a=array.array("h",subprocess.run(["ffmpeg","-v","error","-i",f+".mp3","-ac","1","-ar","16000","-f","s16le","-"],capture_output=True,check=True).stdout)
    E=[10*math.log10(sum(x*x for x in a[i:i+80])/80+1) for i in range(0,len(a)-79,80)]; top=sorted(E)[int(len(E)*.85)]
    # stretches of sound between pauses; anything short is suspicious
    run=[]; s=None
    for i,e in enumerate(E+[0]):
        if e>=top-28: s=i if s is None else s; q=0
        elif s is not None:
            q+=1
            if q>=16: run.append((s*.005,(i-q+1)*.005)); s=None
    short=[(round(x,2),round(y-x,2)) for x,y in run if y-x<.2]
    r=json.loads(subprocess.run(["curl","-s","-m","100","-K","-","https://api.elevenlabs.io/v1/speech-to-text","-F","model_id=scribe_v1","-F","language_code=eng","-F","timestamps_granularity=word","-F",f"file=@{f}.mp3"],input=K,capture_output=True,text=True).stdout)
    H=[(w["text"],w["start"],w["end"]) for w in r["words"] if w["type"]=="word"]; ok=0
    for i in range(len(W)-1):
        if not re.search(r"[.?!]$",W[i][0]): continue
        mid=(W[i][2]+W[i+1][1])/2; b=[h for h in H if (h[1]+h[2])/2<mid]; c=[h for h in H if (h[1]+h[2])/2>=mid]; b,c=(b or [("",0,0)])[-1],(c or [("",0,0)])[0]
        lv=max(E[int(W[i][2]/.005)+3:int(W[i+1][1]/.005)-3] or [0])-top
        if nm(b[0])==nm(W[i][0]) and nm(c[0])==nm(W[i+1][0]) and lv<-20: ok+=1
        else: say.append(f"{W[i][0]}|{W[i+1][0]} at {mid:.2f}: heard {b[0]}|{c[0]}, level {lv:.0f} dB")
    return n,ok,say,short
with ThreadPoolExecutor(3) as p:
    for n,ok,say,short in p.map(one,sys.argv[2:]): print(n,"good",ok,say,"short sounds",short,flush=True)

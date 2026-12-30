# python3 listen.py <voice> <scene> ...   has the recording typed out again and shows where it differs from the script
import sys,re,json,subprocess,difflib
from concurrent.futures import ThreadPoolExecutor
from el import key
K='header = "xi-api-key: '+key()+'"'
norm=lambda s:re.sub(r"[^a-z0-9 ]","",s.lower().replace("-"," ")).split()
def one(n):
    d=f"../audio/{sys.argv[1]}/s{int(n):02d}"
    r=json.loads(subprocess.run(["curl","-s","-m","100","-K","-","https://api.elevenlabs.io/v1/speech-to-text","-F","model_id=scribe_v1","-F","language_code=eng","-F",f"file=@{d}.mp3"],input=K,capture_output=True,text=True).stdout)
    a=norm(" ".join(w[0] for w in json.load(open(d+".json"))["words"])); b=norm(r.get("text",str(r)))
    return n,[(" ".join(a[i:j])," ".join(b[k:l])) for t,i,j,k,l in difflib.SequenceMatcher(None,a,b,False).get_opcodes() if t!="equal"]
with ThreadPoolExecutor(3) as p:
    for n,d in p.map(one,sys.argv[2:]): print(n,d)

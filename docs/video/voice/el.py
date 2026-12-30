import subprocess,json,urllib.request,urllib.error
def key():
    return subprocess.run(["security","find-generic-password","-s","elevenlabs-api-key","-w"],capture_output=True,text=True,check=True).stdout.strip()
def call(path,body=None,raw=False):
    r=urllib.request.Request("https://api.elevenlabs.io"+path,data=json.dumps(body).encode() if body is not None else None,
        headers={"xi-api-key":key(),"Content-Type":"application/json"})
    try:
        d=urllib.request.urlopen(r,timeout=180).read()
        return d if raw else json.loads(d)
    except urllib.error.HTTPError as e:
        return {"HTTP":e.code,"body":e.read().decode()[:400]}

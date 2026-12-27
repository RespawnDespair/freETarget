"""Simulatie van de minimalist-methode, en de echte schoten van 27 december 2026 erdoor.

    python3 report.py <pad naar workshop-designs>/projects/e-target/proof/shots/20261227_series2.jsonl
"""
import json
import math
import random
import statistics as st
import sys

from minimal import compute_hit, first_edges, simulate, speed

R=random.Random(3); holes=[(R.uniform(-35,35),R.uniform(-35,35)) for _ in range(60)]
print("SIMULATIE: mediane fout in mm (en % gemist); kolommen = geluid / drempel")
rat=(1.2,1.5,2,3,5,10,20)
for sp in (0,1.5,3):
    for rise in (.1,.3,.8):
        row=[]
        for q in rat:
            e=[]; miss=0
            for i,h in enumerate(holes):
                p=simulate(h,q,rise,sp,i)
                if p is None: miss+=1
                else: e.append(math.dist(p,h))
            row.append(f"{st.median(e):5.1f}({100*miss//60:2d})" if e else "    -(100)")
        print(f" verschil mics {sp} dB, aanzwellen {rise} ms: "+" ".join(row))
print("   ",rat)
H={2:[(-25,9),(-26.4,-18.3),(-11.5,8),(-11,-4),(-5.3,-21.3)],3:[(-13.8,-14.8),(-11.6,16),(-17.6,-2.6),(-15,5.6),(1.9,4.5),(1.7,-7.5)]}
c=speed(8); f=sys.argv[1]
S=[];cnt={}
for l in open(f):
    e=json.loads(l)
    if e["kind"]!="shot" or e["card"]<2 or len(e["changes"])<600: continue
    k=cnt[e["card"]]=cnt.get(e["card"],0)+1; S.append((e,H[e["card"]][k-1]))
print("\nECHTE SCHOTEN van kaart 1 en 2 (",len(S),") door Stoeckli's methode; minimale pulsbreedte = nagebootste hogere drempel")
for rising in (True,False):
    for w in (0,40,60,80,100,120,150,200):
        o=[]
        for e,h in S:
            t=first_edges(e["changes"],e["before"],"ENSW",rising,0,w)
            o.append((round(min(t.values())/1000,1) if t else None, round(math.dist(compute_hit(t,c),h)) if len(t)==4 else None))
        er=[b for _,b in o if b is not None]
        print("stijgend" if rising else "dalend  ",f"breedte>={w:3d}","compleet",len(er),"mediaan fout",st.median(er) if er else "-","mm |",o)

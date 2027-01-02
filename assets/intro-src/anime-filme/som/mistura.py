# The sound of the Anime intro (6 s, 48 kHz stereo). Use: python3 -I mistura.py shout.raw current.raw OUTPUT_FOLDER -> grito.raw, grito-energia.raw (s16le)
import sys,array,math,random
R=48000; N=int(6.0*R); IMP=2.95; CUT=2.2 # the flash; where the shout's own sound starts, so that its loudest part is on the flash
rd=lambda p:array.array("h",open(p,"rb").read())
g,c=rd(sys.argv[1]),rd(sys.argv[2]); random.seed(7)
cl=lambda v:0. if v<0 else 1. if v>1 else v
sm=lambda a,b,t:(lambda x:x*x*(3-2*x))(cl((t-a)/(b-a)))
sh=[[0.]*N,[0.]*N]; en=[[0.]*N,[0.]*N]; lp=[0.,0.]; l2=[0.,0.]; ph=pb=0.
for i in range(N):
    t=i/R; e=sm(0,.5,t)*(.34+.66*sm(.4,IMP,t))*(1-sm(5.1,5.97,t))
    up=cl(t/IMP)**2.2 if t<IMP else 0; k=t-IMP; dn=math.exp(-k*2.6) if k>=0 else 0
    # energy: wind that rises and opens, a low hum under it, then a deep boom that falls away
    f=.012+.16*up+(.22*math.exp(-k*3.5) if k>=0 else 0)
    ph+=2*math.pi*(48+70*up)/R; pb+=2*math.pi*(34+62*(math.exp(-k*7) if k>=0 else 0))/R
    hum=.10*up*math.sin(ph)*(1+.5*math.sin(2*math.pi*13*t)); boom=.62*dn*min(1,k*400)*math.sin(pb) if k>=0 else 0
    tail=1-sm(5.1,5.97,t)
    for h in (0,1):
        j=2*(i+int(CUT*R))+h; s=(g[j]/32768 if j<len(g) else 0)*e; j=2*i+h; s+=(c[j]/32768 if j<len(c) else 0)*.6
        sh[h][i]=s
        lp[h]+=f*(random.uniform(-1,1)-lp[h]); l2[h]+=f*(lp[h]-l2[h])
        en[h][i]=(l2[h]*(1.5*up+1.1*dn)+hum+boom)*tail
for name,a,b in (("grito",1.,0.),("grito-energia",.86,.62)):
    m=[[a*x+b*y for x,y in zip(sh[h],en[h])] for h in (0,1)]; p=max(max(map(abs,x)) for x in m); q=.80/p
    o=array.array("h",(int(32767*q*m[h][i]) for i in range(N) for h in (0,1))); open(f"{sys.argv[3]}/{name}.raw","wb").write(o.tobytes()); print(name,"ganho %.2f"%q)

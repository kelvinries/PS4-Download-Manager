/* The Anime theme's scene, made by assets/intro-src/maquetes-tv/anime-novo/gera-app.py. */
const CENA_LARGURA=window.LARGURA||1440;const CENA=(()=>{// four scenes for the theme that may replace Vidro: every one is drawn for a progress p (0..1) and a time t (s)
const W=1920,H=1080,rng=s=>()=>{s|=0;s=s+0x6D2B79F5|0;let t=Math.imul(s^s>>>15,1|s);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296};
const cv=(w=W,h=H)=>{const c=document.createElement("canvas");c.width=w;c.height=h;return c};
const hash=(x,y)=>{let n=Math.imul(x,374761393)+Math.imul(y,668265263)|0;n=Math.imul(n^n>>>13,1274126177);return((n^n>>>16)>>>0)/4294967296};
const noise=(x,y)=>{const i=Math.floor(x),j=Math.floor(y);let f=x-i,g=y-j;f=f*f*f*(f*(f*6-15)+10);g=g*g*g*(g*(g*6-15)+10);const a=hash(i,j),b=hash(i+1,j),c=hash(i,j+1),d=hash(i+1,j+1);return a+(b-a)*f+(c-a)*g+(a-b-c+d)*f*g};
const fbm=(x,y,o)=>{let s=0,a=.5;for(let i=0;i<o;i++){s+=a*noise(x,y);x=x*2.03+17.1;y=y*2.03+9.7;a*=.5}return s};
const grad=(g,y0,y1,st)=>{const l=g.createLinearGradient(0,y0,0,y1);st.forEach(s=>l.addColorStop(s[0],s[1]));return l};
const mix=(a,b,k)=>a.map((v,i)=>v+(b[i]-v)*k), rgb=c=>`rgb(${c.map(v=>v|0)})`;
const glow=(()=>{const m={};return(col)=>{if(m[col])return m[col];const c=cv(128,128),g=c.getContext("2d"),r=g.createRadialGradient(64,64,0,64,64,64);r.addColorStop(0,`rgba(${col},1)`);r.addColorStop(.12,`rgba(${col},.75)`);r.addColorStop(.35,`rgba(${col},.2)`);r.addColorStop(1,`rgba(${col},0)`);g.fillStyle=r;g.fillRect(0,0,128,128);return m[col]=c}})();
const dot=(g,x,y,r,col,a)=>{g.globalAlpha=a;g.drawImage(glow(col),x-r,y-r,2*r,2*r);g.globalAlpha=1};
const OTHER=[.42,1,.37,.28];

/* ---- 1. the city: every download is a building, its windows light up from the ground */
function cidade(){
  const G=806,base=cv(),b=base.getContext("2d"),R=rng(7),work=cv(),w=work.getContext("2d");
  b.fillStyle=grad(b,0,G,[[0,"#040a12"],[.45,"#0a2029"],[.8,"#15434a"],[1,"#2b6a68"]]);b.fillRect(0,0,W,H);
  const im=cv(480,202),ig=im.getContext("2d"),d=ig.createImageData(480,202);
  for(let y=0;y<202;y++)for(let x=0;x<480;x++){const v=Math.max(0,fbm(x/90,y/38,5)-.42)*2.2,i=(y*480+x)*4;d.data[i]=90;d.data[i+1]=165;d.data[i+2]=165;d.data[i+3]=v*110*(y/202)}
  ig.putImageData(d,0,0);b.drawImage(im,0,0,W,G);
  for(let l=0;l<4;l++){const c=mix([38,92,94],[7,20,27],l/3);let x=-20;while(x<W){const bw=44+R()*(70+l*14),bh=(150+R()*R()*330)*(1-l*.1)+(x>900?40:0);b.fillStyle=grad(b,G-bh,G,[[0,rgb(c)],[1,rgb(mix(c,[43,106,104],.45-l*.1))]]);b.fillRect(x,G-bh,bw,bh);
      if(R()<.35)b.fillRect(x+bw*.3,G-bh-16-R()*26,bw*.4,46);if(R()<.3)b.fillRect(x+bw/2-1.5,G-bh-60,3,62);
      for(let yy=G-bh+14;yy<G-12;yy+=13)for(let xx=x+7;xx<x+bw-8;xx+=11)if(R()<.05+l*.018){b.fillStyle=`rgba(${R()<.75?"255,205,130":"150,225,220"},${.16+l*.12})`;b.fillRect(xx,yy,4.5,6)}
      x+=bw+R()*8}
    b.fillStyle=`rgba(50,120,118,${.13-l*.025})`;b.fillRect(0,0,W,G)}
  const T=[{x:1150,w:286,h:640,c:13,main:1},{x:846,w:150,h:292,c:7},{x:1010,w:128,h:372,c:6},{x:1452,w:146,h:430,c:7},{x:1612,w:166,h:300,c:8}];
  T.forEach((o,k)=>{const q=rng(40+k);o.cw=(o.w-26)/o.c;o.rh=o.main?17.2:17;o.r=Math.floor((o.h-34)/o.rh);o.win=[];for(let r=0;r<o.r;r++)for(let c=0;c<o.c;c++)o.win.push([c,r,(r+q()*3.4-1.2)/(o.r+1.2),q(),q()]);
    const y=G-o.h;b.fillStyle=grad(b,y,G,[[0,"#0c1f29"],[1,"#071219"]]);
    if(o.main){b.beginPath();b.moveTo(o.x,G);b.lineTo(o.x,y+46);b.lineTo(o.x+44,y);b.lineTo(o.x+o.w-44,y);b.lineTo(o.x+o.w,y+46);b.lineTo(o.x+o.w,G);b.fill();b.fillRect(o.x+96,y-34,o.w-192,40);b.fillRect(o.x+o.w/2-2.5,y-112,5,90)}
    else{b.fillRect(o.x,y,o.w,o.h);b.fillRect(o.x+o.w*.25,y-18,o.w*.5,20)}
    b.fillStyle="rgba(130,220,215,.28)";b.fillRect(o.x+(o.main?44:0),y,o.w-(o.main?88:0),1.5);b.fillStyle="rgba(130,220,215,.10)";b.fillRect(o.x,y+(o.main?46:0),1.5,o.h)});
  const rain=Array.from({length:230},(_,i)=>{const q=rng(900+i);return[q()*W*1.1,q()*H,16+q()*30,900+q()*700,.05+q()*.13]});
  return(g,p,t)=>{w.globalCompositeOperation="source-over";w.drawImage(base,0,0);
    T.forEach((o,k)=>{const f=o.main?p:OTHER[k-1],done=f>=1,y0=G-20;
      for(const[c,r,at,a,q]of o.win){const x=o.x+13+c*o.cw,y=y0-(r+1)*o.rh;if(o.main&&y<G-o.h+46&&(c<2||c>o.c-3))continue;const on=at<f;
        if(on){const warm=done?[130,240,200]:mix([255,176,84],[255,232,178],a);w.fillStyle=`rgba(${warm.map(v=>v|0)},${(.62+.38*q)*Math.min(1,(f-at)*14+.25)})`}else w.fillStyle="rgba(120,190,195,.055)";w.fillRect(x+1.6,y+2,o.cw-3.6,o.rh-6)}
      w.globalCompositeOperation="lighter";const fy=y0-f*(o.h-40);if(f>0){w.globalAlpha=o.main?.20:.13;const s=o.w*1.25;w.drawImage(glow(done?"90,230,190":"255,170,80"),o.x+o.w/2-s,(fy+G)/2-(G-fy)*.75,2*s,(G-fy)*1.5);w.globalAlpha=1}w.globalCompositeOperation="source-over"});
    w.textAlign="center";w.font="600 28px Sora";T.forEach((o,k)=>{if(o.main)return;const f=OTHER[k-1];w.fillStyle=f>=1?"#8ff0c8":"#ffe2b8";w.fillText(Math.round(f*100)+"%",o.x+o.w/2,G-o.h-34)});
    dot(w,1293,G-640-112,26,"255,90,80",.35+.5*(Math.sin(t*2.2)>0?1:.2));
    g.drawImage(work,0,0);
    for(let y=0;y<H-G;y+=3){const k=y/(H-G),sx=Math.sin(y*.33+t*1.7)*(1.5+k*9)+Math.sin(y*.11-t)*k*6;g.drawImage(work,0,Math.max(0,G-3-y*2.35),W,3,sx,G+y,W,3.5)}
    g.fillStyle=grad(g,G,H,[[0,"rgba(4,12,17,.30)"],[.22,"rgba(4,12,17,.72)"],[.5,"rgba(4,12,17,.84)"],[1,"rgba(3,9,13,.94)"]]);g.fillRect(0,G,W,H-G);g.fillStyle="rgba(150,230,225,.22)";g.fillRect(0,G,W,1.5);
    g.strokeStyle="#b9ecec";g.lineWidth=1.3;for(const[x,y,l,v,a]of rain){const yy=(y+t*v)%(H+60)-40,xx=(x-t*v*.12)%(W*1.1);g.globalAlpha=a;g.beginPath();g.moveTo(xx<0?xx+W*1.1:xx,yy);g.lineTo((xx<0?xx+W*1.1:xx)-l*.12,yy+l);g.stroke()}g.globalAlpha=1;
    g.fillStyle=(()=>{const l=g.createLinearGradient(0,0,900,0);l.addColorStop(0,"rgba(3,10,16,.72)");l.addColorStop(1,"rgba(3,10,16,0)");return l})();g.fillRect(0,0,900,G)}}

/* ---- 2. the mountain: a real relief; the lamp climbs the trail to the top */
function montanha(){
  const base=cv(),b=base.getContext("2d"),SW=W,HZ=520,F=1500,CH=.52,CY=-3.1,PX=.40;
  const ridge=(x,y)=>{let s=0,a=.5,pr=1;for(let i=0;i<7;i++){let n=1-Math.abs(2*noise(x,y)-1);n*=n;s+=n*a*pr;pr=n;x=x*2.07+5.3;y=y*2.07+1.9;a*=.5}return s};
  const hh=(x,y)=>{const r=Math.hypot((x-PX)*.92,y*1.05),pk=2.0*Math.pow(Math.max(0,1-r/2.0),1.75),r2=Math.hypot(x+1.55,y-1.5),p2=.95*Math.pow(Math.max(0,1-r2/1.7),1.3),r3=Math.hypot(x-2.9,y-1.7),p3=1.1*Math.pow(Math.max(0,1-r3/1.8),1.3);const m=Math.max(pk,p2,p3);return m*.8+ridge(x*1.15+3.1,y*1.15+7.7)*(.13+m*.42)*Math.min(1,.06+r*1.5)};
  b.fillStyle=grad(b,0,720,[[0,"#101a38"],[.4,"#33436f"],[.72,"#8a83a8"],[1,"#eab9a8"]]);b.fillRect(0,0,W,H);
  const q=rng(5);for(let i=0;i<260;i++){b.fillStyle=`rgba(255,255,255,${q()*.6*(1-i/400)})`;const s=q()*1.9+.5;b.fillRect(q()*W,q()*330,s,s)}
  const D=b.getImageData(0,0,W,H),dt=D.data,zb=new Float32Array(W*H).fill(99),L=[-.62,.38,.68];
  for(let sx=0;sx<SW;sx++){let top=H;const kx=(sx-W/2)/F;for(let z=.9;z<6.4;z*=1.0032){const x=kx*z,y=CY+z,h=hh(x,y),sy=Math.round(HZ-(h-CH)*F/z*.80);if(sy>=top)continue;const e=.006+z*.0012,nx=hh(x-e,y)-hh(x+e,y),ny=hh(x,y-e)-hh(x,y+e),nl=Math.hypot(nx,ny,2*e),nz=2*e/nl,li=Math.max(0,(nx*L[0]-ny*L[1]*-1*0+ny*.1)/nl+nz*L[2]);
      const st=nz+(noise(x*19,y*19)-.5)*.28,sn=Math.min(1,Math.max(0,(st-.30)*5))*Math.min(1,Math.max(0,(h-.12)*6)),lit=Math.min(1,li*1.25);
      let c=mix(mix([22,28,52],[104,96,118],lit),mix([62,80,134],[255,226,214],Math.pow(lit,1.15)),sn);const fog=1-Math.exp(-Math.max(0,z-1.6)*.2-Math.max(0,.30-h)*Math.max(0,z-1.3)*.9);c=mix(c,[150,136,170],Math.min(.86,fog));
      const near=Math.max(0,1-(z-.9)/1.5);c=mix(c,[14,20,42],near*.75);
      for(let yy=Math.max(0,sy);yy<top;yy++){const i=(yy*W+sx)*4;dt[i]=c[0];dt[i+1]=c[1];dt[i+2]=c[2];zb[yy*W+sx]=z}top=Math.max(0,sy)}}
  b.putImageData(D,0,0);
  const tr=[];for(let i=0;i<=900;i++){const k=i/900,y=-1.42*Math.pow(1-k,1.05),A=.40*Math.pow(1-k,.8)+.012,x=PX+A*Math.sin(k*Math.PI*6.5+.5)*(k>.985?(1-k)/.015:1),z=y-CY,sx=W/2+x/z*F,sy=HZ-(hh(x,y)+.004-CH)*F/z*.80,X=Math.round(sx),Y=Math.round(sy);tr.push([sx,sy,Y>1&&Y<H&&X>0&&X<W&&zb[(Y-2)*W+X]<z-.06?0:1])}
  const flakes=Array.from({length:130},(_,i)=>{const r=rng(300+i);return[r()*W,r()*H,1+r()*2.3,18+r()*40,r()*6,.2+r()*.6]});
  return(g,p,t)=>{g.drawImage(base,0,0);const n=Math.round(p*900);
    g.fillStyle="rgba(255,255,255,.75)";for(let i=n+8;i<=900;i+=8)if(tr[i][2]){g.beginPath();g.arc(tr[i][0],tr[i][1],1.9,0,7);g.fill()}
    g.globalCompositeOperation="lighter";for(let i=0;i<=n;i+=6)if(tr[i][2])dot(g,tr[i][0],tr[i][1],17,"255,150,60",.42);g.globalCompositeOperation="source-over";
    g.lineCap=g.lineJoin="round";g.strokeStyle="#ffd79a";g.lineWidth=4.5;g.beginPath();let up=1;for(let i=0;i<=n;i++){if(!tr[i][2]){up=1;continue}up?g.moveTo(tr[i][0],tr[i][1]):g.lineTo(tr[i][0],tr[i][1]);up=0}g.stroke();
    const e=tr[n];g.globalCompositeOperation="lighter";dot(g,e[0],e[1],120+6*Math.sin(t*3),"255,170,90",.75);dot(g,e[0],e[1],34,"255,245,220",1);g.globalCompositeOperation="source-over";
    for(const[x,y,s,v,f,a]of flakes){g.fillStyle=`rgba(255,255,255,${a})`;g.beginPath();g.arc((x+Math.sin(t*.6+f)*26+t*14)%W,(y+t*v)%H,s,0,7);g.fill()}
    g.fillStyle=grad(g,780,H,[[0,"rgba(12,18,40,0)"],[.55,"rgba(12,18,40,.66)"],[1,"rgba(10,15,34,.92)"]]);g.fillRect(0,780,W,300);
    const l=g.createLinearGradient(0,0,860,0);l.addColorStop(0,"rgba(13,20,46,.66)");l.addColorStop(1,"rgba(13,20,46,0)");g.fillStyle=l;g.fillRect(0,0,860,H)}}

/* ---- 3. the forest: dark at first; fireflies come and the clearing lights up */
function floresta(){
  const R=rng(21),CX=1180,CYY=560,layers=[];
  const tree=(g,x,y,h,s)=>{const r=rng(s),w=h*.21;g.beginPath();g.moveTo(x-h*.012,y+30);const n=Math.round(h/(13+h*.008)),L=[],Q=[];for(let i=0;i<n;i++){const k=i/n,ww=w*Math.pow(1-k,.85)*(.72+r()*.5)*(k<.1?.35:1),yy=y-h*.05-k*h*.93;L.push([x-ww,yy+ww*.42],[x-ww*.62,yy+ww*.10]);const w2=ww*(.8+r()*.35);Q.push([x+w2,yy+w2*.42],[x+w2*.62,yy+w2*.10])}g.lineTo(x-h*.012,y-h*.05);L.forEach(a=>g.lineTo(a[0],a[1]));g.lineTo(x,y-h);for(let i=Q.length-2;i>=0;i-=2){g.lineTo(Q[i+1][0],Q[i+1][1]);g.lineTo(Q[i][0],Q[i][1])}g.lineTo(x+h*.012,y-h*.05);g.lineTo(x+h*.012,y+30);g.fill()};
  for(let l=0;l<6;l++){const c=cv(),g=c.getContext("2d"),k=l/5,col=mix([62,138,112],[3,13,13],Math.pow(k,.62)),gy=690+l*62;g.fillStyle=rgb(col);
    const hole=l<3?70+l*70:330+l*62;let x=-60;while(x<W+60){const h=(330+R()*190)*(1+k*1.05);if(Math.abs(x-CX)>hole*(.8+R()*.5))tree(g,x,gy+12+R()*14,h,(R()*1e9)|0);x+=(34+R()*46)*(1+k*1.5)}
    g.beginPath();g.moveTo(0,H);for(let X=0;X<=W;X+=6)g.lineTo(X,gy+fbm(X/190+l*9,l,4)*46-18-Math.max(0,Math.abs(X-CX)-260)*.03+(hash(X,l)*(4+l*3)));g.lineTo(W,H);g.fill();
    layers.push(c)}
  const fl=Array.from({length:190},(_,i)=>{const q=rng(77+i),a=q()*6.283,r=Math.pow(q(),.6);return{x:CX+Math.cos(a)*r*640,y:620+Math.sin(a)*r*300,f:q()*6,s:.3+q()*.7,z:q(),o:i/190}});
  return(g,p,t)=>{const k=.16+.84*p;g.fillStyle=grad(g,0,800,[[0,"#04120f"],[.5,"#0c3129"],[1,"#1d5a49"]]);g.fillRect(0,0,W,H);
    g.globalCompositeOperation="lighter";g.globalAlpha=.62*k;const r=620+420*k;g.drawImage(glow("150,235,160"),CX-r,CYY-r*.9,2*r,1.8*r);g.globalAlpha=.20*k;g.drawImage(glow("240,255,190"),CX-r*.5,CYY-r*.55,r,r*1.1);g.globalAlpha=1;g.globalCompositeOperation="source-over";
    layers.forEach((c,l)=>{g.globalAlpha=1;g.drawImage(c,0,0);if(l<5){g.globalCompositeOperation="lighter";g.globalAlpha=(.19-l*.033)*k;const s=900-l*40;g.drawImage(glow("150,240,170"),CX-s+Math.sin(t*.12+l)*40,620+l*40-s*.42,2*s,s*.84);g.globalAlpha=1;g.globalCompositeOperation="source-over"}
      g.globalCompositeOperation="lighter";for(const f of fl)if(Math.floor(f.z*4)+2===l&&f.o<p){const x=f.x+Math.sin(t*.5*f.s+f.f)*38,y=f.y+Math.cos(t*.37*f.s+f.f*2)*24,a=(.55+.45*Math.sin(t*1.7*f.s+f.f*3))*Math.min(1,(p-f.o)*12),s=8+f.z*20;dot(g,x,y,s*1.5,"215,255,120",.75*a);dot(g,x,y,s*.42,"255,255,225",a)}g.globalCompositeOperation="source-over"});
    const l=g.createLinearGradient(0,0,820,0);l.addColorStop(0,"rgba(2,12,10,.78)");l.addColorStop(1,"rgba(2,12,10,0)");g.fillStyle=l;g.fillRect(0,0,820,H);g.fillStyle=grad(g,860,H,[[0,"rgba(2,10,9,0)"],[1,"rgba(2,10,9,.85)"]]);g.fillRect(0,860,W,220)}}

/* ---- 4. the constellation: the stars join, one by one, into a controller; the others are small ones */
function constelacao(){
  const base=cv(),b=base.getContext("2d"),q=rng(11),sm=cv(640,360),s=sm.getContext("2d"),d=s.createImageData(640,360);
  for(let y=0;y<360;y++)for(let x=0;x<640;x++){const u=x/640*3.55,v=y/360*2,dd=(v-1.75+u*.46+(fbm(u*1.4,v*1.4,4)-.5)*.5)/.52,band=Math.exp(-dd*dd),n=fbm(u*2.6+4,v*2.6,6),du=Math.max(0,fbm(u*3.4+30,v*3.4+9,6)-.44)*3.2*Math.exp(-dd*dd*2.4),e=band*Math.max(0,n*1.9-.35)*(1-Math.min(.9,du)),i=(y*640+x)*4,c=mix(mix([5,6,18],[22,16,44],v/2),mix([116,84,190],[255,176,196],Math.min(1,Math.max(0,n*2.6-1))),Math.min(1,e*.72));d.data[i]=c[0];d.data[i+1]=c[1];d.data[i+2]=c[2];d.data[i+3]=255}
  s.putImageData(d,0,0);b.imageSmoothingQuality="high";b.drawImage(sm,0,0,W,H);
  for(let i=0;i<2600;i++){const x=q()*W,y=q()*H,m=Math.pow(q(),7);b.fillStyle=`rgba(${q()<.3?"255,214,190":"214,224,255"},${.14+q()*.5+m*.3})`;const r=.5+m*1.9;b.beginPath();b.arc(x,y,r,0,7);b.fill()}
  [[72,"#0b0a1c",790],[46,"#04040c",880]].forEach(([a,c,y],l)=>{b.fillStyle=c;b.beginPath();b.moveTo(0,H);for(let x=0;x<=W;x+=4)b.lineTo(x,y+(fbm(x/330+l*7,l+3,6)-.5)*a*4);b.lineTo(W,H);b.fill()});
  const O=[[-118,-92],[-62,-112],[0,-104],[62,-112],[118,-92],[170,-112],[226,-100],[262,-46],[288,30],[300,110],[278,162],[232,166],[192,122],[146,66],[74,52],[0,56]],m=[...O];for(let i=14;i>=5;i--)m.push([-O[i][0],O[i][1]]);m.push([-118,-92]);
  const S=1.42,X=1196,Y=428,tf=a=>a.map(([x,y])=>[X+x*S,Y+y*S]),paths=[tf(m),tf([[-172,-62],[-172,-10]]),tf([[-198,-36],[-146,-36]]),tf([[172,-70],[204,-36],[172,-2],[140,-36],[172,-70]]),tf(Array.from({length:7},(_,i)=>[-82+Math.cos(i*1.0472)*30,16+Math.sin(i*1.0472)*30])),tf(Array.from({length:7},(_,i)=>[82+Math.cos(i*1.0472)*30,16+Math.sin(i*1.0472)*30]))];
  const star5=Array.from({length:11},(_,i)=>[Math.sin(i*.6283)*(i%2?19:44),-Math.cos(i*.6283)*(i%2?19:44)]),SH=[[[0,-46],[12,-30],[12,18],[28,18],[28,28],[7,28],[7,46],[-7,46],[-7,28],[-28,28],[-28,18],[-12,18],[-12,-30],[0,-46]],[[-46,28],[-50,-26],[-22,0],[0,-40],[22,0],[50,-26],[46,28],[-46,28]],[[0,42],[-42,0],[-40,-26],[-20,-36],[0,-18],[20,-36],[40,-26],[42,0],[0,42]],star5];
  const len=ps=>ps.reduce((a,l)=>a+l.slice(1).reduce((c,v,i)=>c+Math.hypot(v[0]-l[i][0],v[1]-l[i][1]),0),0);
  const fig=(g,ps,f,col,z,t)=>{let left=len(ps)*f,tip=null;g.lineCap="round";ps.forEach(l=>{for(let i=1;i<l.length;i++){const[a,c]=[l[i-1],l[i]],L=Math.hypot(c[0]-a[0],c[1]-a[1]),k=Math.max(0,Math.min(1,left/L));
      g.strokeStyle="rgba(200,205,255,.13)";g.lineWidth=1.5;g.beginPath();g.moveTo(...a);g.lineTo(...c);g.stroke();
      if(k>0){const e=[a[0]+(c[0]-a[0])*k,a[1]+(c[1]-a[1])*k];g.strokeStyle=`rgba(${col},.22)`;g.lineWidth=11*z;g.beginPath();g.moveTo(...a);g.lineTo(...e);g.stroke();g.strokeStyle=`rgba(${col},.95)`;g.lineWidth=2.6*z+.5;g.beginPath();g.moveTo(...a);g.lineTo(...e);g.stroke();if(k<1)tip=e}
      const on=left>-1;left-=L;const tw=.8+.2*Math.sin(t*2+i*1.9);g.globalCompositeOperation="lighter";dot(g,a[0],a[1],(on?27:12)*z*tw,on?col:"190,200,255",on?1:.6);dot(g,a[0],a[1],(on?8:5)*z,"255,255,255",on?1:.7);if(i===l.length-1&&(c[0]!==l[0][0]||c[1]!==l[0][1])){const o2=left>-1;dot(g,c[0],c[1],(o2?27:12)*z*tw,o2?col:"190,200,255",o2?1:.6);dot(g,c[0],c[1],(o2?8:5)*z,"255,255,255",o2?1:.7)}g.globalCompositeOperation="source-over"}});
    if(tip){g.globalCompositeOperation="lighter";dot(g,tip[0],tip[1],(56+6*Math.sin(t*4))*z,"255,225,235",.9);g.globalCompositeOperation="source-over"}};
  return(g,p,t)=>{g.drawImage(base,0,0);const l=g.createLinearGradient(0,0,800,0);l.addColorStop(0,"rgba(5,5,16,.6)");l.addColorStop(1,"rgba(5,5,16,0)");g.fillStyle=l;g.fillRect(0,0,800,H);fig(g,paths,p,"255,190,214",1,t);
    SH.forEach((a,i)=>fig(g,[a.map(([x,y])=>[136+i*432+x*.82,886+y*.82])],OTHER[i],OTHER[i]===1?"120,240,196":"255,190,214",.5,t));
    const k=(t%9)/1.1;if(k<1&&t>1){const x=620-k*330,y=110+k*150;g.strokeStyle=`rgba(255,255,255,${.8*(1-k)})`;g.lineWidth=2;g.beginPath();g.moveTo(x,y);g.lineTo(x+110,y-50);g.stroke()}}}
// his picture, untouched: only the auras move and grow. Picture coordinates; on the screen it starts at OX
const OX=323,IW=1597,IH=985,A2=s=>s.trim().split(/\s+/).map(a=>a.split(",").map(Number));
const CORPO={
naruto:"345,474 356,462 353,450 368,455 370,446 380,452 391,443 398,452 410,447 412,456 424,453 424,462 438,464 430,475 437,486 428,492 424,500 424,512 420,520 418,530 428,532 432,542 450,548 458,556 466,575 472,600 474,620 468,626 474,660 476,688 476,710 470,724 456,722 452,706 450,690 446,735 450,760 455,800 460,840 458,858 452,864 450,897 416,897 414,862 402,852 402,800 391,736 386,760 376,820 372,856 358,864 356,897 320,897 320,862 312,852 322,780 326,735 340,686 344,668 338,640 336,625 330,690 326,712 318,722 302,718 300,690 301,640 308,618 304,612 316,575 322,560 345,545 366,536 370,520 366,508 350,510 330,515 300,530 290,554 274,540 296,520 330,508 300,506 290,512 280,494 310,490 350,496 362,496 355,488",
ichigo:"562,455 574,444 565,434 580,434 576,416 592,422 609,403 620,420 634,412 636,426 655,428 650,440 661,446 652,458 656,470 666,472 672,468 690,440 712,408 722,404 728,412 724,420 705,446 692,476 700,500 694,506 688,502 680,520 692,530 704,560 722,610 733,652 728,662 714,668 715,690 708,704 694,700 686,688 684,662 678,640 668,610 664,630 664,650 680,690 700,760 726,850 722,862 690,878 682,884 682,894 690,904 652,908 646,896 648,884 626,882 620,840 615,750 606,840 602,880 580,884 576,896 574,908 538,906 546,894 548,870 520,864 504,852 520,800 538,740 520,772 504,782 492,768 484,732 500,700 512,676 508,662 492,652 490,642 508,600 528,560 540,528 552,520 586,510 592,496 580,492 576,480 582,474 564,470",
goku:"873,216 882,236 894,262 902,246 908,272 926,260 926,292 918,306 954,298 940,326 930,338 949,347 924,360 941,369 920,370 928,377 904,372 900,392 930,401 967,414 993,440 989,452 999,459 1012,484 1020,507 1017,537 1011,559 1002,580 989,609 974,616 958,607 956,585 972,574 976,559 979,537 978,507 954,485 941,502 946,539 935,559 941,572 961,637 978,698 991,750 1008,798 1002,820 990,837 991,885 1000,915 945,917 945,889 926,841 902,824 900,780 897,741 878,656 858,746 852,789 854,820 839,837 828,839 811,893 806,917 750,915 759,885 760,837 758,820 743,798 772,728 778,685 791,641 804,602 817,570 815,559 818,543 805,533 811,502 805,489 797,489 777,511 771,537 780,559 787,572 797,585 793,602 771,612 752,602 748,583 741,563 734,533 734,502 746,472 765,451 758,436 795,410 829,399 852,392 852,374 838,378 842,368 822,369 832,360 808,354 830,344 812,332 793,313 826,320 814,296 808,273 832,290 830,266 838,245 850,264 858,240",
luffy:"1085,503 1098,498 1113,495 1118,486 1100,490 1086,504 1068,532 1090,544 1104,548 1120,540 1110,520 1088,512 1085,503 1032,528 1039,545 1073,567 1097,581 1094,593 1101,607 1094,659 1097,686 1070,731 1082,738 1097,735 1083,769 1079,786 1097,795 1097,826 1101,869 1092,916 1120,919 1120,869 1128,826 1125,795 1142,790 1142,774 1149,738 1154,774 1154,790 1168,795 1170,826 1180,869 1175,919 1209,919 1199,869 1201,826 1201,795 1213,788 1211,769 1199,688 1192,664 1194,621 1211,669 1213,698 1209,717 1220,730 1235,724 1235,698 1228,650 1211,593 1199,562 1166,548 1180,521 1204,510 1175,498 1170,474 1144,466 1126,472 1118,466 1108,462 1082,474 1056,500 1032,528"};
CORPO.escanor="1326,497 1321,490 1329,474 1340,464 1356,459 1372,466 1382,477 1387,492 1382,500 1380,511 1376,514 1380,527 1402,539 1419,548 1435,550 1449,565 1452,584 1465,600 1469,616 1479,621 1480,520 1480,500 1476,497 1479,479 1459,472 1436,442 1460,436 1465,445 1480,445 1480,431 1484,430 1484,421 1481,417 1492,387 1503,419 1500,430 1501,434 1515,431 1541,414 1546,404 1562,432 1568,472 1560,512 1539,549 1527,530 1501,502 1496,502 1494,637 1501,639 1504,652 1500,667 1492,672 1489,910 1474,910 1479,672 1471,664 1454,658 1446,643 1440,637 1421,617 1406,640 1404,660 1409,667 1410,688 1412,705 1425,753 1437,805 1446,824 1446,838 1456,861 1445,883 1447,914 1403,920 1393,883 1377,872 1375,837 1362,763 1354,837 1358,869 1342,883 1337,920 1292,914 1291,883 1275,866 1280,821 1290,779 1300,717 1306,691 1304,671 1309,662 1310,652 1309,640 1297,625 1285,642 1286,657 1285,670 1279,701 1292,711 1294,725 1277,741 1266,730 1261,701 1249,659 1249,645 1255,617 1256,597 1264,577 1267,560 1280,550 1301,546 1340,526 1336,521 1330,507";
const PEDRA=[[339,417,15],[375,424,5],[1131,385,15],[1101,415,10.5],[1162,416,9.5],[108,840,20]];
const CHAO="1597,985 0,985 0,962 50,935 100,908 160,900 230,880 290,884 340,896 450,896 520,895 640,908 740,904 800,915 940,917 1000,912 1100,917 1220,910 1260,905 1330,917 1480,908 1540,912 1597,930";
const ZONA={naruto:["250,905 236,820 246,740 268,660 300,560 340,470 370,420 392,396 412,425 440,470 470,540 486,640 490,760 486,905",["255,170,60","255,232,150"],394,396],
ichigo:["476,905 466,780 474,640 488,500 500,360 528,300 556,240 588,200 606,164 624,176 640,240 668,290 690,340 712,420 728,520 738,660 742,800 736,905",["70,130,255","200,225,255"],612,164],
goku:["722,912 716,760 722,600 716,420 712,290 740,270 776,150 830,190 860,150 886,86 912,140 940,170 974,176 976,260 1012,290 1036,330 1034,430 1046,540 1040,700 1044,912",["255,180,40","255,240,160"],880,86],
luffy:["1036,912 1030,760 1036,640 1044,570 1064,540 1100,560 1160,600 1190,520 1228,480 1236,560 1252,640 1262,780 1260,912",["255,60,40","255,170,120"],1148,480]};
function arte(){const im=window.ARTE,cl=cv(IW,IH),c=cl.getContext("2d");c.drawImage(im,0,0);
  /* the letters and the code that came inside the picture go away: sky from beside them, with a soft edge */
  const tapa=(x,y,w,h,sx,sy,fl)=>{const t=cv(w+60,h+60),g=t.getContext("2d");if(fl){g.translate(w+60,0);g.scale(-1,1)}g.drawImage(im,sx-30,sy-30,w+60,h+60,0,0,w+60,h+60);g.setTransform(1,0,0,1,0,0);g.globalCompositeOperation="destination-in";g.filter="blur(9px)";g.fillRect(16,16,w+28,h+28);c.drawImage(t,x-30,y-30)};
  tapa(14,460,156,52,20,372);tapa(1310,204,275,84,1050,112,1);tapa(1382,6,204,198,1120,34,1);
  const poly=(g,s)=>{g.beginPath();A2(s).forEach(([x,y],i)=>i?g.lineTo(x,y):g.moveTo(x,y));g.closePath()};
  /* asleep: the same picture, the auras' places in the sky's colours, keeping their faint drawing */
  const d=c.getImageData(0,0,IW,IH),D=d.data,sky=[];for(let y=0;y<IH;y++){const s=[0,0,0];let n=0;for(let yy=Math.max(0,y-26);yy<=Math.min(IH-1,y+26);yy+=4)for(let x=172;x<262;x+=5){const i=(Math.min(yy,870)*IW+x)*4;s[0]+=D[i];s[1]+=D[i+1];s[2]+=D[i+2];n++}sky.push(s.map(v=>v/n))}
  const q=cv(IW,IH),qg=q.getContext("2d"),e=qg.createImageData(IW,IH),E=e.data;const sm=cv(IW>>4,IH>>4),sg=sm.getContext("2d");sg.drawImage(cl,0,0,IW>>4,IH>>4);const bl=cv(IW,IH),bg=bl.getContext("2d");bg.imageSmoothingQuality="high";bg.drawImage(sm,0,0,IW,IH);const B=bg.getImageData(0,0,IW,IH).data;
  for(let y=0;y<IH;y++)for(let x=0;x<IW;x++){const i=(y*IW+x)*4,l=D[i]*.3+D[i+1]*.55+D[i+2]*.15,m=B[i]*.3+B[i+1]*.55+B[i+2]*.15,k=.80+(l-m)/255*.55+(fbm(x/150,y/60,4)-.5)*.5,s=sky[y];E[i]=s[0]*k;E[i+1]=s[1]*k;E[i+2]=s[2]*k;E[i+3]=255}
  qg.putImageData(e,0,0);
  const dorme=cv(IW,IH),dg=dorme.getContext("2d");dg.drawImage(cl,0,0);const zm=cv(IW,IH),z=zm.getContext("2d");z.filter="blur(13px)";z.fillStyle="#000";for(const n in ZONA){poly(z,ZONA[n][0]);z.fill()}z.filter="none";z.globalCompositeOperation="source-in";z.drawImage(q,0,0);dg.drawImage(zm,0,0);
  /* each aura by itself, and the bodies with the ground, always on top */
  const aur={};for(const n in ZONA){const t=cv(IW,IH),g=t.getContext("2d");g.filter="blur(13px)";poly(g,ZONA[n][0]);g.lineWidth=14;g.stroke();g.fill();g.filter="none";g.globalCompositeOperation="source-in";g.drawImage(cl,0,0);aur[n]=t}
  const fr=cv(IW,IH),f=fr.getContext("2d");f.filter="blur(.8px)";f.lineJoin="round";f.lineWidth=5;for(const n in CORPO){poly(f,CORPO[n]);f.fill();f.stroke()}poly(f,"0,985 0,962 50,935 100,908 160,900 230,880 290,884 340,896 450,896 520,895 640,908 740,904 800,915 940,917 1000,912 1100,917 1220,910 1260,905 1330,917 1480,908 1540,912 1597,930 1597,985");f.fill();f.filter="none";f.globalCompositeOperation="source-in";f.drawImage(cl,0,0);
  const tmp=cv(IW,IH),tg=tmp.getContext("2d"),F={naruto:0,ichigo:1,luffy:2,goku:-1};
  const sp=Array.from({length:150},(_,i)=>{const r=rng(500+i);return[r(),r(),r(),r()]}),G=912;
  /* to the left the sky goes on (the picture turned round); below, the ground */
  const fora=cv(),o=fora.getContext("2d");o.fillStyle="#0d0710";o.fillRect(0,0,W,H);{const t=cv(262,IH),h=t.getContext("2d");h.drawImage(cl,0,0);const r=cv(110,80),e=r.getContext("2d");e.drawImage(cl,150,800,110,80,0,0,110,80);e.globalCompositeOperation="destination-in";e.filter="blur(8px)";e.fillRect(14,14,82,52);h.drawImage(r,54,798);
   for(let x=0;x<OX+3;x++){const k=(OX-x)/OX,s=Math.max(0,Math.min(260,258*Math.pow(Math.max(0,k),1.45)+2*k)),dy=Math.max(0,k-.12)*70;o.drawImage(t,s,0,1.6,870,x,-dy,1.6,870+dy);o.drawImage(t,s,868,1.6,IH-868,x,868,1.6,IH-868)}}o.save();o.translate(0,IH*2-2);o.scale(1,-1);o.drawImage(cl,0,IH-96,IW,96,OX,IH-96+0,IW,96);o.restore();o.save();o.translate(OX,IH*2-2);o.scale(-1,-1);o.drawImage(cl,0,IH-96,262,96,0,IH-96,OX+4,96);o.restore();
  /* the sky by itself, with clouds also where somebody stands, so that it can move behind everybody */
  const MG=100,ceu=cv(W+2*MG,IH),cg=ceu.getContext("2d");{const full=cv(W,IH),a=full.getContext("2d");a.drawImage(fora,0,0);a.drawImage(cl,OX,0);
    const base=cv(250,IH),b=base.getContext("2d");b.drawImage(cl,0,0);{const u=cv(110,80),e=u.getContext("2d");e.drawImage(cl,140,800,110,80,0,0,110,80);e.globalCompositeOperation="destination-in";e.filter="blur(8px)";e.fillRect(12,12,86,56);b.drawImage(u,54,800)}b.save();b.translate(0,2*868);b.scale(1,-1);b.drawImage(base,0,868-(IH-868),250,IH-868,0,868-(IH-868),250,IH-868);b.restore();
    const ench=cv(W,IH),h=ench.getContext("2d");for(let k=-2;k<8;k++){h.save();h.translate(OX+k*250,0);if(k&1){h.translate(250,0);h.scale(-1,1)}h.drawImage(base,0,0);h.restore()}h.globalAlpha=.45;h.drawImage(q,0,0,IW,IH,OX,0,IW,IH);h.globalAlpha=1;
    const mk=cv(W,IH),m=mk.getContext("2d");m.filter="blur(9px)";m.lineJoin="round";m.lineWidth=22;m.translate(OX,0);for(const n in ZONA){poly(m,ZONA[n][0]);m.fill();m.stroke()}for(const n in CORPO){poly(m,CORPO[n]);m.fill();m.stroke()}poly(m,CHAO);m.fill();m.stroke();for(const[x,y,R]of PEDRA){m.beginPath();m.arc(x,y,R+5,0,7);m.fill()}m.setTransform(1,0,0,1,0,0);m.fillRect(-20,866,OX+40,140);
    m.filter="none";m.globalCompositeOperation="source-in";m.drawImage(ench,0,0);a.drawImage(mk,0,0);
    cg.drawImage(full,MG,0);cg.save();cg.translate(MG,0);cg.scale(-1,1);cg.drawImage(full,0,0,MG,IH,0,0,MG,IH);cg.restore();cg.save();cg.translate(2*(W+MG),0);cg.scale(-1,1);cg.drawImage(full,W-MG,0,MG,IH,W,0,MG,IH);cg.restore()}
  const TC=24,andar=(g,t)=>{for(const ph of[0,.5]){const f=(t/TC+ph)%1,w=1-Math.abs(2*f-1);g.globalAlpha=ph?w:1;for(let y=0;y<IH;y+=5){const am=84+104*y/IH;g.drawImage(ceu,MG-(f-.5)*am,y,W,5,0,y,W,5)}}g.globalAlpha=1};
  /* what stays: the sun, the ground (also at the left), everybody; the stones float */
  const sol=cv(300,300),sg2=sol.getContext("2d");{const l=sg2.createRadialGradient(150,150,38,150,150,135);l.addColorStop(0,"#000");l.addColorStop(1,"rgba(0,0,0,0)");sg2.fillStyle=l;sg2.fillRect(0,0,300,300);sg2.globalCompositeOperation="source-in";sg2.drawImage(cl,1164,238,300,300,0,0,300,300)}
  const chao=cv(),ch=chao.getContext("2d");{ch.filter="blur(1px)";ch.beginPath();ch.moveTo(0,H);const gy=x=>{const P=[[0,962],[50,935],[100,908],[160,900],[230,880],[262,882]];for(let i=1;i<P.length;i++)if(x<=P[i][0]){const k=(x-P[i-1][0])/(P[i][0]-P[i-1][0]);return P[i-1][1]+(P[i][1]-P[i-1][1])*k}return 882};for(let x=0;x<=OX+2;x+=3){const k=(OX-x)/OX;ch.lineTo(x,gy(Math.max(0,Math.min(260,258*Math.pow(Math.max(0,k),1.45)+2*k)))-1)}ch.lineTo(OX+2,IH-8);ch.lineTo(W,IH-8);ch.lineTo(W,H);ch.fill();ch.filter="none";ch.globalCompositeOperation="source-in";const a=cv(),b=a.getContext("2d");b.drawImage(fora,0,0);b.drawImage(cl,OX,0);ch.drawImage(a,0,0)}
  const ped=PEDRA.map(([x,y,R])=>{const c=cv(56,56),h=c.getContext("2d");h.filter="blur(1.2px)";h.beginPath();h.arc(28,28,R,0,7);h.fill();h.filter="none";h.globalCompositeOperation="source-in";h.drawImage(cl,x-28,y-28,56,56,0,0,56,56);return c});
  /* ---- continues arte() of arte-v2.js (gera-prime.py joins them): his first picture turns into his second one, each one from the feet up ---- */
  const im2=window.PRIME,W2=1672,H2=941,K2=.955,X2=323,Y2=75,ss=(a,b,x)=>{x=Math.max(0,Math.min(1,(x-a)/(b-a)));return x*x*(3-2*x)};
  /* height marks [y, middle x]: top of the head, shoulders, belt, feet; in picture 1 and in picture 2 */
  const MARCA={naruto:[[[443,394],[545,392],[668,390],[897,386]],[[340,250],[448,242],[577,238],[865,205]]],
   ichigo:[[[403,609],[525,612],[636,622],[905,618]],[[320,525],[430,530],[537,545],[880,518]]],
   goku:[[[216,873],[410,878],[553,876],[917,876]],[[210,825],[385,825],[500,825],[880,840]]],
   luffy:[[[465,1144],[560,1148],[676,1146],[919,1150]],[[368,1130],[470,1143],[575,1145],[885,1155]]],
   escanor:[[[459,1356],[560,1360],[675,1358],[920,1365]],[[245,1418],[365,1430],[518,1440],[850,1450]]]};
  const ordem=["naruto","ichigo","luffy","escanor","goku"],idx={naruto:0,ichigo:1,luffy:2,escanor:3,goku:-1};
  const cor={naruto:["255,170,50","255,236,160"],ichigo:["90,150,255","225,238,255"],goku:["255,190,50","255,244,180"],luffy:["255,210,215","255,255,255"],escanor:["255,150,40","255,236,170"]};
  /* everyone's place in picture 2, with the aura */
  const LUGAR={naruto:"14,520 20,470 80,462 90,410 140,395 150,350 190,325 260,325 320,352 360,370 388,400 388,450 350,480 372,520 345,600 318,660 300,700 236,792 320,800 340,884 78,884 72,800 50,690 48,620 80,560 60,530 30,545",
   ichigo:"372,400 382,352 430,345 450,232 505,222 510,300 560,310 620,318 668,330 664,470 652,560 664,640 672,740 660,800 678,884 338,884 322,800 234,800 300,706 320,640 348,600 376,520 360,480",
   goku:"660,250 700,300 716,150 760,160 812,112 850,118 890,180 920,250 1018,208 1024,262 984,330 1004,370 1000,470 990,600 1016,700 1000,790 1016,884 676,884 654,800 668,720 660,640 646,500 660,420",
   luffy:"990,410 1010,330 1060,285 1200,290 1250,330 1246,372 1282,368 1284,420 1290,500 1292,600 1326,660 1300,740 1280,800 1290,884 1012,884 1000,800 1016,700 992,600 1000,490",
   escanor:"1284,430 1296,330 1370,290 1480,196 1540,186 1620,206 1652,300 1640,390 1606,420 1612,500 1624,600 1640,720 1660,760 1662,872 1288,872 1276,800 1302,740 1326,660 1292,600"};
  const CHAO2="0,886 60,872 140,856 210,848 300,860 400,872 500,880 620,884 690,874 760,858 800,853 870,862 940,878 1010,886 1100,880 1180,866 1250,852 1330,845 1420,848 1500,860 1570,868 1630,856 1672,842 1672,941 0,941";
  const LADO=["0,655 22,672 40,720 52,800 60,880 0,890","1672,560 1650,585 1632,600 1634,650 1644,700 1660,760 1660,880 1672,880"];
  const C2=cv(W2,H2),c2=C2.getContext("2d");c2.drawImage(im2,0,0,W2,H2);
  const molde=(s,bl,lw,extra)=>{const t=cv(W2,H2),g=t.getContext("2d");g.filter=`blur(${bl}px)`;g.lineJoin="round";poly(g,s);g.fill();if(lw){g.lineWidth=lw;g.stroke()}if(extra)extra(g);return t};
  const raio=(g,x,y,a,b)=>{g.filter="none";const l=g.createRadialGradient(x,y,a,x,y,b);l.addColorStop(0,"#000");l.addColorStop(1,"rgba(0,0,0,0)");g.fillStyle=l;g.fillRect(x-b,y-b,2*b,2*b)};
  const dentro=(t,im)=>{const g=t.getContext("2d");g.filter="none";g.globalCompositeOperation="source-in";g.drawImage(im,0,0);return t};
  /* picture 2 without its blue sky */
  const KEY=cv(W2,H2);{const d=c2.getImageData(0,0,W2,H2),D=d.data;for(let i=0;i<D.length;i+=4){const r=D[i],gg=D[i+1],b=D[i+2],l=r*.3+gg*.55+b*.15;if(b>r)D[i+3]=255*(1-ss(14,40,gg-r)*(1-ss(165,225,l)))}KEY.getContext("2d").putImageData(d,0,0)}
  const BRI=cv(W2,H2);{const d=c2.getImageData(0,0,W2,H2),D=d.data;for(let i=0;i<D.length;i+=4){const l=D[i]*.3+D[i+1]*.55+D[i+2]*.15;D[i+3]=255*ss(185,245,l)}BRI.getContext("2d").putImageData(d,0,0)}
  /* picture 2's sky by itself: what is outside everybody, then the holes closed from the colours around them */
  const ceu2=cv(W+2*MG,H),q2=ceu2.getContext("2d");{const s=cv(W2,H2),g=s.getContext("2d");g.drawImage(C2,0,0);g.globalCompositeOperation="destination-out";for(const n in LUGAR)g.drawImage(molde(LUGAR[n],8,34),0,0);g.drawImage(molde(CHAO2,4,16),0,0);for(const l of LADO)g.drawImage(molde(l,4,16),0,0);raio(g,835,58,70,170);raio(g,1458,185,150,360);raio(g,1458,185,150,360);g.fillStyle="#000";g.fillRect(640,170,40,140);g.fillRect(400,280,26,36);g.filter='blur(10px)';g.fillRect(-20,540,80,130);g.filter='none';
    const ch=cv(W2,H2),h=ch.getContext("2d");h.fillStyle="#4f83cf";h.fillRect(0,0,W2,H2);h.imageSmoothingQuality="high";for(const k of[128,64,32,16,8]){const a=cv(Math.ceil(W2/k),Math.ceil(H2/k)),b=a.getContext("2d");b.imageSmoothingQuality="high";let u=s,w=W2,hh=H2;while(w/2>a.width){w=Math.ceil(w/2);hh=Math.ceil(hh/2);const v=cv(w,hh);v.getContext("2d").drawImage(u,0,0,w,hh);u=v}b.drawImage(u,0,0,a.width,a.height);h.drawImage(a,0,0,W2,H2)}h.drawImage(s,0,0);
    const f=cv(),o=f.getContext("2d");o.imageSmoothingQuality="high";o.save();o.translate(0,2*Y2);o.scale(1,-1);o.drawImage(ch,X2,Y2,W2*K2,H2*K2);o.restore();o.drawImage(ch,X2,Y2,W2*K2,H2*K2);o.save();o.translate(X2+1,0);o.scale(-1,1);o.drawImage(ch,0,0,420,H2,0,Y2,X2+1,H2*K2);o.translate(0,2*Y2);o.scale(1,-1);o.drawImage(ch,0,0,420,H2,0,Y2,X2+1,H2*K2);o.restore();
    q2.drawImage(f,MG,0);q2.save();q2.translate(MG,0);q2.scale(-1,1);q2.drawImage(f,0,0,MG,H,0,0,MG,H);q2.restore();q2.save();q2.translate(2*(W+MG),0);q2.scale(-1,1);q2.drawImage(f,W-MG,0,MG,H,W,0,MG,H);q2.restore()}
  const dia=cv(),dg2=dia.getContext("2d"),andar2=t=>{for(const ph of[0,.5]){const f=(t/TC+ph)%1,w=1-Math.abs(2*f-1);dg2.globalAlpha=ph?w:1;dg2.setTransform(1,0,(f-.5)*90/H,1,(f-.5)*60-MG,0);dg2.drawImage(ceu2,0,0)}dg2.setTransform(1,0,0,1,0,0);dg2.globalAlpha=1};
  const sol2=cv(W2,H2);raio(sol2.getContext("2d"),835,58,60,200);dentro(sol2,C2);const some=(t,x0,y0,x1,y1)=>{const g=t.getContext('2d');g.globalCompositeOperation='destination-out';const l=g.createLinearGradient(x0,y0,x1,y1);l.addColorStop(0,'#000');l.addColorStop(1,'rgba(0,0,0,0)');g.fillStyle=l;g.fillRect(0,0,W2,H2);g.globalCompositeOperation='source-over'};some(sol2,0,0,0,26);const luz=(g,x,y,R,a)=>{const l=g.createRadialGradient(x,y,R*.1,x,y,R);l.addColorStop(0,`rgba(255,226,196,${a})`);l.addColorStop(.45,`rgba(240,205,205,${a*.5})`);l.addColorStop(1,'rgba(200,190,230,0)');g.fillStyle=l;g.fillRect(x-R,y-R,2*R,2*R)};
  const chao2=cv();{const t=cv(W2,H2),g=t.getContext("2d");g.filter="blur(1px)";poly(g,CHAO2);g.fill();poly(g,LADO[1]);g.fill();dentro(t,C2);const mt=cv(W2,H2),mg=mt.getContext('2d');poly(mg,CHAO2);mg.fill();dentro(mt,C2);const o=chao2.getContext("2d");o.drawImage(t,X2,Y2,W2*K2,H2*K2);o.save();o.translate(X2+1,0);o.scale(-1,1);o.drawImage(mt,0,0,420,H2,0,Y2,X2+1,H2*K2);o.restore();o.save();o.translate(0,2*(Y2+H2*K2)-2);o.scale(1,-1);o.drawImage(chao2,0,Y2+H2*K2-42,W,42,0,Y2+H2*K2-112,W,112);o.restore();o.globalCompositeOperation='destination-over';o.fillStyle="#1a0e0a";o.fillRect(0,Y2+H2*K2-1,W,H)}
  const chao1=cv();{const t=cv(IW,IH),g=t.getContext("2d");g.filter="blur(.8px)";poly(g,CHAO);g.fill();g.filter="none";g.globalCompositeOperation="source-in";g.drawImage(cl,0,0);const o=chao1.getContext("2d");o.drawImage(chao,0,0);o.drawImage(t,OX,0)}
  const aurL={};for(const n in aur){const g=aur[n].getContext('2d');g.globalCompositeOperation='destination-out';g.lineJoin='round';g.lineWidth=10;g.filter='blur(1.5px)';for(const m in CORPO)if(m!==n){poly(g,CORPO[m]);g.fill();g.stroke()}g.filter='none';const d=g.getImageData(0,0,IW,IH),D=d.data;for(let i=0;i<D.length;i+=4)D[i+3]*=ss(95,190,Math.max(D[i],D[i+2]));const t=cv(IW,IH);t.getContext('2d').putImageData(d,0,0);aurL[n]=t}
  const P1={},P2={};for(const n of ordem){const t=cv(IW,IH),g=t.getContext("2d");g.filter="blur(.8px)";g.lineJoin="round";g.lineWidth=5;poly(g,CORPO[n]);g.fill();g.stroke();g.filter="none";g.globalCompositeOperation="source-in";g.drawImage(cl,0,0);
    const ex=n==="escanor"?g=>raio(g,1458,185,130,330):null;P1[n]=t;P2[n]=[dentro(molde(LUGAR[n],7,6,ex),KEY),dentro(molde(LUGAR[n],7,6,ex),C2),dentro(molde(LUGAR[n],7,6),BRI)];if(ex)P2[n].forEach(c=>{some(c,0,0,0,110);some(c,W2,0,W2-20,0)})}
  /* one picture's person drawn on the marks between the two pictures */
  const T1=n=>MARCA[n][0].map(([y,x])=>[y,x+OX]),T2=n=>MARCA[n][1].map(([y,x])=>[y*K2+Y2,x*K2+X2]);
  const alvo=(n,q)=>{const a=T1(n),b=T2(n);return a.map((m,i)=>[m[0]+(b[i][0]-m[0])*q,m[1]+(b[i][1]-m[1])*q])};
  const cx0={};ordem.forEach((n,i)=>cx0[n]=i*23);
  /* ---- everything moves without steps: the graphics card works out each instant (WebGL); his drawings are only read ---- */
  const veu=cv(),v=veu.getContext("2d");let l=v.createLinearGradient(0,0,720,0);l.addColorStop(0,"rgba(14,8,26,.78)");l.addColorStop(.55,"rgba(14,8,26,.5)");l.addColorStop(1,"rgba(14,8,26,0)");v.fillStyle=l;v.fillRect(0,0,720,H);v.fillStyle=grad(v,905,H,[[0,"rgba(12,6,14,0)"],[.3,"rgba(12,6,14,.72)"],[1,"rgba(12,6,14,.96)"]]);v.fillRect(0,905,W,H-905);
  const so1=cv();so1.getContext("2d").drawImage(sol,OX+1164,238);
  const so2=cv();{const g=so2.getContext("2d");luz(g,X2+835*K2,Y2+58*K2,190,.75);luz(g,X2+1458*K2,Y2+185*K2,400,.8);g.drawImage(sol2,X2,Y2,W2*K2,H2*K2)}
  const glc=document.createElement("canvas");glc.width=CENA_LARGURA;glc.height=CENA_LARGURA*9/16;glc.style.cssText="position:absolute;inset:0;width:100%;height:100%";
  const gl=glc.getContext("webgl",{alpha:false,antialias:false,depth:false,stencil:false,powerPreference:"high-performance",preserveDrawingBuffer:!!window.PARADO});
  const prog=(vs,fs)=>{const p=gl.createProgram();for(const[k,s]of[[gl.VERTEX_SHADER,vs],[gl.FRAGMENT_SHADER,"precision highp float;\n"+fs]]){const o=gl.createShader(k);gl.shaderSource(o,s);gl.compileShader(o);if(!gl.getShaderParameter(o,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(o));gl.attachShader(p,o)}["a","b","c"].forEach((n,i)=>gl.bindAttribLocation(p,i,n));gl.linkProgram(p);const u={};for(let i=0;i<gl.getProgramParameter(p,gl.ACTIVE_UNIFORMS);i++){const n=gl.getActiveUniform(p,i).name;u[n]=gl.getUniformLocation(p,n)}return{p,u}};
  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,true);
  const tex=c=>{const t=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,t);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,c);for(const[k,x]of[[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE],[gl.TEXTURE_MIN_FILTER,gl.LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR]])gl.texParameteri(gl.TEXTURE_2D,k,x);return t};
  const usa=(P,ts)=>{gl.useProgram(P.p);if(P.u.rz)gl.uniform1f(P.u.rz,glc.width/1920);ts.forEach((t,i)=>{gl.activeTexture(gl.TEXTURE0+i);gl.bindTexture(gl.TEXTURE_2D,t);gl.uniform1i(P.u["t"+i],i)})};
  const POS="gl_Position=vec4(a.x/960.-1.,1.-a.y/540.,0.,1.);";
  /* the gold spreads from the sun, with a warm edge; "ou" = how far it has got (0..1) */
  const OURO_GL="uniform float rz;vec3 ouro(vec3 c){float l=dot(c,vec3(.3,.55,.15));return l<.5?mix(vec3(.60,.34,.15),vec3(.96,.69,.34),l*2.):mix(vec3(.96,.69,.34),vec3(1.,.96,.82),l*2.-1.);}vec3 doura(vec3 c,float f){vec2 p=vec2(gl_FragCoord.x/rz,1080.-gl_FragCoord.y/rz)-vec2(1120.,130.);float z=(1.-smoothstep(ou*1900.-420.,ou*1900.,length(p)))*f;return mix(c,ouro(c),z)+vec3(.55,.36,.12)*z*(1.-z);}";
  const FS=d=>"#define DIA "+d+"\n"+`varying vec2 s;uniform sampler2D t0,t1;uniform float T,q,ou;${OURO_GL}
    vec3 ceu(sampler2D m,float alt,float a,float b){float y=min(s.y/alt,.9995),f=fract(T/24.),h=fract(T/24.+.5),am=(a+b*s.y/alt);return mix(texture2D(m,vec2((s.x+100.-(f-.5)*am)/2120.,y)).rgb,texture2D(m,vec2((s.x+100.-(h-.5)*am)/2120.,y)).rgb,1.-abs(2.*h-1.));}
    void main(){vec3 c;
    #if DIA==0
    c=ceu(t0,985.,84.,104.);
    #elif DIA==1
    c=mix(ceu(t0,985.,84.,104.),ceu(t1,1080.,60.,90.),q);
    #else
    c=ceu(t1,1080.,60.,90.);
    #endif
    gl_FragColor=vec4(ou>0.?doura(c,1.):c,1.);}`;
  const Pf=[0,1,2].map(d=>prog("attribute vec2 a;varying vec2 s;void main(){s=a;"+POS+"}",FS(d)));
  const Pr=prog("attribute vec2 a;uniform vec4 r;varying vec2 s;void main(){vec2 p=r.xy+a*r.zw;s=p/vec2(1920.,1080.);gl_Position=vec4(p.x/960.-1.,1.-p.y/540.,0.,1.);}","varying vec2 s;uniform sampler2D t0;uniform float k,ou;"+OURO_GL+"void main(){vec4 c=texture2D(t0,s);if(ou>0.)c.rgb=doura(c.rgb/max(c.a,.004),1.)*c.a;gl_FragColor=c*k;}");
  let OU=0;const pedaco=(x,k,...R)=>{usa(Pr,[x]);gl.uniform1f(Pr.u.k,k);gl.uniform1f(Pr.u.ou,x===tS2?OU:0);for(const r of R){gl.uniform4f(Pr.u.r,...r);gl.drawArrays(gl.TRIANGLE_STRIP,0,4)}};
  /* one person, as a net: the waves are worked out at its knots. Picture 1 above the edge, picture 2 below it; flames flow upwards, the body stays still */
  const VP="attribute vec2 a;uniform vec2 A[4],M[4];uniform float T,yF,pe,k,modo;varying vec2 u,v,w;varying float e;const vec2 D=vec2(716.,1001.);\n"+`
    void main(){float sy=a.y-8.,c=A[0].y,mx=M[0].y;vec2 s;s.y=A[0].x+(sy-M[0].x)*k;
      for(int i=0;i<3;i++)if(sy>M[i].x){float z=min(1.,(sy-M[i].x)/(M[i+1].x-M[i].x));s.y=mix(A[i].x,A[i+1].x,z);c=mix(A[i].y,A[i+1].y,z);mx=mix(M[i].y,M[i+1].y,z);}
      if(sy>M[3].x)s.y=A[3].x+(sy-M[3].x)*k;s.x=c+(a.x-358.+M[2].y-mx)*k;vec2 n=a;float cx=A[2].y,al=clamp((pe-s.y)/700.,0.,1.),x=s.x-cx;
      float o1=sin(s.y*.021+T*3.4+cx),o2=sin(s.y*.043+T*5.3+x*.021),o3=sin(s.y*.012+T*2.1-x*.013),o4=sin(x*.05+s.y*.027+T*4.1);
      vec2 d=modo<.5?vec2((o1+o2*.7+o3*.8)*(1.+4.6*al),o4*(1.+5.*al)):vec2(o1*2.2+o2*1.8,o4*2.4);
      u=n/D;v=(n+d)/D;w=(n+d*1.6)/D;e=s.y-(yF+sin(s.x*.031+T*1.9)*13.+sin(s.x*.071-T*2.7)*8.+sin(s.x*.013+T*1.1)*9.);
      gl_Position=vec4(s.x/960.-1.,1.-s.y/540.,0.,1.);}`;
  const P1g=prog(VP,`varying vec2 u,v,w;varying float e;uniform sampler2D t0,t1,t2;uniform float o,f;
    void main(){vec4 A=texture2D(t2,v),O;if(o>0.){O=texture2D(t1,v)*o;A=A*(1.-O.a)+O;}O=texture2D(t0,u);A=A*(1.-O.a)+O;gl_FragColor=f>0.?A*(1.-smoothstep(-11.,79.,e)):A;}`);
  const P2g=prog(VP,`varying vec2 u,v,w;varying float e;uniform sampler2D t0,t1;uniform float br,f,ex,ou,az;${OURO_GL}
    void main(){vec4 h=texture2D(t1,w);vec4 B=mix(texture2D(t0,u),texture2D(t0,v),h.a*h.a);if(ou*az>0.&&B.a>.004){vec3 c=B.rgb/B.a;float l=dot(c,vec3(.3,.55,.15)),b=smoothstep(-.27,-.10,c.b-c.r)*smoothstep(.38,.50,l)*az;B.rgb=doura(c,b)*B.a;}B.rgb+=h.rgb*br;gl_FragColor=B*ex*(f<1.?smoothstep(-45.,45.,e):1.);}`);
  const Ps=prog("attribute vec2 a;uniform vec4 r;uniform float g;varying vec2 s;void main(){s=a;vec2 k=(a-.5)*r.zw,p=r.xy+vec2(k.x*cos(g)-k.y*sin(g),k.x*sin(g)+k.y*cos(g));gl_Position=vec4(p.x/960.-1.,1.-p.y/540.,0.,1.);}","varying vec2 s;uniform sampler2D t0;uniform vec4 k;void main(){gl_FragColor=texture2D(t0,s)*k;}");
  const buf=d=>{const b=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(d),gl.DYNAMIC_DRAW);return b};
  const liga=(b,n)=>{gl.bindBuffer(gl.ARRAY_BUFFER,b);for(let i=0;i<3;i++)if(i<n){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,2,gl.FLOAT,false,n*8,i*8)}else gl.disableVertexAttribArray(i)};
  const tela1=buf([0,0,W,0,0,H,W,H]),um=buf([0,0,1,0,0,1,1,1]),um2=0;
  const[tC1,tC2,tS1,tS2,tG1,tG2]=[ceu,ceu2,so1,so2,chao1,chao2].map(tex),tV=tex(veu),tL=tex(glow("255,255,255")),tPd=ped.map(tex);
  /* every layer cut around the person, 8 clear pixels all round */
  const QX=32,QY=44,LX=716/QX,LY=1001/QY,cheio={},rec=(c,cx,n)=>{const o=cv(716,1001),g=o.getContext("2d");g.drawImage(c,8+350-cx,8);const b=cv(90,126),h=b.getContext("2d",{willReadFrequently:true});h.drawImage(o,0,0,716,1001,0,0,89.5,125.125);const D=h.getImageData(0,0,90,126).data,m=cheio[n]=cheio[n]||new Uint8Array(QX*QY);for(let j=0;j<126;j++)for(let i=0;i<90;i++)if(D[(j*90+i)*4+3]>3)for(const u of[-14,0,14])for(const v of[-14,0,14]){const x=Math.floor((i*8+4+u)/LX),y=Math.floor((j*8+4+v)/LY);if(x>=0&&y>=0&&x<QX&&y<QY)m[y*QX+x]=1}const r=tex(o);o.width=0;return r},vazio=tex(cv(4,4)),tP={};
  const redes={},tece=n=>{const d=[],li=[0];for(let y=0;y<QY;y++){for(let x=0;x<QX;x++)if(cheio[n][y*QX+x]){let e=x;while(e<QX&&cheio[n][y*QX+e])e++;for(let i=x;i<e;i++){const a=i*LX,b=a+LX,c=y*LY,f=c+LY;d.push(a,c,b,c,a,f,b,c,a,f,b,f)}x=e}li.push(d.length/2)}const b=buf(d);b.li=li;redes[n]=b};
  for(const n of ordem){const[a,b]=MARCA[n].map(m=>m[2][1]);tP[n]=[rec(P1[n],a,n+1),aur[n]?rec(aur[n],a,n+1):vazio,aurL[n]?rec(aurL[n],a,n+1):vazio,rec(P2[n][0],b,n+2),rec(P2[n][1],b,n+2),rec(P2[n][2],b,n+2)];tece(n+1);tece(n+2)}
  window.LUGARES=q=>["naruto","ichigo","luffy","escanor"].map(n=>alvo(n,q)[3][1]);
  const ALTO={naruto:325,ichigo:225,goku:112,luffy:285,escanor:0},RGB=s=>s.split(",").map(x=>x/255);
  const sprite=(x,y,w,h,c,a,g)=>{gl.uniform4f(Ps.u.r,x,y,w,h);gl.uniform1f(Ps.u.g,g||0);gl.uniform4f(Ps.u.k,c[0]*a,c[1]*a,c[2]*a,g===undefined?0:a);gl.drawArrays(gl.TRIANGLE_STRIP,0,4)};
  /* ---- the energy of his GIF (ref-energia.gif): light rays, arcs across the sky, dust, rising stones, lightning; grows with the download ---- */
  const Pt=prog("attribute vec2 a,b,c;varying vec2 z,o;void main(){z=b;o=c;"+POS+"}","varying vec2 z,o;void main(){vec3 k=mix(vec3(.35,.58,1.),vec3(1.,.72,.34),o.x);float op=o.x*.6,d=abs(z.x),g=max(0.,1.-d);gl_FragColor=vec4((k*(g*g*.75+.35*smoothstep(.6,.2,d))+vec3(1.,.95,.8)*smoothstep(.26,.03,d)*.8)*z.y,op*g*z.y);}");
  let FT=[];const bF=buf(new Float32Array(6*6000)),fita=(P,col)=>{const n=P.length,o=col===OURO?1:0;for(let i=0;i<n;i++){const a=P[Math.max(0,i-1)],b=P[Math.min(n-1,i+1)];let dx=b[0]-a[0],dy=b[1]-a[1];const m=Math.hypot(dx,dy)||1,w=P[i][2];dx=dx/m*w;dy=dy/m*w;const u=[P[i][0]-dy,P[i][1]+dx,-1,P[i][3],o,0],v=[P[i][0]+dy,P[i][1]-dx,1,P[i][3],o,0];if(!i&&FT.length)FT.push(...FT.slice(-6),...u);FT.push(...u,...v)}};
  const solta=()=>{if(!FT.length)return;gl.useProgram(Pt.p);gl.bindBuffer(gl.ARRAY_BUFFER,bF);gl.bufferSubData(gl.ARRAY_BUFFER,0,new Float32Array(FT));liga(bF,3);gl.drawArrays(gl.TRIANGLE_STRIP,0,FT.length/6);FT=[]};
  /* sparks: all together as well */
  let FA=[];const Pc=prog("attribute vec2 a,b,c;uniform vec3 pal[5];varying vec2 s;varying vec3 k;void main(){s=b;k=pal[int(c.x+.5)]*c.y;"+POS+"}","varying vec2 s;varying vec3 k;uniform sampler2D t0;void main(){gl_FragColor=vec4(texture2D(t0,s).a*k,0.);}"),bC=buf(new Float32Array(36*120)),PAL=ordem.flatMap(n=>RGB(cor[n][1]));
  const centelha=(x,y,r,i,a)=>{const q=[[0,0],[1,0],[0,1],[1,0],[0,1],[1,1]];for(const[u,v]of q)FA.push(x+(u-.5)*r,y+(v-.5)*r,u,v,i,a)},acende=()=>{if(!FA.length)return;usa(Pc,[tL]);gl.uniform3fv(Pc.u["pal[0]"],PAL);gl.bindBuffer(gl.ARRAY_BUFFER,bC);gl.bufferSubData(gl.ARRAY_BUFFER,0,new Float32Array(FA));liga(bC,3);gl.drawArrays(gl.TRIANGLES,0,FA.length/6);FA=[]};
  const tRaio=(()=>{const c=cv(512,512),g=c.getContext("2d"),r=rng(77);g.translate(256,256);for(let i=0;i<46;i++){const a=r()*6.283,w=.012+r()*.05,R=130+r()*126,l=g.createRadialGradient(0,0,10,0,0,R);l.addColorStop(0,`rgba(255,240,205,${.25+r()*.3})`);l.addColorStop(1,"rgba(255,215,150,0)");g.fillStyle=l;g.beginPath();g.moveTo(0,0);g.arc(0,0,R,a-w,a+w);g.fill()}return tex(c)})();
  const tPo=[3,11,29].map(k=>{const c=cv(192,192),g=c.getContext("2d"),d=g.createImageData(192,192),D=d.data;for(let y=0;y<192;y++)for(let x=0;x<192;x++){const i=(y*192+x)*4,u=(x-96)/96,v=(y-96)/96,n=fbm(x/38+k,y/38+k,4),r=Math.hypot(u,v)+(n-.5)*.9,sh=.72+.28*ss(.35,.75,fbm(x/30+k,y/30+k+.35,3)+(-v)*.22);D[i]=255*sh;D[i+1]=236*sh;D[i+2]=210*sh;D[i+3]=255*(1-ss(.25,.82,r))*(1-ss(.8,1,Math.hypot(u,v)))}g.putImageData(d,0,0);return tex(c)});
  const tPe=[[668,280,22],[1268,400,22],[667,487,19],[1027,790,20]].map(([x,y,R])=>{const c=cv(56,56),g=c.getContext("2d");g.filter="blur(1.5px)";g.beginPath();g.arc(28,28,R,0,7);g.fill();g.filter="none";g.globalCompositeOperation="source-in";g.drawImage(KEY,x-28,y-28,56,56,0,0,56,56);return tex(c)});
  const livre=x=>ss(500,760,x),OURO=[1,.72,.34],AZUL=[.35,.58,1];
  const arco=(t,cx,cy,rx,ry,inc,vel,fase,comp,w,a,frente)=>{const P=[],h=t*vel+fase;for(let i=0;i<=40;i++){const u=i/40,an=h-comp*(1-u)*Math.sign(vel),r=1+.05*Math.sin(an*2+fase),x0=Math.cos(an)*rx*r,y0=Math.sin(an)*ry*r,x=cx+x0*Math.cos(inc)-y0*Math.sin(inc),y=cy+x0*Math.sin(inc)+y0*Math.cos(inc),k=Math.pow(u,1.4)*Math.min(1,(1-u)*12);P.push([x,y,w*(.25+.75*k),a*k*livre(x)*(y<345?ss(890,1000,x):1)*(frente?ss(-.1,.35,Math.sin(an)):1)])}fita(P,OURO)};
  /* a bolt: born, runs, fades; its shape slides instead of jumping */
  const faisca=(t,i,x,y,x1,y1,w,a,col)=>{const T=t*(.55+.13*(i%3))+i*.37,v=Math.floor(T),z=T-v,r=rng(900+i*57+v*13),P=[],of=r()-.5,N=13,br=Math.pow(Math.sin(Math.PI*z),1.5)*a;if(br<.02)return;const mx=(r()-.5)*70;for(let k=0;k<=N;k++){const u=k/N,e=Math.sin(Math.PI*u),j=(r()-.5)*46+Math.sin(t*6+k*1.7+i)*5;P.push([x+(x1-x)*u+(mx*of*2+j)*e,y+(y1-y)*u+(r()-.5)*22*e,w*(.4+.6*e),br*ss(0,.12,z*1.6-u*.5+.1)])}fita(P,col)};
  const poeira=(i,x,y,R,a,g,q)=>{usa(Ps,[tPo[i%3]]);liga(um,1);sprite(x,y,R,R*.8,[1,.72+.24*q,.6+.34*q],a,g)};
  const atras=(t,E,q)=>{const sx=X2+835*K2,sy=Y2+58*K2;usa(Ps,[tRaio]);liga(um,1);const R=760+380*E;for(const d of[1]){gl.uniform4f(Ps.u.r,sx,sy,R,R);gl.uniform1f(Ps.u.g,d*t*.045+d);const a=.62*E*(.85+.15*Math.sin(t*1.3+d));gl.uniform4f(Ps.u.k,a,a*.84,a*.56,0);gl.drawArrays(gl.TRIANGLE_STRIP,0,4)}
    arco(t,1140,330,760,215,-.06,.62,0,2.2,36,.95*E,0);arco(t,1160,300,620,120,.10,-.5,2.1,2.4,28,.8*E,0);arco(t,1120,400,860,300,.03,.43,4.0,1.7,24,.75*ss(.25,.8,E),0);arco(t,1180,250,520,170,-.2,-.72,5.2,1.6,20,.7*ss(.4,1,E),0);solta();
    for(const i of[0,3,6,9,1,4,7,10,2,5,8]){const s=sp[i+40],z=(s[0]+t*(.035+.035*s[1]))%1,L=i%3===0,x=L?700-250*z-60*s[2]:1560+330*z+80*(s[2]-.5),y=900-(L?250:400)*z*(.6+.6*s[3]),a=Math.sin(Math.PI*z)*.92*E*(L?livre(x+90)*.9:1);if(a>.01)poeira(i,x+Math.sin(t*.5+i)*14,y,200+190*z,a,t*.08*(i%2?1:-1)+i,q)}
    for(let i=0;i<13;i++){const s=sp[i+70],z=(s[0]+t*(.03+.05*s[1]))%1,x=620+1290*((s[2]+i*.37)%1)+Math.sin(z*5+i)*34,y=930-z*(520+300*s[3]),r=34+66*s[3]*s[3],a=Math.min(1,z*7,(1-z)*5)*ss(.05,.5,E*1.3-s[1]*.5)*livre(x+120);if(a>.01){usa(Ps,[tPe[i%4]]);liga(um,1);sprite(x,y,r,r,[1,.95,.9],a,t*(.25+s[1]*.5)*(i%2?1:-1)+i)}}};
  const naFrente=(t,E,q)=>{const A=alvo("ichigo",q),cx=A[2][1];for(let i=0;i<5;i++){const r=sp[i+90];faisca(t,i,cx-85+170*r[0],A[1][0]+40+90*r[1],cx-110+220*r[2],A[3][0]-20-80*r[3],9,.9*E,AZUL)}for(let i=5;i<8;i++){const r=sp[i+90];faisca(t,i,cx-60+120*r[0],A[0][0]+30,cx+30+110*r[2],A[0][0]-70-50*r[3],7,.7*E,AZUL)}
    for(const i of[0,3,6,1,4,7,2,5,8]){const s=sp[i+110],z=(s[0]+t*(.03+.03*s[1]))%1,x=560+1400*((i*.618+z*.16)%1),a=Math.sin(Math.PI*z)*.75*E*livre(x+60);if(a>.01)poeira(i+1,x,900-40*z-18*s[3],190+110*s[2],a,t*.05*(i%2?1:-1)+i*2,q)}
    arco(t,1170,800,700,74,-.04,.95,1,1.9,26,.7*E,1);arco(t,1150,690,640,92,.05,.78,3.7,1.6,18,.55*ss(.4,1,E),1);solta()};
  const FW=glc.width,FH=glc.height,fT=gl.createTexture(),fB=gl.createFramebuffer();gl.bindTexture(gl.TEXTURE_2D,fT);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,FW,FH,0,gl.RGBA,gl.UNSIGNED_BYTE,null);for(const[k,x]of[[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE],[gl.TEXTURE_MIN_FILTER,gl.NEAREST],[gl.TEXTURE_MAG_FILTER,gl.NEAREST]])gl.texParameteri(gl.TEXTURE_2D,k,x);gl.bindFramebuffer(gl.FRAMEBUFFER,fB);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,fT,0);gl.bindFramebuffer(gl.FRAMEBUFFER,null);
  const Pb=prog("attribute vec2 a;varying vec2 s;void main(){s=vec2(a.x/1920.,1.-a.y/1080.);"+POS+"}","varying vec2 s;uniform sampler2D t0;void main(){gl_FragColor=texture2D(t0,s);}");let fk=null,fq=0;
  /* what was only needed to prepare leaves the memory */
  for(const c of[ceu,ceu2,so1,so2,chao1,chao2,veu,dia,sol2,C2,KEY,BRI,...ped,...Object.values(P1),...Object.values(P2).flat(),...Object.values(aur),...Object.values(aurL)])if(c&&c.getContext)c.width=0;
  const vai={};let ta=null;
  return(tela,p0,t)=>{if(!glc.parentNode){tela.canvas.after(glc);tela.canvas.style.visibility='hidden'}
    /* the percentage arrives smoothly as well */
    const dt=ta===null||window.PARADO||window.DIRETO?99:Math.min(.1,Math.max(0,t-ta));ta=t;const ir=(k,x)=>{const a=vai[k]===undefined?x:vai[k];let r=a+(x-a)*(1-Math.exp(-dt*4.5));if(Math.abs(r-x)<.0004)r=x;return vai[k]=r};
    const p=ir("p",p0),q=ss(0,1,p),sa=1-ss(.2,.8,p);gl.viewport(0,0,FW,FH);gl.disable(gl.BLEND);OU=window.AZULFIM?0:ss(.68,1,p);const ch=p+"|"+OU,novo=fk!==ch||window.PARADO;fk=ch;gl.bindFramebuffer(gl.FRAMEBUFFER,fB);if(!novo){gl.enable(gl.SCISSOR_TEST);fq=(fq+1)%4;gl.scissor(0,Math.floor(fq*FH/4),FW,Math.ceil(FH/4)+1)}const F=Pf[q<=0?0:q>=1?2:1];usa(F,[tC1,tC2]);gl.uniform1f(F.u.T,t);if(F.u.q)gl.uniform1f(F.u.q,q);gl.uniform1f(F.u.ou,OU);liga(tela1,1);gl.drawArrays(gl.TRIANGLE_STRIP,0,4);
    gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);liga(um,1);if(q>0)pedaco(tS2,q,[920,0,395,335],[1315,0,605,660]);if(sa>0)pedaco(tS1,sa,[OX+1164,238,300,300]);
    if(q<1)pedaco(tG1,1,[0,820,W,260]);if(q>0)pedaco(tG2,q,[0,840,W,240],[1870,580,50,260]);
    gl.disable(gl.SCISSOR_TEST);gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.disable(gl.BLEND);usa(Pb,[fT]);liga(tela1,1);gl.drawArrays(gl.TRIANGLE_STRIP,0,4);gl.enable(gl.BLEND);liga(um,1);
    if(sa>0){usa(Ps,[tL]);const R=260+20*Math.sin(t*1.6);sprite(OX+1314,388,R,R,RGB("255,140,40"),.4*sa)}
    if(q<1)ped.forEach((c,i)=>{const[x,y]=PEDRA[i];usa(Ps,[tPd[i]]);sprite(OX+x+Math.sin(t*.37+i*2.1)*4,y+Math.sin(t*.8+i*1.3)*7,56,56,[1,1,1],1-q,Math.sin(t*.5+i*1.7)*.16)});
    const E=ss(.18,1,p);if(E>0)atras(t,E,q);
    for(const n of ordem){const f=ir(n,idx[n]<0||window.SO?p0:OTHER[idx[n]]),A=alvo(n,q),[m1,m2]=MARCA[n],pe=A[3][0],cx=A[2][1],k2=(A[3][0]-A[0][0])/(m2[3][0]-m2[0][0]),k1=(A[3][0]-A[0][0])/(m1[3][0]-m1[0][0]),topo=A[0][0]-(m2[0][0]-ALTO[n])*k2,yF=pe+60+(topo-70-pe-60)*f;
      const fonte=(y,M,k)=>{if(y<=A[0][0])return M[0][0]+(y-A[0][0])/k;for(let i=0;i<3;i++)if(y<=A[i+1][0])return M[i][0]+(M[i+1][0]-M[i][0])*(y-A[i][0])/(A[i+1][0]-A[i][0]);return M[3][0]+(y-A[3][0])/k};
      const parte=(P,ts,M,k,r,y0,y1,modo,pos)=>{const a=Math.max(0,Math.min(QY,Math.floor((fonte(Math.max(0,y0),M,k)+8)/LY))),b=Math.max(a,Math.min(QY,Math.ceil((fonte(Math.min(H,y1),M,k)+8)/LY))),n0=r.li[a],nn=r.li[b]-n0;if(nn<=0)return;usa(P,ts);liga(r,1);const u=P.u;gl.uniform2fv(u["A[0]"],A.flat());gl.uniform2fv(u["M[0]"],M.flat());gl.uniform1f(u.T,t);gl.uniform1f(u.yF,yF);gl.uniform1f(u.pe,pe);gl.uniform1f(u.k,k);gl.uniform1f(u.modo,modo);gl.uniform1f(u.f,f);pos(u);gl.drawArrays(gl.TRIANGLES,n0,nn)};
      const X=tP[n],br=.17+.08*Math.sin(t*2.3+cx)+.05*Math.sin(t*3.7+cx*.3),ex=0;
      if(f<1)parte(P1g,X.slice(0,3),m1,k1,redes[n+1],0,f>0?yF+112:H,0,u=>gl.uniform1f(u.o,Math.max(0,1-q*5)));
      if(f>0){const y0=f<1?yF-78:0;if(ex<1)parte(P2g,[X[3],X[5]],m2,k2,redes[n+2],y0,H,1,u=>{gl.uniform1f(u.br,br);gl.uniform1f(u.ex,1);gl.uniform1f(u.ou,OU);gl.uniform1f(u.az,n==="ichigo"?0:n==="luffy"?.4:1)});if(ex>0)parte(P2g,[X[4],X[5]],m2,k2,redes[n+2],y0,H,1,u=>{gl.uniform1f(u.br,br);gl.uniform1f(u.ex,ex)})}
      if(f>0){usa(Ps,[tL]);liga(um,1);const c0=RGB(cor[n][0]),c1=RGB(cor[n][1]);if(f<1){const pu=.8+.2*Math.sin(t*3.2+cx),am=Math.min(1,f*9,(1-f)*9);sprite(cx,yF,380,150,c0,.42*pu*am);sprite(cx,yF,260,48,c1,.3*pu*am)}
        const hh=pe-topo;for(let i=0;i<20;i++){const s=sp[(i+(cx0[n]))%150],z=(s[0]+t*(.12+s[1]*.24))%1,r=6+s[3]*12;centelha(cx+(s[2]-.5)*270*(1-z*.35)+Math.sin(t*1.8+i)*8,pe-z*hh*Math.min(1,f+.08),r,ordem.indexOf(n),Math.min(1,z*8)*(1-z)*.9*Math.min(1,f*4))}}}
    acende();if(E>0)naFrente(t,E,q);
    liga(um,1);pedaco(tV,1-.3*q+.3*OU,...(window.SEM_LADO?[]:[[0,0,720,905]]),[0,905,W,175])}}

return{outros:OTHER,abre(f){const a=new Image(),c=new Image(),vem=i=>new Promise((s,n)=>{i.onload=s;i.onerror=n}),ok=Promise.all([vem(a),vem(c)]);a.src="/cena/anime-1.png";c.src="/cena/anime-2.png";ok.then(()=>{window.ARTE=a;window.PRIME=c;const r=[[873,322,196,825,300,196],[394,512,140,246,425,176],[610,490,150,524,402,176],[1146,530,140,1131,440,170],[1355,536,160,1418,322,204]].map(x=>[[a,0],[c,3]].map(([im,o])=>{const k=document.createElement("canvas");k.width=k.height=168;const g=k.getContext("2d"),s=x[o+2];g.imageSmoothingQuality="high";g.drawImage(im,x[o]-s/2,x[o+1]-s/2,s,s,0,0,168,168);return k.toDataURL("image/jpeg",.9)}));setTimeout(()=>f(arte(),r),60)})}}})();

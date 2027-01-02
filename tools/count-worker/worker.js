/* PS4DM active users counter (Cloudflare Worker + one Durable Object).
 * The app says: "version, firmware, and the last DAY I was counted". There is no ID, and nothing here can tell two
 * consoles apart: only sums are stored. From that day the server knows whether this console is new today, this week
 * and this month, adds 1 where it is, and answers today's date for the app to keep.
 * The address of who calls is never stored; it stays in memory for up to an hour only to refuse floods.
 *   POST /p  {"v":"0.16.62","t":0,"fw":"13.04","last":"2026-12-30"} -> {"ok":true,"day":"2026-12-31"}
 *   GET  /   the panel; its numbers come from GET /n with "Authorization: Bearer <PANEL_KEY>" */
import { DurableObject } from "cloudflare:workers";

const PER_HOUR = 30;
const seen = new Map();
const HEAD = { "Content-Type": "application/json", "Cache-Control": "no-store" };
const reply = (status, obj) => new Response(JSON.stringify(obj), { status, headers: HEAD });

/* days in Brasília time (UTC-3), whatever the console's clock says */
export function today(ms) { return new Date(ms - 3 * 3600000).toISOString().slice(0, 10); }
export function monday(day) {
  const d = new Date(day + "T00:00:00Z");
  return new Date(d - ((d.getUTCDay() + 6) % 7) * 86400000).toISOString().slice(0, 10);
}
export function realDay(s) {
  if (typeof s !== "string" || !/^20\d\d-\d\d-\d\d$/.test(s)) return false;
  const d = new Date(s + "T00:00:00Z");
  return !isNaN(d) && d.toISOString().slice(0, 10) === s;
}
/* what to add 1 to: d day, w week, m month, f first time ever */
export function periods(last, day) {
  if (!realDay(last)) return [["d", day], ["w", monday(day)], ["m", day.slice(0, 7)], ["f", day]];
  const out = [];
  if (last < day) out.push(["d", day]);
  if (monday(last) < monday(day)) out.push(["w", monday(day)]);
  if (last.slice(0, 7) < day.slice(0, 7)) out.push(["m", day.slice(0, 7)]);
  return out;
}

export class Counter extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.sql = ctx.storage.sql;
    this.sql.exec("CREATE TABLE IF NOT EXISTS n(kind TEXT, period TEXT, test INTEGER, ver TEXT, fw TEXT, n INTEGER, " +
      "PRIMARY KEY(kind, period, test, ver, fw)) WITHOUT ROWID");
  }
  add(list, test, ver, fw) {
    for (const [kind, period] of list)
      this.sql.exec("INSERT INTO n VALUES(?,?,?,?,?,1) ON CONFLICT DO UPDATE SET n = n + 1", kind, period, test, ver, fw);
  }
  report(day) {
    const q = (s, ...a) => this.sql.exec(s, ...a).toArray();
    const since = new Date(new Date(day + "T00:00:00Z") - 29 * 86400000).toISOString().slice(0, 10);
    return {
      day, week: monday(day), month: day.slice(0, 7),
      days: q("SELECT period, test, SUM(n) n FROM n WHERE kind='d' AND period>=? GROUP BY period, test ORDER BY period DESC", since),
      weeks: q("SELECT period, test, SUM(n) n FROM n WHERE kind='w' GROUP BY period, test ORDER BY period DESC LIMIT 24"),
      months: q("SELECT period, test, SUM(n) n FROM n WHERE kind='m' GROUP BY period, test ORDER BY period DESC LIMIT 24"),
      first: q("SELECT test, SUM(n) n FROM n WHERE kind='f' GROUP BY test"),
      versions: q("SELECT ver k, test, SUM(n) n FROM n WHERE kind='w' AND period=? GROUP BY ver, test ORDER BY n DESC LIMIT 30", monday(day)),
      firmwares: q("SELECT fw k, test, SUM(n) n FROM n WHERE kind='w' AND period=? GROUP BY fw, test ORDER BY n DESC LIMIT 40", monday(day)),
    };
  }
}

function tooMany(ip, now) {
  if (seen.size > 5000) for (const [k, v] of seen) if (now - v.at > 3600000) seen.delete(k);
  if (seen.size > 20000) seen.clear();
  let s = seen.get(ip);
  if (!s || now - s.at > 3600000) seen.set(ip, s = { at: now, n: 0 });
  return ++s.n > PER_HOUR;
}

async function sameKey(a, b) {
  const h = async (s) => new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s)));
  const x = await h(a), y = await h(b);
  let d = 0;
  for (let i = 0; i < x.length; i++) d |= x[i] ^ y[i];
  return d === 0;
}

export default {
  async fetch(req, env) {
    const path = new URL(req.url).pathname, now = Date.now();
    const box = () => env.COUNTER.get(env.COUNTER.idFromName("all"));
    if (req.method === "GET" && path === "/")
      return new Response(PANEL, { headers: { "Content-Type": "text/html; charset=utf-8", "Cache-Control": "no-store", "Referrer-Policy": "no-referrer", "X-Robots-Tag": "noindex", "X-Frame-Options": "DENY" } });
    if (path !== "/p" && path !== "/n") return reply(404, { ok: false, error: "not found" });
    if (tooMany(req.headers.get("CF-Connecting-IP") || "?", now)) return reply(429, { ok: false, error: "too many" });
    if (req.method === "GET" && path === "/n") {
      const given = (req.headers.get("Authorization") || "").replace(/^Bearer /, "");
      if (!env.PANEL_KEY || !(await sameKey(given, env.PANEL_KEY))) return reply(401, { ok: false, error: "wrong key" });
      return reply(200, await box().report(today(now)));
    }
    if (req.method !== "POST" || path !== "/p") return reply(405, { ok: false, error: "method" });
    if (+(req.headers.get("Content-Length") || 0) > 300) return reply(413, { ok: false, error: "too big" });
    const raw = await req.text();
    let r;
    try { r = raw.length <= 300 ? JSON.parse(raw) : null; } catch (e) { r = null; }
    if (!r || typeof r.v !== "string" || !/^\d{1,2}\.\d{1,3}\.\d{1,3}$/.test(r.v)) return reply(400, { ok: false, error: "not PS4DM" });
    const fw = typeof r.fw === "string" && /^\d{1,2}\.\d\d$/.test(r.fw) ? r.fw : "?";
    const day = today(now), list = periods(r.last, day);
    if (list.length) await box().add(list, r.t ? 1 : 0, r.v, fw);
    return reply(200, { ok: true, day });
  },
};

const PANEL = `<!doctype html><html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#060b1d">
<title>PS4DM: usuários ativos</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 512 512'%3E%3Crect width='512' height='512' rx='120' fill='%236a93ff'/%3E%3Cpath d='M232 92h48v158h114L256 392 118 250h114zM108 420h296v32H108z' fill='%23fff'/%3E%3C/svg%3E">
<style>
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;min-height:100vh;background:#060b1d;color:#fff;font:16px/1.45 "Segoe UI Variable Text","Segoe UI",system-ui,sans-serif}
.bg,.grid{position:fixed;inset:0;z-index:-1;pointer-events:none}
.bg{background:radial-gradient(900px 560px at 50% 12%,rgba(88,130,255,.34),transparent 70%),radial-gradient(700px 500px at 8% 100%,rgba(56,189,248,.2),transparent 70%),radial-gradient(800px 500px at 95% 0%,rgba(139,92,246,.28),transparent 70%),linear-gradient(180deg,#0a1230,#060b1d)}
.grid{background-image:linear-gradient(rgba(255,255,255,.04) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.04) 1px,transparent 1px);background-size:56px 56px;-webkit-mask-image:radial-gradient(900px 620px at 50% 18%,#000,transparent 78%);mask-image:radial-gradient(900px 620px at 50% 18%,#000,transparent 78%)}
main{max-width:1040px;margin:auto;padding:28px 20px 40px}
header{display:flex;align-items:center;gap:16px;flex-wrap:wrap;margin-bottom:26px}
.logo{width:64px;height:64px;border-radius:16px;background:linear-gradient(135deg,#4cc3ff,#8b6bff);box-shadow:0 12px 40px rgba(79,140,255,.6),inset 0 0 0 1px rgba(255,255,255,.2);flex:none}
.logo svg{width:100%;height:100%;display:block}
h1{margin:0;font-size:28px;line-height:1.15;letter-spacing:-.5px}
h1 span{background:linear-gradient(90deg,#4cc3ff,#9a8bff);-webkit-background-clip:text;background-clip:text;color:transparent}
.sub,.note{color:#a9b8e8}.sub{margin:3px 0 0}.ht{flex:1;min-width:220px}.note{font-size:14px;margin:14px 0 0}
.seg{display:inline-flex;padding:4px;gap:4px;border-radius:14px;background:rgba(10,18,48,.7);border:1px solid rgba(140,165,255,.22)}
button{font:inherit;color:#c9d4f5;background:none;border:0;border-radius:10px;padding:8px 16px;min-height:40px;cursor:pointer}
button:hover{color:#fff}button:focus-visible,input:focus-visible,.col:focus-visible{outline:2px solid #7cd0ff;outline-offset:2px}
.seg button[aria-pressed=true],.go{color:#fff;font-weight:600;background:linear-gradient(90deg,#2374d8,#6a52e0);box-shadow:0 4px 20px rgba(90,120,255,.5)}
.card{position:relative;border-radius:20px;padding:20px;background:linear-gradient(160deg,rgba(70,100,200,.26),rgba(16,26,64,.62) 55%);border:1px solid rgba(140,165,255,.2);box-shadow:0 18px 50px rgba(0,4,24,.5),inset 0 1px 0 rgba(255,255,255,.1)}
.tiles{display:grid;grid-template-columns:repeat(4,1fr);gap:14px;margin-bottom:14px}
.tile{overflow:hidden}.tile:after{content:"";position:absolute;right:-50px;top:-60px;width:150px;height:150px;border-radius:50%;background:radial-gradient(circle,rgba(100,160,255,.38),transparent 70%)}
.tile p{margin:0;color:#c9d4f5}.tile b{display:block;font-size:44px;line-height:1.15;font-weight:700;letter-spacing:-1px;text-shadow:0 0 28px rgba(106,168,255,.65)}.tile small{color:#a9b8e8;font-size:14px}
.tile.main{background:linear-gradient(135deg,#1d66c9,#5b43cf);border-color:rgba(190,210,255,.45)}.tile.main p,.tile.main small{color:#eef3ff}
.row{display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap;margin-bottom:16px}h2{font-size:19px;margin:0}
.plot{position:relative;height:230px;margin:14px 0 0 44px}
.gl{position:absolute;left:0;right:0;border-top:1px solid rgba(160,180,255,.14)}.gl span{position:absolute;right:100%;margin-right:10px;top:-10px;font-size:13px;color:#a9b8e8;font-variant-numeric:tabular-nums}
.cols{position:absolute;inset:0;display:flex}.col{flex:1;display:flex;align-items:flex-end;justify-content:center;padding:0 1px;border-radius:6px;min-width:0}
.col i{display:block;width:100%;max-width:24px;min-height:2px;border-radius:4px 4px 0 0;background:linear-gradient(180deg,#5cc8ff,#5a78ff);box-shadow:0 0 16px rgba(90,150,255,.45);transform-origin:bottom;animation:up .7s cubic-bezier(.2,.8,.2,1) both}
.col.z i{background:rgba(160,180,255,.3);box-shadow:none}.col:hover,.col:focus{background:rgba(140,165,255,.13)}
.xs{display:flex;margin:8px 0 0 44px;height:20px;font-size:13px;color:#a9b8e8}.xs span{flex:1;min-width:0;display:flex;justify-content:center;white-space:nowrap}
.tip{position:absolute;z-index:2;pointer-events:none;transform:translate(-50%,-100%);padding:7px 12px;border-radius:10px;background:#0b1538;border:1px solid rgba(140,175,255,.5);box-shadow:0 8px 26px rgba(0,0,0,.5);white-space:nowrap;font-size:14px;color:#c9d4f5}.tip b{color:#fff;font-size:17px;margin-right:6px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin-top:14px}
.hb{margin:0 0 14px}.hb div{display:flex;justify-content:space-between;gap:10px;margin-bottom:5px}.hb span{color:#c9d4f5}.hb em{font-style:normal;font-weight:600;font-variant-numeric:tabular-nums}.hb em small{color:#a9b8e8;font-weight:400;margin-left:8px;font-size:14px}
.hb u{display:block;height:10px;border-radius:5px;background:rgba(140,165,255,.13);text-decoration:none}.hb i{display:block;height:100%;min-width:4px;border-radius:0 5px 5px 0;background:linear-gradient(90deg,#5a78ff,#5cc8ff);box-shadow:0 0 14px rgba(90,150,255,.5);transform-origin:left;animation:side .7s cubic-bezier(.2,.8,.2,1) both}
.empty{color:#a9b8e8;text-align:center;padding:26px 10px;margin:0}
details{margin-top:16px}summary{cursor:pointer;color:#a9c4ff;padding:6px 0}table{width:100%;border-collapse:collapse;margin-top:6px}th,td{text-align:right;padding:8px 4px;border-bottom:1px solid rgba(140,165,255,.16);font-variant-numeric:tabular-nums}th:first-child,td:first-child{text-align:left}th{color:#a9b8e8;font-weight:500}
.login{max-width:420px;margin:12vh auto 0;text-align:center;padding:34px 26px}.login .logo{width:96px;height:96px;border-radius:24px;margin:0 auto 20px}.login label{display:block;margin:10px 0 14px;color:#c9d4f5}
input{width:100%;font:inherit;padding:13px 14px;border-radius:12px;border:1px solid rgba(140,165,255,.4);background:rgba(6,11,29,.7);color:#fff;margin-bottom:12px}.go{width:100%;min-height:48px}
footer{text-align:center;color:#a9b8e8;margin-top:30px;padding-top:20px;border-top:1px solid;border-image:linear-gradient(90deg,transparent,rgba(255,255,255,.3),transparent) 1}footer b{color:#fff;font-weight:600}
@keyframes up{from{transform:scaleY(0)}}@keyframes side{from{transform:scaleX(0)}}
@media(max-width:760px){main{padding:20px 14px 32px}.tiles{grid-template-columns:1fr 1fr;gap:10px}.two{grid-template-columns:1fr}.card{padding:16px}.tile b{font-size:36px}.logo{width:54px;height:54px}h1{font-size:23px}.plot{height:200px;margin-left:34px}.xs{margin-left:34px}header .seg{width:100%}header .seg button{flex:1}}
@media(prefers-reduced-motion:reduce){*{animation:none!important}}
</style></head><body><div class="bg"></div><div class="grid"></div><main>
<template id="logo"><div class="logo"><svg viewBox="0 0 512 512" aria-hidden="true"><rect x="232" y="92" width="48" height="170" rx="12" fill="#fff"/><path d="M118 250h276L256 392z" fill="#fff"/><rect x="108" y="420" width="296" height="32" rx="16" fill="#fff"/></svg></div></template>
<div id="o"><p class="empty">Carregando…</p></div><footer>Criado por <b>@KelvinRies_</b></footer></main><script>
const o=document.getElementById("o"),E=(t,c,x,p)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;if(p)p.appendChild(e);return e};
const logo=p=>p.appendChild(document.getElementById("logo").content.cloneNode(true));
const N=x=>Number(x||0).toLocaleString("pt-BR"),D=s=>s.split("-").reverse().join("/"),DM=s=>D(s).slice(0,5);
const MES=["jan","fev","mar","abr","mai","jun","jul","ago","set","out","nov","dez"],MY=s=>MES[+s.slice(5,7)-1]+"/"+s.slice(2,4);
const back=(day,n)=>new Date(new Date(day+"T00:00:00Z")-n*86400000).toISOString().slice(0,10);
const backM=(m,n)=>{const q=+m.slice(0,4)*12+ +m.slice(5,7)-1-n;return Math.floor(q/12)+"-"+String(q%12+1).padStart(2,"0")};
let key="",data=null,test=null,view="days",at="",msg="";
const save=()=>{try{localStorage.setItem("k",key)}catch(e){}};
try{key=localStorage.getItem("k")||""}catch(e){}
if(location.hash.length>1){key=location.hash.slice(1);save();history.replaceState(null,"","/")}
const sum=(a,k)=>a.filter(x=>!!x.test===test&&(k==null||x.period===k)).reduce((s,x)=>s+x.n,0);
function ask(m){data=null;o.textContent="";const f=E("form","card login",null,o);logo(f);const h=E("h1",null,"Usuários ",f);E("span",null,"ativos",h);
const l=E("label",null,m,f);l.htmlFor="key";const i=E("input",null,null,f);i.id="key";i.type="password";i.autocomplete="current-password";E("button","go","Abrir",f);
f.onsubmit=e=>{e.preventDefault();key=i.value.trim();save();load()}}
function seg(p,label,items,now,pick){const s=E("div","seg",null,p);s.setAttribute("role","group");s.setAttribute("aria-label",label);
for(const [v,t] of items){const b=E("button",null,t,s);b.type="button";b.setAttribute("aria-pressed",v===now);b.onclick=()=>pick(v)}}
function scaleTop(max){if(max<=4)return 4;const p=Math.pow(10,Math.floor(Math.log10(max)));for(const k of [1,2,4,6,8,10])if(k*p>=max&&k*p%4===0)return k*p;return Math.ceil(max/4)*4}
function series(){const d=data;if(view==="days")return Array.from({length:30},(_,i)=>back(d.day,29-i)).map(k=>[k,sum(d.days,k),DM(k),D(k)]);
if(view==="weeks")return Array.from({length:12},(_,i)=>back(d.week,(11-i)*7)).map(k=>[k,sum(d.weeks,k),DM(k),"Semana de "+D(k)]);
return Array.from({length:12},(_,i)=>backM(d.month,11-i)).map(k=>[k,sum(d.months,k),MY(k),MY(k)])}
function chart(p){const c=E("section","card",null,p),r=E("div","row",null,c);E("h2",null,"Consoles ativos",r);
seg(r,"Período",[["days","Dia"],["weeks","Semana"],["months","Mês"]],view,v=>{view=v;draw()});
const s=series(),t=scaleTop(Math.max(...s.map(x=>x[1]))),pl=E("div","plot",null,c);
for(let i=0;i<=4;i++){const g=E("div","gl",null,pl);g.style.bottom=i*25+"%";E("span",null,N(t*i/4),g)}
const cs=E("div","cols",null,pl),xs=E("div","xs",null,c),tip=E("div","tip",null,pl);tip.hidden=true;const step=innerWidth<760?(view==="days"?7:3):(view==="days"?5:1);
s.forEach((x,i)=>{const q=E("div","col"+(x[1]?"":" z"),null,cs),b=E("i",null,null,q);q.tabIndex=0;q.setAttribute("role","img");q.setAttribute("aria-label",x[3]+": "+N(x[1]));b.style.height=x[1]/t*100+"%";b.style.animationDelay=i*12+"ms";
const on=()=>{tip.textContent="";E("b",null,N(x[1]),tip);tip.append(x[3]);tip.hidden=false;const w=tip.offsetWidth/2,m=q.offsetLeft+q.offsetWidth/2;tip.style.left=Math.max(w-30,Math.min(pl.clientWidth-w,m))+"px";tip.style.top=Math.max(20,pl.clientHeight*(1-x[1]/t)-8)+"px"};
q.onmouseenter=q.onfocus=q.onclick=on;q.onmouseleave=q.onblur=()=>{tip.hidden=true};
E("span",null,(s.length-1-i)%step===0?x[2]:"",xs)});
const de=E("details",null,null,c);E("summary",null,"Ver em tabela",de);const tb=E("table",null,null,de),h=E("tr",null,null,tb);E("th",null,"Período",h);E("th",null,"Consoles",h);
for(const x of s.slice().reverse()){const l=E("tr",null,null,tb);E("td",null,x[3],l);E("td",null,N(x[1]),l)}}
function bars(p,title,rows,f){const c=E("section","card",null,p),r=E("div","row",null,c);E("h2",null,title,r);E("span","sub","esta semana",r);
const a=rows.filter(x=>!!x.test===test).sort((x,y)=>y.n-x.n),all=a.reduce((s,x)=>s+x.n,0);if(!a.length){E("p","empty","Nada ainda.",c);return}
const show=a.slice(0,8),rest=a.slice(8).reduce((s,x)=>s+x.n,0);if(rest)show.push({k:"Outros",n:rest});const m=Math.max(...show.map(x=>x.n));
for(const x of show){const h=E("div","hb",null,c),l=E("div",null,null,h);E("span",null,f(x.k),l);const e=E("em",null,N(x.n),l);E("small",null,Math.round(x.n/all*100)+"%",e);E("i",null,null,E("u",null,null,h)).style.width=x.n/m*100+"%"}}
function draw(){const d=data;o.textContent="";const h=E("header",null,null,o);logo(h);const ht=E("div","ht",null,h),h1=E("h1",null,"Usuários ",ht);E("span",null,"ativos",h1);E("p","sub",msg||"Atualizado às "+at,ht);
seg(h,"Versão do app",[[false,"Oficial"],[true,"Teste"]],test,v=>{test=v;draw()});
const g=E("div","tiles",null,o);
for(const [n,v,s] of [["Hoje",sum(d.days,d.day),"Ontem: "+N(sum(d.days,back(d.day,1)))],["Esta semana",sum(d.weeks,d.week),"Anterior: "+N(sum(d.weeks,back(d.week,7)))],["Este mês",sum(d.months,d.month),"Anterior: "+N(sum(d.months,backM(d.month,1)))],["Total",sum(d.first),"Consoles já vistos"]]){const c=E("div","card tile"+(n==="Hoje"?" main":""),null,g);E("p",null,n,c);E("b",null,N(v),c);E("small",null,s,c)}
chart(o);const w=E("div","two",null,o);bars(w,"Versões",d.versions,k=>k);bars(w,"Firmwares",d.firmwares,k=>k==="?"?"Não informado":k);
E("p","note","Cada PS4 conta uma vez por dia, por semana e por mês. A semana começa na segunda-feira.",o)}
function fail(m){if(data){msg=m;draw()}else{o.textContent="";E("p","empty",m,o)}}
async function load(){if(!key)return ask("Digite a chave do painel");let r,d;try{r=await fetch("/n",{headers:{Authorization:"Bearer "+key}});if(r.ok)d=await r.json()}catch(e){return fail("Sem conexão. Recarregue a página.")}
if(r.status===401)return ask("Chave errada. Tente de novo.");if(!r.ok)return fail("Erro "+r.status+". Tente mais tarde.");
data=d;msg="";at=new Date().toLocaleTimeString("pt-BR",{hour:"2-digit",minute:"2-digit"});if(test===null)test=!d.first.some(x=>!x.test)&&d.first.some(x=>x.test);draw()}
load();setInterval(()=>{if(data&&!document.hidden)load()},600000);
</script></body></html>`;

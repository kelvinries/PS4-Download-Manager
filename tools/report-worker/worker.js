/* PS4DM "Send report" relay (Cloudflare Worker).
 * The PS4DM page posts a report here; this turns it into an issue in a PRIVATE GitHub repository.
 * The GitHub token lives only here, as the secret GH_TOKEN; the app never carries one.
 * Settings: GH_TOKEN (secret, fine-grained, Issues read/write on that one repository), GH_REPO (e.g. owner/repo). */

const MAX_BODY = 160 * 1024;     /* bytes accepted from the page */
const MAX_LOG = 26000;           /* characters kept from each log (a GitHub issue holds 65536) */
const PER_HOUR = 6;              /* reports per address per hour */
const seen = new Map();          /* address -> times; per Worker instance, a speed bump, not a wall */

const CORS = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Methods": "POST, OPTIONS",
  "Access-Control-Allow-Headers": "Content-Type",
  "Access-Control-Max-Age": "86400",
};

function reply(status, obj) {
  return new Response(JSON.stringify(obj), { status, headers: { "Content-Type": "application/json", ...CORS } });
}

/* The same cleaning the page does, again here: links keep the host and the file name only,
 * addresses outside a home network are hidden, and anything that looks like a secret goes */
function clean(text) {
  return String(text || "")
    .replace(/\b(https?):\/\/([^\s\/"'<>?#]+)([^\s"'<>]*)/gi, function (_, sch, host, rest) {
      const path = rest.split(/[?#]/)[0];
      const file = path.split("/").filter(Boolean).pop() || "";
      return sch + "://" + host.replace(/^[^@]*@/, "") + (file ? "/…/" + file : "/");
    })
    .replace(/\b(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})\b/g, function (ip, a, b) {
      a = +a; b = +b;
      const home = a === 10 || a === 127 || (a === 192 && b === 168) || (a === 172 && b >= 16 && b <= 31) || a === 0;
      return home ? ip : "x.x.x.x";
    })
    .replace(/\b(Basic|Bearer)\s+[A-Za-z0-9+\/=._\-]+/g, "$1 [removed]")
    .replace(/(authorization|cookie|password|passwd|token|apikey|api_key|key)\s*[:=]\s*\S+/gi, "$1=[removed]")
    .replace(/\b[A-Za-z0-9_\-]{32,}\b/g, "[removed]");
}

function tail(text, n) {
  text = clean(text);
  if (text.length <= n) return text;
  const cut = text.slice(-n);
  return "[… " + (text.length - n) + " characters before this were left out]\n" + cut.slice(cut.indexOf("\n") + 1);
}

function fence(text) { return "```text\n" + String(text).replace(/```/g, "'''") + "\n```"; }

function oneLine(s, n) { return clean(s).replace(/\s+/g, " ").trim().slice(0, n); }

export default {
  async fetch(req, env) {
    if (req.method === "OPTIONS") return new Response(null, { status: 204, headers: CORS });
    const url = new URL(req.url);
    if (req.method === "GET" && url.pathname === "/") return reply(200, { ok: true, service: "ps4dm-report" });
    if (req.method !== "POST" || (url.pathname !== "/e" && url.pathname !== "/report")) /* "/report" kept for 0.0.71 */ return reply(404, { ok: false, error: "not found" });

    const ip = req.headers.get("CF-Connecting-IP") || "?";
    const now = Date.now(), times = (seen.get(ip) || []).filter(function (t) { return now - t < 3600000; });
    if (times.length >= PER_HOUR) return reply(429, { ok: false, error: "too many reports; try again in an hour" });

    const raw = await req.text();
    if (raw.length > MAX_BODY) return reply(413, { ok: false, error: "report too big" });
    let r;
    try { r = JSON.parse(raw); } catch (e) { return reply(400, { ok: false, error: "not JSON" }); }
    if (!r || r.kind !== "ps4dm-report" || typeof r.version !== "string" || !/^\d+\.\d+\.\d+/.test(r.version))
      return reply(400, { ok: false, error: "not a PS4DM report" });

    const info = clean(r.info).slice(0, 4000);
    const note = clean(r.note).slice(0, 2000);
    /* 0.16.56: optional contact (X @ or e-mail) for an answer; shown in code so "@name" pings nobody on GitHub */
    const contact = String(r.contact || "").replace(/[\u0000-\u001f`<>|\[\]]/g, " ").replace(/\s+/g, " ").trim().slice(0, 100);
    const fw = (info.match(/Firmware:\s*([\d.]+)/i) || [])[1] || "";
    const model = (info.match(/console:\s*(PS4 Pro|PS4)/i) || [])[1] || "";
    const title = (contact ? "📩 " : "") + "Relatório " + oneLine(r.version, 20) + (r.test ? " (teste)" : "") + (fw ? " · " + oneLine(fw, 10) : "") + (model ? " · " + model : "") +
      (note ? " · " + oneLine(note, 60) : "");
    const body = [
      "**O que aconteceu:** " + (note || "_(não escreveu)_"),
      "",
      "**Contato para resposta:** " + (contact ? "`" + contact + "`" : "_(anônimo)_"),
      "",
      "**Versão:** " + oneLine(r.version, 30) + (r.test ? " (PS4DM Teste)" : "") + " · **Idioma da página:** " + oneLine(r.lang, 10),
      "",
      "### Este PS4",
      fence(info || "(sem informações)"),
      "<details><summary>Log do app (ps4dm.txt)</summary>\n\n" + fence(tail(r.app_log, MAX_LOG)) + "\n</details>",
      "<details><summary>Log do daemon (daemon.txt)</summary>\n\n" + fence(tail(r.daemon_log, MAX_LOG)) + "\n</details>",
      "",
      "_Enviado pelo botão \"Enviar relatório\" da página do PS4DM. Links e endereços de fora da rede de casa foram limpos._",
    ].join("\n");

    const gh = await fetch("https://api.github.com/repos/" + env.GH_REPO + "/issues", {
      method: "POST",
      headers: {
        "Authorization": "Bearer " + env.GH_TOKEN,
        "Accept": "application/vnd.github+json",
        "User-Agent": "ps4dm-report-relay",
        "Content-Type": "application/json",
      },
      body: JSON.stringify({ title: title, body: body }),
    });
    if (!gh.ok) return reply(502, { ok: false, error: "GitHub answered " + gh.status });
    const issue = await gh.json();
    times.push(now); seen.set(ip, times);
    return reply(200, { ok: true, number: issue.number });
  },
};

/* The browser extension in a real Chromium: a download started in the browser is cancelled there and the PS4 app
 * downloads it, with the cookie, the referer and the browser's user agent.
 *   node tests/ext_e2e.js extension build/host/ps4dm_host */
const { chromium } = require("playwright");
const http = require("http"), fs = require("fs"), os = require("os"), path = require("path"), cp = require("child_process");
const ext = path.resolve(process.argv[2] || "extension"), bin = path.resolve(process.argv[3] || "build/host/ps4dm_host");
let fail = 0;
const want = function (what, got, exp) { const ok = got === exp; if (!ok) fail = 1; console.log((ok ? "  ok: " : "  FAIL: ") + what + (ok ? "" : " (got " + JSON.stringify(got) + ", wanted " + JSON.stringify(exp) + ")")); };
const sleep = function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); };

const body = Buffer.alloc(3 * 1024 * 1024, 7);
const seen = [];
const site = http.createServer(function (q, r) {
  if (q.url === "/p.html") {
    r.writeHead(200, { "Content-Type": "text/html", "Set-Cookie": "sess=abc123; Path=/" });
    r.end('<a id="d" href="/f.bin">download</a>');
  } else if (q.url === "/f.bin") {
    seen.push({ cookie: q.headers.cookie || "", referer: q.headers.referer || "", ua: q.headers["user-agent"] || "", range: q.headers.range || "" });
    const m = /bytes=(\d+)-(\d*)/.exec(q.headers.range || "");
    const h = { "Content-Disposition": 'attachment; filename="fromsite.bin"', "Content-Type": "application/octet-stream", "Accept-Ranges": "bytes" };
    if (m) {
      const a = +m[1], b = m[2] ? +m[2] : body.length - 1;
      r.writeHead(206, Object.assign(h, { "Content-Range": "bytes " + a + "-" + b + "/" + body.length, "Content-Length": b - a + 1 }));
      r.end(body.subarray(a, b + 1));
    } else { r.writeHead(200, Object.assign(h, { "Content-Length": body.length })); r.end(body); }
  } else { r.writeHead(404); r.end(); }
});

(async function () {
  await new Promise(function (r) { site.listen(9100, "127.0.0.1", r); });
  const home = fs.mkdtempSync(path.join(os.tmpdir(), "ps4ext-")), dest = path.join(home, "dest");
  fs.mkdirSync(dest, { recursive: true });
  const app = cp.spawn(bin, [], { env: Object.assign({}, process.env, { PS4DM_HOME: home, PS4DM_TEST_PIN: "1234" }), stdio: "ignore" });
  await sleep(2000);
  const ctx = await chromium.launchPersistentContext(fs.mkdtempSync(path.join(os.tmpdir(), "ps4ext-ud-")), {
    channel: "chromium", headless: true, args: ["--disable-extensions-except=" + ext, "--load-extension=" + ext],
  });
  let sw = ctx.serviceWorkers()[0] || await ctx.waitForEvent("serviceworker", { timeout: 15000 });
  want("the extension loaded", /chrome-extension:\/\//.test(sw.url()), true);
  const setCfg = function (o) { return sw.evaluate(function (o) { return chrome.storage.local.set(o); }, o); };
  const list = function () { return cp.execSync("curl -s -u :1234 http://127.0.0.1:8130/api/state").toString(); };
  const clickDownload = async function () {
    const p = await ctx.newPage();
    await p.goto("http://127.0.0.1:9100/p.html");
    await p.evaluate(function () { document.getElementById("d").click(); });
    await sleep(1500);
    await p.close();
  };

  /* off: the browser keeps its download */
  await setCfg({ addr: "http://127.0.0.1:8130", code: "1234", dir: dest, mode: "off" });
  await clickDownload();
  want("mode off: nothing is sent to the PS4", (JSON.parse(list()).downloads || []).length, 0);

  /* on, wrong code: refused, the download stays in the browser */
  await setCfg({ code: "0000", mode: "on" });
  await clickDownload();
  want("wrong code: nothing is sent", (JSON.parse(list()).downloads || []).length, 0);

  /* on, right code */
  seen.length = 0;
  await setCfg({ code: "1234", mode: "on", after: true, after_del: true, after_pw: "segredo" });
  await clickDownload();
  for (let i = 0; i < 30 && !fs.existsSync(path.join(dest, "fromsite.bin")); i++) await sleep(500);
  const f = path.join(dest, "fromsite.bin");
  want("mode on: the PS4 app downloaded the file", fs.existsSync(f) && fs.statSync(f).size, body.length);
  const ps4 = seen.filter(function (s) { return s.range; }); /* the browser asks for the whole file; the PS4 app asks for ranges */
  want("the PS4 app asked for the file in ranges", ps4.length > 0, true);
  want("the PS4 app sent the browser's cookie", ps4.every(function (s) { return /sess=abc123/.test(s.cookie); }), true);
  want("the PS4 app sent the page as referer", ps4.every(function (s) { return /127\.0\.0\.1:9100\/p\.html/.test(s.referer); }), true);
  want("the PS4 app sent the browser's user agent", ps4.every(function (s) { return /Chrome/.test(s.ua); }), true);
  /* 1.2.0: "when done: extract and install" went with it (the file is not an archive, so it is only marked) */
  const sent = (JSON.parse(list()).downloads || [])[0] || {};
  want("the download came with 'extract and install'", sent.after, 1);
  /* the two earlier clicks (mode off, wrong code) finished in the browser; the one that was sent did not */
  want("the browser's own download of the sent one was cancelled", (await sw.evaluate(function () { return chrome.downloads.search({ state: "complete" }); })).length, 2);

  await ctx.close(); app.kill(); site.close();
  console.log(fail ? "ext_e2e: FAILED" : "ext_e2e: all good");
  process.exit(fail);
})().catch(function (e) { console.log("ext_e2e: error", e.message); process.exit(1); });

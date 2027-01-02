/* node test.mjs <base url> <key>: the counter's rules, then the running service (wrangler dev) */
import { readFileSync, writeFileSync, mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
const src = readFileSync(new URL("worker.js", import.meta.url), "utf8").replace(/^import .*cloudflare:workers.*$/m, "class DurableObject {}");
const f = mkdtempSync(tmpdir() + "/cw-") + "/w.mjs"; writeFileSync(f, src);
const { periods, monday, today, realDay } = await import(f);
let bad = 0, good = 0;
const eq = (n, a, b) => { if (JSON.stringify(a) === JSON.stringify(b)) good++; else { bad++; console.log("FAIL", n, JSON.stringify(a), "wanted", JSON.stringify(b)); } };
const k = (l, d) => periods(l, d).map((x) => x[0]).join("");
eq("monday", monday("2026-12-31"), "2026-12-28"); eq("sunday", monday("2027-01-03"), "2026-12-28");
eq("Brasilia day", today(Date.parse("2027-01-01T02:59:00Z")), "2026-12-31");
eq("first", k("", "2026-12-31"), "dwmf"); eq("same day", k("2026-12-31", "2026-12-31"), "");
eq("next day, same week", k("2026-12-30", "2026-12-31"), "d"); eq("new month, same week", k("2026-12-31", "2027-01-01"), "dm");
eq("new week, same month", k("2026-12-27", "2026-12-28"), "dw"); eq("long away", k("2026-10-01", "2026-12-31"), "dwm");
eq("future day", k("2027-05-01", "2026-12-31"), ""); eq("not a day", realDay("2026-02-31"), false);
const [base, key] = process.argv.slice(2);
if (base) {
  const send = async (o, raw) => { const r = await fetch(base + "/p", { method: "POST", body: raw ?? JSON.stringify(o) }); return [r.status, await r.json()]; };
  const read = async (x) => fetch(base + "/n", { headers: { Authorization: "Bearer " + x } });
  eq("no key", (await read("")).status, 401); eq("wrong key", (await read("nope")).status, 401);
  const [s, a] = await send({ v: "0.16.62", t: 0, fw: "13.04", last: "" }); eq("first", [s, a.ok], [200, true]);
  await send({ v: "0.16.62", t: 0, fw: "13.04", last: a.day });
  await Promise.all([1, 2, 3, 4, 5].map(() => send({ v: "0.16.62", t: 0, fw: "9.00", last: "" })));
  await send({ v: "0.0.138", t: 1, fw: "<b>", last: "" });
  eq("junk", (await send(null, "x"))[0], 400); eq("bad version", (await send({ v: "1' OR" }))[0], 400);
  eq("big", (await send(null, "x".repeat(400)))[0] >= 400, true);
  const d = await (await read(key)).json(), sum = (l, t) => l.filter((x) => !!x.test === t).reduce((q, x) => q + x.n, 0);
  for (const n of ["days", "weeks", "months", "first"]) eq(n, [sum(d[n], false), sum(d[n], true)], [6, 1]);
  eq("firmwares", d.firmwares.map((x) => x.k + x.n).sort(), ["13.041", "9.005", "?1"]);
  let last = 0; for (let i = 0; i < 30; i++) last = (await send({ v: "0.16.62", last: a.day }))[0];
  eq("flood refused", last, 429);
}
console.log("count-worker:", good, "ok,", bad, "failed"); process.exit(bad ? 1 : 0);

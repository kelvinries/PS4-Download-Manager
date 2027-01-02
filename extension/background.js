importScripts("common.js");

function badge(mode) {
  chrome.action.setBadgeText({ text: mode === "on" ? "PS4" : "" });
  chrome.action.setBadgeBackgroundColor({ color: "#2563eb" });
  chrome.action.setTitle({ title: mode === "on" ? TXT.on : TXT.off });
}

/* 1.1.1: one notification per kind, replaced in place, so failures never pile up on the screen */
function say(title, message, id) {
  const opt = { type: "basic", iconUrl: "icon128.png", title, message: message || "", priority: 0 };
  if (id) chrome.notifications.clear(id, function () { chrome.notifications.create(id, opt); });
  else chrome.notifications.create(opt);
}

/* 1.1.1: after a failure the PS4 is not asked again for a minute; downloads in that time wait paused, under the same single notice */
let downUntil = 0, waiting = 0;
function markDown() { downUntil = Date.now() + 60000; }
function markUp() { downUntil = 0; waiting = 0; }
function failMsg(e) {
  waiting++;
  const more = waiting > 1 ? " " + tr("(" + waiting + " downloads esperando)", "(" + waiting + " downloads waiting)", "(" + waiting + " indirme bekliyor)") : "";
  return e.message + more;
}

chrome.runtime.onInstalled.addListener(async function () {
  chrome.contextMenus.create({ id: "ps4", title: TXT.menu, contexts: ["link"] });
  badge((await getCfg()).mode);
});
chrome.runtime.onStartup.addListener(async function () { badge((await getCfg()).mode); });
chrome.storage.onChanged.addListener(async function () { badge((await getCfg()).mode); });

chrome.contextMenus.onClicked.addListener(async function (info, tab) {
  if (info.menuItemId !== "ps4" || !info.linkUrl) return;
  try {
    await sendToPs4(info.linkUrl, info.pageUrl || (tab && tab.url) || "");
    markUp();
    say(TXT.sent, info.linkUrl, "ps4dm-sent");
  } catch (e) { if (!e.answered) markDown(); say(TXT.failed, e.message, "ps4dm-fail"); }
});

/* PS4 mode: a download that the browser starts is cancelled here and sent to the PS4 */
const sentIds = new Set();
chrome.downloads.onCreated.addListener(async function (item) {
  const cfg = await getCfg();
  if (cfg.mode !== "on" || sentIds.has(item.id)) return;
  /* 1.1.1: when the browser opens it reloads its download list and may report old items here;
     only a download started in the last minute, running and not paused, is a new one */
  const started = Date.parse(item.startTime || "");
  if (item.state !== "in_progress" || item.paused || !(Date.now() - started < 60000)) return;
  const url = item.finalUrl || item.url;
  if (!/^https?:/i.test(url)) return; /* blob:, data:, file: stay here */
  sentIds.add(item.id);
  /* 1.1.0: paused right away, so nothing piles up on the PC while the PS4 answers (or doesn't) */
  const paused = await new Promise(function (ok) {
    chrome.downloads.pause(item.id, function () { ok(!chrome.runtime.lastError); });
  });
  try {
    if (Date.now() < downUntil) throw new Error(TXT.offline);
    await sendToPs4(url, item.referrer || "");
    markUp();
    chrome.downloads.cancel(item.id, function () { chrome.downloads.erase({ id: item.id }); });
    say(TXT.sent, url, "ps4dm-sent");
  } catch (e) {
    if (!e.answered) markDown(); /* 1.2.1: only a PS4 that did not answer; the reason it gave stays on the next downloads too */
    if (paused) say(TXT.failed, failMsg(e) + " " + (e.answered ? TXT.waits : TXT.paused), "ps4dm-fail"); /* waits on the PC: resume it there if wanted */
    else { /* the site does not let it pause: it would download whole here */
      chrome.downloads.cancel(item.id);
      say(TXT.failed, failMsg(e) + " " + (e.answered ? TXT.gone : TXT.cancelled), "ps4dm-fail");
    }
  }
});

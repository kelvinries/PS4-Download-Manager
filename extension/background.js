importScripts("common.js");

function badge(mode) {
  chrome.action.setBadgeText({ text: mode === "on" ? "PS4" : "" });
  chrome.action.setBadgeBackgroundColor({ color: "#2563eb" });
  chrome.action.setTitle({ title: mode === "on" ? TXT.on : TXT.off });
}

function say(title, message) {
  chrome.notifications.create({ type: "basic", iconUrl: "icon128.png", title, message: message || "" });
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
    say(TXT.sent, info.linkUrl);
  } catch (e) { say(TXT.failed, e.message); }
});

/* PS4 mode: a download that the browser starts is cancelled here and sent to the PS4 */
const sentIds = new Set();
chrome.downloads.onCreated.addListener(async function (item) {
  const cfg = await getCfg();
  if (cfg.mode !== "on" || sentIds.has(item.id)) return;
  const url = item.finalUrl || item.url;
  if (!/^https?:/i.test(url)) return; /* blob:, data:, file: stay here */
  sentIds.add(item.id);
  /* 1.1.0: paused right away, so nothing piles up on the PC while the PS4 answers (or doesn't) */
  const paused = await new Promise(function (ok) {
    chrome.downloads.pause(item.id, function () { ok(!chrome.runtime.lastError); });
  });
  try {
    await sendToPs4(url, item.referrer || "");
    chrome.downloads.cancel(item.id, function () { chrome.downloads.erase({ id: item.id }); });
    say(TXT.sent, url);
  } catch (e) {
    if (paused) say(TXT.failed, e.message + " " + TXT.paused); /* waits on the PC: resume it there if wanted */
    else { /* the site does not let it pause: it would download whole here */
      chrome.downloads.cancel(item.id);
      say(TXT.failed, e.message + " " + TXT.cancelled);
    }
  }
});

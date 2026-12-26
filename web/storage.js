// SPDX-License-Identifier: MIT
// Persistent storage helper for coded2k5 (adapted from hell2k/bomb2k5).
"use strict";

const CODED2K5_STORAGE_ASKED = "coded2k5-storage-asked";
const STORAGE_TEXT = {
  "protected": "Protected: the browser will not delete your saves by itself. Clearing this site's data deletes them anyway.",
  "not protected": "Not protected: the browser may delete your saves when space runs low, so export a ZIP backup.",
  "unsupported": "Not protected: this browser cannot promise to keep your saves, so export a ZIP backup.",
};

function makePageStorage(manager, visit, show) {
  let state = "unknown";
  let asked = false;
  const set = (next) => { state = next; show(STORAGE_TEXT[next]); };

  async function refresh() {
    try {
      if (!manager?.persisted || !manager.persist) set("unsupported");
      else set(await manager.persisted() ? "protected" : "not protected");
    } catch { set("unsupported"); }
  }
  function firstTime() {
    try { asked ||= visit().getItem(CODED2K5_STORAGE_ASKED) !== null; } catch {}
    if (asked) return false;
    asked = true;
    try { visit().setItem(CODED2K5_STORAGE_ASKED, "1"); } catch {}
    return true;
  }
  async function protect() {
    await refresh();
    if (state !== "not protected" || !firstTime()) return;
    try {
      if (await manager.persist()) set("protected");
    } catch (e) { console.warn("[coded2k5-storage]", e); }
  }
  return { protect, refresh, state: () => state };
}

if (typeof module !== "undefined") module.exports = { makePageStorage, CODED2K5_STORAGE_ASKED };
if (typeof window !== "undefined") window.PageStorage = makePageStorage(navigator.storage, () => sessionStorage, (text) => {
  const el = document.getElementById("storage-status");
  if (el) el.textContent = text;
});

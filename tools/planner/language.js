// Localize the offline UI without replacing form controls or translating code.
"use strict";
function systemLanguage(browser) {
  const preferred = browser.languages?.[0] || browser.language || "";
  return /^ja(?:-|$)/i.test(preferred) ? "ja" : "en";
}

let language = "en";
const t = (en, ja) => language === "ja" ? ja : en;
const reasonsJa = {
  "Optional 10x pause": "任意の10倍休止",
  "Queue + extended pause (10x)": "順番待ちと送信後の休止（10倍に延長）",
  "Extended post-TX pause (10x)": "送信後の休止（10倍に延長）",
  "Queue + pause": "順番待ちと送信後の休止",
  "Post-TX pause": "送信後の休止",
  "Hourly budget": "1時間の送信時間上限",
  "Device spacing": "送信間隔の不足",
  "Firmware interval": "ファームウェアの最短間隔"
};
const reasonText = value => t(value, reasonsJa[value] || value);

function localize(root) {
  // Labels keep their input children. Store the original English text once,
  // including whitespace around inline code and source links.
  for (const item of root.querySelectorAll("[data-ja]")) {
    const node = item.firstChild;
    if (item.dataset.en === undefined) item.dataset.en = node.data;
    node.data = t(item.dataset.en, item.dataset.ja);
  }
  // Preserve the original target, including any installation fragment, across switches.
  for (const link of root.querySelectorAll("a[data-href-ja]")) {
    if (link.dataset.hrefEn === undefined) link.dataset.hrefEn = link.getAttribute("href");
    link.setAttribute("href", t(link.dataset.hrefEn, link.dataset.hrefJa));
  }
  for (const item of root.querySelectorAll("[data-aria-ja]")) {
    if (item.dataset.ariaEn === undefined) item.dataset.ariaEn = item.getAttribute("aria-label");
    item.setAttribute("aria-label", t(item.dataset.ariaEn, item.dataset.ariaJa));
  }
  for (const item of root.querySelectorAll("[data-placeholder-ja]")) {
    if (item.dataset.placeholderEn === undefined) item.dataset.placeholderEn = item.placeholder;
    item.placeholder = t(item.dataset.placeholderEn, item.dataset.placeholderJa);
  }
}

function setupLanguage() {
  const buttons = document.querySelectorAll("#language button");
  let manual = false;
  function select(value) {
    language = value;
    document.documentElement.lang = value;
    buttons.forEach(button => button.setAttribute("aria-pressed", String(button.lang === value)));
    localize(document);
    updateLinkLabels();
    // Keep the current page when refreshing translated results.
    const start = pageStart;
    draw();
    if (currentEvents.length && start) showPage(start);
  }
  buttons.forEach(button => {
    button.onclick = () => {
      manual = true;
      select(button.lang);
    };
  });
  window.addEventListener("languagechange", () => {
    if (!manual) select(systemLanguage(navigator));
  });
  select(systemLanguage(navigator));
}

if (typeof module !== "undefined") module.exports = {systemLanguage};

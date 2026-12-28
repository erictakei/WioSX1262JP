// Timeline editor and download controls. Only validated numeric rules reach the sketch.
"use strict";
const examples = {
  mixed: [[0, 20, 10000, ""], [10050, "8/42", 0, 2]],
  periodic: [[0, 20, 10000, ""]],
  alternating: [[0, "12/20/32", 10000, ""]],
  burst: [[0, 20, 0, 10]],
  irregular: [[0, 8, 0, 1], [70, 16, 0, 1], [5100, 48, 0, 1]],
  heavy: [[0, 20, 680, 5400]]
};
let pageStart = 0;
const pageSize = 6;
let currentEvents = [];

function showPage(start = 0) {
  const filter = el("filter").value;
  const list = filter === "all" ? currentEvents : currentEvents.filter(e =>
    filter === "delays" ? e.waitMs : e.reasons.includes("Hourly budget"));
  pageStart = start;
  const end = Math.min(start + pageSize, list.length);
  el("prev").disabled = start === 0;
  el("next").disabled = end === list.length;
  const range = print(start + 1) + "–" + print(end);
  set("range", list.length ? t(range + " of " + print(list.length), "全" + print(list.length) + "件中 " + range + "件") :
    t("No matching packets", "該当するパケットはありません"));
  const columns = document.querySelectorAll("#timelineTable th");
  el("events").replaceChildren();
  for (const e of list.slice(start, end)) {
    const tr = document.createElement("tr");
    if (e.waitMs) tr.className = "warn";
    for (const item of [print(e.atMs), e.bytes, e.maxBytesAtRequest, print(e.airUs / 1000), print(e.tryMs),
        print(e.waitMs), e.reasons.map(reasonText).join(" + ") || t("On time", "予定どおり")]) {
      const td = document.createElement("td");
      td.dataset.title = columns[tr.children.length].textContent;
      td.textContent = item;
      tr.append(td);
    }
    el("events").append(tr);
  }
}

let entryId = 0;
function addEntry([start, size, gap, count], timed = false) {
  const card = el("entryTemplate").content.firstElementChild.cloneNode(true);
  const get = cls => card.querySelector("." + cls);
  entryId++;
  for (const radio of card.querySelectorAll("input[type=radio]")) {
    radio.name = "kind-" + entryId;
    radio.defaultChecked = radio.value === (gap ? "periodic" : "event");
  }
  get("size").defaultValue = size;
  get("interval").defaultValue = (gap || examples.periodic[0][2]) / 1000;
  get("occurrence").value = timed ? "timed" : "unknown";
  get("start").defaultValue = start / 1000;
  get("count").defaultValue = count || "";
  get("schedule").open = timed || !!count || !!start;
  get("occurrence").oninput = () => { get("schedule").open = true; };
  // A count refers to a stream or a simultaneous batch. Don't carry it between them.
  const counts = {periodic: gap ? count : "", event: gap ? "" : count};
  for (const radio of card.querySelectorAll("input[type=radio]")) {
    radio.oninput = () => {
      counts[radio.value === "event" ? "periodic" : "event"] = get("count").value;
      get("count").value = counts[radio.value] || "";
      get("schedule").open = radio.value === "event" || !!get("count").value;
    };
  }
  get("remove").onclick = () => {
    card.remove();
    el("preset").value = "custom";
    draw();
  };
  attachHelp(card);
  localize(card);
  el("entries").append(card);
}

function loadExample() {
  el("entries").replaceChildren();
  const example = examples[el("preset").value] || examples.periodic;
  for (const row of example) addEntry(row, row[2] === 0);
  el("filter").value = "all";
}

function readCard(card, i) {
  const get = cls => card.querySelector("." + cls);
  const event = card.querySelector("input:checked").value === "event";
  const timed = get("occurrence").value === "timed";
  const multiple = el("entries").childElementCount > 1;
  card.querySelector(".row").hidden = !multiple;
  get("over").textContent = t("Data ", "データ") + (i + 1);
  get("regular").hidden = event;
  get("irregular").hidden = !event;
  get("schedule").hidden = event && !timed;
  get("requestSummary").textContent = "";
  get("rate").textContent = "";
  get("count").placeholder = "";
  return {event, timed, size: get("size").value.trim(), seconds: get("interval").value.trim(),
    start: get("start").value.trim(), count: get("count").value.trim()};
}

function showEntry(rule, i) {
  const card = el("entries").children[i];
  const {gap, start, count, unknown, auto} = rule;
  const when = print(start / 1000);
  const n = print(count);
  card.querySelector(".count").placeholder = String(count);
  card.querySelector(".requestSummary").textContent = unknown ?
    t("Only packet size and radio settings can be checked until the event time is known.",
      "時刻と回数が未定のため、1回のサイズと無線設定を確認します。") :
    gap ? (start ? t("First request at " + when + " s.", when + "秒後に開始") : "") :
    t(n + " request(s) at " + when + " s.", when + "秒後に" + n + "件の送信を要求");
  if (gap) card.querySelector(".rate").textContent = auto ?
    t(n + " packets in the first hour of this stream.", "送信頻度　開始から1時間に" + n + "回") :
    t(n + " packets total.", "指定した送信回数　合計" + n + "回");
}

function renderSchedule(result) {
  const {plan, spec, unknown} = result;
  currentEvents = plan?.events || [];
  const exportable = !!plan && !unknown;
  el("timelineTable").hidden = !plan;
  el("export").hidden = el("previewLink").hidden = !exportable;
  set("copySketch", t("Copy code", "コードをコピー"));
  set("preview", exportable ? trafficSketch(plan) : "");
  set("json", exportable ? JSON.stringify(spec, null, 2) : "");
  if (!plan) return;
  set("finish", t("Scheduled data ends at ", "時刻を指定したデータの終了時刻　") + seconds(plan.finishUs));
  showPage();
}

function setupTimeline() {
  loadExample();
  el("profile").value = "0";
  el("preset").oninput = loadExample;
  el("entries").oninput = () => { el("preset").value = "custom"; };
  el("add").onclick = () => {
    addEntry([0, 8, 0, ""]);
    el("preset").value = "custom";
    draw();
    el("entries").lastElementChild.querySelector(".size").focus();
  };
  el("filter").onchange = () => showPage();
  el("prev").onclick = () => showPage(pageStart - pageSize);
  el("next").onclick = () => showPage(pageStart + pageSize);
  el("download").onclick = () => {
    if (!el("preview").textContent) return;
    const file = new Blob([el("preview").textContent], {type: "text/plain;charset=utf-8"});
    const a = document.createElement("a");
    a.href = URL.createObjectURL(file);
    a.download = "TrafficPlan.ino";
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  };
  el("controls").onreset = () => setTimeout(() => {
    loadExample();
    el("profile").value = "0";
    draw();
  }, 0);
}

// Render the self-contained report. Only numeric values and fixed labels enter the output.
"use strict";
const el = id => document.getElementById(id);
const set = (id, value) => { el(id).textContent = value; };
const number = id => el(id).valueAsNumber;
const print = value => Number(value.toFixed(3)).toLocaleString(t("en-US", "ja-JP"), {maximumFractionDigits: 3});
const ms = us => print(us / 1000) + " ms";
const seconds = us => print(us / 1e6) + " s";
const percent = value => value > 0 && value < .0001 ? "<0.01%" : (100 * value).toFixed(2) + "%";
const center = row => (row.center / 1000).toFixed(1) + " MHz";
function fill(id, ratio, warn = false) {
  el(id).style.width = Math.min(100, 100 * ratio) + "%";
  el(id).classList.toggle("warn", warn);
}
// A blank field is unknown. Browser parse errors must remain visible.
function empty(id) {
  return el(id).value === "" && !el(id).validity.badInput;
}
function inputs() {
  return {
    profile: el("profile").value === "" ? null : +el("profile").value,
    sf: +el("sf").value, cr: +el("cr").value,
    power: number("power"), frequency:
      el("frequency").value === "" && !el("frequency").validity.badInput ? null : number("frequency"),
    tenfoldPause: el("tenfoldPause").checked,
    goal: el("goal").value
  };
}

function comparison(rows, best) {
  el("rows").replaceChildren();
  for (const r of rows) {
    const tr = document.createElement("tr");
    const columns = document.querySelectorAll("#comparison thead th");
    if (r === best) tr.className = r.fits && !r.pacingDelay ? "pick" : "pick warn";
    let reason = t("Center mismatch", "中心周波数が不一致");
    if (r.matched && !r.air) {
      reason = r.maxBytes ? t("Max " + r.maxBytes + " B (over by " + r.excessBytes + " B). ",
        "上限 " + r.maxBytes + " B（" + r.excessBytes + " B 超過）。") : t("No usable length. ", "送信できる長さがありません。");
      const measure = r.rejectedReservation ? t("Reservation ", "予約時間 ") + ms(r.rejectedReservation) :
        t("Airtime ", "送信時間 ") + ms(r.rejectedAir);
      reason += measure + t(" must be below " + ms(r.exclusiveLimit) + ".",
        " は " + ms(r.exclusiveLimit) + " 未満にしてください。");
    } else if (r.matched) {
      if (!r.fits) reason = r.causes.map(reasonText).join(" + ");
      else if (r.pacingDelay) reason = t("Passes settings check, delay expected", "設定は範囲内・試算では待ちあり");
      else reason = r.perHour === null ? t("Packet only", "単発") : t("Periodic", "定期送信");
    }
    const channel = r.matched ? center(r) + (r.requiresPeerChange ? " *" : "") : "—";
    for (const value of [channel, r.bw + " kHz", ms(r.sense),
         r.air && r.load !== null ? percent(r.load) : "—", r.matched ? r.deviceBytes + " B" : "—",
         r.air ? seconds(r.floorMs * 1000) : "—", reason]) {
      const td = document.createElement("td");
      td.dataset.title = columns[tr.children.length].textContent;
      td.textContent = value;
      tr.append(td);
    }
    el("rows").append(tr);
  }
}

function verdict(result) {
  const {rules, check, sustained, unknown, tooMany, plan, bytes} = result;
  const r = check.best;
  const first = plan?.events.find(e => e.waitMs);
  let title, note;
  if (!r.fits) {
    title = t("The planned interval is too short", "指定した間隔では定期送信を続けられません");
    const why = r.causes.map(reasonText).join(t(" and ", "・"));
    note = t(why + ". The periodic checker requires at least " + r.floorMs + " ms between TX starts.",
      why + "のため、設定チェック上の送信開始間隔は " + r.floorMs + " ms 以上必要です。");
  } else if (tooMany) {
    title = t("Packet checked. Schedule too large to preview", "1回のサイズは範囲内です。全件の試算はできません");
    note = t("Reduce the preview count to " + print(maxRequests) + " or fewer.",
      "試算する回数を合計" + print(maxRequests) + "件以下にしてください。");
  } else if (first) {
    title = t(print(plan.delayed) + " of " + print(plan.events.length) + " requests delayed",
      print(plan.events.length) + "件中" + print(plan.delayed) + "件で送信待ち");
    const why = first.reasons.map(reasonText).join(t(" + ", "・"));
    note = t("First delay at " + print(first.atMs) + " ms (" + why + "). Try again at " + print(first.tryMs) + " ms.",
      print(first.atMs) + " ms の " + first.bytes + " B は" + why + "のため、" +
      print(first.waitMs) + " ms 待って " + print(first.tryMs) + " ms に送信を試せます。");
  } else if (unknown) {
    title = t("Packet size fits. Hourly total unknown", "1回のサイズは範囲内です。1時間の合計は未判定です");
    note = t("Specify time and count to include events in the schedule and generate the example.",
      "突発データの送信頻度で「発生時刻と回数を指定」を選ぶと、待ち時間も試算でき、コード例を作れます。");
  } else {
    title = t("No waiting expected for this plan", "試算では、予定どおりに送信できます");
    note = sustained ?
      t(bytes + " bytes every " + print(result.periodMs / 1000) + " s fits the periodic limits.",
        bytes + "バイトを" + print(result.periodMs / 1000) + "秒ごとに送る場合、休止時間と1時間の送信時間の条件を満たします。") :
      t("All " + print(plan.events.length) + " requests fit the specified schedule.",
        "指定した" + print(plan.events.length) + "件は、休止時間と1時間の送信時間の条件を満たします。");
  }
  const warn = !r.fits || tooMany || first || unknown;
  el("trafficStatus").className = warn ? "tag warn" : "tag";
  set("trafficStatus", !r.fits ? t("Adjust interval", "要調整") : first ? t("Delays", "待ちあり") :
    warn ? t("Partial check", "一部未判定") : t("Within limits", "範囲内"));
  set("timelineHeading", title);
  const unspecified = t("Unknown", "未判定");
  set("airLabel", rules.length > 1 || rules[0].sizes.length > 1 ?
    t("Largest packet", "最大サイズの送信時間") : t("On air per packet", "1回の送信時間"));
  set("air", ms(r.air));
  set("payloadLimit", t("Maximum per packet · " + r.maxBytes + " B", "1回のデータ上限　" + r.maxBytes + " バイト"));
  const interval = sustained ?
    t("Estimated limit at this interval including sensing is " + r.pacedBytes + " B. ",
      "安定待ちとキャリアセンスを含めると、指定間隔での目安は最大 " + r.pacedBytes + " バイトです。") : "";
  const pacedMs = Math.ceil(r.paced / 1000);
  if (sustained && result.periodMs < pacedMs) {
    note += t(" Try an interval of " + pacedMs + " ms or more including sensing.",
      "安定待ちとキャリアセンスを含め、" + pacedMs + " ms 以上の間隔で試算してください。");
  }
  set("nextAction", note);
  const pause = r.quiet > r.requiredPause ?
    t("Optional 10× pause applied. ", "任意の10倍休止を適用。") : "";
  set("limitHelp", interval + pause + t("Post-TX pause for " + bytes + " B is " + ms(r.quiet) + ".",
    bytes + " バイト送信後の休止は " + ms(r.quiet) + " です。"));
  set("totalAir", plan && !unknown ? seconds(plan.airUs) : unspecified);
  set("maxWait", !plan || unknown ? unspecified :
    plan.maxWaitMs >= 1000 ? seconds(plan.maxWaitMs * 1000) : ms(plan.maxWaitMs * 1000));
  // Use the planned rate for an ongoing stream, never the reduced rate after delays.
  const used = unknown ? null : sustained ? r.perHour : plan?.peakUs;
  set("peakLabel", sustained ? t("Reserved time per hour", "1時間あたりの送信予約時間") :
    t("Peak hourly reservation", "直近1時間の送信予約時間の最大値"));
  const measurable = Number.isFinite(used);
  set("peak", (measurable ? seconds(used) : unspecified) + " / " + seconds(catalog.budget));
  el("peakBar").parentElement.hidden = !measurable;
  if (measurable) fill("peakBar", used / catalog.budget, used > catalog.budget || plan?.budgetWaits > 0);
  set("peakHelp", unknown ?
    t("Unscheduled events have no assumed rate. Any timing table covers only scheduled data.",
      "不定期の回数は仮定しません。送信時刻の内訳がある場合は時刻を指定したデータのみです。") :
    t("Includes the " + catalog.header + "-byte header and driver margins.",
      "送信予約時間には各回のヘッダー" + catalog.header + "バイトと処理の余裕分を含みます。") +
    (plan?.budgetWaits ? t(" Requests delayed by the hourly limit – " + print(plan.budgetWaits) + ".",
      "試算中に1時間の上限で" + print(plan.budgetWaits) + "件が待機します。") : ""));
  set("timelineCaution", (r.requiresPeerChange ? t("Match the receiver settings. ", "受信機の無線設定も合わせてください。") : "") +
    t("Assumes an idle channel, empty history and no retries. Verify on hardware.",
      "空きチャネルで、送信履歴・再送なしの試算です。実際の待ち時間は混雑状況によって変わります。"));
}

function draw() {
  const i = inputs();
  let result;
  try {
    result = assess(catalog, Array.from(el("entries").children, readCard), i,
      empty("nodes") ? null : number("nodes"), t);
  } catch (error) {
    set("pauseDelta", "");
    renderSchedule({});
    el("timelineResults").hidden = true;
    el("errors").hidden = false;
    set("errors", error.message);
    set("command", "");
    return;
  }
  el("timelineResults").hidden = false;
  el("errors").hidden = true;
  set("errors", "");
  result.rules.forEach(showEntry);
  const {check, sustained, bytes, periodMs} = result;
  const r = check.best;
  set("linkLabel", center(r) + " · BW" + r.bw + " · SF" + i.sf + " · 4/" + i.cr +
    " · " + i.power + " dBm · " + t(ms(r.sense) + " sense", "キャリアセンス " + ms(r.sense)));
  set("pauseDelta", pauseComparison(catalog, i, result, timing, ms, t));
  verdict(result);
  renderSchedule(result);
  el("fleetPanel").hidden = result.nodes === null;
  set("load", r.load === null ? t("Unknown", "未判定") : percent(r.load));
  el("loadBar").parentElement.hidden = r.load === null;
  if (r.load !== null) fill("loadBar", r.load);
  set("fleet", r.load === null ?
    t("Estimated for one fixed periodic stream only.", "占有率は固定サイズの定期データ1種類のときに試算します。") :
    t("This estimate excludes other users and does not change the per-device check.",
      "他の利用者の通信は含みません。台数は1台ごとの判定に影響しません。") +
    (r.load > 1 ? t(" These packets would overlap.", "この頻度では送信が重なります。") : ""));
  comparison(check.rows, r);
  const scope = sustained ?
    t("Check " + bytes + " bytes at the entered interval.", bytes + "バイトを指定した間隔で送る場合の判定です。") :
    t("Check the largest packet (" + bytes + " bytes) alone. See the schedule for timing.",
      "最大の" + bytes + "バイトを1回送る場合の判定です。送信時刻の重なりは全体の試算で確認できます。");
  set("comparisonScope", scope);
  set("commandScope", scope + t(" Run from the library root.", "ライブラリのルートで実行してください。"));
  set("copy", t("Copy command", "コマンドをコピー"));
  const sense = r.sense + catalog.settle;
  set("slot", t("Driver pause ", "送信後の休止時間 ") + ms(r.quiet));
  fill("senseBar", sense / r.paced);
  fill("txBar", r.reserved / r.paced);
  set("breakdown", t("Settle and sense ", "安定待ちとキャリアセンス ") + ms(sense) +
    t(" · TX reservation ", " · 送信予約 ") + ms(r.reserved) +
    t(" · Minimum without the option ", " · オプション適用前の休止 ") + ms(r.requiredPause));
  set("phases", t("Startup and previous usage can delay the first packet.",
    "起動時の待機と過去の送信履歴によって、最初の送信が遅れることがあります。"));
  set("command", "./tools/check applicationBytes=" + bytes + " periodMs=" + (periodMs ?? 0) +
    " frequencyKHz=" + r.center + " bandwidthKHz=" + r.bw + " sf=" + i.sf +
    " codingRate=" + i.cr + " powerDbm=" + i.power + " preamble=" + catalog.preamble +
    " senseUs=" + r.sense + " senseWidthKHz=" + r.width + " tenfoldPause=" + Number(i.tenfoldPause));
  set("risk", t("Verify the antenna, host, output power, emissions, timing and −80 dBm detection over " +
    r.width + " kHz. The nominal " + (r.bw * 2) + " kHz RX filter cannot prove coverage.", "アンテナ、搭載機器、出力、電波の発射特性、タイミングと、" + r.width +
    " kHz 幅での −80 dBm の検出を確認してください。受信フィルターの公称幅 " + (r.bw * 2) +
    " kHz だけでは検出範囲を保証できません。"));
}

function updateLinkLabels() {
  catalog.profiles.forEach((p, index) => {
    const mode = p.bw + " kHz · " + ms(p.sense);
    el("profile").options[index + 1].text = t("Lock " + mode + " sense", mode + " に固定");
  });
  set("build", "v" + catalog.version);
}

catalog.profiles.forEach((p, index) => el("profile").add(new Option("", String(index))));
el("power").defaultValue = catalog.power;
el("controls").addEventListener("input", draw);
setupHelp();
setupTimeline();
el("controls").addEventListener("submit", event => event.preventDefault());
async function copyText(button, source) {
  try {
    await navigator.clipboard.writeText(el(source).textContent);
    set(button, t("Copied", "コピーしました"));
  } catch {
    const range = document.createRange();
    if (source === "preview") el(source).parentElement.open = true;
    range.selectNodeContents(el(source));
    const selection = window.getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
    set(button, t("Use Ctrl/Cmd + C", "Ctrl / ⌘ + C でコピー"));
  }
}
el("copy").onclick = () => copyText("copy", "command");
el("copySketch").onclick = () => copyText("copySketch", "preview");
setupLanguage();

// In-place field guidance for the standalone planner. Keep help independent of the inputs.
"use strict";

function fieldDescriptions(data) {
  return {
    kind: [
      "Choose Periodic for a fixed interval, or Event-driven for a button press or a batch. Use Add data to combine both on one radio.",
      "一定の間隔で送るなら「定期」、ボタン操作や一括送信なら「突発」を選びます。同じ送信機で併用する場合は「データを追加」で分けて入力します。"],
    size: [
      "Enter the encoded application bytes per packet. The library adds a " + data.header + "-byte header (1-byte format, 2-byte Network ID, 2-byte Device ID). Enter 8/42 to alternate between 8 and 42 bytes.",
      "1回に送るデータ本体のバイト数です。ヘッダー" + data.header + "バイトは自動で加算します。8バイトと42バイトを交互に送る場合は 8/42 と入力します。"],
    interval: [
      "Seconds between scheduled requests from this device. Enter 0.5 for 500 ms. The planner shows any extra wait separately.",
      "この端末が送信を要求する間隔です。500ミリ秒ごとなら 0.5 と入力します。休止などで実際の送信が遅れる場合は、結果に待ち時間が出ます。"],
    occurrence: [
      "If timing is unknown, only size and radio settings can be checked. Specify time and count to estimate waits, include hourly usage and generate code.",
      "不定期で回数が未定なら、サイズと無線設定だけを確認します。時刻と回数を指定すると、待ち時間と1時間の使用量を試算でき、コードも生成できます。"],
    start: [
      "Seconds from the start of the simulation to the first request. Zero is after startup waits. Add a separate entry for each event time.",
      "試算開始から最初の送信要求までの秒数です。0は起動時の待機が終わった時点です。突発データは発生時刻ごとに追加します。"],
    count: [
      "Periodic counts are totals. Leave blank to simulate one hour. Event-driven requests queue together at the specified time. Leave the event count blank to model each size once.",
      "定期は送信の合計回数で、空欄なら1時間分です。突発は同時に送信を要求する件数で、順番に送ります。空欄なら入力した各サイズを1回ずつ送ります。"],
    pause: [
      "Spacing out bursts gives other devices more chances to use the channel, but urgent packets may wait longer. When enabled, each pause lasts at least 10 times the charged duration. Required pauses and the hourly limit apply either way.",
      "一括送信の合間に、他の機器も送信しやすくなります。急ぎの送信も遅れる場合があります。オンでは毎回、送信時間に余裕分を加えた値の10倍以上休みます。オフでも必要な休止と1時間の上限は適用されます。"],
    profile: [
      "Each profile pairs bandwidth with the time spent checking for a clear channel. Lock one for an existing link or compare all four using the largest packet. One profile applies to the entire plan.",
      "帯域幅と、送信前にチャネルの空きを確認する時間の組み合わせです。既存の通信では設定を固定します。4種類を比較すると、最大サイズのデータを基準に1つ選んで全送信に使います。"],
    goal: [
      "When comparing profiles, favor the default or the shortest time on air among suitable choices. This has no effect when a single profile is locked.",
      "複数のプロファイルを比較するとき、条件に合う候補の中で標準設定と送信時間の短さのどちらを優先するかを選びます。固定時は変わりません。"],
    frequency: [
      "Match the receiver. Enter 923200 for 923.2 MHz. Leave blank to use the sample center of each profile. The planner does not scan for a free channel.",
      "受信機と同じ周波数を指定します。923.2 MHz なら 923200 と入力します。空欄では各プロファイルの代表値を使います。空きチャネルの自動探索は行いません。"],
    power: [
      "Set the requested radio output from " + data.powers[0] + " to " + data.powers[data.powers.length - 1] + " dBm in whole numbers. Raising power does not shorten a packet. Verify range on site.",
      "無線機に指定する出力です。" + data.powers[0] + "〜" + data.powers[data.powers.length - 1] + " dBm の整数で入力します。出力を上げても送信時間は短くなりません。届く距離は現地で確認してください。"],
    sf: [
      "Match the receiver. At the same bandwidth, a higher spreading factor can help receive weak signals but takes longer to send the same data.",
      "受信機と同じ値にします。同じ帯域幅なら、値を上げると弱い信号を受信しやすくなる一方、同じデータを送る時間が長くなります。"],
    cr: [
      "Match the receiver. Moving from 4/5 toward 4/8 adds more error correction bits and increases the time on air.",
      "受信機と設定を合わせます。4/5 から 4/8 に近づけるほど、誤りを訂正するための情報が増え、送信時間が長くなります。"],
    nodes: [
      "Count your devices sending the same fixed-size periodic stream. Exclude receive-only devices and other users. This estimates channel use only and does not change the per-device result.",
      "同じ固定サイズのデータを同じ間隔で送る自分の送信機だけを数えます。受信専用機や他の人の機器は含めません。占有率の試算にだけ使い、1台ごとの判定は変わりません。"],
    preset: [
      "Choose a sample to replace all data entries. Radio settings and the optional pause stay as set so you can compare different traffic patterns.",
      "例を選ぶと、入力中のデータがすべて置き換わります。無線設定と10倍休止の選択はそのままなので、送信パターンの違いを比べられます。"],
    filter: [
      "Narrow the table to delayed requests or just those waiting for hourly usage to drop. Filtering leaves the simulation and generated sketch unchanged.",
      "送信が遅れた行や、1時間の上限で待った行だけを表示できます。絞り込んでも試算結果とコード例は変わりません。"]
  };
}

// Use both firmware timings for the same packet and profile, even in comparison mode.
function pauseComparison(data, input, result, timingFor, format, translate) {
  const {bytes, check} = result;
  const row = check.best;
  const sample = data.profiles[row.index].sizes[input.sf + "/" + input.cr][bytes - 1];
  const off = format(row.requiredPause);
  const on = format(timingFor(sample, true).quiet);
  return off === on ?
    translate("At " + bytes + " B the pause is already " + off + " either way.",
      bytes + "バイトでは、オフでも " + off + " の休止が必要なため変化なし。") :
    translate("Pause after " + bytes + " B\nOff " + off + " → On " + on,
      bytes + "バイト送信後の休止時間\nオフ " + off + " → オン " + on);
}

let helpSequence = 0;
function attachHelp(root) {
  const descriptions = fieldDescriptions(catalog);
  for (const label of root.querySelectorAll("[data-help]")) {
    const key = label.dataset.help;
    const [en, ja] = descriptions[key];
    const id = "help-" + ++helpSequence;
    const button = document.createElement("button");
    const tip = document.createElement("span");
    button.type = "button";
    button.className = "info";
    const caption = key === "pause" ? label.querySelector("span") : label;
    button.setAttribute("aria-label", "About " + (caption.getAttribute("aria-label") || caption.textContent));
    button.dataset.ariaJa = (caption.dataset.ariaJa || caption.dataset.ja) + "の説明";
    button.setAttribute("aria-describedby", id);
    tip.id = id;
    tip.className = "helpTip";
    tip.setAttribute("role", "tooltip");
    tip.hidden = true;
    tip.textContent = en;
    tip.dataset.ja = ja;
    if (key === "pause") {
      const delta = document.createElement("span");
      delta.id = "pauseDelta";
      delta.className = "delta";
      tip.append(delta);
    }
    // Keep buttons outside labels, including on cloned cards and the pause checkbox.
    // Cloned entries are still detached, so label.control may not resolve an ID yet.
    let control = label;
    if (key === "kind") control = label.closest("fieldset");
    else if (key === "pause") control = label.querySelector("input");
    else if (label.tagName === "LABEL") {
      control = label.nextElementSibling;
      if (!control.id) control.id = id + "-input";
      label.htmlFor = control.id;
    }
    control.setAttribute("aria-describedby", id);
    label.after(button, tip);
  }
}

function setupHelp() {
  attachHelp(document);
  let current, timer, pinned;
  function close() {
    clearTimeout(timer);
    if (!current) return;
    current.nextElementSibling.hidden = true;
    current.classList.remove("active");
    current = null;
    pinned = false;
  }
  function position() {
    if (!current) return;
    const tip = current.nextElementSibling;
    const rect = current.getBoundingClientRect();
    const margin = 12, gap = 5;
    const width = document.documentElement.clientWidth;
    const height = document.documentElement.clientHeight;
    if (!rect.width || rect.bottom < 0 || rect.top > height) return close();
    const below = height - rect.bottom - margin - gap;
    const above = rect.top - margin - gap;
    tip.style.maxHeight = Math.max(above, below) + "px";
    const left = rect.left + (rect.width - tip.offsetWidth) / 2;
    tip.style.left = Math.max(margin, Math.min(left, width - tip.offsetWidth - margin)) + "px";
    tip.style.top = (below >= tip.offsetHeight || below >= above ?
      rect.bottom + gap : rect.top - gap - tip.offsetHeight) + "px";
  }
  function show(button) {
    clearTimeout(timer);
    if (current === button) return;
    close();
    current = button;
    current.classList.add("active");
    current.nextElementSibling.hidden = false;
    position();
  }
  // Delegate events so adding, replacing and removing cards needs no listener cleanup.
  document.addEventListener("pointerover", event => {
    if (event.pointerType === "touch") return;
    const button = event.target.closest(".info");
    if (button) show(button);
    if (event.target.closest(".helpTip")) clearTimeout(timer);
  });
  document.addEventListener("pointerout", event => {
    if (event.pointerType === "touch" || !event.target.closest(".info,.helpTip")) return;
    clearTimeout(timer);
    // Allow the pointer to cross the small gap and select the text.
    timer = setTimeout(() => {
      if (!pinned && current !== document.activeElement) close();
    }, 150);
  });
  document.addEventListener("focusin", event => {
    if (event.target.matches(".info")) show(event.target);
    else close();
  });
  document.addEventListener("focusout", event => {
    if (event.target === current) close();
  });
  document.addEventListener("click", event => {
    const button = event.target.closest(".info");
    if (!button) return;
    if (current === button && pinned) return close();
    show(button);
    pinned = true;
  });
  document.addEventListener("pointerdown", event => {
    if (!event.target.closest(".info,.helpTip")) close();
  });
  document.addEventListener("keydown", event => {
    if (event.key === "Escape") close();
  });
  document.addEventListener("input", close);
  document.addEventListener("reset", close);
  window.addEventListener("resize", position);
  window.addEventListener("scroll", position, {passive: true});
}

if (typeof module !== "undefined") module.exports = {fieldDescriptions, pauseComparison};

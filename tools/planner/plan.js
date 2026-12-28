// Compare one-channel workloads against the firmware catalog, without radio access.
"use strict";
const maxPeriodMs = 2147483647; // Settings.periodMs is a positive int32_t.

// A periodic stream can contain a fraction of one more burst in a sliding hour.
// This forecast is independent of the driver's conservative live minute buckets.
function inHour(data, periodUs, reserved) {
  if (periodUs < reserved) return null;
  return Math.floor(data.hourUs / periodUs) * reserved +
    Math.min(data.hourUs % periodUs, reserved);
}

// The catalog stores both pairs of pause and period values for each size.
function timing(sample, tenfoldPause) {
  const [air, reserved, requiredPause, normalMs, nominalPause, extended, extendedMs] = sample;
  return {air, reserved, requiredPause, nominalPause, quiet: tenfoldPause ? extended : requiredPause,
    floorMs: tenfoldPause ? extendedMs : normalMs};
}

function costs(data, p, sample, tenfoldPause) {
  const values = timing(sample, tenfoldPause);
  const {reserved, quiet, floorMs} = values;
  // Model simultaneous sensing across all units in each mode. Coverage needs RF tests.
  const slot = reserved + data.settle + p.sense;
  const paced = Math.max(floorMs * 1000, quiet + slot);
  return {...values, slot, paced};
}

function comparePlans(data, input, t = en => en) {
  const {bytes, nodes = null, periodMs = null, sf, cr, power, frequency, burst, goal, profile = null} = input;
  const {tenfoldPause = false} = input;
  const errors = [];
  if (typeof tenfoldPause !== "boolean")
    errors.push(t("Use true or false for tenfoldPause.", "tenfoldPause は true または false で指定してください。"));
  function integer(value, low, high, name) {
    if (!Number.isSafeInteger(value) || value < low || value > high)
      errors.push(t(name + " must be an integer from " + low + " to " + high + ".",
        name + "は " + low + "～" + high + " の整数で入力してください。"));
  }
  if (Number.isSafeInteger(bytes) && bytes > data.capacity)
    errors.push(t(bytes + " B exceeds the " + data.capacity + " B application limit by " +
      (bytes - data.capacity) + " B. W1 already uses " + data.header + " B. No automatic splitting.",
      bytes + " B はデータ長の上限 " + data.capacity + " B を " + (bytes - data.capacity) +
      " B 超えています。W1 が " + data.header + " B を使います。自動分割は行いません。"));
  else integer(bytes, 1, data.capacity, t("Application bytes", "データ長"));
  if (nodes !== null && !(Number.isSafeInteger(nodes) && nodes > 0))
    errors.push(t("Enter a positive whole number of senders or leave it blank.",
      "送信機の台数は1以上の整数を入力するか、空欄にしてください。"));
  if (periodMs !== null && !(Number.isSafeInteger(periodMs) && periodMs > 0 && periodMs <= maxPeriodMs))
    errors.push(t("Use 0.001 to " + maxPeriodMs / 1000 + " seconds in 0.001 s steps.",
      "間隔は0.001～" + maxPeriodMs / 1000 + " 秒の範囲で0.001秒刻みで指定してください。"));
  integer(sf, 7, 12, t("Spreading factor", "拡散率"));
  integer(cr, 5, 8, t("Coding rate denominator", "符号化率の分母"));
  if (!Number.isSafeInteger(burst) || burst < 1)
    errors.push(t("Enter a positive whole packet count.", "パケット数は1以上の整数で入力してください。"));
  if (!data.powers.includes(power))
    errors.push(t("Choose a supported output from " + data.powers[0] + " to " +
      data.powers[data.powers.length - 1] + " dBm. No power adjustment was applied.",
      "送信出力は " + data.powers[0] + "～" + data.powers[data.powers.length - 1] +
      " dBm の整数で指定してください。自動調整は行いません。"));
  const allowed = data.profiles.filter((p, index) => profile === null || profile === index);
  if (!allowed.length) errors.push(t("Choose a profile to compare.", "比較するプロファイルを選んでください。"));
  if (frequency !== null && !allowed.some(p => p.channels.includes(frequency))) {
    const ranges = allowed.map(p => p.bw + " kHz / " + p.sense / 1000 + t(" ms at ", " ms で ") +
      p.channels[0] + "–" + p.channels[p.channels.length - 1] + " kHz");
    errors.push(frequency === 922300 ? t("922300 kHz crosses the CH32/33 boundary. Choose another center.", "922300 kHz は CH32 と CH33 の境界をまたぎます。別の中心周波数を選んでください。") :
      t("No exact match. Check the 200 kHz grid and sensing mode. " + ranges.join(". ") + ".",
        "一致する設定がありません。200 kHz 刻みの周波数とキャリアセンスの設定を確認してください。" + ranges.join("、") + "。"));
  }
  if (!["default", "air"].includes(goal)) errors.push(t("Choose a ranking objective.", "優先する条件を選んでください。"));
  if (errors.length) return {errors, rows: []};

  const periodUs = periodMs === null ? null : periodMs * 1000;
  const key = sf + "/" + cr;
  const rows = allowed.map(p => {
    const sizes = p.sizes[key];
    const center = frequency === null ? p.center : frequency;
    const reference = data.profiles[0];
    const row = {index: data.profiles.indexOf(p), center, bw: p.bw, sense: p.sense, width: p.width,
      maxBytes: sizes.length, matched: p.channels.includes(center), needsReview: true,
      requiresPeerChange: center !== reference.center || p.bw !== reference.bw ||
        sf !== data.sf || cr !== data.cr};
    if (!row.matched) return row;

    // Use the native checker's per-size result. A count is never a radio setting.
    // The periodic checker times TX starts. The sketch must also leave
    // room for settling and sensing before the next transmission.
    row.deviceBytes = row.pacedBytes = sizes.length;
    if (periodMs !== null) {
      row.deviceBytes = row.pacedBytes = 0;
      sizes.forEach((sample, i) => {
        const sampleCost = costs(data, p, sample, tenfoldPause);
        if (sampleCost.floorMs <= periodMs) row.deviceBytes = i + 1;
        if (sampleCost.paced <= periodUs) row.pacedBytes = i + 1;
      });
    }
    if (!sizes[bytes - 1]) {
      const [air, reservation] = p.rejected[key][bytes - sizes.length - 1];
      return {...row, excessBytes: bytes - sizes.length, rejectedAir: air,
        rejectedReservation: reservation, exclusiveLimit: p.limit};
    }
    const c = costs(data, p, sizes[bytes - 1], tenfoldPause);
    const {air, reserved, floorMs, slot, paced, quiet} = c;
    const perHour = periodUs === null ? null : inHour(data, periodUs, reserved);
    const causes = [];
    if (periodUs !== null) {
      if (periodUs < reserved + c.requiredPause) causes.push("Device spacing");
      else if (periodUs < reserved + quiet) causes.push("Optional 10x pause");
      if (perHour === null || perHour > data.budget) causes.push("Hourly budget");
      if (!causes.length && periodMs < floorMs) causes.push("Firmware interval");
    }
    // Timing projections are informational. They cannot reject a profile.
    const load = nodes === null || periodUs === null ? null : nodes * air / periodUs;
    const burstUs = (burst - 1) * paced + slot;
    const scheduledUs = periodUs === null || causes.length ? null :
      (burst - 1) * Math.max(paced, periodUs) + slot;
    return {...row, ...c, perHour, causes, load, burstUs, scheduledUs,
      pacingDelay: periodUs !== null && paced > periodUs,
      coldBurstUs: data.guard + burstUs, fits: causes.length === 0};
  });

  // Favor the default among fits. Compare alternatives only inside the selected scope.
  const ranked = rows.filter(r => r.air).sort((a, b) =>
    Number(b.fits) - Number(a.fits) ||
    (!a.fits && a.floorMs - b.floorMs) ||
    (goal === "air" && a.air - b.air) || a.index - b.index);
  const best = ranked[0] || null;
  if (!best) {
    const choices = rows.filter(r => r.matched);
    const limit = Math.max(...choices.map(r => r.maxBytes));
    if (!limit) errors.push(t("No application byte fits this profile. Review the link settings on both peers.", "このプロファイルでは1バイトも送信できません。送信側と受信側の無線設定を見直してください。"));
    else errors.push(t("Requested " + bytes + " B. Packet maximum " + limit + " B. Remove at least " +
      (bytes - limit) + " B. Waiting cannot fix a packet limit.",
      "指定した " + bytes + " B は上限の " + limit + " B を超えています。少なくとも " +
      (bytes - limit) + " B 減らしてください。待っても上限は変わりません。"));
  }
  return {errors, rows, best};
}

if (typeof module !== "undefined") module.exports = {comparePlans, timing};

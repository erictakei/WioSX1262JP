// Replay one finite list of application requests with the same costs as checkPacket.
// The planner models an idle device. Only the driver knows the actual channel and ledger.
"use strict";
const planner = typeof module === "undefined" ? {comparePlans, timing} : require("./plan");
const maxRequests = 100000; // Bounds offline expansion only. Never applied to the radio.

function readTraffic(data, text, t) {
  if (typeof text !== "string" || !text.trim()) throw Error(t("Add at least one request.", "送信条件を1件以上追加してください。"));
  const rules = [];
  let total = 0;
  text.split(/\r?\n/).forEach((line, index) => {
    if (!line.trim()) return;
    const fields = line.split(",").map(s => s.trim());
    const fail = message => { throw Error(t("Line " + (index + 1) + ". ", (index + 1) + "行目。") + message); };
    function integer(s) {
      if (!/^\d+$/.test(s) || !Number.isSafeInteger(Number(s))) fail(t("Use whole numbers from zero up.", "各欄に0以上の整数を入力してください。"));
      return Number(s);
    }
    if (fields.length !== 2 && fields.length !== 4)
      fail(t("Use start ms, bytes or start ms, bytes, spacing ms, count.", "開始時刻、バイト数、送信間隔、パケット数の順に指定してください。"));
    const start = integer(fields[0]);
    const sizes = fields[1].split("/").map(part => integer(part.trim()));
    const gap = fields.length === 4 ? integer(fields[2]) : 0;
    const count = fields.length === 4 ? integer(fields[3]) : 1;
    if (!count || count < sizes.length) fail(t("Count must include every size at least once.", "パケット数は、指定したバイト数の種類をすべて送れる数にしてください。"));
    if (sizes.some(n => n < 1 || n > data.capacity))
      fail(t("Use 1 to " + data.capacity + " application bytes. W1 is added automatically.",
        "データ長は1～" + data.capacity + " バイトで指定してください。W1 ヘッダーは自動で追加されます。"));
    if (!Number.isSafeInteger((start + gap * (count - 1)) * 1000 + data.hourUs))
      fail(t("Time exceeds the planner's exact microsecond range.", "時刻が大きすぎます。マイクロ秒単位で正確に計算できる範囲を超えています。"));
    total += count;
    if (total > maxRequests) fail(t("This preview handles up to " + maxRequests + " requests.",
      "このプレビューで一度に試算できるのは " + maxRequests + " 件までです。"));
    rules.push({start, sizes, gap, count});
  });
  return rules;
}

// For a variable-length, on-demand radio, the catalog is a contiguous
// prefix of valid lengths ordered by nondecreasing driver reservation.
function bytesWithin(sizes, remainingUs) {
  let lo = 0, hi = sizes.length;
  while (lo < hi) {
    const n = Math.ceil((lo + hi) / 2);
    if (sizes[n - 1][1] <= remainingUs) lo = n;
    else hi = n - 1;
  }
  return lo;
}

function simulateTraffic(data, requests, profile, key, tenfoldPause, t) {
  const sizes = profile.sizes[key];
  let extended = false;
  const minute = data.hourUs / 60;
  const buckets = new Map();
  let nextUs = 0, used = 0, peakUs = 0, airUs = 0, reservedUs = 0;
  let delayed = 0, maxWaitMs = 0, budgetWaits = 0, finishUs = 0;
  // Like History::usage, keep the entire minute containing the end of a TX
  // until that minute has completely left the rolling window.
  function expire(time) {
    for (const [expiry, amount] of buckets) {
      if (expiry > time) break;
      used -= amount;
      buckets.delete(expiry);
    }
  }
  const events = requests.map(({atMs, bytes}) => {
    const packet = planner.timing(sizes[bytes - 1], tenfoldPause);
    const {air, reserved: cost, quiet} = packet;
    const queued = atMs * 1000 < finishUs;
    // FIFO replay. An earlier request still in progress or waiting owns this slot.
    const blocked = atMs * 1000 < nextUs;
    if (!blocked) expire(atMs * 1000);
    const maxBytesAtRequest = blocked ? 0 : bytesWithin(sizes, data.budget - used);
    const afterPause = Math.ceil(nextUs / 1000);
    let tryMs = Math.max(atMs, afterPause);
    const reasons = [];
    if (tryMs > atMs) {
      if (extended) reasons.push(queued ? "Queue + extended pause (10x)" : "Extended post-TX pause (10x)");
      else reasons.push(queued ? "Queue + pause" : "Post-TX pause");
    }
    expire(tryMs * 1000);
    if (used + cost > data.budget) {
      reasons.push("Hourly budget");
      budgetWaits++;
      while (used + cost > data.budget) {
        const release = buckets.keys().next().value;
        if (release === undefined) throw Error(t("Reservation exceeds the device budget.", "予約時間が端末の上限を超えています。"));
        tryMs = release / 1000;
        expire(release);
      }
    }
    const waitMs = tryMs - atMs;
    if (waitMs) delayed++;
    maxWaitMs = Math.max(maxWaitMs, waitMs);
    // Each request is for a driver call. Sensing happens before TX.
    finishUs = tryMs * 1000 + data.settle + profile.sense + cost;
    nextUs = finishUs + quiet;
    extended = quiet > packet.requiredPause;
    const expiry = (Math.floor(finishUs / minute) + 1) * minute + data.hourUs;
    if (!Number.isSafeInteger(expiry)) throw Error(t("Timeline exceeds exact microsecond range.", "送信予定が長すぎます。マイクロ秒単位で正確に計算できる範囲を超えています。"));
    peakUs = Math.max(peakUs, used + cost);
    expire(finishUs);
    buckets.set(expiry, (buckets.get(expiry) || 0) + cost);
    used += cost;
    reservedUs += cost;
    airUs += air;
    return {atMs, bytes, maxBytesAtRequest, tryMs, waitMs, reasons, airUs: air, reservedUs: cost};
  });
  return {events, delayed, budgetWaits, maxWaitMs, peakUs, airUs, reservedUs, finishUs};
}

function planTraffic(data, input, t = en => en) {
  const defaults = {profile: 0, sf: data.sf, cr: data.cr, power: data.power,
    frequency: null, goal: "default", tenfoldPause: false, traffic: ""};
  if (!input || typeof input !== "object" || Array.isArray(input)) throw Error("Expected a JSON object.");
  for (const field of Object.keys(input)) {
    if (!Object.hasOwn(defaults, field)) throw Error("Unknown field " + field);
  }
  const spec = {...defaults, ...input};
  const rules = readTraffic(data, spec.traffic, t);
  const requests = [];
  let largest = 0;
  for (const {start, sizes, gap, count} of rules) {
    for (let n = 0; n < count; n++) {
      const bytes = sizes[n % sizes.length];
      largest = Math.max(bytes, largest);
      requests.push({atMs: start + n * gap, bytes});
    }
  }
  // Stable sort keeps input line order for simultaneous requests.
  requests.sort((a, b) => a.atMs - b.atMs);
  const check = planner.comparePlans(data, {...spec, bytes: largest, periodMs: null, burst: 1}, t);
  if (!check.best) throw Error(check.errors.join(" "));
  // The catalog verifies a continuous range of valid sizes for each profile.
  const choice = check.best;
  const profile = data.profiles[choice.index];
  const simulation = simulateTraffic(data, requests, profile, spec.sf + "/" + spec.cr, spec.tenfoldPause, t);
  const link = {frequencyKHz: choice.center, bandwidthKHz: choice.bw, senseUs: choice.sense,
    senseWidthKHz: choice.width, powerDbm: spec.power, sf: spec.sf, codingRate: spec.cr,
    preamble: data.preamble, tenfoldPause: spec.tenfoldPause};
  return {status: "verification_required", link, profile: choice.index,
    requiresPeerChange: choice.requiresPeerChange, headerBytes: data.header, budgetUs: data.budget,
    maxPayloadBytes: choice.maxBytes, largest, rules, ...simulation};
}
if (typeof module !== "undefined") module.exports = {planTraffic, maxRequests};

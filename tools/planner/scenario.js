// Convert the form to the CLI's numeric rules. Unknown events never acquire a made-up rate.
"use strict";
const scheduleTools = typeof module === "undefined" ?
  {planTraffic, maxRequests, comparePlans} :
  {...require("./timeline"), ...require("./plan")};

function readEntry(data, entry, index, t) {
  const {event, timed, size, seconds, start, count} = entry;
  const unknown = event && !timed;
  const fail = message => {
    throw Error(t("Entry " + (index + 1) + ". ", "データ" + (index + 1) + "　") + message);
  };
  function millis(text) {
    if (!/^(?:\d+|\d*\.\d{1,3})$/.test(text))
      fail(t("Enter seconds to at most three decimal places.", "秒数は小数点以下3桁までで入力してください。"));
    const ms = Math.round(Number(text) * 1000);
    if (!Number.isSafeInteger(ms)) fail(t("Time is too large.", "時刻が大きすぎます。"));
    return ms;
  }
  const gap = event ? 0 : millis(seconds);
  if (!event && !gap) fail(t("Enter an interval of at least 0.001 s.", "送信間隔は0.001秒以上で入力してください。"));
  if (!/^\d+(\/\d+)*$/.test(size))
    fail(t("Use whole bytes, for example 20 or 8/42.", "サイズは整数で入力してください。可変長なら 8/42 のように指定します。"));
  const sizes = size.split("/").map(Number);
  if (sizes.some(n => n < 1 || n > data.capacity))
    fail(t("Use 1 to " + data.capacity + " bytes.", "サイズは1～" + data.capacity + "バイトで入力してください。"));
  const first = unknown ? 0 : millis(start);
  const auto = !event && !count;
  const defaultCount = event ? sizes.length : Math.ceil(data.hourUs / (gap * 1000));
  if (!unknown && count && !/^\d+$/.test(count))
    fail(t("Use a whole packet count.", "送信回数は整数で入力してください。"));
  const copies = unknown || !count ? defaultCount : Number(count);
  if (!Number.isSafeInteger(copies) || copies < sizes.length)
    fail(t("Enter at least one packet per size.", "各サイズを1回以上送れる回数を入力してください。"));
  return {start: first, sizes, gap, count: copies, unknown, auto};
}

function assess(data, entries, settings, nodes, t = en => en) {
  if (!entries.length) throw Error(t("Add data to check.", "データを追加してください。"));
  const rules = entries.map((entry, index) => readEntry(data, entry, index, t));
  const unknown = rules.some(r => r.unknown);
  const single = rules.length === 1 && rules[0].sizes.length === 1;
  // The periodic checker projects indefinite, identical traffic. Never extrapolate
  // an explicit finite burst, variable sizes or an event from its shortest gap.
  const sustained = single && rules[0].auto;
  const bytes = rules.reduce((max, r) => r.sizes.reduce((m, n) => Math.max(m, n), max), 0);
  const periodMs = sustained ? rules[0].gap : null;
  const check = scheduleTools.comparePlans(data, {...settings, nodes, bytes, periodMs, burst: 1}, t);
  if (!check.best) throw Error(check.errors.join(" "));
  const profile = check.best.index;
  const config = {...settings, profile, frequency: check.best.center};
  const timed = rules.filter(r => !r.unknown);
  const total = timed.reduce((n, r) => n + r.count, 0);
  const tooMany = total > scheduleTools.maxRequests;
  // Keep an hourly check for fast fixed streams even if a full preview would be too large.
  const result = {rules, unknown, sustained, bytes, periodMs, check, tooMany, nodes};
  if (tooMany || !timed.length) return result;
  const traffic = timed.map(r => [r.start, r.sizes.join("/"), r.gap, r.count].join(",")).join("\n");
  const spec = {...config, traffic};
  return {...result, spec, plan: scheduleTools.planTraffic(data, spec, t)};
}

if (typeof module !== "undefined") module.exports = {assess, readEntry};

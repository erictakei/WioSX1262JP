// Test the offline planner's language choice and keep the radio data language-neutral.
"use strict";
const assert = require("node:assert/strict");
const {systemLanguage} = require("../tools/planner/language");
const {assess} = require("../tools/planner/scenario");
const {planTraffic} = require("../tools/planner/timeline");
const {comparePlans} = require("../tools/planner/plan");
const data = JSON.parse(require("node:fs").readFileSync(0, "utf8"));

for (const locale of ["ja", "ja-JP", "JA-jp", "ja-Jpan-JP"]) {
  assert.equal(systemLanguage({languages: [locale, "en"]}), "ja");
}
assert.equal(systemLanguage({language: "ja-JP", languages: []}), "ja");
assert.equal(systemLanguage({languages: ["en-US", "ja-JP"]}), "en");
assert.equal(systemLanguage({language: "fr"}), "en");
assert.equal(systemLanguage({}), "en");

// Switch the real page script repeatedly, preserving the original English fragment.
const install = {
  href: "README.md#installation",
  dataset: {hrefJa: "README.ja.md#インストール"},
  getAttribute(key) { return this[key]; },
  setAttribute(key, value) { this[key] = value; }
};
const root = {querySelectorAll: selector => selector === "a[data-href-ja]" ? [install] : []};
const script = require("node:fs").readFileSync(require.resolve("../tools/planner/language"), "utf8");
const switchTo = require("node:vm").runInNewContext(
  script + "\nvalue => { language = value; localize(root); }", {root});
for (const lang of ["ja", "ja", "en", "ja", "en"]) {
  switchTo(lang);
  assert.equal(install.href, lang === "ja" ? "README.ja.md#インストール" : "README.md#installation");
}

const japanese = (en, ja) => ja;
const mixed = {traffic: "0,20,10000,360\n10050,8/42,0,2"};
assert.deepEqual(planTraffic(data, mixed, japanese), planTraffic(data, mixed));
const settings = {profile: 0, sf: 7, cr: 5, power: data.power, frequency: null, goal: "default"};
const periodic = {event: false, size: "20", seconds: "10", start: "0", count: ""};
function check(...entries) {
  return assess(data, entries, settings, null, japanese);
}
const scheduled = check(periodic);
assert.equal(scheduled.periodMs, 10000);
assert.equal(scheduled.rules[0].count, 360);
assert.equal(scheduled.check.best.perHour, 24733440);
const event = {...periodic, event: true, seconds: "", start: "", count: "", size: "8/42"};
assert.equal(check(event).periodMs, null);
assert.equal(check(event).plan, undefined);
assert.equal(check(event).check.best.perHour, null);
assert.equal(check(periodic, event).unknown, true);
assert.equal(check(periodic, event).plan.events.length, 360);
assert.throws(() => check({...event, size: "246"}), /245/);
assert.throws(() => check({...periodic, seconds: ""}), /秒/);
assert.throws(() => check({...periodic, seconds: "0"}), /秒/);
const batch = {...event, timed: true, start: "10.05", count: "2"};
assert.deepEqual(check(periodic, batch).plan, planTraffic(data, mixed));
assert.deepEqual(check(periodic, batch), assess(data, [periodic, batch], settings, null));
assert.equal(check({...periodic, seconds: "0.6"}).check.best.fits, false);
assert.equal(check({...periodic, seconds: "0.1", count: "2"}).sustained, false);
assert.equal(check({...periodic, seconds: "0.001"}).tooMany, true);
assert.throws(() => check({...periodic, seconds: "2147483.648"}), error =>
  error.message.includes("0.001秒刻み") && !error.message.includes("空欄"));
assert.throws(() => planTraffic(data, {traffic: "0,1\n20,0"}, japanese), /2行目.*バイト/);
assert.throws(() => planTraffic(data, {traffic: "0,246"}, japanese), /245 B.*1 B/);
assert.throws(() => planTraffic(data, {traffic: "0,246"}), /Packet maximum 245 B/);
const packet = {bytes: 20, power: data.power, sf: 7, cr: 5, frequency: null, goal: "default", burst: 1};
assert.deepEqual(comparePlans(data, packet, japanese), comparePlans(data, packet));
assert.match(comparePlans(data, {...packet, power: 11}, japanese).errors[0], /送信出力/);
assert.match(comparePlans(data, {...packet, frequency: 922300}, japanese).errors[0], /境界/);
console.log("Planner language detection, translated errors and result parity passed.");

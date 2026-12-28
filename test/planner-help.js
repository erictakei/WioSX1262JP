// Keep field help in sync with the form and the live firmware timings.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const {fieldDescriptions, pauseComparison} = require("../tools/planner/help");
const {comparePlans, timing} = require("../tools/planner/plan");
const data = JSON.parse(fs.readFileSync(0, "utf8"));
const page = fs.readFileSync("tools/planner/page.html", "utf8");
const fields = [...page.matchAll(/data-help="(\w+)"/g)].map(m => m[1]);
const copy = fieldDescriptions(data);
assert.deepEqual(fields.sort(), Object.keys(copy).sort());
for (const [en, ja] of Object.values(copy)) {
  assert.match(en, /[a-z]/);
  assert.match(ja, /[ぁ-ん]/);
  assert.doesNotMatch(en + ja, /undefined/);
}
assert.match(copy.size[0], new RegExp(data.header + "-byte header"));
assert.match(copy.nodes[0], /Exclude receive-only devices and other users/);
assert.match(copy.pause[1], /他の機器/);
assert.match(copy.pause[1], /オフでも.*1時間/);
function compare(profile, bytes, tenfoldPause, lang) {
  const input = {sf: 7, cr: 5, profile, frequency: null, burst: 1, power: data.power, bytes, goal: "default", tenfoldPause};
  const check = comparePlans(data, input);
  return pauseComparison(data, input, {bytes, check}, timing, us => us / 1000 + " ms",
    (en, ja) => lang === "ja" ? ja : en);
}
for (const on of [false, true]) {
  assert.match(compare(0, 20, on, "ja"), /20バイト送信後の休止時間\nオフ 50 ms → オン 687\.04 ms/);
  assert.match(compare(0, 20, on, "en"), /20 B\nOff 50 ms → On 687\.04 ms/);
  assert.match(compare(2, 20, on, "en"), /2.001 ms.*687.04 ms/);
  assert.match(compare(2, 200, on, "ja"), /変化なし/);
  assert.match(compare(2, 200, on, "en"), /either way/);
}
console.log("Planner field help and pause comparisons passed.");

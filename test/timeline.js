// Offline mixed traffic, boundary, validation and generated sketch regression tests.
"use strict";
const assert = require("node:assert/strict");
const {execFileSync, spawnSync} = require("node:child_process");
const {planTraffic} = require("../tools/planner/timeline");
const {trafficSketch} = require("../tools/planner/sketch");
const data = JSON.parse(require("node:fs").readFileSync(0, "utf8"));
function run(traffic, options = {}) {
  const plan = planTraffic(data, {traffic, ...options});
  const l = plan.link;
  const settings = [l.frequencyKHz, l.bandwidthKHz, l.senseUs, l.senseWidthKHz,
    l.sf, l.codingRate, l.powerDbm, l.preamble, Number(l.tenfoldPause)].join(" ");
  const lines = plan.events.map(e => [e.atMs, e.tryMs, e.bytes, e.maxBytesAtRequest].join(" "));
  const input = [settings, ...lines].join("\n") + "\n";
  const observed = execFileSync(process.argv[2], [], {input, encoding: "utf8"});
  assert.equal(observed.trim(), plan.peakUs + " " + plan.finishUs);
  assert(plan.peakUs <= data.budget);
  return plan;
}

const mixed = "0,20,10000,360\n10050,8/42,0,2";
const plan = run(mixed);
assert.equal(plan.link.powerDbm, 8);
assert(trafficSketch(plan).includes("settings.powerDbm = 8;"));
assert(trafficSketch(run(mixed, {power: 5})).includes("settings.powerDbm = 5;"));
assert.equal(plan.airUs, 22349312);
assert.equal(plan.peakUs, 24886206);
assert.equal(plan.delayed, 2);
assert.equal(plan.maxPayloadBytes, 245);
assert.deepEqual(plan.events.slice(0, 4).map(e => e.maxBytesAtRequest), [245, 245, 0, 0]);
const extra = run(mixed, {tenfoldPause: true});
assert.equal(extra.airUs, plan.airUs);
assert.deepEqual(extra.events.slice(2, 4).map(e => e.waitMs), [714, 1309]);
assert(extra.events[2].reasons.includes("Queue + extended pause (10x)"));
assert(trafficSketch(extra).includes("settings.tenfoldPause = true;"));
assert(trafficSketch(plan).includes("settings.tenfoldPause = false;"));
assert.equal(run("0,20\n763,8", {tenfoldPause: true}).maxWaitMs, 1);
assert.equal(run("0,20\n764,8", {tenfoldPause: true}).events[1].maxBytesAtRequest, 245);
const partial = run("0,64,200,2661\n532200,11");
assert.equal(partial.events.at(-1).maxBytesAtRequest, 10);
assert(partial.events.at(-1).reasons.includes("Hourly budget"));
assert.deepEqual(plan.events.slice(2, 4).map(e => e.waitMs), [77, 188]);
assert.equal(run("0,20,10000,360").peakUs, 24733440);
assert.equal(run("0,20\n126,8").maxWaitMs, 1);
assert.equal(run("0,20\n127,8").delayed, 0);
assert.deepEqual(run("50,3\n0,4/6,50,3\n50,2").events.map(e => e.bytes), [4, 3, 6, 2, 4]);
const stress = run("0,20,680,5400");
assert(stress.reservedUs > stress.budgetUs && stress.budgetWaits > 0);
assert.equal(stress.events.find(e => e.waitMs).tryMs, 3660000);
assert.equal(run("0,20,10000,720").budgetWaits, 0);
for (const profile of [0, 1, 2, 3]) {
  run("59960,8/12/40,0,12000\n60000,24\n9000000,3", {profile});
  run("0,1/20/120,0,80\n64000,12\n3660000,8", {profile, tenfoldPause: true});
}
const special = run("0,1/8/12,100,9", {profile: 1, sf: 8, cr: 6, power: 3, frequency: 921100});
const ino = trafficSketch(special);
for (const [name, n] of Object.entries(special.link)) assert(ino.includes("settings." + name + " = " + n + ";"));
assert(ino.includes("Radio::timeUntilSendMs(bytes)") && ino.includes("Radio::send(payload, bytes)"));
assert(ino.includes("uint8_t payload[12]") && ino.includes("settings.periodMs = 0"));
assert(!ino.includes("RadioLib") && !ino.includes("struct Stream "));
assert(trafficSketch(stress).length < 5000);
for (const traffic of ["", "0,0", "0,20/246,10,2", "1,251", "0,1.2", "-1,9", "0,9,1",
  "0,8,0,0", "0,20/42", "0,20,20,100001", "9007199254741,1", "0,5;send()", "0,5\n1,"]) {
  assert.throws(() => planTraffic(data, {traffic}), Error);
}
for (const extra of [{tenfoldPause: "true"}, {tenfoldPause: 1}, {power: 11}, {frequency: 922300}, {profile: 4}, {periodMs: 10}, {sf: null}])
  assert.throws(() => planTraffic(data, {traffic: mixed, ...extra}), Error);
const cli = "tools/planner/traffic.js";
const input = JSON.stringify({traffic: mixed});
const summary = JSON.parse(execFileSync(process.execPath, [cli], {input}));
assert.equal(summary.firstDelay.waitMs, 77);
assert(!summary.events && summary.packets === 362);
assert.equal(execFileSync(process.execPath, [cli, "--sketch"], {input, encoding: "utf8"}), trafficSketch(plan));
const invalid = spawnSync(process.execPath, [cli, "--sketch"], {input: '{"traffic":"0,246"}'});
assert.equal(invalid.status, 2);
assert(!invalid.stdout.length);
console.log("Traffic plans match the firmware ledger. CLI and sketch checks passed.");

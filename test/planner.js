// Check selection, exact channel matching and separation of device and fleet costs.
"use strict";
const assert = require("node:assert/strict");
const {comparePlans} = require("../tools/planner/plan.js");
const data = JSON.parse(require("node:fs").readFileSync(0, "utf8"));
const scenario = {bytes: 20, nodes: 12, periodMs: 10000, sf: 7, cr: 5,
  frequency: null, power: data.power, burst: 5, goal: "default"};
const plan = settings => comparePlans(data, {...scenario, ...settings});
const base = plan({}).best;
assert.equal(base.center, 923200);
assert.equal(base.air, 61696);
assert.equal(base.nominalPause, 50000);
assert.equal(base.quiet, 50000);
const extended = plan({profile: 0, tenfoldPause: true, periodMs: 700}).best;
assert.equal(extended.quiet, 687040);
assert.equal(extended.requiredPause, 50000);
assert.equal(extended.floorMs, 756);
assert.equal(extended.maxBytes, base.maxBytes);
assert(extended.deviceBytes < 20);
assert.deepEqual(extended.causes, ["Optional 10x pause"]);
assert(plan({profile: 0, periodMs: 700}).best.fits);
for (const periodMs of [756, 760, 763]) {
  const edge = plan({profile: 0, tenfoldPause: true, periodMs}).best;
  assert(edge.fits && edge.pacingDelay && edge.deviceBytes === 21 && edge.pacedBytes === 17);
  assert.equal(Math.ceil(edge.paced / 1000), 764);
}
const atPace = plan({profile: 0, tenfoldPause: true, periodMs: 764}).best;
assert.equal(atPace.pacedBytes, 21);
assert.equal(atPace.pacingDelay, false);
assert.equal(plan({profile: 2}).best.quiet, 2001);
assert.equal(plan({profile: 2}).best.nominalPause, 2001);
const longFrame = plan({profile: 2, bytes: 200}).best;
assert(longFrame.air > 200000 && longFrame.nominalPause === 10 * longFrame.air);
assert.equal(plan({profile: 3}).best.nominalPause, 2001);
assert.deepEqual(plan({profile: 2, bytes: 200, tenfoldPause: true}).best, longFrame);
assert.equal(base.perHour, 24733440);
assert.equal(base.load, 0.0740352);
assert.equal(base.floorMs, data.profiles[0].sizes['7/5'][19][3]);
assert.equal(base.maxBytes, 245);
assert.equal(base.burstUs, 4 * base.paced + base.slot);
assert.equal(plan({burst: 1}).best.burstUs, base.slot);
assert.equal(plan({nodes: 1}).best.perHour, base.perHour);
assert.equal(plan({goal: "air"}).best.bw, 250);
const crowded = plan({nodes: 40});
assert.equal(crowded.rows[0].perHour, base.perHour);
assert.equal(crowded.best.load, 0.246784);
assert(crowded.best.fits);
// Even physically overlapping demand must never change a device decision.
for (const nodes of [null, 1, 16, 17, 40, 200, 100000]) {
  for (const periodMs of [null, 1, 700, 10000]) {
    const solo = plan({nodes: 1, periodMs});
    const many = plan({nodes, periodMs});
    assert.equal(many.best.index, solo.best.index);
    const withoutTraffic = ({load, ...row}) => row;
    assert.deepEqual(many.rows.map(withoutTraffic), solo.rows.map(withoutTraffic));
    if (nodes === null || periodMs === null) assert.equal(many.best.load, null);
  }
}
assert(plan({nodes: 200}).best.load > 1);
const event = plan({nodes: null, periodMs: null}).best;
assert(event.fits && event.perHour === null && event.scheduledUs === null);
assert.equal(event.deviceBytes, event.maxBytes);
assert(!plan({periodMs: null, profile: 0, bytes: 246}).best);
const batch = plan({profile: 0, bytes: 40, periodMs: 60000, burst: 100}).best;
assert.equal(batch.scheduledUs, 99 * 60000000 + batch.slot);
assert(batch.scheduledUs > batch.burstUs);
for (const patch of [{periodMs: 0}, {frequency: 922300}, {frequency: 923201},
     {bytes: 0}, {bytes: 251}, {power: 11}, {power: -10}, {nodes: 1.5},
     {nodes: NaN}, {nodes: 0}, {periodMs: NaN}, {sf: 6}, {burst: 0}, {cr: 9}]) {
  assert(plan(patch).errors.length && !plan(patch).best);
}
assert.equal(plan({bytes: 246, frequency: 923200}).best, null);
assert.equal(plan({bytes: 245, frequency: 923200}).best.maxBytes, 245);
assert.equal(plan({bytes: 250}).best.bw, 250);
assert.equal(plan({bytes: 250}).best.sense, 6000);
assert.equal(plan({frequency: 928000}).best.sense, 1000);
assert.equal(plan({frequency: 920600}).best.sense, 6000);
assert.equal(plan({periodMs: 1}).best.perHour, null);
assert(plan({periodMs: 1}).best.causes.includes("Device spacing"));
const edge = plan({profile: 0, periodMs: base.floorMs}).best;
assert(edge.fits);
assert(!plan({profile: 0, periodMs: base.floorMs - 1}).best.fits);
assert(base.needsReview && !base.requiresPeerChange);
assert.equal(base.deviceBytes, base.maxBytes);
assert.match(plan({frequency: 922300}).errors[0], /CH32\/33/);
assert(!plan({frequency: 923500, profile: 1}).best);
assert(plan({frequency: 923500, profile: 3}).best);
const narrow = data.profiles[0].sizes["7/5"];
assert.equal(narrow.filter(([,r]) => r <= 100000).length, 42);
assert.equal(narrow[41][1], 99422);
assert.equal(narrow[42][1], 104547);
assert.equal(plan({profile: 0, sf: 10, bytes: 20}).rows[0].rejectedAir, 411648);
assert.equal(plan({profile: 0, sf: 10, bytes: 20}).rows[0].rejectedReservation, 0);
assert.equal(base.coldBurstUs, base.burstUs + 4000000);
assert.equal(crowded.best.deviceBytes, base.deviceBytes);
assert(!crowded.best.requiresPeerChange);
assert(!plan({frequency: 923300, profile: 0}).best);
const fast = plan({periodMs: 700, profile: 0, nodes: 1}).best;
assert.equal(fast.deviceBytes, narrow.filter(sample => sample[3] <= 700).length);
assert(plan({periodMs: 600, profile: 0}).best.causes.includes("Hourly budget"));
const overflow = plan({profile: 0, bytes: 246});
assert.match(overflow.errors.join(" "), /245 B.*1 B/);
assert.equal(overflow.rows[0].rejectedReservation, 401500);
assert.equal(overflow.rows[0].excessBytes, 1);
assert.equal(plan({profile: 3, bytes: 242}).rows[0].rejectedReservation, 201704);
assert.equal(plan({profile: 0, sf: 10, bytes: 20}).rows[0].maxBytes, 19);
assert.match(plan({profile: 0, sf: 11}).errors[0], /No application byte/);
assert.match(plan({bytes: 251}).errors[0], /250 B.*1 B/);
// At every device interval boundary, match the C++ catalog independently of sender count.
for (const [profile, p] of data.profiles.entries()) {
  const sizes = p.sizes["7/5"];
  for (const bytes of [1, 20, sizes.length]) {
    const periodMs = sizes[bytes - 1][3];
    assert(plan({profile, bytes, periodMs, nodes: 400}).best.fits);
    assert(!plan({profile, bytes, periodMs: periodMs - 1, nodes: 1}).best.fits);
  }
}
console.log("Planner ranking, channel matching and load checks passed.");

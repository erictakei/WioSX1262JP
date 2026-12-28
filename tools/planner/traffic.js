// AI and terminal entry point. Read a JSON scenario on stdin, without radio access.
"use strict";
const {execFileSync} = require("node:child_process");
const {readFileSync} = require("node:fs");
const {planTraffic} = require("./timeline");
const {trafficSketch} = require("./sketch");

try {
  const mode = process.argv[2];
  if (process.argv.length > 3 || (mode && mode !== "--sketch" && mode !== "--events"))
    throw Error("Usage: node tools/planner/traffic.js [--events | --sketch] < requests.json");
  const input = JSON.parse(readFileSync(0, "utf8"));
  const data = JSON.parse(execFileSync(__dirname + "/build", ["--data"], {maxBuffer: 8 * 1024 * 1024}));
  const plan = planTraffic(data, input);
  if (mode === "--sketch") process.stdout.write(trafficSketch(plan));
  else {
    const {events, ...summary} = plan;
    summary.packets = events.length;
    summary.firstDelay = events.find(e => e.waitMs) || null;
    summary.firstBudgetWait = events.find(e => e.reasons.includes("Hourly budget")) || null;
    summary.assumptions = "One idle radio after startup, clear channel, finite requests, no retries. " +
      "Verify hardware and actual history before TX. Waiting shifts later requests.";
    if (mode === "--events") summary.events = events;
    console.log(JSON.stringify(summary));
  }
} catch (error) {
  console.error(JSON.stringify({error: error.message}));
  process.exitCode = 2;
}

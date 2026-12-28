"""Exercise tool output, exit status and input rejection without touching SPI."""

import json
import subprocess


def check(expected, *args):
    result = subprocess.run(["./tools/check", *args], capture_output=True, text=True)
    assert result.returncode == expected, (args, result.stderr, result.stdout)
    if expected == 64:
        assert not result.stdout and "argument" in result.stderr
        return
    data = json.loads(result.stdout)
    assert data["offline"] is True
    statuses = {0: "verification_required", 2: "error", 3: "unsupported"}
    assert data["status"] == statuses[expected]
    issues = {i["code"]: i["level"] for i in data["issues"]}
    expected_verify = {"schedule"} if "applicationBytes" in data["settings"] else set()
    assert {key for key, level in issues.items() if level == "verify"} == expected_verify | {
        "antenna", "host", "detection", "measuredEmission"
    }
    return data, issues


size = "payloadBytes=20"
report, findings = check(0, size, "periodMs=30000")
assert len(findings) == 4 and report["airtimeUs"] == 56576
assert report["hourlyUs"] == 6789120 and report["minPauseUs"] == 50000
assert report["settings"]["frequencyKHz"] == 923200
assert report["settings"]["powerDbm"] == 8
for power in (-9, 5, 10):
    override, _ = check(0, size, f"powerDbm={power}")
    assert override["settings"]["powerDbm"] == power
    assert override["airtimeUs"] == report["airtimeUs"]
assert check(2, size, "powerDbm=11")[1]["power"] == "error"
assert report["settings"]["busyDbm"] == -80
assert check(2, size, "busyDbm=-85")[1]["threshold"] == "error"
assert check(2, "applicationBytes=9", "busyDbm=-79")[1]["threshold"] == "error"
assert check(2, size, "senseUs=127")[1]["senseDuration"] == "error"
assert check(0, size, "senseUs=128", "busyDbm=-80")[0]["minPauseUs"] == 2001
assert check(3, size, "senseUs=20001")[1]["dwellRange"] == "unsupported"
assert check(2)[1]["length"] == "error"
_, findings = check(2, size, "powerDbm=14", "frequencyKHz=923300")
assert findings["power"] == findings["frequency"] == "error"
assert check(0, "payloadBytes=23")[0]["airtimeUs"] == 61696
assert check(3, size, "sf=6")[1]["modulation"] == "unsupported"
for bad in (size, "power=5", "sf=7.0", "periodMs=2147483648", "busyDbm="):
    check(64, size, bad)
packet, findings = check(0, "applicationBytes=9")
assert packet["settings"]["payloadBytes"] == 14 and packet["reservedUs"] == 53344
assert packet["minPauseUs"] == 50000
assert packet["settings"]["nvsWriteIntervalSec"] == 300
assert packet["settings"]["persistAirtime"] == 0
assert check(0, size, "persistAirtime=1")[0]["settings"]["persistAirtime"] == 1
event, findings = check(0, "applicationBytes=20", "periodMs=0")
assert event["reservedUs"] == 68704 and event["hourlyUs"] == 0
assert event["settings"]["tenfoldPause"] == 0
assert event["requiredPauseUs"] == event["minPauseUs"] == 50000
extended, issues = check(2, "applicationBytes=20", "periodMs=700", "tenfoldPause=1")
assert extended["settings"]["tenfoldPause"] == 1
assert extended["requiredPauseUs"] == 50000 and extended["minPauseUs"] == 687040
assert issues["pause"] == "error" and "hourly" not in issues
assert check(0, "applicationBytes=20", "tenfoldPause=1", "periodMs=756")[0]["minPauseUs"] == 687040
assert check(0, "payloadBytes=25", "tenfoldPause=1")[0]["minPauseUs"] == 616960
check(64, size, "tenfoldPause=2")
check(64, size, "tenfoldPause=1", "tenfoldPause=0")
assert findings["schedule"] == "verify"
assert check(2, "applicationBytes=20", "periodMs=-1")[1]["period"] == "error"
assert check(2, size, "periodMs=0")[1]["period"] == "error"
check(64, size, "persistAirtime=2")
check(64, size, "persistAirtime=0", "persistAirtime=1")
assert check(0, size, "nvsWriteIntervalSec=0")[0]["settings"]["nvsWriteIntervalSec"] == 0
assert check(2, size, "nvsWriteIntervalSec=-1")[1]["storageInterval"] == "error"
assert packet["timeoutTicks"] == 3286 and findings["schedule"] == "verify"
assert check(2, "applicationBytes=250")[1]["burst"] == "error"
assert check(2, "applicationBytes=-1")[1]["length"] == "error"
assert check(2, "applicationBytes=9", "periodMs=500")[1]["hourly"] == "error"
check(64, size, "applicationBytes=9")
check(64, "applicationBytes=9", "applicationBytes=8")
print("Offline JSON and CLI checks passed.")

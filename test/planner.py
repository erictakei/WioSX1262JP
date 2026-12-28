"""Verify offline catalog boundaries and compare profiles to the native JSON checker."""
import json
import pathlib
import shutil
import subprocess
import tempfile
import os

raw = subprocess.check_output(["tools/planner/build", "--data"])
data = json.loads(raw)
assert data["header"] == 5 and data["capacity"] == 250
# Optional inputs must never force an assumed schedule or a fleet policy.
page = pathlib.Path("tools/planner/page.html").read_text()
# The tab keeps the full title. Only the second line of the heading changes language.
ja = "日本向けLoRa送信プランナー"
en = "LoRa Transmission Planner for Japan"
assert f'<title data-ja="Wio-SX1262 {ja}">Wio-SX1262 {en}</title>' in page
assert f'<h1><span class="model">Wio-SX1262</span> <span data-ja="{ja}">{en}</span></h1>' in page
# Users can navigate from the repository to Pages and back to installation.
for guide in ("README.md", "README.ja.md", "docs/planner.md"):
    assert "](https://erictakei.github.io/WioSX1262JP/)" in pathlib.Path(guide).read_text()
# The product name, GitHub link and build number stay in that order in both languages.
header = page.split("<header>", 1)[1].split("</header>", 1)[0]
assert header.index("WioSX1262JP</b>") < header.index("<a ") < header.index('id="build"')
link = header.split("<a ", 1)[1].split("</a>", 1)[0]
assert '<svg aria-hidden="true"' in link and link.endswith("</svg>GitHub")
assert 'target="_blank" rel="noopener"' in link
base = "https://github.com/erictakei/WioSX1262JP/blob/main/"
export = page.split('id="export">', 1)[1].split("</section>", 1)[0]
for attr, name, title in (("href", "README.md", "Installation"),
                          ("data-href-ja", "README.ja.md", "インストール")):
    assert f'{attr}="{base}{name}"' in link
    assert f'{attr}="{base}{name}#{title.lower()}"' in export
    assert f"## {title}\n" in pathlib.Path(name).read_text()
assert "opens in a new tab" in header and "新しいタブで開く" in header
# One data entry drives the packet and schedule checks together.
for obsolete in ("modeGuide", "packetMode", "timelineMode", "transferNote", "このツールは実機に接続しません"):
    assert obsolete not in page
for field in ('data-ja="データの種類"', 'data-ja="定期"', 'data-ja="突発"', 'class="interval"',
              'class="occurrence"', 'data-ja="不定期（回数未定）"', 'Irregular (count unknown)'):
    assert field in page
# Help buttons are siblings, never children of a label that could change a value.
for field in ("size", "nodes", "pause", "filter"):
    assert f'data-help="{field}"' in page
assert '"$dir/help.js"' in pathlib.Path("tools/planner/build").read_text()
tag = page.split('<input id="nodes"', 1)[1].split(">", 1)[0]
assert "required" not in tag and "value=" not in tag
for filename in ("page.html", "view.js", "plan.js"):
    code = pathlib.Path("tools/planner", filename).read_text()
    for token in ('"target"', 'Channel target', 'maxNodes', 'loadFloor', 'slotLoad'):
        assert token not in code, (filename, token)
assert data["budget"] == 360000000 and data["hourUs"] == 3600000000
assert len(data["profiles"]) == 4 and data["powers"] == list(range(-9, 11))
assert "923.2 MHz is CH37" in pathlib.Path("docs/japan-giteki.md").read_text()
with tempfile.TemporaryDirectory() as tmp:
    exe = pathlib.Path(tmp) / "check"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Isrc",
                    "src/Settings.cpp", "tools/check.cpp", "-o", exe], check=True)
    grids = {(125, 6000): (920600, 923400), (250, 6000): (920700, 923300),
             (125, 1000): (922400, 928000), (250, 1000): (922500, 927900)}
    for p in data["profiles"]:
        start, end = grids.pop((p["bw"], p["sense"]))
        assert p["channels"] == [v for v in range(start, end + 1, 200) if v != 922300]
        assert p["limit"] == (200000 if p["bw"] == 250 and p["sense"] == 1000 else 400000)
        assert 922300 not in p["channels"] and p["center"] in p["channels"]
        for key, sizes in p["sizes"].items():
            sf, cr = key.split("/")
            rejected = p["rejected"][key]
            assert len(sizes) + len(rejected) == data["capacity"]
            assert all((r or a) >= p["limit"] for a, r in rejected)
            assert all(sample[1] < p["limit"] for sample in sizes)
            for index in sorted({1, len(sizes), len(sizes) + 1} - {0}):
                period = sizes[index - 1][3] if index <= len(sizes) else 60000
                query = [exe, f"applicationBytes={index}", f"frequencyKHz={p['center']}",
                         f"bandwidthKHz={p['bw']}", f"senseUs={p['sense']}",
                         f"senseWidthKHz={p['width']}", f"sf={sf}", f"codingRate={cr}",
                         f"periodMs={period}"]
                run = subprocess.run(query, capture_output=True)
                result = json.loads(run.stdout)
                if index <= len(sizes):
                    assert run.returncode == 0 and result["status"] == "verification_required"
                    assert sizes[index - 1][:3] == [result[k] for k in
                           ("airtimeUs", "reservedUs", "minPauseUs")]
                    extended, minimum = sizes[index - 1][5:]
                    alt = query[:-1] + ["tenfoldPause=1", f"periodMs={minimum}"]
                    extra = json.loads(subprocess.check_output(alt))
                    assert extra["minPauseUs"] == extended
                    assert extra["requiredPauseUs"] == result["minPauseUs"]
                else:
                    assert run.returncode == 2
                    if rejected:
                        assert rejected[0] == [result["airtimeUs"], result["reservedUs"]]
                    assert any(i["code"] in ("length", "burst") for i in result["issues"])
    assert not grids
print("All catalog profile boundaries match tools/check.")
if shutil.which("node"):
    subprocess.run(["node", "test/planner.js"], input=raw, check=True)
    subprocess.run(["node", "test/planner-help.js"], input=raw, check=True)
    subprocess.run(["node", "test/language.js"], input=raw, check=True)
    with tempfile.TemporaryDirectory() as tmp:
        ledger = pathlib.Path(tmp) / "timeline"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-Itest/fakes", "-Isrc",
                        "src/Settings.cpp", "test/timeline.cpp", "-o", ledger], check=True)
        subprocess.run(["node", "test/timeline.js", ledger], input=raw, check=True)

        # Compile the actual CLI output and exercise it offline.
        sketch = pathlib.Path(tmp) / "TrafficPlan.ino"
        requests = {"tenfoldPause": True, "traffic": "0,20,10000,3\n10050,8/42,0,2"}
        sketch.write_bytes(subprocess.check_output(["node", "tools/planner/traffic.js", "--sketch"],
                                                   input=json.dumps(requests).encode()))
        replay = pathlib.Path(tmp) / "replay"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-DARDUINO_XIAO_ESP32S3", "-DCONFIG_IDF_TARGET_ESP32S3", "-Itest/fakes",
                        "-Isrc", "-I", tmp, "src/Settings.cpp", "src/Receiver.cpp",
                        "test/traffic_sketch.cpp", "-o", replay], check=True)
        subprocess.run([replay], check=True)
        subprocess.run([replay, "busy"], check=True)
else:
    print("Planner UI calculation tests skipped (optional Node.js runtime missing).")

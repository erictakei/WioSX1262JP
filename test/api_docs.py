"""Check public documentation, Arduino examples and packet timing offline."""

import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


api = Path("docs/api.md").read_text(encoding="utf-8")
readme = Path("README.md").read_text(encoding="utf-8")
metadata = Path("library.properties").read_text(encoding="utf-8").splitlines()
# Arduino discovery, public headers and the documented include must agree.
name = "WioSX1262JP"
assert f"name={name}" in metadata and f"includes={name}.h" in metadata
assert f"url=https://github.com/erictakei/{name}" in metadata
assert f"#include <{name}.h>" in api
header = f"{name}.h"
assert (Path("src") / header).is_file() and f"<{header}>" in readme
# Both text helpers and the full radio must work with the IDE's single include.
for sketch in Path("examples").glob("*/*.ino"):
    includes = re.findall(r"^#include <(Wio[^>]+)>", sketch.read_text(encoding="utf-8"), re.M)
    assert includes == [header], sketch
assert "author=Eric TAKEI" in metadata and "maintainer=Eric TAKEI" in metadata
assert "board-to-board (B2B)" in readme
assert "Giteki (技適)" in readme and "113991436-TELEC.pdf" in readme
for name in ("api", "getting-started"):
    assert f"(docs/{name}.md)" in readme

# Keep the sketches readable with just the IDE open.
def check_layout(source):
    assert source.startswith("// ")
    assert not re.search(r"^[^/\n]*\S[ \t]+//", source, re.M)
    assert not re.search(r"^\s+using\b", source, re.M)


for sketch in Path("examples").glob("*/*.ino"):
    if sketch.stem == "SimpleReceiver":
        continue  # Preserve the existing reference sketch.
    source = sketch.read_text()
    check_layout(source)
    if sketch.stem in ("SimpleSender", "PeriodicSensor"):
        assert len(source.splitlines()) <= 20, sketch
        assert not re.search(r"\b(const|constexpr|auto|snprintf)\b", source), sketch


# Each quick example is a complete sketch. Stub only the Arduino core for syntax checks.

def quick_examples(text):
    top, _ = text.split("## Seeed Studio", 1)
    sender, receiver = re.findall(r"```arduino\n(.*?)```", top, re.S)
    assert 'LoRaJP.send("hello")' in sender and "TxState::wait" in sender
    assert "delay(60000);" in sender and "delay(100);" in sender
    assert "LoRaJP.receive()" in receiver and "LoRaJP.message()" in receiver
    # Both sketches are intended to be pasted directly into an empty IDE window.
    for sketch, device in ((sender, 5), (receiver, 2)):
        # Both IDs must take effect at initialization on each board.
        setup = re.sub(r"//.*", "", sketch).split("void setup()", 1)[1].split("void loop()", 1)[0]
        before_begin, _ = setup.split("LoRaJP.begin()", 1)
        assert "LoRaJP.setNetworkId(1234);" in before_begin
        assert f"LoRaJP.setDeviceId({device});" in before_begin
        check_layout(sketch)
        assert len(sketch.splitlines()) <= 20
    return sender, receiver


core = """struct Monitor { void begin(int); void println(const char*); };
extern Monitor Serial;
unsigned long millis();
void delay(int);
"""
for code in quick_examples(readme):
    assert code.startswith("// ") and "#include <WioSX1262JP.h>" in code
    assert "void setup()" in code and "void loop()" in code
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Isrc", "-x", "c++",
                    "-fsyntax-only", "-"], input=core + "\n" + code, text=True, check=True)

# The detailed guide reproduces the complete IDE examples, including their comments.
tutorial = Path("docs/getting-started.md").read_text(encoding="utf-8")
for name in ("SimpleSender", "SimpleReceiver"):
    sketch = Path(f"examples/{name}/{name}.ino").read_text(encoding="utf-8")
    assert f"```arduino\n{sketch}```" in tutorial, name
    assert "void setup()" in sketch and "void loop()" in sketch
guide = Path("docs/japan-giteki.md").read_text(encoding="utf-8")
for heading in ("Match the actual hardware", "What Seeed support explained",
                "How the library applies the evidence", "Frequency, sensing and timing"):
    anchor = heading.lower().replace(",", "").replace(" ", "-")
    assert f"## {heading}\n" in guide and f"(japan-giteki.md#{anchor})" in tutorial
for path in ("docs/settings.md", "docs/japan-giteki.md"):
    assert set(re.findall(r"\bBW(\d+)\b", Path(path).read_text())) == {"125", "250"}

# Keep the published translations navigable and their examples and sources identical.
for path in map(Path, ("README.md", "docs/getting-started.md", "docs/japan-giteki.md")):
    localized = path.with_suffix(".ja.md")
    en, ja = (file.read_text(encoding="utf-8") for file in (path, localized))
    for text, link in ((en, f"[日本語]({localized.name})"), (ja, f"[English]({path.name})")):
        if path.name == "README.md":
            notice, _, body = text.partition("\n\n")
            assert notice.startswith("> [!WARNING]\n> ")
            assert ("Please do not use" if text == en else "ご利用はお控えください") in notice
            # GitHub underlines H1 and H2. Keep a single divider after the plain subtitle.
            assert re.match(r"^### WioSX1262JP\n+[^#\n][^\n]*\n\n---\n\n", body)
            assert "WioSX1262JP/archive/refs/heads/main.zip" in text
            # HTML image sources are outside the Markdown link check below.
            for photo in ("images/wio-sx1262.jpg", "images/lora-antenna-860-930M-A-03.jpg"):
                assert f'src="{photo}"' in text and Path(photo).is_file(), photo
        assert link in text.split("\n## ", 1)[0], path
    assert re.findall(r"\]\((https://[^)]+)\)", en) == re.findall(r"\]\((https://[^)]+)\)", ja)
    if path.name == "README.md":
        # Only comments differ between the localized quick sketches.
        for left, right in zip(quick_examples(en), quick_examples(ja)):
            assert re.sub(r"//.*", "", left) == re.sub(r"//.*", "", right)
    else:
        assert re.findall(r"```.*?```", en, re.S) == re.findall(r"```.*?```", ja, re.S)
    if path.name == "getting-started.md":
        # Help readers find every installed example and tell which ones transmit.
        for text in (en, ja):
            for sketch in Path("examples").glob("*/*.ino"):
                assert f"| [{sketch.stem}](../{sketch}) | " in text, sketch
    for source, text in ((path, en), (localized, ja)):
        for href in re.findall(r"\]\(([^)]+)\)", text):
            if href.startswith("https://"):
                continue
            filename, _, fragment = href.partition("#")
            target = source.parent / filename if filename else source
            assert target.is_file(), href
            if fragment:
                headings = re.findall(r"^#{1,6} (.+)$", target.read_text(encoding="utf-8"), re.M)
                anchors = {re.sub(r"[^\w -]", "", h.lower()).replace(" ", "-") for h in headings}
                assert fragment in anchors, (source, href)
readme_ja = Path("README.ja.md").read_text(encoding="utf-8")
assert "(docs/getting-started.ja.md)" in readme_ja
assert "(docs/japan-giteki.ja.md#seeedの技術サポートからの回答)" in readme_ja

# Compile only the pure planner. No example in this test can reach the radio.
snippet, = re.findall(r"```cpp\n(.*?)\n```", api, re.S)
with TemporaryDirectory() as tmp:
    exe = Path(tmp) / "api"
    subprocess.run(
        [os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
         "-Isrc", "src/Settings.cpp", "-x", "c++", "-", "-o", str(exe)],
        input=snippet + "\n", text=True, check=True,
    )
    output = subprocess.check_output([str(exe)], text=True).splitlines()

# Public links must work in a source archive as well as in a developer checkout.
local_notes = Path("docs/personal").resolve()
for doc in [*Path(".").glob("*.md"), *Path("docs").glob("*.md")]:
    for href in re.findall(r"\]\(([^)]+)\)", doc.read_text(encoding="utf-8")):
        name = href.partition("#")[0]
        if not name or "://" in name:
            continue
        target = (doc.parent / name).resolve()
        assert local_notes not in target.parents and target.is_file(), (doc, href)

# Check both bandwidths. All five expected times are in microseconds.
cases = (
    ("applicationBytes=9 periodMs=30000", (6000, 46336, 53344, 50000, 6401280)),
    ("applicationBytes=9 bandwidthKHz=250 frequencyKHz=923300 senseWidthKHz=400 senseUs=1000",
     (1000, 23168, 30172, 2001, 3620640)),
)
profiles = []
for args, expected in cases:
    report = json.loads(subprocess.check_output(["./tools/check", *args.split()]))
    assert report["offline"] and report["status"] == "verification_required"
    actual = (report["settings"]["senseUs"], report["airtimeUs"], report["reservedUs"],
              report["minPauseUs"], report["hourlyUs"])
    assert actual == expected, (args, actual, expected)
    profiles.append(report)
assert output[-1] == f"Reserved {profiles[0]['reservedUs']} us"
assert set(output[:-1]) == {f"{item['code']} - {item['message']}" for item in profiles[0]["issues"]}
print("Public links, API example and both timing checks passed.")

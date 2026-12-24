"""Assemble the local K-Man 2 sketch. No network or plug-in host required."""
from pathlib import Path
from base64 import b64encode
import re
import json

root = Path(__file__).resolve().parent
if (root.parent / "assets").is_dir():
    brand = root.parent / "assets/brand"
    old = root.parent / "assets/resources"
else:
    suite = root.parents[2]
    brand = suite / "design/OCULUS"
    old = suite / "Projects/kman/resources"


def uri(file, mime):
    return "data:" + mime + ";base64," + b64encode(file.read_bytes()).decode("ascii")


def source(name):
    return (root / "src" / name).read_text(encoding="utf-8")


content = source("editor.html").replace("@STYLE@", source("editor.css"))
content = content.replace("@AUDIO@", source("sound.js")).replace(
    "@EDITOR@", "\n".join(source(name) for name in ("view.js", "tuning.js", "noise.js", "presets.js", "editor.js"))
)
presets = root.parent / 'source/presets'
factory = json.loads((presets / 'Factory.json').read_text(encoding='utf-8'))
sounds = {key: json.loads((presets / name).read_text(encoding='utf-8-sig'))
          for key, name in factory.items()}
content = content.replace("@FACTORY@", json.dumps(sounds, separators=(",", ":")).replace("<", "\\u003c"))
table = (root.parent / 'source/dsp/reference/NoiseGainTable.cpp').read_text(encoding="utf-8")
rows = re.findall(r"\{\d+,\s*([0-9eE+., \-]+)\}", table)
assert len(rows) == 128
content = content.replace("@NOISE_GAINS@", "[" + "],[".join(rows) + "]")
design = (root.parent / "source/dsp/NoiseDesign.inc").read_text(encoding="utf-8")
bank = json.loads(re.sub(r"//.*", "", design).replace("{", "[").replace("}", "]"))
assert len(bank[1]) == 4 and all(count == len(stages) <= 8 for count, _, stages in bank[1])
content = content.replace("@NOISE_DESIGN@", json.dumps(bank))
for key, asset, mime in [
    ("COIN", brand / "assets/Artifact/oculus-coin.png", "image/png"),
    ("WORD", old / "images/wordmark_2x.png", "image/png"),
    ("DISPLAY", brand / "fonts/oculus-display-bold.woff2", "font/woff2"),
    ("TEXT", brand / "fonts/oculus-text-regular.woff2", "font/woff2"),
    ("MEDIUM", brand / "fonts/oculus-text-medium.woff2", "font/woff2"),
    ("MONO", old / "fonts/JetBrainsMono-Regular.ttf", "font/ttf"),
    ("MONOBOLD", old / "fonts/JetBrainsMono-Bold.ttf", "font/ttf"),
]:
    content = content.replace("@" + key + "@", uri(asset, mime))

content = content.replace("@OFL@", (old / "fonts/OFL.txt").read_text(encoding="utf-8"))
if __name__ == "__main__":
    (root / "index.html").write_text(content, encoding="utf-8")

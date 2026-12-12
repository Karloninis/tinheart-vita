"""Dean's voicemails for the Vita port: the subtitle timings from game 1's public/voice/voicemail.json as plain text
(assets/voicemail.txt). Milestone 4 adds the audio itself.
voicemail.txt: "N <key> <duration> <file>" starts a message, then "L <start> <end> <text>" per line."""
import json, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
d = json.load(open("/home/claude/closing-time/public/voice/voicemail.json"))
out = []
for key, vm in d["nights"].items():
    out.append(f"N {key} {vm['duration']} {vm['file']}")
    for l in vm["lines"]:
        out.append(f"L {l['start']} {l['end']} {l['text']}")
os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
open(os.path.join(ROOT, "assets", "voicemail.txt"), "w", encoding="utf-8").write("\n".join(out) + "\n")
print(len(d["nights"]), "voicemails,", sum(len(v["lines"]) for v in d["nights"].values()), "lines")

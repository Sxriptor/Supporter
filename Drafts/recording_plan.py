"""Run py Drafts/recording_plan.py to rebuild the recording sheet offline."""
import csv
from pathlib import Path
from collections import defaultdict

root = Path(__file__).resolve().parent
def read(name):
    with (root / name).open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))

cast = defaultdict(list)
for row in read("cast.csv"):
    assert len(row["VoiceID"]) == 20, row
    cast[row["Role"]].append(row)
counts = defaultdict(int)
sheet = []
def add(role, cue, tone, words, meaning="", usage="Radio"):
    if role == "System":
        usage = "System"
    counts[cue] += 1
    n = counts[cue]
    pool = cast[role]
    actor = pool[sum(r[0] == role for r in sheet) % len(pool)]
    sheet.append([role, actor["VoiceID"], actor["Language"], usage, cue, n,
                  tone, words, meaning, f"vo_{cue}_{n}", actor.get("VoiceLanguage") or actor["Language"]])

for r in read("Nightjar-Voice-Lines.csv"):
    add(r["Voice"], r["Cue"], r["Delivery"], r["Words"])

for line in (root / "extra-lines.txt").read_text(encoding="utf-8-sig").splitlines():
    if not line or line.startswith("#"):
        continue
    role, cue, tone, *takes = line.split("|")
    for take in takes:
        words, _, gloss = take.partition("=")
        usage = "Vocal effect" if cue.startswith("cry_") else "Local" if cue.startswith("enemy_") else "Radio"
        add(role, cue, tone, words, gloss, usage)

assert set(cast) == {r[0] for r in sheet}
assert len({r[9] for r in sheet}) == len(sheet)
with (root / "Recording-Plan.csv").open("w", encoding="utf-8-sig", newline="") as f:
    writer = csv.writer(f)
    writer.writerow("Role VoiceID Language Usage Cue Take Delivery Words EnglishMeaning Filename VoiceLanguage".split())
    writer.writerows(sheet)
print(len(sheet), "takes", len(counts), "cues", len(cast), "roles")

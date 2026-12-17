"""Fail closed on missing or contradictory direct-start evidence."""
import hashlib
from pathlib import Path
import re


def verify_build(root: Path, hashes: dict[str, str]):
    for name, digest in hashes.items():
        with (root / name).open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != digest.lower():
                raise ValueError(f"mixed build: {name}")


def verify(log: str, red: int, blue: int, *, rules="pride", weight="hw", pad="none", mode="exhibition"):
    owners = {"none": (-1, -1), "red": (0, -1), "blue": (-1, 0), "both": (0, 1)}
    classes = ("hw", "lhw", "mw", "ww", "lw", "fw", "bw")
    if mode not in ("exhibition", "practice") or rules not in ("ufc", "pride") or pad not in owners or weight not in classes:
        raise ValueError("invalid expected preset")
    pride = rules == "pride"
    if pride and weight not in ("hw", "mw", "ww", "lw"):
        raise ValueError("invalid PRIDE class")
    a, b = owners[pad]
    swaps = re.findall(r"\[titles\] champion [^\r\n]* moved to the red corner[^\r\n]*", log)
    if swaps:
        expected = f"[titles] champion {blue} moved to the red corner (challenger {red} blue)"
        if mode == "practice" or swaps != [expected] or not log.find("[direct] load") < log.find(expected) < log.find("[direct] setup"):
            raise ValueError("inconsistent title swap")
        red, blue, a, b = blue, red, b, a
    kind, stage = (17, 30) if mode == "practice" else (3, 20 if pride else 7)
    setup = f" {kind} {red} {blue} {a} {b} {int(pride)} {classes.index(weight)} {stage}"
    events = re.findall(r"\[direct\] (request|reject|load|setup|clock|bell)\b([^\r\n]*)", log)
    if ("input_script:" in log or red == blue or len(events) < 7 or events[:3] != [
            ("request", ""), ("load", ""), ("setup", setup)]
            or events[-1][0] != "bell"
            or not re.fullmatch(rf" \d+\.\d+ 0 0 {red} {blue}", events[-1][1])):
        raise ValueError("direct startup not confirmed")
    previous = -1
    for kind, fields in events[3:-1]:
        match = re.fullmatch(rf" -1 0 0 (\d+(?:\.\d+)?) {a} {b}", fields)
        if kind != "clock" or not match or not previous < float(match[1]) < float("inf"):
            raise ValueError("invalid fight clock")
        previous = float(match[1])

"""Fail closed on missing or contradictory direct-start evidence."""
import hashlib
from pathlib import Path
import re


def verify_build(root: Path, hashes: dict[str, str]):
    for name, digest in hashes.items():
        with (root / name).open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != digest.lower():
                raise ValueError(f"mixed build: {name}")


def verify(log: str, red: int, blue: int):
    events = re.findall(r"\[direct\] (request|reject|load|setup|clock|bell)\b([^\r\n]*)", log)
    if ("input_script:" in log or red == blue or len(events) < 7 or events[:3] != [
            ("request", ""), ("load", ""), ("setup", f" 3 {red} {blue} -1 -1 1 0 20")]
            or events[-1][0] != "bell"
            or not re.fullmatch(rf" \d+\.\d+ 0 0 {red} {blue}", events[-1][1])):
        raise ValueError("direct CPU startup not confirmed")
    previous = -1
    for kind, fields in events[3:-1]:
        match = re.fullmatch(r" -1 0 0 (\d+(?:\.\d+)?) -1 -1", fields)
        if kind != "clock" or not match or not previous < float(match[1]) < float("inf"):
            raise ValueError("invalid fight clock")
        previous = float(match[1])

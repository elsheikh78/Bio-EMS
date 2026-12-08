#!/usr/bin/env python3
"""Package a compiled Nano sketch for the controlled local USB provisioner."""
import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path

VERSION = "0.1.0-bench.2"


def package(source: Path, destination: Path, bootloader: str = "old", source_commit: str | None = None) -> None:
    if bootloader not in ("old", "new"):
        raise ValueError("Unsupported Nano bootloader")
    if source_commit is not None and not re.fullmatch(r"[a-f0-9]{40}", source_commit):
        raise ValueError("Invalid source commit")
    if not source.is_file():
        raise FileNotFoundError(source)
    data = source.read_bytes()
    if not data.startswith(b":") or b":00000001FF" not in data:
        raise ValueError("Expected an Arduino Intel HEX image")
    destination.mkdir(parents=True, exist_ok=True)
    target = destination / "sim.hex"
    shutil.copyfile(source, target)
    manifest = {
        "schemaVersion": 1,
        "target": "atmega328p-nano",
        "firmwareVersion": VERSION,
        "hexFile": target.name,
        "sha256": hashlib.sha256(data).hexdigest(),
        "baud": 57600 if bootloader == "old" else 115200,
    }
    # The installed provisioner parses this manifest with a strict schema.
    manifest_bytes = (json.dumps(manifest, indent=2) + "\n").encode("utf-8")
    (destination / "manifest.json").write_bytes(manifest_bytes)
    if source_commit is not None:
        evidence = {
            "schemaVersion": 1,
            "sourceCommit": source_commit,
            "bootloader": bootloader,
            "manifestSha256": hashlib.sha256(manifest_bytes).hexdigest(),
        }
        (destination / "build-evidence.json").write_text(
            json.dumps(evidence, indent=2) + "\n", encoding="utf-8"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--hex", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--bootloader", choices=("old", "new"), default="old")
    parser.add_argument("--source-commit")
    args = parser.parse_args()
    package(args.hex, args.output_dir, args.bootloader, args.source_commit)

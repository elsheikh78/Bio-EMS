"""Package only artifacts built and tested together by the bench delivery workflow."""
import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path, PurePosixPath
from zipfile import ZIP_DEFLATED, ZipFile


def digest(data):
    return hashlib.sha256(data).hexdigest()


def filehash(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def checked_member(name):
    path = PurePosixPath(name.replace("\\", "/"))
    if not path.parts or path.is_absolute() or ".." in path.parts or ":" in path.parts[0]:
        raise ValueError(f"Invalid artifact path: {name}")
    return path.as_posix()


def expected_hashes(raw):
    result = {}
    for line in raw.splitlines():
        checksum, path = line.split("  ", 1)
        path = checked_member(path)
        if not re.fullmatch("[a-fA-F0-9]{64}", checksum) or path in result:
            raise ValueError(f"Invalid checksum entry: {line}")
        result[path] = checksum.lower()
    return result


def only(root, pattern):
    matches = sorted(root.glob(pattern))
    if len(matches) != 1:
        raise ValueError(f"Expected one {pattern} in {root.name}")
    return matches[0]


def verify_setup(root, prefix):
    setup = only(root, prefix + "*-x64.exe")
    expected = expected_hashes((root / "SHA256SUMS.txt").read_text(encoding="utf-8-sig"))
    if expected != {setup.name: filehash(setup)}:
        raise ValueError(f"Setup hash mismatch: {setup.name}")
    only(root, "*.cer")
    only(root, "CERTIFICATE-THUMBPRINT.txt")
    return setup.name, expected[setup.name]


def build(source, version, artifacts, out):
    if not re.fullmatch("[0-9a-f]{40}", source) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Expected full source SHA and product version")
    client = artifacts / "client"
    manufacturer = artifacts / "manufacturer"
    main = artifacts / "main"
    nano = artifacts / "nano"
    tester = only(artifacts / "tester", "BIO-EMS-Hardware-Tester-Windows.zip")
    client_name, client_hash = verify_setup(client, "BIO-EMS-Setup-")
    manufacturer_name, _ = verify_setup(manufacturer, "BIO-EMS-Manufacturer-Tools-Setup-")
    if (version not in client_name.split("-") or version not in manufacturer_name.split("-")):
        raise ValueError("Setup product version mismatch")
    signing = json.loads((client / "build-evidence.json").read_text(encoding="utf-8-sig"))
    if signing.get("signedSetupSha256") != client_hash or signing.get("signatureStatus") != "Valid":
        raise ValueError("Client signature evidence mismatch")
    manifest = json.loads((main / "manifest.json").read_text(encoding="utf-8"))
    nano_manifest = json.loads((nano / "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("sourceCommit") != source or manifest.get("reproducibleBuild") is not True:
        raise ValueError("Main must come from the same reproducible source build")
    with ZipFile(tester) as archive:
        members = {}
        for raw in archive.namelist():
            if raw.endswith(("/", "\\")):
                continue
            path = checked_member(raw)
            if path in members:
                raise ValueError("Duplicate tester archive entry")
            members[path] = raw

        def read(path):
            return archive.read(members[path])

        if read("SOURCE_COMMIT.txt").decode("utf-8-sig").strip() != source:
            raise ValueError("Tester source mismatch")
        expected = expected_hashes(read("SHA256SUMS.txt").decode("utf-8-sig"))
        if set(expected) != set(members) - {"SHA256SUMS.txt"}:
            raise ValueError("Tester manifest does not cover all files")
        for name, checksum in expected.items():
            if digest(read(name)) != checksum:
                raise ValueError(f"Tester hash mismatch: {name}")
        if json.loads(read("firmware/operating/main/manifest.json")) != manifest:
            raise ValueError("Client and Tester Main manifests differ")
        if not manifest["segments"]:
            raise ValueError("Main package contains no segments")
        for segment in manifest["segments"]:
            name = checked_member(segment["file"])
            hashes = [filehash(main / name), digest(read("firmware/operating/main/" + name))]
            if any(value != segment["sha256"] for value in hashes):
                raise ValueError(f"Client and Tester Main firmware differ: {name}")
        nano_name = checked_member(nano_manifest["hexFile"])
        hashes = [filehash(nano / nano_name), digest(read("firmware/operating/nano-old/SIM_D4.ino.hex"))]
        if any(value != nano_manifest["sha256"] for value in hashes):
            raise ValueError("Client and Tester Nano old-bootloader firmware differ")
        read("firmware/operating/nano-new/SIM_D4.ino.hex")
        read("NETWORK_QUALIFICATION.md")

    stage = out / "staged"
    stage.mkdir(parents=True)
    for source_dir, name in [(client, "01-Client-Setup"), (manufacturer, "02-Manufacturer-Setup"),
                             (main, "04-Operating-Firmware/Main"), (nano, "04-Operating-Firmware/Nano")]:
        shutil.copytree(source_dir, stage / name)
    (stage / "03-Hardware-Tester").mkdir()
    shutil.copy2(tester, stage / "03-Hardware-Tester" / tester.name)
    (stage / "BUNDLE.json").write_text(json.dumps({
        "productVersion": version, "sourceCommit": source, "mainFirmware": manifest["firmwareVersion"],
        "nanoFirmware": nano_manifest["firmwareVersion"], "status": "internal-bench-candidate",
        "physicalAcceptance": "not covered by software build", "initialCommissioning": "USB",
    }, indent=2) + "\n", encoding="utf-8")
    (stage / "START-HERE.txt").write_text(
        "Internal BIO-EMS bench candidate, not a production release.\n"
        "Verify SHA256SUMS.txt and review the client pilot signing / installation notes and the Tester guides.\n"
        "Install the matching Client and Manufacturer tools. Open the Tester archive for the Windows EXE,\n"
        "operating firmware for both Nano bootloaders and the network qualification guide.\n"
        "First enrollment of an uncommissioned Main still requires the approved USB procedure.\n"
        "Validate the physical bench separately using HQT-5. No production resources were deployed.\n",
        encoding="utf-8")
    files = sorted(path for path in stage.rglob("*") if path.is_file())
    (stage / "SHA256SUMS.txt").write_text("".join(
        f"{filehash(path)}  {path.relative_to(stage).as_posix()}\n" for path in files
    ), encoding="ascii")
    archive_path = out / f"BIO-EMS-{version}-Bench-{source[:12]}.zip"
    with ZipFile(archive_path, "w", ZIP_DEFLATED, compresslevel=3) as archive:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                archive.write(path, path.relative_to(stage).as_posix())
    (out / "BUNDLE-SHA256.txt").write_text(f"{filehash(archive_path)}  {archive_path.name}\n", encoding="ascii")
    print(archive_path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    build(args.source, args.version, args.artifacts, args.out)

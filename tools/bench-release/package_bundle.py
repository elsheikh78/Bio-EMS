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


def verify_setup(root, prefix, source, version):
    setup = only(root, prefix + "*-x64.exe")
    expected = expected_hashes((root / "SHA256SUMS.txt").read_text(encoding="utf-8-sig"))
    setup_hash = filehash(setup)
    if expected != {setup.name: setup_hash}:
        raise ValueError(f"Setup hash mismatch: {setup.name}")
    certificate = only(root, "*.cer")
    # Authenticode thumbprints are SHA-1 certificate identifiers, not file integrity checks.
    thumbprint = hashlib.sha1(certificate.read_bytes(), usedforsecurity=False).hexdigest()
    reported = only(root, "CERTIFICATE-THUMBPRINT.txt").read_text(encoding="utf-8-sig").strip().lower()
    signing = json.loads((root / "build-evidence.json").read_text(encoding="utf-8-sig"))
    if (thumbprint != reported or signing.get("signerThumbprint", "").lower() != thumbprint
            or signing.get("signedSetupSha256") != setup_hash or signing.get("signatureStatus") != "Valid"
            or signing.get("sourceCommit") != source or signing.get("productVersion") != version
            or signing.get("setupFile") != setup.name or setup.name != prefix + version + "-x64.exe"):
        raise ValueError(f"Setup signature or source evidence mismatch: {setup.name}")


def verify_nano(reference, read, tester_manifest, source, bootloader):
    manifest_path = reference / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    evidence = json.loads((reference / "build-evidence.json").read_text(encoding="utf-8"))
    if set(manifest) != {"schemaVersion", "target", "firmwareVersion", "hexFile", "sha256", "baud"}:
        raise ValueError(f"Nano {bootloader}-bootloader installed manifest fields differ")
    path = f"firmware/operating/nano-{bootloader}/SIM_D4.ino.hex"
    baud = {"old": 57600, "new": 115200}[bootloader]
    target = tester_manifest["targets"][f"nano-{bootloader}"]
    if (evidence.get("schemaVersion") != 1 or evidence.get("sourceCommit") != source
            or evidence.get("bootloader") != bootloader
            or evidence.get("manifestSha256") != filehash(manifest_path)
            or manifest.get("schemaVersion") != 1 or manifest.get("target") != "atmega328p-nano" or manifest.get("baud") != baud
            or target.get("board") != "nano" or target.get("baud") != baud
            or target.get("firmware") != manifest.get("firmwareVersion")):
        raise ValueError(f"Nano {bootloader}-bootloader source or settings mismatch")
    checksum = manifest["sha256"]
    if (target.get("images") != [{"path": path, "sha256": checksum}]
            or filehash(reference / checked_member(manifest["hexFile"])) != checksum
            or digest(read(path)) != checksum):
        raise ValueError(f"Nano {bootloader}-bootloader firmware differs")
    return manifest


def build(source, version, artifacts, out):
    if not re.fullmatch("[0-9a-f]{40}", source) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Expected full source SHA and product version")
    client = artifacts / "client"
    manufacturer = artifacts / "manufacturer"
    main = artifacts / "main"
    nano = artifacts / "nano"
    nano_new = artifacts / "nano-new"
    tester = only(artifacts / "tester", "BIO-EMS-Hardware-Tester-Windows.zip")
    verify_setup(client, "BIO-EMS-Setup-", source, version)
    verify_setup(manufacturer, "BIO-EMS-Manufacturer-Tools-Setup-", source, version)
    manifest = json.loads((main / "manifest.json").read_text(encoding="utf-8"))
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
        exe_name = "BIO-EMS-Hardware-Tester.exe"
        if exe_name not in expected:
            raise ValueError("Tester executable missing from the package")
        with archive.open(members[exe_name]) as exe:
            header = exe.read(64)
            if len(header) != 64 or header[:2] != b"MZ":
                raise ValueError("Tester executable is not a Windows program")
            address = int.from_bytes(header[60:64], "little")
            if not 64 <= address <= 1048576:
                raise ValueError("Tester executable PE header location invalid")
            exe.seek(address)
            if exe.read(4) != b"PE\0\0":
                raise ValueError("Tester executable PE header invalid")
        tester_manifest = json.loads(read("firmware/operating-manifest.json"))
        embedded_main = "firmware/operating/main/manifest.json"
        if (tester_manifest.get("source_commit") != source
                or tester_manifest.get("main_firmware_reproducible") is not True
                or tester_manifest.get("main_firmware_manifest") != {
                    "path": embedded_main, "sha256": expected[embedded_main]}
                or json.loads(read(embedded_main)) != manifest):
            raise ValueError("Client and Tester Main manifests differ")
        if not manifest["segments"]:
            raise ValueError("Main package contains no segments")
        for segment in manifest["segments"]:
            name = checked_member(segment["file"])
            hashes = [filehash(main / name), digest(read("firmware/operating/main/" + name))]
            if any(value != segment["sha256"] for value in hashes):
                raise ValueError(f"Client and Tester Main firmware differ: {name}")
        nano_manifest = verify_nano(nano, read, tester_manifest, source, "old")
        new_manifest = verify_nano(nano_new, read, tester_manifest, source, "new")
        if nano_manifest["firmwareVersion"] != new_manifest["firmwareVersion"]:
            raise ValueError("Nano old/new firmware versions differ")
        read("NETWORK_QUALIFICATION.md")

    stage = out / "staged"
    stage.mkdir(parents=True)
    for source_dir, name in [(client, "01-Client-Setup"), (manufacturer, "02-Manufacturer-Setup"),
                             (main, "04-Operating-Firmware/Main"), (nano, "04-Operating-Firmware/Nano-old"),
                             (nano_new, "04-Operating-Firmware/Nano-new")]:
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
        "For a controlled offline pilot lab only, the Manufacturer pilot-signing helper requires the\n"
        "-ManufacturerTools switch to verify its separate certificate subject and thumbprint.\n"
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

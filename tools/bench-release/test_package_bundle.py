import hashlib
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from package_bundle import build, digest

SHA = "1" * 40
VERSION = "0.20.1"


class PackageTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.inputs = self.root / "artifacts"
        for name in ("client", "manufacturer", "main", "nano", "nano-new", "tester"):
            (self.inputs / name).mkdir(parents=True)
        for name, part in (("client", ""), ("manufacturer", "-Manufacturer-Tools")):
            root = self.inputs / name
            filename = f"BIO-EMS{part}-Setup-{VERSION}-x64.exe"
            (root / filename).write_bytes(name.encode())
            checksum = digest(name.encode())
            (root / "SHA256SUMS.txt").write_text(f"{checksum}  {filename}\n")
            certificate = name.encode() + b" fixture certificate"
            thumbprint = hashlib.sha1(certificate, usedforsecurity=False).hexdigest().upper()
            (root / "pilot.cer").write_bytes(certificate)
            (root / "CERTIFICATE-THUMBPRINT.txt").write_text(thumbprint)
            (root / "build-evidence.json").write_text(json.dumps({
                "signedSetupSha256": checksum, "signatureStatus": "Valid",
                "sourceCommit": SHA, "productVersion": VERSION, "setupFile": filename,
                "signerThumbprint": thumbprint,
            }))
        main = self.inputs / "main"
        main_manifest = json.dumps({
            "sourceCommit": SHA, "reproducibleBuild": True, "firmwareVersion": "0.1.0-pilot.12",
            "segments": [{"file": "app.bin", "sha256": digest(b"main")}],
        }).encode()
        (main / "manifest.json").write_bytes(main_manifest)
        (main / "app.bin").write_bytes(b"main")
        main_path = "firmware/operating/main/manifest.json"
        operating = {
            "source_commit": SHA,
            "main_firmware_reproducible": True,
            "main_firmware_manifest": {"path": main_path, "sha256": digest(main_manifest)},
            "targets": {},
        }
        self.tester_files = {
            "SOURCE_COMMIT.txt": (SHA + "\r\n").encode(),
            "NETWORK_QUALIFICATION.md": b"guide",
            "BIO-EMS-Hardware-Tester.exe": b"MZ" + bytes(58) + (64).to_bytes(4, "little") + b"PE\0\0",
            main_path: main_manifest,
            "firmware/operating/main/app.bin": b"main",
        }
        for folder, variant, baud in [("nano", "old", 57600), ("nano-new", "new", 115200)]:
            nano = self.inputs / folder
            data = variant.encode()
            checksum = digest(data)
            (nano / "sim.hex").write_bytes(data)
            (nano / "manifest.json").write_text(json.dumps({
                "hexFile": "sim.hex", "sha256": checksum, "firmwareVersion": "0.1.0-bench.2",
                "target": "atmega328p-nano", "schemaVersion": 1, "baud": baud,
            }))
            manifest_bytes = (nano / "manifest.json").read_bytes()
            (nano / "build-evidence.json").write_text(json.dumps({
                "schemaVersion": 1, "sourceCommit": SHA, "bootloader": variant,
                "manifestSha256": digest(manifest_bytes),
            }))
            nano_path = f"firmware/operating/nano-{variant}/SIM_D4.ino.hex"
            self.tester_files[nano_path] = data
            operating["targets"][f"nano-{variant}"] = {
                "board": "nano", "baud": baud, "firmware": "0.1.0-bench.2",
                "images": [{"path": nano_path, "sha256": checksum}],
            }
        self.tester_files["firmware/operating-manifest.json"] = json.dumps(operating).encode()
        self.make_tester()

    def make_tester(self):
        with ZipFile(self.inputs / "tester/BIO-EMS-Hardware-Tester-Windows.zip", "w") as archive:
            hashes = []
            for path, data in self.tester_files.items():
                archive.writestr(path, data)
                windows_path = path.replace("/", "\\")
                hashes.append(f"{digest(data).upper()}  {windows_path}\r\n")
            archive.writestr("SHA256SUMS.txt", "\ufeff" + "".join(hashes))

    def test_bundle_and_external_checksum(self):
        build(SHA, VERSION, self.inputs, self.root / "out")
        out = self.root / "out"
        zip_path = next(out.glob("*.zip"))
        self.assertEqual((out / "BUNDLE-SHA256.txt").read_text().split()[0],
                         digest(zip_path.read_bytes()))
        with ZipFile(zip_path) as archive:
            meta = json.loads(archive.read("BUNDLE.json"))
            self.assertEqual(meta["sourceCommit"], SHA)
            self.assertEqual(meta["initialCommissioning"], "USB")
            self.assertIn("01-Client-Setup/SHA256SUMS.txt", archive.namelist())

    def test_tester_firmware_mismatch_is_rejected(self):
        self.tester_files["firmware/operating/main/app.bin"] = b"other main"
        self.make_tester()
        with self.assertRaisesRegex(ValueError, "Main firmware differ"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_wrong_checkout_is_rejected(self):
        self.tester_files["SOURCE_COMMIT.txt"] = ("a" * 40).encode()
        self.make_tester()
        with self.assertRaisesRegex(ValueError, "Tester source mismatch"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_changed_setup_is_rejected(self):
        next((self.inputs / "client").glob("*.exe")).write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "Setup hash mismatch"):
            build(SHA, VERSION, self.inputs, self.root / "out")


    def test_missing_executable_is_rejected_even_with_self_consistent_zip(self):
        del self.tester_files["BIO-EMS-Hardware-Tester.exe"]
        self.make_tester()
        with self.assertRaisesRegex(ValueError, "Tester executable missing"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_non_windows_executable_is_rejected(self):
        self.tester_files["BIO-EMS-Hardware-Tester.exe"] = b"not a Windows program"
        self.make_tester()
        with self.assertRaisesRegex(ValueError, "not a Windows program"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_nano_new_reference_mismatch_is_rejected(self):
        (self.inputs / "nano-new/sim.hex").write_bytes(b"wrong")
        with self.assertRaisesRegex(ValueError, "Nano new-bootloader firmware differs"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_unverified_manufacturer_signer_is_rejected(self):
        file = self.inputs / "manufacturer/build-evidence.json"
        evidence = json.loads(file.read_text())
        evidence["signatureStatus"] = "UnknownError"
        file.write_text(json.dumps(evidence))
        with self.assertRaisesRegex(ValueError, "Setup signature or source evidence mismatch"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_mismatched_manufacturer_certificate_is_rejected(self):
        (self.inputs / "manufacturer/pilot.cer").write_bytes(b"other")
        with self.assertRaisesRegex(ValueError, "Setup signature or source evidence mismatch"):
            build(SHA, VERSION, self.inputs, self.root / "out")


    def test_tampered_detached_nano_evidence_is_rejected(self):
        file = self.inputs / "nano-new/build-evidence.json"
        record = json.loads(file.read_text())
        record["manifestSha256"] = "0" * 64
        file.write_text(json.dumps(record))
        with self.assertRaisesRegex(ValueError, "Nano new-bootloader source or settings mismatch"):
            build(SHA, VERSION, self.inputs, self.root / "out")

    def test_nano_generator_preserves_strict_installed_manifest(self):
        path = Path(__file__).resolve().parents[2] / "firmware/sim-d4-nano/package_firmware.py"
        spec = importlib.util.spec_from_file_location("nano_packager", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        image = self.root / "image.hex"
        image.write_bytes(b":00000001FF\n")
        target = self.root / "generated"
        module.package(image, target, "old", SHA)
        raw = (target / "manifest.json").read_bytes()
        manifest = json.loads(raw)
        self.assertEqual(set(manifest), {"schemaVersion", "target", "firmwareVersion", "hexFile", "sha256", "baud"})
        self.assertEqual(manifest["baud"], 57600)
        evidence = json.loads((target / "build-evidence.json").read_bytes())
        self.assertEqual(evidence["manifestSha256"], digest(raw))
        self.assertEqual(evidence["sourceCommit"], SHA)

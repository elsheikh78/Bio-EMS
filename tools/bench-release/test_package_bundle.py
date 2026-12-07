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
        for name in ("client", "manufacturer", "main", "nano", "tester"):
            (self.inputs / name).mkdir(parents=True)
        for name, part in (("client", ""), ("manufacturer", "-Manufacturer-Tools")):
            root = self.inputs / name
            filename = f"BIO-EMS{part}-Setup-{VERSION}-x64.exe"
            (root / filename).write_bytes(name.encode())
            checksum = digest(name.encode())
            (root / "SHA256SUMS.txt").write_text(f"{checksum}  {filename}\n")
            (root / "pilot.cer").write_bytes(b"fixture certificate")
            (root / "CERTIFICATE-THUMBPRINT.txt").write_text("fixture")
            if name == "client":
                (root / "build-evidence.json").write_text(json.dumps({
                    "signedSetupSha256": checksum, "signatureStatus": "Valid"
                }))
        main = self.inputs / "main"
        main_manifest = json.dumps({
            "sourceCommit": SHA, "reproducibleBuild": True, "firmwareVersion": "0.1.0-pilot.12",
            "segments": [{"file": "app.bin", "sha256": digest(b"main")}],
        }).encode()
        (main / "manifest.json").write_bytes(main_manifest)
        (main / "app.bin").write_bytes(b"main")
        nano = self.inputs / "nano"
        (nano / "sim.hex").write_bytes(b"old")
        (nano / "manifest.json").write_text(json.dumps({
            "hexFile": "sim.hex", "sha256": digest(b"old"), "firmwareVersion": "0.1.0-bench.2"
        }))
        self.tester_files = {
            "SOURCE_COMMIT.txt": (SHA + "\r\n").encode(),
            "NETWORK_QUALIFICATION.md": b"guide",
            "firmware/operating/main/manifest.json": main_manifest,
            "firmware/operating/main/app.bin": b"main",
            "firmware/operating/nano-old/SIM_D4.ino.hex": b"old",
            "firmware/operating/nano-new/SIM_D4.ino.hex": b"new",
        }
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

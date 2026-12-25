"""Exercise the blank-password release GUI and --base/--most2 packager offline."""
import hashlib
import json
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import MagicMock, patch

if __package__:
    from .build_release_package import STANDALONE_INSTALLER_PY, package_release, verify_next6
else:
    from build_release_package import STANDALONE_INSTALLER_PY, package_release, verify_next6


def fake_elf(*markers: bytes) -> bytes:
    header = b"\x7fELF\x01\x01" + b"\x00" * 12 + b"\x03\x00"
    return header + b"\x00".join(markers) + b"\x00"


class ReleasePackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.launcher = self.root / "build" / "release" / "BMW_NBT_Free_Installer.py"
        self.password = self.root / "local" / "password.txt"
        self.password.parent.mkdir()
        self.marker = self.root / "tools" / "f11_all_in_one_installer.py"
        self.marker.parent.mkdir()
        self.marker.touch()
        self.ns = {"__name__": "release_gui", "__file__": str(self.launcher)}
        exec(STANDALONE_INSTALLER_PY, self.ns)

    def test_next6_refuses_universal_plugin_even_with_matching_hash(self):
        name = "libNbtAndroidAutoMain.so"
        data = fake_elf(b"hud-3d-off")
        (self.root / name).write_bytes(data)
        row = {"source": "slot/" + name, "target": "{slot}/" + name,
               "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
        with self.assertRaisesRegex(ValueError, "CID F11 popup adapter ready"):
            verify_next6(self.root, {"files": [row], "f11_cid": True,
                                     "version": "NEXT6-TEST-MOST2-LIVE"})

    def test_no_password_autofill_code(self):
        self.assertNotIn("local_password", STANDALONE_INSTALLER_PY)
        self.assertNotIn("password.txt", STANDALONE_INSTALLER_PY)

    def test_gui_password_always_blank(self):
        self.password.write_text("test-only\nignored", encoding="utf-8-sig")
        tk = self.ns["tk"]
        interp = tk.Tcl()
        with patch.object(tk, "_default_root", interp), patch.dict(
                self.ns, ttk=MagicMock(), scrolledtext=MagicMock()):
            app = self.ns["ReleaseInstallerApp"](MagicMock())
            self.assertEqual(app.pass_var.get(), "")
            self.assertEqual(app.host_var.get(), "169.254.199.99")

    def test_package_base_most2_overlay(self):
        aa = self.root / "aa"
        diag = self.root / "diag"
        out = self.root / "out"
        base_zip = self.root / "base.zip"

        old_boot = b"#!/bin/sh\nold\n"
        old_cluster = b"old-cluster"
        old_decoder = b"old-decoder"
        manifest = {
            "version": "NBT-TEST",
            "layout": "slots",
            "files": [
                {
                    "source": f"slot/{name}",
                    "target": "{slot}/" + name,
                    "mode": "700",
                    "size": len(blob),
                    "sha256": hashlib.sha256(blob).hexdigest(),
                }
                for name, blob in (
                    ("boot.sh", old_boot),
                    ("nbt_cluster", old_cluster),
                    ("nbt_decoder", old_decoder),
                )
            ],
        }
        with zipfile.ZipFile(base_zip, "w") as zf:
            zf.writestr("OLD/BMW_NBT_Free_Installer.py", "def local_password(): pass\n")
            zf.writestr("OLD/payload/installer/payload/manifest.json", json.dumps(manifest))
            zf.writestr("OLD/payload/installer/payload/slot/boot.sh", old_boot)
            zf.writestr("OLD/payload/installer/payload/slot/nbt_cluster", old_cluster)
            zf.writestr("OLD/payload/installer/payload/slot/nbt_decoder", old_decoder)
            zf.writestr("OLD/payload/f11_plugins/NbtF11Dtc/libNbtF11Dtc.so", b"dtc-keep")

        new_boot = b"#!/bin/sh\r\n--live-telemetry\r\n"
        new_restart = b"#!/bin/sh\r\nf11-most-retry\r\n"
        new_reader = fake_elf(b"--live-telemetry")
        new_cluster = fake_elf(
            b"6WA CAM HUD send",
            b"\xeb\xac\xb4\xeb\xa3\x8c\xeb\xb0\xb0\xed\x8f\xac\xed\x8c\x90",
            b"6WA idle gear=",
        )
        new_decoder = fake_elf(b"f11-most-live", b"dpf_valid=", b"SOOT %+.1fg")
        new_plugin = fake_elf(b"f11-most-live", b"f11-most-retry")
        new_dtc_plugin = fake_elf(b"F11QR v1 trip sync ready")
        new_daemon = fake_elf(b"dpf_valid=")

        (aa / "scripts").mkdir(parents=True)
        (aa / "scripts" / "nbt-aa-boot.sh").write_bytes(new_boot)
        (aa / "scripts" / "nbt-aa-restart.sh").write_bytes(new_restart)
        (aa / "installer").mkdir(parents=True)
        new_installer = b"# refreshed installer\n"
        (aa / "installer" / "nbt_aa_installer.py").write_bytes(new_installer)
        (aa / "src" / "android_auto" / "decoder").mkdir(parents=True)
        (aa / "src" / "android_auto" / "decoder" / "nbt_notice.font").write_bytes(b"FONT")
        res_src = Path(__file__).resolve().parents[1] / "src" / "idrive" / "f11_diag" / "make_f11_diag_resources.py"
        (aa / "src" / "idrive" / "f11_diag").mkdir(parents=True)
        (aa / "src" / "idrive" / "f11_diag" / "make_f11_diag_resources.py").write_bytes(res_src.read_bytes())
        (aa / "build" / "most2").mkdir(parents=True)
        (aa / "build" / "most2" / "nbt_cluster").write_bytes(new_cluster)
        (aa / "build" / "most2" / "nbt_decoder").write_bytes(new_decoder)
        for name in ("Dpf", "Drive", "Xdrive"):
            (aa / "build" / "most2" / f"libNbtF11{name}.so").write_bytes(new_plugin)
        (aa / "build" / "most2" / "libNbtF11Dtc.so").write_bytes(new_dtc_plugin)
        (diag / "build" / "most").mkdir(parents=True)
        (diag / "build" / "most" / "most_dde").write_bytes(new_reader)
        (diag / "build" / "nbt_diagd_x86").write_bytes(new_daemon)
        (diag / "config").mkdir(parents=True)
        (diag / "config" / "n47d20d_dids.cfg").write_text("# cfg\n", encoding="utf-8")

        result = package_release(out, base_zip=base_zip, most2=True, root=aa, diag_root=diag)
        with zipfile.ZipFile(result) as zf:
            self.assertIsNone(zf.testzip())
            top = zf.namelist()[0].split("/")[0]
            gui_src = zf.read(f"{top}/BMW_NBT_Free_Installer.py").decode("utf-8")
            self.assertNotIn("local_password", gui_src)
            self.assertNotIn("password.txt", gui_src)
            m = json.loads(zf.read(f"{top}/payload/installer/payload/manifest.json"))
            self.assertEqual(m["version"], "NBT-TEST-MOST2-LIVE")
            self.assertEqual(len(m["files"]), 6)
            self.assertIn("slot/nbt_notice.font", [r["source"] for r in m["files"]])
            self.assertEqual(zf.read(f"{top}/payload/installer/nbt_aa_installer.py"), new_installer)
            for row in m["files"]:
                blob = zf.read(f"{top}/payload/installer/payload/{row['source']}")
                self.assertEqual(len(blob), row["size"])
                self.assertEqual(hashlib.sha256(blob).hexdigest(), row["sha256"])
            self.assertNotIn(b"\r\n", zf.read(f"{top}/payload/installer/payload/slot/boot.sh"))
            self.assertNotIn(b"\r\n", zf.read(f"{top}/payload/installer/payload/slot/restart.sh"))
            self.assertIn(b'action="202"', zf.read(f"{top}/payload/f11_plugins/NbtF11Dpf/NbtF11Dpf.xml"))
            self.assertNotIn(b'action="201"', zf.read(f"{top}/payload/f11_plugins/NbtF11Drive/NbtF11Drive.xml"))
            self.assertEqual(zf.read(f"{top}/payload/f11_plugins/NbtF11Dtc/libNbtF11Dtc.so"), new_dtc_plugin)
            self.assertIn(b'hmiState id="30"', zf.read(f"{top}/payload/f11_plugins/NbtF11Dtc/NbtF11Dtc.xml"))
            self.assertEqual(zf.read(f"{top}/payload/f11_plugins/NbtF11Dpf/libNbtF11Dpf.so"), new_plugin)
            self.assertEqual(zf.read(f"{top}/payload/diag/nbt_diagd_x86"), new_daemon)


if __name__ == "__main__":
    unittest.main()

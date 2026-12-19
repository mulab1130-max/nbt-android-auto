"""Exercise the generated GUI without a display, network or real credentials."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import MagicMock, patch

if __package__:
    from .build_release_package import STANDALONE_INSTALLER_PY
else:
    from build_release_package import STANDALONE_INSTALLER_PY


class AutofillTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.launcher = root / "build" / "release" / "BMW_NBT_Free_Installer.py"
        self.password = root / "local" / "password.txt"
        self.password.parent.mkdir()
        self.marker = root / "tools" / "f11_all_in_one_installer.py"
        self.marker.parent.mkdir()
        self.marker.touch()
        self.ns = {"__name__": "release_gui", "__file__": str(self.launcher)}
        exec(STANDALONE_INSTALLER_PY, self.ns)

    def test_missing_or_empty(self):
        self.assertEqual(self.ns["local_password"](self.launcher), "")
        self.password.write_text("\nignored")
        self.assertEqual(self.ns["local_password"](self.launcher), "")

    def test_outside_checkout(self):
        self.marker.unlink()
        self.password.write_text("test-only")
        self.assertEqual(self.ns["local_password"](self.launcher), "")

    def test_gui(self):
        self.password.write_text("test-only\nignored", encoding="utf-8-sig")
        tk = self.ns["tk"]
        interp = tk.Tcl()
        with patch.object(tk, "_default_root", interp), patch.dict(
                self.ns, ttk=MagicMock(), scrolledtext=MagicMock()):
            app = self.ns["ReleaseInstallerApp"](MagicMock())
            self.assertEqual(app.pass_var.get(), "test-only")
            app.host_var.set("example.invalid")
            self.assertEqual(app.pass_var.get(), "")


if __name__ == "__main__":
    unittest.main()

"""Run only the boot supervisor with a fake clock, process table and launcher."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class SupervisorTests(unittest.TestCase):
    def simulate(self, setup, ticks=10):
        script = Path(__file__).with_name("nbt-aa-boot.sh").read_text(encoding="utf-8")
        block = script.split('    echo "diagd supervisor started', 1)[1]
        block = block[block.index("    while kill"):block.index('    echo "diagd supervisor ended')]
        # Use an allowlist for the only external program launch in this block.
        lines = block.splitlines()
        launch = [i for i, line in enumerate(lines) if "LD_LIBRARY_PATH=" in line]
        self.assertEqual(len(launch), 1)
        self.assertIn("nbt_diagd_x86", lines[launch[0]])
        lines[launch[0]] = "          echo START $tick"
        fragment = "\n".join(lines).replace("/fs/ram3/", "./")
        self.assertNotIn("/var/", fragment)
        self.assertNotIn("/fs/", fragment)
        prefix = """
set -e
R=. P=. lease=owner service_pid=9
tick=0 oldest=-60 middle=-60 newest=-60
kill() { test "$tick" -lt "$limit"; }
pidin() { if test -f live; then echo nbt_diagd_x86; fi; }
sleep() { step; }
"""
        code = prefix + f"limit={ticks}\nstep() {{ {setup}; }}\nstep\n" + fragment
        with tempfile.TemporaryDirectory() as temp:
            run = subprocess.run([shutil.which("bash") or "sh", "-s"], input=code,
                                 text=True, capture_output=True, cwd=temp, timeout=30)
        self.assertEqual(run.returncode, 0, run.stderr)
        return [int(s.split()[1]) for s in run.stdout.splitlines() if s.startswith("START ")]

    def test_late_lock(self):
        self.assertEqual(self.simulate('if test "$tick" -eq 2; then : > service.lock; fi', 5), [3])

    def test_no_lock(self):
        self.assertEqual(self.simulate(":"), [])

    def test_lease(self):
        self.assertEqual(self.simulate(": > service.lock; : > owner"), [])

    def test_lease_released(self):
        self.assertEqual(self.simulate(
            ': > service.lock; : > owner; if test "$tick" -eq 1; then lease=absent; fi', 6), [2])

    def test_disabled(self):
        self.assertEqual(self.simulate(": > service.lock; : > disabled"), [])

    def test_running(self):
        self.assertEqual(self.simulate(": > service.lock; : > live"), [])

    def test_limit(self):
        self.assertEqual(self.simulate(": > service.lock", 61), [0, 6, 12, 60])


if __name__ == "__main__":
    unittest.main()

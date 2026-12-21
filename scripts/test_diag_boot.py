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


class Most2BootTests(unittest.TestCase):
    def simulate_most2(self, fake_rc, fake_err="", flags=()):
        script = Path(__file__).with_name("nbt-aa-boot.sh").read_text(encoding="utf-8")
        marker = "      *-MOST2-LIVE)\n"
        start = script.index(marker) + len(marker)
        end = script.index("        fi ;;\n", start) + len("        fi")
        block = script[start:end]
        # Replace only the external most_dde launch with a controlled stub.
        lines = block.splitlines()
        launch_idx = [i for i, line in enumerate(lines) if '"$S/most_dde" --live-telemetry' in line]
        self.assertEqual(len(launch_idx), 1)
        idx = launch_idx[0]
        self.assertIn("LD_LIBRARY_PATH=", lines[idx - 1])
        lines[idx - 1] = "            :"
        lines[idx] = '            fake_most_dde 2>/fs/ram3/f11-most-live.log'
        fragment = "\n".join(lines).replace("/fs/ram3/", "./")
        self.assertNotIn("/var/", fragment)
        self.assertNotIn("/fs/", fragment)
        prefix = f"""
set +e
P=. R=. S=. lease=owner service_pid=9
: > most_dde && chmod 700 most_dde
: > service.lock
: > f11-most-live
for f in {" ".join(flags)}; do : > "$f"; done
attempts=0
sleep() {{ echo "SLEEP $1"; }}
kill() {{ return 0; }}
pidin() {{ return 1; }}
fake_most_dde() {{
  attempts=$((attempts+1))
  echo "LAUNCH $attempts"
  if test -n "{fake_err}"; then printf '%s\\n' "{fake_err}" >&2; fi
  return {fake_rc}
}}
"""
        code = prefix + fragment + "\n"
        with tempfile.TemporaryDirectory() as temp:
            run = subprocess.run([shutil.which("bash") or "sh", "-s"], input=code,
                                 text=True, capture_output=True, cwd=temp, timeout=30)
            self.assertEqual(run.returncode, 0, run.stderr)
            live_exists = (Path(temp) / "f11-most-live").exists()
            prev_exists = (Path(temp) / "f11-most-live.prev.log").exists()
            return run.stdout, live_exists, prev_exists

    def test_rc5_retries_and_logs_stderr(self):
        out, live_exists, prev_exists = self.simulate_most2(
            5, "tunnel NRC=22 ecu=12 did=010C ms=1234", ("most2.on",))
        launches = [line for line in out.splitlines() if line.startswith("LAUNCH ")]
        sleeps = [line for line in out.splitlines() if line.startswith("SLEEP ")]
        self.assertEqual(len(launches), 5)
        self.assertEqual(sleeps, ["SLEEP 10", "SLEEP 15", "SLEEP 30", "SLEEP 30", "SLEEP 30"])
        self.assertIn("MOST2 reader exited rc=5", out)
        self.assertIn("tunnel NRC=22 ecu=12 did=010C ms=1234", out)
        self.assertFalse(live_exists)
        self.assertTrue(prev_exists)

    def test_rc8_breaks_without_retry(self):
        out, live_exists, prev_exists = self.simulate_most2(8, "", ("most2.on",))
        launches = [line for line in out.splitlines() if line.startswith("LAUNCH ")]
        self.assertEqual(len(launches), 1)
        self.assertIn("MOST2 reader exited rc=8", out)
        self.assertFalse(live_exists)
        self.assertFalse(prev_exists)

    def test_most_off_prevents_launch(self):
        out, live_exists, prev_exists = self.simulate_most2(5, "err", ("most2.on", "most.off"))
        self.assertNotIn("LAUNCH ", out)
        self.assertTrue(live_exists)
        self.assertFalse(prev_exists)


if __name__ == "__main__":
    unittest.main()

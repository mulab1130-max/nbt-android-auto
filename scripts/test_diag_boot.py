"""Run only the boot supervisor with a fake clock, process table and launcher."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class SupervisorTests(unittest.TestCase):
    def simulate(self, setup, ticks=10, most2=False, events=False):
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
        # The fake daemon is a placeholder, not a real executable.
        fragment = fragment.replace('test -x "$diagd"', 'test -f "$diagd"')
        prefix = """
set -e
R=. P=. lease=owner service_pid=9 diagd=./fake_diagd probe_pause=./f11-probe-pause probe_paused=./f11-probe-paused
tick=0 oldest=-60 middle=-60 newest=-60
kill() { test "$tick" -lt "$limit"; }
pidin() { if test -f live; then echo nbt_diagd_x86; fi; }
run_most2_retry() { test ! -e "$probe_pause" && echo MOST2 $tick; rm -f f11-most-retry; }
: > fake_diagd
sleep() { step; }
"""
        code = prefix + f"limit={ticks}\nstep() {{ {setup}; }}\n"
        if most2:
            code += "most_test=2; : > most2.on\n"
        code += "step\n" + fragment
        with tempfile.TemporaryDirectory() as temp:
            run = subprocess.run([shutil.which("bash") or "sh", "-s"], input=code,
                                 text=True, capture_output=True, cwd=temp, timeout=30)
        self.assertEqual(run.returncode, 0, run.stderr)
        if events:
            return [line for line in run.stdout.splitlines() if line.startswith("START ") or
                    (line.startswith("MOST2 ") and line.split()[1].isdigit())]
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

    def test_probe_pause_blocks_both_readers_and_retry_returns_most2(self):
        setup = (
            ': > service.lock; '
            'if test "$tick" -eq 0; then : > f11-probe-pause; fi; '
            'if test "$tick" -eq 1; then : > f11-most-retry; fi'
        )
        out = self.simulate(setup, ticks=3, most2=True, events=True)
        self.assertEqual(out, ["MOST2 2"])

    def test_probe_pause_does_not_resume_through_other_diagnostic_lease(self):
        setup = ": > service.lock; : > f11-probe-pause; : > f11-most-retry; : > owner"
        self.assertEqual(self.simulate(setup, most2=True, events=True), [])

    def test_most2_supervisor_never_starts_hsfz_without_retry(self):
        self.assertEqual(self.simulate(": > service.lock", ticks=3, most2=True, events=True),
                         ["MOST2 0", "MOST2 1", "MOST2 2"])

    def test_retry_helper_wired_in_diagd_loop(self):
        script = Path(__file__).with_name("nbt-aa-boot.sh").read_text(encoding="utf-8")
        self.assertIn("run_most2_retry() {", script)
        block = script.split('    echo "diagd supervisor started', 1)[1]
        block = block[block.index("    while kill"):block.index('    echo "diagd supervisor ended')]
        self.assertIn("run_most2_retry", block)
        self.assertNotIn("--live-telemetry", block)


class Most2BootTests(unittest.TestCase):
    def simulate_most2(self, fake_rc_seq, fake_err="", flags=(), extra_hook=""):
        script = Path(__file__).with_name("nbt-aa-boot.sh").read_text(encoding="utf-8")
        block = script.split("    run_most2_retry() {", 1)[1].split("\n    }", 1)[0]
        self.assertEqual(block.count("        run_reader\n"), 1)
        fragment = ("run_most2_retry() {" + block + "\n}\nrun_most2_retry").replace("/fs/ram3/", "./")
        fragment = fragment.replace("        run_reader\n", "        fake_most_dde 2>./f11-most-live.log\n")
        self.assertNotIn("/var/", fragment)
        self.assertNotIn("/fs/", fragment)
        # The test replaces most_dde with a shell function.
        fragment = fragment.replace('test -x "$S/most_dde"', 'test -f "$S/most_dde"')
        rc_case = "\n".join(f"    {i}) r={rc} ;;" for i, rc in enumerate(fake_rc_seq, 1))
        prefix = f"""
set +e
P=. R=. S=. lease=owner service_pid=9 probe_pause=./f11-probe-pause
: > most_dde
: > service.lock
: > f11-most-live
for f in {" ".join(flags)}; do : > "$f"; done
attempts=0
sleep_ticks=0
sleep() {{
  sleep_ticks=$((sleep_ticks+1))
  {extra_hook}
}}
kill() {{ test ! -f stop_svc; }}
pidin() {{ return 1; }}
fake_most_dde() {{
  attempts=$((attempts+1))
  echo "LAUNCH $attempts after $sleep_ticks"
  sleep_ticks=0
  if test -n "{fake_err}"; then printf '%s\\n' "{fake_err}" >&2; fi
  r=8
  case "$attempts" in
{rc_case}
  esac
  if test "$attempts" -ge {max(1, len(fake_rc_seq))}; then : > stop_svc; fi
  return $r
}}
"""
        code = prefix + fragment + "\n"
        with tempfile.TemporaryDirectory() as temp:
            run = subprocess.run([shutil.which("bash") or "sh", "-s"], input=code,
                                 text=True, capture_output=True, cwd=temp, timeout=30)
            self.assertEqual(run.returncode, 0, run.stderr)
            live_exists = (Path(temp) / "f11-most-live").exists()
            prev_exists = (Path(temp) / "f11-most-live.prev.log").exists()
            retry_exists = (Path(temp) / "f11-most-retry").exists()
            return run.stdout, live_exists, prev_exists, retry_exists

    def test_persistent_rc5_retries_and_logs_stderr(self):
        out, live_exists, prev_exists, _ = self.simulate_most2(
            (5, 5, 5, 5, 5, 5), "tunnel NRC=22 ecu=12 did=010C ms=1234", ("most2.on",))
        launches = [line for line in out.splitlines() if line.startswith("LAUNCH ")]
        self.assertEqual(
            launches,
            ["LAUNCH 1 after 1", "LAUNCH 2 after 5", "LAUNCH 3 after 15",
             "LAUNCH 4 after 30", "LAUNCH 5 after 30", "LAUNCH 6 after 30"],
        )
        self.assertIn("MOST2 retry reader exited rc=5", out)
        self.assertIn("tunnel NRC=22 ecu=12 did=010C ms=1234", out)
        self.assertFalse(live_exists)
        self.assertTrue(prev_exists)

    def test_rc11_and_retry_flag_wake_immediately(self):
        out, live_exists, _, retry_exists = self.simulate_most2(
            (11, 5, 5), "", ("most2.on",),
            extra_hook='if test "$attempts" -eq 2 -a "$sleep_ticks" -eq 2; then : > f11-most-retry; fi',
        )
        launches = [line for line in out.splitlines() if line.startswith("LAUNCH ")]
        self.assertEqual(
            launches,
            ["LAUNCH 1 after 1", "LAUNCH 2 after 1", "LAUNCH 3 after 2"],
        )
        self.assertFalse(live_exists)
        self.assertFalse(retry_exists)

    def test_rc8_breaks_without_retry(self):
        out, live_exists, prev_exists, _ = self.simulate_most2((8, 5), "", ("most2.on",))
        launches = [line for line in out.splitlines() if line.startswith("LAUNCH ")]
        self.assertEqual(len(launches), 1)
        self.assertIn("MOST2 retry reader exited rc=8", out)
        self.assertFalse(live_exists)
        self.assertFalse(prev_exists)

    def test_most_off_prevents_launch(self):
        out, live_exists, prev_exists, _ = self.simulate_most2((5,), "err", ("most2.on", "most.off"))
        self.assertNotIn("LAUNCH ", out)
        self.assertTrue(live_exists)
        self.assertFalse(prev_exists)


class TripFinalizationBootTests(unittest.TestCase):
    def run_boot_finalize(self, files, decoder_pid=False, decoder_running=False, already_done=False):
        script = Path(__file__).with_name("nbt-aa-boot.sh").read_text(encoding="utf-8")
        marker = '# Promote prior-boot in-progress trips ("trip_finalized":0 -> 1)'
        self.assertIn(marker, script)
        start = script.index(marker)
        end = script.index("\nfi\n", start) + 4
        block = script[start:end].replace("/fs/ram3/", "./ram3/")
        self.assertNotIn("/var/", block)
        self.assertNotIn("/fs/", block)
        with tempfile.TemporaryDirectory() as temp:
            tpath = Path(temp)
            pending = tpath / "P" / "trips" / "pending"
            pending.mkdir(parents=True)
            (tpath / "R").mkdir(parents=True)
            (tpath / "ram3").mkdir(parents=True)
            if decoder_pid:
                (tpath / "R" / "decoder.pid").write_text("123\n", encoding="utf-8")
            if already_done:
                (tpath / "ram3" / "f11-trips-boot-finalized").mkdir()
            for name, content in files.items():
                (pending / name).write_text(content, encoding="utf-8")
            pidin_body = "echo nbt_decoder; return 0" if decoder_running else "return 1"
            code = f"""
set -e
P=./P
R=./R
pidin() {{ {pidin_body}; }}
{block}
"""
            run = subprocess.run([shutil.which("bash") or "sh", "-s"], input=code,
                                 text=True, capture_output=True, cwd=temp, timeout=30)
            self.assertEqual(run.returncode, 0, run.stderr)
            return {p.name: p.read_text(encoding="utf-8") for p in pending.iterdir()}

    def test_promotes_in_progress_and_preserves_legacy_and_finalized(self):
        legacy = '{"tx_id":"nbt_legacy_1","trip_km":12}\n'
        inprog = '{"tx_id":"nbt_20261226_100000_1","trip_finalized":0,"trip_km":5}\n'
        done = '{"tx_id":"nbt_20261226_090000_1","trip_finalized":1,"trip_km":30}\n'
        out = self.run_boot_finalize({
            "legacy.json": legacy,
            "inprog.json": inprog,
            "done.json": done,
        })
        self.assertEqual(out["legacy.json"], legacy)
        self.assertEqual(out["inprog.json"], inprog.replace('"trip_finalized":0', '"trip_finalized":1'))
        self.assertEqual(out["done.json"], done)
        self.assertEqual(set(out.keys()), {"legacy.json", "inprog.json", "done.json"})

    def test_skips_when_decoder_alive_or_already_finalized_this_boot(self):
        inprog = '{"tx_id":"nbt_20261226_100000_1","trip_finalized":0,"trip_km":5}\n'
        self.assertEqual(self.run_boot_finalize({"a.json": inprog}, decoder_pid=True)["a.json"], inprog)
        self.assertEqual(self.run_boot_finalize({"a.json": inprog}, decoder_running=True)["a.json"], inprog)
        self.assertEqual(self.run_boot_finalize({"a.json": inprog}, already_done=True)["a.json"], inprog)


if __name__ == "__main__":
    unittest.main()

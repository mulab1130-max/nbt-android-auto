#!/usr/bin/env python3
"""
BMW HU_NBT (ID4) — One-Click Distributable Release Packager
Bundles prebuilt QNX binaries + standalone GUI installer (no Docker / QNX SDK / Git required for end-users).
Explicitly excludes personal secrets (password.txt, logs, cameras.bin).

Usage on developer laptop (after building once with F11_AllInOne_Install.cmd):
    py tools\\build_release_package.py
    py tools\\build_release_package.py --exe   # also builds single-file Windows .exe via PyInstaller
"""

import argparse
import datetime
import hashlib
import json
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIAG_ROOT = ROOT.parent / "nbt-f11-diag"
DIST_ROOT = ROOT / "dist"

README_TEXT = """========================================================================
  BMW HU_NBT (ID4) 올인원 무료 배포판 (Android Auto + HUD + 차량진단)
  ※ 이 프로그램은 비영리 목적 무료배포판입니다. 유료작업금지 ※
========================================================================

[포함 기능]
1. Android Auto (A/B 슬롯 안전 설치 + 2분 자동 롤백 보호)
   - 6WA + HUD 한글 도로명 / 화살표 / 거리 안내
   - 후진(PDC) 종료 후 Android Auto 자동 복귀
   - 우측 토글형 차량정보 오버레이 (핸들 우측 스크롤 길게 눌러 Large/Hidden 전환)
   - HU_NBT 순정 GPS 기반 오프라인 과속카메라 HUD (USB 자동 업데이트 지원)
2. 차량 진단 데몬 + iDrive '차량 정보' 네이티브 메뉴 4종
   - DPF 진단 및 재생 / 고장코드 확인 / 구동계정보 / xDrive 구동력

[설치 방법 (Docker / 개발도구 불필요)]
1. 차량 이그니션 ON + 노트북과 ENET 케이블 연결
2. 'BMW_NBT_Install.cmd' (또는 'BMW_NBT_Installer.exe') 더블클릭
3. HU_NBT SSH Root 비밀번호 입력 → [설치 시작] 클릭
4. 설치 완료 후 재부팅 시 **2분 규칙** 준수:
   - 화면에 빨간 박스가 초록 박스로 바뀔 때까지(약 1~2분) 시동을 끄지 마세요!

[과속카메라 DB 업데이트 (ENET/노트북 불필요)]
- 일반 USB 메모리 최상위(루트)에 'cameras.bin' (F11C 포맷)을 넣고
  차량 USB 포트에 꽂으면 10초 이내 자동 복사 + HUD에 'CAM DB YYYYMMDD OK' 표시!
- (저작권 보호를 위해 cameras.bin은 배포판에 포함되지 않습니다.)

[주의사항]
- 본 프로그램은 비영리 목적 무료 배포판이며, 상업적/유료 작업에 사용할 수 없습니다.
- HU_NBT에서 절대 /sbin/shutdown 명령을 수동 실행하지 마세요.
"""

STANDALONE_INSTALLER_PY = r'''#!/usr/bin/env python3
"""
BMW HU_NBT (ID4) — Standalone One-Click Installer (Prebuilt Release Edition)
※ 이 프로그램은 비영리 목적 무료배포판입니다. 유료작업금지 ※
"""
import hashlib
import os
import queue
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import messagebox, scrolledtext, ttk

BASE_DIR = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent))
PAYLOAD = BASE_DIR / "payload"
INSTALLER_DIR = PAYLOAD / "installer"
DIAG_REMOTE_DIR = "/var/opt/hmi/data/rw/NbtF11Diag"
F11_HUD_FLAG = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa"
F15_HUD_OLD = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster-f15-hud"
F11_PAL_TEST_FLAG = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-palette-test"
DEFAULT_HU = "169.254.199.99"


def _import_paramiko():
    import paramiko
    return paramiko


def ssh_connect(host: str, password: str):
    paramiko = _import_paramiko()
    c = paramiko.SSHClient()
    c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    c.connect(
        host, port=22, username="root", password=password,
        timeout=12, auth_timeout=12, banner_timeout=12,
        look_for_keys=False, allow_agent=False,
        disabled_algorithms={"pubkeys": ["rsa-sha2-256", "rsa-sha2-512"]},
    )
    return c


def ssh_run(client, cmd: str, timeout: int = 30):
    _, stdout, stderr = client.exec_command(cmd, timeout=timeout)
    out = stdout.read().decode("utf-8", errors="replace")
    err = stderr.read().decode("utf-8", errors="replace")
    rc = stdout.channel.recv_exit_status()
    return rc, out, err


def ssh_upload_verified(client, local_path: Path, remote_path: str, mode: str = "644"):
    data = local_path.read_bytes()
    expected_sha = hashlib.sha256(data).hexdigest()
    tmp_path = remote_path + ".tmp"
    remote_dir = remote_path.rsplit("/", 1)[0]
    rc, _, err = ssh_run(client, f"mkdir -p '{remote_dir}'")
    if rc != 0:
        raise RuntimeError(f"원격 폴더 생성 실패 ({remote_dir}): {err}")
    stdin, stdout, stderr = client.exec_command(f"cat > '{tmp_path}'", timeout=60)
    stdin.write(data)
    stdin.channel.shutdown_write()
    if stdout.channel.recv_exit_status() != 0:
        raise RuntimeError(f"업로드 실패 ({remote_path}): {stderr.read().decode(errors='replace')}")
    _, r_out, _ = client.exec_command(f"cat '{tmp_path}'", timeout=60)
    if hashlib.sha256(r_out.read()).hexdigest() != expected_sha:
        ssh_run(client, f"rm -f '{tmp_path}'")
        raise RuntimeError(f"SHA-256 검증 실패: {remote_path}")
    rc, _, err = ssh_run(client, f"mv -f '{tmp_path}' '{remote_path}' && chmod {mode} '{remote_path}'")
    if rc != 0:
        raise RuntimeError(f"파일 적용 실패 ({remote_path}): {err}")


class ReleaseInstallerApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("BMW HU_NBT (ID4) 원클릭 무료 설치기")
        self.root.geometry("760x580")
        self.log_q = queue.Queue()
        self.busy = False
        self._build_ui()
        self._poll_log()

    def _build_ui(self):
        ttk.Label(
            self.root,
            text="BMW HU_NBT (ID4) — Android Auto + HUD + 차량진단 원클릭 설치기",
            font=("Malgun Gothic", 12, "bold"),
        ).pack(anchor="w", padx=14, pady=(12, 2))
        ttk.Label(
            self.root,
            text="※ 이 프로그램은 비영리 목적 무료배포판입니다. 유료작업금지",
            font=("Malgun Gothic", 10, "bold"),
            foreground="#B71C1C",
        ).pack(anchor="w", padx=14, pady=(0, 8))

        conn_f = ttk.LabelFrame(self.root, text="1. HU_NBT 연결 정보 (ENET 연결 + 이그니션 ON)")
        conn_f.pack(fill="x", padx=12, pady=6)
        ttk.Label(conn_f, text="HU_NBT IP:").grid(row=0, column=0, padx=8, pady=6, sticky="w")
        self.host_var = tk.StringVar(value=DEFAULT_HU)
        ttk.Entry(conn_f, textvariable=self.host_var, width=20).grid(row=0, column=1, padx=4, pady=6, sticky="w")
        ttk.Label(conn_f, text="SSH Root 비밀번호:").grid(row=0, column=2, padx=(16, 4), pady=6, sticky="w")
        self.pass_var = tk.StringVar(value="")
        ttk.Entry(conn_f, textvariable=self.pass_var, show="*", width=22).grid(row=0, column=3, padx=4, pady=6, sticky="w")

        opt_f = ttk.LabelFrame(self.root, text="2. 설치 항목")
        opt_f.pack(fill="x", padx=12, pady=6)
        self.do_aa = tk.BooleanVar(value=True)
        self.do_hud = tk.BooleanVar(value=True)
        self.do_diag = tk.BooleanVar(value=True)
        self.do_plugins = tk.BooleanVar(value=True)
        self.do_pal_test = tk.BooleanVar(value=False)
        self.do_reboot = tk.BooleanVar(value=True)
        ttk.Checkbutton(opt_f, text="Android Auto (A/B 슬롯 안전 설치 + HUD 한글/과속카메라 + RVC 복귀)", variable=self.do_aa).pack(anchor="w", padx=10, pady=2)
        ttk.Checkbutton(opt_f, text="6WA + HUD 옵션 활성화 (hud-6wa)", variable=self.do_hud).pack(anchor="w", padx=10, pady=2)
        ttk.Checkbutton(opt_f, text="차량 진단 데몬 설치 (DPF / 구동계 / xDrive 텔레메트리)", variable=self.do_diag).pack(anchor="w", padx=10, pady=2)
        ttk.Checkbutton(opt_f, text="iDrive '차량 정보' 네이티브 메뉴 4종 설치 (DPF / DTC / 구동계 / xDrive)", variable=self.do_plugins).pack(anchor="w", padx=10, pady=2)
        ttk.Checkbutton(opt_f, text="설치 시 HUD 컬러 팔레트 테스트(0~19, 3초 순환) 함께 활성화", variable=self.do_pal_test).pack(anchor="w", padx=10, pady=2)
        ttk.Checkbutton(opt_f, text="설치 완료 후 안전 재부팅 (재부팅 후 2분 규칙 준수!)", variable=self.do_reboot).pack(anchor="w", padx=10, pady=(2, 6))

        btn_f = ttk.Frame(self.root)
        btn_f.pack(fill="x", padx=12, pady=6)
        self.btn = ttk.Button(btn_f, text="▶ 원클릭 설치 시작", command=self.on_install)
        self.btn.pack(side="left")
        ttk.Button(btn_f, text="팔레트 테스트 ON", command=lambda: self._toggle_pal_test(True)).pack(side="left", padx=(10, 4))
        ttk.Button(btn_f, text="팔레트 테스트 OFF", command=lambda: self._toggle_pal_test(False)).pack(side="left")

        self.txt = scrolledtext.ScrolledText(self.root, height=18, font=("Consolas", 9))
        self.txt.pack(fill="both", expand=True, padx=12, pady=(4, 12))

    def log(self, msg: str):
        self.log_q.put(msg)

    def _poll_log(self):
        while not self.log_q.empty():
            self.txt.insert("end", self.log_q.get_nowait() + "\n")
            self.txt.see("end")
        self.root.after(100, self._poll_log)

    def _toggle_pal_test(self, enable: bool):
        host = self.host_var.get().strip()
        pw = self.pass_var.get().strip()
        if not host or not pw:
            messagebox.showwarning("입력 필요", "HU_NBT IP와 SSH Root 비밀번호를 입력하세요.")
            return
        def worker():
            try:
                client = ssh_connect(host, pw)
                try:
                    cmd = (f"mkdir -p /var/opt/hmi/data/rw/NbtAndroidAutoRT && touch '{F11_PAL_TEST_FLAG}'"
                           if enable else f"rm -f '{F11_PAL_TEST_FLAG}'")
                    rc, _, err = ssh_run(client, cmd)
                    if rc != 0:
                        raise RuntimeError(err or f"rc={rc}")
                    self.log("✔ HUD 컬러 팔레트 테스트 ON (0~19, 3초 순환 — 재부팅 불필요)" if enable
                             else "✔ HUD 컬러 팔레트 테스트 OFF (재부팅 불필요)")
                finally:
                    client.close()
            except Exception as exc:
                self.log(f"✖ 팔레트 테스트 전환 실패: {exc}")
        threading.Thread(target=worker, daemon=True).start()

    def on_install(self):
        if self.busy:
            return
        host = self.host_var.get().strip()
        pw = self.pass_var.get().strip()
        if not host or not pw:
            messagebox.showwarning("입력 필요", "HU_NBT IP와 SSH Root 비밀번호를 입력하세요.")
            return
        self.busy = True
        self.btn.config(state="disabled")
        threading.Thread(target=self._run, args=(host, pw), daemon=True).start()

    def _run(self, host: str, pw: str):
        try:
            if self.do_aa.get():
                self.log("▶ Android Auto A/B 슬롯 안전 설치 중...")
                sys.path.insert(0, str(INSTALLER_DIR))
                import nbt_aa_installer as aa_inst
                aa_inst.payload_dir = lambda: INSTALLER_DIR / "payload"
                nbt = aa_inst.Nbt(host, 22, "root", password=pw, log=self.log)
                try:
                    aa_inst.install(nbt, self.log)
                finally:
                    nbt.close()
                self.log("✔ Android Auto 설치 완료!")

            client = ssh_connect(host, pw)
            try:
                if self.do_hud.get():
                    rc, _, err = ssh_run(client, f"mkdir -p /var/opt/hmi/data/rw/NbtAndroidAutoRT && rm -f '{F15_HUD_OLD}' && touch '{F11_HUD_FLAG}'")
                    if rc != 0:
                        raise RuntimeError(f"hud-6wa 설정 실패: {err}")
                    self.log("✔ 6WA+HUD 옵션 활성화 완료!")

                if self.do_pal_test.get():
                    rc, _, err = ssh_run(client, f"mkdir -p /var/opt/hmi/data/rw/NbtAndroidAutoRT && touch '{F11_PAL_TEST_FLAG}'")
                    if rc != 0:
                        raise RuntimeError(f"hud-palette-test 설정 실패: {err}")
                    self.log("✔ HUD 컬러 팔레트 테스트(0~19, 3초 순환) 활성화 완료! (확인 후 버튼 또는 iDrive Advanced에서 OFF)")
                else:
                    ssh_run(client, f"rm -f '{F11_PAL_TEST_FLAG}'")

                if self.do_diag.get():
                    bin_p = PAYLOAD / "diag" / "nbt_diagd_x86"
                    cfg_p = PAYLOAD / "diag" / "n47d20d_dids.cfg"
                    if bin_p.is_file():
                        self.log("▶ 차량 진단 데몬 업로드 & SHA-256 검증 중...")
                        ssh_upload_verified(client, bin_p, f"{DIAG_REMOTE_DIR}/nbt_diagd_x86", "755")
                        if cfg_p.is_file():
                            ssh_upload_verified(client, cfg_p, f"{DIAG_REMOTE_DIR}/n47d20d_dids.cfg", "644")
                        self.log("✔ 차량 진단 데몬 설치 완료!")

                if self.do_plugins.get():
                    p_root = PAYLOAD / "f11_plugins"
                    for pname in ("NbtF11Dpf", "NbtF11Dtc", "NbtF11Drive", "NbtF11Xdrive"):
                        pdir = p_root / pname
                        if not pdir.is_dir():
                            continue
                        rdir = f"/var/opt/hmi/data/rw/Plugins/{pname}"
                        self.log(f"▶ iDrive 플러그인 설치 중: {pname}")
                        for f in pdir.iterdir():
                            if f.is_file():
                                mode = "755" if f.suffix == ".so" else "644"
                                ssh_upload_verified(client, f, f"{rdir}/{f.name}", mode)
                    self.log("✔ iDrive '차량 정보' 플러그인 4종 설치 완료!")
            finally:
                client.close()

            if self.do_reboot.get():
                self.log("▶ HU_NBT 안전 재부팅 요청 중...")
                sys.path.insert(0, str(INSTALLER_DIR))
                import nbt_aa_installer as aa_inst
                aa_inst.payload_dir = lambda: INSTALLER_DIR / "payload"
                nbt = aa_inst.Nbt(host, 22, "root", password=pw, log=self.log)
                try:
                    aa_inst.reboot(nbt, self.log, host=host)
                finally:
                    nbt.close()
                self.log("✔ 재부팅 완료! 빨간 박스 -> 초록 박스 뜰 때까지 시동(이그니션)을 2분간 유지하세요!")
        except Exception as exc:
            err_msg = str(exc)
            self.log(f"✖ 오류: {err_msg}")
            self.root.after(0, lambda m=err_msg: messagebox.showerror("설치 오류", m))
        finally:
            self.busy = False
            self.root.after(0, lambda: self.btn.config(state="normal"))


if __name__ == "__main__":
    r = tk.Tk()
    ReleaseInstallerApp(r)
    r.mainloop()
'''

CMD_LAUNCHER = """@echo off
chcp 65001 >nul
cd /d "%~dp0"
py -m pip show paramiko >nul 2>&1 || py -m pip install "paramiko>=3.4,<4"
py BMW_NBT_Free_Installer.py
pause
"""


def _is_elf32_x86(data: bytes) -> bool:
    return len(data) >= 20 and data[:6] == b"\x7fELF\x01\x01" and data[18:20] == b"\x03\x00"


def _extract_base_payload(base_zip: Path, dst_payload: Path) -> None:
    with zipfile.ZipFile(base_zip) as zf:
        found = False
        for info in zf.infolist():
            if info.is_dir():
                continue
            parts = Path(info.filename.replace("\\", "/")).parts
            if ".." in parts:
                raise ValueError(f"Unsafe path in base archive: {info.filename}")
            # Expect "<rel_name>/payload/<subpath...>" (or leading "payload/<subpath...>").
            if len(parts) >= 3 and parts[1] == "payload":
                rel = Path(*parts[2:])
            elif len(parts) >= 2 and parts[0] == "payload":
                rel = Path(*parts[1:])
            else:
                continue
            target = dst_payload / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(zf.read(info.filename))
            found = True
    if not found:
        raise ValueError(f"No payload/ directory found in base archive: {base_zip}")


def verify_next6(slot: Path, manifest: dict) -> None:
    """Check the actual F11 slot after all overlays, before emitting a release."""
    required = {
        "libNbtAndroidAutoMain.so": (b"CID F11 popup adapter ready", b"F11: direct return after parking"),
        "boot.sh": (b"run_reader()", b"MOST2 resume requested", b'f11-most-retry', b'wait "$reader"'),
        "most_dde": (b"f11-probe-pause", b"f11-most-retry", b"--live-telemetry"),
        "nbt_decoder": (b"trips/pending", b"rvc-guard-ms", b"f11-most-retry", b"f11-probe-pause"),
        "nbt_knob": (b"f11-most-retry-ui",),
        "nbt_cluster": (b"6WA CAM HUD send", b"6WA idle gear="),
    }
    for name, markers in required.items():
        rows = [r for r in manifest["files"] if r["source"] == "slot/" + name]
        if len(rows) != 1 or rows[0]["target"] != "{slot}/" + name:
            raise ValueError(f"NEXT6 slot entry missing or invalid: {name}")
        data = (slot / name).read_bytes()
        if len(data) != rows[0]["size"] or hashlib.sha256(data).hexdigest() != rows[0]["sha256"]:
            raise ValueError(f"NEXT6 hash mismatch: {name}")
        if name != "boot.sh" and not _is_elf32_x86(data):
            raise ValueError(f"NEXT6 invalid binary: {name}")
        for marker in markers:
            if marker not in data:
                raise ValueError(f"NEXT6 missing {marker!r} in {name}")
    if not manifest.get("f11_cid") or not manifest["version"].endswith("-MOST2-LIVE"):
        raise ValueError("NEXT6 requires F11 CID and a MOST2-LIVE version")


def _verify_manifest(payload: Path) -> dict:
    manifest_path = payload / "installer" / "payload" / "manifest.json"
    if not manifest_path.is_file():
        return {}
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    base_dir = manifest_path.parent
    for row in manifest.get("files", []):
        fp = base_dir / row["source"]
        if not fp.is_file():
            raise ValueError(f"Manifest file missing: {row['source']}")
        data = fp.read_bytes()
        if len(data) != row["size"] or hashlib.sha256(data).hexdigest() != row["sha256"]:
            raise ValueError(f"Manifest mismatch: {row['source']}")
    if "NEXT6" in manifest.get("version", "").upper():
        verify_next6(base_dir / "slot", manifest)
    return manifest


def _apply_most2_overlay(payload: Path, root: Path, diag_root: Path) -> None:
    slot_dir = payload / "installer" / "payload" / "slot"
    manifest_path = payload / "installer" / "payload" / "manifest.json"
    if not manifest_path.is_file() or not slot_dir.is_dir():
        raise ValueError("Missing installer/payload/manifest.json for --most2 overlay")

    boot = (root / "scripts" / "nbt-aa-boot.sh").read_bytes().replace(b"\r\n", b"\n")
    restart_src = root / "scripts" / "nbt-aa-restart.sh"
    restart = restart_src.read_bytes().replace(b"\r\n", b"\n") if restart_src.is_file() else None
    reader = (diag_root / "build" / "most" / "most_dde").read_bytes()
    cluster = (root / "build" / "most2" / "nbt_cluster").read_bytes()
    decoder = (root / "build" / "most2" / "nbt_decoder").read_bytes()
    daemon = (diag_root / "build" / "nbt_diagd_x86").read_bytes()

    plugins = {}
    for name in ("Dpf", "Dtc", "Drive", "Xdrive"):
        so_name = f"libNbtF11{name}.so"
        plugins[name] = (so_name, (root / "build" / "most2" / so_name).read_bytes())

    for label, blob in (
        ("most_dde", reader),
        ("nbt_cluster", cluster),
        ("nbt_decoder", decoder),
        ("nbt_diagd_x86", daemon),
        *((so_name, blob) for so_name, blob in plugins.values()),
    ):
        if not _is_elf32_x86(blob):
            raise ValueError(f"Expected QNX ELF32 x86 binary for {label}")

    if b"--live-telemetry" not in boot or b"--live-telemetry" not in reader:
        raise ValueError("Missing --live-telemetry in boot.sh or most_dde")
    if b"f11-most-live" not in decoder or any(b"f11-most-live" not in blob for pname, (_, blob) in plugins.items() if pname != "Dtc"):
        raise ValueError("Missing f11-most-live support in decoder or plugins")
    if b"F11QR v1 trip sync ready" not in plugins["Dtc"][1]:
        raise ValueError("Rebuild libNbtF11Dtc.so with F11QR v1 trip sync support")
    if b"f11-most-retry" not in plugins["Dpf"][1]:
        raise ValueError("Rebuild libNbtF11Dpf.so with f11-most-retry Force Refresh support")
    if b"6WA CAM HUD send" not in cluster or b"\xeb\xac\xb4\xeb\xa3\x8c\xeb\xb0\xb0\xed\x8f\xac\xed\x8c\x90" not in cluster:
        raise ValueError("Rebuild nbt_cluster with 6WA HUD freeware notice")
    if b"6WA idle gear=" not in cluster:
        raise ValueError("Rebuild nbt_cluster with idle gear+compass tape HUD")
    if b"dpf_valid=" not in daemon or b"dpf_valid=" not in decoder or b"SOOT %+.1fg" not in decoder:
        raise ValueError("Rebuild both nbt_diagd_x86 and nbt_decoder for the DPF overlay")

    notice_font_src = root / "src" / "android_auto" / "decoder" / "nbt_notice.font"
    if not notice_font_src.is_file():
        raise ValueError(f"Missing {notice_font_src}")

    inst_src = root / "installer" / "nbt_aa_installer.py"
    if inst_src.is_file():
        inst_dst = payload / "installer" / "nbt_aa_installer.py"
        inst_dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(inst_src, inst_dst)

    slot_assets = [
        ("boot.sh", boot, "700"),
        ("most_dde", reader, "700"),
        ("nbt_cluster", cluster, "700"),
        ("nbt_decoder", decoder, "700"),
        ("nbt_notice.font", notice_font_src.read_bytes(), "644"),
    ]
    if restart is not None:
        slot_assets.append(("restart.sh", restart, "700"))
    main_so_src = root / "build" / "most2" / "libNbtAndroidAutoMain.so"
    if main_so_src.is_file():
        main_so = main_so_src.read_bytes()
        if not _is_elf32_x86(main_so):
            raise ValueError("Expected QNX ELF32 x86 binary for libNbtAndroidAutoMain.so")
        if b"hud-3d-off" not in main_so or b"f11-overlay-off" not in main_so:
            raise ValueError("Rebuild libNbtAndroidAutoMain.so with HUD/AA overlay live toggles")
        slot_assets.append(("libNbtAndroidAutoMain.so", main_so, "755"))
    xml_src = root / "src" / "idrive" / "NbtAndroidAuto.xml"
    if xml_src.is_file():
        slot_assets.append(("NbtAndroidAuto.xml", xml_src.read_bytes().replace(b"\r\n", b"\n"), "644"))
    knob_src = root / "build" / "most2" / "nbt_knob"
    if knob_src.is_file():
        knob = knob_src.read_bytes()
        if not _is_elf32_x86(knob):
            raise ValueError("Expected QNX ELF32 x86 binary for nbt_knob")
        if b"MUTE_PAUSE" not in knob:
            raise ValueError("Rebuild nbt_knob with volume-knob mute/pause link")
        slot_assets.append(("nbt_knob", knob, "700"))
    oneplus_src = root / "build" / "most2" / "oneplus_native"
    if oneplus_src.is_file():
        oneplus = oneplus_src.read_bytes()
        if not _is_elf32_x86(oneplus):
            raise ValueError("Expected QNX ELF32 x86 binary for oneplus_native")
        if b"nbt-cp-siri-mic-want" not in oneplus:
            raise ValueError("Rebuild oneplus_native with handsfreed mic prepro support")
        slot_assets.append(("oneplus_native", oneplus, "700"))
    svc_src = root / "build" / "most2" / "native_service"
    if svc_src.is_file():
        svc = svc_src.read_bytes()
        if not _is_elf32_x86(svc):
            raise ValueError("Expected QNX ELF32 x86 binary for native_service")
        if b"NBT_SYSTEM_SINK" not in svc:
            raise ValueError("Rebuild native_service with NBT_SYSTEM_SINK support")
        slot_assets.append(("native_service", svc, "700"))
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    ver = manifest.get("version", "NBT")
    if ver.endswith("-MOST2-LIVE"):
        ver = ver[:-len("-MOST2-LIVE")]
    if (root / ".git").exists():
        res = subprocess.run(
            ["git", "-C", str(root), "rev-parse", "--short", "HEAD"],
            capture_output=True, text=True, check=False,
        )
        sha = res.stdout.strip()
        if res.returncode == 0 and sha and not ver.endswith(f"-{sha}"):
            ver = f"{ver}-{sha}"
    manifest["version"] = ver + "-MOST2-LIVE"
    if "NEXT6" in ver.upper():
        if not main_so_src.is_file() or not knob_src.is_file():
            raise ValueError("NEXT6 requires freshly built F11 CID and knob binaries")
        manifest["f11_cid"] = b"CID F11 popup adapter ready" in main_so

    for fname, data, mode in slot_assets:
        (slot_dir / fname).write_bytes(data)
        source = f"slot/{fname}"
        row = {
            "source": source,
            "target": "{slot}/" + fname,
            "mode": mode,
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        }
        matches = [x for x in manifest["files"] if x["source"] == source]
        if matches:
            matches[0].update(row)
        else:
            manifest["files"].append(row)

    for name, (so_name, blob) in plugins.items():
        pdir = payload / "f11_plugins" / f"NbtF11{name}"
        pdir.mkdir(parents=True, exist_ok=True)
        (pdir / so_name).write_bytes(blob)

    res_script = root / "src" / "idrive" / "f11_diag" / "make_f11_diag_resources.py"
    if res_script.is_file():
        import importlib.util
        import tempfile
        spec = importlib.util.spec_from_file_location("make_f11_diag_resources", res_script)
        res_mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(res_mod)
        with tempfile.TemporaryDirectory() as tmpdir:
            res_mod.build_resources(Path(tmpdir))
            for pname in ("NbtF11Dpf", "NbtF11Dtc", "NbtF11Drive"):
                pdir = payload / "f11_plugins" / pname
                pdir.mkdir(parents=True, exist_ok=True)
                for rname in (f"{pname}.xml", f"{pname}_ALL_Texts.zip", f"{pname}_ALL_Images.zip"):
                    src_res = Path(tmpdir) / pname / rname
                    if src_res.is_file():
                        shutil.copy2(src_res, pdir / rname)

    diag_dir = payload / "diag"
    diag_dir.mkdir(parents=True, exist_ok=True)
    (diag_dir / "nbt_diagd_x86").write_bytes(daemon)
    diag_cfg = diag_root / "config" / "n47d20d_dids.cfg"
    if diag_cfg.is_file():
        shutil.copy2(diag_cfg, diag_dir / "n47d20d_dids.cfg")

    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")


def package_release(
    out_root: Path,
    base_zip: Path = None,
    most2: bool = False,
    build_exe: bool = False,
    root: Path = ROOT,
    diag_root: Path = DIAG_ROOT,
) -> Path:
    out_root = out_root.expanduser().resolve()
    out_root.mkdir(parents=True, exist_ok=True)

    stamp = datetime.date.today().strftime("%Y%m%d")
    rel_name = f"BMW_NBT_Free_Release_{stamp}"
    stage = out_root / rel_name
    if stage.exists():
        shutil.rmtree(stage)
    payload = stage / "payload"
    payload.mkdir(parents=True)

    if base_zip is not None:
        _extract_base_payload(Path(base_zip), payload)
    else:
        aa_inst_dir = root / "installer"
        if not aa_inst_dir.is_dir():
            raise SystemExit(f"installer/ not found in {root}")
        shutil.copytree(
            aa_inst_dir,
            payload / "installer",
            ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "test_*.py", "nbt_hmi_peek"),
        )
        plugins_dir = root / "build" / "f11_plugins"
        if plugins_dir.is_dir():
            shutil.copytree(plugins_dir, payload / "f11_plugins")
        else:
            print(f"[WARN] {plugins_dir} not found — run F11_AllInOne_Install.cmd build first to include 4 iDrive plugins.")

    diag_bin = diag_root / "build" / "nbt_diagd_x86"
    diag_cfg = diag_root / "config" / "n47d20d_dids.cfg"
    if diag_bin.is_file():
        (payload / "diag").mkdir(parents=True, exist_ok=True)
        shutil.copy2(diag_bin, payload / "diag" / "nbt_diagd_x86")
        if diag_cfg.is_file():
            shutil.copy2(diag_cfg, payload / "diag" / "n47d20d_dids.cfg")
    elif not most2 and not (payload / "diag" / "nbt_diagd_x86").is_file():
        print(f"[WARN] {diag_bin} not found — run diag build first to include nbt_diagd_x86.")

    if most2:
        _apply_most2_overlay(payload, root, diag_root)

    manifest = _verify_manifest(payload)
    if manifest:
        print(f"✔ Manifest verified: {manifest.get('version', '?')} ({len(manifest.get('files', []))} files)")
        if manifest.get("f11_cid"):
            print("[NOTE] f11_cid=true: this package restricts install to existing F11 6WA setups. Build base without NBT_F11_CID=1 for universal fresh-install distribution.")

    (stage / "BMW_NBT_Free_Installer.py").write_text(STANDALONE_INSTALLER_PY, encoding="utf-8")
    (stage / "BMW_NBT_Install.cmd").write_text(CMD_LAUNCHER, encoding="utf-8")
    (stage / "README.txt").write_text(README_TEXT, encoding="utf-8")

    zip_path = out_root / f"{rel_name}.zip"
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for p in sorted(stage.rglob("*")):
            if p.is_file():
                zf.write(p, p.relative_to(out_root))
    with zipfile.ZipFile(zip_path) as zf:
        bad = zf.testzip()
        if bad is not None:
            raise ValueError(f"ZIP CRC error in {bad}")
    print(f"✔ Portable ZIP created: {zip_path} ({zip_path.stat().st_size / (1024*1024):.2f} MB)")

    if build_exe:
        cmd = [
            sys.executable, "-m", "PyInstaller",
            "--onefile", "--windowed",
            "--distpath", str(out_root),
            "--name", f"BMW_NBT_Free_Installer_{stamp}",
            "--add-data", f"{payload};payload",
            str(stage / "BMW_NBT_Free_Installer.py"),
        ]
        print("▶ Building standalone Windows .exe via PyInstaller...")
        subprocess.run(cmd, cwd=str(out_root), check=True)
        print(f"✔ Standalone EXE created: {out_root / f'BMW_NBT_Free_Installer_{stamp}.exe'}")

    return zip_path


def main():
    ap = argparse.ArgumentParser(description="Build standalone BMW HU_NBT freeware release package")
    ap.add_argument("--base", type=Path, default=None, help="Existing release ZIP whose payload/ is used as the starting base")
    ap.add_argument("--most2", action="store_true", help="Overlay latest MOST2-LIVE boot.sh, most_dde, nbt_cluster, nbt_decoder, plugins, and nbt_diagd_x86")
    ap.add_argument("--exe", action="store_true", help="Also build single-file .exe using PyInstaller")
    ap.add_argument("--out", type=str, default=str(DIST_ROOT), help="Output directory path (e.g. C:\\Users\\me\\Desktop\\release)")
    args = ap.parse_args()
    package_release(Path(args.out), base_zip=args.base, most2=args.most2, build_exe=args.exe)


if __name__ == "__main__":
    main()

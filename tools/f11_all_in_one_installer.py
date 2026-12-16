#!/usr/bin/env python3
"""
BMW F11 525d xDrive — All-in-One Builder & Safe Installer GUI
(Patched Android Auto + F11 HUD Option + nbt-f11-diag Native Diagnostic Daemon)

Safety:
  - Uses nbt-android-auto's audited A/B-slot installer (2-minute auto-rollback guard).
  - Deploys nbt-f11-diag ONLY to /var/opt/hmi/data/rw/NbtF11Diag/ with SHA-256 verification.
  - Reboots ONLY via nbt_aa_installer's safe reboot (NEVER /sbin/shutdown).
"""

import hashlib
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import messagebox, scrolledtext, ttk
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIAG_ROOT_DEFAULT = ROOT.parent / "nbt-f11-diag"
LOCAL = ROOT / "local"
HMI_LIBS = LOCAL / "hmi-libs"
PEM_DIR = LOCAL / "pem"
PASS_FILE = LOCAL / "password.txt"

V2026_ZIP_URL = (
    "https://github.com/JayJay3071/nbt-android-auto/releases/download/"
    "v2026.12.14/NBT-AndroidAuto-Python-2026.12.14.zip"
)
DIAG_REMOTE_DIR = "/var/opt/hmi/data/rw/NbtF11Diag"
F11_HUD_FLAG = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa"
F15_HUD_OLD = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster-f15-hud"


def _import_paramiko():
    try:
        import paramiko
        return paramiko
    except ImportError as exc:
        raise RuntimeError(
            "paramiko 모듈이 없습니다. PowerShell에서 'pip install \"paramiko>=3.4,<4\"' 를 실행하거나 "
            "F11_AllInOne_Install.cmd로 실행하세요."
        ) from exc


def _load_aa_installer():
    sys.path.insert(0, str(ROOT / "installer"))
    import nbt_aa_installer as aa_inst
    return aa_inst


def ssh_connect(host: str, password: str):
    paramiko = _import_paramiko()
    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    client.connect(
        host,
        port=22,
        username="root",
        password=password,
        timeout=12,
        auth_timeout=12,
        banner_timeout=12,
        look_for_keys=False,
        allow_agent=False,
    )
    return client


def ssh_run(client, cmd: str, timeout: int = 30):
    _, stdout, stderr = client.exec_command(cmd, timeout=timeout)
    out = stdout.read().decode("utf-8", errors="replace")
    err = stderr.read().decode("utf-8", errors="replace")
    rc = stdout.channel.recv_exit_status()
    return rc, out, err


def ssh_download_file(client, remote_path: str, local_path: Path):
    """Read remote file via cat over SSH exec (works even when QNX has no SFTP subsystem)."""
    _, stdout, stderr = client.exec_command(f"cat '{remote_path}'", timeout=60)
    data = stdout.read()
    err = stderr.read().decode("utf-8", errors="replace")
    rc = stdout.channel.recv_exit_status()
    if rc != 0 or not data:
        raise RuntimeError(f"원격 파일 복사 실패 ({remote_path}): rc={rc} {err.strip()}")
    local_path.parent.mkdir(parents=True, exist_ok=True)
    local_path.write_bytes(data)
    return len(data)


def ssh_upload_verified(client, local_path: Path, remote_path: str, mode: str = "644"):
    """Write local file to remote_path.tmp, verify SHA-256 or size, then atomic mv + chmod."""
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
    rc = stdout.channel.recv_exit_status()
    if rc != 0:
        err = stderr.read().decode("utf-8", errors="replace")
        raise RuntimeError(f"업로드 실패 ({remote_path}): {err}")

    # Read back and verify byte-for-byte SHA-256
    _, r_out, _ = client.exec_command(f"cat '{tmp_path}'", timeout=60)
    readback = r_out.read()
    if hashlib.sha256(readback).hexdigest() != expected_sha:
        ssh_run(client, f"rm -f '{tmp_path}'")
        raise RuntimeError(f"검증 실패 (SHA-256 불일치): {remote_path}")

    rc, _, err = ssh_run(client, f"chmod {mode} '{tmp_path}' && mv '{tmp_path}' '{remote_path}'")
    if rc != 0:
        raise RuntimeError(f"파일 적용 실패 ({remote_path}): {err}")


def ensure_pem_files(log):
    needed = ["cert.pem", "key.pem", "ca.pem"]
    if all((PEM_DIR / f).is_file() for f in needed):
        log("✔ AA TLS 인증서(cert/key/ca.pem) 이미 준비됨")
        return

    PEM_DIR.mkdir(parents=True, exist_ok=True)
    zip_path = LOCAL / "v2026.12.14_tmp.zip"
    log("⬇ v2026.12.14 릴리즈에서 AA 인증서(cert/key/ca.pem) 다운로드 중...")
    urllib.request.urlretrieve(V2026_ZIP_URL, zip_path)
    try:
        with zipfile.ZipFile(zip_path) as zf:
            found = set()
            for name in zf.namelist():
                base = Path(name).name
                if base in needed:
                    (PEM_DIR / base).write_bytes(zf.read(name))
                    found.add(base)
            missing = set(needed) - found
            if missing:
                raise RuntimeError(f"zip에서 인증서를 찾지 못했습니다: {missing}")
    finally:
        zip_path.unlink(missing_ok=True)
    log("✔ AA TLS 인증서 3종 추출 완료")


def ensure_hmi_libs(host: str, password: str, log):
    libs = ["libAppFramework.A.so", "libCoreFramework.A.so"]
    if all((HMI_LIBS / f).is_file() for f in libs):
        log("✔ 차량 HMI 라이브러리(libAppFramework/libCoreFramework) 이미 준비됨")
        return

    log(f"⬇ HU_NBT({host})에서 HMI 라이브러리 2종 자동 복사 중...")
    client = ssh_connect(host, password)
    try:
        for lib in libs:
            dst = HMI_LIBS / lib
            if not dst.is_file():
                n = ssh_download_file(client, f"/opt/hmi/lib/{lib}", dst)
                log(f"  ✔ {lib} 복사 완료 ({n:,} bytes)")
    finally:
        client.close()


def run_subprocess_stream(cmd, cwd: Path, log):
    log(f"▶ 실행: {' '.join(str(c) for c in cmd)}")
    proc = subprocess.Popen(
        [str(c) for c in cmd],
        cwd=str(cwd),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    assert proc.stdout is not None
    for line in proc.stdout:
        log("  " + line.rstrip("\r\n"))
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"명령 실패 (exit={rc}): {' '.join(str(c) for c in cmd)}")


class AllInOneApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("BMW HU_NBT (ID4) 통합 설치기 — Android Auto + HUD + 차량진단")
        self.root.geometry("820x690")
        self.root.minsize(720, 580)

        self.log_q = queue.Queue()
        self.busy = False

        self._build_ui()
        self._load_saved_password()
        self._poll_log()

    def _build_ui(self):
        pad = {"padx": 12, "pady": 6}

        title = ttk.Label(
            self.root,
            text="BMW HU_NBT (ID4) — Android Auto + HUD + 차량진단 원클릭 설치기",
            font=("Malgun Gothic", 13, "bold"),
        )
        title.pack(anchor="w", padx=14, pady=(12, 2))

        notice = ttk.Label(
            self.root,
            text="※ 이 프로그램은 비영리 목적 무료배포판입니다. 유료작업금지",
            font=("Malgun Gothic", 10, "bold"),
            foreground="#B71C1C",
        )
        notice.pack(anchor="w", padx=14, pady=(0, 4))

        sub = ttk.Label(
            self.root,
            text="ENET 케이블 연결 + 이그니션 ON 상태에서 HU_NBT 비밀번호만 입력하고 시작 버튼을 누르세요.",
            foreground="#444",
        )
        sub.pack(anchor="w", padx=14, pady=(0, 8))

        # Connection frame
        conn_f = ttk.LabelFrame(self.root, text="1. HU_NBT 연결 정보")
        conn_f.pack(fill="x", **pad)

        ttk.Label(conn_f, text="HU_NBT IP:").grid(row=0, column=0, sticky="w", padx=8, pady=6)
        self.host_var = tk.StringVar(value="169.254.199.99")
        ttk.Entry(conn_f, textvariable=self.host_var, width=22).grid(row=0, column=1, sticky="w", padx=4, pady=6)

        ttk.Label(conn_f, text="SSH Root 비밀번호:").grid(row=0, column=2, sticky="w", padx=(18, 4), pady=6)
        self.pass_var = tk.StringVar(value="")
        ttk.Entry(conn_f, textvariable=self.pass_var, show="*", width=22).grid(row=0, column=3, sticky="w", padx=4, pady=6)

        ttk.Label(conn_f, text="진단 데몬 경로:").grid(row=1, column=0, sticky="w", padx=8, pady=4)
        self.diag_var = tk.StringVar(value=str(DIAG_ROOT_DEFAULT))
        ttk.Entry(conn_f, textvariable=self.diag_var, width=62).grid(row=1, column=1, columnspan=3, sticky="ew", padx=4, pady=4)
        conn_f.columnconfigure(3, weight=1)

        # Options frame
        opt_f = ttk.LabelFrame(self.root, text="2. 설치 항목 선택")
        opt_f.pack(fill="x", **pad)

        self.do_aa = tk.BooleanVar(value=True)
        self.do_hud = tk.BooleanVar(value=True)
        self.do_diag = tk.BooleanVar(value=True)
        self.do_idrive_plugins = tk.BooleanVar(value=False)
        self.do_reboot = tk.BooleanVar(value=True)

        ttk.Checkbutton(
            opt_f,
            text="Android Auto 빌드 & A/B 슬롯 안전 설치 (HUD 한글/과속카메라, 우측 오버레이, RVC 복귀, 라디오/이그니션)",
            variable=self.do_aa,
        ).pack(anchor="w", padx=10, pady=3)
        ttk.Checkbutton(
            opt_f,
            text="6WA+HUD 옵션 파일 자동 활성화 (hud-6wa: 화살표·거리·한글 도로명·과속카메라 HUD)",
            variable=self.do_hud,
        ).pack(anchor="w", padx=10, pady=3)
        ttk.Checkbutton(
            opt_f,
            text="차량 진단 데몬 빌드 & 설치 (/var/opt/hmi/data/rw/NbtF11Diag/nbt_diagd_x86)",
            variable=self.do_diag,
        ).pack(anchor="w", padx=10, pady=3)
        ttk.Checkbutton(
            opt_f,
            text="iDrive '차량 정보' 4개 네이티브 메뉴 플러그인 설치 (DPF / 고장코드 / 구동계정보 / xDrive 구동력)",
            variable=self.do_idrive_plugins,
        ).pack(anchor="w", padx=10, pady=3)
        ttk.Checkbutton(
            opt_f,
            text="설치 완료 후 HU_NBT 안전 재부팅 (내장 안전 리셋 사용 — /sbin/shutdown 미사용)",
            variable=self.do_reboot,
        ).pack(anchor="w", padx=10, pady=(3, 6))

        # Action buttons
        btn_f = ttk.Frame(self.root)
        btn_f.pack(fill="x", padx=12, pady=6)

        self.btn_all = ttk.Button(btn_f, text="원클릭 준비 → 빌드 → 일괄 설치 시작", command=self.on_full_install)
        self.btn_all.pack(side="left", padx=(0, 8), ipadx=10, ipady=6)

        self.btn_install_only = ttk.Button(btn_f, text="이미 빌드됨 → 바로 설치만", command=self.on_install_only)
        self.btn_install_only.pack(side="left", padx=(0, 8), ipadx=6, ipady=6)

        self.btn_build = ttk.Button(btn_f, text="빌드만", command=self.on_build_only)
        self.btn_build.pack(side="left", padx=(0, 8), ipadx=6, ipady=6)

        self.btn_dtc = ttk.Button(btn_f, text="DTC 스캔 테스트", command=self.on_test_dtc)
        self.btn_dtc.pack(side="left", padx=(0, 8), ipadx=6, ipady=6)

        self.btn_tja_test = ttk.Button(btn_f, text="TJA HUD 미리보기 토글", command=self.on_toggle_tja_preview)
        self.btn_tja_test.pack(side="left", ipadx=6, ipady=6)

        # Log output
        log_f = ttk.LabelFrame(self.root, text="진행 로그")
        log_f.pack(fill="both", expand=True, padx=12, pady=(4, 12))

        self.log_box = scrolledtext.ScrolledText(log_f, font=("Consolas", 9), state="disabled", wrap="word")
        self.log_box.pack(fill="both", expand=True, padx=6, pady=6)

    def _load_saved_password(self):
        if PASS_FILE.is_file():
            lines = PASS_FILE.read_text(encoding="utf-8", errors="ignore").splitlines()
            if lines and lines[0].strip():
                self.pass_var.set(lines[0].strip())

    def log(self, msg: str):
        self.log_q.put(msg)

    def _poll_log(self):
        try:
            while True:
                msg = self.log_q.get_nowait()
                self.log_box.configure(state="normal")
                self.log_box.insert("end", msg + "\n")
                self.log_box.see("end")
                self.log_box.configure(state="disabled")
        except queue.Empty:
            pass
        self.root.after(100, self._poll_log)

    def _set_busy(self, busy: bool):
        self.busy = busy
        state = "disabled" if busy else "normal"
        self.btn_all.configure(state=state)
        self.btn_install_only.configure(state=state)
        self.btn_build.configure(state=state)
        self.btn_dtc.configure(state=state)
        self.btn_tja_test.configure(state=state)

    def _start_worker(self, fn):
        if self.busy:
            return
        host = self.host_var.get().strip()
        pw = self.pass_var.get()
        if not host or not pw:
            messagebox.showwarning("입력 필요", "HU_NBT IP와 SSH Root 비밀번호를 입력해 주세요.")
            return
        self._set_busy(True)

        def run():
            try:
                fn(host, pw)
            except Exception as exc:
                self.log(f"\n[오류] {exc}")
                self.root.after(0, lambda: messagebox.showerror("오류 발생", str(exc)))
            finally:
                self.root.after(0, lambda: self._set_busy(False))

        threading.Thread(target=run, daemon=True).start()

    def _build_steps(self, host: str, pw: str):
        LOCAL.mkdir(exist_ok=True)
        PASS_FILE.write_text(pw + "\n", encoding="utf-8")

        if self.do_aa.get():
            self.log("=== [1/4] AA 빌드 재료 준비 (인증서 & 차량 HMI 라이브러리) ===")
            ensure_pem_files(self.log)
            ensure_hmi_libs(host, pw, self.log)

            self.log("\n=== [2/4] Android Auto F11 패치판 QNX 전체 빌드 ===")
            run_subprocess_stream([sys.executable, "-u", "scripts/build_all.py"], ROOT, self.log)
            self.log("✔ Android Auto QNX 빌드 완료!")

        if self.do_diag.get():
            diag_dir = Path(self.diag_var.get().strip())
            ps1 = diag_dir / "build_qnx.ps1"
            if not ps1.is_file():
                raise RuntimeError(f"nbt-f11-diag build_qnx.ps1을 찾을 수 없습니다: {ps1}")
            self.log("\n=== [3/4] nbt-f11-diag 진단 데몬 QNX 빌드 ===")
            run_subprocess_stream(
                ["powershell", "-ExecutionPolicy", "Bypass", "-File", str(ps1)],
                diag_dir,
                self.log,
            )
            self.log("✔ nbt_diagd_x86 빌드 완료!")

        if self.do_idrive_plugins.get():
            self.log("\n=== [선택] iDrive '차량 정보' 3개 네이티브 메뉴 플러그인 QNX 빌드 ===")
            ensure_hmi_libs(host, pw, self.log)
            plugins_out = ROOT / "build" / "f11_plugins"
            run_subprocess_stream(
                [sys.executable, "-u", "src/idrive/f11_diag/make_f11_diag_resources.py", str(plugins_out)],
                ROOT,
                self.log,
            )
            qnx_bin = Path(r"C:\QNX650\host\win32\x86\usr\bin")
            qcc = qnx_bin / "qcc.exe"
            if not qcc.is_file():
                raise RuntimeError(f"QNX qcc.exe를 찾을 수 없습니다: {qcc}")
            env = os.environ.copy()
            env["PATH"] = str(qnx_bin) + os.pathsep + env.get("PATH", "")
            env["QNX_HOST"] = "C:/QNX650/host/win32/x86"
            env["QNX_TARGET"] = "C:/QNX650/target/qnx6"
            if not env.get("QNX_CONFIGURATION"):
                env["QNX_CONFIGURATION"] = r"C:\Program Files (x86)\QNX Software Systems"

            plugin_modes = [
                ("NbtF11Dpf", 1),
                ("NbtF11Dtc", 2),
                ("NbtF11Drive", 3),
                ("NbtF11Xdrive", 4),
            ]
            for pname, mode in plugin_modes:
                out_so = plugins_out / pname / f"lib{pname}.so"
                cmd = [
                    str(qcc),
                    "-V4.4.2,gcc_ntox86_cpp-ne",
                    "-O2", "-Wall", "-Wextra",
                    "-shared", "-fPIC", "-fno-exceptions", "-fno-rtti", "-Wl,-z,defs",
                    f"-DF11_PLUGIN_MODE={mode}",
                    str(ROOT / "src" / "idrive" / "f11_diag" / "f11_idrive_plugin.cpp"),
                    "-o", str(out_so),
                    "-L" + HMI_LIBS.as_posix(),
                    "-lAppFramework.A", "-lCoreFramework.A", "-lsocket", "-lm",
                ]
                self.log(f"▶ 컴파일: lib{pname}.so (mode={mode})")
                proc = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if proc.stdout:
                    for line in proc.stdout.splitlines():
                        self.log("  " + line)
                if proc.returncode != 0:
                    raise RuntimeError(f"lib{pname}.so 빌드 실패 (exit={proc.returncode})")
            self.log("✔ iDrive 차량정보 4개 플러그인(DPF/고장코드/구동계/xDrive) 빌드 완료!")

    def _install_steps(self, host: str, pw: str):
        self.log("\n=== [4/4] HU_NBT 안전 일괄 설치 ===")
        aa_inst = _load_aa_installer()

        if self.do_aa.get():
            self.log("▶ Android Auto A/B 슬롯 안전 설치 중...")
            nbt = aa_inst.Nbt(host, 22, "root", password=pw, log=self.log)
            try:
                aa_inst.install(nbt, self.log)
            finally:
                nbt.close()
            self.log("✔ Android Auto A/B 슬롯 설치 완료!")

        if self.do_hud.get() or self.do_diag.get() or self.do_idrive_plugins.get():
            client = ssh_connect(host, pw)
            try:
                if self.do_hud.get():
                    rc, _, err = ssh_run(
                        client,
                        f"mkdir -p /var/opt/hmi/data/rw/NbtAndroidAutoRT && rm -f '{F15_HUD_OLD}' && touch '{F11_HUD_FLAG}'",
                    )
                    if rc != 0:
                        raise RuntimeError(f"hud-6wa 설정 실패: {err}")
                    self.log(f"✔ F11 6WA+HUD 옵션 활성화 완료 ({F11_HUD_FLAG}, 기존 cluster-f15-hud 제거)")
                    cam_bin = ROOT / "local" / "cameras.bin"
                    cam_zip = ROOT / "local" / "cameras.zip"
                    if not cam_bin.is_file() and cam_zip.is_file():
                        import zipfile
                        with zipfile.ZipFile(cam_zip, "r") as zf:
                            if "cameras.bin" in zf.namelist():
                                cam_bin.write_bytes(zf.read("cameras.bin"))
                    if cam_bin.is_file():
                        self.log("▶ 과속카메라 DB (local/cameras.bin) 업로드 & SHA-256 검증 중...")
                        ssh_upload_verified(client, cam_bin, "/var/opt/hmi/data/rw/NbtAndroidAutoRT/cameras.bin", mode="644")
                        self.log("✔ 과속카메라 DB 설치 완료! (추후 업데이트는 USB 루트에 cameras.bin 넣기만 하면 자동 동기화)")

                if self.do_diag.get():
                    diag_dir = Path(self.diag_var.get().strip())
                    bin_path = diag_dir / "build" / "nbt_diagd_x86"
                    cfg_path = diag_dir / "config" / "n47d20d_dids.cfg"
                    if not bin_path.is_file():
                        raise RuntimeError(f"빌드된 바이너리가 없습니다: {bin_path}")
                    self.log(f"▶ nbt_diagd_x86 업로드 & SHA-256 검증 중 ({DIAG_REMOTE_DIR})...")
                    ssh_upload_verified(client, bin_path, f"{DIAG_REMOTE_DIR}/nbt_diagd_x86", mode="755")
                    if cfg_path.is_file():
                        ssh_upload_verified(client, cfg_path, f"{DIAG_REMOTE_DIR}/n47d20d_dids.cfg", mode="644")
                    self.log("✔ nbt-f11-diag 진단 데몬 설치 & 검증 완료!")

                if self.do_idrive_plugins.get():
                    plugins_out = ROOT / "build" / "f11_plugins"
                    for pname in ("NbtF11Dpf", "NbtF11Dtc", "NbtF11Drive", "NbtF11Xdrive"):
                        pdir = plugins_out / pname
                        remote_pdir = f"/var/opt/hmi/data/rw/Plugins/{pname}"
                        self.log(f"▶ iDrive 차량정보 플러그인 설치 중: {pname} -> {remote_pdir}")
                        for fname, mode in (
                            (f"lib{pname}.so", "755"),
                            (f"{pname}.xml", "644"),
                            (f"{pname}.manifest", "644"),
                            (f"{pname}_ALL_Texts.zip", "644"),
                            (f"{pname}_ALL_Images.zip", "644"),
                        ):
                            fpath = pdir / fname
                            if not fpath.is_file():
                                raise RuntimeError(f"플러그인 파일 누락: {fpath}")
                            ssh_upload_verified(client, fpath, f"{remote_pdir}/{fname}", mode=mode)
                        self.log(f"  ✔ {pname} 설치 & SHA-256 검증 완료")
            finally:
                client.close()

        if self.do_reboot.get():
            self.log("\n▶ HU_NBT 안전 재부팅 요청 중 (내장 안전 리셋)...")
            nbt = aa_inst.Nbt(host, 22, "root", password=pw, log=self.log)
            try:
                aa_inst.reboot(nbt, self.log, host=host)
            finally:
                nbt.close()
            self.log("✔ 안전 재부팅 명령 전송 완료!")

        self.log("\n🎉 일괄 설치가 모두 완료되었습니다!")
        self.log("⚠ 중요: 재부팅 후 2분간 이그니션을 유지해 화면 하단 빨간 박스가 초록색으로 바뀔 때까지 기다려 주세요.")
        self.root.after(
            0,
            lambda: messagebox.showinfo(
                "설치 완료",
                "일괄 설치가 완료되었습니다!\n\n"
                "재부팅 후 2분간 이그니션을 유지하여 화면 하단 빨간 박스가 초록색으로 변할 때까지 기다려 주세요.",
            ),
        )

    def on_build_only(self):
        def worker(host, pw):
            self._build_steps(host, pw)
            self.log("\n🎉 모든 QNX 빌드가 성공적으로 완료되었습니다!")
            self.root.after(0, lambda: messagebox.showinfo("빌드 완료", "모든 QNX 빌드가 완료되었습니다!"))

        self._start_worker(worker)

    def on_install_only(self):
        if not messagebox.askyesno(
            "바로 설치 확인",
            "이미 빌드된 결과물을 HU_NBT에 바로 설치합니다.\n\n"
            "설치 후 재부팅되면 2분간 이그니션을 끄지 말고 화면 하단 박스가 초록색이 될 때까지 기다려 주세요.",
        ):
            return

        def worker(host, pw):
            self._install_steps(host, pw)

        self._start_worker(worker)

    def on_full_install(self):
        if not messagebox.askyesno(
            "일괄 설치 확인",
            "차량 시동(또는 이그니션 ON) 정차 상태이며 ENET 케이블이 연결되어 있나요?\n\n"
            "설치 후 재부팅되면 2분간 이그니션을 끄지 말고 화면 하단 박스가 초록색이 될 때까지 기다려 주세요.",
        ):
            return

        def worker(host, pw):
            self._build_steps(host, pw)
            self._install_steps(host, pw)

        self._start_worker(worker)

    def on_test_dtc(self):
        def worker(host, pw):
            self.log("\n=== [실차 진단 테스트] nbt_diagd_x86 --scan-dtc ===")
            client = ssh_connect(host, pw)
            try:
                cmd = (
                    "export LD_LIBRARY_PATH=/fs/sda0/lib:/lib:/opt/sys/lib:/fs/sda0/lib/graphics:/fs/sda0/lib/graphics/tunnelcreek; "
                    f"'{DIAG_REMOTE_DIR}/nbt_diagd_x86' --gateway auto --fallback-gateway 169.254.98.45 "
                    f"--config '{DIAG_REMOTE_DIR}/n47d20d_dids.cfg' --scan-dtc"
                )
                rc, out, err = ssh_run(client, cmd, timeout=30)
                if out:
                    for line in out.splitlines():
                        self.log("  " + line)
                if err:
                    self.log("  [stderr] " + err.strip())
                self.log(f"✔ DTC 스캔 종료 (rc={rc})")
            finally:
                client.close()

        self._start_worker(worker)

    def on_toggle_tja_preview(self):
        def worker(host, pw):
            self.log("\n=== [TJA 6WA HUD 아이콘 정차 미리보기 토글] ===")
            client = ssh_connect(host, pw)
            try:
                cmd = (
                    "if [ -f /fs/ram3/nbt-f11-tja-test ]; then "
                    "  rm -f /fs/ram3/nbt-f11-tja-test; echo OFF; "
                    "else "
                    "  touch /fs/ram3/nbt-f11-tja-test; echo ON; "
                    "fi"
                )
                rc, out, err = ssh_run(client, cmd, timeout=10)
                state = out.strip()
                if state == "ON":
                    self.log("✔ TJA HUD 미리보기 ON — 구형 6WA HUD에 핸들+차선 아이콘 & AA 오버레이 [TJA ON]이 표시됩니다.")
                elif state == "OFF":
                    self.log("✔ TJA HUD 미리보기 OFF — 원래 상태로 복귀합니다.")
                else:
                    self.log(f"  응답(rc={rc}): {out} {err}")
            finally:
                client.close()

        self._start_worker(worker)


def main():
    root = tk.Tk()
    AllInOneApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()

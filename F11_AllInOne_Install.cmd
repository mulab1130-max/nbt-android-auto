@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"

echo ============================================================
echo   BMW F11 525d 통합 빌더 ^& 설치기 (Android Auto + 진단 데몬)
echo ============================================================
echo.

set "PY_CMD="
py -3 --version >nul 2>&1
if not errorlevel 1 (
    set "PY_CMD=py -3"
) else (
    python --version >nul 2>&1
    if not errorlevel 1 (
        set "PY_CMD=python"
    )
)

if "%PY_CMD%"=="" (
    echo [오류] Python 3가 설치되어 있지 않습니다. Python 3.8 이상을 설치해 주세요.
    pause
    exit /b 1
)

echo [확인] 사용 중인 Python: %PY_CMD%
%PY_CMD% -c "import paramiko" >nul 2>&1
if errorlevel 1 (
    echo [준비] paramiko 패키지 자동 설치 중...
    %PY_CMD% -m pip install "paramiko>=3.4,<4"
    if errorlevel 1 (
        echo [오류] paramiko 설치 실패. 인터넷 연결을 확인해 주세요.
        pause
        exit /b 1
    )
)

echo [실행] 통합 설치 GUI 창을 여는 중...
%PY_CMD% "%~dp0tools\f11_all_in_one_installer.py"
if errorlevel 1 (
    echo.
    echo [종료] 오류가 발생했습니다. 위 메시지를 확인해 주세요.
    pause
)

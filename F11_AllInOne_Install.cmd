@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"

echo ============================================================
echo   BMW F11 525d 통합 빌더 ^& 설치기 (Android Auto + 진단 데몬)
echo ============================================================
echo.

where python >nul 2>&1
if errorlevel 1 (
    echo [오류] Python이 설치되어 있지 않습니다. Python 3.8 이상을 설치해 주세요.
    pause
    exit /b 1
)

python -c "import paramiko" >nul 2>&1
if errorlevel 1 (
    echo [준비] paramiko 패키지 자동 설치 중...
    python -m pip install "paramiko>=3.4,<4"
    if errorlevel 1 (
        echo [오류] paramiko 설치 실패. 인터넷 연결을 확인해 주세요.
        pause
        exit /b 1
    )
)

echo [실행] 통합 설치 GUI 창을 여는 중...
python "%~dp0tools\f11_all_in_one_installer.py"
if errorlevel 1 (
    echo.
    echo [종료] 오류가 발생했습니다. 위 메시지를 확인해 주세요.
    pause
)

@echo off
cd /d "%~dp0"
where uv >nul 2>nul || (
    echo Install uv first: https://docs.astral.sh/uv/getting-started/installation/
    pause
    exit /b 1
)
uv venv --clear --python 3.13 .venv && uv pip install --python .venv -r requirements.txt && echo Ready. Now run "Turn on".
pause

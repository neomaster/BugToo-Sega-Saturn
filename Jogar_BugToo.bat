@echo off
cd /d "%~dp0"
if exist "%~dp0build-static\bugtoo.exe" (
    start "" "%~dp0build-static\bugtoo.exe" "%~dp0Bug Too! (USA).cue" "%~dp0manifest\versions.txt"
) else (
    echo build-static\bugtoo.exe nao encontrado. Compile com CMake + MSVC primeiro.
    pause
)

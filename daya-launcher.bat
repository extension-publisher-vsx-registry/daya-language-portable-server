@echo off
setlocal
set "APP_DIR=%~dp0"

if "%~1"=="" (
    if exist "main.dya" (
        "%APP_DIR%daya.exe" "main.dya"
    ) else (
        "%APP_DIR%daya.exe" "%APP_DIR%main.dya"
    )
) else (
    "%APP_DIR%daya.exe" "%~1" %2 %3 %4 %5
)
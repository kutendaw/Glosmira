@echo off
rem SPDX-FileCopyrightText: 2026 Glosmira contributors
rem SPDX-License-Identifier: AGPL-3.0-only
cd /d "%~dp0.."
call scripts\build.cmd || exit /b 1
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VSROOT=%%i"
"%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe" --test-dir build --output-on-failure -j 4

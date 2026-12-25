@echo off
rem SPDX-FileCopyrightText: 2026 Glosmira contributors
rem SPDX-License-Identifier: AGPL-3.0-only
setlocal
chcp 65001 >nul
if not defined VF_ROOT set "VF_ROOT=%LOCALAPPDATA%\Programs"
if not defined VF_MENU set "VF_MENU=%APPDATA%\Microsoft\Windows\Start Menu\Programs"
rem Offer to close the installed copy or one started from this folder (found by path).
set "VF_EXE=%VF_ROOT%\Glosmira\Glosmira.exe"
set "VF_HERE=%~dp0"
powershell -NoProfile -Command "if(Get-Process 'Glosmira' -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $env:VF_EXE -or $_.Path -like ($env:VF_HERE+'Glosmira*')}){exit 1}"
if not errorlevel 1 goto closed
echo Glosmira сейчас работает. Чтобы продолжить, её нужно закрыть.
if not defined VF_QUIET choice /c YN /n /m "Закрыть её сейчас? Настройки сохранены. [Y - да, N - нет] "
if not defined VF_QUIET if errorlevel 2 goto cancelled
powershell -NoProfile -Command "Get-Process 'Glosmira' -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $env:VF_EXE -or $_.Path -like ($env:VF_HERE+'Glosmira*')} | ForEach-Object {$_.Kill(); [void]$_.WaitForExit(5000)}"
:closed
if exist "%VF_ROOT%\Common\VST3\Glosmira.vst3\" rmdir /s /q "%VF_ROOT%\Common\VST3\Glosmira.vst3"
if exist "%VF_ROOT%\Glosmira\Glosmira.exe" del /q "%VF_ROOT%\Glosmira\Glosmira.exe"
for %%f in (LICENSE.txt LICENSE-GPL-3.0.txt THIRD_PARTY_NOTICES.txt) do if exist "%VF_ROOT%\Glosmira\%%f" del /q "%VF_ROOT%\Glosmira\%%f"
if exist "%VF_ROOT%\Glosmira\" rmdir "%VF_ROOT%\Glosmira" 2>nul
if exist "%VF_MENU%\Glosmira.lnk" del /q "%VF_MENU%\Glosmira.lnk"
if exist "%VF_MENU%\Startup\Glosmira.lnk" del /q "%VF_MENU%\Startup\Glosmira.lnk"
echo Удалено. Пресеты и настройки остались в %APPDATA%\Glosmira
if not defined VF_QUIET pause
exit /b 0
:cancelled
echo Отменено, ничего не изменено.
if not defined VF_QUIET pause
exit /b 1

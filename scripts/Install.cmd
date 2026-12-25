@echo off
rem SPDX-FileCopyrightText: 2026 Glosmira contributors
rem SPDX-License-Identifier: AGPL-3.0-only
setlocal
chcp 65001 >nul
cd /d "%~dp0"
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
if not exist "Glosmira.vst3\" (echo Рядом с этим файлом нет Glosmira.vst3.& goto fail)
robocopy "Glosmira.vst3" "%VF_ROOT%\Common\VST3\Glosmira.vst3" /E /R:1 /W:1 /NJH /NJS /NFL /NDL >nul
if errorlevel 8 (echo Не удалось скопировать плагин. Закройте DAW и повторите.& goto fail)
if not exist "%VF_ROOT%\Glosmira" mkdir "%VF_ROOT%\Glosmira"
copy /y "Glosmira.exe" "%VF_ROOT%\Glosmira\" >nul || (echo Не удалось скопировать Glosmira. Закройте программу и повторите.& goto fail)
for %%f in (LICENSE.txt LICENSE-GPL-3.0.txt THIRD_PARTY_NOTICES.txt) do if exist "%%f" copy /y "%%f" "%VF_ROOT%\Glosmira\" >nul
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $env:VF_MENU 'Glosmira.lnk'));$s.TargetPath=(Join-Path $env:VF_ROOT 'Glosmira\Glosmira.exe');$s.Save()"
echo Установлено.
echo   Плагин: %VF_ROOT%\Common\VST3\Glosmira.vst3
echo   Программа: меню Пуск, "Glosmira"
if not defined VF_QUIET pause
exit /b 0
:fail
if not defined VF_QUIET pause
exit /b 1
:cancelled
echo Отменено, ничего не изменено.
if not defined VF_QUIET pause
exit /b 1

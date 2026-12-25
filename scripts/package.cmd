@echo off
rem SPDX-FileCopyrightText: 2026 Glosmira contributors
rem SPDX-License-Identifier: AGPL-3.0-only
setlocal
cd /d "%~dp0.."
call scripts\build.cmd plugin app || exit /b 1
if not exist dist mkdir dist
robocopy build\Glosmira_artefacts\Release\VST3\Glosmira.vst3 dist\Glosmira.vst3 /E /NJH /NJS /NFL /NDL >nul
copy /y "build\GlosmiraApp_artefacts\Release\Glosmira.exe" dist\ >nul || exit /b 1
copy /y scripts\Install.cmd dist\ >nul
copy /y scripts\Uninstall.cmd dist\ >nul
copy /y LICENSE dist\LICENSE.txt >nul
copy /y licenses\GPL-3.0.txt dist\LICENSE-GPL-3.0.txt >nul
copy /y docs\USER_GUIDE.ru.md dist\ >nul
copy /y docs\USER_GUIDE.en.md dist\ >nul
copy /y docs\INSTALL.ru.md dist\ >nul
copy /y docs\LICENSES.md dist\ >nul
copy /y THIRD_PARTY_NOTICES.txt dist\ >nul
if not exist dist\images mkdir dist\images
for %%f in (vst asio) do copy /y docs\images\%%f_compatible.png dist\images\ >nul || exit /b 1
rem The plug-in is often copied alone, so it carries the licences too.
for %%f in (LICENSE.txt LICENSE-GPL-3.0.txt THIRD_PARTY_NOTICES.txt) do copy /y dist\%%f dist\Glosmira.vst3\Contents\Resources\ >nul
echo dist is ready.

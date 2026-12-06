@echo off
rem SPV3.4 release zip: everything SPV3.4 needs to run, in one zip for players (assumes a normal Halo CE install on
rem their PC). Written by Claude 2026-12-03. The file list is apps\spv3_release\spv3_release_files.txt (this folder).
rem Nothing else in this folder is changed. The zip goes outside Dropbox (about 10-17 GB).
rem Usage: _claude_spv3_release_zip.bat ["output folder"] [/fast] [/auto]
rem   default output folder D:\SPV3.4_release  -  /fast = quicker, bigger zip  -  /auto = no pause at the end
setlocal
cd /d "%~dp0"
rem One-off tidy: SPV3 jobs used to live in L3K (which is for HCEW only). Move any old copies to L3K\claude_archive.
set "L3K=%~dp0..\L3K"
if exist "%L3K%\claude_archive" (
  for %%F in (_claude_spv3_release_zip.bat _claude_spv3_release_zip_log.txt _claude_spv3_launcher_build.bat _claude_spv3_launcher_build_log.txt _claude_spv3_fresh_pc_pack.bat _claude_spv3_fresh_pc_pack_log.txt) do if exist "%L3K%\%%F" move /y "%L3K%\%%F" "%L3K%\claude_archive\%%F" >nul
  if exist "%L3K%\apps\spv3_release" if not exist "%L3K%\claude_archive\spv3_release_old" move "%L3K%\apps\spv3_release" "%L3K%\claude_archive\spv3_release_old" >nul
)
set "OUT=D:\SPV3.4_release"
set "LEVEL=Optimal"
set "AUTO="
:args
if "%~1"=="" goto run
if /i "%~1"=="/fast" ( set "LEVEL=Fastest" & shift & goto args )
if /i "%~1"=="/auto" ( set "AUTO=1" & shift & goto args )
set "OUT=%~1"
shift
goto args
:run
echo Making the SPV3.4 release zip in %OUT% - this takes a while (the maps are big)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0apps\spv3_release\claude_spv3_release_zip.ps1" -Spv "%~dp0." -OutDir "%OUT%" -Log "%~dp0_claude_spv3_release_zip_log.txt" -Level %LEVEL%
echo.
if not defined AUTO pause

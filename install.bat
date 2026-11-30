@echo off
rem Installs Arklite into Oni Anniversary Edition's AE folder (Windows). Undo with uninstall.bat.
rem
rem   install.bat ["C:\path\to\Oni\AE"]
rem
rem Without a path it looks for AE around the folder this file is in (the zip extracted into Oni\AE,
rem into Oni, or next to Oni; it also works from inside AE), then in the default install folder, then it asks.
rem   AE\Arklite.dll    the mod
rem   AE\realbink.dll   Arklite's loader (Daodan loads this name). The zip carries it as arklite_loader.dll,
rem                     so extracting the zip into AE can't overwrite AE's own realbink.dll (Bink).
rem   AE\bink_orig.dll  AE's original realbink.dll (Bink), renamed; the loader forwards to it
rem   AE\server.bat     starts a dedicated server (server.sh: the same under Wine)
rem   AE\Oni-4GB.exe    Oni.exe with Windows' "large address aware" flag set (Oni.exe itself untouched), and a
rem                     desktop shortcut to it, "Oni Arklite": 4 GB of memory instead of 2 on 64-bit Windows
setlocal EnableExtensions
set "HERE=%~dp0"
set "ONI_SHA256=363cf09684ca6b729b62f22f90701d7ebf9a33778e55b191f5040bccdcdd013d"

if not exist "%HERE%Arklite.dll" ( echo error: Arklite.dll is not next to install.bat & goto fail )
if not exist "%HERE%arklite_loader.dll" ( echo error: arklite_loader.dll is not next to install.bat & goto fail )

set "AE=%~1"
rem An AE folder has Oni.exe and realbink.dll (or bink_orig.dll once Arklite is in). Oni\ can look the
rem same (FPS Daodan's readme puts realbink.dll next to any Oni.exe), so the nearest folder wins: AE
rem under this one, this one (the zip's files extracted straight into AE), then AE next to it, then up.
for %%D in ("%HERE%AE" "%HERE%." "%HERE%..\AE" "%HERE%.." "%HERE%..\.." "%ProgramFiles(x86)%\Oni\AE" "%ProgramFiles%\Oni\AE") do (
	if not defined AE if exist "%%~D\Oni.exe" if exist "%%~D\realbink.dll" set "AE=%%~fD"
	if not defined AE if exist "%%~D\Oni.exe" if exist "%%~D\bink_orig.dll" set "AE=%%~fD"
)
if not defined AE set /p "AE=Oni's AE folder (for example C:\Program Files (x86)\Oni\AE): "
if not defined AE goto fail
if "%AE:~-1%"=="\" set "AE=%AE:~0,-1%"

if not exist "%AE%\Oni.exe" ( echo error: "%AE%" has no Oni.exe; give the AE folder ^(Oni\AE^), not Oni\ & goto fail )
if not exist "%AE%\realbink.dll" if not exist "%AE%\bink_orig.dll" ( echo error: "%AE%" has no realbink.dll; give the AE folder ^(Oni\AE^), and install Anniversary Edition if it isn't there & goto fail )
if not exist "%AE%\binkw32.dll" ( echo error: "%AE%" has no binkw32.dll; install Anniversary Edition first, it brings the Daodan DLL & goto fail )
certutil -hashfile "%AE%\Oni.exe" SHA256 2>nul | findstr /i /c:"%ONI_SHA256%" >nul || echo warning: AE\Oni.exe is not the one Arklite was made for; patches that don't match will be skipped ^(see the newest log in AE\logs^)

rem Keep AE's original realbink.dll (Bink) as bink_orig.dll. When realbink.dll is not Arklite's
rem loader, it is the original: a first install, or the AE Installer put it back. The loader is
rem 3.5 KB and Bink about 280 KB, so the size tells them apart.
set "SIZE="
for %%F in ("%AE%\realbink.dll") do if exist "%%~F" set "SIZE=%%~zF"
if defined SIZE (
	if %SIZE% LSS 65536 goto have_bink
	if exist "%AE%\bink_orig.dll" del /f "%AE%\bink_orig.dll"
	move /y "%AE%\realbink.dll" "%AE%\bink_orig.dll" >nul || goto denied
)
:have_bink
rem No Bink left: an Arklite zip of 0.4.0 or older, extracted straight into AE, put its loader over it.
rem AE keeps Bink in its Daodan package, and Oni\binkw32.dll is the same file.
if not exist "%AE%\bink_orig.dll" for /d %%B in ("%AE%\AEInstaller\packages\*Daodan*") do call :restore_bink "%%~fB\plain\win_only\realbink.dll"
if not exist "%AE%\bink_orig.dll" call :restore_bink "%AE%\..\binkw32.dll"
if not exist "%AE%\bink_orig.dll" ( echo error: no original realbink.dll ^(Bink^) to keep; run the AE Installer again, then install.bat & goto fail )

rem One copy of the save file from before Arklite (custom levels can write save points to it).
if exist "%AE%\persist.dat" if not exist "%AE%\persist.dat.before-arklite" copy /y "%AE%\persist.dat" "%AE%\persist.dat.before-arklite" >nul

rem Extracted straight into AE: Arklite.dll is already in place (copy can't copy a file onto itself).
set "SAME="
for %%A in ("%AE%") do for %%H in ("%HERE%.") do if /i "%%~fA"=="%%~fH" set "SAME=1"
if not defined SAME copy /y "%HERE%Arklite.dll" "%AE%\Arklite.dll" >nul || goto denied
copy /y "%HERE%arklite_loader.dll" "%AE%\realbink.dll" >nul || goto denied
rem A test build beside it (install-test.bat) waits until Options > More... > Other picks it again.
if exist "%AE%\arklite-test\active" del /f "%AE%\arklite-test\active" >nul 2>nul
rem The dedicated server's scripts, next to Oni.exe where they run (zips of 0.4.1 and older have none).
if not defined SAME for %%S in (server.bat server.sh) do if exist "%HERE%%%S" copy /y "%HERE%%%S" "%AE%\%%S" >nul || goto denied
if not exist "%AE%\GameDataFolder\CustomLevels" mkdir "%AE%\GameDataFolder\CustomLevels"

rem Oni-4GB.exe: Oni.exe isn't "large address aware", so Windows gives it 2 GB of memory, and loading an 8-player
rem match could run out (2026-11-30). A copy with that one flag set gets 4 GB on 64-bit Windows. Made here from the
rem player's own Oni.exe, remade at every install, and only from the Oni.exe Arklite was made for.
set "SHORTCUT="
if exist "%AE%\Oni-4GB.exe" del /f "%AE%\Oni-4GB.exe" >nul 2>nul
if exist "%AE%\Oni-4GB.exe" goto denied
certutil -hashfile "%AE%\Oni.exe" SHA256 2>nul | findstr /i /c:"%ONI_SHA256%" >nul || goto no_4gb
powershell -NoProfile -ExecutionPolicy Bypass -Command "$b = [IO.File]::ReadAllBytes($env:AE + '\Oni.exe'); $pe = [BitConverter]::ToInt32($b, 0x3C); $b[$pe + 0x16] = $b[$pe + 0x16] -bor 0x20; [IO.File]::WriteAllBytes($env:AE + '\Oni-4GB.exe', $b)" >nul 2>nul || goto no_copy
powershell -NoProfile -ExecutionPolicy Bypass -Command "$s = (New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Desktop') + '\Oni Arklite.lnk'); $s.TargetPath = $env:AE + '\Oni-4GB.exe'; $s.WorkingDirectory = $env:AE; $s.Save()" >nul 2>nul && set "SHORTCUT=1"
echo Arklite installed into "%AE%".
if defined SHORTCUT echo Start Oni with the "Oni Arklite" shortcut on the desktop ^(AE\Oni-4GB.exe^): it has 4 GB of memory, Oni.exe 2.
if not defined SHORTCUT echo Start Oni with AE\Oni-4GB.exe: it has 4 GB of memory, Oni.exe 2.
echo The newest log in AE\logs lists what was patched.
goto end
:no_copy
if exist "%AE%\Oni-4GB.exe" del /f "%AE%\Oni-4GB.exe" >nul 2>nul
echo Arklite installed into "%AE%".
echo No AE\Oni-4GB.exe: PowerShell couldn't make it. Start Oni as usual ^(2 GB of memory^).
echo The newest log in AE\logs lists what was patched.
goto end
:no_4gb
echo Arklite installed into "%AE%".
echo No AE\Oni-4GB.exe: AE\Oni.exe isn't the one Arklite was made for. Start Oni as usual ^(2 GB of memory^).
echo The newest log in AE\logs lists what was patched.
goto end

:denied
echo error: couldn't write to "%AE%". Close Oni, or run install.bat as administrator ^(right-click, Run as administrator^).
:fail
echo Arklite was not installed.
:end
endlocal
if "%~1"=="" pause
exit /b

:restore_bink
if exist "%AE%\bink_orig.dll" exit /b
if not exist "%~1" exit /b
if %~z1 LSS 65536 exit /b
copy /y "%~1" "%AE%\bink_orig.dll" >nul && echo AE's realbink.dll ^(Bink^) had been replaced; put it back from "%~f1".
exit /b

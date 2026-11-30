@echo off
rem Removes Arklite from Oni's AE folder and puts AE's original realbink.dll back (Windows).
rem
rem   uninstall.bat [/purge] ["C:\path\to\Oni\AE"]
rem
rem Kept unless /purge: AE\Arklite.ini (settings), Arklite's logs (AE\logs) and a test build beside it
rem (AE\arklite-test, which can't run without Arklite's loader). Always kept: custom levels in
rem AE\GameDataFolder\CustomLevels (an empty folder is removed), recordings (*.akr), persist.dat
rem and persist.dat.before-arklite (the save file as it was before the first install). Removed with Arklite:
rem AE\Oni-4GB.exe (install.bat's copy of Oni.exe) and the desktop shortcut to it, "Oni Arklite".
setlocal EnableExtensions
set "HERE=%~dp0"
set "PURGE="
if /i "%~1"=="/purge" ( set "PURGE=1" & shift )

set "AE=%~1"
rem The nearest folder wins, as in install.bat: AE under this one, this one, AE next to it, then up.
for %%D in ("%HERE%AE" "%HERE%." "%HERE%..\AE" "%HERE%.." "%HERE%..\.." "%ProgramFiles(x86)%\Oni\AE" "%ProgramFiles%\Oni\AE") do (
	if not defined AE if exist "%%~D\Oni.exe" if exist "%%~D\Arklite.dll" set "AE=%%~fD"
)
if not defined AE set /p "AE=Oni's AE folder (for example C:\Program Files (x86)\Oni\AE): "
if not defined AE goto fail
if "%AE:~-1%"=="\" set "AE=%AE:~0,-1%"
if not exist "%AE%\Oni.exe" ( echo error: "%AE%" has no Oni.exe; give the AE folder ^(Oni\AE^) & goto fail )

rem Original Bink back first: without a realbink.dll, Daodan (and Oni with it) won't start.
rem Arklite's loader is 3.5 KB, Bink about 280 KB.
if not exist "%AE%\realbink.dll" goto bink_restore
for %%F in ("%AE%\realbink.dll") do if %%~zF GEQ 65536 goto bink_is_original
:bink_restore
rem No bink_orig.dll: AE keeps Bink in its Daodan package, and Oni\binkw32.dll is the same file.
if not exist "%AE%\bink_orig.dll" for /d %%B in ("%AE%\AEInstaller\packages\*Daodan*") do call :restore_bink "%%~fB\plain\win_only\realbink.dll"
if not exist "%AE%\bink_orig.dll" call :restore_bink "%AE%\..\binkw32.dll"
if not exist "%AE%\bink_orig.dll" ( echo error: AE\bink_orig.dll ^(the original realbink.dll^) is missing; run the AE Installer to restore it & goto fail )
move /y "%AE%\bink_orig.dll" "%AE%\realbink.dll" >nul || goto denied
goto bink_done
:bink_is_original
rem realbink.dll is already the original (the AE Installer put it back).
if exist "%AE%\bink_orig.dll" del /f "%AE%\bink_orig.dll"
:bink_done

if exist "%AE%\Arklite.dll" del /f "%AE%\Arklite.dll" || goto denied
if exist "%AE%\Oni-4GB.exe" del /f "%AE%\Oni-4GB.exe" || goto denied
powershell -NoProfile -ExecutionPolicy Bypass -Command "$l = [Environment]::GetFolderPath('Desktop') + '\Oni Arklite.lnk'; if ((Test-Path $l) -and (New-Object -ComObject WScript.Shell).CreateShortcut($l).TargetPath -like '*\Oni-4GB.exe') { Remove-Item $l }" >nul 2>nul
rem The dedicated server's scripts (only Arklite's own), and the console files a server writes.
for %%S in (server.bat server.sh) do if exist "%AE%\%%S" findstr /c:"Arklite dedicated server" "%AE%\%%S" >nul && del /f "%AE%\%%S"
del /f "%AE%\Arklite-console.sh" "%AE%\Arklite-console.key" 2>nul
rmdir "%AE%\GameDataFolder\CustomLevels" 2>nul
if defined PURGE del /f "%AE%\Arklite.ini" "%AE%\Arklite.log" 2>nul
if defined PURGE del /f /q "%AE%\logs\Arklite*" 2>nul
if defined PURGE rmdir "%AE%\logs" 2>nul
if defined PURGE if exist "%AE%\arklite-test" rmdir /s /q "%AE%\arklite-test"
echo Arklite removed from "%AE%".
if not defined PURGE echo Kept AE\Arklite.ini and the logs in AE\logs (/purge removes them, and a test build in AE\arklite-test).
goto end

:denied
echo error: couldn't change "%AE%". Close Oni, or run uninstall.bat as administrator.
:fail
echo Nothing was removed.
:end
endlocal
if "%~1"=="" pause
exit /b

:restore_bink
if exist "%AE%\bink_orig.dll" exit /b
if not exist "%~1" exit /b
if %~z1 LSS 65536 exit /b
copy /y "%~1" "%AE%\bink_orig.dll" >nul && echo AE\bink_orig.dll was missing; put Bink back from "%~f1".
exit /b

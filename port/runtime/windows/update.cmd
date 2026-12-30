@echo off
rem Fetches the newest Windows build of this game and puts it in the place of the one in
rem this folder. It runs only when you start it, and it asks before it fetches a build.
rem Without a question it reads GitHub's list, and undoes an update stopped in the middle.
rem The game never starts this file and never looks for a newer build itself.
rem
rem Four programs that Windows 10 (from version 1803 on) and 11 bring do the work: curl
rem fetches, findstr reads the list of builds, certutil works out the SHA-256, tar unpacks.
rem
rem All that this file makes lies in the folder halo2-port-update beside the game. The old
rem files wait there while the new ones come in, and go back when something fails. Only
rem files that are in the new ZIP file are replaced: your saves, your settings, your map
rem packs and all else in this folder stay as they are.
setlocal DisableDelayedExpansion
if defined RECOMPLAUNCHER (
    echo RecompLauncher installed this game and does its updates. This file changed nothing.
    exit /b 0
)
pushd "%~dp0"
setlocal EnableDelayedExpansion
rem Windows's own programs are meant, never one of the same name in this folder
set "PATH=%SystemRoot%\System32"
set "NoDefaultCurrentDirectoryInExePath=1"
set "PAGE=https://github.com/kirklandsig/halo2-decompiled/releases"
set "LIST=https://api.github.com/repos/kirklandsig/halo2-decompiled/releases?per_page=100"
set "WORK=halo2-port-update"
set "RESULT=Nothing was changed."

rem A step that ends with 1 is the last: it has said why, or the answer was not yes
call :look_at_folder || goto :not_updated
call :find_newest || goto :not_updated
call :ask || goto :not_updated
call :fetch || goto :not_updated
call :unpack || goto :not_updated
call :replace_files || goto :not_updated
rem Windows reads this file line by line while it runs. So its own turn comes last, in a
rem block, which has been read whole by then
(
    if exist %WORK%\new\update.cmd move /y %WORK%\new\update.cmd update.cmd >nul
    rd /s /q %WORK%
    echo Done: this folder has !NEWEST! now. Start the game as before.
    popd
    pause
    exit /b 0
)

:not_updated
if exist %WORK%\old\halo2-port.exe (
    echo Not all old files could be put back. Start update.cmd again: it goes on with that.
) else (
    if exist %WORK%\ rd /s /q %WORK% 2>nul
    echo !RESULT!
)
popd
pause
exit /b 1


:look_at_folder
rem Undoes a stopped update, and looks for the game and Windows's four programs.
rem halo2-port.exe leaves first and comes last, so nobody starts a mixture: where only the
rem old one is found, one was stopped in the middle
if not exist halo2-port.exe if exist %WORK%\old\halo2-port.exe (
    echo An update was stopped before its end. The build from before is put back first.
    call :put_back || exit /b 1
    set "RESULT=The build from before is back. Nothing else was changed."
)
if exist %WORK%\ rd /s /q %WORK% 2>nul
if not exist halo2-port.exe (
    echo The game's program, halo2-port.exe, is not beside this file. Unpack the whole ZIP
    echo file into a folder first, and start update.cmd there.
    exit /b 1
)
for %%p in (curl findstr certutil tar) do if not exist "%SystemRoot%\System32\%%p.exe" (
    echo This Windows lacks %%p.exe, which Windows 10 has from version 1803 on. You can fetch
    echo the newest build by hand from %PAGE%
    exit /b 1
)
exit /b 0


:make_work_folder
mkdir %WORK% 2>nul && exit /b 0
echo This folder cannot be written to, or another update runs in it. Close the other one, or
echo move the game's folder to a place of your own, such as Documents.
exit /b 1


:find_newest
rem Sets NEWEST, LINK, SIZE and SUM for the newest build, and BUILD, the one in this folder.
rem In GitHub's list every value has a line of its own. The line target_commitish says which
rem source a build is made from, as version.txt does by ten digits. A line url begins each
rem file. FILE counts them, since size and SHA-256 may come before the link or after it. In
rem the link part 6 is the tag, part 7 the file's name
call :make_work_folder || exit /b 1
echo Looking for the newest build on %PAGE%
curl.exe --fail --silent --show-error --proto "=https" --connect-timeout 30 --max-time 120 ^
    --output %WORK%\releases.json "%LIST%" || goto :fetch_failed
set "SOURCE=not known"
if exist version.txt for /f "tokens=2 delims=: " %%s in ('findstr.exe /r /c:"^Source:" version.txt') do (
    if not "%%s"=="not" set "SOURCE=%%s"
)
set "BUILD="
set "NEWEST="
set "FILE=0"
rem (a point stands for a quotation mark in what findstr looks for)
for /f "delims=" %%l in ('findstr.exe /r /c:"^ *.target_commitish.: " /c:"^ *.url.: .*/releases/assets/" ^
        /c:"^ *.size.: " /c:"^ *.digest.: " /c:"^ *.browser_download_url.: .*/port-test-windows-.*\.zip" ^
        %WORK%\releases.json') do (
    set "LINE=%%l"
    set LINE=!LINE:"=!
    for /f "tokens=1-3 delims=:, " %%a in ("!LINE!") do (
        if %%a==target_commitish set "COMMIT=%%b"
        if %%a==url set /a FILE+=1
        if %%a==size set "SIZE_!FILE!=%%b"
        if %%a==digest set "SUM_!FILE!=%%c"
        if %%a==browser_download_url for /f "tokens=6,7 delims=/" %%t in ("%%c") do (
            if "!COMMIT:~0,10!"=="!SOURCE:~0,10!" if "%%t" gtr "!BUILD!" set "BUILD=%%t"
            if "%%t" gtr "!NEWEST!" (
                set "NEWEST=%%t"
                set "LINK=%PAGE%/download/%%t/%%u"
                set "NEWEST_FILE=!FILE!"
            )
        )
    )
)
rd /s /q %WORK%
set "SIZE=!SIZE_%NEWEST_FILE%!"
set "SUM=!SUM_%NEWEST_FILE%!"
if defined NEWEST if defined SIZE if defined SUM exit /b 0
echo GitHub's list has no Windows build that this file can read. Look at the page yourself:
echo %PAGE%
exit /b 1


:ask
echo.
if "!BUILD!"=="!NEWEST!" (
    echo You have the newest build, !NEWEST!.
    exit /b 1
)
if not defined BUILD set "BUILD=a build that is not on that page (its source: !SOURCE!)"
echo This folder has  !BUILD!
echo The newest is    !NEWEST!
echo What is new      %PAGE%/tag/!NEWEST!
echo.
if exist game\maps\ echo If RecompLauncher installed this folder, answer no: it does the updates itself.
echo The files that came in the ZIP file are replaced, with any notes you wrote into them.
echo Your saves, settings and map packs stay.
set /a "MEGABYTES=(SIZE + 999999) / 1000000"
set "ANSWER="
set /p "ANSWER=Type yes to fetch the newest (!MEGABYTES! MB). Anything else changes nothing: "
echo.
if /i "!ANSWER!"=="yes" exit /b 0
exit /b 1


:fetch
call :game_is_closed || exit /b 1
call :make_work_folder || exit /b 1
rem (GitHub hands the page's files out from another server of its own: --location goes there)
curl.exe --fail --location --proto "=https" --connect-timeout 30 --speed-limit 1000 --speed-time 60 ^
    --progress-bar --output %WORK%\new.zip "!LINK!" || goto :fetch_failed
for %%z in (%WORK%\new.zip) do if not "%%~zz"=="!SIZE!" goto :wrong_file
for /f "delims=" %%l in ('certutil.exe -hashfile %WORK%\new.zip SHA256') do (
    set "LINE=%%l"
    if /i "!LINE: =!"=="!SUM!" exit /b 0
)
:wrong_file
echo The fetched file is not the one that GitHub's list describes: its size or its SHA-256
echo differs. It is deleted. Try again later.
exit /b 1


rem (23: curl cannot write its file)
:fetch_failed
if "!errorlevel!"=="23" (
    echo The file could not be written. The disk may be full.
) else (
    echo GitHub could not be reached or did not send the whole file. Try again later.
)
exit /b 1


:unpack
mkdir %WORK%\new
tar.exe -xf %WORK%\new.zip --strip-components 1 -C %WORK%\new
if errorlevel 1 (
    echo The ZIP file could not be unpacked. It may be damaged, or the disk may be full.
    exit /b 1
)
if not exist %WORK%\new\halo2-port.exe (
    echo The game's program, halo2-port.exe, is not among the unpacked files. A virus scanner
    echo may have taken it away: leave the scanner on, and look at 31 in by-hand.txt.
    exit /b 1
)
for /d %%d in (%WORK%\new\*) do (
    echo The newest build has folders in it, which this file cannot put in place. Unpack it by
    echo hand from %PAGE%/tag/!NEWEST!
    exit /b 1
)
exit /b 0


:game_is_closed
rem Looks whether the programs are closed: Windows opens none for writing while it runs.
rem (call ) writes nothing
for %%p in (halo2-port.exe check-pc.exe halo2-settings.exe) do if exist %%p (
    2>nul (>>%%p (call )) || (
        echo %%p still runs, or Windows does not let it be replaced. Close it and start
        echo update.cmd again.
        exit /b 1
    )
)
exit /b 0


:replace_files
rem Moves the old files into the folder old and the new ones in, or all back when one fails.
rem files.txt names all new files but update.cmd, halo2-port.exe last: a full disk cuts it
rem off. added.txt names those that this folder did not have
call :game_is_closed || exit /b 1
(for %%n in (%WORK%\new\*) do if not exist "%%~nxn" echo %%~nxn) > %WORK%\added.txt
(
    for %%n in (%WORK%\new\*) do if not "%%~nxn"=="halo2-port.exe" if not "%%~nxn"=="update.cmd" echo %%~nxn
    echo halo2-port.exe
) > %WORK%\files.txt
mkdir %WORK%\old
findstr.exe /r /c:"^halo2-port.exe" %WORK%\files.txt >nul && if exist %WORK%\old\ goto :exchange
echo The disk may be full.
exit /b 1

:exchange
call :move_file halo2-port.exe %WORK%\old || goto :not_replaced
for /f "delims=" %%f in (%WORK%\files.txt) do (
    if exist "%%f" (call :move_file "%%f" %WORK%\old || goto :not_replaced)
    call :move_file "%WORK%\new\%%f" . || goto :not_replaced
)
exit /b 0

:not_replaced
echo A file could not be replaced. Another program, such as a virus scanner, may hold it.
call :put_back
exit /b 1


:put_back
rem Moves the added files out and the old ones back, halo2-port.exe last: while it is in the
rem folder old, the next start goes on
for /f "delims=" %%f in (%WORK%\added.txt) do if exist "%%f" (call :move_file "%%f" %WORK%\new || exit /b 1)
for /f "delims=" %%f in (%WORK%\files.txt) do (
    if exist "%WORK%\old\%%f" (call :move_file "%WORK%\old\%%f" . || exit /b 1)
)
exit /b 0


:move_file
rem Moves a file into a folder, over one of the same name. A virus scanner may hold a new
rem file for a moment, so this tries for five seconds
for /l %%i in (1,1,5) do (
    move /y "%~1" "%~2" >nul 2>nul && exit /b 0
    timeout.exe /t 1 >nul 2>nul
)
exit /b 1

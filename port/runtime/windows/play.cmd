@echo off
rem Starts the game and keeps this text window open when it has ended. The program
rem beside this file, halo2-port.exe, does all of it and can be started by itself
rem just as well. Your copy of the game's files, the image of your disc or a folder,
rem can be dropped on either. In a Command Prompt here, quote paths with spaces.
rem     play.cmd "D:\Games\Halo 2.iso"
setlocal DisableDelayedExpansion
set "HERE=%~dp0"
set COPY=%1
rem for the program: that this file starts it, and the build this file is of
set "HALO2_PORT_START_FILE=port build: "
set "HALO2_PORT_DROPPED="
setlocal EnableDelayedExpansion
if not exist "!HERE!halo2-port.exe" goto noprogram
rem A folder dropped on this file comes without quotation marks when its name has no
rem space, and the command interpreter then reads the signs ^& ^^ %% , ; = in the name
rem itself. This script takes the text after its name in CMDCMDLINE and passes
rem it in HALO2_PORT_DROPPED. The program extracts the first name from that text.
set "LINE=!CMDCMDLINE!"
if defined LINE set "HALO2_PORT_DROPPED=!LINE:*%~nx0" =!"
if "!HALO2_PORT_DROPPED!"=="!LINE!" set "HALO2_PORT_DROPPED="
"!HERE!halo2-port.exe" !COPY!
set "STATUS=!errorlevel!"
rem 0 and 1 are the program's own: all is well, or it has said what is not. With any
rem other status it did not come so far
if "!STATUS!"=="0" goto done
if "!STATUS!"=="1" goto done
if "!STATUS!"=="2" goto otherbuild
set "WORDS=Windows did not start the game's program, or ended it at once"
if "!STATUS!"=="-1073741515" set "WORDS=A library of Windows that the game's program needs is missing"
if "!STATUS!"=="-1073741511" set "WORDS=This Windows is older than the game's program needs"
if "!STATUS!"=="-1073741502" set "WORDS=A library that the game's program needs could not start"
if "!STATUS!"=="-1073741790" goto heldback
if "!STATUS!"=="5" goto heldback
echo !WORDS! (status !STATUS!).
echo Double-click check-pc.exe in this folder: it looks for the cause and says what to do.
goto done
:heldback
echo Windows or a virus scanner did not let the game's program run (status !STATUS!).
echo Leave the scanner on. Look at 31 in by-hand.txt before you allow halo2-port.exe:
echo it says what to compare first, and where Windows lists what it held back.
goto done
:otherbuild
echo The game's program in this folder, halo2-port.exe, is not the one of this file's
echo build. An older one may have stayed here: a virus scanner may have taken the new one
echo away while the files were unpacked (31 in by-hand.txt says what to do then). Unpack
echo the ZIP file into a new folder, and see that halo2-port.exe is in it. Your profile
echo and saves stay where they are.
goto done
:noprogram
echo The game's program, halo2-port.exe, is not beside this file.
echo If you opened this file inside a ZIP file, unpack the whole ZIP file into a folder
echo first, and start the game there. If the program was here before, a virus scanner may
echo have taken it away: leave the scanner on, and look at 31 in by-hand.txt, which says
echo what to compare before you take the file back.
echo If update.cmd was stopped in the middle, start it again: it puts the program back.
set "STATUS=2"
:done
echo.
if not defined RECOMPLAUNCHER pause
rem Exit the command interpreter so it cannot run the text after ^& in a
rem dropped folder's name as another command when this file finishes.
if defined HALO2_PORT_DROPPED exit !STATUS!
exit /b !STATUS!

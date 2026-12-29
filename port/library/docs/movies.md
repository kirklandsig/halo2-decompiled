# Movies

How the port plays the game's films, for work on `port/library/movie*`. To get the films to play on your PC, see [the
packages](../../link/docs/player_folder.md#what-the-folders-need) on Linux and [the two files](#the-windows-decoder) on
Windows.

`movie.c` answers the game's eleven film calls: it reads the film's file with a reader of its own
(`film_file.h`), has FFmpeg's libavcodec decode the pictures and the sound (`movie_decoder.h` loads it by name while the
game runs), writes each picture into the texture the game draws, and plays the sound through the game's sound device.
Nothing of FFmpeg is compiled in, and of its libraries only libavcodec and libavutil are used.

When the decoder is not installed, or a film's file is missing or is no film, opening it returns a null handle and one
line on standard error says why. The game then gives its memory back and says that no film plays: the film after the
start is passed over, the menu that was left alone starts its idle time again, and the script that asked for a film goes
on. Nothing else changes. The game's side: [playback setup and update](../../../src/rendering/movie_player.cpp), [the film after
the start](../../../src/main/main_requests.cpp), [the idle menu](../../../src/menus_and_screens/user_interface_attract_mode.cpp),
[loading](../../../src/maps/loading.cpp), [menu dispatch](../../../src/menus_and_screens/window_manager.cpp), [the script's
call](../../../src/scripts/hs_game_evaluators.cpp).

The numbers in this table are addresses in the console's program: behind a call its own, in the second column the
function of the game that makes it.

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Install memory callbacks | Lifecycle initialization at 0x155ea0 | Keep the allocation and release pointers for every film opened afterwards. Return 0. The caller ignores the return value and marks playback initialized. |
| Select movie audio (0x3e0450) | Playback setup at 0x156090, when its sound device is present | Keep the supplied opener and device. A film opened afterwards plays its sound on that device if both were given. Return void. |
| Open movie audio (0x3e3c90) | Address passed by setup at 0x156090 | Never called. That its address is given says that the game wants sound. In an app and on the Mac it is the address of a function in front of this one, so the player does not compare it. Called, it returns null. |
| Open movie (0x3e0af0) | Setup at 0x156090 passes a name and either 0 or 0x08002000 | Open the file, check its header and its list of pictures, load the decoder, take the film's memory from the game and make its sound stream, paused. Return the film's record, or null and one line on standard error. The flag value changes nothing. |
| Select track outputs (0x3e2630) | Setup at 0x156090 passes track zero, a bin array and a count of two or four | Give the sound stream those outputs, eight at most, each at full level. Return 1, or 0 for another track, a handle that is no open film, or a film without sound. The arrays belong to the caller. |
| Set track gains (0x3e2680) | The same setup passes the selected bins and a parallel gain array | Set the level of each named output: 0x8000 is full level and a smaller number is that share of it (0x5472, which the game gives the back pair, is 3.6 dB lower). Return 1 or 0 as above and leave the input arrays alone. |
| Frame wait (0x3e2330) | Update at 0x155f80 negates the result when polling and loops while it is nonzero when waiting | Return 0 when the next picture's time has come, and for a film that is over; otherwise return 1, after a sleep of a millisecond if more than 2 ms are left. The first call starts the film's clock and its sound. |
| First frame step (0x3e2870) | Frame preparation at 0x1568d0 | Decode the picture whose number the record holds. A film behind its clock goes on to the picture that is due, decoding each on the way, 30 further at most and never past the last but one. Return 1 when pictures were passed over, else 0. The caller ignores the result. |
| Second frame step (0x3e2e50) | The next call in frame preparation at 0x1568d0 | Move the record's number past the picture the first step ended on. After the last picture the number is 1 again. Return void. |
| Copy the frame (0x3e2830) | Frame preparation at 0x1568d0 passes locked pixels, pitch, height, offsets and flags | Write the picture decoded last as 32-bit pixels. Return 1 when a picture was written, 0 for another pixel format or when there is nothing to write. |
| Close (0x3e2ff0) | Playback cleanup at 0x156560, its release callback at 0x1566c0, and lifecycle cleanup at 0x155f10 | Stop the sound at once, release the stream, the decoders and the file, and give the film's memory back through the release callback. Null and a handle that is no open film are left alone: lifecycle cleanup passes whatever its handle holds. Return void. Each caller clears its own handle. |

All but the first are called in [movie_player.cpp](../../../src/rendering/movie_player.cpp), and close also in
[game_state_module_callbacks.cpp](../../../src/saves/game_state_module_callbacks.cpp). The first is in
[bink_initialization.cpp](../../../src/rendering/bink_initialization.cpp).

## The record

The handle that open returns is the address of the film's record. The record begins with seven numbers, and
the game reads all but the fifth: the width, the height, the count of pictures, the number of the picture the next first step decodes (the first is 1), the number of the
picture decoded last, and the rate as two numbers, `rate` pictures in `divisor` seconds. It ends a film one pass after
the number has reached the count. In that pass the last picture is decoded and shown, the second step puts the number
back to 1 and from then on the wait answers 0 at once, so the game closes the film without a pause. The film's start is
read again only if the game asks for one more picture.

## The clock

Picture N is due N - 1 pictures' time after the first wait. The time is that of the sound a player hears: the count of
sound frames the device has finished, with the host's clock running on between two packets, never behind them and never
more than one packet and 10 ms ahead, less how far the host plays behind the device (`sound_output_behind`,
`port/sound/output.h`: what waits in the output's queue and in the host itself, about 100 ms). A film's sound starts at
once and its second picture that much later, so both are heard and seen together. When the delay grows while a film
plays, as when a wireless headset takes over from the speakers, the pictures wait until the sound is there, and when it
shrinks they pass over to it. A build without that call, and a run whose sound goes to a file or nowhere, takes nothing
off. A PC that slept in the middle, or a program that was held for more than two seconds, goes on with the picture it
had, as the sound does. A device that plays slowly holds the pictures back; a machine too slow to decode passes pictures
over and the sound plays on at its own rate. With sound off, no device or no sound track, the film uses the host's clock
alone. It also switches to that clock if the device finishes no packet for a second (one line says so).

## The sound

A thread of the player's decodes the film's first sound track into packets of 512 frames, 16 bits, at the track's own
rate and channel count, and hands them to one stream that the game's sound device makes for the film, 128 packets ahead
at most. The stream is made paused and starts with the clock. It plays to the two front outputs at full level until the
game names its own outputs and levels, which it does once as it opens a film: the front pair at full level, and the back
pair too, 3.6 dB lower, when its sound is set up for surround. A change while the film plays is taken as well. The game
applies its volume settings to each of its own voices and gives a film none of them, so a film plays at its file's
level, as the game's own code has it; what the game sets for the device as a whole acts on a film as on any other sound.
A packet the decoder refuses is played as silence of its length; one that says it lasts more than two seconds is
damaged, and counts as long as the one before it. A film's further tracks, if it had any, are not played.

## The picture

The low four bits of the copy's flags name the pixel format. The game asks for format 3, 32 bits a pixel, and the port
writes no other: blue, green, red and a fourth byte of 255. A row of the film goes to each `pitch` bytes from the
address given (a negative pitch counts upwards), with the film's corner at the column and row asked for, and nothing is
written outside the surface's rows or past a row's end. Films older than the newest revision of the format keep
brightness between 16 and 235, which is widened to the whole range; the newest revision already uses all of it. The
colour's two parts are stored at half size and each value is used for four pixels. Before a film's first picture the
copy writes black, and a film that ended early keeps its last picture.

## The memory

What the player keeps for a film comes from the game's allocation callback in two blocks, the record with the file's
list of pictures and the rooms for one frame of the file, one sound packet and the sound packets ahead. Each is asked 16
bytes larger and aligned by the player, since the game promises no alignment, and goes back through the release callback
at close. For the longest of the game's films that is 510,256 bytes. A refusal ends the open with one line. Without
callbacks the host's memory is used. The decoder library takes its own memory from the host (about 20 MB with a system's
full library, 7 MB with the small one built below): it offers no way to give it another source for one film.

## The file

The reader checks every number of the header and of the list of pictures against the file's length before anything is
decoded: the signature and revision, the count of pictures, the size, the rate, the count of tracks, and that each
picture's place lies after the one before. A file whose end is missing is played as far as it is whole, and one line
says so when it ends; a picture or a sound packet whose own sizes do not fit its frame ends the film there. Either way
the game sees the film reach its last picture and goes on. The file is opened through the port's file layer, so the
game's own name for it works, and is read in place.

**A disk that goes away**, such as a stick that is pulled out. The film goes by the runtime's
[rules for the player's own files](../../runtime/docs/files.md#when-a-drive-fails): it waits while the disk of the
game's copies is away with its own, as on a stick that holds everything. Its picture and its sound stand still
meanwhile. The game goes on drawing the same picture, so the window answers and a button can end the film. Once the disk
is back the film is opened again by its name and goes on with the next picture and the next sound. If only the film's
own disk is away, or a part of the file cannot be read, the film ends early. So it does when another disk comes back that
has another file by its name. A film that opens while the disk is away waits before its first picture.

The sound's thread reads about a second and a half ahead, so it is often the first to find the disk gone. It then
leaves the search to the game's thread, which stops both (`film_look_for_disk`).

## The decoder's files

The player looks once per run.

| System | Files | Where |
| --- | --- | --- |
| Android | `libavcodec.so` and `libavutil.so` | by name in the app's library namespace |
| Linux | `libavcodec.so.N` and `libavutil.so.M` | the program's own folder, by full path; then the system loader's own search for the first name |
| Windows | `avcodec-N.dll` and `avutil-M.dll` | the program's own folder, by full path; then the Windows system folder, by full path |
| Mac | the Linux names, turned into the Mac's (`port/macos/host/compat.c`) | the application's own, or Homebrew's |

N and M are tried as the pairs 63 and 61, 62 and 60, 61 and 59, 60 and 58, 59 and 57, 58 and 56, the newest first.
The Linux names end with one more pair, `libavcodec.so.58.134` and `libavutil.so.56.70`, for openSUSE Leap 15.6. By
full path the second file is loaded first, so the first finds it loaded and searches for nothing. A pair counts only if
it has every call the player uses and the three decoders the films need (the picture's and both of the sound's); a
system's reduced library without them is passed over and the line on standard error names the package to install. Only
the fields at the start of the library's records are declared, in the player's own words, as `port/sound` does for the
music's decoder.

## The Windows decoder

Windows has no decoder for these films, so the two files have to come with the program. `sh
port/library/film_decoder_build.sh windows SOURCE.tar.xz WORK OUT` builds them from FFmpeg's release archive: everything
switched off, then the three decoders switched on, no program, no network, no reader of files, shared libraries only,
and no GPL or nonfree switch (the script stops unless the source's own configure step reports "LGPL version 2.1 or
later"). It makes `avcodec-62.dll` and `avutil-60.dll` from FFmpeg 8.1, checks that they ask for nothing but each other
and Windows' own files, and puts the licence text and a note of the source and the configure line beside them, which
have to travel with the two files. It needs `gcc-mingw-w64-i686` (with `binutils-mingw-w64-i686` and
`mingw-w64-i686-dev`, which that package brings), `make`, `tar` and `xz-utils`; `nasm` is optional and only adds the
hand-written assembly. The same script with `linux` in the place of `windows` builds the same two libraries for 32-bit
Linux with `gcc -m32` (`gcc-multilib`), for a system that has no decoder. `port/window/demo.py --windows-folder DIR
--film-decoder OUT` puts the four files of OUT beside the Windows program. The Linux pair, built without nasm, gives the
same pictures and sound as Ubuntu's libavcodec 60, byte for byte and at the same speed.

## The Android decoder

The [Android build](../../android/docs/building.md#music-and-films) uses the same recipe with the NDK and adds WMA v2
for music. The library's records, pointers and allocations stay native, including the planes of a decoded picture.
Addresses in records shared with the game take four bytes.

## The buttons

The game ends a film at any of ten buttons that is down at one of its reads, whoever pressed it and however soon after
the start. A press that was over before the film opened, or while a film hid a map being copied, is not among them: the
console's game read no gamepad then, and the port's runtime, which keeps a quick press for the next read, forgets those
as the player tells it that a film begins (`port_gamepad_film`). A button that is still held then ends the film, as it
does on the console.

## Lines on standard error

Each begins with `film:` and is written once for a film in a run, but for the last one, which comes each time, twenty
times at most.

| Line | When |
| --- | --- |
| `the game's films are skipped:` and what to install or put back | the decoder's files are not found, or have no decoder for the films |
| the film's name and `the file is not there`, `cannot be opened`, `is not a film of a kind the port plays`, `is damaged` or `is cut off before its first picture` | the open fails on the file |
| `with no film to show, each start has the game's loading screen for some seconds` and the rest | once, where the start's film is not there or the decoder is missing: the game copies its menu's map at each start, and the film would hide that |
| `the game has no memory for it`, `the decoder does not take it`, `too many films are open` | the open fails later (four films can be open at once; the game opens one) |
| `the decoder does not take its sound`, `the sound device does not take its sound`, `its sound has no thread to come from`, each with `the film is silent` | the film plays without sound, by the host's clock |
| `the sound device takes none of its sound: the film goes on by the clock` | no packet was finished for a second |
| `the file is cut off: the film ends early`, `the file is damaged: the film ends early` | the file ends before its last picture, or a picture could not be decoded |
| `the file can no longer be read: the film ends early` | its disk is away and is not waited for, or fails |
| `the game has no sound device for it: the film is silent` | the film has a sound track, and the game gave no device or opener, or the program was linked without the device's stream calls |
| the film's name and `the game closed it at picture N of M, S s after it opened it; buttons down:` and which, each with how far | the game ended the film before its last picture: at a button, or to go on to something else |

## Lines in the app's report

The report of the [Android app](../../android/docs/playing.md#share-a-report) has one line for each film of the run. It
stays however long the game goes on (`film_report.h`), and it is written again each time the film opens or closes:

    film: intro_60.bik: 640 by 480, 556 pictures in 18.6 s, sound at 44100 Hz in 2 channels; closed at picture 556 after 18.6 s, 18.6 s of its sound played, buttons down: none

- **First the file:** the picture's size, the count and the length, and the sound track.
- **Then what went wrong, if anything did.** These are the reasons in the table above and one more,
  `the game's sound goes nowhere: the film is silent`, for a run with the sound switched off.
- **Then how far it came:** `it plays` while it is open, also when the run ended there. Once the game has closed it, the
  number its picture counter had then, the seconds it was open and those of its sound that the device played. A film that
  went to its end has the count of all its pictures, and so does one that a fault in the file ended early: what went
  wrong stands before it. `(opened 3 times)` comes behind it for a film that the menu showed again. Without this part the
  film did not open.

The disc's three films are 640 by 480. The game draws a film at its own size in the middle of the picture. An image of
the disc that somebody made smaller can have a short black film in the place of the menu's: after 75 seconds a black
square stands in the menu for a moment. The line then shows a small size and few seconds, and the port is right.

## Not done

- The decoder's files for Windows are not in the repository: a folder for a Windows PC has them only when it is made
  with `--film-decoder`.
- The tests judge pictures and sound by program, on Linux and under Wine. None is a person who looks and listens.
- How much sound the host still has to play is taken as the host says it. Nobody has measured the delay at real
  speakers, and what a television or a wireless speaker adds without telling the PC is not taken off.
- The rest of the game's sound is heard about 100 ms after the picture it belongs to. Only the films make up for that
  ([the sound's queue](../../sound/docs/output.md)).

## The tests

The film tests write their own films: small ones of a few pictures in known colours with known tones, in the oldest and
the newest revision of the format, whole, cut off at many places and damaged in their header, their list of pictures, a
picture and a sound packet. A made-up sound device and made-up game memory stand in for the game's. The tests check the
pictures' colours and place, the order and the rate, the sound's tones, levels and outputs, that the pictures follow a
slow, a fast and a stalled device and the sound as it is heard, also when the host's delay changes in the middle, that a
film whose disk goes away stands still and then goes on in order to its last picture with the sound of an undisturbed
play, that a film can be closed at any picture including the first and the last, that fifty openings leave no file,
thread or memory behind, and that a refused allocation and a missing decoder end the open with one line.
`PORT_TEST_FILM_NO_LIBRARY=1` makes a stand-in for the system's loader, which the test puts in front of it, refuse the
decoder's files, and the stand-in also notes each name asked for, which shows the order of the search. When
`HALO2_PORT_DRIVE_D` names a copy of the game that has its films, each is also decoded to its end and its picture count,
length and sound length are compared with the file's own header; the films are read in place and nothing of them is
kept.

The game as an app has it plays a film too, in the emulator for 64-bit ARM. `family_test.py --app` of
[`not_x86`](../../compat/not_x86/README.md) loads the library for Linux, and
[`port/android/test.py`](../../android/README.md#checks-without-a-phone) runs a program with Android's C library that has
the game inside. In both the game's own code opens the film, `film_test_decoder.c` stands in for the decoder, and its two
tones have to be in the wave file.

The film tests keep their own time (`movie_clock_test.c`). The linker puts four calls in the place of the host's, the
look at the clock, the sleep, and the start and the end of a thread, and leaves the player's object as the port links
it. One of the player's two threads runs at a time, and the time goes on only when both sleep, to the moment the first
of them wakes. So a film's pictures come at the same times to the microsecond on an idle machine and on a busy one, and
each limit in `movie_test.py` is a step of the player's own: a packet of sound, 11.6 ms; the 10 ms the clock may run
past it; a wait's last 2 ms. Two runs of one film must give the same times. One film at its own rate, the films closed
at each of their pictures and the fifty openings run on the machine's own clock and threads instead, and are held to
what no load can change: the order, the counts, and that no picture comes before its time or its sound.

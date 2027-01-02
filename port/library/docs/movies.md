# Movies

How the port plays the game's films, for work on `port/library/movie*`. To get the films to play on your PC, see [the
packages](../../link/docs/player_folder.md#what-the-folders-need) on Linux and [the two files](#the-windows-decoder) on
Windows.

`movie.c` answers the game's eleven film calls: it reads the film's file with a reader of its own
(`film_file.h`), has FFmpeg's libavcodec decode the pictures and the sound (`movie_decoder.h` loads it by name while the
game runs), writes each picture into the texture the game draws, and plays the sound through the game's sound device.
Nothing of FFmpeg is compiled in, and of its libraries only libavcodec and libavutil are used.

When the decoder is not installed, or a film's file is missing or is no film, opening it returns a null handle.
[Standard error](#lines-on-standard-error) says why. The game then gives its memory back and says that no film plays: the film after the
start is passed over, the menu that was left alone starts its idle time again, and the script that asked for a film goes
on. Without the opening film the player sees the loading screen and then a dark picture. The game's side: [playback setup and update](../../../src/rendering/movie_player.cpp), [the film after
the start](../../../src/main/main_requests.cpp), [the idle menu](../../../src/menus_and_screens/user_interface_attract_mode.cpp),
[loading](../../../src/maps/loading.cpp), [menu dispatch](../../../src/menus_and_screens/window_manager.cpp), [the script's
call](../../../src/scripts/hs_game_evaluators.cpp).

The addresses shown in the first column are those of the library calls in the console's program. The second gives the address
of the game's caller.

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Install memory callbacks | Lifecycle initialization at 0x155ea0 | Keep the allocation and release pointers for every film opened afterwards. Return 0. The caller ignores the return value and marks playback initialized. |
| Select movie audio (0x3e0450) | Playback setup at 0x156090, when its sound device is present | Keep the supplied opener and device. A film opened afterwards can use that device if both were given and sound is on. Return void. |
| Open movie audio (0x3e3c90) | Address passed by setup at 0x156090 | Never called. That its address is given says that the game wants sound. In an app and on the Mac it is the address of a function in front of this one, so the player does not compare it. Called, it returns null. |
| Open movie (0x3e0af0) | Setup at 0x156090 passes a name and either 0 or 0x08002000 | Check the file header, load the library, allocate the record and check the picture list. Open the picture decoder, try to make a sound stream and allocate the buffers. Pause the stream before starting its thread. Return the film's record, or null on failure. The flag value changes nothing. |
| Select track outputs (0x3e2630) | Setup at 0x156090 passes track zero, a bin array and a count of two or four | Give the sound stream those outputs, eight at most, each at full level. Return 1, or 0 for another track, an invalid handle, a missing input array or no stream. The arrays belong to the caller. |
| Set track gains (0x3e2680) | The same setup passes the selected bins and a parallel gain array | Set each named output already in use to the [film volume](#the-sound) the game gives it. Return 1 or 0 as above and leave the input arrays alone. |
| Frame wait (0x3e2330) | Update at 0x155f80 negates the result when polling and loops while it is nonzero when waiting | The first wait normally starts the clock and sound. Return 1 while waiting for a picture or the last sound. Sleep 1 ms if more than 2 ms remain, sound holds the picture clock still, or only sound is pending. Return 0 when ready, finished, waiting for disk or given an invalid handle. |
| First frame step (0x3e2870) | Frame preparation at 0x1568d0 | Decode the picture whose number the record holds. A film behind its clock goes on to the picture that is due, decoding each on the way, 30 further at most and never past the last but one. Return 1 on a successful decode that passed over pictures, else 0. The caller ignores the result. |
| Second frame step (0x3e2e50) | The next call in frame preparation at 0x1568d0 | Advance past the decoded picture. Hold the number while waiting for it on disk and set it to the last picture on error. After the last picture the number is 1 again. Return void. |
| Copy the frame (0x3e2830) | Frame preparation at 0x1568d0 passes locked pixels, pitch, height, offsets and flags | Copy the last decoded picture as 32-bit pixels. Return 1 for a decoded picture even if fully clipped. Return 0 for no picture, an invalid handle, a null destination or another format. |
| Close (0x3e2ff0) | Playback cleanup at 0x156560, its release callback at 0x1566c0, and lifecycle cleanup at 0x155f10 | Stop the sound at once, release the stream, the decoders and the file, and give the film's memory back through the release callback. Null and a handle that is no open film are left alone: lifecycle cleanup passes whatever its handle holds. Return void. Each caller clears its own handle. |

[movie_player.cpp](../../../src/rendering/movie_player.cpp) calls all but the first and the sound opener.
It passes the opener's address to the library. Close is also called in
[game_state_module_callbacks.cpp](../../../src/saves/game_state_module_callbacks.cpp). The first is in
[bink_initialization.cpp](../../../src/rendering/bink_initialization.cpp).

## The record

The handle that open returns is the address of the film's record. Its first seven numbers are the width, the height,
the picture count, the next picture to decode (starting at 1), the last picture decoded, `rate` and `divisor`.
The game reads all but the fifth. The film plays `rate` pictures in `divisor` seconds.

Unless `k_movie_flag_keep_open` is set, the game schedules a close on the next poll when it sees the last picture's number. If the film's disk goes away
just then, the last picture is missing.

After the last picture the second frame step puts the number back to 1.
The clock keeps running through that picture. Only a request to decode another picture rewinds the film
and starts its sound track over. Closing the film directly, as on a skip, stops the sound at once.

## The clock

Picture N is due `(N - 1) * divisor / rate` seconds into the film. The first wait starts the clock and the sound. Without a wait, decoding the second picture starts both.
After the last picture the wait runs to `frames * divisor / rate`. At 30 pictures a second, picture 90
appears at about 2.967 seconds and its sound plays until the film ends at 3 seconds.
The player counts the sound frames the device has finished. Between packets the host's clock fills in the time,
never behind the finished sound and up to one packet and 10 ms ahead while sound is still coming.
If the queue runs dry while the sound thread is still reading, the picture clock stops at the sound already
played. This gives even a short final packet time to arrive. The player lets the device finish packets that fit
in the film and cuts off any longer track at close or replay.

To find how much of that sound the player has heard, the film clock subtracts the time still queued at the output
and in the host, about 100 ms (`sound_output_behind` in `port/sound/output.h`). The first picture stays up for
one picture's time plus that delay. When the delay grows while a film
plays, as when a wireless headset takes over from the speakers, the pictures wait until the sound is there, and when it
shrinks they pass over to it. A build without that call, and a run whose sound goes to a file or nowhere, takes nothing
off. A PC that slept in the middle, or a program that was held for more than two seconds, goes on with the picture it
had, as the sound does. A device that plays slowly holds the pictures back; a machine too slow to decode passes pictures
over and the sound plays on at its own rate. With sound off, no device or no sound track, the film uses the host's clock
alone. It also switches to that clock after more than a second without a packet finishing, counting up to
50 ms per poll, whether the delay is in reading the sound or playing it. The player keeps asking the device.
When sound resumes after a gap longer than a packet, the clock takes its time from the first packet to finish.
A picture already ahead stays up until the sound catches up.

## The sound

A thread of the player's decodes the film's first sound track into packets of 512 frames, 16 bits, at the track's own
rate and channel count, and hands them to one stream that the game's sound device makes for the film, 128 packets ahead
at most. The stream starts paused and plays to the front pair at full level when the clock starts, unless the game
selects other outputs or levels. The game can change either during playback.

When the app pauses, the sound thread waits for resume or shutdown between packets and slots.
It does the same if the pause comes while it waits for a free slot or for the disk.

On a skip, close pauses a running stream with sound still to come before waiting for the sound thread. The thread checks for a stop before
reading each packet length and again before reading the packet itself. Once the thread has finished, close
discards the queue and releases the stream. Only the last open film to close turns off film input.

The console's film volume for a positive value `v` is `33.3 * log10(v / 32767)` dB. The player rounds to the
nearest hundredth of a decibel, with a ceiling of 0 dB and a floor of −100 dB. A volume of zero means silence.
The game gives the front pair `0x8000` (full level). In surround it gives the rear pair `0x5472` (−6.01 dB).
The game's voice volume settings do not apply to films. Settings for the whole device still do.

A packet the decoder refuses is played as silence of its length; one that says it lasts more than two seconds is
damaged, and counts as long as the one before it. A film's further tracks, if it had any, are not played.

## The picture

The low four bits of the copy's flags name the pixel format. The game asks for format 3, 32 bits a pixel, and the port
writes no other: blue, green, red and a fourth byte of 255. A row of the film goes to each `pitch` bytes from the
address given (a negative pitch counts upwards), with the film's corner at the column and row asked for, and nothing is
written outside the surface's rows or past a row's end. Films older than the newest revision of the format keep
brightness between 16 and 235, which is widened to the whole range; the newest revision already uses all of it. The
color's two parts are stored at half size and each value is used for four pixels. With no picture the first copy writes black.
Further copies leave the destination alone until a picture is ready.

## The memory

The player asks the game's allocation callback for two blocks. The first holds the record and the list of pictures.
The second holds two buffers, each large enough for the file's largest complete frame, and the queue of sound
packets if the film has sound. The picture and sound threads each have a buffer.

The player asks for 16 extra bytes per block to align it, since the game promises no alignment. At close it gives
both blocks back through the release callback. For the longest of the game's films that is 510,256 bytes. If either
allocation fails, the film does not open. Without callbacks the player uses the host's memory. The decoder library
takes its own memory from the host (about 20 MB with a system's full library, 7 MB with the small one built below):
it offers no way to give it another source for one film.

## The file

Before decoding, the reader checks the signature, revision, picture count, dimensions, rate and track count.
The whole list of pictures must fit in the file. Its offsets must increase, and at least the first picture must
fit. A file whose end is missing is played as far as it is whole, and one line
says so when it ends; a picture or a sound packet whose own sizes do not fit its frame ends the film there. Either way
the game sees the film reach its last picture and goes on. The file is opened through the port's file layer, so the
game's own name for it works, and is read in place.

**A disk that goes away**, such as a stick that is pulled out. The film goes by the runtime's
[rules for the player's own files](../../runtime/docs/files.md#when-a-drive-fails): it waits while the disk of the
game's working copies is away too, as on a stick that holds everything. Picture and sound stand still.
The game keeps drawing the same picture, so the window answers and [the usual skip buttons](#the-buttons) still work.
Once the disk is back the player reopens the file by name and uses the original list of pictures to resume.
It does not check that the file is the same. If only the film's disk is away, or the next frame cannot be read
or decoded, the film ends early. If both drives are away at open, the open itself waits.

The sound's thread reads about a second and a half ahead, so it is often the first to find the disk gone. It then
leaves the search to the game's thread, which stops both (`film_look_for_disk`).

## The decoder's files

The player looks once per run.

| System | Files | Where |
| --- | --- | --- |
| Android | `libavcodec.so` | by name in the app's library namespace, with `libavutil.so` as a dependency |
| Linux | `libavcodec.so.N` and `libavutil.so.M` | the program's own folder, by full path; then the system loader's own search for the first name |
| Windows | `avcodec-N.dll` and `avutil-M.dll` | the program's own folder, by full path; then the Windows system folder, by full path |
| Mac | the Linux names, turned into the Mac's (`port/macos/host/compat.c`) | the application's own, or Homebrew's |

N and M are tried as the pairs 63 and 61, 62 and 60, 61 and 59, 60 and 58, 59 and 57, 58 and 56, the newest first.
The Linux names end with one more pair, `libavcodec.so.58.134` and `libavutil.so.56.70`, for openSUSE Leap 15.6. By
full path the second file is loaded first so the first can find it already loaded. A pair counts only if
it has every call the player uses and the three decoders the films need (the picture's and both of the sound's); a
reduced library without them is passed over. If none works, the player says so on standard error. Only
the fields at the start of the library's records are declared, in the player's own words, as `port/sound` does for the
music's decoder.

## The Windows decoder

The [Windows download](../../README.md#a-ready-build) includes the decoder. To build it yourself on Linux,
get FFmpeg's release archive from [ffmpeg.org](https://ffmpeg.org/) and check its signature.
Run from the repository's root. `SOURCE.tar.xz` is the archive, `WORK` must be new or empty and `OUT` gets the
four files to put beside the program.

`sh
port/library/film_decoder_build.sh windows SOURCE.tar.xz WORK OUT` builds them from FFmpeg's release archive: everything
switched off, then the three decoders switched on, no program, no network, no reader of files, shared libraries only,
and no GPL or nonfree switch (the script stops unless the source's own configure step reports "LGPL version 2.1 or
later"). It makes `avcodec-62.dll` and `avutil-60.dll` from FFmpeg 8.1, checks that they ask for nothing but each other
and Windows' own files, and puts the license text and a note of the source and the configure line beside them, which
have to travel with the two files. It needs `gcc-mingw-w64-i686` (with `binutils-mingw-w64-i686` and
`mingw-w64-i686-dev`, which that package brings), `make`, `tar` and `xz-utils`; `nasm` is optional and only adds the
hand-written assembly. The same script with `linux` in the place of `windows` builds the same two libraries for 32-bit
Linux with `gcc -m32` (`gcc-multilib`), for a system that has no decoder. The Linux pair, built without `nasm`, gives
the same pictures and sound as Ubuntu's libavcodec 60, byte for byte and at the same speed.

To include the four files in [a folder for a Windows player](../../link/docs/player_folder.md), run:

    python3 port/link/player_folder.py --windows DIR --film-decoder OUT

Look for the two DLLs, `film-decoder-licence.txt` and `film-decoder.txt` in `DIR` and `DIR.zip`.

## The Android decoder

The [Android build](../../android/docs/building.md#music-and-films) uses the same recipe with the NDK and adds WMA v2
for music. The library's records, pointers and allocations stay native, including the planes of a decoded picture.
Addresses in records shared with the game take four bytes.

## The buttons

Any player can skip the opening film once the loader allows it, and the idle menu's film from the start.
The credits cannot be skipped this way. See the [movie flags](../../../include/rendering/movie_player.h)
and `bink_playback_poll_frame_and_skip` in [movie_player.cpp](../../../src/rendering/movie_player.cpp).

The game checks A, B, X, Y, Black, White, both triggers, Start and Back. The runtime normally keeps a quick press
for the next read. It clears queued presses when the film opens (`port_gamepad_film`) and again after a gap of
more than a second between reads during the film (`port_input_forget_after_gap` in [input.c](../../runtime/input.c)).
A button still held at the next read counts.

## Lines on standard error

Each line begins with `film:`. The player reports each fault once per film name, up to 32 faults per run.
The missing decoder message covers all films together. The loading screen message comes at most once per run.
The last line in the table comes once per early close, up to 20 times per run.

| Line | When |
| --- | --- |
| `the game's films are skipped:` and what to install or put back | the decoder's files are not found, or have no decoder for the films |
| the film's name and `the file is not there`, `cannot be opened`, `is not a film of a kind the port plays`, `is damaged` or `is cut off before its first picture` | the open fails on the file |
| `with no film to show, each start has the game's loading screen for some seconds` and the rest | once, if a missing file or decoder is reported before any film opens: the game copies its menu's map at each start, and the film would hide that |
| `the game has no memory for it`, `the decoder does not take it`, `too many films are open` | the open fails later (four films can be open at once; the game opens one) |
| `the decoder does not take its sound`, `the sound device does not take its sound`, `its sound has no thread to come from`, each with `the film is silent` | the film plays without sound, by the host's clock |
| `the sound device takes none of its sound: the film goes on by the clock` | no pending packet finished for more than a second of [counted waits](#the-clock) |
| `the sound thread is late: the film goes on by the clock` | the same timeout with an empty queue while the thread is still working |
| `the file is cut off: the film ends early`, `the file is damaged: the film ends early` | the file ends before its last picture, or a picture could not be decoded |
| `the file can no longer be read: the film ends early` | its disk is away and is not waited for, or fails |
| `the game has no sound device for it: the film is silent` | the film has a sound track, and the game gave no device or opener, or the program was linked without the device's stream calls |
| the film's name and `the game closed it at picture N of M, S s after it opened it; buttons down:` and which, each with how far | the game closed the film before the counter wrapped, without a file error. N is the next picture to decode |

## Lines in the app's report

The report of the [Android app](../../android/docs/playing.md#share-a-report) keeps a line per film, updated on open and close.
A single line covers all films if the decoder is missing (`film_report.h`).

    film: intro_60.bik: 640 by 480, 556 pictures in 18.6 s, sound at 44100 Hz in 2 channels; closed at picture 556 after 18.6 s, 18.6 s of its sound played, buttons down: none

- **First the file:** the picture's size, the count and the length, and the sound track.
- **Then what went wrong, if anything did.** These are the reasons in the table above and one more,
  `the game's sound goes nowhere: the film is silent`, for a run with the sound switched off.
- **Then how far it came:** `it plays` while it is open, also when the run ended there. Once the game has closed it, the
  number its picture counter had then, the seconds it was open and those of its sound that the device played. The counter
  shows the full picture count both when the film finishes and when a file error cuts it short. In the latter case,
  the report gives the error before the playback details. If the menu showed the film more than once, the opening
  count follows those details, for example `(opened 3 times)`. A film with no playback details did not open.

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

A player should get the last picture and its sound, and then the game goes on. After a skip the film is quiet at once,
even if the next film is already open. A second after an interruption, picture and sound are as close together as in an
uninterrupted film. If a film cannot play, the log says why and the game goes on without it. Closing waits for one read
already in progress at most and returns the game's memory once.

A search tries these rules with every order of up to three steps: the next picture, a change of headphones, sleep for a
second or ten minutes, a late sound thread, a disk that goes away or comes back, another open, a skip and a second close.
After each order playback finishes with the disk and sound working again. Shorter orders come first, and states already
visited are left out, so the first example of a broken rule is a shortest one.

Run `python3 -B port/library/movie_test.py` on x86-64 Linux for this search. It builds the player with
the usual test clock and device and uses the app tests' decoder. It tries up to three steps after the first
picture. For each distinct combination of picture numbers, disk and sound progress, output delay, clock
and possible next steps, it extends just the first order. The test prints a shortest order for each failure.
Two exceptions are listed in `LEFT`. Both need a disk that disappears in the last tenth of a second of a film: the last
picture or the end of the sound is then missing.

Run `python3 port/small_tests.py movie_pause movie_queue` for the feeder and clock. These tests check that a paused
feeder waits without holding the film lock and that a picture held up by sound lets the game thread sleep even in
the last 2 ms before the picture is due.

Run `python3 port/library/test.py` from the repository's root ([the port's tests](../../docs/tests.md)).
`movie_test.py` writes small films of revisions `i` and `k` with known colors and tones. It also cuts films short
and damages headers, lists of pictures, pictures and sound packets. A made-up sound device and made-up game memory
stand in for the game's.

The tests check:

- the pictures' colors, position, order and rate, and the sound's tones, levels and outputs
- whether the last picture and its sound get their full time before close or replay
- whether pictures follow a slow, fast or stalled device, a stall on the last picture and a change in output delay
- whether a film resumes in order when its disk returns, with the same sound as an uninterrupted run
- closing at pictures 1, 23 and 46, and whether fifty more plays after the first leak files, threads or memory
- the messages when the game refuses memory or the decoder is missing

`PORT_TEST_FILM_NO_LIBRARY=1` makes a stand-in for the system's loader, which the test puts in front of it, refuse the
decoder's files, and the stand-in also notes each name asked for, which shows the order of the search. When
`HALO2_PORT_DRIVE_D` names a game folder containing `bink`, the test also plays each file in `bink` to its end.
It checks the picture count and dimensions against the header and the sound length against the packets and the
duration of the pictures. It reads the films in place and keeps nothing of them.

Two tests play a film in the 64-bit ARM emulator. `family_test.py --app` in
[`not_x86`](../../compat/not_x86/README.md) loads the game's Linux library. `port/android/test.py "$NDK"` runs
the game with Android's C library. Follow [Checks without a phone](../../android/README.md#checks-without-a-phone)
to build the libraries and run the tests in order. In both tests the game opens the film, `film_test_decoder.c`
stands in for the decoder and both tones must reach the wave file.

The film tests keep their own time (`movie_clock_test.c`). The linker replaces the calls to read
the clock, sleep, start and join a thread, and open and read disc files. It leaves the player's object as the port links
it. One thread runs at a time. When it sleeps, the clock advances to the next wake time. Each read of
`CLOCK_MONOTONIC` also advances the clock by 10 microseconds, so a loop that polls without sleeping can finish.
The picture times are repeatable on an idle machine and on a busy one, and
each limit in `movie_test.py` is a step of the player's own: a packet of sound, 11.6 ms; the 10 ms the clock may run
past it; a wait's last 2 ms. Two runs of one film must give the same times. The tests also use the host clock and
threads for playback at normal speed, the three close points, repeated openings and closing during a disk wait.
They check order, resource counts and whether any picture comes before its time or its sound.

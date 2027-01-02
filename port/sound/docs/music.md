# The game's music

## Music volume

The game sets the level by [sound class](../../../include/sound/sound_class_definitions.h).
The decoder never sees that class. For a trial in a fork, start in
[`sound_class_apply_ducking`](../../../src/sound/sound_playback.cpp). After it copies the class fade
into `gain`, subtract 3 from `gain.value` for `_sound_class_music` and `_sound_class_cinematic_music`.
That lowers both by 3 dB and keeps the fades. `sound_definition_get_gain` uses this level
both to test whether a sound can start and to play it. A very quiet sound may now fall below
the threshold. See [how scripts start and change tracks](../../../docs/notes/sound_tracks.md).

## Decoding the music

The menus and some levels use WMA v2 (format tag `0x161`). [music.c](../music.c) reads the
ASF container and hands blocks to the decoder.

- Android uses the [app's optional libavcodec](../../android/docs/building.md#music-and-films)
  through `music_linux.c`. The films use the same library.
- Linux: libavcodec, versions 58 to 63, with the `wmav2` decoder (`music_linux.c`).
  Use the 64-bit library for ARM64. The packages below are for 32-bit x86.
- Mac: `music_linux.c` uses libavcodec too. The app includes it. For a build
  without the library, install it with `brew install ffmpeg`.
- Windows: `wmadmod.dll` (`music_windows.c`). On an N edition, add the Media
  Feature Pack in Settings under Optional features, then restart the PC.

If output is active but the decoder fails to load, the log says
`sound: music: the game's music is silent` and gives the reason. If the decoder loads but refuses
a piece, look for `does not take the game's music`. The port plays silence for the header duration if it gives
at least one pair and less than six hours. Otherwise it estimates the time from the
byte rate, up to 65,536 pairs per block.

If the decoder refuses one block, the reader fills its estimated time with
silence and tries the next block. On Linux, Android and the Mac, libavcodec
can also accept a block and then fail before returning a frame. The reader
supplies the same silence in that case. When `receive_frame` needs more
input (`EAGAIN`), the reader goes on without inserting silence.

On Ubuntu, Mint and Debian, [enable 32-bit packages](../../README.md#on-linux) first.
Use `sudo apt install` with the package for your release. Restart the game and listen at the title screen.
If the rest of the sound is missing too, see [When something fails](../../docs/trouble.md#while-playing).

| System | Package |
| --- | --- |
| Ubuntu 22.04; 24.04 and Mint 22; 26.04 | `libavcodec58:i386`; `libavcodec60:i386`; `libavcodec62:i386` |
| Debian 11; 12; 13 | `libavcodec58:i386`; `libavcodec59:i386`; `libavcodec61:i386` |
| Fedora 44, 45 | `libavcodec-free.i686`, or `libavcodec-freeworld.i686` from RPM Fusion when the log then says it cannot play the music |
| openSUSE Tumbleweed; Leap 15.6 | `libavcodec62-32bit`; `libavcodec58_134-32bit` |
| Arch | `lib32-ffmpeg` from the AUR |

**Where a piece begins and ends.** One WMA frame is 2,048 pairs,
about 46 ms at 44,100 Hz. The console leaves out the first frame.
If every sample of that frame is zero, it leaves out the second frame too.
The game's pieces have that silent first frame. Keeping the second frame
would delay the music by 46 ms at each start, including each turn of a loop.

On Linux, Android and the Mac, [music_linux.c](../music_linux.c) asks
libavcodec for all frames with `+skip_manual`. It counts decoded pairs
across calls and checks both channels before rounding to 16 bits.
When a frame can span compressed blocks, the library holds the last frame
until another block comes. The port sends an empty block at the end to
get that frame. [On Windows](../music_windows.c) the port takes what
`wmadmod.dll` gives. How much that decoder skips is unknown.

**Where the game switches menu music off.** The list of system link games,
the lobby and the Xbox Live menu ask for silence. So does the campaign
loading screen once the copy is ready or nearly ready. The idle timer
also asks for silence before the film starts. [The menu](../../../src/menus_and_screens/main_menu_music.cpp)
normally waits more than six seconds between changes, so a brief visit can leave
the music playing.

**When the music stops for a moment.** The game can queue two packets of decoded
music. At 44,100 stereo frames a second, four bytes a frame, a full packet lasts
about 0.37 s in the main menu (64 KiB) and 0.093 s during play (16 KiB).
[The game](../../../src/sound/sound_playback.cpp) chooses the size.
[The decoder](../../../src/sound/sound_stream_codecs.cpp) hands over at most one
packet per stream update.

There is one WMA channel. [The codec](../../../src/sound/sound_stream_codecs.cpp)
releases its decoder and cache locks on a successful short read, even one of
zero bytes. A short final packet still plays. The mixer owns each packet's
samples until it writes the completion status. A stop releases the decoder
immediately, even while queued samples [fade out](mixing.md#when-a-stream-ends).
Each restart opens a fresh decoder at the beginning of the chunk.

Between two pieces of the main menu's music lie 0.1 to 0.2 s of silence. The game's
[sound cache](../../../src/sound/sound_cache.cpp) holds 3 MB, too little for the next piece while one
plays, so the next one loads only when that one is over. Both are quiet at that point.

If both packets run out before the next update, the music stops until more
arrives. [The device's clock](output.md#the-devices-clock) explains how the
port keeps the music going while the graphics driver works.

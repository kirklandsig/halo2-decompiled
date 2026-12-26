# The game's music

The menus and some levels use WMA v2 (format tag `0x161`).
`music.c` reads the ASF container and hands blocks to the decoder.

- Android uses the [app's optional libavcodec](../../android/docs/building.md#music-and-films)
  through `music_linux.c`. The films use the same library.
- Linux: the 32-bit libavcodec, versions 58 to 63 (`music_linux.c`).
- Windows: `wmadmod.dll`, which every Windows since Vista has but the N editions
  (`music_windows.c`). There it comes with the Media Feature Pack (Settings,
  Optional features).

Without a decoder, the port reports it and each piece lasts its own length in
silence. The Linux packages, by the distributions' lists of December 2026:

| System | Package |
| --- | --- |
| Ubuntu 22.04; 24.04 and Mint 22; 26.04 | `libavcodec58:i386`; `libavcodec60:i386`; `libavcodec62:i386` |
| Debian 11; 12; 13 | `libavcodec58:i386`; `libavcodec59:i386`; `libavcodec61:i386` |
| Fedora 44, 45 | `libavcodec-free.i686`, or `libavcodec-freeworld.i686` from RPM Fusion when the log then says it cannot play the music |
| openSUSE Tumbleweed; Leap 15.6 | `libavcodec62-32bit`; `libavcodec58_134-32bit` |
| Arch | `lib32-ffmpeg` from the AUR |

On Ubuntu, Mint and Debian allow the 32-bit packages once first: `sudo dpkg
--add-architecture i386`, then `sudo apt update`.

**Where there is none.** The list of system link games and the lobby have no music: the game ends its
menu music there (`main_menu_music_check_screen`), at the soonest six seconds after it began.

**When the music stops for a moment.** The game feeds its music piece by piece, two
pieces of 64 KiB at a time, 0.37 s each, and hands on the next one when the device
says that one is over. So the game must come by within 0.74 s. That is the
console's own reserve: the port neither adds to it nor takes from it. It outlasts a
level's loading. So a gap in the music means that the program was held up for longer: by
other programs, or by pictures the processor has to draw beside them.

# The game's music

What plays the game's music on each system, which package a Linux PC needs for
it, and why it may stop for a moment.

The menus and some levels use WMA v2 (format tag `0x161`). `music.c` reads the
ASF container and hands blocks to the decoder.

- Android uses the [app's optional libavcodec](../../android/docs/building.md#music-and-films)
  through `music_linux.c`. The films use the same library.
- Linux: the 32-bit libavcodec, versions 58 to 63 (`music_linux.c`).
- Mac: `music_linux.c` uses libavcodec too. The app includes it. For a build
  without the library, install it with `brew install ffmpeg`.
- Windows: `wmadmod.dll` (`music_windows.c`). On an N edition, add the Media
  Feature Pack in Settings under Optional features, then restart the PC.

Without a decoder the log says `sound: music: the game's music is silent` and
gives the reason. The game plays silence for the length of the piece.

On Ubuntu, Mint and Debian, enable 32-bit packages before installing the
package in the table. Run these commands once:

    sudo dpkg --add-architecture i386
    sudo apt update

Then install the package for your release. For example, on Ubuntu 24.04:

    sudo apt install libavcodec60:i386

| System | Package |
| --- | --- |
| Ubuntu 22.04; 24.04 and Mint 22; 26.04 | `libavcodec58:i386`; `libavcodec60:i386`; `libavcodec62:i386` |
| Debian 11; 12; 13 | `libavcodec58:i386`; `libavcodec59:i386`; `libavcodec61:i386` |
| Fedora 44, 45 | `libavcodec-free.i686`, or `libavcodec-freeworld.i686` from RPM Fusion when the log then says it cannot play the music |
| openSUSE Tumbleweed; Leap 15.6 | `libavcodec62-32bit`; `libavcodec58_134-32bit` |
| Arch | `lib32-ffmpeg` from the AUR |

**Where a piece begins and ends.** The encoder put two empty frames of 2,048
stereo pairs each, 0.093 s together, in front of each of the game's 485 pieces.
The console's decoder left them out (at address 0x38c440, as read by
[halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs)). A version
of libavcodec may leave them out too, as those of FFmpeg 6.1 and 8.1 do, so
`music_linux.c` asks for every frame and leaves the two out itself. At the end of
a piece it sends one empty block, because the library keeps the last frame until
another block comes. With
`wmadmod.dll` the port takes what Windows gives.

**Where the game switches music off.** The list of system link games, the lobby
and a campaign level that is about to load ask for silence
(`main_menu_music_check_screen`). The game normally waits six seconds between
changes, so a brief visit can leave the music playing.

**When the music stops for a moment.** The game can queue two packets of decoded
music. At 44,100 stereo frames a second, four bytes a frame, a full packet lasts
about 0.37 s in the main menu (64 KiB) and 0.093 s during play (16 KiB).
[The game](../../../src/sound/sound_playback.cpp) chooses the size.
[The decoder](../../../src/sound/sound_stream_codecs.cpp) hands over at most one
packet per stream update.

If both packets run out before the next update, the music stops until more
arrives. [The device's clock](output.md#the-devices-clock) explains how the
port keeps the music going while the graphics driver works.

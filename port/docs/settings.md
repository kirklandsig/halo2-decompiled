# Settings

Every setting of the port, for players and for work on it. There are two kinds:

- **[The player's](#the-players-settings)** stand in a text file, `settings.txt`. They are what a PC has to be told and
  the console had not: where the files are, a window or the full screen, which card, sound device, gamepad and network,
  the keys, the log.
- **[All others](#variables-for-work-on-the-port)** are variables of the environment, for tests, measurements and
  finding faults. `settings.txt` does not take them.

None is needed to play: the start files choose the window, the graphics card and the sound, and what concerns the game
itself is in its own menus, as on the console.

## The player's file

The game writes `settings.txt` at its first start into the folder of the saves, on Linux
`~/.local/share/halo2-port/settings.txt`, on Windows `%LOCALAPPDATA%\halo2-port\settings.txt`. Every line of the table
below is in it, each switched off by a `#` in front. To change one, open the file with any editor, take the `#` away,
put your value after the `=` and start the game again:

    HALO2_PORT_WINDOW_FULLSCREEN = 1

- On Windows, `halo2-settings.exe` beside the game is a window for the settings that most players need. It writes into
  this file, and only the lines whose value was changed there.
- The application for the Mac does not read this file. It has [`options.txt`](../macos/README.md) in its place.
- Only the file with the saves counts. One that you put beside the program is not read, and the game
  and the PC check say so.
- The game never writes over what you put there. A newer version adds its new settings at the end.
  To have a new file, delete the old one.
- Names of folders and files are written as they are, with spaces and letters of any language,
  with or without quotation marks around them. One that is no whole path is looked for beside the
  file, and `~/` is the home folder on Linux.
- The last line of a name counts. Only a whole line can be a remark: a `#` after a value is a
  part of the value. The file may be saved as UTF-8 or UTF-16, with the line ends of any system.
- A line that cannot be read, a name that is none of these and a value out of range give one line
  each in the log, and the game's own value counts.
- Your file goes before what the start files (`play.sh`, `play.cmd`, `halo2-port.exe`) choose by themselves.
  `port/window/demo.py` chooses by itself what draws and the sound, and for those two the file does not count.
  With `--graphics software` or `--no-sound` it leaves that setting out, and the file counts.
- An environment variable of the same name goes before the file, for one start:
  `HALO2_PORT_WINDOW_FULLSCREEN=1 sh play.sh`, or on Windows `set HALO2_PORT_WINDOW_FULLSCREEN=1`
  in a command prompt before `play.cmd`.

## The player's settings

| Setting | Values, and what they do | By itself |
| --- | --- | --- |
| **Your files (`runtime/`, `library/`, `link/`)** | | |
| `HALO2_PORT_DRIVE_D` | the folder that holds your copy's `maps` folder, and beside that `bink`, the films' folder; it is only read. Or the image of your disc, which has to stay where it is. The start files find it themselves: they ask you and remember it |  |
| `HALO2_PORT_COPY_IMAGE` | where your copy is the image of your disc, `1`: its files are copied once, 4 to 5 GB, into the folder `d` with the saves, and the game plays from those; `0`: it plays straight from the image; unset: the same, and the question after you chose an image has the choice. A copy is better for an image on a slow drive or on one that you unplug |  |
| `HALO2_PORT_CONTENT` | the folder with your map packs, where the game plays straight from an image; unset: `d/content` with the saves |  |
| `HALO2_PORT_XBE` | your copy's executable, where it is not `default.xbe` in that folder |  |
| `HALO2_PORT_ROOT` | the folder for saves and the copies of the maps. In the settings file it moves those and not the file itself |  |
| `HALO2_PORT_DRIVE_U`, `HALO2_PORT_DRIVE_Z` | one of the console's drives in a folder of its own: `U` has the profiles and saved games, `Z` the copies of the maps; any other letter goes too |  |
| **The window and the graphics card (`window/`, `graphics/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_FULLSCREEN` | `1`: full screen from the start; `0`: a window. In the game F11 or Alt+Enter switches | `0` |
| `HALO2_PORT_WIDESCREEN` | `1`: the wide picture, 16:9, as on a console set to widescreen: a level shows more to the sides, its scenes have no black bars, and two players on one screen sit side by side. The menus, the letters and the films become a third wider. `0`: the normal picture, 4:3 | `0` |
| `HALO2_PORT_WINDOW_FIT` | how the picture lies in the window or on the whole screen, `any`: in its own shape and as large as fits, with black bars where there is room left over; `whole`: the same, but only whole multiples of the frame, so that its dots stay even; `stretch`: over all of it, whatever its shape, so that no bars stay around the picture and things look wider or taller. The app for Android has `stretch` on its page Settings | `any` |
| `HALO2_PORT_SPLIT_SCREEN_DETAIL` | `1`: in split screen walls and surfaces are drawn in full detail far away too, and vehicles and machines have their light in every window, as with one player; costs a little speed (with three players 2 in a hundred more work for the pictures of a canyon in the campaign, and 11 where a great machine stood in all three windows). `0`: as on the console, where walls get flat and paler from some way off, and a machine can be one flat shape in the second window | `0` |
| `HALO2_PORT_MODEL_DETAIL` | `full` keeps the original detail for each player count. With one view, `three` uses the models for two or three players sharing a screen and `four` uses those for four. Both skip shadows and some small scenery. Your arms and weapons keep their detail. With `HALO2_PORT_SPLIT_SCREEN_DETAIL=1`, both choices keep the simpler models and draw materials in full detail even for one player. On Android, Simpler models selects `four` and may make play smoother on a slow phone. | `full` |
| `HALO2_PORT_GRAPHICS` | what draws, `vulkan`: the graphics card, which the start files ask for; `software`: the processor, many times slower | `software` |
| `HALO2_PORT_VULKAN_DEVICE` | which graphics card, by a part of its name, where the PC has more than one |  |
| `HALO2_PORT_VULKAN_LIGHT` | `1`: a lighter way of drawing for a small graphics chip with which the picture is jerky; a pixel may lie a step or two beside the exact one; `0`: the exact way; unset: the exact one, but the lighter one on a phone whose chip is one of Qualcomm's, works on fewer than 64 pixels at once or does not say. The app for Android has both on its page Settings |  |
| **The sound device and the headset (`sound/`, `online/`)** | | |
| `HALO2_PORT_SOUND_OUTPUT` | Use `off` for silence. The start files use `auto`. Choose `pulse` or `alsa` on Linux or `windows` on Windows to select a device interface. |  |
| `HALO2_PORT_SOUND_ALSA_DEVICE` | which device, for `alsa` |  |
| `PORT_ONLINE_HEADSET`, `PORT_ONLINE_HEADSET_MICROPHONE`, `PORT_ONLINE_HEADSET_EARPIECE` | who has a headset: `0` who presses first at the title, `1` the next player, to `3`; its two ends, `host` for the PC's own sound, or a file. To talk, set all three |  |
| **The network (`online/`)** | | |
| `PORT_ONLINE_ADDRESS` | the one address of this PC that system link uses, such as `192.0.2.7`: for a PC on several networks at once (a VPN, two network cards, a virtual machine) that does not find the others, the one it has on their network; `off`: none; unset: all of its networks |  |
| `PORT_ONLINE_BROADCAST` | the other PCs' addresses, such as `203.0.113.11`, with commas between them, where the router or a VPN between two homes keeps back what is sent to everybody (the other PC's address in the VPN; one of the two PCs is enough): only these are asked then; unset: everybody on the network |  |
| **The mouse, the keys and the gamepads (`window/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_MOUSE` | the mouse's speed, 0 to 100, such as `1.5`: a higher number turns faster. The look sensitivity in the game's own menu counts on top | `1` |
| `HALO2_PORT_WINDOW_MOUSE_ZOOM` | Multiply mouse sensitivity by `0.1` to `10` only while zoomed in, for example `0.5` to halve it in either mouse mode. | `1` |
| `HALO2_PORT_WINDOW_MOUSE_AIM` | `1`: the mouse aims by itself, by an angle for each step of its motion: 20 steps are one degree at a mouse's speed of 1, and the look sensitivity in the game's menu does not count. The game then gives no help with the aim. `0`: the mouse stands for the right stick | `0` |
| `HALO2_PORT_WINDOW_FULLSCREEN_KEY` | the key for full screen, beside Alt+Enter (`none`: no key) | `f11` |
| `HALO2_PORT_LOOK_KEY` | a key such as `f9` to log what draws the middle of the screen. Leave empty for no key. |  |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | pair a gamepad button or play action with a key, as in `leftweapon:mouseright, zoom:mouseright, grenade:g`. A button you name has just the keys you give it, and all else stays. The page beside the game has the names (`window/docs/controls.md`, "Your own keys"), and the log says which part it could not use. The second one is a file of such lines |  |
| `HALO2_PORT_WINDOW_MENU_MAP` | your own menu keys, written like `HALO2_PORT_WINDOW_MAP` without play actions. Leave this blank to keep your button bindings alongside the menu keys |  |
| `HALO2_PORT_WINDOW_PLAYER` | `first`: the keyboard and the first gamepad are one player's; unset: each is a player of its own |  |
| `HALO2_PORT_GAMEPADS` | `0`: no gamepad of the PC is looked for | `1` |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `1`: X and Y the other way round; `0`: never; unset: as each kind of pad needs it |  |
| `HALO2_PORT_GAMEPAD_KIND` | the gamepad in the pictures of the sign-in screen and of the settings: `big`, the console's first one, or `slim`, its later one. Nothing else changes | `big` |
| `HALO2_PORT_GAMEPAD_MAP`, `HALO2_PORT_GAMEPAD_MAP_FILE` | lines for a pad of another layout, in the form of SDL's list of game controllers; the same in a file |  |
| **Aiming by tilting a phone (`android/`)** | | |
| `HALO2_PORT_TILT_AIM` | on a phone with a gyroscope, `always`: turning the phone turns the view by the same angle, beside touch or a gamepad; `zoomed`: only while the player is zoomed in; `off`: never, and the gyroscope stays off. The app's own page, Settings, goes before these four | `off` |
| `HALO2_PORT_TILT_AIM_SPEED` | its speed, 0.1 to 10: at `1` the view turns as far as the phone, at `2` twice as far. Zoomed in, that is as much smaller as the picture is magnified | `1` |
| `HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL`, `HALO2_PORT_TILT_AIM_INVERT_VERTICAL` | `1`: left and right are swapped; the same for up and down. The look inversion in the game's menu does not count here | `0` |
| **The campaign on one screen (`runtime/`)** | | |
| `HALO2_PORT_CAMPAIGN_PLAYERS` | Experimental: `3` or `4` players in a campaign on one screen; `2`: the original game. The levels are made for two. All begin together and come along where a script moves the first two, and the computer's friends know all of them. Where a level has machines for two alone, as in the seventh level's flight, three and four wait until one of the two gets out. In tests that kept some or all of them from harm, four have played the seventh to the tenth level, each to its end | `2` |
| **The log (`runtime/`)** | | |
| `HALO2_PORT_LOG` | `0`: no log on Linux, and no message windows on either system | `1` |
| `HALO2_PORT_LOG_MB` | how long the log may get, 1 to 2000 MB (`0`: no limit); past it the middle is left out | `8` |

## Variables for work on the port

"On" means unset or `1`, and `0` turns it off. `check`, where it is given, runs the faster and the plain way side by
side, compares them and tells a difference on the standard error; nothing else changes. The log names each one that is
set.

| Variable | Values, and what they do | By itself |
| --- | --- | --- |
| **The window and the picture in it (`window/`, `graphics/`)** | | |
| `HALO2_PORT_WINDOW_SCALE` | the window's size in frames, 1 to 16; `auto`: the largest that fits, which the start files take | `1` |
| `HALO2_PORT_WINDOW_FILTER` | the picture where it is no whole multiple: `nearest`, `linear` (soft) or `sharp` | `nearest` |
| `HALO2_PORT_WINDOW_VSYNC` | `1`: each frame waits for the display's refresh, against tearing | `0` |
| `HALO2_PORT_WINDOW_TITLE_RATE` | `1`: the frames a second in the window's title. The start files turn it on | `0` |
| `HALO2_PORT_RASTER_THREADS` | the processor's drawing threads, up to 32 (unset: by its number of processors; `1`: one beside the game's) |  |
| `HALO2_PORT_RASTER_HALF` | where the processor draws, `1`: every second row of the scene is worked out and given to two (29% less work); `2`: every second column too (40% less). Menus, text and the display over the scene stay whole | `0` |
| `HALO2_PORT_PIXEL_SPREAD` | a texture seen at a slant is read several times along the slant; `0`: once | `1` |
| `HALO2_PORT_SHAPES`, `HALO2_PORT_SHAPES_WAIT` | the file of what was drawn before, so that it is ready at the next start, or `0` for none (unset: `shapes.bin` with the saves); `1`: the first draw waits for all of it | -, `0` |
| `HALO2_PORT_LEVEL_SHAPES`, `HALO2_PORT_LEVEL_SHAPES_MOST` | what a level draws is made ready behind its loading screen: the seconds that may take (`0`: it is not done, and only the other two kinds are made ready); how many shapes at most | `4`, - |
| `HALO2_PORT_OWN_SHAPES` | the shapes of the game's own passes (the menus' pictures, the glow, the fog, the sun, the scopes), made ready at the start: `0` none, `1` the usual ones, `2` all (unset: `2` on a graphics card, else `1`) |  |
| `HALO2_PORT_DRIVER_CODE` | `0`: the graphics driver's finished code is not kept. Unset: a file, `driver-code.bin`, and a folder, `driver-code`, with the saves keep it, 288 MB at most, so that a start has less to make; both may be deleted at any time | `1` |
| **The sound (`sound/`)** | | |
| `HALO2_PORT_SOUND_CHANNELS` | `6`: six speakers; `2`: two; `auto`: as many as the PC says it has when the game starts. A change while it plays counts from the next start on | `auto` |
| `HALO2_PORT_SOUND_QUEUE_MS` | how much sound waits ahead, 40 to 10,000 milliseconds; more keeps it whole on a busy PC, and later | `200` |
| **The pointer and the walk key (`window/`)** | | |
| `HALO2_PORT_WINDOW_CAPTURE` | `0`: the pointer is never held by the window | `1` |
| `HALO2_PORT_WINDOW_WALK` | the walk key's part of the stick's way, above 0 and up to 1 | `0.5` |
| **The network, but for a build with --no-online-native (`online/`)** | | |
| `PORT_ONLINE_PORT_BASE` | added to the game's ports; two copies on one PC need two | `30000` |
| **What the console's own menus would have set (`runtime/`)** | | |
| `HALO2_PORT_LANGUAGE` | the game's language: 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese; unset: the PC's own |  |
| `HALO2_PORT_VIDEO_STANDARD`, `HALO2_PORT_VIDEO_FLAGS`, `HALO2_PORT_GAME_REGION`, `HALO2_PORT_LAUNCH_DATA`, `HALO2_PORT_AUTO_LOGON` | the television standard (3: 50 Hz), the video flags as bits (8 progressive, 0x40 60 Hz on the 50 Hz standard), the region (1 North America, 2 Japan, 4 the rest of the world, 0x80000000 manufacturing), the text a title is launched with, `1` to sign in at the start | `1`, `0`, `1`, -, `0` |
| **The window and the program (`window/`, `runtime/`)** | | |
| `HALO2_PORT_WINDOW_CLOSE` | `now`: the closed window ends the game at once. Unset: a campaign level played alone, or a game with other PCs, is left first, so that the level is saved at its last checkpoint and the others are told; closed once more, it ends at once |  |
| `HALO2_PORT_WINDOW` | `1`: a window, which the start files ask for; without it nothing is shown and only a gamepad plays | `0` |
| `HALO2_PORT_WINDOW_NEEDED` | `1`: with no window to open the game says why and ends (status 4); `0`: it goes on; unset: `1` where nobody reads its lines |  |
| `HALO2_PORT_WINDOW_ROOM` | the game has 4 GB of addresses, as every 32-bit program, and leaves the level in good order before they run out: the MB that must still fit in one piece, and after a comma the MB held back for the way out (`0`: no such watch) | `48,48` |
| `HALO2_PORT_WINDOW_RENDERER`, `HALO2_PORT_WINDOW_LIBRARY`, `HALO2_PORT_WINDOW_DRIVER` | how the window draws; on Linux another file for the window library, and that library's video driver | `auto`, -, - |
| `HALO2_PORT_WINDOW_THREAD` | on Windows, `0`: the window has no thread of its own, so the game stands still while its title bar is held | `1` |
| `HALO2_PORT_WINDOW_COUNTS`, `HALO2_PORT_WINDOW_STATE_FILE`, `HALO2_PORT_WINDOW_KEY_SCRIPT`, `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW` | for tests: counts every so many frames; a file that says whether the window opened; keys and mouse from a file, and that file read on as it grows | `0`, -, -, `0` |
| `HALO2_PORT_KEEP_COPIES` | `1`: the copy of the menu's map stays from start to start, for test runs that start the game many times; its map then runs behind the opening film, and the title and the music still wait for the film's end | `0` |
| `HALO2_PORT_SSE_FIXUP`, `HALO2_PORT_FAULT_STACK` | `0`: no mending of the game's misaligned moves; `0`: no stack of its own for a stack overflow's report (Linux) | `1` |
| `HALO2_PORT_RECIPROCAL` | `table`: the approximate `1 / sqrt(x)` and `1 / x` from the port's tables and not from the processor's instructions, the same on every PC ("Host differences") |  |
| `HALO2_PORT_WINDOWS_SECONDS` | Windows: the program ends itself after so many seconds, with status 5 | `0` |
| `HALO2_PORT_WINDOWS_STACK_WORDS`, `HALO2_PORT_WINDOWS_PLACES_FILE`, `HALO2_PORT_WINDOWS_NEW_THREADS` | Windows, for finding faults: how much of each thread's stack a report shows; a file that, when it appears, has every thread's place written; `1`: a line for each thread as it starts and ends | `256`, -, `0` |
| `HALO2_PORT_ASSUME_STOP` | `1`: the game stops at the first place its source says is never reached | `0` |
| **Gamepads, sound and network in tests (`runtime/`, `sound/`, `online/`)** | | |
| `HALO2_PORT_INPUT_DIR`, `HALO2_PORT_GAMEPAD_LIBRARY` | where Linux's devices are looked for; another library in the place of Windows's | `/dev/input`, - |
| `HALO2_PORT_GAMEPAD_SCRIPT`, `HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW` | a file of timed presses; `1`: lines added to it while the game runs count too | -, `0` |
| `HALO2_PORT_SOUND_WAV` | a wave file that gets the sound, in the speakers' place |  |
| `HALO2_PORT_SOUND_TICK_MS`, `HALO2_PORT_SOUND_FOLLOW` | how often the sound is worked out, 1 to 1,000 ms (`0`: only as the game asks); `0`: the PC's sound clock is not followed | `10`, `1` |
| `HALO2_PORT_SOUND_MUSIC_LIBRARY`, `HALO2_PORT_SOUND_PULSE_LIBRARY`, `HALO2_PORT_SOUND_ALSA_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY` | another file for the music's decoder, or for the system's sound library |  |
| `PORT_ONLINE_WIFI` | Android only. The app sets this to `1` for System Link on local Wi-Fi or a hotspot. At `0` the game opens no sockets | `0` |
| `PORT_ONLINE_LINK_BASES` | the other copies' ports, for copies on one PC |  |
| `PORT_ONLINE_HEADSET_LIBRARY`, `PORT_ONLINE_HEADSET_TALK`, `PORT_ONLINE_ACCOUNTS`, `PORT_ONLINE_LAG`, `PORT_ONLINE_TRACE`, `PORT_ONLINE_TRACE_PACKETS`, `PORT_ONLINE_MENU_PAD` | for tests: the library that the headset's sound goes through, in the place of the system's; `on`: the headset talks all the time; the names of the accounts on this PC, with commas; `DELAY,JITTER,LOSS` of a worse link; `1`: lines on the calls to the online service; `1`: a line for each datagram; a file of presses for the menus | -, -, -, -, `0`, `0`, - |
| **Long runs and pictures (`graphics/`)** | | |
| `HALO2_PORT_DRAW_FRAMES` | `N`: one frame in N is drawn; `10s`: one every ten seconds. The game itself runs on, so a run nobody watches gets further |  |
| `HALO2_PORT_VISIBILITY_WAIT` | whether a visibility test's answer is waited for: `0` never, `1` always; unset: only where every frame is drawn |  |
| `HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, `HALO2_PORT_FRAME_FILE_SECONDS` | a picture file of the frames, with notes beside it; that frame alone; the seconds between two | -, `0`, `1` |
| `HALO2_PORT_FRAME_NOTES`, `HALO2_PORT_FRAME_FILE_THREAD`, `HALO2_PORT_FRAME_FILE_QUEUE`, `HALO2_PORT_WINDOW_FRAME_FILE` | the notes alone; `0`: written while the frame waits; `0`: copied after a wait for the queued draws (`check`); the frame as the window got it | `0`, `1`, `1`, - |
| `HALO2_PORT_GRAPHICS_TIMES`, `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` | files of measurements: each frame's time by parts; the processor's draws by shape; the visibility tests; the words the game writes to the graphics unit itself |  |
| `HALO2_PORT_PASSED_OVER`, `HALO2_PORT_PASSED_OVER_EVERY` | what the game set and the device did not carry out, with the draws made under it: a file, or `1` for the standard error, written at the end of a run; and to a file anew every so many draws (`0`: at the end alone) | -, `1000000` |
| `HALO2_PORT_GRAPHICS_CHECK` | with Vulkan, `1`: both ways draw everything and each frame is compared | `0` |
| **A trial (`graphics/`)** | | |
| `HALO2_PORT_SECOND_THREAD` | `1`: the vertices and the drawing for the card run on a second thread beside the game. Two tests of it: `late`, none of it before the game's thread waits for it; `check`, whether the game writes over what a waiting draw needs | `0` |
| `HALO2_PORT_FAST_CORES` | On Linux and Android, `1` asks the game and its optional drawing thread to use only the fast cores if at least two are fast and some are slower. The port checks core kinds first, then capacity, then maximum clock speed. | `0` |
| `HALO2_PORT_WINDOW_DIRECT` | On Android, `1` lets the graphics chip show the finished picture without copying it through the processor. | `0` |
| **The graphics card's memory (`graphics/`)** | | |
| `HALO2_PORT_VULKAN_WAIT` | the seconds a wait for the card may take before it counts as lost (unset 20, 120 where the processor draws; `0`: no limit) |  |
| `HALO2_PORT_VULKAN_AGAIN` | `0`: a card that was lost is not opened again; the processor draws from there on | `1` |
| `HALO2_PORT_VULKAN_OPEN_SHAPES` | `1`: one pipeline for each material; `0`: one for each state it is drawn in (unset: `1` where the processor draws) |  |
| `HALO2_PORT_VULKAN_PIPELINES` | how many pipelines are kept, and after a comma for how many seconds an unused one is (unset 2,048 and 20, fewer where the processor draws; `0`: all are) |  |
| `HALO2_PORT_VULKAN_TEXTURE_ROOM` | how many textures are kept on the card, 8 to 1,024, and after a comma how many megabytes of them (unset 1,024 and 768) |  |
| `HALO2_PORT_VULKAN_TEXTURE_UNREAD` | `0`: a texture let go waits for the frame the card is at, also when its last draw is long finished | `1` |
| `HALO2_PORT_VULKAN_CARD_WRITES` | `0`: the triangles' corners stay in the PC's memory, also where the card has room the processor can write to | `1` |
| `HALO2_PORT_VULKAN_CORNERS` | in the lighter way of drawing, `own` gives each triangle its own corners, `shared` uses an index buffer and `chip` lets the graphics chip finish the corners without an index buffer. The default is `shared` on computers and on phones with Mali design 9 or later, `own` on other phones |  |
| `HALO2_PORT_BUSY_PAGES` | `0`: each of the game's busy tests looks through every kept texture; `1`: only when one may lie in the memory asked about | `1` |
| **Finding a fault: the vertices, both ways. All on; none changes a pixel (`graphics/`)** | | |
| `HALO2_PORT_VERTEX_PLAN`, `HALO2_PORT_VERTEX_CODE`, `HALO2_PORT_VERTEX_INDEXED` | a vertex program decoded once (`check`), run as machine code (`check`), its indexed constants in that code | `1` |
| `HALO2_PORT_VERTEX_FOUR`, `HALO2_PORT_VERTEX_BLOCK`, `HALO2_PORT_VERTEX_REUSE` | vertices run in blocks; a block's size, a multiple of 4 up to 16; an index's vertex run once a draw | `1`, `16`, `1` |
| `HALO2_PORT_STREAM_PLAN`, `HALO2_PORT_STREAM_ROWS` | the vertex streams' layout worked out once a draw; read four vertices at a time (`check` for both) | `1` |
| `HALO2_PORT_OUTSIDE`, `HALO2_PORT_PLACES`, `HALO2_PORT_RESOURCE_WAITS`, `HALO2_PORT_SWIZZLED_QUEUE` | triangles outside the picture left out; a draw's triangles named by their corners, not written out (`check`); a lock waits only for the draws on its own memory (`check`); copies of swizzled targets queued (`check`; `open`: the copy back is not) | `1` |
| **Finding a fault: the processor's drawing. All on; none changes a pixel (`graphics/`, `speed/`)** | | |
| `HALO2_PORT_RASTER_QUEUE`, `HALO2_PORT_RASTER_PIPE`, `HALO2_PORT_RASTER_AHEAD`, `HALO2_PORT_RASTER_CLEAR` | draws queued behind the game (`notes`: with counts; `check`); drawn in bands, several at once (`check`: what each reads compared); set up by any free thread; clears and copies queued too | `1` |
| `HALO2_PORT_RASTER_PASSES`, `HALO2_PORT_RASTER_VISIBILITY` | fewer waits between draws: for a pass that reads the draw before it; for a visibility test (`check`) | `1` |
| `HALO2_PORT_RASTER_KEEP`, `HALO2_PORT_RASTER_JOIN` | only the state a draw reads is copied (`check`); like draws after one another joined | `1` |
| `HALO2_PORT_RASTER_LATE`, `HALO2_PORT_RASTER_SETUP`, `HALO2_PORT_RASTER_BAND` | a triangle set up only when a pixel of it is seen; the cheaper set-up (`check`); the cheaper walk through a band (`check`) | `1` |
| `HALO2_PORT_RASTER_COARSE` | hidden blocks of eight by eight pixels passed over: unset, where nobody reads the counts of hidden pixels; `1` always; `check` |  |
| `HALO2_PORT_RASTER_STILL` | a triangle of one color worked out once | `1` |
| `HALO2_PORT_RASTER_COUNTS` | the counts of hidden triangles and of texels not read for pixels that stay as they are: unset, with a frame file; `1` always; `0` never |  |
| `HALO2_PORT_RASTER_FOLLOW`, `HALO2_PORT_RASTER_FLIGHT` | the number of threads follows how busy the PC is and whether the game's thread sleeps (`shake`: a test); draws under way at once, 8 to 128 | `1`, `64` |
| `HALO2_PORT_RASTER_PIPE_TAKE`, `HALO2_PORT_RASTER_PIPE_SPIN`, `HALO2_PORT_RASTER_DELAY` | for measuring: the draws a thread takes from a band; how many times it looks before it sleeps; each band made late by so many microseconds | `0`, `1000`, `0` |
| `HALO2_PORT_PIXEL_PLAN`, `HALO2_PORT_PIXEL_CODE`, `HALO2_PORT_PIXEL_SPAN`, `HALO2_PORT_PIXEL_WIDE` | a pixel program compiled once (`check`); its combiners as machine code, as a list of steps where the processor is no x86 or at `0` (`check`); four pixels at once; eight at once where the processor can (`4`: four; `halves`: in two registers of four; `check`, `check4`, `checkhalves`; not together with `HALO2_PORT_RASTER_BAND` at `check`) | `1` |
| `HALO2_PORT_PIXEL_LEVELS`, `HALO2_PORT_PIXEL_KEPT` | a texture's levels worked out once (`check`); levels kept unpacked, up to 128 MB (`check`) | `1` |
| `HALO2_PORT_PIXEL_EVEN`, `HALO2_PORT_PIXEL_ALIKE`, `HALO2_PORT_PIXEL_DECODE` | shorter ways for passes that step a texel a pixel, textures of one color, compressed blocks | `1` |
| **Finding a fault: the Vulkan drawing. On unless said; none changes a pixel (`graphics/`)** | | |
| `HALO2_PORT_VULKAN_TEXTURE_FOURS`, `HALO2_PORT_VULKAN_FIXED_STATE`, `HALO2_PORT_VULKAN_TEXTURE_BYTES` | a texel kept with its three neighbors; a draw's texture states written into its shader; textures kept as bytes (unset: `1` on a card, `0` where the processor draws) | `1`, `1`, - |
| `HALO2_PORT_VULKAN_FIRST_LANE` | the shaders' steps: a triangle's numbers read once for a group of pixels | `1` |
| `HALO2_PORT_VULKAN_DEPTH_READ` | hidden pixels are left out before their shader runs | `1` |
| `HALO2_PORT_VULKAN_HOST_BLEND` | `1`: the card blends by its own rules (the picture may differ) |  |
| `HALO2_PORT_VULKAN_RING_PARTS`, `HALO2_PORT_VULKAN_RING_ROOM` | the tests' own: the buffers that draws are written into in turn, `1`: a part for each command buffer, `0`: one part for both (unset: `1` on a card, `0` where the processor draws); the most bytes in a part of the corners' buffer |  |
| **Finding a fault: the depth of a surface's layers (`graphics/`)** | | |
| `HALO2_PORT_LAYERS_NEARER` | the steps of the depth buffer that a surface's later layers are laid nearer than it, say `200`: for a card that leaves parts of them out, as it does not find equal depths equal. A layer may then show through what lies that close before it. Unset: the port tries the card, where it may need them, and chooses the steps; `0`: never |  |
| **The program's own notes, and the tools (`runtime/`, `compat/`, `winplay/`)** | | |
| `HALO2_PORT_SETTINGS_FILE` | another settings file; `0`: none is read or written. The program names its own here for a program that it starts, where the file moves the saves |  |
| `HALO2_PORT_FILE_FIRST` | the names of settings that a player's start chose, and not the player, so that the settings file goes before them |  |
| `HALO2_PORT_START_FILE`, `HALO2_PORT_DROPPED` | `play.cmd`'s two notes to the program: which build it is of; what was dropped on it |  |
| `HALO2_PORT_DATA_CHECK` | set to anything: the program looks at your files, says what is wrong with them and ends before the game, with status 1 when something was |  |
| `HALO2_PORT_START_AGAIN` | not to be set: the program's own note to itself when it starts again |  |
| `HALO2_PORT_TYPE_CHECKS` | for `probe.py` and `link.py`: `1`, or a list of `bool`, `call`, `float`, `stack` ("The type checks") |  |
| `HALO2_PORT_WINPLAY_PREFIX` | for `winplay/`: the folder of its own Wine prefix |  |
| `PORT_PC_CHECK_GRAPHICS`, `PORT_PC_CHECK_NETWORK`, `PORT_PC_CHECK_SECONDS`, `PORT_PC_CHECK_REGISTRY`, `PORT_PC_CHECK_PC`, `PORT_PC_CHECK_CARD`, `PORT_PC_CHECK_MARK`, `PORT_PC_CHECK_SITS`, `PORT_PC_CHECK_ROOT`, `PORT_PC_CHECK_NAME` | for the tests of the two PC checks: stand-ins for parts of the PC. The text such a check leaves says so |  |

Of the names in quotation marks in the two tables above, "Your own keys" is
[here](../window/docs/controls.md#your-own-keys), "Host differences"
[here](../compat/docs/c_library.md#host-differences) and "The type checks"
[here](../compat/docs/source_checks.md#the-type-checks). [How a faster form
works](../speed/docs/how_a_frame_is_drawn.md) is told with the drawing.

## Variables that one folder alone reads

These have no line in `settings_table.h`, so the log does not name them.

| Variable | Values, and what they do | By itself |
| --- | --- | --- |
| **The picture (`graphics/`)** | | |
| `HALO2_PORT_SLOW_FRAMES` | the milliseconds from which a frame gets [its line in the log](../graphics/docs/slow_frames.md); `0`: none does, nor does a rate that stays low | `60` |
| `HALO2_PORT_SHAPES_OPEN_FIRST` | `1`: of a level's passes that the file of shapes has in settled forms the open form is made first, and those after all the rest | `1` on a card |
| `HALO2_PORT_SHAPES_WHY` | `1`: a line for each pipeline that a draw made itself: its time, whether its shape was listed, else how it differs from the nearest listed |  |
| `HALO2_PORT_VULKAN_TEXTURE_BLOCKS` | the megabytes of a block of textures, 1 to 64; `0`: a piece of memory for each | `32`, `0` where the processor draws |
| `HALO2_PORT_VULKAN_ADDRESSES` | the megabytes of the program's 4 GB of addresses that shaders made ahead leave free on a card; `0`: not looked at | `512` |
| `HALO2_PORT_VERTEX_NAMED`, `HALO2_PORT_VERTEX_HELD` | an index's vertex is kept once; vertices given one at a time run a block at a time | `1` |
| `HALO2_PORT_VERTEX_PARTS` | `0`: every vertex gets its colors and texture coordinates with its place, not only those of the triangles left | `1` |
| `HALO2_PORT_PIXEL_SPREAD_TOGETHER`, `HALO2_PORT_PIXEL_KILL`, `HALO2_PORT_PIXEL_DARK` | eight pixels at once for: several reads that share their level; draws that drop pixels by a texel's alpha; groups whose pixels all add 0, which are left out | `1` |
| `HALO2_PORT_VULKAN_DEPTH_FLOAT` | `1`: the floating-point depth buffer also where the card has the 24-bit one |  |
| `HALO2_PORT_VULKAN_DIVISION` | a test: `card`: the exact quotients a card gets, also where the driver needs none; `reciprocal`: and the shaders divide by a reciprocal that is a step off at times; `reciprocal-some`: only those with an alpha test |  |
| `HALO2_PORT_MAC_WARM` | on a Mac with `HALO2_PORT_DRIVER_CODE=1`, `0`: shapes made ahead are compiled once, under the driver's one lock, not first beside it | `1` |
| **The Mac (`macos/`)** | | |
| `HALO2_PORT_MACOS_HEAP` | `0`: the older heap, which grows slower as the game runs; unset: free lists by size, neighbors joined |  |
| `HALO2_PORT_MACOS_LIBRARIES`, `HALO2_PORT_MACOS_VULKAN` | the folder with FFmpeg's libraries; another MoltenVK library than Homebrew's |  |
| `HALO2_PORT_MACOS_INLINE_SUMS`, `HALO2_PORT_MACOS_INLINE_WIDE` | `0`: the shaders' sums and products, or their long whole-number products, stay calls in MoltenVK's Metal source | `1` |
| `HALO2_PORT_SOUND_COREAUDIO_LIBRARY` | one library with Apple's audio calls in the place of the system's two, for the tests |  |
| `HALO2_PORT_GAMEPAD_LOG` | `1`: prints what is pressed |  |
| **Building (`compat/`)** | | |
| `HALO2_PORT_KEPT_OBJECTS` | a folder that keeps the objects of compiled game files for several checkouts and tests ([more](../compat/docs/float_rounding.md)) |  |
| `HALO2_PORT_ARM64_BIAS` | a compiler pass that adds a base wherever memory is reached, for the [Mac](../macos/README.md) |  |
| **Between two parts of the program (`link/`, `runtime/`)** | | |
| `HALO2_PORT_DATA_SAID` | not to be set: the Windows launcher's note that the player was already told what is wrong with the files |  |
| **A game under the checkers (`checks/`)** | | |
| `HALO2_PORT_CHECKS_POOLS` | read by a checked game. Unset: every pool whose memory can be followed is marked. `state`: only the pools in the game state. `0`: none, as with `--no-pools`, without a new link |
| `HALO2_PORT_CHECKS_CACHES` | read by a checked game. Unset: a page cache's free pages are closed, and a new entry is opened in the bytes asked for, to the end of their last 512 (8 in the two small caches). `pages`: an entry's pages are opened whole. `0`: the caches stay unmarked |
| `HALO2_PORT_CHECKS_HEAPS`, `HALO2_PORT_CHECKS_LEVEL` | read by a checked game. `0`: the game's heaps of blocks, or a level's own data, stay unmarked |
| `HALO2_PORT_CHECKS_REPORTS` | read by a checked Windows program: the file its findings go to (unset: the standard error) |
| `HALO2_PORT_CHECKS_STATES`, `HALO2_PORT_CHECKS_STATES_DUMP` | read by a game that `states.py` built ([Two builds compared](../checks/docs/two_builds.md)): the file a line of the game's state goes to after every tick, and the tick after which the whole state is written once, to that name with `.state` appended. Unset: neither is written |
| `HALO2_PORT_CHECKS_STATES_PLAY` | read by the same game, set by `states.py --play PADS`: how many gamepads play in a level by the tick, 1 to 4 (unset: none) |
| `HALO2_PORT_CHECKS_STATES_LEVEL` | read by the same game, set by `states.py --levels TICKS`: after so many ticks of a campaign level it is won and the next begins, and after the last one the program ends; a game of several players is over after as many (unset: never) |
| `HALO2_PORT_CHECKS_STATES_MAP` | read by the same game, set by `states.py --map NUMBER`: only the level of that map has those ticks, the levels before it are won after 30 (unset: every level) |
| `HALO2_PORT_CHECKS_STATES_TOUR` | read by the same game, set by `states.py --tour TICKS`: every so many ticks the first player's unit is put into the campaign level's next trigger volume (unset: never) |
| `HALO2_PORT_CHECKS_STATES_GAMES` | read by the same game, set by `states.py --split-screen`: the program ends in the last of so many games of several players (unset: it goes on) |

## More on some of them

**Missing layers on a surface.** With floating-point depth, and on Intel's cards with either depth format,
Vulkan checks the first time it draws on w outside a visibility test or a stipple pattern with holes.
Look for `graphics: layer depth` in the log.
It gives the number of pixels missed by two passes over the same triangles, one testing equal depth and
one testing less or equal. A pass with no misses needs no adjustment. If the fault repeats, the port tries
the smallest offset it can verify, up to 200 steps. An incomplete or inconclusive check leaves the offset at zero.
Intel's cards get one step even where the check finds nothing: on an Arc the missing parts come and go from picture to
picture, and the check at the start does not see them.

An explicit `HALO2_PORT_LAYERS_NEARER=0` skips the check and keeps the game's comparisons.
A positive number moves later layers that test w for equality or less or equal, write no depth and have no
depth offset. Both tests then use less or equal. Too many steps can show bright seams where a layer behind
comes through. To try the float buffer on a card that also supports 24-bit depth, set
`HALO2_PORT_VULKAN_DEPTH_FLOAT=1` and check the format in the `graphics: Vulkan backend on` line.

**`HALO2_PORT_SOUND_OUTPUT`** takes `auto`, the first way to the speakers that is there; `pulse`, the Linux sound
server; `alsa`, a Linux sound card without one; `windows`; `coreaudio` on a Mac; `aaudio` on a phone; and `off`. A value
that cannot be used gets the default, or the nearest limit, and one line says so.

**The graphics card's numbers**, where nothing is set:

| Setting | On a card | Where the processor draws |
| --- | --- | --- |
| `HALO2_PORT_VULKAN_PIPELINES` | 2,048, an unused one kept for 20 seconds | 240, and 20 seconds |
| `HALO2_PORT_LEVEL_SHAPES_MOST` | all of a level's | the 120 likeliest |
| `HALO2_PORT_VULKAN_RING_PARTS` | a part of each ring for each command buffer | one for both |
| `HALO2_PORT_VULKAN_TEXTURE_BYTES` | textures kept as bytes | with their three neighbors |

`HALO2_PORT_DRIVER_CODE` is the other way round on a Mac: there the file is kept only with `1`. MoltenVK's holds Metal
source alone, and its one lock keeps the threads that make shapes from working side by side.

**A `check`** slows a run three to ten times. `HALO2_PORT_PIXEL_WIDE=check` also compares the counts of hidden pixels.
`HALO2_PORT_RASTER_COARSE` changes those counts, so it is off under that check.

**The network's** are read at the first networking call, and again each time the secure layer starts up:

| Setting | In full |
| --- | --- |
| `PORT_ONLINE_ADDRESS` | The host's IPv4 address to use, and no other card's, or `off` for none. Without it: all of the PC's cards, and first in the machine's address one that is up and running and not the loopback one, by preference one that can broadcast, then the one the system sends to far hosts from, then one whose address was given rather than its own choice. On Android the app controls System Link with `PORT_ONLINE_WIFI` instead. |
| `PORT_ONLINE_PORT_BASE` | A number from 0 to 64529, added to the datagram ports 1000 to 1006. Of these, 1002 is the port's own, and the game does not use it. Without it, or with one that is none, 30000, or the first of 30100, 30200 and 30300 whose ports are free. |
| `PORT_ONLINE_LINK_BASES` | The bases of other copies on the same network, a comma list of up to 16. Each broadcast goes to them too. Needed only for a base that was set and is not 30000. |
| `PORT_ONLINE_BROADCAST` | Where a broadcast goes, a comma list of up to 16 addresses: other PCs', where a router lets no broadcast through. Without it: each card's own broadcast address, 127.255.255.255 (on a Mac 127.0.0.1) for a 127 address, or 255.255.255.255. |
| `PORT_ONLINE_ACCOUNTS` | The machine's accounts: up to 16 gamertags with commas between them, each of 1 to 15 letters, digits and spaces. One that does not read so is left out. |
| `PORT_ONLINE_HEADSET` | The controllers that have a headset: numbers 0 to 3 with commas between them. |
| `PORT_ONLINE_HEADSET_MICROPHONE`, `PORT_ONLINE_HEADSET_EARPIECE` | Either makes the headset the sound one. `host` is the host's own sound; anything else names a sound file of 16-bit samples, one channel, 8,000 a second, which is spoken or written. There is one of each, for the first controller with a headset. **To talk, set both to `host`.** |
| `PORT_ONLINE_HEADSET_LIBRARY` | The library the host's sound is reached through. For tests. |
| `PORT_ONLINE_HEADSET_TALK` | `on`: a scripted headset talks all the time, and a microphone that is a file speaks. Without it they talk when a test says so. |
| `PORT_ONLINE_LAG` | `DELAY,JITTER,LOSS`: each datagram is read that many milliseconds late, plus a random part of the second number, and that many in a thousand never. For tests. |
| `PORT_ONLINE_TRACE` | A line on the standard error for each online service call, key call and address call: the game's functions that led to it, its count and the time. |
| `PORT_ONLINE_TRACE_PACKETS` | A line for each datagram sent, read or dropped, with the reason (`online_host.h` has the form). |
| `PORT_ONLINE_MENU_PAD` | The file whose lines `menu_pad.c` presses: `press`, `tap`, `steer` and `end`, described in that file. Taps need `HALO2_PORT_GAMEPADS=0`. |

**On Android** some settings have other values by themselves:

| Setting | There |
| --- | --- |
| `HALO2_PORT_GRAPHICS` | Defaults to `vulkan` with software fallback. Use `software` for comparison. |
| `HALO2_PORT_WINDOW` | On by default. Use `0` for headless runs. |
| `HALO2_PORT_WINDOW_FILTER` | `sharp` (default here), `nearest` or `linear`: see [Sharp or smooth pixels](../window/docs/picture.md#sharp-or-smooth-pixels). |
| `HALO2_PORT_WINDOW_FIT` | `any` fills the available space keeping the aspect ratio. `whole` prefers whole multiples of the frame height. `stretch` fills the whole surface. Android sets the surface size, so desktop `HALO2_PORT_WINDOW_SCALE` cannot resize it. |
| `HALO2_PORT_RASTER_THREADS` | Limit software drawing workers, for example to `4`. |
| `HALO2_PORT_SOUND_OUTPUT` | Defaults to `auto` for AAudio. `off`, or an empty value, gives silence. Output retries after a route loss. |
| `HALO2_PORT_GAMEPADS` | `0` disables physical pads. A gamepad script takes precedence. |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `1` exchanges X and Y. |
| `PORT_ONLINE_WIFI` | Off by default. [System Link in your Wi-Fi](../android/docs/playing.md#system-link-in-your-wi-fi) selects local addresses automatically, ignoring `PORT_ONLINE_ADDRESS` and `PORT_ONLINE_BROADCAST`. |

`settings.txt` lies in the app's private folder there, which a phone does not open to its owner. The app's page
**Settings** has [the wide picture](../android/docs/playing.md#the-wide-picture), `HALO2_PORT_WIDESCREEN`, [the picture
stretched over the whole screen](../android/docs/playing.md#stretch-over-the-whole-screen), `HALO2_PORT_WINDOW_FIT`,
[how the game draws](../android/docs/playing.md#how-the-game-draws), `HALO2_PORT_VULKAN_LIGHT`, [simpler
models](../android/docs/playing.md#simpler-models), `HALO2_PORT_MODEL_DETAIL`, [the controller in the game's
pictures](../android/docs/playing.md#the-controller-in-the-games-pictures), `HALO2_PORT_GAMEPAD_KIND`, and
the four for [aiming by tilting](../android/docs/playing.md#aim-by-tilting-the-phone). It also sets variables that the
file does not take: `PORT_ONLINE_WIFI`, `HALO2_PORT_LANGUAGE`, `HALO2_PORT_SECOND_THREAD`, `HALO2_PORT_FAST_CORES`,
`HALO2_PORT_VULKAN_CORNERS` and `HALO2_PORT_WINDOW_DIRECT`. Once you have saved that page it goes before the file; only
**Automatic** for the drawing leaves the file's value. A gamepad's buttons are chosen there too, on [a page of their
own](../android/docs/playing.md#the-controllers-buttons), and no setting here stands for them.

**Which setting of the software drawing for which PC** is in
[How fast it is today](../speed/docs/numbers.md), and
[How a frame is drawn](../speed/docs/how_a_frame_is_drawn.md) says what each faster form does.

## How a setting is read

**Who goes first:** the environment, then the file, then the built-in value.

A start file (`play.sh`) also chooses some settings, and those must not hide the file: it writes their names into
`HALO2_PORT_FILE_FIRST`, and for those the file goes before the environment, as it does before the bare word `ask` for
the folder of the player's copy. The program adds the names it took from the file, so that it knows them again when it
starts itself anew ([The fixed places](../runtime/docs/memory.md#the-fixed-places)).

**When.** The file is read before anything else of the program runs, and what is wrong with it is said once there is a
log. It is written once the folders are the game's own, so a second copy, a look at the data or a test of another
folder writes none.

**What is written.** A first start puts a `#` before each player setting. The last line has a mark for the
list of names; only a file whose mark is another list's gets the names it lacks, at its end. So a line the player
deleted stays away, and a file written by hand is never touched. A new file has another name until it is whole. An
empty one, or one of zeros, as a power cut could leave of an older version's, is written anew.

**Three readers** follow the same rules, held against each other by `settings_test.py`: `settings.c` (`check-pc.exe`
has it too, and `halo2-settings.exe` has parts of it), `settings.py`, and the lines `play.sh` and `check-pc.sh` share.

With no language set the game follows the system. On Linux and in a Mac's terminal it checks `LANGUAGE`, then
`LC_ALL`, `LC_MESSAGES` and `LANG`. On Windows it takes the language of its own windows. Started from a Mac's Finder
it takes the first of the system's preferred languages that the game has. On Android it follows the phone unless
you [choose a language in Settings](../android/docs/playing.md#the-games-language). If the game does not know
the system's language, it uses English.

## Adding one

**One table.** `settings_table.h` has a line for each: its name, the values it takes and the one it has by itself,
under words of its own. From it come the player's file, the check of a value there, the line that says what is wrong
with one, the pages of `halo2-settings.exe` and the first two tables of this page. To add one:

1. write its line, under `GROUP_VARIABLES`, or under `GROUP` for what every PC may need, and then in `PLAYERS` of
   `settings_test.py` too;
2. read it with `port_setting` (C) or `settings.get` (Python). `getenv` finds the file's value too, since the start
   puts it into the environment;
3. `python3 port/runtime/settings_test.py --write` puts it into this page.

Run `python3 port/runtime/settings_test.py` to check the names, this guide and the Python and shell readers.
Then test the C reader and writer as described in [Testing a setting](../runtime/docs/tests.md#testing-a-setting).
For Android settings, follow the app tests in [Adding a setting](../android/README.md#adding-a-setting).

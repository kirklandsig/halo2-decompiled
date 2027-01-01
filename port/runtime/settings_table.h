/* port/runtime/settings_table.h: the table of the port's settings, each once:
   all that a player may set, and most variables for work on the port. Some
   that one folder alone reads have no line here; port/docs/settings.md lists
   them. To add a setting, begin at "To add one" below. Three things are made
   from the table, so they cannot differ:

   - the settings file a player opens and changes, settings.txt, which the
     game writes at its first start (settings.c);
   - the check of each value in that file (settings.c);
   - the two tables of port/docs/settings.md, which port/runtime/settings_test.py
     --write puts there: the player's under "The player's settings", all others
     under
     "Variables for work on the port".

   What belongs in settings.txt: what a PC needs to be told and the console did
   not, so where the player's files are, a window or the full screen, which
   card, sound device, gamepad and network, the mouse, the keys and the log. The
   port shows and plays the game as the console did, so what changes its picture,
   its sound or its play normally belongs under GROUP_VARIABLES for tests.
   Six choices are open to players, each off until requested. The console
   itself offered a wide picture. Players can keep full material detail
   in split screen, use simpler models for one player or do both. They can
   aim with the mouse or by tilting a phone. As an experiment, three or
   four can play a campaign on one screen. How the finished
   picture lies in the window (HALO2_PORT_WINDOW_FIT) is a player's too: windows
   and displays have every shape, and it changes nothing in the game. So is
   which gamepad the game's pictures show (HALO2_PORT_GAMEPAD_KIND): nothing
   else changes with it.

   To add one:
   1. Add its line here, under GROUP_VARIABLES, or under GROUP for what a
      player may set. A name under GROUP must be in PLAYERS of
      settings_test.py too, or that test reports it.
   2. Read it in the code with port_setting (host_settings.h), or in Python
      with settings.get. The code has its own value for a setting that is not
      set. USUAL below does not reach the code: keep the two the same.
   3. Run settings_test.py --write.

   GROUP(title, folders)       a heading; the folders whose code reads what
                               is under it, for that page alone. Its settings
                               may stand in the file. These groups come first
   GROUP_VARIABLES(title, folders)
                               a heading of the variables for work on the
                               port. One of them in the file is a line that is
                               not read
   GROUP_OUTSIDE(title, folders)
                               the same, of names that are no choice for a
                               game: the log does not tell them. They come last
   ROW(words)                  what the settings that follow do: one row of
                               that page, one comment in the file. Words in
                               backquotes are values or names; the file
                               leaves the backquotes out. A name in quotation
                               marks is a heading in another page, which
                               port/docs/settings.md links to. Words for
                               several settings follow the order of their
                               names
   SETTING(name, takes, usual) one name; what values it takes; the one the
                               game uses by itself, which the file shows
                               after the name. "" where there is no one
                               value to show: the game works it out, or does
                               without

   TAKES is one or more of these with | between them. The words come first:
   the first form that fits counts, and file, folder and * fit any text.

     word         that word as it stands (0, 1, auto, check)
     1..16        a whole number between the two, both allowed; 1.. has no
                  upper end
     0.0..100.0   a number with or without a point
     8..64,1..    two of them, the second with its comma may be missing
     file folder  a name on the disk: "~/" at its start is the home folder
                  on Linux, and one that is no whole path is looked for
                  beside the settings file
     address      a network address of four numbers, 192.0.2.7
     addresses    up to 16 of them with commas between
     *            any text; the code that reads it says what it cannot use

   Under GROUP a range needs both its ends, and two numbers with a comma are
   not allowed: settings.c knows neither form (port_part_takes). It checks the
   values of the settings file alone, not those of the environment.

   Under a heading that says "All on" or "On unless said", a ROW tells what
   its settings do when they are on. Unless the ROW says otherwise, on is
   unset or 1, and 0, where it is among the values, turns a setting off.
   (`check`) after the words for a setting means that it takes that value too.

   The value `check` runs the faster and the plain way side by side and compares
   them, where the ROW says nothing else. A shape, in the ROWs on drawing, is
   the set of draw states that determines the shader and pipeline
   (port/graphics/graphics_shapes.h).

   Python reads this file too (port/runtime/settings.py): one call to a
   line, with nothing but plain texts in it. */

GROUP("Your files", "runtime, library, link")
ROW("the folder that holds your copy's `maps` folder, and beside that `bink`, the films' folder; it is only read. Or the image of your disc, which has to stay where it is. The start files find it themselves: they ask you and remember it")
SETTING("HALO2_PORT_DRIVE_D", "folder", "")
ROW("where your copy is the image of your disc, `1`: its files are copied once, 4 to 5 GB, into the folder `d` with the saves, and the game plays from those; `0`: it plays straight from the image; unset: the same, and the questions after you chose an image have the choice, `game files` beside the program among the places. A copy is better for an image on a slow drive or on one that you unplug")
SETTING("HALO2_PORT_COPY_IMAGE", "0|1", "")
ROW("the folder with your map packs, where the game plays straight from an image; unset: `d/content` with the saves")
SETTING("HALO2_PORT_CONTENT", "folder", "")
ROW("your copy's executable, where it is not `default.xbe` in that folder")
SETTING("HALO2_PORT_XBE", "file", "")
ROW("the folder for saves and the copies of the maps. In the settings file it moves those and not the file itself")
SETTING("HALO2_PORT_ROOT", "folder", "")
ROW("one of the console's drives in a folder of its own: `U` has the profiles and saved games, `Z` the copies of the maps; any other letter goes too")
SETTING("HALO2_PORT_DRIVE_U", "folder", "")
SETTING("HALO2_PORT_DRIVE_Z", "folder", "")

GROUP("The window and the graphics card", "window, graphics, runtime")
ROW("Start in full screen with `1` or in a window with `0`. Alt+Enter toggles full screen, and the other shortcut defaults to F11.")
SETTING("HALO2_PORT_WINDOW_FULLSCREEN", "0|1", "0")
ROW("`1`: the wide picture, 16:9, as on a console set to widescreen: a level shows more to the sides, its scenes have no black bars, and two players on one screen sit side by side. The menus, the letters and the films become a third wider. `0`: the normal picture, 4:3")
SETTING("HALO2_PORT_WIDESCREEN", "0|1", "0")
ROW("how the picture lies in the window or on the whole screen, `any`: in its own shape and as large as fits, with black bars where there is room left over; `whole`: the same, but only whole multiples of the frame, so that its dots stay even; `stretch`: over all of it, whatever its shape, so that no bars stay around the picture and things look wider or taller. The app for Android has `stretch` on its page Settings")
SETTING("HALO2_PORT_WINDOW_FIT", "any|whole|stretch", "any")
ROW("`1`: in split screen walls and surfaces are drawn in full detail far away too, and vehicles and machines have their light in every window, as with one player; costs a little speed (with three players 2 in a hundred more work for the pictures of a canyon in the campaign, and 11 where a great machine stood in all three windows). `0`: as on the console, where walls get flat and paler from some way off, and a machine can be one flat shape in the second window")
SETTING("HALO2_PORT_SPLIT_SCREEN_DETAIL", "0|1", "0")
ROW("`full` keeps the original detail for each player count. With one view, `three` uses the models for two or three players sharing a screen and `four` uses those for four. Both skip shadows and some small scenery. Your arms and weapons keep their detail. With `HALO2_PORT_SPLIT_SCREEN_DETAIL=1`, both choices keep the simpler models and draw materials in full detail even for one player. On Android, Simpler models selects `four` and may make play smoother on a slow phone.")
SETTING("HALO2_PORT_MODEL_DETAIL", "full|three|four", "full")
ROW("what draws, `vulkan`: the graphics card, which the start files ask for; `software`: the processor, many times slower")
SETTING("HALO2_PORT_GRAPHICS", "vulkan|software", "software")
ROW("which graphics card, by a part of its name, where the PC has more than one")
SETTING("HALO2_PORT_VULKAN_DEVICE", "*", "")
ROW("`1`: a lighter way of drawing for a small graphics chip with which the picture is jerky; a pixel may lie a step or two beside the exact one; `0`: the exact way; unset: the exact one, but the lighter one on a phone whose chip is one of Qualcomm's, works on fewer than 64 pixels at once or does not say. The app for Android has both on its page Settings")
SETTING("HALO2_PORT_VULKAN_LIGHT", "0|1", "")

GROUP("The sound device and the headset", "sound, online")
ROW("Use `off` for silence. The start files use `auto`. Choose `pulse` or `alsa` on Linux or `windows` on Windows to select a device interface.")
SETTING("HALO2_PORT_SOUND_OUTPUT", "auto|pulse|alsa|windows|off", "")
ROW("which device, for `alsa`")
SETTING("HALO2_PORT_SOUND_ALSA_DEVICE", "*", "")
ROW("who has a headset: controller ports from `0` to `3`, with commas between them; its two ends, `host` for the PC's own sound, or a file. To talk, set both ends to `host`: they belong to the lowest port named, or to `0`")
SETTING("PORT_ONLINE_HEADSET", "*", "")
SETTING("PORT_ONLINE_HEADSET_MICROPHONE", "host|file", "")
SETTING("PORT_ONLINE_HEADSET_EARPIECE", "host|file", "")

GROUP("The network", "online")
ROW("the one address of this PC that system link uses, such as `192.0.2.7`: for a PC on several networks at once (a VPN, two network cards, a virtual machine) that does not find the others, the one it has on their network; `off`: none; unset: all of its networks")
SETTING("PORT_ONLINE_ADDRESS", "off|address", "")
ROW("If a router or VPN blocks broadcasts, list the other PCs' IPv4 addresses (such as `203.0.113.11`), separated by commas, to replace the usual broadcast destinations. The game also contacts copies it heard from in the last ten minutes.")
SETTING("PORT_ONLINE_BROADCAST", "addresses", "")

GROUP("The mouse, the keys and the gamepads", "window, runtime")
ROW("Higher mouse speeds (0 to 100, for example `1.5`) turn the view faster. The game's look sensitivity also applies when the mouse acts as the right stick.")
SETTING("HALO2_PORT_WINDOW_MOUSE", "0.0..100.0", "1")
ROW("Multiply mouse sensitivity by `0.1` to `10` only while zoomed in, for example `0.5` to halve it in either mouse mode.")
SETTING("HALO2_PORT_WINDOW_MOUSE_ZOOM", "0.1..10.0", "1")
ROW("`1`: the mouse aims by itself, by an angle for each step of its motion: 20 steps are one degree at a mouse's speed of 1, and the look sensitivity in the game's menu does not count. The game then gives no help with the aim. `0`: the mouse stands for the right stick")
SETTING("HALO2_PORT_WINDOW_MOUSE_AIM", "0|1", "0")
ROW("the key for full screen, beside Alt+Enter (`none`: no key)")
SETTING("HALO2_PORT_WINDOW_FULLSCREEN_KEY", "*", "f11")
ROW("a key such as `f9` to log what draws the middle of the screen. Leave empty for no key.")
SETTING("HALO2_PORT_LOOK_KEY", "*", "")
ROW("pair a gamepad button or play action with a key, as in `leftweapon:mouseright, zoom:mouseright, grenade:g`. A button you name has just the keys you give it, and all else stays. The page beside the game has the names (`window/docs/controls.md`, \"Your own keys\"), and the log says which part it could not use. The second one is a file of such lines")
SETTING("HALO2_PORT_WINDOW_MAP", "*", "")
SETTING("HALO2_PORT_WINDOW_MAP_FILE", "file", "")
ROW("your own menu keys, written like `HALO2_PORT_WINDOW_MAP` without play actions. Leave this blank to keep your button bindings alongside the menu keys")
SETTING("HALO2_PORT_WINDOW_MENU_MAP", "*", "")
ROW("`first`: the keyboard and the first gamepad are one player's; unset: each is a player of its own")
SETTING("HALO2_PORT_WINDOW_PLAYER", "first", "")
ROW("`0`: no gamepad of the PC is looked for")
SETTING("HALO2_PORT_GAMEPADS", "0|1", "1")
ROW("`1`: X and Y the other way round; `0`: never; unset: as each kind of pad needs it")
SETTING("HALO2_PORT_GAMEPAD_SWAP_XY", "0|1", "")
ROW("the gamepad in the pictures of the sign-in screen and of the settings: `big`, the console's first one, or `slim`, its later one. Nothing else changes")
SETTING("HALO2_PORT_GAMEPAD_KIND", "big|slim", "big")
ROW("lines for a pad of another layout, in the form of SDL's list of game controllers; the same in a file")
SETTING("HALO2_PORT_GAMEPAD_MAP", "*", "")
SETTING("HALO2_PORT_GAMEPAD_MAP_FILE", "file", "")

GROUP("Aiming by tilting a phone", "android")
ROW("on a phone with a gyroscope, `always`: turning the phone turns the view by the same angle, beside touch or a gamepad; `zoomed`: only while the player is zoomed in; `off`: never, and the gyroscope stays off. The app's own page, Settings, goes before these four")
SETTING("HALO2_PORT_TILT_AIM", "off|always|zoomed", "off")
ROW("its speed, 0.1 to 10: at `1` the view turns as far as the phone, at `2` twice as far. Zoomed in, that is as much smaller as the picture is magnified")
SETTING("HALO2_PORT_TILT_AIM_SPEED", "0.1..10.0", "1")
ROW("`1`: left and right are swapped; the same for up and down. The look inversion in the game's menu does not count here")
SETTING("HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", "0|1", "0")
SETTING("HALO2_PORT_TILT_AIM_INVERT_VERTICAL", "0|1", "0")

GROUP("The campaign on one screen", "runtime")
ROW("Experimental: `3` or `4` players in a campaign on one screen; `2`: the original game. The levels are made for two. All begin together and come along where a script moves the first two, and the computer's friends know all of them. Where a level has machines for two alone, as in the seventh level's flight, three and four wait until one of the two gets out. In tests that kept some or all of them from harm, four have played the seventh to the tenth level, each to its end")
SETTING("HALO2_PORT_CAMPAIGN_PLAYERS", "2|3|4", "2")

GROUP("The log", "runtime")
ROW("`0`: no log on Linux, and no message windows on either system")
SETTING("HALO2_PORT_LOG", "0|1", "1")
ROW("how long the log may get, 1 to 2000 MB (`0`: no limit); past it the middle is left out")
SETTING("HALO2_PORT_LOG_MB", "0..2000", "8")

GROUP_VARIABLES("The window and the picture in it", "window, graphics")
ROW("the window's size in frames, 1 to 16; `auto`: the largest that fits, which the start files take")
SETTING("HALO2_PORT_WINDOW_SCALE", "auto|1..16", "1")
ROW("the picture where it is no whole multiple: `nearest`, `linear` (soft) or `sharp`")
SETTING("HALO2_PORT_WINDOW_FILTER", "nearest|linear|sharp", "nearest")
ROW("`1`: each frame waits for the display's refresh, against tearing")
SETTING("HALO2_PORT_WINDOW_VSYNC", "0|1", "0")
ROW("`1`: the frames a second in the window's title. The start files turn it on")
SETTING("HALO2_PORT_WINDOW_TITLE_RATE", "0|1", "0")
ROW("the processor's drawing threads, up to 32 (unset: by its number of processors; `1`: one beside the game's)")
SETTING("HALO2_PORT_RASTER_THREADS", "1..32", "")
ROW("where the processor draws, `1`: every second row of the scene is worked out and given to two (29% less work); `2`: every second column too (40% less). Menus, text and the display over the scene stay whole")
SETTING("HALO2_PORT_RASTER_HALF", "0|1|2", "0")
ROW("a texture seen at a slant is read several times along the slant; `0`: once")
SETTING("HALO2_PORT_PIXEL_SPREAD", "0|1", "1")
ROW("the file of what was drawn before, so that it is ready at the next start, or `0` for none (unset: `shapes.bin` with the saves); `1`: the first draw waits for all of it")
SETTING("HALO2_PORT_SHAPES", "0|file", "")
SETTING("HALO2_PORT_SHAPES_WAIT", "0|1", "0")
ROW("what a level draws is made ready behind its loading screen: the seconds that may take (`0`: it is not done, and only the other two kinds are made ready); how many shapes at most")
SETTING("HALO2_PORT_LEVEL_SHAPES", "0.0..600.0", "4")
SETTING("HALO2_PORT_LEVEL_SHAPES_MOST", "0..", "")
ROW("the shapes of the game's own passes (the menus' pictures, the glow, the fog, the sun, the scopes), made ready at the start: `0` none, `1` the usual ones, `2` all (unset: `2` on a graphics card, else `1`)")
SETTING("HALO2_PORT_OWN_SHAPES", "0|1|2", "")
ROW("`0`: the graphics driver's finished code is not kept. Unset: a file, `driver-code.bin`, and a folder, `driver-code`, with the saves keep it, 288 MB at most, so that a start has less to make; both may be deleted at any time")
SETTING("HALO2_PORT_DRIVER_CODE", "0|1", "1")

GROUP_VARIABLES("The sound", "sound")
ROW("`6`: six speakers; `2`: two; `auto`: as many as the PC says it has when the game starts. A change while it plays counts from the next start on")
SETTING("HALO2_PORT_SOUND_CHANNELS", "auto|2|6", "auto")
ROW("how much sound waits ahead, 40 to 10,000 milliseconds; more keeps it whole on a busy PC, and later")
SETTING("HALO2_PORT_SOUND_QUEUE_MS", "40..10000", "200")

GROUP_VARIABLES("The pointer and the walk key", "window")
ROW("`0`: the pointer is never held by the window")
SETTING("HALO2_PORT_WINDOW_CAPTURE", "0|1", "1")
ROW("the walk key's part of the stick's way, above 0 and up to 1")
SETTING("HALO2_PORT_WINDOW_WALK", "0.001..1.0", "0.5")

GROUP_VARIABLES("The network, but for a build with --no-online-native", "online")
ROW("added to the game's ports; two copies on one PC need two")
SETTING("PORT_ONLINE_PORT_BASE", "0..64529", "30000")

GROUP_VARIABLES("What the console's own menus would have set", "runtime")
ROW("the game's language: 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese; unset: the PC's own")
SETTING("HALO2_PORT_LANGUAGE", "1..9", "")
ROW("the television standard (3: 50 Hz), the video flags as bits (8 progressive, 0x40 60 Hz on the 50 Hz standard), the region (1 North America, 2 Japan, 4 the rest of the world, 0x80000000 manufacturing), the text a title is launched with, `1` to sign in at the start")
SETTING("HALO2_PORT_VIDEO_STANDARD", "0..", "1")
SETTING("HALO2_PORT_VIDEO_FLAGS", "*", "0")
SETTING("HALO2_PORT_GAME_REGION", "1|2|4|0x80000000", "1")
SETTING("HALO2_PORT_LAUNCH_DATA", "*", "")
SETTING("HALO2_PORT_AUTO_LOGON", "0|1", "0")

GROUP_VARIABLES("The window and the program", "window, runtime")
ROW("`now`: the closed window ends the game at once. Unset: a campaign level played alone, or a game with other PCs, is left first, so that the level is saved at its last checkpoint and the others are told; closed once more, it ends at once")
SETTING("HALO2_PORT_WINDOW_CLOSE", "now", "")
ROW("`1`: a window, which the start files ask for; without it nothing is shown and only a gamepad plays")
SETTING("HALO2_PORT_WINDOW", "0|1", "0")
ROW("`1`: with no window to open the game says why and ends (status 4); `0`: it goes on; unset: `1` where nobody reads its lines")
SETTING("HALO2_PORT_WINDOW_NEEDED", "0|1", "")
ROW("the game has 4 GB of addresses, as every 32-bit program, and leaves the level in good order before they run out: the MB that must still fit in one piece, and after a comma the MB held back for the way out (`0`: no such watch)")
SETTING("HALO2_PORT_WINDOW_ROOM", "0..2048,0..2048", "48,48")
ROW("how the window draws; on Linux another file for the window library, and that library's video driver")
SETTING("HALO2_PORT_WINDOW_RENDERER", "auto|accelerated|software|surface", "auto")
SETTING("HALO2_PORT_WINDOW_LIBRARY", "*", "")
SETTING("HALO2_PORT_WINDOW_DRIVER", "*", "")
ROW("on Windows, `0`: the window has no thread of its own, so the game stands still while its title bar is held")
SETTING("HALO2_PORT_WINDOW_THREAD", "0|1", "1")
ROW("for tests: counts every so many frames; a file that says whether the window opened; keys and mouse from a file, and that file read on as it grows")
SETTING("HALO2_PORT_WINDOW_COUNTS", "0..", "0")
SETTING("HALO2_PORT_WINDOW_STATE_FILE", "file", "")
SETTING("HALO2_PORT_WINDOW_KEY_SCRIPT", "file", "")
SETTING("HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW", "0|1", "0")
ROW("`1`: the copy of the menu's map stays from start to start, for test runs that start the game many times; its map then runs behind the opening film, and the title and the music still wait for the film's end")
SETTING("HALO2_PORT_KEEP_COPIES", "0|1", "0")
ROW("`0`: no mending of the game's misaligned moves; `0`: no stack of its own for a stack overflow's report (Linux)")
SETTING("HALO2_PORT_SSE_FIXUP", "0|1", "1")
SETTING("HALO2_PORT_FAULT_STACK", "0|1", "1")
ROW("`table`: the approximate `1 / sqrt(x)` and `1 / x` from the port's tables and not from the processor's instructions, the same on every PC (\"Host differences\")")
SETTING("HALO2_PORT_RECIPROCAL", "table", "")
ROW("Windows: the program ends itself after so many seconds, with status 5")
SETTING("HALO2_PORT_WINDOWS_SECONDS", "0..", "0")
ROW("Windows, for finding faults: how much of each thread's stack a report shows; a file that, when it appears, has every thread's place written; `1`: a line for each thread as it starts and ends")
SETTING("HALO2_PORT_WINDOWS_STACK_WORDS", "0..4096", "256")
SETTING("HALO2_PORT_WINDOWS_PLACES_FILE", "file", "")
SETTING("HALO2_PORT_WINDOWS_NEW_THREADS", "0|1", "0")
ROW("`1`: the game stops at the first place its source says is never reached")
SETTING("HALO2_PORT_ASSUME_STOP", "0|1", "0")

GROUP_VARIABLES("Gamepads, sound and network in tests", "runtime, sound, online")
ROW("where Linux's devices are looked for; another library in the place of Windows's")
SETTING("HALO2_PORT_INPUT_DIR", "folder", "/dev/input")
SETTING("HALO2_PORT_GAMEPAD_LIBRARY", "*", "")
ROW("a file of timed presses; `1`: lines added to it while the game runs count too")
SETTING("HALO2_PORT_GAMEPAD_SCRIPT", "file", "")
SETTING("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW", "0|1", "0")
ROW("a wave file that gets the sound, in the speakers' place")
SETTING("HALO2_PORT_SOUND_WAV", "file", "")
ROW("how often the sound is worked out, 1 to 1,000 ms (`0`: only as the game asks); `0`: the PC's sound clock is not followed")
SETTING("HALO2_PORT_SOUND_TICK_MS", "0..1000", "10")
SETTING("HALO2_PORT_SOUND_FOLLOW", "0|1", "1")
ROW("another file for the music's decoder, or for the system's sound library")
SETTING("HALO2_PORT_SOUND_MUSIC_LIBRARY", "*", "")
SETTING("HALO2_PORT_SOUND_PULSE_LIBRARY", "*", "")
SETTING("HALO2_PORT_SOUND_ALSA_LIBRARY", "*", "")
SETTING("HALO2_PORT_SOUND_WINDOWS_LIBRARY", "*", "")
SETTING("HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY", "*", "")
ROW("Android only. The app sets this to `1` for System Link on local Wi-Fi or a hotspot. At `0` the game opens no sockets")
SETTING("PORT_ONLINE_WIFI", "0|1", "0")
ROW("the other copies' ports, for copies on one PC")
SETTING("PORT_ONLINE_LINK_BASES", "*", "")
ROW("for tests: the library that the headset's sound goes through, in the place of the system's; `on`: the headset talks all the time; the names of the accounts on this PC, with commas; `DELAY,JITTER,LOSS` of a worse link; `1`: lines on the calls to the online service; `1`: a line for each datagram; a file of presses for the menus")
SETTING("PORT_ONLINE_HEADSET_LIBRARY", "*", "")
SETTING("PORT_ONLINE_HEADSET_TALK", "*", "")
SETTING("PORT_ONLINE_ACCOUNTS", "*", "")
SETTING("PORT_ONLINE_LAG", "*", "")
SETTING("PORT_ONLINE_TRACE", "0|1", "0")
SETTING("PORT_ONLINE_TRACE_PACKETS", "0|1", "0")
SETTING("PORT_ONLINE_MENU_PAD", "file", "")

GROUP_VARIABLES("Long runs and pictures", "graphics")
ROW("`N`: one frame in N is drawn; `10s`: one every ten seconds. The game itself runs on, so a run nobody watches gets further")
SETTING("HALO2_PORT_DRAW_FRAMES", "*", "")
ROW("whether a visibility test's answer is waited for: `0` never, `1` always; unset: only where every frame is drawn")
SETTING("HALO2_PORT_VISIBILITY_WAIT", "0|1", "")
ROW("a picture file of the frames, with notes beside it; that frame alone; the seconds between two")
SETTING("HALO2_PORT_FRAME_FILE", "file", "")
SETTING("HALO2_PORT_FRAME_NUMBER", "0..", "0")
SETTING("HALO2_PORT_FRAME_FILE_SECONDS", "0.0..86400.0", "1")
ROW("the notes alone; `0`: written while the frame waits; `0`: copied after a wait for the queued draws (`check`); the frame as the window got it")
SETTING("HALO2_PORT_FRAME_NOTES", "0|1", "0")
SETTING("HALO2_PORT_FRAME_FILE_THREAD", "0|1", "1")
SETTING("HALO2_PORT_FRAME_FILE_QUEUE", "0|1|check", "1")
SETTING("HALO2_PORT_WINDOW_FRAME_FILE", "file", "")
ROW("files of measurements: each frame's time by parts; the processor's draws by shape; the visibility tests; the words the game writes to the graphics unit itself")
SETTING("HALO2_PORT_GRAPHICS_TIMES", "file", "")
SETTING("HALO2_PORT_RASTER_CENSUS", "file", "")
SETTING("HALO2_PORT_VISIBILITY_LOG", "file", "")
SETTING("HALO2_PORT_PUSH_RECORD", "file", "")
ROW("what the game set and the device did not carry out, with the draws made under it: a file, or `1` for the standard error, written at the end of a run; and to a file anew every so many draws (`0`: at the end alone)")
SETTING("HALO2_PORT_PASSED_OVER", "1|file", "")
SETTING("HALO2_PORT_PASSED_OVER_EVERY", "0..", "1000000")
ROW("with Vulkan, `1`: both ways draw everything and each frame is compared")
SETTING("HALO2_PORT_GRAPHICS_CHECK", "0|1", "0")

GROUP_VARIABLES("A trial", "graphics")
ROW("`1`: the vertices and the drawing for the card run on a second thread beside the game. Two tests of it: `late`, none of it before the game's thread waits for it; `check`, whether the game writes over what a waiting draw needs")
SETTING("HALO2_PORT_SECOND_THREAD", "0|1|late|check", "0")
ROW("On Linux and Android, `1` asks the game and its optional drawing thread to use only the fast cores if at least two are fast and some are slower. The port checks core kinds first, then capacity, then maximum clock speed.")
SETTING("HALO2_PORT_FAST_CORES", "0|1", "0")
ROW("On Android, `1` lets the graphics chip show the finished picture without copying it through the processor.")
SETTING("HALO2_PORT_WINDOW_DIRECT", "0|1", "0")

GROUP_VARIABLES("The graphics card's memory", "graphics")
ROW("the seconds a wait for the card may take before it counts as lost (unset 20, 120 where the processor draws; `0`: no limit)")
SETTING("HALO2_PORT_VULKAN_WAIT", "0..", "")
ROW("`0`: a card that was lost is not opened again; the processor draws from there on")
SETTING("HALO2_PORT_VULKAN_AGAIN", "0|1", "1")
ROW("`1`: one pipeline for each material; `0`: one for each state it is drawn in (unset: `1` where the processor draws)")
SETTING("HALO2_PORT_VULKAN_OPEN_SHAPES", "0|1", "")
ROW("how many pipelines are kept, and after a comma for how many seconds an unused one is (unset 2,048 and 20, fewer where the processor draws; `0`: all are)")
SETTING("HALO2_PORT_VULKAN_PIPELINES", "0..,0..", "")
ROW("how many textures are kept on the card, 8 to 1,024, and after a comma how many megabytes of them (unset 1,024 and 768)")
SETTING("HALO2_PORT_VULKAN_TEXTURE_ROOM", "8..1024,1..", "")
ROW("`0`: a texture let go waits for the frame the card is at, also when its last draw is long finished")
SETTING("HALO2_PORT_VULKAN_TEXTURE_UNREAD", "0|1", "1")
ROW("`0`: the triangles' corners stay in the PC's memory, also where the card has room the processor can write to")
SETTING("HALO2_PORT_VULKAN_CARD_WRITES", "0|1", "1")
ROW("in the lighter way of drawing, `own` gives each triangle its own corners, `shared` uses an index buffer and `chip` lets the graphics chip finish the corners without an index buffer. The default is `shared` on computers and on phones with Mali design 9 or later, `own` on other phones")
SETTING("HALO2_PORT_VULKAN_CORNERS", "own|shared|chip", "")
ROW("`0`: each of the game's busy tests looks through every kept texture; `1`: only when one may lie in the memory asked about")
SETTING("HALO2_PORT_BUSY_PAGES", "0|1", "1")

GROUP_VARIABLES("Finding a fault: the vertices, both ways. All on; none changes a pixel", "graphics")
ROW("a vertex program decoded once (`check`), run as machine code (`check`), its indexed constants in that code")
SETTING("HALO2_PORT_VERTEX_PLAN", "0|1|check", "1")
SETTING("HALO2_PORT_VERTEX_CODE", "0|1|check", "1")
SETTING("HALO2_PORT_VERTEX_INDEXED", "0|1", "1")
ROW("vertices run in blocks; a block's size, a multiple of 4 up to 16; an index's vertex run once a draw")
SETTING("HALO2_PORT_VERTEX_FOUR", "0|1", "1")
SETTING("HALO2_PORT_VERTEX_BLOCK", "4|8|12|16", "16")
SETTING("HALO2_PORT_VERTEX_REUSE", "0|1", "1")
ROW("the vertex streams' layout worked out once a draw; read four vertices at a time (`check` for both)")
SETTING("HALO2_PORT_STREAM_PLAN", "0|1|check", "1")
SETTING("HALO2_PORT_STREAM_ROWS", "0|1|check", "1")
ROW("triangles outside the picture left out; a draw's triangles named by their corners, not written out (`check`); a lock waits only for the draws on its own memory (`check`); copies of swizzled targets queued (`check`; `open`: the copy back is not)")
SETTING("HALO2_PORT_OUTSIDE", "0|1", "1")
SETTING("HALO2_PORT_PLACES", "0|1|check", "1")
SETTING("HALO2_PORT_RESOURCE_WAITS", "0|1|check", "1")
SETTING("HALO2_PORT_SWIZZLED_QUEUE", "0|1|check|open", "1")

GROUP_VARIABLES("Finding a fault: the processor's drawing. All on; none changes a pixel", "graphics, speed")
ROW("draws queued behind the game (`notes`: with counts; `check`); drawn in bands, several at once (`check`: what each reads compared); set up by any free thread; clears and copies queued too")
SETTING("HALO2_PORT_RASTER_QUEUE", "0|1|notes|check", "1")
SETTING("HALO2_PORT_RASTER_PIPE", "1|check", "1")
SETTING("HALO2_PORT_RASTER_AHEAD", "0|1", "1")
SETTING("HALO2_PORT_RASTER_CLEAR", "0|1", "1")
ROW("fewer waits between draws: for a pass that reads the draw before it; for a visibility test (`check`)")
SETTING("HALO2_PORT_RASTER_PASSES", "0|1", "1")
SETTING("HALO2_PORT_RASTER_VISIBILITY", "0|1|check", "1")
ROW("only the state a draw reads is copied (`check`); like draws after one another joined")
SETTING("HALO2_PORT_RASTER_KEEP", "0|1|check", "1")
SETTING("HALO2_PORT_RASTER_JOIN", "0|1", "1")
ROW("a triangle set up only when a pixel of it is seen; the cheaper set-up (`check`); the cheaper walk through a band (`check`)")
SETTING("HALO2_PORT_RASTER_LATE", "0|1", "1")
SETTING("HALO2_PORT_RASTER_SETUP", "0|1|check", "1")
SETTING("HALO2_PORT_RASTER_BAND", "0|1|check", "1")
ROW("hidden blocks of eight by eight pixels passed over: unset, where nobody reads the counts of hidden pixels; `1` always; `check`")
SETTING("HALO2_PORT_RASTER_COARSE", "0|1|check", "")
ROW("a triangle of one color worked out once")
SETTING("HALO2_PORT_RASTER_STILL", "0|1", "1")
ROW("the counts of hidden triangles and of texels not read for pixels that stay as they are: unset, with a frame file; `1` always; `0` never")
SETTING("HALO2_PORT_RASTER_COUNTS", "0|1", "")
ROW("the number of threads follows how busy the PC is and whether the game's thread sleeps (`shake`: a test); draws under way at once, 8 to 128")
SETTING("HALO2_PORT_RASTER_FOLLOW", "0|1|shake", "1")
SETTING("HALO2_PORT_RASTER_FLIGHT", "8..128", "64")
ROW("for measuring: the draws a thread takes from a band; how many times it looks before it sleeps; each band made late by so many microseconds")
SETTING("HALO2_PORT_RASTER_PIPE_TAKE", "0..", "0")
SETTING("HALO2_PORT_RASTER_PIPE_SPIN", "0..", "1000")
SETTING("HALO2_PORT_RASTER_DELAY", "0..1000000", "0")
ROW("a pixel program compiled once (`check`); its combiners as machine code, as a list of steps where the processor is no x86 or at `0` (`check`); four pixels at once; eight at once where the processor can (`4`: four; `halves`: in two registers of four; `check`, `check4`, `checkhalves`; not together with `HALO2_PORT_RASTER_BAND` at `check`)")
SETTING("HALO2_PORT_PIXEL_PLAN", "0|1|check", "1")
SETTING("HALO2_PORT_PIXEL_CODE", "0|1|check", "1")
SETTING("HALO2_PORT_PIXEL_SPAN", "0|1", "1")
SETTING("HALO2_PORT_PIXEL_WIDE", "0|1|4|halves|check|check4|checkhalves", "1")
ROW("a texture's levels worked out once (`check`); levels kept unpacked, up to 128 MB (`check`)")
SETTING("HALO2_PORT_PIXEL_LEVELS", "0|1|check", "1")
SETTING("HALO2_PORT_PIXEL_KEPT", "0|1|check", "1")
ROW("shorter ways for passes that step a texel a pixel, textures of one color, compressed blocks")
SETTING("HALO2_PORT_PIXEL_EVEN", "0|1", "1")
SETTING("HALO2_PORT_PIXEL_ALIKE", "0|1", "1")
SETTING("HALO2_PORT_PIXEL_DECODE", "0|1", "1")

GROUP_VARIABLES("Finding a fault: the Vulkan drawing. On unless said; none changes a pixel", "graphics")
ROW("a texel kept with its three neighbors; a draw's texture states written into its shader; textures kept as bytes (unset: `1` on a card, `0` where the processor draws)")
SETTING("HALO2_PORT_VULKAN_TEXTURE_FOURS", "0|1", "1")
SETTING("HALO2_PORT_VULKAN_FIXED_STATE", "0|1", "1")
SETTING("HALO2_PORT_VULKAN_TEXTURE_BYTES", "0|1", "")
ROW("the shaders' steps: a triangle's numbers read once for a group of pixels")
SETTING("HALO2_PORT_VULKAN_FIRST_LANE", "0|1", "1")
ROW("hidden pixels are left out before their shader runs")
SETTING("HALO2_PORT_VULKAN_DEPTH_READ", "0|1", "1")
ROW("`1`: the card blends by its own rules (the picture may differ)")
SETTING("HALO2_PORT_VULKAN_HOST_BLEND", "1", "")
ROW("the tests' own: the buffers that draws are written into in turn, `1`: a part for each command buffer, `0`: one part for both (unset: `1` on a card, `0` where the processor draws); the most bytes in a part of the corners' buffer")
SETTING("HALO2_PORT_VULKAN_RING_PARTS", "0|1", "")
SETTING("HALO2_PORT_VULKAN_RING_ROOM", "0..", "")

GROUP_VARIABLES("Finding a fault: the depth of a surface's layers", "graphics")
ROW("the steps of the depth buffer that a surface's later layers are laid nearer than it, say `200`: for a card that leaves parts of them out, as it does not find equal depths equal. A layer may then show through what lies that close before it. Unset: the port tries the card, where it may need them, and chooses the steps; `0`: never")
SETTING("HALO2_PORT_LAYERS_NEARER", "0..", "")

GROUP_OUTSIDE("The program's own notes, and the tools", "runtime, compat, winplay")
ROW("another settings file; `0`: none is read or written. The program names its own here for a program that it starts, where the file moves the saves")
SETTING("HALO2_PORT_SETTINGS_FILE", "0|file", "")
ROW("the names of settings that a player's start chose, and not the player, so that the settings file goes before them")
SETTING("HALO2_PORT_FILE_FIRST", "*", "")
ROW("`play.cmd`'s two notes to the program: which build it is of; what was dropped on it")
SETTING("HALO2_PORT_START_FILE", "*", "")
SETTING("HALO2_PORT_DROPPED", "*", "")
ROW("set to anything: the program looks at your files, says what is wrong with them and ends before the game, with status 1 when something was")
SETTING("HALO2_PORT_DATA_CHECK", "*", "")
ROW("not to be set: the program's own note to itself when it starts again")
SETTING("HALO2_PORT_START_AGAIN", "*", "")
ROW("for `probe.py` and `link.py`: `1`, or a list of `bool`, `call`, `float`, `stack` (\"The type checks\")")
SETTING("HALO2_PORT_TYPE_CHECKS", "*", "")
ROW("for `winplay/`: the folder of its own Wine prefix")
SETTING("HALO2_PORT_WINPLAY_PREFIX", "folder", "")
ROW("for the tests of the two PC checks: stand-ins for parts of the PC. The text such a check leaves says so")
SETTING("PORT_PC_CHECK_GRAPHICS", "*", "")
SETTING("PORT_PC_CHECK_NETWORK", "*", "")
SETTING("PORT_PC_CHECK_SECONDS", "*", "")
SETTING("PORT_PC_CHECK_REGISTRY", "*", "")
SETTING("PORT_PC_CHECK_PC", "*", "")
SETTING("PORT_PC_CHECK_CARD", "*", "")
SETTING("PORT_PC_CHECK_MARK", "*", "")
SETTING("PORT_PC_CHECK_SITS", "*", "")
SETTING("PORT_PC_CHECK_ROOT", "*", "")
SETTING("PORT_PC_CHECK_NAME", "*", "")

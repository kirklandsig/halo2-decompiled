<!-- port/window: what the port's window does. First what a player sets and
     sees, then how it is built, then its tests and what a person has to
     look at. Everything here is true of the files as they are. -->

# The port's window

`port/window/` puts the game's frames in a window on the host's display and
takes the keyboard and mouse as a gamepad. It is **off by default**: without
`HALO2_PORT_WINDOW=1` no window opens and no window library is loaded, and the frames
go to the frame file alone (`port/graphics/README.md`).

Contents: what a player starts ("One command", "Whether the window opened",
"Which graphics card draws", "Kept between runs", "On a Windows PC"), plays with
("The controls", "The map", "The picture" and the parts after it) and leaves by
("Closed in a campaign level"); what the window does beside that; how it is
built; its calls; its tests; ten minutes for a person at a real PC.

## One command: the game in a window

    python3 port/window/demo.py --data /path/to/copy --xbe /path/to/executable

from the top of the tree, in a terminal of a desktop session, with your own copy
of the game's data: `--data` names the folder that holds the game's `maps` folder
(`HALO2_PORT_DRIVE_D` works too), `--xbe` your copy of the game's executable,
which is only read (`HALO2_PORT_XBE`, or `default.xbe` beside `maps`). Without
the executable the menus play, and a level ends at its first physics step. The
disc's films are in its folder `bink`, which goes beside `maps` too; without it the
game leaves them out.

`demo.py` builds the whole game (some minutes the first time, then only what
changed), says before that whether a window can open and what will draw, and
runs the game until you end it, in a window at the largest whole scale that fits
the display. At the end it says how the run ended and prints the window's own
lines. What it finds wrong with the copy of the data (a map file missing or cut
short) is said at once and again after the run.

| Option | What it does |
| --- | --- |
| `--scale N`, `--fullscreen` | the window's size, or full screen from the start |
| `--mouse S`, `--walk PART`, `--map-file FILE` | the mouse's sensitivity, the walk key's part of the stick, a map of your own |
| `--filter nearest\|linear\|sharp`, `--vsync`, `--renderer ...` | how the picture is drawn ("Sharp or smooth pixels", "Waiting for the display's refresh", "Two ways to draw") |
| `--no-sound`; `--sound auto\|pulse\|alsa\|windows`, `--sound-queue MS` | silent; which way the sound takes, which is on without either, but with a `--driver` that shows nothing; the queue is the output's own where none is given (`port/sound/README.md`) |
| `--card NAME`, `--cards`, `--graphics software` | which graphics device draws; the list of them; the path without one |
| `--root DIR`, `--fresh` | where the console's drives are kept; a blank console that is emptied afterwards |
| `--seconds N` | ends the run after so long (unset: a day, so when you end it; an hour with a driver that shows nothing) |
| `--title-rate` | the frame rate in the title |
| `--controls`, `--dry-run`, `--frames LOG` | print the controls; what would run; the table of an earlier run's frames; and stop |
| `--windows-folder DIR`, `--film-decoder DIR` | the game for a Windows PC in a folder ("On a Windows PC"); with the films' decoder beside the program, from the folder `port/library/film_decoder_build.sh` made |
| `--build-name TEXT` | with `--windows-folder`: this build's name, such as "test build 5". The window's title, the first line of `log.txt` and the program's details say it, and `play.cmd` does not start a program that is another build's |
| `--driver dummy` | a check that shows nothing anywhere |
| `--unoptimised`, `--tag TAG`, `--no-stand-ins`, and more for `port/link.py` after `--` | for work on the port |

It opens a real window on the display it finds and refuses to start where there is
none. Ctrl+C in the terminal ends the run as closing the window does. It takes
a scripted gamepad, the frame file and, in a silent run, the sound's switches
out of the run's environment; every other setting passes through.

After the run comes a table with a row for every 100 frames (when, the frames a
second, the share of pixels that are not black, a checksum of the colours) and the
stretches of black, still and moving pictures it makes, so that the log alone
shows where the game was. The whole table is in `frames.tsv` beside the log.

## Whether the window opened

The port is a 32-bit program, so its window needs the 32-bit form of the
open-source SDL library, version 2 (`libSDL2-2.0.so.0` for 32-bit x86), which many
64-bit desktops lack.

- **Before the build** `demo.py` looks for it as the system's loader would, reads
  each file's kind, and refuses the run (exit 2) where there is none, with the line
  that installs it on Debian, Ubuntu and Fedora. `HALO2_PORT_WINDOW_LIBRARY`
  names a file of your own.
- **While the game runs** the window writes one line to the file named by
  `HALO2_PORT_WINDOW_STATE_FILE` at the game's first frame: `open: ` and the
  opening line, or `none: ` and the reason. `demo.py` reads it, says `the window
  is open: ...`, or ends the run with the reason and what to do (exit 4).

A game started by hand writes the same words on its standard error. With no window
the runtime ends the game with a message for the player and status 4 where nobody
reads the program's lines, and goes on without a window where somebody does;
`HALO2_PORT_WINDOW_NEEDED` (`1`, `0`) decides it for both ("No window to open" in
`port/runtime/README.md`). A window that opened where nobody can see it is such a
case too: with no display the library falls back to a driver that draws into
memory. A run that asks for such a driver (`SDL_VIDEODRIVER`,
`HALO2_PORT_WINDOW_DRIVER`) has it.

## Which graphics card draws

A 32-bit program reaches a graphics card only through the 32-bit form of its Vulkan
driver. Without one the port still runs, but the processor draws every frame.

`demo.py` builds a small 32-bit program (`host/vulkan_devices.c`) that asks what the
game will get, and says before the build:

- what draws the game: the device's name and whether it is a card, one in the
  processor's package, or a software driver;
- with no card to draw on: the cards this PC has, which of their drivers are here in
  the 64-bit form alone, and the 32-bit packages to install;
- with two cards: it takes one of its own before the one in the processor's package.

`--card NAME` (or `HALO2_PORT_VULKAN_DEVICE`) takes a device by a part of its name; a
name that no device has is refused before the build. `--cards` prints the list.
After the run `demo.py` repeats the graphics device's own line on what drew.

## Kept between runs

The console's writable drives (profile, settings, saved games, the game's cache; up
to about 1.5 GB) are kept in `build/port/window-drives`, or in `--root DIR`. The
lines at the start and the end say what is in it. `--fresh` starts from nothing and
leaves the kept folder alone; to start over for good, delete the folder.

- One run at a time: a second one on the same folder is refused, also when the first
  is a game whose `demo.py` is gone.
- The game itself writes its preferences only once a row of the main menu has been
  chosen. A run that ends before that leaves the cache's record as it was, so the
  next start copies the maps again.
- A Windows program run under Wine from here uses the same folder.

## On a Windows PC

The folder for a player is `port/link/player_folder.py`'s (`port/link/README.md`), which takes its start file from here.
For work on the window

    python3 port/window/demo.py --windows-folder DIR

builds the Windows program on Linux and puts these files in DIR, to copy to the PC:

| File | What it is |
| --- | --- |
| `halo2-port.exe` | the game; it needs only what every Windows has |
| `play.cmd` | the start file |
| `how-to-play.txt` | the guide: the data, the drives, the picture, the sound, the controls, how to leave |
| `check-pc.exe` | started first: what this PC lacks for the game |
| `make-report.cmd` | makes `report.txt`, the one file to send with a request for help |
| `by-hand.txt` | what to look at by eye |
| `recomplauncher.json` | how RecompLauncher installs and starts the folder |
| `avcodec-N.dll`, `avutil-M.dll`, `film-decoder-licence.txt`, `film-decoder.txt` | only with `--film-decoder DIR`: the decoder of the game's films, its licence and the note of how it was built, copied from DIR. Without them the PC passes the films over (`port/library/README.md`, "Movies") |

In a tree that has `port/link/player_folder.py`, that script makes DIR instead, from the same
build with networking: its start file asks for the player's copy by itself, and its page stands
in for `how-to-play.txt` (`port/link/README.md`).

There, drag the folder that holds `maps` onto `play.cmd`, or put the files beside
`maps` and start `play.cmd` with a double click. Every level also needs your copy of
the game's executable as `default.xbe` beside `maps`, and the films are read from
`bink` beside it. DIR holds none of the game's data.

`play.cmd` sets what `demo.py` sets here, with the options given beside
`--windows-folder`, each only where the PC's environment has none. It

- keeps the drives in `drives` beside itself;
- looks at the data's folder first, says what is wrong with it and waits for a key;
- says when the PC has no Vulkan loader for 32-bit programs, and what brings one;
- keeps the game's words in `log.txt`, and those of the game before in
  `log-before.txt`;
- says at the end how the game ended, what drew it, whether its music had a
  decoder, and after an end that was not the player's which file to send, and where;
- has words for the program's status where a player can do something about it. 5 is
  Windows's own for a program that was not let start, mostly by a virus scanner, and
  the program's for a time that is up (`HALO2_PORT_WINDOWS_SECONDS`): it tells the two
  apart by that setting;
- turns the sound on. `HALO2_PORT_SOUND_OUTPUT=off`, set before it, or a folder made
  with `--no-sound` leaves the game silent;
- refuses a second game on the same folder while one runs;
- takes folder names with signs that the command interpreter reads (`&`, `%`, `^`,
  `,`, `;`, `=`, `!` and brackets). Typed at a prompt such a name needs quotation
  marks. It cannot start from a folder whose own name has a variable's name between
  two percent signs.

`recomplauncher.json` beside it (kept at the top of this repository) tells
[RecompLauncher](https://recomplauncher.com) how to install the folder: it takes the
player's disc image or folder into `game`, starts `play.cmd` on that with the drives in
the launcher's own data folder, and backs up the saves (`u:`) and the preferences. With
`RECOMPLAUNCHER` set, `play.cmd` waits for no key. The file is checked against the
launcher's published format; nobody has started the port from the launcher yet.

`demo.py ... -- --windows --windows-run N` runs the Windows program here under Wine
for N seconds (with `--windows-desktop` on a desktop of Wine's own that shows
nothing); the Linux program is then built and not run, unless `--seconds` asks for it.

## The controls

| Press | The gamepad's | In the game's own layout |
| --- | --- | --- |
| W, A, S, D | left stick | move (at full speed) |
| left Shift, held with them | left stick, half way | walk |
| mouse; I, J, K, L | right stick | look |
| left mouse button | right trigger | fire |
| right mouse button | left trigger | throw a grenade; with a weapon in each hand, fire the left one |
| space, Enter | A | jump; choose in a menu |
| Q, Backspace | B | strike; go back in a menu |
| E, R | X | reload; held (from about a fifth of a second on), change the weapon in the hand for the one on the ground, get in or out, use |
| 1, a notch of the mouse wheel | Y | the other weapon carried; 1 held, take the one on the ground into the left hand |
| G | black | the other kind of grenade |
| F | white | the light, in the campaign |
| left Control, C | left stick pressed | crouch, while held |
| middle mouse button, Z | right stick pressed | zoom, and back |
| arrow keys | the pad's directions | move through a menu; held, another step every quarter of a second (in a menu of two choices the second step leads back to the first) |
| Escape | start | the pause screen |
| Tab | back | the scores of a shared game, while held |
| F11, Alt+Enter | none: the window's own | full screen on and off |

The game knows only its gamepad. Its hints on the screen show the gamepad's buttons (for a
held X hold E, for a held Y hold 1), and a layout changed on its settings screen moves the
keys with the buttons. With a weapon in each hand a short press of 1 puts the left one down.
The letters are a US keyboard's and stand for places: W is the key marked Z on a French
keyboard.

The mouse is held in the window while the window has the focus. Alt+Tab frees it, and
a click in the window takes it again; that click fires nothing. The first 1,000 pixels
a second of motion are the right stick's whole way; `HALO2_PORT_WINDOW_MOUSE` sets
another speed, and the game's own look sensitivity applies on top. With
`HALO2_PORT_WINDOW_MOUSE_AIM=1` the mouse is no stick and turns the view itself
("Aiming with the mouse itself").

The keyboard is a player of its own, in the lowest free port. The window opens before
the game asks for its gamepads, so that is player one, and the first gamepad is player
two, plugged in before the start or later. With `HALO2_PORT_WINDOW_PLAYER=first` the
keyboard and the first gamepad are one player: the game reads both. With four gamepads
plugged in it is the same for the fourth: it finds the three other ports taken and shares
the keyboard's (`port_gamepad_lend`). When the game asks for a gamepad that was pulled out, a key, a button or the wheel answers; the mouse moved alone,
as on a desk that is bumped, does not.

With another program in front the game goes on, as the console would, and nothing the
player does there reaches it. The keys and buttons are let go, the mouse is free, and the
window tells the runtime that the player is away from the gamepads (`port_gamepad_away`,
where the runtime has that call): they stay plugged in with nothing held and their motors
still. A window that never had the focus, as on a desktop with no keyboard at all, leaves
them to the game. Scripts play on.

## Turning it on by hand

    HALO2_PORT_WINDOW=1 HALO2_PORT_WINDOW_SCALE=2 HALO2_PORT_DRIVE_D=/path/to/copy \
        python3 port/link.py --compiler clang --run 600

A word a setting does not know gets one line, and the default counts.

| Setting | Meaning |
| --- | --- |
| `HALO2_PORT_WINDOW=1` | a window; unset or anything else, none |
| `HALO2_PORT_WINDOW_SCALE=N` | the window is the frame's size times N, 1 to 16 (default 1); `auto`, the largest that fits the display's free room |
| `HALO2_PORT_WINDOW_FULLSCREEN=1` | full screen from the first frame |
| `HALO2_PORT_WINDOW_FULLSCREEN_KEY=K` | the key that switches it, by its name in a map, or `none` (default `f11`; Alt+Enter always does) |
| `HALO2_PORT_WINDOW_FIT=whole` | the picture only at whole multiples of the frame, with wider bars |
| `HALO2_PORT_WIDESCREEN=1` | the wide picture, 16:9 ("The wide picture") |
| `HALO2_PORT_WINDOW_FILTER` | `nearest` (default), `linear`, `sharp` |
| `HALO2_PORT_WINDOW_RENDERER` | `auto` (default), `accelerated`, `software`, `surface` |
| `HALO2_PORT_WINDOW_VSYNC=1` | each frame waits for the display's refresh |
| `HALO2_PORT_WINDOW_MOUSE=S` | the mouse's sensitivity, 0 to 100 (default 1) |
| `HALO2_PORT_WINDOW_MOUSE_AIM=1` | the mouse turns the view itself, not as the right stick |
| `HALO2_PORT_WINDOW_WALK=P` | the walk key's part of the stick's way, above 0 and up to 1 (default 0.5) |
| `HALO2_PORT_WINDOW_CAPTURE=0` | never hold the mouse |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | the keyboard and mouse map, a line or a file |
| `HALO2_PORT_WINDOW_PLAYER=first` | the keyboard belongs to the first gamepad's player |
| `HALO2_PORT_WINDOW_CLOSE=now` | a closed window ends the game at once everywhere |
| `HALO2_PORT_WINDOW_NEEDED` | the runtime's: `1`, no window ends the game (status 4); `0`, it goes on; unset, by whether somebody reads its lines |
| `HALO2_PORT_WINDOW_ROOM=FITS[,HELD]` | the watch on the addresses, in MB (default 48,48); `0` turns it off |
| `HALO2_PORT_WINDOW_LIBRARY` | Linux: another file for the window library |
| `HALO2_PORT_WINDOW_DRIVER` | the library's video driver by its own name |
| `HALO2_PORT_WINDOW_THREAD` | Windows's own calls: `1` (default), the window has a thread of its own; `0`, the game's thread takes its messages |
| `HALO2_PORT_WINDOW_TITLE_RATE=1` | the frame rate in the title |
| `HALO2_PORT_WINDOW_COUNTS=N` | lines of counts every N frames ("The window's own cost") |
| `HALO2_PORT_WINDOW_STATE_FILE=FILE` | the window's state at the first frame, one line |
| `HALO2_PORT_WINDOW_KEY_SCRIPT=FILE` | keys and mouse from a file ("A scripted keyboard and mouse") |
| `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` | that file is read on while the game runs |

When the window opens, one line gives its size and scale, the library and its driver,
the renderer, the filter, the map and the gamepad port.

## The map

A map line has the form of the runtime's gamepad map lines (`port/runtime/README.md`,
"Maps for pads with another layout"): fields with commas between, the word `keyboard`,
a name, then `element:binding` pairs and perhaps `platform:Linux` or
`platform:Windows`. One file may hold gamepad and keyboard lines; each side reads its
own, and the last keyboard line rules. What a map leaves out does nothing.

| Binding | Input |
| --- | --- |
| `a` to `z`, `0` to `9`, `f1` to `f12` | the keys, by their place on a US keyboard |
| `space`, `enter`, `escape`, `backspace`, `tab`, `up`, `down`, `left`, `right`, `lshift`, `rshift`, `lctrl`, `rctrl`, `lalt`, `ralt`, `lgui`, `rgui`, `minus`, `equals`, `leftbracket`, `rightbracket`, `backslash`, `semicolon`, `apostrophe`, `grave`, `comma`, `period`, `slash`, `capslock`, `insert`, `delete`, `home`, `end`, `pageup`, `pagedown`, `kp0` to `kp9`, `kp_enter`, `kp_plus`, `kp_minus`, `kp_multiply`, `kp_divide`, `kp_period`, `numlock`, `scrolllock`, `printscreen`, `pause` | those |
| `keyN` | the key with the USB number N, 0 to 511: `key100` beside the left Shift of European keyboards, `key104` to `key115` F13 to F24, `key133` to `key139` those of Japanese and Brazilian ones |
| `mouseleft`, `mousemiddle`, `mouseright`, `mouse4`, `mouse5` | the mouse's buttons |
| `wheelup`, `wheeldown` | a notch of the wheel: down for two of the game's reads, then up for one |
| `mousex`, `mousey` (`mousex~`, `mousey~` turned round) | the mouse's motion, on a whole axis |

| Element | The game's |
| --- | --- |
| `a`, `b`, `x`, `y`, `rightshoulder`, `leftshoulder` | A, B, X, Y, black, white |
| `lefttrigger`, `righttrigger` | the triggers |
| `dpup`, `dpdown`, `dpleft`, `dpright`, `start`, `back`, `leftstick`, `rightstick` | the pad, start, back, the sticks pressed |
| `+leftx`, `-leftx`, ... `+righty`, `-righty` | half an axis at its end while a key is held (y down is positive, as in gamepad lines) |
| `leftx`, `lefty`, `rightx`, `righty` | a whole axis, for the mouse |
| `walk` | while held, the left stick's halves push only `HALO2_PORT_WINDOW_WALK` of the way |

An element may be named more than once. The default map is `window.c`'s
`port_window_default_map`; `demo.py --controls` prints it as a table.

**Taps.** A key pressed and let go between two reads of the game's still reaches one
read. Two taps between two reads are two presses, with a read between them that has the
key up; a key let go and pressed again is up for one read. Where the system says when
each message was sent (Windows's own calls), a release of less than 33 ms counts as
none, since a worn key does that. Notches of the wheel wait for the reads the same way.

A read is not enough in a level: the game reads its gamepads once a picture and acts on
them 30 times a second, so what lasted one picture did nothing where no update fell in it.
While a level's time runs, what a read had therefore stays until one of the game's updates
has seen it (two reads at least, a tenth of a second at most), down and up alike. A key
held longer is not made longer.

**The mouse as a stick.** Its speed is measured over at least 8 ms at a time. A moving
mouse puts the stick just past the game's own dead zone, which the game takes off again,
so the slowest motion turns the view and the game sees the speed in a straight line. The
walk key's part is placed the same way: 0.5 is half of the stick's way as the game sees
it.

## Aiming with the mouse itself

As a stick the mouse gives the game a speed, and the game's own turning speed, its ramp
and its help with the aim lie between the hand and the view. With
`HALO2_PORT_WINDOW_MOUSE_AIM=1` the view turns by an angle for each pixel of motion,
the same for a slow and a quick hand and at any number of pictures a second: a twentieth
of a degree times `HALO2_PORT_WINDOW_MOUSE`, so a full turn is 7,200 pixels. It is off by
itself, and then nothing of this section happens.

**The way of the motion.** `window.c` adds the motion up. Each of the game's reads of the
window's port takes what came since the read before, and `mouse_look.cpp` adds that,
once, to the turn the game has made of the sticks for that picture
(`player_control_build_action`). What no picture took, in a menu or behind a loading
screen, is gone at the next read, so the view does not jump. Only motion that the map
puts on the right stick turns the view, and `mousey~` turns it round there.

**The game's own rules stay.** The limits up and down and those of a seat hold. In a
pause, a scene or a menu, and for a dead player, the mouse turns nothing. A script that
blocks a direction blocks it for the mouse, and a lesson that waits for a look sees the
mouse's. Zoomed in, the angle is as much smaller as the picture is magnified. In a
vehicle the view turns and the vehicle follows, as with the stick. The look inversion in
the game's menu counts, its look sensitivity does not. Being stunned slows the
mouse's turn as it does the stick's.

**No help with the aim.** The game finds a target near the crosshair and does three things
with it for a player with a stick: the view slows down on it, the view turns along with
it, and a shot bends towards it. A player who aims with the mouse gets none of the three:
`player_find_aim_target` and `player_adjust_shot_direction` ask the port
(`include/mouse_aim.h`). The target itself stays: the crosshair turns red on it, a tracking
projectile follows it, a launcher locks on to it and a sword's leap ends at it. The other
players on the same screen keep their help; a gamepad that is one player with the keyboard
(`HALO2_PORT_WINDOW_PLAYER=first`) has none either.

**In a game with other PCs** each PC draws every shot, and the host decides what it hits, so
both would bend it anew towards the target that is sent along. For a player who aims with the
mouse the target is sent only with a shot whose projectiles track it. Every other shot goes
without one, and flies on all PCs where the player aimed. What is sent has the same form as
before, so PCs with another version of the port play along. One case is left: with a tracking
weapon in one hand and another kind in the other, both firing at once, the target goes out for
the first, and the other PCs may bend the second one's shots.

## The picture: resizing and full screen

With nothing set, the window shows the console's picture: the game's own frame, each of
its pixels as it is, none blended, in the frame's own shape. The settings for the filter,
the fit and the display's refresh are there because a PC's display is no television. They
change how a finished frame is shown and never what the game draws. The wide picture, a
setting of the console's own, changes both.

The window opens at the frame's size (640 x 480 in the game) times the scale. It can be
resized by its edges and maximised, F11 or Alt+Enter switch full screen, and the way back
gives the window the size and place it had, maximised or not.

- The picture keeps its shape: as large as the window holds, centred, with black bars
  on two sides. `HALO2_PORT_WINDOW_FIT=whole` takes the largest whole multiple of the
  frame instead, where one fits.
- A frame of another size changes the window's size while the window still has the size
  the frames gave it. Once the player has given it another, that stays.
- A window resized or uncovered shows the last frame again at once.
- The display's mode is never changed, and the picture is never stretched out of shape.

The rule for a pixel, which the tests work out again: picture column x shows frame
column floor((2x + 1) x frame width / (2 x picture width)), and rows the same.

`auto` counts the display's free room: the desktop less its panels or its task bar, and
less the window's own frame. The scale chosen stays for the run.

## The wide picture

    HALO2_PORT_WIDESCREEN = 1

in `settings.txt` is the console's own setting for a wide television, which lay outside the
game and was off on a new console. The game asks for it once, as it starts. It goes on drawing
640 x 480 dots, but for a picture of 16:9, and the television stretched them. The port's setting
does both: the game draws so, and the window shows each frame a third wider, at its first size,
resized and in full screen, by each way to draw. Full screen on a display of 16:9 then has no bars.

| | The normal picture | The wide one |
| --- | --- | --- |
| a level | 4:3 | as high, a third more across |
| a scene of the story | a black bar above and below | what lies between the bars fills the picture |
| two players on one screen | one above the other | side by side |
| three | the first has the upper half | the first has the left half |
| four | a quarter each | the same |
| the menus, the letters, the display over a level, the films | as they were drawn | the same dots, a third wider |

The last row is the console's too: the game has no wide form of them. So is a gap of 4 or 5 dots
beside a sea at a far horizon, less than a television cuts off (`port/compat/README.md`).

## Sharp or smooth pixels

A 1920 x 1080 display holds a picture of 1440 x 1080, 2.25 times the frame, so frame
pixels come out in two sizes. `HALO2_PORT_WINDOW_FILTER` (`--filter`) chooses:

| Filter | The picture | At a whole scale |
| --- | --- | --- |
| `nearest` (default) | each pixel the frame's nearest: sharp, in two sizes | each frame pixel N x N |
| `linear` | blended from the four nearest: even and soft | soft too |
| `sharp` | first enlarged by the largest whole factor, then blended to size: sharp pixels of one size, soft only at their seams | as `nearest` |

Where the picture is less than twice the frame, `sharp` is `linear`. The library's
renderer filters on the graphics card (`sharp` in two steps, through a texture of its
own). The surface and Windows's own calls blend on the processor, 6 to 8 ms a frame at
1440 x 1080 on a busy machine here.

## Two ways to draw

On Linux a frame reaches the window one of two ways, chosen as it opens:

- **the library's 2-D renderer** (`auto` where the library makes an accelerated one;
  `accelerated`; `software`): the frame goes into a texture at its own size and the
  graphics card scales it, so the window's work does not grow with its size;
- **the window's surface** (`surface`, and `auto` otherwise): `window.c` writes each
  pixel, 8 MB a frame in full screen at 1920 x 1080, 33 MB at 3840 x 2160.

A renderer that fails (a card's device is lost behind a locked screen or in the PC's
sleep) loses only the frames it fails. One that fails for three seconds while the window
has the focus, or before it ever drew, gives way to the surface, with one line. The
opening line names the renderer, and none for the surface. Windows's own calls draw
through the system and take no notice of the setting.

## Waiting for the display's refresh

The game paces itself, and by default the window hands each frame over as it comes. On an
X11 desktop with nothing that composes its windows a frame may then change while the
display is sending the one before: a line across the picture while the view turns.
`HALO2_PORT_WINDOW_VSYNC=1` (`--vsync`) has the library's renderer wait for the refresh.
It costs up to a refresh a frame, on the game's own thread. Wayland, a composed desktop and
Windows show each picture whole and need nothing; the surface and Windows's own calls have
no wait and say so.

## The frame rate in the title

The title is the program's name: the console showed no frame rate. With
`HALO2_PORT_WINDOW_TITLE_RATE=1` (`--title-rate`), once a second the title gives the
frames the game presented since the last change, over their time, a hidden window's too:

    Halo 2 (native port), 59.9 frames a second

A title that reads the same already is not set again.

## While the game loads

The window opens with the game's first frame, about a second after the start. The first
start is the longest: the game copies its maps to its own drives (at a later one the
menu's alone). It does that behind the opening film, or, where no film can be shown, under its
loading screen; then the picture is dark for three seconds until the title comes. On a slower PC that is many
seconds with no frame, or with a black one now and then. The picture is the game's alone,
so the window's title says it: `Halo 2 (native port): loading, please wait`. It says so
once no frame has come for two seconds, or black ones at fewer than ten a second, until two
that are not black come within half a second. A level that is played never loads, however
slowly the PC draws it and however dark it is; the first five seconds of a map's own time do
not count as played, since a slow PC still makes the map ready then.

Where the maps are missing or damaged the game shows its own screen about the disc. A press
there asks for the console's dashboard, and the program ends. What is wrong is told before
that: `port/link/data_folder.c` writes a line for each thing it finds, and a player who has
no terminal gets the first in a message window. `play.sh` asks for the folder when it has none.

## Closed in a campaign level

The game keeps a level's checkpoints in memory and writes them to the player's profile
only when the level is left. So the first close in a campaign level (the title bar's
cross, Alt and F4, the desktop's menu) leaves the level as the pause screen's "save and
quit" does, the title says "saving your campaign, then closing", the menus stand for 6
seconds while the save is written, and the program ends. The campaign goes on at the
last checkpoint, also when a scene is playing or the pause screen is open.

A game with other machines ends for them properly too: in a system link lobby or game with
another machine in it, the first close leaves the session as the pause screen's quit
does, and the title says "leaving the other players' game, then closing". The others are
told and play on, one of them as the new leader where this one led, and the program ends
as soon as the game's own leave is through. Without it they would wait some twenty seconds
for a machine that does not answer.

| When | What the close does |
| --- | --- |
| a campaign level, a scene in one | leaves it first, which saves it |
| a system link lobby or game with other machines | leaves the session first |
| the menus, a loading screen, a split screen game, a campaign level that two play on one copy (the game never saves one), the statistics, a lobby with nobody else | ends at once: there is nothing to save and nobody to tell |
| a second close, more than half a second after the first | ends at once. While the game stands in a call of the graphics driver and has had no picture since the first, a second one is the first again, for up to 30 seconds: the save would be lost |
| the level is not left within 30 seconds, the session within 12 | ends all the same, with one line that says so |
| the user signs out, or Windows shuts down | ends at once: Windows gives a program a few seconds there |
| Ctrl+C where the game was started | ends at once |
| `HALO2_PORT_WINDOW_CLOSE=now` | ends at once everywhere |

A PC that sleeps in the middle of it does not use the seconds up: only the time the game
was there counts.

The program ends as at Ctrl+C: on Linux by the interrupt signal, on Windows through the
start-up's own way for it, with the exit-time functions run. Before that the window goes
from the display, the pointer is free, and the gamepad stays plugged in with nothing held.

## When the addresses run out

The game is a 32-bit program: 4 GB of addresses for all of it, the graphics driver in its
process too. Where the processor draws, a long session on many maps can use them up, and a
driver that finds none left ends the game without a word. `window_room.c` ends such a
session before that:

1. It holds a piece of 48 MB back from the window's opening on.
2. Once a second it asks whether 48 MB more would fit in one piece: the system, and the
   graphics driver where the graphics device has handed over a call for it. The driver may
   let go what it can make again before it answers, so where the system has no such piece
   the driver is asked all the same, and then the system once more.
3. When there is none, or a part of the port says that an allocation was refused, the held
   piece is given back and the game is ended where nothing is lost:

| What is played | What happens |
| --- | --- |
| a campaign level | it is left and saved as above, then the game closes; one that does not end in a minute closes with no word of a save |
| a game of several players, a campaign level that two play | it goes on in the piece given back until it is over or not even 13 MB fit; other machines are told, then the game closes |
| the menus | the game closes, other machines in the lobby told first |

The player reads why in a message window on Windows, on the standard error elsewhere. The
driver's own answer has to map the piece and look at the address: a software Vulkan driver
counts a piece when it is allocated and finds its addresses only when it is mapped, and
then says yes with an address of all bits set.

## What it does

- **Hidden or minimised**, the window draws nothing and still answers; the first frame
  after it comes back is whole. A minimised window lets the display rest.
- **Focus.** The keys and the mouse count only while the window has the focus. When it
  goes, every key and button is let go and the pointer is free. A key script counts always.
- **The display stays on** while the window is open, since a gamepad does not count as the
  user's input for a screen saver.
- **Scaled displays.** On Windows the program is marked aware of each display's scale, so
  sizes are the display's own pixels and the picture is not softened. On Linux the library's
  units count.
- **The close** lets the mouse go, hides the window at once and leaves its gamepad plugged in
  with nothing held, so that the game sees none go while the exit-time functions run. No
  frame is shown and no event taken after it.
- **Signals.** The library's handlers for the interrupt and the termination signal are off. A
  handler the program sets for the interrupt is run by the close as Ctrl+C would run it.
- **One read of each gamepad.** Only the library's video part is started, never its gamepad
  part: the runtime reads gamepads, through its own backends, in ports of their own.

## What a real Windows PC does

Windows's own calls (`window_system.c`) take care of what a PC does and Wine does not show.
The window works on real PCs with Windows 11. The tests put stand-ins in the place of the
system's calls, and no player has reported yet on most of the cases below.

- *Displays.* A window moved to a display of another scale takes the place the system
  suggests and keeps its size to the eye. When the display of a full-screen or minimised
  window is unplugged, the way back puts the window on a display that is there, in reach and
  with that size.
- *Keys.* A key with no scan code (a keyboard on the screen, a remote desktop) is known by its
  virtual key. Pause and Num Lock share a code and are told apart. The left control key that
  many layouts make up before the right Alt key is left out. Of two Shift keys held at once,
  the release of the first is noticed though no message tells it.
- *Shortcuts.* Five presses of Shift in a row bring the system's question about sticky keys,
  and control with escape its start menu. While the window has the focus the three keyboard
  helps' shortcuts are off, for a player who uses none of them, and put back as the focus goes
  or the program ends. Escape with control held opens the system's menu, and the game gets start
  with it, so it pauses. The system's own key and Alt+Tab do what they always do.
- *The mouse.* One that reports places and not motion (a remote desktop, a virtual machine)
  turns the view by the way between them. The parts of a notch from a fine wheel add up. A
  button let go outside the window is not lost.
- *The pointer.* When another program takes its hold off, or taking it failed, it is taken
  again within about a second. A window made active by its title bar leaves the pointer to the
  player until the button is up; a window with no inside leaves it free.
- *Answering.* The queue is asked at least once a second even when it says it is empty, and
  the system is asked to put no "not responding" picture over the window. The input method
  editor is off for the window's thread.
- *The end of the session* closes the window as the player does, and the answer to the system
  waits up to 4 s for the program's exit-time functions.

## Held by its title bar

While a player holds a window by its title bar or a border, or has its system menu open,
Windows keeps the messages of the window's thread in a loop of its own until the button is
up. With the game's thread there, the game, its sound and a network game's other machines
would stand still that long. So with Windows's own calls the window has a thread of its own,
which opens it, takes its messages and does nothing else.

- The game's thread draws each frame straight into the window. What it asks of the window (a
  size, full screen, the mouse, the title) goes to the window's thread as a message, and that
  thread never waits for the game's.
- The last frame is kept, and the window's thread draws it again when the window is uncovered
  or resized and no frame has come for a tenth of a second, as while a level loads.
- The loop takes the release of the button that began it, so everything is let go as it
  begins, and what is pressed within it is not the game's. A key still down afterwards counts
  from its next press. The pointer is the player's until the loop ends.
- The full-screen key and the close are answered at once, whatever the game does.

With `HALO2_PORT_WINDOW_THREAD=0`, or where no thread can be started (one line says so), the
game's thread does it all, and a hold stops the game. The window library wants its window and
its drawing on one thread: on Linux nothing is lost by it, since the desktop moves windows
itself.

## Answered within a long frame

The window takes its events at each presented frame and at each of the game's reads of its
gamepad. A frame that takes seconds, as the processor's drawing or a load can, would leave it
unanswered, and a desktop offers to end such a program after about five. So the graphics device
calls `port_window_answer()` at each of the game's draws. It takes the waiting events at most
every 50 ms, draws nothing, and keeps the title up to date. With no window open it reads one
flag and returns.

With `HALO2_PORT_WINDOW_COUNTS` a line gives the longest stretch between two takings and the
stretches of half a second or more. In play the longest here was about 0.4 s. On a
first start on Linux, with the processor drawing and the game's programs still to be compiled,
the host's graphics driver can hold a call for up to 17 s, until it has drawn what it was
given. The graphics device waits for that itself first, and answers meanwhile. What is left is
the making of one pipeline, which took up to 1.4 s.
On Windows the window has a thread of its own and takes its messages meanwhile.

## Full screen and the display's size

Full screen covers the display the window is on, at the desktop's own mode. With the window
library that is the library's own full-screen mode. Windows's own calls read the display's
place from the first of these that gives one:

1. the display the system names for the window;
2. the desktop window's rectangle;
3. the screen's width and height from the system's metrics;
4. the last reading that gave a size.

After each frame's events the window is compared with the display, read again. When the two
differ and the display has read the same for 250 ms, or at once when the system tells of a
change of its settings, the window is put over the display again. So a new resolution is
followed and a reading that is wrong for a moment is not. Under Wine such moments are common:
while another program of the same prefix starts, the display reads no size for 30 to 150 ms. A
window placed in that moment is cut to nothing; it asks for its size again, three times at
most, once the display reads one.

## A player's first hour

What a desktop does to a player of keyboard and mouse, and what the window does about it
(found on GNOME with Wayland and its X server, library 2.30):

| What happens | What the window does | Test |
| --- | --- | --- |
| the way back from full screen puts an X window lower by its title bar's height each time | the place from before is kept, and a shift of at most 100 pixels undone | `place` |
| a Wayland desktop holds the pointer only for a mouse that was there when it was taken | the first motion after a second without one takes the mouse again | `late-mouse` |
| the click that brings the window back would fire a shot | a press within 50 ms of the focus coming back is left out; Windows is told to drop it | `return-click`, `pc` |
| a Wayland desktop puts the window back at its old place after full screen, also when that display was unplugged meanwhile: nobody can reach it | with fewer displays than when full screen began, the window is hidden and shown once, and the desktop gives it a new place | `unplugged` |
| a display goes away on a Wayland desktop, unplugged or by its own sleep: library 2.30.0 uses the display's record after giving it back, and the program crashed | what the library gives back from that event to the next frame is kept for a while, and a second giving back is left out | `display-gone` |
| after full screen the X window's pointer is left outside the window on a Wayland desktop | on a Wayland desktop a library from version 2.30 on is asked for its Wayland driver first (`HALO2_PORT_WINDOW_DRIVER=x11` goes back) | `wayland` |

Known and left: with the library's Wayland driver a mouse taken out and put in a second time is
not followed, and a key held through Alt+Tab and back has to be pressed again. When the
display's scale is changed under a full-screen window, GNOME's desktop answers nobody while it
draws itself anew, some seconds where the processor draws, and no program's window gets a frame
through meanwhile.

## A gamepad script beside the window

The runtime's scripted gamepad (`HALO2_PORT_GAMEPAD_SCRIPT`; `port/link.py --press` writes one)
plugs into the first port. When one is set and its file can be read, the window leaves that
port to it and takes the lowest free one after it; the opening line says so.
`port_gamepad_script_port` of the runtime is the one place that knows the script's port.

## A scripted keyboard and mouse

For a run with nobody at the keyboard, `HALO2_PORT_WINDOW_KEY_SCRIPT` names a text file of
timed steps. They go through the calls a real key, button, motion or notch makes, so the map,
the taps, the mouse's speed and the port are all in the path, with every backend. One step a
line; `#` starts a comment:

    30    press escape 8        # down at 30 s after the window opened, up 8 s later (default 0.5)
    +25   press enter           # 25 s after the step before
    100   down w                # held from 100 s
    105   up w
    110   tap down              # down and up at once: one read of the game's
    +2r   tap down              # 2 of the game's reads after the step before
    600r  press space 4r        # after the 600th read, down for exactly 4 reads
    120   mouse 400 0           # moving right at 400 pixels a second (x right, y down), until told again
    130   mouse 0 0
    135   wheel up              # a notch
    140   release               # every key and button up, the mouse still
    150   close                 # the window closed, as by its title bar

- Names are the map's keys and mouse buttons. Times are seconds, or with an `r` the game's
  reads of the window's port.
- The steps are made in the file's order, each when its time has come and the one before it is
  made. A tap waits until the tap before it was read and let go.
- A line is written for the file, for each line that cannot be read, with the reason, and for
  each step as it is made.
- With `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` the file stays open and new lines are looked for
  twenty times a second, so a program that watches the game can press the next key when the
  screen it waits for is there. A line counts once its end is written. A file holds at most
  2,048 steps still to come.

Under Wine it is named by a path the Windows program can open.

## The window's own cost

`HALO2_PORT_WINDOW_COUNTS=N` prints lines every N frames, so that a measurement of the game can
leave the window out:

| Line | What it gives |
| --- | --- |
| the frames | how many, the frames a second since the line before, the showing in ms a frame (the frame's copy, the drawing, the hand-over to the display), the events in ms a frame, the reads in microseconds each, the longest frame, the sum; with the wait for the refresh, its time |
| the picture | its place and size, full screen, its switches and refits, the frames shown again and those not drawn |
| `frame N` | seconds since the opening, the size, the pixels not black, a checksum of the colours: which screen the game is at, without a picture |
| the events by part | below |
| unanswered | "Answered within a long frame" |
| the window's own thread | the messages it took and their time, and how often and how long the window was held |

`port_window_read_status` gives the same numbers to a program. Its microsecond sums are 32
bits wide and go round after 71 minutes of their part, the nanosecond ones after 4.29 s, so a
difference of two readings closer than that is exact.

At 640 x 480 the showing is about 0.3 ms a frame alone and 0.5 to 2 ms inside the game, and the
events are a hundredth of a millisecond on Linux. What the graphics device does to have the
frame ready for the window counts as the device's. On the Vulkan path it copies each picture
into memory the host can read, and the window gets it one frame later.

## Where the events' time goes

The events' line tells, for the frames, the reads and the answers apart, the time in:

- *the queue asked* (each ask that gave a message) and *found empty* (each that did not);
- *messages handled*;
- *the window kept*: full screen kept over its display, a cut size asked again;
- *the gamepad state*: the mouse's speed sampled and the map worked out;
- *the title*.

Under Wine each ask of the queue is a round trip to its server, some milliseconds a frame on a
busy machine. With the game's thread taking the messages, a frame that finds nothing waiting
therefore leaves its events to the game's next read, which comes about a millisecond later;
the line counts such frames.

## The Windows program under Wine

`demo.py ... -- --windows --windows-run N --windows-desktop` starts the Windows program on a
desktop of Wine's own with no display driver. No interrupt reaches a program there and nothing
here stops a Wine process, so a time limit given to it (`HALO2_PORT_WINDOWS_SECONDS`, which
`--windows-run` sets) is what ends it. When Ctrl+C ends `demo.py` first, it says that the game
still runs on the kept drives and refuses a new run on them until it has ended.

### The pointer's room under Wine

While another program of the same prefix starts, Wine's display reads no size for some
milliseconds, and Wine then cuts the room a window holds the pointer in to nothing and does not
give it back. The window has let the pointer go all the same, so the tests ask what the window's
last call for the pointer was, and read the room only where the hold had taken effect.

## How it is built

| File | What it is |
| --- | --- |
| `window.h` | the calls for the graphics device and other host code |
| `window.c` | what every host shares: settings, map, gamepad, key script, the close, the picture's fit and its drawing on the processor, the counts |
| `window_backend.h` | what `window.c` and the backends say to each other |
| `window_library.c` | Linux: the backend on the SDL library, version 2, loaded at run time (`libSDL2-2.0.so.0`) |
| `window_system.c` | Windows: the backend on the system's own window calls |
| `window_room.c` | the watch on the addresses and the closes that save a level or leave a session |
| `mouse_look.cpp` | aiming with the mouse itself, the half that knows the game; built as a game file is |
| `demo.py` | the one command, and the folder for a Windows PC |
| `host/vulkan_devices.c` | the list of graphics devices for `demo.py`; no part of the game |
| `test.py`, `window_test.cpp`, `window_test_windows.c` | the tests: the script, the Linux program, the Windows one |
| `window_test_library.c`, `window_test_system.c`, `window_test_room.c`, `window_test_lost.c`, `window_test_vulkan.c` | made-up surroundings: the library and the clock; Windows; the game and its addresses; a renderer that fails; a Vulkan loader |
| `window_test_walk.c`, `window_test_library_walk.c` | random walks over the two backends |
| `window_test_calls.c` | counts the clock reads and lock takings of a call |
| `window_test_aim.cpp` | one player's made-up records under `mouse_look.cpp` |

**A frame's way.** The graphics device calls `port_window_present` on the presenting thread
with the finished picture: its own back buffer on the software path, the copy the present made
on the Vulkan path. The first call opens the window and plugs its gamepad in. The backend writes
the frame into the window once, fitted, with no copy between, or hands it to the renderer's
texture.

**The gamepad's way.** `port_gamepad_claim` of the runtime takes the port, and
`port_gamepad_set_state` fills it: after each frame's events, and just before each of the game's
reads of that port, so that a key pressed since the frame still counts.

**The game's places.** `window_room.c` names what it reads and asks of the game (what is
played, the request to leave a level, the sessions and the call that leaves them) by the game's
own symbols, weakly. A program without the game has nothing to save and nobody to tell. Its times
are the game's: a frame counts for one second at most, so sleep uses none of them up.

**The link.** `port/link.py` takes every `.c` and `.cpp` file of the folder except the tests' (by
their names: `_test_`). On Linux the window library's calls are looked up by name, so a PC without it still
starts the program. Windows's own are imported, as a program with a window has them, but for four
of Windows 10's that tell a display's density: an older Windows would not start a program that
imports them. Every name the window defines begins with `port_window_` or, in `window_room.c`,
`port_room_`.

**What a virus scanner may stop at.** A scanner that does not know a program guesses by what it
could do, so the window keeps to what any window does. No call is looked up that could be
imported, and no file is looked for that does not come with the game or with Windows. A key is
the game's only if the system sent it to this window, and whether one is held is asked of this
window's own thread, never of the whole desktop. The mouse's motion comes only while the window
has the focus. No other window is looked for or written to.

## The calls

`window.h`; C calling convention, no platform type, so that host code and a game object can both
include it.

| Call | What it does |
| --- | --- |
| `port_window_present(pixels, width, height, pitch, format)` | shows one frame (rows top first; format 0x12 or 0x1e, 32-bit blue, green, red and a byte that is not a colour) and takes the window's events; 1 when it was shown |
| `port_window_wanted()` | 1 while a window is asked for and has not failed: a device that must copy the picture for it can leave that out otherwise |
| `port_window_answer()` | the window answered within a long frame; 1 when it took the events |
| `port_window_mouse_aims(port)`, `port_window_mouse_turn(right, down)` | for `mouse_look.cpp`: whether that port's player aims with the mouse itself; what the motion between the game's last two reads turns the view by, in radians, given once |
| `port_window_room()` | where the watch stands: enough, short (the session is being ended), ended |
| `port_window_room_refused()` | any thread: an allocation of the caller's was refused |
| `port_window_room_driver(call)` | the graphics device's own answer: `call(kind, MB)` says whether a piece fits, holds one back, or lets it go; `NULL` takes the call away |
| `port_window_read_status(status)` | all of the window's state and counts |

`window_backend.h` has the backends' side: the table of a backend's calls, what a backend tells of
keys, motion, focus, messages and its own thread, and for the tests the read-back of a drawn frame
and `port_window_system_stand_in`, which puts a stand-in in the place of one of the system's calls.

## Tests

    python3 port/window/test.py                              # Linux
    WINEPREFIX=/a/prefix/of/its/own python3 port/window/test.py --wine      # Windows's own calls too
    python3 port/window/test.py --only keys,made-up-room     # these alone, with what they need
    python3 port/window/test.py --frame-file run/frame.bmp --scale 2

Python 3 and clang, from the top of the tree. The script builds the window's C files as
`port/link.py` does and the test program as a game object, and runs one mode a process. **No
window ever reaches a display:** each run has the library's off-screen or dummy driver, no
display named in its environment and an empty runtime folder. Keys, motion and window events go
into the library's own queue, frames are presented as the graphics device presents them and read
back, and the gamepad is read through the game's own input calls. No file of the game's data is
needed.

`--only` takes the names below, the start of a name before `-` or `+`, and the parts `screen`,
`made-up`, `play`, `demo` and `windows-room`. An unknown name is a failure, and the last line says
that it was not the whole test. Without the 32-bit window library the modes that need it are
reported as skipped.

| Mode | What it checks |
| --- | --- |
| `off`, `no-library`, `no-display` | no window wanted, or none to have: nothing loaded, one line, the run goes on, the state file's words, and calls that cost nothing |
| `frames`, `identical`, `resize`, `renderer`, `filter`, `lost` | every pixel of what is drawn, against the rule worked out again: both formats, scales 1 to 4, the player's sizes with bars, both ways to draw, each filter, a renderer that fails |
| `fullscreen`, `scale` | the full-screen keys and settings, the way back; the scale `auto` chooses |
| `input`, `late-input`, `map`, `walk` | keys, buttons, motion, wheel and focus as the game reads them; taps; the map's lines; the walk key's part |
| `aim` | aiming with the mouse itself: the angle against the counts at 30 and 60 pictures a second, from a slow and a quick hand, zoomed and not; when the view may not turn; the scripts' part; and the mouse as a stick when it is off |
| `beside`, `beside-first`, `script` | a real gamepad and a scripted one beside the keyboard |
| `keys` | the key script against the runtime's gamepad script, read for read, and with `--wine` against the Windows program |
| `close`, `quit`, `close-handler`, `quit-handler` | the close: the line, the way the program ends, the mouse let go and nothing held |
| `answer`, `events`, `cost`, `rate`, `summary`, `title`, `vsync` | the window within a long frame; the counts' numbers against the test's own clock; the title; the wait for the refresh |
| `made-up` | the shared part and the library's backend on a library and a clock of the test's own, where any call can be missing or fail; Windows's calls on a made-up PC with displays, scales, shortcuts and a message queue; the closes in a level and through a PC's sleep; taps against the game's updates at 20 to 240 pictures a second; the title of a load and of a black picture; the gamepads while another program is in front |
| `made-up-walk`, `made-up-library-walk` | random walks: 1,500 steps of keys, clicks, holds, displays plugged and unplugged, sleep, calls that fail and frames, from fixed seeds, with the window's state held against a model of it after each step. The Windows ones run with the window's thread and without, the library's with the surface and with the renderer |
| `made-up-room` | `window_room.c` with a made-up game and the program's addresses really used up: every row of the tables in "Closed in a campaign level" and "When the addresses run out", the driver asked before the watch gives up, other machines that are told and one that never answers |
| `made-up-threads` | the same programs under the compiler's race detector, where it has one |
| `demo` | `demo.py` with a stand-in link: options, refusals, the state file, the kept drives, the graphics devices, the folder for Windows |

A walk is repeated by hand with its program: `build/port/window/made_up_walk SEED STEPS v` prints each
step (`HALO2_PORT_WINDOW_THREAD` chooses the thread), and `made_up_library_walk SEED STEPS surface|renderer v`
the library's.

**With Wine** the Windows program runs on a desktop of Wine's own with no display driver, which
gives pixels back and shows nothing. Beside the modes above in their Windows form there are:

| Mode | What it checks |
| --- | --- |
| `play` | `play.cmd` by Wine's command interpreter, with the test's program in the game's place: folder names, the settings, the last words, a second start |
| `wide` | the wide picture in the window, in a size of the player's and in full screen |
| `fullscreen-display`, `display-fail`, `display-none`, `cut` | "Full screen and the display's size": each reading made to fail, a size cut to nothing |
| `pc`, `pc-old`, `pc-refused`, `session-end` | "What a real Windows PC does", on today's Windows, one without the newer calls and one whose calls refuse |
| `held`, `held-pc`, `held-old`, `close-held` | "Held by its title bar", in the system's real loops and in a PC's |
| `windows-room` | the watch and the closes in a Windows program |

Most run twice, with the window's thread (`+own`) and without. Two such runs in one Wine prefix
disturb each other (the display reads no size while a program starts), so give each a prefix of its
own that needs no update. A mode that failed while its log shows such a moment is run again, three
times at most. Nothing of Wine is ever stopped; the programs end themselves.

**Not reached by any test:** a real display, and so the pointer's hold, tearing, the hand-over's time
and a drag by hand; a graphics card; a Windows PC. `port/longrun/README.md` has the runs of the whole game with the window closed
on every screen, the PC put to sleep and the sound card pulled out.

## Ten minutes at a real PC

What no test here can show: a real Windows PC, a real display, a graphics card. Make the folder
with `demo.py --windows-folder DIR`, copy it to the PC, start `check-pc.exe` once and then
`play.cmd`. Where something else happens than the table says, write down the number and what came
instead, and make `report.txt` with `make-report.cmd`.

| | Press | What should happen |
| --- | --- | --- |
| 1 | `play.cmd` twice (double click) | The text window names the graphics card that draws. Then the game's picture is there: right colours, no stripes, sharp, as large as the display allows, the title bar in reach |
| 2 | Escape at the title, then the arrow keys and Enter to the main menu and into the campaign (space skips the opening scene) | One press is one step, and its sound comes with it. No window for entering text opens |
| 3 | In the level: turn steadily with the mouse; tap W shortly; hold W and left Shift | The view turns evenly, with no line across the picture. The tap is a step, Shift makes it a walk. The pointer never leaves the window |
| 4 | F11, then Alt+Enter, then F11 twice | Full screen at the display's own resolution, and back to the same size and place each time. Enter does nothing in the game |
| 5 | Hold the title bar with the mouse for ten seconds, W held as you begin | Picture and sound go on meanwhile. Afterwards no key is held |
| 6 | Shift five times; control with Escape; Alt alone; F10 | No question of Windows's; control with Escape opens the start menu and the game pauses behind it; the picture does not freeze |
| 7 | Alt+Tab to another program, then click back into the game | The pointer is free there and the sound goes on. The click fires nothing, and the mouse turns the view again |
| 8 | Minimise the window for half a minute, bring it back | The sound went on, and the picture is whole at once |
| 9 | Put the PC to sleep in the level, wake it | The level goes on where it was, at its own pace, with picture, sound and mouse |
| 10 | With two displays: drag the window to the other one, F11 there, pull that display's cable, F11 | The size to the eye stays and the picture is sharp. The window comes back on the display that is left, in reach |
| 11 | Close the window by its cross in the level; start again and take the campaign's first row | The title says that it saves; the window is gone after some seconds, and so is the game in the task manager. The campaign goes on at the last checkpoint |
| 12 | Sign out of Windows with the game open, sign in again and press Shift five times | Windows does not say that a program does not answer. The question about sticky keys comes, as before the game |

On a Linux desktop the same table holds for `demo.py` with the log on the terminal; 6 and
12 are Windows's alone. For a slow or uneven picture, run it once more with
`HALO2_PORT_WINDOW_COUNTS=100` set and keep the lines: they give the frames a second and the longest
stretch without an answer. Gamepads, headsets, networks and longer sessions are in `port/README.md`,
"What a person looks at".

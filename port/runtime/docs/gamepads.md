# Gamepads

The game has four controller ports, numbered 1 to 4. This page explains how the runtime assigns them, reads the
controls and sends rumble. For [Windows](#gamepads-on-windows) the device reader differs. For a run without a
device see [A scripted gamepad](gamepad_script.md). `HALO2_PORT_GAMEPADS=0` turns off the search for real pads
on both systems.

On Linux the runtime reads the kernel's event devices in `$HALO2_PORT_INPUT_DIR` (default `/dev/input`), whichever
window has the focus. It looks for a new pad as soon as the folder changes, and every second in any case. A device
that reports `BTN_A` and a stick or a direction pad is a gamepad (some keyboards claim the button alone), and so is one
that has a map's line (below) and a button of a gamepad's or a joystick's. The motion sensor and the touch pad of a
PlayStation pad are devices of their own with the pad's numbers and none of its buttons. The user needs the right to
read a pad (the group `input`, or the desktop's access list); the log names one without it. Until a device first tells
of its sticks the kernel says 0 for them, on many pads the far left and up: such a pad counts as at rest.

**Which port a pad gets.** The first one connected gets the lowest free port. Of several that are there at the start
the order is the system's, whichever is ready first, so each player has the same number at the next start; on Windows
Xbox pads come before the others. A returning pad gets its old port if free: Linux knows it by its number and socket,
then by its number alone, and two pads that report the same of both can trade places. Of an Xbox pad Windows tells only
which of four places it has. One that went alone comes back into its own; of several, the first one back may get the
lowest free one. Other pads on Windows are known by their device path, or by their model and number. If players have
changed places, plug all pads in again in the right order.

**Who is player one.** The game remembers the last profile of each of its ports. The keyboard has the first one, since
the window opens before the game looks for its pads, and a pad comes behind it. So whoever first presses start or A at
the title gets the game's first place, and the one that was there takes the other (`input.c`). The keyboard keeps a
place with nobody at it too: of two gamepads the second is then the game's third. With four gamepads there from the
start nobody trades places: each has a port of its own, as on the console, and the fourth one's is the first, beside
the keyboard. A press that ends a film does not count, and a gamepad script has an order of its own.

**A gamepad in two halves.** The kernel shows each half of a pair of Nintendo's Joy-Con as a device of its own. A left
and a right half play as one gamepad: new ones in the order they come, and two that have played together find each
other again. One alone waits without a port, and the log says so. To join two that played with others, switch those
others off and hold L and R on the two at once. When one half goes, the gamepad is gone for the game. The small
buttons on each half's edge do nothing. A line for one half, as launchers hand on in their lists, does not count: it
would play alone, with one stick. The player's own does (`HALO2_PORT_GAMEPAD_MAP` or its file).

**A pad shown twice.** On Linux a program such as Steam can present a second, virtual copy of a real pad. A virtual
pad beside a real one waits for a press that the real one does not share, and the log says so. The port takes at
least 150 ms from the press to be sure of that. If the pad then gets a port, the game gets the press too. A virtual
pad can take a silent pad's port. With no real pad it plays at once. Its port goes to a real pad that comes before its
first press, and later to one that shares twelve presses in a row with it at a nearly constant delay. A real pad that
the program has closed is no fault.

**A pad that goes** brings up the game's own dialog, which pauses the campaign and not a shared match. When three pads
have the other ports, a fourth can share the keyboard's (`port_gamepad_lend`): the game reads both and sends rumble to
the pad. If that pad goes, the keyboard answers the dialog with its next key.

| Game button | Where the game reads it | Linux | Windows |
| --- | --- | --- | --- |
| A, B | analog 0, 1 | `BTN_A`, `BTN_B` | A, B |
| X, Y | analog 2, 3 | `BTN_X`, `BTN_Y`; for PlayStation and Nintendo pads, whose drivers name them by place, the other way round | X, Y |
| black, white | analog 4, 5 | `BTN_TR`, `BTN_TL`, the bumpers; `BTN_C`, `BTN_Z` on a pad with no bumpers, such as the console's own | right, left bumper |
| left, right trigger | analog 6, 7 | `ABS_Z`, `ABS_RZ`; or `ABS_BRAKE`, `ABS_GAS`; or `ABS_HAT2Y`, `ABS_HAT2X` where they slide (Steam's own pads); or `BTN_TL2`, `BTN_TR2` where the pad has no axis for it | the triggers |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | `ABS_HAT0Y`, `ABS_HAT0X`, or `BTN_DPAD_*` | the same |
| start, back | bits 0x10, 0x20 | `BTN_START`, `BTN_SELECT` or `KEY_BACK` | the same |
| left, right thumb | bits 0x40, 0x80 | `BTN_THUMBL`, `BTN_THUMBR` | the stick presses |
| the sticks | x and y, -32768 to 32767, y up | `ABS_X`, `ABS_Y`, `ABS_RX`, `ABS_RY`; or `ABS_Z`, `ABS_RZ` for the right one, where the triggers are elsewhere or at rest on `ABS_RX`, `ABS_RY` | as they are |

On Android the app reads the gamepads. There too the left bumper is white and the right one black, until the player
[chooses other buttons](../../android/docs/playing.md#the-controllers-buttons).

`HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y, `0` does not. On Linux PlayStation and Nintendo pads are swapped already
(see the table), so only `0` changes them. On Linux a map supplied by the player or a launcher takes precedence over
this setting.

**The picture of a gamepad.** The sign-in screen and two pages of the settings show the gamepad that is plugged in. The
console had two kinds, and the game asks which one it is only for these pictures. The port says the big one, or with
`HALO2_PORT_GAMEPAD_KIND=slim` the later, slimmer one.

**What the game gets.** The game takes a dead zone off each axis of a stick (9000 of 32767, about 27 % of the
travel), shapes the stick's response and handles aim and recoil. No other part of the port has a dead zone for sticks.
The runtime treats a trigger reading of 30 out of 255 or less as zero (`input_presses.h`). Some pads rest a little
above zero, which the game can take for a pull when play begins.

**The sticks' reach.** The game was made for a stick whose axes come to their ends before the stick comes to its edge.
It stretches a push that is not straight, and the view turns faster once an axis is near its end. A stick that is
exactly round stays short of that end between straight and diagonal, so the view would turn more slowly there. On every
system `stick_reach.h` lengthens a real gamepad's push past four fifths of the travel, by a tenth at the edge. Up to
there, where a player aims, the numbers are the pad's own. The keyboard, the mouse, gamepad scripts and a phone's touch
controls are left alone. The tenth is the port's own choice, since nobody has measured the console's pad for it. The
least with which a round stick at its edge is a full push in every direction is 6 hundredths; `gamepad_range_test.cpp`
tries each degree.

The table shows how the runtime scales the controls before that reach and that trigger cutoff.

| On the pad | The number the game gets, against the console's pad at the same place |
| --- | --- |
| Xbox pads, the console's own pad on a PC, any pad that Windows's gamepad library reads | the same |
| a PlayStation pad's stick, 256 steps | the same at each step; one step is a hundredth of the push |
| a Nintendo pad's stick | at most 1 of 32767 off |
| a trigger of 1024 steps | the 256 steps of the console, the same on both systems |
| A, B, X, Y, black, white; a trigger that is a key | all the way down or up: today's pads do not say how hard they are pressed |

## Rumble

The runtime sends the two motor speeds when they change. On Linux the device must be writable and support
`FF_RUMBLE`. The left motor is the strong one. The runtime refreshes the effect every 30 seconds and the kernel
removes it when the device closes. On Windows the runtime uses the gamepad library or the pad's own reports.
The runtime stops the motors at `exit`. The Windows crash and time limit handlers also ask them to stop.

## A quick tap between two reads

The console's game reads its gamepads once a picture, 33.4 ms (40 with the 50 Hz standard), and sees what is down at
that moment. A real gamepad is read just so, and in a picture that takes longer `input_presses.h` looks where the console
would have:

| What the player did | What the game's reads give, as on the console |
| --- | --- |
| held a button | down at each |
| a tap that is down at a look | one press |
| a tap shorter than a picture that begins and ends between two looks | nothing |
| let a button go and pressed it again between two looks | down at each |
| two taps in one long picture, each down at a look | down, up, down, up at the next reads; of more taps two are kept |
| pressed and let go while the game read nothing for more than a second, as when a level loads | nothing |

For scripts and the window's keyboard the runtime keeps up to two presses per button between reads.
After a gap of more than a second it keeps one per button.

While another program is in front of the game's window (`port_gamepad_away`, for the window to call) a pad reads as
plugged in with nothing held, and its motors stand still. When focus returns, the sticks work at once. Release and
press a held button again before it counts. Starting a film clears queued presses (`port_gamepad_film`).

## Maps for pads with another layout

To add a pad for everybody: on Windows its row goes into `gamepad_windows_known.h`. On Linux the port reads SDL's own
list, so the line goes to SDL. A player's own line, below, serves one PC.

The kernel has drivers for the pads of a few makers. Of any other it only counts the buttons, whatever is written on
them: from `BTN_A` on, or from `BTN_JOYSTICK` on where the pad calls itself a joystick, as many older ones do. The
port on Linux finds out which is which, in this order:

1. **The player's own line** for the pad, or a launcher's (below).
2. **The maker's layout.** `port_evdev_maker_map` recognises two wireless layouts by the maker and the controls
   reported, one for the Switch Pro Controller and one for the Xbox One pad.
3. **The window library's list.** The port reads controller maps from SDL's file so SDL need not open every pad
   a second time. For a pad with Nintendo's letters it uses the line that goes by button position.
4. **A guess.** `port_evdev_likely_map` tries the PlayStation layout for 13 or 14 consecutive buttons starting
   at `BTN_A` and one of two arrangements of four or six axes. The Windows rule is below.

None of these pads was tried: the tests answer as the kernel would. One that is still unknown needs a line in the form
of SDL's game controller mappings:

    GUID,name,a:b2,b:b1,x:b3,y:b0,leftx:a0,lefty:a1,dpup:h0.1,...,platform:Linux,

`GUID` stands for the pad's 32 hex digits. Replace `name` with the pad's name and `...` with the remaining
controls. Button, axis and hat numbers start at 0. Put the whole line after `HALO2_PORT_GAMEPAD_MAP = ` in
`settings.txt` and restart. On Linux look for `follows the map for` in the log.

The Linux backend reads `SDL_GAMECONTROLLERCONFIG_FILE`, `SDL_GAMECONTROLLERCONFIG`, `HALO2_PORT_GAMEPAD_MAP_FILE` and
`HALO2_PORT_GAMEPAD_MAP` once, in that order; of equal lines the last wins, also over the kernel's names.
`SDL_GAMECONTROLLER_IGNORE_DEVICES` (`0x045e/0x028e,...`) leaves devices out, and
`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT` all others. On Windows neither counts for a pad that the system's gamepad
library reads. While no gamepad plays, the log names one that
needs a line, with the digits to look for in SDL's list. A line fits by the bus, the vendor and the product, or the
name; one with the same version goes first, then one with a check of the pad's name. The log names the map used.
A line can give one control several buttons: the one that pushes it furthest counts, on Windows too.

| In a line | On the device |
| --- | --- |
| `bN` | the N-th key code it reports, from `BTN_JOYSTICK` up, then from 0 |
| `aN`, `+aN`, `-aN`, `aN~` | the N-th axis but for the hats (one that slides, such as a touch pad, counts as two axes); its halves; reversed |
| `hN.M` | the N-th hat, 1 up, 2 right, 4 down, 8 left |
| `+rightx:b9`, `-righty:b7` | a sign before a stick's name: that button pushes the stick to this side alone (`+` is right and down) |
| `leftshoulder`, `rightshoulder` | the game's white and black |
| `guide`, `misc1`, `paddle1` to `paddle4`, `touchpad` | nothing: the console's pad has none |

## Gamepads on Windows

`gamepad_windows.c` loads the system's gamepad library as it runs (`xinput1_4.dll`, then `xinput1_3.dll`, then
`xinput9_1_0.dll`; `HALO2_PORT_GAMEPAD_LIBRARY` names another), since its two calls bear names of the game's
own. One thread polls library and mapped pads every 8 ms. The game reads the latest sample without waiting for the
driver. Another thread looks for new pads once a second and for the library's returning ones four times a second. It
sends motor speeds even on a change of focus. At exit the runtime sends the stop itself before it returns.

**Pads read by their own reports.** The library leaves out PlayStation 4 and 5 pads, the Switch Pro Controller and the
Joy-Con. `gamepad_reports.c` reads them, wired or wireless; the files named after it drive their motors, join two
halves and find a pad that is shown twice; `gamepad_playstation.c` and `gamepad_nintendo.c` know each kind's reports,
in the forms of open drivers. No real pad was tried on Windows. A pad takes a port with its first readable report.
During play the runtime sends reports without waiting for them to finish. At shutdown it waits up to 100 ms for each of
the last reports. After three refusals in a row the motors are left alone until the pad wakes or is connected again. A
pad sending steady reports (Nintendo's full reports or a PlayStation pad's long ones) leaves its port after two silent
seconds even if the runtime cannot write to it. A Nintendo pad that wakes with short reports is asked for its measures
and full reports again.

- **PlayStation.** A wireless pad changes to a longer form with the first motor report from any program, and is read
  in both. The game sends none before its first rumble, and repeats held speeds every two seconds. The PlayStation 4
  pad's wireless adapter has no port while no pad is at its other end.
- **Switch.** On a cable the pad is silent until the runtime has greeted it, however long that takes. Then it is asked
  for the measures of its sticks and for full reports. A wireless one that does not answer is read by its short
  reports, without measures. One that began with short reports goes back to them as the program ends. Held speeds are
  repeated 20 times a second. One to four of its lamps show its port, as on a Linux PC; left alone, a wireless one's
  blink on.
- **Joy-Con.** New halves that come together are paired in the order of the system's list, once each has said which
  one it is or five seconds are over. Windows remembers pairs by device path for this run. A spare half can step in
  when one goes, but not one that came with a partner of its own. The left half has the strong motor. Each side of the
  charging grip is asked which half sits there.
- **Shown twice.** If an Xbox pad already plays, such a pad waits for a press of its own, which the game then gets,
  unless it had a port before and the Xbox pad stayed while it was away. If the Xbox pad comes later, press times and
  sticks are compared: after twelve matching presses in a row at nearly the same delay, at least four with a stick
  pushed, the Xbox copy takes the port.

**Other pads and custom maps.** `gamepad_windows_maps.c` reads numbered controls through the Windows joystick
calls. A map must match the maker and product. If it names a platform it must say `platform:Windows`.
Digits 29 and 30 of the 32-digit GUID must be `00` (`gamepad_maps.h`).

The reader takes the last matching line in the first source that has one. It tries `HALO2_PORT_GAMEPAD_MAP`,
`HALO2_PORT_GAMEPAD_MAP_FILE`, `SDL_GAMECONTROLLERCONFIG` and `SDL_GAMECONTROLLERCONFIG_FILE` in that order.
Only the first two can replace a pad's own report reader. Doing so loses rumble.

For a pad with no line the port has maps of its own for 48 models
in `gamepad_windows_known.h` (for the PlayStation 3, with a cable for the Switch, Logitech's with their switch at D,
adapters for the PlayStation 2's pads). A pad with 13 or 14 buttons and a direction pad gets the PlayStation's order as
soon as its sticks and triggers are at rest, which a flight stick's throttle and a wheel's pedals are not; the log says
that this is a guess. This reader drives no motors. A new mapped pad joining library pads, or the reverse, waits for a
button press, unless it had a port before. The game gets that press too. Presses within 150 ms of the other kind count
as one.

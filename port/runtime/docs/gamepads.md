# Gamepads

The game has four controller ports, numbered 1 to 4. This page explains how the runtime assigns them, reads the
controls and sends rumble on Linux and [Windows](#gamepads-on-windows). See also [Gamepads on the Mac](../../macos/README.md#gamepads)
and [the Android controls](../../android/docs/playing.md#the-controllers-buttons).
For a run without a device see [A scripted gamepad](gamepad_script.md). `HALO2_PORT_GAMEPADS=0` turns off the search
for real pads on Linux, Windows and the Mac.

On Linux the runtime reads the kernel's event devices in `$HALO2_PORT_INPUT_DIR` (default `/dev/input`), whichever
window has the focus. It looks for a new pad when told of a new entry or changed attributes, and every second in any case.
It accepts a device that reports `BTN_A` and a stick or a direction pad. Some keyboards report the button alone.
It also accepts either half of a Joy-Con pair, and a device with a [controller map](#maps-for-pads-with-another-layout)
and at least one gamepad or joystick button. The motion sensor and the touch pad of a
PlayStation pad are devices of their own with the pad's numbers and none of its buttons. The user needs the right to
read a pad (the group `input`, or the desktop's access list). With no virtual pad the log can name a pad
that has stayed unreadable for three seconds. Until a device first tells
of its sticks the kernel says 0 for them, on many pads the far left and up: such a pad counts as at rest.

**Which port a pad gets.** A new pad gets the lowest free port. At startup Linux looks at devices in number order
(`event2` before `event10`), with virtual devices last. Windows looks for Xbox pads first.
The order can change between runs.

During a run a returning pad gets its old port if free. Linux checks the pad's identity and socket. If the pad
reports an identifier of its own, Linux also looks for it in another socket. When a cable replaces a radio link,
the bus and version can change too. Linux accepts that change if exactly one remembered port matches the maker,
model and identifier. Two pads that look alike to the
runtime can trade places. Windows knows an Xbox pad only by its slot in the gamepad library. If several go away,
the first one back may get the lowest free slot. Windows knows other pads by device path or by model and number.

**One pad on two links.** When a player plugs in a pad that is already playing over Bluetooth, the cable
takes over on its first report of the controls. The same rule applies in the other direction. The newer
link keeps the port even if the older one keeps reporting. Only the link in play supplies controls and
gets rumble. The other stays open. When it takes over again, the port keeps its player and any presses
waiting for the game.

Linux matches the maker, model and nonzero number from `EVIOCGUNIQ` across USB and Bluetooth. On Windows
the pad's model and Bluetooth address identify it. On a link that reports only changes, two quiet seconds
alone leave the port in place. A report on the other link after that silence can take it back. Some makers
give all their pads one number, so two pads on cables are always two players.
Bluetooth gives twelve hexadecimal digits in the HID serial number. On a cable a DualSense gives the
address in feature report `0x09`, a DualShock 4 in `0x12` and a Switch Pro Controller in its reply to
device information request `0x02`. A failed read or a number of all zeros leaves the links separate.
If the last working link goes before Windows gets controls from its replacement, the game sees a
disconnect. The new link tries the remembered port when it reports.

On Android a pad with the same descriptor gets its old port back if free, and a new pad takes the lowest free
port, even port 1 where the touch controls play. After a minute without any pads, the first pad used plays for
player one, whichever port it had before.

**Who is player one.** The game remembers the last profile used on each port. By default the keyboard takes the
lowest free port. If it gets port 1, the first two gamepads get ports 2 and 3, even if nobody uses the keyboard.
If the keyboard has its own port and the game still knows the first pad, the first Start or A outside a film
puts the device that sent it first (`input.c`). If several presses are waiting, the lowest port wins.
That order lasts for the rest of the run. A press that ends a film does not count.

There is no swap when the keyboard shares a port, as it does with four gamepads or with
`HALO2_PORT_WINDOW_PLAYER=first`. See [The controls](../../window/docs/controls.md) for the sharing rules.
A gamepad script has an order of its own.

**A gamepad in two halves.** On Linux the kernel shows each of Nintendo's Joy-Con as a separate device. A left
and a right half play as one gamepad: new ones in the order they come, and two that have played together find each
other again. One alone waits without a port, and the log says so. To join two that played with others, switch those
others off and hold L and R on the two at once. When one half goes, the gamepad is gone for the game. The small
buttons on each half's edge do nothing. The runtime ignores a launcher's map for a single half, since that would
make it play alone with one stick. It accepts a player's map in `HALO2_PORT_GAMEPAD_MAP` or `HALO2_PORT_GAMEPAD_MAP_FILE`.

**A pad shown twice.** On Linux a program such as Steam can present a second, virtual copy of a real pad. A virtual
pad beside a real one waits for a press that the real one does not share, and the log says so. The port takes at
least 150 ms from the press to be sure of that. If the pad then gets a port, the game gets the press too. A virtual
pad can take a silent pad's port. With no real pad it plays at once. Its port goes to a real pad that comes before its
first press, and later to one that shares twelve presses in a row with it at a nearly constant delay. A real pad that
the program has closed is no fault.

**Unplugging a pad** brings up the game's own dialog. It pauses the campaign but leaves a shared match running.
When a pad shares the keyboard's port (`port_gamepad_lend`, `port_gamepad_beside`), the game reads both and sends
rumble to the pad. If that pad goes, [a key, mouse button or turn of the wheel mapped to a gamepad button or stick
push](../../window/docs/controls.md) answers the dialog (the walk key alone does not).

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

`HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y, `0` leaves them in place. On Linux the default is to swap them
for PlayStation and Nintendo pads read by the kernel's button names. With a built-in map or a map from SDL's
library the default is to follow the map. A map supplied by the player or a launcher overrides the setting on Linux.

**The picture of a gamepad.** The sign-in screen and two pages of the settings show the gamepad that is plugged in. The
console had two kinds, and the game asks which one it is only for these pictures. The port says the big one, or with
`HALO2_PORT_GAMEPAD_KIND=slim` the later, slimmer one.

**What the game gets.** The game takes a dead zone off each axis of a stick (9000 of 32767, about 27 % of the
travel), shapes the stick's response and handles aim and recoil. No other part of the port has a dead zone for sticks.

For A, B, X, Y, black, white and both triggers, the console reports 0 for pressures below 32 out of 255.
It passes 32 through 255 unchanged. [The runtime](../input_presses.h) does this before it counts presses,
so a worn trigger resting at 26 cannot leave a pull waiting for the game. Keyboard and touch buttons
already send 0 or 255.

The threshold for a **new press** still moves. After a hard pull the player can ease off partway and
pull again. The runtime uses the game's margins of 32 and 64 to tell those pulls apart between reads.

**The sticks' reach.** The game was made for a stick whose axes come to their ends before the stick comes to its edge.
It stretches a push that is not straight, and the view turns faster once an axis is near its end. A stick that is
exactly round stays short of that end between straight and diagonal, so the view would turn more slowly there. On every
system `stick_reach.h` lengthens a real gamepad's push past four fifths of the travel, by a tenth at the edge. Up to
there, where a player aims, the numbers are the pad's own. The keyboard, the mouse, gamepad scripts and a phone's touch
controls are left alone. The extra 10 % is the port's own choice. A round stick needs at least 6 % extra to give
a full push in every direction. `gamepad_range_test.cpp` checks movement and turning at each degree.

The table shows how the runtime scales the controls before that reach and that pressure cutoff.

| On the pad | The number the game gets, against the console's pad at the same place |
| --- | --- |
| Xbox pads, the console's own pad on a PC, any pad that Windows's gamepad library reads | the same |
| a PlayStation pad's stick, 256 steps | the same at each step; one step is about a hundredth of the push beyond the dead zone |
| a Nintendo pad's stick | at most 1 of 32767 off |
| a trigger of 1024 steps | the 256 steps of the console, the same on both systems |
| A, B, X, Y, black, white; a trigger that is a key | all the way down or up: today's pads do not say how hard they are pressed |

## Rumble

The runtime sends the two motor speeds when they change. On Linux the device must be writable and support
`FF_RUMBLE`. The left motor is the strong one. The runtime refreshes the effect every 30 seconds and the kernel
removes it when the device closes. On Windows the runtime uses the gamepad library or the pad's own reports.
After three consecutive failed motor writes to a Windows pad read by its own reports, the runtime waits
three seconds before trying again. If the last accepted speed was nonzero and the game wants a stop,
the next write tries the stop immediately. A write that fails after Windows took it counts too.
The runtime asks the motors to stop at `exit`. So do the Windows crash and time limit handlers.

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
| two taps in one long picture, with a look at each tap and one at the release between them | down, up, down, up at the next reads; of more taps two are kept |
| pressed and let go while the game read nothing for more than a second, as when a level loads | nothing |

For scripts and the window's keyboard the runtime keeps up to two presses per button, counting one still down
at the last read.
After a gap of more than a second it keeps at most one waiting press per button. In a film a gap that long
on one port clears waiting presses on all ports.

When the window loses focus it calls `port_gamepad_away`. A real pad stays connected and the runtime keeps reading
it. The game sees nothing held and the motors stop. A window that has never had focus leaves the pads active.
When focus returns, the sticks work at once. Release and press a held button again before it counts.
The release counts even between two console samples. Starting a film clears queued presses (`port_gamepad_film`).

## Trying the orders of input

Run `python3 -B port/small_tests.py input_pressure` on 64-bit Linux to check all 256 pressures on all eight
buttons. The [test](../linux/input_pressure_test.c) also tries changes, reads and reconnections in different
orders. It compares two pads, one of which already reports light pressure as zero.

On 64-bit Linux set `JAVA_HOME` to the JDK 21 used for the Android tests and run
`python3 -B port/runtime/input_test_search.py`. No phone, pad or display is needed. The app's own tests
([run.sh](../../android/app/test/run.sh)) run it at their end.
[InputSearch.java](../../android/app/test/InputSearch.java) lists the steps and what the player expects.
[input_test_sources.h](../input_test_sources.h) feeds events, samples and reports to the drivers and reads
the results through the game's input calls. The shared case interleaves mouse clicks with a pad's trigger and Start.

[The two-link tests](../linux/gamepad_links_test.h) supply the kernel and HID answers for made-up pads.
The search opens, closes and rediscovers links, presses and releases Start and a trigger, repeats reports
and lets a link fall silent. It checks the player, the controls and the motors after each step. A separate
search tries up to eight changes of motor speed, delays and refusals.

The searches try shorter orders first, skipping states already reached. The sampling test tries six steps and finishes with
two reads in the same picture. For arrivals and departures it tries seven steps and checks who can press Start.
The first failure of each rule gives the shortest order to try again. The run also prints where sampling a pad
or holding a touch press gives a different result from one read per tap. Add `--strict` to count those as failures too.

## Maps for pads with another layout

To add a pad for everybody: on Windows its row goes into `gamepad_windows_known.h`. On Linux the port reads SDL's own
list, so the line goes to SDL. A player's own line, below, serves one PC.

For some pads the Linux kernel names each button. For others it simply numbers them from `BTN_A`, or from
`BTN_JOYSTICK` if the device calls itself a joystick. `port_evdev_choose_map` in `gamepad_evdev_maps.c` tries
the following in order:

1. **The player's own line** for the pad, or a launcher's (below). If neither fits, the runtime usually keeps
   the kernel's layout. It tries the remaining steps only if the first button code is below `BTN_A` or the buttons
   run from `BTN_A` without a gap and the pad has neither `ABS_GAS` nor `ABS_BRAKE`.
2. **The maker's layout.** `port_evdev_maker_map` recognizes two wireless layouts by the maker and the controls
   reported, one for the Switch Pro Controller and one for the Xbox One pad.
3. **The window library's list.** The port reads the maps built into the loaded SDL library so SDL need not open
   every pad a second time. For a pad with Nintendo's letters it uses the line that goes by button position.
4. **A guess.** `port_evdev_likely_map` tries the PlayStation layout for 13 or 14 consecutive buttons starting
   at `BTN_A` and one of two arrangements of four or six axes. The Windows rule is below.

None of these pads was tried on real hardware: the Linux tests use stand-ins for the pads. To give an unknown pad
a map, unplug the other pads and look in the log for `HALO2_PORT_GAMEPAD_MAP`. The message gives the digits to look
for in the first field of SDL's controller mappings. Find the line for your pad and system. A Linux line has this
form:

    GUID,name,a:b2,b:b1,x:b3,y:b0,leftx:a0,lefty:a1,dpup:h0.1,...,platform:Linux,

`GUID` is the pad's 32-digit hexadecimal identifier. `name` is the pad's name and `...` stands for the remaining
controls. Button, axis and hat numbers start at 0. A hat is a direction switch.
In [the folder of your saves](../../docs/saves.md), open `settings.txt`. Remove the `#` before
`HALO2_PORT_GAMEPAD_MAP` and put the whole line after `=`. Save the file and restart the game.
On Linux look for `follows the map for` in the log. On Windows look for `by a list of its buttons`.

The Linux backend reads `SDL_GAMECONTROLLERCONFIG_FILE`, `SDL_GAMECONTROLLERCONFIG`, `HALO2_PORT_GAMEPAD_MAP_FILE` and
`HALO2_PORT_GAMEPAD_MAP` once, in that order. The last equally good match wins.
The bus, vendor, product and driver bytes must match. For a device without vendor and product numbers the bus and
the name in the GUID must match instead. A nonzero `crc` field must match the checksum of the device name.
`port_evdev_find_map` prefers a matching version, then a matching `crc`, then a zero or matching GUID checksum.

`SDL_GAMECONTROLLER_IGNORE_DEVICES` (`0x045e/0x028e,...`) skips the listed devices.
`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT` skips devices outside its list. Neither applies to pads read through
the Windows gamepad library.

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
`xinput9_1_0.dll`). `HALO2_PORT_GAMEPAD_LIBRARY` names another library. The runtime looks up `XInputGetState`
and `XInputSetState` in the library because the game uses the same names for calls that take a handle in place
of a pad number. One thread polls library and mapped pads every 8 ms. The game reads the latest sample without waiting for the
driver. The search thread looks for new pads once a second and for returning pads four times a second.
It polls the pads too if the reader cannot start. It
sends motor speeds even on a change of focus. At exit the runtime itself asks the motors to stop.

**Pads read by their own reports.** The library leaves out PlayStation 4 and 5 pads, the Switch Pro Controller and the
Joy-Con. `gamepad_reports.c` reads them, wired or wireless, with one thread per pad. `gamepad_reports_send.c`
drives the motors, `gamepad_reports_halves.c` joins two halves and `gamepad_reports_twice.c` detects duplicates.
`gamepad_playstation.c` and `gamepad_nintendo.c` know each kind's reports, in the forms of open drivers.
No real pad was tried on Windows. A pad needs a readable report before it can take a port. At startup it waits
up to five seconds for each earlier device in the system's list to start.
During play the runtime sends reports without waiting for them to finish. At shutdown it waits up to 100 ms for each of
the last reports. A link sending steady reports leaves its port after two silent seconds even if the runtime
cannot write to it. These are Nintendo's full reports and a PlayStation pad's long ones. A Nintendo pad that
wakes with short reports is asked for its measures and full reports again.

- **PlayStation.** A wireless pad changes to a longer form with the first motor report from any program, and is read
  in both. The game sends none before its first rumble, and repeats held speeds every two seconds. The PlayStation 4
  pad's wireless adapter has no port while no pad is at its other end.
- **Switch.** On a cable the pad is silent until the runtime has greeted it, however long that takes. Then it is asked
  for the measures of its sticks and for full reports. A wireless one that does not answer is read by its short
  reports, without measures. At exit the runtime asks wireless pads it switched to full reports to switch back.
  Held speeds are repeated 20 times a second. One to four lamps show the port, as on a Linux PC. On a wireless pad
  left alone they keep blinking.
- **Joy-Con.** New halves that come together are paired in the order of the system's list, once each has said which
  one it is or five seconds are over. Windows remembers pairs by device path for this run. A spare half can step in.
  To pair halves that remember different partners, hold L and R together. The left half has the strong motor.
  Each side of the charging grip is asked which half sits there.
- **Shown twice.** A program can also present one of these pads as an Xbox pad. If an Xbox pad already plays,
  a new pad waits for a press that no Xbox pad shares. The game gets that press if a port is free.
  A returning pad can reclaim its port at once if it has already shown that it is separate or if no Xbox pad
  arrived while it was away. If the Xbox pad comes later, the runtime compares press times and stick positions.
  After twelve matches in a row at nearly the same delay, at least four with a stick pushed the same way,
  the Xbox copy tries to take the pad's port.

**Other pads and custom maps.** `gamepad_windows_maps.c` reads numbered controls through the Windows joystick
calls. In a Windows map `bN` is bit N of the reported buttons. Count the axes the pad has in the order X, Y, Z,
U, V, R. The direction pad is the only hat. A map must match the maker and product. If it names a platform
it must say `platform:Windows`.
Digits 29 and 30 of the 32-digit GUID must be `00` (`gamepad_maps.h`).

The reader takes the last matching line in the first source that has one. It tries `HALO2_PORT_GAMEPAD_MAP`,
`HALO2_PORT_GAMEPAD_MAP_FILE`, `SDL_GAMECONTROLLERCONFIG` and `SDL_GAMECONTROLLERCONFIG_FILE` in that order.
Only the first two can replace a pad's own report reader. Doing so loses rumble.

For a pad with no line the port has maps of its own for 48 models
in `gamepad_windows_known.h` (for the PlayStation 3, with a cable for the Switch, Logitech's with their switch at D,
adapters for the PlayStation 2's pads). For an unknown pad with 13 or 14 buttons and a direction pad, the runtime
tries two PlayStation layouts. One needs X, Y, Z and R centered. The other needs six axes, with two of the last
three near their minimum and one near its center. Let go of the sticks and triggers while the game looks for the pad.
The log says when the runtime guessed the layout. This reader drives no motors.
A new mapped pad joining library pads, or the reverse, waits for a press unless it had a port before.
The runtime waits at least 150 ms, then looks for a press on the other kind of pad from 150 ms before the
new press through the check. A match means one pad seen twice. Otherwise the game gets the new press.

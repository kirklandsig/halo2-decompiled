# The controls

## In menus

| Press | What it does |
| --- | --- |
| W, A, S, D or the arrow keys | Move or change a choice |
| Space, Enter or a left click | Choose (A) |
| Escape, Backspace or B | Go back (B) |
| Tab or Y | Y |
| X | X |
| Q | White |
| E | Black |

Press Escape at the title to start. In play it opens the pause menu.
Release it and press it again to go back. A key or mouse button held
as the controls change does nothing until you release it.

**Entering a name** keeps the play bindings for the game's on-screen
keyboard. Use the arrows to move, Enter to pick a letter and Escape to
accept the name. E or R erases a letter, F inserts a space, and C or Z
switches case. The mouse buttons move the cursor.

## In play

| Press | The gamepad's | In the game's own layout |
| --- | --- | --- |
| W, A, S, D | left stick | move (at full speed) |
| left Shift, held with them | left stick, half way | walk |
| mouse; I, J, K, L | right stick | look |
| left mouse button | right trigger | fire |
| right mouse button | left trigger | throw a grenade; with a weapon in each hand, fire the left one |
| space, Enter | A | jump |
| Q, Backspace | B | strike |
| E, R | X | reload; held (from about a fifth of a second on), change the weapon in the hand for the one on the ground, get in or out, use |
| 1, a notch of the mouse wheel | Y | the other weapon carried; 1 held, take the one on the ground into the left hand |
| G | black | the other kind of grenade |
| F | white | in the campaign the light, or the camouflage for a player who has that instead |
| left Control, C | left stick pressed | hold to crouch, even at a full run |
| middle mouse button, Z | right stick pressed | zoom, and back |
| arrow keys | the pad's directions | direction pad |
| Escape | start | the pause screen |
| Tab | back | the scores of a shared game, while held |
| F11, Alt+Enter | none: the window's own | full screen on and off |

The game knows only its gamepad. Its hints on the screen show the gamepad's buttons (for a
held X hold E, for a held Y hold 1), and a layout changed on its settings screen moves the
keys with the buttons. With a weapon in each hand a short press of 1 puts the left one down.
The letters are a US keyboard's and stand for places: W is the key marked Z on a French
keyboard.

By default the window holds the mouse while it has the focus. Alt+Tab frees
it. Clicking back into the window takes it again without firing a shot.

At the default sensitivity, 1,000 units of mouse motion a second on either axis
push the right stick all the way on that axis. Windows uses raw counts for relative motion.
`HALO2_PORT_WINDOW_MOUSE` multiplies the speed. At `2` it takes only 500 units a second.
The game's own look sensitivity also applies. With
`HALO2_PORT_WINDOW_MOUSE_AIM=1` the mouse is no stick and turns the view itself
([Aiming with the mouse itself](mouse_aim.md)).
In either mode, `HALO2_PORT_WINDOW_MOUSE_ZOOM=0.5` halves mouse sensitivity
while zoomed in, on top of the game's own slowdown.

When the keyboard has its own port, press Escape, Enter or Space or click the left mouse button at the title
to play first. See [how the game assigns ports](../../runtime/docs/gamepads.md#gamepads).

With `HALO2_PORT_WINDOW_PLAYER=first` the keyboard shares the first gamepad's port
unless a [gamepad script](scripts_and_counts.md#a-gamepad-script-beside-the-window) takes priority.
See [the Mac app](../../macos/README.md#the-application-halo-2-portapp) and [its gamepads](../../macos/README.md#gamepads). With neither a script nor `first`,
if all four ports are taken when the window opens, the keyboard shares the fourth. The game reads both devices as one player.

In split screen the keys follow the player at the keyboard, even as
player two. You get the menu keys when the game pauses or a menu takes
your controller's buttons. You keep the play keys when a script holds
the view still, during a scene or when another player alone opens a menu.
When sharing the first port they follow player one.

If the shared gamepad is unplugged and the game asks for it, press
a key or mouse button that works a gamepad button or pushes a stick,
or turn the wheel if it does either. The walk key alone and mouse
motion alone do not answer.

With another program in front the game goes on, as the console would, and nothing the
player does there reaches it. The keys and buttons are let go and the mouse is free. Even
a click already handed to the runtime loses its turn if the game has yet to read it.
The window tells the runtime that the player is away from the gamepads (`port_gamepad_away`,
where the runtime has that call): they stay plugged in with nothing held and their motors
still. A window that never had the focus, as on a desktop with no keyboard at all, leaves
them to the game. Scripts play on.

## Your own keys

This is about the keyboard and the mouse. For a gamepad on a PC see
[Maps for pads](../../runtime/docs/gamepads.md#maps-for-pads-with-another-layout). In the Android app you choose
[the controller's buttons](../../android/docs/playing.md#the-controllers-buttons) on a page of its own.

On Linux and Windows, start the game once to make `settings.txt` in
[the folder of your saves](../../docs/saves.md). Open it, find
`HALO2_PORT_WINDOW_MAP` and remove the `#` in front. In the Mac app,
add the setting to [`options.txt`](../../macos/README.md) instead.
Write the gamepad button first, then a colon and the key. Separate the pairs
with commas.

    HALO2_PORT_WINDOW_MAP = lefttrigger:f, white:v, rightstick:mouseright

Save the file and start the game again. With the game's own layout,
F now throws a grenade, V switches the light and the right mouse
button zooms. The middle mouse button and Z no longer zoom.

- A button that is named has just the keys the line gives it. Named twice it has two
  (`a:f, a:enter`).
- A key that the line gives away is taken from the button that had it. Where that leaves a
  button with no key, the log says so.
- All else stays. Capital letters and spaces around the names do not matter.
- A part that cannot be used is left out, and a line of the log names it and what would be right:
  `map: "white:shift" is left out: ...`, with the names there are. `check-pc` tells the player
  that the log has such a line, or that a file of keys could not be used.

### Keys for single actions

To zoom with a right click on foot, fire the left weapon with the same
click when carrying two, and throw a grenade with G, write

    HALO2_PORT_WINDOW_MAP = leftweapon:mouseright, zoom:mouseright, grenade:g

With the default map this takes G from Black and the right click from
the left trigger. The log names both buttons. Add `black:h` to the same
line to switch grenade types with H. You can add vehicle actions too.

| Name | What the key does | When it works |
| --- | --- | --- |
| `zoom` | Zoom in or out | On foot without a second weapon in hand |
| `grenade` | Throw or plant the selected grenade | On foot without a second weapon in hand, riding where you can use your own weapons, or boarding where you can plant a grenade |
| `leftweapon` | Fire the left weapon | On foot with a weapon in each hand |
| `boost` | Boost | Driving a vehicle with boost |
| `brake` | Brake | Driving on wheels, tracks or skids |
| `handbrake` | Hold the handbrake | Driving a vehicle with a handbrake |
| `secondary` | Use the vehicle's secondary fire | Controlling a gun with a secondary input or a second gun with a primary input, even from the driver's seat. If neither applies, a third input on B works outside multiplayer |
| `trick` | Request a roll or loop | Flying a vehicle that can do tricks, while steering sideways or back without boost |

The first action on a key that fits the situation presses its button in
your gamepad layout, so the game's usual limits and any other effects
of that button still apply. When you gain or lose a second weapon,
change seats, enter or leave a vehicle, release the action key and press
it again.

### Menu keys

Actions work only in play. The log points out any you put in
`HALO2_PORT_WINDOW_MENU_MAP`. Unless you set that line, a key you assign
to a gamepad button in the play map or its file keeps that job in menus
and the other keys keep their menu defaults. For example, `a:f` makes F
jump and also choose, alongside Space, Enter and a left click.
Removing a play binding with `none` leaves the menu defaults in place.
To remove a menu binding too, use `none` on the menu line.
At the title, Escape starts the game by default. A button you assign
to Escape in the menu map takes precedence.

A menu line starts from the menu defaults alone and uses the same rules.
With these two lines F jumps in play and goes back in menus.

    HALO2_PORT_WINDOW_MAP = a:f
    HALO2_PORT_WINDOW_MENU_MAP = b:f, b:escape, b:backspace

### Button and key names

The game's settings screen can change what a gamepad button does.

| Button | The game's |
| --- | --- |
| `a`, `b`, `x`, `y`, `black`, `white`, `start`, `back`, `lefttrigger`, `righttrigger` | those; `rightshoulder` is black too, and `leftshoulder` white, as in a gamepad's line |
| `dpup`, `dpdown`, `dpleft`, `dpright` | the directions |
| `leftstick`, `rightstick` | the sticks pressed |
| `leftstickup`, `leftstickdown`, `leftstickleft`, `leftstickright`, and the same with `rightstick` | a stick pushed to its end while the key is held. In a gamepad's line `-lefty`, `+lefty`, `-leftx`, `+leftx`, `-righty`, `+righty`, `-rightx`, `+rightx`: up is minus there |
| `leftx`, `lefty`, `rightx`, `righty` | a stick moved by the mouse, across and down |
| `walk` | while held, the left stick's keys push only `HALO2_PORT_WINDOW_WALK` of the way |

| Key | Input |
| --- | --- |
| `a` to `z`, `0` to `9`, `f1` to `f12` | the keys, by their place on a US keyboard |
| `space`, `enter`, `return`, `escape`, `backspace`, `tab`, `up`, `down`, `left`, `right`, `lshift`, `rshift`, `lctrl`, `rctrl`, `lalt`, `ralt`, `lgui`, `rgui`, `minus`, `equals`, `leftbracket`, `rightbracket`, `backslash`, `semicolon`, `apostrophe`, `grave`, `comma`, `period`, `slash`, `capslock`, `insert`, `delete`, `home`, `end`, `pageup`, `pagedown`, `kp0` to `kp9`, `kp_enter`, `kp_plus`, `kp_minus`, `kp_multiply`, `kp_divide`, `kp_period`, `numlock`, `scrolllock`, `printscreen`, `pause` | those |
| `keyN` | the key with the USB number N, 0 to 511: `key100` beside the left Shift of European keyboards, `key104` to `key115` F13 to F24, `key133` and `key135` to `key139` on Japanese and Brazilian ones |
| `mouseleft`, `mousemiddle`, `mouseright`, `mouse4`, `mouse5` | the mouse's buttons |
| `wheelup`, `wheeldown` | a notch of the wheel: down for two reads, then up for one, longer if waiting for an update |
| `mousex`, `mousey` (`mousex~`, `mousey~` turned round) | the mouse's motion, for a stick alone |
| `none` | no key: `back:none` puts a button out of reach |

The key for the full screen can be no button's (`HALO2_PORT_WINDOW_FULLSCREEN_KEY`).
To use F11 for a button, give full screen another key or set
`HALO2_PORT_WINDOW_FULLSCREEN_KEY = none`. Alt+Enter still works.

By default no key logs [what drew the middle of the screen](../../graphics/docs/measuring.md#what-drew-the-middle-of-the-screen).
With `HALO2_PORT_LOOK_KEY = f9`, F9 is reserved for that alone, even if assigned
to a button or full screen. Holding it down counts as one press.

## The map

**A whole map** replaces all the keys at once. Begin the line with
`keyboard`, then a name, then the pairs. For example,

    keyboard,my map,a:space,b:q,-lefty:w,rightx:mousex

This example leaves most controls unbound. It uses the same form as
[the runtime's gamepad maps](../../runtime/docs/gamepads.md#maps-for-pads-with-another-layout).
A line of button and key pairs without `keyboard` changes the existing map.

**Several lines.** Put the lines in a text file, one map or list of
changes per line. Save it as UTF-8 or as UTF-16 with a byte order mark.
On Linux and Windows, save `keys.txt` beside `settings.txt` and put this
line in `settings.txt`:

    HALO2_PORT_WINDOW_MAP_FILE = keys.txt

Save `settings.txt` and restart the game. The window starts with the default
map, reads `keys.txt` from top to bottom, then applies `HALO2_PORT_WINDOW_MAP`.
Changes add up. A whole map replaces
everything before it. Lines beginning with `#` are ignored. A line with
`platform:Linux`, `platform:Windows` or `platform:Mac` applies on that system
alone.

The window skips gamepad lines. To use one file for both, give
`HALO2_PORT_GAMEPAD_MAP_FILE` the same file name.

The default map is `port_window_default_map` in `window_map.c`. To print it
as a table, run `python3 port/window/demo.py --controls` from the repository's root.

**Taps.** The game reads its gamepads once per picture. A key pressed and released between reads
still reaches the game. The window can keep two presses waiting and shows the key up between
them. On Windows a release shorter than 33 ms can merge two key or mouse button presses
while the first still counts or waits. The wheel can have up to four notches waiting.

In a level the game acts on its input 30 times a second. A picture can
pass without an update, and some buttons take two reads to register.
While the level's clock runs, the window keeps each change, down or up,
for two reads and until the update count changes after the second read,
up to a tenth of a second from the first.
Holding a key longer adds no extra time.

**The mouse as a stick.** Its speed is measured over at least 8 ms at a time. A moving
mouse puts the stick just past the game's own dead zone, which the game takes off again,
so the slowest motion turns the view and the game sees the speed in a straight line. The
walk key's part is placed the same way: 0.5 is half of the stick's way as the game sees
it.

**Starting a crouch.** On the first read of the left stick button the game
requires less than half strength to crouch on the ground. The window eases
a full push to 20,883 counts straight ahead or 14,941 on each axis of a
diagonal. The game removes 9,000 counts per axis and scales a diagonal by
the square root of two. Those are the largest whole pushes below the limit.
The next read has the full push again. A real gamepad keeps its own
stick position, even when it shares the keyboard's port.

# The controls

What each key and the mouse do, and how to give a button another key.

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
| F | white | in the campaign the light, or the camouflage for a player who has that instead |
| left Control, C | left stick pressed | hold to crouch. On the ground, let go of the movement keys before pressing it |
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

By default the window holds the mouse while it has the focus. Alt+Tab frees
it. Clicking back into the window takes it again without firing a shot.

At the default sensitivity, 1,000 pixels a second pushes the right stick
all the way. `HALO2_PORT_WINDOW_MOUSE` multiplies the speed. At `2` it
takes only 500 pixels a second. The game's own look sensitivity also
applies. With
`HALO2_PORT_WINDOW_MOUSE_AIM=1` the mouse is no stick and turns the view itself
([Aiming with the mouse itself](mouse_aim.md)).

By default the keyboard takes the lowest free gamepad port. While it has
a port of its own, whoever presses Start or A first at the title becomes
[player one](../../runtime/docs/gamepads.md).
On the keyboard that means Escape, Enter or Space. A press that skips
the opening film does not count.

With `HALO2_PORT_WINDOW_PLAYER=first` the keyboard shares the first
gamepad's port. The Mac app starts this way. Otherwise, with four
gamepads plugged in, the keyboard shares the fourth. The game reads
both devices as one player. While they share a port, a press at the
title does not change the order of the players.

If the shared gamepad is unplugged and the game asks for it, press
a key or mouse button that works a gamepad button or pushes a stick,
or turn the wheel if it does either. The walk key alone and mouse
motion alone do not answer.

With another program in front the game goes on, as the console would, and nothing the
player does there reaches it. The keys and buttons are let go, the mouse is free, and the
window tells the runtime that the player is away from the gamepads (`port_gamepad_away`,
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

Use the name of the gamepad button, such as `a`, even if you only want to change
the key for jumping. `a:f` makes F both jump and choose in a menu. Space and Enter
lose both jobs. The game's settings screen can change what a button does.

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
| `keyN` | the key with the USB number N, 0 to 511: `key100` beside the left Shift of European keyboards, `key104` to `key115` F13 to F24, `key133` to `key139` those of Japanese and Brazilian ones |
| `mouseleft`, `mousemiddle`, `mouseright`, `mouse4`, `mouse5` | the mouse's buttons |
| `wheelup`, `wheeldown` | a notch of the wheel: down for two of the game's reads, then up for one |
| `mousex`, `mousey` (`mousex~`, `mousey~` turned round) | the mouse's motion, for a stick alone |
| `none` | no key: `back:none` puts a button out of reach |

The key for the full screen can be no button's (`HALO2_PORT_WINDOW_FULLSCREEN_KEY`).
To use F11 for a button, give full screen another key or set
`HALO2_PORT_WINDOW_FULLSCREEN_KEY = none`. Alt+Enter still works.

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
them. On Windows it uses the times of the key and mouse button messages to ignore a release
shorter than 33 ms between presses. The wheel can have up to four notches waiting.

In a level the game acts on its input 30 times a second. A picture can
pass without an update, and some buttons take two reads to register.
While the level's clock runs, the window keeps each change, down or up,
for two reads and until an update has seen it, up to a tenth of a second.
Holding a key longer adds no extra time.

**The mouse as a stick.** Its speed is measured over at least 8 ms at a time. A moving
mouse puts the stick just past the game's own dead zone, which the game takes off again,
so the slowest motion turns the view and the game sees the speed in a straight line. The
walk key's part is placed the same way: 0.5 is half of the stick's way as the game sees
it.

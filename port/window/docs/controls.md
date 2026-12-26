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
([Aiming with the mouse itself](mouse_aim.md)).

The keyboard is a player of its own, in the lowest free port. Whoever presses first at the
title, the keyboard or a gamepad, is the game's first gamepad all the same
([runtime/README.md](../../runtime/docs/gamepads.md)). With `HALO2_PORT_WINDOW_PLAYER=first`
the keyboard and the first gamepad are one player: the game reads both. With four gamepads
plugged in it is the same for the last of them, whether it came before the window or after
it, since the game has four ports. When the game asks for a gamepad that was pulled
out, a key, a button or the wheel answers; the mouse moved alone, as on a desk that is
bumped, does not.

With another program in front the game goes on, as the console would, and nothing the
player does there reaches it. The keys and buttons are let go, the mouse is free, and the
window tells the runtime that the player is away from the gamepads (`port_gamepad_away`,
where the runtime has that call): they stay plugged in with nothing held and their motors
still. A window that never had the focus, as on a desktop with no keyboard at all, leaves
them to the game. Scripts play on.

## Your own keys

    HALO2_PORT_WINDOW_MAP = lefttrigger:f, white:v, rightstick:mouseright

in `settings.txt` changes single keys: a button of the gamepad, a colon and the key, with commas
between. F throws the grenade then, V is the light and the right mouse button zooms.

- A button that is named has just the keys the line gives it. Named twice it has two
  (`a:f, a:enter`).
- A key that the line gives away is taken from the button that had it. Where that leaves a
  button with no key, the log says so.
- All else stays. Spaces and capital letters do not matter.
- A part that cannot be used is left out, and a line of the log names it and what would be right:
  `map: "white:shift" is left out: ...`, with the names there are. `check-pc` tells the player
  that the log has such a line, or that a file of keys could not be used.

The names are the gamepad's, and there are none for what a button does. A button does several
things: whoever gave "jump" another key would find that Enter no longer chooses in the menus. And
the game's own settings screen gives the buttons other tasks.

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

## The map

**A whole map** is a line that begins with the word `keyboard`, then a name, then the pairs, as in `keyboard,my
map,a:space,b:q,-lefty:w,rightx:mousex`. This is the form of the runtime's gamepad lines ([Maps for pads with another
layout](../../runtime/docs/gamepads.md#maps-for-pads-with-another-layout). What it leaves out does nothing. Any other
line is a list of changes.

**Several lines.** `HALO2_PORT_WINDOW_MAP_FILE` names a file of lines of either form; one that
begins with `#` is not read, and the file may be UTF-8 or UTF-16. They are read in order, the file's
first, each into the map as it is by then: changes add up, and a whole map takes the place of all
before it. A line with `platform:Linux` or `platform:Windows` counts on that system alone. A
gamepad's line, which begins with the pad's number, is left to the gamepads: one file may hold both.

The port's own map is `window_map.c`'s `port_window_default_map`; `demo.py --controls` prints it
as a table.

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

# Every key, in a real game

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE

The window's own tests show that a key moves the right part of a gamepad. This one shows that the game then
does what [The controls](../../window/docs/controls.md) tells the player. No gamepad is there, but in `keys-own`: the
window's scripted keyboard and mouse do everything, from the title on. One key after another is pressed, and the
player's own records are read from the game's memory before, during and after it.

| Case | Where | Keys and what must come of them |
| --- | --- | --- |
| `keys-campaign` | a campaign level that begins with two weapons and four grenades; the profile is given the levels for that, and the player two grenades of the second kind | the ways, the walk and the crouch at less than full speed; the view with the mouse and with keys; the jump; the shot, the reload with R and with E; the other weapon with 1 and both ways of the wheel; the zoom; the strike; the throw, and the other kind of grenade; the light on and off; the pause screen, its rows, both ways out of it |
| `keys-shared` | a split screen game of one player | the lobby's settings opened and left with the arrow keys, Enter and Backspace; the list of scores while Tab is held; a weapon off the ground into the left hand with 1 held, a shot from each hand, the left one put down, R tapped to reload; at a weapon on the ground E held, which must put that one into the right hand; the pause screen and its rows |
| `keys-ride` | the same on another map, one with vehicles near the start | E held at a free seat, which the game offers on that side of the vehicle alone, must put the player on that very seat, and E held once more must let the player out. At the wheel W must drive it ahead; on the seat beside it the left mouse button fires the player's own weapon; at the gun the mouse turns the view and the left button fires the gun. A vehicle that lies on its back must stand on its wheels after E is held at it |
| `keys-switch` | the same on a map with a switch | E held, once the game has the switch in reach, must turn it |
| `keys-own` | the level of `keys-campaign`, with a file of own keys, `HALO2_PORT_WINDOW_MOUSE_AIM=1` and `HALO2_PORT_WINDOW_PLAYER=first` in the player's `settings.txt` | each key does what the file gives it, and a key it took away does nothing; the view turns by the mouse's way, to 0.7 of a degree. On Linux a made-up gamepad is the same player's: its buttons and sticks count beside the keys and at the same moment, the game asks for it when it is pulled out, Enter answers, the keys alone play on, and it plays again once it is back |

The way to the switch, or to a vehicle behind something, is worked out from the map's own floors, as the running game
holds them (`port/online/menu_fight.py`). The floors do not show what stands on them, and the start places are random:
from some of them on the switch's map a thing is in the way that the player does not get round. The case then ends with
"no switch came into reach" and says nothing of the key: run it again. The vehicle on its back is made: the script gives
the physics library's body a push upwards and a spin, as a blast does, while the player drives it. All that follows is
the game's own. The vehicle can come down on the player, who dies of it; the script then walks back to it from where the
next body stands.

For each press in play the script waits up to 40 s for the window to report it, then allows up to
40 s for 75 game ticks (2.5 s), stopping the tick wait when paused. A failed check ends the script
with status 1. The options and start are those of `trouble.py`.

Two of the game's own rules make a press that is a little too long do something else, on a slow machine
sooner than on a fast one, so the script taps where they apply:

- E and R are one button to the game, and it counts that button as held from about a fifth of a second
  on. R pressed longer than that beside a weapon takes the weapon, as E does. For the same reason the
  script presses E only once the game's own search has found the weapon, or a seat, in reach. "Held" is
  0.7 s of the game's own time, however long a slow machine takes for them.
- A direction held for a quarter of a second counts again in every menu. The lobby's two buttons stand in
  a ring, so there the second step leads back to the first, as if the press had been lost.

What it cannot tell is whether a press feels right, and whether the picture shows it. The rules read numbers:
that the light is on, and not that the wall ahead gets brighter.

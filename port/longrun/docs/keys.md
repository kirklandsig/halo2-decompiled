# Every key, in a real game

`keys.py` checks the default keyboard and mouse controls against what the running game does.
Use an existing build and your own game files. [The build and paths](trouble.md) are the same for both scripts.

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE

The window's tests check the mapping from keys to gamepad buttons. This test checks the actions in
[The controls](../../window/docs/controls.md) by reading the player's records before, during and after a
press. The scripted keyboard and mouse play from the title onwards. Only `keys-own` on Linux adds a gamepad.

`--list` names the cases. To repeat one, add `--only keys-switch`, for example. Each case reports how
many presses it tried and how many were wrong.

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

For a press in play the script waits up to 40 seconds for the window to report it, then up to 40 more
for 75 game ticks (2.5 seconds of play). While paused it waits up to 12 seconds for the screen or the
selected row to change. It records failed checks as it goes. A run with a failed check exits with status 1.

Two of the game's rules make the length of a press matter.

- E and R both press X. After about a fifth of a second a reload beside a weapon can become a pickup.
  So the script taps R there. To take a weapon or a seat it waits until the game offers it, then holds
  E for 21 game ticks (0.7 seconds of play), with a limit of 30 seconds on the PC's clock.
- A direction held for a quarter of a second counts again in every menu. The lobby's two buttons stand in
  a ring, so there the second step leads back to the first, as if the press had been lost.

What it cannot tell is whether a press feels right, and whether the picture shows it. The rules read numbers:
that the light is on, and not that the wall ahead gets brighter.

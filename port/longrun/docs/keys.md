# Every key, in a real game

`keys.py` checks the default keyboard and mouse controls against what the running game does.
Use an existing build and your own game files. Follow [the build and paths for `trouble.py`](trouble.md).
Use the first command for Linux or the second for Windows under Wine.

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe \
        --wine-prefix WINEFOLDER --data FOLDER --xbe FILE

The window's tests check the mapping from keys to gamepad buttons. This test checks the actions in
[The controls](../../window/docs/controls.md) by reading the player's records before, during and after a
press. The scripted keyboard and mouse play from the title onwards. Only `keys-own` adds a gamepad.

`--list` names the cases. To repeat one, add `--only keys-switch`, for example. Each case reports how
many presses it tried and how many were wrong. Look in the start's `events.tsv` for `KEY` and `FAULT`.

| Case | Where | Keys and what must come of them |
| --- | --- | --- |
| `keys-campaign` | the script unlocks a campaign level that begins with two weapons. Before testing the change of grenade it gives the player two of each kind | movement in four directions, slower movement when walking or crouching, looking with the mouse and with keys, jumping, firing, reloading with R and with E, changing weapons with 1 and both ways of the wheel, zooming, striking, throwing and changing grenades, the light on and off, the pause screen, its rows and both ways out of it |
| `keys-shared` | a split screen game of one player | the lobby's settings opened and left with the arrow keys, Enter and Backspace; the list of scores while Tab is held; a weapon off the ground into the left hand with 1 held, a shot from each hand, the left one put down; at a weapon on the ground R tapped and then E held, which must put that weapon into the right hand; the pause screen and its rows |
| `keys-ride` | the same on another map, one with vehicles near the start | E held at a free seat, which the game offers on that side of the vehicle alone, must put the player on that very seat, and E held once more must let the player out. At the wheel W must drive it ahead; on the seat beside it the left mouse button fires the player's own weapon; at the gun the mouse turns the view and the left button fires the gun. A vehicle that lies on its back must stand on its wheels after E is held at it |
| `keys-switch` | the same on a map with a switch | E held, once the game has the switch in reach, must turn it |
| `keys-own` | the level of `keys-campaign`. The script writes `my keys.txt` and sets `HALO2_PORT_WINDOW_MAP_FILE=my keys.txt`, `HALO2_PORT_WINDOW_MOUSE_AIM=1` and `HALO2_PORT_WINDOW_PLAYER=first` in its own `settings.txt` | the new keys work and W no longer moves the player. The view turns 0.05 degrees per pixel of mouse movement, with an error of less than 0.7 degrees. The same player can use a made-up gamepad and the keys at once. When the gamepad is unplugged, Enter answers the game's question. The keys work alone and the gamepad works again when plugged back in |

The script finds a way to the switch or a vehicle from the floors it reads in the game's memory
(`port/online/menu_fight.py`). The floors do not show what stands on them. From some random
starting places the player cannot get round an obstacle. If the case ends with "no switch came
into reach", the script never tried E at the switch. Run `--only keys-switch` again.

To overturn a vehicle, the script gives it an upward push and a spin while the player drives it.
The game's physics takes over from there. If the vehicle lands on the player and kills them,
the script walks back to it from where the player reappears.

For a press in play the script waits up to 90 seconds for the window to report it, then up to 40 more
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

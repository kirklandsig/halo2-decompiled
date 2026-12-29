# Playing

How to start the game on Linux or Windows, get a newer version on Windows, use the keyboard and mouse, quit and play with
others.
If you built and started it with `demo.py` under [Run it](../README.md#run-it), go straight to the title screen below.

## Your copy of the game

The port has no game files in it. You need your own copy, in one of two forms:

- the **image of the disc**, one file. The game plays straight from it, so it has to stay where it is;
- a **folder with the disc's files**: the whole `maps` folder with its map files and `fonts`; `default.xbe` beside it,
  from which the port reads some start-up values of the physics (without it the menus work and the game stops as a level
  begins); and beside both `bink`, the films' folder, without which the films are passed over.

## The first start

| | On Linux | On Windows |
| --- | --- | --- |
| 1. Unpack | the whole `.tar.gz` | the whole ZIP file: nothing runs from inside it |
| 2. What the PC lacks | `check-pc.sh`, right-click, "Run as a Program" | `check-pc.exe`, a double click |
| 3. Play | a double click on `halo2-port` | a double click on `halo2-port.exe` |

Choose the disc image or `default.xbe` when the game asks. It remembers your choice for the next start. With an image
it asks once more: **play from the image**, the usual way, or **copy its files**, 4 to 5 GB. Copy when the image is on a
slow disk or on one that you take out. After that you can delete the image. If the image is gone or moved at a later
start, the game says so and asks for it again. You can also drop the image or the folder on the program. `play.sh` and
`play.cmd` start the same game.
`READ ME FIRST.txt` has the controls and says what your PC needs ([the packages of each Linux
system](../link/docs/player_folder.md#what-the-folders-need)). On Linux run `sh play.sh --menu` in a terminal in that
folder to put the game into the desktop's menu.

After the film or the loading screen press Escape at the title. Press Enter to create a profile and Escape to accept the
suggested name. Choose "Don't Sign In" to reach the main menu.

## A newer version on Windows

Double-click `update.cmd` in the game's folder. If Windows says that it cannot verify the publisher, choose "Run" when
you have the folder from this project's releases page, else "Cancel". The file asks before it fetches the newest build
from the releases page and puts it in the place of the old one. Your saves, settings and map packs stay. If an update
was stopped in the middle, the next start of `update.cmd` first puts the old build back, without a question. The game
itself never looks for a newer build.

## The keys

| To | Press |
| --- | --- |
| start from the title; open the menu in a level | Escape |
| move in a menu, choose, go back | the arrow keys, Enter, Backspace |
| move; move slowly | W, A, S, D; left Shift held with them |
| look; fire; throw a grenade | the mouse; its left button; its right button |
| jump; the action button; the melee hit | Space; E or R; Q |
| change weapons (Y), change grenades (black), switch the light on or off (white) | 1 or the wheel, G, F |
| press the left stick; the right stick | left Ctrl or C; Z or the middle button |
| full screen | F11 or Alt+Enter |

They stand for a gamepad's controls. [The controls](../window/docs/controls.md) has each one with what it does in the
game, and [Your own keys](../window/docs/controls.md#your-own-keys) how to change them. Whoever presses Start or A
first at the title is player one. The keyboard normally has a player of its own. With four gamepads it shares a
player with the fourth. `HALO2_PORT_WINDOW_PLAYER=first` makes it share with the first instead. The game's own pictures
show the console's big gamepad, or with `HALO2_PORT_GAMEPAD_KIND=slim` its later, slimmer one.

**To another program and back.** The game goes on behind another program, and no key, mouse or gamepad reaches it
there. In the campaign press Escape first: the menu stops the level. When you come back, let go of a button that you
still hold and press it again.

## Several people on one screen

Two can play the campaign on one screen, and up to four a match: in the main menu choose the campaign and then the
cooperative game, or Split Screen. On the next screen everybody else presses A on a gamepad of their own (at the
keyboard Enter) and chooses or makes a profile. When all are there, the one who chose the game goes on to the lobby with
A and starts the game there. A gamepad can still be plugged in on these screens.

One can play with the keyboard and the mouse, the others have a gamepad each. With a gamepad for everybody nobody needs
the keyboard. When a gamepad goes, the game asks for it: plug it in again and press A on it. One player at a time can
open the menu during a match, as on the console.

## To quit

Close the game's window once and wait. Leave the text window open. In a solo campaign this saves your last checkpoint,
in system link it leaves the session. Ctrl+C skips both. See [what happens on
close](../window/docs/closing.md#closed-in-a-campaign-level).

## With other people

System Link in the main menu finds other PCs that run the port on the same network, but no real consoles: the port has
its own form of the packets. [Playing together](../online/docs/playing_together.md) has the steps for everybody, the
firewall's too, and what to do when two PCs do not find each other.

**Over the internet** you can use a VPN to join the PCs into one private network. A tester did it with Radmin VPN and
no setting: make a room, let every PC join it, and the game appears in the list. If the list stays empty, see
`PORT_ONLINE_BROADCAST` in [Playing together](../online/docs/playing_together.md).

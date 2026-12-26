# Playing

What a player needs beyond [Run it](../README.md#run-it): the first start, the keys, how to quit, and other people.

## Your copy of the game

The port has no game files in it. You need your own copy, in one of two forms:

- the **image of the disc**, one file. A player's program takes it and copies the game's files out of it once, 4 to 5
  GB;
- a **folder with the disc's files**: the whole `maps` folder with its map files and `fonts`; `default.xbe` beside it,
  from which the port reads some start-up values of the physics (without it the menus work and the game stops as a level
  begins); and beside both `bink`, the films' folder, without which the films are passed over.

## The first start

| | On Linux | On Windows |
| --- | --- | --- |
| 1. Unpack | the whole `.tar.gz` | the whole ZIP file: nothing runs from inside it |
| 2. What the PC lacks | `check-pc.sh`, right-click, "Run as a Program" | `check-pc.exe`, a double click |
| 3. Play | a double click on `halo2-port` | a double click on `halo2-port.exe` |

Choose the disc image or `default.xbe` when the game asks, or drop it on the program: it remembers it. `play.sh` and
`play.cmd` in the folder start the same game, and `READ ME FIRST.txt` has the controls. On Linux `sh play.sh --menu`
puts the game into the desktop's menu. What each system needs is under [What the folders
need](../link/docs/player_folder.md#what-the-folders-need).

After the film or the loading screen press Escape at the title. Press Enter to create a profile and Escape to accept the
suggested name. Choose "Don't Sign In" to reach the main menu.

## The keys

| To | Press |
| --- | --- |
| start from the title; open the menu in a level | Escape |
| move in a menu, choose, go back | the arrow keys, Enter, Backspace |
| move; move slowly | W, A, S, D; left Shift held with them |
| look; fire; throw a grenade | the mouse; its left button; its right button |
| jump; the action button; the melee hit | Space; E or R; Q |
| Y; black and white | 1 or the wheel; G and F |
| press the left stick; the right stick | left Ctrl or C; Z or the middle button |
| full screen | F11 or Alt+Enter |

They stand for a gamepad's controls. [The controls](../window/docs/controls.md) has each one with what it does in the
game, and [Your own keys](../window/docs/controls.md#your-own-keys) how to change them. Whoever presses first at the
title, keyboard or gamepad, is player one. A fourth gamepad is the keyboard's player's too; with
`HALO2_PORT_WINDOW_PLAYER=first` the first one is.

## To quit

Close the game's window once and wait. Leave the text window open. In a solo campaign this saves your last checkpoint,
in system link it leaves the session. Ctrl+C skips both. See [what happens on
close](../window/docs/closing.md#closed-in-a-campaign-level).

## With other people

System Link in the main menu finds other PCs that run the port on the same network, but no real consoles: the port has
its own form of the packets. [Playing together](../online/docs/playing_together.md) has the steps for everybody, the
firewall's too, and what to do when two PCs do not find each other.

**Over the internet:** a program that joins PCs in different places into one private network makes System Link work
between them. A tester did it with Radmin VPN and no setting: make a room, let every PC join it, and the game appears in
the list.

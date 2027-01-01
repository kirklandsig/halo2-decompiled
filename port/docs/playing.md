# Playing

For Linux and Windows. See also [Android](../android/docs/playing.md) and [the Mac](../macos/README.md).
To make your own Windows ZIP, [build from source](../README.md#on-windows-from-the-source).
On Linux, [build from source](../README.md#on-linux). With `demo.py`, skip to [the title screen](#the-title-screen).
If you changed the game in a fork, [try your mod](#try-a-mod).

## Your copy of the game

The port needs your own copy of the game in one of two forms.

- The **disc image**. Keep it in place if you play straight from it.
- A **game folder** with `default.xbe` and the whole `maps` folder, including `fonts`. Include `bink` for the films.

## The first start

| | On Linux | On Windows |
| --- | --- | --- |
| 1. Unpack | the `.tar.gz` you [built](../link/docs/player_folder.md) | the whole ZIP file: nothing runs from inside it |
| 2. What the PC lacks | `check-pc.sh`, right-click, "Run as a Program" | `check-pc.exe`, a double click |
| 3. Play | a double click on `halo2-port` | a double click on `halo2-port.exe` |

Choose the disc image or `default.xbe` when asked. The game remembers it.
For an image, choose whether to **play from it**, the usual way, or to **copy its files**, 4 to 5 GB. Copy when the image is on a
slow disk or on one that you take out. Then choose the place: the folder `game files` beside the program, which you can carry to
another disk or PC with the rest, or [your saves' folder](saves.md). `HALO2_PORT_COPY_IMAGE` in
[settings.txt](settings.md#the-players-settings) changes the first choice later. Once the copy finishes, the game no longer needs the image.
If you move the image you play from, choose it again. See [how startup finds your copy](../link/first_start.c)
and [what it checks in an image](../link/disc_copy.c).
You can also drop the image or the folder on the program. `play.sh` and
`play.cmd` start the same game. If the PC uses the wrong graphics card, [choose one by name](trouble.md).
`READ ME FIRST.txt` has the controls and says what your PC needs ([the packages of each Linux
system](../link/docs/player_folder.md#what-the-folders-need)). On Linux run `sh play.sh --menu` in a terminal in that
folder to put the game into the desktop's menu.

### The title screen

After the film or the loading screen press Escape at the title. Press Enter to create a profile and Escape to accept the
suggested name. If asked, choose "Don't Sign In". You should see the main menu.

## Try a mod

For [a mod in your fork](../../docs/MODDING.md), try the same spot before and after each
edit. On Windows, [rebuild the ZIP](../README.md#on-windows-from-the-source) and unpack it in a new
folder each time. Both builds normally use [the same saves](saves.md).

On Linux install [the 32-bit libraries](building.md#the-tools). In a desktop terminal, run this
from the root of your fork. Replace `COPY` with your disc image or game folder.

    python3 port/window/demo.py --tag mod --fresh --data "COPY" -- --jobs 8

[`demo.py`](../window/docs/demo.md) rebuilds what changed. `--tag mod` names the build folder.
`--fresh` starts with no profiles and discards the run's saves when you quit. To keep progress between trials,
replace it with `--root build/mod-drives` ([where the saves are](saves.md)).

At [the title screen](#the-title-screen), create a profile. Use [the default controls](#the-keys) for these checks.
The campaign starts with a scene. Once the next level has finished copying, press Space or Enter to skip it.

- Jump from level ground beside the same ledge. Can you land on it now?
- In Split Screen, empty the battle rifle and reload with enough rounds in reserve. Can you fire twice as many
  rounds before the next reload? Count rounds, since a burst uses several.
- In the campaign, fire away from an enemy that cannot see you. Pick a spot where the shot alone alerted
  it before. A hit or a warning from another enemy can still give you away.

For a repeatable trip through the menus, see [scripted play on Linux](../play/README.md#running-it).

## A newer version on Windows

If you built a mod, [update your fork](../../docs/MODDING.md) and rebuild it.
`update.cmd` replaces the program with this project's release.

For a release build, close `halo2-port.exe`, `halo2-settings.exe` and `check-pc.exe`. If you used RecompLauncher, update through it.
Otherwise double-click `update.cmd` in the game's folder. If Windows says that it cannot verify the publisher, choose "Run" when
you have the folder from this project's releases page, else "Cancel". The file asks before it fetches the newest build
from the releases page and puts it in the place of the old one. Your saves, settings, map packs and `game files` stay.
If you unpack a new version by hand, move `game files` into its folder before you delete the old one.
When you see `Done`, start the game as before. If an interrupted update left `halo2-port.exe` in the
backup folder alone, the next start of `update.cmd` puts the old files back without asking.
The game itself never looks for a newer build.

## The keys

| To | Press |
| --- | --- |
| start from the title or open the menu in a level | Escape |
| move in a menu, choose, go back | the arrow keys, Enter, Backspace |
| move | W, A, S, D (hold left Shift to walk) |
| look, fire, throw a grenade | mouse, left button, right button (fires the left weapon if you hold two) |
| jump (A), melee (B) | Space or Enter, Q or Backspace |
| reload (X), use or pick up (hold X) | tap E or R, hold E or R |
| change weapons (Y), change grenades (black), light or camouflage (white) | 1 or the wheel, G, F |
| crouch (left stick), zoom (right stick) | left Ctrl or C, Z or the middle button |
| full screen | F11 or Alt+Enter |

See [all controls](../window/docs/controls.md#in-play), including mouse sensitivity while zoomed in,
[who plays first](../runtime/docs/gamepads.md#gamepads) and [how to change the keys](../window/docs/controls.md#your-own-keys).

**To another program and back.** [The game keeps running](../window/docs/controls.md#in-play); in the campaign press Escape first to stop the level.
When you come back, release any [button still held](../runtime/docs/gamepads.md#a-quick-tap-between-two-reads) and press it again.

## Several people on one screen

For up to four in a match, choose Split Screen. For two in the campaign, choose Campaign and then the cooperative game.
To try three or four in the campaign, first set `HALO2_PORT_CAMPAIGN_PLAYERS` to `3` or `4` in [settings.txt](../README.md#settings).
At sign-in the other players press A on their own gamepads (Enter on the keyboard) and choose or make profiles.
For a new profile press Start to accept the name and B to close the menu (Escape and Backspace on the keyboard).
Once all have signed in, player one presses A to reach the lobby and starts the game. You can plug pads in here too.

One can play with the keyboard and the mouse, the others have a gamepad each. With a gamepad for everybody nobody needs
the keyboard. When a gamepad goes, the game asks for it: plug it in again and press A on it. One player at a time can
open the menu during a match, as on the console.

## To quit

Close the game's window once and wait. Leave the text window open. In a solo campaign this saves your last checkpoint,
in system link it leaves the session. Ctrl+C in the terminal skips the save, in the text window both. See [what happens on
close](../window/docs/closing.md#closed-in-a-campaign-level).

## With other people

Choose System Link to [play with other copies of the port](../online/docs/playing_together.md#playing-together-on-a-home-network).
Real consoles use different packets.

**Over the internet**, join the PCs in one private network. A tester used Radmin VPN with no extra settings.
Make a room, have each PC join it and follow the same steps. See [what to try if the list stays empty](../online/docs/playing_together.md#6-when-it-does-not-work).

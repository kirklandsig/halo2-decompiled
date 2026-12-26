# When the game is closed, and when it closes itself

A closed window must not cost a campaign, and neither must a program that runs out of addresses.

## Closed in a campaign level

The game keeps a level's checkpoints in memory and writes them to the player's profile
only when the level is left. So the first close in a campaign level (the title bar's
cross, Alt and F4, the desktop's menu) leaves the level as the pause screen's "save and
quit" does, the title says "saving your campaign, then closing", the menus stand for 6
seconds while the save is written, and the program ends. The campaign goes on at the
last checkpoint, also when a scene is playing or the pause screen is open.

A game with other machines ends for them properly too: in a system link lobby or game with
another machine in it, the first close leaves the session as the pause screen's quit
does, and the title says "leaving the other players' game, then closing". The others are
told and play on, one of them as the new leader where this one led, and the program ends
as soon as the game's own leave is through. Without it they would wait some twenty seconds
for a machine that does not answer.

| When | What the close does |
| --- | --- |
| a campaign level, a scene in one | leaves it first, which saves it |
| a system link lobby or game with other machines | leaves the session first |
| the menus, a loading screen, a split screen game, a campaign level that two play on one copy (the game never saves one), the statistics, a lobby with nobody else | ends at once: there is nothing to save and nobody to tell |
| a second close, more than half a second after the first | ends at once. While the game stands in a call of the graphics driver and has had no picture since the first, a second one is the first again, for up to 30 seconds: the save would be lost |
| the level is not left within 30 seconds, the session within 12 | ends all the same, with one line that says so |
| the user signs out, or Windows shuts down | ends at once: Windows gives a program a few seconds there |
| Ctrl+C where the game was started | ends at once |
| `HALO2_PORT_WINDOW_CLOSE=now` | ends at once everywhere |

A PC that sleeps in the middle of it does not use the seconds up: only the time the game
was there counts.

The program ends as at Ctrl+C: on Linux by the interrupt signal, on Windows through the
start-up's own way for it, with the exit-time functions run. Before that the window goes
from the display, the pointer is free, and the gamepad stays plugged in with nothing held. No
frame is shown and no event taken after it.

## When the addresses run out

The game is a 32-bit program: 4 GB of addresses for all of it, the graphics driver in its
process too. Where the processor draws, a long session on many maps can use them up, and a
driver that finds none left ends the game without a word. `window_room.c` ends such a
session before that:

1. It holds a piece of 48 MB back from the window's opening on.
2. Once a second it asks whether 48 MB more would fit in one piece: the system, and the
   graphics driver where the graphics device has handed over a call for it. The driver may
   let go what it can make again before it answers, so where the system has no such piece
   the driver is asked all the same, and then the system once more.
3. When there is none, or a part of the port says that an allocation was refused, the held
   piece is given back and the game is ended where nothing is lost:

| What is played | What happens |
| --- | --- |
| a campaign level | it is left and saved as above, then the game closes; one that does not end in a minute closes with no word of a save |
| a game of several players, a campaign level that two play | it goes on in the piece given back until it is over or not even 13 MB fit; other machines are told, then the game closes |
| the menus | the game closes, other machines in the lobby told first |

The player reads why in a message window on Windows, on the standard error elsewhere. The
driver's own answer has to map the piece and look at the address: a software Vulkan driver
counts a piece when it is allocated and finds its addresses only when it is mapped, and
then says yes with an address of all bits set.

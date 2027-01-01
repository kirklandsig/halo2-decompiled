# When the game is closed, and when it closes itself

Close the game's window once and wait. The title says what the game is
still doing. On Windows leave the text window open: closing it ends the
game at once.
Here is when the game saves a checkpoint, when it tells other players
it is leaving, and what it does if it runs short of memory addresses.

## Closed in a campaign level

In a solo campaign the game keeps checkpoints in files on its drive `n`,
[a folder on the PC](../../docs/saves.md), not in the player's profile.
On "save and quit", `main_perform_quit` in `src/main/main_quit_and_bsp_switch.cpp`
calls `game_state_save_to_profile` in `src/saves/game_state_memory.cpp`.
It tries to restore the selected checkpoint and save the resulting game state
to the profile.

The title bar's cross, Alt+F4 and the desktop's close command all ask for
the same quit as the pause screen's "save and quit". The title says
"saving your campaign, then closing". The game can request the menus before the save finishes.
The program ends 6 seconds after the window sees that the level has ended. This works during a
scene and on the pause screen too.

In a system link session with another machine, the first close asks the
game to leave the session. The title says "leaving the other players' game,
then closing". The game can tell the others and hand over the lead if
needed. Once the session ends, the program waits another half second for
the last message to go out. When the system allows time to leave, the game's next
frames can do the same (`port_window_others_told` in `window_room.c`).

**End game** in [the app for Android](../../android/docs/playing.md) counts as
the first close.

| When | What the close does |
| --- | --- |
| a solo campaign level, including a scene in one | asks to leave the level and save the selected checkpoint |
| an active system link session with other machines | leaves the session first, even in a lobby |
| anywhere else, including a local split screen game or a [cooperative campaign](../../docs/saves.md) | ends at once. A cooperative campaign keeps no checkpoint in the profile |
| a second close before a frame has handled the first, unless the game is waiting for a missing disk | ignored for 30 seconds after the first close. After that it ends the game at once |
| a second close while the game waits for the disk with the [folder of your saves](../../docs/saves.md) | ignored for the first half second after the first close. After that it ends the game at once. Without the disk the game may never draw another frame. If the disk comes back, the next frame can handle the first close |
| a second close after a frame has handled the first | ignored for the first half second after the first close. After that it ends the game at once, even during a save |
| the level has not ended after 30 seconds or the session after 12 seconds | ends anyway. The log reports which wait timed out |
| the user signs out of Windows or Windows shuts down | with its own thread the window gives the game up to 2 seconds to leave a session with other machines. Skips the save. The program's exit functions then get up to 4 seconds before the window answers Windows |
| the user logs out of a Linux desktop, or the desktop itself ends | the program can end without saving. If the desktop sends a hang-up or termination request, see below. The save from the last "save and quit" stays whole |
| Ctrl+C where the game was started, a termination request or the terminal's hang-up on Linux | leaves a session with other machines first, for up to 5 seconds. Skips the save. A second Ctrl+C or termination request ends it at once. Another hang-up is ignored |
| Ctrl+C or the text window's cross on Windows | ends at once |
| `HALO2_PORT_WINDOW_CLOSE=now` | ends at once everywhere |

For a player's close, the wait for the level or session to end starts
when a frame handles the first close. The waits for a level, the menus
or a session count at most one second between frames. A PC that sleeps for an hour cannot use up the wait
in its sleep. The time between two close requests uses the clock
directly. A minimized window still takes the game's frames for these
checks even when it has no picture to draw.

When the wait is over, `port_window_end` hides the window, frees the
pointer and leaves the keyboard's gamepad plugged in with nothing held.
Later calls to show frames or take events return at once. The program
then ends as at Ctrl+C, by the interrupt signal on Linux or through the
start-up code's exit functions on Windows.

## When the addresses run out

The 32-bit Linux and Windows programs have at most 4 GB of address space
each, shared with the graphics driver. A software Vulkan driver can run
out of addresses during a long session and crash the game. `window_room.c`
checks for room while the game can still save or tell the other players.
The check is off in a 64-bit program.

1. At the first frame the window tries to reserve 48 MB of address space.
   A software Vulkan driver is asked to hold a block of its own too.
2. Once a second the window asks the system whether another 48 MB would
   fit in one block. It asks the driver too, even if the system said no.
   The driver can free things it can make again. If the driver then says
   yes, the window retries a failed system check.
3. If either check fails or the port reports a failed allocation, the
   window releases the reserves. What happens next depends on the game.

`HALO2_PORT_WINDOW_ROOM=FITS,HELD` sets the sizes in MB of the block
tested and the block reserved, in that order. Both default to 48.
Give `FITS` alone to keep the usual reserve. Each size can be 0 to
2,048. A zero `HELD` leaves no reserve. `HALO2_PORT_WINDOW_ROOM=0`
turns off the address checks.

| What is played | What happens |
| --- | --- |
| a solo campaign level | the game asks to leave and save as above. It waits up to a minute for the level to end before closing |
| a multiplayer game or a cooperative campaign | play continues until the game ends, an allocation fails or a smaller block no longer fits. The block is a quarter of `FITS`, rounded down, plus 1 MB (13 MB by default). The game asks to leave any session with other machines before closing |
| the menus | the game asks to leave any lobby with other machines, then closes |

The reason goes to the log. Windows normally shows a message window too.
On Linux the port can show a message when nobody is reading the terminal.

**Why the driver has to map the block.** A software Vulkan driver can
accept an allocation and look for addresses only when the block is
mapped. Even that call can report success with all the address bits set.
`port_vk_reached` in `port/graphics/vulkan/memory.h` rejects that address
and a null address.

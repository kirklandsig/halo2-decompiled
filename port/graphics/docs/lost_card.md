# A card that is lost, hangs or is short of memory

A driver update, a PC waking from sleep or a card that hangs can make Vulkan
report a lost device. The port can no longer use anything made on that device.
`vulkan/lost_card.h` handles recovery. The log says what failed and what draws next.

| What happened | What follows |
| --- | --- |
| **lost** | the software path finishes the frame. The window and the frame file keep the previous picture. Once the game's thread has the device back at the end of the frame, it releases it and tries to reopen it. If that fails, a separate thread normally checks again after waits of 1, 2, 4 and 8 seconds, then every 15 seconds. If the checks succeed but the game's thread repeatedly fails to reopen the device, the wait grows to as much as five minutes |
| another card is there | normally it may take over after ten seconds. The port checks for the first card every 15 seconds, then once a minute after five minutes. If switching back fails or the first fails again within a minute of its return, the port tries the other first. A Vulkan driver that draws on the processor never takes a lost card's place |
| five losses in a row, each after the first within a minute of the reopening before it | the software path draws for the rest of the run. `HALO2_PORT_VULKAN_AGAIN=0` gives up at the first loss |
| **no answer** while waiting for Vulkan commands to finish | the port leaves the device's memory alone because the driver may still be using it. A separate thread tries the card again. The port gives up after a second hang in one run, or after the first if the Vulkan driver draws on the processor or still holds a thread of the port |
| **short of memory** | the port first frees textures unused in both the current frame and the last frame with draws. It tries other kinds of memory where it can, then frees all textures except those this draw needs. If a texture still does not fit, the software path makes that draw. If memory runs out making a pipeline to clear selected color channels, the processor does that clear and the next such clear tries again. If the port runs out of memory for a supported target, it normally waits at least two seconds before trying to reopen the device |

If the card supports a target but cannot make its image, views, framebuffer
or transfer buffer, the port tries to save newer pixels and follows the
same limits on reopening as for a shortage of memory. An unavailable depth
format does not trigger a retry.

A failed submission or wait can leave earlier commands in flight. Before
freeing a texture or target or closing the device, the port checks the
fences of that work directly if the usual wait failed. A fence still in
use stays with the commands it covers.

**How long to wait.** `HALO2_PORT_VULKAN_WAIT` is in seconds. The default is
20 for a card and 120 for a Vulkan driver that draws on the processor. Zero
means no limit. The port waits a tenth of a second at a time. Each wait counts
for at most two tenths, even if the PC slept. A driver call that never returns
cannot be stopped this way.

**What is lost.** The port rebuilds images from the game's memory. A target
redrawn in full every frame is whole again after the next such draw. If the game drew it only
once and the result stayed on the card, the game sees the pixels from before
that draw.

**The program's end.** The game's `exit` calls `port_vulkan_end` before the driver's
exit functions can destroy the backend's data. See `port/link/time_limit.c` on Linux
and `port/runtime/windows/start_exit.h` on Windows. The graphics tests call
`port_vulkan_end` before `main` returns (`port/graphics/test.h`).

The window's thread can end the program while the game's thread is drawing.
By default shutdown allows two seconds in all to take the window's lock and
the backend's lock, or ten seconds for a Vulkan driver that draws on the
processor. A thread stuck in the driver is left there.

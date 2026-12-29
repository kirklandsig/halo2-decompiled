# A card that is lost, hangs or is short of memory

A driver update, a PC waking from sleep or a card that hangs can make Vulkan
report a lost device. The port can no longer use anything made on that device.
`vulkan/lost_card.h` handles recovery. The log says what failed and what draws next.

| What happened | What follows |
| --- | --- |
| **lost** | the software path finishes the frame, which is left off the screen. At the present the game's thread releases the device and tries to reopen it. If that fails, a separate thread checks again after waits of 1, 2, 4 and 8 seconds, then every 15 seconds |
| another card is there | after ten seconds it may take over. The port checks for the first card every 15 seconds, then once a minute after five minutes. If the first comes back but fails again within a minute, the other keeps drawing. A Vulkan driver that draws on the processor never takes a lost card's place |
| five losses in a row, each after the first within a minute of the reopening before it | the software path draws for the rest of the run. `HALO2_PORT_VULKAN_AGAIN=0` gives up at the first loss |
| **no answer** while waiting for Vulkan commands to finish | the port leaves the device's memory alone because the driver may still be using it. A separate thread tries the card again. The port gives up after a second hang in one run, or after the first if the Vulkan driver draws on the processor or still holds a thread of the port |
| **short of memory** | first the unread textures go, then other kinds of memory are tried, then every texture goes that this draw does not need. If there is still no room for a texture, the software path makes that draw. If there is none for the pipeline of a clear of some color channels, the processor does that one clear, and the next one asks for the pipeline again. If there is none for something that every draw needs, everything on the card goes and it is opened again two seconds later |

**How long to wait.** `HALO2_PORT_VULKAN_WAIT` is in seconds. The default is
20 for a card and 120 for a Vulkan driver that draws on the processor. Zero
means no limit. The port waits a tenth of a second at a time. Each wait counts
for at most two tenths, even if the PC slept. A driver call that never returns
cannot be stopped this way.

**What is lost.** The port rebuilds images from the game's memory. A target
drawn every frame is whole again on the next frame. If the game drew it only
once and the result stayed on the card, the game sees the pixels from before
that draw.

**The program's end.** The game's `exit` shuts down the backend before the driver's
exit functions can destroy its data (`port/link/time_limit.c`, on Windows
`port/runtime/windows/start.c`). A test does this before `main` returns.

The window's thread can end the program while the game's thread is drawing.
By default shutdown waits up to two seconds for the backend's lock, ten for a
Vulkan driver that draws on the processor. A thread stuck in the driver is left there.

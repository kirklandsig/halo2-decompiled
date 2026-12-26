# A card that is lost, hangs or is short of memory

A driver that is updated, a PC that slept, a card that hung: each makes the
interface answer that the device is lost, and nothing made on it can be used
again.

| What happened | What follows |
| --- | --- |
| **lost** | the software path draws the rest of that frame, which is not shown; at its present all that was the card's goes and the same card is asked for again, then after 1, 2, 4, 8 seconds and every 15, on a thread of its own, as asking takes a driver's time |
| another card is there | it may draw after ten seconds; the first is still asked for, and takes over when it is back. The processor's own driver never stands in for a card: that is what the software path is for |
| lost five times, each within a minute of its opening | given up: something the port asks for brings it down |
| **no answer** for `HALO2_PORT_VULKAN_WAIT` seconds (a PC that slept counts for two) | as lost, but nothing it had is waited for or let go, since its driver may still work on it. The second time in a run is the last, and the first where the processor draws, as what it held stays in the program's addresses, or where its driver does not give a thread of the port back |
| **short of memory** | first the unread textures go, then other kinds of memory are tried, then all goes and the card is opened again two seconds later |

What only the card held cannot be had back: a target the game drew once and
reads ever after has what the memory held before that draw.

**The program's end.** The game's `exit` gives the device back before any exit-time
function runs (`port/link/time_limit.c`, on Windows `port/runtime/windows/start.c`),
a test before its `main` returns: a driver's own exit-time functions would destroy
its data first. A closed window ends the program on its own thread while the game's
goes on drawing, so the end waits for the backend's lock and threads, two seconds at
most, ten where the processor draws; one stuck in its driver stays there.

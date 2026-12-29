# Memory

Where the game's memory has to lie, and how the runtime gets it there.

## The fixed places

The port needs three ranges at addresses it cannot choose, since the game's own code has them (`host_memory.h`).
Everything else goes where the host puts it.

| What | Linux | Windows (64 KB units) |
| --- | --- | --- |
| the game's physical memory | 0x80061000 to 0x83145000 | 0x80060000 to 0x83140000 |
| the graphics memory | 0x83145000 to 0x84000000 | 0x83140000 to 0x84000000, with the game's last 0x5000 bytes |
| the graphics memory's second view | 0xf3145000 to 0xf4000000 | 0xf3140000 to 0xf4000000 |

Before `main` the runtime reserves these address ranges without allocating memory for their contents.
If a library already occupies a range, **the program starts again by itself**, up to 20 times.

- **Linux** (`places_linux.c`). The same process runs the program again. It first tries to turn off address
  randomisation. If the system refuses or the range is still taken, it tries other layouts. The retries are silent.
- **Windows** (`places_windows.c`): a new process of the same program is made stopped, its places are reserved from
  outside, and only then it goes on. The first process waits and ends with the second one's status; to Ctrl+C, the
  text window's close and whoever started them the two are one program. One line says what sat there.

**When no start helps** the program goes on, since a test may not need the place; the game's first call for its memory
then says what sits there and ends with status 2.
A 32-bit Windows has no such addresses, and the runtime says so. `check-pc.exe` makes ten of these starts.

## Memory the game asks for without an address

`VirtualAlloc` with no address gives memory below 0x80000000 while there is room. The game counts on it: the allocator
of its caches (`src/memory/physical_memory.cpp`) compares addresses as signed numbers, and with a higher one it loads no
animation ahead. Windows gives low addresses by itself. On Linux `port_pages_low` picks the place, from the top down to
0x10000000 and then from the top again.

## One block at two addresses (the graphics memory)

For a physical address `p` the game reads a graphics resource at `p | 0x80000000` and its locked bits at
`p | 0xf0000000`. A write through either address must be visible through the other. The two views of the graphics
data start at `0x83145000` and `0xf3145000`.

On Linux the runtime reserves the ranges at constructor priority 101, on Windows before any constructor. Then
`port_video_map` in `port/graphics/graphics_memory.c` calls `port_host_map_twin` at priority 102, before the game's
constructors.

- **Linux:** an in-memory file, mapped shared at each address.
- **Windows:** a section of the page file's memory and two views. A view starts at a multiple of 64 KB, so the block
  begins at 0x83140000 and takes the game's last 0x5000 bytes with it: they have no access until the game's
  XPhysicalAlloc makes them its own. For that the runtime reserves the game's memory in two parts there.

## Memory for instructions written at run time

The graphics folder writes some of its work as the processor's own instructions while the game runs. Two calls give it
memory for them, at an address the host picks, 32 blocks at most:

- `port_host_code_pages` gives writable pages for code written once and run often. Call
  `port_host_code_pages_run(at, length, 1)` to allow execution and stop writes. Pass 0 to allow writes again.
  The change covers every page the range touches. Stop all threads running code on those pages before making
  them writable.
- `port_host_code_memory` allows reads, writes and execution at once. The software renderer uses it for code
  it writes anew for each draw. Some systems refuse these permissions.

Both allocation calls return NULL and set `errno` on failure. Their callers can go on without the block.
The Windows crash report names the block containing the fault address. On Linux the port's C code calls with the stack
on a 16-byte boundary, on Windows on a 4-byte one: written code aligns it itself where it must.

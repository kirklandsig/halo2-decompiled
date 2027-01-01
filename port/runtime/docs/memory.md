# Memory

Where the game's memory has to lie on Linux and Windows, and how the runtime gets it there.

## The fixed places

The port needs three ranges at addresses it cannot choose, since the game's own code has them (`host_memory.h`).
The addresses at the right of each range are the first bytes beyond it.
The Linux column shows the plain build on a kernel with 4 KB pages. The
[ARM64 loader](../../compat/not_x86/docs/arm64.md#a-position-independent-start-on-64-bit-linux)
also supports kernels with 16 KB pages.
The runtime also [looks for low addresses](#memory-the-game-asks-for-without-an-address) for the game's other allocations.

| What | Linux (4 KB pages) | Windows (64 KB units) |
| --- | --- | --- |
| the game's physical memory | 0x80061000 to 0x83145000 | 0x80060000 to 0x83140000 |
| the graphics memory | 0x83145000 to 0x84000000 | 0x83140000 to 0x84000000, with the game's last 0x5000 bytes |
| the graphics memory's second view | 0xf3145000 to 0xf4000000 | 0xf3140000 to 0xf4000000 |

Before `main` the runtime reserves these address ranges without allocating memory for their contents.
If a library occupies a range, **the standalone program retries** up to 20 times. An app stops instead.

- **Linux** (`places_linux.c`). The same process runs the program again. On the first retry it tries to turn off
  address randomization if enabled. If already off, it tries to turn it on unless it just lowered the stack limit.
  If the system refuses or the range is still taken, it tries other layouts. The retries are silent.
- **Windows** (`places_windows.c`). The first process starts a suspended copy of the program, reserves the ranges
  in that copy and lets it run. It waits for the copy and returns its exit status. The two processes act as one
  when the player presses Ctrl+C or closes the text window. The log names what occupied the range.

**When no start helps** the standalone program continues because a test may never use the missing range.
The runtime reports a conflict in the graphics ranges when it tries to map them. If either view is still missing
or the game's own range is unavailable, the first `XPhysicalAlloc` ends the program with status 2.
The runtime also reports when 32-bit Windows cannot supply the addresses. `check-pc.exe` tests the ranges
over ten starts.

## Memory the game asks for without an address

`VirtualAlloc` with no address favors memory below 0x80000000. The game counts on it: the allocator
of its caches (`src/memory/physical_memory.cpp`) compares addresses as signed numbers, and with a higher one it loads no
animation ahead. Windows gives low addresses by itself. In a standalone Linux build `port_pages_low` starts at
0x80000000 and searches down to 0x10000000, skipping 1 MB at a conflict. Each search starts below the
last block. If the search runs out of room it tries again from the top. On x86, if both searches fail,
the kernel chooses the address. ARM64 searches higher addresses.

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
  it writes anew for each draw. No thread may run the bytes another thread is writing.
  Some systems refuse these permissions.

Free either kind of block with `port_host_code_memory_free(address)`. Pass the address the allocation returned,
and first stop all threads running code in the block.

Both allocation calls return NULL and set `errno` on failure. Their callers can go on without the block.
The Windows crash report names the block containing the fault address. On Linux the port's C code calls with the stack
on a 16-byte boundary, on Windows on a 4-byte one: written code aligns it itself where it must.

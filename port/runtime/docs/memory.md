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

The runtime holds them, with nothing behind them, before the program runs. A library may sit in one already (about 1
start in 14 on Linux and 1 in 11 under Wine). Nothing can move it, so **the program starts again by itself**, 20 times
at most:

- **Linux** (`places_linux.c`): the same process runs the program anew, first with the address randomisation off, then
  with a new layout each time. Nothing is said.
- **Windows** (`places_windows.c`): a new process of the same program is made stopped, its places are reserved from
  outside, and only then it goes on. The first process waits and ends with the second one's status; to Ctrl+C, the
  text window's close and whoever started them the two are one program. One line says what sat there.

**When no start helps** the program goes on, since a test may not need the place; the game's first call for its memory
then says what sits there and ends with status 2. In 5,000 starts on Linux and 1,200 under Wine that never happened.
A 32-bit Windows has no such addresses, and the runtime says so. `check-pc.exe` makes ten of these starts.

## Memory the game asks for without an address

`VirtualAlloc` with no address gives memory below 0x80000000 while there is room. The game counts on it: the allocator
of its caches (`src/physical_memory.cpp`) compares addresses as signed numbers, and with a higher one it loads no
animation ahead. Windows gives low addresses by itself. On Linux `port_pages_low` picks the place, from the top down to
0x10000000 and then from the top again.

## One block at two addresses (the graphics memory)

The game reads a graphics resource at its physical address | 0x80000000 and locked bits at | 0xf0000000, so one block
must be seen at 0x83145000 and at 0xf3145000. The graphics folder calls `port_host_map_twin` from a start-up function,
after the runtime has the places (constructor priority 101) and before the game's constructors (102).

- **Linux:** an in-memory file, mapped shared at each address.
- **Windows:** a section of the page file's memory and two views. A view starts at a multiple of 64 KB, so the block
  begins at 0x83140000 and takes the game's last 0x5000 bytes with it: they have no access until the game's
  XPhysicalAlloc makes them its own. For that the runtime reserves the game's memory in two parts there.

## Memory for instructions written at run time

The graphics folder writes some of its work as the processor's own instructions while the game runs. Two calls give it
memory for them, at an address the host picks, 32 blocks at most:

- `port_host_code_pages`: written first, then made runnable by `port_host_code_pages_run`, never both at once, which a
  virus scanner may take for a bad sign. For code written once and run often.
- `port_host_code_memory`: read, written and run at once, for code the drawing on the processor writes anew for each
  draw.

Both give NULL with `errno` where the host has none or forbids it, and the callers go on without. A crash's report
names the block the address was in. On Linux the port's C code calls with the stack on a 16-byte boundary, on Windows
on a 4-byte one: written code aligns it itself where it must.

<!-- port/graphics: notes for the port's headless graphics device (the
     first graphics backend): what it is, how it is built and tested, how
     the game's objects find it, its memory, and the choices made where
     the game's code shows no value. -->

# The port's graphics: the headless device

`port/graphics/` is native code behind every graphics call the game makes:
91 names (85 calls and 6 data words) that the game's objects reference,
from creating the device to presenting a frame. It is a **headless**
device: it answers each call as a working device with no screen would, so
the game's start-up and frames run, and it draws nothing. Each call is in
its own function with what its callers rely on written above it, so a
later backend (Vulkan) can replace it call by call. Every call is written
from what the game's own callers pass, test and read back; none is written
from the console's library.

## Building and testing

    python3 port/graphics/test.py                 # build, screen, test
    python3 port/graphics/test.py --compat DIR    # with another compiler layer

`test.py` (Python 3, standard library only, run from the worktree root):

1. builds every `port/graphics/*.c` for the host (`RUNTIME_CC`: `clang
   --target=i686-linux-gnu -std=c99 -O1 -mstackrealign -Iport/platform`, as
   port/runtime);
2. screens the names: every name the device defines for the game is one the
   game's source uses, and is the symbol a game object compiled with the
   platform headers references (a generated file takes the address of each
   through the game's declarations);
3. builds `device_test.cpp` the way a game object is built (the port's
   clang command: `--target=i686-pc-windows-msvc-elf`, the Microsoft
   extensions, the fastcall default, `<xtl.h>` from `port/platform`), links
   it with the device (`-no-pie`, `-lpthread`) and runs it;
4. counts, per name, the checks that pass; a name is done when every check
   of it passes. `build/port/graphics/summary.txt` holds the result;
5. builds the game's own `src/unknown_0158f0.cpp` (texture, cube, volume
   and palette creation, the map's palette headers, the palette lookups,
   the releases) and `src/unknown_015d00.cpp` (the push buffer room the
   game reserves itself) as game objects, links them with
   `game_graphics_test.cpp` and the device and runs that, counting its
   checks per game function. These files need the compiler layer's C
   headers (`math.h` through `globals.h`): with a layer that has none,
   test.py says it skipped them; `--compat` points it at one that has
   them.

The test follows the game's start-up in lane 7's run order (create, first
frame, release, push buffer size, create again, palette, start-up states,
frame buffers, render textures, vertical blank, reset), then a frame's
calls (push buffer, resources and locks, states, shaders, drawing,
presenting) and the shutdown.

Linking the game: build the `*.c` files as above (host code) and link
their objects with the game's; leave `device_test.cpp` out. The device
needs nothing beyond `-lpthread`. Lane 7's `port/link.py` builds the
port's folders it lists; until it lists `port/graphics`, a scratch tree
can copy these files into its `port/runtime/` (the device's file names all
start with `graphics_`).

## Files

| File | Calls |
| --- | --- |
| `graphics.h` | what the device's files share: the export macro, the device's words, video memory, resources, the state |
| `graphics_device.c` | 18 calls: create, reset and release, presenting a frame and keeping the display (and the vertical blank thread and its callback), the display filters, back buffer scale, gamma ramp, back, front and depth buffers, render target, viewport and clear |
| `graphics_push.c` | 15 names: the push buffer size and segment size, the space requests, the start and end of a push, fences, the lazy vertex state, the kick, the busy test, the vertex cache flush, callbacks and visibility tests |
| `graphics_resources.c` | 22 calls: creating textures (2D, cube and volume; swizzled and linear) and palettes, the palette header, register and release, busy and block, the lock and unlock calls of textures, cubes, volumes, palettes and surfaces, surface levels, descriptions, and finding a surface within a texture |
| `graphics_state.c` | 27 calls: render and texture-stage states, the shader constant mode, pixel shaders, vertex constants and programs, stipple, scissors, depth clip planes, textures, palettes and indices |
| `graphics_draw.c` | 9 calls: begin and end, the five vertex data forms, and drawing vertices and indexed vertices, which are recorded and counted |
| `graphics_memory.c` | the video memory window, format sizes, face and level layout, the headers the device creates (no game name of its own) |
| `device_test.cpp`, `test.h`, `test.py` | the test and its build |
| `game_graphics_test.cpp` | the game's own graphics code (two `src/` files) on the device |

## How the game's objects find the device

As in port/runtime: a standard call (`_Name@N`) gets that spelling as the
assembler name of a host `stdcall` function, declared with the type of the
platform header's declaration (`PORT_GFX_EXPORT`), so a definition that
disagrees with the header does not compile. The game declares a few names
itself, in a namespace it declares locally (in unknown_015d00.cpp,
unknown_020560.cpp, unknown_01cf50.cpp and unknown_023540.cpp; the palette
header call in unknown_0158f0.cpp); the device
defines those under their Microsoft names directly (`graphics.h`), with the
convention each is called with (the lazy vertex state call is a member, a
this-call).
The data the game reads and writes by name (the device pointer, the state
tables, the dirty flags, the simple render states' words) are plain C data.

The platform headers' C++ parts (the resource classes' members, the
device's static members) are inside `#ifdef __cplusplus`; C sees the same
headers with the base's words spelled out at the same offsets, so the
device is checked against the very declarations the game is compiled with.

No graphics call goes through a table of functions: the game calls the
device through plain functions (and member forms that forward to them,
declared in the platform headers).

## The device object and the push buffer

The device pointer and the game's `g_5093b0` point at one block of 0x2000
bytes. The game reads and writes three words of it itself: the push
pointer (+0), the push limit (+4) and a flag word (+8) (function_1ef70,
function_1ed70, function_015d00); the depth clip planes go at +0x1c10,
+0x1c14 and +0x1c18 as the game's build stores them (function_13450).

The push buffer is host memory of the size the game's push
buffer size call gave (0x100000, function_12560), with room past the limit: function_015d00
writes up to 0x80 words beyond it. Every space request (`MakeSpace`,
`MakeRequestedSpace`, `BeginPush`) returns room for what was asked; when
the rest of the buffer is too short, the buffer starts again from the top
and what the game wrote is dropped, as if the graphics unit had read it at
once. A request larger than the whole buffer gets a larger buffer.

## Video memory

The game keeps a resource's data word as a **physical address**: it reads
it at `data | 0x80000000` (function_439d0, function_015cd0), reads locked
bits at `bits | 0xf0000000` (function_13f10, function_13d80) and stores its
own data as `address & 0xfffffff` (texture_cache_bitmap_build_texture). Its
own physical memory runs from 0x61000 to 0x3145000 (function_12b400, held
by port/runtime from start-up). The device takes the rest of the console's
64 MB, 0x3145000 to 0x4000000 (about 14.7 MB), for what it creates: one
shared memory object mapped at 0x83145000 and again at 0xf3145000 when the
program starts (before the game's large allocations can take the
addresses). The host's address randomisation sometimes puts the C library
or the loader inside the second range (a 32-bit process's libraries land
anywhere from about 0xf0000000 up; one run in twenty here). The device
then runs the program again once, at once and before anything is printed,
with randomisation off for that run (the libraries then sit above
0xf4000000); the process keeps its id, arguments and environment. Frame buffers, palettes and created textures come from there,
so the game's conversions land on the same memory. The window holds the
frame buffers (3 x 1.2 MB at 640 x 480), the palette and the render
textures the start-up creates with room to spare.

## Formats and sizes

Sizes come from the game's own tables: `g_450768` maps the game's bitmap
formats to the device's (row 0 swizzled, row 1 linear), `g_453550` gives
each bitmap format's bits per pixel; function_1d4b0 lists the linear
formats; the compressed ones (4 x 4 blocks) are those whose bitmaps the game
rounds up to 4 (bitmap formats 14 to 16). Formats no table lists are taken
as 32 bits (the game's other device formats, 0x33, 0x36, 0x3f and the depth
formats 0x2a and 0x2b, are 32-bit).

Headers follow the game's own: the common word holds a reference count
(bits 0-15), the type (bits 16-18: 3 palette, 4 texture, 5 surface) and
bit 24 for a resource the device created (0x1040001 for a created texture,
as the game's inlined creation writes); the format word holds the
dimensions, format, levels and log2 sizes
(texture_cache_bitmap_build_texture); a linear header's size word holds
the width - 1, height - 1 and pitch / 64 - 1 (function_12d6d0;
function_14600's 0x271df27f is 640 x 480 at 2560 bytes a row).

## Choices where the game's code shows no value

- **The vertical blank:** a thread of the device's calls the game's
  callback at the presentation block's rate (60, or the 50 the settings
  give a 50 Hz standard), with +0 the blank's number and +4 the number of
  frames presented. The game's main loop spins on the count the callback
  keeps (main_time_wait_for_vblank), so the callback must run.
- **Swap** counts a frame; the back buffer stays the same memory (the
  game's views of it, function_14600, stay right). The front buffer is
  memory of its own that nothing writes.
- **Reset** keeps the frame buffer surfaces the game holds; a new size gives
  them new memory in place and keeps the old memory for the views the game
  made of it.
- **Release** of the device frees its buffers and stops the vertical blank;
  the callback and the push buffer size stay for the next device (the game
  creates one, releases it after the first frame, and creates another).
- **Busy and fences:** nothing is ever busy; a fence is a growing number.
- **The push buffer callback** (function_24970) runs at once, on the
  caller's thread: the device has reached that point of the buffer.
- **Visibility tests** succeed with 0 pixels: nothing is drawn, so nothing
  passes (the lens flares' visible fraction is 0).
- **The simple render states' words:** the game shows one entry (0x40300
  for the alpha test, function_4fe20); the others are the port's own, one
  word each, the method 4 bytes apart per state, so each names its state.
- **The render state table** has 0x100 entries (the highest state the game
  names is 0x9f).
- **A created texture's layout:** levels one after the other from the
  largest, each 128-byte aligned, a cube map's six faces one after the
  other.
- **References:** the frame buffers belong to the device (the game's
  releases never free them); a level's surface holds a reference on its
  texture; a header the game built itself only loses the reference.
- **Clear and the draws** are counted, nothing more.

## What a headless device cannot give

- Pixels: nothing is drawn; frame buffers and render targets keep what the
  game itself wrote into them. Visibility tests count no pixels.
- The `0xf0000000` view needs the addresses 0xf3145000 to 0xf4000000 free
  when the program starts. When randomisation took them, the program runs
  again without it (above); when even that fails (a host that refuses to
  turn randomisation off), the two read-backs that use the view
  (function_13f10's screen shot, function_13d80) would fault. The test
  reports it.
- The palette header call gets the palette's address with bit 31 cleared
  (function_015b70); a map's palettes above 2 GB in the host process would
  not be found again at `| 0x80000000`. The device itself never reads them.

<!-- port/graphics: notes for the port's graphics device: the headless
     device (the default) and the Vulkan drawing backend behind a switch;
     what each is, how they are built and tested, how the game's objects
     find the device, its memory, the frame's pixels, the first geometry
     (the vertex stage, the triangles, the pipeline), the pixel stage
     (textures, the pixel program, the blend), the draws from vertex
     streams, the choices made where the game's code shows no value, and
     what the game writes into the push buffer itself. -->

# The port's graphics: the headless device and the Vulkan backend

`port/graphics/` is native code behind every graphics call the game makes:
91 names (85 calls and 6 data words) that the game's objects reference,
from creating the device to presenting a frame. By default it is a
**headless** device: it answers each call as a working device with no
screen would, so the game's start-up and frames run. Since round 334 it
does the clear in the target's own memory, and since round 335 the depth
and stencil buffer's clear and the first geometry: the game's immediate
primitives and the push words it writes itself go through the game's own
vertex programs (run on the host's processor) and are drawn as
triangles in the vertex colours by a software rasteriser, so the back
buffer holds what a working device would show for them. Since round 336
the rasteriser has a pixel stage: the textures on the four stages, the
game's pixel programs (the register combiners), the alpha test, the
blend and the cull mode, so the loading text is drawn in the game's
font and the title screen in its pictures; and the draws from vertex
streams read the game's vertex buffers, with the depth test the game's
3D draws set.
Each call is in its own function with what its callers rely on written
above it, so the drawing backend can replace it call by call. Every call
is written from what the game's own callers pass, test and read back;
none is written from the console's library.

With `HALO2_PORT_GRAPHICS=vulkan` the **Vulkan drawing backend** is on
(below): the clears are done on images the backend keeps off screen (a
colour image per target, a depth and stencil image), the triangles are
drawn by a pipeline whose two shaders are SPIR-V words the port writes
itself, and the pixels the game writes into the back buffer itself are
copied into the image. The headless device is its reference: with
`HALO2_PORT_GRAPHICS_CHECK` both run side by side and every frame is
compared. Without the switch nothing of Vulkan is loaded or touched. No
window is opened: the frames go to a file when one is asked for.

## Building and testing

    python3 port/graphics/test.py                 # build, screen, test
    python3 port/graphics/test.py --compat DIR    # with another compiler layer

`test.py` (Python 3, standard library only, run from the worktree root):

1. builds every `port/graphics/*.c` for the host (`RUNTIME_CC`: `clang
   --target=i686-linux-gnu -std=c99 -O1 -mstackrealign -msse2
   -mfpmath=sse -Iport/platform`, as port/runtime, with the floats in SSE
   registers so the rasteriser rounds in single precision);
2. screens the names: every name the device defines for the game is one the
   game's source uses, and is the symbol a game object compiled with the
   platform headers references (a generated file takes the address of each
   through the game's declarations);
3. builds `device_test.cpp` the way a game object is built (the port's
   clang command, taken from `port/probe.py`'s own `command()` as
   port/library/test.py and port/link.py take it: the msvc-elf target,
   gnu++11, the fastcall default, the whole game's build, `<xtl.h>` from
   `port/platform`, at -O1), links it with the device (`-no-pie`,
   `-lpthread -ldl -lm`) and runs it;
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
   them;
6. builds and runs `record_test.cpp`, the push recorder's checks (below):
   words written the way each of the game's five writers writes them,
   over three frames, and the recorder's table read back;
7. builds `frame_test.cpp`, the frame's pixels (below), and runs it five
   times: on the headless device, with the Vulkan backend on (on the
   host's software Vulkan device, `llvmpipe`, unless
   `HALO2_PORT_VULKAN_DEVICE` names another), with the backend and its
   check on, each writing its fourth frame to a file; once more headless
   with no frame number; and once with the switch on and a device name
   no host device has, where one note must come and the headless device
   must go on with every check passing. Each run's file must hold the
   frame the test computed itself, byte for byte, and the headless and
   the Vulkan files must be the same bytes. On a host that gives no
   Vulkan device the two Vulkan runs are reported as not made;
   `--require-vulkan` makes that a failure;
8. runs `draw_test.cpp`, the first geometry (below), the same five ways.
   It draws through the game's own built-in vertex program, whose words
   test.py copies out of the game's source (`g_43f2b0` in
   `src/unknown_01cf50.cpp`) into `build/port/graphics/game_program.h`.
   Its fourth frame (192 quads on whole pixels) must be the test's own
   copy in every run; its fifth (300 triangles with corners anywhere,
   blended polygons) has no copy: the run with the check compares the
   Vulkan pipeline's frame with the software rasteriser's pixel by pixel,
   and test.py prints both runs' checksums. Its sixth frame writes push
   words as the game does, its seventh draws from vertex streams;
9. runs `pixel_test.cpp`, the pixel stage (below), the same five ways.
   Its fourth frame (the game's font through its own pixel program,
   with both filters; a swizzled, a palette and a compressed texture;
   blend modes, the alpha test, the cull mode, the program's mappings and
   final combiner) must be the test's own copy in every run; its fifth
   (text off the pixel grid, partial alphas) must have the same checksum
   in every run; its sixth is the depth test as the game's 3D draws set
   it, every pixel and the depth words checked.

The test follows the game's start-up in lane 7's run order (create, first
frame, release, push buffer size, create again, palette, start-up states,
frame buffers, render textures, vertical blank, reset), then a frame's
calls (push buffer, resources and locks, states, shaders, drawing,
presenting) and the shutdown.

Linking the game: build the `*.c` files as above (host code) and link
their objects with the game's; leave the `*_test.cpp` files out. The
device needs `-lpthread`, and `-ldl` on a host whose C library keeps the
loading calls apart (the backend loads the Vulkan loader by name, as
port/sound loads the sound server's library). Lane 7's `port/link.py`
builds every port folder's C files with the folder's `RUNTIME_CC`, so the
device, with the backend behind its switch, is in the whole-game link as
it is.

## Files

| File | Calls |
| --- | --- |
| `graphics.h` | what the device's files share: the export macro, the device's words, video memory, resources, the state |
| `graphics_device.c` | 18 calls: create, reset and release, presenting a frame at the presentation interval's pace and keeping the display (and the vertical blank thread and its callback), the display filters, back buffer scale, gamma ramp, back, front and depth buffers, render target, viewport and clear |
| `graphics_target.c` | the pixels of the colour targets and the depth buffer (no game name of its own): which surfaces the device works on, the clears in memory, the draw's way to the rasteriser or the backend, keeping the backend's images and the memory in step, the frame file and its notes |
| `graphics_program.c` | the vertex stage (no game name of its own): the program memory the game loads its vertex programs into, and a vertex run through the selected program, instruction by instruction, on the host's processor |
| `graphics_raster.c` | the triangles (no game name of its own): a primitive's vertices to triangles, the near plane's cut, the cull mode, and the software rasteriser (through the pixel stage and the depth test when the draw needs them) |
| `graphics_pixel.c` | the pixel stage (no game name of its own): texture formats and their texels (swizzled, linear, palette, compressed blocks), address modes and filters, the pixel program's register combiners and final combiner, the alpha test, the depth test's state and compare, the blend |
| `graphics_vulkan.c` | the Vulkan drawing backend, off unless `HALO2_PORT_GRAPHICS=vulkan` (no game name of its own): the loader, the host device, an image per colour target and one for the depth and stencil buffer, the clears, the drawing pipeline and its SPIR-V shaders, the copies to and from the memory, the check |
| `vulkan_api.h` | the part of the Vulkan interface the backend uses, declared from the public specification (the host needs no Vulkan development package) |
| `graphics_push.c` | 15 names: the push buffer size and segment size, the space requests, the start and end of a push, fences, the lazy vertex state, the kick, the busy test, the vertex cache flush, callbacks and visibility tests |
| `graphics_resources.c` | 22 calls: creating textures (2D, cube and volume; swizzled and linear) and palettes, the palette header, register and release, busy and block, the lock and unlock calls of textures, cubes, volumes, palettes and surfaces, surface levels, descriptions, and finding a surface within a texture |
| `graphics_state.c` | 27 calls: render and texture-stage states, the shader constant mode, pixel shaders, vertex constants and programs, stipple, scissors, depth clip planes, textures, palettes and indices |
| `graphics_draw.c` | 9 calls: begin and end, the five vertex data forms (each vertex through the vertex stage, the primitive drawn at its end), and drawing vertices and indexed vertices from the vertex streams; and the reader of the push words the game writes itself |
| `graphics_memory.c` | the video memory window, format sizes, face and level layout, the headers the device creates (no game name of its own) |
| `graphics_record.c` | the push recorder: off unless `HALO2_PORT_PUSH_RECORD` names a file (no game name of its own) |
| `device_test.cpp`, `test.h`, `test.py` | the test and its build |
| `record_test.cpp` | the push recorder's test |
| `frame_test.cpp` | the frame's pixels, run on the headless device and on the Vulkan backend |
| `draw_test.cpp` | the first geometry: immediate primitives, push words and draws from vertex streams through the game's built-in vertex program, run as `frame_test.cpp` is |
| `pixel_test.cpp` | the pixel stage: the game's font and pixel program, texture formats, filters, blend modes, the alpha test, the cull mode, the depth test, run as `frame_test.cpp` is |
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
- **Swap** paces the frames as a display would, from the presentation
  block's interval: function_128c0 asks for one or two blanks a frame (its
  modes 1 and 2, with 0x80000000 added when the settings let a late frame
  show at once), 0 (its default mode: one blank), or the immediate value
  alone (its mode 0, and function_12490's first device: no wait). A frame
  is shown that many blanks after the one before it and Swap returns then;
  a late frame does not wait. The game needs the pace: its loops
  (function_12b6f0, loading_screen_idle, function_223240) call
  main_time_wait_for_vblank, which waits only when the game is more than a
  frame ahead, then present; without a pace the whole-game run presented
  thousands of frames a second. Then Swap counts the frame; the back
  buffer stays the same memory (the game's views of it, function_14600,
  stay right). The front buffer is memory of its own that nothing writes.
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
  names is 0x9f), the texture state table 4 stages of 32 (function_1cf80
  sets textures on stages 0 to 3); graphics_push.h declares both bounds
  (`PORT_RENDER_STATE_COUNT`, `PORT_TEXTURE_STAGES`), so the definitions
  and any stand-in for them have the same size.
- **A created texture's layout:** levels one after the other from the
  largest, each 128-byte aligned, a cube map's six faces one after the
  other.
- **References:** the frame buffers belong to the device (the game's
  releases never free them); a level's surface holds a reference on its
  texture; a header the game built itself only loses the reference.
- **The draws:** the immediate primitives and the game's own push words
  are drawn (the first geometry, below); the draws from vertex streams
  and index lists are counted. **The clear** is done, its depth and
  stencil parts too (next section).

## The frame's pixels: the clear, the viewport and the game's own writes

Round 334's step, the first of the drawing backend, needs no shader.

**What the game's code shows.** The clear covers the viewport, not the
target: when the picture is letterboxed, function_14b60 first calls
function_14ac0, which sets the viewport to the whole 640 x 480, clears,
and puts the saved viewport back before the caller's own clear. All
seven clear calls pass no rectangles. The flag word is built by
function_14b60 from the game's own flags: its bit 0 gives 0xf0 (the
colour), its bits 1 to 4 give 0x10, 0x20, 0x40 and 0x80 (one channel
each), its bits 5 and 6 give 1 and 2 (depth and stencil). It is the
graphics unit's clear word, whose channels the public register
descriptions give as red 0x10, green 0x20, blue 0x40, alpha 0x80. The
colour is a 32-bit word, alpha in the top byte, then red, green and blue
(the game clears a normal map's target to 0x8080ff, the flat normal),
and a 32-bit frame buffer pixel is the same word (function_13d80 writes
one word a pixel). The game makes its own headers over the frame
buffers' memory (function_14600: the back buffer's words over the depth
buffer's data as a colour target, function_14bc0's case 3), so a target
is known by where its pixels are, not by its header.

**The target layer** (`graphics_target.c`) works on linear 32-bit colour
surfaces in the device's video memory (formats 0x12 and 0x1e: the back
buffer and the game's views). A clear of any other target (the 64 x 64
render textures, 16-bit ones) is counted, as before.

- **Headless:** the clear fills the viewport's rectangle (kept inside the
  target) of the target's memory with the colour word, or only the bytes
  of the channels asked for. The memory the game then locks holds the
  clear, and what the game writes there (function_13d80, through the
  0xf0000000 view) completes the frame.
- **Vulkan on:** the backend keeps an image off screen for each target
  (same size, a format whose four bytes are in the frame buffer's order,
  so every copy is byte for byte). A clear of all four channels is a
  clear command on the image, over the viewport's rectangle. Before the
  game reads or writes a target's memory (the lock calls and the pixel
  finder) the image's pixels are copied into the memory when the image is
  newer; from then on the memory counts as newer, and it is copied into
  the image before the backend works on the image again and when the
  frame is presented. A clear of some channels only is done in memory
  (the image's pixels come to the memory first), because a clear command
  writes all four. Commands are given to the host device, and waited
  for, when their result is needed.
- **The viewport** is the clear's rectangle; nothing else uses it yet.

**The switch and the host device.** `HALO2_PORT_GRAPHICS=vulkan` turns
the backend on when the first device is created; a line on the standard
error names the host device. `HALO2_PORT_VULKAN_DEVICE` picks the host
device whose name contains its value (`llvmpipe` is the software one);
without it the first device that is not a software one is taken, else
the first. The loader (`libvulkan.so.1`) is loaded by name at that
moment; when it, a device or any later call fails, one line says so and
the headless paths go on.

**The frame file.** `HALO2_PORT_FRAME_FILE` names a file that presented
frames are written to, with either backend: from the backend's image
when it is on (read back from the host device), from the back buffer's
memory when not. With `HALO2_PORT_FRAME_NUMBER=n` only frame n is
written (1 is the first frame presented since the program started);
without it the first frame is written and then the newest one at most
once a second. The file is a 32-bit bitmap picture (a 54-byte header,
then the rows from the bottom one up, four bytes a pixel in the frame
buffer's order), written under a temporary name and renamed. Two runs
that present the same frame write the same bytes, whichever backend
drew it: that is the check of the backend against the headless device.
Beside the picture, under its name with `.txt` added, go the backend's
name, the frame's number and size and the target layer's counts at that
moment: clears done in memory, by the drawing backend and not drawn,
copies each way, frame files written, frames checked and frames that
differed.

**The check in one run.** `HALO2_PORT_GRAPHICS_CHECK=1` (with the backend
on) keeps the headless device's memory alongside the backend's image. A
clear is done both ways, on the image and in the memory. The image's
pixels never come back to the memory; what the game writes into the
memory is found by comparing the memory with a copy kept when the two
were last in step, and only the rectangle that changed is copied into
the image, so the rest of the image stays what the backend drew. At
every presented frame the image is read back from the host device and
compared with the memory byte for byte. A frame that differs is counted
and the first eight are noted on the standard error with the first
differing pixel; a line with the totals comes after the first frame and
every 600 frames. The check is right as long as everything the backend
draws has a twin in memory: the clears are done both ways, and since
round 335 the software rasteriser draws every triangle the pipeline
draws into the memory too, so the check compares the two rasterisers
(below). The depth and stencil image is compared with its memory at
every presented frame as well.

**The checks** (`frame_test.cpp`, 53 in each run, 15 of them the depth
buffer's): the frames are made as
the game makes them (function_14bc0's target and viewport, function_14ac0
and function_14b60's clears, function_13d80's grey pixels through the
0xf0000000 view, function_13f10's presentation), the test keeps its own
copy of what the frame must hold, and compares byte for byte both the
memory a lock gives and the pixels the backend holds: a letterboxed
picture; a smaller viewport that keeps the earlier frame around it;
viewports at, past and outside the target's edges; clears of one and two
channels; depth and stencil alone; 256 clears that take every channel
through every byte value, at the host's floating-point precision and at
the game's (53 bits); the game's colour view of the depth buffer's
memory; a target the device does not work on, and a clear after its
target was released; 40 frames of the same calls in a fixed
pseudo-random order (clears of all and of some channels over viewports
in, across and outside the target, the whole-picture clear, the game's
rectangles), compared at every lock and every presentation; a reset to
another size; a second device after the first is released; and, with
the backend's check on, that every presented frame was compared and
none differed. `device_test.cpp` has three checks of the clear under
its own name.

**In the whole game** (lane 7's `port/link.py --run`, which passes the
environment on): the frames the run reaches clear the back buffer once
and write function_13d80's rectangle, the game's own message about its
disc, which it shows because it has none of its files. With the check
on, every one of those frames' images equals the headless device's
memory, and a numbered frame's file is the same bytes from a headless
run and a Vulkan run.

**Three things to know about the backend as it is.** The clear colour
goes to the host device as four fractions, each a byte of the colour word
over 255. The Vulkan specification says a device gives back one of the two
bytes nearest the fraction times 255 and should take the nearer; the test
clears with all 256 levels of every channel and compares, on the host's
software device, and `HALO2_PORT_GRAPHICS_CHECK` makes the same
comparison on every frame of any run, so a device that rounds another way
shows as counted differing frames. The loader is built for the host's own
32-bit rules, where a 64-bit member of a structure sits on a 4-byte
boundary; `graphics_vulkan.c` checks the sizes of the structures that hold
one when it is compiled, so a build with another alignment (the switch the
game's own code is compiled with) stops there instead of handing the
loader structures it would read wrongly. And when a call fails in the
middle of a run the backend turns itself off with one note and the
headless paths go on; a clear the image held and the memory had not yet
got is lost for that one frame.

**The depth and stencil buffer (round 335).** The game asks for format
0x2a (function_12490, and function_128c0 unless g_485ac8 asks for 0x2b,
the floating-point depth, which is counted and not cleared); function_13f10
reads it at 4 bytes a pixel. The public register descriptions of the
graphics unit give a 24-bit depth above an 8-bit stencil in each such
word, the depth a fraction of the largest 24-bit number; the device keeps
that word. The clear's depth is a float from 0 to 1 (every caller passes
1.0 but function_14b60, which passes its caller's), taken to the nearest
24-bit step; its stencil a byte. Flag 1 clears the depth alone and flag 2
the stencil alone, each keeping the other, within the viewport as the
colour. Headless, the words are written in the buffer's memory. With the
backend on, the buffer has an image of its own: a 24-bit depth and 8-bit
stencil format when the host device has one (`llvmpipe` has), else a
32-bit float depth with the stencil (the word's depth as a fraction,
taken back to the nearest step); a pass with that one attachment clears
a rectangle of either part; the copies to and from the memory go through
the two parts (depths, then stencils) and are put back together as the
device's words. The game's colour view of the depth buffer's memory
(function_14600) clears the same memory, and a depth clear after it
starts from those words.

**What the step leaves out:** targets that are not linear 32-bit surfaces, and
the game's own render targets, which lie in its own physical memory
(function_1db10) and not in the device's window: a clear of either is
counted (no frame the run reaches clears one);
textures, pixel shaders, blending, the depth and stencil tests, culling,
points and lines, the draws from vertex streams (the first geometry
draws the rest, below); showing the frame in a window. A read of a
target's memory that goes through no device call (the game's own
`data | 0x80000000` reads) would not see what the backend drew since the
last lock; none of the frames the run reaches does that to a frame
buffer.

## The first geometry: the vertex stage, the triangles, the pipeline

**The vertex stage** (`graphics_program.c`). The game loads its vertex
programs itself (the program-load call at address 0,
function_1c590; its built-in program `g_43f2b0` through function_1c2e0
when a shader has none) and selects them
(the direct program-select call, function_1c710). A program is a
word whose bits 16 to 23 count its instructions (g_43f2b0: 0x00152078,
21 of them; function_1c2e0's byte count over 16 agrees), then four words
per instruction. The device keeps a program memory of 136 instructions
and runs each vertex through the selected program on the host's
processor: the vertex registers are the inputs, the 192 constants (the
game's addresses -96 to 95) the constants, and the outputs are the
position, the first colour (kept within 0 to 1) and the first texture
coordinates. The instruction fields follow the public, open-source
descriptions of the graphics unit's vertex programs, written out in the
file's own words; decoded that way, g_43f2b0 does exactly what the
game's constants are made for: it transforms the position by the four
rows function_35b90 writes at 81, multiplies by function_12fa0's
register -86 (half the width, minus half the height, 16777215 for the
depth) and by the reciprocal of w, and adds register -85 (the window's
centre plus 0.5). So the position output is already in the window, a
pixel's centre at its corner plus a half, and every vertex the game has
drawn so far ran with no operation the stage did not know. An
instruction's scalar result goes to its own temporary only when the
instruction has no vector operation; with one (even one that writes
only an output) it goes to temporary 1. The game's own programs show
it (round 336): the title scene's programs end with the same window
transform, its reciprocal of w paired with a multiply into a texture
output and read back from temporary 1's w; taken the other way, a third
of the scene's draws landed every vertex on the window's centre.

**The triangles** (`graphics_raster.c`). An immediate primitive's
vertices, at its end, become triangles: a list, a strip (every other
triangle turned round), a fan, a list of quads (two triangles over the
first corner's diagonal). Points and lines are counted, not drawn. The
software rasteriser draws a pixel when its centre is inside, with the
corners taken to 1/256 of a pixel and a centre exactly on an edge drawn
for the triangle whose top or left edge it is, so triangles that share
an edge draw each pixel along it once. The colour is weighed between the
corners (plane equations from the first corner, single precision) and
rounded to a byte, a value exactly half-way going to the lower (each
part less 1/1024 of a step, in both rasterisers). The draw stays inside
the viewport, as the clear does, and writes the colour word's bytes the
game's write mask covers (the colour write-enable state: the game writes
0x1010101 for all four and 0x10101 for the colours without the alpha,
the top byte, so one bit per byte; a device starts at 0x1010101).

**The pipeline** (`graphics_vulkan.c`). The backend draws the same
triangles: one pipeline per write mask, made when first needed, a
buffer the corners pass through, and two shaders that are SPIR-V words
written in the file (version 1.0, the Shader capability; each
instruction commented): the vertex shader passes a corner's place and
colour on, the fragment shader the colour less the nudge, neither
weighed by depth. A corner's window place reaches the device unchanged:
the viewport is twice a power of two wide and high, centred on the
window's corner, so the device's scale is that power of two and the
place is given as a fraction of it, both exact; the scissor is the
viewport rectangle.

**How close the two are.** On `llvmpipe`, every frame of the tests whose
corners lie on whole pixels is the same in both, byte for byte, and so
is a frame of the game's own (its loading text, 2,124 primitives by
frame 100): same pixels drawn, same colours; with the check, 114 of the
game's frames were compared and none differed. In the test's frame of 300
triangles with corners anywhere and 21 blended polygons, every pixel
drawn is the same and one pixel of 307,200 has a byte one step apart:
the two devices weigh a blended colour each in its own single-precision
way, and that pixel lands either side of a rounding point. The check
counts such frames apart ("one step apart in a few blended pixels": no
more than one pixel in 10,000, no byte more than one step) from frames
that differ.

**Choices where the game's code shows no value:** the quad's diagonal;
the half-way rounding; the write mask a device starts with; the
viewport as the draw's scissor; triangles that reach more than 2,048
pixels from the window's corner are clipped there by the backend's
device and not by the software one (the game's targets are 640 x 480).

## The pixel stage: textures, the pixel program, the blend

Since round 336 (`graphics_pixel.c`). A draw goes through the pixel stage
when a pixel program is set (the device's set-pixel-program call), the blend
or the alpha test is on; otherwise the vertex colour is written as
before. The rasteriser then weighs, per pixel, the two colours and the
four texture coordinates the vertex program wrote (outputs oD0, oD1, oT0
to oT3) and hands them to the stage.

**Textures.** Each stage whose texture mode is 1 (a 2D texture) reads the
texture set on it (the set-texture call), level 0, through the stage's
address modes (wrap, mirror, clamp, border) and filters (point, or linear
over the four texels around the place, texel centres at the half). The
formats read: 32-bit with and without alpha, 16-bit 4444, 1555 and 565, the
8-bit greys and alphas, the palette format (through the stage's palette,
the set-palette call) and the three compressed block formats, swizzled
or linear as the device code says. A swizzled texture's texels are in the
order function_358d0 gives; a linear texture's coordinates are in texels,
a swizzled one's in fractions of its size (function_35b90 scales them so).
The game's font (function_1eff0, function_1f5c0) is format 0x1d: linear,
4 bits a channel, a transparent white border round every glyph.

**The pixel program.** The game's pixel programs are register combiner
words (function_35b90 builds the text's): up to eight general stages,
each an RGB and an alpha half with four inputs (a register, its part and
a mapping), outputs (two products or dot products and their sum or a
choice between them, a scale and a bias) and constants, then the final
combiner (A times B plus one minus A times C, plus D; E times F; G the
alpha). The registers: zero, the two constants (the program's own or,
per stage, the unique ones), fog, the two vertex colours, the four
textures, R0 (starting with texture 0's alpha) and R1. The meanings follow
the public, open-source descriptions of the graphics unit and the public
register combiner specification, in the file's own words.

**The alpha test, the blend and the cull mode.** The alpha test compares
the program's alpha, as a byte, with the reference (the eight compare
functions); the blend takes the factors and operations as the public
OpenGL numbers function_142f0's tables hold (mode 0, the text's: source
alpha, one minus source alpha, added), with the constant blend colour,
and min, max and both subtractions. The cull mode drops the triangles
that turn the way it names: the game draws its text and screen
rectangles with 0x901 as corners going round clockwise on the screen
(function_1f3a0, function_36880), and those are drawn.

**The depth test.** The depth-enable render state at 2, which the game sets for its 3D
draws (function_043a40, function_02b400, function_023540), tests w; 1
would test the window z. The game scales its projection so that w is
already in 24-bit depth units: function_13450 gives the depth clip
planes as near over far times 16777215 and 16777215, so w at the far
plane is the largest depth. The device keeps w itself in the depth
word's top 24 bits (above the stencil byte), weighs it across a
triangle through its reciprocal (what the screen weighs evenly), drops
pixels whose w lies outside the clip planes, compares with
the depth-compare render state (the compare functions the alpha test has) before the
pixel's colour is worked out, and writes after the alpha test when
the depth-write render state is on. Before that, triangles are cut at the near
plane: the game's programs end with the window transform (the place
times function_12fa0's scale over w plus the centre, registers -86 and
-85, which the programs read as constants 10 and 11), so a corner's place
before the division is recovered from the window place and w; a triangle
wholly nearer than the near plane is dropped, one across it is cut where
its edges reach the plane (every output weighed there too) into one or
two, which go back to the window the same way and are then culled. The
stencil test is counted, not run.

**With the Vulkan backend.** The backend's pipeline has no pixel stage
yet: a draw that needs one is drawn in memory by the software path (the
backend's image is brought to the memory first, and back before it is
read or presented), and the notes count such draws. A draw with the
depth test brings the backend's depth image to the memory the same way.

**Choices where the game's code shows no value:** the alpha and colour
as bytes for the alpha test; the magnifying filter when the texture
changes by at most one texel a pixel; the fog register's factor (fog is
not run); texture modes other than 0, 1 and 4 read as zero and counted.

## Draws from vertex streams

Since round 336. The game draws its decals, model parts and lists
(unknown_01cf50.cpp, unknown_03bcb0.cpp, unknown_03f2b0.cpp,
unknown_224fd0.cpp) from vertex buffers: function_1c620 keeps, per
stream, the buffer word, the stride and the offset in s_shader_cache,
and function_1c710 passes them with the attribute table to the
stream-input call. The buffer word is a resource header whose data word
is the vertices' physical address (function_43890 makes such a header,
function_439d0 reads the vertices at the data word `| 0x80000000`).
The plain stream draw reads the vertices from a first one,
the indexed stream draw through the 16-bit indices the game
passes (plus the set-indices call's base, 0 at its one call); each
register the attribute table gives parts is read from its stream at the
vertex's place (the types the inline array has), the others keep the
values the vertex-data calls gave them, and the primitive goes through
the vertex stage and the rasteriser as an immediate one. A draw whose
buffer word or data cannot be the game's memory is counted and not
drawn. `draw_test.cpp`'s seventh frame draws a quad list from a first
vertex, a strip and a list through indices, one with its colour from a
second stream at an offset.

**Seen in the whole-game run, round 336** (lane 7's run with the maps,
headless, 30 seconds): the loading text in the game's font, then the
title screen (its logo, "PRESS START TO CONTINUE" and the rippled lines
in the game's own pictures) from about frame 135, with the title's 3D
scene behind it drawn from vertex streams. At the round's end, by frame
147: 2,606 stream draws and 1,525,446 vertices read from the streams
(none the device could not read, every attribute type known), 429,974
triangles, 29.2 million pixels through the pixel stage, 7.5 million kept
out by the depth test, 100,340 triangles cut at the near plane. The
software pixel stage makes a title frame take a few tenths of a second
to seconds.

## What the game writes into the push buffer itself

Besides its calls, the game writes words into the push buffer directly in
five functions; everything else it sends through calls. A drawing backend
has to read these words, in order with the calls around them: the debug
lines begin with the device's begin call (from function_1ee60) and end
with a word the game writes itself (function_1ef70), so the device never
sees the matching end call for them.

Each block is a header word followed by its data words. In the header,
bits 0 and 1 are clear, bits 2 to 12 give the method's address, bits 13 to
15 the subchannel (always 0 here), bits 18 to 28 the number of data words,
and bit 30 says that every data word goes to the same method (without it,
the data words go to that method and the ones after it, 4 bytes apart).
The meaning of each method below follows the public, open-source
descriptions of the console's graphics unit (its 3D class's registers),
said in this file's own words, and agrees with what the game's code does
around the words.

| Writer (file) | Its space | Method, data words | What the words do | Callers (when) |
| --- | --- | --- | --- | --- |
| function_1ef70 (unknown_020560.cpp) | `MakeSpace` when the pointer has reached the limit | 0x17fc, 1: 0 | begin/end with 0: ends the primitive (a line list or strip begun by function_1ee60 through the begin call) | function_1ee60 when the primitive kind changes, function_1ee50, the end of function_1ed70: debug lines |
| function_1ed70 (unknown_020560.cpp) | `MakeSpace` at the limit | 0x1964, 1: a packed colour with red and blue swapped | vertex input 9 as four unsigned bytes (the four-byte inputs are 4 bytes apart from 0x1940); the points follow as two-short vertex-data calls on input 0 | function_235d69: a screen rectangle's outline (5 points, a closed line strip) |
| function_20bb0, the visibility tests (unknown_020560.cpp) | `MakeRequestedSpace` (half a segment, a segment) at the limit | 0x17c8, 2: 1, 1 | the first word clears the pixel-count report, the second (0x17cc) turns pixel counting on; then the test's own draw and the call that ends the visibility test | function_3c270, function_2dd30, function_2df00: per visibility query (the test's pixel count becomes the game's visible fraction) |
| function_4b220 (unknown_01cf50.cpp) | `BeginPush(words + 5)`, every time | 0x17fc, 1: the primitive; 0x1818 same-method, n: the vertices; 0x17fc, 1: 0 | begin a primitive (g_43fdc0 maps the game's kinds 0 to 4 to 1, 2, 5, 8, 6: points, lines, triangles, quads, a triangle strip), the vertices inline (fewer than 2048 words, filled by the caller's callback), end | function_35b00 (each queued immediate draw), and a 20-vertex quad draw in unknown_01cf50.cpp |
| function_23ed30 (unknown_23d970.cpp), through function_015d00 | function_015d00, 0x2e words: at the pointer while pointer + 47 words < limit + 0x80 words, else `MakeRequestedSpace` | 0x1a00 + 16 x input, 4: four floats (five inputs); 0x1880 + 8 x input, 2: two floats (two inputs); 0x1940 + 4 x input, 1: a colour; 0x17fc, 1: 8; 0x1818 same-method, 8; 0x17fc, 1: 0 | eight vertex inputs (the inputs g_470a3c to g_470a58 name) set to constants for the whole quad (two points, sizes, a colour, three four-float vectors), then one quad of four vertices whose only own data are the corners (0,0), (1,0), (1,1), (0,1) as pairs of 16-bit values, each with a zero word; the vertex program places the quad | function_157020 (unknown_156b60.cpp, effects) and the sprite drawing in unknown_224550.cpp: one quad per sprite |

So a backend needs five kinds of word from the push buffer: begin/end, the
inline vertex array, the constant vertex inputs (four floats, two floats,
four bytes) and the pixel-count report pair.

**Run since round 335:** the device reads these words itself
(`port_push_run`, graphics_draw.c). Whenever it gets control (a space
request, `EndPush`, `Swap`, a clear, a render target, viewport, render
state, constant or program call, `Begin`) it runs the words written
since it last looked, up to the push pointer, and after each space
request it goes on from the room it handed out. Begin/end, the inline
array and the three vertex-data forms are run through the vertex stage
and drawn as the immediate calls are; the pixel-count pair and any other
method are counted as passed over (the notes say so once). An inline
array's vertex is laid out by the attribute table the game passes with
its program (function_1c330's: 16 entries of 16 bytes, the format word
third, function_35790's codes: the type in the low four bits, 2 a float,
0 a colour word, 4 bytes in order, 1 and 5 shorts, 6 three packed
parts, the count above it): the registers that have parts, in register
order, each a whole number of words, as the public descriptions of the
graphics unit give it. `draw_test.cpp`'s sixth frame writes the words as
function_4b220, function_23ed30 and function_1ef70 do.

**Seen per frame, round 336:** the title screen's frames write push
words of their own (206,916 words read by frame 155, none passed over;
which of the five writers wrote them was not recorded).

**Seen per frame, round 335:** with the maps the run reaches the loading
screen (with a diagnostic stand-in past function_35790, which stops the
plain run: see the report), 135 frames: the game draws its loading text
with the immediate calls (2,564 primitives by frame 120), and writes no
push words of its own yet (0 read). Round 334's count:

**Seen per frame:** in the frames lane 7's whole-game run reaches (no map
loaded: the game's own files are not there), the game writes none of
these: 0 words in 1,788 frames at 60 a second (and 0 in 128,932 frames
before Swap kept the pace). None of the five writers runs without a map
(no effects, sprites, visibility tests or debug drawing). The recorder below counts
them as soon as a run gets that far.

### The push recorder

`graphics_record.c` records these words when `HALO2_PORT_PUSH_RECORD`
names a file. While it records, every pointer the device hands out sits
0x80 words above the buffer's start and the limit at the start, so every
space check of the game's fails and asks the device (function_015d00's
check included): each block the game writes follows a request whose
return address is in the function that wrote it. The block is read at
the next request, at each presented frame and when the device goes. The
file is a table, rewritten at most once a second and when the device goes:
one row per writer (a code address in the running image; the image's
symbols name the function, for example with `addr2line -f -e
image-run.elf`), method, subchannel and same-method flag, with the data
word counts seen, how many times, in how many frames and at most how many
in one frame, and for one-word methods the small values seen (a bit per
value below 32: the primitives). Words that are not a method header the
game writes are counted, not read.

## What a headless device cannot give

- Pixels beyond what is drawn so far: no stencil test, no fog, no cube
  or volume textures, texture modes other than 2D textures and
  coordinates as colours, no points or lines; linear 32-bit targets
  only. Visibility tests count no pixels. The software pixel stage is
  slow (the title screen runs at about 5 frames a second on the host);
  the backend draws none of the pixel stage itself yet.
- A window: frames go to a file (`HALO2_PORT_FRAME_FILE`); the window
  waits for a yes, since it would open on the user's display.
- The `0xf0000000` view needs the addresses 0xf3145000 to 0xf4000000 free
  when the program starts. When randomisation took them, the program runs
  again without it (above); when even that fails (a host that refuses to
  turn randomisation off), the two read-backs that use the view
  (function_13f10's screen shot, function_13d80) would fault. The test
  reports it.
- The palette header call gets the palette's address with bit 31 cleared
  (function_015b70); a map's palettes above 2 GB in the host process would
  not be found again at `| 0x80000000`. The device itself never reads them.

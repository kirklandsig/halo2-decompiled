<!-- port/graphics: the port's graphics device: where to begin, its files, its
     two ways to draw with their rules and reasons, every setting, the tests,
     and what is not done. -->

# The port's graphics

`port/graphics/` is the native code behind every graphics call the game makes: 89
names (83 calls and 6 data words) that the game's objects refer to, from creating
the device to presenting a frame. The game's source is not changed for it; the
device answers each call as the console's would, as far as the game can tell.

There are two ways to draw, and both give the same picture:

- **the software path** (the default): the device draws into the memory the
  game sees, on the PC's processor. It is also the reference the other path is
  held against, and what draws whenever the other path cannot;
- **the Vulkan backend** (`HALO2_PORT_GRAPHICS=vulkan`): the draws go to the
  host's graphics card, into images the backend keeps.

The device itself opens no window ("headless" in the source): presented frames
go to the port's window (`port/window`), to a picture file when one is asked
for, or nowhere.

Everything here is written from what the game's own code passes, tests and
reads back, and from public descriptions of the graphics unit where the code
does not say what a word means; nothing from the console's library. Where
neither says, the port makes a choice, listed below.

## Where to begin

**To read the code**, follow one frame through these files, in this order:

1. `graphics_device.c`: the game creates the device, sets its targets, clears
   them, and presents what it has drawn;
2. `graphics_state.c` and `graphics_resources.c`: it sets states and makes textures;
3. `graphics_draw.c`, `graphics_streams.c`, `graphics_push.c`: the three ways a
   draw comes in;
4. `graphics_program.c`: the draw's vertices go through the game's vertex program;
5. `graphics_triangles.c`: they become triangles;
6. `graphics_target_draw.c`: the triangles go to one of the two paths, which are
   `graphics_raster.c` with `graphics_pixel.c`, and `graphics_vulkan.c` with `vulkan/`;
7. `graphics_present.c`: the finished frame goes to the window.

**To test a change**: `python3 port/graphics/test.py`, from the root of the tree
([Building and testing](#building-and-testing)). A rule of drawing is in both
paths, and the tests compare the two pixel for pixel.

**To play**: the [settings for a player](#for-a-player) are few, and none is needed.

## The files

| File | What it holds |
| --- | --- |
| **The device** | |
| `graphics_device.c` | creating, resetting and releasing the device, the present, the vertical blank's thread, the frame buffers, the render target, viewport and clear calls |
| `graphics_state.c` | render and stage states, shaders and their constants, the textures set on the stages |
| `graphics_resources.c` | textures, volumes, cube maps, palettes, surfaces: made, locked, tested for busy, released; the list of them all |
| `graphics_memory.c`, `graphics_formats.c` | the device's part of the console's memory; the sizes of formats, and where a texture's levels and faces lie |
| `graphics_visibility.c` | the visibility tests (how many pixels of a draw were seen) |
| `graphics_log.c`, `graphics_files.c` | the log's lines, each said once; the small files the device keeps, and how a new one takes an old one's place |
| **A draw, for both paths** | |
| `graphics_draw.c`, `graphics_streams.c` | the immediate primitives; the draws from vertex streams, with or without indices |
| `graphics_push.c` | the push buffer: its size, the space requests, fences, callbacks, and the reader of the words the game writes into it itself |
| `graphics_program.c`, `graphics_program_rows.c`, `graphics_program_code.c` | the vertex stage: the game's vertex programs, run on the host's processor for both paths: one vertex; a block of 16; a block by machine code written for the program |
| `vertex_code_x86.h`, `vertex_code_arm64.h` | the writers of that code: for 32-bit x86, and Scarlet-Noble's for ARM64, shared by Android, Linux and macOS |
| `graphics_triangles.c`, `graphics_planes.c` | a draw's vertices become triangles (assembly, cuts, cull), and a triangle's numbers before any of its pixels |
| `graphics_target.c`, `graphics_target_draw.c` | colour targets, depth buffers and their clear, keeping the backend's images and the memory in step; a draw's way to the path that draws it |
| `graphics_present.c`, `graphics_frame_file.c`, `graphics_frame_notes.c` | the finished frame: to the window; to a file, for tests; the notes beside that |
| `graphics_lod.h` | the level of detail of reads whose place is worked out at the pixel, written once and compiled for both paths |
| **The software path** | |
| `graphics_queue.c`, `graphics_bands.c`, `graphics_meets.c`, `graphics_threads.c`, `graphics_census.c`, `graphics_queue.h` | the queue of draws, the threads that draw it, and the draws counted by kind |
| `graphics_raster.c`, `graphics_raster_*.c`, `graphics_raster_lanes.h` | the rasteriser: which pixels a triangle covers; what a draw's bands need to know of its triangles, and what lies hidden; its walk along a row, several pixels at once |
| `graphics_pixel.c`, `graphics_samplers.c`, `graphics_pixel_colour.c` | the pixel stage, a pixel at a time: a draw's state, tests and blend; texture formats and filters; the pixel programs |
| `graphics_plan.c`, `graphics_plan_*.c`, `graphics_wide.c`, `graphics_pixel_lanes*.h`, `graphics_combiners*`, `graphics_kept.c`, `graphics_plan.h` | the same for several pixels at once: a draw's state worked out once, its pixels side by side, its pixel program as code, textures kept unpacked |
| `graphics_stages.h`, `graphics_lanes.h`, `graphics_halves.h`, `graphics_neon.h` | what these files share, and the steps "several pixels at once" is written in: by the processor's own eight, by two fours, on 64-bit ARM |
| **The Vulkan backend** | |
| `graphics_vulkan.c`, `vulkan/` | finding and opening a card; the rest by subject in `vulkan/` ([its parts](#the-backends-parts)) |
| `graphics_shader_*.c` | the backend's shaders, written as SPIR-V words from a draw's shape: the words and exact steps (`spirv`), the vertex shader (`vertex`), and the pixel shader: put together (`fragment`), colours and coordinates at the pixel (`weigh`), levels of detail (`lod`), texture reads (`texture`), the game's combiners, tests and blend (`combine`); those of [the lighter way](#the-lighter-way) (`light`); the shaders no draw changes (`fixed`) |
| `graphics_texels.c` | a texture's level as bytes, as the card takes it |
| `graphics_shapes.c`, `graphics_code.c` | the file of shapes kept from run to run; the driver's finished code, kept too |
| `graphics_level.c`, `graphics_level_tables.c`, `graphics_level_trails.c`, `graphics_own.c` | a level's shapes, worked out from its loaded materials; the game's tables and bitmaps, read for them; the trails of shots and sparks; the shapes of the passes the game draws with no material |
| `vulkan_api.h` | the part of the Vulkan interface the backend uses, declared from the public specification, so that a build needs no Vulkan package |
| **Frames left out, measurements, notes** | |
| `graphics_frames.c` | which presented frames are drawn |
| `graphics_time.c`, `graphics_slow.c` | where a frame's time goes; the log's line for a slow frame |
| `blank_wait.cpp` | the game's own wait for the display. The console's is a loop that keeps the processor busy for most of a picture; here the thread sleeps until the same blank |
| `graphics_record.c`, `graphics_passed.c` | a record of the words the game writes into the push buffer itself; the device's own list of what the game sets and it does not carry out |
| **Headers** | |
| `graphics.h` | the headers by subject, all of them, for tests and other folders; a file here includes those it uses. `graphics_core.h` is what every file needs. Those with `_internal.h`, `graphics_present.h` and `graphics_stages.h` are for the few files their first lines name. `graphics_test_calls.h` and `pixel_counts.h` have what the tests ask the device besides the game's calls: its counts and switches |
| **Tests** | |
| `test.py`, `*_tests.py`, `graphics_tools.py` | what builds and runs the tests, a file for each subject, and what those share ([Building and testing](#building-and-testing)) |
| `*_test.cpp`, `pixel_test*.h` | the tests, written as the game calls the device; the parts of the longest one |
| `test.h`, `test_drawing.h`, `levels_test.h` | what they share: the checks; a device, a vertex program, random numbers; made-up levels |
| `host/` | the tests that call the port's own functions, and the stand-in for the Vulkan loader ([host/README.md](host/README.md)) |
| `port/speed` | the tests and notes on speed of the software path |

## How the parts meet

**The game's objects.** The game calls the device through plain functions with the
console's names and calling conventions. Each is defined here with the symbol a game
object refers to (`PORT_GFX_EXPORT`), declared with the very types of the platform
headers the game is compiled with (`port/platform`), so a definition that disagrees
does not compile. The data the game reads and writes by name are plain C data.

**The device object.** The device pointer names one block of 0x2000 bytes.
The game reads and writes three words of it itself: the push pointer (+0), the
push limit (+4) and a flag word (+8); the depth clip planes lie at +0x1c10 to
+0x1c18, where the game stores them.

**The push buffer.** Host memory of the size the game asked for, with room
past the limit, since one of the game's functions writes up to 0x80 words
beyond it. A request that does not fit in the rest starts again from the
top; a larger one gets a larger buffer. The game writes some words there
itself ("What the game writes into the push buffer itself").

**Video memory.** The game keeps a resource's place as a physical address and
reaches it by setting its top bits: 0x80000000 for its own reads, 0xf0000000
for what it locked. So the device's memory has to lie at both. The game's own
physical memory runs from 0x61000 to 0x3145000 (`port/runtime` holds it); the
device takes the rest of the console's 64 MB, 0x3145000 to 0x4000000, as one
block seen at 0x83145000 and at 0xf3145000 (`port_host_map_twin` in
`port/runtime`). It is taken as the program starts; where a library already sits
there the runtime starts the program again (`port/runtime/README.md`). On
Windows a view starts on a 64 KB boundary, so the block starts 0x5000 lower.

**Formats and sizes** come from the game's own tables: `g_texture_hardware_format_table` (its bitmap
formats to the device's, swizzled and in rows) and `g_bitmap_bits_per_pixel_table` (bits a pixel; a
format no table names has 32). A texture the device makes has its levels one
after the other, each on a 128-byte step, and a cube map its six faces.

**Between the folders.** `port/link.py` builds every C file here with
`test.py`'s `RUNTIME_CC` and links it into the game; the tests' `.cpp` files
and `host/` stay out. The device calls `port/runtime` (memory at two
addresses, page protection, threads' stacks, time) and `port/window` (each
presented frame, the window's messages). On 32-bit Windows the interface's
structures with 64-bit members are larger, so `graphics_vulkan.c` checks each
one's size for both hosts as it is compiled.

## A frame's way to the screen

1. **States and data.** State calls store numbers; nothing is drawn. Textures
   and vertex buffers are the game's own memory: it writes them whenever it
   likes and tells the device nothing, but asks first whether they are busy.
2. **A draw** comes as immediate vertices, from vertex streams with or without
   indices, or as words in the push buffer.
3. **The vertex stage** (`graphics_program.c`) runs the game's vertex program for each
   vertex, on the processor for both paths. The programs do the window transform too: out
   come a place in the window, the depth in 24-bit steps, colours and the like.
4. **Triangles** (`graphics_triangles.c`, `graphics_target_draw.c`). Strips, fans,
   quads, strips of quads, lines and points become triangles (any other kind is
   named once on the error output); those that need it are cut at the
   near plane, the depth range, the eye's plane or the guard lines; those that
   turn the wrong way or lie outside the draw's rectangle go.
5. **The path.** `port_target_draw_on` offers the draw to the backend when
   that is on. What the backend does not take goes to the software path, and
   the notes count why.
   - *Software:* the draw is copied into a queue and the game goes on; the
     drawing threads work through it, band by band of rows, and write the
     game's own memory.
   - *Vulkan:* the draw's corners are written into a buffer the shaders read,
     its shape finds or makes a pipeline, and the draw is recorded.
6. **The present**, the game's call that ends a frame. The backend gives its
   commands to the card and does not wait for them. The frame goes to the
   window and to the frame file where they are wanted, through the brightness
   curve the game last sent (the memory itself never goes through it). The back
   and the front buffer then change memory, as the game's own views of "the
   last frame" need. Last, the call waits until the frame's time, by the
   presentation interval the game asked for: the game counts on the present for
   its pace.

**The memory and the backend's images.** The game may read or write a target's
memory at any lock. The backend keeps one image for each target and notes which
of the two is newer: the image's pixels come to the memory before the game gets
to it, and the memory's go to the image before the backend works on it again.
Bringing an image back means a wait for the card, so what can be done on the card
is ("Targets that share memory").

**Waits.** The device must not touch memory that a queued software draw may
still write or read. Each such place waits first (`port_raster_wait`, or
`port_resource_wait` for one resource's memory): locks, busy tests, a last
release, callbacks, the frame file. The notes name each step's waits.

**The vertical blank** is a thread of the device's that calls the game's
callback at the display's rate (60 Hz, or 50 where the settings say so). The
game's clock comes from those counts. Two rules keep it sane:

- at most a quarter of a second of blanks is given while the game stands in
  one call of the device (`PORT_STOP_NANOSECONDS`): the game takes a frame's
  length from them, and a stop of ten seconds would turn the player's view by
  ten seconds of stick;
- a PC that slept does not make up for the night: a blank more than a quarter
  of a second late is forgotten with all those before it.

## What both paths do the same way

The two paths are compared pixel for pixel, so every rule below is one rule, and where
it is work a card would do in its own way (weighing, filtering, blending), the backend's
shaders do it step for step as the software path does.

**The vertex programs.** 136 instructions and 192 constants, as the game loads them.
Temporary 12 and the position output are one place. A scalar result goes to temporary 1
when the instruction has a vector operation too. Nothing times anything is nothing, an
infinity too. A fog factor that is no finite number becomes 1 for plus infinity and 0
else, because the two paths would draw it differently.

Of a power of two or a logarithm the programs mostly take the exponent alone, and that
is in the number's own bits: four corners at once, with no call of the C library. The
game's invisible figures have three of them at every corner, mostly the logarithm of 0
and two to that power. By the library they made a corner seven times as dear, as the
part nobody takes, minus infinity less itself, had the block run a second time
(`port_row_exponent`; the notes count the blocks run again).

**Coverage.** Corners are taken to 1/256 of a pixel; a pixel is drawn when its centre
lies inside, an edge's own by the top-left rule. The card is given each corner on that
same step.

**Cuts.** Each is made once, before either path draws, with the new corner always worked
from the same end of an edge, so that triangles that share an edge still meet along it:

- *the near plane*, for draws with the depth on w; a pixel is then tested a 1024th
  before the plane, since a pixel on the cut can come out a last step short of it;
- *the depth range*, for draws with the depth on z when the game asks for it (its light
  passes): without it casters behind the light are drawn through infinity and fill the
  shadow map;
- *the eye's plane* (`PORT_EYE_NEAR`), for draws with no depth test; a triangle with a
  corner that is no finite number is left out;
- *the guard lines*, 2,047 pixels out: a card cuts there in its own way, and the
  software path's steps cannot hold corners much further out.

**Weighing.** Colours, coordinates and fog go through 1/w where a triangle's corners
differ in w, and evenly on the screen where they do not. The level of detail is one
number a triangle and stage in the second case, one at each pixel in the first.

**Depth.** The word holds 24 bits of depth above 8 of stencil. The game's 3D draws test
w itself (it scales its projection so that w is in depth steps); its light passes test
z. Either way the depth comes from one plane a triangle, worked in the same order by
both paths, with the depth bias in it; the depth offset is in the plane on z and moves
each pixel's w on w (marks on surfaces).

**Textures.** The formats of the game's own table, swizzled and in rows, palettes and
compressed blocks, cube maps, volumes, the depth buffer and the shadow maps read as
textures, and pairs of signed bytes for the water. The colour sign holds for every
format but a depth: each part it names is its byte as a signed number, twice the value
over 255, also a part the format does not hold (which is 255, so -1 over 127.5;
`port_sampler_signs`), as public tests on the console's hardware read it. The game sets
it for the water's ripples, a pair, and for the compressed texture in their place while
a level is new and its picture still black. A texture coordinate that is no number is a
place far off the texture (the vertex program of the objects' shadows can give such
numbers, `object_shadow_render`). A texture of the wrong kind for a stage's mode is
still read: a cube map where a flat texture is asked for gives its first face, a flat
one on a cube stage is every face, a volume gives its first slice.

**Several reads along a slant.** A floor seen at a low angle shrinks much more along one
way of the screen than along the other, and one read, from the level that suits the
greater shrink, blurs it. For flat textures with its smoothest filter the game allows up
to four reads a pixel: as many as the longer change of the place is times the shorter
one, rounded up, laid evenly along the longer, each from the level that suits the
shorter, and the pixel gets their mean. Both paths take the same number
(`port_sampler_spread`).

**The pixel programs** are the game's register combiner words: up to eight stages and a
final one. Constants come from the program's own record or from render states set after
it, and the later wins; the game uses both ways.

**Points and lines** become two triangles each, never culled. **The two sides of a
triangle** may have colours of their own, as the game's plants do.

### The stipple pattern: which bit goes with which pixel

The game fades an object in or out through a pattern of 32 words, not with a
blend. For a pixel at a column and a row of the target, counted from the
target's first pixel in memory whatever the viewport is:

    drawn = (pattern[row & 31] << (column & 31)) & 0x80000000

A hole is left out before the alpha, stencil and depth tests, so it changes no
stencil and counts in no visibility test. The pattern is the one set when the
draw is made.

The game's code says that words are rows and a 1 is drawn (`stipple_patterns_build`,
`opacity_mask_for_value`), not which end is column 0: open drivers for related chips
put the leftmost column at the highest bit.

### The visibility tests

The game asks how many pixels of a small draw pass their tests, for the brightness
of its lens flares and for whether its water is drawn at all, and reads the answer
two frames later. The software path counts as it draws; the backend puts a query
round the draw, and a read waits for the commands that hold it alone.

### What the game writes into the push buffer itself

Five of the game's functions write words directly, so the device never sees a
call for them. `port_push_run` reads them in order with the calls around them.
A block is a header (bits 2 to 12 the method, 18 to 28 the number of words, 30
that all go to the same method) and its words:

| Writer | Method | What it does |
| --- | --- | --- |
| `immediate_primitive_end`, `immediate_draw_line_strip` | 0x17fc with 0; 0x1964 | ends a debug line list; a colour before an outline's points |
| `visibility_slots_draw` | 0x17c8, 0x17cc | clears the pixel count and turns it on |
| `push_buffer_draw_vertices` | 0x17fc, 0x1818 | a primitive with its vertices inline |
| `effect_sprite_draw_quad` | 0x1a00, 0x1880, 0x1940, 0x17fc, 0x1818 | a sprite: constant inputs, then four corners |

## The software path

A draw goes into a queue with its own copy of the state it reads
(`HALO2_PORT_RASTER_QUEUE`). The target's rows are cut into fixed bands; each
band takes the draws that touch it in the order they came, and whichever
drawing thread is free takes a band with work. A row is in the same band for
every draw, so each pixel sees the same draws in the same order as with one
thread, and the picture is the same for any number of threads. A draw waits for
an earlier one only where it reads what that one writes.

Clears, the copies of swizzled targets, a visibility test's draw, the window's
copy and the frame file's copy go through the same queue, so none of them has
to stop the game.

The pixel stage is compiled for each draw's program: machine code that takes
eight or four pixels at once where the processor can. Each faster form has a
setting that turns it off, and most a `check` that compares it with the plain
one bit for bit ("Settings"): they exist to find a fault.

## The Vulkan backend

`graphics_vulkan.c`, on with `HALO2_PORT_GRAPHICS=vulkan`. The loader is opened
by name when the first device is created; if it, a card or a later call is not
to be had, the standard error says so and why, and the software path draws.

**Which card.** The one whose name contains `HALO2_PORT_VULKAN_DEVICE`; else a
card of its own before one in the processor, and the next one where the first
cannot be opened. A driver that draws on the processor itself (`llvmpipe`) is
taken last. The source calls that case "where the processor draws", and several
rules differ there, because such a driver takes its memory and its time from
the game's own: a 32-bit program has 4 GB of addresses for both.

**Layers** are libraries that other programs have the loader put between the game and
the card's driver, such as an overlay. The log names them before the first call one
could fail in. The port presents nothing through Vulkan (`port/window` shows the
frames), so a player who has trouble with a layer loses nothing by turning it off.

**What it asks of the card.** Vulkan 1.0 is enough, and of that nothing is taken
for granted that the specification's tables do not promise. A call past them is
asked for by name and may be missing. What the backend uses beyond them it asks
for, and has a second way (a subgroup's first lane is used on `llvmpipe` alone):

| Used | Promised | A card without it |
| --- | --- | --- |
| 92 parts from the vertex shader to the pixel shader | 64 | passes 28 and the triangle's number; the pixel shader reads the rest from the corners' buffer. The same pixels |
| the colour and the depth read in the order pixels are drawn | no (an extension with two names, one of ARM's; it needs Vulkan 1.1) | blends by its own unit: a blended byte may be a step off, and more under many layers of smoke |
| an exact count in queries | no | the visibility tests' draws are the software path's: the game reads how many pixels passed |
| 24-bit depth with a stencil | that, or floats with a stencil | takes the other. The same depths |
| the depth buffer read in a shader | no | no early test in the shaders: slower |
| compute shaders on the drawing queue | by one family of queues at least | another family is taken where one has both; else depth words go through the memory |
| an image of a format, for its uses and in its size | the driver is asked for each | leaves the texture to the software path; without a format to draw on, the next card |
| memory the processor reads quickly, for what comes back | no | reads slowly; where that memory is not coherent, it is told by hand what was written and before what is read |
| places in 256 steps of a pixel | 16 steps | an edge may take or leave a pixel that it only touches |

**Phones** have older drivers (Vulkan 1.0 to 1.3) with limits nearer the least:
most rows above are for them. They draw a tile at a time in a small memory of
its own, so a pass that ends costs a store of the whole target and a load when
it begins again: only a copy or a change of target ends one, 15 to 25 times a
frame in a level. Memory that lies in the tiles alone, or is protected, is never
taken, as every image here outlives its pass. The tests' stand-in for the loader
plays three phones among its made-up cards ([host/README.md](host/README.md)).

### The backend's parts

`graphics_vulkan.c` finds the loader and chooses the card; the files in `vulkan/`
are its body, one subject each, included at its end in an order in which each
uses what stands before it. Together they are one unit for the compiler: what
one file says of a name (`static`) holds for all, and a call from a draw into
another subject costs nothing.

| Subject | Files in `vulkan/` |
| --- | --- |
| the open card | `state.h` (what all share), `device.h` (features, queues, passes), `memory.h`, `lost_card.h` |
| commands | `commands.h` (the buffer being recorded, waits), `submissions.h`, `corner_pieces.h`, `queries.h` |
| targets | `target_images.h`, `clears.h`, `channel_clear.h`, `reads.h`, `window_frames.h`, `check.h` |
| targets over one memory | `carried_ranges.h`, `shared_memory.h`, `memory_access.h`, `handed_on.h` |
| textures | `texture_memory.h`, `texel_formats.h`, `compared_pages.h`, `textures.h`; from targets: `card_words.h`, `target_copies.h`, `pixel_order.h`, `target_textures.h` |
| shaders and pipelines | `flat_shaders.h`, `shaders.h`, `make_pipeline.h`, `driver_code.h`, `pipelines.h` |
| made ahead | `shapes_ahead.h`, `level_shapes.h` |
| a draw | `draw_rings.h`, `draw_states.h`, `draw_sets.h`, `corners.h`, `corners_wide.h`, `like_draws.h`, `pixel_draw.h`; in the lighter way `light_reads.h`, `light_corners.h` |
| for the notes and tests | `counts.h` |

### Shaders and pipelines

A **shape** is everything that settles a draw's shader and pipeline: the
texture modes and kinds, the combiner words, the alpha test, the blend, the
depth and stencil tests, the write mask. `graphics_shader_*.c` write the SPIR-V
for a shape; one shader and one pipeline serve every draw of it. What differs
from draw to draw (constants, fog colour, texture sizes, clip planes) lies in
a uniform slot of 1,024 bytes.

- **The shader does the software path's arithmetic**: it weighs the pixel from
  the triangle's corners, fetches texels whole and filters them, runs the
  combiners, and blends with the pixel under it. A card's own units round in
  their own ways, and a texel or a blended byte a step off can turn an alpha
  test, and with it a depth. Every sum and product is marked to be done as it
  is written, or the driver's compiler puts two together and changes a last bit.
- **A depth word is the same number on every card.** The game draws a surface
  with its depth and lights it again where the depth is *equal*, with another
  pixel program. A card may round a division up to two and a half last steps
  off, and the light would miss in stripes. So a floating-point depth buffer
  holds the word times 2 to the power -24, which is exact; a 24-bit one is given
  the nearest float to the word over the largest, by two products and a sum
  (`PORT_DEPTH_STEP`); a depth on w needs one exact quotient.
- **Nothing hangs on how a card divides**, as a place on the line between two
  texels is a last step away from the other one. Both paths multiply with one
  over the divisor, worked out once for all that share it: w for the depth and
  every stage's level, the sum of the weighing, each stage's q. `port_inverse` puts
  the card's own quotient right in whole numbers, which every card has, and
  `port_root` a square root; `llvmpipe` takes both from the processor and is
  spared that. A whole number over a constant is two products and a sum
  (`port_over_constant`), one over a triangle's plane comes with the triangle, and
  the logarithm of a level is a polynomial.
- **No remainder of a number below 0.** A wrap or a mirror takes the remainder of a
  place by the size, and texels lie on both sides of 0 (the noise of the characters'
  shields does). Vulkan leaves a signed remainder's answer open there, and a phone's
  driver need not give a PC's. Where the sides are powers of two the place's low bits
  are kept; for others the number divided is never below 0 (`port_shader_remainder`).
- **The card needs no vertex inputs.** A triangle is 160 floats in the corners'
  buffer: three corners of 32, then 64 of its own numbers. The vertex shader
  finds its corner by the vertex's number; the pixel shader reads them again.
- **An early depth test in the shader.** A shader that works out its own depth
  would run whole before the card's test, so it reads the stored depth first and
  ends for a pixel that fails within two steps of it. The card's test follows.
- **A shader must be right:** `llvmpipe` ends the program at a malformed one.
- **Reads along a slant are branches, not a loop.** With two such loops in one valid
  shader `llvmpipe` now and then gives blocks of eight pixels a wrong place. Written
  out, one read inside the other, every pixel is right, for twice the compiling.
- **Texture reads: open and settled shapes.** How a stage's levels are read
  hangs on the bitmap's state: the game draws with a small copy, one level alone,
  until it has read the whole. A *settled* shape has it written into the shader,
  which is cheaper to draw with; an *open* one takes it from the uniforms and
  serves every state. A card gets both, the open one standing in until the
  settled one is there; where the processor draws the open ones alone are made,
  as each costs megabytes of addresses (`HALO2_PORT_VULKAN_OPEN_SHAPES`).

### The lighter way

The software path's arithmetic costs a card some 1,300 instructions a pixel, nearly half
for the filter worked out by hand and a quarter for weighing the corners, and a level's
picture covers the screen 8 to 30 times over: 390 ms a frame on a phone's small chip.
With `HALO2_PORT_VULKAN_LIGHT` the card's own units do all but the game's colour program
(`graphics_shader_light.c`): some 100 instructions, and a driver makes the shader in a
seventh of the time. A channel lies a quarter of a step of 255 beside the exact one in
the mean of 28 frames; only single pixels at edges are further off.

A shader that writes its depth, as the exact way's does on w, hides it from the card until
its end. One over the word goes evenly across the screen, so here the depth buffer holds
that, from the first draw that tests on w to the next clear, and the card tests first.

Unset, a card takes this way that says three things of itself: it has memory in its tiles
alone, as a phone's chip has; its shaders have no 64-bit integers; and they work on fewer
than 64 pixels at once.

### Passes, commands and waits

- A pass stays open from draw to draw while the target stays the same, as each
  costs a load and a store of the whole target. What cannot be done inside one
  keeps out of its way. **A clear** waits, and the next pass on its image starts
  with it in place of the load; whatever else is done with the image gives it
  first. **A visibility test's queries** are reset 64 ahead as a command buffer
  begins. **A texture that comes in the middle of a frame** is filled in a
  second command buffer that runs before the frame's, unless a draw recorded
  already reads it.
- Draws next to each other with the same state become one command.
- A draw that writes no colour goes into a pass of the depth buffer alone; the
  game's shadow casters do, with a colour target over the same memory.
- State the command buffer already holds is not recorded again. It is forgotten
  when a pipeline is given back, as a new one may get the same handle.
- There are two command buffers, each with its second. The present gives one and
  goes on in the other; it is waited for only before it is recorded into again.
- **A resource goes only when the last commands that use it are finished.**
  Each submission has a number (64 bits, so it does not come round), each
  texture, pipeline and query keeps the last that used it, and only that one is
  waited for.
- **Every wait has an end** ("A card that is lost"), and goes through a fence
  in pieces of a tenth of a second.
- Corners (32 MB), uniform slots (4,096) and texels on their way to an image
  (32 MB) are rings, on a card one of each for either command buffer. One that
  is full before the frame ends gives the buffer and goes on in the other's,
  once the frame before is drawn. A frame with more corners than a ring holds
  is cut into even pieces, judged by the frame before. Where the processor
  draws there is one for both, and everything given is waited for.

### Textures

A texture's image is made from the game's memory through the same texel reader
the software path has, so a texel's value is the same.

- **When it is made again.** The game writes textures without saying so. Each
  image keeps a copy of the bytes it came from, and a draw compares the memory
  with it. That is needed only after the game had a chance to write: a lock, an
  unlock, a busy test, a callback, or the device's own writes move the
  *memory's epoch* on, and a texture is compared once in an epoch. A busy test
  of one resource marks that resource's memory alone. A present does not move
  the epoch, as the game writes no texture without one of the others.
- **Images of bytes, and of fours.** Where each channel is a whole number over
  its divisor (255, 63, 31, 15; checked as the image is filled) an image on a
  card has four bytes a texel, and the divisors come with the draw, so the
  bitmap's format makes no other shape. Where the processor draws, a fetch costs
  the same whatever it brings and a filtered read needs four: there a texel
  holds its own bytes and its three neighbours'. Other textures, volumes and
  depth textures have four floats a texel.
- **Render targets are read from their own images**, without a copy, where the
  texture is the target's whole surface, also under a colour sign. A draw that
  reads the target it draws into reads a copy made on the card.
- **A picture with levels of its own.** The light that water throws on a wall is a
  small moving picture, drawn anew for each such light of each view, once for each of
  its three levels; some materials have one too. Each level is a target with an image
  of its own, and the texture is made of them on the card, again when one has changed.
  Nothing of it comes back to the memory: that would be a wait for the card a level,
  21 in one picture of three views, and every texture compared again after each.
- **How many.** 1,024 images and 768 MB; past that the one unread for longest goes.
  Where the processor draws, past 384 MB those go that no draw has read for ten
  seconds, never what a view reads in every frame.
- An image larger or with more layers than the card takes is left to the
  software path.

### Targets that share memory

The game draws on targets of several shapes over one block of memory, some of them
in every frame. The backend keeps an image for each shape. When another shape
comes over the memory, the pixels of the one before are carried to it on the card,
through a buffer that stands for the console's memory byte for byte; they come to
the real memory only when the game or the software path is about to touch it.

- A swizzled target's image holds its level in rows. Its pixels change order
  on their way to and from the memory, and by a small compute shader where
  another target comes over them (the sky as water mirrors it lies over the
  shadow map's).
- The depth buffer read as a colour texture, and a shadow map read through the
  shadow compare, are made on the card by another and kept while the depth
  image does not change.
- A clear of some channels alone is drawn, since a card's clear writes all.
- **Memory the game hands on.** The game lends its texture cache's memory to
  render surfaces and takes it back, with a call of its page protection each
  time, which the runtime passes on (`port_host_physical_protect_call`): the
  backend then drops every image over that memory *without* writing it back, or
  an old picture lands on the next level's data and the game stops.

### Memory on the card

The corners are written once by the processor and read at every pixel the
card's cache has lost, so they go into the card's own memory where the
processor can write to it, else into the PC's (`HALO2_PORT_VULKAN_CARD_WRITES`).
The textures' images lie in blocks of 32 MB (`HALO2_PORT_VULKAN_TEXTURE_BLOCKS`):
a driver takes its time over each piece it is asked for, and a view that turns
may bring ninety new textures at once.

Where the processor draws, the driver looks for a piece's addresses only when it is first
mapped, and with none left gives the system's word for failure as one. So each piece is
mapped at once, and one without addresses counts as a shortage. Making an image's view
waits for the driver's one lock: `port_vk_create_view` waits first, answering the window.

## The shapes: shaders made before they are needed

Making a pipeline takes tens of milliseconds and more, and the draw that needs
it stands still for it; most of a player's longest stops are this. So they are
made ahead, on threads of their own, from three sources:

1. **the file** (`graphics_shapes.c`, `HALO2_PORT_SHAPES`): the shapes earlier
   runs drew with, up to 512. As many as fit are made at the start; the rest
   when a level comes that may draw with them. It holds the backend's own
   numbers, nothing of the game's data, and survives being cut off or damaged;
2. **the game's own passes** (`graphics_own.c`): the menus' and films' pictures,
   the glow, the fog, the sprites, the motion sensor, the marks shots leave, the weather.
   They are the game's code, so all 137 are known before anything is loaded; 38
   of them meet nearly every run (`HALO2_PORT_OWN_SHAPES`). They are made before
   the file's, and their places are kept free of it;
3. **a level's materials** (`graphics_level.c`, `HALO2_PORT_LEVEL_SHAPES`): when
   the game has loaded a level, everything its materials draw with is in its
   memory, and so are the trails that shots and sparks leave. At the level's
   first clear, behind the loading screen, the file walks them, sets the device's
   states as the game would for each pass (with the stipple too, as an object
   fades), asks the backend for the shape's key and puts the states back. Nothing
   of the data is kept. Every address is looked at before it is read, so a
   damaged table ends the walk and not the game. The game waits up to four
   seconds while a thread for each processor but one makes them, eight at most;
   what is not done then goes on beside it, on fewer threads.

**Which first.** What the file knows of the level and what this run drew in it
before, then the passes drawn in another level, then the likeliest
(`port_level_chance`), and last the open forms of what the file has settled,
which would take a second place each from shapes never drawn yet.

**How many.** On a card all of a level's, while the program has 512 MB of
addresses to spare, which the driver's data take too. Where the processor draws
the 120 likeliest, as each pipeline takes 2.5 MB of them and more, and beside
them what was drawn before. The menus always draw the same few pictures: once
they were there for 20 seconds they get what they drew and 30 more.

**Given back.** With more than the room full the pipelines longest unused go,
but none used in the last 20 seconds; where the processor draws, after ten
minutes in any case, except what was made for the level that is played. Never
one a command still uses, or one a draw has asked for and not yet had. All that
a level may draw with counts as used when it comes; of those the ones never
drawn go first, the least likely before the rest. When a level goes, what was
made ahead for it is handed to the next one's list.

**A refused pipeline** is asked for again after 30 seconds, four times at most,
and at each level's coming. Until then its draws take the open shape's, which
draws the same, and only without that go to the software path.

### The driver's finished code, kept from start to start

A shape made ahead still has to be compiled by the driver, and the first time
on a computer that is most of the work. `graphics_code.c` keeps what the driver
made of them, in the port's own folder where that is there already.
`HALO2_PORT_DRIVER_CODE=0` turns all of it off. A driver uses one of two places:

- **`driver-code.bin`**: the bytes of the interface's cache object, which every
  pipeline is made with. They are written on a thread of their own, 20 seconds
  after a pipeline was made and when the device goes. The file holds 32 MB at
  most; an object that has outgrown it is begun anew at the next start.
- **`driver-code/`**: the drivers of the Mesa project (on Linux nearly every one
  but Nvidia's, and `llvmpipe`) give that object nothing and keep their code in a
  folder, by default one for all programs together, where other programs' code
  pushes the game's out. The device names them a folder of the game's own, of
  256 MB at most, and only when the player has set nothing about that store. Not
  on Windows, where no such driver is met.

A driver handed bytes that are not its own may end the program. So the file's
go only to the card, the driver and the driver's version that made them, whole
and unchanged by a hash over all of them; a file that fails any of this is
deleted. A new one is written beside the old one and then takes its name.

## A slow frame in the log

A frame longer than 60 ms, and half as long again as those before it, gets a line
in the log with its causes in words, the longest first, which a player who sees the
game stutter can send (`HALO2_PORT_SLOW_FRAMES`):

    graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that nothing had drawn with before; 40 ms 30 textures were made ready for the card (12.4 MB); ...

The words tell work from waiting:

| Words | What it was |
| --- | --- |
| the game worked and drew | the processor time of the game's thread: its own code, vertices, triangles. A loop that waits is not in it |
| the game waited for (its checkpoint, a level's data, a map's copy on its way to the disk, a save, a file) | a loop of the game that asks for the end of some file work, named by the file the file thread had in hand. "Memory or another thread": it had none |
| the game held 2 pictures back | after a return to a checkpoint, a cut or a new part of a level the game makes three pictures and shows the last, once its textures and shapes are read. The console does the same: 100 ms on any processor |
| waited for the display | the frame did little else: the one before it was late, or the PC was |
| the game's thread stood still | it had no processor, or it read a file itself |

After 24 lines one comes every four seconds at most; a last one sums them up.

**A rate that stays low** is another matter: a picture that takes 45 ms again and again is
no slow one beside those before it. When fewer than 28 pictures a second came for two
seconds (at 50 Hz fewer than 23), the parts of the next 30 are timed, and if those were
slow too a line has their mean, again every 900 pictures while it lasts:

    graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; ...). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought back from the card 21, textures compared 168 (10752 KB)

A wait that comes many times in a picture, or a picture brought back in every one, is a
fault of the port's. Until the rate falls this costs an addition a frame.

## A card that is lost, hangs or is short of memory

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

## One frame in N drawn

A long run nobody watches can leave most of its frames undrawn
(`HALO2_PORT_DRAW_FRAMES`). The game runs at its own pace; the device passes over
a left-out frame's draws and clears before any vertex is run. What still happens:

- draws into swizzled targets, and into targets no recent drawn frame drew into,
  as their pixels may be read later. A target asked for in frame after frame is
  one the game draws anew before it reads it, so only the first of a row makes it;
- the vertices of a program that writes constants, which later draws may read;
- the window's messages.

An even N becomes N + 1, since the game tells its two buffers apart by its frame
count's parity. A visibility test in a frame left out is answered with the last
count known for its slot, and the water's with one pixel where that is 0, because
that answer decides whether the water is drawn at all.

## Choices the game's code does not settle

- A quad is two triangles over its first corner's diagonal.
- A line is a rectangle, its ends square to it, as wide as the width times
  (long + short / 2) / length, for its extents along its longer and shorter axis:
  the rule public pictures of the console's lines follow (`port_line_triangles`)
  but for one or two pixels in a thousand. A width finer than an eighth
  of a pixel is kept as it is. A point is a square, 63.875 pixels at most, with
  the pixels whose centres lie on its edges when it is larger than a pixel (one
  of a pixel: on the top and left ones), as the console's are.
- A colour byte exactly half-way between two goes to the lower.
- The depth clip control's lowest bit cuts at the depth range; its value 0x10
  holds a depth at the range's ends.
- The depth offset is the offset plus the slope times the depth's largest
  change across a pixel, in steps of the depth word; on w the offset alone.
- The pass that draws a light's depth map sets the multisample mode to 2
  (`shadow_map_states_begin`), but the map's size, its viewport and the numbers it is
  read with are those of 512 by 512 texels, so it gets one sample a texel.
  Whether the console took the offset's slope across one or more is not known.
- The flicker filter and the soft display filter the game sets are taken for the
  television signal's, not the picture's: they are kept and not drawn.
- Frame buffers of an old size live until the device goes or a buffer of that
  size is made again, as the game keeps views of them.
- Nothing is ever busy for the game, fences are a growing number, and a
  callback runs at once.
- A visibility test's index above the table's 2,048 is refused.
- A shadow map's compare gives 1, lit, where nothing stands before the place.
- The vector a dot-product mode reads from an earlier stage's texel is taken as
  the same at the pixel's neighbours when the texture's size is chosen
  (`graphics_lod.h`).
- Texture mode 6 pushes the coordinates by the pair of bytes of the stage before
  it through the stage's two by two matrix, a signed byte over 128 as public tests
  on the console's hardware read it. That the water uses it is taken from the shape
  of the matrix, not proved. Here the byte is signed only under the colour sign,
  which the game sets on every such pair; on the console always.

## Settings

All are environment variables, read once.

### For a player

None of them is needed: the port's start files choose the graphics card.

| Setting | Values, and what they do |
| --- | --- |
| `HALO2_PORT_GRAPHICS` | `vulkan`: the graphics card draws; unset: the processor |
| `HALO2_PORT_VULKAN_DEVICE` | a part of the card's name, where there are several |
| `HALO2_PORT_RASTER_HALF` | `1`: the software path works out every second row of the scene and gives it to the row below too; `2`: every second column too; the menus, text and display keep every pixel |
| `HALO2_PORT_RASTER_THREADS` | the software path's drawing threads, up to 32 (unset: by the processors) |
| `HALO2_PORT_SLOW_FRAMES` | the milliseconds from which a frame gets its line in the log (unset 60); `0`: none does, nor does a rate that stays low |

### The backend's room and its shaders

Unset, these suit the computer the game runs on.

| Setting | Values, and what they do |
| --- | --- |
| **Shaders made ahead** | |
| `HALO2_PORT_SHAPES` | the file of shapes; `0` none; unset: `shapes.bin` in the port's own folder, where that folder is there |
| `HALO2_PORT_OWN_SHAPES` | the game's own passes: `0` none, `1` the usual 38, `2` all 137 (unset: `2` on a card, else `1`) |
| `HALO2_PORT_LEVEL_SHAPES`, `HALO2_PORT_LEVEL_SHAPES_MOST` | the seconds a level may wait for its shapes (unset 4; `0`: none are made for it; the game's own passes have the next setting); how many of them are made (unset: all on a card, 120 where the processor draws) |
| `HALO2_PORT_SHAPES_OPEN_FIRST` | `1` (unset, on a card): of a level's passes the file has in settled forms, the open form is made first and those after all the rest, not waited for |
| `HALO2_PORT_SHAPES_WHY` | `1`: a line for each pipeline a draw made itself: its time, whether its shape was listed, else how it differs from the nearest listed |
| `HALO2_PORT_VULKAN_OPEN_SHAPES` | `1`: one pipeline for a material whatever its bitmaps' states; `0`: a settled one for each too (unset: `1` where the processor draws) |
| `HALO2_PORT_DRIVER_CODE` | `0`: the driver's finished code is not kept in the port's folder, neither the file nor the folder; one that is there is neither read nor deleted. On a Mac the file is kept only with `1`: MoltenVK's holds Metal source alone, and its one lock keeps the threads that make shapes from working side by side |
| `HALO2_PORT_MAC_WARM` | on a Mac with `HALO2_PORT_DRIVER_CODE=1`, `0`: shapes made ahead are compiled once, under the driver's one lock, not first beside it |
| **Shading** | |
| `HALO2_PORT_VULKAN_LIGHT` | `1`: [the lighter way](#the-lighter-way), pixels a step or two apart; `0`: the exact one (unset: the lighter one on a phone's small chip) |
| **Room and waits** | |
| `HALO2_PORT_VULKAN_PIPELINES` | the pipelines kept before unused ones go (unset 2,048; 240 where the processor draws), after a comma the seconds unused (20); `0`: all are kept |
| `HALO2_PORT_VULKAN_TEXTURE_ROOM` | the textures kept, 8 to 1,024 (unset 1,024), after a comma their megabytes (768) |
| `HALO2_PORT_VULKAN_TEXTURE_UNREAD` | `0`: a texture let go waits for the frame the card is at, also when its last draw is long finished |
| `HALO2_PORT_VULKAN_TEXTURE_BLOCKS` | the megabytes of a block of textures, 1 to 64 (unset 32; `0`, where the processor draws, a piece for each) |
| `HALO2_PORT_VULKAN_ADDRESSES` | the megabytes of the program's 4 GB of addresses that shaders made ahead leave free on a card (unset 512); `0`: not looked at |
| `HALO2_PORT_VULKAN_CARD_WRITES` | `0`: the corners in the PC's memory |
| `HALO2_PORT_BUSY_PAGES` | `0`: a busy test looks through every texture |
| `HALO2_PORT_VULKAN_WAIT`, `HALO2_PORT_VULKAN_AGAIN` | the seconds a wait for the card may take (unset 20; 120 where the processor draws; `0`: no end); the second, `0`: a lost card is not opened again |

### Long runs and measuring

| Setting | Values, and what they do |
| --- | --- |
| `HALO2_PORT_DRAW_FRAMES` | `N`: one frame in N drawn; `10s`: one every so many seconds |
| `HALO2_PORT_VISIBILITY_WAIT` | `0`: no read of a visibility test waits for the card; `1`: each does, also with frames left out |
| `HALO2_PORT_FRAME_FILE` | a picture file (32-bit bitmap) of presented frames, with notes beside it under the same name and `.txt` |
| `HALO2_PORT_FRAME_NUMBER`, `HALO2_PORT_FRAME_FILE_SECONDS` | that frame alone, counted from 1; the time between two files (unset 1; `0`: every frame the writer is free for) |
| `HALO2_PORT_FRAME_FILE_THREAD`, `HALO2_PORT_FRAME_NOTES` | `0`: written on the presenting thread, so every frame is there; `1`: the notes alone, no picture |
| `HALO2_PORT_WINDOW_FRAME_FILE` | the frame the window was handed, as a picture (with `HALO2_PORT_FRAME_NUMBER`) |
| `HALO2_PORT_GRAPHICS_TIMES` | a file with a row for each frame: its time by parts, waits, draws, passes, copies, the presenting thread's own processor time |
| `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD`, `HALO2_PORT_RASTER_CENSUS` | a file each: a line for each visibility test ended and read; a table of the words the game writes into the push buffer itself; the software path's draws by shape, their pixels and time |
| `HALO2_PORT_PASSED_OVER`, `HALO2_PORT_PASSED_OVER_EVERY` | a file, or `1` for the standard error: what the game set and the device did not carry out, with the draws made under it (`graphics_passed.c`); written at the end and every so many draws (unset a million, `0`: at the end alone) |

### Finding a fault

The first draws by both paths and compares them. Every other one turns a faster
form off, or has it checked against the plain one, and gives the same picture
whichever way it is set, where the table does not say otherwise. "On" means unset
or `1`; `0` turns it off; `check`, where given, runs both ways, compares and tells
a difference on the standard error.

| Setting | Values, and what they do |
| --- | --- |
| `HALO2_PORT_GRAPHICS_CHECK` | `1`, with Vulkan: both paths draw everything, and every presented frame, depth buffer and swizzled target is compared |
| **Vertices and draws, both paths** | |
| `HALO2_PORT_VERTEX_PLAN` | each instruction decoded once; `0`: the plain interpreter; `check` |
| `HALO2_PORT_VERTEX_CODE`, `HALO2_PORT_VERTEX_INDEXED` | a program as machine code (`check`); constants read by the address register inside that code |
| `HALO2_PORT_VERTEX_FOUR`, `HALO2_PORT_VERTEX_BLOCK` | vertices run in blocks; a block's vertices, a multiple of 4 up to 16 |
| `HALO2_PORT_VERTEX_REUSE`, `HALO2_PORT_VERTEX_NAMED` | an index's vertex runs once per draw. Vulkan keeps one copy. Set the second to `0` to compare with a copy at every index |
| `HALO2_PORT_VERTEX_HELD` | vertices given one at a time run a block at a time |
| `HALO2_PORT_STREAM_PLAN`, `HALO2_PORT_STREAM_ROWS` | the streams' layout worked out once a draw; read four vertices at a time; `check` for both |
| `HALO2_PORT_OUTSIDE`, `HALO2_PORT_PLACES` | triangles outside the draw's rectangle left out; uncut draws handed on as vertices and places (`check`) |
| `HALO2_PORT_RESOURCE_WAITS` | a lock waits for the queued draws on its own memory alone; `check` |
| **The software path** | |
| `HALO2_PORT_RASTER_QUEUE`, `HALO2_PORT_RASTER_PIPE` | draws queued behind the game (`notes`: with counts), and that queue drawn band by band; `check` for both |
| `HALO2_PORT_RASTER_AHEAD`, `HALO2_PORT_RASTER_CLEAR`, `HALO2_PORT_RASTER_JOIN` | parts of the queue: draws set up by free threads; clears and copies in it; small draws alike joined |
| `HALO2_PORT_RASTER_VISIBILITY`, `HALO2_PORT_RASTER_KEEP` | a visibility test's draw in the queue; only the state a draw reads copied; `check` for both |
| `HALO2_PORT_RASTER_PASSES` | a pass that reads the draw before it goes to the bands at once |
| `HALO2_PORT_RASTER_FOLLOW` | threads beyond 16 work only while the processors are free; `shake`: a test |
| `HALO2_PORT_RASTER_FLIGHT`, `HALO2_PORT_RASTER_PIPE_TAKE`, `HALO2_PORT_RASTER_PIPE_SPIN` | numbers to measure with: draws in flight, draws taken at a time, looks before a thread sleeps |
| `HALO2_PORT_RASTER_DELAY` | microseconds every band is held back, so that a missing wait shows |
| `HALO2_PORT_RASTER_SETUP`, `HALO2_PORT_RASTER_BAND`, `HALO2_PORT_RASTER_CULL`, `HALO2_PORT_RASTER_LATE`, `HALO2_PORT_RASTER_STILL`, `HALO2_PORT_RASTER_COARSE`, `HALO2_PORT_RASTER_COUNTS` | the faster setup, band walk and early cull (`check` for each); a triangle set up at its first pixel seen; one of a single colour worked out once; hidden blocks of eight by eight pixels left out where nobody reads the counts of hidden pixels (`1`: always; `check`); two of the notes' counts, made only with a frame file (`1`: always) |
| `HALO2_PORT_RASTER_NAMED` | triangles made from their different corners, where the device hands such over; `0`: every corner written out |
| `HALO2_PORT_SWIZZLED_QUEUE`, `HALO2_PORT_FRAME_FILE_QUEUE` | a swizzled target's copies in the queue (`open`: a test), and the frame file's copy; `check` for both |
| `HALO2_PORT_PIXEL_PLAN`, `HALO2_PORT_PIXEL_CODE`, `HALO2_PORT_PIXEL_KEPT`, `HALO2_PORT_PIXEL_LEVELS` | a draw's program compiled; its combiners as machine code; texture levels kept worked out; a texture's levels found once; `check` for each |
| `HALO2_PORT_PIXEL_WIDE` | pixels side by side; `4`: four on any processor; `check` |
| `HALO2_PORT_PIXEL_SPREAD` | `0`: one read a pixel also where the game's filter allows several along a slant (another picture, the same on both paths) |
| `HALO2_PORT_PIXEL_SPAN`, `HALO2_PORT_PIXEL_DECODE`, `HALO2_PORT_PIXEL_ALIKE`, `HALO2_PORT_PIXEL_EVEN`, `HALO2_PORT_PIXEL_SPREAD_TOGETHER`, `HALO2_PORT_PIXEL_KILL`, `HALO2_PORT_PIXEL_DARK` | single faster forms of the pixel stage (`port/speed/README.md`) |
| **The Vulkan backend** | |
| `HALO2_PORT_VULKAN_HOST_BLEND` | set to anything: the card blends in its own way, as one that does not read the target in the order pixels are drawn (pixels a step apart) |
| `HALO2_PORT_VULKAN_DEPTH_READ` | the early depth test in the shaders |
| `HALO2_PORT_VULKAN_DEPTH_FLOAT` | `1`: the floating-point depth buffer also where the card has the 24-bit one (unset: only where it has not) |
| `HALO2_PORT_VULKAN_DIVISION` | a test: `card`: the exact quotients a card gets, also where the driver needs none; `reciprocal`: and the shaders divide as a card without a divider does, by a reciprocal that is a step off at times, as a square root is; `reciprocal-some`: only those with an alpha test |
| `HALO2_PORT_VULKAN_FIXED_STATE`, `HALO2_PORT_VULKAN_TEXTURE_FOURS` | settled shapes; images of fours (which need them) |
| `HALO2_PORT_VULKAN_TEXTURE_BYTES` | `1`: images of bytes; `0`: of fours (unset: `1` on a card) |
| `HALO2_PORT_VULKAN_FIRST_LANE` | a triangle's numbers from the first lane (`llvmpipe` alone) |
| `HALO2_PORT_VULKAN_RING_PARTS`, `HALO2_PORT_VULKAN_RING_ROOM` | `1`: a part of each ring for each command buffer, `0`: one for both (unset: `1` on a card); its bytes |
| `HALO2_PORT_SHAPES_WAIT` | `1`: the first draw waits for the whole file of shapes |

## Building and testing

    python3 port/graphics/test.py                    # build and run everything
    python3 port/graphics/test.py --require-vulkan   # fail where there is no Vulkan device
    python3 port/graphics/test.py --compat DIR       # with another compiler layer

Run it from the root of the tree; it needs Python 3, clang and, for the backend, any
Vulkan driver (`llvmpipe` is taken unless `HALO2_PORT_VULKAN_DEVICE` names another).
It takes six to twelve minutes on a busy computer and exits 0 when everything passed.
`build/port/graphics/summary.txt` has the lines it prints, `test.log` what was built.

`test.py` builds the device as host code (`RUNTIME_CC`) and each test program the
way a game object is built, so the calls go through the game's own declarations.
Many programs run in more than one *way*: on the software path ("headless"), on
Vulkan, on Vulkan with `HALO2_PORT_GRAPHICS_CHECK`, and with a setting turned. A
run that only turns a setting must leave the very same pictures and depth words.

| Step | What runs | What it shows |
| --- | --- | --- |
| names, settings | the screens in `test.py` | every name the device defines is one the game uses, with the symbol a game object refers to; the settings told here are those the files read |
| calls | `device_test.cpp` | each of the 89 names does what its callers rely on; start-up, reset and shutdown in the game's order; memory level over forty resets |
| push record | `record_test.cpp` | the recorder's table for each of the five writers |
| host programs | `host/program_test.c`, `wide_test.c`, `stream_test.c`, `limits_test.c`, `shapes_test.c`, `slow_test.c`, `blank_test.c`, `decode_test.c`, `fraction_test.c` | random vertex programs, triangles, streams, lists and textures: every faster form gives the plain one's bits, not-a-number included; an invisible figure's exponents without the C library, and its block run once; the device at its limits; a damaged file of shapes; the words of a slow frame's line; every depth word to a depth buffer's fraction and back; one over every fraction, and its square root, in the shaders' exact steps, and every whole number over a constant |
| numbers C leaves open | the same and `code_test.c`, on a build that stops at them | no number too large for its whole number, no address past the end |
| the frame's pixels | `frame_test.cpp`, about twenty ways | clears, viewports, locks, the flip, the window on its library's dummy driver, the frame file on its thread, no Vulkan device to be had |
| geometry | `draw_test.cpp`, the same ways and the vertex settings | primitives of every kind the game gives, lines (48 anywhere against the console's rule), points, push words, streams, reused vertices |
| the pixel stage | `pixel_test.cpp`, the same ways and the backend's settings | formats, filters, levels, cube maps, volumes, also at places below 0, programs, tests and blends, targets read as textures, shared memory, swizzled targets, shadow maps, visibility tests, the offset of a mark on a surface to the step of the depth word, on both depth formats |
| behind | `behind_test.cpp` | the drawing thread is behind at a present, a lock and a busy test: nothing is handed on or written over too early |
| equal depth | `depth_test.cpp`, ten runs | surfaces drawn, cleared or written through a lock, then drawn again where the depth is equal: no pixel is missed, on both depth formats, also when all shaders or some divide by the reciprocal; a depth offset of so many steps moves each word by that many, in each of the software path's loops too |
| stipple, outside | `stipple_test.cpp`, `outside_test.cpp` | random patterns, with depth, stencil and counts; triangles left out change no pixel |
| two sides, brightness | `twosided_test.cpp`, `gamma_test.cpp` | a colour for each side in every vertex form; the curve on the file and the window, once |
| water | `water_test.cpp` | texture mode 6 against its rule, fed by a pair, a compressed texture and one of whole colours under every colour sign, and by one the frame has just drawn, also where that shares its memory with a target in rows, and by pictures drawn a level at a time, two in one draw: nothing comes back from the card for any of them |
| cards that are not here | `draw_test.cpp`, `pixel_test.cpp`, `twosided_test.cpp`, `water_test.cpp` under the watch, thirty-six runs; three of the programs on a card maker's own driver open without its card, eighteen runs, where one is installed | made-up cards that answer as the three big makers' usual ones and three phones' do, one whose first memory the processor sees is not coherent, all dividing by a reciprocal, one with the specification's least limits, no feature and no extension, its queues in one family or two: the same pictures, and nothing asked past what each promises; the driver makes every shader and pipeline for each generation of its cards (no pixel is looked at) |
| the lighter way | `pixel_test.cpp`, `draw_test.cpp`, `twosided_test.cpp`, `frame_test.cpp`, sixteen runs, on the software driver and as three phones; six more cards choose | every scene within 8 steps of the exact picture, but for 64 pixels at edges; who takes it unasked |
| what a player is told | `draw_test.cpp` under the watch, eleven runs | no loader, one without a call, layers of other programs', no driver, no device, a driver that does not start, two cards, a name neither has, a first card that cannot be opened: the log's line for each, and the processor draws wherever no card can |
| what hangs on a quotient | `division_test.cpp`, seven runs | places on the lines between texels, levels half-way between two, a shadow at its own depth, blends, combiner programs of any kind, fourteen frames in all: the same pictures from a driver that divides exactly and from a card that multiplies by the reciprocal |
| reads along a slant | `spread_test.cpp`, ten runs | 360 random slanted draws of two stages: the backend's pixels are the software path's, whichever way its settings are turned; in two runs each pixel is also the mean worked out in the test |
| colour programs | `combine_test.cpp`, three runs | 192 random draws of one to four combiner stages, blends and alpha tests: the backend's bytes are the software path's |
| the Windows build | every C file of the folder | it compiles with the headers the Windows build has |
| shapes kept | `pixel_test.cpp` three times | no list, then the list it left; no draw makes a pipeline the second time |
| the driver's code kept | `host/code_test.c`; `levels_test.cpp` under the watch, about thirty runs | a file with any byte turned, cut off, of another card or driver, or a full disk; a driver that takes 40 ms a pipeline, first starts against second ones in turns; a run killed as it writes; the driver's own folder, and a player's word on it left alone |
| levels | `levels_test.cpp`, twenty-three runs | made-up levels: every shape there before the first frame, the trails' too, memory level from the third on, damaged tables, a second start, a list cut short, open shapes alone |
| the game's own passes | `own_test.cpp`, eleven runs | all 137 drawn, made ahead, given back and made again, also beside a file that is longer than the room |
| time and memory | `room_test.cpp` under the watch, about fifty runs | ten minutes pass by a clock the program moves; too little memory; a device that hangs; the window's question; pipelines handed from level to level; a ring that is used up, with parts and without; textures that come and go in blocks; a slow frame named in the log |
| the watch | `watch_test.cpp`, `levels_test.cpp`, `own_test.cpp` and seven other programs under the watch, about a hundred runs; `host/rules_test.c`, about eighty | order between commands, layouts, nothing let go in use; a card lost at every kind of moment, other cards, a PC that slept, counts that come round after days, pipelines refused, the program ending while it draws; each rule the watch holds broken once and reported, and nothing reported where all are kept |
| merge, faults, passed | `merge_test.cpp`, `faults_test.cpp`, `passed_test.cpp` | like draws made one, more textures than there is room for, 96 kinds of texture read, one pass for clears, counted draws and new textures between draws; rules that were once wrong in one path: the alpha kill, final sums past 1, the depth range, casters, odd wraps, the screen's tint, strips of quads; the list of what is passed over: each kind counted in a small scene, the same pixels counted or not, the list a stopped program leaves, and its rules held against the files that read the states |
| the loader's checking layer | `pixel_test.cpp` three ways, `water_test.cpp`, `merge_test.cpp` and `levels_test.cpp`, built for 64 bits with `host/layer_start.c` | the layer that reads every call against the interface's rules, waits between commands included, reports nothing; one call wrong on purpose is reported first. Left out where the computer has no such layer |
| frames left out | `frames_test.cpp`, ten runs | what a frame left out still does, and what the next drawn one finds |
| the game's code | `game_graphics_test.cpp` | two of the game's own source files on the device |

**The watch** is a stand-in for the Vulkan loader that every run of `test.py` on the
backend goes through. It passes each call on to the real loader and holds the
specification's rules on the way, and it can lose the device, refuse, slow a call
down, or play a card that is not here. [host/README.md](host/README.md) has its
rules and its settings.

**On the whole game**, run with `HALO2_PORT_GRAPHICS_CHECK=1`, the notes beside the frame
file count the frames, depth buffers and swizzled targets compared and those that differ.
None should; only with the card's own blend are pixels a step apart.

## What is not done

**Little measured on a real graphics card.** Players run the game on cards under
Windows and on two phones; the lighter way was never seen on a real chip. The tests run
on `llvmpipe` alone, and the stand-in for the loader plays other cards. A card's
arithmetic, its driver's time for a pipeline or a piece of memory, and the numbers a
card gets unset (2,048 pipelines, all of a level's shapes, 32 MB a block, images of
bytes, 20 seconds of waiting) are judged, not measured.

**Never compared with a console.** What the game's code does not settle is a
choice (above). The stipple's leftmost bit, the water's texture mode, what a
fog factor of no number draws and the levels of detail are the ones a player
could see. Where this text names public tests on the console's hardware, their
published pictures were read; the game's own picture was not beside them.

*What an owner of a console could settle with photographs*: one player on a split
screen, the camera straight before the television, each view twice.

| Where, and what to do | What this device draws | What would show that it is wrong |
| --- | --- | --- |
| Colour sign: in the shallow creek of a small canyon, looking along it and down at the water | reflections torn into closed rings and tongues that wander to both sides alike, from the first picture on that is not black | all of the reflection pushed to one side |
| Colour sign: at that creek's bank, a boulder standing in the water before you | the boulder's mirrored edge wavers about one place | it wavers beside that place |
| Marks: a grenade on a flat floor, seen from above it, from the room's far end, and lying low with the eye near the floor | a whole soft mark, no stripe, that ends where the floor does | stripes or missing parts, first from far off or near the floor |
| Marks: a burst at a wall right behind its corner, seen from round the corner | the mark ends at the wall's edge and nothing of it shines through | marks that shine through the corner |
| Detail: two players, in the campaign level after the one with the lift. From the dark passage with the first two small hover vehicles, look out at the far wall of the canyon, then go closer | from afar a strip of that wall is flat and lighter than the rock beside it, with straight edges; closer it is rock again. With two views and more the game draws a wall in its cheap form until it is large in the window (`render_set_split_screen_detail`) | rock all over from both places |
| Figure: one player, at the end of the level after that one, the figure of light on its stand, from a place where only the sky is behind its upper half | its dark parts are black before the sky; before the floor one looks through them. The game draws the sky after the figure's depth (`render_view_passes`), and that level has no colour of its own for what lies behind | the sky to be seen through the figure |
| Light: two players, on the campaign's last level, both looking at the great walking machine from clearly different distances | in the second window its body is one flat grey shape, with only its lamps drawn on it. The game lights an object once a picture, for the detail that the first window shows (`light_transfer_light_object`) | the body shaded in both windows |

**Known gaps:**

- a dot-product mode reading a texture under a colour sign gets the signed
  numbers; the console gives it the bytes. The game was not seen to do it;
- 32-bit colour targets alone are drawn into; a clear or a draw on another kind
  is counted in the notes and not done;
- the floating-point depth format (0x2b) is counted and not cleared; the game
  asks for it only by a setting of its own;
- a driver that never returns from a call on the game's own thread stops the game;
- where the processor draws, a shape past a level's likeliest 120 that this
  computer has not drawn before is made at its first draw;
- a level's materials do not say everything the game may do with them, so a card
  may still make a shape at its first draw;
- textures are decoded on the game's thread;
- the palette header call gets its address with the top bit cleared, so a map's
  palette above 2 GB in the host's memory would not be found again.

**On Windows** the two paths were compared under Wine alone, in campaign levels, on
multiplayer maps with vehicles, in a network game and in the wide picture; no
comparison of them from a real PC is known here.

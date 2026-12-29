# The device: how its parts meet

**Calls from the game.** The game calls plain functions with the console's names and
calling conventions. Each has the symbol the compiled game expects. Where `port/platform`
declares it, its type is checked against that: a definition that disagrees does not
compile. The game declares six calls itself, and `graphics_core.h` repeats those six.
Most of the game's calls stand in
`graphics_calls.c` and `graphics_calls_after.c` and go on to the device's functions
(`PORT_GFX_CALL`); the push buffer's own are in `graphics_push.c`. The data the game reads
and writes by name are plain C data.

**The device object.** The device pointer names one block of 0x2000 bytes.
The game reads and writes the push pointer at +0 and a flag word at +8, and it
reads the push limit at +4. The near and far depth clip planes lie at +0x1c10
and +0x1c14 and their flags at +0x1c18.

**The push buffer** holds commands the game writes directly for the graphics
device. The port allocates the size the game asks for, with room past the
limit because one of the game's functions can write up to 0x80 words
beyond it. A request that does not fit in the rest starts again from the
top; a larger one gets a larger buffer. The game writes some words there
itself ([What the game writes into the push buffer itself](#what-the-game-writes-into-the-push-buffer-itself)).

**Video memory.** The game keeps a resource's place as a physical address and
reaches it by setting its top bits: 0x80000000 for its own reads, 0xf0000000
for what it locked. So the device's memory has to lie at both. The game's own
physical memory runs from 0x61000 to 0x3145000 (`port/runtime` holds it); the
device takes the rest of the console's 64 MB, 0x3145000 to 0x4000000, as one
block seen at 0x83145000 and at 0xf3145000 (`port_host_map_twin` in
`port/runtime`). It is taken as the program starts; where a library already sits
there [the runtime starts the program again](../../runtime/docs/memory.md#the-fixed-places). On
Windows a view starts on a 64 KB boundary, so the block starts 0x5000 lower.

**Formats and sizes** come from the game's own tables: `g_texture_hardware_format_table` (its bitmap
formats to the device's) and `g_bitmap_bits_per_pixel_table` (bits per pixel, 32 for an unlisted format).
A linear texture stores pixels in rows. A swizzled texture interleaves the bits of the column and
row numbers to find each pixel in memory (`port_swizzle`). A texture the device makes has its levels one
after the other, each on a 128-byte step, and a cube map its six faces.

**Between the folders.** `port/link.py` builds the C files here (on Linux with
`test.py`'s `RUNTIME_CC`) and `blank_wait.cpp` and links them into the game; the
tests' files and `host/` stay out. The device calls `port/runtime` (memory at two
addresses, page protection, threads' stacks, time), `port/window` (each presented
frame, the window's messages) and `port/sound` (which has to go on while the
device waits). On 32-bit Windows and ARM some of the interface's structures with
64-bit members are larger, so `graphics_vulkan.c` checks each one's size for the
host as it is compiled.

## A frame's way to the screen

1. **States and data.** State calls store numbers; nothing is drawn. Textures
   and vertex buffers are the game's own memory: it writes them whenever it
   likes and tells the device nothing, but asks first whether they are busy.
2. **A draw** comes as immediate vertices, from vertex streams with or without
   indices, or as words in the push buffer.
3. **The vertex stage** (`graphics_program.c`) runs the game's vertex program for each
   vertex, on the processor for both paths. The programs do the window transform too: out
   come a place in the window, the depth in 24-bit steps, colors and the like. In a
   level fewer than two in five vertices belong to a triangle that is drawn. So a larger
   indexed draw first gets its vertices' places alone (`port_stream_run_named` in
   `graphics_streams.c`), and once its triangles are known, their vertices get the
   rest (`port_vertices_finish`).
4. **Triangles** (`graphics_triangles_named.c`, `graphics_triangles.c`, `graphics_target_draw.c`). Strips, fans,
   quads, strips of quads, lines and points become triangles (any other kind is
   reported once on the error output); those that need it are cut at the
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
   commands to the card. Normally it goes on at once. The [comparison with
   the software path](measuring.md#pictures-and-measurements-of-a-run) waits for the result. The frame goes to the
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
Bringing an image back makes the game wait for the card. Where two targets share
memory, the backend [copies pixels between their images on the card](vulkan.md#targets-that-share-memory)
when it can.

**Waits.** The device must not touch memory that a queued software draw may
still write or read. Each such place waits first (`port_raster_wait`, or
`port_resource_wait` for one resource's memory): locks, busy tests, a last
release, callbacks, the frame file. The notes name each step's waits.

**The vertical blank** is a thread of the device's that calls the game's
callback at the display's rate (60 Hz, or 50 where the settings say so). The
game's clock comes from those counts. Two rules keep it sane:

- between two presents, the device gives the game at most a quarter of a second
  of blanks while it draws, presents or waits for the host (`PORT_STOP_NANOSECONDS`).
  All those calls share the limit. Otherwise a ten-second stop with the stick
  held would turn the view by ten seconds' worth at once;
- a PC that slept does not make up for the night: a blank more than a quarter
  of a second late is forgotten with all those before it.

## A second thread for the drawing

A trial, off by default. The console's graphics unit read the game's commands while the
game worked on; here one thread does both, one after the other. With
`HALO2_PORT_SECOND_THREAD=1`, the Vulkan backend and at least two processors, the game's
calls go into a queue from a picture's first clear on, each with a copy of what it points
to, and the same device code runs them in the same order on a second thread. The two meet
at the end of every picture, so no picture more lies between the pad and the screen.

Vertices and texels are not copied: the game asks before it writes over them, and such a
question waits until every queued call has run. `HALO2_PORT_SECOND_THREAD=check` tells
where the game wrote without asking; `late` runs each call as late as it can come.

The setting may help a slow chip whose game takes about as long as its drawing. That was
worked out and not tried on a phone. The Android app offers it [among its
settings](../../android/docs/playing.md#a-second-processor-core-for-the-drawing). On a PC
the drawing is most of a picture, and heavy pictures came out up to a tenth shorter for
1 to 3 ms more processor time each.

Each draw is shown to the thread at once, and the first one of a picture wakes it. That draw
waits in the queue for a quarter to half a millisecond on a busy PC. Waking the thread at the
first clear took most of this wait away, but no picture came out measurably shorter. So the
thread is not woken there.

## What the game writes into the push buffer itself

Five of the game's functions write words directly, so the device never sees a
call for them. `port_push_run` reads them in order with the calls around them.
Each header gives the method address in bits 2 to 12 and the number of data
words that follow in bits 18 to 28. With bit 30 set, all words go to the same
method. Otherwise the address goes up by 4 after each word.

| Writer | Method | What it does |
| --- | --- | --- |
| `immediate_primitive_end`, `immediate_draw_line_strip` | 0x17fc with 0; 0x1964 | ends the lines, triangles or quads that `immediate_primitive_begin` opened; a color before an outline's points |
| `visibility_slots_draw` | 0x17c8, 0x17cc | clears the pixel count and turns it on |
| `push_buffer_draw_vertices` | 0x17fc, 0x1818 | a primitive with its vertices inline |
| `effect_sprite_draw_quad` | 0x1a00, 0x1880 and 0x1940, each with the input's place added; 0x17fc, 0x1818 | a sprite: constant inputs, then four corners |

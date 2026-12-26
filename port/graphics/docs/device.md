# The device: how its parts meet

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
is ([Targets that share memory](vulkan.md#targets-that-share-memory)).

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

## What the game writes into the push buffer itself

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

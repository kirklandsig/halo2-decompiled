# The Vulkan backend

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
plays three phones among its made-up cards ([host/README.md](../host/README.md)).

## The backend's parts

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

## Passes, commands and waits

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

## Textures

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

## Targets that share memory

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

## Memory on the card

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

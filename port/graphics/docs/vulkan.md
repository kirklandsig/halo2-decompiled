# The Vulkan backend

`graphics_vulkan.c` sends the game's draws to a Vulkan device.
`HALO2_PORT_GRAPHICS=vulkan` selects this backend. It is the default on Android.
At the first device creation the backend opens the loader by name. Look for
`graphics: Vulkan backend on` and the device name on standard error. If startup
fails, the log gives the reason and the software path draws.

**Which card.** `HALO2_PORT_VULKAN_DEVICE` selects the first device whose
name contains the given text, matching case. If none matches or that device
cannot open, the software path draws.

With no name given, the backend prefers a discrete card, then an integrated
one, then other graphics devices. It tries another card if the first fails.
If only a processor driver such as `llvmpipe` is available, it can run Vulkan
too. Here "where the processor draws" means that Vulkan driver. It shares
the game's processor time and, in a 32-bit build, its 4 GB of address space.

**Layers** are libraries that other programs have the loader put between the game and
the card's driver, such as an overlay. Before creating the instance the backend
logs the layers the loader lists, skipping known vendor and Khronos prefixes.
A listed layer may be inactive. If startup fails, try turning off the overlay.
`port/window` shows the frames.

**What it asks of the card.** Vulkan 1.0 is enough, and of that nothing is taken
for granted that the specification's tables do not promise. The one exception is the
corners' buffer on a Mac, twice as large as they promise. A call past them is asked for
by name and may be missing. What the backend uses beyond them it asks for, and has a
second way (a subgroup's first lane is used on `llvmpipe` alone):

| Used | Promised | A card without it |
| --- | --- | --- |
| 96 components of vertex output, including 4 for position | 64 | passes 28 components and the index of the triangle's record to the pixel shader. It reads the rest from the corners' buffer |
| the colour and the depth read in the order pixels are drawn | no (an extension with two names, one of ARM's; it needs Vulkan 1.1) | blends by its own unit: a blended byte may be a step off, and more under many layers of smoke |
| an exact count in queries | no | the visibility tests' draws are the software path's: the game reads how many pixels passed |
| 24-bit depth with a stencil, in the lighter way floats first | that, or floats with a stencil | takes the other. In the exact way the depths are the same |
| the depth buffer read in a shader | no | no early test in the shaders: slower |
| compute shaders on the drawing queue | by one family of queues at least | another family is taken where one has both; else depth words and swizzled targets go through the memory |
| an image of the requested format, size and uses | the backend asks the driver where the query is available | leaves an unsupported texture to the software path. If there is no format to draw on, tries the next card where possible |
| memory the processor reads quickly, for what comes back | no | reads slowly; where that memory is not coherent, it is told by hand what was written and before what is read |
| places in 256 steps of a pixel | 16 steps | an edge may take or leave a pixel that it only touches |

**Phones.** On a chip that draws a tile at a time, ending a pass can cost a
store of the whole target and a load when the next pass begins. The backend
keeps passes open where it can. It avoids tile-only and protected memory
because its images outlive a pass. The [watch](../host/README.md) simulates
four phone chips. A phone whose chip is one of Qualcomm's, works on fewer than 64 pixels
at once or does not say on how many gets [the lighter
shaders](shaders.md#which-way-is-taken) unless its player chooses the exact ones.

## The backend's parts

`graphics_vulkan.c` finds the loader and chooses the card. It includes the
headers in `vulkan/` to make one translation unit. A `static` function in one
header can therefore be called from another included later. Follow the
`#include` lines in `graphics_vulkan.c` for the order.

| Subject | Files in `vulkan/` |
| --- | --- |
| the open card | `state.h` (what all share), `device.h` (features, queues, passes), `memory.h`, `lost_card.h` |
| commands | `commands.h` (the buffer being recorded, waits), `submissions.h`, `corner_pieces.h`, `queries.h` |
| targets | `target_images.h`, `clears.h`, `channel_clear.h`, `reads.h`, `window_frames.h`, `check.h` |
| targets over one memory | `carried_ranges.h`, `shared_memory.h`, `memory_access.h`, `handed_on.h`; the depth buffer drawn into as a color target: `stencil_bytes.h` |
| textures | `texture_memory.h`, `texel_formats.h`, `compared_pages.h`, `textures.h`; from targets: `card_words.h`, `target_copies.h`, `pixel_order.h`, `target_textures.h` |
| shaders and pipelines | `flat_shaders.h`, `shaders.h`, `make_pipeline.h`, `driver_code.h`, `pipelines.h` |
| made ahead | `shapes_ahead.h`, `level_shapes.h` |
| a draw | `draw_rings.h`, `draw_states.h`, `draw_sets.h`, `corners.h`, `corners_wide.h`, `like_draws.h`, `pixel_draw.h`; in the lighter way `light_reads.h`, `light_corners.h` |
| for the notes and tests | `counts.h` |

## Passes, commands and waits

- A pass stays open from draw to draw while the target stays the same, as each
  costs a load and a store of the whole target. What cannot be done inside one
  keeps out of its way. **A clear** runs in the pass that is open on its image. With
  none it waits for the next one, where a clear of the whole image takes the place of
  the load; whatever else is done with the image gives it first. Where the shaders read
  the target themselves, a barrier inside the pass stands between a clear and the first
  draw that reads what it wrote (`port_vk_clears_before_reads`). The card promises the
  shaders what earlier draws left there, and a driver may not count a clear as a draw.
  **A visibility test's queries** are reset 64 ahead as a
  command buffer begins. **A texture that comes in the middle of a frame** is filled in a
  second command buffer that runs before the frame's, unless a draw recorded already
  reads it.
- Two draws can become one command when their vertices are consecutive in
  the buffer and their pass, state, textures, samplers and uniforms match
  (`port_vk_held_takes`).
- A draw that writes no color and tests the depth or the stencil goes into a pass of
  the depth buffer alone; the game's shadow casters do, with a color target over the
  same memory.
- State the command buffer already holds is not recorded again. The pipeline set last
  is forgotten when one is given back, as a new one may get the same handle.
- There are two command buffers, each with its second. The present gives one and
  goes on in the other; it is waited for before it is recorded into again, or sooner
  where its result is wanted.
- **A resource goes only when the last commands that use it are finished.**
  Each submission has a number (64 bits, so it does not come round), each
  texture, pipeline and query keeps the last that used it, and only that one is
  waited for.
- **Fence waits** take a tenth of a second at a time. The default limit is
  20 seconds on a card and 120 on a processor driver. `HALO2_PORT_VULKAN_WAIT=0`
  removes the limit. See [what happens at the limit](lost_card.md). A driver
  call that never returns cannot be timed out here.
- Corners, uniforms and texels on their way to an image use buffers that
  wrap back to the start. On a card each command buffer gets its own part,
  with 4,096 uniform slots and 32 MB for texels. The corners take 32 MB on
  Linux and Windows, 8 MB on Android and 256 MB on a Mac. In [the lighter
  way](shaders.md#the-lighter-way) a quarter as much again holds the index buffer.
- When a part fills, the backend submits its commands and switches to the
  other part once its previous commands finish. It uses the size of the previous
  frame's corners to divide a large frame into roughly equal pieces. A processor
  driver uses one part for both command buffers and waits for all outstanding
  commands before reusing it.

## Textures

The exact path uses the software path's texel reader and preserves its values.
The [lighter way](shaders.md#the-lighter-way) can round them to bytes for
the card's filter.

- **When it is made again.** The game writes textures without saying so. Each
  image keeps a copy of the bytes it came from, and a draw compares the memory
  with it. That is needed only after the game had a chance to write: a lock, an
  unlock, a busy test, a callback, or the device's own writes move the
  *memory's epoch* on, and a texture is compared once in an epoch. A busy test
  of one texture or surface marks that one's memory alone. A present does not move
  the epoch, as the game writes no texture without one of the others.
- **Images of bytes, of fours, or of four floats.** [The texels of an
  image](#the-texels-of-an-image) has which texture becomes what.
- **Color targets are read from their own images**, without a copy, where the
  texture is the target's whole surface, also under a color sign. A draw that
  reads the target it draws into reads a copy made on the card.
- **A picture with levels of its own.** The light that water throws on a wall is a
  small moving picture, drawn again for each such light of each view, once for each of
  its three levels; some materials have one too. Each level is a target with an image
  of its own, and the texture is made of them on the card, again when one has changed.
  Keeping the copies on the card saves a wait for each texture level and
  avoids comparing all the textures again after each copy.
- **How many.** 1,024 images and 768 MB; past that the one unread for longest goes.
  Where the processor draws, past 384 MB those go that no draw has read for ten
  seconds, never what a view reads in every frame.
- An image larger or with more layers than the card takes is left to the
  software path.

### The texels of an image

`vulkan/texel_formats.h` chooses among three kinds of image.

| Kind | Bytes a texel | Used for |
| --- | --- | --- |
| bytes | 4 | on a graphics card, and always in [the lighter way](shaders.md#the-lighter-way) |
| fours | 16 | where the processor draws: a texel holds its own bytes and those of the texels after it, below it, and below and after it, the texture taken to repeat |
| four floats | 16 | volumes, raw depths, signed parts, formats not listed there, and a format whose bytes failed the check below. The lighter way has rounded bytes in its place, but for raw depths |

**The values stay the software path's.** It gives each channel as a whole number
k over the channel's divisor d (255, 63, 31 or 15), by the tables `port_over_255`,
`port_over_63`, `port_over_31` and `port_over_15`. The image holds k (red first,
`VK_FORMAT_R8G8B8A8_UNORM`), and the shader does the same single-precision
division. The byte readers give k directly. Where both decline, every channel is
checked as the image is filled: k over d must be the decoded value, bit for bit.
If one fails, the texture and its format have four floats from then on.

**On a card bytes are the default.** A card keeps the texels it has just read
close by, so four reads side by side cost it little. An image of fours is four
times the bytes to write, to send to the card and to keep there: where a view
turned or something new came in sight, up to 108 MB of them went in one frame,
which used the upload ring up three times over, with a wait for the card each
time. The divisors come with the draw, so a shape is the same whatever the
bitmap's format is. A level has fewer shapes to make ahead, and a particle whose
bitmap has another format than its material's draws with a shape that is there.

**Where the processor draws fours are the default.** There the texel reads are
three quarters of the drawing threads' time in a level, and a fetch costs as much
for four bytes as for four floats. A filtered read needs four texels, which is
one fetch from fours. `llvmpipe` reads a byte texel for eight pixels with one
gather instruction and a four-float texel a pixel at a time with plain loads. On
the PC measured the gather is the slower, and with the division the byte images
cost it 2 to 7% more time in a level.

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
- **The depth buffer as a color target.** While something see-through is in view, such as
  a camouflaged figure, the game saves its drifting fog's coverage in the stencil byte: it
  draws blue alone into the depth buffer's own memory, with that buffer's depth test. A card
  cannot use one image as both. So the stencils move to an image of their own with a byte a
  pixel, and back when a stencil test, a clear of some of them or the memory needs them
  (`stencil_bytes.h`). The depth buffer read as colors takes them from where they are. Other
  colors, a draw that writes depths too or tests another depth buffer over that memory, and
  every such draw while the card has no memory for that image are the software path's.
- A clear of some channels alone is drawn, since a card's clear writes all. On a
  swizzled target the software path does it.
- **Memory the game hands on.** The game lends its texture cache's memory to
  render surfaces and takes it back, with a call of its page protection each
  time, which the runtime passes on (`port_host_physical_protect_call`): the
  backend drops the render targets over that memory *without* writing them
  back. An old picture could otherwise overwrite the next user's data.
  Cached textures stay because the backend compares them with memory before
  reading them again (`handed_on.h`).

## Memory on the card

The processor writes the corners once and the card reads them many times.
The backend first tries the card's own memory if the processor can write
there coherently. Otherwise it uses the PC's memory.
`HALO2_PORT_VULKAN_CARD_WRITES=0` skips the first try.

To reduce calls to the driver, a card gets texture memory in blocks of 32 MB
by default. A texture larger than a quarter of a block has an allocation of its own,
and so has every texture of a processor driver.
`HALO2_PORT_VULKAN_TEXTURE_BLOCKS` sets the block size in MB from 1 to 64.
Zero turns blocks off.

A processor driver can report success at allocation and run out of addresses
when the memory is first mapped. So `port_vk_reached` immediately maps and
unmaps each host-visible allocation of such a driver. A failed mapping, a null
address or an address with all bits set counts as a shortage.

Such a driver can hold its lock while it draws. Before asking it for an image
view, `port_vk_create_view` waits for outstanding work to finish where the
port can still answer the window.

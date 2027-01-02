# The Vulkan backend

`graphics_vulkan.c` sends the game's draws to a Vulkan device.
`HALO2_PORT_GRAPHICS=vulkan` selects this backend. The Linux and Mac launchers
and the Windows player program ask for Vulkan by default. With the setting unset,
only Android tries Vulkan.
At the first device creation the backend opens the loader by name. Look for
`graphics: Vulkan backend on` and the device name on standard error. If startup
fails, the log gives the reason and the software path draws.

**Which card.** Set `HALO2_PORT_VULKAN_DEVICE` to part of a name from the log.
[`port_vk_choose`](../graphics_vulkan.c) takes the first match among the first 16 devices, respecting case.
If none matches or that device cannot open, the software path draws.

With no name given, the backend prefers a discrete card, then an integrated
one, then other graphics devices. If the first fails, it tries the other cards, skipping processor drivers.
If only a processor driver such as `llvmpipe` is available, it can run Vulkan
too. Here "where the processor draws" means that Vulkan driver. It shares
the game's processor time and, in a 32-bit build, its 4 GB of address space.

**Layers** are libraries that other programs have the loader put between the game and
the card's driver, such as an overlay. Before creating the instance the backend
logs the layers the loader lists, skipping known vendor and Khronos prefixes.
A listed layer may be inactive. If startup fails, try turning off the overlay.
`port/window` shows the frames.

**The Android window.** With `HALO2_PORT_WINDOW_DIRECT=1` the renderer
asks for a surface, a graphics queue that can present to it and the swapchain
extension. The default is 0. After the first visible picture, a back buffer
already on the card can go through [window_direct.h](../vulkan/window_direct.h).
The game thread borrows the renderer while the drawing thread waits. In
single-threaded play it already owns it. Under the renderer and screen locks
the window acquires an image and appends the usual scaling commands. The
renderer submits once and the window presents in FIFO order. Two command
slots each have a curve, a corrected image and an acquire semaphore. Each
swapchain image has its own semaphore for presentation.

When a picture fails, the window gives the driver up to three seconds to
finish the uploads or, on the renderer's device, each slot's last submission.
Even a failed attachment can find that device busy with other work.
If the driver is late, the window keeps the surface and checks again without
waiting. Once the work finishes, it closes the failed surface before opening
another. If the renderer reports a hang, the window leaves the device alone.

The renderer takes a fence back before resetting it. If the queue refuses
the submission, the window can close without waiting for a signal that will
never come. The fences cover commands only. Closing still calls
`vkDeviceWaitIdle` for presentation, and that call has no time limit.

Android allows a window one surface at a time. So the renderer can ask for a
queue that suits the window only while no upload is open, and the window closes
the upload's surface before it takes the renderer's device. It checks the queue
and the image formats there. If the surface cannot use them, the game
uploads until Android replaces the window. A temporary failure can use
the intact back buffer for an upload and try again on the next picture.
Films, captures, checks and software drawing use the ordinary window device.
A PC would need a native surface adapter, its instance extensions, a
present-capable queue and hooks for window changes and events.

On 64-bit Linux with the Android headers, headless llvmpipe and the validation
layer, compare every byte with `python3 port/android/host/direct_test.py "$NDK"`.
The test also runs the renderer through the stand-in Vulkan loader.
Repeat with `--tsan` for ThreadSanitizer, without the stand-in or validation layer. Both runs exercise both thread settings.
`port/android/test.py` does both.

**What it asks of the card.** Vulkan 1.0 is enough, and nothing else is taken for
granted beyond what the specification's tables promise. The backend looks up
optional calls by name and checks which features the card offers. Only on
`llvmpipe` can a shader read a triangle's data from the first lane of its subgroup.

The table shows what the backend does when a feature is missing.

| Used | Promised | A card without it |
| --- | --- | --- |
| 96 components of vertex output, including 4 for position, and a fragment input limit of at least 96 | 64 | passes 28 components and the index of the triangle's record to the pixel shader. It reads the rest from the corners' buffer |
| color read in drawing order for shader blending | no (an extension with two names, one of ARM's; it needs Vulkan 1.1) | blends by its own unit: a blended byte may be a step off, and more under many layers of smoke |
| an exact count in queries | no | the visibility tests' draws are the software path's: the game reads how many pixels passed |
| 24-bit depth with a stencil, floats first in the lighter way or with `HALO2_PORT_VULKAN_DEPTH_FLOAT=1` | that, or floats with a stencil | tries the other. The port checks for missed layers with float depth and with either format on Intel. It can move later layers nearer, by at least one step on Intel by default |
| depth read in drawing order in a shader | no | no early test in the shaders: slower |
| compute shaders on the drawing queue | compute on at least one device of the host | another family is taken where one has both; else depth words and swizzled targets go through the memory |
| an image of the requested format, size and uses | the backend asks the driver where the query is available | leaves an unsupported texture to the software path. If there is no format to draw on, tries the next card where possible |
| memory the processor reads quickly, for what comes back | no | reads slowly; where that memory is not coherent, it is told by hand what was written and before what is read |
| places in 256 steps of a pixel | 16 steps | an edge may take or leave a pixel that it only touches |

**Phones.** On a chip that draws a tile at a time, ending a pass can cost a
store of the whole target and a load when the next pass begins. The backend
keeps passes open where it can. It avoids tile-only and protected memory
because its images outlive a pass. The [watch](../host/README.md) simulates
[several phone chips](tests.md). [Which shaders a phone gets](shaders.md#which-way-is-taken)
depends on the chip and the player's choice.

## The backend's parts

`graphics_vulkan.c` finds the loader and chooses the card. It includes the
headers in `vulkan/` to make one translation unit. A `static` function in one
header can therefore be called from another included later. Follow the
`#include` lines in `graphics_vulkan.c` for the order.

| Subject | Files in `vulkan/` |
| --- | --- |
| the open card | `state.h` (what all share), `device.h` (features, queues, passes), `memory.h`, `lost_card.h` |
| commands | `commands.h` (the buffer being recorded, waits), `submissions.h`, `corner_pieces.h`, `queries.h` |
| targets | `target_images.h`, `clears.h`, `channel_clear.h`, `reads.h`, `window_frames.h`, `window_direct.h`, `check.h` |
| targets over one memory | `carried_ranges.h`, `shared_memory.h`, `memory_access.h`, `handed_on.h`; the depth buffer drawn into as a color target: `stencil_bytes.h` |
| textures | `texture_memory.h`, `texel_formats.h`, `compared_pages.h`, `textures.h`; from targets: `card_words.h`, `target_copies.h`, `pixel_order.h`, `target_textures.h` |
| shaders and pipelines | `flat_shaders.h`, `shaders.h`, `make_pipeline.h`, `driver_code.h`, `pipelines.h` |
| made ahead | `shapes_ahead.h`, `level_shapes.h` |
| a draw | `draw_rings.h`, `draw_states.h`, `draw_sets.h`, `corners.h`, `corners_wide.h`, `like_draws.h`, `pixel_draw.h`; in the lighter way `light_reads.h`, `light_corners.h`, `light_numbers.h` |
| for the notes and tests | `counts.h` |

## Passes, commands and waits

- The backend keeps a pass open across draws on the same target where it can.
  **A clear** runs in the open pass if the rectangle fits. Otherwise it can wait
  for the next pass on the image. A clear of the whole image can take the place
  of the load. A change of image layout applies a waiting clear first.
  Where the shaders read
  the target themselves, a barrier inside the pass stands between a clear and the first
  draw that reads what it wrote (`port_vk_clears_before_reads`). The card promises the
  shaders what earlier draws left there, and a driver may not count a clear as a draw.
  **A visibility test's queries** count the pixels that passed. At the start of a
  command buffer the backend resets up to 64 queries ahead, stopping before any
  whose count it has yet to read.
  **A texture that comes in the middle of a frame** is filled in a second command
  buffer that runs before the frame's. If a draw already recorded reads the old
  pixels, the backend ends the pass and fills the texture after that draw.
- Outside visibility tests, two draws can become one command when their vertices (or their
  numbers in `shared` and `chip`) are consecutive in the buffer and their pass, state,
  texture views, samplers and uniforms match
  (`port_vk_held_takes`).
- A draw that writes no color and tests the depth or the stencil goes into a pass of
  the depth buffer alone; the game's shadow casters do, with a color target over the
  same memory.
- State the command buffer already holds is not recorded again. The pipeline set last
  is forgotten when one is given back, as a new one may get the same handle.
- There are two pairs of command buffers. Each pair has one for the frame and
  one for uploads that run before it. At the present the backend submits one
  pair and starts recording in the other. It waits for a pair to finish before
  recording in it again, or sooner if it needs the result.
- **A resource goes only when the last commands that use it are finished.**
  Each submission has a 64-bit number. Pipelines and visibility queries keep the
  number of the submission that last used them, and only that submission is waited
  for. A texture keeps the number of the last draw that read it; since a draw can
  span submissions, the backend waits for the first submission known to cover that
  whole draw, or submits and waits for all work if the last read may still be in
  the commands being recorded.
- **Fence waits** let the window answer events while the card draws.
  See [how long the backend waits and what happens at the limit](lost_card.md).
- Corners, uniforms and texels on their way to an image use buffers that
  wrap back to the start. On a card each pair of command buffers gets its own part by default,
  with 4,096 uniform slots and 32 MB for texels. The corners take 32 MB on
  Linux and Windows, 8 MB on Android and 256 MB on a Mac. In [the lighter
  way](shaders.md#the-lighter-way) a quarter as much again holds the numbers.
  `own` writes no numbers. `shared` binds them as indices. In `chip` a plain
  draw reads them as one `VK_FORMAT_R32_SINT` attribute at location 0 with
  a four-byte stride. Both lists cost 12 bytes per triangle.
- The vertex shader reads the corners through one storage buffer at binding 5.
  Vulkan 1.0 guarantees four storage buffers in that stage. Reading needs no
  optional feature. Part offsets are multiples of a MiB, enough even for
  256-byte alignment. Both the descriptor and the space allowed for a draw
  stop at `maxStorageBufferRange`, which can be as little as 128 MiB on a Mac.
- When a part fills, the backend submits its commands and switches to the
  other part once its previous commands finish. It uses the size of the previous
  frame's corners to divide a large frame into roughly equal pieces. By default a processor
  driver uses one part for both pairs of command buffers and waits for all outstanding
  commands before reusing it. A chip draw too large for the space left
  numbers only the vertices it uses in each piece. A vertex on both sides
  of the break is written once on each side.

## Textures

The exact path uses the software path's texel reader and preserves its values.
The [lighter way](shaders.md#the-lighter-way) can round them to bytes for
the card's filter.

- **When a texture is filled again.** The game writes textures without saying so.
  The backend keeps a copy of the source bytes to compare with memory. Without
  room for a copy it fills the image again at the next draw.
  The *memory's epoch* is a counter (`port_memory_epoch` in `graphics_target.h`).
  A lock, an unlock, a wait on a resource, a callback or the device's own writes
  advance it. So does a busy test of the device or of memory whose size is unknown.
  Normally one comparison per texture per epoch is enough. A busy test of a known
  range or a successful `XPhysicalProtect` marks every texture whose bytes or
  palette overlap that range for another comparison.
  A present leaves the counter alone.
- **Images of bytes, of fours, or of four floats.** [The texels of an
  image](#the-texels-of-an-image) has which texture becomes what.
- **Color targets are read from their own images**, without a copy, where the
  texture reads the whole surface as one level of ARGB or XRGB bytes, even when some channels are
  [read as signed bytes](picture_rules.md). A draw that
  reads the target it draws into reads a copy made on the card.
- **A picture with levels of its own.** The light that water throws on a wall is a
  small moving picture, drawn again for each such light of each view, once for each of
  its three levels; some materials have one too. Each level is a target with an image
  of its own, and the texture is made of them on the card, again when one has changed.
  Keeping the copies on the card saves a wait for each texture level and
  avoids comparing all the textures again after each copy.
- **How many.** By default, 1,024 images and an estimated 768 MB. To make room, the backend drops
  the least recently read image this draw does not use.
  On the processor, above 384 MB by default a texture can go if its last read was no later than the next-to-last present
  with draws. It must also be no later than the first present of the tenth previous second with a present.
- An image larger or with more layers than the card takes is left to the
  software path.

### The texels of an image

`vulkan/texel_formats.h` chooses among three encodings for uploads. A raw depth copy made on the card uses one float per texel.

| Kind | Bytes a texel | Used for |
| --- | --- | --- |
| bytes | 4 | the default on a graphics card and in [the lighter way](shaders.md#the-lighter-way) |
| fours | 16 | the default where the processor draws in the exact way with fixed state. Each texel holds a square of four texels starting at its own position and wrapping at the edges |
| four floats | 16 | raw shadow depths and formats without byte divisors, such as two-byte pairs. The exact way also uses floats for volumes, signed channels and formats that failed the check below. The lighter way can round these to bytes |

**How the exact way keeps the software path's values.** For formats with byte
divisors the software path gives each channel as a whole number
k over the channel's divisor d (255, 63, 31 or 15), by the tables `port_over_255`,
`port_over_63`, `port_over_31` and `port_over_15`. The image holds k (red first,
`VK_FORMAT_R8G8B8A8_UNORM`), and the shader does the same single-precision
division. If neither `port_sampler_bytes` nor `port_sampler_decode_bytes` gives
k directly, the backend checks each channel as it fills the image. The value
k over d must match the decoded value bit for bit. If the check fails, the
exact way uses four floats for that format until the device is reopened.

**On a card bytes are the default.** A card keeps the texels it has just read
close by, so four reads side by side cost it little. An image of fours is four
times as many bytes to write, send and keep: where a view turned or something
new came in sight, up to 108 MB of them went in one frame, filling the upload
ring three times over with a wait for the card each time. The divisors come with
the draw, so a shape is the same whatever the bitmap's format is. A level has
fewer shapes to make ahead, and a particle whose bitmap has another format than
its material's draws with a shape that is there.

**Where the processor draws in the exact way, fours are the default.** There the texel reads are
three quarters of the drawing threads' time in a level, and a fetch costs as
much for four bytes as for four floats. For four neighbors the shader fetches once from fours
with quick addressing on both axes, otherwise four times. `llvmpipe` reads a byte texel for eight
pixels with one gather instruction and a four-float texel a pixel at a time with
plain loads; on the PC measured the gather is slower, and with the division byte
images cost 2 to 7% more time in a level.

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
- Another compute shader packs depth and stencil into color words or extracts
  depths for the shadow comparison (`card_words.h`). The backend keeps the
  result until the depth image changes. Without compute on the drawing queue,
  the conversion goes through host memory.
- **The depth buffer as a color target.** While something see-through is in view, such as
  a camouflaged figure, the game saves its drifting fog's coverage in the stencil byte: it
  draws blue alone into the depth buffer's own memory, with that buffer's depth test. A card
  cannot use one image as both. So the stencils move to an image of their own with a byte a
  pixel, and back when a stencil test, a clear of some of them or the memory needs them
  (`stencil_bytes.h`). The depth buffer read as colors takes them from where they are. Other
  colors, unsupported blends, draws that test stencils, write depths or test another depth buffer over that memory, and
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
there coherently. Otherwise it tries any coherent memory the processor can write.
`HALO2_PORT_VULKAN_CARD_WRITES=0` skips the first try.

To reduce calls to the driver, a card gets texture memory in blocks of 32 MB
by default. A texture larger than a quarter of a block has an allocation of its own,
and by default so has every texture of a processor driver.
`HALO2_PORT_VULKAN_TEXTURE_BLOCKS` sets the block size in MB from 1 to 64.
Zero turns blocks off.

A processor driver can report success at allocation and run out of addresses
when the memory is first mapped. So `port_vk_reached` immediately maps and
unmaps each host-visible allocation of such a driver. A failed mapping, a null
address or an address with all bits set counts as a shortage.

Such a driver can hold its lock while it draws. Before asking it for an image
view, `port_vk_create_view` waits for outstanding work to finish where the
port can still answer the window.

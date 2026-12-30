# Shaders and pipelines

The Vulkan backend builds shaders from the states the game sets for a draw.

## The window's brightness curve

[`port_shader_window_vertex` and `port_shader_window_fragment`](../graphics_shader_fixed.c)
draw one triangle over an image the size of the finished picture. The
fragment shader fetches a texel by its integer coordinates. Multiplying
each channel by 255 and rounding recovers the byte. That byte selects
a word in the 256-entry table, with red in the low byte, then green and
blue. Each channel takes its own byte from the word it selected. Alpha is
always 255. The window scales this corrected image just as it scales an
upload. Filtering before the lookup would change the result at an edge.

## From the console's programs to Vulkan

1. [graphics_program.c](../graphics_program.c) runs the game's vertex program on the host processor.
   Vulkan's vertex shader takes the results from a buffer.
2. [graphics_state.c](../graphics_state.c) saves the pixel program. [`port_pixel_begin`](../graphics_pixel.c)
   gathers the state for a draw.
3. [`port_vk_key_of`](../vulkan/shaders.h) calls [`port_shader_key_of`](../graphics_shader_fragment.c)
   to collect the settings that distinguish one pixel shader from another.
4. [`port_vk_draw_pipeline`](../vulkan/pixel_draw.h) can reuse the last pipeline when the keys
   match. Otherwise [`port_vk_pixel_pipeline`](../vulkan/pipelines.h) searches the table. An open
   pipeline can stand in while a worker builds the requested one. When the draw needs its
   own pipeline, `port_vk_pipeline_make` first tries to take one prepared by a worker.
5. If the draw must build its own pipeline, [`port_vk_shader_module`](../vulkan/shaders.h)
   looks for an existing module. On first use it calls [`port_shader_fragment`](../graphics_shader_fragment.c)
   to build the shader. For the exact path, [graphics_shader_combine.c](../graphics_shader_combine.c)
   generates the color calculations and [graphics_shader_spirv.c](../graphics_shader_spirv.c) writes
   the SPIR-V instructions. [`port_vk_shader`](../vulkan/flat_shaders.h) gives them to the driver
   to create the module.
6. [`port_vk_make_key_pipeline`](../vulkan/draw_states.h) combines the module with the draw's
   pipeline state. [make_pipeline.h](../vulkan/make_pipeline.h) asks the driver to build the pipeline.

## What determines a shader

The states that determine the shader and pipeline make up the draw's **shape**: the
texture modes and kinds, the combiner words, the alpha test, the blend, the
depth and stencil tests, the write mask. `graphics_shader_*.c` write the Vulkan
shaders as SPIR-V instructions. There are two ways of shading, the exact one and
[the lighter one](#the-lighter-way). The exact way shares one vertex shader across
all shapes. The lighter way builds both shaders from the same shape, whether
a draw or a worker makes the pipeline. What differs
from draw to draw (constants, fog color, texture sizes, clip planes) lies in
a uniform slot of 1,024 bytes.

- **The exact shader follows the software path.** It weighs the pixel from
  the triangle's corners, fetches texels whole and filters them, and runs the
  game's color program. It blends with the pixel underneath where the card
  allows [reads in drawing order](vulkan.md). Else the card blends.
  A difference of one step can change an alpha test and hence the depth written.
  Each sum and product is marked as a separate step so the driver's compiler
  cannot combine two and change the last bit.
- **Later passes need the same depth.** The game lights a surface with another pixel
  program where depth is *equal*. A card may round a division up to two and a half last steps
  off, and the light would miss in stripes. Let `p` be the 24-bit depth word
  times `PORT_DEPTH_STEP` (2 to the power -24). A floating-point depth buffer
  holds `p` exactly. A 24-bit buffer gets `p + p * PORT_DEPTH_REST`, the nearest
  float to the word divided by 16,777,215. With the
  [depth on w](picture_rules.md) the shader first needs w itself. That is one exact
  quotient, one over the plane of 1/w at the pixel (`port_inverse`). Either path can still
  miss equal depths. [The backend](vulkan.md) can move later layers nearer.
- **Division must round the same way on both paths.** A difference in the last
  bit can put a texture read on the other side of a texel boundary. Both paths
  work out a reciprocal once and multiply by it wherever the divisor is the
  same. `port_inverse` uses integer arithmetic to correct the card's reciprocal.
  `port_root` does the same for a square root. On `llvmpipe` the processor
  gives both results directly. `port_over_constant` divides a whole number by
  a known constant with two products and a sum. The triangle carries the
  reciprocal of its area. A polynomial gives the logarithm used to choose a
  texture level.
- **Wrapping and mirroring negative texture coordinates.** Wrapping repeats after one
  width or height. Mirroring repeats after twice that distance. Vulkan leaves signed remainders
  open for negative numbers. When both dimensions are powers of two below 65,536,
  the shader can keep just the low bits of the coordinate. Otherwise
  `port_shader_remainder` turns -1 into 0, -2 into 1 and so on, then counts the
  remainder back from the last texel.
- **The exact shader reads the corners from a buffer.** Each triangle takes
  160 floats, 32 for each corner followed by 64 shared by all three.
  The vertex shader finds its corner by the vertex's number. The pixel shader
  reads all three corners to interpolate their values.
- **The card can skip some hidden pixels before their shader runs.** The shader writes each
  pixel's depth, which a card sees only at the shader's end. So with the depth on w
  the corners' z is the nearest depth that any pixel of the triangle can have
  (`port_vk_nearest`), and the shader says that it never writes a nearer one. The
  card may test that depth first. Where the shader can read the stored depth, it
  also discards a pixel early if the test must fail even allowing two steps for
  rounding (`PORT_DEPTH_READ_MARGIN`). The card makes the final test.
- **[Reads along a slant](picture_rules.md) use nested branches.** Each read
  after the first is made only if the pixel needs it. Keep the branches in
  `port_shader_sample_spread`. With loops on two texture stages, `llvmpipe`
  can read the wrong texels (`spread_test.cpp`).
- **Texture reads: open and settled shapes.** Until the game has read a whole
  bitmap it draws with a small copy that has only one [level of detail](words.md).
  A *settled* shape has the texture level settings built into the shader,
  which makes drawing cheaper. An *open* shape reads those settings from
  each draw's uniform buffer. A card gets both by default. The open form can
  stand in until the settled one is ready. A Vulkan driver on the processor
  gets open forms alone, as each pipeline takes megabytes of address space.
  `HALO2_PORT_VULKAN_OPEN_SHAPES=1` selects open forms alone on either device,
  `0` allows both. [Which are made first](shapes.md).

## The lighter way

The backend [chooses between the two ways](#which-way-is-taken) unless you set
`HALO2_PORT_VULKAN_LIGHT` to `1` for the lighter shaders or `0` for the exact ones.
The lighter way lets the card interpolate colors and
coordinates, blend pixels and usually filter textures. Both ways use the same code for the
game's color program. The card's rounding can change the picture
([what the tests allow](tests.md)). When a draw writes into the
[depth buffer's stencil bytes](vulkan.md#targets-that-share-memory), the shader
filters flat textures in rows itself if it reads unbiased bytes from level 0 alone
(`port_vk_light_by_hand`). This keeps the edge of the fog behind a camouflaged figure.

**Who finishes a corner.** The processor always runs the game's vertex program
and rounds the result to the raster grid. `HALO2_PORT_VULKAN_CORNERS` chooses
how those results reach the lighter pixel shader. The exact way keeps a separate
record for every triangle because its pixel shader reads all three corners.

| Choice | What the processor writes | How the vertex shader finds a corner |
| --- | --- | --- |
| `own` | three finished corners per triangle | by vertex number in a plain draw |
| `shared` | one finished corner per vertex for each form of w it needs, plus three indices per triangle | by vertex number in an indexed draw |
| `chip` | one program result per vertex, plus three numbers per triangle | by one 32-bit input in a plain draw |

PCs and phones with Mali designs from 9 up default to `shared`. Other phones
default to `own`. Indexed draws lost text and parts of panels on a Mali-G52.
The cause is still unknown. The [app's try-out](../../android/docs/playing.md#finishing-triangles-on-the-graphics-chip)
selects `chip`. Turning it off restores the device's choice.

**What goes in a corner.** [`port_light_layout`](../graphics_shader_light.c)
starts with position and lists the inputs that the compiled pixel program
reads, in the order below. Skip an absent field entirely. Each row kept
for a corner takes one vector of four floats, with a separate vector for
each texture stage kept. The first vector is at byte zero of the record.

| Field in order | When present | Four numbers |
| --- | --- | --- |
| Position | Always | Finished x, y, depth and w, or grid x, y, rounded depth and original w for `chip` to finish |
| Color | No pixel program, or the program reads V0 | Red, green, blue, alpha |
| Specular | The program reads V1 or the final V1 + R0 sum | Red, green, blue, alpha |
| Texture 0 through 3 | A stage uses these coordinates for a sample, a register or a dot product | The four coordinates in their original order |
| Fog | The program reads fog alpha and fog is enabled | Factor, zero, zero, zero |

Fog RGB comes from a uniform. A flat texture uses u, v and q, including
the **fourth** coordinate. A cube needs the first three. Keeping the whole
vector lets both sides copy either kind in one operation. No other field
occupies the spare lanes. For example, position and texture 2 alone take
32 bytes. Texture 2 starts at byte 16 and still goes to shader location 4.

The writer and the ring use 16 times the vector count as their step.
The vertex shader reads binding 5 at the corner number times that count,
in vectors. When the step changes, the next draw starts at a multiple
of its own step from the start of the part. The pixel key already fixes
the list, so matching draws can still join. The key's `light` field holds
the layout's version, and a saved shape with another version is skipped.

In `chip`, the low 27 bits name a corner in the [current part](vulkan.md#passes-commands-and-waits).
The processor compares the triangle's three w values once. Bits 27 through 30
say to use the vertex's own w, put the triangle outside the window, use the
farthest depth, or take an already finished corner (`vulkan/light_numbers.h`).
The sign bit stays clear. Equal w values or any w that fails the positive
test give all three corners a w of 1.

For depth on w the processor adds any offset to the depth word, clamps it to at least 1
and stores its reciprocal in z, four vertices at a time. A shader division may round
differently. The vertex shader scales x and y, then multiplies x, y and
depth by the chosen w. The products have `NoContraction` and position has
`Invariant` so a later pass can test depth for equality. Colors, texture
coordinates and fog pass through.

A far cut can give one or two triangles. `port_vk_light_alone` writes
their finished corners in the same buffer. It also handles depth on z,
which needs the triangle's plane, and triangles already written out in full.
See [what the corners cost in a picture](slow_frames.md#finishing-corners).

To round a color halfway between two steps down, the shader subtracts
1/1,024 of a step from its result (`PORT_RASTER_NUDGE`), as in the exact way.

A phone's chip may work out colors in half precision (16-bit floats), all of them or
some. That is off by up to a sixteenth of a step, 64 times what is taken away. Most
programs can bear it. Two kinds are worked out in full (`graphics_shader_light.c`):

- **A program that takes the mean of two numbers** (`port_light_averages`). The game's
  blurs do, and they go over the same picture again and again. A mean often lies halfway
  between two steps. In half precision about every second one would go up, and the glow
  would grow brighter with each pass.
- **A program that chooses between two results by comparing its numbers**
  (`port_light_chooses`). The game's fog ramps compare a byte of the depth with the byte
  where the fog starts, and where the two are equal the last bit decides. With one of them
  rounded to half precision, a thin bright line would stand at the fog's start, always at
  the same distance from the eye.

The first rule costs little: 12 of the game's own 220 passes, and in a level's
list 4 to 6 of some 500 different shaders.

In other programs a value halfway between two steps may go either way; nothing
adds up there. A PC's driver works out every program in full, so its pictures
cannot show such a fault. `host/half_test.c` checks which results the shader
marks for half precision and counts the game's own passes that need full
precision. To test the rounding on a PC, the stand-in for the Vulkan loader
rounds the marked results to 16-bit floats ([`WATCH_HALF`](../host/README.md#its-settings)).

When the shader writes the depth, the card must wait for it to finish before
testing the pixel. For depth on w, the lighter way can store the reciprocal in
a floating-point depth buffer and let the card test first. The buffer can change
between the two ways of storing depth only when a full depth clear or a copy
from memory replaces all its depths (`port_vk_depth_kind`).

### Which way is taken

With the setting unset, `port_vk_light_choose` in `vulkan/device.h` chooses. It asks a
phone's chip two things: who made it (the vendor's number, 0x5143 for Qualcomm) and how many
pixels it works on at once (its subgroup size). The first row that fits counts:

| Where the game runs | The way it takes |
| --- | --- |
| a PC, whatever its card says | the exact one |
| a phone with a chip of Qualcomm's, an Adreno | the lighter one |
| a phone whose chip works on 64 or more pixels at once | the exact one |
| a phone whose chip works on fewer, or does not say | the lighter one |

**The size does not measure speed.** Nothing that Vulkan tells does:

| What a driver tells | Why it does not settle it |
| --- | --- |
| 64-bit integers, and any other feature | says what the driver can do. A new driver gives a chip with one core the features of a strong one |
| the subgroup size | how many pixels one core works on at once. It is the same for all chips of one design, with one core or with ten |
| the number of cores and what each does in a clock | the thing itself, but only ARM's drivers tell it, by two extensions that older ones lack. The clock's rate is missing |
| lazily allocated memory | the chip draws in tiles. The chips of Apple's PCs do too, and they are strong |
| the limits, the maker, the name | the limits are mostly the same for a maker's small and large chips. A list of names is out of date with the next phone |

**Why Qualcomm's chips take the lighter way.** Both slow and fast chips answer
64, so the subgroup size says nothing about them. The strongest that players
have reported, an Adreno 740, takes 34 ms per picture on average with the exact
shaders and 60 to 77 ms in the heaviest places, past the 33 ms available at
30 pictures a second. With the lighter shaders it ran steadily where frames had
been dropped, ran 20 degrees cooler and looked right. What is too much for that
chip is too much for weaker ones.

**The size decides for the other makers.** The small chips that players have
reported are ARM's, whose designs work on 16 pixels at most. One took half a
second per picture with the exact shaders and about 40 ms with the lighter ones.

**The automatic choice is wrong for some phones.** A slow chip of another maker that answers 64 gets the exact
way until its player chooses **Faster** on
[the app's page Settings](../../android/docs/playing.md#how-the-game-draws). A strong chip
of ARM's or Qualcomm's gets the lighter way, and its player can choose **Exact**.

A short drawing could be timed at the first start instead. That needs a limit in
milliseconds that nobody can check without the phones, it judges a chip that is still at
its resting clock, and two phones of one model could end up with different pictures.

The app's report has the backend's line on which way it took and why.

# Shaders and pipelines

A **shape** is everything that settles a draw's shader and pipeline: the
texture modes and kinds, the combiner words, the alpha test, the blend, the
depth and stencil tests, the write mask. `graphics_shader_*.c` write the Vulkan
shaders as SPIR-V instructions. Each path shares one vertex shader across all
shapes. Draws of one shape share a pixel shader and a pipeline. What differs
from draw to draw (constants, fog colour, texture sizes, clip planes) lies in
a uniform slot of 1,024 bytes.

- **The exact shader follows the software path.** It weighs the pixel from
  the triangle's corners, fetches texels whole and filters them, and runs the
  game's colour program. It blends with the pixel underneath where the card
  allows [reads in drawing order](vulkan.md). Else the card blends.
  A difference of one step can change an alpha test and hence the depth written.
  Each sum and product is marked as a separate step so the driver's compiler
  cannot combine two and change the last bit.
- **A depth word is the same number on every card.** The game draws a surface
  with its depth and lights it again where the depth is *equal*, with another
  pixel program. A card may round a division up to two and a half last steps
  off, and the light would miss in stripes. Let `p` be the 24-bit depth word
  times `PORT_DEPTH_STEP` (2 to the power -24). A floating-point depth buffer
  holds `p` exactly. A 24-bit buffer gets `p + p * PORT_DEPTH_REST`, the nearest
  float to the word divided by 16,777,215. [Depth on w](picture_rules.md)
  needs one exact quotient.
- **Division must round the same way on both paths.** A difference in the last
  bit can put a texture read on the other side of a texel boundary. Both paths
  work out a reciprocal once and multiply by it wherever the divisor is the
  same. `port_inverse` uses integer arithmetic to correct the card's reciprocal.
  `port_root` does the same for a square root. On `llvmpipe` the processor
  gives both results directly. `port_over_constant` divides a whole number by
  a known constant with two products and a sum. The triangle carries the
  reciprocal of its area. A polynomial gives the logarithm used to choose a
  texture level.
- **No remainder of a number below 0.** A wrap or a mirror takes the remainder of a
  place by the size, and texels lie on both sides of 0 (the noise of the characters'
  shields does). Vulkan leaves a signed remainder's answer open there, and a phone's
  driver need not give a PC's. Where the sides are powers of two the place's low bits
  are kept; for others the number divided is never below 0 (`port_shader_remainder`).
- **The card needs no vertex inputs.** A triangle is 160 floats in the corners'
  buffer: three corners of 32, then 64 of its own numbers. The vertex shader
  finds its corner by the vertex's number; the pixel shader reads them again.
- **Hidden pixels are left out before their shader runs.** The shader writes each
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
- **Texture reads: open and settled shapes.** How a stage's levels are read
  hangs on the bitmap's state: the game draws with a small copy, one level alone,
  until it has read the whole. A *settled* shape has it written into the shader,
  which is cheaper to draw with; an *open* one takes it from the uniforms and
  serves every state of those levels. A card gets both. The open form can
  stand in until the settled one is ready. A Vulkan driver on the processor
  gets open forms alone, as each pipeline takes megabytes of address space.
  `HALO2_PORT_VULKAN_OPEN_SHAPES=1` selects open forms alone on either device,
  `0` allows both. [Which are made first](shapes.md).

## The lighter way

`HALO2_PORT_VULKAN_LIGHT=1` selects the lighter shaders for small graphics chips.
`0` selects the exact shaders. The lighter way lets the card interpolate colours
and coordinates, blend pixels and usually filter textures. Both ways use the same
code for the game's colour program. The card's rounding can change the picture
([what the tests allow](tests.md)). A draw into the depth buffer's stencil bytes
([why there is one](vulkan.md#targets-that-share-memory)) filters its targets by hand as
the exact way does, so the fog behind a camouflaged figure keeps its edge.

A value halfway between two steps of a color goes down, as in the exact way: the shader
takes a small part of a step away from its result (`PORT_RASTER_NUDGE`).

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

The first rule costs little: 12 of the game's own 220 passes, and in a level's list 4 to 6 of
some 500 different shaders.

A single value halfway between two steps may go either way in the other programs. Nothing
adds up there. A PC's driver works out every program in full, so its pictures cannot show
such a fault. `host/half_test.c` reads the shaders' marks, and the stand-in for the loader
plays a chip that rounds what is marked ([`WATCH_HALF`](../host/README.md#its-settings)).

When the shader writes the depth, the card must wait for it to finish before
testing the pixel. For depth on w, the lighter way can store the reciprocal in
a floating-point depth buffer and let the card test first. The buffer can change
between the two ways of storing depth only when a full depth clear or a copy
from memory replaces all its depths (`port_vk_depth_kind`).

With the setting unset, the backend chooses the lighter way when all three hold:

- the card offers lazily allocated memory for its tiles;
- its shaders have no 64-bit integers;
- its subgroup size is below 64 or the driver cannot report it.

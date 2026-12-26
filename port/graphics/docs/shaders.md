# Shaders and pipelines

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

## The lighter way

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

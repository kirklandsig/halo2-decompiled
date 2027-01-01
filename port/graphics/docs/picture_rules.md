# The rules of the picture

These are the rules for drawing a pixel in software and in the exact Vulkan shaders.
The tests compare their results pixel for pixel. See [The lighter way](shaders.md#the-lighter-way)
for the shaders that leave more of this work to the card.

**The vertex programs.** The device has room for 136 instructions and 192 constant
registers. Temporary register 12 is also the position output. One instruction can have a
vector operation and a scalar one. When it has both, a scalar result for a temporary
register goes to register 1.
Multiplication by zero gives zero even if the other operand is infinite or NaN.
A fog factor of positive infinity becomes 1. Negative infinity and NaN become 0.

When a program needs only the exponent parts of a power of two or a logarithm,
`port_row_exponent` can work them out from the bits of four numbers at once.
It falls back to the C library where that would give a different result.

**Coverage.** Both paths round each corner to the nearest 1/256 of a pixel.
A triangle covers a pixel if its center lies inside. A center exactly on an edge
counts only if that edge is the triangle's top or left edge. Two triangles sharing
an edge therefore draw each pixel along it once.

**Cuts.** Each is made once, before either path draws, with the new corner always worked
from the same end of an edge, so that triangles that share an edge still meet along it:

- *the near plane*, for draws that use w as depth. The triangle is cut at the
  near plane. With valid clip planes the pixel test uses 1023/1024 of the near distance,
  since rounding can put a pixel on the cut just short of the plane;
- *the depth range*, for draws with the depth on z. Without this cut, casters behind a light
  are drawn through infinity and fill the shadow map. It is not made where the game asks to
  hold a depth at the range's end, as it does for the shadow of an object;
- *the eye's plane* (`PORT_EYE_NEAR`), for draws with no depth test; a triangle with a
  corner that is no finite number is left out;
- *the guard lines*, 2,047 pixels out: a card cuts there in its own way, and the
  software path's steps cannot hold corners much further out.

**Weighing.** When the three corners have different values of w, all above 0, the device
uses 1/w to correct colors, texture coordinates and fog for perspective. Otherwise
it interpolates them evenly across the screen. For ordinary flat texture reads,
the first case needs a level of detail at each pixel and the second needs only
one per triangle and stage. Cube maps, dot-product reads and several reads along a
slant use a level at each pixel.

**Depth.** The word holds 24 bits of depth above 8 of stencil. The game's 3D draws test
w itself (it scales its projection so that w is in depth steps); its light passes test
z. Both paths work out one depth plane per triangle in the same order.
For a z test the device adds the polygon offset to the plane. For a w test
it adds the offset to each pixel's w, as for a mark on a wall.

**Depth bias.** The game sets `D3DRS_ZBIAS` to 1 for small plants and marks
on the ground and to 8 in `immediate_draw_begin_world`. Each unit brings
the triangle nearer by one depth step plus a quarter of its slope. The slope
is the larger of the absolute changes in depth over one pixel across or down.
This keeps a mark visible on its surface even when the two use different
triangles. A full pixel's slope can bring the mark through a post in front of it.

[`port_target_bias`](../graphics_target_draw.c) moves the corners before either
path draws. It keeps z at or above zero. For w the plane gives the slope of
1/w, so the device multiplies that slope by w² at each corner. It leaves
a corner in place if the move would take it past the near plane or to the eye.

This is one place where the port leaves the console's picture on purpose. On
the console the bias and the polygon offset are one thing in the graphics chip,
and the last write counts. In the shadow map the game sets the offset and then,
with a new material, a bias of 0, which ends it. About 3 in 100 draws into that
map lose their offset this way, and such a surface has fine stripes of its own
shadow. The port keeps the two apart, so the stripes are missing.

**Layers.** Some cards miss pixels when a later layer tests for the same
depth as the first. The automatic correction in
[`port_pixel_begin_layer`](../graphics_pixel.c) skips draws with a nonzero
`D3DRS_ZBIAS` so they do not move twice.

**Textures.** The formats of the game's own table, swizzled and in rows, palettes and
compressed blocks, cube maps, volumes, the depth buffer and the shadow maps read as
textures, and pairs of signed bytes for the water. The color sign selects which
channels to read as signed bytes (`port_sampler_setup_format`). For each selected channel
the device divides the signed byte by 127.5, as public tests on the console's
hardware show. Reading the result as a color, directly or negated,
[matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Texture_signed_component_tests)
in `NegativeEncoding`. Adding a half and filtering the texels can give different
bytes on the console. A missing channel has byte value 255, so it gives -1/127.5.
Depth textures ignore the color sign. The game sets it for the two channels
of the water's ripples and for the compressed texture that takes their place
while a level loads and the picture is still black. A texture of the wrong kind for a stage's mode is
still read: a cube map where a flat texture is asked for gives its first face, a flat
one on a cube stage is every face, a volume gives its first slice.

**Several reads along a slant.** A floor seen at a low angle shrinks much more along one
way of the screen than along the other, and one read, from the level that suits the
greater shrink, blurs it. For flat textures with its smoothest filter the game allows
up to four reads per pixel. Measure how far the texture coordinates move across one
pixel horizontally and vertically. If neither distance exceeds one texel, one read
suffices. Otherwise divide the longer distance by the shorter and round up, stopping
at the allowed number of reads. If the shorter distance is zero, use the
allowed number. Space the reads evenly along the longer direction and
average the results. The level of detail uses the shorter distance or the longer
divided by the allowed number of reads, whichever is greater (`port_spread_of`).

**The pixel programs** are the game's register combiner words: up to eight stages and a
final one. Constants come from the program's own record or from render states set after
it, and the later wins; the game uses both ways.

**Points and lines** normally become two triangles each and skip face culling.
For rain the game gives the line width in pixels. The device rounds it to
the nearest eighth, rounding ties up, and stops at 511 eighths (63.875 pixels).
A width of zero draws nothing. A positive width below 1/16 pixel rounds to zero too.

The two sides of a triangle may have colors of their own, as the game's plants do.

## A wireframe of the level

The port assumes solid fill. [passed_test.cpp](../passed_test.cpp) checks that it ignores a
request for wireframe. For a scratch build, send lines from
[render_queue.cpp](../../../src/rendering/render_queue.cpp) instead.

1. In `visible_part_draw_record`, pass `entry->tag == NONE` to `geometry_part_draw_triangles`
   as an extra flag. [`visible_entry_geometry`](../../../include/rendering/visible_geometry_frustums.h)
   uses this test to distinguish level clusters and instances from object models.
2. For level parts only, convert each run just before the indexed draw call.
   Keep the visibility mask and start each strip afresh where the game does.
   Take three indices at a time for a list. For a strip, slide forward one index at a time.
   Skip triples with repeated indices.
3. For each triangle `a b c`, send `a b b c c a` as six indices of a list of lines.
   [`port_line_triangles`](../graphics_triangles.c) expands the edges for both paths.
   This shows the mesh, including shared edges and diagonals. Without filled faces,
   edges behind a wall can show through.

In a copy of [`draw_two_streams`](../draw_test.cpp), apply the same conversion to the two triangles
of the rectangle. Look for four sides and one diagonal. The rest of the rectangle keeps the clear color,
so the test's usual check for a filled rectangle will fail.

## The stipple pattern: which bit goes with which pixel

The game fades an object in or out through a pattern of 32 words, not with a
blend. For a pixel at a column and a row of the target, counted from the
target's first pixel in memory whatever the viewport is:

    drawn = pattern[31 - (row & 31)] >> ((column & 31) ^ 7) & 1

A hole is left out before the alpha, stencil and depth tests, so it changes no
stencil and counts in no visibility test. The pattern is the one set when the
draw is made.

So the first word is the lowest row, the lowest byte of a word its leftmost
eight pixels, and the highest bit of a byte the leftmost of these. The game's code
says only that words are rows and a 1 is drawn (`stipple_patterns_build`,
`stipple_pattern_for_opacity`). The rest comes from
[pictures of a console](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Stipple_tests)
that draws [five patterns](https://github.com/abaire/nxdk_pgraph_tests/blob/main/src/tests/stipple_tests.cpp):
all 24,000 pixels of their triangles, strips, fans and polygons follow this rule. Points and lines
are drawn whole there. The port puts the pattern on them too.

## The visibility tests

The game asks how many pixels of a small draw pass their tests, for the brightness
of its lens flares and for whether its water is drawn at all, and normally checks the answer
two frames later. A pending test can give an older result. The software path counts as it draws. Vulkan puts a query
round the draw if the card can give an exact count. Otherwise the software path
draws it. A read normally waits only for that test's work to finish.
[When frames are skipped](measuring.md#one-frame-in-n-drawn) the answer may be an earlier count.

Only pixels inside the target and its clip rectangle that pass the draw's
tests count. A transparent pixel counts even if the blend leaves the picture
unchanged. Turning on the alpha test can keep it out. This
[matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/ZPass_pixel_count).
The 32 by 32 sprite has two opaque quarters. All 1,024 pixels write depth
until the test asks for alpha above 127, when only those 512 do.
[The port's test](../pixel_test_depth.h) checks the counts with writes off.

The water's test also replaces the stencil byte. With the stencil test enabled,
replacement on a pass works even with the depth test off. This
[matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Stencil)
in all four `REPLACE` cases. Those pictures show the byte and the result
of testing it again, not a visibility count.

## Choices the game's code does not settle

Both paths follow the same choice.

- A quad is two triangles over its first corner's diagonal.
- `port_line_triangles` rounds each end's coordinates down to a sixteenth of
  a pixel. If the ends coincide, it draws nothing. Otherwise it draws a
  rectangle with ends square to the line. Let `long` and `short` be the larger
  and smaller of the horizontal and vertical distances between the ends.
  The rectangle's width is the rounded width times `(long + short / 2) / length`,
  where `length` is the distance along the line. The device uses a width of one pixel
  for an unset state, a negative width or NaN.
  A pixel center on the right edge counts and one on the left does not. The top edge counts as usual.
  This [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/ZPass_pixel_count)
  for the horizontal lines. With smoothing off, the short vertical and slanting
  lines at quarter-pixel offsets differ at some edges.
- A point with a nonpositive size or NaN disappears. Otherwise it is a square at most
  63.875 pixels wide. For a square wider than one
  pixel, a pixel center on any edge counts. Otherwise only the top and left
  edges count (`port_point_triangles`). For positive sizes at a whole pixel's
  corner this [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/ZPass_pixel_count)
  in the `PointSizeVS` tests.
- A color halfway between two byte values rounds down when written to the
  target. A [filtered texture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Texture_filter)
  can differ even when the pixel program just copies the color. Halfway
  between texels with bytes 0 and 1, the console gives 1 and the port gives 0.
  The horizontal ramps on the console fit a weight rounded down to a multiple
  of 1/256 and a filtered byte rounded to nearest with ties up. The port
  keeps the fractions through the filter.
- The depth offset is the offset plus the slope times the depth's largest
  change across a pixel, in steps of the depth word; on w the offset alone.
  On z the difference between paired squares for whole steps of offset
  [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Polygon_offset_slope)
  in the slope sweep. The depth words themselves can differ. The port adds
  half a step before conversion. Dropping the fraction instead fits both
  sweeps and the [flat squares](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Screen_z_precision)
  but misses depths in the
  [sloping planes](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/W_buffering).
- `shadow_map_states_begin` sets the multisample mode to 2 (four samples per
  pixel) when `g_render_shadow_multisample_enabled` is on, as it is by default.
  Otherwise it sets 0. The setting affects only the back buffer. The light's
  depth map is already the target, so it gets one sample per texel either way.
- The flicker filter and the soft display filter the game sets are taken for the
  television signal's, not the picture's: they are kept and not drawn.
- On reset the device tracks up to eight old frame buffer blocks for the game's views.
  It frees one matching block when making a buffer of that size and all saved blocks at release.
- `D3DResource_IsBusy` waits for the resource's memory and returns false.
  Each fence gets the next number. A callback between draws runs on the
  calling thread after the [wait for earlier draws](device.md#a-frames-way-to-the-screen).
  The app can skip it at shutdown or if it cannot allocate a stack.
- Visibility test indices run from 0 to 2,047. The device refuses 2,048 and above.
- A shadow map's compare gives 1, lit, where nothing stands before the place.
  The chip's numbers name the two depths the other way round from the game's: the game's
  "greater" is the chip's "less". Read that way, all but 59 of 1.26 million pixels
  [match a console's pictures](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Texture_shadow_comparator).
- The vector a dot-product mode reads from an earlier stage's texel is taken as
  the same at the pixel's neighbors when the texture's size is chosen
  (`graphics_lod.h`).
- In texture mode 6 the program names an earlier stage that supplies two bytes.
  The device multiplies the pair by the current stage's two by two matrix and
  adds the result to the texture coordinates. Public tests on the console's
  hardware give each byte as a signed number divided by 128, always signed.
  The port treats a byte as signed only when the color sign selects it, and
  the game sets that sign for every such pair. For a point sample with
  that sign the displacement [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Texture_signed_component_tests)
  in `BumpEnvDecode`. The matrix suggests that the
  water uses this mode, but the game's code does not prove it.
- The depth clip control's value 0x10 keeps pixels outside the z range.
  With depth on w it removes the far cut but leaves the near cut in place.
  Either way, the stored depth stops at the ends of the 24-bit range.
  Values 0, 1 and 0x11 keep the cuts. The sky needs 0x10 because its model
  lies far past the far plane.
  On z, keeping pixels past the far plane with 0x10 and cutting them with 0
  [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Depth_Clamp)
  in `huge_z_vertex`. That test shows which pixels survive, not their stored depths.
- For an enabled sampler, if a texture coordinate is infinite or NaN at any corner,
  `port_fix_stage_coordinates` replaces that component at all three corners. It uses a position far before
  the first texel, or 1 if the bad component is the divisor. The texture's
  address mode then applies as usual. For an object's shadow the white border
  keeps the floor underneath from turning black.
  Reading the border color outside a flat texture
  [matches a console's picture](https://github.com/abaire/nxdk_pgraph_tests_golden_results/tree/main/results/Texture_border)
  in the outer squares of the 2D test. Its coordinates are finite.

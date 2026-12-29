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
A triangle covers a pixel if its centre lies inside. A centre exactly on an edge
counts only if that edge is the triangle's top or left edge. Two triangles sharing
an edge therefore draw each pixel along it once.

**Cuts.** Each is made once, before either path draws, with the new corner always worked
from the same end of an edge, so that triangles that share an edge still meet along it:

- *the near plane*, for draws with the depth on w; a pixel is then tested a 1024th
  before the plane, since a pixel on the cut can come out a last step short of it;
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
z. Both paths work out one depth plane per triangle in the same order, including
the depth bias. For a z test the device adds the depth offset to the plane.
For a w test it adds the offset to each pixel's w, as for a mark on a wall.

**Textures.** The formats of the game's own table, swizzled and in rows, palettes and
compressed blocks, cube maps, volumes, the depth buffer and the shadow maps read as
textures, and pairs of signed bytes for the water. The colour sign holds for every
format but a depth: each part it names is its byte as a signed number, twice the value
over 255, also a part the format does not hold (which is 255, so -1 over 127.5;
`port_sampler_signs`), as public tests on the console's hardware read it. The game sets
it for the water's ripples, a pair, and for the compressed texture in their place while
a level is new and its picture still black. A texture of the wrong kind for a stage's mode is
still read: a cube map where a flat texture is asked for gives its first face, a flat
one on a cube stage is every face, a volume gives its first slice.

**Several reads along a slant.** A floor seen at a low angle shrinks much more along one
way of the screen than along the other, and one read, from the level that suits the
greater shrink, blurs it. For flat textures with its smoothest filter the game allows
up to four reads per pixel. Measure how far the texture coordinates move across one
pixel horizontally and vertically. If neither distance exceeds one texel, one read
suffices. Otherwise divide the longer distance by the shorter and round up, stopping
at the allowed number of reads. Space them evenly along the longer direction and
average the results. The level of detail uses the shorter distance or the longer
divided by the allowed number of reads, whichever is greater (`port_spread_of`).

**The pixel programs** are the game's register combiner words: up to eight stages and a
final one. Constants come from the program's own record or from render states set after
it, and the later wins; the game uses both ways.

**Points and lines** become two triangles each, never culled. **The two sides of a
triangle** may have colours of their own, as the game's plants do.

## The stipple pattern: which bit goes with which pixel

The game fades an object in or out through a pattern of 32 words, not with a
blend. For a pixel at a column and a row of the target, counted from the
target's first pixel in memory whatever the viewport is:

    drawn = (pattern[row & 31] << (column & 31)) & 0x80000000

A hole is left out before the alpha, stencil and depth tests, so it changes no
stencil and counts in no visibility test. The pattern is the one set when the
draw is made.

The game's code says that words are rows and a 1 is drawn (`stipple_patterns_build`,
`stipple_pattern_for_opacity`), not which end is column 0: open drivers for related chips
put the leftmost column at the highest bit.

## The visibility tests

The game asks how many pixels of a small draw pass their tests, for the brightness
of its lens flares and for whether its water is drawn at all, and reads the answer
two frames later. The software path counts as it draws. Vulkan puts a query
round the draw if the card can give an exact count. Otherwise the software path
draws it. A read normally waits only for that test's work to finish.
[When frames are skipped](measuring.md#one-frame-in-n-drawn) the answer may be an earlier count.

## Choices the game's code does not settle

Both paths follow the same choice.

- A quad is two triangles over its first corner's diagonal.
- A line is a rectangle, its ends square to it, as wide as the width times
  (long + short / 2) / length, for its extents along its longer and shorter axis:
  the rule public pictures of the console's lines follow (`port_line_triangles`)
  but for one or two pixels in a thousand. A width finer than an eighth
  of a pixel is kept as it is. A point is a square, 63.875 pixels at most, with
  the pixels whose centres lie on its edges when it is larger than a pixel (one
  of a pixel: on the top and left ones), as the console's are.
- A colour byte exactly half-way between two goes to the lower.
- The depth offset is the offset plus the slope times the depth's largest
  change across a pixel, in steps of the depth word; on w the offset alone.
- The pass that draws a light's depth map sets the multisample mode to 2
  (`shadow_map_states_begin`). That mode counts for the back buffer only, and the map is
  already the target, so the map gets one sample a texel, on the console too.
- The flicker filter and the soft display filter the game sets are taken for the
  television signal's, not the picture's: they are kept and not drawn.
- Frame buffers of an old size live until the device goes or a buffer of that
  size is made again, as the game keeps views of them.
- Nothing is ever busy for the game, fences are a growing number, and a
  callback that the game puts between its draws runs at once.
- Visibility test indices run from 0 to 2,047. The device refuses 2,048 and above.
- A shadow map's compare gives 1, lit, where nothing stands before the place.
- The vector a dot-product mode reads from an earlier stage's texel is taken as
  the same at the pixel's neighbours when the texture's size is chosen
  (`graphics_lod.h`).
- Texture mode 6 pushes the coordinates by the pair of bytes of an earlier stage, which
  the program names, through the stage's two by two matrix, a signed byte over 128 as public tests
  on the console's hardware read it. That the water uses it is taken from the shape
  of the matrix, not proved. Here the byte is signed only under the colour sign,
  which the game sets on every such pair; on the console always.
- The depth bias: the game sets it for what it lays on a surface already
  drawn (a mark on a wall): 1, and 8 in one place. A step of it moves a
  triangle towards the eye by one step of the depth word and by the change of
  its depth across one pixel. The two surfaces are cut into other triangles,
  and their planes differ by about that much: with less, parts of the mark are
  hidden by the wall it lies on.
- The depth clip control's value 0x10 holds a depth outside the range at the range's end. With
  the depth on w it does so past the far plane alone, since the triangles are cut at the near
  plane. 0, 1 and 0x11 leave such a pixel out. The sky needs 0x10: its model lies far past the
  far plane.
- If a texture coordinate is infinite or NaN at any corner, `port_fix_stage_coordinates`
  replaces that component at all three corners. It uses a position far before
  the first texel, or 1 if the bad component is the divisor. The texture's
  address mode then applies as usual. For an object's shadow the white border
  keeps the floor underneath from turning black.

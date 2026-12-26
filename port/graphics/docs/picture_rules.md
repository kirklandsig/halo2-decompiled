# The rules of the picture

The two paths are compared pixel for pixel, so every rule below is one rule, and where
it is work a card would do in its own way (weighing, filtering, blending), the backend's
shaders do it step for step as the software path does.

**The vertex programs.** 136 instructions and 192 constants, as the game loads them.
Temporary 12 and the position output are one place. A scalar result goes to temporary 1
when the instruction has a vector operation too. Nothing times anything is nothing, an
infinity too. A fog factor that is no finite number becomes 1 for plus infinity and 0
else, because the two paths would draw it differently.

Of a power of two or a logarithm the programs mostly take the exponent alone, and that
is in the number's own bits: four corners at once, with no call of the C library. The
game's invisible figures have three of them at every corner, mostly the logarithm of 0
and two to that power. By the library they made a corner seven times as dear, as the
part nobody takes, minus infinity less itself, had the block run a second time
(`port_row_exponent`; the notes count the blocks run again).

**Coverage.** Corners are taken to 1/256 of a pixel; a pixel is drawn when its centre
lies inside, an edge's own by the top-left rule. The card is given each corner on that
same step.

**Cuts.** Each is made once, before either path draws, with the new corner always worked
from the same end of an edge, so that triangles that share an edge still meet along it:

- *the near plane*, for draws with the depth on w; a pixel is then tested a 1024th
  before the plane, since a pixel on the cut can come out a last step short of it;
- *the depth range*, for draws with the depth on z when the game asks for it (its light
  passes): without it casters behind the light are drawn through infinity and fill the
  shadow map;
- *the eye's plane* (`PORT_EYE_NEAR`), for draws with no depth test; a triangle with a
  corner that is no finite number is left out;
- *the guard lines*, 2,047 pixels out: a card cuts there in its own way, and the
  software path's steps cannot hold corners much further out.

**Weighing.** Colours, coordinates and fog go through 1/w where a triangle's corners
differ in w, and evenly on the screen where they do not. The level of detail is one
number a triangle and stage in the second case, one at each pixel in the first.

**Depth.** The word holds 24 bits of depth above 8 of stencil. The game's 3D draws test
w itself (it scales its projection so that w is in depth steps); its light passes test
z. Either way the depth comes from one plane a triangle, worked in the same order by
both paths, with the depth bias in it; the depth offset is in the plane on z and moves
each pixel's w on w (marks on surfaces).

**Textures.** The formats of the game's own table, swizzled and in rows, palettes and
compressed blocks, cube maps, volumes, the depth buffer and the shadow maps read as
textures, and pairs of signed bytes for the water. The colour sign holds for every
format but a depth: each part it names is its byte as a signed number, twice the value
over 255, also a part the format does not hold (which is 255, so -1 over 127.5;
`port_sampler_signs`), as public tests on the console's hardware read it. The game sets
it for the water's ripples, a pair, and for the compressed texture in their place while
a level is new and its picture still black. A texture coordinate that is no number is a
place far off the texture (the vertex program of the objects' shadows can give such
numbers, `object_shadow_render`). A texture of the wrong kind for a stage's mode is
still read: a cube map where a flat texture is asked for gives its first face, a flat
one on a cube stage is every face, a volume gives its first slice.

**Several reads along a slant.** A floor seen at a low angle shrinks much more along one
way of the screen than along the other, and one read, from the level that suits the
greater shrink, blurs it. For flat textures with its smoothest filter the game allows up
to four reads a pixel: as many as the longer change of the place is times the shorter
one, rounded up, laid evenly along the longer, each from the level that suits the
shorter, and the pixel gets their mean. Both paths take the same number
(`port_sampler_spread`).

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
`opacity_mask_for_value`), not which end is column 0: open drivers for related chips
put the leftmost column at the highest bit.

## The visibility tests

The game asks how many pixels of a small draw pass their tests, for the brightness
of its lens flares and for whether its water is drawn at all, and reads the answer
two frames later. The software path counts as it draws; the backend puts a query
round the draw, and a read waits for the commands that hold it alone.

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
  (`shadow_map_states_begin`), but the map's size, its viewport and the numbers it is
  read with are those of 512 by 512 texels, so it gets one sample a texel.
  Whether the console took the offset's slope across one or more is not known.
- The flicker filter and the soft display filter the game sets are taken for the
  television signal's, not the picture's: they are kept and not drawn.
- Frame buffers of an old size live until the device goes or a buffer of that
  size is made again, as the game keeps views of them.
- Nothing is ever busy for the game, fences are a growing number, and a
  callback runs at once.
- A visibility test's index above the table's 2,048 is refused.
- A shadow map's compare gives 1, lit, where nothing stands before the place.
- The vector a dot-product mode reads from an earlier stage's texel is taken as
  the same at the pixel's neighbours when the texture's size is chosen
  (`graphics_lod.h`).
- Texture mode 6 pushes the coordinates by the pair of bytes of the stage before
  it through the stage's two by two matrix, a signed byte over 128 as public tests
  on the console's hardware read it. That the water uses it is taken from the shape
  of the matrix, not proved. Here the byte is signed only under the colour sign,
  which the game sets on every such pair; on the console always.
- The depth bias: the game sets it for what it lays on a surface already
  drawn (a mark on a wall): 1, and 8 in one place. A step of it moves a
  triangle towards the eye by one step of the depth word and by the change of
  its depth across one pixel. The two surfaces are cut into other triangles,
  and their planes differ by about that much: with less, parts of the mark are
  hidden by the wall it lies on.
- The depth clip control's lowest bit cuts at the depth range. Its value 0x10 holds a depth
  outside the range at the range's end; 0 and 1 leave such a pixel out. The sky needs the first: its
  model lies far past the far plane.
- A coordinate that is no number is a place far before the texture's
  first texel, for the whole triangle, and its divisor is 1. So the address
  mode answers as for any place out there: with the border's colour, or the
  edge's texel. A light without a distance gives such coordinates, and the
  floor under an object would be black without the rule.

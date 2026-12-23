<!-- port/graphics: notes for the port's graphics device: the headless
     device (the default) and the Vulkan drawing backend behind a switch;
     what each is, how they are built and tested, how the game's objects
     find the device, its memory, the frame's pixels, the first geometry
     (the vertex stage, the triangles, the pipeline), the pixel stage
     (textures, the pixel program, the blend; in software and on the
     backend), the draws from vertex
     streams, the choices made where the game's code shows no value, and
     what the game writes into the push buffer itself. -->

# The port's graphics: the headless device and the Vulkan backend

`port/graphics/` is native code behind every graphics call the game makes:
91 names (85 calls and 6 data words) that the game's objects reference,
from creating the device to presenting a frame. By default it is a
**headless** device: it answers each call as a working device with no
screen would, so the game's start-up and frames run. Since round 334 it
does the clear in the target's own memory, and since round 335 the depth
and stencil buffer's clear and the first geometry: the game's immediate
primitives and the push words it writes itself go through the game's own
vertex programs (run on the host's processor) and are drawn as
triangles in the vertex colours by a software rasteriser, so the back
buffer holds what a working device would show for them. Since round 336
the rasteriser has a pixel stage: the textures on the four stages, the
game's pixel programs (the register combiners), the alpha test, the
blend and the cull mode, so the loading text is drawn in the game's
font and the title screen in its pictures; and the draws from vertex
streams read the game's vertex buffers, with the depth test the game's
3D draws set.
Each call is in its own function with what its callers rely on written
above it, so the drawing backend can replace it call by call. Every call
is written from what the game's own callers pass, test and read back;
none is written from the console's library.

With `HALO2_PORT_GRAPHICS=vulkan` the **Vulkan drawing backend** is on
(below): the clears are done on images the backend keeps off screen (a
colour image per target, a depth and stencil image), the triangles are
drawn by a pipeline whose two shaders are SPIR-V words the port writes
itself, and the pixels the game writes into the back buffer itself are
copied into the image. Since round 338 it draws the pixel stage too: the
textures as host images, the game's pixel programs as host shaders, the
blend and the depth and stencil tests as pipeline state, the constants in
a uniform buffer per draw; in the title's first 30 s every draw is the
backend's. The headless device is its reference: with
`HALO2_PORT_GRAPHICS_CHECK` both run side by side and every frame is
compared. Without the switch nothing of Vulkan is loaded or touched. No
window is opened: the frames go to a file when one is asked for.

Since round 339 both paths read a texture's mip levels (one level of
detail per triangle, the same number in both), run fog (the vertex
program's fog output as the fog register's factor), and work out a
pixel's depth from one plane per triangle in the same steps; and the
backend reads a texture under any border colour. Since round 340 the
level of detail is worked out at each pixel where a triangle goes into
the depth, in the same steps in both paths, and the game's visibility
tests count the pixels their draws pass (the backend through occlusion
queries). Since round 341 cube maps and the textures read through the
dot-product modes take their level at each pixel too (one piece of code
compiled for both paths, `graphics_lod.h`), a cube map on a stage whose
mode reads a flat texture is read as its first face, a triangle with a
corner far outside the window is cut at guard lines for both paths (so
the host device cuts none its own way), a pixel's depth is tested a
1024th before the near plane's cut in both paths, the check notes what
the software path decided on a close call where a depth is left apart,
and the video memory is mapped through port/runtime's two calls for one
block at two addresses, on Linux and on Windows.

Since round 342 the backend's fragment shaders read textures as the
software path does: each texel is fetched whole and the shader filters,
addresses and gives the border colour itself, in the software path's
steps (one sampler for every draw, which the host device reads nothing
through); and where the host device has 64-bit floats in its shaders,
the shader weighs each pixel's colours, texture coordinates and fog
factor itself from the triangle's three corners, in the software
rasteriser's steps (the edges on its 1/256 step, the shares through 1/w);
and where the host device reads its colour attachment in the order the
pixels are drawn (the public rasterization order attachment access
extension), the shader blends the pixel with the target's itself, in
the software path's steps, instead of the host device's blend unit,
which rounds in its own. With the first two, every pixel the two paths
left apart in the title's first 30 s was a blended one; with the third
too, `pixel_test.cpp`'s blended frames are the same pixel for pixel.

Since round 343 the backend drops its image of any memory the game hands
on (its page-protection calls, which port/runtime passes to the device
through `port_host_physical_protect_call`) without copying the image
back, so a render surface the game lent from its texture cache's memory
is no longer written over what the game puts there next (the next
level's tag block: stop 13 of lane 7's runs); the first geometry's plain
triangles go through the pixel stage's shaders too, so `draw_test.cpp`'s
fifth frame is the same pixel for pixel; the shaders weigh each pixel
in the software rasteriser's steps on any host device, with the edges
in pairs of 32-bit integers instead of 64-bit floats; the test runs a
fourth Vulkan way, with the host device's blend unit, as a host without
ordered reads of its colour attachment has it; and both paths draw
lines (each a parallelogram of two triangles) and points (each a square,
the program's point size across, with the game's point sprite
coordinates on stage 3).

Since round 344 the device draws into the game's own depth surface
(format 0x2e, the level's shadow map) and reads it back as a texture
through the shadow compare, in both paths (the backend's shaders
compare each texel as the software path does); a volume on a stage whose mode reads a cube map is
read as its first slice on every face; and the notes list, by number,
the texture modes and formats the pixel stage does not read yet. The
whole game's runs now reach the second level (lane 7's two stand-ins,
below), where the image drop of round 343 is shown in the game: no run
with it stopped at stop 13.

Since round 345 the light passes that draw the casters into the shadow
map are drawn under the depth state the game sets for them: with the
depth test on z and the depth clip control's lowest bit set, each
triangle is cut at the depth range before the division, which also
leaves out its parts at or behind the eye (the second level's maps had
been filled by casters reaching behind the light, drawn through
infinity), and the casters' depth moves by the game's offset and slope.

Since round 346 the backend draws those casters itself, in a render pass
of the depth buffer's image alone (no colour is written, so the colour
target lying over the depth no longer matters), and every draw on z
takes its depth from the same plane in both paths (the window z's plane
through the corners, the offset in it), so the two agree word for word;
in the whole game no draw is left to the software path. A draw with no
depth test has its triangles with a corner of no finite place left out
and the rest cut at the eye's plane, for both paths: the runs
had 2.6 million such triangles in 600 s, all from the second level's
start on, every one with a corner whose w is no number or infinite. And the device draws into a swizzled
32-bit render target (`function_14850`'s 64 x 64 textures), in rows, by the
software path. (The section on the casters on the backend, below.)

Since round 347 the triangles of no finite place are traced to their
source: they are the game's object shadow pass (`function_32350`), drawn
from the second level's start on, and their corners are no number
because the game source's light frame (`g_light_frame_storage`) had no
starting values then, its radius 0, which the pass multiplies its near
and far distances by. That was the game source's to set, not the
device's, and the source gives retail's values since (lane 5's round
350): with a scratch radius of 1.0 (never in the tree) every vertex
of the pass was finite (14.7 million in a check run of 2,400 s) and the
two paths agreed on every frame and depth buffer with the shadows drawn.
The same round found why every run's view of the second level was one
still, close view: the game source's limits for the first-person
camera's field of view had no starting values either (they have them
since batch 669), so the level was
drawn through a view under one degree across; with scratch limits the
level's own first view is drawn (with both scratch values a check run
compared 2,119 frames and 1,655 depth buffers, 0 differed). The notes list the
swizzled targets drawn by their shape. (The sections on the object
shadow pass and on the first-person view, below.)

Since round 348 the backend draws and clears a swizzled 32-bit target
itself, on an image of its own that holds the level in rows: its pixels
are unswizzled on their way from the memory and swizzled on their way
back, and a later draw that reads the level as its swizzled texture
reads that image, so the pixels need not come to the memory at all
between the draws and the read. The software path still works on a copy
in rows for a draw the backend does not take and as the check's twin,
and the check compares the backend's image of each swizzled target with
the memory at every presented frame. The same round read retail's
executable for the two sets of values round 347 found missing: retail's
image holds the light frame's starting bytes (its radius 1.0 among
them; no retail function writes the radius), and two of retail's
start-up initialisers store the first-person limits (1 and 110
degrees); the values round 347 measured with are retail's. (The
sections on the swizzled target on the backend, the object shadow pass
and the first-person view, below.)

Since round 349 the device measures where a frame's time goes
(`graphics_time.c`): the drawing thread's time split into the device's
parts, the waits for the host device by the part that asked, and what
the backend recorded, in the frame file's notes and, with
`HALO2_PORT_GRAPHICS_TIMES`, a row per presented frame. On the second
level, run with the software Vulkan device on a loaded host, four fifths
of a frame was the wait for the host device, and the counts showed a
render pass begun and ended for every draw, each loading and storing
the whole target on that device. A draw's pass now stays open for the
next draw into the same target: side by side, the second level went
from 0.41 to 1.49 frames a second and the title menus from 2.58 to
6.10; the backend's rings are larger (fewer flushes a frame) and the
hash works four lanes at once (the section on where a frame's time
goes, below). The same round made Swap flip the back and front
buffers' memory, as the game's code shows the console does (the
choices, below).

Since round 350 the device hands each presented frame to the port's
window (`port/window`, lane 8's), which is off unless `HALO2_PORT_WINDOW`
is 1: without the switch the call does nothing more than ask, and no
window library is loaded. And on the Vulkan backend the present gives
the frame's commands to the host device without waiting for them: the
next frame is recorded into a second command buffer while the host
device works on the first, and only what needs the device finished (a
copy back to the memory, a read of the image for the frame file, a ring
full, a visibility result) waits; with the window on, the present's own
commands copy the frame into host memory for it, and the window gets
every frame in order, a frame behind while presents go without a wait,
never waiting for the frame just given (the section on the window and
the present without a wait, below).

Since round 351 the backend keeps an image for each shape of target over
a block of memory the game draws on in several shapes, and what one
target drew goes on to the next on the host device, through a buffer
that stands for the console's memory; and a target read as a texture by
a draw into it is copied on the host device. On the second level the
waits for the host device went from five a frame to one, and side by
side it runs 12 to 28% faster. Behind a switch the backend's rings have
a part for each command buffer, so a part used up in the middle of a
frame hands the commands on without waiting for the host device (no
gain measured on the round's software host device, so off by default).
The frame file is written by a
thread of its own, from pixels the present's own commands copied, so a
frame no longer waits for the file. And `graphics_time.c` keeps its
measured thread without a thread-local variable, which the port's
Windows build could not provide (the section on targets that share
memory, the rings in parts and the frame file, below).

Since round 352 the vertex stage decodes each instruction once and
fetches only the operands it reads, and a draw through indices runs
each index's vertex once; the depth buffer read as a colour texture is
turned into the console's words on the host device, with no wait; and
a texture's bytes are compared at each draw with a copy kept from its
last filling, in place of their hash (the section on round 352,
below).

Since round 353 a clear of some channels (the game clears the back
buffer's alpha alone) is drawn on the host device through the drawing
pipeline of those channels, and a shadow map read through the shadow
compare has its raw depths made from the depth image on the host
device, kept while the image is unchanged, and a depth image another
target comes over has its words carried on the host device: none of
them brings an image to the memory with a wait any more. The notes list the copies back left by
kind. The title menus' frames were checked one by one (each holds the
scene since round 349's flip), and the frame file can be written at
every frame (the section on round 353, below).

Since round 354 the corners' buffer holds a pixel stage triangle in 160
floats, not 288: its three corners of 32 floats each, then a record of
the triangle's own numbers, written once (before, every corner carried
them). The vertex shader takes no vertex inputs: it reads its corner and
its triangle's record from the buffer by the vertex's own number. The
fragment shaders take one over the triangle's area and one over each
corner's w as the software path works them out, once a triangle, where
they worked them out again at every pixel. The device waits for the
software path's queued draws (`port_raster_finish`, lane 2's) before
anything reads or writes memory such a draw may still write, and
`graphics.h` declares the rest of the plan's calls. The vertex programs' steps
that take a whole number (the indexed constant's address, exp and log)
use `port_floorf` (`graphics.h`), the software path's floor without the
C library's call, with floorf's own results (the section on round 354,
below).

Since round 355 a shader that works out its own depth tests it early,
before its weighing and its texture reads: it reads the depth buffer's
stored word at its pixel (an input attachment read in the order the
pixels are drawn) and leaves out a pixel that is sure to fail the
draw's depth test, which the host device's own test after it fails as
well, so no pixel changes. The pixel shaders also have lane 2's four
speed changes of its round 240 (a wide edge to a float in six steps,
the texel bytes' conversion behind a branch, the corners read four
floats at a time, short paths for wrap and clamp). The section on round
355, below.

Since round 356 the test checks the frame file without a number as the
frame its notes name, so a loaded host cannot fail it by timing. Every
frame a test can leave there is known (step 27). The section on round
356, below.

Since round 357 every test passes with lane 2's draw queue on
(`HALO2_PORT_RASTER_QUEUE`, its round 242): the test hooks wait for the
queued draws, and the pixel test waits before it writes a texture again,
as the game does. The Vulkan backend compares a texture's bytes with its
kept copy once in each of the memory's epochs, not at every draw (on map
C that was about 2,000 compares and 173 MB a frame). The epoch moves on
wherever the game or the device may change the memory. It searches its
shapes and pipelines by each key's hash first. The parts of a frame's
time are timed only when something reads them. A draw from the vertex
streams runs its vertices four at once through the vertex stage, each
the same bit for bit as one vertex alone. The section on round 357,
below.

Since round 358 a draw from the vertex streams works out where each
attribute is once, not at every vertex. The four-lane vertex stage does
its reciprocals and square roots on all four lanes at once, reads a
constant once for all four lanes and writes each vertex's result
straight from the lanes. Its dot products keep the same NaN as one
vertex alone. A new host test runs random vertex programs through the
stage, four at once and one at a time, against the words' interpreter
(step 31). The section on round 358, below.

Since round 359 the Vulkan backend can work out a triangle's level of
detail only on the stages that stay flat across it
(`HALO2_PORT_VULKAN_FLAT_LODS=1`). A stage whose level the shader works
out at each pixel then gets -1, and its logarithm is taken only where
the count of triangles past level 0 still needs it, so the count stays
the same. On map C that took more of the main thread than the old way,
which stays the default. The pixel test checks the new way against the
old on Vulkan, and a new host test does so on random triangles (step 32).
The pixel stage's shaders take a float to a whole number in whole-number
steps on its bits, where the host device made each such conversion a
pixel at a time; the numbers are the same as the software path's. The
section on round 359, below.

Since round 360, on llvmpipe, the pixel stage's shaders read the
triangle's flat numbers (its place in the corners' buffer among them)
from their subgroup's first lane, so the host device reads the corners
once for all its lanes where it gathered them lane by lane; on map C
that cut the host device's time a frame by 17 to 21% in three pairs of
runs (`HALO2_PORT_VULKAN_FIRST_LANE=0`: each lane's own, as before). With
`HALO2_PORT_VULKAN_TEXTURE_BYTES=1` the backend also makes a texture's
image of bytes, a quarter of the four floats, wherever each channel of
every texel is a whole number over that channel's divisor (255, 63, 31
or 15), which every format the game's bitmaps use gives. The shaders
take each whole number back and divide it as the software path does,
so every texel's value is the same. It is off by default: llvmpipe reads
a byte texel through a gather instruction, and in four pairs of runs on
map C the images of bytes changed the host device's time a frame by
-3.5% to +13.2%. The pixel test has a frame of every such format, read
through both filters, and runs once with each switch turned the other
way (step 33). Since round 372 such textures have images of fours instead
(below), unless that switch is at 1.

Since round 361 the first lane also needs the device's subgroup
properties to give the basic and ballot operations in the fragment
stage; the notes give the subgroup's lanes. Every run of the test
outside the check must draw its own path's plain frames exactly (step
34). On the main thread the device no longer copies a triangle's
level-of-detail planes, the stream reads' float attributes, a cut's
triangles back into the draw's list, or the triangles the near plane
would keep as they are through the C library (three-quarters of its
calls on map C, about 29 MB a frame), each giving the same bytes. The
main thread's time a frame did not fall with them at the load measured.
The section on
rounds 360 and 361, below.

Since round 362 a resource's busy test moves the memory's epoch for the
tested texture's or surface's own memory alone: the Vulkan backend
compares again only the kept textures over that memory, widened to whole
pages (`HALO2_PORT_VULKAN_BUSY_OWN=0`: the whole epoch at every busy
test, as before; `2`: the geometry cache's vertex words' headers on
their first page too). On map C that leaves the epoch 1.3 moves a frame
where it had 47, and on maps A and B 55 to 60 where it had 160 to 266
(about 1.1 with `2`). The textures' compares a frame did not fall: the
present moves the epoch once a frame, and every texture a frame draws is
compared once after it whatever the busy tests do. The pixel test has a
busy test, a write and the draws after it (step 35). The section on
round 362, below.

Since round 364 the device takes lane 2's round 250 calls into the
software path's queue (eight changes lane 2 measured and held for this
device): a software clear is handed to the queue and set band by band
between the draws queued before and after it; a busy test of a
texture's or a surface's own memory waits only for the queued draws on
that memory; the present no longer waits for the queued draws (the
frame file waits when it takes a frame, and the window gets a copy of
the frame made in the queue's order, shown a frame behind the present,
as on the Vulkan path); the device hears the game hand memory on (the
runtime's page-protection call) on both paths, not only with the
backend on, and has the queued draws on that memory drawn first; and the
Vulkan backend asks for a triangle's three corners' steps in one call.
While lane 2's round 250 was on its branch alone, weak stand-ins in
`graphics_target.c` answered for its new calls (no clear and no copy
queued, a wait for every queued draw where one memory's would do, the
corners' steps as six calls); both rounds reached main together with
port pull request 23, and round 365 took the stand-ins out. The four
pixel-stage calls `graphics_raster.c` declared itself
are declared in `graphics.h`. Two cuts of the Vulkan backend's work a
triangle and a draw on the main thread, each exact: a triangle weighed
through 1/w takes its corners' places on the rasteriser's step from the
steps the three-corner call already rounded (where it rounded each
corner twice), and the texture table's entry for a texture is found
through a hint where the table was searched before
(`HALO2_PORT_VULKAN_TEXTURE_HINT`: `0` the search alone, as before;
`check` both, compared). On both paths a draw from the vertex streams
divides an attribute's bytes, shorts or packed parts four at a time (one
SSE division in place of one a part, the same floats; the stream plan's
check compares them with the reads of before round 358). The tests:
step 37. The section on round 364, below.

Since round 365 the weak stand-ins for lane 2's calls are gone (lane 2's
round 250 is on main with round 364), and four costs of the main thread
on map C on Vulkan are cut, each exact: the pixel stage's descriptor sets
are kept, one for each uniform slot, where the host device mapped and
unmapped a page for a set at every draw
(`HALO2_PORT_VULKAN_SETS_KEPT=0`: a set a draw, as before); the window's
answer within a long frame, which reads the clock and takes the window's
lock, is asked from the draws only while a window is wanted; a draw
records only the state commands (the pipeline, the viewport and scissor,
the blend colour and the stencil's) that change what its command buffer
holds (`HALO2_PORT_VULKAN_STATE_KEPT=0`: every one at every draw, as
before); and the vertex stage runs up to 16 vertices at once, each step taken out of the
program once for four groups of four (`HALO2_PORT_VERTEX_BLOCK`: a
block's vertices, a multiple of four from 4 to 16; `0`, one group, as
before). The tests: step 38. The section on round 365, below.

Since round 366 the vertex stage runs a block in rows: each part of
each register of the block is a row of host registers, one for each
group of four. Each step of the selected program is planned once (where
each operand's parts lie, its sign, the parts each write takes) and run
on every group with its operands read where they lie, where round 365's
runner chose each operand's source by its kind and copied its parts by
the swizzle again for every group (`HALO2_PORT_VERTEX_ROWS=0`: round
365's runner). Every vertex is the same bit for bit, its NaNs too. On
map C on Vulkan the runner fell from 25.1% to 15.0% of the main thread
(8.9 to 4.7 ms of processor time a frame). The record of a draw on
Vulkan no longer clears the levels' planes it writes anyway, works out
the depth plane only where the levels' planes do not give it, and takes
one over each corner's w and one over the area from one division; the
texture levels' walk stops at the level asked for. Their bytes are the
same. The tests: step 39. The section on round 366, below.

Since round 367 the Vulkan backend's record of a draw makes a triangle's
planes of the coordinates over w for the stages a shader reads them on
alone (those a cube map or a dot-product read needs, and the flat stages
worked out at each pixel), with lane 2's four-lane steps in the same
order, where lane 2's call made all four stages' whenever it made any; the
draw's stages are worked out once a draw, not at every triangle, the
record takes the stages made alone, and a draw with no stage on works out
no texture planes or levels (`HALO2_PORT_VULKAN_RECORD_PLANES`: `0` lane
2's call as before, `check` both, compared). The frames are the same, bit
for bit. The tests: step 40. The section on round 367, below.

Since round 368 a triangle weighed through 1/w (nearly every one of a
level's) has its three corners and its record written in one pass from
the processor's SSE registers into the corners' buffer, with no copy on
the way (`HALO2_PORT_VULKAN_RECORD_WIDE`: `0` one number at a time as
before, `check` both, compared), and a block of vertices drawn from the
streams has its attributes read four vertices at a time straight into
the vertex stage's rows, only those the program reads
(`HALO2_PORT_STREAM_ROWS`: `0` a vertex at a time as before, `check`
both, compared). And each vertex program is written
once as the host's own instructions for its plan in rows, kept by the
program's words (`HALO2_PORT_VERTEX_CODE`: `0` the loops over the plan as
before, `check` both, compared; the Windows image too, since round 370).
Every number is the same, bit for bit. The tests: step 41. The section on round 368, below.

Since round 369 the headless device no longer stops its thread for every
queued draw at three of its steps, which go into the software path's
queue in the draws' order instead (lane 2's calls of its round 254 and
250): a visibility test's draw, whose count comes when the draw is drawn
and is whole when the game reads the result; the copy of a swizzled
target into rows and the copy back (`HALO2_PORT_SWIZZLED_QUEUE`: `0` the
device's own after a wait each, `check` both, compared, `open` the copy
back alone the device's own, for a test); and the frame the frame
file's writer takes (`HALO2_PORT_FRAME_FILE_QUEUE`: `0` the memory after
a wait, as before, `check` the queued copy compared with the memory
after a wait). The Vulkan backend's paths are as they were. In the vertex programs' code a constant read through the address
register is the host's own instructions too, where round 368 called out
for it (`HALO2_PORT_VERTEX_INDEXED`: `0` the call), and the two runners
of one vertex (the words' interpreter and the steps') name the first
operand of every product and sum, so the NaN they keep no longer depends
on how the device is built. The vertex rows' starting values are filled
a whole row at a time, which the compiler writes in line: before, each
was a call of the C library's fill, 46,000 of them a frame on map C.
Every pixel and every number is the same. The tests: step 42. The
section on round 369, below.

Since round 370 a lock, and a busy test of the geometry cache's vertex
memory, wait on the software path for the queued draws on that memory
alone (`HALO2_PORT_RESOURCE_WAITS`: `0` every queued draw, as before,
`check` both, compared); the notes say which of the device's steps still
wait for every queued draw, how often and for how long. The address
register's floor is taken once, where a vertex program writes the
register, and the Windows image runs the programs' code as the Linux one
does. A triangle that lies outside the draw's rectangle is left out
before either path sees it, and a draw with no other is not made
(`HALO2_PORT_OUTSIDE`: `0` every triangle drawn, as before). Every pixel
and every number is the same. The tests: steps 43 and 44. The section on
round 370, below.

Since round 371 a long run nobody watches can leave most of its frames
undrawn: `HALO2_PORT_DRAW_FRAMES=10s` draws one frame every 10 seconds,
a whole number N one frame in N, and the game runs on between them at
its own pace (off unless asked for). Its visibility tests then no longer
wait for the host device (`HALO2_PORT_VISIBILITY_WAIT`: `0` they never
wait, `1` they always do). And on the Vulkan backend draws next to each
other with the same state go to the host device as one
(`HALO2_PORT_VULKAN_MERGE`: `0` each its own, as before); every pixel is
the same. The tests: steps 45 and 46. The section on round 371, below.

Since round 372 the Vulkan backend waits for no more than it needs in two
places where it had the host device finish everything it was given: the
read of a visibility test's count waits for the test's own commands
alone, and a texture let go to make room for another for the draws that
read it alone, which are nearly always finished. Every count is still the
test's own. The pixel stage's shaders hold what a draw settles of its
texture reads (the filters, the address modes, the kind of image) as
constants, where they read it from the uniform buffer at every pixel
(`HALO2_PORT_VULKAN_FIXED_STATE`: `0` as before). A texture's image is one
of fours wherever its channels are whole numbers over their divisors: each
texel holds its own four bytes and its three neighbours', so that a
filtered read fetches once where it fetched four times
(`HALO2_PORT_VULKAN_TEXTURE_FOURS`: `0` four floats a texel, as before).
Every pixel is the same. On map C the host's drawing threads take 37% less
processor time a frame for it. The notes say what each wait for
everything was for. The tests: steps 47 to 49. The section on round 372,
below.

Since round 373 a draw goes through the game's 32 by 32 stipple pattern on
the Vulkan backend: the pixels the pattern leaves out are not drawn, as an
object fades in or out. (The software path's part is lane 2's.) A draw no
cut touches goes to the backend as its vertices and its triangles' places
among them, and is no longer written out as triangles of 348 bytes that the
backend reads again (`HALO2_PORT_PLACES`: `0` written out, as before,
`check` both, compared). And the shapes a run draws with are kept in a file, so that the next run makes them
on a thread of its own while the game starts, not at the draw that first
needs each (`HALO2_PORT_SHAPES`: a file's name; `0` no list; unset,
`shapes.bin` in the port's own folder where that folder is there already.
`HALO2_PORT_SHAPES_WAIT=1`: the first draw waits for the whole list, for
tests). The vertical blank's rate is read at every blank, and the memory of
the frame buffers before a reset is given back. The tests: steps 50 to 53.
The section on round 373, below.

Since round 374 the faults lane 1's review found in the Vulkan backend are
mended: most of them a player meets on a real card, a full one or a lost
one. The backend orders its passes against the commands around them, finds
a newer image under any byte of a texture, and lets textures go and tries
again where memory runs out. It keeps 1,024 textures, where the fourth
level read more than the 256 it had
(`HALO2_PORT_VULKAN_TEXTURE_ROOM`: how many). It has the alpha kill and the
final sum of lane 2's round 260, and its draws by places take that round's
steps. With fewer frames drawn, a picture the game makes at a cut and reads
in the next frames is drawn all the same. The tests: steps 45 and 54. The
section on round 374, below.

Since round 375 the constants the game sets for a pixel program as render
states reach the program (lane 7's mend for two faults of the display). A
stop in a call of the device gives the game at most a quarter of a second of
vertical blanks, not the whole stop at once. With fewer frames drawn, what a
frame left out still draws goes to the host device at its own present, and a
target the game draws anew in every frame is no longer made in all of them:
the stops of seconds in the campaign came from there. A fog factor that is
no finite number draws alike on both paths. The tests: steps 45 and 55. The
section on round 375, below.

Since round 376 a graphics card that is lost while the game runs (its driver
was updated or started again, the PC slept) no longer ends the backend: the
software path draws until the card can be opened again, which is tried at
the end of that frame and then every few seconds, and the log says what
happened (`HALO2_PORT_VULKAN_AGAIN`: `0` the software path from then on, as
before). After a time in which the program did not run at all, a PC that
slept, the game is no longer given every vertical blank of that time at
once. And the backend draws the game's water: texture mode 6, and textures
of pairs of signed bytes, by the rule of lane 2's round 261, without which
both paths read 0 there. The tests: steps 56 and 57. The section on round
376, below.

Since round 377 a level never seen before has its shapes made too: once the
game has loaded it, and before its first drawn frame, the backend works them
out from the level's own materials in the player's memory and makes them
behind the loading screen, for four seconds at most
(`HALO2_PORT_LEVEL_SHAPES`: the seconds, `0` none;
`HALO2_PORT_LEVEL_SHAPES_MOST`: how many shapes at most, unset all of them
on a graphics card and 120 where the processor draws). A pipeline not used
for long is given back, so that a run through several levels does not grow
(`HALO2_PORT_VULKAN_PIPELINES`: the most kept before those unused for 20
seconds go, unset 1,024 on a card and 240 where the processor draws (160
before round 380); after a comma other seconds; `0` keeps every one). And the counts that come round
after days (the submissions' numbers, the vertical blanks, the visibility
tests) do so without harm. The tests: steps 58 to 60. The section on round
377, below.

Since round 378 the passes the game draws with no material (the pictures of
its menus and films, the glow, the fog, the sun, the scopes) have their
shapes made too, on a computer's very first start: they are the game's own
code, so the port knows them before anything is loaded
(`HALO2_PORT_OWN_SHAPES`: `0` none of them, `1` those met in nearly every
run, `2` all; unset, all on a graphics card and `1` where the processor
draws). Where only a part of a level's shapes is made, the likeliest come
first by a better rule. And a number or an address the device cannot hold
no longer rests on what a compiler makes of it (lane 7's round 353). The
tests: steps 61 to 63. The section on round 378, below.

Since round 379 a run with fewer frames drawn shows the game's water in every
one of them. A graphics card that was lost is asked for as long as the game
runs, on a thread of its own, and the processor's own driver never takes its
place; another card does after ten seconds, until the first is back. The
backend goes on after a shortage of the card's memory, takes the next card
where one cannot be opened, and gives everything back when it is turned off
for good. The whole file of shapes is known to a level's arrival, not only
as much of it as there is room for. A plant's leaves seen from behind take
the light of that side, and the brightness curve the game sends changes the
picture that is shown (lane 13's patches). The tests: steps 64 to 68. The
section on round 379, below.

Since round 380 no wait for the graphics card is without an end: one that has
not answered for 20 seconds (`HALO2_PORT_VULKAN_WAIT`) is given up, and the
software path draws until it is open again. Where the processor draws, the
backend keeps to what a 32-bit program has room for: it notices a piece of
memory that has no addresses, answers the window's watch over them (lane 8's
round 354), lets go textures nothing has read for a while, and makes far fewer
pipelines, one for a material (`HALO2_PORT_VULKAN_OPEN_SHAPES`), handed from
one level to the next. A graphics card reads the draws' corners from its own
memory where it can (`HALO2_PORT_VULKAN_CARD_WRITES`). The tests: steps 69 to
71. The section on round 380, at the end.

The software rasteriser shares a large draw (a rectangle of 16,384 pixels
or more) between threads by rows, since round 337 (`graphics_raster.c`):
since lane 2's round 239 the draw's rows are fixed bands (four for each
thread, or as many as `HALO2_PORT_RASTER_BANDS` asks, at most 64), which
the threads take one at a time; each thread goes through every triangle
of the draw for its band's rows, with the band's own copy of the draw's
pixel state and counts and the drawing thread's floating-point
environment, so every pixel is worked as by one thread and the bytes are
the same. `HALO2_PORT_RASTER_THREADS` sets how many threads (1: the
drawing thread alone); without it, one per host processor, at most 16
(`PORT_RASTER_THREADS_AT_MOST` in `graphics_raster.c`, 16 since lane 2's
round 241; 8 before). For the queued draws, lane 2's round 251 (on main
since port pull request 24) starts one thread per host processor up to
32 (`PORT_PIPE_THREADS_AT_MOST`): 16 always at work, the others parked
until the threads at work get a processor nearly whenever they are ready
to run (`HALO2_PORT_RASTER_FOLLOW`, below; a thread count asked for puts
that many to work, up to 32). The notes count the draws shared. The test's 57
frame, notes and output files are byte-identical with 8 threads and with
1 (the test itself runs each frame test with 4 drawing threads and with
1).

Lane 2's switches for the software path (`graphics_raster.c` and
`graphics_pixel.c` are lane 2's files; read from its code). Each picks
between ways that give every pixel the same, so a frame is the same
whichever is set:
- `HALO2_PORT_PIXEL_CODE` (its round 243): unset or `1`, the pixel
  stage's combiners run as machine code made once a draw; `0`, the
  combiners interpreted, as before; `check`, both for every span, the
  bits compared, a difference counted and told on the standard error;
- `HALO2_PORT_PIXEL_SPAN_LODS` (its round 244): unset or `1`, a span's
  levels of detail worked out for its four pixels at once where a stage
  needs a level at each pixel; `0`, each pixel's as it comes; with the
  pixel plan's check the check lines also count the spans worked out at
  once and those redone pixel by pixel;
- `HALO2_PORT_RASTER_SETUP` (its round 245): unset or `1`, the triangle
  setup's new forms (a triangle's steps, texture planes and
  level-of-detail planes worked four numbers at once, the base 2
  logarithm only for the stages whose rule reads it); `0`, the forms
  before; `check`, both at every triangle and compared bit for bit, the
  old forms' numbers kept, with the counts on the standard error. The
  Vulkan backend's triangles go through the same setup, so this switch
  reaches it too;
- `HALO2_PORT_PIXEL_WRAP` (its round 245): unset or `1`, a bilinear read
  with the wrap address mode on a texture whose width or height is a
  power of two has its place folded into the texture first, so the
  reads at a tiled texture's edge go through the block reads; `0`,
  through the texel reader, as before;
- `HALO2_PORT_RASTER_BAND` (its round 246): unset or `1`, the band walk
  in its round 246 forms (the triangles' corners kept in a list once a
  draw, a band's row test as one test, the depth and stencil tests in
  line, a row's columns trimmed to those the edges keep, the parts'
  planes four at a time); `0`, the forms before; `check`, the new forms
  with the old ones worked beside them and compared, the counts on the
  standard error;
- `HALO2_PORT_PIXEL_FLAT` (its round 246): unset or `1`, a draw whose
  texture stages are all flat textures read through the plan's reads
  takes the stages' loop's flat form; `0`, the loop alone;
- `HALO2_PORT_PIXEL_LEVEL_SLOTS` (its round 246): unset or `1`, a
  stage's odd levels keep their compressed blocks' palettes and alpha
  values in slots of their own; `0`, all levels share four slots, as
  before.

Lane 2's rounds 243 to 246 are on main (all seven switches are in this
tree; checked in round 367). Lane 2's queue (`HALO2_PORT_RASTER_QUEUE`, its round 242)
is described in the section on round 354, below.

## Building and testing

    python3 port/graphics/test.py                 # build, screen, test
    python3 port/graphics/test.py --compat DIR    # with another compiler layer

`test.py` (Python 3, standard library only, run from the worktree root):

1. builds every `port/graphics/*.c` for the host (`RUNTIME_CC`: `clang
   --target=i686-linux-gnu -std=c99 -O1 -mstackrealign -msse2
   -mfpmath=sse -Iport/platform`, as port/runtime, with the floats in SSE
   registers so the rasteriser rounds in single precision); and, since
   round 341, the two files of port/runtime the device calls
   (`memory.c` for the block at two addresses, `errors.c` for the error
   word it sets), with port/runtime's own command, read out of its
   test.py: every test program links them, and they are no part of the
   name screens;
2. screens the names: every name the device defines for the game is one the
   game's source uses, and is the symbol a game object compiled with the
   platform headers references (a generated file takes the address of each
   through the game's declarations);
3. builds `device_test.cpp` the way a game object is built (the port's
   clang command, taken from `port/probe.py`'s own `command()` as
   port/library/test.py and port/link.py take it: the msvc-elf target,
   gnu++11, the fastcall default, the whole game's build, `<xtl.h>` from
   `port/platform`, at -O1), links it with the device (`-no-pie`,
   `-lpthread -ldl -lm`) and runs it;
4. counts, per name, the checks that pass; a name is done when every check
   of it passes. `build/port/graphics/summary.txt` holds the result;
5. builds the game's own `src/unknown_0158f0.cpp` (texture, cube, volume
   and palette creation, the map's palette headers, the palette lookups,
   the releases) and `src/unknown_015d00.cpp` (the push buffer room the
   game reserves itself) as game objects, links them with
   `game_graphics_test.cpp` and the device and runs that, counting its
   checks per game function. These files need the compiler layer's C
   headers (`math.h` through `globals.h`): with a layer that has none,
   test.py says it skipped them; `--compat` points it at one that has
   them;
6. builds and runs `record_test.cpp`, the push recorder's checks (below):
   words written the way each of the game's five writers writes them,
   over three frames, and the recorder's table read back;
7. builds `frame_test.cpp`, the frame's pixels (below), and runs it seven
   times: on the headless device (four drawing threads), on it with one
   drawing thread, with the Vulkan backend on (on the
   host's software Vulkan device, `llvmpipe`, unless
   `HALO2_PORT_VULKAN_DEVICE` names another), with the backend and its
   check on, with the check and the host device's blend unit
   (`HALO2_PORT_VULKAN_HOST_BLEND`, since round 343: a host device
   without ordered reads of its colour attachment, whose blended pixels
   may be a step or a few apart), each writing its fourth frame to a
   file; once more headless
   with no frame number; and once with the switch on and a device name
   no host device has, where one note must come and the headless device
   must go on with every check passing. Each run's file must hold the
   frame the test computed itself, byte for byte, and the headless, the
   one-thread and the Vulkan files must be the same bytes (the one-thread
   run's other frames too, by their checksums). On a host that gives no
   Vulkan device the two Vulkan runs are reported as not made;
   `--require-vulkan` makes that a failure; a Vulkan run that stops
   early or exits with a failure is a failure whatever it printed (the
   host's software driver takes the program down on a malformed shader
   instead of refusing it, and the test's own output goes with it);
8. runs `draw_test.cpp`, the first geometry (below), the same seven ways.
   It draws through the game's own built-in vertex program, whose words
   test.py copies out of the game's source (`g_43f2b0` in
   `src/unknown_01cf50.cpp`) into `build/port/graphics/game_program.h`.
   Its fourth frame (192 quads on whole pixels) must be the test's own
   copy in every run; its fifth (300 triangles with corners anywhere,
   blended polygons) has no copy: the run with the check compares the
   Vulkan pipeline's frame with the software rasteriser's pixel by pixel,
   and test.py prints both runs' checksums (since round 343 the same,
   0 pixels apart, where the shaders weigh). Its sixth frame writes push
   words as the game does, its seventh draws from vertex streams; its
   second (since round 343) draws lines (lists and strips, flat and
   slanted, one and four pixels wide) and points (one pixel, and the
   sizes a vertex program writes), every pixel checked;
9. runs `pixel_test.cpp`, the pixel stage (below), the same seven ways.
   Its fourth frame (the game's font through its own pixel program,
   with both filters; a swizzled, a palette and a compressed texture;
   blend modes, the alpha test, the cull mode, the program's mappings and
   final combiner) must be the test's own copy in every run; its fifth
   (text off the pixel grid, partial alphas) must have the same checksum
   in every headless run, and with the backend may be one step apart in
   a byte in its filtered pixels (the run with the check compares them,
   and test.py prints how many and how far); its sixth is the depth test
   as the game's 3D draws set it, every pixel and the depth words
   checked; its seventh has the 1/w weighing, the stencil test, cube maps
   and the dot-product modes, the mip levels (the nearest level, two
   levels weighed, no mip filter, the largest level, the level bias, a
   texture laid out as the game's own), the levels of a cube map and of
   the dot-product reads at each pixel, a cube map on a flat stage (and,
   since round 343, a flat texture on a cube stage and volumes, and since
   round 344 a volume on a cube stage and a shadow map: below),
   triangles with corners far outside the window, border colours of the
   stage's own and fog; its ninth (round 342) reads texels of random
   bytes through both filters and the four address modes at places
   where the filter's weights are sixty-fourths, magnified, minified
   (two levels weighed), with and without the alpha test, and must be
   the same pixel for pixel from both paths; its tenth (round 342)
   blends random sources over random ground under every blend factor and
   operation (the blend colour and a colour write mask among them), each
   quad drawn twice, the second over half of the first, and must be the
   same pixel for pixel where the backend's shaders blend themselves.
   Its fourth frame has a point sprite too (round 343): a point 8 pixels
   square, its size from the vertex program, with a 4 x 4 texture read
   across it on stage 3 through the game's pixel program for points.
   With the backend on,
   every draw through the pixel stage must be the backend's, none left to
   the software path;
10. (round 349) in the headless and the Vulkan runs of the three frame
   tests, writes the frame times' file (`HALO2_PORT_GRAPHICS_TIMES`) and
   checks it: its header (the parts and counts in their order), one row
   per presented frame numbered from 1, at least up to the frame the
   file was asked for, each row's parts adding up to its time (within a
   microsecond each), some time in the draws where there are draws; on
   Vulkan waits for the host device and render passes, headless none of
   either and the software rasteriser's time where there are draws. The
   notes' time lines (all starting `time:`) are left out of the notes'
   comparison between four drawing threads and one;
11. (round 350) the window: every run above has no window switch, and
   each frame test prints the window's state at its end (`test.h`,
   `test_window_line`): off, no frame shown, nothing said, the window
   library not in the process's memory map. Two more runs of each frame
   test (headless and Vulkan) turn the window on, on the window library's
   dummy video driver, with `DISPLAY`, `WAYLAND_DISPLAY` and
   `WAYLAND_SOCKET` taken out of the environment and an empty runtime
   folder, so nothing can reach a screen (test.py refuses any other
   driver): the window must have shown every presented frame (as many as
   the frame times' file has rows; on Vulkan a frame behind, so all but
   the last one or two), every check of the test must pass, and the
   frame the window was handed as the fourth (`HALO2_PORT_WINDOW_FRAME_FILE`,
   in place of the frame file, whose read-back would wait) must be the
   test's own fourth frame and the headless device's file, byte for
   byte. A host without the library gets a line saying those two runs
   were not made. The window's C files and the runtime's other
   files (the gamepad the window plugs in, and what that calls) are built
   into one archive linked after the device, so each test program takes
   only the files its calls need;
12. (round 350) the present without a wait: the frame notes count the
   presents whose commands went to the host device without a wait and
   the command buffers waited for before they were recorded into again;
   on the headless device and with the check none, and summed over the
   three frame tests on Vulkan more than none (`draw_test.cpp` reads its
   frame back before each present, so nothing is left to give then);
13. (round 351) targets that share memory: `pixel_test.cpp` draws on a
   160 x 120 target and a 128 x 128 target over one block of memory, one
   after the other, and reads the block through a lock: every word is
   where the clear and the three draws put it, the second target's rows
   over the first's bytes, in every run. On plain Vulkan the counts say
   how: two images parked with their pixels carried on the host device,
   two filled over carried bytes, the first target's image taken up
   again, its first use (a clear of all of it) not filled from the
   memory, and no image copied back to the memory before the lock;
14. (round 351) a target read as a texture by a draw into it:
   `pixel_test.cpp` draws a quad over the right half of a 64 x 32 target
   that reads the target's own left half; drawn on the back buffer, both
   halves hold the same pixels in every run, and on Vulkan the draw read
   a copy made on the host device, with no image copied to the memory;
15. (round 351) the frame file off the frame's path: two more runs of
   `frame_test.cpp` (headless and Vulkan) with no frame number and no
   interval between two files (`HALO2_PORT_FRAME_FILE_SECONDS=0`), so
   every frame the writer's thread is free for is written. The file left
   at the end must be the frame its notes name, byte for byte against the
   checksum the test printed for that frame, a later frame than the
   first, with more than one file written and no temporary file left;
16. (round 351) the rings in parts: a run of each frame test on Vulkan
   with the parts on (`HALO2_PORT_VULKAN_RING_PARTS=1`) and a part of
   the corners' buffer made as small as the backend takes
   (`HALO2_PORT_VULKAN_RING_ROOM=8192`, room for seven triangles), so a
   part is used up every few triangles: every check passes, the frame
   file is the headless device's byte for byte, the drawn frames'
   checksums are the same, and the notes count the times a part was
   used up (more than none over the three tests);
17. (round 352) the vertex stage, two more runs of `draw_test.cpp` and
   `pixel_test.cpp` on the headless device: with the words' interpreter
   and every vertex run (`HALO2_PORT_VERTEX_PLAN=0`,
   `HALO2_PORT_VERTEX_REUSE=0`), and with the plan's check
   (`HALO2_PORT_VERTEX_PLAN=check`). Every check passes and the frame
   file and the drawn frames' checksums are the headless device's; the
   check's notes count vertices run both ways and none different, and
   reused vertices run again and none different; the plain runs count
   no vertex compared, the words' runs none reused. `draw_test.cpp`'s
   six-index list (two indices drawn twice) reuses two vertices, none
   with the switch off;
18. (round 352) the frame notes alone: a run of `frame_test.cpp` on the
   headless device with `HALO2_PORT_FRAME_NOTES=1` and no interval: no
   picture is written, the notes left are the last frame's, one notes
   file was written a frame, and no temporary file is left;
19. (round 352) the depth buffer read as a colour texture:
   `pixel_test.cpp` clears the depth and stencil to two values (all,
   then a rectangle) and draws a 64 x 32 corner of a linear 32-bit
   texture over the depth buffer's memory on whole pixels, point read:
   each pixel holds the depth buffer's word there, as a lock gives it.
   On Vulkan the words were made on the host device and no image came
   to the memory for the read;
20. (round 352) a texture written again between two draws of a frame:
   `pixel_test.cpp` draws a 64 x 32 linear texture, writes a row of it
   and its last texel through the pointer its lock gave, and draws it
   again beside: each draw holds the bytes it was drawn with, and on
   Vulkan its image was filled at both draws (the compare counted one
   change). A run of `pixel_test.cpp` on Vulkan with the textures'
   hash (`HALO2_PORT_VULKAN_TEXTURE_COMPARE=0`) passes too, its frames
   the headless device's byte for byte. Since round 357 the test waits
   until the device is done with the texture (its
   wait-until-not-busy call) before the second write, as the
   game waits before it writes over a texture's memory, so the check
   holds with lane 2's queue on too (the section on round 357);
21. (round 353) the frame file without a number: `test.py` takes the
   frame left by a run with no frame number as the test's when it
   holds, byte for byte, a frame the test kept or one whose checksum a
   `drawn N` line printed (the once-a-second file can land on a drawn
   frame, `draw_test.cpp`'s frame 5, which the test keeps no copy of),
   and says which frame it was;
22. (round 353) a clear of some channels: `frame_test.cpp`'s frame 3
   clears one channel and then two in three rectangles: on Vulkan each
   is drawn on the backend's image (counted as the backend's clears)
   with no image copied to the memory, in memory too with the check, and
   in memory alone on the headless device; the bytes are checked as
   before;
23. (round 353) a shadow map drawn again: `pixel_test.cpp` draws the
   shadow map of round 344 a second time (cleared, then a quad at depth
   6,000 over its left half, the colour writes off) and reads it through
   the shadow compare in two draws with no lock between, at depths 5,000
   and 7,000: lit in front of the quad, 0 behind it, as the software
   path gives them. On Vulkan the raw depths were made on the host
   device once for the two draws (the second took them as they were,
   the map unchanged), none was left to the memory and no image was
   copied to the memory; the depth buffer's pass alone now has twelve
   draws;
24. (round 353) a depth image parked: `pixel_test.cpp` clears a 64 x 32
   depth target over a texture's memory to two values (all, then a
   rectangle), locks it once for its words, clears it again the same way
   and then draws a quad on a 64 x 16 colour target over the same memory
   (no clear): a lock of the memory holds the quad where it drew and the
   depth target's words everywhere else. On Vulkan (not with the check)
   the depth image's words were carried on the host device and no image
   came to the memory before the lock.
25. (round 354) the waits for the software path's queued draws: in each
   frame test's headless, Vulkan and checked runs, the frame file's notes
   (taken at its frame's present, frame 4) count one wait at the top of
   each present up to it (4) and more in all (the frame file's own and
   the locks'). The same runs check the corners' buffer's new layout
   (the pixel stage's triangles in 160 floats; the round 354 section):
   their frames, checksums and depth words are the same as before.
26. (round 355) the early depth test: `pixel_test.cpp` runs once more
   on Vulkan with `HALO2_PORT_VULKAN_DEPTH_READ=0`, and prints at its
   end how many shapes test the depth early (`early depth shapes N`):
   some on Vulkan and with the check (frame 6's draws on w, less or
   equal and equal, colour written: 2), none with the switch at 0. Its
   frame file, drawn frames' checksums and depth words must be the
   headless device's, as in every other run, and the run with the check
   compares every frame and the depth buffer with the memory: the
   early test changes no pixel.
27. (round 356) the frame file without a number, under load (lane 8's
   round 331 saw step 21 fail at loads of 113 and 160): the once-a-second
   write can land on any frame, so the file is checked as the frame its
   notes name (the notes and the picture are written together, one
   frame's), by that frame's line or its `drawn N` line, with the notes'
   size. `pixel_test.cpp`'s frame 5 has a drawn line and no frame line,
   which step 21's rule (the size from the frame line) could not take.
   And one more headless run of `draw_test.cpp` and `pixel_test.cpp`
   writes, by number, the first frame each knows only by its drawn line
   (frame 5 in both) and puts it through the same check, so that path is
   tested on every run, not only when the timing lands on it.
28. (round 357) the textures compared once in each of the memory's
   epochs: `pixel_test.cpp` runs once more on Vulkan with the epoch's
   check (`HALO2_PORT_VULKAN_TEXTURE_EPOCH=check`: every draw compares,
   as before, and the compares the epoch would leave out are counted
   with those that found a change). Its frames, drawn checksums and
   depth words must be the headless device's, the plain Vulkan run must
   leave some compares out, and the check must find none of the
   compares it would leave out with a change (the test prints the counts
   at its end). The texture written again between two draws (step 20)
   now waits as the game does, so it passes with lane 2's queue on and
   with the epoch; the test hooks wait for the queued draws too.
29. (round 357) the vertices four at once: `draw_test.cpp`'s draws from
   the vertex streams must run their vertices four at once with the
   decoded program and with the vertex plan's check (which compares each
   vertex with the words' interpreter, bit for bit), and none so with the
   words' interpreter (the test prints the counts at its end).
30. (round 358) the scalar steps on four lanes at once and the stream
   reads worked out once a draw: `draw_test.cpp`'s runs of four (the
   game's program takes the clamped reciprocal of w) must do their
   scalar steps on all four lanes at once and none lane by lane, the
   same with the vertex plan's check, which compares each vertex with
   the words' interpreter; its draws from the streams must work out
   their reads once a draw. The words' run also reads every vertex's
   attributes at the vertex (`HALO2_PORT_STREAM_PLAN=0`) and must do
   neither; the check's run also reads them both ways at every vertex
   (`HALO2_PORT_STREAM_PLAN=check`) and must find no register different.
   Every frame of those runs must be the headless device's, byte for
   byte (the test prints the counts at its end).
31. (round 358) the vertex stage on random programs:
   `host/program_test.c` (host C, linked with the device's objects) loads
   4,000 programs of random instruction words (every vector operation the
   stage knows, every scalar operation, random operands, swizzles,
   negations, masks, temporaries, outputs and indexed constants; outputs
   to output registers only, so each runs four at once) with random
   constants, and runs 16,000 runs of one to four vertices and 4,000
   vertices alone, the values random with NaNs of both signs,
   infinities, zeros of both signs and tiny values among them. With the
   vertex plan's check on, the stage compares every vertex with the
   words' interpreter, bit for bit: none may differ, and the four-lane
   runs must have done scalar steps on all lanes at once and lane by
   lane.
32. (round 359) the levels of detail on the flat stages alone:
   `pixel_test.cpp` runs once more on Vulkan with
   `HALO2_PORT_VULKAN_FLAT_LODS=check`, which works out every triangle
   both ways (the flat stages alone, and the old way on every stage with
   -1 then put on the stages worked out at each pixel). It compares the
   record's levels bit for bit and the answer for the count past level 0.
   The plain Vulkan run (the default, the old way) must work out none the
   new way. The check must work out every triangle both ways, with some
   stages worked out at each pixel among them, and find none different.
   Its frames, drawn checksums and depth words must be the headless
   device's, as in every other run. And `host/lod_test.c` (host C, linked with the
   device's objects) runs 400,000 random triangles through both ways:
   four random stages each (on or off, every texture mode, sizes,
   filters, level counts, largest levels and level biases, some of them
   numbers no rule of the device's makes), a random set of the flat
   texture stages worked out at each pixel, and random changes of the
   coordinates across a pixel (NaNs of both signs, infinities, zeros of
   both signs, tiny and huge values among them). No level may differ in
   any bit, and no answer may differ. One more run of `pixel_test.cpp`
   on Vulkan takes the shaders' whole numbers by the host device's
   conversion (`HALO2_PORT_VULKAN_WHOLE_BITS=0`, as before round 359):
   its frames, drawn checksums and depth words must be the headless
   device's, as the plain run's (the new steps) must.
33. (round 360) the textures' images of bytes: `pixel_test.cpp`'s
   frame 11 draws a 16 x 16 texture of random bytes in each of the
   device formats the game's bitmaps are made in (g_450768's, swizzled
   and linear: the alpha alone, the greys, alpha above grey, 5-6-5,
   1-5-5-5, 4-4-4-4, the words with and without alpha, the three block
   formats and the palette, with a random palette), each through the
   point filter four pixels a texel and through the linear filter off
   its texel grid, wrapped. The frame the backend drew must be the
   software path's pixel for pixel (with the check: none apart), and its
   drawn checksum the headless device's in every run. The plain Vulkan
   run must make no image of bytes; one more run of `pixel_test.cpp` on
   Vulkan makes them (`HALO2_PORT_VULKAN_TEXTURE_BYTES=1`) and must fill
   them, none made again of four floats, and its frames, drawn checksums
   and depth words must be the headless device's too. On llvmpipe the
   plain Vulkan run must read the triangle's flat numbers from the
   subgroup's first lane; one more run reads each lane's own
   (`HALO2_PORT_VULKAN_FIRST_LANE=0`, as before round 360), and its
   frames, drawn checksums and depth words must be the headless device's
   too.
34. (round 361) the drawn checksums of the runs whose switch changes
   only how a path works its pixels: each Vulkan run but the check's
   must give the plain Vulkan run's checksums exactly, and each headless
   run the headless device's. Before, a run whose checksums differed was
   told ("differ from") but passed, the check's run being left to count
   the pixels apart; a run outside the check (the textures' images of
   bytes with a wrong divisor and the filling's check off) went through.
   The plain run that reads the first lane must also tell the subgroup's
   lanes (more than one), and the run with `HALO2_PORT_VULKAN_FIRST_LANE=0`
   none.
35. (round 362) a busy test on the tested texture's own memory:
   `pixel_test.cpp` draws two 64 x 32 textures, A and B (two pages
   each); then A's busy test answers not busy and some of A's rows are
   written with no other wait between, as the texture cache fills a
   block it let go; then both are drawn again beside the first two. Then
   a busy test of a header of type 0 (a common word of one reference, as
   the geometry cache's vertex words' headers have) whose data word is
   A's last page, other rows of A written (in both pages), and both drawn
   a third time. Every draw must show the bytes the memory held when it
   was drawn, in every run. Its "busy own" line gives the draws' compares
   left out, their compares, the kept textures marked, and the busy tests
   of a texture on its own memory, of type 0 and of any other kind on the
   whole epoch, and of type 0 on its first page. The plain Vulkan run must
   leave out B's second compare (one left out), mark A's kept copy, test
   the texture on its own memory and the type 0 header on the whole
   epoch. One more run of `pixel_test.cpp` on Vulkan moves the whole
   epoch at every busy test (`HALO2_PORT_VULKAN_BUSY_OWN=0`, as before
   round 362): it must leave out none and mark none. Another marks the
   type 0 header's first page alone (`HALO2_PORT_VULKAN_BUSY_OWN=2`): it
   must leave out B's second and third compares and still draw A's third
   rows. The frames, drawn checksums and depth words of both must be the
   headless device's, as the plain run's must. The headless runs mark
   none (they keep no copies). One more run leaves the presents' moves of
   the epoch out (`HALO2_PORT_VULKAN_PRESENT_EPOCH=0`): it must have fewer
   epochs than the plain run and leave out as many compares at least, and
   its frames, drawn checksums and depth words must be the headless
   device's too. Since round 363 that is the plain run, and the one more
   run sets the switch to 1 (the presents moving the epoch, as before): it
   must have more epochs than the plain run and leave out no more
   compares, with the same frames, drawn checksums and depth words.
36. (round 363) the release's wait and the device's threads:
   `pixel_test.cpp`'s random-format frame (frame 11: each texture let go
   right after its draw, the next made at once in the same block of the
   device's memory) must give the same drawn checksum whether the software
   path's draws are drawn at once or queued (lane 2's draw queue, on by
   default since its round 247): the last release of a resource waits for
   every queued draw before its memory goes back. `device_test.cpp` checks
   that the vertical blank's thread took the runtime's alternate signal
   stack (port/runtime's `port_host_fault_stack`, lane 12's round 290)
   first; `frame_test.cpp` prints what the frame file's writer thread got
   ("thread stacks"), and in the two runs that write every frame through
   that thread (the other runs write their numbered frame on the
   presenting thread and start none) it must be 1.
37. (round 364) lane 2's round 250 calls: no wait at the tops of the
   presents ("software path's waits": 0 at the tops of the presents up
   to the frame file's frame, more than 0 in all, in every frame test's
   headless, Vulkan and checked runs); the window's frames on the
   headless device shown at each present, or a frame behind it where
   lane 2's copy in the queue's order is linked (as on Vulkan);
   `device_test.cpp` locks the back buffer before it reads a clear's
   pixels, as the game does (the clear may still be queued); and
   `draw_test.cpp`'s fourth frame, the frame file's, is presented
   straight after its draws and read after the present through the front
   buffer, so only the frame file's own wait puts the queued draws into
   the file (the frame's two checks are one: draw_test has 32). One
   more run of `pixel_test.cpp` on Vulkan sets the texture table's hint
   check (`HALO2_PORT_VULKAN_TEXTURE_HINT=check`): its frames, drawn
   checksums and depth words must be the headless device's, and its
   "texture hints" line must compare every texture found through the hint
   with the search's answer, none different, where the plain run finds
   some through the hint and compares none. `draw_test.cpp`'s list from
   the streams (frame 7) also reads, into registers the game's program
   does not read, every other kind of part (shorts over 32767 and plain,
   bytes and three packed parts, each count), so the run with the stream
   plan's check compares each kind's four-lane division with the reads
   at every vertex.
38. (round 365) the stand-ins gone, the vertex stage's blocks, the kept
   descriptor sets and the window's answer: the device builds and links
   without the weak definitions round 354 and round 364 gave lane 2's
   calls (lane 2's `graphics_raster.c` defines all six), and every check
   passes as before. `host/program_test.c` runs random programs in
   blocks of 1 to 16 vertices (`port_program_run_block`), each vertex
   compared with the words' interpreter by the stage's check and with the
   same vertices run four at a time, bit for bit (a check of its own:
   the host test has 4); `draw_test.cpp`'s draws from the streams run in
   blocks (its 12 vertices one block of three groups). One more run of
   `pixel_test.cpp` on Vulkan sets `HALO2_PORT_VULKAN_SETS_KEPT=0` (a set
   made at every draw and the pool reset, as before): its frames, drawn
   checksums and depth words must be the headless device's, as the plain
   run's must, and its "descriptor sets" line must make one set a draw,
   take none again and reset the pools, where the plain run makes fewer,
   takes some again and resets none; the same run sets
   `HALO2_PORT_VULKAN_STATE_KEPT=0`, and its "state commands" line must
   record every one (as many as the plain run records and leaves out
   together), where the plain run leaves some out as already recorded. Each frame test prints the device's
   calls of the window's answer made and left out ("window answers"): in
   the window runs some made and none left out, in every other run none
   made. The notes have two more lines (118), the descriptor sets' and the
   state commands'.
39. (round 366) the vertex stage in rows and the record of a draw:
   `host/program_test.c` runs 2,000 more random programs (up to 32
   instructions, some writing temporary 12 and output 0, the position's
   two places) in blocks of 1 to 16 vertices, each block twice: in rows
   (`port_program_rows_choose(1)`) and by round 365's runner (`0`). Every
   vertex of the two runs must be the same bit for bit, and each run's
   vertices the words' interpreter's by the stage's check; both runs must
   run as many blocks, and the rows must make their plans (a check of its
   own: the host test has 5). `test.py` takes `HALO2_PORT_VERTEX_ROWS` and
   `HALO2_PORT_VERTEX_BLOCK` out of the host test's environment. The notes
   have one more line (119): the blocks run each way and the plans made.
   Every other check passes as before, with the same checksums and depth
   words: the draw and pixel tests' vertices run in rows, and on Vulkan
   their triangles' records are made the new way (no clearing of the
   levels' planes, the depth plane only where they are not made, one
   division for four).
40. (round 367) the record's planes for the stages read, and the rows'
   constants changed between blocks: `pixel_test.cpp` prints the record's planes' counts at
   its end ("record planes"). In the plain run on Vulkan some triangles'
   planes must be made for the stages read alone and some stages left
   out, with none compared; a new run on Vulkan sets
   `HALO2_PORT_VULKAN_RECORD_PLANES=check` (both ways, compared): its
   frames, drawn checksums and depth words must be the headless device's,
   and it must compare at least as many triangles as the plain run makes
   planes for, none different (94 and 1,407 in this round's test).
   `host/program_test.c` changes a vertex constant now and then between
   blocks of the same program (a new value, or a zero's sign alone; 2,002
   times), and the rows' check wants some changed: every vertex of the
   rows must still be round 365's runner's and the words' interpreter's
   (a test for any rows that keep a constant from block to block; round
   367's try at such rows was not kept, see its section). `test.py` takes
   `HALO2_PORT_VULKAN_RECORD_PLANES` out of every run's environment. The
   notes have one more line (120): the record's planes. Every other check
   passes as before, with the same checksums and depth words.
41. (round 368) the record in one pass, the streams read into the rows
   and the vertex programs' own code. `host/wide_test.c` (host C, built
   and linked as `host/program_test.c` is) gives 20,000 random draws of
   random triangles (613,639 in all: one w, no area, corners far out,
   changes close to where a stage's level passes 0, and numbers that are
   infinite, tiny or not numbers among them) to the record both ways and
   with the switch's check: every float a shader reads must be the old
   way's, bit for bit, the count of triangles past level 0 the same, and
   both ways must have been taken. `host/stream_test.c` reads 100,000
   blocks of random attributes (every type the device reads, every
   count, one vertex size or several, half of them ending on the last
   byte before memory that cannot be read) into the rows and a vertex at
   a time, every register the same bits; and runs 3,000 random programs
   in blocks of 1 to 16 with their inputs filled into the rows, only the
   registers asked for, the others spoiled, against the same blocks
   given as registers. `host/program_test.c` runs each block of its
   random programs in rows twice, by the loops over the plan and by the
   program's own code, and has a new part, 500 threes of programs loaded
   in turn, each found again by its words after the others ran: every
   vertex the same bits from the code, the loops, round 365's runner and
   the words' interpreter, and no program refused. `pixel_test.cpp` has
   a new run on Vulkan with `HALO2_PORT_VULKAN_RECORD_WIDE=check` and
   prints the wide form's counts at its end ("record wide"): the plain
   run must write some triangles wide, the check compare as many, none
   different (644 in this round's test, with 763 one number at a time).
   `draw_test.cpp` has a new headless run with
   `HALO2_PORT_STREAM_ROWS=check` and prints the rows' counts ("stream
   rows"): the headless run must read some blocks so, the words'
   interpreter's and the vertex plan's check's runs none, and the new
   run compare every vertex run four at once, none different. A second
   new headless run has `HALO2_PORT_VERTEX_CODE=check` ("vertex code"):
   the headless run must run some blocks by their program's code and
   refuse no program, the words' run none, and the new run compare every
   block with the loops, none different. The new runs' frames, drawn
   checksums and depth words must be the headless device's. `test.py`
   takes the three switches out of every run's environment. The notes
   have three more lines (123): the wide record's counts, the stream
   rows' and the vertex code's. Every other check passes as before, with
   the same checksums and depth words.
42. (round 369) the steps in the software path's queue, the indexed
   constants' code and the runners' NaNs. `pixel_test.cpp` prints at its
   end how many copies of a swizzled target went into the queue and how
   many frames for the file ("queued copies"), and has three new runs on
   the headless device: one with every software clear, swizzled copy and
   visibility test's draw after a wait, as before lane 2's queued ones
   (`HALO2_PORT_RASTER_CLEAR=0`, `HALO2_PORT_RASTER_VISIBILITY=0`,
   `HALO2_PORT_FRAME_FILE_QUEUE=0`), one with
   `HALO2_PORT_SWIZZLED_QUEUE=check` and one with
   `HALO2_PORT_SWIZZLED_QUEUE=open`. All three must draw the headless
   run's frames, depth words and frame file, byte for byte; the first
   must queue nothing and end both visibility tests with their counts
   whole; the second must compare every queued copy into rows and every
   copy back with the device's own, none different; the third must queue
   as many copies into rows as the headless run and copies each back
   itself after a wait, from the queue's rows, which is the way the
   device takes when the queue does not take a copy back. The headless run's own
   tests (the two visibility tests read in the other order, 60,800 and
   2,800 pixels; the fans drawn into a swizzled level, its clear, the
   level read as a texture and through a lock) pass as before, now with
   the tests' draws and the level's copies in the queue (the visibility
   log's line says how many tests ended with a count still to come).
   `frame_test.cpp`'s run with a frame file at every frame takes its
   frames from copies made in the queue: the file left must be a frame
   of the test's own, byte for byte, with that frame's notes, and the
   notes must count at least one frame copied in the queue; a second
   such run has `HALO2_PORT_FRAME_FILE_QUEUE=check`, where every queued
   frame must be compared with the memory after a wait, none different.
   `host/program_test.c`'s random programs (their constants read through
   the address register at addresses that are whole, fractions, negative,
   huge, infinite and not numbers) run by the new code as by the loops,
   and the test passes built at the higher optimisation level too, where
   round 368 found four of its checks failing on the NaN the words'
   interpreter kept. The frame's notes have one more line (124): the
   queued copies and frames and their two checks' counts. Every other check passes as before, with the same
   checksums and depth words.
43. (round 370) frames handed on while the drawing is behind, and the
   waits for one resource's memory. The tests' other scenes are small
   enough that every queued draw is drawn before the device next asks, so
   a wait left out changed nothing they compare (round 369's one fault
   that nothing caught). `behind_test.cpp` draws scenes of 40 blended
   quads over the whole frame with one drawing thread. Its first pass
   reads each scene back through a lock and prints its checksum; its
   second draws the same scenes with no lock, until one present has
   waited 10 ms or more for the copy queued at the present before. The
   program runs twice on the headless device: with a frame file at every
   frame, and with the window on the library's dummy driver. The file
   left must be a frame of the second pass, byte for byte its scene's
   picture. Its third pass locks a texture no queued draw reads and
   tests a vertex block for busy with draws queued: both must come back
   while the draws are still out. It then locks the texture the last
   queued draw reads, which must wait, and writes over it: the draw must
   have the texels from before. `pixel_test.cpp` prints how many locks
   and busy tests waited for their own memory's draws alone ("resource
   waits"): the headless run some, the run with every step after a wait
   (now with `HALO2_PORT_RESOURCE_WAITS=0` too) none, and the run with
   the swizzled copies' check (now with `HALO2_PORT_RESOURCE_WAITS=check`
   too) as many as the headless run, each compared after a wait for every
   queued draw, none different. The frame's notes have one more line
   (125), the waits for one resource's memory, and one more of the lines
   of times, which are not counted: the waits by step. Every other check
   passes as before, with the same checksums and depth words.
44. (round 370) the triangles left out because they lie outside the
   draw's rectangle. `outside_test.cpp` draws three scenes of random
   triangles in and around a small viewport, one for each depth setting
   (none, z, w): many with a corner or a side within 2.5 pixels of the
   viewport's edge, some with a corner behind the eye, one draw in four
   wholly past one side. Each scene is drawn as the device does it and
   again with every triangle; the colours are added up in steps of one,
   so a triangle lost shows wherever it was drawn. The two pictures and
   the two depth buffers must be the same, the first way must have left
   triangles and whole draws out, and the second none. It runs on the
   headless device, on the Vulkan backend, and there with the backend's
   check, where the memory's twin of each draw is made with the whole
   list and all six frames must be the same as the memory. The other
   tests' run with every step after a wait has `HALO2_PORT_OUTSIDE=0`
   too. The frame's notes have one more line (126): the triangles left
   out and the draws not made.
45. (round 371) the frames left out and the visibility tests answered
   without a wait. `frames_test.cpp` asks for one frame in four, which is
   one in five (the drawn frames lie an odd number of presents apart, the
   section below says why): the drawn frames must hold their own pixels,
   the others must leave the back buffer alone, the front buffer must hold
   the last drawn frame whenever one is drawn, a visibility test of a
   frame left out must answer the last drawn frame's count, and the clears
   and draws passed over must be counted. A texture drawn into in a frame
   left out must have its pixels (since round 374 a target in rows too,
   unless one of the last two drawn frames drew into it; since round 375
   not in frame after frame, step 55), and a constant a vertex program writes
   there must be there in the next drawn frame, for vertices given one by
   one and for a draw from a stream. One frame every 0.15 seconds must be
   at least that far apart, and a setting that is neither must draw every
   frame. A result read at once must be the test's own count with the
   wait, the last known one without it, and its own a little later, also
   where its index has gone to a later test by then. It runs on the
   headless device, on the backend and there with the backend's check.
   Then plain frames, one in five drawn, with a frame file (the file left
   must be a drawn frame, byte for byte), with a frame number that would
   be left out (that frame must be drawn), and with the window on the
   dummy driver; and on the backend one frame in seven, each so heavy that
   the host device is more than four presents behind when the next is
   drawn: the frame file must still get its frames. Ten runs, three at a
   time.
46. (round 371) draws next to each other with the same state made as one.
   `merge_test.cpp` draws three scenes of 1,500 small blended quads. One
   time in three something comes between two of them: a part of the state
   changes (the viewport, the texture, its filter, the pixel program's
   constant, the blend's factors or colour, the depth test, the stencil
   test or its reference, the colour write mask), or a clear, a draw into
   each of two textures, or a draw a visibility test counts comes first.
   Each scene is drawn with the merging and without: the pixels, the
   depths and stencils, the textures and the counts must be the same, and
   exactly the draws that follow a like one must have been added to it. It
   runs on the backend and there with the backend's check. The run with
   every state command recorded has `HALO2_PORT_VULKAN_MERGE=0` too. The
   frame's notes have three more lines (129): the frames drawn and left
   out with what was passed over, the visibility tests answered with the
   last known count, and the draws added to the one before them.
47. (round 372) a queued draw kept back. `pixel_test.cpp` runs once more on
   the headless device with every band of a queued draw held for 300
   microseconds (`HALO2_PORT_RASTER_DELAY`, lane 2's round 256; without
   its commit the run is a plain one): its scenes are small enough that
   the queue is often empty before the device looks at the memory, and
   the delay keeps it full. Every check passes, with the same checksums.
48. (round 372) the waits of the visibility reads and of the textures let
   go. `frames_test.cpp`'s seventh part runs 12 tests a frame for 40
   frames, more than the backend's pool has places, and reads each two
   frames later, as the game does: every count must be the test's own and
   none may have the host device finish everything. Read one frame later,
   a test's own commands alone are waited for; read in its own frame,
   everything given, once. At the end of `merge_test.cpp` come more
   textures than the backend keeps images for, each of its own colour and
   read by one draw: 60 a frame, then 254 a frame (each is let go in the
   frame after its draw), then 262 in one frame. Every draw must have its
   texture's colour, the first two parts may not have the host device
   finish everything, and none may be let go while a draw that is not
   finished may read it. The backend asks the fences for that anew each
   time it lets a texture go, as a software host device reads an image it
   has let go without a complaint, so no picture would show it. Last, one
   picture of 96 squares whose texel reads all differ: every pair of
   address modes, on a texture of four levels, on one of rows whose sizes
   are no powers of two and on a volume of four levels (its third address
   mode in turn), with the filters, the mip filter, the level bias and the
   largest level taken in turn, every coordinate past both edges, most
   leaning into the depth so that the shader works out the level at each
   pixel. With the
   backend's check it is compared with the software path's.
49. (round 372) the shaders with the texture reads' state in the uniform
   buffer, and the textures as images of four floats: a run of
   `pixel_test.cpp` on Vulkan with `HALO2_PORT_VULKAN_FIXED_STATE=0` and
   one with `HALO2_PORT_VULKAN_TEXTURE_FOURS=0`. Every other Vulkan run has
   the state in the shaders and images of fours (but for the run with
   images of bytes). All draw the headless device's checksums. The plain
   run must have made images of fours, and these two none. `merge_test.cpp`
   runs with the backend's check once more with four floats, for its
   picture of 96 squares. The frame's
   notes have two more lines (131), how the visibility reads and the
   textures let go went, and one more among the lines of times: the waits
   for everything by what asked. The runs of
   one frame test go three at a time since this round.
50. (round 373) the stipple pattern. `stipple_test.cpp` draws 30 scenes of
   random triangles twice each, with the stipple off and through a
   pattern: a pixel of the second picture must be the first one's where
   the pattern has a 1 and the clear's where it has a 0, in colour, depth
   and stencil, and a visibility test counts the pixels kept alone. The
   patterns are random bits, single bits, the game's own kind, all holes
   and none; the viewport's corner is on no multiple of 32. It runs on the
   headless device, on the backend and there with the backend's check.
   While the software path has no holes yet the headless run says so and
   the run with the check waits for it.
51. (round 373) the shapes kept from run to run. `host/shapes_test.c` has
   the file whole, cut off, damaged, of another record size and of another
   kind, and random runs against a model of the list. Then
   `pixel_test.cpp` runs on Vulkan with no list yet, and twice on the list
   that run left: once waiting for the whole list before its first draw,
   once drawing while the thread makes it. Every check passes and every
   frame is the same in the three; the waiting run's draws make no
   pipeline. No other test reads or writes a list.
52. (round 373) the draws by places, and an edge's last bits.
   `host/wide_test.c` makes each record from places among vertices too,
   the same bytes as from the triangles written out. `pixel_test.cpp` and
   the other frame tests run once more on Vulkan with
   `HALO2_PORT_PLACES=check`. `merge_test.cpp` ends with a picture of
   3,072 triangles of a few pixels whose texels change with the last bits
   of their edges, compared by the backend's check.
53. (round 373) `device_test.cpp`: forty resets between two sizes take no
   more memory than the first two, nothing stays in use once the device is
   released, and a reset from 200 Hz to 50 Hz paces the blanks anew.
   The frame's notes have three more lines (134).
54. (round 374) the faults lane 1's review found in the backend.
   `watch_test.cpp` has a part for each, and `host/vulkan_watch.c` is a
   stand-in for the host's Vulkan loader that passes every call on and
   keeps account of it: which commands have an order between them, which
   resource is still in use, which layout an image is in, what memory the
   processor reads. It can also give out less memory, lose the device at a
   given submission, and stand for a machine with several cards. 56 runs:
   the parts, two of them with room for 256 textures, the device lost at
   three places, five sets of cards, random work on render targets that
   share memory (three seeds of 120 operations against the headless device's
   lines, with a card's kinds of memory, and with less and less memory; two
   of 400 for the order alone), and seven of the other tests' programs. Any
   report of the watch fails the test. (The
   part on the alpha kill was left out while the software path had no such
   rule; since round 380 it always runs, and compares both paths.) The frame's notes have one more
   line, the textures the backend keeps.
55. (round 375) `watch_test.cpp` has a part on the blanks of a stop, run
   four times: the marks alone, a lock that waits for a queued draw on the
   headless device, and a wait for the host device and a slow pipeline on
   the backend (the watch makes one call as slow as `WATCH_SLOW` says), so
   60 runs in all. The game is given 15 blanks of a stop of 1.2 s and no
   more, and every blank of a frame that is only long. `pixel_test.cpp`
   sets the pixel program's constants by render states, with a state beside
   them that must not reach them, and draws with fog factors that are no
   finite number. `frames_test.cpp` draws into a target in frame after frame
   left out, in rows and swizzled, looks at which of them made it, and counts
   what is given to the host device at their presents (25 checks). The
   frame's notes have two more lines (137): the blanks held back, and the
   frames left out whose draws went to the host device at their own present.
56. (round 376) `watch_test.cpp` loses the host's graphics card while it
   draws and must have it open again (the watch's `WATCH_LOST` says at which
   submission): early, with counts of visibility tests out, late, twice,
   with a driver that is not there for two tries, with another card in its
   place, five times in a row (then it is given up), first heard of by a
   call that makes an image or a pipeline or that begins or ends a command
   buffer, with `HALO2_PORT_VULKAN_AGAIN=0`, and never. Every picture drawn
   after the opening is the software path's, as many frames are held back
   as cards were lost, and the watch finds nothing left over from the lost
   card. A
   further run is stopped by `test.py` for three seconds, as a PC that
   sleeps stops it: at most 15 blanks may come at once. The water's test runs
   under the watch too, beside the seven programs of step 54: 76 runs in
   all.
   The frame's notes have two more lines: the times the program did
   not run, and the cards lost, opened again and tried in vain, with the
   frames held back.
57. (round 376) the game's water. `water_test.cpp` draws rectangles whose
   pixel it works out from the rule itself, for each of the 16 ways the four
   parts of a pair of bytes can be signed and on each of the stages 1 to 3,
   then six frames of 48 random draws: on the headless device, on the
   backend, and there with the check. The three make the same pictures. It
   says so and ends where the software path does not know the mode (it is
   lane 2's round 261).

58. (round 377) counts that come round after days. `watch_test.cpp` has a
    part built with the submissions' number and the blanks' count just below
    2^32: a frame late while the blanks come round is shown at once and the
    next ones at their pace (before, the game waited 828 days there), and
    160 visibility tests, each asked for in the next frame, have their own
    counts (before, 85 of them were wrong). An alarm ends the
    part if it hangs.
59. (round 377) levels one after another. `levels_test.cpp` stands for the
    game: it lays materials of its own in the device's memory as the game's
    tables lie there, 24 a level, with bitmaps, render states and programs
    put together from parts, and draws them, at first with the small copy
    the game has of a bitmap while it reads the rest. Six runs side by side:
    the pictures are the software path's in each; every shape of a level is
    made before its first frame and none at a draw; a shape's own pipeline
    draws what the open one drew; no level's materials are walked with the
    setting off; with room for 96 pipelines the program's memory stays from
    the third level on, where keeping every one adds more than 200 MB; none
    goes before its time; and a table damaged in 4,000 ways ends the walk
    and no more, with the device's states as they were.
60. (round 377) the same through the watching loader of step 54, with every
    submission held back as long as may be: no pipeline goes while a command
    not finished uses it.
61. (round 378) the game's own passes. `own_test.cpp` draws with each of the
    84 passes of `graphics_own.c`, its stages reading pictures of the kinds
    the pass names. Eight runs: each picture is the software path's; every
    pass's pipeline is made ahead, taken by its draw and none made at one
    (with the switch at `0` all 84 are made at the draws); the 38 usual ones
    are there with the processor's default; none of them goes for the
    room's sake before it is drawn; and after every pipeline was given back,
    a level's arrival brings those of levels back before they are drawn, on
    a second start with a full list of shapes as well. With nothing given
    back, an arrival costs no draw a pipeline, and pipelines that are there
    when a level comes stay for its first draws.
62. (round 378) in step 59's program: a second start, whose list has the
    first level's shapes: they are given back while the other levels are
    there, are made once more before its first frame when that level comes
    again, and none of its draws needs an open one. Another second start has
    only one of the two forms its materials are drawn in on its list: the
    other finds the open shape made. A level
    is drawn, then frames go by in which nothing is, until its pipelines are
    given back, twice: after each of those presents the state the backend
    remembers as sent last must not name a pipeline that is gone. A level's
    passes come in the order of their chance to be drawn, and with room for
    20 of its 34 the likeliest 20 stay. Step 61's
    program runs through the watching loader of step 54 as well, with every
    submission held back.
63. (round 378) the host C programs once more on a build of the device that
    stops at a number too large for the whole number it is turned into, and
    at an address past the end of the address space.
64. (round 379) `frames_test.cpp` has a part on the water: a test whose draw
    marks the stencil, in a frame left out, is answered with one pixel where
    no count is known and where the last one is 0, and a flare's test beside it
    with the last count (29 checks, on both paths and with the backend's
    check).
65. (round 379) `watch_test.cpp` loses the card with other cards in its place,
    with a build whose seconds are 50 ms: seven runs with another card, only
    the processor's own driver, the first card back after a while, back under
    a new name, a card of the same maker beside it, lost again at once, and
    both lost. Each looks at which device draws, at the lines of the log it
    must have and those it must not, and at the pictures.
66. (round 379) `levels_test.cpp` under the watch, with a device that takes
    long or refuses: shapes asked for by draws that come late ("late"), levels
    left before their shapes are made ("left"), pipelines refused once and the
    level come again ("refused"), a refused one's shader's place taken by
    another ("place"), and the backend given up while threads work ("ends").
    The runs under the watch are 91 with these. In step 59's program one part
    more: a second start whose list is longer than the room, on the level
    that stands last on it ("behind").
67. (round 379) time and too little memory. `room_test.cpp` (lane 15's tests)
    runs the made-up level of step 59 under the watch with a clock the program
    can move on (`host/watch_ask.c`): ten minutes of play, a shape given back
    and wanted again, textures a little too many for the device, the backend
    turned off for good, the program ended just then, a first card that cannot
    be opened, and a submission, an image and a pipeline refused once for want
    of memory. 12 runs.
68. (round 379) lane 13's tests: `twosided_test.cpp` draws triangles of both
    turns with a colour for each side, as lists, strips, fans, quads, through
    indices and with a corner behind the eye, for both front faces and with
    the cull on, in nine ways (both paths, the check, and the vertex stage's
    runners one by one: 234 checks); `gamma_test.cpp` compares the frame file
    and the window's picture with the curve sent before the frame, for frames
    1, 2, 3 and 64 on both paths.
69. (round 380) `room_test.cpp` has parts on a device that does not answer. The
    watch makes a wait of the backend's last for ever (`WATCH_HANG`): the
    frame ends after the limit and no later, the software path draws the next
    ones, the device is opened again, and not after a second time; the same
    where the processor draws, with one time only; and with a driver that
    keeps a thread in a call of its own ("stuck"). The watch fails the run if
    one wait has no limit at all.
70. (round 380) the same program on memory: a driver that says yes to a piece
    and has no place for it (`WATCH_HOLLOW`), the window's question for a free
    piece answered yes, answered no, and answered yes after unread textures
    went ("asks"), the textures' bound where the processor draws, with frames
    left out and with a look away of some seconds ("bound"),
    the corners in the card's own memory with room there and with none
    ("corners"), and four levels, two in turn, whose pipelines are handed from
    one to the next ("between"). The program makes 27 runs with steps 67 and
    69. `merge_test.cpp` runs under the watch with a device that takes
    four layers an image: the textures of more are the software path's, and
    the pictures are the same.
71. (round 380) `levels_test.cpp` once more as the processor draws, with the
    open shapes alone ("open"): the 34 made ahead of a level are all it
    needs, 28 of them draw what 49 did, none is made at a draw, and the
    pictures are the same.

The test follows the game's start-up in lane 7's run order (create, first
frame, release, push buffer size, create again, palette, start-up states,
frame buffers, render textures, vertical blank, reset), then a frame's
calls (push buffer, resources and locks, states, shaders, drawing,
presenting) and the shutdown.

Linking the game: build the `*.c` files as above (host code) and link
their objects with the game's; leave the `*_test.cpp` files out. The
device needs `-lpthread`, and `-ldl` on a host whose C library keeps the
loading calls apart (the backend loads the Vulkan loader by name, as
port/sound loads the sound server's library). Lane 7's `port/link.py`
builds every port folder's C files with the folder's `RUNTIME_CC`, so the
device, with the backend behind its switch, is in the whole-game link as
it is.

**For Windows** (round 340): the backend checks its Vulkan structures'
sizes for each host's rule: on 32-bit Windows a 64-bit member sits on an
8-byte boundary, so 11 of the 36 checked structures are larger there
(each check gives both sizes, counted from the specification's member
lists); every Vulkan call is standard-call there (`PORT_VKAPI` in
`vulkan_api.h`, the specification's rule for 32-bit Windows); and the
loader's file is `vulkan-1.dll`. The backend loads it through the two
loading calls, which the host layer gives a Windows build since round
341 (`port/runtime/host_windows.h`). `graphics_vulkan.c` compiles for
`i686-pc-windows-msvc` with no size check failing (before: 11).

Since round 341 the video memory is mapped through port/runtime's
`port_host_map_twin` (`port/runtime/host_memory.h`: one block of memory
seen at two addresses, on either host), and `graphics_memory.c` has no
host call of its own for it. In lane 12's Windows link of the whole game
(`port/probe.py --windows-link`) the device's two files had the 28 names
that were missing; with the switch no name is missing: the game links
for Windows against either C library DLL (msvcrt and ucrtbase), with 0
names missing and 0 duplicate definitions. (The link is measured, not
run: no Windows host ran the image this round.)

## Files

| File | Calls |
| --- | --- |
| `graphics.h` | what the device's files share: the export macro, the device's words, video memory, resources, the state; since round 352 the compiled pixel program's calls (`port_pixel_plan_*`, `graphics_pixel.c`) and `PORT_RASTER_THREADS` (dropped in round 356: nothing read it); since round 353 the backend's calls for a clear of some channels, the copies back by kind and the shadow maps' raw depths; since round 354 the pixel stage triangle's places in the corners' buffer (`PORT_PIXEL_TRIANGLE_FLOATS`: three corners and a record), the plan's span calls and `port_pixel_plan_lods_triangle` (lane 2's) and `port_raster_finish` and `port_raster_wait` (the waits for the software path's queued draws), and their counts; `port_floorf`, floorf without the library call; since round 355 the shader key's `depth_read` (the early depth test's compare function), `PORT_DEPTH_READ_MARGIN` and `port_vulkan_depth_reading_shapes`; since round 356 the span's width `PORT_RASTER_SPAN` and `port_pixel_span_mode` (lane 2's, so its two files need no declarations of their own); since round 357 the memory's epoch (`port_memory_epoch`, `port_memory_changes`), and the counts of the memory compared with the backend's kept copies, of the shapes' and pipelines' lookups and of the textures' compares the epoch left out, and the vertex stage's calls for four vertices at once (`port_program_four_ready`, `port_program_run_four`, `port_program_four_counts`); since round 360 the count of the textures' images of bytes (`port_vulkan_texture_byte_counts`), the shader key's `first_lane` and whether the shaders read the first lane (`port_vulkan_first_lane`); since round 361 the subgroup's lanes where the shaders read the first lane (`port_vulkan_subgroup_lanes`); since round 362 the epoch moved for some memory alone (`port_memory_changes_of`), the kept textures over it marked (`port_vulkan_memory_marked`) and the busy tests' counts (`port_busy_counts`); since round 364 lane 2's round 250 calls (the clear, the copy and its wait in the queue's order, the wait for one memory, the corners' steps at once) and the four pixel-stage calls `graphics_raster.c` declared itself (`port_pixel_plan_begin_at`, `port_pixel_fog_hold`, `port_pixel_fog_holding`, `port_pixel_fog_word`); since round 365 the stand-ins' comment gone, the vertex stage's block (`PORT_PROGRAM_BLOCK`, `port_program_run_block`, `port_program_block_lanes`, `port_program_block_count`), the descriptor sets' counts (`port_vulkan_set_counts`), the state commands' (`port_vulkan_state_counts`) and the window's answer from the draws (`port_target_window_answer`, `port_target_window_answer_counts`); since round 366 the vertex stage's rows switch and counts (`port_program_rows_choose`, `port_program_row_counts`); since round 367 lane 2's round 252 call for the device's clip planes (`port_pixel_clip_planes`, which `graphics_raster.c` reads) and the counts of the record's planes (`port_vulkan_record_plane_counts`); since round 368 the counts of the triangles written in one pass (`port_vulkan_record_wide_counts`) and the host test's way in (`port_vulkan_record_triangles`), a block whose input rows its caller fills (`port_program_fill`, `port_program_rows_ready`, `port_program_run_filled`), the stream rows' counts and check (`port_stream_rows_counts`, `port_stream_rows_try`), and the vertex code's way and counts (`port_program_code_choose`, `port_program_code_counts`); since round 372 the shader key's `fixed` words (the `PORT_FIXED_` bits) and the backend's waits (`struct port_vulkan_waits`) |
| `graphics_device.c` | 18 calls: create, reset and release, presenting a frame at the presentation interval's pace and flipping the back and front buffers' memory (round 349) and keeping the display (and the vertical blank thread and its callback), the display filters, back buffer scale, gamma ramp, back, front and depth buffers, render target, viewport and clear; since round 363 the vertical blank's thread takes the runtime's alternate signal stack first (`port_host_fault_stack`, and `port_vblank_fault_stack` for the tests); since round 373 the blank's rate is read at every blank, and the memory of the frame buffers before a reset is given back |
| `graphics_target.c` | the pixels of the colour targets and the depth buffer (no game name of its own): which surfaces the device works on, the clears in memory, the draw's way to the rasteriser or the backend (a draw's lines and points made into triangles, round 343), keeping the backend's images and the memory in step, the frame file and its notes, and (round 350) each presented frame handed to the window (`port_window_frame`); since round 346 the cut at the eye's plane in the draws with no depth test, and the draws and clears of a swizzled 32-bit target (unswizzled into rows, drawn by the software path, swizzled back), which the notes list by the target's shape since round 347; since round 348 such a target's draws and clears go to the backend when it is on (`port_target_raster`: the software path's draws on a copy in rows), counted apart, and the check of its images at each frame; since round 351 the frame file's notes and picture are built in memory and written by a thread of the device's own (`port_frame_writer`), on Vulkan from the pixels the present's own commands copied; since round 353 a clear of some channels given to the backend to draw (`port_vulkan_clear_some`, the way through the memory only where it cannot), and three lines of notes: the copies back by kind, the clears of some channels drawn on the host device and the shadow maps' raw depths; since round 354 the weak `port_raster_finish` (nothing to wait for until lane 2's queue; taken out in round 365) and `port_raster_wait`, called before a software clear, around the swizzled copy in rows, at the top of a present and at the frame file, and the notes' line counting the waits; since round 355 the notes' line counting the shapes with the early depth test; since round 357 the test hooks (the back buffer's and the depth buffer's reads and the counts) wait for the software path's queued draws first, the memory's epoch moved on at a software draw or clear, the swizzled copy given back and a present, and three lines of notes (the memory compared with the backend's kept copies, the shapes' and pipelines' lookups, the textures' compares the epoch left out), and a fourth counting the vertices run four at once; since round 360 a line of notes counting the textures' images of bytes and of four floats; since round 361 a cut's triangles taken as the draw's list in place of a copy back (`port_target_swap`), the near plane's cut made only where a triangle has a corner short of it (`port_near_cut_needed`), and a line of notes telling whether the shaders read the first lane and the subgroup's lanes; since round 362 the epoch moved for some memory alone (`port_memory_changes_of`), a line of notes with the busy tests' counts, and the present's move of the epoch behind a switch (`HALO2_PORT_VULKAN_PRESENT_EPOCH=0` leaves it out; on by default); since round 363 a present leaves the memory's epoch where it is unless `HALO2_PORT_VULKAN_PRESENT_EPOCH=1`, the frame file's writer thread takes the runtime's alternate signal stack first (`port_host_fault_stack`, and `port_frame_writer_fault_stack` for the tests), and each draw on the presenting thread lets the window take its waiting events (`port_window_answer`); since round 364 the software clear handed to lane 2's queue where it takes it (`port_raster_clear`), the present with no wait of its own (the frame file waits when it takes a frame; the window's frame copied in the queue's order, `port_raster_copy`, and shown a frame behind), and weak stand-ins for lane 2's round 250 calls until they were linked (taken out in round 365, with lane 2's round 250 on main); since round 365 the window's answer within a long frame made from the draws and push runs only while the window was wanted at the last present (`port_target_window_answer`, and its counts for the tests) and a line of notes counting the pixel stage's descriptor sets made, taken again and the pools' resets, and one counting its state commands recorded and left out; since round 366 a line of notes counting the vertex blocks run in rows and by round 365's runner, and the rows' plans made; since round 367 a line of notes counting the record's planes made for the stages read alone; since round 368 a line of notes counting the triangles whose record was written in one pass, one counting the vertex blocks whose attributes were read into the rows, and one counting the blocks run by their program's own code; since round 369 a swizzled target's copy into rows and back made in lane 2's queue while the software path alone draws (`HALO2_PORT_SWIZZLED_QUEUE`: 0 the device's own after a wait each, `check` both compared, `open` the copy back alone the device's own), the frame file's writer's frame on the headless device copied in the queue (`HALO2_PORT_FRAME_FILE_QUEUE`: 0 the memory after a wait, `check` the copy compared with the memory after a wait), and a line of notes counting both and their checks; since round 370 the triangles outside the draw's rectangle left out and a draw with no other not made (`port_target_inside`, `HALO2_PORT_OUTSIDE`: 0 every triangle drawn), each wait for every queued draw counted by the step that asked, with its time, and lines of notes with these and with the waits for one resource's memory; since round 371 a clear of a frame left out passed over unless its target is a swizzled one (`port_target_passed`), and such a frame's present, which only hands the last drawn frame on; since round 372 lines of notes with how the visibility reads and the textures let go went and what the waits for everything were for; since round 373 a draw no cut touches goes to the backend by its triangles' places among its vertices (`port_target_draw_places`) |
| `graphics_frames.c` | which presented frames are drawn (round 371; no game name of its own): `HALO2_PORT_DRAW_FRAMES` and `HALO2_PORT_VISIBILITY_WAIT`, asked at each present for the frame after it; since round 374 `port_frames_fewer`, so that a drawn frame's targets are noted (`port_target_passed` in `graphics_target.c`) |
| `graphics_program.c` | the vertex stage (no game name of its own): the program memory the game loads its vertex programs into, and a vertex run through the selected program, instruction by instruction, on the host's processor; the fog output and (round 343) the point size output it leaves for the pixel stage; since round 352 each instruction decoded once into a step that fetches only the operands it reads (`HALO2_PORT_VERTEX_PLAN`: 0 the words' interpreter as before, `check` both compared at every vertex); since round 354 the address, exp and log steps take their whole numbers through `port_floorf` (`graphics.h`), not the library's floorf; since round 357 four vertices at once, one a lane of the host's four-wide float registers, each the same steps in the same order as one vertex alone, for a program that writes no constant and knows all its operations (`HALO2_PORT_VERTEX_FOUR=0`: one at a time); since round 358 the four-lane run's scalar operations 1 to 4 (the move, the reciprocal, the clamped reciprocal, the reciprocal square root) on all four lanes at once, with the same bits (`HALO2_PORT_VERTEX_WIDE=0`: lane by lane), a constant read once for all four lanes where it is not indexed, and only the outputs a vertex's result reads turned back to one vertex a lane; since round 365 up to 16 vertices at once in groups of four (`port_program_run_block`): each step taken out of the program once for the block and run on each group in turn, every lane the same operations in the same order (`HALO2_PORT_VERTEX_BLOCK`: a block's vertices, a multiple of four from 4 to 16; `0` one group, as before); since round 366 a block run in rows (`port_program_run_rows`): each part of each register one row of host registers, one for each group, each step of the selected program planned once (`port_program_plan_rows`: where each operand's parts lie, its sign, the parts each write takes) and run with its operands read where they lie, a step whose parts read nothing it writes writing straight into its rows, the products and sums single instructions that keep the NaN the words' interpreter keeps (`port_row_mul`, `port_row_add`), and an output the program never writes stored as its first value (`HALO2_PORT_VERTEX_ROWS=0`: round 365's runner); since round 368 a block's input rows filled by the caller (`port_program_run_filled`), and a starting value given only to the parts of the temporaries and outputs that something reads before the program writes them (`port_row_starts`, worked out with the plan), and on the 32-bit x86 Linux image each program's plan in rows written once as straight-line machine code for one group of four vertices, kept by the program's words (`port_row_code_write`, `port_row_code_find`; `HALO2_PORT_VERTEX_CODE`: 0 the loops as before, `check` both compared); since round 369 a constant read through the address register written into that code as well (`port_rc_indexed`; `HALO2_PORT_VERTEX_INDEXED`: 0 round 368's call), and the products and sums of the two runners of one vertex each one instruction with its first operand named (`port_word_mul`, `port_word_add`), so the NaN kept is the same however the file is built; the rows' starting values filled a whole row at a time (no call of the C library's fill), and the code's memory from the runtime's call for it (lane 12's round 297); since round 370 the address register's whole numbers are made once, where a program writes it (`port_rc_whole`), the Windows image runs the code too, and round 365's block runner takes its products and sums from the rows' named instructions |
| `graphics_raster.c` | the triangles (no game name of its own): a primitive's vertices to triangles (lines as parallelograms and points as squares since round 343, with the point sprite's coordinates), the near plane's cut, the cut at the depth range on z (round 345), the cut at the guard lines, the cull mode, and the software rasteriser (colours, texture coordinates and the fog factor weighed through 1/w; through the pixel stage and the depth and stencil tests when the draw needs them; a large draw shared between threads by rows); a triangle's texture coordinate planes, depth plane and planes of u/w and v/w for the level at each pixel, which the backend takes too; the window z's plane with the depth offset (round 346, `port_triangle_z_plane`, both paths' depth on z) and the cut at the eye's plane (`port_clip_eye`) |
| `graphics_pixel.c` | the pixel stage (no game name of its own): texture formats and their texels (swizzled, linear, palette, compressed blocks), address modes and filters, the mip levels and the level of detail (a triangle's, or a pixel's where it goes into the depth, and always a pixel's for a cube map and the dot-product reads), cube maps, volumes and their swizzled order (round 343), the texture modes (2D, volume, cube, coordinates as colour, the dot-product modes), the pixel program's register combiners and final combiner, the fog register's factor, the alpha test, the depth and stencil tests' state and compares, the depth offset (round 345), the stencil operations, the blend; the texel decoder the backend's texture images are made with |
| `graphics_vulkan.c` | the Vulkan drawing backend, off unless `HALO2_PORT_GRAPHICS=vulkan` (no game name of its own): the loader, the host device, an image per colour target and one for the depth and stencil buffer, the clears, the drawing pipeline and its SPIR-V shaders, the pixel stage's shaders made per shape and its draws (the textures as host images with their levels, samplers, a uniform buffer slot per draw, the blend, depth and stencil tests as pipeline state, a pass with the depth buffer), the copies to and from the memory, the images dropped when the game hands their memory on (round 343), a pass with the depth buffer's image alone for the draws that write no colour (round 346), an image of a swizzled target in rows, its pixels swizzled at the memory's side alone, and read as its own texture (round 348), the check; since round 349 a vertex ring of 32 MB and 4,096 uniform slots, the textures' hash in four lanes, a draw's render pass kept open for the next draw into the same target, and the counts of `graphics_time.c`; since round 350 two command buffers with a fence each, the present's commands given without a wait (`port_vk_submit`) and every other wait through `port_vk_flush`, which waits for them too; since round 351 an image kept for each shape of target over shared memory with the pixels carried from one to the next on the host device (the carry buffer), a target copied on the host device for a draw into it that reads it, and the rings in a part for each command buffer; since round 352 the depth buffer's words made on the host device for a draw that reads its memory as a colour texture (a compute shader), each texture's bytes compared at a draw with a copy kept from its last filling in place of their hash, the uniform buffer and the corners' buffer given to the vertex shader too, and the device's 64-bit integers in shaders turned on when it has them (`wide_integers` in the shader key); since round 353 a clear of some channels drawn through the drawing pipeline of its colour write mask, a shadow map's raw depths made from the depth image by the compute shader into a float image (`HALO2_PORT_VULKAN_SHADOW_RAW`, and `HALO2_PORT_VULKAN_CLEAR_SOME` for the clears: 0 the way through the memory), a change stamp for each image so that depths made at one draw serve the next while it is unchanged, the copies back counted by kind, and a parked depth image's words carried on the host device (`HALO2_PORT_VULKAN_DEPTH_CARRY`); since round 354 a pixel stage triangle written as three corners of 32 floats and a record of 64 (160 floats, was 288), with one over its area and one over each corner's w worked out once a triangle, its pipelines with no vertex input, and a wait for the software path's queued draws before the backend reads or writes the memory; since round 355 the depth attachment's read in order asked of the host device (`HALO2_PORT_VULKAN_DEPTH_READ=0`: not asked), the depth image's view of its depth part as binding 7, the pass with the colour image and the depth buffer's with the depth image as its second input attachment, and the shapes with the early depth test (`port_vk_depth_read_of`: on z or w, the pass with colour, the function, the stencil left as it was); since round 357 the shapes' and the pipelines' tables searched by each key's hash first (a key compared whole only with an entry of the same hash), the counts of the memory compared with the kept copies, and a texture's bytes compared once in each of the memory's epochs (`HALO2_PORT_VULKAN_TEXTURE_EPOCH`: 0 at every draw as before, `check` at every draw with the misses counted), the epoch moved on where the backend writes the memory; since round 359 a triangle's levels of detail on the flat stages alone behind a switch (`port_vulkan_flat_lods`; `HALO2_PORT_VULKAN_FLAT_LODS`: 1 so, unset or 0 on every stage as before, `check` both ways and compared); since round 360 a texture's image of bytes where each channel is a whole number over its divisor, every texel checked as it is written, with each stage's divisors in the uniforms (`port_vk_texture_divisors`, `port_vk_texels_to_bytes`), behind a switch (`HALO2_PORT_VULKAN_TEXTURE_BYTES=1`; unset or 0, four floats for every texture as before, the default), and on llvmpipe the instance at Vulkan 1.1 and the shaders' flat numbers from the subgroup's first lane (`port_vk_first_lane`, the shader key's `first_lane`; `HALO2_PORT_VULKAN_FIRST_LANE=0`: each lane's own, and the instance at 1.0, as before); since round 361 the first lane read only where the device's subgroup properties have the basic and ballot operations in the fragment stage (Vulkan 1.1's properties' second call, looked up by name), the subgroup's lanes kept for the notes, and the triangle loop's copy of the levels' planes made in line (`PORT_VK_COPY_INLINE`); since round 362 the memory each texture's kept copy was taken from (`kept_low`, `kept_high`), and the kept textures over some memory marked to be compared at their next draw (`port_vulkan_memory_marked`); since round 363 the window's copy buffers ask for host-visible, coherent and cached memory first (`port_vk_host_buffer_of`), host-visible and coherent memory when there is none; since round 364 the device's hook for memory the game hands on registered on both paths, before the backend's test, and the queued software draws on that memory drawn first (`port_raster_wait_memory`), and a triangle's three corners' steps in one call (`port_raster_snap_corners`), the corners' places on the step taken from those steps (`port_vk_from_step`), and the texture table's hint (`port_vk_texture_hints`, `HALO2_PORT_VULKAN_TEXTURE_HINT`); since round 365 the pixel stage's descriptor sets kept, one for each uniform slot of each part, and written again when the slot is (`port_vk_slot_sets`, `HALO2_PORT_VULKAN_SETS_KEPT`), where a set was made at every draw and the pool reset, and a draw's state commands recorded only where they change what the command buffer holds (`port_vk_kept_state`, `port_vk_state_forget`, `HALO2_PORT_VULKAN_STATE_KEPT`); since round 366 the triangle loop's levels' planes made first and not cleared (zeros written into the record only where none are made, `PORT_VK_ZERO_INLINE`), the depth plane worked out only where the levels' planes do not give it, and one over each corner's w and one over the area in one division of four lanes (`port_vk_four`), the record's bytes the same; since round 367 the draw's stages worked out once a draw (`port_vk_record_stages_of`), a triangle's planes of the coordinates over w made for the stages the shaders read alone (`port_vk_record_planes`: those a cube map or a dot-product read needs and the flat stages worked out at each pixel) with lane 2's four-lane steps in the same order, the record's copy of those stages alone, and the texture planes and levels left out of a draw with no stage on (`HALO2_PORT_VULKAN_RECORD_PLANES`: 0 lane 2's call and all four stages' copy as before, `check` both compared); since round 368 a triangle weighed through 1/w written into the corners' buffer in one pass from the SSE registers (`port_vk_record_wide`; the others one number at a time, `port_vk_record_one`), whether it reads past level 0 asked by its rho against the least that does (`port_vk_past_from`), the buffer's lines asked for six triangles ahead (`HALO2_PORT_VULKAN_RECORD_WIDE`: 0 one number at a time as before, `check` both compared), and of lane 2's planes only the stages their masks name copied; since round 371 the pixel stage's draw command is held back and the draws after it with the same state added to it (`port_vk_held_takes`, `HALO2_PORT_VULKAN_MERGE`: 0 each draw its own), and a visibility test's query and a frame's copy can be asked after without a wait; since round 372 each wait for everything counted by what asked for it (`port_vk_flush`'s cause), the visibility tests' queries in a ring read as they are finished, a test's count waiting for its own submission alone (`port_vulkan_queries_settle`), a texture let go once the draws that read it are finished (`port_vk_texture_settle`), and what a draw settles of its texture reads put into the shader's key (`port_vk_fixed_of`, `HALO2_PORT_VULKAN_FIXED_STATE`: 0 read from the uniform buffer as before), and the textures' images of fours (`port_vk_texels_to_fours`, `HALO2_PORT_VULKAN_TEXTURE_FOURS`: 0 four floats as before); since round 373 the stipple pattern in the pixel stage's uniforms, a triangle's record made from its places, and the shapes of the last run made ahead on a thread of their own; since round 374 an order between a pass and the commands around it, an image found by any byte of a texture or a lock (`port_vulkan_memory_range`), 64 bits for the draws' count, a second try for memory once the textures no draw needs are let go, the held pixels brought to memory before the backend goes off (`port_vk_go_off`), and room for 1,024 textures (`HALO2_PORT_VULKAN_TEXTURE_ROOM`) |
| `graphics_lod.h` | a cube map's face and place, and the level of detail of the reads whose place is worked out at the pixel (a cube map at a direction, a flat texture or a cube map at dot products, a cube map at a reflection): written once and compiled twice, as C arithmetic in `graphics_pixel.c` and as SPIR-V instructions in `graphics_shader.c` |
| `graphics_shapes.c` | the file of shapes kept from run to run (round 373; no game name of its own): opened, read, added to and mended; what a record holds is `graphics_vulkan.c`'s matter |
| `graphics_level.c` | a level's shapes, worked out from its loaded materials (round 377; no game name of its own): it walks the materials in the console's memory and gives `graphics_vulkan.c` the state, the shaders and the vertex layouts each will be drawn with, before the level's first frame; since round 378 the likeliest to be drawn first |
| `graphics_own.c` | the passes the game draws with no material (round 378; no game name of its own): 49 pixel programs, the fog's ramps put together by their steepness, and the 84 ways they are drawn, read from the game's own functions (each program names its function), given to `graphics_vulkan.c` as `graphics_level.c` gives a level's |
| `graphics_shader.c` | the backend's pixel stage shaders (no game name of its own): SPIR-V words made from a pixel program's shape, the texture modes, the textures read at an explicit level of detail with the shader's own filter, address modes and border colour (round 342), the pixel's colours and coordinates weighed from the triangle's corners (round 342; since round 343 on any host, the edges in pairs of 32-bit integers) (worked out at the pixel where the corners' w differ, inside a branch, and always for a cube map and the dot-product reads), a cube map as six layers with the face chosen in the shader, a volume as layers with its eight texels weighed in the shader (round 343), a depth texture through the shadow compare at each texel (round 344), the combiners, the final combiner, the fog factor, the alpha test and the depth on w from the triangle's plane (on z too since round 346, from the z plane), step for step as `graphics_pixel.c` works them; since round 354 the vertex shader reads its corner and its triangle's record from the corners' buffer by the vertex's number (no vertex inputs), and the weighing through 1/w takes one over the area and one over each corner's w from the buffer instead of working them out at every pixel; since round 355 the depth word worked out first and the early depth test (`port_depth_whole_ids`, `port_depth_test_ids`), and lane 2's four speed changes of its round 240 (the wide edge to a float in six steps, the texel bytes' conversion behind a branch, the corners read four floats at a time, the short paths for wrap and clamp); since round 359 a float taken to a whole number in whole-number steps on its bits (`port_whole`; `HALO2_PORT_VULKAN_WHOLE_BITS=0`: the host device's conversion, as before); since round 360 an image of bytes' channels each divided by the stage's divisor (`port_tap_bytes_ids`, the uniforms' vectors 50 to 53), and a cube map's texels through the same step; with the key's `first_lane` the triangle's flat numbers (input 8) read from the subgroup's first lane (SPIR-V 1.3's broadcast of the first lane, the module at version 1.3 with its two capabilities); since round 372 a number of the uniform buffer that the key's `fixed` words settle is a constant in the shader (`port_uniform_fixed`), the level of detail is left out where a stage has one level and one filter, whole numbers known to be in a range are taken from a float in 2 to 9 steps (`port_small`, `port_step_whole`, `port_places_ids`), and a filtered read of an image of fours takes its four texels from one fetch (`port_four_fetch_ids`); since round 373 the stipple pattern's holes |
| `vulkan_api.h` | the part of the Vulkan interface the backend uses, declared from the public specification (the host needs no Vulkan development package); the fence and its four calls since round 350; the image-to-image copy since round 351; the compute pipeline, its dispatch, push constants and the memory barrier since round 352; the 32-bit float format, the red part's swizzle and the buffer-to-buffer copy since round 353; since round 355 the extension's two flags for the depth read in order; since round 360 the 1.1 version and the image of bytes' format; since round 361 the properties' second call's structure with the subgroups' properties chained to it, and its constants; since round 363 the cached memory kind |
| `graphics_push.c` | 13 names: the push buffer size and segment size, the space requests, the start and end of a push, fences, the lazy vertex state, the kick, the busy test, the vertex cache flush and callbacks; since round 354 the busy test and a callback wait for the software path's queued draws first; since round 357 the busy test and a callback (after it runs) move the memory's epoch on |
| `graphics_visibility.c` | 2 calls: ending a visibility test and reading its result; the pixel count the game's own push words clear and turn on, the draws' pixels added to it (the software path's, and the backend's occlusion queries'), the log of a run's tests; since round 354 a draw's count, while a test counts, waits for the software path's queued draws first; since round 369, with the software path alone, a test's draw stays in lane 2's queue and its count comes later (to the running count, or through the ring of 2048 serials to the test that took it), the result's read waiting for the test's last draw alone; since round 371 the last known count of each slot, which a test of a frame left out answers, and where the reads do not wait (`HALO2_PORT_VISIBILITY_WAIT`) any test whose count is not there yet; since round 372 a read asks the backend for its own test's queries alone |
| `graphics_resources.c` | 22 calls: creating textures (2D, cube and volume; swizzled and linear) and palettes, the palette header, register and release, busy and block, the lock and unlock calls of textures, cubes, volumes, palettes and surfaces, surface levels, descriptions, and finding a surface within a texture; since round 354 the locks, the busy test and the waits wait for the software path's queued draws first; since round 357 the locks, the unlocks, the busy test and the waits move the memory's epoch on; since round 362 the busy test of a texture or a surface marks that resource's own memory alone, widened to whole pages (`port_busy_memory`; `HALO2_PORT_VULKAN_BUSY_OWN=0`: the whole epoch, as before), and the busy tests' counts (`port_busy_counts`); since round 364 a busy test of a texture's or surface's own memory waits only for the queued software draws on it (`port_raster_wait_memory`), a test of everything for all of them |
| `graphics_state.c` | 27 calls: render and texture-stage states, the shader constant mode, pixel shaders, vertex constants and programs, stipple, scissors, depth clip planes, textures, palettes and indices |
| `graphics_draw.c` | 9 calls: begin and end, the five vertex data forms (each vertex through the vertex stage, the primitive drawn at its end), and drawing vertices and indexed vertices from the vertex streams; and the reader of the push words the game writes itself; since round 352 a draw through indices runs each index's vertex once (`HALO2_PORT_VERTEX_REUSE=0`: every vertex run); since round 357 a draw from the streams gathers the vertices it runs four at a time for the vertex stage, and copies its reused vertices once all have run; since round 358 a draw from the streams works out where each attribute is once, and each vertex reads only its attributes (`HALO2_PORT_STREAM_PLAN`: 0 at every vertex as before, `check` both ways at every vertex, compared); since round 361 a stream's float attributes read a float at a time in line, where a copy of their count called the C library for every attribute of every vertex; since round 363 each run of the game's own push words lets the window take its waiting events (`port_window_answer`); since round 364 a vertex's bytes, shorts and packed parts divided four at a time with one SSE division (`port_stream_lanes_out` keeps the parts the count names), the same floats; since round 365 a draw from the streams gathers up to 16 vertices for the vertex stage's block (`HALO2_PORT_VERTEX_BLOCK`'s number, four with `0`), and the window's answer is asked through `port_target_window_answer` (only while the window is wanted); since round 368 a block's attributes read four vertices at a time straight into the vertex stage's rows, only those the program reads (`port_stream_rows_fill`, `HALO2_PORT_STREAM_ROWS`: 0 a vertex at a time as before, `check` both compared); since round 371 a draw of a frame left out returns before its vertices are read, but for one into a swizzled target, and one whose vertex program writes constants runs its vertices |
| `graphics_memory.c` | the video memory window (mapped at its two addresses through port/runtime's calls), format sizes, face and level layout, the headers the device creates (no game name of its own); since round 363 a resource's memory given back (`port_resource_free`) waits first for the software path's queued draws (`port_raster_wait`); since round 366 the level layout's walk (`port_container_level`) stops at the level asked for on the first face, and takes the format's bits once a call |
| `graphics_record.c` | the push recorder: off unless `HALO2_PORT_PUSH_RECORD` names a file (no game name of its own) |
| `graphics_time.c` | where a frame's time goes (round 349; no game name of its own): the drawing thread's time split into the device's parts (the game's own code being the time in none), the waits for the host device by the part that asked, and what the backend recorded (render passes, framebuffer switches, barriers, copies); totals in the frame file's notes, a row per presented frame with `HALO2_PORT_GRAPHICS_TIMES`; since round 351 the measured thread is kept by its id, with no thread-local variable; since round 357 the parts are timed only when the times' file or the frame file asks (no clock read otherwise) |
| `device_test.cpp`, `test.h`, `test.py` | the test and its build (since round 346 `test.py` also wants `pixel_test.cpp`'s depth words, the checksums of the light passes' map after each of its checks, the same in every way; since round 350 the window's line at the end of each frame test, its runs on the dummy driver and the presents without a wait; since round 351 the frame file written off the frame's path with no interval, and a run of each frame test with the rings' parts used up every few triangles; since round 352 the draw and pixel tests' runs with the vertex stage as before and with its check, the frame test's run with the notes alone, and the pixel test's run on Vulkan with the textures' hash); since round 353 the frame file without a number found among the frames whose checksums the `drawn N` lines give too; since round 354 the waits for the software path's queued draws in each frame test's headless, Vulkan and checked runs (step 25); since round 355 the pixel test's run on Vulkan without the early depth test and the count of the shapes with it (step 26); since round 356 the frame file without a number checked as the frame its notes name, and the draw and pixel tests' runs at the frame each knows only by its drawn line (step 27); since round 357 the pixel test's run on Vulkan with the epoch's check, and the count of the compares the epoch left out (step 28), and the draw test's vertices four at once (step 29); since round 358 the draw test's scalar steps on four lanes at once and its stream reads worked out once a draw, with their checks (step 30); since round 359 the pixel test's run on Vulkan with the flat stages' levels of detail checked against the old way, and the host tests' lines by kind (step 32); since round 360 the pixel test's frame 11 (every format of the game's bitmaps through both filters), the count of the images of bytes and the pixel test's run on Vulkan with the textures' images of bytes, and its run with the flat numbers from each lane (step 33); since round 361 the drawn checksums of every run outside the check against its own path's plain run (a difference fails), and the subgroup's lanes where the first lane is read (step 34); since round 362 the pixel test's busy test on its texture's own memory and its runs on Vulkan with every busy test moving the whole epoch, with the vertex words' busy tests on their first page, and with the presents leaving the epoch (step 35); since round 363 the vertical blank thread's alternate signal stack, the frame file's writer thread's in the runs that write through it, and the run with the presents moving the epoch (the switch at 1, as before round 363) where round 362's run left them out; since round 364 no wait at the tops of the presents, the headless window shown at the present or a frame behind it, and `device_test.cpp`'s lock before it reads a clear's pixels (step 37); since round 365 the pixel test's run on Vulkan with a descriptor set made and every state command recorded at every draw (both switches at 0) and the two counts' checks, the window's answers counted in every frame test, and the random programs' blocks (step 38); since round 366 the host test's environment without the vertex stage's rows and block switches, and the random programs in rows (step 39); since round 367 the pixel test's run on Vulkan with the record's planes compared with lane 2's call, and its counts' checks (step 40) |
| `record_test.cpp` | the push recorder's test |
| `host/program_test.c` | the vertex stage on random vertex programs (round 358): host C, built with the device's command and linked with its objects (one folder down, so the game's link never takes it): every operation, NaNs and infinities among the values, four vertices at once and one at a time, each vertex compared with the words' interpreter bit for bit by the vertex plan's check (step 31); since round 365 random programs in blocks of 1 to 16 vertices too, each vertex compared with the words' interpreter and with the same vertices run four at a time (step 38); since round 366 random programs in blocks of 1 to 16 run in rows and by round 365's runner, each vertex compared between the two and with the words' interpreter (step 39); since round 367 a constant changed now and then between blocks of one program (a new value, or a zero's sign alone; step 40); since round 368 each block in rows by the loops and by the program's own code, and programs loaded in turn (step 41) |
| `host/lod_test.c` | the Vulkan backend's levels of detail on the flat stages alone (round 359): host C, built and linked as `host/program_test.c` is: 400,000 random triangles (random stages, settings and coordinate changes, NaNs and infinities among them), each worked out both ways, the levels compared bit for bit and the answer past level 0 compared (step 32) |
| `host/wide_test.c` | the Vulkan backend's record of a triangle in one pass (round 368): host C, built and linked as `host/program_test.c` is: random draws of random triangles written both ways and through the switch's check, every float a shader reads and the count past level 0 compared (step 41); since round 373 a record made from places compared with one made from triangles written out (step 52) |
| `host/limits_test.c` | the device at its limits (lane 7's round 348): host C, built and linked as `host/program_test.c` is: a draw that names a vertex past the end of the console's memory, or the last one before it; a primitive with more vertices than there is room for, and a host that gives no memory; words of the game's own between two vertex calls; textures and palettes let go while a stage has them; the memory in use after thousands of textures, resets and devices; no thread for the vertical blank; notes from four threads at once |
| `host/vulkan_watch.c` | the watch of `watch_test.cpp` (round 374): host C, built as a shared library with the loader's name, which the run finds first. It passes each call on to the host's loader and checks the order of the commands' reads and writes (passes, copies, dispatches, barriers), the images' layouts, what is let go while in use, and the processor's reads of slow memory; its settings (`WATCH_`, at its head) take an order away, limit the memory, fail a call from the n-th on, or give made-up cards; since round 380 also a wait that never ends, memory with no address, and a small limit of layers |
| `host/shapes_test.c` | the list of shapes kept from run to run (round 373): host C, built and linked as `host/program_test.c` is: the file read back in the last run's order, cut off, damaged, of another record size and of another kind, and random runs against a model (step 51) |
| `host/stream_test.c` | the vertex streams' attributes read into the vertex stage's rows (round 368): host C, built and linked as `host/program_test.c` is: random attributes over random bytes, half of them ending where the memory does, read both ways and compared bit for bit, and random programs run with their inputs filled into the rows and given as registers, every vertex compared (step 41) |
| `frame_test.cpp` | the frame's pixels, run on the headless device and on the Vulkan backend; the backend's image dropped when the game hands its memory on; since round 349 the flip (the test keeps a copy of each buffer and compares the frame presented through a lock of the front buffer; `draw_test.cpp` the same); since round 353 the clears of some channels drawn on the backend's image with no copy back; since round 363 a line with what the frame file's writer thread got from `port_host_fault_stack`; since round 369 its every-frame run on the headless device takes its frames from the queue, and one more such run has the queued frames' check (step 42) |
| `frames_test.cpp` | the frames left out and the visibility tests answered without a wait (round 371), on both paths and with the backend's check; the frame file and the window with frames left out (step 45); since round 372 what the visibility reads wait for (step 48) |
| `merge_test.cpp` | draws next to each other with the same state made as one on the Vulkan backend (round 371): random runs of small draws with a change or another command between some of them, drawn both ways and compared (step 46); since round 372 more textures than the backend keeps images for, and 96 squares whose texel reads all differ (step 48) |
| `behind_test.cpp` | frames handed on, and one resource's memory waited for, while the drawing thread is behind (round 370): whole-frame blended quads on one drawing thread, the frame file's and the window's frames compared with the same scenes read through a lock, a lock and a busy test that must not wait and a lock that must (step 43) |
| `outside_test.cpp` | the triangles left out because they lie outside the draw's rectangle (round 370): random triangles in and around a small viewport, drawn with the leaving out and with every triangle, the pictures and the depth buffers compared, on both paths and with the backend's check (step 44) |
| `stipple_test.cpp` | the 32 by 32 stipple pattern's holes (round 373): random patterns on random draws, on both paths and with the backend's check (step 50) |
| `watch_test.cpp` | the faults of the backend lane 1's review found (round 374), a part for each, run through `host/vulkan_watch.c` (step 54); since round 375 the blanks of a stop, on both paths (step 55); since round 376 the card lost and opened again, and the program stopped for seconds (step 56); since round 377 the counts that come round after days (step 58); since round 379 which card draws after a loss (step 65) |
| `levels_test.cpp` | levels one after another (round 377, step 59): a made-up level's materials laid in the console's memory, its shapes made ahead and drawn, damaged materials passed over, and the program's memory level from one level to the next as pipelines are given back; since round 379 a device that is slow or refuses, and a list longer than the room (step 66) |
| `room_test.cpp`, `host/watch_ask.c` | the backend as time passes and as the card's memory runs short (round 379, step 67): lane 15's tests, with `levels_test.cpp`'s level and a clock the program moves on; the small library through which the program asks the watch and tells it what to refuse; since round 380 a device that does not answer, the program's own memory where the processor draws, the corners' memory, and pipelines handed from level to level (steps 69 and 70) |
| `twosided_test.cpp`, `gamma_test.cpp` | the colours of a triangle's two sides, and the brightness curve the game sends (round 379, step 68): lane 13's tests |
| `own_test.cpp` | the game's own passes (round 378, step 61): each drawn on real pictures, on both paths, with its pipeline made ahead, given back and made again for a level |
| `water_test.cpp` | the game's water (round 376): texture mode 6 and textures of pairs of signed bytes, on both paths and with the backend's check (step 57) |
| `draw_test.cpp` | the first geometry: immediate primitives (lines and points among them), push words and draws from vertex streams through the game's built-in vertex program, run as `frame_test.cpp` is; since round 352 the vertices a draw through indices reuses; since round 357 the count of the vertices run four at once at its end; since round 358 the counts of the scalar steps on all four lanes at once and of the stream draws whose reads were worked out once; since round 364 the fourth frame (the frame file's) presented straight after its draws and read after the present, and the list from the streams reading every other kind of part into registers the game's program does not read (step 37) |
| `pixel_test.cpp` | the pixel stage: the game's font and pixel program, texture formats, filters, blend modes, the alpha test, the cull mode, the depth test, colours and texture coordinates weighed through 1/w, the stencil test and operations, cube maps and the dot-product texture modes, the mip levels (a cube map's and the dot-product reads' too), a cube map on a flat stage, a flat texture on a cube stage, volumes, a volume on a cube stage and a shadow map (round 344), the light passes' depth range and depth offset (round 345), slanted casters, the eye's plane with no depth test and a swizzled render target (round 346), a swizzled target drawn by the backend and read back as a texture (round 348), triangles far outside the window, border colours and fog, a point sprite, the backend's host shaders and its pixel stage draws, run as `frame_test.cpp` is; since round 351 two targets of different shapes over one block of memory, and a target read as a texture by a draw into it; since round 352 the depth buffer's memory read as a 32-bit colour texture, and a texture written again between two draws of a frame; since round 353 a shadow map drawn again and read in two draws with no lock between, and a depth target's image parked for a colour target over its memory; since round 355 the count of the shapes with the early depth test at its end; since round 357 the wait before the texture written again (as the game waits), and the epoch's counts at its end; since round 360 frame 11, every format of the game's bitmaps (random texels, swizzled and linear, the blocks and the palette) through the point and the linear filter, and the count of the images of bytes at its end; since round 361 the subgroup's lanes printed beside the first lane; since round 362 a busy test on a texture, its memory written, and the two textures drawn again (step 35); since round 365 the counts of the descriptor sets made, taken again and the pools' resets, and of the state commands recorded and left out, at its end (step 38); since round 367 the counts of the record's planes at its end (step 40); since round 369 the queued copies' counts at its end (step 42) |
| `game_graphics_test.cpp` | the game's own graphics code (two `src/` files) on the device |

## How the game's objects find the device

As in port/runtime: a standard call (`_Name@N`) gets that spelling as the
assembler name of a host `stdcall` function, declared with the type of the
platform header's declaration (`PORT_GFX_EXPORT`), so a definition that
disagrees with the header does not compile. The game declares a few names
itself, in a namespace it declares locally (in unknown_015d00.cpp,
unknown_020560.cpp, unknown_01cf50.cpp and unknown_023540.cpp; the palette
header call in unknown_0158f0.cpp); the device
defines those under their Microsoft names directly (`graphics.h`), with the
convention each is called with (the lazy vertex state call is a member, a
this-call).
The data the game reads and writes by name (the device pointer, the state
tables, the dirty flags, the simple render states' words) are plain C data.

The platform headers' C++ parts (the resource classes' members, the
device's static members) are inside `#ifdef __cplusplus`; C sees the same
headers with the base's words spelled out at the same offsets, so the
device is checked against the very declarations the game is compiled with.

No graphics call goes through a table of functions: the game calls the
device through plain functions (and member forms that forward to them,
declared in the platform headers).

## The device object and the push buffer

The device pointer and the game's `g_5093b0` point at one block of 0x2000
bytes. The game reads and writes three words of it itself: the push
pointer (+0), the push limit (+4) and a flag word (+8) (function_1ef70,
function_1ed70, function_015d00); the depth clip planes go at +0x1c10,
+0x1c14 and +0x1c18 as the game's build stores them (function_13450).

The push buffer is host memory of the size the game's push
buffer size call gave (0x100000, function_12560), with room past the limit: function_015d00
writes up to 0x80 words beyond it. Every space request (`MakeSpace`,
`MakeRequestedSpace`, `BeginPush`) returns room for what was asked; when
the rest of the buffer is too short, the buffer starts again from the top
and what the game wrote is dropped, as if the graphics unit had read it at
once. A request larger than the whole buffer gets a larger buffer.

## Video memory

The game keeps a resource's data word as a **physical address**: it reads
it at `data | 0x80000000` (function_439d0, function_015cd0), reads locked
bits at `bits | 0xf0000000` (function_13f10, function_13d80) and stores its
own data as `address & 0xfffffff` (texture_cache_bitmap_build_texture). Its
own physical memory runs from 0x61000 to 0x3145000 (function_12b400, held
by port/runtime from start-up). The device takes the rest of the console's
64 MB, 0x3145000 to 0x4000000 (about 14.7 MB), for what it creates: one
block of memory seen at 0x83145000 and again at 0xf3145000, mapped when
the program starts (before the game's large allocations can take the
addresses) through port/runtime's call for a block at two addresses
(`port_host_map_twin`, since round 341; on Windows, where a view starts
on a 64 KB boundary, the block starts 0x5000 lower and is that much
longer). The device's start-up runs after the runtime's own (which holds
the game's memory first). The host's address randomisation sometimes puts
the C library or the loader inside the second range (a 32-bit process's
libraries land anywhere from about 0xf0000000 up; one start in ten), and on
Windows a library or another program's part can sit there. The runtime then
starts the program again, before anything is printed, until every fixed
place is its own (since its round 309; port/runtime/README.md, "The fixed
places"); on Linux the process keeps its id, arguments and environment.
(Until round 380 `graphics_memory.c` did it itself on Linux with an older
runtime.)
Frame buffers, palettes and created textures come from there, so the game's
conversions land on the same memory. The window holds the frame buffers
(3 x 1.2 MB at 640 x 480), the palette and the render textures the start-up
creates with room to spare.

## Formats and sizes

Sizes come from the game's own tables: `g_450768` maps the game's bitmap
formats to the device's (row 0 swizzled, row 1 linear), `g_453550` gives
each bitmap format's bits per pixel; function_1d4b0 lists the linear
formats; the compressed ones (4 x 4 blocks) are those whose bitmaps the game
rounds up to 4 (bitmap formats 14 to 16). Formats no table lists are taken
as 32 bits (the game's other device formats, 0x33, 0x36, 0x3f and the depth
formats 0x2a and 0x2b, are 32-bit).

Headers follow the game's own: the common word holds a reference count
(bits 0-15), the type (bits 16-18: 3 palette, 4 texture, 5 surface) and
bit 24 for a resource the device created (0x1040001 for a created texture,
as the game's inlined creation writes); the format word holds the
dimensions, format, levels and log2 sizes
(texture_cache_bitmap_build_texture); a linear header's size word holds
the width - 1, height - 1 and pitch / 64 - 1 (function_12d6d0;
function_14600's 0x271df27f is 640 x 480 at 2560 bytes a row).

## Choices where the game's code shows no value

- **The vertical blank:** a thread of the device's calls the game's
  callback at the presentation block's rate (60, or the 50 the settings
  give a 50 Hz standard; read at every blank since round 373, so a reset
  to another rate counts from the next one), with +0 the blank's number and
  +4 the number of frames presented. The game's main loop spins on the count the callback
  keeps (main_time_wait_for_vblank), so the callback must run.
- **Swap** paces the frames as a display would, from the presentation
  block's interval: function_128c0 asks for one or two blanks a frame (its
  modes 1 and 2, with 0x80000000 added when the settings let a late frame
  show at once), 0 (its default mode: one blank), or the immediate value
  alone (its mode 0, and function_12490's first device: no wait). A frame
  is shown that many blanks after the one before it and Swap returns then;
  a late frame does not wait. The game needs the pace: its loops
  (function_12b6f0, loading_screen_idle, function_223240) call
  main_time_wait_for_vblank, which waits only when the game is more than a
  frame ahead, then present; without a pace the whole-game run presented
  thousands of frames a second. Then Swap counts the frame and, since
  round 349, flips: the back and front buffers exchange their memory (the
  surfaces stay the headers the game holds; their data words and memory
  change places). The game's code shows the flip: function_14600 makes a
  texture view over each buffer's memory once (g_509354[0] over the back
  buffer's, [1] over the front buffer's), and function_14f60 reads "the
  back buffer" as g_509354[(g_485aa0 - 1) % 2] and "the last frame" as
  g_509354[g_485aa0 % 2], g_485aa0 starting at 1 and counted up by
  function_13f10 right after its Swap. Before round 349 the back buffer
  stayed the same memory and the front buffer was memory nothing wrote, so
  on every other frame the game's views read and wrote the wrong buffer
  (lane 3's round 388 found every other menu frame black). The backend
  keeps an image per memory, so each image goes with its memory.
  Measured on the whole game's menus (the frame file sampled as the runs
  went, its newest frame at most once a second): without the flip, 67
  frames sampled, the odd-numbered ones 74% black pixels on average and
  the even ones 3%; with it, 154 frames sampled in two runs (one with the
  check), 0.2% for both.
- **Reset** keeps the frame buffer surfaces the game holds; a new size gives
  them new memory in place and keeps the old memory for the views the game
  made of it, until a buffer of that size is made again or the device is
  released (since round 373; before, it was never given back).
- **Release** of the device frees its buffers and stops the vertical blank;
  the callback and the push buffer size stay for the next device (the game
  creates one, releases it after the first frame, and creates another).
- **Busy and fences:** nothing is ever busy; a fence is a growing number.
- **The push buffer callback** (function_24970) runs at once, on the
  caller's thread: the device has reached that point of the buffer.
- **Visibility tests** (since round 340; "The visibility tests" below):
  the end call stops counting as well (no caller draws for a test after
  its end, and the next test clears the count first); a result is always
  ready (the device finishes the backend's queries when the test still
  waits for one); the timestamp is the frames presented when the test
  ended (the callers read it into a local and use it no further); an
  index never ended reads 0 pixels; an index of 2048 or more (no caller
  passes one: function_20bb0's are below 1533) gets E_FAIL; a report
  clear other than 1 (no writer in the game) is passed over and counted.
- **The simple render states' words:** the game shows one entry (0x40300
  for the alpha test, function_4fe20); the others are the port's own, one
  word each, the method 4 bytes apart per state, so each names its state.
- **The render state table** has 0x100 entries (the highest state the game
  names is 0x9f), the texture state table 4 stages of 32 (function_1cf80
  sets textures on stages 0 to 3); graphics_push.h declares both bounds
  (`PORT_RENDER_STATE_COUNT`, `PORT_TEXTURE_STAGES`), so the definitions
  and any stand-in for them have the same size.
- **A created texture's layout:** levels one after the other from the
  largest, each 128-byte aligned, a cube map's six faces one after the
  other.
- **References:** the frame buffers belong to the device (the game's
  releases never free them); a level's surface holds a reference on its
  texture; a header the game built itself only loses the reference.
- **The light passes' depth state** (round 345; the section on the light
  passes' depth range below): the depth clip control's lowest bit (the
  game's 1, for the depth passes into the shadow map) leaves out the
  depths outside 0 to the largest, as a cut of the triangle before the
  division, which leaves out its parts at or behind the eye too; any
  other value (the game's 0x10 and 0) holds a depth outside the range at
  its end. The depth offset is the offset plus the slope times the
  depth's largest change across one pixel, in x or in y, in steps of the
  24-bit depth, with the depth test on z alone.
- **The casters on the backend, the eye's plane and swizzled targets**
  (round 346; the section below): a draw that writes no colour with
  the depth or stencil test on is drawn in the depth buffer's pass alone;
  with no alpha test its shape leaves out the program, fog and
  textures, since nothing they give is written or tested. The depth on z
  is the plane's, summed in the software path's order in both paths. A
  draw with no depth test is cut where w reaches 1/65536
  (`PORT_EYE_NEAR`), and a triangle with a corner whose x, y, z or w is
  no finite number is left out. A swizzled 32-bit target (formats 0x06
  and 0x07) is drawn and cleared by the software path, in rows (since
  round 348 by the backend on its own image in rows when it is on).
- **The swizzled target on the backend** (round 348; the section
  below): the backend's image of a swizzled target is read as a
  texture only where the read is of the target's whole level 0 in its
  swizzled format and no level past 0 is read (a texture with more
  levels is read from the memory, after the image's pixels come there);
  the check counts an image of a swizzled target whose pixels are at
  most one step apart in a byte from the memory's as near, not as
  different, as it does a frame's blended pixels.
- **The draws:** the immediate primitives and the game's own push words
  are drawn (the first geometry, below); the draws from vertex streams
  and index lists are counted. **The clear** is done, its depth and
  stencil parts too (next section).

## The frame's pixels: the clear, the viewport and the game's own writes

Round 334's step, the first of the drawing backend, needs no shader.

**What the game's code shows.** The clear covers the viewport, not the
target: when the picture is letterboxed, function_14b60 first calls
function_14ac0, which sets the viewport to the whole 640 x 480, clears,
and puts the saved viewport back before the caller's own clear. All
seven clear calls pass no rectangles. The flag word is built by
function_14b60 from the game's own flags: its bit 0 gives 0xf0 (the
colour), its bits 1 to 4 give 0x10, 0x20, 0x40 and 0x80 (one channel
each), its bits 5 and 6 give 1 and 2 (depth and stencil). It is the
graphics unit's clear word, whose channels the public register
descriptions give as red 0x10, green 0x20, blue 0x40, alpha 0x80. The
colour is a 32-bit word, alpha in the top byte, then red, green and blue
(the game clears a normal map's target to 0x8080ff, the flat normal),
and a 32-bit frame buffer pixel is the same word (function_13d80 writes
one word a pixel). The game makes its own headers over the frame
buffers' memory (function_14600: the back buffer's words over the depth
buffer's data as a colour target, function_14bc0's case 3), so a target
is known by where its pixels are, not by its header.

**The target layer** (`graphics_target.c`) works on linear 32-bit colour
surfaces in the device's video memory (formats 0x12 and 0x1e: the back
buffer and the game's views). A clear of any other target (the 64 x 64
render textures, 16-bit ones) is counted, as before.

- **Headless:** the clear fills the viewport's rectangle (kept inside the
  target) of the target's memory with the colour word, or only the bytes
  of the channels asked for. The memory the game then locks holds the
  clear, and what the game writes there (function_13d80, through the
  0xf0000000 view) completes the frame.
- **Vulkan on:** the backend keeps an image off screen for each target
  (same size, a format whose four bytes are in the frame buffer's order,
  so every copy is byte for byte). A clear of all four channels is a
  clear command on the image, over the viewport's rectangle. Before the
  game reads or writes a target's memory (the lock calls and the pixel
  finder) the image's pixels are copied into the memory when the image is
  newer; from then on the memory counts as newer, and it is copied into
  the image before the backend works on the image again and when the
  frame is presented. A clear of some channels only is done in memory
  (the image's pixels come to the memory first), because a clear command
  writes all four. Commands are given to the host device, and waited
  for, when their result is needed.
- **The viewport** is the clear's rectangle; nothing else uses it yet.

**The switch and the host device.** `HALO2_PORT_GRAPHICS=vulkan` turns
the backend on when the first device is created; a line on the standard
error names the host device. `HALO2_PORT_VULKAN_DEVICE` picks the host
device whose name contains its value (`llvmpipe` is the software one);
without it the first device that is not a software one is taken, else
the first. The loader (`libvulkan.so.1`) is loaded by name at that
moment; when it, a device or any later call fails, one line says so and
the headless paths go on. Since round 342 the backend no longer asks for
the custom border colour extension (the shaders' own border colour made
it needless; `HALO2_PORT_VULKAN_NO_BORDER` is gone with it). It asks for
one of the host device's features where it has it: the occlusion
queries' exact count. (In round 342 it asked for 64-bit floats in
shaders too, for the pixel's weighing; since round 343 the shaders weigh
in 32-bit integers and floats, which every host device has.) The pixel
stage's shaders weigh each pixel's colours and coordinates themselves
(below); `HALO2_PORT_VULKAN_HOST_WEIGHING` set to anything leaves that
to the host device, as before round 342.
It asks for one extension where the host names it, the public
rasterization order attachment access one (and the instance extension
it needs): the colour passes then have the colour image as their input
attachment too, read in the order the pixels are drawn, and the shaders
blend themselves (below); `HALO2_PORT_VULKAN_HOST_BLEND` set to anything
leaves the blend to the host device's blend unit, as before round 342.
Since round 355 it asks the same extension for the depth attachment's
reads in order as well, and goes without them where the host refuses:
the pass with the colour image then has the depth buffer's image as its
second input attachment, and the shaders that work out their own depth
test it early (the section on round 355); `HALO2_PORT_VULKAN_DEPTH_READ=0`
leaves that out, as before round 355.

**The frame file.** `HALO2_PORT_FRAME_FILE` names a file that presented
frames are written to, with either backend: from the backend's image
when it is on (read back from the host device), from the back buffer's
memory when not. With `HALO2_PORT_FRAME_NUMBER=n` only frame n is
written (1 is the first frame presented since the program started);
without it the first frame is written and then the newest one at most
once a second (`HALO2_PORT_FRAME_FILE_SECONDS` sets another interval; 0
is every frame the writer is free for). Since round 351 the files after
the first are written by a thread of the device's own, off the frame's
path (the section on round 351, below); a numbered frame and the first
one are still written on the presenting thread, complete when the
present returns. The file is a 32-bit bitmap picture (a 54-byte header,
then the rows from the bottom one up, four bytes a pixel in the frame
buffer's order), written under a temporary name and renamed. Two runs
that present the same frame write the same bytes, whichever backend
drew it: that is the check of the backend against the headless device.
Beside the picture, under its name with `.txt` added, go the backend's
name, the frame's number and size and the target layer's counts at that
moment: clears done in memory, by the drawing backend and not drawn,
copies each way, frame files written, frames checked and frames that
differed. Since round 352 `HALO2_PORT_FRAME_NOTES=1` writes the notes
alone, with no picture (nothing read back for them, on the presenting
thread, at the same moments): for runs that want only the counts. With
no interval on Vulkan the writer's thread catches about every other
frame; `HALO2_PORT_FRAME_FILE_THREAD=0` writes every one (the section on
round 353, below).

**The check in one run.** `HALO2_PORT_GRAPHICS_CHECK=1` (with the backend
on) keeps the headless device's memory alongside the backend's image. A
clear is done both ways, on the image and in the memory. The image's
pixels never come back to the memory; what the game writes into the
memory is found by comparing the memory with a copy kept when the two
were last in step, and only the rectangle that changed is copied into
the image, so the rest of the image stays what the backend drew. At
every presented frame the image is read back from the host device and
compared with the memory byte for byte. A frame that differs is counted
and the first eight are noted on the standard error with the first
differing pixel; a line with the totals comes after the first frame and
every 600 frames. The check is right as long as everything the backend
draws has a twin in memory: the clears are done both ways, and since
round 335 the software rasteriser draws every triangle the pipeline
draws into the memory too, so the check compares the two rasterisers
(below). The depth and stencil image is compared with its memory at
every presented frame as well.

**Memory the game hands on (round 343).** The game lends memory and
takes it back itself: the texture cache lends blocks of its memory
(function_12d2f0) in which function_1dc40 makes render surfaces (the
title's surface 18 among them), takes them back (function_12d520), and
the next user writes the same memory (in lane 7's runs, the next level's
tag block). The backend kept an image of every target it drew into and
copied an image to the memory when a draw read the target as a texture
or a lock asked for it; with the lent surface's image still kept, it
wrote that old image over the tag block when a later draw named the
surface again, and the run stopped (stop 13). Every place the game
hands memory on calls the page-protection call over it (function_12d2f0,
function_12d520, function_1dc40, function_1db10, the low physical
allocator, the game state's start-up and two more callers), and
port/runtime's page-protection call (in `port/runtime/memory.c`)
passes each call on to one function the device registers through
`port_host_physical_protect_call` (`port/runtime/host_memory.h`): the
address, the length and the protection word. The backend
(`port_vulkan_handed_on`) then drops every image whose memory meets
those bytes, without copying it back: the game's own words in the
memory are what a surface made there again starts from. Every
protection counts (the game sets the same word on a lend and on the
taking back). The notes count the calls and the images dropped. In the
whole game's first 330 s the callback hears 59 calls and drops no image:
the title's lends happen before any draw, and the taking back that stop
13 needs comes at the level's switch, which this round's runs (stopped
at stop 8, below) do not reach; `frame_test.cpp` makes the case itself.

**The checks** (`frame_test.cpp`, 60 in each run, 15 of them the depth
buffer's): the frames are made as
the game makes them (function_14bc0's target and viewport, function_14ac0
and function_14b60's clears, function_13d80's grey pixels through the
0xf0000000 view, function_13f10's presentation), the test keeps its own
copy of what the frame must hold, and compares byte for byte both the
memory a lock gives and the pixels the backend holds: a letterboxed
picture; a smaller viewport that keeps the earlier frame around it;
viewports at, past and outside the target's edges; clears of one and two
channels; depth and stencil alone; 256 clears that take every channel
through every byte value, at the host's floating-point precision and at
the game's (53 bits); the game's colour view of the depth buffer's
memory; a 64 x 64 swizzled texture's level cleared whole and in a
viewport, each word at its swizzled offset (round 346; before it, a
clear of a target the device did not work on, counted), and a clear
after its target was released; 40 frames of the same calls in a fixed
pseudo-random order (clears of all and of some channels over viewports
in, across and outside the target, the whole-picture clear, the game's
rectangles), compared at every lock and every presentation; a reset to
another size; a second device after the first is released; and, with
the backend's check on, that every presented frame was compared and
none differed; and (round 343) a surface in lent memory drawn into, the
memory taken back and written by its next user, which must keep its
words (the image dropped, not copied back), a page-protection call over
other memory that drops nothing, and the surface made there again.
`device_test.cpp` has three checks of the clear under
its own name.

**In the whole game** (lane 7's `port/link.py --run`, which passes the
environment on): the frames the run reaches clear the back buffer once
and write function_13d80's rectangle, the game's own message about its
disc, which it shows because it has none of its files. With the check
on, every one of those frames' images equals the headless device's
memory, and a numbered frame's file is the same bytes from a headless
run and a Vulkan run.

**Three things to know about the backend as it is.** The clear colour
goes to the host device as four fractions, each a byte of the colour word
over 255. The Vulkan specification says a device gives back one of the two
bytes nearest the fraction times 255 and should take the nearer; the test
clears with all 256 levels of every channel and compares, on the host's
software device, and `HALO2_PORT_GRAPHICS_CHECK` makes the same
comparison on every frame of any run, so a device that rounds another way
shows as counted differing frames. The loader is built for the host's own
32-bit rules, where a 64-bit member of a structure sits on a 4-byte
boundary; `graphics_vulkan.c` checks the sizes of the structures that hold
one when it is compiled, so a build with another alignment (the switch the
game's own code is compiled with) stops there instead of handing the
loader structures it would read wrongly. And when a call fails in the
middle of a run the backend turns itself off with one note and the
headless paths go on; a clear the image held and the memory had not yet
got is lost for that one frame.

**The depth and stencil buffer (round 335).** The game asks for format
0x2a (function_12490, and function_128c0 unless g_485ac8 asks for 0x2b,
the floating-point depth, which is counted and not cleared); function_13f10
reads it at 4 bytes a pixel. The public register descriptions of the
graphics unit give a 24-bit depth above an 8-bit stencil in each such
word, the depth a fraction of the largest 24-bit number; the device keeps
that word. The clear's depth is a float from 0 to 1 (every caller passes
1.0 but function_14b60, which passes its caller's), taken to the nearest
24-bit step; its stencil a byte. Flag 1 clears the depth alone and flag 2
the stencil alone, each keeping the other, within the viewport as the
colour. Headless, the words are written in the buffer's memory. With the
backend on, the buffer has an image of its own: a 24-bit depth and 8-bit
stencil format when the host device has one (`llvmpipe` has), else a
32-bit float depth with the stencil (the word's depth as a fraction,
taken back to the nearest step); a pass with that one attachment clears
a rectangle of either part; the copies to and from the memory go through
the two parts (depths, then stencils) and are put back together as the
device's words. The game's colour view of the depth buffer's memory
(function_14600) clears the same memory, and a depth clear after it
starts from those words.

**What the step leaves out:** targets that are not linear 32-bit surfaces
(a clear of one is counted). Since round 337 the game's own render
targets are drawn and cleared too: they lie in its own physical memory,
from 0x61000 up to the device's window (function_12b400), where
function_1db10 takes them from the top of its physical allocator and
function_1df20 makes linear headers over them (function_1d770: one of
640 x 480, several of 320 x 240, two of 160 x 120); the scene's passes
draw into them and later passes read them as textures. Before that round
their draws and clears were counted as not done (221 primitives and 10
clears in the first 30 s of the title). Left out besides:
textures, pixel shaders, blending, the depth and stencil tests, culling,
points and lines, the draws from vertex streams (the first geometry
draws the rest, below); showing the frame in a window. A read of a
target's memory that goes through no device call (the game's own
`data | 0x80000000` reads) would not see what the backend drew since the
last lock; none of the frames the run reaches does that to a frame
buffer.

## The first geometry: the vertex stage, the triangles, the pipeline

**The vertex stage** (`graphics_program.c`). The game loads its vertex
programs itself (the program-load call at address 0,
function_1c590; its built-in program `g_43f2b0` through function_1c2e0
when a shader has none) and selects them
(the direct program-select call, function_1c710). A program is a
word whose bits 16 to 23 count its instructions (g_43f2b0: 0x00152078,
21 of them; function_1c2e0's byte count over 16 agrees), then four words
per instruction. The device keeps a program memory of 136 instructions
and runs each vertex through the selected program on the host's
processor: the vertex registers are the inputs, the 192 constants (the
game's addresses -96 to 95) the constants, and the outputs are the
position, the first colour (kept within 0 to 1) and the first texture
coordinates. The instruction fields follow the public, open-source
descriptions of the graphics unit's vertex programs, written out in the
file's own words; decoded that way, g_43f2b0 does exactly what the
game's constants are made for: it transforms the position by the four
rows function_35b90 writes at 81, multiplies by function_12fa0's
register -86 (half the width, minus half the height, 16777215 for the
depth) and by the reciprocal of w, and adds register -85 (the window's
centre plus 0.5). So the position output is already in the window, a
pixel's centre at its corner plus a half, and every vertex the game has
drawn so far ran with no operation the stage did not know. An
instruction's scalar result goes to its own temporary only when the
instruction has no vector operation; with one (even one that writes
only an output) it goes to temporary 1. The game's own programs show
it (round 336): the title scene's programs end with the same window
transform, its reciprocal of w paired with a multiply into a texture
output and read back from temporary 1's w; taken the other way, a third
of the scene's draws landed every vertex on the window's centre.
Two more rules of the stage came with lane 7's round 348:
- temporary register 12 and output 0, the position, are one place: what
  an instruction writes to either is read from both, and where one
  instruction writes both, the output's own value stands;
- nothing times anything is nothing, an infinity and a value that is no
  number too, as on the console's graphics unit. The host's own answer is
  no number: in the opening of map C it gave 34 vertices such a colour.

**The triangles** (`graphics_raster.c`). An immediate primitive's
vertices, at its end, become triangles: a list, a strip (every other
triangle turned round), a fan, a list of quads (two triangles over the
first corner's diagonal). Points and lines are drawn since round 343
(below; before, they were counted and not drawn). The
software rasteriser draws a pixel when its centre is inside, with the
corners taken to 1/256 of a pixel and a centre exactly on an edge drawn
for the triangle whose top or left edge it is, so triangles that share
an edge draw each pixel along it once. The colour is weighed between the
corners (plane equations from the first corner, single precision) and
rounded to a byte, a value exactly half-way going to the lower (each
part less 1/1024 of a step, in both rasterisers). The draw stays inside
the viewport, as the clear does, and writes the colour word's bytes the
game's write mask covers (the colour write-enable state: the game writes
0x1010101 for all four and 0x10101 for the colours without the alpha,
the top byte, so one bit per byte; a device starts at 0x1010101).

**The pipeline** (`graphics_vulkan.c`). The backend draws the same
triangles: one pipeline per write mask, made when first needed, a
buffer the corners pass through, and two shaders that are SPIR-V words
written in the file (version 1.0, the Shader capability; each
instruction commented): the vertex shader passes a corner's place and
colour on, the fragment shader the colour less the nudge, neither
weighed by depth. A corner's window place reaches the device unchanged:
the viewport is twice a power of two wide and high, centred on the
window's corner, so the device's scale is that power of two and the
place is given as a fraction of it, both exact; the scissor is the
viewport rectangle.

**How close the two are.** On `llvmpipe`, every frame of the tests whose
corners lie on whole pixels is the same in both, byte for byte, and so
is a frame of the game's own (its loading text, 2,124 primitives by
frame 100): same pixels drawn, same colours; with the check, 114 of the
game's frames were compared and none differed. In the test's frame of 300
triangles with corners anywhere and 21 blended polygons, every pixel
drawn is the same and one pixel of 307,200 has a byte one step apart:
the two devices weigh a blended colour each in its own single-precision
way, and that pixel lands either side of a rounding point. The check
counts such frames apart ("one step apart in a few blended pixels": no
more than one pixel in 10,000, no byte more than one step) from frames
that differ.

**Since round 343** a draw with no pixel program goes through the pixel
stage's draws too wherever their shaders weigh a pixel's colours in the
software path's steps (`port_vulkan_weighs`, the default; the shape with
no program gives the weighed vertex colour), and the first geometry's
own pipeline is left to `HALO2_PORT_VULKAN_HOST_WEIGHING`. That frame of
300 triangles is then the same pixel for pixel from both paths (0 pixels
apart with the check, the checksum 286350e8 in all seven runs), and a
draw that writes the frame's depth is written by one rasteriser.

**Points and lines (round 343).** The game draws lines in its debug
drawing (function_1ee60, with the line width state at 1.0, which
function_1ef70 puts back) and in the weather's streaks, and points in
the weather (unknown_02b400.cpp's callers of function_39780, with point
sprites on and the point's size worked out by the vertex program). Each
becomes two triangles before either path draws, so both draw the same
triangles and the same pixels:

- a **line** (a list's pairs, or a strip's neighbours) is the
  parallelogram whose long sides run beside it half the line width
  either way across its major axis (up and down for a line more across
  the window than down it, left and right otherwise) and whose ends are
  on its ends, square to that axis; each end's two corners carry that
  end's vertex, so a value changes along the line alone. A line one pixel
  wide then gets one pixel in each column it crosses (each row, for a
  line more down than across), its start's included and its end's not,
  by the rasteriser's own rule for edges. A width not above 0 or not a
  number (a state never set) draws one pixel wide; a line with both ends
  at one place draws nothing;
- a **point** is the square of the point's size around its place (the
  vertex program's point size output, register 6, else one pixel), every
  corner the point's vertex; a point one pixel square gets the pixel
  whose centre it holds. With point sprites on, stage 3's texture
  coordinates run across the square from 0, 0 at its top left to 1, 1
  at its bottom right (the last two parts 0 and 1): the weather's pixel
  program for points (function_39780) reads its texture on stage 3
  alone, its mode the flat texture's, and multiplies the colour by it,
  so that stage is the sprite's. A size not above 0 or not a number
  draws nothing.

Neither is culled (the cull mode is for triangles). The notes count the
draws of lines and of points. `draw_test.cpp`'s second frame draws line
lists and strips, flat, slanted and four pixels wide, points one pixel
square and points of the sizes its own vertex program writes (3, 2 and
9), every pixel checked in every run; `pixel_test.cpp` draws a point
sprite of 8 pixels with a 4 x 4 texture through function_39780's
program. In lane 7's whole-game runs (the title and the menus) no line
or point is drawn yet.

**Choices where the game's code shows no value:** the quad's diagonal;
a line's and a point's pixels (the shapes above); the line width a
device starts with; the point scale states (scaling on and its three
factors, the first two 0, which the weather sets), left to the vertex
program, which writes the size itself;
the half-way rounding; the write mask a device starts with; the
viewport as the draw's scissor; triangles that reach more than 2,048
pixels from the window's corner are clipped there by the backend's
device and not by the software one (the game's targets are 640 x 480).

**At the device's limits** (lane 7's round 348; `host/limits_test.c`):
- a draw from the vertex streams that names a vertex past the end of the
  console's memory is left out and counted in the notes; before, reading
  that vertex ended the game;
- a word the game writes into the push buffer between two vertex calls is
  read at its place, before the next vertex. A rectangle's outline writes
  its colour so, and was drawn in the colour of an earlier draw;
- a texture or palette let go while a stage still has it stays until the
  stage lets go of it (is given another, or none); before, it was freed
  under the stage.

## The pixel stage: textures, the pixel program, the blend

Since round 336 (`graphics_pixel.c`). A draw goes through the pixel stage
when a pixel program is set (the device's set-pixel-program call), the blend,
the alpha test, the depth test or the stencil test is on; otherwise the
vertex colour is written as before. The rasteriser then weighs, per
pixel, the two colours and the four texture coordinates the vertex
program wrote (outputs oD0, oD1, oT0 to oT3) and hands them to the stage.

**Weighing through 1/w** (round 337, `graphics_raster.c`). A triangle
whose corners all have w above zero and not all the same is weighed as
the screen sees it: each corner's share of a pixel is its edge function
times its 1/w, the three shares then made to add up to 1, so colours and
texture coordinates bend with the depth as on the console (the title's
bridge, city and hills were drawn with textures sliding across them
before). A triangle with one w (the text, the screen rectangles) is
weighed evenly on the screen, as before.

**Textures.** Each stage whose texture mode is 1 (a 2D texture) reads the
texture set on it (the set-texture call), at the triangle's level of
detail (below: mip levels), through the stage's
address modes (wrap, mirror, clamp, border) and filters (point, or linear
over the four texels around the place, texel centres at the half). The
formats read: 32-bit with and without alpha, 16-bit 4444, 1555 and 565, the
8-bit greys and alphas, the palette format (through the stage's palette,
the set-palette call) and the three compressed block formats, swizzled
or linear as the device code says. A swizzled texture's texels are in the
order function_358d0 gives; a linear texture's coordinates are in texels,
a swizzled one's in fractions of its size (function_35b90 scales them so).
The game's font (function_1eff0, function_1f5c0) is format 0x1d: linear,
4 bits a channel, a transparent white border round every glyph.

**Cube maps and the other texture modes** (round 337). The texture mode
is 5 bits a stage in the program's texture-modes word, and stages 1 to 3
have 4 bits each in its dot-mapping word and two bits in its
input-texture word (which earlier stage's texel a dot product reads).
Mode 3 reads a cube map at the direction the stage's first three
coordinates give: the face is the largest part and its sign (the faces
in the order +x, -x, +y, -y, +z, -z: function_1d7d0 locks them in that
order), the other two parts over the largest give the place on the face,
read as a flat texture's with its edges clamped. A cube map's levels lie
one after another within each face, and a face is rounded up to 128
bytes (the device's layout in `graphics_memory.c`). Mode 4 gives the
coordinates themselves as a colour. The dot-product modes take an earlier
stage's texel as a vector by the stage's mapping (the parts as they are;
each byte signed about 128, which is what function_023540's program asks
for: the flat normal 0x8080ff is 0, 0, 1; the byte as a two's complement
number; two 16-bit values) and multiply the stage's coordinates by it:
mode 17 keeps the product for the stages after it, mode 9 reads a flat
texture at stage 1's and its own products, mode 11 a cube map at the
three products of stages 1 to 3, mode 12 a cube map at the eye's
reflection about that vector (the eye from the fourth coordinates of
stages 1 to 3). The title scene uses modes 1, 3, 9, 11, 12 and 17; a
mode not run yet is counted and reads zero.

**The pixel program.** The game's pixel programs are register combiner
words (function_35b90 builds the text's): up to eight general stages,
each an RGB and an alpha half with four inputs (a register, its part and
a mapping), outputs (two products or dot products and their sum or a
choice between them, a scale and a bias) and constants, then the final
combiner (A times B plus one minus A times C, plus D; E times F; G the
alpha). The registers: zero, the two constants (the program's own or,
per stage, the unique ones), fog, the two vertex colours, the four
textures, R0 (starting with texture 0's alpha) and R1. The meanings follow
the public, open-source descriptions of the graphics unit and the public
register combiner specification, in the file's own words.

**The alpha test, the blend and the cull mode.** The alpha test compares
the program's alpha, as a byte, with the reference (the eight compare
functions); the blend takes the factors and operations as the public
OpenGL numbers function_142f0's tables hold (mode 0, the text's: source
alpha, one minus source alpha, added), with the constant blend colour,
and min, max and both subtractions. The cull mode drops the triangles
that turn the way it names: the game draws its text and screen
rectangles with 0x901 as corners going round clockwise on the screen
(function_1f3a0, function_36880), and those are drawn.

**The depth test.** The depth-enable render state at 2, which the game sets for its 3D
draws (function_043a40, function_02b400, function_023540), tests w; 1
would test the window z. The game scales its projection so that w is
already in 24-bit depth units: function_13450 gives the depth clip
planes as near over far times 16777215 and 16777215, so w at the far
plane is the largest depth. The device keeps w itself in the depth
word's top 24 bits (above the stencil byte), weighs it across a
triangle through its reciprocal (what the screen weighs evenly), drops
pixels whose w lies outside the clip planes (the near one less a 1024th
of itself, since round 341: below), compares with
the depth-compare render state (the compare functions the alpha test has) before the
pixel's colour is worked out, and writes after the alpha test when
the depth-write render state is on. Before that, triangles are cut at the near
plane: the game's programs end with the window transform (the place
times function_12fa0's scale over w plus the centre, registers -86 and
-85, which the programs read as constants 10 and 11), so a corner's place
before the division is recovered from the window place and w; a triangle
wholly nearer than the near plane is dropped, one across it is cut where
its edges reach the plane (every output weighed there too) into one or
two, which go back to the window the same way and are then culled.

**The near plane at a pixel** (round 341). A triangle across the near
plane is cut there, so every pixel of what is left lies at the plane or
behind it, but a pixel's w is worked from the triangle's depth plane and
can come out a last step before the near plane along the cut; where the
two paths' depths are a step apart, one would drop such a pixel and the
other keep it. Both paths now test a pixel against the near plane less a
1024th of itself: the cut has already taken away what lies before the
plane, so the test only has to let the cut's own pixels through. The far
plane's test is as it was (nothing is cut there). With the change no
pixel is within a step of the near plane's test (the check's marks,
below: 0 of 45 million pixels in each of two runs). That such pixels
were behind any of the single depth pixels is not shown: those come up
as often after the change as before it.

**The guard lines** (round 341). A triangle the near plane cut, the
ground under the eye for one, has corners thousands of pixels outside
the window. The backend's host device cuts such a triangle at the edge
of its viewport (2,048 pixels each way from the window's first pixel)
and makes corners of its own there, by rules that are the host's own.
Now the port cuts them itself, after the cull and for both paths alike
(`port_clip_guard` in `graphics_raster.c`): a triangle with a corner
more than 2,047 pixels out in x or in y, every corner before the eye, is
cut at those four lines before the division (x w, y w, z w, w and every
output change evenly along an edge there), into five pieces at most. No
triangle then reaches the host device's viewport edge, and both paths
draw the same pieces from the same corners. A new corner on an edge is
worked from the edge's two ends alone, always from the same end first
(the one whose place comes first in x, then y, z, w), so the two
triangles that share an edge get the same corner on it and their pieces
still meet along it with no pixel left out or drawn twice; the near
plane's cut takes its new corners the same way since this round. The
headless device draws the pieces too, so a picture does not depend on
which path drew it, and a triangle with a corner more than a million
pixels out, which the rasteriser's steps cannot hold, is no longer
dropped whole. The backend's plain draws (no pixel stage) use the same
viewport. `pixel_test.cpp` draws a triangle with corners millions of
pixels out and two that share an edge across a viewport with every
corner thousands out, added to the target: every pixel once. Its eighth
frame adds 300 triangles to the target, their corners anywhere within
2,600 pixels of the window and each at its own w: with the check, the
frame the backend drew is the software path's pixel for pixel, so the
two cover the same pixels of every piece.

The cut was written on the thought that the host device's own cutting
left the single depth pixels the whole game's check still shows (below).
It did not: the same single pixels were there after it (two runs, one
each). What it gives is that no picture depends on a host device's
cutting rules, and the triangles the rasteriser could not hold.

**The stencil test** (round 337). With the stencil-enable render state
on, the reference and the pixel's stencil byte (the depth word's low
byte), both through the stencil mask, are compared by the
stencil-function render state (the compare functions the depth test
has), before the depth test. A failing pixel takes the stencil-fail
operation, one that passes it and fails the depth test the depth-fail
operation, one that passes both the pass operation: the game's two
(keep and replace with the reference, which function_15370 and
unknown_03bcb0.cpp set) and the others of the public OpenGL numbers
(zero, one more or less stopping at the ends or going round, every bit
turned); the write mask covers the bits changed. When the alpha test is on and a failing
test changes the stencil, the pixel's colour is worked out first and the
tests come after the alpha test, so a pixel the alpha test drops changes
nothing.

**With the Vulkan backend: the shaders** (round 337). The backend makes
each shape of pixel stage the game draws with into a host shader once (`graphics_shader.c`, called from
the draw's way to the rasteriser): the shape is the texture modes and which
stages have a texture, the program's combiner words, the alpha test's
compare function and whether the depth is on w; the constants, the fog
colour, the alpha reference, the depth clip planes and each stage's
texture size, filters, address modes and border colour come from a
uniform buffer per draw (binding 4, 48 vectors), the textures from
bindings 0 to 3 and, where the shader weighs the pixel itself, the
corners from binding 5 (the corners' own buffer read as a storage
buffer), so the game's materials share shaders.
The fragment shader does what `graphics_pixel.c` does, step for step in
single precision: each register is four numbers, the input mappings,
products and dot products, the multiplexer on R0's alpha, the scales and
biases, the final combiner, the alpha test as a byte, and with the depth
on w the depth from one over the fragment's w (left out beyond the depth
clip planes). The notes count the shapes the host device took and
refused; `pixel_test.cpp` checks that the host device takes all of its
own (11 shapes, none refused), and every shape tried in a scratch run
passes the public SPIR-V validator (the 23 the title draws with in its
first 30 s, and 400 made from random combiner words, texture modes and
mappings; in round 342, 421 shapes with the texel reads, half of them
weighing the pixel themselves). The words must be right: the software Vulkan driver does not
refuse a malformed shader but takes the program down with it.

**With the Vulkan backend** (round 338). The backend draws the pixel
stage itself: every draw that needs it (a pixel program, the blend, the
alpha, depth or stencil test, or triangles weighed through 1/w) goes to
`port_vulkan_pixel_draw` in `graphics_vulkan.c`, which draws it on the
target's image with its shape's shader (below) and:

- **the textures as host images**: every level of each flat texture
  (level 0 of each face of a cube map, as a cube image of six layers)
  decoded through the device's own
  texel reader (`port_sampler_decode` in `graphics_pixel.c`) into four
  floats a texel, so a point read gives the software path's texel. An
  image is kept while the bytes it was made from stay the same: a hash of
  them (and of the palette) on every draw, since the game writes its
  textures through locks and draws into the ones that are its render
  targets. Their texels pass through a staging ring of 32 MB; at most
  256 images (1,024 since round 374) and 768 MB, the least recently read
  given up first; since round 380, where the processor draws, those no draw
  has read lately go past 384 MB already;
- **the game's render targets read as textures from their own images**:
  a texture that is a target's whole surface in the format the target is
  drawn in (32 bits, linear: the game's own targets, function_1df20) is
  read through a view of the target's image, the alpha 1 for the format
  without one, so what the backend drew there needs no copy to the
  memory and back. Any other texture within a target's memory is brought
  to the memory first, as a read (the image stays as new, so the next
  draw into it needs no copy back), and so is every texture a draw the
  software path takes reads;
- **the texels read by the shader** (round 342): one sampler for every
  draw (the nearest texel, the edges clamped), through which the shader
  fetches each texel whole at an explicit level and place
  (OpImageFetch); the filter, the address modes and the border colour
  are the shader's own, in the software path's steps (`port_sample` in
  `graphics_pixel.c`): the place less a half for the linear filter, its
  floor and the two weights, the four texels' places wrapped, mirrored,
  clamped or given the border colour (the colour word's bytes over 255;
  the game passes a material's own border colour, unknown_020560.cpp,
  and sets 0x46000000 itself, unknown_254200.cpp), the two rows weighed
  and then the two rows' results, each step kept apart (NoContraction),
  and a render target's texels, which the host image holds as bytes,
  taken to the byte the software path reads. Each stage's size, filters,
  address modes and border colour are in the uniforms. Before round 342
  a sampler per filters, address modes and border colour read through
  the host device's own filter, which weighs in its own steps and
  rounds its own way; a texel's byte half-way between two steps then
  lands on the other side. The host
  device works out no level of detail of its own: each
  corner carries its triangle's level of detail on the four stages, the
  software path's own number (`port_pixel_lods`), and the fragment
  shader reads every texture at that explicit level (0: the magnifying
  filter on level 0; above 0: the minifying filter on the level it
  names, or on two levels weighed). Where the corners' w differ the
  number is -1 and the corner carries the triangle's planes of 1/w, u/w
  and v/w instead: the shader works the level out at each pixel step for
  step as the software path does (below). So the two paths choose the
  filter and the level alike. A cube map's faces are
  read with the magnifying filter and their edges clamped;
- **the constants** (the program's and the final combiner's, the fog
  colour, the alpha reference, the depth clip planes, each stage's
  texture size, filters, address modes and border colour) in a slot of
  a uniform buffer, one slot per draw, 1,024 between two waits for the
  host device;
- **the pixel's weighing in the shader** (round 342, where the host
  device had 64-bit floats in its shaders; since round 343 on any host
  device): each corner also carries its
  triangle's first corner's place in the corners' buffer, whether the
  triangle is weighed through 1/w, and its place in the window (on the
  rasteriser's 1/256 step, `port_raster_snap`, when it is). The shader
  reads the triangle's three corners from that buffer (a storage buffer
  over the same memory) and weighs the colours, texture coordinates and
  fog factor at the pixel's centre as `graphics_raster.c` does: through
  1/w, the three edges from the corners' steps, each share over the area
  and the corner's w, the shares made to add up to 1; else one plane a
  value, from the first corner, in the software path's order. The host
  device's own weighing (the outputs it interpolates) is then not read.
  Since round 343 the edges are worked in whole numbers kept in pairs of
  32-bit integers (core SPIR-V alone: the places are whole steps, each
  below 2 to the 21 within the guard lines, so a product and an edge are
  below 2 to the 45): the two products to their whole 64 bits (a signed
  multiply giving both halves), their difference with the borrow carried,
  and the difference to the nearest float, ties to even, as the software
  path's conversion of a 64-bit integer rounds (its 24 leading bits
  rounded by the bits below them, times two to the bits dropped). Before,
  the shader worked them in 64-bit floats, which a host device without
  them in its shaders could not run, so such a host fell back to its own
  weighing. The conversion's steps, done in C with the same 32-bit
  operations, gave the C compiler's own conversion for 20 million
  numbers below 2 to the 46 (random ones, ties, the edges' products; a
  scratch program); the frame tests cannot tell a conversion that
  truncates from one that rounds (the edges' low bits decide no pixel
  there), so that check is the one that covers it;
- **the blend, the depth test and the stencil test as the pipeline's
  state**: the blend factors and operations from the public OpenGL
  numbers the game's tables hold, the compare functions and stencil
  operations likewise, the colour write mask; the blend colour and the
  stencil's reference and masks set for the draw. One pipeline per shape
  and state, made when first needed;
- **the blend in the shader** (round 342, where the host device has the
  rasterization order attachment access extension): the blend factors
  and operation are part of the shape, the blend colour is in the
  uniforms, and the colour passes have the target's colour image as
  their input attachment too (binding 6, the general layout, the
  subpass and the pipelines asking for the reads in the order the pixels
  are drawn, within a draw too). The shader reads the pixel it draws on,
  takes each part back to its byte and to the byte over 255 (as
  `port_word_color` makes the destination's parts), and blends as
  `port_pixel_finish` does: the two factors, the two products, the
  operation, kept within 0 and 1, each step kept apart; the pipeline's
  own blend is then off. The host device's blend unit works and rounds
  in its own steps, which left blended pixels a step apart, and a few
  two to four steps where blends stack up;
- **the depth buffer's image** beside the colour image in one render pass
  when the depth or stencil test is on. With the depth on w each corner
  carries its triangle's depth plane (one over w at the first corner,
  its change a pixel across and down, the first corner's place:
  `port_triangle_depth_plane`), flat, and the fragment shader works the
  pixel's one over w from it at the pixel's column and row in the
  software rasteriser's own steps (each multiply and add kept apart),
  then w, which the software path keeps in the depth word's top 24 bits.
  Since round 342 the shader also takes w to those 24 bits as the
  software path does (w plus a half in single precision, its whole part)
  and gives the host device that number over the largest: the host's
  rounding of the fraction back to its 24 bits gives the same number for
  every one of them (checked for all 16,777,216, in single precision),
  where before it rounded w its own way and left depths a step apart.
  Before round 339 the shader took one over the host device's own
  weighing of w; across a triangle that runs from near the eye far into
  the depth the two weighings lose different last bits, which at the far
  end were tens of thousands of depth steps;
- **corners on the rasteriser's step**: a corner with its own w is given
  to the host device at its place on the software rasteriser's step
  (1/256 of a pixel), times w. The host's division by w gives the place
  back a last bit off, which lands on the same step, so both rasterisers
  cut a triangle from the same three places and cover the same pixels.

The vertex shader gives the host device each corner's place in its clip
coordinates (the window place times w when the triangle is weighed
through 1/w, so the host device weighs the colours and coordinates the
same way), and the eleven outputs: the place, the two colours, the four
texture coordinates, the fog factor, and flat (one value a triangle)
the four levels of detail and the depth plane in two vectors. Every draw through the pixel stage comes here, so
the depths a later equal-depth test compares were all written by one
rasteriser. A draw the backend cannot take goes to the software path as
before, counted by its reason: a shader the host device refused, a
texture larger than the staging ring, a target larger than the depth
buffer or overlapping it, anything else (since round 342 no border
colour is a reason: the shader gives every one).

**How close the two are.** On `llvmpipe`, `pixel_test.cpp`'s frames on
the pixel grid (frame 4: the font through both filters, the texture
formats, blends, the alpha test, the cull mode; frame 6: the depth test,
every pixel and depth word) are byte for byte the same from the backend
as from the software path, and so are its stencil, 1/w, cube map and
dot-product checks. Its fifth frame (text off the pixel grid, partial
alphas) had 293 pixels one step apart in a byte: the two devices
interpolated the coordinates and weighed the filtered texels each in its
own single precision, and blended in their own steps. Since round 342
it is the same byte for byte where the shaders blend themselves (315
pixels one step apart with `HALO2_PORT_VULKAN_HOST_BLEND`, all of them
blended), and so are frames 8, 9 and 10. The check counts frames whose pixels are each one step
apart at most, but more than its few, as their own class ("one step apart
at most in more than a few pixels"), not as different, and the notes
count the checked pixels by how far apart they are (one step at most,
two to four, more), and since round 342 those of them where the software
path blended the pixel with the target's (a mark in the check's map of
close calls), and the shapes that weigh their pixels and that blend
themselves. Depth buffers whose depths are each one 24-bit step
apart at most, with the same stencils, are a class of their own too (the
depth from 1/w, rounded by each device its own way); a depth buffer that
differs more is noted with how many depths are more than a step apart,
how many stencils differ, and the depth furthest apart, and a colour
image that differs with its pixel furthest apart. `pixel_test.cpp` also
draws into a linear 32-bit texture's surface and reads it back as a
texture on the back buffer: with the backend on, from the target's own
image.

In the whole game (lane 7's run with the scripted gamepad pressing START,
30 s: the title scene, then the "CHOOSE PROFILE" screen), with the check,
at the end of round 339: 148 frames, 147 compared; 12,116 draws through
the backend's pixel stage, none left to the software path; 28 pipelines;
158 texture images, 243 uploads, 8 samplers; 571 reads of render targets
from their own images; 61,976 triangles read past level 0. The checked
pixels that differed: 886,868 one step apart at most, 19,307 two to four
steps, none more; 77 frames one step apart at most, 67 two to four steps
apart somewhere (the loading text's filtered glyphs at most 2). With the
check the backend reads its own render targets, so what a pass leaves a
step apart in a target carries into the passes that read it.

The depth buffers: 12 of the title scene's frames have depths one 24-bit
step apart at most, and 1 or 2 frames (it changes run to run) have one
pixel, at the frame's edge, some thousand steps apart; the stencils are
all the same. At the start of round 339 the depth buffers of 14 frames
differed, a few of their pixels by tens of thousands of steps: each
rasteriser weighed 1/w across a triangle in its own single precision, and
across a triangle that runs from near the eye far into the depth the two
lost different last bits. One depth plane a triangle, worked in the same
steps by both (above), left 6 frames; the corners on the rasteriser's
step, which make both cover the same pixels, left 2; a viewport half of
2,048 for the pixel stage's draws, so that the host device clips fewer of
the large triangles itself, left the 1 or 2 single pixels (then put down
to the host device cutting a triangle its own way; round 341 found
otherwise, below).

At the end of round 340, with the level of detail at each pixel, the
same 30 s with the check: 148 frames, 147 compared, 68 differed by two
to four steps somewhere; 140,277 triangles had their level worked out at
each pixel and 44,902 read past level 0; the checked pixels 897,148 one
step apart at most, 18,181 two to four, none more; 3 frames kept one
depth pixel more than a step apart (one pixel each; 1 in the same run
before the change, which changes run to run) and 9 were one depth step
apart at most.

**The single depth pixels** (round 341). The check has a note of its own
for them. While it runs, the software path marks, in a map of the
window, every pixel it decided on a close call: the alpha test with the
alpha within a step of its reference (or within four), a depth within a
step of the near plane's test or of the far plane, a depth test between
depths a step apart. A depth the two paths leave more than a step apart
is then counted by what the map holds at its pixel, in the frame's note
and in the notes file. A mark is the frame's and not a draw's (any draw
of the frame may have set it), so the notes also count how many pixels
of the checked depth buffers carry each mark. In each of two runs of
30 s (147 depth buffers, 45 million pixels): 2.0 and 2.1 million pixels
with the alpha test within a step of its reference (4.5%), none within
a step of the near plane's test, 1.5 million within a step of the far
plane (five whole frames' worth, 3.4%), 0.65 million at a depth test a
step apart (1.4%), 26 and 31 thousand with the alpha within four steps.

Nine single pixels were classified in the round's runs: 4 where the
alpha test was within a step of its reference, 2 at a depth clip plane
(one before the near plane's change and one after it, when the near and
far planes still shared a mark), 3 at none of the marks. Four of nine
under a mark that 4.5% of the pixels carry is far more than chance, so
the alpha test's close call is one cause: the two paths' filtered texels
can be a step apart, and then one path's alpha test passes and writes
the triangle's depth and the other's does not. The clip planes' two are
not settled (two under a mark some 3% of the pixels carry), and the
three with no mark are not explained. The host device's cutting of large
triangles was not a cause: the single pixels were still there with the
guard lines (two runs, one each).

At the end of round 341, the same 30 s with the check, six runs: 143 to
147 frames compared, 65 to 68 differed by two to four steps somewhere;
depth buffers with a pixel more than a step apart 0, 0, 3, 0, 1 and 1
(one pixel each; the six runs earlier in the round, before the near
plane's change: 1, 0, 1, 1, 2 and 2), 7 to 12 one depth step apart at
most; the checked pixels 625,854 to 891,946 one step apart at most,
12,702 to 19,522 two to four, none more; 10,299 to 12,283 triangles cut
at the guard lines and 13,474 to 20,608 at the near plane; of the 8.4 to
11.6 million pixels read from a cube map or through a dot-product mode,
279,136 to 625,922 read under the minifying filter and 247,235 to
560,421 past level 0 (every one at level 0 before); no draw left to the
software path. So the single depth pixels are not gone: to remove the
alpha test's the backend would have to filter its texels in the software
path's own steps.

**The two paths the same** (round 342). At the round's start the same
30 s with the check gave 146 frames compared, 66 of them differing:
223,021 checked pixels one step apart, 1,605 two to four, none more,
and 12 depth buffers one depth step apart. Each piece, two runs of 30 s
after it (the pixels apart change run to run with what the title scene
shows):

| Piece | Frames compared, differed | Pixels one step, two to four apart | Depth buffers a step apart |
| --- | --- | --- | --- |
| the texel reads in the shader (one sampler since) | 141, 64; 142, 64 | 211,015, 1,950; 475,612, 6,700 | 7; 7 (and one buffer with one pixel further) |
| the pixel's weighing in the shader | 140, 63; 140, 61 | 180,418, 2,170; 142,867, 933 | 6; 6 |
| the check's mark of blended pixels | 141, 63 | 517,774, 7,103: every one blended | 7 |
| the blend in the shader | 144, 0; 146, 0 | 0; 0 | 10; 12 |
| the depth word in the software path's rounding | 140, 0; 140, 0 | 0; 0 | 0; 0 |

So in the title's first 30 s the backend's frames and depth buffers are
now the software path's byte for byte, every one compared. The mark of
blended pixels stays in the check: a pixel apart is counted again where
the software path blended it ("where the software path blended the pixel
with the target's"), which is how the blend unit was found to be the
last cause.

At the end of round 342: 330 s with the check (the title, the profile
screen and the menus; the run reached its time limit before the level,
the check drawing everything twice): 405 frames and 233 depth buffers
compared, none differing, 474 million pixels blended, 55,668 draws
through the backend's pixel stage and none left to the software path.
330 s plain: the same stop at the level's first physics step as in
round 341 (`function_31c100`+0x80), 0 missing functions, 145,028 draws
through the pixel stage, 38 shapes (27 blending themselves) and 40
pipelines, one sampler. Without the check, 30 s back to back on an
idle machine: 153 frames against 156 for the round's start state (the
same start state gave 172 in another run: within the runs' spread).
`draw_test.cpp`'s fifth frame keeps one pixel a step apart: its
triangles go through the first geometry's pipeline (no pixel stage),
whose colours the host device weighs. (Since round 343 those plain
triangles go through the pixel stage's shaders where they weigh, in the
software path's steps: the frame is the same pixel for pixel, its
checksum the same in every run.)

**Round 343 in the whole game** (the same scripted gamepad, Vulkan on
`llvmpipe`, a pair of runs after each piece: 30 s with the check, then
330 s plain):

| After | 30 s with the check: frames compared, differed; pixels apart | 330 s plain: last frame, stop | Page-protection calls heard, images dropped (330 s) | Pixel stage draws (330 s), left to the software path |
| --- | --- | --- | --- | --- |
| the round's start (round 342's end) | 140, 0; 0 | 772, `function_31c100`+0x80 | (no callback) | 145,028, 0 |
| the image drop | 143, 0; 0 | 748, the same | (not noted yet), 0 | 175,111, 0 |
| plain draws routed, integer weighing | 135, 0; 0 | 781, the same | 59, 0 | 157,588, 0 |
| lines and points | 139, 0; 0 | 751, the same | 63, 0 | 115,494, 0 |
| a flat texture as a cube map, volumes | 139, 0; 0 | 734, the same | 56, 0 | 103,596, 0 |

Every run went through 0 missing functions and stopped at the level's
first physics step (`function_31c100`+0x80, a write 0x10 past a null
pointer), where the run is before the map switch that stop 13 needs; the
pixel stage draws change with how far the menus get in the time. The
last pair's notes: 0 draws of lines or points, 0 volumes, 0 flat
textures on a cube stage (8 cube maps on a flat stage), 38 shapes (all
weighing, 27 blending themselves), 40 pipelines, 2 primitives not
drawn (no target the device works on, no corners, or too few for a
triangle: the notes do not tell which; 0 in the round's first plain run,
2 in each later one, a rule the round did not change).

Without the check, 30 s on an idle machine: 158 frames at the end of
round 341 against 169 at its start (the cube and dot-product reads'
levels at each pixel and the guard lines' pieces cost about 6%, with the
flat stages' per-pixel work inside its branch; the branch's own gain was
not measured apart). 330 s: the notes are of frame 1,760 (the start:
1,788), then the same stop at the level's first physics step; 297,820
draws through the backend's pixel stage, none left to the software path,
40 shapes and 42 pipelines; 18 draws with a cube map on a stage whose
mode reads a flat texture, each read as the first face; 437,382
triangles cut at the guard lines and 1.4 million at the near plane.

**Round 344 in the whole game** (the same scripted gamepad with its
presses 30 s apart, Vulkan on `llvmpipe`, `--port-opt 3`, up to six
runs at once, each with its own scratch port root; lane 7's two stand-ins, for
measurement only and never in the tree: `--stand-in g_484b38` for stop
8, and a scratch-only stand-in for stop 9, which stays the maintainers'
decision). The game time steps back when a map starts: the title's menus
first, then the campaign's first level, then its second level (the
third column: when the second level started, where a run reached it;
the check runs present about half as many frames a second, fewer
still under load, and with other lanes' runs loading the machine some
never left the menus before the scripted presses ended):

| Code | Runs | Second level from | Frames presented | Page-protection calls, images dropped (newer than the memory) | Draws set up to read a depth texture; pixels the software path read so | Left to the software path | With the check: frames compared, differed; depth buffers compared, differed |
| --- | --- | --- | --- | --- | --- | --- | --- |
| the survey (the unread counts; 0x2e not read) | 6, 720 s | 449 to 454 s | 2,608 to 2,735 | 87 to 89, 2 (not counted yet) | 3,125 to 3,556 counted as format 0x2e not read | 0 | |
| the control: the drop's registration left out | 4, 720 s | 429 to 444 s | 2,736 to 2,964 | none heard, 0 | 2,919 to 3,939 not read | 0 | |
| the survey with the check | 2, 900 s | 728 s; the other stayed in the menus | 2,040; 621 | 89, 1; 39, 0 | 1,607 not read; none | 0 | 2,038, 0; 1,576, 0. 620, 0; 620, 0 |
| shadow maps in the software path | 4, 720 s | 445 s | 2,712 to 2,786 | 89, 1 to 2 (1 to 2) | 2,625 to 2,762; 13.5 to 14.5 million | 1,410 to 1,492 (the reads) | |
| the same with the check | 2, 1,000 s | 718 and 769 s | 2,101; 2,013 | 89, 1 (0); 89, 0 | 1,519 and 1,715; 6.5 and 8.5 million | 907; 1,015 | 2,099, 0; 1,597, 0. 2,012, 0; 1,526, 0 |
| the shaders' compare | 4, 720 s | 505 to 596 s | 2,068 to 2,428 | 89, 1 to 2 (1 to 2) | 2,492 to 2,799; 0 | 0 | |
| the same with the check | 2, 1,000 s | neither: both stayed in the menus | 684; 664 | 39, 0; 39, 0 | none | 0 | 683, 0; 683, 0. 663, 0; 663, 0 |
| the same with the check, A pressed every 30 s to 698 s | 2, 1,000 s | neither: one ran the first level from 809 s (about 190 s, 15 s of game time short of the second), the other stayed in the menus | 817; 542 | 72, 1 (0); 39, 0 | 1,435, the software path's 4.2 million (the check draws both); none | 0 | 816, 0; 423, 0. 540, 0; 540, 0 |
| the same with the check, A pressed every 30 s to 2,378 s | 1, 2,400 s | 895 s (about 1,500 s of it) | 3,782 | 90, 1 (0) | 1,685, the software path's 7.5 million | 0 | 3,781, 0; 3,314, 0 |
| the light passes' depth surface taken in the game's memory (the round's last change) | 2, 600 s | 419 and 429 s | 2,574; 2,693 | 89, 2 (2); 89, 2 (2) | 3,519 and 3,694; 0 | 3,146 and 3,275 (the casters: their colour target lies over their depth buffer) | |

No run stopped: each ended at its time limit, 0 missing functions. The
draws set up to read a depth texture are more than those drawn: the
pixel state is set up before the near plane's cut and the cull, which
leave some draws with nothing to draw. In every run the texture modes
and formats not read are none once 0x2e is read, and no volume was read
on a cube stage. The shaders' compare took the software path's 1,410 to 1,492 draws a
run off it (its drawing threads, busy in the samples before, idle after);
its four runs reached the second level later than the software path's
four, but other lanes' game runs and builds loaded the machine then
(load 85 on 32 threads) and the main thread waited on the host device
in both batches, with no device function new to the round in the
samples. Run side by side, one of each for 600 s under the same load,
the shaders' compare presented 2,217 frames and reached the second level
at 465 s, the software path 1,915 frames and 531 s (one pair: the menus'
pace follows the scripted presses, so a run's time to the level varies).

Every run above but the last two ran with the light passes' depth
target refused (the shadow maps' section below: it lies in the game's
own memory), so the maps held no casters and the reads compared
whatever the memory held: of the long check run's first 4 million
software reads, 3.05 million gave 0, 177 a weighed part and 0.95
million 1. The two paths still agreed, which is what the check
compares. In the last two runs the maps of the first level hold the
casters (scratch prints at every 300th read: from 104,652 to all of the
262,144 words off the clear, the least depth 4.2 to 5.6 million, or none
off it), and the clears are all done (0 not done, against 96
before); in the second level every sample from about the 2,400th read
on had all its words off the clear and the least depth 0: casters
reaching behind the light, drawn through infinity (round 345, the
section on the light passes' depth range below).

Stop 13: no run met it, with the drop or without it (the control), so
these runs do not show the drop curing it; what they show is that the
drop holds: in each plain run one or two of the images the game's
page-protection calls dropped held pixels newer than the memory (drawn
by the backend and not yet copied back), the write-backs that stop 13
was, kept out.

**Round 345 in the whole game** (as round 344's, with A pressed every 30 s
to 2,378 s after the menus' presses, at most four of the round's runs
at once; the measurement runs carried scratch prints, never in the
tree, at every 300th read of a shadow map and every 200th caster draw):

| Code | Runs | Second level from | Frames presented | Page-protection calls, images dropped (newer than the memory) | Draws set up to read a depth texture; pixels the software path read so | Left to the software path (the casters) | Triangles cut at the depth range | With the check: frames compared, differed; depth buffers compared, differed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| round 344's end, with the check | 2, 2,400 s | 1,274 s (about 1,126 s of it); the other ran the first level from 946 s to the end | 2,778; 3,132 | 89, 1 (0); 89, 0 | 1,514 and 1,495; 6.6 and 5.7 million (the check draws both) | 1,455; 1,465 | | 2,776, 0; 2,376, 0. 3,131, 0; 2,654, 0 |
| round 344's end with the prints | 3, 900 s | 464 to 490 s | 2,954 to 3,271 | 87 to 89, 1 (1) | 2,088 to 2,540; 0 | 1,916 to 2,318 | | |
| the depth range's cut and the depth offset, with the prints | 1, 900 s | 445 s | 4,483 | 90, 2 (2) | 3,101; 0 | 2,753 | 83,064 | |
| the same, the round's final code | 2, 900 s | 430 and 435 s | 3,829; 3,868 | 88, 2 (2) | 3,205 and 3,439; 0 | 2,650; 2,838 | 96,828; 103,740 | |
| the same with the check | 2, 2,400 s | 971 s (from the first level at 718 s); the other's one step back at 769 s, and its 41,592 triangles cut at the range (only the second level's casters need the cut) show it there | 3,445; 3,691 | 89, 1 (0); 90, 1 (0) | 1,643 and 1,848; 8.3 and 9.6 million (the check draws both) | 1,560; 1,762 | 34,700; 41,592 | 3,444, 0; 3,049, 0. 3,690, 0; 3,222, 0 |

No run stopped: each ended at its time limit, 0 missing functions. With
the check, the frames that differed by one step in a byte in a few
pixels (the check's allowance, not counted as differing) were 4 and 3 in
the two runs of round 344's end, and 1,721 and 4 in the final code's;
the first's 1,722 such pixels were all blended ones (the host device's
blend unit, round 342's allowance), about one a frame in a view that run
stayed in. The casters are the draws left to the
software path (their colour target lies over their depth buffer); the
second level's light passes run in a few frames only, near its start
(the prints' reads there came within about ten frames).

**Round 346 in the whole game** (as round 345's, at most four runs at
once). On that round's base (main's batch 645) every campaign run
stopped where the first level gives way to the second, in
`function_0497a0`, at an `__assume(0)` the game reached (port/README.md
has it; the round's first run stopped there at 501 s). The measurement
roots therefore carried a third scratch-only stand-in, a copy of that
one game file whose two switches run case 2 for any mode but 1, never in
the tree; with it the runs went on into the second level (main has since
given the built-in light its starting values, so the game no longer
reaches that `__assume(0)` and the stand-in is not needed: round 347,
below):

| Code | Runs | Second level from | Frames presented | Left to the software path | Drawn in the depth buffer's pass alone | Triangles cut at the depth range | With no depth test: triangles with a corner at or behind the eye | On a swizzled target: draws, clears | With the check: frames compared, differed; depth buffers compared, differed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| round 345's end with a count of the casters' state | 1, 600 s | stopped at 501 s (the first level's end, `function_0497a0`) | 1,718 | 2,207 (the casters) | | 89,846 | | | |
| the casters on the backend, the depth on z from the plane | 2, 900 s | 516 and 465 s | 3,156; 3,454 | 0 | 3,229; 3,318 | 76,092; 69,240 | 7.5 and 9.0 million, drawn as they came | | |
| the same with the check | 1, 1,800 s | 825 s | 2,741 | 0 | 2,345 | 41,582 | 5.3 million | | 2,740, 0; 2,229, 0 |
| with the prints on the eye's plane and the swizzled targets | 2, 600 s | 450 and 445 s | 2,270; 2,262 | 0 | 3,487; 3,766 | 82,954; 76,162 | 2.8 million in each | 1,187, 551; 1,172, 546 | |
| the round's final code (the eye's cut, swizzled targets) | 2, 900 s | 475 s in both | 3,051; 3,028 | 0 | 2,998; 2,904 | 48,554 in both | 0 cut at the eye's plane; 7.16 and 7.06 million left out with a corner of no finite place | 2,748, 1,334; 2,706, 1,313 | |
| the same with the check | 1, 1,800 s | 1,364 s (the first level from 1,126 s) | 2,380 | 0 | 2,776 | 48,494 | 0 cut; 3.57 million left out | 1,415, 665 | 2,379, 0; 2,028, 0 |

No run but the first stopped: each ended at its time limit, 0 missing
functions. The check's frames one step apart in a byte in a few pixels
(its allowance) were 4 and 5. The triangles with a corner at or behind
the eye all come once the second level starts (the prints' first was at
frame 1,728 of 2,262), five strips a frame: round 347 found what they
are (the next paragraphs).

**Round 347 in the whole game** (at most five runs at once; the menus'
presses 30 s apart, and where the table says so A pressed on every 30 s
to 2,378 s). The round's base has main's starting values for the
built-in light (`g_light_definition_storage`, src/unknown_0350e0.cpp),
which round 346's base lacked: its kind and projection mode were 0, so
`function_0497a0` and `function_48ee0` ran into their switches'
`__assume(0)` defaults from the object shadow pass, the stop above. With
the values no run of this round reached an `__assume(0)`, with round
346's scratch copy of `function_0497a0` or with main's own file, and
none stopped at the level change. What the roots carried is in the
table: lane 7's two stand-ins in every run, and in some a scratch copy
of src/unknown_0350e0.cpp with the light frame's radius set to 1.0 (the
section on the object shadow pass below; never in the tree):

| Code | Game source in the root | Runs | Second level from | Frames presented | With no depth test: triangles left out with a corner of no finite place | Drawn in the depth buffer's pass alone | Triangles cut at the depth range | On a swizzled target (64 x 64): draws, clears | With the check: frames compared, differed; depth buffers compared, differed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| round 346's end with a print of the stream draws with a vertex of no finite place, stopped by the print's deliberate fault at the eighth such draw | main's, with round 346's copy of `function_0497a0` | 3 (the third with `HALO2_PORT_ASSUME_STOP=1`: no `__assume(0)` before the draws) | the fault, at the level's start: after 408, 408 and 413 s | 1,730; 1,706; 1,710 | the seven draws printed: every vertex of them (7,532) | 5,028; 6,176; 6,265 | 124,476; 131,518; 131,548 | 10, 5; 2, 1; 2, 1 | |
| the same with a print of the object shadow draws and the swizzled targets' memory | the same with the radius 1.0 | 2, about 570 s (ended by the tool's limit, not the game; the second with `HALO2_PORT_ASSUME_STOP=1`) | reached (the shadow draws from frames 1,725 and 1,721; no time, the runs having no summary) | 2,381; 2,397 | 0 (at the last print 3,200 shadow draws, 3.46 million vertices, all finite, in each) | 5,245; 5,071 | 127,967; 114,193 | 1,402, 661; 1,442, 681 | |
| the same with the check, A pressed on | the same | 1, 2,400 s | 585 s (the first level from 363 s) | 4,510 | 0 (at the last print 13,600 shadow draws, 14.7 million vertices, all finite) | 2,894 | 55,386 | 5,671, 2,793 | 4,509, 0; 4,026, 0 |
| round 347's code (the notes' shapes) | main's with the radius 1.0 | 3: 780 s, 900 s, and 660 s with A pressed on | 430, 430 and 445 s | 3,132; 3,620; 2,465 | 0 | 4,326; 4,211; 4,578 | 89,966; 89,946; 103,790 | 2,910, 1,415; 3,876, 1,898; 1,577, 746 | |
| the same with the check | the same | 1, 2,400 s | 677 s (the first level from 429 s) | 4,419 | 0 | 2,451 | 41,582 | 5,497, 2,706 | 4,418, 0; 3,936, 0 |
| round 346's end with a watch on the built-in light's kind and mode (never fired) | main's, with round 346's copy of `function_0497a0` | 2: 720 s, and 660 s with A pressed on and `HALO2_PORT_ASSUME_STOP=1` | 470 and 434 s | 2,792; 2,589 | 5.78 and 4.64 million | 3,695; 4,624 | 83,064; 90,036 | 2,236, 1,078; 1,819, 867 | |
| round 347's code | main's own | 2, 660 s, the second with A pressed on | 439 s in both | 2,631; 2,601 | 4.88 and 4.74 million | 4,608; 4,488 | 96,938; 96,908 | 1,904, 912; 1,847, 881 | |

No run stopped in the game: each ended at its time limit (or the
print's fault, or the tool's limit), 0 missing functions, no
`__assume(0)` report, none left to the software path but the swizzled
target's. The check's frames one step apart in a byte in a few pixels
(its allowance) were 4 in each check run. In every plain run the
page-protection calls (78 to 89) dropped one or two images, each of them
newer than the memory (in the two check runs: 90 calls, one image, not
newer); no run met stop 13. A gamepad script
that moves the sticks after the menus (the 900 s run) did not move the
second level's view: in all these runs it is the still, close view that
the rounds since 344 had seen, and the rows below show what it was.

| Code | Game source in the root | Runs | Second level from | Frames presented | The view's angle across in the second level | Draws a frame there | With no depth test: triangles left out with a corner of no finite place | Drawn in the depth buffer's pass alone | On a swizzled target (64 x 64): draws, clears | With the check: frames compared, differed; depth buffers compared, differed |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| round 347's code, longer | main's with the radius 1.0 | 1, 1,440 s, the sticks' script | 407 s | 6,745 | | | 0 | 6,828 | 10,137, 5,026 | |
| the same | main's own | 1, 1,440 s, A pressed on | 407 s | 7,170 | | | 29.3 million | 6,715 | 10,976, 5,448 | |
| round 347's code with a print of the view's constants | main's own | 1, 600 s | 435 s | 2,524 | 0.92 degrees in each of the 32 frames printed | 188 | 4.34 million | 3,742 | 1,701, 808 | |
| the same | main's with scratch limits for the first-person camera's field of view | 2: 660 s, and 900 s with the sticks' script | 440 s in both | 1,857; 2,043 | 64.1 degrees in each of the 5 and 13 frames printed | 697 | 1.09 and 2.79 million | 4,306; 4,552 | 291, 133; 722, 326 | |
| round 347's final code | main's with both scratch values (the limits, and the radius 1.0) | 1, 900 s, the sticks' script | 403 s | 2,242 | | | 0 | 7,518 | 1,116, 518 | |
| the same with the check | the same | 1, 1,380 s, A pressed on | 589 s | 2,120 | | | 0 | 3,983 | 869, 402 | 2,119, 0; 1,655, 0 |

The section on the first-person view, below, has what these rows mean.
The level's own view costs far more than the close one: with four or
five runs at once on `llvmpipe` it was drawn at about 0.6 to 0.7 frames
a second (about 320 frames in the 900 s run's 456 s of it; about one a
second with two runs at once), against about 4 a second for the close
view, and the game's clock follows the frames (640 ticks in those 456
s), so these runs saw the level's first 20 to 34 s only.

Without the check: 177 frames in 30 s (the headless device: 157), 38,817
draws, none left to the software path; 6 copies of the memory to the
images and 60 back; 559,638 triangles read past level 0.

For 330 s with the scripted gamepad (START at 8 s, then A and START
through the menus to a campaign's start), the backend takes the game
through the menus, the first level's loading and into its first frames in
about 240 s: 1,979 to 2,046 frames in six runs, 314,816 to 452,657
draws through the pixel stage, 51 to 65 shapes and 53 to 66 pipelines,
24,659 to 30,642 reads of render targets from their own images and 965
to 1,387 copies of an image to the memory. Of those draws 12 to 36 were
left to the software path in the runs that reached the level's draws
with a transparent white border, before the backend had border colours
of its own; the two runs after that stopped before those draws (and
before the fogged ones), with none left to the software path, so in the
whole game the border colour is not seen yet (the test checks it).
There the game stops at its first physics step, the same in every run: a
write through `g_484b38`, a scratch block no source file sets
(src/unknown_31c100.cpp), not the device's. How many of the level's
frames are drawn before the stop changes run to run (the physics step is
on its own clock): the level's last frame is its opening's white under
the two black bars in every run. What those frames show of the device's
gaps: 15 to 20 draws with a cube map on stage 1 while that stage's mode
reads a flat texture (stage 0 in the cube mode; read as 0, counted), and
450 to 514 push words of the game's own visibility tests (method 0x17c8,
two words; unknown_020560.cpp begins a test with them), passed over and
counted: the visibility tests counted no pixels then (they do since round
340: "The visibility tests" below).

**Mip levels** (round 339, both paths). What the game's code shows:
texture_cache_bitmap_build_texture gives a map's texture one level more
than bitmap_get_mipmap_count's number, over the map's pixel data, where
the levels follow one another with nothing between (function_135a30
finds a level's pixel by adding up the levels before it, each half the
one before and never below one texel, or one block of four for a
compressed bitmap). function_47ea0 sets the mip filter with the other
two filters (1 point, or 2 linear), function_21a80 and function_023540's
draws set it to 0, and the level bias and the largest level are 0
wherever the code gives a value (function_189a0 passes a material's own
values).

The pixel stage finds every level of a flat texture in the memory (in a
texture the device made, at the device's own places, which its lock
calls give; in one the game made, one after the other) and works out
one **level of detail per triangle and stage** (`port_pixel_lods` in
`graphics_pixel.c`), from the texture coordinates' planes through the
triangle's three corners on the screen (`port_triangle_texture_planes`
in `graphics_raster.c`): the larger of the two directions' change a
pixel, in texels of level 0. At most one texel a pixel is magnified:
the magnifying filter on level 0 (the number 0). More is minified: the
minifying filter, and the base 2 logarithm of the change plus the
stage's level bias (a float's bits in the state's word) is how many
levels down a texel is a pixel large. A stage that reads its levels (a
flat texture at its own coordinates, more than one level, a mip filter)
reads the nearest level with the point mip filter, and with the linear
one the two levels around that number weighed by its part after the
point; never past the last level nor before the stage's largest level.
A stage that reads no levels reads level 0 under the minifying filter
(the number 0.25).

Both paths read a triangle whose corners share one w at that one
number: the software path keeps it for the triangle's pixels, and the
backend gives it to its fragment shader with each corner, where every
texture is read at an explicit level of detail (above).

**The level at each pixel** (round 340, both paths). Where the corners'
w differ (a triangle that goes into the depth: the coordinates weighed
through 1/w), the change a pixel is worked out at the pixel itself
(`port_pixel_lods_at` in `graphics_pixel.c`): the triangle gives the
plane of 1/w (the depth plane on w, `port_triangle_depth_plane`) and on
each stage that is on the planes of u/w and v/w through its three
corners (`port_triangle_lod_planes` in `graphics_raster.c`); at the
pixel's column and row, q and p from the planes, u = p / q, and the
change of u along a row (p's change less u times q's change, over q),
and so on for v and down the columns. The larger direction gives the
level as above. The base 2 logarithm is the port's own (`port_log2`:
the float's exponent, and the rest from five terms of the series of
2 atanh(s) / ln 2, s = (m - 1) / (m + 1)), so that the two paths need no
host logarithm that could round apart; the software path keeps every
step as written (no multiply joined with an add) and the shader marks
every step NoContraction, so the levels agree to the bit. The backend's
corner grows from 11 to 17 vectors (the planes, flat), the uniform
buffer takes each stage's eight numbers for the level (the texture's
size, the bias, the last and largest levels, whether it reads levels
and weighs them), and the shader reads the pixel's place in every
draw. The backend's texture images hold every level,
each decoded by the software path's texel reader. `pixel_test.cpp`
checks the nearest level at four rates, two levels weighed a quarter
and a half, no mip filter, a largest level of 2, level biases of 1 and
-1, and a texture header built as the game builds one over contiguous
levels, and a quad from w 1000 to 4000 whose level changes three times
along each row (at the pixels where the texels a pixel pass 2^0.5,
2^1.5 and 2^2.5; worked out once for each triangle it would be one level
a half); all the same bytes from both paths.

In the shader the per-pixel work of the flat stages sits inside a branch
(round 341): a triangle whose corners share one w gives its one number
with each corner and the branch is not taken; one that goes into the
depth takes it, and the two results meet again after it.

**Cube maps and the dot-product reads** (round 341, both paths). The
place such a stage reads is worked out at the pixel (a direction's
largest part chooses a cube map's face, the other two over it the place;
a dot-product mode multiplies the stage's coordinates with the texel an
earlier stage read), so its level of detail is too, for every triangle,
whatever its w. The triangle gives the planes of all four coordinates
over w on every stage such a read needs (the stage itself in the cube
mode, 3; stages 1 and 2 for the flat read at two dot products, 9; stages
1 to 3 for the cube reads at three dot products, 11, and at the eye's
reflection, 12) and the plane of 1/w (taken as 1 where a corner is not
before the eye); at the pixel each coordinate and its change across the
pixel come from them as above. Then:

- a cube map at a direction: the place on the face is the part across
  (or down) over the part along the face's axis, so its change is the
  first's change less the place times the second's change, over the part
  along the axis; half the face's size makes it texels;
- the dot-product reads: a product's change is the coordinates' change
  times the vector. The vector is taken as the same at the pixel's
  neighbours (a choice: it comes from an earlier stage's texel);
- the reflection: twice the vector times its product with the eye over
  its own length squared, less the eye, with the change of each part
  worked out by the same rules of a product and a quotient.

The larger direction's change gives the level through the stage's rule
as for any other read: the stage's level bias, largest level and mip
filter, the minifying filter where the texture is drawn small and the
magnifying one where not. These steps are written once, in
`graphics_lod.h`, with every operation a macro, and compiled twice:
`graphics_pixel.c` includes it with the operations as single-precision C
arithmetic, `graphics_shader.c` with each as a SPIR-V instruction marked
NoContraction. So both paths choose the same face, the same filter and
the same level; the test's frames are the same bytes from both.

A cube map's levels are found as a flat texture's are, within each face
(in one the device made each face has its levels one after the other; in
one the game made over its map's pixel data, the same, the face rounded
up to 128 bytes). The backend holds a cube map as one image of six
layers with all their levels and its shader chooses the layer and the
place itself, from the same face rule: the software path reads a face as
a flat texture with its edges clamped, and the host device's own cube
map read would filter across the faces' edges instead. The corner the
backend gives its vertex shader grows from 17 to 23 vectors (the planes
of four coordinates on four stages, flat), and to 24 since round 346
(the window z's plane, flat); a host device that takes
fewer vertex inputs than that, or passes fewer than the 92 parts the
vertex shader hands the fragment shader (23 vectors), is refused at
start-up with a note (the headless device goes on).

`pixel_test.cpp` checks, on a cube map of 64 x 64 and seven levels: the
nearest level at four rates under mode 3; the level changing along a
quad whose direction's largest part changes, and along one that goes
into the depth; two levels weighed by the linear mip filter; a face read
through the minifying filter where it is drawn small and through the
magnifying one where not; a flat texture at two dot products at four
rates, with a vector half as long, and into the depth; a cube map at
three dot products and at the eye's reflection, its level changing along
the quad. The vertex shader and 420 fragment shapes made from these
modes with random combiner words pass the public SPIR-V validator.

**A cube map on a stage whose mode reads a flat texture** (round 341).
The whole game draws so in the first level's first frames: 14 to 18
draws in 330 s, all of one shape, with stage 0 in the cube mode, a cube
map on stage 1 whose mode reads a flat texture, and a program whose
second combiner multiplies the two stages' texels. The stage is read as
the flat texture its header describes without the cube bit: the first
face, with that face's levels (a choice: the game's code shows no value
for it; before, the stage read 0 and the draw was counted). The backend
makes a flat image of that face. A flat texture where the mode reads a
cube map is still not read, and counted.

**Fog** (round 339, both paths). The game turns fog on at start-up
(unknown_01cf50.cpp) and sets the fog colour from the scene
(unknown_03bcb0.cpp); it sets no fog table mode, range or density
anywhere, so the fog factor is the vertex program's own fog output
(output 5). The vertex stage keeps that output's first part
(`graphics_program.c`), the rasteriser weighs it across the triangle as
it weighs the colours (through 1/w where the corners' w differ), and
with fog on and a pixel program that reads the fog register, the
register is the fog colour with that factor, kept within 0 to 1, as its
alpha; the program's final combiner mixes by it (1 leaves the pixel as
it is). Without fog, or under a vertex program that writes no fog
output, the factor is 1. The backend gives the factor to its fragment
shader with each corner; `pixel_test.cpp` checks factors of 1, 0, 0.25,
2 and -1, a factor weighed through 1/w, fog off and a program with no
fog output, the same bytes from both paths.

In the whole game the menus and the title scene read no fog (0 draws in
30 s). The first level's first frames do: 101 to 329 draws with fog on
whose pixel program reads the fog register, in the four runs that got
that far before the stop (two drew none), and about 10,000 to 35,000 vertices
whose program wrote a fog output. Those frames are the level's opening
white; the last frame is the same picture with the fog factor left at 1
(a scratch build), so what fog looks like in the level is not seen yet:
it needs the level to run past its first physics step.

**Choices where the game's code shows no value:** the alpha and colour
as bytes for the alpha test; the magnifying filter when the texture
changes by at most one texel a pixel; one level of detail a triangle
whose corners share one w, else one a pixel with the port's own base 2
logarithm (five terms of a series, within 2e-6 of the exact one);
the nearest level at a half taken as the further one; a largest level
past 0 read under the minifying filter even where magnified; a level
bias that is no number within 16 levels read as 0 and counted; a fog
factor of 1 under a vertex program that writes no fog output (counted
per vertex); texture modes other than 0, 1, 2 (since round 343), 3, 4,
9, 11, 12 and 17 read as zero and counted; a cube map is read with its faces' edges clamped, at
the level and through the filter its place's change across the pixel
gives; a dot-product read's level from the coordinates' change alone,
the vector taken as the same at the pixel's neighbours; a cube map on a
stage whose mode reads a flat texture read as its first face; since
round 343, a flat texture on a stage whose mode reads a cube map read
as every face of it, a volume on a stage whose mode reads a flat texture
read as its first slice (each level's first slice), a flat texture (or
a cube map's first face) on a stage whose mode reads a volume read as a
volume one slice deep, and (since round 344; before, not read and
counted) a volume on a stage whose mode reads a cube map read as its
first slice on every face (each level's first slice); a volume's level of detail from the changes of
its first two coordinates alone, as a flat texture's, each level its own
depth deep; a dot-product vector's bytes
are rounded to the nearest; where two parts of a cube map's direction
are equally large the earlier face (x, then y) is taken; a triangle with
a corner more than 2,047 pixels from the window's first pixel cut there
(the guard lines, below the near plane's cut in `graphics_raster.c`); a
pixel's depth tested against the near plane less a 1024th of itself; the stencil
test before the depth test, and after the alpha test when a failing
test would change the stencil. With the backend: the texels as four
floats each (what the texel reader gives); the level of detail given
with each corner and read as an explicit level; a border colour's four
parts as floats, the colour word's bytes over 255; the sizes of the staging ring (32 MB), of the
texture images' room (256, 768 MB) and of the uniform buffer (1,024
slots of 1,024 bytes since round 343, 768 before), the host's and not
the game's; a volume as a layered flat image, a layer a slice, each
level filling as many layers as it is deep. Since round 344: a depth
texture's (format 0x2e) compare with the texel's depth on the left of
the shadow compare function, one level, linear where its header has a
size word, its border the stage's border colour with no compare,
compared at each texel before the linear filter weighs the four, read
so under modes 1 and 2 (under any other mode compared with 0, the
backend leaving those draws to the software path: none in the game), a
function outside 0x201 to 0x207 passing nothing; the
game's 0x2e depth target worked on with 0x2a's word; the backend's
image of a depth texture holding each texel's 24-bit depth as a float
(a whole number below 2 to the 24th, so exact), compared in the
shaders.

### Shadow maps: the game's own depth surface (round 344)

**What the game's code shows.** `function_1d6f0` builds a surface's
format word, and for the surfaces the game calls alternate it gives the
format 0x2e, linear or not. `function_1d770` makes entry 9 of the
render surfaces that way: `function_1db10(9, 512, 512, 1, true)`, 512 x
512 words of four bytes from the low physical allocator, a linear
header with its packed size word (`function_1df20`). The level's light
passes use it (`include/selected_source_pass.h`, `function_30ed0` for
each light): render mode 10 binds target 9 (`function_14bc0`: the
colour target `g_484f50`, format 0x12, over the same memory, and entry
9 as the depth target), clears the depth to 1.0 (`function_14b60(0x60,
0, 1.0f, 0)`), sets a depth offset of 550 and a slope of 2
(`function_0495e0`) and draws the light's casters; render mode 11 sets
the shadow compare function to 0x204 (`function_0496f0`) and draws the light,
whose pixel program reads entry 9 as a texture; `function_049740` sets
the function back to 0x200 after. A scratch print in the whole game
(round 344, not kept) showed the read: the map on stage 0 under texture
mode 2 (the program's `PSTextureModes` 0x22: stage 0 mode 2, stage 1
mode 1), the border address mode and the linear filter, the header
`function_1df20` builds with format 0x2e; in the menus' 3D scene entry 9
is 128 x 128 (`function_01ddd0` sizes it per pass), and its first
combiner's alpha is the constant's alpha times the texel's plus one
less the constant's alpha: the texel weighs how much of the light is
kept. The light's vertex constants
(`function_0494b0`) scale the map's coordinates by its 512 texels and the
third by 16777215, the largest 24-bit depth. In the second level's
first minutes the pixel stage meets about 3,000 to 3,600 draws that
read a texture of format 0x2e (the notes' format line, below), and
nothing else it does not read.

**What both paths do.** A depth target of format 0x2e is worked on as
0x2a's: the depth in the top 24 bits of each word, the stencil in the
low 8 (`port_depth_describe`; `PORT_SHADOW_FORMAT`), so mode 10's clear
and draws write the map. A depth target may lie where a colour target
may (`port_target_memory`): in the device's window or in the game's own
physical memory, 0x61000 up to the window, where entry 9 lies (a
scratch print in the game, not kept, found the menus' 128 x 128 map at
0x02b1b000 with the header 0x12e29 and the size word 0x0707f07f).
Until the round's last change the device took a depth target in its
window alone, so in the game the light passes' depth target was refused:
mode 10's clear was not done, its casters were drawn with no depth test
and wrote no depth, and every read compared whatever the memory held
(a scratch print of the map at every 300th read: every word other than
the clear's, the least depth 0, in the menus' map and the level's 512 x
512 one). The pixel test had put its map in the device's window, so it
did not see that; it now also checks the game's header. A texture of format 0x2e is read through the
shadow compare under modes 2 (the game's) and 1 (`graphics_pixel.c`'s
`port_sample_shadow` and `port_shadow_test`), not as a volume: each texel's
24-bit depth against the read's third coordinate over q, under the
function the shadow compare state holds (the public OpenGL numbers, as the
game's other compare states: 0x200 never to 0x207 always), 1 in all
four parts where it holds and 0 where it does not; the linear filter
weighs the four texels' results (the public descriptions of the
graphics unit's shadow maps compare at each texel before the filter).
Its coordinates are in texels where the header has a size word (entry
9's; the game's own list of linear formats, `function_1d4b0`, does not
name 0x2e, since `function_1d6f0` gives it to both kinds), one level.
The backend left the mode 10 draws to the software path, because
their colour target lies over their depth buffer (a rule since round
338); since round 346 it draws them in the depth buffer's pass alone,
with no colour image (the section on the casters on the backend). It
draws the mode 11 reads itself: `port_vk_texture_of` makes
the map's image from the memory through a copy of the sampler whose
function is `PORT_SHADOW_RAW` (the texel read then gives the depth
itself, as a float, with no compare), after bringing the backend's
depth image to the memory if it is newer, as for any target read as a
texture; the shader key carries each stage's function
(`shadow_functions`, under modes 1 and 2 alone: the backend leaves a
depth texture under any other mode to the software path, the notes'
"texture" reason), and `graphics_shader.c`'s `port_sample_shadow_ids`
reads the map as a flat texture of one level with
`port_shadow_tap_ids` comparing each fetched texel with the third
coordinate over q before the filter weighs it (the border colour not
compared, as in the software path; not-equal unordered, as C's `!=`).

**A choice: which side of the compare the texel's depth is on.** The
public descriptions found do not say. The texel's depth is on the left
(greater: the texel's depth greater than the reference), so a place
nothing stands in front of reads 1: the map is cleared to the largest
depth and the casters are drawn with a depth offset pushing them away
from the light (the device applies it since round 345, below), so the place that drew a texel, and any place where no
caster was drawn, compares greater, and mode 11 is the pass that adds
the light, whose first combiner keeps all of the light where the texel
is 1 and one less the constant's alpha of it where the texel is 0. The
other side would light exactly the shadowed places. Under the border
address mode a read outside the map is the stage's border colour, as
for any texture, with no compare (a choice too).

`pixel_test.cpp`'s seventh frame checks it: the headers `function_1df20`
and `function_14bc0` build, over a 64 x 32 texture's memory (format
0x12e29 with its size word, and a 0x11229 colour target over it); the
depth cleared to 1.0 and a quad drawn at w 4000 with colour writes off,
whose words must be 4000 and the clear's in the memory; the game's own
header for entry 9, in its physical memory below the device's window,
taken as a depth target as the colour target's header there is taken
as a colour target (`port_surface_taken`: the headers alone, the memory
not touched); then eight reads
under 0x204 and mode 2: in front of and behind the quad's depth, before
and at the clear's, over q = 2, between two texels under the linear
filter (a quarter of the lit one: 0x40 in each byte), under 0x200 (0),
and in front again under mode 1. Each
is the test's own copy in every run; with the backend the eight draws
are the backend's (the check on the backend's draws counts the one left
to the software path: the quad), and with the backend alone the
software path reads none of their pixels (the count stays). Fault
injection: the compare's sides swapped, no division by q, 0x200
passing, the map read in the swizzled order, the filter's texels read
by the point filter, 0x2e refused as a depth target, a depth target
taken in the device's window alone, and mode 2 reading the map as a
volume each fail the checks; in the shaders, greater
compared as greater or equal, the reference not over q, the compare
made once on the weighed depth instead of at each texel, and the
backend's image made through the compare (no raw depth) each fail the
shadow check with the backend alone and the frame check with the check
on (the later checks fail with them: the test's expected frame builds
on the earlier draws).

### The light passes' depth range and depth offset (round 345)

**What the game's code shows.** Render mode 10 (`render_mode_begin` in
`include/selected_source_pass.h`) binds target 9, or target 10 when
`g_4ba014`'s bit 4 is set and its bit 5 clear, clears it and calls
`function_0495e0`, which sets the depth clip control to 1 (0x10 when bit
4 is set), turns the solid offset on and sets the offset to 550.0 and
the slope to 2.0 (floats in the states' words). Mode 11
(`function_0496f0`) sets the depth clip control to 0x10 for the reads;
`function_0496a0` and `function_049740` set things back after them, and
`function_13450` sets the control to 0 for every view. A scratch print
in the whole game (round 345, not kept) showed the casters' state as the
device sees it: the depth test on z (not on w), less or equal, written;
colour writes off; the cull mode 0x901; the depth clip control 1; the
offset on, 550 and 2; a light with a perspective (w from about 0.1 up),
and the device's depth clip planes 256 to 16777215. It also showed
target 10 (128 x 128, cleared white, with no depth buffer) at entry 9's
memory: the two share it, as the game's render surfaces do.

**Why the second level's maps were full.** Round 344 found every word of
the second level's maps off the clear and the least depth 0. Scratch
prints at every 300th read (round 345, not kept) found the cause: there
some of a light's casters reach behind the light. By the 2,400th read,
8,475 triangles had corners on both sides of the light's own plane (w
at or below 0 at a corner) and 27,915 lay wholly behind it (the least w
-3.1); their corners' window z ran from about -1.9e9 to 2.8e9. The device
drew them as their window places showed them: a corner behind the eye
lands on the far side of the window, so such a triangle spread across
the whole map, and its depths, outside 0 to the largest, were held at
the ends (1.58 million pixels at 0 and 717,016 at the largest by then).
So every word was off the clear and 13,432 of them 0, the same in every
run. In the first level no caster reached behind the light (no such
triangle, no pixel outside the range). No draw on z or with no depth
test had a triangle with a corner at or behind the eye but the light
passes' (the draws on w have them, and are cut at the near plane
already).

**What both paths do now.** With the depth test on z and the depth clip
control's lowest bit set (`graphics_target.c`), the triangles are cut at
the depth range before they are drawn, for both paths alike
(`graphics_raster.c`'s `port_clip_depth_range`). The window z times w is
a sum of the corner's place before the division, so it changes evenly
along an edge there; a triangle keeps the part where it lies from 0 to
the largest depth times w, cut at each bound as the near plane's cut is
made (a new corner from the same end of a shared edge, every output
weighed there). Both bounds hold together only where w is not negative,
so the parts at or behind the eye go too. Under the control's value 0x10
a depth outside the range is held at its end. (Until lane 2's round 260
the value 0 held it too; since then 0 leaves out what lies outside the
range, as the lowest bit does, and only 0x10 holds.) With the depth test on z and the solid offset on
(`graphics_pixel.c`), each triangle's depth moves by the offset plus the
slope times its depth's largest change across one pixel (in x or in y),
in the depth word's steps, before it is tested and written: a caster is
written 550 steps and more further from the light than it lies, so a
surface that reads the map is not in its own shadow. The backend left
a draw with the offset on to the software path; the light passes' casters
went there anyway, their colour target lying over their depth buffer
(since round 346 the backend draws both, the offset in the z plane its
shader sums: the next section).

After the change, in the second level the maps hold the casters: at the
sampled reads of a 900 s run, 118,947 to 121,771 of the 262,144 words
off the clear, the least depth 1,051,378 and the most 4,223,534, none at
0; no pixel outside the range; 83,064 triangles cut at the range. The
first level's maps hold their casters as before (the offset's size is
checked by the test, not measured in the game). The run presented 4,483 frames against 2,954 to 3,271 in the
three runs before the change (the triangles through infinity had been
drawn across the whole map).

**Choices.** The lowest bit of the depth clip control leaves out the
depths outside the range, and it is done as a cut of the triangle (the
public descriptions of the graphics unit's near and far cull and of
clipping before the division); 0x10 holds them at the ends, as the device
did for every draw on z before. The game's own values fit that reading:
the depth passes into the map ask for 1, and the colour pass into target
10 (no depth buffer) and the reads 0x10. The offset follows the public
OpenGL definition of a polygon offset: the slope times the depth's
largest change across a pixel, plus the offset in steps of the depth (the
depth here being in the 24-bit steps already). It applies with the depth
test on z alone (no pass of the game's sets it on w). The depth bias is a
rule of its own (lane 2's round 260): each step of it moves a triangle's
depth towards the eye by one step of the depth word and by the change of its
depth across one pixel. The game asks for 1 for what it lays on a surface
drawn before, and for 8 in one other place. And a texture coordinate that is
no number counts as a place far off the texture, on both paths. A draw with no
depth test whose triangles reach behind the eye was drawn as before (no
such draw found in the runs, whose prints looked for a w at or below 0;
round 346 counted every w not above 0 and found millions, every one with
a corner of no number or an infinite one: the next section).

`pixel_test.cpp`'s seventh frame checks it, over a 64 x 32 texture's
memory with the headers of the shadow map's section (a colour target over
the depth surface, colour writes off, the depth test on z, less or
equal): a quad whose window z goes from -4,000,000 to 12,000,000 under
the control 1 (the pixels before 0 left at the clear, the rest at their
depth) and under 0x10 (held at 0); a triangle with two corners at w 2
and one behind the eye at w -2, its depth 0 at w 1: the rows its corner
behind the eye would reach are left at the clear, and the rows between
the two corners and the cut hold the depth 1/w gives there; and the
offset: a flat quad written 550 further, a quad rising 1,000 a pixel
written 2,550 further, and a flat quad as it is once the offset is off.
With the backend the six draws were the software path's (the check on the
backend's draws counted them, with the shadow map's quad); since round
346 the backend draws them in the depth buffer's pass alone. Fault
injection: the cut left out fails the first two checks, the offset left
out the third, and the cut made under 0x10 too the first.

### The casters on the backend, the eye's plane and swizzled targets (round 346)

**The casters' shape.** A scratch print in the whole game (round 346,
not kept) showed every caster draw of the light passes (2,100 in 600 s,
the menus' and the first level's) in one state: colour writes off (the
mask 0), no alpha test, stage 0's texture on under mode 1, a pixel
program, no blend, no stencil test, the depth test on z, less or equal,
written, the offset on (550 and 2), every triangle through 1/w, and the
colour target over the depth surface (128 x 128 in the menus, 512 x 512
in the first level at entry 9's memory). The notes of that run counted
2,207 draws left to the software path for the depth buffer: the casters.

**The depth buffer's pass alone.** The backend now draws a draw that
writes no colour (the write mask 0) with the depth or stencil test on in
a render pass of the depth buffer's image alone (`port_vk_depth_pass`,
the depth image's own framebuffer, a pipeline with no colour
attachment; the pipeline key's pass 2): no colour image is made, so the
colour target lying over the depth buffer, or over another target, no
longer sends the draw to the software path. With no alpha test the
shape leaves out the program, fog and textures (nothing they give is
written, and the alpha test is the one thing that would read them), so
every caster takes one shape; with the alpha test the shape keeps them.
The notes count these draws ("drawn in the depth buffer's pass alone").

**The depth on z from the plane.** A draw on z took its depth from the
host device's own weighing of the window z, which clips outside 0 to w
and rounds in its own way: drawn in the depth pass, the depth range
check under 0x10 (the depth held at the ends) failed. Every draw with
the depth test on z now takes its depth from a plane, in both paths:
`port_triangle_z_plane` (`graphics_raster.c`) gives the window z's plane
through the three corners (the depth at the first corner's place and
its changes across x and down y, as the depth plane on w is made), with
the depth offset added when it is on (the offset plus the slope times
the larger change). The software path's rasteriser takes it for every
draw on z; the backend hands it to the vertex shader as a 24th corner
vector (`PORT_PIXEL_CORNER_Z_PLANE`, flat), and the fragment shader sums
it at the pixel's centre in the same order with no contraction, rounds
it to the 24-bit step and holds it at 0 and the largest, and writes it
as the fragment's depth (the largest being 1.0 in the depth image's
24-bit format, so the word is the software path's). The offset being in
the plane, the backend draws the draws with the offset on too (round
345 had left them to the software path).

**The eye's plane with no depth test.** The notes counted, before the
cull, the triangles with a corner whose w is not above 0 that no cut
leaves out: in three runs 5.3 to 9.0 million in the draws with
no depth test, none on z without the depth range's cut. Two scratch
prints (not kept) found every one of them in five triangle strips a
frame (740, 1,389, 2,155, 1,027 and 92 vertices) drawn with no depth test
into a colour target at the shadow map's memory (format 0x12, the colour
written, no blend), the vertex colour black: in 600 s 2,525 such draws,
2,637,071 triangles, 5,404,801 corners whose w is no number and
2,506,412 whose w is infinite, 7,911,213 whose x or y is no number, and
no triangle with all three corners finite (none with a w at 0 or below 0
that is a number). Why the game's vertex program gives these corners no
number was not known then (a constant it reads, or its input); round 347
found it, a constant: the section on the object shadow pass, below. Both
paths drew them as they came. Since this round, a draw with no depth test
(`graphics_target.c`, before the cull) leaves out the triangles with a
corner whose x, y, z or w is no finite number, and cuts the rest where
w reaches `PORT_EYE_NEAR` (1/65536) as the near plane cuts the draws on
w (`port_clip_eye`, `graphics_raster.c`): a triangle across the eye's
plane is drawn from its corners in front out to the guard lines, not
through infinity, and one wholly behind the eye is left out. The notes
count both ("triangles with no depth test cut at the eye's plane, and
left out with a corner of no finite place").

**Swizzled render targets.** `function_14850` makes two 64 x 64
textures of bitmap format 11, whose level 0 surfaces are
`function_14bc0`'s targets 16, 29 and 17 (the format word 0x06610629:
format 0x06, the swizzled twin of 0x12); round 344's scratch print found
the title drawing four-corner fans into one, which the device did not
draw. A 2D level of format 0x06 or 0x07 (the twin of 0x1e) in target
memory, with no size word, is now a target too: a draw or a clear on
it unswizzles its pixels into rows (`port_swizzle`, `function_358d0`'s
order, after bringing the backend's image of the memory back when it is
newer), the software path draws or clears the rows, and they are
swizzled back. The backend has no swizzled images and leaves these draws
to the software path; the notes count the draws and clears, and since
round 347 list them by the target's shape. The game makes swizzled
render entries too (`function_1d770`: entry 13, 256 x 256 with three
levels, and entries 21 and 22), which the device would take the same
way; a scratch print in round 347 (not kept) found the whole game's runs
drawing into one target only, one of `function_14850`'s (its data in the
textures' memory): 50 draws and clears before the second level, the rest
from its start.

**Tests.** `pixel_test.cpp` (79 checks): after round 345's checks, two
slanted casters (corners at three w, their depths between the 24-bit
steps, the offset on, the second over the first under less or equal);
the eye's plane with no depth test (the triangle across the eye drawn
from row 18 down to the target's bottom and nothing above it, a triangle
wholly behind the eye and one with a corner of no number left out, two
cut and one of no place in the counts); four-corner fans in the vertex
colour and an added one into a swizzled 64 x 64 level, each word checked
at its swizzled offset within a step in a byte; and with the backend,
eleven draws in the depth buffer's pass alone (the shadow map's quad,
seven casters and the visibility tests' three) and none left to the
software path. After each light-pass check the test prints the checksum
of every word of the map ("depth words"), and `test.py` wants each the
same in every way: the backend's depth on z is the software path's word
for word. `frame_test.cpp`'s clear of a target the device did not work on
is now a clear of a 64 x 64 swizzled level, whole and in a viewport,
every word checked at its swizzled offset. Fault injection (scratch
copies, never the tree): the shader's sum in another order passes the
checks but changes the slanted map's words, which `test.py`'s comparison
fails; the offset left out of the backend's plane fails the offset
check; no depth-only pass fails the count; the z plane not handed to
the shader fails four checks; a swizzled target written back in rows,
or read and written with x and y swapped, fails the pixel and frame
checks, and read in rows fails the pixel check; no cut at the eye fails
the eye's check, and the corners of no place cut instead of left out
fail its count.

Round 347 adds one check (80): the notes' counts by the swizzled
target's shape, read through `port_swizzled_shape_counts`: the 64 x 64
level's two draws and one clear, then a 32 x 16 level cleared once (every
word the clear's), counted under 32 x 16 alone, nothing under 16 x 32 and
nothing more under 64 x 64. Fault injection (scratch copies): the shape
kept with its width and height swapped, every draw and clear counted
under the first shape met, and the clears not counted under a shape each
fail this check and no other.

### The object shadow pass and its corners of no number (round 347)

**What the draws are.** Round 346 left out, in a draw with no depth
test, the triangles with a corner of no finite place, and counted
millions of them from the second level's start on. A scratch print in
the whole game (round 347, not kept: the first seven stream draws with
such a vertex, their constants and streams, then a deliberate fault, so
that lane 7's report gives the game's calls) found every vertex of those
draws of no finite place, and the calls: `function_4daa0` <-
`function_4d0b0` <- `function_3bc30` <- `function_44550` <-
`function_32350` <- `function_335e0` <- `function_2bcd0` <-
`function_13680`. `function_32350` (src/unknown_0350e0.cpp) is the
game's shadow of one object: it sets `g_4ba014` to 0x14, under which
render modes 10 and 11 draw into target 10, the 128 x 128 colour target
with no depth buffer (round 345's section), builds the light's view of the
object in the game's two built-in light records (`g_light_frame_storage`,
0x88 bytes, and `g_light_definition_storage`, 0xb8 bytes), and has
`function_48ee0` write the nine vertex constants from -56 that the
pass's vertex program reads. The five strips a frame (740, 1,389, 2,155,
1,027 and 92 vertices, indexed, the vertex colour black) are one
object's, the same in every frame of the runs' view of the second level.

**Why the corners were no number.** Constant -56 is the light's
direction times the inverse of the far distance, and `function_48ee0`
takes the inverse as -3.4e38 when the distance is 0. The distance is
`function_c1a80`'s (src/unknown_0bffa0.cpp): the definition's far value
times the frame's radius, the light frame's float at +0x40.
`function_32350` writes the frame's two points, its forward and up
vectors and its +0x74, and three of the definition's cone values, but
never the radius: the pass reads what the record starts with, and the
game source gave `g_light_frame_storage` no starting values then (it has
retail's since lane 5's round 350), so it
was 0. Then the far distance is 0, the inverse -3.4e38, constant -56
(1.98e38, 1.55e38, 2.29e38, infinite), constants -50 and -49 infinite,
and every vertex's place no number. That is the game source's data, not
the device's: the device reads the constants the game sets. (Round
346's base lacked the definition's starting values as well, its kind and
projection mode 0, which is how those runs reached the `__assume(0)`
defaults of `function_0497a0` and `function_48ee0`; main has them since,
and no run of round 347 reached either.)

**Measured with a scratch radius.** With a scratch copy of that one game
file whose light frame starts with 1.0 at +0x40 (for measurement only,
never in the tree; whether 1.0 is the game's own starting value this
lane cannot say, the record's bytes being the game image's, which the
source's lanes read), the constants are numbers (-56: -0.325, -0.274,
-0.390, -111.9; -50: 94.0, -270.2, 112.8, 0), the vertices lie inside
the 128 x 128 target (x 52 to 93, y 38 to 104 in the first prints, w
about 331), and a print at every 400th shadow draw counted 13,600 draws
and 14,696,160 vertices, all finite, in a check run of 2,400 s; in that
run and in the same check on round 347's code the two paths agreed on
every frame and every depth buffer (4,509 and 4,418 frames, 4,026 and
3,936 depth buffers, 0 differed), with none of these draws left to the
software path. So the device draws the pass as it is once the game's
constants are numbers, and nothing in the device was changed for it.

**Until the values came.** With main's source as it was the device left
the pass's triangles out (round 346's rule; 4.6 to 5.8 million in runs of
660 to 720 s), so the second level's objects cast no shadow of this
kind. That was not all it changed, as this section said until round 374:
the draw that lays the shadow on the floor had texture coordinates that
were no number either, and the software path drew the floor under it black
(lanes 1 and 2 found it, on the second level and on the fourth). Since
lane 2's round 260 such a coordinate counts as a place far off the
texture, on both paths, so the floor is drawn as it is lit. Main's
source has had the light frame's starting values since lane 5's round 350
(retail's, below), and the shadows are drawn; the rule for a coordinate
that is no number stays, for whatever else may hand one over.

**What retail gives (round 348).** Read from the retail executable with
the repository's own loader (`tools/xbe.py`, `tools/disasm.py`): the
record lies at the game's 0x47fd18 (the address
include/light_frame_storage.h names), in the image's initialised data,
and retail's image holds its starting bytes there: -1.0 at +0x30, 1.0
at +0x38, at +0x40 (the radius), +0x48 and +0x4c, 0.9 at +0x50 and
+0x54, 0.8 at +0x58, 2.0 at +0x68, 1.0 at +0x74, +0x78 and +0x7c, the
rest zero. No retail function writes the radius: every instruction that
names an address in the record is `function_32350`'s (stores to +0x00
to +0x3c and +0x74, as the source's), and the three functions it hands
the record's address to (`function_c1a80`, `function_c1d90`,
`function_48ee0`) only read +0x40. So there is no writer for the port's
start-up to reach: the game source's definition needs retail's starting
bytes, and the 1.0 that round 347 measured with is retail's own.

### The first-person view and its field of view (round 347)

**What the runs showed.** From round 344 to round 347 every run's frames
of the second level were one still, close view of dark surfaces,
whatever the gamepad did. A scratch print (round 347, not kept) of the
game's own view at every 25th frame gave it away. For each stream draw
it took the lengths of the first three numbers of constants -96 and -93
(the x row and the w row of the view and projection the game hands its
vertex programs: their ratio is 1 / tan(half the view's angle across)):
1.598 in the menus (64.1 degrees across), 1.919 in the first level (55.1
degrees), and 124.08 in every draw of every printed frame of the second
level, 32 frames from its first to the run's end: 0.92 degrees across
(and in two frames at the first level's start, before its own camera
takes over). The game was drawing the level through a telescope, and
the device drew what it was handed: 188 draws a frame, millions of
triangles cut at the guard lines.

**Why.** The second level is the first the player sees through the
first-person camera. `function_23c110` (src/unknown_23bc90.cpp) takes
the player's angle from `function_187130` and holds it between
`g_55e484` and `g_55e488`, two floats that the game source defines with
no starting values and nothing in it writes: both are 0, the angle
becomes 0, and the view's own lower limit (1 degree, `g_54e858`,
src/view_limits.cpp) takes over, which reaches the constants as 0.92
degrees across (the constants' angle is somewhat under the game's
number: with the scratch limits below the level's view is 64.1 degrees
across, the menus' angle). As with the light frame's radius
(the section above) this is the game source's data, not the device's;
the report asks the source's lanes for the two values.

**What retail gives (round 348).** Read from the retail executable as
for the light frame: retail's image holds zero at both (0x55e484 and
0x55e488), and two of its start-up initialisers store them, one each:
the function at 0x3782a0 stores 0.0174532924 (1 degree, its constant at
0x45dc54) into `g_55e484`, and the one at 0x3782c0 stores 1.91986215
(110 degrees, its constant at 0x45e098) into `g_55e488`. Their
neighbours at 0x378280 and 0x3782e0 store 1.22173047 (70 degrees) into
0x55e480 and 0x55e48c, which no retail instruction reads by address and
the game source does not name. All four are listed in retail's table of
start-up initialisers at the start of its initialised data (entries
0x461728 to 0x461734), the same table that lists 0x377670, the first of
the four initialisers src/view_limits.cpp stands in for with its
start-up object. The port's start-up runs every game file's static
constructors (lane 7's `port/link.py`), and src/view_limits.cpp's ran
in every run (the view's 1 degree lower limit, above): the port would
reach such an object for these two as well, but the game source has
none, so nothing writes them. The values round 347 measured with are
retail's.

**Measured with scratch limits.** With a scratch copy of that one game
file whose two limits start at 1 and 110 degrees (the range
src/view_limits.cpp gives the view's own limits; stand-ins for the
measurement, never in the tree, and not read from anywhere), the print
gave 64.1 degrees in every printed frame of the second level, and the
frames show the level's own first view, a room drawn whole: 697 draws a
frame, no draw left to the software path but the swizzled target's, no
texture mode or format the pixel stage does not read, 0 stream draws
not drawn. With the radius' scratch value beside it (the section above)
a check run of 1,380 s drew the level's view with its object shadows for
790 s: 2,119 frames compared, 0 differed (413 of them one step apart in
a byte in a few pixels, 810 pixels in all, every one a blended pixel:
the check's allowance); 1,655 depth buffers compared, 0 differed; 2,548
draws read a shadow map; no triangle of the object shadow pass left
out. A plain run of 900 s beside it reached tick 1,020 of the level's
clock (34 s) with nothing the device lacks in its notes. What the level
draws after that has not been seen: its own view runs at about a frame
a second on `llvmpipe`, and where that time goes is not measured yet.

### The swizzled target on the backend (round 348)

**What the game does.** The whole game's runs draw into one swizzled
target, one of `function_14850`'s two 64 x 64 textures (bitmap format
11, the format word 0x06610629: format 0x06, the swizzled twin of
0x12), whose level 0 is `function_14bc0`'s targets 16, 29 and 17: one
or two draws and a clear a frame from the second level's start on, and
about 50 draws and clears before it (round 347's counts). Later draws read the
level back as a swizzled texture. Until round 348 every one of those
draws and clears was the software path's, in a copy in rows, and with
the backend on, the level drawn in the host's memory was copied to a
texture image again each time a later draw read it (round 347's plain
run of the second level's own view: 4.25 million pixels drawn in
memory, all of them this level's).

**The image.** `struct port_target` and the backend's image carry a
`swizzled` flag (set by `port_swizzled_describe` alone). The backend's
image of a swizzled target holds the level in rows, as any of its
images does, and so do its buffer and, with the check, its kept copy of
the memory; the pixels change order only at the memory's side:
`port_vk_memory_rows` unswizzles the memory (`port_swizzle`,
`function_358d0`'s order) on its way to the image and for the check's
comparisons, and `port_vk_rows_to_memory` swizzles the image's rows
back into the memory when the game or the software path is about to
read or write there (`port_vk_download_memory`, which the four places
that copy an image back to its memory now call). An image is found by
its memory, shape and flag together, so a linear view of the same
memory would be another image (the game makes none).

**The draws and clears.** `port_target_clear` hands a swizzled target's
clear of the whole word to `port_vulkan_clear`, as for a linear target;
`port_target_draw` hands its draws to `port_target_draw_on` as it does
any target's, so the backend draws them through its pixel stage or its
plain pipeline. The software path draws on a swizzled target through
`port_target_raster`, which opens the copy in rows (bringing the
backend's newer pixels to the memory first), draws there and swizzles
the copy back: for a draw the backend does not take, a clear of some
channels alone, the headless device, and the check's twin. The notes
count the draws and clears the backend did on such an image apart from
the rest.

**The read.** `port_vk_target_texture` serves a texture from a target's
own image when the texture is the target's whole level 0 in the format
it is drawn in. Since round 348 that includes a swizzled target read as
its swizzled texture (0x06 or 0x07, the twins of 0x12 and 0x1e, 0x07
read with alpha 1), when no level past 0 is read: the image's rows are
what the texture's coordinates address (in fractions of the size, as
for any swizzled texture), so the shader reads them as it reads any
target's image. A texture with more levels read is read from the
memory, after the image's pixels come there.

**The check.** With `HALO2_PORT_GRAPHICS_CHECK`, at every presented
frame `port_vulkan_check_swizzled` brings each image of a swizzled
target up to date with what the game wrote, reads it back, and compares
it with the memory unswizzled: counted as compared, different (more
than one step in a byte somewhere) and near (one step at most), the
first few differences noted. The notes give the three counts.

**Tests.** `pixel_test.cpp` gains four checks (80 to 84), in its
seventh frame: a 64 x 64 swizzled level is cleared, three flat fans are
drawn into it (a wide band, a tall one, so a level read across would
show, and a small one with alpha 0x80), and a draw on the back buffer
reads it through the point filter at the texels' centres, one texel a
pixel (columns 170 to 233, rows 252 to 315); then the game writes two
texels through a lock, a fourth fan is drawn and the level is read
again (columns 250 to 313). The checks: both reads give the level's
texels in rows, every pixel; the level's words, read through a lock
after each read, are at their swizzled offsets; with the backend on the
clear and the four draws are the backend's (none the software path's
alone) and the first read comes from the backend's image with no copy
of it to the memory first (headless: all of them the software path's);
and the backend's image of the level, still held when the frame is
presented, is compared with the memory there and agrees with the check
on (none compared without it). The test keeps the texture until that
frame's present to see the last. `frame_test.cpp`'s clear of a swizzled
level now wants the backend's two clears when the backend is on (and
the memory's too with the check). Fault injection (scratch copies,
never the tree), each failing these checks alone: the image's rows
written to the memory unswizzled fails the fans' and the new words'
and reads' checks with the backend on (with the check on no image is
copied back, so nothing does); the memory not unswizzled on its way to
the image fails the reads and words with the backend on, and with the
check the reads and the frame check; the backend's image never read as
the texture fails the backend's check in both Vulkan ways; and the
check's comparison left out fails the present's check with the check
on.

**Measured in the whole game.** Lane 7's `port/link.py --run N
--run-through`, Vulkan on `llvmpipe`, `--port-opt 3`, its stand-in for
stop 8 and its scratch change for stop 9, main's game source with two
scratch files whose light frame and field-of-view limits hold retail's
starting values (measurement only, never the tree; the sections above),
two runs at once on a loaded host:

| Run | Time, gamepad | Second level from | Frames | Swizzled 64 x 64: draws, clears; of them the backend's | Pixels drawn in memory | The check: frames compared, differed (one step apart); depth buffers compared, differed; swizzled images compared, differed, near |
| --- | --- | --- | --- | --- | --- | --- |
| plain | 900 s, the play script | 455 s | 1,964 | 532, 246; all | 0 | |
| check | 1,380 s, A every 30 s, then the play script | 764 s | 1,899 | 395, 185; all | (the check's own) | 1,898, 0 (184); 1,401, 0; 1,166, 0, 0 |

Both runs ended at their time limit, with no function missing and no
stop in the game. No draw or clear was left to the software path
(round 347's plain run with the same source drew 1,116 draws and 518
clears of this level in rows, 4.25 million pixels in memory); the
check's 184 frames one step apart are its allowance (358 pixels, every
one blended). Two runs of the menus alone (no gamepad: the script's
path was wrong) drew nothing into a swizzled target, and the check run
among them compared 649 frames and 649 depth buffers, none different.

### Where a frame's time goes (round 349)

**What is measured.** `graphics_time.c` splits the drawing thread's time
into the device's parts: the push words run, the vertex stage, the draw
(the triangles made and the pixel stage's set-up), the backend's
recording, the hash of the textures' bytes, the textures' upload, the
pipelines and shaders made, the copies to and from the memory, the wait
for the host device, the software rasteriser, the clear, the present,
the check, the frame file and the pace; the game's own code is the time
in none of them. Each part's time is its own (a part entered within
another is taken out of the outer one), on the first thread that enters
one (the game's drawing thread; the notes count parts entered on other
threads, none so far). A wait for the host device is put down to the
part that asked for it. The backend counts the render passes it begins,
the framebuffer switches among them, its barriers and its copies, and
the copies of an image back to the memory by what asked for them (a
lock, the surface found within a texture, a clear of some channels, a
draw the software path took, a swizzled target's rows, a texture read
from a target's memory, an image retired for another target over its
memory, an image retired for room). The totals go into the frame
file's notes (lines starting `time:`); with `HALO2_PORT_GRAPHICS_TIMES`
naming a file, a row per presented frame: its number, its microseconds,
each part's microseconds, then the waits, draws, triangles, passes,
switches, barriers and copies. The test's step 10 checks the rows.

**The second level on the software device.** Lane 7's whole-game run
(`port/link.py --run-through`, the pad script that plays), with the two
start-up values as scratch copies (the light frame's radius and the
first-person limits: retail's values, never in the tree), on `llvmpipe`
on a 32-processor host the other lanes' builds share. A plain run of
1,800 s reached the second level at 413 s and its clock's tick 1,882 by
the end. From 420 s on: 934 frames, 1,477 ms each on average (0.68
frames a second); the wait for the host device 83% of the time (1,229
ms a frame), the hash 6.2% (92 ms), the vertex stage 5.6% (83 ms), the
recording 3.3% (49 ms), the game's own code 0.5%; a frame 13 waits, 628
draws and 30,500 triangles. The host device's 32 threads were busy 1.4
processors on average and the game's 0.2: the time is the host device's
own work, done on few processors. Of the waits over the whole run, 11,966
(931 s) were the recording's: the vertex ring of 4 MB held about 3,600
triangles of the pixel stage's 384-byte corners, so a frame's 30,500
filled it eight times, each a submit and a wait; 5,949 (356 s) the
copies back to the memory's, 2,665 (156 s) the present's, 920 (14 s)
the textures'.

**The rings and the hash.** The vertex ring is 32 MB since (the
storage buffer's range stays within the 128 MB every device allows, and
a corner's place in it, as a float, stays exact), the uniform slots
4,096, and the hash works four 64-bit lanes at once (8.2 GB/s against
1.8 to 2.1 for the one lane on this host, over 1 MB hashed again and again). Two runs side
by side (the same 1,800 s, the same host, round 348's device with the
measurement alone against these changes), the second level from 450 s
to the end: 821 frames against 970 (0.61 against 0.72 frames a second),
1,643 ms a frame against 1,390; the hash 97 ms a frame against 29; 13.1
waits a frame against 6.0, the recording's 10,101 against 537. The
wait itself hardly moved (1,379 ms a frame against 1,216): the host
device's work is the same, and the waits went to the copies back to the
memory (5,160 waits and 345 s against 6,117 and 1,231 s).

**A pass a draw.** The same runs counted 633 render passes a frame for
627 draws, among 23 framebuffer switches, 37 barriers and 9 copies:
each draw began and ended a pass of its own, and `llvmpipe` loads and
stores a pass's whole target at its start and end. Since round 349 the
pass a draw leaves open stays open for the next draw into the same
framebuffer through the same pass (`port_vk_draw_pass`), and is closed
before any command that cannot be inside one: a barrier, a copy, a
query's reset, a clear's pass, the end of the commands. The shaders
that blend themselves read the target as an input attachment in
rasterization order, which holds from draw to draw within a pass. In
the test the draw test's passes went from 555 to 23 and the pixel
test's from 652 to 101, every pixel the same. In the whole game, two
runs side by side with the flip (2,100 and 2,000 s, the same host, four
runs at once on it), the second level from 500 s to 2,000 s: 608 frames
with a pass a draw against 2,234 with the pass kept open (0.41 against
1.49 frames a second; 2,461 ms a frame against 671), the wait 2,186 ms
a frame against 393, 628 passes a frame against 27; the level's clock
reached tick 1,296 against 4,588. On the title menus, from the start
to 250 s: 2.58 frames a second against 6.10, 173 passes a frame against
9.

**Where the rest goes.** With the passes kept open the second level's
frame is the wait 59% (393 ms), the vertex stage 19% (128 ms: the
software vertex program for every vertex), the recording 10% (64 ms),
the hash 7% (47 ms), the game's own code 2% (12 ms); 5.5 waits a frame.
Most waits are now the copies back to the memory (12,473 of the run's
18,261 waits, 876 s of its 1,172 s of waiting), and most copies back are
images retired (9,466 of 10,983; 1,367 a texture read from a target's
memory, 150 a clear of some channels): an image is retired when a
target of another shape is drawn over the same or overlapping memory,
or the oldest when the table of images is full; its pixels go to the
memory first, and its going waits for the host device. Two more runs
side by side, with a table of 8 images and of 32 (900 s each), found no
image retired for room in either (3,113 and 3,265 retired for another
target over its memory) and the same speed on the second level (1.54
and 1.62 frames a second from 480 s), so the table stays 8: what costs
is the game's targets of other shapes over the same memory.

**The check.** A check run of 2,700 s (the device before the rings, the
hash and the flip) reached the second level at 1,015 s and its clock's
tick 1,036: 2,237 frames compared with the memory, 0 different (519 one
step apart in a byte in a few pixels, 1,042 pixels, every one a blended
pixel: the check's allowance); 1,915 depth buffers, 0 different; 1,505
swizzled targets' images, 0 different. On the second level it ran at
0.31 frames a second: the wait 39.5% of the time and the software
rasteriser (the check's twin) 39.5%. Two check runs side by side with
the flip (2,100 and 2,000 s, with a pass a draw and with the pass kept
open): 1,934 and 2,016 frames compared, 0 different (220 and 298 one
step apart in a few pixels, 434 and 596 pixels, every one blended);
1,417 and 1,521 depth buffers, 0 different; 1,202 and 1,284 swizzled
targets' images, 0 different; the second level at 0.18 and 0.25 frames
a second, the software rasteriser now 64% of the time with the pass
kept open.

### The window and the present without a wait (round 350)

**The window's call.** `port_target_present` (`graphics_target.c`) hands
each presented frame to the port's window (`port/window`, lane 8's:
`port_window_frame`, right after the frame file), on Swap's thread and
before the flip. The window is off unless `HALO2_PORT_WINDOW` is 1:
`port_window_wanted()` is then 0 and nothing more is done (no copy, no
read-back, no library loaded: the test checks the process's memory map).
On the headless device the window gets the back buffer's memory as it
is. The window opens at its first frame (the frame's size times
`HALO2_PORT_WINDOW_SCALE`), shows the device's two linear 32-bit colour
formats (the back buffer's), plugs the keyboard and mouse in as a
gamepad, and closing it ends the run as Ctrl+C does (`port/window/README.md`).
The window's time is in the frame file's part (`file`) of the frame
times.

**The present without a wait.** Before round 350 the backend gave a
frame's commands to the host device at its present and waited until the
device had finished them (`vkQueueWaitIdle`), so the game's next frame
was only begun once the device was idle. Now the present gives them
with a fence (`port_vk_submit`), and the next frame is recorded into the
second of two command buffers; a command buffer is waited for (its
fence) only before it is recorded into again, two presents later. Every
other wait goes through `port_vk_flush` as before, and it waits for the
present's commands too, so the rings (the corners, the uniform slots and
their descriptor sets, the textures' staging, the images' staging) are
only taken from their starts again once the device has finished
everything given, and every resource let go (an image, a texture, a
framebuffer) is let go after such a wait, as before. With the check the
present still waits (the image is compared with the memory there);
`HALO2_PORT_VULKAN_PRESENT_WAIT=1` has it wait as before round 350.

**The window's frame on the backend.** With the window on, the present's
own commands copy the back buffer's image into a buffer of host memory
(three such buffers; each copy keeps the number of the submission that
carries it, so it is known finished whichever command buffer it went
in). At a present the window gets the frame before if it has not had it
yet (that submission waited for if need be), and otherwise this
present's own frame if that one was waited for at its present (with the
check, a copy back the present needed, or a frame file's read-back); a
frame just given without a wait is never waited for. So the window is a
frame behind while presents go without a wait, at once while they wait,
every presented frame reaches it in order, and the present does not
wait for the device. A first version handed the window the newest
finished frame instead: a waited present's frame then overtook the
unwaited one before it, and in a whole-game run on the title menus the
window got 1,319 frames of 2,167 presented (the count below is the
present rule's). Where there is no image yet (nothing the backend drew)
the frame is read back as the frame file is.

**What the whole-game runs measured (llvmpipe, the only device on the
round's host; runs of 1,200 s with the same gamepad script, in three
batches; runs in one batch ran at once and compare with each other).**

| Batch | Run | Frames presented | Frames the window got | Frames a second |
| --- | --- | --- | --- | --- |
| 1 (four runs) | window off, the present waiting (`HALO2_PORT_VULKAN_PRESENT_WAIT=1`) | 2,802 | - | 2.34 (title menus 3.61, second level 1.37) |
| 1 | window off, the present without a wait | 2,851 | - | 2.38 (title menus 3.68, second level 1.44) |
| 2 (three runs) | window on, the present waiting | 1,985 | 1,982 | 1.66 |
| 2 | window on, the present without a wait, newest frame first (first version) | 2,169 | 1,319 | 1.81 (the window 1.10) |
| 2 | window off, the present without a wait | 2,942 | - | 2.45 |
| 3 (three runs) | window on, the present waiting | 1,870 | 1,868 | 1.56 |
| 3 | window on, the present without a wait, every frame in order | 2,064 | 2,061 | **1.72** (the window the same) |
| 3 | window off, the present without a wait | 3,055 | - | 2.55 (title menus 4.10, second level 1.63) |

The window runs stay on the title menus: the window plugs its keyboard
gamepad into the first port at the game's first present, before the
gamepad script starts in that same port, and the window's state then
hides the script's presses. Their frames are the title's 3D scene, so
compare window runs with each other. Side by side the present without
a wait gives 2 to 5% more frames with the window off (5% on the second
level) and 9 to 10% with it on; on llvmpipe the device's threads and the
game's share the host's processors, so a device on its own hardware
should gain more. Handing the window its frame costs about 4 ms a frame
(the frame file's part).
`HALO2_PORT_WINDOW_FRAME_FILE` writes the frame the window was handed
(the frame `HALO2_PORT_FRAME_NUMBER` names) as a picture, as the frame
file does: the test compares it with the test's own frame and the
headless device's file, byte for byte.

### Targets that share memory, the rings in parts and the frame file off the frame's path (round 351)

**What the second level's frames did.** A scratch print in the backend
(measurement only) listed every image that left the table in a run of
the second level: 2,315 in about 470 frames. The game draws on several
targets that lie over one block of memory the texture cache lends
(function_1dc40's surfaces): two 160 x 120 targets and two 128 x 128
targets, each pair drawn on in every frame, a light's 512 x 512 depth
target and a 320 x 240 target over the same block. Before round 351 an
image left the table when another target came over its memory: its
pixels were copied back to the memory (a wait for the host device), it
was destroyed (another wait), and the next target's image was made and
filled from the memory. Four times a frame, and a fifth wait came when
the corners' buffer was used up, once a frame there.

**One image per shape, and the carry buffer.** Now an image stays in
the table, one for each shape of target (the table holds 24, was 8): it
is parked while another target is over its memory and holds nothing
then, and it is taken up again and filled anew when its own target
comes back. What it drew goes on to the next target on the host device,
without a wait, through the carry buffer: a buffer of the backend's, 64
MB, that stands for the console's memory byte for byte at the same
offsets. A parked image's pixels are copied into it where the memory
has them (`port_vk_image_park`), and those bytes are noted as carried:
the buffer has them and the memory does not yet. An image filled over
carried bytes takes its bytes from the buffer, the carried ones as they
are and the rest brought from the memory first
(`port_vk_upload_carried`), so it holds what the memory would hold,
whatever the two shapes are: a 128 x 128 target's rows over a 160 x 120
target's bytes come out as the console's memory has them. Only 32-bit
colour targets whose rows lie in the memory with no bytes between them
are carried; any other image (a depth buffer, a swizzled target) is
copied back to the memory as before when another target comes over it,
and when one is filled over carried bytes those come to the memory
first.

The carried bytes come to the memory (`port_vk_carry_settle`, a wait)
before the game reads or writes them there: a lock, the surface found
within a texture, a draw or clear the software path takes, a texture
read from that memory. They are dropped when the memory is handed on or
an image over them is copied back (its pixels are newer). A target
whose first use is a clear of all of it is not filled at all. The
buffer's bytes that commands recorded and not yet finished read or
write are kept as a set of ranges, and the host's copy of memory bytes
into the buffer waits for the host device only where it would write
over such a range. With the check (`HALO2_PORT_GRAPHICS_CHECK`) nothing
is carried: its images are never ahead of the memory.
`HALO2_PORT_VULKAN_IMAGE_COPIES=0` keeps the way before round 351.

**A target read by a draw into it.** A scratch print of the textures
read from a target's memory found two reads a frame on the title menus
that the backend could not take from the target's own image: the back
buffer read on a stage by a draw into the back buffer, and, by the same
draw, the depth buffer's memory read as a 32-bit colour texture.
Together they brought an image back to the memory, with a wait, 832
times in a run of 1,200 s. For the first the host device now copies the
target's image into an image of the same format kept for it, as it is
before the draw (`port_vk_target_snapshot`, the public image-to-image
copy, declared in `vulkan_api.h`), and the draw reads that through a
view, as a target read by another target's draw is read from its own
image: the same pixels, with no wait, no hash and no upload of 1.2 MB.
The second still goes through the memory: 538 such copies were left in
the run beside it, and they are what the title menus still wait for
(the backend has no way yet to turn a depth image into colour bytes on
the host device).

**The rings in parts (behind `HALO2_PORT_VULKAN_RING_PARTS=1`).** With
the switch the corners' buffer, the uniform slots with their descriptor
sets and the textures' staging each have a part for each of the two
command buffers (each part as large as the whole ring: 32 MB of
corners, 4,096 slots, 32 MB of staging), and what a command buffer's
commands read lies in that buffer's part alone. A part
is taken from its start again when its buffer comes round, and its
descriptor sets are let go once the host device has finished what the
buffer last held (`port_vk_begin` waits for that buffer's fence, as
since round 350). So when a part is used up in the middle of a frame
(`port_vk_ring_turn`: about once a frame on the second level, whose
30,500 triangles a frame are 35 MB of corners) the commands recorded go
on to the host device without a wait and the other buffer takes the
next ones; without the switch the host device finishes everything
given first (`port_vk_flush`), as before round 351. The queries' ring is
not in parts: used up, it still waits, as the results are read then.
`HALO2_PORT_VULKAN_RING_ROOM` makes a part of the corners' buffer
smaller (the test's way of having it used up every few triangles). The
parts are off by default because the runs below measured no gain on the
round's host: the waits moved (from one a frame at the ring's end to
two a frame: the first command after a present, and the turn) and the
frames became less even. A reading of that, not proven: with two
command buffers the first command after a present waits for the first
half of the frame just given; the images' own staging buffers and the
carry buffer's busy ranges are still only free again after a wait for
everything; and the software host device shares the host's loaded
processors with the game. A host device on hardware of its own may
gain; that is not measured.

**The frame file off the frame's path.** Lane 6 measured the frame file
at 1 to 4 frames a write under Wine. Before round 351 a write was, on
the presenting thread: a read-back of the image (a wait for the host
device on Vulkan), about a hundred small writes of the notes, and the
picture row by row. Now the notes are built in memory and the picture
is put together in memory, each written with one call under a temporary
name and renamed, by a thread of the device's own (`port_frame_writer`,
one file at a time: a frame that comes while it writes is skipped, the
next one after it is taken). On Vulkan the pixels are the present's own
copy of the back buffer into host memory (the copy the window's frame
uses since round 350), picked up a present later, so no present waits
for them; the notes are that frame's. The first frame and a numbered
frame (`HALO2_PORT_FRAME_NUMBER`) are still written on the presenting
thread, complete when the present returns, as the tests and lane 7's
runs read them. `HALO2_PORT_FRAME_FILE_SECONDS` sets the interval
between two files (default 1; 0 every frame the writer is free for) and
`HALO2_PORT_FRAME_FILE_THREAD=0` writes on the presenting thread as
before. When the program ends the writer is given up to five seconds to
finish its file.

**The measured thread without a thread-local.** `graphics_time.c` kept
"this is the measured thread" in a thread-local variable, which the
port's Windows build cannot provide (lane 8's whole-game Windows image
stopped half a second in). It now keeps the measured thread's id (the
host's thread id on Windows through port/runtime's call, the thread
handle's compare elsewhere), claimed once by the first thread that
enters a part, and compares; no thread-local is left in port/graphics.

**The notes.** Two new lines of the frame file's notes count: the
images parked with their pixels carried, the images filled over carried
bytes, the times carried bytes came to the memory (a wait each), the
parked images taken up again and the targets not filled because their
first use cleared all of them; the copies of a target made for a draw
into it; and the times a ring's part was used up and the commands went
on without a wait (none without the rings' switch).

**What the whole-game runs measured (llvmpipe, the only device on the
round's host, loaded by other work: 70 to 120 runnable threads on 32
processors; runs of 1,200 s with the same gamepad script; runs in one
batch ran at once and compare with each other).** The old way is this
round's build with `HALO2_PORT_VULKAN_IMAGE_COPIES=0` and
`HALO2_PORT_FRAME_FILE_THREAD=0`: round 350's handling of the images
and of the frame file.

| Batch | Run | Frames | Frames a second | Map C: frames a second, waits a frame | Notes |
| --- | --- | --- | --- | --- | --- |
| 1 (three runs; the images kept and the frame file's thread) | the old way | 2,622 | 2.19; title menus 3.46 | 1.13, 5.2 | 4,770 images copied back to the memory; the frame file waited 801 times (57 s) |
| 1 | the new way | 2,834 | 2.36; title menus 3.64 | **1.41**, 1.0 | 1,171 copied back, none of them in the run's last 530 s, all on the second level; the frame file waited 31 times (1 s) |
| 1 | the new way with the check | 604 | - | - | 603 frames compared with the memory: 0 differed; 596 depth buffers: 0 differed |
| 2 (four runs; with the copy for a draw into its target, and the rings' parts) | the old way | 2,702 | 2.25; title menus 2.83 | 1.24, 5.1 | 832 images copied back for a texture read |
| 2 | the new way, one ring part | 2,858 | 2.38; title menus 3.16 | **1.39**, 1.0 | 538 copied back for a texture read (the depth buffer's memory), 409 copies made on the host device |
| 2 | the new way, the rings in parts | 2,768 | 2.31; title menus 3.15 | 1.27, 2.0 | a part used up 1,693 times; a tenth of the level's frames over 1.35 s (one part: 0.98 s) |
| 2 | the rings in parts with the check | 345 | - | - | 344 frames compared: 0 differed (4 by one step in a byte, in a few pixels); 344 depth buffers: 0 differed |
| 3 (four runs; the final code) | the old way | 2,495 | 2.08; title menus 3.68 | 0.97, 5.4 | 4,516 images copied back |
| 3 | the final code (one ring part) | 2,722 | 2.27; title menus 3.74 | **1.24**, 1.0 | 786 copied back; on the second level 1.03 waits a frame in all |
| 3 | the rings in parts (the switch) | 2,886 | 2.41 | 1.26, 2.0 | a part used up 1,661 times; a tenth of the level's frames over 1.36 s (one part: 1.06 s); its maps loaded 45 to 55 s later than the others' |
| 3 | the final code with the check | 672 | - | - | 671 frames compared: 0 differed (2 by one step in a byte, in a few pixels); 458 depth buffers: 0 differed |

Map C's column is the second level over the part of the run where every
run of the batch was drawing it (batch 1 from 420 s, batch 2 470 to 900
s, batch 3 from 470 s; 620 to 630 draws and 30,500 triangles a frame in
each). Side by side the images kept and carried make the second level
12 to 28% faster (1.13 to 1.41, 1.24 to 1.39, 0.97 to 1.24 frames a
second), with one wait a frame left where there were five; in batch
1's run no image came back to the memory in its last 530 s, all on the
second level. The title menus gain 2 to 12%.
The rings in parts show no gain on this host (1.27 against 1.39 in batch
2, 1.26 against 1.24 in batch 3) and make the frames less even, so they
stay behind their switch. What a frame of the second level costs now
(batch 3's final code, 0.81 s a frame on the loaded host): the wait for
the host device 0.39 s, the vertex stage on the host's processor 0.20
s, the recording 0.10 s, the hash of the textures' bytes at every draw
0.07 s.

### The vertex stage decoded, vertices reused, the depth buffer as colour and the textures compared (round 352)

**The vertex stage.** Before round 352 each vertex went through the
selected program word by word: every field of an instruction decoded
again at each vertex, each operation's three operands fetched and
swizzled whether it read them or not, and temporary 12 (the position)
copied whole at every instruction. On map C that was 0.23 s of a frame
(batch 1's old way, below), a quarter of the drawing thread's time.
Two changes, both exact:

- Each instruction is decoded once (`port_program_decode`, the first
  time a vertex reaches it after the game loads the program memory)
  into a step: each operand's kind, temporary, negation and swizzle,
  the two operations, the write masks, the output and its address, and
  which operands the operations read (the vector operation 1 and 13 A
  alone, 3 A and C, 4 all three, the others A and B; a scalar operation
  C), so a step fetches only those, and copies temporary 12 only when
  it reads or writes the position. The float operations are the words'
  interpreter's, in the same order, so every output has the same bits.
  `HALO2_PORT_VERTEX_PLAN=0` runs the words' interpreter
  (`port_program_run_words`, as before); `check` runs both at every
  vertex of a program that writes no constant and compares the outputs
  bit for bit (the notes count them and a difference is noted).
- A draw through indices runs each
  index's vertex once: a later use of the index in the same draw takes
  the outputs of its first run (`port_stream_draw`: for each 16-bit
  index the draw that ran it last, by a stamp, and where its outputs
  are). A vertex is the same whenever its index is within a draw (its
  streams' bytes, the registers, the attribute table, the program and
  its constants do not change), unless the program writes a constant,
  which the next vertex reads: such a draw runs every vertex.
  `HALO2_PORT_VERTEX_REUSE=0` runs every vertex; with the plan's check
  each reused vertex is run again and compared.

A scratch harness of the round ran 200,000 random programs (746,684
vertices) both ways: none differed. A whole-game run with the check
(batch 1) compared 40.0 million vertices both ways and ran 15.5
million reused vertices again: none differed. In a run 40% of the
vertices the draws read from the streams were reused.

**The depth buffer read as a colour texture.** On map A one draw a
frame reads the depth buffer's memory as a linear 32-bit colour texture
of the depth buffer's own size and pitch (the section on round 351).
Before, the depth image came to the memory for it, with a wait for the
host device, once a frame. Now the backend makes the words on the host
device (`port_vk_depth_colour`): the depth and stencil parts of the
image are copied into a storage buffer of the backend's, a compute
shader (SPIR-V words written in `graphics_vulkan.c`, 64 pixels a group)
puts each pixel's 24-bit depth above its stencil byte, as the console's
memory holds them, and the words are copied into a colour image that
the draw reads. For a 32-bit float depth image the shader converts as
`port_depth_of` does, in integer steps (a scratch program compared the
two for all 2^32 float words: none differed); the round's host device
has a 24-bit integer depth. Only a linear, unswizzled texture of the
depth buffer's format and pitch takes this way; any other read of the
depth buffer's memory goes through the memory as before, and the notes
count both. `HALO2_PORT_VULKAN_DEPTH_COLOUR=0` keeps the old way, as
does a host device whose queue has no compute.

**The textures' bytes compared.** Each texture's image is filled again
when its bytes have changed since its last filling, as the game writes
a texture it reads whenever it likes. Before round 352 a hash of the
bytes (in four lanes of 64 bits) was worked out at every draw. Now
each texture keeps a copy of the bytes its image was filled from, and
a draw compares the memory with it (`port_vk_texture_spans`). The
compare is exact (no two contents can pass for each other) and faster
on the host's processor (in a scratch benchmark at -O3 on the port's
32-bit build: 22 to 28 GB/s against 7 for bytes in the cache, 9 against
7 for 4 MB from memory). The copies hold as many bytes as the textures'
images were made from (counted in the notes: 140 KB in the pixel test;
batch 2 below); a texture with no room for a copy is hashed as before.
`HALO2_PORT_VULKAN_TEXTURE_COMPARE=0` keeps the hash for every texture.

**The frame notes alone.** `HALO2_PORT_FRAME_NOTES=1` writes the frame
file's notes without the picture (the frame file section above): no
read back, no thread, and the notes written whole under a temporary
name and renamed, as the files with pictures.

**For the pixel stage's shaders.** The descriptor set's uniform buffer
and corners' buffer are given to the vertex shader too, so it can read a
triangle's corners and work out what is the same for the whole
triangle once a vertex; the shader key has `wide_integers`, set when
the host device has 64-bit integers in shaders (turned on at the
device's creation; `HALO2_PORT_VULKAN_WIDE_INTEGERS=0` leaves them
off); and `graphics.h` declares the compiled pixel program's calls of
`graphics_pixel.c` and `PORT_RASTER_THREADS`.

**What the whole-game runs measured (llvmpipe, the round's only device,
on a host loaded by other work; runs of 1,200 s with the same gamepad
script, three in a batch at once).**
Map A is the run's first 200 s (batch 1: 225 s); map C from 480 s on
(batch 1: 455 s, batch 3: 445 s), when every run of the batch that left
map A had
loaded it, with 610 to 660 draws and 30,500 triangles a frame in each.
"Round 351's way" is this round's build with `HALO2_PORT_VERTEX_PLAN=0`,
`HALO2_PORT_VERTEX_REUSE=0`, `HALO2_PORT_VULKAN_DEPTH_COLOUR=0` and
`HALO2_PORT_VULKAN_TEXTURE_COMPARE=0`.

| Batch | Run | Frames | Map A: frames a second | Map C: frames a second | Map C: the vertex stage; the textures' hash or compare (ms a frame) | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 (the vertex stage alone) | the vertex stage as before | 2,580 | 3.00 | 1.12 | 228; 83 | 48.9 million vertices run |
| 1 | the new vertex stage | 2,699 | 3.18 | **1.27** | 124; 79 | 36.3 million vertices run and 23.2 million reused |
| 1 | the vertex plan's check | 2,449 | 2.88 | 0.94 | 403; 82 | 40.0 million vertices run both ways and 15.5 million reused ones run again: none differed |
| 2 (the final code) | round 351's way (the four switches) | 2,584 | 3.40 | 1.07 | 234; 83 | 692 images copied to the memory, 547 of them for a texture read |
| 2 | the final code | 2,674 | **3.87** | **1.15** | 145; 55 | 236 copied, 80 for a texture read; 894 depth buffers made colour bytes on the host device, none left to the memory; 2.24 million compares, 274 found the bytes changed; 9.9 MB of copies |
| 2 | the final code with the check | 327 | 0.88 (on map A throughout) | - | - | 326 frames and 326 depth buffers compared with the memory: none differed (11 frames by one step in a byte, in a few pixels, as before) |
| 3 (the final code again, and the hash alone) | round 351's way | 3,123 | 2.68 | 1.85 | 128; 43 | 604 copied, 431 of them for a texture read |
| 3 | the final code | 3,214 | **2.82** | **1.94** | 78; 29 | 305 copied, 109 for a texture read; 608 depth buffers made colour bytes, none left to the memory |
| 3 | the final code with the textures' hash | 3,208 | 2.84 | 1.93 | 75; 47 | the compare alone: 47 ms against 29 a frame on map C, the frame rate within the batch's spread |

Side by side the vertex stage costs map C 46%, 38% and 39% less time a
frame (the three batches), the textures' compare 38% less than their
hash (batch 3, the same build otherwise), and the game's threads use a
quarter less processor time a frame there (0.22 s against 0.16 s,
batches 2 and 3); map C runs 13%, 7% and 5% faster (batch 1 with the
vertex stage alone) and map A 6%, 14% and 5%. Two numbers bound what
the drawing thread can still gain: on map C llvmpipe's 32 threads use
about 1.7 processor-seconds a frame, the same in every run, ten times
the game's threads; and the pixel stage's shaders write the depth
themselves in every draw with the depth buffer, so the host device runs
the whole shader for every covered pixel before its depth test. The
host was loaded throughout (a load of 50 to 155 on 32 processors; batch
3 the lightest, so its runs made more frames).

### Clears of some channels, shadow maps and parked depth images on the host device, the copies back by kind and the menus' frames (round 353)

**Where the copies back came from.** Round 352's final runs still copied
236 and 305 images to the memory (its batches 2 and 3), a wait each: 112
and 138 for clears of some channels, 80 and 109 for texture reads of a
target's memory, 44 and 58 images retired for another target over their
memory. A new line of the frame file's
notes lists the copies back for a texture read of a target's memory, a
clear of some channels and an image parked or retired for another
target over its memory, by kind (the first eight kinds: the target's
shape and, for a read, the texture's offset, format, shape, levels and
layout; for a parked image the other target's shape). In batch 1 below
(the old way) they all came on the title menus and the first level's
start, none on the second level: of 273 in the run, 122 were clears of
the alpha byte alone (`ff000000`) of the 640 x 480 back buffer, 104
reads of a depth target as a shadow map (98 of 512 x 512 and 6 of
128 x 128, format 0x2e, in rows with the target's own pitch, one level)
and 47 images parked or retired for another target over their memory.

**Clears of some channels.** The host device's clear writes all four
channels of a pixel, so a clear of some of them (the game clears the
back buffer's alpha alone) brought the image's pixels to the memory,
was done there and sent them back. Now it is drawn on the image
(`port_vulkan_clear_some`): two triangles over the clear's rectangle
with its colour, through the drawing pipeline of the clear's colour
write mask with no blend, the scissor the rectangle, so it writes those
bytes of the pixels the software clear writes and no others (each
colour byte goes as the byte over 255, which comes back as that byte).
No visibility test counts it. With the check the memory is cleared too,
and its kept copy gets the same rectangle from the software rasteriser.
`HALO2_PORT_VULKAN_CLEAR_SOME=0` keeps the way through the memory.

**Shadow maps.** A light pass draws into a depth target (format 0x2e)
and its later draws read that target as a depth texture through the
shadow compare; the texel reader wants the raw depths (the software
path's read of a depth texture gives the word's top 24 bits, the depth,
as a float in all four parts: `PORT_SHADOW_RAW`), and before, the depth
image came to the memory first, a copy back and a wait for each map a
light pass drew. Now round 352's compute shader makes them from the
depth image on the host device (2 in push constant 1: the depth as a
float of its integer, in place of the colour bytes), into a 32-bit
float image whose view reads its one part in all four, read by the shadow compare
as before (`port_vk_target_texture`). It is taken for a read of the
depth target's own memory, size and pitch, in rows, unswizzled, one
level; any other read of a depth target goes through the memory, as
before, and is counted. `HALO2_PORT_VULKAN_SHADOW_RAW=0` keeps the way
through the memory.

**Made once while the image is unchanged.** Every draw of a light pass
reads the same map, so the raw depths (and, since this round, round
352's depth buffer words too) are kept and given to a later read while the
depth image has not changed: each image of the backend has a change
stamp, taken anew from a counter when the image is made and whenever it
goes into a layout it can be written in (all but the copy source and
the shaders' read layouts), and a read whose image has the stamp the
depths were made at takes them as they are. A new line of the notes
counts the raw depths made, the reads left to the memory, and the reads
of raw depths and of depth buffer words made at an earlier draw.

**A depth image under another target.** With the reads made on the host
device a shadow map was still copied back once a frame: the title menus
put a 160 x 120 colour target over the first light pass's 512 x 512
shadow map, and round 351's carry buffer took colour images alone, so
the depth image came to the memory with a wait when the colour target
came over it (batch 2 below: 68 such copies in the old way, where the
read had brought it to the memory already, 141 in the new). Now a
parked depth image's words are made on the host device by the compute
shader, as a copy back gives them, and copied into the carry buffer
where the memory has them (`port_vk_depth_carry`), all recorded with no
wait: a target filled over them takes them from the buffer, and the
game's access to the memory gets them as it gets a colour image's
carried bytes. Not with the check (whose memory keeps its own copy).
`HALO2_PORT_VULKAN_DEPTH_CARRY=0` keeps the copy back; a new notes line
counts the depth images carried.

**The frame file at every frame.** With no interval on Vulkan the
writer's thread writes about every other frame (one run on the title
menus: frames 140 to 650, the even ones alone): a frame's pixels are
picked up a present later, and a frame given while the writer writes
is skipped. `HALO2_PORT_FRAME_FILE_THREAD=0` with
`HALO2_PORT_FRAME_FILE_SECONDS=0` writes every frame, on the presenting
thread.

**The menus' frames (lane 13's and lane 6's reports).** Lane 13 found every
odd frame from 139 on without the title menus' 3D backdrop, and lane 6
the menus' kept frames alternating between about 307,000 and about
38,000 lit pixels. A run of 330 s on the title menus with no gamepad
script wrote every frame (on the presenting thread, the paragraph
above) and counted each one's lit pixels: frames 139 to 639, 501 in a
row (251 odd, 250 even), every one with at least 306,925 of its 307,200
pixels lit (the median 307,200), no frame under 100,000, the mean of
their bytes the same on odd and even frames (32.1 and 32.2), and 638
flips by frame 639. Since round 349 the present exchanges the back and
front buffers (`port_flip`: their data and memory), so the frame the
game draws next is never the one shown; the alternation is not seen on
this round's device.

**The second level's first-person view (lane 6's report).** A kept frame
of a few flat colour fields is the view through a telescope that round
347 found (the section on the first-person view above): the game source
still gives `g_55e484` and `g_55e488` no starting values
(src/unknown_23bc90.cpp), so the view is 0.92 degrees across. With the
scratch values of round 347 (stand-ins, never in the tree) this round's
runs show the level's room whole, at the menus' 64.1 degrees. The game
source's data, not the device's.

**The second level's one wait a frame.** The wait left on map C (one a
frame) is the corners' buffer of 32 MB filling up in the middle of the
frame: about 30,500 triangles a frame at 96 floats a corner (the pixel
stage's corner layout, `graphics_shader.c`). Round 351's rings in parts
hand the full part on without a wait, but measured no gain on this
host: the time goes in `llvmpipe`'s own threads (about 1.7
processor-seconds a frame on map C), not in the wait itself. Making the
corners smaller is the pixel stage's layout and is left to its lane.

**What the whole-game runs measured (llvmpipe, on a host loaded by
other work: a load of 85 to 160 on 32 processors; runs of 1,200 s with
round 347's gamepad script, the runs of a batch at once and compared
with each other; the scratch roots of round 352).** Map A is the run's
first 205 s; map B from 220 to 400 s (each run left map A at 212 to 218
s; from about 400 s on the next loading screen presents several hundred
quick frames, and how many of them fall within a window decides its
frame rate, so they are left out); map C from 440 s on. The copies back
are this round's three kinds: clears of some channels, reads of a
shadow map, and images parked or retired for another target over their
memory, each with a wait (the waits' seconds are the drawing thread's).
"The old way" is the batch's own build with the switches of the changes
it measures at 0.

| Batch | Run | Frames | Frames a second: map A, B, C | Copies back: clears, shadow-map reads, parked or retired | Their waits | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 (the clears alone) | round 352's way, the notes' new lines | 2,823 | 3.40, 1.01, 1.39 | 273: 122, 104, 47 | 23.2 s | all on map A and the start of map B |
| 1 | the clears on the host device | 2,869 | 3.40, 1.01, 1.46 | 155: 0, 105, 50 | 14.2 s | 123 clears drawn on the host device |
| 2 (the clears and the shadow maps' reads) | the old way | 3,022 | 3.36, 1.30, 1.65 | 362: 161, 132, 69 | 24.5 s | |
| 2 | the new way | 2,956 | 3.37, 1.30, 1.57 | 147: 0, 0, 147 | 13.4 s | 157 clears drawn; 129 shadow maps' raw depths made, 2,799 reads took them as made at an earlier draw, none left to the memory |
| 2 | the new way with the check | 520 | 0.43 (map A throughout) | 0 | - | 519 frames and 519 depth buffers compared with the memory: none differed (22 frames by one step in a byte, in a few pixels, as before); the run never reached the light passes |
| 3 (the final code) | the old way (all three switches) | 3,037 | 3.21, 1.45, 1.69 | 398: 179, 146, 73 | 24.5 s | |
| 3 | the final code without the depth images carried | 3,081 | 3.23, 1.46, 1.75 | 165: 0, 0, 165 | 14.1 s | 181 clears drawn; 138 raw depths made |
| 3 | the final code | 3,010 | 3.23, 1.39, 1.66 | **0** | **none** | 171 clears drawn; 136 raw depths made, 2,945 reads took them; 159 depth images carried, 160 targets filled over carried bytes on the host device, carried bytes brought to the memory 0 times |

The final code makes no copy back in a run (398 in the old way, a
wait each, 24.5 s), and nothing it carried came to the memory. The
frame rates did not change beyond each batch's spread: on this host
the drawing thread waits as long in all (671 s in the final code's
run, 675 s in the old way's), only for other things, because
`llvmpipe`'s own work on each frame bounds it, and a copy back's wait
overlapped it. The waits saved are what a host device with spare
time would gain; the check run, too slow to get past map A's menus
before the gamepad script's presses go by, cannot reach the light
passes, so the three new ways are checked by the test (its check
modes, and steps 22 to 24 word for word).

### The corners' buffer in triangles, the waits for the software path's queued draws, the floor without the library call and the menus' frames (round 354)

**The corners' buffer.** Every triangle of a pixel stage draw reaches
the host device through the corners' buffer (`graphics_vulkan.c`).
Until round 354 each of its three corners was 96 floats, 24 vertex
inputs. Of them, 32 floats were the corner's own: its place, its two
colours, its four texture coordinates and its fog factor, and its place
as the software path takes it. The other 64 were the triangle's
numbers, the same at all three corners: its levels of detail, its depth
plane or plane of 1/w with its first float and its flag, its planes of
each coordinate over w on the four stages, and the window z's plane.
On map C a frame draws about 30,500 such triangles: 35 MB of corners a
frame, more than a part of the ring (32 MB). So the part filled up in
the middle of every frame, and that was round 353's one wait a frame
there.

Now a triangle is 160 floats (640 bytes): its three corners of 32
floats, then its record of 64, once (`graphics.h`,
`PORT_PIXEL_TRIANGLE_FLOATS` and the `PORT_PIXEL_CORNER_*` and
`PORT_PIXEL_RECORD_*` places). A frame on map C needs about 19.5 MB.

- **The vertex shader** takes no vertex inputs. It reads its corner and
  its triangle's record from the corners' buffer, the storage buffer the
  fragment shaders read, which round 352 gave the vertex shader too. It
  finds them by the vertex's own number (the built-in vertex index): the
  draw's first vertex is three times the first triangle's number from
  the part's start, so the triangle is the vertex's number over three
  and the corner what is left.
- It passes on the same 23 vectors as before, in the same places, so a
  fragment shader reads what it read before.
- A draw's triangles start on a whole triangle's step from the part's
  start. The first geometry's corners of 8 floats may lie before them,
  so at most 636 bytes are left out each time.
- The pipelines of the pixel stage have no vertex buffer, and the
  device no longer needs 24 vertex inputs (the specification promises
  16).

**The triangle's numbers worked out once, on the host.** A fragment
shader weighs a pixel's parts itself (since round 342). For a triangle
weighed through 1/w it worked out at every pixel:

- the triangle's area from its corners' places in steps (two wide
  products and the wide number's conversion to a float);
- one over the area;
- one over each corner's w (with the area, four divisions a pixel).

The software path works these out once a triangle (`port_raster_band`'s
`over_area` and `over_w`). Now `graphics_vulkan.c` does too, in the
software path's steps (`1.0f / (float)` of the area's size, and
`1.0f / w`). It writes one over the area, with the area's sign, into the
record (passed on flat), and one over w into each corner; the shader
reads them.

Why the bits are the same:
- before, the shader turned each edge for a triangle turned the other
  way, then multiplied by one over the size;
- now it multiplies the edge by one over the size, already turned;
- a float's sign turns exactly, so every share has the bits it had.

The test's frames are byte for byte the same as before (every frame
file, every drawn frame's checksum, every depth word).

**What the test shows.** Every line is the same as at the round's
start, except where the corners' size shows. In the run with a ring's
part of 8,192 bytes, a part held 7 triangles before and holds 12 now.
So the parts were used up 31 times in `draw_test.cpp` (55 before),
once in `pixel_test.cpp` (3 before), and 32 times in all (58 before),
with the same frames.

**In the whole game.** Two pairs of runs of 1,200 s, each pair side by
side, on llvmpipe on a host loaded by other work (a load of 77 to 165 on
32 processors), with lane 7's link and the scratch start-up values of
earlier rounds (measurement only, never in the tree). One run of each
pair had round 353's corners, the other this round's. Map C's window is
from 455 s on.

| Pair | Corners | Frames | Map C: frames a second | Map C: the drawing thread's wait a frame | Waits the record part asked for (the whole run) |
| --- | --- | --- | --- | --- | --- |
| 1 | round 353's | 2,989 | 1.38 | 387 ms | 2,139 (542 s) |
| 1 | round 354's | 3,007 | 1.58 | 322 ms | 1,196 (468 s) |
| 2 | round 353's | 2,765 | 1.35 | 397 ms | 1,516 (526 s) |
| 2 | round 354's | 2,804 | 1.42 | 350 ms | 875 (460 s) |

- The record part's waits fell by 943 and 641, about one for each of
  map C's frames (about 1,000 in each run): the part of the ring no
  longer fills up in the middle of the frame.
- Map C's frame is 5% to 14% faster. The drawing thread still waits
  about once a frame, now mostly for a command buffer at the present
  (1,431 such waits became 1,931 in pair 1, 1,485 became 1,959 in pair
  2): llvmpipe's own work bounds the frame.

**A whole-game check run that reaches the light passes (round 353's
Next).** This round's code with the check, 2,400 s, with round 347's
gamepad script for the check (a press every 30 s, so the slower frames
still get through the menus):
- map B from frame 738 (358 s), map C from frame 1,722 (648 s), 290
  frames there;
- all 2,010 frames compared with the memory: 0 differed (302 by one step
  in a few pixels, as before);
- 1,519 depth buffers compared: 0 differed;
- the light passes ran under the check: 1,756 draws read a depth texture
  through the shadow compare (8.4 million pixels), from 40 raw depths
  made on the host device and 947 reads of them reused; 59 clears of
  some channels were drawn on the host device. The depth carry is off
  under the check, as before.

**The floor without the library call (lane 2's request 3 of its round
240).** On the 32-bit host floorf is a call into the C library. The
vertex stage (`graphics_program.c`) called it at four places in each of
its two runners (the words' interpreter and the decoded steps): the
indexed constant's address, twice in the exp step and once in the log
step. Lane 2 measured 12.6% of the main thread there on Vulkan.
- `graphics.h` now has `port_floorf`: lane 2's `port_floor` from
  `graphics_pixel.c`, word for word, as a static inline for every file.
  The runners call it at those places.
- It gives floorf's results. A scratch program compared the two over all
  2^32 float bit patterns, built by gcc and by clang with the device's
  flags:
  - the same bits for every pattern but the 8,388,606 signalling
    not-a-numbers, which floorf may quiet and `port_floorf` hands back
    as they are;
  - the same whole number after the conversion to long for every
    pattern.
  Every use in the runners converts the result or computes with it, so
  the vertex stage's results keep their bits.
- The name is `port_floorf`, not `port_floor`, so that
  `graphics_pixel.c` (lane 2's), which still defines its own
  `port_floor`, builds as before. Lane 2 can drop its copy and call this
  one.
- The test's frames, checksums and depth words are the same as before.
- In the whole game: a third pair of runs of 1,200 s side by side,
  both with this round's corners, one with floorf and one with
  `port_floorf`. The vertex stage's time on map C fell from 137.7 to
  96.2 ms a frame (30% less; 74.0 to 55.8 ms over the whole run), and map
  C went from 1.41 to 1.51 frames a second. The drawing thread waits the
  rest of that time for llvmpipe (347 and 370 ms a frame).

**The software path's draws behind the device's thread (lane 2's
request of its round 239).** Lane 2 would let `port_raster` queue a
draw and return, with the drawing threads drawing it while the game
goes on. `port_raster_finish` would wait until every queued draw is
drawn. The device now calls it, through `port_raster_wait`
(`graphics.h`), before anything reads or writes memory that a queued
draw may still write, or reads what such a draw counts:

- `graphics_target.c`:
  - a software clear;
  - the swizzled target's copy in rows, when it is taken and when it
    goes back;
  - the top of every present;
  - the frame file.
- `graphics_resources.c`:
  - the locks of a texture, a cube map's face, a surface (all through
    `port_lock`), a volume and a palette;
  - a resource's busy test and its two waits.
- `graphics_push.c`: the device's busy test, and a callback before it
  runs.
- `graphics_visibility.c`: a draw's count, while a visibility test
  counts.
- `graphics_vulkan.c`: every read and write of the memory by the
  backend:
  - an image filled from the memory, whole or by its changes;
  - an image read back into it;
  - its rows written there;
  - the carried bytes settled there;
  - a texture's bytes read or compared at a draw.

Until `graphics_raster.c` defined `port_raster_finish` (lane 2's round
242), a weak definition in `graphics_target.c` stood in for it: it
waited for nothing, because every draw was still drawn before
`port_raster` returned (taken out in round 365). The link took lane 2's
strong definition in its place once it existed, on Linux and on Windows (checked with test objects: ld, and
lld-link, which took the strong definition when both were there and the
weak one's default when it was alone). The link lists no new name:
`port/link.py` reports 0 platform names to implement, as before.

The notes count the waits, and those at the top of a present ("waits
for the software path's queued draws"). The test checks, in every frame
test on the headless device, on Vulkan and with the check, that there
is one at the top of each present up to the frame file's frame and more
in all (step 25). How a queued draw's count reaches `port_target_drawn`
at its finish is lane 2's to give, with the queue.

**Lane 2's queue and its switch (its round 242; on by default since
its round 247).** Lane 2's `graphics_raster.c` defines
`port_raster_finish` with a draw queue. Since lane 2's round 247 the
queue is on unless `HALO2_PORT_RASTER_QUEUE` is `0` (from its round 242
to its round 246 it was off unless the switch asked): `0`, every draw
drawn before `port_raster` returns, as before; unset or `1`, a draw
copied into the queue and drawn behind the device's thread, in the
order the draws came, while the game goes on, every queued draw drawn
at each `port_raster_finish` (so at every wait listed above; a draw is
still drawn at once before the device's first wait, while a visibility
test counts, while the backend's check keeps its map of close calls and
when lane 2's census times the draws); `notes`,
on, with a line of counts on the standard error every 4,096 waits;
`check`, on, with each queued draw's texture and palette bytes hashed
when it is queued and again when it is drawn, a difference (memory
written while the draw waited, with no wait before) counted and told on
the standard error. Every pixel is the same either way. With the waits
of round 357 (the test hooks and `pixel_test.cpp`'s texture) every test
passes with the queue on and with its check (the section on round 357).

**Lane 2's band pipeline and its switch (its round 248).** Since lane
2's round 248 the queued draws are drawn band by band: the queue's
thread hands each draw to the bands and goes on to the next, where round
247's queue thread drew one draw at a time. The bands are fixed blocks
of rows (four for each drawing thread), a row in the same band for every
draw; each band keeps the draws with rows in it in the order they came,
and whichever drawing thread is free takes a band with draws waiting, so
every pixel sees the same draws in the same order as before. Before the
bands get a draw it waits for the earlier draws whose memory it meets
(it reads what one of them writes, writes what one reads, or writes
what one writes laid out another way). `HALO2_PORT_RASTER_PIPE`: unset
or `1`, on; `0`, round 247's queue thread; `check`, on, with each
draw's stages' bytes (every level and the palette) hashed when the bands
get it and again when it is done, a difference counted, and the waits
for an earlier draw counted by the kind of memory met (on the standard
error with the queue's notes). `HALO2_PORT_RASTER_PIPE_TAKE` (the draws
a thread draws from a band before it looks at the next; unset or `0`,
every draw waiting there) and `HALO2_PORT_RASTER_PIPE_SPIN` (the pauses
a thread with nothing to draw looks again before it sleeps; `0` for
none) are measurements. Lane 2's round 250 (on main since port pull
request 23) adds `HALO2_PORT_RASTER_AHEAD` (unset or `1`, a queued
draw set up by whichever thread has no band to draw; `0`, by the
queue's thread alone) and `HALO2_PORT_RASTER_CLEAR` (unset or `1`, the
device's clear, the present's copy for the window and the wait for one
memory taken in the queue's order through the calls of round 364; `0`,
none of them queued: the device waits and works on the memory itself).
Lane 2's round 251 (on main since port pull request 24) adds
`HALO2_PORT_RASTER_FOLLOW` (unset or `1`, the queued draws' threads past
the first 16 put to work or parked as the host's free processors allow;
`0`, round 250's threads, all at work; `shake`, a test: the count changed
at every hand-over through a fixed cycle) and `HALO2_PORT_RASTER_FLIGHT`
(the queued draws in flight at once, 8 to 128; unset, 64 as before; a
measurement). Which threads draw and how many draws are in flight change
no pixel. Lane 2's round 252 (on main since port pull request 24) adds
`HALO2_PORT_RASTER_CULL` (unset or `1`, a triangle the cull would drop,
which no cut before the cull can touch, is left out as a draw's
triangles are put together; `0`, the cull alone drops it; `check`, both,
compared: no pixel changes) and `HALO2_PORT_RASTER_STREAM` (unset or
`1`, a queued draw's triangles copied into the queue with streaming
stores; `0`, a plain copy). Lane 2's round 253 (on main when round 369
looked) adds four, each on unless `0`, none changing a pixel: `HALO2_PORT_RASTER_ROWS` (two draws that write the same
memory in rows from the same start at the same pitch go on without
waiting for each other; `0`, only where all of what is written is the
same), `HALO2_PORT_RASTER_TESTED` (a depth buffer a draw only tests
counts as read; `0`, as written), `HALO2_PORT_PIXEL_BYTES` (texels of
four bytes converted four parts at once; `0`, one at a time) and
`HALO2_PORT_PIXEL_DECODE` (a compressed level decoded a block at a time
for the backend; `0`, a texel at a time). Lane 2's round 254 (on main
when round 369 looked) adds four more, none changing a pixel:
`HALO2_PORT_RASTER_PASSES` (unset or `1`, a full-screen pass that reads
the target the draw before it wrote goes to the bands at once, each band
waiting for the rows it reads; `0`, it waits for the whole draw; since
lane 2's round 255 also `w`, or a number above 16, which is then also the
most triangles such a draw may have: the same for a draw whose triangles
are weighed through 1/w, the rows it reads worked out from its corners'
own; a measurement, off by default, as it spared waits and brought no
frames),
`HALO2_PORT_RASTER_VISIBILITY` (unset or `1`, a visibility test's draw
is queued and its count given later, once the device asks for that,
which it does since round 369; `0`, drawn at once; `check`, also drawn
at once and the two counts compared), `HALO2_PORT_RASTER_KEEP` (unset or
`1`, only the parts of a pixel state its draw reads are copied into the
queue; `0`, all of it; `check`, the parts left out filled with a
pattern) and `HALO2_PORT_PIXEL_LEVELS` (unset or `1`, a texture's levels
worked out once for each format word; `0`, for every stage of every
draw; `check`, both, compared). Since lane 2's round 254
`HALO2_PORT_RASTER_CLEAR=0` also keeps a swizzled target's two copies
out of the queue (the device's own switch for those alone is
`HALO2_PORT_SWIZZLED_QUEUE`, round 369). Lane 2's round 256 adds two
(they do something once its commit is in the tree; it was not on main when
round 372 looked). `HALO2_PORT_PIXEL_WIDE`: unset or `1`, a span's pixels
go eight side by side where the processor has AVX2 and FMA, else four;
`4`, four on any processor; `0`, the steps before; `check` and `check4`,
both ways, compared (no pixel changes).
`HALO2_PORT_RASTER_DELAY`, for tests: every band of a queued draw waits
this many microseconds before it is drawn, so a wait the device leaves
out shows (step 47).

**Lane 2's compiled combiners and their switch (its round 243).** Lane
2's `graphics_pixel.c` of its round 243 runs the software pixel stage's
combiners as machine code made once a draw, when `HALO2_PORT_PIXEL_CODE`
allows: unset or `1` on; `0` off, the combiners interpreted as before;
`check`, both ways for every span, the bits compared, a difference
counted and told on the standard error (a line every 500 draws, at a
difference and at the end). Every pixel is the same either way. Like the
queue's, the switch is lane 2's, on its branch until its round 243 is
on main; the software path is the one that reads it (the Vulkan
backend's shaders do not).

**Lane 2's span levels of detail and their switch (its round 244).**
Lane 2's `graphics_pixel.c` of its round 244 works out a span's levels
of detail for its four pixels at once, where a triangle's stages need a
level at each pixel (weighed through 1/w) and the draw's pixels go a
span at a time, when `HALO2_PORT_PIXEL_SPAN_LODS` allows: unset or `1`
on; `0`, each pixel's levels worked out as it comes, as before. A span
in which a level's input is not a number is redone pixel by pixel the
old way, so every pixel is the same either way. With the pixel plan's
check (`HALO2_PORT_PIXEL_PLAN=check`) the standard error's check lines
also give the spans worked out at once and those of them redone pixel
by pixel (with the check's other counts, every 500 draws, at a
difference and at the end). The switch is lane 2's, on its branch until
its round 244 is on main; the software path reads it (the Vulkan
backend's shaders work out each pixel's level themselves).

**Lane 2's triangle setup and wrapped edges, and their switches (its
round 245).** Lane 2's `graphics_raster.c` and `graphics_pixel.c` of its
round 245 have two more switches (read from its branch's code):
- `HALO2_PORT_RASTER_SETUP`: unset or `1`, the triangle setup's new
  forms (a triangle's steps, texture planes and level-of-detail planes
  worked four numbers at once, and its levels taking the base 2
  logarithm only for the stages whose rule reads it); `0`, the forms
  before; `check`, both worked at every triangle and compared bit for
  bit, the old forms' numbers kept, with the counts on the standard
  error (the setup's every 2^20 triangles, at a difference and at the
  end, and the levels' beside them). A triangle where any of the four
  numbers is not a number is worked again one number at a time, so every
  pixel is the same either way;
- `HALO2_PORT_PIXEL_WRAP`: unset or `1`, a bilinear read with the wrap
  address mode on a texture whose width or height is a power of two
  has its place folded into the texture first, so reads at a tiled
  texture's edge go through the block reads (`port_plan_bilinear_of`),
  where they went through the texel reader a texel at a time; `0`,
  through the texel reader, as before. The fold is the wrap's own
  address, so every pixel is the same either way.

Both are lane 2's, on its branch until its round 245 is on main. The
Vulkan backend's triangles go through the same setup (their planes and
levels of detail, worked on the main thread), so the setup's switch
reaches it too; its shaders read neither.

**The plan's calls (lane 2's request 4 of its round 240).** `graphics.h`
declares the last four of the plan's thirteen calls beside the others:
the three span calls (`port_pixel_plan_spans`,
`port_pixel_plan_span_pixel`, `port_pixel_plan_span_shade`, from lane
2's round 238) and `port_pixel_plan_lods_triangle` (its round 240), with
the parameters of lane 2's definitions. So `graphics_raster.c` needs no
declarations of its own. The definitions are on lane 2's branch, not yet
on main. Lane 2's files of its round 240, and those it is working on
now, build against the new `graphics.h` with no warning.

**The menus' frames (round 353's request to lanes 13 and 6).** Lane 13
answered in its round 242: rebuilt from main, none of its 2,755 kept
menu frames (1,471 even, 1,284 odd) lacks the 3D backdrop. This round's
own runs agree, on this round's code and on main's port code alike:
- this round's code, the title menus for 330 s with every frame file
  watched: 262 frames from frame 139 on, all lit but 139 and 141 (the
  backdrop still loading);
- main's port code, the same run: 251 frames, all lit but 139;
- `port/play`'s own harness (`run.py`, the title script, a frame kept
  every 3 s) on this round's code: 110 frames kept, 53 odd and 57 even,
  every one from frame 139 on with 306,463 or more of its 307,200 pixels
  lit.

Lane 6's report of its round 332 has nothing for this lane.

### The early depth test and lane 2's shader changes (round 355)

**Lane 2's four shader changes (its round 240).** Lane 2 measured four
changes to the pixel shaders on its bench and sent them as a held diff
against round 353's `graphics_shader.c`. They are in, after round 354's
changes:

- **a wide edge to a float in six steps** (`port_wide_float`), where
  round 343's took about forty: an edge below 2 to the 46 either way is
  A times 2 to the 22 plus B (A the number shifted down by 22 bits with
  its sign, B the low word's 22 low bits), both exact as floats, so their
  one addition rounds the exact number once, to the nearest, ties to
  even: the same float as before;
- **the texel bytes' conversion behind a branch** on the draw's flag for
  an image of bytes (a render target's own), for a flat texture's four
  texels at once: every other texture skips the four divisions, which
  were worked out before and not chosen;
- **the corners' buffer read four floats at a time**, each vector once
  in a block (about a third as many reads; a corner of 32 floats starts
  on a vector, since round 354 every triangle does);
- **short paths for wrap and clamp**: both address modes wrapping on
  sizes that are powers of two take the low bits, both clamping take
  the clamp's steps, each behind a branch on the draw's uniforms; every
  other read goes the way it went.

One place differed from lane 2's base: one over w is read from the
corner (round 354), so it is a read of the corner's vector, not a
division. The comment on the corners' layout now says round 354's
triangles, and `port_wide_negative`, which the new conversion no longer
uses, is gone (its unused warning failed the test's build).

**The early depth test (lane 2's request 1 of its round 240).** A
shader that works out its own depth (on w, or since round 346 on z from
the plane) wrote it as its last step, so the host device tested the
depth after the whole shader: a pixel behind what was drawn before it
was weighed, read its textures and ran the combiners, and then was
thrown away. Now:

- the depth word is the shader's first step (`port_depth_whole_ids`:
  the same steps on the same inputs, moved; with the depth on w the
  pixels beyond the depth clip planes are left out there);
- with the shape's `depth_read` (`graphics.h`), the shader reads the
  depth buffer's stored word at its pixel: the depth image's depth part
  as an input attachment (binding 7), read in the order the pixels are
  drawn, so it holds what the draw's earlier pixels there left
  (`port_depth_test_ids`);
- it leaves out a pixel that is sure to fail the draw's compare, before
  the weighing and the texture reads;
- the host device's own depth test after the shader is as it was.

Why no pixel changes:
- the stored word comes back as a fraction of the largest word. Times
  the largest and rounded to even it is the word itself where the host
  divides once, and within one step where it multiplies by the float
  nearest one over the largest word, as llvmpipe does (a scratch
  program checked all 16,777,216 words: 5,242,879 come back one step
  off, none more);
- so the shader leaves a pixel out only when it fails the compare
  against every word within `PORT_DEPTH_READ_MARGIN` (2) steps of what
  it read. The host device's test, on the exact words, then fails it
  too, and the same pixels are drawn, with the same depths, stencils
  and visibility counts. A pixel within two steps goes on to the host
  device's test as before;
- only where a pixel that fails the depth test changes nothing else
  (`port_vk_depth_read_of`): the stencil test off, or keep both when it
  fails and when the depth test fails (a pixel the shader leaves out
  touches no stencil); in the pass with the colour image (the depth
  buffer's pass alone has no input attachment); and under less, equal,
  less or equal, greater, or greater or equal (never, not equal and
  always have no early test).

The device's side (`graphics_vulkan.c`): the depth attachment's read in
order is asked at the device's creation (and the device opened without
it where the host refuses); the depth image can be an input attachment,
with a view of its depth part alone; the pixel set layout has binding 7
(the pool twice the input attachments); the pass with the colour image
and the depth buffer's has the depth image in the general layout and as
its second input attachment, with the subpass's depth order flag; and
the pipelines of a shape with the early test the depth state's order
flag. `HALO2_PORT_VULKAN_DEPTH_READ=0` leaves all of it out, as before
round 355.

**What the test shows (step 26).** Every line is the same as at the
round's start, but the new ones: `pixel_test.cpp` has 2 shapes with the
early test on Vulkan and with the check (frame 6's draws on w, less or
equal and equal), none with the switch at 0, and the run without it has
the same frame file, checksums and depth words as every other run.

**What the game shows.** Two batches, each of three runs of 1,200 s at
once on llvmpipe (round 354's code, this round's with
`HALO2_PORT_VULKAN_DEPTH_READ=0`, this round's), on a loaded host:

| Measure (batch) | Round 354's | Lane 2's changes, no early test | Both |
| --- | --- | --- | --- |
| map C, frames a second (1) | 1.12 | 1.15 | **1.40** |
| map C, the wait for llvmpipe a frame (1) | 464 ms | 440 ms | **298 ms** |
| map C, frames a second (2) | 1.46 | 1.55 | **1.69** |
| map C, the wait for llvmpipe a frame (2) | 387 ms | 356 ms | **252 ms** |

The early test makes map C 22% and 9% faster, lane 2's changes 3% and
6%. 92 of the 130 pixel shapes of a run through maps A, B and C test
the depth early (a shape drawn both in the pass with colour and in the
depth buffer's own pass is now two shapes, so six more than before).

Under the check (`HALO2_PORT_GRAPHICS_CHECK=1`), two runs of 2,400 s
through maps A, B and C compared 1,871 and 2,087 frames and 1,479 and
1,553 depth buffers with the memory: none differed. Every fragment
shader they made (128, 92 with the early test) passed `spirv-val
--target-env vulkan1.0`.

### The frame file under load and the plan's declarations (round 356)

**The frame file without a number.** With no frame number the device
writes the first frame, then the newest at most once a second (the
writer's thread takes a frame when it is free). On a loaded host the
frames come slower, so the file can be left holding any of a test's
frames. Lane 8 (its round 331) saw `test.py`'s step 21 fail at loads of
113 and 160 on a tree without round 353's drawn lines. Round 353's rule
still had a gap: it took a drawn line only for a frame that also has a
frame line, for its size, and `pixel_test.cpp` presents its frame 5 with
a drawn line and no frame line (after reading the frame back it calls
the swap itself, not its `present` helper, which prints the frame line).
So a file left on that frame failed. Written by number, that
frame fails round 353's rule and passes the new one.

The check now reads the notes beside the file (written with the
picture, one frame's: the frame's number and size) and takes the file
as that frame when it matches that frame's line, or its drawn line with
the notes' size. That is stricter than before (the frame the notes name,
not any frame of the test) and needs no timing. One more headless run
each of `draw_test.cpp` and `pixel_test.cpp` (`DRAWN_MODE`) writes, by
number, the first frame each test knows only by its drawn line (frame 5
in both) and puts it through the same check (step 27).

In scratch runs with the interval cut to 0.01 to 0.4 s (which acts like
a slow host: 20 runs of each test at each of four intervals), the file
landed on `draw_test.cpp`'s frames 1 and 5 to 7 and `pixel_test.cpp`'s
8 and 10. Every one passed both rules: none landed on `pixel_test.cpp`'s
frame 5.

**Lane 2's declarations (its round 241, requests 3 and 6).**
`graphics.h` declares `port_pixel_span_mode` and defines the span's
width `PORT_RASTER_SPAN` (4, the value `graphics_raster.c` defines), so
lane 2's two files can drop their own declarations. It no longer defines
`PORT_RASTER_THREADS`: nothing read it, and since lane 2's round 239 a
plan's parts are the raster's bands, not its threads. The 15 device
files compile to the same bytes with the old and the new `graphics.h`
(at `-O1` and `-O3`, with no `-g`). Lane 2's round 241
files compile with no warning against it, with and without its held
diff of declarations applied.

**The first-person view's limits, ahead of their landing.** The two
floats of the round 347 section are not on main yet. A coordinator's
branch sets them as retail's start-up does: `g_55e484` and `g_55e488`
are copied at start-up from two constants it adds to the game's
start-up constants (1 and 110 degrees). In the port that is a static
constructor of the game's own file reading a constant from another
file, so I checked it in a scratch root (that branch's two files, read
from git, never in the tree), side by side with round 355's scratch
values. Both runs took 1,200 s with the gamepad script and reached map
C at 435 s. On map C they drew the same view, the level's first room
whole: 629.3 and 628.6 draws a frame, 30,516 and 30,511 triangles (round
347 saw 188 draws a frame through the under-one-degree view). 1.71 and
1.61 frames a second, with no missing name, ending at the time limit.
Once the branch lands, the scratch values can go.

### Lane 2's queue in the tests, the textures compared once an epoch, the tables searched by hash, the clock only when asked and four vertices at once (round 357)

**Lane 2's queue in the tests (its round 242, requests 1 and 2).** Lane
2's `graphics_raster.c` queues the software path's draws behind
`port_raster_finish` (from its round 242 when `HALO2_PORT_RASTER_QUEUE`
asked; since its round 247 unless the switch is `0`; the section on
round 354 has the switch). The device already waited at every
read the game can make. Two places still read memory with no wait before
them:
- the test hooks: `port_backend_read_back_buffer`,
  `port_backend_read_depth_buffer`, `port_backend_depth_counts`,
  `port_backend_draw_counts` and `port_backend_counts`
  (`graphics_target.c`). Each now calls `port_raster_wait` first.
- `pixel_test.cpp`'s texture written again between two draws (step 20).
  It wrote through an earlier lock's pointer with no call at all. The
  game never does that: it waits until a texture is no longer busy before
  it writes over or frees its memory (`function_1db90` through
  the resource busy test, `function_1de50` likewise,
  `fixup_group_release_resources` through the wait-until-not-busy call). On the
  console a write with no wait would race the graphics unit's own reads.
  The test now waits the same way before the second write.

Checked in scratch trees (this round's `port/` with lane 2's round 242
`graphics_raster.c` and `graphics_pixel.c`, read from its branch): the
whole graphics test passes with the queue off, on (`1`) and with its
`check`. The same tree with round 356's hooks and pixel test, queue on,
fails 364 checks in 13 runs (every headless run of `draw_test.cpp` and
`pixel_test.cpp`), as lane 2 saw. So the queue is really on in those
runs, and this round's waits are what make them pass. In the whole game
(the runs below), lane 2's files with the queue on went through maps A,
B and C as main's files do.

**The textures compared once an epoch (lane 2's request 7).** The notes
now count the memory the backend compares with its kept copies (a new
line). On map C every draw compared each texture it reads: about 2,000
compares and 173 MB a frame (700 and 50 MB on map A). The targets'
compares happen only with the check on. Most of those compares cannot
find a change. A texture's bytes can change only where the game may
write the memory, or where the device writes it. So `graphics.h` now has
the memory's epoch (`port_memory_epoch`), which `port_memory_changes`
moves on:
- where the game may write: a lock and an unlock (textures, cube maps,
  volumes, palettes, surfaces), a resource's or the device's busy test,
  a block on a resource, after a callback runs, and a present;
- where the device writes: a software draw or clear, the swizzled copy
  given back, and the backend's images, rows and carried bytes brought
  to the memory.

A texture compared (or filled) in the current epoch is drawn from its
image as it is. A game that writes the memory a pending draw reads only
after such a wait, as the console needs, changes no texture between two
of them. `HALO2_PORT_VULKAN_TEXTURE_EPOCH=0` compares at every draw as
before. `check` compares at every draw and counts the compares the epoch
would leave out, with those that found a change (each would be a texture
drawn from old bytes). The test runs the check on `pixel_test.cpp` (step
28): every frame is the same, and no compare it would leave out found a
change. In the whole game, run side by side with the check on map C
(about 1,200 frames each): the epoch left out 3.05 million compares and
made 241,000, about 149 a frame (11 MB) against 2,014 (174 MB) with
every draw compared. With the check, 3.04 million compares fell in an
epoch where the texture was already compared, and none of them found a
change. Map C's main thread took 74.8 ms a frame against 91.0, and the
game drew 1.85 frames a second against 1.75.

**The shapes' and pipelines' tables searched by hash (request 7).** Each
draw looked its shape up in a table of up to 512 and its pipeline in one
of up to 2,048, comparing each entry's key whole (`memcmp`) in turn.
Each key now has a hash beside it, in an array of its own, and a key is
compared whole only with an entry of the same hash. The entry found is
the same, since no two entries hold one key. On map C that is about
1,180 lookups a frame and 100,000 entries passed by their hash (each one
a whole-key compare before), with one whole compare a lookup. In the
whole game, map C's main thread showed no change past the machine's
load: 90.4 ms a frame with the hash against 90.9 without, in runs side
by side.

**The clock only when asked (request 6).** The parts of a frame's time
(`graphics_time.c`) are timed only when something reads them: the frame
times' file (`HALO2_PORT_GRAPHICS_TIMES`) or the frame file's notes
(`HALO2_PORT_FRAME_FILE`). With neither, entering and leaving a part
reads no clock. In the whole game, with neither set, map C's main thread
took 91.3 ms a frame against 92.8 with the frame file's notes (map A
30.7 against 31.2): within the noise, as lane 2 expected.

**Four vertices at once (request 4).** The vertex stage ran one vertex at
a time: for each instruction it fetched the operands, tested the fields
and took the switch, at every vertex. A draw from the vertex streams now
gathers the vertices it runs four at a time and runs them together
(`port_program_run_four`), one vertex a lane of the host's four-wide
float registers. Each lane does the same operations in the same order
as one vertex alone (the device's files are built for single-precision
SSE floats, so one vertex is single precision too):
- the minimum is the instruction's own (it gives `a < b ? a : b`);
- the maximum and the compares take a mask of `a >= b` or `a < b`;
- the scalar operations (reciprocals, exp, log, the light) run lane by
  lane through the same code;
- a negated operand flips the sign bit, as the one-vertex fetch does.

Only a program that writes no constant and knows all its operations runs
so; the others, and the immediate vertices between begin and end, run
one at a time as before. A reused vertex is copied once all have run,
since its first run may still be waiting to make up four.
`HALO2_PORT_VERTEX_FOUR=0` runs one at a time. The vertex plan's check
compares each lane with the words' interpreter, and the vertex reuse's
check (which runs a reused vertex again by itself) compares a lane with
one vertex alone. In the whole game, side by side on map C (about 2,500
to 2,700 frames each): 3.87 frames a second with the main thread at 55.6
ms a frame, against 3.61 and 69.6 ms one vertex at a time
(`HALO2_PORT_VERTEX_FOUR=0`), with 3.95 vertices a run on average. A
third run with the vertex plan's check compared 247 million vertices
with the words' interpreter and ran 91 million reused vertices again by
themselves: none differed.

**The allocator (request 8).** A scratch library counted the C
allocator's calls by the code that made them in a whole-game run (map C,
1,006 frames). The device's draw path allocates nothing: its buffers are
kept and grown. On map C the whole image made 6.2 allocations a frame,
all in the sound backend. llvmpipe's driver made about 12,000 a frame
(72 MB), its own recording of the commands. So that time belongs to the
host's software Vulkan device, and a hardware driver will differ.

**The physics library's start-up values in the runs.** The whole-game
runs no longer change the game's source for the physics solver's
validation. They set `HALO2_PORT_XBE` so main's loader
(`port/library/startup.c`) reads the start-up values in place, and the
game's own check then passes. Every run went through maps A, B and C to
its time limit with no missing name (`--stand-in g_484b38` still answers
stop 8).

### The stream reads once a draw and the vertex stage's lanes (round 358)

The vertex stage was still the largest part of the main thread's work
on Vulkan (round 357's runs: about 30 ms a frame of wall time on map C,
four vertices at once). This round took the next two items of round
357's list, the stream reads and the scalar operations done lane by
lane, and then the rest of the four-lane run's own costs, measured on
the game's built-in program in a scratch bench.

**The stream reads, once a draw.** For every vertex,
`port_stream_registers` went through all sixteen entries of the
attribute table: the stream's header tested, its base found, the place
worked out, the type switched on. None of that changes within a draw:
no call of the game's comes between a draw's vertices. A draw now works
it out once (`port_stream_plan`, `graphics_draw.c`): for each attribute
the table gives, its place in the draw's first vertex, the stream's
vertex size, its type and its count. It tests the table the same way in
the same order (a stream that cannot be read, then a type the device does
not read, noted as before), so a draw `port_stream_registers` would not
draw is not drawn. Each vertex then reads only its attributes. A run of
four fills its lanes' other registers once a draw.
`HALO2_PORT_STREAM_PLAN=0` reads at every vertex as before; `check` reads
both ways at every vertex and compares the registers bit for bit.

**The scalar operations on all four lanes at once.** Round 357 ran each
scalar operation lane by lane through the one-vertex code. Operations 1
to 4 (the move, the reciprocal, the clamped reciprocal, the reciprocal
square root) are now done on all four lanes at once
(`port_four_scalar_wide`), as the same single-precision division and
square root, the same ordered compares for the clamp (false for a NaN,
which keeps its size), and the sign bit for the size and the sign. A
scratch program compared the two forms for all 2^32 values of the
operand, operation by operation: none differed, NaNs included. The
powers of two, the logarithm and the lighting operation call the C
library and stay lane by lane. `HALO2_PORT_VERTEX_WIDE=0` does all of
them lane by lane, as before.

**The rest of the four-lane run.**
- A constant not indexed by the address register is the same in every
  lane. It is now read once and spread over the four lanes, not gathered
  lane by lane.
- An operand's source (a temporary, the input or the constant) is chosen
  once, not once for each of its four parts.
- The temporaries start at zero only where the program reads them, and
  the outputs at (0, 0, 0, 1) only where a vertex's result reads them.
  Temporary 12 is filled from the position before each step that reads
  or writes it, as before.
- Each vertex's result is written straight from the lanes. Each
  four-float group (the position, the two colours, the four texture
  coordinates) is one lane of that output turned round. The colours are
  kept within 0 and 1 on all four lanes by the same tests as the
  one-vertex code (below 0 gives 0, else above 1 gives 1, else the value,
  a NaN kept). Before, the outputs went through a buffer and the
  one-vertex conversion was called for each lane.

On the game's built-in program (the words of g_43f2b0, with
`draw_test.cpp`'s window registers), timed by the thread's processor
time, a vertex four at once took 192 to 194 ns, against 276 to 287 ns
with round 357's code and 254 to 271 ns with only the stream reads and
the scalar operations changed (three runs of each, taken in turn): about
31% less in all. One vertex alone stayed at 730 to 790 ns. That program
has one scalar step, the clamped reciprocal of w. In the whole game (maps
A to C, 17.2 million runs of four in one run) the runs averaged 2.4
scalar steps, every one of them an operation done on all four lanes at
once: none was left lane by lane.

**The dot products keep the same NaN.** A scratch test ran random
vertex programs (every operation, NaNs and infinities among the values)
four at once and through the words' interpreter. In round 357's code it
found 299 of 320,000 vertices that differed, all in the sign bit of a
NaN and all in a dot product. Where both operands of an addition are
NaNs of different signs, the host's addition keeps the first one. The
compiler chooses the order of an addition's operands, since the values
are the same either way. The one-vertex code's machine code adds the
second product first, so the four-lane sums now do too. With that
order, 1.28 million random vertices four at once (four seeds) and
640,000 one at a time (two seeds) were all the words' interpreter's. In the whole game
the vertex plan's check had found no such vertex (247 million compared
in round 357). The test now runs the same comparison on every run
(step 31, `host/program_test.c`). The same test with round 357's order
fails it (30 of its 44,338 vertices differ).

**In the whole game** (lane 7's `port/link.py --run 1200 --run-through`,
Vulkan on llvmpipe, round 347's gamepad script, runs started side by
side so they share the host's load; the host's load from other lanes
was 110 to 166 all along, so the frame rate itself is llvmpipe's):
- the final code against round 357's (map C, 465 to 1,195 s): the main
  thread 53.8 ms of processor time a frame against 59.7 (-10%); the
  vertex stage's part of a frame 43.5 ms of wall time against 62.8
  (-31%); 2.09 frames a second against 2.10. Map A (0 to 220 s): 23.1 ms
  against 24.7, the vertex part 21.2 ms against 29.9 (-29%);
- the stream reads and the scalar operations alone, an earlier pair
  under a heavier load (map C, 440 to 1,195 s): 58.3 ms against 61.3,
  the vertex part 74.9 ms against 84.8 (-12%);
- the final code with the vertex plan's check and the stream plan's
  check on (maps A to C): 117.0 million vertices compared with the
  words' interpreter, 42.7 million reused vertices run again by
  themselves, and 115.8 million vertices' attributes read both ways: none
  differed. Its 18.5 million runs of four did 46.8 million scalar steps,
  every one on all four lanes at once.

**Main's sources alone.** Batch 669's g_55e484 and g_55e488 and batch
670's start-up values are on main and in this tree. So the whole-game
runs no longer take any coordinator scratch file: their `src/` is the
tree's own, apart from the light frame's starting bytes, which main's
source still does not give (the section on round 348). Every run of
the round (seven) went through maps A, B and C to its time limit with no
missing name. The first, round 357's `port/` on main's sources, reached
map C at 424 s.

### The flat stages' levels of detail, map C's pixel work and whole numbers from a float's bits (round 359)

Round 358 left map C's frame rate to the host device's shading. This
round measured that work, took lane 2's request 4 of its round 244 (the
levels of detail on the main thread) and made one change to the pixel
stage's shaders.

**Map C's pixel work.** The software path counted map C's draws by shape
(lane 2's census, 13 minutes of map C):
- 56 shapes; 1.00 billion pixels shaded and 0.86 billion more that
  failed the depth test, so about 46% of the pixels rasterised were
  hidden;
- less-or-equal depth draws took 57.6% of the drawing threads' time and
  equal ones 32.6%;
- shapes with eight combiner stages took 39.2% and those with four
  27.8%. The largest single shape (12.9%) has four stages, a cube map on
  the second, the equal depth test, an adding blend and fog;
- no stage read with the point filter.

On Vulkan (llvmpipe, under a load of 110 to 200 from other lanes),
lane 2's sampler gave on map C:
- the compiled shaders 83% of all the processor time and the main
  thread 7.8%, at 1.4 to 3.2 frames a second;
- 86% of the shaders' samples fell in the compiled code (a scratch
  preload kept a copy of the host device's code pages, so the samples
  could be placed);
- the largest shader took 16.3% of that. Small routines of their own,
  most of them a four-float image's texel read (one pixel at a time
  through each lane), took 37.7%;
- in the largest shader the first part (the corners' reads and the
  weighing) took 42% of its samples. It reads the corners' buffer with
  66 gathers for every eight pixels, as the triangle's place in the
  buffer is a flat input, which the host device takes as different at
  each pixel;
- every float-to-whole-number conversion in it was done a pixel at a
  time: 528 scalar conversions for its 66 conversions of eight pixels,
  each with two compares (the host compiler's saturating conversion).

**The levels of detail on the flat stages alone (lane 2's request 4 of
its round 244).** For each triangle the backend called `port_pixel_lods`,
which works out every stage's level of detail. Then, for a stage whose
level the shader works out at each pixel (`port_triangle_lod_planes`'
stages), the record's level was set to -1. The work on those stages was
wasted, but for one thing: `port_pixel_lods` also answers whether any
stage reads past level 0, and the notes count those triangles. The new
`port_vulkan_flat_lods` (`graphics_vulkan.c`, with
`HALO2_PORT_VULKAN_FLAT_LODS=1`) works out the stages that stay flat as
before. It puts -1 in the record for the others and works out their
level only where the count still needs it. It skips that work where:
- a stage before it already counts;
- the stage reads no levels (`port_stage_lod` comes above 0.25 only
  where the stage reads its levels);
- it holds a largest level of 1 or more (then the level is that or
  above, so past level 0);
- it has no level bias and its rho is not above 1 (not minified, so 0).

Only the rest take the logarithm. Unset or `0` works out every stage as
before (the default, below); `check` does both (the old way's levels
drawn), compares the record's levels bit for bit and the answer, and
tells any difference on the standard error. The notes give the
triangles worked out the new way, the stages worked out at each pixel
among them, how many of those still took the logarithm, and with the
check the triangles compared and those different.
- A new host test (`host/lod_test.c`, step 32) runs 400,000 random
  triangles both ways. Of the 320,531 stages worked out at each pixel
  among them, 75,768 still took the logarithm. None of the levels or
  answers differed. Three faulty copies of the new function (without
  the largest-level rule, without the bias rule, the wrong number for
  "reads its levels") failed it (70, 640 and 45,318 answers different).
- In the game the check found no difference. The final checked run
  worked out 9.24 million triangles both ways on maps A and B (with the
  graphics check on, it did not reach map C in its 1,200 s); an earlier
  run, stopped at 540 s, had done 9.93 million, into map C. Among the
  final run's triangles, 16.6 million stages were worked out at each
  pixel, and 2.56 million of those still took the logarithm.
- It saves nothing on map C. Lane 2's sampler, over map C (runs side by
  side, 600 to 1,190 s), counted the level-of-detail work and the
  helpers it calls. The new way took 1,448 and 1,537 samples in two
  runs, and the maths library 464 and 517. The old way took 919, and the
  maths library 612.
  - The new way takes about a quarter fewer logarithms, but the steps
    it shares with the software path (`port_stage_lod_numbers`,
    `port_stage_lod`, `port_pixel_mode_looks_up`) are calls from
    `graphics_vulkan.c`, where `port_pixel_lods` (`graphics_pixel.c`)
    has them inlined.
  - Most of the work is on the flat stages, which both ways do.
  - In all, the new way cost about 0.6 ms a frame more on the main
    thread (22 to 23 ms a frame), so the old way stays the default.
  - The logarithms it skips came to about 0.25 ms a frame. To gain that,
    the shared steps would have to be inlined in this file too, for
    instance as inline functions in a header from `graphics_pixel.c`'s.

**Whole numbers from a float's bits.** The pixel stage's shaders take a
float to a whole number in eleven places: the triangle's place in the
corners' buffer, the corners' and the pixel's places in steps, the
textures' sizes, each texel's place, the level and the cube map's face.
llvmpipe on the 32-bit host made each OpConvertFToS a saturating
conversion, done a pixel at a time. Each is now made by `port_whole`
(`graphics_shader.c`) in whole-number steps on the float's bits:
- the exponent and the 24 bits of the number;
- from 2 to the 23 up, the number shifted up, below it shifted down,
  below 1 nothing;
- then the sign;
- at 2 to the 31 or more either way, an infinity or not a number,
  0x80000000.

That is the truncation the software path's `(long)` of a float gives on
the host's processor, out-of-range values included. The host device's
saturating conversion had given 0x7fffffff for a large positive number
and 0 for not a number; no check has found a frame with such a place. A scratch
program compared the steps (worked in C) with the processor's conversion
for all 2^32 floats, through both its SSE and its x87 units: none
differed. `HALO2_PORT_VULKAN_WHOLE_BITS=0` uses OpConvertFToS as before.
The pixel test runs once with the switch at 0 (step 32). Every Vulkan
run, the one checked against the memory among them, draws the same frames
byte for byte either way.

In the game, two runs started side by side from one image, one with the
switch at 0, reached map C at 444 and 445 s. Over map C (600 to 1,190 s):
- the host device's compiled code took 519 ms of processor time a frame
  against 564 (-7.9%; lane 2's sampler, the code placed by its kept
  pages);
- its threads in all took 422 ms against 458 (-7.8%); on map A -8.8%;
- both ran 3.3 frames a second: at that load llvmpipe had the
  processors it asked for;
- the compiled code was 1.39 million instructions against 1.53 million
  (-8.9%), with 1,920 scalar conversions left elsewhere in it, against
  27,704.

**Lane 2's span switch.** `HALO2_PORT_PIXEL_SPAN_LODS` (lane 2's round
244) is described beside `HALO2_PORT_PIXEL_CODE`, above, as lane 2
asked.

**What is left on map C's pixel work:**
- the texel reads: the textures are four-float images, and the host
  device reads each tap a pixel at a time through a routine of its own
  (37.7% of the compiled code). Bytes would be one read for four taps,
  but a texel's value is the software path's division (k/255 and so
  on), and a byte image's own conversion differs from it for about half
  the values, so each channel would need an exact step;
- the corners' gathers: the triangle's place is the same for every pixel
  the host device shades in one call, but the shader cannot say so
  without the subgroup operations of Vulkan 1.1;
- the hidden pixels (46% of those rasterised): the early depth test
  (round 355) already ends most of them after the first part.

### The triangle's flat numbers from the subgroup's first lane, textures as images of bytes, and the main thread's copies (rounds 360 and 361)

Round 359 left two items of map C's pixel work: the corners' gathers and
the texel reads. Round 360 took both. It stopped at the account's limit
before its report, and round 361 finished it: checks, the subgroup's
properties, the README and the game runs. Round 361 then took the next
item, the main thread's C-library share.

**The flat numbers from the first lane (round 360).** The pixel stage's
shaders find the triangle's corners in the corners' buffer through input
8, the triangle's flat numbers (its first corner's place there and
whether it is weighed through 1/w). A flat input is the same for every
pixel of a triangle, but llvmpipe does not use that: it gathered the
corners lane by lane (66 gathers for eight pixels in map C's largest
shader). With the shader key's `first_lane`, the shaders now read input
8 from the subgroup's first lane (SPIR-V 1.3's broadcast of the first
lane). The host device then reads the corners once for all its lanes.
- This is exact only where a subgroup holds the pixels of one triangle
  alone. llvmpipe calls its fragment shader for one triangle's block of
  pixels at a time, so every lane holds the same input 8. On another
  device a subgroup may hold pixels of several triangles, so the switch
  is on for llvmpipe alone (by the device's name).
- Since round 361 it also needs the device's subgroup properties to give
  the basic and ballot operations in the fragment stage, as Vulkan 1.1
  asks before a shader uses them (read through the properties' second
  call, which the backend looks up by name: a loader without it gives no
  first lane). llvmpipe gives them, with subgroups of 8 lanes on this
  host.
- The instance asks for Vulkan 1.1 where the loader has it, and the
  device must give 1.1 too. A module that reads the first lane is made at
  SPIR-V 1.3, with its two capabilities; every other module stays at 1.0.
- `HALO2_PORT_VULKAN_FIRST_LANE=0` reads each lane's own input 8, with
  the instance at 1.0, as before.
- The notes say whether the shaders read the first lane, and the
  subgroup's lanes (since round 361).

**Textures as images of bytes (round 360, off by default).** The
software path's texel reads give each channel of the formats the game's
bitmaps use as a whole number k over that channel's divisor d (255, 63,
31 or 15): its tables `port_over_255` to `port_over_15` hold those
single-precision divisions. With `HALO2_PORT_VULKAN_TEXTURE_BYTES=1` such
a texture's image is one of bytes holding each k, a quarter of the four
floats. The shaders take each k back from the byte read (the nearest
whole number to 255 times it) and divide it by the stage's divisors
(uniform vectors 50 to 53), the same single-precision division, so each
texel's value is the software path's.
- Every channel of every texel is checked as it is written (k over d
  must be the decoded value, bit for bit). A texture where one is not is
  made again of four floats, and its format is never made of bytes again
  (counted in the notes).
- Volumes, a shadow map's raw depths and any other format stay four
  floats.
- In the game every texture of maps A to C was whole numbers: 1,089
  images of bytes, filled 1,274 times, none made again (round 361's run
  y1).
- It stays off by default, as the runs do not agree that it pays (below):
  llvmpipe reads a byte texel through a gather instruction and a
  four-float texel a pixel at a time with plain loads, and the division
  is added.

**The tests (rounds 360 and 361).** `pixel_test.cpp`'s frame 11 draws a
16 x 16 texture of random bytes in each device format the game's bitmaps
are made in (the alpha alone, the greys, alpha above grey, 5-6-5, 1-5-5-5,
4-4-4-4, the words with and without alpha, the three block formats and
the palette, swizzled and linear), through the point and the linear
filter. The pixel test runs once with each switch turned the other way
(step 33). Round 361 checked the checks by faults put into copies of
the device:
- the divisors not given to the shaders: caught (15 checks of the run
  with images of bytes fail);
- 5-6-5's green divisor 31: caught (the filling's check made 2 textures
  again of four floats, and the count's check fails);
- the same with the filling's check off: at first not caught. The run
  with images of bytes drew frame 11 differently, but the test only told
  the difference and passed, leaving the pixels apart to the check's run,
  which does not make images of bytes. Since round 361 every run outside
  the check must draw its own path's plain frames exactly (step 34), and
  the fault fails it;
- the fragment's place read from the first lane too: caught (51 checks
  fail);
- the first lane's read put on every input, not input 8 alone: no
  difference, and rightly so. On llvmpipe the shaders weigh the colours
  and coordinates themselves from the corners' buffer, so inputs 0 to 5
  and 9 are not read.

**The runs.** Each pair ran side by side from one image (Vulkan on
llvmpipe, map C from about 420 s; the frames a second, and the host
device's threads' processor time a frame over 600 to 1,190 s):

| Round, batch (load) | Runs | Host device's threads a frame | Change |
| --- | --- | --- | --- |
| 360, 2 (about 140) | bytes, each lane's own; bytes, first lane | 405.8; 319.8 ms | first lane -21.2% |
| 360, 3 (about 95) | four floats, each lane's own; four floats, first lane | 446.2; 368.6 ms | first lane -17.4% |
| 361, A (rising to about 40) | f0 each lane's own; f1 first lane | 539.4; 448.5 ms | first lane -16.9% |
| 360, 1 (about 120) | four floats; bytes | 411.7; 439.0 ms | bytes +6.6% |
| 360, 2 | four floats; bytes (each lane's own) | 397.7; 405.8 ms | bytes +2.0% |
| 361, A | f1 four floats; y1 bytes (first lane) | 448.5; 432.6 ms | bytes -3.5% |
| 361, B (six runs at once) | n1 four floats; nb bytes (first lane) | 422.9; 478.8 ms | bytes +13.2% |

(Round 360's runs are read from its scratch runs' names and notes;
round 361's batch A had the switches in its notes.) Batch A's checked
run, with the first lane, compared 2,640 frames with the software path
(map C among them): none differed by more than a step in a byte, and
those few one-step pixels (1,872) were all where the software path
blends. No depth buffer differed.

**The main thread's C-library share (round 361).** A scratch preload
counted the C library's copies, fills and compares on the main thread by
the address that called, with the processor's cycles inside each call
(the count costs about 8 ms a frame itself). Over map C (run lc, 600 to
1,190 s) they took 26.9 million cycles a frame, about 9 ms at 3 GHz:
- the textures' compares with their kept copies, 30.6% (1,164 calls a
  frame, 9.6 KB each). The notes of run f1 (map C, 600 to 1,140 s) give
  151 textures compared a frame, 11.2 MB, where the memory's epoch left
  out 1,871 compares a frame; the epoch moved on 48 times a frame (it
  moves at the game's locks, unlocks and busy tests, the callbacks, the
  presents and the device's own writes);
- llvmpipe's own fill of 352 bytes at each draw it records, 13.1%
  (5,570 cycles each, far more than such a fill costs in cache);
- the copy of a triangle's level-of-detail planes into the corners'
  buffer, 12.9% (192 bytes, a call for every triangle);
- the near plane's cut copying each triangle it keeps, 10.5%, and the
  cull's copies in place, 7.7% (`graphics_raster.c`, lane 2's file);
- the stream reads' float attributes, 7.6% (a call for every attribute
  of every vertex, 10 bytes each);
- a cut's triangles copied back into the draw's list, 6.6%.

Round 361 changed four of these, each giving the same bytes:
- a cut's triangles become the draw's list: the list and the cut's room
  trade places (`port_target_swap`), where the triangles were copied
  back;
- the near plane's cut is made only where a triangle has a corner short
  of the plane (`port_near_cut_needed`, port_clip_w's own test). Where
  none has, the cut would give every triangle as it is, in order, and
  count none;
- the stream reads copy a float attribute a float at a time, written
  out (a loop would be made into the library call again);
- the triangle loop copies the level-of-detail planes in line
  (`PORT_VK_COPY_INLINE`, the compiler's copy that is always made in
  line, where it has one).
Round 361's batch B measured them, each run side by side from one image
(map C, 600 to 1,190 s):
- the same count on the new code (run nc): 20.9 million cycles a frame
  where run lc had 26.9 million. The level-of-detail planes' copies, the
  stream reads' calls and the copies back are gone from the C library;
  the near plane's cut's copies fell from 32,543 calls a frame to 2,618.
  The calls a frame fell from about 128,000 to about 40,000, about 29 MB
  a frame less copied. What is left: the textures' compares, 9.75 million
  cycles (46.7%), llvmpipe's fill, 4.72 million, and the cull's copies,
  2.53 million;
- the sampler (runs n1, the new code, and o1, the old, side by side): the
  main thread's time in the C library fell from 8.97 to 7.16 ms a frame,
  but the main thread's time a frame did not fall (47.4 ms with the old
  code, 48.3 ms with the new; by the frame times, 44.9 and 45.3 ms). The
  copies made in line are now counted in their callers (the Vulkan
  backend's share rose from 3.96 to 4.95 ms a frame), and the
  rasteriser's corners' snapping took more (0.88 to 1.50 ms) with no
  change of its own. At this load the frame waits on the host device's
  threads, which took 422.9 and 407.2 ms a frame (+3.9% with the new
  code, though nothing it changed runs on them), and o1 had 11% more
  processor time than n1 over the whole run, so it made more frames
  (5.57 and 4.83 a second on map C). The changes stay, as they take work
  out and give the same bytes;
- llvmpipe's fill does not come from the C library's memory being given
  back between draws: with the trim threshold raised to 256 MB (run nt)
  it took 3.87 million cycles a frame where nc's took 4.72 million, too
  close to tell.

The checked run of the new code (nk) compared 2,533 frames and 2,240
depth buffers with the software path: none differed by more than a step
in a byte (712 frames had a few one-step pixels, all where the software
path blends), and the stream plan's check read 68 million vertices both
ways, none different.

**Where the memory's epoch moves (round 361).** The textures' compares
are now nearly half of the main thread's C-library cycles left, and a
texture is compared again only after the epoch moves. A scratch copy
of the device counted the epoch's moves by the address that called
(the table printed as the run went: a port file's exit-time function
does not run at the game's exit). Over map C, 98,304 moves in 285 s,
about 345 a second:
- 95.7% from the resource busy test;
- 3.4% from the presents;
- 0.9% from the locks.

The game asks the busy test before it reuses a cache entry's memory
(the call's comment in `graphics_resources.c`), so each move is needed
while the epoch stands for the whole memory. Marking only the tested
resource's own memory is the next item.

### The busy test on the tested resource's own memory, a pair of identical runs and the present's move (round 362)

Round 361 found that 95.7% of the memory epoch's moves on map C came from
the resource busy test, and that each such move had every texture drawn
after it compared again. Round 362 read what the game writes after that
test, made the test move the epoch for the tested resource's own memory
alone, and measured the noise of a pair of identical runs first.

**What the game writes after a busy test.** The busy test has four
callers in the game:
- `function_1db90` (an entry of `g_4b4b58` let go by the memory) and
  `function_1de50` (every frame) free an entry's data once neither its
  header nor any of its levels' headers is busy. Every one of those
  headers lies within that data;
- `texture_cache_entry_busy` is the texture cache's busy call.
  `texture_cache_block_delete` waits on it before it lets a block (the
  texture's memory) go back to the pool, and the pool's allocation
  (`function_13d370`) and its count of used pages
  (`physical_memory_used_pages`) ask it of every block they pass. Most
  of those tests free nothing and write nothing;
- `fixup_group_has_resource` asks the geometry cache's vertex words
  through headers of type 0 (the common word is the trailer's count, 1),
  which give a start but no size; `function_12e290` frees the block once
  none is busy.

So after a test the game writes, at most, the tested resource's memory
(or a block whose every texture it tested).

**The change.** A busy test of a texture or a surface (the common word's
type 4 or 5) marks only the kept textures over its own memory: every face
and level at the device's layout (`port_container_bytes`, which holds a
game header's levels laid with nothing between too), widened to whole
4096-byte pages (the texture and geometry caches give
`physical_memory_new` a page shift of 12). A mark sets the texture's
epoch to none, so its next draw compares its bytes with the kept copy;
the other textures keep theirs. The backend keeps the span each kept copy
was taken from (`kept_low`, `kept_high`) and its palette's place. A
header of type 0, or of any other kind, still moves the whole epoch.
`HALO2_PORT_VULKAN_BUSY_OWN=0` moves the whole epoch at every busy test,
as before; `2` also has a header of type 0 mark its first page alone.

Why a mark is enough:
- a mark stays on a texture until its next compare, so a write made any
  time after the test and before that texture's next draw is seen at
  that draw;
- every texture the game draws gets its memory back to the pool through
  its own busy test first (`texture_cache_block_delete` tests every
  resident entry; an entry that never became resident was never handed
  out to draw, as `function_12c990` hands out only resident ones), so its
  kept copy is marked before anything else is written there;
- with `2`, a header of type 0 lies in the geometry cache's own region
  for the map (`g_4e6494`, from `physical_memory_malloc_fixed` in
  `function_12d9f0`), from which no texture is drawn.

The other waits (a lock, an unlock, a block, a callback, the device's
busy test, a present) still move the whole epoch.

**Checks.** The pixel test's step 35 draws two textures, tests one, writes
it, and draws both again, with a header of type 0 over the first one's
last page after that. Five faults were put into scratch copies of the
device:

| Fault | Result |
| --- | --- |
| a mark leaves the texture's epoch as it was | caught: 9 runs draw the old bytes, the epoch's check finds the change, the counts fail |
| a kept copy's span ends where it starts | caught: 9 runs draw the old bytes |
| with `2` a type 0 header marks the page after its first | not caught while the test's header was over the texture's first page (the next page is still the texture's); caught once it was moved to the last page |
| a texture's busy test marks the memory just after its own | caught: 9 runs draw the old bytes |
| with `2` a type 0 header marks nothing | caught: the run at 2 draws the old bytes, the counts fail |

In the game every run went through with no missing name, and the checks
found nothing the rule would have missed:
- the epoch's check (every draw compared, the compares the rule would
  leave out counted with those that found a change), over maps A to C:
  9.87 million such compares with the default (run k1) and 9.16 million
  with `2` (k2), none with a change;
- the full check against the software path with `2` (g2): 2,497 frames
  and 2,216 depth buffers compared, none apart by more than a step in a
  byte, and the 1,597 one-step pixels all where the software path blends.

**Runs.** These are lane 7's whole-game runs (Vulkan on llvmpipe,
1,200 s), six at a time side by side (batch 3 with a seventh run
beside it). Map C is the window 600 to 1,190 s:

| Batch | Run | Setting | Frames a second | Main thread a frame | Host device's threads a frame | Epoch's moves a frame | Textures compared a frame |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 2 | a1 | round 361's code | 5.76 | 42.5 ms | 397.8 ms | 47.2 | 151.3 |
| 2 | a2 | round 361's code | 5.79 | 43.0 ms | 396.1 ms | 47.8 | 151.4 |
| 2 | n1 | default | 5.67 | 43.0 ms | 394.7 ms | 1.3 | 151.4 |
| 2 | n2 | default | 5.70 | 42.8 ms | 390.8 ms | 1.3 | 151.4 |
| 2 | o1 | `HALO2_PORT_VULKAN_BUSY_OWN=0` | 5.81 | 42.5 ms | 390.5 ms | 47.8 | 151.2 |
| 3 | m1 | `2` | 5.63 | 43.5 ms | 386.5 ms | 1.3 | 151.5 |
| 3 | m2 | `2` | 5.40 | 44.7 ms | 391.6 ms | 1.3 | 151.2 |
| 3 | n3 | default | 5.57 | 42.7 ms | 395.6 ms | 1.2 | 150.9 |
| 3 | o2 | `0` | 5.70 | 43.0 ms | 391.2 ms | 47.2 | 150.9 |
| 5 | f1 | default | 6.01 | 42.1 ms | 392.0 ms | 1.2 | 151.2 |
| 5 | f2 | default | 5.96 | 43.1 ms | 387.8 ms | 1.2 | 151.3 |
| 5 | y1 | images of bytes | 5.82 | 43.6 ms | 401.4 ms | 1.3 | 151.1 |
| 5 | y2 | images of bytes | 5.87 | 43.8 ms | 406.9 ms | 1.2 | 151.4 |
| 5 | q1 | `HALO2_PORT_VULKAN_PRESENT_EPOCH=0` | 5.74 | 42.4 ms | 396.8 ms | 0.3 | 34.4 |
| 5 | q2 | `HALO2_PORT_VULKAN_PRESENT_EPOCH=0` | 6.23 | 40.6 ms | 393.5 ms | 0.3 | 34.5 |

- The pair of identical runs (a1 and a2) was 0.5% apart in frames a
  second, 1.2% in the main thread's time a frame and 0.4% in the host
  device's. Batch 3, which shared the machine with another run and the
  tests, had its identical pair (m1 and m2) 4.2%, 2.7% and 1.3% apart.
  Batch 5's plain pair (f1 and f2) was 0.8%, 2.4% and 1.1% apart.
- **Images of bytes, a quieter pair (batch 5):** the host device's
  threads took 2.4% to 4.9% more time a frame with them (y1 and y2
  against f1 and f2), beyond the plain pair's 1.1%, and the frames a
  second were 2.5 to 3.2% fewer. They stay off.
- On maps A and B the epoch moved 160 to 266 times a frame before, 55 to
  60 with the default (the type 0 headers) and about 1.1 with `2`.
- **The textures' compares a frame did not fall** (map C 151 a frame,
  11.2 MB; maps A and B 54 to 62), and no run differs from another
  beyond the pairs' noise. The busy tests come in runs with no draw
  between them. The present moves the epoch once a frame, so every
  texture a frame draws is compared once after it, whatever the busy
  tests do.

**The present's move.** A scratch copy that left the present's move out,
with the epoch's check (run p1, 7,913 frames over maps A to C), would have
left out 12.35 million compares, none with a change. On map C, 1,987 of
the 2,022 texture reads a frame would be left out: about 34 compares a
frame where there are 151. On maps A and B it would be 12 and 7 where
there are about 57 and 54. `HALO2_PORT_VULKAN_PRESENT_EPOCH=0` now does
this, and it is off by default. In batch 5 (q1 and q2) it compared 34.4
textures a frame on map C (2.46 MB) where the plain runs compared 151
(11.2 MB), and 14 where they compared 56 on map B. The main thread's
time a frame on map C was 42.4 and 40.6 ms against 42.1 and 43.1 ms,
about 1.1 ms lower, near the pairs' noise. The frames a second did not
change on the whole (the frame waits on the host device's threads at
this load, as in round 361). It is exact only where the game writes no
texture's memory between two frames without one of the other waits, and
the game's code has not yet been read for that. Two cases would break
it: a texture the game fills a frame at a time without a lock, and a
map's in-place bitmaps (`g_4e646c`, read whole at the map's start)
loaded again at a map change into the same memory, with the same shape,
with none of the other waits between. The pixel test runs once with it
(one epoch fewer a present, the same frames). Round 363 read the game's code for those
cases and made it the default (the next section).

### The release's wait for queued draws, the present's move left out by default, and the relayed calls (round 363)

Round 363 took the relayed requests first (the release's wait before
anything else, since lane 2's draw queue waits on it), then read the
game's code for writes into a texture's memory between frames.

**The release's wait.** Lane 2's draw queue (its rounds 246 to 248, on
by default since its round 247) made `pixel_test.cpp`'s random-format
frame (frame 11) differ from run to run. The test lets each texture go
right after its draw; the device's memory gives the same block to the
next texture, zero-filled; and draws still in the queue read the zeros.
`port_resource_free` (`graphics_memory.c`) now calls `port_raster_wait`
first, at the place lane 2's round 249 found, so every queued draw is
drawn before memory goes back.
- Every way the device's memory goes back passes through
  `port_resource_free`:
  - the game's last release of a texture, a palette or a surface (a
    level's surface releases its texture too); the game lets bitmaps go
    in function_1359d0 and its render textures in function_014a60 and
    function_01d2a0;
  - the device's own frame buffers, at a new device, a reset and the
    device's release. A reset that keeps a header gives it new memory and
    leaves the old allocated, so nothing is freed there.
- A queued draw keeps only memory: its target's rows, the depth
  buffer's, and each stage's texture bytes and palette. It keeps no
  header, so the header freed after the wait needs nothing more.
- The device never frees the game's own memory (headers the game built
  over its own pages: the texture cache's, the geometry cache's, a map's
  in-place bitmaps). The game lets that memory go after its busy tests,
  and those wait already (round 354).
- Checks:
  - with this tree's queue on (`HALO2_PORT_RASTER_QUEUE=1`), the test
    failed before the change in 2 runs of 2 (frame 11's checksum
    4219e27a, 8 failing lines) and passes after it in 2 of 2 (9c7eabe9,
    the checksum of rounds 361 and 362);
  - with lane 2's round 249 files in a scratch tree (the queue on by
    default) it passes in 3 of 3 with 9c7eabe9; the same tree with the
    wait taken out fails (4219e27a, 7 failing lines);
  - the wait costs 5 more waits in a run of `pixel_test.cpp`;
  - in the whole game: run s1 (the software path alone, lane 2's round 249 files, the
    queue's check, 1,200 s, reaching map C) queued 857,376 draws. The
    check hashed the bytes of 3,333,036 stages when each draw was queued
    and again when it was drawn: 0 changed (96,468 passed over, fed by a
    queued draw).

**The present's move left out by default.** Round 362 put the present's
move of the memory's epoch behind `HALO2_PORT_VULKAN_PRESENT_EPOCH=0`,
off by default, until the game's code had been read for texture memory
written between frames with no wait. That reading:
- **The game's own writes.** Each follows a lock in the same function,
  and a lock moves the epoch:
  - function_1d5e0 locks a bitmap's texture with no unlock after it and
    hands back the bits. Its callers write right after it: the font
    cache's glyphs (function_1f5c0) and a level entry's image
    (function_19be00);
  - function_1d0e0 fills its three small textures (flat, volume and six
    cube faces) between a lock and an unlock each;
  - the 64 x 64 curve texture in `src/unknown_023540.cpp` is written
    right after its lock;
  - function_1568d0 copies a movie's frame into its texture right after
    the texture's lock;
  - a palette's colours are written after the palette's lock;
  - the copy of the back buffer or the depth buffer into a bitmap
    (`src/unknown_01cf50.cpp`) follows that surface's lock.
  No other game code writes through a texture's data word: function_439d0
  hands out vertex memory, and function_015cd0 only reads a palette.
- **The texture cache's reads.** They go into blocks the pool's scan
  (function_13d370) gives out. Each texture that last used the block was
  busy-tested when it went (`texture_cache_block_delete` loops on the
  test, and the scan calls it for every block it passes), and that test
  marks the texture's kept copy (round 362). A mark stays until the next
  compare. The texture being filled is not drawn until it is resident,
  so no draw comes between the test and the read. Memory the cache lends
  out (function_12d2f0: a movie's memory, a game variants file and
  others) comes from the same scan.
- **A map's in-place bitmaps** (`texture_cache_load_shared_data`, read
  whole into `g_4e646c` by function_18ec60 when a map starts) are read
  only after the old map's caches went (`texture_cache_dispose_from_old_map`
  through function_12d0a0). That calls the device's busy test, which
  moves the whole epoch. The old map's bitmaps are gone with its tags,
  so nothing draws that memory between the test and the read.
- **The device's own writes** (a software draw or clear, the backend's
  copies back) move the epoch as before.

So a present's move is needed by none of the game's writes, and
`HALO2_PORT_VULKAN_PRESENT_EPOCH` now defaults to leaving it out; `1`
gives the move at every present, as before round 363. Run k1 (the epoch's check with the new default) would have left out
9,112,032 compares over its 6,142 frames of maps A to C (two map
changes among them), and none had a change; on map C that is 1,987 a
frame. On map C the plain runs (f1, f2) compared 34.5 textures a frame
(2.47 MB) against 151.0 (11.13 MB) with the switch at 1 (m1), and the
epoch moved 0.3 times a frame against 1.2. The main thread's time a
frame on map C (41.1 to 43.6 ms) did not move beyond this batch's noise:
f1 and f2 are 6% apart, because the batch shared the machine with the
fault trees.

`pixel_test.cpp` has a new block for this. A texture is drawn, then
locked as function_1d5e0 locks (no unlock) and written, with no other
wait or clear before its next draw. Then it is locked, written and
unlocked as function_1d0e0 does, and drawn a third time. Each draw must
show the bytes the memory holds. The earlier blocks all had another wait
or a clear between a lock and the next draw, so a fault that took the
lock's and the unlock's moves out went through them (fault b below,
first try); the new block catches it.

**The relayed calls.**
- Lane 12's round 290: the vertical blank's thread (`graphics_device.c`)
  and the frame file's writer thread (`graphics_target.c`) call
  `port_host_fault_stack` first. A stack overflow on them is then
  reported by the runtime instead of ending the run with no line. Each
  keeps what the call gave it for the tests:
  - `device_test.cpp` checks that the vertical blank's thread got a
    stack, and that the host's C library says so on that thread (its
    callback asks);
  - `frame_test.cpp` prints what the writer thread got, and test.py
    wants 1 in the two runs that write every frame through it.
- Lane 8's round 340: `port_target_draw_on` and `port_push_run` call
  `port_window_answer` first. On any thread but the presenting one, with
  no window, or within 50 ms of the last time, it returns at once.
  Run w1 (the window on the library's dummy driver, no display) ran
  the game to the time limit with the window showing every frame (6,300
  shown at its last count) and no fault; lane 8 measures the unanswered
  windows.
- Lane 8's round 341: the window's copy buffers (`port_vk_window_record`)
  ask for host-visible, coherent and cached memory first, then take the
  host-visible and coherent kind as before (`port_vk_host_buffer_of`).
  The carry buffer, the uniforms and the staging ring are unchanged. The
  software Vulkan driver shows no difference: every test passes and the
  window's and the frame file's frames are byte-identical. A scratch run
  that asked first for a kind no memory has (check e below) took the old
  kind and passed the same way.

**Lane 2's three-corner snap call** is not on lane 2's branch (its round
249, m3-lane2 3768090a8). The branch's `graphics_vulkan.c` still snaps
each corner through `port_raster_snap`, and `graphics_raster.c` has no
call for three corners. There was nothing to take; the request stands.

**The guard band's cut.** It already has the near plane's kind of test.
`port_guard_count` (lane 2's exact four-wide test, its round 242) runs
first, and the cut runs only where some triangle needs it. Since round
361 the cut's triangles become the draw's list with no copy back. What is
left is that a draw with a cut copies each triangle it keeps once into
the cut's room. Run v1's scratch counter (root l0, never the
tree), on map C (596 to 1,195 s, 3,328 frames):
- 87.6 draws a frame had a cut, holding 3,347 triangles;
- 2,229 of those were cut, and are made again as pieces whatever is done;
- so the copy a change could save is about 1,118 kept triangles a frame
  (0.39 MB), a few hundredths of a millisecond against the main thread's
  41 ms a frame. Round 361's near plane's cut copied 32,543 a frame
  before its test.

It does not pay, and the cut (lane 2's file) is left as it is.

**Runs.** Lane 7's whole-game run on Linux (Vulkan on llvmpipe,
`--port-opt 3`, `--stand-in g_484b38`, round 347's pad script, 1,200 s,
the physics library's start-up values read in place from the player's
executable), seven runs side by side from two scratch roots: e0, this
round's device; l0, the same with lane 2's round 249 `graphics_raster.c`
and `graphics_pixel.c` and a scratch counter of the guard band's copies.
Every run reached map C, ran to the time limit and ended through exit
with the exit-time functions, with 0 missing functions and 0 missing
globals; the last game function reached was map C's drawing
(function_4daa0). Map C, 600 to 1,190 s:

| Run | Root, setting | Frames a second | Main thread a frame | Host device's threads a frame | Epoch moves a frame | Textures compared a frame |
| --- | --- | --- | --- | --- | --- | --- |
| f1 | e0, default | 5.13 | 43.6 ms | 391.3 ms | 0.3 | 34.5 |
| f2 | e0, default | 5.67 | 41.1 ms | 386.2 ms | 0.3 | 34.5 |
| m1 | e0, the presents moving the epoch (the switch at 1) | 5.41 | 43.4 ms | 399.1 ms | 1.2 | 151.0 |
| k1 | e0, the epoch's check | 5.02 | 58.0 ms | 392.0 ms | 0.3 | 2,021.9 (all) |
| w1 | e0, the window (dummy driver) | 5.04 | 43.2 ms | 397.4 ms | 0.3 | 34.5 |
| v1 | l0, Vulkan (lane 2's queue on) | 5.56 | 41.2 ms | 395.5 ms | 0.2 | 34.5 |
| s1 | l0, the software path, the queue's check | 0.92 | 479.6 ms | - | - | - |

**Faults put into scratch copies of the device** (`port/graphics/test.py`
run in a scratch tree with one change):

| Fault | Result |
| --- | --- |
| a: the release's wait taken out (lane 2's round 249 files, the queue on) | caught: frame 11's checksum 4219e27a, 7 failing lines |
| b: a lock and a flat texture's unlock move no epoch | **not caught at first** (every earlier block had another wait or a clear between a lock and the next draw); caught after the new block: 12 failing lines, every Vulkan run |
| c: the vertical blank's thread makes no call of `port_host_fault_stack` | caught (`device_test.cpp`) |
| c2: no call, and the thread's record says 1 | caught: the C library's answer on that thread |
| d: the frame file's writer thread makes no call | caught: the two runs that write every frame (2 lines) |
| e (a check, not a fault): the window's copy buffers ask first for a kind no memory has | passes: the old kind taken, every frame and the window's frames the same |

### Volumes and a flat texture read as a cube map (round 343)

**What the game's code shows.** The game makes volume textures: its
fallback set (function_1d0e0) has a 4 x 4 x 4 volume (function_015a60's
creation, `g_485ae8`) beside a flat texture and a cube map, and the
texture cache's getter (unknown_12c0d0.cpp) hands that volume out for a
bitmap of type 1 (3D) whose own pixels are not loaded; the map's bitmaps
of that type are volumes. The stage states set the third address mode
(unknown_020560.cpp and unknown_023540.cpp: clamp, and
border on one stage). The pixel programs that read them come from the
maps' data, so the texture mode a volume is read under is not in the
game's source: the public descriptions of the graphics unit's texture
modes give 2 for it (a volume at the stage's three coordinates over q),
between the flat texture's 1 and the cube map's 3.

**What both paths do.** Under mode 2 a stage reads its texture as a
volume (`graphics_pixel.c`'s `port_sample_volume`): the three
coordinates over q, made texels by the level's width, height and depth
(u and v in texels for a linear texture, as for a flat one); through the
point filter the nearest texel, through the linear one the eight around
the place, each slice's four weighed as a flat texture's and then the
two slices by the third part; the third coordinate through the third
address mode (wrap, mirror, clamp, border). A swizzled volume's texels
are in the order the public descriptions give (a column, a row and a
slice bit in turn from the lowest while each side has bits:
`port_swizzle3`; a volume one slice deep is the flat order); a
compressed or linear one is its slices one after the other. The level of
detail is the flat texture's (from the first two coordinates' change
across a pixel), and each level is half as deep as the one before (one
slice at least). The backend keeps a volume as a layered flat image (a
layer a slice of level 0; each later level fills as many layers as it is
deep) and its shader fetches and weighs the eight texels in the same
order and steps (`port_level3_ids`), with each stage's depth and third
address mode in the uniforms (vectors 48 and 49: the block grew from 48
to 50 vectors, the slot from 768 to 1,024 bytes). A volume on a stage
whose mode reads a flat texture is read as its first slice (in a
swizzled volume, the slice's texels in the volume's order); a flat
texture on a stage whose mode reads a volume is a volume one slice deep.

A flat texture on a stage whose mode reads a cube map is read as every
face of it: the faces lie no bytes apart, so the face the direction
chooses and the place on it are read from the one texture, in both
paths (the backend makes a cube image of six copies). Before round 343
both were counted and not read (the stage's texel 0).

Since round 344 a volume on a stage whose mode reads a cube map, the
last mix of kinds left, is read by the two rules together: its first
slice (in a swizzled volume, the slice's texels in the volume's order),
as every face, each level's first slice for the levels. A choice: the
game's code shows no value for it, and the whole game's runs into the
second level met none (the notes' line counts them). Before, it was
counted and not read. The backend makes a cube image of six copies of
the slice, keyed apart from the same volume read as a volume.

`pixel_test.cpp`'s seventh frame checks them: a flat texture on a cube
stage read at the +x face's and the -z face's places; a swizzled 4 x 4 x
4 volume through the point filter at five places (one over q = 2), the
linear filter half-way between two slices, the third address mode
clamping, wrapping, mirroring and giving the border colour; a volume on
a flat stage (its first slice) and a flat texture on a volume stage; a
volume on a cube stage at the same two places as the flat texture
(slice 0's texels; round 344); an 8 x 8 x 8 volume's levels at half a texel, 2 and 4 texels a pixel. Each
is the test's own copy in every run, the backend's frame too, with no
draw left to the software path. In the whole game's first 330 s (the
title and the menus) no volume and no flat texture on a cube stage is
read.

### The stipple pattern: which bit goes with which pixel (lane 2's round 259)

The game fades an object in or out with a pattern of holes, not with a
blend: it turns the stipple state on and hands the device a pattern of 32
words. The device kept the pattern and nothing read it, so a fading
object was drawn whole. On map C 101,177 of 351,123 draws had the state
on, 322 of them with a pattern that has a hole (round 258's count).

**The rule, for both paths.** Take the pixel's column and row on the
target (0, 0 is the first pixel of the target's first row in memory),
whatever triangle, draw or viewport it is in:

| | |
| --- | --- |
| the word | `pattern[row % 32]` |
| the bit in it | `31 - column % 32` (bit 31, the highest, is column 0) |
| the bit is 1 | the pixel is drawn |
| the bit is 0 | a hole: nothing is written, no colour, depth or stencil |

In a shader: `(pattern[row & 31] << (column & 31)) & 0x80000000u` is not
0 where the pixel is drawn. The software path leaves a hole out before the
alpha, stencil and depth tests, so a hole does no stencil operation and is
not counted by a visibility test. With the state off, with no pattern, or
with a pattern of ones alone, every pixel is drawn; the game leaves the
state on with the full pattern most of the time, so test for that first.
The pattern is the one set when the draw is made, not when a queue
reaches it.

**How this is known, and what is not.**

- *From the game's code: the words are rows, a 1 is a drawn pixel.*
  `function_1c1b0` fills 17 patterns, for 0 to 16 pixels of each four by
  four, and numbers a pixel's bit `row * 32 + x`: 32 bits, one word, a
  row. `function_1c290` picks one by the opacity times 16, and opacity 1
  gives the pattern of ones, so a 1 is drawn.
- *Not from the game's code: at which end of the word column 0 is.* The
  game counts x from bit 0, but its patterns repeat every four columns
  and it never says which side x starts from.
- *From public open-source drivers: the highest bit is the leftmost
  column.* The drivers' shared convention is bit 31 for the leftmost
  pixel, and the driver for the chips closest to this one that sets such a
  pattern hands the 32 words on as they are. A driver for a later family
  turns the four bytes round first, which puts column 0 at bit 7. For a
  pattern that repeats every four columns both say the same: bit
  `3 - column % 4` of any four.
- *No help from a public emulator of the console:* its list of registers,
  its handling of them and its pixel shaders do not name the pattern.
- *What a wrong end would look like:* little. Except for the patterns of
  11, 12 and 13 pixels in 16, each of the game's patterns mirrored is the
  same pattern moved by some pixels, so the holes would move, and not
  change their shape or number.
- *Not checked on a console.* Neither is that rows count from the target's
  first row, which is taken from the target's own order in memory, nor
  whether the hardware applies the pattern to points and lines: here it
  goes to every triangle the stage gets, theirs too, and no draw of points
  or lines with a hole was looked for.

`port/speed/host/stipple_test.c` holds the software path to the rule, bit
by bit. Until the backend reads the pattern too, the two paths differ on
the draws with a hole, and a check of one against the other shows those.

## Draws from vertex streams

Since round 336. The game draws its decals, model parts and lists
(unknown_01cf50.cpp, unknown_03bcb0.cpp, unknown_03f2b0.cpp,
unknown_224fd0.cpp) from vertex buffers: function_1c620 keeps, per
stream, the buffer word, the stride and the offset in s_shader_cache,
and function_1c710 passes them with the attribute table to the
stream-input call. The buffer word is a resource header whose data word
is the vertices' physical address (function_43890 makes such a header,
function_439d0 reads the vertices at the data word `| 0x80000000`).
The plain stream draw reads the vertices from a first one,
the indexed stream draw through the 16-bit indices the game
passes (plus the set-indices call's base, 0 at its one call); each
register the attribute table gives parts is read from its stream at the
vertex's place (the types the inline array has), the others keep the
values the vertex-data calls gave them, and the primitive goes through
the vertex stage and the rasteriser as an immediate one. A draw whose
buffer word or data cannot be the game's memory is counted and not
drawn. `draw_test.cpp`'s seventh frame draws a quad list from a first
vertex, a strip and a list through indices, one with its colour from a
second stream at an offset.

**Seen in the whole-game run, round 336** (lane 7's run with the maps,
headless, 30 seconds): the loading text in the game's font, then the
title screen (its logo, "PRESS START TO CONTINUE" and the rippled lines
in the game's own pictures) from about frame 135, with the title's 3D
scene behind it drawn from vertex streams. At the round's end, by frame
147: 2,606 stream draws and 1,525,446 vertices read from the streams
(none the device could not read, every attribute type known), 429,974
triangles, 29.2 million pixels through the pixel stage, 7.5 million kept
out by the depth test, 100,340 triangles cut at the near plane. The
software pixel stage makes a title frame take a few tenths of a second
to seconds.

## The visibility tests

Since round 340 the device counts the pixels of the game's visibility
tests, in both paths (`graphics_visibility.c`).

What the game's code shows. function_20bb0 (unknown_020560.cpp) runs one
test per slot of its table (511 slots, visibility_slot.h): for a slot to
be tested it first reads the slot's last result if its bit is set
(the device's visibility-result call, going on only on S_OK), writes
method 0x17c8 with two words, 1 and 1, into the push buffer itself (from
the device's push-space call, asking for half a segment and a segment, when the pointer has
reached the limit), calls the slot's draw, keeps what the draw returns
(the pixels it covers, at most 65535 kept) and ends the test with
the device's end-visibility call (test slot * 3 + frame % 3), keeping the slot's
bit only on S_OK. Its callers: function_2dd30 (the lens flares, before
the world's effects; function_2e540 draws a screen square of the flare's
size with no colour or depth write, the depth on w, less or equal) and
function_3c270 (one test; function_3bf20 draws a quad over the view with
the stencil on, always, replace, and returns 0x4b000: 640 x 480).
function_020770 reads each tested slot's result two frames later and
divides the pixels by what the draw covered: the visible fraction, kept
within 0 and 1, then 0 to 255 in the slot (the flare's brightness, eased
in or out by the flare's flags).

What the device does:

- Method 0x17c8 with 1 clears the count and starts a new one (a serial
  number one more each time); 0x17cc with a word not 0 turns counting on
  (graphics_draw.c's push reader runs both, in order with the calls).
- Every draw while counting is on adds the pixels that pass its tests
  (the stencil, the depth with its clip planes, the alpha test; written
  or not, as the colour write mask says): the software rasteriser's
  pixels at once (port_raster's count), and on the backend one occlusion
  query around each pass the draw records (reset before the pass, with
  the precise bit where the host device has the exact count), read when
  the host device finishes its commands. A query counts the samples that
  pass the depth and stencil tests and that the fragment shader did not
  discard (its alpha test and depth clip planes), the same pixels.
- The end call takes the count so far as the test's result and stops
  counting; the backend's queries still out are added to the test when
  read. A result read while the test waits for a query makes the host
  device finish first, so every result is ready (since round 372 the
  test's own commands alone, not everything it was given).
- With the check (`HALO2_PORT_GRAPHICS_CHECK`) every draw is the software
  path's too: each result read compares the two counts, and the notes
  say how many differed and by how much at most.
- Since round 369, while the software path alone draws, a test's draw is
  left in lane 2's queue like any other draw (the device says so at each
  test's clear) and answers no count at once: the test notes one more
  count out. The counts of the draws that are drawn by then are taken at
  the next test's clear and whenever a test with counts out is ended
  over or read; each goes to the count still running or, through a ring
  of the last 2048 serials, to the test that took it. A result read
  while its test has a count out waits for that test's last draw alone,
  not for every queued draw; the game reads a result two frames after
  its test, so that wait is rare. With the backend on, or its check, a
  test's draw is drawn at once as before (the backend's queries are its
  counts).
- Since round 371 a test of a frame left out
  (`HALO2_PORT_DRAW_FRAMES`) answers the last count known for its slot
  (since round 379 the water's test one pixel where that is 0), and while frames are left out, or with `HALO2_PORT_VISIBILITY_WAIT=0`,
  no read waits: a count not there yet is answered with the slot's last
  known one. A count that comes after its index has gone to a later test
  still becomes the slot's.
- Since round 372 a read on the backend takes first what the host device
  has finished by then. If one of the test's queries is still out, the
  submission that holds it is waited for alone, and only a query still
  being recorded (a read in the test's own frame) has everything given
  and finished. The game reads two frames after its test, when at most
  one submission is still out, so its reads mostly wait for nothing. The
  query pool is a ring for this: its places are taken again as their
  results are read, where the whole pool was taken again only after a wait
  for everything.
- The software rasteriser used to return at once for a draw that writes
  no colour; now such a draw runs its stencil and depth tests and writes
  (function_3bf20's stencil replace, a depth pass), and counts while a
  test counts, as the backend always did.
- `HALO2_PORT_VISIBILITY_LOG` names a file for a line per test ended and
  per result read (the frames presented, the index, the serial, the
  pixels, the software path's count, the queries still out), written at
  once: a run that stops at a fault keeps every line before it.

The test: `pixel_test.cpp`'s sixth frame, after its depth scene, makes two
tests as function_20bb0 does (its push words, the draw, the end call):
function_2e540's square at w 3000 over 320 x 240 pixels, which every
depth passes but the w 2000 quad's (60,800 pixels), and function_3bf20's
states with a square at w 3500 on the w 4000 quad, partly behind the
w 2000 one (2,800 pixels); then a draw after the end; the results read in
the other order. Both results are exact in every run (headless, one
thread, Vulkan, Vulkan with the check), no pixel or depth word changes,
the backend's queries are all read, and test.py checks the log.

In the whole game (330 s with the menu script, plain Vulkan) the title
and menus make no test; the first level's last frames before the stop
at its first physics step (src/unknown_31c100.cpp) end two or three
tests, one a frame (indices 0, 1 and 2: the first slot's three), and
read at most one result (three runs: 3 and 1, 3 and 1, 2 and 0), all of
0 pixels: no draw reached the device between the clear and the end call
(the slot's draw drew nothing in those frames). The
0x17c8 words are no longer passed over anywhere in the run.

## What the game writes into the push buffer itself

Besides its calls, the game writes words into the push buffer directly in
five functions; everything else it sends through calls. A drawing backend
has to read these words, in order with the calls around them: the debug
lines begin with the device's begin call (from function_1ee60) and end
with a word the game writes itself (function_1ef70), so the device never
sees the matching end call for them.

Each block is a header word followed by its data words. In the header,
bits 0 and 1 are clear, bits 2 to 12 give the method's address, bits 13 to
15 the subchannel (always 0 here), bits 18 to 28 the number of data words,
and bit 30 says that every data word goes to the same method (without it,
the data words go to that method and the ones after it, 4 bytes apart).
The meaning of each method below follows the public, open-source
descriptions of the console's graphics unit (its 3D class's registers),
said in this file's own words, and agrees with what the game's code does
around the words.

| Writer (file) | Its space | Method, data words | What the words do | Callers (when) |
| --- | --- | --- | --- | --- |
| function_1ef70 (unknown_020560.cpp) | `MakeSpace` when the pointer has reached the limit | 0x17fc, 1: 0 | begin/end with 0: ends the primitive (a line list or strip begun by function_1ee60 through the begin call) | function_1ee60 when the primitive kind changes, function_1ee50, the end of function_1ed70: debug lines |
| function_1ed70 (unknown_020560.cpp) | `MakeSpace` at the limit | 0x1964, 1: a packed colour with red and blue swapped | vertex input 9 as four unsigned bytes (the four-byte inputs are 4 bytes apart from 0x1940); the points follow as two-short vertex-data calls on input 0 | function_235d69: a screen rectangle's outline (5 points, a closed line strip) |
| function_20bb0, the visibility tests (unknown_020560.cpp) | `MakeRequestedSpace` (half a segment, a segment) at the limit | 0x17c8, 2: 1, 1 | the first word clears the pixel-count report, the second (0x17cc) turns pixel counting on; then the test's own draw and the call that ends the visibility test | function_3c270, function_2dd30: per visibility query (the test's pixel count becomes the game's visible fraction; function_2df00 calls function_20bb0 to draw alone, with no test and no words); run since round 340 ("The visibility tests") |
| function_4b220 (unknown_01cf50.cpp) | `BeginPush(words + 5)`, every time | 0x17fc, 1: the primitive; 0x1818 same-method, n: the vertices; 0x17fc, 1: 0 | begin a primitive (g_43fdc0 maps the game's kinds 0 to 4 to 1, 2, 5, 8, 6: points, lines, triangles, quads, a triangle strip), the vertices inline (fewer than 2048 words, filled by the caller's callback), end | function_35b00 (each queued immediate draw), and a 20-vertex quad draw in unknown_01cf50.cpp |
| function_23ed30 (unknown_23d970.cpp), through function_015d00 | function_015d00, 0x2e words: at the pointer while pointer + 47 words < limit + 0x80 words, else `MakeRequestedSpace` | 0x1a00 + 16 x input, 4: four floats (five inputs); 0x1880 + 8 x input, 2: two floats (two inputs); 0x1940 + 4 x input, 1: a colour; 0x17fc, 1: 8; 0x1818 same-method, 8; 0x17fc, 1: 0 | eight vertex inputs (the inputs g_470a3c to g_470a58 name) set to constants for the whole quad (two points, sizes, a colour, three four-float vectors), then one quad of four vertices whose only own data are the corners (0,0), (1,0), (1,1), (0,1) as pairs of 16-bit values, each with a zero word; the vertex program places the quad | function_157020 (unknown_156b60.cpp, effects) and the sprite drawing in unknown_224550.cpp: one quad per sprite |

So a backend needs five kinds of word from the push buffer: begin/end, the
inline vertex array, the constant vertex inputs (four floats, two floats,
four bytes) and the pixel-count report pair.

**Run since round 335:** the device reads these words itself
(`port_push_run`, graphics_draw.c). Whenever it gets control (a space
request, `EndPush`, `Swap`, a clear, a render target, viewport, render
state, constant or program call, `Begin`) it runs the words written
since it last looked, up to the push pointer, and after each space
request it goes on from the room it handed out. Begin/end, the inline
array and the three vertex-data forms are run through the vertex stage
and drawn as the immediate calls are; the pixel-count pair clears and
switches the visibility tests' count (since round 340), and any other
method is counted as passed over (the notes say so once). An inline
array's vertex is laid out by the attribute table the game passes with
its program (function_1c330's: 16 entries of 16 bytes, the format word
third, function_35790's codes: the type in the low four bits, 2 a float,
0 a colour word, 4 bytes in order, 1 and 5 shorts, 6 three packed
parts, the count above it): the registers that have parts, in register
order, each a whole number of words, as the public descriptions of the
graphics unit give it. `draw_test.cpp`'s sixth frame writes the words as
function_4b220, function_23ed30 and function_1ef70 do.

**Seen per frame, round 336:** the title screen's frames write push
words of their own (206,916 words read by frame 155, none passed over;
which of the five writers wrote them was not recorded).

**Seen per frame, round 335:** with the maps the run reaches the loading
screen (with a diagnostic stand-in past function_35790, which stops the
plain run: see the report), 135 frames: the game draws its loading text
with the immediate calls (2,564 primitives by frame 120), and writes no
push words of its own yet (0 read). Round 334's count:

**Seen per frame:** in the frames lane 7's whole-game run reaches (no map
loaded: the game's own files are not there), the game writes none of
these: 0 words in 1,788 frames at 60 a second (and 0 in 128,932 frames
before Swap kept the pace). None of the five writers runs without a map
(no effects, sprites, visibility tests or debug drawing). The recorder below counts
them as soon as a run gets that far.

### The push recorder

`graphics_record.c` records these words when `HALO2_PORT_PUSH_RECORD`
names a file. While it records, every pointer the device hands out sits
0x80 words above the buffer's start and the limit at the start, so every
space check of the game's fails and asks the device (function_015d00's
check included): each block the game writes follows a request whose
return address is in the function that wrote it. The block is read at
the next request, at each presented frame and when the device goes. The
file is a table, rewritten at most once a second and when the device goes:
one row per writer (a code address in the running image; the image's
symbols name the function, for example with `addr2line -f -e
image-run.elf`), method, subchannel and same-method flag, with the data
word counts seen, how many times, in how many frames and at most how many
in one frame, and for one-word methods the small values seen (a bit per
value below 32: the primitives). Words that are not a method header the
game writes are counted, not read.

## What a headless device cannot give

- Pixels beyond what is drawn so far: texture modes other than those
  above (since round 343 volumes, a flat texture where a mode reads a
  cube map, points and lines are drawn, and since round 344 a volume
  where a mode reads a cube map); 32-bit targets only, linear ones and
  since round 346 swizzled ones (by the software path, in rows; since
  round 348 by the backend too, on an image in rows). Since
  round 344 the backend's shaders read the depth texture through the
  shadow compare, and since round 346 it draws the shadow map's own draws
  (render mode 10) in the depth buffer's pass alone. The software pixel stage is slow: with one thread the title's
  3D scene took 3 to 4 s a frame on the host (155 frames presented in
  the first 75 s, 55 million pixels through the pixel stage); with the
  drawing threads (8) close to a second (217 frames and 238 million
  pixels in the same 75 s).
  With the Vulkan backend every pixel stage draw is the host device's.
- A window of its own: since round 350 each presented frame goes to the
  port's window (`port/window`) when `HALO2_PORT_WINDOW` is 1, as the
  frame file has it (the back buffer's memory on the headless device; on
  the Vulkan backend the image read back, a wait for the host device at
  every frame while the window is on), and to a file
  (`HALO2_PORT_FRAME_FILE`) when one is named. The backend draws into
  images of its own and presents nothing to a display itself.
- The `0xf0000000` view needs the addresses 0xf3145000 to 0xf4000000 free
  when the program starts. When something else took them, the runtime
  starts the program again (above); when no start helps it says what sits
  there, and the game's first call for its memory ends the program with
  status 2.
- The palette header call gets the palette's address with bit 31 cleared
  (function_015b70); a map's palettes above 2 GB in the host process would
  not be found again at `| 0x80000000`. The device itself never reads them.

### Lane 2's calls in the queue's order, the corners from their steps and the texture table's hint (round 364)

Round 364 first fixed what the relay asked of this README after port
pull request 22 (the queue on unless `HALO2_PORT_RASTER_QUEUE=0` since
lane 2's round 247, and the band pipeline's switches, in the section on
round 354) and declared in `graphics.h` the four pixel-stage calls
`graphics_raster.c` had declared itself. It then took lane 2's eight held
changes, the wait for memory the game hands on first, and cut two costs
of the Vulkan backend's record of a draw on the main thread on map C.

**Lane 2's held changes (its round 250).** Lane 2's round 250 (on its
branch then; on main with this round since port pull request 23) writes in `graphics_raster.c` a clear, a
copy of a target and a wait for the queued draws on one memory alone,
each taken in the draw queue's order, and a triangle's three corners'
steps in one call; the calls belong in this device's files, and lane 2
held them as eight changes, made against main. All eight are in, as
lane 2 wrote them:
- the wait when the game hands memory on (the runtime's page-protection
  call): the device's hook is registered on both paths, before the
  backend's test (it was registered only with the backend on), and waits
  for the queued software draws and clears on that memory (whole pages,
  by the device's own address for it) before the backend drops its
  images there. Without it a queued draw or clear could write a surface
  in memory its new user has already written;
- the declarations in `graphics.h`;
- the three corners' steps in one call (the rounding mode read once for
  the six numbers);
- the software clear handed to the queue (`port_raster_clear`): each
  band of rows sets its own rows between the draws queued before the
  clear and after it, so the device's thread no longer waits for every
  queued draw at a clear in the middle of a frame;
- the busy test of a texture's or a surface's own memory waits only for
  the queued draws and clears that read or write it
  (`port_raster_wait_memory`); a test of everything waits for all;
- the present in the queue's order: no wait at the top of the present.
  The frame file waits when it takes a frame; on the software path the
  window gets a copy of the frame made in the queue's order
  (`port_raster_copy`) and shows it at the next present, a frame behind
  the present as on the Vulkan path. Lane 2 offered the other way too
  (the window kept on the present's own frame with a wait at the top of
  the window's software branch); this round keeps lane 2's, so the
  presenting thread waits for nothing with the window on, and both paths
  show the window a frame behind. One addition: a copy of the same slot
  still queued (no hand-over came between: the window was off or not open
  at the frame after it) is waited for and dropped before its buffer is
  used again;
- `device_test.cpp` locks the back buffer before it reads a clear's
  pixels, as the game does (the clear may still be queued);
- `test.py`'s two expectations: no wait at the tops of the presents, and
  the software path's window a frame behind where lane 2's copy is there.

**Stand-ins until lane 2's round 250 was on main (taken out in round
365).** Main's `graphics_raster.c` had none of the four new calls nor
the three-corner one then, so `graphics_target.c` gave weak definitions
of them, as it did for `port_raster_finish` in round 354: no clear and no copy queued (0: the
device waits and clears, or reads the memory, itself, as before), the one
memory's wait a wait for every queued draw, and the corners' steps six
calls of `port_raster_snap`. The link takes lane 2's strong definitions
once both are there: in the whole-game roots built with lane 2's files
the clears were queued (4,673 in run s1 below) and the one memory's
waits made (425,242).

**`draw_test.cpp`'s fourth frame.** With the present's wait gone, only
the frame file's own wait puts the queued draws into the frame it takes.
No test showed that wait missing at first: every frame test read the
back buffer (which waits) right before each present. The fourth frame of
`draw_test.cpp`, the frame file's, is now presented straight after its
draws and read after the present through the front buffer (its two
checks are one: draw_test has 32 where it had 33).

**Faults put into scratch copies.** Each went into a fresh copy of
`port/` with lane 2's round 250 files, and the graphics test was run
there:

| Fault | Result |
| --- | --- |
| the hook registered only with the backend on (the handed-on change undone) | caught, 9 failing lines |
| `device_test.cpp` reads the cleared pixels with no lock | caught, 2 failing lines |
| the hook on both paths but no wait in it | caught, 9 failing lines |
| the frame file takes its frame with no wait | not caught in the first run; caught in the second (frame_test's frame file off the frame's path, frame 48 not held): it depends on timing |
| the busy test of its own memory waits for nothing | caught, 7 failing lines |
| a corner from its step without the half pixel back | caught, 610 failing lines |
| the hinted texture taken with no test of its key | caught: the pixel test stops in every Vulkan run |

**Where the main thread's time goes on map C (Vulkan).** A sampled run
(lane 2's sampler, every 2 ms of processor time) on map C, 600 to 1,190
s, with seven other runs on the host: the main thread took about 51 ms
of processor time a frame. By function: the vertex stage's four-lane
runner 22.7%, the kernel's entry (the clock reads of the frame's parts,
which a measuring run asks for, and the futexes) 11.5%, the backend's
record of a draw (`port_vulkan_pixel_draw` with what it takes in line)
9.1%, the C library's copies and compares 5.0%, the vertex streams'
reads 4.6%, the allocator about 4.6%, lane 2's triangle planes and
levels of detail (`port_triangle_lod_planes` 3.1%, `port_pixel_lods`
2.8%, `port_triangle_texture_planes` 1.7%) and the triangles' assembly
2.9%. The record and memory parts of the frame's times: record 26 to 45
ms a frame of wall time (35 to 45 with eight runs on the host), memory
0.07 to 0.12 ms; the record's processor time is about 12 ms a frame,
the rest of its wall time the host's other work. In the record of a
draw the largest lines were the corners' places put on the rasteriser's
step (each a call of the C library's `lrintf`), the level-of-detail
planes cleared and copied for each triangle, and the texture table's
search.

**The corners from their steps.** A triangle weighed through 1/w had
each corner's place rounded twice: once to its step for the
rasteriser's edges (`port_raster_snap_corners`, lane 2's) and once more
for the place the host device gets (`port_vk_on_step`: the same product,
the place less a half times the steps in a pixel, rounded by the same
rule, then back to a place). The place is now made from the step the
first rounding gave (`port_vk_from_step`): the same number, since the
step is the C library's rounding of the same product, or the SSE unit's
conversion only where both units round to the nearest, which gives the
same whole number; a place too far out comes back as it is, as before.
A scratch counter in a whole-game run (k1) worked every corner both
ways: 1,193,584,032 corners, 0 different. In two sampled runs side by
side the record of a draw fell from 10.2% of the main thread's samples
(and 0.4% in the library's rounding) to 9.1% (and none).

**The texture table's hint.** The backend found a texture's entry by
searching its table of 256 from the start at every stage of every draw,
each entry on cache lines of its own. A texture the game reads (not a
render target's image, not a snapshot) has one entry at most for its key:
an entry is made only after the search found none for the key, its key is
written once when it is made and stays until the entry is destroyed (an
image made again of four floats in its place takes the new key with it,
its format's bytes refused from then on), and a depth texture's image of
colours keeps no memory, where every texture searched for has some. So
the entry a hint names, where it is used and has the key, is the one the
search finds; the hint is taken from the search's answer, and the search
alone is made where the hint names nothing or another key (the entry
gone, or its slot given to another texture). The hints are 512 slots by
the texture's address. `HALO2_PORT_VULKAN_TEXTURE_HINT`: unset or `1`,
the hint; `0`, the search alone at every stage, as before round 364;
`check`, the search made as well wherever the hint names an entry, the
two answers compared, a difference counted and told on the standard
error. The frame file's notes have a line with the counts. In a whole-game
run with the check (h1, maps A to C, lane 2's round 250 files), 9,824,660
textures were found through the hint, each compared with the search's
answer: none different (128,073 more were searched for where the hint
named no entry or another key). A plain run (p4) found 9,848,715 through
the hint and searched 249,928 times. Sampled side by side with a run of
the corners' cut alone (p5), the table's lines in the record of a draw
fell from 515 samples (0.8% of the main thread's) to 78, and the record
of a draw from 8.7% of the main thread's samples to 8.3%.

**Lane 2's held changes on the software path.** Two whole-game runs of
the software path alone side by side, one with this tree's start and lane
2's round 250 files (s4), one with this round's device and the same files
(s5): the clear part fell from 38.1 to 14.5 ms a frame and the present's
from 1.0 to 0, the rasteriser's part rose from 51.2 to 62.5 ms (the
clears now drawn in its bands), and the frame from 125.5 to 115.6 ms (7.97
to 8.65 frames a second on map C). An earlier pair in a batch of eight
runs (s0, s3) showed no gain (5.45 and 5.13 frames a second): the host's
load moves such pairs by more than the change.

**The vertex streams' divisions four at a time.** A vertex read from the
streams turns an attribute's bytes (over 255), shorts (over 32767, or
plain) and packed parts (11, 11 and 10 bits over 1023, 1023 and 511)
into floats one division a part; those divisions were about half of
`port_stream_read_vertex`'s share of the main thread on map C. Each kind
now makes its parts whole numbers in the four lanes of an SSE register
(the conversion of a whole number this small is exact) and divides them
in one SSE division, whose every lane rounds as the single division does,
so the floats are the same; `port_stream_lanes_out` keeps the parts the
count names and leaves the others at 0 and 1 as before. The stream plan's
check (`HALO2_PORT_STREAM_PLAN=check`) compares every vertex with the
reads at every vertex, which keep the old divisions. In a whole-game run
with it (q1, lane 2's files) 334,041,214 vertices of 4,258,464 draws were
compared, none different. `draw_test.cpp`'s list now reads every other
kind of part too (step 37): before that, the test read only floats and
colour words, and two faults (the shorts over 32768; the third packed
part over 1023) passed it; with it both fail (6 vertices different).
Sampled side by side (p6 with the change, p7 without), the function fell
from 4.8% of the main thread's samples to 4.3%.

**The level-of-detail planes not cleared first: measured, left out.**
The record of each triangle clears its level-of-detail planes (220
bytes) before lane 2's `port_triangle_lod_planes` makes them; in run p4
that clear was the record's largest line (1.3% of the main thread's
samples). Where that call makes planes, both of its forms write every
number of them (the plane of 1/w and each of the four stages' three
planes of each coordinate, the same code on main and on lane 2's
branch), so a scratch change made the clear only where it makes none,
on the record's planes. Exact: a scratch counter in a whole-game run
(c2) made every triangle's planes both ways, 216,622,297 triangles
(213,320,542 with planes), none different. But it does not pay: sampled
side by side (p8 with it, p9 without), the record of a draw fell from
8.3% to 6.9% of the main thread's samples and lane 2's function rose
from 3.1% to 4.3%, the two together from 11.4% to 11.2%; the clear's
samples were the stores' wait, which the next stores into those lines
take on. Left out: no gain to measure, and the record would depend on
how lane 2's function fills its answer.

**Runs.** Lane 7's whole-game run on Linux (Vulkan on llvmpipe unless
said, 1,200 s, `--port-opt 3`, round 347's pad script), side by side in
batches from scratch roots: b0, the start's device with lane 2's round
250 files; e0, this round's device alone (the stand-ins); l0, this
round's device with lane 2's files; l1, l0 with the corners from their
steps; c1, l1 with a scratch corner counter; l2, l1 with the hint; l3,
l2 with the four-lane divisions; l4, l3 with the planes' scratch change
and a scratch planes counter; l5, l3 with the planes' scratch change. Every run went
to 1,200 s, reached map C, ended through exit, with no missing function
or global. Map C, 600 to 1,190 s (frames a second and the main thread's
processor time a frame; the host's load differed from batch to batch, so
compare only within one):

| Batch | Run | Root, setting | Frames a second | Main thread a frame | Result |
| --- | --- | --- | --- | --- | --- |
| 1 (8 runs) | v0 | b0 | 3.94 | 48.2 ms | |
| | f1 | e0 (the stand-ins) | 3.89 | 50.4 ms | |
| | v1 | l0 | 3.29 | 58.7 ms | |
| | p1 | l0, sampled | 3.99 | 53.1 ms | the profile above |
| | s0 | b0, software | 5.45 | 55.4 ms | |
| | s3 | l0, software | 5.13 | 61.2 ms | clear 58 to 25 ms a frame, rasteriser 80 to 109 |
| | w1 | l0, software, the window on the dummy driver | 5.70 | 58.3 ms | 7,200 frames shown, none not drawn |
| | s1 | l0, software, the queue's and the pipe's checks | 0.37 | - | 1,127,353 and 739,986 stages compared, none changed |
| 2 (6 runs) | p3 | l0, sampled | 5.96 | 47.5 ms | record of a draw 10.2% and 0.4% in `lrintf` |
| | p2 | l1, sampled | 5.27 | 56.5 ms | 9.1% and none |
| | v3 | l0 | 5.46 | 53.4 ms | |
| | v2 | l1 | 5.92 | 46.1 ms | |
| | k1 | c1, the corner counter | 5.27 | 58.1 ms | 1,193,584,032 corners, none different |
| | x1 | l1, the check | 1.07 | - | 2,570 frames and 2,292 depth buffers checked, none different (880 frames one step apart in a byte in a few pixels, the check's close calls) |
| 3 (5 runs) | p5 | l1, sampled | 5.10 | 45.9 ms | record of a draw 8.7%, the table's search 515 samples |
| | p4 | l2, sampled | 4.98 | 44.9 ms | 8.3%, 78 |
| | h1 | l2, the hint's check | 4.94 | 45.9 ms | 9,824,660 compared, none different |
| | s4 | b0, software | 7.97 | 51.9 ms | a frame 125.5 ms, clear 38.1 |
| | s5 | l2, software | 8.65 | 48.6 ms | a frame 115.6 ms, clear 14.5 |
| 4 (5 runs) | p7 | l2, sampled | 5.85 | 51.5 ms | the stream reads 4.8% |
| | p6 | l3, sampled | 6.22 | 46.1 ms | 4.3% |
| | q1 | l3, the stream plan's check | 6.34 | 49.2 ms | 334,041,214 vertices, none different |
| | v5 | l2 | 6.24 | 47.3 ms | |
| | v4 | l3 | 6.32 | 48.0 ms | |
| 5 (5 runs) | p9 | l3, sampled | 6.27 | 44.5 ms | record of a draw 8.3%, lane 2's planes 3.1% |
| | p8 | l5, sampled | 6.17 | 45.4 ms | 6.9%, 4.3% |
| | c2 | l4, the planes counter | 5.76 | 49.7 ms | 216,622,297 triangles, none different |
| | x2 | l5, the check | 1.20 | - | 2,657 frames and 2,395 depth buffers checked, none different (966 one step apart in a few pixels) |
| | s6 | l5, software | 11.82 | 47.5 ms | a frame 84.6 ms, clear 9.9 |

**What is left on the main thread (Vulkan, map C).** The four-lane
vertex runner (`port_program_run_four`, about 22%); the kernel's entry
(11 to 12%: the system calls, among them the frame parts' clock reads a
measuring run asks for); the C library's copies (about 5%) and the
allocator (about 4%), whose callers the sampler does not name; lane 2's
triangle planes, assembly and levels of detail (about 11% together); the
record of a draw (8 to 9%, its largest lines now the triangle loop and
the planes' copy).

### The stand-ins taken out, the descriptor sets and the state commands kept, the window's answer only with a window and the vertex stage in blocks (round 365)

Lane 2's round 250 reached main together with round 364 (port pull
request 23): main's `graphics_raster.c` defines the five calls round 364
gave weak stand-ins and `port_raster_finish`, which round 354 gave one.
Round 365 took the six weak definitions out of `graphics_target.c`
(`port_raster_wait`, the device's own wait, stays), measured the software
path's clear and present again with both rounds in, counted the main
thread's system calls on map C on Vulkan, and cut four costs of the main
thread there, each exact.

**The stand-ins taken out.** Without them the graphics test passes every
check as before, with the same drawn checksums. Lane 7's link of a tree of
this round's device and main's other files: 1,828 files built, the 73
port sources built, the host link with no name left undefined and no
platform name to implement; the Windows link (the import libraries made
from the runtime DLLs' lists of names, nothing run) with no name missing
from either C runtime and one name defined twice (a network class's table
of calls, in a port file and a game file; the port's kept; none of the
device's); and a 30-second run from the link, 645 frames with no missing
function, still going at its end. The same with the round's final device
is in the report.

**The software path's clear and present with both rounds in.** Map C, 600
to 1,190 s, the frame's parts (wall time, ms a frame): s0 (this round's
start, the stand-ins out) a frame 123.4, the clear 16.0, the present
0.00, the rasteriser 62.9, the vertex stage 21.1; s1 (the round's final
device) a frame 141.7, the clear 17.3, the present 0.00, the rasteriser
80.4, the vertex stage 19.5 (the two in batches with different loads on
the host). Round 364 had, with the stand-ins' device and lane 2's files
(s4), the clear at 38.1 and the present at 1.0, and with lane 2's calls
linked (s5) 14.5 and 0: so with both on main the present's own part
stays at nothing and the clear's at 16 to 17 ms a frame, with the clears
drawn in the rasteriser's bands.

**The main thread's system calls on map C (Vulkan).** A sampled run of
the round's start (p0) gave the kernel's entry 11.3% of the main thread's
samples, the second largest share after the vertex stage's four-lane
runner (25.2%). A scratch counter, preloaded into a whole-game run and
not kept, counted each system call and each clock read by its number and
by its caller in the image, with the processor's cycles across it. Run y0
(the start), map C, 600 to 1,141 s (2,830 frames):
- 634 maps of a page and 634 unmaps a frame (1,794,528 and 1,795,319),
  every one from the host device's making of the pixel stage's
  descriptor set at a draw and from the pool's reset that freed them:
  5.8e10 cycles, about 19 s of the main thread's about 136 s of processor
  time in the span (about 14%). The host device (llvmpipe) maps memory of
  its own for each set it makes and unmaps it when the set goes;
- 6,787 clock reads a frame, from the window's answer within a long
  frame, which the device asked for at every draw and every run of the
  game's own push words (round 363) and which reads the clock and takes
  the window's lock before it finds there is no window: 3.4e9 cycles,
  about 1%;
- 150 a frame each of a read of the process's own memory and of the
  process's number, from the runtime's SSE fix-ups (below).

**The descriptor sets kept.** A uniform slot's descriptor set is made the
first time the slot is used and kept (`port_vk_slot_sets`, one for each
uniform slot of each part), and written again whenever the slot is used
again, where a set was made at every draw and each part's pool reset when
its commands were done. A slot is used again only once the host device
has finished the commands that read it before: a part's slots are taken
from the start after its command buffer's fence, or after the wait for
everything, the same points at which the pool was reset. The two
buffers' descriptors of a slot never change (the slot's own place in the
uniform buffer, the part's corners), so they are written when the set is
made alone; the textures and the attachments a draw reads are written at
every draw. A binding a draw does not write keeps what an earlier draw
wrote, and no shader reads one: a shape's shader declares samplers for
the stages it reads alone, and the attachments are written for every
shape that reads them (as with a new set, whose bindings the draw does
not write were never read either). `HALO2_PORT_VULKAN_SETS_KEPT`: unset
or `1`, so; `0`, a set made at every draw and the pools reset, as before.
The frame file's notes count the sets made, the kept sets taken again and
the pools' resets. In the whole-game runs: v1 made 4,096 sets and took
them again 2,769,974 times with no reset; v2, with the switch at 0, made
2,593,815 and reset the pools 8,060 times. In y1 (the counter, the final
device) no page was mapped or unmapped on the main thread in the span.
The check's run (x1: the backend's frames against the software path's
at each frame) checked 2,093 frames and 1,745 depth buffers, none
different (411 frames one step apart in a byte in a few pixels, the
check's close calls), and 1,586 images of swizzled targets, none
different. `pixel_test.cpp` runs with the switch at 0 too (step 38): the
same frames, drawn checksums and depth words.

**The window's answer only with a window.** The draws and the push runs
now ask through `port_target_window_answer`, which calls the window only
while the window was wanted at the last present (`port_window_wanted`,
read there at every present, and at the first call before any present).
A window that is not wanted at a present (off, failed or closed) answers
nothing until the next present, where the window opens if it opens at
all, so the calls left out between would each have returned at once. The
frame tests count the calls made and left out: the window's runs make
some and leave none out (frame_test 2,486, draw_test 1,165, pixel_test
3,863 in one run), every other run makes none. In y1 none of the main thread's
clock reads was the window's (6,787 a frame in y0).

**The vertex stage in blocks of up to 16.** A draw from the vertex
streams gathered four vertices for the four-lane runner, which took each
step out of the program (what it reads, its constant, its writes and
masks, the fog and size outputs) for those four alone; in the sampled run
of the start, the runner's lines that read the step and not the vertices
were about 4% of the main thread's samples. A draw now gathers up to 16
vertices (`PORT_PROGRAM_BLOCK`) and `port_program_run_block` runs them as
up to four groups of four: each step is taken out of the program once for
the block and then run on each group in turn, each group with its own
temporaries, inputs, outputs and address register, and every lane the
same operations in the same order as in the four-lane run (an indexed
constant is gathered for each group from its own address register). A
draw with fewer than 16 vertices (and four or more: a draw of fewer
runs one at a time, as before) takes its count rounded down to a multiple
of four as its block. `HALO2_PORT_VERTEX_BLOCK`: unset, 16; a number,
that many vertices a block (rounded down to a multiple of four, from 4
to 16); `0`, one group of four, as before. The
vertex plan's check (`HALO2_PORT_VERTEX_PLAN=check`) compares every
vertex of a block with the words' interpreter. Exact:
- `host/program_test.c` (step 38): random programs in blocks of 1 to 16
  vertices, 67,598 vertices in 27,919 runs, each compared with the
  words' interpreter by the check (135,196 compares) and with the same
  vertices run four at a time, bit for bit: none different;
- a whole-game run with the vertex plan's check (q1, maps A to C):
  266,342,971 vertices compared with the words' interpreter, none
  different;
- the check's run (x1) above, with the blocks on.

**Larger blocks measured, left out.** A scratch build with room for 64
vertices a block ran blocks of 16, 32 and 64 side by side (batch 3
below): 16 was the fastest (the main thread 39.7 ms of processor time a
frame against 45.6 and 47.0; sampled, the runner 9.3 ms a frame against
14.7 and 12.9), probably because a larger block's registers (3 KB a
group of four) no longer stay in the first level of the cache through a
step. The vertex plan's check with blocks of
64 (q64) compared 306,948,497 vertices with the words' interpreter, none
different. The device keeps room for 16 (`PORT_PROGRAM_BLOCK`), and the
switch takes a number up to it.

**The three cuts measured.** Sampled side by side in one batch (every 2
ms of processor time; p1 the final device, p2 the same with the blocks
and the kept sets off): the main thread's samples came to 47.8 ms of
processor time a frame in p1 and 67.3 ms in p2; the vertex runner 12.8 ms against 18.1
(26.7% and 26.9% of the samples), the kernel's entry 1.2 ms against 6.8
(2.5% and 10.2%), the host device's own code on the main thread 1.5 ms
against 2.7, the C library's 4.3 ms against 7.4, the record of a draw 4.2
ms against 5.3. The frame's parts in the unsampled pair (v1 and v2, wall
time): the record of the draws 23.0 against 38.9 ms a frame, the vertex
stage 24.0 against 27.2, the frame 262 against 282.

**The state commands kept.** The host device (llvmpipe) keeps each
command recorded into a command buffer as an entry of memory of its own,
taken from the C library's allocator on the recording thread and given
back when the buffer is begun again; the record of a draw recorded about
a dozen at every draw, seven of them state: the pipeline, the viewport,
the scissor, the blend colour and the stencil's compare mask, write mask
and reference. A draw now records only those that change what its
command buffer holds (`port_vk_kept_state`). State set in a command
buffer stays until it is set again, render passes included; every
pipeline here takes the viewport and the scissor as set per draw, so
those stay across pipelines, and the blend colour and the stencil's are
recorded again after every pipeline bound (some pipelines take them as
fixed, which leaves them unset for the next). The record forgets what it
holds when a command buffer is begun and wherever another command binds
a pipeline or sets the viewport (`port_vk_state_forget`: the clears'
draw and the two compute passes of the depth words).
`HALO2_PORT_VULKAN_STATE_KEPT`: unset or `1`, so; `0`, every command at
every draw, as before. The frame file's notes count the commands
recorded and left out. In whole-game runs about 95% of them were left
out (v3s: 1,136,113 recorded, 20,200,517 left out). The check's run
(x3, the backend's frames against the software path's at each frame)
checked 2,360 frames, 2,029 depth buffers and 1,614 images of swizzled
targets, none different (678 frames one step apart in a byte in a few
pixels, the check's close calls); `pixel_test.cpp` runs with the switch
at 0 too (step 38). Sampled side by side (batch 4: p3s with it, p3n
without), the main thread's samples came to 37.0 ms of processor time a
frame against 40.0; the C library's 2.6 ms against 4.0 (its allocator
0.6 against 1.6; its release 0.4 ms in p3n, below the list's last row in
p3s), the host
device's own code 0.8 against 1.5, and the record of a draw 3.5 against
4.1. Two unsampled pairs in the same batch moved both ways (v3s 44.9 and
v3n 47.7 ms a frame; v4s 46.9 and v4n 38.5): the host's load moves such
runs by more than the change.

**Runs.** Lane 7's whole-game run on Linux (Vulkan on llvmpipe unless
said, 1,200 s, `--port-opt 3`, round 347's pad script), side by side in
batches from scratch roots: a0, the start with the stand-ins taken out
(lane 2's calls from main); b0, the three cuts of batch 2; c0, b0 with
room for 64 vertices a block and the switch's number (scratch); d0, the
round's final device (b0, the switch's number and the state commands
kept). Every run went
to 1,200 s, reached map C and had no missing function or global. Map C,
600 to 1,190 s (frames a second and the main thread's processor time a
frame; compare only within one batch, the host's load differed):

| Batch | Run | Root, setting | Frames a second | Main thread a frame | Result |
| --- | --- | --- | --- | --- | --- |
| 1 (4 runs) | v0 | a0 | 5.17 | 45.4 ms | |
| | s0 | a0, software | 8.10 | 61.6 ms | a frame 123.4 ms, clear 16.0, present 0.00 |
| | p0 | a0, sampled | 4.30 | 63.6 ms | the runner 25.2%, the kernel's entry 11.3% |
| | y0 | a0, the system call counter | 5.25 | 47.9 ms | 634 maps and 634 unmaps a frame, 6,787 window clock reads |
| 2 (8 runs) | v1 | b0 | 3.81 | 44.1 ms | 4,096 sets made, none reset |
| | v2 | b0, `HALO2_PORT_VERTEX_BLOCK=0`, `HALO2_PORT_VULKAN_SETS_KEPT=0` | 3.54 | 56.1 ms | 2,593,815 sets made, 8,060 resets |
| | p1 | b0, sampled | 3.81 | 49.8 ms | the runner 12.8 ms a frame, the kernel's entry 1.2 |
| | p2 | b0, sampled, both off | 3.56 | 70.1 ms | 18.1, 6.8 |
| | y1 | b0, the system call counter | 3.70 | 52.5 ms | no maps or unmaps, no window clock reads |
| | x1 | b0, the check | 0.79 | - | 2,093 frames and 1,745 depth buffers checked, none different |
| | q1 | b0, the vertex plan's check | 3.14 | - | 266,342,971 vertices, none different |
| | s1 | b0, software | 7.06 | 53.2 ms | a frame 141.7 ms, clear 17.3, present 0.00 |
| 3 (7 runs) | v16 | c0, blocks of 16 | 4.61 | 39.7 ms | the vertex stage 17.6 ms a frame (wall) |
| | v32 | c0, blocks of 32 | 3.98 | 45.6 ms | 21.6 |
| | v64 | c0, blocks of 64 | 4.37 | 47.0 ms | 23.4 |
| | p16 | c0, blocks of 16, sampled | 5.16 | 38.6 ms | the runner 9.3 ms a frame |
| | p32 | c0, blocks of 32, sampled | 4.13 | 56.1 ms | 14.7 |
| | p64 | c0, blocks of 64, sampled | 3.90 | 54.8 ms | 12.9 |
| | q64 | c0, blocks of 64, the vertex plan's check | 4.06 | - | 306,948,497 vertices, none different |
| 4 (7 runs) | v3s | d0 | 4.26 | 44.9 ms | 1,136,113 state commands recorded, 20,200,517 left out |
| | v3n | d0, `HALO2_PORT_VULKAN_STATE_KEPT=0` | 4.30 | 47.7 ms | 22,576,792 recorded, none left out |
| | p3s | d0, sampled | 4.82 | 38.5 ms | the C library 2.6 ms a frame, the host device 0.8, the record of a draw 3.5 |
| | p3n | d0, sampled, the switch at 0 | 4.72 | 41.7 ms | 4.0, 1.5, 4.1 |
| | x3 | d0, the check | 0.83 | - | 2,360 frames, 2,029 depth buffers and 1,614 images of swizzled targets checked, none different (678 frames one step apart in a byte in a few pixels) |
| | v4s | d0 | 4.61 | 46.9 ms | |
| | v4n | d0, the switch at 0 | 5.06 | 38.5 ms | |

**The SSE fix-ups and a measuring run's clocks.** The runtime's SSE
fix-ups (a misaligned aligned move done by its handler) came from four
places, over a million a run: the C runtime's 64-bit unsigned division
(lane 12's) and the maths wrappers for the floating remainder, the arc
tangent of two numbers and the power (lane 7's). Each sets its own frame
to 16 bytes and then reads its double arguments from the caller's stack
with an aligned move, where the game's stack is aligned to 4 bytes. In
p1 the handler had 1.0% of the main thread's samples, and each fix-up
costs two system calls (y1: 152 a frame of each). Asked of lanes 7 and
12. In y1 the frame's parts' own clock reads (only where a run asks for
the times, `HALO2_PORT_GRAPHICS_TIMES`) were 27,778 a frame, about 4.5 s
of the main thread's processor time in the span: a measuring run's cost,
not the game's.

**What is left on the main thread (Vulkan, map C).** In p3s (the
round's final device, 37.0 ms of the main thread's processor time a
frame by its samples): the vertex stage's block runner (27.2%; its
largest lines the operands' fetch, the source chosen by its kind and the
parts copied by the swizzle, and code with no line); the record of a draw
(9.5%); the vertex streams' reads (5.4%); lane 2's levels of detail,
triangle planes, assembly and cuts (about 17% together); the C library's
copies and allocator (about 7%); the kernel's entry (2.8%, most of it
the frame parts' own clock reads a measuring run asks for); the host
device's own code (2.1%); the SSE fix-ups (1.1%).

### The vertex stage in rows (round 366)

Round 365's profile of map C on Vulkan had the vertex stage's block
runner at 27% of the main thread's processor time, most of it in each
step's operand fetch (the source chosen by its kind and its parts copied
by the swizzle, again for every group of four) and in the tests every
group repeated. Round 366 runs a block in rows (`graphics_program.c`,
`port_program_run_rows`), each vertex bit for bit as before.

**The rows.** Each part (x, y, z or w) of each register of the block is
one row: one host register for each of the block's groups, the group's
four vertices one a lane. A block has 201 rows: the temporaries' 64
(temporary t's part p at row 4t + p), the outputs' 64, the input
registers' 64, the step's constant's four, four of zeros (an operand of
no kind) and a sink (a row nothing reads).

**The plan.** Each step of the selected program is planned once
(`port_program_plan_rows`): where each part of each operand lies (its
row's place, in bytes), the operand's sign (the sign bit where it is
negated, else 0), the parts of each result a write takes, the rows the
writes go to, whether the step reads a constant (its own, or one indexed
by the address register), and for the program the output registers it
writes and whether it writes the fog and the point size. The plan is
kept until a program is loaded or another one selected. In a whole-game
run (v1, below) the game ran 24,891,014 blocks for 782,769 plans, about
32 blocks a plan: map C selects its programs again and again. A plan
costs about as much as the rows save on one block (below), so at 32
blocks a plan it gives back about a thirtieth of the saving.

**A step.** A block runs each step by its operation over the parts it
computes and the block's groups, each operand read where it lies (its
row, its sign flipped by an exclusive or with the plan's sign, which
leaves an operand not negated as it is); a part no write takes is not
computed. A step with no scalar operation, whose parts read no row an
earlier part of the same step wrote (the plan tests it), writes each part
straight into its rows (a part that goes nowhere into the sink); the
others compute into the step's own results first and write them in
round 365's order (the vector result, the scalar one, the output, the
position back from temporary 12), every read before any write. An output
register the program never writes is stored into each vertex's result as
(0, 0, 0, 1), its first value, without being turned from rows to lanes.
`HALO2_PORT_VERTEX_ROWS=0` runs round 365's runner instead. The notes
count the blocks each ran and the plans made (119 lines).

**The NaN kept.** Where both operands of the host's multiply or add are
NaNs, it keeps the one in its result register; the compiler takes both
operations as commutative and picks that register itself, so the same C
can keep either NaN. The rows' first build kept the other operand's NaN
in about 1% of the random programs' vertices (all of them products and
sums of two NaNs). The rows' products and sums are each written as the
one instruction with the first operand in the result register
(`port_row_mul`, `port_row_add`), in the order the words' interpreter
keeps: every order of the dot products' products and sums was searched
on random values with NaNs against the interpreter built as the test
builds it (-O1), and one order alone matched: each product A's NaN
first; the first sum the first product's over the second's; then the
third product's over the sum so far, the fourth product's over that (the
four-part product), or the sum's over B's fourth part (the product with
B's fourth part added). Built at -O3 (the whole-game runs' `--port-opt
3`) the words' interpreter keeps the other NaN in some dot products: the
rows and round 365's runner agree at both levels (none different in about
three million random vertices), and both differ from the -O3 interpreter
in about 0.4% of random vertices, every one a NaN from two NaN operands;
the game's own vertices have no such pair (the check's runs below found
none different).

**Exact.** The rows were checked against round 365's runner and the
words' interpreter four ways:
- the new host test (step 39): 68,177 vertices of 2,000 random programs
  in 8,000 blocks, none different either way;
- a scratch fuzz of the same kind with more programs (20,000 programs
  each of several seeds, about 510,000 vertices a seed, the wide scalar
  steps on and off), built at -O1 and at -O3: none different from round
  365's runner at either level, and none from the words' interpreter at
  -O1 (at -O3 the interpreter's own NaN choices, above);
- a scratch bench that replays 5,423 blocks recorded on map C (76,980
  vertices, 33.6 steps a block on average) through all three: every
  vertex the same bit for bit;
- the vertex plan's check in a whole-game run (q1, below):
  418,242,326 vertices run in rows and by the words' interpreter, none
  different; and the graphics check (x1): 2,661 frames, 2,383 depth
  buffers and 1,880 images of swizzled targets compared with the
  software path, none different (979 frames one step apart in a byte in
  a few pixels, as in every checked run before).

**How much faster.** On the recorded blocks, in the host's processor
time for each vertex (two runs of the bench, each block run 20 times):

| Build | Round 365's runner | The rows | The rows' share |
| --- | --- | --- | --- |
| -O1 (the tests' build) | 298.6 and 303.5 ns a vertex | 141.6 and 138.6 | 47.4% and 45.7% |
| -O3 (the whole-game runs') | 188.1 and 189.5 | 105.1 and 103.7 | 55.9% and 54.7% |

Replayed with each block run once after its program is loaded (a plan
for every block), the rows take as long as round 365's runner (361
against 354 ns a vertex at -O3): a plan costs about what the rows save
on one block.

**The record of a draw.** Batch 1's samples (p1) put the Vulkan
backend's record of a draw (`port_vulkan_pixel_draw`) at 12.8% of the
main thread, with lane 2's planes it calls for each triangle beside it
(the levels' planes 4.5%, the texture planes 2.9%, the depth plane 2.4%).
Its largest line was the clearing of the triangle's levels' planes (220
bytes, 2.4%), then the loop, the planes' copy into the record (1.1%) and
the divisions. Round 366 takes out three of those costs and writes the
same bytes:
- The levels' planes are made first and not cleared. Where they are made
  (`port_triangle_lod_planes` returns 1), both of `graphics_raster.c`'s
  forms write every number of them; where they are not, none is read but
  the record's copy, which then writes zeros, as the cleared planes gave
  it (`PORT_VK_ZERO_INLINE`).
- The depth plane on w (`port_triangle_depth_plane`) is worked out only
  where the levels' planes are not made: where they are, their plane of
  1/w was copied over it anyway (and over the z plane's copy, which the
  record keeps apart).
- One over each corner's w and one over the triangle's area in steps
  come from one division of four lanes (`port_vk_four`), where they were
  four divisions. Each lane's quotient is the one its own division gives
  (the same rounding, the same not-a-number), and a triangle not weighed
  through 1/w keeps 1 and 0 as before.

The graphics test's checksums and depth words are the same; the check's
run (y2, below) compares the frames with the software path. Batch 2
measured the cut alone: the record and lane 2's calls in it (the planes,
the levels of detail, the corners' steps) fell from 7.7 to 7.3 ms of the
main thread's processor time a frame (s1 against s2, by the samples),
less than the three lines' share. The levels' planes, now first, take
the first reads of the triangle's numbers that the depth plane took
before: they went from 4.8% to 9.2% of the samples while the depth plane
went from 2.2% to nothing and the texture planes from 2.8% to 1.6%. A
triangle is 348 bytes, written by lane 2's assembly and read back by the
record, a draw's triangles at a time; that traffic is the record's next
cost.

**The texture levels' walk.** `port_container_level`
(`graphics_memory.c`) gives a texture level's shape and place. It walked
every level of the texture to find one, and took the format's bits from
a search of two tables of 24 at each level it passed. The pixel stage
asks it for each level of each stage's texture in turn at every draw, so
a texture of ten levels took a hundred steps of the walk, each with its
search: 2.0% of the main thread in p1. On the first face the walk now
stops at the level asked for (only a later face's place needs the whole
face's bytes), and the format's bits are taken once a call. A scratch
check compared the old and the new function on 40,000,000 random
containers (every format word, the device's formats and others, linear
ones, faces 0 to 6 and levels 0 to 16): 7,697,179 found, none different.
In batch 3 it fell from 0.6 to 0.5 ms a frame (t0 against t3); the rest
is the calls themselves and the format's search, once a call.

**The runs.** Whole-game runs on Linux, headless, Vulkan on llvmpipe,
`--port-opt 3`, the scripted play into map C, 1,200 s each, every run
of a batch side by side; the numbers are over map C from 600 to 1,190 s.
Frames a second are the presents; the main thread's time a frame is its
processor time (the thread's ticks); the samples are lane 2's sampler's
(a sample for every 2 ms of the thread's processor time). Every run
reached map C, had no missing function and ended through exit. Root r1
has the rows and round 365's record; r2 adds the record's cut; r3 is the
round's final device (and the levels' walk); r0 is round 365's (the
tree's HEAD).

| Batch | Run | Root, switches | Frames a second | Main thread a frame | What it shows |
| --- | --- | --- | --- | --- | --- |
| 1 (6 runs) | v1 | r1 | 6.76 | 31.5 ms | 24,891,014 blocks in rows, 782,769 plans |
| | v0 | r1, `HALO2_PORT_VERTEX_ROWS=0` | 6.71 | 35.3 ms | 24,623,211 blocks by round 365's runner |
| | p1 | r1, sampled | 6.46 | 32.3 ms | the runner 15.0% of the samples, 4.7 ms a frame |
| | p0 | r1, sampled, the switch at 0 | 6.40 | 36.9 ms | the runner 25.1%, 8.9 ms a frame |
| | q1 | r1, the vertex plan's check | 5.10 | - | 418,242,326 vertices in rows and by the words' interpreter, none different |
| | x1 | r1, the check | 1.21 | - | 2,661 frames, 2,383 depth buffers and 1,880 images of swizzled targets checked, none different (979 frames one step apart in a byte in a few pixels) |
| 2 (5 runs) | w2 | r2 | 7.45 | 30.5 ms | |
| | w1 | r1 | 7.35 | 30.3 ms | |
| | s2 | r2, sampled | 7.34 | 30.3 ms | the record and lane 2's calls in it 7.3 ms a frame by the samples |
| | s1 | r1, sampled | 7.46 | 30.5 ms | 7.7 ms |
| | y2 | r2, the check | 1.28 | - | 2,728 frames, 2,485 depth buffers and 1,961 images of swizzled targets checked, none different (1,041 frames one step apart) |
| 3 (5 runs) | f3 | r3, the round's device | 7.17 | 30.8 ms | 26,390,136 blocks in rows, 830,099 plans |
| | f0 | r0, round 365's device | 7.07 | 34.8 ms | |
| | t3 | r3, sampled | 7.40 | 29.7 ms | 28.8 ms a frame by the samples: the runner 4.5, the record and lane 2's calls in it 7.1, the levels' walk 0.5 |
| | t0 | r0, sampled | 7.62 | 33.9 ms | 32.8 ms: 8.8, 7.4, 0.6 |
| | z3 | r3, the check | 1.28 | - | 2,726 frames, 2,464 depth buffers and 1,939 images of swizzled targets checked, none different (1,049 frames one step apart) |

From round 365's device to this round's (batch 3), the main thread's
processor time on map C fell by about 4 ms a frame, 12%: 34.8 to 30.8 ms
(f0 against f3, thread ticks), 32.8 to 28.8 ms (t0 against t3, samples);
almost all of it the vertex runner's (8.8 to 4.5 ms). The frames a
second did not move beyond the runs' spread (7.07 to 7.62 in the four
plain and sampled runs): on llvmpipe the host device's pixel shading on
the other threads sets map C's frame rate, as in the rounds before.

**The SSE fix-ups.** Lanes 7 and 12 have not changed the maths wrappers
and the 64-bit division yet (see round 365), so the re-measure round 365
asked for waits; the fix-up handler had 1.3% of t3's main thread.

**What is left on the main thread (Vulkan, map C).** In t3 (the round's
final device, 28.8 ms of the main thread's processor time a frame by its
samples):
- the record of a draw with lane 2's calls in it, 24.7%: the backend's
  own loop 8.9% (by s2's lines, the same code: its largest lines the
  levels' planes' copy into the record, the conversion of the area in
  steps to a float, the loop and the corners' places), lane 2's
  levels' planes 9.1% (the first reads of each triangle's numbers
  among them), levels of detail 4.1%, texture planes 1.7% and corners'
  steps 0.9%;
- the vertex stage's rows, 15.8% (by p1's lines, the same code): the
  largest part code with no line, then the products and sums, the
  constant's broadcast into its four rows for every group (about a
  tenth of the runner) and the transposes in and out;
- the vertex streams' reads and draws, 8.1%;
- lane 2's assembly, cuts and guard band, 7.8%;
- the C library's copies and allocator and the maths library, about
  8%;
- the kernel's entry 3.1%, the SSE fix-ups 1.3%, the levels' walk
  1.6%.

### The record's planes for the stages read, the rows' constants kept and the relayed requests (round 367)

Round 366's profile of map C on Vulkan had the backend's record of a
draw with lane 2's calls in it at a quarter of the main thread (7.1 ms
of its processor time a frame), the largest of those calls lane 2's
levels' planes (`port_triangle_lod_planes`, 9.1% of the main thread), and
the vertex stage's rows at 15.8%, about a tenth of that the constant's
broadcast into its four rows for every group. Round 367 cuts both, each
exact, and answers the relayed requests.

**Lane 2's requests (its round 252).** `graphics.h` declares lane 2's
`port_pixel_clip_planes` (`graphics_pixel.c`: the device's near and far
clip planes as the depth test reads them) after `port_pixel_begin`, so
`graphics_raster.c`, whose cull at the assembly reads it, needs no
declaration of its own; its two switches, `HALO2_PORT_RASTER_CULL` and
`HALO2_PORT_RASTER_STREAM`, are described with lane 2's others above.
Lane 2's note had the device's thread at 28.5 ms of a 36.5 ms frame on
map C, 13.5 ms of it in this lane's files, the four-lane vertex runs
the largest (9.8 ms). That was a build before round 366's rows: in this
round's runs the four-lane runner is no longer among the main thread's
functions, and the rows take about 4.8 ms a frame (below).

**Lane 6's question (its round 342): can a draw hand the host's Vulkan
driver an index, a count or a range outside what is mapped?** No place
was found where it can. Each of the backend's hand-overs was read for its
bounds:
- the record's draw command takes three corners for each of the
  `some` triangles written, from the first corner the part's room holds;
  the room is tested before the triangles are written (the part's 32 MB
  less what is used), the storage buffer the vertex shader reads is bound
  at the part's start with the part's 32 MB as its range, and the corner
  numbers stay below 2^24, so the float the shader takes them as is
  exact;
- the first geometry's draws bind the vertex buffer at the part's start
  plus what is used, with the same room test;
- the texture uploads go through the staging ring with its room tested
  (what is asked plus 16 bytes within the part); a texture's levels are
  at most 15 (a field of four bits), below the sampler's 16, and each
  level's size is the larger of 1 and the size shifted, as Vulkan's own;
- the compute shader's buffer for the depth buffer's words is the
  groups' 144 words each, the depths, the stencils and the output among
  them; the carry copy between images is tested against both images'
  sizes; the window's copy buffers are made larger only after a flush;
- every image, texture, buffer and framebuffer destroyed is waited for
  first (`port_vk_flush`, the queue's wait), so no command in flight
  reads one;
- a kept descriptor set (round 365) can hold a view that was destroyed
  only in a binding no shader of that draw reads: a draw needs a texture
  for every stage its shape reads, or it goes to the software path;
- no Vulkan buffer lies over the game's memory, whose pages the device
  watches for writes.

The device asks for no robust buffer access, so a range past a buffer
would be a fault rather than a zero; none was found. With
`LP_NUM_THREADS=0` the host driver draws on the game's thread, where the
runtime's fault handler gives a crash line: the fault's address and the
thread's name from such a run would tell which of the driver's parts
faults (a request to lane 6).

**The record's planes for the stages read.** A triangle's planes of each
texture coordinate over w (`struct port_lod_planes`, from lane 2's
`port_triangle_lod_planes`) are read by the backend's fragment shader
(`graphics_shader.c`) on two kinds of stage alone: the stages a cube map
or a dot-product read needs at the pixel (the planes' `needs`), and the
flat stages whose level the record marks -1, worked out at each pixel of
a triangle weighed through 1/w (the planes' `stages`). Lane 2's call
makes all four stages' planes whenever it makes any, and works out the
stages that are on, their kinds and the reads' needs again at every
triangle, where they are the draw's. The record of a draw now:
- works out the draw's masks once (`port_vk_record_stages_of`: the
  stages on, the flat ones among them, the needs, as lane 2's call does);
- makes a triangle's planes for those two kinds of stage alone
  (`port_vk_record_planes_made`), with lane 2's four-lane steps
  (`port_lod_planes_four`) in the same order, so each number made is the
  one lane 2's call gives, bit for bit; where a number made is not a
  number, it hands the triangle to lane 2's call, which then makes all
  four stages its own way (none in the runs below);
- copies the stages made alone into the record (the other stages' places
  are read by no shader), and writes nothing where a triangle has no
  planes (before, zeros);
- works out no texture planes and no levels for a draw with no stage on
  (no shader reads a level then, and the count of triangles read past
  level 0 counts no stage that is off, so it is the same);
- counts in the draw and adds the counts to the notes' at its end (a
  triangle's three adds of 64 bits and two counts of bits were 0.9% of
  the main thread in t1).

`HALO2_PORT_VULKAN_RECORD_PLANES`: unset or `1`, so; `0`, lane 2's call
and all four stages' copy, as before; `check`, both, with the stages,
the needs, the plane of 1/w and each stage made compared bit for bit
(the record taking lane 2's numbers; a difference counted and told on the
standard error). The notes' line (120 lines): the triangles whose planes
were made so, the stages made and left out, the triangles handed to lane
2's call, and with the check the triangles compared and different. In a
whole-game run (t1) 153,421,493 triangles had planes made so, 467,145,955
stages made and 146,540,017 left out (24%), none handed to lane 2's call;
the check's run (k1) compared 151,672,841 triangles, none different, and
the graphics check (c1) found no frame, depth buffer or swizzled image
different.

The prompt's other cost, the triangle's 348 bytes written by lane 2's
assembly and read back by the record, stays: a backend draw on map C has
about 51 triangles (272.6 million triangles in 5.36 million draws by
960 s of round 366's f3), about 17.7 KB, which the processor's first two caches
hold between the assembly and the record. The record's first read of a
triangle (the test whether it is weighed through 1/w) has 0.8% of the
main thread in t1, one of the record's largest lines; cutting it
would take the record's numbers from the assembly's corners in lane 2's
file (a request below).

**The rows' constants (tried, not kept).** Round 366's lines put the
constant's broadcast into its four shared rows, for every group at every
step that reads one, at about a tenth of the runner. Round 367 gave each
step that reads its own constant (not one indexed by the address
register) four rows of its own after the block's 201, kept from block to
block and written again only where the plan or the constant's bits
changed (`HALO2_PORT_VERTEX_ROWS_CONSTANTS`). It was exact: the host test
(with constants changed between blocks), the vertex plan's check in a
whole-game run (q2: 328,796,117 vertices compared with the words'
interpreter, none different) and the graphics check (c2: 2,492 frames,
2,132 depth buffers and 1,760 swizzled images, none different). In a
whole-game run the constants' rows were written 18,809,142 times and
kept 432,388,698 times (96%). But the runner did not get faster: in the
sampled pair u1 (without) and t2 (with), the runner went from 4.60 to
4.71 ms a frame. The broadcast's two lines (510 samples in u1) went, and
the products' and dot products' reads of the constants grew by about as
much: each step's own rows (256 bytes each, 35 KB for a program's 136
steps) lie beside the block's 12.9 KB, so a long program's reads of
its constants left the first-level cache (32 KB) where the four shared
rows, just written, stayed in it. The change is not in the device; the
host test keeps its constants changed between blocks, a test for any
rows that keep a constant from block to block. A way that keeps the
reads in that cache would read a constant's part with no group stride
(one row for all groups) in the operations themselves.

**The runs.** Whole-game runs on Linux, headless, Vulkan on llvmpipe,
`--port-opt 3`, the scripted play into map C, 1,200 s each, every run of
a batch side by side; the numbers are over map C from 600 to 1,190 s, as
in round 366. Frames a second are the presents; the main thread's time a
frame is its processor time by the thread's ticks; the samples are lane
2's sampler's (one for every 2 ms of the thread's processor time), and
"the record" is the backend's record of a draw with lane 2's calls in it
(the levels' planes, the levels of detail, the texture planes, the
corners' steps and the stages' kinds and needs). Every run reached map
C, went through no missing function and ended through exit. Root r0 is
the tree's HEAD (round 366's device, with lane 2's round 252 and lane
7's round 338 from main); r1 adds the record's planes for the stages
read; r2 adds the rows' constants kept (not kept in the tree); r3 adds
the counts once a draw; r4 is the round's device (r3 without the rows'
constants). The machine's load moved from batch to batch (about 100 in
batch 2, 50 to 70 later), so compare runs within a batch only.

| Batch | Run | Root, switches | Frames a second | Main thread a frame (ticks) | What it shows |
| --- | --- | --- | --- | --- | --- |
| 2 (6 runs) | t0 | r0, sampled | 4.10 | 30.7 ms | 29.5 ms by the samples; the record 8.0 ms |
| | t1 | r1, sampled | 3.95 | 28.9 ms | 27.8 ms; the record 7.0 ms |
| | f0 | r0 | 4.00 | 29.6 ms | |
| | f1 | r1 | 3.51 | 28.7 ms | |
| | c1 | r1, the check | 0.86 | - | 2,353 frames, 2,022 depth buffers and 1,621 images of swizzled targets checked, none different (660 frames one step apart in a byte in a few pixels) |
| | k1 | r1, `HALO2_PORT_VULKAN_RECORD_PLANES=check` | 3.86 | 32.0 ms | 151,672,841 triangles' planes compared with lane 2's call, none different |
| 3 (6 runs) | t2 | r2, sampled | 5.51 | 28.1 ms | the runner 4.71 ms a frame by the samples |
| | u1 | r1, sampled | 5.07 | 29.1 ms | the runner 4.60 ms |
| | f2 | r2 | 4.98 | 29.5 ms | the constants' rows written 17,056,844 times, kept 395,641,692 |
| | g0 | r0 | 5.04 | 29.2 ms | |
| | q2 | r2, the vertex plan's check | 4.03 | - | 328,796,117 vertices in rows and by the words' interpreter, none different |
| | c2 | r2, the check | 1.03 | - | 2,492 frames, 2,132 depth buffers and 1,760 images of swizzled targets checked, none different (803 frames one step apart) |
| 4 (6 runs) | t3 | r3, sampled | 6.33 | 27.8 ms | 26.9 ms by the samples; the record 7.0 ms, the runner 4.64 ms |
| | s0 | r0, sampled | 6.05 | 30.5 ms | 29.5 ms; the record 8.6 ms, the runner 4.70 ms |
| | f3 | r3 | 6.27 | 27.6 ms | |
| | h0 | r0 | 6.05 | 29.7 ms | |
| | c3 | r3, the check | 1.19 | - | 2,599 frames, 2,281 depth buffers and 1,859 images of swizzled targets checked, none different (908 frames one step apart) |
| | v3 | r3, `HALO2_PORT_VERTEX_ROWS_CONSTANTS=0` | 6.03 | 28.9 ms | |
| 5 (6 runs) | t4 | r4, sampled | 6.33 | 27.3 ms | 26.4 ms by the samples; the record 6.8 ms |
| | s5 | r0, sampled | 6.23 | 28.7 ms | 27.8 ms; the record 7.8 ms |
| | f4 | r4 | 5.98 | 28.6 ms | 225,308,294 triangles' planes made for the stages read, 692,058,303 stages made, 209,174,873 left out |
| | h5 | r0 | 6.37 | 28.4 ms | |
| | c4 | r4, the check | 1.13 | - | 2,598 frames, 2,306 depth buffers and 1,825 images of swizzled targets checked, none different (915 frames one step apart) |
| | w4 | r4, `HALO2_PORT_VULKAN_RECORD_PLANES=0` | 6.38 | 28.7 ms | none made so (lane 2's call at every triangle) |

From round 366's device to this round's, the record of a draw with lane
2's calls in it fell by about 1 ms of the main thread's processor time a
frame on map C, 13%: 7.75 to 6.76 ms by the samples in the final pair
(s5 against t4), 8.0 to 7.0 in batch 2 (t0 against t1), 8.6 to 7.0 in
batch 4 (s0 against t3). Lane 2's levels' planes are gone from the main
thread's functions (2.7 to 3.3 ms a frame in the r0 runs), and with them
the stages' kinds and needs it worked out at each triangle (0.35 ms);
the backend's own loop, which now makes the planes, grew by 1.9 to 2.1
ms. The main thread as a whole fell by 1.4 ms a frame in the final pair
by the samples (27.75 to 26.38 ms; 28.7 to 27.3 ms by the ticks), 1.7
in batch 2 and 2.7 in batch 4; the plain pairs by the ticks moved by
-0.9, +0.3, -2.1 and +0.2 ms, their spread larger than the cut. The
frames a second did not move beyond the runs' spread: on llvmpipe the
host device's pixel shading on the other threads sets map C's frame
rate, as in the rounds before.

**The SSE fix-ups.** Lane 7's round 338 (on main, in r0 to r4) reads
the maths wrappers' arguments into volatile locals: their moves no
longer fault. One place is left, the 64-bit division (`_aulldiv`, lane
12's `port/compat/msvc_runtime.c`, unchanged since its round 282): 4,955
to 8,304 moves made unaligned in a 1,200 s run (about 6 a second; 2,356
to 2,602 in the check's slower runs), all at that one place. The
fix-up's handler, 1.3% of the main thread in round 366's t3, is now
under 0.1% (lane 12's files: 31 samples of 49,277 in t4). The re-measure
round 365 asked for is this round's batches: with lane 7's fix the
fix-ups cost nothing measurable, and lane 12's would take the last few.

**What is left on the main thread (Vulkan, map C).** In t4 (the round's
device, 26.4 ms of the main thread's processor time a frame by its
samples):
- the record of a draw with lane 2's calls in it, 25.6%: the backend's
  own loop 17.5% (its largest lines the code with no line, the plane of
  1/w's copy where the planes are made, 1.4%, the four stages' copy into
  the record where all four are read, 1.1%, the first read of each
  triangle, 0.9%, the corners' places on the step and the z plane's
  copy), lane 2's levels of detail 4.6%, texture planes 1.7%, corners'
  steps 0.9% and the backend's levels around them 0.9%;
- the vertex stage's rows, 17.3% (the broadcast of each step's constant
  1.3% of the main thread, the products and dot products, the
  transposes);
- the vertex streams' reads and draws, 8.9%;
- lane 2's assembly, cuts and guard band, 6.4%;
- the C library's copies and allocator and the maths library, about
  9.5%;
- the kernel's entry 2.8%, the levels' walk 1.7%.

### A triangle's record in one pass, the streams read into the rows and the vertex programs' own code (round 368)

Round 367 left the record of a draw at a quarter of the main thread on
map C on Vulkan (6.8 of 26.4 ms of its processor time a frame), the
vertex stage's rows at 17.3% and the vertex streams' reads and draws at
8.9%. Round 368 measured again with lane 12's divide helper (its round
296, on its branch), then cut each of the three, every number the same
bit for bit, and answers lane 2's requests.

**The measure with the divide helper.** Every whole-game run below has
lane 12's fix of the 64-bit division laid over the tree in its scratch
root (lane 12's file, unchanged here). The one place that still faulted
in round 367 (4,955 to 8,304 moves made unaligned in a run) is gone: 0
moves at 0 places in every run. Lane 12's handler had cost under 0.1% of
the main thread by then, so the frame's time did not move.

**The record in one pass.** The record of a triangle weighed through 1/w
was made in pieces: the corners' steps by a call into two arrays, the
planes of the coordinates over w into a struct and from it into the
buffer (the two copies the round was asked to cut), the texture planes
by a call into two arrays, and the levels of detail from those with a
logarithm for each stage, every one of which was then replaced by -1,
since the shader works such a triangle's levels out at each pixel. They
only fed the notes' count of triangles that read past level 0. Now
`port_vk_record_wide` makes the triangle's 160 floats in one pass:
- the corners' places in steps, their differences and one over each w
  and the area come from one conversion and one division each;
- the plane of 1/w and the stages' planes go from the registers into the
  buffer, with no struct on the way;
- the count past level 0 asks whether the square of the change across a
  pixel is at or past the least one that reads past level 0, which is
  found once for each set of a sampler's numbers by halving over the
  floats (the base 2 logarithm of the C library was checked over every
  positive float never to fall as its argument grows) and kept;
- the area in steps is taken in double precision, whose 53 bits hold the
  products of two steps' differences whole, as the 64-bit integers did;
- the buffer's lines are asked for six triangles ahead: it is far larger
  than the processor's caches, so each line had to be fetched at the
  first write into it. In a bench of the loop alone that took a third off
  its time; stores past the caches, tried too, took three times as long
  on the round's host and are not kept.

A triangle with one w, a w not above 0, a corner past 32,768 pixels or a
number that is not a number goes the old way, one number at a time
(`port_vk_record_one`): 2.3% of the triangles in run f1.
`HALO2_PORT_VULKAN_RECORD_WIDE`: unset or `1` so; `0` every triangle the
old way; `check` both, every float a shader reads and the answer past
level 0 compared, the buffer taking the old way's. A draw also goes the
old way when `HALO2_PORT_VULKAN_RECORD_PLANES` or
`HALO2_PORT_VULKAN_FLAT_LODS` is set away from its default. In the bench
a triangle takes 75 to 81 ns at best where it took 204 to 222.

**The streams read into the rows.** Each vertex of a block had every
attribute read into registers of its own, and the rows' runner then
turned each four vertices' registers into rows. `port_stream_rows_fill`
reads each attribute for the whole block, four vertices at a time, and
writes its parts where the runner reads them; it reads only the registers
the program reads (`port_program_run_filled` hands it their mask), where
every attribute of the table was read before. The conversions and the
divisions are the same, a lane each, and no byte outside an attribute is
read. `HALO2_PORT_STREAM_ROWS`: unset or `1` so; `0` a vertex at a time;
`check` so, with every register also read a vertex at a time and
compared. The old way also runs with the stream plan's or the vertex
plan's switch away from its default, and with round 365's runner.

**The starting values.** Each block gave every part of every temporary
the program reads, and of every output, its starting value for every
group. A program has no branch, so a part written before anything reads
it never shows what it started with: the plan now lists the parts read
before they are written (`port_row_starts`) and the block starts those
alone.

**The vertex programs' own code.** The runner went through the plan at
every block, choosing each step's operation, parts and operands again.
On the 32-bit x86 Linux image `port_row_code_write` now writes a
program's plan once as the host's own instructions, as lane 2's round 243
does for the pixel stage's combiners: straight-line code for one group of
four vertices, run for each group of the block. Each step is the loops'
own operations in their order, the first operand of a product or a sum in
the result's register, so a NaN is the same NaN; a constant is read from
its own memory, a sign flipped only where the step negates, and a part
stored as soon as it is made where no later part of its step reads what
it writes. The operations that call the C library and the constants
indexed by the address register go through two C functions with the
loops' arithmetic. A program is kept by its words with what a block needs
of its plan, so one loaded again is neither planned nor written again;
the memory (2 MB) and the table (512 programs) start from nothing when
full. `HALO2_PORT_VERTEX_CODE`: unset or `1` so; `0` the loops; `check`
both from the same rows, compared. The loops also run where the host
gives no memory that can run (as lane 2's), on Windows, with
`HALO2_PORT_VERTEX_WIDE=0` and for a program with a step the writer does
not take (none in the runs or the tests). In a bench on random programs
of 24 steps a block of 16 takes 485 ns where it took 942, its inputs and
results turned both ways alike.

**Lane 2's requests (its round 253).**
- *May the record write zeros for a stage in neither the planes'
  `stages` nor their `needs`?* Yes. Since round 367 the record makes its
  own planes and calls lane 2's only for a triangle with a number that is
  not a number, with `HALO2_PORT_VULKAN_RECORD_PLANES=0` and in that
  switch's check. In every one of those ways it now copies only the
  stages those two masks name, so lane 2's call may leave the others
  unmade.
- *May the device build a draw's pixel state in the queue's next slot (a
  call that gives the slot's state)?* Yes, on these conditions of the
  device's call order; no code was added here:
  - the slot stays unclaimed until the device hands the triangles over,
    and a draw dropped before that leaves it for the next call;
  - with no queue the call gives nothing, and the device takes its own
    state on the stack;
  - only for a target in rows: a swizzled target is opened after the
    state is begun, and lane 2's work under way for the next round queues
    rows there, which would claim the same slot;
  - nothing may be queued (a clear, a copy) between the state's begin and
    the hand-over;
  - the device reads the state after the hand-over only in the Vulkan
    check, where nothing is queued;
  - with the queue full the call would wait before the cull, where the
    device now waits after it.

  The state's begin clears 2,952 bytes, so writing it into lines the
  drawing threads held last may cost what lane 2's round 252 found for
  the lists: worth measuring before it is kept.
- The switches of its round 253 are described with its others, in the
  section on round 354.

**Faults put in.** Each into a scratch copy of the device, the host tests
run on it:

| Part | Faults | Caught |
| --- | --- | --- |
| the record in one pass | 10: the count past level 0 by "above" for "at or above", the smaller of the two changes, the area without its sign or with its corners turned, no test for a number not a number, one w not handed back, places up to 40,000 taken, the fog a lane off, the z plane left out, every level 0 | 8. Not caught: places up to 40,000 (from 32,768 on every float is a whole step already, so both ways agree; places up to a thousand million are caught), and the test for a number not a number (the two ways then keep the same bits: each sum's and product's operands are in the same order, and no product here has two such operands). Both limits are kept as the more careful form |
| the starting values | 10: no start for each operand, for a position step, the results, the fog or the point size, the writes counted before the reads, the mask turned, a fourth part 0 | 10 |
| the vertex programs' code | 14: the host's own maximum for the program's, parts always stored at once, a lost output 0 kept, a dot product's sum turned, no sign flip, the clamp turned, a scalar's part a row off, one register for a move of several parts, a hash of one word, a program found by its length alone, its shape not kept, the address register not cleared, one group alone, a full table not emptied | 13 (the last by never ending). The hash of one word is no fault: the words are compared too. The shape was caught only once the test loaded programs in turn, which it now does |

One finding outside the round: built with `-O3`, not the test's `-O1`,
`host/program_test.c` finds vertices whose NaN has other bits in the
words' interpreter than in every other runner (98 of 44,338 one or four
at a time), with round 367's device as with this one: the compiler turns
the operands of the interpreter's own products and sums. The runs with
the vertex plan's check at `-O3` below compare none different, so no
vertex of the game's meets it.

**The runs.** Whole-game runs on Linux, headless, Vulkan on llvmpipe,
`--port-opt 3`, the scripted play into map C, 1,200 s each, every run of
a batch side by side; the numbers are over map C from 600 to 1,190 s, as
in the rounds before. Frames a second are the presents; the main thread's
time a frame is its processor time by the thread's ticks, and by lane 2's
sampler (one sample for every 2 ms of it) in the runs marked sampled.
Every run reached map C, went through no missing function and ended at
its time limit through exit, with 0 moves made unaligned. Root r0 is
round 367's device; r1 adds the record in one pass; r2 the streams read
into the rows; r3 the starting values; r4 the programs' own code (the
round's device). Lane 12's divide helper is in all five. The machine's
load moved between 75 and 120, so compare runs within a batch only.

| Batch | Run | Root, switches | Frames a second | Main thread a frame (ticks) | What it shows |
| --- | --- | --- | --- | --- | --- |
| 1 (2 runs) | s0 | r0, sampled | 3.30 | 30.5 ms | |
| | f0 | r0 | 3.34 | 29.1 ms | |
| 2 (5 runs) | t0 | r0, sampled | 3.50 | 30.3 ms | 29.2 ms by the samples; the record 7.4 ms |
| | t1 | r1, sampled | 3.88 | 24.1 ms | 23.2 ms; the record 2.8 ms |
| | f1 | r1 | 3.80 | 23.9 ms | 135,927,366 triangles in one pass, 3,208,221 the old way |
| | c1 | r1, the check | 0.70 | - | 2,213 frames, 1,843 depth buffers and 1,481 images of swizzled targets checked, none different (505 frames one step apart in a byte in a few pixels) |
| | k1 | r1, `HALO2_PORT_VULKAN_RECORD_WIDE=check` | 3.42 | 30.9 ms | 118,468,914 triangles compared, none different |
| 3 (6 runs) | u1 | r1, sampled | 2.94 | 26.1 ms | 24.9 ms by the samples |
| | t2 | r2, sampled | 2.92 | 24.8 ms | 23.6 ms |
| | t3 | r3, sampled | 2.99 | 23.3 ms | 22.3 ms |
| | f3 | r3 | 2.73 | 24.6 ms | 10,366,900 blocks read into the rows |
| | c3 | r3, the check | 0.53 | - | 2,086 frames, 1,671 depth buffers and 1,354 images of swizzled targets checked, none different (389 frames one step apart) |
| | k3 | r3, `HALO2_PORT_STREAM_ROWS=check` | 3.11 | 27.8 ms | 181,344,121 vertices read both ways, none different |
| 4 (7 runs) | s4 | r0, sampled | 3.45 | 31.4 ms | 30.2 ms by the samples; the record 8.4 ms, the streams and the vertex rows 7.2 ms |
| | u3 | r3, sampled | 3.59 | 23.5 ms | 22.6 ms |
| | t4 | r4, sampled | 3.27 | 21.5 ms | 20.5 ms; the record 2.9 ms, the streams and the vertex rows 3.9 ms |
| | f4 | r4 | 3.72 | 20.3 ms | 13,607,581 blocks by their programs' code: 97 programs written, 398,450 loads found again, none refused |
| | c4 | r4, the check | 0.66 | - | 2,186 frames, 1,768 depth buffers and 1,454 images of swizzled targets checked, none different (489 frames one step apart) |
| | k4 | r4, `HALO2_PORT_VERTEX_CODE=check` | 3.58 | 27.8 ms | 12,810,893 blocks run by the code and by the loops, none different |
| | q4 | r4, the vertex plan's check | 2.71 | - | 220,334,253 vertices by the code and by the words' interpreter, none different |

From round 367's device to this round's the main thread's processor time
a frame on map C fell by a third in batch 4: 30.2 to 20.5 ms by the
samples, 31.4 to 21.5 ms by the ticks (s4 against t4). Where it went, in
ms a frame by the samples:

| Part | s4 (r0) | t4 (r4) |
| --- | --- | --- |
| the record of a draw, with lane 2's calls in it | 8.38 | 2.86 |
| the streams' reads and their draws' loop | 2.52 | 2.05 |
| the vertex stage's rows (t4: 0.74 in the programs' own code, 0.50 in its calls for constants indexed by the address register, 0.57 around them) | 4.70 | 1.82 |
| lane 2's assembly, cuts and guard band | 2.26 | 2.18 |
| all the rest | 12.29 | 11.62 |

The steps on the way, each within one batch by the samples:
- the record in one pass (batch 2, t0 against t1): the record 7.4 to
  2.8 ms, and the C library's logarithms 0.3 to 0.1 ms;
- the streams read into the rows (batch 3, u1 against t2): the reads,
  their loop and the rows 7.6 to 6.5 ms;
- the starting values (batch 3, t2 against t3): the rows 4.5 to 4.2 ms;
- the programs' own code (batch 4, u3 against t4): the rows 4.2 to 1.8
  ms.

The frames a second did not move beyond the runs' spread: on llvmpipe the
host device's pixel shading on the other threads sets map C's frame rate,
as in the rounds before, and the machine was shared.

**What is left on the main thread (Vulkan, map C).** In t4 (20.5 ms of
its processor time a frame by its samples):
- the game's own code, 23% with the helpers of its headers;
- the record of a draw, 14%: its largest line is the request for the
  buffer's lines ahead (2.1% of the main thread, the memory's own time);
  the read of each 348-byte triangle stays in it until lane 2's assembly
  hands the corners over;
- the C library's copies and allocator, 12%;
- lane 2's assembly, cuts and guard band, 11%;
- the streams' reads and their draws' loop, 10%;
- the vertex stage's rows, 9%, of which the calls for constants indexed
  by the address register are 2.4%: the next piece to write as code;
- the host device's own code 4%, the kernel's entry 4%, the levels' walk
  2%.

About 1.9 ms a frame of that is there only in a measured run: the clock
reads of the frame times' file (1.0 ms) and the textures compared again
once a second, when the frame file moves the memory's epoch (0.9 ms).

### Three steps into the software path's queue, the indexed constants as code and the rows' fills (round 369)

Round 368 left three things for the vertex stage and the main thread: the
constants read through the address register still called out of the
programs' code, the words' interpreter kept another NaN when the device
was built at the higher optimisation level, and the C library's copies
were 12% of the main thread. Lane 2's round 254 asked for the device's
half of its queued visibility tests and swizzled copies, for the frame
file's frame from the queue, and for its switches in this file. Round 369
did those; every pixel and every number is the same.

**Lane 2's request 1: the visibility tests' draws stay in the queue.**
While a visibility test counted, each of its draws stopped the device's
thread until every queued draw was drawn, so that the draw's count was
whole at once. Now, with the software path alone, the device tells lane
2's queue at each test's clear that the counts may come later
(`port_raster_visibility_later`); a draw the queue keeps answers no
count, and the test notes one more count out. The counts of the draws
drawn by then are taken at the next test's clear and whenever a test with
counts out is ended over or read (`port_raster_visibility_read`); each
goes to the count still running or, through a ring of the last 2048
serials, to the test that took it. A result read while its test has a
count out waits for that test's last draw alone
(`port_raster_visibility_wait`). The ring was 64 places for the backend's
few queries; lane 2's diff made it 1024, and this round 2048: a test's
index is tested again three frames later and each of the 511 slots at
most once a frame, so the serials that can still wait lie within 1,536
of each other. With the backend on, or its check, a test's draw is drawn
at once as before. The one count of "lost" in the notes now covers both
kinds of late count; it is 0 in every run below.

**Lane 2's request 1: a swizzled target's two copies in the queue.** A
draw or clear on a swizzled target works on rows: the device copied the
target into rows of its own after a wait for every queued draw, and back
after a second wait. With the software path alone both copies now go into
the queue in the draws' order (`port_raster_swizzled_open` and
`_close`); the rows are lane 2's, and the device's thread waits for
nothing. Where the queue takes neither, the device does both as before;
where it takes the copy into rows and not the copy back, the device
waits and copies the queue's rows back itself.
`HALO2_PORT_SWIZZLED_QUEUE`: unset or `1` so; `0` the device's own two
copies; `check` both in the queue, and after each the device waits and
compares the rows with the memory, word for word; `open` the copy back
alone the device's own (the test's way to that path).

**Lane 2's request 1: the part left out.** Lane 2's diff also made the
lock of a texture and the release of a vertex buffer wait for the queued
draws on that memory alone. Lane 2's note says its stress program does
not cover that part and that it cost 0.07 ms a frame in its measure: it
is not applied. After this round the device's thread waits for every
queued draw 76 s of a 1,190 s run (below), down from 476 s; what is left
there is the place to look before those two waits are narrowed.

**Lane 2's request 2: the frame file's frame from the queue.** On the
headless device the frame the file's writer takes came from the memory
after a wait for every queued draw. It is now copied in the queue between
the draws before its present and those after (`port_raster_copy`, as the
window's frame): the next present waits for that copy alone and hands the
picture to the writer with the notes kept from the frame's own present.
No frame is due while a copy is out. Two things follow: the pixel counts
in a frame's notes, which the drawing threads add as they draw, may leave
out draws still queued at the present (every other count is the
present's); and the frame copied at the last present of a run is not
written, so the file left is the one before. `HALO2_PORT_FRAME_FILE_QUEUE`:
unset or `1` so; `0` the memory after a wait; `check` the copy in the
queue, and then the device waits and compares it with the target's
memory, row for row. The one numbered frame, the notes alone and the
backend's frames are as before.

**Lane 2's request 3.** Its round 254 switches are in the section on the
switches, after its round 253's, with the note that
`HALO2_PORT_RASTER_CLEAR=0` now keeps the swizzled copies out of the
queue too.

**The constants read through the address register, as code.** Round 368's
code called a C function for each such read (0.5 ms a frame on map C).
`port_rc_indexed` writes the read into the program's code: for each of
the four lanes the address is cut to a whole number, made a float again
and compared with the address, and 1 is taken off where the float is
above it, which is the floor the loops take; the constant's number is
added; an unsigned compare with the count of constants leaves the lane
all zeros for an index outside them (a negative one, a huge one, the
whole number the conversion gives for an infinity or a NaN) and loads the
constant's four floats otherwise; the four lanes are then turned into the
four rows the step reads. `HALO2_PORT_VERTEX_INDEXED=0` keeps round 368's
call. The cut conversion and the nearest one give the same index here,
since the compare corrects either to the floor; one of the 13 faults
tried (below) is that change, and no number moves with it.

**The runners' NaNs.** The words' interpreter and the steps' runner of
one vertex wrote their products and sums in C, and the compiler chose
which operand each multiply and add instruction keeps: with two NaNs the
result is the first operand's, so the device built at the higher
optimisation level kept another NaN than the rows and the code (4 failing
checks of the host test, 98 of 44,338 vertices, as round 368 found). Each
product and sum is now one instruction with its first operand named
(`port_word_mul`, `port_word_add`, `port_word_dot3`), in the order the
rows' runner has. The host test passes built at both levels.

**The rows' starting values.** Each block's rows that a program reads
before it writes them are set to 0 or 1 first. The fills ran over the
block's groups, a count the compiler does not know, and each became a
call of the C library's fill: about 20 a block and 46,147 a frame on map
C's opening. They now cover all four groups of a row, which the compiler
writes as four stores in line; the groups past the block's count are run
and read by nothing. Counted again after the change, the rows' runner
calls the fill no more.

**The code's memory.** The memory the programs' code is written into now
comes from the runtime's call for memory that written code can run in
(lane 12's round 297, made at round 368's request) where this file asked
the Linux host itself. The Windows image still runs the loops: this
round's code ran on the Linux host alone, and the Windows image's change
waits for a run of `HALO2_PORT_VERTEX_CODE=check` there.

**The checks.** The device's test passes with the same checksums and
depth words as before the round (step 42 has what is new: three runs of
`pixel_test.cpp`, one of `frame_test.cpp`, the counts in the notes). The
host test of the vertex stage passes at both optimisation levels: 51,919
blocks by the code, none different from the loops and the words'
interpreter. Faults put into scratch copies, one at a time:
- 13 in the indexed constants' code (the compare, the correction, the
  bound, the count, the lanes' addresses, the turn into rows, the zeros):
  12 fail the host test; the thirteenth is the conversion above, which
  changes no number.
- 4 in the rows' fills (a group left out of the zeros or the ones, ones
  for zeros, a row left out): all fail the host test.
- 10 in the queue's steps: 7 fail the device's test (a late count added
  twice, no wait at a result's read, the ring a place off, a queued draw
  not counted as out, no copy back of the queue's rows, a frame due while
  a copy is out, and the copy back from the device's own rows where the
  queue's were drawn on, which only the `open` run reaches). Three pass
  it. Telling the queue to keep a test's draws with the backend on too
  changes no count today: with the backend's check the queue takes no
  draw, and a draw the backend refuses is the software path's to answer
  either way. A test's earlier counts not brought in before its index is
  taken again cannot be reached with a queue of 256 draws, less than half
  a frame: the counts are in three frames later. The frame's copy handed
  on without its wait shows only when the bands are behind at the next
  present, which these tests' small scenes never are; nothing in the test
  caught it (round 370's `behind_test.cpp`, step 43, does).

**The whole game (map C).** Two batches of nine 1,200 s runs side by
side, read over 600 to 1,190 s; r0 is the tree at the round's start, r1
the tree with the queue's steps, the indexed constants and the runners'
NaNs, r3 the round's last tree. Every run ended at its time limit with 0
moves made unaligned. The machine's load was 100 to 160 on 32 processors
through both batches, so the frames a second are low and say little; the
times by part are what to read.

| Batch | Run | Device, switches | Frames a second | Main thread a frame | What it showed |
| --- | --- | --- | --- | --- | --- |
| 1 | s0 | r0, Vulkan, sampled | 2.12 | 21.8 ms by the samples | the vertex rows 2.46 ms, 0.50 of it the calls for indexed constants |
| | t1 | r1, Vulkan, sampled | 2.24 | 20.2 ms | the vertex rows 2.24 ms, no call left |
| | k1 | r1, `HALO2_PORT_VERTEX_CODE=check` | 2.16 | - | 8,965,781 blocks by the code and by the loops, none different |
| | q1 | r1, the vertex plan's check | 1.71 | - | 162,704,780 vertices by the code and by the words' interpreter, none different |
| | c1 | r1, the backend's check | 0.36 | - | 1,961 frames, 1,528 depth buffers and 1,229 images of swizzled targets checked, none different |
| | g0 | r0, software path, queue notes | 2.52 | - | the device's thread waited 487 s for every queued draw, 270 s for a free slot |
| | g1 | r1, software path, queue notes | 2.61 | - | 75 s for every queued draw, 567 s for a free slot; 10,739 tests' draws and 8,805 swizzled copies queued |
| | h1 | r1, software path, the queue's checks | 2.34 | - | 14,549 visibility counts and 12,400 swizzled copies compared, none different |
| 2 | s0b | r0, Vulkan, sampled | 2.14 | 19.8 ms | the vertex rows 2.36 ms, the C library 2.42 ms |
| | t3 | r3, Vulkan, sampled | 2.13 | 19.3 ms | the vertex rows 2.07 ms, the C library 2.12 ms |
| | l3 | r3, the C library's calls counted | 2.25 | - | no fill called from the rows' runner (46,147 a frame in batch 1's count of r1) |
| | k3 | r3, `HALO2_PORT_VERTEX_CODE=check` | 2.06 | - | 8,137,238 blocks by the code and by the loops, none different |
| | q3 | r3, the vertex plan's check | 1.60 | - | 143,775,300 vertices by the code and by the words' interpreter, none different |
| | c3 | r3, the backend's check | 0.37 | - | 1,942 frames, 1,531 depth buffers and 1,210 images of swizzled targets checked, none different (129 frames one step apart in a byte in a few pixels) |
| | g0b | r0, software path, queue notes | 2.07 | - | 476 s for every queued draw, 14 s for some memory's draws, 268 s for a free slot |
| | g3 | r3, software path, queue notes | 2.20 | - | 76 s for every queued draw, 56 s for some memory's draws, 542 s for a free slot; 13,751 tests' draws queued, 12 waits for their counts; 5,311 swizzled copies and 968 frames queued |
| | h3 | r3, software path, the queue's three checks | 2.04 | - | 11,168 visibility counts, 9,580 swizzled copies and 966 frames compared, none different |

**What it gave.** On the software path the device's thread waited for
every queued draw 476 s of the 1,190 s before and 76 s after (g0b against
g3; 487 and 75 s in batch 1). On this loaded machine most of that time
moved into the wait for a free place in the queue (268 to 542 s): the
drawing threads were short of processors, the queue of 256 draws was
full, and the frames a second rose by 4 to 6% only (2.52 to 2.61, 2.07 to
2.20). Lane 2 measured the same steps at +23% in a steady scene with the
drawing threads free; this round has no run on a quiet machine to set
beside that. On Vulkan the main thread's processor time a frame fell
from 19.8 to 19.3 ms by the samples in batch 2: the vertex rows 2.36 to
2.07 ms (the calls for indexed constants 0.46 ms to none, the programs'
own code 0.73 to 0.93 ms) and the C library 2.42 to 2.12 ms. The indexed
constants gave 0.2 to 0.25 ms a frame in the two batches, half of what
round 368 expected: the read costs 0.2 to 0.3 ms as code.

**What is left.**
- The read of each 348-byte triangle in the record stays until lane 2's
  assembly hands the corners over; lane 2's round 254 did not.
- The C library on the Vulkan main thread, 2.1 ms a frame: the largest
  caller is the textures' compare with their kept copies (263 compares of
  9.4 KB a frame), which a measured run adds to, since the frame file
  moves the memory's epoch once a second; then lane 2's copies of the
  348-byte triangle in the cull and the cuts (5,400 a frame) and its
  pixel state's fills; of the device's own, the fill of each draw's 1 KB
  of shader constants (632 a frame).
- The Windows image runs the vertex programs' loops, not their code.
- The address register's floor is taken at each indexed read, four lanes
  each; taking it once where the register is written is the next cut of
  the read's 0.2 to 0.3 ms (not tried this round).
- On the software path the device's thread still waits for every queued
  draw 76 s in 1,190 (851 waits that found draws queued). Which of the
  device's steps those are was not counted this round; the texture locks
  and the vertex buffers' releases of lane 2's part left out are among
  the candidates.

### Waits for one resource's memory, the address register's floor at its write and the frames handed on while the drawing is behind (round 370)

Round 369 left the device's thread waiting for every queued draw for 76 s
of a 1,190 s run on the software path, without saying at which steps, and
one fault its tests did not catch. Every pixel and every number is the
same after this round.

**Which steps waited.** Each place that waits for every queued draw now
says which step it is (`port_raster_wait`, `graphics.h`'s
`PORT_STEP_...`), and the frame's notes give each step's waits, those of
20 microseconds or more and their time. On map C two steps had nearly all
of it: in 1,172 s of a run (g1b below), 420 locks that found draws
queued, 58.3 s, and 234 busy tests of the geometry cache's vertex
blocks, 56.7 s. The device's own busy test had 0.7 s, every other step
less than a millisecond.

**A lock and a vertex block's busy test wait for that memory alone.**
This is the part of lane 2's round 254 that round 369 left out. The game
locks a texture to write it, and asks whether a block of the geometry
cache is busy before it frees it: either way it goes on to touch the
memory it named and no other, so only the queued draws that read or
write that memory must be drawn first (`port_resource_wait`, over lane
2's `port_raster_wait_memory`). A lock names the whole texture, every
face and level; a vertex block's header has no size, and its first page
is asked about, as no queued draw reads vertex memory at all (a draw's
triangles are made before it is queued). A palette's lock, a volume's
lock, the device's own busy test and the backend's paths wait as before.
`HALO2_PORT_RESOURCE_WAITS`: unset or `1` so; `0` every queued draw;
`check` waits for the memory's draws, then for every queued draw, and
compares the memory before and after the second wait: a byte that changed
was written by a draw the first wait left out.

One count in the notes is now late: lane 2's queue adds the pixels its
draws drew to the device's count at a wait for every queued draw, and
those are now rare, so "pixels drawn in memory" may leave out the draws
since the last one (g2 below counted 2.01 thousand million where g1b had 3.27).
The pictures and the other counts are not touched by it. (Since round 373
the notes add the pixels still in the queue, which lane 2's call gives
without a wait.)

**The address register's floor at its write.** Each read of a constant
through the address register took the floor of the register's four lanes
(round 369's code). A program writes the register once and reads three or
more constants through it, so `port_rc_whole` now makes the four whole
numbers where the program writes the register, in four instructions for
all lanes at once (cut to whole numbers, made floats again, compared, and
the compare's -1 added where the float was above), and keeps them in a
row of their own beside the register's floats; a read adds the constant's
number to its lane and goes on as before. A block of 16 vertices through
a small program of one write and three reads takes 193 ns in place of
262, of two writes and six reads 263 in place of 390, of four and twelve
409 in place of 652 (the best of 200 rounds, the host loaded, both
builds at the higher optimisation level).

**The programs' code on the Windows image.** The Windows image ran the
loops over the plan because the code had not been run there.
`host/program_test.c` was built as a Windows program with the device's
files and the runtime's, and run under Wine, at both optimisation levels:
every block of its random programs came out the same by the code and by
the loops, bit for bit. The whole game was then run as a
Windows program under Wine, on the software path with no display, for
1,005 s with `HALO2_PORT_VERTEX_CODE=check`, the last 547 of them on map
C: 5,701,504 blocks by the code and by the loops, none different, 97
programs written and none refused. So the condition that kept the code to
Linux is gone. The host test's run found that round 365's block runner (`HALO2_PORT_VERTEX_ROWS=0`, not the default)
kept another NaN than the words' interpreter in 602 of 67,662 vertices
when built for Windows: its products and sums were plain C, and the
compiler chose which operand each instruction keeps. They are now the
rows' named instructions, and none differs on either host.

**Triangles that cannot touch a pixel.** In the first of the views below
about a sixth of the draws covered no pixel: whole objects beside the
view, which the game's own test lets through. The host device still had
the record, the state and the look at each of them. `port_target_inside`
(`graphics_target.c`) now leaves a triangle out where its three corners
lie more than a pixel outside the same side of the draw's rectangle, and
a draw with no other triangle is not made at all. A pixel is drawn where
its middle lies in the triangle, so neither path had one there. A draw
that a visibility test counts is still made, so the test has its answer.
`HALO2_PORT_OUTSIDE`: unset or `1` so; `0` every triangle drawn, as
before. With the backend's check on, the memory's twin of each draw is
made with the whole list, so a pixel lost would show there. In the
checked runs below (c5 and look5) 17,700 draws were left out and every
frame was the same.

What it saves was measured inside one run, with the switch turned every
four frames and neighbouring blocks of the same scene compared:

| Where | Pairs of blocks | Draws a frame | Recording a frame |
| --- | --- | --- | --- |
| map C (v6) | 213 | 619, 66 fewer | 34.2 ms, 5.7 less (+- 1.3) |
| map C (v5) | 180 | 627, 66 fewer | 42.4 ms, 5.4 less (+- 2.4) |
| the easy run's hall and rooms (look4) | 128 | 265, 66 fewer | 24.9 ms, 6.5 less (+- 1.5) |

So the main thread records an eighth to a quarter less. The frame's whole
time did not move measurably on map C: 760 ms, 32 less (+- 15) counted at
the same frame and 24 more (+- 10) counted one frame later, as the host
device runs behind; the whole process's processor time gives no gain
there either (534 ms a frame, 10 less +- 6 and 18 more +- 4). It seems
the host device drops such triangles cheaply itself.

**The fault round 369's tests did not catch.** `behind_test.cpp` (step
43) draws enough that the drawing thread is behind at a present, so a
frame's copy handed on without its wait gives a wrong picture. It fails
with that wait taken out of the frame file's path, and with it taken out
of the window's.

**Two slow views in volumes 8 and 46.** Lane 3's easy run on Vulkan
took 2 to 3 s a frame while the player looked at the trees in the middle
of the hall past volume 8. Two runs with the same driver were stopped
there with 8 host drawing threads. The first, at world (67.61, -22.05,
4.51), was turned through eleven directions with the view level:

| Direction | Draws a frame | Median frame |
| --- | --- | --- |
| the nine others | 68 to 206 | 324 to 486 ms |
| yaw 163 degrees | 607 | 670 ms |
| yaw -109 degrees | 477 | 750 ms |

The wait for the host device was 83 to 88% of a frame. Its cost followed
the number of draws, roughly 0.7 to 1 ms each on top of a quarter of a
second, and not the pixels, the passes or the barriers. No direction took
2 s, so lane 3's view itself was not met again.

The second run did have frames of 2 s and more, some two minutes after it
came to the hall; where the player stood by then is not known, as a set
back fell in that time. They show what a full machine does. The kernel
counts for each thread how long it ran and how long it was ready but
waited for a processor (`/proc/PID/task/TID/schedstat`), read here every
5 seconds with a machine load of 150 to 180 on 32 processors:

| 20 seconds, in order | Frames | Mean frame | Draws | Host drawing threads: ran, waited | Processor time a frame, all threads |
| --- | --- | --- | --- | --- | --- |
| 1 | 48 | 445 ms | 170 | 48%, 237% | 0.24 s |
| 2 | 46 | 422 ms | 281 | 67%, 232% | 0.35 s |
| 3 | 16 | 1,149 ms | 249 | 26%, 269% | 0.39 s |
| 4 | 11 | 2,018 ms | 248 | 18%, 280% | 0.39 s |

Single frames took up to 4.6 s with 124 to 288 draws, the numbers the
half-second frames a minute before had. The work of a frame was nearly
the same; the threads got a quarter of the processor time they had. The
game's processes also run at a lower priority than most others on this
machine (nice 10; no setting of it was found in port/).

So a direction with many draws takes two to three times as long, and a
machine with no processor to spare up to five times. Whether the two
together were lane 3's view is not shown: its other runs kept their pace
at the time, and a look push to the right ended it, which speaks for the
direction. The same per-thread counts read at that place would tell.

The first frames after the drawing had been off took up to 43.8 s, 17.7 s
of one in the making of pipelines: a view that brings new shaders pays
that once.

The second view, a fight in volume 46's room, was not reached. The player
was set back nine times to a save before it, and the run was ended.

**The checks.** The device's test passes with the same checksums and
depth words as before the round. Faults put into scratch copies, one at a
time, all caught: the two copies handed on without their wait; no wait
for a locked texture's memory, a wait for other memory in its place, and
a wait for every draw where the memory's alone was due (`behind_test.cpp`);
the register's whole numbers not started at zero, a compare that takes 1
off a whole number, no whole numbers made at the write, the lanes read in
the other order, and the compare turned round (`host/program_test.c`);
a side's margin a pixel and a half inside the rectangle in place of a
pixel outside it, two corners tested in place of three, a kept triangle
lost as the list is packed, and the switch at `0` not heeded
(`outside_test.cpp`).

Whole games, headless, at most three at a time on 32 processors with a
load of 140 to 240 from other work:

| Run | What | Result |
| --- | --- | --- |
| g1b, g2 | software path side by side, before and after | waits for every queued draw 116.3 s and 0.7 s; for one memory's draws 71.0 and 106.3 s; for a free place in the queue 469.9 and 532.8 s; 0.98 and 0.98 frames a second |
| h4 | software path, the checks of the waits, the swizzled copies and the frame file's frames | 138,059 waits, 932 copies and 316 frames compared, none different |
| k4 | Vulkan, `HALO2_PORT_VERTEX_CODE=check` | 3,914,724 blocks both ways, none different |
| win1 | the Windows image under Wine, software path, the checks of the code, the stream rows and the waits | 5,701,504 blocks, 84,812,430 vertices' reads and 153,568 waits compared, none different |
| c4 | Vulkan, the backend's check, before the triangles were left out | 737 frames and 737 depth buffers, none different (80 blended pixels one step apart, as in earlier rounds); it stayed in the title scene and never came to map C |
| c5 | the same with them left out | 884 frames and 436 depth buffers, none different (1 blended pixel one step apart); 737,962 triangles and 4,467 draws left out, in the title scene and the menus; it did not come to map C either |
| v5 | Vulkan, `HALO2_PORT_OUTSIDE` turned every four frames by a scratch build | 66 of 627 draws a frame left out; recording 5.4 ms a frame less, the frame's whole time not measurably changed |
| v6 | as v5, with the process's processor time at each frame | the same, 5.7 ms less |
| look5 | the easy run's opening level on Vulkan, the backend's check | 353 frames and 128 depth buffers, none different (8 blended pixels one step apart); 13,262 draws left out, 43,819 made |

The waits for every draw are gone, but the frame rate did not move here:
the drawing threads are short of processors on this machine, so the
device's thread now waits for a free place in the queue instead.

**What is left.**
- What made lane 3's first view take 2 to 3 s a frame is not settled, and
  its second one (volume 46's room) was not reached.
- A direction with 500 to 600 draws still costs twice one with 100: the
  host device pays for each draw. Draws next to each other with the same
  state could go as one.
- The notes' count of pixels drawn in memory is late between waits, until
  lane 2's queue can give it without one.
- The read of each 348-byte triangle in the record stays until lane 2's
  assembly hands the corners over (its round 255 does not).
- `host/stream_test.c` and `host/wide_test.c` do not build as Windows
  programs, so they were run on Linux alone.
- What the shorter waits give in frames a second has to be read on a
  machine with processors to spare.

### One frame in N drawn, visibility tests without a wait, and like draws made as one (round 371)

A long run nobody watches spent most of its time on pictures it threw
away: with every frame drawn on a busy machine the first level runs at
3 to 6 frames a second, four fifths of that the wait for the host's
driver. Lane 3 asked for a way out of that. And round 370 left open
whether draws with the same state could go to the host device as one.

**One frame in N drawn.** `HALO2_PORT_DRAW_FRAMES` (unset or `1`: every
frame, as before) takes a whole number N, for one frame in N, or a number
with an s after it, for one frame every so many seconds (`10s`, `0.5s`).
In a frame left out the game runs as it always does (its code, its vertex
data, its push words, the states it sets, the pace of its presents), and
the device passes over the draws and the clears before any vertex is run
(`graphics_frames.c`, `port_target_passed`). The frames that are drawn
are drawn whole, and the frame file and the window get those alone. The
first frame is always drawn, and so is the one `HALO2_PORT_FRAME_NUMBER`
names.

What a frame left out still does:
- it draws into swizzled targets: their pixels are textures the game may
  keep. On the first level that is 2 draws of about 570 a frame. Since
  round 375 only the first 32 of the frames that ask for one in a row do;
- since round 374 it draws into any other target but the frame's own that
  neither of the last two drawn frames drew into, and since round 375 only
  the first of the frames that ask for it in a row does (the last section);
- since round 375 it gives what it drew to the host device at its own
  present, without a wait;
- it runs the vertices of a program that writes constants, as a later
  draw may read them;
- it answers the window's events, and hands the last drawn frame's copy
  on to the frame file and the window once the host device has finished
  it, without waiting.

Everything else the game draws anew in every frame. A scratch count of
2,110 frames (the title scene, the menus and the first level) looked at
every read of a target as a texture or as the depth buffer: each was of a
target written in the same frame, but for eight reads of memory last
drawn into 895 frames before, which is memory used again. **Round 374
found that wrong:** the eight reads were the fade between two scenes. The
section on round 374 has the rule.

**What a run with frames left out has to mind.** The game reads its
gamepad once a frame. With every frame drawn on a busy machine a frame is
two game ticks or more; with frames left out it is one. So a push that a
script counts in the game's reads (the `r` steps) lasts half as long, and
one tuned to a slow run turns the view too little. Lane 3's easy campaign
stood still so at the second level's look tests; with those pushes counted
in ticks (`8t` and `12t` for `4r` and `6r`) it passed all four and walked
on at 655 s. Steps in ticks and in seconds are not touched by this.

Two drawn frames always lie an odd number of presents apart, so an even N
is taken as N + 1. The back and front buffers' memory change places at
every present, and the game knows which is which by the parity of its own
frame count, from which it also reads "the last frame" as a texture. An
odd number apart, that memory holds the last frame that was drawn. An
even number apart it would be a buffer nothing was ever drawn into.

**Visibility tests without a wait.** A frame left out draws nothing for
its visibility tests either; such a test answers the last count known for
the same slot of the game's table. While frames are left out no read waits
for the host's driver: a count not there yet is answered with the last
known one and becomes the slot's when it comes, even where its index has
gone to a later test by then. `HALO2_PORT_VISIBILITY_WAIT`: `0`, no read
waits in a run with every frame drawn either; `1`, every read of a drawn
frame's test waits, as before, with frames left out too. The counts go to
the brightness of the lens flares (function_020770) and to whether the
water is drawn (function_3c270; see round 379's section), never to the
game's rules, so a run
plays the same. With every frame drawn a scratch build turned the wait off
in eight frames of every sixteen: on the first level a frame took 234 ms
in place of 305 (71 less, +- 16, 82 pairs, load 42 to 106). The wait
stays unless asked away, as a flare's brightness may then follow a frame
or more late, by the host's pace.

Measured on the first level on this loaded machine, one frame in 11
drawn, load 67 to 137 on 32 processors: a frame left out takes 43 ms,
41 of them the game's own, most of that its 33 ms pace; a drawn one
179 ms, 126 of them the wait for the host's driver. With every frame
drawn a frame there took about 325 ms in another run, load 50 to 80. So
the level goes on at 18 frames a second in place of about 3. On the
software path, with one frame drawn every ten seconds, it went on at 25.4
a second over 370 s, where round 370 had 0.98 with every frame drawn. The
pictures that are drawn come out whole.

A quarter of the size, the other way lane 3 named, was measured and not
made. A scratch build cut every draw's rectangle to a quarter in eight
frames of every sixteen: on the first level a frame took 213 ms in place
of 330 (117 less, +- 26, 64 pairs, load 37 to 72). That is a third, where
a frame left out costs the device about 2 ms.

**Like draws made as one.** The host device does the same work at the
start of every draw command, however few triangles follow, and the game
gives many small draws in a row that differ in their vertices alone. The
vertices went through the vertex stage on the device's own thread, so on
the host two such draws are one longer list of triangles. A draw command
of the pixel stage is now held back until the next command. Where that is
a draw in the same pass with the same pipeline, scissor, blend colour,
stencil numbers, constants and textures, whose corners lie in the buffer
right after the last one's, its triangles are added to the held command
(`port_vk_held_takes`, `graphics_vulkan.c`). The triangles come in the
same order, and a blend that reads the pixel under it reads in that order
within a draw as between two, so no pixel changes. A draw that a
visibility test counts keeps its own command. `HALO2_PORT_VULKAN_MERGE`:
unset or `1` so; `0`, each draw its own command, as before.

It is exact, but it is not the gain round 370 hoped for. On the first
level 62.3% of the host's draws can go with the one before (86% in the
title scene); what sets the others apart is first of all their textures,
then the pipeline, the pass and a visibility test. Measured inside one
run with the merging turned every four frames (61 pairs on the level, 550
draws a frame, load 50 to 80): the main thread's recording takes 10.8 ms
a frame in place of 12.8 (2.0 less, +- 1.0), and the frame's whole time
did not measurably change (324.6 and 323.3 ms, +- 12.5). At the
0.7 to 1 ms round 370 counted for a draw, some 340 fewer commands would
have shown as 240 ms or more. So that is not the draw command's own cost.

What a frame does cost was read from the kernel's counts for each thread,
in the title scene (580 draws, 16 passes, load 57 to 64): the host
device's eight drawing threads take 515 to 570 ms of processor time a
frame. Each is on a processor 26% of the time, ready but waiting for one
27 to 32%, and asleep the rest, till the others finish a pass. They fall
asleep about 30 times a frame, two for each pass, and are pushed off a
processor about 350 times. With a quarter of the pixels a third of a
frame's time goes (above). So a drawn frame's time is first of all its
pixels, and on a full machine the threads' wait for a processor.

**The record from corners alone (for lane 2's call).** Lane 2 asked what
the record of a triangle weighed through 1/w still reads of the 348-byte
triangle: every corner's x, y, w, two colours, four texture coordinates
and fog, 336 bytes of it, all of them the vertex outputs' own numbers. z
is read only by a draw with its depth test on z. So three corner numbers a
triangle would do. One flag for the whole draw is enough: a scratch count
over the first level found 90.4% of 403,348 draws, with 97.3% of the
triangles, touched by no cut at all; the near plane met 9.2%, the guard
lines 0.3%, the depth range 0.1%. The record finds out itself whether a
triangle is weighed through 1/w.

**Lane 3's two views.** Round 370 measured the first (the hall past
volume 8): eleven directions, none slow by itself. The second, volume
46's room, was reached this time, in a scratch run that drew one frame
every ten seconds on the way and every frame there. At four directions a
frame took 1.3 s in the mean (median 0.65 s, the longest 13 s) and the
game made 2.45, 1.22, 0.26 and 0.79 ticks a second, which is what lane 3
saw. But the view is not a heavy one: 27 passes, at most 650 draws, and
about 260 ms of the host device's processor time a frame, half of what
the title scene takes. The kernel's counts for the threads say where the
rest went: over 14 stretches of 15 s, at a load of 95 to 175 on 32
processors, the eight drawing threads had 20% of one processor between
them and waited for one for 234%. Programs of other rounds at the
ordinary priority filled the machine, and the game's threads run at a
lower one. So a frame of two or three seconds there is a full machine,
not a slow direction, and turning the view away does not help it.

What it took to get there is of use to other runs. The driver looks at
the game once a second, which at 30 ticks a second is 30 ticks: the
player was dead before the driver saw the shield fall. The scratch copy
sampled every 0.12 s. It also kept the player's shield full and the
enemies weak by writing them into its own run, as the run had to stand
in a room, not to win its fights; so what it shows is the drawing, not
how far lane 3's driver gets.

**The checks.** The device's test passes with the same checksums and
depth words as before the round. Faults put into scratch copies, one at a
time, each caught by `frames_test.cpp`: an even N not made odd, the last
known count not answered, a swizzled target passed over, a clear not
passed over, a constant-writing program's vertices not run for a draw
from a stream, the last drawn frame's copy not handed on before the next
drawn one, and a count that comes after its index went to a later test
dropped. The first form of the test missed the last three of these, and
got a check for each. By `merge_test.cpp`: the pipeline, the scissor, the
stencil numbers, the textures, the constants with the samplers, and the
pass each left out of the comparison; the held command not given before a
pass closes, before the first geometry's draw, before the next draw, or
inside a query; the last draw's constants not kept; and a corner too few
added. A blend colour left out of the comparison is not caught, as it is
among the constants too and is compared there.

**Whole-game runs.** All headless, with the player's executable read in
place, on a machine busy with other lanes:

| Run | What | Result |
| --- | --- | --- |
| c0a | Vulkan, every frame drawn, a scratch count of the targets' reads | 2,110 frames; every read of a target written in the same frame, but for eight of memory used again |
| m0a | Vulkan, one frame in 11 drawn, 700 s | 838 frames drawn and 8,370 left out at one reading, 5,977,820 draws passed over, 12,342 made in frames left out (swizzled targets), 32,731 visibility reads answered with the last known count |
| m1a | Vulkan, every frame, the merging turned every four frames, 640 s | 537,024 draw commands, 320,318 draws added to the one before; recording 2.0 ms a frame less, the whole frame not measurably changed |
| c1 | Vulkan, one frame in five drawn, the merging on, the backend's check | 688 frames and 555 depth buffers compared with the memory, none different (646 blended pixels one step apart in 226 frames, as in earlier rounds' runs without the merging); 173,585 draws added to the one before in 65,198 commands; 689 frames drawn, 2,752 left out, on map C from about frame 1,650 |
| t8 | Vulkan, every frame of the title scene, the threads' counts | above |
| q2 | Vulkan, every frame of the first level, a quarter of the pixels in eight of every sixteen | 330 and 213 ms a frame |
| w1 | Vulkan, every frame of the first level, no visibility wait in eight of every sixteen | 234 ms a frame without the wait, 305 with it |
| s1 | software path, one frame drawn every ten seconds, 600 s | 25.4 frames a second on the first level |
| v1 | the easy campaign with lane 3's script, one frame every ten seconds | stopped at 1,250 s: the player stood still at the second level's look tests (above) |
| v2 | the same with the look pushes in ticks, to volume 46's room | the next level at 868 s, where lane 3's own runs came to it after 1,810 to 2,490 s; the room at 2,931 s; the numbers above |

**What is left.**
- The pictures of a drawn frame cost what they did. On this machine that
  is the shaders' work on the pixels and the threads' wait for a
  processor, not the number of draw commands.
- The read of each 348-byte triangle in the record stays until lane 2's
  call hands the corners over (above).
- The notes' count of pixels drawn in memory is still late between waits,
  until lane 2's queue can give it without one.

### Visibility reads and textures let go without a wait for everything, and the pixels' texture reads in the shaders (round 372)

Round 371 left two questions: whether visibility tests should answer
without a wait by default, and what can be taken off a drawn frame's
pixels in the shaders. Its lines of notes could not say which of the
backend's waits cost what, so the waits were counted by cause first.

**The waits by what asked.** Every wait for everything the host device was
given goes through `port_vk_flush`, which now takes the reason: the
present, a ring used up, the visibility tests, an image copied back, an
image's staging, carried bytes, an image let go, a texture let go, a
buffer made larger, a frame read back, the end. The notes list how many
there were and their time.

**What a late answer would show a player.** The counts go to the
brightness of the lens flares (function_020770) and to whether the water is
drawn (function_3c270: round 379), and nowhere else. The game reads a test's count two
frames after the test. Two ways to answer without a wait were weighed:
- the last count known for the slot (what frames left out do). A slot
  freed and given to another flare would be answered with the old flare's
  count: a flare behind a wall could shine through it for some frames,
  as a new flare's brightness starts at 0 and goes an eighth or a half of
  the way at each frame;
- "not there yet". The game renews the test just as the count comes, so
  with the host three frames behind throughout a flare would keep the
  brightness it had.

Neither is worth it, as the wait itself was not needed. When the game
reads, the test's own commands are finished: the device is never more
than two submissions ahead. The read waited because it had the host
device finish everything, the frame just given with it. So the reads
still wait by default and every count is its own test's, and a player
sees what was seen before. `HALO2_PORT_VISIBILITY_WAIT` keeps its values.

**The read.** What the host device has finished is read first. If one of
the test's queries is still out, the submission that holds it is waited
for alone, and only a read in the test's own frame has everything
finished (`port_vulkan_queries_settle`). The query pool became a ring:
before, its places were free again only after a wait for everything.
That alone brought little (run a2), because of the host's driver: its
call for a query's result comes back only once everything it was given is
drawn, also for a query long finished. In the new test such a read took
409 ms, about as long as the frame still being drawn. So the host device
now copies the counts into memory at the end of the commands that hold
the queries (`port_vk_queries_copy`), and a finished count is read there:
0.00 ms in the same test, with 304 ms of drawing still out.

Measured inside one run on map C, the old read and the new in turns of
eight frames (569 draws a frame, the same view throughout, 52 pairs, load
75 to 95): a frame takes 348 ms with the new read and 362 with the old,
15 less, +- 9; run a2's form with the driver's call gave 13 less, +- 10,
on 48 pairs. The drawing threads' time does not change. It is that little
because this host's drawing threads are what a frame waits for: with the
read's wait gone, most of it comes back at the next present. A host with
a graphics card of its own has the whole of it. The rings in parts
(`HALO2_PORT_VULKAN_RING_PARTS=1`) on top of the new read bring nothing
more (12 less, +- 7, against 15), so they stay off.

**Textures let go.** The backend keeps images for 256 textures. To make
room it lets the one unread for longest go, and before this round had the
host device finish everything first. The count by cause showed what that
costs: on the level after the second 3,317 such waits in 887 drawn
frames, 146 s together, more than any other cause. The texture let go is
most often one nothing has read for many frames. So each submission notes
the last draw begun by then, and a texture waits only for the submission
that holds the last draw that read it (`port_vk_texture_settle`); one
read by a draw still being recorded has everything finished, as before.
A draw's commands can go into two submissions, so the number of the
submission at the time the texture is looked up would not do.

Measured on the same level, old and new in turns of eight frames: in the
new way's turns 1,573 textures were let go, 1,453 with nothing left that
reads them and 120 after a wait for one submission, none after a wait for
everything, where the old way's turns had 1,427 waits for everything,
92.5 s. A drawn frame has 1.3 waits for the host device in place of 3.4
(0.9 in the half of the new turns that had the rings in parts as well).
The level is played, not stood in, so its frames differ more than map C's
do: over the 15 turns with old ones on both sides (frames that made a
pipeline left out) a frame takes 55 ms less, +- 28; the middle frame of
all of them 272 ms in place of 328.

**The texture reads' state in the shaders.** A pixel's texture read
depends on numbers that are the same for the whole draw: the two filters,
the address modes, whether the coordinates are in texels, whether the
image is one of bytes, whether its sizes are powers of two, whether it
has levels. The shaders read them from the uniform buffer at every pixel
and held every way of reading a texture behind branches, and llvmpipe
works out more than one way, as it takes eight pixels at a time. These
numbers are now part of a shader's key (`port_vk_fixed_of`), the shader
holds them as constants, and the host's compiler leaves out what the
draw does not do. What a read never looks at stays out of the key, so
draws whose shaders would be equal share one. No pixel changes.

Measured inside one run on map C, the constants on and off in turns of
eight frames, the same view throughout (569 draws a frame, 61 pairs, load
75 to 90): the host's drawing threads take 379 ms of processor time a
frame in place of 460 (81 less, +- 2, 18%), and a frame takes 400 ms in
place of 428 (29 less, +- 8). More
shapes are made for it: 214, and 216 pipelines, in run c1 against 129 and
131 in run a1, which had the constants off. Making them took 17.6 s of
c1's 900 and 19.4 s of a1's 660: each is made once a run, and the frame
that first needs it waits. No shape is let go, and one past the table's
room is left to the software path for the rest of the run, so the room is
now 2,048 shapes and 4,096 pipelines (512 and 2,048 before), for a run
through many maps.

**Where the pixels' time goes.** With the constants in, a run on map C left
one part of the pixels' work out of the shaders in every other turn (the
picture is wrong there). Of 356 ms of the drawing threads' time a frame
(8 threads, 14 or 15 pairs each):

| Left out | Time less |
| --- | --- |
| the texel reads (with the places and levels only they need) | 275 ms, 77% |
| the weighing of the colours and coordinates | 64 ms, 18% |
| the blend with the target's pixel | 10 ms, 3% |
| all of it (a constant colour) | 306 ms, 85% |

The parts overlap (without the texel reads most of the weighing goes too).
What is left without any of it, 56 ms, is the host's own: the triangles,
the depth test and the writes.

**Whole numbers in fewer steps.** Round 359's conversion of a float to a
whole number is right for every float and takes 19 steps. A texture read
made five a level (two sizes, two places, the level), and the weighing
eight. Most of those numbers are known to be whole and within a range, so
2 to 9 steps do (`port_small`, `port_step_whole`), and where the key
settles the address modes a place goes through wrap or clamp on its way
(`port_places_ids`) with no branch. A scratch program compared the steps
with the processor's conversion for every whole float, on twelve sizes:
none differed. By turns on map C (147 pairs) they take 14 ms less of the
drawing threads' time a frame (350 to 336 ms, +- 1, 4%); the frame's time
does not change measurably.

**Images of fours.** A filtered read weighs four texels of a level, and
each was a fetch of its own; a texel of bytes costs as much to fetch as
one of four floats (below), so it is the number of fetches that counts. A
texture's image now holds four texels in each: its own four bytes, those
of the texel after it, of the one below and of the one below and after, 16
bytes as before. One fetch brings all four.
- The image is made as if the texture repeats, so a wrapped axis on a
  power of two reads it as it is. A clamped axis has both places on one
  texel at its edges, where the weight now goes to 0, which gives the
  same value; one image does for both. A mirrored or bordered axis, and a
  wrapped one of another size, still fetches four times, each its first
  word.
- The bytes are those of the images of bytes: each channel's whole number
  over its divisor, checked texel by texel as the image is filled, and
  four floats for a texture where one is not. The shader makes the
  division of two multiplications and an addition, which gives the
  division's own bits for every value and each of the four divisors.
- Volumes, depth textures and render targets read as textures stay as
  they were.

By turns on map C (137 pairs, load 50 to 75) the drawing threads take 268
ms a frame in place of 333 (65 less, +- 1, 19%), and a frame takes 140 ms
in place of 152 (12 less, +- 2). It is on by default.

**The three together.** Run b9 turned all of it on and off in one run (map
C, 153 pairs, load 45 to 75): the drawing threads take 263 ms a frame in
place of 417 (154 less, +- 1, 37%), and a frame takes 153 ms in place of
191 (38 less, +- 2, 20%). The weighing's cheaper conversions were in both
halves, so the round's own part is a little more than that.

**Images of bytes, measured the same way.** Rounds 360 and 361 compared
whole runs with each other and got -3.5% to +13.2% for
`HALO2_PORT_VULKAN_TEXTURE_BYTES=1`. In turns of eight frames inside one
run (map C, 104 pairs) it takes 20 ms more of the drawing threads' time a
frame (359 to 379 ms, +- 1, 6%), and a frame takes 8 ms more, +- 4. It
stays off.

**The checks.** Every test passes with the same checksums and depth words
as before the round, with images of fours and without. Steps 47 to 49 are
new. The whole test takes about
half as long as before on this machine, as its frame tests' runs go three
at a time. Faults put into scratch copies, one at a time:

| Fault | Result |
| --- | --- |
| one of twelve numbers of the shader's key wrong: the two filters, a volume's third address mode, bytes, texels, one level, the mip filter, whether it reads its levels | each caught by `pixel_test.cpp` |
| the others: the first address mode, powers of two, a largest level past level 0, the level bias | not caught at first, as no draw had two different address modes or wrapped a texture of rows, and the levels' draws were flat, where the processor works the level out; each caught by the picture of squares added for them (step 48) |
| in an image of fours: the texel after the last, or below the last, not the first; the four in another order; the weight kept at a clamped edge; a mirrored axis, or a wrapped one of another size, read with one fetch | each caught by the picture of squares (the one below the last once its filters were dealt out anew) |
| a wrong divisor for a format, a division made of one multiplication too coarse, a corner's place wrong left of the window, no image of fours made at all | each caught by `pixel_test.cpp` |
| a small whole number's or a wrapped place's steps wrong | caught by the picture of squares |
| a volume's first two address modes left out of the key, so that a wrapped volume clamps | a mistake of this round itself, which every test passed: the volumes in them were read inside their edges alone. Run f1 found it on the level after the second. Caught by the 32 squares of a volume added for it, as is a wrong third address mode |
| a test's own commands not waited for | caught by `frames_test.cpp` |
| the query pool's places taken again before they are read | caught, by a check added for it (300 tests in one frame) |
| the counts copied to the wrong places | caught |
| the driver's call in place of the copied counts | caught (the read takes 409 ms) |
| a texture let go with no wait for its draw | the pixels are right even so, as this host's driver still reads the image; caught by the count of textures let go too early, which the backend keeps |
| a texture let go while its draw is being recorded | caught |
| a texture let go with everything finished, as before | caught |
| a texture's lock without its wait for the queued draws (with lane 2's round 256 laid over a scratch copy) | caught, 68 checks with the delay of step 47 and 67 without: this machine is loaded enough to show it either way |

**Whole-game runs.** All headless, with the player's executable read in
place, on a machine busy with other lanes (32 processors, load 50 to 110). The
map C runs up to b2 and c1 had the host device's 32 drawing threads, those
after them 8 (`LP_NUM_THREADS`), as the campaign runs did, so the two
groups' numbers do not compare with each other (the threads' processor
time a frame is about 7% less with 8):

| Run | What | Result |
| --- | --- | --- |
| c1 | Vulkan, one frame in five drawn, the backend's check, 900 s | 680 frames, 575 depth buffers and 353 images of swizzled targets compared with the memory, none different (247 frames with a few pixels one step apart, as in earlier rounds' runs); 944 textures let go, none too early |
| a1 | the visibility read before the counts were copied, by turns, every frame drawn, 660 s | 2,157 frames, most of them the title scene's |
| a2 | the same, every frame drawn from map C on, 900 s | 13 ms a frame less, +- 10 (48 pairs) |
| a3 | the visibility read with the counts copied, by turns, 960 s | 15 ms a frame less, +- 9 (52 pairs) |
| b1 | the constants in the shaders, by turns, 780 s | 81 ms of the drawing threads' time a frame less, +- 2 (61 pairs) |
| b2 | the images of bytes, by turns, 840 s | 20 ms of the same more, +- 1 (104 pairs) |
| d1 | the easy campaign to the level after the second, the visibility read before the counts were copied, by turns | 887 frames drawn there; no difference measurable (21 pairs, +43 ms, +- 38); the waits for textures let go found |
| e1 | the same, the textures let go by turns | 1,544 frames drawn there; the numbers above |
| b5 | one part of the pixels' work left out in every other turn, 900 s | the table above |
| b6 | the conversions, by turns, 860 s | 14 ms of the same less, +- 1 (147 pairs) |
| b7 | the images of fours, by turns, 860 s | 65 ms of the same less, +- 1 (137 pairs) |
| b8 | one part of a texel read left out in every other turn, with images of fours, 840 s | the table under "What is left" |
| c2 | as c1, with all of the round in, 900 s | 889 frames, 838 depth buffers and 511 images of swizzled targets compared, none different (337 frames with a few pixels one step apart); 1,099 images of fours made, none made again of four floats; 859 textures let go, all with nothing left that reads them |
| f1 | the easy campaign to the level after the second, the backend's check, one frame every 4 s, 1,500 s | 348 frames, 346 depth buffers and 352 images of swizzled targets compared; **17 frames different** on that level, about 137 pixels in each that the check describes, at most 5 steps apart and nearly all of those it names in the alpha alone: the volume's address modes (above), put right after this run |
| h2 | the same with round 371's code, 1,560 s | 374 frames compared, none different: so the difference was this round's |
| i1 | the same with the volume's key put right, drawing one frame in 45 s until the level loaded, 1,500 s | 40 frames compared, none different, up to the level's opening scene; its time ended before the place where f1's frames differed, so the fix is shown by the test alone |
| b9 | the constants, the conversions of the texture reads and the images of fours together, by turns, 780 s | 154 ms of the same less, +- 1 (153 pairs) |

That the volumes were the cause also shows in f1's notes, read every two
minutes: none of the first 258 frames compared differed, with 75 thousand
pixels read from a volume by then; the 17 came in the next 90, as those
pixels went to 5 million.

**What is left.**
- Run f1's way once more to the place where its frames differed, with the
  backend's check, to see the fix there too.
- A texel read is still most of a pixel. Run b8 left out one part of it in
  every other turn on map C, with images of fours (271 ms of the drawing
  threads' time a frame, 42 or 43 pairs each; the parts overlap, as a read
  with no places fetches one texel over and over):

  | Left out | Time less |
  | --- | --- |
  | the fetch | 74 ms, 27% |
  | the two places through the address modes | 47 ms, 17% |
  | the level of detail at the pixel | 31 ms, 11% |
  | the bytes taken apart and divided | 19 ms, 7% |

- The edges of the weighing are worked out in 64 bits. In 32 bits they give
  the same float for every triangle whose doubled area is below 2 to the
  38 square steps (a scratch program: 24.4 million edges, none different;
  above that 1.1 of 5.5 million were), so all but the largest triangles
  could do without, at the price of a second shape.
- A shape's first use makes its frame wait: about 0.1 s each here, seconds
  at a map's start.
- The level after the second reads more textures than the 256 the backend
  keeps, so it makes and fills images at every frame. They no longer wait,
  but they are still filled.
- A frame waits longest for a ring to come free, which is the host device
  still drawing the last one, over some 27 passes a frame.
- The read of each 348-byte triangle in the record, and the notes' late
  count of pixels drawn in memory, still wait for lane 2's calls.


### The stipple pattern's holes, draws by their triangles' places and the last run's shapes (round 373)

Round 372 ended with a fix that no whole-game run had shown, three things
other lanes waited for and four ideas for less work a frame. This round
took all of them; two of the ideas turned out to save nothing, and are not in.

**The volumes' address modes, seen in the game.** Run f1 of round 372 had
17 different frames on the level after the second, from a volume's address
modes missing in the shader's key. Run v1 went the same way to the same
place with the fix and the backend's check: 727 frames compared, none
different, with 10 million pixels read from volumes. Run v4
went there with this round's code: 1,285 frames, about 1,130 of them on that
level, none different, with 42.7 million pixels read from volumes.

**The stipple pattern.** The game fades an object in or out with a pattern
of 32 by 32 pixels, some of them holes, and turns the stipple on for it.
Neither path read the pattern, so such an object was drawn whole until it
was gone. Which bit goes with which pixel is written down in lane 2's
section ("The stipple pattern: which bit goes with which pixel"), and both
paths follow it: the word of the pixel's row on the target modulo 32, in it
bit 31 less the column modulo 32, 1 drawn and 0 a hole. In the backend:
- the game leaves the stipple on for most of its objects, nearly always
  under the pattern with no hole. Those draws go as before; only a draw
  whose pattern has a hole takes a shader with the test
  (`port_vk_stipple_of`, the shader key's `stipple`);
- the 32 rows go into the draw's uniforms, each turned round once, so that
  the shader takes a pixel's bit with one shift;
- the shader drops a hole at its start, before any texture read. So a hole
  writes no colour, depth or stencil, and no visibility test counts it.
In the test the two paths drop the same pixels (263,284 kept and 248,183
left out in 30 scenes), with lane 2's part laid over a scratch copy. In
the game, 144 to 191 draws of each run through map C's opening went through a
pattern with a hole.

**A draw by its triangles' places.** Until this round every triangle was
written out as three whole vertices, 348 bytes, and the backend read those
to make its own record of 160 floats. Lane 2's call
(`port_assemble_places`) now gives a draw's triangles as places among its
vertices, and the backend makes the record from the vertices themselves
(`port_vk_triangle_of_places`). A draw that any cut touches (the eye's
plane, the near plane, the depth range, the guard lines), lines and points,
and a draw the software path takes are written out as before; so is every
draw under the backend's check, as the software path draws it too.
`HALO2_PORT_PLACES=check` makes both and compares them byte by byte: 78,620
draws of the title, the menus and map C's opening, none different (run p2).
Without the check run s2 drew 97,756 draws of 4.7 million triangles so, and
the backend handed none back.
By turns on map C (14 pairs) the device's own thread takes 0.6 ms less a
frame, +- 0.4, of 19.5, and the drawing threads the same. That is little, as
round 372's record was made quickly already.

**The edges in nine steps: tried, measured and taken out again.** The
shader weighs a pixel by the triangle's edges, and the software path's edge
is a whole number of up to 41 bits that is turned to a float once. The
shader works it in pairs of 32-bit integers, about forty steps an edge.
Round 372 thought of 32 bits for all but the largest triangles. There is an
exact way for a triangle of any size: the parts of an edge that are the same
at every pixel go into the triangle's record, split so that each product and
sum in the shader is a float exactly and only the last sum rounds. That is
nine steps, and 160 million random edges gave the 64-bit edge's float every
time. But it saves nothing here: by turns on map C the old edges take 0.9 ms
less of the drawing threads' time a frame, +- 1.7, of 278 (13 pairs). The
nine steps read 24 floats more of the record, which costs what the thirty
steps saved. And with the longer record (184 floats in place of 160) the
corners' buffer was used up 0.50 times a frame in place of 0.37, a wait for
everything each time. So the shader and the record are round 372's again.
The picture of small triangles made for it stays (step 52), as it shows the
last bits of the old edges too.

**The two places of a texel through the address modes: nothing to gain.**
Round 372 measured 17% of the pixels' time for them, but by reading one
texel over and over, which makes the fetch cheaper too. This round took the
wrapped place, the common one, from a single sum in every other turn, which
is right for small coordinates alone and as cheap as a place can be. It
saves 2.1 ms of 278, +- 2.1 (13 pairs). So the places stay as they are.

**The last run's shapes, made ahead.** The backend makes a shader and a
pipeline the first time a draw needs them, and the frame waits. In round
372's runs that took 6.7 to 72 s of a run, and 2 to 16 s of one frame at a
level's start. Two changes:
- each new shape's pipeline was made twice: once to see that the host
  device takes the shader, and again with the draw's own state. The draw's
  own shows it as well, so the first is gone. Nearly every shape has one
  pipeline (206 shapes, 208 pipelines in one run);
- a run writes each shape it draws with to a file, `shapes.bin`, and the
  next run makes them on a thread of its own from the moment the device is
  created (`graphics_shapes.c`, `port_vk_shapes_main`). A draw then takes
  the pipeline made for it; if the thread is at work on that very one, the
  draw waits for it, and if it has not come to it yet, the draw makes it
  itself. The last run's shapes come first, in the order it first used
  them.

The file holds numbers of the backend's own (which steps a shader takes,
the blend, the tests), 512 shapes at most, and nothing of the game's. A
file cut off or damaged is mended, and a file that is something else is
left alone. It lies in the port's own folder, and only where that folder is
there already.

Measured on the way through the title and the menus to map C, one frame
drawn every 2 s, 9 minutes a run, at a load of 107 to 184:

| Run | Making pipelines | The largest frame's part |
| --- | --- | --- |
| s0: round 372's code | 38.1 s | 9.5 s |
| s1: this round's, no list yet | 26.3 s | 4.9 s |
| s2: this round's, on the list s1 left | 3.2 s | 1.3 s |

Of the 138 shapes on the list the thread had made 132 before a draw wanted
them. Run s2 drew 45 shapes that s1 had not met, and those are its 3.2 s.
The three went different ways through the opening, so s0 and s1 do not
compare exactly; what the list saves is far larger than that. The cost is
the thread's own work, on another processor, while the game starts.

**Smaller things.**
- The vertical blank's thread read its rate once, as it started, so a reset
  to another rate changed nothing. It is read at every blank now.
- A reset to another size kept the old frame buffers' memory for good. It
  is kept until a buffer of that size is made again, as the game's own
  views may still point at it, and is freed with the device.
- "Pixels drawn in memory" in the notes counts the pixels still in the
  software path's queue too (lane 2's `port_raster_queued_pixels`).
- `graphics.h` declares lane 7's two calls, `port_resource_unset` and
  `port_program_code_again_count`.

**The checks.** Steps 50 to 53 are new. Every frame, checksum and depth
word of the older steps is as it was. Faults put into scratch copies, one
at a time:

| Fault | Result |
| --- | --- |
| the pattern's rows not turned round, or one row off; the holes and the pixels exchanged; the stipple's state not looked at | caught by `stipple_test.cpp` |
| the pattern left out of the shader's key | caught by `stipple_test.cpp` |
| a record from places with two corners exchanged, or the third corner's fog from the second | caught by `pixel_test.cpp` and by `host/wide_test.c` |
| a side of the draw's rectangle wrong as triangles outside it are left out by their places | caught by `outside_test.cpp` |
| an edge's lowest 8 bits lost in the shader | not caught at first: no triangle in the tests was small enough to show them. Caught by the picture of small triangles added for it (step 52) |
| any made pipeline taken for any draw; another write mask in the record | caught by the runs of step 51 |
| a shader's number, which is another in every run, kept in the file | not caught at first, as the test's runs numbered their shaders alike. The first of them now draws one shape more, and it is caught |
| in the file: a damaged entry taken; the oldest run first; another kind of file written over; one shape listed twice | caught by `host/shapes_test.c` |
| the blank's rate read once; the old frame buffers never freed | caught by `device_test.cpp` |

**Whole-game runs.** All headless, with the player's executable read in
place, 8 drawing threads for the host device, on a machine busy with other
lanes (32 processors, load 90 to 184, and 41 to 50 for v4 and m3):

| Run | What | Result |
| --- | --- | --- |
| s0, s1, s2 | the title, the menus and map C, the shapes | the table above |
| p2 | the same, `HALO2_PORT_PLACES=check`, 540 s | 78,620 draws compared, none different |
| v1 | the easy campaign to the level after the second, round 372's code, the backend's check, one frame every 4 s | 727 frames, 723 depth buffers and 684 images of swizzled targets compared, none different (225 frames with a few pixels one step apart, as in earlier rounds) |
| v3 | the same way with this round's code, 2,050 s | stayed at the second level's start: 351 frames, 349 depth buffers and 299 images compared, none different |
| v4 | v3 again, with the script mended | 1,285 frames, 1,283 depth buffers and 2,057 images compared, none different (1,053 pixels one step apart); 148 draws through a pattern with a hole |
| m3 | split screen on a multiplayer map, the first one drawn under the check | 295 frames, 295 depth buffers and 222 images compared, none different (305 pixels one step apart); 175 draws through a pattern with a hole |
| tall | map C by turns of eight frames, load 98 to 126 | the times above |

Runs v3, v4 and m3 had lane 2's software path with the pattern laid over a
scratch copy, so the holes were compared too.

Five runs were lost to the load (m1, m2, p1, t1 and v2): the gamepad scripts
press their buttons at fixed times, and with the machine this busy a screen
came late and missed its press, so the runs stayed in the menus. The later
ones hold a press for 8 s or leave more time between two. One more (v3)
stood at the second level's start, as its script made that level's look
steps at a fixed time and the first level was still on then. A run's place in
the game was read from its draws and triangles a frame before its numbers
were used.

**What is left.**
- A texel read is still most of a pixel, and its fetch the largest part of
  it (round 372's table).
- The level after the second reads more textures than the 256 the backend
  keeps, so it makes and fills images at every frame. In round 372's run
  e1 that took 7 to 10 ms of a frame of about 570 there. Twice the room
  would end it, but on a software host the images lie in the game's own
  32-bit address space, about 1.4 MB for a texture of 256 by 256 with its
  levels, so the room stays.
- A frame waits longest for a ring to come free, which is the host device
  still drawing the last one.
- A draw with no pixel stage goes through the pattern on the backend, but
  not yet on the software path. Whether the game makes one was not
  counted.

### Lane 1's review of the backend, the alpha kill, and room for 1,024 textures (round 374)

Lane 1 read the backend as it was in round 372, with a checking layer of its
own under it, and found eleven faults. Each was checked against the code as
it stands now. All eleven were still there. Ten are mended here; the
eleventh, a coordinate that is no number, lane 2's round 260 mended for both
paths. A twelfth turned up while the tests were written.

| | The fault | Who meets it | The mend |
| --- | --- | --- | --- |
| 1 | a texture coordinate that is no number: a black floor on the software path, anything at all on a card | the second level and the fourth | lane 2's round 260: a place far off the texture |
| 2 | nothing put a pass after the commands before it, or before those after it, so a card may read a picture before its last draws are in it | a card | the passes say what they read and write (`port_vk_pass_order`), and two copies into one image have an order |
| 3 | the copy into the buffer of carried pixels and the fill from it had no order | a card | a barrier on each side |
| 4 | the memory the processor reads was asked for without the cached kind, and no barrier gave it the written bytes | a card | the cached kind first; one barrier at the end of each submission |
| 5 | of several cards the first was taken, which may be the slow one | a machine with two | a card of its own first, then one that shares the processor's memory, then any other |
| 6 | a newer image was looked for at a texture's first byte alone, so a cube map's other face, a smaller level or the lower half of a texture could show an old picture; the same for a lock | a game that draws there | every image over any byte of it (`port_vulkan_memory_range`) |
| 7 | two depth buffers of one size, read as colours by one draw, shared one image | the same | an image for each |
| 8 | the draws were counted in 32 bits: after about 28 hours of play every texture would be made again at each draw, while the card reads it | a long run | 64 bits |
| 9 | a texture that got no memory sent the later draws to the software path; a target that got none turned the backend off, and the pixels only the card held were lost | a full card | the textures no draw needs now are let go and the memory asked for again, then any kind of memory; before the backend goes off, its images and the carried pixels are brought to memory (`port_vk_go_off`) |
| 10 | after a lost device the objects were given back while it still worked on them | a lost card | it is waited for first |
| 11 | the alpha kill was not in the shader, so a texel with an alpha of 0 was drawn | an overlay of the game's (`function_052040`), and the shadow casters | `kill`, in the shader's key: the pixel is dropped once the stages have read, before the combiners, in a draw that writes the depth alone too |
| 12 | new: a depth buffer read as colours was turned from its bytes to numbers by the host device's own division, one step of 1/255 off the software path's in some pixels | a draw that reads one (random draws found it) | the port's own division, as for every other image of bytes |

**How each is held.** This host's driver works through its commands in
order, so a missing order shows in no picture. The tests look at the calls
instead: `host/vulkan_watch.c` stands between the backend and the host's
loader and follows what each command reads and writes (step 54). Each mend
was then taken out again, one at a time, and `watch_test.cpp` run:

| Taken out | Result |
| --- | --- |
| 2, the passes' order | caught: the watch names the two commands |
| 2, the order between two copies into one image | **not caught.** The backend was not seen to make two such copies with nothing between them, in the tests or in 40 random runs of 150 operations. The mend stays, as the rule asks for it |
| 3, either barrier | caught, each by itself |
| 4, the cached kind; the barrier at a submission's end | caught, each by itself |
| 5, the choice of the card | caught by the made-up cards |
| 6, for textures; for locks | caught, each by itself |
| 7, 8 | caught |
| 9, the second try; the pixels brought to memory | caught, each by itself |
| 10 | caught |
| 11, the kill; the kill in a draw that writes the depth alone | caught, each by itself, with lane 2's round 260 laid over (without it the part says it cannot tell) |
| 12 | caught by the random work |

**Left as it is**, of what the review describes without a mend: a shape or a
pipeline the host refused once stays refused; a draw split over two parts of
the ring whose second part fails is drawn again whole by the software path;
flares blink once if the backend goes off; the combiners' steps are not
marked to be kept apart (marking them all changed no pixel here). The shapes
kept from run to run (round 373) already make a card's shaders ahead.

**Room for 1,024 textures.** The backend kept 256 textures, and a texture
past them pushed out the one used longest ago. That is enough for the first
campaign levels. The fourth level reads more than 256 in turn, so nearly
every one was made again at its next draw. The same way through that level
at one drawn frame every 2 s, once with each room (each beside other runs, so the times are not
exact; the counts are):

| Room | Textures made | Pushed out | Time in textures, mean of a drawn level frame | median |
| --- | --- | --- | --- | --- |
| 256 | 11,993 | 12,147 | 310 ms | 25 ms |
| 1,024 | 1,981 | 980 | 18 ms | 2 ms |

The images are the reason not to keep every texture for good: 1,024 of them were
722 MB there. So there is a second limit, 768 MB of images, and past either
one the texture used longest ago goes. `HALO2_PORT_VULKAN_TEXTURE_ROOM` sets the
count (8 to 1,024; since round 380 the megabytes after a comma). The table's searches stop at the highest place used, so
a level with few textures costs what it did. The third level keeps 360 and
pushed out 186 with the old room, but not in its first view.

**The waits for a used-up ring stay.** On the third level 99 waits took 12 s
of 215 drawn frames, and nearly all of that is the host's software device
still drawing. Rounds 351 and 372 gave the rings parts and moved the same
wait to the next one; a larger ring would too. A card should draw
faster than the port writes; this machine has none to show it.

**The band of noise after a cut.** Lane 3's round 408 saw one frame of the
first level's opening with a band of noise at its top, on the backend, with
one frame drawn every 2 s. It was the switch for fewer frames
(`HALO2_PORT_DRAW_FRAMES`, round 371). At a cut the game keeps the old
scene's last picture in a target of its own and fades it into the new scene.
Where the cut fell in a frame left out, that picture was passed over, and
the next frame drawn read memory nothing was drawn into. Now a frame left
out draws into any colour target, but the frame's own two buffers, that
neither of the last two drawn frames drew into (`port_target_passed`). Two
frames, as some targets change places from frame to frame. The picture kept
is then the last drawn one, up to an interval older than the game's own.
Every frame drawn, the default, was never touched by this.
Seen in the game: run n2, the old rule with a print at every such read, has
the band in frame 7,789, the first drawn after the cut, and that frame reads
a picture of 640 by 480 asked for in frame 7,770, which was left out. Run n1
had it at the same cut. In run n3, with the new rule, no frame has it, and
1.5 draws and clears are made in a frame left out where 0.8 were.

**Whole-game runs.** All headless, with the player's executable read in
place, one drawn frame every 2 s (every 5 s in the campaign from its start),
6 or 8 drawing threads for the host device, on a machine busy with other
lanes (32 processors, load 50 to 100). Lanes 2 and 7's trees as they were
then, and lane 3's driver, were laid over a scratch copy.

| Run | What | Result |
| --- | --- | --- |
| fc | the easy campaign from its start, 75 minutes, the backend's check: the first level, the second, the third | 829 frames, 828 depth buffers and 1,481 images of swizzled targets compared, none different (525 pixels one step apart) |
| ff | the fourth level from a kept save, the check, 25 minutes | 355 frames, 353 depth buffers and 302 images, none different (372 pixels one step apart); the first room's floor is lit |
| s1, s2, s3 | split screen on three maps not drawn under the check before, 13 to 15 minutes each | 375, 294 and 343 frames, as many depth buffers, and 553, 145 and 174 images. s1 and s2: none different. s3: one pixel of one frame two steps apart in one byte, where the check lets a blended pixel be one step off; two draws blended there, each a step off, would do it, but it was not traced |
| fp | the fourth level, `HALO2_PORT_PLACES=check` | 261,228 draws by places compared with the triangles written out, none different |
| g256, g1024 | the fourth level with both rooms | the table above |

**Every draw of the game goes through a pixel stage** (all 1,084,185 of run
fc and all 279,420 of run ff), so round 373's question, whether a draw with no
pixel stage under a pattern with a hole is ever made, is answered: no.

**Lane 2's round 260 on the backend.** That round gives the software path
the alpha kill, the depth bias, a place for coordinates that are no number
and a finer step for a triangle's corners, and lets V1 + R0 in the final sum
reach 2 where the draw's flag leaves it open. The kill and the sum are in
the backend's shaders now. The draws by places (round 373) take the corners'
steps and the coordinates' rule from lane 2's own calls, so there is one
rule of each; a draw with a depth bias is written out as triangles, as
before round 373. Lane 2's calls are in the tree since, and with them lane 2's
own test of the faults
passes on the backend with the kill of a draw that writes colour, the sum
and a texture read by the draw into it added to its list: 12 parts,
46 checks. Two rules of that round change what this file says further up.
The depth clip control at 0 leaves out what lies outside the range (only
0x10 holds it at the ends), and the depth bias moves a triangle towards the
eye; `port/speed/README.md` has both, under "Choices".

**The sky.** The port has never drawn a sky: where one should be there is one
flat colour, in both paths alike, so no check could show it. There are two
causes, and neither is in the backend:

- The game keeps "this view has a sky" in one byte of its frame's record (byte
  0x15c, written with the bytes beside it). The game source defines the same
  byte a second time as a variable of its own (`g_48575c`), so the test before
  the sky's draws reads 0 for ever and `function_3ede0` is not called. Retail
  has one byte there. This is the game source's to mend.
- With the two joined in a scratch copy the sky's strips reach the device, 5 a
  frame, their w from 1.4 to 78 million. `function_4c690` sets the depth clip
  control to 0x10 for them, which holds a depth past the range at its end. The
  device does so with the depth test on z, but with the test on w it leaves
  out what lies past the far plane. That test is the software path's
  (`port_pixel_begin`), and the backend's shaders take the far plane from it,
  so one line there mends both. That the rule on w is the one on z is taken
  from the game's use of it and from the picture, not from a real console.
  Tried in a scratch copy of lanes 2 and 7's trees: the first of the three
  split screen maps (run s1's) has its clouds, 148 colours in a patch of 980
  pixels of sky where the runs before it had one flat colour, and 259 frames
  under the check have none different. The check that goes with it (a
  rectangle past the far plane, over a cleared depth and behind a nearer one)
  passes on both paths and fails on both without the line.

**What is left.**

- The sky's two mends, above.
- The water: some draws on four maps read a texture of format code 40, and
  texture mode 6 on stages 1 to 3. Neither path knows either; both read 0.
- Two copies into one image in a row wait for each other now, but no case in
  the tests or the game makes two, so nothing would fail without that wait.
- Run s3's one pixel two steps apart was not traced.
- No real card and no public validation layer has run any of this; the
  stand-in loader of step 54 knows only the rules written into it.

### Constants set as states, the blanks of a stop, frames left out, and the water (round 375)

**A pixel program's constants set as states.** The game gives a pixel
program its constants in two ways: in the record it hands over with the
program, and afterwards as render states, 10 to 17 for the first constant
of the eight stages and 18 to 25 for the second (`function_18ee0`). The
device kept the second kind as plain states that nothing read, so a draw
used what the record had held. Lane 7 found it by two faults of the
display, and its mend is in `graphics_state.c`: the two ranges go into the
kept program. Counted by a scratch build over the menus and map E, the same
two ways are used far beyond the display:

| What draws so | Draws |
| --- | --- |
| opaque surfaces and objects with a cube map | 1,239 (114,677 triangles), and 675 more of like kinds |
| see-through surfaces | 716 |
| glows, added to the picture | 656 |
| the display's flat pieces | 418 |
| one of the sky's added layers | 79 |

The alpha kill, the other setting of that patch (in the shaders since round
374), is on for the 128 x 128 target of an object's shadow (1,540 draws,
1,072,927 triangles) and for the display's shield bar (209 draws).

**The blanks of a stop.** The game takes a frame's length from the vertical
blanks counted since the last one, up to ten seconds. After a stop of ten
seconds in a call of the device it had all of them at once. Its own rules
do not run ahead (`function_146660` gives two ticks a frame at most), but
what goes by the clock did: the view turned by the stick, and the fades.
Now the blanks that fall while the game waits inside a call of the device
are held back once a quarter of a second of them has been given since the
last present (`PORT_STOP_NANOSECONDS`, `graphics_device.c`: 15 at 60 Hz).
Blanks outside those calls are never held, nor is the pace of the presents
changed. The waits marked so are those for the queued draws, for the host
device and for a pipeline being made. The frame's notes count the frames
that had blanks held and how many.

**Why the stops were so long.** Lane 3's round 409 saw stops of 10 to 25
seconds in the campaign with one frame drawn every ten seconds. Neither the
disk nor the shapes were it. A scratch build timed every draw of the drawn
frames on the fourth level, with the host device made idle before and after
each: in frames of 2 to 5 seconds no draw took more than a tenth of a
second. The time went before the first of them. A frame left out still
draws into the targets whose pixels a later frame may read, and what it
drew was given to the host device only when a frame was drawn or a buffer
ran out. So a drawn frame first waited for the work of some 300 frames
before it. These were the targets, over an interval of 260 frames:

| Target | Made in | Draws and clears |
| --- | --- | --- |
| 512 x 256, swizzled: the sky mirrored in the water (`function_3bd00`) | 260 frames | 2,860 |
| 512 x 256, swizzled: a copy of it for the water to read | 260 frames | 260 |
| 64 x 64, swizzled: the motion sensor | 266 frames | 9,379 |
| at a level's start, five targets in rows of the new scene | 230 frames | 7,572 |

The water comes into view, or a group of enemies on the sensor, and the
stops begin. Two changes:

- what a frame left out draws goes to the host device at that frame's own
  present, without a wait (`port_vulkan_give`), and is worked on while the
  game goes on;
- a target the game asks for in frame after frame is one it draws anew
  before it reads it, so not every frame left out makes it: one in rows is
  made by the first alone of the frames that ask in a row, a swizzled one
  by the first 32, and both again once two frames have not asked
  (`port_late_target_asked`).

What could go wrong is a drawn frame that reads a target whose last picture
was asked for in a frame that passed it over. A scratch build logged every
such read, in the first level's opening and on the fourth level with its
water: 88 of 11,217 reads of targets, all of one target, the 640 x 480
picture `function_13b90` keeps for a cut. The game copies the scene's
picture into it in every frame while a scene runs and reads it in the frames
after the scene's end. What they read is the last drawn frame's, the same one
as with round 374's rule: a frame left out does not draw the scene's
picture, so a copy made in it would be no newer. The frames around the cut
have no band of noise. With every frame drawn, the default, nothing of this
applies.

Measured on the fourth level from the same save, one run after another, the
scratch build turning the two changes off for the old way; one frame drawn
every ten seconds, four drawing threads for the host device, 32 processors
with other work on them. The figures are from frame 4,000 on, once the
fighting and the water have begun:

| | Load (median) | Frames a second | Drawn frames | A drawn frame, mean | Longest | Longest wait for the host device | Draws made in frames left out |
| --- | --- | --- | --- | --- | --- | --- | --- |
| before | 21 | 25.6 | 14 | 1.56 s | 3.32 s | 3.15 s | 77,434 |
| after | 19 | 29.4 | 20 | 0.14 s | 0.42 s | 0.20 s | 1,077 |
| before, no shapes file | 28 | 20.6 | 14 | 3.23 s | 6.13 s | 6.10 s | 53,803 |
| after, no shapes file | 29 | 29.0 | 15 | 0.27 s | 0.87 s | 0.27 s | 864 |

Another run of the old way, beside a second copy of the game, had a drawn
frame of 6.15 s, 6.02 s of it one wait. Lane 3's stops were longer still,
on a busier machine (load 34 to 147). The shapes file has no part in the
stops; without it a drawn frame takes about a tenth of a second more, for
the pipelines. The first frame drawn of the level takes 1.2 s now (1.4
without the file), where it took 2.6 to 2.8.

**A fog factor that is no finite number.** Lane 1's review asked what a
draw does whose fog factor is infinite or no number. The software path drew
black and the backend the fog's colour. Now the vertex stage makes such a
factor a number where it hands it on (`port_fog_end`,
`graphics_program.c`): plus infinity is 1, minus infinity and no number are
0. Both paths then draw the fog's colour. What the console does was not
found in the game, so this is a choice.

**Where the sky is right and where not yet.** With the sky's two mends of
the last section in a scratch copy, three maps were looked at from the
ground, on the backend and with the check. The sky's layers all
go to the 640 x 480 target, tested against the depth on w (less or equal),
with no depth written and the fog off:

| Map | Blend | Draws | Triangles | What it is |
| --- | --- | --- | --- | --- |
| E | source alpha, one less source alpha | 651 | 11,067 | the sky's layers of cloud |
| J | the same | 626 | 13,984 | cloud, the sun behind it |
| K | one, one less source alpha | 550 | 5,578 | a night sky's layers |
| K | source alpha, one less source alpha | 110 | 1,865 | |
| K | one, one | 69 | 545 | an added layer, with an alpha test |

| Run | Frames compared | Pixels one step apart | More than one step | Images of swizzled targets compared |
| --- | --- | --- | --- | --- |
| the title | 265 | 16 | 0 | none drawn |
| the menus and map E | 710 | 203 | 0 | 283, none different |
| the menus and maps J and K | 1,039 | 36 | 0 | 1,639, none different |

No frame differed. On map J the sky is drawn a second time into the
512 x 256 target, upside down, for the water. The sun's flares are drawn
over it as they should be. Without the two mends the sky is still one flat
colour on these maps: the first is the game source's (lane 5 has the
patch), the second is one line of `graphics_pixel.c` (lane 2's).

**What the water reads.** Four maps' water reads a texture of format code
40 and has texture mode 6 on stages 1 to 3. Neither path has them yet: that
is lane 2's rule to write, and this is what the game's own set-up says.

- Format code 40 is what the game's table of formats (`g_450768`) gives for
  its bitmap formats 22 and 23 when they are swizzled, 0x17 when they are
  in rows. `g_453550` counts 16 bits a texel for both. So a texel is
  two bytes.
- `function_3c650` sets four states on each of the stages 1, 2 and 3 before
  the water is drawn: a matrix of two by two. With h the heading of the
  view plus the material's own angle (+0x8c), and k the material's number
  at +0x68 for stage 1, minus the one at +0x6c for stage 2, and the one at
  +0x70 for stage 3, it is

  | State | Value |
  | --- | --- |
  | 00 | k cos h |
  | 01 | k sin h |
  | 10 | - k sin h |
  | 11 | k cos h |

- That is a turn about the up axis and a scale, which fits the public rule
  of an offset texture read: with (du, dv) the two bytes of stage 0's
  texel, each from -1 to 1, the coordinates of the stage become
  u + M00 du + M10 dv and v + M01 du + M11 dv. That the mode is this one
  is taken from the shape of the matrix and is not proved.
- A material can set the same states itself, from the map's data: the table
  `g_46703c` names states 22, 23, 25 and 24 for the matrix, and 26 and 27,
  which look like a scale and an offset for the brightness (`function_1ab50`,
  `function_18560`).
- The water is drawn by `function_3c3c0`. `function_3d000` gives its vertex
  program five constants, -75 to -71: a direction mapped to 0 to 1, the
  scale and the offset of a depth range, a colour and other numbers, and
  sets the fog colour. The pixel program comes from the map.
- What it reflects is the 512 x 256 target above.

**The checks.** `watch_test.cpp`, `pixel_test.cpp` and `frames_test.cpp`
(step 55). Each mend was taken out again to see its check fail:

| Taken out | Fails |
| --- | --- |
| the constants' first range not taken in; the second's from the wrong state; the range one state too long | `pixel_test.cpp` |
| no limit on the blanks of a stop; the mark on the wait for the host device, or on a draw, left out; the count set back at a present only | `watch_test.cpp` |
| the fog factor's rule, one vertex at a time; four at a time | `pixel_test.cpp`; the test of the vertex programs' own code (1,532 vertices differ) |
| a frame left out gives nothing at its present | `frames_test.cpp` |
| a target in rows made in every frame left out; a swizzled one so | `frames_test.cpp`, two checks; one check |

The wait at exit for the last frame's file goes by the steady clock on
Linux now, not the calendar's, which lane 12 asked for. On Windows it stays
as it was until that lane's call is in every build. It passes the tests of
the frame file, but no run changed the clock under it.

**What is left.**

- The sky's two mends, in the game source and in `graphics_pixel.c`.
- The water: texture mode 6 and format code 40, above. The shader half waits
  for the software path's rule.
- A drawn frame at a level's start still takes longer than the others: the
  host compiles each shader's code at its first use, 0.1 to 0.7 seconds of
  processor time a draw. The shapes file saves the backend's part of that,
  not the host's.
- Two copies into one image in a row wait for each other, and nothing would
  fail without that wait (round 374). One pixel two steps apart in round
  374's run of map I was not traced.
- No real card has run any of this.

### A graphics card lost and opened again, a PC that slept, and the water's shader (round 376)

**A lost card.** A driver that is updated or started again, a PC that
slept, a card that hung or was pulled out: each makes the host's Vulkan
calls answer that the device is lost, and nothing made on it can be used
again. The backend then turned itself off, and the software path drew until
the next start of the game, many times slower (lane 1's review, its round
276). Now (`graphics_vulkan.c`, "a lost device"):

- The call that hears of it says so on the standard error, with the card's
  name and what failed. A failure that may only be a sign of it (a lock, a
  buffer that cannot be made) asks the device first.
- The software path draws the rest of that frame. The frame is not shown and
  not written to the frame file: what the card had drawn of it is gone.
- At the end of its present, where no call of the backend is under way,
  everything made on the lost card goes and the card is opened again as at
  the start. The next frame's draws fill the textures and targets from the
  game's memory as they need them, and the shapes' list makes the pipelines
  again (round 373).
- Where the card is not there yet, it is asked for again after 1, 2, 4 and
  8 seconds and then every 15, for as long as the game runs. For the first
  ten seconds only the card that was lost is taken, so that one whose driver
  is being replaced does not lose its place to a slower one. (After them any
  device was taken, the processor's own driver too, and the card was never
  asked for again: round 379's section has the rules since.)
- A card lost five times, each within a minute of its opening, is given up:
  something the port asks of it brings it down.
  `HALO2_PORT_VULKAN_AGAIN=0` gives up at the first loss, as before.

A player reads one of these:

| Line | When |
| --- | --- |
| the graphics card was lost (NAME: WHAT). A driver that was updated or started again does that, or a PC that slept. | at once |
| the processor draws until the card can be opened again | with it |
| the graphics card is open again (NAME) after N s, at try K | when it is |
| the graphics card cannot be opened yet (WHY): it is tried again every few seconds | once, at the first try in vain (round 379 has three lines more) |
| that was the 5th time, each within a minute: the processor draws from here on. A new start of the game tries the card again | when it is given up |

What cannot be had back is what only the card held: a target the game drew
once and reads ever after has in the memory what was there before that
draw. The targets the game draws in every frame are whole at the next one.
A visibility test whose count was still out keeps its last known count,
where 0 would have put a light out for a moment.

**A PC that slept.** The vertical blank's thread waits for each blank's own
time and makes up for one it wakes late for, so that a busy computer loses
none. After a night asleep it gave every blank of the night at once: lane
1's review counted 191,004 in the first second, and the game's clock ran
through them. Now a thread later than a quarter of a second
(`PORT_STOP_NANOSECONDS`, the most a stop in the device's calls may give,
round 375) goes on from now (`port_vblank_missed`, `graphics_device.c`).
The blanks missed are neither given nor counted.

**The water.** Its pixel stage has texture mode 6 on stages 1 to 3, fed by a
texture of pairs of bytes on stage 0 (format code 40). The rule is lane 2's
round 261 (`port_pixel_push`, `graphics_pixel.c`), and the backend's half
follows it step for step: with (a, b) the blue and the green of what the
feeding stage read, a stage reads its flat texture at

    u / q + (M00 a + M10 b),   v / q + (M01 a + M11 b)

with its level of detail that of its own coordinates, without the push. The
four numbers go in the uniform buffer's vectors 42 to 45, which nothing
used. The backend draws a draw when the game makes it, so it reads them from
the device's states there. The parts of a pair are signed where the stage's
colour sign says so. That makes 16 kinds of one format, so a texture's image
is told from another's by its kind too: the same bytes may be read both
ways. Such a texture's image holds four floats a texel. Until lane 2's round
is in a tree, its software path does not know the mode, no draw comes with
it, and this half lies still.

Compared in the game, with the check on every drawn frame and lane 2's round
laid over (a drawn frame every 8 seconds; "stage draws" are the texture
stages in mode 6 that were drawn):

| Map | Frames and depth buffers compared | Different | Stage draws | What was in view |
| --- | --- | --- | --- | --- |
| G | 70 and 70 | none | 103 | open water, rippled, with the sky in it |
| J | 124 and 124 | none | 13 | the sea, in five drawn frames |
| F | 284 and 282 | none | 17 | the mode's draws on the way; the level's own water was not reached |
| I | 149 and 149 | none | 22 | no open water |

At most 195 pixels of a run were one step apart in a byte, none two.

**What the tests notice.** Each of these was taken out or put in once, to see
the test fail:

| Change | What says so |
| --- | --- |
| the frame a card was lost in is shown | twelve of the thirteen lost-card cases: the frames held back are too few |
| the question to the device where something could not be made | the case "image": the card is never opened again |
| the last known count of a visibility test | three cases: a count of 0 |
| the ten seconds for the same card alone | the case "other": the wrong card is taken |
| the state of the visibility tests' pools at the start | nine cases end in a crash |
| the samplers, or the command buffers before what they name | the watch: something left over, or destroyed while in use |
| the blanks missed in a sleep | the stopped run: 181 at once |
| the pair's two parts, or two of the four numbers, exchanged | the water's test, part one |
| q left out; stage 0 always the feeding stage | the water's test, part one |
| a texture's kind left out of its key | the water's test, part one |

Four of the resets at a new opening may be taken out one at a time and
nothing changes, as another one does the same work: the textures' count, the
state sent last, the pass left open and the memory's epoch.

**A level's first drawn frame.** Asked: does making the pipelines of the
shapes' file (round 373) before the frame take them out of the game's time,
and does a real driver have the same work? Measured on the software host,
each draw of the frame timed by itself, with the first use of each pipeline
kept apart ("first uses") and beside it what the same draws take later:

| Frame | Shapes' list | Host's own store of code | Load | Making pipelines | First uses | The same draws later |
| --- | --- | --- | --- | --- | --- | --- |
| a level's first, 39 first uses of 551 draws | none | none | 80 | 1.8 s | 20.6 s | 0.05 s |
| the title's first, 26 of 322 | none | none | 95 | 1.3 s | 16.4 s | 0.17 s |
| the title's, 22 of 456 | there | none | 60 | 0.0005 s | 8.3 s | 0.10 s |
| the title's, 21 of 253 | there | empty, being filled | 50 | 0.0004 s | 5.0 s | 0.07 s |
| the title's, 21 of 313 | there | filled | 66 | 0.0006 s | 0.5 s | 0.31 s |
| the title's, 21 of 405 | none | filled | 70 | 1.1 s | 0.6 s | 0.22 s |

- The list takes the making of the pipelines out of the frame, 45 to 50 ms
  each. That is the part a real driver has: it makes a pipeline's code when
  the pipeline is made. (That is how the interface is meant to be used, not
  a measurement: no computer here has a card.) So with one, a level seen
  before starts without that stop.
- The software host puts its own code off to a pipeline's first draw, where
  no list reaches it: 0.4 to 0.6 s a shape on a busy computer. It keeps that
  code in a store on the disk, so each shape costs it once for each PC. A
  run that hides the store, as many of this folder's measurements do, pays
  it every time.
- What no list of the last run can hold is a level never seen. Its pipelines
  are made at their first draws. A list made once from all levels and sent
  along with the port would cover those.

**What is left.** A lost card on a real card and driver: here the stand-in
loader of the tests loses it. The water in this tree by itself, once lane
2's round 261 is in it (it is, since). A list of all levels' shapes. The new
start of `graphics_memory.c`, which went in round 380: every tree has the
runtime's.

### A level's shapes made before its first frame, pipelines given back, and counts that come round (round 377)

**What a level can draw with.** The list of shapes a run leaves behind
(round 373) helps with a level this computer has drawn before. For a level
never seen, no list can be sent along with the port. But once the game has
loaded a level, everything its materials draw with is in memory: the
player's own data, on the player's own computer. `graphics_level.c` goes
through it at the first clear after a level has come, behind the loading
screen:

- The game's table of loaded tags names every material; a material names its
  bitmaps and its template; the template has for each layer the game draws
  in one pass or more, and a pass its pixel program, its render states and
  its stages' states. The file sets the device's states as the game would
  for each pass, asks the backend for the shape's key as at a draw, and puts
  the states back. Nothing is drawn, and nothing of the data is kept,
  written or told on.
- What the materials do not say is taken as the game's drawing has it: the
  stencil, the stipple and a target without a depth buffer by the layer, the
  textures the game sets itself (a light's, a surface it has drawn into) by
  their kind, and how many lights a program put together from parts is for in
  each of its ways. Every pass has a rank, how far it is from the likeliest
  way, and the likeliest are made first.
- Every address is looked at before it is read. A table that does not lie in
  the game's memory ends the pass, not the game: the test damages the tables
  in 4,000 ways.
- The game's own names for the five places are weak in the file: a program
  without the game has no level, and nothing happens.

The backend then makes the pipelines with half of the processors, eight
threads at most, while the game waits: four seconds at most, and never
longer than the work takes. What is left when the time is up is made by one
thread beside the game. The wait counts as a stop (round 375), so the game
is given a quarter of a second of blanks for it, not all of them.

**Open shapes.** The first form of this caught fewer than it should have,
and 15 of its 21 misses in map B were one and the same thing. The game draws
with a small copy of a bitmap, one level alone, until it has read the whole
of it from the disk, and since round 372 a shape's key says how each stage's
levels are read. So one material came in as many shapes as its bitmaps had
states, and which of them the first draw would want nobody can tell. The
shapes made ahead now leave that part open (`PORT_FIXED_LEVELS_OPEN`): their
shaders read those numbers from the uniform buffer, where every draw has
them. A draw whose own shape is not made yet uses the open one at once, and
the thread makes its own beside the game; a few frames later the draw goes
over to it. The two draw the same pixels: the test compares each of 49
shapes drawn both ways, and with the software path.

Counted on whole-game runs with an empty list: the shapes a level's draws
asked for that a material had, and how many of those a pipeline was ready
for. "All" works the shapes out again from the same level's memory, as a
graphics card would have them:

| Map | Shapes drawn with | All: made, of them ready | Up to 400 made: ready | 128 made (the software host's default): ready |
| --- | --- | --- | --- | --- |
| A (the menus) | 43 | 409, 43 | 43 | 20 of 28 in a run of its own |
| B (the first level) | 83 | 727, 82 | 77 | 51 of 87 in a run of its own |
| I (by the lobby) | 121 | 626, 114 | 100 | 27 of 70 in a run of its own |

The runs with up to 400 made came before the last addition, the passes on a
target without a depth buffer (23 to 38 shapes a level), and so did map I's
with 128; the others have it. (Round 378: the runs counted here as map I's
were not all of one map: the lobby's list had moved on by the time some of
them chose from it. Round 378's section tells each map by what the run
loaded.)

The time map B's draws spent making pipelines in its first 40 seconds went
from 5.4 s to 0.5 s, with 3.5 s behind the loading screen before it (up to
400 made, a busy computer). All 689 took under 7.5 s with eight threads.

**What is not caught.** The game's own fixed programs come with no material:
13 to 26 of a level's shapes. The list of the run before has them from the
second start on; on a computer's very first start each is made at its first
draw, many of them in the menus. And a few of the materials' are missed,
most on map I: a stipple on a layer that has none elsewhere, a surface read
in another way than the likeliest, a bitmap of a format with other divisors.

**On the software host.** The list and this take the making of the pipelines
out of the game's time. The software host puts its own code off to a
pipeline's first draw, as round 376's table shows, where no list reaches it.
A graphics card's driver makes the code when the pipeline is made. No
computer here has a card, so that this helps a player is what the interface
is for and not a measurement.

**Pipelines given back.** A pipeline keeps the host's memory: 2.5 MB each on
the software host as made, more once it has drawn (lane 8 counted 5.4 MB a
shader over an evening). None was ever given back, so a run grew with every
level. Now a pipeline no draw has used for ten minutes goes (since round 379
not on a card with room, nor one made for the level that is played); and with more
than the room full (1,024 on a card, 160 where the processor draws) those
longest unused go, but none used in the last twenty seconds. Both only after
thirty presents without it, and once the host device has finished the last
commands that use it. A shader goes with its last pipeline. If a draw wants
one again it is made again, or taken from its open shape. On Linux the C
library kept what the software driver let go of; it is asked to give it back
to the system (`malloc_trim`, which only a processor's driver needs).

Seven levels one after another, each with 24 materials of its own, on the
software host (step 59), the program's memory after each in megabytes:

| Level | 1 | 2 | 3 | 4 | 5 | 6 | 7 | the first again |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| room for 96 pipelines | 241 | 274 | 261 | 264 | 272 | 276 | 264 | 264 |
| every one kept | 165 | 234 | 302 | 370 | 439 | 507 | 576 | 576 |

**Counts that come round after days** (lane 8's round 352 found them). The
backend numbers its submissions and its visibility tests' queries, and
compared the numbers as if they never came round: at 60 frames a second and
one or two submissions a frame that takes a year or two, and after it every
submission passed for finished. They have 64 bits now. The vertical blanks
are counted in 32 bits, as the game reads them, and come round after 828
days: a frame that was late just there waited for all of them again. The
wait goes by the difference of the two numbers now. A visibility test's
number passes 0 by, which means no test. The sleep's half of lane 8's mend is
round 376's, as it was.

**What the tests notice.** Each of these was put in once, to see the test
fail:

| Change | What says so |
| --- | --- |
| the submissions' numbers in 32 bits | step 58: 85 of 160 counts wrong |
| the blanks compared as before | step 58: the program hangs, and its alarm ends it |
| the layer's stencil left out | step 59: three shapes a level made at a draw |
| the pipelines given back not destroyed | step 59: 295 MB more |
| a pipeline given back without asking whether it is still in use | step 60: the watch names it |

**What is left.** The game's own fixed programs on a computer's very first
start (done in round 378). A card's own time for a level's shapes. The order of a level's shapes
where only a part is made: in map I the first 128 hold 57 of the 121 a run
drew, and in the run with 128 made 27 of 70 were ready.

### The game's own passes on a very first start, the likeliest shapes first, and a rule nobody checked (round 378)

**What the game draws with no material.** Round 377 left 13 to 26 of a
level's shapes to their draws on a computer's very first start: the
pictures of the menus, the loading screen and the films, the glow and the
blur over the whole picture, the fog, the sun and the lights' flares, the
letters over the game, the scopes, a player seen through a wall. No
material names them; each comes from a function of the game's own code that
puts a pixel program together, sets the states and draws a rectangle or a
few. So they are known before the game has loaded anything.
`graphics_own.c` holds them as a table: 49 programs, 62 ways to draw with
them, and the fog's ramp, which the game puts together by how steep it is,
in 22 forms. The program is written without its constants, which belong to
a draw and not to a shape; which kind of picture a stage reads, where the
function takes it from its caller, was seen in whole-game runs.

The device's states are set from a row as they are for a level's pass, the
backend's own code makes the key from them, and they are put back. The list
gets them at the first clear with a depth buffer, after the file's shapes
(a second start has most from there) and before a level's, and the one
thread makes them beside the game while it still reads its files. When a
level comes, those it can draw go on the list again, before the level's own
shapes, where they were given back since.

- **Ranks.** 38 of the 84 were drawn on more maps than one; the others on
  one alone, or they are known from the code alone. Where the processor
  draws only the 38 are made (a pipeline costs 2.5 MB there), on a graphics
  card all (`HALO2_PORT_OWN_SHAPES`).
- **Kept.** The first form gave them back with the rest: in the menus those
  of the levels lay unused, went after 20 seconds when the room was full,
  and the next level made 9 to 14 of them at its draws again. Now they do
  not go for the room's sake, only after ten minutes; and the number of a
  level's shapes the processor makes went from 128 to 120, so that both fit
  in the room of 160.
- **Checked against runs.** In 34 logged runs, ten of earlier rounds and 24
  of this one, every shape drawn without a material (65 different ones) is in
  the table. The last five to come in were a light's rays, met 4,492 frames
  into a level. What the table leaves out is known too:
  the drawing of plain lines, two effects over the picture that no run has
  met, and the passes whose states come from their callers.

Counted on whole-game runs with an empty list, as on a computer's very first
start, where the processor draws; one run for each of B, G and I, before this
round and with all of it, the menus in each of them:

| Map | The game's own shapes made at their draws: before, now | The materials' different shapes with a pipeline ready at their first draw: before, now |
| --- | --- | --- |
| A (the menus), three runs | 56 of 56, 1 of 53 | 57 of 80 (71%), 64 of 80 (80%) |
| B (the first level) | 15 of 15, 0 of 16 | 27 of 52 (52%), 46 of 77 (60%) |
| G (by the lobby) | 14 of 14, 1 of 13 | 23 of 49 (47%), 29 of 49 (59%) |
| I (by the lobby) | 13 of 13, 1 of 13 | 19 of 52 (37%), 27 of 45 (60%) |

(No two runs draw the same: a run of B, G and I each with nearly all of it had
55%, 62% and 56%.)

**Given back and wanted again.** Reading the list's code for this showed
that round 377's giving back had left gaps, all of them after a while of
playing or on a second start:

- A shape of the file's list whose pipeline had been given back was found
  there again, gone, when a level came or a draw asked for it. The draw's
  request then went on the list a second time, behind the first, where
  nothing ever looked. So a level played on a second start, left and come
  back to, made every shape at its draws: 49 in step 62's program, 0 now.
  An entry whose pipeline is gone is now made once more where it stands.
- With a full list from the file, the game's own shapes had no room at the
  start; a level's arrival now lists them with its own.
- A draw that was still using the open shape when a level came lost its
  request with the last level's list and made its pipeline itself. It asks
  again now.
- A pipeline that was still there when a level came, but unused for long,
  went moments later, just before the level's first draw with it. A level's
  arrival now counts as a use of every pipeline it may draw with.

**What this computer has drawn before.** On a second start the kept list
knows a level's shapes, but not whose they are. They were made at the start,
lay unused in the menus, and with the room full they went after 20 seconds:
in a run of map B 52 of them were made at their draws again. Now, when a level
comes, each pass of its materials is compared with the list. The shapes there
that a pass may come to are made once more, before all the others, as
nothing is surer to be drawn. After them come the open shapes of the same
passes, and then the rest in the order below, until there are 120. The open
ones are needed too: the first form left them out where the list knew
something of the pass, and in the menus' first frame 14 shapes that came in
another form than the list's, with the small bitmaps the game draws with
until the whole ones are read, were made at their draws. (The level's tables are gone through three times for it, 37 to 214
ms together in the runs below, on a busy computer; with no list, once.)

Counted on second starts, each with the list its first start left; one run
each, with the menus in each of them:

| Map | The materials' different shapes with a pipeline ready at their first draw |
| --- | --- |
| A (the menus), three runs | 78 of 79 (99%) |
| B (the first level) | 43 of 51 (84%); without this 42 of 76 (55%) |
| G (by the lobby) | 45 of 50 (90%) |
| I (by the lobby) | 43 of 52 (83%) |

The list was read only as far as the room, 160 shapes where the processor
draws (whole since round 379). Of map B's 14 made at a draw in that run, every form counted, 13
stood behind that place, on a list of 175.

**The likeliest first.** Where the processor draws, only a part of a
level's shapes is made, so their order decides what helps. Until now a
pass went by how far it is from the likeliest way of its layer, and by how
many materials share it. Which of a material's facts tell whether a pass is
drawn was counted on four maps, from the level's memory and the shapes the
runs drew:

- the layer, together with its stencil and its stipple: in some layers three
  or four passes in ten are drawn, in others not one in fifty;
- in the layer drawn with the light map, which of the pass's
  implementations it is: the first (the level's own ground and walls) and
  the third (the objects') are drawn often, the second and the fourth
  seldom;
- whether the pass turns the depth test off itself;
- a lesser level of detail, or a second way through a program, seldom;
- how many materials share a pass: next to nothing.

`port_level_chance` makes a percentage of these, and the passes go by it,
then as before. The different shapes a run drew that are among the first so
many of the list, worked out from the same memory for both orders:

| Map | Drawn by a run | First 60: before, now | First 120: before, now | First 160: before, now |
| --- | --- | --- | --- | --- |
| A (the menus) | 28 | 13, 16 | 20, 23 | 22, 26 |
| B (the first level) | 71 | 24, 29 | 41, 40 | 44, 48 |
| G (by the lobby) | 47 | 14, 22 | 25, 32 | 29, 37 |
| I (by the lobby) | 47 | 13, 22 | 22, 30 | 22, 31 |
| together | 193 | 64, 89 | 108, 125 | 117, 142 |

The percentages come from the same four maps. Worked out from three of them
and tried on the fourth, such rules hold about 120 of the 193 in the first
120, not 125: a level not among the four gains less than the table shows.

**The likeliest kept.** The runs showed a second loss: up to nine shapes a
level that had been made ahead, the likeliest of all among them, were made
again at their first draw some minutes in. With more pipelines than the room
of 160 those unused for 20 seconds go, the longest unused first; a level's
all came at the same moment, and of equals the first on the list went, which
is the likeliest. Now of equals the least likely goes.

**A rule nobody checked.** The backend remembers the state it sent last,
the pipeline among it, and leaves out what is already set. When a pipeline
is given back, a new one may get the same handle, so the state is forgotten
then. Leaving that line out changed no test, and the reason is that it can
change no picture: a pipeline goes only when the host device has finished
with it, and a command buffer that is begun forgets the state as well. The
line guards a rule that later changes could break. So the check asks for the
rule itself (`port_vulkan_state_stale`): after each present, whether the
state remembered names a pipeline that is gone. The first two forms of the
test did not see the fault either: reading the picture back drops the state
too, and the host device had not finished the frame. Now a level is drawn,
nobody reads it, and 80 presents go by, twice (step 62).

**Numbers C leaves open** (lane 7's round 353). A vertex program adds its
address register to a constant's number, and that register can hold a
number no whole one can: an infinity, or none at all. What C makes of such
a one is the compiler's affair. Now any address that leads out of the
constants from every one of them is one below them all
(`port_address_step`, in the four places of lane 7's patch and in a fifth,
the loop for constants with an address in the rows' code). And a stream's
place is counted as a whole number, not as a pointer past the end of the
address space. Step 63 runs the host programs on a build that stops at
either.

**The counters of round 372 told right.** `graphics.h` said of the two
counters of texture reads by their level that together they are all reads.
They are not: a read whose level cannot matter is in neither (lane 2's
round 261 noticed).

**What the tests notice.** Each of these was put in once, to see the test
fail:

| Change | What says so |
| --- | --- |
| the game's own passes given back for the room's sake | step 61: every one of the 38 made at its draw |
| a level's arrival does not bring them back | step 61: 38 and 77 made at the second draws |
| a shape of the list that is gone stays gone at an arrival | step 61: 38, 78 and 56 made at the second draws |
| the game's own not listed at an arrival when the file filled the room | step 61: 26 made at the second draws |
| what the list knows of a level not made for it | step 62: 49 shapes of the level come again drawn with an open one first |
| no open shape made for a pass the list knows | step 62: 21 made at the draws |
| a level's arrival not counted as a use | step 61: 84 made at the draws after it |
| a draw's request put on the list a second time | step 62: 49 made at the draws of the level come again |
| of a level's shapes the first on the list given back first | step 62: of 34 the 20 least likely stay |
| the state sent last kept when a pipeline goes | step 62: 40 and 81 presents name one that is gone |
| the address register turned into a whole number as before | step 63: two of the programs stop |
| a stream's place counted as a pointer | step 63: the limits' program stops |

**What is left.** The shapes of a level's materials past the first 120 where
the processor draws. A kept list longer than the room: what stands behind the
first 160 is not known to a level's arrival. The water's texture mode and the
alpha kill's other colour checks in the shader wait for lane 2's rounds in the
same tree, and `graphics_memory.c`'s extra part for lane 12's (all three done
since, the last two in round 380). A card's own
time for all of this: no computer here has one.

### The water in runs with fewer frames, a lost card's place, shapes that came late, and the whole list (round 379)

**The water in a frame drawn after frames left out.** The game draws its
water only if a visibility test of it, two frames earlier, counted a pixel
(function_3c270, asked by function_3c3c0). In a run with fewer frames drawn
(`HALO2_PORT_DRAW_FRAMES`) such a test falls in a frame left out, and it was
answered with the last count known: 0 after a turn to the sea, so the drawn
frame had no water. This text and the one at the top of
`graphics_frames.c` said that the counts change the brightness of flares
alone, which was wrong. Now the one test whose answer decides whether
something is drawn at all is told by its draw, which marks the stencil
(always, with replace: function_3bf20), and where its count is not known, or
the last known one is 0, the answer is one pixel. A sea that is not in view
costs one draw that nobody sees. The flares keep the last known count. With
every frame drawn nothing changes: each count is waited for.

On map H, the player turning on one spot at the shore with one frame drawn a
second, a scratch switch gave the old answer and the new one in turns of 17 to 30
seconds (four runs, load 63 to 106; one of them began indoors).
Frames in which the sea came newly into view, its test having counted nothing
in the drawn frame before:

| Answer | Such frames | With the water |
| --- | --- | --- |
| the last count known | 10 | 0 |
| one pixel where that is 0 | 8 | 8 |

Two of them show the same view, one with each answer: with the old one the sea,
15,132 pixels of it, is a flat grey-blue patch, and the next drawn frame has it
again. Three of the ten are a level's first frame, which is still black.

**The sky's far plane**, the rule of round 375, on the backend. In two runs on
map H a scratch switch turned the rule off and on every twelve seconds while
the player stood still; a frame was drawn every two seconds, load 77 to 112.
The largest single colour in the top half of the picture:

| Place | Frames with the rule | Frames without it |
| --- | --- | --- |
| at the shore, facing the open sky | 0.4% in 50 of 55 | 69.0% in 51 of 57 |
| between walls, little sky in view | 0.4% in 50 of 57 | 9.4 to 13.6% in 45 of 54 |

(The others have the other column's number, and all of them lie within three and
a half seconds of a switch: a frame's file is written after the frame was drawn,
so its time is a little late.) The single colour is the sky's own background,
(71, 91, 99), in place of its clouds.

**A card that stays away** (lane 1's round 279). After ten seconds any device
was taken for a lost card, the processor's own driver too, and with that one
open the card was never asked for again. The rules now:

- The first try is at the end of the frame the card was lost in, for the
  same card alone. The same card is one of the same type with the maker's
  and its own number, or of the same name, so a new driver may name it anew.
- The later tries, after 1, 2, 4, 8 seconds and then every 15, are made on a
  thread of their own; the game goes on meanwhile. Asking what cards there
  are took 9 to 24 ms, with a device opened 16 to 85 ms (load 70), and a
  real card's driver may take longer: on the game's thread that was a stop
  every 15 seconds. The game's thread takes the opened device at a present.
- After ten seconds another graphics card may draw, never the processor's
  own driver: the software path is what stands in for it. The first card is
  still asked for, every 15 seconds and after five minutes once a minute,
  and when it is back it takes over: what only the other card held is copied
  to the memory first.
- If the first card is lost again within a minute of coming back, the other
  one keeps the place for good at the next loss.
- The log's lines name what draws: "the processor's own graphics driver"
  where that is what was open, else the card by its name. "Another graphics
  card draws (NAME) after N s", "the first graphics card is there again and
  draws (NAME)", and "cannot be opened yet after N s (WHY): the processor
  goes on drawing" are new.

**Late shapes: the code, not the check.** On joined trees the watch's part
"levels: ahead" failed in one of three runs at a load of 60: one shape was
made at its draw. The pipeline had been in time. A draw asks for its own
shape, a thread makes it, and until then the open one stands in. On a slow
computer the thread finished after the level's frames had moved on, the
pipeline had no draw yet, and with the room full it counted as unused since
it was *asked for* and was given back before the draw it was made for. That
draw then found it gone and made it itself. Now a shape a draw has asked for
is counted from the moment it is made, and stays until it is drawn with. The
new part "late" makes this happen in every run: a thread that takes 120 ms a
pipeline, a room of 20, and the draws 150 ms apart. As before, 17 shapes were
made at their draws and 23 given back undrawn; now none is made at one.

**The whole list.** The file's list was read only as far as there was room,
160 shapes where the processor draws. A first start on map B, the menus
with it, leaves 195 already, so a second start did not know the last of
them. Now the whole file is known, up to 512 shapes. As many as fit are made
at the start; the others are made when a level comes whose materials may
draw with them, before its first frame, or taken up by a draw.

Two second starts of map B side by side, each with the list of 195 that one
first start left (load 80 to 106):

| Different shapes of materials at their first draw | The list whole | The list cut at 160, as before |
| --- | --- | --- |
| the menus | 27 of 27 ready | 28 of 28 ready |
| the first level | 56 of 58 ready, 2 made at the draw | 58 of 59 ready, 1 made at the draw |
| the level after it | 19 of 19 ready | 13 of 49 ready, 15 drawn with an open one first, 21 made at the draw |

The level after it was drawn last on the first start, so its shapes stood last
on the list. (The run with the whole list had come less far into it. What the
other drew there would have been on the whole list in 46 of 56 cases, on its
first 160 in 14.)

**The shapes past the first 120.** Only where the processor draws is a
level's list cut; a card gets all of them.

On first starts with no list on maps B and G, 36 passes of four levels (the
menus, map B's first level and the next, map G) were first wanted at a draw with
nothing ready, all of them past the first 120 of 409 to 593, at places 126 to
392. 20 were wanted in their level's first frame. What it would take to have
them, worked out from the runs:

| Shapes made ahead of a level | Of the 36 there before the frame | By a second wave, made beside the game after the first 120 | More pipelines in the four levels | Their memory |
| --- | --- | --- | --- | --- |
| 120, as it is | 0 | 0 | 0 | 0 |
| 160 | 7 | 7 | 160 | 400 MB |
| 240 | 23 | 18 | 480 | 1,200 MB |
| 320 | 30 | 21 | 800 | 2,000 MB |
| all | 36 | 24 | 1,586 | 3,970 MB |

A pipeline made at a draw took 31 ms there (the median of 53; 8 to 123, load 80
to 106), so all 36 together are little more than a second in four levels, beside
the half second the software driver puts off to each pipeline's first draw anyway
(round 376's table). In a program with 32-bit addresses that is not worth hundreds
of megabytes a level, so the 120 stay and there is no second wave. What was drawn
once is on the list, and with the list read whole the next start has it.

**What two readings of the backend found.** Lane 1 (its round 280), lane 15
(its round 254: `graphics_vulkan.c`) and lane 13 (its round 264: the other
files) read this folder. Each fault below had a failing test of theirs; the
tests are in this folder now, and all pass:

| Fault | Now |
| --- | --- |
| a level left early kept the next one waiting for every pipeline not yet made, 0.8 to 3.7 s | all that wait are struck off at once |
| a pipeline refused once stayed refused for the run, and the refusal passed to another shape that got its shader's place | forgotten when a level comes or its shader goes; asked for again after 30 s, four times at most |
| the threads went on making pipelines after the backend was off for good, and at the program's end | they stop; what the backend had of the card goes at the next present |
| ten minutes into a level every shape it had not shown yet was given back, on a card too | on a card with room nothing goes for its age, and where the processor draws nothing made for the level that is played |
| one shortage of the card's memory turned the backend off for good | taken as a loss: the card is opened again two seconds later, with every picture right |
| a view that needs a little more than the card's memory made every texture again in every frame | first the textures unread since the present before the last go, then another kind of memory is tried, and only then all go |
| only the best card was tried | the next one is, where the first cannot be opened |
| on a plant's leaf the lit side was dark and the other bright | the triangle's turn picks the vertex program's colour for its side (`port_triangle_side`) |
| the brightness curve a level's fog asks for was kept and never used | the window's picture and the frame file go through it, the memory does not |

One more in the last of these was found while taking it in: a picture written
from the window goes through the curve once, not twice, where a frame's number
is a multiple of 64.

The leaves' colours make each vertex 32 bytes longer. Timed on the drawing
thread with 3,600 vertices a draw, five runs of each form side by side, load
70: 69 ns a vertex before, 71 now, and 83 with the two sides on. That is
1.2 ms for a hundred thousand vertices of plants.

**What the tests notice.** Each of these was put in once, to see the test
fail:

| Change | What says so |
| --- | --- |
| the water's test answered as before | step 64: two checks on every path |
| the processor's own driver taken for a lost card | step 65: the case "software" |
| the first card not asked for once another draws | step 65: "back" and "short" |
| the images not copied when the first card takes over | step 65: "back", and a wrong picture in "short" |
| a card with a new name taken for another | step 65: "renamed" |
| the first card taken again and again though it is lost at once | step 65: "short" |
| the log's line calls the processor's driver a card | step 65: the lines of four cases |
| a shape asked for counted from when it was asked | step 66, "late": 17 made at their draws |
| a shape asked for given back when it was made during the look | step 66, "late": 27 given back undrawn |
| a level's waiting shapes struck off one by one | step 66, "left": 34 made for a level that was gone |
| refusals never forgotten | step 66, "refused": 21 draws |
| the threads not stopped | step 66, "ends", and step 67, "off" |
| shapes given back for their age alone | step 67, "ahead", on both kinds of device |
| a shortage of memory ends the backend | step 67, "submit" and "image" |
| all textures let go at the first shortage | step 67, "small" |
| nothing released when the backend goes off | step 67, "off" and "exit" |
| the next card not tried | step 67, "second" |
| a refused pipeline not asked for again | step 67, "again" |
| the list cut at the room | step 59's program, "behind": 49 shapes of the level drawn with an open one first |
| the whole list made at the start | the same part: 147 made for a room of 96 |
| the curve used twice on the window's file | step 68: frame 64 on both paths |

**What is left.** A card lost, and one that comes back, on a real card and
driver: here the stand-in loader plays them. (For the waits, the corners and
the layers see round 380, below.) The waits for the host device
have no time limit, so a driver that hangs without saying so stops the game,
and one that hangs while it is asked for a card keeps the asking thread until
the program ends. A card opened again may keep a level waiting for its shapes
as at an arrival, four seconds at most. The corners' buffer is plain host
memory that the shaders read at each pixel; on a card, memory of its own may
be faster, which nothing here can measure. An image's layers are not held
against the device's limit (the specification promises 256).

### A device that does not answer, memory where the processor draws, and fewer pipelines made (round 380)

**A wait has an end.** The backend waited for the host device without a
limit. A driver that finds its card stuck says that the device is lost, and
round 379's rules open it again; one that finds nothing let the game stand
for good, and its window with it. Now every wait is one for a fence, in
pieces of a tenth of a second, and one that has gone on for
`HALO2_PORT_VULKAN_WAIT` seconds (unset 20 on a card and 120 where the
processor draws; `0`: no limit) ends with "the device hangs". A piece that
took longer than it was asked for counts as two at most, so a PC that slept,
or a program that was stopped, is not taken for a device that does not
answer. What follows:

- Nothing of a device that hangs is waited for or let go: its driver may
  still work on what it was given. What it had is forgotten, and stays taken.
- The software path draws from the next draw on, and the thread of round 379
  asks for the device again, also the first time (a driver that hangs may do so
  in any call, and the game's thread is not to stand in it).
- The second time in a run is the last, and so is the first where the
  processor draws: what it had stays in the program's own addresses, and
  would be taken once more.
- The threads that make shapes get two seconds to end. One that does not is
  left where it is, inside its driver, and then no device is opened again.
- A call that never comes back out of the driver on the game's own thread
  cannot be ended from the program. No limit helps there.

**Where the processor draws, its memory is the program's.** From lane 8's
round 354, an evening under Wine that ended by itself: the software driver
takes its memory out of the program's own 4 GB. It counts a piece's bytes when
it is allocated and looks for its addresses only when the piece is first
mapped, and with none left both calls say success and hand out the system's
word for failure as the address. The next write there ended the game. Taken
from that lane's patch, fitted to round 379's rules:

- A piece is asked for its addresses at once; one without them is given back
  and counts as not to be had, which starts round 379's rules for a shortage.
- The window's watch over the addresses (that lane's `window_room.c`) asks the
  driver whether a piece of so many megabytes still fits, holds one back for the
  end and lets it go (`port_vulkan_room`, for a tree that has the watch).
  Before the answer is no, the textures no draw has read since the present before
  the last go, and the driver is asked again. The patch answered no at once:
  a level left behind would have ended the game.
- That watch is told of a shortage only when it comes a second time within a
  minute. The patch told it of each; but after the first everything is let go
  and the device opened again, and then there is room.
- Past 384 MB of textures (half the bound) those go that no draw has read for ten
  seconds. What a view reads stays, up to the 768 MB: with 384 for all, as the
  patch had it, the fourth level's 722 MB would be made again in every frame.

The first form of that rule let go what no draw had read since the present before
the last, as round 379 does when the card's memory runs short. In a run that
leaves frames out (`HALO2_PORT_DRAW_FRAMES`) most presents have no draws, so all
textures of the view counted as unread at each drawn frame: over the bound some
were made again in every one, 24 to 213 ms a frame in place of 1 to 7. Presents
without draws do not count any more, in round 379's rule either.

What the bound still costs is at a level's coming: the menus' textures are gone
after a game of some minutes. The making of textures took 48 to 52 s of the 25
minutes below, 20 s before (at a lower load). In the median frame it is 0.03 ms,
as before.

**Fewer pipelines made again.** Two things were wasted where the processor draws,
and the room was small. Runs under scripts that play an evening,
with a line for each pipeline made, drawn with and given back, showed where:

| 25 minutes of short games, each on the next map, the menus in between | Before | Handed on, open shapes alone | And a room of 240, as it is now |
| --- | --- | --- | --- |
| levels that came, the menus among them | 30 | 30 | 30 |
| pipelines made | 5,506 | 2,723 | 2,074 |
| of them made again | 4,742 | 2,341 | 1,646 |
| made by a draw, in its frame | 596 | 414 | 237 |
| drawn with, given back | 2,366 | 1,033 | 399 |
| addresses in use, the mean | 2,491 MB | 2,120 MB | 2,195 MB |
| the largest free piece, when it was smallest | 862 MB | 1,287 MB | 1,416 MB |

(Loads of 39 to 98 before and 59 to 105 after, so nothing is said of speed. The
addresses are fewer by the textures' lower bound too.) A second script, with
settings changed, split screen games and the campaign begun and left, for as long:
3,063 made and 2,530 of them again before, 1,535 and 1,196 with the first two
changes; 2,542 MB in use before, 2,073 after.

- *A level's list was thrown away at the next level.* What was made ahead and
  not drawn yet was destroyed, also what the next level's list has, and the
  menus come after every game. Now it is put aside while the new list is made:
  a shape on it takes the pipeline that is there, and of the rest as many stay
  behind the list as the room has place for, the newest first.
- *One material in several states of its bitmaps was several pipelines.* A
  settled shape has the way each stage's levels are read written into its
  shader (round 356); an open one takes it from the uniform buffer, and draws
  every one of them. Where the processor draws, the open ones are now the only
  ones (`HALO2_PORT_VULKAN_OPEN_SHAPES`: `1` so on a card too, `0` as before on
  both).
- *The menus and each level took each other's place.* Each has up to 120 made ahead
  of it, and there was room for 160. The room is 240 now: the textures' lower
  bound and the open shapes give more addresses back than the 80 more take.

What the open shapes cost was measured by turning the setting round at every
fourth present of one run, through the menus and the first levels, and comparing
each four frames with those before and after that had as many draws (275 pairs,
load 48 to 67): 6% more processor time a frame (172 ms in the median, over all
threads; 5% where a frame has 500 draws or more, 7% below), and as much more of the
clock's. On the other side stand the pipelines not made: one takes about 30 ms, and
its first draw half a second (rounds 376 and 379). In a long level with few new
pipelines the settled ones may be the better choice; the setting is there.

**An image has no more layers than the device takes.** The specification
promises 256, and a volume may be 512 deep; a driver need not refuse. The
texture with more layers, or a longer side, than the device's own limits is the
software path's, with a line in the log.

**The corners in the card's own memory.** The draws' corners are written once
by the processor and read by the vertex shader, and by the fragment shader at each
pixel its cache has lost. They lay in the PC's memory, so each such read crossed to
the card. Now the backend tries once for the card's memory that the processor
sees (all of it on a new PC, a window of 256 MB on others), lets nothing go for
it, and takes the PC's memory where there is none
(`HALO2_PORT_VULKAN_CARD_WRITES`: `0` as before). No computer here has a card, so
what it gives is not measured; the test shows that it is used where it is there.

**What waited for main.** Lane 2's rounds 259 to 262 and lane 12's round 309 are
on main, so the alpha kill's colour check and the final sum past 1 are asked of the
backend's shaders in step 53 (12 parts and 49 checks on the backend, 10 and 37
before), the tests' ways round a path without the kill, the stipple's second
column or the water are out, and `graphics_memory.c` asks the runtime alone for
the memory at its two addresses.

**Two sides.** Round 379 left a question: a vertex whose draw has colours for both
sides costs 83 ns, any other 71. Counted in 21,900 drawn frames of fourteen
different levels, the menus among them: no draw had them. Plants are what the
game draws that way (function_4e260), and none came into view there. For 100,000
vertices of plants in a frame it would be 1.2 ms, so nothing was changed.

**What the tests notice.** Each of these was put in once, to see the test fail:

| Change | What says so |
| --- | --- |
| a wait's pieces with no limit | step 69: the watch reports it |
| a device that hangs let go as a lost one is | step 69: 47 reports of the watch |
| a second hang opened again | step 69: "hang-twice" |
| a thread left in its driver not minded | step 69: "stuck" |
| a piece with no address taken as good | step 70: the watch reports the images and buffers in it |
| no texture let go before a no | step 70: "asks" |
| no lower bound for unread textures | step 70: "bound" |
| the lower bound for the textures a view reads, too | step 70: "bound" |
| the ten seconds left out | step 70: "bound", the look away |
| presents without draws counted | step 70: "asks" |
| the corners always in the PC's memory | step 70: "corners" |
| nothing taken from the level before | step 70: "between" |
| more kept than there is room for | step 70: "between" with a room of 50 |
| an image with more layers than the device takes | step 70: `merge_test.cpp` with four layers |
| settled shapes made although the open ones are alone | step 71 |
| the kill left out of the backend's shader | step 53: "kill" |
| the final sum held at 1 in the backend's shader | step 53: "sum" |
| the last work of a lost device not waited for | steps 56 and 66: the watch reports the commands' pool |
| the settled shapes of an older list made where the open ones are alone | step 71: 49 made at the start |

**What is left.** A real card for all of this: a driver that hangs, the corners in
the card's memory, and what lies between. A level that comes again has its whole
list of 120 made, though the run knows which of them it drew: of the 1,646 made
again above, 1,157 had not been drawn with once. Making the others alone, with a
few of the likeliest beside them, would save most of those, but a campaign level
continued at a later place would then make its new shapes at their draws. And the
window's watch asks the driver only when the system had a piece for it: a driver
with textures to let go could be asked before the watch gives up.

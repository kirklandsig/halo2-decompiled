<!-- port/speed: the port's frame-rate harness: where a whole-game run's
     time goes, by screen, thread, stage and function, how to run it, how
     its sampler works and what it found. -->

# The port's speed (`port/speed/`)

This folder measures where a whole-game run of the native port spends its
time. It plays the game through lane 3's harness (`port/play/run.py`,
its title or campaign gamepad script, the Vulkan backend or the software
pixel stage) with a sampling profiler of its own loaded into the run's
image from outside, and writes a table: the frames a second at each
screen, and the share of the processor time in each thread, stage and
function. Nothing here is linked into the port, and nothing changes a
game file or another lane's file.

| File | What it is for |
| --- | --- |
| `run.py` | the harness: builds the sampler, runs `port/play/run.py` with it, reads the run's files and writes `build/speed/NAME/table.md` (and `speed.json`) |
| `turns.py` | forms of the drawing compared in one running game, turn by turn, or in runs side by side: the work a frame, its standard error and the frames a second (round 263) |
| `host/sampler.c` | the sampler, built by run.py as a 32-bit shared object and given to the run through `LD_PRELOAD` (one folder down, so `port/link.py`, which links every C file one level under `port/`, never takes it) |
| `host/places_test.c` | `test.py`'s: the corners' places against the assembly (round 257) |
| `host/levels_test.c` | `test.py`'s: the bound on a triangle's levels against each pixel's (round 257), a cube map's too (round 263) |
| `host/reads_test.c` | `test.py`'s: a stage's eight reads of one level at once against the reads that take any lanes (round 258), and the levels kept worked out (round 259) |
| `host/stipple_test.c` | `test.py`'s: the stipple pattern's holes in the software path, each pixel against the same draw without the pattern (round 259) |
| `host/water_test.c` | `test.py`'s: the water's texture mode and its texture of pairs of bytes, each pixel against the rule worked out in double (round 261) |
| `host/half_test.c` | `test.py`'s: the setting that works out every second row, and every second column too, each draw against the whole one (rounds 261 and 262) |
| `host/even_test.c` | `test.py`'s: passes that step a texel a pixel, textures of one colour and coordinates millions of texels away, each pixel against the way without these (round 262) |
| `host/spread_test.c` | `test.py`'s: a stage that takes several reads a pixel, and a moved stage's alpha state, each pixel against the rule worked out in double (round 264) |
| `host/hidden_test.c` | `test.py`'s: the hidden blocks of a triangle, scenes with every depth function and stencils against the same scenes without them (round 264) |
| `host/joined_test.c` | `test.py`'s: small draws joined in the queue against the same draws apart (round 264) |
| `host/still_test.c` | `test.py`'s: triangles of one colour against each pixel's own colour (round 264) |
| `test.py` | checks the harness with no game data |

## Running it

From the worktree root, with Python 3, clang, nm and addr2line (no Wine):

    python3 port/speed/run.py --script title --seconds 150 --name title-vk
    python3 port/speed/run.py --script title --seconds 150 --graphics software --name title-sw
    python3 port/speed/run.py --script campaign --seconds 300 --stand-in g_484b38 --name camp-vk --notes
    python3 port/speed/run.py --analyse title-vk     # the tables again from a kept run
    python3 port/speed/run.py --name a --image build/speed/title-sw/image-run.elf --graphics software --seconds 150
                                                     # a kept image run again (no link), e.g. two side by side
    python3 port/speed/run.py --compare a b          # kept runs side by side, window by window
    python3 port/speed/run.py --compare a b --span 510-780
                                                     # and summed over that part of the runs alone
    python3 port/speed/run.py --name c --image build/speed/title-sw/image-run.elf --graphics software --census
                                                     # with the draws counted by shape (below)
    python3 port/speed/run.py --analyse camp-vk --span 420-540
                                                     # the processor time tables of that part of a kept run alone
    python3 port/speed/run.py --analyse camp-sw --span 480-720 --lines port_plan_textures
                                                     # its samples by source line (of the functions named, or all)
    python3 port/speed/run.py --analyse camp-vk --span 480-780 --lines --thread main
                                                     # the main thread alone: by owner, by function, by line
    python3 port/speed/run.py --analyse camp-sw --scene 697
                                                     # the frames with about 697 draw calls a frame, wherever
                                                     # in the run: the main thread's milliseconds a frame
    python3 port/speed/run.py --compare a b --scene 697
                                                     # the same, the runs side by side
    python3 port/speed/turns.py --image build/speed/images/a.elf --script campaign --scene 697 --turns 14
        --form every: --form rows:port_raster_half_value=1 --form both:port_raster_half_value=2
                                                     # settings compared in turns inside one run (below, round 263)
    python3 port/speed/turns.py --image NEW --script campaign --from 40 --beside --form start@OLD: --form end:
        --window "choose profile:35-54"              # two images side by side, the same seconds of each
    python3 port/speed/test.py                       # the checks (no data needed)

The data folder is `HALO2_PORT_DRIVE_D` (or `--data`), read only, as
port/play reads it; port/play gives the run a scratch root for its
writable drives and deletes it. `--tag` names port/link.py's build
folder (default `speed-NAME`): a new tag compiles every file once (its
object paths are part of link.py's reuse check), so keep a few tags as
slots and pass them again. `--stand-in`, `--define`, `--env` and
`--link-arg` reach port/play as they are (the campaign needs
`--stand-in g_484b38` to pass stop 8; see port/play/README.md).
`--image` runs an image a run kept (each run copies its image beside its
samples) with the settings port/link.py gives a run, without linking:
two images run side by side see the same load on the host, which is how
each change was timed; `--compare` then prints the runs' windows side by
side (frames, frames a second, processor-seconds a frame and the host
device's share of them) and the compiled shaders' processor time a frame.
`--notes` keeps the graphics device's frame notes beside the samples
(counts: the draws each path drew, the draws the Vulkan backend left to
the software path and why) and deletes the frame's picture: a frame of
the user's data is never kept. `--census` has the software raster stage
count the run's draws by shape (`HALO2_PORT_RASTER_CENSUS`, the file the
stage rewrites every two seconds): for each shape the draws, triangles,
pixels shaded and written, and the drawing threads' processor time.
`--every` sets the rows of the table of frames a second by time (30 s
by default, 0 for none); `--span START-END` with `--analyse` writes the
processor time tables (threads, stages, functions) of that part of the
run alone, into `table-START-END.md` (round 240: the campaign's first
level is the run's last part, after its menus and its load). `--lines`
with `--analyse` (round 241) writes the samples by source line, of the
functions it names or of all the image's code, in the span when one is
given, into `lines.md` or `lines-START-END.md`: addr2line's line for each
sampled address, so an inlined helper's work shows on its own lines.
`--thread main` (or a thread's id) with `--lines` (round 242) keeps that
thread's samples alone (`lines-main.md`, `lines-START-END-main.md`) and
adds two tables: the thread's samples by owner (the game's code, each
port lane's files by the folders the lanes keep, the host's libraries
and kernel) and its functions over all its code, the host's libraries
included. `--span START-END` with `--compare` (round 243) adds a table
of the runs over that part of them alone: the frames, the frames a
second and the processor-seconds a frame summed over the windows of 2 s
(the graphics device's notes) that lie wholly inside it, the work a frame
being the main thread's busy time and every other thread's processor time
(the measure that does not move with the host's load).
`--scene DRAWS` (round 252) picks the frames of one scene by their draw
calls instead of by the clock: the run is cut into windows of 2 s, and
those whose draw calls a frame lie within 2% of DRAWS are the scene's
(map C's steady scene has 697 a frame in every run). A run beside other
runs reaches a scene later than a run alone, so a span of seconds does
not name the same frames in both; the scene does. With `--analyse` it
writes `scene-DRAWS.md`: the frames, the frames a second, the main
thread's processor time a frame by owner (the lanes' files, the game,
the host) and by function; with `--compare` the runs' scenes side by
side, a column a run. The main thread's milliseconds a frame are what
its own work costs, which does not move with the drawing threads' load.

The campaign's first level needs the physics library's start-up values
(port/library): set `HALO2_PORT_XBE` to the player's own executable in
the caller's environment (the run passes it on; the loader reads it,
nothing is copied), or the run stops at the level's first game tick.

## The table

- **Frames a second at each screen**: the run between two gamepad
  presses is a window, named by the press's comment in the script (the
  screen the press is meant for); the window after the last press runs to
  the end. Frames and draw calls come from link.py's `progress.tsv`; in
  an `--image` run (round 240) from the graphics device's notes, read as
  the run goes: the frame, the draws from vertex streams (the game's own
  draws) and the triangles the device was given, so the windows show the
  draws and triangles a frame too. The
  main thread's busy share is its samples' processor time over the
  window; the host Vulkan device's threads' share comes from their own
  processor time (the threads file).
- **Frames a second by time** (round 240): the same columns for every 30
  s of the run (`--every`), which shows where a screen or a level's parts
  begin when the presses do not mark them.
- **Processor time by thread, by stage, by function**: a stage is the
  source file a function comes from (the software pixel stage
  `graphics_pixel.c`, the raster stage `graphics_raster.c`, the vertex
  stage `graphics_program.c`, the Vulkan backend `graphics_vulkan.c`, the
  game's `src/`, and so on), or the shared library the code is in (the
  host Vulkan device, its shader compiler, the C and maths libraries),
  anonymous code (the host device's compiled shaders) or the kernel's
  system call entry (a thread in a system call). The software pixel
  stage's machine code (round 243: the combiners written as machine code
  for each draw, in a mapping the stage names for the host's maps) is a
  stage of its own, lane 2's, and not the anonymous code.
- **Threads' processor time**: the host's own count for each thread.
- **Threads busy** (round 249): over the span (`--span`) or the whole
  run, each thread's processor time over the seconds its rows cover,
  grouped as the tables above group the threads: how many of each group
  were at work (busy above 1%), the processors they took in all, and the
  least, mean and most busy. The last column is the mean share of those
  seconds a thread at work was ready to run but had no processor (the
  host's scheduler counts, which the sampler writes beside each thread's
  processor time; `-` for a run whose sampler had none). Drawing threads
  well below a processor each that seldom wait point at work they wait
  for (a stage none can share); threads that wait a good part of the time
  point at a host with no processors to spare.
- **The pixel plan's check**: in a run with
  `HALO2_PORT_PIXEL_PLAN=check` (`--env`), the last counts the software
  pixel stage printed (pixels shaded both by the draw's compiled pixel
  program and by the interpreter, how many differed, the bytes written
  compared) and the number of differences it reported.
- **The combiners' machine code's check** (round 243): in a run with
  `HALO2_PORT_PIXEL_CODE=check`, the last counts the software pixel stage
  printed: the draws whose combiners ran as machine code, the draws left
  to the C combiners (the code writer refuses a few kinds), the spans run
  both ways and how many came out different in any bit.
- **The check of the pixels side by side** (round 256): in a run with
  `HALO2_PORT_PIXEL_WIDE=check` (or `check4`), the last counts the
  software raster stage printed: the bands drawn both by the spans whose
  pixels go side by side and by the steps before them, how many came out
  different in a byte, a pixel or a count, the pixels they wrote, and how
  many differences were described.
- **The spans' levels of detail at once** (round 244): in a run with
  `HALO2_PORT_PIXEL_PLAN=check`, the last counts the software pixel
  stage printed beside the check's: the spans whose levels of detail it
  worked out at once (a pixel a lane), and how many of them it redid
  pixel by pixel because a rho or a coordinate was not a number.
- **The triangles' setup check** (round 245): in a run with
  `HALO2_PORT_RASTER_SETUP=check`, the last counts the raster and pixel
  stages printed: the corners' steps, the texture planes and the
  level-of-detail planes worked out both the old way and the new, how
  many differed in any bit, and how many the four-lane form handed back
  to the old one (a value that was not a number); and the triangles'
  levels worked out both ways, how many differed, and how many stages'
  logs were left out because the stage's rule does not read them.
- **The band walk's check** (round 246): in a run with
  `HALO2_PORT_RASTER_BAND=check`, the last counts the raster stage
  printed: the shared draws' triangles whose listed corner steps, area
  and box were compared with the band's own, the bands' tests of a
  triangle's rows compared with the walk over the blocks, the pixels'
  depth and stencil tests worked both ways, the triangles' part planes
  worked both ways, and the columns inside trimmed rows tested against
  the edges; and how many of each differed (for the columns: how many
  the edges did not keep), with the rows trimmed and the columns the
  trims left out.
- **The draw queue** (round 247): in a run with
  `HALO2_PORT_RASTER_QUEUE=notes` or `check`, the last counts the raster
  stage printed: the draws queued behind the device's thread, the
  device's waits and those that found queued draws, the draws that
  waited for a free slot, and, under the check, the queued draws'
  texture stages compared when each was drawn, how many had changed, and
  how many were passed over because a queued draw draws into them. The
  queue is on by default since round 247 (`0` turns it off).
- **The band pipeline** (round 248): in a run with the queue's notes,
  the last counts of the bands that take the queued draws: the draws
  handed over, the bands and threads, the draws with nothing to draw,
  the draws that waited for earlier draws whose memory they met and for
  a free plan, the bands' draws drawn, and, under the queue's check, the
  queued draws whose fog colour the game changed while they waited.
  With `HALO2_PORT_RASTER_PIPE=check` a second table: each draw's
  texture stages hashed when the bands got it and when it was done (how
  many compared, changed while drawn, passed over), and the waits by
  what the draw met. On by default since round 248 (`0`: round 247's
  queue thread).
- **The drawing threads at work and the draws in flight** (round 251):
  the last counts of the two lines the raster stage prints with the
  queue's notes (`--env HALO2_PORT_RASTER_QUEUE=notes`): the threads
  started and at work, the least, the most and the mean at work, the
  looks that put more or fewer threads to work or changed nothing, the
  time the drawing threads were awake and how much of it they had no
  processor, the count at work at each notes line (how it moved through
  the run), and the most draws in flight and in the queue.
- **The cull at the assembly** (round 252): the last counts of the line
  the raster stage prints with the queue's notes: the cull's mode
  (HALO2_PORT_RASTER_CULL), the triangles left out as the draws' lists
  were put together, and under the cull's check the triangles compared
  at the cull and those not dropped as they were (and the check's own
  line, when the run printed one).
- **The device's steps in the queue's order** (round 254): the last
  counts of the line the raster stage prints with the queue's notes: the
  visibility tests' draws queued with their pixel counts to come, the
  waits for such a count, the check's counts compared and different
  (HALO2_PORT_RASTER_VISIBILITY=check), and the swizzled targets' copies
  into rows queued. All 0 until the device makes the calls. Then, from
  the next line, the full-screen passes handed over whose bands wait only
  for the rows they read, and how often a band was found waiting; since
  round 255 also how many of those passes had a triangle weighed through
  1/w (absent from an older run's line, and then left out of the table).
  (The queue's notes come every 4096 waits or, since round 254, every
  32768 draws.)
- **The waits** (round 253): the wall time the device's thread and the
  queue's hand-over spent in the waits that waited, from the line the
  raster stage prints with the queue's notes: the device's thread waiting
  for every queued draw, for the draws of some memory and for a free
  slot; the hand-over waiting for an earlier draw whose memory it meets
  and for a free plan; the meets' time by what was met (writes laid out
  another way, an earlier draw reading what this one writes, an earlier
  draw writing what this one reads); and the waits the round's two ways
  of telling draws apart spared or shortened. With `--span` the
  differences between the first and last lines inside the span, else the
  whole run; each as milliseconds and as a share of the wall time.
- **Draws by shape** (`--census`): a shape is what decides a draw's cost
  in the software stages: the target's size and write mask, the pixel
  program or the fixed stages, the number of texture stages, fog, the
  blend's factors and operation, the alpha test, the depth and stencil
  tests, and each texture stage's mode, format kind, filters and layout.
  The table lists the shapes by the drawing threads' processor time, with
  the pixels shaded and the time a pixel, and then the same grouped by the
  number of the pixel program's combiner stages and by whether the draw's
  triangles were weighed through 1/w (perspective) or not (flat).
- **The drawing threads** (`--census`, round 239): the census file's
  second line, for the whole run: the draws shared between the threads,
  the draws the drawing thread drew alone because their triangles' box is
  small, the threads woken for the shared draws, the drawing thread's
  wall time in the bands it took and waiting for the other threads after
  them, and its processor time in the draws it drew alone.

## How the sampler works

With `HALO2_SPEED_SAMPLES` naming a file, in the program named by
`HALO2_SPEED_EXE` (link.py's `image-run.elf` by default; any other
program the run's settings reach is left alone), the sampler gives each
thread a timer on that thread's own processor time (every
`HALO2_SPEED_INTERVAL_US` microseconds of it, 2000 by default): the main
thread's at the start, every other thread's as it starts, through a
wrapper around the host's thread creation. A tick records the thread, the
time and the interrupted address into a 1 MB ring, which a thread of the
sampler writes to the file every 20 ms, with the code lines of the
process's map of loaded files and every thread's processor time every
2 s (since round 249 with the time the thread has waited, ready to run,
for a processor). Three things the first runs taught:

- this host's `perf` needs root, so the sampler is the port's own;
- a process-wide profiling timer is the wrong tool here: the host Vulkan
  device's threads start with every signal blocked, and the host then
  hands their ticks to some other thread asleep in a system call (the
  wrapper unblocks the sampler's signal in each new thread instead); and
  that timer outlives the port's own restart of its program (the graphics
  device runs itself again when the host's libraries took its memory
  window), where its signal then ends the new program, while per-thread
  timers are deleted at that restart;
- a large mapping of the sampler's own can take the graphics device's
  fixed memory window: the ring stays small.

## What it found (round 236 of lane 2)

Measured on a host whose 32 processors other lanes' builds kept loaded
(load average 55 to 110), so frames a second move from run to run; the
processor time a frame takes moves much less. Each change was timed by
running two kept images side by side (`--image`), which see the same load.

- **Software pixel stage** (`--graphics software`), the title menus after
  the first press: at the start 0.25 to 0.36 frames a second and 4.1 to
  6.8 processor-seconds a frame. The drawing threads (eight bands) did
  85% of the work: 60% of it in `graphics_pixel.c`, 25% in the host's
  `floorf` (a library call on the 32-bit host, once or more for every
  texel read), 7% in the raster loop. At the end, side by side with the
  start: 0.25 to 0.50 frames a second, 6.71 to 2.51 processor-seconds a
  frame. The pixel's shading with its combiners leads (about a third of
  the drawing threads' time), then the texture reads and the raster loop.
- **Vulkan backend** (the default), the menus: 0.2 to 0.9 frames a
  second, the main thread busy 3 to 12%: the frame waits on the host
  device draw by draw (a render pass a draw; lane 4's round 349 keeps it
  open). No draw falls back to the software stages there (every count of
  draws left to the software path is 0); the software stages' share of the
  main thread is the texture upload's decoding (about 5%). The host
  device's threads spend over four fifths of their time in the compiled
  fragment shaders `graphics_shader.c` writes, which weigh each pixel's
  colours and coordinates in the software path's steps. This round's two
  shader changes cut the shaders' processor time a frame by 16 to 26% on
  the menus and 20% over a campaign run. With the host device's own
  weighing (`HALO2_PORT_VULKAN_HOST_WEIGHING=1`, a measurement only) it
  fell a further 30%: reading three corners from the storage buffer at
  every pixel is the largest part left.

The changes of this round, each the same pixels: the graphics test's
frame checksums unchanged; the pixel and draw tests' frame files
byte-identical between the stages before and after (one drawing thread
and four); whole-game runs with the backend's check on
(`HALO2_PORT_GRAPHICS_CHECK=1`, every presented frame and depth buffer
compared byte for byte with the software path's) with no frame different;
and the generated shaders valid (`spirv-val`).

| Change | File |
| --- | --- |
| the largest whole number below a coordinate without the library call (exact: whole floats, -0, not-a-number and the infinities as `floorf` gives them) | `graphics_pixel.c` |
| a channel's byte to its value through tables made once with the same division | `graphics_pixel.c` |
| a combiner stage's two halves read the registers as they were and write after, in the stage's order, instead of copying the 16 registers twice a stage a pixel | `graphics_pixel.c` |
| only what an output keeps is worked out in a combiner half (a product no output and no sum takes, a sum no output takes: skipped) | `graphics_pixel.c` |
| the combiners' input mapping, the output scale and the final combiner's input inline; the output scale as a bias and a factor from tables (no branch) | `graphics_pixel.c` |
| a stage's two constants converted only where its inputs name them | `graphics_pixel.c` |
| the colour half of a combiner stage, and the final combiner's colour, on four-wide vectors (each part through the same single-precision steps in the same order) | `graphics_pixel.c` |
| the bilinear filter's three blends on four-wide vectors (the same steps for each part) | `graphics_pixel.c` |
| a clamp as a minimum then a maximum (one host instruction each, scalar and packed): the same value for every input, not-a-number and either zero included, where the lower bound is at or below the upper, as at every caller | `graphics_pixel.c` |
| a coordinate inside the level returned at once by the addressing; wrap on a power-of-two size by its low bits; the swizzle's bits spread by masks instead of a loop | `graphics_pixel.c` |
| the texel helpers inline in the filter | `graphics_pixel.c` |
| each edge's value stepped along a row (one subtraction a pixel, the same whole numbers) instead of three 64-bit products a pixel | `graphics_raster.c` |
| only the parts the draw's pixel program reads are weighed at each pixel (the second colour, the coordinates of the stages with a texture mode, the fog factor), from the corners' values gathered once a triangle | `graphics_raster.c` |
| the fragment shader weighs a pixel's parts either through 1/w or on the planes, behind a branch on the triangle's flag, instead of both and a choice | `graphics_shader.c` |
| the fragment shader's texel addressing: wrap's and mirror's remainders as the low bits where both of a texture's level 0 sizes are powers of two below 65536 (a branch on the draw's uniforms), else the remainders as before | `graphics_shader.c` |

What a Vulkan frame waits on is lane 4's (the render pass a draw, the
vertex stage); in this folder's tables the host device's threads show
the compiled shaders' share. A measurement made only to find where the
shaders' time goes (an image whose shaders took the low bits for every
remainder, not kept): the host device's shader time a frame fell by a
fifth to a quarter, which is what the exact branch above keeps for the
textures with sizes that are powers of two.

## What it found (round 237 of lane 2)

The software pixel stage now compiles each draw's pixel program once,
when the draw starts, instead of interpreting the combiners' words at
every pixel (`graphics_pixel.c`, the part headed "round 237"). The
switch `HALO2_PORT_PIXEL_PLAN` chooses: unset or `1`, the compiled
program (the default); `0`, the interpreter alone, kept as the
reference; `check`, both at every pixel, compared bit for bit (each
pixel's level of detail, its colour, the alpha test's and the blend's
result, and the bytes written), with the counts on the error output and
in this folder's table.

What the program holds: each combiner stage's inputs as the slot and lane
each reads and its mapping as three lane steps (kept or clamped, the sign
flipped or not, a factor and an addend, exact case by case), the colour
half and the alpha half side by side in one four-wide vector; its writes
as lane masks in the stage's order; the inputs that read constants alone
(and products of two such, and the final combiner's A times B plus
(1 - A) times C when all three are constants) worked out once a draw by
the same steps; the final combiner decoded; the constants, the fog colour
and the blend colour as floats; the texture stages a mode uses; and each
level of a flat texture as a reader made for its format and layout (rows,
swizzled or compressed blocks, chosen once), with a drawing thread's
cache of a compressed block's palette keyed by the block's end colours.
A pixel goes through the interpreter's single-precision steps on the same
values in the same order.

Side by side with the image at the start of the round (the title menus
after the first press, software stage, two to three images run at the
same time so that each sees the same load): the start image took 2.46 to
2.87 processor-seconds a frame across eight such pairs, the round's later
images 1.75 to 1.97; the final pair 2.52 against 1.79 (29% less), 0.38
against 0.51 frames a second. One batch of seven runs at once (two of them
on the Vulkan backend) gave the start image 1.86 and the final 1.97: under
that much contention the figure moves with the load too, so pairs of two
or three images are the measure. The checks for every change:
`port/graphics/test.py` passes with every frame checksum unchanged; the
pixel and draw tests' frames (fifteen files, one drawing thread and four)
byte-identical between the stages before the round, the compiled program,
the interpreter and the check; whole-game check runs with no pixel
different over 40,000 to 57,000 draws and 267 to 368 million pixels each;
and Vulkan runs with the backend's check (`HALO2_PORT_GRAPHICS_CHECK=1`)
with no frame different.

What is left in the software stage on the menus, largest first: the
pixel's shading through the program (about a third of the drawing
threads' time, spread over its many small steps), the raster loop (about
a sixth), the texture reads (a fifth over the formats' readers), the
level of detail at each pixel (a twentieth) and, on the main thread, the
vertex stage (`graphics_program.c`, a fifth of that thread).

## What it found (round 238 of lane 2)

The census (`--census`) on the title menus, with the round's starting
stages: 79 shapes, 46,301 draws and 286 million pixels shaded in 150
seconds, 379 ns of the drawing threads' time a shaded pixel. One shape,
drawn once a frame over the whole 640 x 480 target (two triangles, eight
combiner stages, four 32-bit textures in rows read with the linear
filter), had 23% of the time alone; the 3D draws with four combiner
stages and coordinates through 1/w another 27%; the rest spread over
shapes of one to eight stages. A 3D draw has about 160 triangles, and
each of the eight drawing threads set up every triangle of it.

The changes, each exact (the same single-precision steps on the same
values in the same order, so every pixel is the same), in
`graphics_pixel.c` and `graphics_raster.c`, the parts headed "round 238":

- **Spans**: groups of four pixels of a row go through the draw's
  compiled program together. Each pixel's level of detail and texture
  reads are taken as before when the raster loop reaches it; when four are
  waiting (or at the row's end) the combiners run on the four at once,
  each part of a register a vector of the four pixels' values, and then
  each pixel is finished in its turn (the alpha test, the blend, the late
  tests, the depth and stencil writes, the bytes). `HALO2_PORT_PIXEL_SPAN=0`
  shades a pixel at a time as in round 237; with
  `HALO2_PORT_PIXEL_PLAN=check` each pixel of a span is compared with the
  interpreter's.
- A drawing thread skips the setup of a triangle that has no rows of its
  own (the first thread still sets up every triangle, so the counts stay
  the same).
- The level of detail of the four texture stages in one vector each step.
- A cube map's faces' levels made once a draw and read through the plan's
  readers (before, each cube read went through the general sampler).
- Only the registers a span's program reads are cleared for it, and its
  constants are set out once a draw for each drawing thread.
- The colour word's four bytes worked out at once.
- **The row's columns**: before a row's pixels are tested, the three edges
  give the columns where each can be 0 or more (in double, widened by a
  column); only those are walked, and each still goes through the exact
  edge tests, so the same pixels are drawn in the same order.
- A bilinear read whose weight is 0 skips the texels it leaves out. No
  gain was measured on the menus (their full-screen draw's coordinates
  rarely fall on a texel), but it costs nothing measurable either.
- The texture stage chooses a level and calls the level's reader in line
  (one call a read in place of two), a texture coordinate's division by a
  q of 1 is skipped (a division by 1 gives back what it divides), and a
  span's colours are copied out at a known size (no library call).
- In the bilinear and point readers a coordinate above 0 (and below
  2^23) takes its texel's place straight from one conversion: there the
  floor is the truncation. Before, the place waited for the floor's float
  and a second conversion.

Tried and left out: the floor of the two coordinates in a vector, without
branches, made every bilinear reader slower (the branches it replaced are
well predicted, so the processor ran ahead to the texel reads; the
branch-free form made each read's address wait for the conversions), and
the conversion of a texel's bytes by a division in place of the table,
which is exact but no faster on this host.

Side by side on the title menus (software stage, four runs at a time so
that each sees the same load), after the last press: the round's start
1.71 processor-seconds a frame, the end 1.46 (15% less), 0.44 against
0.46 frames a second at that load; earlier batches gave 14%, 12% and 10%
less for earlier images. A frame's samples in the pixel stage fell by
18% and in the raster stage by 10% (the loop itself by 40%; part of that
moved into the span's finish, which is in the raster stage too). In the
census, the drawing threads' time a shaded pixel went from 373 to 312
ns, the full-screen draw's from 351 to 252. The checks: `port/graphics/test.py` passes with
every frame checksum unchanged; the pixel and draw tests' frames
(fifteen files, one drawing thread and four) byte-identical between the
round's starting stages, spans, a pixel at a time, the interpreter and the
check; whole-game check runs of the round's images with no pixel
different (26,000 to 48,500 draws, 179 to 312 million pixels each; the
end image's 48,500 draws and 312 million pixels), and Vulkan check runs
with no frame different.

What is left on the menus, largest first, in the drawing threads: the
texture readers (a quarter of the run over the formats, mostly their
table reads and weighing), the span's combiners (a fifth, spread over the
program's many small steps), the raster loop with the pixels' finish (a
sixth), the level of detail (a tenth with its helpers) and the texture
stage's own steps (a twelfth); on the main thread the vertex stage
(`graphics_program.c`). A frame of this screen now takes about 1.15
processor-seconds in the drawing threads and 0.3 in the main thread; 30
frames a second on eight processors would need about a sixth of the
drawing work and a tenth of the main thread's.

## What it found (round 239 of lane 2)

The main thread was the question this round: on the title menus it took
about 0.31 processor-seconds a frame, and the frame waits on it. About
0.17 s of it was drawing (its share of each shared draw, and the small
draws), 0.08 s the vertex stage (`graphics_program.c`) and the rest the
threads' wake-ups, copies of the draw's pixel state and the maths
library. But its processor time was only part of its frame: the menus
make about 270 draw calls a frame, and almost every draw's rectangle is
the whole target, so almost every draw (text and panels of a few hundred
pixels too) was shared between the eight threads: 250 to 500 shared draws
a frame, each waking seven threads and waiting for the slowest. On this
host, loaded by other builds, a woken thread waits milliseconds for a
processor, so the main thread spent much of each frame waiting.

The changes, each exact (which thread draws a row changes, never how a
pixel is drawn), in `graphics_raster.c` and `graphics_pixel.c`, the
parts headed "round 239":

- **The triangles' box decides the sharing**: a draw is shared only when
  the union of its triangles' boxes (the same snapped boxes the raster
  loop works each triangle in, clipped to the rectangle) has at least
  16,384 pixels and 8 rows; a smaller draw is drawn by the drawing thread
  alone, waking no thread. 84 to 90% fewer shared draws in a run.
- Each thread is woken alone (its own condition), and only as many as the
  draw has bands; each band's copy of the draw's pixel state is made by
  the thread that draws the band, not by the drawing thread for all.
- **Bands taken by whichever thread comes first**: a shared draw has up
  to four bands a thread (32 with eight threads, never more than its
  blocks of rows), and the threads, the drawing thread among them, take
  them one at a time from one word (the draw's number, its bands and the
  next band, changed by compare-and-swap); so a thread the host runs late
  holds up only the band it took, and the drawing thread draws the bands
  no other thread has taken before it waits. A band is drawn whole by one
  thread, its triangles in the draw's order, with its own state and
  counts, as before.
- The pixel program's constants go into a band's registers when the band
  starts, not into every band's at each draw (a draw drawn alone sets one
  band's).
- `log2f` of 0 is taken as minus infinity at once: the library's way to it
  is a slow path that sets the error flags (the triangle's level of
  detail, on both paths; on the Vulkan main thread the maths library fell
  from 11.1 to 2.5 ms a frame).
- Two measurement switches: `HALO2_PORT_RASTER_SHARED` (the box's pixels
  below which a draw is drawn alone; 16384) and `HALO2_PORT_RASTER_BANDS`
  (the bands a shared draw may have; four a thread, at most 64). Neither
  changes a pixel. With the census, its second line counts the drawing
  threads' work (see "The table").

Side by side on the title menus after the last press (software stage,
four runs at a time): the start image 0.46 and 0.44 frames a second, the
end image 0.81 and 0.72 (load about 125 on 32 processors), at the same
1.4 processor-seconds a frame. Earlier batches: the triangles' box (with
the wake-ups, the copies and log2f) 1.05 to 1.12 against 1.59 and 1.60
(load about 70); bands taken by the
first thread 0.65 against 0.96 and 0.98; 8, 16 and 32 bands 0.78, 0.84 and
0.90 against the start's 0.51, and 64 bands no better than 32. The share
threshold at 4,096 pixels gave the same as 16,384, at 65,536 less. On the
campaign's menus (`campaign.txt`, both images side by side) every screen
ran faster with the end image (the main menu 0.56 against 0.92 frames a
second, the difficulty screen 1.28 against 3.08, the level's loading
screen 4.2 to 4.7 against 5.9 to 6.4), and the end image reached the
level's first game tick 40 s sooner. The Vulkan backend's frame rate is
the same (1.31 and 1.30): no draw goes to the software stages there.

The checks: `port/graphics/test.py` gives the same output as with the
round's starting stage files (every checksum; only the measured times and
the frame writer's file counts move); the pixel and draw tests' frames
(fifteen files, one drawing thread and four, five ways) byte-identical
between the starting stage files and each new state; a whole-game run
with the plan's check (`HALO2_PORT_PIXEL_PLAN=check`) found no pixel
different in 248 million; and Vulkan runs with the backend's check found
no frame different (the only close calls are pixels a step apart where
the software path blended, which the start image's check run shows too).

What is left: the main thread now draws the small draws and the bands no
other thread took, so its processor time a frame went up (about 0.31 to
0.38 s) while its frame went down. In a census run of the end image it
still waited 3.8 ms for each shared draw (a thread the host stopped in
the middle of its band). The drawing itself is unchanged: about 1.4
processor-seconds a frame on the menus, three quarters of it in the pixel
stage. A frame cannot end before the draw that is drawing returns (the
device takes the pixels' count from it, and the next call may read or
clear the target), so the main thread cannot go on while the threads
draw; drawing behind the main thread needs the device to wait for the
drawing where it reads or writes a target (the graphics README's owner).

## What it found (round 240 of lane 2)

This round measured the campaign's first level, which the runs now reach
(`HALO2_PORT_XBE`, above). In the campaign script the level begins about
330 s into a run; its opening has up to 800 draw calls and 160,000
triangles a frame, and after it the level settles into a scene of 188
draws and about 6,800 triangles a frame, which every run reaches from
about 450 s on. That steady scene is the measure used below: frames a
second, and processor-seconds a frame, from 450 to 540 s (`--span`).

- **Software path** (the level's steady scene, host load 65 to 120 on 32
  processors): 3.6 to 3.9 frames a second, about 0.64 processor-seconds a
  frame. The drawing threads take 82% of the process's time and the main
  thread the rest. The pixel stage (`graphics_pixel.c`) takes 80% of the
  threads' time and the raster stage 16%. The largest functions, in ms a
  frame: the combiners at a span 86, the level of detail at each pixel 79,
  the block-compressed readers 70 (one end colour mode) and 59 (the
  interpolated alpha), the raster band 64. The census shows one shape
  taking half the threads' time: a draw covering the whole target twice,
  reading a cube map at each pixel and three flat textures, every stage
  filtered across two levels, added to the target.
- **Vulkan path**: 5.0 to 7.1 frames a second in the same scene (with the
  host's load), 0.48 to 0.54 processor-seconds a frame, of which 92% is in
  the host device's compiled shaders. No draw goes to the software stages (every
  fall-back count is 0). The software stages' only part there is the
  triangles' assembly and clipping on the main thread (port_assemble,
  the guard lines, the w clip): about 0.3% of all processor time. The
  main thread is 20% busy. Half of its time is the vertex stage
  (`graphics_program.c`), and the maths library's floor function is 12.6%
  of it.

**A pitfall in side-by-side Vulkan runs.** The host device keeps its
compiled shaders in a disk cache. A run of an image whose shaders are not
yet in the cache compiles them as it goes, which delays the game's
start, so the script's presses land on other screens: in one batch the
new image drew 3 draws a frame where the old one drew 37, and its
shaders seemed to cost 36% less a frame. Before comparing Vulkan runs,
run each image once, then check that the draws and triangles a frame
match in the table by time.

The changes, each exact, the parts headed "round 240":

- `graphics_pixel.c` and `graphics_raster.c`: the level of detail at each
  pixel takes each stage's planes from vectors the band sets out once a
  triangle (`port_pixel_plan_lods_triangle`, called from the raster loop
  where the triangle's planes are made), and works out the needed
  stages' coordinates four at a time, in the same steps. The function's
  time in the steady scene fell from 79 to 56 ms a frame (29% less).
- `graphics_pixel.c`: a bilinear read of a block-compressed level whose
  four texels lie in one block looks at the block's end colours, its
  palette and its alpha values once, not four times; an interpolated
  alpha's three bits come from the two bytes that hold them. The
  readers' time fell 2% and 7%.
- `graphics_pixel.c`: a cube map's and a dot-product read's level of
  detail takes the stage's numbers from the plan, made once a draw from
  the same sampler, not again at each pixel.
- `graphics_shader.c` (the Vulkan path's pixel shaders), held as a diff for
  lane 4, which owns that file, and measured with it applied:
  - a wide edge value is converted to a float in six steps (two
    conversions and a multiply-add, exact below 2^46; the edges stay
    below 2^43 inside the guard lines), not about forty;
  - a texel's conversion to bytes and back is skipped by a branch on the
    draw's own flag, so draws without it never run it;
  - the corners' buffer is read four floats at a time;
  - addressing has two short ways: wrapping on a power-of-two size (a
    mask) and clamping (two comparisons), the other modes as before.
  On the title menus, in runs whose draws and triangles a frame match,
  the compiled shaders fell from 0.81 to 0.67 processor-seconds a frame
  (18%) and the host device's time from 1.46 to 1.23. In the level's
  steady scene the shaders fell from 0.50 to 0.45 (10%), and the frame
  rate went from 6.8 to 7.1 in one batch and from 5.0 to 5.5 in another.
- `run.py`: the draws and triangles a frame in image runs, the table by
  time (`--every`) and the tables of a part of a run (`--span`).

The checks: `port/graphics/test.py` gives the same output as with the
round's starting stage files (every checksum; only the measured times
move). The pixel and draw tests' frames are byte-identical between the
starting stage files and each new state (fifteen frames, one drawing
thread and four, five ways). The generated shaders pass `spirv-val` for
1,500 random shapes. A scratch test compares the block reader with the
pixel stage's own texel decoder at 3.7 million random places, with none
different. Whole-game runs with the plan's check found no pixel
different in 1.8 to 1.9 billion a run, and Vulkan runs with the
backend's check found no frame different.

What is left: on the software path the level's scene costs about 0.6
processor-seconds a frame. Half of that is the one full-target draw that
reads a cube map, and its texture reads (four stages across two levels,
32 texels a pixel) are most of the rest. 30 frames a second would need
about 19 processor-seconds every second, all of them drawing. On the Vulkan path the
shaders are 92% of the time. llvmpipe runs them after each shader
writes its own depth, so no pixel is rejected before it is shaded. An
exact test before shading needs the depth buffer as an input of the
shader; the graphics README's owner has the request.

## What it found (round 241 of lane 2)

The host's load moved between 40 and 150 on 32 processors this round,
and the runs reached the first level's steady scene (188 draws a frame)
at 450 to 550 s, so the measure is the steady part of a 720 s campaign
run (480 to 720 s, or 560 to 720 s in a batch of six runs), the
starting image and the new ones side by side in each batch.

- **The host's load sets most of the frame rate here.** In the steady
  scene the whole process got about 1.4 processors' worth of time (342
  processor-seconds in 240 s) on the software path and 2.2 on the Vulkan
  path. The work a frame is the measure that does not depend on the
  load: about 0.62 processor-seconds a frame on the software path at the
  start, 0.53 on the Vulkan path (llvmpipe's threads 0.50 of it).
- **Where a software frame goes** (the start image, ms a frame on the
  drawing threads): the combiners at a span 74, the compressed-block
  readers 59 (one end-colour mode) and 49 (interpolated alpha), the
  raster band 55, the level of detail at each pixel 49, the texture
  stages 36, the swizzled 32-bit reader 35, the cube map's level of
  detail 51 (`port_lookup_lod_with` 27 and graphics_lod.h's cube rho 24),
  the span's output 22, the row reader 18. No single line holds more
  than about 1% of the samples (`--lines`): the cost is spread over the
  steps every pixel takes.

The changes, each exact, the parts headed "round 241" in
`graphics_pixel.c` and `graphics_raster.c`:

- a cube map's level of detail (mode 3) takes graphics_lod.h's cube rho
  steps with its divisions side by side, two quotients of the place in
  one vector division and the four changes in texels in another, and
  its logarithm in the stage's own lane of the flat stages' four-lane
  logarithm (a stage that looks up has no flat planes, so the lane was
  idle), worked out where the pixel's coordinates are; the cube's place
  takes its two divisions in one;
- a bilinear read of a compressed level whose four texels lie in two
  blocks reads them as two pairs, each pair's block looked at once;
- at a level's edge each column's and row's address is taken once, not
  once a texel, and four texels the address modes bring into one block
  are read together;
- a swizzled level's four offsets are made from each column's and row's
  spread bits once;
- the blend's four parts are worked out at once, each factor a vector;
- a combiner stage scales its AB and CD products for the writes only
  when a write keeps them;
- the raster loop converts a triangle's edge values to floats through
  32 bits when every value of the row fits (the same number rounded the
  same way; the 64-bit conversion goes through the x87 unit and memory
  on a 32-bit host), and the depth to a whole number through a signed
  one below 2^24;
- the drawing threads go up to 16 (were 8) where the host has the
  processors; each pixel is drawn the same way by whichever thread takes
  its band.

Gain, side by side: 0.613 to 0.537 processor-seconds a frame (-12%,
480 to 720 s at a load near 45) and 0.652 to 0.576 (-12%, 560 to 720 s
in a batch of six runs). The cube map's level of detail went from 59 ms
a frame to about 20 (now inside the level of detail at each pixel), the
compressed-block readers 12 to 15% and a third less, the blend 15 to 8
ms. The
census's cost a shaded pixel of the level's cube-map draw went from 501
to 418 ns (-17%), of the whole run from 273 to 253 ns. The swizzled
reader's offsets and the raster loop's conversions gave little that can
be told from the noise (2 to 4% of their own functions).

Threads, side by side in the level's steady scene (620 to 720 s, the
host at a load of 150 to 200): 4 threads 1.02 frames a second, 8 threads
1.65, 16 threads 2.12 (2.40 against 1.89 over 500 to 720 s), at the same
processor time a frame (0.62, 0.61, 0.61): more threads add no work, so
on a host with idle processors the frame's wall time falls with them
(`HALO2_PORT_RASTER_THREADS` still sets the number).

The checks: a scratch test compares each changed reader with the
interpreter's own sampling at random places, every address mode and
edge included, and the cube place, cube rho and blend with their scalar
steps, bit for bit (tens of millions of cases, none different; planted
faults found). `port/graphics/test.py`'s output is the same as with the
starting files, the bench frames are byte-identical, and whole-game
runs with the plan's check found no pixel different in about two
billion a run.

**Compiling a draw's pixel program to machine code**, measured as a plan:
llvmpipe runs the Vulkan path's shaders, which take the software path's
very steps, as compiled code eight pixels wide, and its compiled
shaders cost 0.47 processor-seconds a frame in the steady scene against
the software path's drawing threads' 0.43 (0.50 at the start), while
doing more (every pixel, the depth test after the shader, each
triangle's planes again at each pixel). Compiled code of the software
path's own steps would save about 15 to 30% of the drawing threads'
time; the round's report has the cost and the steps.

## What it found (round 242 of lane 2)

The host's load was between 70 and 170 on 32 processors. Each measure
below is from runs side by side in one batch, over the first level's
steady scene (480 to 780 s of a 780 s campaign run: 188 draws and about
6,800 triangles a frame).

**The Vulkan path's main thread** (`--lines --thread main`, the start
image, two batches): 19.2 and 19.9 ms of processor time a frame, so the
main thread alone would allow about 50 frames a second. By owner: lane
4's device files 49 to 51% (the vertex stage's runner
`port_program_run` 39 to 40%, `port_stream_vertex` 5%), the C and maths
libraries 23% (floorf 10.5%, called by the vertex stage; memcmp's SSE
compare loop 5.5% and memcpy and memset 4.1%, which the table names
after the nearest exported symbol, getspnam_r; the allocator 2.5%), the
game 11 to 12% (no single function of it above 0.5%), lane 2's raster stage
7% (the corners' assembly, the clips, the guard band, the cull), the
kernel's clock entry 4% (the device's stage timers read the clock at
each stage's entry and exit), llvmpipe 2%. The runner's hottest lines
are the operand fetch (each part read through its swizzle), the switch
on the operation and the writes through the masks: the cost of
interpreting each step once a vertex. The C library names come from
the nearest exported symbol; the hot addresses, disassembled, are
memcmp's 64-byte compare loop (the device's compares of whole images
with kept copies are its large calls in the code), the SSE copy and
fill loops, and malloc's free lists. The memory time is not the near
plane's two copies of a depth-on-w draw's triangles: a scratch tree
that passed over them when no triangle crosses the plane
(an exact test, none wrong in 800,000 random draws) left it the same,
and the cut's own time fell by only 28%: many of the level's draws have
a triangle across the plane.

**The guard band** (`port_clip_guard`, `port_guard_count`, part
"round 242"): the test of whether a triangle crosses the guard band
takes the three corners' numbers in vectors, and a line no corner
crosses is passed over. It is exact: a scratch test compared it with the
starting code on 200,000 random draws (edge cases included) in the SSE
unit's four flush modes, byte for byte, none different; three of four
planted faults were found, and the fourth gives the same output by
design. On the Vulkan main thread the guard functions cost 21 to 24%
less (0.52 to 0.41 and 0.60 to 0.45 ms a frame), but the raster
stage's whole share there moved by less than the noise (1.36 to 1.33
and 1.52 to 1.50 ms a frame).

**The software path's draws queued behind the device's thread**
(`HALO2_PORT_RASTER_QUEUE`, part "round 242" of `graphics_raster.c`):
`port_raster` copies a draw (its triangles, target, pixel state, the
SSE and floating-point modes) into a ring of 256 and returns; one
thread hands each queued draw to the drawing threads in order, and
`port_raster_finish` waits until all are drawn. It does nothing until
the device first calls `port_raster_finish` (lane 4's round 354 does,
before anything reads or writes what a queued draw may touch), and it
is off unless the switch is set (`1`, `notes`, or `check`), because the
graphics tests read target memory with no device call between. It does
the same work a frame (0.535 against 0.536 processor-seconds); it lets
the game's main thread go on while the drawing threads draw, so it
gains where the host has idle processors: 3.30 to 3.95 frames a second
(+20%) in a batch of five runs (the process had 1.8 to 2.1 processors'
worth of time), 2.59 to 2.72 (+5%) in a pair at a load of 150 to 200
(1.4 to 1.5 processors), none in a batch of six at a load near 170 (1.4
processors). `check` keeps a checksum of every texture stage's bytes
when a draw is queued and compares it when the draw is drawn: in a
whole campaign run into the level 883,591 stages were compared and none
had changed (41,001 were left out because a queued draw draws into
them, which the order keeps right).

## What it found (round 243 of lane 2)

The host's load was between 90 and 185 on 32 processors. Each measure
below is from runs side by side in one batch, over the first level's
steady scene (510 to 780 s of a 780 s campaign run, summed with
`--compare --span 510-780`).

**The combiners as machine code** (`graphics_pixel.c`, part "round 243
(speed)"): when a draw's pixel plan is made, its register combiners
(each stage's inputs, products, sum or multiplexer, scale and writes,
then the final combiner) are written out as 32-bit SSE machine code into
a mapping of the stage's own, and each span of four pixels runs that
code in place of `port_span_combine`'s general loop. Each instruction
is the C's own step, in the order the C build (clang -O1) gives its
operands, so the results are the same bits, NaNs' signs included. The
software path's work a frame in the steady scene fell from 0.544 to
0.494 processor-seconds (-9%; an earlier batch: 0.534 to 0.491) and
each screen's by 4 to 20%; the combiners' own cost fell from 91 to
45 ms a frame. The frames a second did not move (2.46 and 2.41):
at a load near 170 the drawing threads wait for a processor, and the
main thread waits for them. At a load of 90 to 135, on lane 4's round
356 with the draw queue on, the same pair went from 4.29 to 4.77 frames
a second (+11%; 0.540 to 0.484 processor-seconds a frame).
`HALO2_PORT_PIXEL_CODE=0` turns the code
off, `check` runs both ways and compares every span: in a whole
campaign run 733,625,156 spans in 227,001 draws, none different, and the
pixel plan's check with the code on compared 2,089,481,564 pixels with
the interpreter, none different.

**Where the software path's time goes now** (the steady scene, all
threads): the levels of detail `port_pixel_plan_lods_at` 15%, the
raster stage's bands 13%, the compressed-block reads 18% (DXT1 11%,
DXT5 7%), the texture stages' loop 9%, the swizzled reads 7%, the
combiners' code 6%, the span's output 4%.

**The Vulkan path** hands no draw to the software pixel stage (0 in
every run); its main thread spends 19.8 to 20.0 ms of processor time a
frame, lane 2's part of it 1.4 ms (the corners' assembly, the clips,
the guard band, the cull), unchanged by this round. On lane 4's round
356, early depth (`HALO2_PORT_VULKAN_DEPTH_READ`) cut the Vulkan run's
work a frame from 0.472 to 0.359 processor-seconds (-24%) and raised
its frames a second from 2.87 to 3.04.

## What it found (round 244 of lane 2)

The host's load was between 100 and 150 on 32 processors. Each measure
below is from runs side by side in one batch, over the first level's
steady scene (510 to 780 s of a 780 s campaign run, summed with
`--compare --span 510-780`). The scene is heavier than round 243's:
from about 450 s the view draws about 700 draws and 24,000 triangles a
frame (round 243's: about 190 draws and 6,800 triangles), so the
software path's work there is near 0.81 processor-seconds a frame and
its frames a second near 0.8; the numbers are not comparable with
round 243's.

**A span's levels of detail at once** (`graphics_pixel.c`, part "round
244 (speed)", and `port_raster_band`): where a triangle's stages need
a level of detail at each pixel (weighed through 1/w), the raster
stage keeps the span's four pixels' inputs waiting, and the pixel
stage works out the four pixels' levels a pixel a lane in SSE: the flat
stages' rho and the stage's rule, the cube maps' rho, and the points
of the stages that read through a dot product, each in the steps and
order of `port_pixel_plan_lods_at`. Where both operands of an SSE step
are not a number the result keeps the first's, and the compiler may
swap a step's operands, so a span in which any live lane's rho or
coordinate is not a number is redone pixel by pixel the old way; in
every other span each step has numbers and gives the old bits
whichever operand comes first. `HALO2_PORT_PIXEL_SPAN_LODS=0` turns it
off. The levels of detail's cost (the old function, the span's
levels, the waiting inputs) fell from 95.6 to 80.6 ms of processor
time a frame (-16%; an earlier batch: 95.6 to 83.7, before the log was
left out of the stages whose rule does not read it); the texture
stages' loop rose by 3 to 5 ms and the band walk fell by 4 to 5 ms. The
software path's work a frame moved by -0.4% to -1.7% in four pairs of
runs (0.812 to 0.809, 0.816 to 0.810; earlier 0.816 to 0.802, 0.813
to 0.805), within the runs' noise of about 1%, and the frames a second
did not move measurably. In whole campaign runs with
`HALO2_PORT_PIXEL_PLAN=check` 103,742,055 spans were worked out at
once and 569,480 of them redone pixel by pixel; the check compared
1,814,697,115 pixels with the interpreter, none different (an earlier
run: 1,999,661,990, none). A test of 400,000 made-up spans with special
values, under the four rounding and flush modes, found every kept
level, cube rho and coordinate the old function's bits.

**Where the software path's time goes now** (the steady scene, all
threads): the DXT5 block reads 15%, the raster stage's bands 13%, the
texture stages' loop 9%, the span's levels of detail 9%, the
combiners' code 6%, the DXT1 block reads 5%, the 32-bit swizzled
reads 5%, the span's output 3%.

**The Vulkan path** hands no draw to the software pixel stage (0 in
every run). Its main thread spends 85 to 86 ms of processor time a
frame in this scene; lane 2's part is 9 to 10 ms, most of it the
backend's own setup of each triangle through `graphics_raster.c`: the
texture planes (1.7 ms), the corners' assembly (1.6), the level of
detail planes (1.3), the triangle's levels (1.1), the snap of the
corners (1.1) and the clips (1.0). On lane 4's branch the vertex
stage four vertices at once (`HALO2_PORT_VERTEX_FOUR`, on, against
`0`) cut the vertex stage on the main thread from 26.3 to 13.4 ms a
frame (-49%) and the main thread from 69.3 to 55.9 ms; the run's work
a frame went from 0.681 to 0.655 processor-seconds (-4%) and its
frames a second from 1.97 to 2.05.

## What it found (round 245 of lane 2)

The host's load was between 130 and 185 on 32 processors. As in round
244, each measure is from runs side by side in one batch, over the
first level's steady scene (510 to 780 s of a 780 s campaign run,
summed with `--compare --span 510-780`), where the view draws about 700
draws and 24,000 triangles a frame.

**The triangles' setup** (`graphics_raster.c`, the part headed "round
245 (speed): the triangles' setup", and `port_pixel_lods`): the steps
each triangle takes once before its pixels, on the software path's
drawing threads and, for every draw the Vulkan backend draws, on the
game's own thread.
- The corners' steps (sixteenths of a pixel) come from the SSE unit's
  conversion in line, where they were a call to the C library's
  conversion. This is taken only when both the x87 and the SSE units
  round to the nearest (the start-up's rounding, which the game
  keeps); then the two give the same whole number for every value a
  step takes. Any other rounding goes through the library as before.
- The texture planes and the level-of-detail planes are worked out
  four numbers at once, a coordinate a lane, with the old steps'
  operands. Where both operands of an SSE step are not a number, the
  result keeps the first one's, and the compiler may swap a step's
  operands. So where any number the four lanes give is not a number,
  the triangle is worked again one number at a time; every other
  triangle's steps had numbers, which give the same bits either way.
- The triangle's levels take the log of rho only for the stages whose
  rule reads it.
- A triangle's divisions by w and by its area are made only in the
  bands that hold its rows.
- Each public call keeps only the default form in line; the old form
  and the check are functions of their own.

`HALO2_PORT_RASTER_SETUP=0` gives the old forms; `check` works both and
compares them bit for bit (the run's table "The triangles' setup
check"). On the Vulkan path's main thread, lane 2's files fell from 10.1
to 8.6 ms of processor time a frame (b6; b8: 10.8 to 8.4): the texture
planes from 1.9 to 0.7 ms, the level-of-detail planes from 1.4 to 1.0,
the steps with the library's conversion from 1.5 to 1.1. The levels'
own time did not fall measurably there. On the software path the
band walk rose by 3 to 4 ms a frame, which is the steps' conversion
moved into it from the library (about 3.4% of the band walk at the
start), so the two are about even there.

**Wrapped textures' edges through the block reads**
(`port_plan_bilinear_of`): with the wrap address mode on a texture
whose width or height is a power of two, a bilinear read's whole-texel
place is folded into the texture before the test of whether its four
texels lie inside. Reads near a tiled texture's edge now go through
the quad and pair block reads, where they went through the texel
reader a texel at a time; only a read across the last column or row
still does. The fold is the wrap's own address, and is taken only
where both weights are numbers. `HALO2_PORT_PIXEL_WRAP=0` turns it off.
With the DXT5 alpha's four indices of a row read as one word, the DXT5
block reads fell from 120 to 102 ms of processor time a frame, the
DXT1 reads from 42 to 37 and the swizzled 32-bit reads from 39 to 36
(b6). The palette builder runs more often (2 to 6 ms), because more
reads go through the block reads.

**Tried, not kept: the palette and alpha builders four lanes at once.**
Exact (every alpha table and every palette the same under eight
rounding and flush modes) and two to three times faster on their own,
but no gain in the whole game. Inlined into the DXT5 reader, the new
palette builder made the reader half as long again and slower; kept
out of line, the block reads and builders together took 180 to 182 ms
a frame against 178 to 179 with the old builders.

**The software path's work a frame** fell by 0.4% to 3.9% in nine pairs
of runs over six batches, 2.0% on average (b6: 0.831 to 0.799 and to
0.816 processor-seconds; b8: 0.803 to 0.800, 0.806 to 0.798). Frames a second did not move measurably at
this load: the process got 0.5 to 0.8 processors.

**Every frame unchanged.** Whole campaign runs with
`HALO2_PORT_PIXEL_PLAN=check` and `HALO2_PORT_RASTER_SETUP=check` found
no pixel, step, plane or level different: for example 1,905,228,417
pixels shaded both ways and 1,251,077,706 corner steps (b8), and on
the Vulkan path 47,185,920 triangles' planes and levels (b8). The bench
programs' frames, drawn nine ways (the old files, the new defaults,
each switch off, each check, a pixel at a time and the interpreter)
with one and four drawing threads, were byte-identical, and the
graphics tests' checksums were unchanged.

**Lane 4's early depth test** on the round's starting files: the
Vulkan path's work a frame in the steady scene was 1.235
processor-seconds with it off (`HALO2_PORT_VULKAN_DEPTH_READ=0`) and
0.682 with it on (-45%); frames a second rose from 1.71 to 2.14.

**Where the software path's time goes now** (b6, the steady scene, all
threads): the raster stage's bands 14%, the DXT5 block reads 13%, the
texture stages' loop 9%, the span's levels of detail 9%, the DXT1
block reads 5%, the 32-bit swizzled reads 5%, the span's output 4%.

## What it found (round 246 of lane 2)

The host's load was about 80 to 130 on 32 processors. As before, each
measure compares runs side by side in one batch, over the first level's
steady scene (510 to 780 s of a 780 s campaign run, summed with
`--compare --span 510-780`), where the view draws about 700 draws and
24,000 triangles a frame.

**The band walk** (`graphics_raster.c`, the part headed "round 246
(speed): the band walk's triangles and pixels"): at the start it took
about 107 ms of processor time a frame, and its depth and stencil
tests, three calls a pixel, about 29 more.
- A band's test of whether a triangle has any of its rows walked the
  triangle's blocks of rows with a division for each. It is now one
  test (the same answer for every top, bottom, band and number of bands
  checked: 593 million cases).
- A draw large enough to share had every band (4 a thread) read each
  triangle, snap its corners and work out its area and box, then leave
  most of them to the other bands. The drawing thread already worked
  them out once to find the draw's box; it now keeps them in a list,
  and a band other than the first leaves a triangle by the list alone.
- The depth and stencil compares are three bits a function, worked out
  once a band, and the tests are in line.
- The narrowed range of a row's columns is trimmed at both ends to the
  first and last columns the edges keep. The three edges keep a run of
  columns, so the columns in between need no test.
- The 21 pixel-stage parts' planes of a triangle are worked out four
  at a time, each lane with the old steps and operands. The subtracted
  products are held as they are: without that the compiler turns them
  into added products of a negated operand, which round differently
  when the unit rounds up or down. The list of parts the draw reads is
  made once a band, not once a triangle.

`HALO2_PORT_RASTER_BAND=0` gives the forms before; `check` compares them
(the run's table "The band walk's check"). The band walk with its tests
fell from 136 to 142 ms of processor time a frame to 101 to 109 (b2 to
b6).

**The span's finish**: with neither the alpha test nor the blend on
(and the plan's check off), the plan's finish keeps the pixel and
changes nothing, so the raster stage no longer calls it: 10.1 to 10.6
ms a frame down to 7.5 to 8.2 (b4, b5).

**The block builders** (`graphics_pixel.c`): the palette and alpha
builders' loops written out a value at a time, with the same whole
numbers and the same table, both out of line. About even: the DXT5 and
DXT1 reads fell by 14 ms a frame, because the palette builder was
inlined into them before and is not now, and the builder rose by 14;
the alpha builder fell by 1 ms.

**The texture stages' flat form** (`graphics_pixel.c`,
`port_plan_textures_flat`): a draw whose stages are all flat textures
through the plan's reads (each stage's mode 1, its sampler's fast form)
runs each stage's steps alone, the same ones in the same order (the
coordinates over q unless q is 1, the read at the stage's level of
detail), without the loop's switch, tests and frame. Which form a draw
takes is decided once, when its plan is made. `HALO2_PORT_PIXEL_FLAT=0`
gives the loop alone. The stages' loop and its flat form together fell
from 70 to 72 ms of processor time a frame to 60 to 61 (b5): about half
of the loop's time, 34 ms a frame, was in draws that now take the flat
form, and the flat form takes 23 to 24 for them.

**The blocks' slots by level** (`graphics_pixel.c`, `port_plan_level`'s
`slots`, `port_plan_level_slots`): a drawing thread keeps a compressed
block's palette and alpha values in one of four slots a stage, chosen
by the block's column and row, odd or even, and works one out again
when the block's end bytes are not the kept ones. With the linear mip
filter a pixel reads two levels, and both levels' blocks fell in the
same four slots, so each put out the other's and the builders ran again
and again. Odd levels now have four slots of their own. What a slot
holds is always what its end bytes give, so the values read are the
same. `HALO2_PORT_PIXEL_LEVEL_SLOTS=0` gives the four shared slots. The
palette and alpha builders fell from 38 to 15 ms of processor time a
frame and the DXT5 reads from 90 to 81 (b6, against the flat form
alone).

**The software path's work a frame** fell by 11.4% and 8.8% with the
final files (b6: 0.783 to 0.694 and 0.770 to 0.702 processor-seconds;
the flat form's files gave 0.722 in the same batch), and by 3.5% to
8.4% with the versions before them, in eight pairs of runs over four
batches (b2: 0.765 to 0.730 and 0.779 to 0.722; b3: 0.770 to 0.743,
0.778 to 0.747; b4: 0.770 to 0.742, 0.786 to 0.730; b5: 0.766 to 0.714,
0.774 to 0.709).

**Every frame unchanged.** Whole campaign runs with
`HALO2_PORT_RASTER_BAND=check` and `HALO2_PORT_PIXEL_PLAN=check` found
nothing different. For example, b2's run compared 26,214,400 shared
draws' triangles, 200,544,801 bands' row tests, 728,155,907 pixels'
depth and stencil tests, 14,532,100 triangles' part planes, and
2,241,917,701 columns inside trimmed rows, of which every one was kept
by the edges, beside 1,939,463,841 pixels shaded both ways. The bench
programs' frames, drawn nine ways with one and four drawing threads,
were byte-identical, and the graphics tests' checksums were unchanged.

**The Vulkan path** hands no draw to the software pixel stage. Its main
thread spends about 7.9 ms a frame in lane 2's files, the triangles'
setup, the same as before. Lane 4's round 358 (the vertex stage's
scalar steps on all four lanes, the stream reads once a draw) takes
the main thread from 86.3 to 52.9 ms a frame in this scene, and the
vertex stage from 27.2 to 13.0 (10.6 of it the four-lane run, 2.2 the
stream reads).

## What it found (round 247 of lane 2)

The host's load was about 30 to 40 on 32 processors, lighter than in
round 246, so the same files ran faster: the software path's steady
scene (510 to 780 s of a 780 s campaign run, inside map C) at 3.3 to
3.9 frames a second, the Vulkan path's at 5.7 to 9.0. As before, each
measure compares runs side by side in one batch.

**The draw queue on by default** (`graphics_raster.c`, part "round 242";
`HALO2_PORT_RASTER_QUEUE`, `0` turns it off). Lane 4's round 357 (on
main) has the graphics tests' pixel program wait, as the game does,
before it writes a texture again, so nothing reads a target or writes a
texture under a queued draw without a wait. With the queue, the game's
main thread no longer draws bands itself: its processor time fell from
about 220 to 36 ms a frame, and the drawing threads took the rest. The
work a frame stays the same (b1: 0.669 and 0.661 processor-seconds;
b5: 0.642 and 0.654 at the start, 0.651 and 0.657 at the end), and the
frames a second rose: b1 3.55 to 3.79 (+6.8%), b5 3.30 and 3.27 to
3.45 and 3.43 (+4.5%, +4.9%). The queue's own costs are the copies of
the queued draws' triangles (about 1.5 ms a frame) and a few more
waits and wake-ups. A whole run with its check compared 1,140,319
queued draws' texture stages when each was drawn: 0 had changed.

**Four columns' divisions at once (tried, taken out).** The band walk
divides twice at a pixel weighed through 1/w: one over the sum of the
corners' shares, and one over the depth's plane for the depth on w.
Working out four columns at once (each lane the column's own steps, a
group with a share that is not a number left to the lines before) gave
the same bits on 5 million made-up pixels in the SSE unit's 8 modes and
on 1.13 billion pixels of a whole run, but the band walk took longer:
96 and 100 ms a frame to 107 and 104 (b2). The shares were worked out
for columns the depth test then threw away, and the processor already
overlapped one pixel's divisions with the next pixel's work.

**The DXT5 alpha indices from one word** (`graphics_pixel.c`,
`port_plan_block_texel` and `port_plan_block_pair`): a texel's three
bits come from its row's 32-bit word, as the four-texel reader has read
them since round 245, in place of the two bytes they lie in, for each
texel. The same bits for every place in a block and both directions of
a pair (128 million cases checked). The DXT5 reads fell from 76.3 and
76.5 ms a frame to 73.6 and 74.6 (b3); in b5 the end files' reads were
78.7 and 78.2 against the start's 77.7 and 78.6.

**The bands' slots cleared only where set** (`port_pixel_plan_band`):
at the start of each band of a draw, a drawing thread cleared the valid
flags of all 64 of its compressed blocks' palette and alpha slots, 64
stores to as many cache lines, often in another processor's cache (a
band is taken by whichever thread comes). The band now keeps a bit for
each slot it made valid, and clears those alone: every flag is 0 after
it, as before. The band starts fell from 6.6 and 7.9 ms a frame to 2.8
and 2.9 (b5). A first form, a draw number in each slot compared at each
read, made the starts cheaper still (1.6 to 2.1) but the DXT5 reads
dearer by about 3.5 ms (b4, b5).

**Every frame unchanged.** Whole campaign runs with
`HALO2_PORT_RASTER_BAND=check`, `HALO2_PORT_PIXEL_PLAN=check` and
`HALO2_PORT_RASTER_QUEUE=check` found nothing different: for the end
files, 2,158,873,849 pixels shaded both ways, 1,019,745,613 pixels'
depth and stencil tests, 265,536,811 bands' row tests and 32,505,856
shared draws' triangles, all 0 different. The bench programs' frames,
drawn eleven ways (the queue off among them) with one and four drawing
threads, were byte-identical, and the graphics tests' checksums were
unchanged.

**The Vulkan path** hands no draw to the software pixel stage (every
pixel-stage shape taken as a shader, 0 left to the software path). With
lane 4's rounds 356 to 359 on main, its main thread takes about 44 to
45 ms of processor time a frame in the steady scene (86 in round 246),
of it 6.7 in lane 2's files (the triangles' setup), 9.6 in the
four-lane vertex stage and 5.5 in the C library's copies.

**What is left.** The software path's work a frame is about 0.65
processor-seconds, nearly all on the drawing threads: the band walk
about 100 ms, the DXT5 reads 78, the span's levels of detail 72, the
combiners' machine code 47, the texture stages' loop 36 and its flat
form 23, the swizzled reads 34 + 15 + 15, the DXT1 reads 30, the span's
output 27, the row reads 21. With the main thread at about 36 ms a frame,
an idle host with 16 drawing threads could at best reach about 25
frames a second (0.62 processor-seconds over 16 threads is 39 ms). On
the Vulkan path with a real device, the main thread's 44 ms is the cap
(about 22 frames a second).

## What it found (round 248 of lane 2)

The other lanes' load on the host changed a great deal over the round
(about 7 to 85 on 32 processors), so each measure again compares runs
side by side in one batch, and the gains below differ from batch to
batch with the load.

**Where round 247's time went.** In the steady scene (510 to 780 s of a
780 s campaign run, inside map C) the software path takes about 700
draws a frame, most of them small. Round 247's queue thread drew them
one at a time: the draw's bands went to all the drawing threads, and
every thread waited at the end of each draw for the slowest band. The
queue thread was busy about 67% of the time, the other drawing threads
about 2.2 processors in all, and the main thread 13%: the host's
processors sat idle while each draw's last band finished.

**The band pipeline** (`graphics_raster.c`, part "round 248";
`HALO2_PORT_RASTER_PIPE`, `0` turns it off and goes back to round 247's
queue thread, `check` adds the checks below). The rows are cut into a
fixed set of bands (four for each drawing thread, at most 64). Each band
keeps a ring of draw numbers and draws its draws in their order, on
whichever thread is free, so one band may be many draws ahead of
another. The queue thread sets each queued draw up (clipping, the pixel
plan, the triangles' box) and hands it to the bands its drawn triangles'
rows touch. A draw waits before it is handed over only for an earlier
draw still being drawn whose memory it meets: one that writes what the
draw reads or reads what it writes (the target, the depth buffer, each
texture stage's bytes and palette), or writes the same bytes laid out
another way. The draws are retired in order: their counts summed, their
plans ended. Up to 64 draws are in flight, each with a plan of its own
from a pool of 64 (each plan its own code region).

The fog colour a draw uses is now taken when the game queues it, not
read from the device's state when a band draws it, so a later change
cannot reach a draw still waiting. A whole check run counted 0 such
changes. The triangle and level-of-detail counts are now counted by the
band of a triangle's first row (each triangle once, as before) since
band 0 may not draw every draw.

The steady scene's frames a second (start; the pipeline):

| Batch (load) | Start | Pipeline (32 in flight) | Pipeline (64 in flight) |
| --- | --- | --- | --- |
| b2 (35 to 45) | 2.47 | 5.10, 5.11 (+107%) | |
| b3 (about 50) | 3.31 | 8.61 (+160%) | |
| b4 (75 to 85) | 2.18 | 3.48 (+60%) | |
| b5 (about 70) | 2.39 | 4.23 (+77%) | 5.36, 5.01 (+124%, +110%) |
| b8 (60 to 75, the end files) | 2.70 | | 5.51, 6.57 (+104%, +143%) |

The work a frame stays about the same (b5: 0.662 processor-seconds a
frame at the start, 0.664 to 0.677 with the pipeline; b8: 0.653 at the
start, 0.696 and 0.672 at the end, of it about 1.8% the pipeline
threads' short looks before sleeping); the threads are busy more of the
time. The game's main thread now takes about 55 ms a frame (36 at the
start), but about 31 of it is drawing: it draws bands while it waits
for queued draws. The draws that wait for an earlier draw are about
2.5% (4,581 of 180,099 in a whole check run of the end files: 781
for a write laid out another way, 2,286 reading what an earlier draw
writes, 1,514 writing what an earlier draw reads), and about 0.5% wait
for a free plan.

**Two light menu screens were slower, until the short look.** Most menu
screens gained (b5: the title 7.80 to 8.90, the main menu 4.00 to 5.32, the campaign's first
seconds 3.05 to 5.69), but the level and difficulty screens, about 10
large draws and 1,300 triangles a frame, lost: b5 8.88 to 8.20 and 9.24
to 6.32, with the same processor time a frame. There the bands keep
fewer threads busy (b3: 4.55 and 4.06 processors to 4.15 and 2.96).
Taking one draw at a time from a band (`HALO2_PORT_RASTER_PIPE_TAKE=1`,
a measurement) made them slower still; turning the pipeline off brings
them back. The cause was the wake-ups: with only a few draws a frame,
the pipeline threads went to sleep between draws, and on a busy host a
wake-up took longer than a draw's bands. A thread with nothing to draw
now looks again 4,000 pauses before it sleeps
(`HALO2_PORT_RASTER_PIPE_SPIN`, a measurement; `0` for none). In 200 s
runs side by side (b7) the difficulty screen went from 8.40 frames a
second without it to 11.92 and 12.64 with it (11.80 at the start), the
level screen from 11.92 to 13.20 and 13.92 (12.64 at the start); in the
final batch (b8) they were 8.36 and 9.88 against 8.24 at the start, and
7.88 and 8.32 against 8.04.

The windows after the difficulty screen are not like for like: a
faster run reaches the level's opening sooner, so its window holds
heavier frames (b8's ninth window: 0 draws a frame at the start, 64 and
145 at the end).

**Every frame unchanged.** A whole campaign run of the end files with
`HALO2_PORT_RASTER_PIPE=check`, `HALO2_PORT_RASTER_QUEUE=check`,
`HALO2_PORT_PIXEL_PLAN=check` and `HALO2_PORT_RASTER_BAND=check`
(180,099 draws through the pipeline, the steady scene reached) compared
each draw's texture stages when the bands got it and when it was done
(384,728 stages, 0 changed while drawn), the queued draws' stages
(699,547, 0 changed), 1,868,270,477 pixels shaded both ways and the band
walk's 17.8 million shared triangles, 1.12 billion row tests and 583
million pixel tests: 0 different. The fog colour of a queued draw
changed 0 times while it waited. The bench programs' frames, drawn
thirteen ways (the pipeline off and the queue's check among them) with
1, 4 and 16 drawing threads, were byte-identical to the start's, with
the same triangle counts in their notes, and the graphics tests' lines
were unchanged but for their timings.

**The Vulkan path** still hands no draw to the software pixel stage
(129 shapes as shaders, 0 refused). Its main thread spends about 6.7 ms
a frame in lane 2's files (the triangles' setup and levels of detail)
of about 46 ms.

**What is left.** The work a frame is still about 0.66
processor-seconds, nearly all on the drawing threads (the band walk,
the DXT5 reads, the span's levels of detail, the combiners' machine
code, the texture stages' loops and the swizzled reads, as in round
247). With every thread busy, 16 threads at 0.66 processor-seconds a
frame give about 24 frames a second at best; 30 needs the work a frame
cut to about 0.5 processor-seconds, or more threads on an idle host.
The light menu screens (a few large draws a frame) are now about as
fast as at the start, but no faster.

## What it found (round 249 of lane 2)

The stage files end the round as they began it: the two measures tried
below gave no gain and were taken back. What the round adds is the
harness's view of the threads, and with it where the time between frames
goes.

**Threads busy, and their wait for a processor** (the table's new
section, and a sixth column in the sampler's thread rows). In the final
batch (load about 30 to 35 on 32 processors; the steady scene, 510 to
780 s of a 780 s campaign run inside map C):

| Run | Frames a second | Processor-seconds a frame | Drawing threads at work | Busy (mean) | Waiting | Main thread busy | Waiting |
| --- | --- | --- | --- | --- | --- | --- | --- |
| software, 16 drawing threads | 12.59 | 0.736 | 17 | 53% | 12% | 64% | 8% |
| software, 8 drawing threads | 11.35 | 0.648 | 9 | 76% | 5% | 82% | 3% |
| Vulkan | 8.16 | 0.502 | 32 (the host device's) | 11% | 14% | 37% | 7% |

The drawing threads wait for a processor only about an eighth of the
time and are idle about a third: they have nothing to draw. Eight
threads do less work a frame (0.648 against 0.736 processor-seconds:
fewer threads looking for draws) but give fewer frames. The main thread
takes about 49 ms of processor time a frame, about half of it drawing
bands while it waits for queued draws; its own part is about 24 ms, the
vertex stage about 10 ms of it.

**Where the threads go idle.** Round 248's whole check run (1,786
frames) counted 573,440 waits for the queued draws, of them 2,847 that
found draws still queued (about 1.6 a frame besides the present's) and
one at the top of every present: each frame ends with every queued draw
drawn before the game's next frame begins, so the drawing threads wait
for the main thread's next draws, and the main thread for their last
bands. 10,420 draws (5.8%) waited for a place in the queue, and 4,581
(2.5%) for an earlier draw whose memory they met.

**Tried and taken back.**

- Up to 32 drawing threads (16 before): in two runs side by side (load
  55 to 60) 6.77 frames a second against 7.16, the same work a frame
  (0.703 and 0.706); the 33 threads at work took 4.66 processors, the 17
  of the start 4.89.
- Kept texels (its trial switch went with it): each band kept
  every texture stage's last four texels read inside a level, and a read
  that needed the same four (the next pixel inside the same texel square)
  weighed the kept ones. Exact (a whole check run: 2,117,324,303 pixels
  shaded both ways, 0 different, and the band walk's check 0 different;
  the bench programs' frames, drawn 42 ways with 1, 4 and 16 threads,
  byte-identical), and about a third of the reads (31% to 43%) found
  their four kept. But in runs side by side the work a frame was 0.704
  processor-seconds with it and 0.700 without, the pixel stage's samples
  a frame 211.7 and 213.2: the reads it saves are the cheap ones (the
  block reads already share a block's colours between the four).

**The graphics test's eleventh frame** (lane 4's random texels in each
of the game's texture formats) differs from run to run since round
247's queue: the test lets a texture go and makes the next one at once,
the device's memory gives the same block again filled with zeros, and
draws still queued read the zeros. A wait for the queued draws in the
device memory's release of a texture (lane 4's file) gives the frame
its round 246 checksum in every run, and the whole graphics test passes.

**The Vulkan path** still hands no draw to the software pixel stage
(129 shapes as shaders, 0 refused). Its main thread takes about 44 ms a
frame, about 7 ms of it in lane 2's files (the triangles' setup and
levels of detail).

**What is left.** 30 frames a second at 0.736 processor-seconds a frame
need about 22 processors busy, and the threads are idle about a third
of the time now. The next gains are in that idle time: the present's
full wait (the next frame's game work overlapping the last frame's
bands: the present taken in the queue's order rather than waited for),
then the waits for a queue place and for earlier draws' memory. The
work a frame (the band walk, the DXT5 reads, the span's levels of
detail, the combiners' machine code) has no one large part left.

## What it found (round 250 of lane 2)

Round 249 left the drawing threads idle a third of the time. This round
looked for who they wait for, and moved the largest wait.

**Where a frame's time went.** A scratch copy of the raster stage noted,
every half millisecond, what the queue's thread and the device's thread
were doing, and counted every wait for the queued draws by the place
that asked for it. In map C's steady scene (768 frames, 86.4 ms a frame:
the game's tick 4.1 ms, its drawing calls 80.8 ms, the present's wait
1.5 ms):

| Thread | What it was doing | Share of the time |
| --- | --- | --- |
| the queue's | setting a draw up (its plan, the combiners' machine code, its triangles' list, its bands), 97 draws waiting behind it and 8 bands at work | 42.0% |
| the queue's | no draw queued | 29.1% |
| the queue's | waiting for a free plan (64 draws in flight) | 17.6% |
| the queue's | waiting for an earlier draw whose memory the next one meets | 7.4% |
| the queue's | handing a draw to the bands | 3.8% |
| the device's | the game and its drawing calls | 52.1% |
| the device's | in a wait for the queued draws other than the present's | 39.8% |
| the device's | waiting for a place in the queue | 6.3% |
| the device's | in the present's wait | 1.8% |

One thread's set-up fed sixteen: the queue's thread spent about 12 ms a
frame making plans and machine code while half the drawing threads had
nothing to draw. And the device's thread stood still in the middle of
the frame: 3.9 software clears a frame, 1.9 of them with about 113 draws
still queued, cost 24.1 ms a frame, the opening of a swizzled target
inside a clear 6.9 ms more; the present's own wait was 1.5 ms (17 to
27 ms of an 84 to 123 ms frame in the menus), and the 237 busy tests a
frame almost never found a draw queued.

**Draws set up ahead** (kept; HALO2_PORT_RASTER_AHEAD, on unless 0). Any
thread with no band to draw now sets queued draws up: a drawing thread
before it sleeps, the device's thread at a wait, the queue's thread
while it waits for an earlier draw. The draws are taken one after the
other from one count, each by one thread; the queue's thread still hands
them to the bands in their order. Each plan has a region of machine code
of its own, so two plans begun at once write two regions. A set-up reads
only what the queue kept of the draw and writes only the draw's own
place, so every band draws from the same plan and list as before.

| Runs side by side | Start | End | |
| --- | --- | --- | --- |
| two runs, 420 s campaign, steady scene (260 to 420 s) | 12.23 frames a second, 0.720 processor-seconds a frame | 14.39, 0.701 | +17.7% |
| four runs (both paths, start and end), 780 s campaign, steady scene (510 to 780 s) | 9.14, 0.712 | 10.80, 0.677 | +18.2% |

In the two-run batch the 17 threads at work took 9.86 processors where
they took 8.63 (busy 58% of the time each, 51% before; waiting for a
processor 11%; so idle 31%, 37% before). In the four-run batch 67% of
the draws were set up by another thread than the queue's, and the draws
that waited for a place in the queue fell from 2.8% to 0.6%.

**Calls in the queue's order** (in the stage; the calls belong in lane
4's files and were held as diffs beside this file until lane 4 took them
in its round 364, when the diffs were deleted). A software clear handed to the queue (each band of rows sets its
own rows, between the draws queued before the clear and after it); a
copy of a target made the same way (the present's frame for the window,
so the present itself waits for nothing); and a wait for the queued
draws that read or write some memory alone (a texture's or a surface's,
at its busy test), the other draws left queued. With them in a scratch
tree, side by side with the end files:

| Runs side by side | End files | With lane 4's calls | |
| --- | --- | --- | --- |
| two runs, 420 s, steady scene (the clear, the memory wait, no wait at the present) | 14.03 frames a second, 0.710 | 15.57, 0.695 | +11.0% |
| four runs, 780 s, steady scene (all the held diffs; the wait when memory is handed on a wait for every queued draw) | 10.54, 0.700 | 11.14, 0.675 | +5.7% |
| four runs, 780 s, a second batch of the same | 8.64, 0.672 | 10.57, 0.685 | +22.3% |
| the same batch, the wait when memory is handed on for that memory alone (as held) | 8.64, 0.672 | 9.18, 0.674 | +6.3% |
| four runs (one of them a check run), 420 s, steady scene (260 to 420 s), as held | 7.67, 0.669 | 8.25, 0.681 | +7.6% |
| two runs, 420 s, steady scene, as held | 10.85, 0.667 | 12.09, 0.694 | +11.4% |

With four runs on the machine the runs of one batch differ by about a
tenth from load alone; the two batches of two runs agree on 11% in the
steady scene. In the menus it is larger (two runs side by side: the title
screen 15.43 to 19.37 frames a second, the main menu 14.44 to 18.24,
the level list 23.72 to 29.00). In one batch the waits for the queued
draws fell from 839,680 to 200,704, those that found draws queued from
45,478 to 32,905, and of 506,224 waits for one resource's memory 446
found a queued draw on it.

**Memory handed on with no wait.** The game hands memory on with the
platform's page-protection call (the texture cache lending memory and
taking it back, a map's block, a render surface made in lent memory).
That call is no wait for the queued draws, and the device hears of it
only when the drawing backend is on. With the queue, a draw or a clear
still queued can write such memory after its new user has: the graphics
test showed it as soon as clears were queued (a frame's bytes written
before the queued clear ran). The held diffs make the device hear of
the call on both paths and wait for the queued draws on that memory.

**The Vulkan path** hands no draw to the software pixel stage (129
shapes as shaders, none refused; of the draws through the backend's
pixel stage none left to the software path). 81% of its processor time
is the host device's compiled shaders (a software device on this
machine); the main thread takes about 43 ms a frame, 16% of it in lane
2's files (the triangles' set-up, the levels of detail, the corners'
steps). The three corners' steps in one call (held for lane 4) take the
steps' own part from 1.13 ms a frame to 0.22 ms; the frames a second
are the same within the runs' spread.

**One run alone on the machine** (420 s campaign, the runs one after
the other, so a few percent between them mean nothing). The steady
scene: 14.6 frames a second with the start files, 19.8 and 20.2 with the
end files (the drawing threads busy 80% of the time, the main thread
87%), 18.6 and 21.1 with lane 4's calls: alone, the calls show no gain
in the level (the threads have little idle time left, and the main
thread draws bands while it waits at a clear), only in the menus. A
scratch image of the end files with 32 drawing threads where there are
16 gave 23.7 (one run, not checked, not kept: under load the same count
lost in round 249).

**What is left.** A run alone gives about 20 frames a second in the
steady scene, 14 with two runs on the machine. The work is 0.70
processor-seconds a frame, so 20 frames a second keep 14 processors
busy and 30 need 21, more than sixteen drawing threads and the main
thread can give: more drawing threads when processors are free, less
work a frame, and the main thread's own part (25 to 31 ms a frame, the
vertex stage 10 ms of it) are what is left. With other runs on the
machine the threads are short of processors and idle about a third of
the time, and there lane 4's calls give 11%. The waits that stay are a
swizzled target's opening and closing and a lock on a target with draws
queued. The work a frame has no one large part.

## What it found (round 251 of lane 2)

Round 250 left a lead: a run with the machine to itself gained from 32
drawing threads, a run beside other runs lost with them. This round made
the count follow the processors the host has free, and looked at what
else holds a frame up. Lane 4's calls of round 250 (the queued clear and
copy, the wait for one memory's draws) are in the tree it started from.

**The threads at work follow the free processors** (kept;
HALO2_PORT_RASTER_FOLLOW, on unless 0). As many drawing threads are
started as the host has processors, 32 at most. Sixteen are always at
work (round 250's count); the others are parked, asleep and holding no
band. Four times a second the queue's thread adds up, over the drawing
threads, the time they were awake and the processor time they had (each
thread's own clock): the difference is time they were ready to run and
the host had no processor for them. Under 3% of the time awake, two
more threads go to work; over 8%, as many fewer as waited on average
(two at least); when the threads slept most of the time, nothing
changes. The bands are the same whatever the count at work (64 with
sixteen threads started or more), a band's draws are drawn in their
order by one thread at a time, and a thread parks only between two
looks at the bands, holding none: every pixel is drawn as before.
HALO2_PORT_RASTER_THREADS still asks for a count, all of them at work,
now up to 32.

One run alone on the machine (420 s campaign, the runs one after the
other, nothing else of any size running; map C's steady scene, 260 to
420 s):

| Run | Frames a second | Processor-seconds a frame | Drawing threads at work | Their processors | Busy, each | Main thread busy |
| --- | --- | --- | --- | --- | --- | --- |
| the start files | 21.57 | 0.688 | 16 | 14.5 | 85% | 85% |
| the end files, the follow off | 22.12 | 0.673 | 16 | 14.5 | 85% | 88% |
| the end files | 27.17 | 0.739 | 16 to 32 | 20.1 | 61% | 81% |
| the end files, a second run | 26.60 | 0.746 | 16 to 32, 29.5 on average | 19.9 | 60% | 81% |
| the end files, 32 threads asked | 25.50 | 0.742 | 32 | 19.0 | 58% | 77% |

In the second run the count was looked at 1,592 times in the whole
run: 135 looks put two more threads to work, 127 fewer, and the
threads had no processor 5% of the time they were awake. The
work a frame grows by 8% from the follow off to on (more threads
looking for a band, more caches to fill), the frames a second by 20% to
23%; from the start files they grow by 23% to 26%. Thirty-two threads
asked for and all at work give less than the follow does: the count
that suits a scene is not always the most. The screens, alone (frames a
second, start files and end files):

| Screen | Start | End | |
| --- | --- | --- | --- |
| title screen | 22.40 | 24.27 | +8% |
| choose profile | 13.52 | 15.16 | +12% |
| profile name keyboard | 12.52 | 13.76 | +10% |
| main menu | 21.84 | 25.24 | +16% |
| campaign options | 15.24 | 17.20 | +13% |
| select level | 35.16 | 44.20 | +26% |
| choose difficulty | 31.92 | 38.04 | +19% |
| map C's opening, three windows of 25 s | 27.68, 18.80, 21.56 | 27.04, 21.00, 25.92 | -2%, +12%, +20% |
| map C, to the run's end | 21.55 | 27.05 | +26% |

With other runs on the machine (lane 11's two whole-game runs all
through, 40 to 80 threads ready to run on 32 processors) the count
stayed at sixteen in every run: the threads at work had no processor
29% to 59% of the time they were awake. Side by side on that
machine the steady scene gave 6.43 frames a second with the start files
and 7.04 with the end files in one pair, 7.63 and 8.33 in a batch of
three: inside the tenth that the load alone moves a run there, so under
load the end files draw as the start files do, where 32 threads lost in
round 249.

A Windows build has round 250's threads: its host layer has no clock
for one thread's processor time, and it answers the question of how
many processors the host has with a fixed number, so the stage takes
sixteen threads there on any host (asked of lane 12 in the round's
report).

**The plans' band parts shared** (kept). Each draw in flight has a plan
of its own, and each plan had a part for each of the 64 bands (a band's
levels of detail, its rows of texels and its counts, 13,056 bytes):
0.84 of a plan's 1.14 million bytes. A band draws one draw at a time,
so the parts are the bands' now, one set for every plan, and a plan is
0.30 million bytes. The checks' counts, which were taken out of the
parts at each draw's end, are sums of counts that only grow. With 128
plans where there were 64 the image's zeroed memory is 44.9 million
bytes where it was 78.1.

**The draws in flight** (a switch, HALO2_PORT_RASTER_FLIGHT: 8 to 128;
64 as before unless asked). The queue's thread waits for a free plan at
1.5% to 3% of the draws. With 128 in flight, pairs of runs side by side
on the loaded machine gave 9.29 frames a second against 7.55 (+23%),
then 7.61 against 8.33 (-9%), 10.20 against 10.05 and 8.33 against
8.21 (+1.5% both): no gain is shown, and the first pair's was the
load's. The switch stays for the measurement; the default is unchanged.

**A draw that meets an earlier one, handed over at once** (tried, not
kept). 1% to 4% of the draws (8 to 27 of a frame's 697) read memory
that a draw still in flight writes, or write what it reads or writes
another way; the queue's thread waits there until that draw is counted
done, and nothing is handed over meanwhile. The trial handed such a
draw over at once with the number it waits for, and a band left a
waiting draw at its head alone until that number was done. The frames
were the same under every check, but side by side it gave 8.21 frames a
second against 8.11 with 2% more work a frame (0.565 processor-seconds
against 0.553): a band with a waiting draw at its head was looked at
over and over (43 million looks in a run), and with more draws in
flight 17% to 25% of the draws met an earlier one. A note above the
hand-over in the raster stage's file keeps the numbers and what a
second try would need.

**The Vulkan path** still hands no draw to the software pixel stage or
to the queue (128 shapes as shaders, none refused, no draw left to the
software path), so the drawing threads are never started there and
nothing of this round changes it. A pair of runs side by side, the
start files and the end files, two check runs beside them: 4.87 and
4.96 frames a second, 0.462 and 0.470 processor-seconds a frame, 80% of
it the host device's compiled shaders (a software device on this
machine). The main thread is 12% to 13% of the processor time, and 27%
of its samples are in lane 2's files, in both runs: what the backend's
draws need of each triangle (its assembly, its planes for the depth,
the textures and the levels of detail). The pair ran slowly enough
beside the other runs that its 260 to 420 s were still map C's opening,
up to 107,000 triangles a frame, so that share is not the steady
scene's of round 250.

**What is left.** Alone, the steady scene is at 27 frames a second,
36.8 ms a frame, where 30 need 33.3. The drawing threads are no longer
what is short: with up to 32 at work each is busy 61% of the time and
waits for draws the rest. The main thread is busy 81% of the frame,
about 29 ms: lane 4's vertex stage 9.7 ms (its run of four vertices at
once), reading the vertices and the device's other files 3.7 ms, lane
2's own part of a draw call (the triangles' assembly, the cuts at the
guard lines and at w, the cull) 2.3 ms and the bands and set-ups it
does while it waits 4.6 ms, a copy in the C library 2.4 ms, the game
2.9 ms. So what stands before 30 is the main thread's own work a frame,
the vertex stage first, then the copies of a draw into the queue; and
under load, as before, the processors.

## What it found (round 252 of lane 2)

Round 251 left the device's own thread as what holds a frame up when a
run has the machine to itself: busy about 80% of a 37 ms frame in map
C's steady scene, with a copy in the C library of unknown owner. This
round named that copy, cut the work the cull did after the assembly,
and tried handing a draw's list to the queue whole.

**The steady scene by its draws** (`--scene 697`, above). A run beside
other runs reaches map C's steady scene later than a run alone, so the
same span of seconds is not the same frames; the scene's windows are
picked by their draw calls (697 a frame) wherever they fall, and the
table gives the device's thread's processor time a frame by owner and by
function. Two runs of the round's start files alone, one after the
other: 26.35 and 25.41 frames a second, the device's thread 29.98 and
30.31 ms a frame (lane 4's files 14.1, of them the vertex stage's run of
four vertices 10.1; lane 2's 6.9; the C library 3.3; the game 3.0; the
host's clock 1.2, which the frame notes' timing costs, so a player's
run does not pay it).

**The copy named.** The C library's copies were 2.5 ms a frame on the
device's thread; the copy of a draw's triangles into its slot in the
queue is now a call of the raster stage's own (the same bytes, moved by
the processor's string move), and the samples put 1.5 ms of the 2.5 in
it. The rest is the library's other copies and fills there (each draw's
pixel state of 2,952 bytes cleared and copied, a cut's triangles).

**The cull at the assembly** (kept; HALO2_PORT_RASTER_CULL, on unless
0, `check` to compare). The triangles the cull drops (about half of what
the assembly makes in the level) were written, 348 bytes each, then the
kept ones moved down over them. The assembly now leaves out a triangle
the cull would drop where no cut before the cull can touch it (every
place finite, every w past the eye's plane and past the near plane the
device cuts at on w, inside the depth range when that cut is on); the
cull's own test on the same bits decides, so the list after the cull is
the same triangle for triangle. In a run alone 132 of 138 million culled
triangles were left out there. The cull fell from 0.29 ms a frame to
0.09; the assembly stayed at about 1.2 ms (reading the vertices is most
of it, and its writes had gone to a list the cache holds).

| Run alone, steady scene | Frames a second | Device's thread, ms a frame | Peak memory |
| --- | --- | --- | --- |
| start files | 26.35 | 29.98 | - |
| start files, again | 25.41 | 30.31 | 549 MB |
| the cull at the assembly, the copy named | 26.54 | 29.62 | - |
| the same, the end of the round's cull and copy | 26.66 | 29.53 | 550 MB |

So about 0.5 ms a frame off the device's thread and one to five percent
more frames a second, inside what two runs of the same files differ by.

**The copy with streaming stores** (kept; HALO2_PORT_RASTER_STREAM, on
unless 0). The slot's list is read by the drawing threads and never by
the device's thread again, so the copy now writes it past the caches,
16 bytes a store (the same bits), with a fence before the slot is
published. A run alone, against the string move: the copy 1.48 ms a
frame to 1.00, the device's thread 29.53 ms to 28.51, 26.66 frames a
second to 27.40, the drawing threads' work the same (0.713 and 0.720
processor-seconds a frame).

**The list handed to the queue** (tried, not kept). The device's list,
made just as long as the primitive needs, taken by the queue's slot in
place of a copy, and the slot's old list given back to the device. The
copy went, but the assembly then wrote into lists the drawing threads
had read last, and doubled (1.1 ms a frame to 2.4 and 2.6): 29.90 ms a
frame and 26.31 frames a second against 29.53 and 26.66, with 44 MB more
peak memory. Trading only where the list is not much longer than the
draw took 21,617 lists of 8.4 million draws. What would take the copy
away is a draw that does not write its triangles at all.

**Every frame the same.** The graphics test gave its 11 checksums by
default, under the cull's, the queue's and the pipeline's checks, and
with both switches off; 15 bench frames drawn 135 ways came out the same;
two whole-game runs under the cull's check compared 9.8 and 10.7 million
triangles the assembly would leave out with those the cull dropped, none
different. On the Vulkan path no draw reaches the software stages, but
the assembly is shared: the main thread's samples in map C's opening
fell 6% there.

**What is left.** Alone, the steady scene is at about 27.4 frames a
second, 36.5 ms a frame where 30 need 33.3. The device's thread is busy
28.5 ms of it: lane 4's vertex stage 9.8 ms, reading the vertices and the
device's other files 3.7 ms, lane 2's part of a draw 2.8 ms (the assembly
1.1, the queue's copy 1.0, the cuts' whole-list copies 0.6, the cull
0.1), the C library's copies and fills 0.9 ms, the bands and set-ups it
does while it waits 4 to 5 ms, the game 2.8 ms, and 1.2 ms of the host's
clock that the frame notes' timing costs (a player's run does not). The
three menus with the most text are still at 14 to 18 frames a second.

## What it found (round 253 of lane 2)

The machine was never quiet this round: other work kept its load between
18 and 90 on 32 processors, and in the round's later runs the drawing
threads were without a processor for half the time they were awake. A
run alone could not be had, so the changes were timed in pairs (two runs
at once, the same image, the change on in one and off in the other), by
the processor time a frame each function took, which the load moves far
less than the frames a second.

**The waits** (the table above). The hand-over, which gives each queued
draw to the bands, stops at a draw whose memory meets an earlier draw's
until that draw is done; the bands then run dry behind it. In map C's
level, without this round's changes, that wait was 31% of the wall time:
16% a draw reading what an earlier draw writes (a texture drawn into, then
read), 5% a draw writing what an earlier draw reads, and 10% writes to
the same memory laid out another way. In the menus the last kind was
none.

**Writes in the same rows** (kept; HALO2_PORT_RASTER_ROWS, on unless 0).
Two draws that write the same memory, both in rows (a target not
swizzled, or a depth buffer), from the same start with the same pitch,
were taken as laid out alike only when their widths, heights and formats
were the same too. A band draws the rows it is dealt by the row alone,
so a pixel of either draw in the same row is drawn by the same band, in
the draws' order, whatever the sizes and formats; round 250 had already
said so for a clear's rows. Over a whole run 5,281 waits were spared;
the run with it had no wait on writes laid out another way at all, the
run without had 16.3 s of them. Over the run the hand-over waited 26,269
times for an earlier draw against 44,968 (120 s against 169 s), and in
the level's span that wait fell from 31% of the wall time to 14%; the
time moved to the bands themselves (the hand-over waiting for a free
plan, the device's thread for the queued draws), which under the load
were short of processors.

**A depth buffer only tested** (kept; HALO2_PORT_RASTER_TESTED, on
unless 0). A draw with the depth test on, depth writes off and the
stencil off never stores a depth word, so its depth buffer counts as
read: it no longer meets a texture another draw reads from that memory,
nor another draw that only tests it. A small gain: 1,537 waits spared
in a run of about 1.5 million draws.

**The 8888 texels' four parts at once** (kept; HALO2_PORT_PIXEL_BYTES,
on unless 0). A bilinear read of a four-byte texel made each of its four
parts through the table of the 256 values over 255, a load each. The
four bytes now become four whole numbers in one vector and one four-lane
division by 255 gives the table's own values (checked number by number
when the stage starts, and used only where the draw's unit rounds to the
nearest); a row's two texels come in one read. The reader of 8888
textures in rows took 8 and 9% less processor time a frame in the menus
in two pairs (83.7 to 76.8 ms and 83.2 to 75.6 ms of processor time a
frame); the swizzled ones were unchanged within the pairs' spread, the
division costing what the loads did.

**A compressed level decoded a block at a time** (kept;
HALO2_PORT_PIXEL_DECODE, on unless 0). The Vulkan path asks the pixel
stage for a texture level's values (to make the backend's own copy of a
texture), and each texel of a compressed level was decoded from its
block alone: the block's colours and alphas worked out 16 times. Each
block is now decoded once with the same sums. On the Vulkan path in map
C the decode's share of the main thread went from about 3.4% to 1.6%; a
test of 13.6 million texels took a third of the time, byte for byte the
same.

**The Vulkan path** spends a third of its main thread in the raster and
pixel stages' files though no draw reaches the software stages (4
primitives of 684,088 in a run, on the 64 x 64 swizzled targets): the
level of detail's planes for each triangle (12 to 14%), the assembly (6%),
the triangle's levels (5%), the texture planes (2%). The samples put
about half the planes' time on the lines finding which stages need them,
a test that called into the
pixel stage's file up to five times a triangle and kept its answer in
memory across the calls; the test is now made in line (the form one
number at a time still calls, and the set-up's check compares the two):
a bench of the planes alone, the best of ten runs, went from 58.1 to
50.9 ns a triangle, the planes the same byte for byte, and side by side
on the Vulkan path in map C (the same frames) the main thread's planes
went from 3.31 to 2.43 ms a frame. The planes are
still made for all four stages whatever the draw reads; the Vulkan
backend's record copies all of them, so that waits on the graphics lane.

**Every frame the same.** The graphics test gave its 11 checksums by
default, under the plan's, the set-up's, the cull's, the queue's and the
pipeline's checks, and with the four switches off; the bench's 15 frames
came out the same 840 ways (the start's files and the new ones, the
switches one at a time and together, the checks, 8 and 128 draws in
flight, one to 32 drawing threads), and the plan's check found no pixel
different.

**What is left.** With the bubbles behind the meets mostly gone, the
bands are what a frame waits for when processors are short. The meets
that are left are real orders (a texture drawn, then read); finer tests
(the rectangle a draw writes against the part of a texture another reads)
could pass some. The device's thread still copies each draw's pixel state
(2,952 bytes) into the queue and the whole list of a draw that the cuts
touch.

## What it found (round 254 of lane 2)

**The start, alone.** For a few minutes the machine was nearly quiet
(load 8 before the run), and the round's starting image ran alone: map
C's steady scene at 20.0 frames a second over 126 s, 26.2 in its best
thirty seconds. Even there the device's thread spent 46% of the wall time
waiting for every queued draw. The rest of the round the load stood
between 45 and 137, so changes were timed in pairs, two runs at once.

**Who waits.** A scratch image timed each of the device's waits by the
place that made it. One cause hides another here: a wait that finds the
queue empty costs nothing, so when the first wait of a frame goes, the
next one inherits its time. In the steady scene, in the order they came
up:

- the visibility tests of the lens flares, about six ended a frame: a
  test's draw answers with its own pixel count, so it was drawn at once,
  after every queued draw. The game reads each count two frames later;
- the swizzled targets, about three draws a frame: such a target is drawn
  in a copy of its pixels in rows, made before the draw and put back
  after it, each of the two after every queued draw. With the visibility
  tests out of the way the first of them waited 60 ms a frame;
- a texture's lock, one every four frames, 9 ms a frame;
- the frame file this harness asks for, once a second: about 50 ms of
  every second. It is the harness's own cost, not the game's.

**Counts that come later** (in graphics_raster.c, off until the device
asks; HALO2_PORT_RASTER_VISIBILITY). A visibility test's draw goes in the
queue like any other, with the test's number; its pixels, added up over
the bands when it is counted done, are given back to the device
afterwards. A test whose result is read before its draws are done waits
for those draws alone.

**Swizzled targets in the queue's order** (the same way;
HALO2_PORT_RASTER_CLEAR=0 turns it off with the queued clears). The copy
into rows and the copy back are queued as clears are, each band copying
the pixels of its own rows. A band that reads what it wrote itself waits
for no other band, so a run of such draws goes through without a stop.

Both need calls from the device's files, which are another lane's; its
half is a few lines (with the same step for a texture's lock and a vertex
buffer's busy test, which now wait only for draws on their own memory).
With both halves in, side by side with the start's image under a load of
about 70: the steady scene 7.73 to 9.06 frames a second (+17%), the
device's thread waiting for every queued draw 49.7% of the wall time to
4.9%, and what is left of it is the frame file.

**A draw's state copied in parts** (kept; HALO2_PORT_RASTER_KEEP, on
unless 0). Three quarters of a draw's 2,952-byte pixel state are the
tables of 16 texture levels a stage, most of them never read. The queue
now copies only the lines a draw reads, into the slot and out of it for
each band. The check fills the lines left out with a pattern, so a reader
that did reach one would show.

**A texture's levels worked out once a shape** (kept;
HALO2_PORT_PIXEL_LEVELS, on unless 0). The levels' places and sizes
follow from the texture's format word alone, so they are kept for each
such word instead of worked out for every stage of every draw. The work
went from 0.44 to 0.03 ms a frame on the device's thread.

**The queue without its lock** (kept). The device's thread took the
queue's lock twice for each draw, against every drawing thread that
counted one done. It now reads and moves the counts without it, and takes
it only to sleep or to wake the queue's thread: 0.28 to 0.09 ms a frame.

**A finer test for the meets, not made.** Round 253 thought the rectangle
a draw writes, against the part of a texture another reads, could spare
some of the waits on a texture just drawn. Measured on 31,689 of them it
would have cut their 107.4 s to 106.4 s: nearly all read a whole target
that was just drawn, one full-screen pass after the other.

**Passes that follow the bands of the draw before** (kept;
HALO2_PORT_RASTER_PASSES, on unless 0). That is what those waits needed
instead. The rows such a pass reads are known beforehand: it is a few flat
triangles that read a one-level texture in rows, so a pixel's row in the
texture comes from a plane over the screen. The hand-over works out, for
each of the draw's bands, which bands wrote the rows it may read (with a
margin for the filter's second row and the rounding), and hands the draw
over at once. Each band then waits until those bands alone are past the
earlier draw, and a thread that meets a band that must wait goes on to
another one. The same table, read the other way round, serves a draw that
writes what a pass before it reads. Any other read waits for the whole
earlier draw as before, and the pipeline's check, which hashes a texture
over a whole draw, turns this off.

One image with the switch off and on, two runs at once, under a load of
about 105: over the 150 s both spent in the steady scene, 711 and 753
frames (+6%), for the same processor time a frame (0.63 processor-seconds
in the other threads). The menus gained more: choose profile 3.00 to 3.68
frames a second, campaign options 3.28 to 4.32, select level 9.92 to
13.44, choose difficulty 10.68 to 14.32. Over the whole run the
hand-over's waits for an earlier draw went from 216.6 to 104.5 s, and
161,827 draws were handed over this way. Much of what was spared turned
into waiting for a free plan (138.8 to 250.8 s), which means the bands
have all the work they can take: on a machine this full, processors are
what is short.

**All of it, side by side with the start.** With the device's half in,
under a load of about 117: the steady scene 4.08 to 5.02 frames a second
(+23%, the same 60 s of both runs) and the seven menu screens 6 to 34%
faster. Without it, under a load of 81 to 117: the menu screens 11 to 39%
faster, but the steady scene only 7.51 to 7.77 (+3.5%, the same 132 s),
because there the device's thread still waits for every queued draw at
each visibility test and swizzled target. The end was not measured alone.

What is left of those waits was counted by its reason, in a run of 321 s:
34.8 s, of which 34.4 s were draws with perspective whose texture
coordinates are projected too, 30.8 s of them draws of the scene that read
the target just drawn through their first stage (about half of that time
in draws of at most 16 triangles). Such a draw's rows are not on a plane
over the screen, but they lie between those at each triangle's corners
where the corners' last coordinates have one sign, so a coarser table
could be made from the corners.

**Every frame the same.** The graphics test gave its 11 checksums by
default, under every check, and with the round's switches off, with and
without the device's half. A stress program made of random draws, clears,
target switches, visibility tests, locks and busy tests, linked with the
start's files and with the new ones, hashed every target's bytes and
every count. Before the passes, 16 seeds of 24 frames gave the same hash
in twelve ways (one to 32 drawing threads, 8 draws in flight, the checks,
the switches off): 31,656 draws a way, 11,271 of them on swizzled targets.
With them, 24 seeds of 16 frames did in fifteen ways: 47,828 draws a way,
20,455 of them handed over as passes, most from chains of random passes
between the targets (turned over, scaled, wrapped, blended, partly
covering), and 1,747 visibility counts compared, none different.

## What it found (round 255 of lane 2)

**The steady scene alone.** For half an hour the other lanes left most
of the machine free (a load of about 30 on 32 processors with the run's
own 17 in it), and three runs went one after the other, each alone, with
their threads short of a processor only 3 to 5% of the time. Map C's
steady scene over the same 126 s:

- the round's starting files: 18.1 frames a second;
- the same with the device's half of round 254 (another lane's few
  lines, still not in): 23.6, +31%;
- that with this round's extension of the passes on: 23.7.

So the device's half is worth more alone than under load (+23% last
round), and the extension below is worth nothing there. With the half in,
the device's thread is busy 84% of a frame (35.5 ms of 42.3): it is what
the frame waits for now, and the drawing threads have 16 to 18 processors
at work of the 20 that were free.

**Passes whose triangles are weighed through 1/w** (in graphics_raster.c;
off unless HALO2_PORT_RASTER_PASSES=w, or a number above 16, the most
triangles such a draw may have). Round 254 left the draws of the scene
that read the target just drawn at each pixel's own place: their texture
coordinates are projected, so the row a pixel reads is not on a plane
over the screen. But the band walk gives a pixel each corner's share,
none below 0, and reads the row coordinate over the last one, both
weighed by the shares. Where the last coordinate has one sign at the
three corners, that is a mean of the corners' own quotients, so it lies
between them; and over the pixels of a few rows it lies between its
values where the triangle's edges cross the first and the last of those
rows and at the corners between them, since a quotient of two planes is
largest and smallest at the corners of a piece cut straight. The
hand-over makes the same table as for a flat pass from those points, with
a row more at each side of the rows and two and a half rows' margin for
the filter and the rounding. A triangle of at most three blocks of rows
uses its corners alone, so a mesh of thousands of small triangles costs a
few steps each. Triangles whose numbers could round badly are refused
(corners far off the screen, last coordinates of two signs or a million
times apart), and the draw then waits as before.

**A swizzled texture read after its copy back** (the same table). A
swizzled texture's coordinate is a fraction of its height, so its rows
are that times the height; the queued copy of a swizzled target's rows
back into its memory writes each band's own rows. A pass that reads such
a target follows the copy's bands. This needs the device's half too.

**What it gave.** One image, the switch off and on, two runs at once,
twice, while the machine was held at four times its processors: over the
whole run the hand-over's waits for an earlier draw fell from 101.0 to
75.0 s and from 71.2 to 46.9 s, the reads of what the draw before wrote
from 56.1 to 32.8 s, with about 15,800 draws handed over this way in ten
minutes. But the frames went the other way: the steady scene 2.86 to 2.29
frames a second in the first pair and 3.58 to 2.96 in the second (a third
run beside it, 2.99), the menu screens up to 25% slower, for 6.5% more
processor time a frame. Each run had about two processors there; a band
found waiting sends its thread to look for another, and when none is
free that is one more thread asking for one, ahead of the device's
thread, whose wait for every queued draw grew from 72.8 to 86.7 s. Alone,
the two settings came out the same in the steady scene (23.6 and 23.7),
for 2.6% more processor time. In the menus one pair of runs alone gave 3
to 29% more frames with it on, and a second pair, made after the other
lanes' work had come back, gave up to 31% fewer with it on: there the run
with it on waited 22% of its time for a processor and the other 12%, so
neither pair says much. With no gain shown and a loss under load, round
254's passes stay the default and the extension is a switch.

**What is left of the meets.** A scratch image counted the hand-over's
waits by their reason with the extension on: 43.4 s in a run of 574 s.
About 34 s of it, three quarters, is draws weighed through 1/w that the
bound still refuses: 10.4 s in draws of at most 16 triangles that read
the target through their first stage, 15.6 s in meshes of up to 4,096
triangles, and 7.8 s where a queued clear waits for such a draw before
it. Which of the bound's tests refuses them was not counted. Most of the
rest, about 10 s, is the light passes' reads in the second mode (all
three coordinates projected), which the table doesn't cover.

**Planes for the stages that are named** (kept). The four-lane form of a
triangle's level-of-detail planes, which the band walk's set-up and the
drawing backend's record both ask for, now makes only the stages named
as read or needed; the other stages' planes are left as they were, which
the record's lane agreed to. Its check fills them with a pattern and
compares the named ones. It is 0.3% of the drawing threads' time, so no
gain shows.

**Every frame the same.** A scratch test walked 800,000 random triangles
weighed through 1/w as the band walk does, with its own single-precision
steps, in the four rounding modes of the vector unit, and compared the
row every pixel read with the table's bands: 6.9 billion pixels, none
outside; two planted faults (the edges' crossings left out, the margin
taken away) were caught at once, by 18 million and 1.7 million pixels.
The stress program of round 254 got projected quads and meshes in its
chains of passes. With the final file, 12 seeds in 23 ways gave the same
hash as the start's files, with the device's half and without it: about
51,000 draws a way, 32,382 handed over as passes with the extension on,
13,801 of them through 1/w, and 1,687 visibility counts compared. The
forms the code went through before, with the extension on in nearly
every way, did the same over 60 more seeds. The graphics test gave its
11 checksums in eight passes (with and without the device's half: by
default, under every check, with the switches off, with the extension
on), and a run of the whole game under the checks compared 4,331
visibility counts and over a million samplers' levels with none
different.

## What it found (round 256 of lane 2)

**A span's pixels side by side from end to end** (on; in
graphics_pixel.c and graphics_raster.c, the parts headed "round 256").
Until now a drawing thread took four pixels at once in two steps, the
levels of detail and the combiners, and one at a time in all the others:
the edges, the depth and stencil tests, the inputs, the texture reads,
the blend and the store. Now every step from the row's columns to the
stored words takes eight pixels at once on a processor with AVX2 and FMA,
and four on any other x86 one. The code is written once: each of the two
files includes itself twice at its end, for the two widths. What each
piece did:

- the band walk's rows, eight columns at a time, in a small triangle by
  the edges' signs alone;
- a texel as one 32-bit word whatever its format, compressed blocks
  kept in a small tile of rows a stage, each block looked up once a
  span; the clamp, the border and the wrap on a power of two in the
  lanes;
- the combiners written again for eight pixels, from the program's
  values and not register by register: equal values once, values nothing
  reads left out, and a clamp left out where the value's range shows it
  does nothing;
- a triangle's last pixels, too few for a span, wait for the next
  triangle's of the same draw;
- no level of detail for a stage whose texels are the same at any level,
  and no logarithm for a span with no pixel past level 0;
- the next triangle, and the depth and pixel rows it covers, fetched
  before they are needed.

**What it gave.** Map C's steady scene (697 draws a frame), the round's
starting files and its last ones side by side, processor time a frame in
the drawing threads: 644 ms and 280 ms, 56% less; on the device's thread
42.5 and 24.1 ms. (Round 255 had 667 ms for the start's code on a
quieter machine, so the figure hardly moves with the load.) The menus
past the title screen take 27 to 52% less. By kind of work, in ms a
frame of the drawing threads:

| Work | Start | End |
| --- | --- | --- |
| the texture reads | 306 | 106 |
| the band walk: rows, tests, inputs, blend, stores | 132 | 65 |
| the combiners and the span around them | 77 | 16 |
| the levels of detail | 63 | 26 |
| looking for a band to draw, the queue, waiting | 21 | 23 |

**Frames a second** could not be measured as last round did: the other
lanes held the machine at four to seven times its processors for the
whole round, and each run got about one processor. There the scene went
from 1.45 to 2.66 frames a second over the same 297 seconds. With free
processors the frame would wait for the device's thread, which now has
24.1 ms of work a frame, a quarter of it bands it draws itself.

**A trap in the frames a second of a loaded machine.** A run now and
then starts itself again under another name (the device's memory needs a
place the host sometimes gives to a library). On this machine processes
of the game's usual name run at a lower priority than others, so such a
run gets four to six times the processor time of the ones beside it, and
its frames a second say nothing about the code. The sampled threads'
name in the table shows it: compare frames a second only between runs
whose threads have the same name, and processor time a frame otherwise.

**The draws the passes' table refuses.** With HALO2_PORT_RASTER_PASSES=w
(round 255; still off by default) a counting image kept which of the
table's guards turned a draw weighed through 1/w away, each time such a
draw met one it reads from. In map C's steady scene, once it has settled,
the extension takes no draw at all: the 18,948 it took in that run came
before, in the menus, the loading and the scene's first frames. Over the
scene's last 461,774 queued draws (about 660 frames) it refused 24,753
times for a flat triangle (one with the same w at its corners) inside a
draw of more than 16 triangles, and 2,608 times for a q that is zero, of
both signs or out of range. The guards on the corners' places, on w and
on the size and spread of the coordinates refused nothing in the whole
run. Before that it refused 9,845 times for the flat triangle, 7,853 for
a stage in texture mode 2, 420 for a draw of more than 4,096 triangles,
110 for a flat triangle's own guards and 6 for q. Round 255's runs show
the same (their count of such draws stands still in the scene), so the
frames lost there under load were not lost by draws the extension took.
It can only be worth a new try once a flat triangle in a large draw is
taken too: by its corners' rows, with the guard on slivers kept, since a
flat triangle's coordinate comes from a plane.

**Every frame the same.** `HALO2_PORT_PIXEL_WIDE=check` draws every band
of such a draw both ways, by the steps before this round and by the new
ones, and compares the bytes, the pixels and the counts; the table has
its last counts. A run of the whole game under it, into the steady
scene, drew 7,143,424 bands both ways (2.7 billion pixels) with none
different, and the graphics test's programs 70,895 with none different.
Random draws over every texture format, address mode, filter, blend and
test gave the same hash with the start's files and the last ones in
every way tried. The graphics test gave its 11 checksums by
default, under the check, held at four pixels and with the delay below.
The check compares only the counts a band
makes: with one drawing thread a draw's counts are the device's own, to
which the thread that hands the draws over adds meanwhile, and the
check's first form reported those as differences.
`HALO2_PORT_PIXEL_WIDE=0` is the loop before this round, `4` holds the
width at four, and `check4` compares that one.

**A delay for tests.** `HALO2_PORT_RASTER_DELAY=N` keeps every band of a
queued draw back N microseconds, so that a frame or a result read
without waiting for its draws is read before they are done and a test
sees it. No byte changes with it: the graphics test and the random draws
give the same checksums at 200 and 300 microseconds.

## What it found (round 257 of lane 2)

**The steady scene, alone on a quiet machine, start and end.** For the first
time in two rounds the machine's load fell under 40 (23 to 37 on 32
processors), so the scene ran alone, 300 seconds a run, 68 of them in
the scene: 24.3 frames a second with the round's starting files and 28.2
with its form at that point (without the kept programs, the old way's
planes left out and the threads' own bands below). The two halves of a
run differ by more than that (20 to 30 a second), as the
other lanes' work came and went, so the pair says that the scene is at
the edge of 30 and not that a sixth was won. The game holds itself to
30 there: its thread spent 12 ms of each frame waiting for the refresh,
and 15.9 working, where the start had 18.3.

**What the round gave, both side by side on a full machine** (load about
90 to 110, the same priority, 760 seconds). The menus' screens take 18
to 58% less processor time a frame. The steady scene takes 270 ms in the
drawing threads in place of 280, and 22 on the device's as before: its
texture reads (110 ms) and band walk (67) did not change, setting its
draws up went from 20 to 12, the levels of detail from 27 to 25. A
second pair, one run after the other at a load of about 60, took 272 ms
in place of 297, at 10.5 and 10.9 frames a second: the work fell, and at
such a load the rate shows only what the other programs leave over.

**What changed in the stages** (graphics_pixel.c and graphics_raster.c,
the parts headed "round 257"; no pixel differs):

- *The dot-product stages side by side.* The texture modes that turn a
  texel into part of a vector (9, 11, 12 and 17) sent their whole draw
  pixel by pixel through the texture stages. They now go eight at a
  time, their levels of detail worked out after the texels they come
  from. The menus' warp of the whole screen went from 371 to 78 ns a
  pixel in the micro benchmark, and a reflection through two cube maps
  from 623 to 186.
- *32-bit textures in rows, eight texels at a time.* Eight texels next
  to each other are one load and one permute; no gather instruction,
  which took 10.6 ns against 5.9 for eight dependent reads here. Four
  such textures in one draw: 55 to 43 ns a pixel.
- *The screen drawn onto itself.* The game copies the whole screen onto
  itself through its pixel program once a frame. A draw that reads its
  own target went pixel by pixel in the old order; one that reads at
  each pixel that pixel's own texel alone (whole-pixel corners, the
  texture coordinate the window's place) needs no order, and its filter
  weighs with zeros, so one texel is read in place of four: 68 to 13 ns
  a pixel.
- *Triangles that cover no pixel of a band.* The list of a draw's
  corners now has, for a triangle whose box is at most 8 columns by 16
  rows, the bands it has a pixel in and not those its box touches.
- *Magnified triangles take level 0 once.* The level of detail took six
  divisions a stage for eight pixels, and for a magnified texture gave 0
  at each. A bound on the coordinates' changes over the triangle's box
  on a band, with room for every step's rounding, now shows it once for
  all of them (`port_pixel_plan_near`). `host/levels_test.c` holds
  random cases at the very edge of the bound: 237 million pixels in a
  million cases, none with a level; in 95 of 100 cases a tenth more
  finds one, so little is given away.
- *A program written once.* The combiners' machine code was written again
  for every draw, 8 ms a frame of map C's steady scene for its 697
  draws. The last 256 different programs are now kept with everything
  they were made from (every mapping, constant and texture kind, compared
  in full), and a draw with the same takes a copy. The code finds its
  numbers from one register, so a copy needs one word put right.
  Under `HALO2_PORT_PIXEL_WIDE=check` each copy is also written again and
  the two compared ("graphics: pixel programs kept").
- *A drawing thread keeps its first band.* It used to move on a band
  after every pass, and so left the rows whose pixels and depth words
  its processor still held: 303 and 292 ms a frame in the steady scene.

**Every frame the same.** The graphics test gives its 11 checksums by
default and under the checks (`HALO2_PORT_PIXEL_WIDE=check`, and
`HALO2_PORT_RASTER_BAND=check` beside it).
Random draws gave the start's bytes and counts in every way tried, 2.7
million bands of them drawn both ways. Two of the random tests had not
reached what they were for: the draws that read their own target had
corners 0.00001 of a pixel off and were all refused, and no program ever
came twice. A test of a new way needs a count of how often it is taken.
A run of the whole game under the first alone, into the steady scene, drew
20,185,088 bands both ways (8.1 billion pixels) with none different; one
under the second compared 4.4 billion bands' bits and 2.2 billion depth
and stencil tests, and 589,824 kept programs, with none different.

**One check at a time.** Under `HALO2_PORT_RASTER_BAND=check` every band
goes the old way, so `HALO2_PORT_PIXEL_WIDE=check` beside it draws none
both ways and compares the kept programs alone, and nothing says so. Two
of the round's checked runs had both switches on and had to be run
again. The count is the proof: a run that checked the pixels prints
"graphics: raster wide check: ... bands drawn both ways".

**A change that cost more than it gave, and how it was seen.** The first
form of the zero weights asked every span of every texture whether its
weights were zero. The screen's copy gained, and the micro benchmark's
meshes lost 7 to 13%, which the whole game showed as a dearer steady
scene. Only 32-bit textures in rows ask now. A shape that a change is
not for belongs in the benchmark as much as the one it is for.

**Side by side needs the same priority.** The trap told above bit again:
of three runs started together one kept the normal priority and got
twice the processor time of the others. A run started at the lower
priority (`nice -n 10`) cannot differ in that way, whatever name it goes
by.

**For lane 4: two calls.** `port_assemble_places` gives the three vertex
numbers of each triangle a draw keeps after the cull, 12 bytes each in
place of 348, and says no when a cut could touch the draw;
`host/places_test.c` compares it with the assembly on random draws.
`port_raster_queued_pixels` gives the pixels of the queue's finished
draws that the device's count does not have yet, without a wait.

## What it found (round 258 of lane 2)

**What the round gave, both side by side on a full machine** (load 52 to
82 on 32 processors, the same priority, 760 seconds, 502 of them in map
C's steady scene). The scene takes 0.232 processor-seconds a frame in
place of 0.287, 19% less: 212 ms in the drawing threads for 268, and 19
in the device's for 21. By kind of work, the texture reads went from 109
to 77 ms a frame, the band walk from 63 to 55, the queue from 27 to 20,
the levels of detail from 25 to 20. The menus' screens take 5 to 15%
less. The frames a second rose by 6% alone (8.24 to 8.72): on a full
machine a frame waits for threads that have no processor, a quarter of
the time they were ready, and less work does not end that wait.

Alone on a quiet machine the scene was not measured this round: the load
never fell under 40. Whether it holds 30 there is still open.

In the micro benchmark the four kinds of texture the scene uses together
went from 151 to 110 ns a pixel, two compressed ones from 98 to 73, and
no shape became dearer, the ones no change is for among them.

**What changed in the stages** (graphics_pixel.c and graphics_raster.c,
the parts headed "round 258"; no pixel differs):

- *A block's bytes compared once.* The tiles that keep compressed blocks
  decoded held 8 by 2 blocks, and each read of eight pixels compared the
  bytes of every block it met with the memory's, since the game may write
  over a texture between draws. A tile now holds 32 by 4 blocks and a bit
  for each that has been compared in this band of this draw, so a span
  whose blocks all have their bit asks one question. The bits go at the
  start of each band of each draw, and the bytes are compared again there.
- *A stage's eight reads of one level at once.* The read took any mix of
  levels: each pixel's level by its address, its four texels together,
  then all turned to a corner a vector. Most spans lie on one level. They
  now take its numbers once and read the texels straight to a corner a
  vector (`port_wide8_flat`), from compressed blocks, swizzled texels or
  rows, for a cube map too when all eight pixels look at one face. A span
  that crosses from one level to the next reads both and picks.
- *A byte's value in one step.* A byte times three of its places is a whole
  number a float holds, and one fused step from there gives the byte's
  share of 255, rounded as the division rounds it, 2^24 times too large;
  the scale comes off once a part, after the weighing. The program tries
  all 256 bytes when it starts and keeps the old way if one differs.
- *Bands of eight rows in place of four.* Every band a triangle or a draw
  reaches sets it up again: its planes, the draw's state, its tiles. Twice
  the height halves how often. This one line gave a third of the round's
  gain.
- *Smaller ones.* The next triangle's rows are fetched while the current
  one is drawn; a triangle no larger than 32 pixels has its edges worked
  out in 32 bits; the rows of the usual depth test have a loop of their
  own; a triangle's own levels are worked out only in the band that counts
  them; the floating-point environment is set only where its control word
  differs.

**Bands of 16 rows** take 6% less work again (199 ms a frame for 212), at
the same frames a second on a full machine. They are not in the files:
30 bands are fewer than the 32 threads a quiet machine puts to work, and
only a run alone can say what that costs. (Round 260 measured that:
they are in the files since.)

**What gave nothing, and is not in the files.** Comparing four blocks at a
time: the 32-byte loads crossed 16-byte stores made just before, and the
processor waits for such stores to reach its memory. Sharing the planes
of the levels of detail between stages. Neither moved the steady scene's
time.

**Every frame the same.** The graphics test gives its checksums by
default and under each of the two checks alone. The whole game into the
steady scene drew 11,599,872 bands both ways (7.9 billion pixels) with
none different, and a second run compared 4 billion bands' bits and 2
billion depth and stencil tests with none different. Random draws and
chains of passes gave the start's bytes and counts. `host/reads_test.c`
draws random textures, their bytes changed between draws, through both
reads, and compares every bit and every count. Its first form missed two
of seven faults put in on purpose, since its spans were too narrow to
reach past a tile; wider ones find all of them, and two more in the read
across two levels. A new test is worth nothing until it has caught a
fault made for it.

## What it found (round 259 of lane 2)

**What the round gave, both side by side on a full machine** (load 79 to
133 on 32 processors, the same priority, about 300 seconds of map C's
steady scene in each of two pairs of runs). The scene takes 0.207
processor-seconds a frame in place of 0.226, 8 to 9% less in both. The
texture reads went from 77 to 52 ms a frame; about 2 of the 25 went to
looking the kept levels up and comparing them, and some to the queue's
threads and the device's. The menus take 1 to 12% less.

**The rate does not show it, and nearly misled.** In the first two pairs
the new form ran at 1.5 to 1.8 times the old one's frames a second, as
its run was given that much more processor. In a third pair, the two
started in the other order, both ran at the same rate, with the same 9%
less work. Whether the order is the reason is not known. On a full machine
take a second pair, the other way round, before a rate is believed, and
go by the work a frame.

Alone on a quiet machine the scene was not measured this round either:
the load never fell under 40. Whether it holds 30 there, and whether
bands of 16 rows cost frames there, is still open. (Both answered in
round 260, below.)

**Levels kept worked out** (graphics_pixel.c, the part headed "round 259
(speed): levels kept worked out"). A flat stage's eight pixels read
compressed blocks through a tile each band has, which compared every
block with the memory once a draw and band and worked it out again where
the tile had lost it; a swizzled level's texels were read one by one, each
at its place in the swizzled order. A level that draws keep reading is now
worked out whole, once, as rows of 32-bit texels with the first column
again after the last, and every band of every later draw reads the rows.
With it go the bytes it was worked out from. Before a use at a new time
the bytes are compared with the memory, once for all bands, and worked
out again if they differ.

*What moves the time on.* The game writes a texture's memory after a wait:
a lock, a busy test, a block on a resource. A wait for some memory alone
marks the levels over that memory; every other move of the memory's epoch
(`port/graphics/graphics.h`) and every wait for all draws marks all of
them; and the software path's own draws, clears and copies put the levels
over the memory they write out of use, since that changes in the queue's
order, with no wait. It is the rule the Vulkan backend's kept textures
have gone by since round 357.

*What it holds.* At most 128 MB of levels, each worked out only when it has
been read at four times; one whose bytes keep changing is left alone, and
one not read for 256 times is given up when room is short.
`HALO2_PORT_PIXEL_KEPT=0` turns it off, and `=check` compares every level
with the memory at each draw's first use, whatever the time says, and
counts those found stale.

*A limit that was too small, and only the counts showed it.* An earlier
form held 96 MB and gave a level up after 2,048 times. The opening scene
filled it, and in the steady scene not one ask found a kept level: all
were refused for want of room. `HALO2_PORT_RASTER_QUEUE=notes` prints the
counts; look at them before a kept thing is timed.

`host/reads_test.c` holds the kept levels too: random textures whose bytes
change between draws, read through the kept levels and by the reads that
take any lanes, every kept level compared with the memory after each draw;
and each of the six kinds of notice once, in a fixed order. Six faults put
in on purpose are each found: a wait for some memory that marks no level, a
time that stops, a draw's memory not put out of use, the first column not
repeated, a palette not compared, and a wrong neighbour across a row's end.
The first form of the test missed several; it needed textures at places of
their own, writes to the texture read last, and the fixed order.

**The stipple pattern's holes are drawn as holes** (graphics_raster.c, the
part headed "round 259"). The game fades an object with a pattern of 32
rows of 32 bits, and the software path drew it whole, since nothing read
the pattern. A draw whose pattern has a hole now leaves those pixels out,
before the depth and stencil tests, in the loop that goes a pixel at a
time and in the one that goes eight or four at a time. The rule, how it is
known and what is not known about it are in `port/graphics/README.md`
("The stipple pattern: which bit goes with which pixel"). It is the one
change of the round that is meant to change a picture, and it does so only
where a pattern has a hole.

`host/stipple_test.c` draws random triangles with random patterns, at once
and through the queue, and compares every pixel, its depth and its stencil
with the same draw without the pattern: a hole must keep what was there,
any other pixel must be the draw's. With the stages as the round found
them 336 of 400 draws were wrong. Five faults put in on purpose were each
found: a group's columns that cross from one word's end to its start not
turned round, a queued draw that keeps no pattern, the bytes of a word in
the other order, the threads that share a draw not given its pattern, and
the loop of one pixel at a time alone counting from the other end. The
first shows only where the pixels go side by side and the last only where
they go one at a time, so the test runs in six modes.

**What was looked at and left.** A coarse depth test, a block of a triangle
at a time: the depth test turns away 17% of the pixels the triangles cover
(round 258's census), at under 5 ns each, so it could save about 1% of a
frame before its own upkeep. Setting draws up and the rows' loop: by
instruction neither has a single dear place left; the two largest are the
first loads of the depth and of the colours, about 4 ms a frame together.
The short look a drawing thread takes before it sleeps, 7 ms: it spares a
wake-up, which takes milliseconds on a busy host.

The processor's own gathering loads for the eight pixels' texels of a kept
level: the same bits, and 12 to 27% dearer a pixel here than sixteen loads
one after another.

**Every frame the same, but for the holes.** The graphics test passes by
default and under each of the two checks alone, and its test programs'
frame files are the ones the round's starting files make (but for the few
that hold whichever frame was newest). The whole game
into the steady scene drew 2,162,688 bands both ways (2.2 billion pixels)
with none different; a second run compared 1.3 billion bands' bits and 849
million depth and stencil tests with none different; and in a third, under
`HALO2_PORT_PIXEL_KEPT=check`, 18 million compares of a kept level with the
memory, 103 GB, found none stale.
Random draws and chains of passes gave the start's bytes and counts.

One run in 90 of the random draws ended at its time limit and gave no
answer. Repeated sixteen times beside the start's, each took the same 8.2
seconds of processor time, and 45 to 85 by the clock: at a load of 170 a
run at the lower priority waits ten times as long as it works. A time
limit on a full machine needs the processor time beside it, or a slow
run looks like a stall.

## What it found (round 260 of lane 2)

A round of mends first: a review of the three software drawing files (lane
1's round 274) had found eleven faults, and lane 6 a floor that was black
in the software path alone. Every one has a test of its own in
`port/graphics/faults_test.cpp`, which `port/graphics/test.py` runs, on the
backend too where the backend has the same rule. On the files as the round
found them 13 of its 15 parts fail.

**The eleven faults, and what the player saw.**

| Fault | Before | Now |
| --- | --- | --- |
| a filter value of 3 | read as the nearest texel: square blocks close up, in 30% of the draws counted | weighs four texels, as 2 does |
| alpha kill | not read: a shadow caster with holes threw a solid shadow | a texel whose alpha is 0 leaves the pixel out |
| the queue's lists of triangles | each of 256 places kept the longest list it had held: up to 700 MB | given back down to 128 MB after long draws, never over 256 MB |
| the draws' numbers | the picture stopped for good after 2^32 draws | they go round (tested across 2^31 and 2^32) |
| thin triangles | the depth and colour planes went through the corners as they were, the pixels were chosen by the corners at their 1/256 step: a depth up to a tenth of the range off | both by the corners at their step |
| the cut at the depth range | a triangle with a corner behind the eye was cut there wrongly | the cut at the eye comes first |
| blue to alpha | the two products' bits were swapped (in the backend's shaders too) | each its own |
| depth clip control 0 | held a depth outside the range at its end | leaves the pixel out |
| the final sum V1 + R0 | could be 2 in the products it is a factor of | cut at 1 there, unless the draw asks for it open |
| a draw that reads its own target | at other rows than it writes: the picture depended on which thread was first | reads the pixels from before the draw |
| depth bias | not read: a decal was partly hidden by the wall it lies on | brings the decal towards the eye |

**The black floor of the campaign's fourth level.** The floor was drawn
right, then multiplied by 0. The game darkens the ground under an object by
the object's shadow texture, whose border is white, so that outside the
shadow nothing darkens. One such draw covered the floor, and its texture
coordinates were no numbers: three of the vertex constants behind them were
infinite, as the light they come from has a distance of 0. That is the
missing starting values of the game's light frame, which
`port/graphics/README.md` found in round 347 for the pass that draws the
shadow itself ("The object shadow pass and its corners of no number"). The
software path weighed texels with weights that are no numbers and drew 0;
the backend's arithmetic happened to leave the floor as it was in that
draw, and gives 0 in a simpler one. With the starting values in a scratch
copy of the one source file every coordinate was a number and the floor
right in every frame, so the cure is in the game's source, and the report
asks for it.

Until then, and for any such number, both paths now follow one rule: a
texture coordinate that is not a finite number at a corner is a place far
off the texture for that whole triangle, so the address mode answers (the
border's colour, or the edge's texel), and its divisor is 1.

*How it was found.* A scratch copy of the drawing wrote down every draw
that covers one named pixel of one frame: the target's colour and depth
before and after, the state, the corners and the textures' shapes. The
floor's colour was there, then gone, and the draw that took it named its
own cause. It takes one run and says more than any switch: with every
switch of the software path off the floor was as black.

**Choices, where the hardware's own rule is not known here.**
- *The depth bias.* A step of it moves a triangle's depth towards the eye by
  one step of the depth word and by the change of its depth across one
  pixel. The game asks for 1 for what it lays on a surface already drawn
  and 8 in one other place. Why so much: the two surfaces are cut into
  other triangles, and their planes differ by about that. In the test's
  wall 14,327 of 258,000 pixels of a decal are hidden without it and none
  with it.
- *Depth clip control 0* leaves out what lies outside the range, and so
  does 1; only 0x10 holds it at the ends.
- *A coordinate that is no number*, above.

**The last reports never came in the whole game.** The counts each check
prints "at the end" were printed by functions that run when a program ends
by itself, and so were the sampler's last samples. A whole-game run ends
otherwise: the first thing its end does is to stop the process at once
(`port/link/start.cpp`). A function named at the exit runs before that one
only if it was named after the game's own start, so the checks name theirs
when they first count. The sampler cannot, as it begins before the program
does: it takes the call that stops the process, writes what it has and
passes it on. `test.py` ends a small program in the same way and looks for
the samples of its last work: 50 of 50, and none with the sampler as it
was.

**30 frames a second is held when the machine has room.** Two runs of
map C went side by side into the steady scene. From there they took turns:
12 seconds each, the other stopped as a whole, the first 2 seconds of a
turn not counted, in the order A B B A, and beside each turn the
processors all other programs kept busy. 58 turns in two pairs, each form
started first once (load 28 to 67 on 32 processors, low priority):

| Processors busy elsewhere | Bands of 8 rows | Bands of 16 rows |
| --- | --- | --- |
| 11 to 12 | 30.0, 30.0 | 30.0, 30.0, 30.0, 29.9 |
| 14 to 16 | 28.6 to 29.8 (29.2 on average) | 28.1 to 29.9 (29.1) |
| 16 to 18 | 20.7 to 29.3 (25.5) | 23.6 to 25.9 (24.4) |
| 18 to 20 | 21.4 to 24.6 (22.7) | 19.9 to 24.2 (22.1) |
| 20 to 24 | 13.2 to 20.2 (18.1) | 15.6 to 18.7 (16.9) |
| over 24 | 2.0 to 11.7 (6.7) | 1.9 to 13.9 (7.6) |

With 11 or 12 busy elsewhere every turn gave 30 while a dozen
processors had nothing to do: the level asks for no more. A run takes about
seven processors then. Runs one after another could not show this: their
rates followed the other programs, not the form.

**Bands of 16 rows are in the files.** They take 6.1 and 8.5% less work a
frame (223 to 210 ms and 221 to 203), out of the queue, the setting up and
the band walk, and the rate is the same: 0.3 frames a second less, with a
standard error of 0.6, once the processors busy elsewhere are allowed for.
There are 30 bands for 480 rows, so more than 30 threads would not all find
one; a machine with nothing else to do was not to be had for that.

**What the mends cost.** 1.6 and 4.3% of the steady scene's work in two
pairs, nearly all in the texture reads: a filter value of 3 weighs four
texels where it took one. The bands' height gives that back and more: the
round's start against its end, in turns, took 225 and 208 ms a frame (7.5%
less) at 20.6 frames a second both.

## What it found (round 261 of lane 2)

**The sky is drawn.** The sky's model lies far past the far plane, and the
game draws it with the depth clip's clamp set. `port_pixel_begin` now puts
the far plane out of reach when the depth test is on w and that clamp is
set, so such pixels are held at the end of the range and not left out (lane
4's line, with its check in `port/graphics/faults_test.cpp`: past the far
plane a pixel is drawn under the clamp and left out under the two other
values). It shows only with the game's own part of the cure, the sky flag
in the frame's record, which is lane 5's (its round 350). In a scratch
image with both, map C's opening has its planet and stars, the steady scene
has stars outside its window, and the fourth level has clouds over its
broken roof.

**The water: texture mode 6 and a texture of pairs of bytes.** The game
draws its water with a program that reads a texture of format 0x28 at stage
0 and uses texture mode 6 on stages 1 to 3; both paths read 0 for the two.
What they mean shows in what the game gives them (`graphics_pixel.c`, the
part "round 261: the water"):

- *The format* is two bytes a texel. The low one is the red and the blue,
  the high one the green and the alpha, and the stage's colour sign says,
  part by part, which are signed numbers: two's complement over 127, no
  less than -1. The water's texture has its red, green and blue signed; its
  bytes lie close around 0 on both sides, half of them just below 256, and
  read as unsigned they would be a mean of 0.4, not 0.
- *The mode* reads the stage's own texture at its own coordinates moved by
  what an earlier stage read. For the earlier texel's low byte a and high
  byte b the move is (m00 a + m10 b, m01 a + m11 b), with the four numbers
  the game sets on the stage. The game makes them a rotation by the view's
  heading times a strength (0.2, -0.1 and 0.2 on stages 1 to 3), which
  settles which number goes where: this way round the view's own forward
  direction becomes straight up in the texture, the other way it would turn
  by twice the heading.
- *Queued draws* keep the four numbers they were queued with.

The level of detail is the stage's own coordinates' (a choice: the
hardware's rule for a moved read is not known here). A stage of the mode
goes a pixel at a time, as three of the game's stages do that depend on
others; the draws are few. `host/water_test.c` holds the rule against one
worked out in double and written another way: 300 draws of random
textures, signs, modes and numbers, queued, with the numbers changed right
after each, in six forms of the stage. Seven deliberate faults (the two
numbers off the diagonal changed over, the two bytes changed over, the
signs left out, 128 for 127, the numbers not kept with the draw or not
given to the bands' threads, the wrong stage read) are each caught.

In the game the water's draws come in the first dozen frames of a late
campaign level by water, looking over the open sea, and change no pixel
there, rightly: each pixel lies behind the ground or past the far plane,
and the picture that gives the water its alpha is read past its edge, where
that is 0. The same triangles drawn once more in a scratch image, with that
picture moved under the view and no depth test, show a lake with a shore
line, the sky mirrored in it and ripples over that. The water as the game
shows it near a shore is still to be seen.

**A draw with no pixel stage goes through the stipple pattern** on this
path too, as the backend has it. The game makes no such draw (lane 4
counted 1,084,185 draws of the first level and 279,420 of the fourth, all
with a pixel stage), so nothing in it changes; `host/stipple_test.c` has
such draws now.

**Where the texture reads' time goes.** A count in the steady scene, by
eight pixels read at once: 59% of the reads are of block textures, 23% of
swizzled ones, 18% of rows; 77% come from a level kept in rows (round 259)
and nearly all the others from rows as they are, so only 5% still go a
texel at a time out of blocks or a swizzled order. 56% have all eight
pixels on one row, 76% within eight columns, 40% both. So the case where a
texel and its neighbours can be read from one place is there, and
`port_wide_kept_rows` takes it: four loads and four permutes for the eight
pixels' 32 texels, where each pixel took loads of its own. It serves 31% of
all reads.

It gives little: 1 to 3% of a pixel's time in four of six shapes of a small
loop over the stage, no more than that loop's own noise, and nothing that
shows in the game (the start's and the end's files in turns: 199.6 and 198.4
ms of work a frame, standard errors 2.1 and 1.0). The samples say why. No
instruction of these functions has more than 6% of their time; the loads
that wait for memory have about a tenth, and the rest is spread over the
weights, the lerps and the conversion of four parts, which every read needs
however its texels come. Two more ideas were measured and are not in the
files: stages with the same planes sharing their changes (9% of the stages'
levels in this scene; round 258 had found the same), and one texel for all
eight pixels (under 3%).

Draws that share a texture and a stage's settings share the setting up
since round 254 and 255; setting up is 7 ms a frame in all, the kept
levels' look-up about 1 of it.

**Levels of detail that cannot matter are not worked out**
(`port_level_free`): a stage that reads no level but its first, with one
filter near and far, gives the same texels at any level. Flat reads had
this since round 256; cube maps, 43% of the steady scene's levels and nine
divisions each, have it now. The counts of reads under the minifying
filter leave such stages out on every path.

**The band walk, by part** (48.7 ms a frame of the steady scene on the
round's starting files, from the samples' source lines):

| Part | ms a frame |
| --- | --- |
| rows and edges: where a row begins and ends, which pixels the edges keep | 14.3 |
| the inputs (colours and coordinates at each pixel) | 8.7 |
| a triangle's set-up in a band | 5.9 |
| the depth and stencil test | 5.2 |
| calls and returns between the parts | 4.6 |
| the writes: colour 2.7, depth and stencil 1.5 | 4.2 |
| the blend | 2.0 |
| pixels that wait for a whole group | 1.4 |
| the pixels' places | 1.1 |
| groups handed on, the alpha test | 1.2 |

No part is a third of it, and the depth test, the blend and the writes
together are 11 ms, 6% of a frame's work. What costs is the number of
pixels and rows gone through, not one step of them.

**Held to a few processors.** The drawing's threads are now counted by the
processors the process may run on, not by those the host has
(`port_raster_processors`): held to 4 of 32, a run used to start 32
threads for 4 processors.

What a run needs then, as processor time a frame, and the most that N
processors can give for it (N x 1000 over the work: all of them the run's
own, never waiting). Runs held to their processors took turns in the steady
scene, at loads of 61 to 124 on 32 processors, so the rates reached are far
below:

| Held to | Rows | Work a frame | At most | Reached, with the processors got |
| --- | --- | --- | --- | --- |
| 4 | every | 199 ms | 20 a second | 6.4 with 1.2 |
| 6 | every | 189 ms | 32 | 18.9 with 3.4 |
| 8 | every | 200 to 214 ms | 37 to 40 | 10.9 with 2.1 |
| 4 | every second | 142 ms | 28 | 20.1 with 2.7 |
| 8 | every second | 152 ms | 53 | 16.9 with 2.3 |

The menus take from 90 ms a frame (select level) to 280 ("choose profile"
and the keyboard, 380 draws and 43,000 triangles a frame: 28 a second at
most on 8 processors). So 8 processors with nothing else to do should hold
30 in the scene, which could not be tried here, but not in those two
menus; 6 are at the edge and 4 are not enough.

Those two screens draw the scene behind the panels and then nine passes
over the whole 640 by 480 screen, where the other menus have 4 or 5: a fog
blend by depth, the glow, the screen onto itself, a blend of a 1024 by 512
picture, a blend of a texture of 4 by 4, and four blur passes between two
screens that each read one texture four times a pixel. Not tried: the 4 by
4 texture's blend as one colour if its texels are alike, and the four reads
as one step. The plain reads of textures in rows are 33 of such a frame's
ms in all, so the blurs can give only part of that.

**Every second row** (a setting, `HALO2_PORT_RASTER_HALF=1`, off unless
asked). As no one step can give half a frame's time back, a host with few
processors can draw the scene with half as many rows: a draw with a depth
test on a target of 400 rows or more works out its even rows alone, and
each pixel's colour, depth and stencil go to the row below too. The target
keeps its size and its rows stay alike two by two, so the depth test, the
blend, the textures made of the target and the game itself need know
nothing of it. What is drawn without a depth test (the menus, the text and
the display over the scene) keeps every row and stays sharp.
`host/half_test.c` holds it against the whole draw: 324 of 480 random
draws, every even row's bytes the same, every odd row the one above it.

The two in turns on eight processors, 13 and 14 turns at loads of 70 to
89: 195.8 and 144.5 ms of work a frame, 26% less. The texture reads went
from 51.5 to 32.7 ms, the levels of detail from 18.5 to 10.8, the combiners
from 14.5 to 9.4 and the band walk from 48.0 to 32.6; the setting up of
draws, the queue and the game's own thread go by draws and stay. Each pixel
worked out counts as two in the visibility tests, whose counts the game
dims its lens flares by.

**The checks.** `port/graphics/test.py` passes with its 307 checks by default and
under each of the wide and band checks, every frame checksum as before;
`test.py` here passes with 116. The whole game, 450 seconds each: 1,684,189
bands drawn both ways, 0 different; 1,780,204,419 row tests and
1,004,050,843 pixels' depth and stencil tests, 0 different; 14,814,200
compares of kept textures, 0 stale. At the machine's load these runs got
as far as the opening film, not the steady scene.

## What it found (round 262 of lane 2)

**The two heavy menus.** "Choose profile" and the keyboard draw the scene
behind their panels and then nine passes over the whole screen. Four things
in the pixel stage make those cheaper, and none of them changes a pixel:

- *A pass whose stages step a texel a pixel* (`port_wide8_even_begin`,
  `port_wide8_even_shade`). The four blurs read one texture at four places
  a texel or two apart, and each place moves on by exactly one texel a
  pixel. The place is then the pixel's column and row and one number for the
  whole triangle, the weights are the same at every pixel, and eight pixels'
  texels are one load from a row. Texels that several stages weigh are
  loaded and turned to numbers once. The step has to be exact: the texture's
  sides are powers of two, the corner's place and coordinate lie on a grid
  of 1/256 and no further than 4096, and q is 1, so a float holds every sum
  on the way without rounding. A triangle that is not so, and the groups at
  a row's ends whose texels are held at the texture's edge or come round, go
  the longer way.
- *A texture of one colour* (`port_plan_alike_of`). The game binds a small
  texture of white, grey or black where a program asks for one texture more
  than the material has, in the menus over the whole screen and on many
  meshes. A kept level now knows whether its texels are all alike; if every
  level of a stage is, and the same, the stage is a number in the program's
  machine code: no coordinate is weighed for it, no level of detail worked
  out and nothing read. Each triangle's coordinates must be numbers of a
  sane size (`port_raster_alike_holds`), as a place that is no number reads
  no colour.
- *Coordinates past 2^23 texels*. The fog drawn over the figures reads the
  last row of a texture of 16 by 16 at a coordinate of ten million texels.
  Such a pixel left its group of eight and was read by itself, 80,000 pixels
  a frame. At that distance a coordinate is a whole number and its weight 0,
  and the group's own steps give the same texel, so it stays.
- *The warp* (a dot-product read of a small texture) reads its one level as
  the plain stages do, and the coordinates' changes from pixel to pixel are
  no longer worked out where no such read depends on a level.

In a small loop over the stage, nanoseconds a pixel, every checksum the
same:

| Draw | Before | After |
| --- | --- | --- |
| a blur, four reads of one texture (three spacings) | 48.9, 40.7, 35.1 | 22.8, 15.5, 14.6 |
| a picture, a texel a pixel | 16.0 | 9.1 |
| the same, blended | 17.0 | 10.4 |
| a white texture of 4 by 4, blended | 17.9 | 8.8 |
| a mesh with one white texture among its stages | 57.6 | 51.6 |
| the warp | 59.6 | 40.6 |

In the game (the start's image and the end's side by side on one screen, their
work compared ten seconds by ten seconds, as the scene behind the panels
moves all the time and a turn would meet another part of it):

| Screen, work a frame | Before | After | Less by | With every second row and column |
| --- | --- | --- | --- | --- |
| "choose profile" (18 tens of seconds, load 78 to 96) | 436.5 ms | 356.7 | 18.3% (standard error 1.0) | 272.4, 37.6% less than before |
| the keyboard (17, load 92 to 105) | 381.7 | 303.8 | 20.2% (1.4) | 238.9, 37.5% |

The lighter menus have some of the same passes and gain too: options, select
level and difficulty 22 to 36% in two passes through them each.

What is left in these menus has no single large part: the meshes of the
scene behind the panels are 43,000 triangles of about 24 pixels each, and
what costs there is the triangle, not the pixel. `HALO2_PORT_PIXEL_EVEN=0`
and `HALO2_PORT_PIXEL_ALIKE=0` turn the first two off, for a comparison.

The steady scene of map C is where it was: it has few such passes. The two
images in turns, 19 turns each at loads of 39 to 79: 306.1 (standard error
8.0) and 301.6 ms (5.8) of work a frame, 0.8% less by pairs of neighbours
with a standard error of 2.2. By the samples of ten whole turns each the
texture reads went from 73.6 (2.0) to 67.4 ms (1.6), for the meshes with a
texture of one colour, and nothing else moved. (The work is half as large
again as in round 261's turns, for the start's image too: the runs were not
held to processors of their own this time, and share each core with other
programs.)

**Every second column as well** (`HALO2_PORT_RASTER_HALF=2`, off unless
asked). Round 261's setting has a second value: a draw it reaches works out
the even columns of its even rows alone, and each pixel goes to four places,
two columns of two rows. The row walk (`rows_of`) takes the columns from one
of its eight lanes to the next as a number, 1 or 2, so a group of eight
covers 16 columns and every step across is twice as large; nothing else in
it changes. What has no depth test (the menus' panels, the text, the display
over the scene) stays whole, as with the first value. The even columns of
the even rows hold what the whole draw gives them, to the bit.

It was to be kept only if it gave another 15% in the steady scene. It gives
20%: the two values in turns, 14 turns each at loads of 58 to 102, every one
at 697 draws a frame, 224.4 (standard error 3.7) and 180.5 ms (5.5) of work
a frame. By kind of work, from the samples of eight whole turns each:

| Kind of work, ms a frame | Every second row | And column |
| --- | --- | --- |
| texture reads | 43.7 | 27.9 |
| levels of detail | 14.8 | 9.7 |
| combiners and the span | 13.6 | 9.5 |
| the band walk | 52.8 | 42.3 |
| the queue, setting draws up, other | 55.9 | 51.1 |
| the main thread | 27.0 | 25.1 |
| all | 207.8 | 165.6 |

The band walk gains less than the rest, as a triangle's set-up and a row's
ends do not go by columns. "Choose profile" went from 345 to 256 ms in the
same pair of runs, for the scene behind its panels. The scene then shows
steps of two pixels both ways, as a picture of 320 by 240 made larger would,
under a sharp display.

**A run of three days.** The wait for a free place in the draws' queue
compares running numbers by their difference since round 260, so it holds
where the numbers come round, after about 2.9 days in a level. Lane 8's own
test of it, run on these files, holds in 6 of 6 runs, and with the old wait
put back it breaks in 6 of 6. The suite in `port/graphics` starts its
queue just below that edge too.

**Two places the compiler's checks found** (lane 7): a queued draw's number
that was read twice while another thread may set the draw up again is read
once, and a coordinate that is no number gets its whole number written out
(`port_texel_whole`) in place of a conversion the language leaves open. The
processor gave that number already, so no picture changes.

**The water** goes by round 261's rule unchanged. Lane 4's shader, written
from it, agrees on the four maps it compared.

**The new test.** `host/even_test.c` draws random passes and meshes twice on
the same memory, first with each pixel's reads its own and then as set: 3000
draws in each of eight forms (four columns at a time, one thread, no queue,
no level kept, both turned off among them), every pixel the same. Thirteen
deliberate mistakes in the stages' code, from a texel too far at a row's end
to a weight kept by the nearest-texel filter, are each caught, though one of
them, a coordinate left over in a stage of one colour, by one draw in ten
thousand. `host/half_test.c` has round 262's second value in four more
forms, and catches eleven.

**The checks.** `port/graphics/test.py` passes by default and under each of
the wide and band checks, its 11 frame checksums as before; `test.py` here
passes with 118. The whole game, 620 seconds each: 1,704,505 bands drawn both
ways, 0 different; 1,802,832,318 row tests and 1,007,925,601 pixels' depth
and stencil tests, 0 different; 17,240,396 compares of kept textures, 0
stale.

## What it found (round 263 of lane 2)

**Triangles, not pixels.** What a frame's triangles come to was counted
first, in "choose profile", on the keyboard and in map C's steady scene
(a frame, after the cull of those turned away, inside the window):

| | choose profile | the keyboard | the steady scene |
| --- | --- | --- | --- |
| triangles | 24,288 | 22,875 | 16,877 |
| no area: two corners at one place, or in a line | 1,631 | 879 | **7,757** |
| between the pixels' centres | 1,886 | 1,913 | 1,336 |
| rows and columns set to half: no even row | 910 | 707 | 586 |
| ... an even row, and no even column in it | 1,287 | 968 | 522 |
| triangles set up in a band | 44,687 | 46,617 | 18,869 |
| ... that have pixels there, all of them hidden | **18,043** | **17,513** | **8,573** |

So the most a rule can win is not in the triangles between the pixels, but
in those stitched into the strips (the steady scene) and in the set-up of
triangles that turn out hidden (everywhere). Four rules came of it:

- *A triangle with two corners at one place is not put together*
  (`port_cull_no_area`, at the assembly, beside the early cull and under its
  conditions). It has no area whatever the rounding. The game's strips use
  them to go from one piece to the next. With those outside the window, which
  went no further than the device's own test before, the rule leaves out
  5,298 of 44,382 triangles a frame in "choose profile", 9,652 of 41,819 on
  the keyboard and 10,773 of 24,249 in the steady scene (the rule on and off
  in turns in one game). (`HALO2_PORT_RASTER_CULL=0` puts
  them together again, with the culled ones.)
- *A triangle is set up at its first pixel past the depth and stencil
  tests* (`port_raster_set_up`). The band walk now works out the depth's
  plane alone, walks the rows, and makes the planes and the levels' numbers
  when a pixel is there to need them. Weighed through 1/w, which nearly
  every mesh is, most of the planes had one reader left, the notes' count of
  triangles past level 0. (`HALO2_PORT_RASTER_LATE=0`: set up before the
  rows, for a comparison.)
- *Two counts of the notes are made only when somebody can read them*
  (`HALO2_PORT_RASTER_COUNTS`: unset, with a frame file; 1, always; 0,
  never): the triangles past level 0 and those with a level at each pixel. A
  player's run has no frame file.
- *A small triangle's bands are those with a pixel that is worked out*
  (`port_raster_list_bands`): round 257's bits, which know each row's
  pixels, now know the setting as well: with every second row, the even rows
  alone, with every second column, a pixel in an even column of them. The
  triangle's box also loses the rows above and below its pixels.

Each alone, in the small loop over the stage (nanoseconds a pixel, the
middle of nine runs in turn, one thread, every checksum the same):

| Mesh of triangles of 24 pixels | Before | Late set-up and counts | And the two rules at the list |
| --- | --- | --- | --- |
| all drawn | 147.5 | 138.0 | 139.0 |
| the same, stitched: as many again with no area | 173.1 | 171.2 | 164.1 |
| all drawn, every second row and column | - | 80.3 | 77.7 |
| all drawn, every second row | - | 96.3 | 94.9 |

**The figures' meshes** (four textures, two of them cube maps) spent most
on their levels of detail, an eighth of a pixel's time in the loop: a cube
map's takes fifteen divisions a group of eight pixels, a flat texture's
seven. In the game 94 of 100 groups got level 0 from the two cube maps. A
direction's place on a cube map's face is one part over the largest, so its
change from pixel to pixel has a bound over a triangle's box, like round
257's for flat textures: `port_cube_near` finds it once a triangle and band,
and where it is under a texel no pixel works a level out. And a flat stage
with the coordinates and the size of an earlier one takes that one's levels.
In "choose profile" the cube maps' levels worked out went from 106,093
groups a frame to 19,707, and 19,102 of the 82,321 flat ones are copies now.
In the loop, nanoseconds a pixel, with all of this round's changes:

| Mesh | Before | After |
| --- | --- | --- |
| the figures' (24 pixels a triangle) | 147.5 | 123.2 |
| the same, larger triangles (480 pixels) | 78.9 | 68.1 |
| the share of the levels of detail in it | 12% | 3% |

Nothing stands out in these meshes any more: the row walk, the two texture
reads, the way out and the combiners take 9 to 14 ns a pixel each.

**In the game,** the start's image and the end's side by side over the same
seconds (`turns.py --beside`), once with each form first, every pixel drawn:

| Screen, work a frame | Before | After | Less by, in the two pairs (standard error) |
| --- | --- | --- | --- |
| **the steady scene** (76 and 56 turns) | 212.4 ms, 218.1 | 205.0, 203.2 | **3.4% (0.4) and 6.7% (0.5)** |
| "choose profile" (6 and 6) | 298.2, 316.5 | 284.3, 289.0 | 4.6% (0.8) and 8.7% (0.8) |
| the keyboard (6 and 6) | 282.9, 294.2 | 280.6, 263.2 | 0.6% (1.2) and 10.3% (2.3) |
| main menu (7 and 7) | 205.5, 208.9 | 197.7, 192.7 | 3.0% (1.5) and 7.5% (1.2) |

The two pairs differ by more than their errors, for the reason below, so
read 5% for the scene and 4% for "choose profile" (a third pair of it had
the end 1.1% higher, 0.7). The other menus (title, options, select level,
difficulty) show nothing sure. By function, "choose profile": the levels of
detail and the set-ups went from 14.9 to 9.7 ms a frame. In turns inside one
run, the late set-up and the counts alone are 1.4% of the steady scene (0.7).

The gain is smaller than the loop's, as most pixels of a frame are not on
such meshes: the passes over the whole screen and the large triangles never
had these costs.

**Time, not instructions.** The host does not let a program read its
processor's counters (the call answers "permission denied" for hardware and
software events alike, and the counters cannot be read from the program
either), so every table here shows processor *time*. Time for the same work
moves with the load, as the processors share caches and memory with other
programs: the steady scene of the same files took 200 ms of work a frame in
one round and 306 in the next. So only forms measured together are compared,
and the difference has its standard error beside it.

`turns.py` does that. It starts a kept image without a frame file, as a
player's run has none, writes the drawing's settings into the running
program's memory, and sums the scheduler's count of every thread's time
from one frame's end to another's. In turns: the forms follow each other
every few seconds in one run (or two images take turns, the other standing
still), each round in the opposite order, and each is compared with the
first form's turn of its own round. That suits the steady scene, whose
frames are all alike. With `--beside`: a run a form, all at once, compared
over the same seconds, for the menus, where the scene behind the panels
moves all the time. A pair of runs has a bias of its own of a few percent
that its standard error does not show: functions that no change touched
differed by up to 7% between two runs side by side. (This host has three
memories, each near a third of its processors, and a run's numbers lie near
where it first ran; that is the likely reason.) So a pair is made twice,
with each form first.

**A player with four processors** (`HALO2_PORT_RASTER_HALF`, off unless
asked). Three runs side by side, one for each value, each held to four
processors of its own; the work a frame, and the frames a second that leaves
room for when all four are free:

| Screen | Every pixel | `1`, every second row | `2`, every second column too |
| --- | --- | --- | --- |
| title | 146.5 ms, 27 | 120.7, 33 | 105.1, 38 |
| "choose profile" | 234.1, 17 | 186.8, 21 | 167.1, 24 |
| the keyboard | 205.1, 20 | 170.2, 24 | 154.7, 26 |
| main menu | 146.8, 27 | 124.5, 32 | 106.3, 38 |
| options | 180.6, 22 | 148.6, 27 | 133.9, 30 |
| select level | 70.6, 57 | 65.2, 61 | 63.3, 63 |
| difficulty | 79.4, 50 | 73.8, 54 | 72.4, 55 |
| **the steady scene** | 171.1, 23 | 121.4, **33** | 102.8, **39** |

Measured, in the steady scene, the three values in turns on the same four
processors, 14 turns each: **15.6, 21.8 and 25.2** frames a second. Other
programs had a third of those processors (the run got 2.6 of the 4, at loads
of 50 to 83), so a PC of its own does better, up to the numbers above. This
host runs at 3.0 GHz and shares its memory with those programs.

So, which value on which PC:

- eight processors or more: leave it unset. The scene's work, about 170 to
  205 ms a frame, fits by the sum (eight free ones were not to be had here
  to measure it), and every pixel is its own;
- four to six: `1`. The scene comes to about 30 frames a second, and the
  display, the text and the menus' panels stay sharp;
- four slow ones, or four with other programs at work: `2`. It is the only
  value with room to spare over 30 in the scene, and it shows steps of two
  pixels both ways.

No value brings "choose profile" and the keyboard to 30 on four processors:
much of their work is passes without a depth test, which the setting leaves
whole. And no count of processors goes far past 40 in the scene, as the main
thread alone takes 25 to 29 ms of each frame.

**The tests.** `host/levels_test.c` takes a cube map's stage too: 40,000
random directions, each scaled to the edge of what the bound still allows,
9.1 million pixels there, none with a level. Of seven deliberate mistakes in
the bound five are caught; one turned out to be right (one over w divides
both sides of the quotient), and the bound is the tighter for it; the last,
the change at a box's top row alone, is too small on such boxes to show.
`host/half_test.c` catches five of five mistakes in the bands' rows and
columns. `turns.py`'s own parts have eleven checks.

**The checks.** `port/graphics/test.py` passes by default and under each of
the wide, band and cull checks, its 11 frame checksums as before; `test.py`
here passes with 130. The whole game, 620 seconds each: 1,978,196 bands
drawn both ways, 0 different; 807,369,948 row tests and 1,371,555,694
pixels' depth and stencil tests, 0 different; 78,764,978 triangles the
assembly leaves out, 0 of them wrong; 30,132,580 compares of kept textures,
0 stale.

## What it found (round 264 of lane 2)

**A frame of the keyboard screen by what it draws.** A frame's draws were
recorded in the running game and drawn again on their own memory, all of
them and then all but one kind, in turn, nine rounds each; what a frame
costs less without a kind is that kind's share (processor time, with this
round's changes in, the middle of the rounds):

| What is drawn | A frame of 814 draws, 122 ms | A frame of 1,103 draws, 222 ms |
| --- | --- | --- |
| the blur over the screen (four reads of one texture, 4 or 5 passes) | **23%** | 8% |
| the warp over the screen (a read moved by another) | 13% | 12% |
| text, a letter a draw | 6% | 8% |
| the panels' picture | 7% | 8% |
| passes of four reads into 160 by 120 | 5% | 8% |
| that small picture added over the screen (the glow) | 4% | 9% |
| marks of 35 by 30 | 7% | 1% |
| the scene behind, draws equal to its depth | 14% | 20% |
| the scene behind, added light and glass | 14% | 15% |
| the scene behind, solid | 3% | 32% |

(They need not add up to the whole: without the solid draws, for one, the
others have other pixels hidden. Shares under 5% are within the noise.
The shares go by the scene behind: in four other frames, drawn before the
shorter ways for whole passes below, the letters took 3 to 14%, the marks 0
to 9% and the blur 13 to 34%.)

**A letter cost fifty times its pixels.** 512 of the 1,084 draws of such a
frame are letters: two triangles, about 125 pixels, the state of the letter
before. On one thread with no queue such a draw takes 14 microseconds of
processor time; through the queue and its threads it took 40 to 70, for its
place in the queue, its plan, its list of corners and a look by every band.
So the queue now holds a small draw back (`port_raster_held`), and the next
one, when it is small too and the same in all but its triangles, puts them
behind those of the one held (`port_raster_join`). Of the draws counted in
15 frames of the menus and the first level 5,390 of 6,514 could join the
one before them. One draw of both lists gives each pixel what the two gave
it, as a band takes a draw's triangles in their order. Everything that waits
for the queue, or for memory the held draw touches, puts it into the queue
first. Frames with little but text take a sixth of the time they took, whole
frames of the keyboard screen 13 to 33% less. Larger draws were tried too
(128 and 512 triangles): nothing more came of it.
(`HALO2_PORT_RASTER_JOIN=0`: every draw by itself.)

**Passes over the whole screen.** Two shorter ways, both for a draw without
a depth test, both with the bytes of the longer one:

- *A triangle of one colour* (`port_raster_still_of`): the panels and the
  fades use a texture of one colour and the same colour at each corner. The
  colour is worked out once, and only the blend is left, a row's run of
  groups at a time. A blended pass over the whole screen, one thread: 8.3 ms
  before, **1.0 ms** now. (`HALO2_PORT_RASTER_STILL=0`: at each pixel.)
- *A pass that steps a texel a pixel* (round 262's reads by rows) goes a run
  of groups at a time as well, in place of a look at the edges and three
  vectors set out and read back at each eight pixels, and reads its four
  parts with nothing asked at each. A pass of the blur, one thread: 4.8 to
  about 3.9 ms with taps a whole texel away, 7.3 to about 5.7 ms with taps
  half a texel away. The run of groups by itself gained nothing; the plain
  reads did it.

What is left of the blur is its arithmetic: 42% of it is the program's
eight steps, 32% the reads.

**Hidden blocks.** 31% of the triangles a band visits on the menus' screens
lie wholly behind what is drawn already. The band walk now looks at the
depth in blocks of eight by eight first (`port_raster_coarse_box`): the
farthest word of each block, read from the depth when a draw's band first
asks and kept until that walk ends, against the nearest point the triangle's
plane has over the block. A triangle loses the hidden rows and columns of
blocks at its box's sides, or goes altogether. As nothing is kept from one
walk to the next, no clear, copy or other draw can make it wrong; within a
walk only the walk's own triangles write there, and a test that lets nearer
pixels through never moves a word away. It serves the less, equal and less
or equal tests on w; other tests, and a stencil that changes a word where a
test fails, go the longer way.

The gain is far smaller than the count of visits promised. The hidden
visits are of small triangles: 31% of the visits hold 8% of the visits'
time and 4 to 6% of the walk's. In turns on the keyboard screen it was 2.5%
(2.1), and single frames lay between 7% less and 6% more. A draw that finds
fewer than one hidden triangle in 16 stops asking after 64.
(`HALO2_PORT_RASTER_COARSE`: `0`, never; unset, wherever nobody reads the
counts of hidden pixels; `1`, always; `check`, always, and every pixel left
out goes through the test itself.)

**Two faults of the pixel stage mended.** Both change pixels:

- *A stage that asks for several reads got one.* The game's stage records
  name the filter 3 for both sizes, with a limit of 4, in 1,591 of 12,831
  records over 30 maps (a filter value of 4 is in none), nearly all on the
  third stage, the detail of a surface. Such a texel is read up to four
  times along the direction it is minified most in: as many reads as that
  step is longer than the other, rounded up and at most the limit; none
  where the longer step is within a texel; the level of detail is the
  shorter step's, or the longer one's over the limit where that is more; the
  mean of the reads. Before, one read at the longer step's level blurred
  every surface seen at a slant. In frames of the first level 53 to 15,793
  of 307,200 pixels change, nearly all by 1 to 3 of 255; the most in one
  frame was 106, on 32 pixels past 8. (`HALO2_PORT_PIXEL_SPREAD=0`: one
  read.)
- *The alpha state of a stage was read for flat textures and cube maps
  alone.* 204 of the records leave a pixel out where a texel's alpha is 0;
  six of them, one each in six maps, are of the water's moved read (texture
  mode 6), and were ignored. It is now read for every mode that reads a
  texel. None of the six is drawn in the first level.

No frame checksum of `port/graphics/test.py` changes by either: its frames
use neither. The several reads cost nothing that shows: 0.96 to 1.03 of a
frame's time, frame by frame.

**Every screen, side by side.** The files as the round began and as they
are now, in runs over the same seconds, twice, the forms in the other order
the second time; work is milliseconds of processor time a frame, over all
threads:

| Screen | Start | Now | Less, first and second time (standard error) |
| --- | --- | --- | --- |
| title | 200.0, 201.5 | 168.4, 174.7 | 15% (2.0), 13% (3.2) |
| "choose profile" | 308.5, 301.0 | 247.7, 256.1 | **20%** (1.0), **15%** (1.0) |
| the keyboard | 322.9, 298.1 | 256.9, 244.1 | **20%** (1.0), **18%** (2.0) |
| main menu | 224.9, 197.8 | 180.1, 172.1 | 18% (2.8), 12% (2.6) |
| options | 232.5, 232.2 | 202.3, 195.6 | 12% (2.6), 16% (2.0) |
| select level | 85.8, 87.2 | 77.0, 78.6 | 10% (1.2), 10% (1.5) |
| difficulty | 109.2, 103.8 | 83.1, 82.7 | 24% (1.5), 20% (0.3) |
| **the steady scene** | 223.5, 218.9 | 197.2, 194.6 | **12%** (0.4), **11%** (0.4) |

Frames a second the first time: 8.7 to 15.1 on the keyboard, 8.5 to 15.0 at
"choose profile". That is more than the work alone explains, as the newer
runs also got more of a busy host (3.7 to 3.8 processors against 2.6 to 2.7,
at loads of 82 to 87), so the work is what to compare. The steady scene
draws 721 a frame since main's newer game code came in, 697 before, so its
numbers do not compare with the earlier rounds'.

**The tests.** Four new host tests. `host/spread_test.c`: the several reads
and the alpha state against the rule worked out in double, 1.29 million
pixels, 784,000 of them of several reads. `host/hidden_test.c`: 300 scenes
of 12 draws with every depth function, stencils and depths set by hand
between two draws; it found the one real fault of the first form (a pixel
past the largest depth is held there and is equal to the sky's).
`host/joined_test.c`: 24,000 small draws, 14,977 of them joined, with one
thing changed or something come between now and then; seven faults put in on
purpose are all caught. `host/still_test.c`: 2,400 draws under every blend,
mask, alpha test and rounding. The first forms of the last two tests missed
the ways they were for (a texture without its size, coordinates in the wrong
order): each now counts the pixels that went the way it tests.

**The checks.** `port/graphics/test.py` passes by default and under each of
the wide, band, cull, coarse, setup and plan checks, and with the joining
off, its 11 frame checksums as before; `test.py` here passes with 140. The
whole game, 430 seconds each: 914,396 bands drawn both ways, 0 different;
124,548 pixel programs written again, 0 different; 3,490,607 compares of
kept levels, 0 stale; 10,580,963 triangles made smaller or left out by their
hidden blocks, 321,828,294 pixels of theirs asked for, 0 not hidden;
99,943,441 triangles the assembly leaves out, 0 of them wrong. The wide and
the coarse check go in separate runs: the first compares the counts of
hidden pixels, which the hidden blocks change, so they are off under it.

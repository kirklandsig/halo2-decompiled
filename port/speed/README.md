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
| `host/sampler.c` | the sampler, built by run.py as a 32-bit shared object and given to the run through `LD_PRELOAD` (one folder down, so `port/link.py`, which links every C file one level under `port/`, never takes it) |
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
the user's data is never kept.

## The table

- **Frames a second at each screen**: the run between two gamepad
  presses is a window, named by the press's comment in the script (the
  screen the press is meant for); the window after the last press runs to
  the end. Frames and draw calls come from link.py's `progress.tsv`. The
  main thread's busy share is its samples' processor time over the
  window; the host Vulkan device's threads' share comes from their own
  processor time (the threads file).
- **Processor time by thread, by stage, by function**: a stage is the
  source file a function comes from (the software pixel stage
  `graphics_pixel.c`, the raster stage `graphics_raster.c`, the vertex
  stage `graphics_program.c`, the Vulkan backend `graphics_vulkan.c`, the
  game's `src/`, and so on), or the shared library the code is in (the
  host Vulkan device, its shader compiler, the C and maths libraries),
  anonymous code (the host device's compiled shaders) or the kernel's
  system call entry (a thread in a system call).
- **Threads' processor time**: the host's own count for each thread.
- **The pixel plan's check**: in a run with
  `HALO2_PORT_PIXEL_PLAN=check` (`--env`), the last counts the software
  pixel stage printed (pixels shaded both by the draw's compiled pixel
  program and by the interpreter, how many differed, the bytes written
  compared) and the number of differences it reported.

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
2 s. Three things the first runs taught:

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

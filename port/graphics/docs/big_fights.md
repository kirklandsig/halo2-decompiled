# When a fight takes 60 ms to draw

On a phone with two Cortex-A75 cores, six A55s and a Mali-G52 MC2, most
pictures take 33 ms. With simpler models and [a second thread](device.md#a-second-thread-for-the-drawing),
a fight took 57 to 63 ms at 670 to 720 draws and about 68,500 triangles.
The game worked for 8 to 14 ms and waited for the drawing thread. The wait
for the card was under 1 ms. That wait says little about the time the
processor spent *inside* the driver recording commands.

## What to count

Take 700 draws and 68,500 triangles. The [smaller example](slow_frames.md#finishing-corners)
has 33,000 vertices for 35,000 triangles. At that rate we need about 64,600
distinct vertices, counting a vertex again in each draw that uses it.
The five corner sizes there account for 1, 86, 11, 1 and 1 percent of
**draws**. Give each size the same mean triangles per draw for this estimate.

Here is one way through the loops, counted in millions of ARM64 instructions
(Clang 18, Linux ARM64, `-O2 -fPIC -ffp-contract=off`). Use indexed lists,
all inside, all facing the camera, depth on w without bias, one active
texture for the assembly and command counts. Read a float4 position,
packed color and float2 texture coordinates from one stream. Use the game's 21-step
built-in vertex program as an example. It runs in two parts here.
The rounded figures below total **29.56 million instructions**. The phone can do more work even
for the same number of visible triangles. For example, if only two
vertices in five need finishing, as [the cost estimate](../graphics_program_code.c)
assumes, 64,600 finished vertices can mean 161,500 positions to compute.

| Work on the drawing thread | Million | Where to count |
| --- | ---: | --- |
| Take 700 indexed calls from the queue | 0.02 | `port_second_main` and the draw wrappers |
| Name 205,500 indices | 1.81 | `port_stream_name` gives a repeated index its earlier result |
| Gather the two sets of vertices and fill their input rows | 5.20 | `port_stream_rows_run`, `port_stream_finish`, `port_stream_rows_fill` |
| Run the generated program | 2.93 | 80 instructions per four positions, 84 for the rest, 33 per block per part |
| Store the results | 2.91 | `port_rows_store` writes 120 bytes per vertex with back colors off |
| Round positions, assemble, select vertices to finish and check texture coordinates | 5.65 | `port_assemble_named`, `port_vertices_finish`, `port_named_finish` |
| Write three [finished corners](shaders.md#the-lighter-way) per triangle (`own`) | 10.16 | `port_vk_light_batch`, about 148 instructions per triangle |
| Record 700 separate draws with ready descriptor sets | 0.88 | `port_vulkan_pixel_draw_places`, `port_vk_draw_record` and `port_vk_draw_some`, excluding the corner loop and callees |

The game thread copies 411,000 bytes of indices into the queue.
With five unchanged headers or tables to compare per draw, reserving
space, checking and publishing take about 0.27 million instructions
plus the library copies and comparisons. Vertex and texture data stay
in place. State calls add entries of their own. The table leaves out setup
outside these paths, library routines, texture and pipeline lookups and
the driver's code. For 700 unmerged commands expect 700 descriptor updates,
700 set binds and 700 draws before state changes, passes and submissions.
[Joining draws](../vulkan/like_draws.h) reduces all three counts.

**Look at bytes as well as instructions.** With no fog the mean corner has 2.15
vectors of 16 bytes. Writing three costs 103.2 bytes per triangle,
7.07 MB a picture. Reading them in the vertex shader brings that to
14.14 MB. On the processor alone the regular loop reads three vertex
positions and their inputs, three separate w values and three vertex
numbers. With the writes that comes to 230.4 bytes per triangle.
The vertex stores earlier in the draw write another 7.75 MB.
These are payload sizes. Caches can serve repeated reads.
[Cutting a third of the instructions](slow_frames.md#finishing-corners)
without cutting the bytes barely changed the time for corners on a PC.
That points to a memory limit in this loop.
The vertex program does arithmetic on four vertices at once. Its cost
depends on the program and how many vertices survive assembly.

## Where the milliseconds go

Across the mission the phone spent 7 ms on vertices and 15 on drawing.
At the same proportions, 45 to 50 ms of work would divide into **14 to
16 ms on vertices and 31 to 34 ms on drawing**. Game and drawing time
[overlap](slow_frames.md). Adding them can count the same millisecond twice.

To check a particular fight, set [`HALO2_PORT_GRAPHICS_TIMES`](measuring.md#pictures-and-measurements-of-a-run)
to a file name. Select rows by both draws and triangles. In the named path the triangle
count is after culling and before the guard cut. More triangles can enter
assembly and fewer can reach the corner buffer. Look at `vertex` for both
runs of the program, `draw` for assembly and `record` for corners and
commands. Compare `wait`, `texture`, `compared` and `pipeline` separately.
The `cpu` column measures the game's thread alone.

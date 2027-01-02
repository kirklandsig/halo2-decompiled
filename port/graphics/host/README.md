<!-- port/graphics/host: the graphics device's tests that call the port's own functions, and the
     stand-in for the Vulkan loader: what each file is, the rules the stand-in holds, its settings. -->

# The graphics tests on the host's side

The tests in `port/graphics` are written as the game calls the device: C++ in the game's own calling
conventions. Most tests here are plain C for the host. They call the port's own functions, or stand
between the port and the host's Vulkan loader. From the repository's root run
`python3 port/graphics/test.py`. See [the graphics tests](../README.md#the-tests) for the tools,
the report and which tests can be skipped when there is no Vulkan device.

The [standalone tests](../alone_tests.py) need no driver. Each includes the file it checks.
This folder supplies [vulkan_test.c](vulkan_test.c), [threads_test.c](threads_test.c), [kept_test.c](kept_test.c),
[storage_test.c](storage_test.c), [pixel_checks_test.c](pixel_checks_test.c), [texture_cache_test.c](texture_cache_test.c),
[cores_test.c](cores_test.c), [triangle_draw_test.c](triangle_draw_test.c), [vertices_test.c](vertices_test.c) and
[watch_limits_test.c](watch_limits_test.c).
The last also links the stand-in. [bands_test.c](../tests/bands_test.c) checks queue slots during draw comparisons.

Leave the `WATCH_` variables unset. From the repository's root run
`python3 -B port/graphics/alone_tests.py`. Look for `0 fail` on every line and none with
`stopped early`. A failed run prints the commands and their output too.

`port/link.py` looks for C and C++ files one folder below `port/` and skips names containing
`_test.` or `_test_`. Keeping the other helpers here keeps them out of the game too.

## The files

| File | What it holds |
| --- | --- |
| **Tests of one subject each** | |
| `model_detail_test.cpp`, `model_detail_test.py` | The C++ test draws wheels and a shadow. The script compares the game's model limits, material scale, passes and pixels for one to four views, including simpler models with full material detail. |
| [look_test.c](look_test.c) | `python3 -B port/small_tests.py look_test` checks the middle pixel's draws without a driver. `python3 -B port/graphics/test.py --look` builds the scene as C++ and checks that F9 gives the same report through the device with the second thread off and on. |
| `layers_test.c` | the startup check for missing layers at equal depth |
| `program_test.c` | random vertex programs: every faster way of the vertex stage gives the bits of the words' interpreter |
| [`triangle_draw_test.c`](triangle_draw_test.c) | Check depth bias and line widths at the corners that both drawing paths receive. [`alone_tests.py`](../alone_tests.py) runs it. |
| [`vertices_test.c`](vertices_test.c) | Compare index reuse, vertex outputs, rounding and triangle order with the scalar rules. [`alone_tests.py`](../alone_tests.py) runs it. |
| `stream_test.c` | a vertex stream's attributes read straight into the vertex stage's rows; a vertex program run in its two parts, where a vertex lies and the rest |
| `limits_test.c` | the device at its limits: a vertex past the end of memory, a primitive longer than the room, no memory or thread to be had, a texture released while it is set, hundreds of resets and thousands of textures |
| `boundaries_test.c` | when a push vertex ends, which texture levels fit in memory and when a queued draw must copy its inputs |
| `decode_test.c` | a texture's texels as bytes against the same texels as values |
| `stages_test.c` | texture headers, depth ramps, queued copies, channel rounding, gray bump maps, texture levels, state counters and the check of generated code |
| `fraction_test.c` | every depth word to a depth buffer's fraction and back; the shaders' exact inverse and square root |
| `half_test.c` | which of the lighter way's shaders may work in half precision, what goes wrong in the fog's ramps and in a mean of two colors where a chip works so, and how many of the game's own passes are worked out in full |
| `corners_test.c`, `corners_test.py` | Compare the vertex shader's corners with the processor's, then check depth, buffer limits and all 11 pictures in `own`, `shared` and `chip` on 64-bit Linux. |
| `wide_test.c` | the backend's record of a triangle, written four numbers at a time and one at a time, and the corners that the lighter way's triangles share against their full rule; that no pixel lies before its corners' own depth |
| `shapes_test.c`, `code_test.c` | the two files kept from run to run, the shapes and the driver's finished code: whole, damaged, cut off, another card's |
| `slow_test.c` | the log's lines about slow frames |
| `blank_test.c` | the wait for a vertical blank ends at the requested count and the thread sleeps meanwhile |
| `vulkan_test.c`, [vulkan_order_test.h](vulkan_order_test.h), `cache_order_test.h`, `vulkan_failure_test.h` | the backend's tables, device setup and draw settings, a search for unsafe reuse of memory while the card finishes earlier draws, one for errors saving and reusing files, and a card that is lost, hangs or runs out of memory |
| `vulkan_test.py` | builds the rest of the device and runs `capture_test.c`, `boundaries_test.c`, `stream_test.c`, `decode_test.c`, `stages_test.c` and `vulkan_test.c` on 64-bit Linux. Also checks the report of a difference in the stencil byte |
| `capture_test.c` | the frame file: when a failed picture is tried again, notes that cannot be written, and a card lost while the picture is read. `vulkan_test.py` runs it |
| `watch_limits_test.c` | checks the stand-in's limits and reports with driver calls supplied by the test |
| `threads_test.c` | which workers the drawing queue wakes, when it wakes the device and how many blanks reach the game while the window shows a picture |
| `cores_test.c` | which cores count as fast, that only the game's two threads are held to them, and that the threads they start get all cores |
| `threads_end_test.c` | the drawing threads end one after the other, as when an app stops the game, and the last ones read nothing of those that are gone |
| `worker_test.c` | two threads that start making shaders together, the bands' places in the queue and their lists of corners. [`second_tests.py`](../second_tests.py) runs it under the thread checker |
| `mac_warm_test.c` | on a Mac, two threads that make shaders and read `HALO2_PORT_MAC_WARM` for the first time together. `second_tests.py` runs it under the thread checker |
| `fallback_test.c` | the second drawing thread loses the card while the game reads a visibility test and waits for a blank. `second_tests.py` runs it |
| `second_order_test.c` | the second drawing thread gives the same picture and the same answers in the same order. `python3 -B port/small_tests.py second_order_test` runs it |
| `queue_room_test.c` | the queue's ring when its reader runs only when told, and a clear with no memory for its comparison. `port/small_tests.py` runs it |
| `plan_parts_test.c` | the plan for a draw's pixels before any generated code runs. `port/small_tests.py` runs it |
| `storage_test.c` | what the software path keeps between draws, also when two entries want the same place, and what goes into a file of the window's picture |
| `pixel_checks_test.c` | the software path's room for the brightness curve, its guess that a pixel's alpha is zero, texture coordinates that wrap, and its reports on compared pixels |
| `kept_test.c` | two threads that read unpacked texture levels while the device makes room for others, and textures that change all the time. `alone_tests.py` and `port/small_tests.py` run it |
| `texture_cache_test.c` | when the backend copies a target or a texture's bytes again, and when it keeps the copy it has |
| `host_test.h` | what these share: random numbers, a line for each check, the last line `test.py` reads |
| **The stand-in for the Vulkan loader** | |
| `vulkan_watch.c`, `vulkan_watch.h` | its settings, its report, the faults asked for, its start and end; what its files share |
| `vulkan_watch_card.c` | the cards it plays: limits, features, formats, kinds of memory, queue families |
| `vulkan_watch_objects.c` | the objects a program made, and the order of the reads and writes of each |
| `vulkan_watch_memory.c` | images, buffers and the memory under them |
| `vulkan_watch_shaders.c` | shaders and pipelines, held to the rules; the finished code a driver keeps of them |
| `vulkan_watch_half.c` | a chip that keeps in 16-bit floats what a shader marks for half precision |
| `vulkan_watch_commands.c`, `vulkan_watch_draw.c` | the recorded commands: passes, barriers, clears, copies; bound pipelines and sets, draws, queries |
| `vulkan_watch_order.c` | what a shader reads of the images its own pass draws into: the order drawn, and a clear inside the pass |
| `vulkan_watch_submit.c` | what is given to the card: queue, fences, command buffers |
| `watch_bridge.c` | what a test program asks the stand-in and tells it while it runs |
| `rules_test.c` | a program that breaks one rule a run, so that `test.py` sees each reported, and runs that keep them all, of which nothing may be reported |
| **Shims** | |
| `test_clock.c` | a clock a test can move on, how long a busy PC kept the program waiting for a processor, and the program's end on a thread of its own, as a closed window's is |
| `layer_start.c` | what the 64-bit test programs need to run under the loader's own checking layer |

## How the stand-in takes the loader's place

On Linux the backend opens the Vulkan loader by its name, `libvulkan.so.1`. `test.py` builds `vulkan_watch*.c`
as a library of that name in a folder of its own and puts the folder first in the program's library
path. The stand-in checks calls and normally passes them to the host's loader.
It can also answer a call itself, delay it or make it fail.

The stand-in simulates a driver that frees its data at exit. At the first request for a graphics
pipeline it registers a function that marks the data as gone. That function runs before any exit
function registered earlier. The stand-in reports calls after that point and a device still open
when the program ends, except for a device that hangs.

`WATCH_LOG` names the report file. Each `REPORT` line gives a fault and its count. The stand-in
keeps the first 256 different messages. The `TOTAL` line counts different messages, so
`TOTAL reports 0` means the stand-in found no fault.

## The rules it holds

Most checks follow the public Vulkan specification. Some are stricter. The rule about a clear
inside a pass and the four rules at the end are the port's own.

- **order**: reads and writes between commands by stages, accesses, layouts and the passes' own
  dependencies, the processor's reads of what a copy brought included; work of the command buffer
  that runs before the frame's on an image the frame's commands used already;
- **a pass that reads its own images**: a shader's read of the target or its depth needs the device's feature, the
  subpass and the pipeline to ask for the order drawn, each for that part, and a layout for both. A barrier inside a pass
  needs a dependency of the subpass on itself that allows it. One rule here is the port's own and stricter than the
  specification may be: a read after a clear inside the pass needs such a barrier;
- **life**: an object destroyed, a set written or a command buffer begun while commands not finished
  use it; an object named after it was destroyed, also where a newer one has its name (most such
  calls are not passed on); what is left when the device goes, or when the next one is opened; a thread that asks for
  memory as the device goes, or is still in the driver at the program's end; something made on a device
  after a wait for it ended without an answer;
- **an image's content**: read when nothing was written to it, or after a change of layout gave it up;
- **barriers and copies**: a part of an image, one part alone of a depth and stencil image, a layout
  its uses do not allow, an access its stages never make, the compute shaders' stage on a queue that
  runs none, copies past an edge;
- **formats, features and extensions**: a use the card says a format has not, a shader's capability
  or a state the device was not opened with;
- **memory**: mapped twice or past its end, bound where the requirements do not allow or in memory for
  protected films, an image and a buffer in one piece of memory where the card wants them apart, a resource used with none;
- **counts**: samplers, allocations, sets, push constants, bindings, a compute group, a pool's room;
- **command buffers**: given while their last commands are out, or never ended.

Four more rules are the port's own:

- Mark each floating-point addition, subtraction, multiplication, division, vector scale and dot
  product as a separate step. `WATCH_JOINS` skips this check for all shaders. The lighter way
  lets the driver join these steps.
- Avoid signed remainders. Drivers can disagree on negative operands.
- Avoid `FMin`, `FMax` and `FClamp`. Drivers can disagree when an operand is NaN.
- Fill every texture slot in a set bound for drawing. Some drivers inspect them all.

## Its settings

`test.py` sets most of these environment variables for individual runs. For examples see
[`card_tests.py`](../card_tests.py) and [`watch_tests.py`](../watch_tests.py).
For switches such as `WATCH_LAZY`, the watch tests whether the variable exists.
Unset it to turn it off. Setting it to `0` still turns it on.

| Setting | What it does |
| --- | --- |
| `WATCH_LOG` | the report's file |
| **A slow, failing or lost card** | |
| `WATCH_LAZY=1` | hold submissions until a wait, another submission to a full queue or more than 40 fence status checks across all fences while work is held |
| `WATCH_LOCK=1` | report an image view requested with work still out, as if the driver held one lock while drawing |
| `WATCH_SLOW=call:ms` | delay the named call by that many milliseconds. The calls are `vkCreateInstance`, `vkAllocateMemory`, `vkCreateGraphicsPipelines`, `vkWaitForFences` and, with `WATCH_CODE`, requests for bytes from `vkGetPipelineCacheData` |
| `WATCH_CODE=ms` | delay each graphics pipeline by that much unless its code is in the cache object given. Report damaged or foreign code. Even without `WATCH_CODE`, report requests for bytes on the drawing thread after submission. With `WATCH_CODE` a line `CODE` counts the pipelines compiled and those found |
| `WATCH_FAIL=call:first:count:result[,...]` | starting at call number `first`, counting from 1, return `result` for `count` calls. The last two fields default to 1 and -2. For example, `vkCreateImage:1:1:-4` loses the device at the first image |
| `WATCH_LOST=n[,n...]` | lose each device at its n-th nonempty submit call, in the order the program asks for queues |
| `WATCH_GONE=k` | after each loss the driver fails to start k times |
| `WATCH_HANG=n[,n...]`, `WATCH_HANG_MS=n` | as `WATCH_LOST`, but the device says nothing: what it is given never ends, and a wait with no limit, or one of more than a minute, is reported; after that many milliseconds fence waits succeed but the work stays unfinished. A wait before the hang lasts until the host's driver is done, however busy the PC |
| **Which cards there are** | |
| `WATCH_CARDS=a,b` | devices of these kinds, one after another: `other`, `integrated`, `discrete`, `virtual`, `software`; `renamed` is the discrete one under another name, `second` another card of the same maker |
| `WATCH_CARDS_LOST=a,b`, `WATCH_CARDS_BACK=ms:a,b` | those there once one was lost, and those there so long after |
| `WATCH_ADDED=a,b` | the layers the loader lists (unset: the host's own) |
| `WATCH_BROKEN=name` | a card of `WATCH_CARDS` that cannot be opened |
| **What a card has** | |
| `WATCH_CARD=name` | a made-up card, as publicly listed of their drivers: `green`, `red`, `blue` answer as the three big makers' usual ones, `power`, `adreno`, `mali` as three phones' (`vulkan_watch_card.c`). `mali-small` answers as the app's report of a phone showed, not as a public list does: a chip with a single core whose new driver offers what a strong one's does. `mali-old` is a tester's phone, on which indexed draws lost their ends, so each indexed draw is reported. `corners_test.py` uses `WATCH_SMALL_CORNERS=1` to force a draw across parts with only 8 KiB per storage descriptor. A feature asked of one that has it not fails as a driver's does. The host's own device draws behind it |
| `WATCH_LEAST=1` | reduce selected limits to the minimum, keep only the first feature and hide ordered reads. Report any extension requested |
| `WATCH_NODRAW=1` | the host's driver open without its card: it makes shaders and pipelines (a line `DRIVER` counts the pipelines), nothing is drawn, every fence is over at once |
| `WATCH_FLOAT=1`, `WATCH_NOORDER=1` | hide 24-bit depth with stencil and hide ordered reads of the target, respectively |
| `WATCH_LAYERS=n` | the most layers of an image |
| `WATCH_HALF=1`, `WATCH_HALF=texels` | round eligible marked floats and vectors to half precision (`half_result`), or the texture samples alone. A line `HALF` counts them |
| `WATCH_JOINS=1` | its driver may join a shader's sums and products, as the lighter way's shaders let it: not reported |
| `WATCH_LANES=n` | the subgroup size reported to the program |
| `WATCH_FAMILIES=a[,b]` | its queue families: `draws` (no compute), `both`, `computes`, `copies` |
| **Its memory** | |
| `WATCH_KINDS=1` | three kinds, as a card has: its own, the processor's uncached, the processor's cached; mapping a copy destination in the second is reported |
| `WATCH_SEEN=n`, `WATCH_IMAGES_ANY=1` | with it: a fourth kind, the card's own that the processor writes too, of n MB; images may also use the processor's uncached memory |
| `WATCH_STALE=1` | one more kind, before every other the processor sees: not coherent, so what is not flushed or made visible by hand is reported |
| `WATCH_MB=n`, `WATCH_HOLLOW=1` | limit all allocations to n MB in total, or only device-local memory with no other flags for simulated types. With `WATCH_HOLLOW`, try the driver past the limit and return all bits set on mapping |
| `WATCH_FILL=1` | fill whole words of new memory with a pattern where it maps and is not hollow |
| **For a checker of shaders** | |
| `WATCH_SHADERS=folder` | each shader given to the device is a file there, named by its number |

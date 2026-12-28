<!-- port/graphics/host: the graphics device's tests that call the port's own functions, and the
     stand-in for the Vulkan loader: what each file is, the rules the stand-in holds, its settings. -->

# The graphics tests on the host's side

The tests in `port/graphics` are written as the game calls the device: C++ in the game's own calling
conventions. The files here are plain C for the host. They call the port's own functions, or stand
between the port and the host's Vulkan loader. `python3 port/graphics/test.py` runs all but six of these tests.
[threads_test.c](threads_test.c), [storage_test.c](storage_test.c), [pixel_checks_test.c](pixel_checks_test.c),
[texture_cache_test.c](texture_cache_test.c) and [watch_limits_test.c](watch_limits_test.c), which checks the stand-in
without a driver, give their own build commands. `vulkan_test.c` runs on 64-bit Linux with
`python3 -B port/graphics/host/vulkan_test.py`.

`port/link.py` looks for C and C++ files one folder below `port/` and skips names containing
`_test.` or `_test_`. Keeping the other helpers here keeps them out of the game too.

## The files

| File | What it holds |
| --- | --- |
| **Tests of one subject each** | |
| `program_test.c` | random vertex programs: every faster way of the vertex stage gives the bits of the words' interpreter |
| `stream_test.c` | a vertex stream's attributes read straight into the vertex stage's rows |
| `limits_test.c` | the device at its limits: a vertex past the end of memory, a primitive longer than the room, no memory or thread to be had, a texture released while it is set, thousands of resets |
| `boundaries_test.c` | when a push vertex ends, which texture levels fit in memory and when a queued draw must copy its inputs |
| `decode_test.c` | a texture's texels as bytes against the same texels as values |
| `stages_test.c` | texture headers, depth ramps, queued copies, channel rounding, texture levels and state counters |
| `fraction_test.c` | every depth word to a depth buffer's fraction and back; the shaders' exact inverse and square root |
| `half_test.c` | which of the lighter way's shaders may work in half precision, what goes wrong in the fog's ramps and in a mean of two colors where a chip works so, and how many of the game's own passes are worked out in full |
| `wide_test.c` | the backend's record of a triangle, written four numbers at a time and one at a time, and the lighter corners against their full rule; that no pixel lies before its corners' own depth |
| `shapes_test.c`, `code_test.c` | the two files kept from run to run, the shapes and the driver's finished code: whole, damaged, cut off, another card's |
| `slow_test.c` | the log's lines about slow frames |
| `blank_test.c` | the wait for a vertical blank ends at the requested count and the thread sleeps meanwhile |
| `vulkan_test.c` | the backend's tables, its device setup and its settings for a draw, with made-up answers from the driver |
| `threads_test.c` | which sleeping thread the drawing queue wakes for a piece of work, and when it wakes the thread of the device |
| `storage_test.c` | what the software path keeps between draws, also when two entries want the same place, and what goes into a file of the window's picture |
| `pixel_checks_test.c` | the software path's room for the brightness curve, its guess that a pixel's alpha is zero, texture coordinates that wrap, and its reports on compared pixels |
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
| `vulkan_watch_submit.c` | what is given to the card: queue, fences, command buffers |
| `watch_bridge.c` | what a test program asks the stand-in and tells it while it runs |
| `rules_test.c` | a program that breaks one rule a run, so that `test.py` sees each reported, and runs that keep them all, of which nothing may be reported |
| **Shims** | |
| `test_clock.c` | a clock a test can move on, how long a busy PC kept the program waiting for a processor, and the program's end on a thread of its own, as a closed window's is |
| `layer_start.c` | what the 64-bit test programs need to run under the loader's own checking layer |

## How the stand-in takes the loader's place

The backend opens the Vulkan loader by its name, `libvulkan.so.1`. `test.py` builds `vulkan_watch*.c`
as a library of that name in a folder of its own and puts the folder first in the program's library
path. The stand-in checks calls and normally passes them to the host's loader.
It can also answer a call itself, delay it or make it fail.

It ends as a layer or a driver does: a part of its data is made at the first pipeline, and a function
registered there destroys it, before every exit-time function registered earlier. A call after that is
reported, and so is a device still open when the program ends.

`WATCH_LOG` names the report: a line `REPORT` for each kind of fault, with how many times and what it
is, and a line of totals.

## The rules it holds

Each is the public specification's, and each is reported once a kind:

- **order**: reads and writes between commands by stages, accesses, layouts and the passes' own
  dependencies, the processor's reads of what a copy brought included; work of the command buffer
  that runs before the frame's on an image the frame's commands used already;
- **life**: an object destroyed, a set written or a command buffer begun while commands not finished
  use it; an object named after it was destroyed, also where a newer one has its name (that call is
  not passed on); what is left when the device goes, or when the next one is opened; a thread that asks for
  memory as the device goes, or is still in the driver at the program's end; something made on a device
  after a wait for it ended without an answer;
- **an image's content**: read when nothing was written to it, or after a change of layout gave it up;
- **barriers and copies**: a part of an image, one part alone of a depth and stencil image, a layout
  its uses do not allow, an access its stages never make, the compute shaders' stage on a queue that
  runs none, copies past an edge;
- **formats, features and extensions**: a use the card says a format has not, a shader's capability
  or a state the device was not opened with;
- **memory**: mapped twice or past its end, bound where the requirements do not allow or in memory for
  protected films, an image and a buffer nearer than the card's granularity, a resource used with none;
- **counts**: samplers, allocations, sets, push constants, bindings, a compute group, a pool's room;
- **command buffers**: given while their last commands are out, or never ended.

Four rules are the port's own:

- Mark each floating-point addition, subtraction, multiplication, division, vector scale and dot
  product as a separate step. `WATCH_JOINS` leaves this check out for the lighter way, whose shaders
  let the driver join them.
- Avoid signed remainders. Drivers can disagree on negative operands.
- Avoid `FMin`, `FMax` and `FClamp`. Drivers can disagree when an operand is NaN.
- Fill every texture slot in a set bound for drawing. Some drivers inspect them all.

## Its settings

`test.py` sets these environment variables for individual runs. For examples see
[`card_tests.py`](../card_tests.py) and [`watch_tests.py`](../watch_tests.py).
For switches such as `WATCH_LAZY`, the watch tests whether the variable exists.
Unset it to turn it off. Setting it to `0` still turns it on.

| Setting | What it does |
| --- | --- |
| `WATCH_LOG` | the report's file |
| **A slow, failing or lost card** | |
| `WATCH_LAZY=1` | hold submissions until a wait, a full queue or more than 40 fence status checks across all fences |
| `WATCH_LOCK=1` | the driver has one lock, held while it draws, as the software driver's: a view made meanwhile is reported |
| `WATCH_SLOW=call:ms` | delay the named call by that many milliseconds. The calls are `vkCreateInstance`, `vkAllocateMemory`, `vkCreateGraphicsPipelines`, `vkWaitForFences` and, with `WATCH_CODE`, `vkGetPipelineCacheData` |
| `WATCH_CODE=ms` | the driver compiles: a pipeline takes that long unless its code is in the cache object given; bytes that are not this device's, and bytes asked for on the thread that draws, are reported; a line `CODE` counts them |
| `WATCH_FAIL=call:first:count:result[,...]` | starting at call number `first`, counting from 1, return `result` for `count` calls. The last two fields default to 1 and -2. For example, `vkCreateImage:1:1:-4` loses the device at the first image |
| `WATCH_LOST=n[,n...]` | the first device is lost at its n-th submission, the next one opened at its own n-th, and so on |
| `WATCH_GONE=k` | after each loss no device can be opened k times |
| `WATCH_HANG=n[,n...]`, `WATCH_HANG_MS=n` | as `WATCH_LOST`, but the device says nothing: what it is given never ends, and a wait without a limit is reported; it answers again after so many milliseconds. A wait before the hang lasts until the host's driver is done, however busy the PC |
| **Which cards there are** | |
| `WATCH_CARDS=a,b` | devices of these kinds, one after another: `other`, `integrated`, `discrete`, `virtual`, `software`; `renamed` is the discrete one under another name, `second` another card of the same maker |
| `WATCH_CARDS_LOST=a,b`, `WATCH_CARDS_BACK=ms:a,b` | those there once one was lost, and those there so long after |
| `WATCH_ADDED=a,b` | the layers the loader lists (unset: the host's own) |
| `WATCH_BROKEN=name` | a card of `WATCH_CARDS` that cannot be opened |
| **What a card has** | |
| `WATCH_CARD=name` | a made-up card, as publicly listed of their drivers: `green`, `red`, `blue` answer as the three big makers' usual ones, `power`, `adreno`, `mali` as three phones' (`vulkan_watch_card.c`). `mali-small` answers as the app's report of a phone showed, not as a public list does: a chip with a single core whose new driver offers what a strong one's does. A feature asked of one that has it not fails as a driver's does. The host's own device draws behind it |
| `WATCH_LEAST=1` | a card with no more than the specification's tables promise: least limits, no feature, no extension |
| `WATCH_NODRAW=1` | the host's driver open without its card: it makes shaders and pipelines (a line `DRIVER` counts them), nothing is drawn, every fence is over at once |
| `WATCH_FLOAT=1`, `WATCH_NOORDER=1` | no 24-bit depth; no ordered read of the target |
| `WATCH_LAYERS=n` | the most layers of an image |
| `WATCH_HALF=1`, `WATCH_HALF=texels` | its shaders' results that are marked for half precision are rounded to 16-bit floats, or of those the texture reads alone; a line `HALF` counts them |
| `WATCH_JOINS=1` | its driver may join a shader's sums and products, as the lighter way's shaders let it: not reported |
| `WATCH_LANES=n` | how many pixels its shaders work on at once (the size of a subgroup) |
| `WATCH_FAMILIES=a[,b]` | its queue families: `draws` (no compute), `both`, `computes`, `copies` |
| **Its memory** | |
| `WATCH_KINDS=1` | three kinds, as a card has: its own, the processor's uncached, the processor's cached; a read of the second is reported |
| `WATCH_SEEN=n`, `WATCH_IMAGES_ANY=1` | with it: a fourth kind, the card's own that the processor writes too, of n MB; images may lie in the processor's |
| `WATCH_STALE=1` | one more kind, before every other the processor sees: not coherent, so what is not flushed or made visible by hand is reported |
| `WATCH_MB=n`, `WATCH_HOLLOW=1` | room for n MB and no more; what is past it is given all the same and has no addresses, as the software driver does |
| `WATCH_FILL=1` | new memory holds a pattern |
| **For a checker of shaders** | |
| `WATCH_SHADERS=folder` | each shader given to the device is a file there, named by its number |

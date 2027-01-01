# The shapes: shaders made before they are needed

A [shape](shaders.md) tells the Vulkan backend which shader and pipeline a
draw needs. Making a pipeline can hold up the first draw for tens of
milliseconds or more. To shorten the wait, separate threads make pipelines
ahead of time from three sources.

1. **Earlier runs.** `graphics_shapes.c` reads up to 512 distinct shapes,
   newest run first, from `shapes.bin` in [the saves folder](../../docs/saves.md).
   `HALO2_PORT_SHAPES` can name another file. The backend reserves room for
   the game's own passes, then tries as many shapes from the file as fit.
   It skips shapes that do not suit the device or the current settings.
   Shapes read but left out at startup stay on the list for a level that may use them.
   The file holds the draw states as numbers, including the game's pixel
   program words. It holds no compiled shaders. The reader skips damaged
   records and keeps complete ones from a short file. A record's hash
   checks its bytes.
2. **The game's own passes.** These draws use no material from a level.
   `graphics_own.c` lists the menus' and films' pictures,
   the glow, the fog, the sprites, the motion sensor, the marks shots leave, the weather.
   All 220 are known from the game's code. By default a card gets all 220
   and a Vulkan driver on the processor gets the 43 usual ones.
   `HALO2_PORT_OWN_SHAPES` selects none (`0`), the usual 43 (`1`) or all (`2`).
   The backend starts these passes at the first clear with a depth buffer.
   `HALO2_PORT_SHAPES=0` disables both the file and preparation of these passes.
3. **A level's materials.** Once the game has loaded a level, the backend
   can read its materials and the
   trails of shots and sparks. At the first clear with a depth buffer,
   `graphics_level.c` tries the states the game would set for each pass,
   including the stipple pattern of a fading object. It gets the shape's key
   and restores the states. It tries likely values for what the materials
   leave open. It reads a block only if it fits entirely in the allowed range.
   `HALO2_PORT_LEVEL_SHAPES` limits the wait behind the loading screen to
   four seconds by default, including the time to build the list. Zero skips
   the level's list. The game's own passes have their own setting.
   The backend asks for one fewer thread than there are processors, with
   at least one and at most eight. Work left when the wait ends continues
   alongside the game, usually on fewer threads.
   After a film the menus do not wait. The film's last picture would stand
   still meanwhile, and the title that follows is
   [black for three seconds](../../menus/docs/films.md) in any case. The
   threads make the shapes during those seconds.

A draw that takes a pipeline made ahead writes no shader. The thread that made
the pipeline wrote one and let it go, since a finished pipeline does not need it.

If a draw's settled pipeline is still missing, the draw can use the
[open form](shaders.md) and ask a thread to make the settled one. Both draw
the same pixels. Without an open pipeline the draw waits if a thread is
already making its pipeline. The draw waits at most two seconds for a
worker to hand over one pipeline. If the worker takes longer, the draw
leaves the entry with that worker and can make its own pipeline. A driver
call on the drawing thread itself has no such time limit. Once the workers
stop taking work, a draw cannot give them a new request.

**Which first.** `vulkan/level_shapes.h` starts with the game's own usual passes
and with passes known from the file or drawn in this level earlier in the run.
Next come passes drawn in other levels, then the rest in order of likelihood
(`port_level_chance`). The backend puts the game's less usual passes after
the first 200 shapes across those two groups combined, or at the end if there
are fewer: there are about 170 of them, a level draws about four in its first
minute, and the menus draw none.

This order matters most with a slow driver, at a computer's first start. With
150 ms for each pipeline, eight threads have about 200 ready after the four
seconds behind the loading screen.

Where the file has a settled shape, a card normally makes its open form first.
It can then draw while the bitmap is still loading. The settled form comes
after the rest, without holding up the game. `HALO2_PORT_SHAPES_OPEN_FIRST=0`
gives the settled form priority on the level's list. A Vulkan driver running on
the processor gets the open form alone; with `HALO2_PORT_VULKAN_OPEN_SHAPES=0`
it gets both, the settled one first.

**How many.** `HALO2_PORT_LEVEL_SHAPES_MOST` defaults to 1,536 on a card.
Some saved or previously drawn shapes do not count toward that limit. On a card,
workers check free address space periodically. If the estimate falls below 512 MB,
they leave unrequested pipelines to the first draw that needs them.
`HALO2_PORT_VULKAN_ADDRESSES` sets this limit in MB (zero turns the check off).
A Vulkan driver on
the processor gets the 120 likeliest shapes by default, plus shapes drawn
before. With a limit below 1,536, once visits to the menus total 20 seconds,
the next visit gets the shapes the menus drew and up to 30 more.

**Given back.** The backend aims to keep 2,048 pipelines on a card and 240
on a Vulkan driver running on the processor (`HALO2_PORT_VULKAN_PIPELINES`).
Every 16 presents it checks how many it holds. Above the limit it gives
back the longest unused first, normally after at least 20 seconds and
30 presents without use. You can set the seconds after a comma in the
same setting. A pipeline limit of zero turns this check off.

The game's own passes made ahead and still undrawn have at least ten
minutes. On the processor, pipelines unused for ten minutes can go even
when there is room, except those still waiting for their first draw in
the current level. A pipeline in use by a command or promised to a draw stays.

When a level loads, its pipelines count as used. Among pipelines last used
at the same time, undrawn ones go first, the least likely first. At a change
of level the backend reuses any unused pipelines the new level needs.
It keeps as many of the rest as fit, newest first.

**A refused pipeline.** After a refusal, of the pipeline or of its shader, the
next draw can try again after 30 seconds. Four refusals stop the retries. Giving
pipelines back or starting a new level clears the refusals. Meanwhile a draw
uses the open pipeline if available, else the software path.

## The driver's finished code, kept from start to start

The shapes file tells the backend what to make. The driver still has to compile
it. `llvmpipe` can put that work off until the first draw. `graphics_code.c`
and `vulkan/driver_code.h` let the driver reuse earlier work if the saves
folder already exists. `HALO2_PORT_DRIVER_CODE=0` leaves the file and the
driver's own cache settings alone.

- **`driver-code.bin`** holds the bytes of the Vulkan pipeline cache. If the
  driver puts data in the cache within the first 16 pipelines, a separate
  thread checks its size 20 seconds after the first unsaved pipeline.
  It tries to save pending changes when the device closes unless the device
  is lost or hung.
  Android can write sooner and on pause. The limit on the driver's bytes is
  32 MB. On a Mac it is 256 MB and the file is used only with
  `HALO2_PORT_DRIVER_CODE=1`. There the cache holds Metal source.
- **`driver-code/`** is a separate cache folder for Mesa drivers (on Linux
  nearly every driver except Nvidia's, and `llvmpipe`). They put nothing in
  `driver-code.bin` and keep their compiled code in a folder instead, by
  default shared by all programs so other programs can push the game's code
  out. The port asks Mesa to use this folder with a limit of 256 MB.
  It leaves the settings alone on Windows or if the player has already
  set Mesa's cache folder, size limit or switch to disable the cache.

Giving a driver the wrong cache can end the program. The port checks the
vendor, device, driver version and cache identifier, the length and a hash
of the header and data. The [Vulkan version-one header](https://docs.vulkan.org/refpages/latest/refpages/source/VkPipelineCacheHeaderVersionOne.html)
takes exactly 32 bytes. The driver alone interprets the data that follows.
The port deletes a file that fails these checks. A read error or lack of
memory leaves the file in place. If the driver refuses the saved bytes,
the port tries an empty cache. If that works it discards the refused file.
If both calls fail, drawing continues without a cache.

The writer opens `driver-code.bin.new` afresh each time, even after an
interrupted save. It replaces the previous copy only after writing,
flushing and closing the new file. On file systems that support it, the
writer also asks the disk to finish the write. A disk error leaves the
previous copy in place. A failed save can be tried again after another
pipeline, even at the same size.

When a cache that started empty grows past the limit, the port asks the
driver for as much as fits. When a cache loaded from disk outgrows the
limit, the port discards the file so the next run starts empty. At device
close, the backend waits up to two seconds for the writer. If it is still
busy, the backend [leaves the device with it](lost_card.md) and skips any
further batch.

# The shapes: shaders made before they are needed

A [shape](shaders.md) tells the Vulkan backend which shader and pipeline a
draw needs. Making a pipeline can hold up the first draw for tens of
milliseconds or more. To shorten the wait, separate threads make pipelines
ahead of time from three sources.

1. **Earlier runs.** `graphics_shapes.c` reads up to 512 distinct shapes,
   newest run first, from `shapes.bin` in [the saves folder](../../docs/saves.md).
   `HALO2_PORT_SHAPES` can name another file. The backend makes as many as fit
   at the start and keeps the rest on the list for a level that may use them.
   The file holds keys and no shaders. A shape's keys are the draw states
   that determine its shader and its pipeline, written as numbers. The reader skips damaged records
   and keeps complete ones from a short file.
2. **the game's own passes** (`graphics_own.c`): the menus' and films' pictures,
   the glow, the fog, the sprites, the motion sensor, the marks shots leave, the weather.
   All 220 are known from the game's code. By default a card gets all 220
   and a Vulkan driver on the processor gets the 43 usual ones.
   `HALO2_PORT_OWN_SHAPES` selects none (`0`), the usual 43 (`1`) or all (`2`).
   The backend reserves their places before taking shapes from the file.
   `HALO2_PORT_SHAPES=0` disables both the file and these passes.
3. **a level's materials** (`graphics_level.c`, `HALO2_PORT_LEVEL_SHAPES`): when
   the game has loaded a level, the backend can read its materials and the
   trails of shots and sparks. At the first clear with a depth buffer,
   `graphics_level.c` tries the states the game would set for each pass,
   including the stipple pattern of a fading object. It gets the shape's key
   and restores the states. It tries likely values for what the materials
   leave open. It reads nothing behind an address outside the allowed memory.
   `HALO2_PORT_LEVEL_SHAPES` gives the seconds to wait behind the loading
   screen, four by default. Zero skips this work. Up to eight threads make
   the pipelines, one fewer than the number of processors, with at least one.
   Work left at the end of the wait continues alongside the game on fewer threads.

A draw that takes a pipeline made ahead writes no shader. The thread that made
the pipeline wrote one and let it go, since a finished pipeline does not need it.

A draw whose own pipeline is not made yet uses the one of its open form, where
that is made, and asks a thread for its own. The open form's shader takes from
the uniform buffer how a texture's levels are read; the settled form has that
built in ([both forms](shaders.md)). Both draw the same pixels.

**Which first.** `vulkan/level_shapes.h` starts with the game's own usual passes
and with passes known from the file or drawn in this level earlier in the run.
Next come passes drawn in other levels, then the rest in order of likelihood
(`port_level_chance`). The game's less usual passes come after the first 200
shapes of those: there are some 170, and a level draws about four of them in its
first minute. The menus draw none.

This order matters most with a slow driver, at a computer's first start. With
150 ms for each pipeline, eight threads have about 200 ready after the four
seconds behind the loading screen.

Where the file has a settled shape, a card normally makes its open form first.
It can then draw while the bitmap is still loading. The settled form comes
after the rest, without holding up the game. `HALO2_PORT_SHAPES_OPEN_FIRST=0`
puts the settled form first and the open form last. A Vulkan driver running on
the processor gets the open form alone; with `HALO2_PORT_VULKAN_OPEN_SHAPES=0`
it gets both, the settled one first.

**How many.** `HALO2_PORT_LEVEL_SHAPES_MOST` limits the list for a level.
A card gets up to 1,536 shapes by default. While less than 512 MB of the program's
address space is free, threads make only those pipelines for a card that a draw
has asked for. The others wait for their first draw. A Vulkan driver on
the processor gets the 120 likeliest shapes by default, plus shapes drawn
before. With a limit below 1,536, once visits to the menus total 20 seconds,
the next visit gets the shapes the menus drew and up to 30 more.

**Given back.** The backend aims to keep 2,048 pipelines on a card and 240
on a Vulkan driver running on the processor (`HALO2_PORT_VULKAN_PIPELINES`).
Above that number it gives back the longest unused first, after at least
20 seconds and 30 presents without use. On the processor it also gives back
pipelines unused for ten minutes even when there is room, except those made
ahead for the current level. It keeps any pipeline still in use by a command
or promised to a draw. All that
a level may draw with counts as used when it comes; of those the ones never
drawn go first, the least likely before the rest. When a level goes, what was
made ahead for it is handed to the next one's list.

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

- **`driver-code.bin`** holds the bytes of the Vulkan pipeline cache. A separate
  thread checks for changes after 20 seconds and when the device closes.
  Android can write sooner and on pause. The limit on the driver's bytes is
  32 MB. On a Mac it is 256 MB and the file is used only with
  `HALO2_PORT_DRIVER_CODE=1`. There the cache holds Metal source.
- **`driver-code/`**: the drivers of the Mesa project (on Linux nearly every one
  but Nvidia's, and `llvmpipe`) give that object nothing and keep their code in a
  folder, by default one for all programs together, where other programs' code
  pushes the game's out. The device names them a folder of the game's own, of
  256 MB at most, and only when the player has set nothing about that store. Not
  on Windows, where no such driver is met.

Giving a driver the wrong cache can end the program. The port checks the
vendor, device, driver version and cache identifier, the length and a hash
of the header and data. It deletes a file that fails these checks. It writes
a new file beside the old one and replaces the old one only after a successful
write and close.

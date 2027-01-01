# Measuring, and frames left out

## What drew the middle of the screen

If a surface looks wrong, add this line to [settings.txt](../../docs/settings.md) before starting the game.

    HALO2_PORT_LOOK_KEY = f9

Stand where the surface fills the middle of the screen and press F9 once.
Close the game and send the lines that begin with `look:` in [log.txt](../../docs/trouble.md).
Remove the setting to give the key back to the game.

Each press asks for the next complete picture, up to ten per run. `draws` counts draws that reach `port_target_dispatch`.
`covering` counts hits before depth and alpha tests at the middle pixel and at texels traced through
flat and bump reads from saved targets. The last 24 hits appear in draw order. For a read traced one level back, `read-by` names
the draw and `point` the pixel it read. `target-draws-dropped` counts discarded draws. No picture data is included.

## Pictures and measurements of a run

Set these variables in the environment before starting the program.

| Want | Set |
| --- | --- |
| a picture with notes beside it | `HALO2_PORT_FRAME_FILE=frame.bmp` writes a 32-bit bitmap and `frame.bmp.txt`. By default the first frame is saved, then at most one a second replaces it. Add `HALO2_PORT_FRAME_NUMBER=200` to save only frame 200, counting from 1 |
| the same frame as the window received it, before resizing | with the window on, set `HALO2_PORT_WINDOW_FRAME_FILE=window.bmp` and `HALO2_PORT_FRAME_NUMBER=200`. Allow another present for delivery |
| every frame's time by parts, waits, draws, passes, copies | `HALO2_PORT_GRAPHICS_TIMES` |
| what the game set and the device did not carry out | `HALO2_PORT_PASSED_OVER` |
| the software path's draws by shape, the visibility tests, counts of push buffer commands by writer and method | `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` |
| both paths drawing and comparing available images at present | `HALO2_PORT_GRAPHICS_CHECK=1` with Vulkan |
| attempts to make a pipeline during a draw | `HALO2_PORT_SHAPES_WHY=1` with Vulkan |

Give each log or table a file name. [Settings](../../docs/settings.md) lists the accepted values.
`HALO2_PORT_PASSED_OVER=1` sends its report to standard error instead.

**On Linux**, [demo.py](../../window/docs/demo.md) removes `HALO2_PORT_FRAME_FILE` and
`HALO2_PORT_FRAME_NUMBER` from the environment. Append `-- --frame 200` to your usual command. With the default tag
and without `--fresh`, look in `build/port/window-demo/run/` for `frame.bmp` and `frame.bmp.txt`.
Use `-- --frame` for repeated captures. Each run replaces that folder.

**To compare the two paths**, set `HALO2_PORT_GRAPHICS=vulkan`, `HALO2_PORT_GRAPHICS_CHECK=1`
and `HALO2_PORT_VULKAN_LIGHT=0`. This selects the [exact shaders](shaders.md#which-way-is-taken).
Use repeated captures with `demo.py` or set `HALO2_PORT_FRAME_FILE=frame.bmp` and leave
`HALO2_PORT_FRAME_NUMBER` unset when running directly. Start the game and check that the log says "Vulkan backend on"
and "every frame checked against the device's memory".
In `frame.bmp.txt` look for "frames checked against the memory" and "frames that differed".
The first should grow and the second stay at zero. One-step color and depth differences count separately.
For selected differences the [checker](../vulkan/check.h) prints `graphics: check: frame` with pixel coordinates
and values on standard error. It compares images before [the brightness curve](device.md#tinting-the-finished-frame).
A tint applied there changes both bitmaps without affecting these counts.
For a change the paths share, compare captures from the original and changed builds.
To trace individual draws, follow [`port_target_dispatch`](../graphics_target_draw.c). The report has no draw number.

**To find shapes missing from the list**, set `HALO2_PORT_GRAPHICS=vulkan` and
`HALO2_PORT_SHAPES_WHY=1`. Give `HALO2_PORT_SHAPES` the name of a file that does
not yet exist, so earlier runs contribute no shapes. Start the game and play the level.

Look on standard error for "shape at a draw". Each such line records an attempt to
make a pipeline during a draw. "not on the list" means the shape is missing from
[the list](shapes.md). "on the list" gives the state of the work on that shape.

Without a card, add `--graphics quiet` to [a speed run](../../speed/docs/measuring.md#one-run).
For example, use `python3 port/speed/run.py --graphics quiet --script campaign --env HALO2_PORT_SHAPES_WHY=1`.
The stand-in accepts commands and draws nothing. Use it to trace pipeline creation only.

## One frame in N drawn

`HALO2_PORT_DRAW_FRAMES=5` draws one frame in five. `HALO2_PORT_DRAW_FRAMES=0.5s`
asks for one every half second. The default is every frame. The first frame and
any frame named by `HALO2_PORT_FRAME_NUMBER` are always drawn.

Each present swaps the front and back buffers. For the front buffer to hold the
last drawn picture, successive drawn frames must be an odd number of presents
apart. The device rounds an even N up to N + 1. With a time interval it waits
for the first odd gap that meets the interval. For a numbered frame it draws
the preceding frame too if needed to keep both gaps odd.

The game runs at its own pace. On a skipped frame the device leaves out most draws
and clears. It still handles the following work.

- draws and clears for targets a later frame may read, such as the last picture of a
  scene that fades into the next one. The device counts the frames in which the game
  draws into a target or clears it. Such frames form a series, which ends when two
  frames pass without one. For a swizzled target the device does the work in the first
  32 frames of a series. For a target in rows it does the work in the first frame alone,
  and only if neither of the last two drawn frames used the target.
  It always skips the front and back buffers;
- the vertices of a program that writes constants, which later draws may read;
- the window's messages.

For a skipped [visibility test](picture_rules.md#the-visibility-tests) the device
returns the last pixel count for that slot. For water it returns at least one
pixel so the game still draws the water.

When the device skips frames, the same rule applies to a drawn test whose count
is still pending. Set `HALO2_PORT_VISIBILITY_WAIT=1` to wait for those counts.

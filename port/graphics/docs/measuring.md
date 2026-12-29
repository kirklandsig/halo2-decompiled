# Measuring, and frames left out

How to save a frame, measure drawing time, compare the two paths (software and Vulkan) and skip drawing in unattended runs.
Set these variables in the environment before starting the program.

## Pictures and measurements of a run

| Want | Set |
| --- | --- |
| a picture with notes beside it | `HALO2_PORT_FRAME_FILE=frame.bmp` writes a 32-bit bitmap and `frame.bmp.txt`. The first frame is saved, then at most one a second replaces it. Add `HALO2_PORT_FRAME_NUMBER=200` to save only frame 200, counting from 1 |
| every frame's time by parts, waits, draws, passes, copies | `HALO2_PORT_GRAPHICS_TIMES` |
| what the game set and the device did not carry out | `HALO2_PORT_PASSED_OVER` |
| the software path's draws by shape, the visibility tests, counts of push buffer commands by writer and method | `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` |
| both paths drawing everything, and each frame compared | `HALO2_PORT_GRAPHICS_CHECK=1` with Vulkan |
| the draws whose shader was not made ahead | `HALO2_PORT_SHAPES_WHY=1` with Vulkan |

Give each log or table the name of a file to write; [Settings](../../docs/settings.md) has the values of each.
`HALO2_PORT_PASSED_OVER=1` sends its report to standard error instead.

**To compare the two paths**, set `HALO2_PORT_GRAPHICS=vulkan`, `HALO2_PORT_GRAPHICS_CHECK=1`
and `HALO2_PORT_FRAME_FILE=frame.bmp`. Check that the log says "Vulkan backend on".
In `frame.bmp.txt` look for "frames checked against the memory" and "frames that differed".
The first count should grow and the second should stay at zero. The notes also count depth
buffers and swizzled targets. Differences of one step in colour or depth are counted separately.

**To find shaders that a level's list lacks**, run the level as a first start: name a new file in
`HALO2_PORT_SHAPES` and set `HALO2_PORT_SHAPES_WHY=1`. Each draw that had to make its own shader
gets a line "shape at a draw". "Not on the list" in it means that [the list](shapes.md) has no such
shape. No card is needed: `port/speed/run.py --graphics quiet`
[stands in for one](../../speed/docs/measuring.md#one-run) that gets the whole list, and the game
runs at its full pace.

## One frame in N drawn

`HALO2_PORT_DRAW_FRAMES=5` draws one frame in five. `HALO2_PORT_DRAW_FRAMES=0.5s`
asks for one every half second. The default is every frame. The first frame and
any frame named by `HALO2_PORT_FRAME_NUMBER` are always drawn.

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

An even N becomes N + 1, since the game tells its two buffers apart by its frame
count's parity. A visibility test in a frame left out is answered with the last
count known for its slot, and the water's with one pixel where that is 0, because
that answer decides whether the water is drawn at all.

# Measuring, and frames left out

What the graphics device can write down of a run, and how a run that nobody watches gets further.

## Pictures and measurements of a run

| Want | Set |
| --- | --- |
| a picture of the newest frame, with notes beside it | `HALO2_PORT_FRAME_FILE`: a 32-bit bitmap, and the notes under the same name and `.txt`; `HALO2_PORT_FRAME_NUMBER` for one frame alone, counted from 1 |
| every frame's time by parts, waits, draws, passes, copies | `HALO2_PORT_GRAPHICS_TIMES` |
| what the game set and the device did not carry out | `HALO2_PORT_PASSED_OVER` |
| the software path's draws by shape, the visibility tests, the words in the push buffer | `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` |
| both paths drawing everything, and each frame compared | `HALO2_PORT_GRAPHICS_CHECK=1` with Vulkan |

[Settings](../../docs/settings.md) has the values of each. 

**On the whole game**, run with `HALO2_PORT_GRAPHICS_CHECK=1`, the notes beside the frame
file count the frames, depth buffers and swizzled targets compared and those that differ.
None should; only with the card's own blend are pixels a step apart.

## One frame in N drawn

A long run nobody watches can leave most of its frames undrawn
(`HALO2_PORT_DRAW_FRAMES`). The game runs at its own pace; the device passes over
a left-out frame's draws and clears before any vertex is run. What still happens:

- draws into swizzled targets, and into targets no recent drawn frame drew into,
  as their pixels may be read later. A target asked for in frame after frame is
  one the game draws anew before it reads it, so only the first of a row makes it;
- the vertices of a program that writes constants, which later draws may read;
- the window's messages.

An even N becomes N + 1, since the game tells its two buffers apart by its frame
count's parity. A visibility test in a frame left out is answered with the last
count known for its slot, and the water's with one pixel where that is 0, because
that answer decides whether the water is drawn at all.

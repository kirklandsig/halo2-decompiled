# Depth fading

`depth_ramp_set_pixel_shader` divides both distances by the camera's far distance. The mode
limits the reciprocal of the span and selects which adjustments are available.

| Mode | Use | Maximum reciprocal | Small range scaling | Negative start offset |
| --- | --- | --- | --- | --- |
| 0 | Sprites | 512 | Yes | Yes |
| 1 | Layered fog | 64 | No | Yes |
| 2 | Fog sheets | 128 | Yes | No |
| 3 | Weather | 128 | No | No |

When permitted, an upper endpoint at or below 1/256 makes both endpoints scale up by 256. The
function rounds each down to a multiple of 1/65536. A positive span can disappear at this step.
The upper endpoint must still exceed the lower one.

If the reciprocal exceeds the limit in the scaled case, the function fails. For an unscaled
range that is too narrow, the flags allow widening about the centre, moving the start back
from the end or clipping. With none of those options the function fails. On success `depth_out` gives the adjusted start clamped to the near plane.

A negative start can contribute an offset between zero and one before the start resets
to zero. In modes 2 and 3 this case requires both shift and clip, and gives no offset.

[fullscreen_passes.cpp](../../src/fullscreen_passes.cpp)

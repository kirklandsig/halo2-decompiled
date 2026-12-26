# Depth fading

`depth_ramp_set_pixel_shader` maps scene depth from `low` to `high` onto a fade from
zero to one. It divides both distances by the camera's far distance. The reciprocal
of the resulting span, `1 / (high - low)`, gives the slope of the fade. The mode
limits that slope and selects which adjustments are available.

| Mode | Use | Maximum reciprocal | Small range scaling | Negative start offset |
| --- | --- | --- | --- | --- |
| 0 | Sprites | 512 | Yes | Yes |
| 1 | Layered fog | 64 | No | Yes |
| 2 | Fog sheets | 128 | Yes | No |
| 3 | Weather | 128 | No | No |

When permitted, an upper endpoint at or below 1/256 makes both endpoints scale up by 256. The
function rounds each down to a multiple of 1/65536. A positive span can disappear at this step.
The upper endpoint must still exceed the lower one.

If the slope exceeds the limit after scaling up by 256, the function fails. For an
unscaled range that is too narrow, it widens the range to give the maximum slope.
It uses the first flag set in this order. `center` keeps the midpoint fixed, `shift`
keeps the end fixed and `clip` keeps the start fixed. Without any of these flags
the function fails.

On success `depth_out`, if supplied, gives the adjusted start distance clamped to
the camera's near plane.

A negative start can contribute an offset between zero and one before the start resets
to zero. In modes 2 and 3 this case requires both shift and clip, and gives no offset.

[fullscreen_passes.cpp](../../src/fullscreen_passes.cpp)

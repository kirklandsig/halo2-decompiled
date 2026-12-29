# Depth fading

`depth_ramp_set_pixel_shader` maps scene depth from `low` to `high` onto a fade from
zero to one. Both distances start in world units. The function divides them by the
camera's far distance. The mode limits the slope of the fade and selects which
adjustments are available.

| Mode | Use | Maximum slope | Small range scaling | Negative start offset |
| --- | --- | --- | --- | --- |
| 0 | Sprites | 512 | Yes | Yes |
| 1 | Layered fog | 64 | No | Yes |
| 2 | Fog sheets | 128 | Yes | No |
| 3 | Weather | 128 | No | No |

When permitted, an upper endpoint at or below 1/256 makes both endpoints scale up by 256. The
function rounds each down to a multiple of 1/65536. A positive span can disappear at this step.
The upper endpoint must still exceed the lower one. The function then calculates
the slope as `1 / (high - low)` using the rounded endpoints.

If the slope exceeds the limit after scaling up by 256, the function fails. For an
unscaled range that is too narrow, it widens the range to give the maximum slope.
It uses the first flag set in this order. `center` keeps the midpoint fixed, `shift`
keeps the end fixed and `clip` keeps the start fixed. Without any of these flags
the function fails.

If the start is negative after these adjustments, modes 0 and 1 multiply its magnitude
by the slope and clamp the resulting offset to the range from zero to one. Modes 2
and 3 require both `shift` and `clip` and give no offset. Their callers set only
`clip`, so a negative start fails in both passes. In every successful case with a
negative start, the function resets the start to zero.

On success the function converts the adjusted start back to world units, undoing
any scaling by 256. If supplied, `depth_out` receives that distance clamped to
the camera's near plane.

[fullscreen_passes.cpp](../../src/rendering/fullscreen_passes.cpp) · [render_device.cpp](../../src/rendering/render_device.cpp)

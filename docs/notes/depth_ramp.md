# Depth fading

## Where fog comes from

In a scratch copy of [`render_player_view`](../../src/rendering/fullscreen_passes.cpp), change the last argument
of [`fog_state_compute_for_view`](../../src/rendering/fog_view_state.cpp) to `false`. This keeps the sky choice
and skips fog layers, planes, sheets and the fog limit on viewing distance. It also clears the flag
that can hide water. Weather adds separate fog banks.
In [`weather_update_and_render`](../../src/rendering/render_lights_shadows_sky.cpp), skip only the
`weather_layer_draw` loop. Keep the updates and the particle draws.

## How the fade works

`depth_ramp_set_pixel_shader` maps scene depth from `low` to `high` onto a fade from zero to one.
It divides both distances in world units by the camera's far distance. The mode sets the limits.

| Mode | Use | Maximum slope | Small range scaling | Negative start offset |
| --- | --- | --- | --- | --- |
| 0 | Sprites | 512 | Yes | Yes |
| 1 | Layered fog | 64 | No | Yes |
| 2 | Fog sheets | 128 | Yes | No |
| 3 | Weather | 128 | No | No |

In modes 0 and 2, if `high` is at most 1/256, multiply both endpoints by 256.
Round both down to multiples of 1/65536. If `high` no longer exceeds `low`, the function fails.
Otherwise the slope is `1 / (high - low)`.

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

On success the function converts the adjusted start back to world units only for
`depth_out`, undoing any scaling by 256. If supplied, `depth_out` receives that distance clamped to
the camera's near plane.

[fullscreen_passes.cpp](../../src/rendering/fullscreen_passes.cpp) · [render_device.cpp](../../src/rendering/render_device.cpp)

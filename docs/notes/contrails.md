# Contrail ribbons

A contrail ribbon is a strip of textured triangles. `contrail_queue_ribbon` queues it only
if the contrail definition names a bitmap and the texture request succeeds. The draw
callback `contrail_set_draw_state` passes the shader at offset `0x3c` in the contrail
definition to `contrail_set_shader` with all call flags clear.

The following offsets are relative to the start of the shader. `contrail_set_shader`
returns immediately unless the short `mode` at `0x24` equals 1. It requests the bitmap
at texture stage 0 and sets the blend mode from `blend_mode` at `0x2a`.

In `sampler_flags` at `0x2e`, bit 1 clamps the texture coordinate U along the ribbon and
bit 2 clamps V across it. Each coordinate wraps when its bit is clear. Bit 0 selects point
filtering when set and linear filtering when clear. This applies to magnification,
minification and filtering between texture resolutions.

Mask 2 in `combiner_flags` at `0x28` requests extra pixel shader stages, called combiners,
to give the ribbon a bright core.

The transform starts as the identity. Call flag `0x20` fills its rows from the columns of the
frame rotation and adds the camera position. The device receives three vertex shader constants
starting at 78.

The bright core takes three initial color (RGB) stages instead of one. Call flag 4 skips
the next stage, which fades the ribbon using the vertex opacity (alpha). Otherwise blend
mode 0 sets alpha. Modes 1 and 5 share an RGB operation, mode 2 has its own and modes 3,
4 and 6 share another. Mode 7 sets both outputs. With flag 4 clear, the stage count
advances even when no case matches.

[render_device.cpp](../../src/rendering/render_device.cpp) · [contrail_rendering.cpp](../../src/effects/contrail_rendering.cpp)

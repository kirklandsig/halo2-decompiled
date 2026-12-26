# Contrail ribbons

`contrail_set_shader` returns immediately unless the short at `0x24` equals 1. It binds the
bitmap at stage 0 and reads the blend mode at `0x2a`. For ribbons `contrail_set_draw_state`
passes the shader at tag offset `0x3c` with all call flags clear.

In `sampler_flags` at `0x2e`, bit 1 clamps U and bit 2 clamps V. Each coordinate wraps
when its bit is clear. Bit 0 selects point filtering (1) instead of linear filtering (2)
for magnification, minification and mip filtering. Mask 2 in `combiner_flags` at `0x28`
requests extra combiners for a bright core.

The transform starts as the identity. Call flag `0x20` fills its rows from the columns of the
frame rotation and adds the camera position. The device receives three vertex shader constants
starting at 78.

The extra combiners give three initial RGB stages instead of one. Call flag 4 skips the
additional stage. Otherwise blend mode 0 sets alpha, modes 1 and 5 share an RGB operation,
mode 2 has its own and modes 3, 4 and 6 share another. Mode 7 sets both outputs. The
count advances even when no case matches.

[render_device.cpp](../../src/render_device.cpp) · [contrail_rendering.cpp](../../src/contrail_rendering.cpp)

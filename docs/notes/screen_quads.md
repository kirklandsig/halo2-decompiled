# Screen rectangles

For a [tint over the finished frame](../../port/graphics/docs/device.md#tinting-the-finished-frame),
follow the port's brightness curve. The rectangles here are individual interface draws.

`interface_quad_draw` draws a rectangle on the screen with up to three bitmaps.
It returns immediately unless the frame is in screen mode (mode 0). It takes four
vertices and an `s_interface_quad_request` of `0x98` bytes.

| Offset | Use |
| --- | --- |
| `0x04` | Optional pixel offset. Multiply x by 2 over width and y by -2 over height |
| `0x0c` | Up to three bitmap pointers. Binding stops at the first null |
| `0x18`, `0x1c` | Wrap or clamp each bitmap and supply a pair of texture coordinates by pointer |
| `0x58`, `0x70` | Color for each bitmap and a constant color |
| `0x84` | Alpha pointers for the textured path. A missing alpha defaults to 1 |
| `0x94`, `0x96` | Blend mode and point sampling |

The request's first four bytes form a union of `flags`, `signed_flags` and `blend_constants`.
The draw uses `blend_constants` as an optional pointer to `s_quad_blend_constants`.
This record supplies four colors and a blend color at `0x14`. It overrides the
requested blend mode.

For shader stage 0 the draw copies the red, green and blue bytes of `colors[1]` at record
offset 4. It packs `1 / max(1, 8 * alpha_scale)` into the alpha byte of the copy.
The field `alpha_scale` is at `0x18`. Stage 1 uses `colors[1]` unchanged.

Without a record the first bitmap selects the textured path. With neither, the draw uploads
the existing pixel shader definition.

The texture cache and texture creation share `g_texture_hardware_format_table`. Row 0 holds
swizzled formats, which interleave the bits of the column and row to locate a pixel.
Row 1 holds linear formats, which store one row after another. Each row of the table
has 24 entries. A value of -1 marks an unsupported combination of format and layout.

When building a texture for a cached bitmap resolution, the cache selects row 1 if bitmap flag `0x10`
is set and row 0 otherwise. For shared pixel data it always selects row 0. In either case,
bitmap flag `0x20` overrides entries 10 and 11 with `0x33` in row 0 or `0x36` in row 1.

The draw selects vertex format 36. `screen_quad_fill_vertices` copies four vertices of 20 bytes
each from its third argument into its first. It ignores the middle argument and returns true.

[interface_rectangle.h](../../include/menus_and_screens/interface_rectangle.h) · [render_device.cpp](../../src/rendering/render_device.cpp) · [quad_vertex_copy.cpp](../../src/rendering/quad_vertex_copy.cpp) · [color_packing.cpp](../../src/base/math/color_packing.cpp) · [texture_creation.cpp](../../src/rendering/texture_creation.cpp) · [texture_cache_bitmaps.cpp](../../src/rendering/texture_cache_bitmaps.cpp)

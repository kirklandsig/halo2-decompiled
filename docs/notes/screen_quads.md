# Screen rectangles

`interface_quad_draw` returns immediately outside frame mode 0. Its two inputs are a request and
four vertices. The request occupies `0x98` bytes.

| Offset | Use |
| --- | --- |
| `0x04` | Optional pixel offset. Multiply x by 2 over width and y by -2 over height |
| `0x0c` | Up to three bitmap pointers. Binding stops at the first null |
| `0x18`, `0x1c` | Wrapping choices and coordinate pointers |
| `0x58`, `0x70` | Stage colours and constant colour |
| `0x84` | Alpha pointers. A missing alpha defaults to 1 |
| `0x94`, `0x96` | Blend mode and point sampling |

The request's first four bytes form a union of `flags`, `signed_flags` and `blend_constants`.
The draw uses `blend_constants` as an optional pointer to `s_quad_blend_constants`.
This record supplies four colours and a blend colour at `0x14`. It overrides the
requested blend mode.

For shader stage 0 the draw replaces the alpha of `colors[1]` at record offset 4 with
`1 / max(1, 8 * alpha_scale)`. The field `alpha_scale` is at `0x18`. Stage 1 uses
`colors[1]` unchanged.

Without a record the first bitmap selects the textured path. With neither, the draw uploads
the existing pixel shader definition.

The texture cache and texture creation share `g_texture_hardware_format_table`. Row 0 holds
tiled formats and row 1 linear formats. Each has 24 entries. A value of -1 marks an
unsupported format. With bitmap flag `0x20` the cache maps formats 10 and 11 to `0x33` for
tiled textures or `0x36` for linear ones.

The draw selects vertex format 36. `screen_quad_fill_vertices` copies four vertices of 20 bytes
each from its third argument into its first. It ignores the middle argument and returns true.

[interface_rectangle.h](../../include/interface_rectangle.h) · [render_device.cpp](../../src/render_device.cpp) · [quad_vertex_copy.cpp](../../src/quad_vertex_copy.cpp) · [color_packing.cpp](../../src/color_packing.cpp) · [texture_creation.cpp](../../src/texture_creation.cpp) · [texture_cache_bitmaps.cpp](../../src/texture_cache_bitmaps.cpp)

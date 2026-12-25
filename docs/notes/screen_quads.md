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

The first word has two readings. The header calls it `flags`. This draw treats it as an optional
record pointer. With a record the shader takes a colour from offset 4 and packs alpha from the
reciprocal of the larger of 1 and eight times the value at `0x18` in that record. Without a
record the first bitmap selects the textured path. With neither, the draw uses four colours.

The texture cache and texture creation use the same `g_texture_hardware_format_table`. Row 0
holds tiled formats and row 1 linear formats. Each has 24 entries. A value of -1 marks an
unsupported format. The values were independently read from the pinned retail
executable, not from SDK source or external symbol data.

The draw selects vertex format 36. `screen_quad_fill_vertices` copies four vertices of 20 bytes
each from its third argument into its first. It ignores the middle argument and returns true.

[interface_rectangle.h](../../include/interface_rectangle.h) · [render_device.cpp](../../src/render_device.cpp) · [quad_vertex_copy.cpp](../../src/quad_vertex_copy.cpp) · [color_packing.cpp](../../src/color_packing.cpp) · [texture_creation.cpp](../../src/texture_creation.cpp) · [texture_cache_bitmaps.cpp](../../src/texture_cache_bitmaps.cpp)

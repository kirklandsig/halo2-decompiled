# Light and colour at a surface

`object_lighting_sample_environment` checks the loaded section against the baked lighting
data. Missing or mismatched data leaves the query untouched and returns 1.

Either the object or its definition can ask for several rays. `surface_lighting_trace_rays`
normally traces 10 units down. Mask 1 selects five rays and takes priority over mask 4, which
selects a supplied direction.

| Ray status | Meaning | Try another ray in this pass |
| --- | --- | --- |
| 0 | Sample ready | No |
| 1 | Data unavailable | No |
| 2 | No usable sample | Yes |
| 3 | Lower resolution texture sampled | No |

Ray statuses 1, 2 and 3 all count as failure for `object_lighting_sample_environment`.
If the five-ray pass fails, it retries with one ray 10 units down. Even a successful
retry leaves the return value at 0 unless sky sampling succeeds.

Only flying bipeds, flying creatures and vehicle types 3 and 5 can try sky sampling.
A final ray status of 3 rules it out.

Sky sampling combines light directions and weights colours by power. It casts a 100-unit
ray towards the light. Unless the ray hits a surface with no material, the game uses the
sky's ambient colour. It also uses that colour when the sky has no lights.

## Reading a triangle

Structure triangles can supply baked vertex colours or lightmap coordinates. A vertex colour
occupies four bytes in block type `0x2e` and three otherwise. Lightmap interpolation starts
looking at the fourth block. With fewer blocks it leaves the coordinates alone. Base texture
coordinates clamp to the range from -1000 to 1000.

Object triangles combine mesh colour with transferred light. Each transfer sample holds
a block index and four weights. All five values are 16 bits each for vertex layout
`0x39` and floats otherwise. Mesh colour alone can fill the query while its status stays 2.

`lightmap_sample_bitmap` uses a palette for format `0x12`. A missing bitmap tag leaves the
output untouched. A failed sample with a tag gives black. Both can return 1. The separate
`lightmap_get_collision_color` always returns false, so [decal creation](decals.md) ignores even
a colour it writes.

[object_surface_lighting.cpp](../../src/object_surface_lighting.cpp) · [decal_quad_creation.cpp](../../src/decal_quad_creation.cpp)

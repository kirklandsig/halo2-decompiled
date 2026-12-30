# Light and color at a surface

For the path from a visible model to the display, see [how a frame is drawn](../../port/graphics/README.md#how-a-frame-is-drawn).

`object_lighting_sample_environment` samples the light at the center of the object's
bounds. It needs a loaded section and baked lighting data with a bitmap tag and a matching
section checksum. If any check fails, the function returns 1 without writing a sample.
Otherwise 1 means success and 0 means failure. Each ray has its own status code.

Either the object or its definition can ask for several rays. `surface_lighting_trace_rays`
normally traces 10 units down. Mask 1 selects five rays in order, 10 units along negative X,
positive X, negative Y and positive Y, then 40 units down. It takes priority over mask 4,
which selects a supplied direction. Each ray starts one thousandth of its length behind
the sample point.

| Ray status | Meaning | Try another ray in this pass |
| --- | --- | --- |
| 0 | Sample taken or surface skips lightmapping | No |
| 1 | Data unavailable | No |
| 2 | No surface or its geometry is not loaded | Yes |
| 3 | Lower resolution texture sampled | No |

With `hits_objects` clear, rays can hit level geometry, scenery and machines.
With it set, they can hit level geometry and any kind of object with the models needed
for lighting.
For a surface that skips lightmapping, status 0 gives a gray sample with a downward
direction if `hits_objects` is true. Otherwise the sample stays untouched.

Ray statuses 1, 2 and 3 all count as failure for `object_lighting_sample_environment`.
If the five-ray pass fails, it retries with one ray 10 units down. Even a successful
retry leaves the return value at 0 unless sky sampling succeeds.

After the first pass fails, only flying bipeds (physics mode 2), flying creatures
(bit 4 of their physics flags) and vehicles that hover or fly (types 3 and 5)
can try the sky. A final ray status of 3
rules it out. A successful retry still allows the sky to replace the surface sample.

`object_lighting_sample_sky` needs an active view whose sky has a model. It adds the directions
of lights with power entries, using the first entry of each light for color and power.
Light 0 supplies the initial color and power if it has an entry. Otherwise both start at
zero. For each later light with positive power, the game blends toward its color by
`1 - accumulated power / light power / (light index + 2)`, clamped to the range 0 to 1.
It then adds that light's power to the total.

With lights present, the game normalizes the sum of their directions and scales it to
cast a 100-unit ray. It keeps the blended color only if the ray hits a surface whose
`bsp_material_index` is `NONE`. Otherwise it uses the sky's ambient color. With no
lights it uses the ambient color without tracing a ray.

## Reading a triangle

A structure instance can request baked vertex colors. Each color occupies four bytes
in vertex layout `0x2e` and three otherwise. Other structure triangles use coordinates
in a lightmap bitmap.

`lightmap_interpolate_uv` looks for lightmap coordinates starting at the fourth vertex
stream. With fewer streams it leaves the coordinates alone. If it finds no matching
layout, it reads the last stream as pairs of floats. `surface_interpolate_base_uv`
reads the base texture coordinates from the second stream and limits each coordinate
to the range from -1000 to 1000.

Object triangles can use light baked into the mesh and light calculated for the object
this frame. Each vertex's light transfer sample holds a block index and four weights.
All five values are 16 bits each for vertex layout `0x39` and floats otherwise.

When both sources have brightness above 0.0001, the game adds their colors and weights
their directions by brightness. If only one source is above the threshold, the game
uses that one. If both are at or below it, the mesh wins. If only one source is
available, the game uses it regardless of brightness.

A successful light transfer gives status 0 and a failed one status 1. After a failure,
mesh color and the direction of the baked light can still fill the sample.
A model without transfer data never gets this far. If the ray hits such an object,
[`lightmap_trace_triangle`](../../src/rendering/structures.cpp) tries again against
level geometry alone. Scenery excluded by its lightmap policy gets no such retry.

`lightmap_sample_bitmap` uses a palette for format `0x12`. A missing bitmap tag leaves the
output untouched. A failed sample with a tag gives black. Both return 1.

For decals drawn before or after the lights, `decal_create_from_polygons` calls
`lightmap_get_collision_color`. It always returns false, so the decal's vertex luminance
stays at 1 even when the function writes a color. See also [decal placement](decals.md).

[object_surface_lighting.cpp](../../src/rendering/object_surface_lighting.cpp) · [decal_quad_creation.cpp](../../src/effects/decal_quad_creation.cpp)

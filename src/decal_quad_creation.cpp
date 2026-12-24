// @flags /O2 /Ob1 /arch:SSE /Gr
/* Each projected decal gets a record for its color, lifetime and fade time.
   The vertex cache holds its clipped polygons as quads. */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory.h"
#include "normalize3d.h"
#include <string.h>

/* The start of the collision result gives the decal position and cluster. */
struct s_cluster_query
{
    byte unknown00[8];
    point3f point;
    byte unknown14[0xc];
    short cluster_index;
};
struct s_decal_projected_vertex
{
    point3f position;
    real texture_u;
    real texture_v;
};

/* The polygons share one vertex array. Each size gives the number of consecutive vertices to use. */
struct s_decal_projected_polygons
{
    s_decal_projected_vertex vertices[1024];
    short vertex_count;
    short polygon_sizes[1024];
    short face_count;
};

/* The cache stores u, v and luminance in 32 bits packed by vector3d_pack. */
struct s_decal_quad_vertex
{
    point3f position;
    dword uv_and_luminance;
};

/* When reuse is set, the next decal in the chain uses the same random fractions. */
struct s_decal_chain_fractions
{
    bool reuse;
    byte field_1[7];
    real color_fraction;
    real lifetime_fraction;
    real fade_time_fraction;
};
struct s_decal_projection_settings
{
    byte field_0[0x8c];
    real_bounds orientation_bounds[3];
    byte field_a4[0xec - 0xa4];
    real texture_u_min;
    real texture_u_max;
    real texture_v_min;
    real texture_v_max;
    byte field_fc[4];
    byte bitmap_index;
};
struct s_decal_block_request
{
    long bytes;
    long type;
};
union s_decal_vertex_attributes
{
    color3f color;
    vector3f uv_and_luminance;
};
real vector3f_normalize_get_length(vector3f *vector);
void *decal_vertex_cache_get_vertices(long block_index);
bool __stdcall lightmap_get_collision_color(s_cluster_query const *query, color3f *color);
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
dword __cdecl pack_color3f(color3f const *color);
long decal_create(long definition_index, long first_index, short cluster_index, short decal_type, bool permanent);
void __stdcall decal_spread_to_clusters(s_cluster_query const *query, real radius_squared, long decal_index);
dword vector3d_pack(vector3f const *vector);

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

__forceinline real decal_random_fraction(void)
{
    g_random_seeds->seed = g_random_seeds->seed * 0x19660d + 0x3c6ef35f;
    return (real)(g_random_seeds->seed >> 16) * 1.5259021893143654e-05f;
}

// Transforms a point in place from the instance's local coordinates to world space.
__forceinline void decal_transform_point(transform4x3f const *transform, point3f *point)
{
    real scaled_x = point->x;
    real scaled_y = point->y;
    real scaled_z = point->z;
    real sum;
    if (transform->scale != 1.0f)
    {
        scaled_x *= transform->scale;
        scaled_y *= transform->scale;
        scaled_z *= transform->scale;
    }
    sum = transform->up.i * scaled_z;
    sum += scaled_y * transform->left.i;
    sum += (transform->forward.i * scaled_x);
    point->x = (sum + transform->position.x);
    sum = transform->forward.j * scaled_x;
    sum += transform->up.j * scaled_z;
    sum += (transform->left.j * scaled_y);
    point->y = (sum + transform->position.y);
    sum = (transform->forward.k * scaled_x);
    sum += transform->up.k * scaled_z;
    sum += transform->left.k * scaled_y;
    point->z = sum + transform->position.z;
}

#pragma inline_depth(1)
// Each polygon forms a fan of quads. The optional transform takes instance vertices into world space.
// The decal spreads to the clusters it reaches. The result is the next tag in the chain or NONE
// if creation fails or the chain ends.
// @retail 0x180d80
long __stdcall decal_create_from_polygons(s_decal_projection_settings const *preparation, transform4x3f const *transform, long tag_index, s_cluster_query const *placement, bool is_permanent, s_decal_projected_polygons const *polygons, s_decal_chain_fractions *state)
{
    s_decal_quad_vertex packed_vertices[1024];
    if (polygons->face_count <= 0 || polygons->vertex_count <= 0 || placement->cluster_index == NONE) return NONE;
    {
        byte const *definition = g_tag_instances[tag_index & 0xffff].bytes;
        vector3f surface_offset = {0.0f, 0.0f, 0.0f};
        long quad_total = 0;
        // If the normals of its parts do not differ much, the whole decal is moved 1/256 off the surface.
        if (preparation->orientation_bounds[0].hi - preparation->orientation_bounds[0].lo <= 0.5f &&
            preparation->orientation_bounds[1].hi - preparation->orientation_bounds[1].lo <= 0.5f &&
            preparation->orientation_bounds[2].hi - preparation->orientation_bounds[2].lo <= 0.5f)
        {
            for (long axis = 0; axis < 3; ++axis)
                surface_offset.n[axis] = preparation->orientation_bounds[axis].hi + preparation->orientation_bounds[axis].lo;
            vector3f_normalize_get_length(&surface_offset);
            vector3f_scale(&surface_offset, 0.00390625f, &surface_offset);
        }
        for (short strip_index = 0; strip_index < polygons->face_count; strip_index++)
            quad_total += (polygons->polygon_sizes[strip_index] - 1) / 2;
        // Written this way to match the original's code.
        s_decal_block_request const request = {(short)quad_total * sizeof(s_decal_quad_vertex[4]), 1};
        long block_index = physical_memory_allocator_reserve((s_physical_object *)g_decal_vertex_cache, request.bytes, request.type);
        if (block_index != NONE)
        {
            long decal_index = decal_create(block_index, NONE, placement->cluster_index, *(short *)(definition + 4), is_permanent);
            if (decal_index != NONE)
            {
                byte *decal = g_decals->data + (decal_index & 0xffff) * 0x40;
                s_decal_quad_vertex *quad_vertices = (s_decal_quad_vertex *)decal_vertex_cache_get_vertices(block_index);
                if (quad_vertices)
                {
                    real radius_squared = 0.0f;
                    real luminance = 1.0f;
                    s_decal_vertex_attributes attributes;
                    // lightmap_get_collision_color always returns false, so the luminance stays 1.
                    if ((*(short *)(definition + 4) == 0 || *(short *)(definition + 4) == 1) && lightmap_get_collision_color(placement, &attributes.color))
                        luminance = attributes.color.red * 0.29899999499320984f + attributes.color.blue * 0.11400000005960464f + attributes.color.green * 0.5870000123977661f;
                    short point_index = 0;
                    if (point_index < polygons->vertex_count)
                    {
                        attributes.uv_and_luminance.k = luminance;
                        for (; point_index < polygons->vertex_count; point_index++)
                        {
                            s_decal_projected_vertex const *source_vertex = &polygons->vertices[point_index];
                            attributes.uv_and_luminance.i = PIN((preparation->texture_u_max - preparation->texture_u_min) * source_vertex->texture_u + preparation->texture_u_min, 0.0f, 1.0f);
                            attributes.uv_and_luminance.j = PIN((preparation->texture_v_max - preparation->texture_v_min) * source_vertex->texture_v + preparation->texture_v_min, 0.0f, 1.0f);
                            packed_vertices[point_index].uv_and_luminance = vector3d_pack(&attributes.uv_and_luminance);
                            packed_vertices[point_index].position.x = source_vertex->position.x + surface_offset.i;
                            packed_vertices[point_index].position.y = source_vertex->position.y + surface_offset.j;
                            packed_vertices[point_index].position.z = source_vertex->position.z + surface_offset.k;
                            real offset_x = packed_vertices[point_index].position.x - placement->point.x;
                            // The cluster radius uses distances before the optional world transform.
                            real vertex_span = packed_vertices[point_index].position.y - placement->point.y;
                            real vertex_offset = packed_vertices[point_index].position.z - placement->point.z;
                            real distance_squared = vertex_offset * vertex_offset + vertex_span * vertex_span + offset_x * offset_x;
                            if (point_index == 0) radius_squared = distance_squared;
                            else if (distance_squared > radius_squared) radius_squared = distance_squared;
                        }
                    }
                    *(point3f *)(decal + 0xc) = placement->point;
                    *(long *)(decal + 0x18) = g_game_time_globals->game_time;
                    decal[0x29] = preparation->bitmap_index;
                    if (!state->reuse)
                    {
                        state->lifetime_fraction = decal_random_fraction();
                        state->fade_time_fraction = decal_random_fraction();
                    }
                    *(real *)(decal + 0x1c) = (*(real *)(definition + 0x38) - *(real *)(definition + 0x34)) * state->lifetime_fraction + *(real *)(definition + 0x34);
                    *(real *)(decal + 0x20) = (*(real *)(definition + 0x40) - *(real *)(definition + 0x3c)) * state->fade_time_fraction + *(real *)(definition + 0x3c);
                    *(short *)(decal + 0x2a) = (short)quad_total;
                    *(long *)(decal + 0x2c) = tag_index;
                    if (!state->reuse) state->color_fraction = decal_random_fraction();
                    color_interpolate(&attributes.color, (color3f *)(definition + 0x1c), (color3f *)(definition + 0x28), ((dword)definition[0] >> 1) & 3, state->color_fraction);
                    *(dword *)(decal + 0x24) = pack_color3f(&attributes.color);
                    decal[0x27] = 0xff;
                    point_index = 0;
                    for (short polygon_index = 0; polygon_index < polygons->face_count; polygon_index++)
                    {
                        short vertex_span = polygons->polygon_sizes[polygon_index];
                        // The span counts polygon vertices. The offset selects each quad's second vertex.
                        // A final triangle repeats the first vertex to fill the quad.
                        for (short vertex_offset = 1; vertex_offset + 1 < vertex_span; vertex_offset += 2)
                        {
                            quad_vertices[0] = packed_vertices[point_index];
                            quad_vertices[1] = packed_vertices[point_index + vertex_offset];
                            quad_vertices[2] = packed_vertices[point_index + vertex_offset + 1];
                            quad_vertices[3] = packed_vertices[vertex_offset + 2 >= vertex_span ? point_index : point_index + vertex_offset + 2];
                            if (transform)
                            {
                                decal_transform_point(transform, &quad_vertices[0].position);
                                decal_transform_point(transform, &quad_vertices[1].position);
                                decal_transform_point(transform, &quad_vertices[2].position);
                                decal_transform_point(transform, &quad_vertices[3].position);
                            }
                            quad_vertices += 4;
                        }
                        point_index += vertex_span;
                    }
                    state->reuse = (definition[0] & 1) != 0;
                    long next_tag_index = *(long *)(definition + 0xc);
                    decal_spread_to_clusters(placement, radius_squared, decal_index);
                    return next_tag_index;
                }
            }
            ((s_physical_object *)g_decal_vertex_cache)->block_delete(block_index);
        }
    }
    return NONE;
}
#pragma inline_depth(255)

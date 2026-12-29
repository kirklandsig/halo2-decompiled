// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finishes placing a decal. decal_create_from_polygons records its color, lifetime and fade time,
   puts its polygons in the vertex cache as quads and links the decal to the regions of the level it covers. */

#include "base_definitions.h"
#include "globals.h"
#include "tag_links.h"
#include "layout_checks.h"
#include "physical_memory.h"
#include "normalize3d.h"
#include <string.h>
#include "decal_quad_creation.h"
#include "vector_magnitudes.h"
#include "render_visibility_lists.h"
#include "object_surface_lighting.h"
#include "color_interpolation.h"
#include "color_packing.h"
#include "decal_records.h"
#include "decal_cluster_spread.h"
#include "collision_result.h"
#include "value_limits.h"

// To make room, the vertex cache can free only blocks older than protected_frames cache frames.
struct s_decal_block_request
{
	long bytes;
	long protected_frames;
};

/* The same storage holds the sampled lightmap color, then each vertex's texture coordinates and luminance,
   then the decal's own color. */
union s_decal_vertex_attributes
{
	color3f color;
	vector3f uv_and_luminance;
};

#define k_decal_maximum_normal_component_span 0.5f
#define k_decal_random_fraction_scale 1.5259021893143654e-05f

// Advances local_seed and divides its upper 16 bits by 65535. Both 0 and 1 are possible.
__forceinline real decal_random_fraction(void)
{
	g_random_seeds->local_seed = g_random_seeds->local_seed * k_random_multiplier + k_random_increment;
	return (real)(g_random_seeds->local_seed >> (long)k_random_result_shift) * k_decal_random_fraction_scale;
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
// Builds a decal from polygon fans and returns the next decal tag, or NONE on failure or at the end of the chain.
// Each fan becomes a set of quads. The decal links to each region of the level (cluster) it reaches.
// An optional transform takes vertices from an instance's local coordinates into the world.
// Running out of records for cluster copies stops the spread but leaves the next tag intact.
// @retail 0x180d80
long __stdcall decal_create_from_polygons(s_decal_preparation const *preparation, transform4x3f const *transform, long tag_index,
	s_collision_test_result const *placement, bool is_permanent, s_decal_clipped_polygons const *polygons,
	s_decal_chain_state *state)
{
	s_decal_quad_vertex packed_vertices[k_decal_vertex_limit];
	if (polygons->polygon_count <= 0 || polygons->vertex_count <= 0 || placement->end_location.cluster_index == NONE)
		return NONE;
	{
		s_decal_tag_settings const *definition = (s_decal_tag_settings const *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		vector3f surface_offset = {0.0f, 0.0f, 0.0f};
		long quad_total = 0;
		// Placement turns copies of the projection rectangle over edges. If the normals of the original
		// and its copies vary little in each component, offset every vertex in the direction given by
		// the midpoint of each component's range.
		// Clipping has already offset the surviving corners of the original rectangle.
		if (preparation->projection.orientation_bounds[0].hi - preparation->projection.orientation_bounds[0].lo <=
				k_decal_maximum_normal_component_span &&
			preparation->projection.orientation_bounds[1].hi - preparation->projection.orientation_bounds[1].lo <=
				k_decal_maximum_normal_component_span &&
			preparation->projection.orientation_bounds[2].hi - preparation->projection.orientation_bounds[2].lo <=
				k_decal_maximum_normal_component_span)
		{
			for (long axis = 0; axis < k_decal_normal_component_count; ++axis)
				surface_offset.n[axis] = preparation->projection.orientation_bounds[axis].hi + preparation->projection.orientation_bounds[axis].lo;
			vector3f_normalize_get_length(&surface_offset);
			vector3f_scale(&surface_offset, k_decal_surface_offset, &surface_offset);
		}

		// Each quad covers two triangles of the fan, except for a possible last triangle on its own.
		for (short polygon_to_count = 0; polygon_to_count < polygons->polygon_count; polygon_to_count++)
			quad_total += (polygons->polygon_sizes[polygon_to_count] - 1) / 2;
		s_decal_block_request const request = {(short)quad_total * sizeof(s_decal_quad_vertex[k_decal_quad_corner_count]), 1};
		long block_index = physical_memory_allocator_reserve((s_page_cache_allocator *)g_decal_vertex_cache,
			request.bytes, request.protected_frames);
		if (block_index != NONE)
		{
			long decal_index = decal_create(block_index, NONE, placement->end_location.cluster_index, definition->layer, is_permanent);
			if (decal_index != NONE)
			{
				s_decal_datum *decal = (s_decal_datum *)(g_decals->data + (decal_index & k_record_pool_index_mask) * sizeof(s_decal_datum));
				s_decal_quad_vertex *quad_vertices = (s_decal_quad_vertex *)decal_vertex_cache_get_vertices(block_index);
				if (quad_vertices)
				{
					real radius_squared = 0.0f;
					real luminance = 1.0f;
					s_decal_vertex_attributes attributes;
					// The vertices. lightmap_get_collision_color always returns false, so the luminance stays 1.
					if ((definition->layer == _decal_layer_before_lights || definition->layer == _decal_layer_after_lights) &&
						lightmap_get_collision_color(placement, &attributes.color))
						luminance = attributes.color.red * 0.299f + attributes.color.blue * 0.114f +
							attributes.color.green * 0.587f;
					short point_index = 0;
					if (point_index < polygons->vertex_count)
					{
						attributes.uv_and_luminance.k = luminance;
						for (; point_index < polygons->vertex_count; point_index++)
						{
							s_decal_clipped_vertex const *source_vertex = &polygons->vertices[point_index];
							attributes.uv_and_luminance.i = PIN((preparation->texture_bounds.x1 - preparation->texture_bounds.x0) *
								source_vertex->texture.x + preparation->texture_bounds.x0, 0.0f, 1.0f);
							attributes.uv_and_luminance.j = PIN((preparation->texture_bounds.y1 - preparation->texture_bounds.y0) *
								source_vertex->texture.y + preparation->texture_bounds.y0, 0.0f, 1.0f);
							packed_vertices[point_index].uv_and_luminance = vector3d_pack(&attributes.uv_and_luminance);
							packed_vertices[point_index].position.x = source_vertex->position.x + surface_offset.i;
							packed_vertices[point_index].position.y = source_vertex->position.y + surface_offset.j;
							packed_vertices[point_index].position.z = source_vertex->position.z + surface_offset.k;

							// The cluster radius uses distances before the optional world transform.
							real offset_x = packed_vertices[point_index].position.x - placement->point.x;
							real offset_y = packed_vertices[point_index].position.y - placement->point.y;
							real offset_z = packed_vertices[point_index].position.z - placement->point.z;
							real distance_squared = offset_z * offset_z + offset_y * offset_y + offset_x * offset_x;
							if (point_index == 0)
								radius_squared = distance_squared;
							else if (distance_squared > radius_squared)
								radius_squared = distance_squared;
						}
					}
					// The rest of the record
					decal->position = placement->point;
					decal->creation_time = g_game_time_globals->game_time;
					decal->bitmap_index = preparation->bitmap_index_low;
					if (!state->reuse)
					{
						state->lifetime_fraction = decal_random_fraction();
						state->fade_time_fraction = decal_random_fraction();
					}
					decal->lifetime = (definition->lifetime_upper - definition->lifetime_lower) * state->lifetime_fraction + definition->lifetime_lower;
					decal->fade_time = (definition->fade_time_upper - definition->fade_time_lower) * state->fade_time_fraction + definition->fade_time_lower;
					decal->quad_count = (short)quad_total;
					decal->tag_index = tag_index;
					if (!state->reuse)
						state->color_fraction = decal_random_fraction();
					// Byte addressing keeps the compiler from widening the load of low_flags.
					color_interpolate(&attributes.color, &definition->color_from, &definition->color_to,
						((dword)((byte const *)definition)[(long)offsetof(s_decal_tag_settings, low_flags)] >>
							_decal_color_interpolation_bit) & k_decal_color_interpolation_mask, state->color_fraction);
					decal->color = pack_color3f(&attributes.color);
					decal->alpha = k_pixel32_alpha_opaque;
					// The quads
					point_index = 0;
					for (short polygon_index = 0; polygon_index < polygons->polygon_count; polygon_index++)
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
							quad_vertices += k_decal_quad_corner_count;
						}
						point_index += vertex_span;
					}
					state->reuse = (definition->low_flags & k_decal_chain_shares_choices_flag) != 0;
					long next_tag_index = definition->next_tag_index;
					decal_spread_to_clusters(placement, radius_squared, decal_index);
					return next_tag_index;
				}
			}
			((s_page_cache_allocator *)g_decal_vertex_cache)->block_delete(block_index);
		}
	}
	return NONE;
}
#pragma inline_depth(255)

// @flags /O2 /arch:SSE /Gr
/* Builds the renderer's list of visible geometry in g_material_records_storage.visible_geometry_entries.
   An entry is a cluster or a geometry instance of the level, or a section of an object's model. */

#include "material_records_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include "render_view_records.h"
#include "floor_to_long.h"
#include "visible_geometry_add.h"
#include "visibility_query.h"
#include "shader_pass_parameters.h"
#include "render_light_setup.h"
#include "render_visibility_lists.h"
#include "structure_geometry.h"
#include "shader_external_vector.h"

#define k_visible_weight_per_pixel 0.25f
#define k_visible_byte_scale 256.0f
enum { k_visible_byte_max = 255 };

extern byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

// The section lookup stays out of line to match the original's code.
// With load set it also requests the geometry from the cache.
__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);

// Adds a model section, cluster or geometry instance and returns its entry index or NONE.
// Unavailable geometry can still leave a group and material recorded.
// @retail 0x2cbf0
short visible_geometry_add(long section_index, dword flags, long tag, dword transform_table_handle, long matrix_count,
	short instance_or_lightmap, long region_index, s_shader_input_context *object, short cluster_mask_or_position, byte opacity,
	void *instance_transform, long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word sort_level, point3f const *position, real radius)
{
	long index = g_material_records_storage.positions.current++;
	if (index >= k_visible_entry_limit || section_index == NONE)
	{
		index = NONE;
		--g_material_records_storage.positions.current;
	}
	else
	{
		s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
		// Pack the indices first. The section and lighting lookups fill the top three bits later.
		entry->tag = tag;
		entry->transform_table_handle = transform_table_handle;
		entry->render_flags = (entry->render_flags & k_visible_entry_lightmap_kind_mask) | (flags & k_visible_entry_flags_mask) |
			(((dword)matrix_count & k_visible_entry_matrix_count_mask) << k_visible_entry_matrix_count_shift);
		VISIBLE_ENTRY_OBJECT(entry) = object;
		VISIBLE_ENTRY_OPACITY(entry) = opacity;
		VISIBLE_ENTRY_TRANSFORM(entry) = (transform4x3f const *)instance_transform;
		entry->flags = (entry->flags & k_visible_entry_vertex_kind_mask) |
			(((((instance_or_lightmap & k_visible_entry_instance_mask) << k_visible_entry_section_bits) |
			(section_index & k_visible_entry_section_mask)) << k_visible_entry_depth_group_bits) |
			(group & k_visible_entry_group_index_mask)) << k_visible_entry_region_bits |
			(region_index & k_visible_entry_region_mask);
		VISIBLE_ENTRY_SORT_LEVEL(entry) = (VISIBLE_ENTRY_SORT_LEVEL(entry) & k_visible_entry_sort_upper_mask) |
			(sort_level & k_visible_entry_sort_level_mask);

		// Every depth group has a type. Only material overrides set its projected bounds.
		long group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->flags);
		if (group_index != k_no_depth_group)
		{
			if ((dword)g_material_records_storage.positions.entry_count <= (dword)(group_index + 1))
				g_material_records_storage.positions.entry_count = group_index + 1;
			g_material_records_storage.positions.entries[VISIBLE_ENTRY_DEPTH_GROUP(entry->flags)].type = group_type;
		}
		group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->flags);
		if (group_index != k_no_depth_group && override_material_index != NONE)
		{
			s_transparent_depth_group *group_entry = &g_material_records_storage.positions.entries[group_index];
			group_entry->depth = depth;
			group_entry->position = *position;
			group_entry->type = group_type;
			// Opposite extremes make the projected rectangle cover everything or nothing.
			if (has_unbounded_bounds || g_visible_geometry_force_unbounded)
			{
				((box2f *)group_entry->projected_rectangle)->x0 = -k_real_max;
				((box2f *)group_entry->projected_rectangle)->y0 = -k_real_max;
				((box2f *)group_entry->projected_rectangle)->x1 = k_real_max;
				((box2f *)group_entry->projected_rectangle)->y1 = k_real_max;
			}
			else if (has_empty_bounds || g_visible_geometry_force_empty_bounds)
			{
				((box2f *)group_entry->projected_rectangle)->x0 = k_real_max;
				((box2f *)group_entry->projected_rectangle)->y0 = k_real_max;
				((box2f *)group_entry->projected_rectangle)->x1 = -k_real_max;
				((box2f *)group_entry->projected_rectangle)->y1 = -k_real_max;
			}
			else
				render_sphere_get_screen_bounds(position, (s_view const *)&g_render_view_storage.camera.position,
					&g_render_view_storage.projection.camera, radius, (box2f *)group_entry->projected_rectangle);
		}

		// Objects and instances supply an index into the query's cluster masks or NONE. A cluster supplies
		// its own position in the list of visible clusters.
		VISIBLE_ENTRY_CLUSTER_MASK(entry) = cluster_mask_or_position;
		// When the override table fills, later entries keep their own material.
		g_material_records_storage.positions.material_indices[index] = k_no_replacement_material;
		if (override_material_index != NONE && g_material_records_storage.positions.count < k_replacement_material_limit)
		{
			g_material_records_storage.positions.material_indices[index] = (byte)g_material_records_storage.positions.count;
			g_material_records_storage.positions.materials[g_material_records_storage.positions.count] =
				override_material_index;
			++g_material_records_storage.positions.count;
		}

		// The weight is a quarter of the projected diameter in pixels, rounded down and clamped to a byte.
		real scaled_diameter = projected_diameter * k_visible_weight_per_pixel;
		long weight;
		// The limit checks round down inline and the weight uses a separate call to match the original's code.
		if (floor_to_long_inline(scaled_diameter) < 0)
			weight = 0;
		else if (floor_to_long_inline(scaled_diameter) > k_visible_byte_max)
			weight = k_visible_byte_max;
		else
			weight = real_floored_to_long(scaled_diameter);
		g_material_records_storage.positions.weights[index] = (byte)weight;

		// The first pointer in draw_context is the object's shader input context. An override updates
		// either its camouflage strength or its overlay opacity.
		// Both fields are addressed by byte offset to match the original's code.
		byte *shader_inputs = *(byte **)entry->draw_context;
		if (shader_inputs && override_material_index != NONE)
		{
			if (is_camouflage_pass)
			{
				long amount = (long)(camouflage_strength * k_visible_byte_scale);
				if (amount < 0)
					amount = 0;
				else if (amount > k_visible_byte_max)
					amount = k_visible_byte_max;
				shader_inputs[offsetof(s_shader_input_context, camouflage)] = (byte)amount;
			}
			else
			{
				long amount = (long)(overlay_opacity * k_visible_byte_scale);
				if (amount < 0)
					amount = 0;
				else if (amount > k_visible_byte_max)
					amount = k_visible_byte_max;
				shader_inputs[offsetof(s_shader_input_context, overlay_opacity)] = (byte)amount;
			}
		}

		// The vertex kind tells how vertices follow nodes. The lightmap kind selects baked lighting.
		s_geometry_part_summary *section = (s_geometry_part_summary *)visible_geometry_get_section_info(
			(short)index, (bool)((flags >> _visible_entry_is_instance_bit) & 1));
		entry->flags = (entry->flags & k_visible_entry_lower_bits_mask) |
			((dword)section->vertex_kind << k_visible_entry_vertex_kind_shift);
		long object_index = VISIBLE_ENTRY_OBJECT(entry) ? VISIBLE_ENTRY_OBJECT(entry)->object_index : NONE;
		long lightmap_kind = visible_geometry_get_lightmap_kind(object_index, entry->tag, VISIBLE_ENTRY_INSTANCE(entry->flags));
		entry->render_flags = (entry->render_flags & k_visible_entry_lower_bits_mask) |
			((dword)lightmap_kind << k_visible_entry_lightmap_kind_shift);

		// Request level geometry here. The model's sections have already been chosen from loaded geometry.
		// Only loaded entries count toward the camera list or receive a subpart mask.
		void *section_data = visible_geometry_get_section_data((short)index,
			(bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), entry->tag == NONE);
		if (section_data)
		{
			if (g_material_records_storage.positions.state->mode == _visibility_query_camera)
				++g_material_records_storage.positions.previous;
			// Without subparts, all parts count as visible. A full pool reuses its first words.
			if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit))
			{
				section = (s_geometry_part_summary *)visible_geometry_get_section_info(
					(short)index, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1));
				s_bit_vector_pool *pool = g_material_records_storage.positions.state;
				VISIBLE_ENTRY_SUBPARTS(entry) = NULL;
				word subpart_count = section->subpart_count;
				if (subpart_count > 0)
					VISIBLE_ENTRY_SUBPARTS(entry) = (dword *)visibility_allocate_bit_vector(subpart_count, pool);
				if (!VISIBLE_ENTRY_SUBPARTS(entry))
					entry->render_flags = (entry->render_flags & ~VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)) |
						VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
			}
		}
		else
		{
			// Give back the entry slot. Any depth group and replacement material already recorded remain.
			index = NONE;
			--g_material_records_storage.positions.current;
		}
	}
	return (short)index;
}

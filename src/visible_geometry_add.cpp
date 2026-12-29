// @flags /O2 /arch:SSE /Gr
/* Builds the renderer's list of visible geometry in g_visible_geometry.visible_geometry_entries.
   An entry is a cluster or a geometry instance of the level, or a section of an object's model.
   A cluster is a region of the level. An instance places a copy of shared geometry in the level.
   A render model tag defines the sections that make up an object's visible shape. Level geometry uses NONE. */

#include "visible_geometry_list.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "visibility_query_record.h"
#include "globals.h"
#include "visible_geometry_entries.h"
#include "depth_groups_layout_checks.h"
#include "render_view_records.h"
#include "floor_to_long.h"
#include "visible_geometry_add.h"
#include "visibility_query.h"
#include "shader_pass_parameters.h"
#include "render_light_setup.h"
#include "render_visibility_lists.h"
#include "structure_geometry.h"
#include "shader_external_vector.h"

#define k_screen_size_weight_per_pixel 0.25f
#define k_visible_byte_scale 256.0f
enum { k_visible_byte_max = 255 };

extern byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

// Returns the draw geometry of an entry's model section, cluster or instance, or NULL if it is not loaded.
// With load set it first requests the geometry from the cache.
// The lookup stays out of line to match the original's code.
__declspec(noinline) void *visible_geometry_get_section_data(short index, bool is_instance, bool load);

// Adds a model section, cluster or geometry instance and returns its entry index or NONE.
// visible_geometry_add.h explains the arguments.
// Unavailable geometry can still leave a group and material recorded.
// @retail 0x2cbf0
short visible_geometry_add(long section_index, dword flags, long render_model_tag_index,
	dword transform_table_handle, long matrix_count, short instance_or_lightmap, long region_index,
	s_shader_input_context *object_shader_inputs, short cluster_mask_or_position, byte opacity,
	void *instance_transform, long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real group_depth, word sort_level, point3f const *position, real radius)
{
	long index = g_visible_geometry.list.entry_count++;
	if (index >= k_visible_entry_limit || section_index == NONE)
	{
		index = NONE;
		--g_visible_geometry.list.entry_count;
	}
	else
	{
		s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[(short)index];
		// Pack the indices first. The section and lighting lookups fill the top three bits later.
		entry->tag = render_model_tag_index;
		entry->transform_table_handle = transform_table_handle;
		entry->render_flags = (entry->render_flags & k_visible_entry_lightmap_kind_mask) | (flags & k_visible_entry_flags_mask) |
			(((dword)matrix_count & k_visible_entry_matrix_count_mask) << k_visible_entry_matrix_count_shift);
		VISIBLE_ENTRY_OBJECT(entry) = object_shader_inputs;
		VISIBLE_ENTRY_OPACITY(entry) = opacity;
		VISIBLE_ENTRY_TRANSFORM(entry) = (transform4x3f const *)instance_transform;
		entry->packed_indices = (entry->packed_indices & k_visible_entry_vertex_kind_mask) |
			(((((instance_or_lightmap & k_visible_entry_instance_mask) << k_visible_entry_section_bits) |
			(section_index & k_visible_entry_section_mask)) << k_visible_entry_depth_group_bits) |
			(group & k_visible_entry_group_index_mask)) << k_visible_entry_region_bits |
			(region_index & k_visible_entry_region_mask);
		VISIBLE_ENTRY_SORT_LEVEL(entry) = (VISIBLE_ENTRY_SORT_LEVEL(entry) & k_visible_entry_sort_upper_mask) |
			(sort_level & k_visible_entry_sort_level_mask);

		// A depth group keeps transparent surfaces together in the draw order.
		// Every group has a type. Only material overrides set its projected bounds.
		long group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->packed_indices);
		if (group_index != k_no_depth_group)
		{
			if ((dword)g_visible_geometry.list.depth_group_count <= (dword)(group_index + 1))
				g_visible_geometry.list.depth_group_count = group_index + 1;
			g_visible_geometry.list.depth_groups[VISIBLE_ENTRY_DEPTH_GROUP(entry->packed_indices)].type = group_type;
		}
		group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->packed_indices);
		if (group_index != k_no_depth_group && override_material_index != NONE)
		{
			s_transparent_depth_group *group_entry = &g_visible_geometry.list.depth_groups[group_index];
			group_entry->depth = group_depth;
			group_entry->position = *position;
			group_entry->type = group_type;
			// Opposite extremes make the projected rectangle cover everything or nothing.
			if (has_unbounded_bounds || g_visible_geometry_force_unbounded)
			{
				group_entry->screen_bounds.x0 = -k_real_max;
				group_entry->screen_bounds.y0 = -k_real_max;
				group_entry->screen_bounds.x1 = k_real_max;
				group_entry->screen_bounds.y1 = k_real_max;
			}
			else if (has_empty_bounds || g_visible_geometry_force_empty_bounds)
			{
				group_entry->screen_bounds.x0 = k_real_max;
				group_entry->screen_bounds.y0 = k_real_max;
				group_entry->screen_bounds.x1 = -k_real_max;
				group_entry->screen_bounds.y1 = -k_real_max;
			}
			else
				// s_view covers the camera from its position through its pixel bounds.
				render_sphere_get_screen_bounds(position, (s_view const *)&g_render_view_storage.camera.position,
					&g_render_view_storage.projection.camera, radius, &group_entry->screen_bounds);
		}

		// Objects and instances supply an index into the query's cluster masks or NONE.
		// A cluster supplies its position in query->found_clusters->clusters. This array also holds
		// clusters that never enter the geometry list.
		VISIBLE_ENTRY_CLUSTER_MASK_OR_POSITION(entry) = cluster_mask_or_position;
		// When the override table fills, later entries keep their own material.
		g_visible_geometry.list.material_indices[index] = k_no_replacement_material;
		if (override_material_index != NONE &&
			g_visible_geometry.list.replacement_material_count < k_replacement_material_limit)
		{
			g_visible_geometry.list.material_indices[index] = (byte)g_visible_geometry.list.replacement_material_count;
			g_visible_geometry.list.materials[g_visible_geometry.list.replacement_material_count] =
				override_material_index;
			++g_visible_geometry.list.replacement_material_count;
		}

		// The weight keeps the size on the screen, from which the render queue chooses the detail of the material.
		// It is a quarter of the projected diameter in pixels, rounded down and clamped to a byte.
		real scaled_diameter = projected_diameter * k_screen_size_weight_per_pixel;
		long screen_size_weight;
		// The limit checks round down inline and the weight uses a separate call to match the original's code.
		if (floor_to_long_inline(scaled_diameter) < 0)
			screen_size_weight = 0;
		else if (floor_to_long_inline(scaled_diameter) > k_visible_byte_max)
			screen_size_weight = k_visible_byte_max;
		else
			screen_size_weight = real_floored_to_long(scaled_diameter);
		g_visible_geometry.list.screen_size_weights[index] = (byte)screen_size_weight;

		// The first pointer in draw_context is VISIBLE_ENTRY_OBJECT(entry), the object's shader inputs.
		// An override updates the camouflage or overlay_opacity member of s_shader_input_context.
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

		// Level geometry and model sections both supply an s_geometry_part_summary.
		// The vertex kind tells how vertices follow nodes. The lightmap kind selects baked lighting.
		s_geometry_part_summary *section = (s_geometry_part_summary *)visible_geometry_get_section_info(
			(short)index, (bool)((flags >> _visible_entry_is_instance_bit) & 1));
		entry->packed_indices = (entry->packed_indices & k_visible_entry_lower_bits_mask) |
			((dword)section->vertex_kind << k_visible_entry_vertex_kind_shift);
		long object_index = VISIBLE_ENTRY_OBJECT(entry) ? VISIBLE_ENTRY_OBJECT(entry)->object_index : NONE;
		long lightmap_kind = visible_geometry_get_lightmap_kind(object_index, entry->tag, VISIBLE_ENTRY_INSTANCE(entry->packed_indices));
		entry->render_flags = (entry->render_flags & k_visible_entry_lower_bits_mask) |
			((dword)lightmap_kind << k_visible_entry_lightmap_kind_shift);

		// Request level geometry here. The model's sections have already been chosen from loaded geometry.
		// Only loaded entries count toward the camera list or receive a subpart mask.
		void *section_data = visible_geometry_get_section_data((short)index,
			(bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), entry->tag == NONE);
		if (section_data)
		{
			if (g_visible_geometry.list.query->mode == _visibility_query_camera)
				++g_visible_geometry.list.camera_entry_count;
			// Without a subpart mask, all parts count as visible.
			// A request that would fill or exceed the pool reuses its first words.
			// In the PC version, a request larger than the whole pool gets no mask.
			if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit))
			{
				section = (s_geometry_part_summary *)visible_geometry_get_section_info(
					(short)index, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1));
				s_visibility_query *query = g_visible_geometry.list.query;
				VISIBLE_ENTRY_SUBPARTS(entry) = NULL;
				word subpart_count = section->subpart_count;
				if (subpart_count > 0)
					VISIBLE_ENTRY_SUBPARTS(entry) = visibility_allocate_bit_vector(subpart_count, query);
				if (!VISIBLE_ENTRY_SUBPARTS(entry))
					entry->render_flags = (entry->render_flags & ~VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)) |
						VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
			}
		}
		else
		{
			// Give back the entry slot. Any depth group and replacement material already recorded remain.
			index = NONE;
			--g_visible_geometry.list.entry_count;
		}
	}
	return (short)index;
}

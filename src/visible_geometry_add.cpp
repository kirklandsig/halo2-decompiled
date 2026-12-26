// @flags /O2 /arch:SSE /Gr
/* Builds the renderer's list of visible geometry in g_material_records_storage.visible_geometry_entries.
   An entry is a cluster or a geometry instance of the level, or a section of an object's model. */

#include "material_records_storage.h"
#include "target_cache_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "frame_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "depth_groups_storage.h"
#include <string.h>
#include <xtl.h>
#include "render_view_records.h"
#include "floor_to_long.h"
#include "visible_geometry_add.h"
#include "visibility_query.h"
#include "shader_pass_parameters.h"
#include "render_light_setup.h"
#include "render_visibility_lists.h"
#include "structure_geometry.h"
#include "shader_external_vector.h"

extern byte g_visible_geometry_force_unbounded, g_visible_geometry_force_empty_bounds;

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);

// Adds a model section, cluster or geometry instance and returns its entry index or NONE.
// @retail 0x2cbf0
short visible_geometry_add(long section_index, dword flags,
	long tag, dword key, long node_count, short instance, long region_index, s_shader_input_context *object, short mask, byte opacity,
	void *context, long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word level, point3f const *position, real radius)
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
		entry->tag = tag;
		entry->transform_table_handle = key;
		entry->render_flags = (entry->render_flags & 0xe0000000) | (flags & k_visible_entry_flags_mask) | (((dword)node_count & 0xff) << k_visible_entry_node_count_shift);
		VISIBLE_ENTRY_OBJECT(entry) = object;
		VISIBLE_ENTRY_OPACITY(entry) = opacity;
		VISIBLE_ENTRY_TRANSFORM(entry) = (transform4x3f const *)context;
		entry->flags = (entry->flags & 0xe0000000) |
			(((((instance & 0x7ff) << 9) | (section_index & 0x1ff)) << 5) | (group & 0x1f)) << 4 |
			(region_index & 0xf);
		VISIBLE_ENTRY_SORT_LEVEL(entry) = (VISIBLE_ENTRY_SORT_LEVEL(entry) & 0xf0) | (level & k_visible_entry_sort_level_mask);
		// Only material overrides set the projected bounds of a depth group.
		long group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->flags);
		if (group_index != k_no_depth_group)
		{
			if ((dword)g_material_records_storage.positions.entry_count <= (dword)(group_index + 1))
				g_material_records_storage.positions.entry_count = group_index + 1;
			((s_transparent_depth_group *)g_material_records_storage.positions.entries)[VISIBLE_ENTRY_DEPTH_GROUP(entry->flags)].type = group_type;
		}
		group_index = VISIBLE_ENTRY_DEPTH_GROUP(entry->flags);
		if (group_index != k_no_depth_group && override_material_index != NONE)
		{
			s_transparent_depth_group *group_entry = &((s_transparent_depth_group *)g_material_records_storage.positions.entries)[group_index];
			group_entry->depth = depth;
			group_entry->position = *position;
			group_entry->type = group_type;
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
				render_sphere_get_screen_bounds(position, (s_view const *)&g_render_view_storage.camera.position, &g_render_view_storage.projection.camera, radius, (box2f *)group_entry->projected_rectangle);
		}
		// The mask selects a cluster mask or the cluster position in the query.
		VISIBLE_ENTRY_CLUSTER_MASK(entry) = mask;
		// Later overrides than those that fit are dropped.
		g_material_records_storage.positions.weights_and_materials[k_visible_entry_limit + index] = k_no_replacement_material;
		if (override_material_index != NONE && g_material_records_storage.positions.count < k_replacement_material_limit)
		{
			g_material_records_storage.positions.weights_and_materials[k_visible_entry_limit + index] = (byte)g_material_records_storage.positions.count;
			((long *)(g_material_records_storage.positions.weights_and_materials + 2 * k_visible_entry_limit))[g_material_records_storage.positions.count] = override_material_index;
			++g_material_records_storage.positions.count;
		}
		// The weight is a quarter of the projected diameter in pixels, clamped to a byte.
		real scaled = projected_diameter * 0.25f;
		long value;
		// The mix of floor_to_long_inline and real_floored_to_long matches the original's code.
		if (floor_to_long_inline(scaled) < 0)
			value = 0;
		else if (floor_to_long_inline(scaled) > 255)
			value = 255;
		else
			value = real_floored_to_long(scaled);
		g_material_records_storage.positions.weights_and_materials[index] = (byte)value;
		byte *target = *(byte **)entry->draw_context;  // in bytes to match the original's code
		// The override stores camouflage strength and overlay opacity in separate bytes.
		if (target && override_material_index != NONE)
		{
			if (is_camouflage_pass)
			{
				long amount = (long)(camouflage_strength * 256.0f);
				if (amount < 0)
					amount = 0;
				else if (amount > 255)
					amount = 255;
				target[offsetof(s_shader_input_context, camouflage)] = (byte)amount;
			}
			else
			{
				long amount = (long)(overlay_opacity * 256.0f);
				if (amount < 0)
					amount = 0;
				else if (amount > 255)
					amount = 255;
				target[offsetof(s_shader_input_context, overlay_opacity)] = (byte)amount;
			}
		}
		s_geometry_part_summary *section = (s_geometry_part_summary *)visible_geometry_get_section_info((short)index, (bool)((flags >> _visible_entry_is_instance_bit) & 1));
		entry->flags = (entry->flags & 0x1fffffff) | ((dword)section->vertex_kind << 29);
		long object_tag = VISIBLE_ENTRY_OBJECT(entry) ? VISIBLE_ENTRY_OBJECT(entry)->object_index : NONE;
		long kind = visible_geometry_get_lightmap_kind(object_tag, entry->tag, VISIBLE_ENTRY_INSTANCE(entry->flags));
		entry->render_flags = (entry->render_flags & 0x1fffffff) | ((dword)kind << k_visible_entry_lightmap_kind_shift);
		void *added = visible_geometry_get_section_data((short)index, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), entry->tag == NONE);
		if (added)
		{
			if (g_material_records_storage.positions.state->mode == _visibility_query_camera)
				++g_material_records_storage.positions.previous;
			// Without room for the bits of the subparts, all parts count as visible.
			if (entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit))
			{
				section = (s_geometry_part_summary *)visible_geometry_get_section_info((short)index, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1));
				s_bit_vector_pool *pool = g_material_records_storage.positions.state;
				VISIBLE_ENTRY_SUBPARTS(entry) = NULL;
				word bits = section->subpart_count;
				if (bits > 0)
					VISIBLE_ENTRY_SUBPARTS(entry) = (dword *)visibility_allocate_bit_vector(bits, pool);
				if (!VISIBLE_ENTRY_SUBPARTS(entry))
					entry->render_flags = (entry->render_flags & ~VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)) | VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
			}
		}
		else
		{
			index = NONE;
			--g_material_records_storage.positions.current;
		}
	}
	return (short)index;
}

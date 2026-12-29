// @flags /O2 /arch:SSE /Gr
/* Submits the selected model sections to the visible geometry list, one region at a time.
   A region is a part of a model. Its section selects the geometry to draw at this detail level. */
#include "object_kinds.h"
#include "object_render_setup.h"
#include "render_model_tag.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "visible_geometry_entries.h"
#include "depth_groups_layout_checks.h"
#include <string.h>
#include "object_render_request_submit.h"
#include "visible_geometry_add.h"

// Submits the selected model sections to the visible geometry list. first_object_only limits the batch
// to the first model's object. A depth group keeps transparent surfaces together in the draw order.
// An objective weapon (a flag, bomb or ball) stays out of a camouflage group and keeps its own material.
// It gets a copy of the request without the depth group or material override. The copy turns off the
// camouflage pass and sets its strength to zero. It keeps the batch flags.
// visible_geometry_add also writes the strength of a material override to the cached shader inputs.
// @retail 0x133f70
void object_render_request_submit(s_object_render_request const *record, bool first_object_only)
{
	s_object_render_request const *const original = record;
	s_object_render_request copy;
	for (long i = 0; i < record->batch.model_count; i++)
	{
		record = original;
		if (i <= 0 || !first_object_only ||
			original->batch.shader_inputs[i]->object_index == original->batch.shader_inputs[0]->object_index)
		{
			if (record->depth_group_type == _depth_group_camouflage)
			{
				s_object_common_datum const *object = OBJECT_DATUM_AT(original->batch.shader_inputs[i]->object_index);
				if (object->object_type == _object_kind_weapon ?
					(bool)((s_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->objective_type :
					false)
				{
					memcpy(&copy, original, sizeof(copy));
					copy.has_depth_group = false;
					copy.depth_group_index = k_no_depth_group;
					copy.depth_group_type = NONE;
					copy.override_material_index = NONE;
					copy.is_camouflage_pass = false;
					copy.camouflage_strength = 0.0f;
					record = &copy;
				}
			}
			// The shifts bring two flags of the batch to _visible_entry_overrides_material_bit and
			// _visible_entry_has_light_transfer_bit.
			dword flags = ((record->batch.flags & k_render_batch_always_camouflaged_flag) << 13)
				| ((record->batch.flags & k_render_batch_light_transfer_flag) << 7)
				| (record->batch.is_first_person_foreground[i] ? VISIBLE_ENTRY_FLAG(_visible_entry_is_first_person_foreground_bit) : 0)
				| (record->batch.uses_first_person_models ? VISIBLE_ENTRY_FLAG(_visible_entry_is_first_person_bit) : 0)
				| record->geometry_flags | record->part_visibility_flags;
			for (long region_index = 0; region_index < record->batch.region_counts[i]; region_index++)
			{
				byte section = record->batch.sections[i][region_index];
				long section_index;
				if (section != k_no_render_model_section)
					section_index = section;
				else
					section_index = NONE;
				dword batch_flags = record->batch.flags;
				// Camouflage can override the depth group's projected bounds. Unbounded covers the whole
				// screen and empty covers none of it.
				bool has_unbounded_bounds = false;
				bool has_empty_bounds = false;
				if (batch_flags & k_render_batch_camouflage_flag)
				{
					has_unbounded_bounds = (bool)((batch_flags >> _render_batch_unbounded_bit) & 1);
					has_empty_bounds = (bool)((batch_flags >> _render_batch_empty_bounds_bit) & 1);
				}
				visible_geometry_add(section_index, flags,
					record->batch.render_model_indices[i], record->batch.matrix_sets[i], record->batch.matrix_counts[i],
					record->batch.scenery_lightmap_index, region_index, record->batch.shader_inputs[i],
					record->cluster_mask_index, record->distance_opacity, NULL, record->override_material_index, record->projected_diameter,
					record->depth_group_index, record->depth_group_type, has_unbounded_bounds, has_empty_bounds, record->is_camouflage_pass,
					record->camouflage_strength, record->overlay_opacity, record->group_depth,
					record->batch.sort_levels[i][region_index], &record->bounds_center, record->bounds_radius);
			}
		}
	}
}

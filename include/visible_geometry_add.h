/* Builds the renderer's list of visible geometry in g_material_records_storage.visible_geometry_entries. */

#ifndef VISIBLE_GEOMETRY_ADD_H
#define VISIBLE_GEOMETRY_ADD_H

#include "base_definitions.h"

union point3f;
struct s_shader_input_context;

/* Returns the entry index or NONE if section_index is NONE, section data is unavailable or all 850 slots are
   full. */
short __fastcall visible_geometry_add(
	long section_index, dword flags, long tag, dword transform_table_handle, long node_count, short instance_or_lightmap, long region_index,
	s_shader_input_context *object, short cluster_mask_or_position, byte opacity, void *instance_transform,
	long override_material_index, real projected_diameter, long group,
	long group_type, bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word sort_level, point3f const *position, real radius);

#endif

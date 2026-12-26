/* Adds model sections, level clusters and geometry instances to the renderer's visible geometry list. */

#ifndef VISIBLE_GEOMETRY_ADD_H
#define VISIBLE_GEOMETRY_ADD_H

#include "base_definitions.h"

union point3f;
struct s_shader_input_context;

/* Returns the entry index, or NONE for a missing section, unavailable data or a full list. A tag of NONE
   selects level geometry. instance_or_lightmap names an instance or a model's scenery lightmap. A cluster
   uses its position in the query where objects and instances use a cluster mask index.
   projected_diameter is in pixels. Opacity runs from 0 to 255, camouflage and overlay strength from 0 to 1.
   A material override in a depth group uses position and radius for the group's screen bounds. */
short __fastcall visible_geometry_add(
	long section_index, dword flags, long tag, dword transform_table_handle, long node_count,
	short instance_or_lightmap, long region_index, s_shader_input_context *object, short cluster_mask_or_position,
	byte opacity, void *instance_transform,
	long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word sort_level, point3f const *position, real radius);

#endif

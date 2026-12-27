/* Adds model sections, level clusters and geometry instances to the renderer's visible geometry list. */

#ifndef VISIBLE_GEOMETRY_ADD_H
#define VISIBLE_GEOMETRY_ADD_H

#include "base_definitions.h"

union point3f;
struct s_shader_input_context;

/* Adds geometry to the visible list and returns its entry index, or NONE for a missing section,
   unavailable data or a full list. Unavailable data can still leave a depth group and a replacement
   material recorded.
   A tag of NONE selects level geometry. For a cluster, section_index is its level index and
   cluster_mask_or_position is its place in the query. An instance uses section_index zero and its
   index in instance_or_lightmap. A model uses that argument for its scenery lightmap.
   Objects and instances use a cluster mask index or NONE.
   projected_diameter is in pixels. Opacity runs from 0 to 255, camouflage and overlay strength from 0 to 1.
   group is the depth group index or NONE. A material override in a group uses position and radius for
   its screen bounds. A full override table leaves the entry with its own material. */
short __fastcall visible_geometry_add(
	long section_index, dword flags, long tag, dword transform_table_handle, long matrix_count,
	short instance_or_lightmap, long region_index, s_shader_input_context *object_shader_inputs,
	short cluster_mask_or_position, byte opacity, void *instance_transform,
	long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word sort_level, point3f const *position, real radius);

#endif

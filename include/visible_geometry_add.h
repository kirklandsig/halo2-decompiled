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
   cluster_mask_or_position is its position in query->context->clusters.
   An instance sets _visible_entry_is_instance_bit, uses section_index zero and supplies its index
   in instance_or_lightmap. A model uses that argument for its scenery lightmap.
   Objects and instances set _visible_entry_has_cluster_mask_bit. Their cluster_mask_or_position
   is a cluster mask index or NONE.
   projected_diameter is in pixels. Opacity runs from 0 to 255. The renderer multiplies camouflage
   strength and overlay opacity by 256 and clamps the result to a byte. A negative strength gives zero.
   group is the depth group index or NONE. A depth group keeps transparent surfaces together in the
   draw order. A material override in a group uses position and radius for its screen bounds.
   A full override table leaves the entry with its own material. */
short __fastcall visible_geometry_add(
	long section_index, dword flags, long tag, dword transform_table_handle, long matrix_count,
	short instance_or_lightmap, long region_index, s_shader_input_context *object_shader_inputs,
	short cluster_mask_or_position, byte opacity, void *instance_transform,
	long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real depth, word sort_level, point3f const *position, real radius);

#endif

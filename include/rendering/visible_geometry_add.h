/* Adds model sections, level clusters and geometry instances to the renderer's visible geometry list. */

#ifndef VISIBLE_GEOMETRY_ADD_H
#define VISIBLE_GEOMETRY_ADD_H

#include "base_definitions.h"

union point3f;
struct s_shader_input_context;

/* Adds geometry to the visible list and returns its index, or NONE for section_index NONE,
   unavailable data or a full list. Otherwise supply valid indices. Unavailable data can
   still leave a depth group and an override material recorded.
   flags holds the _visible_entry_ bits of visible_geometry_entries.h.
   A cluster is a region of the level. An instance places a copy of shared geometry in the level.
   For an object, render_model_tag_index identifies the render model that supplies its sections.
   NONE selects level geometry.
   An object also supplies the handle and the number of its model matrices, the region of the model
   and its shader inputs. Level geometry passes NONE for the handle, zero for the number and the
   region, and NULL for the inputs.
   For a cluster, section_index is its level index and cluster_mask_or_position is its
   position in query->found_clusters->clusters.
   An instance sets _visible_entry_is_instance_bit, uses section_index zero and supplies its index
   in instance_or_lightmap. A model uses that argument for its scenery lightmap.
   Only an instance supplies instance_transform. Objects and clusters pass NULL.
   Objects and instances set _visible_entry_has_cluster_mask_bit. Supply a cluster mask index
   in cluster_mask_or_position, or NONE if no mask is needed. An object or instance without
   _visible_entry_is_marked_bit needs a mask for view tests of individual parts.
   Each bit of the mask indexes query->found_clusters->clusters.
   projected_diameter is in pixels. Opacity runs from 0 to 255. With shader inputs and an override
   material, the renderer stores camouflage_strength for a camouflage pass or overlay_opacity
   otherwise. It multiplies by 256, truncates and clamps to 0 through 255, even if the override
   table is full or geometry data is unavailable.
   group is the depth group index. Both NONE and k_no_depth_group mean no group.
   A depth group keeps transparent surfaces together in the draw order.
   group_type is an e_depth_group_type (visible_geometry_list.h) or NONE. group_depth is measured from the
   query's center along the camera's forward axis. It is stored only for a material override in a group.
   sort_level adjusts the sort depth of transparent parts, from 0 to 15. Zero means no adjustment.
   For a material override in a group, position must point to a valid point.
   The renderer copies that point into the group even when the bounds are forced.
   Normally it projects the sphere given by position and radius to find the screen bounds.
   The caller or the renderer can force the bounds to cover everything or nothing. Unbounded bounds
   take precedence over empty bounds. A full override table leaves the entry with its own material. */
short __fastcall visible_geometry_add(
	long section_index, dword flags, long render_model_tag_index, dword transform_table_handle,
	long matrix_count, short instance_or_lightmap, long region_index,
	s_shader_input_context *object_shader_inputs, short cluster_mask_or_position, byte opacity,
	void *instance_transform, long override_material_index, real projected_diameter, long group, long group_type,
	bool has_unbounded_bounds, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength,
	real overlay_opacity, real group_depth, word sort_level, point3f const *position, real radius);

#endif

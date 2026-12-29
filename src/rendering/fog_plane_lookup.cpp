// @flags /O2 /arch:SSE /Gr
/* Finds the plane fog around a viewer: a fog that fills the space on the negative side of a plane, or a whole
   cluster (a region of the level). Start with fog_state_find_plane. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "fog_plane_lookup.h"
#include "structure_location.h"
#include "fog_state.h"
#include "fog_records.h"
#include "tag_links.h"
#include "structure_geometry.h"

// The pragma keeps the call to scenario_get_planar_fog_entry, as in the original.
#pragma inline_depth(0)
// Finds the plane fog for the view, writes it to state and returns true for a valid whole-cluster entry.
// A missing or suppressed tag still counts. A plane in the level geometry (BSP)
// returns false even when the viewer is inside the fog.
// view_direction is the normal of the plane until a BSP plane replaces it.
// fog_state_blend_clusters runs first, and its plane blend can still supply fog in either case.
// @retail 0x12fea0
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *view_direction)
{
	bool fills_cluster = false;
	s_fog_state *fog = state;
	s_level_cluster *cluster = &g_loaded_level_section->clusters[cluster_index];
	// Start with a plane through the viewer, perpendicular to the view direction.
	fog->plane.n = *view_direction;
	plane3f *fog_plane = &fog->plane;
	real plane_offset = fog_plane->k * point->z;
	plane_offset += fog_plane->j * point->y;
	plane_offset += point->x * fog_plane->i;
	fog_plane->d = plane_offset;

	// fog_plane_index selects the plane seen from this cluster. Only when it is absent can
	// fog_reference supply a whole-cluster fog. A reference to a BSP plane is skipped here.
	{
		long fog_tag_index;
		if (cluster->fog_plane_index != NONE)
		{
			s_bsp_fog_plane *bsp_plane = &g_loaded_level_section->fog_planes[cluster->fog_plane_index];
			s_loaded_scenario *scenario = g_scenario;
			long planar_fog_index = bsp_plane->planar_fog_index;
			s_planar_fog_entry *planar_fog = NULL;
			// This is &scenario->planar_fogs[planar_fog_index]. TABLE_ENTRY uses a byte
			// stride to match the original code.
			if (scenario && planar_fog_index >= 0 && planar_fog_index < scenario->planar_fog_count)
				planar_fog = TABLE_ENTRY(s_planar_fog_entry, scenario->planar_fogs, planar_fog_index);
			if (!planar_fog)
				goto done;
			fog_tag_index = planar_fog->tag_index;
			fog->plane = bsp_plane->plane;
			fog->has_plane = true;
		}
		else
		{
			if (cluster->fog_reference == NONE || ((byte)cluster->fog_reference & k_fog_reference_plane_flag))
				goto done;
			s_planar_fog_entry *planar_fog = scenario_get_planar_fog_entry(
				cluster->fog_reference & k_fog_reference_index_mask);
			if (!planar_fog)
				goto done;
			fog_tag_index = planar_fog->tag_index;
			fills_cluster = true;
		}
		if (fog_tag_index != NONE)
		{
			s_plane_fog_definition *definition = (s_plane_fog_definition *)g_tag_instances[fog_tag_index & k_tag_index_mask].bytes;
			// Check which side of the plane the viewer occupies before applying the tag flags.
			bool viewer_inside = fills_cluster;
			fog->uses_fallback_fade = true;
			if (fog->has_plane)
			{
				real signed_distance = fog_plane->k * point->z;
				signed_distance += fog_plane->j * point->y;
				signed_distance += point->x * fog_plane->i;
				signed_distance -= fog_plane->d;
				if (signed_distance < 0.0f)
					viewer_inside = true;
			}
			if ((definition->flags & k_plane_fog_is_ignored_flag) ||
				((definition->flags & k_plane_fog_only_from_inside_flag) && !viewer_inside))
				goto done;
			fog->plane_tag_index = fog_tag_index;
			fog->plane_color = definition->color;
			fog->plane_full_distance = definition->full_distance;
			fog->plane_full_depth = definition->full_depth;
			fog->plane_amount = definition->amount;
			fog->fade_start_distance = definition->fade_start_distance;
			fog->fade_end_distance = definition->fade_end_distance;
			fog->height_offset_scale =
				definition->height_offset_scale < -1.0f ? -1.0f :
				definition->height_offset_scale > 1.0f ? 1.0f : definition->height_offset_scale;
			if (!fog->has_plane)
			{
				fog->plane.n = *view_direction;
				// Whole-cluster fog uses the larger full distance or depth as the plane constant.
				fog->plane.d = fog->plane_full_distance > fog->plane_full_depth ?
					fog->plane_full_distance : fog->plane_full_depth;
				fog->has_plane = true;
			}
			// Only a positive fade interval replaces the fallback range for the other fog layers.
			if (definition->fade_end_distance > definition->fade_start_distance)
				fog->uses_fallback_fade = false;
		}
	}
done:
	// Nearby clusters can tint the plane or supply fog even when there is no plane tag.
	real blend = fog->plane_blend_weight;
	if (blend > 0.0f)
	{
		fog->plane_color.red += (fog->plane_blend_color.red - fog->plane_color.red) * blend;
		fog->plane_color.green += (fog->plane_blend_color.green - fog->plane_color.green) * blend;
		fog->plane_color.blue += (fog->plane_blend_color.blue - fog->plane_color.blue) * blend;
		fog->plane_amount += (fog->plane_blend_amount - fog->plane_amount) * blend;
		fog->has_plane = true;
	}
	return fills_cluster;
}
#pragma inline_depth(255)

CHECK_OFFSET(s_loaded_scenario, planar_fog_count, 0x348);
CHECK_OFFSET(s_loaded_scenario, planar_fogs, 0x34c);

// Returns the scenario's plane fog with this index, or NULL if the index has no entry.
// @retail 0x1318a0
s_planar_fog_entry *scenario_get_planar_fog_entry(long index)
{
	s_loaded_scenario *scenario = g_scenario;
	s_planar_fog_entry *result = NULL;

	if (scenario && index >= 0 && index < scenario->planar_fog_count)
	{
		result = &scenario->planar_fogs[index];
	}
	return result;
}

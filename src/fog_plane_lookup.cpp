// @flags /O2 /arch:SSE /Gr
/* Finds the plane fog around a viewer: a fog that fills the space on the negative side of a plane, or a whole
   cluster. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "fog_plane_lookup.h"
#include "structure_location.h"
#include "color_conversion.h"

#include "fog_state.h"
#include "fog_records.h"
#include "structure_geometry.h"

#pragma inline_depth(0)
// Returns true for a valid whole-cluster fog entry, even if its tag is missing or its flags
// suppress the fog. A BSP plane returns false even when the viewer is inside the fog.
// The cluster blend can still supply fog in either case.
// @retail 0x12fea0
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal)
{
	bool result = false;
	s_fog_state *fog = state;
	s_level_cluster *cluster = &g_loaded_level_section->clusters[cluster_index];
	// Start with a plane through the viewer, perpendicular to the view direction.
	fog->plane.n = *normal;
	plane3f *fog_plane = &fog->plane;
	real plane_offset = fog_plane->k * point->z;
	plane_offset += fog_plane->j * point->y;
	plane_offset += point->x * fog_plane->i;
	fog_plane->d = plane_offset;
	// The plane and the tag of the fog of the cluster, and what the tag says
	{
		long definition_index;
		if (cluster->fog_plane_index != NONE)
		{
			s_bsp_fog_plane *local_plane = &((s_bsp_fog_plane *)g_loaded_level_section->fog_planes)[cluster->fog_plane_index];
			s_loaded_scenario *scenario = g_scenario;
			long local_index = local_plane->planar_fog_index;
			s_planar_fog_entry *local_entry = NULL;
			if (scenario && local_index >= 0 && local_index < scenario->planar_fog_count)
				local_entry = TABLE_ENTRY(s_planar_fog_entry, scenario->planar_fogs, local_index);
			if (!local_entry)
				goto done;
			definition_index = local_entry->tag_index;
			fog->plane = local_plane->plane;
			fog->has_plane = true;
		}
		else
		{
			if (cluster->fog_reference == NONE || ((byte)cluster->fog_reference & k_fog_reference_plane_flag))
				goto done;
			s_planar_fog_entry *local_entry = (s_planar_fog_entry *)scenario_get_planar_fog_entry(cluster->fog_reference & k_fog_reference_index_mask);
			if (!local_entry)
				goto done;
			definition_index = local_entry->tag_index;
			result = true;
		}
		if (definition_index != NONE)
		{
			s_plane_fog_definition *definition = (s_plane_fog_definition *)g_tag_instances[definition_index & 0xffff].bytes;
			bool local_inside = result;
			fog->uses_fallback_fade = true;
			if (fog->has_plane)
			{
				real signed_distance = fog_plane->k * point->z;
				signed_distance += fog_plane->j * point->y;
				signed_distance += point->x * fog_plane->i;
				signed_distance -= fog_plane->d;
				if (signed_distance < 0.0f)
					local_inside = true;
			}
			if ((definition->flags & k_plane_fog_is_ignored_flag) ||
				((definition->flags & k_plane_fog_only_from_inside_flag) && !local_inside))
				goto done;
			fog->plane_tag_index = definition_index;
			fog->plane_color = definition->color;
			fog->plane_full_distance = definition->full_distance;
			fog->plane_full_depth = definition->full_depth;
			fog->plane_amount = definition->amount;
			fog->fade_start_distance = definition->fade_start_distance;
			fog->fade_end_distance = definition->fade_end_distance;
			fog->height_offset_scale = definition->height_offset_scale < -1.0f ? -1.0f : definition->height_offset_scale > 1.0f ? 1.0f : definition->height_offset_scale;
			if (!fog->has_plane)
			{
				fog->plane.n = *normal;
				// Whole-cluster fog uses the larger full distance or depth as the plane constant.
				fog->plane.d = fog->plane_full_distance > fog->plane_full_depth ? fog->plane_full_distance : fog->plane_full_depth;
				fog->has_plane = true;
			}
			// Only a positive fade interval replaces the fallback range for the other fog layers.
			if (definition->fade_end_distance > definition->fade_start_distance)
				fog->uses_fallback_fade = false;
		}
	}
done:
	// What the fogs of the clusters mix in
	real blend = fog->plane_blend_weight;
	if (blend > 0.0f)
	{
		fog->plane_color.red += (fog->plane_blend_color.red - fog->plane_color.red) * blend;
		fog->plane_color.green += (fog->plane_blend_color.green - fog->plane_color.green) * blend;
		fog->plane_color.blue += (fog->plane_blend_color.blue - fog->plane_color.blue) * blend;
		fog->plane_amount += (fog->plane_blend_amount - fog->plane_amount) * blend;
		fog->has_plane = true;
	}
	return result;
}
#pragma inline_depth(255)

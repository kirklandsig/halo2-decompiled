// @flags /O2 /arch:SSE /Gr
/* Finds the plane fog around a viewer: a fog that fills the space on the negative side of a plane, or a whole
   cluster. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_fog_state;
byte *scenario_get_planar_fog_entry(long index);

/* The fields of the plane fog in a view's fog state. plane_blend_color, plane_blend_amount and
   plane_blend_weight come from the blend of the clusters' fog and are mixed in at the end. */
struct s_fog_state_plane_fields
{
	byte field_0[0x9c];
	long plane_tag_index;
	color3f plane_color;
	real plane_amount;
	real plane_full_distance;
	real plane_full_depth;
	real fade_start_distance;
	real fade_end_distance;
	bool uses_fallback_fade;
	byte field_c1[3];
	real height_offset_scale;
	color3f plane_blend_color;
	real plane_blend_amount;
	real field_d8;
	real plane_blend_weight;
	byte field_e0[0x14];
	plane3f plane;
	bool has_plane;
};

/* A cluster's plane fog: fog_plane_index is a fog plane of the structure bsp. Without one, fog_reference is a
   planar fog of the scenario that fills the whole cluster, unless its bit 7 is set. */
struct s_fog_plane_cluster_view
{
	byte field_0[0x70];
	char fog_reference;
	char fog_plane_index;
	byte field_72[0xb0 - 0x72];
};

struct s_bsp_fog_plane
{
	short planar_fog_index;
	short field_2;
	plane3f plane;
	long field_14;
};

struct s_fog_plane_bsp_view
{
	byte field_0[0x68];
	s_bsp_fog_plane *fog_planes;
	byte field_6c[0xa0 - 0x6c];
	s_fog_plane_cluster_view *clusters;
};

struct s_fog_plane_scenario_view
{
	byte field_0[0x348];
	long planar_fog_count;
	byte *planar_fogs;
};

/* The tag of a plane fog. Flag 0x10 leaves it out here, and flag 0x20 does so unless the viewer is inside. */
struct s_plane_fog_definition
{
	word flags;
	byte field_2[0xc - 2];
	real plane_amount;
	real plane_full_distance;
	real plane_full_depth;
	real fade_start_distance;
	real fade_end_distance;
	real height_offset_scale;
	color3f plane_color;
};

#pragma inline_depth(0) // Written this way to match the original's code.
// Returns true for a valid whole-cluster fog entry, even if its tag is missing or its flags
// suppress the fog. A BSP plane returns false even when the viewer is inside the fog.
// The cluster blend can still supply fog in either case.
// @retail 0x12fea0
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal)
{
	bool result = false;
	s_fog_state_plane_fields *fog = (s_fog_state_plane_fields *)state;
	s_fog_plane_cluster_view *cluster = &((s_fog_plane_bsp_view *)g_loaded_level_section)->clusters[cluster_index];
	// Start with a plane through the viewer, perpendicular to the view direction.
	fog->plane.n = *normal;
	plane3f *fog_plane = &fog->plane;
	real plane_offset = fog_plane->k * point->z;
	plane_offset += fog_plane->j * point->y;
	plane_offset += point->x * fog_plane->i;
	fog_plane->d = plane_offset;
	{
		long definition_index;
		if (cluster->fog_plane_index != NONE)
		{
			s_bsp_fog_plane *local_plane = &((s_fog_plane_bsp_view *)g_loaded_level_section)->fog_planes[cluster->fog_plane_index];
			s_fog_plane_scenario_view *scenario = (s_fog_plane_scenario_view *)g_scenario;
			long local_index = local_plane->planar_fog_index;
			byte *local_entry = NULL;
			if (scenario && local_index >= 0 && local_index < scenario->planar_fog_count)
				local_entry = scenario->planar_fogs + local_index * 16;
			if (!local_entry)
				goto done;
			definition_index = *(long *)(local_entry + 8);
			fog->plane = local_plane->plane;
			fog->has_plane = true;
		}
		else
		{
			if (cluster->fog_reference == NONE || ((byte)cluster->fog_reference & 0x80))
				goto done;
			byte *local_entry = scenario_get_planar_fog_entry(cluster->fog_reference & 0x7f);
			if (!local_entry)
				goto done;
			definition_index = *(long *)(local_entry + 8);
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
			if ((definition->flags & 0x10) || ((definition->flags & 0x20) && !local_inside))
				goto done;
			fog->plane_tag_index = definition_index;
			fog->plane_color = definition->plane_color;
			fog->plane_full_distance = definition->plane_full_distance;
			fog->plane_full_depth = definition->plane_full_depth;
			fog->plane_amount = definition->plane_amount;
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

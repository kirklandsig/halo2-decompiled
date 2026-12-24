// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_fog_state;
byte *scenario_get_planar_fog_entry(long index);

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

#pragma inline_depth(0)
// Finds the plane fog of a cluster and fills in its color, depths and plane; true when all of it is fog.
// @retail 0x12fea0
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal)
{
	bool result = false;
	s_fog_state_plane_fields *fog = (s_fog_state_plane_fields *)state;
	s_fog_plane_cluster_view *cluster = &((s_fog_plane_bsp_view *)g_loaded_level_section)->clusters[cluster_index];
	fog->plane.n = *normal;
	plane3f *local_0 = &fog->plane;
	real local_1 = local_0->k * point->z;
	local_1 += local_0->j * point->y;
	local_1 += point->x * local_0->i;
	local_0->d = local_1;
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
				real local_2 = local_0->k * point->z;
				local_2 += local_0->j * point->y;
				local_2 += point->x * local_0->i;
				local_2 -= local_0->d;
				if (local_2 < 0.0f)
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
				fog->plane.d = fog->plane_full_distance > fog->plane_full_depth ? fog->plane_full_distance : fog->plane_full_depth;
				fog->has_plane = true;
			}
			if (definition->fade_end_distance > definition->fade_start_distance)
				fog->uses_fallback_fade = false;
		}
	}
done:
	real local_3 = fog->plane_blend_weight;
	if (local_3 > 0.0f)
	{
		fog->plane_color.red += (fog->plane_blend_color.red - fog->plane_color.red) * local_3;
		fog->plane_color.green += (fog->plane_blend_color.green - fog->plane_color.green) * local_3;
		fog->plane_color.blue += (fog->plane_blend_color.blue - fog->plane_color.blue) * local_3;
		fog->plane_amount += (fog->plane_blend_amount - fog->plane_amount) * local_3;
		fog->has_plane = true;
	}
	return result;
}
#pragma inline_depth(255)

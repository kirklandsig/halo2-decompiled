// @flags /O2 /arch:SSE /Gr
/* Blends the fogs of the clusters around a viewer into one, so that the fog changes smoothly from cluster to
   cluster. A cluster has the fog of its fog entry in the scenario, or else that of its sky. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include <string.h>

/* A cluster near the viewer and the fog it brings. source_kind is 0 for a fog too far away to count, 1 for no
   fog, 2 for a fog entry and 3 for a sky; source_index is the number of the entry or of the sky. If ramps
   change the fog entry, previous_index is the place of the changed copy, otherwise NONE. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	long source_kind;
	long source_index;
	real source_weight;
	long previous_index;
};

struct s_fog_entry_ramp_link;
struct s_fog_entry
{
	byte field_0[0xd8];
	long field_d8;
	s_fog_entry_ramp_link *field_dc;
	byte field_e0[0x14];
};
struct s_scenario_fog_entries_view
{
	byte field_0[0x340];
	long fog_entry_count;
	s_fog_entry *fog_entries;
};
struct s_palette_owner;
/* A sum of fogs, each multiplied by its weight; dividing by weight gives the average. remaining is the share
   that the fogs added so far leave open. For a layer of fog, distance is where it starts and height where it
   reaches its full amount. */
struct s_fog_accumulator
{
	color3f color;
	real intensity;
	real distance;
	real height;
	real weight;
	real remaining;
};
/* The same for the screen gamma. The red of weighted_bloom is no color: it is how far the gamma of the screen
   is pulled to that of the fog. */
struct s_screen_gamma_accumulator
{
	color3f weighted_bloom;
	real weighted_gamma;
	real total_weight;
	real remaining_weight;
};
/* The same for the fog sheets: two colors, then the least and the greatest amount and the start and end
   distance. */
struct s_weighted_accumulator
{
	real a[3];
	real b[3];
	real c[4];
	real weight;
	real remainder;
};
/* The part of a view's fog state that is filled in here. A layer is a color, an amount, a start and an end
   distance; the third has only color and amount. plane_blend_settings is what gets mixed into the plane fog:
   a color, an amount, an offset of the start distance and the weight of the mix. */
struct s_fog_cluster_blend_result
{
	byte field_0[0x1c];
	real first_layer[6];
	real second_layer[6];
	real third_layer[4];
	byte field_5c[0x10];
	long sheets_tag_index;
	real sheet_settings[10];
	byte field_98[0x30];
	real plane_blend_settings[6];
	real bloom_and_gamma[4];
	long flags;
};

long scenario_fog_clusters_find(long cluster_index, point3f const *point, s_fog_cluster_distance *clusters);
long fog_clusters_apply_ramps(long count, s_fog_cluster_distance *clusters, s_fog_entry *output);
long cluster_choose_fog_sky(s_palette_owner const *owner, long *palette_index);
void sky_get_fog_for_direction(long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second, s_fog_accumulator *third);
void fog_accumulate_layer_settings(real const *a, real const *b, real c0, real c1, real c2, real c3, real t, s_weighted_accumulator *acc);

extern real const g_math_real_one;

// The distance over which a fog fades if it sets none of its own, in world units.
real g_fog_default_blend_distance = g_math_real_one;

static __forceinline real fog_weight_pin(real weight)
{
	if (weight < 0.0f) weight = 0.0f;
	else if (weight > 1.0f) weight = 1.0f;
	return weight;
}

static __forceinline void fog_accumulator_add_values(s_fog_accumulator *sum, real const *layer_color, real layer_intensity, real layer_distance, real layer_height, real blend_weight)
{
	blend_weight = blend_weight < 0.0f ? 0.0f : (blend_weight > 1.0f ? 1.0f : blend_weight);
	vector3f_add_scaled((vector3f const *)&sum->color, (vector3f const *)layer_color, blend_weight, (vector3f *)&sum->color);
	sum->intensity += layer_intensity * blend_weight;
	sum->distance += layer_distance * blend_weight;
	sum->height += layer_height * blend_weight;
	sum->weight += blend_weight;
	sum->remaining *= 1.0f - blend_weight;
}

// Adds the average of another sum, which counts as one fog with the given weight.
static __forceinline void fog_accumulator_add_average(s_fog_accumulator *sum, s_fog_accumulator const *source, real blend_weight)
{
	blend_weight = blend_weight < 0.0f ? 0.0f : (blend_weight > 1.0f ? 1.0f : blend_weight);
	real weight = source->weight;
	if (weight > 0.0f)
	{
		real scale = blend_weight / weight;
		sum->color.red += source->color.red * scale;
		sum->color.green += source->color.green * scale;
		sum->color.blue += source->color.blue * scale;
		sum->intensity += source->intensity * scale;
		sum->distance += source->distance * scale;
		sum->height += source->height * scale;
	}
	sum->weight += blend_weight;
	sum->remaining *= 1.0f - blend_weight;
}

// alpha is the gamma; 0 means that none is set and counts as 1.
static __forceinline void screen_gamma_accumulator_add(s_screen_gamma_accumulator *sum, real r, real g, real b, real alpha, real blend_weight)
{
	blend_weight = blend_weight < 0.0f ? 0.0f : (blend_weight > 1.0f ? 1.0f : blend_weight);
	sum->weighted_gamma += (alpha == 0.0f ? 1.0f : alpha) * blend_weight;
	sum->weighted_bloom.red += r * blend_weight;
	sum->weighted_bloom.green += g * blend_weight;
	sum->weighted_bloom.blue += b * blend_weight;
	sum->total_weight += blend_weight;
	sum->remaining_weight *= 1.0f - blend_weight;
}

// a fog entry of the scenario, or NULL if the index is out of range
static inline s_fog_entry *entry_at_index(s_scenario_fog_entries_view *table, long index)
{
	s_fog_entry *entry = NULL;
	if (table && index >= 0 && index < table->fog_entry_count)
		entry = &table->fog_entries[index];
	return entry;
}

// Blends the fog of the clusters near a point by their distance into the fog state of a view. The weight of a
// cluster falls from 1 at the viewer to 0 at the blend distance of its fog, which is at most 10 units. A
// cluster without fog adds to the weights only and so thins the fog of the others. The tag of the fog sheets
// is that of the viewer's own cluster if it has sheets, otherwise that of the cluster with the most weight.
// The flags are those of the viewer's own cluster. Only skies have a third layer, and only fog entries a mix
// for the plane fog. In the sum of the sheets a cluster without fog counts twice, as in the original.
// @retail 0x12efb0
void fog_state_blend_clusters(long view_cluster_index, point3f const *view_position, vector3f const *view_direction, s_fog_cluster_blend_result *result)
{
	s_fog_cluster_distance clusters[512];
	s_fog_entry ramped_entries[24];
	long chosen_sheets_tag = NONE;
	real chosen_sheets_weight = 0.0f;
	long cluster_count = scenario_fog_clusters_find(view_cluster_index, view_position, clusters);
	fog_clusters_apply_ramps(cluster_count, clusters, ramped_entries);
	s_fog_accumulator first_sum;
	s_fog_accumulator second_sum;
	s_fog_accumulator plane_sum;
	s_fog_accumulator third_sum;
	s_screen_gamma_accumulator gamma_sum;
	s_weighted_accumulator sheets_sum;
	memset(&first_sum, 0, sizeof(first_sum));
	memset(&second_sum, 0, sizeof(second_sum));
	memset(&plane_sum, 0, sizeof(plane_sum));
	memset(&third_sum, 0, sizeof(third_sum));
	memset(&sheets_sum, 0, sizeof(sheets_sum));
	memset(&gamma_sum, 0, sizeof(gamma_sum));
	first_sum.remaining = 1.0f;
	second_sum.remaining = 1.0f;
	plane_sum.remaining = 1.0f;
	third_sum.remaining = 1.0f;
	sheets_sum.remainder = 1.0f;
	gamma_sum.remaining_weight = 1.0f;
	for (long i = 0; i < cluster_count; i++)
	{
		s_fog_cluster_distance *cluster = &clusters[i];
		byte *structure_cluster = *(byte **)((byte *)g_loaded_level_section + 0xa0) + cluster->cluster_index * 0xb0;
		long sky_index = NONE;
		long sky_tag_index = cluster_choose_fog_sky((s_palette_owner const *)structure_cluster, &sky_index);
		bool has_sheets = false;
		cluster->source_kind = 0;
		cluster->source_index = NONE;
		cluster->source_weight = 0.0f;
		if (*(signed char *)(structure_cluster + 0x6f) != NONE)
		{
			long slot_index = *(signed char *)(structure_cluster + 0x6f);
			s_fog_entry *fog_entry;
			if (cluster->previous_index != NONE)
				fog_entry = &ramped_entries[cluster->previous_index];
			else
				fog_entry = entry_at_index((s_scenario_fog_entries_view *)g_scenario, slot_index);
			if (fog_entry)
			{
				/* The entry as reals: 1 the first layer, 4 the blend distance, 9 the second layer, 17 the mix
				   for the plane fog, 0x22 the sheets, 0x38 the gamma. */
				real const *fog_values = (real const *)fog_entry;
				real fog_blend_distance = fog_values[4] > 0.0f ? (fog_values[4] < 10.0f ? fog_values[4] : 10.0f) : g_fog_default_blend_distance;
				real fog_weight = fog_weight_pin(1.0f - cluster->distance / fog_blend_distance);
				if (cluster->cluster_index == view_cluster_index)
					result->flags = *(word *)((byte *)fog_entry + 0xf0);
				if (fog_weight > 0.0f)
				{
					fog_accumulator_add_values(&first_sum, fog_values + 1, fog_values[6], fog_values[7], fog_values[8], fog_weight);
					fog_accumulator_add_values(&second_sum, fog_values + 9, fog_values[13], fog_values[14], fog_values[15], fog_weight);
					fog_accumulator_add_values(&plane_sum, fog_values + 17, fog_values[20], fog_values[22], fog_values[21], fog_weight);
					if (fog_values[0x29] > 0.0f)
					{
						real const *fog_sheets = fog_values + 0x22;
						long tag = *(long *)((byte *)fog_sheets + 0x4c);
						if (tag != NONE && fog_sheets[7] > 0.0f)
						{
							fog_accumulate_layer_settings(fog_sheets, fog_sheets + 3, fog_sheets[6], fog_sheets[7], fog_sheets[8], fog_sheets[9], fog_weight, &sheets_sum);
							if (cluster->cluster_index == view_cluster_index || fog_weight > chosen_sheets_weight)
							{
								chosen_sheets_tag = tag;
								chosen_sheets_weight = fog_weight;
							}
							has_sheets = true;
						}
					}
					if (fog_values[0x38] > 0.0f)
						screen_gamma_accumulator_add(&gamma_sum, fog_values[0x38], fog_values[0x39], fog_values[0x3a], fog_values[0x3b], fog_weight);
					cluster->source_kind = 2;
					cluster->source_index = *(signed char *)(structure_cluster + 0x6f);
					cluster->source_weight = fog_weight;
				}
			}
			else
				goto no_fog;
		}
		else if (sky_tag_index != NONE)
		{
			byte *sky = g_tag_instances[sky_tag_index & 0xffff].bytes;
			real sky_blend_distance = *(real *)(sky + 0x44) > 0.0f ? (*(real *)(sky + 0x44) < 10.0f ? *(real *)(sky + 0x44) : 10.0f) : g_fog_default_blend_distance;
			real raw_weight = 1.0f - cluster->distance / sky_blend_distance;
			real sky_weight = raw_weight < 0.0f ? 0.0f : (raw_weight > 1.0f ? 1.0f : raw_weight);
			if (sky_weight > 0.0f)
			{
				s_fog_accumulator sky_first, sky_second, sky_third;
				sky_get_fog_for_direction(sky_tag_index, view_direction, &sky_first, &sky_second, &sky_third);
				fog_accumulator_add_average(&first_sum, &sky_first, sky_weight);
				fog_accumulator_add_average(&second_sum, &sky_second, sky_weight);
				fog_accumulator_add_average(&third_sum, &sky_third, sky_weight);
				plane_sum.weight += sky_weight;
				if (*(long *)(sky + 0x60) > 0)
				{
					real const *sky_sheets = *(real **)(sky + 0x64);
					long tag = *(long *)((byte *)sky_sheets + 0x4c);
					if (tag != NONE && sky_sheets[7] > 0.0f)
					{
						fog_accumulate_layer_settings(sky_sheets, sky_sheets + 3, sky_sheets[6], sky_sheets[7], sky_sheets[8], sky_sheets[9], sky_weight, &sheets_sum);
						if (cluster->cluster_index == view_cluster_index || sky_weight > chosen_sheets_weight)
						{
							chosen_sheets_tag = tag;
							chosen_sheets_weight = sky_weight;
						}
						has_sheets = true;
					}
				}
				if (*(real *)(sky + 0x68) > 0.0f)
					screen_gamma_accumulator_add(&gamma_sum, *(real *)(sky + 0x68), *(real *)(sky + 0x6c), *(real *)(sky + 0x70), *(real *)(sky + 0x74), sky_weight);
				cluster->source_kind = 3;
				cluster->source_index = sky_index;
				cluster->source_weight = sky_weight;
			}
		}
		else
		{
no_fog:
			real clear_weight = 1.0f - cluster->distance / g_fog_default_blend_distance;
			if (clear_weight < 0.0f) clear_weight = 0.0f;
			first_sum.weight += clear_weight;
			second_sum.weight += clear_weight;
			plane_sum.weight += clear_weight;
			third_sum.weight += clear_weight;
			sheets_sum.weight += clear_weight;
			cluster->source_kind = 1;
			cluster->source_index = NONE;
			cluster->source_weight = clear_weight;
		}
		if (!has_sheets)
		{
			real no_sheets_weight = 1.0f - cluster->distance / g_fog_default_blend_distance;
			if (no_sheets_weight < 0.0f) no_sheets_weight = 0.0f;
			sheets_sum.weight += no_sheets_weight;
		}
	}
	if (first_sum.weight > 0.0f && first_sum.intensity > 0.0f)
	{
		real inv = 1.0f / first_sum.weight;
		result->first_layer[0] = first_sum.color.red * inv;
		result->first_layer[1] = first_sum.color.green * inv;
		result->first_layer[2] = first_sum.color.blue * inv;
		result->first_layer[3] = first_sum.intensity * inv;
		result->first_layer[4] = first_sum.distance * inv;
		result->first_layer[5] = first_sum.height * inv;
	}
	if (second_sum.weight > 0.0f && second_sum.intensity > 0.0f)
	{
		real inv = 1.0f / second_sum.weight;
		result->second_layer[0] = second_sum.color.red * inv;
		result->second_layer[1] = second_sum.color.green * inv;
		result->second_layer[2] = second_sum.color.blue * inv;
		result->second_layer[3] = second_sum.intensity * inv;
		result->second_layer[4] = second_sum.distance * inv;
		result->second_layer[5] = second_sum.height * inv;
	}
	if (plane_sum.weight > 0.0f && plane_sum.intensity > 0.0f)
	{
		real inv = 1.0f / plane_sum.weight;
		result->plane_blend_settings[0] = plane_sum.color.red * inv;
		result->plane_blend_settings[1] = plane_sum.color.green * inv;
		result->plane_blend_settings[2] = plane_sum.color.blue * inv;
		result->plane_blend_settings[3] = plane_sum.intensity * inv;
		result->plane_blend_settings[4] = plane_sum.distance * inv;
		result->plane_blend_settings[5] = plane_sum.height * inv;
	}
	if (third_sum.weight > 0.0f && third_sum.intensity > 0.0f)
	{
		real third_scale = 1.0f / third_sum.weight;
		result->third_layer[0] = third_sum.color.red * third_scale;
		result->third_layer[1] = third_sum.color.green * third_scale;
		result->third_layer[2] = third_sum.color.blue * third_scale;
		result->third_layer[3] = third_sum.intensity * third_scale;
	}
	if (chosen_sheets_tag != NONE && sheets_sum.weight > 0.0f && sheets_sum.c[1] > 0.0f)
	{
		result->sheets_tag_index = chosen_sheets_tag;
		real sheets_scale = 1.0f / sheets_sum.weight;
		result->sheet_settings[0] = sheets_sum.a[0] * sheets_scale;
		result->sheet_settings[1] = sheets_sum.a[1] * sheets_scale;
		result->sheet_settings[2] = sheets_sum.a[2] * sheets_scale;
		result->sheet_settings[3] = sheets_sum.b[0] * sheets_scale;
		result->sheet_settings[4] = sheets_sum.b[1] * sheets_scale;
		result->sheet_settings[5] = sheets_sum.b[2] * sheets_scale;
		result->sheet_settings[6] = sheets_sum.c[0] * sheets_scale;
		result->sheet_settings[7] = sheets_sum.c[1] * sheets_scale;
		result->sheet_settings[8] = sheets_sum.c[2] * sheets_scale;
		result->sheet_settings[9] = sheets_sum.c[3] * sheets_scale;
	}
	if (gamma_sum.total_weight > 0.0f)
	{
		real gamma_scale = 1.0f / gamma_sum.total_weight;
		result->bloom_and_gamma[0] = fog_weight_pin((1.0f - gamma_sum.remaining_weight) * gamma_sum.weighted_bloom.red * gamma_scale);
		result->bloom_and_gamma[1] = fog_weight_pin(gamma_sum.weighted_bloom.green * gamma_scale);
		result->bloom_and_gamma[2] = fog_weight_pin(gamma_sum.weighted_bloom.blue * gamma_scale);
		result->bloom_and_gamma[3] = gamma_sum.weighted_gamma * gamma_scale;
	}
}

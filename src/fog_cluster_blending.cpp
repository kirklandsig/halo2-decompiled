// @flags /O2 /arch:SSE /Gr
/* Blends fog from nearby clusters (regions of the level) so the fog changes smoothly as the viewer moves.
   Start at fog_state_blend_clusters. Each cluster uses its scenario fog entry or, if it has none, its sky.
   The first two layers of a fog thicken with distance. The third has the same amount at every distance.
   The plane blend changes the color, amount and start of the plane fog, which fills one side of a plane or a
   whole cluster. Fog sheets are textures that drift over the view.
   fog_accumulate_sheet_settings adds one fog sheet's settings to the weighted sum for all sheets. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include <string.h>
#include "fog_cluster_blending.h"
#include "layout_checks.h"
#include "scenario_fog_clusters.h"
#include "fog_ramp_blending.h"
#include "cluster_sky_fog.h"
#include "sound_level_constants.h"
#include "fog_records.h"
#include "fog_state.h"
#include "scenario_skies.h"
#include "structure_geometry.h"

/* Weighted sums of the gamma and bloom settings that fogs and skies give the screen. */
struct s_screen_gamma_accumulator
{
	real weighted_gamma_weight;
	real weighted_brightness_threshold;
	real weighted_bloom_strength;
	real weighted_gamma;
	real total_weight;
	real remaining_weight;
};

#define k_fog_blend_distance_limit 10.0f

// The distance over which a fog fades if it sets none of its own, in world units. A cluster without fog fades
// over it too.
real g_fog_default_blend_distance = g_math_real_one;

// Limits a weight to 0 to 1. Where the same limit is written out below, the original compiler makes other code of it.
static __forceinline real fog_weight_pin(real weight)
{
	if (weight < 0.0f)
		weight = 0.0f;
	else if (weight > 1.0f)
		weight = 1.0f;
	return weight;
}

// Adds one layer of a scenario fog to the layer's sum, with the weight limited to 0 to 1. For the plane blend,
// the start is plane_blend_offset and the end is plane_blend_weight.
static __forceinline void fog_accumulator_add_values(s_fog_accumulator *sum, real const *layer_color,
	real layer_intensity, real start_distance, real end_distance, real blend_weight)
{
	blend_weight = blend_weight < 0.0f ? 0.0f : (blend_weight > 1.0f ? 1.0f : blend_weight);
	// The vector components here are red, green and blue.
	vector3f_add_scaled((vector3f const *)&sum->color, (vector3f const *)layer_color, blend_weight, (vector3f *)&sum->color);
	sum->intensity += layer_intensity * blend_weight;
	sum->start_distance += start_distance * blend_weight;
	sum->end_distance += end_distance * blend_weight;
	sum->weight += blend_weight;
	sum->remaining *= 1.0f - blend_weight;
}

// Adds another sum's average as one fog with the given weight.
// A source with zero weight adds no fog values but still contributes the given weight
// and reduces the fraction left uncovered.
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
		sum->start_distance += source->start_distance * scale;
		sum->end_distance += source->end_distance * scale;
	}
	sum->weight += blend_weight;
	sum->remaining *= 1.0f - blend_weight;
}

// Adds a fog's gamma and bloom settings to the weighted sums. A gamma of 0 counts as 1.
static __forceinline void screen_gamma_accumulator_add(s_screen_gamma_accumulator *sum, real gamma_weight,
	real brightness_threshold, real bloom_strength, real gamma, real blend_weight)
{
	blend_weight = blend_weight < 0.0f ? 0.0f : (blend_weight > 1.0f ? 1.0f : blend_weight);
	sum->weighted_gamma += (gamma == 0.0f ? 1.0f : gamma) * blend_weight;
	sum->weighted_gamma_weight += gamma_weight * blend_weight;
	sum->weighted_brightness_threshold += brightness_threshold * blend_weight;
	sum->weighted_bloom_strength += bloom_strength * blend_weight;
	sum->total_weight += blend_weight;
	sum->remaining_weight *= 1.0f - blend_weight;
}

// Returns the scenario's fog entry at this index, or NULL if the scenario is missing or the index is out of range.
static inline s_fog_entry *entry_at_index(s_loaded_scenario *scenario, long index)
{
	s_fog_entry *entry = NULL;
	if (scenario && index >= 0 && index < scenario->fog_entry_count)
		entry = &scenario->fog_entries[index];
	return entry;
}

// Blends the fogs of nearby clusters into a cleared result. Each fog's weight falls from 1 at zero distance to 0
// at its blend distance. Only skies supply the third layer. Only scenario
// fog entries supply the plane blend, and only the viewer's own entry supplies flags.
// @retail 0x12efb0
void fog_state_blend_clusters(long view_cluster_index, point3f const *view_position,
	vector3f const *view_direction, s_fog_state *result)
{
	s_fog_cluster_distance clusters[k_fog_cluster_limit];
	// Only clusters whose fog a ramp is changing into another one get a copy of their fog entry here.
	s_fog_entry ramped_entries[k_ramped_fog_entry_limit];
	long chosen_sheets_tag = NONE;
	real chosen_sheets_weight = 0.0f;
	// Evaluate scenario ramps before weighting the clusters by distance.
	long cluster_count = scenario_fog_clusters_find(view_cluster_index, view_position, clusters);
	fog_clusters_apply_ramps(cluster_count, clusters, ramped_entries);
	s_fog_accumulator first_sum;
	s_fog_accumulator second_sum;
	s_fog_accumulator plane_sum;
	s_fog_accumulator third_sum;
	s_screen_gamma_accumulator gamma_sum;
	s_fog_sheet_accumulator sheets_sum;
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
	sheets_sum.remaining = 1.0f;
	gamma_sum.remaining_weight = 1.0f;
	// Each layer has its own total weight. The settings of the sheets (fog textures that drift over the view) blend
	// across tags, but only one tag is drawn.
	// The viewer's cluster takes precedence; otherwise a later cluster needs a greater weight to replace the tag.
	// The loop also fills in the source fields of each cluster. Nothing reads them.
	for (long nearby_cluster_index = 0; nearby_cluster_index < cluster_count; nearby_cluster_index++)
	{
		s_fog_cluster_distance *cluster = &clusters[nearby_cluster_index];
		// TABLE_ENTRY uses the original byte stride for the level cluster array.
		s_level_cluster *structure_cluster =
			TABLE_ENTRY(s_level_cluster, g_loaded_level_section->clusters, cluster->cluster_index);
		long sky_index = NONE;
		long sky_tag_index = cluster_choose_fog_sky(structure_cluster, &sky_index);
		bool has_sheets = false;
		cluster->source_kind = _fog_source_too_far;
		cluster->source_index = NONE;
		cluster->source_weight = 0.0f;
		if (structure_cluster->fog_entry_index != NONE)
		{
			// A cluster with a fog entry never uses its sky as a fallback.
			long fog_entry_index = structure_cluster->fog_entry_index;
			s_fog_entry *fog_entry;
			if (cluster->ramped_entry_index != NONE)
				fog_entry = &ramped_entries[cluster->ramped_entry_index];
			else
				fog_entry = entry_at_index(g_scenario, fog_entry_index);
			if (fog_entry)
			{
				// Read first_layer_color, second_layer_color and plane_blend_color through one pointer.
				// Only this form keeps the order of products in the original's code.
				// Each offset below counts real values from the start of the fog entry.
				real const *fog_values = (real const *)fog_entry;
				real fog_blend_distance = fog_entry->blend_distance > 0.0f ?
					(fog_entry->blend_distance < k_fog_blend_distance_limit ?
						fog_entry->blend_distance : k_fog_blend_distance_limit) : g_fog_default_blend_distance;
				real fog_weight = fog_weight_pin(1.0f - cluster->distance / fog_blend_distance);
				if (cluster->cluster_index == view_cluster_index)
					result->flags = fog_entry->flags;
				if (fog_weight > 0.0f)
				{
					fog_accumulator_add_values(&first_sum,
						fog_values + offsetof(s_fog_entry, first_layer_color) / sizeof(real),
						fog_entry->first_layer_amount, fog_entry->first_layer_start, fog_entry->first_layer_end, fog_weight);
					fog_accumulator_add_values(&second_sum,
						fog_values + offsetof(s_fog_entry, second_layer_color) / sizeof(real),
						fog_entry->second_layer_amount, fog_entry->second_layer_start, fog_entry->second_layer_end, fog_weight);
					fog_accumulator_add_values(&plane_sum,
						fog_values + offsetof(s_fog_entry, plane_blend_color) / sizeof(real),
						fog_entry->plane_blend_amount, fog_entry->plane_blend_offset, fog_entry->plane_blend_weight, fog_weight);
					if (fog_entry->sheets.maximum_amount > 0.0f)
					{
						s_fog_sheet_settings const *fog_sheets = &fog_entry->sheets;
						long sheets_tag_index = fog_sheets->tag_index;
						if (sheets_tag_index != NONE && fog_sheets->maximum_amount > 0.0f)
						{
							fog_accumulate_sheet_settings(&fog_sheets->color.red, &fog_sheets->secondary_color.red,
								fog_sheets->minimum_amount, fog_sheets->maximum_amount, fog_sheets->start_distance,
								fog_sheets->end_distance, fog_weight, &sheets_sum);
							if (cluster->cluster_index == view_cluster_index || fog_weight > chosen_sheets_weight)
							{
								chosen_sheets_tag = sheets_tag_index;
								chosen_sheets_weight = fog_weight;
							}
							has_sheets = true;
						}
					}
					if (fog_entry->gamma_weight > 0.0f)
						screen_gamma_accumulator_add(&gamma_sum, fog_entry->gamma_weight, fog_entry->brightness_threshold,
							fog_entry->bloom_strength, fog_entry->gamma, fog_weight);
					cluster->source_kind = _fog_source_entry;
					cluster->source_index = structure_cluster->fog_entry_index;
					cluster->source_weight = fog_weight;
				}
			}
			else
				goto no_fog;
		}
		else if (sky_tag_index != NONE)
		{
			// The sky supplies directional layers and dilutes the plane blend.
			s_sky_tag *sky = (s_sky_tag *)g_tag_instances[sky_tag_index & k_tag_index_mask].bytes;
			real sky_blend_distance = sky->fog_blend_distance > 0.0f ? (sky->fog_blend_distance < k_fog_blend_distance_limit ?
				sky->fog_blend_distance : k_fog_blend_distance_limit) : g_fog_default_blend_distance;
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
				if (sky->fog_sheet_count > 0)
				{
					s_fog_sheet_settings const *sky_sheets = sky->fog_sheets;
					long sheets_tag_index = sky_sheets->tag_index;
					if (sheets_tag_index != NONE && sky_sheets->maximum_amount > 0.0f)
					{
						fog_accumulate_sheet_settings(&sky_sheets->color.red, &sky_sheets->secondary_color.red,
							sky_sheets->minimum_amount, sky_sheets->maximum_amount, sky_sheets->start_distance,
							sky_sheets->end_distance, sky_weight, &sheets_sum);
						if (cluster->cluster_index == view_cluster_index || sky_weight > chosen_sheets_weight)
						{
							chosen_sheets_tag = sheets_tag_index;
							chosen_sheets_weight = sky_weight;
						}
						has_sheets = true;
					}
				}
				if (sky->gamma_weight > 0.0f)
					screen_gamma_accumulator_add(&gamma_sum, sky->gamma_weight, sky->brightness_threshold, sky->bloom_strength,
						sky->gamma, sky_weight);
				cluster->source_kind = _fog_source_sky;
				cluster->source_index = sky_index;
				cluster->source_weight = sky_weight;
			}
		}
		else
		{
no_fog:
			// Clear clusters add weight without fog, diluting the layers. They count twice for
			// sheets because the missing sheets also contribute weight below.
			real clear_weight = 1.0f - cluster->distance / g_fog_default_blend_distance;
			if (clear_weight < 0.0f)
				clear_weight = 0.0f;
			first_sum.weight += clear_weight;
			second_sum.weight += clear_weight;
			plane_sum.weight += clear_weight;
			third_sum.weight += clear_weight;
			sheets_sum.weight += clear_weight;
			cluster->source_kind = _fog_source_none;
			cluster->source_index = NONE;
			cluster->source_weight = clear_weight;
		}
		if (!has_sheets)
		{
			real no_sheets_weight = 1.0f - cluster->distance / g_fog_default_blend_distance;
			if (no_sheets_weight < 0.0f)
				no_sheets_weight = 0.0f;
			sheets_sum.weight += no_sheets_weight;
		}
	}
	// Normalize each visible layer by the weight of the clusters that contributed to it.
	if (first_sum.weight > 0.0f && first_sum.intensity > 0.0f)
	{
		real inverse_weight = 1.0f / first_sum.weight;
		result->first_layer_color.red = first_sum.color.red * inverse_weight;
		result->first_layer_color.green = first_sum.color.green * inverse_weight;
		result->first_layer_color.blue = first_sum.color.blue * inverse_weight;
		result->first_layer_amount = first_sum.intensity * inverse_weight;
		result->first_layer_start = first_sum.start_distance * inverse_weight;
		result->first_layer_end = first_sum.end_distance * inverse_weight;
	}
	if (second_sum.weight > 0.0f && second_sum.intensity > 0.0f)
	{
		real inverse_weight = 1.0f / second_sum.weight;
		result->second_layer_color.red = second_sum.color.red * inverse_weight;
		result->second_layer_color.green = second_sum.color.green * inverse_weight;
		result->second_layer_color.blue = second_sum.color.blue * inverse_weight;
		result->second_layer_amount = second_sum.intensity * inverse_weight;
		result->second_layer_start = second_sum.start_distance * inverse_weight;
		result->second_layer_end = second_sum.end_distance * inverse_weight;
	}
	if (plane_sum.weight > 0.0f && plane_sum.intensity > 0.0f)
	{
		real inverse_weight = 1.0f / plane_sum.weight;
		result->plane_blend_color.red = plane_sum.color.red * inverse_weight;
		result->plane_blend_color.green = plane_sum.color.green * inverse_weight;
		result->plane_blend_color.blue = plane_sum.color.blue * inverse_weight;
		result->plane_blend_amount = plane_sum.intensity * inverse_weight;
		result->plane_blend_offset = plane_sum.start_distance * inverse_weight;
		result->plane_blend_weight = plane_sum.end_distance * inverse_weight;
	}
	if (third_sum.weight > 0.0f && third_sum.intensity > 0.0f)
	{
		real third_scale = 1.0f / third_sum.weight;
		result->third_layer_color.red = third_sum.color.red * third_scale;
		result->third_layer_color.green = third_sum.color.green * third_scale;
		result->third_layer_color.blue = third_sum.color.blue * third_scale;
		result->third_layer_amount = third_sum.intensity * third_scale;
	}
	// Use the chosen tag with the average settings, including the weight of clusters without sheets.
	if (chosen_sheets_tag != NONE && sheets_sum.weight > 0.0f && sheets_sum.maximum_amount > 0.0f)
	{
		result->sheets_tag_index = chosen_sheets_tag;
		real sheets_scale = 1.0f / sheets_sum.weight;
		result->sheet_color.red = sheets_sum.color.red * sheets_scale;
		result->sheet_color.green = sheets_sum.color.green * sheets_scale;
		result->sheet_color.blue = sheets_sum.color.blue * sheets_scale;
		result->secondary_sheet_color.red = sheets_sum.secondary_color.red * sheets_scale;
		result->secondary_sheet_color.green = sheets_sum.secondary_color.green * sheets_scale;
		result->secondary_sheet_color.blue = sheets_sum.secondary_color.blue * sheets_scale;
		result->minimum_sheet_amount = sheets_sum.minimum_amount * sheets_scale;
		result->maximum_sheet_amount = sheets_sum.maximum_amount * sheets_scale;
		result->sheet_start_distance = sheets_sum.start_distance * sheets_scale;
		result->sheet_end_distance = sheets_sum.end_distance * sheets_scale;
	}
	// The fraction left uncovered by gamma-contributing clusters reduces the influence of the averaged gamma.
	if (gamma_sum.total_weight > 0.0f)
	{
		real gamma_scale = 1.0f / gamma_sum.total_weight;
		result->gamma_weight = fog_weight_pin((1.0f - gamma_sum.remaining_weight) * gamma_sum.weighted_gamma_weight * gamma_scale);
		result->brightness_threshold = fog_weight_pin(gamma_sum.weighted_brightness_threshold * gamma_scale);
		result->bloom_strength = fog_weight_pin(gamma_sum.weighted_bloom_strength * gamma_scale);
		result->target_gamma = gamma_sum.weighted_gamma * gamma_scale;
	}
}

// Adds fog sheet settings (two colors, minimum and maximum amounts, start and end distances) to the weighted
// sum with blend_weight clamped to 0 through 1. The caller divides by the accumulated weight.
// accumulator->remaining starts at 1 and tracks the fraction left uncovered by successive contributions.
// @retail 0x1317a0
void fog_accumulate_sheet_settings(const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount,
	real start_distance, real end_distance, real blend_weight, s_fog_sheet_accumulator *accumulator)
{
	if (blend_weight < 0.0f)
	{
		blend_weight = 0.0f;
	}
	else if (blend_weight > 1.0f)
	{
		blend_weight = 1.0f;
	}
	accumulator->color.red += sheet_color[0] * blend_weight;
	accumulator->color.green += sheet_color[1] * blend_weight;
	accumulator->color.blue += sheet_color[2] * blend_weight;
	accumulator->secondary_color.red += secondary_sheet_color[0] * blend_weight;
	accumulator->secondary_color.green += secondary_sheet_color[1] * blend_weight;
	accumulator->secondary_color.blue += secondary_sheet_color[2] * blend_weight;
	accumulator->minimum_amount += minimum_amount * blend_weight;
	accumulator->maximum_amount += maximum_amount * blend_weight;
	accumulator->start_distance += start_distance * blend_weight;
	accumulator->end_distance += end_distance * blend_weight;
	accumulator->weight += blend_weight;
	accumulator->remaining *= 1.0f - blend_weight;
}

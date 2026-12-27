// @flags /O2 /arch:SSE /Gr
/* Selects a sky for a cluster and blends its fog layers for the current view direction.
   Start at cluster_choose_fog_sky for the choice of sky and sky_get_fog_for_direction for the blend. */

#include "map_tags_and_load_progress.h"
#include "base_definitions.h"
#include "globals.h"
#include "cluster_sky_fog.h"
#include "vector_angle_and_perpendicular.h"
#include "layout_checks.h"
#include "fog_records.h"
#include "scenario_skies.h"
#include "normalize3d.h"
#include "value_limits.h"
#include <string.h>

#define k_structure_has_sky_flag 1
#define k_sky_disallow_default_flag 0x10
#define k_pi 3.1415927410125732422f

enum e_sky_fog_layer
{
	_sky_fog_layer_first = 0,
	_sky_fog_layer_second,
	_sky_fog_layer_third,
	k_sky_fog_layer_count
};

// Return the sky tag and write its scenario index to sky_index. An explicit fog sky
// in range wins even if its tag is NONE. An out-of-range choice goes straight to
// the structure fallback. Only NONE lets the cluster's visible sky try first.
// @retail 0x130f60
long cluster_choose_fog_sky(s_level_cluster const *cluster, long *sky_index)
{
	s_loaded_scenario *scenario = g_scenario;
	long result = NONE;
	*sky_index = NONE;

	if (cluster->fog_sky_index != NONE)
	{
		if (cluster->fog_sky_index >= 0 && cluster->fog_sky_index < scenario->sky_count)
		{
			s_tag_reference *entry = &scenario->skies[cluster->fog_sky_index];
			*sky_index = cluster->fog_sky_index;
			result = entry->tag_index;
			goto done;
		}
	}
	else
	{
		if (cluster->sky_index != NONE && cluster->sky_index >= 0 &&
			cluster->sky_index < scenario->sky_count)
		{
			s_tag_reference *entry = &scenario->skies[cluster->sky_index];
			if (entry->tag_index != NONE &&
				!(((s_sky_tag *)g_tag_instances[entry->tag_index & k_tag_index_mask].bytes)->flags & k_sky_disallow_default_flag))
			{
				*sky_index = cluster->sky_index;
				result = entry->tag_index;
				goto done;
			}
		}
	}

	s_structure_bsp_reference *structure = &scenario->structure_references[g_scenario_loaded_structure];
	if (structure->flags & k_structure_has_sky_flag)
	{
		short index = structure->sky_index;
		if (index != NONE && index >= 0 && index < scenario->sky_count)
		{
			s_tag_reference *entry = &scenario->skies[index];
			if (entry->tag_index != NONE)
			{
				*sky_index = index;
				result = entry->tag_index;
			}
		}
	}

done:
	return result;
}

/* A fog that is strongest up to angle_start away from its direction and gone at angle_end. The weights are
   its shares in the three fogs of the sky. */
struct s_fog_direction_sample
{
	color3f color;
	real intensity;
	real distance;
	real end_distance;
	real angle_start;
	real angle_end;
	real weights[k_sky_fog_layer_count];
};

struct s_fog_base_layer
{
	color3f color;
	real intensity;
	real distance;
	real end_distance;
};

CHECK_SIZE(s_fog_direction_sample, 0x2c);
CHECK_SIZE(s_fog_base_layer, 0x18);

// Writes the unit vector for a heading and an elevation. Keep the angle pair together for the original compiler.
__forceinline void fog_direction_from_angles(vector3f *out, s_angle_pair const *angles)
{
#if GAME_BUILD
	double pitch_cosine = cos(angles->elevation); /* not rounded to a real, as in the original */
	out->i = (real)(cos(angles->heading) * pitch_cosine);
	out->j = (real)(sin(angles->heading) * pitch_cosine);
#else
	real pitch_cosine = (real)cos(angles->elevation);
	out->i = (real)cos(angles->heading) * pitch_cosine;
	out->j = (real)sin(angles->heading) * pitch_cosine;
#endif
	out->k = (real)sin(angles->elevation);
}

// Reverses the horizontal part of a direction and drops the vertical part. The result is not normalized.
__forceinline void fog_planar_opposite(vector3f *out, vector3f const *in)
{
	out->i = -in->i;
	out->j = -in->j;
	out->k = 0.0f;
}

__forceinline void fog_color_add_scaled(color3f const *base, color3f const *added, real scale, color3f *result)
{
	result->red = base->red + added->red * scale;
	result->green = base->green + added->green * scale;
	result->blue = base->blue + added->blue * scale;
}

// Add each sample at its full clamped weight. Only the base fog's remaining share
// shrinks with each sample, so the total weight can exceed one.
__forceinline void fog_accumulate(s_fog_accumulator *out, color3f const *color, real intensity,
	real distance, real end_distance, real weight)
{
	weight = weight < 0.0f ? 0.0f : (weight > 1.0f ? 1.0f : weight);
	fog_color_add_scaled(&out->color, color, weight, &out->color);
	out->intensity += intensity * weight;
	out->start_distance += distance * weight;
	out->end_distance += end_distance * weight;
	out->weight += weight;
	out->remaining *= 1.0f - weight;
}

// Adds the third base layer's color and intensity with fixed start and end distances of 0 and 1.
__forceinline void fog_accumulate_colored(s_fog_accumulator *out, s_fog_base_layer const *layer, real weight)
{
	fog_accumulate(out, &layer->color, layer->intensity, 0.0f, 1.0f, weight);
}

__forceinline void fog_accumulate_layer(s_fog_accumulator *out, s_fog_base_layer const *layer, real weight)
{
	fog_accumulate(out, &layer->color, layer->intensity, layer->distance, layer->end_distance, weight);
}

__forceinline void fog_accumulate_sample(s_fog_accumulator *out, s_fog_direction_sample const *sample, real weight)
{
	fog_accumulate(out, &sample->color, sample->intensity, sample->distance, sample->end_distance, weight);
}

// Blend directional samples with the sky's three base fogs. The caller divides
// each layer's sums by its total weight when that weight is positive.
// @retail 0x131030
void sky_get_fog_for_direction(long tag_index, vector3f const *view_direction,
	s_fog_accumulator *first, s_fog_accumulator *second, s_fog_accumulator *third)
{
	// Each layer starts with its whole weight available to the base fog.
	s_sky_tag *tag = (s_sky_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	memset(first, 0, sizeof(*first));
	first->remaining = 1.0f;
	memset(second, 0, sizeof(*second));
	second->remaining = 1.0f;
	memset(third, 0, sizeof(*third));
	third->remaining = 1.0f;

	// Use the light vector when present. Otherwise derive it from heading and elevation.
	// The opposite direction uses only the horizontal components.
	for (long i = 0; i < tag->light_count; i++)
	{
		s_sky_light *source = &tag->lights[i];
		vector3f direction = source->direction;
		vector3f opposite;
		if (direction.i == 0.0f && direction.j == 0.0f && direction.k == 0.0f)
		{
			s_angle_pair opposite_angles = source->angles;
			opposite_angles.heading += k_pi;
			opposite_angles.elevation = 0.0f;
			fog_direction_from_angles(&direction, &source->angles);
			fog_direction_from_angles(&opposite, &opposite_angles);
		}
		else
		{
			fog_planar_opposite(&opposite, &direction);
			normalize3d(&opposite);
		}

		// Each side uses only its first sample. Fade it between the two limiting angles.
		if (length_sq3f(&direction) > 0.0f)
		{
			for (long side = 0; side < k_fog_direction_side_count; side++)
			{
				s_fog_direction_sample *sample;
				real angle;
				switch (side)
				{
				case _fog_direction_side_primary:
					sample = source->samples[_fog_direction_side_primary].count > 0 ?
						source->samples[_fog_direction_side_primary].entries : NULL;
					angle = vector3f_angle_between(&direction, view_direction);
					break;
				case _fog_direction_side_opposite:
					sample = source->samples[_fog_direction_side_opposite].count > 0 ?
						source->samples[_fog_direction_side_opposite].entries : NULL;
					angle = vector3f_angle_between(&opposite, view_direction);
					break;
				default:
					continue;
				}
				if (sample && sample->angle_end > sample->angle_start)
				{
					real weight = PIN((angle - sample->angle_end) / (sample->angle_start - sample->angle_end), 0.0f, 1.0f);
					fog_accumulate_sample(first, sample, sample->weights[_sky_fog_layer_first] * weight);
					fog_accumulate_sample(second, sample, sample->weights[_sky_fog_layer_second] * weight);
					fog_accumulate_sample(third, sample, sample->weights[_sky_fog_layer_third] * weight);
				}
			}
		}
	}

	// The two distance layers share the product of their remainders. The color
	// layer keeps its own. Even an absent base layer contributes to the divisor.
	real remaining = first->remaining * second->remaining;
	real third_remaining = third->remaining;
	if (tag->first_distance_layer_count > 0)
		fog_accumulate_layer(first, tag->first_distance_layer, remaining);
	else
		first->weight += remaining;
	if (tag->second_distance_layer_count > 0)
		fog_accumulate_layer(second, tag->second_distance_layer, remaining);
	else
		second->weight += remaining;
	if (tag->color_layer_count > 0)
		fog_accumulate_colored(third, tag->color_layer, third_remaining);
	else
		third->weight += third_remaining;
}

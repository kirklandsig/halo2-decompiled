// @flags /O2 /arch:SSE /Gr
/* Selects a sky for a cluster and blends its fog layers for the current view direction. */

#include "base_definitions.h"
#include "globals.h"
#include "cluster_sky_fog.h"
#include "vector_angle_and_perpendicular.h"
#include "layout_checks.h"
#include "fog_records.h"
#include "scenario_skies.h"
#include "normalize3d.h"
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

enum e_fog_direction_side
{
	_fog_direction_side_primary = 0,
	_fog_direction_side_opposite,
	k_fog_direction_side_count
};

// The scenario can supply a fallback sky for a whole structure.
struct s_structure_sky_view
{
	byte unknown00[0x3c];
	byte flags;
	byte unknown3d[3];
	short sky_index;
	byte unknown42[2];
};
CHECK_SIZE(s_structure_sky_view, 0x44);
CHECK_OFFSET(s_structure_sky_view, sky_index, 0x40);

// The cluster can choose a different sky for fog from the one drawn overhead.
struct s_palette_owner
{
	byte unknown00[0x6c];
	char fog_sky_index;
	byte unknown6d;
	char sky_index;
};
CHECK_OFFSET(s_palette_owner, fog_sky_index, 0x6c);
CHECK_OFFSET(s_palette_owner, sky_index, 0x6e);

// Return the sky tag and write its scenario index to sky_index. An explicit fog sky
// in range wins even if its tag is NONE. An out-of-range choice goes straight to
// the structure fallback. Only NONE lets the cluster's visible sky try first.
// @retail 0x130f60
long cluster_choose_fog_sky(s_palette_owner const *cluster, long *sky_index)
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
				!(((s_sky_tag *)g_tag_instances[entry->tag_index & 0xffff].bytes)->flags & k_sky_disallow_default_flag))
			{
				*sky_index = cluster->sky_index;
				result = entry->tag_index;
				goto done;
			}
		}
	}

	s_structure_sky_view *structure = &((s_structure_sky_view *)scenario->structures)[g_scenario_loaded_structure];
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

struct s_fog_angles
{
	real yaw;
	real pitch;
};

struct s_fog_sample_set
{
	long count;
	s_fog_direction_sample *entries;
};

/* A direction with a fog of its own: samples[0] lies around it and samples[1] around the opposite side of the
   horizon. The angles count when the direction is zero. */
struct s_fog_direction
{
	vector3f direction;
	s_fog_angles angles;
	byte unknown14[8];
	s_fog_sample_set samples[k_fog_direction_side_count];
	byte unknown2c[8];
};
CHECK_SIZE(s_fog_direction_sample, 0x2c);
CHECK_SIZE(s_fog_sample_set, 8);
CHECK_SIZE(s_fog_direction, 0x34);
CHECK_OFFSET(s_fog_direction, samples, 0x1c);

struct s_fog_base_layer
{
	color3f color;
	real intensity;
	real distance;
	real end_distance;
};

// Each light in the sky tag also defines a direction for fog samples.
struct s_fog_direction_tag
{
	byte unknown00[0x48];
	long first_count;
	s_fog_base_layer *first;
	long second_count;
	s_fog_base_layer *second;
	long third_count;
	s_fog_base_layer *third;
	byte unknown60[0x18];
	long direction_count;
	s_fog_direction *directions;
};
CHECK_SIZE(s_fog_base_layer, 0x18);
CHECK_OFFSET(s_fog_direction_tag, first_count, 0x48);
CHECK_OFFSET(s_fog_direction_tag, directions, 0x7c);

// Keep the angle pair together for the original compiler.
__forceinline void fog_direction_from_angles(vector3f *out, s_fog_angles const *angles)
{
#if GAME_BUILD
	double pitch_cosine = cos(angles->pitch); /* not rounded to a real, as in the original */
	out->i = (real)(cos(angles->yaw) * pitch_cosine);
	out->j = (real)(sin(angles->yaw) * pitch_cosine);
#else
	real pitch_cosine = (real)cos(angles->pitch);
	out->i = (real)cos(angles->yaw) * pitch_cosine;
	out->j = (real)sin(angles->yaw) * pitch_cosine;
#endif
	out->k = (real)sin(angles->pitch);
}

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
	out->distance += distance * weight;
	out->end_distance_or_depth += end_distance * weight;
	out->weight += weight;
	out->remaining *= 1.0f - weight;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

// The third base layer supplies color and intensity with fixed distance values.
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
// the sums for each layer by its total weight.
// @retail 0x131030
void sky_get_fog_for_direction(long tag_index, vector3f const *view_direction,
	s_fog_accumulator *first, s_fog_accumulator *second, s_fog_accumulator *third)
{
	// Each layer starts with its whole weight available to the base fog.
	s_fog_direction_tag *tag = (s_fog_direction_tag *)g_tag_instances[tag_index & 0xffff].bytes;
	memset(first, 0, sizeof(*first));
	first->remaining = 1.0f;
	memset(second, 0, sizeof(*second));
	second->remaining = 1.0f;
	memset(third, 0, sizeof(*third));
	third->remaining = 1.0f;

	// Use the light vector when present. Otherwise derive it from yaw and pitch.
	// The opposite direction uses only the horizontal components.
	for (long i = 0; i < tag->direction_count; i++)
	{
		s_fog_direction *source = &tag->directions[i];
		vector3f direction = source->direction;
		vector3f opposite;
		if (direction.i == 0.0f && direction.j == 0.0f && direction.k == 0.0f)
		{
			s_fog_angles opposite_angles = source->angles;
			opposite_angles.yaw += k_pi;
			opposite_angles.pitch = 0.0f;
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
	if (tag->first_count > 0)
		fog_accumulate_layer(first, tag->first, remaining);
	else
		first->weight += remaining;
	if (tag->second_count > 0)
		fog_accumulate_layer(second, tag->second, remaining);
	else
		second->weight += remaining;
	if (tag->third_count > 0)
		fog_accumulate_colored(third, tag->third, third_remaining);
	else
		third->weight += third_remaining;
}

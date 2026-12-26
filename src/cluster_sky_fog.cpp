// @flags /O2 /arch:SSE /Gr
/* Selects a sky for a cluster and blends its fog layers for the current view direction. */

#include "base_definitions.h"
#include "globals.h"
#include "cluster_sky_fog.h"
#include "vector_angle_and_perpendicular.h"
#include "layout_checks.h"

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

/* an element of the scenario's list of skies: a tag reference */
struct s_scenario_palette_entry
{
	byte unknown00[4];
	long tag_index;
};

/* one of the scenario's structures; flag bit 0 lets it name a sky for its clusters */
struct s_palette_source_view
{
	byte unknown00[0x3c];
	byte flags;
	byte unknown3d[3];
	short palette_index;
	byte unknown42[2];
};

struct s_scenario_palette_view
{
	byte unknown000[8];
	long palette_count;
	s_scenario_palette_entry *palette;
	byte unknown010[0x214 - 0x10];
	s_palette_source_view *sources;
};

/* a cluster as read here: its own sky, and the one to use if it has none */
struct s_palette_owner
{
	byte unknown00[0x6c];
	char palette_index;
	byte unknown6d;
	char default_palette_index;
};

/* Flag bit 4 rules out this sky as a cluster's default. */
struct s_palette_tag_view
{
	byte unknown00[0x10];
	byte flags;
};

// Returns the fog sky tag and writes its scenario slot to palette_index. An in-range cluster slot wins
// even if its tag is NONE. Only a cluster slot of NONE allows the default sky, which must have bit 4 clear.
// The last choice is the structure's sky. If no slot is selected, both outputs are NONE.
// @retail 0x130f60
long cluster_choose_fog_sky(s_palette_owner const *owner, long *palette_index)
{
	s_scenario_palette_view *scenario = (s_scenario_palette_view *)g_scenario;
	long result = NONE;
	*palette_index = NONE;

	if (owner->palette_index != NONE)
	{
		if (owner->palette_index >= 0 && owner->palette_index < scenario->palette_count)
		{
			s_scenario_palette_entry *entry = &scenario->palette[owner->palette_index];
			*palette_index = owner->palette_index;
			result = entry->tag_index;
			goto done;
		}
	}
	else
	{
		if (owner->default_palette_index != NONE && owner->default_palette_index >= 0 && owner->default_palette_index < scenario->palette_count)
		{
			s_scenario_palette_entry *entry = &scenario->palette[owner->default_palette_index];
			if (entry->tag_index != NONE && !(((s_palette_tag_view *)g_tag_instances[entry->tag_index & 0xffff].bytes)->flags & k_sky_disallow_default_flag))
			{
				*palette_index = owner->default_palette_index;
				result = entry->tag_index;
				goto done;
			}
		}
	}

	s_palette_source_view *source = &scenario->sources[g_scenario_loaded_structure];
	if (source->flags & k_structure_has_sky_flag)
	{
		short index = source->palette_index;
		if (index != NONE && index >= 0 && index < scenario->palette_count)
		{
			s_scenario_palette_entry *entry = &scenario->palette[index];
			if (entry->tag_index != NONE)
			{
				*palette_index = index;
				result = entry->tag_index;
			}
		}
	}

done:
	return result;
}

#include "real_math_types.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>

/* A sum of fogs, each multiplied by its weight; dividing by weight gives the average. remaining is the share
   that the fogs added so far leave open. */
struct s_fog_accumulator
{
	color3f color;
	real intensity;
	real distance;
	real height;
	real weight;
	real remaining;
};

/* A fog that is strongest up to angle_start away from its direction and gone at angle_end. The weights are
   its shares in the three fogs of the sky. */
struct s_fog_direction_sample
{
	color3f color;
	real intensity;
	real distance;
	real height;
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
CHECK_SIZE(s_fog_sample_set, 8);
CHECK_SIZE(s_fog_direction, 0x34);
CHECK_OFFSET(s_fog_direction, samples, 0x1c);
struct s_fog_base_layer
{
	color3f color;
	real intensity;
	real distance;
	real height;
};

/* a sky tag as read here: its three base fogs and its directions */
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
__forceinline void fog_direction_from_angles(vector3f *out, s_fog_angles const *a)
{
#if GAME_BUILD
	double pitch_cosine = cos(a->pitch); /* not rounded to a real, as in the original */
	out->i = (real)(cos(a->yaw) * pitch_cosine);
	out->j = (real)(sin(a->yaw) * pitch_cosine);
#else
	real pitch_cosine = (real)cos(a->pitch);
	out->i = (real)cos(a->yaw) * pitch_cosine;
	out->j = (real)sin(a->yaw) * pitch_cosine;
#endif
	out->k = (real)sin(a->pitch);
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

/* Each fog takes its clamped share of the remaining base fog but adds its full clamped weight to the sum. */
__forceinline void fog_accumulate(s_fog_accumulator *out, color3f const *color, real intensity, real distance, real height, real weight)
{
	weight = weight < 0.0f ? 0.0f : (weight > 1.0f ? 1.0f : weight);
	fog_color_add_scaled(&out->color, color, weight, &out->color);
	out->intensity += intensity * weight;
	out->distance += distance * weight;
	out->height += height * weight;
	out->weight += weight;
	out->remaining *= 1.0f - weight;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
/* The third base layer always contributes a distance of 0 and a height of 1. */
__forceinline void fog_accumulate_colored(s_fog_accumulator *out, s_fog_base_layer const *layer, real weight)
{
	fog_accumulate(out, &layer->color, layer->intensity, 0.0f, 1.0f, weight);
}
__forceinline void fog_accumulate_layer(s_fog_accumulator *out, s_fog_base_layer const *layer, real weight)
{
	fog_accumulate(out, &layer->color, layer->intensity, layer->distance, layer->height, weight);
}
__forceinline void fog_accumulate_sample(s_fog_accumulator *out, s_fog_direction_sample const *sample, real weight)
{
	fog_accumulate(out, &sample->color, sample->intensity, sample->distance, sample->height, weight);
}

// Weights the first sample on each side of each direction by its angle to the view. The first two base
// layers each get the product of their remaining shares. The third gets its own share. Missing base layers
// still add weight. The caller divides each layer's sums by its weight.
// @retail 0x131030
void sky_get_fog_for_direction(long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second, s_fog_accumulator *third)
{
	s_fog_direction_tag *tag = (s_fog_direction_tag *)g_tag_instances[tag_index & 0xffff].bytes;
	memset(first, 0, sizeof(*first));
	first->remaining = 1.0f;
	memset(second, 0, sizeof(*second));
	second->remaining = 1.0f;
	memset(third, 0, sizeof(*third));
	third->remaining = 1.0f;
	for (long i = 0; i < tag->direction_count; i++)
	{
		s_fog_direction *source = &tag->directions[i];
		vector3f direction = source->direction;
		vector3f opposite;
		if (direction.i == 0.0f && direction.j == 0.0f && direction.k == 0.0f)
		{
			s_fog_angles angles = source->angles;
			angles.yaw += k_pi;
			angles.pitch = 0.0f;
			fog_direction_from_angles(&direction, &source->angles);
			fog_direction_from_angles(&opposite, &angles);
		}
		else
		{
			fog_planar_opposite(&opposite, &direction);
			normalize3d(&opposite);
		}
		if (length_sq3f(&direction) > 0.0f)
		{
			for (long j = 0; j < k_fog_direction_side_count; j++)
			{
				s_fog_direction_sample *sample;
				real angle;
				switch (j)
				{
				case _fog_direction_side_primary:
					sample = source->samples[_fog_direction_side_primary].count > 0 ? source->samples[_fog_direction_side_primary].entries : NULL;
					angle = vector3f_angle_between(&direction, view_direction);
					break;
				case _fog_direction_side_opposite:
					sample = source->samples[_fog_direction_side_opposite].count > 0 ? source->samples[_fog_direction_side_opposite].entries : NULL;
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

/* Each sky supplies lights, lens flares, fog and brightness settings for the view.
   A cluster can choose separate skies for the view and the fog by index in the scenario's list. */

#ifndef SCENARIO_SKIES_H
#define SCENARIO_SKIES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "tag_links.h"
#include <stddef.h>
#include "layout_checks.h"

/* The scenario can supply the first sky to clusters with no sky of their own. */
enum { k_scenario_first_sky_is_default_flag = 2 };

enum { k_sky_has_clear_color_flag = 0x20 };

/* The heading and elevation of a sky light, in radians. */
struct s_angle_pair
{
	real heading;
	real elevation;
};

/* A sky light's color and strength. Object lighting reads only the first entry of each light.
   Hovering or flying vehicles, flying bipeds and flying creatures can use it when surface lighting fails. */
struct s_sky_light_power
{
	byte unknown00[4];
	color3f color;
	real power;
};
CHECK_OFFSET(s_sky_light_power, power, 0x10);

/* Fog blends the samples toward a light with those on the opposite side of the horizon. */
enum e_fog_direction_side
{
	_fog_direction_side_primary = 0,
	_fog_direction_side_opposite,
	k_fog_direction_side_count
};

struct s_fog_direction_sample;
struct s_fog_base_layer;

/* The fog samples for one side of a sky light. */
struct s_fog_sample_set
{
	long count;
	s_fog_direction_sample *entries;
};

CHECK_SIZE(s_fog_sample_set, 8);

/* A directional light in the sky tag. Its angles point toward the light. The two sets of fog
   samples face the light and the opposite side of the horizon. */
struct s_sky_light
{
	vector3f direction; /* Fog sampling uses the angles if this vector is zero. */
	s_angle_pair angles;
	byte unknown14[4];
	long lens_flare_index; /* NONE skips the flare. */
	s_fog_sample_set samples[k_fog_direction_side_count]; /* Fog sampling reads the first entry of each set. */
	long power_count;
	s_sky_light_power *powers;
};
CHECK_SIZE(s_sky_light, 0x34);
CHECK_OFFSET(s_sky_light, samples, 0x1c);
CHECK_OFFSET(s_sky_light, angles, 0xc);
CHECK_OFFSET(s_sky_light, lens_flare_index, 0x18);

/* The sky tag also holds the fog layers read by sky_get_fog_for_direction. */
struct s_sky_tag
{
	byte unknown00[4];
	long render_model_index; /* NONE if there is no sky model. */
	byte unknown08[8];
	byte flags; /* Controls the clear color and whether fog can default to the visible sky. */
	byte unknown11[0x14 - 0x11];
	real scale; /* Scale of the sky model. */
	real camera_position_scale; /* Share of the camera's movement applied to the sky model. */
	byte unknown1c[0x34 - 0x1c];
	color3f ambient_color; /* Used if there are no lights or the ray along their combined direction misses the sky. */
	byte unknown40[4];
	real fog_blend_distance;  /* World units, capped at ten. Nonpositive values use the default. */
	/* The base fogs. Only the first entry of each array is used. The two distance layers thicken between the
	   distances in their entries, while the color layer has fixed distances. */
	long first_distance_layer_count;
	s_fog_base_layer *first_distance_layer;
	long second_distance_layer_count;
	s_fog_base_layer *second_distance_layer;
	long color_layer_count;
	s_fog_base_layer *color_layer;
	long fog_sheet_count;
	struct s_fog_sheet_settings *fog_sheets;
	real gamma_weight; /* A nonpositive weight leaves this sky out of the gamma and bloom blend. */
	real brightness_threshold;
	real bloom_strength;
	real gamma; /* Zero counts as one. */
	long light_count;
	s_sky_light *lights;
	real heading;  /* Sky rotation in radians. */
	byte unknown84[0xa0 - 0x84];
	vector3f clear_color; /* Used with k_sky_has_clear_color_flag. */
};
CHECK_OFFSET(s_sky_tag, first_distance_layer_count, 0x48);
CHECK_OFFSET(s_sky_tag, lights, 0x7c);
CHECK_OFFSET(s_sky_tag, flags, 0x10);
CHECK_OFFSET(s_sky_tag, scale, 0x14);
CHECK_OFFSET(s_sky_tag, camera_position_scale, 0x18);
CHECK_OFFSET(s_sky_tag, ambient_color, 0x34);
CHECK_OFFSET(s_sky_tag, fog_blend_distance, 0x44);
CHECK_OFFSET(s_sky_tag, fog_sheet_count, 0x60);
CHECK_OFFSET(s_sky_tag, gamma_weight, 0x68);
CHECK_OFFSET(s_sky_tag, light_count, 0x78);
CHECK_OFFSET(s_sky_tag, heading, 0x80);
CHECK_OFFSET(s_sky_tag, clear_color, 0xa0);

/* Returns the tag of a sky in the scenario's list, or NULL for an index out of range or a sky with no tag. */
__forceinline s_sky_tag *scenario_sky_at_index(short index)
{
	s_loaded_scenario *scenario = g_scenario;
	long tag_index = NONE;
	if (index >= 0)
	{
		long count = scenario->sky_count;
		if (index < count)
			tag_index = scenario->skies[index].tag_index;
	}
	byte *result = NULL;
	if (tag_index != NONE)
		result = g_tag_instances[tag_index & k_tag_index_mask].bytes;
	return (s_sky_tag *)result;
}

#endif

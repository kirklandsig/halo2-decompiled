/* The skies of the scenario. A cluster and a view name their sky by its place in the scenario's list. */

#ifndef SCENARIO_SKIES_H
#define SCENARIO_SKIES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "tag_links.h"
#include <stddef.h>
#include "layout_checks.h"

/* A direction, in radians */
struct s_angle_pair
{
	real heading;
	real elevation;
};

/* The color and the strength of a light of the sky, for objects without baked light around them */
struct s_sky_light_power
{
	byte unknown00[4];
	color3f color;
	real power;
};
CHECK_OFFSET(s_sky_light_power, power, 0x10);

/* A light of a sky. angles lead toward it. */
struct s_sky_light
{
	byte unknown00[0xc];
	s_angle_pair angles;
	byte unknown14[4];
	long lens_flare_index;
	byte unknown1c[0x2c - 0x1c];
	long power_count;
	s_sky_light_power *powers;
};
CHECK_SIZE(s_sky_light, 0x34);
CHECK_OFFSET(s_sky_light, angles, 0xc);
CHECK_OFFSET(s_sky_light, lens_flare_index, 0x18);

/* A flag of the scenario: clusters without a sky show the first one. */
enum { k_scenario_first_sky_is_default_flag = 2 };

enum { k_sky_has_clear_color_flag = 0x20 };

/* The tag of a sky */
struct s_sky_tag
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[8];
	byte flags;
	byte unknown11[0x34 - 0x11];
	color3f ambient_color;  /* for objects that no light of the sky reaches */
	byte unknown40[4];
	real fog_blend_distance;  /* or 0 for g_fog_default_blend_distance */
	byte unknown48[0x60 - 0x48];
	long fog_sheet_count;
	struct s_fog_sheet_settings *fog_sheets;
	real gamma_weight;  /* 0 leaves the brightness of the picture alone */
	real brightness_threshold;
	real bloom_strength;
	real gamma;
	long light_count;
	s_sky_light *lights;
	real heading;  /* turns the lights with the sky */
	byte unknown84[0xa0 - 0x84];
	vector3f clear_color;
};
CHECK_OFFSET(s_sky_tag, flags, 0x10);
CHECK_OFFSET(s_sky_tag, ambient_color, 0x34);
CHECK_OFFSET(s_sky_tag, fog_blend_distance, 0x44);
CHECK_OFFSET(s_sky_tag, fog_sheet_count, 0x60);
CHECK_OFFSET(s_sky_tag, gamma_weight, 0x68);
CHECK_OFFSET(s_sky_tag, light_count, 0x78);
CHECK_OFFSET(s_sky_tag, heading, 0x80);
CHECK_OFFSET(s_sky_tag, clear_color, 0xa0);

/* Return NULL for an out-of-range sky index or a sky with no tag. */
__forceinline s_sky_tag *scenario_get_sky(short index)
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
		result = g_tag_instances[tag_index & 0xffff].bytes;
	return (s_sky_tag *)result;
}

#endif

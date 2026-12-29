/* Object shadows share a light definition. For each object, object_shadow_render adjusts
   the width and the near and far distances of the light to fit the object's bounds. */

#ifndef SHADOW_LIGHT_DEFINITION_H
#define SHADOW_LIGHT_DEFINITION_H

#include "light_datum.h"
#include "layout_checks.h"
#include "base_definitions.h"

enum
{
	k_shadow_light_color_and_intensity_values = 8,
	k_shadow_light_tag_words = 2
};

/* The initial values of the shadow light, in the layout of a light tag.
   Object shadows use s_light_settings for the cone. These defaults group the colors and
   intensities for initialization and include the shader reference after the settings.
   The shadow light starts with index78 set to NONE and both value84 and valueac set to 1.0f.
   Their purposes are unknown. s_light_settings leaves the same bytes unnamed. */
struct s_light_definition_defaults
{
	dword flags;
	short kind;
	byte unknown06[0x10 - 6];
	real shadow_size_bias;
	short shadow_filter_mode;
	byte unknown16[0x20 - 0x16];
	/* The cone stores width, height relative to width, angle in radians, then near and far distances. */
	s_light_cone cone;
	byte unknown34[0x24];
	/* The two primary colors, then the two intensities of s_light_settings. */
	real primary_colors_and_intensities[k_shadow_light_color_and_intensity_values];
	long index78;  /* Set to NONE along with bitmap_index. */
	long bitmap_index;  /* NONE for the shadow light. */
	union
	{
		long shader_switch_3_long;  /* The initializer sets the whole word. */
		short shader_switch_3;
	};
	real value84;
	byte unknown88[6];  /* Includes s_light_settings::shader_switch_2 at 0x8a. */
	short projection_mode;  /* e_light_projection_mode. The shadow light scales depth from the near to the far plane. */
	long flare_reference[k_shadow_light_tag_words];  /* Lens flare tag and index. */
	real minimum_radius;
	long beam_reference[k_shadow_light_tag_words];  /* Beam tag and index. */
	byte unknowna4[8];  /* Starts with s_light_settings::game_mode_restriction. */
	real valueac;
	byte unknownb0[0x2c];
	/* The tag group and index start at zero, so light_apply_shader_constants skips the light's own shader. */
	dword shader_tag;
	long shader_index;
};

/* The renderer initializes the defaults here and reads the same bytes as an s_light_settings or an
   s_light_projection_definition. */
struct s_shadow_light_definition_data
{
	union
	{
		s_light_definition_defaults defaults;
		byte data[sizeof(s_light_definition_defaults)];
	};
};

CHECK_OFFSET(s_light_definition_defaults, shadow_size_bias, 0x10);
CHECK_OFFSET(s_light_definition_defaults, shadow_filter_mode, 0x14);
CHECK_LAYOUT(offsetof(s_light_definition_defaults, cone) == 0x20 &&
	offsetof(s_light_definition_defaults, shader_switch_3) == offsetof(s_light_settings, shader_switch_3) &&
	offsetof(s_light_definition_defaults, projection_mode) == 0x8e &&
	offsetof(s_light_definition_defaults, shader_tag) == 0xdc &&
	sizeof(s_light_definition_defaults) == 0xe4);

CHECK_OFFSET(s_shadow_light_definition_data, data, 0x0);
CHECK_SIZE(s_shadow_light_definition_data, 0xe4);

extern s_shadow_light_definition_data g_shadow_light_definition_data;

#endif

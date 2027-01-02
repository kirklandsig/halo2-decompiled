/* A lens flare places images along a line across the view. A visibility slot holds the light's
   position, direction and strength. The renderer saves up to four glows for a later pass. */

#ifndef LENS_FLARES_H
#define LENS_FLARES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum
{
	_lens_flare_element_turns_with_angle_bit = 0,  /* adds the flare's angle on the screen */
	_lens_flare_element_scales_by_depth_bit = 1,  /* so that it keeps its size on the screen */
	_lens_flare_element_shrinks_when_covered_bit = 2,
	_lens_flare_element_tests_depth_bit = 3,
	_lens_flare_element_keeps_its_color_bit = 4,  /* without the color of the flare */
	/* A visibility slot can have a link to a second one, for a second test, whose visibility multiplies its own.
	   With this flag opacity uses the slot's own visibility. Zero opacity on the curve still hides all
	   images, as does zero linked visibility if the flare tests visibility. */
	_lens_flare_element_ignores_link_bit = 5,
};
#define LENS_FLARE_ELEMENT_FLAG(bit) (1 << (bit))

/* What turns the first image of a flare. The word before "about" is the vector whose angle turns it: view is the
   camera's forward axis, flare the reversed direction of the flare and sight_line the line from the camera to the
   flare. The word after "about" gives the axes that the angle is measured against. For view these are the camera's
   forward and right axes, for flare its reversed direction and the part of the camera's right axis perpendicular to it.
   The sight line turns the image as the viewer moves around the flare, the others as the viewer looks around. */
enum e_lens_flare_angle_mode
{
	_lens_flare_angle_none = 0,
	_lens_flare_angle_view_about_flare = 1,
	_lens_flare_angle_flare_about_view = 2,
	_lens_flare_angle_sight_line_about_flare = 3,
	_lens_flare_angle_sight_line_about_view = 4,
};

/* Where to place the sphere used to test the light's visibility. */
enum e_lens_flare_test_place
{
	_lens_flare_test_toward_viewer = 0,
	_lens_flare_test_along_direction = 1,
	_lens_flare_test_in_place = 2,
};

enum
{
	/* These flags belong to s_lens_flare_definition.flags unless a comment names another field. */
	k_lens_flare_draws_glow_flag = 1,
	k_lens_flare_skips_visibility_test_flag = 2,
	k_lens_flare_hidden_in_third_person_flag = 4,
	k_lens_flare_hidden_in_first_person_flag = 8,
	k_lens_flare_fades_in_faster_flag = 0x10,
	k_lens_flare_fades_out_faster_flag = 0x20,
	k_lens_flare_stores_scale_flag = 0x40,  /* stores a scale in place of color */
	k_lens_flare_hidden_without_strength_flag = 1,  /* in flags_third */
	k_lens_flare_starts_with_level_flag = 1,  /* in timing_flags, otherwise each slot offsets its start time */
};

enum
{
	k_lens_flare_glow_limit = 4,
	k_lens_flare_direction_component_count = 3
};

/* The flare tag can animate opacity, tint and angle. Each nonempty list uses its first curve. */
struct s_lens_flare_curve_list
{
	long count;
	byte *elements;
};

/* One image in the flare tag. Strength from 0 to 1 selects between the lower and upper limits.
   Size gives the half width and half height before scaling. Opacity is clamped to 0 through 1. */
struct s_lens_flare_element
{
	word flags;
	byte unknown02[2];
	short image; /* Bitmap index within image_tag. */
	byte unknown06[2];
	real offset; /* Zero at the light, one at its reflection across the view center. */
	real rotation; /* Degrees. */
	real size_lower;
	real size_upper;
	real opacity_lower;
	real opacity_upper;
	real fade; /* The shader receives one minus fade, clamped to 0 through 1. */
	color3f tint;
};
CHECK_SIZE(s_lens_flare_element, 0x30);

/* The flare tag sets visibility tests, attenuation and the images to draw.
   Equal near and far values disable the corresponding fade. */
struct s_lens_flare_definition
{
	byte unknown00[8];
	/* These thresholds apply to the dot product of the flare direction and the vector to the viewer.
	   The vector keeps its length, so the fade depends on the distance too. */
	real full_strength_projection;
	real zero_strength_projection;
	real test_radius; /* World units before scaling. */
	short test_place; /* e_lens_flare_test_place */
	short second_test_halvings;  /* Zero skips the second test. Values 1 to 6 halve the radius that many times. */
	real near_distance; /* Depth along the camera forward axis in world units. */
	real far_distance;
	byte unknown20[4];
	long image_tag; /* NONE uses the round spot bitmap from the render globals. */
	union
	{
		dword flags;
		struct
		{
			byte flags_low;
			byte unknown29;
			byte flags_third;
		};
		struct
		{
			unsigned short : 4;
			unsigned short fades_in_faster : 1;
			unsigned short fades_out_faster : 1;
		};
	};
	short angle_mode;  /* e_lens_flare_angle_mode */
	byte unknown2e[2];
	real angle_scale; /* Radians the first image turns per half turn of the angle selected by angle_mode. */
	real first_scale_x; /* Only the first image uses these two scales. */
	real first_scale_y;
	short transition;  /* how the flare of an effect fades, for curve_evaluate_transition */
	byte unknown3e[2];
	long entry_count;
	s_lens_flare_element *entries;
	dword timing_flags;
	s_lens_flare_curve_list opacity_curve;
	s_lens_flare_curve_list tint_curve;
	s_lens_flare_curve_list angle_curve; /* Adds half turns to the first image. */
};
CHECK_OFFSET(s_lens_flare_definition, test_radius, 0x10);
CHECK_OFFSET(s_lens_flare_definition, test_place, 0x14);
CHECK_OFFSET(s_lens_flare_definition, second_test_halvings, 0x16);
CHECK_OFFSET(s_lens_flare_definition, near_distance, 0x18);
CHECK_OFFSET(s_lens_flare_definition, flags, 0x28);
CHECK_OFFSET(s_lens_flare_definition, entries, 0x44);
CHECK_SIZE(s_lens_flare_definition, 0x64);

/* The visibility slot normally stores packed ARGB and a strength byte. When the flare stores scale,
   color holds its bits and amount holds alpha. The draw then uses white at full strength. */
struct s_lens_flare_record
{
	long tag;
	point3f position;
	/* Each byte decodes to a component from -1 to 1. */
	byte direction[k_lens_flare_direction_component_count];
	byte amount;
	dword color;
};
CHECK_SIZE(s_lens_flare_record, 0x18);

/* The glow pass needs only the flare tag and world position. */
struct s_saved_lens_flare
{
	long tag;
	point3f position;
};

/* The renderer collects these flares for lens_flares_render_additive in the current view. */
struct s_saved_lens_flare_list
{
	s_saved_lens_flare records[k_lens_flare_glow_limit];
	dword count;
};

extern s_saved_lens_flare_list g_lens_flare_glow_list;

#endif

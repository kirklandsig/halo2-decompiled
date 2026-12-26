/* A lens flare: its definition with the elements that are drawn in a line across the view, and the short record
   that its visibility slot keeps for the draw (lens_flare_record_pack). */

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
	/* uses the slot's own visibility, without the linked slot and the opacity curve */
	_lens_flare_element_ignores_link_bit = 5,
};
#define LENS_FLARE_ELEMENT_FLAG(bit) (1 << (bit))

/* What turns the first element of a flare. The modes that use the viewer's place turn it as the viewer moves
   around it, the others as the viewer looks around. */
enum e_lens_flare_angle_mode
{
	_lens_flare_angle_none = 0,
	_lens_flare_angle_view_about_flare = 1,
	_lens_flare_angle_flare_about_view = 2,
	_lens_flare_angle_sight_line_about_flare = 3,
	_lens_flare_angle_sight_line_about_view = 4,
};

struct s_lens_flare_curve_list { long count; byte *elements; };

/* Rotation is in degrees. */
struct s_lens_flare_element
{
	word flags;
	byte unknown02[2];
	short image;
	byte unknown06[2];
	real offset;
	real rotation;
	real size_lower, size_upper;
	real opacity_lower, opacity_upper;
	real fade;
	color3f tint;
};
CHECK_SIZE(s_lens_flare_element, 0x30);

/* Where the sphere lies whose visible part decides how strong the flare is */
enum e_lens_flare_test_place
{
	_lens_flare_test_toward_viewer = 0,
	_lens_flare_test_along_direction = 1,
	_lens_flare_test_in_place = 2,
};

enum
{
	k_lens_flare_draws_glow_flag = 1,
	k_lens_flare_skips_visibility_test_flag = 2,
	k_lens_flare_hidden_in_third_person_flag = 4,
	k_lens_flare_hidden_in_first_person_flag = 8,
	k_lens_flare_stores_scale_flag = 0x40,  /* its record holds a scale in place of the color */
	k_lens_flare_hidden_without_strength_flag = 1,  /* in flags_third */
	k_lens_flare_starts_with_level_flag = 1,  /* in timing_flags; others start at a time of their own */
};

struct s_lens_flare_definition
{
	byte unknown00[8];
	real near_angle, far_angle;
	real test_radius;
	short test_place;
	short second_test_halvings;  /* the second test of a flare uses a sphere made smaller this many times */
	real near_distance, far_distance;
	byte unknown20[4];
	long image_tag;
	union
	{
		dword flags;
		struct { byte flags_low, unknown29, flags_third; };
	};
	short angle_mode;  /* e_lens_flare_angle_mode */
	byte unknown2e[2];
	real angle_scale;
	real first_scale_x, first_scale_y;
	short transition;  /* how the flare of an effect fades, for curve_evaluate_transition */
	byte unknown3e[2];
	long entry_count;
	s_lens_flare_element *entries;
	dword timing_flags;
	s_lens_flare_curve_list opacity_curve, tint_curve, angle_curve;
};
CHECK_OFFSET(s_lens_flare_definition, test_radius, 0x10);
CHECK_OFFSET(s_lens_flare_definition, test_place, 0x14);
CHECK_OFFSET(s_lens_flare_definition, second_test_halvings, 0x16);
CHECK_OFFSET(s_lens_flare_definition, near_distance, 0x18);
CHECK_OFFSET(s_lens_flare_definition, flags, 0x28);
CHECK_OFFSET(s_lens_flare_definition, entries, 0x44);
CHECK_SIZE(s_lens_flare_definition, 0x64);

/* color holds alpha and color, or the bits of the scale with k_lens_flare_stores_scale_flag. amount is then the
   alpha. */
struct s_lens_flare_record
{
	long tag;
	point3f position;
	byte direction[3];
	byte amount;
	dword color;
};
CHECK_SIZE(s_lens_flare_record, 0x18);

struct s_saved_lens_flare { long tag; point3f position; };
enum { k_lens_flare_glow_limit = 4 };

/* The flares of a view whose glow lens_flares_render_additive draws after all flares. A fifth one is left out. */
struct s_saved_lens_flare_list
{
	s_saved_lens_flare records[k_lens_flare_glow_limit];
	dword count;
};
extern s_saved_lens_flare_list g_lens_flare_glow_list;

#endif

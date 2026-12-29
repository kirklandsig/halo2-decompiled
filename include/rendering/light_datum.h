/* Lights placed in the level, attached to objects or created by effects. s_light_datum is one live light, with
   its own position, colors and reach. s_light_settings is the light tag, which supplies the shape and animation.
   light_shape_compute_extents in dynamic_lights.cpp works out the dimensions that the renderer uses and puts
   them in s_light_shape. */

#ifndef LIGHT_DATUM_H
#define LIGHT_DATUM_H

#include "object_queries.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"

struct s_function_data;

/* The flags of a light. Those of its definition are in render_pass_states.h. */
enum
{
	k_light_datum_enabled_flag = 1,
	k_light_datum_lit_flag = 2,  /* enabled, with a positive radius scale and at least one nonblack color */
	k_light_datum_placed_flag = 4,  /* by the scenario */
	k_light_datum_connected_flag = 8,  /* in the cluster partition */
	k_light_datum_has_lifetime_flag = 0x10,
	_light_datum_placement_flag_bit = 5,  /* copied from the placement */
};

enum e_light_kind
{
	_light_kind_sphere = 0,
	_light_kind_parallel = 1,  /* the sides are parallel */
	_light_kind_widening = 2,  /* from a width of its own at the light */
	_light_kind_cone = 3,  /* from a point */
};

enum { k_light_animation_is_synchronized_flag = 1 };  /* all lights go in step */

enum { k_light_texture_offset_count = 2 };

/* Where a light is, which way it points and how far it reaches. For attachments and effects, endpoint is position
   plus forward. A placed light aims toward its target or along its axis. light_connect_to_map samples points
   from the placed light toward its endpoint. If a sample lies in a cluster, map_entry_point is the first such
   sample and clip_distance is its distance from the light. For rendering, s_light_frame_view starts here
   and reaches through the containing s_light_datum to its texture_offsets. */
struct s_light_frame
{
	point3f position;
	point3f endpoint;
	real clip_distance;
	point3f map_entry_point;
	vector3f forward;
	vector3f up;
	real radius_scale;  /* Applied to sphere radii and cone distances. */
};

/* One entry in g_lights. An attachment has an owner and an effect can have a parent node. Unused object indices
   are NONE. The first sphere bounds the light and the second controls distance fades. The visibility stamp
   keeps a light in several clusters from appearing twice. */
struct s_light_datum
{
	short salt;
	union
	{
		word flags;
		byte flags_low;
	};
	long tag_index;
	long scenario_index;  /* Placement index, or NONE for attachments and effects. */
	long stamp;
	long first_cluster_reference;
	long start_time;  /* Game tick when the effect created the light, otherwise NONE. */
	point3f centre;
	real radius;
	point3f fade_centre;
	real fade_radius;
	point3f location_point;
	s_location location;
	long owner_index;
	long function_name;  /* Object function that blends the colors of an attachment. */
	short attachment_index;  /* Attachment slot on the owner, or NONE. */
	short color_index;  /* Selects the object tint. */
	long parent_index;
	short parent_node_index;  /* attach_position and both axes are relative to this node. */
	byte unknown5e[2];
	point3f attach_position;
	vector3f attach_forward;
	vector3f attach_up;
	s_light_frame frame;
	real camouflage_fade;  /* 0 leaves the light as it is and 1 hides it. */
	real scale;  /* Initial blend fraction for an effect, 1 for placed and attached lights. */
	/* An attachment takes its fraction from an object function. A timed effect multiplies scale by the
	   remaining fraction of its transition. Both blend colors and intensity. All lights blend radius scales. */
	real fraction;
	color3f primary_color;
	color3f secondary_color;  /* Black for none. It has its own fade and sphere radius, and a material can skip it. */
	real intensity;
	real texture_offsets[k_light_texture_offset_count];  /* U and V */
	/* light_update_distance_fades makes the next five fall from 1 to 0 with camera distance.
	   For a full-shadow light, light_mark_shadow_casters resets shadow_opacity to 1
	   if the light's visibility list contains more than one cluster. */
	real shadow_opacity;
	real shadow_resolution_scale;
	union
	{
		real distance_fade;
		dword distance_fade_bits;
	};
	real secondary_color_fade;
	real shadow_filter_fade;
	long unknown10c;  /* Set to NONE on creation, never read. */
};

/* The sizes of a light that is not a sphere */
struct s_light_cone
{
	real width;  /* at the light */
	real aspect;  /* the height as a part of the width */
	real angle;  /* Full angle in radians. */
	real near_distance;
	real far_distance;
};

/* The dimensions of a light that is not a sphere, worked out for the renderer. */
struct s_render_cone
{
	real unused;
	vector3f direction;  /* One step advances one unit along the light's forward axis. */
	real distance;  /* Forward distance to the frame endpoint, or 1 when using the forward axis instead. */
	union
	{
		vector2f slope;  /* slope_x is the tangent of half the angle, or 0 for parallel sides. slope_y is slope_x times aspect. */
		struct { real slope_x, slope_y; };
	};
	real aspect;
	union
	{
		point2f size;
		struct { real width, height; };
	};
	real near_distance;
	real far_distance;
	union
	{
		point2f far_size;  /* Size at the light plus the spread of one side at far_distance. */
		struct { real far_width, far_height; };
	};
	point3f endpoint;
};
CHECK_SIZE(s_render_cone, 0x44);
CHECK_OFFSET(s_render_cone, slope, 0x14);
CHECK_OFFSET(s_render_cone, size, 0x20);
CHECK_OFFSET(s_render_cone, far_size, 0x30);

/* The light starts with the dimensions from its tag or placement. light_shape_compute_extents fills in the
   render dimensions. For a widening cone, origin_offset measures how far the origin lies behind the light.
   The renderer reads the prefix through cone_render.far_distance as s_light_shape_view in render_pass_states.h. */
struct s_light_shape
{
	long kind;  /* e_light_kind */
	union
	{
		struct
		{
			real primary_color_radius;
			real secondary_color_radius;
		} sphere;
		s_light_cone cone;
	};
	bool ready;
	byte unknown19[3];
	vector3f right;
	real origin_offset;
	point3f origin;
	union
	{
		struct
		{
			real unused;
			real primary_color_radius;
			real secondary_color_radius;
			real radius;  /* Larger of the two scaled radii. */
		} sphere_render;
		s_render_cone cone_render;
	};
};

/* The light tag can animate intensity, color and texture coordinates. Synchronized lights use the same clock
   without a separate time offset for each light. Each pointer leads to a curve (tag_function_data.h) with the time
   in seconds as its input. A count of zero means no curve. texture_offsets leads to two curves in a row, the first
   for U and the second for V. */
struct s_light_animation
{
	dword flags;  /* k_light_animation_is_synchronized_flag */
	long intensity_count;
	s_function_data *intensity;
	long color_count;
	s_function_data *color;
	long texture_offset_count;
	s_function_data *texture_offsets;
};

/* Light tag fields used by dynamic lights. The renderer reads projection and shadow settings through
   s_light_projection_definition. Object shadows initialize them in s_light_definition_defaults. */
struct s_light_settings
{
	union
	{
		dword flags;
		long signed_flags;
		byte flags_low;
	};
	short kind;  /* e_light_kind */
	byte unknown06[2];
	/* The radii and distances are scaled by the first at fraction 0 and by the second at 1, with a blend of both in
	   between. A timed effect uses its initial scale times 1 minus the transition value.
	   A transition that reaches 1 ends at the first radius scale. */
	real first_radius_scale;
	real second_radius_scale;
	real shadow_size_bias;  /* a higher value makes the shadow map larger, up to its limit */
	short shadow_filter_mode;  /* explained at the same field of s_light_projection_definition */
	byte unknown16[2];
	real primary_color_radius;
	real secondary_color_radius;
	s_light_cone cone;
	dword interpolation_flags;  /* the flags of color_interpolate (color_interpolation.h) */
	byte unknown38[8];
	/* For attachments and timed effects, fraction in s_light_datum blends each pair from first at 0 to second at 1.
	   Other lights use the second. */
	color3f first_secondary_color;
	color3f second_secondary_color;
	color3f first_primary_color;
	color3f second_primary_color;
	real first_intensity;
	real second_intensity;
	byte unknown78[4];
	long bitmap_index;  /* NONE leaves the cone aspect unchanged. */
	short shader_switch_3;  /* Values of switches 2 and 3 of the shader inputs (shader_external_index_get). */
	byte unknown82[8];
	short shader_switch_2;
	byte unknown8c[2];
	short projection_mode;  /* e_light_projection_mode */
	byte unknown90[4];
	long lens_flare_index;
	real minimum_radius;
	byte unknown9c[4];
	long beam_index;
	/* A value of 2 permits attachment lights only while the game_mode of s_current_game is 4 or 5. Those two have
	   no name in e_game_mode, whose campaign, multiplayer and main menu are 1, 2 and 3. */
	short game_mode_restriction;
	byte unknowna6[0xb0 - 0xa6];
	real duration;  /* Seconds. Only a positive duration gives an effect light a lifetime. */
	byte unknownb4[2];
	short transition;  /* e_transition_curve (curve_tables.h) */
	/* Indices into the fade distance tables, 0 to 4. */
	short fade_distance;
	short fade_shadow;  /* Shadow opacity and shadow map resolution. */
	short fade_secondary_color;  /* Secondary color. */
	byte unknownbe[2];
	s_light_animation animation;
};

CHECK_SIZE(s_light_frame, 0x44);
CHECK_OFFSET(s_light_frame, position, 0x0);
CHECK_OFFSET(s_light_frame, endpoint, 0xc);
CHECK_OFFSET(s_light_frame, forward, 0x28);
CHECK_OFFSET(s_light_frame, up, 0x34);
CHECK_OFFSET(s_light_frame, radius_scale, 0x40);
CHECK_SIZE(s_light_cone, 0x14);
CHECK_SIZE(s_light_animation, 0x1c);
CHECK_SIZE(s_light_datum, 0x110);
CHECK_OFFSET(s_light_datum, flags, 0x2);
CHECK_OFFSET(s_light_datum, flags_low, 0x2);
CHECK_OFFSET(s_light_datum, tag_index, 0x4);
CHECK_OFFSET(s_light_datum, scenario_index, 0x8);
CHECK_OFFSET(s_light_datum, stamp, 0xc);
CHECK_OFFSET(s_light_datum, first_cluster_reference, 0x10);
CHECK_OFFSET(s_light_datum, start_time, 0x14);
CHECK_OFFSET(s_light_datum, centre, 0x18);
CHECK_OFFSET(s_light_datum, radius, 0x24);
CHECK_OFFSET(s_light_datum, fade_centre, 0x28);
CHECK_OFFSET(s_light_datum, fade_radius, 0x34);
CHECK_OFFSET(s_light_datum, location.cluster_index, 0x48);
CHECK_OFFSET(s_light_datum, owner_index, 0x4c);
CHECK_OFFSET(s_light_datum, function_name, 0x50);
CHECK_OFFSET(s_light_datum, attachment_index, 0x54);
CHECK_OFFSET(s_light_datum, color_index, 0x56);
CHECK_OFFSET(s_light_datum, parent_index, 0x58);
CHECK_OFFSET(s_light_datum, parent_node_index, 0x5c);
CHECK_OFFSET(s_light_datum, attach_position, 0x60);
CHECK_OFFSET(s_light_datum, attach_forward, 0x6c);
CHECK_OFFSET(s_light_datum, attach_up, 0x78);
CHECK_OFFSET(s_light_datum, frame.position, 0x84);
CHECK_OFFSET(s_light_datum, frame.endpoint, 0x90);
CHECK_OFFSET(s_light_datum, frame.forward, 0xac);
CHECK_OFFSET(s_light_datum, frame.up, 0xb8);
CHECK_OFFSET(s_light_datum, frame.radius_scale, 0xc4);
CHECK_OFFSET(s_light_datum, camouflage_fade, 0xc8);
CHECK_OFFSET(s_light_datum, scale, 0xcc);
CHECK_OFFSET(s_light_datum, fraction, 0xd0);
CHECK_OFFSET(s_light_datum, primary_color, 0xd4);
CHECK_OFFSET(s_light_datum, secondary_color, 0xe0);
CHECK_OFFSET(s_light_datum, intensity, 0xec);
CHECK_OFFSET(s_light_datum, texture_offsets, 0xf0);
CHECK_OFFSET(s_light_datum, shadow_opacity, 0xf8);
CHECK_OFFSET(s_light_datum, distance_fade, 0x100);
CHECK_OFFSET(s_light_datum, distance_fade_bits, 0x100);
CHECK_OFFSET(s_light_datum, unknown10c, 0x10c);
CHECK_SIZE(s_light_settings, 0xdc);
CHECK_OFFSET(s_light_settings, flags, 0x0);
CHECK_OFFSET(s_light_settings, signed_flags, 0x0);
CHECK_OFFSET(s_light_settings, flags_low, 0x0);
CHECK_OFFSET(s_light_settings, first_radius_scale, 0x8);
CHECK_OFFSET(s_light_settings, second_radius_scale, 0xc);
CHECK_OFFSET(s_light_settings, shadow_size_bias, 0x10);
CHECK_OFFSET(s_light_settings, shadow_filter_mode, 0x14);
CHECK_OFFSET(s_light_settings, interpolation_flags, 0x34);
CHECK_OFFSET(s_light_settings, first_secondary_color, 0x40);
CHECK_OFFSET(s_light_settings, second_secondary_color, 0x4c);
CHECK_OFFSET(s_light_settings, first_primary_color, 0x58);
CHECK_OFFSET(s_light_settings, second_primary_color, 0x64);
CHECK_OFFSET(s_light_settings, first_intensity, 0x70);
CHECK_OFFSET(s_light_settings, second_intensity, 0x74);
CHECK_OFFSET(s_light_settings, shader_switch_3, 0x80);
CHECK_OFFSET(s_light_settings, shader_switch_2, 0x8a);
CHECK_OFFSET(s_light_settings, projection_mode, 0x8e);
CHECK_OFFSET(s_light_settings, lens_flare_index, 0x94);
CHECK_OFFSET(s_light_settings, beam_index, 0xa0);
CHECK_OFFSET(s_light_settings, game_mode_restriction, 0xa4);
CHECK_OFFSET(s_light_settings, duration, 0xb0);
CHECK_OFFSET(s_light_settings, transition, 0xb6);
CHECK_OFFSET(s_light_settings, animation, 0xc0);

#endif

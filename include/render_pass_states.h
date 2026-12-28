/* Describes how the renderer projects a light onto the scene and compares depths in its shadow map.
   Start at s_light_projection_definition for the light tag and s_light_projection_constants for the
   values the shader receives. The functions at the end set up shadow passes, blending, material detail,
   texture sampling and the drawing of records sorted by depth. */

#ifndef RENDER_PASS_STATES_H
#define RENDER_PASS_STATES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "port_differences.h"

/* The scale argument of light_begin_rendering is unused for both world and first-person lights. */
#define k_unused_light_render_scale 1024.0f

enum
{
	k_shadow_filter_mode_none = 2,  /* in shadow_filter_mode */

	_light_without_second_color_bit = 1,
	_light_in_first_person_bit = 5,
	_light_spares_carrier_bit = 11,
	_light_without_carrier_shadow_bit = 12,
	_light_treats_carrier_apart_bit = 13,
	_light_is_kept_from_fading_bit = 20,

	k_light_is_only_a_flare_flag = 1,  /* it lights nothing */
	k_light_without_second_color_flag = 1 << _light_without_second_color_bit,
	k_light_has_full_shadow_flag = 4,  /* sets shadow opacity to 1 if the light reaches more than one cluster */
	k_light_casts_no_shadow_flag = 8,
	k_light_in_first_person_flag = 1 << _light_in_first_person_bit,  /* only for first-person attachments */
	k_light_in_third_person_flag = 0x40,  /* not for those objects */
	k_light_ignores_camouflage_flag = 0x80,
	k_light_is_always_enabled_flag = 0x100,  /* even in a game that turns the others off */
	k_light_in_small_views_flag = 0x400,  /* only where a view is a _view_mode_small */
	/* The carrier includes the object the light hangs on and that object's topmost parent.
	   If either object index is NONE, the rule applies to all objects.
	   The next two flags exclude the carrier from lighting or shadows only with k_light_treats_carrier_apart_flag.
	   Without it, either flag restores both lighting and shadow casting for the carrier. */
	k_light_spares_carrier_flag = 1 << _light_spares_carrier_bit,
	k_light_without_carrier_shadow_flag = 1 << _light_without_carrier_shadow_bit,
	k_light_treats_carrier_apart_flag = 1 << _light_treats_carrier_apart_bit,
	k_light_moves_into_free_space_flag = 0x8000,  /* if it lies outside the level */
	k_light_without_level_shadows_flag = 0x10000,
	k_light_without_object_shadows_flag = 0x20000,
	k_light_follows_camera_flag = 0x40000,
	k_light_texture_is_screen_copy_flag = 0x80000,
	k_light_is_kept_from_fading_flag = 1 << _light_is_kept_from_fading_bit,  /* however many lights there are */
	k_light_marks_its_carrier_flag = 0x400000,  /* visibility_object_lists_add_light_carrier */
	k_light_carrier_query_shift = 12,  /* to k_visibility_query_only_colliding_machines_flag */
};

/* How the depth of a light, a part of its projection, goes from 0 to 1. During level changes a definition can hold 0,
   which counts as _light_depth_from_light. */
enum e_light_projection_mode
{
	_light_depth_from_near_plane = 1,  /* to the far plane */
	_light_depth_from_light = 2,
};

/* Gives the switch its projection mode. On the PC, it maps every value except _light_depth_from_near_plane
   to _light_depth_from_light. On the console, it passes the value through. The original tests only for
   _light_depth_from_near_plane. Another compiler may drop a mode without a case. */
#define LIGHT_DEPTH_MODE(mode) PORT_OR_CONSOLE( \
	(int)((mode) == _light_depth_from_near_plane ? _light_depth_from_near_plane : _light_depth_from_light), mode)

/* How a drawn color joins the color in the target. The tables of render_state_set_blend_mode
   (src/render_pass_states.cpp) hold the factors. */
enum e_render_blend_mode
{
	_blend_mode_alpha = 0,
	_blend_mode_multiply,
	_blend_mode_double_multiply,
	_blend_mode_add,
	_blend_mode_subtract,  /* the target minus the drawn color */
	_blend_mode_minimum,
	_blend_mode_maximum,
	_blend_mode_premultiplied_alpha,  /* the red, green and blue values are already multiplied by alpha */
	_blend_mode_constant_color,
	_blend_mode_inverse_constant_color,
	_blend_mode_off,
	k_blend_mode_table_count = 12,
};

/* The detail levels of a material that the code names. The others only have a factor of their own in
   material_detail_update_scales. */
enum e_material_detail_level
{
	_material_detail_always_best = 5,
	_material_detail_cutscene = 6,
	k_material_detail_level_count = 7,
};

/* Offsets in reals of the rows in g_shadow_map_vertex_constants. */
enum
{
	k_shadow_row_depth = 0,  /* the depth along the light, from 0 to 1 */
	k_shadow_row_light_direction = 4,  /* reversed */
	k_shadow_row_map_size = 8,  /* the width, the height and the range of depths */
	k_shadow_row_border = 12,
	k_shadow_row_light_plane = 16,
	k_shadow_row_near_and_far = 20,
	k_shadow_row_projection = 24,  /* two rows */
	k_shadow_row_window = 32,  /* the scale and the offset of the part of the map that is used */
	k_shadow_row_count = 9,
	k_shadow_row_width = 4,
};

/* The size of a spherical light (_light_kind_sphere, type 0), which shines in all directions.
   light_shape_compute_extents scales both radii by the current frame's radius_scale. */
struct s_light_sphere_shape
{
	byte unused[4];
	real primary_color_radius;
	real secondary_color_radius;
	real radius;  /* larger of the two scaled radii, in world units */
};

/* The size of a light of any other type, which shines along a direction. */
struct s_light_cone_shape
{
	byte unused[4];
	vector3f direction;
	real distance;  /* forward distance to the endpoint, or 1 if that distance is too small or negative */
	real slope_x;
	real slope_y;
	real aspect;  /* includes the proportions of the projected bitmap */
	real width;  /* at the light, in world units */
	real height;
	real near_distance;  /* world units */
	real far_distance;  /* world units */
};

/* The start of s_light_shape as the renderer reads it. For a sphere, the places of cone_width and aspect hold its
   two unscaled radii. The scaled sizes at the end are sphere_render for spheres and cone_render for all other kinds. */
struct s_light_shape_view
{
	union
	{
		long kind;
		short kind_low;
	};
	real cone_width;  /* width at the light in world units */
	real aspect;  /* height divided by width before adjustment for the projected bitmap */
	real cone_angle;  /* radians */
	real near_distance;  /* multiplied by the frame's radius_scale to get the distances in cone_render */
	real far_distance;
	bool ready;  /* light_shape_compute_extents has filled in the rest */
	byte unknown19[3];
	vector3f right;
	real origin_offset;  /* distance behind the light in world units */
	point3f origin;
	union
	{
		s_light_sphere_shape sphere_render;
		s_light_cone_shape cone_render;
	};
};

/* The forward and up axes orient the light. Each texture offset adds a multiple of the depth axis
   to the corresponding texture axis. For a game light this spans s_light_frame and the following
   fields of s_light_datum through texture_offsets. The shadow light supplies its own frame. */
struct s_light_frame_view
{
	point3f position;
	point3f endpoint;
	real clip_distance;  /* distance to the first point inside a cluster, in world units */
	point3f map_entry_point;
	vector3f forward;
	vector3f up;
	real radius_scale;
	byte unknown44[0x6c - 0x44];  /* for a game light, camouflage_fade through intensity in s_light_datum */
	real texture_offset_u;
	real texture_offset_v;
};

/* The light tag as the renderer reads it. A first-person light with k_light_follows_camera_flag follows
   the camera and sways with its position. */
struct s_light_projection_definition
{
	union
	{
		dword flags;
		byte flags_low;
	};
	short kind;  /* e_light_kind */
	byte unknown06[2];
	real initial_radius_scale;
	real radius_scale;
	real shadow_size_bias;
	short shadow_filter_mode;
	byte unknown16[2];
	real primary_color_radius;
	real secondary_color_radius;
	real cone_width;
	real aspect;
	real cone_angle;  /* radians */
	real near_distance;  /* world units */
	real far_distance;  /* world units */
	byte unknown34[0x48];  /* includes the color and intensity ranges in s_light_settings */
	long bitmap_index;
	short shader_switch_3;  /* values of switches 2 and 3 of the shader inputs (shader_external_index_get) */
	byte unknown82[8];
	short shader_switch_2;
	byte unknown8c[2];
	short projection_mode;  /* e_light_projection_mode */
	byte unknown90[0x4c];  /* includes the flare, beam, fades and animation in s_light_settings */
	dword shader_tag;
	long shader_index;  /* NONE or zero skips drawing the shader texture. Only NONE rules out binding it. */
};

CHECK_SIZE(s_light_sphere_shape, 0x10);
CHECK_SIZE(s_light_cone_shape, 0x30);
CHECK_SIZE(s_light_shape_view, 0x68);
CHECK_OFFSET(s_light_shape_view, kind_low, 0);
CHECK_OFFSET(s_light_shape_view, cone_width, 4);
CHECK_OFFSET(s_light_shape_view, aspect, 8);
CHECK_OFFSET(s_light_shape_view, cone_angle, 0xc);
CHECK_OFFSET(s_light_shape_view, origin_offset, 0x28);
CHECK_OFFSET(s_light_shape_view, cone_render.far_distance, 0x64);
CHECK_SIZE(s_light_frame_view, 0x74);
CHECK_OFFSET(s_light_frame_view, position, 0);
CHECK_OFFSET(s_light_frame_view, forward, 0x28);
CHECK_OFFSET(s_light_frame_view, texture_offset_u, 0x6c);
CHECK_SIZE(s_light_projection_definition, 0xe4);
CHECK_OFFSET(s_light_projection_definition, flags_low, 0);
CHECK_OFFSET(s_light_projection_definition, kind, 4);
CHECK_OFFSET(s_light_projection_definition, shadow_size_bias, 0x10);
CHECK_OFFSET(s_light_projection_definition, shadow_filter_mode, 0x14);
CHECK_OFFSET(s_light_projection_definition, near_distance, 0x2c);
CHECK_OFFSET(s_light_projection_definition, far_distance, 0x30);
CHECK_OFFSET(s_light_projection_definition, bitmap_index, 0x7c);
CHECK_OFFSET(s_light_projection_definition, shader_switch_3, 0x80);
CHECK_OFFSET(s_light_projection_definition, shader_switch_2, 0x8a);
CHECK_OFFSET(s_light_projection_definition, projection_mode, 0x8e);
CHECK_OFFSET(s_light_projection_definition, shader_tag, 0xdc);
CHECK_OFFSET(s_light_projection_definition, shader_index, 0xe0);

/* One row of the light projection saved before the texture offsets are applied. */
struct vector4f
{
	real i;
	real j;
	real k;
	real l;
};

/* The light constants kept in g_shader_input_state. An axis and its bias make a plane equation that
   turns a position into a texture coordinate, a depth or a falloff. */
struct s_light_projection_constants
{
	point3f origin;
	real origin_w;
	point3f origin_copy;
	byte unknown1c[4];
	vector3f texture_u_axis;
	real texture_u_bias;
	vector3f texture_v_axis;
	real texture_v_bias;
	vector3f depth_axis;
	real depth_bias;
	vector3f falloff_axis;
	real falloff_bias;
	real primary_red;
	real primary_green;
	real primary_blue;
	real primary_color_padding;  /* fills up the row of four numbers */
	real secondary_red;
	real secondary_green;
	real secondary_blue;
};

/* The flags of texture_stage_set_sampler_flags */
enum
{
	k_sampler_border_flag = 1,  /* the border color around the bitmap instead of repeating it */
	k_sampler_point_filter_flag = 2,  /* the nearest pixel instead of a blend of its neighbors */
};

extern dword g_render_cull_mode;
extern real g_shadow_map_vertex_constants[k_shadow_row_count * k_shadow_row_width];
extern real g_material_detail_scales[k_material_detail_level_count];

/* Selects the main render target and turns on stippling before drawing the records sorted by depth.
   Stippling represents opacity by drawing a pattern of pixels. The processor also writes back its
   cache if requested. */
void __fastcall sorted_records_draw_begin(void);

/* Sets source, destination and operation of alpha blending for a blend mode, or turns it off. */
void __fastcall render_state_set_blend_mode(short mode);

/* Writes the color of the vertices that follow, given as alpha, red, green, blue. */
void __fastcall immediate_vertex_set_color(real const *color);

/* Maps the window within bounds onto the full 512 by 512 shadow map and enables filtering. Both rectangles supply
   two x limits followed by two y limits. */
void __fastcall shadow_map_fit_window(real const *window, real const *bounds);

/* Sets the polygon offset for the shadow map. Object shadows clamp depths outside the range to its ends.
   Other shadows discard them. The multisample mode it sets counts for the back buffer only, not for the map. */
void __fastcall shadow_map_states_begin(void);

/* Turns the depth clip, polygon offset, multisample and depth bias states of the shadow map off again. */
void __fastcall shadow_map_states_end(void);

/* Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map. */
void __fastcall shadow_compare_states_begin(void);

/* Turns the shadow comparison off again and lets all color channels be written. */
void __fastcall shadow_compare_states_end(void);

/* Sets the factor of each detail level for the height of the current view. material_choose_detail_pass multiplies
   a size on the screen by it to get a fraction of that height. Levels 1 and 2 have a factor of zero.
   _material_detail_always_best skips the comparison and _material_detail_cutscene doubles the fraction during a cutscene. */
void __fastcall material_detail_update_scales(void);

/* Sets how a texture stage samples its bitmap. Without k_sampler_border_flag the bitmap repeats.
   Without k_sampler_point_filter_flag the sampler blends neighboring pixels and blends between
   mipmaps, the smaller copies of the bitmap. Sets four sampling controls to zero. Mipmap bias
   shifts the choice of mipmap, and the maximum level limits that choice. Maximum anisotropy
   limits how much filtering can differ between directions. Color sign controls which color
   channels use signed values. Turns off alpha kill, which discards pixels whose texture has
   zero alpha. */
void __fastcall texture_stage_set_sampler_flags(short stage, byte flags);

/* Requests a flat (two-dimensional) bitmap for a texture stage and returns true if the request yields no
   texture yet. In that case the sampler settings stay unchanged. Otherwise it sets them and returns false.
   A nonnegative index wraps at the bitmap count. A tag of NONE selects the round spot.
   For an explicit tag, use a nonnegative index. An empty group or a ready bitmap of a different
   type selects bitmap 1 of the default flat bitmap tag.
   The round spot has no such fallback. Even a missing round spot sets the sampler and returns false. */
bool __fastcall texture_stage_set_bitmap(long tag, short stage, short index, byte flags);

#endif

/* What light_build_projection_constants reads and writes for the light that is about to be drawn: the
   shape of the light, its place and direction, its definition and the resulting shader constants. */

#ifndef RENDER_PASS_STATES_H
#define RENDER_PASS_STATES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The size of a light of type 0, which shines in all directions. */
struct s_light_sphere_shape
{
	byte unknown00[0xc];
	real radius;
};

/* The size of a light of any other type, which shines along a direction. */
struct s_light_cone_shape
{
	byte unknown00[4];
	vector3f direction;
	byte unknown10[4];
	real slope_x;
	real slope_y;
	byte unknown1c[0xc];
	real near_distance;
	real far_distance;
};

/* The shape of a light. Type 0 uses sphere_render, all others cone_render. */
struct s_light_shape_view
{
	union
	{
		long kind;
		short kind_low;
	};
	real cone_width;
	real aspect;
	real cone_angle;
	byte unknown10[0xc];
	vector3f left;
	real origin_offset;
	point3f origin;
	union
	{
		s_light_sphere_shape sphere_render;
		s_light_cone_shape cone_render;
	};
};

/* The forward and up axes orient the light. Each texture offset adds a multiple of the depth axis
   to the corresponding texture axis. */
struct s_light_frame_view
{
	point3f position;
	byte unknown0c[0x1c];
	vector3f forward;
	vector3f up;
	byte unknown40[0x2c];
	real texture_offset_u;
	real texture_offset_v;
};

enum
{
	k_shadow_filter_mode_none = 2,  /* in shadow_filter_mode */

	k_light_is_only_a_flare_flag = 1,  /* it lights nothing */
	k_light_without_second_color_flag = 2,
	k_light_has_full_shadow_flag = 4,  /* if it reaches more than one cluster */
	k_light_casts_no_shadow_flag = 8,
	k_light_in_first_person_flag = 0x20,  /* only for objects in first-person view, and placed by them */
	k_light_in_third_person_flag = 0x40,  /* not for those objects */
	k_light_ignores_camouflage_flag = 0x80,
	k_light_is_always_enabled_flag = 0x100,  /* even in a game that turns the others off */
	k_light_in_small_views_flag = 0x400,  /* only where a view is a _view_mode_small */
	k_light_spares_carrier_flag = 0x800,  /* does not light the object that carries it, with the flag after the next */
	k_light_without_carrier_shadow_flag = 0x1000,  /* that object casts no shadow, with the next flag */
	k_light_treats_carrier_apart_flag = 0x2000,
	k_light_moves_into_free_space_flag = 0x8000,  /* if it lies outside the level */
	k_light_without_level_shadows_flag = 0x10000,
	k_light_without_object_shadows_flag = 0x20000,
	k_light_follows_camera_flag = 0x40000,
	k_light_texture_is_screen_copy_flag = 0x80000,
	k_light_is_kept_from_fading_flag = 0x100000,  /* however many lights there are */
	k_light_marks_its_carrier_flag = 0x400000,  /* visibility_object_lists_add_light_carrier */

	_light_without_second_color_bit = 1,
	_light_in_first_person_bit = 5,
	_light_spares_carrier_bit = 11,
	_light_without_carrier_shadow_bit = 12,
	_light_treats_carrier_apart_bit = 13,
	_light_is_kept_from_fading_bit = 20,
};

/* The definition of a light. With both k_light_in_first_person_flag and k_light_follows_camera_flag the light
   follows the camera of the view and sways a little. */
/* How the depth of a light, a part of its projection, goes from 0 to 1. During level changes a definition can hold 0,
   which counts as _light_depth_from_light. */
enum e_light_projection_mode
{
	_light_depth_from_near_plane = 1,  /* to the far plane */
	_light_depth_from_light = 2,
};

struct s_light_projection_definition
{
	union { dword flags; byte flags_low; };
	short kind;
	byte unknown06[0xa];
	real shadow_size_bias;
	short shadow_filter_mode;
	byte unknown16[0x16];
	real near_distance;
	real far_distance;
	byte unknown34[0x48];
	long bitmap_index;
	short external_index_3;
	byte unknown82[8];
	short external_index_2;
	byte unknown8c[2];
	short projection_mode;  /* e_light_projection_mode */
	byte unknown90[0x4c];
	dword shader_tag;
	long shader_index;
};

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
CHECK_OFFSET(s_light_projection_definition, external_index_3, 0x80);
CHECK_OFFSET(s_light_projection_definition, external_index_2, 0x8a);
CHECK_OFFSET(s_light_projection_definition, projection_mode, 0x8e);
CHECK_OFFSET(s_light_projection_definition, shader_tag, 0xdc);
CHECK_OFFSET(s_light_projection_definition, shader_index, 0xe0);

struct vector4f
{
	real i, j, k, l;
};

/* The constants for the shaders, in rows of four numbers. An axis and its bias make a plane equation that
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
	real f6c;
	real secondary_red;
	real secondary_green;
	real secondary_blue;
};

/* Selects the main render target and turns stippling on before the depth sorted records are drawn. It also
   has the processor's cache written back if that was asked for. */
void __fastcall sorted_records_draw_begin(void);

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
	_blend_mode_premultiplied_alpha,  /* the drawn color already holds its opacity */
	_blend_mode_constant_color,
	_blend_mode_inverse_constant_color,
	_blend_mode_off,
	k_blend_mode_table_count = 12,
};

/* Sets source, destination and operation of alpha blending for a blend mode, or turns it off. */
void __fastcall render_state_set_blend_mode(short mode);

/* Writes the color of the vertices that follow, given as alpha, red, green, blue. */
void __fastcall immediate_vertex_set_color(real const *color);

/* Stretches a window of the view over the whole shadow map and sets the map to its full size of 512 by
   512. */
void __fastcall shadow_map_fit_window(real const *window, real const *bounds);

/* Sets the depth clip, multisample and polygon offset states for drawing into the shadow map. The two
   shadow maps clip differently. */
void __fastcall shadow_map_states_begin(void);

/* Turns the depth clip, polygon offset, multisample and depth bias states of the shadow map off again. */
void __fastcall shadow_map_states_end(void);

/* Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map. */
void __fastcall shadow_compare_states_begin(void);

/* Turns the shadow comparison off again and lets all color channels be written. */
void __fastcall shadow_compare_states_end(void);

/* The detail levels of a material that the code names. The others only have a factor of their own. */
enum e_material_detail_level
{
	_material_detail_always_best = 5,
	_material_detail_cutscene = 6,
	k_material_detail_level_count = 7,
};

/* Converts screen size to a fraction of view height for material_choose_detail_pass. Two levels give zero,
   _material_detail_always_best skips the comparison and _material_detail_cutscene doubles the fraction
   during a cutscene. */
void __fastcall material_detail_update_scales(void);

void __fastcall texture_stage_set_sampler_flags(short stage, byte flags);

/* Requests a type 0 bitmap from the tag, using a fallback for an empty tag or a different type. */
bool __fastcall texture_stage_set_bitmap(long tag, short stage, short index, byte flags);

extern dword g_render_cull_mode;
/* The places of the rows in g_shadow_map_vertex_constants */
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
};

extern real g_shadow_map_vertex_constants[k_shadow_row_count * 4];
extern real g_material_detail_scales[k_material_detail_level_count];

#endif

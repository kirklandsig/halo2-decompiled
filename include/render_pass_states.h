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

/* The definition of a light. With both flags 0x20 and 0x40000 the light follows the camera of the view and
   sways a little. The projection_mode field normally holds 1 or 2. During level changes it can hold 0,
   which uses the same projection as 2. */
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
	short projection_mode;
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

/* Sets source, destination and operation of alpha blending for a blend mode, or turns it off for mode 10. */
void __fastcall render_state_set_blend_mode(short mode);

/* Writes the color of the vertices that follow, given as alpha, red, green, blue. */
void __fastcall immediate_vertex_set_color(real const *color);

/* Stretches a window of the view over the whole shadow map and sets the map to its full size of 512 by
   512. */
void __fastcall shadow_map_fit_window(real const *window, real const *bounds);

/* Sets the depth clip, multisample and polygon offset states for drawing into the shadow map. Bit 4 of the
   view's flags stands for the shadow of a single object. */
void __fastcall shadow_map_states_begin(void);

/* Turns the depth clip, polygon offset, multisample and depth bias states of the shadow map off again. */
void __fastcall shadow_map_states_end(void);

/* Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map. */
void __fastcall shadow_compare_states_begin(void);

/* Turns the shadow comparison off again and lets all color channels be written. */
void __fastcall shadow_compare_states_end(void);

/* Converts screen size to a fraction of view height for material_choose_detail_pass. Levels 1 and 2 give
   zero and level 5 skips the comparison. Level 6 doubles the fraction during a cutscene. */
void __fastcall material_detail_update_scales(void);

void __fastcall texture_stage_set_sampler_flags(short stage, byte flags);

/* Requests a type 0 bitmap from the tag, using a fallback for an empty tag or a different type. */
bool __fastcall texture_stage_set_bitmap(long tag, short stage, short index, byte flags);

extern dword g_render_cull_mode;
extern real g_shadow_map_vertex_constants[36];
extern real g_material_detail_scales[7];

#endif

/* RENDER_PASS_STATES.H: structures used by the render view code at shadow_map_fit_window */

#ifndef RENDER_PASS_STATES_H
#define RENDER_PASS_STATES_H

#include "real_math_types.h"

struct s_view_shape_0
{
	byte unknown00[0xc];
	real radius;
};

struct s_view_shape_1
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

struct s_view_source
{
	union
	{
		long type;
		short type_low;
	};
	byte unknown04[0x18];
	vector3f left;
	real origin_offset;
	point3f origin;
	union
	{
		s_view_shape_0 shape0;
		s_view_shape_1 shape1;
	};
};

struct s_view_camera
{
	byte unknown00[0x28];
	vector3f forward;
	vector3f up;
	byte unknown40[0x2c];
	real texture_offset_u;
	real texture_offset_v;
};

struct s_view_flags
{
	dword flags;
	byte unknown04[0x8a];
	short projection_mode;
};

struct vector4f
{
	real i, j, k, l;
};

struct s_view_result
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

#endif

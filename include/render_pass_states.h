/* What light_build_projection_constants reads and writes for the light that is about to be drawn: the
   shape of the light, its place and direction, its definition and the resulting shader constants. */

#ifndef RENDER_PASS_STATES_H
#define RENDER_PASS_STATES_H

#include "real_math_types.h"

/* The size of a light of type 0, which shines in all directions. */
struct s_view_shape_0
{
	byte unknown00[0xc];
	real radius;
};

/* The size of a light of any other type, which shines along a direction. */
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

/* The shape of a light. Type 0 uses shape0, all others shape1. */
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

/* The forward and up axes orient the light. Each texture offset adds a multiple of the depth axis
   to the corresponding texture axis. */
struct s_view_camera
{
	byte unknown00[0x28];
	vector3f forward;
	vector3f up;
	byte unknown40[0x2c];
	real texture_offset_u;
	real texture_offset_v;
};

/* The definition of a light. With both flags 0x20 and 0x40000 the light follows the camera of the view and
   sways a little. The projection_mode field normally holds 1 or 2. During level changes it can hold 0,
   which uses the same projection as 2. */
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

/* The constants for the shaders, in rows of four numbers. An axis and its bias make a plane equation that
   turns a position into a texture coordinate, a depth or a falloff. */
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

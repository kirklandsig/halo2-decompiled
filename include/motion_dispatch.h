#ifndef MOTION_DISPATCH_H
#define MOTION_DISPATCH_H
#include "havok_motion_base.h"

struct s_havok_solver_axes
{
	__m128 rows[3];

	void set_diagonal_one()
	{
		rows[0].m128_f32[0] = 1.0f;
		rows[1].m128_f32[1] = 1.0f;
		rows[2].m128_f32[2] = 1.0f;
	}
};

struct s_havok_motion_step { float delta_time; };
struct s_havok_motion_output
{
	unsigned char kind;
	unsigned char metadata[11];
	union { unsigned char enabled; char axes_already_local; };
	union
	{
		__m128 rows[7];
		struct
		{
			__m128 linear_velocity;
			__m128 angular_velocity;
			__m128 inverse_inertia;
			__m128 centre;
			s_havok_solver_axes axes;
		};
	};
	float &component(long row, long lane) { return rows[row].m128_f32[lane]; }
};

#endif

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_ai_direction_sample
{
	real field_0;
	vector3f lateral_offset;
	vector3f direction;
};

extern real const g_45e64c, g_45dcd4, g_45e650;

// retail sets this at start-up (0x3785d0) from the constant at 0x45e64c
real g_ai_central_cone_angle = g_45e64c;
// retail sets these at start-up (0x3785f0) from the constants at 0x45dcd4 and 0x45e650
real g_ai_outward_ring_angles[2] = { g_45dcd4, g_45e650 };
real const g_ai_direction_offset_scale_table[9] = { 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f };
real const g_ai_direction_spread_scale_table[9] = { 0.0f, 0.3f, 0.3f, 0.3f, 0.3f, 1.0f, 1.0f, 1.0f, 1.0f };
real const g_ai_cardinal_angle_table[9] = { 0.0f, 0.0f, 1.5707963705062866f, 3.1415927410125732f, 4.7123889923095703f, 0.0f, 1.5707963705062866f, 3.1415927410125732f, 4.7123889923095703f };
real const g_ai_octant_angle_table[8] = { 0.0f, 0.7853981852531433f, 1.5707963705062866f, 2.3561944961547852f, 3.1415927410125732f, 3.9269909858703613f, 4.7123889923095703f, 5.4977874755859375f };
real const g_ai_octant_radius_table[2] = { 0.7f, 1.0f };
s_ai_direction_sample g_ai_forward_direction_table[9];
s_ai_direction_sample g_ai_radial_direction_table[8][2];
vector3f g_ai_radial_vector_table[8];

__forceinline void ai_scale_radial_vector(real arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	arg_2->i = arg_1->i * arg_0;
	arg_2->j = arg_1->j * arg_0;
	arg_2->k = arg_1->k * arg_0;
}

// Precomputes a central direction and rings of four and eight vectors with their lateral offsets.
// @retail 0x292130
void ai_initialize_direction_tables(void)
{
	long local_0 = 0;
	long local_9 = 9;
	do
	{
		real local_1 = (real)sin(g_ai_cardinal_angle_table[local_0]);
		real local_2 = (real)cos(g_ai_cardinal_angle_table[local_0]);
		real local_3 = g_ai_central_cone_angle * g_ai_direction_spread_scale_table[local_0];
		real local_4 = (real)sin(local_3);
		g_ai_forward_direction_table[local_0].field_0 = 1.0f;
		g_ai_forward_direction_table[local_0].lateral_offset.i = 0.0f;
		g_ai_forward_direction_table[local_0].lateral_offset.j = local_2 * g_ai_direction_offset_scale_table[local_0] * 0.7f;
		g_ai_forward_direction_table[local_0].lateral_offset.k = local_1 * g_ai_direction_offset_scale_table[local_0] * 0.7f;
		g_ai_forward_direction_table[local_0].direction.i = (real)cos(local_3);
		g_ai_forward_direction_table[local_0].direction.j = local_4 * local_2;
		g_ai_forward_direction_table[local_0].direction.k = local_4 * local_1;
		local_0++;
	} while (--local_9);
	long local_5 = 0;
	long local_10 = 2;
	do
	{
		real local_6 = (real)sin(g_ai_outward_ring_angles[local_5]);
		real local_7 = (real)cos(g_ai_outward_ring_angles[local_5]);
		long local_8 = 0;
		long local_11 = 8;
		do
		{
			g_ai_radial_vector_table[local_8].i = 0.0f;
			g_ai_radial_vector_table[local_8].j = (real)cos(g_ai_octant_angle_table[local_8]);
			g_ai_radial_vector_table[local_8].k = (real)sin(g_ai_octant_angle_table[local_8]);
			g_ai_radial_direction_table[local_8][local_5].field_0 = 0.7f;
			ai_scale_radial_vector(g_ai_octant_radius_table[local_5], &g_ai_radial_vector_table[local_8], &g_ai_radial_direction_table[local_8][local_5].lateral_offset);
			ai_scale_radial_vector(local_6, &g_ai_radial_vector_table[local_8], &g_ai_radial_direction_table[local_8][local_5].direction);
			g_ai_radial_direction_table[local_8][local_5].direction.i = local_7;
			local_8++;
		} while (--local_11);
		local_5++;
	} while (--local_10);
}

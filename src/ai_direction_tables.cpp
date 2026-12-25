// @flags /O2 /arch:SSE /Gr
// Tables of sample directions around a forward axis (i), each with an offset to the side (j and k). They are
// worked out once at start-up.
#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "ai_direction_tables.h"

struct s_ai_direction_sample
{
	real field_0;
	vector3f lateral_offset;
	vector3f direction;
};

extern real const g_ai_forward_cone_half_angle, g_ai_inner_radial_angle, g_ai_outer_radial_angle;

// the half angle of the forward cone: 3 degrees
real g_ai_central_cone_angle = g_ai_forward_cone_half_angle;
// the angles between the forward axis and the two outer rings: 30 and 55 degrees
real g_ai_outward_ring_angles[2] = { g_ai_inner_radial_angle, g_ai_outer_radial_angle };
// The nine forward samples: the center, an inner ring of four and an outer ring of four. The tables give the
// offset and the angle of each as a share of the largest one, and its place on the ring.
real const g_ai_direction_offset_scale_table[9] = { 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f };
real const g_ai_direction_spread_scale_table[9] = { 0.0f, 0.3f, 0.3f, 0.3f, 0.3f, 1.0f, 1.0f, 1.0f, 1.0f };
real const g_ai_cardinal_angle_table[9] = { 0.0f, 0.0f, 1.5707963705062866f, 3.1415927410125732f, 4.7123889923095703f, 0.0f, 1.5707963705062866f, 3.1415927410125732f, 4.7123889923095703f };
// the eight places on each outer ring, and the offsets of the two rings
real const g_ai_octant_angle_table[8] = { 0.0f, 0.7853981852531433f, 1.5707963705062866f, 2.3561944961547852f, 3.1415927410125732f, 3.9269909858703613f, 4.7123889923095703f, 5.4977874755859375f };
real const g_ai_octant_radius_table[2] = { 0.7f, 1.0f };
s_ai_direction_sample g_ai_forward_direction_table[9];
s_ai_direction_sample g_ai_radial_direction_table[8][2];
vector3f g_ai_radial_vector_table[8];

__forceinline void ai_scale_radial_vector(real scale, vector3f const *vector, vector3f *result)
{
	result->i = vector->i * scale;
	result->j = vector->j * scale;
	result->k = vector->k * scale;
}

// Fills the tables: nine directions within the forward cone, then two rings of eight around it. The offsets
// of the forward samples reach 0.7 to the side.
// @retail 0x292130
void ai_initialize_direction_tables(void)
{
	long sample_index = 0;
	long samples_left = 9;
	do
	{
		real sample_sine = (real)sin(g_ai_cardinal_angle_table[sample_index]);
		real sample_cosine = (real)cos(g_ai_cardinal_angle_table[sample_index]);
		real cone_angle = g_ai_central_cone_angle * g_ai_direction_spread_scale_table[sample_index];
#if GAME_BUILD
		/* The original keeps the three values above on the FPU and stores this one. */
		real cone_sine = PORT_ROUNDED((real)sin(cone_angle));
#else
		real cone_sine = (real)sin(cone_angle);
#endif
		g_ai_forward_direction_table[sample_index].field_0 = 1.0f;
		g_ai_forward_direction_table[sample_index].lateral_offset.i = 0.0f;
		g_ai_forward_direction_table[sample_index].lateral_offset.j = sample_cosine * g_ai_direction_offset_scale_table[sample_index] * 0.7f;
		g_ai_forward_direction_table[sample_index].lateral_offset.k = sample_sine * g_ai_direction_offset_scale_table[sample_index] * 0.7f;
		g_ai_forward_direction_table[sample_index].direction.i = (real)cos(cone_angle);
		g_ai_forward_direction_table[sample_index].direction.j = cone_sine * sample_cosine;
		g_ai_forward_direction_table[sample_index].direction.k = cone_sine * sample_sine;
		sample_index++;
	} while (--samples_left);
	long ring_index = 0;
	long rings_left = 2;
	do
	{
		real ring_sine = (real)sin(g_ai_outward_ring_angles[ring_index]);
		real ring_cosine = (real)cos(g_ai_outward_ring_angles[ring_index]);
		long octant_index = 0;
		long octants_left = 8;
		do
		{
			g_ai_radial_vector_table[octant_index].i = 0.0f;
			g_ai_radial_vector_table[octant_index].j = (real)cos(g_ai_octant_angle_table[octant_index]);
			g_ai_radial_vector_table[octant_index].k = (real)sin(g_ai_octant_angle_table[octant_index]);
			g_ai_radial_direction_table[octant_index][ring_index].field_0 = 0.7f;
			ai_scale_radial_vector(g_ai_octant_radius_table[ring_index], &g_ai_radial_vector_table[octant_index], &g_ai_radial_direction_table[octant_index][ring_index].lateral_offset);
			ai_scale_radial_vector(ring_sine, &g_ai_radial_vector_table[octant_index], &g_ai_radial_direction_table[octant_index][ring_index].direction);
			g_ai_radial_direction_table[octant_index][ring_index].direction.i = ring_cosine;
			octant_index++;
		} while (--octants_left);
		ring_index++;
	} while (--rings_left);
}

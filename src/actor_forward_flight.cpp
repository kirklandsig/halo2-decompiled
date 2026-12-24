// @flags /O2 /Gr /arch:SSE
#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_11cc90.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>
#include "point2f_normalize.h"

struct s_29ab90
{
	byte field_0[0x1c];
	real field_1c;
	byte field_20[0x2c];
	real field_4c;
	real field_50;
	byte field_54[0x10];
	real field_64;
	real field_68;
	real field_6c;
};
long function_1f5f30(long arg_0);
bool function_1f9760(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
real function_1f9e70(long arg_0, long arg_1, point2f const *arg_2,
	vector2f const *arg_3, vector2f const *arg_4, vector2f const *arg_5,
	vector2f const *arg_6, real arg_7, bool arg_8);
point3f *function_b9dd0(long arg_0, point3f *arg_1);
real function_30bf0(vector3f *arg_0);
bool __stdcall function_2922b0(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, real *arg_4, real *arg_5, bool arg_6);
void function_29b2e0(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f const *arg_3, real arg_4, vector3f *arg_5);

PRIVATE __forceinline real function_29ab91(vector3f arg_0)
{
	real local_0 = (real)sqrt(arg_0.i * arg_0.i + arg_0.j * arg_0.j + arg_0.k * arg_0.k);
	if (fabs(local_0) < 0.0001f) local_0 = 0.0f;
	return local_0;
}
PRIVATE inline real dot_product2d_components(vector2f const *a, real bi, real bj)
{
	real dot = a->i * bi;
	dot += a->j * bj;
	return dot;
}
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))

// Computes planar steering and throttle control for a vehicle actor.
// @retail 0x29ab90
void __stdcall function_29ab90(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	s_29ab90 const *local_2 = (s_29ab90 const *)function_1e5450(arg_0, local_1->tag_index);
	*(bool *)(local_0 + 0x6d1) = false;
	if (!arg_8)
	{
		*(real *)(local_0 + 0x658) = *(real *)(local_0 + 0x65c);
		*(real *)(local_0 + 0x660) = *(real *)(local_0 + 0x664);
		*(vector3f *)(local_0 + 0x678) = *(vector3f *)(local_0 + 0x66c);
	}
	if (*(long *)(local_0 + 0x26c) == NONE)
		*(long *)(local_0 + 0x7fc) = function_1f5f30(arg_0);
	vector3f const *local_3 = (vector3f const *)(local_0 + 0x290);
	vector3f local_4 = *local_3;
	vector3f local_5 = *g_4687a4;
	vector3f local_6 = *g_4687a4;
	point3f local_7;
	function_b9dd0(arg_1, &local_7);
	real local_9 = function_29ab91(*arg_2);
	if (local_2)
	{
		if (!*(bool *)(local_0 + 0x5d0) || *arg_7)
			vector3f_scale(local_3, 2.0f, arg_2);
		bool local_10;
		bool local_11;
		vector3f local_12;
		if (function_1f9760(arg_0, arg_1, &local_7, local_9, &local_10, &local_11, &local_12))
		{
			*arg_7 = true;
			vector3f_scale(local_3, 2.0f, arg_2);
		}
		function_26c180(arg_0);
		vector2f local_13 = *(vector2f const *)arg_2;
		real local_14 = planar_normalize((point2f *)&local_13);
		vector2f local_15 = *(vector2f const *)local_3;
		planar_normalize((point2f *)&local_15);
		local_4 = *arg_2;
		real local_16 = 1.0f;
		real local_17;
		function_2922b0(arg_0, arg_1, &local_4, &local_6, &local_16, &local_17, true);
		if (function_30bf0(&local_4) == 0.0f) local_4 = *local_3;
		real local_19 = 0.05f;
		real local_18;
		if (*(real *)(local_0 + 0x47c) != 0.0f)
			local_18 = *(real *)(local_0 + 0x47c);
		else
		{
			real local_24 = 0.001f;
			real local_25 = local_14 * local_14;
			if (local_25 > local_24) local_24 = local_25;
			real local_20 = local_2->field_1c * 0.5f;
			local_20 *= local_20;
			local_20 /= local_24;
			local_20 *= 0.5f;
			real local_21 = dot_product2d_components(&local_13, local_15.i, local_15.j);
			real local_26 = local_21 > 0.0f ? local_21 : 0.0f;
			local_18 = (1.0f - local_26) * 0.5f;
			local_18 = local_18 * local_20 * 4.0f;
		}
		if (local_2->field_4c > local_19) local_19 = local_2->field_4c;
		local_18 = PIN(local_18, local_19, 1.0f);
		if (!(local_18 > local_17)) local_18 = local_17;
		vector3f local_27 = local_4;
		function_29b2e0(arg_0, arg_1, local_3, &local_4, local_18, &local_4);
		*(real *)(local_0 + 0x668) = local_18;
		real local_30 = local_2->field_50;
		vector2f local_20 = *(vector2f const *)&local_27;
		planar_normalize((point2f *)&local_20);
		local_30 *= function_1f9e70(arg_0, arg_1, (point2f const *)&local_7,
			&local_13, &local_20, &local_15, NULL, local_9, false);
		*arg_6 = false;
		if (local_30 > local_16) local_30 = local_16;
		vector3f_scale(&g_440b2c.forward, local_30, &local_5);
		if (local_2->field_68 > 0.0f)
		{
			vector3f const *local_23 = &local_1->velocity;
			real local_24 = local_23->k * local_3->k + local_23->j * local_3->j + local_23->i * local_3->i;
			real local_25 = local_5.i - local_24 / local_2->field_68;
			long local_26 = local_25 < 0.0f ? -1 : 1;
			local_5.i = (real)(sqrt(fabs((double)local_25)) * local_2->field_6c * local_26 + local_5.i);
		}
		vector3f_add(&local_5, &local_6, &local_5);
		vector3f previous;
		vector3f_scale(&local_5, 1.0f - local_2->field_64, &local_5);
		vector3f_scale((vector3f const *)(local_0 + 0x678), local_2->field_64, &previous);
		vector3f_add(&previous, &local_5, &local_5);
		local_5.i = PIN(local_5.i, -1.0f, 1.0f);
		local_5.j = PIN(local_5.j, -1.0f, 1.0f);
		local_5.k = PIN(local_5.k, -1.0f, 1.0f);
		*(short *)(local_0 + 0x656) = NONE;
	}
	*(vector3f *)(local_0 + 0x66c) = local_5;
	*arg_4 = 0;
	*arg_3 = local_4;
	*arg_5 = local_5;
}

// @flags /O2 /Ob1 /arch:SSE /Gr
/* VEHICLES.CPP: vehicles

The vehicle object type's callbacks (its definition at 0x467b40) and the
helpers only they call. */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "bit_vector.h"
#include "vector_products.h"
#include "matrix_transform.h"
#include "normalize3d.h"
#include "vector2f_normalize.h"
#include "vector2f_products.h"
#include "unknown_1428b0.h"
#include "unknown_1c62f0.h"
#include "unknown_1cafc0.h"
#include "unknown_1cec30.h"
#include "effects.h"
#include "bit_vector.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "unknown_1eb550.h"
#include "vehicle_ray.h"
#include "object_tag_definitions.h"
#include "sound_listener_math.h"
#include <math.h>
#include <string.h>

#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

#ifndef FLAG
#define FLAG(bit) (1 << (bit))
#endif

#ifndef SET_FLAG
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#endif

/* the vehicle (the unit fields, then the vehicle's own from +0x334; the
   fields read here) */
/* the driver's inputs as speeds: ahead, sideways, and the turn */
struct s_vehicle_controls
{
	real speed;
	real turn;
	real steering_angle;
};

/* The vehicle's own fields from 0x348 on, in groups. That they are grouped, and how, is a guess which nothing outside
   0xf3010 shows: a field read through one more level counts as one more expression, and with these levels 0xf3010's
   float products come out in retail's order. The other functions read the same fields without them. */
struct s_vehicle_status
{
	word flags;
	byte unknown02[2];
	byte airborne_ticks;
	byte unknown05[2];
	byte contact_ticks;
	byte unknown08[2];
	word contact_flags;
};

/* how much of the vehicle's weight its contacts carry, 0 to 1 */
struct s_vehicle_traction
{
	real fraction;
	real unknown04;
};

struct s_vehicle_motion_state
{
	s_vehicle_controls controls;
	real unknown0c[4];
	s_vehicle_traction traction;
};

struct s_vehicle_vehicle_part
{
	s_vehicle_status status;
	s_vehicle_motion_state state;
};

struct s_vehicle
{
	long definition_index;
	dword object_flags;
	byte unknown008[4];
	long next_object_index;
	long first_child_index;
	long parent_object_index;
	byte unknown018[0x30 - 0x18];
	point3f center;
	byte unknown03c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown0a0[0xaa - 0xa0];
	byte object_type;
	byte unknown0ab[0xb4 - 0xab];
	long havok_component_index;
	byte unknown0b8[0xbc - 0xb8];
	long unknown0bc;
	word flags_c0;
	byte unknown0c2[0x10a - 0xc2];
	byte flags_10a;
	byte unknown10b[0x118 - 0x10b];
	short unknown118;
	short unknown11a;
	byte unknown11c[0x120 - 0x11c];
	short unknown120;
	short unknown122;
	byte unknown124[0x12a - 0x124];
	short animation_state_offset;
	byte unknown12c[0x134 - 0x12c];
	dword flags_134;
	byte unknown138[0x148 - 0x138];
	dword control_flags;
	byte unknown14c[4];
	vector3f local_velocity;
	byte unknown15c[0x1b0 - 0x15c];
	real throttle;
	real steering;
	real unknown1b8;
	byte unknown1bc[0x248 - 0x1bc];
	long unknown248;
	byte unknown24c[0x25c - 0x24c];
	real unknown25c;
	real unknown260;
	byte unknown264[0x288 - 0x264];
	real unknown288[3];
	byte unknown294[0x2c4 - 0x294];
	real boost;
	byte unknown2c8[0x334 - 0x2c8];
	real unknown334;
	real unknown338;
	byte unknown33c[0x348 - 0x33c];
	union
	{
		struct
		{
			byte flags348;
			byte flags349;
			byte unknown34a;
			byte unknown34b;
			byte unknown34c;
			byte unknown34d;
			byte unknown34e;
			byte unknown34f;
			byte unknown350;
			byte unknown351;
			word unknown352;
			union
			{
				struct
				{
					real speed;
					real turn;
					real steering_angle;
				};
				s_vehicle_controls controls;
			};
			real unknown360;
			real unknown364;
			real unknown368;
			real unknown36c;
			real unknown370;
			real unknown374;
		};
		s_vehicle_vehicle_part vehicle;
	};
	real unknown378;
	real unknown37c;
	real unknown380;
	byte unknown384;
	byte unknown385;
	byte unknown386;
	byte unknown387;
	byte unknown388;
	byte unknown389[2];
	char gear;
	char unknown38c;
	byte unknown38d;
	short unknown38e;
	long unknown390[2];
	long unknown398[2];
	long unknown3a0;
	long unknown3a4;
	long unknown3a8;
	long unknown3ac;
	long unknown3b0;
	long unknown3b4;
	long unknown3b8;
	long unknown3bc;
	long unknown3c0;
	long unknown3c4;
	long unknown3c8;
	long unknown3cc;
	point3f unknown3d0;
	real unknown3dc;
	real unknown3e0;
	point3f unknown3e4;
	vector3f unknown3f0;
	real unknown3fc;
	long unknown400;
	short unknown404[12];
	short unknown41c[3][2];
};

struct s_vehicle_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_vehicle *vehicle;
};

#define VEHICLE_GET(index) (((s_vehicle_header *)g_4e0300->data)[(index) & 0xffff].vehicle)
#define VEHICLE_HEADER_GET(index) (&((s_vehicle_header *)g_4e0300->data)[(index) & 0xffff])
#define VEHICLE_OVERLAY(vehicle, index) (*(c_type_709360 *)&(vehicle)->unknown404[(index) * 2])
#define VEHICLE_OVERLAY41C(vehicle, index) (*(c_type_709360 *)(vehicle)->unknown41c[index])
#define VEHICLE_DEFINITION_GET(vehicle) (g_4e3b44[(vehicle)->definition_index & 0xffff].bytes)

/* a flags word read as bits */
struct s_vehicle_word_flag_bits
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word bit4 : 1;
	word bit5 : 1;
	word bit6 : 1;
	word bit7 : 1;
	word bit8 : 1;
	word bit9 : 1;
	word bit10 : 1;
	word bit11 : 1;
	word bit12 : 1;
	word bit13 : 1;
	word bit14 : 1;
	word bit15 : 1;
};

/* a flags dword read as bits */
struct s_vehicle_flag_bits
{
	dword bit0 : 1;
	dword bit1 : 1;
	dword bit2 : 1;
	dword bit3 : 1;
	dword bit4 : 1;
	dword bit5 : 1;
	dword bit6 : 1;
	dword bit7 : 1;
	dword bit8 : 1;
	dword bit9 : 1;
	dword bit10 : 1;
	dword bit11 : 1;
	dword bit12 : 1;
	dword bit13 : 1;
	dword bit14 : 1;
	dword bit15 : 1;
	dword bit16 : 1;
	dword bit17 : 1;
	dword bit18 : 1;
	dword bit19 : 1;
	dword bit20 : 1;
	dword bit21 : 1;
	dword bit22 : 1;
	dword bit23 : 1;
	dword bit24 : 1;
	dword bit25 : 1;
	dword bit26 : 1;
	dword bit27 : 1;
	dword bit28 : 1;
	dword bit29 : 1;
	dword bit30 : 1;
	dword bit31 : 1;
};

#define VEHICLE_DEFINITION_FLAGS(definition) ((s_vehicle_flag_bits const *)((definition) + 0x1ec))
#define VEHICLE_WORD_BITS(field) ((s_vehicle_word_flag_bits const *)&(field))
#define VEHICLE_DWORD_BITS(field) ((s_vehicle_flag_bits const *)&(field))


void __stdcall function_c42e0(long unit_index, void const *placement);
bool __stdcall function_10f430(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);
void __stdcall function_bd020(long object_index);
point3f *function_b9ef0(long object_index, point3f *result);
void __stdcall function_b9b90(long object_index, bool disable);
real function_d1210(long object_index);
// @retail 0x2053c0
void function_2053c0(real *value, real const *rates, real direction, real dt)
{
	(void)&direction;
	(void)&dt;
	if (direction != 0.0f)
	{
		real acceleration = (real)(fabs(direction) * rates[2] * dt);
		real deceleration = (real)(fabs(direction) * rates[3] * dt);
		if (direction > 0.0f)
		{
			if (*value <= -deceleration)
				*value += deceleration;
			else if (*value >= 0.0f)
				*value += acceleration;
			else
				*value = (*value / deceleration + 1.0f) * acceleration;
			*value = *value > rates[0] ? rates[0] : *value;
		}
		else
		{
			if (*value >= deceleration)
				*value -= deceleration;
			else if (*value <= 0.0f)
				*value -= acceleration;
			else
				*value = (*value / deceleration - 1.0f) * acceleration;
			*value = *value > -rates[1] ? *value : -rates[1];
		}
	}
}

// @retail 0x2054b0
bool function_2054b0(real *value, real const *rates, real direction, real dt, real target)
{
	bool result = true;
	if (*value > target)
	{
		function_2053c0(value, rates, -direction, dt);
		if (*value <= target)
			*value = target;
		else
			result = false;
	}
	else if (*value < target)
	{
		function_2053c0(value, rates, direction, dt);
		if (*value >= target)
			*value = target;
		else
			result = false;
	}
	return result;
}

/* the vehicle's animation state */
PRIVATE inline s_animation_state *vehicle_animation_state_get(s_vehicle *vehicle)
{
	return (s_animation_state *)((byte *)vehicle + vehicle->animation_state_offset);
}

/* places a vehicle from the scenario: the unit placement, and (when the
   placement asks) its parked animation */
// @retail 0xee910
void __stdcall vehicle_place(long vehicle_index, byte const *placement)
{
	function_c42e0(vehicle_index, placement + 0x4c);
	if (placement[0x50] & 2)
	{
		if (function_10f430(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x700005d, 0.0f, 0, 0))
		{
			vehicle_animation_state_get(VEHICLE_GET(vehicle_index))->channels_finish();
			function_bd020(vehicle_index);
		}
		else
		{
			function_10f430(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x400000c, 0.0f, 0, 0);
			function_bd020(vehicle_index);
		}
	}
}

/* clears a vehicle's driving state */
// @retail 0xee9b0
void __stdcall function_ee9b0(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	c_type_709360 *overlay;
	long i;

	vehicle->unknown34a = 0;
	*(word *)&vehicle->flags348 = 0;
	vehicle->unknown34b = 0;
	vehicle->unknown34c = 0;
	vehicle->unknown34d = 0;
	vehicle->unknown34e = 0;
	vehicle->unknown34f = 0;
	vehicle->unknown350 = 0;
	vehicle->unknown384 = 0;
	vehicle->unknown385 = 0;
	vehicle->unknown386 = 0;
	vehicle->unknown387 = 0;
	vehicle->unknown388 = 0;
	vehicle->unknown38e = 0;
	vehicle->unknown351 = (byte)NONE;
	vehicle->speed = 0.0f;
	vehicle->turn = 0.0f;
	vehicle->steering_angle = 0.0f;
	vehicle->unknown334 = 0.0f;
	vehicle->unknown338 = 0.0f;
	vehicle->unknown360 = 0.0f;
	vehicle->unknown364 = 0.0f;
	vehicle->unknown368 = 0.0f;
	vehicle->unknown36c = 0.0f;
	vehicle->unknown374 = 0.0f;
	vehicle->unknown370 = 0.0f;
	vehicle->unknown378 = 0.0f;
	vehicle->unknown37c = 0.0f;
	vehicle->unknown38c = (char)0xfe;
	vehicle->unknown380 = 0.0f;
	vehicle->gear = NONE;
	memset(vehicle->unknown398, 0, sizeof(vehicle->unknown398));
	memset(vehicle->unknown390, 0, sizeof(vehicle->unknown390));
	vehicle->unknown3ac = 0;
	word *flags = (word *)&vehicle->flags348;
	*flags |= FLAG(8);
	function_b9ef0(vehicle_index, &vehicle->unknown3d0);
	vehicle->unknown3b8 = NONE;
	vehicle->unknown3bc = NONE;
	vehicle->unknown3c8 = NONE;
	vehicle->unknown3c0 = NONE;
	vehicle->unknown3cc = NONE;
	vehicle->unknown400 = NONE;
	VEHICLE_OVERLAY(vehicle, 0).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 0).index = NONE;
	VEHICLE_OVERLAY(vehicle, 1).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 1).index = NONE;
	VEHICLE_OVERLAY(vehicle, 2).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 2).index = NONE;
	VEHICLE_OVERLAY(vehicle, 3).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 3).index = NONE;
	VEHICLE_OVERLAY(vehicle, 4).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 4).index = NONE;
	VEHICLE_OVERLAY(vehicle, 5).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, 5).index = NONE;
	overlay = &VEHICLE_OVERLAY41C(vehicle, 0);
	for (i = 0; i < 3; i++)
	{
		overlay->graph_index = NONE;
		overlay->index = NONE;
		overlay++;
	}
}

/* a new vehicle: its state reset, its physics, and its parked animation */
// @retail 0xeeb80
bool __stdcall function_eeb80(long vehicle_index, void const *data, long unused)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (*(long *)(g_4e3b44[*(long *)(definition + 0x38) & 0xffff].bytes + 0x24) != NONE)
	{
		vehicle->unknown3a0 = NONE;
		vehicle->unknown3a4 = NONE;
		vehicle->unknown3a8 = 0;
		vehicle->unknown3b0 = 0;
		vehicle->unknown3b4 = 0;
		function_ee9b0(vehicle_index);
		if (definition[0x2ac] & 1)
			function_b9b90(vehicle_index, true);
		if (VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
		{
			if (function_10f430(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x700005c, 0.0f, 0, 0))
			{
				vehicle_animation_state_get(vehicle)->channels_finish();
				return true;
			}
			function_10f430(vehicle_index, 0x7000001, 0x7000101, 0x7000101, 0x400000c, 0.0f, 0, 0);
		}
		result = true;
	}
	return result;
}

bool function_f42f0(long vehicle_index);

PRIVATE inline void vehicle_approach(real *value, real const *rates, real bound, real dt);

/* a vehicle's steering: the angle to its velocity, eased by the
   definition's steering curve, and its throttle and turn rates */
// @retail 0xeec90
void function_eec90(long vehicle_index, real *steering)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	vector3f left;

	cross3f(&vehicle->up, forward, &left);
	real angle = (real)atan2(left.k * vehicle->local_velocity.k + left.j * vehicle->local_velocity.j +
		left.i * vehicle->local_velocity.i, dot3f(&vehicle->local_velocity, forward));

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit3) &&
		!function_f42f0(vehicle_index) && !(function_d1210(vehicle_index) > 0.0f))
	{
		function_2054b0(&vehicle->speed, (real const *)(definition + 0x1f4), 1.0f, dt, 0.0f);
		function_2054b0(&vehicle->turn, (real const *)(definition + 0x22c), 1.0f, dt, 0.0f);
	}
	else
	{
		real throttle = vehicle->throttle;
		real const *rates = (real const *)(definition + 0x1f4);
		real bound = (0.0f > throttle ? rates[1] : rates[0]) * throttle;
		vehicle_approach(&vehicle->speed, rates, bound, dt);
		real turn_input = vehicle->steering;
		rates = (real const *)(definition + 0x22c);
		bound = (0.0f > turn_input ? rates[1] : rates[0]) * turn_input;
		vehicle_approach(&vehicle->turn, rates, bound, dt);
	}

	real maximum_angle = (*(real *)(definition + 0x250) == 0.0f ? 1.0 : *(real *)(definition + 0x250)) *
		0.017453292384743690;
	real exponent = *(real *)(definition + 0x254) == 0.0f ? 1.0 : *(real *)(definition + 0x254);

	if (angle < -3.1415927f)
		angle = -3.1415927f;
	else if (angle > 3.1415927f)
		angle = 3.1415927f;

	real ratio = (real)fabs(angle / maximum_angle);
	real sign = angle >= 0.0f ? 1.0f : -1.0f;
	real eased = (real)pow(ratio, exponent) * sign * maximum_angle;

	if (eased < -3.1415927f)
		eased = -3.1415927f;
	else if (eased > 3.1415927f)
		eased = 3.1415927f;

	real target = !vehicle->gear ? 0.0f - eased : eased;
	real rate = *(real *)(definition + 0x210) * 0.017453292f;
	/* the steering limits in degrees: +0x204 the largest angle, +0x208 the smallest */
	real_bounds angles = *(real_bounds const *)(definition + 0x204);
	real minimum = angles.hi * 0.017453292f;
	real maximum = angles.lo * 0.017453292f;
	real difference = target - vehicle->steering_angle;

	if (difference != 0.0f)
	{
		real direction = difference > 0.0f ? 1.0f : -1.0f;

		vehicle->steering_angle = direction * rate * dt + vehicle->steering_angle;
		if (minimum > vehicle->steering_angle)
			vehicle->steering_angle = minimum;
		else if (vehicle->steering_angle > maximum)
			vehicle->steering_angle = maximum;

		real remaining = target - vehicle->steering_angle;

		if (remaining != 0.0f)
			remaining = remaining > 0.0f ? 1.0f : -1.0f;
		if (direction != remaining)
			vehicle->steering_angle = target;
	}
	*steering = eased;
}

/* a pointer to the 2d forward default, the identity's x axis (0x468778, to 0x440b30). unknown_1b0cd0.cpp
   defines a vector2f pointer of the same name and value, which C++ keeps as a separate variable. */
extern vector2f *g_468778;

/* 2d vector math helpers matching vector3f_assign / vector3f_add_scaled */
PRIVATE inline void vector2f_assign(vector2f *vector, real i, real j)
{
	vector->i = i;
	vector->j = j;
}

PRIVATE inline void vector2f_perpendicular(vector2f const *vector, vector2f *result)
{
	result->i = 0.0f - vector->j;
	result->j = vector->i;
}

PRIVATE inline void vector2f_add_scaled(vector2f const *a, vector2f const *b, real scale, vector2f *result)
{
	result->i = b->i * scale + a->i;
	result->j = b->j * scale + a->j;
}

/* direct turn control: the input turned into the frame of the velocity,
   the angle it asks the vehicle to turn, and whether it's reversing */
// @retail 0xef070
void function_ef070(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector2f velocity;
	vector2f forward;
	vector2f heading;
	vector2f input;

	real input_magnitude_squared = length_sq3f((vector3f const *)&vehicle->throttle);

	velocity = *(vector2f const *)&vehicle->local_velocity;
	planar_normalize(&velocity);
	vector2f_assign(&input,
		vehicle->throttle * velocity.i - vehicle->steering * velocity.j,
		vehicle->throttle * velocity.j + vehicle->steering * velocity.i);
	forward = *(vector2f const *)&vehicle->forward;
	if (planar_normalize(&forward) == 0.0f)
		forward = *(vector2f const *)g_468778;

	vector2f left;
	vector2f_perpendicular(&forward, &left);

	heading = *(vector2f const *)&vehicle->local_velocity;
	if (planar_normalize(&heading) == 0.0f)
		heading = *(vector2f const *)g_468778;

	real k = 1.0f - dot_product2d(&heading, &forward);
	vector2f blend;
	vector2f_add_scaled(&heading, &forward, k, &blend);
	if (planar_normalize(&blend) == 0.0f)
		blend = forward;

	vector2f blend_left;
	vector2f_perpendicular(&blend, &blend_left);

	bool reversing = (real)fabs(atan2(dot_product2d(&input, &blend_left), dot_product2d(&blend, &input))) >= 1.9198622f;
	real angle = (real)atan2(dot_product2d(&input, &left), dot_product2d(&forward, &input));
	real offset;

	if (reversing)
		offset = angle > 0.0f ? -3.1415927f : 3.1415927f;
	else
		offset = 0.0f;
	angle = offset + angle;
	vehicle->gear = length_sq3f((vector3f const *)&vehicle->throttle) != 0.0f ? !reversing : vehicle->gear;

	real steer = PIN(*(real *)(definition + 0x220) * angle, -0.78539819f, 0.78539819f) * 1.2732395f;
	real const *rates = (real const *)(definition + 0x22c);
	real bound = (0.0f > steer ? rates[1] : rates[0]) * steer;
	real dt = g_510c54->rate;

	vehicle_approach(&vehicle->turn, rates, bound, dt);
	word_flags_set((word *)&vehicle->flags348, 9, reversing && input_magnitude_squared > 0.09f);
}

/* the vehicle tuning values (0x4678b8..0x4678d8) */
real g_4678b8 = 1.5f;
real g_4678bc = 1.5f;
real g_4678c0 = 1.5f;
real g_4678c4 = 1.5f;
real g_4678c8 = 0.5f;
real g_4678cc = 7.5f;
real g_4678d0 = 0.1f;
real g_4678d4 = 0.4f;
real g_4678d8 = 0.4f;

/* a pointer to the negative identity's second row, (0, -1, 0) (0x4687b8, to 0x440b70) */
vector3f *g_4687b8 = (vector3f *)&g_440b60.left;

/* moves a value toward a bound by the definition's rates, without
   passing it */
PRIVATE inline void vehicle_approach(real *value, real const *rates, real bound, real dt)
{
	if (*value > bound)
	{
		function_2053c0(value, rates, -1.0f, dt);
		if (bound >= *value)
			*value = bound;
	}
	else if (bound > *value)
	{
		function_2053c0(value, rates, 1.0f, dt);
		if (*value >= bound)
			*value = bound;
	}
}

/* a vehicle's control: its drift and boost flags, braking, the steering of
   its control type, and its root node's movement */
// @retail 0xef4f0
void __stdcall function_ef4f0(long vehicle_index, real *steering)
{
	s_vehicle_header *header = VEHICLE_HEADER_GET(vehicle_index);
	s_vehicle *vehicle = header->vehicle;
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool special = function_f42f0(vehicle_index);
	bool braking = special || (vehicle->control_flags & 0x800);

	if (*(short *)(definition + 0x1f0) == 5)
	{
		real throttle = PIN(vehicle->throttle, 0.0f, g_4678d4);

		if (throttle == vehicle->throttle)
			vehicle->throttle = g_4678d4;
	}
	*steering = 0.0f;
	word_flags_set((word *)&vehicle->flags348, 3, (vehicle->control_flags & 2) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit4) &&
		(vehicle->throttle > 0.0f && 0.0f > vehicle->speed || 0.0f > vehicle->throttle && vehicle->speed > 0.0f));
	if (TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit17))
		word_flags_set((word *)&vehicle->flags348, 5,
			TEST_FIELD_BIT(((s_vehicle_flag_bits const *)&vehicle->control_flags)->bit11));
	*(word *)&vehicle->flags348 &= ~FLAG(4);
	if (TEST_FIELD_BIT(((s_vehicle_flag_bits const *)(definition + 0xbc))->bit28) &&
		(braking || vehicle->unknown334 > 0.0f))
	{
		word_flags_set((word *)&vehicle->flags348, 4, vehicle->unknown334 > vehicle->unknown338);
		if (braking)
		{
			vector3f *input = (vector3f *)&vehicle->throttle;

			*input = *g_4687a8;
			if (special)
			{
				if (vehicle->unknown350 == 1)
				{
					real rate;

					*input = *g_4687ac;
					if (*(real *)(definition + 0x22c) >= 0.0f)
						rate = *(real *)(definition + 0x22c);
					else
						rate = 0.0f - *(real *)(definition + 0x22c);
					vehicle->turn = rate;
				}
				else if (vehicle->unknown350 == 2)
				{
					real rate;

					*input = *g_4687b8;
					if (*(real *)(definition + 0x230) >= 0.0f)
						rate = *(real *)(definition + 0x230);
					else
						rate = 0.0f - *(real *)(definition + 0x230);
					vehicle->turn = 0.0f - rate;
				}
			}
		}
	}

	switch (*(short *)(definition + 0x1f2))
	{
	case 0:
		function_eec90(vehicle_index, steering);
		break;
	case 2:
		function_ef070(vehicle_index);
		break;
	}

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit7))
	{
		s_vehicle *current = VEHICLE_GET(vehicle_index);
		point3f const *root = (point3f const *)((byte *)current + *(short *)((byte *)current + 0x116) + 0x28);
		real dt = g_510c54->rate;
		real root_input = vehicle->unknown3e0;
		real const *rates = (real const *)(definition + 0x1f4);
		real bound = (0.0f > root_input ? rates[1] : rates[0]) *
			root_input;

		vehicle_approach(&vehicle->unknown3dc, rates, bound, dt);
		vector3d_from_points3d(&vehicle->unknown3e4, root, &vehicle->unknown3f0);
		vehicle->unknown3e4 = *root;
	}
}

void function_ba1d0(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

/* a float rounded to an integer (fld, fistp) */
__forceinline long vehicle_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* a vehicle's flip mode (1 and 2 spin it about its side, 3 and 4 about its forward) */
PRIVATE inline byte vehicle_flip_mode(s_vehicle const *vehicle)
{
	return vehicle->unknown34d;
}

/* flips a vehicle back over: a spin about its forward (or its side) for up
   to two seconds while it's upside down */
// score 4 (was 4): the side cross's i-by-k and j-by-i products still load forward.i and up.i where retail loads
// up.k and forward.j; every other form below moves at least one other product.
// MiniMax I (11-17): the flip rate reads the up vector's k member directly, so the up pointer serves the first
// cross alone: 2 (was 4), with retail's length. The side cross's staged products then load retail's operands and
// only its a->k * b->j term still takes the up component in the register where retail takes the forward's; the
// pointer at both crosses (94) and the pointer removed (6) both move away, and a permuter over 34 tries found
// nothing below 2.
// MiniMax I (11-14): the side cross through the shared staged cross helper (cross3f_staged) 6 (was 8);
// cross3f_staged at the first cross as well 10; the two count variables, the compound sum and the
// swapped operands of 0xf6060's marker sum all leave that sum in EAX.
// MiniMax R (11-15): no new form, no lower score (4): the plain cross helper (cross3f) for the side cross gives 6 with
// retail's length, and the two cross terms still load the other operand there, and the same two terms in the dot
// product load the other operand as well, so the staged helper stays; the cross terms this lane cannot change are
// the ones the helper's body fixes.
// MiniMax R (11-15): no new form, no lower score (4): the four instructions left are the operand order of two of
// the six products of the staged cross (the second one, at retail 0xefa42 and 0xefa4e: here the forward's component
// goes in the register where retail puts the up vector's); the helper's body is in a header this lane may not edit,
// and handing it the up vector's pointer instead of its address scores 94 (735 bytes against retail's 751), so the
// direct address stays. This file's build flags were also tried without LTCG (the @flags line with /GL-), which
// leaves this function at 191 and the other two of this file at 596 and 843, so the file stays /GL.
// Earlier at 4 (was 8): retail's frame, length and exit agree. In the staged side cross, retail loads up.k
// for forward.i * up.k and forward.j for forward.j * up.i; ours loads the other operands. Earlier
// versions also differed at the first cross's k term, the side cross's i term and the dot's i term.
// Kept: one `bool result` exit, the
// failure arm first (`if (!(...)) { clears } else { ...; result = true; }`) and word_flags_set for the
// flag clear (the clear stays a fused `and byte` last, as retail).
// Round 130: result + else-arm stores with `flags348 &= ~0x40` 30 (759 B, clear split), with a word
// clear or a bit-field clear 15 (clear moves first), SET_FLAG 15, word_flags_set/byte_flags_set 12/12
// (tail exact, six products flip), both helpers with the two returns 12/12 (753 B), the failure arm
// first 8 (kept); on it: an up pointer local 94, a named dot result 10, `-(up.k / rate * 2)` 159,
// De Morgan tests 11, byte_flags_set 8, result declared first 178. A compile-only screen (products
// match the full build) found none under four flips in 576 combinations of declaration orders,
// result placements, cross3f_staged for either cross, the up pointer, named dot and rate forms.
// Before round 130 (score 12): three products with up.j keep it in a register (retail folds it as the
// memory operand: the first cross's k term and the side cross's i and k terms), and the fail path
// re-zeroes AL before returning false (retail returns the entry's zero), two bytes over retail.
// Double literals 98; shared crosses 140; both 79 (kept); angular/both scales 83/83;
// scaled sum 83; single result/vector names 79/79; seven scalar name/scope forms 79;
// coefficient at use 93, with shared sum 95.
// Round 90: `down` computed after the side cross 93 (rate then stays in xmm7, no spill); dot terms
// i,k,j 80, k,j,i 79; dot3f for the dot 79; dot3f inside vector3f_scale for the projection 79.
// Round 77: `strength *= rate` 76 (strength in the rounding value's slot, as retail); with `down`
// after the cross 93, with dot3f in vector3f_scale 76; side-block product/sum operand orders, statement
// orders, cross3f_staged, vector3f_add_scaled / vector3f_scale + vector3f_add with a `down` local and
// every placement of the side/down declarations 76 (down assigned before the cross) or 91 (after);
// vector3f_add_scaled with `0.0f - forward.k` as its argument 16; the angular velocity through
// vector3f_scale 12 (all kept); then cross3f_staged for either cross 16/18/25; `rate *= strength` 20;
// the hand projection 20; a result per arm 30, an else arm 12, chained zero stores 14, the flag
// cleared first 27; the condition in a bool returned at one/two exits 32/20.
// Round 31: one `bool result` exit (false, success sets true, the stores in an else) declared
// first 188, after the lookups 30 (no re-zero, but the flag clear splits into load/and/store), between
// them 62, set before the 34e increment 30; with the flag cleared first 15 (751/751, exit as retail but
// the flag store first). A compile-only screen reproduces the product operands exactly: every result
// form flips three more products; the helper's component order (all six, staged or not), operand text
// order, inline/forceinline, local declaration order, the if/else inverted and the rate computed first
// never give the first cross's f.i load, which moves only when the side block is removed.
// Round 425: native rate clamp 12; strength if/else 140; writable flag bit 15; shared byte clear 12;
// clamp/strength 140, clamp/bit 15, strength/bit and all 140. All original source restored.
// Round 48: shared up at both crosses 141; shared forward 204; both 209; forward-default axis 169;
// angular copy/in-place scale 266/91; full forward snapshot 226; up snapshot with rate 146;
// branch-scoped up at the first/side cross 150/109. Original body restored.
// Round 132: the product choice follows the order VC first meets each field in dominating code (an
// earlier read of one operand makes it the memory operand), so it moves with the condition and the
// rounding (with the rounding out of line 3 flips, with a cast in its place 5). Five real trials,
// all on the kept form: linear/angular/axis declared before strength with the side cross through
// cross3f_staged 6; that with `result = true` before the increment 6; axis/angular/linear before
// strength, staged side cross and De Morgan tests 9; linear/axis/angular before strength, staged side
// cross, De Morgan tests and the axis if/else inverted 9; angular/linear/axis after strength,
// `result = true` first and the staged side cross 6. A compile-only screen of 1500 random combinations
// (declaration orders, flag helper, result placement, staged crosses, side scale+add, De Morgan,
// inverted axis branch, side and rate declared early, named dot) found none under three flips; the
// condition's spellings (casts, operand sides, `!= 0`) and local names give identical code.
// Lane 13 round 28: dot3f(&velocity, &forward) 8 (same code); an up pointer used only at the first cross 4 (first
// cross and the dot's i term then retail's); with cross3f_staged for the side cross 2 (only the side cross's
// `a->k * b->j` still loads up.j; a one-use pointer, so kept only on a match); cross3f_staged for the side alone 6;
// the up pointer at the first cross and the rate with the staged side 4 (the side's i/j pairs flip instead; the
// side cross still reads vehicle->up). Compile-only screens: the pointer at both crosses 5 flips, a forward
// pointer at any use 2-15, 256 helper/pointer combinations and 400 random ones (scopes, scale forms, named
// dot, strength if/else, `rate *= strength`, declaration orders) at best 1 flip; the pointer's name changes nothing.
// J220: complete mode byte/short/long 172/158/158; result byte/short/long 174/180/178;
// angular output as axis workspace 30, with byte mode 174. Post-reader mode
// byte/staged-side/short/long 10/19/38/31 (partial observations, exact-only). One common cross
// direct/staged before rate clamp 194/194, after clamp 223/223.
// Round 80: side cross from the axis copy 113 (731 bytes); scale coefficient from axis.k 51;
// the two-flip form with axis.k 57, with the side cross from axis 116 (730), with both 124 (728);
// projection through axis then copied back 73 (775), on the two-flip form 72 (775), with the
// velocity call selecting its output 157 (795). Restored.
// Round 134 (lane 6), at 8: a pointer-returning cross helper at both crosses 8; the file's own vehicle_cross at both
// crosses 8; the positive test with the clears in an else 12; a two-level nested test with the clears under
// `if (!result)` 12; the pointer-returning cross with the angular scale after the projection 33. Compile-only screen
// (exact for these products): the pointer-returning or file cross at either cross alone, the angular scale after the
// projection, `v * s` scale helpers and `up.k <= 0.9f` keep all four flips.
// Round 92 (lane 9), at 8: dead pointer locals (diagnostic) only change which forward products flip (1-8 give
// 10/10/12/15/15/6/8/8, never 0). Grid of an up pointer at the first cross (U), cross3f_staged for the side cross (S),
// a named dt (D), a named dot (N) and a forward pointer used throughout (F), 32 combinations: S 6, U+S 6, U+N 6, U 8,
// N 10, D 14, S+N 19, S+D 23, every form with F 164; with dead locals on S/U+S/U+N the best is U+N 4 (left: the side
// cross's forward.k * up.j and the dot's i term). All are one-use forms, kept only on a match.
// Round 78 (lane 10, fast): the vehicle through the existing inline getter `(s_vehicle *)havok_object_get(...)`
// 8 (same code); an up pointer for the condition, the rate and both crosses 98 (735 bytes); the up pointer
// after the velocity call at both crosses 96, with the rate too 96 (735 bytes each); cross3f_staged for the
// first cross alone 10.
// Round 95 (lane 9), at 8: 9-16 unused locals at the top 12/10/12/15/15/6/8/8 (period 8, never 0); the crosses
// and the dot written out (diagnostic) 24/83/93/94, the dot alone 10; vehicle_cross at the side cross 8;
// vehicle_cross first with cross3f_staged at the side 6; cross3f_staged first with vehicle_cross at the side 10;
// cross3f_staged at both 10; the strength test as `mode == 4 || mode == 2` 10; a tick-length getter for the rate 12.
// Round 84 (lane 10, fast), at 8: an up pointer at the first cross with cross3f_staged at the side cross 6 (current
// body; one-use pointer, needs a match); axis set to forward before the mode test with the cross overwriting it 173;
// the side scale named before the side cross 82; the three vectors declared at function scope 11; the velocity call
// before the strength value 146; cross3f_staged at the side with the dot as dot3f(&linear_velocity, &forward) 8.
// m3 lane 1 r95 (fast), at 8: re-measured lane 10 r84's up pointer at the first cross with cross3f_staged at the side 6
// (the first cross's k row and the dot's i term become retail's, the first cross's two up.i products flip to load forward,
// and the side cross's forward.k * up.j still loads up.j; lane 13 r28 reported 2 for a like form), lane 10 r78's pointer
// at both crosses 96 (735 B) and round 92's plain-side pointer form 8. New: the pointer declared before the mode test with
// the staged side 6 (same three flips); that with the dot as dot3f(&linear_velocity, &vehicle->forward) 8 (the dot's i term
// flips back; with the plain side cross it flips back too, so the staged side cross sets it); an up pointer declared with
// the lookups and used at the condition and the first cross only 10; a forward pointer for the dot and the projection
// scale only 50; the axis if/else inverted (`!= 4 && != 3` with the copy first) 8 (same code).
// Round 192 (m3 lane 4, Fable then Opus): MATCH (8 -> 0, plain and full check) with three new one-caller
// PRIVATE __forceinline helpers (vehicle_flip_strength, vehicle_flip_rate, vehicle_forward_speed: each declares
// its own local, which moves retail's product operand loads). NOT kept (coordinator review 11-13): invented
// one-caller helpers are reverted even with a match. Lead: the locals those helpers declare set the operand
// order; look for an existing helper or inline (the vector math or vehicle headers) that would declare them.
// P443: Entry-bit result, coefficient/axis/correction predicates, bounds receiver, projection predicate,
// double-factor angular scale and vector-setter axis copy: 8/18/42/14/10/10/138/199. A 300 s permuter, 36 trials,
// no lower than 8. NOT kept: no exact operand repair; original body and all shared helpers restored.
// P445: Const definition receiver, separate final angular coefficient, exhaustive bounded-rate result,
// consumed scale return, widened completed dot transport, angular-output side workspace, duration and
// elapsed-tick producers: 8/14/10/10/87/8/191/26. NOT kept: no exact product-load repair; whole body restored.
// P461: Success-default outcome bool/byte/short/long 8/201/206/204; complementary
// rejection outcome bool/byte/short/long 210/210/215/213. NOT kept: no exact
// product-load repair; original failure-first result graph and complete body restored.
// MiniMax A (11-13): no new form tried this round, no lower score (8): all four differences are still the
// mulss operand order - this build loads the [edi+..] operand into the destination register first in both cross
// products and in both speed products, retail loads the other one first; retail's own two crosses use opposite
// orders, so the order is register pressure and not the source, and round 192's match needed three invented
// one-caller helpers that the coordinator rejected; the lead is an existing helper or inline that declares the
// same locals.
// Round 121 (m3 lane 9, fast), at 6: the two-second tick count through the codebase's two-local seconds-to-ticks
// rounding helper shape (ticks_real, ticks), used at all three vehicle_round sites (here, 0xf5e00, 0xf4800) 6 (same
// code in all three: helper locals inside the condition do not move the products).
// J262: staged side cross in place on up/forward copies 104/109; correction sum into side 137; selected axis pointer
// 190; named per-second rate 15; PIN in the strength update 4; separate projected output 63; shared up reference 98;
// memcpy for the forward copy 4; staged primary cross in place on the axis 186. Opening body restored.
// Coordinator review 11-17 (MiniMax I): NOT kept, 4 -> 2: the rate read through vehicle->up.k where the body
// already holds up = &vehicle->up is a re-read of a value held in a local, a steering form kept only with a byte
// match.
// M3 lane 8 r188 (fast; a compile-only screen of this file reproduces the products exactly): the tick length through
// a file-scope forceinline getter returning `real const &` (the shape of unknown_1cec30.cpp's step getter) 4 with the
// rate on `up->k` (same code); 2 with the rate on `vehicle->up.k` and the pointer at the first cross only (MiniMax I's
// form, the same flip left: the side cross's forward.k * up.j loads up.j); 6 without the up pointer; the getter
// returning by value 17 (the condition's exit jumps move, +0x41); the clamp through an inline pin function nested in
// the rate's definition with a named dot 92; round 192's shape without its helpers (plain crosses, no pointer, the
// getter, a named dot) 10. Compile-only screens on the getter: the up pointer at each subset of first cross, rate and
// side cross with plain or staged crosses (32 forms) at best one flip (the side cross's forward.k * up.j); with the
// side as scale-and-add, `rate *= strength`, swapped dot operands, a mode local, a named tick count, named clamp bounds
// or the PIN macro for the clamp (128 forms) the same one flip at best; macro crosses, dot and scale (96) at best 3;
// dead locals and dead inline locals at the top, before the first cross, inside the side block and before the
// projection (288 diagnostic points) never 0. That product is retail's only with the rate read through the pointer,
// which flips the side cross's i-by-k and j-by-i terms instead.
// M3 lane 9 r143 (a reduced-link LTCG screen of this file, exact against the fast build): `side` declared with the other
// vectors at the top of the arm 4 (same code); the up pointer dropped with the rate on vehicle->up.k 6; MiniMax I's rate on
// vehicle->up.k re-measured 2 (not kept, see above); 1-8 dead locals inside the side block 6/8/6/4/6/10/4/4 and on the 2 form
// 4/10/8/10/12/12/6/2 (diagnostic, never 0: no count fixes the side cross's last product with the others).
// M3 lane 1 r128 (a compile-only screen of this file, exact for the products against --fast): redundant parens act
// only around a float operation and shift every later product by their count mod 4 (0x153d10's lever; parens around
// a leaf, a call argument, an integer or pointer sum, or the strength test change nothing). The rate's division in
// 0/1/2/3 pairs leaves products [8,9]/[6,8,10]/[6]/[6,7,8,11] of the side cross flipped (two pairs: 2, the side
// cross's forward.k * up.j then loads up.j); the condition's tick product in parens moves the first cross as well
// (one pair 8; with one pair at the rate too 4); the rate on vehicle->up.k with one pair 8; `-2.0f * (up->k / rate)`
// 6; the side scale and the dot named 97 (734 B). Screens, never under one flip: rate parens x condition parens x up
// pointer at the cross/rate x cross3f/cross3f_staged at either cross (191 forms); the up pointer declared at the top
// or in the arm and used at any subset of the condition, first cross and rate (176); a forward pointer at any subset
// of its uses (248, 8-10 flips); a named side scale, named dot and mode local with the parens (256); 1-7 dead locals
// at the top or in the side block with the parens (diagnostic, 448); `strength = strength * rate` / `rate * strength`
// and `(-2.0f)` with the parens (96).
// M3 lane 16 r151 (fast), at 4: the mode byte in a named local for the three mode tests 122; the projection's dot named
// (`real speed = dot3f(...)`) 13; the side scale named after the side cross 94 (735 B); the clamp bounds in named locals
// read twice each 93; the eleven other combinations of those four 92-169; `up` as a const reference 4 (same code); the
// up pointer scoped to the first-cross branch with the rate on vehicle->up.k 6.
// M3 lane 6 r210 (fast), at 4: a redundant `result = false;` closing the failure arm 4 (same code); the side term as
// vector3f_scale of the side by `0.0f - forward.k` then vector3f_add (side, axis) / (axis, side) 32/32; the projection's dot
// through the header's basis_dot_xzy (forward, velocity) / (velocity, forward) 8/10; `side` declared at the function's top 4
// (same code); the side scale named (`real down = 0.0f - forward.k;`) ahead of the side cross 78.
// M3 lane 4 r233 (h2m fast; picked with a compile-only product screen), at 4: the strength constants as floats 141 (retail
// loads doubles); the rate clamp as one conditional chain 4 (same code); `strength * rate` passed to the angular scale 93
// (759 B); the flag bit tested and cleared through 0xefc30's writable bit view 162; re-measured: the up pointer at the side
// cross too 94 (735 B), the dot named 13. Compile-only (2 flips each, the same products): a typed definition view for the
// three definition fields, the tick compare reversed, `up` declared first in the arm, `rate` or `side` declared with the
// vectors, `strength = rate * strength`; a named side correction 4 flips.
// M3 lane 7 r203 (h2m fast), at 4: a `real const *` to the definition's two rate bounds 13; a const alias of the vehicle
// pointer for the side cross and its down term 11; `byte const *definition` 4 (same code); the rate computed ahead of the
// axis choice 165; `strength *= rate` after the side block 72 (757 B).
// M3 lane 15 r121 (h2m fast), at 4: no result local (the failure arm returns false, the success path true) 10 (753 B);
// the flag clear as the bitfield store `((s_vehicle_word_flag_bits *)&vehicle->flags348)->bit6 = false;` (0xf0fd0's
// spelling) 7: the side cross's forward.j * up.i becomes retail's, but the first cross's up.j * forward.i flips and the bit
// clear is scheduled ahead of the byte clears; on that, the rate on vehicle->up.k 9, that with no up pointer 15, plain
// cross3f at the side 7, the up pointer at the side cross 96 (735 B), cross3f_staged at the first cross 16, the rate on
// vehicle->up.k with the plain side cross 9; `strength *= rate;` after the side block 72 (757 B); the entry test by De
// Morgan 4 (same code); the tick count without the `(real)` cast 4 (same code).
// M3 lane 11 r144 (h2m fast; a compile-only product screen of this file, exact against the fast build). Diagnostics with
// dead forced-inline helpers holding one local each (reverted at once): the products follow the count of inlined-helper
// locals by position, period 8, where an unused helper result, a constant argument and a long or pointer result add
// nothing and a byte or short accessor result adds one. Four such locals between the two crosses give all 15 products as
// retail; with the first cross through cross3f_staged (three locals of its own) ONE such local anywhere from the strength
// to the side test does, and the fast build then MATCHES (dead helper, not kept). On that staged form the state is
// unique: 0-7 dead function locals against 0-7 helper locals ahead of the velocity call give zero flips only at 0 and 1;
// a local ahead of the condition, in the failure arm or any function local (any scope) leaves the side cross's
// forward.j * up.i (2); one after the side cross leaves 4. Real forms, none a match: cross3f_staged at the first cross
// with the up pointer 4 (the side cross's k row flips instead); that with a seconds-to-ticks wrapper round the rounding
// helper 2 (the wrapper's result counts ahead of the rounding local, where it must count after it); compile-only on the
// staged form: the tick rate through a short accessor 1 flip, the flip mode through a byte accessor at any subset of
// its seven reads 1-4 flips (as a long accessor no change), the tick length through a by-value getter 2, the clamp
// through an inline pin function (ternary, two returns, a result local, const references) 1-4, pointer-returning
// crosses no change, the up pointer at every subset of condition, first cross, rate and side cross 1-6, the success arm
// written first 2; 1500 random combinations of those forms with the vectors' declaration orders, the side vector's
// scope, byte_flags_set and the dot's argument order: none under one flip. Existing inlines of other files called for
// the rate's tick length (fast): src/devices.cpp's by-value getter 4 on the staged form (other two products flip) and 17
// on the plain one; src/unknown_1cec30.cpp's reference getter 4 / 4 (same code). The flag clear through bit_vector.h's
// one-local dword setter (compile-only) 3 flips and two instructions more. Lead: an existing inline with exactly one
// local (or one byte/short result) used between the strength and the side test, on the staged first cross.
// M3 lane 11 r148 (h2m fast; the compile-only product screen agrees), at 4: a file-local by-value tick-length getter for
// the rate on the staged first cross 4 (products 6 and 11 flip instead; a float-returning getter moves the products
// with or without a local of its own, and 0-7 dead helper locals beside it never give 0), on the plain first cross 17;
// the mode through a byte accessor at all seven reads 3 flips, at the six tests 3 flips (compile-only). Diagnostics
// (reverted at once): on the staged first cross one dead helper local anywhere from the else arm's top to just before
// the side cross MATCHES (fast), and so does a byte accessor at one mode read (the axis test's first compare). No
// existing cross helper in the tree has four locals.
// M3 lane 5 r236 (H2M_FAST; S = cross3f_staged at the first cross, 4), at 4: S with the axis copy through the header's
// vector3f_assign 199 (720 B), the plain cross with it 199; S with the clamp tests written rate-first 4 (same code); S with
// a `real_bounds const *` to the definition's two rate bounds (+0x23c, the existing two-real bounds type) declared just
// before or just after the rate 2 (left: the side cross's forward.j * up.i; the function-local plateau), declared at the
// arm's top, after the strength, after the velocity call or beside `up` 4 each (the first cross's forward.i * up.j flips
// instead), on the plain cross 11-15; a 48-form grid on it (real or bounds pointer, before or after the rate, the clamp as
// the if-chain or PIN, `side` in its block or at the arm's top, the file's `real dt` idiom none/first/second) 2 without
// dt, 12 with it; the clamp through the existing cross-file real_pin (0x2a0c90's file linked) 90, as the rate's
// initialiser 92.
// M3 lane 7 r217 (H2M_FAST), at 4: re-measured the lead: cross3f_staged at the first cross 4 (+0x1e1), plus one dead
// forced-inline helper local after the strength update MATCH (diagnostic only). Real forms on the staged first cross:
// the rate on vehicle->up.k (up pointer at the first cross only) 4; the file's `real dt = g_510c54->rate;` for the
// rate's tick length 6; a ticks-to-time inline `(real)ticks * rate` called with 1 (the tick-length idiom of the other
// sites) 4, with a real parameter 4, with a named result 4/4 (long/real), on the plain first cross 4/17/4/17; a byte
// mode local read after the velocity call for the axis and side tests 6 (plain first cross 13); no up pointer at all 10.
// M3 lane 7 r219 (H2M_FAST), at 4 (S = cross3f_staged at the first cross): S with `-2.0f * (up->k / rate)` 6; S with the
// angular scale done in place on the axis and then copied 86 (774 B); the side scale as `-vehicle->forward.k` 4 and on S 4
// (both the same code as `0.0f - k`); S with the tick product written `2.0f * (real)ticks` 4; S with the up pointer declared
// at the function's top 4. New regime: the success arm first with the three clears in an else 4 (+0x131, same layout: the
// side cross's j-by-i product becomes retail's, but the first cross's k-row up.j * forward.i and the side cross's i-by-k
// flip instead); on it: S 13, S with a plain side cross 4, the plain side cross alone 4, the rate on vehicle->up.k 6 (each
// cross choice), no up pointer 12-14, the dot as (velocity, forward) 4, the up pointer at the top 4, `strength` declared
// after the vectors 4, `-k` 4, byte_flags_set for the clear 4, the bit-field clear 7; 1/2/3 redundant paren pairs at the
// rate's division 4/6/10 (S with the plain side 6/6/8), at the tick product 4/12/12 (6/12/10).
// M3 lane 5 r241 (H2M_FAST), at 4 (S = cross3f_staged at the first cross, re-measured 4): S with a `vector3f const
// *forward` in the side block for the side cross and its down term 93 (735 B: the pointer is materialised), the same on
// the plain first cross 93, with the `up` pointer at the side cross too 96 (734 B); S with the clamp through PIN in the
// strength update or as `rate = PIN(...)` 4/4 (same code); the strength as `-0.3` then `if (mode == 2 || mode == 4)
// strength = 0.3;` 143 on S and on the kept body.
// M3 lane 4 r261 (fast screen, 4). Reading: each product's operands are ordered by a rank built from the base symbol's
// first-reference ordinal and the field offset; the side cross reads up through the vehicle pointer (+0x7c..0x84) and
// forward through the cached forward address, so its i-by-k and j-by-i products flip with one more inline-expanded
// symbol in the arm (the earlier dead-helper-local diagnostic). Forms: plain cross3f at both crosses 6; cross3f_staged
// at both 4 (the other two products flip); plain cross3f at both with the up pointer at the side cross 94 (735 B); the
// side scale as `-vehicle->forward.k` 4 (same code); the rate as `up->k / rate` then `rate *= -2.0f` 6; `strength =
// rate * strength` 4 (same code). All restored.
// M3 lane 13 r159 (H2M_FAST; S = cross3f_staged at the first cross, re-measured 4 at +0x1e1): S with the projection's dot
// named (`real speed = dot3f(...)` in the projection block) 2 (only the side cross's forward.j * up.i is left; a one-use
// call result, kept only on a match); on it: the dot as (velocity, forward) 2, through basis_dot_xzy 8, the rate on
// vehicle->up.k 4, a plain side cross 11, the vectors declared angular/linear/axis or axis/linear/angular 2/2, `side`
// with the vectors 2, the side scale as `-k` 2, byte_flags_set for the clear 2, `result = true` before the increment
// 2, `speed` declared with the vectors 2, De Morgan tests 5; diagnostics (reverted at once) with 1-3 dead inline-helper
// locals after the velocity call 6/6/6, after the strength update 4/6/4, in the side block 4/4/4, after the side block
// or before the set call 2 each (the dead-local lead of the S form does not carry over). The named dot alone 13, with a
// plain side cross 4. Also: S with the side scale read from the axis copy (`0.0f - axis.k`) 47; the strength select as
// one expression times the clamped rate (`(... ? 0.3 : -0.3) * rate`) 137, on S 137; S with the side scale named ahead
// of the side cross 78; the strength select as an if/else 141.
// M3 lane 8 r240 (fast screen with caller 0xefde0, which stays at 561; S = cross3f_staged at the first cross, re-measured 4):
// S with a `real const *` to the definition's two rate bounds declared just before the clamp 2 (left: the side cross's
// forward.j * up.i), declared at the top beside the definition 4 (+0x131); S with the tick length bound as `real const &`
// for the rate 2 (the same product left); S with both 6; S with the axis copied from the forward first and the cross
// overwriting it under the mode test 173.
// M3 lane 14 r160 (fast screen; S = cross3f_staged at the first cross, D = the projection's dot named, B = a `real const *`
// to the two rate bounds, T = the tick length bound by `real const &`), at 4: S+D re-measured 2; S+D+B 6; S+D+T 6;
// S+D+B+T 8; D+B 6; D+T 6. Reading of the operand ranking: in the side cross the twelve loads take weights of one step
// each, forward.i 6, forward.j 0, forward.k 5, up.i 2, up.j 0, up.k 1 (the higher loaded first); retail needs up.k above
// forward.i and forward.j above up.i, which no uniform shift of these weights gives.
// M3 lane 8 r244 (fast screen), at 4. Reading: the product operand order follows ids that only inline expansions
// advance; function locals anywhere shift the first cross as well (1-8 dead function locals before the rate 13/15/6/4/
// 6/10/4/4), but inlined-helper locals between the two crosses shift only what follows, and exactly four there (before
// the rate, after the strength update or inside the side block ahead of the side cross) MATCH on the plain first
// cross (diagnostic, reverted; six there 6, four after the side block 4, four ahead of the first cross 4). Forms: the
// clamp through the existing real_pin (0x2a0c90's file, copied in for the screen) 92 on either first cross (the upper
// bound is loaded once into a register); the tick length through a by-value getter, forceinline or plain inline, 17 (on
// the staged first cross 4; with 0-7 dead helper locals never 0, so it is not a plain shift); through a `real const &`
// getter 4 (same code, and with four dead helper locals it still MATCHES, so it adds nothing); that with the ticks per
// second through a `short const &` getter 4; that on the staged first cross with a plain side cross 4; `real dt` before
// the rate 15; the side test in a named bool 15; the axis copy through memcpy 4 on either first cross (same code).
// M3 lane 3 r319 (h2m fast; S = cross3f_staged at the first cross, D = the projection's dot named), at 4: the side term
// as vector3f_scale of the side vector then vector3f_add 32, with S 32; S + D with `strength = rate * strength` 2 (the S + D
// code); the angular velocity copied from the axis and scaled in place 182 (820 B), with S 182. Operand-rank reading: the
// side cross's loads rank forward (i, j, k) 6, 0, 5 and up 2, 0, 1 on this body, 1, 0, 6 and 2, 0, 2 on S + D (the higher
// is loaded first, a tie keeps the helper's spelling order); both j loads rank 0 in both forms, so forward.j * up.i needs
// up.i tied at 0; D, after the side cross, still moves the side cross's ranks. All restored.
// M3 lane 5 r256 (h2m fast; S = cross3f_staged at the first cross, B = a `real_bounds const *` to the rate bounds read
// after the rate; S+B re-measured 2). Ranks on S+B, side cross: forward i/j/k levels 2/0/2, up 6/0/1; the pair left
// needs up.i at or below forward.j. On S+B: B as a `real_bounds const &` 2; no up pointer 8; the up pointer only for the
// rate 10, only for the first cross 4; the reference with no up pointer 8. Diagnostics on S+B (reverted at once): 1-3
// redundant float parens around the rate's division 6/4/8 or around the whole rate 6/4/8; 1-7 dead long locals at the
// top 6/12/8/8/17/13/4; 1-4 in the side block 6/8/6/6; no cell gives 0.
// M3 lane 6 r256 (h2m fast with caller 0xefde0, control 4; S = cross3f_staged at the first cross, re-measured 4).
// Rank reading of the side cross (last reassociation pass): the six loads rank forward i/j/k 6, 0, 5 and up 2, 0, 1;
// retail's six orders need up.k above forward.i and forward.j, forward.j and forward.k at or above up.i, and forward.i
// and forward.k at or above up.j, which no single shift of all six gives (up.j has to move by itself as well). Forms:
// the flip mode read once into a byte local at the arm's top for its six later reads 122, on S 118; the same as a long
// 163, on S 162 (the caller grows to 2280 B); one forward pointer at the arm's top for the first cross, the axis copy,
// the side cross, its down term and the projection 164, on S 164. All restored.
// M3 lane 14 r168 (h2m fast; S = cross3f_staged at the first cross), at 4. Diagnostic re-measured (reverted at once):
// 1-7 dead helper locals just before the rate on the plain first cross 13 / 13 / 6 / MATCH / 4 / 6 / 4. Forms: S 4
// (re-measured); the two rate bounds read into named locals before the clamp 93, on S 92 (the bounds then load into
// registers); the else arm's axis copy written member by member on S 199 (720 B); the clamp's lower test spelled
// `rate < lower` 4 (same code). All restored. The lead stays an existing inline with one local (on S) or four (on the
// plain cross) used between the first cross and the side cross; none exists in the tree.
// M3 lane 14 r169 (h2m fast; control 4): the file's own vehicle_cross (declared ahead) at the first cross 4 (same code), at
// the side cross 6, at both 6; the up pointer declared first among the arm's locals 4; `side` declared at the arm's top
// beside the axis 4 (both the same code). All restored.
// M3 lane 15 r161 (h2m fast with caller 0xefde0 at 561; control 4; S = cross3f_staged at the first cross): the rate
// bounds copied by value into a `real_bounds` local before the clamp (the file's 0x204 bounds idiom) 111 (761 B), on S
// 111; the success arm first (positive test, the clears in an else) with a `real_bounds const *` to the bounds 4, with
// the projection's dot named 4; that arm order with S, the bounds pointer and the named dot 2 (left: the side cross's
// forward.j * up.i; arm swap, one-use dot and pointer, so match-only); on that 2: no up pointer 6, a plain side cross
// 11, the up pointer at the side cross 94 (735 B), `side` declared with the arm's vectors 2, the up pointer declared
// first in the arm 2. All restored.
// M3 lane 12 r204 (fast screen with caller 0xefde0 at 561; control 4; S = cross3f_staged at the first cross). Rank
// reading (last reassociation pass): each of the side cross's six loads is a read at offset 0 through its own
// address temporary, ranked by that temporary's number mod 8 (forward i/j/k 6, 0, 5, up 2, 0, 1); retail needs up.k
// above forward.i and forward.j, forward.i and forward.k at or above up.j, forward.j and forward.k at or above up.i.
// Forms: the strength scaled at the angular-velocity call (`strength * rate`) 93 (759 B), `strength *= rate` moved
// after the side block 72 (757 B), S with each of those 92 (760 B) / 70 (757 B) (the strength then lives across the
// side block); S with the first cross on `&vehicle->up` and the up pointer only for the rate 8. All restored.
// M3 lane 8 r254 (h2m fast with caller 0xefde0 at 561; control 4; S = cross3f_staged at the first cross, re-measured 4).
// Aimed at the one extra inline-level symbol ahead of the side cross that the dead-local diagnostics call for: a
// switch's controlling value is such a symbol. Forms: the axis test as a switch on the flip mode (cases 3 and 4 with
// the cross, default the copy) 40 on the plain first cross, 40 on S (with S the side cross's i-by-k and j-by-i products
// become retail's and its k row's forward.i * up.j flips; the switch is compiled as a 3..4 range test, so the blocks
// move), the cases written 4, 3 40 / 40 (same code); the side test as a switch (cases 1 and 2) 18 on either first cross
// (754 B); the strength select as `-0.3` then a switch setting 0.3 for 2 and 4, on S, 143. All restored.
// M3 lane 1 r187 (h2m fast; control 4; S = cross3f_staged at the first cross): the rate as `-2.0f * up->k /
// rate` 4; the up pointer `const` 4, on S 4; the definition pointer `byte const *` 4; `rate` declared bare with the
// arm's vectors 4 (all the same code as their bases). Body unchanged.
// coldspear (12-02) walk against retail, fast build on r1131: MATCH (was 4). No behaviour difference was found in a
// walk of the whole body against retail (tick bound 0xef8c7-0xef8ec, 0.9 test 0xef8f6, the +-0.3 strength 0xef919/
// 0xef921, the two crosses 0xef97a/0xefa28, rate divide and clamp 0xef9d6-0xefa04, the dot at 0xefad4). The fix is
// the lead of M3 lane 11 r144 / lane 3 r319: the operand ranks of the side cross's products follow the count of
// inline-expansion symbols ahead of it. The two forms together: the first cross through cross3f_staged (three locals
// of its own) plus the flip mode read through the byte accessor vehicle_flip_mode at the axis test's first compare
// (`== 4`, 0xef941) only; the other mode reads stay plain field reads. That gives all 15 products as retail, 751 B.
// The same accessor at all seven reads or at the six tests 3 flips (earlier lanes), so exactly one read is kept. The
// accessor is a match-only form (a one-use accessor on one of seven reads); the staged first cross is a one-line
// change from cross3f. Checked with all 46 matched functions of this file: 47 of 47 MATCH on the fast build.
// @retail 0xef870
bool function_ef870(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (!(TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit6) && vehicle->unknown34d &&
		(long)vehicle->unknown34e < vehicle_round((real)g_510c54->field_2_3 * 2.0f) &&
		0.9f >= vehicle->up.k))
	{
		vehicle->unknown34e = 0;
		vehicle->unknown34d = 0;
		word_flags_set((word *)&vehicle->flags348, 6, false);
	}
	else
	{
		real strength = vehicle->unknown34d == 2 || vehicle->unknown34d == 4 ? 0.3 : -0.3;
		vector3f linear_velocity;
		vector3f angular_velocity;
		vector3f axis;
		vector3f const *up = &vehicle->up;

		function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
		if (vehicle_flip_mode(vehicle) == 4 || vehicle->unknown34d == 3)
		{
			cross3f_staged(&vehicle->forward, up, &axis);
		}
		else
		{
			axis = vehicle->forward;
		}

		real rate = up->k / g_510c54->rate * -2.0f;

		if (*(real *)(definition + 0x23c) > rate)
			rate = *(real *)(definition + 0x23c);
		else if (rate > *(real *)(definition + 0x240))
			rate = *(real *)(definition + 0x240);
		strength *= rate;
		if (vehicle->unknown34d == 2 || vehicle->unknown34d == 1)
		{
			vector3f side;

			cross3f_staged(&vehicle->forward, &vehicle->up, &side);
			vector3f_add_scaled(&axis, &side, 0.0f - vehicle->forward.k, &axis);
		}
		vector3f_scale(&axis, strength, &angular_velocity);
		if (*(short *)(definition + 0x1f0) == 0)
		{
			vector3f_scale(&vehicle->forward, dot3f(&vehicle->forward, &linear_velocity), &linear_velocity);
		}
		function_b77d0(vehicle_index, &linear_velocity, &angular_velocity);
		vehicle->unknown34e++;
		result = true;
	}
	return result;
}


/* whether a vehicle's controls are doing anything its definition reacts
   to */
// @retail 0xefb60
bool function_efb60(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	return TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit0) && (vehicle->speed != 0.0f || vehicle->gear != NONE) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit1) && vehicle->steering_angle != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit2) && vehicle->unknown25c != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit3) && vehicle->unknown260 != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->bit5) && vehicle->turn != 0.0f;
}

/* a control value decayed toward zero, or zeroed when it's small */
PRIVATE inline void vehicle_decay(real *value, real scale)
{
	real magnitude = *value >= 0.0f ? *value : 0.0f - *value;

	if (0.05f > magnitude)
		*value = 0.0f;
	else
		*value = *value * scale;
}

/* lets a vehicle's controls go: each decays toward zero */
// @retail 0xefc30
void function_efc30(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real scale = g_510c54->rate * 10.0f;

	/* the gear through its own lookup: retail stores it ahead of the flag */
	VEHICLE_GET(vehicle_index)->gear = NONE;
	((s_vehicle_word_flag_bits *)&vehicle->flags348)->bit5 = false;
	vehicle_decay(&vehicle->unknown378, scale);
	vehicle_decay(&vehicle->speed, scale);
	vehicle_decay(&vehicle->steering_angle, scale);
	vehicle_decay(&vehicle->turn, scale);
	vehicle_decay(&vehicle->unknown370, scale);
	vehicle_decay(&vehicle->unknown374, scale);
}

/* the physics state a vehicle's update fills and its vehicle type's
   physics function updates (0x1890 bytes on the stack) */
struct s_vehicle_physics_point
{
	byte unknown00[0x80];
	bool unknown80;
	byte unknown81[0x9c - 0x81];
	real unknown9c;
	real unknowna0;
	real value;
};

/* a wheel or other contact of the physics state (0xd8 bytes) */
struct s_vehicle_contact
{
	transform4x3f matrix;
	byte unknown34[0x70 - 0x34];
	byte contact_type;
	byte unknown71[3];
	vector3f contact_velocity;
	bool unknown80;
	byte unknown81[2];
	bool unknown83;
	real compression;
	byte unknown88[4];
	real torque;
	byte unknown90[0xa0 - 0x90];
	vector3f contact_normal;
	long contact_handle;
	short unknownb0;
	byte unknownb2[0xd8 - 0xb2];
};

/* a contact of the physics definition (0x4c bytes) */
struct s_vehicle_contact_definition
{
	byte unknown00[4];
	dword flags;
	byte unknown08[4];
	real distance;
	byte unknown10[0x48 - 0x10];
	long unknown48;
};

/* the vehicle's Havok physics definition as its state points to it */
struct s_vehicle_physics_definition
{
	dword flags;
	byte unknown04[0x3c - 0x4];
	long point_count;
	byte unknown40[4];
	long contact_count;
	s_vehicle_contact_definition *contacts;
};

/* the structure's limits for flying vehicles */
struct s_vehicle_structure_bsp
{
	byte unknown000[0x1c];
	real height_lower;
	real height_upper;
	byte unknown024[0x1c0 - 0x24];
	real radius;
	point3f center;
};

/* the vehicle's tag definition (the fields 0xefde0 reads) */
struct s_vehicle_tag_record
{
	byte unknown000[0x1ec];
	dword flags;
	short type;
	byte unknown1f2[0x214 - 0x1f2];
	real unknown214;
	byte unknown218[0x25c - 0x218];
	real boost_rate;
	byte unknown260[0x2ac - 0x260];
	s_vehicle_physics_definition physics;
};

/* the physics state's matrix, inertia and mass, in groups for 0xf3010 (see s_vehicle_status) */
struct s_vehicle_state_inertia
{
	matrix3x3 tensor;
	byte unknown24[0xc];
	real mass;
};

struct s_vehicle_state_body
{
	transform4x3f matrix;
	s_vehicle_state_inertia inertia;
};

struct s_vehicle_physics_state
{
	byte unknown000[4];
	s_vehicle_physics_definition *definition;
	union
	{
		struct
		{
			transform4x3f matrix;
			real unknown3c;
			byte unknown040[0x4c - 0x40];
			real unknown4c;
			byte unknown050[0x5c - 0x50];
			real unknown5c;
			byte unknown060[0x6c - 0x60];
			real unknown6c;
		};
		s_vehicle_state_body body;
	};
	real unknown70;
	byte unknown074[0x8c - 0x74];
	real unknown8c;
	s_vehicle_physics_point points[16];
	s_vehicle_contact contacts[16];
};

struct s_vehicle_contact_result
{
	bool valid;
	byte unknown01[3];
	real distance;
	short material;
	byte unknown0a[0x18 - 0xa];
	vector3f normal;
	byte unknown24[8];
	byte type;
	byte unknown2d[3];
	vector3f velocity;
};

extern short g_54e898;

PRIVATE __forceinline void reset_vehicle_contact(s_vehicle_contact *contact)
{
	contact->contact_normal = *g_4687b0;
	contact->unknownb0 = g_54e898;
	real *compression = &contact->compression;
	*compression = 0.0f;
}

// score 3: the only difference is where the inlined reset's `xorps xmm0` sits.
// Retail has it after `imul eax, eax, 0x4c` and before `imul ecx, ecx, 0xd8`;
// ours schedules it before `mov ecx, eax`. Same 222 bytes, same instructions.
// Probed: swapping the contact/definition declarations 11; zeroing between the
// reset copies 5, zeroing first 19; `(real)0`, a local zero, and a file-scope
// zero constant all tie at 3.
// Flag sweep (17 sets): the current `/O2 /Ob1 /arch:SSE /Gr` is best at 3;
// `/Ox`, `/Ot`, `/Ob2`, `/Oy`, `/Oi`, `/Oi-`, `/GX`, `/GX-`, `/arch:SSE2`
// tie at 3; `/Oy-` 80, `/Ob0` 103, `/O1` and `/Os` 108, `/Od` 247; `/Gd`
// and `/Gz` fail. Not a source-order or flag difference.
// Matched in a full build with stand-in SDK headers (was 3): reset_vehicle_contact stores the zero compression
// through a pointer local, which moves the inlined reset's `xorps xmm0` to where retail has it.
// @retail 0x207ab0
void function_207ab0(long index, s_vehicle_physics_state *state, s_vehicle_contact_result const *result)
{
	s_vehicle_contact *contact = &state->contacts[index];
	s_vehicle_contact_definition *definition = &state->definition->contacts[index];
	reset_vehicle_contact(contact);
	if (result->valid)
	{
		contact->unknownb0 = result->material;
		contact->contact_normal = result->normal;
		contact->compression = PIN(definition->distance - result->distance, 0.001f, definition->distance);
		contact->contact_handle = NONE;
		contact->contact_type = result->type;
		contact->contact_velocity = result->velocity;
	}
}

long function_146650(void);


struct s_type_1e6529
{
	long definition_index;
	byte unknown04[0x7c - 0x4];
	short material_index;
	byte unknown7e[0x88 - 0x7e];
};

bool function_f1320(long vehicle_index);
void __stdcall function_1d24a0(s_havok_component *component, float position);
void function_1d2460(s_havok_component *component);
bool function_205510(s_havok_component *component, void const *definition_physics, void *buffer);
transform4x3f *function_ba160(long object_index, transform4x3f *matrix);
void function_1cfb90(s_havok_component *component, transform4x3f const *matrix, void const *buffer);
bool __stdcall function_f6670(long vehicle_index, bool update);
void function_ba3d0(long object_index);
s_vehicle_physics_state *function_f06c0(s_vehicle_physics_state *state);
bool __stdcall function_205be0(s_vehicle_physics_state *state, long vehicle_index);
void __stdcall function_f1cd0(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall function_f1f80(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall function_f2360(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall function_f3010(long vehicle_index, s_vehicle_physics_state *state, real steering);
void __stdcall function_f4800(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall function_2056e0(long vehicle_index, s_vehicle_physics_state *state, real braking,
	vector3f const *force, vector3f const *torque);
void function_f6010(long vehicle_index);
void __stdcall function_f6bd0(long vehicle_index, s_vehicle_physics_state *state);
bool function_cc380(long object_index);
void function_d6660(s_type_1e6529 *data, long definition_index);
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
void __stdcall function_ba7f0(long object_index, long a, long b, long mask);
bool function_113e40(long unit_index);
void function_bba20(long object_index);
bool __stdcall function_e6830(long unit_index);
bool __stdcall function_111650(long unit_index, long *names);
long function_10f5f0(long object_index);

/* the vehicle object type's update: its Havok bodies, controls, its
   vehicle type's physics, its kill volume, boost and lights, and the unit
   update */
// @retail 0xefde0
bool __stdcall function_efde0(long vehicle_index)
{
	s_vehicle_physics_state state;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_record const *definition = (s_vehicle_tag_record const *)VEHICLE_DEFINITION_GET(vehicle);
	bool stopped = function_f1320(vehicle_index);
	bool changed = false;
	word flags_c0 = vehicle->flags_c0;
	vector3f linear_velocity;

	if (field_bit_test(flags_c0, 12) && vehicle->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(vehicle->havok_component_index);
		real powered = (vehicle->control_flags & 0x2000) ? 1.0f : 0.0f;
		real open = field_bit_test(flags_c0, 10) ? 1.0f : 0.0f;
		real position = MAX(powered, open);

		function_1d24a0(component, position);
		function_1d2460(component);
		if (position > 0.0f)
			changed = true;
	}
	if (!field_bit_test(vehicle->flags_c0, 8))
	{
		vehicle->unknown0bc = function_146650();
		changed = true;
	}
	if (stopped)
		function_efc30(vehicle_index);

	s_vehicle_physics_definition const *physics = &definition->physics;
	if (definition->type != 6 && !stopped && field_bit_test(vehicle->flags_c0, 6))
	{
		if (vehicle->parent_object_index != NONE)
		{
			function_b9b90(vehicle_index, true);
		}
		else if (!(physics->flags & 1))
		{
			real steering = 0.0f;

			function_ef4f0(vehicle_index, &steering);
			changed |= function_ef870(vehicle_index);
			if (field_bit_test(vehicle->flags_c0, 8) && !function_efb60(vehicle_index))
			{
				if ((vehicle->flags349 & 1) && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					real buffer[6];

					if (function_205510(component, physics, buffer))
					{
						transform4x3f matrix;

						function_ba160(vehicle_index, &matrix);
						function_1cfb90(component, &matrix, buffer);
						function_f6670(vehicle_index, false);
						function_ba3d0(vehicle_index);
					}
				}
			}
			else
			{
				function_f06c0(&state);
				changed = true;
				function_ba1d0(vehicle_index, &linear_velocity, NULL);
				if (function_205be0(&state, vehicle_index))
				{
					if (!field_bit_test(*(word *)&vehicle->flags348, 2))
					{
						switch (definition->type)
						{
						case 0:
							function_f1cd0(vehicle_index, &state);
							break;
						case 1:
							function_f1f80(vehicle_index, &state);
							break;
						case 3:
							function_f2360(vehicle_index, &state);
							break;
						case 4:
							function_f3010(vehicle_index, &state, steering);
							break;
						case 5:
							function_f4800(vehicle_index, &state);
							break;
						case 6:
							function_2056e0(vehicle_index, &state, 0.0f, NULL, NULL);
							break;
						}
					}
					function_f6010(vehicle_index);
					function_f6670(vehicle_index, true);
					function_f6bd0(vehicle_index, &state);

					long count = physics->point_count;
					real total = 0.0f;
					__assume(count <= 16);
					for (long i = 0; i < count; i++)
					{
						total += state.points[i].value;
					}
					vehicle->unknown3fc = count ? total / (real)count : 0.0f;

					if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags_c0)->bit6) && ((1 << definition->type) & 0x28) &&
						vehicle->unknown25c > 0.0f && !function_cc380(vehicle_index) && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags_10a)->bit2))
					{
						s_vehicle_structure_bsp const *bsp = (s_vehicle_structure_bsp const *)g_4e0348;
						real lower = bsp->height_lower;
						real upper = bsp->height_upper;
						real radius = bsp->radius;
						real rate = g_510c54->rate * 6.0f;
						real damping = (real)pow(0.30000001192092896, (double)g_510c54->rate);
						point3f const *position = &vehicle->position;

						function_ba1d0(vehicle_index, &linear_velocity, NULL);
						if (lower != 0.0f && lower > position->z)
							linear_velocity.k = (lower - position->z) * rate + linear_velocity.k * damping;
						if (upper != 0.0f && position->z > upper)
							linear_velocity.k = (upper - position->z) * rate + linear_velocity.k * damping;
						if (radius != 0.0f)
						{
							vector3f offset;
							real distance_squared;

							vector3d_from_points3d(position, &bsp->center, &offset);

							distance_squared = length_sq3f(&offset);

							if (distance_squared > radius * radius)
							{
								real distance = (real)sqrt(distance_squared);

								vector3f_scale(&offset, (distance - radius) / distance * rate, &offset);
								linear_velocity.k *= damping;
								vector3f_add(&linear_velocity, &offset, &linear_velocity);
							}
						}
						function_b77d0(vehicle_index, &linear_velocity, NULL);
					}
				}
			}

			if (g_4e6948->mode != 4 && TEST_FIELD_BIT(((s_vehicle_flag_bits const *)&definition->flags)->bit6))
			{
				byte *globals = *(byte **)((byte *)g_4e034c + 0x144);

				function_ba1d0(vehicle_index, &linear_velocity, NULL);
				if (0.0f - *(real *)(globals + 0x5c) > linear_velocity.k)
				{
					long child_index = vehicle->first_child_index;

					while (child_index != NONE)
					{
						s_vehicle *child = VEHICLE_GET(child_index);

						if (((1 << child->object_type) & 1) && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(child->flags_10a)->bit7))
						{
							s_type_1e6529 damage;

							damage.material_index = NONE;
							function_d6660(&damage, *(long *)(globals + 0x28));
							function_d7b80(&damage, child_index, NONE, NONE, NONE, NULL);
						}
						child_index = child->next_object_index;
					}
				}
			}

			SET_FLAG(vehicle->flags_134, 23, vehicle->control_flags & 1);
			if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->flags_134)->bit23))
			{
				if (1.0f > vehicle->boost)
				{
					vehicle->boost += definition->boost_rate * g_510c54->rate;
					vehicle->boost = MIN(vehicle->boost, 1.0f);
					changed = true;
				}
			}
			else if (vehicle->boost > 0.0f)
			{
				vehicle->boost -= definition->boost_rate * g_510c54->rate;
				vehicle->boost = MAX(vehicle->boost, 0.0f);
				changed = true;
			}

			bool fast = fabs(vehicle->speed) >= definition->unknown214;
			bool alternate = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit5);
			bool lights_change = alternate ? fast != TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit1) :
				fast != TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit0);

			if (lights_change)
			{
				dword mask = fast ? 0xffffffff : 0;

				if (alternate)
				{
					long i = 0;

					while (i < definition->physics.contact_count)
					{
						s_vehicle_contact_definition *light = &definition->physics.contacts[i];

						if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(light->flags)->bit4) && light->unknown48 != NONE)
							mask &= ~(1 << light->unknown48);
						i++;
					}
				}
				function_ba7f0(vehicle_index, NONE, 0, mask);
				if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit5))
				{
					word_flags_set((word *)&vehicle->flags348, 1, fast);
					word_flags_set((word *)&vehicle->flags348, 0, false);
				}
				else
				{
					word_flags_set((word *)&vehicle->flags348, 1, false);
					word_flags_set((word *)&vehicle->flags348, 0, fast);
				}
			}
		}
	}

	bool unattached = false;

	if (vehicle->parent_object_index == NONE &&
		(vehicle->havok_component_index == NONE || !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags_c0)->bit8)))
	{
		unattached = true;
	}
	if ((function_113e40(vehicle_index) && function_10f5f0(vehicle_index) != 0x400000c) || unattached)
	{
		changed = true;
		function_bba20(vehicle_index);
	}

	long names[3];

	memset(names, 0, sizeof(names));
	names[0] = 0x7000101;
	names[1] = 0x7000101;

	bool result = function_e6830(vehicle_index);

	result |= function_111650(vehicle_index, names);
	vehicle->unknown3bc = NONE;
	vehicle->unknown3c4 = NONE;
	vehicle->unknown3c8 = NONE;
	vehicle->unknown3cc = NONE;
	function_b9ef0(vehicle_index, &vehicle->unknown3d0);
	result |= changed;
	return result;
}

/* clears the sixteen entries of the physics state's block at +0xbc0;
   returns the state (retail leaves it in eax) */
// @retail 0xf06c0
s_vehicle_physics_state *function_f06c0(s_vehicle_physics_state *state)
{
	s_vehicle_contact *contact = state->contacts;
	short i;

	for (i = 16; i; i--)
	{
		contact->unknownb0 = NONE;
		contact++;
	}
	return state;
}

/* what the vehicle's animation values sample into */
struct s_vehicle_animation_sample
{
	long node_count;
	real_quaternion_transform *transforms;
	dword const *node_mask;
};

typedef void (__stdcall *vehicle_animation_value_callback)(long vehicle_index, s_graph_tag *graph,
	c_animation_channel *channel, real ratio, real pitch, real weight, void *user);

/* samples one of the vehicle's value-driven animations: an aiming screen
   by its yaw, or else at the value's frame ratio */
// @retail 0xf06e0
void __stdcall function_f06e0(long vehicle_index, s_graph_tag *graph, c_animation_channel *channel, real ratio,
	real pitch, real weight, void *user)
{
	s_vehicle_animation_sample *sample = (s_vehicle_animation_sample *)user;
	s_animation *animation = NULL;

	if (channel->animation_id.index != NONE)
	{
		animation = function_1daea0(graph_tag_get(channel->graph_tag_index), channel->animation_id);
	}
	if (animation->blend_screen != NONE)
	{
		channel->sample_aiming(ratio, pitch, weight, sample->node_mask, sample->node_count, sample->transforms);
	}
	else
	{
		channel->sample_ratio(ratio, weight, sample->node_count, sample->transforms, sample->node_mask);
	}
}

bool function_1dceb0(s_graph_iterator3c *iterator, s_graph_tag *graph);


/* a speed as a fraction of the definition's maximum forward or reverse
   speed, 0.5 at rest */
PRIVATE __forceinline real vehicle_speed_fraction(real speed, byte const *definition)
{
	real reverse_limit = *(real *)(definition + 0x1f8);
	real forward_limit = *(real *)(definition + 0x1f4);
	real result = 0.5f;

	if (speed > 0.0f)
	{
		if (forward_limit > 0.0f)
		{
			result = speed / forward_limit * 0.5f;
			result += 0.5f;
		}
	}
	else if (reverse_limit > 0.0f)
	{
		result = speed / reverse_limit * 0.5f;
		result += 0.5f;
	}
	return PIN(result, 0.0f, 1.0f);
}

/* hands each of the vehicle's value-driven animations (its steering,
   sideways drift, speed, forward speed and two engine overlays, the
   graph's function animations and the three aiming overlays) to the
   callback with its value */
// MATCH (M3 lane 5 r308). Each of these forms is needed; without any one of them the function is 2 to 6 away:
// - the function channel's value is read as a `char` and compared with NONE (converted as a byte): with a `byte`
//   compared with 0xff the compare and the conversion share one promotion, which leaves an unreferenced register
//   candidate and changes the order of the three reloads after the overlay-kind loop (retail: state, graph,
//   vehicle index);
// - the forward vector through a pointer declared at the top of the animation block, with the speed built by `+=`,
//   gives the forward-speed sum (k + j) + i with the i product loading the velocity first; with the pointer
//   declared in the arm, or with the model tag in a local of its own, the i product or overlay 1's cross flips;
// - the overlay tests through the animation id's valid() and the graph tests of channel_play and channel_start
//   through the state's has_graph() give the two vehicle lookups retail's data-first operand order (the rank of
//   the shared scaled index follows the number of inline expansions in the body).
// The earlier notes (in git history) list every other form's score.
// @retail 0xf0760
void __stdcall function_f0760(long vehicle_index, vehicle_animation_value_callback callback, void *user)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_graph_tag *graph = (s_graph_tag *)g_4e3b44[*(long *)(g_4e3b44[
		((s_object_definition const *)definition)->model.tag_index & 0xffff].bytes + 4) & 0xffff].bytes;
	vector3f linear_velocity;

	function_ba1d0(vehicle_index, &linear_velocity, NULL);
	if (graph && VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
	{
		vector3f const *forward = &vehicle->forward;
		s_animation_state *state = vehicle_animation_state_get(vehicle);
		c_animation_channel channel;
		long i;

		if (state->graph_tag_index != vehicle->unknown400 && state->unknown74 != NONE && state->unknown78 != NONE)
		{
			vehicle->unknown400 = state->graph_tag_index;
			VEHICLE_OVERLAY(vehicle, 0) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x8000078);
			VEHICLE_OVERLAY(vehicle, 1) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x4000079);
			VEHICLE_OVERLAY(vehicle, 2) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x800007a);
			VEHICLE_OVERLAY(vehicle, 3) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x800007b);
			VEHICLE_OVERLAY(vehicle, 4) = state->overlay_find_for_class(0x7000101, 0x7000101, 0xc00007d);
			VEHICLE_OVERLAY(vehicle, 5) = state->overlay_find_for_class(0x7000101, 0x7000101, 0x110005c9);
			for (i = 0; i < 3; i++)
			{
				VEHICLE_OVERLAY41C(vehicle, i) = state->overlay_kind_get(i);
			}
		}
		if (VEHICLE_OVERLAY(vehicle, 0).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 0), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle->steering_angle, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 1).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 1), 0))
		{
			vector3f left;

			cross3f(&vehicle->up, &vehicle->forward, &left);
			callback(vehicle_index, graph, &channel,
				((left.k * linear_velocity.k + linear_velocity.j * left.j + left.i * linear_velocity.i) /
					*(real *)(definition + 0x1f4) + 1.0f) * 0.5f,
				0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 2).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 2), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(vehicle->speed, definition), 0.0f, 1.0f,
				user);
		}
		if (VEHICLE_OVERLAY(vehicle, 3).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 3), 0))
		{
			real speed = forward->k * linear_velocity.k;

			speed += forward->j * linear_velocity.j;
			speed += linear_velocity.i * forward->i;

			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(speed, definition), 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 4).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 4), 0))
		{
			callback(vehicle_index, graph, &channel, *(real *)(definition + 0x20c) > 0.0f ?
				vehicle->unknown360 / *(real *)(definition + 0x20c) : 0.0f, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 5).valid() && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 5), 0))
		{
			callback(vehicle_index, graph, &channel, *(real *)(definition + 0x20c) > 0.0f ?
				vehicle->unknown364 / *(real *)(definition + 0x20c) : 0.0f, 0.0f, 1.0f, user);
		}

		{
			s_graph_iterator3c iterator;
			c_animation_channel function_channel;

			while (function_1dceb0(&iterator, graph_tag_get(state->graph_tag_index)))
			{
				if (state->channel_play(&function_channel, iterator.animation_id, 0))
				{
					char value = ((char *)vehicle->unknown398)[iterator.index];

					callback(vehicle_index, graph, &function_channel,
						value == NONE ? 1.0f : (byte)value * (1.0f / 255.0f), 0.0f, 1.0f, user);
				}
			}
		}
		for (i = 0; i < 3; i++)
		{
			if (VEHICLE_OVERLAY41C(vehicle, i).valid())
			{
				real value = vehicle->unknown288[i] * 0.5f;

				value += 0.5f;
				value = PIN(value, 0.0f, 1.0f);

				if (state->channel_play(&channel, VEHICLE_OVERLAY41C(vehicle, i), 0))
				{
					callback(vehicle_index, graph, &channel, value, 0.0f, 1.0f, user);
				}
			}
		}
	}
}

/* the vehicle type's callback (+0x6c) that samples its value-driven
   animations into the node transforms */
// @retail 0xf0f50
void __stdcall function_f0f50(long vehicle_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_vehicle_animation_sample sample;

	sample.node_count = node_count;
	sample.transforms = transforms;
	sample.node_mask = node_mask;
	function_f0760(vehicle_index, function_f06e0, &sample);
}

/* whether the vehicle's definition sets flag 7 */
// @retail 0xf0f90
bool function_f0f90(long vehicle_index)
{
	bool result = (*(dword *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1ec) >> 7) & 1;
	return result;
}

void function_1d1260(s_havok_component *component);
void __stdcall function_1d01c0(s_havok_component *component);
void function_1cf120(long component_index);
void function_1d1540(s_havok_component *component);

/* sets the vehicle's flag 2, rebuilding its Havok component when it changes */
// @retail 0xf0fd0
void function_f0fd0(long vehicle_index, bool set)
{
	if (vehicle_index != NONE)
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		bool was_set = (vehicle->flags348 >> 2) & 1;

		if (set)
		{
			((s_vehicle_word_flag_bits *)&vehicle->flags348)->bit2 = true;
		}
		else
		{
			((s_vehicle_word_flag_bits *)&vehicle->flags348)->bit2 = false;
		}
		if (was_set != set && vehicle->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(vehicle->havok_component_index);
			bool active = TEST_FIELD_BIT(component->flag5);

			if (active)
			{
				function_1d1260(component);
			}
			function_1d01c0(component);
			function_1cf120(vehicle->havok_component_index);
			if (active)
			{
				function_1d1540(component);
			}
		}
	}
}

/* the collision result as 0xf1070 reads it (0x5c bytes) */
struct s_vehicle_ground_collision
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[0x3c - 0x26];
	long unknown3c;
	long unknown40;
	byte unknown44[4];
	long unknown48;
	byte unknown4c[4];
	long unknown50;
	byte unknown54[0x5c - 0x54];
};

struct s_collision_result_1697c0;
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
point3f *function_b9dd0(long object_index, point3f *result);
long function_1fa3a0(long a, long b, long object_index, long c, point3f const *point);
extern vector3f *g_4687bc;

/* the ground under the vehicle, found once a tick (for the vehicle types
   that drive on it) by a ray straight down from its center */
// @retail 0xf1070
void function_f1070(long vehicle_index, long *location, long *unknown3c0, point3f *point, long *unknown3c8,
	long *unknown3cc)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	switch (*(short *)(definition + 0x1f0))
	{
	case 0:
	case 1:
	case 4:
	case 6:
		if (g_510c54->game_time > vehicle->unknown3b8)
		{
			s_vehicle_ground_collision collision;
			point3f origin;
			vector3f vector;

			vehicle->unknown3b8 = g_510c54->game_time;
			collision.unknown24 = NONE;
			function_b9dd0(vehicle_index, &origin);
			origin.x += g_4687b0->i * 0.4f;
			origin.y += g_4687b0->j * 0.4f;
			origin.z += g_4687b0->k * 0.4f;
			vector.i = g_4687bc->i * 2.0f;
			vector.j = g_4687bc->j * 2.0f;
			vector.k = g_4687bc->k * 2.0f;
			if (!function_1697c0(0x84000d, &origin, &vector, NONE, NONE, (s_collision_result_1697c0 *)&collision))
			{
				break;
			}
			vehicle->unknown3d0 = collision.point;
			vehicle->unknown3bc = collision.unknown50;
			vehicle->unknown3c8 = collision.unknown40;
			vehicle->unknown3cc = collision.unknown48;
			if (collision.unknown50 != NONE)
			{
				vehicle->unknown3c0 = function_1fa3a0(collision.unknown3c, collision.unknown50, collision.unknown40, collision.unknown48,
					&collision.point);
			}
			else
			{
				vehicle->unknown3c0 = NONE;
			}
		}
		if (point)
		{
			*point = vehicle->unknown3d0;
		}
		if (location)
		{
			*location = vehicle->unknown3bc;
		}
		if (unknown3c8)
		{
			*unknown3c8 = vehicle->unknown3c8;
		}
		if (unknown3cc)
		{
			*unknown3cc = vehicle->unknown3cc;
		}
		if (unknown3c0)
		{
			*unknown3c0 = vehicle->unknown3c0;
		}
		return;
	}
	if (point)
	{
		function_b9dd0(vehicle_index, point);
	}
	if (location)
	{
		*location = NONE;
	}
	if (unknown3c8)
	{
		*unknown3c8 = NONE;
	}
	if (unknown3c0)
	{
		*unknown3c0 = NONE;
	}
	if (unknown3cc)
	{
		*unknown3cc = NONE;
	}
}

/* whether the vehicle is not a type 6 vehicle */
// @retail 0xf12e0
bool function_f12e0(long vehicle_index)
{
	bool result = false;

	if (*(short *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1f0) != 6)
	{
		result = true;
	}
	return result;
}

/* whether the vehicle, with its flag 2 at +0x10a set, is a type 5 vehicle
   or a type 4 one of kind 1 */
// The type is read from the definition at each test: with it in a local, the
// compiler sends a failed kind test straight past the type 5 test (score 1),
// where retail tests the type again (`cmp cx, 5`).
// @retail 0xf1320
bool function_f1320(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool flagged = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags_10a)->bit2);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (flagged)
	{
		if ((*(short *)(definition + 0x1f0) == 4 && *(short *)(definition + 0x218) == 1) || *(short *)(definition + 0x1f0) == 5)
		{
			result = true;
		}
	}
	return result;
}

/* a gear's torque curve over the engine's angular velocity */
struct s_vehicle_torque_curve
{
	real min_torque;
	real max_torque;
	real peak_torque_scale;
	real past_peak_torque_exponent;
	real torque_at_max_angular_velocity;
	real torque_at_2x_max_angular_velocity;
};

/* a gear of the vehicle definition (its block at +0x268, 0x44 bytes) */
struct s_vehicle_gear
{
	s_vehicle_torque_curve loaded;
	s_vehicle_torque_curve cruising;
	real min_time_to_upshift;
	real engine_upshift_scale;
	real gear_ratio;
	real min_time_to_downshift;
	real engine_downshift_scale;
};

#define VEHICLE_MAX_ANGULAR_VELOCITY(definition) (*(real *)((definition) + 0x264))
#define VEHICLE_GEAR_COUNT(definition) (*(long *)((definition) + 0x268))
#define VEHICLE_GEARS(definition) (*(s_vehicle_gear **)((definition) + 0x26c))

/* the velocity from one point to another over a time, its length capped by
   a limit that blends from the second toward the first as the velocity
   lines up with the first point */
// @retail 0xf1380
void __stdcall function_f1380(vector3f const *b, vector3f const *a, vector3f *velocity, real aligned_limit,
	real limit, real value)
{
	real scale;
	real dot;
	real length_squared;

	velocity->i = a->i - b->i;
	velocity->j = a->j - b->j;
	velocity->k = a->k - b->k;
	scale = 1.0f / value;
	velocity->i *= scale;
	value = velocity->i;
	velocity->j *= scale;
	velocity->k *= scale;
	dot = a->j * velocity->j + a->k * velocity->k + a->i * velocity->i;
	if (dot > 0.0001f)
	{
		aligned_limit = dot * dot / (velocity->k * velocity->k + velocity->j * velocity->j + velocity->i * velocity->i) /
			(a->j * a->j + a->k * a->k + a->i * a->i) * (aligned_limit - limit) + limit;
	}
	else
	{
		aligned_limit = limit;
	}
	length_squared = velocity->k * velocity->k + velocity->j * velocity->j + velocity->i * velocity->i;
	if (length_squared > aligned_limit * aligned_limit)
	{
		real factor = aligned_limit / (real)sqrt(length_squared);

		velocity->i = value * factor;
		velocity->j *= factor;
		velocity->k *= factor;
	}
}

/* the ratio of one of the vehicle's gears, 0 for none */
// @retail 0xf14f0
real function_f14f0(short gear, long vehicle_index)
{
	long index = gear;

	if (index != NONE)
	{
		return VEHICLE_GEARS(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)))[index].gear_ratio;
	}
	return 0.0f;
}

/* a torque curve's torque at an engine angular velocity */
// @retail 0xf15d0
real function_f15d0(long vehicle_index, s_vehicle_torque_curve const *curve, real angular_velocity)
{
	byte *definition = VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index));
	real peak_scale = 0.001f > curve->peak_torque_scale ? 0.001f : curve->peak_torque_scale;
	real peak = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * peak_scale;

	if (peak > angular_velocity)
	{
		if (peak > 0.001f)
		{
			return (curve->max_torque - curve->min_torque) / peak * angular_velocity + curve->min_torque;
		}
		return 0.0f;
	}
	if (angular_velocity >= VEHICLE_MAX_ANGULAR_VELOCITY(definition))
	{
		real slope = (curve->torque_at_2x_max_angular_velocity - curve->torque_at_max_angular_velocity) /
			VEHICLE_MAX_ANGULAR_VELOCITY(definition);

		return curve->torque_at_max_angular_velocity - VEHICLE_MAX_ANGULAR_VELOCITY(definition) * slope +
			slope * angular_velocity;
	}
	else
	{
		real result;
		real range = VEHICLE_MAX_ANGULAR_VELOCITY(definition) - peak;

		if ((range >= 0.0f ? range : 0.0f - range) > 0.0001f)
		{
			real slope = (curve->torque_at_max_angular_velocity - curve->max_torque) / range;
			real intercept = curve->max_torque - slope * peak;

			if ((curve->max_torque >= 0.0f ? curve->max_torque : 0.0f - curve->max_torque) > 0.001f)
			{
				real torque = curve->max_torque;
				real fraction = (slope * angular_velocity + intercept) / torque;

				if (PIN(fraction, 0.0f, 1.0f) == fraction)
				{
					fraction = (real)pow(fraction, curve->past_peak_torque_exponent);
				}
				result = fraction * torque;
			}
			else result = 0.0f;
		}
		else result = 0.0f;
		return result;
	}
	return 0.0f;
}

/* a gear's torque at an engine angular velocity, blended between its
   cruising and loaded curves by the engine's load */
// @retail 0xf1540
real __stdcall function_f1540(long vehicle_index, short gear, real angular_velocity)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_gear *definition_gear = &VEHICLE_GEARS(VEHICLE_DEFINITION_GET(vehicle))[gear];
	real cruising = function_f15d0(vehicle_index, &definition_gear->cruising, angular_velocity) *
		(1.0f - vehicle->unknown380);

	return cruising + function_f15d0(vehicle_index, &definition_gear->loaded, angular_velocity) * vehicle->unknown380;
}

/* the gear the vehicle shifts to: neutral (NONE) when it coasts slowly, the
   reverse gear (0) or first gear when the throttle changes direction, and
   up or down a gear at its engine's shift points */
// @retail 0xf1740
short __stdcall function_f1740(long vehicle_index, real throttle_input)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_game_time_globals *time = g_510c54;
	volatile bool braking;

	if (vehicle->unknown384 && (0.5f > vehicle->unknown384 * time->rate || (vehicle->control_flags & 2)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}
	char current = vehicle->gear;
	short gear = current;

	if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) >= 0.001f)
	{
		real throttle = braking ? 0.0f : throttle_input;
		real angular_velocity = vehicle->unknown378;
		real ratio = PIN(angular_velocity / VEHICLE_MAX_ANGULAR_VELOCITY(definition), 0.0f, 1.0f);

		if (throttle == 0.0f)
		{
			if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 0.25f > angular_velocity ||
				(vehicle->unknown248 == NONE && vehicle->unknown386 * time->rate > 1.0f))
			{
				gear = NONE;
				goto done;
			}
		}
		else if (*(short *)(definition + 0x1f0) == 1)
		{
			if (0.0f > throttle)
			{
				if (!braking)
				{
					gear = 0;
					goto done;
				}
			}
			else if (current < 1)
			{
				if (!braking)
				{
					gear = 1;
					goto done;
				}
			}
			else
			{
				s_vehicle_gear *definition_gear = &VEHICLE_GEARS(definition)[current];

				if (vehicle->unknown387 * time->rate > definition_gear->min_time_to_upshift && throttle >= ratio &&
					ratio > definition_gear->engine_upshift_scale)
				{
					long higher = current + 1;
					if (higher < 1)
					{
						higher = 1;
					}
					else if (higher > VEHICLE_GEAR_COUNT(definition) - 1)
					{
						higher = VEHICLE_GEAR_COUNT(definition) - 1;
					}
					gear = (short)higher;
				}
				if (vehicle->unknown388 * time->rate > definition_gear->min_time_to_downshift &&
					definition_gear->engine_downshift_scale > ratio)
				{
					if (gear <= 0)
					{
						gear = 1;
						goto done;
					}
					long lower = current - 1;

					gear = (short)PIN(lower, 1, VEHICLE_GEAR_COUNT(definition) - 1);
				}
			}
		}
	}
done:
	return gear;
}

bool function_f5d70(long vehicle_index);

/* runs the vehicle's engine for a tick: its load follows the throttle, a
   new gear engages after a delay (at once when it changes direction), the
   shift timers count, and the gear's torque spins the engine up */
// @retail 0xf1950
void __stdcall function_f1950(long vehicle_index, real throttle_input, short new_gear)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) > 0.001f)
	{
		real throttle = !vehicle->unknown385 && !function_f5d70(vehicle_index) ? throttle_input : 0.0f;

		real gear_ratio = function_f14f0(vehicle->gear, vehicle_index);
		real engine;

		if (VEHICLE_MAX_ANGULAR_VELOCITY(definition) * -0.5f > vehicle->unknown378)
		{
			engine = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * -0.5f;
		}
		else if (vehicle->unknown378 > VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.5f)
		{
			engine = VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.5f;
		}
		else
		{
			engine = vehicle->unknown378;
		}
		engine /= VEHICLE_MAX_ANGULAR_VELOCITY(definition);

		bool reversed = new_gear != -2 && (new_gear >= 1) != (vehicle->gear >= 1);

		vehicle->unknown380 += (throttle - engine) * (g_510c54->rate * 45.454544f);
		vehicle->unknown380 = PIN(vehicle->unknown380, 0.0f, 1.0f);
		if (reversed || (vehicle->gear == NONE && new_gear != vehicle->gear))
		{
			vehicle->gear = (char)new_gear;
			vehicle->unknown38c = (char)0xfe;
			vehicle->unknown386 = 0;
			vehicle->unknown387 = 0;
			vehicle->unknown385 = 0;
			vehicle->unknown388 = 0;
		}
		else if (vehicle->unknown38c == (char)0xfe && new_gear == vehicle->gear)
		{
			vehicle->unknown385 = 0;
			vehicle->unknown386 = (byte)MIN(vehicle->unknown386 + 1, 0xff);
			if (vehicle->gear >= 0)
			{
				s_vehicle_gear *definition_gear = &VEHICLE_GEARS(definition)[vehicle->gear];

				if (engine > definition_gear->engine_upshift_scale)
				{
					vehicle->unknown387 = (byte)MIN(vehicle->unknown387 + 1, 0xff);
				}
				else
				{
					vehicle->unknown387 = 0;
				}
				if (definition_gear->engine_downshift_scale > engine)
				{
					vehicle->unknown388 = (byte)MIN(vehicle->unknown388 + 1, 0xff);
				}
				else
				{
					vehicle->unknown388 = 0;
				}
			}
		}
		else
		{
			long delay = real_truncate(g_510c54->field_2_3 * 0.05f);

			if (delay <= 1)
			{
				delay = 1;
			}
			if (!vehicle->unknown385)
			{
				vehicle->unknown38c = (char)new_gear;
				vehicle->unknown385 = 1;
			}
			else if (vehicle->unknown385 == delay)
			{
				vehicle->gear = vehicle->unknown38c;
				vehicle->unknown38c = (char)0xfe;
				vehicle->unknown386 = 0;
				vehicle->unknown387 = 0;
				vehicle->unknown385 = 0;
				vehicle->unknown388 = 0;
			}
			else
			{
				vehicle->unknown385++;
			}
		}
		if (vehicle->gear >= 0)
		{
			real torque = function_f1540(vehicle_index, vehicle->gear, vehicle->unknown378);
			real angular_velocity = vehicle->unknown378 +
				(vehicle->unknown37c * gear_ratio + torque) / *(real *)(definition + 0x260) * g_510c54->rate;

			vehicle->unknown378 = angular_velocity;
			vehicle->unknown378 = PIN(angular_velocity, VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 0.05f,
				VEHICLE_MAX_ANGULAR_VELOCITY(definition) * 1.3f);
		}
		else
		{
			vehicle->unknown378 *= 0.95f;
		}
	}
}

/* takes the engine's load torque from the physics state, and stops the
   upshift timer while no contact touches the ground */
// @retail 0xf1c80
void function_f1c80(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long count;
	long i;

	vehicle->unknown37c = state->unknown70;
	count = state->definition->contact_count;
	for (i = 0; i < count; i++)
	{
		if (state->contacts[i].unknown80)
		{
			return;
		}
	}
	vehicle->unknown387 = 0;
}

real function_f5e00(long vehicle_index);
void function_f5ee0(long vehicle_index);

/* the physics of type 0 vehicles (the differential-steered ones): the
   engine drives each side's contacts, the turn trading torque between
   the sides */
// @retail 0xf1cd0
void __stdcall function_f1cd0(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real magnitude = (real)sqrt(vehicle->throttle * vehicle->throttle + vehicle->steering * vehicle->steering +
		vehicle->unknown1b8 * vehicle->unknown1b8);
	real maximum_turn = 0.001f > *(real *)(definition + 0x22c) ? 0.001f : *(real *)(definition + 0x22c);
	real turn = vehicle->turn / maximum_turn;
	real gear_throttle = MIN(magnitude, 1.0f);
	real engine_throttle = MIN(magnitude, 1.0f);
	real torque;
	real torque_magnitude;
	real left;
	real right;
	long i;

	function_f1950(vehicle_index, engine_throttle, function_f1740(vehicle_index, gear_throttle));
	short gear = vehicle->gear;
	if (gear == NONE)
		torque = 0.0f;
	else
		torque = function_f14f0(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->unknown378;
	torque_magnitude = torque >= 0.0f ? torque : 0.0f - torque;

	left = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * torque - torque_magnitude * turn;
	right = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * torque + torque_magnitude * turn;
	for (i = 0; i < state->definition->contact_count; i++)
	{
		state->contacts[i].torque = (i & 1) ? right : left;
	}
	/* each side's wheel spin advanced, then wrapped into the definition's period */
	vehicle->unknown368 += left * dt;
	vehicle->unknown368 = *(real *)(definition + 0x20c) > 0.001f ?
		(real)fmod(vehicle->unknown368 > 0.0f ? vehicle->unknown368 : vehicle->unknown368 + *(real *)(definition + 0x20c),
			*(real *)(definition + 0x20c)) : 0.0f;
	vehicle->unknown36c += right * dt;
	vehicle->unknown36c = *(real *)(definition + 0x20c) > 0.001f ?
		(real)fmod(vehicle->unknown36c > 0.0f ? vehicle->unknown36c : vehicle->unknown36c + *(real *)(definition + 0x20c),
			*(real *)(definition + 0x20c)) : 0.0f;
	function_2056e0(vehicle_index, state, function_f5e00(vehicle_index), NULL, NULL);
	function_f1c80(vehicle_index, state);
	function_f5ee0(vehicle_index);
}

void function_f5bf0(long vehicle_index);
matrix3x3 *function_141e10(matrix3x3 *out, quaternionf const *q);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* a wheel's spin advanced by its angular velocity, wrapped into the
   definition's period */
PRIVATE inline void vehicle_wheel_spin_wrap(real *spin, real delta, real const *period)
{
	*spin += delta;
	*spin = *period > 0.001f ? (real)fmod(*spin, *period) : 0.0f;
	if (0.0f > *spin)
	{
		*spin += *period;
	}
}

/* the contact turned about its up axis by half the steering angle, in the
   state's frame */
PRIVATE inline void vehicle_contact_steer(s_vehicle_physics_state *state, s_vehicle_contact *contact, real sine,
	real cosine, quaternionf *rotation)
{
	rotation->i = 0.0f;
	rotation->j = 0.0f;
	rotation->k = sine;
	rotation->w = cosine;
	function_141e10(&contact->matrix.rotation, rotation);
	contact->matrix.position.x = 0.0f;
	contact->matrix.position.y = 0.0f;
	contact->matrix.position.z = 0.0f;
	contact->matrix.scale = 1.0f;
	function_142a60(&state->matrix, &contact->matrix, &contact->matrix);
}

/* the physics of type 1 vehicles (the wheel-steered ones): the engine's
   torque to every contact, the steered contacts turned, and the wheels'
   spin */
// @retail 0xf1f80
void __stdcall function_f1f80(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real half_angle = vehicle->steering_angle * 0.5f;
	real cosine = (real)cos(half_angle);
	real sine = (real)sin(half_angle);
	bool braking;
	real torque;
	long i;

	function_f5bf0(vehicle_index);

	if (VEHICLE_GET(vehicle_index)->unknown384 && (0.5f > VEHICLE_GET(vehicle_index)->unknown384 * g_510c54->rate ||
		(VEHICLE_GET(vehicle_index)->control_flags & 2)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}

	real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;

	function_f1950(vehicle_index, throttle, function_f1740(vehicle_index, vehicle->throttle));
	if (braking)
	{
		torque = 0.0f;
	}
	else
	{
		short gear = vehicle->gear;
		real gear_torque;

		if (gear == NONE)
		{
			gear_torque = 0.0f;
		}
		else
		{
			gear_torque = function_f14f0(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->unknown378;
		}
		torque = gear_torque;
	}
	for (i = 0; i < state->definition->contact_count; i++)
	{
		s_vehicle_contact_definition *contact_definition = &state->definition->contacts[i];
		s_vehicle_contact *contact = &state->contacts[i];
		quaternionf rotation;
		bool turn_left = TEST_FIELD_BIT((contact_definition->flags >> 2) & 1);
		bool turn_right = TEST_FIELD_BIT((contact_definition->flags >> 3) & 1);

		state->contacts[i].torque = torque;
		if (braking)
		{
			contact->unknown83 = true;
		}
		if (turn_left)
		{
			vehicle_contact_steer(state, contact, sine, cosine, &rotation);
		}
		else if (turn_right)
		{
			vehicle_contact_steer(state, contact, 0.0f - sine, cosine, &rotation);
		}
		else
		{
			contact->matrix.rotation = state->matrix.rotation;
		}
	}
	function_2056e0(vehicle_index, state, function_f5e00(vehicle_index), NULL, NULL);
	function_f1c80(vehicle_index, state);
	function_f5ee0(vehicle_index);

	real spin = torque * dt;

	vehicle_wheel_spin_wrap(&vehicle->unknown360, spin, (real const *)(definition + 0x20c));
	if (!(TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit5)))
	{
		vehicle_wheel_spin_wrap(&vehicle->unknown364, spin, (real const *)(definition + 0x20c));
	}
}

void function_141590(transform4x3f const *in, transform4x3f *out);
quaternionf *function_141f60(matrix3x3 const *matrix, quaternionf *out);
void function_11d790(quaternionf const *q, real *angle, vector3f *axis);

/* a real's magnitude by comparison (retail's comiss form, not fabs) */
PRIVATE inline real vehicle_magnitude(real value)
{
	return value >= 0.0f ? value : 0.0f - value;
}

/* a damping force against a speed, at most what stops it within a tick */
PRIVATE __forceinline real vehicle_friction(real speed, real friction, real scale, real ticks)
{
	real direction = speed > 0.0f ? 1.0f : -1.0f;
	real magnitude = speed >= 0.0f ? speed : 0.0f - speed;
	real force = scale * (friction >= 0.0f ? friction : 0.0f - friction) * direction;
	real limit = magnitude * ticks;

	return PIN(0.0f - force, 0.0f - limit, limit);
}

/* the turn rate multiplier while control flag 0x1000 is set (writable data in retail) */
real g_47ff30 = 2.5f;

/* a speed and rate block of the vehicle's definition: its limits either way and the rates toward and away from zero */
struct s_vehicle_rates
{
	real maximum;
	real minimum;
	real acceleration;
	real deceleration;
};

/* the vehicle's tag definition (the fields 0xf2360 reads) */
struct s_vehicle_hover_definition
{
	byte unknown000[0x1d0];
	real boost_scale;
	byte unknown1d4[0x1f4 - 0x1d4];
	s_vehicle_rates speed;
	real maximum_steering;
	byte unknown208[0x210 - 0x208];
	real maximum_turn_rate;
	byte unknown214[0x218 - 0x214];
	short specific_type;
	byte unknown21a[0x22c - 0x21a];
	s_vehicle_rates slide;
	byte unknown23c[0x24c - 0x23c];
	real unmanned_pitch;
	byte unknown250[0x270 - 0x250];
	real unknown270;
	byte unknown274[0x27c - 0x274];
	real unknown27c;
	real unknown280;
	byte unknown284[0x2e0 - 0x284];
	real lift;
	byte unknown2e4[0x2e8 - 0x2e4];
	long friction_point_count;
	struct s_vehicle_friction_point *friction_points;
};

/* a friction point of the vehicle's definition: with its first flag set, its strength follows the damage state of a region */
struct s_vehicle_friction_point
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x32 - 0x8];
	short region_index;
	byte unknown34[4];
	real strengths[5];
};

/* one of the object's regions (0xba690's last output) */
struct s_vehicle_region
{
	char permutation;
	char state;
	byte unknown02[6];
};

#define ABSOLUTE(n) ((n) >= 0.0f ? (n) : 0.0f - (n))

PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *v);

/* the physics of type 3 vehicles (the hovering ones): forces toward the
   desired speeds along the facing, its left and its up, friction where a
   control is idle, and a torque that turns the vehicle to face its
   facing, banked into its turns */
// @retail 0xf2360
void __stdcall function_f2360(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	real traction = definition->unknown280;
	real scale = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4) ?
		((definition->boost_scale - 1.0f) * function_d1210(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale;
	vector3f const *forward = &vehicle->local_velocity;
	vector3f linear_velocity;
	vector3f angular_velocity;

	function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->flags_134)->bit23))
		vehicle->unknown1b8 = -1.0f;
	else if (vehicle->control_flags & 2)
		vehicle->unknown1b8 = 1.0f;

	real lift_input = vehicle->unknown1b8;
	real bound = (0.0f > lift_input ? definition->speed.minimum : definition->speed.maximum) * lift_input;
	vehicle_approach(&vehicle->unknown370, (real const *)&definition->slide, bound, dt);

	real speed = vehicle->speed * scale;
	real speed_fraction = PIN(speed, -maximum_speed, maximum_speed) / maximum_speed;
	real slide_fraction = PIN(vehicle->turn, -maximum_speed, maximum_speed) / maximum_speed;
	real lift_fraction = PIN(vehicle->unknown370, -maximum_speed, maximum_speed) / maximum_speed;

	vector3f drag;
	vector3f_assign(&drag, (speed_fraction * speed_fraction), (slide_fraction * slide_fraction), (lift_fraction * lift_fraction));
	vector3f_scale(&drag, vehicle->unknown25c, &drag);
	vector3f up;
	vector3f_assign(&up, -forward->k * forward->i, -forward->k * forward->j, 1.0f - forward->k * forward->k);
	if (normalize3d(&up) == 0.0f)
		vector3f_assign(&up, 1.0f, 0.0f, 0.0f);

	vector3f left;
	cross3f_staged(&up, forward, &left);

	real forward_speed = dot3f(&linear_velocity, forward);
	real lift_speed = dot3f(&linear_velocity, &up);
	real slide_speed = dot3f(&linear_velocity, &left);
	drag.i = (speed - forward_speed) * drag.i * traction * state->unknown6c;
	drag.j = (vehicle->turn - slide_speed) * drag.j * traction * state->unknown6c;
	drag.k = (vehicle->unknown370 - lift_speed) * drag.k * traction * state->unknown6c;
	vector3f force;
	force.i = (forward->i * drag.i + up.i * drag.k) + left.i * drag.j;
	force.j = (forward->j * drag.i + up.j * drag.k) + left.j * drag.j;
	force.k = (forward->k * drag.i + up.k * drag.k) + left.k * drag.j;

	static real brake_scale = g_510c54->field_2_3 * 0.1f;

	if (vehicle->speed == 0.0f)
	{
		real sign = forward_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(forward_speed);
		real friction = -(definition->unknown27c * ABSOLUTE(definition->speed.deceleration) * sign * traction);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		vector3f push;
		vector3f_scale(forward, friction * state->unknown6c, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->turn == 0.0f)
	{
		real sign = slide_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(slide_speed);
		real friction = -(definition->unknown27c * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->unknown6c;
		vector3f push;
		vector3f_scale(&left, friction, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->unknown370 == 0.0f)
	{
		real sign = lift_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(lift_speed);
		real friction = -(definition->unknown27c * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->unknown6c;
		vector3f push;
		vector3f_scale(&up, friction, &push);
		vector3f_add(&force, &push, &force);
	}

	real turn_rate = definition->unknown270 * 15.0f;
	real maximum_turn = 2.0943952f;
	real maximum_bank = 1.5707964f;
	if (definition->specific_type == 4)
	{
		if (vehicle->control_flags & 0x1000)
			maximum_turn *= g_47ff30;
		maximum_bank = 0.78539819f;
	}

	vector2f forward2d = *(vector2f const *)forward;
	vector2f velocity2d = *(vector2f const *)&linear_velocity;
	real slide_ratio = 0.001f > definition->slide.maximum ? 0.0f : (real)(vehicle->turn / fabs(definition->slide.maximum));
	real speed_ratio = 0.001f > maximum_speed ? 0.0f : speed / maximum_speed;
	real bank_factor = MAX(0.0f, ABSOLUTE(speed_ratio) - ABSOLUTE(slide_ratio));
	real turn_bank = (real)(cross_product2d(&forward2d, &velocity2d) / fabs(maximum_speed) * bank_factor * maximum_bank);
	real slide_bank = slide_ratio * maximum_bank * -0.25f;
	real bank;
	if (ABSOLUTE(slide_bank) > maximum_bank * 0.075f)
		bank = 0.0f > slide_bank ? MIN(slide_bank, turn_bank) : MAX(slide_bank, turn_bank);
	else
		bank = ABSOLUTE(turn_bank) > ABSOLUTE(slide_bank) ? turn_bank : slide_bank;
	bank = PIN(bank, -maximum_bank, maximum_bank);
	real cosine = (real)cos(bank);
	vehicle_turn_about(forward, (real)(sin(bank)), cosine, &up);

	{
		transform4x3f current;
		transform4x3f desired;
		transform4x3f relative;
		quaternionf rotation;
		real angle;
		vector3f axis;
		current.scale = 1.0f;
		current.forward = vehicle->forward;
		cross3f(&vehicle->up, &vehicle->forward, &current.left);
		current.up = vehicle->up;
		real_point3d_set(&current.position, 0.0f, 0.0f, 0.0f);
		desired.scale = 1.0f;
		desired.forward = *forward;
		cross3f(&up, forward, &desired.left);
		desired.up = up;
		real_point3d_set(&desired.position, 0.0f, 0.0f, 0.0f);
		function_141590(&current, &current);
		function_142a60(&desired, &current, &relative);
		function_141f60(&relative.rotation, &rotation);
		function_11d790(&rotation, &angle, &axis);

		real rate = angle * maximum_turn * 0.95492965f;
		rate = PIN(rate, -maximum_turn, maximum_turn);
		vector3f torque;
		vector3f_assign(&torque, axis.i * rate - vehicle->angular_velocity.i, axis.j * rate - vehicle->angular_velocity.j,
			axis.k * rate - vehicle->angular_velocity.k);
		real turn_scale = turn_rate * state->unknown6c;
		torque.i *= turn_scale;
		torque.j *= turn_scale;
		torque.k *= turn_scale;
		vector3f_scale(&force, vehicle->unknown25c, &force);
		vector3f_scale(&torque, vehicle->unknown25c, &torque);
		function_2056e0(vehicle_index, state, 0.0f, &force, &torque);
	}
}

/* a pointer to the zero point (0x468774, to 0x440af4) */
point2f *g_468774 = (point2f *)g_440af4;

real normalize2d(point2f *v);
real function_30bf0(vector3f *v);
void function_ba690(long object_index, long *state_count, byte **states, long *a, long *b);
bool __stdcall function_a75d0(vector3f *vector, real maximum);
extern vector3f *g_4687a4;

/* how far an angle from straight ahead turns toward the side: 1 at 0, 0 at
   a right angle, and from there to -1 behind. The double is what the x87
   code has in hand; with a real result 0xf3010 does not match */
PRIVATE inline double vehicle_angle_fraction(real angle)
{
	return (1.5707964f - fabsf(angle)) * 0.63661975f;
}

/* a real's sign as an integer (a macro: as an inline function 0xf3010 comes out 16 bytes shorter) */
#define SIGN(n) ((n) != 0.0f ? (0.0f > (n) ? -1 : 1) : 0)

/* the dot product of two vectors */
PRIVATE inline real vehicle_dot(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + (a->j * b->j + a->k * b->k);
}

/* the vector scaled and rotated by the matrix into out (which may be the vector itself): the text of 0x142640,
   which retail expands in 0xf3010 */
static inline vector3f *matrix_rotate_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

/* the value held between two bounds. 0xf3010 uses this where an argument is an expression, and PIN where all are plain
   values: with PIN at every site, or with this at every site, the order of the symbols is not retail's */
PRIVATE inline real vehicle_pin(real value, real lower, real upper)
{
	return PIN(value, lower, upper);
}

/* the physics of type 4 vehicles (the walking and skating ones): forces
   toward the controls' speed in the facing's frame, a yaw torque toward the
   steering, torques that hold the vehicle upright while it is off the
   ground, and its boost */
// @retail 0xf3010
void __stdcall function_f3010(long vehicle_index, s_vehicle_physics_state *state, real steering)
{
	real dt = component_time_step();
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real mass = vehicle->unknown25c;
	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	vector3f force = *g_4687a4;
	vector3f torque = *g_4687a4;
	vector3f linear_velocity;
	vector3f angular_velocity;

	function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
	if (vehicle->up.k > -0.2f)
	{
		vector3f local_velocity;
		world_vector_to_listener(&state->body.matrix, &linear_velocity, &local_velocity);

		vector2f aim;
		vector2f_assign(&aim, vehicle->local_velocity.i, vehicle->local_velocity.j);
		normalize2d((point2f *)&aim);
		vector2f facing;
		vector2f_assign(&facing, vehicle->forward.i, vehicle->forward.j);
		normalize2d((point2f *)&facing);
		vector3f throttle;
		throttle.i = dot_product2d_stepwise(&aim, &facing) * vehicle->throttle - cross_product2d(&facing, &aim) * vehicle->steering;
		throttle.j = dot_product2d_stepwise(&aim, &facing) * vehicle->steering + cross_product2d(&facing, &aim) * vehicle->throttle;
		throttle.k = 0.0f;

		if (vehicle->vehicle.state.traction.fraction > 0.0f)
		{
			word flags = vehicle->vehicle.status.flags;
			real scale = 1.0f;
			if (field_bit_test(flags, 4))
				scale = (definition->boost_scale - 1.0f) * function_d1210(vehicle_index) + 1.0f;
			real angle = (real)atan2(throttle.j, throttle.i);
			real forward_part = vehicle_angle_fraction(angle);
			real forward_amount = (real)fabs(forward_part);
			real side_part = (1.0f - forward_amount) * (angle > 0.0f ? 1.0f : -1.0f);
			real side_amount = (real)fabs(side_part);
			bool ahead = forward_part > 0.0f;
			bool leftward = side_part > 0.0f;
			real forward_speed = ahead ? definition->speed.maximum : definition->speed.minimum;
			real side_speed = leftward ? definition->slide.maximum : definition->slide.minimum;

			if (definition->specific_type == 1)
			{
				real pitch = (real)atan2(state->body.matrix.forward.k, magnitude2d((vector2f const *)&state->body.matrix.forward));
				real roll = (real)atan2(state->body.matrix.left.k, magnitude2d((vector2f const *)&state->body.matrix.left));
				real pitch_slope = MIN((pitch * 2.3149807f) * (pitch * 2.3149807f), 1.0f);
				real roll_slope = MIN((roll * 2.3149807f) * (roll * 2.3149807f), 1.0f);
				/* the slopes are squares, so ABSOLUTE changes nothing, but retail tests their signs */
				real pitch_loss = ABSOLUTE(pitch_slope);
				forward_speed -= (ahead == (pitch > 0.0f) ? 1.0f : -1.0f) * pitch_loss * forward_speed * 0.33f;
				real roll_loss = ABSOLUTE(roll_slope);
				side_speed -= (leftward == (roll > 0.0f) ? 1.0f : -1.0f) * roll_loss * side_speed * 0.33f;
			}

			/* the parentheses change nothing in the sum: they are here only for the order of the symbols */
			real speed = (side_speed * side_amount) + (forward_speed * forward_amount);
			if (field_bit_test(flags, 3))
				speed *= 0.8f;
			speed *= scale;

			vector3f desired;
			vector3f_assign(&desired, speed * throttle.i, speed * throttle.j, 0.0f);
			vector3f local;
			vector2d_from_points2d((point2f const *)&local_velocity, (point2f const *)&desired, (point2f *)&local);
			planar_scale((vector2f const *)&local, 1.0f / dt, (vector2f *)&local);
			local.k = 0.0f;

			/* the test in this form, and not as both controls being zero, for the order of the symbols */
			bool pushing = vehicle->throttle != 0.0f || vehicle->steering != 0.0f;
			/* back against the speed that is left when the controls are idle */
			real push_angle = pushing ? (real)atan2(desired.j, desired.i) : (real)atan2(-local.j, -local.i);
			real push_forward = (real)fabs(vehicle_angle_fraction(push_angle));
			/* push_side_part has a name of its own only for the order of the symbols */
			real push_side_part = (1.0f - push_forward) * (push_angle > 0.0f ? 1.0f : -1.0f);
			real push_side = (real)fabs(push_side_part);
			real forward_limit = pushing ? definition->speed.acceleration : definition->speed.deceleration;
			real side_limit = pushing ? definition->slide.acceleration : definition->slide.deceleration;
			real limit = side_limit * push_side + forward_limit * push_forward;
			if (vehicle->vehicle.status.contact_ticks > 0 && fabs(steering) > 0.7853982f)
				limit *= 1.0f - MIN(vehicle->vehicle.status.contact_ticks * 0.05f, 0.98f);
			/* the velocity still missing over dt is an acceleration. The pointer is part of the match: without it the
			   function comes out 64 bytes longer */
			vector3f *acceleration = &local;
			function_a75d0(acceleration, limit * scale);
			if (vehicle->vehicle.status.contact_flags & 0x20)
				vector3f_scale(&local, 0.5f, &local);
			else if (vehicle->vehicle.status.contact_flags & 0x10)
				vector3f_scale(&local, 0.9f, &local);

			matrix_rotate_vector(&state->body.matrix, &local, &local);
			vector3f_add_scaled(&force, &local, state->body.inertia.mass * vehicle->vehicle.state.traction.fraction, &force);
		}
		if (vehicle->vehicle.state.traction.fraction > 0.0f)
		{
			real turn_rate;
			real maximum_turn;
			if (definition->specific_type != 1 && definition->specific_type != 2 && definition->specific_type != 3)
			{
				turn_rate = dot3f(&vehicle->up, &vehicle->angular_velocity);
				maximum_turn = 3.1415927f;
			}
			else
			{
				turn_rate = (dot3f(&vehicle->up, &vehicle->angular_velocity) + vehicle->angular_velocity.k) * 0.5f;
				maximum_turn = 4.712389f;
				if ((steering > 0.0f) != (turn_rate > 0.0f))
				{
					real magnitude = ABSOLUTE(turn_rate);
					maximum_turn = (PIN(magnitude, 0.7853982f, 3.1415927f) - 0.7853982f) * 14.0f + 4.712389f;
				}
			}
			real rate = (real)(sqrt(fabs(steering) * maximum_turn * 2.0f) * SIGN(steering));
			if (SIGN(steering) == SIGN(rate) && ABSOLUTE(steering) < ABSOLUTE(rate) * dt * 2.0f)
				rate = steering / dt * 0.5f;
			/* two statements, not one, for the order of the symbols */
			rate = (rate - turn_rate) / dt;
			rate = vehicle_pin(rate, -maximum_turn, maximum_turn);
			vector3f_add_scaled(&torque, &vehicle->up, state->body.inertia.tensor.up.k * rate * vehicle->vehicle.state.traction.fraction, &torque);
		}
		if (1.0f > vehicle->vehicle.state.traction.fraction)
		{
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			vector2f tilt = *(vector2f const *)g_468774;
			vector2f forward2d = *(vector2f const *)&vehicle->forward;
			vector2f left2d = *(vector2f const *)&left;
			normalize2d((point2f *)&forward2d);
			normalize2d((point2f *)&left2d);
			if (vehicle->up.k > 0.0f)
			{
				vector2f lean;
				vector2f_assign(&lean, dot_product2d((vector2f const *)&vehicle->up, &forward2d), dot_product2d((vector2f const *)&vehicle->up, &left2d));
				vector2f lean_rate;
				lean_rate.i = dot_product2d((vector2f const *)&vehicle->angular_velocity, &left2d);
				lean_rate.j = 0.0f - dot_product2d((vector2f const *)&vehicle->angular_velocity, &forward2d);
				vector2f error = *(vector2f const *)g_468774;
				error.i -= lean.i;
				error.j -= lean.j;
				error.i -= lean_rate.i * 0.5f;
				error.j -= lean_rate.j * 0.5f;
				vector2f agreement;
				agreement.i = (real)(fabs(error.i) * SIGN(error.i * throttle.i));
				agreement.j = (real)(fabs(error.j) * SIGN(error.j * throttle.j));
				tilt.i += vehicle_pin(agreement.i + 1.0f, 0.3f, 2.5f) * throttle.i * 1.3962634f;
				tilt.j += vehicle_pin(agreement.j + 1.0f, 0.3f, 2.5f) * throttle.j * 1.3962634f;
				tilt.i += error.i * ((1.0f - vehicle->up.k) * 3.4906585f);
				tilt.j += error.j * ((1.0f - vehicle->up.k) * 3.4906585f);
			}
			else
			{
				tilt.i += throttle.i * 1.3962634f;
				tilt.j += throttle.j * 1.3962634f;
			}
			vector3f turning = *g_4687a4;
			vector3f_add_scaled(&turning, &left, state->body.inertia.tensor.left.j * tilt.i, &turning);
			/* roll_torque is named (the pitch's is not) only for the order of the symbols */
			real roll_torque = 0.0f - state->body.inertia.tensor.forward.i * tilt.j;
			vector3f_add_scaled(&turning, &vehicle->forward, roll_torque, &turning);
			vector3f_add_scaled(&torque, &turning, 1.0f - vehicle->vehicle.state.traction.fraction, &torque);
		}
		if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->vehicle.status.flags)->bit3))
		{
			real fraction = vehicle_dot(&vehicle->forward, &linear_velocity) / definition->speed.maximum;
			fraction = PIN(fraction, 0.0f, 1.0f);
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			if (fraction > 0.0f)
			{
				vector3f_add_scaled(&torque, &left, state->body.inertia.tensor.left.j * fraction * vehicle->vehicle.state.traction.fraction * -5.2359877f, &torque);
				vector3f_add_scaled(&force, g_4687b0, state->body.inertia.mass * fraction * vehicle->vehicle.state.traction.fraction * 3.6000001f, &force);
			}
			if (vehicle->vehicle.status.airborne_ticks > 0)
			{
				vector3f direction;
				cross3f(&left, g_4687b0, &direction);
				if (function_30bf0(&direction) > 0.0f)
				{
					real fade = 1.0f - vehicle->vehicle.status.airborne_ticks * dt;
					real strength = (1.0f - vehicle->vehicle.state.traction.fraction) * state->body.inertia.mass * PIN(fade, 0.0f, 1.0f);
					/* push is named (the lift is not) only for the order of the symbols */
					real push = strength * 1.8000001f;
					vector3f_add_scaled(&force, &direction, push, &force);
					vector3f_add_scaled(&force, g_4687b0, strength * 0.90000004f, &force);
				}
			}
		}
		vector3f_scale(&force, mass, &force);
		vector3f_scale(&torque, mass, &torque);
	}

	long region_count;
	s_vehicle_region *regions;
	long i;
	function_ba690(vehicle_index, &region_count, NULL, NULL, (long *)&regions);
	for (i = 0; i < definition->friction_point_count; i++)
	{
		s_vehicle_friction_point const *point = &definition->friction_points[i];
		state->points[i].unknown9c = mass;
		if (field_bit_test(point->flags, 0) && point->region_index >= 0 && point->region_index < region_count)
			state->points[i].unknowna0 = point->strengths[regions[point->region_index].state];
		else
			state->points[i].unknowna0 = 0.0f;
	}
	state->unknown8c = steering;
	function_2056e0(vehicle_index, state, 0.0f, &force, &torque);

	real upright = MAX(0.4f, vehicle->up.k);
	real touching = 0.0f;
	long touching_count = 0;
	for (i = 0; i < definition->friction_point_count; i++)
	{
		if (state->points[i].unknown80)
			touching_count++;
	}
	/* the loop's own index, read behind the loop, is the number of points: it gives retail's loop, the definition's count
	   does not */
	if (i > 0)
		touching = (real)touching_count / (real)i;
	touching *= upright;
	real goal = PIN(touching, 0.0f, 1.0f);
	real change = goal - vehicle->vehicle.state.traction.fraction;
	if (change > 0.1f)
		vehicle->vehicle.state.traction.fraction += 0.1f;
	else if (-0.1f > change)
		vehicle->vehicle.state.traction.fraction -= 0.1f;
	else
		vehicle->vehicle.state.traction.fraction = goal;
}

/* the duration of the vehicle's current flip (+0x350: 1 and 2 to either
   side, 3 end over end) */
PRIVATE inline real vehicle_flip_duration(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	if (vehicle->unknown350 > 0)
	{
		if (vehicle->unknown350 > 2)
		{
			if (vehicle->unknown350 == 3)
			{
				return g_4678bc;
			}
		}
		else
		{
			return g_4678c0;
		}
	}
	return 0.0f;
}

/* how far through its flip the vehicle is, eased in for a side flip and out
   for one end over end */
// @retail 0xf4250
real function_f4250(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real elapsed = vehicle->unknown351 * g_510c54->rate;
	real duration = vehicle_flip_duration(vehicle_index);
	real result = 0.0f;

	if (duration > elapsed)
	{
		if (vehicle->unknown350 == 1 || vehicle->unknown350 == 2)
		{
			real remaining = 1.0f - elapsed / duration;

			result = 1.0f - remaining * remaining;
		}
		else
		{
			result = elapsed / duration;
			result *= result;
		}
	}
	return result;
}

/* whether the vehicle is flipping */
// @retail 0xf42f0
bool function_f42f0(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (vehicle->unknown350)
	{
		real elapsed = vehicle->unknown351 * g_510c54->rate;

		result = vehicle_flip_duration(vehicle_index) > elapsed;
	}
	return result;
}

/* the flip a boosting vehicle's controls ask for: none (0), to either side
   (1 or 2) or end over end (3), by the direction they push */
// @retail 0xf4360
long function_f4360(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long result = 0;

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit3) && !(vehicle->control_flags & 0x800))
	{
		real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;
		real steering = vehicle->steering >= 0.0f ? vehicle->steering : 0.0f - vehicle->steering;

		if (throttle > 0.75f || steering > 0.7f)
		{
			real angle = (real)atan2(vehicle->steering, vehicle->throttle);
			real direction = fmod(angle + 12.566371f, 6.2831855f);

			if (PIN(direction, 2.5132742f, 3.7699113f) == direction)
			{
				result = 3;
			}
			else if (!(0.08726646f > direction) && !(direction > 6.195919f))
			{
				if (PIN(direction, 0.0f, 2.5132742f) == direction)
				{
					result = 1;
				}
				else
				{
					result = 2;
				}
			}
		}
	}
	return result;
}

/* turns a vector toward the unit vector at its side, by an angle's sine and
   cosine */
PRIVATE inline void vehicle_turn_toward(vector3f const *side, real sine, vector3f *v, real cosine)
{
	v->i = cosine * v->i + sine * side->i;
	v->j = cosine * v->j + sine * side->j;
	v->k = cosine * v->k + sine * side->k;
}

/* turns a vector about a unit axis at a right angle to it, by an angle's sine
   and cosine */
PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *v)
{
	vector3f cross;

	cross3f(axis, v, &cross);
	v->i = cosine * v->i + sine * cross.i;
	v->j = cosine * v->j + sine * cross.j;
	v->k = cosine * v->k + sine * cross.k;
}

/* the orientation the vehicle's physics aims for: its facing held level,
   turned through its flip while it flips (returns whether it flips), else
   the state's own */
// @retail 0xf44a0
bool __stdcall function_f44a0(long vehicle_index, matrix3x3 *facing, s_vehicle_physics_state *state,
	matrix3x3 *result)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real fraction = function_f4250(vehicle_index);
	bool flipping = fraction > 0.0f;

	facing->forward = vehicle->local_velocity;
	facing->up = *g_4687b0;

	vector3f projection;

	vector3f_scale(&facing->forward, vehicle_dot(&facing->up, &facing->forward), &projection);
	vector3d_from_points3d((point3f const *)&projection, (point3f const *)&facing->up, &facing->up);
	if (function_30bf0(&facing->up) == 0.0f)
	{
		facing->up = *g_4687a8;
	}
	cross3f_staged(&facing->up, &facing->forward, &facing->left);
	if (flipping)
	{
		// the two timed flips start a sixteenth of a half turn in and sweep a full turn less that
		real const lead_angle = 0.19634955f;
		real const sweep_angle = 6.0868359f;
		real const full_turn = 6.2831855f;
		long double angle;
		real cosine;
		real sine;
		vector3f backward;

		*result = *facing;
		switch (vehicle->unknown350)
		{
		case 1:
			angle = (real)(lead_angle - fraction * sweep_angle);
			break;
		case 2:
			angle = fraction * sweep_angle - lead_angle;
			break;
		default:
			angle = fraction * full_turn;
			sine = (real)sin(angle);
			cosine = (real)cos(angle);
			backward.i = 0.0f - result->forward.i;
			backward.j = 0.0f - result->forward.j;
			backward.k = 0.0f - result->forward.k;
			result->forward.i = cosine * result->forward.i + sine * result->up.i;
			result->forward.j = cosine * result->forward.j + sine * result->up.j;
			result->forward.k = cosine * result->forward.k + sine * result->up.k;
			vehicle_turn_toward(&backward, sine, &result->up, cosine);
			goto build_left;
		}
		vehicle_turn_about(&result->forward, (real)sin(angle), (real)cos(angle), &result->up);
build_left:
		cross3f_staged(&result->up, &result->forward, &result->left);
	}
	else
	{
		*result = state->matrix.rotation;
	}
	return flipping;
}

void __stdcall function_f6060(long vehicle_index);
void __stdcall function_f62f0(long vehicle_index);

/* counts the ticks the brake is held: a wheel-steered vehicle brakes with
   the brake control, or with the throttle against its motion */
// @retail 0xf5bf0
void function_f5bf0(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	long count;

	if (*(short *)(definition + 0x1f0) == 1)
	{
		if (vehicle->control_flags & 2)
		{
			goto braking;
		}
		if (vehicle->throttle != 0.0f)
		{
			vector3f velocity;

			function_ba1d0(vehicle_index, &velocity, NULL);
			if (function_30bf0(&velocity) > 1.0f)
			{
				if (0.0f > vehicle->throttle)
				{
					if (dot3f(&velocity, &vehicle->forward) > 0.0f)
					{
						goto braking;
					}
				}
				else if (vehicle->throttle > 0.0f && 0.0f > dot3f(&velocity, &vehicle->forward))
				{
					goto braking;
				}
			}
		}
	}
	count = 0;
	goto done;

braking:
	count = MIN(vehicle->unknown384 + 1, 0xfe);
done:
	vehicle->unknown384 = (byte)count;
}

/* sets or clears one of the vehicle's 32 flags at +0x3b4 */
// @retail 0xf5d10
bool __stdcall function_f5d10(long vehicle_index, long bit, bool set)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (bit >= 0 && bit < 32)
	{
		if (set)
		{
			vehicle->unknown3b4 |= 1 << bit;
		}
		else
		{
			vehicle->unknown3b4 &= ~(1 << bit);
		}
		result = true;
	}
	return result;
}

/* whether the vehicle is braking: briefly, or while the brake is held */
// @retail 0xf5d70
bool function_f5d70(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	return vehicle->unknown384 && (0.5f > vehicle->unknown384 * g_510c54->rate || (vehicle->control_flags & 2));
}

/* how firmly the vehicle's parking brake holds, from the ticks it has sat
   idle */
// @retail 0xf5e00
real function_f5e00(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long delay = vehicle_round(g_510c54->field_2_3 * 0.45f);
	real result = 0.0f;

	if ((char)vehicle->unknown34a > delay &&
		(vehicle->unknown248 == NONE || 3.0625f > vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k))
	{
		real brake = ((char)vehicle->unknown34a * g_510c54->rate - 0.45f) * 1.25f;

		result = PIN(brake, 0.0f, 1.0f);
	}
	return result;
}

/* counts the ticks the vehicle sits idle: no control pushed (or braking),
   not every seat taken, and slow or undriven */
// @retail 0xf5ee0
void function_f5ee0(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool pushed;

	if (*(short *)(definition + 0x1f0) == 1)
	{
		pushed = (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle) > 0.001f;
	}
	else
	{
		vector3f const *input = (vector3f const *)&vehicle->throttle;

		pushed = input->i * input->i + input->j * input->j + input->k * input->k > 0.001f * 0.001f;
	}
	if ((!pushed || function_f5d70(vehicle_index)) &&
		vehicle->unknown38e != (1 << *(long *)(definition + 0x2f0)) - 1 &&
		(vehicle->unknown248 == NONE || !(vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k > 3.0625f)))
	{
		vehicle->unknown34a = (byte)MIN((char)vehicle->unknown34a + 1, 0x7e);
	}
	else
	{
		vehicle->unknown34a = 0;
	}
}

/* the vehicle type's own update after its physics: types 3 and 4 */
// @retail 0xf6010
void function_f6010(long vehicle_index)
{
	switch (*(short *)(VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index)) + 0x1f0))
	{
	case 3:
		function_f6060(vehicle_index);
		break;
	case 4:
		function_f62f0(vehicle_index);
		break;
	}
}

/* the collision result as 0xf6060 reads it */
struct s_vehicle_wash_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[0x5c - 0x34];
};

void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle,
	vector3f *result);
real function_1201a0(vector3f *v, vector3f const *fallback);
void function_1763a0(point3f const *point, vector3f const *direction, s_effect_marker *markers,
	vector3f const *normal);
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

/* a hovering vehicle's wash: from each of its engine markers, a ray down a
   cone around the marker's forward, and the definition's effect where it
   hits, fading with the distance */
// @retail 0xf6060
void __stdcall function_f6060(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (*(long *)(definition + 0x2a0) != NONE)
	{
		s_object_marker markers[16];
		short primary_count = function_b8d30(vehicle_index, 0xf0000bb, markers, 15, false);
		long count = primary_count;
		short secondary_count = function_b8d30(vehicle_index, 0xd0000bc, &markers[count], 16 - primary_count, false);
		short i = 0;

		/* the fill returns how many markers it wrote, never a negative count */
		__assume(secondary_count >= 0);
		count += secondary_count;
		for (; i < count; i++)
		{
			s_object_marker *marker = &markers[i];
			s_vehicle_wash_collision collision;
			vector3f direction;
			vector3f vector;
			real length;

			collision.unknown24 = NONE;
			random_vector_in_cone(&g_4e7408->seed, &marker->matrix.forward, 0.0f, 0.2617994f, &direction);
			length = (i < primary_count ? vehicle->unknown370 : vehicle->unknown374) * 6.0f + 2.0f;
			vector.i = direction.i * length;
			vector.j = direction.j * length;
			vector.k = direction.k * length;
			if (function_1697c0(0x800007, &marker->matrix.position, &vector, vehicle_index, NONE,
				(s_collision_result_1697c0 *)&collision))
			{
				s_effect_marker effect_markers[6];
				s_effect_parameters parameters;
				vector3f facing = direction;
				real scale;

				function_1201a0(&facing, g_4687bc);
				function_1763a0(&collision.point, &facing, effect_markers, &collision.normal);
				scale = 1.0f - collision.t;
				memset(&parameters, 0, sizeof(parameters));
				parameters.unknown34 = 0;
				parameters.unknown38 = 0;
				parameters.unknown3c = 0;
				parameters.unknown30 = 0;
				parameters.color_a = 0xff808080;
				parameters.color_b = 0xff808080;
				parameters.source = NULL;
				parameters.unknown18 = NONE;
				parameters.object_index = NONE;
				parameters.owner.unknown4 = NONE;
				parameters.owner.unknown0 = NONE;
				parameters.owner.unknown8 = NONE;
				parameters.tag_index = *(long *)(definition + 0x2a0);
				parameters.marker_count = 6;
				parameters.markers = effect_markers;
				parameters.flags = 4;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				effect_new_from_parameters(&parameters);
			}
		}
	}
}

extern byte g_5107ee;

/* a skating vehicle's spray: where a ray from each of its spray markers
   meets the ground, the definition's effect, its strength from the
   marker's downward pitch, the distance and the vehicle's speed; the
   effect's last marker sits between the marker and the hit, aimed along
   the reflected ray */
// score 2 (was 2): left: the cone call's set-up pair only (ours adds the seed's offset before it takes the forward's
// address, retail the reverse). The same swap sits at the cone call in 0xf6060 and 0x17c0e0, so it follows the cone
// function's declaration and convention, not this body: BLOCKED-BY 0x146320 (its file is held).
// MiniMax B (11-11): no new form, no lower score (41): retail's block holds the middle point's z and y words until
// after the first products and keeps the colour constant in ECX across them; no source form I tried moves either.
// MiniMax D (11-11): no lower score (2): the cone call's forward address and its seed address each in a
// named local compile to the same code, so the seed's add still precedes the forward's lea where retail has
// them the other way round; that pair belongs to 0x146320's parameter order, whose file is not this lane's.
// The seed's address as byte-pointer arithmetic and as an index into the globals compile the same (2), and
// the forward taken from the marker array rather than from the marker pointer scores 4. This file's
// declaration of the cone call is what fixes the register mapping: swapping its first two parameters moves
// the seed into EAX and the result into EDX, which is not what 0x146320 reads, so the order cannot change.
// MiniMax D (11-11): 2 (was 6): the name store now comes before the three forward values and before the
// colour stores, and the compiler then emits the name and the three forward values in retail's order;
// what is left is the cone call's set-up pair, where ours adds the seed's offset before it takes the
// forward's address and retail does the reverse.
// MiniMax D (11-11): no lower score (6): the name store moved ahead of the three forward values scores 7,
// and the same order with the three forward values in named locals scores 7 as well, because the compiler
// sinks the three products and differences to their stores; retail computes them before the colour stores
// and stores the name ahead of the three forward values, which our compiler does not do in one order.
// MiniMax D (11-10): 6 (was 9): the three forward values are now computed before the colour stores, as
// retail does, and the name store comes after them; what is left is the cone call's EDI-before-ECX pair
// (it waits on 0x146320's file) and the four stores' order, where retail keeps the name ahead of the
// three forward values.
// MiniMax D (11-10): the flag test through the field-bit macro, the tag test and the strength test as
// nested ifs, the marker, direction, collision and vector locals in retail's declaration order, and the
// colour store ahead of the source store.
// MiniMax S (11-10): no new form, no lower score (41): the cone call's EDI-before-ECX pair still waits on 0x146320's file, and the middle-point copy is still scheduled ahead of the reflection's loads.
// MiniMax E (11-08): no new form, no lower score (41); the middle-point copy is still scheduled ahead of the reflection's loads where retail stores its z and y words after the first products, retail keeps the colour constant in ECX across those products while ours materialises it in EAX, and the cone call's EDI-before-ECX pair still waits on 0x146320's file.
// MiniMax E (11-07): no new form, no lower score (41); the cone call's EDI-before-ECX pair still
// waits on 0x146320's file, and the middle-point copy is still scheduled ahead of the reflection's loads.
// MiniMax R (11-06): no new form, no lower score (41); a named seed pointer for the cone call compiles
// the same, and what is left is the cone call's EDI-before-ECX pair and the middle-point, dot and memset order.
// Earlier 41 (was 41): earlier 160; left: the cone call sets up EDI before ECX (retail ECX first; the same in
// 0xf6060, BLOCKED-BY 0x146320, whose file is held) and the middle-point copy is scheduled ahead of
// the reflection's loads (retail stores its z and y words after the first products).
// Frame 0x8cc agrees; count/marker carriers, strength residence and reflection schedule remain.
// Round 384: sixteen-marker capacity 186; with shared vector setter 170; indexed loop 186, with
// setter 170; complete reflection input captures 190/205/190/205.
// Late facing producer and scalar/point home names 170 each (four forms); plain admission-owned
// long/short/word loops 170/163/160, readonly marker 170.
// Retained sixteen native marker records, shared vector assignment and plain word-indexed marker
// loop; requested count and all vector/call values unchanged.
// DL180: facing setter 173; midpoint setter 160; facing/midpoint setters 173; reflection setter
// 160; facing/reflection setters 173; midpoint/reflection setters 160; all setters 173; in-place
// direction 183; long countdown 174; short countdown 174; count countdown 158; countdown/all
// setters 153; countdown/facing setter 153; countdown/midpoint setter 158;
// countdown/facing+midpoint 153; countdown/reflection setter 158; countdown/facing+reflection
// 153; countdown/midpoint+reflection 158; positive word countdown 159; positive dword countdown
// 165. Original executable body restored.
// J197: existing complete initializer, ordinary/inline/forced 330/276/159;
// request construction before vector helpers, forced/inline/ordinary 181/316/333;
// forced initializer with bounded strength 177, with native countdown 166.
// Count/marker/strength homes and reflection schedule remain.
// DL196: endpoint/request-owned strength/projection-product subsets
// 161/181/169/165/162/184/163; native full-width count 160.
// Original executable body and all supporting contracts restored.
// Round 43 (lane 16): long index 170 (strength-reduced, pointer at +0x54); short index 163
// (retail's test/movzx count); with the strength as PIN(..., 0.0f, 1.0f) and `if (strength > 0.0f)`
// 84 (kept: pointer at +0x38, spilled strength, frame); dot grouped 86; dot terms written i, j, k
// 80 (kept); position copy before the memset 53 (kept); colours, name, forward, NONE fields, tag
// order 43 (kept); copy before the dot / copy and memset before the dot 43/43; facing copied after
// the middle point 41 (kept); copy after the memset 39 (retail stores two words before it, not kept);
// dot declared where computed 41; dot3f(normal, facing) / dot3f(facing, normal) 45/45; a pointer to
// effect_markers[6] 41; the reflection through vector3f_assign 41.
// Round 90: incoming/normal/bounce pointers 45; incoming+normal 45; bounce alone 41;
// sequential dot with component midpoint stores 165 (frame 0x8bc), with the whole copy 47;
// reflection-order pointers 45, also before the vector providers 45; point setter 154
// (frame 0x8bc); normal pointer 43; incoming pointer 45. Original executable body restored.
// B392: Plain midpoint/copy/reflection loops: 43/41/43/41/41/41/41/41; native midpoint aggregate with CRT
// publication/projection-part follow-ups: 41/41/149/149. Original body restored; cone setup and
// reflection schedule remain.
// Round 147 (m3 lane 7, fast, with 0xf6060 and 0xf6010): the colours as one chained assignment 43; the scales
// chained 45; dot declared before middle 41 (same code); the dot written `2.0f * (...)` 41 (same code); the colours
// stored right after the memset 80 (891 bytes). Retail loads the colour constant into ECX before the zero stores and
// the middle copy's loads after the dot's; the cone pair stays BLOCKED-BY 0x146320.
// Round 86 (m3 lane 14, fast): the collision's NONE store after the cone call 19; a const marker pointer 2; the marker
// pointer declared ahead of the loop 2; the marker through a reference 2; the direction declared ahead of the marker
// pointer 2 (all four the same code).
// Round 80 (m3 lane 15, fast with 0xf6060 and 0xf6010; the cone pair is still the only difference): the random globals
// in a loop-body local for the seed's address 2 (same code); the seed through a reference 2 (same code); the seed's
// address taken once ahead of the marker loop 148; the random globals read once at the function's top 179; an inline
// forwarding wrapper declared seed first (diagnostic) 2 (same
// code: an inlined wrapper's arguments are propagated, so the callee's own order still sets the pair). Retail's set-up
// (the two pushes, the forward's `lea ecx`, the seed's `add edi, 4`, the result's `lea eax` last) is the right-to-left
// evaluation of a cone function declared with the seed ahead of the forward, so no caller-side form can give it:
// still BLOCKED-BY 0x146320, whose file this round's rules hold.
// Round 83 (m3 lane 2, fast): the marker's forward in a named const pointer used by the cone call and the strength 2
// (same code); `vector = direction;` for the assign call 42; the marker's matrix through a const pointer at every use 2;
// the cone result written into the ray vector and copied to the direction 9; the position and forward each in a const
// pointer 2. Every cone caller shows the same pair (0xf6060, 0x17c0e0, and 0xce6b0 orders forward, result, seed in
// retail): it follows 0x146320's convention, BLOCKED-BY 0x146320 (src/unknown_146240.cpp, held this round).
// Round 129 (m3 lane 12, fast), at 2 (the cone call's EDI-before-ECX pair, BLOCKED-BY 0x146320, whose file is held):
// the cone's forward read from `markers[marker_index]` 4; the collision declared before the direction 2; the loop on a
// marker pointer (`marker < &markers[count]`) 200 (921 bytes); a marker cursor advanced with the index 4; the marker
// pointer as `markers + marker_index` 2.
// @retail 0xf62f0
void __stdcall function_f62f0(long vehicle_index)
{
	if (TEST_FIELD_BIT(g_5107ee))
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		byte *definition = VEHICLE_DEFINITION_GET(vehicle);

		if (*(long *)(definition + 0x2a0) != NONE)
		{
			if (vehicle->unknown25c > 0.0f)
			{
				s_object_marker markers[16];
				short count = function_b8d30(vehicle_index, 0xf0000bb, markers, 15, false);

				for (short marker_index = 0; marker_index < count; ++marker_index)
				{
					s_object_marker *marker = &markers[marker_index];
					vector3f direction;
					s_vehicle_wash_collision collision;
					vector3f vector;

					collision.unknown24 = NONE;
					random_vector_in_cone(&g_4e7408->seed, &marker->matrix.forward, 0.0f, 15.0f, &direction);
					vector3f_assign(&vector, direction.i, direction.j, direction.k);
					if (function_1697c0(0x800007, &marker->matrix.position, &vector, vehicle_index, NONE,
						(s_collision_result_1697c0 *)&collision))
					{
						real strength = PIN((1.0f - collision.t) * (0.0f - marker->matrix.forward.k) * vehicle->unknown25c,
							0.0f, 1.0f);

						if (strength > 0.0f)
						{
							s_effect_marker effect_markers[7];
							s_effect_parameters parameters;
							point3f middle;
							real dot;

							middle.x = (marker->matrix.position.x + collision.point.x) * 0.5f;
							middle.y = (marker->matrix.position.y + collision.point.y) * 0.5f;
							middle.z = (marker->matrix.position.z + collision.point.z) * 0.5f;
							vector3f facing = direction;
							function_1201a0(&facing, g_4687bc);
							function_1763a0(&collision.point, &facing, effect_markers, &collision.normal);
							dot = (collision.normal.i * facing.i + facing.j * collision.normal.j +
								facing.k * collision.normal.k) * 2.0f;
							effect_markers[6].position = middle;
							memset(&parameters, 0, sizeof(parameters));
							parameters.unknown34 = 0;
							parameters.unknown38 = 0;
							parameters.unknown3c = 0;
							parameters.unknown30 = 0;
							effect_markers[6].name = 0x80000ba;
							effect_markers[6].forward.i = facing.i - collision.normal.i * dot;
							effect_markers[6].forward.j = facing.j - collision.normal.j * dot;
							effect_markers[6].forward.k = facing.k - collision.normal.k * (real)dot;
							parameters.color_a = 0xff808080;
							parameters.source = NULL;
							parameters.color_b = 0xff808080;
							parameters.unknown18 = NONE;
							parameters.object_index = NONE;
							parameters.owner.unknown4 = NONE;
							parameters.owner.unknown0 = NONE;
							parameters.owner.unknown8 = NONE;
							parameters.tag_index = *(long *)(definition + 0x2a0);
							parameters.marker_count = 7;
							parameters.markers = effect_markers;
							parameters.flags = 4;
							parameters.scale_a = strength;
							parameters.scale_b = strength;
							effect_new_from_parameters(&parameters);
						}
					}
				}

			}
		}
	}
}

/* the bounded world a havok component queries rays against */
class c_bounded_query_world
{
public:
	bool function_182800(s_vehicle_ray *ray, long ignore_index);
};
bool __stdcall function_168f40(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
byte function_11f470(real lo, real hi, real value);
long function_189060(long object_index, short value, point3f const *position, vector3f const *direction,
	real scale, long tag_index);

/* the vehicle's suspension: for each of its graph's function animations
   whose marker it has, a ray down from the marker finds how far the ground
   pushes it (every fourth tick, a spread of the vehicles' work, else the
   last one), which sets the function's value; a hard landing plays the
   definition's sound */
// @retail 0xf6670
bool __stdcall function_f6670(long vehicle_index, bool update)
{
	bool sounded = false;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_animation_state *state = vehicle_animation_state_get(vehicle);

	if (!(definition[0x2ac] & 1))
	{
		long permutation_count;
		long permutations;
		s_graph_iterator3c iterator;
		real largest_change = 0.0f;

		function_ba690(vehicle_index, &permutation_count, NULL, NULL, &permutations);
		bool changed = false;

		while (function_1dceb0(&iterator, graph_tag_get(state->graph_tag_index)))
		{
			long index = iterator.index;
			byte current_value = ((byte *)vehicle->unknown398)[index];
			real current = current_value == 0xff ? 1.0f : current_value * (1.0f / 255.0f);
			s_object_marker marker;

			if (function_b8d30(vehicle_index, iterator.unknown00, &marker, 1, false) == 1 && iterator.unknown00)
			{
				real offset;
				real length;
				real rest;
				real value;
				long override_count = *(long *)(definition + 0x2f0);
				byte *override = NULL;
				long i;

				for (i = 0; i < override_count; i++)
				{
					byte *entry = *(byte **)(definition + 0x2f4) + i * 0x4c;

					if (*(long *)(entry + 0x44) == iterator.unknown04 && *(long *)(entry + 0x48) != NONE)
					{
						override = entry;
						break;
					}
				}

				if (override && (char)((byte const *)permutations)[*(long *)(override + 0x48) * 8 + 1] >=
					*(short *)(override + 0x42))
				{
					offset = iterator.unknown14;
					rest = iterator.unknown1c;
					length = iterator.unknown18;
				}
				else
				{
					offset = iterator.unknown08;
					rest = iterator.unknown10;
					length = iterator.unknown0c;
				}

				s_vehicle_ray ray;

				ray.point = marker.matrix.position;
				ray.vector = vehicle->up;
				vector3f_add_scaled((vector3f const *)&ray.point, &ray.vector, offset,
					(vector3f *)&ray.point);
				real reach = 0.0f - length;

				ray.vector.i = ray.vector.i * reach;
				ray.vector.j = ray.vector.j * reach;
				ray.vector.k = ray.vector.k * reach;
				if (!marker.node_index)
				{
					if (update && (g_510c54->game_time + index) % 4)
					{
						byte last = ((byte *)vehicle->unknown390)[index];

						value = last == 0xff ? 1.0f : last * (1.0f / 255.0f);
					}
					else
					{
						c_bounded_query_world *world = NULL;
						s_havok_component *component;

						if (vehicle->havok_component_index != NONE)
						{
							component = havok_component_get(vehicle->havok_component_index);

							if (TEST_FIELD_BIT(component->flag5))
							{
								world = (c_bounded_query_world *)component->unknown9c;
							}
						}

						if (world && world->function_182800(&ray, NONE))
						{
							real compression = ray.t * length - rest;
							real travel = length - rest;

							value = 1.0f - compression / travel;

							if (value < 0.0f)
							{
								value = 0.0f;
							}
							else if (value > 1.0f)
							{
								value = 1.0f;
							}
						}
						else
						{
							value = function_168f40(0x8c2d, &ray, vehicle_index, NONE) ? 1.0f : 0.0f;
						}
						((byte *)vehicle->unknown390)[index] = function_11f470(0.0f, 1.0f, value);
					}
				}
				else
				{
					value = 0.0f;
				}
				if (value - current > largest_change)
				{
					largest_change = value - current;
				}
				long quantized = function_11f470(0.0f, 1.0f, update ? (value + current) * 0.5f : value);

				if (((byte *)vehicle->unknown398)[index] != quantized)
				{
					changed = true;
					((byte *)vehicle->unknown398)[index] = quantized;
				}
			}
		}
		if (*(long *)(definition + 0x288) != NONE && largest_change > 0.3f && update)
		{
			function_189060(vehicle_index, NONE, g_468788, g_4687a8,
				PIN((largest_change - 0.3f) * 1.6666667f, 0.0f, 1.0f), *(long *)(definition + 0x288));
			sounded = true;
		}
		if (changed)
		{
			function_bba20(vehicle_index);
		}
	}
	word_flags_set((word *)&vehicle->flags348, 8, update);
	return sounded;
}

real magnitude3d(vector3f const *v);
void function_11d580(vector3f const *a, vector3f const *b, vector3f *projection,
	vector3f *rejection);
bool unit_action_active(long unit_index, long action_type);

/* a value over a maximum, 0 when the maximum is too small */
// @retail 0xf78b0
static inline real __stdcall function_f78b0(real value, real maximum)
{
	real result = 0.0f;

	if ((real)fabs(maximum) > 0.001f)
	{
		result = value / maximum;
	}
	return result;
}

/* one of the vehicle definition's limits: its forward and reverse speeds
   (0, 1, the larger 2), its left and right turn speeds (3, 4, 5) and its
   steering angles in degrees (6, 7, 8) */
// @retail 0xf78e0
static inline real __stdcall function_f78e0(long vehicle_index, long limit)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real result;

	switch (limit)
	{
	case 0:
		result = (real)fabs(*(real *)(definition + 0x1f4));
		break;
	case 1:
		result = (real)fabs(*(real *)(definition + 0x1f8));
		break;
	case 2:
		result = MAX((real)fabs(*(real *)(definition + 0x1f4)), (real)fabs(*(real *)(definition + 0x1f8)));
		break;
	case 3:
		result = (real)fabs(*(real *)(definition + 0x22c));
		break;
	case 4:
		result = (real)fabs(*(real *)(definition + 0x230));
		break;
	case 5:
		result = MAX((real)fabs(*(real *)(definition + 0x22c)), (real)fabs(*(real *)(definition + 0x230)));
		break;
	case 6:
		result = (real)fabs(*(real *)(definition + 0x204) * 0.017453292f);
		break;
	case 7:
		result = (real)fabs(*(real *)(definition + 0x208) * 0.017453292f);
		break;
	case 8:
		result = MAX((real)fabs(*(real *)(definition + 0x204) * 0.017453292f),
			(real)fabs(*(real *)(definition + 0x208) * 0.017453292f));
		break;
	default:
		__assume(0);
	}
	return result;
}

inline bool __stdcall function_f8070(long bit, word const *flags);

/* the vehicle object type's function values (+0x4c): its boost, brakes,
   ground contact, speeds, steering, engine and wheels; false for a name it
   does not know */
// @retail 0xf6d10
bool __stdcall function_f6d10(long vehicle_index, long name, real *value, bool *active)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool forced = false;
	real result = 0.0f;

	switch (name)
	{
	case 0x900000e:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			function_f78e0(vehicle_index, 6));
		break;
	case 0xa00000f:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			function_f78e0(vehicle_index, 7));
		break;
	case 0xa00001a:
		result = function_f78b0((real)fabs(vehicle->turn), function_f78e0(vehicle_index, 3));
		break;
	case 0xb00001b:
		result = function_f78b0((real)fabs(vehicle->turn), function_f78e0(vehicle_index, 4));
		break;
	case 0xb000713:
		if (vehicle->gear == (char)0xfe || vehicle->gear == NONE)
		{
			break;
		}
		result = function_f78b0((real)fabs(vehicle->turn),
			function_f78e0(vehicle_index, 5));
		result = (result + function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(definition))) * 0.5f;
		break;
	case 0xe00057a:
		result = function_f78b0((real)fabs(vehicle->speed),
			function_f78e0(vehicle_index, 2));
		break;
	case 0xd00057b:
	{
		/* the name stands for the order of the symbols: the match needs it */
		real forward = 0.0f > vehicle->speed ? 0.0f : vehicle->speed;

		result = function_f78b0(forward, function_f78e0(vehicle_index, 0));
		break;
	}
	case 0xe00057c:
		result = function_f78b0((real)fabs(vehicle->speed > 0.0f ? 0.0f : vehicle->speed),
			function_f78e0(vehicle_index, 1));
		break;
	case 0xe00057d:
		result = function_f78b0((real)fabs(vehicle->turn),
			function_f78e0(vehicle_index, 5));
		break;
	case 0x1300057e:
	{
		real driven = function_f78b0((real)fabs(vehicle->speed),
			function_f78e0(vehicle_index, 2));
		real turning = function_f78b0((real)fabs(vehicle->turn),
			function_f78e0(vehicle_index, 5));

		result = driven > turning ? driven : turning;
		break;
	}
	case 0xd00057f:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			function_f78e0(vehicle_index, 8));
		break;
	case 0x4000580:
		result = (function_f5d70(vehicle_index) || (vehicle->control_flags & 2) ||
			TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit5)) ? 1.0f : 0.0f;
		break;
	case 0x5000581:
		if (vehicle->control_flags & 0x1000)
		{
			result = 1.0f;
		}
		else
		{
			result = function_d1210(vehicle_index);
		}
		break;
	case 0xc000582:
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
			function_f78e0(vehicle_index, 2));
		break;
	case 0xe000583:
	{
		bool grounded = (vehicle->object_flags & 0xc) != 0;

		if (grounded)
		{
			result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
			function_f78e0(vehicle_index, 2));
		}
		else
		{
			result = 0.0f;
		}
		break;
	}
	case 0xf000584:
		if (vehicle->unknown34f > 0)
		{
			result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
				function_f78e0(vehicle_index, 2));
		}
		else
		{
			result = 0.0f;
		}
		break;
	case 0x10000585:
		result = function_f78b0((real)fabs(dot3f(&vehicle->forward, &vehicle->linear_velocity)),
			function_f78e0(vehicle_index, 2));
		break;
	case 0xd000586:
	{
		/* the names stand for the order of the symbols: the match needs them */
		vector3f const *forward = &vehicle->forward;
		vector3f const *velocity = &vehicle->linear_velocity;

		result = function_f78b0((real)fabs(triple_product3f(&vehicle->up, forward, velocity)),
			function_f78e0(vehicle_index, 2));
		break;
	}
	case 0xb000587:
	{
		/* the names stand for the order of the symbols: the match needs them */
		vector3f const *up = &vehicle->up;
		vector3f const *velocity = &vehicle->linear_velocity;
		real component = dot3f(velocity, up);

		result = function_f78b0((real)fabs(component), function_f78e0(vehicle_index, 2));
		break;
	}
	case 0x13000588:
		result = function_f78b0(vehicle->unknown368, *(real *)(definition + 0x20c));
		break;
	case 0x14000589:
		result = function_f78b0(vehicle->unknown36c, *(real *)(definition + 0x20c));
		break;
	case 0x1300058a:
		result = function_f78b0((real)fabs(vehicle->speed - vehicle->steering_angle),
			function_f78e0(vehicle_index, 2));
		break;
	case 0x1400058b:
		result = function_f78b0((real)fabs(vehicle->steering_angle + vehicle->speed),
			function_f78e0(vehicle_index, 2));
		break;
	case 0x1700058e:
	case 0x1800058c:
	case 0x1800058f:
	case 0x1900058d:
		result = function_f78b0(vehicle->unknown360, *(real *)(definition + 0x20c));
		break;
	case 0x17000592:
	case 0x18000590:
	case 0x18000593:
	case 0x19000591:
		result = function_f78b0((real)fabs(vehicle->speed), function_f78e0(vehicle_index, 2));
		break;
	case 0x10000594:
	{
		vector3f projection;
		vector3f rejection;

		function_11d580(&vehicle->linear_velocity, &vehicle->forward, &projection, &rejection);
		result = function_f78b0(magnitude3d(&rejection), 0.3f);
		result *= result;
		break;
	}
	case 0x6000595:
		result = vehicle->unknown374;
		break;
	case 0x5000596:
		result = vehicle->unknown370;
		break;
	case 0xb000597:
	case 0xc0005a5:
		if (*(short *)(definition + 0x1f0) == 1 || *(short *)(definition + 0x1f0) == 0)
		{
			result = function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(definition));
		}
		else
		{
			/* the reference and the second lookup leave no code: the match needs them */
			bool const &tracked = function_f8070(7, (word *)&vehicle->flags348);
			vector3f const *velocity = tracked ? &vehicle->unknown3f0 : &vehicle->linear_velocity;
			bool tracked_speed = function_f8070(7, (word *)&vehicle->flags348);
			vehicle = VEHICLE_GET(vehicle_index);
			real speed = tracked_speed ? vehicle->unknown3dc : vehicle->speed;
			real moving = function_f78b0((real)fabs(dot3f(&vehicle->forward, velocity)),
				function_f78e0(vehicle_index, 2));
			real driven = function_f78b0((real)fabs(speed), function_f78e0(vehicle_index, 0));
			real blend = ((vehicle->unknown34c * 0.2f) + 1.0f) * 0.5f;

			blend = PIN(blend, 0.0f, 1.0f);
			result = (1.0f - blend) * moving + blend * driven;
		}
		if (name == 0xc0005a5 && 0.0f >= vehicle->unknown25c)
		{
			result = 0.0f;
			forced = false;
			break;
		}
		forced = true;
		break;
	case 0xa000598:
		result = function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(definition));
		break;
	case 0x14000599:
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity), function_f78e0(vehicle_index, 0));
		result = function_f78b0(result * vehicle->unknown374 - 0.15f, 0.15f);
		break;
	case 0xd00059a:
		result = vehicle->unknown3fc;
		break;
	case 0x800061e:
		result = unit_action_active(vehicle_index, 0x32) ? 1.0f : 0.0f;
		break;
	default:
		return false;
	}
	result = PIN(result, 0.0f, 1.0f);

	*value = result;
	*active = result > 0.0f || forced;
	return true;
}

/* whether a flag of a word of flags is set */
// @retail 0xf8070
inline bool __stdcall function_f8070(long bit, word const *flags)
{
	return TEST_FIELD_BIT(*flags & (1 << bit));
}

/* the units of up to 16 players on foot and their centers */
PRIVATE __forceinline long vehicle_players_on_foot(long *unit_indices, point3f *centers)
{
	s_record_pool_iterator iterator;
	byte *player;
	long count = 0;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL && count < 16)
	{
		if (*(long *)(player + 0x2c) != NONE && VEHICLE_GET(*(long *)(player + 0x2c))->parent_object_index == NONE)
		{
			unit_indices[count] = *(long *)(player + 0x2c);
			centers[count] = VEHICLE_GET(*(long *)(player + 0x2c))->center;
			count++;
		}
	}
	return count;
}

/* an iteration over the vehicles: the current vehicle, then the object
   iterator */
struct s_vehicle_iterator
{
	s_vehicle *vehicle;
	s_type_f1af8e iterator;
};

/* starts an iteration over the vehicles */
PRIVATE inline void vehicle_iterator_new(s_type_f1af8e *iterator)
{
	iterator->signature = 0x86868686;
	iterator->type_mask = 2;
	iterator->flags = 0;
	iterator->index = 0;
	iterator->object_index = NONE;
}

/* whether a moving vehicle is within ten world units of a player on foot,
   and which */
// @retail 0xf7a60
bool __stdcall function_f7a60(long *vehicle_index)
{
	long unit_indices[16];
	point3f centers[16];
	long count = vehicle_players_on_foot(unit_indices, centers);

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.iterator);
		while ((iterator.vehicle = (s_vehicle *)function_baeb0(&iterator.iterator)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (VEHICLE_GET(unit_indices[i])->parent_object_index != iterator.iterator.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->center.x - center->x;
					real dy = iterator.vehicle->center.y - center->y;
					real dz = iterator.vehicle->center.z - center->z;

					if (100.0f > dz * dz + dy * dy + dx * dx &&
						iterator.vehicle->linear_velocity.i * iterator.vehicle->linear_velocity.i +
						iterator.vehicle->linear_velocity.j * iterator.vehicle->linear_velocity.j +
						iterator.vehicle->linear_velocity.k * iterator.vehicle->linear_velocity.k >= 1.0f)
					{
						*vehicle_index = iterator.iterator.object_index;
						return true;
					}
				}
			}
		}
	}
	return false;
}

/* an eight-byte vehicle seat-state entry; the occupancy word is at +4 */
struct s_vehicle_seat_state
{
    byte unknown00[4];
    word flags;
    word unknown06;
};
typedef char assert_vehicle_seat_state_size[(sizeof(s_vehicle_seat_state) == 8) ? 1 : -1];

/* whether an occupied vehicle (one with its flag 2 at +0x10a set) is within
   ten world units of a player on foot, and which */
// @retail 0xf7ca0
bool __stdcall function_f7ca0(long *vehicle_index)
{
	long unit_indices[16];
	point3f centers[16];
	s_record_pool_iterator iterator;
	byte *player;
	long count = 0;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (*(long *)(player + 0x2c) != NONE)
		{
			unit_indices[count] = *(long *)(player + 0x2c);
			centers[count] = VEHICLE_GET(*(long *)(player + 0x2c))->center;
			count++;
		}
	}

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.iterator);
		while ((iterator.vehicle = (s_vehicle *)function_baeb0(&iterator.iterator)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (VEHICLE_GET(unit_indices[i])->parent_object_index != iterator.iterator.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->center.x - center->x;
					real dy = iterator.vehicle->center.y - center->y;
					real dz = iterator.vehicle->center.z - center->z;

					if (100.0f > dz * dz + dy * dy + dx * dx && TEST_FIELD_BIT(VEHICLE_WORD_BITS(iterator.vehicle->flags_10a)->bit2))
					{
						long seat_count = (unsigned long)iterator.vehicle->unknown120 >> 3;
						s_vehicle_seat_state const *seat = (s_vehicle_seat_state const *)((byte *)iterator.vehicle + iterator.vehicle->unknown122);
						long j;

						for (j = 0; j < seat_count; j++)
						{
							if ((seat[j].flags & 0xfff8u) > 0)
							{
								*vehicle_index = iterator.iterator.object_index;
								return true;
							}
						}
					}
				}
			}
		}
	}
	return false;
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

/* scales an impulse on the vehicle by its definition: a wheeled vehicle with
   most seats empty takes less of the part that pushes it into the ground,
   and a boosting type 5 vehicle less by its throttle */
// @retail 0xf7ed0
void function_f7ed0(long vehicle_index, vector3f *impulse)
{
	s_vehicle *vehicle = (s_vehicle *)function_badc0(vehicle_index, 2);

	if (vehicle->unknown25c != 0.0f)
	{
		byte *definition = VEHICLE_DEFINITION_GET(vehicle);
		real scale = *(real *)(definition + 0x2e0);

		impulse->i *= scale;
		impulse->j *= scale;
		impulse->k *= scale;
		switch (*(short *)(definition + 0x1f0))
		{
		case 0:
		case 1:
		{
			long seat_count = *(long *)(definition + 0x2f0);

			if (seat_count > 0)
			{
				long empty = 0;
				long i;

				for (i = 0; i < seat_count; i++)
				{
					if (!(vehicle->unknown38e & (1 << i)))
					{
						empty++;
					}
				}
				if (empty > seat_count >> 1)
				{
					vector3f const *up = &vehicle->up;
					real dot = up->i * impulse->i + up->j * impulse->j + up->k * impulse->k;

					if (0.0f > dot)
					{
						vector3f into;

						into.i = up->i * dot;
						into.j = up->j * dot;
						into.k = up->k * dot;
						impulse->i = (impulse->i - into.i) * 0.45f + into.i;
						impulse->j = (impulse->j - into.j) * 0.45f + into.j;
						impulse->k = (impulse->k - into.k) * 0.45f + into.k;
					}
				}
			}
			break;
		}
		case 5:
			if (function_d1210(vehicle_index) > 0.0f)
			{
				real damping = 1.0f - (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle);

				impulse->i *= damping;
				impulse->j *= damping;
				impulse->k *= damping;
			}
			break;
		}
	}
}

void __stdcall function_a9120(long vehicle_index, long flip);
bool function_f47d0(long vehicle_index, long flip);
matrix3x3 *function_142eb0(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
extern real g_5476c4;
extern real g_5476c8;

/* turns a forward and an up vector in their own plane, by an angle's sine and cosine */
PRIVATE inline void vehicle_tilt(vector3f *forward, vector3f *up, real sine, real cosine)
{
	vector3f backward;

	vector3f_negate_ab(forward, &backward);
	forward->i = cosine * forward->i + sine * up->i;
	forward->j = cosine * forward->j + sine * up->j;
	forward->k = cosine * forward->k + sine * up->k;
	vehicle_turn_toward(&backward, sine, up, cosine);
}

/* the physics of type 5 vehicles (the flying ones): a flip the controls
   start, thrust toward the speed along the facing (faster diving, with
   boost), strafing, lift against gravity, and a torque that turns the
   vehicle toward its facing, pitched and banked into its turns */
// @retail 0xf4800
void __stdcall function_f4800(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	if (vehicle->unknown351 > vehicle_round(g_510c54->field_2_3 * g_4678b8))
	{
		long flip = function_f4360(vehicle_index);
		if (flip)
			function_f47d0(vehicle_index, flip);
	}

	matrix3x3 facing;
	matrix3x3 flip_orientation;
	bool flipping = function_f44a0(vehicle_index, &facing, state, &flip_orientation);
	vehicle->unknown351 = (byte)MIN(vehicle->unknown351 + 1, 0xfe);

	s_vehicle_hover_definition const *definition = (s_vehicle_hover_definition const *)VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	real pitch = (real)atan2(vehicle->forward.k, magnitude2d((vector2f const *)&vehicle->forward));
	real slope_scale = (0.0f > pitch ? 1.0f : -1.0f) * PIN(ABSOLUTE(pitch), 0.0f, 0.58904862f) * g_4678d8 * 1.6976527f + 1.0f;
	real scale = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4) ?
		((definition->boost_scale - 1.0f) * function_d1210(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale * slope_scale;

	vector3f linear_velocity;
	vector3f angular_velocity;
	function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
	vector3d_from_points3d((point3f const *)&g_51e9c4->vector, (point3f const *)&linear_velocity, &linear_velocity);

	vector3f target;
	real speed_target = vehicle->controls.speed * scale * slope_scale;
	target.i = forward->i * speed_target;
	target.j = forward->j * speed_target;
	target.k = forward->k * speed_target;

	real fraction;
	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4) && !flipping && !TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit3))
		fraction = 1.0f;
	else if (vehicle->controls.speed > 0.0f)
		fraction = 0.001f > ABSOLUTE(maximum_speed) ? 0.0f : vehicle->controls.speed / maximum_speed;
	else
		fraction = 0.001f > ABSOLUTE(definition->speed.minimum) ? 0.0f : -(vehicle->controls.speed / definition->speed.minimum);

	vector3f acceleration;
	function_f1380(&linear_velocity, &target, &acceleration, definition->speed.acceleration * fraction,
		definition->speed.deceleration * fraction, component_time_step());
	if (vehicle->controls.speed == 0.0f)
	{
		vector3f drift;
		vector3f_scale(&facing.left, dot3f(&facing.left, &linear_velocity), &drift);
		vector3d_from_points3d((point3f const *)&drift, (point3f const *)&linear_velocity, &drift);
		drift.k = 0.0f;
		if (function_30bf0(&drift) != 0.0f)
		{
			vector3f push;
			vector3f_scale(&drift, 0.0f - ABSOLUTE(definition->speed.deceleration) * g_4678d0, &push);
			vector3f_add(&acceleration, &push, &acceleration);
		}
	}
	if (0.0f >= vehicle->controls.speed)
	{
		vector3f next;
		vector3f_add(&acceleration, &linear_velocity, &next);
		for (long axis = 0; axis < 3; axis++)
		{
			bool slowing = 0.0f >= acceleration.n[axis];
			acceleration.n[axis] = (next.n[axis] >= 0.0f) == slowing ? acceleration.n[axis] : 0.0f - linear_velocity.n[axis];
		}
		acceleration.k = 0.0f;
	}

	bool rolling = function_f42f0(vehicle_index) && (vehicle->unknown350 == 1 || vehicle->unknown350 == 2);
	if (!TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4) || rolling)
	{
		real side_scale = rolling ? (1.0f - function_f4250(vehicle_index)) * g_4678cc * scale : 1.0f;
		real maximum = definition->speed.maximum * side_scale;
		real minimum = definition->speed.maximum * side_scale;
		real side_fraction;
		if (vehicle->controls.turn * side_scale > 0.0f)
			side_fraction = 0.001f > ABSOLUTE(maximum) ? 0.0f : vehicle->controls.turn * side_scale / maximum;
		else
			side_fraction = 0.001f > ABSOLUTE(minimum) ? 0.0f : -(vehicle->controls.turn * side_scale / minimum);

		vector3f side_target;
		vector3f_scale(&facing.left, vehicle->controls.turn * side_scale, &side_target);
		real side_speed = dot3f(&facing.left, &linear_velocity);
		vector3f side_velocity;
		vector3f_scale(&facing.left, side_speed, &side_velocity);
		vector3f side_acceleration;
		function_f1380(&side_velocity, &side_target, &side_acceleration, definition->slide.acceleration * side_fraction,
			(side_fraction * side_scale) * definition->slide.deceleration, component_time_step());
		vector3f lost;
		vector3f_scale(&facing.left, dot3f_kij(&facing.left, &acceleration) * side_fraction, &lost);
		vector3d_from_points3d((point3f const *)&lost, (point3f const *)&acceleration, &acceleration);
		vector3f_add(&side_acceleration, &acceleration, &acceleration);
		if (vehicle->controls.turn == 0.0f)
		{
			real limit = ABSOLUTE(side_speed);
			real clamped = PIN(g_4678d0 * definition->slide.deceleration, -limit, limit);
			vector3f push;
			vector3f_scale(&facing.left, 0.0f > side_speed ? clamped : -clamped, &push);
			vector3f_add(&push, &acceleration, &acceleration);
		}
	}

	real horizontal_speed = magnitude2d((vector2f const *)&linear_velocity);
	real lift = MAX(ABSOLUTE(vehicle->controls.speed), MAX(ABSOLUTE(vehicle->controls.turn), horizontal_speed)) - g_4678c8;
	lift = MIN(MAX(0.0f, lift), g_4678c4) / (g_4678c4 - g_4678c8);
	lift = PIN(lift, 0.0f, 1.0f);
	if (vehicle->controls.speed == 0.0f && !flipping)
		lift = lift * (1.0f - PIN(linear_velocity.k, 0.0f, 1.0f) * 0.2f);
	lift = PIN(lift, 0.0f, 1.0f);
	lift *= definition->lift;
	acceleration.k += lift * g_51e9c4->unknown0;

	vector3f force;
	vector3f_scale(&acceleration, state->unknown6c * vehicle->unknown25c, &force);

	real maximum_turn_rate = definition->maximum_turn_rate * 0.017453292f;
	real turn_rate = definition->maximum_turn_rate * 0.017453292f;
	matrix3x3 current;
	current.forward = vehicle->forward;
	cross3f_staged(&vehicle->up, &vehicle->forward, &current.left);
	current.up = vehicle->up;

	matrix3x3 desired;
	if (flipping)
	{
		desired = flip_orientation;
	}
	else
	{
		desired.forward = vehicle->local_velocity;
		vector3f_add_scaled(g_4687b0, &desired.forward, 0.0f - desired.forward.k, &desired.up);
		if (normalize3d(&desired.up) == 0.0f)
			desired.up = *g_4687a8;
	}
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->flags_134)->bit1) && !function_cc380(vehicle_index))
	{
		vehicle_tilt(&desired.forward, &desired.up, (real)sin(definition->unmanned_pitch), (real)cos(definition->unmanned_pitch));
	}
	if (!flipping || vehicle->unknown350 != 3)
	{
		real maximum_bank = definition->maximum_steering * 0.017453292f;
		real speed_ratio = 0.001f > definition->speed.maximum ? 0.0f : ABSOLUTE(vehicle->controls.speed) / definition->speed.maximum;
		real steering_ratio = 0.001f > maximum_bank ? 0.0f : vehicle->controls.steering_angle / maximum_bank;
		real steering = (real)fabs(steering_ratio);
		real slide_ratio = 0.001f > definition->slide.maximum ? 0.0f : vehicle->controls.turn / definition->slide.maximum;
		real band = ABSOLUTE(steering) * 2.0f;
		real drift = cross_product2d((vector2f const *)&desired.forward, (vector2f const *)&linear_velocity);
		if (0.001f > ABSOLUTE(drift))
			drift = 0.0f;
		else if (0.0f > drift)
			drift = MIN(drift + band, 0.0f) - band;
		else
			drift = MAX(0.0f, drift - band) + band;
		real turn_bank = MAX(speed_ratio, steering) / maximum_speed * drift * maximum_bank;
		real slide_bank = slide_ratio * maximum_bank * -0.7f;
		real bank;
		if (0.0f > slide_bank)
			bank = 0.0f > turn_bank ? MIN(turn_bank, slide_bank) : slide_bank + turn_bank;
		else
			bank = turn_bank >= 0.0f ? MAX(turn_bank, slide_bank) : slide_bank + turn_bank;
		vector3f side;
		cross3f(&desired.forward, &desired.up, &side);
		vehicle_turn_toward(&side, (real)(sin(bank)), &desired.up, (real)cos(bank));
	}
	cross3f_staged(&desired.up, &desired.forward, &desired.left);

	quaternionf rotation;
	vector3f axis;
	real angle;
	function_142b80(&current, &current);
	function_141f60(function_142eb0(&desired, &current, &flip_orientation), &rotation);
	axis = *(vector3f const *)&rotation;
	angle = (real)atan2(normalize3d(&axis), rotation.w) * 2.0f;
	if (angle > g_5476c4)
	{
		vector3f_negate_ab(&axis, &axis);
		angle = g_5476c8 - angle;
	}

	real rate = angle * turn_rate * 0.31830987f;
	vector3f spin;
	vector3f_scale(&axis, rate, &spin);
	vector3d_from_points3d((point3f const *)&vehicle->angular_velocity, (point3f const *)&spin, &spin);
	vector3f_scale(&spin, 1.0f / component_time_step(), &spin);

	matrix3x3 inertia;
	matrix3x3 orientation = state->matrix.rotation;
	function_142eb0(&orientation, (matrix3x3 const *)&state->unknown3c, &inertia);
	function_142eb0(&inertia, function_142b80(&orientation, &orientation), &inertia);

	vector3f torque;
	function_2477b1(&inertia, &spin, &torque);
	torque.i *= definition->unknown270 * vehicle->unknown25c;
	torque.j *= definition->unknown270 * vehicle->unknown25c;
	torque.k *= definition->unknown270 * vehicle->unknown25c;

	real spin_ratio = (real)(sqrt(length_sq3f(&vehicle->angular_velocity)) / maximum_turn_rate);
	real change;
	if (spin_ratio > vehicle->unknown374)
	{
		real remaining = 1.0f - vehicle->unknown374;
		change = PIN(remaining * remaining * 0.2f, 0.01f, 0.05f);
		change = MIN(spin_ratio - vehicle->unknown374, change);
	}
	else
	{
		change = -MAX(vehicle->unknown374 * vehicle->unknown374 * 0.05f, 0.005f);
		change = MAX(spin_ratio - vehicle->unknown374, change);
	}
	vehicle->unknown374 += change;
	for (long point = 0; point < state->definition->point_count; point++)
		state->points[point].unknown9c = vehicle->unknown25c;
	function_2056e0(vehicle_index, state, 0.0f, &force, &torque);
}

/* counts the vehicle's ticks off the ground (+0x34c), its ticks in contact
   with something (+0x34f), and, for type 5, its ticks in contact while
   upside down (+0x34b) */
// @retail 0xf6bd0
void __stdcall function_f6bd0(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real upside_down = *(short *)(definition + 0x1f0) == 5 ? -0.075f : 0.0f;
	bool touching = false;
	long i;

	if (vehicle->unknown34c < 0xff)
	{
		vehicle->unknown34c++;
	}
	for (i = 0; i < *(long *)(definition + 0x2e8); i++)
	{
		if (state->points[i].unknown80)
		{
			vehicle->unknown34c = 0;
			break;
		}
	}
	for (i = 0; i < *(long *)(definition + 0x2f0); i++)
	{
		if (state->contacts[i].unknown80)
		{
			touching = true;
			break;
		}
	}
	if ((vehicle->havok_component_index != NONE &&
		havok_component_get(vehicle->havok_component_index)->unknown88.size) || touching)
	{
		if (vehicle->unknown34f < 0xff)
		{
			vehicle->unknown34f++;
		}
		vehicle->unknown34c = 0;
		if (upside_down > vehicle->up.k)
		{
			if (vehicle->unknown34b < 0xff)
			{
				vehicle->unknown34b++;
			}
			return;
		}
	}
	else
	{
		vehicle->unknown34f = 0;
	}
	vehicle->unknown34b = 0;
}

/* the vehicle object type's definition as its callbacks see it: the table
   that takes their addresses (the type list after it ends with this type) */
struct s_vehicle_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

extern s_vehicle_type_definition_view g_467b40;

/* the empty callbacks retail's table holds (0x175f40, and 0x72c70's `ret 4`), and the
   object and unit type definitions the vehicle's type list starts with */
void function_175f40();
void __stdcall function_72c70(dword value);
struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;
struct s_unit_type_definition_view;
extern s_unit_type_definition_view g_4679b0;

s_vehicle_type_definition_view g_467b40 =
{
	"vehicle",
	'vehi',
	0x428,
	0x70,
	0x540078,
	{
		(void *)function_175f40, (void *)function_175f40, (void *)function_175f40, (void *)function_175f40,
		NULL, NULL, NULL, (void *)function_eeb80,
		(void *)vehicle_place, NULL, NULL, NULL,
		(void *)function_efde0, NULL, NULL, (void *)function_f6d10,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)function_f0f50,
		NULL, NULL, (void *)function_ee9b0, NULL,
		(void *)function_72c70
	},
	{ &g_4678e8, &g_4679b0, &g_467b40 }
};

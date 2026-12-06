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
#include "normalize3d.h"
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
struct s_vehicle
{
	long definition_index;
	dword object_flags;
	byte unknown008[0xc];
	long parent_object_index;
	byte unknown018[0x30 - 0x18];
	point3f center;
	byte unknown03c[0x70 - 0x3c];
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
	real speed;
	real turn;
	real steering_angle;
	real unknown360;
	real unknown364;
	real unknown368;
	real unknown36c;
	real unknown370;
	real unknown374;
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
point2f *g_468778 = (point2f *)&g_440b2c.forward;

/* a 2d vector made unit length, or the default when it's too short */
PRIVATE inline void vehicle_normalize2d(point2f *v, point2f const *fallback)
{
	real length = (real)sqrt(v->y * v->y + v->x * v->x);

	if (!(0.0001f > (real)fabs(length)))
	{
		real inverse = 1.0f / length;

		v->x = inverse * v->x;
		v->y = v->y * inverse;
		if (length != 0.0f)
			return;
	}
	*v = *fallback;
}

/* direct turn control: the input turned into the frame of the velocity,
   the angle it asks the vehicle to turn, and whether it's reversing */
// score 107 (was 116): earlier 218 before the reversing test had retail's `>=` NaN sense (b9N, 11-17); frame, length and layout
// retail's; left: SSE register colouring (the 1.0 constant in xmm2 against retail's xmm3, the normalized
// forward/heading in other registers) and the atan2 sums' x87 operand orders.
// (the velocity copy's eax/ecx and the blend rows are now retail's.)
// M3 lane 15 r138 (H2M_FAST; the colouring is the 1.0 web against the input rotation's throttle temporary: retail gives
// the temporary XMM2 and 1.0 XMM3, ours the reverse, and the entry schedule follows): the velocity normalize as `*=`
// 107 (same code); its y row as `velocity.y * inverse` 107 (same code); as two divisions by speed 107 (same code, one
// reciprocal); a `vector3f const *controls` local for both magnitude sites 239 (1133 B); the input.y row ahead of
// input.x in the interleave 117.
// MiniMax S (11-20): no new form, no lower score (107): the 1.0 constant takes XMM2 where retail takes XMM3 (retail loads it right after the first add of the entry magnitude), and every normalize's registers follow from that.
// MiniMax I (11-20): no new form, no lower score (107): the frame, the length and the layout are retail's and what is left is the colouring of the entry magnitude - this build loads the 1.0 constant into xmm2 where retail has xmm3 and adds the first two squares after the square root, and the difference cascades through the rest of the xmm allocation; the permutation search over the body found no lower form.
// MiniMax D (11-19): 107 (was 116): the velocity copy x first and the speed's squares accumulated make both retail's;
// MiniMax G (11-19): no new form, no lower score (116): what is left is the velocity copy's colouring (i in ECX where
// retail holds it in EAX, so both loads and the first store differ) and the entry magnitude's SSE order (the 1.0 in xmm2
// against retail's xmm3, and the first addss after the fsqrt); the entry magnitude written out flat measures 123, the
// two-term nested form 123, dot3f of the throttle vector 281 and the velocity copy x first 120, so the body stands.
// forward/heading in other registers), the blend rows' k copy (the one extra instruction) and store order, the
// velocity copy's eax/ecx and two x87 operand orders in the atan2 sums.
// MiniMax I (11-17): no new form, no lower score (218): the frame, the length and the layout are retail's and what is
// left is the velocity copy's colouring (ours holds the i component in ECX where retail holds it in EAX, so both loads
// and the first store differ), the entry magnitude's SSE order (retail adds the throttle's i and j squares before it
// computes the k square and keeps the 1.0 in xmm3 from there, ours computes the k square first and loads the 1.0 into
// xmm2 at the end) and the reversing compare's shape; the velocity copy written the other way round measures 222 and
// the speed's squares the other way round 222, so the body stands;
// MiniMax D (11-17): no new form, no lower score (126): the frame, the length and the layout are retail's and what is
// left is the register colouring and two x87 shapes - the velocity copy's i in ECX where retail has EAX, the 1.0
// constant in xmm2 against retail's xmm3 (retail adds the entry magnitude's first two squares before the square root)
// and the reversing compare's ja against retail's fxch and jb; the velocity copy the other way round (130), the blend
// rows' additions the other way round (126), the reversing test written as >= (218), the magnitude read from the
// vehicle's own fields (128) and the permuter's tries all score no lower.
// xmm2 against retail's xmm3, the normalized forward/heading in other registers), the velocity copy's eax/ecx, two
// x87 operand orders in the atan2 sums and the reversing compare's operand order (`fxch`, jb).
// MiniMax C (11-10): the score is 126 (was 126); the entry magnitude is added after the velocity copy where retail adds the two squares before the square root, so the 1.0 constant lands in xmm2 instead of xmm3 and the x87 operand order of the sums differs.
// MiniMax R (11-09): the input rotation before the forward copy with the entry magnitude after the velocity copy is 122 (four points, under the bar) and the permuter's thirty tries found no variant, so the original body is kept at 126.
// MiniMax R (11-06): no new form, no lower score (126); the frame agrees and only the SSE colouring and x87 operand orders of the note below are left.
// MiniMax R (11-09): the input rotation before the forward copy with the entry magnitude after the velocity copy is 122 (four points, under the bar) and the permuter's thirty tries found no variant, so the original body is kept at 126.
// MiniMax R (11-06): no new form, no lower score (126); the frame agrees and only the SSE colouring and x87 operand orders of the note below are left.
// Earlier: frame 0x20 versus 0x28, initial magnitude and vector homes differ.
// Entry magnitude/direction/shared-normalizer subsets 306/337/324/327/309/339/303
// restored; early magnitude observation needs a match. Existing turn approach 330.
// Shared byte writer 306, retained after plain confirmation; with turn approach/product terms 310/310.
// Round 77: the reversing bit written as bit 9 of the flags word (word_flags_set) 314: the writer is
// then retail's (`or/and byte ptr [esi+0x349]`, one exit each; ours split it into load/op/store), and
// only its position against the longer retail body moves the count. Restored on that count.
// Round 425: one velocity/direction workspace 321; one heading/blend workspace 307; both 322;
// complete 2D role names alone/with either/both 306/321/307/322; both with long reverse result 319.
// All original source restored; the 0x28 frame and entry magnitude remain unresolved.
// Lane 13 round 25: retail keeps the three-axis input magnitude squared from the entry to the end (its slot is
// read after the turn approach: the reversing bit needs it above 0.09, not dt) and recomputes it for the gear
// (length_sq3f at both, the flag test fixed) 312 at 1171 bytes; forward's 2D left vector as a point2f `left`, the
// angle's y the input's dot with it (retail's 0x28 frame and slot order) 312 (aligned 160 -> 119); then the shared
// normalizer taking its fallback (blend falls back to forward), the existing vehicle_approach with a rates pointer
// and the bit-9 flag writer (round 77's form, repeated because it only pays once the body has retail's length) 187
// at 1145; the magnitude before the velocity copy 216 (1144); with blend's left vector as a point2f `blend_left`
// 132; with the velocity copied y first 128; the fallback direction stored y first 130; both 126 (kept). On it:
// `fabs(...) >= 1.9198622f` (retail's fxch/jb) 218 at 1145; the atan2 terms or operands swapped 126 each;
// compile-only screens, none better: statement orders of the forward copy/input/normalize/left/heading (144),
// the normalizer's products as `*=`, either operand order or y first, magnitude term orders/groupings/dot3f.
// Also on 126: the velocity as one point2f copy 130; the entry magnitude written out 128.
// Lane 13 round 28: blend.x first with `velocity * inverse` and the fallback x first 128; the magnitude after the
// velocity copy with k's x term first and blend.x first 128; the normalizer as `*=` 126; the velocity and fallback
// copied x first 132 (300 compile-only statement-order combinations screened; their best three 128/128/130).
// Round 182 (the 1.0 constant still lands in xmm2 after the input magnitude's z term, retail's xmm3 before it):
// the normalizer returning the old length with each caller copying its fallback on 0 126 (identical); the
// normalizer forced inline 126 (identical); the input magnitude after the speed root 278; left/blend/blend_left
// declared at the top 126 (identical); one controls-vector pointer for both magnitudes 243.
// Round 103 (first difference: the velocity copy loads x into ECX, retail EAX; then the 1.0 constant): the
// velocity as an aggregate initializer `{ i, j }` 130; the short-speed fallback as `direction = velocity` 275
// (1159 bytes); forward, heading or the input vector as aggregate initializers 126 each (identical).
// Round 44 (lane 11): k written in both blend rows 126, k declared after blend 126, heading declared before forward
// 126 (all identical code); the input rotation before the forward copy 122; forward normalized before the input
// rotation 270 (1146 bytes). Retail loads the 1.0 constant between the entry magnitude's i/j add and its k
// product (XMM3; ours after the whole sum, XMM2), and writes blend.y before blend.x.
// Round 13 (lane 17), at 126: the velocity copied x first alone 130 (VC then loads y first and squares it first; the
// y-first copy loads x first, as retail, but into ECX); the short-speed arm written first (`if (0.0001f > ...)`)
// 134; `speed` declared with the top locals 126; the normalizer's y product written `inverse * v->y` 126; `left`
// written y first 126. Retail's normalizers keep the source operand order (x: inverse loaded, y: v->y loaded) where
// ours loads inverse for both.
// Round 253: Complete input capture with normalized-output staging, initial shared normalization and
// full-width reversing truth subsets 0-7: 507/507/576/576/508/508/575/575. All helper and
// target source restored; frame/velocity-copy, early 1.0 residence and later SSE colouring
// remain.
// F320: initial existing fallback normalizer, complete 2D role names and repeated steering-product
// name subsets 349/126/349/126/349/126/349; all with component direction copy 310. The normalizer
// forms grow to 1189/1170 bytes; neutral forms retain 1144. Original body/helper restored; initial
// velocity receivers and 1.0 SSE residence remain.
// M314: Existing squared-length helper with named squares/running sum/native input value/scalar
// inputs 126/144/331/138; each with library velocity copy 130/148/331/142. Complete original
// helper and target restored; early 1.0 residence and velocity-copy receivers remain.
// Round 370: Initial/helper reciprocal lifecycles and complete helper-output staging,
// subsets 1/2/4/3/5/6/7, then all with enclosing speed: 278/126/507/278/502/507/502/502.
// Complete staged graph with existing normalizer forced inline 348; original helper/body restored.
// Velocity receivers, early 1.0 residence and later SSE/x87 colouring remain.
// M329: Complete positive angular-admission channel, bool/byte/short/long, direct
// producer 189/189/188/190; complete if/else 189/189/188/190. Every consumer was
// complemented consistently. All regress; original reversing channel, helpers and body restored.
// M336: Existing 2D normalizer success states, bool/byte/short/long, admission-owned
// or initial-failure-owned: 126/126/126/126/126/126/126/126. Original helper restored;
// velocity-copy receivers, early 1.0 residence and later SIMD/x87 homes remain.
// P287: Complete input-product/angular-projection boundaries, subsets 1/2/4/3/5/6/7,
// then all with steering-time definition observation: 225/126/126/225/225/126/225/297.
// Original body restored; velocity receivers, early 1.0 and x87/SSE ranks remain.
// M338: Test-owned angular offset/gear/signed rate outcomes, subsets 1/2/4/3/5/6/7 and final flag arms:
// 211/195/126/224/211/195/224/234. Original body restored; velocity receivers and early 1.0/SSE/x87 homes
// remain. NOT kept: no gain; non-retail gear-store/length forms restored.
// F353: Existing shared 2D speed/helper magnitudes and paired angular dots, subsets 1-7; all with real
// vector workspaces 225/126/225/126/225/126/225/225.
// NOT kept: no gain; original full body/helpers restored.
// Y560: Complete weighted-forward blend products, row/staged scalar then row/staged
// vector, y/x then x/y publication: 126/126/131/131/210/126/211/131. NOT kept: no byte match;
// original coefficient/products and whole body restored; velocity/unity and SIMD/x87 homes remain.
// F355: Complete perpendicular and heading-blend point initializers, seven subsets, then the complete fallback copy:
// 126/126/126/126/126/126/126/277. NOT kept: no gain; original body restored.
// F358: Existing native then inline 2D normalizers at forward/heading/blend, each seven subsets plus explicit blend length:
// 340/325/344/393/403/388/456/456/126/126/126/126/126/126/126/126. NOT kept: no exact native expansion; original provider calls, fallback graph and full body restored.
// P301: Existing 2D normalizer output/fallback/both reference contracts, original
// and forced inline, then both with bulk fallback copy or float root: 126 each.
// Original helper, callers and complete body restored; velocity-copy receivers,
// early unity SIMD residence and later angular x87/SSE homes remain.
// M378: Complete forward/heading/both memcpy, velocity with forward/heading/both,
// then all and forward/heading memmove: 128/132/134/132/136/138/404/407. NOT kept: all regress;
// original complete scalar copies, helpers and body restored; entry velocity/unity homes remain.
// AC528: Initial speed acceptance/rejection in bool/byte/short/long
// 225/225/225/225/225/225/225/225. NOT kept: no exact match or eligible gain; original complete body restored.
// Velocity-copy receivers, early unity and SIMD/x87 homes remain. No retained candidate.
// P329: Reused speed/heading-weight/angle declarations, six orders then reciprocal scope/role names:
// 126/126/126/126/126/126/126/126. NOT kept: no byte match; original complete body restored.
// Velocity-copy receivers and unity SIMD/x87 homes remain.
// Y591: Scalar initial velocity/direction/paired perpendicular vectors, seven subsets,
// then all with velocity-role names: 153/126/240/233/249/240/249/249. NOT kept: no exact allocation
// repair; original complete vector workspaces, helper contracts and body restored.
// M382: Actual initial/helper x87 magnitude result storage and consistent float-root API, masks
// 1/2/4/3/5/6/7 then all without redundant root casts: 282/507/126/511/282/507/513/513.
// NOT kept: no precision match or early unity/home repair; original helper and complete body restored.
// M384: Actual reverse-angle/absolute-result/steering-angle return storage, real/double
// at producer or entry-declared: 126/126/126/126/126/126/126/126. NOT kept: no equality for
// result materialization; original full body restored; entry velocity/unity and angular homes remain.
// M388: Squared-norm inputs to sqrt, initial/helper real and double carriers:
// 225/128/126/126/225/225/128/309. NOT kept: no gain or precision equality; last form
// grows to 1150/1144. Original helper/body restored; velocity/unity and angular homes remain.
// Round 92 (lane 9), at 126: dead pointer locals 1-8 (diagnostic) 126 each (aligned 74: not numbering; the cause is
// the entry magnitude's schedule, retail adds i*i + j*j before squaring k and loads 1.0 into the freed XMM3); the
// velocity as a vector2f through magnitude2d 225; the input rotation before the forward copy 122; both 120 (under the
// gain bar); a local_velocity pointer for its four reads 126, with the rotation moved 122; on 120: the entry magnitude
// after the velocity copy 122, the local_velocity pointer 122.
// Round 68 (lane 13), at 126: the velocity copied x first with the speed's squares written y then x 130 (VC
// still loads y first, into ECX); the y-first copy with y then x squares 126; dot3f(controls, controls) at both
// magnitude sites 287 (1131 bytes: the two sites CSE); the blend rows as heading + forward * k 126; the blend
// weight's dot written forward x first 126 (identical). The 1.0 constant is held for the whole function (retail
// XMM3, ours XMM2); its register follows the entry schedule (retail adds i*i + j*j before squaring k).
// Round 95 (lane 9), at 126: a tick-length getter for dt 126 (identical); the input magnitude written out at both
// sites in 0xf1cd0's by-name order 321 (1102 bytes: VC CSEs the two sites), at the entry only 128, grouped
// t + (s + k) 313, k + (t + s) 303, (t + k) + s 321.
// P391: Absolute speed/helper magnitude results in real/double at their original roots,
// speed/helper/both then immutable both: 225/129/126/127/225/309/225/309. NOT kept:
// one-use results do not match; paired doubles grow to 1150/1144. Original helper and full
// body restored; entry velocity registers, early unity and later SSE/x87 homes remain.
// P400: Reciprocal arithmetic domains, initial/helper/both double receivers of real
// division 289/507/513; double numerator with real receivers 284/507/530; both double
// divisions/receivers 511; complete component division 126. NOT kept: no exact
// precision or unity-allocation repair; original helper and complete body restored.
// T78: Final retained-magnitude admission at its post-approach producer,
// bool/byte/short/long positive then complementary: 156/156/161/160/156/156/161/160.
// NOT kept: every one-use result regresses and grows to 1153..1157/1144. Original
// complete body restored; entry velocity/unity and later SSE/x87 homes remain.
// Round 101 (m3 lane 9, fast), at 126 (aligned 87, masked 23): the velocity as a planar aggregate copy
// (`velocity = *(point2f const *)&vehicle->local_velocity`) 130; that with the speed's squares written y then x 122
// (the copy is then retail's: x into EAX, y into ECX, x stored and squared first; four points, under the bar, not
// kept). On it: the entry magnitude after the speed 274 (1147 bytes), after the velocity copy 124; the magnitude as
// two statements (i and j squares, then `+=` the third), adjacent 128, around the copy and the speed 278/278 (the
// 1.0 load only moves ahead of both adds). The reversing test as `fabs(atan2(...)) >= 1.9198622f` gives retail's
// `fxch; fcompi; jb` (ours `!(... < c)` is `fcompi; ja`, which also differs from retail for a NaN angle) but is two
// bytes longer until the SSE homes agree: alone 218 at 1145 (masked 20), with the velocity form 214 at 1145
// (aligned 80, masked 20; a score rise, not kept). On that 214 form: the normalize helper's products as `*=` for
// y / for both / y through a named local / y statement first / both value-first / both inverse-first 214, 214,
// 214, 213, 214, 214 (same code: VC picks the product's destination itself); the direction as `velocity / speed`
// 214 (same code). Left: retail holds 1.0 in XMM3 (ours XMM2; it loads between the entry sum's two adds), keeps the
// normalized forward in XMM1/XMM0 where it was computed and multiplies it in place by the blend weight (ours moves
// it to XMM4/XMM7 and multiplies a copy of the weight), and loads each normalize's y into a register ahead of the
// divide.
// Round 180 (m3 lane 4, fast; aligned/masked = difflib counts with addresses / also stack offsets masked, 74/61 at
// 126; only 23 instructions differ once registers and offsets are masked too): the planar velocity copy with the
// speed's squares y first re-measured 122 (aligned 70, masked 57); with heading as a planar copy of the local
// velocity 128, forward as a planar copy of the vehicle's forward 124, both 130; with the reversing test as
// `fabs(...) >= 1.9198622f` 214 (1145 bytes, masked 55), that with the forward copy 222. Left: the entry magnitude's
// add order (retail adds i*i + j*j before squaring k, so 1.0 lands in XMM3), each normalize's y loaded ahead of the
// divide, and the blend rows stored y first. Also: both perpendicular x terms as a unary minus 126 (same code).
// Round 184 (m3 lane 4, fast; aligned/masked as difflib counts with addresses / also registers masked, 74/26 at 126):
// the controls read through a `vector3f controls` member over throttle/steering/unknown1b8 (no cast at either
// length_sq3f site) 126 (same code); re-measured: the planar velocity copy with y-first squares 122. A compile-only
// screen of vehicles.cpp (/O2 /Ob1 /arch:SSE /Gr, no /GL) reproduces our ef070 exactly but the entry convention, so 84
// statement-order/planar/compare/blend combinations ran there first: the x87 operand order of the angle's atan2 sums
// follows the order in which input and forward are first written, not the products' spelling, and retail's order
// comes from input.x, forward.x, input.y, forward.y written interleaved: in the build 120 (masked 22), with the planar
// copy 116 (both statement orders picked by score, not kept); that with `fabs(...) >= 1.9198622f` and blend.x
// written first 216 at 1145 bytes (aligned 59, masked 15: the best structure, LEAD); blend.x first alone 126
// (aligned 69), with the planar copy 122 (aligned 65); the interleave, planar copy and blend.x first 116 (aligned 61,
// masked 17). The normalizer's `*=`/operand spellings, the input products' operand order and the entry magnitude's
// placement give identical code in the screen. Left on the lead: the entry magnitude's schedule (retail adds i*i +
// j*j before squaring k, so 1.0 lands in XMM3), input.y's products (the interleave reorders them), each normalize's y
// loaded ahead of the divide, and the reversing atan2's first product (retail loads input.y first).
// Then on the interleave + planar copy (+ blend.x first, e6 116; + `>=` compare, e3 216): heading as a planar copy on
// e3 222 (1145 bytes); the reversing sum written from blend directly (`input.y * blend.x - blend.y * input.x`) with
// `>=` on e6 216 (1144 bytes, aligned 64); blend_left.y written first on e6 116 (same code); the entry magnitude
// after the direction block on e6 154; left computed just before the angle on e3 237 (1132 bytes).
// Round 154 (m3 lane 8, fast; compile-only screen of vehicles.cpp for the rest, positional/aligned/register-masked,
// base 117/75/14): the throttle and steering read once into named locals for the input rotation 277 (1136 bytes;
// screen aligned 85, masked 20); same code in the screen: the three normalizes as the existing normalize2d_fast with
// the caller's `== 0.0f` fallback test (0x1b0cd0's idiom with the same g_468778 default), dt passed straight to
// vehicle_approach. The entry magnitude written out changes only the order of its loads (screen aligned 77). The
// masked residue is still the entry schedule (1.0 in xmm2), each normalize's y loaded ahead of the divide in retail,
// and the reversing compare (retail's `>=` NaN sense). Later the same round: round 184's e6 (interleave, planar copy
// with y-first squares, blend.x first) with the normalizer's y product written first 115 (aligned 61, masked 13; a
// lead made of statement orders, not kept), with the `>=` reversing test too 215 (1145 bytes, masked 11). A byte
// walk of that 1145-byte form (reduced image against retail) puts the extra byte in the heading normalize (ours
// copies the inverse into another register; retail loads y first), not in an addressing fold. Compile-only: the
// normalizer reading x and y once into locals changes the whole function (936 bytes).
// M3 lane 1 r100 (fast, 0xef4f0 still matched): 1..8 unused long locals at entry 126 each (same code); the normalizer with
// separate source and destination pointers 126 (same code), with its y row written before its x row 125 (the forward rows swap
// registers, nothing else), both together 125; its components through a real array 126 (same code); both rows value-first 126,
// the length as x*x + y*y 126, both rows as divisions by the length 126 (VC makes the reciprocal itself), the y component read
// into a local ahead of the reciprocal 126 (same code each). Reading: integer scratch registers are handed out in turn (EAX,
// ECX, EDX skipping busy ones); retail's velocity copy is one step off ours and agrees again at the forward copy, which is the
// entry magnitude's pointer evaluated after the copy (the 124 order above) rather than before it. On the SSE side retail colours
// the vector components first (forward and blend in XMM0/XMM1), then the two-use scalars (reciprocal and blend weight XMM2,
// 1.0 XMM3); ours colours the scalars first (reciprocal XMM0, 1.0 XMM2, forward XMM4/XMM7, heading XMM3/XMM5). The 1.0 load's
// place, each normalize's y loaded ahead of the divide and `forward * k` against `k * forward` all follow from that order.
// Round 121 (m3 lane 9, fast), at 126: every 2-D work vector typed vector2f (i/j members) with a vector2f normalize 126
// (same code); the gear written only when there is input (`if (length_sq3f(...) != 0.0f) vehicle->gear = !reversing;`)
// 195 (1133 bytes); `angle += offset` 126 (same code).
// MiniMax S (11-14): no new form, no lower score (126): the frame, the length and the layout are retail's, and what is
// left is register colouring alone (the velocity copy's i in ECX where retail has EAX, the 1.0 constant in xmm2 against
// retail's xmm3, the throttle load in xmm3 against xmm2, and the two normalise blocks). The velocity copy written x
// first gives retail's registers but stores and squares y first (130), the copy as two scalar locals moves the stack
// homes (153), and the permuter's 25 tries found only 125 with a volatile cast, a constant local and reordered
// statements, none of which the rules allow, so the body stands.
// MiniMax B (11-13): no new form, no lower score (126): the velocity copy still takes x in ECX and y in EAX where retail takes
// x in EAX and y in ECX, the entry magnitude's schedule (retail adds i*i + j*j before squaring k, so its 1.0 lands in XMM3) and
// the reversing atan2's operand order remain; the known leads (the planar velocity copy with y-first squares 122, the blend rows
// written x first) are statement orders or under the eight-point bar.
// MiniMax G (11-12): no new form, no lower score (126): nothing new this round; the SSE register colouring of the 1.0 constant
// and the remaining homes remain.
// MiniMax G (11-12): no new form, no lower score (126): the frame, the length and the layout are retail's; left are
// the SSE register colouring (the 1.0 constant) and the remaining homes.
// MiniMax G (11-20): no new form, no lower score (107): the frame, the length and the layout are retail's and what is left is the entry magnitude's colouring - this build loads the 1.0 constant into xmm2 where retail has xmm3 and adds the first two squares after the square root instead of before it, and that difference cascades through the rest of the xmm allocation; the normalized components' product orders and the permutation search found no lower form.
// MiniMax H (11-11): no new form, no lower score (126); the velocity copied as a planar aggregate with the speed's
// squares written y then x 122 (four points, under the bar) and the y-first squares alone 126 (same code), so the
// original body is kept; the 1.0 constant still lands in xmm2 instead of xmm3. Later in the same round: the velocity
// copied x first 130 and the input magnitude computed after the speed 166 (the magnitude has to come first), so the
// body's order stays.
// M3 lane 7 r163 (fast with 0xef4f0, which stays matched): the velocity copied x first with the entry magnitude after
// the copy 132, with the speed's squares y first 132; one `controls` pointer for both magnitude sites 243 (1133 bytes,
// the entry convention changes); the gear test from the entry magnitude (no recompute) 256 (1090); 1-7 unused locals
// inside vehicle_normalize2d 126 each (diagnostic: the normalizes' y operand order does not move); the turn bound as
// `steer * (0.0f > steer ? rates[1] : rates[0])` 126 (same code).
// P530: Existing 2D normalizer returns success/failure in bool/byte/short/long,
// with all three callers owning their fallback copies: 126/126/126/126/126/126/126/126.
// NOT kept: no native velocity/unity repair; original helper, three calls and complete body restored.
// b9N (11-17) walk against retail, fast build on r840: every field offset, jcc sense, constant (readf: 1.0, 0.0001,
// 1.9198622, +-pi, +-pi/4, 4/pi, 0.09), callee argument and stack home agrees with retail (0xef070..0xef4dc); the
// sums' trees are retail's (entry magnitude (t*t + s*s) + z*z; gear recompute at 0xef3bb) and both atan2 sums carry
// the same operands (0xef331..0xef353, 0xef36d..0xef391; only the product load order differs). One behaviour
// difference, fixed: retail's reversing flag is `fabs(atan2(..)) >= 1.9198622f` (0xef355 fabs, 0xef35d fxch, 0xef35f
// fcompi, 0xef363 jb skips the flag for an unordered angle); the old `!(... < 1.9198622f)` compiled `fcompi; ja`,
// which sets the flag for a NaN angle. That raises 126 to 218 in the fast build (1145 bytes: the one extra
// instruction is the blend rows' k copy, `movaps`, where retail 0xef2ae/0xef2c4 multiplies forward in place; retail
// stores blend.y at 0xef2b6 before blend.x at 0xef2cc, ours x first; the rest is positional). Blend rows as
// k * forward, as heading + forward * k, x first, and k's dot sum x first: each 218. 0xef4f0, 0xeec90, 0x2053c0,
// 0x2054b0 stay MATCH. Retail's two `0.0f - v` negations, left.x (subss at 0xef22f from the zero register 0xef228)
// and blend_left.x (x87 fchs at 0xef32f), compile the same from `0.0f - v`.
// Round 611: initial velocity reused for heading 255, blend 256, both 255; in-place
// direction with heading reuse 153, with heading and blend reuse 255. Whole blend
// assignment 282, whole heading reload 289, separate velocity scopes 218.
// In-place direction alone 116 at retail length with the original slots, kept.
// Shared direction/heading renamed or declared after forward 153/153.
// NOT kept: the shared direction/heading swaps the velocity and forward slots.
// Velocity-copy registers, early unity and the normalizer/angle registers still differ.
// Round 563. Velocity-copy registers and the early unity load still differ. point setter for velocity copy
// 239; point setter for in-place velocity scale 235; point setter for forward copy 118; point setter for
// heading copy 122; point setter for input rotation 120; point setter for both perpendiculars 116; point
// setter for heading blend 218; point setter for all three vehicle vector copies 247.
// N405: Speed scope, initial-velocity scope, heading scope, nested speed scope,
// work points declared at first store, separate producer scopes and reversing
// scope all score 116. Tag lookup after the first velocity copy scores 141.
// NOT kept: none recovers the first velocity-copy receivers or early unity.
// Selective vector2f velocity, input and perpendiculars, alone, paired and together 116 each;
// indexed velocity 116; existing in-place initial normalizer 131. NOT kept: velocity-copy
// registers and the late unity load persist.
// Round 636: velocity receivers and early unity still differ. Entry dot 281; successive entry squares 120;
// named planar and third-axis terms 222; entry throttle, steering or both shared with rotation 277/276/286;
// component-array squares 218; successive squares at both observations 325.
// M3 lane 16 r143 (fast with 0xef4f0): the velocity copy's EAX/ECX follow the copy's evaluation order and the speed's
// x87 order follows the definitions in reverse, so no plain form gives both: the copy as a brace initialiser 120 (i in
// EAX, j in ECX as retail, but y stored and squared first), at the top 122; the planar aggregate copy 120 (the same);
// x first with the speed accumulated (`s = x*x; s += y*y;`) 219 (1145 B: the copy and the speed are then retail's
// instruction for instruction, but the blend gains the k copy), with the planar copy 219, with the velocity normalize y
// first 223; on it the blend rows x first 117 (1144 B), k's dot x first 219, both 117; the entry magnitude written out
// 118; the entry magnitude after the copy 116 (same code). LEAD (statement orders and an accumulated sum, so not kept):
// the x-first or planar copy with the accumulated speed, blend rows x first and the input rows interleaved with the
// forward copy (input.x, forward.x, input.y, forward.y) 107 (1144 B; main's body with only the interleave 108, forward
// first in the interleave 115, without blend x first 217). On the 107 form: k's dot x first 107 (same code), the entry
// magnitude after the copy 109, heading as a planar copy 113, dt or dt and the bound folded into the call 107 (same),
// 1 unused local 107 and 2-24 (long or real) 217. Left on it: the 1.0 constant takes XMM2 where retail takes XMM3 (so
// retail can load it right after the first add of the entry magnitude), and every normalize's registers follow.
// Raw length with branch-owned direction 318, with copy at normalization 306;
// scalar raw pair with branch-owned direction 239; immutable raw pair with branch-owned direction 284;
// ordered absolute-speed predicate 135; three-component norm with zero vertical input 218;
// scalar raw pair with fallback arm first 242; immutable raw pair before control magnitude 284.
// NOT kept: The velocity receivers and early unity placement remain displaced.
// Initial-only and independent two-site input snapshots: named component stores 133/135,
// shared vector setter 137/139, library vector copy 303/333. Named field references at
// the initial observation or both 221/320. The copy receivers and early unity still differ.
// M3 lane 5 r218 (fast with 0xef4f0, which stays MATCH; control 107, aligned 67, registers masked 25): the reversing sum
// on blend itself with the negation written in the sum (no blend_left local) 107 (same code); the angle computed ahead of
// the reversing test 219; the reversing angle in a named local tested afterwards 107 (same code); the three controls
// copied into a vector local for the entry magnitude 299 (1145 bytes); the blend weight written out in both rows from a
// named alignment dot 112; dt folded into the approach call 107 (same code). Diagnostics (reverted), redundant pairs
// around a float operation, one / two / three pairs: the first speed square 229 / 110 / 108; the input.x row, the
// normalizer's reciprocal, the blend weight 107 each (same code), so this function's operand orders do not follow the
// pair count. Listing: at the gear site both builds add the first two squares before the third product; at the entry
// retail does too and loads 1.0 into the first square's freed XMM3, ours finishes all three products first and loads 1.0
// into XMM2; each normalize's y row is `y * inverse` with y loaded first in retail, ours multiplies the dying inverse by
// the stored y; the reversing sum's first product is input.y * blend.x in retail (the negated blend.y waits on the x87
// stack and takes an fxch), ours multiplies the negated value first.
// Shared scale-based planar normalizer for forward, heading, blend, forward/heading, forward/blend,
// heading/blend, or all three, 107 each. All three with shared scale for the initial velocity, 107.
// NOT kept: the XMM3 square and x87 sum still diverge at +0x69 and unity still loads into XMM2.
// Round 454: first +0x69 interleaves the x87 speed sum and first SSE input square differently. Shared planar dot
// in entry, gear or both 285/187/305; entry dot finished after speed root 107; explicit planar partial or running
// magnitude finished after root 280/280; running magnitude finished before root 112; planar input snapshot 118.
// Unity still occupies XMM2 instead of XMM3. Body restored.
// Round 629: The early SSE sum and unity register still differ.
// control norm between the two velocity copies 227.
// control norm after the first speed square 109.
// control norm before the speed root 109.
// first square before the second velocity copy 107.
// first square before the control norm and second copy 227.
// named velocity squares after control norm 118.
// named velocity squares around control norm 118.
// named velocity squares before control norm 118.
// NOT kept: every form ties or raises the score.
// Round 463. Captured controls in steering/lift/throttle order, then computed the full sum, paired sum
// after the velocity stores, paired sum after the first velocity product, or finished after the root
// 221/222/222/282. Component-order capture with the same producer placements 118/120/120/249.
// The frame stays 0x28. Unity still loads into XMM2 after the third square.
// The frame and velocity-copy registers agree. The entry SSE and x87 scheduling still differ.
// One forward/heading fallback pointer, acquired at the first normalization, before the second forward
// component, before the second input component, at the start of the forward copy, before input rotation,
// after speed root, before speed root, or before the velocity copy: 111/122/118/118/118/278/133/141.
// NOT kept: the earliest form moves the first difference earlier; the others keep +0x69 and raise the score.
// Typed control-vector member at entry, gear, rotation and their combinations
// 107 each; a reference shared across the observation sites 241.
// NOT kept: direct membership leaves the unity register unchanged, and the
// reference shortens the body to 1133 bytes.
// Complete rotation product locals, mutable/const/along-first/transverse-first 116 each. In-place
// row accumulation 228, aggregate input after the forward copy 217, all products staged 116,
// and row products with named angle projections 116. NOT kept: early SSE and x87 scheduling still differs.
// Interleaved running control and speed sums with four two-product schedules: third control square
// before the root 231 each, after the root 280 each. NOT kept: the 0x28 frame remains, the first
// SSE difference moves earlier to +0x50 and the schedule still diverges.
// Explicit double CRT boundary at root/reversing arc/root plus reversing arc/steering arc/
// root plus steering arc/both arcs/all three: 109/107/109/107/109/107/109.
// Explicit float CRT calls for the root, arcs and absolute values: 109.
// NOT kept: the independent SSE square and x87 sum still diverge at +0x69.
// Shared planar dot directly at the speed root or through a named squared speed,
// with either heading alignment form, 112 each. Squared speed before the input
// magnitude 114 each. Input magnitude after the speed root 142 each.
// All move the first difference back to the velocity loads at +0x2e.
// The first SSE square still follows the x87 sum and unity still takes XMM2. Separate scalar/point outputs:
// scaled arm first 219/219, raw arm first 225/225, raw initializer 301/301, component selection 171/171.
// NOT kept: each form increases the score and length.
// The early SSE planar sum and unity register still differ.
// shared planar magnitude 112; typed planar magnitude 112.
// fast planar normalizer 222; shared axial dots 107.
// shared lateral dots 107; shared axial and lateral dots 107.
// shared planar crosses 243; shared cross and dot pairs 243.
// NOT kept: the dot forms tie. The cross forms change the frame and shorten the function.
// GA2 (fast with 0xef4f0/0x2053c0 MATCH, control 107, aligned 115, masked 31): single-exit normalize2d returning real
// with point2f_scale on all 4 sites 222 (1145 B, masked 24: matches movaps/faddp and reversing atan2 fxch), on 3 sites
// 107 (value-first scale 107); perp+add_scaled helpers 111; in-place y-first blend 217 (1145 B, aligned 112, masked 28);
// reversing atan2 unary-neg/x-first 107, ix*bx 107, angle_between helper 107; accumulated entry length_sq3f 110;
// xx+yy normalize with y-first blend 217 (aligned 112, masked 28); explicit forward normalize else 218; forward declared
// first 107; xy normalize + rotate_2d helper 281; left after heading 129; blend helper 217; diag #pragma optimize("t") 107.
// NOT kept: 1.0f stays in XMM2 (retail XMM3) and forward.y/x in XMM7/XMM4 (retail XMM0/XMM1) across all forms.
// The SSE planar sum and unity still differ at +0x69. Steering/reversing/both perpendiculars
// as one subtracted scalar 245/107/152, steering scalar at its angle 239; initialized steering/
// reversing/both points 107/107/107, both projections using the components at their use 238.
// NOT kept: the initialized points tie and omitting the steering copy changes the frame.
// The ordered magnitude decision at the sample, after the velocity copy, after the root
// or after normalization 296/297/290/279. Conditional reversing arm, magnitude first,
// conditional magnitude arm or both tests evaluated 112/116/127/124.
// NOT kept: all raise the score. The unity register and entry interleave still differ.
// Direct nonnegative speed comparison with complemented/explicit unordered test:
// accumulated square 247/288, direct root 282/293, named products 256/297,
// shared planar magnitude 252/293. NOT kept: every form raises the score.
// The early SSE sum and unity register still differ.
// The initial SSE square and x87 sum still trade order. Whole forward copy,
// component copy, direct weighted pair, and weighted initializer followed by
// translation score 338/112/112/112. Const weighted point, weighted scalars,
// weighted point with component stores, and a heading destination copy score
// 218/217/218/283. NOT kept: the best forms still diverge at +0x69 and score higher.
// Unity still needs XMM3 at the first control sum. First velocity through the shared normalizer with its own
// fallback: saved length test 570, early fallback 315, fallback alternative 315, combined short or zero guard
// 317, staged normalized pair 570, saved fallback decision 222, named raw coordinates 570, short-input guard
// alone 302. NOT kept: the helper forms disturb the entry and move away from the 1144-byte extent.
// The opening SSE square still follows the x87 addition and the unity register differs. Initial planar
// normalizer with its own input as fallback 222, reuse for heading 242, for blend 147, and for both 139.
// The aggregate velocity copy gives 222/242/147/139. NOT kept: the common normalizer raises the score.
// The opening SSE and x87 interleave and XMM3 unity still differ. A branch or ternary
// selecting reciprocal or identity scores 285/291 in place, 308/304 with a pair,
// 284/288 with scalar inputs, and 284/288 with both scalar products before the stores.
// NOT kept: the scores rise, and retail skips scaling in the low-speed path.
// M3 lane GB round 13 (38 trials: 35 real + 3 diag, fast with 0xef4f0/0x2053c0 both MATCH; control 107 at 1144 B,
// al=67, mk=23, 1.0f in XMM2): vehicle_add_scaled2d(&heading, &forward, k, &blend) 217 (1145 B, mk=20: fixes the
// reversing atan2 fxch and leaves 0 masked diffs across the last 159 instructions; b*s+a / y-first / norm_local_y /
// dot_x_first / norm_ret_real_3 all 217, mk=20; with y*=inv;x*=inv 216, mk=20; + norm_ret_real_4 222, + flat_mag 222,
// + no blend_left 107, mk=23); heading reused as blend (x-first/y-first/+=) 233 (1145 B, mk=20); blend=forward in-place
// 338/324; scale_temp+add / scale2d+add2d 218 (mk=20); vehicle_normalize2d y*=inv;x*=inv 106 (1144 B, mk=23, -1 under
// bar); normalize_vector2d returning real on 3/4 sites 107/222; full 2D helper suite 111; norm local y / x,y 107;
// reversing atan2 operand/addend swaps and unary neg 107; non-interleaved input/forward 109/117; top declaration orders
// 107; inline heading+forward*k 107; diag 1..3 dead real locals 107 each. 1.0f stays in XMM2 (retail XMM3, with
// forward.y/x in XMM0/XMM1) across every trial. Body unchanged.
// The early control sum still crosses the speed root and unity takes XMM2.
// Start with one square at entry or after velocity capture and finish at the
// normalization or rotation join: 141/142/141/142. Start with the planar sum
// at those sites: 253/254/253/254. NOT kept: all move the difference to +0x50.
// M3 lane 13 r161 (fast, control 107): the three normalizes through the existing normalize2d_fast with the caller's
// `== 0.0f` fallback (forward/heading/blend as vector2f) 260 (1124 B: the zero test after scaling is threaded away);
// `left` computed just ahead of blend_left 158; the heading copy ahead of the forward normalize 130 (1149 B); dt read
// at entry 286; the normalizer taking references 107 (same code). Reading: the allocator ranks the 1.0 constant (73)
// just above heading.x (68); a forced-ranking search with 1.0 below heading.x gives 1.0 XMM3 and 94, but the entry
// schedule and each normalize's product sides remain (retail ranks y above the reciprocal and x below it, so y is
// loaded ahead of the divide; ours ranks the reciprocal above both). Diagnostics, reverted: a pointer to y, y read
// into a local after the reciprocal, k declared at the top: 107 each (same code; copies propagate and the ranks
// follow first assignment).
// M3 lane 1 r176 (fast, control 107): the four atan2 dot products through the existing dot_product2d
// (vector2f_products.h), side vector first 107, input first 107 (same code); the blend weight's dot through it 107
// (same code); both numerators through the existing cross_product2d (no side vectors) 243 (1128 B), the reversing one
// only 217. The entry sum still adds the k square before i + j, so 1.0 takes XMM2.
// M3 lane 7 r238 (fast with 0xef4f0 MATCH; retail adds the i and j squares ahead of the speed's root, which frees
// XMM3 for 1.0, so the schedule follows the 1.0 register): `left` with its y member set first 111; `blend_left` y
// first 107; the blend weight's dot with the x term first 107; the turn rate passed straight to the approach (no `dt`
// local) 107; the input rows with the velocity operand first in each product 107 (each the same code or the same
// colouring).
// M3 lane 5 r261 (H2M_FAST with 0xef4f0 MATCH; control 107, aligned 58, registers masked 13). Reading of the product
// sides (the reassociation's operand ranks; a product's higher-ranked leaf is the one copied or loaded into the
// destination): a local vector's members rank by the order of their first reference in the body (velocity.x, velocity.y,
// the velocity reciprocal, input.x, forward.x, input.y, forward.y, ... heading.x, heading.y, k, blend.x), the normalize
// helper's own length and reciprocal rank above every body symbol, and blend.y is a late temporary just below them. So
// each helper expansion multiplies `reciprocal * x` and `reciprocal * y` (ours); retail's three expansions have
// `reciprocal * x` but `y * reciprocal` (y loaded ahead of the divide and kept as the new component), which needs the
// expansion's reciprocal ranked between its vector's x and y, while the in-function velocity normalize has both rows
// reciprocal-first in both builds. Probes of the helper (operand ranks read without a build of the tree; none moves a
// rank): y through a reference local declared after the reciprocal, y as `(&v->x)[1]`, the rows through a walked
// component pointer, the length written x first, the helper taking `real *` components, a pointer local for the
// vector at the call; the y row as a division by the length (its operand becomes a later temporary, still second).
// One reciprocal symbol for the velocity normalize and all three expansions (a function-level local passed to the
// helper by reference) ranks below every member, so all rows turn member-first: 205 at 1144 B (aligned 63, masked 12;
// y is then loaded ahead of the divide as retail, but x too); the same through a statement macro with a
// function-level reciprocal 361 (1206 B); the reference-local y 107 (same code).
// M3 lane 3 r328 (H2M_FAST with 0xef4f0 and 0x2053c0, both MATCH; control 107). Allocator reading: the 1.0 constant
// ranks 73 (36 of it in the blend normalize's block, where the divide reuses it as the reciprocal) against the
// normalised heading x at 68; a forced-ranking search with the 1.0 at 67 gives 94 (1.0 in XMM3, the entry schedule
// retail's but for one faddp). Rank reading of the helper rows: the members number 15/19 (forward), 25/27 (heading)
// and 30/160 (blend) against the helper's reciprocals 176/180/184, so every row is reciprocal-first, where retail's y
// rows need y above the reciprocal. Forms: the helper's y row first 106; its members read into its own locals first
// 512 (929 B: the helper is no longer expanded); scaled into a local point and copied back 512 (929 B); the fallback
// copied member by member 262 (1120 B); the speed root as one expression 114. Diagnostic (a cast, reverted): the rows
// through a real array view of the point 107 (same code).
// coldspear (12-02) walk against retail, fast build on r1131: 107, unchanged; no behaviour difference found. Walked
// against retail: the entry sum at 0xef0d9-0xef0fb (the three control squares), the speed root and the 0.0001 test
// (0xef115 skips the scaling when 0.0001 > |speed|), input.x/input.y at 0xef157-0xef17a, the three normalizes (the
// `jp` at 0xef1f1, 0xef27a and 0xef318 follows `test ah, 0x44`: a NaN length keeps the scaled vector, an exact zero
// takes the fallback copy at 0xef1f3, as vehicle_normalize2d), the two atan2 arcs and the 1.9198622 test (0xef357),
// the gear store (0xef3f4-0xef40d: the byte at +0x38b is kept when the controls are zero, else !reversing), the
// +-0.785398 clamp and 1.2732395 scale (0xef41b-0xef43c), the rate pick (0xef44a-0xef456), the approach, and the
// 0.09 test (0xef4bd). Constants, offsets, widths, comparison senses and branch shapes all agree. What is left is the
// same schedule difference as above: at the entry retail adds i*i and j*j (0xef0e6) before the speed's fsqrt
// (0xef0ea) and loads 1.0 into XMM3 (0xef0ec); ours adds them after the fsqrt and 1.0 takes XMM2. Tried this lane:
// the gear read (`: vehicle->gear`) through a one-use char accessor, the inline-symbol lever that matched 0xef870,
// 107 (same code); reverted.
// coldspear (12-02, second pass) entry-schedule variants on r1131 (fast with 0xef4f0 and 0x2053c0 MATCH; base 107, none
// better, all restored; accessors and helpers below are one-use file-local inlines): the speed squared and root through
// a vector2f length helper (length_sq2f's spelling) 112, through a two-real components helper 114, through a square
// accessor 114; the entry sum as a planar helper plus k*k 109, as a three-real by-value helper (inline or forceinline)
// 228, as three square-accessor calls 230, with a components helper 230; both the speed and the entry through the
// helpers 114/235/235; the entry through a staged `r = i*i; r += j*j; r += k*k` helper at both sites 112; the planar
// partial at the top with k*k added after the velocity copy 112, after the first speed square 112, after the root 280
// (1147 B); the entry sum after the root 277 (1147 B); the entry between the velocity copy and the squares 109; the
// controls in locals at the top 118; two locals with k*k after the root 249; steering first in the sum 109; one-use
// accessors at throttle 110, steering 111, lift 109, lift at the gear site too 119; the velocity copy through an
// i or j accessor 107 each (same code); the speed through a vector3f planar-speed accessor 308 (1133 B); the speed
// squares y first 115; the speed root ahead of the velocity copy 300; a function-level `real const unity = 1.0f` for
// the velocity normalize 107 (same code). Reading: the staged and planar forms move the first difference to +0x50 and
// swap which of steering and lift loads into XMM1/XMM2 (retail: steering XMM2, lift XMM1); the plain length_sq3f form
// keeps retail's loads and is the only one at 107, so it stays. Retail's i*i + j*j before the fsqrt with 1.0 loaded
// next (0xef0e6-0xef0ec) was not reached by any spelling of the sum, the helpers or the accessor lever.
// coldspear (12-03) helper and type walk, fast build on r1202: 107 (unchanged), nothing kept. No helper body to take:
// normalize2d_fast (include/unknown_11cc90.h) has no `!= 0` fallback exit (retail copies the default at 0xef1f3,
// 0xef27c and 0xef31a), and the file's vehicle_normalize2d already serves all three normalizes; length_sq3f was
// measured above.
// Type forms, all 107 with the same code: the definition's +0x220 and +0x22c as members of a file-local view (steering
// scale and turn_rates[4], the array passed on as `real const *`), and throttle, steering and lift as a vector3f
// `controls` union member (read through controls.i and controls.j, and passed to length_sq3f without the cast). The
// definition reads were never part of the gap (0xef413 and 0xef44f already agree). What differs is the colouring of
// the 1.0 constant (retail XMM3, loaded at 0xef0ec between the fsqrt and the z*z product; ours XMM2 after it) and the
// entry's x87/SSE interleave.
// M3 lane GA r68 (21 compiled fast trials across b1/b2 on 107 with 0xef4f0, 0xeec90, 0x2053c0, 0x2054b0 MATCH; body
// unchanged): typing all seven 2D locals as union `vector2f` 107 (y-first 106, + `vector2f_scale`/`dot_product2d` 107);
// `point2f_scale` inside `vehicle_normalize2d` 107 (y-first 106, returning `real` 107), `else`-structured normalizer 314
// (1152 B), `__forceinline` normalizer 107, `/= length` inside normalizer 107 (y-first 106, all four normalizes 107),
// `point2f_dot` + y-first scale 106; `point2f_perp` 111; `point2f_add_scaled` (x-first or y-first) and `blend.y` before
// `blend.x` 217 each (1145 B, mk 32->28, recovers retail's `fxch st(1)` in reversing `atan2`); clean lexical rename, named
// `dot`, named `atan2` args, and `x`-first reversing `atan2` 107 each (same code); `forward` copy before `input` 117.
// Across all 21 forms `forward.y` stays in XMM7 (retail XMM0, preloaded before `divss`) and `1.0f` in XMM2 (retail XMM3).
// M3 lane 16 r235 (fast screen with 0xef4f0 and 0x2053c0, both MATCH each run; control 107): the normalize helper
// with its reciprocal declared ahead of the length 107 (same code), and with its y row first 106; the reciprocal
// written to a caller local through a pointer parameter, each local declared between its vector's x and y copies,
// 217 (1145 B), the same with the three locals declared at the top 217 (so the local numbers at the call, not at its
// declaration, and every row stays reciprocal-first); the helper's parameters in (fallback, vector) order 107. The
// 1.0 web (73) still ranks above the normalised heading x (68).
// M3 lane 1 r211 (fast screen with 0xef4f0 and 0x2053c0, both MATCH each run; control 107): `k` started at 1.0f and
// reduced by the heading/forward dot (`k -= ...`) 107 (same code); the speed root over one squared-sum expression (no
// speed_squared statements) 114; the entry normalize's rows y first 114; the input magnitude after the velocity copy
// with the speed squares y first 114; the final flag's magnitude test held in a named bool 137 (1153 B). Body
// unchanged.
// M3 lane 16 r237 (fast screen with 0xef4f0 and 0x2053c0, both MATCH each run; control 107): the speed root, the
// normalize helper's root or both as `sqrtf(...)` 107 (same code: these blocks are shorter than a scheduler window);
// the helper taking the two component pointers (x, y) with a member-wise fallback 265 (1120 B); the blend rows as
// `heading + forward * k` 107 (same code); forward, heading and blend typed as the shared 2d vector type, with the
// helper's length through the existing magnitude2d 107 (same code); the helper's length summed x first 107 (same
// code). Reading of the scheduler's entry block: retail's i and j control squares add before the speed's fsqrt
// because the 1.0 constant takes XMM3 there and waits only for that add; here 1.0 takes XMM2 and waits for the k
// square, so the order follows the 1.0 colouring. A forced-ranking search (8 decisions) found none below 185. Body
// unchanged.
// M3 lane 6 r295 (H2M_FAST with 0xef4f0 and 0x2053c0, both MATCH each run; control 107, aligned 58 / registers and
// offsets masked 13): the shared planar normalize of the point-pair header (its in/out scale called with `1.f / m`,
// the form that matched 0x1ff360) inside the helper 107, and written at the three sites with the caller's `== 0.0f`
// fallback 107; the 2-D vector header's early-return normalize through the helper (diagnostic cast) 107 (all the
// same code: the helper's spelling never reaches the product sides); `blend = heading;` then `+= forward * k` per row
// 270 (1157 B). Diagnostic (reverted, a reused name): the blend weight held in `speed` 244 at 1134 B but aligned
// 58 -> 49, masked 13 -> 11: the weight then ranks below forward, so the blend rows multiply forward in place (no k
// copy, retail's), forward and heading take the low registers and 1.0 loads ahead of the fsqrt (XMM4; retail XMM3).
// Left on it: each normalize's y row stays reciprocal-first (retail loads y ahead of the divide), which is the 10
// bytes, and forward.x/forward.y sit in XMM0/XMM1 (retail XMM1/XMM0). Lead: a blend weight whose first assignment
// comes before forward's (the operand ranks follow first assignment). Body unchanged.
// M3 lane 4 r314 (H2M_FAST with 0xef4f0 and 0x2053c0, both MATCH each run; control 107): the blend weight started at
// 1.0f at the top and reduced by the dot (`k -= ...`) 244 (1134 B: the 1.0 constant is then the weight's own initial
// value, loaded ahead of the fsqrt as retail's, and forward takes XMM0/XMM1, but every normalize's y row stays
// reciprocal-first and loses its load), that with the helper's y row first 217 (1144 B); forward copied as the planar
// prefix of the vehicle's forward vector 117, forward and heading both as planar copies 123; the input rows after the
// forward normalize 269 (1146 B); the left perpendicular after the heading normalize 129. Body unchanged.
// @retail 0xef070
void function_ef070(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	point2f velocity;
	point2f forward;
	point2f heading;
	point2f input;

	real input_magnitude_squared = length_sq3f((vector3f const *)&vehicle->throttle);

	velocity.x = vehicle->local_velocity.i;
	velocity.y = vehicle->local_velocity.j;

	real speed_squared = velocity.x * velocity.x;
	speed_squared += velocity.y * velocity.y;
	real speed = (real)sqrt(speed_squared);

	if (!(0.0001f > (real)fabs(speed)))
	{
		real inverse = 1.0f / speed;

		velocity.x = inverse * velocity.x;
		velocity.y = inverse * velocity.y;
	}
	input.x = vehicle->throttle * velocity.x - vehicle->steering * velocity.y;
	forward.x = vehicle->forward.i;
	input.y = vehicle->steering * velocity.x + vehicle->throttle * velocity.y;
	forward.y = vehicle->forward.j;
	vehicle_normalize2d(&forward, g_468778);

	point2f left;

	left.x = 0.0f - forward.y;
	left.y = forward.x;

	heading.x = vehicle->local_velocity.i;
	heading.y = vehicle->local_velocity.j;
	vehicle_normalize2d(&heading, g_468778);

	real k = 1.0f - (heading.y * forward.y + heading.x * forward.x);
	point2f blend;

	blend.x = forward.x * k + heading.x;
	blend.y = forward.y * k + heading.y;

	vehicle_normalize2d(&blend, &forward);

	point2f blend_left;

	blend_left.x = 0.0f - blend.y;
	blend_left.y = blend.x;

	bool reversing = (real)fabs(atan2(input.y * blend_left.y + blend_left.x * input.x,
		blend.y * input.y + blend.x * input.x)) >= 1.9198622f;
	real angle = (real)atan2(input.y * left.y + left.x * input.x, forward.y * input.y + forward.x * input.x);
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
	byte unknown10[0x4c - 0x10];
};

/* the vehicle's Havok physics definition as its state points to it */
struct s_vehicle_physics_definition
{
	byte unknown00[0x3c];
	long point_count;
	byte unknown40[4];
	long contact_count;
	s_vehicle_contact_definition *contacts;
};

struct s_vehicle_physics_state
{
	byte unknown000[4];
	s_vehicle_physics_definition *definition;
	transform4x3f matrix;
	real unknown3c;
	byte unknown040[0x4c - 0x40];
	real unknown4c;
	byte unknown050[0x5c - 0x50];
	real unknown5c;
	byte unknown060[0x6c - 0x60];
	real unknown6c;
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
// MiniMax I (11-20): no new form, no lower score (561): this round only re-measured the body; the frame is still 0x1990 against retail's 0x1984 (retail shares one slot between the six-real buffer and the linear velocity where this build keeps them apart) and the definition index sits at [esp+0x30] against retail's [esp+0x3c], so every later home is shifted; the five dead flag-result byte stores at [esp+0x13] and the four-times unrolled sum are also still different.
// MiniMax I (11-20): no new form, no lower score (561): the frame is still 0x1990 against retail's 0x1984 (retail shares one slot between the six-real buffer and the linear velocity where this build keeps them apart) and the definition index sits at [esp+0x30] against retail's [esp+0x3c], so every later home is shifted; the five dead flag-result byte stores at [esp+0x13] and the four-times unrolled sum are also still different.
// MiniMax B (11-13): no new form, no lower score (561): our frame is 0x1990 where retail's is 0x1984, so every stack
// reference sits a dword higher, and the point-sum loop's unrolling and the flag stores keep retail's different shape; this
// needs a rewrite of the body's frame, not a tweak.
// MiniMax G (11-12): no new form, no lower score (561): the lit flags read as a word once with the byte read again in the false
// arm (retail's shape) gives 576 at the same length, so the flag reads stay as they are.
// MiniMax D (11-11): no new form, no lower score (561): the damage record cut to retail's 0x80 bytes (the frame 0x1990 to 0x1988) and the buffer and the names moved to the function's top scope change nothing, so the frame is still four bytes above retail's 0x1984 and every later slot shifts; the word at +0xc0 is still read into EAX where retail reads it into ECX.
// MiniMax D (11-10): no new form, no lower score (561): the frame is 0x1990 where retail's is 0x1984, so
// the physics state's layout is twelve bytes too big here and every later slot shifts with it; the word
// at +0xc0 is read into EAX where retail reads it into ECX.
// MiniMax R (11-15, later, second): no new form, no lower score (561): the permuter over this body ran 322 seconds
// and four tries and never beat its baseline of 561 differing instructions, so no rewrite of the body scores lower
// from the search.
// MiniMax R (11-15, later): no new form, no lower score (561): the frame's slots line up one dword apart from the
// velocity down: retail keeps the velocity and the six-float buffer in one slot at esp+0x20, the matrix at esp+0x48
// and the physics state at esp+0x104, while this build keeps the velocity at esp+0x24, the buffer at esp+0x3c, the
// matrix at esp+0x54 and the state at esp+0x110, so the frame is 0x1990 against retail's 0x1984 and every later
// reference sits a dword higher. Declaring the six-float buffer at the function's top instead of inside its block
// leaves the frame and the score unchanged (561), so the buffer stays where it is.
// MiniMax R (11-15): no new form, no lower score (561): retail keeps the six bit tests (bit 12 and bit 10 of the word
// at +0xc0, bit 0 of the byte at +0xc1, bit 6 of the word at +0xc0 and bit 2 of flags348) in a byte slot at esp+0x13
// that it writes six times and never reads, while this build tests each bit where it is used; giving that bit a bool
// local of its own does reproduce retail's "and cl, 1" and "shr eax, 0xa" extractions, but MSVC then holds the flag
// in a register and drops the six stores, and the extra nesting the bit-6 test needs moves the body (577 against
// 561), so the bits stay tested in place.
// MiniMax R (11-15): no new form, no lower score (561): retail's frame is 0x1984 against this build's 0x1990 because
// retail keeps the velocity and the six-float buffer in one slot at esp+0x20, which needs the velocity in a narrower
// scope than the buffer's (a frame-shaping move, so it is not kept); retail also counts the point sum down over the
// points where this build unrolls it four times (the countdown form scores 597, the pointer-to-value form 579), and
// the permuter ran over the body (four tries in 317 s) without beating 561. This file's build flags were also tried
// without LTCG (the @flags line with /GL-), which leaves this function at 596 and the other two of this file at 191 and
// 843, so the file stays /GL.
// MiniMax D (11-17): no new form, no lower score (561): the frame is still 0x1990 against retail's 0x1984 (retail
// keeps the velocity and the six-float buffer in one home, which needs the velocity in a narrower scope than the
// buffer's), retail's six bit results still go to a byte slot at esp+0x13 that this build drops, and the point sum is
// still unrolled four times where retail counts down; the countdown form (597), the pointer-to-value form (579), the
// bit test's own local (577) and the permuter's tries all score no lower.
// MiniMax G (11-19): no new form, no lower score (561): the 12-byte frame difference is retail sharing one stack slot
// between the six-real buffer and the linear velocity where this build keeps them apart, and retail's five dead
// flag-result byte stores at [esp+0x13] are a byte flag here, which reproduces retail's shift form but measures 577;
// sharing the slot would need a local moved in scope, so the body stands.
// MiniMax D (11-19): no new form, no lower score (561): the 12-byte frame difference is retail sharing one stack slot between the six-real buffer and the linear velocity where this build keeps them apart, and retail's five dead flag-result byte stores at [esp+0x13] have no counterpart; the sum loop is still unrolled four times where retail counts down.
// score 561 (was 561): earlier 562; frame 0x1990 versus retail 0x1984, native flag-result byte stores (the six dead [esp+0x13]
// earlier at 561 (was 562). Frame 0x1990 versus retail 0x1984, native flag-result byte stores (the six dead [esp+0x13]
// stores), sum-loop unrolling, the flags348 write/read forms and scalar/SSE homes remain.
// Statement walk (b5L, 2026-11-06, retail 0xefde0-0xf0699, block by block against disasm and align.py): every field
// offset, condition direction, callee/argument order, switch case, constant (0.3 at 0x45e610, 6.0, 1.0, 0.0) and
// float operation order agrees, except the child damage record: retail stores the word at +0x7c (0xffff) BEFORE
// 0xd6660 (0xf03f1, call 0xf03fb), and 0xd6660 itself overwrites that word with g_47d8e0 (0xd6681), so it is a dead
// store; ours stored it after the call, which left it NONE (fixed, as 0xdbfb0 does it). The 0x205510 buffer is six
// reals (the callee copies real values[6]; retail's home is 0x18 bytes): `real buffer[6]` replaces `byte[0x28]`
// (frame 0x19ac -> 0x1990, same score). SET_FLAG for the +0x134 bit 23 and MAX for the open/powered select compile
// the same as the written-out forms (561). Retail re-reads flags348 bit 5 after 0xba7f0 (0xf057a); ours keeps the
// value from before the call (a fresh read there 570); 0xba7f0 does not obviously write it. Tried: MIN/MAX for the
// boost clamps 576 (2252 bytes); the file's bit views (TEST_FIELD_BIT of VEHICLE_WORD_BITS/DEFINITION_FLAGS) for
// the definition flag 575, flags348 bit 2 571, bit 5 576, flags_c0 bits 12/10 580/575 (dword view for flags_134 561);
// bit-view writes of flags348 bits 0/1 571 (word read-modify-write; retail uses byte or/and); a named
// `fast != lit` bool 561. Retail evaluates `fast != lit` with setne/test (0xf051b).
// MiniMax R (11-06): forms tried, none lower (562; buffer 0x30/0x28/0x18 gives frames 0x19b4/0x19ac/0x1990, a function-scope buffer and split velocity blocks change nothing); retail's 0x18-byte buffer and the velocity share one home at esp+0x20, ours sits apart at esp+0x48.
// Earlier score 565 (was 565): Frame 0x19ac versus retail 0x1984, native flag-result byte stores, sum-loop unrolling
// and scalar/SSE homes remain.
// Earlier at 597 (was 597): frame 0x19ac versus retail's 0x1984; flag and scalar homes differ. 715 before round 114.
// Round 114 (lane 6): 715 -> 639 with no change here, from 0x2056e0's cap helper no longer naming a
// double (LTCG had pushed its 8-byte alignment need onto 0x2056e0's callers).
// Physics-state branch scope, separate velocity outputs and both 715 each; final default-array
// initialization alone or with either/both workspace changes 723 each; all with native flag tests 753.
// Original scopes, scalar observations, default stores and existing local qualifier retained.
// Round 426: names/damage/buffer lexical-home subsets and all with the matrix renamed 715 in all eight forms; original body restored, aligned frame unchanged.
// Round 45 (lane 1): the idle test through the existing 0x10f5f0 instead of its body written out 597 (kept; LTCG
// now calls 0x10f5f0 and inlines 0x113e40, retail the reverse; a forceinline declaration 597, ignored). The six
// dead [esp+0x13] byte stores are an inlined helper's bool result kept in memory: bipeds' field_bit_test 673 (no
// stores); stores appear with an `__assume` in the function (`__assume(vehicle != NULL)` 666, type switch
// `default: __assume(0)` 672, which drops retail's range check) or a two-definition result (`if (bit < 32)`
// helper 667): no natural form yet. The 0x205510 buffer is six reals: `real buffer[6]` gives frame 0x1990 (639);
// with linear_velocity per block 639/597; the compile-only probe then gives retail's exact 0x1984 frame once
// names also has its own block, but the real build keeps 0x1990 (LTCG groups the 12-byte velocity first, so the
// buffer sits apart and the kill-volume scalars start 12 bytes low). names `= { 0 }` 629, memset 634, both in a
// block 629.
// Round 469: Sixteen-point short/word/signed-byte/byte ordinals with three native axis bounds
// 612 each; those four ordinals with the original buffer 612 each (2220/2264 bytes).
// Frame 0x1990 still exceeds 0x1984; original complete body and local qualifier restored.
// J222: Native position field 597; existing offset-vector producer and field/producer 595/595; complete
// position observation alone and with field/producer/both 637 each; best field/producer with actual six-real
// buffer 595. Two-point forms rejected; every original field view, buffer, body and inherited qualifier
// restored. No calibrated loss.
// M283: Ascending point cursor with indexed/postincrement/countdown/pointer-distance bounds 588/588/616/578;
// with six-real output 588/588/616/578. Keep the indexed cursor, plain full confirmed 597 -> 588;
// pointer-distance bounds introduce signed division per iteration, absent in retail, so are diagnostic only. Original buffer retained; frame 0x19ac/0x1984 and flag-result stores remain.
// Round 251: Two-vector buffer, velocity name, state name, buffer/velocity, buffer/state, both names,
// buffer/both names and six-real buffer/both names: 588 each. Original complete body and inherited qualifier
// restored; frame and native flag-result stores remain.
// Round 236: Native owning-word bit readers, initial/active/physics and pair subsets
// 600/595/612/600/644/597; full readers with actual six-real buffer 644
// (frame 0x1990); final Boolean result completion 595. All original record layout,
// buffer, observations, qualifiers and complete body restored; frame 0x19ac versus
// 0x1984, native flag-result stores and scalar/SSE homes remain.
// M309: Actual returned matrix input, original/returned physics-state receiver,
// with original/six-real output extent: 590/622/590/622; completed final result
// 597/622/597/622. All restored; frame 0x19ac and native flag-result homes remain.
// P268: Ordinary changed result retained, 588 -> 565 plain at retail length. With per-use
// alternate/existing byte setters/both: 571/649/653; reversed relational operands give
// 565/571/649/653. On ordinary changed, six-real buffer with names/velocity/both phase
// scopes: 565 each (ties, restored). Frame 0x19ac and native flag-result stores remain.
// M311: Native tag-field layout with actual physics-case orders
// 013456/016543/654310/601345/345601/456013/560134/103456: 588/590/592/592/590/590/590/590; restored.
// M311 continued: Native indexed light records, plain/Boolean bit-4 test 595/589; restored.
// AC481: direct initial changed truth / branch-owned lit truth / logical final result,
// subsets 1/2/4/3/5/6/7: 569/567/587/570/639/581/623; all with a signed
// countdown point cursor 642. Original body restored; frame and flag-result homes remain.
// F334: Coherent per-use definition, long stopped result and six-real extent subsets
// 1/2/3/5/6/7: 761/583/761/761/583/761; all with short stopped 759.
// Native short stopped alone 571; full-width reused final result 570.
// Extent-only control 565 repeated an earlier form and is excluded; all executable
// source restored. Frame, native flag-result bytes and sum-loop scheduling remain.
// AC491: Entry-owned bounds/time/reduction scalar declarations, masks 1/2/4/3/5/6/7, then coherent
// scalar identities: 565/565/565/565/565/565/565/565. Original complete body and producers restored;
// native frame and homes remain.
// AC494: Existing word-bit query at initial/active/physics families, masks 1/2/4/3/5/6/7,
// then all with six-real output: 620/597/633/656/673/663/696/696. Calls remain outlined
// where retail expands the tests; original complete body and declarations restored.
// NOT kept: the shared query adds calls absent from the native flag tests.
// P283: Direct idle admission with original/six-real output and original/zero-filled
// name array: 565/565/571/572; completed logical idle value with the same variants:
// 565/565/571/572. All tie or regress; original body, buffer and array stores restored.
// Idle-call expansion, frame/state homes, flag-result stores and sum scheduling remain.
// N338: Complete axial/radial response products, squared-radius and radial-scale
// accumulator subsets, then running response accumulators: 566/565/565/565/565/566/565/565.
// Original complete body restored; frame 0x19ac/0x1984, flag-result and reduction homes remain.
// N340: Branch-owned initial powered/open/maximum production, seven subsets,
// then complete logical numeric selection: 543/565/565/543/543/565/543/587. All restored;
// native frame, predicate-result byte stores and reduction homes remain.
// NOT kept: 543 shares the initial unity load where retail loads it twice.
// P286: One ordinary Boolean predicate receiver at original snapshot/activity/physics tests,
// seven nonempty subsets 575/565/565/575/575/565/575; all with six-real buffer 575.
// NOT kept: embedded predicate assignments require a match; original entire body restored.
// B394: Boolean result/changed tail accumulation and the two conditional completions;
// at original/entry call-result lifetime: 573/573/568/567/573/573/568/567.
// NOT kept: no exact match; original complete executable source restored.
// J244: Existing squared-length/dot producers with original/shared point difference
// and original/six-real buffer: 565/565/561/561/565/565/561/561.
// NOT kept: four-point lead is below threshold; six-real frame 0x1990 still
// exceeds 0x1984. Original complete body and arithmetic restored; flag stores and reduction remain.
// P295: Direct Boolean snapshot/activity/physics tests on the ordinary result graph,
// masks 1/2/4/3/5/6/7, then six-real output: 575/599/565/617/575/599/617/617.
// Word-load/shift prefix partly recovered; predicate stores and native frame still miss.
// Original tests, load widths, API buffer and entire body restored.
// Y562: Existing six-real API record with long/int count and counter, indexed/remaining
// traversal: 565/596/565/596/565/596/565/596. Original byte buffer, signed reduction and entire body restored.
// NOT kept: native record leaves frame 0x1990/0x1984; countdown grows to 2292/2264 bytes.
// Y564: Actual three-entry request-array initializer at original/entry/post-stop/
// pre-damage phases 565/629/614/587; entry declaration with late stores 565;
// post-first-result initializer 565; original/entry initializers with six-real API
// output 565/629. NOT kept: no gain; original full body and array values restored.
// Y566: Damping real-input power overload/float power/exact float base/shared timestep:
// 565/566/565/515; each with the six-real API extent 565/566/565/515.
// NOT kept: timestep sharing grows to 2276/2264 bytes; native extents still leave
// frame 0x1990 versus 0x1984. Original complete body and observations restored.
// P298: Control-call accumulation by test/logical/conditional/named-result forms
// 533/621/533/533; request-call accumulation 614/619/614/614. Original body restored.
// NOT kept: 533 grows to 2300/2264 bytes; frame and native predicate stores still differ.
// F376: Initial numeric powered/open bit extraction and unsigned snapshot width, subsets
// 1/2/4/3/5/6/7, then explicit maximum production: 598/565/565/599/602/601/624/624.
// Original complete body restored; frame 0x19ac/0x1984 and native predicate stores remain.
// P328: Saved attached complement and complete attachment admission in bool/byte/short/long:
// 565/565/575/575/563/563/574/574. NOT kept: best gain is below eight and shortens away from retail.
// Original body restored; frame 0x19ac/0x1984, predicate-result and reduction homes remain.
// AC545: Complete speed-result comparison arms, bool/byte/short/long at producer
// 565/565/571/581; entry declarations 565/565/571/581. NOT kept: no equality;
// wide carriers shorten away from native length. Original full body restored;
// frame, initial predicate-byte stores and rolled reduction remain.
// J254: Existing bounds/state/component/reset providers inline/forced:
// 565/628/565/2131/565/644/565/614. NOT kept: forced expansion grows away from retail; bounds
// form loses matched 0x1d56f0. Original complete body and every declaration restored; native
// frame and predicate stores remain.
// F386: Complete velocity/offset/position component-array observations, seven subsets,
// then all with six-real output: 565 each. Original entire body restored; native frame,
// predicate-byte stores and reduction homes remain. NOT kept: no gain.
// F389: Completed point-average branch/default/result/running-result publications,
// original then six-real API output: 573/566/565/565 twice. NOT kept: ties/regressions;
// original average, buffer and complete body restored; native frame/flag-result homes remain.
// B441: Complementary reused moving predicate in bool/byte/short/long, at producer/entry
// declaration boundaries: 512/512/580/586/512/512/580/586. NOT kept: complement instructions are absent
// from retail and extents grow away from 2264; original complete body restored.
// Frame 0x19ac/0x1984, native predicate stores and rolled reduction remain.
// P330: Plain raw light cursor/indexed scan, native Boolean bit-four test and
// branch-owned mask: 565/566/571/565/565/565/571/571. NOT kept: no gain; frame 0x19ac
// and predicate/reduction homes remain. Original full body, buffer and array values restored.
// M393: Point-sum/damping/radial rate-distance-scale double receivers, subsets 1/2/4/3/5/6/7 then immutable nonaccumulators:
// 565/582/635/576/637/635/639/639. NOT kept: nonexact precision receivers; native frame, predicate-byte stores and reduction homes remain.
// Original complete body restored.
// P345: Real point-array endpoints, less-than/equality and native/double totals,
// with original/six-real API output: 668/648/600/609/668/648/600/609. NOT kept: all regress;
// native frame, predicate bytes and rolled reduction remain; original complete body restored.
// Round 68 (lane 13), at 562: retail's bottom home (0x18 bytes) holds the 0x205510 buffer, all three velocities
// and the name array; ours keeps them apart. `real buffer[6]` 562 at frame 0x1990 (the names then share the
// buffer); with the velocity declared in the state branch and in the falling-damage block 562 (0x1990); with the
// names in their own block 562 (0x1990: the names then share the velocity and the buffer stays apart; a home's
// size seems fixed by its first member, and the velocity is placed first); the velocity/names blocks with the
// 0x28 buffer 562 (0x19ac); the state-branch velocity declared just before its 0xba1d0 call 562 (0x1990).
// Round 147 (m3 lane 7, fast): `bool fast = fabs(speed) >= definition+0x214` 565 (gives retail's fxch/fcompi/jb with fast
// in BL; masked aligned 189 -> 186); lit with a field read per arm, `alternate ? (flags348 >> 1) & 1 : flags348 & 1`, 568;
// that with bit 5 read again after 0xba7f0 583 (2244 B, masked aligned 164); both with `>=` 573 (162); `>=` with the fresh
// read and the original lit 572 (163), with alternate through the word bit view too 570 (163); the fresh read through
// the word bit view 576 (retail tests it with shr/test and writes bits 1/0 with memory or/and), with alternate through
// it too 577; flags348 declared as one word (flags349 its high byte) 575 at 2276 B and matched 0xf0fd0 drops to 56.
// Retail's lit reads the word once (alternate and the true arm) and the byte again in the false arm, with `& 1` after
// the join; its `fast != lit` is setne/test. 0x10f5f0 marked `inline` was not measured: four matched callers in other
// files (0xe9830, 0xc49b0, 0x265680, 0x155810) call it out of line.
// Round 76 (m3 lane 14, fast): the six stores have the shape of an inline bool helper whose result has two definitions
// (matched 0x15b7c0's score_teams_enabled() leaves the same `and cl, 1; mov [esp+0x13], cl` store); a file-local helper
// `result = false; if (bit < 32) result = TEST_FIELD_BIT((flags >> bit) & 1);` on the six tests 574 (2312 bytes: the stores
// appear, the first block is retail's apart from the result and `changed` slots exchanged), the one-definition form
// (bipeds' field_bit_test shape) 577 (no stores); `(bool)` on the bit-12 test 580 (retail's shr/and, no store);
// TEST_FIELD_BIT on every shift-and-mask test 602 (2296 bytes, aligned 266 -> 253: retail extracts every bit with shr
// and tests it); a `__forceinline` declaration of 0x10f5f0 here 561 (ignored: retail inlines 0x10f5f0 only here and
// calls it from four matched functions, so `inline` on its definition is out). Retail does not unroll the point-sum
// loop (in-place addss, countdown, 0xa8 stride); ours unrolls it by four. Of these, `(bool)`/bit views, the one- and
// two-definition helpers and the 0x10f5f0 declaration re-measure listed forms. New: the flags348 bit writes through the
// existing byte_flags_set (`fast` as the value) 645 (2184 bytes; the writes collapse instead of retail's separate in-memory
// or/and); the point-loop bound and the average read from the definition field at each use 561 (same code). No further
// untried natural form found for the stores or the unrolled loop.
// Round 154 (m3 lane 8, fast): `inline` on 0x10f5f0's definition (diagnostic of the inline swap) 644 at 2328 bytes:
// this function then inlines 0x10f5f0 as retail does but still inlines 0x113e40, which retail calls here and from
// 0xdd360 (ours calls it from 0xdd360 too), and 0xc49b0, 0xe9830, 0x155810, 0x265680 keep their calls; so the budget
// is not what keeps 0x113e40 out of line in retail (LEAD: retail's file settings for 0x113e40/0x10f5f0, a build-flag
// question). Re-measured: flags348 bits 1/0 written through a byte bit view declared in s_vehicle (overlaying the
// byte) 561 (same code: VC combines bitfield writes in a register too); with the second bit-5 test a fresh read of
// it 570 (aligned 266 -> 229; the listed fresh read). Compile-only screen of the point-sum loop: an indexed, while,
// postincrement, countdown, double-total or unsigned-bound spelling all unroll by four; only `i != count` (a `je`
// guard where retail's is `jle`, so it differs for a negative count) or a short index keep it rolled.
// Also round 154: both flags_10a tests (kill-volume bit 2, child bit 7; retail extracts each with `shr; test 1`)
// through the file's TEST_FIELD_BIT(VEHICLE_WORD_BITS(...flags_10a)->bitN) idiom 589 at 2292 bytes (both tests then
// retail's shape); the child bit 7 alone 577 (2284 bytes); the kill-volume bit 2 alone 575 (2276 bytes); the
// kill-volume test's flags_c0 bit 6 through the word bit view 571 (2276 bytes).
// MiniMax A (11-13): no new form tried this round, no lower score (561): our frame is 0x1990 where retail's is
// 0x1984, so every stack reference sits a dword higher, and the point-sum loop's unrolling and the flag stores
// keep retail's different shape; the frame needs a different set of locals in the body.
// MiniMax G (11-20): no new form, no lower score (561): the frame is still 0x1990 against retail's 0x1984, so the state and the buffer homes sit at different offsets, and retail still materialises the word flag's bit 12 as a byte at [esp+0x13] where this build tests it in place; the aggregate and the storage forms that recover the frame raise the score.
// MiniMax C (11-14): no new form, no lower score (561); retail still materialises the word flag's bit 12
// as a byte at [esp+0x13], written and never read, where this build tests it in place.
// Round 121 (m3 lane 9, fast), at 561: diagnostic, a noinline declaration of 0x113e40 (reverted at once) 634 at 2204
// bytes with frame 0x198c, so our inlined 0x113e40 accounts for 4 of the 12 extra frame bytes (retail calls 0x113e40 and
// inlines 0x10f5f0; this build the reverse, from the two files' /Ob settings: a flags lead). The point-sum loop with a
// `short` index 633 (2196 bytes: the loop stays rolled with retail's `addss [edx]`, but counts up with movsx/cmp where
// retail counts a copy of the bound down).
// P510: Native dispatch case orders 013465/013645/016345/061345/134560/134506/134056/130456:
// 562/564/564/564/561/560/559/561, all 2264 bytes, frame 0x1990 versus native 0x1984.
// NOT kept: one/two-point leads fail the margin; original full body and case order restored.
// Round 611: three axis bounds and three-by-two endpoints at the bounds call,
// steering block and entry, plus axis bounds with separate velocity outputs and
// call-local first sample: all eight 561. NOT kept: frame still 0x1990 versus
// 0x1984, with separate bounds and velocity homes. Native flag-byte stores remain.
// m3 lane 4 r208 (fast, all restored; still 561). The count here is positional and mostly misalignment: retail's first
// block is four instructions longer (the bit-12 test extracted and stored), so every later row pairs with the wrong
// one; a sequence-aligned diff of the two listings (build/r208/aligned.py, addresses and stack slots masked) gives 327
// differing instructions for this body. On that measure: the six stored-bit tests through a file-local inline bool
// helper (the bipeds file's field_bit_test shape) 577 at 2280 bytes, aligned 299 (retail's `shr`/`test cl, 1`
// extractions, no stores); that with `__assume(vehicle != NULL)` 577 (same code; the assume alone 561, same code as
// the body); that with `case 2: break; default: __assume(0)` on the type switch 588 at 2324 bytes; the names array
// zero-filled by memset and then its two names stored, as the matched biped update 0xe2d80's caller does and as
// retail's three zero stores show, 572 at 2268 bytes, aligned 329 (the zero takes ECX where retail has EAX); the final
// `result |= changed; return result;` 568, aligned 320 (retail's `mov al, bl; or al, cl` exactly; ours had a dword
// `or eax, ecx`); all three together 586 at 2288 bytes, aligned 268. None kept: each raises the positional count.
// Still BLOCKED on build flags for a byte match: retail expands 0x10f5f0 here and calls 0x113e40, and 0x10f5f0's file
// is /Ob1 in this tree.
// Round 611: three axis bounds and three-by-two endpoints at the bounds call,
// steering block and entry, plus axis bounds with separate velocity outputs and
// call-local first sample: all eight 561. NOT kept: frame still 0x1990 versus
// 0x1984, with separate bounds and velocity homes. Native flag-byte stores remain.
// Integration branch before bounds branch, with branch-owned state, separate integration/damage velocity
// and final request scope. All eight combinations score 561. NOT kept: 0x1990 frame and distinct
// bounds/velocity slots persist. The flag-byte stores remain absent.
// Boundary fields through pointer/reference, separate limits with direct/shared point difference
// 561/567/561/567, vertical range value with either binding and point difference 559 each.
// Range value with separate initial velocity 559, all three separate velocity outputs 558.
// NOT kept: 0x1988 frame is four bytes larger than retail and the three-point gain is below threshold.
// Shared two-vector bounds workspace for the initial, boundary and falling
// velocity outputs, alone and combined, and the fully shared workspace declared
// before the physics state: eight at 561. NOT kept: sharing puts the bounds
// and velocity at +0x24 and separates the request names. Frame still 0x1990.
// Explicit bounds/velocity, bounds/request, or velocity/request storage union
// 561/561/561. All three 557, with native axis bounds 557, before physics state
// 557, or after reading control flags 557. Shared outputs and request zero-fill
// 568. NOT kept: the three-way union recovers frame 0x1984 and first +0x54,
// but the grouping requires byte equality.
// Boundary response through a separate corrected vector 598, carried vertical speed 565,
// or one height sample 556. Initialized altitude pair 561, with the corrected vector 598,
// vertical scalar 565, or height sample 556. Complete radial velocity 599.
// NOT kept: the altitude pair can reach frame 0x1988, but none meets the score threshold
// or recovers retail's repeated height reads and 0x1984 frame.
// Physics state matrix 573, returned state matrix 581, each with separate integration velocity 573/581,
// boundary velocity 549/581 or falling velocity 573/581. NOT kept: The separate boundary velocity lowers
// the count but drops the frame to 0x195c and grows the body to 2276 bytes. Retail uses a separate
// transform.
// M3 lane 11 r124 (fast, control 561; aligned 354, masked 189). Retail's six stored results are all one-bit flag reads (word +0xc0
// bits 12 and 10 from one word load, byte +0xc1 bit 0 twice, byte +0xc0 bit 6, byte +0x348 bit 2), each `and reg8, 1; mov [esp+0x13],
// reg8; jcc`. Diagnostic, a file-local two-definition test (result false, set under `bit < 32`) on exactly those six: 574 at 2312 B
// (the listed form), aligned 348, masked 173, and the first 107 instructions then agree once slots are masked; the 48 extra bytes
// are our four-way unrolled point sum, not the stores. Left on that form: the frame (0x1990), the result and `changed` slots
// exchanged, `changed |= call` as one memory `or` where retail loads, ors and stores it around the next flag read, the unrolled sum
// (retail: `addss xmm0, [eax]` on a pointer to the value field, a copy of the count counted down), three `shr; test reg8, 1` reads
// (byte +0xc0 bit 6 at the kill-volume test, +0x10a bit 2, the definition's +0x1ec bit 6) and the kill-volume float block. On it:
// the sum indexed (`state.points[i].value`) 617 (2344 B, masked 177); those three reads as one-bit conversions 594 (2328 B, masked
// 173); both 614 (2340 B); `changed` declared first 579 (masked 175; it then takes retail's +0x12). Body unchanged.
// Velocity sample, center delta and effect requests names, alone and in every combination,
// plus the collision bounds name with all three: eight at 561. Frame 0x1990 persists,
// and the six-real bounds and three-real velocity still use separate homes. Body restored.
// Axis-aligned box output 561 / Box before state 561 / Matrix declared beside box 561 / Box with scoped
// request names 561 / Box with scoped zero-initialized names 567 / Box with scoped first velocity sample
// 561 / Box with branch-owned state 561 / Returned physics state 614.
// NOT kept: The box and disjoint scopes leave frame 0x1990 and the bounds and velocity addresses apart.
// Zero-initializing the scoped names raises the score. The returned state shortens the body to 2216
// bytes and raises the score to 614.
// In-place radial scale with component stores, setter, in-place add or damped
// sample 570/570/570/603. Separate radial delta with those publications
// 570/561/570/603. NOT kept: the setter with a separate delta ties at retail
// length, and all leave the 0x1990 frame.
// Guarded door and bounds component handles, alone or paired 567/567/561.
// Component references with the guarded handles 567/567/561. Door handle with
// initial flags 560 and bounds handle at activity entry 567.
// NOT kept: the gain is one point at the same extent. Frame 0x1990 and separate
// bounds and velocity homes persist.
// Floor/ceiling names 561, gain/drag/radius names 561, ceiling-first and
// radius-first reads 561/561, shared height error 561, named spring terms 567,
// immutable samples 561, shared altitude-limit receiver 561. The frame stays
// 0x1990 and the predicate stores and rolled reduction still differ.
// First velocity sample scoped alone or with fall sample 561/561. Three separately scoped samples
// 561, also with scoped names, aggregate names, bounds-scope matrix, branch-owned physics state or
// matching velocity names 561 each. NOT kept: frame 0x1990 and distinct bounds and velocity homes persist.
// Round 668: indexed equality with signed guard, unsigned guard, nonnegative bound,
// or nonpositive start at the end 633/633/613/594. With division before publication
// 648/648/633/611. The rolled loops retain the 0xa8 stride but add the loaded
// value into another register and shorten the body. The 0x1990 frame persists.
// The bounds, velocity and request stack homes and the flag-result byte stores still differ.
// shared real bounds and velocity workspace 561; shared real bounds velocity and request workspace 561.
// shared workspace with separate integration velocity 566; shared workspace with separate boundary velocity 561.
// shared workspace with separate falling velocity 561; shared workspace with cleared requests 568.
// shared two-vector workspace 561; shared real workspace with vector lvalue 561.
// NOT kept: the fully shared forms recover frame 0x1984 and advance the first difference to +0x54, but score 561. The cleared requests form adds four bytes. The explicit storage overlap requires a byte match.
// Lane GA round 2 (fast with 0xef4f0/0xf06c0; control 561 at 2264 B, frame 0x1990, aligned 424, masked 220):
// kill-volume and falling-damage blocks in forceinline helpers (moving their linear_velocity locals out of
// function scope) 561, with buffer[6] at branch top 561, at function top before state 561, plus bounds block
// in a forceinline helper 629 (2312 B; frame stays 0x1990 in all four); point-sum inline/forceinline helper
// 639 (2208 B, outlined) / 595 (2292 B, still unrolled), while-countdown 597 (2292 B), pointer-end loop 642
// (2324 B), guarded do-while pointer countdown 633 (2196 B, aligned 401, masked 201: stays rolled with retail's
// jle/0xa8/dec/jne but uses movss/addss into xmm2); separate bool locals at the six dead-store sites 577 (2280 B,
// shr/test without stores), constant-folded `bit < 32` forceinline helpers 577 (2280 B); `fast >=`, word read of
// flags348, fresh bit-5 read after 0xba7f0, zero-initialized names[3] and `result |= changed` 571 (2264 B, aligned
// 345, masked 191), plus TEST_FIELD_BIT views on flags_c0/flags_10a/definition+0x1ec 607 (2292 B, masked 182).
// Body restored.
// One typed snapshot for both opening door bits, with direct tests or locals for open, admission,
// or both 599 each. Those four with shared bounds, velocity and names storage 597 each.
// NOT kept: shared storage reaches frame 0x1984 and first +0x54, but the body grows
// to 2296 bytes and the temporary predicate-byte stores remain absent.
// Explicit door maximum, powered default and open default 561 each; branch-produced
// door requests 568. With shared bounds/velocity/names, the three maximum forms
// reach 557 each and branch-produced requests score 562, all at 2264 bytes.
// NOT kept: sharing reaches frame 0x1984 and first +0x54, but requires a byte match.
// The four-point gain is below the retention threshold and the predicate byte still differs.
// The 0x1990 frame and flag-result bytes still differ. Computed boost with
// conditional second store in rise/fall/both 561/561/561. Unconditional second
// store in rise/fall/both 583/578/569. Updated flag word 560, or 565 with both
// unconditional stores. NOT kept: one-point gain, and the flag still uses a mask.
// The bounds and velocity homes still keep the frame at 0x1990. Names before
// state, names then velocity after state, velocity then names after state,
// bounds then names before state, or names then bounds before state all score
// 561. Bounds-velocity-names and velocity-names-bounds before state, and
// bounds-names-velocity after state also score 561. All keep separate homes.
// Door handle, bounds handle and named physics record individually 567 each.
// Handle pair, either handle with the record, all three, and reused handle 561 each.
// NOT kept: the frame, predicate bytes and shared output home remain unresolved.
// Indexed zero fill then chained names, memset then indexed prefix, two indexed fills,
// and indexed prefix then final zero: 561/572/561/561. On shared bounds/velocity/names
// storage: 556/568/557/557. NOT kept: the independent forms do not gain and the shared
// frame requires equality. The native predicate byte stores still differ.
// The bounds, velocity and request stack home still differs. Light records
// indexed with direct/reused mask index 561/561, with bitfield admission
// 571/571. A cursor to the array end gives 593/599 or 604/604 with bitfield
// admission. NOT kept: the frame stays 0x1990 and the changed scores rise.
// M3 lane 13 r163 (h2m fast with 0xef4f0, 0xf06c0, 0x10f5f0, 0x113e40 and 0xf6d10's callees, all MATCH; base 561 at
// 2264 B; sequence-aligned [slots masked, registers masked] 234/113): the six stored-bit tests through a file-local
// two-definition helper (`result = false; if (bit < 32) result = (flags >> bit) & 1;`) re-measured 574 (2312 B) [238,
// 111]; that with the point sum as `i != count` 545 (2228 B) [218, 94], with the sum as a guarded do-while countdown 542
// (2232 B) [217, 93]; `i != count` alone 648 (2180 B); the one-definition helper (`TEST_FIELD_BIT`) with `i != count` 631,
// with the do-while 615. So the rolled sum costs 84 bytes less than the unrolled one and retail is 36 bytes longer still
// than the helper + rolled form; the stores and the rolled loop each need a steering form (a two-definition result, a
// changed loop guard or a hand-inverted loop), none kept.
// M3 lane 11 r179 (H2M_FAST; control 561): the flags word copied into a `dword` or `long` local 561/561, the door
// position as an explicit ternary in place of MAX 561, the physics gate's bit 6 read from the word field 561, the
// average guarded by `count > 0` 561 (all the same code).
// M3 lane 12 r205 (fast screen with 0xef4f0, 0xf06c0, 0x10f5f0, 0x113e40, 0xf1320, 0xefc30, 0xef870, 0xefb60; control
// 561, aligned 354, 189 with registers masked). The six stored bit results through plain named bools never store: one
// function-scope bool assigned ahead of each of five tests (the bit-6 test left in its chain) 577 (2280 B, retail's
// shr/and extraction, no store), with the bit-6 test assigned inside the chain by a comma 577 (same code), with the
// bit-6 test as a flag set false in an else arm 598 (2296 B); a named bool with its own `if` (the form that gave the
// dead byte stores in 0xcd0c0) at the +0xc1 bit-0 test 561 (same code), at the flags348 bit-2 test 561 (same code), at
// the bit-12 and bit-10 tests (nested ifs, the open amount by an `if` or a ternary) 577/577, at all four 577. So here
// only a result with two definitions (the listed helper diagnostic) keeps the store. A byte scan of retail for a
// rolled float sum (`addss xmm, [reg]; add reg, imm; dec reg; jne`) finds this loop and the remainder loop of 0x16dce0's
// four-way unrolled sum only, so retail unrolls such sums elsewhere and this one is the exception. Diagnostic
// (reverted): `inline` on 0x10f5f0's definition re-measured 644 (2328 B); the point sum stays unrolled there, so the
// unrolling does not follow that expansion. BLOCKED-BY 0x113e40 (retail calls it here, this build expands it; its
// file's inlining level decides, and that file was another lane's this round) and BLOCKED-BY 0x10f5f0 (`inline` on its
// definition, a match-only form).
// coldspear (12-02) walk against retail, fast build on r1131: 561 -> 525 (2264 -> 2248 B), kept as retail-shape forms.
// Walked 0xefde0..0xf0699 block by block again (field offsets, conditions, callee and argument order, the steering
// argument at 0xf00be, the switch table at 0xf069c, the damage record word stored at 0xf03f1 before 0xf03fb): no
// behaviour difference found. Forms now in the source, each because it reproduces retail's code:
// (a) vehicle_flag_test_checked (range-checked bit, result with two definitions) on the six tests whose result retail
// stores in a dead byte at 0xefe4a, 0xefe99, 0xefee2, 0xeff2d, 0xeff8f and 0xf005e; the first block (0xefe44..0xefe99)
// then matches. (b) vehicle_flag_test (plain shift and mask, as retail extracts it with `shr`) on the tests retail
// does not store: c0 bit 6 at 0xf0147, flags_10a bits 2 and 7 at 0xf0196 and 0xf03df, definition+0x1ec bit 6 at
// 0xf0370, flags_134 bit 23 at 0xf043b, flags348 bit 5 at 0xf0580. (c) the point sum as a guarded do-while countdown
// over the records (retail 0xf0124..0xf012e: `addss`, `add eax, 0xa8`, `dec edx`, `jne`, guarded by the `jle` at
// 0xf0119); the for loop unrolled it four times. (d) `changed` declared after `flags_c0` (retail stores it after the
// flags word load). No bounds-checked bit helper exists elsewhere in the tree (bipeds.cpp and unknown_0494b0.cpp have
// file-local one-definition tests only), so these two are file-local.
// Scores: (a) alone 574/579 at 2312 B; (a)+(b)+(c) 530 at 2248 B; with (d) 525. Fast checks of 0xef4f0, 0xf06c0,
// 0xefc30, 0xefb60, 0xf1320, 0xf5d10 stay MATCH; 0xf6d10 759 before and after. 0xefde0 has no direct callers.
// What still differs: (1) the frame, 0x1990 against 0x1984; (2) the slots of `changed` (retail 0x12) and the helper
// result (retail 0x13) are exchanged: `changed` declared first, last or after `flags_c0`, `changed = changed | f()` and
// inline against __forceinline all leave them so; retail also loads, ors and stores `changed` around the next flag read
// (0xeff7d..0xeff8f) where ours emits a memory `or`; (3) the sum accumulates as `movss xmm2, [eax]; addss xmm2, xmm0;
// movaps xmm0, xmm2` where retail has `addss xmm0, [eax]` with xmm2 as the zero shared with the `comiss` at 0xf0178 and
// 0xf049d; (4) retail calls 0x113e40 (0xf05e8) and inlines 0x10f5f0 (0xf060a), ours the reverse. Dropping /Ob1 from
// this file's @flags does not flip it (559, 2256 B: 0x113e40 still inlined, 0x10f5f0 still called). Lead: (1) and (2)
// look like the same inlining difference as (4).
// coldspear (12-02, review): none of the forms above is kept. At #1674's review the two-definition bit test is a
// steering form, and the rolled loop and the late `changed` are match-only; one TEST_BIT macro alone scored 595, so
// the body stays as it was (561).
// coldspear (12-03) helper and type walk, fast build on r1202: 561, no change (2264 B as retail). Nothing kept. Re-read
// the diff with stack offsets masked: the frame (0x1990 against 0x1984) accounts for most of it, the rest is the
// bit tests (retail extracts bit 6 at 0xf0147, 0x10a bits 2 and 7 at 0xf0196 and 0xf03df with `shr`; ours folds them
// to `test byte ptr`), the unrolled sum (retail 0xf0124-0xf012e), the 0x113e40/0x10f5f0 inlining swap and the
// 0x348 bit 1/0 writes (retail or/and in memory, ours a register). Helpers: the squared distance of the kill-volume
// offset through the existing length_sq3f 561 (same code); no matched helper does the bsp bounds clamp (grep of every
// g_4e0348 user, none shares the 0x1c/0x20/0x1c0 fields). Bit tests of the five sites retail does not store (c0 bit 6
// twice, 0x10a bits 2 and 7, definition+0x1ec bit 6, flags_134 bit 23) through a TEST_BIT macro with a (bool) cast 569
// (2276 B), without the cast 561 (same code as the written-out shifts). Type recovery: nothing here moves the frame,
// since the definition is only read (a typed definition cannot change a read), and the rates pair at +0x1f4/+0x22c is
// the {maximum, reverse, acceleration, deceleration} block that 0x2053c0 reads as rates[0..3] (see 0xeec90).
// M3 lane 12 r237 (H2M_FAST with 0xef4f0, 0xf06c0, 0x10f5f0, 0x113e40, 0xf1320 and 0xefc30, all MATCH; control 561,
// aligned 354). The linear velocity as a local of its own in each of the two blocks that fetch it (the frame gap is
// one vector) 561 (other code, the frame stays 0x1990); the idle test as `!function_113e40(...) ||
// function_10f5f0(...) == 0x400000c` 561 (same code); the boost floor as `boost <= 0.0f` 567; the 0x111650 result in a
// local of its own, or'ed at the return 567 (2268 B); the names filled after the 0xe6830 call 564. Still BLOCKED-BY
// 0x113e40 (its file is another lane's this round) and 0x10f5f0. Body unchanged.
// @retail 0xefde0
bool __stdcall function_efde0(long vehicle_index)
{
	s_vehicle_physics_state state;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool stopped = function_f1320(vehicle_index);
	bool changed = false;
	word flags_c0 = vehicle->flags_c0;
	vector3f linear_velocity;

	if (((flags_c0 >> 12) & 1) && vehicle->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(vehicle->havok_component_index);
		real powered = (vehicle->control_flags & 0x2000) ? 1.0f : 0.0f;
		real open = ((flags_c0 >> 10) & 1) ? 1.0f : 0.0f;
		real position = MAX(powered, open);

		function_1d24a0(component, position);
		function_1d2460(component);
		if (position > 0.0f)
			changed = true;
	}
	if (!(*((byte *)vehicle + 0xc1) & 1))
	{
		vehicle->unknown0bc = g_510c54->game_time;
		changed = true;
	}
	if (stopped)
		function_efc30(vehicle_index);

	if (*(short *)(definition + 0x1f0) != 6 && !stopped && ((*(byte *)&vehicle->flags_c0 >> 6) & 1))
	{
		if (vehicle->parent_object_index != NONE)
		{
			function_b9b90(vehicle_index, true);
		}
		else if (!(definition[0x2ac] & 1))
		{
			real steering = 0.0f;

			function_ef4f0(vehicle_index, &steering);
			changed |= function_ef870(vehicle_index);
			if ((*((byte *)vehicle + 0xc1) & 1) && !function_efb60(vehicle_index))
			{
				if ((vehicle->flags349 & 1) && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					real buffer[6];

					if (function_205510(component, definition + 0x2ac, buffer))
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
					if (!((vehicle->flags348 >> 2) & 1))
					{
						switch (*(short *)(definition + 0x1f0))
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

					long count = *(long *)(definition + 0x2e8);
					real total = 0.0f;
					long i;

					s_vehicle_physics_point const *point = state.points;
					for (i = 0; i < count; i++)
					{
						total += point->value;
						++point;
					}
					vehicle->unknown3fc = count ? total / (real)count : 0.0f;

					if (((*(byte *)&vehicle->flags_c0 >> 6) & 1) && ((1 << definition[0x1f0]) & 0x28) &&
						vehicle->unknown25c > 0.0f && !function_cc380(vehicle_index) && !((vehicle->flags_10a >> 2) & 1))
					{
						byte *bsp = (byte *)g_4e0348;
						real lower = *(real *)(bsp + 0x1c);
						real upper = *(real *)(bsp + 0x20);
						real radius = *(real *)(bsp + 0x1c0);
						real rate = g_510c54->rate * 6.0f;
						real damping = (real)pow(0.30000001192092896, (double)g_510c54->rate);
						point3f const *position = (point3f const *)((byte *)vehicle + 0x64);

						function_ba1d0(vehicle_index, &linear_velocity, NULL);
						if (lower != 0.0f && lower > position->z)
							linear_velocity.k = (lower - position->z) * rate + linear_velocity.k * damping;
						if (upper != 0.0f && position->z > upper)
							linear_velocity.k = (upper - position->z) * rate + linear_velocity.k * damping;
						if (radius != 0.0f)
						{
							vector3f offset;

							offset.i = *(real *)(bsp + 0x1c4) - position->x;
							offset.j = *(real *)(bsp + 0x1c8) - position->y;
							offset.k = *(real *)(bsp + 0x1cc) - position->z;

							real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;

							if (distance_squared > radius * radius)
							{
								real distance = (real)sqrt(distance_squared);
								real scale = (distance - radius) / distance * rate;

								linear_velocity.i += offset.i * scale;
								linear_velocity.j += offset.j * scale;
								linear_velocity.k = offset.k * scale + linear_velocity.k * damping;
							}
						}
						function_b77d0(vehicle_index, &linear_velocity, NULL);
					}
				}
			}
		}
	}

	if (g_4e6948->mode != 4 && ((*(dword *)(definition + 0x1ec) >> 6) & 1))
	{
		byte *globals = *(byte **)((byte *)g_4e034c + 0x144);

		function_ba1d0(vehicle_index, &linear_velocity, NULL);
		if (0.0f - *(real *)(globals + 0x5c) > linear_velocity.k)
		{
			for (long child_index = *(long *)((byte *)vehicle + 0x10); child_index != NONE; )
			{
				s_vehicle_header *header = VEHICLE_HEADER_GET(child_index);
				s_vehicle *child = header->vehicle;

				if (((1 << child->object_type) & 1) && !((child->flags_10a >> 7) & 1))
				{
					s_type_1e6529 damage;

					damage.material_index = NONE;
					function_d6660(&damage, *(long *)(globals + 0x28));
					function_d7b80(&damage, child_index, NONE, NONE, NONE, NULL);
				}
				child_index = *(long *)((byte *)child + 0xc);
			}
		}
	}

	SET_FLAG(vehicle->flags_134, 23, vehicle->control_flags & 1);
	if ((vehicle->flags_134 >> 23) & 1)
	{
		if (1.0f > vehicle->boost)
		{
			vehicle->boost = *(real *)(definition + 0x25c) * g_510c54->rate + vehicle->boost;
			if (vehicle->boost > 1.0f)
				vehicle->boost = 1.0f;
			changed = true;
		}
	}
	else if (vehicle->boost > 0.0f)
	{
		vehicle->boost = vehicle->boost - *(real *)(definition + 0x25c) * g_510c54->rate;
		if (!(vehicle->boost > 0.0f))
			vehicle->boost = 0.0f;
		changed = true;
	}

	bool fast = !((real)fabs(vehicle->speed) < *(real *)(definition + 0x214));
	bool alternate = (vehicle->flags348 >> 5) & 1;
	bool lit = (alternate ? vehicle->flags348 >> 1 : vehicle->flags348) & 1;

	if (fast != lit)
	{
		dword mask = fast ? 0xffffffff : 0;

		if (alternate)
		{
			long count = *(long *)(definition + 0x2f0);
			byte *light = *(byte **)(definition + 0x2f4);

			for (long i = 0; i < count; i++, light += 0x4c)
			{
				if (((*(dword *)(light + 4) >> 4) & 1) && *(long *)(light + 0x48) != NONE)
					mask &= ~(1 << *(long *)(light + 0x48));
			}
		}
		function_ba7f0(vehicle_index, NONE, 0, mask);
		if (alternate)
		{
			if (fast)
			{
				vehicle->flags348 |= 2;
				vehicle->flags348 &= ~1;
			}
			else
			{
				vehicle->flags348 &= ~2;
				vehicle->flags348 &= ~1;
			}
		}
		else
		{
			vehicle->flags348 &= ~2;
			if (fast)
				vehicle->flags348 |= 1;
			else
				vehicle->flags348 &= ~1;
		}
	}

	bool unattached = vehicle->parent_object_index == NONE &&
		(vehicle->havok_component_index == NONE || !(*((byte *)vehicle + 0xc1) & 1));
	bool idle = false;

	if (function_113e40(vehicle_index))
	{
		if (function_10f5f0(vehicle_index) == 0x400000c)
		{
			idle = true;
		}
	}
	else
	{
		idle = true;
	}
	if (!idle || unattached)
	{
		changed = true;
		function_bba20(vehicle_index);
	}

	long names[3];

	names[0] = 0x7000101;
	names[1] = 0x7000101;
	names[2] = 0;

	bool result = function_e6830(vehicle_index);

	result |= function_111650(vehicle_index, names);
	vehicle->unknown3bc = NONE;
	vehicle->unknown3c4 = NONE;
	vehicle->unknown3c8 = NONE;
	vehicle->unknown3cc = NONE;
	function_b9ef0(vehicle_index, &vehicle->unknown3d0);
	return result | changed;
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
// score 9 (was 9): the cross is now retail's; left: the two VEHICLE_GET lookups' SIB order (2), the three
// reloads after the overlay-kind loop (3) and the forward-speed sum's first two products (4).
// MiniMax R (11-06): no new form, no lower score (9); the flat sum keeps (i + j) + k here for every term order and
// operand orientation and for the array-member spelling too, while a compile-only probe of the same expression
// gives retail's (k + j) + i order when the three products have fresh component nodes.
// Earlier at 13: Graph-loop scope fixes constructor/load scheduling; header SIB forms, join reload
// order and cross/dot operand ranks remain.
// Earlier at 40 (was 44): the overlay lookups now call 0x1cb9d0 directly (each gets its own result home: frame 0x9c as
// retail) and the spin fractions are one ternary each (kept in xmm0 to the push). Left: retail inlines the state's
// channel-play routine (0x1cb490) at every set, so its id is loaded before the graph test and NONE stays in EDX
// (ours: EAX), which moves the iterator/channel init, the kind-loop value/counter homes and the cross block; and VC
// folds `x * 0.5f + 0.5f` to `(x + 1) * 0.5` where retail multiplies first.
// Round 182: the forwarding wrapper replaced by the direct call 383 (kept); the ternary spin fractions 371 (kept);
// overlay fields typed as animation ids 383 (identical); up/forward pointer locals for the cross 370 (one-use);
// `(real)(x * 0.5f) + 0.5f` 393; each overlay read into a local first 476; the function channel declared before the
// iterator 371; the kind value at loop-body scope 371. Diagnostic: the channel-play routine called at each set and
// forced inline in its header 327 (first block then exact), but 0x1101e0/0x16760c lose their out-of-line calls; this
// file is /Ob1, so a plain call stays out of line (flags lead).
// Earlier at 409: frame 0x88 versus 0x9c, returned-id temporaries and channel/count homes differ.
// Existing speed helper forced inline 468; with cross helper 470; channel role names 468/470;
// single final speed clamp 472, with cross 450, role names 472/450. Both directional limits
// retained at entry: original/clamp 446/424; with cross 409 (kept)/412.
// Round 426: separate returned-id values for each of the six overlays 408 each; all six 408; all with the loop id 434. Original body restored; frame remains 0x88.
// Round 103 (kept, 371 -> 40 at retail's 2027 bytes): each set through the existing channel_play, with
// channel_play and channel_start marked `inline` at their definitions (this /Ob1 file can then expand them as
// retail does; their other callers, 0x1101e0 and 0x16760c included, keep their out-of-line calls) 313 alone;
// the speed fraction's half product named (VC turns `x * 0.5f + 0.5f` into `(x + 1) * 0.5f`) 393 alone, with
// its clamp once at the return, the reverse limit read first and the kind loop clamping its named value in
// place 414 alone (2011 bytes) and 364 with channel_play; the function channel declared after the iterator
// setup 365; the steering dot as `left.k * v.k + v.j * left.j + left.i * v.i` 40 (written i, j, k with the
// velocity first 365; through dot3f either way 372). Left: the two VEHICLE_GET lookups' SIB order, the reloads
// after the overlay lookup (retail state, graph, vehicle index; ours vehicle index first), two of the cross
// product's six terms load the other operand first, and the iterator/channel setup before the function loop
// (retail stores the graph index early and the iterator's NONE fields before the channel's). Tried at 40: the
// forward-speed i term's operands swapped 40 (identical); dot3f for the forward speed 42; cross3f_staged on
// the earlier 42 form 42 (identical); the iterator's 0x28 word before next_index 40 (its two stores then in
// retail's order); the function channel declared before the iterator 44, right after it (before the setup)
// 44; the iterator's NONE fields before its floats 40.
// Coordinator review (lane 8 r103): the lane's 40 named each half product in a one-use local (`real half`),
// kept only with a match; without them 356. Writing the half product into the result (and the loop's value)
// first and adding 0.5f in a second statement keeps VC from refolding it, 44 with no new local (kept).
// Round 44 (lane 11): the iterator initialized by a constructor of s_graph_iterator3c (mem-init list in member
// order, the animation id's own constructor between index and the 0x28 word, floats typed real) 40 (kept, shared
// with 0xf6670: the iterator's stores are then retail's 0x6c/0x8c/0x90/0x92/0x94/0x96 order); on it: the function
// channel declared before the iterator 44 (twice, before and after the real-typed fields); linear_velocity
// declared first 40, `i` declared first 40, the cross result declared at the block top 40 (all identical code).
// Left: retail schedules the graph index load and the iterator's NONE stores before the channel's NONE stores.
// Round 13 (lane 17), at 44 (left: the two VEHICLE_GET SIB orders 2, the three reloads after the overlay block 3,
// the cross 8 and forward-speed dot 4 operand orders, the iterator/channel setup 27): the iterator given a
// constructor in its header (mem-initializers in member order with the 0x28 field as a short, floats in the body;
// 0xf6670 drops its copy of the init, stays 286; 0x1dceb0 still matches) 40: the iterator's NONE stores then come in
// retail's member order and the cross's two up.i products load retail's operand, but every channel store still
// precedes the graph-index load (retail loads it right after the channel's three zero words) and the iterator stores
// follow it; on that: one forward pointer for the cross and the forward-speed dot 48, `state` declared at function
// scope (assigned before the channel) 40, `left` declared at block scope 40, the forward speed passed straight to the
// fraction (no `speed` local) 40. Diagnostics: `iterator.animation_id = c_type_709360()` after the index 149 (a
// temporary copy); the function channel declared before the iterator 44; the sum's source order is ignored (VC
// always forms (i + j) + k here, retail keeps k, j, i).
// J222: Complete up/forward/both cross inputs 404/420/442; twice-read header address 525, with up/forward/both
// inputs 533/532/554; next graph produced before constructors and after each iteration 142 (exact-only). All
// original executable source restored; no calibrated loss.
// M283: Frame 0x9c and extent agree; first +0x2d is header SIB ownership, with join reloads and constructor/graph scheduling still different.
// Native header ordinal long with normal/early iterator/early channel/both constructors 114/518/552/530;
// word ordinal with the same lifetimes 205/527/590/561. All eight bodies restored; original 40 retained.
// Round 250: native value construction for channel/iterator/function-channel, seven subsets 40 each;
// graph-only iterator/channel scope 13 plain, 2027 bytes; remaining SIB/reload/cross/dot ranks.
// Round 253: First/second header access and failed-admission-return subsets 1/2/4/3/5/6/7:
// 17/13/13/17/17/13/17; staged cross on graph-only workspace 13. All bodies restored;
// frame/constructors agree, header SIB, join reload and cross/dot ranks remain.
// P255: Existing object getter at both/first/second headers 17/13/17; paired dot helpers
// 361, with both/first/second getters 365/361/365; reversed paired dots with both getters
// 365. Original body restored; header SIB, join reloads and cross/dot ranks remain.
// J239: actual table-base capture 521; separate refresh/publication ordinals 17; bounded short ordinal 384; base with separate ordinals 521; base with short ordinal 506; separate short ordinals 384; all three 506; sequential animation-ID output cursor 17; coordinated kind-getter inline declarations 13. Original body and declarations restored.
// Round 92: raw byte-addressed first/second/both headers 13/13/13; refresh scope 13; const vehicle/graph/state
// pointers 13; value-initialized cross output 13; three-statement forward sum 11, with reversed final i product 11;
// k+j initializer plus i 15. NOT kept: the two-point staged gains are below the retention threshold. Original body
// restored; header SIB, join reloads, shared cross loads and the final forward i load remain.
// Round 43 (lane 17, fast): the overlay-kind loop with its own counter 17 (the cross's up.i products then load
// forward: the product operands follow numbering); both small loops with for-scoped counters 17; the overlay
// fields declared as animation-id arrays in s_vehicle 13 (identical); the overlay channel declared before `state`
// 32; the forward speed as dot3f(velocity, forward) 15. Original body restored.
// Round 92 (lane 9): the two definition-period arms' one-use `value` locals written in their calls 9 (kept: the
// cross's six products then load retail's operands); `model` written into the graph lookup 13, `speed` written into
// the call 13, any two of model/speed/the arm values 9 (the cross follows the count of named locals: dead pointer
// locals, diagnostic, give retail's cross for three counts in eight). The forward speed as three statements (`speed =
// k term; speed += j term; speed += i term`) 7, only its i term's operands left (not kept: a += split of a float sum);
// all 48 one-expression term orders and operand orientations 9. On the 7 form: the overlay update block as an inline
// or forceinline helper 7, the kind loop with its own counter 11, through a pointer cursor 451, as do/while 508,
// through a named kind value 52, the graph index named for the test and the store 11, the i term named/written
// `speed = speed + ...`/`... + speed`/`*=` staged 7 each. Diagnostics: the SIB order flips only when two whole
// overlay arms go; a test block before, inside or after the kind loop never gives retail's reload order; extra
// float/int statements in the arms or the kind loop break the length. channel_play as `&&`, two returns or a
// ternary unmatches 0x1cb490 itself (16/20/20); channel_start without its graph-index local unmatches 0x1cb410 (7).
// Round 68 (lane 13), at 9: the permuter (600 s, 66 tries) found nothing better; the callbacks given a local copy
// of the vehicle index 13 (the cross products flip, the reloads stay); the forward-speed local renamed 9;
// VEHICLE_GET as pointer arithmetic (base + index) 9; the second / first lookup through
// VEHICLE_HEADER_GET(...)->vehicle 9/9 (all identical code). Retail reloads state, graph, then the vehicle index
// after the kind loop (the reverse of the order the update block clobbers EDI, EBX, ESI); ours the index first.
// Round 78 (lane 10, fast): dot3f(&vehicle->forward, &linear_velocity) for the forward speed 11 (the sum then
// runs (j + k) + i and the i term still loads forward.i), dot3f(&linear_velocity, &vehicle->forward) 11 (same
// code); a forward pointer for the speed terms 15 (one-use; the cross products flip too); the graph through
// graph_tag_get(*(long *)(model + 4)) 9 (same code); both dots through dot3f 365 (2011 bytes).
// Round 95 (lane 9), at 9: 9-16 unused locals at the top (9/12/16 at the end) never move the SIB pair, the
// reloads or the forward-speed sum (only the cross, period 8); the forward speed grouped k+(j+i) 9, k+(i+j) 9,
// i+(k+j) 11, (k+i)+j 11, (j+i)+k 9, j+(k+i) 11; a forward pointer for its three reads 15 (the sum then (j+k)+i,
// the i term retail's at +1 local, 13), eight term orders on it 13 each; one forward pointer for the cross and the
// speed 17; a named header pointer for the first lookup (0xef4f0's form) 13, for both 13 (SIB unchanged). Matched
// 0xeeb80 gets retail's data-first SIB from the same two lookup lines.
// Round 84 (lane 10, fast), at 9: the graph/state guard as an early return 9 (same code); the forward speed computed
// once before the guard 508 (2043 bytes: VC computes it eagerly, no sinking into the arm); both lookups indexed by
// `(word)vehicle_index` 178 (2011 bytes); vehicle_speed_fraction plain `inline` 581 (1803 bytes, out of line under
// /Ob1); the update test written `vehicle->unknown400 != state->graph_tag_index` 10.
// Round 173 (m3 lane 5, fast), at 9: by-value copies for the forward speed (the copies are materialised, not
// scalar-replaced): the forward vector 317 (2055 bytes), the velocity 321 (2059), both 357 (2087), the forward copy with
// i, j, k terms 317; one named absolute index for both lookups 13 (SIB unchanged, the cross flips); a velocity pointer for
// the forward-speed terms 13 (one-use; only the cross flips); the arm-1 dot through
// dot3f re-measured 376 (2007). Diagnostic: a vehicle-index copy declared after `state` for every callback 13 (the reload
// order stays, so it does not follow symbol order; the cross flips).
// Round 117 (m3 lane 12, fast), at 9: the model tag read through the typed object definition 9 (same code, kept);
// the forward speed grouped `(k + j) + i` explicitly 11 (the sum then (j + k) + i, the i term unchanged); `(real)`
// casts on its three products 9; the vehicle index parameter as `dword` 9; `speed` declared at the overlay block's top
// and assigned in the arm 9 (all three the same code).
// Round 192 (m3 lane 4, fast), at 9: the forward speed through the new vehicle_forward_speed helper (a forward pointer and a
// speed local; 0xef870 uses it) 11 (the sum becomes (j + k) + i and its i product flips); the graph and animation-state
// tests as nested ifs 9; `state` declared first at function scope 9; `graph` declared first at function scope 9; the file's
// vehicle_cross for the left vector 9 (all four the same code). Diagnostics: 1/2/3 dead inline-helper locals at the top or
// before the state lookup 13/13/17 (only the cross and forward-speed products move; the SIB pair and the three reloads
// never do, so they are not a numbering phase).
// Round 121 (m3 lane 9, fast), at 9: the update test split into nested ifs (graph index first, then both ids) 9 (same
// code); a named `period` local for the definition's +0x20c read in each engine-overlay arm 133; the function channel's
// byte read into a `long value` 92. No other untried natural form found for the header SIB pair or the three reloads.
// Round 125 (m3 lane 9, fast), at 9: the forward speed as its k term then `+=` the j and i terms 9 (the sum then k first,
// j/i swapped, the i term still forward-first; a += split either way); linear_velocity declared first 9; the four
// top-level pointers `*const` 9; the final overlay loop testing NONE with `continue` 9; the forward speed written
// straight into the fraction call (no `speed` local) 9 (all but the first the same code).
// Round 129 (m3 lane 12, fast), at 9: the function channel's byte read at each use (no `value` local) 9; `i` declared
// at function scope 9; the overlay channel and `i` at function scope 613 (2117 bytes: the channel is built before the
// graph test); the final loop's value as `value = PIN(value + 0.5f, 0.0f, 1.0f);` after the half product 61 (2035
// bytes); the overlay channel declared before `state` 28. Diagnostics: one more in-loop use of the vehicle index (a
// NONE test in the final loop) leaves the three reloads in our order (53); one more in-loop graph use moves the
// vehicle index to EBX at entry (117).
// Round 110 (m3 lane 1, fast), at 9: the first lookup through the file-idiom pool copy (`s_record_pool *objects =
// g_4e0300;`, as matched 0xe8720 has it) 13 (the SIB pair stays, the cross flips); the vehicle through the existing inline
// getter `(s_vehicle *)havok_object_get(vehicle_index)` at the first lookup 9 (same code), the second 13, both 13; the
// function channel declared with the overlay channel at the block top 552 (1943 B, its constructor moves). Matched
// 0xeeb80 keeps its scaled index across calls too and is data-first like retail, so the CSE of the index is not the SIB
// lever.
// Round 100 (m3 lane 13, fast), at 9: both vehicle lookups through one pool copy (used twice, not propagated) 484 (2004
// bytes: the copy stays in a register and the second lookup skips the global reload); the second lookup alone through
// its own pool copy (the per-lookup idiom of 0xe8de0) 13 (only the cross flips; SIB, reloads and sum stay); the vehicle
// pointer refreshed after the velocity call and tested through it 500 (1993 bytes); the kind loop bounded with `!=` 10;
// the final overlay loop with its own for-scoped counter (the kind loop keeping the shared one) 13.
// Round 128 (m3 lane 16, fast), at 9: the forward speed through one-use forward and velocity pointers, terms i, j, k
// or k, j, i, 15 each (the sum then (j + k) + i and the cross flips; the source order is ignored); the vehicle index
// parameter `long const` 9; every callback call as `(*callback)(...)` 9 (both the same code); the velocity call's
// index read once through the parameter's address 13 (only the cross flips).
// M3 lane 8 r188 (fast), at 9: the forward speed with the forward vector bound by `const &` 15 (the sum then (j + k) + i,
// the cross flips); with the velocity bound by `const &` too 15; arms 4 and 5 through a shared inline period-fraction
// helper 9 (same code); a trivial `valid()` accessor on the animation-id type for the seven overlay tests 9 (same code);
// the six overlay stores through one pointer to the overlay array 17. The compile-only screen of this file does not
// reproduce this function (its callees' conventions come from other files), so the forms were measured one at a time.
// M3 lane 9 r143 (a reduced-link LTCG screen of this file, exact against the fast build): the eight callbacks given a local
// copy of the vehicle index 12; the first lookup through a named `vehicle_index & 0xffff` local 12 (0x100130's lever for
// the reverse order) and every callback passing 0 or the velocity call passing 0 (diagnostics) all keep the header lookup
// offset-first; deleting the update block, either loop or any one overlay arm (diagnostics) never flips it either.
// M3 lane 1 r128 (fast), at 9: the first lookup through a reference-bound header table (0xb9b90's data-first lever)
// 486 (the table load moves above the pushes, the SIB pair stays offset-first); redundant parens in the forward-speed
// sum around its k product once/twice/three times 9/9/9, around its i product 9, its j product 11, the k+j pair 11;
// one to three pairs around overlay 1's quotient (a float operation ahead of the sum) 9/9/9 (no effect: the sum's
// grouping and the i term do not follow these parens); the eight callbacks through a reference-bound vehicle index 17;
// `state` bound by const reference 46.
// M3 lane 16 r151 (fast), at 9: matched 0xeec90's shape (a forward pointer beside the lookups, overlay 1's cross through
// it, the forward speed as dot3f(&linear_velocity, forward)) 17; the forward speed's i term forward-first 9 (same code);
// overlay 1's dot as `left.k * v.k + left.j * v.j + left.i * v.i` 308; the engine-overlay tests as `0.0f < period` 9;
// the speed-fraction helper's three tests as `0.0f < x` 9.
// M3 lane 6 r210 (fast), at 9: the arm-3 forward speed through the header's basis_dot_xzy (forward, velocity) /
// (velocity, forward) 11/11; the kind loop on its own for-scoped counter 13; `linear_velocity` declared first, ahead of
// the lookups, 9; the model lookup folded into the graph's (no model local) 9; the forward speed grouped (i + j) + k,
// (j + k) + i and (i + k) + j 9/9/9 (all four the same code: the sum is reordered whatever the source grouping).
// M3 lane 4 r233 (h2m fast), at 9: overlay 1's left vector through cross3f_staged 9; overlay 1's dot through the header's
// basis_dot_xzy(&left, &linear_velocity) 378 (2007 B); cross3f_staged there with the forward speed as dot3f(&linear_velocity,
// &vehicle->forward) 11, as basis_dot_xzy(&vehicle->forward, &linear_velocity) 11; the final overlay loop bounded with `!=`
// 9; `i` declared ahead of the overlay channel 9. Reading: retail's reloads after the update block come in the order of
// the values' next uses (state for the channel test, then graph and the index as the callback's arguments are pushed).
// M3 lane 7 r203 (h2m fast), at 9: the forward speed as `k + j` then `speed += i` 11 (sum (j + k) + i), with the i term
// written forward-first 11; with one redundant paren pair around the k product 7 (the sum then (k + j) + i as retail's; left
// the i term's operand order, the SIB pair and the reloads; not kept: a `+=` split plus a paren pair is steering without a
// match), two or three pairs there 7/7; on that form any pair around the j product 11, and 0-3 pairs around the i term with
// either operand order never flip it.
// M3 lane 15 r121 (h2m fast), at 9: arm 3's speed fraction named 13; arm 2's speed fraction named 13; the graph and
// animation-state tests as two nested ifs 9 (same code); the second lookup written as the header-table subscript 9 (same
// code); the two small loops' counter `short` 384 (movsx per use).
// M3 lane 11 r144 (h2m fast), at 9. Diagnostics (reverted at once): the header lookups' base/index order is a symbol
// count regime, not a spelling: 120 or more extra named locals anywhere in the body (function scope, block scope or
// inside dead forced-inline helpers; 119 do not, 120 to 384 do) turn both lookups data-first as retail (7 left: the three
// reloads and the forward-speed sum); empty inline calls with none or one argument never count (240 of them), so only
// named locals do. Cutting the body down to any three blocks, or to the last four, also gives data-first, and that
// reduced body turns index-first again from 36 to 512 extra locals: the lookups are index-first inside a window about
// 500 symbols wide and this body sits 120 under its upper edge. Never moving them: 1-7 dead inline-helper locals before
// the graph test, the update test, overlay 0 or overlay 3 (13/13/17/13/13/9/9, the last 9 each); 1-8 extra common
// subexpressions; any one or two of the nine blocks removed; matched 0xeeb80 given this function's opening (model and
// graph lookups, the velocity call, the animation test joined to the graph test) stays data-first. Real forms: the model
// and graph lookups after the velocity call 128; the animation-state test ahead of the graph test 484 (2004 B); the
// velocity call ahead of the vehicle lookup 536 (2011 B: one lookup less); no explicit stack convention 9 (same code).
// Lead: the inlined animation helpers expanded eight times here carrying more named locals (15 each would do).
// M3 lane 11 r148 (h2m fast), at 9: the forward speed as dot3f(&linear_velocity, &vehicle->forward) 11 and as
// dot3f(&vehicle->forward, &linear_velocity) 11 (sum (j + k) + i, the i term forward-first); written velocity-first
// in i, j, k order 9 and in k, j, i order 9 (same code). Diagnostic: through a forced-inline or plain inline dot helper
// with its terms written k, j, i (either operand order) or i, j, k 11 each: every inline dot gives (j + k) + i, the
// direct sum (i + j) + k, neither retail's (k + j) + i.
// M3 lane 5 r236 (H2M_FAST), at 9: the forward speed started at `0.0f` and accumulated `+=` k, j, i terms 7 (the zero
// add folds; the sum is then retail's (k + j) + i and only the i product's operand order is left, with the SIB pair and
// the three reloads), the same with the i term written forward-first 7, with every term velocity-first 7 (not kept: 2
// points without a match, the known += split result); the three terms named (k_term, j_term, i_term, declared k, j, i or
// i, j, k) and summed k + j + i or i + j + k 17 each.
// M3 lane 7 r217 (H2M_FAST), at 9: overlay 1's dot with the other seven operand orientations of its k, j, i terms
// (left-first L / velocity-first V) LLL 308, LLV 33, LVV 369 (2011 B), VLL 29, VLV 368 (2011 B), VVL 361 (2011 B),
// VVV 376 (2007 B); the graph test's second lookup dropped (the first vehicle pointer's offset) 530 (2011 B).
// M3 lane 7 r219 (H2M_FAST), at 9: the kind loop counting down from 2, 133; as a while loop 508 (1946 B); the overlay-1
// value halved as `/ 2.0f` 9 (same code); the state looked up from a second VEHICLE_GET 465; the final loop's value declared
// at the loop body's top and assigned in the test 9 (same code); re-measured: the forward speed velocity-first k, j, i 9 and
// grouped (k + j) + i 11.
// M3 lane 5 r241 (H2M_FAST), at 9: the kind loop ahead of the six overlay finds 443 (2010 B); the graph-index store after
// the kind loop 465 (state is then reloaded first, as retail, but the index still before the graph); arm 3's forward
// speed through a fresh VEHICLE_GET pointer 397 (2039 B); `long i` and the overlay channel declared ahead of `state` 28
// (the state lookup moves ahead of the channel constructor); the graph test as `graph != NULL` 9 (same code).
// M3 lane 4 r261 (fast screen, 9). The three reloads after the update block are split pieces numbered in candidate
// order (a constant, the definition, the vehicle index, callback, user, graph, state) from the freed list 3, 2, 14,
// 56, 55, 54, 22: index 14, state 22, graph 54; retail's state, graph, index needs the index numbered highest. Forms:
// the final loop's clamp as an if/else-if pair 9 (same code); the kind loop's result named before the store 53; arm
// 2's speed fraction named 13; the forward speed as its i term then `+=` the j and k terms 9; the state's graph index
// named for the update test and the store 13; vehicle_speed_fraction reading the forward limit first 21, choosing one
// limit by the speed's sign 331 (2007 B). All restored.
// M3 lane 13 r159 (H2M_FAST), at 9. Reading (operand ranks): both dots' sums follow the velocity components' first-reference
// order in overlay 1's dot (k, j, i there); arm 3's i term loads forward.i first because its field address outranks the
// velocity local, and through a pointer local the offset-0 load ranks by that pointer's ordinal (high unless it is a
// multiple of 8). Forms: overlay 1's dot written i, j, k 11 (arm 3's k and j terms become retail's, overlay 1's sum
// flips) and j, k, i 21; arm 3 through `vector3f const &forward` 15, a `vector3f const *forward` 15 (also with `speed`
// declared first, or as dot3f(&linear_velocity, forward) / dot3f(forward, &linear_velocity), with or without the i, j, k
// overlay dot: 15 each); arm 2's fraction or overlay 1's value named 13 each; either named with the forward pointer 13
// (arm 3's i term then retail's; left the k/j order and two of overlay 1's cross products); on those, the model local
// folded into the graph lookup, both names, and the overlay dot in k,j,i / i,j,k / j,k,i / j,i,k orders 13-25.
// M3 lane 8 r240 (fast screen), at 9. Reading (operand ranks): arm 3's three products sort by the velocity components'
// ranks (k lowest, then j, then i, as overlay 1's dot first reads them), so the sum runs (i + j) + k; the forward
// loads (pointer plus offset) outrank every velocity leaf, so the i term loads forward.i first. Forms: arm 3 through
// basis_dot_xzy (forward, velocity) 11 and (velocity, forward) 11; `left` declared at the arm's top with the channel
// and the counter 9 (same code); the state test on the first lookup's pointer 530 (2011 B); arm 3 velocity-first with
// `(k + j) + i` grouped 11.
// M3 lane 14 r160 (fast screen), at 9. Reading of the operand ranking: the velocity components are numbered by their first
// reference in overlay 1's dot (left.k, vel.k, vel.j, left.j, left.i, vel.i) and arm 3's products rank by the forward
// field address plus twice the velocity's number, so arm 3 runs (i + j) + k; retail's (k + j) + i needs vel.k numbered
// above vel.j while overlay 1's own (i + j) + k needs its j product above its k product. Forms: overlay 1 through the
// header's dot3f (left, velocity) / (velocity, left) 376 / 376 (2007 B); both dots through dot3f in the four argument
// orders 365 each (2011 B).
// M3 lane 8 r244 (fast screen), at 9. Reading of the product ranks: a product's rank is a + b + min(a, b) of its two
// leaves' ranks, a sum adds its products in falling rank, and the velocity and `left` components are ranked by their
// first reference in overlay 1's dot (left.k, vel.k, vel.j, left.j, left.i, vel.i here), so arm 3 can only run
// (k + j) + i when vel.k is referenced after vel.i, which in turn flips overlay 1's own (i + j) + k unless left's
// components were ranked ahead of the velocity's in k, j, i order. Forms: overlay 1's cross folded into the dot (no
// `left`; velocity-first i, j, k, cross-first i, j, k, and k, j, i) 377 each (2007 B); overlay 1's cross through
// cross3f_staged with all 16 dot spellings (i, j, k or k, j, i terms, each term left- or velocity-first) best 9 (the
// kept spelling, same code), i, j, k left/velocity/left 11, the others 26-365; the same 16 on the plain cross the same
// scores (staged and plain cross give the same code here).
// M3 lane 3 r319 (h2m fast), at 9: the forward speed spelled forward-first i, j, k 9, k, i, j with the i term
// velocity-first 9, j, k, i 9, and the velocity-first i term then k, j 9 (all the same code); the final loop's clamp as an
// if / else-if pair 9 (same code).
// M3 lane 5 r256 (h2m fast, at 9): the function-channel loop's graph looked up once into a named pointer before the loop
// 141; overlay 4's period bound as `real const &` 13, both engine-overlay arms that way 13; the final loop's overlay
// bound as a `c_type_709360 const &` for its test and play 83; its half product written `0.5f * value` 9 (same code);
// re-measured: arm 3's terms velocity-first k, j, i 9, grouped (k + j) + i 11, `graph != NULL` 9, `state` as `*const` 9.
// M3 lane 6 r256 (h2m fast with caller 0xf0f50 MATCH, control 9). Rank reading (last reassociation pass): overlay 1's
// dot numbers its six leaves in spelling order (left.k 22, velocity.k 24, velocity.j 26, left.j 28, left.i 29,
// velocity.i 30) and each product loads the higher first; arm 3's forward loads are address nodes far above every
// velocity leaf, and its sum sorts by product rank, so (k + j) + i needs velocity.k numbered after velocity.j, while
// overlay 1's own (i + j) + k with its three operand orders needs its j product ranked above its k product: no order
// of one spelled expression gives both (the j unit would have to come before the k unit and still rank above it), so
// one of the six leaves has to be first mentioned outside the dot. Forms: overlay 1's cross written out as three
// assignments to `left` (rows i, j, k) 312, rows k, j, i 312, rows j, k, i 314, rows k, j, i with a forward pointer in
// arm 3 312 (the cross then reads the products in another order); overlay 1's dot spelled j term first 21
// (re-measured). All restored.
// M3 lane 14 r168 (h2m fast), at 9: a forward pointer in arm 3 with the terms spelled j, k, i 15 and i, k, j 15 (the
// spelling does not move the products); the speed written i, j, k with the velocity first in the i term 9 (same
// code); re-measured `graph != NULL` 9. Readings: the forward speed's three forward reads are raw two-node address
// sums (vehicle + 0x70/74/78), which outrank every local leaf, so the i term always loads forward.i first; retail's
// velocity-first i term needs forward.i as a plain leaf (a load through a pointer at offset 0, lowest level) with
// forward.k's level above forward.j's. The three reloads after the kind loop come out in ascending split-piece order
// (vehicle index #14, state #22, graph #54, numbers popped from the allocator's free list in parent order); retail's
// state, graph, vehicle index needs the vehicle index's piece numbered above both, which only a different count of
// split candidates or freed temporaries ahead of the split gives. All restored.
// M3 lane 15 r160 (H2M_FAST, control 9): the function-channel value's ternary written `value != 0xff ? ... : 1.0f` 15;
// overlay 1's +0x1f4 limit named ahead of the cross 13; the definition and the model pointers const-qualified 9 / 9;
// the velocity declared first, ahead of the vehicle lookup, 9 (the 9s the same code). All restored.
// M3 lane 12 r204 (fast screen with caller 0xf0f50 MATCH, control 9). Rank reading of the header SIB pair: both lookups
// add the shared scaled-index temporary (a cross-call common subexpression numbered about 1800, rank 0x1e040) and
// the pool's data read (a read at offset 0 through a pointer numbered 4 mod 8, rank 0x18008), so the index sorts first;
// the data read can never outrank that temporary, but a named offset (rank below 0x10400) sorts after it. Forms: the
// second lookup through a pool-pointer local declared after the velocity call 13, the first through one declared
// at the top 13 (the copy is propagated: same nodes, only the cross flips); the lookups' byte offset named once
// (`long vehicle_offset = (vehicle_index & 0xffff) * sizeof header`) and both lookups written through it 11 (the SIB
// pair is retail's, the cross flips), the offset for the first lookup only 13; LEAD 7, not kept (a lookup written out
// by hand, match-only, and a 2-point gain): that named offset for both lookups with the model lookup folded into the
// graph's (one named local fewer, so the cross is retail's again); left only the three reloads after the kind loop and
// the forward-speed sum. A forced-ranking search (40 decisions) on main's body: nothing below 9. Split reading on the
// lead: after the kind loop the allocator splits the vehicle index, the callback, the user, the definition, the graph
// and the state in that (candidate number) order, handing out pieces from a free list (3, 2, 14, 57, 56, 55, 23 there),
// so the vehicle index draws 2, the state 23 and the graph 55, and the reloads come out in ascending piece order (index,
// state, graph); retail's state, graph, index needs the index to draw a number above both, which only a different free
// list (the earlier float splits) can give. All restored.
// M3 lane 8 r254 (h2m fast with caller 0xf0f50 MATCH, control 9). Rank reading (last reassociation pass): arm 3's three
// products rank forward address (vehicle + 0x70/74/78, 8 apart) plus twice the velocity leaf, so its sum runs
// (k + j) + i only with the velocity's k numbered at or after its j (and its j at or after its i while forward.i is
// an address read); overlay 1's dot fixes all six leaves by its spelling, and of its 48 term and operand orders only
// the kept one gives overlay 1's own loads and sum, with velocity.k numbered before velocity.j: so a velocity component
// (or a `left` one) has to be numbered outside that dot. Forms: a `vector3f const *forward` declared with the graph and
// used in arm 3 13 (arm 3's i term becomes velocity-first, its j term moves ahead of k, and two of overlay 1's cross
// products flip), that pointer used by overlay 1's cross as well 17, declared right after the vehicle lookup 15; the
// kind loop on its own `long kind` counter 13, the final loop on its own counter (the kind loop's declared in its
// `for`) 13 (both: overlay 1's cross flips, the three reloads after the kind loop keep their order). All restored.
// M3 lane 2 r169 (reduced-image screen with caller 0xf0f50 MATCH, control 9): the six overlay arms' test and play
// through one file-local inline (`overlay.index != NONE && state->channel_play(channel, overlay, 0)`) taking the
// overlay by value 458 (2045 B, a copy per arm), the same as `__forceinline` 458, taking it by const reference 17 (2027 B:
// the cross and the forward-speed products flip, the SIB pair and the three reloads stay); the six overlays through
// one `c_type_709360 *overlays` pointer at every find and arm 506 (2043 B); that pointer with the by-value inline 531
// (2052 B). All restored.
// M3 lane 6 r264 (h2m fast with caller 0xf0f50 MATCH each run, control 9). Rank reading with a forward pointer (the
// 13 form): arm 3's i term is then retail's (the pointer's offset-0 read is a plain leaf under velocity.i) and the j
// and k products rank by their velocity leaf alone (forward address plus twice the leaf's number), so (k + j) + i
// needs velocity.k numbered after velocity.j; with overlay 1's own orders (velocity.i over left.i, left.j over
// velocity.j, velocity.k over left.k, sum i, j, k) the six leaves would have to be first mentioned in the order
// left.k, velocity.j, velocity.k, left.j, left.i, velocity.i, which no single spelled dot gives (left.k and
// velocity.j ahead of it would). Forms: the forward pointer and a velocity pointer both declared in arm 3 15; a
// function-scope velocity pointer for overlay 1's dot 310 (the pointer is kept in a register), with arm 3 through it
// as well 312, with the function-scope forward pointer too 312; the overlay channel declared after the update block
// 604 (2123 B). All restored.
// coldspear (12-02) walk against retail, fast build on r1131: 9 (unchanged), no behaviour difference found.
// Walked 0xf0760 against retail (frame 0x9c, 2027 bytes as retail): the model and graph lookups (graph
// through model + 4), the 0xba1d0 velocity call, the graph and animation-offset tests, the update test on +0x400 with
// both ids tested against NONE, the six overlay finds (0x1cb9d0 with 0x7000101 twice and the six set constants), the
// kind loop (3 stores at +0x41c), the six arms' tests and callback arguments (steering angle, the cross dot with
// +0x1f4, the speed fraction, the forward speed, the two +0x20c engine periods with 0 when not positive), the graph
// function loop (byte at +0x398 + index, 0xff -> 1.0f, else value * 1/255) and the final loop (value * 0.5 + 0.5
// pinned to 0..1, then the play test): constants, offsets, conditions, evaluation order and call arguments all agree.
// What differs is exactly the three register-level groups already listed: the two header lookups' SIB order, the three
// reloads after the kind loop (retail state, graph, vehicle index) and the forward-speed sum's first two products
// (retail's first product is forward.k * v.k and its i product loads the velocity first; ours the reverse). Nothing in
// this walk gives a new form; the coordinator's flag sweep covers the rest, and no @flags change was tried here.
// coldspear (12-02, second pass) fast builds on r1131 with the 0xef870 family (one-use PRIVATE inline accessors,
// staged helpers, dot helper), 0xf0f50 stays MATCH in all of them, 52 variants, none below 9, nothing kept. Scores:
// cross3f_staged at overlay 1's cross 9; that with the speed as dot3f(&velocity, &forward) 11, as dot3f(&forward,
// &velocity) 11. By-value field accessors (no change, 9): forward limit (+0x1f4) 9 / with staged cross 9; engine
// period (+0x20c) in overlay 4's test 9; steering angle 9; vehicle->speed 9; unknown288[i] 9; the function channel's
// byte 9; the definition getter 9; the graph lookup through an accessor 9; one, two or all three forward components
// through by-value accessors in the speed sum 9 each, with staged cross 9. Pointer accessors: the vehicle lookup at
// the first lookup 9, at the second lookup 13, at both 13; a header-pointer accessor at the first 9, the second 9;
// state's graph index through an accessor 13, with staged cross 13, at the store 13; the animation state fetched
// through the lookup accessor 465; a forward-pointer accessor (`vector3f const *`) as dot3f(&velocity, accessor) 11,
// as a local with the speed in all eight term orientations 15 each, called three times in the sum in four
// orientations 9 each; an up-pointer accessor in the cross 9, with staged cross 9; a forward-pointer accessor in the
// cross 9; up and forward accessors in the cross with the dot form 11, with staged 11, forward accessor with the
// second-lookup accessor 15, with the graph-index accessor 15. Value helpers: the final loop's value in one inline
// 61 (2035 B); the function channel's fraction in one inline 9; the two engine fractions in one inline 9; overlay
// 1's quotient in one inline 376 (2007 B). The accessors that return a value cost no symbol, and the ones that
// return a pointer or take the state move the cross and the speed sum but never the SIB pair or the three reloads,
// so they are not the lever here as they were for 0xef870.
// coldspear (12-03) helper and type walk, fast build on r1202: 9 (unchanged), nothing kept. The `@retail 0xf0760`
// marker had been joined to the end of the note line above, where the checker does not see it; it is on its own
// line now.
// Type forms, all 9 with the same code: a file-local definition view (forward limit +0x1f4, engine period +0x20c) for
// the three reads, a model view (graph index +4) for the graph lookup, and both. The named-offset form (`long
// vehicle_offset = (vehicle_index & 0xffff) * sizeof(s_vehicle_header)`, both lookups through `g_4e0300->data +
// vehicle_offset`) gives retail's SIB order at 0xf078b and 0xf07e5 but flips the cross products (0xf0b8f..0xf0bc6): 11;
// with the model lookup folded into the graph lookup 7 (left: the three reloads after the kind loop and the forward
// speed's first products); with the typed views added to the 11 form 11. On the 7 form the forward-speed sum with the
// j term velocity-first 7, all terms velocity-first 7, all forward-first 7, dot3f(&linear_velocity, &vehicle->forward)
// 9. The 7 form hand-writes the lookup and names a computed offset, so it is match-only and was not applied.
// M3 lane 13 r194 (fast screen with 0xf0f50, 0x1cb3b0, 0x1c6560, 0x1cb410, 0x1cb490 and 0x1c6470; control 9; body
// unchanged). Tested whether the symbols this body is short of come from the helpers in the branches that the
// constant flags remove from the eight channel expansions: `inline` on the definitions of 0x1cb3b0 and 0x1c6560 9
// (same code, all five callees still MATCH), on 0x1cb3b0 alone 9, on 0x1c6560 alone 9 (same code each);
// diagnostics, both `__forceinline` 490 (2029 B, 0x1cb410 326, 0x1cb490 21), 0x1cb3b0 alone `__forceinline` 518
// (1993 B). Reading: a plain inline callee in a branch the constant flags remove is never expanded, and the
// expanded forms grow the frame past retail's 0x9c, so retail did not expand them either. Retail's two tag lookups
// in the opening are index first like ours; only the two vehicle-header lookups, whose scaled index is shared
// across the velocity call, are data first. Left as before: the lookup pair (2), the three reloads after the kind
// loop (3), the forward-speed sum (4).
// M3 lane 4 r307 (reduced-image screen with caller 0xf0f50 MATCH each run; control 9). Lane 12 r204's 7 lead rebuilt
// (the lookups' byte offset named once and both vehicle lookups through it, the model lookup folded into the graph's;
// first difference +0x1dd, the three reloads after the kind loop, then the forward-speed sum) and measured on it: a
// `vector3f const *forward` for arm 3's three reads 13 (the i term still loads forward.i first, overlay 1's cross
// flips); the kind loop on its own for-scoped `kind` counter 11; `state` declared at function scope and assigned 7
// (same code); `i` and the overlay channel declared ahead of `state` 26. Diagnostic: 1 to 48 dead copy-chain probes
// at the top of that 7 form 11 11 15 11 11 7 7 11 11 7 7 7 7 (k = 1-6, 8, 10, 12, 16, 24, 32, 48), never below 7 and
// always first at +0x1dd, so the reload order after the kind loop is not a symbol-count state there either. Body
// unchanged.
// M3 lane 15 r192 (fast screen with caller 0xf0f50 MATCH each run; control 9): `vector3f left;` declared at function
// scope beside the velocity 9; overlay 1's dot grouped `k + (j + i)` 9; its quotient added as `1.0f + q` 9 (the three
// 9s the same code); arm 3's forward speed through a `vector3f const &` bound to the velocity 13 (the cross flips,
// SIB pair and reloads stay); overlay 1's dot spelled k, i, j 27. Body unchanged.
// M3 lane 11 r210 (fast screen with caller 0xf0f50 MATCH each run; control 9). Rank reading: the forward members load as
// height-2 nodes and the velocity members are height-1 locals, so each forward-speed product sorts forward first; retail's
// i product has the velocity first. Forms: the shared counter declared at the function's top 9; declared first in the
// animation block 9; arm 3's speed passed straight to the fraction 9 (the three 9s the same code); the channel declared
// ahead of `state` 28; the channel declared at the function's top 615 (2118 B). Body unchanged.
// M3 lane 7 r274 (fast screen with caller 0xf0f50 MATCH each run; control 9). Rank reading: each vehicle lookup's final
// add sorts two level-1 temporaries, the scaled index (0x1e040) above the pool data (0x18008), so the index comes first;
// matched 0xeeb80 keeps its data operand a level-2 load (0x10204b6) above its index temporary (0x13040), which gives
// retail's data-first order. Here the data load is shared by both lookups across the 0xba1d0 call. The colouring pieces
// after the kind loop are numbered vehicle index, state, graph, and the three reloads follow that order; retail's needs
// the index's piece last. The forward-speed products sort forward first (forward loads level 2, velocity level 1) and
// the sum orders i, j, k by the velocity components' weights (0x3c0, 0x340, 0x300). Forms: the animation state written
// out (byte pointer plus the vehicle's offset) instead of the inline getter 9; one `vector3f const *` to the velocity
// for overlay 1's dot and the forward speed 312; the written-out state with the forward speed as
// dot3f(&vehicle->forward, &linear_velocity) 11; a pointer to the overlay array for the six stores 17; the written-out
// state with the three-statement forward speed 7 (the same as that form alone, re-measured 7: only the i product's
// operand order is left with the lookups and reloads; a `+=` split, kept only on a match). Diagnostic: a dead self-store
// of the pool's data field at the top of 0xba1d0 (0xba1d0 0 -> 100) leaves this at 9, so the lookup order does not
// come from 0xba1d0's write summary. Body unchanged.
// M3 lane 8 r282 (H2M_FAST with 0xf0f50 and 0x1cc2d0 MATCH each run; control 9): the speed fraction written out
// in place in both speed arms (no helper; named limits and a `fraction` local, the clamp at the call) 9 (same
// code), in arm 3 only 17, in arm 2 only 13; the function-channel loop's graph through the existing
// `state->graph_get()` 9 (same code; it is expanded); both together 9 (same code). Body unchanged.
// M3 lane 15 r202 (fast screen with caller 0xf0f50 MATCH each run; control 9): the six overlay finds through the
// header's set-first wrapper `overlay_find(set, 0x7000101, 0x7000101)` 225 (2011 B); `graph` declared `*const` alone 9
// (same code); overlay 1's dot through basis_dot_xzy(&linear_velocity, &left) 378 (2007 B); the final loop's overlay
// read into a by-value `c_type_709360 overlay` for its test and play 147; arm 2's input speed named (`real speed =
// vehicle->speed;`, parallel to arm 3's) 13. A forced-ranking search over 40 reload-cut and flag decisions: none
// below 9. Body unchanged.
// @retail 0xf0760
void __stdcall function_f0760(long vehicle_index, vehicle_animation_value_callback callback, void *user)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	byte *model = g_4e3b44[((s_object_definition const *)definition)->model.tag_index & 0xffff].bytes;
	s_graph_tag *graph = (s_graph_tag *)g_4e3b44[*(long *)(model + 4) & 0xffff].bytes;
	vector3f linear_velocity;

	function_ba1d0(vehicle_index, &linear_velocity, NULL);
	if (graph && VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
	{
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
		if (VEHICLE_OVERLAY(vehicle, 0).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 0), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle->steering_angle, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 1).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 1), 0))
		{
			vector3f left;

			cross3f(&vehicle->up, &vehicle->forward, &left);
			callback(vehicle_index, graph, &channel,
				((left.k * linear_velocity.k + linear_velocity.j * left.j + left.i * linear_velocity.i) /
					*(real *)(definition + 0x1f4) + 1.0f) * 0.5f,
				0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 2).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 2), 0))
		{
			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(vehicle->speed, definition), 0.0f, 1.0f,
				user);
		}
		if (VEHICLE_OVERLAY(vehicle, 3).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 3), 0))
		{
			real speed = vehicle->forward.k * linear_velocity.k + vehicle->forward.j * linear_velocity.j +
				linear_velocity.i * vehicle->forward.i;

			callback(vehicle_index, graph, &channel, vehicle_speed_fraction(speed, definition), 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 4).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 4), 0))
		{
			callback(vehicle_index, graph, &channel, *(real *)(definition + 0x20c) > 0.0f ?
				vehicle->unknown360 / *(real *)(definition + 0x20c) : 0.0f, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, 5).index != NONE && state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, 5), 0))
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
					byte value = ((byte *)vehicle->unknown398)[iterator.index];

					callback(vehicle_index, graph, &function_channel, value == 0xff ? 1.0f : value * (1.0f / 255.0f), 0.0f,
						1.0f, user);
				}
			}
		}
		for (i = 0; i < 3; i++)
		{
			if (VEHICLE_OVERLAY41C(vehicle, i).index != NONE)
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
void __stdcall function_f1380(vector3f *velocity, vector3f const *a, vector3f const *b, real aligned_limit,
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

/* the physics of type 3 vehicles (the hovering ones): forces toward the
   desired speeds along the facing, its left and its up, friction where a
   control is idle, and a torque that turns the vehicle to face its
   facing, banked into its turns */
// score 672 (was 672): earlier 682; current transform position cleared as one twelve-byte region; native
// has three consecutive four-byte zero stores. Frame 0x100 versus 0xfc and scalar/vector homes remain.
// M3 lane 15 r138 (H2M_FAST; frame map: retail stores the three mass products into the cells 0x04-0x0c the angular
// velocity leaves after its call, loading the mass field once into a register as `mass * (f * f)`, and reads the
// field again for each of force and torque at the end, `mass * x`; ours keeps a mass local live to the end, the extra
// cell): the mass field read at each use, no local, 693 (frame 0xfc, first difference +0x66); that with the transform
// position as three zero stores 676 (3248 B); the three zero stores alone 682; the mass local for the products and
// two vector3f_scale calls on the field at the end 710 (frame 0xfc, register-masked aligned diff 485 lines against
// 511); that with the three zero stores 707 (3244 B, aligned 438). Left on those: the acceleration scale's and the
// velocities' homes and the 1.0 constant in XMM6 against retail's XMM7.
// MiniMax S (11-20): no new form, no lower score (672): the frame is 0x100 where retail has 0xfc; the two vector3f_scale calls on the mass field recover retail's frame and its first difference but score 710.
// MiniMax I (11-19): no new form, no lower score (672): the frame is still 0x100 against retail's 0xfc, the float chain still sits in xmm5/xmm6 against retail's xmm6/xmm7 and the float local at +0x20 against +0x34, and the transform position is still cleared as one twelve-byte region where retail uses three four-byte zero stores; the two leads that reach retail's frame (the mass field read at each use and the final force and torque scaling) each score worse, so the body stands.
// MiniMax H (11-20): no new form, no lower score (672): the frame is 0x100 against retail's 0xfc, one dword more, and the homes are not one uniform shift (retail's dt at 0x10, the linear-velocity address at 0x14, the acceleration scale at 0x34, the maximum speed at 0x3c and the angular-velocity address at 0x44 against ours at 0x20, 0x38, 0x58 and 0x68), so no single local accounts for the gap; the permuter tried sixteen forms in 523 s without a gain.
// MiniMax R (11-20): no new form, no lower score (672, 3244 bytes, retail 3244): the frame is 0x100 against retail's
// 0xfc and the homes are not one uniform shift (retail's dt at 0x10, the linear-velocity address at 0x14, the
// acceleration scale at 0x34, the maximum speed at 0x3c and the angular-velocity address at 0x44 against ours at 0x20,
// 0x38, 0x58 and 0x68), so no single local accounts for the gap; the transform position is still cleared as one
// twelve-byte region where retail uses three four-byte zero stores, and the float chain still sits in xmm5/xmm6 against
// retail's xmm6/xmm7.
// MiniMax I (11-19): no new form, no lower score (672): the frame is still 0x100 against retail's 0xfc, the float chain still sits in xmm5/xmm6 against retail's xmm6/xmm7 and the float local at +0x20 against +0x34, and the transform position is still cleared as one twelve-byte region where retail uses three four-byte zero stores; the two leads that reach retail's frame (the mass field read at each use and the final force and torque scaling) each score worse, so the body stands.
// MiniMax H (11-20): no new form, no lower score (672): the frame is 0x100 against retail's 0xfc, one dword more, and the homes are not one uniform shift (retail's dt at 0x10, the linear-velocity address at 0x14, the acceleration scale at 0x34, the maximum speed at 0x3c and the angular-velocity address at 0x44 against ours at 0x20, 0x38, 0x58 and 0x68), so no single local accounts for the gap; the permuter tried sixteen forms in 523 s without a gain.
// MiniMax S (11-17): no new form, no lower score (672, was 672); our frame is still 0x100 against retail's 0xfc, the float chain still sits in xmm5/xmm6 against retail's xmm6/xmm7 and the float local at +0x20 against +0x34, and the two leads that reach retail's frame (the mass field read at each use, 676, and the final force and torque scaling through vector3f_scale, 710) each score worse, so the body stays as it is.
// MiniMax B (11-13): no new form, no lower score (682): our frame is 0x100 where retail's is 0xfc (our mass local takes
// the extra slot); the lead that reads the mass field at each use reaches retail's frame but only scores 676, under the
// eight-point bar, and the entry XMM numbering, the maximum speed product's operand form and the force/torque scheduling
// remain.
// MiniMax G (11-12): no new form, no lower score (682); the mass field read at each use (no mass local) gives retail's
// frame 0xfc at 676 and 3248 bytes, and the reciprocal declared after the first clamp reaches 674 only by moving that
// declaration; left: the frame, the acceleration scale, linear and angular velocity and maximum speed homes, retail's
// 1.0 in XMM7 and the maximum speed product's operand order.
// MiniMax B (11-11): no new form, no lower score (682): the frame is still the first difference and every slot under
// it is displaced with it; I found no spelling of the projected-speed sums that moves the frame.
// MiniMax R (11-06): no new form, no lower score (730); the permuter (600 s, 40 tries, seed 5501) gave best 709 differing
// instructions against the 711 of the body, and its variants swap call arguments, so the file was restored; the column
// alignment puts the first differences at the frame (0x100 against 0xfc), the top slot
// (esp+0x108 against esp+0x104) and the first float home (esp+0x20 against esp+0x34).
// Earlier at 682 (was 682): earlier 699; Complete projected-speed running sums recover retail length 3244;
// Earlier at 682 (was 699). Complete projected-speed running sums recover retail length 3244;
// frame 0x100 versus retail 0xfc; scalar/vector/transform homes and force scheduling remain.
// Earlier at 699 (was 713): complete angular error in the torque output, then the existing in-place scale;
// 3229/3244 bytes, frame 0x100 versus retail 0xfc.
// Earlier at 713 (was 730): Native mutable turn multiplier restored; frame 0x100 versus retail 0xfc;
// scalar/vector homes and force/trig scheduling still differ; 3223 bytes (retail 3244).
// Earlier (730, was 676): frame 0x100, 3219/3244 bytes.
// Walked against retail 0xf2360-0xf3009 statement by statement (v1D, 2026-11-06): the arithmetic, offsets, conditions, callees
// and call arguments all agree with retail (constants checked by value in the XBE). Structure fixes: the damping-tick static is
// initialized once before the first friction test (retail 0xf27ba-0xf2818 tests and sets the guard before the speed test, not inside
// each branch: 811 for that alone); retail evaluates |speed fraction| - |turn| twice (0xf2b81-0xf2bc9), which MAX of the two
// vehicle_magnitude calls gives (same bytes as the written-out ternaries);
// the banked up vector stays in `up` and is copied into desired.up after desired.left is crossed (0xf2e2d-0xf2e79 copy [esp+0x20]);
// 0x142a60 writes a third transform (0xf2ed2: output at [esp+0xd8], inputs at 0xa4/0x70), so the relative transform is its own
// local. The friction clamp stays PIN: retail's 0xf28a4-0xf28b6 is the two compares PIN expands to; the same clamp written out as
// an if/else on the negated force gives 664 at 3246 bytes, but it is PIN's body by hand, so it is not kept. The native multiplication of
// 2.5 by the turn rate (0xf2afa) is recovered in T64. Still different: native copies of facing and velocity (i, j)
// before the slip product (0xf2b22-0xf2b36); frame 0xfc (one slot fewer).
// Tried on top (v1D): friction scale applied after the direction (0xf288d) 811 (the compiler reassociates, same bytes); turn limits
// through an inline helper with pointer outputs 771 (folds the same); facing/velocity (i, j) as point2f copies 744 (was 715 at the time); ba1d0's second
// output written into `force` (same bytes); no s_ticks hoist with the other fixes 820.
// Earlier at 692 (was 692; earlier 706): Frame 0xd0 versus retail 0xfc; scalar/vector/transform homes and remaining force/trig scheduling differ.
// Earlier at 728 (was 773): frame 0xd0 versus 0xfc; controls and transform/scalar homes remain.
// Shared cross products 830 kept; shared friction/bank sums 879; both 867; shared
// normalize/mass scales 861; cross/scales 836; sums/scales 865; all 846; all with
// both point setters 846. Plain confirms four existing cross3f calls, unchanged call roles.
// Round 426: facing-at-use/boost-default/mass subsets 895/835/905/794/874/803/882, matrix homes 882; facing after boost/velocity 806/846, with default boost 833/860; each with mass 773 (kept)/821/803. Frame 0x10c remains; plain confirms 773.
// DL196: current-output/response/normalization subsets 773/775/744/759/728/759/744;
// desired output 773. Complete facing before/after velocity 856/856; complete
// force products 728, with late facing 856. Keep only current-output ownership
// and the normalization result; original facing reads and response observations retained.
// Round 45 (lane 1): `real climb = vehicle->unknown1b8;` for the elevation's compare and product 721 (retail loads
// the field once; a 7-point gain, under the 8-point bar, so not kept); a separate relative transform for
// 0x142a60's result (retail has three transforms at 0x70/0xa4/0xd8) 736 (frame 0x104, the transforms 8 bytes
// high), with climb 729; with climb, `boost * maximum`
// and `boost * vehicle->speed` 721 each (identical code), boost preset to 1.0f then the conditional 747, boost as
// one ternary 721 (identical).
// J221: Friction APIs 726; force producer 755; both 753; with distinct relative output friction/force/both 734/763/760; all with climb 753, velocity role names 760. Original transform plus friction APIs and the actual twice-used climb observation 719 fast/plain, kept; same fields, values, float groups and game-call tuples. All other forms restored.
// J224: Banked result in the existing up vector 725; directly in desired.up 706 (plain, kept).
// Each with distinct relative output 733/733; rotation-output role names with the first two
// 725/706; distinct output plus role names 707 for desired.up (the in-place-up comparison failed).
// Current matrix before banked products with late sine 710; with late cosine/sine pair 709.
// The distinct-output forms retain frame 0x104; selected desired.up uses 0xd0, versus retail 0xfc.
// Round 251: Angular-output/banking/conversion lifetime subsets 1/2/4/3/5/6/7 with a distinct relative
// transform 707 each, 3245/3244 bytes, frame 0x104; all three on the original in-place graph 706. Original
// complete body restored; retail frame 0xfc and scalar/transform homes remain.
// Round 319: Complete bounded forward/left/up speeds before reciprocal with distinct relative output, six producer orders 699/699/699/699/699/699; immutable 699; original output 692, kept and plain-confirmed. All fraction trees and original observations preserved.
// Round 322: Complete interleaved bound/fraction producers with reciprocal after first bound, six
// orders on distinct relative output 718/723/731/730/735/734; immutable retail order 718; original
// output 710. Original complete body restored; frame/scalar homes and friction/trig scheduling
// remain.
// F327: Distinct inverse output with the relative result in current/desired/inverse
// 701/700/703; inverse declared at entry 701/700/703; complete matrix role names
// with current/desired result 701/700. Original complete body restored; frame and scalar/transform homes remain.
// P267: coherent per-use mass/climb/acceleration fields on the distinct-output graph,
// subsets 1/2/4/3/5/6/7: 735/717/741/742/756/740/747; all on the original output 739.
// Mass-only reaches frame 0x100; acceleration-only and climb/acceleration reach retail 0xfc
// at 741/740. Every form regresses; original observations and complete body restored.
// AC481: desired.forward owns all facing observations; distinct relative output /
// existing staged torque APIs / both position setters, masks 0..7:
// 795/798/792/797/793/800/792/797. Original body restored; frame and scalar homes remain.
// F334: Banked desired.up via existing scale/add-scaled producers, separate versus
// consumed scale return, crossed with distinct relative output and shared force/torque
// mass scales: 728/728/738/738/728/728/738/738. Frames remain 0xd0/0x104;
// original full body restored. Retail frame 0xfc and scalar/vector homes remain.
// Round 544: Complete projected-up/force/torque setters, subsets 1/2/4/3/5/6/7,
// then all with independent relative output: 689/691/692/690/689/691/690/698.
// Best gains three; NOT kept under the gain gate. Original whole body restored.
// M327: Named squared magnitude / accumulated magnitude / completed short-vector fallback / existing normalization scale:
// 692/740/708/692 on original output, 699/748/710/699 with independent relative output.
// Original full body restored; frames remain 0xd0/0x104 versus retail 0xfc.
// M331: Existing projected-speed dot3f boundaries, subsets 1/2/4/3/5/6/7 then all with independent relative
// output: 717/692/715/717/704/715/720/728. NOT kept: no qualifying gain or byte match. Original complete
// body restored; retail frame 0xfc and scalar/transform scheduling remain.
// B385: Plain vector-array normalization/force/torque loops, subsets 1/2/4/3/5/6/7,
// 690/739/692/692/691/739/687; all with final mass-scaling loops 687.
// NOT kept: best gain five is below eight; original complete body restored.
// M333: Actual bound/reciprocal, directional-mass and projected-speed/force lexical
// homes, seven subsets: 692 each; all with independent relative output 699. Frames
// remain 0xd0/0x104 versus 0xfc; original full body and all producers restored.
// Round 555: Existing squared-length/dot/inline-normalizer/called-normalizer
// producers, original then independent relative output: 692/692/692/739/699/699/699/731.
// NOT kept: no byte match; changed normalization grouping/precision is exact-only.
// Original whole body, normalization and output graph restored.
// F350: Native definition control/linear/angular field domains, seven subsets and complete
// immutable receiver, 692 each. Existing staged cross products for side/bank/current/desired
// axes, side-bank/matrix pairs/all/all with independent relative output:
// 691/692/742/734/691/755/755/763. NOT kept: best gain one; frame remains 0xd0
// or 0x104 versus retail 0xfc. Original body, record view and all helpers restored.
// P297: Complete forward/left/up clamp-result arms, seven subsets, then all with
// independent relative output: 692/692/692/692/692/692/730/722. Original macro bounds/body restored; frame and homes remain.
// F354: Float CRT bank sine/cosine/both 689/689/692; distinct relative output
// 699/699/700; both with distinct inverse/current or desired result 702/699.
// NOT kept: best gain three is below eight; frames 0xd0/0x104 versus 0xfc; original body restored.
// P297: Complete forward/left/up clamp-result arms, seven subsets, then all with
// independent relative output: 692/692/692/692/692/692/730/722. Original macro bounds/body restored; frame and homes remain.
// F359: Full CRT cosine/sine/both returns with real conversion at bank products,
// original/separate relative output, then immutable pairs: 692/697/698/710/717/717/698/717.
// NOT kept: one ties and the others regress/lengthen; no exact storage repair. Original full body restored.
// P299: Planar facing/velocity/paired copies and paired existing 2D product, original
// then independent relative output: 737/737/764/764/745/745/769/769. NOT kept: native
// planar copy staging does not recover frame 0xfc; every form regresses. Original full body restored.
// F379: Exhaustive turn-rate policy results, default/branch bank ownership,
// special/normal arm priority and full/conditional control arms: 718/718/718/718/689/689/689/689.
// NOT kept: best gain three is below the gate; original body restored, frame 0xd0 versus 0xfc remains.
// Y579: Actual quaternion return nested/received, original/relative/inverse-current/
// inverse-desired output graphs: 690/689/698/698/700/700/699/699.
// NOT kept: best gain three; native 0xfc frame remains missing. Original full body restored.
// M376: Existing friction complete tested result, initialized result, repeated negative
// bound/result and entry-result declaration; original then distinct relative output:
// 692/722/741/692/700/730/749/700. NOT kept: no gain; frames stay 0xd0/0x104 versus native 0xfc.
// Original helper and complete body restored.
// Y594: Current/desired/both matrix unit-scale/zero-position initializers and complete current aggregate,
// original/distinct relative output: 677/721/709/739/685/725/700/749. NOT kept: nonnative aggregate clears;
// 677 reaches native length but inserts rep stosd. Current axes and three position-zero stores before
// left cross, original/distinct output 676/682; original output kept at 3244 bytes, plain confirmed.
// Y598: Actual velocity/basis/applied-force lexical identities, separate and complete,
// original then distinct relative output: 676/676/676/676/682/682/682/682. NOT kept:
// no exact slot repair; frames remain 0xd0/0x104 versus 0xfc. Original complete body restored.
// P336: Normalized up/lateral/bank-axis in actual matrix rows, seven separate-output
// graphs then all with in-place output: 720/738/776/754/797/772/782/774. Bank-axis alone
// recovers frame 0xfc but grows to 3311/3244 and regresses; all equality-only forms restored.
// M381: Actual projected-up/force/torque aggregate construction, subsets 1..7, then
// all with independent relative output: 692/692/692/692/692/692/692/699. NOT kept: ties or regression;
// original vector producers, inverse/relative ownership and complete body restored.
// N378: Existing complete basis constructors current/desired/both/distinct output, inline then force-inline:
// 742/734/755/763/742/734/755/763. NOT kept: no byte equality or qualifying native-shape gain;
// original executable source restored; other constructor users regress; native frame 0xfc and scalar/transform homes remain.
// P347: Complete branch-owned turn/speed-fraction/slip-scale results, seven subsets then all with independent relative output:
// 676/676/676/676/676/676/676/682. NOT kept: Seven ties and one regression; frames remain 0xd0/0x104 versus native 0xfc. Original complete body restored.
// J259: Separate force multiplier with time-factor ownership, independent relative output and uniform mass reads: 711/811/708/803/705/784/711/774; three precomputed friction results with mass snapshots/reads and existing final-vector scaling: 683/711/690/711.
// NOT kept: no eligible native repair; opening executable source restored. Native frame 0xfc and first difference +0x66 recovered at 774; scalar homes and force scheduling still differ. Association, initialization and early one-use results require exact equality; all restored.
// Permuter, 30 minutes (11-06, on the form before PIN came back): 651 from 662, only with a volatile definition pointer and
// vehicle_friction's arguments swapped. Not kept.
// T64: Native mutable 2.5 turn multiplier alone 730 -> 713, plain confirmed (3223/3244).
// Current-matrix identity/declaration/both 713/713/713; complete force/torque/up setters
// 712/713/731; force+torque 712. NOT kept: one-point leads or nonnative storage;
// only the actual data-object read remains, with every original call and math tree.
// P361: Angular rate part / lower bound / both 713/720/711; complete error alone / with rate /
// with bound / with both 713/713/720/713. NOT kept: the two-point combined lead is below the gain gate.
// Complete error before common scale: extra vector / direct torque products / existing scale /
// scale-expression argument 699/699/699/699. Kept only the last, with the actual torque output
// and the existing in-place scale, no extra vector or one-use scale local. Retail 0xf2f4c..0xf2f83
// finishes all three errors before applying their common gain; source trees and game calls agree.
// Plain whole-program check confirms 699; all other measurements and baseline matches survive.
// P364: Complete directional energy/mass producers, mutable/const immediate/phased
// squares and four accumulator boundaries: 697/697/697/697/699/721/698/699. NOT kept: no native
// frame/producer equality; best gains two. Original full body restored, including the retained torque scale.
// P367: Discarded angular-output workspace reused for up/left/bank axis/rotation
// axis/force/torque/desired-left/current-left: 744/699/699/684/699/693/696/696.
// NOT kept: 684 reaches native length but grows frame to 0x10c versus 0xfc and
// shares native-distinct query/axis homes; other leads miss the gain gate.
// Actual query-scope ending on this graph 699. Original three transforms,
// independent outputs, common torque scale and complete body restored.
// P369: Coherent mass-field reads at every use 696, native frame 0xfc and 3244 bytes, first +0x66; NOT kept: gain
// three. Existing full force/torque/normalization scale boundaries, masks 1/2/4/3/5/6/7 and nested torque output:
// 699/699/699/699/699/699/699/701. Coherent mass with force/torque/both scale calls 709/709/719; response/query/all
// axis-output identities each 696. All restored; original 699, frame 0x100 and 3229 bytes retained.
// P381: Complete selected-bank branch/conditional-arm/expression/slip-default results,
// original magnitudes then existing magnitude calls: 722/722/722/690/722/722/722/690.
// NOT kept: 690 reaches native length but keeps frame 0x100/0xfc and adds a slip
// publication before the selection, unlike retail's carried control bank. Original complete body restored.
// T73: Complete projection product parts, mutable/const immediate/phased 700/700/700/700;
// existing-result running sums 682 plain, kept; parts plus sums 702; bare and phased sums 682/682.
// Only the minimal complete running sums remain: native up-speed has successive additions and stores;
// original operands, sum trees, observations and calls fixed. Exact length 3244, original frame 0x100.
// Round 147 (m3 lane 7, fast): retail reads the mass field once for the three directional masses and once
// each for the force and torque scales, and gives mass no home (ours spills it: frame 0x100). The field read at
// each use (re-measure of P369) 676 at 3248 bytes, frame 0xfc, first +0x66 (gain 6, not kept); on it: bounds
// interleaved with the reciprocal (re-measure of round 322) 682 (3249 B, masked aligned 450 -> 444);
// vector3f_scale of force and torque by the field (re-measure of P369's scale calls) 689 (3228 B; the end then
// loads the field once per vector, as retail), with the torque scale argument as `state->unknown6c *
// angular_scale` 689 (same code); a named pointer for definition+0x22c (approach rates, then the turn limit)
// 732; a block-local mass for the three directional masses, the field at the end, 711; maximum_speed declared
// at its assignment 676 and the two velocities declared just before 0xba1d0 676 (same code). Left: retail keeps
// state in EBX and the rates pointer in EDX (ours the reverse), its force home sits at esp+0x14 below up (ours:
// up at 0x14, the acceleration scale at 0x20, force above), and its products with boost load the field first;
// on the field-per-use form, both boost products written boost first (re-measure of round 45) 676 (same code).
// Round 76 (m3 lane 14, fast): the mass field read at each use (no mass local; P369's form re-measured on the current
// body) 676, frame 0xfc and first difference +0x66
// (3248 bytes; retail reads the field once for the three mass products, once for the force scale and once for the
// torque scale); on that, the force and torque scaled through the existing vector3f_scale with the field as its scale
// 689 (3228 bytes; the tail then reads the field once per vector as retail, the torque products copy), the torque scale
// as `state->unknown6c * angular_scale` 676 (same code), the reciprocal of the maximum speed declared before the three
// clamps 693 (aligned closer), after the first clamp (retail computes it there) 674 at 3244 bytes (not kept: a moved
// declaration, needs a match); with the mass local, both scales through vector3f_scale 682 (same code). Still differs:
// retail keeps 1.0 in XMM7 across the 0xba1d0 call (ours XMM5/XMM6) and loads the definition field first for the
// maximum speed product (ours copies the boost). On the 676 form (re-measures of earlier boost-block spellings, now on
// the 0xfc frame): the maximum speed staged as the field then `*= boost` 722 (3224 bytes, same product shape), boost
// as one ternary 676 (same code), boost preset to 1.0f then the conditional 723, the boost product's operands swapped
// 676 (same code), `boost * vehicle->speed` 676 (same code), `boost * field` for the maximum speed 676 (same code).
// Retail's frame order (angular velocity, acceleration scale, maximum speed, linear velocity from the bottom) differs
// from ours (acceleration scale, angular, linear, maximum speed).
// Round 105 (m3 lane 16, fast), on the mass-field-per-use form (P369's, re-measured 676 at 3248; aligned 500,
// register-masked 327, slot-masked 245): vehicle_friction taking the friction field as `real const *` and reading it
// at each use 686 at 3248 (aligned 493, masked 284, slot-masked 200: retail's friction magnitude re-reads the field in
// its negation, and the approach rates then sit in EDX with state in EBX, as retail); that with the reciprocal
// declared after the first clamp 692 at 3244 (masked 275, slot-masked 192). Both are exact-only (a helper parameter
// type, a moved declaration). Also: the elevation product written `(select) * climb` as 0xeec90 does 676 (same code);
// a named `rates` pointer for definition+0x1f4 (maximum speed and the elevation bound), with or without its reuse for
// the approach rates, 732 at 3268; normalize3d(&up) for the up normalization 738 at 3275; the acceleration field read
// at each use 769 at 3206; vehicle_magnitude() inside vehicle_friction for either or both ternaries 676 (same code);
// the speed staged as `speed = vehicle->speed; speed *= boost;` 715 at 3220.
// Lead: the pointer friction form; left on it are the entry XMM numbering (retail keeps 1.0 in XMM7), the maximum
// speed product's operand form, the reciprocal's placement and the force/torque scheduling.
// Round 425: complete/negative-default/positive-default friction direction
// 682/688/688; complete/default-first speed magnitude 682/720; coefficient
// expression/complete arms 682/682; full force accumulator 707.
// NOT kept: no native-frame gain; original helper and body restored.
// P441: Complete parallel error/impulse/acceleration producers, mutable/const, then immediate/phased force accumulators: 699/699/700/700/700/700/682/682; native grouped mass reloads 714.
// NOT kept: Native frame 0xfc and acceleration/velocity homes remain; no eligible gain. Original complete body restored.
// P445: Signed-climb result, shared backward bound, initial normalization admission,
// native-order position setters, fallback setter, complete elevation arms, selected-bank magnitude provider
// and immutable time/response/maximum/mass coefficients:
// 716/765/699/682/682/721/687/682. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P447: Uniform friction admissions; boost/descent/ascent/mode/turn-boost/fallback admissions; immutable late angular coefficient:
// 682/682/682/734/682/684/699/682. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// MiniMax A (11-13): no new form tried this round, no lower score (682): the frame is 0x100 here and 0xfc in
// retail, so every local sits four bytes higher, and this build loads two constants at the top where retail
// loads one.
// MiniMax C (11-14): no new form, no lower score (682); the frame still reserves 0x100 against retail's
// 0xfc, and the boost scale still lives in xmm5/xmm6 where retail uses xmm6/xmm7.
// P489: Complete three-axis inner-product producers, forward/reverse traversal, velocity/axis multiplication
// order and default/explicit arithmetic operators: 769/971/768/963/806/1017/809/1009. NOT kept: No exact
// native projection/frame repair. Grouping and operand alternatives require equality; original complete
// running sums, all memory observations, three transforms, helpers, static initialization, torque gain and
// full body restored.
// P489 continued: Actual current/desired/both position-only zero producers through memset
// and value initialization, then paired fill/fill-n: 672/676/731/673/674/730/717/714.
// Kept only current position memset, 682 -> 672 plain, retail extent 3244 unchanged.
// Desired memset gains six (below the bar); value forms store x/z/y instead of native x/y/z;
// the other paired forms regress or change extent. All restored. Current memset clears the
// native twelve-byte region in three ordered four-byte
// stores; its GP zero register versus native SSE remains counted. No type, width, field, helper,
// matrix owner, arithmetic tree or input/call role changes.
// P498: Actual elevation/normalization/force-contributor last-use blocks, seven subsets, then complete bounded-fraction phase with enclosing real outputs; native frame 0xfc and scalar homes remain.
// Scores 672/672/672/672/672/672/672/672. NOT kept: no eligible exact native-frame/extent repair; original complete body restored.
// P510: Existing whole current-forward/current-up/desired-forward/desired-up transfers via memcpy,
// masks 1/2/4/8/3/12/15: 672 each; all four via memmove 743 (3217/3244 bytes). NOT kept:
// no native frame or scalar-home repair; original row copies and complete body restored.
// P518: Completed post-normalization usable/fallback outcomes in bool/byte/short/long:
// 721/721/721/721/721/721/721/721. NOT kept: branch-produced result transport needs equality;
// original length, fallback, mass observations and complete body restored.
// P526: Immutable one-time tick factor; absolute/scaled/complete friction stages mutable then immutable; complete immutable stages with tick factor:
// 672/672/672/672/672/672/672/672. NOT kept: no byte-equal native frame/friction-stage recovery; original helper and runtime static restored.
// Original complete executable source restored.
// P528: Complete cosine-bank/sine-bank/commanded-torque product parts, seven subsets
// then complete immutable parts: 674/672/672/672/674/672/672/672. NOT kept: no native
// frame repair or gain; original row expressions, all helpers and complete body restored.
// P530: Actual early acceleration/boost/speed-limit/mass scalar lexical homes, two
// identities each: 672/672/672/672/672/672/672/672. NOT kept: no exact
// frame/slot repair; original complete body and all scalar identities restored.
// P532: Joint final force/torque mass traversals over their actual two-output table,
// vector/index/cursor/component producers with ordinary for/while: 688/688/711/711/747/747/716/716.
// NOT kept: no native frame/transport equality; original complete body restored.
// P535: Immutable complete bounded-speed/fraction/directional-mass producers, seven subsets then all with immutable computed speed; native frame 0xfc remains unrecovered.
// 672/672/672/672/672/672/672/672. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P547: Actual friction-axis table with plain for/while traversals, each in long, unsigned long,
// short and unsigned short: eight at 964/2989. NOT kept: frame 0x140 versus native 0xfc
// and shortened extent; original three friction gates, helpers and complete body restored.
// P549: Shared typed unit boost field with original/per-use mass/acceleration/climb
// observations, masks 0/1/2/4/3/5/6/7: 672/693/767/738/776/701/785/773.
// Typed field alone preserves 672; NOT kept: all coefficient reloads regress or shorten
// away from native. Original observations, helpers, matrices and full math graph restored.
// Round 178 (m3 lane 8, fast): `boost * *(real *)(definition + 0x1f4)` for the maximum 672 (same code: the compiler keeps
// its operand order); the turn rates as a named `real const *rates` pointer for the approach and the turn fraction 672
// (same code); the three force products with their operands reversed 672 (same code: the multiply chain is reordered
// either way, `state->unknown6c` first where retail keeps source order). LEAD: the final force and torque scaling as
// `vector3f_scale(&force, vehicle->unknown25c, &force); vector3f_scale(&torque, vehicle->unknown25c, &torque);` (retail
// reads +0x25c again for each, `scale * component`) recovers retail's frame 0xfc and moves the first difference to +0x66,
// but 710 (the rest reshuffles); the same two calls with the mass local 672 (same code). Retail keeps the 0x22c rates
// pointer in EDX across both 0x2053c0 calls and the state pointer in EBX for the force block (ours the other way round),
// and its SSE values sit one register higher (the constant 1 in xmm7, ours xmm6).
// Native frame 0xfc, acceleration and velocity homes still differ.
// mass field reference 724; mass field pointer 724; direction-weighted mass aggregate 679; direction-weighted
// mass setter 697;
// scaled direction-square vector 712; force result setter with field reference 724; torque result setter with
// field reference 724; direction-square scale and both result setters 712.
// NOT kept: the mass reference and pointer recover frame 0xfc and first difference +0x66, but grow to 3264 bytes
// and regress. The weighted-vector forms also regress.
// Complete directional squares, immediate/phased/immutable/weighted, 672 each;
// the same with a mass-field binding 724 each. NOT kept: the field binding
// recovers frame 0xfc but adds 20 bytes and raises the count. Acceleration,
// velocity and scalar homes remain.
// AC564: Scoped force coefficients, bank inputs and angular response, alone then
// paired and together 672/672/673/672/673/673/673. All three with const force
// coefficients 673. NOT kept: no gain. Frame 0x100 versus 0xfc and scalar homes remain.
// Projected up through desired construction, lateral basis through friction,
// linear velocity through the bank clamp and quaternion through axis-angle,
// alone and nested: 672/672/672/672/672/672/672/672. NOT kept: the frame remains 0x100 against
// retail 0xfc, with the velocity and quaternion slots still separate.
// Round 601: store directional mass as the components of a single basis weight vector in the original order
// 679; store directional mass in its three component slots in forward, lateral and vertical order 679;
// construct the directional mass vector as one initialized value 679; set the directional mass vector with the
// shared vector setter 738; use the weight vector to accumulate the complete basis force coefficients 733;
// accumulate each basis force coefficient in stages in the weight vector 733; combine a basis weight vector
// with separate mass reads for the linear and angular output scales 719; use the basis weight vector and the
// shared setter for the final world-space force 679. NOT kept: the shared setter and both in-place weight
// applications recover frame 0xfc and first difference +0x66, but shorten the body to 3216 or 3220 bytes and
// raise the score. Acceleration and velocity homes still differ.
// Independent directional/force/torque mass snapshots, const early/late/all, scoped final
// snapshots and the separate/both scale helpers 710 each. NOT kept: frame 0xfc and retail
// length recover, but the acceleration spill remains at +0x20 and the total score rises.
// Existing target-limited rate helper alone, retained rates, named climb limit,
// direct target argument, per-use mass, shared scales, three-phase mass, and
// shared scales with retained rates 778/778/778/806/804/812/777/770.
// Direct target and named climb limit with the inline approach 737/672.
// NOT kept: the target-limited helper stays out of line and the body shortens.
// M3 lane 16 r143 (fast): retail reads the mass field once for the three mass products and twice at the end (once
// per scaled vector, the force's stores between), which the two vector3f_scale calls on the field give: frame 0xfc and
// MiniMax G (11-20): no new form, no lower score (672): the acceleration spill and the velocity homes are still not retail's, the elevation still takes XMM7 where retail has XMM3 (so the 1.0, the boost and the maximum speed sit one register low), the rates pointer still goes to EBX and is copied to EDX at each call where retail loads it into EDX once, and the reciprocal is still formed after all three clamps where retail forms it after the first.
// retail's tail, but 710 (MiniMax S's lead, re-measured); the end mixing (field read at each of the six products) 706
// (3248 bytes); vector3f_scale with the mass local 672 (same code); the scale lead with the maximum speed as boost first
// 710; with the reciprocal after the first clamp 706; with each fraction formed after its clamp 719; main's body with
// each fraction after its clamp 715; the scale lead with 1-8 unused locals 710/710/710/710/710/726/724/711. Left on the
// scale lead: the elevation takes XMM7 (retail XMM3), so 1.0, boost and the maximum speed sit one register low
// (XMM6/5/3 against XMM7/6/5); the rates pointer goes to EBX and is copied to EDX at each 0x2053c0 call (retail loads
// it into EDX once); the reciprocal is formed after all three clamps (retail after the first).
// M3 lane 5 r214 (fast; control 672): dead longs at the function top K = 0..5 672 each (no symbol-count phase); the three
// mass products reading the field with the final scaling through vector3f_scale on the field 711 (3224 bytes; retail's
// frame 0xfc and first difference +0x66, but each product re-reads the field where retail loads it once); the elevation
// passed straight to the approach (no elevation local) 737; the fractions and the speed fraction as divisions by the
// maximum (no named reciprocal) 737; the fractions as `PIN(...) / maximum_speed` with no bounded locals 704 (3217 bytes:
// the generated reciprocal lands after the first clamp like retail's but is the first operand of each product, where
// retail multiplies the bounded value by it, the named-local form); that with the mass-field forms 704. Retail's
// `mass * fraction^2` copies the mass and multiplies by the dying square (ours multiplies the square in place).
// Directional mass before the up stores, after i, after j, or scoped to its three products,
// with named final masses or shared vector scales: 748/748, 688/688, 710/710, 710/710.
// NOT kept: the after-i form preserves 3244 bytes but still has frame 0x100. The after-j
// and scoped forms recover frame 0xfc and retail length but score 710. The acceleration
// spill and velocity homes remain.
// M3 lane 5 r218 (fast with 0x2053c0, which stays MATCH; control 672; aligned / slot-masked = difflib counts with addresses
// masked / with registers and stack offsets masked too, 720 / 479 on the 672 body). Read from retail: the approach-rates
// pointer stays in EDX from the approach to the turn fraction (0x2053c0 leaves EDX alone) with the state pointer in EBX, ours
// had them the other way round; each friction site reads its definition field twice (compare, then `subss` in the negative
// arm); the tail loads the mass field once per scaled vector as scale * component; the reciprocal is divided right after the
// forward clamp and each fraction multiplied right after its own clamp (0xf24f4-0xf2544). Not kept (m3 review: a by-reference
// parameter that rereads the field and moved declarations are match-only; code back to main), 654 fast and plain: the
// friction parameter as `real const &` (the field read at each use), the force and torque scaled through the existing
// vector3f_scale on the mass field, and each fraction formed after its clamp. Singly: the scale calls 710 (frame 0xfc);
// the fraction order 715; the reference parameter 703 (slot-masked 388; a `real const *` parameter the same code); scale
// calls + reference 698; fraction order + reference 693; all three 654 (aligned 718, slot-masked 359). Fraction orders on
// scale calls + reference: only the reciprocal after the first clamp 699; the reciprocal ahead of the clamps with each
// fraction after its clamp 655; only the reciprocal ahead of the clamps 660; the forward fraction after its clamp, the other
// two after both 688; the reciprocal after the second clamp 701 (3245 bytes); fractions as `PIN(...) * inverse_maximum`
// 706 (3216 bytes); fractions as `PIN(...) / maximum_speed` with the speed fraction as `speed / maximum_speed` 713 (3218);
// bounded locals with divisions 701 (3220); the divisions with the named reciprocal for the speed fraction only 699 (3225).
// The planar copies (two point2f locals ahead of the turn fraction, the slip written on them; they come out as retail's
// dword moves): alone 757 (3280 bytes, frame 0x108), with the scale calls 749 (frame 0x104), with the fraction order too 749,
// on the 654 form 707 (3274 bytes, frame 0x104, slot-masked 343): the frame is then two dwords over retail's. On the 654
// form: a named rates pointer for the approach and the turn fraction 654, a named pointer for the +0x1f4 limits 654, both
// 654 (same code); the mass field read at each of the three products 704 (3225 bytes), with the rates pointer 673 (3245);
// the friction magnitude through vehicle_magnitude 719; the magnitude in a named local 654 (same code); the friction scale
// as `real const &` too 656; the forward clamp through a by-value forceinline of PIN 654 (same code), all three clamps
// through it 775 (3166 bytes); the forward clamp as in-place statements 654 (same code).
// Diagnostics (reverted): one, two or three redundant pairs around the speed product 681 (3228 bytes, slot-masked 315) /
// 680 / 749; around the boost product, ahead of the maximum-speed product, 689 (3244 bytes, aligned 674, slot-masked 314) /
// 689 / 742 (3186 bytes): with one pair there the maximum-speed and speed products are retail's (field loaded, then times
// boost), so retail's allocation phase at the head is one step from ours, but the forward clamp then takes a fresh register.
// With the state reads cut the rates pointer goes to EDX; with the turn fraction's reads through another address the
// `lea edx` is direct and the state takes EDX.
// Boost progress, peak delta, increment, or in-place multiplier 716/716/715/716.
// Those forms with one lower speed bound for the three clamps 661/663/716/661.
// Shared lower bound alone 786. NOT kept: the separate changes regress and only the
// combined forms gain. The 0x100 frame and acceleration and velocity homes remain.
// Round 454: the 0x100 frame and acceleration spill still differ. Shared planar cross on the original prefixes 672;
// heading or velocity copy 729/729; both at the slip producer or in a block 757/757; named lateral cross 672;
// two early prefix or component copies 757/738. The copy forms add frame space. Body restored.
// Round 629: The extra mass word and the acceleration and velocity output homes still differ.
// shared current basis 739.
// shared desired basis 708.
// both shared bases 706.
// both bases scoped to conversion 707.
// shared current basis with separate mass reads 710.
// shared desired basis with separate mass reads 712.
// both shared bases with separate mass reads 703.
// scoped shared bases with separate mass reads 702.
// NOT kept: separate mass reads recover frame 0xfc, with higher scores and nonretail lengths.
// Round 463. Directional mass folded into force, computed at use, or declared early and assigned at use
// 721 each; named scaled delta 730. With separate final mass reads 707/707/707/711. The first three of
// those recover frame 0xfc and retail length, but the acceleration and velocity homes still differ.
// Frame 0x100 versus 0xfc; acceleration and velocity homes still differ.
// Tick-rate scope through climb approach or boosted speed, each alone, with query-local angular output,
// with up-magnitude scope, or with both: 672 in all eight forms. The acceleration spill stays at +0x20.
// Separate mass reads with the double-factor scale at the response, force and torque stages
// in trial subsets: 703/712/723/703/708/716/736. One directional mass read, both final
// reloads and all three double-factor scales: 708.
// NOT kept: the double-scale forms raise the score and leave the native early homes unresolved.
// Separate final mass reads and role names for query outputs, force/torque, axis-angle, or all three
// groups 710 each. Query-local angular output, early force declaration, late axis-angle outputs and
// scoped input transforms with the same mass reads 710 each. NOT kept: frame 0xfc and retail length
// return, but the acceleration spill stays at +0x20 and both velocity homes still differ.
// Interleave up-vector producers and directional weights with three mass observations. Up i/j then up/left
// weights before up k 704, early forward weight 707, up/left/forward weights interleaved 669, or all
// three weights before up k 667. Existing final scale helpers give the same scores.
// NOT kept: 669 and 667 recover frame 0xfc and retail length, but gain only three and five points and
// leave the acceleration and velocity slots displaced.
// Round 668: lateral-before-vertical/lateral-and-vertical-first/vertical-first
// projections 677/674/716. Force interleaved at lateral/vertical/both with forward
// last/all with forward first/lateral first 696/725/700/733/729. NOT kept: the
// lateral-interleaved forms recover frame 0xfc but shorten the body and regress.
// The acceleration spill and both velocity homes still differ.
// The acceleration spill and both velocity output homes still differ.
// shared world-force scale and additions 719; shared torque scale and difference 672.
// both shared output producers 715; two bank scales and shared sum 695.
// world-force operations with mass reloads 717; torque operations with mass reloads 711.
// both output producers with mass reloads 722; bank operations with mass reloads 686.
// NOT kept: the four mass-reload forms recover the 0xfc frame but raise the score. The acceleration spill remains at +0x20 rather than +0x34.
// Lane GA round 2 (fast with 0xefde0/0x2053c0/0x2056e0, 0x2053c0 and 0x2056e0 MATCH; control 672 at 3244 B,
// frame 0x100, masked 506): matched 0x18c250's rotate-about-axis helper with SSE zero stores for transform.position
// 683 (3244 B, 0x100), with transform initialized before rotate 704 (3255 B, frame 0xf8); mass field + vector3f_scale
// + interleaved `PIN(...) * inverse_maximum` fractions 699 (3225 B, frame 0xfc, +0x66, masked 477: reproduces retail's
// exact clamp/reciprocal interleaving and turn/elevation reloads), with raw field multiplies at end 682 (3245 B, 0xfc,
// masked 478); plus `real const *` friction param (state EBX, rates EDX, friction field re-reads) 703 (3225 B, 0xfc,
// masked 441); plus rotate helper (sin, cos) 699 (3229 B, 0xfc), plus planar point2f copies 697 (3256 B, 0x100), plus
// transform-before-rotate and up/left/fwd mass order 705 (3260 B, 0xf8); on the 703 lead: elevation inline in
// vehicle_approach 703, if/else elevation 720, no climb local 702, renamed vector/scalar locals 699. Follow-up on the
// 703 lead with SSE zero stores: + planar copies 697 (3256 B, 0x100, masked 435); scoped block-local mass for the 3
// directional masses + vector3f_scale on the field at end 701 (3220 B, 0xfc, masked 437; `real const &` friction same
// 701); that + planar point2f copies 662 (3247 B, 0x100, masked 437; not kept: mixes local/field mass, one-use planar
// copies, helper parameter type), + transform before cos/sin 701 (3259 B, 0xf8, aligned 674, masked 434), + (cos, sin)
// rotate helper 663 (3247 B, 0x100, masked 437). Body restored.
// Named lateral determinant with direct inputs or scalar linear, facing, or both pairs 672 each.
// Separate final mass scales on those four forms 710 each, frame 0xfc and first +0x66. NOT kept:
// the 0xfc forms raise the score, and the acceleration spill and planar input homes still differ.
// Force scaled after friction, inversion, relative-basis composition or quaternion conversion,
// using components/helper with torque scaled from the mass field: 764/764, 685/685, 727/727, 727/727.
// NOT kept: only the post-friction scale reaches frame 0xfc, and it shortens the body to 3184 bytes.
// The acceleration spill stays at ESP+0x20 against retail's +0x34.
// Linear query storage reused for axis, axis and torque, axis with angular output reused
// for force, or both reuses: 676/676/676/676. With separate mass reads: 713/713/713/713.
// NOT kept: the 0xfc forms retain retail length but raise the score and still spill
// acceleration at +0x20 instead of +0x34.
// Angular-demand clamp as PIN on the computed rate, bounded updates, separate
// result arms or lower arm plus MIN: 672 each. With separate final mass reads:
// 710 each, frame 0xfc, first +0x66. NOT kept: the acceleration spill remains
// at +0x20 and the velocity homes remain displaced. The frame forms regress.
// M3 lane GB round 5 (20 trials, fast with 0x0eec90/0x0ef4f0/0x2053c0 all MATCH; control 672, 3244 B, fr=0x100, al=731, mask=552):
// caller-side VEHICLE_ABS macro on vehicle_friction (recovering rates in EDX, state in EBX, and field re-reads without real const &)
// alone 697 (3244 B), with acceleration_scale last 697, + vector3f_scale on vehicle->unknown25c 695 (fr=0xfc, +0x66), + interleaved
// fractions 660 (3244 B, fr=0xfc, +0x66, mask=575; NOT kept: moved declarations/interleaved fractions are match-only per prior review),
// + force via vector3f_scale/add_scaled 663, + alphabetical local renames 660 (identical: frame order is liveness/weight driven, not name);
// transform initialized between cos(bank) and sin(bank) with SSE 0.0f stores and late scale=1.0f 683 (3244 B, mask=517 vs 552, matches
// retail's fcos/transform/fsin/left interleaving), with memset 674 (mask=526), + vscale 709 (fr=0xfc, mask=520), on the 660 form 674
// (3245 B, fr=0xfc, 757/756 insns, al=701, mask=535; + planar2f copies 710, al=687); torque in-place in rotation_axis 672 (same code);
// staged force products 672 (same code); normalize_inline(&up) 721 (3223 B, al=668); reused base_maximum_speed 730/724. Body unchanged.
// M3 lane GB round 7 (26 trials, fast with 0xeec90/0xef4f0/0x2053c0/0x2056e0 all MATCH; control 672, 3244 B, fr=0x100, al=720, mk=477):
// statement-macro friction (VEHICLE_FRICTION_APPLY/APPLY3 with dir/mag/abs inside the macro, recovering rates=EDX, state=EBX and retail's
// 3 friction blocks without real const &) alone 671 (3244 B, al=690, mk=358), with post-mul at end 671 (mk=357), with friction*=unknown6c
// 703 (mk=386), + vector3f_scale on vehicle->unknown25c + torque_scale in-place 699 (3244 B, fr=0xfc, +0x66, al=689, mk=329; + friction*=
// unknown6c 698, mk=359; all mass reads from field 696, 3224 B, mk=352), + drop bounded locals 713 (3210 B), + inv_max after forward 712,
// + planar point2f copies 694 (fr=0x104, mk=321), + real_point3d_set 709 (mk=314; + planar 697, mk=304; + transform between cos/sin 697,
// mk=300; on HEAD alone 682, mk=471), + up/force at top 713/697, + transform between cos/sin on 0xfc 697 (mk=306) / on 0x100 667 (mk=332),
// + interleaved fractions 675 (fr=0xfc, mk=324; + tr_between 671, mk=300; + staged cross3f 670, mk=308; + planar 711, fr=0x104; + if-abs
// 689, 3222 B; + friction*=unknown6c 654, 3244 B, fr=0xfc, +0x66, mk=354 — NOT kept: relies on match-only interleaved fractions/moved decls);
// inline vehicle_friction_scaled + friction*=unknown6c 672 (0x100) / 710 (0xfc with vscale). Frame map finding: retail packs angular_velocity
// + 3 masses + force at 0x14..0x1f, up + rotation at 0x20..0x2f, linear_velocity + rotation_axis + torque at 0x40..0x4b, left + planar_velocity
// at 0x54..0x5f and planar_facing at 0x68..0x6f (exact 0xfc); ours keeps masses outside angular_velocity and merges rotation with linear_velocity.
// Body unchanged.
// M3 lane GB round 13 (36 trials, fast with 0xef4f0/0x2053c0/0x2056e0 all MATCH; control 672 at 3244 B, fr=0x100,
// al=720, mk=479): on GB7's 0xfc lead (V01 = statement-macro friction + vector3f_scale on vehicle->unknown25c + torque
// in rotation_axis + 0.0f transform.position stores: 693, 3244 B, fr=0xfc, +0x66, al=694, mk=358): shared rates pointer
// + ternary-first climb 693 (same code); boost init-1.0f/ternary/inline-helper 736/693/693; planar_facing/planar_velocity
// before turn + existing cross_product2d 695 (fr=0x100, mk=358), + dot3f forward 695 (mk=357); existing dot3f on all 3
// projected speeds (V08) flips 1.0f to XMM7 for the first time, moves acceleration_scale to +0x3c (rotation_axis/torque
// at retail +0x40), and cuts mk to 290 (736, fr=0x100, al=671); without planar copies (W01) 698 (3248 B, fr=0xfc, +0x58,
// al=671, mk=290, acc=+0x38, 1.0f=XMM7; swapped dot3f args identical 698); + transform between cos/sin (W09) 701 (mk=275),
// + interleaved fractions (W11) 663 (3244 B, fr=0xfc, +0x58, al=656, mk=264, 1.0f=XMM7, el=XMM5 — not kept: relies on
// macro friction, interleaved fractions and moved transform), + inline *unknown6c in friction macro / up-rot before
// transform.left (X04/X05) 674 (3226 B, 755/756 insns, fr=0xfc, al=646, mk=266), + planar cross_product2d (X06) 666
// (fr=0x100, mk=266). Also on V01: angular_velocity before linear_velocity 693 (mk=356), retail vector order 695,
// transform builder helper 693 (mk=379), bank-rotate helper 696 (mk=351), force via vector3f_scale/add_scaled 711 (fr=0xf8,
// mk=375; on V08/W01 836/808), single-expr k,j,i dots on W11 692 (mk=312, 1.0f back to XMM6). Clean on HEAD: dot3f all 3
// 710 (fr=0x104, mk=433, 1.0f=XMM7; +0.0f pos 708, +vscale end 713/708 at fr=0x100, +force helpers 798/836); single-expr
// dots (dot3f fwd + k,j,i up/left) 668 (-4, under keep bar; all k,j,i 721); rates+cross2d+dot3f fwd+0.0f pos 720. Body unchanged.
// Directional force factors as compound stages by direction 672, after all the
// mass products 672, with a separate final state factor 721, and all velocity
// errors first 672. With independent final mass reads: 710/710/696/710.
// NOT kept: shorter forms move away from retail length; the 0xfc frame forms
// still spill acceleration at +0x20 against retail's +0x34.
// M3 lane 13 r161 (fast, control 672): the forward speed through the existing dot3f 721 (3223 B); up built as the
// existing vector3f_add_scaled of the global up vector and the facing scaled by its -k 683 (3246 B; retail builds it on
// the x87 stack); `facing` dropped, the local velocity read through the vehicle at each use 795 (3289 B); the bank
// limit as a ternary with the turn-rate boost under one test 717; the climb field read at each use 738 (3223 B).
// M3 lane 11 r179 (H2M_FAST; control 672). The mass field read at each use with the transform position as three
// zero stores re-measured 676 (3248 B, frame 0xfc). Retail's three mass products sit in the cells the unused
// angular-velocity output leaves after its call (forward, left, up at +0x14/+0x18/+0x1c); a rank reading of the
// maximum speed and speed products gives boost 0xe0 against field loads of 0x0008 (wrapped), so boost is the copied
// operand where retail loads the field. On the 676 form: the masses as one vector3f (forward, left, up) 728 (3262 B);
// the acceleration scale field read at each use 769 (3206 B); the mass products in forward, left, up order 675. On
// main: that order 672; that order with the three zero stores 682.
// M3 lane 5 r261 (H2M_FAST with 0x2053c0 and 0x2056e0, both MATCH; control 672; aligned / masked = difflib rows with
// addresses / registers and stack offsets masked too, 478 / 262). The bank rotation is the same turn-about-an-axis
// helper that matched 0x18c250 inlines (0xf44a0's roll arm takes retail's shape only as a call to it with the trig in
// the arguments), so it was tried here: a file-local helper (vector, axis, sine, cosine: cross of axis and vector,
// then the rows) called with `(real)sin(bank), (real)cos(bank)` 673 (the bank block is the same code but for one
// product's sides), its rows written `sine * cross` 673 (same code), the helper with sine and cosine locals at the
// call 672 (same code as the body); the trig-in-call helper with the force and torque scaled through vector3f_scale on
// the mass field 710 (frame 0xfc, first difference +0x66; aligned 459, masked 249), that with the transform position
// as three zero stores 707 (aligned 493, masked 249). The bank rotation's spelling does not move the frame or the
// head's registers here.
// M3 lane 13 r175 (fast screen with 0x2053c0, 0x2056e0 and 0xef4f0, MATCH throughout; control 672). The operand order of
// the maximum-speed product follows the count of surviving operators ahead of it (modulo 4), and the bool cast of a
// bit test is one of them: the boost test without its cast, or written `(flags348 >> 4) & 1`, 766 (3232 B, same code
// as each other); the bit-23 test that way 725 (3244 B, either spelling); both 738 (3230 B); the boost product in its
// own parentheses 716 (3228 B), with the bit-23 test's cast dropped as well 709 (3226 B).
// coldspear (12-02) walk against retail, fast build on r1131: 672, no change (3244 B as retail, frame 0x100
// against 0xfc). Statement walk of 0xf2360-0xf3009 found no behaviour difference: field offsets (0x1f4 0x1f8 0x200
// 0x218 0x22c 0x238 0x270 0x27c 0x280 and vehicle 0x148 0x25c 0x354 0x358 0x370), compare directions, the friction
// operand order (0xf287d-0xf288d multiplies 0x27c, |friction|, direction, then acceleration; ours emits the same
// order), the bank branches (0xf2c26-0xf2c72), the cos/sin order and the call arguments at 0xf2f9e-0xf2ffa all agree.
// Retail frame map (offsets after the four pushes; locals span 0x10-0x10b): 0x10 scratch/dt, 0x14-0x1f angular output
// (dead), three mass products (0xf25b5 0xf2593 0xf257a: forward, left, up) and then force (0xf279d-0xf27f4 and the
// 2056e0 argument at 0xf2fb2), 0x20-0x2f up then the rotation quaternion (0xf2eee), 0x30 speed, 0x34 acceleration then
// maximum_bank, 0x38 maximum_speed then sine, 0x3c left speed then turn rate, 0x40-0x4b linear velocity then rotation
// axis then torque (0xf2ef3, 0xf2f9e), 0x4c inverse maximum then cosine, 0x50 rotation angle, 0x54-0x5b and 0x68-0x6f
// the planar copies (dword moves at 0xf2b12-0xf2b36), 0x58/0x5c/0x64 cross-product partials shared by left and the bank
// axis, 0x60 angular scale, then transform 0x70, desired 0xa4, relative 0xd8 (0xf2ecb-0xf2ed3). Ours puts the masses,
// angular output and force in separate cells and transform at 0x74, so everything below the scalars moves four bytes.
// Not retried here: every spelling listed above for the overlap (query-local angular, force as the angular output,
// mass field reads, planar copies, interleaved fractions). Lead: the overlap of angular output, masses and force means
// the compiler gave one slot range to all three, so look for a form where the angular output is not a named local at
// all (it is dead after 0xf241f) rather than another way to spell the masses.
// coldspear (12-02) second pass (fast, r1131): 693 now (was 672), 3244 B and frame 0xfc as retail; first difference
// +0x66 (acceleration spilled at +0x20, retail +0x34). BEHAVIOUR-NEUTRAL FORM KEPT THOUGH THE SCORE ROSE: the `mass`
// local is gone and the field is read at the three products and at the six final multiplies. Retail has no such
// local: it loads 0x25c from the vehicle at 0xf2554, 0xf2f87 and 0xf2fbd (after calls a local would be reloaded from
// the stack). It is the only form that gives frame 0xfc and retail length together. Revert it if Kirk prefers 672.
// Variants (score, bytes, frame; all on the r1131 base unless "on field"): angular output aimed at force 672 (0x100);
// at torque 672 (0x100); masses written into force's storage 679 (3244 B, 0xf8), with angular aimed at force 679;
// declaration order of the three transforms (transform/desired/relative, reversed) 672/672 (0x100); quaternion and
// axis outputs declared at the top 672; the mass local dropped, vector3f_scale for force and torque 711 (3224 B,
// 0xfc); force scaled by vector3f_scale, torque per component 709 (3244 B, 0xfc); local at the products, field at
// the end 710 (0xfc). On field (693): angular aimed at force 693; force by vector3f_scale 703; projected speeds
// through dot3f 723 (3261 B, 0x100); bank axis in its own { } scope 693 (same code); masses as a vector3f 719
// (3258 B, 0xf4), that with angular aimed at the masses 719, at force 729 (0x100); masses in force's storage 719
// (0xf4); point2f planar copies with the slip through them 744 (3282 B, 0x104). Declaration order does not move
// the layout, so the slot colouring is by lifetime; retail's acceleration at +0x34 (after up/quaternion at
// 0x20-0x2f) is still not reached.
// coldspear (12-02, review): the field-read form above (693) is not kept, since it raises the score; the body
// stays as it was (672).
// coldspear (12-03) helper and type walk, fast build on r1202: 672, no change (3244 B as retail). Nothing kept. The
// remaining helper candidates were already measured above (cross3f, vector3f_scale, vector3f_add_scaled are in the
// body; the rotate-about-axis helper, normalize, vehicle_magnitude, the transform builder and the staged forms are in
// the lists). New this pass: nothing that lowers the score; the retail pairs {0x1f4, 0x1f8, acceleration, deceleration}
// and {0x22c, 0x230, ...} are the 16-byte rate blocks that vehicle_approach and 0x2053c0 take as `real const *`, so a
// typed rates struct would only rename the casts at 0x22c; it cannot change the code (the callee reads rates[0..3]).
// The first difference is still the 0x100 frame against 0xfc (every stack offset below it moves).
// M3 lane GA r68 (58 fast trials across b1-b6, plain-confirmed at 650 with all 48 matched functions in src/vehicles.cpp +
// 0x2056e0 MATCH; 672 -> 650, -22, 3244/3244 B, fr=0xfc, +0x58, al 720->569, mk 479->435, 1.0f=XMM7): best form (held by machine 3): direct
// `PIN(...) / maximum_speed` + `speed / maximum_speed` (drops bounded_* and inverse_maximum; MSVC CSEs 1/max after 1st PIN
// at retail +0x4c), vehicle->unknown25c in 3 directional masses + vector3f_scale(&force/torque, vehicle->unknown25c, ...)
// (drops mass local -> fr=0xfc and exact 32-insn tail), existing dot3f for all 3 projected speeds (-> 1.0f=XMM7, +0x40),
// vehicle_friction taking `real const *friction` (reloads field on negative arm, recovers EDX=rates and EBX=state), shared
// vehicle_transform_from_vectors for transform & desired (2 callers, 0.0f stores, late scale=1.0f), and inline torque scaling
// `(rotation_axis * rate - angular_velocity) * (angular_scale * state->unknown6c)` (no torque_scale local). Also tried:
// direct /max alone 704 (keep bounded 737; +pos0/nomass/vscale 714, +dot3f 669, +const&/const* friction 665, +5-arg accel last
// 665/651, +tr_early 650/651, +masses_before_up 649/653, +normalize3d 652/655, inline transform 654); local mass for 3
// directional masses 703; scoped angular_velocity 669; vector2f/point2f planar copies 690/666 (fr=0x104/0x100); on 650:
// k,j,i up/left dots 702/713, MAX(MIN) clamp 728 (3288 B, al=485, first 1.0f=XMM7 + 0.0f=XMM4 together!), non-duplicating
// MIN then MAX 663 (3258 B, fr=0x100, al=509, 1.0f=XMM7 + 0.0f=XMM4), MAX then MIN 697, swapped-cmp/local PIN 693, inline
// vehicle_pin 718 (all 6 sites 670), staged force_add_scaled 650 (same code), bank scale+add_scaled 674, cross3f_staged 661
// (mk=431), transform before bank rotation 680 (fr=0xf8).
// Held by machine 3 (not on main): that form needs vehicle_friction to take its field as `real const *` so the
// negative arm reads it again (a re-read form, kept only with a byte match); without it the rest scores 678 at
// 3248 B (+0x2), worse than main.
// M3 lane 16 r235 (fast screen with 0x2056e0, 0x2053c0, 0xef4f0, 0xf42f0 and 0xf4360, all MATCH each run; control
// 672): the up reciprocal declared ahead of the length 672 (same code); the facing pointer declared at the top, after
// the definition, 676; the speed fraction as `speed * inverse_maximum` 672; the slip's two products with their operands
// reversed 672; the up fallback written in the short-length arm (no zeroed length, no second test) 742 (3200 B). The
// frame is still 0x100 against 0xfc.
// M3 lane 1 r211 (fast screen with 0x2056e0, 0xf42f0, 0xf4360, 0xf4250 and 0xf1380, all MATCH each run; control 672):
// the final scaling as two vector3f_scale calls on the mass local 672 (same code); the three masses from the field with
// the mass local read only for the final scaling 716 (3222 B; frame 0xfc as retail's, the slots not retail's), that
// with the two scale calls 716; the angular scale computed at its use 740; the relative transform in a block around its
// two calls 672 (same code). Ours keeps no alignment padding here (whole stack use 0x11c); retail's 0x118 is a multiple
// of 8, so retail may hold four bytes of padding and two fewer cells than ours. Body unchanged.
// M3 lane 16 r237 (fast screen with 0x2056e0, 0x2053c0, 0xef4f0, 0xf42f0 and 0xf4360, all MATCH each run; control
// 672): the left friction added per component 672 (same code); the left cross staged through its own local 672 (same
// code); planar copies of the facing and the velocity with the slip from cross_product2d 757 (3280 B, frame 0x108;
// the copies are retail's dword moves); that with the mass field read at each use 744 (3282 B, 0x104); that with the
// three masses kept in the components of the vector passed to 0x2056e0 765 (3296 B, 0xfc); those mass homes alone
// 719 (3258 B, 0xf4). Body unchanged.
// M3 lane 6 r295 (H2M_FAST with 0x2056e0, 0x2053c0 and 0xef4f0, all MATCH each run; control 672, aligned 720 /
// registers and offsets masked 479): statement orders inside the friction helper, all three sites at once: the limit
// computed ahead of the force 671 (3247 B, aligned 710, masked 420; in the left block the direction then goes to a
// stack home, where retail keeps it in XMM2); the friction magnitude named and computed first 672 (3244 B, aligned
// 733, masked 504: other code, the same count); the speed magnitude ahead of the direction 722 (3231 B); the magnitude
// and the limit ahead of the direction and the force 724; the helper as plain `inline` 672 (same code). In each form
// the friction field still loads ahead of the direction (retail loads it after the speed magnitude and reads it again
// in the negative arm). Body unchanged.
// M3 lane 4 r314 (H2M_FAST with 0x2056e0, 0x2053c0 and 0xef4f0, all MATCH each run; control 672). Retail's frame is
// packed, not padded: none of its eight called callees asks callers for an 8-aligned stack (each has a matched retail
// caller at 4 mod 8), so ours holds one more cell. Retail's homes read from its stack offsets: three masses at +4/+8/+0xc
// (forward, left, up; the force vector later takes the same 12 bytes), up at +0x10 in a 16-byte slot, speed +0x20,
// acceleration scale +0x24, maximum speed +0x28, left speed +0x2c, linear velocity +0x30, the reciprocal +0x3c, left
// sharing +0x44 with a planar copy of the linear velocity, and a planar copy of the facing at +0x58 (the slip's x87
// products read those two copies); one field load serves all three masses. Forms: the slip through cross_product2d
// on planar copies of the facing and the linear velocity 757 (3280 B, frame 0x108), the copies declared ahead of the
// turn fraction 757 (same code); with the masses as a vector3f from the field read at each use and the final scaling
// from the field 765 (3296 B, frame 0xfc as retail's, first difference +0x66); the masses' squares scaled by the field
// through vector3f_scale and the final scaling as two vector3f_scale calls on the field 751 (3278 B, +0x66); with the
// fractions as `PIN(...) / maximum_speed` 737 (3265 B); with the three projected speeds through dot3f 765 (3292 B).
// Body unchanged.
// w7a r1330 (fast, control 672, 3244 B): the three projected-speed dots rebuilt on today's body. Forward through the
// existing dot3f(&linear_velocity, facing) alone 721 (3223 B); up and left each as one expression summed k, j, i alone
// 672 (same code as the statement form, which already sums k, j, i); both together 716 (3223 B); dot3f on all three
// 710; dot3f with its arguments swapped 716/721 (identical). The recorded 668 does not reproduce on this body. Retail's
// forward dot at 0xf26aa-0xf26c7 adds j to i first (`addss xmm3, xmm0` at 0xf26b9) and k last, a (j + i) + k grouping
// that dot3f's (i + j) + k cannot give, so the written-out forward sum stays. Body unchanged.
// @retail 0xf2360
void __stdcall function_f2360(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real acceleration_scale = *(real *)(definition + 0x280);
	real boost;
	real maximum_speed;
	vector3f linear_velocity;
	vector3f angular_velocity;

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4))
	{
		boost = function_d1210(vehicle_index) * (((s_unit_definition *)definition)->unit.boost.boost_peak_power - 1.0f) + 1.0f;
	}
	else
	{
		boost = 1.0f;
	}
	maximum_speed = *(real *)(definition + 0x1f4) * boost;
	vector3f const *facing = &vehicle->local_velocity;
	function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->flags_134)->bit23))
	{
		vehicle->unknown1b8 = -1.0f;
	}
	else if (vehicle->control_flags & 2)
	{
		vehicle->unknown1b8 = 1.0f;
	}

	real climb = vehicle->unknown1b8;
	real elevation = climb *
		(0.0f > climb ? *(real *)(definition + 0x1f8) : *(real *)(definition + 0x1f4));

	vehicle_approach(&vehicle->unknown370, (real const *)(definition + 0x22c), elevation, dt);

	real speed = vehicle->speed * boost;
	real bounded_forward_speed = PIN(speed, 0.0f - maximum_speed, maximum_speed);
	real bounded_left_speed = PIN(vehicle->turn, 0.0f - maximum_speed, maximum_speed);
	real bounded_up_speed = PIN(vehicle->unknown370, 0.0f - maximum_speed, maximum_speed);
	real inverse_maximum = 1.0f / maximum_speed;
	real forward_fraction = bounded_forward_speed * inverse_maximum;
	real left_fraction = bounded_left_speed * inverse_maximum;
	real up_fraction = bounded_up_speed * inverse_maximum;
	vector3f up;

	up.i = -(facing->k * facing->i);
	up.j = -(facing->k * facing->j);
	up.k = 1.0f - facing->k * facing->k;

	real mass = vehicle->unknown25c;

	real forward_mass = mass * (forward_fraction * forward_fraction);
	real up_mass = mass * (up_fraction * up_fraction);
	real left_mass = mass * (left_fraction * left_fraction);
	real length = (real)sqrt(up.k * up.k + up.j * up.j + up.i * up.i);

	if (0.0001f > (real)fabs(length))
	{
		length = 0.0f;
	}
	else
	{
		real inverse = 1.0f / length;

		up.i = inverse * up.i;
		up.j = inverse * up.j;
		up.k = inverse * up.k;
	}
	if (length == 0.0f)
	{
		up.i = 1.0f;
		up.j = 0.0f;
		up.k = 0.0f;
	}

	vector3f left;

	cross3f(&up, facing, &left);

	real forward_speed = linear_velocity.j * facing->j;
	forward_speed += linear_velocity.i * facing->i;
	forward_speed += facing->k * linear_velocity.k;
	real up_speed = linear_velocity.k * up.k;
	up_speed += linear_velocity.j * up.j;
	up_speed += linear_velocity.i * up.i;
	real left_speed = linear_velocity.k * left.k;
	left_speed += linear_velocity.j * left.j;
	left_speed += linear_velocity.i * left.i;
	real left_force = (vehicle->turn - left_speed) * left_mass * acceleration_scale * state->unknown6c;
	real up_force = (vehicle->unknown370 - up_speed) * up_mass * acceleration_scale * state->unknown6c;
	real forward_force = (speed - forward_speed) * forward_mass * acceleration_scale * state->unknown6c;
	vector3f force;

	force.i = facing->i * forward_force + up.i * up_force + left.i * left_force;
	force.j = facing->j * forward_force + up.j * up_force + left.j * left_force;
	force.k = facing->k * forward_force + up.k * up_force + left.k * left_force;
	// Set once, before the first friction test (retail 0xf27ba-0xf2818).
	static real s_ticks = g_510c54->field_2_3 * 0.1f;

	if (vehicle->speed == 0.0f)
	{
		real friction = vehicle_friction(forward_speed, *(real *)(definition + 0x200),
			*(real *)(definition + 0x27c) * acceleration_scale, s_ticks) * state->unknown6c;

		vector3f_add_scaled(&force, facing, friction, &force);
	}
	if (vehicle->turn == 0.0f)
	{
		real friction = vehicle_friction(left_speed, *(real *)(definition + 0x238), *(real *)(definition + 0x27c), s_ticks) *
			state->unknown6c;

		vector3f_add_scaled(&force, &left, friction, &force);
	}
	if (vehicle->unknown370 == 0.0f)
	{
		real friction = vehicle_friction(up_speed, *(real *)(definition + 0x238), *(real *)(definition + 0x27c), s_ticks) *
			state->unknown6c;

		vector3f_add_scaled(&force, &up, friction, &force);
	}

	real angular_scale = *(real *)(definition + 0x270) * 15.0f;
	real maximum_turn_rate = 2.0943952f;
	real maximum_bank = 1.5707964f;

	if (*(short *)(definition + 0x218) == 4)
	{
		if (vehicle->control_flags & 0x1000)
		{
			maximum_turn_rate = g_47ff30 * maximum_turn_rate;
		}
		maximum_bank = 0.78539819f;
	}

	real turn = 0.001f > *(real *)(definition + 0x22c) ? 0.0f :
		vehicle->turn / (real)fabs(*(real *)(definition + 0x22c));
	real speed_fraction = 0.001f > maximum_speed ? 0.0f : inverse_maximum * speed;
	// Retail takes both magnitudes twice (0xf2b81-0xf2bc9), so they are not shared locals.
	real slip_scale = MAX(0.0f, vehicle_magnitude(speed_fraction) - vehicle_magnitude(turn));
	real slip = (linear_velocity.j * facing->i - facing->j * linear_velocity.i) / (real)fabs(maximum_speed) *
		slip_scale * maximum_bank;
	real bank = turn * maximum_bank * -0.25f;

	if ((bank >= 0.0f ? bank : 0.0f - bank) > maximum_bank * 0.075f)
	{
		if (0.0f > bank)
		{
			if (bank > slip)
			{
				bank = slip;
			}
		}
		else if (!(bank > slip))
		{
			bank = slip;
		}
	}
	else if ((slip >= 0.0f ? slip : 0.0f - slip) > (bank >= 0.0f ? bank : 0.0f - bank))
	{
		bank = slip;
	}
	bank = PIN(bank, 0.0f - maximum_bank, maximum_bank);

	real cosine = (real)cos(bank);
	real sine = (real)sin(bank);
	vector3f axis;
	transform4x3f desired;

	cross3f(facing, &up, &axis);
	up.i = cosine * up.i + axis.i * sine;
	up.j = cosine * up.j + axis.j * sine;
	up.k = cosine * up.k + axis.k * sine;

	transform4x3f transform;
	transform4x3f relative;
	quaternionf rotation;
	vector3f rotation_axis;
	real rotation_angle;

	transform.scale = 1.0f;
	transform.forward = vehicle->forward;
	transform.up = vehicle->up;
	memset(&transform.position, 0, sizeof(transform.position));
	cross3f(&vehicle->up, &vehicle->forward, &transform.left);
	desired.scale = 1.0f;
	desired.forward = *facing;
	cross3f(&up, facing, &desired.left);
	desired.up = up;
	desired.position.x = 0.0f;
	desired.position.y = 0.0f;
	desired.position.z = 0.0f;
	function_141590(&transform, &transform);
	function_142a60(&desired, &transform, &relative);
	function_141f60(&relative.rotation, &rotation);
	function_11d790(&rotation, &rotation_angle, &rotation_axis);

	real rate = PIN(rotation_angle * maximum_turn_rate * 0.95492965f, 0.0f - maximum_turn_rate, maximum_turn_rate);
	vector3f torque;

	torque.i = rotation_axis.i * rate - vehicle->angular_velocity.i;
	torque.j = rotation_axis.j * rate - vehicle->angular_velocity.j;
	torque.k = rotation_axis.k * rate - vehicle->angular_velocity.k;
	vector3f_scale(&torque, angular_scale * state->unknown6c, &torque);
	force.i *= mass;
	force.j *= mass;
	force.k *= mass;
	torque.i *= mass;
	torque.j *= mass;
	torque.k *= mass;
	function_2056e0(vehicle_index, state, 0.0f, &force, &torque);
}

/* a pointer to the zero point (0x468774, to 0x440af4) */
point2f *g_468774 = (point2f *)g_440af4;

real normalize2d(point2f *v);
real function_30bf0(vector3f *v);
void function_ba690(long object_index, long *state_count, byte **states, long *a, long *b);
bool __stdcall function_a75d0(vector3f *vector, real maximum);
extern vector3f *g_4687a4;

/* a real's sign as an integer */
PRIVATE inline long vehicle_sign(real value)
{
	return value == 0.0f ? 0 : (0.0f > value ? -1 : 1);
}

/* how far an angle from straight ahead turns toward the side: 1 at 0, 0 at
   a right angle, and from there to -1 behind */
PRIVATE inline real vehicle_angle_fraction(real angle)
{
	return (1.5707964f - (real)fabs(angle)) * 0.63661975f;
}

/* the physics of type 4 vehicles (the walking and skating ones): forces
   toward the controls' speed in the facing's frame, a yaw torque toward the
   steering, torques that hold the vehicle upright while it is off the
   ground, and its boost */
// MiniMax I (11-20): no new form, no lower score (1000): this round only re-measured the body; the frame is still 0x78 against retail's 0x74 and the velocity and force homes between them are not one uniform shift, and retail inlines 0x142640 and 0x1427f0 where this file calls them - both live in files this lane may not edit: BLOCKED-BY 0x142640 and 0x1427f0.
// MiniMax I (11-19): no new form, no lower score (1000): the frame is still 0x78 against retail's 0x74 and the velocity and force homes between them are not one uniform shift, and retail inlines 0x142640 and 0x1427f0 where this file calls them - both live in files this lane may not edit, so the inlining and the frame cannot be reached from here.
// MiniMax C (11-15): no new form, no lower score (1000): the frame is still 0x78 against retail's 0x74 and the velocity
// and force homes between them are still not one uniform shift; retail inlines 0x142640 and 0x1427f0 where this file
// calls them, and both helpers live in files this lane may not edit, so the inlining and the frame cannot be reached
// from here: BLOCKED-BY 0x142640 and 0x1427f0.
// MiniMax B (11-13): no new form, no lower score (1000): our frame is a dword bigger than retail's 0x74 and the velocity
// and force blocks build differently from the head; the scaled values' homes stay blocked by 0x1427f0/0x142640 (the
// header's matrix_transform_vector has no scale step).
// MiniMax G (11-12): no new form, no lower score (1000); the frame is 0x80 against retail's 0x74 and the velocity and force
// homes are not one uniform shift; retail inlines 0x142640 and 0x1427f0 while this file calls them, and those helpers are
// in a file that is not mine, so the inlining cannot be reached from here.
// MiniMax B (11-11): no new form, no lower score (1000): the frame gap of twelve bytes and the mismatched homes stay;
// the velocity and the force are not the same pair of homes, so no single local accounts for it.
// MiniMax C (11-10): no new form tried, no lower score (1000); the frame is 0x80 against retail's 0x74 and the velocity and force homes between them are not one uniform shift, and the forms in the note below (the velocity as scalars, the acceleration producers, the contact results and the two helpers' inlining) all land above 1000.
// MiniMax H (11-20): no new form, no lower score (1000): the frame is 0x78 against retail's 0x74 and that is the first difference, with the two parameter loads and the first local all four bytes higher here (esp+0x8c and esp+0x90 against esp+0x88 and esp+0x8c, and the local at esp+0x48 against esp+0x44), so this frame carries one dword more than retail's; the homes between them are not one uniform shift, so dropping that dword alone would not line the rest up, and the velocity and force homes stay blocked by 0x142640 and 0x1427f0 in another file.
// MiniMax R (11-20): no new form, no lower score (1000, 4698 bytes, retail 4666): the frame is 0x78 against retail's
// 0x74, with the two parameter loads and the first local four bytes higher here, and the velocity and force homes stay
// where they are because retail inlines 0x142640 and 0x1427f0 while this file calls them in another file, so those
// helpers' inlining cannot be reached from here.
// score 1000 (was 1052): Statement-by-statement walk against retail (2026-11-06, v1B) found no behaviour difference
// MiniMax R (11-06): no new form, no lower score (1000); the frame is 0x78 against retail's 0x74 and the homes
// between them are not one uniform shift (the parameter reloads sit 4 apart, the pair at esp+0x64 0x10 apart and the
// first float home 8 the other way), so it is not a single missing local; the column alignment of this round
// finds no earlier split to work from.
// Earlier at 1000 (was 1052). Statement-by-statement walk against retail (2026-11-06, v1B) found no behaviour difference
// (field offsets, the 29 constants, condition directions, callee arguments, loop shapes and local types agree).
// Retail takes |pitch_slope|, |roll_slope|, the yaw |arg| and the |target| / |steering| pair in the yaw test by
// comparison (comiss; 0 - x), not x87 fabs: vehicle_magnitude() gives that (1052 -> 1009, 1092 instructions each);
// the yaw test as `|steering| < |target| * dt * 2` 1008; the ground-contact count loop outside its own `count > 0`
// with a second guard on the division, as retail tests count twice, 1000 (tail now agrees). Still differs: frame 0x78
// versus 0x74, which shifts every stack offset; retail calls 0xa75d0 (ours inlines it, also without its `inline`) and
// inlines 0x142640 (ours calls it, then spills acceleration to a copy); velocity and force homes.
// Tried this round: velocity as three scalars 1059, plus a matrix-scale local 1060; sign(steering) multiplied first in
// the yaw target (retail evaluates it first) 1024.
// MiniMax R (11-06): no new form, no lower score (1000); the frame is 0x78 against retail's 0x74 and the homes
// between them are not one uniform shift (the parameter reloads sit 4 apart, the pair at esp+0x64 0x10 apart and the
// first float home 8 the other way), so it is not a single missing local; the column alignment of this round
// finds no earlier split to work from.
// Existing inverse transform 1137; forward transform and accumulation 1053 kept;
// both 1238; shared cross products 1130; inverse/cross 1134; forward/cross 1056;
// all three 1222; all with mass scales 1254. Plain confirms the shared in-place
// forward transform and vector accumulation; original incoming-velocity calculation kept.
// Round 304: scalar incoming velocity/shared yaw/shared airborne producers in seven
// nonempty combinations 1094/1072/1064/1066/1062/1053/1089; all with force/velocity role names 1089.
// Original-graph persistent/planar/later/all native frame-object name families 1053/1053/1053/1053.
// Original body restored; the frame remains 0x80 versus 0x74.
// Round 44 (lane 11): the permutation count/pointer through the existing 0xba690 1052 (kept: removes the helper's
// body written by hand); the velocity transform through the existing 0x1427f0 1238 at 4511 bytes (out of line:
// its /Ob1 file; retail inlines it here, x, y and z in registers with only the forward and left rows stored);
// 0x1427f0 marked inline at its definition 1084 (frame 0x84) but matched 0x210770 then breaks (48); a
// __forceinline redeclaration here 1238 (ignored). The frame stays 0x80 against 0x74 (a flags lead).
// Round 469: Angular-output/scaled-velocity/heading-pair lifetime scopes in seven nonempty
// combinations, then all with input declared at consumption: 1053/1053/1053/1053/1053/1053/1053/1053.
// Every initializer, expression and call restored; frame 0x80 versus 0x74 remains.
// J224: Live zero-vector receiver 1095; existing setters for both initial outputs 1092;
// both 1106; incoming-velocity setter 1060; zero/incoming 1113; output/incoming 1089;
// all 1126; all with one real velocity scratch buffer 1127. Live-zero forms use frame
// 0x7c versus retail 0x74 but regress. Original complete executable body restored;
// two incomplete-image comparisons excluded and completed on exact archived sources.
// P252: Low-byte flag payload/full-width driven/full-width paired direction truths, subsets 1/2/4/3/5/6/7:
// 1053/1052/1095/1099/1080/1110/1080; all native byte carriers 1053. Subsets 4/3/5/6/7 shrink the frame to
// 0x7c but regress; original complete body and 0x80 frame restored.
// J238: Queried-velocity ownership 1056; complete native scale producers 1061; actual point-output
// cursor 1058; query/scales 1066; query/point 1046 at retail length (six-point gain rejected);
// scales/point 1066; all 1054; all plus contact-count cursor 1054. Coordinated forward-transform inline
// declaration 1174 loses matched 0x16c2f0 (107) and is restored. Original complete body and
// declarations restored; frame 0x80 versus 0x74 and velocity/force homes remain.
// B358: Named repeated pitch/roll scales / one stable active-phase admission /
// separate native point-loop indices, subsets 1/2/4/3/5/6/7:
// 1067/1102/1052/1091/1067/1102/1091; all with paired shared projections 1091.
// Frame remains 0x80 versus 0x74. Complete original body and all evaluations restored.
// F329: Shared normalized forward, shared lateral-axis storage and uniform definition
// fields, seven subsets: 1053/1053/1176/1053/1188/1212/1197; all with shared-role
// names 1197. Forward storage reaches retail length but uses frame 0x84. All restored;
// original frame 0x80 versus 0x74 and force/velocity homes remain.
// N322: Scalar control/upright-target/upright-error storage, subsets 1/2/4/3/5/6/7:
// 1095/1076/1076/1061/1053/1069/1061; all plus scalar lateral storage 1077.
// Control/error storage reaches retail length with frame 0x84 but regresses; original body restored.
// F344: Completed speed/acceleration-policy/yaw-policy scopes, seven nonempty
// subsets, and completed airborne target/axis/error scope: 1052 each. Frame stays
// 0x80 versus 0x74; original complete body restored. Extra scope-only probe 1052
// excluded from eight-trial credit because it closes no additional local lifetime.
// DH308: Existing integer sign helper zero-result/positive-result/nested-result/flat-result/early-return/
// nonzero-result/negative-first correction/negative-first conditional: 1057/1049/1052/1052/1052/1057/1051/1052.
// NOT kept: best gain is three points; all retain frame 0x80 versus 0x74. Original helper and body restored.
// DL251: Plain yaw/airborne torque component loops with long/none, none/long, long/long,
// unsigned/none, none/unsigned, unsigned/unsigned, long/unsigned and unsigned/long ordinals; frame
// remains 0x80 versus 0x74: 1096/1080/1113/1096/1080/1113/1113/1113.
// Original complete source restored; no eligible gain.
// N335: Native inverse-scale/paired damping/final mass loops, subsets 1/2/4/3/5/6/7:
// 1080/1068/1091/1080/1086/1102/1088; complete unsigned loops 1088. All regress with frame 0x80.
// Original body restored; velocity and force homes remain.
// Round 555: Existing setters for acceleration, both lateral axes and boost
// direction, seven subsets; all plus yaw update: 1052/1060/1053/1060/1053/1060/1060/1060.
// Original complete body restored; frame/force/velocity ownership still differs.
// P297: Existing ground/yaw/boost dot3f producers, seven subsets, then all with the
// angle producer forced inline: 1051/1071/1068/1071/1068/1071/1071/1071. NOT kept: changed float trees require equality; original body/helpers restored.
// F354: Live default-target receiver/repeated steering direction/fraction numerator,
// singles and pairs/all/all forced inline: 1077/1047/1053/1089/1060/1053/1105/1105.
// NOT kept: best gain five is below eight; frame stays 0x80 versus 0x74; original body/helper restored.
// DH323: Repeated clamp inputs at yaw/paired upright controls/final ground
// fraction, subsets 1/2/4/3/5/6/7 1068/1064/1052/1068/1068/1064/1068; all plus boost fade 1068.
// NOT kept: ties or regressions, frame remains 0x80 versus 0x74. Original
// complete expressions, helper contracts and body restored.
// P297: Existing ground/yaw/boost dot3f producers, seven subsets, then all with the
// angle producer forced inline: 1051/1071/1068/1071/1068/1071/1071/1071. NOT kept: changed float trees require equality; original body/helpers restored.
// M350: Existing angle producer magnitude mutable/const 1057/1057; complete
// result initialized/assigned/const 1052/1052/1052; magnitude plus result,
// result-first and both const 1053/1053/1053. Frame stays 0x80; original
// helper/body restored, with force/velocity homes still differing.
// DH325: Native force/torque/working-velocity memcpy subsets 1/2/4/3/5/6/7:
// 1052/1052/1052/1052/1052/1052/1052; complete memmove 1093. All restored;
// frame 0x80 versus 0x74 and original force/velocity homes remain.
// F379: Direct two-use driving/braking outcomes from the original control test,
// bool/byte/short/long and complements: 1057/1057/1056/1057/1057/1057/1056/1057.
// NOT kept: regressions; original whole body restored, frame 0x80 versus 0x74 and force/velocity homes remain.
// Y579: Conditional working-velocity value/branch receiver/conditional receiver/
// setter producers, original/query-owned output: 1095/1072/1055/1042/1116/1111/1111/1072.
// NOT kept: 1042 shortens to 4639/4666, away from retail; all retain frame 0x80. Original full body restored.
// Y579: Existing limiter inline summary removed: 1052, other user 433 -> 514.
// NOT kept: shared-user regression; original declaration and complete body restored.
// M376: Existing float CRT initial-angle/paired-heading/body-magnitude producers,
// Seven subsets, then angle-helper magnitude: 1053/1053/1056/1057/1053/1068/1050/1053.
// NOT kept: best 1050 gains only two; frame stays 0x80 versus 0x74.
// Original APIs, private helper and complete body restored.
// Y589: Complete branch-owned scalar velocity, nonunit/unit/captured/conditional
// producers, original or projection-end scope: 1036/1064/1058/1091 twice.
// NOT kept: frame remains 0x80; 1036 shortens to 4639/4666, farther from retail.
// Original full body, velocity values, helpers and call inputs restored.
// Y591: Initialized facing/forward/paired airborne planar objects, seven subsets,
// then all plus initialized control point: 1052 each. NOT kept: no gain; frame
// remains 0x80 versus 0x74. Original full body and helper contracts restored.
// Y594: Two-entry planar direction table, for/while long/dword/short/word
// normalization traversals: 1125/1125/1114/1114/1125/1125/1114/1114. NOT kept:
// frames 0x84/0x88 and lengths 4706/4694 move away from native 0x74/4666.
// Original complete body restored; incoming velocity and force homes remain.
// Y596: Complete planar projection pair/array, assigned/entry/initialized/readonly outputs:
// 1057/1057/1057/1057/1057/1057/1057/1057. NOT kept: no equality; frame stays 0x80 versus 0x74; original full body restored.
// Y598: Persistent default outputs, aggregate/scalar force/torque/both, then force/both assignments:
// 1074/1095/1078/1074/1095/1078/1052/1052. NOT kept: no exact constructor result.
// Original complete body restored; frame 0x80 versus 0x74 and velocity/force homes remain.
// P334: Native inverse/damping/paired-mass component-transform contracts,
// seven subsets then queried-velocity range copy: 1090/1105/1078/1074/1093/1138/1118/1138.
// NOT kept: no eligible native frame/velocity/force-home recovery; original complete body restored.
// Permuter, 30 minutes (11-06): 913 from 976 (fast), only with both atan2 calls' arguments swapped (a behaviour change) and
// a volatile heading_side. Not kept.
// P386: Final contact results seeded / complete / conditional, both test orders, then twice-used gaps:
// 1012/1000/1000/1019/1005/1005/1000/1010. NOT kept: ties or regressions; joined/reordered nonmatching stores rejected.
// Native frame 0x74 and velocity/output homes remain; original complete body restored.
// P396: Independent forward/side acceleration selections, complete conditional/braking-first
// single/paired/mixed producers: 1001/1000/1001/1093/1093/1001/1093/1093. NOT kept: ties or regressions;
// native frame/velocity/force homes remain. Original entire body restored.
// Round 165 (m3 lane 6, fast): retail calls 0xa75d0 and inlines 0x142640 (and 0x1427f0); ours the reverse. `inline` on
// 0x142640's definition 1233 at 4794 bytes (frame 0x7c: both helpers then inline here) and matched 0x16c2f0 inlines it too
// (107); 0xa75d0's definition without `inline` 1000 (still inlined here: its file auto-inlines; 0x1f0870 347 -> 492, both fast),
// so both decisions follow the helpers' file flags (a flags lead for the user, not a source form). The two acceleration
// scalings through vector3f_scale 1000 (same code, kept: an existing helper for its body written out); the inverse
// scale through vector3f_scale 1058 (4682 bytes); the transformed velocity as a vector3f local (all three rows) 1064
// (4682 bytes, frame 0x7c); velocity as the scalars x, y, z in 0x1427f0's order 1059 (the listed scalar form: retail's
// three loads, but the scaled values copy before the products), with `x *= inverse` 1059 (same code).
// Round 76 (m3 lane 14, fast): this file is /Ob1, so only functions marked inline are inlined here: 0xa75d0 is marked
// inline at its definition (its other callers need that), 0x142640 and 0x1427f0 are not (their file is held this round).
// Tried: a `__forceinline` declaration of 0x142640 in this file 1000 (ignored: still called); an `inline` declaration
// 1000 (ignored); the velocity read into three scalars as 0x1427f0 reads them and the two speeds written into a
// vector3f (retail keeps them in two adjacent slots, the helper's output with its third row dropped) 1079 (4634 bytes;
// the head then loads scale, 1.0 and x, y, z as retail, but the scaled values get copies at the join), with `x *= inverse`
// 1079; the existing 0x1427f0 called with that output 1174 (out of line; a re-measure of round 44's form). The header's
// matrix_transform_vector has no scale step, so it is not 0x142640. BLOCKED-BY 0x1427f0/0x142640 inlining.
// MiniMax I (11-17): no new form, no lower score (1000): the frame stays 0x78 against retail's 0x74, so every
// stack home sits four bytes higher, retail keeps the matrix products in the XMM registers where this build
// spills them, and the transform helpers' inlining is decided in their own file (BLOCKED-BY 0x142640 and
// 0x1427f0), so the two bodies differ in shape from the first difference on.
// MiniMax B (11-14): no new form, no lower score (1000): the frame is 0x78 here and 0x74 in retail, so
// every stack home sits four bytes higher, and retail inlines 0x142640 and 0x1427f0 from another file
// (BLOCKED-BY), which is why the two bodies differ in shape from the first difference on.
// MiniMax A (11-13): no new form tried this round, no lower score (1000): the frame is 0x78 here and 0x74 in
// retail, and retail keeps the matrix products in the XMM registers where this build spills them to the stack
// and reads the parity flags with lahf, so the two bodies have different shapes from the first difference on.
// MiniMax C (11-14): no new form, no lower score (1000); the frame still reserves 0x78 against retail's
// 0x74, so every stack home sits four bytes higher.
// MiniMax G (11-20): no new form, no lower score (1000): the frame still reserves 0x78 against retail's 0x74, so every stack home sits four bytes higher, and retail keeps the matrix products in the XMM registers where this build spills them to the stack; the body is 32 bytes longer than retail's.
// MiniMax S (11-14): no new form, no lower score (1000): the frame still reserves 0x78 against retail's 0x74, so every stack home sits four bytes higher, and retail keeps the matrix products in the XMM registers where this build spills them to the stack.
// Planar acceleration through scalars 1127, a point 1120, deferred zero 1067,
// or aggregate initialization 1000. Consuming the transform return in those forms 1156/1166/1083/1024.
// NOT kept: none recovers the 0x74 frame. The return pointer adds frame storage, and
// even the shorter deferred-zero form raises the score.
// In-place force, torque, or both through the shared scaler 1000 each. Staged force, torque, both, and both
// mixed scaler/setter forms 1000 each. NOT kept: the frame stays 0x78 at 4698 bytes and the force, torque and
// mass homes remain unchanged.
// Reuse the angular query workspace for the rotated control components. Direct
// stores or vector setter, with or without one control sample, 1109/1071/1153/1071.
// With the in-place velocity scaler, 1126/1108/1161/1108. NOT kept: the frame
// stays 0x78 or grows to 0x7c, and the extent and score increase.
// coldspear (12-02) walk against retail, fast build on r1131: 1000, unchanged; no BEHAVIOUR difference found, no
// source change kept. Walked all 1093 retail lines against this body: the head and the dt/boost/steering input
// (0x3073-0x3248), the speed-limit and slope terms (0x326b-0x3459), the heading and acceleration limit (0x34af-0x35df),
// the yaw block (0x3718-0x39a7), the airborne block (0x39b5-0x3d6d), the glide block (0x3d6d-0x401e), the mass scaling
// (0x401e-0x4078), the wobble loop (0x4080-0x4134), the 0x2056e0 call (0x4134-0x4161) and the grounded fade
// (0x4166-0x4247) all agree in operands, constants, operand order, comparisons and call arguments.
// What differs is inlining and layout, in three places (the frame is 0x74 in retail):
//  - retail CALLS 0xa75d0 (0xf35ef, its only call here) and INLINES 0x142640 (0xf3633-0xf3703); ours is the reverse;
//  - retail also INLINES 0xba690 (0xf4080-0xf40bf: word 0x118 / 10 by imul 0x66666667, word 0x11a offset, 2 * count
//    for the permutations); ours calls it. The two other callers' (0xba590, 0xd9f70, 0xea6b0) copies stay calls;
//  - retail copies nothing for the transformed velocity: xmm1..xmm3 come from the linear velocity at 0xf30dd-0xf30e9
//    and are scaled in place; ours copies it through eax/ecx/edx first (0x74..0x7c) when it is a vector3f local.
// Forms measured this round (fast, all reverted except the note): 0xa75d0's file with /Ob1 and its `inline` dropped
// (the only way to make this call site CALL it; 4602 bytes, 1116); that plus 0x141590's file /Ob2 so 0x142640 inlines
// (4723, 1150, frame 0x80); that plus 0x142640's body written out here (4771, 1205); 0xa75d0 called, 0x142640 and
// 0xba690 both written out here (4714, 1106, frame 0x7c: the transform block then equals retail's 0xf3633-0xf3703
// instruction for instruction apart from stack homes); the same with the velocity as three scalars (4698, 1091, frame
// 0x7c). Dropping /Ob1 from this file changes nothing (4698, 1000): the callee's file flags decide, not this one's.
// NOT kept: each needs 0xa75d0 out of line, which changes 0x1f0870 and 0x1d24a0 (the flags/`inline` lead of round 165),
// and the written-out bodies are twins of 0x142640/0xba690 that do not give a MATCH. The frame still reserves 0x7c.
// Lead: a call/inline split like retail's needs per-function inlining control (0xa75d0 out, 0x142640 and 0xba690 in).
// coldspear (12-02) second pass, local forms only against the unchanged baseline (1000, 4698 bytes, frame 0x78):
// the scaled velocity as three scalars loaded at the top of the block 1059 (4650 bytes), the same declared next to the
// scale test 1059. Both keep the frame at 0x78 and copy the registers (movaps) where retail scales xmm1..xmm3 in place,
// because xmm6 holds 1.0 later here; NOT kept (higher). Retail keeps forward_speed and left_speed in the acceleration
// vector's own stack home (stored at 0xf312e/0xf3157 to esp+0x60/0x64, read back at 0xf3490/0xf34c4, overwritten by
// acceleration.i/.j): written that way (acceleration declared in the outer block, the two dots assigned into
// acceleration.i/.j, then acceleration.i = inverse_dt * (target_forward - acceleration.i)) 1047 (4634 bytes,
// frame 0x70:
// the dt home 0x1c and the mass home 0x38 now equal retail's, the frame is 4 under retail's 0x74); with the velocity
// scalars 1053; with the velocity scaled as inverse * v 1047; with acceleration.k = 0 set beside the speeds 1053;
// the force/torque/linear/angular declaration order permuted (L A F T, F L T A, acceleration at the top) 1047 each,
// the same bytes, so the frame homes do not follow declaration order. NOT kept: each is above 1000; the shared-home
// form is only inferred from the stack homes. The remaining 4 bytes of retail's frame are a hole at esp+0x40.
// coldspear (12-03) helper and type walk, fast build on r1202: 1000, unchanged; no source change kept. Re-measured
// here (v3 worktree): 1000 at 4698 B against retail's 4666, frame 0x78 against 0x74. Tried, all against that control:
//  - velocity as three scalars read from linear_velocity (retail's 0xf30dd-0xf30e9 load xmm1-xmm3 straight from the
//    ba1d0 output and scale them in place): 1059 (4650 B). The loads then equal retail's, but the scale lands in xmm6
//    (retail xmm4, read once for the compare and the divide) and the velocity in xmm4/xmm5/xmm3 with movaps copies to
//    xmm1/xmm2 at the join; with `inverse * v` 1059, with a local copy of the scale 1060, with forward_speed and
//    left_speed written into acceleration.i/.j (retail keeps them in that home, 0xf312e/0xf3157) 1053 (4682 B).
//  - cross3f(&vehicle->up, &vehicle->forward, &left) at the airborne block's cross 1088 (4714 B; stack-masked aligned
//    diff 802 against 888, but the positional score rises); at the glide block's cross 1022 (4666 B, retail's length
//    exactly, same-length but misaligned); cross3f(&left, up, &direction) 1077; glide + direction 1040; airborne +
//    glide 1042; all three 1040; glide + scalars 1037. None is kept: each raises the score.
//  - force and torque scaled by the mass through vector3f_scale: 1000 (same code, not kept: no score change).
//  - file-scope `#pragma inline_depth(0)` pair around this function: 1119 (4697 B; 39 calls against retail's 9: every
//    inline helper becomes a call, so it cannot make 0xa75d0 alone a call); inline_depth(1) 1000 (same code).
//  - the vehicle definition typed as a struct (0x1f0 short, the speed and acceleration reals at 0x1f4-0x238, 0x218
//    short, 0x24c, 0x2e0, 0x2e8 count and 0x2ec points) for this function and 0xf4800: 1000 and 959, identical code
//    (the member loads equal the raw-offset ones), so not kept.
// No behaviour difference found (every definition and vehicle offset in this body read the same number of times in
// retail: 0x1f4 twice, 0x218 twice, 0x2e8 three times, 0x370 fifteen times). The score stays decided by the call/inline
// split (retail calls 0xa75d0 and inlines 0x142640 and 0xba690) and the xmm numbering that follows from it.
// M3 lane 6 r291 (fast screen with 0xa75d0, 0x142640, 0xba690 and 0xf6670, all MATCH; control 1000 at 4698 B, aligned
// 893, masked 474; body unchanged). Re-measured call set: ours makes nine calls, as retail does; 0xba690 now expands
// here as in retail (and in the matched 0xf6670), so the split left is 0xa75d0 (ours expands it, retail calls it) and
// 0x142640 (ours calls it, retail expands it). Velocity forms, none lower: the linear velocity scaled in place with no
// copy 1078 (4714 B, aligned 892), the same through a pointer local 1076 (4714 B), the scaled copy in an if arm with
// the plain copy in the else arm 1088 (aligned 895), the scale through vector3f_scale on the copy 1058 (aligned 903),
// vector3f_scale on the linear velocity in place 1101 (4730 B).
// M3 lane 16 r237 (fast screen with 0xa75d0, 0x142640, 0xba690 and 0xf6670, all MATCH each run; control 1000 at
// 4698 B, aligned 893, masked 474). Main's one-use locals read in place, one at a time: the add-scaled factor 1041
// (4650 B, aligned 1132); the yaw acceleration 1041 (4650 B, aligned 1144); the heading's side weight 1090 (aligned
// 920); the upright floor 1095 (4735 B); the fade 1000 (same code); the pitch and roll errors 1408 (4938 B: the clamp
// macro repeats its argument); the speed side weight 1044 (4682 B). None lower. Body unchanged.
// M3 lane 6 r295 (H2M_FAST with 0xa75d0, 0x142640, 0xba690 and 0xf6670, all MATCH each run; control 1000 at 4698 B,
// aligned 893, masked 474): the yaw torque added through vector3f_add_scaled on the up vector 1043 (4698 B, aligned
// 1144, masked 548); the same for the lift on the force and for the pitch on the torque 1000 each; the slowdown cap as
// a ternary 1000; the boost folded into the maximum acceleration before the 0xa75d0 call 1000; the halving of the
// acceleration written per component 1000 (all five the same code as the control). The score is still set by the
// call/inline split (0xa75d0 expanded here, 0x142640 called) and the 0x78 frame against 0x74. Body unchanged.
// M3 lane 4 r314 (H2M_FAST with 0xa75d0, 0x142640, 0xba690 and 0xf6670, all MATCH each run; control 1000 at 4698 B).
// Call-site probe (diagnostic, reverted): one extra test around the 0xa75d0 call makes it a call here (1075, 4634 B,
// the call set then retail's apart from 0x142640), two tests 1040 (4666 B), so this site is one halving hotter than
// retail's, though retail's bytes show no test there and the enclosing chain (the up.k and +0x370 tests) agrees.
// `inline` on 0x142640 (match-only, diagnostic) expands it here but keeps 0xa75d0 expanded (1233, 4794 B) and costs
// 0x16c2f0 (107); with the extra test as well, retail's whole call set, 1133 (4730 B). Forms: the 0xa75d0 call through a
// forced-inline wrapper 1000, through a plain inline wrapper 1000, the limit, the two slow-bit scalings and the
// transform in one forced-inline helper 1000, the slowdown's `&&` as two nested tests 1000, the throttle/steering
// test inverted with the driven arm first 1000 (the same code each). Body unchanged.
// @retail 0xf3010
void __stdcall function_f3010(long vehicle_index, s_vehicle_physics_state *state, real steering)
{
	real dt = g_510c54->rate;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = VEHICLE_DEFINITION_GET(vehicle);
	real mass = vehicle->unknown25c;
	vector3f force = *g_4687a4;
	vector3f torque = *g_4687a4;
	vector3f linear_velocity;
	vector3f angular_velocity;
	long i;

	function_ba1d0(vehicle_index, &linear_velocity, &angular_velocity);
	if (vehicle->up.k > -0.2f)
	{
		vector3f velocity = linear_velocity;
		point2f facing;
		point2f forward;
		point2f input;

		if (state->matrix.scale != 1.0f)
		{
			real inverse = 1.0f / state->matrix.scale;

			velocity.i *= inverse;
			velocity.j *= inverse;
			velocity.k *= inverse;
		}

		real forward_speed = state->matrix.forward.k * velocity.k + state->matrix.forward.j * velocity.j +
			state->matrix.forward.i * velocity.i;
		real left_speed = state->matrix.left.k * velocity.k + state->matrix.left.j * velocity.j +
			state->matrix.left.i * velocity.i;

		facing.x = vehicle->local_velocity.i;
		facing.y = vehicle->local_velocity.j;
		normalize2d(&facing);
		forward.x = vehicle->forward.i;
		forward.y = vehicle->forward.j;
		normalize2d(&forward);

		real cosine = forward.x * facing.x + forward.y * facing.y;
		real sine = facing.y * forward.x - forward.y * facing.x;

		input.y = cosine * vehicle->steering + sine * vehicle->throttle;
		input.x = cosine * vehicle->throttle - sine * vehicle->steering;
		if (vehicle->unknown370 > 0.0f)
		{
			word flags = *(word *)&vehicle->flags348;
			real boost = 1.0f;

			if (TEST_FIELD_BIT((flags >> 4) & 1))
			{
				boost = function_d1210(vehicle_index) * (((s_unit_definition *)definition)->unit.boost.boost_peak_power - 1.0f) + 1.0f;
			}

			real angle = (real)atan2(input.y, input.x);
			real forward_fraction = vehicle_angle_fraction(angle);
			real forward_weight = (real)fabs(forward_fraction);
			real side_fraction = (1.0f - forward_weight) * (angle > 0.0f ? 1.0f : -1.0f);
			real side_weight = (real)fabs(side_fraction);
			bool forwards = forward_fraction > 0.0f;
			bool leftwards = side_fraction > 0.0f;
			real forward_speed_maximum = forwards ? *(real *)(definition + 0x1f4) : *(real *)(definition + 0x1f8);
			real side_speed_maximum = leftwards ? *(real *)(definition + 0x22c) : *(real *)(definition + 0x230);

			if (*(short *)(definition + 0x218) == 1)
			{
				real pitch = (real)atan2(state->matrix.forward.k, sqrt(state->matrix.forward.i * state->matrix.forward.i +
					state->matrix.forward.j * state->matrix.forward.j));
				real roll = (real)atan2(state->matrix.left.k, sqrt(state->matrix.left.i * state->matrix.left.i +
					state->matrix.left.j * state->matrix.left.j));
				real pitch_slope = pitch * 2.3149807f * (pitch * 2.3149807f);
				real roll_slope = roll * 2.3149807f * (roll * 2.3149807f);

				pitch_slope = pitch_slope > 1.0f ? 1.0f : pitch_slope;
				roll_slope = roll_slope > 1.0f ? 1.0f : roll_slope;
				forward_speed_maximum -= (forwards == (pitch > 0.0f) ? 1.0f : -1.0f) * vehicle_magnitude(pitch_slope) *
					forward_speed_maximum * 0.33f;
				side_speed_maximum -= (leftwards == (roll > 0.0f) ? 1.0f : -1.0f) * vehicle_magnitude(roll_slope) *
					side_speed_maximum * 0.33f;
			}

			real target_speed = side_speed_maximum * side_weight + forward_speed_maximum * forward_weight;

			if (TEST_FIELD_BIT((flags >> 3) & 1))
			{
				target_speed *= 0.8f;
			}
			target_speed *= boost;

			real target_forward = target_speed * input.x;
			real target_left = target_speed * input.y;
			real inverse_dt = 1.0f / dt;
			vector3f acceleration;

			acceleration.i = inverse_dt * (target_forward - forward_speed);
			acceleration.j = inverse_dt * (target_left - left_speed);
			acceleration.k = 0.0f;

			bool driven;
			real heading;

			if (vehicle->throttle == 0.0f && vehicle->steering == 0.0f)
			{
				driven = false;
				heading = (real)atan2(-acceleration.j, -acceleration.i);
			}
			else
			{
				driven = true;
				heading = (real)atan2(target_left, target_forward);
			}

			real heading_forward = (real)fabs(vehicle_angle_fraction(heading));
			real heading_side = (real)fabs((1.0f - heading_forward) * (heading > 0.0f ? 1.0f : -1.0f));
			real forward_acceleration;
			real side_acceleration;

			if (driven)
			{
				forward_acceleration = *(real *)(definition + 0x1fc);
				side_acceleration = *(real *)(definition + 0x234);
			}
			else
			{
				forward_acceleration = *(real *)(definition + 0x200);
				side_acceleration = *(real *)(definition + 0x238);
			}

			real maximum_acceleration = side_acceleration * heading_side + forward_acceleration * heading_forward;

			if (vehicle->unknown34f > 0 && (real)fabs(steering) > 0.78539819f)
			{
				real slowdown = vehicle->unknown34f * 0.05f;

				if (slowdown > 0.98f)
				{
					slowdown = 0.98f;
				}
				maximum_acceleration = (1.0f - slowdown) * maximum_acceleration;
			}
			function_a75d0(&acceleration, maximum_acceleration * boost);
			if (vehicle->unknown352 & 0x20)
			{
				vector3f_scale(&acceleration, 0.5f, &acceleration);
			}
			else if (vehicle->unknown352 & 0x10)
			{
				vector3f_scale(&acceleration, 0.9f, &acceleration);
			}
			function_142640(&state->matrix, &acceleration, &acceleration);

			real scale = state->unknown6c * vehicle->unknown370;

			vector3f_add_scaled(&force, &acceleration, scale, &force);
		}
		if (vehicle->unknown370 > 0.0f)
		{
			short kind = *(short *)(definition + 0x218);
			real arg_3097c5;
			real maximum_yaw_acceleration;

			if (kind != 1 && kind != 2 && kind != 3)
			{
				arg_3097c5 = vehicle->angular_velocity.k * vehicle->up.k + vehicle->angular_velocity.j * vehicle->up.j +
					vehicle->angular_velocity.i * vehicle->up.i;
				maximum_yaw_acceleration = 3.1415927f;
			}
			else
			{
				arg_3097c5 = (vehicle->up.k * vehicle->angular_velocity.k + vehicle->up.j * vehicle->angular_velocity.j +
					vehicle->angular_velocity.i * vehicle->up.i + vehicle->angular_velocity.k) * 0.5f;
				maximum_yaw_acceleration = 4.712389f;
				if ((steering > 0.0f) != (arg_3097c5 > 0.0f))
				{
					real magnitude = PIN(vehicle_magnitude(arg_3097c5), 0.78539819f, 3.1415927f);

					maximum_yaw_acceleration = (magnitude - 0.78539819f) * 14.0f + maximum_yaw_acceleration;
				}
			}

			real target = (real)sqrt((real)fabs(steering) * maximum_yaw_acceleration * 2.0f) * vehicle_sign(steering);

			if (vehicle_sign(steering) == vehicle_sign(target) &&
				vehicle_magnitude(steering) < vehicle_magnitude(target) * dt * 2.0f)
			{
				target = steering / dt * 0.5f;
			}

			real yaw_acceleration = PIN((target - arg_3097c5) / dt, 0.0f - maximum_yaw_acceleration,
				maximum_yaw_acceleration);
			real yaw_torque = state->unknown5c * yaw_acceleration * vehicle->unknown370;

			torque.i += vehicle->up.i * yaw_torque;
			torque.j += vehicle->up.j * yaw_torque;
			torque.k += vehicle->up.k * yaw_torque;
		}
		if (1.0f > vehicle->unknown370)
		{
			vector3f left;
			point2f target = *g_468774;
			point2f forward2d;
			point2f left2d;
			real pitch_target;
			real roll_target;

			left.i = vehicle->forward.k * vehicle->up.j - vehicle->forward.j * vehicle->up.k;
			left.j = vehicle->forward.i * vehicle->up.k - vehicle->up.i * vehicle->forward.k;
			left.k = vehicle->forward.j * vehicle->up.i - vehicle->forward.i * vehicle->up.j;
			forward2d.x = vehicle->forward.i;
			forward2d.y = vehicle->forward.j;
			left2d.x = left.i;
			left2d.y = left.j;
			normalize2d(&forward2d);
			normalize2d(&left2d);
			if (vehicle->up.k > 0.0f)
			{
				point2f error;

				error.x = target.x - (vehicle->up.j * forward2d.y + vehicle->up.i * forward2d.x) -
					(vehicle->angular_velocity.j * left2d.y + left2d.x * vehicle->angular_velocity.i) * 0.5f;
				error.y = target.y - (vehicle->up.j * left2d.y + vehicle->up.i * left2d.x) -
					(0.0f - (vehicle->angular_velocity.j * forward2d.y + forward2d.x * vehicle->angular_velocity.i)) *
					0.5f;

				real pitch_error = (real)fabs(error.x) * vehicle_sign(error.x * input.x);
				real roll_error = (real)fabs(error.y) * vehicle_sign(error.y * input.y);
				real damping = (1.0f - vehicle->up.k) * 3.4906585f;

				pitch_target = PIN(pitch_error + 1.0f, 0.3f, 2.5f) * input.x * 1.3962634f + target.x;
				roll_target = PIN(roll_error + 1.0f, 0.3f, 2.5f) * input.y * 1.3962634f + target.y;
				pitch_target = error.x * damping + pitch_target;
				roll_target = error.y * damping + roll_target;
			}
			else
			{
				pitch_target = input.x * 1.3962634f + target.x;
				roll_target = input.y * 1.3962634f + target.y;
			}

			vector3f zero = *g_4687a4;
			real pitch_torque = state->unknown4c * pitch_target;
			real roll_torque = 0.0f - state->unknown3c * roll_target;
			real airborne = 1.0f - vehicle->unknown370;

			torque.i += (left.i * pitch_torque + zero.i + vehicle->forward.i * roll_torque) * airborne;
			torque.j += (left.j * pitch_torque + zero.j + vehicle->forward.j * roll_torque) * airborne;
			torque.k += (left.k * pitch_torque + zero.k + vehicle->forward.k * roll_torque) * airborne;
		}
		if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit3))
		{
			real speed = (vehicle->forward.j * linear_velocity.j + vehicle->forward.k * linear_velocity.k +
				linear_velocity.i * vehicle->forward.i) / *(real *)(definition + 0x1f4);
			vector3f left;
			vector3f const *up = g_4687b0;

			speed = PIN(speed, 0.0f, 1.0f);
			left.i = vehicle->forward.k * vehicle->up.j - vehicle->forward.j * vehicle->up.k;
			left.j = vehicle->forward.i * vehicle->up.k - vehicle->forward.k * vehicle->up.i;
			left.k = vehicle->up.i * vehicle->forward.j - vehicle->forward.i * vehicle->up.j;
			if (speed > 0.0f)
			{
				real pitch = state->unknown4c * speed * vehicle->unknown370 * -5.2359877f;
				real lift = state->unknown6c * speed * vehicle->unknown370 * 3.6000001f;

				torque.i += pitch * left.i;
				torque.j += left.j * pitch;
				torque.k += left.k * pitch;
				force.i += lift * up->i;
				force.j += up->j * lift;
				force.k += up->k * lift;
			}
			if (vehicle->unknown34c > 0)
			{
				vector3f direction;

				direction.i = left.j * up->k - left.k * up->j;
				direction.j = left.k * up->i - left.i * up->k;
				direction.k = up->j * left.i - left.j * up->i;
				if (function_30bf0(&direction) > 0.0f)
				{
					real fade = PIN(1.0f - vehicle->unknown34c * dt, 0.0f, 1.0f);
					real push = (1.0f - vehicle->unknown370) * state->unknown6c * fade;
					real forward_push = push * 1.8000001f;
					real up_push = push * 0.90000004f;

					force.i = up_push * up->i + (direction.i * forward_push + force.i);
					force.j = up->j * up_push + (direction.j * forward_push + force.j);
					force.k = up_push * up->k + (direction.k * forward_push + force.k);
				}
			}
		}
		force.i *= mass;
		force.j *= mass;
		force.k *= mass;
		torque.i *= mass;
		torque.j *= mass;
		torque.k *= mass;
	}

	long permutation_count;
	long permutations;

	function_ba690(vehicle_index, &permutation_count, NULL, NULL, &permutations);

	for (i = 0; i < *(long *)(definition + 0x2e8); i++)
	{
		byte *point_definition = *(byte **)(definition + 0x2ec) + i * 0x4c;
		short permutation;

		state->points[i].unknown9c = mass;
		if ((point_definition[4] & 1) && (permutation = *(short *)(point_definition + 0x32)) >= 0 &&
			permutation < permutation_count)
		{
			state->points[i].unknowna0 =
				*(real *)(point_definition + 0x38 + (char)((byte const *)permutations)[permutation * 8 + 1] * 4);
		}
		else
		{
			state->points[i].unknowna0 = 0.0f;
		}
	}
	state->unknown8c = steering;
	function_2056e0(vehicle_index, state, 0.0f, &force, &torque);

	real upright = 0.4f > vehicle->up.k ? 0.4f : vehicle->up.k;
	long count = *(long *)(definition + 0x2e8);
	long touching = 0;
	real grounded = 0.0f;

	for (i = 0; i < count; i++)
	{
		if (state->points[i].unknown80)
		{
			touching++;
		}
	}
	if (count > 0)
	{
		grounded = (real)touching / (real)count;
	}
	grounded = PIN(grounded * upright, 0.0f, 1.0f);
	if (grounded - vehicle->unknown370 > 0.1f)
	{
		vehicle->unknown370 += 0.1f;
	}
	else if (-0.1f > grounded - vehicle->unknown370)
	{
		vehicle->unknown370 -= 0.1f;
	}
	else
	{
		vehicle->unknown370 = grounded;
	}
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

/* the cross product of two vectors */
PRIVATE inline void vehicle_cross(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

/* the orientation the vehicle's physics aims for: its facing held level,
   turned through its flip while it flips (returns whether it flips), else
   the state's own */
// MiniMax I (11-20): no new form, no lower score (118): this round only re-measured the body; the trig values sit in the opposite stack homes (this build keeps the sine at [esp+0x18] where retail has the cosine), the projection's first product loads the other input, the up rows are written k, j, i where retail writes i, j, k, and the forward row's first product takes the sine term before the cosine term; ours is 797 bytes against retail's 806.
// MiniMax I (11-20): no new form, no lower score (118): the trig values sit in the opposite stack homes (this build keeps the sine at [esp+0x18] where retail has the cosine), the projection's first product loads the other input, the up rows are written k, j, i where retail writes i, j, k, and the forward row's first product takes the sine term before the cosine term.
// MiniMax I (11-17): no new form, no lower score (118): the trig homes still swap (ours the sine at [esp+0x18]
// and the cosine at [esp+0x1c], retail the reverse), the four cross products still load the other operand and
// the shared dot's sum order is still i, j, k against retail's j, k, i, so the row and the home order stay as
// found; ours is 797 bytes against retail's 806.
// MiniMax C (11-17): no new form, no lower score (118): the trig homes still swap (ours the sine at
// [esp+0x18] and the cosine at [esp+0x1c], retail the reverse) and the swap survives every order tried
// here - the declarations (sine before cosine), the default arm computing the cosine first, the forward
// row and the up row written with the sine first, and the two names themselves - so the homes are not
// steered from this source; the flag as a bool gives retail's `mov al, dl` at both exits but costs the
// up rotation's register choice (130) and the flag as an int is 222, and the dot's arguments swapped,
// the three up rows written as three assignments (118/119) and the row orders all stay at 118. What is
// left: the shared dot3f's sum order (ours i, j, k; retail j, k, i - the helper is in a header this lane
// may not edit), the three float constants' addresses (retail's .rdata against the reduced image's),
// retail's cosine living in an SSE register before the join where ours ties sine and cosine, and
// retail's up.i*cosine term computed in each arm before the join where ours computes it in the shared
// block.

// MiniMax C (11-19): no new form, no lower score (117): the projection's i-product loads the other input, three cross products take the facing side into the register, and the flip block's forward rotation adds the cosine term first and keeps the sine and cosine in the opposite stack homes.
// MiniMax D (11-19): no new form, no lower score (118): the projection's i-product still loads the other input at +0x99 (the shared dot3f's argument order does not change it), and the in-place projection, which makes that product retail's, loses the forward's j and k preloads and measures 143; after it the three cross products take the facing side into the register and the sine and cosine keep the opposite stack homes.
// score 118 (was 118): the projection i-product loads the other input at +0x99, followed by cross-product register order and the sine/cosine stack homes.
// M3 lane 12 r195 (fast): the dot's i-term loads rank forward.i 0x16008 above up.i 0x12008 (j and k go through
// up's address expression and already sort retail's way). The up pointer declared before both copies with the copy
// and dot through it 170 (780 B); declared first only 117 (same code); the copies swapped 135; the dot named ahead of
// the scale 117 (same code); the up pointer first and the dot through it 127.
// projection/cross input ranks and angle/trig homes remain;
// MiniMax C (11-10): the score is 136 (was 136); the dot product multiplies the forward by the up where retail multiplies the up by the forward, the fallback copy moves one word and two floats where retail moves three words, and the trig block spills the sine and cosine where retail keeps the angle on the x87 stack.
// MiniMax E (11-08): no new form, no lower score (136); the dot's i term still multiplies the forward by the up where retail multiplies the up by the forward, the fallback copy still moves one word and two floats where retail moves three words, and the trig block still spills the sine and cosine through the stack where retail keeps the angle on the x87 stack.
// MiniMax E (11-07): no new form, no lower score (136); the projection and cross operand ranks and the
// x87 angle and trig homes are unchanged from the earlier rounds' forms.
// MiniMax R (11-06): no new form, no lower score (136); the entry and the frame agree, and the body differences of the note below are unchanged.
// Earlier (136, was 136): Fallback up setter with staged cross, native up receiver and rotation setters kept;
// projection/cross operand ranks and trig homes remain.
// Shared cross 204; external cross 326; native forward/up/both 263/269/298;
// shared cross with forward/both 263/298. Wide angle 177 rejected without exact equality;
// coordinated external force-inline 326, with wide angle 359; all original contracts restored.
// J198: staged cross/projection/both/dot/products/combinations 188/205/190/211/206/207/207/207.
// Up/forward/both receivers and case/trig combinations 177/204/178/188/188/178/178/178.
// On native receiver, complete projection/dot/both/sine-first 171/171/169/169; staged cross, native up receiver and all symmetric products kept plain.
// Double angle/cases/trig/both 147/147/147/147; shared dot/scale/both/trig 154/148/149/149.
// All precision/grouping forms exact-only and restored. Projection-load order, cross operands and trig homes remain.
// Round 431: full forward value 264; staged rotated forward/up/both rows 169/169/169;
// forward value with rotated forward/up/both 264/264/262; complete staging with tested flipping result 262;
// native CRT forward/up/matrix copy subsets 169 each (seven). Original graph restored; projection preloads and trig residence remain.
// Round 43 (lane 16): retail keeps the angle on the x87 stack (one fld of the fraction above the switch,
// fmul/fsub per case) and has `cosine` in XMM4 and cos*up.i in XMM5 in both predecessors of the shared up
// rotation. `double angle` 147 at 787 bytes (x87 flow then retail's; exact-only, restored); the up rotation
// and left cross written in both paths (default returning) 238; the projection as one reversed sum and
// three `-=` statements 177; the same through facing->up with no pointer 188; dot3f(up, forward) /
// dot3f(forward, up) 171/171; dot grouped (j + k) + i / (k + j) + i 170/170 (j term retail's); grouped with
// the k and i operands swapped 170 (identical code: product operands are canonicalised).
// Lane 13 round 25: the forward pointer declared after up (forward through it everywhere) 165; forward copied
// before the up pointer 169; the forward pointer declared first 169; that with dot3f(up, forward) 178; the
// projections subtracted in place without the named products 169. Retail's 30 shorter bytes are the angle kept
// on x87 (fraction loaded above the switch); only `double angle` gives that (exact-only, not repeated).
// Lane 13 round 28: the up copy written to facing->up 168 (forward loads then hoist above it, as retail's); every
// use through facing->up 207; with dot3f and the projection through vector3f_scale 164; with the dot read through
// facing->up 154; the up pointer declared after the dot (copy and dot through facing->up, everything after
// through the pointer) 154; all uses through facing->up 171, all through the pointer 169; the dot declared at its
// assignment 154; in the cases 1/2 path cos, sin then the cross 154, the cross first 154; dot3f passed straight to
// vector3f_scale (no dot local) with the pointer declared after it 154 (kept). Left: the dot's i term
// and two left-cross products load forward where retail loads up.
// Round 182: dot3f(&facing->forward, &facing->up) 154 (identical); the left cross through facing->up 151 (833
// bytes; its first product then retail's, three others flip); that with the dot's arguments swapped 151; the
// projection removed in place through a `dot` local 174 (compile-only it gives the dot's i term); the up pointer
// declared first with the dot through it 164. A compile-only harness (reproduces our products exactly) screened 144
// dot/projection/cross/normalize/fallback spellings and 30 by-name copy orders: none gives retail's cross operand
// orders (it needs the j components ranked before i and i before k for both vectors); best 3 of 9 products off.
// Round 45 (lane 1): `double angle` 130 at 786 bytes (exact-only, not kept); with the up rotation and left cross
// written in both paths (default returning, no goto) 121 at 797 bytes (retail's default path also preloads cosine
// and cos * up.i, as a tail merge of two written-out rotations would); the same with `real angle` 339 at 983
// bytes; on the 121 form the x87 forward rows' products swapped 121 and sine declared first 121 (identical code:
// sine keeps the state slot where retail's takes the result slot).
// Round 44 (lane 11): sine declared before cosine 154; the axis declared first 154; plain cross3f for the flip axis
// 154 (all identical code); `double angle` 130 at 786 bytes with either sine/cosine order (exact-only, not kept).
// Round 226: complete rotated forward/up through vector3f_assign 145 (827 bytes), plain confirmed;
// input setters 230, both setter groups 215, enclosing axis 154, axis with inputs/rotations/both
// 230/145/215, all vector setters 220. Original grouping, precision and all row expressions retained.
// Round 250: existing setters independently at initial up/fallback up/negative axis and combinations
// 186/136/207/144/186/138/204; all with forward setter 220. Fallback up setter alone kept plain,
// 136 at 828/806; original values/precision retained. Projection/cross ranks and trig homes remain.
// Projection-only workspace scope on the fallback-setter graph 136 (tie, restored).
// Round 253: Vector-difference/cosine-up/sine-axis parts subsets 1/2/4/3/5/6/7:
// 134/144/157/144/155/134/168; all with byte flipping truth 176. The two-point forms
// rejected; original complete body restored. Projection input ranks, trig homes and angle
// residence remain.
// P255: Common matrix-source copy/late pure flip test/complete scale-add up rotation
// subsets 1-7 224/220/222/167/228/211/219; all with separate scaled-axis/add 219.
// Original real-angle and complete body restored; projection/cross ranks and trig homes remain.
// Round 361: Complete CRT input/fallback/result copy boundaries, subsets 1-7:
// 193/145/158/136/193/145/158; all with enclosing axis workspace 158. Original
// native copies, fallback setter and complete body restored; projection/cross
// input ranks and angle/trigonometric homes remain.
// Round 470: Plain real-array component loops for projection removal/negative axis/
// up rotation, subsets 1/2/4/3/5/6/7, then all with forward rotation: 168/170/174/145/177/180/176/176.
// Original body restored; projection i-product, cross ranks and angle/trig homes remain.
// Round 236: Full projection-only/both/implicit producers 223/262/262; forward scale/add 235;
// exact-valued promoted angular coefficient case/default/both 165/160/166, exact-only;
// complete forward product parts 131; with shared subtraction/native fallback copy/both
// 133/149/152. Five-point producer form rejected. Original complete body restored;
// projection i-product, cross ranks and angle/trig homes remain.
// Round 325: Common real-angle/trig phase, switch/conditional dispatch, cosine/sine first
// and case/default axis branch order: 184/160/184/159/184/160/184/159. Original complete body restored;
// projection/cross ranks and x87 angle/trig homes remain.
// P268: Rotated output forward/up/both field receivers after/before the matrix copy:
// 141/193/184/141/193/184; both with complete forward/forward-and-up product parts
// 194/195. Original body restored; projection/cross ranks and angle/trig homes remain.
// Round 370: Complete forward parts with cosine-up/sine-axis/outer-trig declaration
// subsets 1/2/4/3/5/6/7, then all with native fallback copy: 145/156/131/155/145/156/155/159.
// Five-point best rejected; original body restored. Projection/cross ranks and angle/trig homes remain.
// F344: Native final-left fields as projection/flip-axis workspaces, direct
// projection/axis/both 220/207/288; field receivers 215/219/291; mixed receivers
// 288/287. NOT kept: output-storage graph adds nonretail stores and length.
// Original complete body, actual helper contracts and real precision restored.
// DH308: X87 angle with complete forward/cosine-up/sine-axis part subsets 1/2/4/3/5/6/7,
// then all with native fallback copy: 172/176/175/178/176/176/171/140. All regress at 776..786 bytes versus 806.
// Exact-only precision forms restored; original real angle, setters, helpers and body retained.
// P287: Final branch-owned return truth, five producer graphs 222/222/222/214/214;
// first three with a native normalization-result receiver 231/231/231. All restored;
// projection input ranks and angle/trig homes remain.
// Round 546: Existing sequential cross producers at facing/axis/final-left sites,
// subsets 1/2/4/3/5/6/7: 138/136/165/166/167/165/167; all with X87 angle 171.
// NOT kept: no gain; precision form requires a match. Original complete body restored.
// M336: Staged-cross first/second scalar input captures and complete product parts,
// seven subsets then immutable complete inputs: 178/177/165/225/200/193/234/234.
// All regress and grow; shared helper restored. Projection ranks and trig homes remain.
// M338: Entry flip truth in bool/byte/short/long, positive/complementary channels:
// 136/159/240/237/169/169/244/241. Original body restored; projection/cross ranks and angle/trig homes
// remain. NOT kept: no gain; unsupported truth widths/polarities restored.
// F353: Consistent float CRT trig APIs and actual trig-result name/declaration homes
// 173/173/159/159/173/173/159/159.
// NOT kept: no gain; original full body/helpers restored.
// AC507: X87 fraction carrier with real/double angle/cosine/sine domains, masks
// 0..7, 198/203/237/237/230/230/237/222. NOT kept: all regress, change the
// frame and lack a precision match; original real fraction/trig graph restored.
// F355: Wide fraction with real/wide angle, original/entry trig declarations and original/late flip predicate:
// 199/202/199/202/227/235/227/235. NOT kept: no gain; original body restored.
// F358: Existing dot/scale/staged-cross forced expansion declarations, seven subsets, then existing setter expansion:
// 136/136/136/136/136/136/136/136. NOT kept: no exact projection/cross/trig repair; all original declarations and helper contracts restored.
// P301: Projection workspace consumes complete up/forward input, aggregate/library
// transfers and original/shared subtraction: 271/271/271/271/257/252/257/252.
// NOT kept: all regress, grow the native one-word frame to 0x10/0x14 and lengthen
// code. Original workspace, shared helpers, precision and complete body restored.
// P329: Projection/axis/up receiver identities, seven subsets then both vector declarations:
// 136/136/136/136/136/136/136/136. NOT kept: no byte match; original complete body restored.
// Projection/cross operand ranks and angle/trig homes remain.
// M374: Actual physics/orientation/index parameter-home identities, seven role graphs,
// then all with input basis identity: 136/136/136/136/136/136/136/136. NOT kept: no native
// projection/trig home repair; original complete body and all contracts restored.
// J257: Existing double-factor scale at projection/up/axis and native default-forward product boundaries, with x87 angle/fraction diagnostics:
// 205/218/229/232/251/241/255/208/200/204/208/159/228. NOT kept: all thirteen regress; prologue/storage gaps remain; existing helper already inlines and precision forms lack equality.
// Original executable source restored; allocation gaps remain.
// P344: Isolated normalizer return with original entry flip truth, mutable/immutable real/double at
// producer, then real/double declarations before fraction/basis: 159/159/217/217/159/217/159/217. NOT
// kept: no byte match; original whole body restored. Projection/cross ranks and angle/trig homes
// remain.
// M378: Complete default placements 1/D/2, 2/D/1, D/1/2, D/2/1; paired real cases
// in both label/default orders: 136/136/136/136/165/165/165/165. NOT kept: no native projection/
// trig repair or byte equality; original cases, precision and complete body restored.
// M382: Every angular sweep product named at its producer, case/default real-real/double-real/real-double/double-double,
// arm-local 133/172/169/162; enclosing 161/169/167/162. Real arm-local fixes the projection prefix but gains only three.
// NOT kept: below keep gate, no byte equality for materialization/precision; original complete body restored.
// M384: Initialized affine sweep, real/double before/after basis copy, switch/conditional
// dispatch: 136/136/174/174/138/138/171/171. NOT kept: no byte equality for
// precision/lifetime forms; original complete body restored; fallback/cross and x87 trig homes remain.
// M386: One sequential projection/flip-axis vector, native then entry angle/cosine/sine
// declaration subsets 0..7: 179/179/179/179/179/179/179/179. NOT kept: no byte equality for
// reused-workspace/scalar lifetimes; original separate vectors and complete body restored.
// M388: Existing return-valued coordinate setters at forward/up/fallback, masks
// 1/2/4/3/5/6/7, then initial up: 136/136/136/136/136/136/136/207. NOT kept:
// no projection/cross/trig equality; original complete body and all helpers restored.
// P344: Isolated normalizer return with original entry flip truth, mutable/immutable real/double at
// producer, then real/double declarations before fraction/basis: 159/159/217/217/159/217/159/217. NOT
// kept: no byte match; original whole body restored. Projection/cross ranks and angle/trig homes
// remain.
// Round 68 (lane 13), re-measured at 136: `double angle` 174 at 778 bytes (it also moves caller 0xf4800's frame
// to 0xfc: an 8-byte alignment need); double angle with the up rotation and left cross written in both paths
// (default returns) 232 at 881 bytes; the same with real angle 290 at 934 bytes. New: the fallback as
// `*up = *g_4687a8` (retail's integer aggregate copy) 145; the up pointer declared before the projection with
// dot3f(up, forward) and that aggregate fallback 155.
// Round 95 (lane 9), at 136: `*up = *g_4687a8;` 145 (aligned 62 against 59; that block then retail's); with
// `double angle` 134 at 784 bytes (aligned 58; `double angle` alone is aligned 49 at 778, the x87 angle and the
// default case's x87 forward rotation then retail's; match-only); that with the default case's own up rotation and
// left cross 253; the aggregate copy with dot3f(&facing->forward, &facing->up) 145; the aggregate copy with the
// default case's own rotation (real angle) 320.
// P388: Actual forward/up output accumulation through existing scale/add producers,
// cosine-first/sine-first and consumed-axis graphs: 235/181/204/249/273/246/261/284.
// NOT kept: all regress and add nonnative materialization; original whole body,
// real precision and shared helpers restored. Projection/cross/trig homes remain.
// P398: Complete dot first/second and scale scalar-input ownership, seven subsets,
// then immutable complete inputs: 179/179/175/169/169/179/165/165.
// NOT kept: all regress and lengthen; unmatched input copies require equality.
// Original shared projection providers and entire body restored; projection/cross/trig homes remain.
// T80: Canonical fallback comparison, degenerate/normalized bool/byte/short/long:
// 159/159/159/159/159/159/159/159, all 831/806 bytes. Projection/cross input ranks and angle/trig
// homes remain.
// NOT kept: no byte equality or qualifying gain; original complete body restored.
// Round 101 (m3 lane 9, fast), at 136 (828 bytes, aligned 81, masked 54). Retail's flip block: the fraction is
// loaded on the x87 stack once ahead of the switch, each case scales it there (`fmul; fsub` / `fmul; fsubr` /
// `fmul`) and the angle never goes to memory (`fld st(0); fcos; fstp; ...; fsin; fstp`), so the angle is a double.
// Retail keeps cosine at +0x18 and sine at +0x1c (the two dead stack-parameter homes; ours the other way round),
// loads cosine into XMM4 in each arm, forms `cosine * up.i` in each arm with its own operand form (a copy of the
// cosine times memory after the default arm's forward rows; the loaded up.i times XMM4 in the other arm), and joins
// at the sine load; it stores each rotated up component before loading the next. Tried: `double angle`, re-measured,
// 174 at 778 (aligned 68, masked 41; caller 0xf4800 unchanged in fast, 1087); that with `*up = *g_4687a8` 134 at
// 784; with the rotated up as three member assignments 132 at 784; with the default arm's forward rows as member
// assignments too 130 at 786 (aligned 68, masked 42; six points, under the bar, not kept). On that 130 form: sine
// declared before cosine 130 (same code); either one renamed (diagnostic) 130 (same code: names move no slot); the
// default arm's cosine computed before its sine 136; the up rows and the left cross written in both paths with the
// default arm returning 121 at 797 (aligned 106: VC merges the whole second copy back into the first; plain 121 with
// caller 0xf4800 unchanged at 1087; not kept: it needs vector3f_assign written out as member assignments, which is
// 232 at 881 with the helper, round 68), sine first 121; both rotations inside the switch (cases 1 and 2 sharing a ternary angle, default first/last) 230/230 at 893,
// with an if/else angle 146/146 at 788; the up rows as an inline helper called in both arms, (axis, sine, cosine)
// 276 at 939, (axis, cosine, sine) 276, with the roll arm's sine and cosine evaluated in the call 272 at 935.
// Left on the 130 form: the two slots, the default arm's first forward row (ours `sine * up.i` first), the
// per-arm cosine product, and the first cross's and the dot's operand forms.
// Round 165 (m3 lane 6, fast with 0xf4250/0xf4800): the up rows as three in-place member statements i, j, k (each stored
// before the next is loaded, as retail) 172 at 841 bytes (aligned 81 -> 45: retail's sine and cosine homes, the final cross
// reloading the rotated up with retail's operand order, retail's epilogue); that with `double angle` 163 at 792 (aligned 33,
// masked 29; left: the dot's i term, the fallback setter's float copy, the first cross's operand order, both predecessors'
// early cosine load and `cosine * up.i` before the join, and the flip path's pops); row i written like rows j and k 163
// (same code). On the 163 form: the fallback as `*up = *g_4687a8` or `facing->up = *g_4687a8` 132 at 784 (the listed 132
// form; aligned 74: the aggregate copy flips the flip block's operand order and the two homes back); that with real angle
// 151 at 833; that with the up pointer declared first and dot3f(up, &facing->forward) 142 at 784; the up rows and left cross
// written in both paths with the default arm returning 148 at 806 (aligned 90: VC keeps the default arm's copy and the
// case path jumps back into it, where retail keeps the case path's tail and the default arm jumps forward to it after its
// own `cosine * up.i`). Lead: the 163 form; retail's early `cosine * up.i` in both arms looks like two cross-jumped copies
// scheduled before the merge.
// Round 105 (m3 lane 16, fast), on the listed 163 form (in-place up rows + `double angle`, re-measured 163 at 792,
// aligned 23): the first cross through `&facing->up` 165 at 792 (aligned 19, masked 14: then only the dot's i term,
// the fallback setter's float copy, one product of the first cross and both arms' early `cosine * up.i` differ); that
// with `*up = *g_4687a8` or `facing->up = *g_4687a8` 130 at 786 (aligned 49); vehicle_cross at the roll axis and the
// final cross 162, at the first cross 165; `cosine * up.i` named in each arm before the join 122 at 808 (aligned 50:
// the default arm then computes it on x87). On the 148 form (both paths, re-measured 148 at 806): the `default:` label
// first 148 (same code); the roll through bipeds.cpp's rotate body (v, axis, sine, cosine) 274 at 913 and the default
// arm in 0xf4800's pitch spelling (member forward rows, vector3f_scale + vector3f_add_scaled) 246 at 891 (neither
// tail-merges); per-arm sine/cosine/axis locals 286 at 924. Real angle: three complete switch arms, each with its own
// angle, trig, cross and up rows, 185 at 843 (the fraction load and the x87 angle are then retail's, but the cases
// interleave the cross with the angle, so retail's case angle does cross a join). Lead: the facing->up cross on the
// 163 form; retail's early `cosine * up.i` needs the up rows scheduled inside both arms.
// Round 112 (m3 lane 9, fast, base 136): the default arm's sin/cos on the unnamed product `(real)sin(fraction *
// 6.2831855f)` / cos (no angle store there) 133 at 827 bytes (one product order changes in the final cross; three
// points, under the bar); that with `*up = *g_4687a8` 152 at 833; the default arm's axis negation before its sin/cos
// (retail interleaves them) 174 at 836 (the zero register moves to xmm3). No further untried natural form: retail
// keeps the angle on the x87 stack in all three arms (one fld of the fraction above the switch), which only the listed
// `double angle` gives; the rest is product ranks and the sine/cosine homes. Also: the default angle as
// `6.2831855f * fraction` 136 (same code); the not-flipping path as an early `return false` 170 at 827;
// `!function_30bf0(up)` 136 (same code).
// MiniMax B (11-14): no new form, no lower score (118): the dot's first term and both crosses still take
// the b operand into the register where retail takes the a operand, and the sine and the cosine still
// take the opposite stack slots (ours sine at [esp+0x18] and cosine at [esp+0x1c], retail the reverse);
// the flipping flag stays a byte because a bool flipping scores 130.
// MiniMax I (11-14): no new form, no lower score (118): retail's default arm keeps the angle on the
// x87 stack, takes its cosine from [esp+0x18] and its sine from [esp+0x1c] and rotates the forward
// with SSE, while ours takes the sine from [esp+0x18], the cosine from [esp+0x1c] and rotates it on
// the x87 stack; the dot's first term and the first cross's operand order also stay as the shared
// helpers order them.
// MiniMax A (11-13): no new form tried this round, no lower score (118): the dot product's first term is still
// commuted (this build multiplies forward.i by up.i where retail multiplies up.i by forward.i) and the first
// cross product's operand order still differs; both follow from the shared helper's argument order, which
// cannot be swapped for the score.
// P498: Whole projection inner-product traversal/input/operator forms regress; coordinated returned-byte and sole-caller-byte form scores 130 at 791/806 and also restores. Projection input/cross ranks, trig homes and byte transport remain.
// Scores 224/212/210/216/257/271/257/271/130. NOT kept: no eligible exact native-frame/extent repair; original complete body restored.
// MiniMax S (11-14): no new form, no lower score (118): retail's default arm keeps the angle on the x87 stack while ours takes the sine and cosine from the stack, and the dot product's first term and the first cross's operand order still follow the shared helpers.
// MiniMax B (11-13): no new form, no lower score (118): the dot product's first term is still commuted (ours multiplies
// forward.i by up.i where retail multiplies up.i by forward.i) and the first cross's operand order still differs; both follow
// from the helper's argument order, which cannot be swapped for score.
// MiniMax G (11-12): no new form, no lower score (118): nothing new this round; the projection/cross input ranks and the
// angle/trig homes remain.
// MiniMax G (11-12): no new form, no lower score (118): the projection/cross input ranks and the angle/trig homes
// remain; retail keeps the angle on the x87 stack in all three arms, which only the listed `double angle` spelling
// gives.
// MiniMax G (11-20): no new form, no lower score (118): the dot's i-term is still commuted (this build multiplies the up's i by the forward's i where retail multiplies the forward's i by the up's i), the trigonometry still spills the sine to +0x18 and the cosine to +0x1c where retail has them the other way round, and the default arm's axis still takes xmm3 and xmm4 where retail has xmm0 and xmm1; the product order, the declaration order and the two cross products' forms give the same or a worse score.
// MiniMax D (11-11): 117 (was 136): the flip truth is a byte-wide flag (retail keeps it in a byte at
// [esp+0x1c] and hands it back in AL), the fallback up copy is one aggregate move, the angle stays on the
// x87 stack as a double and the default case's axis is computed before the trigonometry; what still differs
// is the dot's i-term operand rank, the two cross products' operand ranks, the trigonometry's spill slots
// (the sine at [esp+0x18] and the cosine at [esp+0x1c], retail the other way) and the shared up rotation's
// register order. The permuter's variant on the older body reaches 110 differing instructions, but its whole
// gain is one call that computes the up from the left and the forward where retail computes the left from the
// up and the forward, so it changes the result and is dropped (without that call the variant is 117); a fresh
// run on this body found nothing lower in 46 tries. Retail returns the flag byte as it stands (`mov al, dl`)
// while the bool return normalises it (`test`/`setne` on both exits); both spellings of retail's form (a bool
// local, an unsigned char return) score 131 and change the declaration, so the byte-wide flag stays.
// M3 lane 7 r163 (fast with 0xf4800, which stays 978): 1-7 unused locals at entry (diagnostic) 118/114/114/116/114/114/118
// (at 2 and 3 the dot's i term and the first cross's first two products are retail's, the flip block unchanged); the up
// rows as in-place member statements 119; the up rotation and left cross in both paths with the default arm returning 373
// (979 bytes), with member rows 382 (988); the up rotation in both paths with a goto to the shared left cross 266 (898),
// member rows 266, member forward rows too 266; the up rows through a pointer to result->up in both paths, goto/return
// 239 (874)/371 (977): the default arm then loads up.i only after the three forward stores, as retail, but the two copies
// take different registers and do not cross-jump; three complete switch arms (cases 1 and 2 each with cosine, cross,
// sine and up rows, default last, `double angle`): pointer and member rows 187 (843; cases 1 and 2 cross-jump as in
// retail), member rows 182 (856), pointer and helper rows 218 (867), helper rows 259 (920); with the left cross in each
// arm 362/548. Left: retail's cosine gets one SSE load in each arm before the join (ours ties sine and cosine), and the
// homes and the x87 row order go with it.
// P530: Current double-angle/native-fallback case orders 1/D/2, 2/1/D,
// 2/D/1, D/1/2, D/2/1 and entry cosine/sine/both result declarations:
// 118/118/118/118/118/118/118/118. NOT kept: no byte-equal projection,
// trig-slot or return repair; original complete body restored.
// b9B (11-17) walk against retail, fast build on r839: checked statement by statement (fraction test, local_velocity
// copy at +0x150, up = g_4687b0, projection, the 0xf4250 and 0x30bf0 calls and their register arguments, the `== 0.0f`
// test and its NaN skip at 0xf4587-0xf458b, fallback copy, left cross, flip copy, byte switch at +0x350, case angles
// and constants 0x45e220/0x45e224, default arm axis/sin/cos/forward rows, up rows, final cross, non-flip copy from
// state+0xc, return): no logic, offset, jcc-sense or evaluation-order difference; fast 118 with caller 0xf4800 (117
// alone, 797 bytes); only operand ranks, register numbers and slots differ. Retail returns the flag byte as it stands
// (0xf47ac, 0xf47bf `mov al, dl`) where ours normalises it (`test; setne`); `bool flipping` gives retail's
// `mov al, dl` but moves the register allocation (131 alone, 132 with member rows), so the byte stays. The up rows as
// three in-place member statements store i, j, k as retail does (0xf4721-0xf474d) and reload as its final cross does,
// but score 118 at 800 bytes: not kept. Retail's shared tail starts at the sine load 0xf4713 after a per-arm
// `cosine * up.i` (0xf468d default arm, 0xf470b case arms); cases 1 and 2 join at 0xf46ae: cross-jumped copies.
// Mutable up snapshot publishes up before the projection 206.
// Const up snapshot publishes up before the projection 206.
// Mutable up snapshot publishes up after the projection 216.
// Const up snapshot publishes up after the projection 216.
// Both source basis snapshots feed the dot 241.
// Both source basis snapshots feed the dot and forward scale 241.
// Up snapshot published with the vector setter 205.
// Normalize the projected source up vector before publishing it 236.
// NOT kept: separate basis snapshots enlarged the native one-word frame and moved the first difference to entry. Original basis reads and body restored.
// Returned projection, mutable/read-only and outer/scoped, with member stores
// or the complete setter 116 each, first +0x108. On that form the vehicle cross
// 129 and sequential rotated-up stores 121. NOT kept: two-point gain only on
// the projection forms. First cross and trig homes remain.
// Facing forward/up and rotated up field references, seven subsets 184/170/182/166/200/139/133,
// then all with rotated forward 196. NOT kept: the first preload, cross and trig homes remain.
// Branch-local pitch angle 118; stage pitch or roll trig values before shared result 124/118;
// pitch angle with pitch or roll staging 124/118; both trig pairs staged 124;
// all three 119, also with const branch values 119. NOT kept: the staged roll forms
// repair the projection prefix but gain no points and leave the sine/cosine homes.
// Lateral subtotal, compound subtotal, separate lateral/axial contributions and all three terms named.
// Existing scale call 193/220/213/202; aggregate projection 193/220/213/202. NOT kept: the first pair fixes
// the i product but loses the forward j/k preloads. Cross and trig homes remain.
// Default-axis dot after publication 211, before publication 148, complete projection before publication
// 152, default-axis reference 211, returned projection 211, early dot with returned projection 150, staged
// subtraction 206, shared scaled add with negative projection 167. NOT kept: The default-axis receiver
// loses retail's entry frame or publication schedule and none lowers the score.
// M3 lane 11 r124 (fast, 0xf44a0 alone: this body scores 117 there, 118 with caller 0xf4800; aligned = sequence-aligned differing
// instructions, 110 for this body). Retail's flip block was merged before scheduling: both arms carry the up rows, the rows are one
// copy from the sine load on (0xf4713), and only `cosine * up.i` stays in each arm because its operand order differs there (the
// default arm copies the cosine and multiplies from memory, 0xf4658/0xf468d; the roll arm loads up.i and multiplies by the cosine,
// 0xf46da/0xf470b), which is also why each arm loads the cosine into XMM4 right after its fstp; cases 1 and 2 hold only their angle.
// Lead, not kept (positional rise): round 165's body (bool flag, setter fallback through the up pointer, sine and cosine ahead of the
// axis) with the up rows as three member statements and `double angle` 163 at 792 B is aligned 27: retail's two trig homes, zero
// register, `mov al, dl`, rows stored one by one, every flip-block operand order and the x87 forward rows; left there are the
// aggregate fallback copy, the dot's i term, three first-cross products and the per-arm cosine product. That state is one switch for
// the whole flip block (homes, operand orders and row scheduling flip together): the fallback as three member stores through the up
// pointer keeps it (171 at 784 B, aligned 27); the aggregate fallback `*up = *g_4687a8` 132 (784 B, aligned 69), `facing->up = `
// 132, memcpy 132, a pointer local for the source 140, the setter through `&facing->up` 166 all flip it, at every count of unused
// locals 0-7 (132/130/124/124/126/126/128/132; 2-5 give the dot's i term, 4-6 four of the six first-cross loads). With the aggregate
// fallback the state returns with the initial up copy also through the pointer (`*up = *g_4687b0`, pointer declared first) 149 at
// 786 B (aligned 32, but the forward j/k preloads ahead of that copy go), with the dot through it too 149 (aligned 30), and with the
// up rows through a pointer local declared at the rows 132 at 787 B (aligned 40; only with no unused local: 1-7 give
// 128/124/124/126/128/130/132 in the other state). No effect on the state: the projection written out 130, the dot written out 143,
// the subtraction through the setter 130, cross3f for the first/roll/final cross 141/130/129, the dot through the up pointer 142,
// member forward rows 130, a byte flag 126, the axis through the setter 130, the forward and up copies swapped 150.
// The per-arm product: on the 163 form the rows in both arms with a goto to the shared cross 163 (792 B: merged back whole, the
// same at every unused-local count), with the roll arm's statements in five orders or cross3f 163 each, with per-arm sine, cosine
// and axis locals 163 (same code), with only sine and cosine per arm 241 (886 B, no merge), default arm returning 148 (806 B, its
// copy kept; 257 at 900 B with one or two unused locals), per-arm locals and returning 273/291; rows through a pointer in one arm
// and members in the other 128 (788 B) / 187 (863 B), pointer in both 130; the product named in each arm ahead of shared rows 162
// (793 B, merged back, three operand spellings); row i written cosine product first: same code. Other structures: three complete
// switch arms with member rows 181 (856 B; bool 177 at 850 B: the default arm jumps forward into case 1's tail as retail, but cases
// 1 and 2 merge late), default arm first 330; cases 1 and 2 as one arm with an inner angle select 133 (793 B; bool 147 at 787 B;
// range compares, not retail's dec/je), with a ternary 228; a pointer-parameter rotation helper for the up rows 166, for both row
// sets 165, in both arms 162, with the roll arm's trig as its arguments 236. On the current body: member rows 119 (800 B, aligned
// 112), with a bool flag 131 (794 B), default arm returning 374 (982 B; its roll arm does show retail's per-arm product, with
// up.i loaded inside the cross and `mulss xmm5, xmm4` between fsin and fstp).
// Existing vehicle cross for facing/axis/both 129/118/131, for final left alone or with
// facing/axis/both 116/127/116/127, all with forward negation helper 137.
// NOT kept: the two 116 forms gain two. The projection still first differs at +0x99.
// The projection I operand rank still differs. Vehicle velocity in the dot 213, scale 209, first cross 210,
// dot and scale 208, dot and cross 157, scale and cross 167, all three 165, all three with source up 206.
// NOT kept because these forms grew the one-word frame. The final four changed the caller preview.
// Indexed projection removal, default axis and rotation rows in seven subsets
// 116/118/116/118/116/116/118. All with projection scope 118.
// NOT kept: the 116 forms recover the projection prefix through +0x107 but
// gain only two. The cross operand allocation and the sine/cosine homes remain.
// Corrected-up setter/value 120/207, shared up receiver with setter/value 130/219,
// up-field setter/value before the normalization receiver 140/208, indexed setter
// 116, named dot with setter 120. NOT kept: the indexed setter recovers the
// projection prefix through +0x107 but gains two. Cross and trig homes remain.
// Indexed projection removal with vehicle or shared direct cross at the facing, roll-axis and final-left outputs
// 129/129, 118/118 and 114/114. Direct shared cross at all three 125. First cross through the facing up field 118.
// NOT kept: the best four-point gain leaves the first cross at +0x108 and keeps the different sine and cosine homes.
// Common matrix copy by value, conditional pointer, branch-assigned pointer,
// or snapshot 224 each. Overlap-safe copy 224; early steady-state exit 234;
// indexed projection with value or pointer copy 224/224. The shared copy
// shortens the body and moves the first difference to +0x11. The projection
// product, cross operands and trig homes still differ.
// Shared default axis negation at the axis/sine/cosine phases 128/134/128;
// with indexed projection 126, or with the direct final cross 124. Indexed projection
// with reordered trig names or renamed vector workspaces 115/115; with both and
// shared negation 126. NOT kept: best gain three. Cross operands and trig homes still differ.
// Projection input order and trig homes still differ. Indexed subtraction
// with a rotated up, forward or both row pointers before or after the copy
// 118/121/121 in each placement. Mixed pointer/reference pairs 121 each.
// NOT kept: the first difference moves to +0x82 in the j/k dot products.
// Default-arm sine/cosine/both/both immutable before common up rotation
// 126/124/128/128; with the indexed projection setter 128/126/130/130.
// NOT kept: the two opening-projection pairs recover the prefix through +0x107
// but score higher and shorten the body. Cross and trig homes still differ.
// One flip-mode read with separate angle and rotation dispatch. Switch angle with signed,
// default, signed range or default range rotation 141/133/138/147. If/else angle with
// the same rotation tests 130/126/133/132. NOT kept: even the 806-byte forms raise the
// score, and the first projection operand and trig homes still differ.
// The dot operand, cross loads and trig homes still differ. Separate first,
// final or both left outputs score 183/161/212 through the staged cross and
// 183/161/214 through the direct cross. Both with indexed projection 214/216.
// NOT kept: the separate left outputs enlarge the frame and the body.
// Scoped turn trig with shared up rotation. Grouped switch, side turn first, full turn first,
// or explicit side angle, with direct/returned projection: 153/153, 160/160, 171/171, 133/133.
// NOT kept: all recover the prefix through +0x107 but raise the score and move away from 806 bytes.
// The last projection product still loads forward.i instead of up.i. Projection copied
// from forward before or after the up copy, then scaled in place with the dot from
// facing or the projection, and member or indexed removal: before 224/234, after
// 215/225, each in both removal forms. NOT kept: the snapshots enlarge the frame to
// 0x10 and the body to 822 or 832 bytes.
// Shared scaled difference with the real scale, a named or returned projection,
// and both dot argument orders: four at 134. The same choices with double
// scale: four at 232. NOT kept: the real scale reschedules the forward preloads.
// The double scale changes the prologue. The projection input and trig homes remain.
// M3 lane 5 r261 (H2M_FAST with caller 0xf4800, 959 throughout; control 118; aligned = sequence-aligned differing
// instructions; the listed 163 and 148 leads rebuilt 163 at 792 B, aligned 26, and 148 at 806 B). New reading: with the roll
// arm written as a call to a file-local rotation helper (vector, axis, sine, cosine: the cross of axis and vector, then
// the three rows, as matched 0x18c250's helper is) and the trig evaluated in the call's arguments, the roll arm is
// retail's for the first time: up.i loaded inside the cross and multiplied by the cosine register between fsin and
// fstp, and with one such call in each of cases 1 and 2 the two cases share everything after their angle. Retail's flip
// block then reads as two separately lowered row sets (helper rows in the roll arm, written rows in the default arm)
// whose identical ends were merged from the sine load on. Not reached: in every form below the two row sets either
// lower identically and merge whole, the cosine product included (the 163 code), or take different trig homes and do
// not merge at all (the helper's cosine lands at +0x1c in XMM3, the default arm's at +0x18 in XMM4).
// Forms (double angle, bool flag and the setter fallback unless said): three arms, cases through the rotation helper
// and the default arm through a pitch helper taking the angle (plain inline: it stays a call) 255 at 895 B, real angle
// 256; rows in both paths with the default arm jumping to the shared left cross 163 (792 B, merged whole); an
// angle-only switch setting a pitch flag with the rows in both arms of an if/else 155 (798 B); the default arm first
// with its rows and the cases jumping to a roll label inside the switch 163; the default arm's rows through
// vector3f_scale and vector3f_add_scaled (0xf4800's spelling) 225 (872 B, no merge; the roll arm then has retail's
// rows j and k), the roll arm's rows that way 225; both arms through one rows helper (vector, addend, sine, cosine) 162
// (793 B); the roll arm through the rotation helper with sine and cosine locals 230 (876 B), with the trig in the call
// 230, that with the default arm through the rows helper 228; the default arm's row i written cosine product first 163
// (merged whole); the cosine product in a local set in each arm (ahead of the forward rows in the default arm) 115 at
// 811 B (retail's 214 instructions, but the product goes through an x87 home; aligned 49, three points, not kept); the
// rotation helper's rows in three spellings (cosine term first, vector first, cross first) 230 each; the rows helper
// in the roll arm only 225, in the default arm only 225; three complete arms in the orders 1 2 default / default 2 1 /
// 2 1 default 216 (867 B) / 163 (merged whole) / 216; cases through the rotation helper call with the default arm's
// member rows 225 (872 B, aligned 47), the default arm's rows through the rows helper too 162 (793 B, merged whole with
// the trig homes swapped); nested helpers (the rotation as cross plus the rows helper, the pitch as negation, trig,
// forward rows and the rows helper, taking a double or real angle) 168 / 169 (829 B), with angle-only cases and one
// shared call after the switch 246 (892 B), with the pitch helper's negation ahead of its trig 258 (910 B).
// M3 lane 13 r175 (fast screen with 0xf4800; control 118; aligned = difflib rows with addresses masked, 114 for this
// body). Reading with the late-merge rules measured on 0x146660 (a copy that falls into the shared label survives a
// copy that jumps to it, and the merge runs back while the instructions agree): retail keeps the roll path's rows and
// the default arm jumps into them at the sine load, so both paths carried the up rows and the default arm's copy jumped
// to a label the roll path's copy fell into; the merge stops at the sine load only because the two cosine products
// differ, which needs the roll path's up.i load ranked above the cosine (a level of 2 or more) and the default arm's
// below it (level 0). Re-measured: the 163 lead (bool flag, setter fallback, shared rows after a goto) 163 at 792 B,
// aligned 33 (left: the dot's i term, the fallback copy, three first-cross products, the per-arm product, the pops'
// places); the rows and left cross in both paths with the default arm returning 148 at 806 B, aligned 90 (the merge
// keeps the default arm's copy there and the roll code moves behind the else arm, the reverse of retail); that with the
// aggregate fallback 121 (797 B, aligned 117); the 163 lead with the aggregate fallback 132 (784 B, aligned 74). The
// rows in both paths with the default arm jumping to the shared left cross and the aggregate fallback, with 0 to 7
// unused locals: 132, 130, 124, 124, 126, 126, 128, 132 (aligned 70, 70, 65, 61, 63, 63, 67, 70; merged whole each
// time), and one to three parenthesis pairs around the tested fraction change nothing at any count.
// coldspear (12-02) walk against retail, fast build on r1131: 118 (unchanged), no behaviour difference found.
// Walked 0xf44a0 statement by statement: fraction test (0xf44e1 ja), local_velocity copy from +0x150, up = g_4687b0,
// the projection and its three subtractions, 0x30bf0's zero test with the NaN skip, fallback copy from g_4687a8, first
// cross, switch on the byte at +0x350 (0xf4618 / 0xf461f), case 1 angle 0x45e220 - f * 0x45e224 (0xf46a2 fsubr), case 2
// the reverse (0xf4694 fsub), default angle f * 2pi with axis = -forward (0xf462b-0xf4641), the roll axis cross
// forward x up (0xf46b0-0xf46fb), the up rows (0xf4713-0xf474d), the final up x forward cross (0xf4752-0xf47a6) and the
// non-flip copy from state + 0xc (0xf47b3): all agree with our source. What differs is only operand ranks, register
// numbers and the sine/cosine homes (ours sine [esp+0x18], cosine [esp+0x1c]; retail the other way), as listed above;
// the 9-byte length gap is the flip block's cross-jumped per-arm `cosine * up.i` (0xf468d, 0xf470b). No new form: every
// structure this walk considered (the byte return type, the dot spellings, the flip block as one switch or three arms,
// the rows through helpers) is already listed above with its score; nothing here was re-run for a new number.
// coldspear (12-02) second walk, fast build on r1131 with caller 0xf4800 (959 throughout): 118, no code kept.
// No behaviour difference found again. 35 variants on the levers the first walk left, each scored for 0xf44a0 (0xf4800
// never moved: 959, or 958 only while a helper sat after the marker by mistake). Same code at 118 and 797 B (the
// compiler's output did not change at all): trig declared sine first, or cosine first, at the top of the block, at the
// function entry, or ahead of `fraction`; the roll arm with sine first, with both trig calls ahead of the cross, with
// the cross ahead of both; the dot with its arguments swapped; one-use `PRIVATE inline` pointer accessors for the dot's
// forward, the dot's up, both, the scale's forward, the `up` pointer, the up rows' target and the forward rows' target;
// an accessor for the switch byte, a wrapper around the 0xf4250 call, an accessor for the local velocity copy; the
// forward row i and the up row i each written with the terms commuted (four spellings, then both together). Operand
// ranks are not moved by inline accessors that only return a pointer, so the dot's i term, the first cross's products
// and the forward row i (ours takes the sine term first, retail the cosine term) stay as listed.
// Raised: default arm computing cosine before sine 127 (793 B); `else` first with an early non-flip copy 164 (777 B);
// the trig pair as one local struct, either member order, 128 at 806 B (the struct forces an 8-byte frame,
// `sub esp, 8`, so both trig homes move into it and every stack offset changes; the length matches only by that).
// The per-arm product as a one-use local (`cosine_up`, tail `axis.i * sine + cosine_up`): default arm after its forward
// rows `cosine * up.i`, roll arm after the cosine `up.i * cosine` 123 (814 B); the same operand order in both 123;
// roll arm after the sine (ahead of the rotate_up label) 117 at 806 B, which is retail's length; declared at the entry,
// ahead of the trig pair, or between them 117 each (same code); default arm's product ahead of its forward rows 115
// (810 B); as a double 138 (810 B). In the 117 form the cosine product is kept in the stack word at [esp+0x10] (the
// fraction's slot) and the tail adds it from memory, where retail keeps it in XMM5 from each arm into the tail, so it
// is a score-only form and not kept (match-only rule); the sine/cosine homes and the dot's i term are still swapped.
// Lead: a form that keeps the per-arm product in XMM5 across the sine store; nothing in this walk did.
// coldspear (12-03) helper and type walk, fast build on r1202: 117 (unchanged; 118 with caller 0xf4800), nothing kept.
// The first difference is the dot's i term (retail 0xf4536 loads up.i and multiplies by forward.i, ours the reverse;
// the j and k terms agree), then the first cross's loads; the shared dot3f and cross3f_staged bodies fix both, and the
// rows through them were tried before. The type angle has nothing left here: facing, result and state->matrix.rotation
// are already matrix3x3 (the rotation copy is retail's 9-dword rep movsd) and the velocity is already a vector3f copy
// from +0x150, so no raw block remains to retype.
// The shared point difference from projection to up, using the stored or returned projection, scores
// 118/118 at 795 bytes and moves the first difference to the facing cross at +0x108. Pitch as paired
// columns 324, up-first columns with one saved coordinate 314. Staged up, forward or both rows
// 272/297/299. Paired columns from facing 332, with both active branches producing the basis directly 372.
// The earliest dot operand, the cross-product loads and the trig homes remain in the restored body.
// M3 lane GC r5 (25 compiled fast trials across 4 batches with 0xf4250 and 0x30bf0 MATCH and caller 0xf4800=959 each run;
// control 118 at 797/806 B, +0x99, 215/214 insns, al=69, mk=58; body unchanged): `bool flipping` on HEAD 130 (791 B, mk=56);
// with `vector3d_from_points3d` + `i,j,k` member rows on `goto rotate_up:` 135 (794 B, 213/214 insns, +0xe3, mk=39; `a_cosine`/
// `z_sine` rename same 135; `unsigned char` 123 at 800 B, 215/214, mk=41); `0x18c250`-style roll helper in cases 1/2 426 (with
// `(cosine, sine)` order 426; with shared `cosine`/`sine` locals 182, mk=41; with 1 call after switch + `goto build_left` 248 /
// `unsigned char` 256 / return-in-default 313), paired with pitch helper 185 (862 B, mk=44; 1-call `angle` pitch helper 237 at
// 720 B; both helpers + `vector3d_from_points3d` 378 at +0x108, matching first 74 insns including `xorps xmm2, xmm2` and placing
// default/case-1 trig at retail's `fcos->+0x18, fsin->+0x1c`). New trig-home finding: replacing the `up` rows with
// `vector3f_scale(&axis, sine, &axis); vector3f_add_scaled(&axis, &result->up, cosine, &result->up);` (`sine` consumed before
// `cosine`) reverses the dead-parameter spill order and recovers retail's exact trig homes (`fsin->+0x1c, fcos->+0x18` in default,
// `fcos->+0x18, fsin->+0x1c` in roll) in BOTH arms simultaneously: on `goto rotate_up:` 138 (792 B, 213/214 insns, al=69, mk=41),
// on 1-call roll helper 246 (886 B, al=64, mk=47; default-only 246, mk=42; in cases 1/2 437/393), while `vector3f_scale(&result->up,
// cosine, &scaled)` first reverts both arms to swapped trig homes (1-call both/default/roll 235/246/240, `goto` 139, + forward
// scale/add_scaled 218 at 859 B, +0x0, 16-byte frame).
// M3 lane 6 r291 (fast screen with 0xf4800, 959 throughout; control 118, aligned 114; body unchanged). The trig homes
// follow the frame's reference counts: sine and cosine tie at six and the one that reaches six first takes the result
// argument's slot (+0x1c); ours gets there with the cosine, because the shared up rows load the cosine first. With the
// shared up rows read through a pointer local (`vector3f *rotated = &result->up;` after the label) the sine gets there
// first and both arms take retail's homes (fsin to +0x1c, fcos to +0x18): 132 at 794 B (aligned 110). With the default
// arm's axis negation also moved after its two trig calls, that arm is retail's instruction for instruction up to the
// forward rows (the axis in XMM0-2 from the zero register) and the shared tail holds retail's instructions: 126 at
// 793 B (aligned 48); with a bool flag 132 at 787 B (aligned 46, retail's `mov al, dl`). The negation moved alone 128
// (790 B, aligned 97). Left on that lead: the up-side and forward-side load order in the dot's i term and in all three
// crosses, forward row i's x87 order (retail the cosine term first), and the cosine product in each arm. On the bool
// lead: the pointer declared after the matrix copy 130 (aligned 72), the final cross through it too 152, the roll cross
// through it 130 (aligned 68), both 152. The rows written in both arms (through the pointer in the default arm, through
// result->up in the roll arm) 206 at 882 B, bool 198 at 876 B (no merge; the final cross is then retail's); only the
// default arm's or only the roll arm's row i through a one-use pointer, or neither, 137 each (781 B, merged whole); the
// default arm's rows through the pointer with rows j and k direct 194 (867 B, no merge). Same homes as main (frame
// only): the tail's terms commuted, the up rows as members, rows k first, the rows in both arms without the pointer.
// M3 lane 1 r211 (fast screen with the caller 0xf4800, 959 throughout; nothing kept): the named `double angle` makes
// callers keep an 8-aligned stack (0xf4800's frame carries four unused bytes for it, retail's does not), so retail had
// no named double here. Without it: the angle as `real` 168; `real` with the products written in double 121; no angle
// local, each arm calling cos/sin on its own angle expression 135 (783 B, aligned distance 104 -> 66); the three arms
// each ending in their own up rotation 521; the default arm returning after its own up rotation, arms 1 and 2 sharing
// one after the switch 409; the default arm first as an `if` with arms 1 and 2 nested 419; the angle as `long double`
// 117 (same code). Body unchanged.
// M3 lane 4 r311 (fast screen with 0xf4800, 0xf4250 and 0x30bf0; control 118, aligned 114, masked 100). Retail computes
// every arm's angle in x87 (the fraction load hoisted above the switch, `fmul; fsub` and `fmul; fsubr` in cases 1 and 2
// jumping to one roll block), the shape this build gives when cases 1 and 2 each write their own roll code with the angle
// expression passed straight to cos and sin (no angle local; the default arm then breaks into the shared up rotation, no
// goto): 135 (783 B, aligned 63), re-measuring lane 1's form; with `(double)(...)` arguments 134. LEAD on it: the up
// rotation as `vector3f_scale(&axis, sine, &axis); vector3f_add_scaled(&axis, &result->up, cosine, &result->up);` (0xf4800's
// spelling of the same rotation) 130 (789 B, aligned 44, masked 37: retail's sine and cosine homes), with `bool flipping`
// 136 (783 B, aligned 40, masked 33: retail's `mov al, dl` return); without the scale form, bool 141 (777 B). Left on the
// lead: the first dot's and first cross's operand sides, forward row i's x87 order, and retail's per-arm cosine load into
// XMM4 and `cosine * up.i` into XMM5 ahead of the join (the 23 bytes). Tried for those: the up rotation and left cross in
// every arm, scale or rows form, 478/521 (1104/1121 B: nothing merges); every arm ending in its own up rotation, left cross
// and `return flipping;` 450/478, with bool 490/500; a per-arm `cosine_up` product (match-only) 189, bool 181, roll arm's
// product ahead of its cross 176. The no-double forms drop 0xf4800's frame from 0xfc to 0xf8 (959 unchanged). Body
// unchanged.
// M3 lane 11 r212 (H2M_FAST with 0xf4800, 0xf4250 and 0x30bf0; control 118 at 797/806 B). On the no-double lead above
// (each rotating case calling cos/sin on its own angle, the up rotation as scale + add-scaled; re-measured 130): the
// negation after the trig 155, that with `bool flipping` 147; the final cross through vehicle_cross 126, through cross3f
// 126; the negation through the existing vector3f_negate_ab 125 (first diff +0x108, aligned 40); that with cross3f 123
// (794 B); that with bool 131 (786 B, aligned 36, masked 31); with bool and cross3f 129; main's body with only the
// negation helper 128. On the 123 form: the up rotation written in each of the three arms as main's explicit rows 236
// (889 B), as scale + add-scaled 148 (837 B: cases 1 and 2 merge, the default does not); main's explicit rows once after
// the switch 128 (first diff back at +0x99). With the 123 form, 0xf4800 on lane GC r5's held form gets retail's 0xd8
// frame (951 there; see 0xf4800's note). Body unchanged.
// M3 lane 2 r202 (fast screen with 0xf4800, 0xf4250 and 0x30bf0; control 118). `long double angle` (same x87 code)
// 117: it drops the callers' 8-byte alignment need, so 0xf4800's frame goes from 0xfc to 0xf8 at 959 (the `double`
// local is where its 4 extra bytes come from). On it, the parameters as (index, state, result, facing) 115 (first diff
// +0x108; the dot's first product takes retail's operand sides, and retail's call setup, facing in ECX and the index
// in EAX, is unchanged); (index, result, facing, state) and (result, index, state, facing) 115; (state, index, facing,
// result) and (index, state, facing, result) 117; (index, result, state, facing) 121 (0xf4800 960). On the 115 order:
// the last cross through cross3f or vehicle_cross 113 (799 B: the three products' stores interleave, positional only),
// with the roll cross as well 113; the roll cross alone 115; the first cross 126; the up rows as scale + add-scaled
// 125; the negation helper 126, both 127; `bool flipping` 129, with the last cross 127; the up rows in both arms 373
// (rows), 376 (scale), 313 to 373 for four arm splits; the cross as named products 132, by rows 126; a 16-cell grid of
// named projection, sum order, cross helper and row local 115 at best. A forced-ranking search on the 115 order (72
// decisions) found none below it. The allocator ranks a load at offset 0 through a pointer parameter by that
// parameter's place counted from the last one, which is what moves the dot's operand sides. Not kept (a drop of 3);
// the 115 order is the lead. Body unchanged.
// @retail 0xf44a0
bool __stdcall function_f44a0(long vehicle_index, matrix3x3 *facing, s_vehicle_physics_state *state,
	matrix3x3 *result)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real fraction = function_f4250(vehicle_index);
	unsigned char flipping = fraction > 0.0f;

	facing->forward = vehicle->local_velocity;
	facing->up = *g_4687b0;

	vector3f projection;

	vector3f_scale(&facing->forward, dot3f(&facing->up, &facing->forward), &projection);

	vector3f *up = &facing->up;

	up->i -= projection.i;
	up->j -= projection.j;
	up->k -= projection.k;
	if (function_30bf0(up) == 0.0f)
	{
		*up = *g_4687a8;
	}
	cross3f_staged(up, &facing->forward, &facing->left);
	if (flipping)
	{
		double angle;
		real cosine;
		real sine;
		vector3f axis;

		*result = *facing;
		switch (vehicle->unknown350)
		{
		case 1:
			angle = 0.19634955f - fraction * 6.0868359f;
			break;
		case 2:
			angle = fraction * 6.0868359f - 0.19634955f;
			break;
		default:
			angle = fraction * 6.2831855f;
			axis.i = 0.0f - result->forward.i;
			axis.j = 0.0f - result->forward.j;
			axis.k = 0.0f - result->forward.k;
			sine = (real)sin(angle);
			cosine = (real)cos(angle);
			vector3f_assign(&result->forward,
				cosine * result->forward.i + sine * result->up.i,
				sine * result->up.j + cosine * result->forward.j,
				sine * result->up.k + cosine * result->forward.k);
			goto rotate_up;
		}
		cosine = (real)cos(angle);
		cross3f_staged(&result->forward, &result->up, &axis);
		sine = (real)sin(angle);
rotate_up:
		vector3f_assign(&result->up,
			axis.i * sine + result->up.i * cosine,
			result->up.j * cosine + axis.j * sine,
			result->up.k * cosine + axis.k * sine);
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
real __stdcall function_f78b0(real value, real maximum)
{
	real const *values = &value;
	real result = 0.0f;

	if ((real)fabs(maximum) > 0.001f)
	{
		result = *values / maximum;
	}
	return result;
}

/* the larger of two magnitudes */
PRIVATE __forceinline real vehicle_larger(real a, real b)
{
	real magnitude_a = (real)fabs(a);
	real magnitude_b = (real)fabs(b);

	return magnitude_a > magnitude_b ? magnitude_a : magnitude_b;
}

/* one of the vehicle definition's limits: its forward and reverse speeds
   (0, 1, the larger 2), its left and right turn speeds (3, 4, 5) and its
   steering angles in degrees (6, 7, 8) */
// @retail 0xf78e0
real __stdcall function_f78e0(long vehicle_index, long limit)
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

bool __stdcall function_f8070(long bit, word const *flags);

/* the vehicle object type's function values (+0x4c): its boost, brakes,
   ground contact, speeds, steering, engine and wheels; false for a name it
   does not know */
// MiniMax I (11-20): no new form, no lower score (759): this round only re-measured the body; the frame (0x18) and the length are retail's and the first difference is the entry's zero and result in different SSE registers (this build zeroes xmm4 and takes the result in xmm2 where retail zeroes xmm2 and takes it in xmm1); after that the push order, the case dispatch chain, the per-site 1.0 load and the definition pointer's ownership differ, and ours is 2976 bytes against retail's 2974.
// MiniMax I (11-20): no new form, no lower score (759): the frame (0x18) and the length are retail's and the first difference is the entry's zero and result in different SSE registers (this build zeroes xmm4 and takes the result in xmm2 where retail zeroes xmm2 and takes it in xmm1); after that the push order, the case dispatch chain, the per-site 1.0 load and the definition pointer's ownership differ.
// MiniMax B (11-13): no new form, no lower score (749): the frame and the length are retail's, but the entry's zero and its
// 1.0 still take XMM4 and XMM5 where retail takes XMM2, and the definition receiver and the per-site 1.0 lifetime still differ.
// MiniMax G (11-12): no new form, no lower score (749): nothing new this round; the frame and the length are retail's, and the
// entry definition ownership, the zero/result SSE allocation and the per-site versus hoisted 1.0 constants
// are still not retail's.
// MiniMax G (11-12): no new form, no lower score (749): frame 0x18 and retail's length agree, but the entry
// definition ownership, the zero/result SSE allocation and the per-site versus hoisted 1.0 constants are still not
// retail's.
// MiniMax H (11-11): no new form, no lower score (749); the definition pointer is still re-derived at each use instead of
// retail's one copy in EBP, the zero and the result still take different SSE registers and the 1.0 is still hoisted here.
// MiniMax R (11-15, later): no new form, no lower score (749): retail's own copy of the definition pointer, computed
// in the prologue and kept in EBP, serves the seven sites that read 0x264 (three times), 0x1f0 (once) and 0x20c
// (three times), while the other fifteen sites re-derive it from the tag table; giving only those seven sites a
// definition pointer of their own makes this build merge every lookup into one register and shortens the body to
// 2707 bytes (1027), the same regression the all-sites local gave, so the expression stays written out at every site.
// MiniMax R (11-15): no new form, no lower score (749): retail pushes ebp as well and keeps the definition in it,
// takes its zero in xmm2 and materializes 1.0f from memory at each of the four places it uses it, while this build
// hoists the constant into xmm5 at the prologue and pushes three registers; the permuter ran 300 s over the body
// (three tries) and never beat its baseline of 749, so the prologue stands. Building this file without LTCG (the
// @flags line with /GL-), which would hide the callees' bodies from this caller and so force the xmm registers to be
// reloaded after every call, scores 843 here (and 191 and 596 for 0xef870 and 0xefde0), so the constant's hoisting is
// not the linker's knowledge of the callees. Every case label here was also checked against retail's own dispatch
// tree: the forty labels of this switch are retail's forty, five of them (0x13000588, 0x18000593, 0xa00001a,
// 0xd000586 and 0xe000583) reached through retail's subtract chains rather than by a compare.
// MiniMax D (11-17): no new form, no lower score (749): the frame (0x18) and the length are retail's and what is left
// is retail's four-push prologue with the definition pointer in EBP (this build re-derives it from the tag table at
// every site, and it is rematerialised even from a local), the zero and the result in XMM2/XMM1 against this build's
// XMM4/XMM5, and retail's per-site 1.0 against this build's hoisted constant; a definition local for all thirty-four
// sites (999), the same as a const local (999) and the seven-site form (1027) all score no lower.
// MiniMax G (11-19): no new form, no lower score (749): the first difference is the entry's zero and result SSE
// allocation (this build zeroes xmm4 and takes the 1.0 into xmm5 before the frame is set up where retail zeroes xmm2 and
// copies it with movaps), then the push order and the case-dispatch chain; the frame and the length agree, so it stands.
// MiniMax D (11-19): no new form, no lower score (749): the frame and the length agree, but the entry's zero and result take different SSE registers (this build zeroes xmm4 and takes the 1.0 into xmm5 before the frame is set up where retail zeroes xmm2 and copies it with movaps), the push order and the case-dispatch chain differ, and retail keeps one copy of the definition pointer in a callee-saved register where this build re-derives it at each use.
// score 759 (was 749): The 0x18 frame agrees, and the body is two bytes longer than retail. Entry definition
// and zero/result SSE allocation still differ. This build loads unity at individual sites (earlier score 765).
// MiniMax S (11-10): no new form, no lower score (749); the definition pointer is re-derived from the tag table at each use while retail keeps one copy in a callee-saved register (used at seven of its sites) and re-derives it at nine others; the zero and the result take different SSE registers and the 1.0 is loaded once per site here.
// MiniMax R (11-09): no new form, no lower score (749); the definition pointer kept in a local unifies the branches and regresses to 1027, and retail's four-push prologue and per-site 1.0 load are not reachable from the source.
// MiniMax R (11-06): no new form, no lower score (749); the frame and the length agree, and the SSE zero register is xmm4 here and xmm2 in retail.
// Earlier at 817 (was 864): Frame 0x18 agrees; definition EBP and scalar/SSE allocation differ.
// v1C statement walk (retail 0xf6d10-0xf78ab, 2026-11-06): every case label, field offset, condition direction, constant,
// callee and argument order, clamp/forced/active publication and the default return agree with retail; no behaviour
// difference. x87 product operand order is canonicalised by the compiler whatever the source order (0xb000587's third
// term swapped or summed first 749); a named limit local in 0xa00001a 754; function_f78e0(vehicle_index, 6) at 0x900000e
// stays a call 772; entry definition for the 0x264/0x1f0/0x20c arms with VEHICLE_DEFINITION_GET or tags 999/1027 (2730/2707 bytes).
// Complete definition snapshot, result-first, direct active predicate in seven nonempty
// combinations 1006/864/1006/869/1002/869/1002; snapshot with numeric movement-case
// source order 1006. Original observations, switch and body restored.
// Round 304: entry-owned kind/angular-ceiling/engine subsets 1010/1010/1010/1010/1010/1010/1010;
// complete families with staged cross 1010. Original body restored; definition and float-return boundaries remain.
// Round 182: 0xf78e0 now matches (its limits return in xmm0), 864 -> 817; the inline larger-of sites as
// `MAX((real)fabs(a), (real)fabs(b))` as 0xf78e0 now spells them 830 (fast).
// Round 45 (lane 1): ours keeps 1.0 in XMM5 from entry (retail loads it per site; every callee writes only
// XMM0/XMM1); the final clamp as if/else-if 817 (identical); the 0xc0005a5 exit without `forced = false` 822
// (retail clears BL there); both 822; result declared before forced 817; result declared first 817 (identical).
// J221: Shared lateral cross and native byte forced state 817/817; full-width state 820; common recognized-name exit 817, with cross/full-width 818/820; ascending/descending complete cases 817/817; both Boolean-valued channels produced as floating indicators 813 (four points, below eight; restored). Original observations, result/control graph and complete body restored.
// Round 496: One tag-table receiver for every definition lookup 765, plain kept; complete arm-owned
// results 839, with the table 768; result graph with long/byte forced state 842/839; one
// recognized-name exit 833; table/result with long forced/one exit 765/766. Only the table receiver retained.
// P252: Channel result/forced state, blend/reverse scalar and native vector-output role-name subsets
// 1/2/4/3/5/6/7 765 each; all with the pure forced-state constant declared first 765. Original complete body
// restored; frame 0x18, entry definition and zero/result SSE allocation remain.
// Round 473: Existing magnitude selector with initialized-B/early/complete/
// initialized-A result graphs, original/early tag-table receiver: 833/765/765/807/835/768/768/810.
// Helper and full body restored; entry definition, zero/result roles and hoisted 1.0 remain.
// B358: Complete shared definition ordinal / paired velocity-selection observation /
// existing projections, subsets 1/2/4/3/5/6/7: 919/792/765/941/919/792/941;
// all with a native tag-entry receiver 1012. Projection forms are match-only
// for grouping; no candidate qualifies. Original complete body restored.
// The 0x18 frame agrees; entry definition and zero/result/constant residence remain.
// P268: Actual limit-record native field families (kind/spin/engine, speeds, steering/turn),
// seven subsets 765 each; complete typed const-record reference 1019 (2676 bytes).
// All types/observations/body restored; entry definition and zero/result/1.0 homes remain.
// AC481: active truth from the published output / read-only tag-table receiver /
// read-only vehicle receiver, subsets 1/2/4/3/5/6/7: 765 each; all with table
// acquisition before the pure object lookup 768. Original body restored.
// M319: Common normalization with bool/byte/short/long forced state, original/direct
// truth publication: 765/765/749/749/749/749/749/749. Minimal direct Boolean
// publication alone 749 fast/plain, 2974/2974 bytes; retained with original
// bypasses and bool state. Initial SIMD/definition allocation remains.
// AC494: Entry kind/spin/engine definition families on the retained table/direct-active
// graph, masks 1/2/4/3/5/6/7, then table-first: 1027/1027/1027/1027/1027/1027/1027/1026 (2707/2974 bytes). The compiler
// merges the later definition reads too; original observations and complete body restored.
// NOT kept: entry ownership merges later reads that remain separate in the native code.
// P283: Shared ratio-provider inputs for angular/engine/scalar-limit families,
// subsets 1/2/4/3/5/6/7, then entry declaration: 749/805/688/849/771/857/914/914.
// NOT kept: shared one-use inputs and join labels 688. Original direct calls with
// calculated limits named per case (all/steering/turn): 756/755/789. All restored;
// frame 0x18 agrees, zero/result SIMD, entry definition and per-site one homes remain.
// M327: Complete Boolean / guarded boost / admitted magnitude result producers on the retained
// tag-table and direct-active graph, masks 1/2/4/3/5/6/7: 777/749/749/777/777/749/777;
// all with direct Boolean-to-real results 751. Original full body restored; zero/result/1.0 and entry definition homes remain.
// AC499: Float magnitude boundaries for fields/computed scalars/projections, seven subsets
// then the existing magnitude selector too: 772/760/739/769/751/738/768/768. NOT kept: 738 grows
// to 3010/2974 bytes and changes rounding boundaries without a match. Original full body/helper restored.
// N338: Complete blend accumulation, native blend clamp and averaged-ratio
// accumulator subsets, then both blend contributions named, 749 each at 2974/2974.
// Original complete body restored; entry definition, zero/result SIMD and unit-constant homes remain.
// P286: Terminal active truth: forced-first logical/eager normalized 749/749; positive/reject
// branch returns 765/765; positive/forced complete arms 769/755; forced/positive default
// publications 784/771. All restored; entry definition and zero/result/one residency remain.
// F352: Contact-admission truth in bool/byte/short/long 749/749/749/749;
// ground-admission truth in those domains 749/749/749/749. NOT kept:
// one-use predicates do not match. Original gates/body restored; frame 0x18 agrees,
// but entry definition and zero/result/one residency remain.
// P291: Reverse-case zero/complete-arm/existing-ratio-helper/magnitude-owned results,
// conditional then branched reverse selection: 753/751/797/751/753/751/797/751.
// All restored; frame 0x18, entry definition and zero/result/one residence remain.
// Y566: Existing up/selected-forward/lateral/forward dot producers on the direct-active
// graph, individual masks 1/2/4/8, paired 10/13, all, all with staged lateral cross:
// 749 each at 2974/2974. Original complete body restored; zero/result/one and entry definition homes remain.
// AC511: Actual lateral/projection/rejection vector output entry lifetimes, seven
// subsets and complete graph with existing staged lateral cross: 749/749/749/749/749/749/749/749.
// NOT kept: frame 0x18 and 2974-byte extent agree but entry definition and zero/result/one
// homes remain; original output scopes, cross and complete body restored.
// J245: Magnitude selector on direct-active graph: parameter-owned ternary/early/joined/
// first-default/second-default, named joined result, MAX expression, named second-default: 749/749/749/803/829/749/749/829.
// NOT kept: no gain; default-result forms shorten away from 2974 bytes. Frame 0x18 agrees; entry definition and zero/result/one homes remain.
// P300: Existing steering/turning/speed limit-query families, graphs 1/2/4/3/5/6/7:
// 883/963/1192/1076/1290/1395/1504; all plus reverse maximum 1514. No gain; every
// form shortens away from 2974 bytes. Original provider boundaries/body restored;
// entry definition and zero/result/one residence remain.
// J253: Coordinated magnitude/projection inline/forced contracts
// 759/756/759/825/845/967/846/842; magnitude inline removes the unity hoist
// but grows the extent. Existing tag-getter entry-only/all-definition receivers
// 999/1015 (2730/2680 bytes); all provider contracts and complete body restored.
// P326: Selected-velocity blend/reverse speed and limit/combined speed-turn scalar
// declarations before dispatch, subsets 1..7, then all before object lookup: 749 each.
// Initializers stayed at case producers. NOT kept: no gain; original body and SSE homes remain.
// F381: Case-owned twice-used kind/gear/reverse-speed observations, subsets
// 1/2/4/3/5/6/7 then const all: 749/749/773/749/773/773/773/773.
// NOT kept: ties/regressions; reverse residence shortens to 2952/2974.
// Original observations/body restored; native entry definition and SSE homes remain.
// F387: Complemented forced-active state in bool/byte/short/long with logical
// terminal truth 749/749/749/749; complete terminal arms 763/763/748/748.
// NOT kept: one-point leads below gate; entry definition and SSE homes remain. Original body restored.
// B445: Actual recognized-name return on direct-active graph, failure/success defaults in
// bool/byte/short/long: 790/757/752/752/749/774/764/761. NOT kept: ties or regressions; whole body restored.
// Frame 0x18 agrees; native entry definition and zero/result/one residence remain.
// B447: Complete dispatch/normalization boundary, caller/provider entry receiver,
// pointer/reference scalar outputs: forced inline 1034/1034/1034/1034; ordinary
// inline 3616/3616/3597/3597. NOT kept: entry/later lookups still merge; forced
// forms shorten to 2700 bytes and ordinary providers stay called. Original full
// body restored; native zero/result/one and definition ownership remain.
// P334: Native component-range up/paired-forward/lateral projection contracts,
// seven family subsets then complete reversed input ranges: 873/958/904/1078/950/1100/1219/1243.
// NOT kept: no native entry-definition or zero/result/unit-constant residence; original complete body restored.
// P336: Final/blend nested bound producers, forward MAX, reverse MIN, both bounds,
// independent final/blend comparisons, staged final bounds: 748/751/749/749/749/749/749/749.
// NOT kept: best gain one; original body restored. Entry definition and zero/result/one homes remain.
// P341: Getter-produced vehicle-record lvalues, mutable/read-only, native/immutable table records and
// original/early pure table acquisition: 749/764/749/764/749/764/749/764. NOT kept: no native entry-
// definition or zero/result/one residence; original entire body and pointer receivers restored.
// DL265: Magnitude selector widened return, seven real-magnitude result graphs, then native
// combined speed/turn first-limit MAX: 749/946/749/946/846/888/749/764. NOT kept: no eligible native result;
// MAX regressed and shortened to 2958/2974; original helper/body restored.
// Entry definition and zero/result/one homes remain.
// B447: Complete dispatch/normalization boundary, caller/provider entry receiver,
// pointer/reference scalar outputs: forced inline 1034/1034/1034/1034; ordinary
// inline 3616/3616/3597/3597. NOT kept: entry/later lookups still merge; forced
// forms shorten to 2700 bytes and ordinary providers stay called. Original full
// body restored; native zero/result/one and definition ownership remain.
// M395: Complete result/blend/reverse-turning double receiver families 1/2/4/3/5/6/7, then immutable case receivers:
// 1489/852/771/1538/1510/832/1537/1537. NOT kept: no exact native-shape candidate; native entry definition and zero/result/unit-constant residence remain.
// Original complete body restored.
// Permuter, 30 minutes (11-06): 609 from 749, only with a volatile `forced`, function_f78b0's (value, limit) arguments
// swapped at every call (a behaviour change) and vehicle_larger's operands swapped. Not kept.
// P386: Gear-admission ready/excluded results, each bool/byte/short/long:
// 749/749/749/749/749/749/749/749. NOT kept: no exact one-use decision result; original
// guard, all observations and complete body restored. Entry definition and SSE homes remain.
// P396: Explicit normalization admission, bool/byte/short/long positive and complementary:
// 749/749/749/749/749/749/749/749. NOT kept: no exact tested gate or native entry-definition/
// SIMD recovery; original bypasses, switch, observations and complete body restored.
// T76: Complete cases on the table/direct-active graph: numeric ascending/
// descending, Boolean/scalar/vector/ratio first, then stable simple/bypass first:
// eight at 749, 2974/2974 bytes. NOT kept: no entry-definition or SIMD recovery;
// original complete dispatch and body restored.
// T78: Case-owned preliminary square/chain results, mutable/immutable, averaged turning,
// paired square+chain, all three and immutable all: 749/749/749/749/749/749/749/749.
// NOT kept: no gain or native entry-definition/SIMD recovery. Original complete body
// restored; frame 0x18 agrees, zero/result/unity residence remains.
// Round 180 (m3 lane 4, fast): LEAD (match-only, not kept). Retail's limit reads at 0x900000e/0xa00000f/0xa00001a/
// 0xb00001b/0xb000713/0xc000582/0xd00057f/0xe00057a/0xe00057c/0xe00057d/0xe000583/0xf000584/0x10000585/0x1300057e are
// function_f78e0's own case code expanded in place (its result staged through a parameter home: `fstp [esp+0x2c];
// mov edx, [esp+0x2c]; ...; push edx; fabs; push ecx`), each re-deriving the definition from the tag table, while
// the entry definition in EBP serves only the 0x264/0x1f0/0x20c fields. Entry definition from `vehicle` with the
// limit sites re-looking the vehicle up in place 768 (3014 bytes, the pool goes to EBP); entry definition through
// a second in-place lookup with the sites through `vehicle` 835 (2897 bytes, aligned 266 -> 143: retail's entry and
// EBP uses); on that, named limit locals at the four single-limit sites 818 (no staging through memory). With
// function_f78e0 marked `inline` and called at every limit site 797 (3029 bytes; our inliner expands the first 15
// sites in source order and keeps the limit-0 sites called, retail expands 15 too, a different set); moving cases
// 0x10000585/0x1300057e to the top (diagnostic) 723 at 2974 bytes, aligned 374; moving 0xb000587, 0xb000597/0xc0005a5
// and 0xd000586 after 0x1300057e gives retail's exact nine f78e0 calls: 736 at 3011 bytes, aligned 105 (a case
// order picked by score: match-only). Left on it: the zero/result SSE numbering (ours xmm3/xmm2, retail xmm2/xmm1),
// retail's `xorps xmm2, xmm2` after six f78b0 calls, the cross-jumped `fstp [esp]; call` tails (0x900000e into
// 0xa00000f's tail) and the 0xe000583 flag test materialized as a bool (`setne cl; test cl, cl`).
// Round 184 (m3 lane 4, fast): retail's nine out-of-line 0xf78e0 calls are exactly the nine our source writes as calls;
// its other 15 limit sites are 0xf78e0's case code expanded, re-deriving the definition from the tag table in EAX and
// staging the limit through [esp+0x2c] before the push. Re-measured: 0xf78e0 `inline` with every limit site calling
// it 797 (3029 bytes); with the four cases moved after 0x1300057e 736 (3011 bytes, aligned 105, masked 52; retail's
// layout keeps 0xb000587 in place, so that order is not retail's source order). New: that lead with 0xf78e0
// `__forceinline` 1183 (3338 bytes: every site expands); the lead with 0x6000595 after 0x800061e (retail's block
// order there) 797, the same swap alone 749 (same code); 0xf78e0's switch moved into an inline
// `vehicle_definition_limit(definition, limit)` that 0xf78e0 and the 15 expanded sites call 846 (3069 bytes, aligned
// 212) with 0xf78e0 itself left out of line (53 bytes); the 0xe000583 flag test as `== 0` and as a named bool 749 each
// (same code; retail materializes `setne cl; test cl, cl`). Left on the lead: the cross-jumped `fstp [esp]; call`
// tails, the zero re-materialized after six f78b0 calls, and the dot products' x87 operand orders.
// Round 112 (m3 lane 9, fast): retail re-zeroes xmm2 after exactly the five 0x24590 (magnitude3d) call paths and loads
// 1.0 at each use, so its caller treats 0x24590 as clobbering xmm; 0x24590 uses no xmm, and retail does not re-zero
// after f78b0 or f78e0. Ours knows 0x24590 and keeps zero in xmm4 and 1.0 in xmm5. The lever is magnitude3d's own
// declaration (a redeclaration `inline` in this file alone 749, no effect). Kept: every `goto done` (7) as `break`, the
// label dropped, 0x5000581 as if/else: 749, byte-identical (the constant results are threaded past the clamp). Tried:
// `0.0f >= vehicle->unknown25c` for `!(0.0f < ...)` 771 at 2958 bytes (retail's `comiss zero, [x]; jb`, NaN-correct;
// only that test changes, masked aligned 214 -> 199; a lead once the length agrees); f78e0 `inline` at the 15 expanded
// limit sites with an entry definition for 0x264/0x1f0/0x20c 797 at 3029 (re-measure of round 184's form; without the
// entry definition 937 at 3128); 0xe000583 as `!((flags & 4) || (flags & 8))` 749 (same code); existing cross3f(&up,
// &forward, &left) for the lateral cross 749 (first row then retail's, the others flip); `inline` on 0xf78b0 887 at
// 3097 (it stays out of line; zero moves to xmm2 and 1.0 per site as retail, but every xmm value then spills across
// f78b0 and the frame grows to 0x1c); 0xe000583/0xf000584 as positive guards around the result 749 (same code).
// MiniMax A (11-13): no new form tried this round, no lower score (749): the zero register at the top is still
// xmm4 here and xmm2 in retail, and the constant load and the pushes around it are in the other order, so the
// body's register plan differs from the first difference on.
// MiniMax C (11-14): no new form, no lower score (749); the frame agrees (0x18) and the first difference
// is still the zero/result SSE allocation.
// Round 121 (m3 lane 9, fast), at 749: the case ids' low indices (0x57a, 0x57b, ...) suggest a source order by string
// table; with 0xf78e0 marked `inline`, the 15 hand-written limit sites calling it and the cases in that order (the
// generic ids 0x00e/0x00f/0x01a/0x01b and 0x713 first, then 0x57a upward) our inliner keeps exactly retail's nine 0xf78e0
// calls: 883 (3091 bytes; 22 f78b0 calls where retail cross-jumps its tails to 14), and with an entry definition pointer
// for the 0x264/0x1f0/0x20c fields 736 (3011 bytes, aligned 347 -> 150, register-masked 214 -> 81: round 180's partition
// without a score-picked order; still a case reorder, so kept only on a match).
// MiniMax B (11-13): no new form, no lower score (749): the frame and the length are retail's, but the entry's zero and its
// 1.0 still take XMM4 and XMM5 where retail takes XMM2, and the definition receiver and the per-site 1.0 lifetime still differ.
// MiniMax G (11-12): no new form, no lower score (749): nothing new this round; the frame and the length are retail's, and the
// entry definition ownership, the zero/result SSE allocation and the per-site versus hoisted 1.0 constants
// are still not retail's.
// MiniMax G (11-12): no new form, no lower score (749): frame 0x18 and retail's length agree, but the entry
// definition ownership, the zero/result SSE allocation and the per-site versus hoisted 1.0 constants are still not
// retail's.
// MiniMax G (11-20): no new form, no lower score (759): the definition pointer is still re-derived at each use instead of retail's one copy in EBP, the entry's zero and the result still take different SSE registers (this build zeroes xmm4 and takes the result in xmm2 where retail zeroes xmm2 and takes it in xmm1), and the push order, the case dispatch chain and the per-site 1.0 load still differ.
// MiniMax H (11-11): no new form, no lower score (749); the definition pointer is still re-derived at each use instead of
// retail's one copy in EBP, the zero and the result still take different SSE registers and the 1.0 is still hoisted here.
// M3 lane 7 r163 (fast with 0xf78e0/0xf78b0, both MATCH): 1-7 unused locals 749 each; 0x24590 moved to a /O2 /Gr file
// (diagnostic, restored) 749 with 0x24590 and its matched callers still matching, so retail's `xorps xmm2` after the
// magnitude3d paths is not that callee's arch; `inline` on 0xf78e0 alone 1227 (3374 bytes), with the limit-2 sites
// calling it 1241, limit 5 too 1261; all 15 written-out limit sites as 0xf78e0 calls with `inline` 937 (3128), with the
// entry definition 797 (3029), the same without `inline` 1599 (2134); that with the cases in string-id order 736 (3011;
// register-masked aligned 81 against main's 214: prologue, frame, EBP definition, EDX index, BL forced and the nine call
// sites are retail's; left: 22 f78b0 call tails against retail's 14 (retail keeps the later copy, 0x900000e jumps into
// 0xa00000f's tail where ours keeps the earlier), the re-zero after the magnitude3d paths, three x87 dot operand orders,
// 0xe000583's `setne cl` bool and zero/result in XMM3/XMM2). A case reorder, so kept only on a match.
// Round 611: paired speed, turn, steering and all limit records 756/773/751/757;
// with the entry kind/spin/engine definition 1037/1032/1023/1046.
// NOT kept: the entry forms collapse separate lookups and shorten the body.
// Entry definition in EBP, zero/result registers and per-site unity still differ.
// m3 lane 4 r208 (fast, all restored; still 749; a sequence-aligned diff of the listings, build/r208/aligned.py with
// addresses and stack slots masked, gives 237 for this body): the three products whose x87 load order differs from
// retail's with their operands swapped in the source (0xb000587's i term velocity first; the lateral cross's first
// row as `up.j * forward.k`; its third row as `forward.j * up.i`) 749 each and together (same code: the order does
// not follow the source); a named entry definition `tags[vehicle->definition_index & 0xffff].bytes` for the +0x264,
// +0x1f0 and +0x20c reads with the limit sites left as written 1027 at 2707 bytes, aligned 234 (the prologue is then
// retail's, `push ebp` and the definition in EBP, but every limit site reuses the entry's row address where retail
// re-derives the row as the expanded 0xf78e0 does). Besides the case-order lead above, a byte match is BLOCKED-BY
// 0x24590: retail re-zeroes XMM2 after each magnitude3d call and loads 1.0 at each use, so retail's link treats
// 0x24590 as clobbering every XMM register (a build-flag question for its file).
// Round 611: paired speed, turn, steering and all limit records 756/773/751/757;
// with the entry kind/spin/engine definition 1037/1032/1023/1046.
// NOT kept: the entry forms collapse separate lookups and shorten the body.
// Entry definition in EBP, zero/result registers and per-site unity still differ.
// Entry definition for kind, spin and engine with the later speed, steering/turn
// and reverse accessors, separately and together, then the accessor at entry too:
// 997/983/998/983/998/981/1026/1026. NOT kept: the compiler merges the remaining
// lookups and shortens the body. Native definition and SIMD homes remain.
// Round 601: let the ground-contact case fall through to the speed ratio after its guard 858; let the wheels-
// active case fall through to the speed ratio after its guard 858; share all three speed-ratio cases with
// separate case-specific rejection tests 920; share all three speed-ratio cases with one case-specific
// admission expression 920; group the steering pair and select its definition field before the common angle
// ratio 753; group the turning pair and select its directional limit before the common turn ratio 734; group
// both engine channels with their shared spin limit 746; group the complete engine channel family around its
// shared spin limit 762. NOT kept: the grouped turn cases reach 734 at retail length, but add a selector re-
// test and merge conversions that retail performs separately. The engine pair gains three, below the keep
// threshold. The entry definition and SSE homes still differ.
// Final saturation with double lower / upper / both 945/694/959, blend with double bounds 756.
// forward and reverse speed floors with double comparisons 756. Gated channel and activity with
// double zero 776, final double bounds and activity 980, branched double upper bound 694.
// NOT kept: the 694 forms use a 0x1c frame, grow to 3003 bytes and still hoist unity.
// Case-local speed magnitude 763; limit then magnitude 749; complete case ratio 749.
// Local rejection square, engine ratio, all five magnitude boundaries and separate clamp output 749 each.
// Activity from the dispatched value before its clamp 748. NOT kept: a one-point gain with a different
// activity operand from retail. The early zero/result registers, entry definition and unity loads still differ.
// Existing limit query for paired steering angles 805, paired turn rates 814, maximum turn 926,
// maximum speed 1192, combined steering angles 837, or all three steering limits 883.
// Braking and action predicates converted to real 737/778.
// Braking chooses real constants 773 or retains the default in its false arm 749.
// NOT kept: The 737 braking form converts integers to real where retail loads 1.0 and copies the shared zero.
// The entry definition, zero register and remaining unity loads still differ.
// Separate motion flag calls with one shared word pointer, alternate-velocity default
// and explicit speed branches, alone and together, 749 each. All three with an
// entry definition for kind, spin and engine 1027. The entry definition collapses
// the later tag lookups. Zero, unity and the flags/vector register homes still differ.
// M3 lane 14 r126 (fast with 0xf78b0, 0xf78e0, 0xf8070 and 0x24590, all MATCH in every trial; body unchanged at 749; counts
// in brackets are sequence-aligned [exact, registers masked], this body [347, 129]). LEAD, HELD (match-only; it needs two
// build rulings and the owner's OK for 0xf78b0 and 0xf8070, which are contributor code): build/r126/held-f6d10.patch,
// 389 at retail's 2974 bytes [26, 16], first difference +0x4a (retail's prologue, zero in XMM2, result in XMM1, the nine
// 0xf78e0 calls, the 14 0xf78b0 call tails and the re-zeroing are all retail's). What it is made of, each step measured:
// lane 7 r163's form rebuilt (0xf78e0 `inline`, called at all 24 limit sites, the entry definition, cases in string-index
// order 0x00e, 0x00f, 0x01a, 0x01b, 0x713, then 0x57a upward) 736 (3011 B) [150, 81]; `inline` on 0xf8070 too 736 (same
// code); `inline` on magnitude3d's definition too 623 (2954 B) [112, 43]. Diagnostic (the one compiler-setting trial):
// this file built without /Ob1, with 0xf78e0 a plain function, 576 (2981 B) [88, 29]: the compiler then expands 0xf78e0 at
// retail's 15 sites by itself, leaves retail's nine calls, and still knows which registers the call keeps (an `inline`
// 0xf78e0 is expanded too, but every remaining call then counts as clobbering all of them, so zero is remade after each
// and values are spilled across it: `inline` is what hides a callee's registers, and it is what retail shows for
// 0x24590 and 0xf8070, which it never expands here). On that setting: `inline` on 0xf8070 536 (2990 B) [102, 28]; an
// explicit `else result = 0.0f` in 0x4000580, 0x800061e, 0xe000583 and 0xf000584 (retail routes all four through one
// `movaps xmm1, xmm2` block; the result then no longer lives across 0xf5d70 and 0xe6fe0, which is why retail's result has
// XMM1 and its zero XMM2) 437 (2975 B) [46, 29]; 0xe00057c as `function_f78b0((real)fabs(reverse ternary),
// function_f78e0(vehicle_index, 1))` (retail expands 0xf78b0 once, there) 443 (2982 B) [71, 54]; 0xf78b0 with a plain body
// (`result = value / maximum`, no pointer to its parameter) 418 at 2974 B [47, 30], 0xf78b0 still MATCH and its expanded
// copy retail's x87 code; the three dots and the lateral cross through dot3f and cross3f 411 [38, 20] (vehicle_cross the
// same code, cross3f_staged 413, the 32 helper-or-direct combinations of the five sites 389 to 395); the blend clamped in
// place (`blend = PIN(blend, 0.0f, 1.0f)` as its own statement, retail's in-place form) 514 [25, 15]; the 0xc0005a5 test
// as `0.0f >= vehicle->unknown25c` 389 [26, 16]. Left on it: in the 0xb000597 else arm retail has the flags address and
// then the reloaded index in EBX and the velocity in EBP (this build the other way round, with that dot's i term loaded
// from the velocity first), 0xe000583's test materialized (`setne cl; test cl, cl`), and three x87 product sides
// (0x10000585's i term, two rows of the cross). Tried on the lead for those: 0xe000583 as a bit-field pair 432 (2995 B),
// as `(flags & 4) || (flags & 8)` 118 at 2976 B [21, 11] (the else arm then keeps its own zero store; the count falls
// because the tails line up, not because the test is retail's), a named bool 391, an inline helper 389, a plain static
// helper 389, a two-bit field view 389, a helper taking the index 720, a dword bit-test helper called twice 432; one
// named flags pointer for both 0xf8070 calls 391; the two selections as if/else 389, as defaults then overrides 399;
// the dot's arguments swapped 389 (same code); `forced = true` at the top of the case 648 (2982 B: forced becomes a stack
// byte, and the velocity then takes EBP as retail's), after the arms 512 [26, 16]; the velocity declared at function
// scope, before or after forced and result, or speed declared first 389 each (same code); 1 to 8 unused locals 389 each
// (not a numbering state). Diagnostics: a third use of the flags address 588 and three more index uses 551 leave the
// roles as they are, so it is not a use-count tie. Under the file's real flags (what could be kept without a ruling;
// none is): the explicit zero arms 777 (2952 B); the in-place blend clamp 749 (same code); the helper dots and cross 749
// [354, 131] (other product sides); the zero arms with the clamp 774, with the plain 0xf78b0 and helpers 774, with the
// `>=` test 784; 0xe00057c through 0xf78b0 805 (2922 B); the plain 0xf78b0 body alone 749 here with 0xf78b0 MATCH (not
// applied: contributor code).
// Explicit zero on failed brake/action/ground contact/wheel admission 756/759/762/762.
// Brake with ground/wheels 757/757, action with ground/wheels 762/762.
// NOT kept: brake-only recovers 2974 bytes with a three-point gain. The zero still
// takes XMM4 and the separate definition in EBP is missing.
// Raw result in free speed ratio 759 / Raw result in ground-contact ratio 759 / Raw result in admitted
// wheel ratio 759 / Raw result in lateral rejection ratio 759 / Raw result in two-ratio speed case 759 /
// Raw result in all paired-limit paths 781 / Raw result in the other two magnitude paths 759 / Raw
// result at every normalized magnitude 781.
// NOT kept: The single-case and two-path forms reproduce 759 at 2976 bytes. Changing all three paired-
// limit paths grows the body to 3024 bytes and scores 781. The XMM zero and entry definition remain
// different.
// Entry tag record for kind, angular ceiling and engine limit, seven subsets
// 930/930/938/938/930/930/938. Entry tag ordinal for all three 864.
// NOT kept: the record forms coalesce retail's separate lookups and
// shorten to 2795–2798 bytes. The ordinal form reaches 2870 but changes
// the entry scheduling. The zero and result registers still differ.
// Complete conditional results at the primary, braking, action, grounded-speed
// and wheel-speed channels, then three activation channels, both speeds and all
// five: eight at 759. The 0x18 frame agrees. The entry definition and zero/result
// registers still differ.
// Excluded-gear result 759; reverse conditional or separate zero arms for
// gear/reverse 760/760; definite results on all case edges with entry/default
// removed/conditional gates 751/751/751; case-head zeroes 759; named gear ratios
// 759. NOT kept: the 751 forms reach retail length and XMM1 for the result
// but drop the entry zero and copy. Retail's excluded gear uses that entry
// value directly at publication. The entry definition still differs.
// Upper-first final bounds (branch or expression) 759/759; bound-left comparisons 759.
// Signed gear range 757; zero wheel counter 759; complemented forward/reverse floor tests 752.
// Word kind range 753; unsigned gear range 753. NOT kept: best gain seven at retail length.
// Retail tests each gear and kind value separately. Entry definition and zero/result registers still differ.
// Round 668: activity before both stores as a logical result, positive branch,
// forced default or forced branch 777/782/777/778. Activity completed with three
// clamp arms, forced default and three limits, lower arm, or upper arm
// 772/948/772/777. The 0x18 frame agrees and the entry zero/result registers
// and EBP definition still differ.
// Once-read gear byte, kind word, both, both with a positive gear gate or
// explicit zero 759 each. Both with entry definition 982, linear-velocity
// reference 784 or shared flag address 759. NOT kept: the entry-definition
// form restores EBP but merges later tag lookups and shortens the body.
// The 0x18 frame agrees and the zero/result registers still differ.
// Retail comparison-stream case order in four dispatch spans, three adjacent pairs,
// and the whole switch: eight at 759. The 0x18 frame agrees; the entry definition
// and zero/result registers still differ.
// The entry definition and zero/result registers still differ. Adjacent real
// bounds for speed/turn/steering 765/758/758, speed-turn/speed-steering/turn-steering
// 761/766/761, all pairs 758. With the entry definition 1020. NOT kept: the
// one-point gains lengthen the body, and the entry definition merges the lookups.
// The entry definition and zero/result registers still differ. A typed layout
// at the original reads for all limits, directional limits, or kind and engine
// scores 759 each. The typed layout with a separate entry definition for kind,
// engine, both, or both plus angular ceiling scores 982 each. Acquiring that
// entry through the existing accessor scores 941. NOT kept: the entry forms
// merge later lookups and shorten the body.
// Separate magnitude dispatch for unrestricted, guarded and derived paths, individually
// 853/883/1108, paired 801/857/975, all 1117, magnitudes in the default switch 801.
// NOT kept: the dispatch splits raise the score and leave the entry SIMD registers different.
// Unclamped sign, combined forced activity, sign default with forced override, and forced
// default with sign override: 767/783/751/940. Separate bounded value with sign/combined
// activity 767/783; upper-first bounds with sign or separate combined activity 767/774.
// NOT kept: 751 restores the extent but tests raw positivity where retail tests the bounded
// result. The entry definition and zero/result registers still differ.
// Directional limits through the vehicle handle for steering/speed/turn
// 767/819/786; steering and speed 827, steering and turn 777, speed and turn
// 844, all 853, all with a separate entry definition 786. NOT kept: the
// handle lookups enlarge the body and change the prologue. The zero and result registers still differ.
// M3 lane 13 r163 (h2m fast with 0xefde0's neighbours and 0xf78e0, 0xf78b0, 0xf8070, 0x24590, all MATCH; base 759,
// sequence-aligned [slots masked, registers masked] 182/79): `result` declared ahead of `forced` 759 (same code); the
// `tags` local dropped, the global read at each use 835 (3065 B: it is re-read after every call); the two steering-angle
// cases (0x900000e, 0xa00000f) through the existing 0xf78e0 with limits 6 and 7, 773 (2942 B, called, not expanded);
// `*active = forced || result > 0.0f` 759 [184, 82]; the unknown-name default as a single exit through a `known` flag 760
// (2977 B) [171, 79]. Retail loads the definition into EBP at entry but re-derives it at each expanded 0xf78e0 site and
// passes each expanded limit through a stack temporary (`fstp [esp+0x2c]; mov reg, [esp+0x2c]; push reg`), the shape of an
// expanded call returning a float; still the file's inlining setting (see the held lead above).
// M3 lane 12 r203 (H2M_FAST with 0xf78e0, 0xf78b0 and 0xf8070 MATCH, control 759 at 2976 B; aligned 336, 229 with
// stack offsets masked, 119 with registers masked): the boost case as a ternary 759 (same code); the existing 0xf78e0
// called in place of its written-out limit for the steering case 0xd00057f (limit 8) 830 (2898 B), for 0xe00057a
// (limit 2) 827 (2899 B), for 0xe00057d (limit 5) 828 (2903 B); the forward-speed case's clamp as `MAX(speed, 0.0f)`
// 757 at retail's 2974 B (aligned 344: it reverses the case's arm order, where retail stores the zero arm first as
// main's ternary does; under the bar).
// M3 lane 3 r328 (H2M_FAST with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH; control 759): the tag table local
// as a const pointer 759 and 0x1300057e's larger ratio through MAX 759 (both the same code); the result declared
// without a value and zeroed on each path that leaves it at zero (both call cases' else arms, the 0xb000713 gear break,
// 0xe00057c, the 0xe000583 and 0xf000584 breaks) 756 (2977 B: the result then takes retail's XMM1, the zero is remade
// per site); that with 0xe00057c's zero as an else arm 751 at retail's 2974 B (LEAD, match-only: it moves the
// initialiser into the arms, and retail's entry copies the zero into the result ahead of the dispatch); the same
// zeros with the initialiser kept 756 (2977 B).
// coldspear (12-02) walk against retail, fast build on r1131: 759 -> 751 (2976 -> 2974 B, retail's length).
// BEHAVIOUR FIX: the 0xc0005a5 zero test is `0.0f >= vehicle->unknown25c`, not `!(0.0f < ...)`. Retail 0xf71c8
// `comiss xmm2, [esi + 0x25c]` then `jb 0xf71db` skips the zero when 0 < x or the compare is unordered, so a NaN
// keeps the computed result and forced; the old `!(0.0f < x)` zeroed it on NaN. The branch condition now matches
// retail's and the body has retail's length. Walked every case against retail with a masked, sequence-aligned diff
// (registers, stack slots and addresses masked, jump mnemonics kept): that test was the only condition, constant,
// offset or width that differed. What is left is the known set: the entry definition in EBP (retail loads it at
// 0xf6d49 and uses it only for the 0x264/0x1f0/0x20c reads at 0xf6ed7, 0xf7004, 0xf709b, 0xf71aa, 0xf7642, 0xf773e,
// 0xf779b), the zero/result registers (retail xmm2/xmm1, ours xmm4/xmm2), the 15 expanded 0xf78e0 limit sites (retail
// stages the limit through [esp + 0x2c] and pushes it from a register), `xorps xmm2, xmm2` after the 0x24590 paths
// (0xf7087, 0xf71a5), 0xe000583's `test byte ptr [esi + 4], 0xc; setne cl; test cl, cl` (0xf742f), and the x87 product
// sides of the three dots (0xb000587, 0xd000586, 0x10000585). Tried this round: `TEST_FIELD_BIT(vehicle->object_flags
// & 0xc)` for 0xe000583 751 (same code as the plain test: the cast folds away). Nothing else is new; the other forms
// are in the notes above.
// coldspear (12-02) second pass, fast build on r1131, base 751 (2974 B); nothing kept, no match. Entry definition
// (`byte *definition = tags[vehicle->definition_index & 0xffff].bytes;` after `tags`, used for the 0x264/0x1f0/0x20c
// reads): 987 (2733 B: every limit site reuses it, as before); read through a `long definition_index` local 987; read
// through VEHICLE_DEFINITION_GET 942; limit sites through VEHICLE_DEFINITION_GET with the entry through `tags` 992.
// None keeps the 15 limit sites re-deriving the row as retail does. 0xf78e0 `inline` alone (written-out sites) 1247
// (3385 B); 0xf78e0's only callers are 0xf6d10's nine calls, so its linkage change affects nothing else. The 15 limit
// sites as 0xf78e0 calls (6, 7, 3, 4, 5, 2, 8, 1 as in its switch): without `inline` 1481, with the entry definition
// 1554, with `inline` 924, with `inline` and the entry definition 793 (3025 B). Then the case blocks sorted by string
// index (0x00e, 0x00f, 0x01a, 0x01b, 0x713, then by low 12 bits): 623 (2950 B). Its prologue is retail's, with the EBP
// definition at 0xf6d49, and its masked, sequence-aligned diff is 40 lines;
// left: zero/result in xmm3/xmm2 where retail has xmm2/xmm1 (result is held in xmm1 across 0xf78b0 at 0xf7012), the
// five `xorps xmm2, xmm2` after the 0x24590 paths, three dots' x87 operand sides, 0xe000583's `setne cl; test cl, cl`.
// A case reorder, so match-only, not kept. On that form: result without an initialiser and an explicit zero on each
// path that leaves it at zero 797; the blend clamp in place 623; `result`/`forced`/`tags` declared in the three other
// orders 623 each; the blend collapsed to a constant (diagnostic) 670, so the blend arm does not decide the registers.
// File without /Ob1 (diagnostic): the same form 571 (2977 B, masked diff 26), the calls-only form 876, with the entry
// definition 716; but 0xeec90, 0xf1950, 0xf1cd0, 0xf1f80 and 0xf5ee0 stop matching there (41 of 47 vehicles.cpp
// functions still match), so /Ob1 stays. `#pragma auto_inline(off)` over the file with `(on)` around 0xf78e0 (same
// 571 for 0xf6d10, but 14 of 47 vehicles.cpp functions stop matching) is worse. Lead: a form that gives retail's
// xmm2 zero and xmm1 result with 0xf78e0 expanded at 15 sites and called at nine; the 571 build shows it needs the
// compiler to know 0xf78e0's callers' registers (auto-expanded, not `inline`-marked).
// coldspear (12-03) helper and type walk, fast build on r1202: 751, no change (2974 B as retail). Nothing kept. Found
// the cause of the `xorps xmm2, xmm2` retail emits after its 0x24590 paths (0xf7087, 0xf71a5 and the other arms) and
// of ours merging tails: retail does not keep the zero live across the blend and the `0x24590; fstp [esp]; call
// 0xf78b0` arms, it allocates zero to xmm2 and result to xmm1 and rematerializes the zero before the merge, so the
// three `fstp; call 0xf78b0; xorps` tails stay separate (retail 14 calls to 0xf78b0, ours 10, which is the 24 bytes
// of the 623 form). Ours puts zero in xmm3 and result in xmm2 and so never rezeroes. Re-measured the 623 lead (0xf78e0
// `inline`, all 15 limit sites calling it with limits 1 to 8 as its switch, the entry definition local for the
// 0x264, 0x1f0 and 0x20c reads, cases sorted by name index): 623 at 2950 B; without the entry local 729 (3022
// B); with 0xf78b0 and 0xf78e0 moved behind 0xf6d10 as in retail's address order 623 (no effect); `*active =
// forced || 0.0f < result` 623; `*value` stored after `*active` 767. New on that form: the 0xe000583 flag test through
// a function-scope `bool flagged` (`flagged = (object_flags & 0xc) != 0; if (!flagged) break;`) 611 (2955 B), which
// gives retail's `setne cl; test cl, cl` at 0xf742f; with it the masked diff is the zero/result registers (xmm3/xmm2
// against xmm2/xmm1), the three `fstp; call; xorps` tails and eight x87 operand sides (the three dots at 0xb000587,
// 0xd000586, 0x10000585 and the velocity-pointer dot of 0xb000597). Match-only (inline, case order), so not kept.
// Lead: make retail's zero live in xmm2 only on the arms that do not call (it is dead across the blend and the
// 0x24590 arms); the allocator, not a source form, has been the limit for every spelling of `result` and `forced`.
// The entry zero is still in XMM4 against XMM2. Shared Boolean publication before or after the numeric
// switch 763/816. Discrete on/off for brake, action and boost override 922, with rejected samples 926.
// A shared ratio after choosing a wheel, engine or axis sample 772/832/753. Wheel and axis samples 835,
// four one-sided steering and strafe inputs 798. The axis-sample form grows the frame from 0x18 to 0x1c.
// M3 lane GC r5 (20 untried fast trials across 2 batches with 0xf78b0/0xf78e0/0xf8070/0x24590/0xf5d70/0xe6fe0/
// 0xd1210/0x11d580 all MATCH; control 751 at 2974/2974 B, +0xf, 750/764 insns, al=267, mk=74; body unchanged):
// on the 751 base under /Ob1: function-scope `bool flagged` in 0xe000583 751 (folds without `setne`), `(flags & 4) ||
// (flags & 8)` 751, `VEHICLE_DWORD_BITS` bit2||bit3 764 (2984 B); explicit 0.0f on the four retail 0xf6dec arms
// (0x4000580/0x800061e ternaries + 0xe000583/0xf000584 `else result = 0.0f`) 754 (2974 B, 759/764 insns, al=250,
// mk=72; + `bool flagged` 754); `dot3f`+`cross3f` 751 (mk=80); `0x1300057e` first limit via `MAX((real)fabs(...), ...)`
// (matching retail 0xf7664 double-`fabs`) 753 (2974 B, 755/764 insns, al=252, mk=66); `switch` on vehicle type +
// in-place `blend` clamp 751; `else forced = true` 751; 4 single-limit `real maximum` locals 757 (2980 B); combining
// 4-arm zero + `bool flagged` + `0x1300057e` MAX + single-limit locals 746 (2974 B, 760/764 insns, al=238, mk=70; -5
// under keep bar and match-only locals, not kept). Clean 4-arm zero + `0x1300057e` MAX hits exact 764/764 insns at
// 2974 B (`al=235, mk=64`, score 753; + `0xe00057c` else-zero 753; + both `0x1300057e` MAX 776; + uninit `result`
// with `0xb000713` zero 779 at 2948 B; + `MAX`/`MIN` in `0xd00057b`/`0xe00057c` 770; + blend/else 772; + dot/cross3f_staged
// 752; + retail string-index case sort under /Ob1 752; + `*active = forced || 0.0f < result` + ternary `0x5000581` 753).
// Entry EBP definition and XMM2/XMM1 zero/result remain blocked by `/Ob1` preventing `0xf78e0` auto-inlining.
// M3 lane 6 r291 (fast screen with 0xf78e0, 0xf78b0 and 0xf8070, all MATCH; control 751, aligned 267; body unchanged).
// Allocator reading: the result is one candidate over the whole function and is live across the 0xf5d70 and 0xe6fe0
// calls of cases 0x4000580 and 0x800061e (it keeps the entry zero there), so it cannot take XMM0/XMM1 and gets XMM2;
// the zero is coloured last (negative priority) and gets XMM4. With both cases written as `result = test ? 1.0f :
// 0.0f;` the result takes retail's XMM1, but the zero still loses XMM2 to the blend arm's value (retail's blend arm
// makes its own zero for the clamp, `xorps xmm1, xmm1`, and re-zeroes XMM2 after it, so its zero is not live across
// that arm): 754 (aligned 327); 0x4000580 alone 754 (aligned 323); 0x800061e alone 751 (aligned 336); both with
// 0x5000581 as a ternary 754. A forced-ranking search on main and on the two-ternary form found no single decision
// below the control. The blend arm's clamp written as two tests on its local (`if (blend < 0.0f) blend = 0.0f; else if
// (blend > 1.0f) blend = 1.0f;`) 751 (same code).
// M3 lane 4 r311 (fast screen with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH each run; control 751, aligned 336):
// the tag table read from g_4e3b44 at each lookup (no `tags` local) 840 (3061 B); the final clamp written in place as two
// tests 751 (same code); that with cases 0x4000580 and 0x800061e as `result = test ? 1.0f : 0.0f;` 754; that with the
// blend clamped in place as two tests as well 766 (2959 B, aligned 314); no `tags` local with the two ternaries 834
// (3054 B). Body unchanged.
// M3 lane 11 r212 (H2M_FAST with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH; control 751, aligned 336, masked
// 118). Reading: the x87 product sides follow first mention, not the written order: this build loads the operand the
// function mentions earlier (0xd000586's `forward.k * up.j` loads up.j, first seen in 0xb000587), retail the written-
// first one. Forms: 0x10000585's third product as `forward.i * linear_velocity.i` 751 (same code); 0xb000587's third
// product as `linear_velocity.i * up.i` 751 (same code); both 751; an entry definition local for the 0x264, 0x1f0 and
// 0x20c reads only 987 (2733 B, aligned 228: every other tag lookup folds into it as well, where retail re-derives
// the definition at its expanded 0xf78e0 sites); the entry definition at every site 1021 (2706 B). Body unchanged.
// M3 lane 2 r202 (fast screen with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH; control 751, aligned 336):
// 0x5000581 as one ternary on the 0x1000 test (`flags & 0x1000 ? 1.0f : function_d1210(...)`) 751; 0x10000594's square
// as `result = result * result` 751; 0xb000713's gear test as the positive condition around its two rows 751; the
// clamp stored straight to `*value`, `*active` taken from it, 751 (all same code); 0xe00057c's test on `maximum`
// without the second fabs 752. Reading: retail keeps the definition in EBP from the entry for the 0x264, 0x1f0 and
// 0x20c sites and re-derives it at the 15 expanded 0xf78e0 sites; only an auto-expanded 0xf78e0 keeps those lookups
// apart from an entry definition, which this file's /Ob1 does not allow, so the rest is blocked by the file's flags.
// Body unchanged.
// w6a r1330 (fast with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH; control 751 at 2974 B, 750/764 insns; body
// unchanged): the 118 form of M3 lane 14 r126 (`(flags & 4) || (flags & 8)` at 0xe000583) sits on that lane's HELD
// lead (no /Ob1, 0xf78e0 expanded at 15 sites, plain 0xf78b0 body, dot3f/cross3f, explicit zero arms), all marked
// diagnostic or match-only, so none of it is kept; its plain pieces on today's body: the positive `if (object_flags &
// 0xc) { result = ... }` for 0xe000583 and for 0xf000584 (`if (unknown34f > 0)`) 751 each (same code), those two
// with an `else result = 0.0f` arm 751 (the zero folds into the initialiser).
// Score map: the fast score is positional, so the first drift (+0xf `xorps xmm4` against retail's xmm2, then the
// entry definition load into EBP, 5 insns that ours lacks) shifts the rest; of 106 aligned blocks, 69 are replaces,
// mostly [esp+0x28] against [esp+0x2c] (retail pushes EBP) and the limit staged through a stack temporary, 19 are the
// four-insn definition lookups ours re-derives where retail reads [ebp+0x264/0x1f0/0x20c], 18 inserts are retail's
// rezeroing and call tails. All three need the entry definition kept apart from the 15 expanded 0xf78e0 sites, which
// only the file's /Ob1 stops.
// M3 lane GB r82 (13 valid compiled untried fast trials with 0xf78b0, 0xf78e0, 0xf8070, 0x24590, 0xf5d70, 0xe6fe0,
// 0xd1210 and 0x11d580 all MATCH throughout; control 751 at 2974/2974 B, +0xf, 750/764 insns, al=243, mk=106; body
// unchanged): on the 751 base under /Ob1: `((vehicle->object_flags & 0xc) != 0) == false` and positive `!= false` at
// 0xe000583 751 each (folds without `setne cl; test cl, cl`); direct byte mask `(vehicle->flags348 & 0x20)` at
// 0x4000580 752 (2974 B); `if/else` for `velocity` and `speed` in 0xb000597 751; `MAX(0.0f, MIN(1.0f, blend))` in
// 0xb000597 757 (2977 B); nested `if (name == 0xc0005a5) { if (0.0f >= ...) ... }` 751; `speed_ratio` local in
// 0x14000599 751; positive `reverse` (`speed < 0 ? -speed : 0`, no second `fabs`) in 0xe00057c 784 (2941 B); `if
// (turning > result)` in 0x1300057e 751; `forward_speed` `if` in 0xd00057b 753 (2974 B); `vehicle->unknown34f == 0` in
// 0xf000584 751; final clamp as `MAX(0.0f, MIN(1.0f, result))` 759 (2981 B) and `MIN(1.0f, MAX(0.0f, result))` 768
// (2946 B). Still BLOCKED by the file's `/Ob1` preventing `0xf78e0` auto-inlining at the 15 limit sites while keeping
// the entry definition in EBP.
// M3 lane 5 r301 (reduced-image screen with 0xf78e0, 0xf78b0, 0xf8070 and 0x24590, all MATCH each run; control 751):
// the tag table local declared ahead of the vehicle 753 (2974 B); the redundant `forced = false;` in the 0xc0005a5 zero
// arm dropped 760 (2978 B); that arm and the `forced = true` path as an if/else 760 (2978 B); `forced = true` set ahead
// of the 0xc0005a5 test and cleared in its arm 754 (2975 B); the 0x1f0 kind read once into a named `short` for both
// tests 751 (same code). Body unchanged.
// @retail 0xf6d10
bool __stdcall function_f6d10(long vehicle_index, long name, real *value, bool *active)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_tag_instance *tags = g_4e3b44;
	bool forced = false;
	real result = 0.0f;

	switch (name)
	{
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
	case 0x4000580:
		if (function_f5d70(vehicle_index) || (vehicle->control_flags & 2) ||
			TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit5))
		{
			result = 1.0f;
		}
		break;
	case 0x5000596:
		result = vehicle->unknown370;
		break;
	case 0x6000595:
		result = vehicle->unknown374;
		break;
	case 0x800061e:
		if (unit_action_active(vehicle_index, 0x32))
		{
			result = 1.0f;
		}
		break;
	case 0x900000e:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			(real)fabs(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x204) * 0.017453292f));
		break;
	case 0xa00000f:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			(real)fabs(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x208) * 0.017453292f));
		break;
	case 0xa00001a:
		result = function_f78b0((real)fabs(vehicle->turn), (real)fabs(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x22c)));
		break;
	case 0xa000598:
		result = function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(tags[vehicle->definition_index & 0xffff].bytes));
		break;
	case 0xb00001b:
		result = function_f78b0((real)fabs(vehicle->turn), (real)fabs(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x230)));
		break;
	case 0xb000587:
		result = function_f78b0((real)fabs(vehicle->linear_velocity.k * vehicle->up.k +
			vehicle->linear_velocity.j * vehicle->up.j + vehicle->up.i * vehicle->linear_velocity.i),
			function_f78e0(vehicle_index, 2));
		break;
	case 0xb000713:
		if (vehicle->gear == (char)0xfe || vehicle->gear == NONE)
		{
			break;
		}
		result = function_f78b0((real)fabs(vehicle->turn),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x22c), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x230)));
		result = (result + function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(tags[vehicle->definition_index & 0xffff].bytes))) * 0.5f;
		break;
	case 0xc000582:
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
		break;
	case 0xb000597:
	case 0xc0005a5:
		if (*(short *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f0) == 1 || *(short *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f0) == 0)
		{
			result = function_f78b0(vehicle->unknown378, VEHICLE_MAX_ANGULAR_VELOCITY(tags[vehicle->definition_index & 0xffff].bytes));
		}
		else
		{
			vector3f const *velocity = function_f8070(7, (word *)&vehicle->flags348) ?
				&vehicle->unknown3f0 : &vehicle->linear_velocity;
			real speed = function_f8070(7, (word *)&vehicle->flags348) ? vehicle->unknown3dc : vehicle->speed;
			real moving = function_f78b0((real)fabs(vehicle->forward.k * velocity->k + vehicle->forward.j * velocity->j +
				vehicle->forward.i * velocity->i), function_f78e0(vehicle_index, 2));
			real driven = function_f78b0((real)fabs(speed), function_f78e0(vehicle_index, 0));
			real blend = PIN((vehicle->unknown34c * 0.2f + 1.0f) * 0.5f, 0.0f, 1.0f);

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
	case 0xd00057b:
		result = function_f78b0(0.0f > vehicle->speed ? 0.0f : vehicle->speed, function_f78e0(vehicle_index, 0));
		break;
	case 0xd00057f:
		result = function_f78b0((real)fabs(vehicle->steering_angle),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x204) * 0.017453292f, *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x208) * 0.017453292f));
		break;
	case 0xd000586:
	{
		vector3f left;

		left.i = vehicle->forward.k * vehicle->up.j - vehicle->forward.j * vehicle->up.k;
		left.j = vehicle->forward.i * vehicle->up.k - vehicle->up.i * vehicle->forward.k;
		left.k = vehicle->up.i * vehicle->forward.j - vehicle->forward.i * vehicle->up.j;
		result = function_f78b0((real)fabs(left.k * vehicle->linear_velocity.k + left.j * vehicle->linear_velocity.j +
			left.i * vehicle->linear_velocity.i), function_f78e0(vehicle_index, 2));
		break;
	}
	case 0xd00059a:
		result = vehicle->unknown3fc;
		break;
	case 0xe00057a:
		result = function_f78b0((real)fabs(vehicle->speed),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
		break;
	case 0xe00057c:
	{
		real reverse = vehicle->speed > 0.0f ? 0.0f : vehicle->speed;
		real maximum = (real)fabs(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8));

		if ((real)fabs(maximum) > 0.001f)
		{
			result = (real)fabs(reverse) / maximum;
		}
		break;
	}
	case 0xe00057d:
		result = function_f78b0((real)fabs(vehicle->turn),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x22c), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x230)));
		break;
	case 0xe000583:
		if (!(vehicle->object_flags & 0xc))
		{
			break;
		}
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
		break;
	case 0xf000584:
		if (!(vehicle->unknown34f > 0))
		{
			break;
		}
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
		break;
	case 0x10000585:
		result = function_f78b0((real)fabs(vehicle->forward.k * vehicle->linear_velocity.k +
			vehicle->forward.j * vehicle->linear_velocity.j + vehicle->linear_velocity.i * vehicle->forward.i),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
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
	case 0x1300057e:
	{
		real driven = function_f78b0((real)fabs(vehicle->speed),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f4), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x1f8)));
		real turning = function_f78b0((real)fabs(vehicle->turn),
			vehicle_larger(*(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x22c), *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x230)));

		result = driven > turning ? driven : turning;
		break;
	}
	case 0x13000588:
		result = function_f78b0(vehicle->unknown368, *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x20c));
		break;
	case 0x1300058a:
		result = function_f78b0((real)fabs(vehicle->speed - vehicle->steering_angle), function_f78e0(vehicle_index, 2));
		break;
	case 0x14000589:
		result = function_f78b0(vehicle->unknown36c, *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x20c));
		break;
	case 0x1400058b:
		result = function_f78b0((real)fabs(vehicle->steering_angle + vehicle->speed), function_f78e0(vehicle_index, 2));
		break;
	case 0x1700058e:
	case 0x1800058c:
	case 0x1800058f:
	case 0x1900058d:
		result = function_f78b0(vehicle->unknown360, *(real *)(tags[vehicle->definition_index & 0xffff].bytes + 0x20c));
		break;
	case 0x14000599:
		result = function_f78b0(magnitude3d(&vehicle->linear_velocity), function_f78e0(vehicle_index, 0));
		result = function_f78b0(result * vehicle->unknown374 - 0.15f, 0.15f);
		break;
	case 0x17000592:
	case 0x18000590:
	case 0x18000593:
	case 0x19000591:
		result = function_f78b0((real)fabs(vehicle->speed), function_f78e0(vehicle_index, 2));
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
bool __stdcall function_f8070(long bit, word const *flags)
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
matrix3x3 *function_142eb0(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
extern real g_5476c8;

/* transposes a rotation in place */
PRIVATE inline void vehicle_transpose(matrix3x3 *matrix)
{
	real temp;

	temp = matrix->forward.j;
	matrix->forward.j = matrix->left.i;
	matrix->left.i = temp;
	temp = matrix->forward.k;
	matrix->forward.k = matrix->up.i;
	matrix->up.i = temp;
	temp = matrix->left.k;
	matrix->left.k = matrix->up.j;
	matrix->up.j = temp;
}

/* the physics of type 5 vehicles (the flying ones): a flip the controls
   start, thrust toward the speed along the facing (faster diving, with
   boost), strafing, lift against gravity, and a torque that turns the
   vehicle toward its facing, pitched and banked into its turns */
// score 948 (was 959): earlier 978, 1052, 1087, 1095; spin magnitude now uses existing length_sq3f(&vehicle->angular_velocity) (matching all 11 x87 spin instructions byte-for-byte); frame 0xfc versus 0xd8, index/offset and vector/rotation homes remain.
// M3 lane 12 r195 (fast; a frame trace of the stack packing): ours has four 36-byte slots (desired alone,
// current+rotation copy, inertia+facing, flipped alone), retail three; desired is live from entry because its address
// comes back from 0x142eb0 and goes on to 0x141f60. The first product into its own matrix 1031 (desired/inertia and
// facing/current/rotation copy then share as retail), the tail's matrices in a block as well 1031; the product and
// the quaternion conversion as two statements (the product matrix passed to 0x141f60 directly) 1125 at frame 0xdc
// with retail's three matrix slots (flipped and the product share), one 4-byte cell over; that matrix declared with
// the others or in its own block 1125. Lead: the two-statement form, then one 4-byte cell.
// M3 lane 15 r138 (H2M_FAST; frame map of retail by slot: 0x60 holds the flip output's facing, then the current
// orientation, then the copied rotation; 0x2c the desired orientation, then the inertia product; 0xb4 the flipped
// orientation, then the first 0x142eb0 product, whose third argument is not the desired matrix as ours passes; the
// quaternion shares the angular velocity's 0x84; retail's rounding result shares the general float temporary at 0):
// the first product into a new `difference` matrix declared at its call 1031 (5046 B); into `flipped` (dead by then)
// 1009 (5062 B, frame 0xdc, register-masked aligned diff 510 lines against 523); that with a `bool` boosting flag
// 1095; the `difference` form with it 1101; `difference` declared with the top matrices 1031 (frame 0xfc). Lead: the
// product's third matrix is what packs the frame to 0xdc; ours still keeps the rounding helper's asm result in its own
// cell (0x2c) and an unused lowest cell.
// MiniMax G (11-20): no new form, no lower score (978): the frame is 0xfc against retail's 0xd8, so the prologues differ first, and the index/offset and vector/rotation homes after it are still not retail's; no form of the body I tried moves them.
// MiniMax S (11-20): no new form, no lower score (978): the frame is 0xfc where retail has 0xd8, and this build pushes EDI where retail does not (retail indexes with ESI and EDI straight from [esp + 0xe8]).
// MiniMax I (11-20): no new form, no lower score (978): the frame is 0xfc against retail's 0xd8, so the prologues differ first, and the index/offset and vector/rotation homes after it are still not retail's; I found no form of the body that moves them.
// V1A: statement-by-statement walk against all of retail's 1180 instructions found no logic difference (fields,
// conditions, constants, callees, argument orders, clamp and bank cases all agree). Two source shapes that retail
// shows and ours lacks, both measured by opcode alignment with offsets and registers ignored (0.757 -> 0.793):
// (1) the lift block (0xf5051-0xf5135) is repeated expansions: max(|speed|, max(|turn|, horizontal)) written as
// nested `a > b ? a : b` with |x| re-read from the vehicle at each use, then MIN(MAX(0.0f, fastest - g_4678c8),
// g_4678c4) (not PIN) - this reproduces retail's block instruction for instruction but costs 1185 / 5189 bytes
// (the baseline is 26 instructions short there and the rest evens out), 1189 / 5170 with (2) below as well; (2) the
// acceleration reversal (0xf4cb0-0xf4cf5) is a real 3-pass loop (acceleration's sign into a byte first, target's
// into a dword, counter 0..0xc step 4), ours unrolls it; a do/while recovers it: 1112 (5088 bytes), with a bool for
// the acceleration sign 1129, operands swapped 1134. NOT kept: score rises while the frame stays 0xf8. Tried:
// bool boosting (retail's flag is a byte at 0x63) 1141, frame 0xfc; sin/cos of the definition field read twice
// (retail reloads it) no change.
// Frame 0xf8 versus 0xd8; index/offset and vector/rotation homes remain.
// Pitch magnitude 1375; scalar control magnitudes with original steering fabs and
// desired-up add-scaled 1166; the flip-output matrix workspace 1181 (frame 0xdc).
// Repeated compound argument: controls/normalization/all magnitudes/target scales
// 1142/1142/1163/1162; force/brake/up/all vector forms 1142/1142/1108/1124 restored.
// Three-use steering ratio 1168; fraction with separate magnitude assignment 1163,
// a three-point incremental gain rejected. Keep original steering fabs and matrix homes.
// DL196: current-output/state-workspace/normalization subsets
// 1184/1165/1177/1198/1193/1177/1222. Original sum interactions
// 1135/1165/1135/1182/1167/1186/1166/1198 had a one-use input alias; restored.
// Desired output 1134, also 1134 with original names (kept); clean sum interactions
// 1135/1165/1135/1182/1166/1186/1166. Facing/flip scopes and normalizer/vector
// interactions 1166/1166/1166/1177/1177/1177/1135/1166, all restored.
// Desired with sum/normalizer/both/shared crosses 1129/1145/1135/1129; the five-point
// sum additions are rejected. Keep only the consumed desired-matrix output.
// J225: relative product in flip workspace 1179; current in facing workspace 1147; both early workspaces
// 1179; state rotation in facing workspace 1148; all rotation workspaces 1179; inertia in consumed matrix
// workspace 1197; all workspaces with flip output 1192; all workspaces with in-place output 1197; shared
// quaternion-axis setter 1134; shared torque setter 1135. Original body restored.
// P252: Full-width flip/boost/side-flip truth subsets 1/2/4/3/5/6/7: 1129/1126/1134/1175/1129/1125/1164; all
// native byte truths 1134. Only full-width boost truth kept at plain 1126, 5043/5094 bytes, frame 0xf8. The
// one-point side-flip addition and five-point flip-only form restored.
// P255: Angular-output/quaternion-conversion/late-force lifetime subsets 1-7 all 1126;
// consistent vector-role names 1126. Frame 0xf8 and index/vector/rotation homes remain; restored.
// F323: Frame 0xf8 versus 0xd8 and index/rotation homes remain. Sequential target reuse is plain-confirmed at 5056/5094 bytes.
// Target/drift, target/strafe, acceleration, target+drift+strafe, drift+acceleration,
// strafe+acceleration, all, all+rotation reuse 1130/1117/1127/1145/1130/1117/1145/1145.
// Naming only 1126; target/strafe reuse with original names 1117 (plain). Keep only that reuse.
// DH291: Library-copy current/desired/state rotations, seven subsets, and complete fallback
// transfers 1117 each. Complete predicted velocity in the existing target workspace with native
// component limiting 1107, plain-confirmed at 5077/5094 bytes; frame 0xf8, limiter unrolling and
// rotation/index homes remain.
// DH294: Quaternion axis before magnitude via memcpy/setter, original/shared scale and either
// outcome order: 1101/1095/1101/1095/1101/1095/1101/1095. Keep the existing setter and original
// scaling/test order, plain 1095 at 5072/5094 bytes; frame 0xf8, index/rotation homes remain.
// N322: Weighted bank-axis/driver-tilt/angular-target producer subsets 1/2/4/3/5/6/7:
// 1103/1087/1105/1114/1108/1087/1100; all with full torque scale 1100. Keep only
// the shared driver-tilt weighting, plain 1087 at retail length; frame 0xf8 versus 0xd8 remains.
// M316: On pre-magnitude axis graph: sequential facing/current, current/state and desired/tensor matrix ownership subsets 1/2/4/3/5/6/7, all with consumed flip output 1119/1095/1170/1119/1165/1170/1170/1169.
// Reuse reaches frame 0xd4 rather than retail 0xd8; entry index/offset and matrix/vector homes remain. Original executable body restored.
// AC491: Complete translation/orientation/spin phase scopes, masks 1/2/4/3/5/6/7, then all with
// coherent matrix identities: 1087/1087/1087/1087/1087/1087/1087/1087. Original complete body and
// producers restored; native frame and homes remain.
// AC494: Actual pool root/reused vehicle slot/flip-tick product, masks 1/2/4/3/5/6/7,
// then all with a named rounded threshold: 1128/1087/1087/1128/1128/1087/1128/1128. Frame 0xf8 persists;
// root ownership grows to 5104/5094 bytes. Original complete body and observations restored.
// NOT kept: root snapshot omits the later native reload; the threshold copy is one-use.
// P283: Existing complete quaternion converter, with desired normalization,
// torque rotation/scale and sequential current/state ownership subsets:
// 1203/1316/1203/1295/1203/1316/1203/1295. Converter stays called rather than
// expanding as retail does; all regress and shorten below retail. Original full body,
// matrices, axis/angle production and math providers restored; frame/index homes remain.
// AC499: Existing current-axis/desired-input/paired-target setters, seven subsets then
// complete force setter: 1211/1154/1109/1225/1157/1094/1220/1225. No native frame recovery; all
// original producers, matrix/vector ownership, observations and full body restored.
// B385: Existing current/state transpose and staged-cross boundaries, subsets 1/2/4/3/5/6/7,
// 1112/1112/1087/1112/1112/1112/1112; both transpose returns consumed 1112.
// Original complete body restored; frame, handle/offset and vector/matrix homes remain.
// M333: Actual up-length/inverse, bank-axis and quaternion-axis lexical identities,
// seven subsets, then independent component/point ordinals: 1087 each. Frame 0xf8
// remains; original full body restored, with native index and matrix/vector homes unresolved.
// F352: Existing axis inline/called normalizers and magnitude provider 1054/1143/1087;
// desired-up inline/called normalizers 1148/1251; paired inline/inline,
// inline/called, called/inline 1132/1236/1213. NOT kept: 1054 grows to
// 5120/5094 bytes and changes sum grouping; no provider form matches. Called desired-up
// alone or with inline axis gives frame 0xf4, others 0xf8, versus 0xd8. All restored.
// P291: Sequential facing/current, current/state and desired/tensor ownership on the
// weighted-driver graph, seven subsets then consumed flip output:
// 1090/1087/1140/1090/1140/1140/1140/1205. Sharing reaches frame 0xd4 rather
// than native 0xd8; original complete body restored at frame 0xf8 and retail length.
// Y566: Complete lift maximum with native repeated magnitudes: nested macro/ternary,
// inner maximum retained, wide flip, repeated horizontal root, facing/current reuse,
// wide flip with separate point ordinal, both lifetime interactions:
// 1185/1185/1118/1271/1217/1132/1271/1202. All regress and grow beyond 5094 bytes;
// original complete body restored. Native frame and handle/matrix homes remain.
// J245: Existing bank/scaled-angular/force producers after driver weighting,
// subsets 1/2/4/3/5/6/7, then all three cached up inputs with original magnitude tree: 1114/1069/1109/1100/1114/1109/1100/1087.
// NOT kept: 1069 grows to 5104/5094 bytes; other producers regress and cached up inputs tie 1087. Every frame stays 0xf8 versus 0xd8; all original producers restored.
// P300: First/final tensor and quaternion return graphs 1/2/4/3/5/6/7/15:
// 1090/1124/1035/1124/1079/1117/1117/1117. NOT kept: 1035/1079 shorten to
// 5075/5062 versus 5094 and grow frame to 0x104 versus 0xd8. All original bodies
// and workspaces restored; frame, handle/offset and matrix/vector homes remain.
// M350: Plain wind/forward-target/lateral-velocity component loops, subsets
// 1..7: 2767/2759/2759/2726/2726/2742/2682, frame 0xfc and 6443-6518 bytes.
// Native final point cursor 1087. Original body restored; frame/index homes remain.
// J253: Coordinated quaternion/multiply/velocity/step inline/forced contracts
// 1094/1599/1127/2743/1127/1378/1087/3412. No native frame/extent recovery;
// forced multiply and velocity forms lose matched controls; all contracts/body restored.
// F376: Existing drift/side dot and spin-squared-length boundaries, subsets 1/2/4/3/5/6/7,
// then complete projection dot: 1086/1087/1087/1086/1087/1087/1087/1087. NOT kept: one-point
// lead grows to 5104/5094; frame stays 0xf8/0xd8. Original complete body and helpers restored.
// F381: Reverse limiter while/do, own int/short/word/byte ordinals, real cursor
// and named signs: 1087/1112/1087/1113/1113/1113/1107/1105. NOT kept:
// ties/regressions; do recovers the 0xc bound but frame stays 0xf8 versus 0xd8.
// Original complete limiter/body restored; index and matrix/vector homes remain.
// F387: Complemented flip/boost/side-flip predicates, masks 1/2/4/3/5/6/7,
// 1159/1089/1087/1161/1159/1089/1161; native boost byte on weighted-driver graph 1141.
// NOT kept: ties/regressions; frame/index/rotation homes remain. Original full body restored.
// B445: Discarded query-output workspace reused by drift/side-input/both-axis producer
// subsets, then late angular acceleration: 1087/1087/1096/1107/1085/1064/1066/1066. NOT kept: unsupported combined workspace
// ownership; 1064 is 5104 bytes, 1066 is 5107, with frame still 0xf8. Whole body restored.
// B447: Complete orientation/tensor/torque/spin boundary, state/torque pointer
// and reference contracts: forced inline 1087/1087/1087/1087; ordinary inline
// 3746/3746/3746/3746. NOT kept: forced forms retain frame 0xf8; ordinary
// providers stay called, frame 0x94. Original complete body restored; native
// frame 0xd8, handle/offset and matrix/vector ownership remain.
// P334: Native backward/short-angle/target component-transform contracts,
// seven subsets then complete mass-force producer: 1040/1172/1161/1143/1153/1253/1230/1285. NOT kept: backward
// alone reaches 1040 but shortens to 5088/5094, frame 0xf0/0xd8; other forms regress. Original body restored.
// P336: Float CRT boundaries at pitch atan/root, horizontal root, driver/bank trig,
// rotation atan/root and desired-up root: 1064/1064/1087/1097/1097/1087/1087/1087.
// NOT kept: pitch gains grow to 5104/5094; frame stays 0xf8. Original full body restored.
// P341: Bounded scalar branch-results at lift numerator, paired unit clamps and paired spin-step limits,
// seven subsets then vertical attenuation: 1097/1087/1087/1097/1097/1087/1097/1097. NOT kept: native
// frame 0xd8 and handle/matrix homes are not recovered; original full expression graph, matrices and
// body restored.
// M393: Complete normalization length/inverse, paired trig and angular rate/inverse-step double receivers, subsets 1/2/4/3/5/6/7 then immutable all:
// 1118/1166/1166/1196/1152/1114/1143/1143. NOT kept: nonexact precision receivers; native frame, handle/offset and matrix/vector homes remain.
// Original complete body restored.
// B447: Complete orientation/tensor/torque/spin boundary, state/torque pointer
// and reference contracts: forced inline 1087/1087/1087/1087; ordinary inline
// 3746/3746/3746/3746. NOT kept: forced forms retain frame 0xf8; ordinary
// providers stay called, frame 0x94. Original complete body restored; native
// frame 0xd8, handle/offset and matrix/vector ownership remain.
// Permuter, 30 minutes (11-06): 1036 from 1087, only with function_f1380's two vector arguments swapped (a behaviour
// change), a cast on function_f44a0's state argument and a temporary for g_51e9c4->unknown0. Not kept.
// Round 68 (lane 13), fast checks, at 1087. Frame map (push-balanced slot tracking): retail packs its matrices
// into three homes, desired+inertia at 0x2c, facing+current+the state rotation copy at 0x60, flipped+the first
// 0x142eb0 product at 0xb4 (retail passes that call a third matrix rather than desired), and lays every home out
// by reference density (references per byte, densest nearest ESP; names and declaration order move nothing).
// Tried: current in its own block 1087, declared at the top 1087, facing/current renamed 1087 (identical code);
// memset of current (diagnostic) 1153; the first product into a separate `difference` matrix 1124 (frame 0xf8),
// into `flipped` (reuse, diagnostic) 1124 at frame 0xd4; `difference` renamed / declared first 1124/1124;
// `difference` in a block around the 0x141f60(0x142eb0) call 1124 at frame 0xd4, 5059 bytes (retail's three
// matrix homes; the shorter length is only disp8 encodings); on it, acceleration/velocity renamed 1124, the
// reversal sum and the strafe target as their own block locals 1124 (identical). LEAD (not kept, positional
// rise): that block plus `bool boosting` (retail's byte at [esp+0x63]) 1125: frame 0xd8 exactly, the three
// matrices at retail's offsets, first difference +0x2 -> +0x19; with the quaternion axis as an aggregate copy of
// its first three reals (retail's integer copy) 1128 (velocity then gets retail's home and reference count).
// Left on the lead: the vector order (retail velocity, acceleration, target+drift, facing, angular velocity +
// strafe acceleration + rotation, strafe velocity; ours groups drift with the strafe velocity) and the vehicle
// index in EDI (retail ESI).
// P386: Manual-first / forward-limit / reverse-limit throttle results, seven subsets then full conditional:
// 1087/1087/1087/1087/1087/1087/1087/1087. NOT kept: all tie 1087 with frame 0xf8; no native-frame gain.
// Native frame 0xd8 and handle/matrix homes remain; original complete body restored.
// P396: Complete lateral-flip outcome producers, false-default/complete/nested/failure-first,
// bool then long: 1064/1087/1101/1086/1098/1097/1101/1070. NOT kept: tested flags do not match; 1064/1070 grow
// to 5104/5094 bytes and the one-point lead is below gate. Original whole body restored.
// T76: Complete bank result: strafe/turn seeds, nested conditional, sum default,
// nonnegative-strafe/turn first, same-sign admission and inner conditionals:
// 1097/1088/1097/1088/1087/1087/1117/1097. NOT kept: ties/regressions;
// every frame stays 0xf8 versus 0xd8. Original bank flow and full body restored.
// T78: Final spin prior-state/difference/selected-change ownership, seven subsets,
// then branch-owned differences: 1104/1076/1087/1104/1104/1076/1104/1087. NOT kept: the 1076
// forms shorten to 5088/5094 while frame stays 0xf8/0xd8; other forms tie or regress.
// Original complete feedback and body restored; handle/matrix/vector homes remain.
// Round 180 (m3 lane 4, fast, plain-confirmed 1052): kept the boost set in both arms of an if/else (retail stores
// 1.0 in the else arm) 1069, and the reverse throttle as `-(speed / limit)` (retail `subss` from the zero
// register; `0.0f - speed / limit` became a constant divide and multiply) 1052 at 5088 bytes. Same boost as a
// ternary 1069 (identical); `-speed / limit` 1069. Not kept: the later vehicle_index uses through a pointer to
// the parameter 1088 (still EDI; retail re-reads [esp+0xec] after f44a0); `(void)&vehicle_index` 1087 (same code);
// the reversal loop as a ternary store (retail stores every pass) 1133, still unrolled; `speed` computed after the
// velocity correction (retail reads +0x354 after 0xba1d0) 1086, with the if/else boost 1068 (a moved declaration);
// `dive *` first or `(g_4678d8 * 1.6976527f)` grouped 1069/1073; bool boosting with the if/else 1114; the round-68
// frame lead (`difference` block + bool boosting) on the if/else 1093. On 1052: the strafe fraction as
// `-(strafe / maximum)` 1063 (its arm is then retail's, masked aligned 744 -> 742, but 5072 bytes); with the lift
// block as retail's macro expansions, `MAX(|speed|, MAX(|turn|, horizontal))` and `MIN(MAX(0.0f, fastest -
// g_4678c8), g_4678c4)`, 1142 (5172 bytes, masked 730); that plus the frame lead 1120 (5155 bytes, aligned 834 ->
// 767, masked 764 -> 720: the best structure, LEAD); without the lift 1138 (5043). Left on the lead: the unrolled
// reversal loop (+12 instructions; retail keeps a 3-pass byte-offset loop), the vehicle index in EDI for the
// whole body, and the rotation/torque tail's homes.
// Round 184 (m3 lane 4, fast): kept the quaternion's axis copied as one aggregate, `axis = rotation.vector;` (a vector
// member added to quaternionf; retail copies i/j/k with three integer moves) 1052 -> 990 at 5094/5094 bytes (aligned 810
// -> 728, register-masked 464 -> 415). On 990: target as `vector3f_scale(&vehicle->forward, vehicle->speed * boost *
// climb, &target)` (before the copy 1079; the speed product then follows 0xba1d0 as in retail, but ours multiplies
// `movaps; mulss [forward]`, retail loads forward first) 1074 (aligned 706, masked 407); every hand-written magnitude
// as vehicle_magnitude() (before the copy) 1085; the lift as `MAX(vehicle_magnitude(speed), MAX(vehicle_magnitude(turn),
// horizontal))` and `MIN(MAX(0.0f, fastest - g_4678c8), g_4678c4)` 1124 (5155 bytes); the strafe target and strafe
// velocity through vector3f_scale 1061 (5075 bytes, masked 394), the force through it 1061 (5075, masked 395), both
// 1061 (masked 393); both brakes through vector3f_add_scaled 990 (same code). Re-measured on 990: the `difference`
// block 1030 (5046 bytes), bool boosting 1089, both 1134 (frame 0xd8). Left: the vehicle index (retail ESI until
// 0xf44a0, then stack reloads; ours EDI to 0xf4250), the unrolled reversal loop (only a short/byte counter or a
// do/while keeps it a loop in a compile-only screen), the frame and the SSE homes.
// Round 154 (m3 lane 8, fast): kept the spin tail's else-arm selection as a clamp, `change = step; if (spin - u >
// change) change = spin - u;` (the `fastest` idiom above; retail computes spin - u before the negated step and keeps
// the change in the step's register, so both arms cross-jump into one `movaps`) 990 -> 978 (aligned 728 -> 723, masked
// 283 -> 280; left there: the zero register, xmm3 against xmm4); with `step = MAX-style; change = 0.0f - step;` first
// 978 (same code). Not kept: the reversal test's operands swapped on the for loop 990 (the compares swap, still
// unrolled); the negation inside the selection, `spin - u > 0.0f - step ? spin - u : 0.0f - step`, 994 (the change then
// takes the difference's register); on 978: the then arm as a clamp too 1014 (5078 bytes); the bank's `else if (0.0f >
// turn_bank)` as `else if (turn_bank >= 0.0f)` with the max arm first 978 (masked 276: retail's `comiss turn, 0; jb`
// shape, which sends a NaN turn to the sum); the sine after the bank cross product 978 (same code); the climb chain as
// `PIN(...) * g_4678d8 * dive` 978 (same code: VC multiplies by the global first either way, retail by dive); the
// strafe combine through vector3f_add_scaled (by `0.0f - along`) and vector3f_add 1039; the torque rows unscaled then
// vector3f_scale(&torque, torque_scale, &torque) (0xf2360's idiom: retail sums the three rows before loading the scale)
// 1035 (aligned 675), with the scale passed straight to it 1019 at 5096 bytes (aligned 676, masked 274, 1179/1179
// instructions: a lead once the earlier homes line up); the angular target through vector3f_scale and
// scaled_difference3f 1042. Re-measured on 978: `-(strafe / strafe_maximum)` 1053 (5075 bytes, masked 270).
// Lead: selections not yet screened for the clamp idiom of the spin tail: the side brake and the lift maxima.
// Round 425: lateral brake limit-seeded/complete/upper-first/lower-first
// 1037/978/1036/979; complete magnitude 978; sign admission/signed result 978/1039;
// existing clamp 978. NOT kept: no eligible native-frame/extent gain;
// original whole body restored. Current frame 0xfc versus native 0xd8.
// P441: Signed-slip deadband complete arms / biased accumulator / result accumulator / bound default, each original/complete outer result: 1036/988/978/1061/978/1061/1036/1044.
// NOT kept: No gain; native 0xd8 frame and handle/matrix/vector homes remain. Original complete body restored.
// P445: Existing wind difference, drift-length result, lift admission, driver-control receiver,
// complete parallel angular-error parts, driver-bit result, full flip-time admission and readonly definition receiver:
// 1035/1039/978/978/978/978/978/978. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P447: Successor saturation clamp/complete arms/predecessor/direct publication; exhaustive pitch sign; shortest-rotation/banking/reversal admissions:
// 978/978/1143/1140/978/978/978/1039. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P461: Shared desired-up degeneracy outcome bool/char/signed-char/byte/short/word/long/dword:
// 1059 each, 5075/5094 bytes, frame 0xfc. NOT kept: no native frame or exact
// decision/publication repair; original normalization, fallbacks and full body restored.
// P489: Plain component loops at desired-up normalization, quaternion-axis normalization, short-angle axis
// negation, backward direction, angular acceleration, mass-force scaling, drift braking and bank rotation:
// 2128/2130/2130/2109/2114/2601/2128/2595. NOT kept: All regress; frames remain 0xfc or grow to 0x104, and
// every length moves away from retail 5094. Original complete body, helpers, matrix ownership, all original
// arithmetic trees and calls restored. Native frame and allocation remain.
// P489: Standard inner-product pitch/horizontal/desired-up/quaternion-axis/spin square
// producers, drift/side projections, then complete graph: 1278/1017/1104/1210/1053/1060/1053/1523.
// NOT kept: no exact native frame or reduction repair; original full body, arithmetic
// association, matrix owners and shared helpers restored. Frame 0xfc versus 0xd8 remains.
// Per-use tilt-angle field at both intrinsics, as native loads it: 978 (tie); restored.
// P498: Complete nine tensor-product parts and three unscaled impulse sums, mutable/immutable immediate/phased; every original math tree and query stays fixed. Native frame 0xd8 and handle/matrix homes remain.
// Scores 978/978/978/978/978/978/978/978. NOT kept: no eligible exact native-frame/extent repair; original complete body restored.
// P510: Actual drift/lateral-recombination/driver-forward/torque output stages, coordinate then
// vector phases: 996/978/978/1047/1035/1050/997/1006. NOT kept: all tie or regress; native frame
// and handle/matrix homes remain. Original full body and every shared helper restored.
// P518: Complete per-component reverse/preserve decisions in bool/byte/short/long:
// 978/978/978/978/978/978/978/978. NOT kept: no exact native loop/frame repair;
// original comparisons, loop domain, matrix owners and complete body restored.
// P551: Complete backward flipped-matrix/desired-forward/quaternion-axis/state-rotation
// transfers, then corresponding uninitialized object transfers: 1041/1078/1112/1107/1041/1083/1112/1107.
// NOT kept: no exact native frame/index/matrix ownership recovery; original copies restored.
// Round 178 (m3 lane 8, fast): the signed pitch term named, `real tilt = PIN(...) * dive; climb = tilt * g_4678d8 * ...`,
// 1034 (the climb multiplies then follow retail's dive-first order, the rest shifts); the flip check and the 0xf44a0 call
// in a forced-inline helper with its own index parameter (diagnostic, to give retail's short-lived index register) 1061
// (5075 bytes, the index still EDI); re-measured on 978: the first 0x142eb0 product into a block-local `difference`
// matrix 1032 (5062 bytes, frame 0xdc), with bool boosting 1142 (5046 bytes, frame 0xdc); a redundant `0 < count`
// guard around the tail's point loop (diagnostic) 981. Retail reads: index ESI only up to 0xf44a0 (then stack reloads,
// ESI becomes the forward pointer), offset EDI spilled to +0x28; the reversal loop stores every pass with the
// acceleration sign as a byte and the target sign as a dword.
// Native frame 0xd8, object-header displacement and vector/matrix homes still differ.
// shared masked dword index 1168; shared word index 1172; typed header accessor 978; conditional-initializer
// flip mode 978;
// conditional flip mode 978; default-and-assignment flip mode 978; early timer and shared index 1154; shared
// index and default-and-assignment flip mode 1168.
// NOT kept: the typed header accessor and three flip-mode result forms tie 978. Masked-index forms regress.
// Every variant retains frame 0xfc against retail 0xd8.
// Returned tensor input/result/both and scoped transform 1019/1063/1063/1063;
// with a separate relative-rotation product 1027/1056/1056/1056. NOT kept:
// every form shortens and raises the score. Frame 0xfc versus 0xd8, index
// placement and matrix homes remain.
// AC564: Angular errors staged in k, j, i order, state matrix copied before or
// after subtraction, then component or shared scaling. Vector staging 1020 each.
// Scalar staging 978/1045 before and 978/1045 after. NOT kept: no gain.
// Frame 0xfc versus 0xd8, vehicle index and matrix homes remain.
// State matrix through tensor multiplication, tensor and angular acceleration
// through torque, alone and nested, then independent relative output:
// 978/978/978/978/978/978/978/1032. NOT kept: the scoped forms tie at frame 0xfc.
// The independent output reaches 0xdc but shortens the body to 5062 bytes.
// Round 601: declare the desired matrix at its first actual producer 978; scope the desired and separate
// relative matrices to the quaternion producer 1051; scope the current, desired and separate relative matrices
// to the quaternion producer 1051; carry boosting in a byte-sized boolean through the scoped desired and
// relative matrices 1137; end the facing matrix lifetime after the final strafe consumer 978; end the facing
// matrix lifetime after strafe and scope all three orientation matrices to the quaternion producer 1051; end
// the flip-output lifetime after copying it into the selected orientation 978; scope the facing, angular query,
// relative orientation and state rotation to their actual output phases 1051. NOT kept: the scoped relative
// product reaches frame 0xdc but shortens the body by 44 bytes and raises the score. Moving the declarations
// alone leaves code generation unchanged. The index is still in EDI rather than retail ESI.
// State copy at first tensor product 978; direct state input with late whole/rowwise copy
// 979/1112; rowwise copy at original/acquired-at-product positions 1114/1114; independent
// relative with late whole/direct/rowwise state inputs 1044/1047/1083. NOT kept: separate
// relative recovers frame 0xdc but alters extent and raises the score.
// Linear velocity through bank, acceleration through force, target through strafe,
// the three paired scope forms, all three scopes, and all three with a scoped
// angular query output each score 978. The 0xfc frame and swapped index and
// displacement remain.
// M3 lane 16 r143 (fast): retail's frame packs three matrices: the facing that 0xf44a0 fills, the current orientation
// and the state's rotation copy share +0x60, the desired orientation and the inertia share +0x2c, and the flipped
// output sits alone at +0xb4 (ours: facing +0xa4 shared with the inertia, current and rotation +0x60, desired +0x30,
// flipped +0xd4). The block-scoped torque tail (rate to the torque rows in their own braces) 978 (same code: the
// packing follows lifetimes, not braces). With facing's later reads removed (diagnostic) the frame is 0xdc and the
// flipped output moves to retail's +0xb4, so the facing reads in the drift and strafe blocks keep it from sharing the
// current orientation's slot. One matrix for the facing and the current orientation (named orientation or facing),
// with or without the state rotation as well: frame 0xdc, flipped at +0xb4 as retail, 1016 (5080 bytes; a 4-byte
// hole is left at +0, the desired orientation at +0x34, the shared matrix at +0x58, the inertia on the flipped
// output); that with `bool boosting` 1108 (frame still 0xdc).
// Consumed flip buffer with memcpy, inverted selection and reused contact basis score 1017/1016/1017.
// Separate product with shared contact/current/state and memcpy 1021. Three reused matrix homes
// with flip memcpy, inverted selection, state memcpy and both memcpy calls score 1089/1088/1089/1089.
// NOT kept: the consumed flip forms reach 0xdc but shorten the body and raise every score.
// Lateral vector after query or with the matrix confined to its query 1199/1199;
// scoped lateral coordinates 1049; vector or coordinates captured at drift/strafe
// 1109/1050. Scoped relative output with the lateral vector or coordinates
// 1156/1082, frames 0xe4/0xdc. Scoped lateral vector setter 971 at 5094 bytes.
// NOT kept: the seven-point gain is below the gate, and the 0xfc frame and
// exchanged vehicle index and header displacement remain.
// M3 lane 14 r120 (fast; control 978, 1183 instructions against retail's 1179; with stack offsets masked and the code
// cut at its 15 calls 985 instructions differ, with registers masked too 500). Retail's first 0x142eb0 call passes
// the desired matrix, the current one and a third output address, [esp+0xc4], the flipped matrix's home: the product
// goes to its own matrix and the returned pointer feeds 0x141f60; the third call reuses the second's returned
// pointer for both its first argument and its output, as ours does. Retail's frame, counted from the first local:
// two scratch reals +0/+4, flipping +0xb, velocity +0xc, offset +0x18, a scratch +0x1c, acceleration +0x20, desired
// and inertia +0x2c, boosting (a byte) +0x53, target (also the drift vector and the sum) +0x54, facing / current /
// the state rotation +0x60, angular velocity / the strafe acceleration / the quaternion / the torque +0x84, the
// strafe velocity and the force +0x94, the definition +0xa0, three scalars, maximum speed +0xb0, flipped +0xb4.
// Diagnostics (reads of the facing matrix pointed at the flipped one): any facing read inside the strafe block keeps
// the frame at 0xfc (only the reads before the 0xf1380 call replaced 1048, only those after it 1039, only the brake
// arm 1049, the block after the call but the brake arm 1041), all of the block's reads replaced 0xdc (1069), the drift
// block's alone 0xfc (1051), both blocks 0xdc (1005). A compile of the file alone without LTCG shares no matrix home
// at all, so the sharing rests on what the link-time build knows of the callees. Forms: the product into a separate
// function-scope `relative` matrix 1021 (5046 B, 1179 instructions, frame 0xfc: facing, current and rotation share,
// desired and inertia share, the output alone); that matrix in its own block with the call 1032 (5062 B, frame 0xdc,
// flipped at retail's [esp+0xc4], an unused 4-byte cell left at +0 and target above facing), with `bool boosting` 1142.
// The reversal loop: ours unrolls `for (i = 0; i < 3; i++)` over the function's `long i` (79 instructions between the
// two calls against retail's 71); a bool for the acceleration sign 1035 (still unrolled), a conditional store with
// that bool 1112 (5155 B), without it 1072, with both signs named 1062, the arms the other way round 1112; a block
// `short` index 1036 (5094 B: a real three-pass loop, 70 instructions there, masked 451); `i = 0; do ... while (++i <
// 3)` 1062 (5075 B, masked 449). Together: the block matrix with the short index 1065 (masked 446), with the short
// index and the bool conditional store 1043 (5062 B, masked-stack 801, masked 420: the lead, saved as
// build/r120/lead-0xf4800-c2.diff in the m3-lane14 worktree), those with `bool boosting` 1140 / 1122 (masked 435 /
// 417). Not kept: every one of them raises the count. Left after the lead: the 4-byte cell at +0, target and facing
// the other way round, the index kept in a register past 0xf44a0 (retail reloads it from its argument home and gives
// ESI to the forward pointer), the tick store ahead of the pitch loads, and the 267 masked differences between the
// second 0xf1380 call and the first product (the lift block's repeated magnitudes among them).
// M3 lane 5 r218 (fast with 0xf44a0 at 118, 0xf1380 and 0xf42f0 MATCH; control 978, aligned 1041, registers masked 647,
// slots masked too 500). Retail reads the vehicle's speed 13 times and its turn 11 times against 11 and 7 here (the lift
// block's repeated magnitudes) and has five fewer constant loads. On today's body: the reversal loop over a block-scoped
// short index 1036 (slots masked 455); the first rotation product into a block-scoped matrix 1032 (5062 bytes, 503); the
// lift block as retail's repeated expansions (`|speed| > max ? |speed| : max` with both magnitudes re-read from the
// vehicle, then MIN(MAX(0, fastest - low), high)) 1158 (5187 bytes, 469); loop + matrix 1065 (448); loop + matrix + lift
// 1104 (5144 bytes, 423); the conditional-store loop + matrix + lift 1101 (5142 bytes, aligned 999, registers masked 676,
// slots masked 390: the closest structure measured); loop + matrix + lift with `bool boosting` 1163 (411). The combination
// does not bring the rows back in step: the lift expansion is 93 bytes longer in this build than in retail.
// Forward address at pitch, after flip query, before flip query, or at entry,
// with direct or shared target scale: 959/959, 992/992, 996/996, 1158/1158. Kept the pitch acquisition with direct target products, plain 959.
// The flip tick store and ESI address acquisition agree with retail. The 0xfc frame and entry handle order remain.
// Round 454: frame 0xfc versus 0xd8 still separates the facing and current matrix homes. Common lateral-row
// reference or pointer 1076/1076; shared dot in drift, strafe or both 1037/978/1037; strafe-only row reference
// 1039; shared lateral-brake scale-add 978; common row pointer with both dots 1076. Body restored.
// Round 629: Matrix frame and entry index/displacement still differ.
// flip copy at query 1134.
// direct flip output into desired 1061.
// early flip copy and reused flip output at multiply 1183.
// direct flip output and separate relative matrix 1112.
// shared current-basis builder 1039.
// basis builder and early flip copy 1145.
// basis builder and direct flip output 1063.
// basis builder, direct flip output and separate relative matrix 1095.
// NOT kept: early flip publication reaches 0xdc, but every form raises the score.
// Complete forward-basis initializer 1160; cross from the copied up/forward rows 1071.
// Direct transposed basis by aggregate, row setters, column stores or the spent facing buffer
// 1173 each, after desired basis 1209, with separate relative product 1214. NOT kept:
// direct assembly reaches frame 0xdc but shortens the 5094-byte body. The handle and four-byte frame gap remain.
// The 0xfc frame, entry registers and rotation homes still differ.
// One drive word with masked Boolean/shifted byte/shifted Boolean/masked byte boost
// 1083/1108/1108/1083; the same forms with the consumed flip matrix as the relative output
// 1063/1128/1128/1063. NOT kept: scores rise and matrix output forms shorten below retail length.
// Shared facing/current/state orientation with spent flip output and five forward/up/cross orders
// 1062/1041/1174/1157/1157. Cross of the copied rows 1121, scoped quaternion 1157, state memcpy 1174.
// NOT kept: the frame reaches 0xdc, but the handle and displacement stay exchanged and the body shortens.
// Lateral input with force 1054, lateral output with torque 959, linear velocity with rotation axis 970.
// Input/output, input/axis, output/axis and all three shared 1068/1054/970/1055.
// All three with a scoped relative matrix 1145. NOT kept: the frame drops to 0xdc and the body shortens to 5043 bytes. The other forms keep frame 0xfc.
// Independent transpose values 959, stage three 1032, stage six 1032, stage the two forward coefficients 969,
// up pairs first 971, reciprocal-side reads first 971, forced inline 959, and forced inline with six staged 1032.
// NOT kept: every form leaves frame 0xfc versus 0xd8 and ties or raises the score.
// The 0xfc frame, index and header displacement still differ. Select the computed flip or ordinary basis
// by address: conditional 1260, assigned in the two arms 1260, ordinary default 1259, late ordinary assignment 1244.
// Independent scoped relative output with library flip copy, state copy or both 1129 each. Relative output
// at the transpose with the library flip copy 1031. NOT kept: frame 0xf4 for the selected-address forms,
// 0xdc for the scoped result and 0xfc for the transpose declaration. Every form shortens and raises the score.
// Pitch vertical read through the vehicle 1031, all three pitch inputs through the vehicle
// 978, including the forward receiver established afterwards 978. Named horizontal root
// through the receiver or vehicle 959/978, root and pitch before the receiver 978,
// named squared input through the receiver or vehicle 959/978. NOT kept: the pitch
// forms tie or raise the score without recovering the 0xd8 frame or entry registers.
// The 0xfc matrix frame and the vehicle handle and stride registers still differ.
// current basis at multiply 1179, late current with separate relative matrix 1217.
// current and relative scope 1217, late basis with reused rotation output 1209.
// early transpose with separate relative matrix 1139, early transpose with reused rotation output 1085.
// scoped basis with named rounded delay 1218, early transpose with named scaled delay 1139.
// NOT kept: The current-basis forms reach frame 0xdc, leaving a four-byte gap to retail. All shorten the body and raise the score. Early transpose with reused output is the closest of these forms at 1085 and 5046 bytes.
// Frame 0xfc versus 0xd8 persists. Transpose after current basis, desired
// selection, driver tilt or bank with in-place product 1052/1086/1051/1041.
// With separate scoped relative product 1139/1173/1155/1073. NOT kept:
// the separate product reaches 0xdc but shortens the body and raises the score.
// With independent relative output and Boolean boost, round delay before lookup 1206,
// scale delay before lookup 1144, stage scale and rounding before lookup 1206,
// rounded value at the test 1126, signed tick rate before lookup 1126, signed tick rate
// and rounded delay before lookup 1206, elapsed byte 1196, elapsed byte and early delay
// 1206. NOT kept: the 0xdc frame falls four bytes short of the required reduction,
// the vehicle index and displacement still differ and every form shortens the body.
// The 0xfc matrix frame and the vehicle handle and stride registers still differ.
// current basis at multiply 1179, late current with separate relative matrix 1217.
// current and relative scope 1217, late basis with reused rotation output 1209.
// early transpose with separate relative matrix 1139, early transpose with reused rotation output 1085.
// scoped basis with named rounded delay 1218, early transpose with named scaled delay 1139.
// NOT kept: The current-basis forms reach frame 0xdc, leaving a four-byte gap to retail. All shorten the body and raise the score. Early transpose with reused output is the closest of these forms at 1085 and 5046 bytes.
// Driver handle read once 959; two-arm or conditional pointer selection 1029/1029.
// Header accessor on the flip refresh or named delay with one driver read 959/959.
// Parent read with scoped relative output 1129, with byte boost 1126; const
// selected driver 1029. NOT kept: the relative output reaches 0xdc but shortens
// the body and raises the score. The 0xfc frame and entry register swap remain.
// Transpose returned by value after swaps of the value input or a copied reference
// 1139/1139, or produced by axis from a pointer/reference 1205/1205. With a separate
// relative product 1125/1125/1174/1174. NOT kept: each leaves frame 0xfc and grows past 5094 bytes.
// Independent desired-basis forward row 1053/1078, projected up row 1070/1149,
// both rows 1055/1097, both with shared up scale 1055/1097 (in-place/separate relative product).
// Both rows with a separate product and Boolean boost 1108. NOT kept: the separate
// product reaches 0xd4 or 0xdc but the scores rise. The retail frame is 0xd8.
// Shared angular-query and torque vector, relative product into desired/current/spent flip/separate
// matrices 1020/1034/1031/1146, with spent current reused for state 1020/1027/1031/1145. Shared
// query/quaternion/torque slot 1020, with spent flip product 1031, and with spent current for state 1031.
// NOT kept: these forms leave frames 0x10c or 0xe4 against 0xd8 and all raise the score.
// The frame is still 0xfc against 0xd8. Copying only the two live flip rows as vectors,
// components, setters or memcpy scores 1091/1092/1095/1091. With the relative product
// in the spent flip matrix the same forms score 1058/1039/1064/1058 at frame 0xdc.
// NOT kept: scores rise and retail copies all nine flip words.
// Final tensor in the spent steering, current, facing or state-rotation matrix:
// 1061/1009/983/1037. With relative output in the expired flip matrix:
// 1073/1042/984/1078. NOT kept: the facing forms reach 5094 bytes but retain
// frame 0xfc and regress. The 0xdc forms shorten the body, and the entry registers stay exchanged.
// Lane GB r5 (fast, 20 trials; control 959 at 5094 B, fr=0xfc, al=1301, mask=1197): normalize_inline(&desired.up)
// 1122 (5012 B, fr=0xfc, al=997, mask=753); + axis-norm polarity flip 1122 (mask=749); + normalize3d(&axis) 1122;
// + unscaled torque + vector3f_scale 1100 (al=945, mask=748); + per-use tilt angle + <=0 reversal test 1131;
// split scoped target/sum/strafe_target alone 988 (5094 B), + block relative 1129 (fr=0xdc), + normalize_inline
// 1191 (fr=0xdc, mask=713), + bool boosting 1185, + late speed 1160, + rolled short ternary reversal loop + tilt
// + torque vector3f_scale 1164 (fr=0xdc, al=842, mask=668), + pitch through vehicle->forward 1202; axis-norm flip
// alone 959 (mask=1189); <=0 reversal alone 1048; no-dup manual desired.up norm alone 1052 (mask=780), + flip + <=0
// 1074 (mask=773); dot3f for drift+strafe 1005; full lead with no-dup up norm 1118 (al=752, mask=658), with retail
// MAX/MIN lift + normalize_inline 1027 (fr=0xdc, 5097/5094 B, 1179/1179 insns, al=797, mask=622, saved
// build/gb5/f4800-lead-b206.cpp), with MAX/MIN lift + no-dup up norm 1126 (al=709, mask=626). NOT kept: 0xdc stays
// 4 B above 0xd8 and handle/offset remain EDI/ESI; body restored.
// Aggregate force 959, lifted vertical scalar 1004, both 1004, and lift
// at the final force multiplication 1004. With a separate scoped relative
// output these score 1129/1096/1096/1096.
// NOT kept: a distinct relative output reaches 0xdc but shortens the body
// and raises the score. The handle and header-displacement registers still differ.
// Frame 0xfc and the exchanged handle and displacement remain.
// Quaternion vector in place 1042, axis copied after length 1048, axis produced
// in the normalization arms 1003, axis copied after normalization 1082. With
// a distinct relative product these score 1130/1115/1094/1126. NOT kept:
// the branch-produced axis with distinct output reaches 0xdc and 5095 bytes,
// but raises the score and leaves the handle and stride reversed.
// GB r13 (2026-11-25, 10 real trials + 2 diagnostics, fast with 0xf4360/0xf42f0/0xf4250/0xf1380/0x2056e0 all MATCH; control 959 at 5094 B, fr=0xfc, al=1033, mk=495):
// on GB5's `b206` (`1027`, `1179/1179` insns, `fr=0xdc`, `al=834`, `mk=349`), slot map proves `0x10..0xe7` matches retail's exact 216 B (`0xd8`) of active slots with 4 dead unused bytes at `esp+0xe8`; plain `inline vehicle_round` 1058 (`5094/5094 B`, `1179/1179` insns, `fr=0xdc`), and diagnostic `(long)` cast without `__asm` (`1174`, `fr=0xdc`) still retains `0xdc` and unused `0xe8`, ruling out `vehicle_round`'s asm cell as the 4 B gap; `vector3f_add_scaled` + `vector3f_scale` helpers 1026 (`1179/1179` insns, `al=827`, `mk=350`); `vehicle->forward` direct pitch 1068 / late `forward` 1077; `word flags` 1062; all combined 1066; file-local `inline` flip-start + driver-check helpers 1027; diagnostic `idx_ref` 1027. On main (`959`): direct `vehicle->forward` pitch 978; `word flags` + vector helpers 1054 (`mk=478`). `vehicle_index`/`offset` remain EDI/ESI. Body unchanged.
// Physics receiver, environment velocity snapshot, staged relative components,
// or separate measured and relative velocities, with in-place and expired flip
// matrix outputs: 959/1101/959/960/1009/1084/1009/1014. NOT kept: the expired flip output
// shrinks the frame to 0xdc and raises the score. The handle and displacement
// registers remain exchanged and retail reserves 0xd8.
// M3 lane 13 r161 (fast, control 959): `bool boosting` (retail keeps a byte at [esp+0x63]) 1111 (5112 B); `speed`
// computed after the velocity correction (retail reads +0x354 there) 1043; both 1014 (5123 B); the pitch's planar
// root and the horizontal speed through the existing magnitude2d 959 each (same code). Reading: the vehicle index
// ranks 8 (one web from entry to the side-flip test, EDI, since `forward` holds ESI across it) where retail ends
// the index's register web at 0xf44a0 and re-reads the parameter home after it, so the index takes ESI and the
// offset EDI; the search found no cut of that web (the parameter is not a split candidate here).
// M3 lane 7 r238 (fast; a frame trace of the packer): `desired` is live from entry because its address comes back
// from 0x142eb0 into 0x141f60, so it shares with nothing; with the product in its own matrix and the conversion as a
// second statement (round 195's form, re-measured 1125 at 5051 B, frame 0xdc) the matrices pack as retail's three
// groups (desired + inertia, current + rotation copy + facing, flipped + product; flipped at retail's 0xb4) and only
// one 4-byte cell is over: ours leaves the lowest cell unused where retail puts the rounding result. Tried: that
// product in its own `{}` block 1125; the flip arm's fields through VEHICLE_GET at each use (no pointer local) 1153
// on main, 1187 with the product form; the quaternion's vector normalised in place (no axis copy) with the product
// form 1130 (5059 B).
// M3 lane 11 r179 (H2M_FAST; control 959). Allocator reading on main: the index's web runs from entry to the
// side-flip calls (priority 8, EDI, the only register left) and overlaps the forward pointer's ESI web; retail
// ends it at 0xf44a0 and reloads the parameter home after it, so retail's index and forward can both take ESI and
// the offset takes EDI. Retail's reversal loop is rolled and stores the acceleration in both arms (the sign of
// the acceleration as a byte, the target's as a full register). Forms: a block-scoped `long` index 959 (same code,
// still unrolled); the comparison's two sides swapped 959; `acceleration.n[i] <= 0.0f` 959; the store as a ternary
// in both arms over a block-scoped `long` index 1066 (5123 B), over a block-scoped `short` index 1019 (5094 B).
// M3 lane 12 r203 (H2M_FAST, control 959 at 5094 B; aligned distance 1033, 977 with stack offsets masked, 495 with
// registers masked too). Retail's reversal loop stores every pass: the acceleration test is a byte (`mov dl, 1` /
// `xor dl, dl`, `movzx` at the compare), the target test a dword, the keep arm falls through, and the counter is the
// byte offset itself (`add eax, 4; cmp eax, 0xc`). Forms: the frame lead re-measured (`bool boosting`, the first
// product into a block-local matrix) 1126 (5051 B, frame 0xdc); on it the loop as a ternary store over a block-scoped
// `short` index 1126 (rolled; aligned 1151/791/425), the comparison's sides swapped 1126 (the acceleration test first),
// the acceleration test as a named bool 1116 (5062 B; the loop body then is retail's but for a `dec` down-counter in
// place of the offset compare, aligned 1156/789/412), with the arms in retail's order (`==`, keep first) 1116
// (408); the named-bool loop over a `long` index 1118 (5126 B, unrolled again). The named-bool loop with retail's arm
// order on main's body 1017 (5107 B, aligned 917/809/416: the best aligned structure so far, lead). Left: the frame,
// the down-counter, and the index/offset register swap at entry.
// M3 lane 3 r328 (H2M_FAST with 0xf4360, 0xf42f0, 0xf4250, 0xf1380 and 0x2056e0, all MATCH; control 959). Allocator
// reading: the index's first register piece runs from entry to the side-flip calls at priority 8 and takes EDI after
// the offset (71) took ESI; retail's piece ends at 0xf44a0. Forms: the flip check and the 0xf44a0 call through a
// file-local inline helper with its own index copy 1290 (4979 B); the dive sign written inside the climb product 1122;
// the reversal loop as one conditional store per pass over the function-scope index 1064 (5123 B, still unrolled);
// both negations through the existing vector3f_negate_ab 1054 (5075 B), the axis flip only 959 (same code), the
// backward vector only 1054 (5075 B).
// coldspear (12-02) walk against retail, fast build on r1131: 959 -> 988 (5062 B, frame 0xdc against 0xd8). No
// behaviour difference found: every constant, field offset, compare and operand order in the 1179 retail instructions
// reads the same as the source. Kept these retail-order forms: (1) speed*boost*climb is computed after the velocity
// correction, where retail reads +0x354 and multiplies (0xf4a44..0xf4a50), no longer before the throttle; (2) `bool
// boosting`, retail keeps a byte at [esp+0x63] (0xf4a84, tested at 0xf4d31); (3) the pitch reads vehicle->forward
// directly (0xf48c8 loads [ebp+0x78]; lea esi,[ebp+0x70] comes later at 0xf48c5); (4) the first 0x142eb0 product goes
// into the dead `flipped` matrix, retail's output is [esp+0xc4], flipped's slot, and its desired input [esp+0x3c]
// (0xf57ee..0xf5821), so it is not in place. Together these were 1003 with a separate `difference` matrix; reusing
// `flipped` gives 988 and frame 0xdc. Rejected: a rolled reversal loop over a short index (1023 then); retail's index
// there is a 32-bit register (add eax,4; cmp eax,0xc at 0xf4cef..0xf4cf2), so the short was only a score pick. The
// loop stays in its original form (retail's is rolled and stores in both arms, 0xf4cd8..0xf4ce9). Frame variants on
// 959's form + (1)-(4), score/frame (this build): own `difference` matrix 1007/0x104; the same with a second turn-rate
// local copied or recomputed (retail keeps two copies, [esp+0xb4] and [esp+0xb8], 0xf520b/0xf5214) 1007/0x104 and
// 1036/0x104; rotation copy reusing `current` 1007/0x104; inertia reusing `desired` 1039/0x104; both 1039/0x104;
// difference in a `{ }` block with both 1133/0xdc; current reusing `facing`, inertia `desired` 1039/0x104. With the
// product in `flipped`: 988/0xdc; plus the turn-rate local copied 988/0xdc, recomputed in the declarations 1037/0xe4,
// recomputed at the spin 1039/0xdc; plus a named rounded delay 988/0xdc; plus rotation copy reusing `current`
// 988/0xdc; plus inertia reusing `desired` 1061/0xdc; plus both reuses 1061/0xdc; rotation copy reusing `facing`
// 1019/0x104; tail matrices and torque in `{ }` blocks 988/0xdc (two block shapes); with the second turn-rate local
// 1037/0xe4. A second turn-rate local always raises the frame by 8 (0xe4) rather than filling a cell, so retail's two
// copies come from something else. Still different: the frame is 4 bytes over (retail's rounding result and offset
// spill, 0xf4841..0xf484f, sit in cells later shared with floats; ours does not pack them so), the boosting byte sits
// at [esp+0x3f] against 0x63, the vehicle index is in EDI with the offset in ESI where retail has them the other way
// round, and the index is re-read from [esp+0xec] after 0xf44a0. A one-use `tilt` local for PIN(..) * dive restores
// retail's multiply order (dive before g_4678d8, 0xf497a..0xf497e) and scored 990 on the 1003 form (-13), but it is a
// match-only local, so not kept.
// coldspear (12-02, review): the four forms above (988) are not kept, since they raise the score, and the write
// into the dead `flipped` matrix is a dead store; the body stays as it was (959).
// coldspear (12-03) helper and type walk, fast build on r1202: 959, unchanged; no source change kept. Re-measured here
// (v3 worktree): 959 at 5094 B (retail 5094), frame 0xfc against 0xd8. Retail's frame, as listed after its four entry
// pushes, holds three 36-byte matrices and a four-byte hole: the facing matrix at +0x78 (0xf44a0's second argument),
// one at +0xa0 and the flipped one at +0xc4 (0xf44a0's fourth argument), so the locals end at +0xe7; ours also keeps
// desired and current apart, which is the extra 0x24 bytes. Retail holds the vehicle index in esi at entry and
// rereads it from its argument home later. Tried: `(x >= 0.0f ? x : 0.0f - x)` written out at 13 sites replaced by the
// file's vehicle_magnitude 1079 (5094 B, different code); the desired up vector's length through basis_dot_xzy
// (the i, k, j sum order the body uses) 1051 (5075 B); the vehicle definition as a typed struct 959 (same code).
// NOT kept: each raises the score or ties. The lateral brake (the `brake` clamp below) is PIN(limit, -|v|, |v|)
// with the sign of the side speed, close to vehicle_friction but with a different sign and no tick factor, so that
// helper is not a drop-in.
// The predicted-velocity loop still unrolls before the side-flip handle reload. Whole stopping delta 1030,
// separate clipped output 1100, stopping delta with two accepted planar components 1084, two-pass planar
// crossing flags 2672, component-local planar endpoint 1054. Active flip mode through strafe 1048,
// scale with strafe permission 1040, three strafe modes 1053. Planar endpoints with a separate relative
// matrix 1148 at 5030 bytes, frame 0xdc against 0xd8. The entry still exchanges handle and displacement.
// M3 lane GC r2 (24 fast trials across 3 batches with 0xf4360/0xf42f0/0xf4250/0xf1380/0x2056e0 all MATCH; control
// 959 at 5094/5094 B, +0x2, fr=0xfc, al=644, mk=277; body unchanged): `i = 0; do { bool neg = 0.0f >=
// acceleration.n[i]; acceleration.n[i] = ((target.n[i] >= 0.0f) == neg) ? acceleration.n[i] : 0.0f - velocity.n[i];
// } while (++i < 3);` reproduces all 23 retail reversal-loop instructions verbatim including `add eax, 4; cmp eax,
// 0xc; jl` without a `short` down-counter (on HEAD: with block `j` 1045 at al=547, mk=242; with fn `i` + `0.0f >=
// vehicle->speed` 1048 at al=546, mk=240; plain `if` in `do-while` 1054 at al=622, mk=253); `for (i = 0; i != 3;
// i++)` also stays rolled (`add eax, 4; cmp eax, 0xc; jne`) at 1045 (al=542, mk=237; plain `if` 1045 at al=625,
// mk=256); `0.0f >= vehicle->speed` alone 1048 (al=640, mk=272); `for (long ... < 3)` with `if/else`, `while`,
// fn `for`, or inline `vehicle_clamp_reversal` still unroll at 1087/1104 (`fr=0x104`). On block `difference` + `bool
// boosting` (1126, fr=0xdc, al=632, mk=266): reverting the spin clamp, dropping `forward` (direct `vehicle->forward`
// everywhere), both, default `boost = 1.0f`, late `bool boosting`, `VEHICLE_HEADER_GET`, or reusing `flipped` all
// stay `fr=0xdc` (1126-1146; active slots pack into `0x10..0xe7` = 0xd8 with 4 unused bytes at `esp+0xe8`); combining
// `difference` + `bool boosting` + `do-while` bool ternary + late `speed` hits `al=511, mk=230` (1120), and adding
// retail MAX/MIN lift + `normalize_inline(&desired.up)` hits `mk=218` (1090, 5030 B); + `vector3f_scale` torque +
// `-(strafe / strafe_maximum)` 1130 (`mk=234`).
// M3 lane GC r5 (23 compiled fast trials across 3 batches with 0xf4360/0xf42f0/0xf4250/0xf1380/0x2056e0 all MATCH;
// control 959 at 5094/5094 B, +0x2, fr=0xfc, al=716, mk=281; body unchanged): cracked retail's entry register
// allocation (`vehicle_index` in ESI ending at 0xf44a0, `offset` in EDI, `forward` in ESI, `vehicle_index` reloaded
// from stack after 0xf44a0, all 45 prologue instructions matching retail except `sub esp, 0xdc` vs `0xd8`): retail
// MAX/MIN lift + rolled `do-while` reversal + `bool boosting` + late `speed` + `difference` + `normalize_inline`
// (`B2_1`) flips `idx=esi` at 1012 (5097 B, mk=210; without `normalize_inline` + `definition` after pitch 1160,
// `idx=esi`, mk=226; without lift 1157, `idx=edi`, mk=242), and with `flipped` reused + direct pitch +
// `vector3f_rotate_into_axes` + `vector3f_scale` + late `maximum_turn_rate` reaches 960 (5113 B, exact 1179/1179
// insns, fr=0xdc, `idx=esi`, al=652, mk=195; held as a patch; `cross3f` same 960; `difference` block 1057 at mk=201).
// Other trials: on HEAD `definition` after pitch 1126 (+ `normalize_inline` 1200), `vector3f_add_scaled` brakes 959
// (mk=278), no `maximum_turn_rate` local 1050 (mk=269), `function_11d790` 1153 (fr=0x104, mk=332),
// `vector3f_rotate_into_axes` + `vector3f_scale` 1027 (mk=272); on 0xdc base: split `target` + late `definition` 1083,
// all locals at first use 1095 (+ no turn-rate local + helpers 1135, `idx=esi`), two-statement `142eb0`/`141f60` 1173,
// `function_11d790` 1189 (`idx=esi`), default `boost = 1.0f` + scaled brakes 1134, float `sinf`/`cosf`/`sqrtf`/
// `atan2f`/`fabsf` 1110. Every build still reserves 4 dead unused bytes at the top of the frame (`esp+0xe8` above
// `flipped` at `0xc4..0xe7`, `fr=0xdc` vs `0xd8`).
// M3 lane 16 r235 (fast screen with 0x2056e0, 0x2053c0, 0xef4f0, 0xf42f0 and 0xf4360, all MATCH each run; control
// 959): the forward pointer declared at the top 1158; `definition` set at its declaration 1173; the dive sign written
// inside the climb product (no `dive` local) 1122; the mass scale's operands reversed 959 (same code); the first strafe
// target row as `facing.left.i * strafe` 959 (same code).
// M3 lane 1 r211 (fast screen with 0xf44a0, 0xf4360, 0xf42f0, 0xf4250 and 0xf1380; control 959). The frame's four
// unused bytes are a stack-alignment need passed down from the callee 0xf44a0: our whole stack use here (frame, four
// pushes, return address, 8 argument bytes) is kept a multiple of 8 (0x118), retail's is not (0xf4). Cutting the body
// short at a dozen points, removing calls one at a time and adding always-live cells showed the padding goes away only
// with the 0xf44a0 call, and in 0xf44a0 it is the named `double angle` that asks for the aligned stack. Trials:
// 0xf44a0's angle as `real` 959 here (frame 0xf8; 0xf44a0 118 -> 168); as `real` with the products written in double
// 959 (0xf44a0 121); no angle local, each arm calling cos/sin on its own angle expression, 959 (frame 0xf8; 0xf44a0
// 135, its aligned distance 104 -> 66). On that callee form: the first rotation product into the flip matrix 1031
// (frame 0xd4, one cell under retail); into a block-scoped matrix 1145 (0xd4); the flip-matrix product plus `bool
// boosting` 1091 with frame 0xd8 and every stack offset retail's (the block-scoped matrix instead 1124); that plus the
// speed after the velocity correction and the pitch read through vehicle->forward 984 (5062 B). Not kept: each raises
// this count and 0xf44a0's. Lead: a form of 0xf44a0 without a named double at or under its 118 lets the frame forms
// above be measured with retail's frame. Body unchanged.
// M3 lane 4 r311 (fast screen with 0xf44a0, 0xf4360, 0xf42f0, 0xf4250, 0xf1380 and 0x2056e0, all MATCH each run; control
// 959): no `forward` pointer, vehicle->forward read at every use, 978; `boosting` as a bool 1111 (5112 B); the speed
// product after the velocity correction 1043; no `forward` with the bool 1114 (5109 B); those two with the late speed
// 1014 (5112 B). Frame reading: the matrix whose address 0x142eb0 returns (here `desired`) is given a reference at the
// function's entry, so it is live from entry and shares no slot; with the product in its own matrix declared at function
// scope, desired shares with inertia and facing with current and the rotation copy (both as retail), but the product
// matrix then carries the entry reference and cannot share flipped's slot, where retail keeps it, so the frame keeps four
// matrix slots. Body unchanged.
// M3 lane 11 r212 (H2M_FAST with 0xf44a0, 0xf4360, 0xf42f0, 0xf4250, 0xf1380 and 0x2056e0; control 959). Lane GC r5's
// held form re-measured with main's 0xf44a0 960 (5113 B, frame 0xdc); with 0xf44a0's no-double 123 form (its note)
// 951 (5113 B, frame 0xd8 as retail, first diff +0x33, 1179/1179 instructions, aligned 1045, masked 326), 0xf44a0
// 118 -> 123; with its 131 form 951. Left at entry there: the flip block's lookup operands (`[ecx+edi+8]` against
// `[edi+ecx+8]`), the facing matrix 4 bytes under retail's slot, the definition spill 8 bytes over, and the 0x351 byte
// store scheduled after the pitch loads (retail stores it first). Parts of that held form on the 123 callee: the pitch
// read, lift, late turn rate with normalize_inline and the torque helpers only 1070 (5125 B, frame 0xf8, index EDI);
// plus bool boosting and the late speed 1065 (5155 B, frame 0xfc); plus the product into `flipped` 1016 (5110 B,
// frame 0xd8, index still EDI: the rolled reversal loop is what moves the index to ESI). Not kept: the one drop
// raises 0xf44a0 and rests on match-only forms (the named-bool rolled loop, the dead product store). Body unchanged.
// M3 lane 2 r202 (fast screen with 0xf44a0, 0xf4360, 0xf42f0, 0xf4250, 0xf1380 and 0x2056e0; control 959). Frame
// cause: 0xf44a0's `double angle` asks its callers for 8-byte alignment; as `long double` (0xf44a0 117) this frame is
// 0xf8 at 959. On that callee: the quaternion product into its own matrix 1031 (5046 B, frame 0xf8), declared with
// the top matrices 1031; the axis through normalize3d 970, with the product matrix 1005; the product into the flip
// output matrix 1031 (frame 0xd4), without the long double 1009 (0xdc); `bool boosting` 1103 (5107 B); the flip-output
// product with bool 1091 (5062 B, frame 0xd8 as retail, first diff +0x19); the lift clamps as MAX/MIN expansions
// 1151 (5187 B), with the product and bool 1171 (5158 B, masked aligned rows 495 -> 433); on that, the reversal loop
// as `i != 3` (stays rolled) 1145 (5142 B), as a two-arm ternary store 1163 (5158 B, masked 363, the closest
// structure: 64 B over retail with about 13 extra register copies), as `i < 3` 1232 (unrolls), with a `continue` arm
// 1171. Body unchanged.
// M3 lane GA r82 (34 compiled untried fast trials across 3 batches with 0xf44a0=118 and 0xf4360, 0xf42f0, 0xf4250,
// 0xf1380 and 0x2056e0 all MATCH; control 959 at 5094/5094 B, fr=0xfc, +0x2): KEPT 959 -> 948 (-11, exact 5094/5094 B,
// fr=0xfc, 0xf44a0=118 unchanged) replacing the hand-written angular_velocity norm-squared in `spin` with existing
// `length_sq3f(&vehicle->angular_velocity)` (matches all 11 x87 instructions of the spin magnitude verbatim with zero
// side effects elsewhere). Also tried on 959: `normalize_inline(&desired.up)` 1122 (5012 B); flipped `axis` normalize
// arm 959; `vehicle_cross` between `cos(bank)` and `sin(bank)` 959; `backward` negation between `sin`/`cos` of tilt
// angle 1045 (both splits 1045); `-(strafe / strafe_maximum)` 1046; `slip_bank` if/else 1060; `turn_bank >= 0.0f` arm
// order 959; `cross3f` at all 3 sites 959; `dot3f` + `basis_dot_xzy` 1005; `vector3f_scale` at 4 sites 1054;
// `maximum_turn_rate` after `force` 1047; recomputed turn rate at `spin` 1036; combined retail forms 1129 / + helpers
// 1108. On kept 948: `length_sq3f` at `axis` 1052, at `desired.up` 1051, at all 3 1066; `dot_product2d_stepwise` at
// `horizontal_speed` 949, at both 961; `dot3f` at `drift` 1004, at `side_speed` 948; `basis_dot_xzy` at `along` 948;
// `vector3f_add_scaled` brakes 948; `PIN`/`MIN` on `step`/`change` 948; `vector3f_negate_ab` on `axis` 948;
// `vector3f_scale` on `local_461a4b` 969; `vector3f_add_scaled` on bank `desired.up` 978; `vector3d_from_points3d` on
// `velocity` 966; `vector3f_add_scaled` on `drift` 1067; `vector3f_add_scaled`/`vector3f_add` on strafe `acceleration`
// 1034; `vehicle_larger` for `fastest` 1051.
// M3 lane 3 r362 (fast screen with 0xf44a0, 0xf4360, 0xf42f0, 0xf4250 and 0xf1380; control 948, frame 0xfc). Retail
// keeps `boosting` in a stack byte (`mov [esp+0x63], cl`) and multiplies the speed after the velocity correction. Forms:
// 0xf44a0's angle as `long double` 948 here (0xf44a0 118 -> 117, frame still 0xfc); the pitch read through
// vehicle->forward with the pointer declared after it 967, with the long double 967; `bool boosting` declared at its
// assignment 1112 (5112 B), with the speed after the velocity correction 1003 (5123 B), and those two with the long
// double 950 (5107 B, frame 0xfc: the long double makes the two retail forms nearly free). Body unchanged.
// @retail 0xf4800
void __stdcall function_f4800(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition;
	matrix3x3 facing;
	matrix3x3 flipped;
	matrix3x3 desired;
	vector3f velocity;
	vector3f angular_velocity;
	vector3f acceleration;
	vector3f target;
	vector3f force;
	bool flipping;
	long boosting;
	long i;

	if (vehicle->unknown351 > vehicle_round(g_510c54->field_2_3 * g_4678b8))
	{
		long flip = function_f4360(vehicle_index);

		if (flip)
		{
			s_vehicle *current = VEHICLE_GET(vehicle_index);

			current->unknown350 = (byte)flip;
			current->unknown351 = 0;
			function_a9120(vehicle_index, flip);
		}
	}
	flipping = function_f44a0(vehicle_index, &facing, state, &flipped);
	vehicle->unknown351 = (byte)MIN(vehicle->unknown351 + 1, 0xfe);
	definition = VEHICLE_DEFINITION_GET(vehicle);

	vector3f const *forward = &vehicle->forward;
	real pitch = (real)atan2(forward->k, sqrt(forward->i * forward->i +
		forward->j * forward->j));
	real dive = 0.0f > pitch ? 1.0f : -1.0f;
	real climb = PIN((pitch >= 0.0f ? pitch : 0.0f - pitch), 0.0f, 0.58904862f) * dive * g_4678d8 * 1.6976527f + 1.0f;
	real boost;

	if (TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4))
	{
		boost = function_d1210(vehicle_index) * (((s_unit_definition *)definition)->unit.boost.boost_peak_power - 1.0f) + 1.0f;
	}
	else
	{
		boost = 1.0f;
	}

	real maximum_speed = *(real *)(definition + 0x1f4) * boost * climb;
	real speed = vehicle->speed * boost * climb;
	real throttle;

	function_ba1d0(vehicle_index, &velocity, &angular_velocity);
	velocity.i -= g_51e9c4->vector.i;
	velocity.j -= g_51e9c4->vector.j;
	velocity.k -= g_51e9c4->vector.k;
	target.i = forward->i * speed;
	target.j = forward->j * speed;
	target.k = forward->k * speed;
	boosting = TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit4);
	if (boosting && !flipping && !(TEST_FIELD_BIT(VEHICLE_WORD_BITS(vehicle->flags348)->bit3)))
	{
		throttle = 1.0f;
	}
	else if (vehicle->speed > 0.0f)
	{
		throttle = 0.001f > (maximum_speed >= 0.0f ? maximum_speed : 0.0f - maximum_speed) ? 0.0f : vehicle->speed / maximum_speed;
	}
	else
	{
		throttle = 0.001f > (*(real *)(definition + 0x1f8) >= 0.0f ? *(real *)(definition + 0x1f8) : 0.0f - *(real *)(definition + 0x1f8)) ? 0.0f :
			-(vehicle->speed / *(real *)(definition + 0x1f8));
	}
	function_f1380(&acceleration, &target, &velocity, *(real *)(definition + 0x1fc) * throttle,
		*(real *)(definition + 0x200) * throttle, g_510c54->rate);
	if (vehicle->speed == 0.0f)
	{
		vector3f drift;
		real dot = facing.left.i * velocity.i + facing.left.j * velocity.j + facing.left.k * velocity.k;

		drift.i = velocity.i - facing.left.i * dot;
		drift.j = velocity.j - facing.left.j * dot;
		drift.k = 0.0f;
		if (function_30bf0(&drift) != 0.0f)
		{
			real brake = 0.0f - (*(real *)(definition + 0x200) >= 0.0f ? *(real *)(definition + 0x200) : 0.0f - *(real *)(definition + 0x200)) * g_4678d0;

			acceleration.i += drift.i * brake;
			acceleration.j += drift.j * brake;
			acceleration.k += drift.k * brake;
		}
	}
	if (!(0.0f < vehicle->speed))
	{
		vector3f_add(&acceleration, &velocity, &target);
		for (i = 0; i < 3; i++)
		{
			if ((target.n[i] >= 0.0f) != (0.0f >= acceleration.n[i]))
			{
				acceleration.n[i] = 0.0f - velocity.n[i];
			}
		}
		acceleration.k = 0.0f;
	}

	bool side_flip = function_f42f0(vehicle_index) && (vehicle->unknown350 == 1 || vehicle->unknown350 == 2);

	if (!boosting || side_flip)
	{
		real flip_scale = side_flip ? (1.0f - function_f4250(vehicle_index)) * g_4678cc * boost : 1.0f;
		real strafe_maximum = *(real *)(definition + 0x1f4) * flip_scale;
		real strafe = vehicle->turn * flip_scale;
		real strafe_fraction;
		vector3f strafe_velocity;
		vector3f strafe_acceleration;

		if (strafe > 0.0f)
		{
			strafe_fraction = 0.001f > (strafe_maximum >= 0.0f ? strafe_maximum : 0.0f - strafe_maximum) ? 0.0f : strafe / strafe_maximum;
		}
		else
		{
			strafe_fraction = 0.001f > (strafe_maximum >= 0.0f ? strafe_maximum : 0.0f - strafe_maximum) ? 0.0f : 0.0f - strafe / strafe_maximum;
		}
		target.i = strafe * facing.left.i;
		target.j = facing.left.j * strafe;
		target.k = facing.left.k * strafe;

		real side_speed = facing.left.i * velocity.i + facing.left.j * velocity.j + facing.left.k * velocity.k;

		strafe_velocity.i = facing.left.i * side_speed;
		strafe_velocity.j = facing.left.j * side_speed;
		strafe_velocity.k = facing.left.k * side_speed;
		function_f1380(&strafe_acceleration, &target, &strafe_velocity,
			*(real *)(definition + 0x234) * strafe_fraction,
			strafe_fraction * flip_scale * *(real *)(definition + 0x238), g_510c54->rate);

		real along = (facing.left.k * acceleration.k + acceleration.i * facing.left.i +
			acceleration.j * facing.left.j) * strafe_fraction;

		acceleration.i = strafe_acceleration.i + (acceleration.i - along * facing.left.i);
		acceleration.j = strafe_acceleration.j + (acceleration.j - facing.left.j * along);
		acceleration.k = strafe_acceleration.k + (acceleration.k - facing.left.k * along);
		if (vehicle->turn == 0.0f)
		{
			real magnitude = (side_speed >= 0.0f ? side_speed : 0.0f - side_speed);
			real limit = g_4678d0 * *(real *)(definition + 0x238);
			real brake = 0.0f - magnitude > limit ? 0.0f - magnitude : (limit > magnitude ? magnitude : limit);

			brake = 0.0f > side_speed ? brake : 0.0f - brake;
			acceleration.i += facing.left.i * brake;
			acceleration.j += facing.left.j * brake;
			acceleration.k += facing.left.k * brake;
		}
	}

	real horizontal_speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);
	real fastest = (vehicle->speed >= 0.0f ? vehicle->speed : 0.0f - vehicle->speed);
	real other = (vehicle->turn >= 0.0f ? vehicle->turn : 0.0f - vehicle->turn) > horizontal_speed ? (vehicle->turn >= 0.0f ? vehicle->turn : 0.0f - vehicle->turn) : horizontal_speed;

	if (!(fastest > other))
	{
		fastest = other;
	}

	real lift = PIN(fastest - g_4678c8, 0.0f, g_4678c4) / (g_4678c4 - g_4678c8);

	lift = PIN(lift, 0.0f, 1.0f);
	if (vehicle->speed == 0.0f && !flipping)
	{
		lift = (1.0f - PIN(velocity.k, 0.0f, 1.0f) * 0.2f) * lift;
	}
	lift = PIN(lift, 0.0f, 1.0f);
	acceleration.k += *(real *)(definition + 0x2e0) * lift * g_51e9c4->unknown0;

	real mass_scale = state->unknown6c * vehicle->unknown25c;
	real maximum_turn_rate = *(real *)(definition + 0x210) * 0.017453292f;
	matrix3x3 current;

	force.i = mass_scale * acceleration.i;
	force.j = acceleration.j * mass_scale;
	force.k = mass_scale * acceleration.k;
	current.forward = *forward;
	current.up = vehicle->up;
	vehicle_cross(&vehicle->up, forward, &current.left);
	if (flipping)
	{
		desired = flipped;
	}
	else
	{
		real length;

		desired.forward = vehicle->local_velocity;
		vector3f_add_scaled(g_4687b0, &desired.forward, 0.0f - desired.forward.k, &desired.up);
		length = (real)sqrt(desired.up.i * desired.up.i + desired.up.k * desired.up.k + desired.up.j * desired.up.j);
		if (!(0.0001f > (real)fabs(length)))
		{
			real inverse = 1.0f / length;

			desired.up.i *= inverse;
			desired.up.j *= inverse;
			desired.up.k *= inverse;
		}
		if (0.0001f > (real)fabs(length) || length == 0.0f)
		{
			desired.up = *g_4687a8;
		}
	}
	if (TEST_FIELD_BIT(VEHICLE_DWORD_BITS(vehicle->flags_134)->bit1))
	{
		s_vehicle *driver = VEHICLE_GET(vehicle_index);

		if (driver->unknown248 != NONE)
		{
			driver = VEHICLE_GET(driver->unknown248);
		}
		if (*(long *)((byte *)driver + 0x12c) == NONE)
		{
			real angle = *(real *)(definition + 0x24c);
			real sine = (real)sin(angle);
			real cosine = (real)cos(angle);
			vector3f backward;

			backward.i = 0.0f - desired.forward.i;
			backward.j = 0.0f - desired.forward.j;
			backward.k = 0.0f - desired.forward.k;
			desired.forward.i = sine * desired.up.i + cosine * desired.forward.i;
			desired.forward.j = desired.forward.j * cosine + desired.up.j * sine;
			desired.forward.k = cosine * desired.forward.k + desired.up.k * sine;
			vector3f_scale(&backward, sine, &backward);
			vector3f_add_scaled(&backward, &desired.up, cosine, &desired.up);
		}
	}
	if (!flipping || vehicle->unknown350 != 3)
	{
		real maximum_steering = *(real *)(definition + 0x204) * 0.017453292f;
		real speed_fraction = 0.001f > *(real *)(definition + 0x1f4) ? 0.0f :
			(vehicle->speed >= 0.0f ? vehicle->speed : 0.0f - vehicle->speed) / *(real *)(definition + 0x1f4);
		real steering_fraction = (real)fabs(0.001f > maximum_steering ? 0.0f :
			vehicle->steering_angle / maximum_steering);
		real turn_fraction = 0.001f > *(real *)(definition + 0x22c) ? 0.0f :
			vehicle->turn / *(real *)(definition + 0x22c);
		real steering_bias = (steering_fraction >= 0.0f ? steering_fraction : 0.0f - steering_fraction) * 2.0f;
		real slip = velocity.j * desired.forward.i - desired.forward.j * velocity.i;
		real slip_bank = 0.0f;

		if (!(0.001f > (slip >= 0.0f ? slip : 0.0f - slip)))
		{
			if (0.0f > slip)
			{
				real biased = slip + steering_bias;

				slip_bank = (biased > 0.0f ? 0.0f : biased) - steering_bias;
			}
			else
			{
				real biased = slip - steering_bias;

				slip_bank = (0.0f > biased ? 0.0f : biased) + steering_bias;
			}
		}

		real turn_bank = (speed_fraction > steering_fraction ? speed_fraction : steering_fraction) / maximum_speed *
			slip_bank * maximum_steering;
		real strafe_bank = turn_fraction * maximum_steering * -0.7f;
		real bank;

		if (0.0f > strafe_bank)
		{
			if (0.0f > turn_bank)
			{
				bank = turn_bank > strafe_bank ? strafe_bank : turn_bank;
			}
			else
			{
				bank = strafe_bank + turn_bank;
			}
		}
		else if (0.0f > turn_bank)
		{
			bank = strafe_bank + turn_bank;
		}
		else
		{
			bank = turn_bank > strafe_bank ? turn_bank : strafe_bank;
		}

		real cosine = (real)cos(bank);
		real sine = (real)sin(bank);
		vector3f axis;

		vehicle_cross(&desired.forward, &desired.up, &axis);
		desired.up.i = axis.i * sine + desired.up.i * cosine;
		desired.up.j = axis.j * sine + desired.up.j * cosine;
		desired.up.k = axis.k * sine + desired.up.k * cosine;
	}
	vehicle_cross(&desired.up, &desired.forward, &desired.left);
	vehicle_transpose(&current);

	quaternionf rotation;
	vector3f axis;
	real length;
	real angle;

	function_141f60(function_142eb0(&desired, &current, &desired), &rotation);
	axis = rotation.vector;
	length = (real)sqrt(axis.k * axis.k + axis.j * axis.j + axis.i * axis.i);
	if (0.0001f > (real)fabs(length))
	{
		length = 0.0f;
	}
	else
	{
		real inverse = 1.0f / length;

		axis.i = inverse * axis.i;
		axis.j = axis.j * inverse;
		axis.k = axis.k * inverse;
	}
	angle = (real)atan2(length, rotation.w) * 2.0f;
	if (angle > g_5476c4)
	{
		axis.i = 0.0f - axis.i;
		axis.j = 0.0f - axis.j;
		axis.k = 0.0f - axis.k;
		angle = g_5476c8 - angle;
	}

	real rate = angle * maximum_turn_rate * 0.31830987f;
	real inverse_dt = 1.0f / g_510c54->rate;
	vector3f local_461a4b;
	matrix3x3 rotation_matrix = state->matrix.rotation;
	matrix3x3 inertia;
	vector3f torque;

	local_461a4b.i = inverse_dt * (axis.i * rate - vehicle->angular_velocity.i);
	local_461a4b.j = (axis.j * rate - vehicle->angular_velocity.j) * inverse_dt;
	local_461a4b.k = (axis.k * rate - vehicle->angular_velocity.k) * inverse_dt;
	function_142eb0(&rotation_matrix, (matrix3x3 const *)&state->unknown3c, &inertia);
	vehicle_transpose(&rotation_matrix);
	function_142eb0(&inertia, &rotation_matrix, &inertia);

	real torque_scale = *(real *)(definition + 0x270) * vehicle->unknown25c;

	torque.i = (inertia.up.i * local_461a4b.k + inertia.left.i * local_461a4b.j +
		inertia.forward.i * local_461a4b.i) * torque_scale;
	torque.j = (inertia.up.j * local_461a4b.k + inertia.left.j * local_461a4b.j +
		inertia.forward.j * local_461a4b.i) * torque_scale;
	torque.k = (inertia.up.k * local_461a4b.k + inertia.left.k * local_461a4b.j +
		inertia.forward.k * local_461a4b.i) * torque_scale;

	real spin = (real)sqrt(length_sq3f(&vehicle->angular_velocity)) / maximum_turn_rate;
	real change;

	if (spin > vehicle->unknown374)
	{
		real step = (1.0f - vehicle->unknown374) * (1.0f - vehicle->unknown374) * 0.2f;

		step = 0.01f > step ? 0.01f : (step > 0.05f ? 0.05f : step);
		change = spin - vehicle->unknown374 > step ? step : spin - vehicle->unknown374;
	}
	else
	{
		real step = vehicle->unknown374 * vehicle->unknown374 * 0.05f;

		step = 0.0f - (step > 0.005f ? step : 0.005f);
		change = step;
		if (spin - vehicle->unknown374 > change)
			change = spin - vehicle->unknown374;
	}
	vehicle->unknown374 += change;
	for (i = 0; i < state->definition->point_count; i++)
	{
		state->points[i].unknown9c = vehicle->unknown25c;
	}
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

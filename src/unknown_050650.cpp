// @flags /O2 /Ob1 /arch:SSE /Gr
/* UNKNOWN_050650.CPP: actor direction selection and looking state. */

#include "unknown_11c920.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "globals.h"
#include "props.h"
#include "unknown_0259a0.h"
#include "unknown_1e3920.h"
#include "unknown_11cc90.h"
#include "normalize3d.h"

/* A local view of the shared actor datum; other modules own the array. */
struct s_path_records_2967b0
{
	bool active;
	byte unknown01[0x2d - 1];
	char count;
	char index;
	byte unknown2f[0x3c - 0x2f];
	s_actor_path_point points[4];
};

typedef char assert_path_records_2967b0[(sizeof(s_path_records_2967b0) == 0xac) ? 1 : -1];

struct s_actor_looking_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool attention_enabled;
	byte unknown041[0x54 - 0x41];
	long character_definition_index;
	byte unknown058[0x84 - 0x58];
	short field_xe428b1;
	short alert_state;
	byte unknown088[0x229 - 0x88];
	bool unknown229;
	byte unknown22a[2];
	point3f position;
	byte unknown238[0x264 - 0x238];
	bool direction_locked;
	byte unknown265;
	bool using_object;
	bool seated;
	byte unknown268[4];
	long object_index;
	short look_range_state;
	byte unknown272[0x27c - 0x272];
	s_location_view location;
	vector3f forward;
	byte unknown29c[0x328 - 0x29c];
	short unknown328;
	byte unknown32a[0x338 - 0x32a];
	long field_x50962e;
	long target_marker;
	bool target_marker_valid;
	byte unknown341[0x358 - 0x341];
	short attention_state;
	byte unknown35a[0x370 - 0x35a];
	point3f attention_point;
	byte unknown37c[0x41c - 0x37c];
	short aiming_mode;
	byte unknown41e[2];
	short aiming_direction_type;
	byte unknown422[2];
	long aiming_prop_index;
	byte unknown428[0x430 - 0x428];
	short looking_mode;
	byte unknown432[2];
	short looking_direction_type;
	byte unknown436[2];
	long looking_prop_index;
	byte unknown43c[0x48a - 0x43c];
	bool unknown48a;
	byte unknown48b[0x50c - 0x48b];
	union
	{
		s_path_records_2967b0 records_50c;
		struct
		{
			bool path_active;
			byte unknown50d[0x539 - 0x50d];
			char path_count;
			char path_index;
			byte unknown53b[0x548 - 0x53b];
			s_actor_path_point path[4];
		};
	};
	byte unknown5b8[0x5d0 - 0x5b8];
	bool movement_aiming;
	bool movement_aiming_valid;
	byte unknown5d2[0x5ec - 0x5d2];
	vector3f field_x6d9d38;
	vector3f movement_aiming_direction;
	byte unknown604[0x684 - 0x604];
	short override_priority;
	short override_timer;
	short override_direction_type;
	byte unknown68a[2];
	vector3f field_x013329;
	long idle_aiming_timer;
	long idle_looking_timer;
	short idle_aiming_direction_type;
	byte unknown6a2[2];
	vector3f idle_aiming_direction;
	short idle_looking_direction_type;
	byte unknown6b2[2];
	vector3f idle_looking_direction;
	byte unknown6c0[0x6ce - 0x6c0];
	short animation_timer;
	byte unknown6d0;
	bool unrestricted_looking;
	bool attention_selected;
	byte unknown6d3;
	vector3f reference_vector;
	vector3f field_xe66477;
	vector3f field_x6f2625;
	bool aiming;
	byte unknown6f9[0x758 - 0x6f9];
	vector3f combat_direction;
	byte unknown764[0x80c - 0x764];
	short output_mode;
	byte unknown80e[2];
	dword output_flags;
	byte unknown814[0x828 - 0x814];
	vector3f output_reference;
	vector3f output_aiming;
	vector3f output_looking;
	point3f output_point;
	byte unknown858[0x888 - 0x858];
};

static inline s_actor_looking_view *actor_looking_get(long actor_index)
{
	return (s_actor_looking_view *)g_4f55f0->data + (actor_index & 0xffff);
}

// @retail 0x298b60
bool function_298b60(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming && actor->aiming_mode >= 2)
	{
		if (actor->aiming_direction_type == 2 ||
			(actor->aiming_direction_type == 1 && actor->aiming_prop_index == actor->field_x50962e))
			result = true;
	}
	return result;
}

// @retail 0x298bc0
bool function_298bc0(long actor_index)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->looking_mode == 0)
	{
		if (actor->alert_state >= 3)
			return function_298b60(actor_index);
	}
	else if (actor->looking_mode == 2)
	{
		if (actor->looking_direction_type == 2 ||
			(actor->looking_direction_type == 1 && actor->looking_prop_index == actor->field_x50962e))
			result = true;
	}
	return result;
}

/* Name inferred from the timer and direction initialization. */
// @retail 0x297560
PRIVATE void function_297560(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	real ticks = (real)g_510c54->field_2_3;
	long rounded_ticks;
	/* Retail rounds using the current x87 rounding mode. */
	__asm
	{
		fld ticks
		fistp rounded_ticks
	}
	actor->idle_aiming_timer = (short)rounded_ticks;
	actor->idle_looking_timer = (short)rounded_ticks;
	actor->idle_aiming_direction_type = 4;
	actor->idle_aiming_direction = actor->forward;
	actor->idle_looking_direction_type = 4;
	actor->idle_looking_direction = actor->forward;
}

// @retail 0x297600
PRIVATE void function_297600(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	/* Retail clamps after converting each decremented integer timer to real. */
	real aiming = (real)(actor->idle_aiming_timer - 1);
	actor->idle_aiming_timer = (long)(aiming > 0.f ? aiming : 0.f);
	real looking = (real)(actor->idle_looking_timer - 1);
	actor->idle_looking_timer = (long)(looking > 0.f ? looking : 0.f);
}

real normalize2d(point2f *vector);

/* A switch selects whether the vertical component is compared. */
// @retail 0x296d60
PRIVATE bool function_296d60(real cosine, vector3f const *reference, vector3f const *aim, bool three_dimensional)
{
	bool result = false;
	if (three_dimensional)
	{
		result = reference->k * aim->k + reference->j * aim->j + reference->i * aim->i > cosine;
	}
	else
	{
		vector2f aim_horizontal = *(vector2f const *)aim;
		point2f reference_horizontal = *(point2f const *)reference;
		if (normalize2d_fast(&aim_horizontal) > 0.f &&
			normalize2d(&reference_horizontal) > 0.f)
		{
			real aim_y = aim_horizontal.j;
			if (reference_horizontal.x * aim_horizontal.i + reference_horizontal.y * aim_y > cosine)
				result = true;
		}
	}
	return result;
}

// @retail 0x296600
PRIVATE real function_296600(long actor_index, long prop_ref_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	s_type_5cfb45 *state = function_25d690(reference);
	s_type_f95cd3 *view = NULL;
	if (reference->tracking_index != NONE)
	{
		s_type_e5ff81 *tracking = tracking_get(reference->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	real interest = 0.f;
	if (reference->state >= 1 && reference->state <= 2)
	{
		if (state->unknown5e)
		{
			short ticks = *(short *)((byte *)state + 0x5c);
			interest = 7.f > (real)ticks * g_510c54->rate ? 1.8f : 0.4f;
		}
		else
			interest = prop_get(reference->prop_index)->unknown23 ? 2.f : 1.f;
	}
	else if (prop_get(reference->prop_index)->unknown23 && reference->state >= 3)
		interest = 1.5f;
	if (reference->object_index == actor->object_index || state->unknown3c == actor->object_index)
		interest = 0.f;
	real scale = state->unknown3c == NONE ? 1.f : 1.5f;
	if (view)
	{
		switch (*(char *)((byte *)view + 0x3a))
		{
		case 1: interest += scale * 0.5f; break;
		case 2: interest += scale; break;
		case 3: interest += scale * 2.f; break;
		}
	}
	if (state->unknown63)
		interest += scale * 2.f;
	if (view)
	{
		switch (*(char *)((byte *)view + 0x38))
		{
		case 1: return interest * 0.6f;
		case 3: return interest * 0.4f;
		case 4: break;
		default: return interest;
		}
	}
	return interest * 0.2f;
}

struct s_actor_looking_properties
{
	real aiming_yaw;
	real aiming_pitch;
	real looking_yaw;
	real looking_pitch;
	real aiming_cosine;
	byte unknown14[4];
	real looking_cosine;
	byte unknown1c[4];
	real idle_aiming_angle;
	real idle_looking_angle;
	real moving_aiming_angle;
	real moving_looking_angle;
	real_bounds idle_time;
	real_bounds alternate_idle_time;
	real_bounds alert_idle_time;
	real_bounds alternate_alert_idle_time;
};

/* The original character-property lookup has not been recovered yet. */
s_actor_looking_properties *function_1e5160(long character_definition_index);

struct s_actor_looking_object
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x13c - 0xab];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short seat_index;
	byte unknown1fe[0x346 - 0x1fe];
	short animation_offset;
	byte unknown348[0x3dc - 0x348];
	byte movement_state;
};

struct s_actor_looking_object_header
{
	byte unknown00[8];
	s_actor_looking_object *object;
};

static inline s_actor_looking_object *actor_looking_object_get(long index)
{
	return ((s_actor_looking_object_header *)g_4e0300->data)[index & 0xffff].object;
}

struct s_actor_looking_seat
{
	byte unknown00[0x88];
	real minimum_yaw;
	real maximum_yaw;
	byte unknown90[0xb0 - 0x90];
};

struct s_actor_looking_unit_definition
{
	byte unknown00[0x1cc];
	s_actor_looking_seat *seats;
};

// @retail 0x2973f0
PRIVATE bool function_2973f0(long actor_index, real *looking_cosine, real *aiming_cosine, real *idle_aiming_cosine, real *idle_looking_cosine)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	s_actor_looking_properties *properties = function_1e5160(actor->character_definition_index);
	if (properties)
	{
		*aiming_cosine = properties->aiming_cosine;
		result = true;
		if (actor->using_object)
		{
			s_actor_looking_object *object = actor_looking_object_get(actor->object_index);
			s_tag_element *element = function_1e5450(actor_index, object->definition_index);
			if (element)
				*aiming_cosine = (real)cos(*(real *)((byte *)element + 0x70));
		}
		else if (actor->seated)
		{
			s_actor_looking_object *unit = actor_looking_object_get(actor->unit_index);
			if (unit->seat_index != NONE)
			{
				s_actor_looking_object *parent = actor_looking_object_get(unit->parent_index);
				s_actor_looking_unit_definition *definition = (s_actor_looking_unit_definition *)g_4e3b44[parent->definition_index & 0xffff].bytes;
				s_actor_looking_seat *seat = &definition->seats[unit->seat_index];
				real yaw = 0.f - seat->minimum_yaw;
				*aiming_cosine = (real)cos(yaw > seat->maximum_yaw ? yaw : seat->maximum_yaw);
			}
		}
		*looking_cosine = properties->looking_cosine;
		if (actor->field_xe428b1 == 4)
		{
			*idle_aiming_cosine = (real)cos(properties->moving_aiming_angle);
			*idle_looking_cosine = (real)cos(properties->moving_looking_angle);
		}
		else
		{
			*idle_aiming_cosine = (real)cos(properties->idle_aiming_angle);
			*idle_looking_cosine = (real)cos(properties->idle_looking_angle);
		}
	}
	return result;
}

/* Returns ticks. */
// @retail 0x297c10
PRIVATE long function_297c10(long actor_index, bool alternate_range, bool extended)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long result = g_510c54->field_2_3 * 3;
	s_actor_looking_properties *properties = function_1e5160(actor->character_definition_index);
	if (properties)
	{
		real lower, upper;
		if (actor->alert_state >= 2)
		{
			if (alternate_range)
			{
				lower = properties->alternate_alert_idle_time.lo;
				upper = properties->alternate_alert_idle_time.hi;
			}
			else
			{
				lower = properties->alert_idle_time.lo;
				upper = properties->alert_idle_time.hi;
			}
		}
		else if (alternate_range)
		{
			lower = properties->alternate_idle_time.lo;
			upper = properties->alternate_idle_time.hi;
		}
		else
		{
			lower = properties->idle_time.lo;
			upper = properties->idle_time.hi;
		}
		if (extended)
		{
			lower *= 1.5f;
			upper *= 1.5f;
		}
		/* Keep the sample and seconds-to-ticks product in x87 precision until
		   retail's store to real immediately before integer rounding. */
		real random = (real)random_next(&g_4e7408->unknown0) * (1.f / 65535.f);
		real ticks = (lower + (upper - lower) * random) * g_510c54->field_2_3;
		long rounded;
		__asm
		{
			fld ticks
			fistp rounded
		}
		result = rounded;
	}
	return result;
}

/* Name inferred from the conditions that suppress direction selection. */
// @retail 0x2982f0
PRIVATE bool function_2982f0(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	if (actor->direction_locked)
		result = false;
	else
	{
		s_actor_looking_object *unit = actor_looking_object_get(actor->unit_index);
		if (unit->type == 0 && unit->movement_state == 5)
			result = false;
		else if (actor->field_xe428b1 >= 4 && actor->movement_aiming)
			result = false;
		else if (function_110ab0(actor->unit_index))
			result = false;
	}
	return result;
}

static inline real actor_looking_normalize3d(vector3f *vector)
{
	real magnitude = magnitude3d(vector);
	if (!(fabs(magnitude) < 0.0001f))
	{
		vector3f_scale(vector, 1.f / magnitude, vector);
		return magnitude;
	}
	return 0.f;
}

void rotate_vector_146320(vector3f *v, vector3f const *axis, real sine, real cosine); /* inline in src/unknown_146240.cpp */

/* function_1697c0 fills 0x5c bytes, all of them in the shared result type
   (include/unknown_0259a0.h); this file reads them through this
   wrapper */
struct s_collision_result_buffer_1697c0
{
	s_collision_result_1697c0 result;
};
// MATCH (was 24), M3 lane 3 r353. Five parts, each needed for the match:
// (1) the shared rotation's dot is spelled i, j, k (0x146320 matches in every spelling), which numbers the
// candidate's j ahead of its k (without it 253); (2) both draws pass the file and line, as most callers of the range
// draw do, which moves the up axis to a later global symbol (without it 6); (3) the seed pointer is a loop-top local
// used by both draws: it supplies the one extra symbol ahead of the rotations that earlier rounds only got from a
// redundant parenthesis pair, which left a late store of its own (without it 248); (4) the best vector is declared
// ahead of the best fraction, as retail stores the fraction's zero after the vector's three words (0x296ea0 to
// 0x296eae; without it 4); (5) the collision record and its NONE store come ahead of the ray, as retail's stores do
// (0x29720b ahead of 0x297215; without it 4). The earlier score notes are in git history.
// @retail 0x296e60
PRIVATE bool function_296e60(point3f const *origin, vector3f const *forward, bool test_collision,
	real yaw_lower, real yaw_upper, real pitch_lower, real pitch_upper, vector3f *direction)
{
	bool result = false;
	vector3f best_direction = *g_4687a8;
	real best_fraction = 0.f;
	bool clear;
	vector3f pitch_axis;
	vector3f_assign(&pitch_axis, -forward->j, forward->i, 0.f);
	if (actor_looking_normalize3d(&pitch_axis) == 0.f)
		pitch_axis = *g_4687ac;
	for (short attempt = 0; attempt < 10; ++attempt)
	{
		clear = true;
		dword *seed = &g_4e7408->unknown0;
		real yaw = function_259d0(seed, __FILE__, __LINE__, yaw_lower, yaw_upper);
		real pitch = function_259d0(seed, __FILE__, __LINE__, pitch_lower, pitch_upper);
		vector3f candidate = *forward;
		rotate_vector_146320(&candidate, &pitch_axis, (real)sin(pitch), (real)cos(pitch));
		rotate_vector_146320(&candidate, g_4687b0, (real)sin(yaw), (real)cos(yaw));
		if (test_collision)
		{
			s_collision_result_buffer_1697c0 collision;
			collision.result.unknown24 = NONE;
			vector3f ray;
			vector3f_scale(&candidate, 3.f, &ray);
			clear = !function_1697c0(0x10800001, origin, &ray, NONE, NONE, &collision.result);
			if (clear)
			{
				actor_looking_normalize3d(&candidate);
				*direction = candidate;
				result = true;
				break;
			}
			real fraction = *(real *)((byte *)&collision.result + 4);
			if (fraction > best_fraction)
			{
				best_fraction = fraction;
				best_direction = candidate;
			}
		}
	}
	if (!clear && best_fraction > 0.f)
	{
		actor_looking_normalize3d(&best_direction);
		*direction = best_direction;
		result = true;
	}
	/* Retail still draws ten samples when collision testing is disabled,
	   then returns false without writing the output vector. */
	return result;
}

/* The direction decoder has aiming and optional target-point outputs.
   A specification is a type followed by a 12-byte union. */
struct s_type_952051
{
	short type;
	short padding;
	union
	{
		long index;
		point3f point;
		vector3f vector;
	};
};

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
long function_baf80(long object_index);
void function_cafc0(long unit_index, point3f *position);
void function_1caa40(long object_index, point3f *position);
long function_1e1f20(long actor_index);
real function_30bf0(vector3f *v);

/* Dependencies not yet recovered; signatures follow retail's call sites. */
void function_caf60(long unit_index, point3f *position);
void function_1e3b00(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position);
void function_1fc710(long actor_index, point3f *position);
bool function_1ffbd0(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3);
bool __stdcall function_1ffe00(long actor_index, long object_index);

// score 72 (was 72): retail stores false into the returned flag at the two trailing case exits (cases 1 and 2,
// sharing the normalise-failure tail), its two flag homes are the other way round, and its weapon block keeps the
// direction in EDI and reloads the actor index; the forms tried follow.
// MiniMax G (11-18), at 175 (was 257): the player test of cases 1 and 6 is written with the == NONE arm
// first, which restores retail's case-1 block layout; the body is 1424 B against retail's 1444. Left: the two
// flags' byte homes are still swapped against retail's (the returned flag at +0x0a, the presence byte at +0x13),
// the two 0xcafc0 calls still sit side by side where retail keeps them apart, and the jump table sits 20 B early.
// Earlier 72 (was 257): every point-producing path now ends at aim_at_point, whose `if (aiming)` weapon block falls
// into the direction-from-actor code (round 264, below), which gives retail's block layout and its two separate
// 0xcafc0 blocks. Left: the result/point-valid byte homes are swapped, cases 1 and 2's trailing failure exits take the
// plain exit where retail stores result = false first, and the weapon block keeps the direction pointer in EBX where
// retail uses EDI and reloads the actor index for 0x1ffbd0.
// Earlier at 257: retail keeps case 1's and case 2's identical 0xcafc0 blocks inline where this build
// tail-merges them (that moves case 2's block and the direction chain's fall-through predecessor); retail's failure
// exit stores result = false (F+2, point-valid at F+3); the weapon block keeps the direction pointer in EBX where
// retail uses EDI and reloads the actor index. Round 209 (m3 lane 4) at the end of this note.
// MiniMax R (11-15), not kept (the merge measured 341 -> 340 fast, under the bar): reported 175 (was 257): case 1's and case 6's player test inverted, so the NONE arm comes
// first and retail's case-1 block layout returns (the body is 1424 B against retail's 1444). Left: retail keeps
// the non-NONE arm inline in both cases where this build keeps the NONE arm inline, this build's case 1 and
// case 6 copies of the 0xcafc0 call sit side by side where retail keeps them apart, the result/presence byte
// homes are still swapped (retail keeps the returned flag at F+2 and the presence byte at F+3), and the 0x1ffbd0
// call still holds the actor index in EDI where retail reloads it from the stack.
// MiniMax A (11-14, second pass): score 168 (was 177): the two flags are cleared in the order retail uses (the
// presence byte first), and the two trailing case exits clear both flags before leaving, which gives retail's
// byte homes (the returned flag at +0xa, the presence byte at +0x13). Left: retail keeps case 1's and case 2's
// byte-identical 0xcafc0 blocks apart where this build tail-merges them into one, so the body is 16 bytes short,
// and the 0x1e3b00 call of the direction chain still loads the object before its pushes and copies the output
// address, where retail loads the object after the third push and recomputes the address.
// MiniMax A (11-14): score 177 (was 257): case 1's player test inverted, so the NONE arm comes first, restores
// retail's case-1 block layout; the frame is 0x8c as retail's, the byte homes still differ (retail's returned
// flag at +0xa and its presence byte at +0x13, ours the other way round) and the two 0xcafc0 blocks are still
// merged into one. Forms tried and rejected this round: declaring the two bools in the other order and
// initialising them in the other order both leave the byte homes as they were (the compiler picks the homes
// itself), and the polarity retail uses (the non-NONE arm first, which keeps the two 0xcafc0 blocks apart)
// scores 257 at 1448 bytes, so the merged form stays.
// MiniMax G (11-13): no new form, no lower score (257): the diff re-read this round puts the first difference at the 0x1ffe00 call, which retail makes with both arguments on the stack where this build passes the first in a register; that callee is defined in src/unknown_1ff010.cpp, a file this lane may not edit, so the body stands.
// MiniMax H (11-13): no new form, no lower score (257).
// MiniMax E (11-16): 166 (was 257): the player test of cases 1 and 6 is written with retail's polarity (the
// == NONE test first, its je branch calling 0xcaf60, as retail's bytes show at 0x296b25 and 0x296c39), which
// keeps the two 0xcafc0 blocks apart as in retail; the two flags are then cleared in retail's order (the
// returned flag first, `point_valid = result = false`, so the prologue stores F+2 before F+3) and the two
// trailing case exits clear the returned flag before leaving, which gives retail's byte homes (the returned
// flag at F+2, the point-valid byte at F+3) and brings the body to 1428 bytes against retail's 1444. Left:
// retail keeps case 1's and case 2's byte-identical 0xcafc0 calls apart where this build tail-merges them
// into one, so the jump table sits earlier and every branch target differs. The forms this round that were
// not kept: case 6's player test with the other polarity (177), the point-valid store moved to the aim label
// (367), the shared point-valid store for cases 3/5/6 with cases 1 and 2 skipping it (366, and it cost the
// matched callers 0x297660, 0x297a50 and 0x2980d0 their match).
// MiniMax C (11-16): no new form, no lower score (257 plain, 341 on the reduced image): the frame agrees (0x8c) and
// what is left is the byte homes of the result and the point-valid flag plus the direction chain's fall-through
// predecessor, where retail enters case 2's remembered 0x1e3b00 block and ours falls into the merged 0xcafc0 block;
// the reduced image scores higher because the helper it calls is laid out differently in that build.
// Earlier at 257: frame 0x8c agrees; left: the result/point-valid byte homes and the direction chain's
// fall-through predecessor (retail: case 2's remembered 0x1e3b00 block; ours: the merged 0xcafc0 block).
// Round 176 (m3 lane 5, plain): case 1's object index local renamed 257 (same code: the merge is
// machine-level cross-jumping into whichever block is laid out before the chain); one case-2 object index for
// both arms, the aiming arm reassigning it through 0xbaf80, 298; `default: return result;` 298 (1464 B); case
// 6 reading specification->index at each use 257; case 2's prop reference in a named local used twice 257
// (both same code). Re-measured: const specification 257, const state and object views 257.
// MiniMax B (11-11): no new form, no lower score (257); the body is unchanged, and the grids listed above are exhausted.
// MiniMax G (11-11): no new form, no lower score (257); the two flags' byte homes are still swapped against
// retail's (the result byte and the presence byte), the three vector components still reach the stack homes in the
// order EAX/EDX/ECX where retail uses EAX/ECX/EDX, and our case 1 and case 2 blocks still cross-jump where retail
// keeps them apart; this round re-read the diff and the swapped homes follow from the order the two flags are
// written in, so the body stands.
// MiniMax H (11-11): no new form, no lower score (257); the two flags' byte homes are still swapped against retail's (the result byte and the presence byte), and our case 1 and case 2 blocks still cross-jump where retail keeps them apart, so the direction chain's layout predecessor stands.
// MiniMax B (11-12): no new form, no lower score (257): the two flags' byte homes are still swapped against
// retail's (the result byte and the presence byte), our case 1 and case 2 blocks still cross-jump where retail
// keeps them apart, and the direction chain's layout predecessor stands.
// Earlier 257 (was 257): frame 0x8c agrees; the result/point-valid byte homes, the direction chain's layout predecessor
// Earlier 257 (was 257): frame 0x8c agrees; the result/point-valid byte homes, the direction chain's layout predecessor
// (retail: case 2's remembered-prop 0x1e3b00 tail, which case 1's copy cross-jumps into) and the weapon path's registers differ.
// MiniMax D (11-10): no new form, no lower score (257).
// MiniMax E (11-06), at 257 (was 257): no new form lowered it. The result and point-valid byte
// homes are still swapped (ours writes the flag byte at esp+0x12, retail at esp+0x13), the three
// vector components reach the stack homes in the order eax/edx/ecx where retail uses eax/ecx/edx, and
// retail's class lookup block sits before our copy of the direction where ours follows it.
// Earlier at 276 (was 276): frame 0x8c agrees; result/point-valid byte roles, native point copies and shared case tails differ.
// Earlier at 322 (was 322): Round 32: the jump-table base and every internal jump still differ (our body is 1424 bytes
// against retail's 1444); retail keeps the shared direction/normalise/output chain between case 2 and case 1 and holds
// two copies of the remembered-prop code (case 1's copy cross-jumps into case 2's) where ours shares one block.
// Retail copies the marker position and the case 3 and 5 points as three dwords where ours copies three floats, and
// retail calls 0x1ffe00 with both arguments on the stack where our build passes the first in EAX (that callee is
// declared in src/unknown_1ff010.cpp, not this lane's file).
// Tried: struct-assignment point copies 360 (1388 bytes); duplicated remembered blocks with a separate fail exit 361;
// the shared chain moved inside the switch between cases 2 and 1 322 (byte-identical: the layout follows the flow
// graph, not the text); the chain written inside case 2 333; the marker position as a struct assignment 333 (the
// same addresses, the copied dwords in another register order); case 1's own remembered copy jumping into case 2's
// 1e3b00 call 379 (the prologue's register choice flips); the Boolean homes made retail's (point_valid set once at
// the aim-at-point label, `point_valid = result = false`) 321, restored because the gain is under 8.
// Earlier at 276 (was 276): frame 0x8c agrees; Boolean homes, point/case-tail transport and aiming workspace remain.
// Earlier: frame 0x8c and movement-record addressing agree; Boolean role homes and point/case-tail transport differ.
// frame 0x8c and movement-record addressing agree; Boolean role homes and point/case-tail transport differ.
// Boolean role homes and case-specific point/reference transport differ.
// Tried (fast control 446): case 2 before 1 450; one exit 416; both 420; result first 420; Boolean names 420;
// default first 420; field-derived indices at each use 420; object case before point/vector cases 409;
// result assigned from both normalization tests 397 (kept); that with case order and flag name 401; flag name 416;
// test results plus flag name 397; Boolean declarations reversed 414; tests plus reversed declarations 395 (restored).
// Chained Boolean defaults 395 (+0x3a first); with case 2 first 399; entry marker
// workspace 397, with chained defaults 395; complete point setters 336 (kept,
// retail length); with chained defaults 334 (extra two-point gain restored);
// those plus case order 339, plus entry marker 339.
// Uniform five-point memcpy producers 397; case 2 first 401; chained defaults
// 395; both 399. Uniform memmove producers with those forms 444/442/442/440.
// All shorter than retail; original setters, cases and defaults restored.
// Round 224: Native external point fields and byte result/point-valid, seven subsets
// 336/345/345/336/336/345/345; native points plus byte result/word point-valid 356. All source and
// record declarations restored.
// Round 224 continuation: Result-owned point publication at the common return, crossed with case-2-first/shared defaults/
// long result, eight forms 336/341/334/339/350/346/351/347. Two-point shared-default form rejected;
// original result, epilogue, cases, setters and full body restored.
// Lane T round 28 (older base): All eight ordinary/inline/noinline state-query/origin-output declaration
// pairs 446 (unchanged fast control 446; full baseline 445). All provider and
// consumer declarations restored; saved-register timing and Boolean defaults remain.
// Round 171: Native point origins 381/377/349/377/385/389/355/393; path record and late pointer 330/330;
// shared defaults 328 fast, 330 plain (below threshold); case 2 first 301 fast, 290 plain kept. Named last
// index is neutral and omitted. Boolean-role names 301/303/303/303; native origins on typed graph
// 375/375/308/375/379/387/322/389. Frame and movement addressing agree; Boolean role homes and point/case-tail
// transport remain.
// Round 398 (fast 301, full 290): direction/output/both setters; aiming-query scope with neither/direction/output/both; all with late origin
// 371/318/387/301/371/318/387/387; all restored.
// Native byte aiming/read-only specification/read-only state contracts, all seven subsets,
// 301 each (unchanged fast control 301); existing point setter force-inline declaration 301.
// Original contracts and body restored; full baseline remains 290.
// Round 246: Per-case short/int/long state; shared short/int/long state; early per-case/shared short state: 301/310/310/301/310/310/307/307.
// Each state value serves two tests; all signed widths preserve the native short domain.
// All trial forms restored; no candidate qualifies.
// Round 248: Common actor/weapon origin workspace with native/setter producer
// 322/314; with early point 322/314, early origin 322/314, both 322/314.
// All restored; fast control 301, plain baseline 290. Boolean roles and point/case transport remain.
// DH round 257: Shared case handle/receiver/both 301/301/301; byte result on each 310/310/310; both with
// short/long result 330/322. All restored; reduced control 301, full baseline 290.
// Round 424: selected-type-derived point presence in short/word/long/dword at entry
// 384/384/387/387; consumed directly at successful normalization 392/392/394/394.
// All restored; native result/point-valid homes and case-specific point transport remain.
// Round 436 (fast control 301, full 290): point-presence assigned after each successful
// point producer, bool/byte/word/long 310/310/368/364; assigned at the two
// geometry consumers 372/372/393/393. All nonexact presence-lifetime forms restored.
// Round 43: retail copies every point as dwords (struct assignment), not through float setters:
// all five as `point = ...;` plain 306 (aligned 248 -> 131, but 1388 bytes: the copies tail-merge and the
// remembered-prop/actor-direction tail moves after the last case), the state+0x30 copy alone 296, each other
// one alone 375-379 (fast); point_valid given a longer name 290 (homes unchanged).
// Round 29 (lane 11, plain checks; --fast reads 301): both state points as struct assignments 276 (kept;
// retail's `add edi, 0x10/0x30` copies); the state+0x30 one alone 296; on 276 the marker position as well 277
// (1416 bytes), case 3's point 289, case 5's point 293; point_valid renamed to sort after result 290 (on the
// old base, homes unchanged); the two bool declarations reversed 276, `point_valid = result = false` 278 (homes
// unchanged). Left: retail keeps result at the lower byte (0xa) and point_valid at 0xb, and writes the
// remembered-prop code once per case (case 1's copy re-tests state < 1 and cross-jumps into case 2's at the
// 0x1e3b00 call), where ours shares one label after the switch.
// Lane 14 r22 (plain checks): case 1 with its own remembered-prop copy (`state >= 1 && state <= 2`
// arm, then `state < 1 || unknown00 == NONE` to done) 309 (1496 B, no cross-jump); both cases with
// their own copy and no shared label 309; `bool result = false; bool point_valid = false;` 278;
// point_valid set once at the aim-at-point label instead of in cases 3/5/6 281 (1424 B; the Boolean
// homes become retail's: retail stores it at 0x296c67, where cases 3/5/6 jump and case 6 falls in,
// and cases 1/2 enter after the store); with that, `point_valid = result = false` 279 (the entry
// then agrees through both flag stores). Left: retail lays the remembered-prop, actor-direction,
// normalize, output and return code right after case 2 (case 1 cross-jumps into it, case 0 and 4
// into its normalize step) and the aim/weapon code after case 6; its failure exit stores
// result = false before returning.
// Lane 7 r99 (plain checks): remembered-prop code written in each of cases 1 and 2 (case 1 `state < 1 ||`),
// no shared label 288; the direction/normalize/output labels placed in the text after case 2 288 (identical:
// label order never matters, the layout follows the flow graph); plus the aim section as
// `if (aiming) { weapon; if (weapon != NONE) {...} }` 302 (weapon body falls through as in retail, but the
// direction chain moves to the end behind case 2's 0xcafc0 block); in-case direction copies plus
// `goto normalize_direction` 288 (merged back); remembered `if (!aiming) 0x1e3b00(); goto aim_at_point;` 302;
// case 2's non-aiming paths to the aim test 302 (VC threads `aiming`). VC picks one jump predecessor to fall
// into the direction chain and cross-jumps the others' identical tails into it afterwards; retail's pick is
// case 2's remembered 0x1e3b00 block (case 1's copy cross-jumps into it; the 0xcafc0 blocks stay apart).
// N round 257: Actual marker output at function/case/valid-reference/aiming lifetime, original/two-use marker-key observations 322/322/322/322/322/322/322/322.
// Original marker lifetime, key reads and complete body restored; fast control 322, full 276.
// Round 26 (m3 lane 2, plain): the marker position member by member 276 (same code); marker, case 3 and case 5
// points as struct assignments together 306 (1388 B); that with point_valid set once at the aim label 370 (0x297660
// 1); the remembered-prop test as `result = state->unknown00 != NONE; if (!result) goto done;` 375 (retail's
// failure exit, shared by the normalize failures, both remembered NONE tests and case 1's state < 1, stores
// result = false); point_valid renamed to sort after result 276 (homes unchanged).
// Lane 18 r14 (one-link LTCG env with 333 objects, exact for this function: env count 233 = check 276; the
// 0x1ffe00 call now pushes both arguments as in retail): the first difference is point_valid's byte (ours below
// result, retail above); eleven renames of either flag (a_, zz_, valid_point, has_point, success, found ...)
// leave the homes unchanged; `bool result = false; bool point_valid = false;` 235, point first 233, `point_valid =
// result = false` 235, flags before the actor lookup 235 / point first 233. Case 2 with its own remembered-prop
// copy (retail keeps two) 228 at 1484 B: retail's order up to its 0x1e3b00 call, but case 1's copy does not
// cross-jump into it, so the direction/output tail still follows the shared copy; the tail written inside case 2
// is byte-identical (228).
// Lane 13 r44 (plain): each case's remembered-prop branch as its own `else if` (case 1 `else if (reference->state >= 1
// && state->unknown00 != NONE)`, retail's re-test of state < 1) 309 at 1496 B (case 1's copy is retail's code, but
// ours passes &point to 0x1e3b00 twice through one register, `mov edi, ecx`, where retail recomputes `lea edi`
// in the merged tail, so the copies never cross-jump); with point_valid set at a label before aim_at_point 314 at
// 1452 B (0x2967b0 then takes the specification in ECX and 0x297a50/0x297660/0x2980d0 stop matching); with the
// marker, case 3 and case 5 points as struct assignments 261 (kept: retail's dword copies); with the weapon path
// as `if (weapon_index != NONE) { ... }` 257 (kept, one goto fewer); on 257: `point_valid = result = false` 259,
// separate initialised declarations 259, case 1's body under `if (reference)` 257 (same code), the aim test as
// `if (aiming) { ... }` 257 (same code); the struct copies and then-block on the shared label 324 (1380 B).
// Lane 13 r46 (plain): case 0's route records written in full 331 (1444 B, but the index is no longer re-read after
// 0x24590 as retail does); `point_valid = result = false` 259 (homes unchanged); weapon_index/origin in the weapon
// block 257, case 2's player test inverted 257, `if (!result || !point_valid) goto done;` 257 (all the same code).
// A compile-only screen shows two spilled bools take their bytes by usage weight (the more-referenced one gets the
// lower byte), not by name or declaration order: retail's result is the heavier one, ours point_valid (five case
// stores before cross-jumping), which is why setting point_valid once at the aim label gave retail's homes.
// Round 189 (m3 lane 3, fast, control 322): the two flags declared after the other locals, point_valid first and
// result last, result first and point_valid last 322 each (homes unchanged); `point_valid = result = false` with
// point_valid declared first 324 (only the entry store order flips); point_valid set once at a new label before the
// aim test 351, that with the reversed chain 349.
// Lane 13 r48 (fast; callers 0x297a50/0x297660/0x2980d0 stay matched): retail routes case 1/2's remembered NONE tests
// and case 1's `state < 1` to the exit that stores `result = 0` (ours: only the two normalize failures); `result =
// false;` before case 1's, case 2's or both trailing `goto done` 342 each (1404 B: the copies tail-merge, the
// 0x1ffe00 call loses its pushes); the remembered branch first (`if (state < 1 || state > 2) { if (unknown00 == NONE)
// goto done; ... }`) in case 2 341 (1404 B), in case 1 (`state < 1` to done first) 305 (1440 B), both 305; the
// object index read before 0x210850 in both remembered branches 309 (1444 B).
// Round 233: Both normalization producers with false-default positive assignment,
// bool/byte/short/long result: 267/263/380/372; provisional success with explicit unordered-safe
// failure correction: 260/266/287/287. Original result graph and complete body restored; narrow
// carriers retain frame 0x8c, wider carriers expand it to 0x90. Result/presence byte roles and
// shared case-tail predecessor remain.
// Round 243 (fast control 341/1404, full 257/1448): direct false admission returns for
// movement/pool/selected-reference/attention/object/default, actor admissions/all admissions
// 396/343/363/343/347/338/343/338. Three-point default forms rejected; all original exits,
// result producers and native point copies restored. Byte homes and direction-tail predecessor remain.
// Round 348: actual point presence true by default, cleared in direction-only cases,
// bool/byte/short/long 355/355/347/347; actual direction-only complement with
// false default 355/355/347/347. Calibrated fast control 258/1448 versus full
// 257/1448; all exact-only predicate-lifetime forms restored with original cases.
// Round 275 (fast control 341): Complementary failure result bool/byte/short/long,
// each with bool/byte point presence, 351/351/351/351/312/312/348/348; short failure
// plain 323 versus baseline 257. Original result, presence and full body restored.
// Round 469: Weapon-aim success-first/failure-first/two-use outcome/common failure join, bool/byte point presence: 270/264/265/258/270/264/265/258 (fast control 258). Original result graph and whole body restored; byte homes and case-tail predecessor remain.
// P264: complete direction/output library contracts, native+memcpy/native+memmove/
// memcpy+native/memcpy+memcpy/memcpy+memmove/memmove+native/memmove+memcpy/memmove+memmove
// 258/333/258/258/333/421/421/415 (fast control 258); original transfers and body restored.
// Round 137 (m3 lane 6, plain; --fast now scores the unchanged body 341 at 1404 bytes, so it cannot screen this
// one; 0x297a50/0x297660/0x2980d0 stay matched): retail's exit at 0x296d22 stores result = 0 and is reached from
// both remembered NONE tests, case 1's state < 1 and both normalize failures. A `failure: result = false; goto
// done;` label after the return taking all of them 257; only the two case exits 256; only the normalize failures
// 257; all of them with the normalize step as `if (!(normalize > 0)) goto failure; result = true;` 260;
// reference and state declared inside case 2's and case 1's own blocks 257.
// DH297: Eight complete direction/point/reference/object case-family orders
// 361/332/356/392/369/364/384/375 (fast control 341; full 257). The 0,4,3,5,2,1,6
// order is 360 plain at 1408/1444, rejected; original cases, predicates and full decoder restored.
// F336: Positive case-2/case-1 remembered-state nesting and normalized publication
// ownership, seven subsets, then positive result/presence with nested optional outputs:
// 341/341/341/341/341/341/341/341 (fast control 341; full 257). Complete original body restored.
// M325: Nullable actual point source, const/mutable pointers at entry/point/state/origin,
// 360 each (fast control 258, full 257); frame 0x90 and ECX specification lose three matched callers.
// NOT kept: unmatched pointer/presence form; original Boolean, frame, calls and whole body restored.
// Round 139 (m3 lane 6, plain): retail keeps case 2's 0xcafc0 block apart from case 1's (ours cross-jumps
// them) and case 1's remembered call jumps into case 2's after its third push. Case 1's object arm ending in
// `goto aim_at_point` like case 6 257 (identical code); point declared first 257; origin declared first 257;
// case 2's object index read from the reference at each use 257; the remembered `if (!aiming) { call; goto
// direction_from_actor; } goto local_254539;` in both cases 257.
// m3 lane 9 r76 (plain): case 2's remembered branch first (inverted state test) 257 (same code); with case 1 as
// `state < 1` exit then its remembered branch first 263 (1440 B); case 1's producers as case 6's form (one
// `goto aim_at_point` after the if/else) 257; case 2's non-aiming if/else swapped 257; `!aiming` first in cases 1
// and 6 257. Left: ours tail-merges case 1's and case 2's cafc0 blocks into the one that falls into the direction
// chain; retail keeps both inline (each `jmp` to the chain) and CSEs neither 0x1e3b00 `&point` (it recomputes `lea edi`).
// B386: Plain real-array direction-input/five-point-input/optional-output loops, subsets 1/2/4/3/5/6/7, then
// direct descending component index: 400/320/317/389/373/332/401/400 (fast control 258; full 257). Original
// record copies and body restored; byte homes and shared-tail predecessor remain.
// AC505: Existing remembered-point producer return at case 2/case 1/both
// consumers, separate then shared receiver lifetimes: 265/258/303/265/258/303;
// both case-owned receivers with byte/short presence 303/386 (fast control 258; full 257).
// NOT kept: ties/regressions; original point arguments, result graph and full body restored.
// Round 85 (m3 lane 12, plain): the weapon fallback as `vector3d_from_points3d(...); goto normalize_direction;` 283
// (1420 B); the output stores swapped 257; point_valid folded into the output test 257 (same code); point_valid set
// before the state lookup in cases 1 and 2 261; before the point copies in cases 3 and 5 257. Body unchanged.
// Round 60 (m3 lane 13, plain): the object index read from the reference at each use in both cases' object arms
// 257, case 2's player test as nested ifs with the `cafc0` call's own `goto direction_from_actor` 257, the
// remembered branches' `if (aiming)` jumping to `aim_at_point` with the weapon label dropped 257, case 2's aiming
// arm jumping straight to the weapon label 257 (all four byte-identical); the flags cleared in two statements 259.
// AC530: Reference lower-bound admission after the state query, byte/char/short/long
// 253/253/265/267; before the read-only query 279/279/296/296 (calibrated fast control 258).
// NOT kept: best gain five is below eight; predicate/observation forms need equality. Original
// reference observations and complete body restored; Boolean homes and shared-tail predecessor remain.
// P345: Movement/attention/object admission-produced return results, subsets
// 1/2/4/3/5/6/7 then separate false defaults: 378/335/335/369/369/323/358/356
// (reduced control 341; full 257). NOT kept: extra SETG/SETNE result stores absent from
// retail; original body restored; byte homes and direction-tail predecessor remain.
// M389: Both native normalization-return scalar receivers, local real/const-real/double/const-double
// 258/258/327/327; shared/test-owned real/const-real/double/const-double 258/258/327/327.
// NOT kept: one-use scalar/result residence did not match; double forms grow to 1480/1444.
// Original comparison producers, calls and complete body restored (fast control 258; full 257).
// DH374: Structured switch-failure breaks at case 0/2/1/5/6/default, both reference cases, then all failures:
// 258/258/258/258/258/258/258/258 (fast control 258; full 257).
// NOT kept: no byte match or eligible gain. Original single-exit decoder, case transfers,
// point/result/presence producers and full body restored; byte homes and remembered-tail predecessor remain.
// P345: Movement/attention/object admission-produced return results, subsets
// 1/2/4/3/5/6/7 then separate false defaults: 378/335/335/369/369/323/358/356
// (reduced control 341; full 257). NOT kept: extra SETG/SETNE result stores absent from
// retail; original body restored; byte homes and direction-tail predecessor remain.
// AC553: Existing actor/object getters forced/private-inline/external-inline, eight
// expansion/linkage pairs: 258 each (fast control 258; full 257). NOT kept: no
// native allocation change; original getter contracts and complete body restored.
// DL269: Shared post-dispatch origin selection and normalization, phase/entry/mutable
// origin pointer or native origin workspace, success-owned then guarded publication:
// 311/311/311/286/311/311/311/286 (fast control 258; full 257).
// NOT kept: every form regresses and shortens the body; original decoder restored.
// DH377: Successful dispatch breaks in cases 3/5/6/all three/1/2/both reference cases/all five:
// eight at 258 (fast control 258; full 257). NOT kept: identical code, no match or gain.
// Original success transfers and complete decoder restored; result/presence homes and shared-tail predecessor remain.
// DH383: Whole-decoder success default with false produced by every rejected dispatch,
// bool/byte/short/long, original comparison results 389/380/375/372; failure-only normalization
// 267/280/300/301. NOT kept: every full-graph lifetime regresses against calibrated 258 (full 257);
// original result/presence, all calls, cases and entire decoder restored.
// b5B (11-06) statement-by-statement walk against retail 0x2967b0-0x296d38, no source change: all seven
// cases, the jump-table order, every offset (0x5d0/0x5ec/0x26c/0x84/0x539/0x53a/0x50c+0x3c, 0x338/0x33c/0x340,
// 0x358/0x370, 0x18, 0x22c position), the signed short state tests (0x24: <1 / >2), the (1 << type) & 3 test on
// [object+0xaa] with the player_index [+0x13c] != NONE test, the 1ffbd0 argument list, comiss > 0.0 (jbe fails),
// the magnitude < 1.0 test (fld const; fcompi; jbe skips), and the optional outputs match retail; no float is
// rounded through fst/fstp, point - origin / point - position are subss in x, y, z order as in retail. No
// behaviour difference found. Only the point_valid/result stack homes (esp+0xa/0xb swapped) and the cross-jumped
// cafc0 blocks differ. Declaring point_valid first 341, separate initialisers 343/341 (fast control 341): dropped.
// Round 182 (m3 lane 4, plain; fast reads 341 at 1404 bytes; 0x297a50/0x297660/0x2980d0 stay matched): the two remembered
// blocks do not cross-jump because ours passes `&point` to 0x1e3b00 through one register (`mov edi, ecx` in case 2,
// `mov edi, eax` in case 1) where retail recomputes `lea edi` after the pushes, so case 1's copy can join case 2's
// after its differing push; the output argument as `(point3f *)point.n` 257 (diagnostic: same code, the address
// is one value). Also: the output test as two nested ifs 257; case 2's remembered branch after
// `if (state->unknown00 == NONE) goto done;` 257; the switch on a `short type` local 257; case 5 as a positive
// `if (attention_state > 0) { ... }` 257; case 2's marker declared with the function-scope locals 257 (all the same code).
// m3 lane 1 r85 (plain; 0x297a50/0x297660/0x2980d0 tracked): the remembered 0x1e3b00 output as `(point3f *)point.n`
// 257 (same code: ours still CSEs &point into EDI); cases 1 and 6's object point (cafc0/caf60/1caa40, one shape in
// retail) as one shared inline helper 398 (1296 B, the helper stays out of line: the inline budget is tight here), with
// a forceinline declaration 257 (same code); cases 3/5/6 ending in `break` with one `point_valid = true;` after the
// switch 368 (retail's byte homes, result low and point_valid high, but the specification moves to ECX and the three
// callers drop to 4/1/2), only cases 3 and 5 merged 354 (1404 B, same flip). Retail has the merged store and EAX.
// Lane 14 r81 (fast with 0x297a50/0x297660/0x2980d0 and every callee, 258 against the full 257; register-masked
// aligned count 110): the 0x1e3b00 reference argument cast to `point3f const *` 258 and the output as
// `(point3f *)&point.x` 258 (both same code: `&point` stays one value, `mov edi, ecx`); case 1's remembered test
// nested (`else if (state >= 1) { if (unknown00 == NONE) goto done; ...`) 258 (same code). Diagnostics, reverted:
// case 1's remembered branch removed 364 (1396 bytes); case 1's cafc0 call removed (caf60 only) 211 at 1408 bytes
// with the masked count 110 -> 24: the rest of the layout is then retail's (direction chain after case 2's
// remembered block) and only the result/point_valid homes and the weapon call's setup differ. So the merged cafc0
// tails of cases 1 and 2 set the layout. Matched 0x1b2770 calls 0x1e3b00 with the object load ahead of the pushes
// and a separate `lea edi` output (a different local). Here retail loads the object after the third push and
// recomputes `lea edi` for the same `&point`, which lets case 1's remembered copy join case 2's instead; ours loads
// the object first and copies the pushed address (`mov edi, ecx` / `mov edi, eax`).
// Round 111 (m3 lane 9, fast with 0x297a50/0x297660/0x2980d0 and every callee, control 258, full 257): `result = false;
// point_valid = false;` as two statements 260; same code: case 6's lookup with `NONE` for its second argument, the output
// test with `!= NULL`, the normalize tests as `0.f < function_30bf0(direction)`, the aim test as `if (aiming) goto ...; goto
// direction_from_actor;`; re-measured: case 1's remembered test nested (lane 14 r81) 258 (same code). The layout cause
// stays: retail's case 1 and case 2 0xcafc0 blocks are byte-identical (`lea eax, [esp + 0x14];
// mov ecx, ebx; call; jmp 0x296a18`) yet stay apart, and the direction chain follows case 2's 0x1e3b00 block, which case 1's
// copy joins after its third push because retail recomputes `lea edi` for the output and loads the object after the pushes;
// ours merges the two 0xcafc0 blocks into the one block that falls into the chain and passes &point to EDI by `mov edi, ecx`.
// MiniMax B (11-11): no new form, no lower score (257); retail's two byte homes are the result at +0x12 and the presence
// byte at +0x13 (the frame is 0x12 once the two pops are counted) and here they are the other way round, and both
// compiles reference them equally often, so the order follows the block layout.
// MiniMax A (11-12): no new form, no lower score: retail keeps case 2's block apart from case 1's where ours cross-jumps
// them, and the fast image builds the callee 0x1e1f20 differently, so the score it shows (341) is above the full build's.
// m3 lane 15 r79 (fast with 0x297a50/0x297660/0x2980d0 and every callee, control 258 = full 257; masked = aligned rows with
// registers and constants masked, 103): case 2's player arm as its own block with `goto direction_from_actor` 258; case 1's
// 1caa40 path first (`!((1 << type) & 3) || aiming`) 258; one function-scope object index for cases 1, 2 and 6 258;
// both remembered branches with the non-aiming 0x1e3b00 call first 258 (all same code, masked 103); the flags in one
// initialised declaration 260 (entry stores swap). Masked, what is left is the merged cafc0 blocks, the 0x1e3b00 setup
// (ours loads the object before the pushes and copies the output address, `mov edi, ecx`; retail loads it after the
// third push and recomputes `lea edi`, so case 1's copy can join case 2's) and the weapon call's actor reload.
// m3 lane 5 r181 (plain checks; 0x297a50, 0x297660 and 0x2980d0 MATCH in every form; base 257, aligned 68, masked 55).
// Lead (match-only, not kept): case 1's player test inverted (`if (object->player_index == NONE) caf60; else cafc0;`)
// 177 at 1424 B (aligned 27, masked 11): the direction chain then follows case 2's remembered 0x1e3b00 block and case 2
// keeps its own 0xcafc0 block as in retail, but case 1's 0xcafc0 block cross-jumps into case 2's (retail keeps it as case
// 1's fall-through, `je` to caf60); on it `result = false;` before the two trailing case `goto done`s 170 (aligned 18: the
// result/point_valid homes are then retail's), with `point_valid = result = false` 168 (1428 B, aligned 17, masked 11;
// diff in build/r181/lead-2967b0.patch of that round). Left on 168: case 1's merged 0xcafc0 block and the weapon block
// (retail loads the direction into EDI and reloads the actor index from its home for 0x1ffbd0; ours uses EBX and keeps
// the actor index in EDI). On 177/168: case 1's object arm ending in `goto aim_at_point`, its inner if/else as two ifs
// with their own gotos, case 2's player arm as its own block, case 2's player test inverted: all the same code; case 6's
// player test inverted 175; case 1's or case 2's or both object arms with their own vector3d_from_points3d and `goto
// normalize_direction` 168 (same code); the weapon calls through a forceinline helper taking a copy of the actor index
// (diagnostic) 168 (same code). Without the inversion (case 1 original): the result stores with `point_valid = result =
// false` 254; on that, case 1's 0x1caa40 path first, the own-direction arms and case 1's locals renamed 254 each (all the
// same code): only that test's polarity moves the layout. Case 6's player test inverted alone 257. Retail's two 0xcafc0 blocks are
// byte-identical (8d 44 24 14 8b cb e8), so the merge is decided by the block layout, not by the bytes.
// Later on the 168 form: case 6's player test inverted 166 (aligned 22: case 6's 0xcafc0 block moves out of line, a positional
// drop); the weapon block as `if (weapon_index == NONE) goto direction_from_actor;` 234 (1444 B, the chain moves back to the
// end); case 1 written before case 2 333; case 1 as a `state < 1` exit, then its remembered branch, then the object arm 194;
// the flags cleared in two statements 170; case 1's remembered test with its operands swapped 172. Same code as 168: case 1's
// 0x1caa40 path first, the aim test as `if (aiming) goto local_254539;`, a `failure:` label for the two result stores, the
// origin declared in the weapon block, case 2's remembered branch first, case 1's object test as nested ifs.
// P467: Missing-point true default, false at each original point producer,
// bool/byte/char/short/word/int/long/dword: 343/343/343/382/382/382/382/382
// (fast control 341; full 257). NOT kept: no equality or reduced gain; original decoder restored.
// P501: Standard whole-point transfer at five producers, state pair, all producers and optional publication:
// 346/341/306/345/341/379/332/338. NOT kept: Reduced control 341 differs from authoritative 257. Best plausible
// single-producer t03 scores 306 reduced but 299 plain at 1404/1444, so it regresses and shortens away from
// retail; every form restored. Original complete executable body restored.
// MiniMax A (11-14), NOT kept: 335 (was 341), a 6-point gain, under the 8-point bar for a function above 30.
// Round 105 (m3 lane 1, fast with 0x297a50/0x297660/0x2980d0 and every callee, control 258 = full 257): the remembered
// branch of cases 1 and 2 as one shared forced-inline helper (0x210850, then 0x1e3b00 unless aiming) 258 (same code: ours
// still loads the object before the pushes and copies &point into EDI); that helper returning false when aiming 258 (same
// code); point_valid set once at a label ahead of aim_at_point for cases 3/5/6 368 (the three callers drop to 4/1/2, as
// round 85 found); case 6's NONE compare with its operands swapped 258; case 2's body nested under a positive
// `field_x50962e != NONE` test 258 (all same code but the label form).
// MiniMax R (11-15), NOT kept: 340 (was 341), a 1-point gain, under the 8-point bar for a function above 30.
// MiniMax D (11-15): no new form, no lower score (257): the switch's branch into the table is laid out at a different offset from retail's and the table itself sits four bytes further along in our text.
// MiniMax E (11-16), NOT kept: 335 (was 341), a 6-point gain, under the 8-point bar for a function above 30.
// MiniMax D (11-16), NOT kept: 340 (was 341), a 1-point gain, under the 8-point bar for a function above 30.
// P590: Original six incoming parameter fixed bindings, complete bindings and
// parameter role identities: eight 258 (fast control 258; full 257). NOT kept:
// no exact result/presence homes or native case-two tail; original body restored.
// MiniMax S (11-16): no new form, no lower score (257): the instructions match one for one and only the branch
// targets differ, because this build lays the case blocks out in a far cold section where retail keeps them next
// to the function.
// M3 lane 4 r209 (fast with 0x297660/0x297a50/0x2980d0 and the callees 0x1ffe00/0x1e1f20; without the two callees the
// fast build reads 341 at 1404 bytes, with them 258 at 1448 as the full build): MiniMax E's three forms together (flags
// cleared `point_valid = result = false`, `result = false; goto done;` at the two trailing case exits, NONE-first player
// tests in cases 1 and 6) 166 (1428 bytes, aligned 28); with case 6's player test as on main 168 (aligned 19: only case
// 1's merged 0xcafc0 block and the weapon block's EBX/EDI left). On that 168 form: case 1 reading
// `reference->object_index` at each use 168, the weapon locals scoped in the weapon block 168, case 1 with its own prop
// pointer 168 (all same code: the merge is not operand identity), `point_valid = true;` ahead of case 1's
// `goto aim_at_point` (case 6's tail) 164 (aligned 25), the case 1/2 failure tails as `return false;` 188 (its own
// xor-al exit). Case 1's object arm in case 6's shape (all three calls then `goto aim_at_point`) on main's player test
// 255, on the 166 form 166 (same code); cases 1 and 6 through a shared object-point inline helper: plain inline 392
// (1300 bytes, kept out of line), forceinline 255, forceinline with the NONE-first test 166. None kept: each gain rests
// on forms kept only with a match.
// Shared recalled projection 311; shared direct-point cases 397; typed state point reads 258.
// Common prop lookup 416; explicit reference first 416; looking arm first 424;
// with shared direct-point cases 408; with typed state point reads 416 (reduced control 258).
// The common lookup forms shorten the body and change the specification argument's register.
// Round 415. case 2 state-admitted presence 278, case 1 state-admitted presence 265, both state-admitted 278, case
// 2 point-write presence 375, case 1 point-write presence 102, both point-written 390, case 1 point-written with
// case 2 state-admitted 213, case 1 state-admitted with case 2 point-written 348, case 1 reference-state snapshot
// 263, both reference-state snapshots 263. NOT kept: the two lower previews publish presence after the point calls
// instead of at the state test. The 102 form also falls short of retail length.
// Explicit live-state selection in cases 2, 1 and both 303/249/310.
// Early case-one lower bound 263. Unit-kind range in cases 2, 1, 6 and all
// 293/268/395/376. NOT kept: the 249 form reaches retail length but replaces
// the native signed range branches with equality branches and leaves the
// player-point blocks merged. Original complete body restored.
// Case 2 state local 258, case 1 state local 258, separate case states 258, separate
// case references 258, case 2 reference and state local 258, case 1 reference and state
// local 258, both case-local pairs 258, both pairs with read-only state 258.
// NOT kept: all tie the reduced control at 258. The player-point blocks still merge.
// MiniMax G (11-18), NOT kept: 340 (was 341), a 1-point gain, under the 8-point bar for a function above 30.
// Round 264 (m3 lane 3; fast with 0x297660, 0x297a50, 0x2980d0 and the callees 0x1ffe00, 0x1e1f20, which reads the
// full build's count; control 258): the weapon block moved after the return (label order only) 258 (same code); the
// remembered branches as `if (!aiming) 0x1e3b00(...); goto aim_at_point;` (no weapon label) 258 (same code); on it
// case 2's non-aiming object arm `goto aim_at_point`, case 1's object arm as if/else ending `goto aim_at_point` (case
// 6's shape) and the aim test as `if (aiming) { weapon block }` falling into the direction code 73 fast, 72 plain
// (1436 bytes; kept: it removes the direction and weapon labels and six gotos). On 73: `point_valid = result = false`
// 75; `result = false;` before cases 1 and 2's trailing `goto done` 38 (1440 bytes); both 36 fast, 33 in the full
// image (aligned 9: only the weapon block's EBX/EDI is left). On 36, same code each: the weapon index and origin
// scoped in the weapon block; the 0x1ffbd0 result assigned inside its test; `aiming && (weapon_index = ...) != NONE`;
// the fallback as `if (result) goto output_point;`; the fallback's test after its block; the actor index for 0x1ffbd0
// read once through its address; a local copy of the actor index for 0x1e1f20/0x1fc710; those two calls through a
// forceinline helper returning the weapon index. The permuter cannot search this function (its reduced image reads
// 310 on the 36 form).
// Separate remembered input in cases 2/1/both: 309/308/343. Case-local in-place
// remembered point in cases 2/1/both: 338/337/399. Case-local player point in
// cases 2/1: 313/203 (preview control 258). NOT kept: the 203 form adds a one-use
// point copy, enlarges the frame, and grows to 1464 bytes against retail's 1444.
// The adjacent Boolean homes and shared direction tail still differ.
// M3 lane 16 r142 (fast with 0x297660/0x297a50/0x2980d0 and the callees 0x1ffe00/0x1e1f20, all MATCH; control 73, full 72):
// diagnostic, round 264's redundant `result = false;` before the two trailing case `goto done`s re-measured 38 (1440 B: the
// flag homes become retail's, only the init store order and the weapon block's EBX/EDI are left); the remembered-point test
// held in `result` (`result = state->unknown00 != NONE; if (result)`, case 1 with its `state >= 1 &&`) 259 (1456 B); every
// `goto done` as `return result;` with no label 383 (1428 B); only the two trailing case exits as `return result;` 166 (1448
// B); the two flags initialised at their declarations 75. In retail's weapon block the actor index rides in EDI for 0x1e1f20
// and 0x1fc710 only, then EDI takes the direction and the actor index is reloaded from its home between the pushes for
// 0x1ffbd0 (EBX unused there); ours keeps the actor index in EDI and gives the direction EBX.
// Direct failure and success returns 394; common switch exit 73; shared weapon normalization 107;
// positive normalize branch 91; named normalized length 73; shared weapon normalization with separate
// flag defaults 109; nested point-publication guards 77; common switch exit and combined normalize guards 73.
// Reduced control 73; the swapped Boolean homes and aiming registers persist.
// M3 lane 10 r131 (fast with 0x296e60, 0x297660, 0x297a50, 0x297d30, 0x2980d0, 0x298370 and the callees 0x1ffe00 and
// 0x1e1f20, the three callers MATCH in every form; control 73). Round 264's lead rebuilt 36 (1440 B). Reading of its
// leftover: retail loads the actor index into EDI for the 0x1e1f20 and 0x1fc710 calls only, gives EDI to the direction
// right after 0x1fc710 and reads the actor index for 0x1ffbd0 from its stack home (`mov eax, [esp + 0xbc]`, hoisted
// between the pushes to where EAX is free); ours serves all three calls from EDI and gives the direction EBX. Retail's
// other two 0x1ffbd0 calls (in 0x1fc7e0) set the register argument up last, so the parameter order is right.
// Diagnostic, reverted at once (a forbidden form): on the lead, a volatile read of the parameter at the 0x1ffbd0 call is
// a byte match in the fast and in the plain check, so the third read kept apart from the first two is all that is left.
// Forms on the lead that compile to the lead's code (36): the first two calls through a forceinline helper with an
// unsigned parameter, or one taking `long const *`; 0x1ffbd0 through a forceinline wrapper taking the index by value, or
// taking a one-member aggregate built from it or cast from the parameter's address; the first two calls, or all three,
// through `long const &` or `long const *` bound to the parameter; one read through `long const *actor_reference =
// &actor_index` at the actor lookup, at 0x1e1f20, at 0x1fc710 or at 0x1ffbd0 (forwarded each time); the third argument
// as `*(long const *)(void const *)&actor_index` or `*(dword const *)&actor_index`; a local copy of the direction for
// the weapon block; the fallback's difference written component by component; `if (weapon_index != NONE)` repeated
// around the 0x1ffbd0 call; that call inside `do { } while (false)` or a one-pass barrel loop. Other forms on the lead:
// the flag argument as `!aiming` 69 (1452 B); the barrel as `aiming ? 0 : 1` 66 (1452 B); the third argument as
// `aiming ? actor_index : NONE` 84 (1456 B); the third argument rebuilt from its two halves 397 (1468 B). Diagnostics on
// the lead, reverted: the third use removed 30 (the direction then takes EDI, so the allocator reuses EDI once the copy
// is dead); `if (aiming)` repeated around the 0x1ffbd0 call 65 (a real block boundary does not end the copy); the
// parameter's address passed to a call on the default path 427 (1500 B: every use then reads the home, the first two
// and case 0's as well, so retail's parameter is not address-escaped); one more direction use in the fallback 48 or
// after the aim call 58 (the direction stays in EBX: not a use-count tie).
// MiniMax A (11-19): score 36 (was 72): retail has two exit blocks, the plain one at 0x296aaa that returns the
// result flag and the failure one at 0x296d22 that stores 0 to the result flag before returning it, and the
// failure block is reached from the two remembered-branch failures (0x2969e0 and 0x296ae3) and from the two
// normalize failures (0x296a6a and 0x296d16), while this source has one `done` label, so the failure paths
// never stored the flag and the two Boolean homes came out the wrong way round (this build's result flag
// landed above the presence byte). Storing the flag on the four failure exits as retail does - `result =
// false;` before the trailing `goto done` of cases 1 and 2 and before the two normalize failures - gives
// retail's homes, and `point_valid = result = false` at the entry gives retail's store order (the result
// flag first). Round 264's diagnostic measured the same idea at 38 and called it a diagnostic; it is retail's
// own failure block, so it is kept here. The matched neighbours 0x297a50, 0x297660 and 0x2980d0 stay matched
// and every other function of the queue keeps its score. What is left is one instruction: the body matches
// retail's instruction for instruction up to the weapon block, where retail loads the direction into EDI and
// reloads the actor index from its home (`mov eax, dword ptr [esp + 0xbc]`, 7 bytes) for the 0x1ffbd0
// argument, while this build keeps the actor index in EDI (`mov eax, edi`, 2 bytes) and gives the direction
// EBX; that five-byte difference makes the body 1440 bytes against retail's 1444, so the jump table sits four
// bytes earlier and the branches to the failure block name a different address. The forms tried for it (the
// weapon locals scoped in the block, the 0x1ffbd0 result assigned inside its test, `aiming && (weapon_index =
// ...) != NONE`, the fallback as `if (result) goto output_point;`, the actor index read through its address, a
// local copy of the actor index, the two calls through a forceinline helper, a local for the direction pointer)
// all compile to the same code, so this is the register allocator's choice and not the source's. A full-image
// permuter run on this body was stopped at its time limit without scoring a variant (baseline 33 differing
// instructions in the full image; the reduced image cannot score this function at all, as it builds it 36
// bytes shorter there). The two 0xcafc0 blocks now match again.
// MiniMax A (11-19), NOT kept: 340 (was 341), a 1-point gain, under the 8-point bar for a function above 30.
// M3 lane 10 r131 (coordinator, 11-20): MATCH. Retail's failure-block stores (`result = false;` before the trailing
// `goto done` of cases 2 and 1, `point_valid = result = false` at entry) plus one read of the actor_index parameter
// through its address for the 0x1ffbd0 argument, which retail reloads from its home there.
// @retail 0x2967b0
PRIVATE bool function_2967b0(long actor_index, s_type_952051 *specification,
	bool aiming, vector3f *direction, bool *has_target_point, point3f *arg_0e6828)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result;
	bool point_valid;
	point_valid = result = false;
	point3f point;
	s_prop_datum *reference;
	s_type_5cfb45 *state;
	long weapon_index;
	point3f origin;

	switch (specification->type)
	{
	case 0:
	{
		if (!actor->movement_aiming)
			goto done;
		*direction = actor->field_x6d9d38;
		if (function_1f8660(actor_index) && actor->object_index == NONE &&
			actor->field_xe428b1 == 4 && actor->records_50c.index < actor->records_50c.count - 1 &&
			magnitude3d(&actor->field_x6d9d38) < 1.f)
		{
			s_path_records_2967b0 const *route = &actor->records_50c;
			function_210be0(&route->points[route->index].node,
				&route->points[route->index + 1].node, direction);
		}
		goto normalize_direction;
	}

	case 2:
		if (actor->field_x50962e == NONE)
			goto done;
		reference = prop_ref_get(actor->field_x50962e);
		state = function_25d690(reference);
		point_valid = true;
		if (reference->state >= 1 && reference->state <= 2)
		{
			if (aiming)
			{
				long object_index = function_baf80(reference->object_index);
				if (!actor->target_marker_valid)
				{
					function_1ffe00(actor_index, object_index);
					actor->target_marker_valid = true;
				}
				s_object_marker marker;
				if (actor->target_marker && function_b8d30(object_index, actor->target_marker, &marker, 1, false))
					point = marker.matrix.position;
				else
					point = *(point3f *)((byte *)state + 0x10);
				goto aim_at_point;
			}
			long object_index = reference->object_index;
			s_actor_looking_object *object = actor_looking_object_get(object_index);
			if (((1 << object->type) & 3) && object->player_index != NONE)
				function_cafc0(object_index, &point);
			else
				point = *(point3f *)((byte *)state + 0x30);
			goto aim_at_point;
		}
		else if (state->unknown00 != NONE)
		{
			function_210850((s_type_c3b527 const *)&state->unknown48, &point);
			if (!aiming)
				function_1e3b00(reference->object_index, 1, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case 1:
		reference = (s_prop_datum *)record_pool_lookup(g_502418, specification->index);
		if (!reference)
			goto done;
		state = function_25d690(reference);
		point_valid = true;
		if (reference->state >= 1 && reference->state <= 2)
		{
			long object_index = reference->object_index;
			s_actor_looking_object *object = actor_looking_object_get(object_index);
			if (((1 << object->type) & 3) && !aiming)
			{
				if (object->player_index != NONE)
					function_cafc0(object_index, &point);
				else
					function_caf60(object_index, &point);
			}
			else
				function_1caa40(object_index, &point);
			goto aim_at_point;
		}
		else if (reference->state >= 1 && state->unknown00 != NONE)
		{
			function_210850((s_type_c3b527 const *)&state->unknown48, &point);
			if (!aiming)
				function_1e3b00(reference->object_index, 1, &point, NULL, NULL, &point);
			goto aim_at_point;
		}
		result = false;
		goto done;

	case 3:
		point = specification->point;
		point_valid = true;
		goto aim_at_point;

	case 4:
		*direction = specification->vector;
		goto normalize_direction;

	case 5:
		if (actor->attention_state <= 0)
			goto done;
		point = actor->attention_point;
		point_valid = true;
		goto aim_at_point;

	case 6:
		{
			long object_index = specification->index;
			if (object_index == actor->unit_index)
				goto done;
			s_actor_looking_object *object = (s_actor_looking_object *)function_badc0(object_index, 0xffffffff);
			if (!object)
				goto done;
			if (((1 << object->type) & 3) && !aiming)
			{
				if (object->player_index != NONE)
					function_cafc0(object_index, &point);
				else
					function_caf60(object_index, &point);
			}
			else
				function_1caa40(object_index, &point);
			point_valid = true;
			goto aim_at_point;
		}
	default:
		goto done;
	}

aim_at_point:
	if (aiming)
	{
		weapon_index = function_1e1f20(actor_index);
		if (weapon_index != NONE)
		{
			function_1fc710(actor_index, &origin);
			// One volatile read of the parameter: retail reloads actor_index from its stack home for this argument.
			result = function_1ffbd0(*(long const volatile *)&actor_index, weapon_index, 0, &origin, &point, false, direction,
				NULL, NULL, NULL, NULL);
			if (!result)
			{
				vector3d_from_points3d(&origin, &point, direction);
				result = function_30bf0(direction) > 0.f;
				if (!result)
					goto done;
			}
			goto output_point;
		}
	}
	vector3d_from_points3d(&actor->position, &point, direction);
normalize_direction:
	result = function_30bf0(direction) > 0.f;
	if (!result)
		goto done;
	if (!point_valid)
		goto done;
output_point:
	if (has_target_point && arg_0e6828)
	{
		*has_target_point = true;
		*arg_0e6828 = point;
	}
done:
	return result;
}

// @retail 0x296580
void function_296580(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (actor->aiming_direction_type == 0 && !actor_looking_get(actor_index)->path_active)
	{
		actor->aiming_mode = 0;
		return;
	}
	if (actor->aiming_mode >= 3 &&
		function_2967b0(actor_index, (s_type_952051 *)&actor->aiming_direction_type,
			true, &actor->movement_aiming_direction, NULL, NULL))
		actor->movement_aiming_valid = true;
	else
		actor->movement_aiming_valid = false;
}

real function_11cc90(vector2f const *a, vector2f const *b);
/* Retail's clamped arccos helper; its implementation is outside this file. */
real function_50650(real cosine);

/* Name inferred from the yaw/pitch tests. Failure to decode or normalize
   leaves the direction accepted, as does the actor's bypass flag. */
// @retail 0x297a50
PRIVATE bool function_297a50(long actor_index, bool aiming, s_type_952051 *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = true;
	s_actor_looking_properties *properties = function_1e5160(actor->character_definition_index);
	if (actor->unrestricted_looking)
		return result;
	vector3f direction;
	if (properties && function_2967b0(actor_index, specification, aiming, &direction, NULL, NULL))
	{
		vector3f forward = actor->forward;
		forward.k = 0.f;
		vector3f horizontal = direction;
		horizontal.k = 0.f;
		if (function_30bf0(&horizontal) != 0.f && function_30bf0(&forward) != 0.f)
		{
			real cosine = dot3f(&horizontal, &direction);
			cosine = cosine < -1.f ? -1.f : (cosine > 1.f ? 1.f : cosine);
			real pitch = function_50650(cosine);
			if (direction.k < 0.f)
				pitch = 0.f - pitch;
			real yaw = function_11cc90((vector2f *)&forward, (vector2f *)&horizontal);
			if (aiming)
			{
				if (fabs(yaw) > properties->aiming_yaw + 0.01 || fabs(pitch) > properties->aiming_pitch + 0.01)
					result = false;
			}
			else if (fabs(yaw) > properties->looking_yaw + 0.01 || fabs(pitch) > properties->looking_pitch + 0.01)
				result = false;
		}
	}
	return result;
}

/* Values assigned by retail startup initializers 378620, 378680, 3786a0. */
real g_55e5bc, g_55e5c8, g_55e5cc;
static bool const initialize_actor_look_limits =
	(g_55e5bc = 0.17453292f,
	 g_55e5c8 = 0.17453292f,
	 g_55e5cc = 0.08726646f, true);

// @retail 0x297660
PRIVATE bool function_297660(long actor_index, bool use_aiming_direction, bool use_character_bounds,
	s_type_952051 *specification)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	bool result = false;
	real yaw_lower = 0.f, yaw_upper = 0.f, pitch_lower = 0.f, pitch_upper = 0.f;
	real scale = 1.f;
	s_actor_looking_properties *properties = function_1e5160(actor->character_definition_index);
	if (properties)
	{
		vector3f base;
		if (actor->look_range_state > 1)
			scale = 0.6f;
		if (use_character_bounds)
		{
			base = actor->forward;
			base.k = 0.f;
			if (function_30bf0(&base) == 0.f)
				base = *g_4687a8;
			real yaw = properties->aiming_yaw * scale;
			yaw_upper = yaw;
			yaw_lower = 0.f - yaw;
			real minimum = 0.f - g_55e5bc;
			real pitch = properties->aiming_pitch * scale;
			real lower = 0.f - pitch;
			pitch_lower = minimum > lower ? minimum : lower;
			pitch_upper = g_55e5bc > pitch ? pitch : g_55e5bc;
		}
		else
		{
			if (use_aiming_direction)
				base = actor->field_xe66477;
			else if (!function_2967b0(actor_index,
				(s_type_952051 *)&actor->idle_aiming_direction_type, false, &base, NULL, NULL))
				base = actor->forward;
			vector3f horizontal = base;
			horizontal.k = 0.f;
			if (function_30bf0(&horizontal) != 0.f)
			{
				vector3f aiming_horizontal = actor->field_xe66477;
				aiming_horizontal.k = 0.f;
				if (function_30bf0(&aiming_horizontal) != 0.f)
				{
					real *angles = actor->field_xe428b1 == 4 ? &properties->moving_aiming_angle : &properties->idle_aiming_angle;
					if (use_aiming_direction)
					{
						yaw_lower = 0.f - angles[0];
						yaw_upper = angles[1];
						pitch_lower = -0.17453292f;
						pitch_upper = 0.17453292f;
					}
					else
					{
						real yaw = function_11cc90((vector2f *)&aiming_horizontal, (vector2f *)&horizontal);
						real cosine = dot3f(&horizontal, &base);
						cosine = cosine < -1.f ? -1.f : (cosine > 1.f ? 1.f : cosine);
						real pitch = function_50650(cosine);
						if (base.k < 0.f)
							pitch = 0.f - pitch;
						real yaw_minimum = yaw - g_55e5c8;
						real yaw_maximum = yaw + g_55e5c8;
						real pitch_minimum = pitch - g_55e5cc;
						real pitch_maximum = pitch + g_55e5cc;
						real yaw_limit = angles[0] * scale;
						real negative_yaw_limit = 0.f - yaw_limit;
						if (!(yaw_minimum > negative_yaw_limit))
							yaw_minimum = negative_yaw_limit;
						if (yaw_maximum > yaw_limit)
							yaw_maximum = yaw_limit;
						real pitch_lower_limit = scale * -0.17453292f;
						if (!(pitch_minimum > pitch_lower_limit))
							pitch_minimum = pitch_lower_limit;
						real pitch_upper_limit = scale * 0.17453292f;
						if (pitch_maximum > pitch_upper_limit)
							pitch_maximum = pitch_upper_limit;
						yaw_lower = yaw_minimum - yaw;
						yaw_upper = yaw_maximum - yaw;
						pitch_lower = pitch_minimum - pitch;
						pitch_upper = pitch_maximum - pitch;
					}
				}
			}
		}
		specification->type = 4;
		result = function_296e60(&actor->position, &base, true,
			yaw_lower, yaw_upper, pitch_lower, pitch_upper, &specification->vector);
	}
	if (!result)
	{
		specification->type = 4;
		specification->vector = actor->forward;
	}
	return result;
}

struct s_actor_looking_structure_view
{
	byte unknown000[0xc4];
	long pathfinding_count;
	s_pathfinding_data *pathfinding;
};

/* Name inferred from the path traces and the idle-direction caller. */
// score 4 (was 13): the rotation is the shared one 0x296e60 and 0x146320 inline, called at the site on a named
// angle as 0x296e60 calls it, and the structure global is read at each of its two uses; left are two operand sides
// in the rotation's cross terms: cross k's `v.i * axis.j` (retail loads axis j first) and cross i's `axis.j * v.k`
// (retail loads v.k first). The operand ranking puts the rotation's v.i above axis j and axis j level with v.k.
// Earlier first line: the rotation's dot and the score are written and grouped in the order retail adds them
// (j and i products first, then k; i and k first, then j); left are three operand swaps inside a pair, each
// rank-driven: the dot's first add (ours i + j), the j row's first add (ours projection term first) and the
// score's first add (ours k + i). Earlier first line: only rank-driven operand orders remain: the rotation dot
// (retail j,i,k with axis j loaded before the copy), the axis-j-first cross product and the score sum (retail i,k,j).
// counter homes, candidate cursor and expanded rotation scheduling differ.
// entry result order now agrees; loop homes, rotation scalar scheduling and return tail remain.
// Result first 139; existing angular wrapper 468; vector producer 261; both 466;
// native header/body induction with those producers 137/468/266/466.
// Separate forced angular declaration 78/265/85/270; earlier cursor step 88;
// real indexed candidate producer 80, kept at 924/924 bytes after plain confirmation.
// The 78 form retains the old comma-stepped loop and is not kept.
// Angle ordinal renamed, candidate ordinal renamed, both renamed and candidate declared first 80 each;
// candidate/trace scope, entry trace, entry horizontal, all entry workspaces and workspace names 80 each;
// single short ordinal 137; single long ordinal 198; declaration-time path pointer 214;
// int angle ordinal 80; two long ordinals 214; two int ordinals 214. Counter homes, rotation schedule and tail remain.
// Round 162: native trace record 80; full candidate workspace with native/original trace 226/226;
// native trace with direct array consumers 149; native trace with candidate/all vector copies 80/150;
// original trace with candidate/all intrinsic copies 80/150. Both ordinals and all original code restored.
// Existing sine/cosine rotation consumer: named angle 144; sine/cosine locals 80;
// cosine first 86; trig before candidate 80; fraction after rotation 154;
// angle ordinal stepped at last use 156; both shared dot products 144 (regrouped,
// exact-match-only); immediate successful publication return 224. Restored.
// Round 262: pointer-bounded candidate traversal (< / != end), both ordinals 164/164;
// sole angle ordinal on those traversals 191/191; full-width best index 153;
// post-query fraction producer 111; selected-index publication first 82;
// conditional lower-bound update then fraction product 91. Original body restored.
// Round 246: Actual candidate workspace/staged candidate dot/staged selected dot, seven combinations: 211/68/215/84/215/150/211/226.
// Eighth form adds native byte success storage to the complete candidate/score form.
// Kept t02, plain 68; original helper bodies and logical call inputs retained.
// Round 95: projection-first helper with scalar cross terms 51 (kept); score via dot3f 59
// (cursor +0x70 as retail); pointer/index mixes per use 28-141; single short counter with the
// pointer kept 139 (928 bytes); all uses indexed + single counter 33, with the score written out
// i,k,j/i,j,k/k,i,j 25 and j,i,k/j,k,i/k,j,i 23 (kept j,k,i, as the test below), statements 143,
// i+(k+j) 126; named sine/cosine = wrapper; helper parameter order, written operand orders and
// dot term order 23 each; dot3f in the helper 144; cross3f 58.
// Round 204: Rotation projection/cross producers: shared cross/staged cross 156/156; shared projection
// alone/with cross/with staged cross 142/149/149; same-order staged projection alone/with cross/with staged
// cross 139/82/82. Counter/cursor homes and scalar schedule remain; original helper, include set and body
// restored.
// Round 97: helper products written axis-j-first in the dot and cross k as retail computes them 23 (identical
// code); one extra float tuple at entry/at the loop top 48/48 (only the selected-direction sum rotates);
// the axis read once through a local before the loop 70; fraction default before the copy 23; horizontal
// forward as an initializer 199; forceinline in-place helper 23.
// Round 100: score as dot3f(&forward, &directions[i]) 33 (moves the rotation's axis loads ahead of the
// copy, as retail, but flips other product operands); the existing cross-file rotation helpers with
// sine/cosine arguments (cross-first scalars / dot3f with a cross vector) 146/140; the candidate array
// declared before forward 23; forward copied member-wise 199.
// Round 27: fraction as a ternary after the query 144; `1 - cosine` named in the helper 23; cross terms
// before the projection 158 (931 bytes); the 0.6 clamp as an if statement 141 (927 bytes); the dot in its
// own local beside the score 33.
// Round 121: score written forward-first (j,k,i) 23 (same code) / forward-first i,k,j 25; helper with cross i
// before the projection (0x170d70's order) 23; cross terms in a vector3f local 62; the dot named before the
// projection 23.
// Round 73: all-component/axis-only/vector-only/score array views 23/23/23/23; both dot views 39;
// candidate reference 139; reused axis-j scalar 158; staged projection j,i,k/j,k,i/i,j,k/i,k,j
// 60/146/32/21; two-stage projection j,i/i,k/i,j/k,j/k,i/j,k 31/22/31/32/22/32;
// two-stage loop score 124. A 2400 s permuter startup timed out before its baseline. Restored.
// Round 58: forward's k cleared through an inline pointer helper with the score as written 27, written i,k,j / k,i,j / k,j,i 21
// (the selected-direction sum becomes retail's, the loop score j,k,i; one-caller helper, -2, not kept); a named forward.j at the score
// 69; score via dot3f 33; named direction i/j/k at the score 124/128/142 (928 bytes); pointers to forward's i/j/k at the score 23/25/33,
// to the direction's i/j/k 33/33/33. Compile-only rotation region (control 15): 432 statement and sum orders, 270 score/selected/helper
// combinations and 577 one-use named leaves: none below 15, dot stays k,j,i. Pointers to fields in the helper (per use, 5,250-step search) do
// move the dot to retail's j,i,k: compile-only 9, real 17 at best (pointers at all uses but the dot's j and k vector terms, the axis j of
// cross i, the axis k of cross j and the i and k result rows; mixed per use, not kept), its 24 one-use neighbours none lower; left there the
// axis j load ahead of the copy and the score's order; other searches real 25/25/135 (928 bytes). Pointers at every use of axis i+j 29, axis
// k+vector j+k 127, axis k+vector j+i 128, axis k+i+vector i 139, axis j+vector j 33, axis j+vector k 29, vector k+axis j 31, axis k 138,
// axis j 140, axis j+k 144, all of the axis 61 (928 bytes where a three-figure count). The score i,k,j never appeared in about 2,300 compile-only forms.
// Round 159 (fast; one plain control agreed): rotation with a separate result parameter, same pointer passed twice 68; copy inside the helper with separate input
// and output 478 (660 bytes); score `dot3f(&directions[i], &forward)` 33; named angle with sine and cosine passed to the in-place
// helper 146 (927 bytes); axis local in the loop body with the fraction before the copy 174 (910 bytes); `dot3f(axis, vector)` in
// the helper plus the dot3f score 142 (926 bytes).
// Round 86 (fast): k identity locals, k = 1..8, on the forward vector 33 at k = 1 and 23 otherwise; of the actor 141 (927 bytes); of the
// axis in the helper 61/61/61/173/173/173/83/61; of the helper's vector 23 each; on the call's axis argument 173/173/61/61/61/61/83/61; on its
// vector argument 23 each. Compile-only (register-mapped rotation region, control 15): real chains on cosine, sine and projection and
// axis chains for the dot or the cross only, none below 15; axis components in named reals, six orders, 46-81. Retail's axis j reads lead two
// products, an order the plain field reads have not given.
// Source forms (fast): fraction declared before the copy and set after the rotate 136 (927 bytes); `best_score < score` 23; the clamp as
// `score < 0.6f` 23; the angle named before the copy 33; the selected test as `dot < 0.7f` 23.
// Round 99 (m3 lane 12, fast): both 0x26c590 calls through its real signature instead of the header's
// compatibility overload 39 (first call only 39, loop call only 23, same code); the candidate copy as memcpy
// 82; sinf/cosf in the angle helper 145 (928 bytes). Diagnostics: the candidate not passed to 0x26c590 43, nor
// to 0x2105b0 74 (axis j still loaded after the copy, so the candidate's escape is not what orders it).
// Round 140 (m3 lane 7): the existing cross-file forceinline rotate_direction (0x1ecf50's file) with a named
// angle 33 (plain; the rotation block is byte-identical to ours, only the selected-direction test flips, so
// cross-module inlining does not set the ranks); the helper writing a result vector copied back 203; the
// vector's i, j, k named in the helper everywhere 243, everywhere but the dot 150; the axis's i, j, k named
// 233; both named 216. Diagnostics (fast, same code): forward and the candidate array renamed.
// Round 91 (m3 lane 11, fast): explicit parentheses are honoured. The loop score as `(i + k) + j` gives retail's
// score order and also the rotation dot's (j, i, k, axis j loaded ahead of the copy), but the pathfinding push sinks
// below the rotation and the cross k, cross i and k-row products load the other operand: 124 at 928 bytes (same code:
// `j + (i + k)`, `j + (k + i)`, fraction before the copy, the constant first in the angle, the best locals before the
// array; equal to round 73's two-stage score). On it: the selected test grouped `i + (j + k)` 143; cross terms
// written k, j, i 133 (j, k, i same code); cross terms first 140; rows k, j, i 49 (924 bytes, the cursor moves to j);
// dot3f(vector, axis) or (axis, vector) in the helper 35 (924 bytes); cross3f or cross3f_staged into a local 145;
// dot3f and cross3f 43; rotate_direction with sine/cosine locals 128; best score declared first 126; the score
// named `dot` before the clamp 124 (other code). Grid with the selected test: loop `(i + j) + k` 128, `(j + k) + i`
// 142; flat loop score with the selected test `(j + k) + i` 60; dot3f loop score with dot3f(best, &forward) 35.
// LEAD, not kept: the helper's dot parenthesized `(j + i) + k` on top gives 13 at 924 bytes, plain too (left: the dot's and
// the score's accumulator choice and a j-row register swap; inner written orders are canonicalised, 13 each), but
// it raises 0x296e60 303 -> 311, and retail's 0x296e60 sums its two dots (k + j) + i and (i + j) + k, so a fixed
// grouping in the shared helper is not retail's. The helper's dot parenthesized with the flat score 31.
// Kept: the selected test as dot3f(best, &forward), same code (the hand-written dot was dot3f's body).
// Round 111 (m3 lane 16, fast; control 23): forms ahead of the rotation, as perturbations of the operand ranks: the pathfinding
// lookup as a ternary initializer 207; without the structure local (the global cast at both uses) 143 (926 bytes); the three
// entry tests as nested ifs 23; `0.f < length` 23; the first trace test as `!= 0` 23; the best score declared before the best
// index 25; the best pair declared before the candidate array 23 (23 = same code); cosine computed before sine in the angle
// wrapper 41 (0x296e60 303 -> 300). Diagnostics (not source forms): one store through `specification` at entry keeps 924 bytes
// and loads every axis component ahead of the candidate copy (123: retail loads only axis j there); a read at offset 0 or +4 of
// `specification` at entry or ahead of 0x26c180 216-240 (943-948 bytes). The ranks move with what the function dereferences
// before the loop, not with the helper's spelling.
// Round 162 (m3 lane 8, fast with 0x296e60 0x297660 0x2980d0; control 23): pre-loop and tail forms as rank perturbations, all
// worse: the origin point named once for both trace calls 93; the output index named once for 0x210770 and 0x2105b0 197 (frame
// changes); the specification's vector stored before its type 31; `result = true` before the specification stores 25.
// Re-measured: the pathfinding pointer by if/else 207 (the listed ternary's code); the fraction declared after the rotate 136
// (927 bytes, the listed form's code).
// M3 lane 13 r93 (fast; control 23): dead-local phase scans (`long dead_k = k;`, n = 0..7, removed): at the function top, in
// the loop body and ahead of the loop 23/33/23/23/23/23/23/23 each (only n = 1 moves the selected-direction dot, never the
// rotation or score rows); in the rotate helper 23 at every n (0x296e60 303 -> 293 at 1437 B for n >= 1); so the operand
// order here is not a symbol-count phase. The round-91 lead rebuilt (helper dot `(j + i) + k`, score `(i + k) + j`) 13, with
// 0x296e60 303 -> 311 (1460 B), so the shared helper change is not keepable; left at 13: the dot's accumulator (XMM2 for
// XMM0), the j row's XMM5/XMM6 and the score's inner pair k, i (retail i, k); scans on it 13 (top n = 1 23). The trace's
// first byte as the named bool of the sector-trace record needs a cast (the real signature takes the path record).
// Round 201 (m3 lane 4, fast with 0x2980d0, 0x296e60, 0x297660, 0x26c590 and the trace/normalise callees): a named
// pointer to the actor's facing for both copies 144 (928 B); the selected direction by index at its three uses 39; the
// structure/pathfinding lookup ahead of the actor 224; the normalised length named before its test 144 (928 B);
// re-measured the up-axis pointer local 70 and the candidate pointer 139; permuter (600 s, seed 201, 62 tries) none
// below 23. Retail's dot starts `movss xmm0, [axis + 4]` hoisted above the candidate copy; ours starts v.k * axis.k.
// Round 203 (m3 lane 4, fast = full 23): a forceinline helper holding 1-7 dead locals before the loop, at the loop top or
// between the copy and the rotation (21 builds) 23 each, identical code; `directions + i` at the rotation and the trace 23
// (same code); the angle named between the copy and the rotation 33; the copy inside a forceinline helper taking (source,
// axis, angle, out) 60. Diagnostic: a file-local copy of the rotate pair with the dot `((j + i) + k)`, used only here, plus
// the score `(i + k) + j` in explicit parentheses 13 with 0x296e60 unchanged (299), so lane 11's 13 needs no change to the
// shared helper; the copy alone 31. Left at 13: the dot's inner pair takes XMM2 for the j product (retail XMM0), the j row's
// XMM5/XMM6, and the score's inner pair k, i (retail i, k; parentheses stop reassociation but not the operand swap). On 13
// own dead locals n = 1..7 23/13/13/13/13/13/13; dead helper locals 1-7 between the copy and the rotation, or ahead of
// the score, 13 each. Not kept (a one-caller twin of the shared helper).
// M3 lane 14 r101 (fast with 0x296e60/0x2980d0/0x297660; control 23): a separate trace record for the loop's trace 144 (928 B);
// the direction loop as `while (i < 8)` with `i++` last 23 (same code); the best-index test and the selected dot as one `&&`
// test 144 (928 B); the counter declared beside the best pair 23 (same code); the clamp as `if (0.6f > score) score = 0.6f;
// score *= fraction;` 141 (927 B).
// Round 91 (m3 lane 2, fast; control 23): the clamp product written fraction-first 23; best_index stored before
// best_score 25; `real score;` declared at the loop-body top and assigned at the sum 23; the fraction as
// `0.2f * trace.distance` 23; a const actor pointer 23 (the 23s the same code). Restored.
// M3 lane 2 r95 (fast with 0x297660/0x2980d0, both MATCH; control 23): the loop score accumulated i, k, j through a
// `real &sum` bound to it 65; the helper's projection accumulated j, i, k through a bound reference, then `*= 1 - cos`,
// 153 (928 B; 0x296e60 308 fast); the helper's rows accumulated axis term, cosine term, cross term (0x23d260's row
// spelling) 140 (928 B; 0x296e60 293 fast, where fast reads 391 for its 299); sine and cosine of the angle passed
// straight to the in-place helper 147 (930 B). Same code (23): the helper's dot written j, i, k with the axis j first;
// `fraction` declared beside the best pair and set at the loop top. Restored.
// M3 lane 15 r100 (fast with 0x296e60/0x2980d0/0x297660; control 23, 0x296e60 270): the wrapper calling include/
// axis_rotation.h's shared in-place rotation (the vector's k read into a local) 245 (893 B; 0x296e60 339); the in-place
// helper taking the vector and the axis by reference 23 (same code); the axis by value 210 (0x297660 fast 4); the helper
// returning the vector pointer 23 (same code); each cross term scaled by the sine where it is computed 153 (925 B), which
// lowers 0x296e60 to 199 fast (a lead for that function; not kept, it raises this one).
// M3 lane 5 r203 (fast with 0x296e60/0x2980d0/0x297660; control 23, 0x296e60 270): the shared helper's dot grouped
// `(j + i) + k` with the score `(i + k) + j` re-measured 13, but 0x296e60 270 -> 339 (1442 B): not kept; forward built by
// the aggregate initializer `{ forward.i, forward.j, 0 }` 199 (927 B); the direction array declared at the function top
// 23; the counter declared ahead of its loop 23; the angle as `0.785398185f * i` 23; forward declared, then assigned 23
// (the 23s the same code).
// M3 lane 12 r143 (fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x2967b0; control 23): round 91's lead re-measured
// on today's 0x296e60 (helper dot `((j + i) + k)`, score `(i + k) + j`) 13 with 0x296e60 270 -> 339; the score alone
// parenthesized `(i + k) + j` 124 (928 B); the score accumulated i, k, j in three statements 143 (928 B); the helper's
// projection staged (`projection = dot; projection *= 1 - cos;`) 141 (927 B; 0x296e60 282); the helper's product written
// `(1 - cos) * dot` 23 (same code); the fraction as a ternary after the trace 144 (re-measure of round 27's form).
// M3 lane 11 r126 (fast, this function alone; control 23): redundant parens (no grouping change) move the inlined
// rotation's operand orders, since its nodes follow every node of this body: one pair around the angle argument or the
// first score product gives the dot retail's order and orientation (axis j first, j, i, k) but moves its accumulator,
// the cross and row orientations and the 0x26c590 pushes (132/128, 928 B); 1/2/3 nested pairs on the angle 132/150/89, on
// the score products 128/144/62, on the clamp product 60/144/141; around plain leaves no effect. The 4 x 4 x 4 grid of
// angle/score/clamp pair counts: best 21 (two score products and the clamp twice; the score's middle term then retail's),
// then 23, 29, 31, 56, 60, 62. Under the four clamp shifts: the vector argument as `directions + i` the same code as
// `&directions[i]` (23/60/144/141); the up axis through a pointer local 70/146/146/135. The angle with the conversion
// implicit 23 (same code); the score as (i + k) then += j, or (k + i) then += j, 124/124 (928 B).
// M3 lane 12 r152 (fast with 0x296e60 270, 0x2980d0, 0x297660; control 23): the score as two statements on its local, `(j + k)`
// then `+= i` 142 (928 B), `(i + j)` then `+= k` 128 (928 B), `(i + k)` then `+= j` 124 (928 B, lane 11 r126's two-stage form);
// three statements i, k, j 143 (928 B). Redundant pairs shift every float product by their count mod 4 wherever they sit
// (around the clamp product, the fraction product or a helper product alike; around the parenthesized ternary they count
// nothing): `(i + k)` then `+= j` at shifts 0-3 124/143/59/9. LEAD at 9 (924 B, steering parens, not kept): the dot and
// the score are retail's; left are three rotation products: cross k's first loads v.i where retail loads axis j, cross i's
// second loads axis j where retail loads v.k, and the j row accumulates axis j * projection where retail accumulates
// v.j * cosine. Other cycles at shifts 0-3: `(j + k) += i` 142/143/58/46; `(i + j) += k` 128/130/62/31; parens inside
// the score's products, best 23/31/33; the axis through a const pointer local 169/67/168/144; a named `direction`
// pointer for the copy, rotation and trace 143/68/19/128 (with the score through it 145/68/40/145); the helper's cross i
// second product parenthesized (odd counts, 0x296e60 270 -> 282) best 35, with the score's k product too best 22.
// Natural spellings on the `(i + k)` then `+= j` form (clamp compare reversed, fraction-first clamp product, `0.2f *
// distance`, constant-first angle, fraction declared before the copy, `best_score < score`) 124 each (same code).
// M3 lane 5 r213 (fast with 0x296e60 at 270, 0x2980d0 and 0x297660 matched throughout; control 23): the pathfinding lookup
// through the existing out-of-line getter 0x1fa7f0 (as matched 0x2551f0 calls it) 82; the angle constant as a constant
// expression (pi / 4, 2 pi / 8, pi * 0.25, (2 pi) / 8) 23 each (same code, folded first); the in-place helper spelled as
// matched 0x1055b0's (`(1 - cos) * dot3f(vector, axis)`, rows axis-first) 144 (925 B; 0x296e60 282); as matched
// 0x177d10's (axis k named, cross terms j, k, i, rows axis-first) 99 (0x296e60 362). Dead initialised longs at the top,
// K = 8..40: states 23/33/39/42/48/74 only. Form x K grid (K = 0..7): the score through dot3f in either argument order
// 35/32/48/35/45/35/35/35; the 0x1055b0 helper 144 at every K, with the dot3f score 142-147; the 0x177d10 helper 99-108.
// M3 lane 3 r277 (fast with 0x24590 listed: without it the reduced image drops magnitude3d's expansion and 0x296e60 reads
// 412 for its 270; plain agreed for the lead): LEAD 6 at 924 B, not kept: the two rotate helpers merged into one taking the
// angle, with `real dot = dot3f(vector, axis);` ahead of the sine and cosine and `projection = dot * (1 - cos)` (first
// difference +0x20c: the rotation dot and cross k are retail's; left are cross i's second product, axis j loaded first
// where retail loads v.k, and the score's i, j, k for retail's i, k, j). It is a statement order picked by score and it
// raises 0x296e60 270 -> 282 (1437 B; every other function of the file unchanged), so match-only. The merged helper with
// sine and cosine first 23 (0x296e60 282: the merge alone costs 0x296e60 the 12); without the forceinline declaration 468.
// On the lead: the dot hand-written or dot3f(axis, vector) 6; `(1 - cos) * dot` 6; rows cosine-first 6; `sine * cross` 6;
// products written axis-first 6; cosine before sine 24; cross k computed first 33; crosses before the trig 158 (931 B);
// crosses between the trig and the projection 162 (0x296e60 276); projection named from dot3f then scaled 144; the vector's
// k cached first (axis_rotation.h's spelling) 244 (894 B); the score written ijk/ikj/jik/kij/kji 8/8/6/8/6 (written order
// only swaps i and j, k stays last); grouped (i + k) + j, (k + i) + j, j + (i + k) 53 each; two statements (i + k) then
// += j, (k + i) then += j 53/53; through dot3f either order 145 (928 B); a `direction` pointer for copy, rotation, trace
// and score 141, without the score 127; FLOOR macro clamps 39 (sum argument, old helper) and 142 (dot3f argument); `0.f <
// length`, fraction before the copy, `best_score < score`, `score < 0.6f`, the best pair first, implicit angle conversion,
// `!= 0` trace test 6 each (same code). Diagnostics: dead longs at the top n = 1..7 16/6/6/6/6/6/6; redundant parens
// on the clamp product 1/2/3 127/129/62, on the angle 88/135/149; permuter (900 s, 93 tries) none below 6. Also on
// the lead: the axis j read once into a named real 146 (925 B; 0x296e60 339); the axis copied into a local vector 209
// (0x296e60 368).
// M3 lane 5 r224 (h2m fast with 0x296e60, 0x297660, 0x2980d0 and 0x24590; control 23, 0x296e60 270): the shared in-place
// rotation with each cross term scaled by the sine where it is computed 153 (925 B) with 0x296e60 199 (plain agreed:
// 153 / 199; retail here reloads the sine late and scales the finished cross term, so a lead for 0x296e60 only); the
// angle named at the loop-body top ahead of the copy 33; lane 3 r277's merged helper re-measured 6 (0x296e60 282), with
// sine-scaled crosses 74 (0x296e60 198); the dot3f projection with sine-scaled crosses 139 (270); the staged dot with
// sine-scaled crosses 153 (199); the score written forward-first 23 (same code); the clamp as a ternary then
// `score *= fraction;` 141.
// M3 lane 5 r226 (h2m fast with 0x296e60, 0x297660, 0x2980d0 and 0x24590; control 23, 0x296e60 270): the in-place
// helper's rows stored i, k, j / j, i, k / k, i, j / j, k, i / k, j, i 151 (927 B) / 57 / 169 / 66 / 172 (910 B), with
// 0x296e60 333/300/326/300/280 (the store order moves the candidate cursor, not the score's order). Every product in
// its own parentheses (a common hand style), by site: score only 62; rows only 22 (0x296e60 282, a one-point change,
// not kept); rows + score 25; crosses 144 (928 B); crosses + score 128; crosses + rows 144 (925 B); crosses, rows
// and score 147; dot only 143 (0x296e60 333); dot + score 140; dot + rows 25 (0x296e60 340); dot + rows + score 37;
// dot + crosses 62; dot + crosses + score 25; dot + crosses + rows 128; all four 166. The same styles on lane 3 r277's
// merged-helper lead (6; 0x296e60 282): score 141 (927 B); rows 142 (926 B; 0x296e60 284); rows + score 8; crosses
// 129; crosses + score 60; crosses + rows 54; all three 124; `(1 - cos) * dot` the same code in each. The pair count
// acts mod 4 here too (0: 6/8, 1: 142/60, 2: 129/124, 3: 141/54), with the site deciding inside a phase.
// M3 lane 4 r245 (h2m fast with 0x296e60/0x297660/0x2980d0/0x24590; control 23, 0x296e60 270): lane 12 r152's lead
// rebuilt (score `(i + k)` then `+= j`, three redundant pairs on the clamp product) 9; its whole residual is one leaf, the
// axis j taking the other operand side in cross k's first product, cross i's second and the j row's accumulator. On the
// `(i + k) += j` score, 0-3 pairs spread over the angle, the fraction product, the three score products and the clamp
// product (70 forms): count 0 124; count 1 143-148; count 2 59 at every site but the angle (83); count 3 with an angle
// pair 44-76, without one 9 (12 forms), 23, 29, 31, 33: the count sets the products, no site mix flips the axis j. On the
// lead: the fraction as a ternary initialiser after the trace 100; one `direction` pointer for the copy, rotation and
// trace 128 (928 B); the score read through a `vector3f const &` to the candidate 146 (928 B). All restored.
// M3 lane 7 r212 (h2m fast with 0x296e60/0x297660/0x2980d0/0x24590; control 23, 0x296e60 270): the loop score grouped
// explicitly as (i + k) + j 124 (928 B), as (k + i) + j 124 (928 B); the shared rotation helper's dot grouped (j + i) + k
// 31 (0x296e60 339, 1442 B), that with the j product written axis-first 31 (0x296e60 339), the dot written k + (j + i) 31
// (0x296e60 283). Restored.
// M3 lane 14 r143 (h2m fast with 0x296e60 at 270 throughout, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the
// trace result typed as the header's named sector-trace view, `trace.blocked` for the first-byte read (as matched
// 0x1b2340) 23 (same code); that with both traces through the eight-argument declaration 66; a `point3f const *` origin
// for both trace calls 69; the actor's sector index named for its test and both calls 182; the best direction indexed at
// each use without the `best` pointer 39. All restored.
// M3 lane 2 r136 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched throughout; control 23): the
// fraction set by if/else after the trace (no initialiser) 144 (the ternary's code); the trace record declared at function
// scope 23; the candidate array declared ahead of the first trace 23; forward's i and j copied as a planar pair before
// the k clear 217 (906 B); the direction loop as a do/while on `++i < 8` 23 (the 23s the same code). Restored.
// M3 lane 8 r224 (h2m fast with 0x296e60, 0x2980d0, 0x297660 and 0x24590; 0x296e60 270 and the rest matched in every build;
// control 23): the loop score as `dot3f(&forward, &directions[i])`, either argument order, with 0-3 redundant pairs on the clamp
// product 35/144/11/128 (928 B at 3). LEAD 11 at 924 B (steering parens, not kept; the shared helper untouched): the rotation dot
// and cross k are retail's; left are the j row (v.j * cos and axis j * projection in each other's registers) and the score's
// order (k, j, i for retail's i, k, j). The hand-written score in all 12 written orders x 0-3 clamp pairs: 23/25 at 0, 60, 144,
// 141. On the dot3f score: the clamp as an if then `score *= fraction` 128 (928 B); as a ternary statement then `*=` 128;
// fraction-first clamp product 35; constant-first angle and `0.2f * distance` the same cycle (35/144/11/128); a `direction`
// pointer for copy, rotation, trace and score 139/143/143/126; the selected or best test reversed 35/35; the fraction as a
// ternary initialiser 114/130/103/129; the angle named 32/145/29/128; the dot3f call itself in 1-3 pairs: total count mod 4.
// No natural form gives the 2-pair shift.
// M3 lane 6 r232 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the shared rotate
// helper's trig as `sinf`/`cosf` 145 (928 B; 0x296e60 273); the loop step `i++` 23; the best score declared ahead of the best
// index 25; the candidate array at function scope 23; the clamp as an if then `score *= fraction` 141 (re-measured); the
// fraction initialised ahead of the candidate copy 23. Restored.
// M3 lane 11 r155 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590, MATCH throughout; control 23): a grid of
// argument spelling x score form x 0-3 redundant pairs on the clamp product (score forms: main's; `i + k` then `+= j`;
// dot3f(&forward, &directions[i]); dot3f(&directions[i], &forward)). Plain arguments reproduce the listed cycles (23/60/
// 144/141, 124/143/59/9, 35/144/11/128, 35/144/11/128). A `vector3f *direction = &directions[i]` passed to the rotation and
// the trace (no reads or writes through it) 33/69/144/141, 124/143/68/19, 32/145/29/128, 32/145/29/128; the same pointer
// passed to only the rotation, or only the trace, gives exactly those numbers (its existence sets the cycle, not its uses).
// A `vector3f const *up = g_4687b0` for the rotation 70/144/143/141, 134/65/143/143, 144/146/138/143, 144/146/138/143;
// both pointers 61/145/143/140, 135/172 (911 B)/142/141, 144/145/139/21, 144/145/139/21. The angle wrapper computing
// cosine before sine (0x296e60 270 -> 274) with main's, the two-stage and the dot3f score: 41/73/145/142, 125/144/70/25,
// 51/145/31/129. Nothing below round 152's 9.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): actor_looking_rotate's in-place step through include/axis_rotation.h's helper 245 (893 B; 0x296e60
// 416). Restored.
// M3 lane 3 r300 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590, MATCH each run; control 23): the candidate
// array declared after the best pair 23 (same code); the trace fraction as `trace.distance / 5.f` 23 (same code: it folds to
// the 0.2 product); the best index stored before the best score 25; the selected direction as `directions[best_index]` at
// each use (no pointer) 39; a per-candidate trace record inside the loop 144 (928 B). Restored.
// M3 lane 15 r140 (h2m fast with 0x296e60/0x297660/0x2980d0/0x24590; control 23, 0x296e60 270): lane 3 r277's merged
// helper (the dot ahead of the sine and cosine) re-measured 6 (0x296e60 282; left: cross i's second product and the
// score's order); on it the score in two statements (`i*i + k*k`, then `+= j*j`) with 0-3 redundant pairs on the clamp
// product 53/143 (928 B)/141 (927 B)/33; the score as `dot3f(&forward, &directions[i])` 145 (928 B), as
// `dot3f(&directions[i], &forward)` 145 (928 B). Retail 0x296e60 runs each of its rotations as fsin, dot, fcos too.
// M3 lane 13 r152 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the selected test as
// `best_index >= 0` 34; the selected direction as `directions + best_index` 23 (same code); a `vector3f &direction` bound to
// the candidate for the copy, rotation, trace and score 139 (928 B); no result local, `return true` at the success and
// `return false` at the end 221 (939 B); 0x2105b0 writing straight into the specification's vector (the in-place call and
// the copy dropped) 154 (909 B).
// M3 lane 13 r153 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23). Operand-rank reading
// (the compiler sorts the operands of each product and each sum by a rank, descending): every read of the candidate goes
// through the loop's one walking pointer and carries one rank level (6 here, +2 per redundant paren pair, mod 8); the axis
// reads carry 1 (i), 2 (j) and 0 (k), j and k +2 per pair; forward's members rank by first mention (k at its clear, then j
// and i in the score). Retail's rotation needs the candidate's k above the axis j, and the axis j at or above the
// candidate's i and j, so no single level for the candidate gives it; the leads at 6, 9 and 11 are tie cases of it. A
// two-statement score splits only the candidate's i from its j and k (`(j + k)` then `+= i` levels 2/4/4, `(i + k)` then
// `+= j` 6/4/4, `(i + j)` then `+= k` 4/4/4); a named candidate pointer gives the candidate the axis's per-member levels
// (6/4/2 against 1/4/2). Tried: the score through a `vector3f const *` to the candidate declared at the score 43; that
// pointer handed to dot3f 32; the rotation run on a local copy that is stored to the array afterwards 195; the score
// computed ahead of the fraction test 34; lane 3 r277's merged helper with the dot between the sine and the cosine
// (retail's instruction order) 6 (0x296e60 273; the lead's code here, match-only).
// M3 lane 12 r189 (reduced-image screen with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590; control 23). Rank levels
// read per form: main's body has the candidate at 6/6/6 and the axis at i 1, j 2, k 0. One redundant pair on the angle
// 132 (candidate 4, axis 1/4/2); the in-place helper's projection as `dot3f(axis, vector) * (1 - cosine)` 144, that with
// the angle pair 66: there the candidate's k sits on its own level (2, beside the axis j) with i and j on 6, the first form
// where the three members split, though to the wrong side. Lane 3 r277's merged helper rebuilt 6 (0x296e60 282): the
// candidate (2/2/2) ties exactly with the axis j (2), which gives retail's dot order and puts the axis j first in all
// three products that pair it with the candidate, where retail has the candidate's k first in cross i's second term; the
// score's i, j, k comes from forward's members being numbered k (at its clear), then j and i (at the score). On that
// lead: `dot3f(axis, vector)` 6 (same code: the helper's argument order does not settle the tie); 1/2/3 pairs on the
// angle 88/135/149, the same with the axis-first dot; forward's k cleared through a pointer in an inline helper
// (diagnostic) 47, k still numbered ahead of j and i; the score as `dot3f(&directions[i], &forward)` or
// `dot3f(&forward, &directions[i])` with 0-3 pairs on the clamp product 145/139/88/145 each. Left: a form where the
// candidate's k alone ranks above the axis j.
// M3 lane 13 r158 (h2m fast with 0x296e60, 0x297660, 0x2980d0 and 0x24590; control 23, 0x296e60 270 at 1431 B): lane 3 r277's
// merged helper (sine, dot, cosine) re-measured 6 with 0x296e60 273 (1430 B; aligned 128 -> 135 there, a register swap of
// its two scale products plus row orders), with the dot hand-written, `dot3f(axis, vector)` or `(1 - cos) * dot` the same
// 6/273, dot first 6/282, versine named 6/273. On that lead: the angle named at the loop-body top 16; the up axis through a
// `vector3f const *` local 175 (909 B); the cross terms in a vector3f local 49 (0x296e60 337); the projection after the
// cross terms 162 (934 B; 0x296e60 276). Restored.
// M3 lane 14 r156 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the loop's rotation
// through include/axis_rotation.h's in-place helper with sine and cosine locals in the loop body 246 (892 B), with a named
// angle and the trig as arguments 245 (893 B); the direction counter as `long` 219 (898 B); the selected test as
// `best_index > NONE` 24; the score read through a `vector3f const &` bound to the candidate at the score 43. Restored.
// M3 lane 3 r312 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): forward declared
// and then assigned from the actor 23; the length test written `0.f < function_30bf0(&forward)` 23; the clamp's arms
// swapped (`score > 0.6f ? score : 0.6f`) 25; the angle with an implicit conversion (`i * 0.785398185f`) 23; the best
// test as `best_score < score` 23 (the 23s the same code). Restored.
// M3 lane 12 r194 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23). Reading: the
// score's product order follows the numbering of forward's members (k at its clear, then j and i at the score), and
// retail's i, k, j needs j numbered ahead of k. Forms: forward built member by member (i, j, then the k clear) 199
// (927 B); forward from a three-value initialiser list 199 (927 B); forward through the existing three-value setter
// 199 (926 B); the score's terms written i, j, k 25; the candidate copied through that setter 87 (930 B).
// M3 lane 13 r165 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the in-place
// helper's parameters as (axis, vector, sine, cosine), (vector, axis, cosine, sine) or (sine, cosine, vector, axis) 23
// each (same code: an inline helper's parameter positions do not reach these ranks); the in-place helper
// `__forceinline` 23; the angle wrapper without its forceinline declaration 468 (670 B: it stays out of line); the
// pathfinding pointer as a conditional initialiser 207. Restored.
// M3 lane 12 r198 (h2m fast with 0x296e60 at 270, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the score's
// forward members read through a `vector3f const &` bound to forward at the score 142 (928 B), through a `vector3f const *`
// to forward declared ahead of the candidate array 142 (928 B); the clear as `forward.k = 0;` 23 (same code); the angle as
// `(real)(i * 0.785398185)` (a double product) 150 (928 B); the angle wrapper passing `(real)sin(angle)` and
// `(real)cos(angle)` straight to the in-place helper 23 (same code here; 0x296e60 269). Restored.
// M3 lane 14 r167 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched throughout; control 23): the
// trace distance read into a named real before its 0.2 product 69 (first difference +0x55); the normalized length named
// before its test 144 (928 B); both 141 (927 B); the in-place helper's rows written scalar-first (`cosine * vector->i`,
// `sine * cross_i`) 23 and its projection written versine-first 23 (both the same code). Diagnostics: one unused
// initialised long at the top 33; a no-op `* 1.f` on the angle 132 (928 B). Restored.
// M3 lane 8 r250 (fast screen with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the direction
// counter declared ahead of its for statement 23; the best index and best score declared ahead of the candidate array 23,
// best score first 25; the structure view read ahead of the actor lookup 40 (first +0x1b); the angle written
// `0.785398185f * (real)i` 23. Lane 3 r277's merged helper (sine, dot, cosine) re-measured on today's 0x296e60: this
// function 6, 0x296e60 239 -> 295 (1439 B), so still not kept. Restored.
// M3 lane 2 r165 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23). Rank reading:
// the score's three products sort by forward's member symbols (k numbered at its clear, then j and i at the score), so
// any spelling that mentions forward's members directly keeps i, j, k; retail's i, k, j needs j numbered ahead of k.
// Forms: each score product wrapped in a `(real)` conversion 62 (diagnostic); the score as `dot3f(&directions[i],
// &forward)` with the clamp as an if and `score = fraction * score` 128 (928 B); the i term first, then `+= k + j` 124
// (928 B); `i + (k + j)` in one expression 142 (928 B); no `structure` local (the global read at the count and the
// pointer) 144 (927 B). Restored.
// M3 lane 15 r161 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the pathfinding
// pointer through 0x298c30's file's existing forced-inline structure getter (declared here) 37 (first +0x55); a pointer to
// the actor's location for the sector index, origin and output index (seven uses) 243 (899 B); the result declared after
// the pathfinding lookup 32 (first +0x30); the loop test written `i != 8` 60; the selected direction bound by `vector3f &`
// 23 (same code). A const pathfinding pointer does not convert to the header overload. Restored.
// M3 lane 6 r260 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23). Retail's
// products pair the up axis's j with the candidate so that the candidate's k comes ahead of it and the candidate's i
// and j behind it, so the score was written to set the candidate's k (or j) apart in a statement of its own: the k
// product first, then `+= j + i` 142 (928 B), then `+= i + j` 142 (928 B); the j product first, then `+= i + k` 128
// (928 B), then `+= k + i` 128 (928 B). Lane 3 r277's merged helper (sine, dot, cosine) re-measured 6 with 0x296e60
// 239 -> 295, and on it the k product first then `+= j + i` 56, then `+= i + j` 56, the j product first then
// `+= i + k` 60 (0x296e60 295 in all three). Restored.
// M3 lane 4 r277 (fast screen with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the first trace's
// blocked byte named in a bool before its test 33; the loop bound written from the candidate array's element count 23
// (same code); the pathfinding pointer chosen inside the outer test 94 (first +0xb); the selected test as
// `dot3f(&forward, best)` 23; the structure view as a pointer to const 23 (both the same code); re-measured: 0x2105b0
// writing into the specification's vector 154 (909 B), the fraction set by if/else after the trace 144. The shared
// in-place rotation spelled as the Halo CE rotate-about-axis routine (projection from `dot3f(axis, vector)`, cross terms
// axis-first, rows cosine-first) 144 (925 B; 0x296e60 239 -> 249), the same with the dot written out 23 (same code).
// Restored.
// M3 lane 2 r170 (fast screen with 0x296e60, 0x297660, 0x2980d0 and 0x24590; control 23). Rank reading of the rotation's
// dot: the three candidate reads (through the loop's walking pointer) share one rank and the three up-axis reads take
// three others, so every product puts the candidate first; retail's axis-j-first product needs the axis j to rank
// above the candidate and the candidate's k above the axis j. Forms: the candidate through a named `vector3f *`
// pointer for the copy, the rotation, the trace and the score 139 (first +0x53); the fraction initialised ahead of the
// candidate copy 23 (same code); the clamp as an if with `score *= fraction` 141; the candidate array declared at the
// function's top 23 and the trace record there 23 (same code each). Diagnostics: K unused initialised longs at the
// top, ahead of the candidate array or at the loop-body top give 33 for K = 1 and 23 for K = 2 to 8 at all three
// places, so these ranks do not follow the source symbol count. Restored.
// M3 lane 15 r165 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23). Rank reading on
// lane 3 r277's merged helper (rebuilt 6, 0x296e60 282): in the last sort every candidate member ranks level with the
// axis j, so the three products that pair them keep the order the first sort left; in the first sort the members
// reached through the helper's two pointer parameters rank by the parameter's number plus twice the member offset,
// which puts the axis j above the vector's k, and retail's `v.k * axis.j` needs the vector's k above the axis j while
// the axis j stays above the vector's j: two pointers numbered apart cannot give both. Forms on that lead: cross i's
// second product written axis j first 6, cross k's first product written so as well 6 (same code each: the written
// order does not reach these ties); the helper's parameters axis first 17 (the ties flip, and the vector's j then
// leads the dot's j product); cross i's k read through a pointer to the member 145 (928 B, diagnostic). Restored.
// M3 lane 2 r171 (fast screen with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the clamp through
// a two-argument maximum macro with each argument parenthesised, floor first, on the named score 23 (same code), the
// named score first 25; the three-product sum itself as the macro's second argument (written once, expanded twice) 39
// (first +0x55), as its first argument 41; `dot3f(&directions[i], &forward)` as the macro's argument 142 (928 B),
// forward first 142 (928 B). Reading of retail's nine rotation products: the candidate's k leads the axis j, the axis j
// leads the candidate's i and j, and every candidate member leads the axis i and k, so no single rank shared by the three
// candidate members gives them.
// Shared i-k-j dot for ranking 146, for ranking and acceptance 145. One blocked-ray query at
// both traces 33, with the i-k-j score 146. Bounded weighted dot 146, weight from the trace
// record 117. Index-returning eight-bearing scan 141, with the shared i-k-j product 147.
// Shared planar dot on copied XY components for rotation 97, planar cross 141, both 169. The planar
// ranking dot 100, with planar rotation 179. Normalizing the planar heading before the transform 122.
// Carrying the winner's alignment 194 or its direction pointer 168. Selecting from weighted scores 251
// or scored direction records 217. Direct XY views for rotation dot, cross, or both 23 each, with the
// axis load still late. Direct XY ranking alone or with rotation 148 each. Checking the winning angle
// in the index assignment 249 or carrying the verdict in the result 192. The alignment and conditional
// index recovered the early axis.j load into XMM0 but grew to 936 and 956 bytes.
// Seeding all directions before the scan scored 210, rotating them before tracing 229.
// Ranking saved clearances or complete traces scored 264/233. Weighting by world-space
// clearance scored 143. Copying the winning bearing scored 221, reconstructing it from
// the ordinal 532, or retaining its original heading as well 592. Fractional turns scored
// 167, integer degrees 130, scaled revolutions 167, double half-turns 160, half-angle
// steps for a doubled ordinal 130, a double radian product 150, and float degrees 167.
// The integer degree form loads axis.j before the copy in XMM2 and steps by 45.
// Forming the axial or cosine-scaled contribution first, or separately scaling and adding
// both vectors, scored 157/141/170. With a staged cross, cosine or axial first scored 150/151.
// Preparing the whole sine contribution 159. Opposite cross accumulated by scaled or plain
// vector addition 150/156. Publishing through the vector setter 150. Only the axial or cosine
// term staged before per-component publication 146/147, both staged 164. The complete sums
// recover the early axis.j load but change the trace setup and raise the other rotation score.
// M3 lane 5 r270 (H2M_FAST with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the actor's
// facing bound by `vector3f const &` just ahead of the horizontal copy and used for both copies 144 (928 B), declared
// with the actor lookup 164 (927 B); the horizontal forward read through a `vector3f const &` at the score and the
// selection test 54; the loop's trace record declared in the loop body 144 (928 B); the best score declared ahead of
// the best index 25 (re-measured). Rank reading: the candidate's three components, read through the loop's walking
// pointer, share one rank above all three axis components, so every rotation product stays candidate-first.
// Retail loads the axis j component before copying a candidate and ranks the horizontal and
// vertical score products differently. Separate horizontal and projected headings 181, horizontal
// fallback on failed projection 225, distinct winner output 146, winner fallback on conversion
// failure 155, independent outputs at both conversions 158, weight on impact only 158, clamped
// alignment through the query 246, optional impact distance 188, separate incumbent alignment and
// clearance 200.
// M3 lane 7 r256 (h2m fast with 0x296e60 at 239, 0x297660, 0x2980d0 and 0x24590 matched; control 23): the rotation
// written out in the loop body (sine, cosine, projection and cross locals) on the candidate's members with an up-axis
// pointer 242 (896 B), reading the global axis at each use 245 (893 B), through vector and axis pointer locals 174
// (910 B), the axis pointer declared ahead of the vector pointer or both ahead of the trig 70 (924 B: every product
// then axis-first); the shared helper's dot accumulated j, i, k in three statements 60 (0x296e60 257); its rows written
// cosine term, cross term, projection term 31 (first difference +0x172: the dot's axis-j-first product and cross k
// become retail's, so the rows' spelling reaches the dot's ranks; 0x296e60 305 at 1447 B, and that add order is not
// retail's); its cross terms declared k, j, i 39 (0x296e60 244). Restored.
// M3 lane 6 r275 (h2m fast with 0x296e60 (24), 0x2967b0, 0x297660, 0x2980d0, 0x24590, 0x297a50 and 0x146320 listed, which
// reproduces the full build; control 23). 0x296e60 now calls the other file's rotation and no longer uses this file's
// rotation helpers, so lane 3 r277's merged helper (the dot first, then the sine and cosine) re-measured 6 at 924 B with
// 0x296e60 unchanged at 24 (held as a patch; a statement order, match-only). Left on it: cross i's `v.k * axis.j` (a rank
// tie that puts the axis j first) and the score's i, j, k for retail's i, k, j. Rank reading on the lead: the score's
// products order by forward's member numbers (k at its clear 9, then j 21 and i 22 at the score), and the selected test's
// dot orders by the same members against best's j and k loads, whose ranks differ by 8 (k above j). Retail's loop needs
// forward's k numbered after its j, while retail's selected test needs the j after the k, so no numbering of forward's
// members gives both: a diagnostic mention of forward's j ahead of the clear gives the loop's i, k, j and flips the
// selected test (8). On the lead: the selected test's dot with forward first 6 (same code); the best score declared ahead
// of the best index 8; the fraction set after the rotation 124 (927 B); the score against a separate copy of forward
// taken before the loop 195 (944 B, the copy stays). Restored.
// The axis j load still follows the copy. Rotation projection through YZ or ZX scored 150/150. Three
// planar cross products with the spatial, YZ, ZX or XY dot scored 239/270/259/245. Computing the
// angle and these areas together scored 247/268/267 with spatial/YZ/ZX dots, 263 with reversed areas
// added. Holding XY, YZ or ZX projections for all three rotation rows scored 158/236/175 with
// separate trigonometric factors, 172/230/172 in the angle helper. ZX or YZ alignment for ranking
// scored 30/30, for ranking and acceptance 39/58. With the angle-taking spatial rotation these scored
// 90/92 and 51/50.
// M3 lane 4 r298 (h2m fast with 0x296e60 (24), 0x146320 and 0x24590 (MATCH); control 23): lane 3 r277's merged
// rotate helper (the dot ahead of the sine and cosine) rebuilt 6; on it a dead read of forward.j ahead of the k clear
// (diagnostic) 14: the loop score becomes retail's i, k, j, but cross k's first product and the selected-direction dot
// flip (k, j, i, forward's i loaded first); that with the selected test as dot3f(&forward, best) 14 (same code); on the
// lead the score written forward-first in retail's i, k, j order 8; the merged helper's parameters as (vector, angle,
// axis) or (angle, vector, axis) 6 (same code), as (axis, angle, vector) or (angle, axis, vector) 17 (only the
// vector-before-axis order counts). Body unchanged.
// Whole-result angle rotation scored 203. Global-up rotation in place or into the candidate scored
// 223/220. The up-axis matrix with an in-place, separate-output or row-accumulating transform scored
// 397/348/225. With separate trig inputs or the angle helper's early projection, an indexed vertical
// clear scored 23/6, an in-place planar setter 29/47, indexed alignment accumulation 165/165,
// and a vector of alignment products 202/189. The shared i-k-j dot with early projection scored 146.
// Returning the rotated vector by value through the trig or angle helper scored 203/203, or 199/199
// with the i-k-j dot. Reading the actor and returning a complete vector scored 197/226. Feeding the
// returned candidate pointer to its trace scored 23/6. Direct or staged cross products in the angle
// helper scored 49/49 for candidate by axis and 57/57 for axis by candidate. NOT kept: order at 6.
// The k-by-axis-j multiply and the ranking dot still differ on both six-difference forms.
// The rotation still loads candidate.k first, and the ranking dot still sums i, j, k.
// For the complete outer product, axis/candidate rows with separate trig, then with the angle,
// scored 216/194/241/224 for matrix rows, 190/239/215/258 for indexed vector rows and
// 464/464/232/212 for nested scalar loops. Adding the opposite cross from the matrix
// scored 220/240 for axis rows and 132/214 for candidate rows (separate trig/angle).
// Carrying a plane across the traces for the winner threshold, score floor, signed winner
// distance or origin-plane distance at ranking, acceptance or both scored 218/189/181/187/187/187
// with separate trig and 148/159/224/195/188/192 with the angle. The floor recovered the early
// axis.j load and 924 bytes but grew the frame from 0xb8 to 0xbc.
// Transferring XY and then k, or k and then XY, for candidate input scored 142/155 (angle 96/169),
// for winner output 129/127 (angle 135/133) and for both 111/160 (angle 111/164).
// The vertical-first input kept the 0xb8 frame and 924 bytes, and loaded axis.j early,
// but summed j, k, i. Scaling each XY heading by the opposite height in place scored 176/187 with the spatial dot
// and 183/177 with planar dot plus height (separate trig/angle). Two outputs scored 208/221
// and 206/227.
// For planes built at each comparison (separate trig/angle), coefficient ranking with the
// heading or candidate normal scored 202/203 and 195/197. A heading-normal rank dot scored
// 198/196. The winner dot with either normal scored 199/168 and 197/164, signed winner distance
// 189/220, and signed rank distance with either normal 212/217 and 191/190. These used a 0xc8 frame.
// The existing two-term turn with the saved axial correction or with a rotated copy scored
// 167/218 (separate trig) and 153/197 (angle). Turning the radial residual and restoring the
// axial vector or its scaled axis scored 231/209 and 211/193.
// M3 lane 5 r287 (fast screen with 0x2980d0, MATCH each run; plain check 13 with 0x2980d0 and 0x297660 MATCH, 0x296e60
// 24 unchanged): 0x296e60 now turns through the 0x146320 rotation, so the in-place rotation above serves only this
// function. Kept: its dot grouped `(j + i) + k` with the score grouped `(i + k) + j` 13 (both in retail's order of
// adds). Also: the dot alone so grouped 31; the score alone 124 (928 B); both in that order without the grouping
// 25; on 13, the dot's products axis first, the score's products forward first, the j row's product as `axis->j *
// projection`, the j row's projection term written first, and the two pairs spelled the other way round (`(i + j) +
// k`, `(k + i) + j`) 13 each (the pairs' operand order does not follow the spelling).
// M3 lane 2 r191 (fast screen with 0x296e60 at 24 and 0x2980d0, 0x297660, 0x24590, 0x2967b0, 0x297a50, 0x146320 matched
// each run; control 13). Reading of the last operand sort on this body (one level = 0x2000 of weight, eight levels,
// wrapping; a product ranks first + 2 x second + 0x30 on 16 bits): the candidate's i, j, k sit on levels 4, 2, 6 and the
// axis's on 1, 4, 0. The candidate's three come from three reduced address temporaries numbered j, i, k, two apart, in
// the order the dot first reads them; the axis's j and k from two loop-invariant address temporaries; the axis's i from
// the up-axis global's own number, which no local moves (one unused initialised long leaves all six where they are; a
// second global tested ahead of the loop moves the axis's i to 2, one tested after the loop does not). All nine
// products are retail's on these levels. The three pair swaps left are the sums: the dot's axis-j product (4 + 2 x 2
// levels) wraps to the bottom, so the pair adds the i product first; the j row's axis product carries the projection's
// large weight (a local of the nested helper) over its cosine product; the score's k product outranks its i product
// because the candidate's k is two levels above its i. One redundant pair lifts the five temporaries two levels and
// leaves the axis's i: the dot's and the score's first adds become retail's, but the candidate's k wraps to level 0 and
// loses its five products (16). Solving retail's nine products and three sums on these weights leaves one assignment,
// candidate 7, 4, 7 and axis 4, 7, 0 (the candidate's i and k level with the axis's j, its j with the axis's i); the
// merged helper's weights (projection below cosine) leave none, so retail's projection is a nested helper's local as
// here. Forms: one, two, three redundant pairs on the clamp product 16/170/144 (927 B at three), on the angle 145
// (927 B)/169/63 (diagnostics); lane 3 r277's merged helper rebuilt 6 (sine, dot, cosine the same code), with this
// body's grouped score 53, with the dot written out grouped `(j + i) + k` ahead of the trig 144 (926 B), that with the
// grouped score 172 (911 B); no angle wrapper, the caller naming the angle and passing `(real)sin(angle)` and
// `(real)cos(angle)` to the in-place helper 134 (927 B), naming sine and cosine as locals 13 (same code), cosine
// first 33; the three rows grouped `(v * cosine + projection * axis) - cross * sine` 144 (927 B); the versine or the dot
// named in the helper 13 each (same code); the actor fetched by the getter's expression written at this function's
// level 13 (same code; the actor pool stays numbered after the up axis), with one to three clamp pairs 16/170/169.
// The axis j load is already before the copy, in XMM2 against retail's XMM0. Two-coordinate
// row dots on input/axis, input/cross or axis/cross score 148/161/167. A signed planar
// determinant for the axis/cross pair gives 160. Three-weight row dots score 168, the input,
// axis and cross as transform columns 467, successive scaled columns 464, and a row-matrix
// multiply 464. The input/axis pair keeps the 0xb8 frame at 928 bytes.
// M3 lane 6 r288 (h2m fast with 0x2980d0, 0x297660, 0x296e60 (now MATCH), 0x24590 and 0x146320; control 13). Round
// 275's lead (the in-place rotation merged into the angle helper, the dot through dot3f ahead of the sine and cosine;
// held as a patch, a one-use local moved ahead of calls, so match-only) rebuilt on today's body: with this body's
// grouped dot and score 53 (the rotation's loads move), with the loop score written plain `i + j + k` 8 (924 B; left:
// cross i's `v.k * axis.j` and the score's (j + i) + k for retail's (i + k) + j); the dot kept written out grouped
// in the merged helper with the plain score 144 (926 B). On the 8 form: forward's i and j copied as a planar pair before
// the k clear 213 (912 B; also with the grouped score 213); the selected direction indexed at each use 18; the loop
// score through dot3f 145 (928 B); the loop score written forward-first 8 and cross i written axis-first 8 (same code
// each). Body unchanged.
// M3 lane 3 r354 (reduced-image screen with 0x296e60, 0x297660, 0x2980d0, 0x146320 MATCH; control 13). Operand-rank
// reading of the control: the candidate's i, j, k loads weigh 0x8008, 0x4008, 0xc008 and the axis's 0x2008, 0x8008,
// 0x0008 (lane 2 r191's levels 4, 2, 6 and 1, 4, 0), so the dot's j product wraps to 0x0048 under its i product's
// 0xc048, the j row's projection product (0xb878) stays over its cosine product (0x46f8) and the score's k product
// (0xc278) over its i product (0x8538); forward's members rank as locals (0x280, 0x120, 0x2c0) and cannot flip the
// score. Forms: the angle wrapper calling the shared rotation 0x146320 (its dot now i, j, k) in place of the in-place
// copy 124 (928 B); that with the loop score through dot3f(&directions[i], &forward) 32 (924 B), through
// dot3f(&forward, &directions[i]) 32, with the rotation called at the site on a named angle 32 (same code each); the
// site call with the grouped score 123 (928 B); on the dot3f form the shared helper's dot spelled j, i, k 32 (same code,
// 0x296e60 and 0x146320 still MATCH: a flat sum is sorted by rank). A rank reading of the dot3f form lists no rotation
// product among this function's sorts (only the two three-term dots), so the cross-file rotation's operand order is not
// set by this function's ranks. Body unchanged.
// M3 lane 11 r210 (reduced-image screen with 0x296e60, 0x297660, 0x2980d0, 0x146320 MATCH; control 13). Forms: the loop
// test `i <= 7` 15; no projection local, each row adding `dot * (1.f - cosine) * axis->x` 163 (930 B); the in-place
// helper's parameters ordered (vector, axis, cosine, sine) with the wrapper passing the cosine first 33; that with the
// row form 164 (930 B); `i <= 7` with the row form 163 (930 B); the cosine-first parameters with `i <= 7` 35. Body
// unchanged.
// M3 lane 7 r274 (fast screen with 0x2980d0, 0x297660, 0x296e60 and 0x146320 MATCH each run; control 13): the in-place
// helper's cross_j computed ahead of the projection 153 (928 B); the helper's dot read k first, `k + (i + j)`, 13 (same
// code: the candidate's leaf weights stay i 0x8008, j 0x4008, k 0xc008, so the text read order does not number them);
// diagnostic, the loop score through 0x26db50's file's two-vector dot 124 (928 B). Lane 6 r275's merged-helper lead
// rebuilt: with the grouped score 53, with a plain i + j + k score 8 (left: cross i's `v.k * axis.j` operand order and
// the score's order). Rank reading of that 8 form: the candidate's three leaves all weigh 0x4008, so the loop score's
// products sort by forward's member ranks (j 0x2c0, i 0x280, k 0x120), while the selected test's dot needs forward's j
// above its k and retail's loop needs i > k > j; both read the same three members, so no order of first references
// gives both. On the 8 form: the candidate array at function scope 8; forward's k cleared through a pointer to the
// member 52. Body unchanged.
// M3 lane 13 r201 (h2m fast with 0x296e60, 0x297660, 0x2980d0, 0x146320 and 0x24590, MATCH each run; control 13): the
// direction loop's body (copy, rotation, trace and clamped score) as a `__forceinline` helper returning the weighted
// score, the copy inside it 145 (928 B), the copy left in the loop 59, the copy inside on lane 3 r277's merged-helper
// lead (re-measured 6) 142 (927 B); without the `__forceinline` declaration that helper stays out of line (506 B). The
// loop score through the existing basis_dot_xzy (the shared i, then k, then j dot) with the candidate first 59, with
// forward first 58 (the candidate cursor moves to the j member and the rotation's loads follow it), the same on the
// merged-helper lead 146 (928 B) / 144 (927 B); the header's include alone 13 (same code). Body unchanged.
// M3 lane 13 r204 (reduced-image screen with 0x296e60, 0x297660, 0x2980d0, 0x146320 and 0x24590, MATCH each run; control 13): the
// in-place helper taking sine and cosine as `real const &` 33 (the fcos/fsin order flips); the wrapper computing the
// versine and passing it as a fifth argument 145 (927 B); the loop score computed right after the rotation, ahead of
// the trace call 238 (898 B); the helper's rows as compound statements (`*= cosine`, `+= projection * axis`, `-= cross
// * sine`) 143 (926 B); the direction counter as `word` 14 (jb for jl only); the angle with an implicit conversion and
// the versine named ahead of the dot 13 each (same code). Body unchanged.
// M3 lane 2 r205 (reduced-image screen with 0x296e60, 0x297660, 0x2980d0, 0x146320 and 0x24590, MATCH each run; control 13).
// The shared rotation helper of 0x146320's file (the one matched 0x296e60 calls) in place of this file's in-place copy:
// through the angle wrapper with the loop score through dot3f(&directions[i], &forward) 32 (re-measured); called at the
// site on a named angle with named sine and cosine locals and that dot3f score 35; through the wrapper with the score
// written flat i, j, k 25 and flat i, k, j 25 (the same code: every row and both other crosses are retail's, left the
// dot's k, j, i order with the axis j loaded late, cross k's `v.i * axis.j` and the score's j, i, k); called at the site
// with the angle product written in both trig arguments and dot3f(&forward, &directions[i]) 140 (928 B); at the site with
// named sine and cosine locals and this body's grouped score 128 (928 B). Rank reading of this body's last sort: the
// candidate's i, j, k weigh 0x18008, 0x14008, 0x1c008, the axis's 0x12008, 0x18008, 0x10008, the cosine 0x10360, the
// projection 0x11c20 and forward's i, j, k 0x10280, 0x102c0, 0x10120; the three sums left need the dot's j product over
// its i product (0x0048 under 0xc048), the j row's cosine product over its projection product (0x46f8 under 0xb878) and
// the score's i product over its k product (0x8538 under 0xc278). With forward's members ranking as plain locals the
// score needs the candidate's i level with its k, and the rotation then needs both level with the axis j, the ties
// falling as the first sort left them. Body unchanged.
// M3 lane 5 r301 (reduced-image screen with 0x2980d0, 0x297660, 0x296e60 and 0x146320 MATCH each run; control 13). Forms
// that name the rotation's inputs as locals in the in-place helper, so that they rank as declared locals: the axis's
// three components read into locals ahead of the dot 233 (905 B), the vector's three components so 232 (902 B), both
// 211 (931 B); the axis passed to the helper by value 222 (924 B; all four move the frame from +0x2); forward's i and j
// copied member by member ahead of the k clear 204 (927 B); the candidate copied from the actor's facing member by
// member in i, j, k order 126 (925 B). Re-measured: the up axis named in a pointer ahead of the loop 143. Body unchanged.
// M3 lane 2 r207 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660 MATCH each run; control 13). The
// shared rotation in place of this file's in-place copy, grid of rotation x score x locals (rotation through the angle
// wrapper / at the site on a named angle / at the site with named sine and cosine; score grouped `(i + k) + j`, flat
// i, j, k, dot3f(&dir, &forward), dot3f(&forward, &dir), flat i, k, j; locals as main, no `best` pointer, no
// `structure` local): wrapper 124/123/25, 25/41/143, 32/31/128, 32/31/128, 25/41/143; site 123/123/4, 35/25/141,
// 32/28/127, 32/28/127, 35/25/141; named trig 128/124/9, 25/25/141, 35/31/128, 35/31/128, 25/25/141. Kept (first
// held at review because the full check lost 0xc2d00, a layout-sensitive function, then landed by machine 3 once
// that loss was accepted): the site call with the grouped score and no `structure` local, 4 (the private in-place
// copy and its angle wrapper removed).
// On the 4 form: the fraction default ahead of the copy, the angle ahead of the copy, the angle ahead of the fraction,
// both ahead of the copy 4 each (same code); the fraction after the rotation 126 (927 B); the angle as
// `0.785398185f * (real)i` 4, with an implicit conversion 4; `best_index` and `best_score` ahead of the array 4, the
// best score ahead of the best index 6 (with the array first or last); the pathfinding pointer as a ternary 213; the
// actor fetched ahead of the result 4; the loop counter declared ahead of the loop 4; `i++` 4; `sinf`/`cosf` 139
// (927 B), one of them 80/80; the float overloads `sin(angle)`/`cos(angle)` 4 (same code); a named sine 14, a named
// cosine 35, both cosine first 25; the existing `__forceinline` pathfinding getter of 0x299460's file 126 (927 B), at
// both calls 236 (934 B); the current direction as a named pointer or reference through the loop body 145/145
// (928 B). Diagnostics on the 4 form: 1-7 unused initialised longs at the top 14/4/4/4/4/4/4; redundant paren pairs
// on the angle 84/147/149. The shared rotation's own spelling, tried on the 4 form and restored: each cross term's two
// products written axis first, singly or together, 17 combinations 4 each (the products are sorted by rank); the dot
// written flat in the other five orders 4 each (0x296e60 lost in three), grouped as a pair plus one in all six orders
// 143-145 (927 B; 0x146320 or 0x296e60 lost).
// M3 lane 16 r248 (reduced-image screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run; control 4). Rank
// reading of the last sort: the rotation's leaves weigh v.i 0x18008, v.j, v.k and axis j 0x14008, axis i 0x12008 and
// axis k 0x10008, so cross k's `v.i * axis.j` puts v.i first (retail axis j) and cross i's `v.k * axis.j` is a tie that
// comes out axis j first (retail v.k). Forms: the trace record at function scope 4 (same code); the loop's trace into its
// own loop-local record 142 (927 B); the direction loop bottom-tested 4 (same code); the shared rotation `__forceinline`
// 4 (same code; 0x146320 and 0x296e60 MATCH); the angle and the rotation in their own block with the fraction after it
// 126 (927 B), with the fraction first 4 (same code). Body unchanged.
// M3 lane 8 r292 (reduced-image screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run; control 4).
// Forms: the candidate array declared at the head of the location block, ahead of forward, 4 (same code); the
// pathfinding pointer fetched inside the actor test after the three tests 231 (911 B); a per-iteration named pointer
// to the up axis at the rotation 140 (927 B); the direction counter a `long` with the best index converted at its
// store 219 (899 B); forward built through vector3f_assign from the actor's i and j with a zero k 205 (928 B). Body
// unchanged.
// M3 lane 5 r306 (reduced-image screen with 0x2980d0, 0x297660, 0x296e60, 0x146320 and 0x24590, MATCH each run; control
// 4): the score's products written forward-first 4; `real score;` declared at the loop body's top and assigned at the
// score 4; the fraction declared bare and set in an if / else on the trace hit 99 (first +0x2); the trace and the
// rotation given `directions + i` 4 (the 4s the same code); the fraction as one ternary on the trace hit, no default,
// 99 (first +0x2). The last reassociation pass sorts only the score and the tail dot here (the cross terms' products
// are not in it), so the two cross operand orders are settled outside that sort. Body unchanged.
// M3 lane 5 r307 (reduced-image screen with 0x2980d0, 0x297660, 0x296e60, 0x146320, 0x24590, all MATCH; control 4):
// the shared rotation's two differing products spelled the other way round 4; its dot spelled axis first in each
// product 4; the angle computed ahead of the copy into the direction 4 (the three the same code); the loop walking a
// direction pointer for the copy, rotation, trace and score 176; the fraction defaulted after the trace call 130
// (first +0x2). Diagnostic: the same rotation defined inline in this file too, with either spelling, 4 (same code):
// neither pass sorts the rotation's memory-by-memory products, so neither the spelling nor the module sets their
// operand sides. A named direction pointer, per iteration 145 (928 B), or one pointer for the loop and the best
// direction 145 (926 B). Body unchanged.
// M3 lane 14 r212 (reduced-image screen with 0x296e60, 0x297660, 0x2980d0, 0x146320 and 0x24590; control 4). Rank
// reading: in the last sort v.i (reached through its own induction pointer) ranks above the axis j and v.k ties it,
// the tie falling to the first sort, where the axis pointer's members outrank the vector's. Forms: the up axis passed
// as `(vector3f const *)g_4687b0` 4 (same code); the shared rotation's rows written cosine term, cross term,
// projection term 82 (0x296e60 291, 0x146320 45); its rows with the scalar first (`cosine * v`, `sine * cross`) 4
// (same code, callers MATCH); its cross terms ahead of the dot 160 (931 B); its projection as one expression with no
// dot or versine local 129 (927 B; 0x146320 10). Diagnostic: the loop's path query given forward instead of the
// direction 24 (the two product orders unchanged). Body unchanged.
// M3 lane 5 r308 (reduced-image screen with 0x2980d0, 0x297660, 0x296e60, 0x146320 and 0x24590, MATCH each run; control
// 4). Rank reading of the last sort with the six leaves labelled through the score rows and the three row sums (levels
// in steps of 0x2000): the vector's i, j, k weigh 4, 2, 2 and the axis's 1, 2, 0. The vector's three and the axis's j
// and k are loads through address temporaries, which weigh 0x4000 x (the temporary's number mod 4) + 8: they move two
// levels at a time and not with the count of locals (one or two unused initialised longs or floats, a named sine or
// cosine: the first sort's ranks move, the last sort's do not). The axis's i is a load through the up-axis global's own
// number (level 1). Retail's nine products, its dot order j, i, k (a flat sum is sorted, ties staying k, j, i as the
// first sort left them) and its three row sums leave one assignment on these weights: vector 4, 4, 6 and axis 0, 4, 2.
// The vector's k then outranks its i, so retail's score order i, k, j cannot come from a sorted sum either.
// Levels read for each form (vector / axis; not scored unless a score follows): a copy of the rotation in this file
// 4,2,2 / 1,2,0 (the same); its dot grouped (j + i) + k or (i + j) + k 2,0,4 / 1,2,6, i + (j + k), (j + k) + i or
// (k + j) + i 2,0,4 / 1,4,2, (i + k) + j 2,0,4 / 1,6,2; the fraction after the angle, the angle ahead of the copy, the
// best score ahead of the best index, the selected test as dot3f(&forward, best), `best_score < score`, the score's
// products forward first, the trace given `directions + i`, no `best` pointer: all 4,2,2 / 1,2,0. The score flat
// i, k, j 4,4,4 / 1,0,6; through dot3f 4,4,6 / 1,4,2; as three statements (`score = i product; score += k product;
// score += j product;`) 2,0,0 / 1,4,2, scored 53 (924 B: the sum stays i, k, j, seven products flip). A direction
// pointer (`vector3f *direction = &directions[i];`) for the trace and the score raises the vector's k one step over
// its j: grouped score 6,4,6 / 1,6,4, scored 146 (928 B); flat score 4,4,6 / 1,4,2, scored 127 (928 B: all nine
// products retail's, the dot i first since the axis's i weighs 1, the score k first); statements score 4,2,4 /
// 1,0,6, scored 144 (927 B). That pointer for the copy only, or for the copy and the rotation, lifts all five
// temporaries one step: grouped 6,4,4 / 1,4,2, scored 123 (928 B); flat 6,6,6; statements 4,2,2 / 1,6,4. The selected
// test's dot written out in place of dot3f also lifts all five one step, scored 123 (928 B, the tail changes). The
// copy member by member k, j, i 6,4,4 / 1,6,4. `sinf`/`cosf` 0,6,6 / 1,6,4. The up axis in a pointer local: its load
// then weighs the local's number, 5 declared ahead of the loop, 6 ahead of the copy, 7 ahead of the fraction, 0
// between the fraction and the angle, 1 at the rotation, and the vector's three rise one step (6,4,4 / 0,2,0 between
// the fraction and the angle): scored there 137 (926 B), with the statements score 137 (926 B), with the dot3f score
// 50 (924 B). No form read has the vector's i level with its j and its k one step above together with the axis's i at
// 0 and a score kept in i, k, j order. Body unchanged.
// M3 lane 8 r296 (reduced-image screen with 0x296e60, 0x146320, 0x297660, 0x2980d0 and 0x24590, MATCH each run; control
// 4): the angle step as a file-scope `static real const` 8 (the rotation dot then starts with the k product, the two
// cross products unchanged); the loop bound as `sizeof(directions) / sizeof(directions[0])` 5; the best update as
// `if (score <= best_score) continue;` 68 (928 B); the angle written out in both trig calls, no `angle` local, 144
// (926 B); the selected test as `best_index >= 0` 15. Body unchanged.
// M3 lane 15 r210 (reduced-image screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run; control 4).
// Rank reading of the last sort, unchanged: the vector's i, j, k weigh 0x18008, 0x14008, 0x14008 and the axis's
// 0x12008, 0x14008, 0x10008; with the first sort leaving the axis ahead on ties, retail's nine products need the
// vector's k above the axis j and the vector's i level with or under it (here the i is the one above). Forms: the copy
// and the rotation in one file-local inline helper (in, axis, sine, cosine, out) 478 (660 B: it stays a call), with
// the out pointer first 478; that helper always expanded with the parameters (in, axis, sine, cosine, out) 141
// (928 B), (out, in, axis, sine, cosine) 124 (928 B), (in, out, axis, sine, cosine) 124 (928 B), the first with the
// angle ahead of the fraction 155 (931 B); a named pointer to the current direction for the trace call only 14, for
// the rotation only 14, for the rotation and the trace 14 (the tail dot's products turn as well), for the score only
// 146 (928 B). Body unchanged.
// M3 lane 4 r322 (fast screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run; control 4): the
// rotation through the shared header's other existing helper (cross i first, dot axis-first) 129 (927 B; inlined
// from this file, so its products join this file's sorts); that header only included 4 (same code); named cosine
// and sine locals in the call's order ahead of the rotation 25; the counter declared ahead of the `for` 4 (same
// code); the angle ahead of the fraction 4 (same code, as listed); the direction copy member by member i, j, k 92
// (931 B). Body unchanged.
// M3 lane 3 r371 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4). Rank reading of the
// last sort, re-read: vector i, j, k 0x18008, 0x14008, 0x14008, axis i, j, k 0x12008, 0x14008, 0x10008; retail's two
// cross products need the vector's k strictly above the axis j and its i at or under it. Forms: the rotation through
// the shared header's in-place helper with the named k (the one matched 0x2551f0 expands) 244 (894 B); the candidate
// array declared at function scope 4; the trace record at function scope 4; the selected pointer declared at function
// scope with a NULL start 4 (the three 4s the same code); a named direction pointer for the second trace call and the
// score through dot3f 127 (928 B: the rotation's nine products become retail's, the trace call's pushes and the dot's
// two first products move). Body unchanged.
// M3 lane 3 r372 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4): the location's sector
// index read once into a `long` after the 0x26c180 call and used at the test and both trace calls 135 (first +0x2); the
// best update storing the index ahead of the score 6; the angle `real const` 4; the selected test written
// `dot3f(best, &forward) < 0.7f` 4; the hit fraction as `0.2f * trace.distance` 4 (the 4s the same code). Body unchanged.
// M3 lane 6 r308 (reduced-image screen with 0x296e60, 0x146320, 0x297660, 0x2980d0 and 0x24590, MATCH each run; control
// 4): the angle as `0.785398185f * (real)i` 4 (same code); the pathfinding pointer as one conditional expression 213
// (first +0x38); the score's floor as `if (0.6f > score) score = 0.6f; score *= fraction;` 63 (first +0x55); the facing
// copied into a loop-local vector, rotated there and then stored into the array 194 (first +0x2); the best index a
// `long` 193 (first +0x37). Body unchanged.
// M3 lane 12 r250 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4; without 0x146320 in the
// list the rotation stays a call, 466 at 672 B, so every screen here lists it). Last-sort ranks re-read, unchanged: the
// vector's i, j, k 0x18008, 0x14008, 0x14008 and the axis's 0x12008, 0x14008, 0x10008. Forms: the rotation given
// `directions + i` 4; the score as one flat sum i, k, j 141 (927 B); the direction array declared ahead of the trace
// record 4; the normalizer's test written `0.f < ...` 4; the score's product written `fraction * (...)` 4 (the 4s the
// same code). Body unchanged.
// M3 lane 13 r221 (reduced-image screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run; control 4):
// the selected vector stored into the specification member by member 134 (925 B); the loop counter a `word` 5; the
// horizontal forward built ahead of the sector test, with the length test joined to it by `&&` 16 (first +0x76); the
// selected pointer declared inside the selected test, the test reading the array element 142 (927 B); the
// specification's vector stored by memcpy 145 (928 B). Body unchanged.
// M3 lane 5 r316 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4), each on the 4 form:
// the trace record typed as the header's named sector-trace view with `trace.blocked` for the first-byte read 4; the
// loop's trace through the eight-argument declaration 4 (the two 4s the same code); the first trace so 20 (first
// +0x13b: cross i's `v.k * axis.j` then loads v.k first as retail, but the dot's j product and the j row turn), both
// traces so 20; the clamped sum named `dot` ahead of the clamp 14. On the first-trace 20 form: the named `dot` 30; the
// sector-trace view 20; the angle ahead of the copy 20; the fraction ahead of the copy 20; the angle constant first 20;
// the score written forward first 20; `directions + i` at the rotation 20 (the 20s that form's code); the best score
// declared ahead of the best index 22. Body unchanged.
// M3 lane 1 r236 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4): the clamped,
// fraction-scaled score named `weight` (compared and stored) 14; the clamp as `if (0.6f > score) score = 0.6f;` then
// `real weight = score * fraction;` 72 (first +0x55); `real weight = fraction * (...)` with the clamp inside 14; the
// dot named `alignment` with the weighted product `weight` 14 (the 14s keep both rotation operand swaps and turn the
// tail's products); the loop's hit test written `!= 0` 4 (same code); re-measured, the structure global held in a view
// pointer local for the count test and the pathfinding read 123 (928 B). Body unchanged.
// M3 lane 8 r306 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, MATCH each run; control 4):
// the loop score computed ahead of the loop's trace call, clamped and scaled after it, 238 (898 B); the pathfinding
// pointer formed after the 0x210770 call 220 (first +0xb); a location pointer `&actor->location` named after the
// 0x26c180 call for every location read 247 (898 B); the result flag declared after the pathfinding pointer 13 (first
// +0x30); the clamp as `score > 0.6f ? score : 0.6f` 6. Body unchanged.
// F539: +0x1ee still trades the sources of two axis-j products. With the shared rotation, basis_dot_xzy
// for ranking candidate / forward first 55/60 (EDI follows j instead of k), direct eight-argument traces 55,
// candidate pointer from the trace / facing copy 55/57, early axis with wrapped / direct traces 139/138,
// post-rotation pointer and direct traces 55. All three products named with wrapped / direct traces 141/143,
// i-k subtotal then j with direct traces 20, also naming the axis before the angle 137.
// M3 lane 8 r307 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, all MATCH unless noted; control
// 4). In the shared rotation helper of 0x146320's file: its dot written j, k, i 4 (same code); its cross terms declared
// j, k, i 4 (same code); declared i, k, j 20 (first +0x17b; 0x296e60 32, 0x146320 18); the three cross terms ahead of
// the versine and projection 162 (934 B; 0x296e60 288, 0x146320 72). Here: the trig through sinf and cosf 139 (927 B).
// Body unchanged.
// M3 lane 16 r265 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, all MATCH each run; control
// 4). Left: the rotation's two axis-j products (retail's k cross term `axis.j * v.i`, i cross term `v.k * axis.j`). A
// direction pointer local formed after the rotation call, used by the second path probe and the score (score written
// flat) 127 (928 B: all nine rotation products in retail's order, the dot's first two products swap); on that form an
// up-axis pointer local between the fraction and the angle 50 (924 B), at the loop body's top 39, after the direction
// copy 172 (911 B), after the angle 39; the 127 form with the fraction after the angle 127 (same code), and with the
// up-axis pointer local between the angle and the fraction 50. Body unchanged.
// M3 lane 13 r229 (reduced-image screen with 0x296e60, 0x146320, 0x297660 and 0x2980d0, MATCH each run unless noted;
// control 4). In the shared rotation helper: cross i's second product spelled `axis->j * v->k` 4; that with cross k's
// first product spelled `axis->j * v->i` 4; the dot spelled axis-first in each product 4 (the three 4s the same code:
// the operand sort ignores spelling here); the cross terms through the existing cross3f into a local vector 73
// (0x146320 75, 0x296e60 120); the versine unnamed, `(1.f - cosine) * dot`, 4 (0x146320 6 at 547 B). Body unchanged.
// M3 lane 2 r227 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run unless noted; control 4). Rank
// reading of the last sort: the candidate's i, j, k rank 0x18008, 0x14008, 0x14008 and the axis's 0x12008, 0x14008,
// 0x10008; retail's operand sides need the candidate's k strictly above the axis j while its j stays at or under it
// (the dot's j product keeps the axis first), so retail ranks the candidate's j and k apart, and its i at or under the
// axis j. A redundant float pair in the shared helper's dot (diagnostic, moves every caller): on the j product 43
// (0x296e60 and 0x146320 lost), on the i product 127 (928 B), on the k product 145 (926 B), two pairs on the j product
// 144 (927 B), three 35, on the j and the k product 135 (927 B). Forms here: the sine named ahead of the call 14; the
// cosine named ahead of the call 35; the up axis copied into a `vector3f const` local ahead of the loop and passed by
// address 231 (941 B, frame 0xc0); the fraction declared bare at the array's scope and set to 1 in the loop 4 (same
// code); a direction pointer stepped beside the counter for the copy, the rotation, the trace and the score 176. Body
// unchanged.
// M3 lane 8 r312 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4). Forms: a direction
// pointer declared at the loop body's top and used only by the path probe and a flat score 127 (928 B); a `const`
// direction pointer formed after the rotation for the probe and a dot3f score 127 (928 B); the dot3f score with an
// up-axis pointer local between the angle and the rotation 39, declared beside the direction array 48; the up-axis
// pointer between the fraction and the angle with a direction pointer for the probe and the grouped score 73.
// Re-measured: the dot3f score with the up pointer between the fraction and the angle 50. Body unchanged.
// M3 lane 3 r384 (reduced-image screen with 0x296e60 and 0x146320, MATCH each run; control 4): the angle, then the
// fraction, then the copy at the loop body's top 4 (same code); the loop's hit test read as `(byte)trace.unknown00` 14;
// both hit tests so 14; the entry test as `object_index == NONE && !(unknown229 || direction_locked)` 4 (same code); the
// facing copied once into a `vector3f const` local beside the array and copied from it in the loop 223 (940 B). Body
// unchanged.
// M3 lane 1 r244 (fast screen with 0x296e60 and 0x146320, MATCH each run unless noted; control 4). Pass-2 operand
// ranks re-read, unchanged: v.i 0x18008 over axis j 0x14008 (cross k), v.k tying axis j (cross i, axis first from the
// first sort). In the shared rotation helper: the versine declared ahead of the dot 4; each row written projection
// term first 4 (both the same code); the three rows computed into named reals and stored after 155 (928 B; 0x296e60
// 265, 0x146320 63); each row's projection and cross terms grouped in parentheses 67 (0x296e60 332, 0x146320 67); the
// cross terms declared k, i, j 20 (0x296e60 32, 0x146320 18). Body unchanged.
// M3 lane 15 r226 (fast screen with 0x296e60 and 0x146320, MATCH each run; control 4): the loop's hit test held in a
// named bool 14; the up axis bound as a `vector3f const &` ahead of the loop and passed by address 131 (927 B); the
// direction copy through memcpy 123 (928 B); the best pointer as `directions + best_index` 4 (same code); the final
// alignment dot3f with its arguments swapped 4. Body unchanged.
// M3 lane 3 r386 (fast screen with 0x296e60 and 0x146320, MATCH each run; control 4). Second-sort ranks re-read,
// unchanged (v.i 0x18008 over axis j 0x14008; v.k ties axis j, the first sort having put axis j first). Forms: a pointer
// to the actor's facing taken ahead of the sector test, used for the forward copy and the loop's copy, 147 (927 B);
// the trig arguments as `(double)angle` 52 (first +0x15b); forward declared ahead of the sector test 15 (first +0x76);
// a direction pointer formed after the copy, used by the rotation, the loop's trace and the score, 67 (first +0x55);
// the angle declared `double` 80 (first +0x55). Body unchanged.
// M3 lane 2 r231 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, all MATCH each run; control 4).
// A grid of three choices taken together, 36 builds: the score as main's grouped sum, as dot3f(direction, &forward) or
// as dot3f(&forward, direction); the first trace and the loop's trace each through the nine-argument declaration or
// the eight-argument one; the direction as `directions[i]` everywhere, as a pointer formed after the rotation for the
// trace and the score, or as a pointer formed first for the copy, the rotation, the trace and the score. The loop
// trace's spelling never changes the code. Grouped sum: no pointer 4, 20 (first +0x13b) with the first trace
// eight-argument; late pointer 146 (928 B, first +0x55), 135 with the first trace eight-argument; full pointer 145
// (928 B) either way. dot3f, the same scores both ways round: no pointer and late pointer 127 (928 B, first +0x55), 139
// with the first trace eight-argument; full pointer 73 (924 B), 126 with the first trace eight-argument. Also: both
// traces through a file-local seven-argument inline forwarding to the eight-argument declaration 9 (first +0x1ee),
// the first only 9, the loop's only 4; the pathfinding pointer read through a file-local inline getter 126 (927 B,
// first +0x55), with the seven-argument inline on both traces 127, on the first 127, on the loop's 126, with dot3f 35
// (924 B), with both 38; the seven-argument inline with dot3f 128 (928 B). The loop optimiser's view on main: six
// reduced pointer values for the direction's components, one pair merged, so one walking pointer serves k and j and
// the pointer for i is derived from it each pass. Body unchanged.
// copy_vector for the rotating input, horizontal input, winner, both inputs or all three 155/214/130/227/222.
// With function_29962f, dot3f or basis_dot_xzy for ranking 35/145, both eight-argument traces with the
// grouped score, dot3f or basis_dot_xzy 138/38/145. The getter with dot3f fixes cross k but loads axis k early.
// dot_product2d_stepwise plus height for ranking, acceptance or both 145/143/54. Adding the planar dot to
// the height product 18 (EDI follows j, both cross orders still differ), adding height to the planar dot 145.
// actor_moving_get and actor_get with their own record views 4/4 (same code), with both direct traces 20/20.
// The movement view with dot3f for ranking 127.
// M3 lane 13 r236 (fast screen with 0x296e60 and 0x146320, MATCH each run; control 4): the selected test's dot named
// `alignment` and tested `alignment < 0.7f` 123 (928 B, first +0x55; every rotation leaf of the last sort rises two
// steps but the axis i); the clamped score named ahead of the fraction product 14 (the rotation's ranks unchanged, the
// score's turn); the direction loop's counter renamed 4 (same code). On the direction-pointer form (pointer formed after
// the rotation, used by the loop's trace and a flat score; re-read: vector i, j, k at 4, 4, 6 and axis 1, 4, 2, so both
// cross terms come out as retail's while the dot's i product now leads): the flat score in each of its six orders 127
// (928 B, same code each); the angle ahead of the copy 127. Body unchanged.
// M3 lane 6 r325 (fast screen with 0x296e60 and 0x146320, MATCH each run; control 4). Re-measured: a `const` direction
// pointer formed after the rotation, used by the loop's trace and a flat score, 127 (928 B, first +0x55). LEAD, not
// kept: that form with the clamp and the fraction product as two statements, `score = 0.6f > score ? 0.6f : score;
// score *= fraction;`, 25 at 924 B, first +0x287: every rotation product, the frame and the size are retail's; left the
// loop score's order (ours k, j, i, retail i, k, j) with the fraction and the product temporaries in each other's XMM
// registers, and the selected test's dot (XMM0 and XMM1 swapped, its last product loading forward first). A grid of 64
// (pointer after the rotation or none; up axis direct, named ahead of the loop, named in the loop or bound by
// reference; angle named or written in both trig arguments; clamp in one or two statements; fraction declared before or
// after the copy): late pointer with the angle in the calls 54 (one statement) / 63 (two); late pointer with a named or
// referenced axis 39 (named angle, one statement), else 136-169; no pointer, two statements 63; no pointer with the
// angle in the calls 144/145; the fraction's place never changes the code. On the 25 form: the score grouped `(a + b) +
// c` in its six orders 127 or 141 (928 B), `a + (b + c)` likewise; the score as dot3f(direction, &forward) 15 (924 B,
// first +0x287), dot3f(&forward, direction) 15 (same code); the score through `directions[i]` flat 143 (928 B), grouped
// 72; the selected test with dot3f's arguments swapped 25, written `dot3f(...) < 0.7f` 25, hand-written j, k, i 25,
// grouped 127; the clamp as an if statement 25, `score = score * fraction` 25, `score = fraction * score` 25; the score
// written forward first 25; the pointer formed just ahead of the score 25; the flat score in all six orders 25 (the 25s
// the same code). On the dot3f form (15): the clamp as an if statement 15, as `score < 0.6f` 15, as `score >= 0.6f ?
// score : 0.6f` 127 (928 B), as `0.6f <= score ? score : 0.6f` 127, in one statement 127; the product written fraction
// first 15; the product moved to the best-score test 15; dot3f(&directions[i], &forward) 15, also at the trace 15; the
// pointer non-const 15; the counter `long` 215 (902 B, first +0x2); a file-local inline dot in each of the six flat
// orders 15 each (same code: the sum is sorted), in `a + (b + c)` form 127 or 141; the clamped score named (`clamped`,
// or the dot named and the score clamped from it) 127; the ternary written with the dot3f call in both arms 75.
// Diagnostic: dead longs at the top, K = 1..32, 15, or 25 at K = 3, 11, 19, 27, 28. Rank reading of the last sort on
// the dot3f form: forward's k (numbered at its clear) ranks far under its j and i, the candidate's k load above its j
// and i; the six dot orders leave every rank where it was. A grid of 40 on the score through basis_dot_xzy, three `+=`
// statements, an i + k subtotal then `+=` j, or grouped (clamp one or two statements, first trace through the eight- or
// nine-argument declaration, late pointer or none): basis_dot_xzy with a two-statement clamp 38 (first +0x123), 41 with
// the eight-argument trace, one statement 55, its arguments swapped 57-60; three statements 144-147 (927 B) with the
// pointer, 42 or 53 without; the subtotal or the grouped sum without the pointer, one statement 4 (main's code), 20
// with the eight-argument trace, else 61-146. Dead longs on the basis_dot_xzy two-statement form: 38, 41 or 48. A grid
// of 70 adding the angle named or written in both trig arguments and the up axis direct, named ahead of the loop or
// named in it: best basis_dot_xzy(direction, &forward) with a one-statement clamp, the late pointer, the angle in the
// trig arguments and the axis direct, 16 (924 B, first +0x123: the score is retail's i, k, j, but the loop's walked
// pointer sits on the j component where retail's sits on k, and cross k's `axis.j * v.i` loads v.i first); three
// statements without the pointer, angle in the calls, 17 (first +0x13b); the rest 57-176. On the 16 form: no pointer
// 16; the dot's arguments swapped 29; the fraction ahead of the copy 16; declared at the hit test 134 (first +0x2);
// after the rotation 131 (927 B); as a ternary 101; the first trace through the eight-argument declaration 31; the
// product fraction first 16; the selected test through basis_dot_xzy 135 (929 B); `directions + best_index` 16; `score
// > 0.6f ? score : 0.6f` 18; the dot named `alignment` 16; the dot, the clamp and the product as three statements on a
// named alignment 146; the angle constant first 16; `directions + i` 16; named sine and cosine 20; the pointer formed
// after the copy 16; forward declared bare and then assigned 16; 41 pairs of these 16-147; a non-const pointer formed
// ahead of the copy for the copy and the rotation 139 (927 B), formed after the copy 145 (928 B); the up axis in a
// pointer local 143 (926 B); the selected copy as `directions[best_index]` 16, the tail with no `best` pointer 16; the
// best score declared ahead of the best index 18 (first +0x112); `best_score < score` 16; the clamp in two statements
// 146 (926 B), as an if 146. The score staged by hand in the body instead of through basis_dot_xzy (its body written
// out, its j copy moved first, or the j copy interleaved with the k product) 26 with a one-statement clamp (first
// +0x123; 52 without the pointer), 135-146 with two statements; a named j product, or a named k product, added last or
// first 139 (927 B), 77 with two statements (93 without the pointer). Annealing rewrite searches from main's body
// (about 100 variants, best 4), the dot3f form (about 40, none below 15) and the 16 form (about 160 variants, none
// below 16). Body unchanged.
// M3 lane 5 r328 (fast screen with 0x296e60 and 0x146320, MATCH each run; control 4). Re-measured lane 6 r325's lead
// (a `const` direction pointer after the rotation for the loop's trace and a flat score, the clamp and the product as two
// statements) 25 at 924 B: with registers masked only the loop score's order (ours k, j, i; retail i, k, j) and the
// selected test's last product differ. Forward built member by member on that lead, i then j then the k clear 200 (927
// B, first +0x55), j then i 200, the k clear first 195 (924 B, first +0x85), through the existing vector3f_assign 196
// (924 B, first +0x82); on main, j then i then the k clear 205 (928 B). Body unchanged.
// F643: dot3f_kij for ranking 61, with a separate clamp 144, the angle at both calls 137,
// for both dots 145. The i-k subtotal or just k before the hit test 34/145. Moving dot3f or
// the bounded dot3f before that test 127/20 (the latter matches through the trace at +0x277
// but sums k,j,i before testing the hit), the bounded grouped sum 70. Scaling all candidate
// or forward components in place in scalar locals 142/143, with a separate clamp 123/60.
// A best-score update taking the grouped sum or dot3f 4/127, dot3f with a separate clamp 127.
// Starting the score at trace clearance 4/127, weighting the two clamp arms separately 84/133.
// Both 4s leave the two axis-j products reversed.
// M3 lane 1 r251 (fast screen with 0x146320 and 0x296e60, MATCH each run unless noted; control 4). Pass-2 rank
// reading: v.j and v.k tie (0x14008) because the shared helper's flat dot puts four nodes between their first reads,
// while retail's ties need v.j at or under axis j and v.k above it, so the two must sit on different levels. In the
// shared helper: the dot through dot3f(v, axis) 4, dot3f(axis, v) 4 (same code); the projection as `dot3f(v, axis) *
// (1.f - cosine)` with no dot or versine local 150 (926 B; 0x146320 10, 0x296e60 265); the dot as `i + j` then `+= k`
// 144 (927 B; 0x146320 6, 0x296e60 67), as three statements 143 (928 B; 0x146320 4, 0x296e60 64), as `i` then `+= j +
// k` 127 (928 B; 0x146320 6, 0x296e60 254). Body unchanged.
// andrewnakas lanes HH and HI (fast screen with 0x146320 and 0x296e60, MATCH each run; control 4; forced builds with
// the setter gate opened at the previous function). Forced bound MATCH: the 4 is exactly two reassociation decisions
// in the inlined rotate_vector_146320 (product at +0x1eb from the equal-rank pair 0x14008, product at +0x209 from
// 0x14008 vs 0x18008); any one of the four pairs of single rank forces gives a byte match, singles give 2 at best.
// The deref classes (v.i 0x14008, v.j 0x14008, v.k 0x18008, a.i 0x10008, a.j 0x14008, a.k 0x12008) come from the
// helper's address temps and are fixed before any commutative spelling is seen: in the shared helper all 64 cross
// operand orders, 47 dot term/operand orders, 12 declaration orders and `(*v).i` keep 4 (both peers MATCH); of the
// 240 dot/versine/projection/cross orders only DIVPJK and DVIPJK keep both peers (this one 9); `dot * (1.f -
// cosine)` 4 (0x146320 6); axis before v in the signature and all callers 15 (fixes +0x209 but flips the dot's
// v.j*a.j load); cosine before sine breaks 0x296e60 (291). Peers need: dot first, rows in i, j, k order, crosses
// after the projection in ijk, jik or jki, sine before cosine. Body unchanged.
// M3 lane 16 r284 (fast screen with 0x146320, 0x296e60 and 0x2980d0, MATCH each run; control 4, the two products of
// the inlined rotation at +0x1ee and +0x209). The rotation through the existing header twins: the cross-i-first one 129
// (927 B, first +0x55), the one with the vector's k named 244 (894 B, first +0x2); the candidate copied from the facing
// member by member, i, j, k, 92 (931 B, first +0x55); diagnostic, not kept: an identical copy of the shared rotation
// as a file-local inline in this file 4 (the same code, so a header home for the helper would not move the ranks); the
// angle product written constant first 4 (same code). Body unchanged.
// M3 lane 5 r340 (fast screen with 0x296e60, 0x146320 and 0x2980d0, all MATCH unless noted; control 4). Forms: the up
// axis in a `vector3f const *` local declared at the function's top 179 (first +0x2), declared ahead of forward 165
// (first +0x2); re-measured on this base, forward declared bare and then assigned 4 (same code). In the shared
// rotation helper: the vector's three members read into named reals at its top 467 (671 B; 0x146320 149, 0x296e60
// 299), those and the axis's three 464 (674 B; 0x146320 149, 0x296e60 349); the helper `__forceinline` 4 (same code).
// Body unchanged.
// M3 lane 15 r243 (fast screen with 0x296e60, 0x146320 and 0x2980d0, all MATCH each run; control 4): the loop's hit test
// read through a `bool` view of the first byte 4 (same code); the best-index test written `NONE != best_index` 4 (same
// code); the loop score read through a `vector3f const &` bound to the element just ahead of it 146 (928 B, first
// +0x55); the selected test written `!(dot3f(best, &forward) >= 0.7f)` 38 (first +0x55); the best test written
// `!(score <= best_score)` 68 (928 B). Body unchanged.
// M3 lane 15 r244 (fast screen with 0x296e60, 0x146320 and 0x2980d0, all MATCH each run; control 4, the rotation's
// two products at +0x1ee and +0x209): the publication arm storing the vector ahead of the type 12; the best-index test
// and the selected dot joined in one `&&` test, the `best` pointer formed inside the arm, 142 (927 B, first +0x55); the
// loop counter declared ahead of the `for` 4 (same code); `result = true` set ahead of the world-space call and the
// publication 15; the entry tests as two guard clauses returning the result 143 (942 B, first +0x55). The two
// products stay in every form. Body unchanged.
// M3 lane 15 r245 (fast screen with 0x296e60, 0x146320, 0x297660, 0x2980d0 and 0x24590, MATCH each run; control 4).
// Rank reading of the last sort (levels in 0x2000 steps, vector i, j, k / axis i, j, k): retail's rotation needs the
// axis k under the projection local (level 0), the axis i at 1 or 2, the vector's k above the axis j and the axis j at
// or above the vector's i and j. Lane 6 r325's 15 form (late const pointer, dot3f score, two-statement clamp) reads
// 2,2,4 / 1,2,0, which fits, so only its loop score's order is left there. Every grouped score (inline or through a
// file-local helper, in each spelling and clamp shape read) gives the level pattern vector i = vector k = axis j, so
// its rotation cannot be retail's; the flat dot gives vector i = vector j = axis j with the vector's k two levels above
// (retail's pattern), but that sum is sorted, and forward's i and j get late numbers in member order (its k is numbered
// at the clear), which puts the k product first: retail's i, k, j would need forward's j numbered before its i with
// the k's number plus 0x100 between them. Level knobs read: a file-local pathfinding getter with early returns lowers
// the axis i one step, the actor lookup written out here raises it one step, a pointer formed for the copy raises the
// five address temporaries two levels. Forms: that getter with the score through dot3f 197 (927 B, first +0x38: the
// getter's select becomes a branch); forward read through a `vector3f const *` local declared beside the array for the
// loop's dot3f score on the late pointer with the two-statement clamp 146 (928 B, first +0x55), also for the selected
// test 137 (928 B); the score through a file-local grouped `(i + k) + j` dot, no pointer, two-statement clamp 141 (928
// B); that on the late pointer with the clamp as an if statement 141 (928 B). Body unchanged.
// M3 lane 5 r343 (fast screen with 0x296e60, 0x146320 and 0x2980d0, MATCH each run; control 4). Forms: the direction
// counter and the best index both `long` 217 (901 B, first +0x2); the candidate copy through memcpy re-measured 123 (928
// B, first +0x55); the actor's facing copied once into a `vector3f const` ahead of forward and used for forward and the
// candidate copies 215 (935 B, first +0x2); the actor pointer declared `* const` 4; the loop score grouped `(j + i) + k`
// re-measured 6 (first +0x20c); a `found` flag set beside the best index and tested in place of `best_index != NONE` 148
// (932 B, first +0x33); the best direction kept as a by-value copy taken at each new best, the tail working on the copy,
// 175 (947 B, first +0x2); the eight candidates rotated in a loop of their own ahead of the trace-and-score loop 229
// (938 B, first +0x2). Body unchanged.
// M3 lane 1 r266 (fast screen with 0x146320, 0x296e60 and 0x2980d0, MATCH each run; control 4): the fraction set in an
// else arm of the hit test, no default at its declaration, 99 (first +0x2: the frame loses the default's cell); the
// direction counter `long` with the best index left `short` 219 (899 B); the loop's hit test held in a named `bool` 14
// (the rotation products still differ, and the selected test's products swap operands); the candidate copied from the
// facing through the existing three-value setter 162 (first +0x55); the published vector written through that setter
// 132 (927 B). Body unchanged.
// M3 lane 1 r267 (fast screen with 0x146320, 0x296e60 and 0x2980d0, MATCH each run; control 4): the clamp through a
// file-local inline maximum of two reals taken by value, `looking_real_max(0.6f, score)`, on main's grouped score 4
// (same code); that inline on `dot3f(&directions[i], &forward)` in one statement with the fraction product 127 (928 B,
// first +0x55); that with the pathfinding pointer read through a file-local inline getter 33 (924 B, first +0x55);
// that with both traces through a file-local seven-argument inline forwarding to the eight-argument declaration 36
// (924 B); the getter and the seven-argument inline with the inline maximum on main's grouped score 127 (927 B). Body
// unchanged.
// F652 used the score floor in the fraction product / separately. The i-k dot through
// dot_product2d_stepwise plus j scored 146/146. Finishing each scaled component before
// reading the next from the candidate or forward scored 142/123 or 143/60, an indexed
// product loop 203/191. With rotate_vector_170d70 the score through dot3f gave 136/129
// (right rotation operand sides, score j,i,k), basis_dot_xzy 152/147 and dot3f_kij
// 151/152 (cursor on j). Starting the sum at candidate or forward i, scaling in place
// and adding k then j gave 142/123 or 143/60. Loading i before the hit test gave
// 116 or 52. The 52 moves the trace to +0x276 and still reverses the k and axis j pair.
// M3 lane 1 r268 (fast screen with 0x146320, 0x296e60 and 0x2980d0, MATCH each run; control 4): forward built member by
// member with its j ahead of its i and the k clear last, on a flat i, j, k score, 193 (924 B, first +0x55: the score's
// products then come out i, k, j as retail's, each loading forward first, and the copy moves through XMM0); forward
// built i, j, k clear with the score through dot3f 196 (924 B, +0x55); the hit fraction multiplied into the default
// (`fraction *= trace.distance * 0.2f`) 135 (927 B, +0x55); the fraction's default set after the loop's trace 130 (924
// B, +0x2); the score in two statements, `k + i` and then j added in front, 4 (same code). Body unchanged.
// M3 lane 16 r293 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, MATCH each run; control 4).
// The two small inlines retail's code suggests, taken together with the late direction pointer and the two-statement
// clamp of lane 6 r325's lead. Q: the pathfinding pointer through a file-local inline getter; W: both traces through
// a file-local seven-argument inline forwarding to the eight-argument declaration; L: a `const` direction pointer
// formed after the rotation for the trace and the score; T: the clamp and the fraction product as two statements; the
// score grouped / dot3f / basis_dot_xzy. W 9 / 128 (928 B) / 55; WT 145 (925 B) / 20 (924 B) / 38; WL 144 / 128 / 55;
// WLT 140 / 20 / 41; Q 126 / listed / 145; QT 31 / 122 / 77; QL 92 / 35 / not run; QLT 144 / 122 / not run; QW 127 /
// 38 / 145; QWT 36 / 123 / 77; QWL 92 / 38 / not run; QWLT 144 / 123 / not run. LEAD, not kept: WT with dot3f, 20 at
// 924 B (first +0x227), has every cross product of the rotation as retail's with no pointer local; left are one pair
// of loads in the j row, the loop score's order (ours k, j, i, retail i, k, j) and the fraction in XMM1 for XMM2.
// Retail's registers there are those of the one-statement clamp. On WT with dot3f: its arguments swapped 20, the
// selected test's swapped 20, the angle ahead of the fraction 20, the clamp through an inline maximum 20, no `best`
// pointer 28, the fraction set in an if / else 103 (first +0x2), dot3f_kij 144 (927 B). On W with dot3f: the maximum,
// either dot swapped, the angle first or no `best` pointer 128 each, the if / else fraction 129. On W grouped: the
// maximum, the selected test swapped, the angle first or no `best` pointer 9 each. QW with dot3f and the maximum 36,
// with the selected test swapped 38; Q grouped with it swapped 126. Body unchanged.
// M3 lane 16 r297 (reduced-image screen with 0x296e60, 0x146320, 0x2980d0 and 0x297660, MATCH each run; control 4).
// Rank reading on lane 6 r325's lead (late const pointer, dot3f score, clamp and product as two statements, 15): the
// score's products weigh i 0x81b8, j 0x81f8, k 0x8238, so the sum comes out k, j, i. A name used directly in the body
// is numbered ahead of every name that comes from an expanded inline, forward's k at its clear (8), its i and j when
// dot3f is expanded (262, 263; numbers run 0-31, then on from 256). Retail's i, k, j from a sorted sum needs j less
// than 32 names after the k clear and i more than 32 after it; a dot that reads i ahead of j cannot give that at any
// count, so retail's loop sum is either grouped or reads j of forward earlier in the body. Written flat with j first
// the numbers do swap (j 22, i 23): 25 on that lead, 144 (928 B) with both traces through a seven-argument inline (W).
// Diagnostic, unused longs ahead of the best index on the lead: 2 to 26 15; 27 and 28 25; 32 to 89 15; 121 to 249 29.
// Forms with dot3f (T: the clamp and the product as two statements): the direction pointer formed at the loop's top
// and used throughout, T 144 (926 B), T W 143, W 126, T with a path-data getter inline (Q) 81, T Q W 126, Q W 125;
// formed after the copy, T 46, T W 46, T Q 135, T Q W 135, W 141, Q W 66; the path data through 0x1fa7f0 (it is
// expanded in place, 924 B), T 42, T W 45; on W, the clamp as a maximum macro around the dot in one statement or two
// 140, as an if 20; on the late pointer that macro 127 either way; on 0x1fa7f0 with W the macro 58; both traces through
// the eight-argument declaration, T 35 (first +0x13b), T with the late pointer 37, one statement 139, T with 0x1fa7f0
// 45, T with Q 136. Grouped sums: `j + (i + k)` and `j + (k + i)` 4 each (same code), T 63, W 9, T W 145, late pointer
// 146, T with it 141; through 0x1fa7f0 138, T 126, W 139, T W 127; pointer after the copy 67, T 145, W 90, T W 147.
// Through basis_dot_xzy with 0x1fa7f0 143, T 145.
// After the matched twin 0x2551f0 (it turns eight directions by the same step and scores each through an inline): the
// score as an inline taking the forward vector, the direction and the fraction, dot3f and a one-statement clamp in it,
// 127 (928 B); with the twin's two pointer locals 145 (927 B) with dot3f's arguments either way round, 146 (928 B)
// with the clamp as its own statement, 145 with W, 83 (924 B) with 0x1fa7f0, 52 (924 B) on the grouped sum. On lane 6
// r325's 16 form (basis_dot_xzy, late pointer, the angle in both trig arguments; re-measured 16): with W 20, with W
// and no pointer 20, with W and the maximum macro 20, both traces through the eight-argument declaration 31, the first
// only 31, both and no pointer 31, both and the clamp in two statements 145 (926 B), 0x1fa7f0 79. Body unchanged.
// F669: Both images keep the angle on the x87 stack, the axis in EBX after the short trace and the candidate
// at EDI-8. No intervening call. Actor lookup at each use 276, path data at each trace through 0x1fa7f0 with
// nine or eight arguments 233/233 (extra call), sine and cosine ahead of the copy 9. Horizontal copy and
// positive length test together 248, with conversion 288, normalization and conversion after the clear 258.
// Conversion and short probe together 272, long probe returning clearance or weighted score 302/316. Ending
// the short probe record at the blocked test 149 (both cross operands right, dot begins k,j). Horizontal
// normalization returning length, copy outside or inside 6/6 (cross k right, cross i reversed, score starts
// k,i). In place with dot3f and combined or split clamp 144/45, basis_dot_xzy 59 or 26 with angle at both
// uses, three-step score with angle at both uses 17. Body unchanged.
// @retail 0x297d30
PRIVATE bool function_297d30(long actor_index, s_type_952051 *specification)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_pathfinding_data *pathfinding = NULL;
	if (((s_actor_looking_structure_view *)g_4e0348)->pathfinding_count > 0)
		pathfinding = ((s_actor_looking_structure_view *)g_4e0348)->pathfinding;
	if (actor->object_index == NONE && !actor->unknown229 && !actor->direction_locked)
	{
		function_26c180(actor_index);
		if (actor->location.unknown10 != NONE)
		{
			vector3f forward = actor->forward;
			forward.k = 0.f;
			if (function_30bf0(&forward) > 0.f)
			{
				function_210770(actor->location.point.output_index, &forward, &forward);
				s_path_trace_result trace;
				function_26c590(actor->location.unknown10, NULL, &trace, pathfinding,
					&actor->location.point.point, NONE, &forward, 1.25f, 0);
				/* Retail tests the first byte, not the helper's return value. */
				if (*(byte *)&trace.unknown00)
				{
					vector3f directions[8];
					short best_index = NONE;
					real best_score = 0.f;
					for (short i = 0; i < 8; ++i)
					{
						directions[i] = actor->forward;
						real fraction = 1.f;
						real angle = (real)i * 0.785398185f;
						rotate_vector_146320(&directions[i], g_4687b0, (real)sin(angle), (real)cos(angle));
						function_26c590(actor->location.unknown10, NULL, &trace, pathfinding,
							&actor->location.point.point, NONE, &directions[i], 5.f, 0);
						if (*(byte *)&trace.unknown00)
							fraction = trace.distance * 0.2f;
						real score = (directions[i].i * forward.i + directions[i].k * forward.k) + directions[i].j * forward.j;
						score = (0.6f > score ? 0.6f : score) * fraction;
						if (score > best_score)
						{
							best_score = score;
							best_index = i;
						}
					}
					if (best_index != NONE)
					{
						vector3f *best = &directions[best_index];
						if (0.7f > dot3f(best, &forward))
						{
							function_2105b0(actor->location.point.output_index, best, best);
							specification->type = 4;
							specification->vector = *best;
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x2980d0
PRIVATE bool function_2980d0(long actor_index, bool looking, bool use_character_bounds, vector3f *direction)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	if (use_character_bounds && actor->unrestricted_looking && actor->attention_enabled &&
		function_297d30(actor_index, ((s_type_952051 *)&actor->idle_aiming_direction_type)))
	{
		actor->idle_aiming_timer = function_297c10(actor_index, use_character_bounds, true);
		actor->idle_looking_timer = function_297c10(actor_index, use_character_bounds, false);
		*((s_type_952051 *)&actor->idle_looking_direction_type) = *((s_type_952051 *)&actor->idle_aiming_direction_type);
		actor->attention_selected = true;
	}
	else
	{
		if (actor->idle_aiming_timer == 0 || !function_297a50(actor_index, use_character_bounds, ((s_type_952051 *)&actor->idle_aiming_direction_type)))
		{
			if (use_character_bounds && (random_next(&g_4e7408->unknown0) & 0x8000) > 0 &&
				actor->idle_looking_timer > g_510c54->field_2_3 &&
				function_297a50(actor_index, use_character_bounds, ((s_type_952051 *)&actor->idle_looking_direction_type)))
				*((s_type_952051 *)&actor->idle_aiming_direction_type) = *((s_type_952051 *)&actor->idle_looking_direction_type);
			else
				function_297660(actor_index, true, use_character_bounds, ((s_type_952051 *)&actor->idle_aiming_direction_type));
			actor->idle_aiming_timer = function_297c10(actor_index, use_character_bounds, true);
			actor->idle_looking_timer = function_297c10(actor_index, use_character_bounds, false);
			*((s_type_952051 *)&actor->idle_looking_direction_type) = *((s_type_952051 *)&actor->idle_aiming_direction_type);
		}
		if (looking && (actor->idle_looking_timer == 0 ||
			!function_297a50(actor_index, use_character_bounds, ((s_type_952051 *)&actor->idle_looking_direction_type))))
		{
			function_297660(actor_index, false, use_character_bounds, ((s_type_952051 *)&actor->idle_looking_direction_type));
			actor->idle_looking_timer = function_297c10(actor_index, use_character_bounds, false);
		}
	}
	bool decoded;
	if (looking)
		decoded = function_2967b0(actor_index, ((s_type_952051 *)&actor->idle_looking_direction_type), use_character_bounds, direction, NULL, NULL);
	else
		decoded = function_2967b0(actor_index, ((s_type_952051 *)&actor->idle_aiming_direction_type), use_character_bounds, direction, NULL, NULL);
	if (!decoded)
		*direction = actor->forward;
	return true;
}

bool function_1fdd90(long actor_index);
bool function_10f630(long object_index, long *first, long *second);
void function_10e9f0(long object_index, short channel, real value, real time);
point3f *function_b9dd0(long object_index, point3f *result);

struct s_actor_looking_animation
{
	byte unknown00[0x36];
	short state;
};

/* A local view of unit request 0x2d; keep the shared request declaration. */
struct s_actor_looking_turn_request
{
	long type;
	short side;
	byte unknown06[2];
	point3f position;
	vector3f forward;
};

// score 442 (was 442): Frame 0xcc versus retail 0xc8. The inlined combat test and actor-slot and animation-state homes differ.
// MiniMax A (11-20): no new form, no lower score (442): the frame is still 0xcc against retail's 0xc8 and the first difference is at the entry, where retail loads the actor table into ECX, keeps the actor index in ESI and the scaled index in EAX (stored to a home at +0x30) and holds the animation state in DI, while this build loads the table into EDX, reloads it into EAX, keeps the actor index in EDI and the animation state in DX; that is the allocator's choice for the values live across the 0x297600 and 0x2973f0 calls, and 0x1fdd90 is still expanded here where retail calls it out of line.
// An earlier build reserved 0xd0. A test ahead of the combat call keeps it out of line
// (r131, below), leaving the validity flag's type and the per-path output stores.
// MiniMax B (11-19): no new form tried this round, no lower score (442): the frame is still 0xcc against retail's
// 0xc8 and the local layout differs with it - this build keeps the animation state at [esp+0x28] and the four cosines
// below it, where retail keeps the state at [esp+0x20] and the cosines above it, and the turn request's fields four
// bytes higher - so every stack home differs; 0x1fdd90 is still expanded here where retail calls it out of line:
// BLOCKED-BY 0x1fdd90.
// MiniMax B (11-18, round 2): no new form, no lower score (442): the frame is still 0xcc against retail's 0xc8 and the
// local layout differs with it - this build keeps the animation state at [esp+0x28] and the four cosines below it,
// where retail keeps the state at [esp+0x20] and the cosines above it, and the turn request's fields four bytes
// higher - so every stack home differs; the declaration order that would put the locals where retail has them is not
// kept, and 0x1fdd90 is still expanded here where retail calls it out of line: BLOCKED-BY 0x1fdd90.
// MiniMax B (11-18): no new form, no lower score (442): the entry block's register roles still differ - retail keeps
// the actor index in ESI, the slot offset in EAX, adds it to the base and spills it at esp+0x30, where this build
// colours the registers differently - and 0x1fdd90 is still expanded here where retail calls it out of line (its
// definition is in another file): BLOCKED-BY 0x1fdd90.
// MiniMax E (11-15): no new form, no lower score (442): the call boundaries agree with retail's except that 0x1fdd90 is expanded here where retail calls it out of line, and its definition is in another file. BLOCKED-BY 0x1fdd90.
// MiniMax C (11-15): no new form, no lower score (442 plain): the frame is still 0xd0 against retail's 0xc8 and the
// cached animation words still have other homes, and this link still inlines 0x1fdd90 where retail calls it, which
// keeps the actor table in a register; the forms for the frame and the carriers are in the notes below and none of them
// lowers the score, and 0x1fdd90's own file is not this lane's: BLOCKED-BY 0x1fdd90.
// MiniMax B (11-14): no new form, no lower score (442 plain, 548 on the reduced image): the entry block still differs
// in its registers - retail loads the actor table into ECX, takes the row with `mov ebp, [ecx + A]`, keeps the actor
// index in ESI and spills the scaled offset to the stack, and reads the member word with `movsx edx` and `mov di`,
// where this build loads the table into EDX, keeps the index in EDI, scales it in ESI without a spill and reads the
// word with `movsx ecx` and `mov dx`; the frame stays 0xd0 against retail's 0xc8 and 0x1fdd90 is still inlined here
// where retail calls it, and that helper is defined in another file. The body stands.
// MiniMax G (11-13): no new form, no lower score (442 plain, 548 on the reduced image): the diff re-read this round keeps the frame 0xd0 against retail's 0xc8 and the cached animation words without retail's homes, and 0x1fdd90 is still inlined here where retail keeps it out of line, so the body stands.
// MiniMax H (11-13): no new form, no lower score (442 plain, 548 on the reduced image).
// MiniMax S (11-14): no new form, no lower score (442): the two getters that hand back the view and the object
// are shared with many other functions of this file, so their spelling - which decides whether the base and the
// scaled index stay apart - was left alone and the body was re-measured unchanged.
// MiniMax C (11-16): no new form, no lower score (442 plain, 548 on the reduced image): the frame is 0xcc against
// retail's 0xc8 and the blocker is unchanged - retail calls 0x1fdd90 from its only call site while this build inlines
// it, and only /Ob1 on that helper's own file keeps it out of line, which is a build-flag change this lane may not
// make.
// MiniMax E (11-16): no new form, no lower score (442): the frame is still 0xcc against retail's 0xc8 and the
// blocker is unchanged - retail calls 0x1fdd90 from its only call site while this build inlines it, and only
// /Ob1 on that helper's own file keeps it out of line, which is a build-flag change this lane may not make.
// MiniMax C (11-17): no new form, no lower score (442, was 442): the frame is still 0xcc against retail's 0xc8, and 0x1fdd90 is still inlined here where retail calls it from its only call site (only /Ob1 on its own file keeps it out of line, a build-flag lead): BLOCKED-BY 0x1fdd90.
// Earlier 442: frame 0xcc versus retail's 0xc8. BLOCKED-BY 0x1fdd90: retail calls it from its only
// MiniMax E (11-20): no new form, no lower score (442): the frame is still 0xcc against retail's 0xc8 and the body keeps its own length; the entry's argument order follows 0x1fdd90's convention, which does not match yet, so the call setup cannot be had from this file: BLOCKED-BY 0x1fdd90.
// Earlier score 442 (was 442): frame 0xcc versus retail's 0xc8. BLOCKED-BY 0x1fdd90: retail calls it from its only
// call site and ours inlines it (only /Ob1 on its file keeps it out of line: a build-flag lead).
// Round 176 (m3 lane 5, plain): the action state through 0xe70b0 held in a named by-value local 544; the turn
// block's planar vectors built from members (no `&actor->forward` cast) 450 (2032 B), that with the 0xe70b0
// call 528; the state-7 test nested under `if (valid)` 442; direction declared at function scope 442 (both same
// code). Re-measured: `function_e70b0(actor->unit_index).value` (the lookup's own body) 544 at 2000 B (retail's
// 0xc8 frame and offset spill, the state on a stack word without DI), with bool valid/looking_valid 561.
// MiniMax G (11-11): no new form, no lower score (442 plain, 548 on the reduced image); retail still calls 0x1fdd90
// out of line with the slot offset spilled to [esp+0x30] and the actor index in ESI where ours expands the call
// inline and keeps the index in EDI, and that helper is defined in another file, so its inline decision cannot be
// moved from here; this round re-read the diff and the entry block and the frame (0xcc against retail's 0xc8) are
// what that call leaves, so the body stands. BLOCKED-BY 0x1fdd90.
// MiniMax H (11-11): no new form, no lower score (442 plain, 548 on the reduced image); retail still calls 0x1fdd90 out of line with the slot offset spilled to [esp+0x30] and the actor index in ESI where ours expands the call inline and keeps the index in EDI, and that helper is defined in another file, so its inline decision cannot be moved from here. BLOCKED-BY 0x1fdd90.
// MiniMax C (11-11): no new form, no lower score (442); retail never inlines 0x1fdd90, so the block's difference is that helper's, and it lives in another file.
// MiniMax A (11-11): no new form, no lower score (442 plain, 548 on the reduced image); retail calls 0x1fdd90
// out of line with the slot offset spilled to [esp+0x30] and the actor index in ESI, ours expands the call inline
// and keeps the index in EDI, so the entry block and the frame (0xcc against retail's 0xc8) differ; the helper is
// defined in another file, so its inline decision cannot be moved from here. The statement walk the earlier rounds
// recorded agrees with the source on every block, condition, callee and constant, so what is left is that call and
// the register and frame layout. BLOCKED-BY 0x1fdd90.
// MiniMax D (11-10): no new form, no lower score (442): retail calls 0x1fdd90 out of line with the slot offset spilled to [esp+0x30] and the actor index in ESI where ours expands the call inline and keeps the index in EDI; 0x1fdd90 is defined in another file.
// b2J (11-06) statement walk against retail 0x298370..0x298b3e (align.py 548 fast, 442 full): every block, offset,
// condition direction, callee, argument order (0x2980d0 looking/bounds flags, 0x2967b0 type pointers +0x420/+0x434/+0x688 and the movement temp, 0x10f630 first=ESI,
// 0x11cc90 aiming/forward), constant (-1, 0.70710677, 0.34906584, 1.0, 2.5) and flag home agrees with the source; no behaviour difference
// found. Remaining differences are the inlined 0x1fdd90 and register/frame layout only.
// MiniMax E (11-06): 442 (was 442): no new form lowered it. The frame is 0xcc against retail's
// 0xc8 and ours is four bytes shorter (2016 against 2020); retail keeps the actor index in ESI and
// spills the slot offset to [esp+0x30] where ours keeps the index in EDI and the offset in ESI.
// MiniMax H (11-04): no new form, no lower score; retail calls 0x1fdd90 at +0x198 where our build expands it inline, and marking it noinline gives 590 and is not a permitted form; the frame stays 0xcc against retail's 0xc8 and the actor table is held in a register.
// MiniMax B (11-12): no new form, no lower score (442): the frame is 0xcc against retail's 0xc8 and ours is four
// bytes shorter (2016 against 2020); retail keeps the actor index in ESI and spills the slot offset to
// [esp+0x30] where ours keeps the index in EDI and the offset in ESI, and retail calls 0x1fdd90 at +0x198 where
// our build expands it inline.
// Earlier 442 (was 442): frame 0xcc versus retail 0xc8, early getter scheduling, vector homes and branch layout differ.
// Earlier 442 (was 442): frame 0xcc versus retail 0xc8, early getter scheduling, vector homes and branch layout differ.
// Tried the out-of-line predicate declaration 546 fast; horizontal aggregate copies 562 fast; initial native setters 546 fast;
// explicit looking success/fallback stores 532 fast, 527 plain (three-point gain, restored); target point or selected vector
// renamed 546 fast each; validity at function scope 546 fast; aggregate inputs plus explicit stores 549 fast;
// out-of-line predicate plus explicit stores 532 fast, 527 plain (restored). Unchanged preview 546 fast.
// Separate noinline declarations in caller and callee units 570 fast, 590 plain at 1952/2020 (restored);
// this removes the expansion and recovers the 0xc8 frame, but later scheduling/layout regress.
// Distinct aiming/looking vector lifetimes, with explicit looking stores,
// nested aiming validation and case-set looking result 546, 534, 546, 534, 546, 534, 546, 534 fast.
// Disjoint outputs with explicit looking publication 525 plain at 2020/2020; restored.
// Uniform 17 aggregate memcpy producers on disjoint outputs, varied by actual
// predicate boundary and long animation carrier 534/540/562/563 fast; native
// memmove variants 624/630/670/671. Best memcpy form 525 plain at 2020/2020; restored.
// Round 224 continuation: Native long parallel validity/idle/both/turn-override/validity-turn/idle-turn/all, then all-word
// 528/539/525/535/529/532/540/553 fast (control 546). Parallel validity plus idle 506 plain,
// 2040/2020 bytes, kept; original producers, tests and call tuples retained. Full frame remains 0xd0.
// Lane T round 28 (older base): Inline predicate with long/unsigned-short/unsigned-long animation storage
// 534/530/534; noinline predicate with those carriers 590 each; ordinary predicate
// with long/unsigned-short 534/530. Original carrier and declarations restored; frame/validity homes remain.
// Round 171: Actual predicate call on retained long validity/idle graph, with independent
// forced/turn/animation carriers, scores 548/538/539/549/544/534/527/541 fast against unchanged 525. All
// regress. Original body, carriers and both predicate declarations restored; frame, early getter scheduling
// and result homes remain.
// Round 173: Cosine-home names, completed unit-query scope, and both 506 each. Entry validity defaults
// alone/with names/with unit scope/with both 528 each at 2020 bytes. All those forms plus entry flag
// defaults 528. Original full body restored; frame 0xd0 versus 0xc8 and early object/result ownership
// remain.
// DH round 239: Native marker/movement/turn-request record-name subsets 506 each;
// all three with the uninitialized marker workspace at entry also 506. Original
// names, workspace scope and whole body restored; frame 0xd0/0xc8 remains.
// DH round 252: One sequential aiming/looking validity result, native long/short/byte/bool
// with long idle, then each with short idle
// 506/549/522/522/540/547/524/524. Original complete executable body restored.
// Y423: High aiming case block first 536; looking case 2 first 525; both 536;
// those orders with sequential validity 536/525/536; high aiming with outer
// validity scope, alone/with looking order 536/536 fast (control 525). Restored.
// Existing validity defaults produced by marker/combat/aiming decoder success tests,
// subsets 1-7, 530/528/530/535/551/535/551; all plus looking decoder tests 526
// (fast control 525, full 506). All reserve 0xcc versus retail 0xc8; exact-match-only
// forms restored, preserving original result storage, scopes, queries and complete body.
// Round 45: late-query/horizontal/turn scalar home names, seven subsets,
// and all with uninitialized query outputs at entry, 525 each (fast control 525,
// full 506). Original names, scopes and complete body restored; frame remains 0xd0.
// Lane 7 r99 (plain): our build inlines 0x1fdd90 (its file has no /Ob1; retail calls it), which keeps the actor
// table in EBX so valid cannot use BL; a one-off /Ob1 on that file gave 569 at 1976 B and, with bool valid and
// idle, retail's 0xc8 frame at 583 (flags restored). Kept: horizontal vectors as aggregate copies 490 (from 506;
// retail copies dwords); the current side named before the test that uses it 446; bool idle 442 (frame 0xcc).
// Then: the two copies swapped 446; bool looking result 523 (on 446), 527 (on 442); bool valid 535 (on 446),
// 543 (on 442); first/second before the unit index 442; turn request declared with them 442; override
// result as `if (0x2967b0(...)) { valid = true; forced = true; }` 535. Retail also packs first/second into the
// two vectors' slots (as if they lived in an inlined helper's scope).
// Lane 18 r14 (one-link LTCG env with 351 objects, exact for this function: env count 411 = check 442; a plain
// noinline declaration of 0x1fdd90 here changes nothing): the side test as `if (first == A || first == B)
// { bool current_side = first == A; ...` 464 (retail's threaded side stores); bool valid 519; that with the side
// test 517; bool looking_valid 513; both bool 516; both with the side test 515.
// Lane 13 r44 (plain): the animation state through the existing 0xe70b0, which retail inlines here
// (`short animation_state; function_e70b0(actor->unit_index, &animation_state);`) 544 at 2000 B: retail's 0xc8
// frame, the actor offset at [esp+0x30] and retail's forward copies, but the state stays in memory (retail
// forwards it into DI) and 0x1fdd90 is still inlined, which keeps the offset in EDI; as
// `*function_e70b0(actor->unit_index, &state)` 544 (same code); with bool valid 552; the idle cosines in a
// block of their own around the query (retail packs them into direction's slots) 544 (same code); direction
// declared at function scope 544 (same code).
// Lane 13 r46 (plain): BLOCKED-BY 0x1fdd90: retail calls it from here only (one E8 call, no address taken in the image)
// and keeps it out of line; ours inlines it, keeping its pool in EBX, and the extra frame dword is `&actor->forward`
// held in a stack slot across the body where retail rematerialises `lea [ebp + 0x290]` at each use. Tried: the
// looking output as an if/else 579 (2080 B); the output flags through actor_looking_get at each use 441 (2020 B);
// a scoped pointer for the two entry forward copies 442; the turn block's forward point declared first 442; the
// request's forward copied before 0xb9dd0 445.
// Round 189 (m3 lane 3): BLOCKED-BY 0x1fdd90: retail calls it (its only retail caller is this function) and
// our build inlines it (27 calls against retail's 28). Fast (control 548): forced defined inside the 0x2973f0
// block 544; animation state long 550; forced with the top bools 548; the target-point pair declared after
// 0x297600 543; forced inside with valid before the direction 544.
// Lane 13 r48 (plain; --fast reads 548 for the unchanged body, with a CAVEAT): the entry copies chained
// (`field_x6f2625 = field_xe66477 = forward`) 548 fast (same as the fast control); the looking output published on
// each path (direction on success, forward on failure, field_xe66477 for case 6, retail's per-path copies) 637
// (2132 B); the output flags through `actor` with no re-get 590 (1956 B: the actor table is then no longer held in
// EBX); that with bool valid 585 (1960 B, frame 0xc4, valid in BL as retail); the re-get before the three output
// copies 461. The EBX hold comes from three users of the table (entry, the inlined 0x1fdd90, the re-get); retail
// has only the two, so BLOCKED-BY 0x1fdd90 stands.
// m3 lane 9 r76 (plain): the turn block reading actor->unit_index at each use 442; forced declared with the top
// flags 445; the aiming output as `valid ? direction : reference_vector` plus `aiming = valid != 0` 548 (2040 B);
// the target-point output stores swapped 457 (2008 B); the override decrement as nested ifs 442 (same code).
// Round 145 (m3 lane 5, plain): the override arm's `if (valid) forced = true;` as `forced = valid != 0;` 551 (1992 B);
// looking_valid declared with valid at the block top 442; the marker workspace at the block top 442; case 0's
// movement request at the block top 442; the turn request at the turn block's top 442 (all same code). Retail
// never inlines 0x1fdd90 anywhere (its byte pattern occurs only at 0x1fdd90), so BLOCKED-BY 0x1fdd90 stands.
// Y606: Real vector arrays, initial plain long/int/short/dword loops 564/564/568/564;
// CRT copy/move 564/527, components 541, both initial/final 564, final alone 548
// (fast control 548; full 442). NOT kept: CRT move rolls calls absent from retail
// and loses the input register; other forms regress or tie. Original type/body restored.
// Y608: Whole-lifecycle forward/aiming/looking member references, seven subsets,
// 548/548/540/548/540/540/540 fast; complete set with reference-vector member 526
// (control 548, full 442). NOT kept: no exact out-of-line predicate/forward-address
// residence; member-address lifetimes are unproven. Original complete body restored.
// DH379: Terminal attention presence/absence bool/byte/short/long, after the output getter:
// 548/548/548/548/548/548/548/548 fast, against its unchanged reduced control. NOT kept: no exact
// attention result or frame/pool recovery; original field test and complete body restored.
// m3 lane 1 r85 (plain; 0x1fdd90 tracked): the twice-written movement-aiming and override tests as shared inline helpers
// (also in 0x2982f0) 592 (1932 B: both helpers stay out of line here, inlined in 0x2982f0, and 0x1fdd90 stays inlined);
// with a temporary noinline on 0x1fdd90 (diagnostic) 616, the helpers still out of line: their sites are refused by
// call-site frequency, not by a budget; forceinline helpers 442 (same code); the state through the existing 0xe70b0
// (by-value return) 544 at 2000 B (re-measured; aligned 260 -> 229, retail's 0xc8 frame and copies), with 0x1fdd90 noinline
// (diagnostic) 591 at 1952 B (entry agrees through `push esi`; the index then takes EDI for ESI, the state stays in memory
// for DI); that with the aiming chain under `switch (animation_state)`'s default 542 (0x1fdd90 still inlined, so a colder
// site does not keep it out); the looking output per path 637 at 2132 B (re-measured); the side lookup (0x10f630 and the
// two side tests) in its own inline helper scope, as retail's shared slots suggest, 527 at 1980 B (the helper stays out of
// line); the two unused idle cosines in a block of their own around the 0x2973f0 query 442 (same code). Keeping 0x1fdd90
// out of line is at most necessary, not enough: /Ob1 on its file (lane 7 r99) 569 and the noinline diagnostics 591/616.
// MiniMax A (11-12): no new form, no lower score: our frame is 0xd0 against retail's 0xc8 and the cached animation words do
// not have retail's homes; the fast image shows 548 because the callees outside the reduced image build differently there.
// m3 lane 15 r79 (fast with all nineteen callees, which reads 442 = the full check; the 0x110ab0 calls push their
// argument as in retail, so that unmatched callee is not the blocker): 0x1fdd90's own body as one `&&` return 548
// (0x1fdd90 then 8 at 51 B, still inlined here); the animation-timer decrement as nested ifs 442; the three entry
// flags in one initialised declaration 442; the entry copies chained, re-measured on this image, 442; the target-point
// local renamed 442 (all same code). BLOCKED-BY 0x1fdd90 stands: retail keeps it out of line (its only caller) and
// our build inlines it; what keeps it out of line so far is only a build flag on its file (lane 7 r99's /Ob1, 569).
// MiniMax D (11-16): no new form, no lower score (442).
// MiniMax S (11-16): no new form, no lower score (442): the same cold block placement as in 0x2967b0, this
// build puts the default and the case blocks in a far section where retail keeps them in the function.
// MiniMax A (11-18): no new form, no lower score (442): the entry block still differs in register roles and in when the
// record address is formed - retail keeps the actor index in esi, builds the slot offset in eax and adds it to the base,
// where this build keeps the actor index in edi and the offset in esi - and the shared getter cannot change because
// sixteen matched functions in this file use it; retail also calls 0x1fdd90 out of line where this build expands it
// inline, and that callee's file is not this lane's: BLOCKED-BY 0x1fdd90.
// Earlier 442: MiniMax D (11-17): no new form, no lower score (442 plain, 548 on the reduced image): the entry
// block still differs in register roles and in when the record address is formed - retail keeps the actor index in esi,
// builds the slot offset in eax and adds it to the base (`and eax, 0xffff`, `imul eax, eax, 0x888`, `add ebp, eax`) and
// spills the offset to [esp+0x30], and then reads the record through ebp, where this build keeps the actor index in edi,
// the offset in esi, reads the record through `mov eax, [ebp + esi + 0x18]` and only then adds the offset to the base;
// the shared getter cannot change (sixteen matched functions in this file use it), so the spelling has to be this
// function's own. BLOCKED-BY 0x1fdd90: retail calls it out of line and this build expands it inline.
// M3 lane 10 r131 (fast with 0x2967b0, 0x296e60, 0x297660, 0x297d30, 0x297a50, 0x2980d0, 0x1fdd90, 0x2982f0, 0x297600,
// 0x2973f0, 0x296d60, 0x297560, 0xe70b0 and the callees 0x1ffe00/0x1e1f20; control 442, aligned 356). New reading: a
// test ahead of the 0x1fdd90 call keeps it out of line with no build flag: the combat test as `!actor->unknown48a &&
// function_1fdd90(actor_index)` 590 at 1952 B (aligned 325), and an implied `animation_state != 6 &&` ahead of the call
// (diagnostic, folds) 591 at 1952 B, the same code as a noinline pin (diagnostic, reverted) 591. So the blocker is a
// form question, but out of line the body is still 68 bytes short of retail's 2020: retail's valid flag is a bool (BL
// only in the marker arm, threaded elsewhere), retail publishes the aiming direction a second time after the turn
// request (0x2986fb) and publishes the looking output per path, with the identical tails cross-jumped (one forward
// copy, one aiming-output copy shared by animation state 6 and the looking modes' else arm, two direction copies).
// On the out-of-line form (implied test or pin, diagnostics): bool valid 599 (aligned 314), with bool looking_valid
// 606 (310), the looking output as an if/else 589/601/632 (aligned 305/296/298 with the bools and the existing 0xe70b0),
// the state through the existing 0xe70b0 620/628/635 (aligned 334/326). Forms on the body: the 0x1fdd90 declaration
// at block scope in the caller 442 (same code); the combat test as `function_1fdd90(...) ? !unknown48a : false` 531
// (2024 B); the turn arm publishing the direction itself, with the not-turn arm and the plain arms publishing their own
// (three publication arms) 537 (2008 B); the looking output written per path with a forward default (no looking_valid)
// 637 (2132 B: the two 0x2967b0 calls no longer share their tail); both 667 (2136 B); both with bool valid 585 (2068 B);
// the looking output as an if/else 579 (2080 B, re-measured); with bool valid and looking_valid 539 (2004 B). Diagnostic:
// a second caller of 0x1fdd90 (in its own file or in this one) leaves this site inlined (442).
// MiniMax G (11-20): no new form, no lower score (442): the frame is still 0xd0 against retail's 0xc8, because
// this build inlines the matched predicate 0x1fdd90 where retail calls it at +0x198, and the later signed-angle
// call still takes the horizontal inputs in the opposite order (our comiss xmm1,xmm0 against retail's comiss
// xmm0,xmm1, with esi and edi swapped): BLOCKED-BY 0x1fdd90's own file.
// Share the masked long actor slot through the looking, movement, or prop lookup 534/534/534.
// Word slot with those lookups 523/523/523. Shared byte displacement, direct or named bases 442/442.
// NOT kept: both slot types recover frame 0xc8 and the displacement home but shorten and raise the score.
// M3 lane 5 r238 (h2m fast with its callees and 0x1fdd90; control 442, aligned 356 exact / 179 register-masked; 27
// calls for retail's 28): 0x1fdd90's own body with its second test nested (a heavier body) is still expanded here
// (548) and no longer matches itself (7); the looking output chosen through a `vector3f const *` with one copy at
// the end 536 (2012 B; aligned 365 / 156), with `bool valid` 614 (1932 B; 341 / 165); `bool valid` and `bool
// looking_valid` re-measured 547 (1996 B; 366 / 175). Reading: the actor's pool offset retail spills at entry is read
// once, by the output getter at the end, which this body already re-reads there. BLOCKED-BY 0x1fdd90 stands.
// M3 lane 6 r241 (h2m fast with its fifteen listed callees and neighbours; control 442): the target point stored before
// the 0x8000 flag 457 (2008 B); output_mode stored before the target-point block 451; the attention flag as one ternary
// store 442 (same code); the turn test with the angle test first 449; the three flags declared ahead of the animation
// state 442 (same code). Retail calls 0x1fdd90 first and tests the +0x48a byte after it, so a test-first order is not
// retail's. Body unchanged.
// P674: Select the marker/combat vector source or defer its normalization 546/542; a shared
// admission with separate or shared normalizations 527/563. Byte validity gives 565/561/546/586.
// The shared turn-request type scores 442. Forward then aiming at the signed-angle call also
// scores 442 and places the retail vectors in EDI/ESI. Held for behavior review. The 0xcc frame,
// combat call boundary and animation-state home still differ.
// M3 lane 14 r176 (plain checks; the reduced image builds this function differently, 548 for the control; 0x1fdd90
// MATCH each run; control 442): `bool valid` alone 543 (2000 B); the forward vector through a named pointer for the two
// opening copies 442 (same code); the aiming publication as a ternary with `aiming = valid != false` 548 (2040 B);
// the four cosines declared at the top 442 and the direction declared at function scope 442 (same code each). Retail
// threads the aiming arms' validity through jumps to one shared test (the combat arm jumps back to it from its
// normalize) and keeps it in BL only in the marker arm. Body unchanged.
// M3 lane 7 r251 (h2m fast with all nineteen callees, which reads 442 like the full check; control 442, aligned 356):
// 0x1fdd90's expansion here does not follow the caller's size: two or six extra field copies at the end (diagnostic,
// 2052 / 2144 B) leave it expanded (538 / 666), so what keeps retail's call out of line is the site's shape. The combat
// test as `function_1fdd90(...) ? !actor->unknown48a : false` 531 (2024 B, still expanded); as `== true && == false`
// 442 and as `!(!function_1fdd90(...) || actor->unknown48a)` 442 (same code each); the aiming chain under
// `switch (animation_state)` with case 6 and a default 531 (2028 B, still expanded); the combat test in a file-local
// inline bool helper 607 (1936 B: the helper itself stays out of line with 0x1fdd90 expanded inside it).
// BLOCKED-BY 0x1fdd90 stands. Body unchanged.
// M3 lane 15 r171 (fast screen with all nineteen callees, which reads 442 like the full check; control 442). Reading: with
// 0x1fdd90 expanded here the actor table pointer stays in EBX and the actor offset in EDI for its body, so the
// animation state loses DI to a stack word (retail keeps it in DI and calls 0x1fdd90 with the index in EAX).
// Forms: the combat test through a file-local forceinline helper (0x1fdd90 called inside it) 442 (same code, still
// expanded); `forced` declared with the entry flags 445; `valid` declared with them 545 (2000 B); `looking_valid`
// declared with them 442 (same code); all three 545 (2000 B).
// M3 lane 5 r275 (fast screen with the nineteen callees, which reads 442 like the full check). With 0x1fdd90 kept out of
// line (a diagnostic noinline declaration, or 0x1fdd90 moved into its own /Ob1 file: the same code here) this body is
// 591 at 1952 B (aligned 321, register-masked 147). On that configuration: bool valid 599 (1944 B); plus the looking
// output stored on each path (state 6 and the mode-0/1 else arm copy the aiming output, each type call's success copies
// the direction and its failure the forward vector, the default the forward vector) 532 at 1996 B; plus the override and
// mode-2..4 aiming arms as `if (call) { valid = true; ... }` 517 at 2016 B with retail's 0xc8 frame (aligned 262, masked
// 86); plus the two unused idle cosines as one two-element array 516 (aligned 247, masked 86): the frame packing then puts
// every local where retail has it but the idle and target-point flags (a density tie). Retail keeps the idle cosines at
// direction+0 and +4, which only one 8-byte object sharing direction's slot gives. Still different there: retail's
// turn arm has its own copy of the aiming output (ours shares the plain arm's copy), the aiming output's address is held
// in EBX from the publish to the mode-0/1 copy (retail rematerialises it there and keeps it in EAX only for the state-6
// copy), and the state is zero-extended into EDI with a dword home (retail DI and a word home). Also on that
// configuration: the publish as nested if/else with the turn arm copying the direction itself 530 (2032 B, frame 0xcc,
// the two copies merge), with the side test split 529; the publish as a `valid ?` select plus `aiming = valid` 534, the
// two stores swapped 571; the state through 0xe70b0's `.value` 539, held as the returned record 539 (the state stays in
// memory); the turn arm as `valid = allow_turn; if (valid) ...` 516 and as `if (!allow_turn) valid = false; else if
// ...` 516 (same code). With 0x1fdd90 expanded (the kept configuration): that whole shape 583 at 2072 B; the query's
// result held in a named bool 442; the marker test held in a named bool 583 (0x1fdd90 still expanded). The out-of-line
// shape is held as a patch: it is a lead only until a body matches with 0x1fdd90 in an /Ob1 file of its own.
// Behaviour: retail calls 0x11cc90 with the forward copy as its first argument (EDI) and the aiming copy as its second
// (ESI); this body passes them the other way round, which flips the yaw's sign and so the turn side. Retail's order
// `function_11cc90(&forward, &aiming)` 442 (same count), with the idle pair 440; held as a patch for review.
// M3 lane 12 r219 (fast with its fifteen companions; control 442, aligned 356): the two opening forward copies as one
// chained assignment 442 (aligned 355); the animation state as a `long` 447 (2012 B); looking_valid as a `bool` 527
// (2012 B); the state declared and assigned apart 442 and the combat arm's test against `0.0f` 442 (same code each).
// BLOCKED-BY 0x1fdd90 (expanded here, called in retail; an implied test alone makes it a call, so the site is the
// inliner's calibration, not a source form). Body unchanged.
// M3 lane 5 r283 (H2M_FAST with its fifteen callees and neighbours; control 442): the aiming choice (state 6 through the
// mode switch) in a forceinline helper with the direction, the cosine and the three flags as out pointers 442 (same code,
// 0x1fdd90 still expanded); the same helper without forceinline 1067 (1479 B: the helper stays out of line); with its
// valid as a bool 543 (2000 B); plus the looking choice in a second forceinline helper 442 (same code); both helpers
// returning bool 547 (1996 B). Written-out or forceinline helpers keep the call site as it is, and plain helpers are
// refused here, so none of these forms keeps 0x1fdd90 out of line. BLOCKED-BY 0x1fdd90 stands. Body unchanged.
// M3 lane 12 r225 (fast with its fifteen companions; control 442, aligned 356): the aiming choice as `if (animation_state
// != 6) { chain } else { marker }` 531 (2028 B, 0x1fdd90 still expanded); `forced` declared in the aiming block 442 (aligned
// 358); `looking_valid` declared with `valid` 442 (same code); `idle` and `allow_turn` declared in the aiming block 560 (2056
// B); with `forced` as well 566 (2060 B). Retail calls 0x1fdd90 ahead of the +0x48a test, as this body does. Body
// unchanged; BLOCKED-BY 0x1fdd90 stands.
// The combat predicate still expands in the caller. Movement validity from the
// forced result gives 553, movement or idle at the case join 445, accumulated validity
// 536, and idle from the admitted sample 548. Direct override and movement results give
// 546. Resolving validity before a turn request gives 442, the turn permission as the
// rejection result 466, and a failed idle sample falling back on forced movement 554.
// A signed side threshold gives 545, the current side after the absolute test 499,
// all three sources joined before validation 445, and direct forced acceptance 575.
// M3 lane 5 r291 (fast screen with the nineteen callees; control 442, aligned 260/223/115 exact, stack-masked, fully
// masked). Lane 5 r275's out-of-line lead (0x1fdd90 in an /Ob1 file of its own, held as a patch) re-measured 516 at
// 2016 B (first +0x44, aligned 184/162/61): its entry is retail's through the 0x297600 call; left are the animation state
// (both builds compare it as 16 bits, but the lead zero-extends it into EDI with a dword home where retail keeps DI and a
// word home), the three flag stores' order, the turn arm's block placement and the shared constant 4 of the three word
// compares (main keeps it in a register as retail does, the lead compares with immediates). On the lead: the state as
// `long` 474 (2012 B, aligned 190/168/66: sign-extended, still a dword home), as `word` or `unsigned short` 516 (same
// code as `short`). On main: the signed-angle call with the forward copy first (retail's argument order, the held
// behaviour fix) re-measured 442 (aligned 259). The output word's bit 8 at the tail has no existing setter (the +0x810
// setters cover bits 2, 0x800 and 0x08000000), so the re-get there stays written out. BLOCKED-BY 0x1fdd90 stands.
// M3 lane GB r69 (12 fast trials with its 26 callees and neighbours, 22/22 matched peers MATCH; control 442 at
// 2016/2020 B, aligned 357 / reg-masked 226 / reg+stack-masked 183; body unchanged). Tried on main (0x1fdd90 stayed
// expanded in all 12): looking_mode switch as `if (mode == 0 || mode == 1) ... else if (mode == 2)` 440 (2016 B,
// aligned 356, under bar), as `mode >= 0 && mode <= 1` 529 (2012 B); aiming case 2-4 as `if (0x2967b0(...)) { valid
// = true; ... }` 541 (2036 B, aligned 327 / reg+stack-masked 162), plus combat `if (0x30bf0 > 0.f) valid = true` 541;
// default-forward `direction` without `looking_valid` 568 (2064 B, recovers 0xc8 frame, first +0xc, `&forward` still
// spills); `long side` ternary for `first == A/B` 501 (2032 B); nested `else { if (0x1fdd90...) }` 442; reversed
// `looking_valid = true; direction = field_xe66477;` 442; nested `if (animation_state == 5)` in turn block 442;
// inverted `if (!allow_turn) valid = false;` 442; De Morgan override/movement guards 442; ternary `request.side` and
// `output_mode` 442 (same code each). BLOCKED-BY 0x1fdd90 stands.
// M3 lane 6 r292 (fast screen with the nineteen callees; control 442, 27 calls for retail's 28). 0x298370 is 0x1fdd90's
// only caller in retail too (one call site in the whole image), so retail's call is the site's rating, not a second
// caller: two tests stand ahead of it in both builds (the 0x2973f0 result and the state's 6) and one more makes ours a
// call. Forms of 0x1fdd90's own body, to see whether a heavier callee cools the site (all still expanded here): its
// result set under the timer test with the timer test repeated in the assignment 548 (1992 B, 0x1fdd90 still MATCH);
// the timer and the state through named shorts 442 (same code, MATCH); the comparison as `? true : false` 442 (same
// code, MATCH); the result set in both arms of an if/else 442 here, 0x1fdd90 10. Re-measured: the combat test with the
// state's `!= 6` repeated (implied) 591 at 1952 B with the call made (28 calls); the byte test as the query's
// conditional arm 531 (2024 B, still expanded). BLOCKED-BY 0x1fdd90 stands. Body unchanged.
// M3 lane 5 r294 (fast screen with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560, all
// MATCH; control 442 at 2016 B, aligned 356, masked 179): the turn angle as `yaw > a || yaw < -a` in place of fabs 492
// (2012 B); the override timer's decrement as a nested if 442 (same code); the two normalize2d lengths named before the
// test 494 (2028 B); the 0x8000 target-point flag through the re-got output view 459 (2008 B); the planar aiming and
// forward pairs filled member by member 450 (2032 B). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 2 r199 (fast screen with the nineteen callees, MATCH each run; control 442): the turn block as a file-local
// `__forceinline` helper with early returns 431 (2020 B, with or without retail's 0x11cc90 argument order, which alone
// gives 442); its side as `switch (first) { case A: side = true; break; case B: side = false; break; default: return; }`
// 425 (2020 B; the side block is then retail's, the `je` to the true store placed last); the helper as a plain static
// 809 (kept out of line). On lane 5 r275's held out-of-line lead (0x1fdd90 alone in a file built /Ob1, re-measured 516,
// aligned 247), one hunk left out at a time: the idle cosines array with the bool flag 520, the override arm 541, the
// case 2-4 arm 551, the per-path looking output 595, retail's 0x11cc90 argument order 516, the flag as a `long` 519 (only
// the whole lead gives the state a register: EDI, zero-extended to a dword home where retail keeps DI in a word home).
// On that lead: the side test as `if (first == A || first == B) { bool current_side = first == A; ...` 514; `first` and
// `second` declared ahead of the unit index 514 (same code); the `__forceinline` turn helper 512, with the switch 512
// (aligned 241). The switch helper is held as a patch (a one-caller helper and a layout switch are match-only). Still
// BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 16 r239 (fast screen with the nineteen callees; control 442, aligned 356, register-masked 179). The out-of-line
// lead (0x1fdd90 alone in an /Ob1 file, lane 5 r275's forms) re-measured 516, with lane 2 r199's switch turn helper 512
// (masked 84). On that: the aiming publish written so the 0x296d60 test falls through to it (`if (valid && (unrestricted
// || forced || 0x296d60(...))) publish; else if (valid && allow_turn) { turn call; publish } else reference`) 559 (2060 B,
// masked 87: the turn arm then sits after the aiming switch with its own copy, as in retail, but the looking override arm
// no longer follows the state-6 test); the turn arm nested in the failed arm with three publish arms 536 (2036 B); the
// state as `long` 473 (masked 84); that with the falling-through publish 504; the flags declared has_target_point, idle,
// allow_turn 511 (same masked count), with the state long 472. On main: the falling-through publish 520 (2020 B). The
// allocator's colouring order for the lead gives the state's candidate EDI at a negative priority (4 references over
// the aiming part), so its dword home and zero-extension (retail: DI with a word home) are not a colouring choice.
// BLOCKED-BY 0x1fdd90 stands. Body unchanged.
// w2e r1318 (fast; control 442 before and after): retail's 0x11cc90 argument order is now in the body (behaviour fix: the
// forward copy is the first argument, the aiming copy the second; retail loads esi = the aiming copy at 0x2989ad and
// edi = the forward copy at 0x2989b1, and 0x11cc90 reads edi as its first vector, so the signed yaw and the turn side had
// the wrong sign). Same score and size. Retail keeps the valid flag in BL and shares one test after the aiming arms
// (0x29849c-0x2984b2); still BLOCKED-BY 0x1fdd90 (expanded here, called at retail 0x29850a).
// M3 lane 6 r301 (fast screen with the nineteen callees plus all of 0x1fdd90's file and its callers; control 442 at
// 2016 B, aligned 355, register-and-stack-masked 179). The blocker seen from 0x1fdd90's file: each of that file's
// eleven functions (0x1fdbf0, 0x1fdd90, 0x1fe0e0, 0x1fee20, 0x1fed70, 0x1fe120, 0x1fe1e0, 0x1fdce0, 0x1fef40,
// 0x1fddd0, 0x1fe410) is called in retail wherever the source calls it (thirteen retail call sites: seven in
// 0x1fc7e0, two in 0x1fe620, one each in 0x1ff360, 0x104150, 0x1fddd0 and here; 0x104150's two source calls of
// 0x1fddd0 share one site), so retail expands none of them anywhere, one-caller two-test bodies included. Diagnostics, both restored: that whole file built /Ob1 keeps all eleven MATCH,
// makes this site a call (591 at 1952 B, aligned 321, masked 147: the same code as the earlier one-function
// diagnostics) and gives 0x1fc7e0 retail's 44 distinct call targets where it has 43 now (its aligned count 566 ->
// 512, masked 224 -> 209, 5052 B for 5128); 0x1fe620, 0x1ff360 and 0x104150 are unchanged. `#pragma
// auto_inline(off)` on that file makes the same call here but breaks five of the file's own functions (0x1fdbf0,
// 0x1fed70, 0x1fdce0, 0x1fddd0, 0x1fe410 stop expanding their own inline helpers), so the retail behaviour is the
// /Ob1 one: inline-marked helpers still expand, plain functions never do. That is a build-flag ruling for the whole
// file, not a form of this body. On this body (0x1fdd90 still expanded): the turn side as a switch written in the
// body with a flag (`bool sided = true; switch (first) { case A: current_side = true; break; case B: current_side =
// false; break; default: sided = false; }` then `if (sided)`) 425 at retail's 2020 B (aligned 344, masked 165: the
// side block is retail's, as with lane 2 r199's held switch helper, with no helper); the same as an if/else-if chain
// with the flag 431 (2020 B); `first == A ? true : false` with both values tested in the if 488. The flag forms are
// match-only (a flag set in a default arm, a switch chosen for its layout) and are not kept. Still BLOCKED-BY
// 0x1fdd90. Body unchanged.
// M3 lane GA r99 (22 fast trials across 2 batches with all 19-20 matched callees including 0x1fdd90 and 0xe70b0, all
// MATCH each run; control 442 at 2016/2020 B, +0x2, fr=0xcc, al=317, mk=177; body unchanged): on main's 442 base (11
// trials, 0x1fdd90 still expanded), renaming the `has_target_point` flag, dropping the `unit` local, and
// `if/else` for `output_mode` all tie 442 (same code); `output` getter ahead of the three output copies 461; turn side
// `if (first == A || first == B)` then `current_side` 487; zero-goto 3-way aiming publish 536 (2008 B); `goto
// aiming_failed` 3-way aiming publish 559 (2052 B), + direct per-path looking stores (with or without `idle_cosines[2]`
// and the renamed flag) 710 (2172 B, fr=0xc8); `if/else-if` direct looking stores without `looking_valid` 603
// (2096 B, fr=0xc8, mk=150); real `s_unit_action_state` `function_e70b0(actor->unit_index)` 544 (2000 B, fr=0xc8,
// inlines 0xe70b0 cleanly). Diagnostic with `/Ob1` on `src/unknown_1fdbf0.cpp` (11 trials, all restored): r275 +
// `switch(first)` control 512 (2020 B, +0x44, fr=0xc8, al=201, mk=80, `xor edi, edi`); adding `goto aiming_failed` 3-way
// publish 563/567 (2064/2068 B, +0x44, fr=0xc8, mk=112/106; `direction` at top same 567; `if (0x30bf0 > 0)` 585);
// zero-goto 3-way aiming publish (two nestings) 536 (2036 B, fr=0xcc, mk=96); calling real `function_e70b0` (as
// `s_unit_action_state` or `.value`) removes `xor edi, edi` but keeps `animation_state` on the stack instead of `DI`
// (536 at 2004 B, mk=108; + zero-goto 3-way publish 496 at 2036 B, fr=0xcc, mk=95). Still BLOCKED-BY 0x1fdd90.
// M3 lane 13 r213 (fast screen with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0 and 0x2982f0, MATCH each run; control 442):
// the turn request's side as `current_side` 499 (2008 B); the animation timer's expiry as `--timer == 0` 443; the
// reference-vector reset through a pointer to the field 448 (2012 B); the override timer's expiry as `--timer == 0`
// 446; the marker direction copied member by member 530 (2012 B). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane GA r109 (12 untried clean single-file fast trials + 11 restored `/Ob1` diagnostics on 0x1fdd90's file across
// 2 batches with all 18 matched peers MATCH throughout; control 442 at 2016/2020 B, +0x2, fr=0xcc, al=355, st=321,
// mk=179; body unchanged): on clean HEAD (0x1fdd90 expanded), `idle_cosines[2]` 440 (-2 under keep bar, `al=354`),
// combat `if (0x30bf0 > 0) valid = true` 442 (same code), `if (first == A || first == B)` with `if/else` `current_side`
// 445 (`2024 B, al=353, mk=177`), `bit_vector_set` on `output_flags` 450 (`2012 B`), `if/else-if` aiming modes 533
// (`2028 B`), nested aiming publish (negated or positive) 536 (`2008 B`), `function_e70b0().value` + `idle_cosines[2]`
// 545 (`2000 B, fr=0xc8, al=313, mk=162`), `if/else` `looking_valid` store 579 (`2080 B, fr=0xc8`), per-path direct
// looking stores 637 (`2132 B, fr=0xc8`), + nested publish 667 (`2136 B`), `if (animation_state != 6)` direct looking
// 683 (`2160 B, fr=0xc8`). On restored `/Ob1` diagnostics (both files restored): r275 base re-measured 516 (`2016/2020 B,
// +0x44, fr=0xc8, al=247, mk=90`, `xor edi, edi`); adding nested publish (negated or positive, alone or with
// `function_e70b0().value` or combat `if`) spills `valid` to `[esp+0x13]` and grows frame to `0xcc` (532 at `2032 B,
// mk=109`; + `bit_vector_set` 528; + `switch (first)` 536, `mk=102`); `if (animation_state != 6)` direct looking 541
// (`2044 B, fr=0xc8, mk=114`; + flag order 540; + positive publish 564, `2060 B, fr=0xcc`). Still BLOCKED-BY 0x1fdd90.
// M3 lane GB r112 (20 untried clean single-file fast trials across 2 batches with all 19 matched callees MATCH every
// run; control 442 at 2016/2020 B, +0x2, fr=0xcc, al=314, mk=171; body unchanged): `case 1` nested `if`, `case 2-4`
// `aiming_cosine` before `allow_turn`, nested `fabs`/`normalize2d`/`actor->aiming` in turn block, aiming check nested
// under `if (valid)`, and post-decrement timers all tie 442 (identical code); `unrestricted_looking` swap 443;
// `real_bounds` idle cosines 440 (-2 under bar), both cosine pairs 435 (`fr=0xc4`, moves frame away); `short
// looking_valid` 424 (`2020 B, al=305, mk=163`, NOT kept: non-retail `movzx ax, al; test ax, ax` width); `short valid`
// 521 (`2020 B`); `char current_side = NONE` sentinel (`if/else-if` / `switch`) 431 / 425 (`2020 B, al=304/300,
// mk=162/157`, NOT kept: match-only sentinel/switch); `first != 0x10000546` / `bool` `if (first == A)` 487 / 486;
// `case 0` `valid = 0x2967b0` 548 (`1996 B, fr=0xc8, al=284, mk=161`); marker `if (0x30bf0 > 0) valid = true` 545
// (`1996 B, fr=0xc8, al=280, mk=157`, recovers retail entry forward copies); `if (call) looking_valid = true` in case
// 0-1 / all three looking calls 560 / 569 (`2052/2064 B, fr=0xc8`). Still BLOCKED-BY 0x1fdd90.
// M3 lane GC r55 (13 compiled untried clean single-file fast trials + 8 restored `/Ob1` diagnostics on 0x1fdd90's file
// across 2 batches with all 19 matched callees MATCH and 0 caveats on 0x298370 every run; control 442 at 2016/2020 B,
// +0x2, fr=0xcc, c=27, al=317, mk=177; body unchanged): on clean HEAD (0x1fdd90 expanded), chained `forced = valid =
// true` in case 0, intermediate `s_actor_looking_animation *` local, `(real)fabs(yaw)`, `vector2f` turn-block locals,
// a file-local inline attention-flag setter helper, `bool` split of the looking case 0-1 `< 4` tests, and nested turn
// guards all tie 442 (identical code); `!valid`-first 3-way aiming publish 451 (`2012 B`), `output_flags = (flags & ~8)
// | (selected ? 8 : 0)` 451 (`2016 B`), nested looking case 0-1 `if` 446 (`2028 B`), member-by-member `combat_direction`
// copy 457 (`2036 B`), removing `desired_side` local 488 (`2024 B`), and priority-first override `||` 525 (`2024 B`). On
// restored `/Ob1` diagnostics on `src/unknown_1fdbf0.cpp` (both files restored; v5 lead rebuilt 516 at 2016/2020 B,
// +0x44, fr=0xc8, c=29, al=207, mk=86, `xor edi, edi`): POD `short` return wrapper helper, declaring `animation_state`
// after the three entry `bool`s, enum-constant state compares, and the inline attention-flag helper all tie 516 (`xor
// edi, edi` + dword `[esp+0x20]` home unchanged); `!valid`-first and nested `if (valid)` 3-way aiming publish 533 / 532
// (`2032 B, fr=0xcc`); nesting the looking case 0-1 `< 4` tests before `0x2982f0` merges the looking `0x2967b0` calls
// back to retail's `c=28` at 513 (`2004 B, +0x44, fr=0xc8, al=182, mk=89`). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 5 r310 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560,
// MATCH each run; control 442): the state-6 arm's aiming cosine set ahead of the marker query 573 (1960 B); a
// `default: break;` in the aiming_mode switch 442 (same code); the override arm's tests in timer-first order 542 (2000
// B); the looking output copied through a pointer to its source vector 442 (same code); looking_valid left unset at
// its declaration with a `default:` arm clearing it 442 (same code); the looking fallback copied into direction and
// stored once 543 (2040 B). Diagnostic (a build flag on 0x1fdd90's file, restored, not counted): inlining only marked
// functions there keeps retail's 0x1fdd90 call, 591 (1952 B, aligned 321), 631 with the cosine set early. Still
// BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 11 r226 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560,
// MATCH each run; control 442, aligned 355 / masked 180): the turn request's forward copied before the 0xb9dd0 call
// 445; the marker direction built from its i and j members with k cleared 530 (2012 B); the reference-vector tail
// through a named pointer 448 (2012 B); the allow-turn arm's unit index in a local 528 (2012 B); the combat arm as
// `if (function_30bf0(&direction) > 0.f) valid = true;` 442 (same code). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 3 r374 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560,
// MATCH each run; control 442, aligned 356 / masked 180). Forms read through a const reference: the 0x2973f0 result
// named and tested through `bool const &kept` 544 (2000 B, first +0x7: retail's 0xc8 frame and the scaled offset's
// home at +0x30, the state word at +0x24 for retail's +0x20; aligned 317 / masked 163); that with the animation state
// or the 0x10f630 result also read through a const reference 544 each (same code); on main, the 0x10f630 result, the
// current side or the animation state through a const reference 442 each (same code); the actor pointer bound through
// `s_actor_looking_view *const &` 547 (2000 B, masked 198). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 16 r260 (H2M_FAST with 0x1fdd90, MATCH each run; control 442, aligned 355 / masked 180). Diagnostic
// base (not counted): an implied `animation_state != 6 &&` ahead of the 0x1fdd90 test keeps retail's 0x1fdd90 call,
// 591 (1952 B). On that base: the three entry flags as `bool` 606 (1936 B); the looking output flag store repeated in
// each aiming arm 532 (1996 B, masked 144: retail cross-jumps the identical stores into one tail, its shared aiming
// test follows the marker arm and the state stays in DI); that store form with the aiming chain nested under `if
// (animation_state != 6) {...} else {marker arm}` 576 (2064 B). On main: the per-arm stores with `bool` flags 562
// (2056 B); the aiming chain nested under `animation_state != 6` with the marker arm as its else 531 (2028 B, aligned
// 390 / masked 219). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 13 r225 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0 and 0x2982f0, MATCH each run; control 442 at
// 2016/2020 B). 438 of 542 listing rows differ, all fallout of the expanded 0x1fdd90's register pressure from the entry
// on. Forms: the target-point local renamed (same-size slot name order) 442 (same code); the 0x297600 call ahead of the
// three flag declarations 445; `forced` declared with the three entry flags 445; the four cosine locals declared first
// 442 (same code); the turn block reading the unit index at each use 442 (same code, as m3 lane 9 r76 measured). Still
// BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane GB r123 (11 untried clean single-file fast trials + 1 restored `/Ob1` diagnostic on 0x1fdd90's file, all 19
// matched callees MATCH every run, 0 caveats on 0x298370; control 442 at 2016/2020 B, +0x2, fr=0xcc, al=417, mk=293):
// `if (function_2967b0(...)) { valid = true; ... }` in case 2-4 540 (`2036 B, mk=269`), in override arm 535 (`2008 B,
// mk=291`), in both 531 (`2028 B, mk=266`), + combat `if (0x30bf0 > 0) valid = true` with `long valid` 531 / with `bool
// valid` 524 (`2020 B, fr=0xd0, mk=278`); `looking_mode` as `if/else-if` 440 (-2 under bar, `mk=316`); aiming stores
// reversed (`aiming` before `field_xe66477`) 442 (`mk=295`); turn `request.side = desired_side ? 0 : 1` 442 (same code);
// member-wise `point2f` init for `aiming`/`forward` 450 (`2032 B`); `output` pointer reused for `has_target_point` 445,
// and for `output_mode` too 459 (`2008 B`). Restored diagnostic (`NOT kept: flag`): `/Ob1` on 0x1fdd90's file + both
// `if (0x2967b0)` arms + `bool valid` 596 (`1948 B, +0x12, fr=0xc8, mk=150`). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane GB r126 (15 compiled untried clean single-file fast trials + 1 restored `/Ob1` diagnostic, all 19 matched
// callees MATCH every clean run, 0 caveats on 0x298370; control 442 at 2016/2020 B, +0x2, fr=0xcc, al=356, mk=183):
// per-path direct `field_x6f2625` writes with a single `if (!looking_valid)` fallback 551 (`2048 B, +0xc, fr=0xc8,
// mk=156`, same code as `long` or `bool`), + file-local inline override-active helper 529 (`2028 B, +0xc, fr=0xc8,
// mk=162`), + existing `function_e70b0` 578 (`2056 B, mk=171`), + `bool valid`/`looking_valid` and `function_e70b0`
// 559 (`2044 B, fr=0xd0, mk=166`); file-local inline override-active helper alone 560 (`1980 B, +0x7, fr=0xc8, al=323,
// mk=177`); file-local 4-arg inline wrapper around `function_b8d30` 518 (`2020/2020 B, al=344, mk=177`); flipped
// `if (!valid)` aiming publish 542 (`2000 B`); right-side turn flag `is_right` with `!is_right` 481 (`2020/2020 B`);
// case 0 without fall-through 569 (`2048 B, +0x7, fr=0xc8, al=338`); nested `if (--timer <= 0)` on both timers and
// file-local 3-site inline aiming-query wrapper both tie 442 (identical code); top-level `unit_index` local 547
// (`2000 B, al=337, mk=176`), + override-active helper 561 (`1980 B`); dropping the tail `output` re-fetch and updating
// `actor->output_flags` directly 590 (`1956 B, fr=0xc4, mk=201`, confirming retail's tail lookup). Restored diagnostic
// (`NOT kept: flag`): `/Ob1` on 0x1fdd90's file + `function_e70b0` + `bool` flags + direct looking writes 563 (`1984 B,
// +0x12, fr=0xc8, al=308, mk=137`, also drops 0x1fdd90 to 40). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 1 r243 (fast screen with the eighteen listed callees, all MATCH each run; control 442 at 2016/2020 B, +0x2,
// aligned 355, masked 179; body unchanged, eight new forms, none kept): the looking guard's last term as
// `(actor->alert_state < 3 || !idle)` 441 (-1, under the bar); case 1's two flag stores swapped (`idle` before
// `valid`) 442 (same code); the looking publish as `if (looking_valid) ... = direction; else ... = actor->forward;`
// 579 (2080 B, +0xc); the marker arm's `aiming_cosine = -1.f` ahead of the direction copy 573 (1960 B, 0x1fdd90
// still expanded); the reference vector's length in a named `real` before the `== 0.f` test 442 (same code); the
// target-point block ahead of the attention flag 466 (2008 B); the override arm's flag as `forced = valid != 0` 551
// (1992 B, +0x7, aligned 315, masked 161); the target point stored before its 0x8000 flag 457 (2008 B).
// Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane 11 r240 (H2M_FAST with 0x1fdd90, 0x2973f0, 0x2967b0, 0x2982f0 and 0x2980d0, all MATCH each run; control 442).
// Retail shares the two unused idle cosines with the direction's slots and first/second with the turn vectors'; this
// build already shares by lifetime (the unused looking cosine with direction.i, the idle looking cosine with `valid`),
// so scopes do not move them: the query in a `__forceinline` helper holding the idle cosines 442; the side lookup in a
// `__forceinline` helper holding first and second 442; both 442; the query in a block of its own with its result in a
// bool 442; the idle cosines renamed to sort after the kept pair 442 (same code each). Still BLOCKED-BY 0x1fdd90.
// Body unchanged.
// M3 lane GD r73 (12 compiled untried clean single-file fast trials with all 19 matched callees 0x297600, 0x2973f0,
// 0xb8d30, 0x30bf0, 0x1fdd90, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x110ab0, 0xe68c0, 0x297560, 0x1f8660, 0x10f630,
// 0x2b400, 0x11cc90, 0xb9dd0, 0xe6900 and 0x10e9f0 MATCH every run, 0 caveats on 0x298370; control 442 at 2016/2020 B,
// +0x2, fr=0xcc; body unchanged): zeroing `marker.matrix.forward.k` ahead of the copy 436 (`2020 B`, -6 under bar and
// drops retail's dead k copy); `function_b8d30(...) >= 1` 440 (`2016 B`, -2 under bar, retail uses `test ax, ax; jle`);
// copying `field_x6f2625` from `field_xe66477`, `0.f < function_30bf0(&direction)` in both arms, nested `if (valid)` in
// cases 2-4, splitting `if (!function_296d60(...))` inside the `valid && !unrestricted_looking && !forced` block, `if/else`
// `request.side` store, and placing `case 2:` ahead of `case 0..1` in the `looking_mode` switch all tie 442 (same code);
// nesting `(!idle || actor->alert_state < 3)` in looking cases 0-1 448 (`2024 B`); `0.f == function_30bf0(...)` on the
// reference vector 507; `!(fabs(yaw) <= 0.34906584f)` 483; placing `case 2..4` ahead of `case 0..1` in the `aiming_mode`
// switch 461 (`2036 B`). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane GC r75 (16 compiled untried clean single-file fast trials with all 19 matched callees 0x297600, 0x2973f0,
// 0xb8d30, 0x30bf0, 0x1fdd90, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x110ab0, 0xe68c0, 0x297560, 0x1f8660, 0x10f630,
// 0x2b400, 0x11cc90, 0xb9dd0, 0xe6900 and 0x10e9f0 MATCH every run, 0 caveats on 0x298370; control 442 at 2016/2020 B,
// +0x2, fr=0xcc, c=27; body unchanged): four cosines as one `real[4]` array 435 (`2016 B, +0xc, fr=0xc8`, NOT kept: -7
// under keep bar, grouped array and non-retail layout); file-local inline wrapper around `function_110ab0` at both call
// sites 518 (`2020/2020 B, c=27`), negated actor-pointer wrapper 442; `switch (animation_state)` on looking block 552
// (`1992 B, c=27`), on both aiming and looking blocks 538 (`2008 B, c=27`), `if (animation_state != 6)` looking else
// 552 (`1992 B`); `<= 3` / `> 3` / `<= 2` / `<= 1` short compares 564 (`2056 B, fr=0xc8`); `current_side` declared ahead
// of raw `first == A || first == B` 488; `override_priority > 0`, nested `if (actor->aiming)` or paired turn-guard ifs,
// `bool` or `long` local for `function_1fdd90(actor_index)` inside `else`, inverted looking case 0-1 `if/else`, `short`
// marker count local, and a file-local inline `function_2973f0` wrapper holding the three unused cosines all tie 442
// (same code, `0x1fdd90` still expanded in all 16 forms). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// M3 lane GD r79 (14 untried compiled single-file fast trials with all 19 matched callees 0x297600, 0x2973f0, 0xb8d30,
// 0x30bf0, 0x1fdd90, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x110ab0, 0xe68c0, 0x297560, 0x1f8660, 0x10f630, 0x2b400,
// 0x11cc90, 0xb9dd0, 0xe6900 and 0x10e9f0 MATCH and 0 caveats on 0x298370 every run; control 442 at 2016/2020 B, +0x2,
// fr=0xcc, ins=531/529, mk=176; body unchanged): turn-side `if (first == 0xf000545) current_side = true; else if (first
// == 0x10000546) current_side = false; else goto` 431 (`2020/2020 B, ins=529/529, mk=167`, NOT kept: match-only new goto,
// held as a patch; with `bool valid` 538 at `2004 B, fr=0xd0`); shared `s_unit_request::type2d` (with or without `default:
// break;` in `looking_mode`), separate looking `direction` local, scoped aiming/looking blocks, `s_actor_looking_view &`
// reference, and a file-local inline animation-state lookup helper all tie 442 (identical code); `&actor->field_x6f2625`
// pointer local 465 (`2008 B`); `&actor->field_xe66477` pointer local 519 (`1988 B`); `bool looking_valid` alone 527
// (`2012 B, fr=0xcc`); `bool valid` alone 543 (`2000 B, fr=0xd0`); both `bool valid` and `bool looking_valid` 547
// (`1996 B, fr=0xd0`); `&actor->forward` pointer local 548 (`1992 B, +0xc`). `0x1fdd90` stayed expanded in all 14 forms.
// Still BLOCKED-BY 0x1fdd90. Body unchanged at 442.
// M3 lane GD r84 (15 untried compiled single-file fast trials with all 19 matched callees 0x297600, 0x2973f0, 0xb8d30,
// 0x30bf0, 0x1fdd90, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x110ab0, 0xe68c0, 0x297560, 0x1f8660, 0x10f630, 0x2b400,
// 0x11cc90, 0xb9dd0, 0xe6900 and 0x10e9f0 MATCH and 0 caveats on 0x298370 every run; control 442 at 2016/2020 B, +0x2,
// fr=0xcc, c=27; body unchanged): separate `other_side` turn bool, split cosine declarations with `forced` first,
// outer-scope `marker`, De Morgan override and looking case 0-1 guards, flipped nested `if (!allow_turn)`, turn-block
// `forward` declared before `aiming`, and chained entry forward copies all tie 442 (identical code); `output->
// attention_selected` 444 (`2016 B`); `output_flags` local 447 (`2016 B`); `request.side = (short)(yaw <= 0.f)` 460
// (`2016 B`); `byte looking_valid` 527 (`2012 B, fr=0xcc`); `movement = { 0 }` 535 (`2032 B`); `byte valid` 543
// (`2000 B, fr=0xd0`); and both `byte valid`/`looking_valid` 547 (`1996 B, fr=0xd0`). `0x1fdd90` stayed expanded in all
// 15 forms. Still BLOCKED-BY 0x1fdd90. Body unchanged at 442.
// M3 lane 13 r234 (fast screens with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560,
// MATCH each run; control 442 at 2016/2020 B, +0x2). Reading: retail's aiming arms all end in jumps straight into the
// valid-true path (0x2984b2) or the valid-false path (0x298555), so the shared `test bl, bl` is reached only from the
// marker arm, which falls into it; ours lets the case 2-4 state-7 arm fall into the shared test, and the join is laid
// out after the last arm. A noinline declaration of 0x1fdd90 in this file only (diagnostic, reverted) leaves it
// expanded (442, same code); in its own file (diagnostic, reverted) 591 at 1952 B, as before. Forms: case 1's two
// stores as `valid = idle = true;` 442; case 2-4's cosine stored ahead of allow_turn 442; the unrestricted block's
// flag cleared ahead of the reference copy 443; the looking case 0-1 result as `if (function_2980d0(...))
// looking_valid = idle = true;` 560 (2052 B); case 0's two stores as `valid = forced = true;` 442. Still BLOCKED-BY
// 0x1fdd90. Body unchanged.
// F620: copy_vector for both initial directions 549, marker and combat inputs 531, aiming result 529,
// looking result 527, reference updates 518, the three outputs 470, all copies 596. Marker projection
// via vector3f_assign 530. Select the looking record before a shared decode 554, by priority before
// idle 534, or with a direct state-6 copy 541. Select by override in the looking, aiming or both calls
// 552/561/536. The 0xc8 frames take the actor on the stack. Compare the requested pose by name 494,
// keep both pose tests through the yaw 499, use the request's short side 481. 0x1fdd90 still expands.
// M3 lane 5 r326 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60 and 0x297560, MATCH
// each run; control 442). The turn side as `if (first == A || first == B) { bool current_side = first != B; ...` 487
// (2016 B: the second constant is compared again inside, not threaded into retail's two side stores); the side
// assigned inside the test (`(current_side = first == A) || first == B`) 442 (same code); the looking guard's last
// term as `!(idle && alert_state >= 3)` 442 (same code); the animation record bound through a const reference before
// the state read 442 (same code); the marker arm's cosine set between the k clear and the normalize 572 (1960 B).
// Still BLOCKED-BY 0x1fdd90. Body unchanged.
// F620: copy_vector for both initial directions 549, marker and combat inputs 531, aiming result 529,
// looking result 527, reference updates 518, the three outputs 470, all copies 596. Marker projection
// via vector3f_assign 530. Select the looking record before a shared decode 554, by priority before
// idle 534, or with a direct state-6 copy 541. Select by override in the looking, aiming or both calls
// 552/561/536. The 0xc8 frames take the actor on the stack. Compare the requested pose by name 494,
// keep both pose tests through the yaw 499, use the request's short side 481. 0x1fdd90 still expands.
// andrewnakas lanes FN/FO/FP/FT (reduced image, no flag change; inliner trace via c2): 0x1fdd90 expands here because the
// site is one halving too hot (cost 46, freq 0.25, final (46/0.25 + 6*46)/7 = 65 < 71; calls at freq <= 0.208). Retail's
// test chain before the call equals ours; a flag local alone does not cool it (the join sums both flows). Re-testing
// after the marker arm (`if (animation_state == 6 && function_b8d30(..) > 0) {..} else if (animation_state != 6) {..}`)
// gives freq 0.1875, final 74: 0x1fdd90 becomes a call, frame 0xc8 as retail, no extra branch in the binary (the
// marker-fail path jumps to the invalid block as in retail); alone 591. Best body on it 475 (`long valid`, per-arm looking
// stores; bool 479; 3-arm aiming end 528). Blocker: one colouring pick: actor_index (prio 28) takes EDI because ESI scores
// 5600 (animation_state and the &forward/&field_xe66477/&field_x6f2625 temps have only ESI left) against EDI -2 (copy
// preference for 0x2980d0's edi argument). Moving that pick to ESI by hand gives retail's allocation (lea recomputed at each use,
// state in DI) at 507; then the override-looking 0x2967b0 call is still not cross-jumped (post-allocation merge) and the
// aiming end stays 2-step. Read-at-use spellings are copy-propagated (same code). /Ob1 on src/unknown_1fdbf0.cpp also
// restores the call (591, nothing lost) but is match-only.
// M3 lane 11 r245 (fast screen with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x297560 and
// 0xe70b0, all MATCH each run; control 442 at 2016 B, aligned 260, register-and-stack-masked 107). 0x1fdd90's own body
// with both fields read through the actor getter at each use (no actor local): that function 13 at 47 B and still
// expanded here, 444; restored. On this configuration (0x1fdd90 expanded), each with the state held as 0xe70b0's
// returned record and the aiming override and case 2-4 arms as constant stores under their call tests (`if (call) {
// valid = true; forced = true; }`): the looking flag as a bool set by constant stores under its call tests with an
// if/else join (`if (looking_valid) x6f2625 = direction; else x6f2625 = forward;`) and a three-arm aiming end (`if
// (valid && (unrestricted || forced || cone)) publish; else if (valid && allow_turn) { turn; publish; } else
// reference;`) 570 (2064 B), with a nested end (`if (valid) { if (..) publish; else if (allow_turn) {..} else
// reference; } else reference;`) 548 (2044 B), with the body's two-step end 556; the looking output stored per path 583
// to 669 (no default arm 588 to 603); per-path stores with a flag and one trailing fallback 561 to 577; a `long valid`
// in place of the bool 1 to 12 worse on each. Thirty-two forms, none under 548.
// Diagnostic base, not kept (the looking guard given an implied `state != 6 &&` so that 0x1fdd90 stays a call; /Ob1 on
// that function's file gives the same bytes as the implied test, checked on one form: 527 at 2016 B both ways). The
// state as 0xe70b0's returned record + `bool valid` + the aiming override and case 2-4 arms as constant stores under
// their call tests (`if (call) { valid = true; forced = true; }`) + the three-arm aiming end is the first form with
// retail's entry: actor index ESI, state DI with a word home, valid BL, the reference pointer EDI across the planar
// normalize. Which register the actor index takes follows its rank against that pointer's 20: 15 with a looking flag
// set by constants in at least two arms and an if/else join (all three arms 473 at 2040 B; the override and mode-0/1
// arms only 459 at 2024 B, aligned 189, masked 48; that with a `bool` flag 458 at 2012 B; + the turn side as a switch
// with a flag 455 at 2016 B), 23 with the looking output stored per path (527 at 2016 B; no default arm 426 at 2012 B,
// + the side switch 415, positional only: the index is in EDI), 31 with per-path stores plus a flag and a trailing
// fallback (532). A flag assigned from the call results with the if/else join makes the compiler copy the join's true
// store into each arm, loading three values and forming the output address in a callee-saved register as retail does
// (it also forwards the state-6 arm's `direction = xe66477` into a direct copy), but with the three-arm end the index
// is then in EDI (550 to 555); with the nested end and the mode-0/1 arm's flag set by a constant the index is in ESI
// and all three copies go through EDI as retail's do, at a 0xcc frame with valid on the stack (555 at 2084 B; the other
// nested-end forms keep EDI, 574 to 582). No form has retail's registers, the three-arm end and the three copies at
// once. A forced-ranking search on the per-path form found nothing under its 532; the actor index moved to ESI by hand
// gives 483. The same code as their plain forms: the looking calls through a file-local inline wrapper, the per-path
// stores through by-value copy helpers, the type pointers in locals. The existing copy_vector for the per-path looking
// stores 573 (for the state-6 copies too 429 at 2020 B, positional only). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// AC769: The actor index is in ESI, but the expanded combat test keeps the displacement in EDI.
// Admit ordinary selection or a successful marker query 577, use marker success as initial validity
// 572, split acquisition from publication 584. All three restore the call and 0xc8 frame but move
// the index to EDI. Dispatch by query and state 540, choose combat before dispatch 524, test combat
// first on non-marker states 449, defer the marker vector 534, decode both state flags at entry 535.
// With a direct state check at marker admission 591, byte validity 599, success-only decoder stores
// 596, separate turn success 578. Then a looking branch with long or byte validity 555 each, per-path
// stores 556 (state in DI but saved as a dword, 29 calls), follow-aim flag 603, three sources 566.
// Three sources or a follow-aim flag on the original aiming code 533/570.
// M3 lane 2 r235 (442 unchanged). Every form below was measured with /Ob1 on 0x1fdd90's file, the diagnostic base that
// keeps 0x1fdd90 a call as retail has it; no form matched, so the flag line and the body stay as they were and the
// best form is held as a patch. The base alone on this body 591 at 1952 B. The earlier best rebuilt (the state as
// 0xe70b0's returned record, `bool valid`, constant stores under the aiming call tests, the three-arm aiming end,
// the looking flag a constant under the override and 0x2980d0 call tests and case 2's call result, an if/else join)
// 454 at 2012 B. Added to that, in turn:
// - the marker query through a file-local inline four-argument wrapper around 0xb8d30 (the fifth argument, false,
//   inside it) 417 at 2016 B: an expanded wrapper leaves one more scratch temporary, which turns the scratch
//   register rotation after it to retail's;
// - both 0x110ab0 tests through a file-local inline one-argument wrapper 417, 49 more instructions equal;
// - the turn side as a switch that sets the side and a "side known" flag 413 at 2020 B (as an if/else-if chain 413,
//   three fewer instructions equal); the attention bit through a small setter, the same code.
// Looking flag forms on that: all three call arms assigned from the call result 582 (index in EDI); the two decoder
// arms assigned from the call result and the 0x2980d0 arm a constant under its test 418 at 2024 B, with retail's
// three copies through EDI (491 of retail's 532 instructions equal); the other mixes of the two spellings 413, 413
// and 459, or 582 twice with the index in EDI; a `long` flag 574; the join as a negated test 594; the nested or
// turn-first aiming end 578; the two-arm end 594; per-path stores 499 at 2064 B; constants in every arm 444 at
// 2048 B. Without the wrappers and the switch: the state through the object pointer with per-path stores 517 (main's
// two-arm end) and 556 at 2056 B (three-arm end), with the call-result flag 555; the record with per-path stores 527,
// with the call-result flag 555 (three-arm end), 582 (nested end), 598 (two-arm end).
// Frame: retail's frame needs the state record four bytes long (a second short after the value) and the two idle
// cosines as one eight-byte object (an array of two, passed by element): either alone 418/414, both together 411 at
// 2024 B, first difference +0xbb, every stack offset equal. That is the held form.
// What is left is all in the looking half (the aiming half and everything after the join are equal):
// 1. the copied values take ECX/EAX/EDX for i/j/k where retail has EAX/ECX/EDX;
// 2. the state-6 arm keeps its own copy; retail's `je` enters the mode-0/1 else arm's copy just after that arm's
//    `lea` of the aiming vector (EAX still holds that address from the aiming publish);
// 3. retail's two decoder calls share everything from the second argument's `lea` on, each arm keeping only the
//    first push and its type `lea`; ours forms the type address after the last constant push and shares only
//    `push esi; call`. The back end joins the two arms before it reorders instructions, so in retail the type
//    operand was already generated right after the first argument (the aiming half's calls have it in the natural
//    place in both builds). Not found: the type pointers in block locals, one local assigned in each arm, or the
//    calls through inline wrappers give the same code as the direct calls (411); both pointers defined ahead of the
//    looking half become registers (447 at 2032 B);
// 4. retail's 0x2980d0 arm has its own copy with the idle store between the second and third stores; ours sets idle
//    and jumps into the override arm's copy.
// With the flag line unchanged the held form scores 547 at 2040 B (0xd0 frame), so it helps only once 0x1fdd90 stays
// a call. Still BLOCKED-BY 0x1fdd90. Body unchanged.
// F644: Route the override through looking mode 2 with a mode and record pair 534 or selection at the
// call 520, with per-case copies 576/565. Three marker outcomes or a separate sample count restore
// the combat call at 578/591, with byte validity on successful decodes 576/596. Carry the marker choice
// into looking 568, with function_e70b0 and separate turn acceptance 516. The count with that getter,
// turn path and mode choices gives 461/470, with per-case copies 460/467. ESI and DI agree but the
// slot spills at +0x2c instead of +0x30. Separate idle success after or inside the copy test 467/555,
// track forward fallback 552. With the count, getter and turn path 483/553/487. The 483 puts DI at
// +0x20 but splits the two looking decodes. The original 0xcc frame and expanded combat test remain.
// M3 lane 1 r252 (442). Retail stores the turn side as a constant in each of two arms (a jump to the true store, the
// false store after the second compare); ours forms it with a set-on-equal. Case 1's stores as idle then valid 442;
// the side test as `first == A || first == B` with `current_side = first != B` inside 487; the desired side as
// `!(yaw <= 0.f)` 487; the animation record through a named pointer 442; case 2-4's cosine stored before the allow
// flag 442 (same code each where 442). BLOCKED-BY 0x1fdd90 stands. Body unchanged.
// M3 lane 5 r344 (reduced-image screens with 0x1fdd90, 0x2973f0, 0x297600, 0x2967b0, 0x2980d0, 0x2982f0, 0x296d60,
// 0x297560, 0x110ab0, 0x30bf0, 0xb8d30, 0x10f630 and 0x1f8660, MATCH each run; control 442 at 2016/2020 B, 308 of
// retail's 532 rows equal once aligned with stack offsets masked, 425 with registers masked too; body unchanged).
// Three causes the rounds above do not list, each ruled out. (1) Symbol count (diagnostic): 4, 16, 28, 32 or 40
// unused initialised locals at the top 442 each (same code), and 16 or 32 of them on the out-of-line form (r131's
// implied `animation_state != 6 &&` ahead of the 0x1fdd90 call, 591 at 1952 B) 591 each, so no numbering threshold
// moves this body. (2) Callee write summaries (diagnostic: the result written through a pointer to the callee's own
// local): in 0x1fdd90 on the out-of-line form 591 (same code); in 0x1f8660 on main 442 and on the out-of-line form
// 591 (same code each), both callees still MATCH; so no reload in this body waits on either callee's summary.
// (3) The scratch register turn in the turn block: the unit index pushed for 0x110ab0 goes through EDX on main,
// through ECX on the out-of-line form and through EAX in retail, and the request's forward copy runs one register
// out the same way; the out-of-line form (315 rows equal, 439 with registers masked) is one scratch pick from
// retail's turn there, which fits lane 2's reading that one more temporary ahead of it is missing. In 0x1fc7e0 the
// 0x1fe0e0 call from the same callee file is likewise one site level from retail's (this round's note there).
// Still BLOCKED-BY 0x1fdd90 (expanded here, called in retail: inliner calibration, r131).
// M3 lane 5 r345 (reduced-image screens with 20 peers and callees, MATCH each run; control 442). A trial of /Ob1 on
// 0x1fdd90's file: its eleven functions, 0x1ff360, 0x1c8df0, 0x200110, 0x1e4220 and 0x113da0 stay MATCH, 0x1fe620 (373)
// and 0x104150 (734) are unchanged, 0x1fdd90 is then called as in retail, and this function alone goes to 591 (1952 B,
// +0x12). No form below matches, so the flag is not kept; the scores are a lead. With the flag:
// - lane 2 r235's form rebuilt 411 (2024 B, +0xbb, 491 of 532 rows equal); on it a separate vector local for the looking
//   half 405 at retail's 2020 B (483 rows equal), the same with that local in its own block, or with the idle flag stored
//   ahead of the looking flag; the aiming vector's block closed before the idle call 411 (same code).
// - the looking flag taken from all three call results 582 (1960 B: the actor index moves to EDI), with the separate
//   vector 582; the flag as a constant in every looking arm 437 (2048 B).
// - the looking vector stored on each path, no flag, 492 (2064 B, +0x4e): the state 6 and else copies then merge as in
//   retail, but the two decoder calls stay apart; with the separate vector 492; the state 6 and/or else arm through the
//   vector 492 in five spellings (same code).
// - an identity inline around the looking calls' index, type, vector, flag or point argument, seven sets: 411 each on the
//   first form, 492 each on the per-path form (same code).
// - the two decoder types named as pointers in the looking block 469 (2032 B), at the top or beside the flags 578.
// Left on the 405 form, all in the looking half: the copied i, j, k take EDX/ECX/EAX (retail EAX/ECX/EDX, the target in
// EDI); retail's state 6 arm enters the else arm's copy after its address; retail shares the override and mode 2 calls from
// the flag's address on, each arm keeping the point's push and its own type address, where ours shares only the last push
// and the call; retail stores the idle flag between the second and third stores of the 0x2980d0 arm's own copy. Body
// unchanged; BLOCKED-BY 0x1fdd90 on main's flags.
// F651: The three direction records as typed fields or paired with their modes 442 each.
// Scores below pair the original aiming path with function_e70b0, conditional marker count,
// success-only aiming decodes and separate turn acceptance. Publish inherited and idle looks
// before a pending decode 581/474, priority decode first 578/465. Accept inherited aim by
// default with direct call results 527/581 or reject an idle miss explicitly 461/454.
// Keep both idle results through reset 554/567, taking the idle result as validity 459/550.
// Clear validity on decoder failures 586/473, let an idle miss fall through to default
// 602/488, reuse aiming validity with inherited success 574/454. Both 454 forms have 2020
// bytes, frame 0xc8 and the combat call at +0x19a. The offset spills at +0x2c instead of
// +0x30, state 6 keeps a separate copy and the two looking calls share only the last push.
// AC793: The combat test still expands. Its sole caller supplies the full actor index.
// Separate angle and marker queries, combined active marker or marker prepass 540 each,
// pending mode decode 663. Validate the acquired marker separately 629, restoring the
// combat call but merging normalizations. Looking trials below pair the original aim with
// function_e70b0, marker admission, success-only aiming decodes and separate turn acceptance.
// Conditional record copies 587/519, forward default on a record miss 654/478 or idle miss
// 667/462. Complete the working direction in every arm 539/496. Use one aim decision for
// state 6 and skipped idle, with inherited aim first 545/601 or as the fallback choice
// 532/605. Merge the inherited vector before testing success 557/599. The 462 has the call,
// 0xc8 frame and displacement at +0x30 but AX for the state. The 496 has ESI and DI but
// spills at +0x2c. Both keep separate looking calls where retail shares one.
// M3 lane 14 r270 (H2M_FAST with 0x1fdd90, 0x297600, 0x2973f0, 0x2967b0, 0x2982f0, 0x2980d0, 0x296d60, 0x297560,
// 0x110ab0, 0x30bf0, 0xb8d30, 0x10f630 and 0x1f8660, MATCH each run unless noted; control 442 at 2016/2020 B, +0x2): the
// marker record declared with the direction 442; the override's admission test named once for both choices 463 (1996 B);
// the reference vector reset on `!(length > 0.f)` 513 (2012 B); the two pose names as one array 442; the three published
// vectors stored through the re-got output record 461; the turn's yaw test ahead of its side test re-measured 449. The
// two idle cosines as one lo/hi pair together with the looking modes as if / else-if 438 (each alone 440; under the
// bar), with the pose array 439, with the marker declared early 438, with the output record 460 (2012 B). In 0x1fdd90:
// an early return of its state test 442 (0x1fdd90 10 at 51 B), a switch on its state 516 (2020 B, 0x1fdd90 17 at 52
// B). On the 438 form: the opening forward copies chained, the combat flag set under its length test, the output mode by
// if / else or the looking mode in a named short 438 each; the turn permission assigned as the rejection's result 440;
// the target point through the re-got output record 441; the turn side set inside `first == A || first == B` 483; the
// looking modes as a range test 528 (2012 B); the aiming modes as if / else-if 529 (2026 B); the looking output by if /
// else 576 (2076 B). Still BLOCKED-BY 0x1fdd90. Body unchanged.
// @retail 0x298370
void function_298370(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_actor_looking_object *unit = actor_looking_object_get(actor->unit_index);
	short animation_state = ((s_actor_looking_animation *)((byte *)unit + unit->animation_offset))->state;
	bool idle = false;
	bool allow_turn = false;
	bool has_target_point = false;
	point3f arg_0e6828;
	function_297600(actor_index);
	actor->field_xe66477 = actor->forward;
	actor->field_x6f2625 = actor->forward;
	real looking_cosine, aiming_cosine, idle_aiming_cosine, idle_looking_cosine;
	bool forced = false;
	if (function_2973f0(actor_index, &looking_cosine, &aiming_cosine, &idle_aiming_cosine, &idle_looking_cosine))
	{
		vector3f direction;
		long valid = false;
		if (animation_state == 6)
		{
			s_object_marker marker;
			if (function_b8d30(actor->unit_index, 0x4000095, &marker, 1, false) > 0)
			{
				direction = marker.matrix.forward;
				direction.k = 0.f;
				valid = function_30bf0(&direction) > 0.f;
				aiming_cosine = -1.f;
			}
		}
		else if (function_1fdd90(actor_index) && !actor->unknown48a)
		{
			direction = actor->combat_direction;
			valid = function_30bf0(&direction) > 0.f;
		}
		else if (actor->field_xe428b1 < 4 && actor->override_timer > 0 &&
			(actor->aiming_mode < 4 || actor->override_priority >= 1))
		{
			valid = function_2967b0(actor_index, (s_type_952051 *)&actor->override_direction_type,
				true, &direction, NULL, NULL);
			if (valid)
				forced = true;
		}
		else
		{
			switch (actor->aiming_mode)
			{
			case 0:
				if (actor->field_xe428b1 >= 4 && actor->movement_aiming)
				{
					s_type_952051 movement;
					movement.type = 0;
					if (function_2967b0(actor_index, &movement, true, &direction, NULL, NULL))
					{
						valid = true;
						forced = true;
					}
				}
				/* fall through */
			case 1:
				if (function_2982f0(actor_index) && function_2980d0(actor_index, false, true, &direction))
				{
					valid = true;
					idle = true;
				}
				break;
			case 2:
			case 3:
			case 4:
				valid = function_2967b0(actor_index, (s_type_952051 *)&actor->aiming_direction_type,
					true, &direction, NULL, NULL);
				if (valid && animation_state == 7)
				{
					allow_turn = true;
					aiming_cosine = 0.707106769f;
				}
				break;
			}
		}
		if (valid && !actor->unrestricted_looking && !forced &&
			!function_296d60(aiming_cosine, &actor->forward, &direction, actor->unknown229))
		{
			if (allow_turn)
			{
				if (!function_110ab0(actor->unit_index))
					function_e68c0(actor->unit_index, 0x27);
			}
			else
				valid = false;
		}
		if (valid)
		{
			actor->field_xe66477 = direction;
			actor->aiming = true;
		}
		else
		{
			actor->field_xe66477 = actor->reference_vector;
			actor->aiming = false;
		}

		long looking_valid = false;
		if (animation_state == 6)
		{
			direction = actor->field_xe66477;
			looking_valid = true;
		}
		else if (actor->override_timer > 0 && (actor->aiming_mode < 4 || actor->override_priority >= 1))
			looking_valid = function_2967b0(actor_index, (s_type_952051 *)&actor->override_direction_type,
				false, &direction, &has_target_point, &arg_0e6828);
		else
		{
			switch (actor->looking_mode)
			{
			case 0:
			case 1:
				if (actor->aiming_mode < 4 && actor->unknown328 < 4 &&
					(actor->field_xe428b1 < 4 || !actor->movement_aiming) &&
					function_2982f0(actor_index) && (!idle || actor->alert_state < 3))
				{
					looking_valid = function_2980d0(actor_index, true, false, &direction);
					if (looking_valid)
						idle = true;
				}
				else
				{
					direction = actor->field_xe66477;
					looking_valid = true;
				}
				break;
			case 2:
				looking_valid = function_2967b0(actor_index, (s_type_952051 *)&actor->looking_direction_type,
					false, &direction, &has_target_point, &arg_0e6828);
				break;
			}
		}
		actor->field_x6f2625 = looking_valid ? direction : actor->forward;
		if (!idle)
			function_297560(actor_index);
		if (actor->unrestricted_looking)
		{
			actor->reference_vector = actor->field_xe66477;
			actor->unrestricted_looking = false;
		}
	}
	if (!actor->unknown229)
	{
		actor->reference_vector.k = 0.f;
		if (function_30bf0(&actor->reference_vector) == 0.f)
			actor->reference_vector = actor->forward;
	}
	if (actor->override_timer > 0 && --actor->override_timer <= 0)
		actor->override_priority = 0;
	if (actor->aiming && !function_110ab0(actor->unit_index) && !function_1f8660(actor_index) && animation_state == 5)
	{
		long unit_index = actor->unit_index;
		long first, second;
		if (function_10f630(unit_index, &first, &second))
		{
			bool current_side = first == 0xf000545;
			if (current_side || first == 0x10000546)
			{
				point2f aiming = *(point2f const *)&actor->field_xe66477;
				point2f forward = *(point2f const *)&actor->forward;
				if (normalize2d(&aiming) > 0.f && normalize2d(&forward) > 0.f)
				{
					real yaw = function_11cc90((vector2f *)&forward, (vector2f *)&aiming);
					bool desired_side = yaw > 0.f;
					if (desired_side != current_side && fabs(yaw) > 0.34906584f)
					{
						s_actor_looking_turn_request request;
						request.type = 0x2d;
						request.side = !desired_side;
						function_b9dd0(unit_index, &request.position);
						request.forward = actor->forward;
						function_e6900(unit_index, (s_unit_request *)&request);
					}
				}
			}
		}
	}
	if (actor->animation_timer > 0 && --actor->animation_timer <= 0)
		function_10e9f0(actor->unit_index, NONE, 1.f, 2.5f);
	actor->output_reference = actor->reference_vector;
	actor->output_aiming = actor->field_xe66477;
	actor->output_looking = actor->field_x6f2625;
	s_actor_looking_view *output = actor_looking_get(actor_index);
	if (actor->attention_selected)
		output->output_flags |= 8;
	else
		output->output_flags &= ~8;
	if (has_target_point)
	{
		actor->output_flags |= 0x8000;
		actor->output_point = arg_0e6828;
	}
	actor->output_mode = actor->alert_state < 2;
}

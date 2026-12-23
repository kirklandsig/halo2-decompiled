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
// Matches retail. The compiler orders the products of the expanded rotation and the sum of the loop's score by the
// numbers its locals and values get, so the locals named here (structure, facing, length, origin, blocked,
// direction_count, distance) are all needed; without any one of them two or more rows change sides.
// @retail 0x297d30
PRIVATE bool function_297d30(long actor_index, s_type_952051 *specification)
{
	bool result = false;
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	s_actor_looking_structure_view *structure = (s_actor_looking_structure_view *)g_4e0348;
	s_pathfinding_data *pathfinding = NULL;
	if (structure->pathfinding_count > 0)
		pathfinding = structure->pathfinding;
	if (actor->object_index == NONE && !actor->unknown229 && !actor->direction_locked)
	{
		function_26c180(actor_index);
		if (actor->location.unknown10 != NONE)
		{
			vector3f const *facing = &actor->forward;
			vector3f forward = *facing;
			forward.k = 0.f;
			real length = function_30bf0(&forward);
			if (length > 0.f)
			{
				function_210770(actor->location.point.output_index, &forward, &forward);
				point3f const *origin = &actor->location.point.point;
				s_path_trace_result trace;
				function_26c590(actor->location.unknown10, NULL, &trace, pathfinding,
					origin, NONE, &forward, 1.25f, 0);
				/* Retail tests the first byte, not the helper's return value. */
				bool blocked = *(byte *)&trace.unknown00 != 0;
				if (blocked)
				{
					long const direction_count = 8;
					vector3f directions[direction_count];
					short best_index = NONE;
					real best_score = 0.f;
					for (short i = 0; i < direction_count; ++i)
					{
						directions[i] = *facing;
						real fraction = 1.f;
						real angle = (real)i * 0.785398185f;
						rotate_vector_146320(&directions[i], g_4687b0, (real)sin(angle), (real)cos(angle));
						function_26c590(actor->location.unknown10, NULL, &trace, pathfinding,
							origin, NONE, &directions[i], 5.f, 0);
						blocked = *(byte *)&trace.unknown00 != 0;
						if (blocked)
						{
							real distance = trace.distance;
							fraction = distance * 0.2f;
						}
						real score = dot3f(&directions[i], &forward);
						score = (0.6f > score ? 0.6f : score) * fraction;
						if (score > best_score)
						{
							best_score = score;
							best_index = i;
						}
					}
					if (best_index != NONE)
					{
						if (0.7f > dot3f(&directions[best_index], &forward))
						{
							function_2105b0(actor->location.point.output_index, &directions[best_index], &directions[best_index]);
							specification->type = 4;
							specification->vector = directions[best_index];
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

/* a unit action state, returned by value through the caller's temporary (src/unknown_0a76b0.cpp) */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state function_e70b0(long unit_index);

/* A local view of unit request 0x2d; keep the shared request declaration. */
struct s_actor_looking_turn_request
{
	long type;
	short side;
	byte unknown06[2];
	point3f position;
	vector3f forward;
};

// @retail 0x298370
void function_298370(long actor_index)
{
	s_actor_looking_view *actor = actor_looking_get(actor_index);
	long unit_index;
	bool idle = false;
	bool turning_in_place = false;
	bool has_target_point = false;
	s_unit_action_state action(function_e70b0(actor->unit_index).value);
	point3f aim_place;

	function_297600(actor_index);
	actor->field_xe66477 = actor->forward;
	actor->field_x6f2625 = actor->forward;

	real looking_cosine, aiming_cosine;
	real idle_cosines[2];
	bool unrestricted = false;
	if (function_2973f0(actor_index, &looking_cosine, &aiming_cosine, &idle_cosines[0], &idle_cosines[1]))
	{
		vector3f direction;
		bool found = false;

		if (action.value == 6)
		{
			s_object_marker marker;
			unit_index = actor->unit_index;
			if (function_b8d30(unit_index, 0x4000095, &marker, 1, false) > 0)
			{
				direction = marker.matrix.forward;
				direction.k = 0.f;
				found = function_30bf0(&direction) > 0.f;
				aiming_cosine = -1.f;
			}
		}
		else if (function_1fdd90(actor_index) && !actor->unknown48a)
		{
			direction = actor->combat_direction;
			found = function_30bf0(&direction) > 0.f;
		}
		else if (actor->field_xe428b1 < 4 && actor->override_timer > 0 &&
			(actor->aiming_mode < 4 || actor->override_priority >= 1))
		{
			if (function_2967b0(actor_index, (s_type_952051 *)&actor->override_direction_type,
				true, &direction, NULL, NULL))
			{
				found = true;
				unrestricted = true;
			}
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
						found = true;
						unrestricted = true;
					}
				}
				/* fall through */
			case 1:
				if (function_2982f0(actor_index) && function_2980d0(actor_index, false, true, &direction))
				{
					found = true;
					idle = true;
				}
				break;
			case 2:
			case 3:
			case 4:
				if (function_2967b0(actor_index, (s_type_952051 *)&actor->aiming_direction_type,
					true, &direction, NULL, NULL))
				{
					found = true;
					if (action.value == 7)
					{
						turning_in_place = true;
						aiming_cosine = 0.707106769f;
					}
				}
				break;
			}
		}

		if (found && (actor->unrestricted_looking || unrestricted ||
			function_296d60(aiming_cosine, &actor->forward, &direction, actor->unknown229)))
		{
			actor->field_xe66477 = direction;
			actor->aiming = true;
		}
		else if (found && turning_in_place)
		{
			unit_index = actor->unit_index;
			if (!function_110ab0(unit_index))
				function_e68c0(actor->unit_index, 0x27);
			actor->field_xe66477 = direction;
			actor->aiming = true;
		}
		else
		{
			actor->field_xe66477 = actor->reference_vector;
			actor->aiming = false;
		}

		vector3f looking;
		bool looked = false;
		if (action.value == 6)
		{
			looking = actor->field_xe66477;
			looked = true;
		}
		else if (actor->override_timer > 0 && (actor->aiming_mode < 4 || actor->override_priority >= 1))
		{
			if (function_2967b0(actor_index, (s_type_952051 *)&actor->override_direction_type,
				false, &direction, &has_target_point, &aim_place))
			{
				looking = direction;
				looked = true;
			}
		}
		else
		{
			switch (actor->looking_mode)
			{
			case 0:
			case 1:
				if (actor->aiming_mode >= 4 || actor->unknown328 >= 4 ||
					(actor->field_xe428b1 >= 4 && actor->movement_aiming) ||
					!function_2982f0(actor_index) || (idle && actor->alert_state >= 3))
				{
					looking = actor->field_xe66477;
					looked = true;
				}
				else if (function_2980d0(actor_index, true, false, &direction))
				{
					looking = direction;
					looked = true;
					idle = true;
				}
				break;
			case 2:
				if (function_2967b0(actor_index, (s_type_952051 *)&actor->looking_direction_type,
					false, &direction, &has_target_point, &aim_place))
				{
					looking = direction;
					looked = true;
				}
				break;
			}
		}
		if (looked)
			actor->field_x6f2625 = looking;
		else
			actor->field_x6f2625 = actor->forward;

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

	if (actor->aiming)
	{
		unit_index = actor->unit_index;
		if (!function_110ab0(unit_index) && !function_1f8660(actor_index) && action.value == 5)
		{
			long first, second;
			unit_index = actor->unit_index;
			if (function_10f630(unit_index, &first, &second))
			{
				bool current_side;
				switch (first)
				{
				case 0xf000545:
					current_side = true;
					break;
				case 0x10000546:
					current_side = false;
					break;
				default:
					goto turn_done;
				}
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
turn_done:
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
		actor->output_point = aim_place;
	}
	actor->output_mode = actor->alert_state < 2;
}

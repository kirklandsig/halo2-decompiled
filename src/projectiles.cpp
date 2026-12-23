// @flags /O2 /Ob1 /arch:SSE /Gr
/* PROJECTILES.CPP: projectiles

The projectile object type's callbacks (its
definition at 0x467f28), and its flight, collision, attachment and
detonation. */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "impacts.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_split.h"
#include "axis_rotation.h"
#include "object_iterator.h"
#include "effects.h"
#include "sound_sources.h"
#include "impacts.h"
#include "bit_vector.h"
#include "object_dispatch.h"
#include <math.h>
#include <string.h>

#ifndef NUMBEROF
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
#endif

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

/* a projectile's target: an object, and the model node aimed at */
struct s_projectile_target
{
	long object_index;
	short node_index;
	byte unknown06[2];
};

/* the projectile object (the object fields, then the projectile's own from
   +0x12c) */
struct s_projectile
{
	long tag_index;
	union
	{
		struct
		{
			struct
			{
				dword unknown0 : 1;
				dword unknown1 : 2;
				dword unknown3 : 1;
				dword : 28;
			} object_flags;
			byte unknown08[0x14 - 0x8];
			long parent_object_index;
			byte unknown18[0x64 - 0x18];
			point3f position;
			vector3f forward;
			vector3f up;
			vector3f linear_velocity;
			vector3f angular_velocity;
			byte unknowna0[0xaa - 0xa0];
			byte object_type;
			byte unknownab[0xc1 - 0xab];
			byte unknownc1;
			byte unknownc2[0xc4 - 0xc2];
			long unknownc4;
			byte unknownc8[0xd4 - 0xc8];
			long unknownd4;
			byte unknownd8[0x11c - 0xd8];
			short attachment_states_size;
			short attachment_states_offset;
			byte unknown120[0x12c - 0x120];
		};
		struct
		{
			dword flags;
			byte unknown08[0x64 - 0x8];
			point3f position;
			byte unknown70[0xb8 - 0x70];
			long unknownb8;
			byte unknownbc[0xc2 - 0xbc];
			short owner_team;
			long owner_player_index;
			long owner_object_index;
			byte unknowncc[0xd4 - 0xcc];
			long unknownd4;
			byte unknownd8[0xf0 - 0xd8];
			real unknownf0;
			byte unknownf4[0x10a - 0xf4];
			word unknown10a;
			byte unknown10c[0x12c - 0x10c];
		} object;
	};
	union
	{
		struct
		{
			struct
			{
				dword rotating : 1;
				dword unknown1 : 1;
				dword unknown2 : 1;
				dword unknown3 : 1;
				dword unknown4 : 1;
				dword unknown5 : 1;
				dword unknown6 : 1;
				dword unknown7 : 1;
				dword unknown8 : 1;
				dword unknown9 : 1;
				dword unknown10 : 1;
				dword unknown11 : 1;
				dword unknown12 : 1;
				dword unknown13 : 1;
				dword unknown14 : 1;
				dword unknown15 : 1;
				dword : 16;
			} flags;
			short action;
			byte unknown132[0x140 - 0x132];
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			byte unknown150[0x158 - 0x150];
			real unknown158;
			real unknown15c;
			real unknown160;
			real unknown164;
			real distance_traveled;
			real unknown16c;
			real speed;
			vector3f rotation_axis;
			real rotation_sine;
			real rotation_cosine;
			real unknown188;
			real unknown18c;
			real unknown190;
			real unknown194;
			byte unknown198[0x1aa - 0x198];
			short unknown1aa;
		};
		struct
		{
			dword flags;
			short action;
			short material_index;
			vector3f surface_normal;
			long ignore_object_index;
			s_projectile_target target;
			long attachment_index;
			s_projectile_target stuck_to;
			byte unknown158[0x168 - 0x158];
			real distance_traveled;
			real unknown16c;
			real speed;
			byte unknown174[0x188 - 0x174];
			real unknown188;
			byte unknown18c[0x1a8 - 0x18c];
			short unknown1a8;
		} projectile;
	};
};

/* an object's attachment state (8 bytes) */
struct s_projectile_attachment_state
{
	byte type;
	byte unknown01[3];
	long value;
};

/* the projectile definition tag (proj) fields read here */
struct s_projectile_definition
{
	s_object_definition object;
	union
	{
		struct
		{
			union
			{
				dword flags;
				struct
				{
					dword unknown0 : 1;
					dword gravity : 1;
					dword unknown2 : 1;
					dword unknown3 : 1;
					dword unknown4 : 1;
					dword drifts : 1;
					dword unknown6 : 1;
					dword unknown7 : 1;
					dword unknown8 : 1;
					dword unknown9 : 1;
					dword difficulty_scaled : 1;
					dword : 21;
				} flag_bits;
			};
			short unknownc0;
			word unknownc2;
			byte unknownc4[0xd8 - 0xc4];
			real unknownd8;
			real unknowndc;
			real maximum_range;
			byte unknowne4[0x13c - 0xe4];
			long unknown13c;
			byte unknown140[0x164 - 0x140];
			real gravity_scale;
			byte unknown168[4];
			real initial_speed;
			real unknown170;
			byte unknown174[0x178 - 0x174];
			real final_speed;
			real unknown17c;
			real unknown180;
			byte unknown184[0x18c - 0x184];
			real unknown18c;
			byte unknown190[4];
			real unknown194;
			byte unknown198[4];
			long material_response_count;
			byte *material_responses;
		};
		struct
		{
			dword flags;
			byte unknownc0[0xd8 - 0xc0];
			real unknownd8;
			real unknowndc;
			byte unknowne0[0xec - 0xe0];
			long attached_effect_index;
			byte unknownf0[0x128 - 0xf0];
			byte unknown128;
			byte unknown129[0x144 - 0x129];
			long material_effect_index;
			byte unknown148[0x14c - 0x148];
			long damage_effect_index;
		} projectile;
	};
};

struct s_projectile_header
{
	union
	{
		byte unknown00[8];
		struct
		{
			byte unknown00_0[3];
			byte object_type;
			byte unknown04[4];
		};
	};
	s_projectile *object;
};

#define PROJECTILE_GET(index) (((s_projectile_header *)g_4e0300->data)[(index) & 0xffff].object)
#define PROJECTILE_DEFINITION_GET(tag) ((s_projectile_definition *)g_4e3b44[(tag) & 0xffff].bytes)

#include "unknown_1eb550.h"
real function_1e96a0(short column, short row);
void function_b9a90(long object_index);
void function_f8eb0(long projectile_index, vector3f *displacement);
bool function_109a00(long projectile_index, vector3f *delta, bool unknown, vector3f *velocity);

/* the difficulty scale of a projectile row (row 10) */
PRIVATE inline real projectile_difficulty_scale()
{
	return function_1e96a0(g_4e6948->state == 1 ? g_4e6948->difficulty : 1, 10);
}

/* a vector's length, and the vector made unit length (left alone when it's
   too short) */
PRIVATE inline real projectile_normalize(vector3f *v)
{
	real magnitude = (real)sqrt(v->j * v->j + v->k * v->k + v->i * v->i);

	if (!(fabs(magnitude) < 0.0001f))
	{
		v->i = (1.0f / magnitude) * v->i;
		real inverse = 1.0f / magnitude;
		v->j = v->j * inverse;
		v->k = v->k * inverse;
		return magnitude;
	}
	return 0.0f;
}

/* sets the object and node a projectile is guided to */
// @retail 0xf8db0
void projectile_set_target(long projectile_index, s_projectile_target const *target)
{
	PROJECTILE_GET(projectile_index)->target = *target;
}

// @retail 0xfa170
real function_fa170(long definition_index)
{
	return 0.0f - PROJECTILE_DEFINITION_GET(definition_index)->gravity_scale * *(real *)g_51e9c4;
}

/* forgets a target that is going away */
// @retail 0xfa9f0
void __stdcall projectile_clear_target(long projectile_index, long object_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (projectile->target.object_index == object_index)
	{
		projectile->target.object_index = NONE;
		projectile->target.node_index = NONE;
	}
}

// @retail 0xfaa30
static inline void function_faa30(long projectile_index, short action)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (action > projectile->action)
		projectile->action = action;
}

/* a projectile's speed: its definition's final speed once it has one */
// @retail 0xfbfd0
static inline void function_fbfd0(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	projectile->speed = TEST_FIELD_BIT(projectile->object_flags.unknown3) ? definition->final_speed :
		definition->initial_speed;
}

/* the object a projectile is attached to (its attachment state of type 3) */
// @retail 0xfd410
long function_fd410(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;
	long result = NONE;

	if (attachment_index != NONE)
	{
		s_projectile_attachment_state *states =
			(s_projectile_attachment_state *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_projectile_attachment_state)) &&
			states[attachment_index].type == 3)
		{
			result = states[attachment_index].value;
		}
	}
	return result;
}

// @retail 0xfd460
void function_fd460(long projectile_index, long value)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;

	if (attachment_index != NONE)
	{
		s_projectile_attachment_state *states =
			(s_projectile_attachment_state *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_projectile_attachment_state)))
		{
			states[attachment_index].type = 3;
			states[projectile->attachment_index].value = value;
		}
	}
}

/* the difficulty scale of a projectile's speed */
// @retail 0xfd8b0
real function_fd8b0(long definition_index, long owner_index)
{
	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(definition_index)->flag_bits.difficulty_scaled))
	{
		if (owner_index == NONE)
			return projectile_difficulty_scale();
		return 1.5f;
	}
	return 1.0f;
}

// @retail 0xfa7b0
real function_fa7b0(long definition_index, real distance)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;
	real speed = definition->unknown17c * scale;

	if (speed > 0.0f)
		return distance / speed;
	return 0.0f;
}

// @retail 0xfd3c0
bool __stdcall function_fd3c0(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = (dword *)&projectile->flags;

	projectile->unknown160 = 1.0f;
	projectile->unknown158 = 1.0f;
	*flags &= ~8;
	function_b9a90(projectile_index);
	return true;
}

/* an iterator over the projectiles (object_list_iterator<projectile_datum>):
   the current one, then the object iterator */
struct s_projectile_iterator
{
	s_projectile *datum;
	s_type_f1af8e iterator;
};

/* the first projectile there is */
// @retail 0xfa9a0
bool __stdcall function_fa9a0(long *value)
{
	s_projectile_iterator iterator;

	function_bae80(&iterator.iterator, 0x20, 0);
	if (iterator.datum = (s_projectile *)function_baeb0(&iterator.iterator))
	{
		*value = iterator.iterator.object_index;
		return true;
	}
	return false;
}

/* the direction, distance and time to a target in a straight line */
// @retail 0xfa580
bool function_fa580(real speed, point3f const *origin, point3f const *target, vector3f *direction,
	real *distance, real *speed_out, real *time)
{
	vector3f vector;

	for (long component = 0; component < 3; ++component)
		vector.n[component] = target->n[component] - origin->n[component];

	real length = projectile_normalize(&vector);

	if (length == 0.0f)
		vector = *g_4687b0;

	real seconds = 0.0f;
	if (speed > 0.0001f)
		seconds = length / speed;
	*direction = vector;
	if (distance)
		*distance = length;
	if (speed_out)
		*speed_out = speed;
	if (time)
		*time = seconds;
	return true;
}

// MiniMax R (11-14): no lower score (3): the three differences are still the one schedule - retail completes the rotating
// flag's OR and store before the angle duplicate and the first axis load, this build hoists that load above the OR and
// sinks the store below the duplicate; putting the axis copy before the flag update measures 32 (the earlier round's
// "the axis first" order) and is reverted, so the body stands.
// MiniMax A (11-12): no new form, no lower score (3): the three differences are still the flag OR and its store around the fld st(0) and the axis.i load that retail makes after it; the angle declared after the flag store measures 10 and the axis through a pointer local measures 3 with the same code, so the body stands.
/* the rotation a spinning projectile makes each tick */
// Matched in a full build with stand-in SDK headers (was 3): the flag is set and cleared through a pointer to the
// flags word taken at the top (as in function_fd3c0), so the axis loads wait for the flag store as in retail.
// MiniMax R (11-16): no new form, no lower score (3): the flag OR and its store still straddle the angle duplicate the other way round and the first axis load still comes before the OR here and after it there; moving the flag against the axis and the trigonometry gives 32 each way.
// MiniMax A (11-14): no new form, no lower score (3): only the rotating flag's OR and store and the first axis load
// are in the other order; the frame, the length and every other instruction agree.
// MiniMax H (11-14): no new form, no lower score (3): the flag's OR and store still complete after this build hoists the axis's first word above them; copying the axis with memcpy gives the same bytes, and storing the rotation axis one component at a time measures 71.
// MiniMax D (11-14): no new form, no lower score (3): the axis load is still hoisted above the rotating-flag OR and store where retail writes the flag first; the flag written before the angle measures 10 and the axis copy before the flag 32, both worse.
// MiniMax B (11-13): no new form, no lower score (3): retail still completes the rotating-flag OR and its store before the angle duplicate and the first axis load, while this build hoists that load above the flag OR and sinks the store below the duplicate; the shared normalizer takes its vector by pointer, so the axis copy's address escapes and the store cannot move, and letting the helper read its parameter through its address would give retail's tail but score 11 because the squared terms then come out in i, j, k order.
// MiniMax H (11-12): no new form, no lower score (3): the flag OR and store still cross the angle duplicate and the first axis load differently - ours hoists the axis load above the flag store and sinks the store below the duplicate, retail does the opposite.
// MiniMax G (11-11): no new form, no lower score (3); the three differences are one schedule: retail completes the rotating-flag
// OR and its store before the angle duplicate and the first axis load, while this build hoists that load above the flag store and
// sinks the store below the duplicate; the axis stored through a pointer local, the three components copied in the other orders,
// the flag set through the bit-vector setter and the angle declared after the flag store all score 3 or higher.
// MiniMax H (11-11): no new form, no lower score (3); retail completes the rotating-flag OR and store before the angle duplicate and the first axis load, while ours still hoists that load above the flag store, so the two sides differ in the order of those two instructions alone.
// MiniMax R (11-10): no new form, no lower score (3); retail completes the rotating-flag OR and store before the angle duplicate and the first axis load, ours still hoists that load above the flag store, and the sixteen source forms tried this round all compile to the same two differences.
// MiniMax A (11-11): no new form, no lower score (3); the three differences are all one schedule: retail completes the
// rotating-flag OR and its store before the angle duplicate (`fld st(0)`) and before the rate load, ours loads the
// rate first and sinks the store below the duplicate. The rate read at each use, the angle written at each use and
// the flag store as a bitfield all keep our order (3), and the forms that put the store first (the flag before the
// angle, 22) cost more. The original body is kept.
// MiniMax I (11-10): no new form, no lower score (3); letting the axis local's address escape puts retail's flag order back but squares the components in i, j, k order instead of retail's k, j, i (14), spelling the magnitude in i, j, k order (14) or naming the squares (14) does not change that, and the copy-in written component by component gives 63.
// MiniMax H (11-04): no new form, no lower score; retail keeps the rotating-flag OR and store ahead of the first axis load and ours hoists that load above the flag store.
// MiniMax A (11-03): no new form, no lower score.
// MiniMax C (11-14): no new form, no lower score (3): the three differences are still one schedule - retail completes the rotating
// flag's OR and store before the angle duplicate and the first axis load, this build hoists that load above the OR and sinks the
// store below the duplicate; the frame, the 290-byte length and every other instruction agree.
// MiniMax C (11-15): no new form, no lower score (3): the copy of the axis is split on both sides - the first component's load
// comes early and its store after the sine, the other two load after the sine - so the only question is where the flag's OR and
// store sit around the angle duplicate, and the schedule follows the first component's load rather than the source order of the
// statements (the flag before the angle 10, the axis copy between the sine and the cosine 3, after both 21): the body stands.
// MiniMax S (11-15): no new form, no lower score (3): the copy of the axis is split on both sides of the sine, so the schedule follows the first component's load rather than the source order of the statements; only the flag's OR and store sit on the wrong side of the angle duplicate, and the shared normalizer in another unit keeps retail's order.
// score 3 (was 3): this round: the rate computed after the flag write scores 10, and the axis stored
// after both trigonometry calls scores 21 with a shorter body (283 bytes); both were reverted.
// score 3 (was 3): retail completes the rotating-flag OR and store before the angle duplicate and
// the first axis load; ours hoists that load above the flag store and sinks the store below the
// duplicate. Everything else agrees; only a normalizer in another unit keeps retail's order.
// This round: the tail was re-ordered nine ways (the axis first, the axis last, the trigonometry
// first, the flag first, the flag as a bitfield set, the rate first, the angle written at each use,
// the axis between the trigonometry calls, the flag last) scoring 32/21/21/10/3/3/34/3/32; a
// helper taking the axis by reference compiles identically (3), and the permuter's 72 tries in
// 339 s found nothing below 3.
// This round: letting the axis local's address escape (a pointer local at the caller, or the
// helper reading its parameter through its address) puts retail's flag order back but squares the
// components in i, j, k order instead of retail's k, j, i (14 and 11); the magnitude expression's
// order does not change that (11 three ways, 12 with named squares), and a helper taking the
// vector through a pointer to the pointer does not compile against its other two callers.
// score 3 (was 3): this round: retail keeps the rotating-flag OR and store ahead of the
// angle duplicate and the first axis load; ours still hoists that load above the flag
// store and sinks the store below the duplicate. The axis copy-in and the normalizer
// re-read as an array (the helper's v->n[] terms, and a local real *axis_values) leave
// the load hoisted (3, 3, 3; component stores through that pointer 68); the helper
// without the inline keyword leaves real calls (168, and 0xfa580 stops matching);
// __forceinline and a const pointer parameter change nothing (3, 3); a reference to the
// axis (all, copy only, normalize only) and a helper taking a reference parameter give
// 14/3/14/14; the flag through a dword pointer is 3 and through a pointer local does
// not compile.
// MiniMax I (11-15): no new form, no lower score (3): retail completes the rotating-flag OR and store before the angle duplicate and the first axis load, while this build hoists the axis load above the OR and sinks the store below the duplicate; the axis's address escapes into the shared normalizer.
// score 3 (was 3): the flag OR/store crosses the angle duplicate and first
// axis load differently. Forced inline, speed/axis/angle declarations, the
// first-product order and *= no change; shared normalize 14; j+(k+i) 14;
// k+(j+i) 18; j+k+i 10; direct first reciprocal with inverse before 18,
// without inverse 40, after first 3; flag before angle 22; sine before axis 3;
// axis before flag 32; axis memcpy 3; named flags 3. Retail's order is VC's
// when some local's address escapes (the axis load then waits for the flag
// store). Axis after sine/cosine 21; axis by components 71; double angle 3;
// named sine/cosine 3; dword OR 3; helper reading its parameter through its
// address 11 (flag order right, copy-in wrong).
// Further forms: shared output setter 81; shared input setter 68; both setters 90;
// complete normalizer input snapshots 163, with output/both setters 147/125;
// all squared terms named 3; plain array-index input copy 68.
// Round 2 of #1061: still 3 (same on the 535-source image). The rotation axis stored through a
// pointer local 3; the three components copied one by one, i/j/k order 71, k/j/i order 81; the flag
// set through bit_vector_set 9; the angle declared after the flag store 10; the axis declared and
// assigned separately 3. The three differences are unchanged: retail's flag OR and store precede the
// angle duplicate (`fld st(0)`) and the first axis load.
// Permuter (25 min on #1061, about 1180 variants): nothing below 3.
// MiniMax A (11-13): no new form, no lower score (3): retail completes the rotating-flag OR and store before the angle duplicate
// and the first axis load, while this build hoists the axis load above the flag OR and sinks the flag store below the duplicate;
// the shared normalizer takes its vector by pointer, so the axis copy's address escapes and the store cannot be reordered, and
// making that helper take the vector by reference changes nothing (0xfa580 still matches, 0xfbd40 stays 3). This round: an extra
// pointer local to the axis, used by the normalizer call or left unused, and the normalizer reading its parameter through its
// address, all keep the same three differences (3 each, with 0xfa580 still matching). This round: the axis copy through the
// existing vector3f_assign scores 81; a pointer local to the axis handed to the normalizer scores 14 (the flag order is still
// ours and the squares come out in i, j, k order instead of retail's k, j, i); both are reverted.
// This round: the normalizer reading its parameter through its address reproduces retail's tail exactly but scores 11, because
// the squared terms then come out in i, j, k order instead of retail's k, j, i; the form is reverted. This round: the axis copy
// between the sine and the cosine gives the same bytes (3); the flag assignment before the angle computation scores 10; the axis
// copy written as three dword casts scores 28 (the copy loses its `lea` and the store stays after the flag OR); the escape in the
// normalizer keeps the squared terms in i, j, k whatever order the source uses, so the tail and the squares cannot both be had.
// address, all keep the same three differences (3 each, with 0xfa580 still matching).
// MiniMax S (11-16): no new form, no lower score (3): the copy of the axis is still split on both sides of the sine, so the schedule follows the first component's load rather than the source order of the statements, and the flag's OR and store still sit on the wrong side of the angle duplicate; the normalizer's own body is in another unit and keeps retail's order there, the axis copy moved before the flag store measures 32, and a permuter run over the body (140 tries) found nothing below the three.
// MiniMax C (11-16): no new form, no lower score (3): retail's order is the rate multiply, the rotating flag's OR and store, the
// angle duplicate and then the axis copy with the trigonometry, so the only difference left is where the flag's OR and store sit
// around the angle duplicate; the axis is copied through the shared normalizer's pointer, which pins its memory home, and the flag
// store follows that copy instead of the source order of the statements.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (3): retail still holds the rotating flag's or and store together before the
// angle's duplicate and loads the axis's first component after them, where this build loads that component between the flag's
// read and its store; the copy's position in the source does not decide it (before the flag store measures 32, between the sine
// and the cosine is the same three) and a permuter run over the body found nothing below the three.
// MiniMax E (11-17): no new form, no lower score (3): re-measured, the three differences left are the schedule around the angle
// duplicate: retail does the rotating flag's OR and its store together before `fld st(0)` and loads the axis's first component
// after them, while this build loads that component between the flag's read and its store and sinks the store below the
// duplicate; where the axis copy stands in the source does not decide it (before the flag store measures 32, between the sine
// and the cosine is the same three), and the shared normalizer's own callers pin that helper.
// @retail 0xfbd40
void function_fbd40(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = (dword *)&projectile->flags;
	vector3f axis = projectile->angular_velocity;
	real speed = projectile_normalize(&axis);

	if (speed > 0.0001f)
	{
		real angle = speed * g_510c54->rate;

		*flags |= 1;
		projectile->rotation_axis = axis;
		projectile->rotation_sine = (real)sin(angle);
		projectile->rotation_cosine = (real)cos(angle);
	}
	else
	{
		*flags &= ~1;
		projectile->rotation_sine = 0.0f;
		projectile->rotation_cosine = 1.0f;
	}
}

/* a projectile's exported function values */
// @retail 0xfbe70
bool __stdcall function_fbe70(long projectile_index, long name, real *value, bool *active)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	bool result = true;
	real output;

	switch (name)
	{
	case 0xe000562:
		output = projectile->unknown158;
		break;
	case 0x6000564:
		output = TEST_FIELD_BIT(projectile->flags.unknown1) ? 1.0f : 0.0f;
		break;
	case 0xf000563:
		if (definition->maximum_range != 0.0f)
			output = projectile->distance_traveled / definition->maximum_range;
		else
			output = 0.0f;
		break;
	case 0x12000565:
		if (TEST_FIELD_BIT(projectile->flags.unknown8))
			output = 1.0f;
		else if (definition->unknown17c == 0.0f || definition->unknown180 == 0.0f)
			output = 1.0f;
		else
			output = PIN((projectile->distance_traveled - definition->unknown18c) * definition->unknown194, 0.0f, 1.0f);
		break;
	case 0x11000566:
		output = TEST_FIELD_BIT(projectile->flags.unknown3) ? 1.0f : 0.0f;
		break;
	default:
		result = false;
		break;
	}
	if (result)
	{
		*value = output;
		*active = output > 0.0f;
	}
	return result;
}

/* the point a projectile's target is aimed at: its node's marker, or the
   object's default marker */
// @retail 0xf86f0
void function_f86f0(s_projectile_target const *target, point3f *point)
{
	long object_index = target->object_index;
	s_projectile *object = PROJECTILE_GET(object_index);
	s_object_marker marker;

	if (target->node_index == NONE)
	{
		function_b8d30(object_index, 0x40000bd, &marker, 1, false);
		*point = marker.matrix.position;
		return;
	}

	byte *model = g_4e3b44[*(long *)(g_4e3b44[object->tag_index & 0xffff].bytes + 0x38) & 0xffff].bytes;
	long marker_name = *(long *)(*(byte **)(model + 0x6c) + target->node_index * 0x1c);
	s_object_marker markers[2];

	if (function_b8d30(object_index, marker_name, markers, 2, false) > 0)
	{
		*point = markers[0].matrix.position;
		return;
	}

	function_b8d30(object_index, 0x40000bd, &marker, 1, false);
	*point = marker.matrix.position;
}

/* moves a projectile that drifts with its velocity */
// @retail 0xfa100
void function_fa100(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(projectile->tag_index)->flag_bits.drifts))
	{
		vector3f displacement = projectile->linear_velocity;

		function_f8eb0(projectile_index, &displacement);
	}
}

/* the projectile type's per-tick update: its movement, plus what moved it */
// score 38 (was 38): Boolean argument byte spill and final call/add schedule differ; frame and vector homes agree.
// Direct moved expression 38; implicit flag conversion 38; double negation 38;
// guarded bool/byte flag 46/47; direct velocity fields 65; vector memcpy 38; vector names 38.
// @retail 0xf8de0
bool __stdcall function_f8de0(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	vector3f *velocity = &projectile->linear_velocity;
	vector3f displacement = *velocity;
	vector3f delta;
	bool moved;
	bool rotate;

	/* retail passes the rotate flag from a byte local's stack home */
	if ((!(projectile->unknownc1 & 1) || TEST_FIELD_BIT(projectile->flags.unknown14)) &&
		(rotate = TEST_FIELD_BIT(projectile->flags.unknown15),
			function_109a00(projectile_index, &delta, rotate, &displacement)))
	{
		moved = true;
	}
	else
	{
		moved = false;
	}
	function_f8eb0(projectile_index, &displacement);
	if (moved)
	{
		velocity->i += delta.i;
		velocity->j += delta.j;
		velocity->k += delta.k;
	}
	return true;
}

/* the response of a projectile to a material, or its parents' */
struct s_projectile_response_bounds
{
	real lower;
	real upper;
};

struct s_projectile_material_response
{
	word flags;
	short response;
	byte unknown04[0x10 - 0x4];
	short material_index;
	byte unknown12[2];
	/* the response that may take the place of the first one, and when */
	struct
	{
		short response;
		word flags;
		real chance_fraction;
		s_projectile_response_bounds angle;
		s_projectile_response_bounds velocity;
	} potential;
	byte unknown2c[0x34 - 0x2c];
	struct
	{
		short scale_effects_by;
		byte unknown02[2];
		real angular_noise;
		real velocity_noise;
	} effects;
	byte unknown40[0x48 - 0x40];
	struct
	{
		real initial_friction;
		byte unknown04[4];
	} penetration;
	struct
	{
		real parallel_friction;
		real perpendicular_friction;
	} reflection;
};

s_projectile_material_response g_547660;

// @retail 0xfd4c0
s_projectile_material_response *__stdcall projectile_get_material_response(s_projectile_definition const *definition,
	c_type_47f957 material_type)
{
	s_projectile_material_response *result = NULL;
	long response_count = definition->material_response_count;
	long i;

	while (!result && global_material_get(material_type.m_index))
	{
		for (i = 0; i < response_count; i++)
		{
			s_projectile_material_response *response = (s_projectile_material_response *)definition->material_responses + i;

			if (response->material_index == material_type.m_index)
			{
				result = response;
				break;
			}
		}
		material_type.m_index = *(short *)(global_material_get(material_type.m_index) + 8);
	}
	if (!result)
		result = &g_547660;
	return result;
}



extern vector3f *g_4687bc;
extern vector3f *g_4687a4;
extern short g_47d8e0;
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
void __stdcall function_b9b90(long object_index, bool disable);
void function_1883e0(long tag_index, bool ignore_distance, point3f const *point, c_type_47f957 element_index, c_type_47f957 entry_element_index,
	long index, long variant, long *first_value04, long *second_value04, long *first_value, long *second_value,
	long *first_value0c, long *second_value0c);
long function_1895f0(s_sound_position const *position, real scale, long tag_index);
void function_11bed0(s_location *location, point3f const *point);
dword vector3d_compress(vector3f const *vector);
void function_b75a0(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
void __stdcall function_b93b0(long parent_index, long object_index, short node_index);
vector3f *random_unit_vector(dword *seed, vector3f *result);
void __stdcall function_1e2930(long object_index, long actor_index);
void function_a83e0(long object_index, long parent_index, point3f const *point, short node_index,
	vector3f const *forward);

/* a copy of the effect parameter defaults (unknown_175bd0.cpp keeps its
   own inline) */
PRIVATE inline void projectile_effect_parameters_initialize(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->unknown18 = NONE;
	parameters->object_index = NONE;
	parameters->owner.unknown4 = NONE;
	parameters->owner.unknown0 = NONE;
	parameters->unknown34 = 0;
	parameters->owner.unknown8 = NONE;
	parameters->unknown38 = 0;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->unknown3c = 0;
	parameters->unknown30 = 0;
	parameters->color_a = 0xff808080;
	parameters->color_b = 0xff808080;
	parameters->source = 0;
}

/* pushes a projectile, and spins it at random by the push's strength */
// @retail 0xfa820
void function_fa820(long projectile_index, vector3f const *impulse)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (*(long *)((byte *)projectile + 0x14) == NONE)
	{
		vector3f_add(&projectile->linear_velocity, impulse, &projectile->linear_velocity);

		vector3f axis;
		random_unit_vector(&g_4e7408->unknown0, &axis);
		real spin = function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__);
		spin *= (real)sqrt(length_sq3f(impulse));

		vector3f rotation;
		vector3f_scale(&axis, spin * 1.5707964f, &rotation);
		vector3f *angular_velocity = &projectile->angular_velocity;
		angular_velocity->i = projectile->angular_velocity.i + rotation.i;
		angular_velocity->j = projectile->angular_velocity.j + rotation.j;
		angular_velocity->k = projectile->angular_velocity.k + rotation.k;
		function_fbd40(projectile_index);
		function_b9b90(projectile_index, false);
	}
}

/* the sound of a projectile's impact */
// @retail 0xfcdd0
void function_fcdd0(long definition_index, point3f const *point, vector3f const *forward)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	if (*(long *)((byte *)definition + 0x124) != NONE)
	{
		s_sound_position position = { 0 };
		s_location location = { 0 };

		function_11bed0(&location, point);
		position.position = *point;
		position.compressed_forward = vector3d_compress(forward);
		position.velocity = *g_4687a4;
		position.location = location;
		function_1895f0(&position, 1.0f, *(long *)((byte *)definition + 0x124));
	}
}

/* a projectile's detonation (or impact) effect at a point, facing out of
   the surface it hit */
// @retail 0xfcbc0
void function_fcbc0(long definition_index, point3f const *point, vector3f const *normal,
	s_effect_owner const *owner, bool attached, bool airburst)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	s_effect_marker markers[4];
	s_effect_parameters parameters;
	long effect_index;

	markers[3].position = *point;
	markers[2].position = *point;
	markers[1].position = *point;
	markers[0].position = *point;
	markers[0].forward = *normal;
	markers[1].forward = *g_4687bc;
	markers[2].forward = *g_4687b0;
	markers[3].forward.i = 0.0f - normal->i;
	markers[3].forward.j = 0.0f - normal->j;
	markers[3].forward.k = 0.0f - normal->k;
	markers[0].name = 0x700054c;
	markers[1].name = 0x70000c0;
	markers[2].name = 0x20000ca;
	markers[3].name = 0x8000550;
	if (attached)
		effect_index = *(long *)((byte *)definition + 0x114);
	else if (airburst)
		effect_index = *(long *)((byte *)definition + 0xf4);
	else
		effect_index = *(long *)((byte *)definition + 0xfc);

	projectile_effect_parameters_initialize(&parameters);
	parameters.tag_index = effect_index;
	parameters.marker_count = 4;
	parameters.markers = markers;
	parameters.flags = 4;
	if (owner)
		parameters.owner = *owner;
	effect_new_from_parameters(&parameters);
}

// MiniMax A (11-11): matches; the six selector outputs follow retail's order (effect 0, effect 1, effect 2,
// sound 0, sound 1, sound 2) in the parameters and in the NONE stores, and both call sites pass them in that
// order; retail reads them in eax, ecx, edx, esi, edi and ebp and null-tests them in that order.
PRIVATE inline void projectile_effect_parameters_reset_fd0e0(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->unknown18 = NONE;
	parameters->object_index = NONE;
	parameters->unknown34 = 0;
	parameters->unknown38 = 0;
	parameters->unknown3c = 0;
	parameters->owner.unknown4 = NONE;
	parameters->owner.unknown0 = NONE;
	parameters->owner.unknown8 = NONE;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->unknown30 = 0;
	parameters->color_a = 0xff808080;
	parameters->color_b = 0xff808080;
	parameters->source = 0;
	parameters->flags = 0;
}

/* the effects and sounds of an effects block's effect (+0x58), three of
   each, NONE without one:
   0x1883e0 gives sounds as its "first" values and effects as its "second"
   (retail passes the effect slots it reads back, the fifth argument, ecx
   and edx, as 0x1883e0's second_value04, second_value and second_value0c) */
// element_index is `short` (11-12, Fable lane 7 r153): its caller 0xfcea0 passes a 16-bit word and 0xa17d0 matches with it;
// this function still matches.
// @retail 0xfd740
void function_fd740(point3f const *point, byte const *effects, long index, short element_index,
	long *effect0, long *effect1, long *effect2, long *sound0, long *sound1, long *sound2)
{
	long effect_index = *(long const *)(effects + 0x58);

	if (effect_index != NONE)
	{
		function_1883e0(effect_index, false, point, c_type_47f957(g_47d8e0), c_type_47f957(element_index), index, 0, sound0, effect0,
			sound1, effect1, sound2, effect2);
		return;
	}
	if (effect0)
		*effect0 = NONE;
	if (effect1)
		*effect1 = NONE;
	if (effect2)
		*effect2 = NONE;
	if (sound0)
		*sound0 = NONE;
	if (sound1)
		*sound1 = NONE;
	if (sound2)
		*sound2 = NONE;
}

/* the same for what a projectile hit: ignoring distance for multiplayer
   objects the network owns. The three sounds come first (the stack
   arguments) and the three effects after them (ecx, edx and edi in retail) */
// MiniMax C (11-15): no new form, no lower score (69): retail's own layout is decoded - eax takes the projectile index, ecx, edx
// and edi take the three effect out-pointers, and the stack slots 1..7 take the point, the definition, the index, the element
// index and the three sound out-pointers; the NONE block is grouped (effect0, effect1, effect2, sound0, sound1, sound2) and the
// 0x1883e0 call interleaves the sounds and the effects. Declaring the parameters in that order and grouping the NONE block takes
// this function to 66, but the caller's setup then grows (0xfaa60 1234), so the form is reverted. What is left here is the
// register choice for the four register arguments (ours takes the projectile index in ecx and effect0 in eax where retail takes
// them in eax and ecx) and the projectile lookup, which this build sinks below the game-state test where retail keeps it above.
// Matched in a full build with stand-in SDK headers (was 69): the parameters are declared in retail's order (the three
// effect out-pointers first, then the stack arguments) and the NONE block is grouped as retail has it, the element index
// is a c_type_47f957 passed on as it is (the caller 0xfaa60 builds it from the material index; a class object lives in
// memory, so the call's block has one register candidate less and effect2 gets edi), and the projectile is read through
// a reference-bound local in the game-state test. The caller 0xfaa60 goes 1196 -> 1160.
// @retail 0xfd7d0
void function_fd7d0(long object_index, long *effect0, long *effect1, long *effect2, point3f const *point,
	byte const *effects, long index, c_type_47f957 element_index, long *sound0, long *sound1, long *sound2)
{
	long effect_index = *(long const *)(effects + 0x58);

	if (effect_index != NONE)
	{
		bool ignore_distance = false;

		if (object_index != NONE)
		{
			s_projectile *object = PROJECTILE_GET(object_index);
			s_projectile *const &kept = object;

			if (g_4e6948->state == 2 && g_4e6948->mode != 4 && *(long *)((byte *)kept + 0xd4) != NONE)
				ignore_distance = true;
		}
		function_1883e0(effect_index, ignore_distance, point, c_type_47f957(g_47d8e0), element_index, index, 0, sound0, effect0,
			sound1, effect1, sound2, effect2);
		return;
	}
	if (effect0)
		*effect0 = NONE;
	if (effect1)
		*effect1 = NONE;
	if (effect2)
		*effect2 = NONE;
	if (sound0)
		*sound0 = NONE;
	if (sound1)
		*sound1 = NONE;
	if (sound2)
		*sound2 = NONE;
}

/* sticks a projectile to what it hit; location is the hit's s_location, which the
   callers' declarations still type as a vector */
// @retail 0xfd560
void function_fd560(long projectile_index, long object_index, short node_index, point3f const *point,
	vector3f const *location)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	if (object_index != NONE && TEST_FIELD_BIT(definition->flag_bits.unknown3))
	{
		short attached_count = 0;

		for (long child_index = *(long *)((byte *)PROJECTILE_GET(object_index) + 0x10); child_index != NONE; )
		{
			s_projectile *child = PROJECTILE_GET(child_index);

			if (child->tag_index == projectile->tag_index && !TEST_FIELD_BIT(child->flags.unknown6))
			{
				child->unknown160 = 0.0f;
				child->unknown158 = 0.0f;
				attached_count++;
			}

			short maximum = *(short *)((byte *)definition + 0xe6);

			if (maximum && attached_count >= maximum)
			{
				*(dword *)&projectile->flags |= 0x80;
				break;
			}
			child_index = *(long *)((byte *)child + 0xc);
		}
	}

	function_b75a0(projectile_index, point, NULL, NULL, (s_location const *)location, false);
	function_b77d0(projectile_index, g_4687a4, g_4687a4);
	*(dword *)&projectile->flags |= 8;
	function_b9b90(projectile_index, true);
	if (object_index != NONE)
	{
		function_b93b0(object_index, projectile_index, (short)(node_index));

		s_projectile_header *header = &((s_projectile_header *)g_4e0300->data)[object_index & 0xffff];

		if ((1 << header->unknown00[3]) & 3)
		{
			s_projectile *parent = header->object;

			if (*(long *)((byte *)parent + 0x12c) != NONE && g_4f55d0->active)
				function_1e2930(projectile_index, *(long *)((byte *)parent + 0x12c));
		}
	}

	real seconds = 0.0f;

	if (TEST_FIELD_BIT(projectile->flags.unknown10))
		seconds = *(real *)((byte *)definition + 0x150);
	else if (TEST_FIELD_BIT(definition->flag_bits.unknown2))
		seconds = *(real *)((byte *)definition + 0xd8);

	real ticks = g_510c54->field_2_3 * seconds;

	if (ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x15c) = 1.0f / ticks;
	function_a83e0(projectile_index, object_index, point, node_index, location);
}

real function_30bf0(vector3f *v);

/* aims a falling projectile along an arc: the slowest speed that reaches
   the target, then the time to it at the speed used (high or low arc),
   falling back to the slowest arc when the speed can't reach it */
// Retail evidence for the spellings below, each needed for its bytes: the result flag is set first of all (its
// `mov bl, 1` is emitted ahead of the delta stores, 0xfa201); the world gravity is read through a named pointer
// declared between the horizontal root and delta.k; the scaled gravity is written out at its two tests and again
// where the arc is solved (retail tests the entry product at 0xfa1f5 and 0xfa219 and gives the solver's value the
// same register without a copy); `a` is declared ahead of the squared distance and b after the optimal time
// (retail forms `distance_squared * a` at 0xfa25e and `gravity * delta.k` in a's freed register at 0xfa28a);
// `2.0f * a` is written at both divisions (retail divides twice, 0xfa2af and 0xfa3de, with no reciprocal); the
// velocity goes through vector3f_scale with the inverse time passed directly, and its horizontal square is summed
// i first.
// @retail 0xfa1a0
bool function_fa1a0(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed)
{
	bool result = true;
	vector3f delta;

	delta.i = target->x - origin->x;
	delta.j = target->y - origin->y;

	real horizontal_squared = delta.j * delta.j + delta.i * delta.i;
	real horizontal = (real)sqrt(horizontal_squared);
	s_unknown_1eb550 *physics = g_51e9c4;
	delta.k = target->z - origin->z;

	bool has_gravity = !(0.0f > physics->unknown0 * gravity_scale) && physics->unknown0 * gravity_scale > 0.0f;

	if (has_gravity && (horizontal > 0.0001f || delta.k > 0.0001f))
	{
		real gravity = physics->unknown0 * gravity_scale;
		real a = gravity * gravity * 0.25f;
		real distance_squared = delta.k * delta.k + horizontal_squared;
		real discriminant_base = distance_squared * a * 4.0f;
		real root = -(real)sqrt(discriminant_base);
		real optimal_time = (real)sqrt(root * (-1.0f / (2.0f * a)));
		real b = gravity * delta.k;
		real minimum = b - root;
		real minimum_speed_value = 0.0f > minimum ? 0.0f : (real)sqrt(minimum);
		real chosen_speed;
		real time;
		bool found = false;

		if (minimum_speed)
			*minimum_speed = minimum_speed_value;

		if (forced_speed)
		{
			chosen_speed = *forced_speed;
		}
		else
		{
			chosen_speed = speed;
			if (time_scale)
			{
				real scale_value = *time_scale;

				if (scale_value > 0.0f)
				{
					real t = scale_value * optimal_time;

					if (0.001f > t)
						t = 0.001f;
					else if (t > optimal_time)
						t = optimal_time;

					real x = -(distance_squared / (t * t) + t * t * a);
					real needed = (real)sqrt(b - x);

					if (speed > needed)
						chosen_speed = needed;
				}
			}
		}

		if (chosen_speed >= minimum_speed_value)
		{
			real c = b - chosen_speed * chosen_speed;
			real discriminant = c * c - discriminant_base;

			if (0.0f > c && discriminant >= 0.0f)
			{
				real t2 = ((real)sqrt(discriminant) * (high_arc ? 1 : -1) - c) / (2.0f * a);

				if (t2 > 0.0f)
				{
					time = (real)sqrt(t2);
					found = true;
				}
			}
		}
		if (!found)
		{
			result = false;
			time = optimal_time;
			chosen_speed = minimum_speed_value;
		}

		vector3f velocity;

		vector3f_scale(&delta, 1.0f / time, &velocity);
		velocity.k += time * gravity * 0.5f;

		real horizontal_speed_value = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);

		real vertical = velocity.k;
		real path_distance = time * chosen_speed;

		if (function_30bf0(&velocity) == 0.0f)
		{
			result = false;
			velocity = delta;
			if (function_30bf0(&velocity) == 0.0f)
				velocity = *g_4687b0;
		}
		*direction = velocity;
		if (distance)
			*distance = path_distance;
		if (speed_out)
			*speed_out = chosen_speed;
		if (vertical_speed)
			*vertical_speed = vertical;
		if (horizontal_speed)
			*horizontal_speed = horizontal_speed_value;
		if (time_out)
			*time_out = time;
		return result;
	}
	return function_fa580(speed, origin, target, direction, distance, speed_out, time_out);
}

/* aims a projectile of a definition at a target: along an arc for
   projectiles that fall, in a line otherwise */
// @retail 0xfa6a0
bool function_fa6a0(long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *unknown2, real const *unknown3, real const *unknown4, bool unknown5, vector3f *direction, real *speed_out,
	real *time, real *distance, bool *linear)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real speed;
	bool result;

	if (!speed_override)
	{
		real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;

		speed = definition->unknown17c * scale;
	}
	else
	{
		speed = *speed_override;
	}

	if (TEST_FIELD_BIT(definition->flag_bits.gravity) && definition->gravity_scale > 0.0f)
	{
		result = function_fa1a0(speed, definition->gravity_scale, origin, target, unknown2, unknown3, unknown4,
			unknown5, direction, speed_out, time, distance, NULL, NULL);
		if (linear)
			*linear = false;
		return result;
	}
	result = function_fa580(speed, origin, target, direction, distance, speed_out, time);
	if (linear)
		*linear = true;
	return result;
}

struct s_collision_result_1697c0
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x1c - 0x14];
	s_location location;
	short unknown24;
	byte unknown26[2];
	union
	{
		vector3f normal;
		struct
		{
			vector3f normal;
			real distance;
		} plane;
	};
	byte unknown38[0x3c - 0x38];
	long unknown3c;
	long object_index;
	short unknown44;
	short node_index;
	byte unknown48[0x50 - 0x48];
	long unknown50;
	byte unknown54[0x58 - 0x54];
	byte unknown58;
	byte unknown59;
	short unknown5a;
};

bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
real function_30bf0(vector3f *v);
extern vector3f *g_4687ac;

/* whether a projectile's path to a point hits anything: the line from it,
   and for projectiles with a radius the two lines either side of it */
// @retail 0xfc030
bool function_fc030(long projectile_index, point3f const *point, s_collision_result_1697c0 *collision)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	point3f const *origin = &projectile->position;
	bool hit;
	{
		long ignore_object_index = projectile->ignore_object_index;
		vector3f vector;

		vector3d_from_points3d(origin, point, &vector);
		hit = function_1697c0(0x2480000f, origin, &vector, ignore_object_index, projectile_index, collision);
	}
	if (hit)
		return true;
	else
	{
		if (!(0.0001f > *(real *)((byte *)definition + 0xc8)) && projectile->unknownc4 != NONE)
		{
			vector3f side;
			vector3f delta;

			vector3d_from_points3d(origin, point, &delta);
			cross3f_staged(g_4687b0, &delta, &side);
			if (function_30bf0(&side) == 0.0f)
				side = *g_4687ac;

			point3f start;
			point3f end;
			point3f opposite_start;
			point3f opposite_end;

			point_offset_along_vector(&projectile->position, &side, *(real *)((byte *)definition + 0xc8), &start);
			point_offset_along_vector(point, &side, *(real *)((byte *)definition + 0xc8), &end);
			point_offset_along_vector(&projectile->position, &side, -*(real *)((byte *)definition + 0xc8), &opposite_start);
			point_offset_along_vector(point, &side, -*(real *)((byte *)definition + 0xc8), &opposite_end);
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&start, &end, &vector);
				if (function_1697c0(0x4800008, &start, &vector, ignore_object_index, NONE, collision))
					return true;
			}
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&opposite_start, &opposite_end, &vector);
				if (function_1697c0(0x4800008, &opposite_start, &vector, ignore_object_index, NONE, collision))
					return true;
			}
		}
		return false;
	}
}

void function_1763a0(point3f const *point, vector3f const *direction, s_effect_marker *markers,
	vector3f const *normal);
long function_189fe0(s_sound_request const *request, long tag_index);

/* the effects and sounds of an effects block (a material's response) at
   a point */
// MiniMax G (11-11): no new form, no lower score (4); only the four register arguments of the 0xfd740 call differ, and that
// callee's own parameter order belongs to another file, so the four instructions cannot be moved from this body.
// MiniMax H (11-11): no new form, no lower score (4); only the four register arguments of the 0xfd740 call differ, and that callee's own parameter order is in another file.
// MiniMax R (11-10): no new form, no lower score (4); only the four register arguments of the 0xfd740 call differ, and that callee's own parameter order is not this lane's to change.
// MiniMax A (11-11): no new form, no lower score (4); the only four differing instructions are the register
// arguments of the 0xfd740 call: retail passes the effect index 1 in ecx, the effect index 2 in edx, the sound 0 in
// esi and the sound 1 in edi, ours passes the same four addresses in ebx, edi, esi and edx. That choice is 0xfd740's
// own convention (it null-tests its outputs in the order eax, ecx, edx, esi, edi, ebp), so it cannot be moved from
// this file. BLOCKED-BY 0xfd740.
// MiniMax I (11-10): no new form, no lower score (4); only the four register arguments of the 0xfd740 call differ, and that callee's own parameter order is not this lane's to change.
// MiniMax H (11-04): no new form, no lower score; the four register arguments of the 0xfd740 call follow that callee's own parameter order, which this lane may not change.
// MiniMax A (11-03): no new form, no lower score.
// score 4 (was 4): only the four register arguments of the 0xfd740 call differ: retail passes
// effect index 1 in ecx, effect index 2 in edx, sound 0 in esi and sound 1 in edi, ours passes
// the same four addresses in ebx, edi, esi and edx; that choice comes from 0xfd740's own body.
// This round: nothing in this file changes it; the call site keeps retail's argument order and
// the callee's own parameter order is not this lane's to change. BLOCKED-BY 0xfd740.
// score 4 (was 4): this round: retail's 0xfd740 takes its six selector outputs
// in the order (effect index 0, sound 2, effect index 1, effect index 2,
// sound 0, sound 1), the first two on the stack and the last four in ecx, edx,
// esi and edi; our callee takes them in the order (effect index 0, sound 0,
// effect index 1, sound 1, effect index 2, sound 2) and reads the last four
// from esi, edi, ebx and edx. The four addresses are the same set, so only
// the registers and their order differ; matching them needs the callee's
// parameter order changed, which is not ours to change. BLOCKED-BY 0xfd740.
// score 0 (was 4): only the register arguments of the 0xfd740 call differ (retail
// passes the first sound in esi, the second effect in ecx, the second sound in edi
// and the third effect in edx; ours ebx/edi/esi/edx), set by that callee's own body.
// BLOCKED-BY 0xfd740. NUMBEROF loop bounds 17; parameter defaults in the effects
// file's order 14; request filled in 0x1895f0's order 10; scale and audible bits
// before the rest 4.
// Coordinated selector output-parameter orders (original roles 0..5): 024135/042135 3;
// 024315/042315/014325/032145 4; 041235/021435 3. Definition and both
// callers changed together; every order restored because gains are at most one.
// Caller body: separate unsigned ordinals 4; array names/order combinations 4/4/4;
// both plain pointer walks with array names/order combinations 114/114/114/114.
// Round 2 of #1061: re-measured 4 (the four lea lines before `call 0xfd740`; every other instruction, the two loops
// and the request fill agree). Retail 0xfd740 (a callee of this file, not touched here) takes its selector outputs in
// eax (a stack argument loaded at entry), ecx, edx, esi, edi and ebp and null-tests them in that order at 0xfd783-0xfd7b5;
// the caller's register choice (ecx = effect 1 at esp+0xa4, edx = effect 2 at +0xa8, esi = sound 0 at +0x94, edi = sound 1
// at +0x98) is that callee's own convention, so nothing in this body moves it. BLOCKED-BY 0xfd740.
// MiniMax A (11-11): matches; 0xfd740's six selector outputs now follow retail's order (effect 0, effect 1,
// effect 2, sound 0, sound 1, sound 2) in its parameters, in its NONE stores and at both of its call sites,
// which fixes the four register arguments of this call; 0xfd740 matches with it and 0xfd0e0 goes 29 -> 25.
// index is `short` (11-12, Fable lane 7 r153): 0xa17d0 loads the word field for it with `xor edx, edx; mov dx` and matches;
// this function still matches.
// @retail 0xfcea0
void function_fcea0(long effects_index, point3f const *point, vector3f const *direction,
	s_effect_owner const *owner, short index, vector3f const *normal)
{
	byte *effects = g_4e3b44[effects_index & 0xffff].bytes;
	long sounds[3];
	long effect_indices[3];
	s_location location;
	long i;

	function_11bed0(&location, point);
	function_fd740(point, effects, 0xf, index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1],
		&sounds[2]);
	for (i = 0; i < NUMBEROF(effect_indices); i++)
	{
		long effect_index = effect_indices[i];

		if (effect_index != NONE)
		{
			s_effect_marker markers[6];
			s_effect_parameters parameters;

			function_1763a0(point, direction, markers, normal);
			projectile_effect_parameters_initialize(&parameters);
			parameters.markers = markers;
			parameters.tag_index = effect_index;
			parameters.marker_count = 6;
			parameters.flags = 4;
			if (owner)
				parameters.owner = *owner;
			effect_new_from_parameters(&parameters);
		}
	}
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_4687a4;
			position.location = location;
			request.location.unknown02 = 0;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.audible = 1;
			request.location.requested_audible = 1;
			request.location.unknown08 = 0;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			request.object_index = NONE;
			request.platform_playback = NONE;
			function_189fe0(&request, sound_index);
		}
	}
}

/* a projectile's detonation effects and sounds at a point, attached to an
   object's node when it stuck to one */
// MiniMax R (11-10): no new form, no lower score (115); the frame and the extent agree, but the point's home and the selector call's registers still follow 0xfd740, which is not one of this lane's functions.
// MiniMax I (11-10): no new form, no lower score (115); the frame and the extent agree, and the point's home and the 0xfd740 selector call's registers still follow that callee, which is not one of this lane's functions.
// MiniMax H (11-04): no new form, no lower score; the selector call's registers and the point's lifetime follow the unmatched 0xfd740 in this file.
// MiniMax A (11-03): no new form, no lower score.
// score 115 (was 115): frame 0x150 and extent agree; point EBX/EDI, zero lifetime and selector call registers differ.
// Round 196: array-size bounds, unsigned shared ordinal and distinct unsigned ordinals 148 each;
// word index 115; long node 148; both widths 115 (kept); both widths with array bounds
// or separate ordinals 115 each. Every declaration coordinated; original loop bodies retained.
// Round 212: chained defaults 119; early loop ordinal 188; outer effect storage 153;
// defaults/ordinal 187; defaults/storage 157; ordinal/storage and all three 206;
// aggregate defaults with ordinal/storage 206. Native zero and point lifetimes remain.
// Existing request builder 251; direct spatial output 201; builder with point snapshot 250;
// point/direction/both snapshots 195/210/235; defaults before markers 189;
// matched sibling request-store order 120. Original body and all call roles restored.
// Attachment bitfield/word/complete conditional results 190/188/192; attachment/all
// overrides after selector 121/176; bitfield/complete conditional attachment after
// selector 163/179; all overrides with word result after selector 175. Restored.
// Coherent workspace names 115; paired-table initialization loop 249; sound-table
// reads at use 115; names with loop/reads 249/115; loop with reads and all three 249;
// separate direct-counter table initialization loops 249. Original body restored.
// Round 408: native definition pointer/reference with neither, fallback, alternate
// or both tag snapshots 115 each. Original record layout and body restored.
// Round 30: BLOCKED-BY 0xfd740: its unmatched body takes a pointer argument in EBX, so ours
// cannot keep retail's zero in EBX across that call (the point then takes EBX). Flag-bit
// member for both `|= 4` 115 (same code); tag before the flag 115 (same code); markers
// before the scales 115; compression before the point copy 117; velocity copy first 178.
// Round 22 (m3 lane 15): NUMBEROF bounds 115 (retail's `jb` in both loops; positional count unchanged); dword
// counter 115; sound index read at each use 115; sibling 0xfcea0's request order with NUMBEROF 120; sound records
// at function scope 115. Retail pushes the 16-bit material raw to 0xfd740 where ours zero-extends it for that
// callee's `long` parameter: BLOCKED-BY 0xfd740 for its parameter width as well as its EBX argument.
// Round 34 (m3 lane 11): first difference (+0xd) is still that convention: retail passes 0xfd740 four register
// pointers (EDI, ESI, EDX, ECX) and keeps the point in EDI, ours five (EBX too) with the point in EBX; retail's
// caller 0xa1df0 zero-extends the word before the call, so retail's raw push fits a 16-bit callee parameter.
// No trial: the callee is contributor code.
// Round 36 (m3 lane 11): the alternate tag (+0xec) in a named local 149; the final tag (+0x144) in a named
// local 150. Root of the 0xfd740 convention: retail's 0xfd740 keeps the tag index in EBX for 0x1883e0, which
// takes it there only with its 4th/5th parameters as c_type_47f957 (0x1883e0's note). With that form, 0x188180's
// call and the 0xfd740/0xfd7d0 call sites converted (diagnostic, reverted) this is 29 (0x1883e0 matches, 0xfd740
// 49 -> 8): BLOCKED-BY 0x1883e0 (its class form is held by src/impacts.cpp and the 0xfd740/0xfd7d0 call sites).
// What then remains: the raw 16-bit index push, 0xfd740's output order, `jb` bounds, the zero-store order.
// Round 47 (m3 lane 13, fast): NUMBEROF bounds 115 again (both loops `jb`; the effect loop sits one line off);
// markers and parameters at function scope 153; the final tag stored into the parameters before its NONE test
// 116; the sound records cleared before the effect records 121; the attachment stores with the flag last 115.
// The sound loop's point and velocity copies hold their source pointer in ECX/EAX where retail uses EAX/ECX, so
// the copy stores come out in the other order; same allocation cause as the BLOCKED-BY 0xfd740 entry.
// Round 229: one done exit/exclusive arms with a twice-used selected effect result,
// native unsigned ordinal and aggregate table defaults: 115/177/115/177/121/183/121/183.
// Original exits, result reads, defaults and whole executable source restored; point/zero/selector homes remain.
// Round 2 of #1061: logic walk against retail, no behaviour difference found: location from the
// point, six NONE stores, markers from the direction/normal, default parameters, `attached` stores flags 1, the
// object index and the word node index (retail loads a word), scales, markers, count 6, the selector call (the
// index pushed as a raw dword where ours zero-extends the word), the alternate-tag early return with flags |= 4,
// the unsigned-compared effect loop (`jb`), the final tag after flags |= 4, and the sound loop (point copy,
// compressed forward, velocity, location, scale 1.0, bits 0x11, NONE playback, zero source/marker/variant).
// Everything left is allocation around 0xfd740's five register pointer arguments (ours) against retail's four
// (point in EDI, zero in EBX), so it stays BLOCKED-BY 0xfd740, which this lane does not touch. No new form tried.
// Permuter (25 min on #1061, about 340 variants): 111 only with the flag set through an int temporary and the
// sound index declared apart; the plain forms in it (tag before flag, unsigned index, declaration order) stay 115.
// Matched in a full build with stand-in SDK headers (was 11): the definition pointer is read after the six NONE
// stores, the effect parameters are reset by a file-local copy of the initialiser whose stores are in retail's
// order, and the three loops are bounded by NUMBEROF of their arrays.
// @retail 0xfd0e0
void function_fd0e0(long definition_index, real scale_a, real scale_b, vector3f const *direction,
	point3f const *point, vector3f const *normal, word index, bool attached, long object_index,
	long node_index, bool alternate)
{
	long sounds[3];
	long effect_indices[3];
	s_location location;
	long i;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	byte *definition = g_4e3b44[definition_index & 0xffff].bytes;
	function_11bed0(&location, point);
	{
		s_effect_marker markers[6];
		s_effect_parameters parameters;

		function_1763a0(point, direction, markers, normal);
		projectile_effect_parameters_reset_fd0e0(&parameters);
		if (attached)
		{
			parameters.flags = 1;
			parameters.object_index = object_index;
			parameters.unknown18 = node_index;
		}
		parameters.scale_a = scale_a;
		parameters.markers = markers;
		parameters.scale_b = scale_b;
		parameters.marker_count = 6;
		function_fd740(point, definition, 0xf, index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1],
			&sounds[2]);
		if (alternate && *(long *)(definition + 0xec) != NONE)
		{
			parameters.flags |= 4;
			parameters.tag_index = *(long *)(definition + 0xec);
			effect_new_from_parameters(&parameters);
			return;
		}
		for (i = 0; i < NUMBEROF(effect_indices); i++)
		{
			if (effect_indices[i] != NONE)
			{
				parameters.tag_index = effect_indices[i];
				effect_new_from_parameters(&parameters);
			}
		}
		parameters.flags |= 4;
		if (*(long *)(definition + 0x144) != NONE)
		{
			parameters.tag_index = *(long *)(definition + 0x144);
			effect_new_from_parameters(&parameters);
		}
	}
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_4687a4;
			position.location = location;
			request.location.unknown02 = 0;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.audible = 1;
			request.location.requested_audible = 1;
			request.location.unknown08 = 0;
			request.object_index = NONE;
			request.platform_playback = NONE;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			function_189fe0(&request, sound_index);
		}
	}
}

struct s_match_globals;
extern s_match_globals *g_4e0348;

/* a random real between two bounds */
PRIVATE __forceinline real projectile_random_range(real lower, real upper)
{
	real random = function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* the root of an object's parents */
PRIVATE inline long projectile_object_root(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = *(long *)((byte *)PROJECTILE_GET(object_index) + 0x14);
	}
	return root;
}

// MiniMax A (11-12): no new form, no lower score (296): retail expands the speed update 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in ebp, a body the rules forbid writing out by hand, so the pool and tag homes, the speed update schedule and the seat-bit tests stand.
/* the projectile type's new callback: its target, lifetime, range,
   attachment, starting velocity and spin, whether it starts under water,
   and the seat flags of the unit that fired it */
// MiniMax I (11-20): no new form, no lower score (296): retail still expands the matched speed setter 0xfbfd0 inline after
// the 0xfbd40 call and keeps index * 12 in ebp, so this body is 66 bytes short of retail's 1261 and the pool, tag and
// seat-bit homes behind that expansion differ: BLOCKED-BY 0xfbfd0.
// MiniMax I (11-19): no new form, no lower score (296): retail still expands the matched speed setter 0xfbfd0 inline after the 0xfbd40 call (this body is 66 bytes short of retail's 1261) and holds index * 12 in ebp where this build keeps it in eax, so the pool, tag and seat-bit homes behind that expansion differ.
// MiniMax R (11-16): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in EBP, so this body is 66 bytes short of retail's 1261 and the pool, tag and seat-bit homes behind that expansion differ.
// MiniMax A (11-14): no new form, no lower score (296): retail expands 0xfbfd0 into this body while this build calls
// it, so the body is 66 bytes short of retail's 1261 (BLOCKED-BY 0xfbfd0), and retail takes the model table's entry
// before the collision subtraction where this build takes the subtraction first.
// MiniMax H (11-14): no new form, no lower score (296): retail still expands the matched speed setter inline and this build still calls it; inlining it here was measured before at 313 with a longer body, and the model table's entry is still taken after the collision subtraction.
// MiniMax D (11-14): no new form, no lower score (296): retail still takes the model table entry before the collision subtraction where this build takes the subtraction first, and the two push their arguments in the other order.
// MiniMax B (11-13): no new form, no lower score (296): retail takes the model table's entry before the collision subtraction where this build takes the subtraction first, and the two then push their arguments in the other order; the frame's locals differ as well, so the block would have to be respelled together.
// MiniMax H (11-12): no new form, no lower score (296); retail expands the speed update 0xfbfd0 inline after the
// 0xfbd40 call and keeps index * 12 in EBP from entry, and that body is another lane's finished code which this
// lane may not write out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax G (11-11): no new form, no lower score (296); retail expands the speed update 0xfbfd0 inline after the
// 0xfbd40 call and keeps index * 12 in EBP from entry, and that body is another lane's finished code which this lane
// may not write out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax I (11-11): no new form, no lower score (296): retail expands the speed update 0xfbfd0 after the 0xfbd40 call and keeps index * 12 in EBP, and that body is another lane's finished code here, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax H (11-11): no new form, no lower score (296); retail expands 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in EBP, a body this lane may not write out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax S (11-10): no new form, no lower score (296): retail expands 0xfbfd0 after the 0xfbd40 call and holds index * 12 in EBP, a body this lane may not write out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax A (11-10): no new form, no lower score (296): retail expands 0xfbfd0 inline after the
// 0xfbd40 call and holds index * 12 in ebp, a body the rules forbid writing out by hand, so the
// pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax R (11-10): no new form, no lower score (296): retail expands 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in EBP, a body the rules forbid writing out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand.
// MiniMax D (11-10): no new form, no lower score (296).
// MiniMax C (11-14): no new form, no lower score (296): retail expands 0xfbfd0 after the 0xfbd40 call (the pool and the tag
// re-read and the final speed), this build calls it, so the body is 66 bytes short and everything after the call is shifted;
// writing that body out here would copy another function's code: BLOCKED-BY 0xfbfd0.
// MiniMax I (11-15): no new form, no lower score (296): retail expands 0xfbfd0 inline after the 0xfbd40 call while this build calls it, so the body is 66 bytes short and everything after the call is shifted; writing that body out here would copy another function's code.
// MiniMax S (11-15): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in EBP, a body the rules forbid writing out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand: BLOCKED-BY 0xfbfd0.
// MiniMax E (11-20): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after
// the 0xfbd40 call and holds index * 12 in EBP, a body the rules forbid writing out by hand: BLOCKED-BY 0xfbfd0.
// score 265 (was 280): Uniform bit_vector_set on flags (bits 1, 8, 15) and object_flags (bits 3, 16, 17),
// vector3f_add_scaled velocity update, and plane_distance_to_point water plane test (plain confirmed 265, +0xb,
// 1211/1261 B, aligned 150 -> 96, masked 110 -> 64). Earlier 280 (was 296): Retail's separate seat-bit tests agree.
// The pool and projectile slot homes still differ at +0x5 where the speed update stays a call.
// Earlier 296 (was 307): A larger reduced image including 0xfaa60 reproduced the full score.
// The four-source reduced image allocated registers differently and scored higher.
// Round 2 of #1061: statement-by-statement walk against retail: no behaviour difference (every
// store, test, call and constant agrees); the differences are structural. (1) retail's callee list is
// only 0xfbd40 and 0xfd8b0: it expands 0xfbfd0 after the 0xfbd40 call (pool and tag re-read, final speed
// when object_flags bit 3 else initial speed), which written out here gives 230 at retail's 1261 bytes but is not kept: it copies another function's body without a match, so the call stays. (2) retail
// reads the tag once at entry into EDI (definition local). (3) it reads the timer bounds straight from
// the definition (frame 4, not 0xc) and tests flag bit 2 with shr/test (TEST_FIELD_BIT). (4) under water
// is one `under_water = true` under `&& (!(water & 0x80) || 0 > dot)`, then bit_vector_set (the
// `mov bl, 1; test bl, bl` pair). Scores on the 535-source image: definition local + inline speed update
// reading the tag again 303; + single-store water 262; + timer/flag form 230 (all with the written-out speed update; with the call instead, 296, kept). Not kept: speed
// update through the definition local 328 (311 with the water form), a second pool fetch like an inline
// expansion (D,P) 314 / 310, seat tests as a word-bitfield view (retail's two shr/test) 246 at 1275
// bytes, 0x190 stored from `speed` 215 at 1243 bytes (retail recomputes the product); named
// object_flags bits 16/17, flags.unknown8 = false, a pool local with the root helper taking it, and
// operand swaps of the speed product and the plane dot product all leave 230.
// Left: retail loads the pool into EDX first and keeps index * 12 in EBP (ours keeps the pool in EBP, no
// index * 12 as the speed update reads through ESI); retail reloads the tag for 0xfd8b0 where ours keeps
// a copy; ours keeps NONE in a register for the 16-bit stores/compare where retail has immediates;
// the speed product's operand order and the 0x190 store before the `and [esi+0x12c], 0xfffffeff` RMW;
// the plane dot product's operand order; retail's two separate object_flags RMWs (0x10000, 0x20000)
// where ours merges to one `or 0x30000`; retail's two separate seat-bit tests where ours has `test dl, 6`.
// Earlier rounds (before the definition was read once):
// HELD (MiniMax C, 11-01): 0xfbfd0 marked `inline` (it is @Banshee64's finished code,
// #9, so it waits for their OK) with a definition local at entry gives 304: the speed update expands where
// retail expands it, the definition goes to EDI and the body is retail's 1261 bytes; the definition local
// without the inline is 380. On that 304 form: retail keeps the pool pointer in EDX from the entry to the
// owner loop and re-reads the projectile's tag for the 0xfd8b0 call, where ours keeps the tag in EAX and
// re-loads the pool global inside the loop (differs from +0x5). A pool local with the root helper taking
// the pool 302; typed field stores and a byte-cast tag read 304; the permuter's best (294 reduced, 293
// full) needs a `volatile` cast, which is not allowed.
// Earlier score 315 (was 315): retail expands the speed update inline after the 0xfbd40 call, keeping
// index * 12 in EBP from entry and the definition in EDI; ours calls it, so the offset is never
// kept and the entry differs at +0xb. Marking 0xfbfd0 `inline` expands it but scores 369.
// Earlier (315): frame 4 agrees; pool/input and tag receiver allocation differ at +0xb.
// Speed update is still called instead of expanded; 1226/1261 bytes.
// Native flag tests 380; complete water result 375; both 380; plain velocity-component
// loop 364 fast, 360 plain (kept); loop/flags 381; loop/water 364; all three 381;
// chained target initialization with all three 381. Unchanged reduced control 375.
// Complete object/tag/both observations 550/332/735; shared scaled addition 364;
// with tag/object/both observations 344/523/715; initial setter on complete graph 713;
// retained entry tag identity 396. Tag observations alone kept, plain 332; others restored.
// Round 266: actual current-root parent result with live/cached tags, native
// water expression and inline/forced combinations 334/334/375/375 twice;
// live-tag root graph with shared initial-speed publication 348. Original
// parent helper, callback, speed observations and every call restored.
// Round 173: actual input-record fields with object pointer/reference and ordinary/forced
// root expansion 332 each; consistently cached tag on those four graphs 360 each.
// Four earlier slot-observation explorations score 484 and are excluded for overlap risk.
// Original input accesses, receiver graph, tag observations and root declaration restored.
// Round 226: native object-header/tag-instance entry observations and shared speed publication,
// seven subsets 484/383/383/358/447/411/339; full graph with native tag reference 339.
// Original body restored; slot/input allocation and speed-update expansion remain.
// Round 397: full unit-word observations 354; retained unit receiver 352; both 352;
// word/speed, receiver/speed and all three 388/392/387; both unit forms with shared
// scaled addition 351, with reused speed 364. Original callback restored; entry slot/input
// allocation and speed-update expansion remain.
// Round 402: native projectile timer/ownership/forward field observations, seven subsets,
// all 332; complete native fields with both twelve-byte library copies 332. Restored;
// slot/input allocation and expanded speed update remain, frame four agrees.
// Round 294: Entry ticks/arming-ticks/speed storage, seven nonempty subsets, all 332;
// all with owner-index storage 332. All producers and the complete callback restored;
// frame four agrees, slot/input allocation and speed-update expansion remain.
// Round 222: shared zone predicate 346, with shared scaled sum 332; both library copies tie each
// form. Shared zone with cached tag, with/without scaled sum or copies, 381 each. Original
// body/include restored; slot/input allocation and speed-update expansion remain.
// Lane 14 r16: BLOCKED-BY 0xfbfd0 (contributor code): retail expands it inline after 0xfbd40, which
// keeps index * 12 in EBP and the definition in EDI from entry. A definition local at entry 364
// (EDI as retail, 1176 bytes), with the bitfield test 395, with `(flags >> 2) & 1` 363; that last
// with `inline` on 0xfbfd0 (diagnostic only, not kept) 313 at 1248 bytes. Body restored.
// Round 34 (m3 lane 11): the unit's seat bits copied with the existing word_flags_set on the +0xc0 word 315 (kept:
// the tail is now retail's `shr dl; test dl, 1` and unmerged `or/and byte ptr` exactly; byte_flags_set 332, same
// code as the if/else). On that: the unit word read at each use in the seat test 347 (still `test, 6`); both seat
// tests through TEST_FIELD_BIT 333 (retail's separate byte shifts appear, in BL/DL, 1243 bytes); a definition local
// at entry for every use 380; the definition flag through flag_bits.unknown2 347; as `(flags >> 2) & 1` 315 (same
// code). Still BLOCKED-BY 0xfbfd0 (contributor) for retail's inline copy and its EBP-held index * 12.
// Round 36 (m3 lane 11): the water test with one `under_water = true` under `&& (!(water & 0x80) || 0 > dot)`
// 315 (same code); the under-water flag through bit_vector_set(&object_flags, 3, under_water) 344 (retail's
// exact `mov bl, 1; test bl, bl` single-store block, but two fewer instructions ahead of the missing 0xfbfd0
// expansion); with a definition local at entry 364; with the single assignment 344.
// Y488: actual attachment result/random bounds/timer bounds subsets
// 344/328/328/307/328/330/309; all with shared initial speed 362.
// Keep only the twice-used timer-bound pair, plain/full 307; other forms restored.
// Y492: complete timer selectors combined/inverted/equality-first/conditional
// 339/339/305/339; each with completed attachment result 348/348/346/348.
// The two-point equality-first lead is below retention; all restored.
// Entry frame/slot/tag homes and speed-update expansion remain.
// MiniMax A (11-13): no new form, no lower score (296): retail expands 0xfbfd0 into this body while this build calls it, so the
// body is 66 bytes short of retail's (BLOCKED-BY 0xfbfd0).
// MiniMax C (11-15): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after
// the 0xfbd40 call and keeps index * 12 in ebp, and that expansion is the one body this lane may not write out, so
// the 66 missing bytes and the pool, tag and seat-bit homes behind them stand.
// MiniMax S (11-16): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after the 0xfbd40 call and holds index * 12 in ebp, a body the rules forbid writing out by hand, so the pool and tag homes, the speed update's schedule and the seat-bit tests stand: BLOCKED-BY 0xfbfd0.
// MiniMax C (11-16): no new form, no lower score (296): retail expands the matched speed setter 0xfbfd0 inline after the 0xfbd40
// call and keeps index * 12 in ebp, a body this lane may not write out by hand, so the 66 missing bytes and the pool, tag and
// seat-bit homes behind them stand: BLOCKED-BY 0xfbfd0.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (296): retail still expands the matched speed setter 0xfbfd0 inline after the
// 0xfbd40 call and keeps index * 12 in ebp, a body this lane may not write out by hand, so the 66 missing bytes and the pool,
// tag and seat-bit homes behind them stand: BLOCKED-BY 0xfbfd0.
// MiniMax E (11-17): no new form, no lower score (296): re-measured this round; retail still expands the matched speed setter
// 0xfbfd0 inline after the 0xfbd40 call and keeps index * 12 in ebp, a body this lane may not write out by hand, so the 66
// missing bytes and the pool, tag and seat-bit homes behind them stand: BLOCKED-BY 0xfbfd0.
// MiniMax E (11-19): no new form, no lower score (296; a reduced image built for this function alone measures 359, its
// layout differing): retail still expands
// the matched speed setter 0xfbfd0 inline after the 0xfbd40 call and keeps index * 12 in ebp, a body this lane may not
// write out by hand, so the missing bytes stand; the first difference is in the prologue, where this build keeps the
// global pointer in ebp and retail keeps it in edx: BLOCKED-BY 0xfbfd0.
// MiniMax R (11-20): re-checked, no new form and no lower score (296): this build masks the index after loading the table base where retail masks it first and scales it with shl, and the flag is set with a load, an or and a store where retail sets it in place against [esi + 0x12c].
// Round 467: typed owner header 296, seat bitfields 280, both 280, source platform
// field 296, header and platform 296, seat and platform 280, all three 280, and
// all three with the typed destination platform field 280. Kept the shared header
// and datum views at 280 plain (1211 B). The seat tests now shift and test both
// bits separately, with the original calls and stores. The slot and tag homes
// still differ where retail expands the speed update.
// Early owner/type/weapon-and-seat rejection in all seven subsets, plus separate weapon and seat guards, all 342.
// NOT kept: the 1227-byte forms raise the score and keep the pool in EBP. The speed update stays out of line.
// M3 lane 14 r178 (h2m fast with 0xfaa60 in the image: a one-address image builds every variant at 342; control
// 280, masked aligned rows 58). Diagnostic only (the setter is contributor code, and `inline` on an existing helper
// is match-only): `inline` on 0xfbfd0 gives 322 here but 37 masked rows (left: the entry's pool load, NONE held in a
// register for the word stores, the speed product's and the plane dot's operand orders, the 0x190 store ahead of
// the `and` on +0x12c, the 0x20000 set merged into the 0x10000 store), and 0xfaa60 then expands the setter too
// (retail calls it there; 1146 -> 1171), so retail's copy needs a per-site expansion. Forms: object_flags bits 16
// and 17 through the existing bit_vector_set 294 (1191 B); the 0x100 clear as `flags.unknown8 = false` 280; the
// 0x16c / 0x190 accesses through the declared members 280; the velocity add through vector3f_add_scaled 280; the
// water byte through a cluster pointer 280 (the 280s the same code). BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 7 r253 (fast screens with 0xfaa60 in the image; control 280, 149 rows differing when the listings are
// aligned): the water plane test through the existing plane_distance_to_point on the plane's four reals 280 (aligned
// 148: the k and j products take retail's plane-first order, the i product turns centre-first); both speed products
// written definition first 280 (same code); both together 280; the attachment count named for the loop bound 280; the
// cluster index declared ahead of the under-water flag 280 (same code each). Past +0x5 every difference follows
// retail's expansion of 0xfbfd0 after the 0xfbd40 call (index * 12 in EBP from entry, the pool global re-read into EDI
// there, so the owner tail reads `[edi + 0x44]`; NONE as immediates); the owner tail matches instruction for
// instruction 50 bytes on. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 4 r291 (fast screen with 0xfaa60, 0xfbfd0, 0xfbd40 and 0xfd8b0; control 280): reference-bound forms: the
// definition pointer as `*const &` 280, the forward vector as `vector3f const &` 280, the +0x16c scale bound by `real
// const &` for both speed products 280, the owner index bound to its data field 280 (same code each); the projectile
// pointer as `*const &` 340 (1261 B: the datum slot is read again at every use). Retail reads the tag again for 0xfd8b0
// because its root walk uses EAX, where ours keeps the entry tag there. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 8 r266 (fast screens with 0xfaa60 and 0xf8eb0; control 280, 149 rows differing when the listings are aligned,
// 51 with registers and offsets masked): the 0x190 store from `speed` 279 (1195 B; retail recomputes the product);
// that with the velocity add through vector3f_add_scaled 279 (same code); the water plane's three products written
// centre first 280 (same code); the owner index named at entry for the root call and the owner test 327 (1245 B, the
// prologue changes; aligned 121, masked 79), with the `speed` store as well 343. The allocator ranks both speed
// products' operands equal, so the stable order keeps the definition's load first where retail loads the
// projectile's first. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 14 r190 (fast screens with 0xfaa60 and 0xf8eb0; control 280). Lead, not kept (a second path to the same
// object): the definition taken from its own fresh lookup, `PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)
// ->tag_index)`, declared ahead of the projectile or after it 263/263 (first +0xb: the pool global goes to EDX at entry
// and the tag is read again for the 0xfd8b0 call, both as retail; the definition then declared bare ahead of the
// projectile with no second lookup 280). Forms: object_flags bits 16 and 17 as named one-bit members set in turn
// 280 (still one merged `or`); the water test's centre through a typed member at +0x30 280; the velocity add through
// the forward member 280; the tag in a named local for the definition and the 0xfd8b0 call 280 (the 280s the same
// code). BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 6 r284 (fast screens with 0xfaa60 1146, 0xfbfd0, 0xfbd40 and 0xfd8b0 MATCH; control 280). Retail keeps the
// index * 12 in EBP from the entry for its copy of the speed setter (the pool read again there), so EBP is not free for
// the pool and NONE as in ours; this file inlines only functions marked `inline`, and retail calls the setter from
// 0xfaa60, so its copy here needs the setter's owner. Forms: the two equal timer arms joined with `||` 361 (1175 B);
// the attachment scan's index as `long` 280 (1195 B); the forward pointer declared ahead of `speed` 280 (same code);
// the cluster table read from the global at each use 280 (same code); the random-range selection as a conditional
// expression 286. BLOCKED-BY 0xfbfd0. Body unchanged.
// The typed object attachment block and tag group score 280. Scanning to a match or exhaustion scores 277.
// The unit eligibility helper scores 280. Testing the returned root, with or without that helper, scores 272.
// NOT kept: the emitted parent walk retests its terminal handle after the loop. Retail proceeds to the header.
// Refetching the datum after both updates scores 347, retaining its header 342, retaining its slot number 347.
// GB r67 (35 fast trials across 3 batches + 1 plain full-LTCG confirmation; 280 -> 265, kept): using existing
// bit_vector_set uniformly across all 6 flag sites (projectile->flags bits 1, 8, 15 and projectile->object_flags
// bits 3, 16, 17) + existing vector3f_add_scaled for the velocity add + existing plane_distance_to_point in the water
// plane test drops 280 -> 265 plain (1211/1261 B, first diff +0x5 -> +0xb, aligned 150 -> 96, masked 110 -> 64,
// hunks 37 -> 31; all 28 matched peers and 3 layout flippers MATCH). Recovers retail's prologue pool load into EDX,
// tag reload for 0xfd8b0, 92 consecutive exact insns across random/ticks/arming, in-place `and [esi+0x12c], 0xfffffeff`
// before the cluster load, plane-first k/j/i water dot products, and unmerged 0x10000/0x20000 object_flags stores.
// Other trials: bit_vector_set bit 8 alone 311 (1163 B, rolls velocity loop), all flags bit_vector_set alone 314
// (1163 B), flags ptr 282, object_flags ptr 280, unrolled velocity 279, short component loop 316, initial_speed /
// speed_scale locals 278/277, water if/else staged or plane_distance_to_point 278/278, clusters ptr 280, owner unit->
// 293, seat ptr 280, attachments ptr 282, root named parent_object_index or for-loop 280; bit 8 + unroll/vas 279,
// + bits 16/17 262, + water if/else pdp 259, bits 16/17 + unroll 261 (1223 B, + pdp 261/276), uniform all-bv +
// if/else pdp or staged 260 (1210 B, al 100/102). Still BLOCKED-BY 0xfbfd0 for the remaining 50 B and index*12 in EBP.
// M3 lane 5 r293 (reduced-image screens with 0xfbfd0, 0xfbd40 and 0xfd8b0 MATCH, 0xfaa60 1115, 0xf8eb0 982; control 265 at 1211 B):
// the record's typed members for +0x140/+0x15c/+0x164/+0x16c/+0x188/+0x18c/+0x190 265 (same code); the water byte as
// `char` tested `!= NONE` and `>= 0` 265; the forward vector as `&projectile->forward` 265 (same code); the owner's
// seat and platform reads through `unit` 278 (1198 B); the random timer product with the scale first 265 (same code).
// The whole 50-byte gap sits at the 0xfbd40/0xfbfd0 calls. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 14 r202 (fast screens with 0xfbfd0, 0xfbd40 and 0xfd8b0 MATCH, 0xfaa60 1115; control 265 at 1211 B): the +0x190
// speed stored from the `speed` local 272 (1195 B); the owner index named once ahead of the root lookup and used for
// both reads 264 (1213 B, the prologue's first instruction then differs); the cluster table and plane table read
// through the global at each use 265 (same code); the speed local with the early owner name 272 (1197 B); the early
// owner name with the global read at each use 264. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 11 r213 (fast screens with 0xfbfd0, 0xfbd40 and 0xfd8b0 MATCH, 0xfaa60 1115; control 265 at 1211 B, aligned
// 96, masked 42): both timer tests as `1.0f <= ticks` 265 (same code); the forward pointer as `vector3f const *` 265
// (same code); the owner type test as `header->type == 0` 273 (1203 B); `long cluster_index` 236 (1207 B) but masked 42
// -> 46, and retail tests the cluster as a word (`cmp ax, 0xffff`, then `movsx`): positional only, not kept; under_water
// assigned from the condition 265 (1210 B, aligned 101); the cluster pointer re-measured 265; the cluster table in a
// named local 265; the bsp global read at each use 265; the water test against `(byte)NONE` 265 (the same code each).
// BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 4 r314 (fast screens with 0xfaa60, 0xfbfd0, 0xfbd40 and 0xfd8b0; control 265 at 1211 B, 47 aligned rows): the
// speed setter's call moved to the end, after the owner block, 261 (1214 B; retail does that update right after the
// 0xfbd40 call, so not kept); the +0x16c scale through a field pointer for its store and both speed products 265, the
// pointer taken only for the two products 265, the definition's speed factor through a field pointer 265 (the same
// code each: the products still load the definition first); the object pool read into a local after the setter's
// call or right after the 0xfbd40 call (retail's place), used for the owner block's header lookup, 261/261 (1214 B):
// the read sinks into the owner block and the data member is read again after the root walk, 52 aligned rows, so
// the drop is positional only. BLOCKED-BY 0xfbfd0. Body unchanged.
// M3 lane 13 r208 (fast screens with 0xfbfd0, 0xfbd40 and 0xfd8b0 MATCH, 0xfaa60 1115, 0xf8eb0 982; control 265 at
// 1211/1261 B). MATCH, applied by machine 3 under the finished-code rule: a byte match of this function, confirmed by the fast
// check and by a full check (12613 matched against main's 12612, nothing lost, this function gained), with three
// parts together, all three now in the code below:
// (1) `inline` on the definition of the contributor's finished 0xfbfd0 (this file is built /Ob1, so only an inline
// function is expanded; retail expands it after the 0xfbd40 call here and calls it in 0xfaa60). 0xfbfd0 stays
// byte-identical and 0xfaa60 still calls it, but 0xfaa60 moves 1115 -> 1168 (4796 B against 4828; aligned rows 714 ->
// 711: its XMM zero no longer lives across that call). With (1) alone this function is 133 at retail's 1261 B,
// first difference +0x282, 19 aligned rows.
// (2) the cluster's water byte read through a cluster pointer at each of its three uses
// (`byte *cluster = clusters + cluster_index * 0xb0;` then `cluster[0x70]`) in place of the named `water` local:
// retail forms the cluster pointer with an add, keeps the table in EDI and the byte in AL; with (1) and (2) the count
// is 4 (the same with the cluster table in a named local as well). A named water local read through the cluster
// pointer stays 133, with the table named too 133.
// (3) the definition taken ahead of the projectile pointer
// (`definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);` first): the two speed
// products then load the projectile's scale first as retail does. Operand-rank reading: both loads tie in the last
// sort and keep the first sort's order, which follows the two pointers' numbers (the pointer referenced later
// leads); swapping the products' operands in the source is the same code (133 / 4).
// Other forms on (1)+(2): the definition declared first but assigned after the projectile 4; the tag index in a
// local for the definition alone MATCH (the same code as (3)), used for the 0xfd8b0 call as well 328 (1275 B).
// Without (1): (2)+(3) 264, (2) alone 264, (3) alone 265 (all 1211 B), so nothing of it is kept here.
// @retail 0xf8200
bool __stdcall function_f8200(long projectile_index, byte const *data, long unused)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	bit_vector_set((dword *)&projectile->flags, 1, true);
	projectile->target.object_index = NONE;
	projectile->target.node_index = NONE;
	projectile->action = 0;
	*(short *)((byte *)projectile + 0x132) = g_47d8e0;
	*(vector3f *)((byte *)projectile + 0x134) = *g_4687b0;
	*(long *)((byte *)projectile + 0x140) = projectile_object_root(*(long const *)(data + 0x60));
	*(real *)((byte *)projectile + 0x188) = 1.0f;
	*(short *)((byte *)projectile + 0x1a8) = NONE;
	*(short *)((byte *)projectile + 0x1aa) = 0;
	*(real *)((byte *)projectile + 0x16c) = function_fd8b0(projectile->tag_index, *(long const *)(data + 0x5c));

	if (*(real *)(((byte *)definition) + 0x184) == *(real *)(((byte *)definition) + 0x188))
	{
		*(real *)((byte *)projectile + 0x18c) = *(real *)(((byte *)definition) + 0x184);
	}
	else
	{
		*(real *)((byte *)projectile + 0x18c) =
			projectile_random_range(*(real *)(((byte *)definition) + 0x184), *(real *)(((byte *)definition) + 0x188));
	}

	real ticks;

	if (TEST_FIELD_BIT(definition->flag_bits.unknown2))
		ticks = g_510c54->field_2_3 * *(real *)(((byte *)definition) + 0xd4);
	else if (*(real *)(((byte *)definition) + 0xd4) == *(real *)(((byte *)definition) + 0xd8))
		ticks = g_510c54->field_2_3 * *(real *)(((byte *)definition) + 0xd4);
	else
		ticks = projectile_random_range(*(real *)(((byte *)definition) + 0xd4), *(real *)(((byte *)definition) + 0xd8)) *
			g_510c54->field_2_3;
	if (ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x15c) = 1.0f / ticks;

	real arming_ticks = g_510c54->field_2_3 * *(real *)(((byte *)definition) + 0xcc);

	if (arming_ticks >= 1.0f)
		*(real *)((byte *)projectile + 0x164) = 1.0f / arming_ticks;

	projectile->attachment_index = NONE;
	for (short i = 0; i < definition->object.attachments.count; i++)
	{
		if (((s_tag_reference const *)((byte const *)definition->object.attachments.address + i * 0x18))->group_tag == 'cont')
		{
			projectile->attachment_index = i;
			break;
		}
	}

	real speed = *(real *)((byte *)projectile + 0x16c) * definition->unknown17c;
	vector3f *forward = (vector3f *)((byte *)projectile + 0x70);

	vector3f_add_scaled(&projectile->linear_velocity, forward, speed, &projectile->linear_velocity);
	*(real *)((byte *)projectile + 0x190) = *(real *)((byte *)projectile + 0x16c) * definition->unknown17c;
	bit_vector_set((dword *)&projectile->flags, 8, false);

	bool under_water = false;
	short cluster_index = *(short *)((byte *)projectile + 0x2c);

	if (cluster_index != NONE)
	{
		byte *bsp = (byte *)g_4e0348;
		byte *cluster = *(byte **)(bsp + 0xa0) + cluster_index * 0xb0;

		if (cluster[0x70] != 0xff)
		{
			byte *plane = *(byte **)(bsp + 0x68) + (cluster[0x70] & 0x7f) * 0x18;
			point3f *center = (point3f *)((byte *)projectile + 0x30);

			if (*(short *)(plane + 2) != NONE &&
				(!(cluster[0x70] & 0x80) ||
				0.0f > plane_distance_to_point((plane3f const *)(plane + 4), center)))
			{
				under_water = true;
			}
		}
	}
	bit_vector_set((dword *)&projectile->object_flags, 3, under_water);

	function_fbd40(projectile_index);
	function_fbfd0(projectile_index);
	bit_vector_set((dword *)&projectile->object_flags, 16, true);
	bit_vector_set((dword *)&projectile->object_flags, 17, true);
	*(point3f *)((byte *)projectile + 0x198) = *(point3f const *)(data + 0x1c);
	*(long *)((byte *)projectile + 0x1a4) = NONE;

	long owner_index = *(long const *)(data + 0x60);

	if (owner_index != NONE)
	{
		long root = projectile_object_root(owner_index);
		s_object_header_datum *header = &((s_object_header_datum *)g_4e0300->data)[root & 0xffff];

		if ((1 << header->type) & 1)
		{
			s_object_common_datum *unit = header->object;
			long weapon_index = *(long *)((byte *)unit + 0x3e8);

			if (weapon_index != NONE &&
				(TEST_FIELD_BIT(unit->flag1) || TEST_FIELD_BIT(unit->carried_by_platform) ||
					weapon_index == *(long *)((byte *)unit + 0x3e4)))
			{
				bit_vector_set((dword *)&projectile->flags, 15, true);
				word_flags_set((word *)((byte *)projectile + 0xc0), 2,
					TEST_FIELD_BIT(header->object->carried_by_platform));
				word_flags_set((word *)((byte *)projectile + 0xc0), 1,
					TEST_FIELD_BIT(header->object->flag1));
				((s_object_common_datum *)projectile)->platform_index = header->object->platform_index;
			}
		}
	}
	return true;
}

real function_17c900(short function_type, real input);
real game_time_get_seconds(void);
real magnitude3d(vector3f const *v);

struct s_projectile_aim_angles
{
	real yaw;
	real pitch;
};

static __forceinline void projectile_aim_direction_from_angles(vector3f *out, s_projectile_aim_angles const *angles)
{
#if GAME_BUILD
	double cosine_pitch = cos(angles->pitch); /* unrounded, as on retail's float unit */
	out->i = (real)(cos(angles->yaw) * cosine_pitch);
	out->j = (real)(sin(angles->yaw) * cosine_pitch);
#else
	real cosine_pitch = (real)cos(angles->pitch);
	out->i = (real)cos(angles->yaw) * cosine_pitch;
	out->j = (real)sin(angles->yaw) * cosine_pitch;
#endif
	out->k = (real)sin(angles->pitch);
}

static inline real projectile_pin_real(real value, real minimum, real maximum)
{
	return value < minimum ? minimum : (value > maximum ? maximum : value);
}

/* where a guided projectile aims: its target's point, led by the target's
   velocity, then wobbled around the line to it or wandering */
// @retail 0xf87f0
void function_f87f0(long projectile_index, point3f *aim_point)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	s_projectile_target *target = &projectile->target;
	point3f *center = (point3f *)((byte *)projectile + 0x30);
	point3f arg_0e6828;
	vector3f to_target;

	function_f86f0(target, &arg_0e6828);
	vector3d_from_points3d(center, &arg_0e6828, &to_target);

	real distance = normalize3d(&to_target);

	if (*(real *)((byte *)definition + 0x198) > 0.0f)
	{
		real speed = magnitude3d(&projectile->linear_velocity);

		if (speed > 0.0001f)
		{
			vector3f target_velocity;

			function_ba1d0(target->object_index, &target_velocity, NULL);

			real target_speed = function_30bf0(&target_velocity);
			real time = distance / speed;
			time = projectile_pin_real(time, 0.0f, 2.0f);
			real lead = *(real *)((byte *)definition + 0x198) * target_speed;
			lead *= time;
			lead = projectile_pin_real(lead, 0.0f, 2.0f);

			point_offset_along_vector(&arg_0e6828, &target_velocity, lead, &arg_0e6828);
		}
	}

	if (TEST_FIELD_BIT(definition->flag_bits.unknown9) && distance > 0.0001f)
	{
		vector3f axis;

		cross3f_staged(g_4687b0, &to_target, &axis);
		function_30bf0(&axis);

		real time = game_time_get_seconds();
		real angle = time * 6.5f;
		real amount = projectile_pin_real(distance * 0.05f, 0.0f, 2.0f);
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);

		rotate_vector_170d70(&axis, &to_target, sine, cosine);
		point_offset_along_vector(&arg_0e6828, &axis, amount, aim_point);
		return;
	}
	else if (!TEST_FIELD_BIT(definition->flag_bits.unknown7))
	{
		vector3f offset;

		vector3d_from_points3d(&arg_0e6828, center, &offset);

		real range = magnitude3d(&offset);
		real amount;

		if (range > 10.0f)
			amount = 0.8f;
		else if (range > 2.0f)
		{
			amount = (range - 2.0f) * 0.1f;
			amount = projectile_pin_real(amount, 0.0f, 0.8f);
		}
		else
			amount = 0.0f;

		long ticks = g_510c54->game_time;
		real time_a = (real)((ticks + (projectile_index >> 16) * 3) & 0xffff) * g_510c54->rate;
		real yaw = function_17c900(10, (real)((ticks + (projectile_index >> 16) * 7) & 0xffff) * g_510c54->rate * (1.0f / 3.0f)) * 6.2831855f;
		s_projectile_aim_angles angles;
		angles.pitch = 3.1415927f - function_17c900(10, time_a * (1.0f / 3.0f)) * 1.5707964f;
		angles.yaw = yaw;
		vector3f wander;
		projectile_aim_direction_from_angles(&wander, &angles);
		point_offset_along_vector(&arg_0e6828, &wander, amount, aim_point);
		return;
	}
	*aim_point = arg_0e6828;
}

void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
bool __stdcall function_bc1d0(long object_index, point3f const *point, long ignore_unit_index);
struct s_damage_owner;
void function_bc190(long object_index, s_damage_owner *owner);
void __stdcall function_a84e0(long projectile_index, short *material_index, vector3f const *vector, dword flags);
void __stdcall function_1ca690(long object_index, void const *data, short a, short b, long c);
point3f *function_b9dd0(long object_index, point3f *result);
real function_259a0(dword *seed);
void contrail_update(long contrail_index, bool detach, real dt);
void object_widgets_new(long object_index);
extern point3f *g_468788;

/* damage.cpp's damage event and its owner (the fields read here) */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

struct s_type_1e6529
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	byte unknown58[0x78 - 0x58];
	real unknown78;
	c_type_47f957 material_index; /* constructed NONE, the store retail has ahead of each 0xd6660 call */
	short unknown7e;
	void const *unknown80;
	byte unknown84;
	byte unknown85[3];
};

void function_d6660(s_type_1e6529 *data, long definition_index);
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
long __stdcall function_d6c80(s_type_1e6529 *data, long ignore_object_index);

/* the down probe for a surface under a detonation (0x45326c) */
vector3f const g_45326c[1] = { { 0.0f, 0.0f, -1.0f } };

/* detonates a projectile: (once) its sound, contrail, direct and area
   damage, impact or airburst effects, and the effects of the material
   under it */
// Matched (#2043): the stuck-children centre summed per component (z as `center.z + child`) and the scale started at
// 1.0f at the top of the block, divided by the definition's stuck limit after the loop; see the comment in the block.
// @retail 0xfc330
void __stdcall function_fc330(long projectile_index, bool detach_contrail, real contrail_time)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(projectile->flags.unknown12))
		return;

	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	byte *definition_bytes = (byte *)definition;
	bool attached = false;
	long attached_parent = NONE;
	bool airburst = true;
	real damage_scale = *(real *)((byte *)projectile + 0x188);

	bit_vector_set((dword *)&projectile->flags, 12, true);
	if (TEST_FIELD_BIT(definition->flag_bits.unknown3) && !(TEST_FIELD_BIT(projectile->flags.unknown6)) &&
		*(long *)((byte *)projectile + 0x14) != NONE)
	{
		byte *parent = (byte *)PROJECTILE_GET(*(long *)((byte *)projectile + 0x14));
		long stuck_count = 0;

		if (!(TEST_FIELD_BIT(((s_object_flags_10a const *)parent)->bit2)))
		{
			for (long child_index = *(long *)(parent + 0x10); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.unknown6)))
					stuck_count++;
				child_index = *(long *)((byte *)child + 0xc);
			}
		}

		if (*(parent + 0xaa) == 0 && *(short *)(definition_bytes + 0xe6) && (short)stuck_count > *(short *)(definition_bytes + 0xe6) &&
			!(*(long *)(parent + 0x13c) != NONE && g_4e6948->state == 1))
		{
			/* the scale starts at 1 and is divided by the definition's stuck limit (+0xe6) after the loop; with the centre summed per
			   component (z as `center.z + child`), this gives retail's operand order in the adds and the scale */
			real inverse = 1.0f;
			point3f center = *g_468788;

			for (long child_index = *(long *)(parent + 0x10); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.unknown6)))
				{
					if ((short)stuck_count <= *(short *)(definition_bytes + 0xe6))
					{
						point3f child_position;

						bit_vector_set((dword *)&child->flags, 6, true);
						bit_vector_set((dword *)&child->flags, 12, true);
						child->unknown158 = 0.0f;
						child->unknown160 = 0.0f;
						function_b9dd0(child_index, &child_position);
						center.x += child_position.x;
						center.y += child_position.y;
						center.z = center.z + child_position.z;
					}
					else
					{
						dword *seed = &g_4e7408->unknown0;

						child->unknown158 = function_259a0(seed) * child->unknown158;
						child->unknown160 = function_259a0(seed) * child->unknown160;
					}
					stuck_count--;
				}
				child_index = *(long *)((byte *)child + 0xc);
			}

			inverse /= (real)*(short *)(definition_bytes + 0xe6);

			center.x *= inverse;
			center.y *= inverse;
			center.z *= inverse;
			attached_parent = *(long *)((byte *)projectile + 0x14);
			/* the projectile leaves its parent: retail passes the projectile
			   index in ebx (0xfc5a6 loads it from the first argument) */
			function_b9a90(projectile_index);
			{
				point3f prior_position = *(point3f *)((byte *)projectile + 0x64);
				function_b75a0(projectile_index, &center, NULL, NULL, NULL, false);
				function_bc1d0(projectile_index, &prior_position, *(long *)((byte *)projectile + 0x14));
			}
			attached = true;
		}
	}

	point3f position;
	vector3f forward;
	vector3f up;

	function_b9dd0(projectile_index, &position);
	function_b9fc0(projectile_index, &forward, &up);
	if (*(long *)(definition_bytes + 0x124) != NONE)
	{
		s_sound_position sound_position;

		sound_position.position = position;
		sound_position.compressed_forward = vector3d_compress(&forward);
		sound_position.velocity = *g_4687a4;
		sound_position.location = *(s_location *)((byte *)projectile + 0x28);
		function_1895f0(&sound_position, 1.0f, *(long *)(definition_bytes + 0x124));
	}
	if (detach_contrail)
	{
		long contrail_index = function_fd410(projectile_index);

		if (contrail_index != NONE)
			contrail_update(contrail_index, false, g_510c54->rate - contrail_time);
	}

	if (g_4e6948->mode != 4)
	{
		long damage_index;

		if (TEST_FIELD_BIT(projectile->flags.unknown10))
			damage_index = *(long *)(definition_bytes + 0x160);
		else if (attached)
			damage_index = *(long *)(definition_bytes + 0x130);
		else
			damage_index = *(long *)(definition_bytes + 0x10c);

		long object_index = attached ? attached_parent : *(long *)((byte *)projectile + 0x14);

		if (object_index != NONE && damage_index != NONE)
		{
			s_type_1e6529 data;

			function_d6660(&data, damage_index);
			data.unknown84 = (*(definition_bytes + 0x128) & 0x3f) | 0x80;
			data.scale = damage_scale;
			data.flags |= 0x1008;
			function_b9fc0(projectile_index, &data.direction, NULL);
			function_b9dd0(projectile_index, &data.position);
			data.origin = data.position;
			data.unknown7e = *(short *)((byte *)projectile + 0x1a8);
			function_bc190(projectile_index, &data.owner);
			function_d7b80(&data, object_index, NONE, NONE, NONE, NULL);
		}
	}

	c_type_47f957 material_index(*(short *)((byte *)projectile + 0x132));
	real probe_length = *(real *)(definition_bytes + 0x134);
	dword effect_flags = 0;

	if (probe_length == 0.0f || *(long *)((byte *)projectile + 0x14) != NONE || (projectile->unknownc1 & 1))
	{
		airburst = false;
	}
	else
	{
		material_index = c_type_47f957(g_47d8e0);
		for (dword i = 0; i < 1; i++)
		{
			s_collision_result_1697c0 collision;
			vector3f vector;
			vector3f const *probe = &g_45326c[i];

			vector.i = probe->i * probe_length;
			vector.j = probe->j * probe_length;
			collision.unknown24 = NONE;
			vector.k = probe->k * probe_length;
			if (function_1697c0(0x2480000f, &position, &vector, projectile_index, NONE, &collision))
			{
				material_index = c_type_47f957(collision.unknown24);
				airburst = false;
				break;
			}
		}
	}

	long effect_index;

	if (attached)
		effect_index = *(long *)(definition_bytes + 0x114);
	else if (airburst)
		effect_index = *(long *)(definition_bytes + 0xf4);
	else
		effect_index = *(long *)(definition_bytes + 0xfc);

	s_projectile *current = PROJECTILE_GET(projectile_index);
	s_effect_owner owner;

	owner.unknown4 = *(long *)((byte *)current + 0xc8);
	owner.unknown0 = *(long *)((byte *)current + 0xc4);
	owner.unknown8 = *(short *)((byte *)current + 0xc2);
	if (!(material_index == c_type_47f957(NONE)) && !(TEST_FIELD_BIT(projectile->flags.unknown9)))
	{
		bit_vector_set((dword *)&projectile->flags, 9, true);
		effect_flags = 4;
		function_fcea0(projectile->tag_index, &position, &forward, &owner, material_index.m_index,
			(vector3f const *)((byte *)projectile + 0x134));
	}
	if (effect_index != NONE)
	{
		if (attached)
			effect_flags |= 2;
		else
			effect_flags |= 1;
		function_fcbc0(projectile->tag_index, &position, &forward, &owner, attached, airburst);
	}
	if (*(long *)(definition_bytes + 0x124) != NONE)
		effect_flags |= 8;
	switch (g_4e6948->mode)
	{
	case 2:
	case 4:
		break;
	default:
		if (effect_flags)
			function_a84e0(projectile_index, &material_index.m_index, (vector3f const *)((byte *)projectile + 0x134), effect_flags);
		break;
	}

	if (g_4e6948->mode != 4)
	{
		long area_index;

		if (attached)
			area_index = *(long *)(definition_bytes + 0x11c);
		else if (TEST_FIELD_BIT(projectile->flags.unknown10))
			area_index = *(long *)(definition_bytes + 0x158);
		else
			area_index = *(long *)(definition_bytes + 0x104);

		if (area_index != NONE)
		{
			s_type_1e6529 data;
			function_d6660(&data, area_index);
			data.unknown84 = *(definition_bytes + 0x128) & 0x3f;

			s_projectile *object = PROJECTILE_GET(projectile_index);

			data.owner.object_index = *(long *)((byte *)object + 0xc8);
			data.owner.player_index = *(long *)((byte *)object + 0xc4);
			data.owner.team = *(short *)((byte *)object + 0xc2);
			data.scale = damage_scale;
			object_get_root_location(projectile_index, &data.location);
			data.origin = position;
			data.position = position;
			data.direction = forward;
			data.unknown7e = *(short *)((byte *)projectile + 0x1a8);
			function_d6c80(&data, NONE);
		}
	}
	object_widgets_new(projectile_index);
	function_1ca690(projectile_index, &position, 3, *(word *)(definition_bytes + 0xe4), 1);
}

/* the projectile object type (0x467f28): its name, group tag, datum size,
   its callbacks, the base object type (0x4678e8) and itself. The four slots
   that hold 0x175f40 (an empty function folded with c_game_engine::v10) and
   the base type are left NULL. */
void function_17c880(long contrail_index);
extern s_record_pool *g_4ea944;
s_object *function_badc0(long object_index, dword type_mask);
real function_1e9700(short row);
real magnitude3d(vector3f const *v);
vector3f *function_11d000(vector3f const *v, vector3f *out);
bool function_1897c0(long local_player_index, long unit_index, long tag_index, s_location const *location,
	point3f const *origin, vector3f const *direction);
void __stdcall function_1ca9f0(long object_index, long unknown);
void function_b7740(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void function_1c4b00(long object_index, void *a, void *b, bool c);
void function_b7360(long object_index);
void function_bba20(long object_index);
bool function_a7670(long object_index);
bool function_b9d20(long object_index);
void __stdcall function_bef30(long object_index, long a, long b, long c, bool d);
void function_b8b70(long object_index);
void __stdcall function_b8540(long object_index);
void function_faa60(vector3f *velocity, long projectile_index, s_collision_result_1697c0 const *collision,
	point3f *end_point, vector3f *displacement, long collision_count);

/* whether a projectile's arming is done: it has no arming time, or the
   time has passed */
PRIVATE inline bool projectile_armed(s_projectile const *projectile)
{
	return projectile->unknown164 == 0.0f || !(1.0f > projectile->unknown160);
}

/* whether an object is a predicted copy in a networked game */
PRIVATE inline bool projectile_object_predicted(long object_index)
{
	bool result = false;

	if (g_4e6948->mode == 4)
		result = PROJECTILE_GET(object_index)->unknownd4 != NONE;
	return result;
}

/* a projectile's movement through a tick: guidance turning it toward its
   target, its speed curve and gravity, its range, then the line it moves
   along and what that line hits (up to 10 times), its orientation, and at
   the end its detonation or deletion */
// @retail 0xf8eb0
void function_f8eb0(long projectile_index, vector3f *displacement)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	real remaining = g_510c54->rate;
	bool sound_started = false;
	short collision_count = 0;

	if (!bit_vector_test((dword const *)&projectile->flags, 1))
	{
		long contrail_index = function_fd410(projectile_index);

		if (contrail_index != NONE)
		{
			function_17c880(contrail_index);
			record_pool_release(g_4ea944, contrail_index);
		}
		function_fd460(projectile_index, NONE);
		projectile->attachment_index = NONE;
	}

	{
		s_collision_result_1697c0 collision;
		bool fading;

		projectile->unknown160 += projectile->unknown164;
		projectile->unknown1aa = projectile->unknown1aa + 1;
		switch (definition->unknownc0)
		{
		case 1:
			fading = bit_vector_test((dword const *)&projectile->flags, 2);
			break;
		case 2:
			fading = bit_vector_test((dword const *)&projectile->flags, 4);
			break;
		case 3:
			fading = bit_vector_test((dword const *)&projectile->flags, 11);
			break;
		default:
			fading = true;
			break;
		}
		if (bit_vector_test((dword const *)&projectile->flags, 5) ||
			bit_vector_test((dword const *)&projectile->flags, 3) || fading)
		{
			if (!bit_vector_test((dword const *)&projectile->flags, 5))
				bit_vector_set((dword *)&projectile->flags, 5, true);

			real fade_step = projectile->unknown15c;

			projectile->unknown158 += fade_step;
			if (projectile->unknown158 >= 1.0f)
				function_faa30(projectile_index, 1);
		}

		while (remaining > 0.0f &&
			(projectile->action == 0 ||
				(projectile->action == 1 && projectile->unknown164 != 0.0f && projectile->unknown160 < 1.0f)) &&
			!bit_vector_test((dword const *)&projectile->flags, 3) && !field_bit_test(projectile->unknownc1, 0) &&
			!bit_vector_test((dword const *)&projectile->flags, 14) && projectile->parent_object_index == NONE)
		{
			real step_start = remaining;
			collision.unknown24 = NONE;
			bool moved = false;
			real speed = magnitude3d(&projectile->linear_velocity);
			real average_speed = speed;
			vector3f velocity = projectile->linear_velocity;
			vector3f average_velocity = projectile->linear_velocity;

			if (projectile->target.object_index != NONE && function_badc0(projectile->target.object_index, NONE) &&
				projectile->unknown18c > 0.0f)
			{
				real rate = projectile->unknown18c;
				s_projectile_target const *aim_target = &projectile->target;

				if (TEST_FIELD_BIT((1 << PROJECTILE_GET(aim_target->object_index)->object_type) & 3) &&
					*(long *)((byte *)PROJECTILE_GET(aim_target->object_index) + 0x13c) != NONE)
				{
					rate *= function_1e9700(19);
				}

				point3f aim_point;
				vector3f to_aim;
				vector3f axis;

				function_f87f0(projectile_index, &aim_point);
				vector3d_from_points3d(&projectile->position, &aim_point, &to_aim);
				cross3f_staged(&projectile->linear_velocity, &to_aim, &axis);
				if ((bit_vector_test((dword const *)&definition->flag_bits, 8) ||
					dot3f(&to_aim, &projectile->linear_velocity) > 0.0f) &&
					function_30bf0(&axis) > 0.0f)
				{
					real angle = rate * remaining;

					function_x84d9e8(&velocity, &axis, (real)sin(angle), (real)cos(angle));
					if (bit_vector_test((dword const *)&definition->flag_bits, 6))
					{
						vector3f guided_forward = to_aim;
						vector3f guided_up = projectile->up;
						vector3f side;

						function_30bf0(&guided_forward);
						cross3f(&guided_forward, &guided_up, &side);
						cross3f_staged(&side, &guided_forward, &guided_up);
						function_30bf0(&guided_up);
						function_b75a0(projectile_index, NULL, &guided_forward, &guided_up, NULL, false);
					}
				}
			}

			if (!bit_vector_test((dword const *)&projectile->flags, 8))
			{
				if (definition->unknown17c != 0.0f && definition->unknown180 != 0.0f)
				{
					vector3f forward = projectile->forward;
					real interpolation = PIN((projectile->unknown194 - definition->unknown18c * projectile->unknown16c) *
						definition->unknown194, 0.0f, 1.0f);
					real new_speed = ((definition->unknown180 - definition->unknown17c) * interpolation +
						definition->unknown17c) * projectile->unknown16c;
					real change = new_speed - projectile->unknown190;

					projectile->unknown190 = new_speed;
					projectile->unknown194 += new_speed * remaining;
					vector3f_add_scaled(&velocity, &forward, change, &velocity);
					average_velocity.i = (projectile->linear_velocity.i + velocity.i) * 0.5f;
					average_velocity.j = (projectile->linear_velocity.j + velocity.j) * 0.5f;
					average_velocity.k = (projectile->linear_velocity.k + velocity.k) * 0.5f;

					real new_magnitude = magnitude3d(&velocity);

					average_speed = (new_magnitude + speed) * 0.5f;
					if (definition->maximum_range == 0.0f && definition->unknownd8 == 0.0f &&
						projectile->distance_traveled >= projectile->speed)
					{
						function_faa30(projectile_index, 2);
					}
				}
				else
				{
					velocity = projectile->linear_velocity;
					average_velocity = projectile->linear_velocity;
				}
			}

			real gravity = bit_vector_test((dword const *)&projectile->object_flags, 3) ?
				definition->unknown170 * physics_gravity_get() : definition->gravity_scale * physics_gravity_get();
			real drop = gravity * remaining;

			velocity.k -= drop;
			average_velocity.k -= drop * 0.5f;

			real fraction;
			real step_distance;

			if (definition->maximum_range != 0.0f &&
				projectile->distance_traveled + (step_distance = average_speed * remaining) > definition->maximum_range)
			{
				if (average_speed != 0.0f)
					fraction = (definition->maximum_range - projectile->distance_traveled) / step_distance;
				else
					fraction = 0.0f;
				function_faa30(projectile_index, 1);
			}
			else
			{
				fraction = 1.0f;
			}

			point3f end_point;

			end_point.x = average_velocity.i * (fraction * remaining) + projectile->position.x;
			end_point.y = average_velocity.j * (fraction * remaining) + projectile->position.y;
			end_point.z = average_velocity.k * (fraction * remaining) + projectile->position.z;

			bool hit = false;

			if (collision_count != 10)
			{
				if (projectile->action != 2)
				{
					moved = true;
					hit = function_fc030(projectile_index, &end_point, &collision);
					if (hit)
					{
						vector3f change;

						remaining = (1.0f - collision.t) * remaining;
						vector3d_from_points3d((point3f const *)&projectile->linear_velocity, (point3f const *)&velocity,
							&change);
						vector3f_add_scaled(&projectile->linear_velocity, &change, collision.t, &velocity);
						bit_vector_set((dword *)&projectile->flags, 11, true);
						if (collision.normal.k > 0.3f)
							bit_vector_set((dword *)&projectile->flags, 2, true);
						function_1ca9f0(projectile_index, collision.object_index);
						projectile->ignore_object_index = NONE;
						collision_count += 1;
						function_faa60(&velocity, projectile_index, &collision, &end_point, displacement, collision_count);
						function_1ca690(projectile_index, &collision.point, 2, definition->unknownc2, 1);
					}
				}
			}
			else
			{
				function_faa30(projectile_index, 1);
			}
			if (!hit)
				remaining = 0.0f;

			if (!bit_vector_test((dword const *)&projectile->flags, 3) && moved)
			{
				vector3f movement;
				vector3f forward = projectile->forward;
				vector3f up = projectile->up;

				vector3d_from_points3d(&projectile->position, &end_point, &movement);

				vector3f const *moved_by = &movement;

				projectile->distance_traveled += magnitude3d(moved_by);
				if (!sound_started && definition->unknown13c != NONE)
				{
					for (long i = 0; i < 4; i++)
					{
						if (function_1897c0(i, projectile->unknownc4, definition->unknown13c, &collision.location,
							&projectile->position, &movement))
						{
							sound_started = true;
						}
					}
				}

				if (bit_vector_test((dword const *)&definition->flag_bits, 0) &&
					(velocity.i != 0.0f || velocity.j != 0.0f || velocity.k != 0.0f))
				{
					forward = velocity;

					real length = function_30bf0(&forward);

					if (length > 0.0f)
					{
						vector3f side;

						cross3f_staged(&up, &forward, &side);
						cross3f_staged(&forward, &side, &up);

						real up_length = function_30bf0(&up);

						if (up_length == 0.0f)
							function_30bf0(function_11d000(&forward, &up));
					}
					else
					{
						forward = projectile->forward;
					}
					rotate_vector_170d70(&up, &forward, projectile->rotation_sine, projectile->rotation_cosine);
				}
				else if (TEST_FIELD_BIT(projectile->flags.rotating))
				{
					function_x84d9e8(&forward, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
					rotate_vector_170d70(&up, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
				}

				function_b75a0(projectile_index, &end_point, &forward, &up, &collision.location, false);
				function_b7740(projectile_index, &velocity, NULL, false);
				function_1c4b00(projectile_index, &velocity, NULL, 1);
				if (length_sq3f(&velocity) > 0.0001f)
				{
					function_b9b90(projectile_index, false);
					function_b7360(projectile_index);
					function_bba20(projectile_index);
				}
				if (remaining > 0.0f && collision_count != 0)
				{
					long contrail_index = function_fd410(projectile_index);

					if (contrail_index != NONE)
					{
						real elapsed = step_start - remaining;

						contrail_update(contrail_index, false, elapsed);
					}
				}
			}
		}
	}

	switch (projectile->action)
	{
	case 1:
		if (!projectile_armed(projectile))
			break;
		if (function_a7670(projectile_index))
		{
			function_faa30(projectile_index, 2);
		}
		else
		{
			bool untouched = collision_count == 0;

			function_fc330(projectile_index, untouched, remaining);
		}
		// fall through
	case 2:
		if (function_a7670(projectile_index))
		{
			s_projectile *current = PROJECTILE_GET(projectile_index);

			if (!bit_vector_test((dword const *)&current->object_flags, 0))
			{
				if (function_b9d20(projectile_index))
					function_bef30(projectile_index, 1, 0, 0, false);
				bit_vector_set((dword *)&current->object_flags, 0, true);
				function_b8b70(projectile_index);
			}
		}
		else
		{
			function_b8540(projectile_index);
		}
		break;
	}
}

real function_11ce20(vector3f const *a, vector3f const *b);
real function_1201a0(vector3f *v, vector3f const *fallback);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
struct s_globals_element;
s_globals_element *function_188690(c_type_47f957 index);
void function_184060(long unknown3c, long unknown59, s_type_1e6529 *data, long unknown50);
void function_a85c0(long projectile_index, vector3f const *direction, s_collision_result_1697c0 const *collision,
	bool unknown, real scale_a, real scale_b);

#define COLLIDED_OBJECT_TYPE(index) (((s_projectile_header *)g_4e0300->data)[(index) & 0xffff].object_type)

/* starts a sound at a position: 0x1895f0's text. Retail calls 0x1895f0 where this file starts one sound (0xfcdd0,
   0xfc330) and expands it where the call sits in a loop, as below */
PRIVATE inline long projectile_sound_start(s_sound_position const *position, real scale, long tag_index)
{
	s_sound_request request;

	request.location.unknown02 = 0;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = scale;
	request.location.audible = 1;
	request.location.requested_audible = 1;
	request.location.unknown08 = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return function_189fe0(&request, tag_index);
}

/* a projectile's collision: damage to what it hit, the response of the
   material hit (detonating, bouncing, reflecting, attaching), the impact
   effects and sounds, then the projectile's action */
// @retail 0xfaa60
void function_faa60(vector3f *velocity, long projectile_index, s_collision_result_1697c0 const *collision,
	point3f *end_point, vector3f *displacement, long collision_count)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	c_type_47f957 material_index(collision->unknown24);
	vector3f direction = *velocity;
	real first_effect_scale = 1.0f;
	real second_effect_scale = 0.0f;
	real speed = normalize3d(&direction);
	long sounds[3];
	long effect_indices[3];
	real damage_scale;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	if (speed == 0.0f)
		direction = *g_4687b0;

	if (field_bit_test(definition->projectile.flags, 4))
	{
		vector3f offset;

		vector3d_from_points3d(&projectile->object.position, &collision->point, &offset);
		damage_scale = 1.0f - ((real)sqrt(basis_dot_xzy(&offset, &offset)) + projectile->projectile.distance_traveled) / projectile->projectile.speed;
		damage_scale = PIN(projectile->projectile.unknown188 * damage_scale, 0.0f, 1.0f);
	}
	else
		damage_scale = projectile->projectile.unknown188;

	long mode = g_4e6948->mode;

	if (mode >= 4 && mode <= 5 && collision_count == 1 && collision->type == 4 &&
		field_bit_test(definition->projectile.flags, 5) && !field_bit_test(projectile->projectile.flags, 13) &&
		collision->object_index != NONE && PROJECTILE_GET(collision->object_index)->unknownd4 != NONE)
	{
		projectile->projectile.stuck_to.object_index = collision->object_index;
		projectile->projectile.stuck_to.node_index = collision->node_index;
		bit_vector_set(&projectile->projectile.flags, 13, true);
	}

	if (collision->type == 4 && definition->projectile.damage_effect_index != NONE)
	{
		if (g_4e6948->mode == 4)
		{
			if (collision->object_index != NONE)
			{
				long object_index = collision->object_index;
				s_projectile *object = PROJECTILE_GET(object_index);

				if (object->object.unknownf0 > 0.0f && !field_bit_test(object->object.unknown10a, 2) && projectile->object.owner_object_index != object_index)
				{
					byte *object_definition = g_4e3b44[object->tag_index & 0xffff].bytes;
					long model_index = *(long *)(object_definition + 0x38);

					if (model_index != NONE)
					{
						byte *model = g_4e3b44[model_index & 0xffff].bytes;
						long material_count = *(long *)(model + 0x60);

						if (material_count > 0)
						{
							byte *materials = *(byte **)(model + 0x64);

							material_index.m_index = *(short *)(materials + 0xcc);
							second_effect_scale = object->object.unknownf0;
						}
					}
				}
			}
		}
		else
		{
			s_type_1e6529 damage;

			function_d6660(&damage, definition->projectile.damage_effect_index);
			bit_vector_set(&damage.flags, 3, true);
			damage.unknown84 = definition->projectile.unknown128 & 0x3f;
			damage.scale = damage_scale;
			damage.unknown7e = projectile->projectile.unknown1a8;
			function_bc190(projectile_index, &damage.owner);
			damage.origin = collision->point;
			damage.position = collision->point;
			damage.direction = *velocity;
			function_30bf0(&damage.direction);
			function_d7b80(&damage, collision->object_index, collision->node_index, collision->unknown44, collision->unknown5a,
				&collision->plane.normal);
			if (function_188690(damage.material_index))
				material_index = damage.material_index;
			second_effect_scale = damage.unknown78;
		}
	}

	projectile->projectile.material_index = material_index.m_index;
	projectile->projectile.surface_normal = collision->plane.normal;

	s_projectile_material_response *response = projectile_get_material_response(definition, material_index);
	real cosine = 0.0f - dot3f(velocity, &collision->plane.normal);

	if (response->effects.velocity_noise > 0.0f)
		cosine -= function_259d0(&g_4e7408->unknown0, NULL, 0, 0.0f, response->effects.velocity_noise);

	real angle = function_11ce20(&direction, &collision->plane.normal) - 1.5707964f;

	if (response->effects.angular_noise > 0.0f)
		angle += function_259d0(&g_4e7408->unknown0, NULL, 0, -response->effects.angular_noise, response->effects.angular_noise);

	bool potential = response->potential.chance_fraction > 0.0f;

	if (response->potential.angle.upper != 0.0f)
		potential = potential && angle >= response->potential.angle.lower && angle <= response->potential.angle.upper;
	if (response->potential.velocity.upper != 0.0f)
		potential = potential && speed >= response->potential.velocity.lower && speed <= response->potential.velocity.upper;
	if (response->potential.flags & 2)
		potential = potential && !(collision->type == 4 && TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->object_index)) & 3));
	if (response->potential.flags & 1)
		potential = potential && collision->type == 4 && TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->object_index)) & 3);
	if (response->potential.chance_fraction < 1.0f)
		potential = potential && function_259a0(&g_4e7408->unknown0) < response->potential.chance_fraction;

	short response_type = potential ? response->potential.response : response->response;

	long effect_slot;

	switch (response_type)
	{
	case 0:
		bit_vector_set(&projectile->projectile.flags, 9, true);
		effect_slot = 0xf;
		break;
	case 1:
		effect_slot = 0x10;
		break;
	case 2:
		effect_slot = 0x11;
		break;
	case 3:
		effect_slot = 0x12;
		break;
	case 4:
		effect_slot = 0x13;
		break;
	case 5:
	case 6:
		effect_slot = 0x14;
		break;
	default:
		effect_slot = NONE;
		break;
	}
	if (effect_slot != NONE)
		function_fd7d0(projectile_index, &effect_indices[0], &effect_indices[1], &effect_indices[2], &collision->point,
			(byte const *)definition, effect_slot, material_index, &sounds[0], &sounds[1], &sounds[2]);

	if (g_4e6948->mode != 4 && (collision->type == 1 || collision->type == 3) && field_bit_test(collision->unknown58, 3))
	{
		s_type_1e6529 damage;

		function_d6660(&damage, definition->projectile.damage_effect_index);
		bit_vector_set(&damage.flags, 3, true);
		damage.origin = collision->point;
		damage.position = collision->point;
		damage.direction = *velocity;
		function_30bf0(&damage.direction);
		damage.unknown84 = definition->projectile.unknown128 & 0x3f;
		damage.material_index = *(c_type_47f957 const *)&collision->unknown24;
		s_projectile_material_response *damage_response = projectile_get_material_response(definition, *(c_type_47f957 const *)&collision->unknown24);

		damage.unknown80 = damage_response;
		damage.location = collision->location;
		damage.scale = damage_scale;
		damage.unknown7e = projectile->projectile.unknown1a8;
		function_184060(collision->unknown3c, collision->unknown59, &damage, collision->unknown50);
	}

	*end_point = collision->point;

	if (response_type == 2)
	{
		if (collision->type == 2)
		{
			if (!bit_vector_test(&projectile->object.flags, 3))
				bit_vector_set(&projectile->object.flags, 3, true);
			else
				bit_vector_set(&projectile->object.flags, 3, false);
			function_fbfd0(projectile_index);
			end_point->x -= collision->plane.normal.i * 0.001f;
			end_point->y -= collision->plane.normal.j * 0.001f;
			end_point->z -= collision->plane.normal.k * 0.001f;
		}
		else if (collision->type == 4)
		{
			vector3f_scale(velocity, 1.0f - response->penetration.initial_friction, velocity);
			projectile->projectile.ignore_object_index = collision->object_index;
		}
		else
		{
			if (definition->projectile.unknownd8 != 0.0f)
			{
				bit_vector_set(&projectile->projectile.flags, 2, true);
				bit_vector_set(&projectile->projectile.flags, 11, true);
				bit_vector_set(&projectile->projectile.flags, 4, true);
				response_type = 3;
			}
			else
				response_type = 0;
		}
	}
	if (response_type == 5)
		projectile->projectile.unknown188 = 0.0f;
	if (response_type == 4 || response_type == 5)
	{
		vector3f perpendicular;
		vector3f parallel;
		vector3f reflected;

		vector3f_split_by_normal(displacement, &collision->plane.normal, &parallel, &perpendicular);
		real parallel_scale = 1.0f - response->reflection.parallel_friction;
		real perpendicular_scale = 1.0f - response->reflection.perpendicular_friction;
		reflected.i = parallel.i * parallel_scale - perpendicular.i * perpendicular_scale;
		reflected.j = parallel.j * parallel_scale - perpendicular.j * perpendicular_scale;
		reflected.k = parallel.k * parallel_scale - perpendicular.k * perpendicular_scale;
		vector3f_assign(velocity, velocity->i + (reflected.i - displacement->i), velocity->j + (reflected.j - displacement->j), velocity->k + (reflected.k - displacement->k));
		*displacement = reflected;
	}
	else if (response_type != 2)
		*velocity = *g_4687a4;
	if (response->effects.angular_noise > 0.0f)
		random_vector_in_cone(&g_4e7408->unknown0, velocity, 0.0f, response->effects.angular_noise, velocity);
	if (response->effects.velocity_noise != 0.0f)
	{
		real length = function_30bf0(velocity);

		if (length != 0.0f)
			vector3f_scale(velocity, length + function_259d0(&g_4e7408->unknown0, NULL, 0, -response->effects.velocity_noise,
				response->effects.velocity_noise), velocity);
	}

	real speed_squared = length_sq3f(velocity);

	if (response_type != 3 && speed_squared < definition->projectile.unknowndc * definition->projectile.unknowndc)
		function_faa30(projectile_index, 1);
	if (speed_squared < 0.09f)
	{
		bit_vector_set(&projectile->projectile.flags, 4, true);
		if (collision->plane.normal.k > 0.3f && (collision->object_index == NONE || collision->object_index == projectile->object.unknownb8))
		{
			vector3f_assign(velocity, 0.0f, 0.0f, 0.0f);
			if (collision->object_index == projectile->object.unknownb8)
				bit_vector_set(&projectile->projectile.flags, 14, true);
			else
				function_b9b90(projectile_index, true);
			if (definition->projectile.unknownd8 == 0.0f)
				function_faa30(projectile_index, 1);
		}
	}

	short scale_effects_by = response->effects.scale_effects_by;

	switch (scale_effects_by)
	{
	case 1:
		first_effect_scale = angle * 0.63661975f;
		first_effect_scale = PIN(first_effect_scale, 0.0f, 1.0f);
		break;
	case 0:
		first_effect_scale = damage_scale;
		break;
	}

	s_effect_marker markers[6];
	vector3f forward = direction;
	bool authoritative = !projectile_object_predicted(projectile_index);
	bool detonates = response_type == 0;
	bool attaches = response_type == 3;
	bool stopped = !field_bit_test(projectile->projectile.flags, 5) && (field_bit_test(projectile->projectile.flags, 4) || response_type == 3);

	function_1201a0(&forward, g_4687bc);
	function_1763a0(&collision->point, &forward, markers, &collision->plane.normal);
	first_effect_scale = PIN(first_effect_scale, 0.0f, 1.0f);
	second_effect_scale = PIN(second_effect_scale, 0.0f, 1.0f);

	{
		s_effect_parameters parameters;

		projectile_effect_parameters_initialize(&parameters);
		parameters.markers = markers;
		parameters.scale_a = first_effect_scale;
		parameters.scale_b = second_effect_scale;
		parameters.marker_count = 6;
		parameters.source = (s_effect_source *)collision;

		if (!(g_4e6948->mode == 4 && !authoritative && (detonates || attaches)))
		{
			if (cosine > 0.25f)
			{
				bool played = false;

				for (long effect = 0; effect < NUMBEROF(effect_indices); effect++)
				{
					if (effect_indices[effect] != NONE)
					{
						parameters.tag_index = effect_indices[effect];
						{
							s_projectile *current = PROJECTILE_GET(projectile_index);

							parameters.owner.unknown4 = current->object.owner_object_index;
							parameters.owner.unknown0 = current->object.owner_player_index;
							parameters.owner.unknown8 = current->object.owner_team;
						}
						bit_vector_set(&parameters.flags, 2, false);
						if (collision->type == 4)
						{
							bit_vector_set(&parameters.flags, 0, true);
							parameters.object_index = collision->object_index;
							parameters.unknown18 = collision->node_index;
						}
						effect_new_from_parameters(&parameters);
						played = true;
					}
				}
				long material_effect_index = definition->projectile.material_effect_index;

				if (material_effect_index != NONE && !(material_index == c_type_47f957(g_47d8e0)))
				{
					parameters.tag_index = material_effect_index;
					{
						s_projectile *current = PROJECTILE_GET(projectile_index);

						parameters.owner.unknown4 = current->object.owner_object_index;
						parameters.owner.unknown0 = current->object.owner_player_index;
						parameters.owner.unknown8 = current->object.owner_team;
					}
					bit_vector_set(&parameters.flags, 2, true);
					if (collision->type == 4)
					{
						bit_vector_set(&parameters.flags, 0, true);
						parameters.object_index = collision->object_index;
						parameters.unknown18 = collision->node_index;
					}
					effect_new_from_parameters(&parameters);
					played = true;
				}
				for (long sound = 0; sound < NUMBEROF(sounds); sound++)
				{
					long sound_index = sounds[sound];

					if (sound_index != NONE)
					{
						s_sound_position position;

						position.position = collision->point;
						dword compressed_forward = vector3d_compress(&direction);

						position.compressed_forward = compressed_forward;
						position.velocity = *g_4687a4;
						position.location = collision->location;
						projectile_sound_start(&position, 1.0f, sound_index);
						played = true;
					}
				}
				if ((stopped || played) && g_4e6948->mode != 4 && projectile->object.unknownd4 != NONE && (detonates || attaches))
					function_a85c0(projectile_index, &forward, collision, stopped, first_effect_scale, second_effect_scale);
			}
			if (!field_bit_test(projectile->projectile.flags, 5) && (field_bit_test(projectile->projectile.flags, 4) || response_type == 3))
			{
				long attach_effect_index = definition->projectile.attached_effect_index;

				parameters.tag_index = attach_effect_index;
				{
					s_projectile *current = PROJECTILE_GET(projectile_index);

					parameters.owner.unknown4 = current->object.owner_object_index;
					parameters.owner.unknown0 = current->object.owner_player_index;
					parameters.owner.unknown8 = current->object.owner_team;
				}
				bit_vector_set(&parameters.flags, 2, true);
				if (collision->type == 4)
				{
					bit_vector_set(&parameters.flags, 0, true);
					parameters.object_index = collision->object_index;
					parameters.unknown18 = collision->node_index;
				}
				effect_new_from_parameters(&parameters);
			}
		}
	}

	switch (response_type)
	{
	case 1:
	case 6:
		function_faa30(projectile_index, 2);
		break;
	case 0:
		function_faa30(projectile_index, 1);
		break;
	case 3:
		if (!projectile_object_predicted(projectile_index))
			function_fd560(projectile_index, collision->type == 4 ? collision->object_index : NONE, collision->node_index, end_point,
				(vector3f const *)&collision->location);
		break;
	}
}

struct s_object_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *parent;
	void *self;
	byte unknown8c[0xc8 - 0x8c];
};

void function_175f40();
struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;
extern s_object_type_definition_view g_467f28;

s_object_type_definition_view g_467f28 =
{
	"projectile",
	'proj',
	0x1ac,
	NONE,
	NONE,
	{
		(void *)function_175f40, (void *)function_175f40, (void *)function_175f40, (void *)function_175f40,
		NULL, NULL, NULL, (void *)function_f8200,
		NULL, NULL, NULL, NULL,
		(void *)function_f8de0, NULL, NULL, (void *)function_fbe70,
		NULL, NULL, (void *)projectile_clear_target, NULL,
		NULL, (void *)function_fd3c0, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL
	},
	&g_4678e8,
	&g_467f28
};

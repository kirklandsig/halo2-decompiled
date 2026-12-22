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
	byte unknowna0[0xc1 - 0xa0];
	byte unknownc1;
	byte unknownc2[0xc4 - 0xc2];
	long unknownc4;
	byte unknownc8[0xd4 - 0xc8];
	long unknownd4;
	byte unknownd8[0x11c - 0xd8];
	short attachment_states_size;
	short attachment_states_offset;
	byte unknown120[0x12c - 0x120];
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

struct s_projectile_header
{
	byte unknown00[8];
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
void function_faa30(long projectile_index, short action)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (action > projectile->action)
		projectile->action = action;
}

/* a projectile's speed: its definition's final speed once it has one */
// @retail 0xfbfd0
inline void function_fbfd0(long projectile_index)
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
struct s_projectile_material_response
{
	word flags;
	short response;
	byte unknown04[0x10 - 0x4];
	short material_index;
	byte unknown12[2];
	short potential_response;
	word response_flags;
	real chance_fraction;
	real angle_lower_bound;
	real angle_upper_bound;
	real velocity_lower_bound;
	real velocity_upper_bound;
	byte unknown2c[0x34 - 0x2c];
	short scale_effects_by;
	byte unknown36[2];
	real angular_noise;
	real velocity_noise;
	byte unknown40[0x48 - 0x40];
	real initial_friction;
	byte unknown4c[4];
	real parallel_friction;
	real perpendicular_friction;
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
	vector3f normal;
	byte unknown34[0x3c - 0x34];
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
	real cosine_pitch = (real)cos(angles->pitch);
	out->i = (real)cos(angles->yaw) * cosine_pitch;
	out->j = (real)sin(angles->yaw) * cosine_pitch;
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
bool function_b9d20(long object_index);
void __stdcall function_bef30(long object_index, long a, long b, long c, bool d);
void function_b8b70(long object_index);
void __stdcall function_b8540(long object_index);
void function_faa60(vector3f *velocity, long projectile_index, s_collision_result_1697c0 const *collision,
	point3f *end_point, vector3f *displacement, short collision_count);

/* whether a projectile's arming is done: it has no arming time, or the
   time has passed */
PRIVATE inline bool projectile_armed(s_projectile const *projectile)
{
	return projectile->unknown164 == 0.0f || !(1.0f > projectile->unknown160);
}

/* whether an object is a predicted copy in a networked game */
PRIVATE inline bool projectile_object_predicted(long object_index)
{
	return g_4e6948->mode == 4 && PROJECTILE_GET(object_index)->unknownd4 != NONE;
}

/* a projectile's movement through a tick: guidance turning it toward its
   target, its speed curve and gravity, its range, then the line it moves
   along and what that line hits (up to 10 times), its orientation, and at
   the end its detonation or deletion */
// MiniMax B (11-20): no new form, no lower score (947): retail expands the range check's 0xfaa30 body inline at two of its five uses and emits the call once per arm of the average-speed test, so our five calls stay and our frame remains 0x110 against retail's 0x118; marking that helper inline expands it at all five uses and scores 1093.
// MiniMax D (11-20): score 1030 (was 1030; the brief's 947 predates main's merge of `inline` on magnitude3d (0x24590), which makes the compiler expand the helper at this function's second use where retail calls 0x24590 out of line): calling that helper through its own address keeps it out of line and scores 972 (4683 bytes against retail's 4682), but the helper's exported copy is then emitted with its pointer in ECX instead of EAX, so 0x24590 (score 3) and 0xe3380 (score 1) lose their matches; not kept.
// MiniMax I (11-20): no new form, no lower score (1030): retail keeps the projectile index in EDI, the projectile in EBP and the definition in EBX, with the index times twelve live in ESI, while this build keeps the index in EBX and the definition in ESI, so the frame is 0x114 against retail's 0x118 and the definition, rate and flag homes sit at other offsets; the range check's call is duplicated per arm here as in retail, but retail expands 0xfaa30 inline at the fuse test and at the predicted end where this build calls it (4668 bytes against retail's 4682); the permuter's best form is 13 fewer differences but holds NONE in a local of its own and swaps one call's arguments, so it is not kept.
// MiniMax S (11-20): no new form, no lower score (1030): the frame is 0x110 where retail has 0x118 and the prologue keeps
// the projectile index in EBX where retail keeps it in EDI; the range check's 0xfaa30 call is emitted at all five of our uses
// where retail inlines it at two of them and calls it twice, and the merged inline on magnitude3d expands that helper at our
// second use.
// score 975 (was 976): 0x1ca690 is given the collision's point, as retail passes it at 0xf9941 (a behaviour fix; plain-
// confirmed 4682/4682 B). Earlier 976 (was 1025): guidance basis crosses via existing cross3f_staged (plain-confirmed 4682/4682 B); frame 0x114 versus 0x118, input/working registers, action-setter expansion and x87/SSE scheduling remain (earlier 1013, was 1030; 946 noted earlier, was 1131).
// Shared guidance producers 1149; shared basis crosses 1152; point producers 1131; common forward/up 1050; plus crosses 1046;
// role names 1131/1131; direct current field 1149; shared magnitude 1131; shared rotation crosses 1180; common left 1096;
// common rotated output 1096; both common 1069; existing state helper 1050/1131; complete guidance/roll inputs 994,
// with separate bases 1099; native count 1050, plus complete inputs 990 (four-point tail restored); caller noinline magnitude
// 1050/1131; all rotation inputs 1099; free-axis inputs 1011; complete inputs plus shared basis crosses 997;
// consistent dot/output inputs 946 (kept); consistent free-axis/all rotations 1011/1101; inputs before sine/cosine 1006.
// Round 1 of #1061: statement-by-statement walk of all 1055 retail instructions against this source (control flow, loop
// rotation, field offsets, 1.0/0.5/0.0/0.0001/0.3 constants read from the XBE, condition directions, callee argument
// registers and stack order, the end switch and its fall-through): no behaviour difference found. What differs is
// layout (retail frame 0x118, collision at +0xcc, own slots for guidance forward/up/aim point/movement; ours 0x110)
// and register/scheduling. Retail expands 0xfaa30 inline at two of its five uses (the 1.0 test before the loop and
// the predicted case at the end, both re-reading the data array with the saved index * 12 in [esp+0x7c]); it emits
// the range check's call twice (0xf97b4 and 0xf97ca, one per arm of the average_speed test), so its code has six
// sites for the same five statements as ours (actions 1, 2, 1, 1 at collision_count == 10, 2). A local inline copy
// at the first use 1040, at both 1055 (4750 bytes), so all five stay calls to 0xfaa30.
// MiniMax D (MM-DD) round: score 947 (was 947): no form found that lowers the lockstep score by the review bar, so the
// body is unchanged (the line above's 946 is this same body read in an earlier build context; the plain and the fast
// check here both read 947). Read from retail: the frame is 0x118 against our 0x110, the prologue keeps the projectile
// index in EDI and the projectile in EBP (ours: the index in EBX, the definition in ESI, the projectile in EBP), and the
// range check's 0xfaa30 call is emitted twice (0xf97b4 after the division, 0xf97ca in the zero arm) with the fraction
// left in xmm0 across the call. Our /Ob1 build calls 0xfaa30 at all five uses; retail inlines it at two (the 1.0 test
// before the loop and the predicted case at the end). Trial (fast, base 947): `inline` on 0xfaa30's definition in this
// file (0xfaa30 itself still matches, its out-of-line copy survives) inlines it at all five uses and takes 0xf8eb0 to
// 1093 (4790 bytes, frame 0x114); reverted. The two per-arm calls and the two inlined uses are compiler-level, not
// reachable from this source without writing 0xfaa30's body out by hand.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): the velocity turn through include/axis_rotation.h's helper 1042 (4703 B). Restored.
// Round 479: Frame 0x114 versus 0x118, with index EBX and definition ESI instead of EDI and EBX.
// Shared long/word projectile slot 1064/1042; shared contrail index 1030; distinct step-time names 1030;
// arming-word OR 1030; default fraction with conditional range fraction 1047; arming default first 1052;
// computed motion predicate 1028 (two points). Shared point difference 1013 at 4682 bytes.
// NOT kept: The point difference still flows through the inlined magnitude, and the score change comes
// from a different later rotation schedule rather than the retail movement producer and call.
// Frame remains 0x114 versus 0x118. Active-range distance product 1047, traveled distance 1046,
// both 1034, range limit 1052, product and limit 1038, traveled and limit 1037, all three 1034.
// Explicit full-step outcomes and both distances 1006 at retail length. NOT kept: the traveled-distance
// snapshot removes retail's reload for the subtraction, and the frame still differs. Both field reads
// with the named product 1030, zero range first 1027. NOT kept: the three-point gain shortens the body.
// Index EBX and definition ESI still differ from retail's EDI and EBX.
// Step-to-average or average-to-step velocity 1030/1030; library velocity copies 1030;
// speed from step or average copy 1037/1038; named speed square 1030; vector setters 1048; speed before copies 1030.
// Frame 0x114 and index EBX still differ. One live velocity field pointer or
// reference, formed at entry, before the motion loop or inside it: 1048 each.
// Loop pointer with iteration-local collision record 1049, with endpoint at its
// producer 1048. NOT kept: the frame remains 0x114 and each body is shorter.
// Player-hit result accumulated by call-first logical OR 976 or bitwise OR 1029.
// Separate sweep outcome with conditional store or logical OR 967/1036, hit mask
// 1021, hit count 1033, complemented miss state with conditional store or call-first
// AND 1030/976. NOT kept: the 976 forms add a reload and extra stores, the 967
// form adds sweep initialization and a tail copy, and all retain the 0x114 frame.
// M3 lane 7 r228 (fast, plain-confirmed): kept the movement as the existing vector3d_from_points3d(&position, &end_point,
// &movement) in place of three member subtractions, 1030 -> 1013 at retail's 4682 B (both builds now call the
// out-of-line magnitude at the average-speed site). Reading: retail expands 0xfaa30 at two of its five sites, so its
// growth budget leaves that magnitude a call; ours (0xfaa30 not inline) has budget to spare. Forms on the kept base: the
// aim difference through vector3d_from_points3d 1029 (4695 B); the turn axis through cross3f(current, &to_aim, &axis)
// 1048 (4721 B), both 1065; the speed-curve step through vector3f_add_scaled 1029 (4695 B); the end point through
// vector3f_add_scaled 1077 (4738 B; the same code as main before the movement change); the gravity as one conditional
// factor 1012 (one point, 1033 before the movement change). Same code: the speed through magnitude3d.
// M3 lane 13 r158 (h2m fast; control 1013): retail's prologue pushes all four registers first and keeps index * 12 in ESI
// (spilled to +0x7c) for the two expansions of 0xfaa30 that re-fetch the projectile, with the index in EDI and the contrail
// index in a frame slot; our five calls leave EDI free, so the index takes EBX and the contrail EDI. The expansion at two
// of five sites is the link-time inliner's choice for a non-/Ob1 callee, so the prologue waits on 0xfaa30's build (file
// flags), not on this body. Forms: both rotating-branch turns through include/axis_rotation.h's in-place helper 1053
// (4633 B); the up turn about forward through it 1031 (4689 B); both 1110 (4588 B); the guidance basis crosses through
// cross3f or cross3f_staged 1029 (4695 B); the gravity factor chosen by the flag, then one product with the global 1014.
// M3 lane GA r18 (18 compiled fast trials with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 all MATCH; baseline 1013 at
// 4682/4682 B, +0x2; screened on the 1017 control with 0x1ca690 short, then 0x1ca690 restored so this function stays 1013):
// projectile_object_predicted single-return bool (emits retail setne/test at both sites) 1037 (4697 B); existing length_sq3f(&velocity)
// 1017 (same code); existing dot3f(current, &to_aim) 1017 (same code); bit_vector_set on flag 5 1045 (4711 B, with predicted bool 1063);
// shared remaining=0.0f tail 1022 (4682 B); reused loop forward in speed curve 1029 (4665 B); velocity lerp via vector3f_add_scaled 1031
// (4665 B); projectile_armed >= 1.0f 1017; separate guidance/moved forward/up scopes 1071 (4736 B); loop-scoped collision 1018;
// movement before forward/up copy 1030 (4694 B), with distance_traveled before copy 1017; direct dword OR on flag 5 or flags 11/2 1017/1017;
// case 2 reusing projectile 1027 (4692 B) or bitfield/bit_vector_set 1017; inline gravity fall ternary 1016 (4682 B). Body unchanged;
// 0xfaa30 two-site expansion (/Ob1 file) and magnitude3d second-site inline remain the blockers.
// M3 lane 14 r161 (H2M_FAST): 0x1ca690's 3rd/4th parameters as `short` 1017 (4683 B: the call's `xor`/`mov cx` becomes
// retail's, the rest shifts one instruction); the speed curve's average velocity through vector3f_add + vector3f_scale
// 1045 (4706 B); its forward read from the projectile at each use 1054 (4646 B); both 1032 (4663 B); the guidance block
// reading the velocity field at each use, no pointer, 1029 (4698 B). Frame map: ours packs to 0x114 with no slot for the
// saved index * 12 or the contrail index, which retail spills because 0xfaa30 is expanded at two sites (BLOCKED-BY 0xfaa30).
// M3 lane GA r21 (21 compiled fast trials with 0xfaa30/0x24590/0x30bf0/0xf8de0/0xfa100/0x1ca690/0xfc330/0xfaa60; control 1013 at
// 4682/4682 B, +0x2): collision loop `collision_count != 10 && action != 2` 1043 (4703 B), `< 10` 1046 (4703 B), nested `if` 1014
// (4682 B), + `0x1ca690` short 1010 (4682 B, `0xfc330` 23); typing `s_collision_result_1697c0::unknown24` as `c_type_47f957` (keeping
// `0xfaa60` `.m_index` at 1146) at top of function 987 (4701 B, `0xfc330` 38; + `!= 10` 1049) or inside the loop 1014 (4682 B,
// `0xfc330` 38; + `0x1ca690` short 1017, `0xfc330` 21); velocity lerp through `old_velocity` pointer 981 (4682/4682 B, 3 trailing int3s;
// NOT kept: extra field pointer alongside direct reads and 3 B shorter code; + `c_type_47f957` in loop 982, + `0x1ca690` short 1013,
// + both 1014, + `!= 10` 1027); velocity lerp via `vector3d_from_points3d` + `vector3f_add_scaled` 1048 (4706 B; + pointer 1046; + `0x1ca690`
// short 982, NOT kept: part regresses), via `scaled_difference3f` + `vector3f_add` 1030 (4695 B), 3 subtractions first with/without pointer
// 981/1013; per-arm `function_faa30` in range check with `!= 10` 1023 (4687 B). Body unchanged.
// M3 lane 5 r255 (fast screen with 0xfc330, 0x1ca690, 0xfaa60, 0xfaa30; plain-confirmed). With 0x1ca690's third and fourth
// parameters `short` (held, see 0xfc330's note) this body measured 1017 (4683 B); held:
// the collision velocity blend as the existing vector3d_from_points3d (velocity minus the projectile's) and
// vector3f_add_scaled (the projectile's plus the difference times t) 1017 -> 982 at retail's 4682 B. Same base:
// scaled_difference3f with vector3f_add 1032 (4694 B); the difference written into the velocity in place 1011 (4684 B);
// with the functions this file already expands: vector3f_scale then vector3f_add 1015 (also with the scale call as the
// add's argument, or collision.t read at each use 1015), the difference by helper and the sum written out 1031 (4665 B);
// collision.t read at each use with the blend written out 1016; `remaining *= 1.0f - t` 1052 (4713 B); the definition's
// +0xc2 field typed `short` 1017 (same code). The helper pair is held: one more function expanded in this file costs the
// matched 0x1c4590 and 0x24cf66 in a full check, and the 0xfaa60 change that offsets that count has no gain of its own (see
// its note). Body unchanged.
// M3 lane 13 r179 (h2m fast; control 1013 at 4682 B): `inline` on 0xfaa30's definition 1107 (4792 B, all five sites
// expand); 0xfaa60's collision count as `long` 1050 (4711 B: the call's `inc; movsx; push` becomes retail's, the later
// rotation block reschedules); the speed curve's forward copy declared before the clamp (retail copies it inside the
// clamp's first block) 1012; the clamp as `t = product; t = PIN(t, 0, 1)` (retail keeps the clamped value in the
// product's register) 1028 (4694 B), with the forward copy first 1028; projectile_object_predicted as a bool started
// false and set when the mode is 4 (retail's setne/test at both sites) 1014 (4696 B), with the forward copy first 1013;
// all three 1047 (4708 B). The first 78 instructions align; the first 0xfaa30 site (expanded in retail) moves every
// later block by three or more, so local fixes do not count. Retail also re-reads the target index after 0xbadc0, where
// ours keeps it in EDI. Body unchanged; BLOCKED-BY 0xfaa30.
// M3 lane 8 r264 (fast with 0xfaa30 MATCH, 0xf87f0 348, 0xfc030 163): the contrail index declared at function scope 1013
// (same code); the definition lookup below the collision record 1015; `remaining` read before the lookups 1012 (one
// point); `collision_count` as `long` 1004, not kept: retail compares it as a word (`cmp word ptr [esp + 0x44], 0xa` and
// `, 0`) and widens it only for 0xfaa60's push (`inc eax; movsx edx, ax`), so the local is retail's `short`; the arming
// test as `!(... < 1.0f)` 1029 (4695 B). Body unchanged.
// M3 lane 6 r274 (fast screen with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330 and 0xfaa60; control
// 1013 at 4682 B, aligned rows 667): the closing velocity test through the existing length_sq3f 1013 (same code); the
// local-player loop index as `short` 1055 (4714 B); the step counter as a pre-increment 1013 (same code); the unarmed
// case-1 exit as `break` (single exit) 1013 (same code); both turns' incoming components as one aggregate copy
// (`vector3f incoming = velocity;` / `= up;`) 1136 (4829 B). Body unchanged; BLOCKED-BY 0xfaa30 (contributor code:
// retail expands it at two of its five sites here).
// M3 lane 16 r225 (H2M_FAST with 0xfaa30, 0xfc330, 0xfaa60, 0x1ca690 and 0x24590; control 1013 at 4682 B, aligned
// rows 669). Retail's site map for 0xfaa30 (expanded at the arming test before the loop and in the predicted case;
// called in each arm of the range test, at the tenth collision and for action 2), with the two expansions through a
// file-local inline copy of its body (diagnostic only, a copy of contributor code): both expansions 1061 (4748 B,
// aligned 652), with the per-arm range calls 1059 (4746 B, 652); the first expansion alone 1049 (4742 B, 643), with
// the per-arm calls 1047 (4740 B, 643); the predicted-case expansion alone 1023 (4688 B, 671); the per-arm range calls
// alone 1015 (4682 B, 669). The first expansion's own instructions are retail's (the data array re-read, `mov eax, 1`,
// the word compare and store); the growth comes after it (a loop-head pad and the guidance rotation's schedule).
// Still BLOCKED-BY 0xfaa30 (contributor code in this /Ob1 file). Body unchanged.
// M3 lane 15 r190 (fast screen with 0xfc330, 0x1ca690, 0xfaa60, 0xfaa30, 0x24590, 0xf8de0 and 0xfa100; control 1013 at
// 4682 B). Whole-image re-test of the held blend on today's main: 0x1ca690's 16-bit parameters with the collision
// velocity blend through vector3d_from_points3d and vector3f_add_scaled 982 at 4682 B (0xfc330 12), and the full check
// loses 0x24cf66 (2 at +0x3bd) while 0x1c4590 and 0x185be0 stay matched; still held as a patch. With the 16-bit
// parameters: the difference as member rows and the sum through vector3f_add_scaled 1031 (4665 B); collision.t at each
// use with no local 982 and the two helper calls ahead of the remaining-time product 982 (the same code as the held
// form); the sum into the difference with an aggregate copy to the velocity 1042 (4714 B). The blend without the
// parameters 1048 (4706 B). Body unchanged.
// At the measured 982, staging the outgoing time until loop end scores 987. Consuming the budget
// before the query scores 1057. Carrying elapsed time or closing the interval after both callbacks
// scores 1023 or 1051. Scoping movement to the query and continuing on cap or stop each score 1077.
// Deciding movement before the query scores 1064, computing trail time at the hit 1021. Each reserves
// 0x110 bytes. Retail stores the rounded remainder before the callbacks and subtracts it at trail update.
// M3 lane 8 r277 (fast screens with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 MATCH, 0xfc330 12 and 0xfaa60
// 1146 unchanged; control 982 at 4682 B, aligned 906). Forms: the end point through the existing
// point_offset_along_vector 1061 (4722 B); the range fraction as one ternary 982 (same code); the rotating branch's
// `along` and `rotated` as separate forward and up locals 986 (4682 B); end point and ternary together 1061; the speed
// curve's forward bound by `vector3f const &` to the projectile's 1071 (4630 B). Body unchanged; BLOCKED-BY 0xfaa30
// (contributor code in this /Ob1 file; retail expands it at two of its five sites here).
// M3 lane 11 r213 (fast screen with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 MATCH, 0xfc330 4; control
// 982 at 4682 B, aligned 906, masked 410): the movement block testing `moved` first 1073 (4627 B: the arms that leave
// `moved` false are threaded past it), the block nested under `if (moved)` the same 1073; the speed curve's velocity step
// as compound `+=` 982 (same code); flag 5 set without its test 1010; the speed curve's else-arm copies dropped (the loop
// head already copies) 1078 (4622 B). Retail calls 0x24590 at the distance site, where ours expands it. BLOCKED-BY
// 0xfaa30. Body unchanged.
// M3 lane 12 r237 (H2M_FAST with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 MATCH, 0xfc330 4; control 982,
// aligned 906). Retail spills the contrail index to a stack slot (the 4 bytes of frame ours lacks, 0x118 against
// 0x114) and keeps the projectile's table displacement in ESI for later re-fetches, where ours keeps the contrail index
// in EDI and spills the displacement; the callee-saved roles differ from the entry on. Forms: the definition looked up
// after the contrail block 1016; `remaining` read just before the loop 1012; `armed` started true with no default
// case 1004; the attachment cleared through a fresh object lookup after 0xfd460 1099 (4750 B); hit_player and the
// collision count declared just before the loop 1012. BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 14 r208 (fast screens with 0xfaa30, 0x24590, 0x30bf0, 0x1ca690 MATCH, 0xfc330 4, 0xfaa60 1168; control 982 at
// 4682 B, aligned 906, masked 410). Retail expands 0xfaa30 at the arming test, re-reading the projectile through the
// table offset it keeps in ESI from the entry (so the contrail index is spilled), and calls 0x24590 at both magnitude
// sites where ours expands it. Forms: the guidance turn's field pointer to the velocity dropped (the field read at
// each use) 1030 (4695 B); gravity chosen by one conditional and multiplied once 1032 (4662 B); the loop's speed
// through the existing magnitude3d 982 (same code; retail's square root there is inline as well); the guidance
// basis crosses through the header cross3f (forward x up, then left x forward) 1031 (4664 B); the movement block's
// crosses through it 982 (aligned 912); both 997. BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 11 r233 (H2M_FAST with 0xfaa30, 0x24590, 0x30bf0, 0x1ca690 MATCH, 0xfc330 4; control 982). The movement
// distance site is one halving hotter than retail's: one extra enclosing test around it (diagnostic) makes magnitude3d
// a call there as retail (1037, 4699 B), and so does the loop condition's action test written as a conditional (1047,
// 4710 B), so the loop condition's shape weighs on that site. Forms: the average velocity copied from the velocity
// local 982 (same code); the distance named first 1048 (4706 B); the loop written with a `for (; ...; )` header 982
// (same code, still expanded); the end point through vector3f_add_scaled 1061 (4722 B). BLOCKED-BY 0xfaa30. Body
// unchanged.
// M3 lane GC r58 (12 compiled untried fast trials with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330 MATCH,
// 0xfaa60 1125 and 0xfc030 163 each run; control 982 at 4682/4682 B, +0x2): retail's speed-curve clamp as `if / else if`
// 1014 (4682 B; with `forward` copied ahead of the clamp 1014); rotating branch updated in place without `rotated` via
// `incoming` scalars 1125 (4574 B) or staged cross terms 1112 (4587 B; all four rotations in place with staged cross terms
// 1104 at 4588 B); existing `include/axis_rotation.h` `function_x84d9e8` at all four sites 1136 (4561 B; at rotating branch
// only 1039 at 4620 B) or `rotate_vector_170d70` at all four sites 1136 (4561 B); existing `cross3f_staged` at both basis
// crosses 997 (4658 B; movement `cross3f` + `cross3f_staged` ties 982 at 4682 B); calling matched `function_b77d0` in place
// of the velocity-update expansion 1154 (4542 B, stays a call under /Ob1); collision `if (collision_count != 10 && action != 2)`
// on this base 1028 (4687 B). Body unchanged; still BLOCKED-BY 0xfaa30.
// M3 lane 2 r228 (H2M_FAST with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 and 0xfc330, all MATCH each run;
// control 982 at 4682 B, aligned 665, slots masked 541). Flag 5 through bit_vector_set re-measured 1045 (as listed).
// Forms, none lower: 0xfaa60's collision count as a `long` parameter 1043 (4706 B); projectile_object_predicted as an
// early `return false` for the other modes (retail's `setne; test` at both sites) 999 (4693 B; 0xfaa60 1165); the
// rotating turn's results copied member by member into forward and up 1117 (4584 B); the rotating turn's cosine and
// sine named 1059 (4643 B); cosine and sine named once for both turns 1033 (4685 B, frame 0x11c). Reading: retail
// stores each rotated component straight into forward and up (all three inputs loaded first, no temporary); ours
// stores a temporary and copies it with integer moves. With the expanded 0xfaa30 copies holding the table offset in
// ESI, retail reloads the target index after 0xbadc0 where ours keeps it in EDI. Body unchanged; still BLOCKED-BY
// 0xfaa30.
// M3 lane 8 r313 (reduced-image screen with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690 and 0xfc330 MATCH,
// 0xfaa60 1125; control 982 at 4682 B). In the turn axis retail multiplies `to_aim.k * current->i` and
// `to_aim.j * current->i` with the to_aim component copied and the velocity component as a memory operand, where ours
// loads current->i and leads with it; the guidance turn's dot is summed k first here, i first in retail. Forms: the
// guidance block's locals declared with `current` first 982, as current, axis, to_aim, aim_point 982, with `current`
// between aim_point and to_aim 982, as axis, to_aim, aim_point, current 982 (all the same code); the turn axis through
// cross3f_staged(current, &to_aim, &axis) 1050 (4718 B); the guidance turn's incoming components named k, j, i 981
// (register colouring only). BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane GA r131 (26 untried fast trials across 2 batches with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690,
// 0xfc330, 0xf86f0, 0xf8db0 all MATCH, 0 caveats; control 982 at 4682/4682 B, +0x2, fr 0x114, 40/39 calls, mk 447):
// `while (remaining > 0.0f) { if (...) break; }` (single, split and De Morgan), calling matched function_b9c60 in case 2,
// case 2 bitfield, inline angle/gravity, range-step local, full velocity pointer, bit_vector_set on collision flags, and
// end-point order all tied 982; rotate_vector_170d70 at guidance+roll dropped mk 447 -> 337 (1072, 4627 B; guidance only
// 1025, function_x84d9e8 1025, basis_dot_xzy+cross3f 1047, basis_dot_xzy at both 1008); file-local inline clamp helper
// on speed-curve PIN dropped mk 447 -> 357 (1014, 4682 B, 1055/1055 insns); per-arm 0xfaa30 1032 (4665 B); partial
// velocity pointer 1048; contrail `> 0` 983. /Ob2 diagnostics automatically expanded 0xfaa30 at sites 1 and 5 and recovered
// the entry through O[0..76] while keeping all 30 matched file peers MATCH, but also expanded site 4 and 0x24590 (1074 at
// 37/39 calls; with full inline depth 1121 at 33/39 calls, 4536 B). BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 3 r385 (H2M_FAST with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330 and 0xf87f0 MATCH, 0xfaa60
// 1125; control 1025 at 4694 B, aligned 786, masked 401: 0xf87f0's match moved this caller from 982). The listing desyncs
// at retail's first expanded 0xfaa30 site. Forms: a pointer to the target record for the three target reads, as
// 0xf87f0 writes it, 1025; the aim difference through vector3d_from_points3d as the movement line has it 1025; both
// 1004 (4682 B, aligned 834, masked 386; the same with other names; plain-confirmed) - a lead, not kept: neither part
// moves alone and the change lands as a schedule shift in the rotating branch, past the desync; both with the pointer
// at function scope 1016; the guidance dot summed i, j, k 1025 and the speed through magnitude3d 1025 (same code each).
// BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 11 r241 (fast screen; control 1025 at 4694 B). 0xfaa30's body written out at the arming test only (a lead, to
// test the cause) 1065 (4755 B): the entry is then retail's (the index in EDI, the table offset kept in ESI because the
// expansion reuses it, the projectile in EBP, the definition in EBX, all four pushes first; frame 0x114 against
// 0x118); with the predicted site written out too 1077 (4761 B); the predicted site alone 1037 (4700 B). Forms: `armed`
// initialised true at its declaration with the switch's default dropped 1047; the definition looked up after the
// tick's rate local 1026. Body unchanged; BLOCKED-BY 0xfaa30.
// M3 lane GA r144 (24 untried compiled fast trials + 1 diagnostic across 2 batches with 0xfaa30, 0x24590, 0x30bf0,
// 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0 and 0xf8db0 all MATCH every run, 0 caveats; control 1025 at
// 4694/4682 B, +0x2, fr 0x114, al 1147, mk 441): existing projectile_pin_real on speed curve 1026 (4693 B; with forward
// copied ahead of clamp mk 441 -> 397); nested !unknown3 / moved 1025 (same code, magnitude3d still inlined); nested
// guidance rate 1025 (same code); nested collision_count != 10 / action != 2 1024 (with projectile_pin_real 1018, -7,
// under bar and match-only flipped compare; with projectile_object_predicted result bool 1035); existing
// rotate_vector_170d70 or function_x84d9e8 at roll only 1019 (4682 B, fr 0x110, -6, under bar; with nested collision and
// clamp 1032), at all three orientation sites 1052/1062 (with nested collision and clamp 1053/1067). Separate guidance
// and movement forward/up scopes with existing rotate_vector_170d70 or function_x84d9e8 at three orientation sites 1018
// (4646 B, fr 0x11c, mk 378; with clamp and nested collision 1058), at all four rotation sites 1029/1048 (mk 324/286);
// separate forward/up with in-place k,j,i rotating branch 1009 (4694 B, fr 0x120, mk 362; held as a patch, NOT kept:
// match-only moved declarations and scalar copies; without separate forward/up 1126; with clamp and nested collision
// 1069). Diagnostic, reverted: dropping /Ob1 on HEAD 1099 (4778 B, 37/39 calls, over-inlines site 4 and 0x24590).
// Body unchanged at 1025; still BLOCKED-BY 0xfaa30.
// M3 lane GB r147 (96 compiled fast trials across 8 batches with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690,
// 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0 and 0xfc030 all MATCH every run, 0 caveats; control 1025 at 4694/4682 B, +0x2,
// fr 0x114, al 792, mk 411; plain- and full-confirmed): KEPT existing cross3f_staged on the two guidance basis crosses
// -> 976 (-49, 4682/4682 B, 1056/1055 insns, mk 411 -> 387, 0xfaa60 unchanged at 1125, zero new symbols, all 32 file
// peers and 0x24cf66/0x185be0/0x1c4590/0x214ac0/0x214b80 MATCH). Possible fix against retail (NOT kept in closer body):
// function_1ca690's second argument passes &collision where retail 0xf9941 passes &collision.point (+0x8; 1025 alone,
// 1007 with both cross3f). Other /Ob1 trials on 1025: existing cross3f guidance only 976 (same code), movement only 1025,
// both 1006 (4682 B, fr 0x118, mk 381; + b9c60 1006; + flag5 bit_vector_set 1042; all 3 crosses 1069); cross3f_staged
// movement only 1025, both 1006, all 3 1069; single-return projectile_object_predicted 1042 (+ b9c60 + &collision.point
// 1042); function_b9c60 alone 1025; magnitude3d head + vector3f_add_scaled speed curve 1025; point_offset_along_vector
// end point 1025; clean all-helpers with function_x84d9e8 / rotate_vector_170d70 1015 / 1024 (mk 359 / 343). On kept 976:
// length_sq3f, dot3f, magnitude3d head, function_b9c60, collision bit_vector_set, object_flags bitfield, direct collision.t,
// and case-1 break all tie 976; point_offset_along_vector 976 (mk 405); combined helpers 980; range_step 1003 (mk 371);
// avg vector3f_add+scale 1020; pin if/else-if 1021 (mk 376); roll rotate_vector_170d70/function_x84d9e8 1021; projectile_pin_real
// 1023; gravity ternary 1026; manual collision lerp 1026; to_aim vector3d_from_points3d 1028; speed-curve vector3f_add_scaled
// 1028; guidance rotate_vector_170d70 1034; flag5 bit_vector_set 1049; axis cross3f_staged 1052; definition flag bitfield 1054;
// spin / all-4 rotate_vector_170d70 1091 / 1106 (mk 325). Match-pursuit /Ob2 lead (NOT kept: flag, held as a patch; retail
// auto-inlines 0xfaa30 at 0xf8ff7 and 0xfa0a1 while calling it at 0xf96c0, 0xf97b4/0xf97ca and 0xf9975, and calls 0x24590 at
// 0xf9665 and 0xf9a13): dropping /Ob1 + bit_vector_set flag 5 + ternary action condition in the while loop + separate
// guidance/movement forward/up + if/else-if speed clamp + nested collision != 10 / action != 2 + &collision.point +
// single-return predicted + function_b9c60 + cross3f recovers all 39/39 retail call sites (2/5 0xfaa30 inlined, 1/3 0x24590
// inlined) and reaches 891 (function_x84d9e8, 4657 B) / 892 (rotate_vector_170d70, 4654 B) / 894 (cross3f_staged + to_aim,
// 4682 B, mk 252) / 935 (rotate_vector_170d70 + cross3f, 4651 B, al 553, mk 222: entry+loop 1, move+basis 3, roll 3,
// phys+contrail 0, spin 48, tail 65) and with to_aim vector3d_from_points3d recovers exact fr 0x118 and +0x2d first diff
// (918, al 577, mk 263, entry+loop 0; 0xfaa60 moves 1125 -> 1138 under /Ob2); file-local in-place rotation helpers
// (staged j/k cross terms, dot+cross3f/cross3f_staged, and copy-based) 930..1952, 0xfaa60 long collision_count 943 (0xfaa60 1166).
// M3 lane GC r86 (18 untried compiled fast trials across 2 batches on 976 under /Ob1 with 0xfaa30, 0x24590, 0x30bf0,
// 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0 and 0xfc030, plus 0xb77d0/0xb9c60 in batch 2, all
// MATCH every run, 0 caveats; control 976 at 4682/4682 B, +0x2, fr 0x114, 0xfaa60 1125; body unchanged): nested
// `collision_count != 10` / `action != 2` and `vector3f_add_scaled` on `end_point` tie 976 (`4682 B`, same code);
// `s_projectile_target const *` + `vector3d_from_points3d` on `to_aim` 976 (`4683 B`, target pointer alone 1025 at
// `4663 B`); `collision_count > 0` in contrail check 977 (`4682 B`); single-return `projectile_object_predicted`
// (alone or with `function_b9c60`) 993 (`4693 B`, moves `0xfaa60` `1125 -> 1165`); pre-initialized `fraction = 1.0f`
// 1027 (`4663 B`); collision lerp via `scaled_difference3f` + `vector3f_add` 1031 (`4708 B`); `function_x84d9e8` on
// guidance / spin / all 4 rotations 1034 / 1085 / 1091 (`4712 / 4599 / 4581 B`, stays out of line under /Ob1);
// `cross3f` on `axis` 1052 (`4718 B, +0x6, fr 0x118`); ternary action condition in `while` 1057 (`4713 B`); separate
// guidance/movement `forward`/`up` scopes 1075 (`4738 B, fr 0x128`, + `cross3f_staged` movement basis 1116 at `4780 B`);
// speed curve reading `projectile->forward` directly 1083 (`4616 B, fr 0x108`); calling `function_b77d0` 1176 (`4528 B`,
// stays a call under /Ob1). Still BLOCKED-BY 0xfaa30 (file /Ob1).
// M3 lane 2 r232 (fast screen with 0xfaa30, 0x30bf0, 0xfc030 and 0xb77d0 MATCH, 0xfaa60 1125; control 976 at 4682 B):
// retail calls 0xfaa30 at the four sites inside the step loop and expands it at the two outside it, and calls 0x24590
// at both of the loop's magnitude sites; ours calls 0xfaa30 at all six and expands 0x24590. Forms: the contrail's
// elapsed time named inside its block 976 (same code); the average velocity copied from the velocity local 976 (same
// code); `0.5f * fall` 976 (same code); gravity times the remaining time written at both uses with no `fall` local
// 976 (same code); `collision_count > 0` at the contrail test 977. Still BLOCKED-BY 0xfaa30 (file /Ob1). Body
// unchanged.
// M3 lane GA r154 (22 untried compiled /Ob1 fast trials across 2 batches with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0,
// 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030 and 0xb9c60 all MATCH every run, 0xfaa60 1125,
// 0 caveats; control 976 at 4682/4682 B, +0x2; body unchanged): `case 1` `if (projectile_armed) { ... } else break;`
// falling through to `case 2` calling `function_b9c60`, `basis_dot_xzy` on the velocity wake test, `dot3f` on both
// spin `along` dots, and a typed target-unit struct view for `+0xaa`/`+0x13c` all tie `976` (`4682 B`); movement
// basis crosses in retail's `(&up, &forward, &left)` / `(&forward, &left, &up)` order via `cross3f_staged` or
// `cross3f` (or with `cross3f` guidance) `1006` (`4682 B, +0x6`, recovers `0x118` frame; with manual guidance `1014`
// at `4689 B`); `cross3f_staged(&up, &forward, &left)` on guidance `1019` (`4693 B`); `basis_dot_xzy` on all four
// rotation `along` dots `1011` (`4691 B`); `dot3f` on roll / guidance / all four `along` dots `1021` / `1023` / `1054`
// (`4690`/`4690`/`4718 B`); `vector3f_scale` on `average_velocity` `1040` (`4709 B`); `basis_dot_xzy` on guidance
// dot `1042` (`4709 B`); `copy_vector` on loop velocities / movement orientation `1042` / `1054` (`4702`/`4719 B`);
// file-local inline delete-tail helper `1067` (`4596 B`, stays out of line under `/Ob1`); non-fallthrough `case 1`/
// `case 2` calling `function_b9c60` (either case order) `1151` (`4791 B`; with movement `cross3f_staged`/`cross3f`
// `1173` at `4802 B`). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane GC r94 (14 untried compiled /Ob1 fast trials with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690,
// 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0 and 0xfc030 all MATCH every run, 0xfaa60 1125, 0 caveats; control 976 at
// 4682/4682 B, +0x2, fr 0x114; body unchanged): gravity via `bit_vector_test` 976 (4682 B, same code); speed-curve
// update via `vector3f_scale` + `vector3f_add` 976 (4683 B); case 2 reusing `projectile` instead of fresh
// `PROJECTILE_GET` 968 (4688 B, -8, NOT kept: omits retail's 0xfa006 fresh object lookup and moves length away from
// retail's 4682 B); collision lerp via `vector3d_from_points3d` + `vector3f_scale` + `vector3f_add` 1005 (4682 B);
// collision `collision_count != 10 && action != 2` / `< 10 && action != 2` 1019 / 1031 (4690 / 4696 B, fr 0x110);
// spin reading `projectile->rotation_axis` directly 1025 (4663 B); guidance reading `projectile->linear_velocity`
// directly 1025 (4697 B); per-arm `function_faa30` in range check 1026 (4666 B); spin rotating flag dword mask 1034
// (4703 B); loop-head speed via `sqrt(dot3f(...))` 1037 (4663 B); all `projectile->flags` via `bit_vector_test` 1049
// (4718 B); spin in-place `incoming` scalars with `axis` pointer / direct `rotation_axis` 1119 / 1133 (4567 / 4554 B,
// fr 0x108). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// AC770. Still frame 0x114 against 0x118, index EBX against EDI. With vector3f_assign
// on spin, guidance, roll or all turns 1086/1021/1035/1124. Speed step 976, mean 1001,
// real_point3d_set on the endpoint 1010. Aim difference 976, turn axis 1052 (frame 0x118),
// movement basis 1004. Bit 5 saved 1039, set before timer test 999, transition flag 1010.
// Break on cap, stop or both 1031/1028/1074 (both 0x24590 calls restored, frame 0x110,
// either break alone saves the displacement at +0x7c). Skip disabled or unqueried steps 976.
// In-place cross3f_staged pairs for guidance 1014, movement 1008, both 1073.
// The latter two restore frame 0x118. All six 0xfaa30 calls remain against four in retail.
// fr 0x108). Still BLOCKED-BY 0xfaa30 (file /Ob1).
// M3 lane GC r96 (20 untried compiled /Ob1 fast trials across 2 batches with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0,
// 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030 and 0xb9c60 all MATCH every run, 0xfaa60 1112, 0
// caveats; control 976 at 4682/4682 B, +0x2, fr 0x114; body unchanged): speed-curve `forward` ahead of `PIN`,
// speed-curve `+=` with commuted average velocity/speed, flipped `== 0.0f || == 0.0f` speed-curve arm with chained
// velocity copy, commuted range sum + `remaining * fraction` + `average_velocity * step`, and `remaining *= (1.0f - t)`
// all tie `976` (`4682 B`); manual `difference` + `vector3f_add_scaled` `964` (`4682 B`, `-12`, NOT kept: writes out
// existing `vector3d_from_points3d` by hand and loses retail's `[esi+4]`/`[esi+8]` addressing while shifting
// `remaining`/`velocity` stack slots); `if/else` tail action dispatch `983` (`4682 B`); `vector3d_from_points3d` +
// manual velocity blend `996` (`4682 B`); named `distance` local `1011` (`4691 B`); manual `movement` subtraction
// `1014` (`4682 B`); negated `!(v == 0)` + separate `function_11d000`/`function_30bf0` `1017` (`4661 B, fr 0x110`);
// combined `collision_count == 10 || action == 2` `1019` (`4690 B, fr 0x110`); cached roll `cosine`/`sine` `1020`
// (`4669 B`); speed-curve `forward` before two-branch `if/else if` clamp `1021` (`4690 B`); staged-cross in-place
// rotations: guidance+roll `1027` (`4693 B`), roll only `1043` (`4708 B`), guidance only `1050` (`4715 B`); grouped
// `(k + j) + i` guidance dot (`to_aim` or `current` first) `1042` (`4709 B`); contrail `bit_vector_test` + two-return
// `projectile_armed` `1054` (`4718 B`). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane GD r100 (10 untried compiled /Ob1 fast trials with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690,
// 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030, 0xb9c60, 0x1ecf50, 0x146320 and 0x1eb550 all MATCH every run, 0xfaa60
// 1112, 0 caveats; control 976 at 4682/4682 B, +0x2, fr 0x114; body unchanged): existing `dot3f_kij` on the wake dot
// ties 976 (`4682 B`), on guidance 1023 (`4690 B`), and on all four rotation `along` dots 1024 (`4693 B`); existing
// `vector3f_add` + `*= 0.5f` on `average_velocity` 1024 (`4697 B`); existing `physics_gravity_get` 1042 (`4709 B`);
// cross-TU `rotate_direction` at roll / guidance / all four / spin 1021 / 1034 / 1091 / 1097 (`4689 / 4712 / 4588 /
// 4586 B`); existing `rotate_vector_146320` at all four rotations 1091 (`4588 B`). Still BLOCKED-BY 0xfaa30 (file /Ob1).
// Body unchanged at 976.
// M3 lane GA r162 (14 untried compiled /Ob1 fast trials with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690,
// 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030 and 0xb9c60 all MATCH every run, 0xfaa60 1112, 0 caveats; control 976
// at 4682/4682 B, +0x2, fr 0x114; body unchanged): `hit_player |= function_1897c0(...)` 972 (`4682 B`, -4 under keep
// bar and drops retail's branch); flag-5 dword OR through a flags view, arming dword shifts + OR, `to_aim`-first subtracted axis
// products, commuted `turn_rate`/`angle` multiplies, and zero-first range test all tie 976 (`4682 B`); movement
// `cross3f(&up, &forward, &left)` + `cross3f_staged(&forward, &left, &up)` 1006 (`4682 B, +0x6, fr 0x118`); movement
// `cross3f_staged(&forward, &up, &left)` + `cross3f_staged(&left, &forward, &up)` 1025 (`4701 B, +0x6, fr 0x118`);
// roll / guidance `vector3f rotated` temp 1006 (`4682 B, fr 0x11c`) / 1026 (`4709 B, fr 0x11c`); loop-head `k,j,i`
// `sqrt` sum 1010 (`4682 B`); `if/else if` armed dispatch 1048 (`4737 B`); `short` wake player loop 1051 (`4715 B, fr
// 0x110`); guidance `sinf`/`cosf` 1054 (`4718 B`). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane 15 r233 (fast with 0xfaa30 and 0xfc330 MATCH; control 976): the loop-head and the speed curve's else-arm
// average velocity copied from the `velocity` local 976 each, the collision `t` read from the record at both uses 976
// and the guidance angle product written into both the sine and cosine calls 976 (the same code each);
// `collision.unknown24 = NONE;` at the top of the loop body 1011. Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged
// at 976.
// M3 lane 16 r278 (fast screen with 0xfaa30, 0x24590 and 0xfc330, MATCH each run; control 976 at 4682 B, +0x2): the
// collision count as `long` 1017 (4663 B); `hit_player` declared ahead of `remaining` 976; the collision record declared
// first 976; one function-scope contrail index for the head block and the tail block 976 (same code each); the
// collision's 0x800 flag set ahead of the velocity blend 972 (4682 B, under the keep bar, an order picked by score: not
// kept), with the 0.3 normal test moved up beside it 976. Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged.
// M3 lane 15 r239 (fast screens with 0xfaa30, 0x24590 and 0xfc330, MATCH each run; control 976). Reading: retail
// expands 0xfaa30 at the arming-rate site ahead of the movement loop and at the one after the loop (the first expansion
// uses the index times twelve held in ESI for its own lookup) and calls it at the four sites inside the loop, where ours
// calls it at all six; with every callee-saved register taken, retail spills the head's contrail index to a stack cell
// it later shares with a float temporary, which is the 4 bytes of frame ours lacks (0x114 vs 0x118). Forms: the
// definition lookup declared after the contrail head block 1010; `remaining` declared just ahead of the loop 1006;
// `hit_player` declared just ahead of the loop 1005; the arming switch with `armed = true` at its declaration and no
// default arm 998; the head's contrail index passed to both release calls through a `long const &` 1041 (4704 B).
// Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane GB r177 (14 untried compiled /Ob1 fast trials on the 976 base with all 12 matched peers 0xfaa30, 0x24590,
// 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030 and 0xb9c60 MATCH and 0xfaa60
// 1112 every run, 0 caveats on 0xf8eb0; control 976 at 4682/4682 B, +0x2, fr=0x114; body unchanged): existing
// `point_offset_along_vector` on `end_point`, `bit_vector_set` + `TEST_FIELD_BIT` on tail `case 2` `object_flags`, and
// `bit_vector_set` on collision flags 11 and 2 all tie 976 (4682 B, fr=0x114); existing `rotate_vector_170d70` on roll
// alone 1021 (4689 B, fr=0x110), guidance alone 1034 (4712 B, fr=0x114), spin alone 1091 (4595 B, fr=0x104), and all
// four rotations 1106 (4574 B, fr=0x104); `vector3f_add_scaled` in speed curve (alone or bundled with guidance
// `vector3d_from_points3d` and `point_offset_along_vector` on `end_point`) 1028 (4661 B); loop-head `speed` via
// `basis_dot_xzy` 1037 (4663 B) and via `dot3f_kij` 1037 (4702 B); arming flag 5 via `bit_vector_set` 1049 (4718 B);
// guidance `axis` via `cross3f_staged` 1052 (4718 B, +0x6, fr=0x118); definition flags via `bit_vector_test` 1054
// (4718 B). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane GA r178 (14 untried compiled /Ob1 fast trials on the 976 base with all 13 matched peers 0xfaa30, 0x24590,
// 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030, 0xb9c60 and 0xfa170 MATCH and
// 0xfaa60 unchanged at 1112 every run, 0 caveats on 0xf8eb0; control 976 at 4682/4682 B, +0x2, fr=0x114; body
// unchanged): existing `dot3f` on guidance dot and wake length-squared, range `average_speed == 0.0f` arm first, and
// `projectile_armed` using `>= 1.0f` all tie 976 (4682 B, fr=0x114); movement `cross3f(&forward, &up, &left)` +
// `cross3f(&left, &forward, &up)` 1025 (4701 B, +0x6, fr=0x118); `-function_fa170` in the non-underwater gravity arm
// 1026 (4710 B); ternary gravity with `physics_gravity_get` 1026 (4694 B); `bit_vector_test` on pre-loop arming flags
// 1031 (4699 B); movement `left`-only `cross3f(&up, &forward, &left)` 1031 (4666 B); loop-head `length_sq3f(&velocity)`
// or `magnitude3d(&velocity)` 1033 each (4668 B); `bit_vector_test` on `while` and moved flags 1036 (4699 B);
// `vector3f_assign` on guidance `axis` and speed-curve `average_velocity` 1052 (4716 B, +0x6, fr=0x118); head
// `bit_vector_test` + tail `case 2` `object_flags.unknown0` bitfield 1054 (4718 B); `vector3f_add` +
// `scale_vector_by_double` on `average_velocity` 1062 (4722 B, fr=0x11c). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body
// unchanged at 976.
// M3 lane GB r184 (16 untried compiled /Ob1 fast trials on the 976 base with all 15 matched peers 0xfaa30, 0x24590,
// 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030, 0xb9c60, 0xfa170, 0x29c860 and
// 0x293130 MATCH unless noted and 0xfaa60 unchanged at 1112 every run, 0 caveats on 0xf8eb0; control 976 at 4682/4682
// B, +0x2, fr=0x114; body unchanged): existing `point_offset_along_vector` on collision velocity blend, commuted
// `(speed + magnitude3d(&velocity)) * 0.5f`, movement `up`-only `cross3f_staged(&forward, &left, &up)` and
// `cross3f(&forward, &left, &up)` (changes 18 rows), loop-head `magnitude3d(&projectile->linear_velocity)`, commuted
// `unknown15c + unknown158` arming add, negated `!(velocity == 0)` movement guard alone, and
// `(real)sqrt(length_sq3f(&movement))` distance all tie 976 (4682 B); `double angle` in guidance turn 995 (4682 B,
// loses 0xfa100); `vector3f_scale` + `vector3f_add` `end_point` 999 (4695 B); existing `cross3f` on spin crosses 1002
// (4687 B, +0x6); cross-TU `function_29c9ee` and `function_293133` on guidance turn 1017 (4690 B) and 1018 (4686 B);
// plain `cross3f(&up, &forward, &left)` + `cross3f(&forward, &left, &up)` on guidance basis 1019 (4693 B); speed-curve
// `average_velocity` via `vector3f_add` + `scale_particle_vector_2b` 1020 (4703 B); speed-curve velocity step via
// `point_offset_along_vector` 1028 (4661 B). Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// M3 lane GB r190 (14 untried compiled /Ob1 fast trials on the 976 base with all 13 matched peers 0xfaa30, 0x24590,
// 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xf86f0, 0xf8db0, 0xfc030, 0xb9c60 and 0xfa170 MATCH and
// 0xfaa60 unchanged at 1112 every run, 0 caveats on 0xf8eb0; control 976 at 4682/4682 B, +0x2, fr=0x114; body
// unchanged): prefix `++projectile->unknown1aa` with explicit timer additions, a 1-bit bitfield view on
// `projectile->unknownc1` (keeping `0xfc330` MATCH), commuted `function_1e9700(19) * turn_rate`, mixed `cross3f` +
// `cross3f_staged` pairs on the guidance basis (either order), `dword` wake player loop index, and
// `object->object_flags.unknown0` bitfield in tail `case 2` all tie `976` (`4682 B, fr=0x114`); negated arming
// `!(projectile->unknown158 < 1.0f)` scores `1003` (`4682 B`); 2-use range `travel = average_speed * remaining`
// scores `1003` (`4663 B`); 2-use speed-curve `scale = projectile->unknown16c` scores `1007` (`4663 B`); reusing
// the outer `while`-loop `forward` in the speed curve scores `1022` (`4644 B, fr=0x108`); shared `one_minus_t`
// weighted collision velocity lerp scores `1029` (`4709 B`); movement `left`-only `cross3f_staged(&up, &forward,
// &left)` scores `1031` (`4666 B`); cached `cosine`/`sine` in the rotating branch scores `1034` (`4647 B`). Still
// BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 976.
// F657. Still 0x114 against 0x118, index in EBX against EDI and six 0xfaa30 calls against four.
// Post-switch flag word 1003, timer result for both store and test 1025, OBJECT_DATUM_GET target 976,
// guidance flag word 1025. Staged cross with vector3f_scale and vector3f_add_scaled for guidance, roll
// or spin 1005, 1039, 1035. Spin in place with cross3f_staged alone 1103. Four dots before scaling 1054.
// Component loops for speed change, mean or both 1065, 1053, 1049 put velocity at +0x10 but expand both
// magnitude3d calls. Aim and endpoint component loops 1030 and 978.
// M3 lane 11 r273 (fast screens with 0xfaa30, 0x24590, 0x30bf0, 0xf8de0, 0xfa100, 0x1ca690, 0xfc330, 0xf87f0, 0xfc030,
// 0xf8200, 0xfd7d0, 0xfd4c0 and 0xfd560 MATCH each run; control 976 at 4682/4682 B). KEPT, a behaviour fix: 0x1ca690
// compares its second argument with stored positions and stores it as one, and retail 0xf9941 passes it esp+0xd8, the
// collision record (+0xcc) plus 8, its point; the body passed the record itself. The fix alone 1025 (4663 B): rows 900
// to 1000, in step with retail before it, move by a few instructions. With the aim difference
// through the existing vector3d_from_points3d 980 (4682 B), and the target read through one pointer used at its three
// reads, as 0xf87f0 reads it, 975 (4682 B): this form is the body now. Other forms, each with the fix: the target pointer
// without the aim call 1025 (4663 B); 0xfaa60's collision count as `long` 1019 (4692 B), with the aim call 1034 (4704 B);
// the movement crosses through cross3f_staged 1007 (4688 B), with the aim call 1000 (4683 B); the wake test through
// length_sq3f 1025 (4663 B); on the aim call, the forward copy ahead of the clamp (retail's order) 980 (4682 B), the
// clamp through projectile_pin_real 1023 (4690 B), both 1023 (4690 B); the kept form with projectile_pin_real 1023
// (4690 B), and with the end point through point_offset_along_vector 1013 (4693 B). NOT kept: none is below 975.
// Without the fix, 0xfaa60's count as `long` 1042 (4710 B). Left: the 0xfaa30 sites, 0x24590 expanded at the movement
// distance where retail calls it, frame 0x114 against 0x118. Still BLOCKED-BY 0xfaa30 (file /Ob1).
// M3 lane 11 r274 (fast screens with 0xf8200, 0xfbfd0, 0xfaa30, 0xfc330, 0xa85c0 and 0xfcbc0 MATCH each run; control
// 975 at 4682/4682 B, +0x2). Forms alone: the collision record's material given its own type 980 (4682 B); the
// definition's first flag through its bit field 1054 (4718 B); the target read from the projectile at each use, no
// pointer local 980 (4682 B); the spin axis read at each use, no pointer local 1025 (4664 B); the tick counter raised
// ahead of the timer 977 (4682 B); the flag, target and axis forms together 1054 (4718 B). 0xfaa60's new body leaves
// this function at 975.
// With that record typed: the collision arms as nested tests with the limit's arm last 980, the turn fraction clamped
// by an if chain 1021 (4690 B), flag 5 through bit_vector_set 1049 (4718 B), the three rotations through
// rotate_vector_170d70 1080 (4578 B), cross3f for the guidance basis 980, for the movement crosses 990 (4683 B),
// magnitude3d for the speed 980, a break in the action switch 980; in pairs: nested + clamp 1025, + flag 1049, +
// rotations 1114, + guidance crosses 980, + movement crosses 1017; clamp + flag 1046, + rotations 1139, + guidance
// crosses 1021, + movement crosses 1060; flag + rotations 1073, + guidance crosses 1049, + movement crosses 1053;
// rotations + guidance crosses 1087, + movement crosses 1125; both crosses 990.
// With the record typed and 0xfaa60's count as `long` (1034): nested 1035, clamp 1004, flag 1016, rotations 1042, the
// first loop test as a ternary 1024; nested + clamp 1015, + flag 1017, + rotations 1101, + ternary 1020; clamp + flag
// 1047, + rotations 1087, + ternary 1038; flag + rotations 1066, + ternary 1013; rotations + ternary 960 (4590 B);
// nested + clamp + flag 1048, + rotations 1120, + ternary 1030; nested + flag + rotations 1087, + ternary 1001; nested
// + rotations + ternary 1036; clamp + flag + rotations 1074, + ternary 1037; clamp + rotations + ternary 995; flag +
// rotations + ternary 1095; without the nested tests 1107, the clamp 1105, the flag 1035, the rotations 1035, the
// ternary 1096; all five 1112. NOT kept: the only one below 975 needs `action == 0 ? true : ...` for `||`, a ternary
// that only steers the branches. Body unchanged at 975. Still BLOCKED-BY 0xfaa30 (file /Ob1).
// @retail 0xf8eb0
void function_f8eb0(long projectile_index, vector3f *displacement)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	real remaining = g_510c54->rate;
	bool hit_player = false;
	short collision_count = 0;
	s_collision_result_1697c0 collision;

	if (!TEST_FIELD_BIT(projectile->flags.unknown1))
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

	projectile->unknown160 += projectile->unknown164;
	projectile->unknown1aa++;

	bool armed;

	switch (definition->unknownc0)
	{
	case 1:
		armed = TEST_FIELD_BIT(projectile->flags.unknown2);
		break;
	case 2:
		armed = TEST_FIELD_BIT(projectile->flags.unknown4);
		break;
	case 3:
		armed = TEST_FIELD_BIT(projectile->flags.unknown11);
		break;
	default:
		armed = true;
		break;
	}
	if (TEST_FIELD_BIT(projectile->flags.unknown5) || TEST_FIELD_BIT(projectile->flags.unknown3) || armed)
	{
		if (!TEST_FIELD_BIT(projectile->flags.unknown5))
			projectile->flags.unknown5 = true;
		projectile->unknown158 += projectile->unknown15c;
		if (projectile->unknown158 >= 1.0f)
			function_faa30(projectile_index, 1);
	}

	while (remaining > 0.0f &&
		(projectile->action == 0 || projectile->action == 1 && !projectile_armed(projectile)) &&
		!TEST_FIELD_BIT(projectile->flags.unknown3) && !(projectile->unknownc1 & 1) &&
		!TEST_FIELD_BIT(projectile->flags.unknown14) && projectile->parent_object_index == NONE)
	{
		vector3f velocity = projectile->linear_velocity;
		vector3f average_velocity = projectile->linear_velocity;
		real speed = (real)sqrt(length_sq3f(&projectile->linear_velocity));
		real average_speed = speed;
		real starting_remaining = remaining;
		point3f end_point;
		vector3f forward;
		vector3f up;
		bool moved = false;

		collision.unknown24 = NONE;

		s_projectile_target const *aim_target = &projectile->target;

		if (aim_target->object_index != NONE && function_badc0(aim_target->object_index, NONE) &&
			projectile->unknown18c > 0.0f)
		{
			byte *target = (byte *)PROJECTILE_GET(aim_target->object_index);
			real turn_rate = projectile->unknown18c;

			if (((1 << target[0xaa]) & 3) && *(long *)(target + 0x13c) != NONE)
				turn_rate *= function_1e9700(19);

			point3f aim_point;
			vector3f to_aim;
			vector3f axis;
			vector3f const *current = &projectile->linear_velocity;

			function_f87f0(projectile_index, &aim_point);
			vector3d_from_points3d(&projectile->position, &aim_point, &to_aim);
			axis.i = current->j * to_aim.k - current->k * to_aim.j;
			axis.j = current->k * to_aim.i - to_aim.k * current->i;
			axis.k = to_aim.j * current->i - current->j * to_aim.i;
			if ((TEST_FIELD_BIT(definition->flag_bits.unknown8) ||
				current->k * to_aim.k + current->j * to_aim.j + current->i * to_aim.i > 0.0f) &&
				function_30bf0(&axis) > 0.0f)
			{
				real angle = turn_rate * remaining;
				real sine = (real)sin(angle);
				real cosine = (real)cos(angle);
				real incoming_i = velocity.i;
				real incoming_j = velocity.j;
				real incoming_k = velocity.k;

				real along = (axis.i * incoming_i + axis.k * incoming_k + axis.j * incoming_j) * (1.0f - cosine);

				velocity.i = cosine * incoming_i + along * axis.i - (axis.k * incoming_j - axis.j * incoming_k) * sine;
				velocity.j = cosine * incoming_j + axis.j * along - (axis.i * incoming_k - axis.k * incoming_i) * sine;
				velocity.k = cosine * incoming_k + axis.k * along - (axis.j * incoming_i - axis.i * incoming_j) * sine;

				if (TEST_FIELD_BIT(definition->flag_bits.unknown6))
				{
					forward = to_aim;
					up = projectile->up;
					vector3f left;

					function_30bf0(&forward);
					cross3f_staged(&forward, &up, &left);
					cross3f_staged(&left, &forward, &up);
					function_30bf0(&up);
					function_b75a0(projectile_index, NULL, &forward, &up, NULL, false);
				}
			}
		}

		if (!TEST_FIELD_BIT(projectile->flags.unknown8))
		{
			if (definition->unknown17c != 0.0f && definition->unknown180 != 0.0f)
			{
				real t = PIN((projectile->unknown194 - definition->unknown18c * projectile->unknown16c) *
					definition->unknown194, 0.0f, 1.0f);
				vector3f forward = projectile->forward;
				real new_speed = ((definition->unknown180 - definition->unknown17c) * t + definition->unknown17c) *
					projectile->unknown16c;
				real delta = new_speed - projectile->unknown190;

				projectile->unknown190 = new_speed;
				projectile->unknown194 += new_speed * remaining;
				velocity.i = forward.i * delta + velocity.i;
				velocity.j = forward.j * delta + velocity.j;
				velocity.k = forward.k * delta + velocity.k;
				average_velocity.i = (projectile->linear_velocity.i + velocity.i) * 0.5f;
				average_velocity.j = (projectile->linear_velocity.j + velocity.j) * 0.5f;
				average_velocity.k = (projectile->linear_velocity.k + velocity.k) * 0.5f;
				average_speed = (magnitude3d(&velocity) + speed) * 0.5f;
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

		real gravity;

		if (TEST_FIELD_BIT(projectile->object_flags.unknown3))
			gravity = definition->unknown170 * *(real *)g_51e9c4;
		else
			gravity = definition->gravity_scale * *(real *)g_51e9c4;

		real fall = gravity * remaining;

		velocity.k -= fall;
		average_velocity.k -= fall * 0.5f;

		real fraction;

		if (definition->maximum_range != 0.0f &&
			projectile->distance_traveled + average_speed * remaining > definition->maximum_range)
		{
			if (average_speed != 0.0f)
				fraction = (definition->maximum_range - projectile->distance_traveled) / (average_speed * remaining);
			else
				fraction = 0.0f;
			function_faa30(projectile_index, 1);
		}
		else
		{
			fraction = 1.0f;
		}

		real step = fraction * remaining;

		end_point.x = step * average_velocity.i + projectile->position.x;
		end_point.y = step * average_velocity.j + projectile->position.y;
		end_point.z = step * average_velocity.k + projectile->position.z;

		if (collision_count == 10)
		{
			function_faa30(projectile_index, 1);
			remaining = 0.0f;
		}
		else if (projectile->action == 2)
		{
			remaining = 0.0f;
		}
		else
		{
			moved = true;
			if (function_fc030(projectile_index, &end_point, &collision))
			{
				real t = collision.t;
				vector3f difference;

				remaining = (1.0f - t) * remaining;
				vector3d_from_points3d((point3f const *)&projectile->linear_velocity, (point3f const *)&velocity, &difference);
				vector3f_add_scaled(&projectile->linear_velocity, &difference, t, &velocity);
				projectile->flags.unknown11 = true;
				if (collision.normal.k > 0.3f)
					projectile->flags.unknown2 = true;
				function_1ca9f0(projectile_index, collision.object_index);
				collision_count++;
				projectile->ignore_object_index = NONE;
				function_faa60(&velocity, projectile_index, &collision, &end_point, displacement, collision_count);
				function_1ca690(projectile_index, &collision.point, 2, definition->unknownc2, 1);
			}
			else
			{
				remaining = 0.0f;
			}
		}

		if (!TEST_FIELD_BIT(projectile->flags.unknown3) && moved)
		{
			vector3f movement;
			forward = projectile->forward;
			up = projectile->up;

			vector3d_from_points3d(&projectile->position, &end_point, &movement);
			projectile->distance_traveled += magnitude3d(&movement);

			if (!hit_player && definition->unknown13c != NONE)
			{
				for (long local_player_index = 0; local_player_index < 4; local_player_index++)
				{
					if (function_1897c0(local_player_index, projectile->unknownc4, definition->unknown13c,
						&collision.location, &projectile->position, &movement))
					{
						hit_player = true;
					}
				}
			}

			if ((definition->flags & 1) && (velocity.i != 0.0f || velocity.j != 0.0f || velocity.k != 0.0f))
			{
				forward = velocity;
				if (function_30bf0(&forward) > 0.0f)
				{
					vector3f left;

					left.i = up.j * forward.k - up.k * forward.j;
					left.j = up.k * forward.i - forward.k * up.i;
					left.k = forward.j * up.i - up.j * forward.i;
					up.i = left.k * forward.j - left.j * forward.k;
					up.j = forward.k * left.i - left.k * forward.i;
					up.k = left.j * forward.i - forward.j * left.i;
					if (function_30bf0(&up) == 0.0f)
						function_30bf0(function_11d000(&forward, &up));
				}
				else
				{
					forward = projectile->forward;
				}

				real incoming_i = up.i;
				real incoming_j = up.j;
				real incoming_k = up.k;

				real along = (forward.i * incoming_i + forward.k * incoming_k + incoming_j * forward.j) * (1.0f - projectile->rotation_cosine);

				up.i = along * forward.i + incoming_i * projectile->rotation_cosine -
					(forward.k * incoming_j - incoming_k * forward.j) * projectile->rotation_sine;
				up.j = forward.j * along + incoming_j * projectile->rotation_cosine -
					(incoming_k * forward.i - forward.k * incoming_i) * projectile->rotation_sine;
				up.k = forward.k * along + incoming_k * projectile->rotation_cosine -
					(forward.j * incoming_i - incoming_j * forward.i) * projectile->rotation_sine;
			}
			else if (TEST_FIELD_BIT(projectile->flags.rotating))
			{
				vector3f const *axis = &projectile->rotation_axis;
				vector3f rotated;
				real along;

				along = (forward.k * axis->k + forward.j * axis->j + axis->i * forward.i) * (1.0f - projectile->rotation_cosine);
				rotated.i = axis->i * along + projectile->rotation_cosine * forward.i -
					(forward.j * axis->k - forward.k * axis->j) * projectile->rotation_sine;
				rotated.j = forward.j * projectile->rotation_cosine + along * axis->j -
					(forward.k * axis->i - axis->k * forward.i) * projectile->rotation_sine;
				rotated.k = forward.k * projectile->rotation_cosine + along * axis->k -
					(axis->j * forward.i - forward.j * axis->i) * projectile->rotation_sine;
				forward = rotated;

				along = (up.k * axis->k + up.j * axis->j + axis->i * up.i) * (1.0f - projectile->rotation_cosine);
				rotated.i = axis->i * along + projectile->rotation_cosine * up.i -
					(up.j * axis->k - up.k * axis->j) * projectile->rotation_sine;
				rotated.j = up.j * projectile->rotation_cosine + along * axis->j -
					(up.k * axis->i - axis->k * up.i) * projectile->rotation_sine;
				rotated.k = up.k * projectile->rotation_cosine + along * axis->k -
					(axis->j * up.i - up.j * axis->i) * projectile->rotation_sine;
				up = rotated;
			}

			function_b75a0(projectile_index, &end_point, &forward, &up, &collision.location, false);
			function_b7740(projectile_index, &velocity, NULL, false);
			function_1c4b00(projectile_index, &velocity, NULL, 1);
			if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
			{
				function_b9b90(projectile_index, false);
				function_b7360(projectile_index);
				function_bba20(projectile_index);
			}
			if (remaining > 0.0f && collision_count != 0)
			{
				long contrail_index = function_fd410(projectile_index);

				if (contrail_index != NONE)
					contrail_update(contrail_index, false, starting_remaining - remaining);
			}
		}
	}

	switch (projectile->action)
	{
	case 1:
		if (!projectile_armed(projectile))
			return;
		if (projectile_object_predicted(projectile_index))
			function_faa30(projectile_index, 2);
		else
			function_fc330(projectile_index, collision_count == 0, remaining);
		// fall through
	case 2:
		if (projectile_object_predicted(projectile_index))
		{
			s_projectile *object = PROJECTILE_GET(projectile_index);

			if (!(*(byte *)&object->object_flags & 1))
			{
				if (function_b9d20(projectile_index))
					function_bef30(projectile_index, 1, 0, 0, false);
				*(dword *)&object->object_flags |= 1;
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
void function_a85c0(long projectile_index, s_collision_result_1697c0 const *collision, vector3f const *direction,
	bool unknown, real scale_a, real scale_b);

/* the effect parameters of a projectile's impact effects: its owner, and
   the object it hit */
PRIVATE __forceinline void projectile_impact_effect_parameters(s_effect_parameters *parameters, long projectile_index,
	long tag_index, s_collision_result_1697c0 const *collision, bool flag2)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	parameters->tag_index = tag_index;
	parameters->owner.unknown0 = projectile->unknownc4;
	parameters->owner.unknown4 = *(long *)((byte *)projectile + 0xc8);
	parameters->owner.unknown8 = *(short *)((byte *)projectile + 0xc2);
	if (flag2)
		parameters->flags |= 4;
	else
		parameters->flags &= ~4;
	if (collision->type == 4)
	{
		parameters->flags |= 1;
		parameters->object_index = collision->object_index;
		parameters->unknown18 = collision->node_index;
	}
}

/* a projectile's collision: damage to what it hit, the response of the
   material hit (detonating, bouncing, reflecting, attaching), the impact
   effects and sounds, then the projectile's action */
// MiniMax B (11-19): no new form tried this round, no lower score (1196): our frame is 0x220 against retail's 0x218,
// so every later offset is shifted, and the velocity and request homes and the material lookup's convention still
// differ behind that frame; this round's classification of the differing pairs shows they are structural (globals and
// register homes) and not stack displacements alone.
// MiniMax R (11-16): no new form, no lower score (1196): our frame is 0x220 against retail's 0x218, so every later offset is shifted, and the velocity and request homes and the material lookup's convention still differ behind that frame.
// MiniMax A (11-14): no new form, no lower score (1196): the frame is 0x220 against retail's 0x218, this build pushes
// ebp where retail keeps the state in esi, and the tag's home is at esp+0x228 where retail has it at esp+0x220, so
// every later offset is shifted.
// MiniMax H (11-14): no new form, no lower score (1196): this round re-read the diff: the frame stays 0x220 against retail's 0x218 and the tag's home stays four bytes higher, and the collision count's width change was measured before at 1190 only by regressing the caller from 946 to 1037.
// MiniMax D (11-14): no new form, no lower score (1196): the frame is still 0x220 against retail 0x218, the velocity still arrives on the stack where retail takes it in eax, and 0xfd7d0 register arguments still differ.
// MiniMax B (11-13): no new form, no lower score (1196): the frame is 0x220 against retail's 0x218, this build pushes ebp where retail keeps the state in esi, and the tag's home is at esp+0x228 where retail has it at esp+0x220, so the body's register plan differs from the first instruction.
// MiniMax H (11-12): no new form, no lower score (1196): the frame is still 0x220 against retail's 0x218, the velocity argument still arrives on the stack where retail takes it in eax and keeps it in a callee-saved register, and 0xfd7d0's register arguments still differ.
// MiniMax S (11-11): no new form, no lower score (1220); retail's frame is eight bytes smaller and it keeps the biped in ebp where ours keeps it in ebx, and no form tried this round matches both, so the body stands as found.
// MiniMax G (11-11): the material index is a dword local here, so the call to 0xfd7d0 pushes it raw as retail
// does instead of sign-extending a word, and the store into the projectile keeps its 16-bit width.
// MiniMax S (11-10): no new form, no lower score (1190); the frame is 0x220 against retail's 0x218, the velocity argument arrives on the stack where retail takes it in eax and keeps it in a callee-saved register, and the collision, effect and sound homes still differ. The sound and effect records start at the same address as retail's, so the eight extra frame bytes sit in the small scalar homes; the velocity pointer is kept in esi on both sides, but only retail's callers hand it over in eax.
// MiniMax G (11-12): no new form tried this round, no lower score (1196): the frame is still 0x220 against
// retail's 0x218 and the velocity argument still arrives on the stack instead of in eax.
// MiniMax C (11-14): no new form, no lower score (1196): the frame is 0x220 against retail's 0x218, the velocity arrives on the
// stack where retail takes it in eax, and the callee 0xfd7d0 still takes its projectile index in eax and three of its six
// out-pointers in ecx, edx and edi; that split is the callee's own convention, which is not this lane's file.
// MiniMax C (11-15): no new form, no lower score (1196): retail's 0xfd7d0 is decoded now - eax takes the projectile index, ecx,
// edx and edi take the three effect out-pointers and the stack slots 1..7 take the point, the definition, the index, the element
// index and the three sound out-pointers - and the callee is in this file, so the split is ours to give. Declaring 0xfd7d0 in that
// order (point, effects, index, element_index, sound0, object_index, effect0, effect1, effect2, sound1, sound2) with the grouped
// NONE block takes 0xfd7d0 from 69 to 66, but this function's call setup then grows (1234 at 4868 bytes against retail's 4828),
// so it is reverted.
// MiniMax I (11-15): no new form, no lower score (1196): the frame is 0x220 against retail's 0x218, the velocity arrives on the stack where retail takes it in a register, and 0xfd7d0's register arguments still differ, which is the callee's own split.
// MiniMax S (11-15): no new form, no lower score (1196): the frame is 0x220 against retail's 0x218, the velocity arrives on the stack where retail takes it in eax, and the callee 0xfd7d0 still takes its projectile index in eax and three of its six out-pointers in ecx, edx and edi; reordering that declaration trades 0xfd7d0's own score for this one's length.
// score 1010 (was 1112): shared helpers in place of hand-written steps and retail's response chain (r274, at the note's end;
// plain confirmed 1010 at 4780/4828 B). Earlier 1112 (was 1125): Velocity noise scaling via existing scale_vector_by_double (plain confirmed 1112 at 4812/4828 B,
// matching retail 0xfb563..0xfb5c6 x87 random-range + fadd + triple fmul/fstp). Earlier 1125 (was 1168): Bounce block parallel vector and existing vector3f_scale for perpendicular and parallel
// (plain confirmed 1125 at 4808/4828 B, aligned 920 -> 915, masked 497 -> 419; restores retail's xmm5 zero coloring).
// Earlier 1115 (was 1146): Retail owner-store order and internal flag2 update in projectile_impact_effect_parameters,
// two-statement scale_a clamp, settled testing response_type == 3, 2-arm bit_vector_set on object_flags bit 3,
// basis_dot_xzy falloff, NUMBEROF loops, request.location.flags-first init, and tail case 1/6 before case 0 (plain
// confirmed 1115 at 4828/4828 B, aligned 752 -> 716, masked 635 -> 591). Earlier 1146 (was 1160): Frame 0x21c versus
// retail's 0x218. Velocity arrives in EAX.
// The material store is now a word, but its home, the definition register and normalization still differ.
// Earlier builds reserved 0x220, stacked velocity and assigned 0xfd7d0's output registers differently.
// Round 1 of #1061 (logic walk against retail, all blocks): no statement-level behaviour difference found except the
// two below. collision_count is a dword in retail (`cmp dword ptr [esp+0x23c], 1`; the caller does `movsx edx, ax;
// push edx`): `long collision_count` 1190 -> 1180 (4848 -> 4836 bytes) and caller 0xf8eb0 then pushes it as retail
// does, but scores 946 -> 1037 (4691 -> 4718 bytes, positional shift), so it is not kept (the type changes no behaviour).
// Source order (round 2 of #1061): retail stores NONE to the damage record's material (+0x7c) BEFORE calling 0xd6660
// in both damage scopes, and 0xd6660 then overwrites it with g_47d8e0; the store now comes first, as retail's. No
// behaviour change: g_47d8e0 is a constant NONE (src/unknown_187ec0.cpp, never written), so either order leaves NONE
// (score unchanged). A goto to share the
// `*velocity = *g_4687a4` tail 1180 (same bytes). Retail inlines function_faa30 at three of its four sites (the
// unknowndc^2 test and both action-switch arms) and calls it only in the 0.09 block; ours calls all four.
// Earlier 1162 (was 1185): frame 0x220 versus 0x218, velocity on the stack versus eax, input normalization and effect scheduling remain.
// Independent damage scopes 1162 (kept); direct sound/late effects/both/scoped both 1223/1185/1223/1199; role names/chains/external normalization 1185/1185/1323.
// Full count/potential conjunction/input aggregate/assignment helper/uninitialized direction 1201/1216/1198/1198/1185; array aggregates/plain loop/unsigned index 1166/1348/1185.
// Those eight forms on damage scopes 1169/1199/1199/1194/1162/1162/1348/1162; coordinated velocity positions 1185/1185/1185/1201/1201.
// Input copy/full normalization/intermediate normalization first 1186/1186/1198; on damage scopes 1163/1159/1170 (1159 three-point tail restored).
// DH round 218: existing sound producer 1272; with complete position aggregate, readonly aggregate,
// sound record name, aggregate/name, both sound/effect array names, aggregate/array names and
// caller inline declaration all 1272. Every form 4728/4828 bytes, frame unchanged; all restored.
// DH round 232: Producer-phase effect/sound/both array defaults 1191/1191/1157;
// primary-scale default at selection 1189, with effect/sound/both defaults 1205/1205/1211;
// both arrays and both scale defaults at their real phases 1201. Five-point 1157 at
// 4832/4828 bytes rejected; primary-scale lifetime recovers frame 0x21c but regresses.
// All executable forms restored; frame 0x220/0x218 and velocity transport remain.
// Round 248: effect-result case orders 1162/1161/1162/1161; terminal action orders 1174/1162;
// paired dispatch/action orders 1174/1161. Native tag-array, direction-workspace, both,
// damage-record, array/record and all paired role names 1162 each. All restored; frame,
// velocity contract, native request homes and setter expansion still differ.
// DH round 234: shared reflection scaler/live material flags/readonly response combinations
// 1179/1162/1179/1162/1179/1162/1179; all with the real normal receiver 1194 at retail
// length. All restored; frame 0x220/0x218 and velocity/request homes remain.
// Round 402: distance fraction/path/shared difference, seven subsets,
// 1207/1207/1162/1207/1207/1207/1207; complete graph with native product bounds 1199.
// Damage tag at every use with live mode/response flags, four subsets, 1203/1201/1203/1201;
// those with native dword collision count 1201/1181/1201/1181. All restored;
// frame 0x220/0x218, velocity contract and request homes remain.
// Round 284: Independent effect/sound long or dword counters at their producers, four
// combinations 1162 each; those with the collision routine declared inline 1162 each.
// Original shared counter and declaration restored; frame and velocity contract remain.
// Round 430: marker/request producer declarations and complete effect/sound phase scope,
// seven subsets 1162/1162/1162/1162/1162/1208/1208; complete graph with request before spatial input 1208.
// Last three recover frame 0x218 but shrink to 4768/4828 bytes; velocity stays stacked. Original restored.
// Round 213: existing final-velocity friction/noise/rest helper producers, seven subsets,
// 1162 each; complete graph with reflected receiver setter 1162. Original body restored;
// frame 0x220/0x218 and velocity/request homes remain.
// Round 440: Native normal/point/both geometry values 1329/1262/1362, producer and entry storage alike;
// both library-copy forms 1362. Frames 0x228/0x234 regress; original geometry reads and every body statement restored.
// Native material-value callee and consistent call construction 1190; restored with the exact-only callee.
// Round 22 (m3 lane 15): 1197 -> 1190 from 0xfd4c0 taking the material type (both calls wrap the index). The
// velocity stays on the stack because the unmatched 0xfd7d0 takes an out-pointer in ESI, so ours reloads the
// velocity after that call (BLOCKED-BY 0xfd7d0); retail also pushes the material to it raw (16-bit parameter).
// Material local as c_type_47f957 1210; second lookup from c_type_47f957(damage.material_index) 1196; the damage
// record view's material field typed c_type_47f957 1196 (0xfc330 527 -> 522); both 1210; one function-scope
// damage record 1197 (frame 0x278).
// Round 34 (m3 lane 11): still BLOCKED-BY 0xfd7d0 at entry (our build gives it register pointers in EBX/EDI/ESI/ECX and
// a `long` element where retail passes EAX/EDI/EDX/ECX and pushes the 16-bit value raw). The three projectile flag
// sets of the stop arm as three dword ORs 1190 (same code, VC merges them into one `or 0x814`); through the existing
// bit_vector_set 1279 (4904 bytes): retail's exact three-store sequence, frame 0x21c, the projectile in EBX and the
// response pointer spilled to [esp+0x14] as retail (aligned difference 850 -> 748), but longer. Reflection dot
// through dot3f 1190; grouped `k + (j + i)` 1190 (retail's j, i, k evaluation; masked difference 620 -> 613);
// `j + (i + k)` 1190; `k + (j + i)` with the j operands swapped 1190 (same code).
// Round 36 (m3 lane 11): the reflect arm's object-flag toggle through bit_vector_set(&object_flags, 3, !bit)
// 1192 (retail's two loads, plus a `not cl`); as a bitfield assignment 1277 (4900 bytes). 0xfd7d0 is the
// blocker: with 0x1883e0's class parameters (diagnostic) 0xfd7d0 62 -> 69 and this 1220. Retail's velocity in
// ESI also lets it tail-merge the two `*velocity = *g_4687a4` copies; ours keeps both.
// Round 215: complete native offset/perpendicular/reflected aggregate producers,
// seven nonempty subsets 1190 each; all three readonly completed vectors 1190.
// Original body, vector operands, arithmetic trees, damage scopes and interfaces restored;
// frame 0x220/0x218 and velocity/request homes remain.
// Round 229: full-width potential/settled/created carrier subsets 1213/1197/1222/1187/1216/1206/1229;
// all three short 1228. Created long gains only three and is rejected; all original Boolean
// carriers and executable source restored. Frame 0x220/0x218, velocity and request homes remain.
// MiniMax R (11-11): no new form tried this round, no lower score (1220): the body is 4856 bytes against retail's 4828, so 28 bytes are extra here, and the differences sit in many separate blocks rather than in one local's home.
// MiniMax A (11-13): no new form, no lower score (1196): our frame is 0x220 against retail's 0x218, so every later offset is shifted.
// MiniMax S (11-16): no new form, no lower score (1196): the frame is still 0x220 against retail's 0x218, the velocity arrives on the stack where retail takes it in eax, and the callee 0xfd7d0 still takes its projectile index in eax and three of its six out-pointers in ecx, edx and edi; reordering that declaration trades the callee's own score for this one's length. Retail's own convention stacks five arguments (`ret 0x14`) after the velocity in eax, with the projectile index the second of them and the collision result the third, so its parameter order differs from this one; changing a parameter order is a form the rules forbid, so retail's order is reported instead.
// MiniMax C (11-16): no new form, no lower score (1196): the frame is still 0x220 against retail's 0x218, the velocity still
// arrives on the stack where retail takes it in eax, and retail's own parameter order for the callee 0xfd7d0 differs from this one;
// changing a parameter order is a form the rules forbid, so retail's order is reported instead.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (1196): the frame is still 0x220 against retail's 0x218, the velocity still
// arrives on the stack where retail takes it in eax, and retail's own parameter order for the callee 0xfd7d0 differs from this
// one; a parameter order may not change, so retail's order is reported instead.
// MiniMax E (11-17): no new form, no lower score (1196): the frame is still 0x220 against retail's 0x218, the velocity still
// arrives on the stack where retail takes it in eax, and retail's own parameter order for the callee 0xfd7d0 differs from this
// one, a change the rules forbid, so retail's order is reported instead.
// Signed-short material kept at 1146 and 4828/4828 bytes. Early primary/secondary
// scale defaults 1159/1214, with short material 1145/1172. Both defaults 1209,
// with short material 1166. Existing material class throughout 1213. NOT kept:
// the extra primary-default change gains one beyond the short material, and the
// other forms regress. Frame and definition homes still differ.
// Component setter for input/fallback/both/marker/input and marker/fallback and marker/all 1153/1145/1131/1132/1152/1144/1160.
// All three fixed-size copies 1146. One reinitialized damage record scoped to the damage and selector phase 1146.
// NOT kept: the two best forms change retail's integer copy shape and keep the 0x21c frame. The scoped record leaves the comparison unchanged.
// M3 lane 5 r255 (fast screen and plain check): the direction normalized through this file's own projectile_normalize
// in place of the header copy of 0x30bf0, 1146 (same score; only the squared-length sum order changes, aligned rows
// 750 -> 744). Not kept: no gain of its own; the round used it only to offset 0xf8eb0's blend, which newly expands
// vector3f_add_scaled here (one more function expanded in this file costs the whole-image ties 0x1c4590 and 0x24cf66),
// and a form chosen for that count is not accepted. Body unchanged.
// M3 lane 13 r179 (h2m fast; control 1146 at 4828 B): `inline` on 0xfaa30's definition 1159 (4852 B; all four sites
// expand, retail calls at the 0.09 site; 0xf8eb0 1107). Retail's sound loop is 0x1895f0's body expanded (its store
// order, the tag pushed between the NULL stores and the scale): calling 0x1895f0 there 1259 (4712 B, a call); with
// `inline` on its definition 1120 (4832 B, its callers unchanged; its volatile tag read adds a store/reload retail
// lacks), a lead. Collision count as `long` 1148 (0xf8eb0 1050); a pointer to the collision normal for the copy, the
// impact dot and the angle call 1217, at every use 1215; the damage scale set in both arms 1202; `damage_scale *= ...`
// then the clamp 1155; a named falloff fraction then the clamp of damage_scale * falloff 1167 (4808 B: retail's x87
// store to a float slot and SSE multiply), with `*=` 1158, spelled falloff * damage_scale 1167; scale_a and scale_b
// initialised before the direction copy 1166 (retail stores both inside the normalize block); falloff with those 1208;
// NUMBEROF loop bounds 1146 (same count, both loops retail's unsigned `jb`); projectile_object_predicted as a bool
// started false and set when the mode is 4, 1158 (retail's setne/sete at all three sites); all of these 1199 (closest
// code, aligned rows 607 -> 574). Only two stretches align by position, so each closer form scores worse. Body unchanged.
// M3 lane 7 r253 (fast screens with 0xf8eb0 and 0xf8200; control 1146, 750 rows differing when the listings are
// aligned): the direction normalized through the header's normalize3d 1165 (4808 B, aligned 730): that block becomes
// retail's (the length stored by `fst` straight into the speed's slot, the else arm's 0.0 into the same slot, the
// reciprocal and the three scaled stores), left in it the direction's frame offset (+0x30 for retail's +0x38) and the
// squared sum's order (k first, retail i first); normalize3d with scale_a and scale_b initialised between the direction
// copy and the normalize 1187 (4792 B, aligned 708: the two scale stores are scheduled into the x87 sum as retail's
// are); that with the speed declared and then assigned 1187 (same code); the falloff offset through the existing
// vector3d_from_points3d 1146 (same code), with the 1187 form 1187. Most of the rest is frame layout (the sound and
// effect arrays at +0x60 for retail's +0xe8, frame 0x21c for 0x218) and the definition kept in EDX and a stack copy
// where retail keeps it in EDI. Body unchanged.
// M3 lane 13 r184 (H2M_FAST with 0xf8eb0 and 0xf8200; control 1146 at 4828 B, 750 rows differing when aligned).
// Frame: retail packs the effect parameters (96 B) into the 136-byte slot of the two damage records at +0x50, so the
// sound and effect arrays follow it at +0xd8/+0xe4, then the sound position (+0xf0), the request (+0x118) and the
// markers (+0x170); ours packs the request with the damage records and gives the parameters a slot of their own at
// +0x68, because an address-taken local interferes over its whole declaring block and the parameters are declared at
// function scope. The parameters declared at their initialisation in the same block 1146 (same code); the effect
// section (initialisation to the end of the effect calls) in a block of its own that declares them 1211 (4748 B,
// aligned 672: retail's layout for every large object, frame 0x214, retail's count of four-byte displacements); the
// stop arm's three flag sets through the existing bit_vector_set 1158 (4840 B, retail's three stores); both 1187
// (4764 B, aligned 660); that block opened at the marker direction copy with the markers in it, with bit_vector_set,
// 1186 (aligned 676). Diagnostic, not kept (0xfaa30 is contributor code): `inline` on 0xfaa30 1159 (4852 B), with
// the block and bit_vector_set 1155 (4800 B, aligned 644). The block is a lead held as a patch (a scope change is
// kept only with a byte match). Body unchanged.
// M3 lane 8 r266 (fast screens with 0xf8200 and 0xf8eb0; control 1146, 750 rows differing when aligned, 353 with
// registers and offsets masked). The frame packer gives the effect parameters (96 B, 52 references, declared at
// function scope, so they interfere with both damage records) a slot of their own at +0x68 and packs the request with
// the damage records; retail shares the damage records' slot with the parameters (+0x50). The drift-attach flag set as
// `projectile->flags.unknown13 = true` 1146 (same code: retail ORs in memory because EDI is not free to keep the flags
// word); the response and potential-response fields as `word` 1146 (same code: retail loads both with a zero-extending
// `xor eax, eax; mov ax` into the short local's dword home, ours folds the short local back to movsx); the second
// material-response lookup passed the damage record's own material 1172 (4808 B: ours pushes the record's dword,
// retail zero-extends the register it stored); the response flags tested on the field at each use 1146 (same code;
// retail holds the word in DX and spills it around the biped test); a named falloff fraction 1167 (4808 B), with the
// parameters in the effect section's own block 1246 (4728 B, aligned 675). That block alone re-measures 1211 (4748 B):
// its 80 missing bytes are displacement sizes only (the parameter slot moves from +0x68 to +0x50, so more of its
// references take one-byte offsets); masked, it differs from this body in under 20 rows. Body unchanged.
// M3 lane 14 r190 (fast screens with 0xf8200 and 0xf8eb0; control 1146 at 4828 B). Retail reads the damage
// definition index (+0x14c) at each of its two uses, the second after reloading the definition from its slot, where
// ours keeps it in a stack local: read at each use 1201 (4840 B, frame still 0x21c; the second read becomes retail's).
// The falloff's distance through the existing distance3d 1440 (5016 B); with a named falloff fraction 1167 (4808 B,
// the same as the named fraction alone); the named fraction with the read at each use 1198 (4840 B), with distance3d
// as well 1198. Allocator view: the definition's first piece covers only the entry blocks and takes EDX (free EDX and
// EDI), so the drift test's flags word gets EDI and is kept for its `or`; retail keeps the definition in EDI through
// the first damage block and ORs the flags in memory. Body unchanged.
// M3 lane 3 r351 (H2M_FAST with 0xf8eb0 and 0xf8200; control 1146 at 4828 B, frame 0x21c). The falloff block is
// retail's instruction for instruction (apart from the squared sum's order) when the damage scale is assigned in both
// arms of the falloff test and the fraction is stored through it first: `damage_scale = 1.0f - (...) / speed;
// damage_scale = PIN(projectile->unknown188 * damage_scale, 0.0f, 1.0f);` with `else damage_scale =
// projectile->unknown188;` (the read is hoisted above the test into XMM0, the x87 fraction goes into the scale's own
// home, the multiply reads it back, and the else arm's store is merged with the clamp's last store, which the
// skipping branch then targets). Scores: that form alone 1223 (4856 B); with the header's normalize3d and both
// effect scales initialised ahead of it 1164 (4828 B, 1190/1199 instructions, aligned 695, 344 masked); with the
// damage definition index read at each use as well 1147 (4808 B); with the effect section's own block and the stop
// arm's bit_vector_set as well 1213 (4776 B, frame 0x214, aligned 725; the scale's home is then retail's +0x28);
// that stack with a named fraction in place of the both-arms form 1212 (4792 B, aligned 742). None kept (no lower
// score). The rest stays behind 0xfaa30: retail's copies are the plain function expanded by the compiler at three of
// the four calls (each re-reads the projectile through the index's saved offset), which this file's /Ob1 never does
// for a plain function, and `inline` on it expands all four (0xfaa30 is contributor code). Body unchanged.
// The typed model index scores 1146. One object-contact guard for drift and damage scores 1188,
// a conditional struck-object handle 1220, and mode-first object dispatch 1209. Selecting the model
// pointer scores 1177. Selecting its tag index by branch or conditional scores 1146 in both forms.
// Sending regular damage first with the sampled mode scores 1180. All retain the extra frame dword.
// GB r67 (42 fast trials across 3 batches + 1 plain full-LTCG confirmation; 1146 -> 1115, kept): moving the bit-2
// flag update into projectile_impact_effect_parameters after retail's owner.unknown0/4/8 store order (1141 alone,
// al 752 -> 734, mk 635 -> 615) + two-statement scale_a clamp (1134 on imp) + settled testing response_type == 3
// (1134 on imp; together 1115) + 2-arm bit_vector_set on object_flags bit 3 (1132 on imp) + existing basis_dot_xzy
// falloff + dword i with NUMBEROF(effects/sounds) + request.location.flags before unknown02 + tail switch case 1/6
// before case 0 drops 1146 -> 1115 plain at retail's exact 4828/4828 B (aligned 752 -> 716, masked 635 -> 591,
// hunks 221 -> 217; all 28 matched peers and 3 layout flippers MATCH). Other trials: switch (response_type) for
// reflect/bounce 1163 (4808 B), bounce parallel vector 1183 (4780 B, al 705) / 2-stage 1151 (4808 B, al 732), on imp
// with parallel_scale before dot and perpendicular_scale after perpendicular 1169 / 1112 (4808 B, al 705, mk 608,
// hunks 208; on stack 1146 / 1117, al 700, mk 598), velocity_noise * random 1146 / random_range 1165, parameters order
// 1146, potential without ternary 1190, velocity *= friction 1146, object unknown10a bitfield 1146 / 1141 / 1115,
// extra_effect local 1163 / 1141, stop-arm bit_vector_set on imp 1160 (4840 B), all projectile->flags bit_vector_set
// on imp 1187 (4840 B, mk 587), projectile_normalize on imp/stack 1140 / 1115 (al 720, mk 594). Still BLOCKED-BY
// 0xfaa30 (contributor) and frame 0x21c vs 0x218.
// M3 lane 5 r293 (reduced-image screens with 0xf8eb0 982, 0xf8200 265 and 0xfaa30/0xfd7d0/0xfd4c0 MATCH; control 1115 at 4828 B):
// the effect and sound arrays as `= { NONE, NONE, NONE }` initialisers 1115 (same code); the damage block's mode test
// through the `mode` local 1119; the response flags read from the response at each test 1115 (same code); the angle
// and speed windows as `if (potential && bound != 0) potential = ...` 1201 (4808 B); the two scales initialised after
// the array stores 1115 (same code). BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 14 r202 (fast screens with 0xfaa30, 0xfd7d0 and 0xfd4c0 MATCH, 0xf8eb0 982; control 1115 at 4828 B). Retail's
// direction length sums i*i + k*k, then j*j, and scales i as `inv * i`, j and k as `j * inv`; ours sums k*k + i*i. The
// direction through the header's normalize3d 1166 (4808 B); through this file's projectile_normalize 1115 (same code);
// the two scales declared first, ahead of the projectile lookup 1161 (4808 B); between the direction copy and its
// normalisation 1161 (4808 B); that with normalize3d 1175 (4808 B). BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 14 r208 (fast screens with 0xf8eb0 982, 0xfaa30 and 0xfbfd0; control 1168 at 4796 B, aligned 711, masked
// 323: since 0xfbfd0 became `inline` its XMM zero no longer lives across that call here). Re-measured on this base:
// the header normalize3d 1207 (4776 B); with the two scales declared ahead of it 1210 (4764 B); the falloff assigned
// in both arms (lane 3 r351's form) 1200 (4828 B); normalize3d, scales ahead and that falloff 1198 (4796 B); with the
// damage definition index read at each use as well 1180 (4804 B, aligned 681, masked 298); the index read at each
// use alone 1201 (4828 B: the drift test's false edge is then threaded past the damage block as retail's, but NONE
// is kept in EDX for the compares); projectile_normalize 1168 (same score); `long collision_count` (retail's dword
// compare) 1170 with 0xf8eb0 1043; the effect section in its own block 1226 (4728 B, aligned 616), with the long
// count 1225; the vitality test's flag byte in a named local 1168 (same code). New: the definition looked up ahead
// of the projectile pointer (0xf8200's matched order) 1218 (4840 B); with the index at each use 1210; with
// normalize3d 1206; with normalize3d and the falloff 1217; with the scales-ahead normalize3d 1193; with the
// scales-ahead normalize3d, the falloff and the index at each use 1160 (4788 B, aligned 713): eight points, but it
// needs two declaration moves and the falloff fraction held in damage_scale, so not kept. Without the moves:
// normalize3d with the index at each use 1198, plus the falloff 1206. Still BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 11 r233 (H2M_FAST with 0xf8eb0 982 and 0xfaa30, 0xfd7d0, 0xfd4c0, 0xf8200 MATCH; control 1168 at 4796 B).
// Retail holds a constant 1 in EBX across both impact-effect sites (`or eax, ebx` for the hit-object flag) and keeps
// the projectile's table offset in ESI through the effect loop. Forms: both noise ranges through the header's
// function_259d0 1168; the sound request filled in 0x1895f0's own store order 1168; the vitality arm's flag test as
// `!(object[0x10a] & 4)` 1174 (4792 B); the drift test through the flags bitfield 1168; the impact cosine through the
// header dot3f 1185 (4828 B). Still BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 8 r308 (H2M_FAST with 0xfaa30, 0xfd7d0, 0xf8200 MATCH and 0xf8eb0 982; control 1168 at 4796 B). Ours keeps
// the normaliser's magnitude in a slot of its own (+0x1c) besides the speed (+0x10), where retail's one slot takes
// both (a single-return normaliser), and folds the vitality arm's flag byte test where retail shifts. Forms: the
// game mode read at both range tests (no local) 1173 (4792 B); the damage definition index declared right after the
// definition lookup 1183 (4828 B); the sound loop reading the array element at both uses 1168 (same code); the effect
// loop through a named element local 1168 (same code); the last settle test through the earlier `settled` flag 1181
// (4784 B). Still BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane GC r58 (21 compiled untried fast trials across 3 batches + 1 plain full-LTCG confirmation with all 30
// matched peers in src/projectiles.cpp and 0x1c4590/0x24cf66 MATCH, 0xf8eb0 982; control 1168 at 4796/4828 B, al 920,
// mk 497): kept bounce block parallel vector + existing vector3f_scale for perpendicular and parallel -> 1125 (-43,
// 4808/4828 B, frame 0x21c, al 915, mk 419; restores retail's xmm5 zero register across the middle of the function).
// Other trials: function_11ce20(&direction, &collision->normal) 1168 (mk 496); projectile_effect_parameters_initialize
// without redundant flags = 0 store 1155 (4844 B, breaks 0xfcbc0=38); projectile_impact_effect_parameters calling
// function_bc190 1250 (4716 B); tag_index first with unknown4 before unknown0 1167 (4796 B, mk 476); switch
// (response_type) for reflect/bounce/stop 1207 (4760 B); bounce via function_11d580 1206 (4808 B); parallel 2-stage
// natural i,j,k 1142 (4792 B), 1-stage 1169 (4792 B), vector3f_scale on parallel only 1142 (4792 B), vector3f_scale
// with perpendicular*scale 1125 (4808 B), with vector3d_from_points3d 1142 (4792 B), with inline friction expressions
// 1121 / 1141 (4828 B, spills parallel.k), with scales read after parallel 1140 (4828 B, frame 0x228), with
// parallel_scale before dot and perpendicular_scale after perpendicular 1117 (4808 B, mk 399; NOT kept: statement
// order); second damage hit_material word local 1193 (4776 B); sound request unknown02 before flags 1168; potential
// without ternary 1204 (4792 B); falloff if/else with (1 - d/s) * unknown188 1174 (4828 B). Still BLOCKED-BY 0xfaa30.
// M3 lane 2 r228 (H2M_FAST with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560 and 0xf8200, all MATCH each run; control
// 1125 at 4808 B against retail's 4828, aligned 549, slots masked 397). Forms, none lower: the direction through the
// header's normalize3d 1233 (4776 B); the vitality arm's +0x10a flags read as the field's `word` (retail's `mov al;
// shr al, 2; test al, 1`, as matched 0xed710 reads it) 1194 (masked 395); `word response_type` 1126, with the
// response and potential_response fields `word` as well 1126 (same code); the stop arm's three flag sets through
// bit_vector_set (retail's three separate in-memory stores) 1133 at retail's 4828 B; the word read with
// `word response_type` 1194, with the stop-arm sets 1199 (4840 B), all three 1199; the drift flag (bit 13) through
// bit_vector_set 1220 (4792 B), that with the stop-arm sets 1183 (4828 B); the collision count as a `long` parameter
// (retail's callee compares a dword, its caller sign-extends the push) 1146 (4792 B; 0xf8eb0 982 -> 1043). Reading:
// retail tail-merges the two `*velocity = *g_4687a4` copies (the stop arm's and the final else's) into one block at
// 0xfb6af; ours loads g_4687a4 ahead of the chain's first test, so the copies take other registers and stay apart.
// Body unchanged; still BLOCKED-BY 0xfaa30.
// M3 lane 16 r268 (H2M_FAST with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560 and 0xf8200 MATCH, 0xf8eb0 982; control
// 1125 at 4808/4828 B, aligned 705, masked 318). Retail's one remaining call to 0xfaa30 is the settled block's (after
// the 0xb9b90 call); the speed test's and the tail switch's three are expanded. Diagnostic, restored: 0xfaa30 marked
// `inline` 1172 at 4864 B (all four expand; aligned 686, masked 306). Forms: the effect array declared ahead of the
// sound array 1125 (same code); the zero-speed fallback ahead of the array stores 1125 (aligned 711); the velocity
// noise as `length += ...` 1125 (same code); the material read after the direction copy 1133; the noise scaling
// through vector3f_scale 1125 (same code); the speed square through dot3f 1125 (same code). BLOCKED-BY 0xfaa30.
// Body unchanged.
// M3 lane GB r129 (54 compiled fast trials + 1 diagnostic across 8 batches + plain full-LTCG confirmation, all matched
// peers and 0x185be0/0x1c4590/0x24cf66 MATCH, 0xf8eb0 982; control 1125 at 4808/4828 B, aligned 595, masked 498): held as a patch, not kept (the moved velocity copy and the inlined one-use friction
// locals count only inside a byte match): decoupled response_type == 2 / bounce / else-if-not-2 sharing the single `*velocity = *g_4687a4` copy (kills hoisted
// g_4687a4 load and matches retail's direct jumps from response_type = 3/0 to the shared copy) + existing bit_vector_set
// for the stop arm's three flag sets (retail's exact 3-store sequence) + direct 1.0f - parallel/perpendicular_friction in
// vector3f_scale + existing vector3f_scale(velocity, 1.0f - response->initial_friction, velocity) (retail's exact 10-insn
// initial-friction sequence) -> 1066 (-59, retail's exact 4828/4828 B, frame 0x21c, aligned 479, masked 398). Other /Ob1
// trials: initial friction vector3f_scale alone 1170 (4792 B); potential if/and without ternary 1182; response_flags
// bitfield view 1125 (al 584); impact_cosine + velocity_noise order 1125 (al 584); function_11ce20(&direction,
// &collision->normal) 1125 (fixes ecx/edx; on kept form 1066, al 478, mk 397); tag_index first with owner4 before owner0
// 1127; projectile_object_predicted result bool 1165 (0xf8eb0 999); named falloff + else 1204; damage_definition_index
// direct 1206, with drift bit_vector_set 1178 (4828 B, al 569, mk 471: unlocks EDI=definition through damage 1); bounce
// friction inline alone 1121 (4828 B, al 546); decoupled alone 1143 (al 532), with stop bit_vector_set 1105 (4808 B,
// al 522), with bounce friction inline 1135 (al 488), with both 1067 (4828 B, al 479, mk 399), plus split `if
// (response_type == 5) projectile->unknown188 = 0.0f;` ahead of the bounce test 1130 (4860 B, al 458, mk 378: reproduces
// retail's exact out-of-line 0xfb6a5 cmp ax,4 + `*velocity = *g_4687a4` placement); on kept form: potential if/and 1108
// (al 465), velocity_noise vector3f_scale 1066 (same code), word vitality flags 1181 (al 463), more bit_vector_set 1064
// (pad shift only, mk 399), vector3d_from_points3d falloff 1064 (pad shift only, mk 399), 1-call water bit_vector_set
// 1131; switch(response_type) 2/5/4/default 1180 / 1109 (emits sub eax, 2, not retail's cmp ax, 2). Diagnostic /Ob2 lead
// (NOT kept: flag, scope block, and parameter-init flags store, held as a patch): dropping /Ob1 to /O2 /arch:SSE /Gr
// keeps all 30 matched functions in this file MATCH and auto-inlines 0xfaa30 at retail's exact 3 of 4 sites (0xfb61c,
// 0xfbc36, 0xfbc6c) while calling it at retail's 1 site (0xfb6fb) (0xfaa60 1168 alone, al 551, mk 444; 0xf8eb0 1074);
// combining /Ob2 with scoping markers/parameters to the effect section, dropping the trailing `parameters->flags = 0`
// store (which retail omits and which only exists in projectile_effect_parameters_initialize because matched 0xfcbc0 uses
// `|=` instead of `= 4`), damage_definition_index direct + drift bit_vector_set, both-arms falloff, split
// response_type == 5, a single-return xzy normaliser with scales ahead, projectile_object_predicted result bool, and
// tag_index ahead of the lookup in projectile_impact_effect_parameters recovers retail's exact 0x218 frame, +0x81 first
// diff (first 34 insns exact), and 200 consecutive exact insns across 0xfb50b..0xfb820 -> 1040 (al 271, mk 212; 911 at
// 4796 B with zero-spill bounce; keeping `parameters->flags = 0` regresses frame back to 0x214 and al 477). Remaining
// blockers to a byte match: /Ob1 blocking selective 0xfaa30 inlining and projectile_effect_parameters_initialize's
// trailing flags = 0 store kept for 0xfcbc0.
// Machine 3 review: the real forms alone (vector3f_scale on the initial friction, bit_vector_set on the stop arm's
// three flags, the arms and locals as they are) give 1138, above 1125, so the body stays.
// M3 lane 6 r319 (reduced-image screen with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560 and 0xf8200 MATCH, 0xf8eb0 982 every run;
// control 1125 at 4808/4828 B): the effect and sound arrays cleared by one chained assignment each 1125 (same code);
// the response flags local typed `dword` 1193; the response selection as one conditional expression initialising the
// type 1125 (same code); the game mode local typed `char` (the field's type) 1169 (4792 B); the direction declared
// bare and assigned from the velocity 1125 (same code). BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane GC r71 (22 compiled untried fast trials across 2 batches with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560,
// 0xf8200, 0xfa580, 0xfbd40 and 0xfcbc0 all MATCH except the projectile_normalize trial, 0xf8eb0 982, 0 caveats;
// control 1125 at 4808/4828 B, +0x2, fr=0x21c, al=619, mk=419; body unchanged): impact velocity-noise multiply order
// (and unary minus), bounce `velocity += reflected - displacement`, `bit_vector_set` on impact parameters and on
// settle bits 4/14, `word` response/potential-response fields with `short response_type`, inline `(real)` falloff
// cast, typed struct fields in place of raw byte offsets, `vector3f_add_scaled` bounce parallel, `4 || 5` bounce test,
// and loop-scoped `dword i` all tie 1125 (4808 B, same code except `4 || 5` al=620); retail sound-request store order
// 1125 (al=672); bounce `dot3f` (either arg order) 1142 (4792 B, al=609); `mode` local at all four checks 1145
// (fr=0x220); falloff `*=` then `PIN` 1152 (4792 B); reusing `settled` at the second check 1155 (4784 B, fr=0x220);
// combined bounce `reflected` without separate parallel/perpendicular scales 1165 (4792 B); `projectile_random_range`
// or `function_259d0` with `0.0f` lower bound for impact velocity noise 1193 (4808 B, `function_259d0` al=614: matches
// retail's `fld` ahead of the random step and `fstp st(0)`; same 1193 with `function_11ce20` arg swap and named
// fields); single-return `i*i + k*k + j*j` `projectile_normalize` 1223 (4792 B, breaks 0xfa580 and 0xfbd40). Body
// unchanged at 1125; still BLOCKED-BY 0xfaa30.
// M3 lane GB r142 (12 untried compiled fast trials with all 9 matched peers 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560,
// 0xf8200, 0xfa580, 0xfbd40 and 0xfcbc0 MATCH every run, 0xf8eb0 1025, 0 caveats on 0xfaa60; control 1125 at
// 4808/4828 B, +0x2; body unchanged): outer `(real)` falloff cast (with or without inner `(real)sqrt`), `s_projectile`
// bitfields for drift bit 13 and detonate bit 9, in-place `if/else if` scale clamps, and their combinations all tie 1125
// (`4808 B`, identical code); 2-step `(j+i)+k` bounce dot ties 1125 (`4808 B`, 4 insns changed in bounce dot); `damage_scale
// *= (real)(1.0f - ...)` falloff (with `PIN` or `if/else if` clamp) 1147 (`4792 B`); bounce `vector3d_from_points3d` +
// `vector3f_add` 1170 (`4792 B`); `TEST_FIELD_BIT` response-flag shifts + `vector3f_assign` settle zeroing 1197 (`4808 B`);
// falloff cast + bitfields + direct `definition + 0x14c` 1206 (`4836 B`). Still BLOCKED-BY 0xfaa30. Body unchanged at 1125.
// M3 lane GC r81 (16 compiled untried fast trials on the 1125 base with all 9 matched peers 0xfaa30, 0xfbfd0, 0xfd4c0,
// 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40 and 0xfcbc0 MATCH every run, 0xf8eb0 1025, 0 caveats on 0xfaa60; control
// 1125 at 4808/4828 B, +0x2, fr=0x21c, eq=94, al=1105; body unchanged): existing `projectile_normalize` (21 insns
// changed), `effect_type = NONE` without `goto no_effects;` (4 insns changed in bounce dot), existing
// `projectile_effect_parameters_reset_fd0e0` (6 init stores reordered), `definition->flag_bits.unknown4`, dropping
// `response_flags` local, existing `point_offset_along_vector` at water contact, `extra_effect` local (`+0x144`), and
// `!(detonated || stopped)` all tie 1125 (`4808 B`); single-call `bit_vector_set` at water contact 1137 (`4808 B`);
// existing `vector3d_from_points3d`, `dot3f`, and `length_sq3f` in falloff each 1142 (`4792 B`); `owner_object` local
// (`+0xb8`) in settle 1146 (`4808 B`); dropping `mode` local 1169 (`4792 B`); existing `dot3f` for `impact_cosine` 1202
// (`4840 B`); named falloff `fraction` without `else` 1219 (`4792 B`). Still BLOCKED-BY `0xfaa30` (`/Ob1`) and
// `projectile_effect_parameters_initialize` `flags = 0` (`0xfcbc0`). Body unchanged at 1125.
// M3 lane GC r83 (15 compiled untried fast trials across 2 batches with all 9 matched peers 0xfaa30, 0xfbfd0, 0xfd4c0,
// 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40 and 0xfcbc0 MATCH every run, 0xf8eb0 1025, 0 caveats on 0xfaa60; control
// 1125 at 4808/4828 B, +0x2, fr=0x21c; body unchanged): inner `(real)(1.0f - ...)` falloff cast inside `PIN`, double
// `mode == 4` check in effects guard, and unary-minus `i,j,k` `impact_cosine` all tie 1125 (`4808 B`); existing
// `bit_vector_set` on `damage.flags` bit 3 1131 (`4808 B`); `vector3f_add_scaled` bounce parallel + combined
// `parallel * parallel_scale - perpendicular * perpendicular_scale` 1131 (`4828 B, fr=0x228`); zero-init `position` +
// `const` response + explicit empty cases 2/4/5 in tail switch 1150 (`4868 B`); existing `bit_vector_test` on
// definition/projectile flags 1154 (`4792 B`); combined bounce `reflected` keeping `parallel_scale`/`perpendicular_scale`
// 1165 (`4792 B`); multi-use falloff `scale` local inside `PIN` 1170 (`4792 B`; with `else` 1210 at `4844 B`);
// multi-use `point` / `normal` pointer locals 1172 / 1196 (`4828 B`); `c_type_47f957 material` local 1198 (`4840 B`);
// multi-use falloff `fraction` inside `PIN` 1233 (`4776 B`); existing `function_1895f0` in sound loop 1250 (`4692 B`,
// stays out of line under `/Ob1`). Still BLOCKED-BY `0xfaa30` (`/Ob1`) and `projectile_effect_parameters_initialize`
// `flags = 0` (`0xfcbc0`). Body unchanged at 1125.
// M3 lane GB r151 (24 compiled untried fast trials across 2 batches with all 10 matched peers 0xfaa30, 0xfbfd0, 0xfd4c0,
// 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0 and 0xfc330 MATCH unless noted, 0xf8eb0 976, 0 caveats on 0xfaa60;
// control 1125 at 4808/4828 B, +0x2, fr=0x21c, al=547, mk=187; body unchanged): byte bitfield at +0x10a on `s_projectile`,
// direct `vector3f_scale` velocity-noise scaling without storing `length`, initial friction via `vector3f_scale` keeping
// `friction` or `*=`, `s_effect_parameters` bitfields (`flag2`/`attached`) in `projectile_impact_effect_parameters`, `TAG_GET`
// in vitality lookup, `short response_flags`, chained `damage.position = damage.origin = collision->point`, nested
// `normal.k > 0.3f` settle guard, and normal-first `impact_cosine` all tie 1125 (`4808 B`, identical bytes); existing
// `basis_dot_xzy` bounce dot 1125 (`al=546, mk=186`); `owner.unknown4` before `owner.unknown0` in
// `projectile_impact_effect_parameters` 1125 (`al=548`); existing `function_259d0` for angular/velocity noise 1125 (`mk=190`);
// `scale_effects_by` as `if/else if` 1125 (`al=556, mk=202`). Regressions: 2-byte enum wrapper on `response`/`potential_response`
// 1131 (`4808 B`); water bitfield toggle 1136 (`4808 B`); `vector3f_add_scaled` bounce reflected 1141 (`4828 B, fr=0x228,
// al=531`); `basis_dot_xzy` `speed_squared` 1169 (`4792 B`); `long response_type` 1181 (`4792 B`); 6-bit bitfields on
// `s_type_1e6529::unknown84` and `s_projectile_definition` +0x128 1191 (`4840 B`, breaks `0xfc330`); `basis_dot_xzy`
// `impact_cosine` 1198 (`4840 B, al=536, mk=181`); tail switch as `if/else if` 1206 (`4752 B`); direct `function_30bf0` on
// `direction` 1293 (`4716 B`); loop-initialized `effects`/`sounds` arrays 1464 (`5048 B`). Still BLOCKED-BY `0xfaa30` (`/Ob1`)
// and `projectile_effect_parameters_initialize` `flags = 0` (`0xfcbc0`). Body unchanged at 1125.
// F622: Frame 0x21c vs 0x218. Speed spills at +0x1c then +0x10. Damage at +0xd8 and effect
// parameters at +0x78 vs a shared +0x60. copy_vector on input and fallback 1147, both damage
// directions 1126, marker 1125, both zero paths 1165, reflected displacement 1125, sound velocity 1269.
// scaled_difference3f for parallel 1164, reflection 1177, falloff offset 1256. projectile_pin_real for
// damage 1170, effect scales 1125. memset on both arrays 1177. Shared response 0 or 3 test 1164.
// s_object_header_datum type tests 1125, second damage material as c_type_47f957 1125, effect
// material equality 1125. Model s_tag_array 1125, three s_tag_reference fields 1125, s_projectile_target
// contact and typed material and normal 1125, with copy_vector for that normal 1189 (4828 bytes).
// M3 lane GA r154 (15 compiled untried /Ob1 fast trials with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200,
// 0xfa580, 0xfbd40, 0xfcbc0 and 0xfc330 all MATCH every run, 0xf8eb0 976, 0 caveats; control 1125 at 4808/4828 B, +0x2;
// body unchanged): `vector3d_from_points3d` on bounce `reflected` alone, `(1.0f - ...) * damage_scale`, settle
// `vector3f_assign(velocity, 0, 0, 0)` alone, 6-bit bitfield at +0x128 on `s_projectile_definition` alone, `function_259a0`
// at velocity noise or both random calls, chained `damage.origin = damage.position = collision->point`, typed vitality/model
// views with `TAG_GET`, and `projectile_pin_real` on `scale_effects_by` case 1 all tie 1125 (`4808 B`); water `end_point`
// offset via `vector3f_scale` + `vector3d_from_points3d` 1124 (`4808 B`, -1 under keep bar); `vector3d_from_points3d` on both
// bounce `parallel` and `reflected` 1142 (`4792 B`); `(1.0f - ...) * projectile->unknown188` 1142 (`4792 B`); direct
// `request.location.spatial` writes without `position` copy 1155 (`4780 B`); `copy_vector` on both `end_point` and stored
// normal 1187 (`4828 B`); `TEST_FIELD_BIT` on `response_flags` bits 1/0 1197 (`4808 B`). Still BLOCKED-BY `0xfaa30` (`/Ob1`)
// and `projectile_effect_parameters_initialize` `flags = 0` (`0xfcbc0`). Body unchanged at 1125.
// M3 lane GC r94 (16 compiled untried /Ob1 fast trials + plain full-LTCG confirmation across all 34 functions in
// src/projectiles.cpp and flippers 0x0c2d00, 0x1c4590, 0x214ac0 and 0x214b80, 32/32 matched file peers + all 4
// baseline-matched flippers MATCH, 0xf8eb0 unchanged at 976, 0 caveats; control 1125 at 4808/4828 B, +0x2, fr=0x21c):
// KEPT existing `scale_vector_by_double` (`include/vector_products.h`) for impact velocity noise scaling -> 1112 (-13,
// plain-confirmed, `4812/4828 B, fr=0x21c`, matching retail `0xfb563..0xfb5c6` x87 random-range + `fadd` + triple
// `fmul`/`fstp`; same 1112 with `(double)` cast, with `function_259d0` with or without `(double)` cast, or with a
// `double` local at `fr=0x220`). Other trials on 1125: bounce `parallel` via `vector3d_from_points3d` alone, falloff
// `vector3d_from_points3d` + `magnitude3d`, water `end_point` via `vector3f_add_scaled`, and manual `i,j,k`
// `speed_squared` all tie 1125 (`4808 B`); `bit_vector_set` on damage site 1 only 1131 (`4808 B`); falloff `magnitude3d`
// alone 1142 (`4792 B`); settle velocity zero via `*g_4687a4` 1150 (`4808 B`); early-false `potential` `if` chains 1167
// (`4836 B, fr=0x220`); bounce velocity update via `vector3d_from_points3d` + `vector3f_add` 1170 (`4792 B`);
// `response_flags` via `bit_vector_test` 1198 (`4812 B`); unary `-dot3f(velocity, &collision->normal)` 1202 (`4840 B`).
// Still BLOCKED-BY `0xfaa30` (`/Ob1`) and `projectile_effect_parameters_initialize` `flags = 0` (`0xfcbc0`).
// AC773. Frame 0x21c against 0x218, definition in EDX instead of EDI. Tag record at each use 1205,
// material selection 1112, both damage predicates 1116, tag with either 1205. Shared setters for
// offset 1160, endpoint or friction 1112, parallel, reflected, velocity or all three 1112. Scaled
// difference and addition 1183. Staged contact sum or initial pair 1116. Staging both dots gives
// both retail addition orders, 1116 with or without the velocity setter. Single chance read 1185,
// both upper limits cached 1190, one contact classification 1206, candidate before chance 1204.
// M3 lane GD r98 (14 untried compiled /Ob1 fast trials on the 1112 base with all 10 matched peers 0xfaa30, 0xfbfd0,
// 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0 and 0xfc330 MATCH and 0xf8eb0 unchanged at 976 every
// run, 0 caveats; control 1112 at 4812/4828 B, +0x2, fr=0x21c; body unchanged): uncast double sqrt inside PIN falloff,
// response->velocity_noise on the left of impact_cosine noise (alone, with function_259d0/function_259a0, or with
// point_offset_along_vector on water end_point), bounce dot3f + += velocity update, and speed_squared via dot3f all
// tie 1112 (4812 B); 2-statement distance3d falloff 1115 (4792 B, with else arm 1209 at 4844 B); 2-statement double
// sqrt falloff 1117 (4792 B, with else arm 1205 at 4840 B); re-reading vitality directly from object+0xf0 1119 (4812
// B); bounce parallel via vector3f_add_scaled 1133 (4828 B); vector3f_scale initial friction without friction local
// 1142 (4808 B); normalize3d on direction 1209 (4796 B). Still BLOCKED-BY 0xfaa30 (/Ob1) and
// projectile_effect_parameters_initialize flags = 0 (0xfcbc0). Body unchanged at 1112.
// M3 lane 8 r321 (H2M_FAST with 0xfcbc0, 0xfcea0, 0xfaa30 and 0xfd7d0 MATCH, 0xf8eb0 976 each run; control 1112 at
// 4812/4828 B, 323 rows differing when aligned with registers and offsets masked). Forms: the struck object's index read
// from the collision at each use in the vitality arm (no local) 1116 (4808 B); the effect-parameter defaults helper
// without its trailing flags store, with 0xfcbc0 setting its flags as `parameters.flags = 4` as 0xfcea0 already does
// (both still MATCH) 1116 (4860 B, frame 0x224): the expanded defaults become retail's store for store (the NONE, word
// and zero groups, both colours, markers, scales, count and source), both effect loops get retail's constant 1 in EBX and
// table offset in ESI, and the predicted flag takes retail's stack byte (masked rows 323 -> 291), but that byte's cell
// grows the frame; that with the effect section, from the marker direction copy on, in a block of its own 1156 (4756 B,
// frame 0x21c); with the stop arm's three flag sets through bit_vector_set 1197 (4892 B); with the damage definition
// index read at each use 1212 (4848 B, frame 0x220). Lead: the defaults without the flags store are retail's own shape
// here; the frame cells around the predicted byte are what is left. Still BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane 1 r250 (fast screens with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0
// and 0xfc330 MATCH, 0xf8eb0 976 each run; control 1112 at 4812/4828 B, +0x2, frame 0x21c; body unchanged). Forms: the
// direction through normalize3d with the angle call's two vectors in the other order (the direction, then the collision
// normal) 1209 (4796 B, the same code as normalize3d alone); the vitality arm with the vitality read at each use and the
// struck object compared through the collision's index (no locals) 1119 (4812 B); both scales set ahead of normalize3d
// with the swapped angle vectors 1198 (4780 B); the vitality-arm form with normalize3d 1203 (4808 B); the vitality-arm
// form with the damage definition index (+0x14c) read at each use 1195 (4828 B, retail's length; 1214 instructions
// against retail's 1199). Allocator reading: the definition's first live piece covers only the first six blocks with two
// references and takes EDX after the velocity (ESI), the projectile (EBX) and the collision (EBP) are coloured, where
// retail keeps the definition in EDI through the first damage block; retail's drift test also carries its
// `collision->type != 4` edge past the damage block because retail reads +0x14c inside that block (the last form gets
// that at retail's length but scores worse by position). Still BLOCKED-BY 0xfaa30 (retail expands it at three of its
// four calls; this file's /Ob1 calls all four). Body unchanged at 1112.
// M3 lane 15 r234 (fast screens with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0
// and 0xfc330 MATCH and 0xf8eb0 976 each run; control 1112 at 4812/4828 B, frame 0x21c). Frame reading: the effect
// parameters, declared at function scope, interfere with every local (both damage records included), so they get a
// slot of their own; declared at their first use instead (same scope) they give the same code, so the packer goes by
// scope, not by the declaration point. Forms: the direction normalised in the body with one exit (the length summed i,
// k, then j as basis_dot_xzy does, `inverse * i`, `j * inverse`, `k * inverse`, the else arm setting the speed to
// zero) 1210 (4796 B: retail's sum order, the length stored straight into the speed and divided from memory); that
// with the two scales declared ahead of it 1201 (4780 B: the block becomes retail's, 1.0 in XMM2 and the shared zero
// in XMM1, but for the i scaling); that with the damage definition index read at each use 1191 (4828 B, retail's
// length); the scales-ahead form with i scaled as `(1.0f / speed) * i` ahead of the named inverse 1200 (4780 B:
// retail's copy-then-multiply for i, but the 1.0 and the zero swap registers); the parameters declared at their first
// use 1112 (same code). Still BLOCKED-BY 0xfaa30. Body unchanged at 1112.
// M3 lane 5 r335 (H2M_FAST with 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0 and
// 0xfc330 MATCH and 0xf8eb0 976 each run; control 1112 at 4812/4828 B, +0x2). Forms: the response's bit-1 flag tested
// as `(response_flags >> 1) & 1` 1112 (4812 B); the drift test's mode as `(mode == 4 || mode == 5)` 1112 (4812 B); the
// three sound slots cleared ahead of the three effect slots 1112 (4812 B, only those six stores reorder; retail's slots
// sit 0x88 bytes higher in the frame); the damage scale read ahead of the zero-speed direction fallback 1207 (4840 B);
// the first two together 1112. Still BLOCKED-BY 0xfaa30. Body unchanged.
// M3 lane GB r173 (9 valid compiled untried fast trials with all 10 matched peers 0xfaa30, 0xfbfd0, 0xfd4c0, 0xfd7d0,
// 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0 and 0xfc330 MATCH every run, 0xf8eb0 976 unless noted, 0 caveats;
// control 1112 at 4812/4828 B, +0x2; body unchanged): `length + projectile_random_range(...)` in
// `scale_vector_by_double`, `dot3f_kij` on bounce dot, `TEST_FIELD_BIT((collision->unknown58 >> 3) & 1)`, and
// `real_point3d_set` with `0.001f * normal` on water `end_point` all tie 1112 (4812 B); `vector3f_negate_ab` +
// `vector3f_add` for bounce `reflected` 1137 (4828/4828 B); `scale_vector_by_double` for initial friction 1157
// (4808 B, 0xf8eb0 995); `dot3f_kij` on `impact_cosine` 1187 (4840 B) and on all four dots 1192 (4844 B);
// `vector3f_negate_ab` + `dot3f` for `impact_cosine` 1224 (4860 B). Still BLOCKED-BY 0xfaa30 (/Ob1) and
// `projectile_effect_parameters_initialize` `flags = 0` (0xfcbc0). Body unchanged at 1112.
// M3 lane GB r177 (14 untried compiled /Ob1 fast trials on the 1112 base with all 10 matched peers 0xfaa30, 0xfbfd0,
// 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0 and 0xfc330 MATCH and 0xf8eb0 976 every run, 0
// caveats on 0xfaa60; control 1112 at 4812/4828 B, +0x2, fr=0x21c; body unchanged): swapped symmetric
// `function_11ce20(&direction, &collision->normal)` (fixes `ecx`/`edx` call setup), typed `s_projectile` and
// `s_projectile_definition` fields replacing raw offsets, and `effect_type = NONE` without `goto no_effects` all tie
// 1112 (4812 B, fr=0x21c); two-statement falloff `*=` with `(real)((sqrt(...) + dist) / speed)` then `PIN` 1117
// (4792 B) and with `(real)(1.0 - ...)` 1144 (4792 B); bounce velocity via `vector3f_add_scaled` + `vector3f_add` 1133
// (4828/4828 B); bounce inline friction keeping scale locals 1150 (4792 B), paired with stop-arm `bit_vector_set` 1133
// (4828/4828 B), and direct `1.0f - parallel/perpendicular_friction` without scale locals 1144 (4828/4828 B, fr=0x228);
// single-statement `PIN` in `scale_effects_by` case 1 1153 (4808 B); single-call `bit_vector_set` water toggle 1154
// (4808 B); stop-arm `bit_vector_set` alone 1164 (4856 B); `impact_cosine` noise via `function_259d0(..., 0.0f,
// response->velocity_noise)` 1198 (4808 B); direct `+0x14c` read + direct bounce friction + stop-arm `bit_vector_set`
// 1260 (4884 B, fr=0x228). Still BLOCKED-BY 0xfaa30 (/Ob1) and `projectile_effect_parameters_initialize` `flags = 0`
// (0xfcbc0). Body unchanged at 1112.
// M3 lane GA r178 (14 untried compiled /Ob1 fast trials on the 1112 base with all 12 matched peers 0xfaa30, 0xfbfd0,
// 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0, 0xfc330, 0xfcea0 and 0xfd0e0 MATCH and 0xf8eb0
// unchanged at 976 every run, 0 caveats on 0xfaa60; control 1112 at 4812/4828 B, +0x2, fr=0x21c; body unchanged):
// `(real)(1.0f - (sqrt(...) + dist) / speed)` inside `PIN` falloff (alone, with `vector3d_from_points3d` offset, or
// bundled with swapped `function_11ce20` and `unknown02 = 0` before `flags = 0`), `unknown02 = 0` before `flags = 0`
// alone, existing `projectile_effect_parameters_reset_fd0e0`, `vector3f_add_scaled` water offset + `vector3f_scale`
// initial friction keeping `friction`, and `vector3d_from_points3d` on both bounce `parallel` and `reflected` all tie
// 1112 (4812 B, fr=0x21c); `(real)(1.0 - ...)` double literal in `PIN` falloff 1116 (4808 B); existing
// `bit_vector_set` on `damage.flags` bit 3 at both damage sites 1116 (4808 B); existing `projectile_pin_real` on all
// four scale clamps or on `(real)(1.0f - ...)` falloff alone 1142 each (4808 B); uniform `bit_vector_set` across all
// `projectile->flags` sets 1196 (4828/4828 B); scoping `markers` + `parameters` in a block like matched `0xfd0e0`
// 1202 (4744 B, fr=0x214) and scoping `parameters` alone 1203 (4744 B, fr=0x214). Still BLOCKED-BY 0xfaa30 (/Ob1) and
// `projectile_effect_parameters_initialize` `flags = 0` (0xfcbc0). Body unchanged at 1112.
// M3 lane GB r184 (16 untried compiled /Ob1 fast trials on the 1112 base with all 12 matched peers 0xfaa30, 0xfbfd0,
// 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0, 0xfc330, 0xfcea0 and 0xfd0e0 MATCH and 0xf8eb0
// unchanged at 976 every run, 0 caveats; control 1112 at 4812/4828 B, +0x2, fr=0x21c; body unchanged): writing
// `parameters->tag_index` ahead of `PROJECTILE_GET` with `owner.unknown4` before `owner.unknown0` in
// `projectile_impact_effect_parameters` 1101 (4812/4828 B, snaps the third impact-effect site to retail's exact
// sequence; NOT kept: statement and store order, match-only); bounce `reflected = parallel - perpendicular *
// perpendicular_scale` (dropping `vector3f_scale` on `perpendicular`) and existing `projectile_normalize` tie 1112
// (4812 B); bounce velocity via `vector3d_from_points3d` + `vector3f_add` 1129 (4828 B); existing
// `scale_particle_vector_2b` for initial friction 1142 (4808 B); second damage `material_index` passed directly as
// `c_type_47f957` 1144 (4792 B); bounce `reflected` via `vector3f_add_scaled` 1148 (4840 B); fifth-`if`
// `1.0f > chance_fraction` potential update (with ternary, `if/else`, or `word` response fields) 1149 each (4828 B;
// with initial-friction `vector3f_scale` + settle `vector3f_assign` 1152 at 4792 B); dropping `flags = 0` in
// `projectile_effect_parameters_initialize` (`0xfcbc0` `= 4`) with bounce inline perpendicular + initial-friction
// `vector3f_scale` 1155 (4860 B) or + fifth-`if` potential 1171 (4860 B); two-arm `basis_dot_xzy` falloff storing
// `1.0f - (...)` in `damage_scale` 1205 (4840 B) and two-statement without `else` 1212 (4796 B); `bit_vector_set` on
// drift bit 13 and case-0 bit 9 1215 (4792 B). Still BLOCKED-BY 0xfaa30 (/Ob1) and
// `projectile_effect_parameters_initialize` `flags = 0` (0xfcbc0). Body unchanged at 1112.
// M3 lane GB r190 (14 untried compiled /Ob1 fast trials on the 1112 base with all 12 matched peers 0xfaa30, 0xfbfd0,
// 0xfd4c0, 0xfd7d0, 0xfd560, 0xf8200, 0xfa580, 0xfbd40, 0xfcbc0, 0xfc330, 0xfcea0 and 0xfd0e0 MATCH and 0xf8eb0
// unchanged at 976 every run, 0 caveats on 0xfaa60; control 1112 at 4812/4828 B, +0x2, fr=0x21c; body unchanged):
// declaring `s_sound_position`/`s_sound_request` ahead of the sounds loop, existing `dot3f` on bounce dot alone,
// existing `vector3d_from_points3d` on falloff offset alone, typed `definition->flag_bits.unknown4` +
// `projectile->flags.unknown13`/`unknown9` bitfields, existing `point_offset_along_vector` on water `end_point` alone,
// existing `vector3f_assign` on settle zeroing alone, existing `s_object_header_datum::type` in response flag tests,
// and `damage.material_index = c_type_47f957(collision->unknown24)` at the second damage site all tie `1112` (`4812 B,
// fr=0x21c`); inline bounce `parallel * parallel_scale` (alone or with both `parallel`/`perpendicular` scales inline)
// scores `1150` each (`4792 B`); dropping `parameters->flags = 0` in `projectile_effect_parameters_initialize`
// (`0xfcbc0` `= 4`) with scoped `parameters` alone (`1154`), with scoped `markers` + `parameters` (`1156`), or with
// `tag_index`/`owner.unknown4` order in `projectile_impact_effect_parameters` + scoped `parameters` (`1145`) all keep
// `fr=0x21c` (`4756 B`); `0.0f - dot3f(&collision->normal, velocity)` on `impact_cosine` scores `1192` (`4844 B`).
// Still BLOCKED-BY 0xfaa30 (/Ob1) and `projectile_effect_parameters_initialize` `flags = 0` (0xfcbc0). Body unchanged
// at 1112.
// F657. Frame 0x21c against 0x218. One definition word for falloff and drift 1112, plus direct damage tag
// reads 1205. Vitality exclusion bitfield 1199, drift bitfield and bit_vector_set 1215. All four together 1188
// recover EDI through the first tag read, then reload the definition after 0xd6660. On that form, scoped
// effect records 1231 (shared +0x5c against +0x60), direct vitality or object index 1189 each. Separate
// component loops for falloff, parallel and velocity change 1403, 1349, 1268. All keep a backward branch.
// M3 lane 11 r273 (fast screens with 0xfaa30, 0xfd7d0, 0xfd4c0, 0xfd560, 0xf8200 and 0xfc330 MATCH each run; control
// 1112 at 4812/4828 B, +0x2). Forms: the collision count as `long` in the declaration and definition 1118 (4812 B, 0xf8eb0
// 976 -> 1042); the two damage blocks' origin, position and normalised direction through one shared inline helper 1388
// (4616 B, 196 B shorter than the control); the three impact effects through one inline helper that
// fills the parameters and starts the effect 1112 (4812 B); both helpers 1388 (4616 B); the effect scale chosen by
// `if`/`else if` in place of the switch 1151 (4808 B); the angle's half turn taken off in its own statement 1112
// (4812 B). NOT kept: none is below 1112. Still BLOCKED-BY 0xfaa30 (file /Ob1). Body unchanged at 1112.
// M3 lane 11 r274 (fast screens with 0xfaa30, 0xfbfd0, 0xfcbc0, 0xfcea0, 0xfd0e0, 0xf8200, 0xfc330, 0xa85c0, 0x17b5d0,
// 0x175fa0, 0xbc190 and 0x1895f0 MATCH; "aligned" counts the rows that differ after alignment). KEPT, 1112 -> 1010
// (plain-confirmed, 4780/4828 B, +0x3c, frame 0x218 as retail's, aligned 606 -> 283, 0xf8eb0 975 as before):
// normalize3d for the direction; vector3d_from_points3d for the distance offset; the damage definition's index and the
// vitality read at each use; bit_vector_set for flag 13 and for the stop arm's 2, 11 and 4; the impact noise through
// function_259d0 (0 to velocity_noise); function_11ce20 given the direction first (retail has the direction in EDX,
// the normal in ECX); the chance test as a fifth `potential` step like the four before it; the initial friction and
// the velocity noise through vector3f_scale; the bounce split by vector3f_split_by_normal (vector_split.h, shared with
// matched 0x31f50) and written one expression per component; response 5 clearing its field first, then 5 or 4, then
// everything but 2 zeroing the velocity, so a stopped projectile falls into the shared zeroing; the effect record's
// initializer without its flags store, which retail lacks (0xfcbc0 sets `flags = 4` and still matches).
// Around the kept form, one change each: 0xa85c0's direction ahead of its collision (it matches in either order) 1009;
// the vitality local kept, or function_11ce20's old order 1009 each on that; the settle flags through bit_vector_set
// 1009; the impact cosine through dot3f 1101; the material given its own type 1109; both 1134 with the +0x10a flags
// read as a word; that word read alone 1217; no goto, the effect type tested for NONE 1209; all random ranges through
// function_259d0 1209; the field read in place of damage_scale in the clamp 1102; the committed vector3f_scale steps
// after the split 1207; scale_vector_by_double kept 1217; the initializer's flags store kept 1077; the committed
// bounce and response chain kept 1220. A search of 360 combinations of these allowed pieces in a reduced link found
// none lower.
// NOT kept, each needing a form that only a match allows: damage_scale without its initializer, set in both arms (the
// arm stores the falloff in it, then clamps its product with the field, as retail does) 885 (4764 B) with dot3f, the
// typed material and the word flags; that with scale_vector_by_double kept 905, and without dot3f but with the
// initializer change 883; all allowed pieces together 1220, and on them scale_a and scale_b declared ahead of the
// normalize 1179, markers and parameters in a block of the effect section 1220, damage_scale set in both arms 1181
// (one expression per arm 1198), the new velocity in three locals ahead of its stores 1221, the owner's object stored
// first 1221, unknown02 stored first in the sound request 1220, markers stored ahead of the scales 1220; all seven
// together 737 (4764 B, aligned 167), in step with retail from row 42 to row 527: the drift there goes only with the
// scales ahead of the normalize and both arms setting damage_scale. With the three effect fills written out in the
// body in place of projectile_impact_effect_parameters 642 (aligned 95); on that the collision record's material given
// its own type 624 (0xf8eb0 980), the count as `long` 611 (0xf8eb0 1050), both 587 (0xf8eb0 1034); 0x1895f0 called and
// expanded in the sound loop 592.
// Lead, file without /Ob1 (retail expands 0xfaa30 here, which /Ob1 leaves as a call): all of the above with 0xfbfd0
// unmarked, 0x1895f0 expanded and the fills written out 15 rows (22 with the fill helper kept) at retail's 4828 B with
// nothing padded, every other function of the file but 0xf8eb0 (1101) MATCH; NOT kept, since a flag line changes only
// with a match. Left there: the order of the three squares in the entry's normalize (13 rows) and of one product's
// operands in the bounce (2). Both follow the operands' ranks, which follow the count of the function's own symbols
// (retail's is about 100 to 140 higher); 165 or 173 unused locals leave 2 rows (diagnosis only), so the source still
// lacks real locals or expanded helpers. An `inline` on a callee makes this function assume it changes every scratch
// register: with it still on 0xfbfd0 those 2 rows are 17.
// @retail 0xfaa60
void function_faa60(vector3f *velocity, long projectile_index, s_collision_result_1697c0 const *collision,
	point3f *end_point, vector3f *displacement, short collision_count)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	short material_index = collision->unknown24;
	vector3f direction = *velocity;
	real speed = normalize3d(&direction);
	real scale_a = 1.0f;
	real scale_b = 0.0f;
	long sounds[3];
	long effects[3];
	s_effect_marker markers[6];
	s_effect_parameters parameters;
	dword i;

	effects[0] = NONE;
	effects[1] = NONE;
	effects[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	if (speed == 0.0f)
		direction = *g_4687b0;

	real damage_scale = projectile->unknown188;

	if (TEST_FIELD_BIT((definition->flags >> 4) & 1))
	{
		vector3f offset;

		vector3d_from_points3d(&projectile->position, &collision->point, &offset);
		damage_scale = PIN(damage_scale * (1.0f - ((real)sqrt(basis_dot_xzy(&offset, &offset)) +
			projectile->distance_traveled) / projectile->speed), 0.0f, 1.0f);
	}

	long mode = g_4e6948->mode;

	if (mode >= 4 && mode <= 5 && collision_count == 1 && collision->type == 4 &&
		TEST_FIELD_BIT(definition->flag_bits.drifts) && !(TEST_FIELD_BIT((*(dword *)&projectile->flags >> 13) & 1)) &&
		collision->object_index != NONE && PROJECTILE_GET(collision->object_index)->unknownd4 != NONE)
	{
		*(long *)((byte *)projectile + 0x150) = collision->object_index;
		*(short *)((byte *)projectile + 0x154) = collision->node_index;
		bit_vector_set((dword *)&projectile->flags, 13, true);
	}

	if (collision->type == 4 && *(long *)((byte *)definition + 0x14c) != NONE)
	{
		if (g_4e6948->mode == 4)
		{
			long object_index = collision->object_index;

			if (object_index != NONE)
			{
				byte *object = (byte *)PROJECTILE_GET(object_index);

				if (*(real *)(object + 0xf0) > 0.0f && !(TEST_FIELD_BIT((object[0x10a] >> 2) & 1)) && *(long *)((byte *)projectile + 0xc8) != object_index)
				{
					long model_index = ((s_object_definition const *)g_4e3b44[*(long *)object & 0xffff].bytes)->model_tag_index;

					if (model_index != NONE)
					{
						byte *model = g_4e3b44[model_index & 0xffff].bytes;

						if (*(long *)(model + 0x60) > 0)
						{
							material_index = *(short *)(*(byte **)(model + 0x64) + 0xcc);
							scale_b = *(real *)(object + 0xf0);
						}
					}
				}
			}
		}
		else
		{
			s_type_1e6529 damage;

			function_d6660(&damage, *(long *)((byte *)definition + 0x14c));
			damage.flags |= 8;
			damage.unknown84 = *((byte *)definition + 0x128) & 0x3f;
			damage.scale = damage_scale;
			damage.unknown7e = *(short *)((byte *)projectile + 0x1a8);
			function_bc190(projectile_index, &damage.owner);
			damage.origin = collision->point;
			damage.position = collision->point;
			damage.direction = *velocity;
			function_30bf0(&damage.direction);
			function_d7b80(&damage, collision->object_index, collision->node_index, collision->unknown44,
				collision->unknown5a, &collision->normal);
			if (function_188690(damage.material_index))
				material_index = damage.material_index.m_index;
			scale_b = damage.unknown78;
		}
	}

	*(short *)((byte *)projectile + 0x132) = material_index;
	*(vector3f *)((byte *)projectile + 0x134) = collision->normal;

	s_projectile_material_response *response = projectile_get_material_response(definition, c_type_47f957(material_index));
	real impact_cosine = 0.0f - (collision->normal.k * velocity->k + collision->normal.j * velocity->j +
		velocity->i * collision->normal.i);

	if (response->velocity_noise > 0.0f)
		impact_cosine -= function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, 0.0f, response->velocity_noise);

	real angle = function_11ce20(&direction, &collision->normal) - 1.5707964f;

	if (response->angular_noise > 0.0f)
		angle += projectile_random_range(-response->angular_noise, response->angular_noise);

	bool potential = response->chance_fraction > 0.0f;

	if (response->angle_upper_bound != 0.0f)
	{
		potential = potential && angle >= response->angle_lower_bound && response->angle_upper_bound >= angle;
	}
	if (response->velocity_upper_bound != 0.0f)
	{
		potential = potential && speed >= response->velocity_lower_bound && response->velocity_upper_bound >= speed;
	}

	word response_flags = response->response_flags;

	if (response_flags & 2)
	{
		potential = potential && (collision->type != 4 ||
			!((1 << ((s_projectile_header *)g_4e0300->data)[collision->object_index & 0xffff].unknown00[3]) & 3));
	}
	if (response_flags & 1)
	{
		potential = potential && collision->type == 4 &&
			((1 << ((s_projectile_header *)g_4e0300->data)[collision->object_index & 0xffff].unknown00[3]) & 3);
	}

	short response_type;

	if (1.0f > response->chance_fraction)
	{
		potential = potential && response->chance_fraction > function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__);
	}
	if (potential)
	{
		response_type = response->potential_response;
	}
	else
	{
		response_type = response->response;
	}

	long effect_type;

	switch (response_type)
	{
	case 0:
		*(dword *)&projectile->flags |= 0x200;
		effect_type = 0xf;
		break;
	case 1:
		effect_type = 0x10;
		break;
	case 2:
		effect_type = 0x11;
		break;
	case 3:
		effect_type = 0x12;
		break;
	case 4:
		effect_type = 0x13;
		break;
	case 5:
	case 6:
		effect_type = 0x14;
		break;
	default:
		goto no_effects;
	}
	function_fd7d0(projectile_index, &effects[0], &effects[1], &effects[2], &collision->point, (byte const *)definition,
		effect_type, c_type_47f957(material_index), &sounds[0], &sounds[1], &sounds[2]);
no_effects:

	if (g_4e6948->mode != 4 && (collision->type == 1 || collision->type == 3) && (collision->unknown58 & 8))
	{
		s_type_1e6529 damage;

		function_d6660(&damage, *(long *)((byte *)definition + 0x14c));
		damage.flags |= 8;
		damage.origin = collision->point;
		damage.position = collision->point;
		damage.direction = *velocity;
		function_30bf0(&damage.direction);
		damage.unknown84 = *((byte *)definition + 0x128) & 0x3f;
		damage.material_index.m_index = collision->unknown24;
		damage.unknown80 = projectile_get_material_response(definition, c_type_47f957(collision->unknown24));
		damage.location = collision->location;
		damage.unknown7e = *(short *)((byte *)projectile + 0x1a8);
		damage.scale = damage_scale;
		function_184060(collision->unknown3c, collision->unknown59, &damage, collision->unknown50);
	}

	*end_point = collision->point;
	if (response_type == 2)
	{
		if (collision->type == 2)
		{
			if (!TEST_FIELD_BIT(projectile->object_flags.unknown3))
				bit_vector_set((dword *)&projectile->object_flags, 3, true);
			else
				bit_vector_set((dword *)&projectile->object_flags, 3, false);
			function_fbfd0(projectile_index);
			end_point->x -= collision->normal.i * 0.001f;
			end_point->y -= collision->normal.j * 0.001f;
			end_point->z -= collision->normal.k * 0.001f;
		}
		else if (collision->type == 4)
		{
			vector3f_scale(velocity, 1.0f - response->initial_friction, velocity);
			projectile->ignore_object_index = collision->object_index;
		}
		else
		{
			if (definition->unknownd8 != 0.0f)
			{
				bit_vector_set((dword *)&projectile->flags, 2, true);
				bit_vector_set((dword *)&projectile->flags, 11, true);
				bit_vector_set((dword *)&projectile->flags, 4, true);
				response_type = 3;
			}
			else
			{
				response_type = 0;
			}
		}
	}
	if (response_type == 5)
		projectile->unknown188 = 0.0f;
	if (response_type == 5 || response_type == 4)
	{
		vector3f perpendicular;
		vector3f parallel;
		real parallel_scale = 1.0f - response->parallel_friction;
		real perpendicular_scale = 1.0f - response->perpendicular_friction;
		vector3f reflected;

		vector3f_split_by_normal(displacement, &collision->normal, &parallel, &perpendicular);
		reflected.i = parallel.i * parallel_scale - perpendicular.i * perpendicular_scale;
		reflected.j = parallel.j * parallel_scale - perpendicular.j * perpendicular_scale;
		reflected.k = parallel.k * parallel_scale - perpendicular.k * perpendicular_scale;
		velocity->i = reflected.i - displacement->i + velocity->i;
		velocity->j = reflected.j - displacement->j + velocity->j;
		velocity->k = reflected.k - displacement->k + velocity->k;
		*displacement = reflected;
	}
	else if (response_type != 2)
	{
		*velocity = *g_4687a4;
	}

	if (response->angular_noise > 0.0f)
		random_vector_in_cone(&g_4e7408->unknown0, velocity, 0.0f, response->angular_noise, velocity);
	if (response->velocity_noise != 0.0f)
	{
		real length = function_30bf0(velocity);

		if (length != 0.0f)
		{
			vector3f_scale(velocity,
				projectile_random_range(-response->velocity_noise, response->velocity_noise) + length,
				velocity);
		}
	}

	real speed_squared = length_sq3f(velocity);

	if (response_type != 3 && definition->unknowndc * definition->unknowndc > speed_squared)
		function_faa30(projectile_index, 1);
	if (0.09f > speed_squared)
	{
		projectile->flags.unknown4 = true;
		if (collision->normal.k > 0.3f &&
			(collision->object_index == NONE || collision->object_index == *(long *)((byte *)projectile + 0xb8)))
		{
			velocity->i = 0.0f;
			velocity->j = 0.0f;
			velocity->k = 0.0f;
			if (collision->object_index == *(long *)((byte *)projectile + 0xb8))
				projectile->flags.unknown14 = true;
			else
				function_b9b90(projectile_index, true);
			if (definition->unknownd8 == 0.0f)
				function_faa30(projectile_index, 1);
		}
	}

	switch (response->scale_effects_by)
	{
	case 0:
		scale_a = damage_scale;
		break;
	case 1:
		scale_a = angle * 0.63661975f;
		scale_a = PIN(scale_a, 0.0f, 1.0f);
		break;
	}

	vector3f local_cfa056 = direction;
	bool not_predicted = !projectile_object_predicted(projectile_index);
	bool detonated = response_type == 0;
	bool stopped = response_type == 3;
	bool settled = !TEST_FIELD_BIT(projectile->flags.unknown5) && (TEST_FIELD_BIT(projectile->flags.unknown4) || response_type == 3);

	function_1201a0(&local_cfa056, g_4687bc);
	function_1763a0(&collision->point, &local_cfa056, markers, &collision->normal);
	scale_a = PIN(scale_a, 0.0f, 1.0f);
	scale_b = PIN(scale_b, 0.0f, 1.0f);
	projectile_effect_parameters_initialize(&parameters);
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.markers = markers;
	parameters.marker_count = 6;
	parameters.source = (s_effect_source *)collision;

	if (g_4e6948->mode != 4 || not_predicted || !detonated && !stopped)
	{
		if (impact_cosine > 0.25f)
		{
			bool created = false;

			for (i = 0; i < NUMBEROF(effects); i++)
			{
				if (effects[i] != NONE)
				{
					projectile_impact_effect_parameters(&parameters, projectile_index, effects[i], collision, false);
					effect_new_from_parameters(&parameters);
					created = true;
				}
			}
			if (*(long *)((byte *)definition + 0x144) != NONE && material_index != g_47d8e0)
			{
				projectile_impact_effect_parameters(&parameters, projectile_index,
					*(long *)((byte *)definition + 0x144), collision, true);
				effect_new_from_parameters(&parameters);
				created = true;
			}
			for (i = 0; i < NUMBEROF(sounds); i++)
			{
				long sound_index = sounds[i];

				if (sound_index != NONE)
				{
					s_sound_position position;
					s_sound_request request;

					position.position = collision->point;
					position.compressed_forward = vector3d_compress(&direction);
					position.velocity = *g_4687a4;
					position.location = collision->location;
					request.location.flags = 0;
					request.location.unknown02 = 0;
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
					created = true;
				}
			}
			if ((settled || created) && g_4e6948->mode != 4 && projectile->unknownd4 != NONE && (detonated || stopped))
				function_a85c0(projectile_index, collision, &local_cfa056, settled, scale_a, scale_b);
		}

		if (!TEST_FIELD_BIT(projectile->flags.unknown5) && (TEST_FIELD_BIT(projectile->flags.unknown4) || response_type == 3))
		{
			projectile_impact_effect_parameters(&parameters, projectile_index, *(long *)((byte *)definition + 0xec),
				collision, true);
			effect_new_from_parameters(&parameters);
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
		{
			function_fd560(projectile_index, collision->type == 4 ? collision->object_index : NONE,
				collision->node_index, end_point, (vector3f const *)&collision->location);
		}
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

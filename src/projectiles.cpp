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
	parameters->flags = 0;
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
	parameters.flags |= 4;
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

// MiniMax A (11-12): no new form, no lower score (163): our frame is still 0x48 against retail 0x34, and the last argument of the 0x1697c0 call rides in ebp here and in edx in retail, so the pushed arguments and the returned point slot differ; that callee lives in src/bipeds.cpp, which this lane may not edit, so its register convention cannot be moved from here. BLOCKED-BY 0x1697c0.
/* whether a projectile's path to a point hits anything: the line from it,
   and for projectiles with a radius the two lines either side of it */
// MiniMax I (11-20): no new form, no lower score (163): our frame is still 0x48 against retail's 0x34 and the three ray
// queries still inline 0x16a040, whose defining file is not this lane's: BLOCKED-BY 0x16a040.
// MiniMax B (11-19): no new form kept, no lower score (163): our frame is still 0x48 against retail's 0x34 and the three ray
// queries still inline 0x16a040, whose defining file is not this lane's: BLOCKED-BY 0x16a040. The permuter ran 112 tries in
// 1233 s (--fast --anneal --jobs 1) and its best was 159 in both the reduced and the full image, but that variant swaps the
// ignore-object and ignore-unit arguments of the first function_1697c0 query and reads the radius through a word pointer,
// so it changes behaviour; it is dropped and the body stands.
// MiniMax R (11-16): no new form, no lower score (163): our frame is 0x48 against retail's 0x34; retail keeps the definition in EBP and builds the query arguments in the outgoing area, while this build spills the definition to the frame and holds both endpoint pairs; using one endpoint pair for the opposite query gives 286, a named negative radius gives 184, and moving the opposite pair after the first call with one shared pair gives 220.
// MiniMax A (11-14): no new form, no lower score (163): the frame is 0x48 against retail's 0x34, so the local homes do
// not fit retail's shape, and the model entry and the collision point are taken in the other order afterwards.
// MiniMax H (11-14): no new form, no lower score (163): this round re-read the diff: the zero test still compares against a memory constant where retail reuses a zeroed register for its negation, and the cross product's products are still multiplied in the other order, so the frame and the register plan have to move together.
// MiniMax D (11-14): no new form, no lower score (163): the frame is still 0x48 against retail 0x34 because the three queries are still calls to 0x16a040, which retail inlines; that callee is in src/unknown_1689b0.cpp: BLOCKED-BY the callee.
// MiniMax B (11-13): no new form, no lower score (163): the frame is 0x48 against retail's 0x34, so this build's local homes do not fit retail's shape, and the model entry and the collision point are taken in the other order afterwards; the frame follows from the locals, so the body has to be respelled together.
// MiniMax H (11-12): no new form, no lower score (163): retail's return-true block still sits right after the first call and jumps back to it where ours puts the merged block last, and the collision pointer is still loaded into ebp.
// MiniMax G (11-11): no new form, no lower score (163); the frame is 0x48 against retail's 0x34 and the three ray queries still
// inline 0x16a040, whose defining file this lane may not edit; the radius at each use, the collision pointer read through its
// own address, the side queries joined as one expression and an early return for the radius test all score 163 or higher.
// MiniMax H (11-11): no new form, no lower score (163); the frame is 0x48 against retail's 0x34 and the three ray queries still expand 0x16a040, whose defining file is not this lane's.
// MiniMax R (11-10): no new form, no lower score (163); the frame stays 0x48 against retail's 0x34 and the three ray queries still inline 0x16a040, whose defining file is not this lane's.
// MiniMax A (11-11): no new form, no lower score (163); the frame is 0x48 against retail's 0x34 and the prologue
// order differs with it: retail reads the tag table's base, the projectile's radius and the object pool before the
// four endpoint pairs are formed, ours keeps the radius and the vector in the frame. The endpoint pairs computed
// together, the radius read at each use and the collision pointer read through its own address all leave the frame
// at 0x48 and the same 163 differences, and the forms with fewer live values (a shared offset vector, a side vector
// in the frame) score no lower; the three ray queries still inline 0x16a040, whose defining file is not this lane's.
// The original body is kept.
// MiniMax I (11-10): no new form, no lower score (163); the frame stays 0x40 against retail's 0x34 and the three ray queries still inline 0x16a040, whose defining file is not this lane's.
// MiniMax H (11-04): no new form, no lower score; the three ray queries have to inline 0x16a040, whose defining file is not this lane's.
// MiniMax A (11-03): no new form, no lower score.
// MiniMax C (11-14): no new form, no lower score (163): the simultaneous endpoints give retail's 757/756 bytes, but the frame is
// 0x48 against retail's 0x34 and the endpoint and query homes still differ; the shared input differences ride on the same
// contributor, so no spelling of this body alone reaches retail.
// MiniMax I (11-15): no new form, no lower score (163): the frame is 0x48 against retail's 0x34 and the endpoint and query homes differ, and the three ray queries still inline 0x16a040, whose defining file is not this lane's.
// MiniMax S (11-15): no new form, no lower score (163): the simultaneous endpoints give retail's 757/756 bytes, but the frame is 0x48 against retail's 0x34 and the three ray queries still inline 0x16a040, whose defining file is not this lane's.
// score 163 (was 163): simultaneous offset endpoints recover 757/756 bytes; frame 0x48
// versus 0x34 and endpoint/query homes still differ. Shared input differences 220;
// radius at use 224; both 233; simultaneous endpoints 163 plain (kept); endpoints with
// radius reads 181, plus shared differences 188; shared ray displacement 189, with
// shared cross product 189; first-ray scope 165, with radius reads 173.
// Round 212: shared negative radius 173; plain endpoint loop 204; side producer
// scope 163; negative/loop 204; negative/scope 173; loop/scope and all three 204.
// Negative with initial-ray scope 175 (frame 0x3c); consistent radius at use with
// initial scope alone/side scope/endpoint loop 173/173/201. Frame and ray homes remain.
// Original-producer all-ray vector reuse 163; side/query workspace reuse 163; complete
// vector reuse 166 (756 bytes, frame 0x3c); with shared inputs 165, radius reads 179,
// both 189; complete reuse with early admission 183, plus shared inputs 186. Restored.
// Round 279: all four endpoints through existing point setters, with query-vector reuse
// and result-first exit combinations 163/184/163/183; existing scaled-vector sums on the
// same graphs 180/177/181/178. Original body/include set restored; frame/tag/query homes remain.
// Round 266: native aggregate producers for all four endpoints, initial ray,
// lateral displacement/cross output and all seven subsets 163 each; complete
// endpoint aggregates with the negative pair first 186. Original body restored.
// Round 173: native position/ignore/radius fields with external object/tag pointer or reference
// receivers, mutable or read-only, all eight combinations 163. Original layout and body restored.
// Round 226: positive/negative endpoint names, reversed declarations and full displacement roles 163/163/163;
// with bounded direct ray 165, live radius 181, both 173; actual call results 172, all together 179.
// Original body restored; frame 0x48/0x34 and tag/query ownership remain.
// Round 397: immutable positive/negative/both endpoint pairs 163 each; each with
// bounded initial ray 165; positive/both with original query reuse 163 each. Actual
// initial displacement retained after the read-only query 180; with shared cross,
// later query reuse or both 180 each. Original body restored; frame/tag/query homes remain.
// DL176: Whole actual query-result lifetime in bool/byte/short/long 182/177/172/168; with
// consistent radius-field reads 198/193/179/185. Full-width result reaches 756 bytes but
// regresses. Original result exits, cached radius, simultaneous endpoints and body restored;
// frame/tag/query homes remain.
// Round 430: complete repeated positive/negative offsets, native products or existing scale producer,
// with actual long query result and bounded first-ray combinations 168/170/167/169 each.
// All reach 756 bytes; unbounded/bounded frames 0x3c/0x30 still miss 0x34. Original body restored.
// Round 213: existing staged cross with original/shared input differences and original/bounded
// initial ray 163/163/165/165; consistent radius-field counterparts 181/188/173/180.
// Original body restored; tag EBP and native frame 0x34 endpoint/query overlap remain.
// Round 42: normalized side consumed as final negative endpoint 164 (frame 0x3c);
// complete scalar cross input, direct up fields and both 163 each; endpoint reuse with
// scalar input/direct up/both 164 each, with bounded first ray 166. Uniform radius
// fields on endpoint reuse alone/all-input graph 181, with bounded first ray 173 each.
// All original executable source restored; frame 0x34 and tag/query allocation remain.
// Round 10 (m3 lane 2): retail computes each endpoint product twice (no common side * radius between
// the start and end points: separate radius copies, as an inlined two-point ray test's parameters
// give); block scopes give the slot sharing but not the products. Each query vector in its own block
// 166 (frame 0x30); the two side query vectors only 164; all three with the radius read again inside
// the radius block 171; endpoints through vector3f_add_scaled with 0 - radius / -radius 180/180 (769
// bytes). Body restored.
// Lane 15 round 18: retail inlines the two-point ray test 0x16a040 for all three queries (its
// vector homes give retail's sharing: first query/start, both offset queries). With 0x16a040
// made `inline` (noinline declaration dropped): three calls 187 (frame 0x3c); radius field at
// each use 166 (integer registers and opening as retail; end.z spilled into end's home); block
// radius local 188/170; origin-side endpoints first 174 (frame 0x30); endpoints through
// vector3f_add_scaled 158 (F0 spill as retail); with a named negative radius 159; offset queries
// joined by || 158. Not kept: 0x1c8df0 then inlines three of its 0x16a040 calls (170 -> 457).
// Round 22 (m3 lane 15, one-file harness exact at 163, radius form 181 in --fast too): radius field at each use
// 181 (definition in EBP as retail); single-exit result 184, with the radius at use 187; first query vector through
// vector3d_from_points3d 163, with the radius at use 188; side delta through it 163, with the radius 181, both 188;
// endpoint declarations at the block top 163; first query vector reused for both offset queries 163, with the
// radius 180; a separate opposite query vector 164; opposite endpoints computed first 186.
// Round 34 (m3 lane 11): BLOCKED-BY 0x16a040's noinline declaration (kept out of line for 0x1c8df0's calls): retail's
// three queries are that test inlined. The three queries as calls to it 328 (611 bytes, out of line); the query
// vectors renamed 163 and the endpoints renamed 163 (same code, so slot order here does not follow names); the side
// delta computed k, j, i (retail's load order) 166; the radius read from the field in the test and into a block
// local 184 (the collision pointer keeps EBP).
// Round 36 (m3 lane 11): the three queries as calls to 0x16a040 with a __forceinline redeclaration here 328
// (the defining file's noinline wins); with that noinline declaration dropped 187 (inlined, frame 0x3c;
// 0x1c8df0 170 -> 457, 0xcf040/0x24da18/0x24e59f stay matched); on that, endpoints through vector3f_add_scaled
// 173, radius compared from the field and read in the block 170, radius field at every use 158 (definition in
// EBP as retail; frame 0x40 vs 0x34 and the shared return-true block remain). All restored.
// Round 229: complete origin/target/both point values, native or library copies,
// 196/181/221 in each family; both with bounded initial ray 221, shared query vector 218.
// Every original input observation and executable body restored; native frame/tag/query homes remain.
// Round 2 of #1061: logic walk against retail, no behaviour difference found: first query
// (flags 0x2480000f, origin, point - origin, projectile+0x140, projectile index), radius test `0.0001 > radius`
// then `+0xc4 != NONE`, side = cross(up, delta) in retail's component order, normalise and the g_4687ac fallback,
// the four endpoints (side * radius, `0 - radius` for the negative pair; the negative products take radius first
// on x and the side first on y, z), flags 0x4800008, ignore NONE for both side queries, the offset vector as end
// - start. Retail's return-true block sits right after the first call and later hits jump back to it; ours puts
// the merged block last. New forms: collision pointer read through its own address 163 (the load is still hoisted
// into EBP), with the radius at each use 181 (745 bytes; EBP is then the definition and ESI reloads the
// collision for the side queries as retail, but the frame stays 0x48 and the end points are still stored);
// a local __forceinline helper with 0x16a040's body for the three queries 187 (735 bytes, frame 0x3c); side
// queries joined as one `||` expression 163; early `return false` for the radius/tag test 181 (767 bytes).
// Permuter (25 min on #1061, about 1140 variants): 160 only with vector3d_from_points3d's two points swapped; not kept.
// MiniMax A (11-13): no new form, no lower score (163): our frame is 0x48 against retail's 0x34, so every later offset is shifted;
// the permuter ran 78 tries in 600 s and kept the baseline, and this round's run (4 tries in 394 s) kept it again.
// This round: moving the opposite-point block after the first call scores 220, and re-reading the radius after the calls scores
// 184; both are reverted.
// the permuter ran 78 tries in 600 s and kept the baseline.
// MiniMax S (11-16): no new form, no lower score (163): the frame is still 0x48 against retail's 0x34 and the three ray queries still inline 0x16a040, whose defining file is not this lane's: BLOCKED-BY 0x16a040.
// MiniMax C (11-16): no new form, no lower score (163): the frame is still 0x48 against retail's 0x34, so every later offset is
// shifted, and the three ray queries still inline 0x16a040, whose defining file is not this lane's: BLOCKED-BY 0x16a040.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (163): the frame is still 0x48 against retail's 0x34, so every later offset is
// shifted, and the three ray queries still inline 0x16a040, whose defining file is not this lane's: BLOCKED-BY 0x16a040.
// MiniMax E (11-17): no new form, no lower score (163): retail's frame is 13 dwords and its slots are the negated radius (one),
// the side (three), the opposite start (three), the start (three, which is also where the first query's vector lives) and the
// offset (three, reused by the second query); retail keeps no end point at all (it computes it in a register and subtracts the
// start) and its opposite end lands in the side's slots, so this build's 0x48 frame, with the end and the opposite end
// materialised, cannot be 13 dwords; dropping the end point and computing the offset inline measures 182 to 191 with a 0x3c
// frame, and the opposite end does not take the side's slots here.
// MiniMax G (11-20): no new form, no lower score (163): the frame is still 0x48 against retail's 0x34, because this
// build keeps the end point and the opposite end as locals of their own where retail computes the end in registers
// only and lands the opposite end in the side's slots; the three ray queries still inline 0x16a040, whose defining
// file is not this lane's: BLOCKED-BY 0x16a040.
// MiniMax R (11-20): re-checked, no new form and no lower score (163): the frame is 0x48 against retail's 0x34, so every home is out by a different amount, and the tag table is loaded before the unit entry where retail loads it after: BLOCKED-BY 0x16a040.
// Endpoint/query homes and tag residency still differ. Early positive displacement
// with its original declaration, scoped end, scoped aggregate or existing point setter:
// 184 each. Reload radius after normalization on the same forms: 195 each.
// NOT kept: all shrink the frame to 0x3c and raise the score.
// Stage the cross in place over the lateral displacement or up-vector copy, with
// original or bounded initial ray, 177/179 and 189/191. Consuming the same local for
// the negative endpoint gives the same scores. NOT kept: frame, extent and score
// do not agree with the retail allocation.
// M3 lane 14 r178 (h2m fast; control 163; aligned = rows paired by a sequence diff, masked = registers and stack
// offsets masked: 291 / 111). Reading from the frame packer: ours packs six 12-byte slots (0x48) because the first
// query vector and `end` are function-scope address-taken locals that interfere with everything after them;
// retail's 0x34 is a 4-byte spill of the negated radius plus four 12-byte slots (side shared with opposite_end,
// opposite_start, start shared with the first query vector, the offset vector), the layout three inlined two-point
// ray tests give, each with its own vector, and `end` is never stored. The definition is never an integer candidate
// here (it lives in the collision parameter's home) and the collision pointer takes EBP at priority 32; retail
// gives EBP to the definition and re-reads the collision pointer from its stack home. Forms (blocks are kept only
// with a match): each query vector in a block of its own 166 (frame 0x30, retail's slot grouping; aligned 160,
// masked 101); that with the offset vectors written from the end fields 166 (same code, `end` still stored); with
// no `end` local (offset = side * radius + point - start) 185 (741 B); that plus the radius read from the field in
// the test and again after the normalize 195 (735 B); the block form with only the radius re-read after the
// normalize 186 (743 B, masked 97); that with the four endpoints through vector3f_add_scaled 175 (762 B). A
// forced-ranking search on the block form: best single decisions 168 (aligned 156); the negated radius's spill
// slot is not a ranking. Lead: the block form plus whatever raises the XMM pressure enough to spill the negated
// radius (retail computes each endpoint product twice, with a second copy of the radius). Body unchanged.
// M3 lane 8 r264 (fast with 0xf8eb0 1013, 0x16a040 and 0x1c8df0 MATCH): kept, the same code (163, listing identical):
// the first query vector and the side's delta through the existing vector3d_from_points3d in place of two hand-written
// copies of its body. Same code as well: the side through the existing cross3f(up, &delta, &side) 163 (left out: this
// file does not expand that helper yet), with both differences 163; the first query's result named 163.
// M3 lane 6 r274 (fast screen with 0xf8eb0, 0x16a040, 0x1c8df0 and 0x1697c0; control 163 at 757 B, aligned rows 150).
// Retail reads the radius field twice (the 0.0001 test against [definition + 0xc8] with the definition in EBP, then
// once after the side's normalise) and lays the first query's return-true block right after its call. Forms: the
// first offset vector computed ahead of the opposite pair 184 (740 B, aligned 120); `end` in a block of its own around
// the first offset query 182 (741 B); `origin` as a pointer to const 163 (same code); the radius field read at each
// use with no local 188 (737 B); the first query negated with the radius block inside it and `return true` last 164
// (757 B, aligned 119; the return-true block still goes last). BLOCKED-BY 0x16a040 (retail expands it here; its
// noinline declaration stays for 0x1c8df0's calls at this link's inline threshold).
// M3 lane 16 r225 (H2M_FAST with 0x16a040 and 0x1c8df0 MATCH; control 163). Retail forms the normalise test's zero in
// XMM7 (`xorps`, then `ucomiss xmm0, xmm7`) and keeps it for the `0 - radius` products; ours compares against a memory
// constant and forms the zero again later. Forms: `!function_30bf0(&side)` 163 (same code); the zero on the left of
// the test 167 (756 B, retail's length: the zero is then a register, but the compare's operands are the other way
// round); a `real const zero` for the test and the four negated radii 163 (same code); the radius read from the field
// in the test and into a local after the normalise 193 (735 B), that with `!` 193, with the named zero 184 (743 B).
// Still BLOCKED-BY 0x16a040 (retail expands it here; its out-of-line declaration is in another lane's file).
// M3 lane 3 r351 (H2M_FAST with 0x16a040 and 0x1c8df0 MATCH; control 163 at 757 B, frame 0x48). Frame reading: ours
// packs six 12-byte objects (side with the side queries' vector, opposite start, opposite end, start, the first
// query's vector, end); retail's 0x34 is the negated radius, side sharing with the opposite end, opposite start,
// start and one vector cell for all three queries, as three expanded copies of 0x16a040 give it. The return-true
// block: with three `return true` statements our build keeps the block at the last one and sends the first query's
// hit forward to it; retail keeps it after the first call and sends the later hits back. Forms: both side vectors
// formed ahead and `return first_side || second_side` 192 (743 B, frame 0x3c: the block is then after the first call,
// but the expression's result is formed in EAX with its own two exits); a `bool result` set by the two side queries
// with the second in the first's else and `return result` 166 (756 B, frame 0x50: the block after the first call, the
// result a stack byte); the result set only by the last side query 172; the radius block as a file-local inline
// function returning the side queries' result, as `return helper(...)` 722 and as `if (helper(...)) return true` 726
// (217/213 B: called, not expanded; diagnostic). None kept. Still BLOCKED-BY 0x16a040's out-of-line declaration,
// whose file another lane holds this round. Body unchanged.
// M3 lane 8 r277 (H2M_FAST with 0xf8eb0 and 0x30bf0; control 163 at 757 B). Retail re-reads the collision pointer
// from its stack home for each query and gives EBP to the definition; ours holds it in EBP. Diagnostics, reverted at
// once (volatile, not keepable): the collision parameter declared volatile in the definition 165 (756 B); that on the
// block form (each query vector in a block of its own, re-measured 166) 153 (756 B, the first difference moves from
// +0x2 to +0x2d), so the pointer's home accounts for about 13 of the count; a volatile negated radius 183, with the
// volatile parameter 187. Real forms: the four endpoints as one four-element array 182 (769 B), on the block form 185;
// the block form with `end` scoped into the first side query's block 185 (741 B); with one block vector shared by both
// side queries 166; with a plain named negated radius 166. Still BLOCKED-BY 0x16a040 (retail expands it three times;
// its out-of-line declaration is in a file another lane holds). Body unchanged.
// M3 lane 13 r203 (fast screen with 0xf8eb0, 0x16a040, 0x1c8df0, 0x1697c0 and 0x30bf0; control 163, aligned 145). Same
// code (163, fast): the start and end points through the existing point_offset_along_vector and the side through the
// existing cross3f(up, &delta, &side), in place of hand-written copies of their bodies. Held by machine 3 with this
// round's 0xcd7b0 form: the batch full check with both lost the layout-sensitive 0x185be0. Body unchanged. The opposite pair stays written out: retail's x product takes the negated radius first,
// and the helper there gives 180 (769 B), for all four points 180. The side formed from the first query's vector
// (no delta) 180 (747 B). Still BLOCKED-BY 0x16a040 (retail expands it three times; its out-of-line declaration is
// in a file another lane holds this round).
// M3 lane 13 r208 (fast screens with 0xf8eb0 982 and 0x16a040, 0x1c8df0, 0x1697c0, 0xcf040, 0x24da18, 0x24e59f, 0x30bf0
// MATCH; control 163 at 757/756 B, frame 0x48 against 0x34; body unchanged). Diagnostics with 0x16a040's out-of-line
// declaration dropped (reverted at once: 0x1c8df0 then goes MATCH -> 450 at 1285/1175 B in every one of them, three
// more of its sites expand; its first site as a call instead of the hand-written copy is the same code). This
// function is unchanged by that alone (163). With the three queries written as 0x16a040 calls: 187 (735 B, frame
// 0x3c, the collision pointer in EBP and the definition spilled); the side queries joined by `||` the same code.
// On that three-call form, by how the radius is read (the test always on the field):
// - one local read after the normalise 188 (736 B), at the head of the block 182, with a named negated radius 180,
//   through the existing point_offset_along_vector 188, with a second local copied from it 193 (731 B): in all of
//   these the collision pointer still takes EBP. Allocation reading: the collision's priority is 38 against the
//   definition's 31 (one reference each in the entry block; the definition once in the test and once in the radius
//   block, the collision in both side-query blocks), so one field read after the normalise is not enough.
// - the field at each use 166 (742 B, aligned rows 291 -> 135): the definition takes EBP and the collision pointer is
//   re-read from its home for the first query and once for both side queries, as retail has it; the head is retail's
//   through the first call. The field is loaded four times there (retail once).
// - the field for the start and a local for the rest 159 (749 B), a local for the start and the field for the rest
//   159 (750 B, aligned 122), start and end through point_offset_along_vector with the field 159 (750 B).
// - two locals with the same field initialiser after the normalise, one for the start and one for the end and the
//   negation (either order, declared at the block head or at the reads, product operands either way round: the same
//   code) 177 (732 B, aligned 122): one field load and a register copy as in retail, the definition in EBP. With a
//   named negated radius 168 (741 B, aligned 141); the negation reading the field again 173 (736 B).
// - the radius local at function scope for the test and read again after the normalise, a second local for the
//   start 189 (720 B, aligned 122): the end products then take the side component first as retail does. Operand-rank
//   reading: a product leads with the operand first referenced later (the side's i, j, k are numbered 14, 17, 19, a
//   local first read after the normalise 20 and up); retail leads with the side component in all six start and end
//   products and with the negated radius only in the two x products of the opposite pair. Both locals at function
//   scope 176 (732 B, aligned 146); the function-scope local alone read again after the normalise 192 (731 B, the
//   collision back in EBP).
// - the return shape on the field-at-each-use form: `return first_side || second_side` 148 (763 B, aligned 134: the
//   return-true block sits right after the first call as in retail, but the expression has its own two exits); one
//   result variable through all three queries 190 (717 B).
// With the declaration kept: the field in the test and one local after the normalise 193 (735 B).
// Left on the best three-call form: the start products' operand order, the negated radius's stack slot (frame 0x30
// against 0x34: retail forms the x product in the negated radius's register and reloads it), the return-true block
// (ours keeps the last one, retail the first) and 24 bytes. Still BLOCKED-BY 0x16a040's out-of-line declaration,
// which 0x1c8df0's match needs at this link's inline threshold. Nothing kept.
// M3 lane 4 r317 (H2M_FAST with 0x16a040, 0x1c8df0, 0x1697c0 and 0x30bf0, all MATCH; control 163 at 757 B, aligned 111).
// Retail tests the radius as `comiss xmm0, [ebp + 0xc8]` straight from the definition in EBP, where ours spills the
// definition into the collision parameter's home and the radius into a dead argument home. Forms: the up vector global
// read at each use 163 (same code); the radius test as `radius >= 0.0001f` 174 (756 B); the definition looked up after
// the first query 185 (749 B); the ignored object index read once into a named local for the three queries 183 (736 B,
// aligned 101); that with the radius field in the test and a local after the normalise 195 (729 B, aligned 95). Still
// BLOCKED-BY 0x16a040 (its out-of-line declaration is in a file another lane holds this round). Body unchanged.
// M3 lane 8 r308 (H2M_FAST with 0x16a040, 0x1c8df0, 0x1697c0 and 0x30bf0 MATCH, 0xf8eb0 982; control 163 at 757 B).
// Retail's end point never reaches memory (its vector is formed in registers straight after it), where ours stores
// it. Forms: `inline` on 0x16a040's definition with its noinline declaration kept and the three queries as calls
// 328 (611 B, still called; 0xcf040, 0x1c8df0, 0x24da18 and 0x24e59f MATCH); the ignore-object argument through the
// typed field 163 (same code); the radius local as `real const` 163 (same code); the up pointer declared at
// function scope ahead of the first query 176 (763 B). Re-measured: the `__forceinline` redeclaration 328, the
// opposite pair after the first side query 220. Still BLOCKED-BY 0x16a040. Body unchanged.
// @retail 0xfc030
bool function_fc030(long projectile_index, point3f const *point, s_collision_result_1697c0 *collision)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	point3f *origin = (point3f *)((byte *)projectile + 0x64);
	vector3f vector;

	vector3d_from_points3d(origin, point, &vector);
	if (function_1697c0(0x2480000f, origin, &vector, *(long *)((byte *)projectile + 0x140), projectile_index, collision))
		return true;

	real radius = *(real *)((byte *)definition + 0xc8);

	if (!(0.0001f > radius) && *(long *)((byte *)projectile + 0xc4) != NONE)
	{
		vector3f side;
		vector3f const *up = g_4687b0;
		vector3f delta;

		vector3d_from_points3d(origin, point, &delta);
		side.i = delta.k * up->j - up->k * delta.j;
		side.j = up->k * delta.i - up->i * delta.k;
		side.k = up->i * delta.j - delta.i * up->j;
		if (function_30bf0(&side) == 0.0f)
			side = *g_4687ac;

		point3f start;
		point3f end;
		point3f opposite_start;
		point3f opposite_end;
		vector3f offset_vector;

		start.x = side.i * radius + origin->x;
		start.y = side.j * radius + origin->y;
		start.z = side.k * radius + origin->z;
		end.x = side.i * radius + point->x;
		end.y = side.j * radius + point->y;
		end.z = side.k * radius + point->z;
		opposite_start.x = (0.0f - radius) * side.i + origin->x;
		opposite_start.y = side.j * (0.0f - radius) + origin->y;
		opposite_start.z = side.k * (0.0f - radius) + origin->z;
		opposite_end.x = (0.0f - radius) * side.i + point->x;
		opposite_end.y = side.j * (0.0f - radius) + point->y;
		opposite_end.z = side.k * (0.0f - radius) + point->z;
		vector3d_from_points3d(&start, &end, &offset_vector);
		if (function_1697c0(0x4800008, &start, &offset_vector, *(long *)((byte *)projectile + 0x140), NONE, collision))
			return true;
		vector3d_from_points3d(&opposite_start, &opposite_end, &offset_vector);
		if (function_1697c0(0x4800008, &opposite_start, &offset_vector, *(long *)((byte *)projectile + 0x140), NONE, collision))
			return true;
	}
	return false;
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

// MiniMax A (11-12): no new form, no lower score (348): the frame of 0x30 agrees but retail takes the projectile index off the stack and forms the entry address itself, keeping the projectile in esi where we keep the index in esi and the projectile in ebx on the stack, so the aim point stack home sits four bytes higher; the declaration and the call contract may not change, so the body stands.
/* where a guided projectile aims: its target's point, led by the target's
   velocity, then wobbled around the line to it or wandering */
// MiniMax I (11-20): no new form, no lower score (348): retail's callee takes only the index on the stack and writes the
// aim point through ebx, a register the callee never sets and no C signature can pass, so the transport, the entry
// allocation and the rotation's register homes stay as they are.
// MiniMax I (11-19): no new form, no lower score (348): the body is still four bytes longer than retail's and the salt local stays where retail re-reads the index; the entry allocation still differs (retail takes the index off the stack and forms the entry address itself), and the aim point's stores and the drift and wander arms' outputs still differ.
// MiniMax R (11-16): no new form, no lower score (348): the body is still four bytes longer than retail's and the salt local stays where retail re-reads the index; the aim point's stores and the drift and wander arms' outputs still differ, and dropping the salt for the re-reads only reaches 328 while the caller 0xf8eb0 rises from 947 to 982.
// MiniMax A (11-14): no new form, no lower score (348): the frame agrees (0x30) but the entry register allocation
// differs - retail takes the projectile index off the stack and forms the entry address itself, keeping the projectile
// in esi where this build keeps the index in esi and the projectile on the stack - and the body is four bytes longer.
// MiniMax H (11-14): no new form, no lower score (348): the shared cross-product helper's spelling still decides this block's shape and its other caller (0xfa580) is matched with the current one, so the helper cannot change; what is left is the product order and the stack slots inside it.
// MiniMax D (11-14): no new form, no lower score (348): the frame 0x30 and the index contract agree; the cross product products are still multiplied in the other order, and the normalising and rotating steps are still scheduled differently.
// MiniMax B (11-13): no new form, no lower score (348): the cross product's products are still multiplied in the other order and the results land in other stack slots, so the block's shape differs rather than a single instruction, and the rest of the body follows that shape.
// MiniMax H (11-12): no new form, no lower score (348); retail takes the projectile index off the stack and forms
// the entry address itself, keeping the projectile in ESI, where we keep the index in ESI and the projectile in EBX
// on the stack, so the aim point's stack home sits four bytes higher; the declaration and the call's contract may not
// change, so the body stands.
// MiniMax G (11-11): no new form, no lower score (348); retail takes the projectile index off the stack and forms
// the entry address itself, keeping the projectile in ESI, where we keep the index in ESI and the projectile in EBX
// on the stack, so the aim point's stack home sits four bytes higher here; the declaration and the call's contract
// may not change, and this round re-read the diff and the index's home is fixed by the caller, so the body stands.
// MiniMax I (11-11): no new form, no lower score (348): retail takes the projectile index off the stack and forms the entry address itself, keeping the projectile in ESI, where we keep the index in ESI and the projectile in EBX on the stack, so the aim point's stack home sits four bytes higher here; the declaration and the call's contract may not change.
// MiniMax H (11-11): no new form, no lower score (348); retail takes the projectile index off the stack and forms the entry address itself, keeping the projectile in ESI, where we keep the index in ESI, the projectile in EBX and save EBX on the stack, so the aim point's stack home sits four bytes higher here than in retail.
// MiniMax S (11-10): no new form, no lower score (348): retail takes the projectile index off the stack and forms the entry address itself, keeping the projectile in ESI, where we keep the index in ESI, the projectile in EBX and save EBX on the stack, so the aim point's stack home sits four bytes higher here than in retail.
// MiniMax A (11-10): no new form, no lower score (348): the frame of 0x30 agrees, but the aim
// point's stack home is [esp+0x24] in retail against [esp+0x28] here, and retail's sole caller
// passes the index on the stack and takes the aim point back in ebx while our declaration and
// call take the index in eax and pass the point's address; a declaration may not change.
// MiniMax R (11-10): no new form, no lower score (348): the aim point's stack home is [esp+0x24] in retail against [esp+0x28] here, and retail pushes EBP and ESI at a different point, so the rotation's register homes still differ.
// MiniMax D (11-10): no new form, no lower score (348): the aim point's stack home is [esp+0x24] in retail against [esp+0x28] here, and retail pushes EBP/ESI after the lookup where ours pushes EBX/EBP/ESI before it.
// MiniMax C (11-14): no new form, no lower score (348): the frame is retail's 0x30 and the body is four bytes long, with the
// index in EAX where retail keeps it on the stack and the normalization and the rotation scheduled in another order; the shared
// normalizer's own callers constrain that helper, so it cannot be spelled differently here.
// MiniMax I (11-15): no new form, no lower score (348): the frame is retail's 0x30 but the index stays in a register where retail keeps it on the stack, the aim point's stack home is [esp+0x28] here against [esp+0x24] in retail, and the normalization and the rotation are scheduled in another order.
// MiniMax S (11-15): no new form, no lower score (348): the frame is retail's 0x30 and the body is four bytes long, with the index in EAX where retail keeps it on the stack and the normalization and the rotation scheduled in another order; the shared normalizer's own callers constrain that helper, so it cannot be spelled differently here.
// MiniMax E (11-20): no new form, no lower score (348): the frame is retail's 0x30 and the body four bytes long, with
// the index in a register where retail keeps it on the stack and the normalization and the rotation scheduled in
// another order.
// score 332 (was 344): Frame 0x30 recovered and retail's 1463 bytes reached; index EAX/output-stack contract and normalization/rotation scheduling remain.
// Earlier 382 (was 382): Frame 0x2c versus 0x30 and index EAX versus stacked index remain.
// Consistent parameter reorder 382; common exit 382; lead field at every use 376 (six-point gain dropped);
// shared target pointer 382; point/direction role names 382; shared cross 382; shared point differences 383;
// complete spherical direction 401; early index-only salt 377 (five-point gain dropped); target-distance
// name 382; shared normalizer 382; dot after trigonometry 382; early salt plus field reads 387.
// DH round 218: separate final aim point/common output 393, both point setters 382, both 393;
// early salt with separate result/setters/both 375/377/375 (seven-/five-point leads restored);
// readonly center with separate result, with/without setters 393/393. Reuse the existing target
// point and publish once, scalar/shared setter 365/365; with early index-only salt 348/348.
// Shared setter plus early salt kept, plain 348; all game-call arguments unchanged.
// DH round 232: Complete rotation cross/output/both 352/353/345 (345 at retail length,
// three-point lead rejected); lead-speed product alone/with cross/with rotation/with both
// 361/374/365/368; all with complete wandering direction 369. All restored; index/output
// contract and normalization/rotation homes remain. Original arithmetic grouping retained.
// Round 248: real center field with pointer/direct uses 348/348; native signed-word salt
// with either receiver 360/360; both existing point-difference producers 368/368, with
// native salt 367/367. Declared lead field read at each use 369, with native salt 372.
// All bodies and real-field trials restored; frame agrees, stacked index/output EBX still differ.
// Parallel lead/turn/drift scalar entry reservations, seven subsets, and complete scalar role
// names all 348; every original declaration and assignment restored.
// DH round 234: caller output promoted before final branches with target/output reads, after
// target-copy acquisition or at the target producer 361/371/395/411; readonly input objects
// with those four boundaries 361/371/395/411. All restored; input contract and vector homes remain.
// DL176: Ret-4 stdcall, inline target, both 348/348/348; with salt at its drift expression
// 365/365/365; both with native signed-word salt late/early 366/360. Original convention, summary,
// salt and complete body restored; stacked-index/output-EBX transport and normalization homes
// remain.
// DH round 236: lead/turn/drift vector storage promoted without moving their input reads,
// all seven subsets 348 each; complete promoted graph with role-based point/vector names 348.
// Original branch storage and complete body restored; input transport and vector homes remain.
// Round 430: complete lead-offset/staged turn-cross/clock receiver subsets
// 344/348/344/362/365/362/365; complete graph with point/direction names and declaration order 365.
// Four-point lead-offset forms reach retail length but are below the keep margin; original body restored.
// Round 294: Unsigned word/dword salt 360/371; paired word/dword phase counters 354/371;
// word-word/dword-word/word-dword/dword-dword 354/354/371/371. Complete body
// restored; stacked-index/output-EBX transport and vector homes remain.
// Lane 14 r16: retail writes the output in each of three exits (two point setters and a plain copy)
// and reads the index again for the salt: late named salt with the three exits 382 (the index stays
// an EAX argument copied to EBX, the output goes to EBP); parameters swapped 382 (same code); a
// target pointer local 382; `(void)&projectile_index` 382; the salt written at both uses 328 (retail's
// convention: index on the stack, frame 0x30, first difference +0x4f; aligned difference 263 -> 162,
// not kept as it is a value written out at each use); without the target local 328; that with
// normalize_inline 326 (aligned 168); with a wander direction vector 362 (aligned 150). Remaining:
// retail's zero register in XMM4 from the to_target block and the normalized components kept in
// XMM1-3. Body restored.
// Round 10 (m3 lane 2): output written in each of the three exits with the entry salt 377 (1477
// bytes); salt named after the center pointer 347; game time named in the wander branch 348; that
// with the salt named there too 365; the wobble clock as an if/else in place of the ternary 348.
// The salt written at both uses again gives retail's convention, 329, and with the three exits 328
// (aligned difference 140, 70 with registers masked: the rotation's products and the normalized
// components' homes remain). Body restored.
// Round 22 (m3 lane 15): the header normalize_inline 348; lead field read at each use 369; the file normalize
// helper with one exit 344 (1454 bytes, four points; 0xfa580 stays matched, 0xfbd40 3); that with the output
// written at three exits 358; plus the salt computed in the wander branch 345 (projectile in ESI as retail, index
// EAX to EBX, output EBP, frame 0x2c); plus a target pointer local 345 (same code).
// On the one-exit helper: salt in the wander branch alone 359; three exits + wander salt + lead read at each use
// 351 (1463 bytes); three exits + lead at each use 361; lead at each use 352 (1463 bytes).
// Round 34 (m3 lane 11): the salt written at both uses with the output written at three exits (two point setters
// on aim_point, the plain copy in an else) gives retail's whole convention (index on the stack re-read for the
// salt, output in EBX, definition spilled, frame 0x30; identical to +0x4f) at 328, aligned difference 162 (0xf8eb0
// 946 -> 969); left: retail's early SSE zero (xmm4) and to_target's components kept in xmm1-3 across the normalize
// merge, and the rotation's register homes. On that form: normalize3d 336; vector3d_from_points3d for to_target
// 350; lead field read at each use 341 (1463 bytes, index back in a register); wobble clock as if/else 328 (same);
// up vector read through the global at each use 328 (same).
// Round 36 (m3 lane 11): on round 34's form, the wander offset as a named direction vector before the scaled
// add 362 (its x87 tail is retail's exactly; that form is 19 bytes long elsewhere: retail keeps to_target in
// xmm3-xmm1 and a zero in xmm4 across the normalize merge and re-reads the lead field at its second use). On
// this form: that vector 365; the salt read late through the index's address 366 (index copied to EBX at
// entry); normalize3d in place of projectile_normalize 344 (1454 bytes); with the wander vector 343 (1470
// bytes); on that, the lead field at each use 349, salt named in the wander branch 361, cross3f for the axis
// 343 (same code), output written at three exits 378, to_target through vector3d_from_points3d 377, the lead
// and wander adds through vector3f_add_scaled 343/343 (same code).
// Round 126 (m3 lane 6, fast with 0xf8eb0/0xfa580/0xfbd40/0xf86f0/0xf8db0): the game time named once in the wander
// branch 348 (same code); that with the salt computed in the branch, after or before the game time, 365/365 (1469
// bytes); the wander amount as one nested ternary 348; the up pointer declared after the axis 348. Retail keeps the
// index on the stack (re-read and shifted in the wander branch, its home then reused for the yaw) and the output in
// EBX; the wobble path pops and writes the output itself.
// Round 109 (lane 8, fast with 0xf8eb0/0xf86f0; aligned = difflib count 218): `to_target` declared before the
// aim point 348; `point3f const *center` 348; the drift test as `distance > 0.0001f && flag` 354 (1471 bytes); the
// up-vector pointer declared after `axis` 348; the lead block's speed through the existing magnitude3d 348 (LTCG
// inlines it; identical code). The index EAX/output-stack convention (retail: index on the stack, re-read for
// the salt, output in EBX) still sets every register from the first instruction.
// Round 16 (m3 lane 17, fast): salt declared at entry and assigned in the wander branch 365 (1469 bytes), with
// the output written at the three exits 382 (1480 bytes); to_target declared first 348 (same code); salt
// products as `3 * salt` / `7 * salt` 348 (same code); the wander amount as one conditional expression 348
// (same code). Retail's caller sets the output with `lea ebx, [esp+0xc4]` and pushes only the index, and
// this body saves only EBP/ESI/EDI: the output arrives in EBX and is never written there.
// Round 22 (lane 17, fast): the target point local renamed 348 and the direction local renamed 348 (identical
// code: names do not order this frame's slots); the salt written at both uses re-measured 329 (retail's stack
// index, the rest offset by retail's 0x18 to_target slot and early xmm4 zero), with either rename 329. Retail
// scales to_target as `s * i` from memory (copy of s) but j and k in place in xmm2/xmm1, the mixed pattern
// of i written by name and j/k written through a pointer; ours copies s for all three.
// Y488: plain lead/turn/drift component loops, seven subsets, 347/358/358/362/362/355/355;
// all with twice-used drift tick 355. Lead-only reaches 1463 bytes but gains one; restored.
// Stacked index/output EBX transport and normalization/rotation homes remain.
// Y492: complete clamped time/lead/turn-amount producers in seven subsets
// 348/348/348/352/352/352/352; all with clamped drift producer 366.
// All restored; index/output transport and normalization/rotation homes remain.
// Round 495: Complete normalizer input vector/scalar snapshots with reciprocal/result
// variants 464 (eight forms); forced original graphs 410/348, forced shared-reciprocal
// single-exit graphs 398/344 (344 raises other users 0 to 8 and 3 to 10). All helper
// changes restored; stacked-index/output transport and component homes remain.
// Round 497: Uniform parallel/cosine-axis/sine-cross term subsets 366/348/348/348/366/348/348; all
// with per-use lead field 369. Original body restored; stacked-index/output-EBX transport and
// normalized component homes remain.
// Round 244: existing moving/havok object getters, each with early/drift-local salt
// and common/branch-final point output: 348/377/365/382, twice. Original macro,
// salt, point workspace and final publication restored; frame 0x30 agrees, stacked
// index/output-EBX contract and point/direction homes remain.
// M287: Complete multi-use normalized-component storage in six producer
// orders, then mutable/immutable turn-scope ownership:
// 348/348/348/348/348/348/348/348. Original vector reads restored;
// stacked-index/output transport and normalization homes remain.
// Round 43 (lane 15, fast with 0xf86f0; 0xf8eb0 946 throughout): normalize3d alone 344 (1454 bytes), a gain of 4, not kept; a
// single-exit normalizer local to this function (three orders of the sum and the reciprocal, diagnostic) 346/346/346 (1454);
// output at the three exits 377 (1477), with normalize3d 358 (1464); the salt in the wander branch 365 (1469), with normalize3d
// 359 (1456); both 382 (1480), all three 345 (1467). Retail tests `ja` to the zero arm with j and k already in xmm2/xmm1 and
// the zero in xmm4 from the entry; no plain form brings them there.
// Round 2 of #1061: full statement walk against retail found no behaviour difference. Checked: the object and tag
// lookups, the f86f0 call (target in ecx, output in edi), to_target i/j/k order, the normalizer's skip path (to_target
// untouched, distance 0), the lead block (+0x198 > 0, speed > 0.0001, ba1d0 and 30bf0 arguments, the two 0..2 pins, the
// lead field re-read, the i/j/k adds), the drift test (+0xbc bit 9 and distance > 0.0001; bit 7 tested separately for
// the wander arm), the up x to_target cross products, the clock (null and active tests, game_time * rate * 6.5), the
// 0.05 pin, the dot/cross/cos/sin terms of every component, the wander range, its 10/2 thresholds and 0.8 pin, the
// 3/7 salts with the 0xffff masks, the two 17c900 calls (7*salt first, then 3*salt) and the cos/sin of yaw/pitch, and
// every constant at its retail address (0.0001, 1, 2, 6.5, 0.05, 0.8, 0.1, 10, 1/3, 2pi, pi/2, pi). The only
// differences are the three output stores (retail stores straight to the output in each exit; ours copies the point
// once, same values) and the angle/cosine reusing the dead index slot (esp+0x40). The retail caller (call at 0xf91a6: `push
// index; lea ebx, [esp+0xc4]; call`) proves the callee convention (index on the stack, output in ebx); only the salt
// written at both uses plus the three exits gives it (328, caller 0xf8eb0 946 -> 969, so the pair rises by 3,
// 1294 -> 1297, and the form is not kept). On that form: the three wander components computed into locals before the point set 328
// (same code); `game_time` named in the wander branch 328 (same); wander direction vector 362 (1482 bytes, its tail is
// retail's); the drift rotation as a named vector then scaled and stored 330 (stores land last as retail, schedule still
// differs). Remaining as before: the early xmm4 zero, to_target kept in xmm1-3 across the lead merge, the rotation's
// register homes.
// MiniMax A (11-13): no new form, no lower score (348): the frame agrees (0x30) but the entry register allocation differs, and
// the body is four bytes longer than retail's.
// MiniMax C (11-15), on its not-kept 328 form (below; main stays 348): the salt is taken from the projectile index at its two uses instead of from a
// local at the entry, and the drift and wander arms store the point into the output and return, which gives retail's
// three output stores; the caller's inlined copy of this body rises from 947 to 982, and the index/output contract and
// the rotation's register homes remain.
// MiniMax C (11-16), NOT kept: 328 (was 348) with the salt local dropped for two (projectile_index >> 16) re-reads
// and the aim point written straight through aim_point with an early return in both arms; 0xf8eb0 went 947 -> 982
// with it. Without the re-reads (salt kept) 377 (fast). The re-read of a named local is kept only with a match.
// MiniMax S (11-16): no new form, no lower score (348): the frame is retail's 0x30 but the body is four bytes long, with the index in eax where retail keeps it on the stack and the normalization and the rotation scheduled in another order; the shared normalizer's own callers constrain that helper, so it cannot be spelled differently here.
// MiniMax C (11-16): no new form, no lower score (348): the frame is retail's 0x30 but the body is four bytes long, with the
// index in eax where retail keeps it on the stack, and the normalization and the rotation are still scheduled in another order;
// the shared normalizer's own callers pin that helper, so it cannot be spelled differently here.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (348): the frame is retail's 0x30 but the body is still four bytes long, with
// the index in eax where retail keeps it on the stack, and the normalization and the rotation are still scheduled in another
// order; the shared normalizer's own callers pin that helper, so it cannot be spelled differently here.
// MiniMax E (11-17): no new form, no lower score (348): the frame is retail's 0x30 but the body is still four bytes long, with
// the index in eax where retail keeps it on the stack and the normalization and the rotation scheduled in another order; the
// only form below 348 writes the salt expression out at both its uses, which the rules forbid, so the shared normalizer's
// callers pin that helper.
// MiniMax E (11-19): no new form, no lower score (348, baseline): the prologue still loads the two globals in the
// opposite order (this build takes the unit table through ecx and edx, retail takes one through eax and the other
// through ecx), and the shared normalizer still pins the rest of the body.
// MiniMax R (11-20): re-checked, no new form and no lower score (348): retail reads the index from [esp + 0x34] and masks it before the prologue pushes while this build loads the two table pointers first and keeps the masked index in esi where retail keeps the unit entry there.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): the aim offset's rotation through include/axis_rotation.h's helper (the cross axis turned about the
// target direction in place, then scaled into the point) 370 (1474 B). Restored.
// Round 467: wander-local salt with signed phase counters masked on initialization 365/365,
// unmasked until conversion 365/365, separate salt offsets 365/365, or masks applied in place
// 365/365 (direct tick reads / one shared tick). The 0x30 frame stays, index remains in EAX,
// and the output is still stacked.
// Round 469: pitch/yaw offsets at entry 377, yaw/pitch at entry 373, pitch/yaw in the drift arm 347,
// and yaw/pitch there 359. Turn/drift/both point setters used as publication results 396/390/390,
// both with entry offsets 421. The one-point drift form is below the keep threshold. Restored.
// M3 lane 7 r228 (fast with 0xf8eb0, 1030 throughout). Reading: retail passes the output pointer in EBX and the index
// on the stack (only EBP, ESI and EDI are saved; the three exits store through EBX); ours passes the index in EAX, keeps
// the output on the stack (read once at the end) and holds the salt in ESI from the entry. The parameters declared the
// other way round (output first, the one call changed with it) 348 (same code: the convention follows the body). Forms:
// the salt as `short` 360 (1470 B); the lead time folded into the lead product 447 (1531 B, the pin repeats it); the
// drift's cosine before its sine 351; the final copy through real_point3d_set 387 (1492 B); the drift amount computed
// ahead of the clock 354 at retail's 1463 B (retail computes the clock, the angle, then the amount). Same code: the up
// vector read through the global at each use, the clock as an if/else, the drift dot through dot3f, the drift axis
// through cross3f(up, &to_target, &axis), the +0x30 point read through the projectile at each use, the drift's point
// update as three `+=` statements.
// M3 lane 3 r316 (fast with 0xf8eb0; control 348, 0xf8eb0 1013). Retail's three exits store through EBX: each arm
// writing the output through real_point3d_set with the plain path's copy in a final else 377 (1477 B), with that copy
// through real_point3d_set 382 (1484 B), with the salt local declared in the wander arm 382 (1480 B); the local point set
// as now and copied to the output in each arm and a final else 390 (1489 B). Diagnostic: the three exits with no salt
// local (the shift at both uses) 328 (1466 B, the entry then retail's: index from the stack, no EBX save; next the
// inlined normaliser, where retail holds y and z in XMM2/XMM1), 0xf8eb0 1027 (4699 B).
// M3 lane 14 r165 (fast screen with 0xf8eb0, 1013 throughout unless noted; aligned = difflib rows, masked = registers and
// stack offsets masked; control 348, aligned 263 / 119). The three exits as direct component stores (`aim_point->x = ...`,
// the plain copy in a final else) 377 (1477 B, the same code as the point setters); that with the salt named just ahead of
// the wander clock 382 (1480 B); the wander range through the existing magnitude3d 348 (same code). Lead, a declaration
// moved into a branch so kept only with a match: the three direct-store exits with the salt named as the first statement
// of the wander arm 332 at 1468 B, aligned 174 / 105, 0xf8eb0 1027: retail's whole convention (index on the stack and read
// again for the salt, output in EBX, first +0x4f), where the salt named just ahead of the clock keeps the index in a
// register; the same salt placement with the single final copy 366 (1472 B). On that lead the lead field read at each
// use (retail reads +0x198 again in the lead block) 380 (1478 B: the index goes back to a register). Diagnostic (a value
// written at each use): the shift at both uses with the direct-store exits 328 (1466 B, aligned 162 / 99). Left on the
// lead: retail's early SSE zero (xmm4), to_target's j and k kept in XMM2/XMM1 from their x87 transfer through the
// normaliser to the drift cross, the lead field's second read, and the rotation's register homes. Body unchanged.
// M3 lane 14 r178 (h2m fast with 0xf8eb0 and 0xfaa60; control 348, aligned 263 / masked 119). On the r165 lead
// (direct component stores at the three exits, the salt named as the wander arm's first statement: 332, masked 105;
// match-only): the header's normalize3d 336 (1455 B, masked 99: the normalizer then has retail's shape, the early
// zero and the magnitude stored before the test; retail also carries all three normalized components in registers
// across the merge, ours only i and j); that with the lead field read at each use as retail 367 (the index goes back
// to a register: the allocator ranks the target pointer above the aim pointer, 29 vs 28, the extra field read
// costing the aim pointer one unit in a block where it is live; retail's convention needs that unit back); the +0x30
// position read through a declared member in place of the `center` pointer 367 / 336 (same code); to_target through
// vector3d_from_points3d on the normalize3d lead 318 at 1463 B (aligned 196, masked 124: the rows move further from
// retail's). On main's body: vector3d_from_points3d and normalize3d together 365, vector3d_from_points3d alone 368.
// Body unchanged.
// M3 lane GB r49 (23 fast trials across 3 batches with 0xf8eb0 1013, 0xfaa60 1146, and 0xfa580/0xfbd40/0xf86f0/0xf8db0
// all MATCH; control 348 at 1467/1463 B, +0x4; body unchanged, held as a match-only lead): on 3-exit `normalize3d` +
// `projectile_index >> 16` at both uses + lead field re-read at both uses (which shrinks the frame to `0x2c` with
// `double cosine_pitch` + wander `vector3f direction` + drift `vector3f rotated`, matching all 24 wander-tail and 14
// drift-tail instructions op-for-op at `323`, `1480 B`, `mk=99`; + `vector3d_from_points3d` `356`, `1473 B`, `mk=87`;
// with inline `cos(pitch)` `323`, `1474 B`; retail cross order `323`; drift vector only `313`, `1463 B`), holding
// `{ yaw, pitch }` in a `point2f angles` struct restores retail's exact `sub esp, 0x30` frame (`[esp+0x14]` pitch
// slot and `pop edi/esi/ebp` at `fcos`, matching all 36 wander-tail + else-exit instructions op-for-op with only
// `angles.x` at `+0x10` vs `+0x40`) and reaches `306` (`+0x51`, `1474 B`, `al=199`, `mk=117`, `0xf8eb0` 1027; with
// `double cosine_pitch` `306`, `mk=99`; without drift vector `304`, `1472 B`, `al=207`; + `vector3d_from_points3d`
// `337`, `1467 B`, `mk=105`). NOT kept: requires `>> 16` at both uses and raises `0xf8eb0` (`1013 -> 1027`). With
// wander-top `salt` instead of `>> 16` at both uses: `drift_vec` alone `331` (`1463 B`, `+0x51`), `double cosine_pitch`
// `344`, both vectors `346` (`+0x51`, `mk=110`; with `salt2` `345`, `mk=108`; + `vector3d_from_points3d` `333`; +
// `distance3d` `346`; + `axis_rotation.h` `343`), + lead re-read `390` (with target local `390`, with `angles` `381`,
// `0xf8eb0` 1013). On clean `HEAD` (entry `salt`, single exit): `double cosine_pitch` + wander vector `365`; `normalize3d`
// + both vectors `348` (`mk=143`; + lead re-read `350`; + `angles` `350`, `fr=0x34`).
// M3 lane 8 r264 (fast with 0xf86f0 MATCH, 0xf8eb0 1013; control 348): the salt typed `word` 360 (1470 B); computed after
// the two lookups 347 (one point, a declaration moved later); from `(dword)projectile_index >> 16` 371 (1479 B); the final
// copy written component by component 387 (1492 B); the lead update as `lead * target_velocity.i` 348 (same code). Retail
// reads the index again from its stack home for the wander arm's salt (`mov eax, [esp + 0x40]; sar eax, 0x10`). Body
// unchanged.
// M3 lane 6 r274 (fast screen with 0xf8eb0 1013, 0xfaa60 1146, 0xfa580, 0xfbd40, 0xf86f0 and 0xf8db0 MATCH; control
// 348 at 1467 B, aligned rows 209). Combinations of the forms kept without a match (main's entry salt): the header's
// normalize3d in place of the file's normaliser 344 (1454 B, -4); with the output written in each arm (point setters
// on aim_point, the copy in a final else) 358 (1464 B, aligned 196); with the lead field read at each use 357; all
// three 344 at retail's 1463 B (aligned 198, the index still in EAX and the salt in ESI from the entry); the arms'
// output and the lead field without normalize3d 387; normalize3d, the arms' output and vector3d_from_points3d for the
// target vector 374. On the match-only salt placement (named just ahead of the wander clock) with normalize3d and the
// arms' output 345 (the index then goes to EBX through a copy and the output to EBP: retail's convention needs the
// salt as the wander arm's first statement, r165's 332 lead), with the lead field as well 367. 0xf8eb0 1013 in every
// form. Body unchanged.
// M3 lane GA r59 (56 fast trials across 6 batches + 1 plain check of all 34 projectiles.cpp functions; all 28 matched
// peers MATCH, 0xfaa60 1146, control 348 at 1467/1463 B, +0x4, fr 0x30, al 339, mk 119, 0xf8eb0 1013; body unchanged):
// existing `include/vector_angles.h` `direction_from_angles` and `include/axis_rotation.h` `function_x84d9e8` match
// retail's wander and drift math op-for-op. Keeping entry `salt` (0xf8eb0 1013): `direction_from_angles` alone 365
// (mk 109), + `vector3f_add_scaled` 370 (mk 105); `cross3f` drift + `rotated` 345 (exact 1463/1463 B, -3); + `normalize3d`
// 350, + `direction_from_angles` 337 (1464 B, mk 103, not kept: hand-writes `function_x84d9e8`), + 3-exit 361; all 4
// existing headers (`normalize3d`, `cross3f`, `function_x84d9e8`, `direction_from_angles`) 342 (1465 B, mk 80, -6 under
// keep bar; with `sine`/`cosine` locals 368/384; + `vector3f_add_scaled` and folded `angle` 359, + in-place `PIN` 368,
// + 3-exit 384, + lead re-read 351); single-exit `k,j,i` norm 372; 3-exit component stores 382. Match-only leads
// (0xf8eb0 1013 -> 1027 while fixing 0xf8eb0's call site to retail's `push / lea ebx / call`, not kept per 11-16
// re-read ruling): all 4 headers + `vector3f_add_scaled` + folded `angle` + 3-exit + lead re-read + `(projectile_index
// >> 16)` at both uses 306 plain-confirmed (1475 B, +0x51, fr 0x30, al 202, mk 67; without `add_scaled`/fold 320, +
// in-place `PIN` 316 mk 65; wander-top `salt` with `lead_factor` 336 al 206 mk 69, with lead re-read 381 fr 0x28);
// `direction_from_angles` + `cross3f` + `function_x84d9e8` + single-exit `k,j,i` norm 305/308 (mk 60, + in-place `PIN`
// 318 mk 58); with `point2f angles` + `rotated` 296 (1467 B, +0x51, fr 0x30, al 199, mk 63; + in-place `PIN` 315/324,
// al 181, mk 56-57).
// M3 lane GB r58 (55 fast trials across 5 batches; matched peers 0xf8db0/0xfa580/0xfbd40/0xf86f0/0x146320/0x146630/
// 0x170d70/0x130f60 all MATCH, 0xfaa60 1146, control 348 at 1467/1463 B, +0x4, fr 0x30, 0xf8eb0 1013; body unchanged):
// Match-only leads with `(projectile_index >> 16)` at both wander uses (0xf8eb0 1013 -> 1027 while matching its call site,
// not kept per 11-16 re-read ruling): adding `vector3d_from_points3d` + `normalize3d` + `magnitude3d` + in-place lead
// clamp + two-step `lead = factor * target_speed; lead *= time;` + `cross3f` + in-place `rotate_vector_146320` (or
// `rotate_direction`) + `PIN` drift amount + `vector3f_add_scaled` + `direction_from_angles` + 3-exit reaches 238 at
// 1473/1463 B, fr 0x30, first diff +0x20d (first 137 insns / 525 B through entry, normalize3d, magnitude3d, lead, and
// drift guard byte-exact, drift time/angle/amount byte-exact, wander range/amount/tail exact modulo `[esp+0x10]`/`[esp+0x14]`
// swap; `rotate_vector_146320` alone 240 at +0x185, with `game_time_get_seconds` 248, `named_sc` 353, `cross3f_staged` 240,
// `gt` local 240, `PIN` lead 287 at +0xf4, `axis_rotation.h` `function_x84d9e8` 240 at +0x185 / 287 at +0xf4 with `PIN`
// lead); `rotate_vector_170d70` on that base drops to 1468/1463 B (272, fr 0x2c, exact 71/71 zero-spill drift rotation
// insns; with `fog_direction_from_angles` 324-339 at fr 0x30 recovering retail `pitch` at `[esp+0x14]` and `fcos` before
// `pop edi`; + `up = g_4687b0` 299 at 1456 B / 319 at 1468 B). Also tested: `distance3d` (both arg orders) 342/369,
// `from_pts` + `mag3d` + `dist3d` 297, in-place `axis` on `axis_rotation.h` 316, `lead` `vector3f_add_scaled` 342/376,
// inline `11d180`/expr/head rotation 360-368, `head_inline` cross 341-368, `wander_top`/`wander_late` `salt` 398-411,
// entry `salt` with all helpers 383-404 (0xf8eb0 1013).
// M3 lane 1 r202 (fast and plain; control 348, 0xf8eb0 1013 and 0xfaa60 1146 unchanged, the file's 28 matched peers
// MATCH): KEPT 344 (1454 B): the target direction normalized by the header's normalize3d in place of the file's own
// normaliser (same behaviour, -4), and the drift axis as the existing cross3f of the up vector and that direction in
// place of its body written out (same code). On that: the drift turn through the axis-rotation header's helper 361;
// with the wander direction through direction_from_angles as well 359 (1470 B), without normalize3d 379; the wander
// direction alone 343 (1470 B, -1); magnitude3d for the projectile speed or the wander range, the wander offset
// through vector3d_from_points3d 344 each (same code).
// M3 lane 6 r284 (on the 348 body, before lane 1 r202's form above landed; fast screens with 0xf8eb0 1013 and 0xf86f0
// MATCH). Retail's convention: the index on the stack (read at entry and again in the wander arm), the aim point in EBX
// (no save; the drift and wander arms store through it and return, the plain path copies the local point). Forms: the
// salt as the wander arm's first statement 366 (1472 B; the index then ranks 22 and takes EBP); the output written in
// each arm (re-measured) 377; both 332 (1468 B, the entry retail's through the 0xf86f0 call, first difference +0x4f;
// 0xf8eb0 1013 -> 1027 at 4699 B, its call then pushes the index and passes the point in EBX): a lead, match-only (a
// declaration moved into a branch); that with normalize3d 336 (1455 B, +0x51: the normalizer has retail's shape, but
// retail carries j and k in XMM registers from before the test); with the lead field read at each use as retail as well
// 367 (1472 B), without normalize3d 380: the convention turns back because the target pointer then ranks 29 above the
// aim pointer's 28 (the lead block's definition read makes it a block where the aim pointer is live with one
// candidate); on that, the salt named just ahead of the wander clock 367, the wander offset through
// vector3d_from_points3d 367. Body unchanged.
// The 0x30 frame agrees. The output still comes from the stack and the index from EAX.
// Typed point offset on the lead 344, turn 359, wander 343. Writing both active offsets
// directly 381, one common direction and amount 359 (retail length, 0x34 frame), plain-point
// exit before offset selection 383. Wrapped yaw from pitch 353, pitch from yaw 342 (two-point
// gain, not kept). Reusing the line-of-sight vector for the wander output 367.
// M3 lane GA r64 (26 fast trials with 0xf8eb0 982 and matched peers 0xf86f0/0xf8db0/0xfa580/0xfbd40/0x146320/0x170d70/0x130f60/0x1ecf50
// MATCH; control 344 at 1454/1463 B, +0x4; body unchanged): on the match-only 3-exit `(projectile_index >> 16)` + `vector3d_from_points3d`
// + `normalize3d` + `magnitude3d` + in-place lead clamp + two-step `lead *= time` + `rotate_vector_146320` + `vector3f_add_scaled` base
// (243 without `up` local, 238 at 1472 B / +0x20d with `up = g_4687b0` and `direction_from_angles`; same 238 with `point_offset_along_vector`,
// `pitch` rename 243, hand-written `a*b` cross 357): swapping `cross3f` to `cross3f_staged` drops the lead to 229 (1471/1463 B, +0x20d);
// swapping `direction_from_angles` to `fog_direction_from_angles` with `up = g_4687b0` eliminates the drift rotation spill and recovers
// retail's 71/71 rotation registers (`xmm1/2/4/5/6/7`), `pitch` at `[esp+0x14]`, and `fcos` ahead of `pop edi` at 1468 B (335, +0x6f;
// `time_a` and `angles.yaw` still trade `[esp+0x40]`/`[esp+0x10]`, unchanged by `angles` first, `ticks` local, `{ yaw, pitch }` locals,
// or lexical rename; without `up` 343 at 1475 B; with `vector3d_from_points3d` wander offset 278 at 1476 B; with `rotate_vector_170d70`,
// `rotate_direction`, or `function_x84d9e8` 368-376 at 1486-1493 B), and with `cross3f_staged` reaches 1464/1463 B (329, +0x6f; same with
// `point_offset_along_vector` or `ticks` local). Clean single-exit entry-`salt` form with all helpers (`fog_direction_from_angles`) 337
// (1469 B, frame 0x38, 0xf8eb0 982; not kept: -7 and larger frame).
// M3 lane GA r68 (18 fast trials across b1/b2 on 344 with 0xf8eb0 and 8 matched peers all MATCH, no caveat; body unchanged):
// on the match-only 3-exit `(projectile_index >> 16)` lead, in-place wander `amount` clamp (`amount = (range - 2.0f) * 0.1f; if/else if`)
// matches retail's entire wander clamp byte-for-byte and with `fog_direction_from_angles` + `rotate_vector_170d70`/`146320` +
// `cross_product_170c00` drops to 299 (1456/1463 B, fr 0x30, +0x6f, al 125, mk 32, 0xf8eb0 1025; with `PIN` wander amount 306,
// 1450 B, mk 33; with `distance3d(&arg_0e6828, center)` 277 at 1454 B, al 145, mk 52, same with `cross3f_staged` or `function_x84d9e8`;
// with `normalize_inline` 326, mk 41). With scalar `direction_from_angles`: `cross3f` + `PIN` wander hits exact 1463/1463 B
// (312, +0x61, mk 69; `yaw` takes retail's `[esp+0x40]`); + `distance3d` 317; + in-place wander & `cross_product_170c00` with
// `rotate_vector_170d70`/`146320`/`function_x84d9e8` or inline `time_b` 319 each (1468 B, mk 67); inline `direction_from_angles`
// args eliminate drift spill (`mk 42`, `1456 B`, `fr 0x2c`, evaluates `pitch` before `yaw` right-to-left; with `rotate_vector_146320`
// 324 at `fr 0x30`); `normalize_inline` 340; wander-scoped `salt` keeps `0xf8eb0 982` at 369/358 (`+0x4`/`+0x2`).
// M3 lane 8 r277 (fast screens with 0xf8eb0 982 and 0xf86f0, 0xf8db0, 0xfa580, 0xfbd40 MATCH; plain-confirmed). KEPT
// 344 -> 332 (1463 B, retail's length): the wander amount clamped in place (`amount = (range - 2.0f) * 0.1f;` then
// `amount = PIN(amount, 0.0f, 0.8f);`): retail stores the unbounded product to the amount's home before its two bound
// tests (`mulss; comiss; movss [amount]; ja`), where the drift amount's clamp is the plain PIN shape (no early store).
// Same in-place spelling elsewhere: the lead 344, the lead time 344 (same code as the plain PIN), the drift amount 373
// (1446 B), all four 373. On the 332 body: the drift axis through cross3f_staged 332 (same code); normalize_inline for
// the target direction 364 (1473 B), with cross3f_staged 364; the wander direction through direction_from_angles 345
// (1476 B); the salt named just ahead of the wander clock 353, with the output written in each arm 358 (1473 B); the
// output written in each arm alone 363 (1470 B); the salt as the wander arm's first statement 332 (1465 B). Lead
// (match-only, a declaration moved into a branch): that salt with the output written in each arm 331 at 1463 B with
// retail's convention (index on the stack, aim point in EBX; first difference +0x51, aligned rows 171 against the
// kept body's 260; 0xf8eb0 1025 at 4694 B while its call moves to retail's). Left on the lead: retail loads the
// target direction's j and k into XMM registers before the length test, so every later XMM number is one higher.
// M3 lane 8 r278 (fast screens with 0xf8eb0 982 and 0xf86f0, 0xf8db0, 0xfa580, 0xfbd40 MATCH; control 332). Retail
// reads the lead factor from the definition again for the product (no spill) and computes the drift arm's direction
// whole (both sines spilled) before adding it times the amount to the target, reading the salt only after the amount
// clamp. Forms: the lead factor read from the definition at both uses 351 (1456 B; the spill goes, aligned 259); the
// drift direction through direction_from_angles plus point_offset_along_vector 345 (1476 B, the same code as the
// direction helper alone); both 354 (1472 B); on the match-only lead (salt read after the clamp, output written in
// each arm) with the two helpers 377 (1489 B), with the lead factor at both uses too 392 (1492 B). Body unchanged.
// M3 lane 14 r202 (fast screens with 0xf8eb0 982, 0xf86f0 and 0xfa580 MATCH; control 332). The file's projectile_normalize
// for the target direction 364 (1473 B); with the direction through vector3d_from_points3d as well 367 (1474 B). On the
// match-only lead (salt as the wander arm's first statement, output written in each arm), re-measured 331 (1463 B,
// +0x51, 0xf8eb0 1025): with vector3d_from_points3d 319 at 1463 B (the length's squares then summed i, j, k where retail
// and main sum k, j, i, and retail still loads j and k into XMM registers at their x87 stores); with projectile_normalize
// 355 (1474 B); with both 356 (1475 B); with vector3d_from_points3d and the wander offset through direction_from_angles
// and point_offset_along_vector 336 (1478 B). Body unchanged.
// M3 lane 8 r281 (fast screens with 0xf8eb0 982 and 0xf86f0 MATCH; control 332). The direction declared ahead of the
// target point 332; both declared at the top, ahead of the salt 332; the center pointer const 332; the definition
// pointer const 332; the direction built with a braced initialiser after the target call 332 (the same code each).
// Allocator reading: of the direction's XMM candidates ours colours two (i and j, priority 44 each, live after the
// normalisation) and leaves the third uncoloured (weighted cost <= 0) while the early zero takes XMM3; retail gives k
// XMM1, j XMM2, i XMM3 and the zero XMM4, with j and k live from their x87 stores. Body unchanged.
// M3 lane 14 r204 (fast screens with 0x146630 MATCH; control 332). Kept: the drift time through the existing
// game_time_get_seconds (0x146630) in place of its body written out here, 332 (the same code). Tried: the target
// distance through distance3d 343; the wobble through rotate_direction 356, with the sine and cosine named 348; the
// lead step through point_offset_along_vector 332; the cross product through cross3f_staged 332.
// On the match-only lead (salt read in the wander arm, the aim point written in each arm; 331, first +0x4f) the getter
// gives 331; a forced-ranking search over 40 allocation choices found no match, the search's best 319 (one XMM
// candidate ranked last in its pass), first difference still +0x4f.
// M3 lane GA r82 (24 untried fast trials across 3 batches with 0xf8eb0, 0xf86f0, 0xfa580, 0x146630, 0x30bf0, 0xba1d0
// and 0x17c900; all 6 matched peers MATCH, control 332 at 1463/1463 B, +0x4, 0xf8eb0 982; body unchanged): on 332,
// `rotate_vector_170d70` / `function_x84d9e8` + `point_offset_along_vector` 360 each (1467 B, fr 0x34), + `direction_from_angles`
// 376 (1483 B), two-step `lead` + `vector3f_add_scaled` 355 (1463 B), direct `projectile->position` (no `center`) 332,
// `direction_from_angles` + `vector3f_add_scaled` on wander only 345 (1476 B). Match-pursuit 3-exit `(projectile_index >> 16)`
// leads (all raise 0xf8eb0 982 -> 1025, not kept): `vector3d_from_points3d` + `normalize3d` + in-place lead clamps +
// two-step `lead` + `cross3f`/`cross3f_staged` + `rotate_vector_170d70`/`function_x84d9e8` + `vector3f_add_scaled`/
// `point_offset_along_vector` + in-place wander `PIN` + `direction_from_angles` 232 (1466/1463 B, fr 0x30, +0x20d:
// first 137 insns byte-exact, only 1 extra spill in rotation swapping wander `[esp+0x10]`/`[esp+0x14]`; wander-top
// `salt` 317 at 1479 B); textbook cross + `vector3f rotated` + `vector3f_add_scaled`/`point_offset_along_vector` 225
// at exact 1463/1463 B (fr 0x2c, zero-spill 71/71 drift rotation and 116/116 wander/else op-for-op; `vector3f_scale`+
// `vector3f_add` 231; `cross3f` 244 at 1465 B; `i,j,k` dot 308; direct `real_point3d_set`/in-place/`cross_jk` 316-325;
// textbook cross + `rotate_vector_170d70` 341 at 1474 B). Body unchanged.
// M3 lane 13 r208 (fast screens with 0xf8eb0 982 and 0xf86f0, 0xf8db0, 0xfa580, 0xfbd40, 0x146630, 0x30bf0 MATCH;
// control 332, aligned rows 260; body unchanged). Lane GA r82's two match-only leads re-measured: the helper lead 232
// (1466 B, first difference +0x20d, aligned 93, 0xf8eb0 1025) and the written-out cross and rotation 225 (1463 B,
// frame 0x2c against retail's 0x30, aligned 181). Retail's drift arm read row by row: the axis is up x direction with
// the products led by to.k * up.j, up.k * to.j, up.k * to.i, to.k * up.i, up.i * to.j, to.i * up.j (a k component leads
// over i and j, an i component over j, whichever vector it belongs to); the turn is rotate_vector_170d70's arithmetic
// (dot summed k, j, i with the j product computed first, each row direction * projection + axis * cosine - cross *
// sine), all six inputs in XMM registers, sine and cosine left in memory until a register frees, no spill; the three
// rows are scaled by the amount and added to the target point straight into the aim point. Operand-rank reading on the
// helper lead: the direction's components are numbered temporaries (weights 0x1980, 0x1a80, 0x1ac0 for i, j, k) and
// the three up loads share the lowest leaf weight (8), so every product leads with the direction; through the global
// with no up local the up loads weigh 0xc008, 8, 0x4008 for j, k, i (j and i lead), with a pointer local for the
// direction 0x4008, 8, 8 (j leads). Retail's rows need up.k above the direction's i and j, up.j below its i and k, and
// up.i between its j and k: a load-numbering state that moves with every added symbol, not a spelling of the cross.
// Forms on the helper lead (all match-only, 0xf8eb0 1025, none a match): cross3f through the global 246 (1479 B); the
// cross written out with the up local 341 (1474 B, frame 0x2c), through the global at each use 357 (1482 B), from
// three named up components 346 (1474 B); cross3f_staged 232 (the same code); a pointer local for the direction
// passed to cross3f 216 (1471 B, aligned 94), with cross3f_staged 216, passed to the rotation as well 216, declared
// at the top and used by the normaliser too 355 (1485 B, +0x42), without the up local 246 (1481 B), with a pointer
// local for the axis as well 214 (1469 B, aligned 92), declared ahead of the up pointer 238 (1476 B, aligned 87).
// Diagnostic only: K unused initialised locals at the top of the lead give 239 (1474 B, aligned 89) for K = 1..7 and
// 230 (1464 B, aligned 84) for K = 8, never retail's cross rows. Left on the lead: the cross products' leading
// operands, the rotation's register homes (retail holds to.j in a register, ours reads it from the frame and spills
// one product), and the wander arm's two scalar homes.
// M3 lane 4 r316 (fast screens with 0xf86f0 MATCH and 0xf8eb0 982; control 332, aligned 115): the target velocity
// declared at the top beside the direction 332 (same code); the lead time pinned ahead of the target-speed call 372
// (1480 B); the drift arm's sine and cosine taken ahead of the amount and the dot 355 (aligned 140); the wander arm's
// two clocks from one named game time 332 (same code); the drift arm's distance test as `!(distance <= 0.0001f)` 332
// (aligned 118). Body unchanged.
// M3 lane 4 r318 (fast screens with 0xf8eb0 982 and 0xf86f0 MATCH; control 332). All leads below write the salt as
// `(projectile_index >> 16)` at both uses and the aim point in each of three exits (retail's convention: index on the
// stack, aim point in EBX), so 0xf8eb0 goes 982 -> 1025 (4694 B) and none is kept without a match. The three exits with
// the shift at both uses 333; with the lead field read at each use 309 (frame 0x2c); with the wander direction through
// direction_from_angles and point_offset_along_vector into the aim point 327; lane GA r82's helper lead rebuilt on it
// (vector3d_from_points3d, normalize3d, cross3f with the up pointer, rotate_vector_170d70, point_offset_along_vector into
// the aim point in both arms) 174 at 1463 B. On that: the drift amount pinned in one statement 274 (1470 B, the drift
// clamp then branches as retail); pitch started at pi and the noise subtracted 274 (same code); pitch read through its
// address 348; yaw and pitch gathered in a point2f handed by pointer to a direction helper local to the file 337 (frame
// 0x30: pitch gets retail's own slot); the pair holding the two clock phases first, yaw computed into a scalar, pitch
// written over the second phase and yaw stored last 337 (every wander slot retail's); with the lead time kept in the
// speed variable and the game time named 338 (the whole wander arm retail's, the normaliser's sum of squares reordered);
// the pair typed as a yaw/pitch record 338; the pair's angles handed by value to direction_from_angles 235 (1470 B,
// first +0x20d); the pair by value to the file's helper 372; LEAD: that by-value form with the drift amount pinned in
// place (two statements) 106 at retail's 1463 B and frame 0x30, first difference +0x20d. On the 106 lead: the up vector
// copied by value 291 (frame 0x34); read through the global at the cross 109; the direction handed to cross3f through a
// pointer local 225 (five of the six cross products then lead as retail; to.k * up.i still loads up.i first), declared
// ahead of the up pointer 106 (same code as the lead); the pair by pointer with the in-place drift pin 223. Operand-rank
// reading: retail needs to.k > up.i > to.j, but the up loads rank by the up pointer's symbol number (multiples of 0x2000
// plus a component phase) while the direction's three components are temporaries a few numbers apart, so no up load
// lands between them. Left on the 106 lead: that product, the drift clamp's branch layout, the rotation's register homes
// and the wander's fcos/pop order (retail's with the pair handed by pointer). Body unchanged.
// M3 lane 1 r224 (H2M_FAST with 0xf8eb0; control 332 at 1463 B, +0x4, 0xf8eb0 982). Retail's caller pushes only the
// index and sets the aim point with `lea ebx` (this body saves EBP/ESI/EDI only). Forms: the output written in each of
// the three exits (two point setters on aim_point, the plain copy in an else) with the salt written at both uses 333
// (retail's convention, first difference +0x51; 0xf8eb0 1025 at 4694 B); the three exits with the salt named at the top
// of the wander arm 358 (1473 B); the drift clock's time local dropped 332 (same code); the lead adds through the
// existing point_offset_along_vector 332 (same code here, but other functions of the reduced image move); the drift
// axis's up pointer dropped (the global passed to cross3f) 332 (same code). Body unchanged.
// M3 lane GC r38 (28 compiled untried fast trials across 2 batches with 0xf8eb0 and 8 matched peers MATCH throughout;
// control 332 at 1463/1463 B, +0x4, 0xf8eb0 982; body unchanged): clean 332-base trials (`0xf8eb0 982`): pair direction
// helper + `point_offset_along_vector` `347` (`fr=0x34`), `rotate_vector_170d70` + in-place drift `PIN` `341` (`fr=0x34`),
// direct `lead_factor` + `speed = PIN(distance / speed, ...)` `333`, `vector3d_from_points3d` wander offset `332` (same
// code). On the match-pursuit 3-exit `(projectile_index >> 16)` lead (`0xf8eb0 1025`, match-only): combining two-step
// in-place `speed` and `lead` `PIN`s, `distance = PIN(distance * 0.05f, 0.0f, 2.0f)` (or 1-stmt `amount`), `cross3f`,
// `rotate_vector_170d70`, named `sine`/`cosine`, and pointer-passed `point2f` direction helper hits a new record **`mk=12,
// al=56`** (`239`, `1475 B, +0x20d, fr=0x30`, 369/366 insns: entry+norm+lead `R[0..136]`, drift clock+clamp `R[153..179]`,
// and all 117 wander+else insns `R[249..365]` byte-exact; only `cross3f` operand rank +2 insns and rotation preload order
// +1 insn remain); 1-stmt `lead` hits **`mk=11`** (`252`, `1468 B, +0x154`, same `252` with `cross3f_staged`, `rot_vfirst_kji`/
// `ijk`, 1-stmt `amount`, `vector3f_add_scaled`, `const` ptrs, or by-value `direction_from_angles` `mk=13`; `g_4687b0`
// direct `257`, `mk=16`; `rot_vfirst_out` `257`, `mk=35`; inline `to_target` `328`, `fr=0x2c`; retail-order inline cross
// `329`, `+0x51`); 1-stmt `speed` `280..290` (`mk=14` with `distance = PIN` + pointer helper, `279` inline `sin/cos`,
// `280` `if/else if` drift clamp or `function_x84d9e8`). Body unchanged at 332.
// M3 lane 13 r224 (H2M_FAST with 0xf86f0, 0xf8db0, 0xfa580 and 0xfbd40 MATCH and 0xf8eb0 982 each run; control 332 at
// 1463 B, first difference +0x4). The projectile speed taken ahead of the lead test and both tests joined in one
// `&&` 349 (1463 B); the wander amount starting at zero with the last else dropped 356 (1466 B); the drift cosine
// taken ahead of the sine 331 (1463 B; a statement order, under the bar); the wander's pitch cosine leading the yaw
// terms in the first two components 332 (1463 B); the wander's second clock (salt times 7) computed ahead of the
// first 330 (1463 B; a statement order, under the bar). Body unchanged.
// M3 lane 8 r308 (H2M_FAST with 0xf8eb0 982 and 0xf86f0 MATCH; control 332 at 1463 B, +0x4). The target direction
// through function_30bf0 464 (1363 B: called, not expanded); the drift axis through the header normalize3d 369
// (1452 B); the target velocity through it 386 (1435 B). Round 277's lead (the salt as the wander arm's first
// statement, the output written in each arm) re-measured 331 (+0x51, retail's convention, 0xf8eb0 1025): what differs
// first is retail loading the direction's j and k into XMM2/XMM1 at their x87 stores (its zero in XMM4) and ours
// spilling the lead factor where retail reads the definition again; on it, the lead factor read from the definition
// at both uses 375 (1478 B, the convention lost again at +0x2, 0xf8eb0 1019). Body unchanged.
// @retail 0xf87f0
void function_f87f0(long projectile_index, point3f *aim_point)
{
// Round 668: lookup index address read with point copy/setter/memcpy 351/374/351;
// drift salt address read with point copy/setter/memcpy 366/389/366, direct turn
// exit 364, direct turn and drift exits 332. NOT kept: the 332 form recovers
// entry through +0x4f but reads its own parameter through its address and is nonexact.
// Original frame 0x30 and index/output transport difference remain.
	long salt = projectile_index >> 16;
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	point3f *center = (point3f *)((byte *)projectile + 0x30);
	point3f arg_0e6828;
	vector3f to_target;

	function_f86f0(&projectile->target, &arg_0e6828);
	to_target.i = arg_0e6828.x - center->x;
	to_target.j = arg_0e6828.y - center->y;
	to_target.k = arg_0e6828.z - center->z;

	real distance = normalize3d(&to_target);
	real lead_factor = *(real *)((byte *)definition + 0x198);

	if (lead_factor > 0.0f)
	{
		real speed = (real)sqrt(length_sq3f(&projectile->linear_velocity));

		if (speed > 0.0001f)
		{
			vector3f target_velocity;

			function_ba1d0(projectile->target.object_index, &target_velocity, NULL);

			real target_speed = function_30bf0(&target_velocity);
			real time = PIN(distance / speed, 0.0f, 2.0f);
			real lead = PIN(lead_factor * target_speed * time, 0.0f, 2.0f);

			arg_0e6828.x += target_velocity.i * lead;
			arg_0e6828.y += target_velocity.j * lead;
			arg_0e6828.z += target_velocity.k * lead;
		}
	}

	if (TEST_FIELD_BIT(definition->flag_bits.unknown9) && distance > 0.0001f)
	{
		vector3f const *up = g_4687b0;
		vector3f axis;

		cross3f(up, &to_target, &axis);
		function_30bf0(&axis);

		real time = game_time_get_seconds();
		real angle = time * 6.5f;
		real amount = PIN(distance * 0.05f, 0.0f, 2.0f);
		real dot = axis.k * to_target.k + axis.j * to_target.j + axis.i * to_target.i;
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);
		real along = dot * (1.0f - cosine);

		real_point3d_set(&arg_0e6828, (to_target.i * along + axis.i * cosine - (axis.j * to_target.k - axis.k * to_target.j) * sine) * amount + arg_0e6828.x,
			(to_target.j * along + axis.j * cosine - (axis.k * to_target.i - to_target.k * axis.i) * sine) * amount + arg_0e6828.y,
			(to_target.k * along + axis.k * cosine - (to_target.j * axis.i - axis.j * to_target.i) * sine) * amount + arg_0e6828.z);
	}
	else if (!TEST_FIELD_BIT(definition->flag_bits.unknown7))
	{
		vector3f offset;

		offset.i = center->x - arg_0e6828.x;
		offset.j = center->y - arg_0e6828.y;
		offset.k = center->z - arg_0e6828.z;

		real range = (real)sqrt(length_sq3f(&offset));
		real amount;

		if (range > 10.0f)
			amount = 0.8f;
		else if (range > 2.0f)
		{
			amount = (range - 2.0f) * 0.1f;
			amount = PIN(amount, 0.0f, 0.8f);
		}
		else
			amount = 0.0f;

		real time_a = (real)((g_510c54->game_time + salt * 3) & 0xffff) * g_510c54->rate;
		real time_b = (real)((g_510c54->game_time + salt * 7) & 0xffff) * g_510c54->rate;
		real yaw = function_17c900(10, time_b * (1.0f / 3.0f)) * 6.2831855f;
		real pitch = 3.1415927f - function_17c900(10, time_a * (1.0f / 3.0f)) * 1.5707964f;
		real cosine_pitch = (real)cos(pitch);

		real_point3d_set(&arg_0e6828, (real)cos(yaw) * cosine_pitch * amount + arg_0e6828.x,
			(real)sin(yaw) * cosine_pitch * amount + arg_0e6828.y,
			(real)sin(pitch) * amount + arg_0e6828.z);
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
// MiniMax I (11-11): no new form, no lower score (504): the flag word still goes through EAX where retail keeps it in EDI for the OR and the store, the flag test still comes before the definition lookup where retail makes it after, and the frame's slots are in another arrangement.
// MiniMax H (11-11): no new form, no lower score (504); the flag word still goes through EAX where retail keeps it in EDI for the OR and the store, the flag test comes before the definition lookup where retail makes it after, and the frame's slots are in another arrangement.
// MiniMax S (11-10): no new form, no lower score (504): the flag word still goes through EAX where retail keeps it in EDI for the OR and the store, the flag test comes before the definition lookup where retail makes it after, and the frame's slots are in another arrangement.
// MiniMax A (11-10): no new form, no lower score (504): the frame of 0x184 and the first lookup
// agree, but the header offset's stack home and the flag reload and store differ, and the
// 0xfcea0 index that retail loads as a word costs that callee 129 points if it is changed.
// MiniMax R (11-10): no new form, no lower score (504): the home of the parent and owner block, the probe's material term and the order of the two damage stores still differ; every declaration order of the Booleans, the parent and the probe measured the same code as the body above.
// MiniMax D (11-10): the parent index read from the projectile at each use instead of in a local (fast 519 -> 504, 2171 bytes);
// the flag word is still loaded once, so the parent lookup still reloads the table pointer and the tail stays one dword copy out.
// score 29 (was 40): Frame 0x184 and 2190/2190 B length agree (+0x37; all 44 checked peers/callees MATCH).
// Earlier 40 (was 255): Frame 0x184 and 2190/2190 B length agree (+0x37; 39 in --fast; all matched file/peer functions intact).
// Earlier 255 (was 360): Frame 0x184 agrees. The header offset and early flag read still use different homes.
// Round 1 of #1061: full statement walk against retail found no behaviour difference (every offset, constant, condition,
// callee and argument order agrees). Kept: `switch (mode) { case 2: case 4: ... }` for the a84e0 test (retail's movsx/sub/sub
// chain; also settles the damage tail, 535 -> 527), native flag bits for the +0x12c tests and stores (child stores stay two
// separate or/store pairs), the definition bit 3 as `flag_bits.unknown3`, `if (attached) |= 2 else |= 1`, the
// random-seed pointer in a local (retail loads 0x4e7408 once into esi), the probe index `dword` with a `probe` pointer
// (retail's edi += 0xc / esi += 0xc / cmp edi, 0xc; 527 -> 518/519), and the area-damage object lookup after d6660 (same score).
// Remaining: retail re-reads [ebp+0x12c] for the first set, each test and each set (ours reuses the loaded word, 5 sites), the
// parent +0x10a bit 2 is `mov al; shr al, 2; test al, 1` (ours test byte, 4), the centre scale loads each component and
// multiplies by the inverse (ours scales the inverse), material_index lives in a 16-bit slot shared with attached_parent (ours
// stores it as a dword), and the home of attached (0x18)/attached_parent (0x14), owner/point/block position (all 0x30) and up
// (0x54). Tried: declaration orders of the Booleans/parent/probe/material 527 (no change), owner and current in their own
// block (no change), `inverse * center.x` (no change), unsigned index without the pointer 518, a word bit view for +0x10a not
// tried (layout-only struct).
// Earlier: native definition bit 533; projectile/child flag bits 527; definition bit plus parent field reads 527;
// common exit 527; saved-position role name 527; distinct direct/area damage names 527;
// probe-table pointer loop 530; probe declarations reversed 527; all native flag tests/stores 533;
// unsigned table index 539; material declared at entry 527; parent/Boolean declarations first 527.
// Round 479: The existing parent-object bitfield gives the retail byte load, shift and test, 422 at 2171 bytes,
// kept after the plain check. The header offset home and first flag load/OR/store sequence still differ.
// Long/word header slot 507/522; shared pre-call pool and counting table 498; updated flag word 498;
// shared child/detachment point 497 (one point, below the gain threshold); saved-parent name 498;
// direct-victim branches 498.
// Dword bit setter at entry 435, child stores 360, entry and child 376, material 475.
// Entry and material 386, child and material 356, all setters 372, all with dword entry test 372.
// Child marks kept. The two separate OR and store pairs use retail's registers and the body reaches retail length.
// The entry reload, attached-state slots, and late material flag hold still differ.
// Header pool still takes EDI before the first flag test, and the header offset and flag write use other homes.
// Common datum entry 422; header accessor entry 422; entry table 422; common datum all lookups 422;
// header accessor all lookups 422; typed parent view 422; typed parent and scale fields 422; resolved header local 422.
// The 0x184 frame still spills the header offset at +0x30, and admission and mark share the flag load.
// The child-count tag snapshot and single definition receiver shorten the body to 2175 bytes. named
// point workspaces 360; named attachment and material slots 360; shared parent handle at admission 360;
// cached tag during child count 410; dword admission shift 360; nested definition gate 360; named parent
// and position fields 360; single definition receiver 410.
// M3 lane 7 r228 (fast, plain-confirmed at 255). Kept: the loop's centre accumulation through the existing
// vector3f_add((vector3f *)&center, (vector3f *)&point, (vector3f *)&center) 360 -> 272 (the centre scale becomes
// retail's load, multiply, store per component: the point's pieces take late ids and the inverse an early one); the
// projectile's own two flag sets (bit 12 at the entry, bit 9 at the material effect) through the existing bit_vector_set,
// as the child sets already are, 272 -> 255 (retail re-reads +0x12c before each OR; the entry is now retail's). Left: in
// the loop retail adds x and y centre-first and z point-first (ours point-first for all three); in the tail retail keeps
// the definition in EBX and the material index purely in memory (word loads and stores in the attached parent's cell),
// ours gives EBX to the material value (ranking 14 against the definition's tail piece 11; forcing the material below
// it, diagnostic, gives 202). Tried: the own flag tests through bit_vector_test (entry 406, all 400, with the child
// tests 400; with the sets 255, same code as the sets alone); the entry set alone 266 (2203 B), the material set alone
// 262; the centre scale through vector3f_scale (same code); the accumulation with the inputs swapped (same code), with the
// point declared at the block top (same code), through 0xb9dd0's returned pointer 319, with the point typed vector3f
// (same code). On 255: the probe length read at both uses 355; the probe length declared ahead of the material 241
// (2172 B, declaration order only, the material still takes EBX); the effect flags initialised at their first use 288;
// the inverse from the `maximum` local 433; the in-loop count test against `maximum` 469; the damage target as an
// if/else, the effect index as one conditional, the material test with the flag first, a function-scope material
// declaration and `long` effect flags (all the same code).
// M3 lane 3 r310 (fast screen with 0xa84e0, 0xfcea0, 0xfcbc0, 0x1697c0, 0xd7b80, 0xd6660 and 0xd6c80; control 255). The
// frame packer orders 4-byte cells by references per byte: retail's material/parent cell sits second and the
// definition's cell lower, because retail keeps the material index wholly in memory (word stores to its home, the
// NONE test against it there) and the definition in EBX through the tail. Ours ranks the material 14 in the first
// colouring pass, so it takes EBX before the definition's tail piece (11, a later pass) and is stored only for the
// 0xa84e0 call. LEAD (match-only form, not kept): 0xa84e0 reading its material pointer through the pointer
// parameter's own address (`short *const *` to it, read once) marks this function's material as captured: 237 at
// 2176 B (aligned rows 134 -> 102; material in memory, definition in EBX as retail; 0xa84e0 still MATCH). Left on it:
// the material copies as dwords where retail moves words, and the homes of the header offset, the centre and the
// probe vectors. Tried: the damage scale declared after the three bools 252 (declaration order only), with the lead
// 237; 0xa84e0 copying the material by memcpy 255; the material declared bare at the top 255, with the lead 237.
// M3 lane GA r18 (44 fast trials + plain/full check; baseline 255 -> 40 at 2190/2190 B, +0x37; 39 in --fast).
// Kept: material_index typed as existing c_type_47f957 (include/impacts.h; 255 -> 63 at 2190 B: material stays in its 16-bit
// memory home, definition stays in EBX), pre-if `maximum` snapshot dropped (63 -> 59), and detach-block child/pre-detach point
// unified into one `point3f point;` removing shadowed inner `position` (recovers all 15 retail frame slot offsets -> 40 full / 39 fast).
// HELD LEAD (not kept under shared-callee rule): typing function_1ca690's 3rd/4th parameters `short` (retail movsx in 0x1ca690
// and xor+mov16 at both callers) drops 0xfc330 40 -> 23 at retail's 2190/2190 B (0x1ca690 stays MATCH), but raises its other
// caller 0xf8eb0 1013 -> 1017 (4683/4682 B) via the 1-instruction-longer xor+mov16 call; held as a patch.
// Left: 0x1ca690 short arg (17 lines incl. epilogue alignment/jne), entry damage_scale store order (4), direct damage scale/flags
// order (2), collision.unknown24 init order (2), forward (+0x30) vs owner (+0x1c) slot swap (11), and loop vector3f_add x/y load
// order (4, point-first vs retail center-first). Not kept (order tweaks, with 0x1ca690 short): damage_scale after bools + data.scale
// before flags + collision.unknown24 before vector 15 (+0x1f5, 2190 B). Also tried on 15/36: lexical renames of owner/forward/center/point/position/up/vector 15/36;
// declaration orders of point/center, forward/position/up, owner/effect_index, vector/collision 15 each; no definition_bytes 15;
// shared child_index 202; no probe ptr 228; no seed local 395; plain += 198 (+ vector3f_scale 198); real_point3d_set 200; b9dd0
// inline in vector3f_add 289; axis loop 397; vector3f_scale for center/probe 15/15; vector3f_add_scaled(..., 1.0f) 15; point as
// vector3f 15; owner via ptr/agg/order 202/17/17; component-wise forward copy 206 (+ owner ptr 47).
// M3 lane GA r21 (19 compiled fast trials with 0xa84e0/0xfcea0/0xfcbc0/0x1697c0/0xd6660/0xd6c80/0x1ca690 MATCH; control 40 at 2190/2190 B, +0x37):
// typing s_collision_result_1697c0::unknown24 as c_type_47f957 (default ctor initializes NONE before vector) 38 (also drops 0xf8eb0 1013->987
// at 4701 B with projectile_index in EDI, but raises 0xfaa60 1146->1172; not kept), plus s_type_1e6529::material_index 38, plus s_projectile
// field 38, plus damage_scale/data.scale orders 32; inline/forceinline effect-owner helper at both owner sites 40/40; owner declared before
// position/forward/up 40; point3f_add_n 40; point3f_add_ref 40; center scale via real_point3d_set 40; center add via real_point3d_set 220;
// sound velocity before compressed_forward 58; bit_vector_test for all flag reads 40; data.position before data.origin 46; chained origin=position 46;
// unnested area_index 40. Diagnostics: 10-byte packed owner 40 (owner still at +0x1c); 1-store owner 191 (owner drops to +0x54 yet forward stays at +0x30
// with +0x1c unpaired); extra forward call 352 (forward moves to +0x2c, still not +0x1c). Body unchanged.
// M3 lane GB r21 (23 fast trials with 0xfcea0, 0xfcbc0, 0xa84e0, 0xd6660, 0xd6c80, 0x1697c0, 0x1ca690 all MATCH; control 40 at 2190/2190 B, +0x37; body unchanged):
// inline effect-owner helper 40, by-value owner helper 289 (2208 B); owner/position-forward-up/all locals at top scope 40/40/40/40 (36 with damage_scale after bools, 32 with all three store orders);
// point3f add helper / inline returning vector3f* / staged / diagnostic swapped x,y add 40/40/40/40 (MSVC canonicalizes all three components point-first regardless of operand order);
// center or center+point typed vector3f 40/40; owner typed s_damage_owner or 12-byte padded struct 40/40; owner field order 0/4/8 42; owner via local pointer 40;
// hoisted probe locals 40; area data.direction component-wise copy 67 (2200 B), memcpy 40, direction before position 56; sound compressed_forward before position 51.
// forward (+0x30) vs owner (+0x1c) slot pairing and point-first vector3f_add loads stay unchanged across all forms; 0x1ca690 short-arg fix remains held as a patch (raises 0xf8eb0).
// M3 lane 14 r161 (H2M_FAST). Reading: the 12-byte locals are packed in reference-count order (centre 16, position 11,
// point 8, forward 7, owner 5), each joining the newest slot it does not overlap, so forward takes the point's slot and
// owner the centre's; retail's pairing (forward with the centre, owner with the point) comes out when the centre
// accumulator and the forward vector are one function-scope variable. The add's x/y operand order follows the field
// symbols' numbering. On the 0x1ca690 short-parameter control (23) with the three store orders (15): owner declared
// ahead of `current` 15; owner at function scope 15; up declared ahead of forward 15; one point shared through a
// vector reference 201 (the probe's z product flips); one `vector3f forward` for the centre and the forward vector 4;
// that with the existing vector3f_scale for the centre scale 4, with the add's inputs as (point, forward) 4, both 2 (left:
// the y add loads the point first); on 2: the init through a non-const cast 2, the point declared after the init 2, the
// point at function scope 289, the inverse inside the scale call 2, the point typed as a vector 2, a const cast on the
// add's input 2. Without the parameter change the 2 form is 19, and without the store orders too 27. Held as a patch
// (needs the 0x1ca690 change; the shared variable holds two roles).
// M3 lane GA r26 (24 fast trials + plain check across 53 VAs, 44/44 MATCH, 237 verified targets, 0 differ): kept
// splitting two-role `point` into `child_position` (inside the loop `if`) and block-scoped `prior_position` around
// `function_b75a0`/`function_bc1d0` (matching `0xe7900`'s `{ point3f ...; function_bc1d0(...); }` idiom), dropping
// 40 -> 29 (2190/2190 B, +0x37): recovers retail's `forward` (+0x1c) / `owner` (+0x30) slot packing without variable
// reuse. Kept on the plain tree (no held patch): `damage_scale` after the bools, `data.scale` before `flags`, and the
// `collision.unknown24` init before `vector.k` (retail's three orders; 12 -> 4 at 2190/2190 B, +0x1f5). Left:
// `0x1ca690` short/word arg3 (17; raises `0xf8eb0` 1013 -> 1017 even for arg3 alone, held as a patch),
// the `vector3f_add` x/y operand order (4; both operand orders give the same code, and the z component already
// loads the point first). Also tried: split `point` without `{ ... }` around `prior_position` 59 (with
// uninit `prior_position` 59, swapped add 59, `vector3f_scale` 59, both 58, `child_position` at block top or before
// `b9dd0` 59, `center` assign 59, `projectile->position` 59, `damage_scale` order 55); on kept 29: `vector3f_scale`
// 29, `vector3f_add_scaled(..., 1.0f)` 29, both 27 (not kept: `1.0f` scale rewrite), `vector3f_scale` + swapped add 27
// (not kept: operand order; + `center` vec3 27, + inline inverse 27, + 3 store orders 19, held as a lead), `+=` +
// `vector3f_scale` 208 (gives center-first x/y/z but breaks center scale), plain add 210, `n[0..2]` `+=` 208, `b9a90`
// inside block 29, uninit `prior_position` inside block 29.
// M3 lane GA r29 (17 real + 2 diag fast trials with 7 matched peers MATCH; control 29 at 2190/2190 B, +0x37; body unchanged):
// dropping `definition_bytes` with typed `s_projectile_definition` fields 207 (+ typed `s_projectile` 207, + both scales 207,
// + late `child_position` 207, + swapped add 207, + `vector3f_scale` + swapped add 205 [fixes x, y stays child-first], + `center`
// vec3 207, + 3 store orders + scales 202, + swapped add 200); keeping `definition_bytes`: `vector3f_scale` on probe 29, typed
// `s_projectile` fields 29, typed `s_projectile *parent` 29, `vector3f child_position` + center scale 29, both `vector3f` + scale 29,
// late `child_position` + scale 29, `center` assign + scale + swapped add 27 (match-only operand order; x fixed, y stays child-first),
// `parent_index` local 505; diagnostic phase locals k=1,2 before `center` + scale 29/29. `0x1ca690` short arg remains held as a patch.
// M3 lane 5 r255 (fast screen with 0xf8eb0, 0x1ca690, 0xa84e0, 0xfcea0, 0xfcbc0, 0x1697c0, 0xd6660, 0xd6c80; plain-confirmed).
// Held, not kept: 0x1ca690's third and fourth parameters `short` (both retail callers load the 16-bit value with `xor ecx,
// ecx; mov cx, word` and push the dword, as for a 16-bit formal; 0x1ca690 stays matched) 29 -> 12; alone it raises the
// other caller 0xf8eb0 from 1013 to 1017, and 0xf8eb0's blend through the existing helpers (982) costs the matched
// 0x1c4590 and 0x24cf66 in a full check (see the 0xf8eb0 and 0xfaa60 notes). On the 12 form, left (all order forms,
// match-only): the damage scale stored after the three locals, data.scale before the flags OR and
// collision.unknown24 before vector.k, the three together 4 (only the centre add's x/y operand order left); unused locals
// 1..7 on that 4 inert; the centre scaled through vector3f_scale 4, that with the add's inputs as (child, centre) 2 (the
// y add still loads the child first: the centre members rank 526/521/532 and the child's 525/529/533 for x/y/z); on that 2:
// the centre typed vector3f 2, the child typed vector3f 2, the centre declared bare and assigned 2, the inverse inside the
// scale call 2, the two child scale clears as one chained assignment 2, the child position declared at the loop body's top 2.
// M3 lane 3 r320 (h2m fast). The 0x1ca690 short-parameter lead re-measured: 29 -> 12 (0x1ca690 MATCH; 0xf8eb0 1013 ->
// 1017 at 4683/4682 B: retail's 0xf8eb0 call has the same `xor ecx, ecx; mov cx, word` setup, and the four come from
// branch displacements moving by one byte), held as before; on it the three store orders 4, the centre scale through
// vector3f_scale with the add's inputs as (child, centre) 2. Rank reading on that 2: the add's first sorted leaf is the
// loaded operand; x (centre 0x141c0 over child 0x141a0) and z (child 0x142a0 over centre 0x14280) are retail's, but the
// centre's y carries an early first-read ordinal (0x14120) under the child's 0x14220, so y loads the child first; on
// the 4 form the centre's members rank as plain early locals (0x102c0/0x10300/0x10340), under every child member. Tried
// on the 2 lead: per-component `+=` accumulation 188 (with the per-component scale 188, with z as `child + centre`
// 188); the add (child, centre) with the per-component scale 4; a const source cast in the scale call 2; the centre
// typed vector3f throughout 2; the child position read through 0xb9dd0's returned pointer inside the add 288 (2197 B);
// the add (centre, child) with the scale helper 4.
// M3 lane 7 r240 (fast screen with 0x1ca690 and 0xf8eb0; on the held 0x1ca690 short-parameter base with the three
// store orders and the centre scale through vector3f_scale with the add's inputs as (child, centre), 2). Rank reading:
// the add's operands are field loads ranked by node number; x (centre 526 over child 525) and z (child 533 over centre
// 532) are retail's, but the centre's y carries 521 in every form measured (also with no initial copy at all), under
// the child's 529; at 530, its place in the add, all three would be retail's. Tried on that 2: unused locals at the
// top, 1 to 12, 2 each; the child-position call ahead of the flag sets and clears 64, between the flag sets and the
// clears 10; the inverse declared with the centre ahead of the loop 528 (2232 B); the centre copied by memcpy 2; the
// centre set through real_point3d_set from the origin's members 449 (2203 B); a short stuck count without the casts
// 199 (201 without the centre forms). Diagnostic: the centre zero-initialised 449.
// M3 lane 13 r170 (fast with 0x1ca690 and 0xf8eb0; control 29, 0xf8eb0 1013 at 4682/4682 B). Without the held 0x1ca690
// short-parameter change this body cannot match (its call setup and the early exit's branch target follow from it), so
// only natural forms were measured: the random seed read through the global at each use 395; the damage scale through
// the projectile's own field 29 (same code); the stuck count typed `short` with the casts dropped 29 (same code); the
// definition's count named for the inverse 29 (same code); the flag set ahead of the entry locals 40.
// M3 lane 8 r251 (fast screen with 0x1ca690, 0xf8eb0, 0xa84e0, 0xfcea0, 0xfcbc0, 0x1697c0, 0xd6660 and 0xd6c80;
// control 29, 0xf8eb0 1013 throughout): the collision's NONE store written right after its declaration, ahead of the
// probe vector, 27 (statement order only); the one-pass probe loop as a plain block 332 (2129 B: retail keeps the
// loop); its counter as `long` 290; the damage target as an if/else 29 and the probe through vector3f_scale 29 (same
// code each). Body unchanged; still BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 14 r174 (fast screen with 0x1ca690 and 0xf8eb0; the held 16-bit parameters give 12, 0xf8eb0 1017 at 4683 B).
// Rank reading on the 2 form (the three store orders, the centre scaled through vector3f_scale, the add's inputs as
// (child, centre)): the add operands sort by symbol number, x centre 0x22c over child 0x22b (retail's), y child 0x231
// over centre 0x230 (retail loads the centre first), z child 0x235 over centre 0x234 (retail's). On that 2 form: the
// centre declared bare in the outer block and assigned 2; the centre and the child both typed vector3f with no casts 2;
// the child position declared beside the centre ahead of the loop 2; the parent index and prior position through the
// projectile's typed fields 2; the definition's +0xe4/+0xe6 words as typed fields 2 (0xf8eb0 1017 throughout).
// M3 lane 7 r248 (fast screen with 0x1ca690 and 0xf8eb0; the held 16-bit parameters re-measured on today's main: 12 here,
// 0x1ca690 MATCH, 0xf8eb0 1017 at 4683 B; with the three store orders 4; with the centre scaled through vector3f_scale and
// the add's inputs as (child, centre) 2, the y add alone left). Rank reading on that 2 form: the six operand temporaries
// carry the same numbers in both sort passes, made in the order child x 0x14560, centre x 0x14580, three others, centre y
// 0x14600, child y 0x14620, two others, centre z 0x14680, child z 0x146a0; the higher number is the loaded operand, so x
// (centre) and z (child) are retail's and y needs the child's temporary made first, as x's is: retail treats x and y alike
// and z apart, this build x apart and y and z alike. Forms on the 2 base, the add written out in place of the helper call
// (not kept; each moves the frame, first +0x37): `centre = child + centre` per member 188; `+=` per member 188; `+=` for x
// and y with z as `child + centre` 188; `child + centre` for x and y with z as `centre + child` 186; `centre + child` per
// member 190. Still BLOCKED-BY 0x1ca690 (its held 16-bit parameters, which cost 0xf8eb0 four positional rows).
// M3 lane 15 r167 (fast screen with 0x1ca690, 0xf8eb0 and the six matched peers; control 29; the held 16-bit parameters
// re-measured 12, with the three store orders 4, with the centre scaled through vector3f_scale and the add's inputs as
// (child, centre) 2, 0xf8eb0 1017 throughout). Rank reading on that 2 form: the add and the scale share one number per
// (vector, member), centre 0xa2c/0xa30/0xa34 and child 0xa2b/0xa31/0xa35 for x/y/z, and the higher number is the loaded
// operand. Diagnostics (a private copy of the add with its statements reordered, not keepable): j, i, k 6 and k, i, j
// 9, the y add still loading the child first and the x add the centre in both, so the odd member is the one at offset 0
// (read as a plain leaf: its pair is numbered in argument order), not the first statement; the members reached through
// an address sum number the centre first whatever the argument order. Retail numbers x and y in argument order and
// only z centre-first. Forms on the 2 base: the centre's initial copy through vector casts 2 (same code); the child
// position declared ahead of the centre in the outer block 2 (same code); the add as a loop over the three components
// 399 (frame and registers move); on the store-order base, the scale as three compound products through a vector cast
// with the add (child, centre) 4 (x and y both load the child: the x pair follows the scale's operand spelling, the y
// pair does not). Body unchanged; still BLOCKED-BY 0x1ca690.
// M3 lane 5 r269 (fast screen with 0xf8eb0 and 0x1ca690; control 29). Re-measured: 0x1ca690's 16-bit third and fourth
// parameters 12 (0xf8eb0 1017 at 4683 B), with the three store orders and the centre scaled through vector3f_scale with
// the add's inputs as (child, centre) 2 (the y add loads the child first). On that 2 base: the centre scaled per member
// y, x, z 8 (the x add then loads the child too); the centre declared bare at the attached block's top and assigned 2
// (same code); the centre reached through a `vector3f &` bound to it for the add and the scale 2, now with x and y
// retail's and z loading the centre (every member of a reference-bound sum is loaded first, whatever the add's argument
// order: (sum, child) 2 too); that bound sum with the scale through the centre's own cast 199, with the per-member scale
// 201; the centre copied from the global through the bound reference 2 (z as before); the add on the casts with only
// the scale through the bound reference 199 (y as before). Retail needs x and y in argument
// order and z centre-first. Body unchanged; still BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 8 r263 (fast screen with 0x1ca690 and 0xf8eb0; control 29; the held 16-bit parameters with the three store
// orders, the centre scaled through vector3f_scale and the add's inputs as (child, centre) rebuilt 2, 0x1ca690 MATCH,
// 0xf8eb0 1017 at 4683 B). Rank reading on that 2 form: the add's leaves sort x 0x14580 over 0x14560, y 0x14620 over
// 0x14600, z 0x146a0 over 0x14680 (the higher one is loaded), so y needs the centre's leaf made before the child's, a
// change of creation order rather than a shift of the numbering. On that 2 base: the centre declared at the attached
// block's top ahead of the counting loop 478 (2204 B); the inner if/else arms swapped (the seed arm first) 31; one
// block-scope child index for both child loops 199; the stuck maximum named once as a `short` and used at all four
// sites 492 (2205 B); the second loop's child pointer declared beside the centre 2 (same code). Body unchanged; still
// BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 7 r258 (fast screen with 0x1ca690 and 0xf8eb0; control 29; the held 16-bit parameters with the three store
// orders, the centre scaled through vector3f_scale and the add's inputs as (child, centre) rebuilt 2, 0xf8eb0 1017 at
// 4683 B: its call's `movzx` becomes retail's two-byte-longer `xor` and 16-bit `mov`). On that 2 base: the centre and the
// child both bound by `vector3f &` for the add 4 (x and y then load the child; with the inputs as (centre, child) 4, the
// same code); only the child bound 201 (frame moves), with (centre, child) 201; the centre read through a
// `vector3f const &` and written through the cast 199; the child read through a `vector3f const &` 201. Body unchanged;
// still BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 1 r198 (fast screen with 0xf8eb0 and 0x1ca690; control 29). The held 16-bit parameters re-measured 12, 0xf8eb0
// 1017 at 4683 B; that rise is lockstep shift only (0xf8eb0 runs four instructions short of retail ahead of the call, and
// its aligned, register-masked rows stay 543 against 544 with the call setup now retail's `xor; mov cx`). On the held
// base with the three store orders and the centre scaled through vector3f_scale (2 with the add's inputs as (child,
// centre)): the add into a separate local copied back to the centre 436 (2220 B; all three adds load the centre, z
// wrong); the three sums as one comma expression, child + centre, 188 (frame moves; x and y retail's, z loads the
// centre); the add (child, centre) with no scale 507; with the per-member scale 4 (x and y load the child); the add
// (centre, child) with the scale helper 4; the scale's result spelled as the centre's first member 2 (same code); the
// scale through a pointer to the centre 199; the add's result through a `vector3f &` 199 (x and y retail's, z loads the
// centre); its centre input through a `vector3f const &` 199; vector3f_add_scaled(centre, child, 1.0f) 2 (same code).
// Reading: a sum into another destination numbers its operands in argument order; an in-place sum numbers the +4 and +8
// members destination first (their store address is formed before the loads), so only x follows the argument order.
// Retail needs x and y in argument order and z destination first, which no spelling of one in-place add gives. Body
// unchanged; still BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 16 r226 (fast screen with 0x1ca690 and 0xf8eb0; the held 16-bit parameters with the three store orders, the
// centre scaled through vector3f_scale and the add's inputs as (child, centre) rebuilt 2, 0xf8eb0 1017 at 4683 B).
// Reading: the operand temporaries of the add follow the members' symbol numbers, and a member named directly in the
// source (`child_position.y`) is numbered when the source is read, under every member the add creates, wherever the
// mention stands. LEAD (diagnostic, not keepable: a dead read): `real child_y = child_position.y;` with `(void)child_y;`
// on that 2 base gives a byte MATCH (ahead of the add or after it alike; 17 without the held parameters), so retail's
// source names the child position's y member (and not its z) somewhere. Same mention of x 2, of z 4. Forms on the 2
// base: the add as vector3f_add_scaled(child, centre, 1.0f, centre) 4; the child passed as `&child_position.x` 2; the
// add written as a local three-member macro 188 (frame moves); x and y summed into locals ahead of the stores with z
// in place 4. Body unchanged; BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 7 r267 (fast screen; control 29; the held 16-bit parameters with the three store orders, the centre scaled
// through vector3f_scale and the add's inputs as (child, centre) rebuilt 2, 0x1ca690 MATCH, 0xf8eb0 1017 at 4683 B).
// On that 2 base: the add's three pointers spelled through the union's `n` arrays 2; the child position declared at its
// first use, after the flag sets and clears, 2; the collision's NONE store written ahead of the whole probe vector (as
// matched 0xde9d0 writes it) in place of the held form's store between j and k 2 (the same code: that order needs no
// j/k split). On the main body: the three Boolean locals declared at the function's top 509 (2217 B);
// declared after the early return, ahead of the definition lookup, 29 (same code; only the damage scale declared after
// them gives retail's entry store order). Body unchanged; BLOCKED-BY 0x1ca690 (its held 16-bit parameters).
// M3 lane 15 r190 (fast screen with 0x1ca690, 0xf8eb0 and the matched peers; control 29, 0xf8eb0 1013 at 4682 B; the
// held 16-bit parameters re-measured 12 (0xf8eb0 1017 at 4683 B), with the three store orders, the centre scaled
// through vector3f_scale and the add's inputs as (child, centre) 2, and that with the dead read of the child's y a
// byte match, as recorded). Whole-image re-test of the held pair on today's main: the 16-bit parameters together with
// 0xf8eb0's blend through vector3d_from_points3d and vector3f_add_scaled (12 here, 0xf8eb0 982 at 4682 B, 0x1ca690
// MATCH) lose 0x24cf66 in a full check (2 at +0x3bd, one swapped reload pair); 0x1c4590 and 0x185be0 stay matched
// this time. Still held as a patch. Other spellings of that blend are in 0xf8eb0's note (none both gains and keeps
// the image). On the 2 base: one block-scope position used for the children and for the projectile's prior position
// (retail keeps both in one frame slot) 13 with the add (child, centre) and 15 with (centre, child): the y pair is
// unchanged and the owner record and the centre exchange homes, so an aggregate copy does not number the member and
// the two are separate variables. Diagnostics (not keepable): the child's y named only inside `sizeof` 2 and only
// inside `__noop` 2 (a mention that is parsed but not evaluated does not number the member, so a compiled-out check
// would not explain retail); the natural call order (centre, child) with both the child's x and y read into dead
// locals gives a byte match as well, so retail's call is most likely the natural one and its source names the
// child's x and y (the planar pair) and not its z. Operand numbers read on the 2 form: child x 0xa2b, centre x
// 0xa2c, centre y 0xa30, child y 0xa31, centre z 0xa34, child z 0xa35; the higher one of a pair is loaded. Body
// unchanged; BLOCKED-BY 0x1ca690 (its held 16-bit parameters) and by 0xf8eb0's blend costing 0x24cf66.
// M3 lane 4 r307 (reduced-image screen with 0x1ca690 MATCH and 0xf8eb0 982; control 12: main now has 0x1ca690's
// 16-bit parameters, so the old 12 form is main's code). The 2 lead re-measured on it (the three store orders, the
// centre scaled through vector3f_scale, the add's inputs as (child, centre)): 2, the y add alone. On that 2 base: the
// child's flag sets and clears after the position call and the add 72; the add through the existing
// point_offset_along_vector with the centre as the point and a 1.0f scale 2 (same code), with the child as the point
// 4 (first +0x1f5); the child position held in the function's `position` (declared at the top, the projectile's own
// position read into it later as now) 22; the add written out with x and y in place and z as `child + centre` 188
// (frame moves). Body unchanged; the 2 lead stays match-only (store orders).
// M3 lane 2 r205 (reduced-image screen; control 4: the x and y adds load the child where retail loads the centre).
// Every form that names the centre's and the child's members in the function's own text moves the early homes
// (first +0x37) and turns the scale into a copy of the inverse: the sum written out with `+=` per member 188 (x and y
// retail's, z loads the centre), `+=` for x and y with z as `child + centre` 188 (z still loads the centre),
// `centre + child` for x and y with z as `child + centre` 192; each of those with the scale as `inverse * member`,
// `member * inverse` or through vector3f_scale the same count; the sum through the existing real_point3d_set with
// the three sums centre first 190, z child first 192, all child first 188. With the helper add kept, the scale as
// `member = inverse * member` 4 and `member = member * inverse` 4 (same code as main). Body unchanged; the recorded
// lead (the child's x and y named in dead reads: a byte match, not keepable) stands.
// M3 lane 8 r288 (fast screen with 0x1ca690, MATCH; control 4): with the centre scaled through vector3f_scale, the add's
// destination spelled `(vector3f *)&center.x` 4; all three add arguments as `&member.x` pointers 4; the child position
// typed vector3f (cast at 0xb9dd0's call) with the natural add order 4; one `vector3f *sum` to the centre for the add's
// input and result 199 (frame moves, first +0x37); the centre typed vector3f throughout with the per-member scale 4.
// Body unchanged.
// M3 lane 15 r206 (fast screen with 0x1ca690 MATCH and 0xf8eb0 982; control 4, the recorded 2 form re-measured 2). The
// centre sum through the existing real_point3d_set with x and y written child first and z centre first, the scale
// through vector3f_scale, 186 (2190 B: the three add rows are then retail's exactly, but the scale copies the inverse,
// `movaps xmm1, xmm0; mulss xmm1, [centre]`, where retail loads the member and multiplies by the inverse); the sum per
// member through a reference bound to the centre 199; that add with main's per-member scale, with the scale through
// real_point3d_set, with the reciprocal taken inline in the vector3f_scale call, or with the inverse declared ahead of
// the loop and assigned after it, 186 each. Reading: once the centre's members are named in the loop every scale
// spelling ranks the inverse above the member, so retail's scale needs the centre's members unnamed before it while the
// child's x and y are named. Body unchanged.
// M3 lane 7 r285 (fast screen with 0x1ca690, MATCH each run; control 4): the add's inputs as (child, centre) with
// main's per-member scale 4; main's add with the scale through vector3f_scale 4; the child position declared at the
// loop's scope 4; the add's inputs as (child, centre) with the scale through vector3f_scale, without the store
// orders, 2 (x and z rows retail's, the y add alone loads the child where retail loads the centre); the stuck count
// typed short 201. On that 2 base: the centre declared bare and assigned from the global 2; the child position at
// the loop's scope 2; the add through the existing vector3f_add_scaled with a 1.0f scale 2 (same code); the
// reciprocal taken inline in the vector3f_scale call 2; the add written out per member as `child + centre` 188
// (frame moves, first +0x37). Reading: the reassociation sort gives the three add pairs the same shape (adjacent
// leaf ranks, the higher first), so the y row's operand order is settled after that sort. Body unchanged.
// M3 lane 5 r306 (reduced-image screen with 0x1ca690 MATCH; control 4). Rank reading of the last sort: the add's child
// members, never named in this body's text, rank in a higher class (0x14200, 0x14140, 0x142a0 for x, y, z) than the
// centre's, which the scale statements name (0x102c0, 0x10300, 0x10340), so every add row loads the child first; retail's
// x and y rows need the child's x and y ranked as named members below the centre's, its z row the child's z unnamed.
// Forms: the centre set member by member from the global origin 471 (2219 B, first +0x37); declared bare and assigned
// the origin 4 (same code); the scale statements in z, y, x order 8 (the scale stores follow the statement order); the
// child position declared beside the centre at the block's top 4 (same code); the member-by-member origin with the
// add's inputs as (child, centre) and the scale through vector3f_scale 471 (2219 B). Body unchanged.
// M3 lane 16 r261 (reduced-image screen with 0x1ca690 MATCH; control 4). Both child walks as `while` loops 4; the
// six raw parent-index reads through the projectile's typed parent field 4; one child pointer declared at the parent
// block for both walks 4; the child position and its add in a nested block of their own 4 (the same code each); on
// the 2 form (the centre scaled through vector3f_scale, the add's inputs as (child, centre)) that nested block 2.
// Diagnostic (a reference that only renames the centre, not keepable without a match): the add and the scale through
// a `vector3f &` bound to the centre, the add's inputs (child, sum), 2: x and y retail's, z loads the centre; its
// ranks x centre 0x146c0 over child 0x14580, y 0x14700 over 0x14500, z centre 0x14740 over child 0x14620 (main's
// form: child 0x14200/0x14140/0x142a0 over the named centre 0x102c0/0x10300/0x10340). Body unchanged.
// M3 lane 15 r219 (reduced-image screen with 0x1ca690 MATCH; control 4). Rank reading (last sort): with the centre read
// through a reference or pointer both sides are frame loads (centre 0x146c0/0x14700/0x14740 over the child's
// 0x14580/0x144c0/0x14620, so x and y are retail's and z is not); with the child read through a pointer local as well
// they interleave one number apart per row, child below centre in every row whatever operand order a row is written
// in; on the 2 form (scale through vector3f_scale, add inputs (child, centre)) the x row follows the input order but
// the y and z rows number the centre first (its +4/+8 addresses come from the result), x 0x14580 over 0x14560, y
// child 0x14620 over 0x14600, z child 0x146a0 over 0x14680. Retail needs y and z apart, which no spelling here gives;
// 1 to 16 dead locals (diagnostic) only shift both sides together. Forms: the centre bound to a `vector3f &` with
// the child read through a `vector3f const *` local 2; that with the add written per row, x and y child first and z
// centre first 2 (same ranks); the centre through a `vector3f *` local 2; the reference form with the scale through
// vector3f_scale 2, with the centre assigned the origin through the reference 2. Body unchanged.
// F539: current body 4 at 2190 B. At +0x1f5 x and y still load the child first. Separate sum and centre
// put the scaled output at ESP+0x30 instead of +0x1c. Point sum then vector3f_scale with sum / child first
// 12/10, vector sum child first 10. Output through real_point3d_set with vector sum child first or point
// sum in either order 12 each. Point offset then scale / setter 10/12. Separate coordinate stores with
// point sum child first or vector sum first 12 each.
// Convert the child point to a vector with vector3f_assign or aggregate initialization, then add centre
// first with member scale, add offset first with vector3f_scale, or use point_offset_along_vector and
// vector3f_scale. All six give 2 at 2190 B, x and y right but z loads the centre first at +0x219.
// NOT kept: two-point gain.
// Whole child vector via memcpy / value then add 440/440, value then point offset 440, add into the child
// and commit the point 442. All four emit the extra copy and reach 2220 B.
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
			/* the scale starts at 1 and is divided by the stuck count after the loop; with the centre summed per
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
// score 1013 (was 1030; 946 noted earlier, was 1131): frame 0x114 versus 0x118, input/working registers, action-setter expansion and x87/SSE scheduling remain.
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

		if (projectile->target.object_index != NONE && function_badc0(projectile->target.object_index, NONE) &&
			projectile->unknown18c > 0.0f)
		{
			byte *target = (byte *)PROJECTILE_GET(projectile->target.object_index);
			real turn_rate = projectile->unknown18c;

			if (((1 << target[0xaa]) & 3) && *(long *)(target + 0x13c) != NONE)
				turn_rate *= function_1e9700(19);

			point3f aim_point;
			vector3f to_aim;
			vector3f axis;
			vector3f const *current = &projectile->linear_velocity;

			function_f87f0(projectile_index, &aim_point);
			to_aim.i = aim_point.x - projectile->position.x;
			to_aim.j = aim_point.y - projectile->position.y;
			to_aim.k = aim_point.z - projectile->position.z;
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
					left.i = up.k * forward.j - forward.k * up.j;
					left.j = forward.k * up.i - up.k * forward.i;
					left.k = up.j * forward.i - forward.j * up.i;
					up.i = left.j * forward.k - left.k * forward.j;
					up.j = left.k * forward.i - forward.k * left.i;
					up.k = forward.j * left.i - left.j * forward.i;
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
				function_1ca690(projectile_index, &collision, 2, definition->unknownc2, 1);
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
// score 1115 (was 1146): Retail owner-store order and internal flag2 update in projectile_impact_effect_parameters,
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
// @retail 0xfaa60
void function_faa60(vector3f *velocity, long projectile_index, s_collision_result_1697c0 const *collision,
	point3f *end_point, vector3f *displacement, short collision_count)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	short material_index = collision->unknown24;
	vector3f direction = *velocity;
	real speed = normalize_inline(&direction);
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

		offset.i = collision->point.x - projectile->position.x;
		offset.j = collision->point.y - projectile->position.y;
		offset.k = collision->point.z - projectile->position.z;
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
		*(dword *)&projectile->flags |= 0x2000;
	}

	long damage_definition_index = *(long *)((byte *)definition + 0x14c);

	if (collision->type == 4 && damage_definition_index != NONE)
	{
		if (g_4e6948->mode == 4)
		{
			long object_index = collision->object_index;

			if (object_index != NONE)
			{
				byte *object = (byte *)PROJECTILE_GET(object_index);
				real vitality = *(real *)(object + 0xf0);

				if (vitality > 0.0f && !(TEST_FIELD_BIT((object[0x10a] >> 2) & 1)) && *(long *)((byte *)projectile + 0xc8) != object_index)
				{
					long model_index = ((s_object_definition const *)g_4e3b44[*(long *)object & 0xffff].bytes)->model_tag_index;

					if (model_index != NONE)
					{
						byte *model = g_4e3b44[model_index & 0xffff].bytes;

						if (*(long *)(model + 0x60) > 0)
						{
							material_index = *(short *)(*(byte **)(model + 0x64) + 0xcc);
							scale_b = vitality;
						}
					}
				}
			}
		}
		else
		{
			s_type_1e6529 damage;

			function_d6660(&damage, damage_definition_index);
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
		impact_cosine -= function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__) * response->velocity_noise;

	real angle = function_11ce20(&collision->normal, &direction) - 1.5707964f;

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

	if (1.0f > response->chance_fraction ?
		potential && response->chance_fraction > function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__) : potential)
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

		function_d6660(&damage, damage_definition_index);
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
			real friction = 1.0f - response->initial_friction;

			velocity->i = velocity->i * friction;
			velocity->j = friction * velocity->j;
			velocity->k = friction * velocity->k;
			projectile->ignore_object_index = collision->object_index;
		}
		else
		{
			if (definition->unknownd8 != 0.0f)
			{
				projectile->flags.unknown2 = true;
				projectile->flags.unknown11 = true;
				projectile->flags.unknown4 = true;
				response_type = 3;
			}
			else
			{
				response_type = 0;
			}
			*velocity = *g_4687a4;
		}
	}
	else if (response_type == 5 || response_type == 4)
	{
		if (response_type == 5)
			projectile->unknown188 = 0.0f;

		real dot = displacement->j * collision->normal.j + collision->normal.i * displacement->i +
			displacement->k * collision->normal.k;
		vector3f perpendicular;
		real parallel_scale = 1.0f - response->parallel_friction;
		real perpendicular_scale = 1.0f - response->perpendicular_friction;
		vector3f reflected;

		perpendicular.i = dot * collision->normal.i;
		perpendicular.j = dot * collision->normal.j;
		perpendicular.k = dot * collision->normal.k;
		reflected.i = (displacement->i - perpendicular.i) * parallel_scale - perpendicular.i * perpendicular_scale;
		reflected.j = (displacement->j - perpendicular.j) * parallel_scale - perpendicular.j * perpendicular_scale;
		reflected.k = (displacement->k - perpendicular.k) * parallel_scale - perpendicular.k * perpendicular_scale;
		velocity->i = reflected.i - displacement->i + velocity->i;
		velocity->j = reflected.j - displacement->j + velocity->j;
		velocity->k = reflected.k - displacement->k + velocity->k;
		*displacement = reflected;
	}
	else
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
			length = projectile_random_range(-response->velocity_noise, response->velocity_noise) + length;
			velocity->i = length * velocity->i;
			velocity->j = length * velocity->j;
			velocity->k = length * velocity->k;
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

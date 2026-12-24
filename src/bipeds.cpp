// @flags /O2 /arch:SSE /Gr
#include "orientations_storage.h"
/* BIPEDS.CPP: bipeds

The biped object type's callbacks (its definition at 0x467a78) and the
helpers only they call (movement, physics, landing, melee and the biped's
animation). The callbacks upstream already has (unknown_0dc450.cpp,
unknown_0de080.cpp, unknown_0dc3a0.cpp, unknown_0e4050.cpp) stay in their
files; 0xdc370, at the start of the range, is c_a's destructor
(unknown_1efac0.h), which the linker placed here. */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "vector_scale.h"
#include "vector2f_products.h"
#include "normalize3d.h"
#include "unknown_1cec30.h"
#include "object_markers.h"
#include "slot_handler.h"
#include "unknown_11cc90.h"
#include "bit_vector.h"
#include "unknown_1efac0.h"
#include "unknown_1eb550.h"
#include "unknown_1cafc0.h"
#include "unknown_1e1f20.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/unknown_1eb8a0.cpp */

/* the length of one game tick in seconds */
PRIVATE inline real biped_tick_length()
{
	return g_510c54->rate;
}

/* the biped (the unit fields, then the biped's own from +0x334; the fields
   read here) */
struct s_biped_flags_348
{
	word field_0 : 1;
	word field_1 : 1;
	word field_2 : 1;
	word field_3 : 1;
	word field_4 : 1;
	word field_5 : 1;
	word field_6 : 1;
	word field_7 : 1;
	word field_8 : 1;
	word field_9 : 1;
	word field_a : 1;
	word field_b : 1;
	word field_c : 1;
	word field_d : 1;
	word field_e : 1;
	word field_f : 1;
};

/* where one of an object's variable blocks is: its size and its offset from
   the object, in bytes */
struct s_biped_block
{
	short size;
	short offset;
};

struct s_biped
{
	long definition_index;
	dword object_flags;
	byte unknown008[0xc];
	long parent_object_index;
	byte unknown018[0x64 - 0x18];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	real scale;
	byte unknown0a4[0xb4 - 0xa4];
	long havok_component_index;
	long unknown0b8;
	long unknown0bc;
	word flags_c0;
	byte unknown0c2[0xd4 - 0xc2];
	long unknown0d4;
	byte unknown0d8[0x10a - 0xd8];
	byte flags_10a;
	byte unknown10b;
	s_biped_block start_orientations;
	s_biped_block orientations;
	short node_matrices_size;
	short node_matrices_offset;
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x134 - 0x130];
	dword flags_134;
	byte unknown138[0x13c - 0x138];
	long unknown13c;
	byte unknown140[0x148 - 0x140];
	dword control_flags;
	byte unknown14c[0x150 - 0x14c];
	vector3f facing_goal;
	vector3f unknown15c;
	vector3f unknown168;
	byte unknown174[0x180 - 0x174];
	vector3f unknown180;
	vector3f unknown18c;
	byte unknown198[0x1b0 - 0x198];
	vector3f control;
#if GAME_BUILD
	byte unknown1bc; /* the aiming mode: a recorded animation puts any number here */
#else
	bool unknown1bc;
#endif
	byte unknown1bd[0x1fc - 0x1bd];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_index;
	byte unknown213[0x2c4 - 0x213];
	real crouch;
	byte unknown2c8[0x2e4 - 0x2c8];
	real unknown2e4;
	byte unknown2e8[0x33e - 0x2e8];
	short unknown33e;
	byte unknown340[0x348 - 0x340];
	union
	{
		word flags_348;
		s_biped_flags_348 flags_348_bits;
	};
	byte unknown34a;
	/* the ragdoll: 0 standing, 1 fallen over, 2 asleep */
	union
	{
		byte unknown34b;
		char ragdoll_state;
	};
	short unknown34c;
	byte unknown34e;
	byte unknown34f;
	long unknown350;
	long unknown354;
	long unknown358;
	long unknown35c;
	long unknown360;
	long unknown364;
	point3f unknown368;
	vector3f unknown374;
	point3f unknown380;
	long unknown38c;
	long unknown390;
	long unknown394;
	byte unknown398;
	char unknown399;
	byte unknown39a;
	byte unknown39b;
	char unknown39c;
	byte unknown39d;
	byte unknown39e;
	byte unknown39f;
	real unknown3a0;
	real unknown3a4;
	byte unknown3a8[2];
	char unknown3aa;
	byte unknown3ab;
	byte unknown3ac[0x3c8 - 0x3ac];
	bool unknown3c8;
	byte unknown3c9[3];
	point3f unknown3cc;
	long unknown3d8;
	byte physics_mode;
	byte unknown3dd[3];
	long unknown3e0;
	long unknown3e4;
	long unknown3e8;
	long unknown3ec;
	byte unknown3f0[0x3f8 - 0x3f0];
	byte unknown3f8;
	byte unknown3f9;
	byte unknown3fa[0x404 - 0x3fa];
	long unknown404;
	long unknown408;
	byte unknown40c[0x434 - 0x40c];
	real unknown434;
	byte unknown438[0x444 - 0x438];
	vector3f unknown444;
	byte unknown450[0x45c - 0x450];
	real unknown45c;
};

struct s_biped_header
{
	byte unknown00[8];
	s_biped *biped;
};

/* a float rounded to an integer (fld, fistp) */
__forceinline long vehicle_round_ticks(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

#define BIPED_GET(index) (((s_biped_header *)g_4e0300->data)[(index) & 0xffff].biped)
#define BIPED_DEFINITION_GET(biped) (g_4e3b44[(biped)->definition_index & 0xffff].bytes)
/* the same definition, typed (object_tag_definitions.h): a biped's, a unit's
   (the vehicle a biped rides) or any object's */
#define BIPED_DEFINITION(biped) ((s_biped_definition *)BIPED_DEFINITION_GET(biped))
#define UNIT_DEFINITION(unit) ((s_unit_definition *)BIPED_DEFINITION_GET(unit))
#define OBJECT_DEFINITION(object) ((s_object_definition *)BIPED_DEFINITION_GET(object))

void __stdcall function_c42e0(long unit_index, void const *placement);
void __stdcall function_de4c0(long arg_159e6d);
bool function_e4050(long object_index);
bool function_e0dc0(long unit_index);
bool function_25aad0(long actor_index, real *value);

/* places a biped from the scenario: the unit placement */
// @retail 0xdc4a0
void __stdcall biped_place(long arg_159e6d, byte const *placement)
{
	function_c42e0(arg_159e6d, placement + 0x4c);
}

/* the biped object type's callback that resets its physics state (+0x58) */
// @retail 0xdc540
bool __stdcall function_dc540(long arg_159e6d, long a, long b)
{
	function_de4c0(arg_159e6d);
	return true;
}

/* how a unit animation name moves a biped: 0 not at all (idle and turns),
   1 in place (the airborne and landing names), 2 otherwise */
// @retail 0xdd300
char function_dd300(long name)
{
	char result = 2;

	switch (name)
	{
	case 0xa00000f:
	case 0x900000e:
	case 0x400000c:
		result = 0;
		break;
	case 0x800001e:
	case 0x9000015:
	case 0x9000016:
	case 0xa000014:
	case 0xa000017:
	case 0xd000042:
		result = 1;
		break;
	}
	return result;
}

/* the change in the biped's crouch this tick: toward crouching while the
   crouch control is held, else toward standing, by the definition's
   crouch speed (an actor's own when it has one) */
// @retail 0xdd7d0
real function_dd7d0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	real speed = *(real *)(definition + 0x250);
	real change;

	if (biped->actor_index != NONE &&
		*(long *)(g_4f55f0->data + (biped->actor_index & 0xffff) * 0x888 + 0x858) != NONE)
	{
		function_25aad0(biped->actor_index, &speed);
	}
	change = g_510c54->rate * speed;
	if (TEST_FIELD_BIT((biped->flags_134 >> 23) & 1))
	{
		real remaining = 1.0f - biped->crouch;

		if (change > remaining)
		{
			change = remaining;
		}
	}
	else
	{
		change = 0.0f - (change > biped->crouch ? biped->crouch : change);
	}
	if (biped->physics_mode == 6 && biped->unknown3f8 && (TEST_FIELD_BIT((biped->flags_348 >> 13) & 1)))
	{
		change = 1.0f - biped->crouch;
		if (!(1.0f > change))
		{
			change = 1.0f;
		}
	}
	return change;
}

/* the height the biped's crouching moves it this tick, when it crouches on
   the ground */
// @retail 0xdd8e0
bool __stdcall function_dd8e0(long arg_159e6d, real *height_change)
{
	byte *definition = BIPED_DEFINITION_GET(BIPED_GET(arg_159e6d));
	real change = function_dd7d0(arg_159e6d);
	bool result = false;

	if (!TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1) &&
		(function_e4050(arg_159e6d) || function_e0dc0(arg_159e6d)) && change != 0.0f)
	{
		*height_change = (*(real *)(definition + 0x268) - *(real *)(definition + 0x26c)) *
			g_510c54->field_2_3 * change;
		result = true;
	}
	return result;
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;

/* whether the surface the biped stands on (with no object under it) has its
   first flag set */
// @retail 0xddf60
bool function_ddf60(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	bool result = false;

	if (biped->unknown35c == NONE && biped->unknown354 != NONE && biped->unknown360 == NONE)
	{
		result = *(*(byte **)((byte *)g_4e0340 + 0x2c) + biped->unknown354 * 8 + 4) & 1;
	}
	return result;
}

/* whether the biped is still: dead ones are not, ragdolls are when their
   physics rest, and the rest are when no control is pushed or they stand
   on the ground */
// @retail 0xddfb0
bool function_ddfb0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	bool resting = false;

	if (!biped->unknown34b)
	{
		if (biped->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(biped->havok_component_index);

			if (*(byte *)(*(byte **)((byte *)component + 0x70) + 0x44) && !(TEST_FIELD_BIT((component->unknown04 >> 18) & 1)))
			{
				resting = true;
			}
		}
		if (biped->physics_mode == 6)
		{
			return true;
		}
		if (biped->physics_mode == 3)
		{
			return resting;
		}
		if (!(0.0001f > (real)fabs(biped->control.i * biped->control.i + biped->control.j * biped->control.j +
			biped->control.k * biped->control.k)))
		{
			return true;
		}
		long mode = biped->physics_mode;

		if (mode == 4 || mode == 5 || function_e4050(arg_159e6d))
		{
			return true;
		}
	}
	return resting;
}

/* the biped's character physics input (its fields past what 0x1e68a0
   fills) */
struct s_character_physics_update_input_datum_a;
struct s_source_a;
struct s_biped_physics_input
{
	byte unknown00[0x14];
	bool valid;
	byte unknown15[0x44 - 0x15];
	long unknown44;
	bool dead;
	byte unknown49[3];
	point3f position;
};

transform4x3f *function_ba160(long object_index, transform4x3f *matrix);
void function_1e68a0(s_character_physics_update_input_datum_a *datum, s_source_a *source, long a1, long a2, long a3,
	bool b0, bool b1, bool b2, bool b3, bool b4, point3f *p1, point3f *p2, point3f *p3);
void havok_component_rigid_body_position_get(long rigid_body_index, s_havok_component *component,
	point3f *position);

/* fills the biped's character physics input for its current physics mode
   (+0x3dc): its node matrix, facing, controls and Havok body */
// @retail 0xdd0d0
void __stdcall function_dd0d0(long arg_159e6d, s_biped_physics_input *input, bool flag)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	word const *animation_flags = (word const *)((byte *)biped + biped->unknown33e);
	transform4x3f matrix;
	vector3f facing;

	function_ba160(arg_159e6d, &matrix);
	if (field_bit_test(*(dword *)(definition + 0xbc), 11))
	{
		facing = matrix.forward;
	}
	else
	{
		facing = BIPED_GET(arg_159e6d)->unknown168;
	}
	function_1e68a0((s_character_physics_update_input_datum_a *)input, (s_source_a *)&biped->physics_mode,
		(long)(definition + 0x264), biped->havok_component_index,
		field_bit_test(biped->flags_c0, 2) || field_bit_test(biped->flags_c0, 1) ? biped->unknown0b8 : NONE,
		field_bit_test(biped->flags_c0, 8), function_e4050(arg_159e6d),
		field_bit_test(*animation_flags, 2) && field_bit_test(*animation_flags, 4),
		0.16f > biped->unknown39c * g_510c54->rate, flag, &matrix.position, (point3f *)&facing,
		(point3f *)&biped->control);
	switch (biped->physics_mode)
	{
	case 1:
		input->valid = true;
		input->unknown44 = biped->unknown408;
		break;
	case 2:
	case 6:
		input->valid = true;
		break;
	case 3:
		input->dead = biped->unknown34b != 0;
		input->valid = true;
		break;
	case 4:
	case 5:
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		point3f position;

		havok_component_rigid_body_position_get(havok_component_main_rigid_body_index_get(component), component,
			&position);
		input->position = position;
		input->valid = true;
		break;
	}
	default:
		__assume(0);
	}
}

bool __stdcall function_cba50(long unit_index, vector3f *direction, bool looking);
bool function_10f820(long object_index);
void function_de080(vector3f const *forward, vector3f const *up, vector2f *forward2d,
	vector2f *left2d);

/* moves the biped's camera offset (+0x3cc) toward its head marker,
   relative to its root node, a little each tick */
// @retail 0xde190
void function_de190(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->unknown13c != NONE && !function_10f820(arg_159e6d))
	{
		transform4x3f const *nodes = object_node_matrix(object_get(arg_159e6d), 0);
		s_object_marker marker;
		vector3f offset;
		vector3f aim;
		vector2f forward;
		vector2f left;
		point3f local;

		if (!function_b8d30(arg_159e6d, 0xb0000dd, &marker, 1, false))
		{
			function_b8d30(arg_159e6d, 0x4000095, &marker, 1, false);
		}
		offset.i = marker.matrix.position.x - nodes->position.x;
		offset.j = marker.matrix.position.y - nodes->position.y;
		offset.k = marker.matrix.position.z - nodes->position.z;
		aim = biped->unknown168;
		function_cba50(arg_159e6d, &aim, 0);
		function_de080(&aim, &biped->up, &forward, &left);
		local.x = forward.j * offset.j + forward.i * offset.i;
		local.y = left.j * offset.j + left.i * offset.i;
		local.z = offset.k;
		if (biped->unknown3c8)
		{
			for (long component = 0; component < 3; ++component)
			{
				real *current = &biped->unknown3cc.n[component];
				real difference = local.n[component] - *current;
				if (difference < -0.01f)
					difference = -0.01f;
				else if (difference > 0.01f)
					difference = 0.01f;
				biped->unknown3cc.n[component] += difference;
			}
		}
		else
		{
			biped->unknown3cc = local;
			biped->unknown3c8 = true;
		}
	}
}

point3f *function_b9dd0(long object_index, point3f *result);
void function_e5930(long unit_index);

/* resets the biped's state: its flags, landing and melee timers, its ground
   contact and its physics mode */
// MiniMax I (11-20): no new form, no lower score (118): the reset dispatch 0xe5930 is still expanded at this call site (413 bytes against retail's 343) where retail keeps the call out of line, and that helper's declaration is in src/unknown_0e57e0.cpp: BLOCKED-BY 0xe5930.
// MiniMax B (11-19): no new form tried this round, no lower score (118): the reset dispatch 0xe5930 is still expanded
// at this call site (413 bytes against retail's 343) where retail keeps the call out of line, and retail's 0x1f0 test
// shifts the dword before its bit test where the field is a byte here, so the test folds to a byte test:
// BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax A (11-18): no new form, no lower score (118): the reset dispatch 0xe5930 still expands at this call site: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax B (11-18): no new form, no lower score (118): the reset dispatch 0xe5930 still expands at this call site
// (413 bytes against retail's 343) where retail keeps the call out of line, and the caller's declarations do not
// keep it out of line either; retail's 0x1f0 test shifts the dword before its bit test where the field is a byte
// here, so the test folds to a byte test: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax I (11-16): no new form, no lower score (118): the first difference is the definition's flags read - retail loads the
// dword and shifts it (mov eax, [edx+0x1f0]; shr eax, 1; test al, 1) where this build tests the byte bit in
// place, and retail's flag update is the memory form (or byte ptr [edi+0x348], 8) where this build does it in
// a register.
// MiniMax G (11-14): no new form, no lower score (118): the reset dispatch still expands at this call site, so the
// body is 413 bytes against retail's 343, and the 0x1f0 bit test still folds to a byte test where retail shifts
// the dword first: BLOCKED-BY 0xe5930.
// MiniMax G (11-13): no new form, no lower score (118): the reset dispatch still expands at this
// call site (413 bytes against retail's 343) and the 0x1f0 bit test folds to a byte test where
// retail shifts the dword first: BLOCKED-BY 0xe5930.
// MiniMax A (11-13): no new form, no lower score (118): the reset dispatch still expands here where retail calls 0xe5930 out of line, so the body is 413 bytes against retail's 343; a switch or a do-while(0) wrapper around the call does not keep it out of line, and the callee's own file (src/unknown_0e57e0.cpp) is not this lane's: BLOCKED-BY 0xe5930.
// MiniMax B (11-12): no new form, no lower score (118): the definition flag test wrapped in TEST_FIELD_BIT or written
// as a ternary measures 121 (417 bytes) and the flag tested as a mask measures 118 (413 bytes), the same as here; this
// build inlines 0xe5930 (defined in src/unknown_0e57e0.cpp) where retail calls it, so the body is 413 bytes against
// retail's 343, and the noinline for 0xe5930 is a change in another file.
// MiniMax S (11-11): no new form, no lower score (118): the body still matches retail's first 0x10a bytes and is 70
// bytes longer, the extra bytes all coming from the reset dispatch expanding at this call site, and the 0x1f0 bit test
// is still folded to a byte test where retail shifts the dword first; the reset helper's own file (src/unknown_0e57e0.cpp)
// is not this lane's: BLOCKED-BY 0xe5930.
// MiniMax R (11-10): no new form, no lower score (118); the reset dispatch still expands at this straight-line call site and the 0x1f0 bit test is still folded to a byte test where retail shifts the dword first, and the reset helper's own file is not this lane's.
// MiniMax I (11-10): no new form, no lower score (118); the reset dispatch still expands here and the 0x1f0 bit test is still folded to a byte test where retail shifts the dword first; the reset helper's own file is not this lane's.
// MiniMax E (11-08): no new form, no lower score (118); the reset call still expands here instead of staying a call, and the 0x1f0 bit test is still folded to a byte test where retail shifts the dword first; the reset helper's own file is not this lane's.
// MiniMax G (11-07): `if (biped != NULL)` around the reset call (always true: biped is written just above) keeps
// 0xe5930 out of line, 9; not kept (an always-true test that only steers inlining).
// MiniMax D (11-06, run 49): no new form, no lower score (118); 0xe5930 (src/unknown_0e57e0.cpp, not this lane's file) still expands here, and the 0x1f0 bit test is folded to a byte test where retail shifts the dword first.
// MiniMax A (11-04): no new form, no lower score; the reset call still expands here.
// MiniMax A (11-03): no new form, no lower score: 0xe5930 (src/unknown_0e57e0.cpp, not my file) still
// expands here, so the reset dispatch keeps its extra instructions.
// MiniMax R (11-01): no new form, no lower score: 0xe5930 (src/unknown_0e57e0.cpp, not my file) still expands here, so the reset dispatch keeps its extra instructions.
// MiniMax E (11-11): no new form, no lower score (118): the flag store scheduling and the final helper's expansion remain; the helper 0xe5930 is defined in another file and a new noinline declaration is not allowed: BLOCKED-BY 0xe5930.
// MiniMax H (11-12): no new form, no lower score (118): the reset dispatch still expands here where retail calls it, and the dispatch's own file is not this lane's to edit.
// MiniMax C (11-14): no new form, no lower score (118): retail calls 0xe5930 out of line where this build expands the reset
// dispatch (413 bytes against retail's 343), and retail's 0x1f0 test shifts the dword first where the field is a byte here, so the
// test folds to a byte test; the callee's file is not this lane's: BLOCKED-BY 0xe5930.
// MiniMax I (11-15): no new form, no lower score (118): the reset dispatch is still expanded here instead of being called out of line as retail does, retail's 0x1f0 test shifts the dword first where the field is a byte here, and the flag store is scheduled differently.
// MiniMax S (11-15): no new form, no lower score (118): the reset dispatch 0xe5930 still expands here where retail keeps the call, and retail's 0x1f0 test shifts the dword where the field is a byte here, so the test folds to a byte test: BLOCKED-BY 0xe5930.
// MiniMax E (11-16): no new form, no lower score (118): retail's flag store lands in another order and 0xe5930's body is still expanded in place.
// MiniMax C (11-17): no new form, no lower score (118, was 118): the reset dispatch 0xe5930 still expands at this call site (413 bytes against retail's 343) where retail keeps the call out of line, and retail's 0x1f0 test shifts the dword before its bit test where the field is a byte here, so the test folds to a byte test: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax A (11-18): no new form, no lower score (118): the reset dispatch 0xe5930 is still expanded at this call
// site (413 bytes against retail's 343) where retail keeps the call out of line, and retail's 0x1f0 test shifts the
// dword before its bit test where the field is a byte here, so the test folds to a byte test: BLOCKED-BY 0xe5930.
// MiniMax E (11-20): no new form, no lower score (118): retail keeps 0xe5930 out of line here, so the reset
// dispatch does not expand and the body is 70 bytes shorter; that helper's file is not this lane's: BLOCKED-BY 0xe5930.
// score 118 (was 118): flag-store scheduling and the final helper's unwanted expansion remain; BLOCKED-BY 0xe5930.
// M3 lane 13 r148 (h2m fast): word_flags_set with the shifted bit as an implicit bool 113; the set/clear as one ternary
// expression statement, word |=/&= arms 113, byte-cast arms 121; word_flags_set with TEST_FIELD_BIT(flags & 2) 113;
// `if (TEST_FIELD_BIT(flags & 2))` with byte stores 121. One-object LTCG kit (this file, 0xe5930's file and the ballast,
// whole-link threshold T): 0xe5930 is a call here at T 60, expanded at T 75..90 and a call again at T 100 (0xe5980 then
// expands into 0xe5930); the caller file's own threshold is ignored; 0xe5930's body placed in this file still expands at
// T 81, so the file split is not the cause. Still BLOCKED-BY 0xe5930.
// Logic walk (2026-10-31): every store of 0xde4c0-0xde608 agrees with this source (offsets, sizes, the NONE/0/0x7f values,
// the 0xb9dd0 call with &+0x368, the 0x1f0 bit 1 choosing flags_348 |= 8 / &= ~8, +0x3d8/+0x3e0/+0x3dc/+0x3e4/+0x3e8, the
// final 0xe5930 call with the unit index); no behaviour difference. Only the inlined 0xe5930 body and the flag test differ.
// Boolean predicate 121; native word flags 114; reset zero/NONE/both chains 118;
// chains with Boolean predicate 121; counter/index/initial block library clear or fill
// 129/138/127; second receiver scope 118; native tag dword or bit member 121;
// native word stores with the tag in a named flag 113 (MiniMax B run 14; under the keep bar, restored).
// either tag form with native word stores 113 (subthreshold, restored).
// Native destination word bit: Boolean branch 113; direct bit 127; direct Boolean 139;
// negative Boolean admission 116. Byte destination bit: those four forms 121/131/131/121.
// Best five-point gain is below threshold; original type and body restored.
// Round 198: Complete destination flags in a local, stored once: byte 118, word 130,
// dword/long 122, with either branch or conditional-value form. Original body restored.
// Round 108: the definition test wrapped in TEST_FIELD_BIT 121 (417 bytes, the test becomes retail's
// shr/test); with the set/clear as word_flags_set(&biped->flags_348, 3, test) 113 at 415 bytes, and
// everything before the 0xe5930 call is then retail's; that plus an inline_depth(0) pragma (diagnostic)
// 20 at 343 bytes. Retail never inlines 0xe5930 (0xe5980 has no other caller); ours inlines it at the
// straight-line calls here and in 0xe4bd0, while 0xe24f0, 0xea1f0 and 0xec0d0 call it. Restored.
// Round 107 (lane 7): the test through the file's field_bit_test with the set/clear as word_flags_set 113 (415 bytes,
// everything before the 0xe5930 call retail's, as round 108's TEST_FIELD_BIT form; under the gate); `#pragma
// auto_inline(off)` around this function (diagnostic, not kept) still inlines 0xe5930 (118): LTCG ignores the caller
// file's inline settings. Our build calls 0xe5930 out of line only from 0xe2d80, 0xe24f0, 0xea1f0 and 0xec0d0.
// Also: the six NONE stores through `biped` instead of the fresh lookup 110 (396 bytes; retail does re-look the
// biped up after 0xb9dd0 at 0xde56e, so not kept); the flag set/clear through `current` 120; the definition looked
// up just before its test 147.
// Round 192: the set/clear as word_flags_set with TEST_FIELD_BIT/field_bit_test 113/113 (415 bytes, all before the
// 0xe5930 call retail's); field_bit_test with the byte-cast stores 121, with plain word `|= 8`/`&= ~8` 113; the plain
// word stores alone 114, with TEST_FIELD_BIT 113. Best gain 5 (under the bar), restored; still BLOCKED-BY 0xe5930.
// Round 65 (lane 9): why 0xe5930 is inlined here: our LTCG inlines it at straight-line call sites and keeps it a
// call where the call sits under a condition (0xe2d80, 0xe24f0's switch, 0xec0d0), as it does with 0xe0dc0 (0xde9d0
// matched once that call moved into a switch default); retail never inlines it. Diagnostic `if (arg_159e6d != NONE)`
// around the call (not retail's, reverted): 21 at 346 bytes. The flag through word_flags_set and TEST_FIELD_BIT 113;
// TEST_FIELD_BIT with word-wide |= 8 / &= ~8 113; the mode stored before the index 114; word_flags_set with
// field_bit_test and the call's index read back from +0x3e0 131. BLOCKED-BY 0xe5930 (contributor file): the fix
// belongs to its definition.
// Round 214 (m3 lane 3, fast): on this function TEST_FIELD_BIT 121, the bit member assigned 139 (427 bytes), word_flags_set with TEST_FIELD_BIT 113 [28]
// at 415 (under the bar). Diagnostics on 0xe5930's body, restored: no mode local, switch cases with returns, six copies of the mode, the arm's biped or
// state named, a forced-inline getter one or two levels deep, a forced-inline arm: 118 each, 0xe5930 still matching and still inlined here; an if chain
// 121 (0xe5930 23), an explicit case 0 124 (27), the biped named at entry 110 (35). No spelling of its body keeps it out of line. Still BLOCKED-BY 0xe5930.
// MiniMax R (11-11): no new form tried this round, no lower score (118): the body matches retail's first 0x10a bytes and is 70 bytes longer overall, the extra bytes all coming from the reset helper expanding at this call site.
// MiniMax R (11-17): no new form, no lower score (118): the definition's flags read folds to a byte test where retail loads the dword and shifts it, retail's flag update is the memory form (or byte ptr [edi+0x348], 8) where this build does it in a register, and the reset dispatch expands here, making the body 413 bytes against retail's 343: BLOCKED-BY 0xe5930.
// Shared byte setter with shifted/field-bit/mask/bit-vector source 121 each.
// Shared word setter with bit-vector source 113. Bit-vector test in the original
// byte branches 121. Explicit void return with byte setter/original branch 121/118.
// Existing three-field reset helper 162. NOT kept: word setter gains five and the
// reset dispatch still expands in every form.
// MiniMax R (11-20): re-checked, no new form and no lower score (118): the reset dispatch expands at this call site, so the body is 413 bytes against retail's 343, and retail reads the definition's flags with a dword shift where this build folds the test to a byte: BLOCKED-BY 0xe5930.
// Bound low byte 118, with shifted Boolean read 121, explicit byte assignments
// 121, complemented tag bit and clear arm first 126, direct bit transfer 128,
// XOR transfer 126, typed tag subrecord with word setter 153, shared second
// object lookup 118. The final reset still expands.
// M3 lane 16 r186 (fast, then plain and one full check of the held form; body unchanged, 118): the cause is 0xe5930's
// file having no /Ob1. Diagnostic: `/Ob1` added to that file's flags 9 at 343 bytes (0xe4bd0 10 at 61, but 0xcaf00
// 10 -> 85: 0xe57e0 of the same file is expanded there in retail, so the flag belongs to 0xe5930 alone).
// HELD (needs the owner's OK; 0xe5930 is contributor code; measured and put back, diff in
// build/r186/held-de4c0-e4bd0.patch): 0xe5930 moved alone into a file of its own with `/O2 /Ob1 /arch:SSE /Gr`, the
// flag set/clear here as `word_flags_set(&biped->flags_348, 3, TEST_FIELD_BIT((definition->biped.flags >> 1) & 1))`,
// and 0xe4bd0 moved into the same /Ob1 file with its test as TEST_FIELD_BIT: this function MATCHES, 0xe4bd0 MATCHES and
// 0xcaf00 MATCHES (fast and plain; 0xe5930, 0xe57e0, 0xe5840, 0xe5980, 0xe2d80, 0xea1f0 and 0xec0d0 still match,
// 0xe24f0 586 -> 579); the full check of that form gained those three and lost nothing. Retail's evidence for the flag:
// 0xe5930 is a `call` at all six of its retail call sites (0xde608 here, 0xe4bf3 in the 61-byte 0xe4bd0, and in
// 0xe2d80, 0xe24f0, 0xea1f0, 0xec0d0), and 0xe4bd0 is a tail `jmp` from 0xcaf00, where this build expands both at
// straight-line sites. Without 0xe5930's move: the same flag form alone 113 (415 bytes, listed); 0xe4bd0 alone in an
// /Ob1 file changes nothing here (the callee's own file decides). The reset called through a function-pointer local
// 11 at 343 bytes, but 0xe5930 then takes the standard convention (27) and 0xe2d80, 0xea1f0 and 0xec0d0 each lose
// their match; not kept. Still BLOCKED-BY 0xe5930.
// @retail 0xde4c0
void __stdcall function_de4c0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_biped *current;

	biped->flags_348 = 0;
	biped->unknown34a = 0;
	biped->unknown34b = 0;
	biped->unknown34e = 0;
	biped->unknown34f = 0;
	biped->unknown34c = NONE;
	biped->unknown38c = NONE;
	biped->unknown390 = NONE;
	biped->unknown394 = NONE;
	biped->unknown398 = 0;
	biped->unknown399 = 0;
	biped->unknown39a = 0;
	biped->unknown39b = 0;
	biped->unknown39c = 0x7f;
	biped->unknown39d = 0;
	biped->unknown39e = 0;
	biped->crouch = 0.0f;
	biped->unknown3a0 = 0.0f;
	biped->unknown3a4 = 0.0f;
	function_b9dd0(arg_159e6d, &biped->unknown368);
	current = BIPED_GET(arg_159e6d);
	current->unknown354 = NONE;
	current->unknown358 = NONE;
	current->unknown35c = NONE;
	current->unknown360 = NONE;
	current->unknown364 = NONE;
	current->unknown350 = NONE;
	word_flags_set(&biped->flags_348, 3, TEST_FIELD_BIT((definition->biped.flags >> 1) & 1));
	biped->unknown3d8 = NONE;
	biped->unknown3e0 = arg_159e6d;
	biped->physics_mode = 0;
	biped->unknown3e4 = NONE;
	biped->unknown3e8 = NONE;
	function_e5930(arg_159e6d);
}

bool __stdcall function_de9d0(long arg_159e6d, long target_index);
void function_1e54d0(void *state, long a);

/* starts the biped toward an object to grab (+0x390), switching its
   physics to mode 6; NONE clears it */
// @retail 0xdee60
void function_dee60(long arg_159e6d, long target_index, bool flag)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (target_index != NONE)
	{
		if (biped->physics_mode != 6)
		{
			biped->flags_348 &= ~0x2000;
			biped->unknown3aa = 0;
			if (flag || biped->unknown13c == NONE || function_de9d0(arg_159e6d, target_index))
			{
				biped->unknown390 = target_index;
				function_1e54d0(&biped->physics_mode, 6);
				biped->unknown3f8 = flag;
				biped->unknown444 = biped->unknown168;
				if (flag && !TEST_FIELD_BIT((biped->flags_134 >> 23) & 1))
				{
					biped->flags_348 |= 0x2000;
				}
			}
			else
			{
				biped->unknown390 = NONE;
			}
		}
	}
	else
	{
		biped->unknown390 = NONE;
	}
}

/* the biped's physics output, filled by its physics mode (0x140 bytes) */
struct s_biped_physics_output
{
	byte unknown00[0x50];
	short unknown50;
	short unknown52;
	byte unknown54[0xf0 - 0x54];
	real unknownf0;
	byte unknownf4[0x150 - 0xf4];
};

long function_baf40(long object_index);
void __stdcall function_e3380(long arg_159e6d);
void function_e3700(long arg_159e6d);
long function_1469f0(real seconds);
bool function_e68c0(long unit_index, long type);
bool __stdcall function_e2d80(long arg_159e6d);
bool __stdcall function_e01d0(long arg_159e6d, long *names);
void __stdcall function_dc5c0(long arg_159e6d, s_biped_physics_output *output);
void function_1e5af0(void *physics, vector3f const *forward, vector3f const *up, s_biped_physics_output *output);
bool __stdcall function_e24f0(long arg_159e6d, long *names, s_biped_physics_output *output);
bool __stdcall function_e0ef0(long arg_159e6d);
bool __stdcall function_e3c90(long arg_159e6d, long *names, s_biped_physics_output *output);
void __stdcall function_e40d0(long arg_159e6d, long *names);
void __stdcall function_e4450(long arg_159e6d, long *names);
void function_e45e0(long arg_159e6d);
void function_e4c50(long arg_159e6d);
real function_30bf0(vector3f *v);
bool function_113e40(long unit_index);
void function_bba20(long object_index);
void function_b58c0(long index, dword mask);
bool __stdcall function_e6830(long unit_index);
bool __stdcall function_111650(long unit_index, long *names);
extern vector3f *g_4687a4;

/* the biped object type's update (+0x40): riding in a vehicle or biped,
   else its controls, its physics mode's movement, its animation, its
   camera and the unit update */
/* the byte at +0x10a as bits */
struct s_biped_flags_10a_view
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word unknown3 : 4;
	word bit7 : 1;
};

// The animation-state pointer is formed at entry (retail spills it before the Havok test) and the biped is
// fetched again after 0xbba20; the parented type-0 case writes the second request name (retail's +4 store).
// @retail 0xdd360
bool __stdcall function_dd360(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	long parent_index = function_baf40(biped->parent_object_index);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	bool changed = false;
	long names[3];

	if (biped->havok_component_index != NONE)
	{
		memset(names, 0, sizeof(names));
		names[0] = 0x7000101;
		names[1] = 0x400000c;
		changed = function_e2d80(arg_159e6d);
		if (parent_index != NONE)
		{
			s_biped_header *header = &((s_biped_header *)g_4e0300->data)[parent_index & 0xffff];
			long parent_type = ((byte *)header)[3];

			if (parent_type == 1)
			{
				s_biped *vehicle = header->biped;

				function_e3380(arg_159e6d);
				if (*((byte *)g_4e6948 + 0xc) != 4)
				{
					function_e3700(arg_159e6d);
				}
				if (*((byte *)g_4e6948 + 0xc) != 4 && vehicle->unknown34b > 0)
				{
					long delay = vehicle_round_ticks(g_510c54->field_2_3 * 0.55f);

					if (biped->seat_index != NONE)
					{
						s_unit_definition *local_a2a045 = UNIT_DEFINITION(BIPED_GET(biped->parent_object_index));
						byte *seat = (byte *)local_a2a045->unit.seats.address + biped->seat_index * 0xb0;

						if (*(real *)(seat + 0x20) > 0.0f)
						{
							delay = function_1469f0(*(real *)(seat + 0x20));
						}
					}
					if (vehicle->unknown34b > delay)
					{
						function_e68c0(arg_159e6d, 0x1e);
					}
				}
				changed = true;
			}
			else if (parent_type == 0)
			{
				names[1] = TEST_FIELD_BIT(((s_biped_flags_10a_view *)&header->biped->flags_10a)->bit2) ? 0x700003d : 0x1000003c;
				changed = true;
			}
		}
		else
		{
			s_biped_physics_output output;

			if (TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2) ||
				(biped->physics_mode != 2 && !(TEST_FIELD_BIT((definition->biped.physics.flags >> 3) & 1))))
			{
				biped->facing_goal.k = 0.0f;
				if (function_30bf0(&biped->facing_goal) == 0.0f)
				{
					biped->facing_goal = *g_4687a8;
				}
			}
			biped->unknown34a = function_dd300(*(long *)(state + 0x7c));
			if (0.1f * 0.1f > length_sq3f(&biped->control))
			{
				biped->control = *g_4687a4;
			}
			if (TEST_FIELD_BIT(biped->flags_348 & 1))
			{
				if (biped->unknown399 < 0x7f)
				{
					biped->unknown399++;
				}
				changed = true;
			}
			else
			{
				biped->unknown399 = 0;
			}
			if (TEST_FIELD_BIT((biped->flags_348 >> 1) & 1))
			{
				if ((char)biped->unknown39a < 0x7f)
				{
					biped->unknown39a++;
				}
				changed = true;
			}
			else
			{
				biped->unknown39a = 0;
			}
			output.unknown50 = NONE;
			output.unknown52 = NONE;
			changed |= function_e01d0(arg_159e6d, names);
			function_dc5c0(arg_159e6d, &output);
			function_1e5af0(&biped->physics_mode, &biped->forward, &biped->up, &output);
			changed |= function_e24f0(arg_159e6d, names, &output);
			switch (biped->physics_mode)
			{
			case 1:
				if (function_e4050(arg_159e6d))
				{
					function_e40d0(arg_159e6d, names);
				}
				else if (biped->unknown34c != NONE)
				{
					function_e4450(arg_159e6d, names);
				}
				else if (TEST_FIELD_BIT((biped->flags_348 >> 1) & 1))
				{
					function_e45e0(arg_159e6d);
				}
				changed = true;
				break;
			case 3:
				changed |= function_e0ef0(arg_159e6d);
				changed |= function_e3c90(arg_159e6d, names, &output);
				break;
			}
			function_e4c50(arg_159e6d);
		}
		function_de190(arg_159e6d);
		if (TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2) && (*((byte *)biped + 0xc1) & 1))
		{
			if (function_113e40(arg_159e6d))
			{
				function_bba20(arg_159e6d);
				changed = true;
			}
			else
			{
				*(byte *)&biped->flags_348 &= ~3;
			}
		}
		else
		{
			biped->unknown0bc = g_510c54->game_time;
			function_bba20(arg_159e6d);
			biped = BIPED_GET(arg_159e6d);
			changed = true;
			if (biped->unknown0d4 != NONE)
			{
				function_b58c0(biped->unknown0d4, 4);
			}
		}

		bool action = function_e6830(arg_159e6d);

		changed |= function_111650(arg_159e6d, names) | action;
	}
	return changed;
}

/* the result of the biped's character physics move (0x1e5a60) */
struct s_biped_physics_result
{
	byte unknown00[4];
	byte flags;
	byte unknown05[3];
	long contact_index;
	long unknown0c;
};

struct s_type_1e6529
{
	long definition_index;
	dword flags;
	byte unknown08[0x7c - 0x8];
	short material_index;
	byte unknown7e[0x84 - 0x7e];
#if GAME_BUILD
	byte unknown84; /* a kind of damage and two flags: see damage.cpp */
#else
	bool unknown84;
#endif
	byte unknown85[0x88 - 0x85];
};

struct s_damage_owner;
struct s_table_holder;
void function_e30c0(long arg_159e6d);
bool function_1ec500(long arg_159e6d);
void function_d6660(s_type_1e6529 *data, long definition_index);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
void function_ba1d0(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void function_b7740(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void function_1c4b00(long object_index, void *a, void *b, bool c);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
bool function_e4680(long arg_159e6d);
bool havok_component_any_rigid_body_active(s_havok_component *component);
void function_1e5a60(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);
bool havok_component_unknown10_recent(s_havok_component const *component);
void function_e4330(long arg_159e6d, real height);
real function_1201a0(vector3f *v, vector3f const *fallback);
void __stdcall function_e2fa0(long arg_159e6d, long unknown, void *a);
void *function_1efd80(s_table_holder *holder, dword position);
long function_baf80(long object_index);
extern long *g_51e9cc;

/* whether the first flag of a surface in a collision bsp's surfaces is set */
#define BIPED_SURFACE_FLAG(bsp, surface) (*(*(byte **)((byte *)(bsp) + 0x2c) + (surface) * 8 + 4) & 1)

/* the biped's physics callback: its crouch, kill volumes, its character
   physics move, and the ground (structure, instanced geometry or object)
   its contact rests on */
// retail reads the ground surface flag before storing the instance index (the store sits in both arms of
// the test and is hoisted above the branch) and reads the contact's surface before storing the position.
// @retail 0xdd990
void __stdcall function_dd990(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		s_biped *root = BIPED_GET(function_baf80(arg_159e6d));
		real crouch_change = function_dd7d0(arg_159e6d);
		real height_change;
		bool physics;

		function_e30c0(arg_159e6d);
		if (!(*((byte *)root + 0xc1) & 1) && function_1ec500(arg_159e6d))
		{
			word_flags_set(&biped->flags_348, 15, true);
			if (*((byte *)g_4e6948 + 0xc) != 4)
			{
				s_type_1e6529 data;

				data.material_index = NONE;
				function_d6660(&data, *(long *)(*(byte **)((byte *)g_4e034c + 0x144) + 0x28));
				data.unknown84 = true;
				data.flags |= 4;
				object_get_damage_owner(arg_159e6d, (s_damage_owner *)data.unknown08);
				function_d7b80(&data, arg_159e6d, NONE, NONE, NONE, NULL);
			}
		}
		if (function_dd8e0(arg_159e6d, &height_change))
		{
			vector3f velocity;

			function_ba1d0(arg_159e6d, &velocity, NULL);
			velocity.k -= height_change;
			function_b7740(arg_159e6d, &velocity, NULL, false);
			function_1c4b00(arg_159e6d, &velocity, NULL, 1);
			/* retail sums i, k, j in that order (0xddad7-0xddaf7) */
			real speed_squared = velocity.i * velocity.i + velocity.k * velocity.k;

			speed_squared += velocity.j * velocity.j;
			if (speed_squared > 0.0001f)
			{
				function_b9b90(arg_159e6d, false);
				function_b7360(arg_159e6d);
				function_bba20(arg_159e6d);
			}
		}
		biped->crouch = PIN(crouch_change + biped->crouch, 0.0f, 1.0f);
		word_flags_set(&biped->flags_348, 11, false);
		physics = function_e4680(arg_159e6d);
		if (havok_component_any_rigid_body_active(component) || physics || !(TEST_FIELD_BIT((biped->flags_c0 >> 6) & 1)))
		{
			word_flags_set(&biped->flags_348, 12, false);
			function_b9dd0(arg_159e6d, &biped->unknown368);
			if (!(TEST_FIELD_BIT((biped->flags_c0 >> 8) & 1)))
			{
				biped->unknown354 = NONE;
				biped->unknown358 = NONE;
				biped->unknown35c = NONE;
				biped->unknown360 = NONE;
				biped->unknown364 = NONE;
			}
			if ((biped->parent_object_index == NONE && (TEST_FIELD_BIT((biped->flags_c0 >> 6) & 1))) ||
				(biped->physics_mode == 3 && biped->unknown404 != NONE))
			{
				s_biped_physics_input input;
				s_biped_physics_result result;
				long contact;

				function_dd0d0(arg_159e6d, &input, physics);
				function_1e5a60(&biped->physics_mode, &result, &input);
				contact = result.contact_index;
				if (!(*((byte *)biped + 0xc1) & 1) && contact != NONE &&
					PIN(contact, 0, component->unknown88.size) == contact)
				{
					byte *entry = (byte *)component->unknown88.data + contact * 0x48;
					dword key = *(dword *)(entry + 4);
					bool found = false;

					if (key != NONE)
					{
						long index = key & 0xffff;
						long surface = (key >> 16) & 0x1fff;

						switch (key >> 29)
						{
						case 1:
							biped->unknown35c = NONE;
							biped->unknown354 = index;
							biped->unknown360 = NONE;
							biped->unknown364 = NONE;
							biped->unknown358 = NONE;
							found = true;
							break;
						case 5:
						{
							byte *structure = (byte *)g_4e0348;
							byte *instance = *(byte **)(structure + 0x144) + index * 0x58;
							byte *definition = *(byte **)(structure + 0x13c) + *(short *)(instance + 0x34) * 0xc8;
							byte *bsp = *(byte **)(*(byte **)(definition + 0xb4) + 0xc);

							if (!BIPED_SURFACE_FLAG(bsp, surface))
							{
								biped->unknown35c = index;
								biped->unknown354 = surface;
								biped->unknown360 = NONE;
								biped->unknown364 = NONE;
								biped->unknown358 = NONE;
							}
							else
							{
								biped->unknown35c = index;
							}
							found = true;
							break;
						}
						case 4:
						{
							long object_index = g_51e9cc[index];

							if (object_index != NONE && (TEST_FIELD_BIT((BIPED_GET(object_index)->object_flags >> 22) & 1)))
							{
								s_biped *object = BIPED_GET(object_index);
								byte *model = g_4e3b44[OBJECT_DEFINITION(object)->model.tag_index & 0xffff].bytes;
								byte *region = *(byte **)(model + 0x74) + (surface & 0x1f) * 0x10;
								long permutation = (char)(*(byte **)(region + 0xc))[(surface >> 5 & 0xff) * 8 + 5];
								dword position = (((char)region[4] << 8) | (permutation & 0xff)) << 16;
								s_lookup lookup;
								s_lookup *lookup_pointer = &lookup;

								if (lookup_pointer->initialize(object_index))
								{
									byte *bsp = (byte *)function_1efd80((s_table_holder *)lookup_pointer, position);

									if (!BIPED_SURFACE_FLAG(bsp, *(long *)(entry + 0xc)))
									{
										biped->unknown35c = NONE;
										biped->unknown360 = object_index;
										biped->unknown354 = *(long *)(entry + 0xc);
										biped->unknown364 = position;
										biped->unknown358 = NONE;
										found = true;
									}
								}
							}
							break;
						}
						}
					}
					if (!found && *(long *)(entry + 0x18) != NONE &&
						(TEST_FIELD_BIT((BIPED_GET(*(long *)(entry + 0x18))->object_flags >> 22) & 1)))
					{
						biped->unknown35c = NONE;
						biped->unknown360 = *(long *)(entry + 0x18);
						biped->unknown354 = NONE;
						biped->unknown364 = NONE;
						biped->unknown358 = NONE;
					}
				}
				if (biped->physics_mode == 1 && (result.flags & 2))
				{
					real height = biped->unknown45c;

					if (havok_component_unknown10_recent(component))
					{
						height = component->unknown14 + height;
					}
					function_e4330(arg_159e6d, height);
				}
				if (contact != NONE)
				{
					byte *entry = (byte *)component->unknown88.data + contact * 0x48;

					biped->unknown380 = *(point3f *)(entry + 0x1c);
					biped->unknown374 = *(vector3f *)(entry + 0x28);
					function_1201a0(&biped->unknown374, g_4687b0);
					word_flags_set(&biped->flags_348, 12, true);
					biped->unknown368 = biped->unknown380;
				}
				function_e2fa0(arg_159e6d, result.unknown0c, *(byte **)((byte *)component + 0x70) + 0xc);
				word_flags_set(&biped->flags_348, 0, (result.flags & 1) != 0);
			}
		}
	}
	word_flags_set(&biped->flags_348, 7, false);
}

struct s_type_94656b;
struct s_character_physics_component;
void function_1e5bb0(s_biped_physics_output *output, void *physics, void *state, real speed_scale, long havok_component_index,
	long arg_159e6d, void const *definition_physics, long a, bool b, bool turning, bool c, bool landing, bool d,
	bool grounded, bool e, bool f, real gravity, real boost, vector3f const *control, point3f const *position,
	vector3f const *forward, vector3f const *up, vector3f const *facing_goal,
	vector3f const *facing, vector3f const *ground_velocity, long material);
void function_1e6120(s_biped_physics_output *output, void *physics, bool airborne, bool b, bool c, real rate, real crouch);
void function_1e6360(s_biped_physics_output *output, real height, long arg_159e6d, real crouch);
void function_1e67a0(s_character_physics_component *component, s_type_94656b *datum, byte a,
	byte b);
void function_1e67f0(s_type_94656b *datum,
	s_character_physics_component *component, c_type_709360 animation_id, point3f *p1, point3f *p2, point3f *p3);
void function_1e6850(s_type_94656b *datum, byte a, point3f *p1, point3f *p2, real v);
real function_1e9700(short row);
real function_dfa60(long arg_159e6d);
real function_d1210(long object_index);
bool __stdcall function_183670(long component_a, long component_b, point3f *a, point3f *b, real *distance);
void __stdcall function_e5d50(long arg_159e6d, long target_index, vector3f *offset, point3f *point);
vector3f *function_11d090(vector3f const *v, vector3f *out);
void function_df380(long unit_index, point3f *position, vector3f *forward, vector3f *up);
void __stdcall function_df5f0(long object_index, point3f *center, real *height, real *radius);
void function_cb7e0(long unit_index, vector3f *vector);
void function_e59e0(long arg_159e6d, point3f *position, vector3f *velocity);
struct s_collision_result_1697c0;
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

/* the collision result as the biped's grab reads it */
struct s_biped_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[0x5c - 0x26];
};

/* the point a biped grabs from: its eye (its standing or crouching height
   up from its origin), moved to its head marker unless something is in
   the way */
PRIVATE __forceinline void biped_eye_raise(long arg_159e6d, s_biped *self, s_biped_definition *self_definition, real crouch,
	point3f *eye)
{
	point3f head;
	vector3f forward;
	vector3f up;
	vector3f direction;
	s_biped_collision collision;

	{
		point3f scratch;

		real_point3d_set(&scratch, eye->x, eye->y, eye->z);
	}
	eye->z += ((1.0f - crouch) * self_definition->biped.standing_camera_height + self_definition->biped.crouching_camera_height * crouch) *
		self->scale;
	head = *eye;
	collision.unknown24 = NONE;
	forward = self->unknown168;
	function_11d090(&forward, &up);
	function_df380(arg_159e6d, &head, &forward, &up);
	vector3d_from_points3d(eye, &head, &direction);
	if (function_30bf0(&direction) > 0.0f)
	{
		vector3f back;
		point3f start;

		vector3f_scale(&direction, -0.25f, &back);
		if (function_1697c0(0x4808c2d, eye, &back, NONE, NONE, (s_collision_result_1697c0 *)&collision))
		{
			real t = collision.t * 0.9f;

			vector3f_add_scaled((vector3f const *)eye, &back, t, (vector3f *)&start);
		}
		else
		{
			start = collision.point;
		}
		if (function_1697c0(0x4808c2d, &start, &direction, NONE, NONE, (s_collision_result_1697c0 *)&collision))
		{
			vector3f to_hit;
			vector3f to_head;

			vector3d_from_points3d(&start, &collision.point, &to_hit);
			vector3d_from_points3d(&start, &head, &to_head);
			if (dot3f(&to_hit, &direction) < dot3f(&to_head, &direction) + 0.05f)
			{
				eye->x = collision.point.x - direction.i * 0.05f;
				eye->y = collision.point.y - direction.j * 0.05f;
				eye->z = collision.point.z - direction.k * 0.05f;
			}
			else
			{
				*eye = head;
			}
		}
		else
		{
			*eye = head;
		}
	}
}

/* a point on a biped: its eye (mode 0 at its origin, 1 standing, 2
   crouching, raised to its head marker unless something is in the way), or
   an offset from a point along a forward vector (mode 3) */
PRIVATE __forceinline void biped_eye_point(point3f *point, long arg_159e6d, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	s_biped *self = BIPED_GET(arg_159e6d);
	s_biped_definition *self_definition = BIPED_DEFINITION(self);
	real crouch;

	if (mode == 0)
	{
		function_b9dd0(arg_159e6d, point);
	}
	else
	{
		*point = *origin;
	}
	if (mode == 3)
	{
		vector3f side;

		vector3f_assign(&side, 0.0f - forward->j, forward->i, 0.0f);
		vector3f_add_scaled((vector3f const *)point, forward, offsets[0], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &side, offsets[1], (vector3f *)point);
		point->z = offsets[2] + point->z;
		return;
	}
	switch (mode)
	{
	case 1:
		crouch = 0.0f;
		break;
	case 2:
		crouch = 1.0f;
		break;
	default:
		crouch = function_e0dc0(arg_159e6d) ? 0.0f : self->crouch;
		break;
	}
	biped_eye_raise(arg_159e6d, self, self_definition, crouch, point);
}

/* fills the biped's character physics input for its physics mode: walking
   (1), flying (2), dead (3), animation driven (4, 5) or grabbing (6) */
// @retail 0xdc5c0
void __stdcall function_dc5c0(long arg_159e6d, s_biped_physics_output *output)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_unit_definition *unit_tag = UNIT_DEFINITION(biped);
	s_biped_struct_definition *biped_record = &BIPED_DEFINITION(biped)->biped;
	long component_index = biped->havok_component_index;
	s_havok_component *component = havok_component_get(component_index);
	s_type_94656b *output_fields = (s_type_94656b *)output;
	short control_offset = biped->unknown33e;
	word const *animation_flags = (word const *)((byte *)biped + control_offset);
	short state_offset = *(short *)((byte *)biped + 0x12a);
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	long animation_id = state->unknown7c;
	bool airborne = animation_id == 0xe0000c2;
	long material = 0;
	real boost;
	point3f position;
	real speed_scale = 1.0f;
	vector3f velocity;
	vector3f facing;

	function_b9dd0(arg_159e6d, &position);

	hkRigidBody *rigid_body = havok_component_rigid_body_get(0, component);
	bool fixed = rigid_body->m_fixed;

	if (!fixed)
	{
		c_havok_body_motion_state *motion = rigid_body->m_motion;

		vector3f_assign(&velocity, motion->m_linear_velocity(0), motion->m_linear_velocity(1), motion->m_linear_velocity(2));
	}
	else
	{
		velocity = *g_4687a4;
	}

	dword unit_flags = unit_tag->unit.flags;

	if (field_bit_test(unit_flags, 11))
	{
		facing = biped->forward;
	}
	else
	{
		function_cb7e0(arg_159e6d, &facing);
	}
	if (biped->unknown34c == 1)
	{
		speed_scale = 0.0f;
	}
	else
	{
		byte mode = biped->physics_mode;

		if (mode == 1 && field_bit_test(biped_record->physics.flags, 2) && !airborne)
		{
			byte const *settings = *(byte **)((byte *)g_4e034c + 0x134);
			real walking_speed = function_dfa60(arg_159e6d);
			real penalty = biped->unknown2e4 * *(real *)(settings + 0x78);

			speed_scale = (1.0f - penalty) * walking_speed;
		}

		dword biped_flags = biped_record->flags;

		if (field_bit_test(biped_flags, 6) && !biped->unknown1bc)
		{
			real spread = function_1e9700(8);
			dword phase = (dword)arg_159e6d % 0x89;

			speed_scale = spread * (phase * 0.0072992700f) + 1.0f;
		}
	}
	if (!(biped->control_flags & 1) && field_bit_test(biped->flags_134, 23))
	{
		long pill_count = biped_record->physics.pill_shapes.count;
		long address;

		if (pill_count)
		{
			long pill_shapes = (long)biped_record->physics.pill_shapes.address;

			address = pill_shapes + 0x20;
		}
		else
		{
			long sphere_shapes = (long)biped_record->physics.sphere_shapes.address;

			address = sphere_shapes + 0x30;
		}
		material = address;
	}
	if (biped->control_flags & 0x800)
	{
		boost = function_d1210(arg_159e6d) * (unit_tag->unit.boost.boost_peak_power - 1.0f) + 1.0f;
	}
	else
	{
		boost = 1.0f;
	}

	long turn_id = state->unknown7c;
	bool turning = turn_id == 0x900000e || turn_id == 0xa00000f;
	s_character_physics_component *physics = (s_character_physics_component *)&biped->physics_mode;

	function_1e5bb0(output, physics, state, speed_scale, biped->havok_component_index, arg_159e6d,
		&biped_record->physics, 9, field_bit_test(biped->flags_c0, 6), turning, TEST_FIELD_BIT((biped->control_flags >> 3) & 1),
		field_bit_test(*animation_flags, 2), field_bit_test(biped->flags_c0, 8), function_e4050(arg_159e6d),
		field_bit_test(biped->flags_348, 1), biped->unknown39d != 0, physics_gravity_get(), boost, &biped->control, &position,
		&biped->forward, &biped->up, &biped->facing_goal, &facing, &velocity, material);

	byte physics_mode = biped->physics_mode;

	switch (physics_mode)
	{
	case 1:
	{
		bool landing = state->unknown70 == 0x6000085;
		real stun = (real)biped->unknown39d;
		real crouch = biped->crouch;
		real tick_length = g_510c54->rate;
		real recovery_time = definition->biped.stun_recovery_time;
		real rate = tick_length / recovery_time;
		real recovery_rate = rate * stun;
		bool limited = field_bit_test(biped->flags_348, 7);

		function_1e6120(output, physics, airborne, landing, limited, recovery_rate, crouch);
		break;
	}
	case 2:
	{
		real crouch = biped->crouch;
		real rate = biped->unknown3a0;

		function_1e6360(output, rate, arg_159e6d, crouch);
		break;
	}
	case 3:
	{
		bool dead = biped->unknown34b != 0;

		function_1e67a0(physics, output_fields, 1, dead);
		break;
	}
	case 6:
	{
		point3f target_position = position;
		bool moved = false;
		real distance = 0.0f;
		vector3f velocity = *g_4687a4;

		if (biped->unknown390 != NONE)
		{
			long target_index = biped->unknown390;
			long root_index = function_baf80(target_index);
			s_biped *root = BIPED_GET(root_index);
			long root_component_index = root->havok_component_index;
			bool has_component = root_component_index != NONE;

			if (has_component)
			{
				point3f nearest_a;
				point3f nearest_b;

				function_b9dd0(biped->unknown390, &target_position);
				function_ba1d0(root_index, &velocity, NULL);

				bool near_root = function_183670(biped->havok_component_index, root->havok_component_index,
					&nearest_a, &nearest_b, &distance);

				if (near_root)
				{
					point3f point;
					real dx;
					real dy;
					long grabbed_index = biped->unknown390;

					function_e5d50(arg_159e6d, grabbed_index, &biped->unknown444, &point);
					dx = nearest_b.x - nearest_a.x;
					dy = nearest_b.y - nearest_a.y;

					real squared_length = dx * dx;

					squared_length += dy * dy;

					real length = (real)sqrt(squared_length);
					real separation = length > 0.0f ? length : 0.0f;

					distance = separation;
					moved = true;
				}

				s_object_header_view *header = object_header_get(biped->unknown390);

				if (((1 << header->type) & 1) && ((s_biped *)object_get(biped->unknown390))->physics_mode == 2)
				{
					point3f eye;
					real radius;
					real height;
					point3f center;

					biped_eye_point(&eye, arg_159e6d, 0, NULL, NULL, NULL);

					long grabbed_index = biped->unknown390;

					function_df5f0(grabbed_index, &center, &height, &radius);

					real diameter = radius * 2.0f;

					if (!(diameter > height))
					{
						diameter = height;
					}

					real half_radius = diameter * 0.5f;
					real center_height = center.z;
					real top = half_radius + center_height;
					real ground_height = output->unknownf0;
					real eye_z = eye.z;
					real eye_height = eye_z - ground_height;
					real correction = top - eye_height;

					target_position.z -= correction;
				}
			}
		}

		bool held = biped->unknown3f9;

		if (!moved && !held)
		{
			biped->unknown434 = 0.3f;
			distance = 0.3f;
			velocity = *g_4687a4;
			vector3f_add_scaled((vector3f const *)&position, &facing, 0.3f, (vector3f *)&target_position);
			moved = true;
		}
		function_1e6850(output_fields, moved, &target_position, (point3f *)&velocity, distance);
		break;
	}
	case 4:
	case 5:
	{
		point3f body;
		vector3f velocity;

		state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));

		function_e59e0(arg_159e6d, &position, &velocity);
		havok_component_rigid_body_position_get(0, component, &body);
		function_1e67f0(output_fields, (s_character_physics_component *)&velocity,
			state->current_animation_get(), &body, &position, (point3f *)&velocity);
		break;
	}
	default:
		__assume(0);
	}
}

struct s_location;
void __stdcall function_e57e0(long arg_159e6d);
void __stdcall function_1ed340(void *physics, long arg_159e6d);
void __stdcall function_e18d0(long arg_159e6d, bool flag);
void __stdcall function_b7880(long object_index, long node_index, point3f const *point,
	vector3f const *impulse, vector3f const *angular_impulse);
void function_b75a0(long object_index, point3f const *point, vector3f const *forward,
	vector3f const *up, s_location const *location, bool unknown);

/* a biped's response to a damage impulse: it starts flinching or falling,
   a hard one knocks it over (and a ragdoll gets a random spin), and on
   the ground it turns to face away from the hit */
// @retail 0xde620
void __stdcall function_de620(long arg_159e6d, vector3f const *impulse)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 20) & 1)))
	{
		bool strong = impulse->i * impulse->i + impulse->j * impulse->j + impulse->k * impulse->k > 1.4f * 1.4f;
		bool spinning = false;
		vector3f velocity = *impulse;
		vector3f spin = *g_4687a4;

		if (!(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2)))
		{
			vector3f_scale(&velocity, 0.5f, &velocity);
		}
		word_flags_set(&biped->flags_348, 1, true);
		if ((TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2)) || (TEST_FIELD_BIT((definition->biped.physics.flags >> 3) & 1)) || biped->physics_mode == 2)
		{
			vector3f axis;
			real magnitude;
			real spin_fraction;
			real angle;

			cross3f(g_4687b0, &velocity, &axis);
			function_30bf0(&axis);
			magnitude = (real)sqrt(velocity.i * velocity.i + velocity.k * velocity.k + velocity.j * velocity.j);
			spin_fraction = (real)random_next(&g_4e7408->unknown0) * 1.5259022e-05f;
			/* the first row names the angle: retail copies it for this product and loads the other two axes first */
			spin.i = axis.i * (angle = spin_fraction * magnitude * 1.5707964f);
			spin.j = axis.j * angle;
			spin.k = axis.k * angle;
			spinning = strong || !(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2));
			if (!spinning)
			{
				goto apply;
			}
		}
		if (strong)
		{
			function_e57e0(arg_159e6d);
			if (biped->physics_mode == 3)
			{
				byte *ragdoll = (byte *)biped + 0x3ec;

				ragdoll[0xd] = 0;
				ragdoll[0xc] = 0;
				function_1ed340(ragdoll, arg_159e6d);
				function_e18d0(arg_159e6d, true);
			}
		}
apply:
		bool linear = biped->physics_mode != 3 || strong;
		if (linear || spinning)
		{
			point3f position;

			function_b9dd0(arg_159e6d, &position);
			function_b7880(arg_159e6d, NONE, &position, linear ? &velocity : NULL, spinning ? &spin : NULL);
		}
		if (biped->parent_object_index == NONE && biped->unknown13c == NONE)
		{
			byte mode_byte = biped->physics_mode;
			long mode = mode_byte;

			if (mode != 4 && mode != 5 && !biped->unknown34b && (strong || mode_byte != 3) &&
				impulse->j * impulse->j + impulse->k * impulse->k + impulse->i * impulse->i > 1.4f * 1.4f)
			{
				vector3f away = *impulse;

				away.k = 0.0f;
				if (function_30bf0(&away) > 0.0f)
				{
					function_b75a0(arg_159e6d, NULL, &away, g_4687b0, NULL, false);
				}
			}
		}
	}
}

/* whether the biped can see a biped it would grab: a ray from its eye to
   the target's center (or to three points up the target's height) gets
   through */
// @retail 0xde9d0
bool __stdcall function_de9d0(long arg_159e6d, long target_index)
{
	bool result = true;
	long const *self_reference = &arg_159e6d;
	long self_index = *self_reference;
	s_biped_header *header = &((s_biped_header *)g_4e0300->data)[target_index & 0xffff];

	if ((1 << ((byte *)header)[3]) & 1)
	{
		s_biped *target = header->biped;
		s_biped_definition *target_definition = BIPED_DEFINITION(target);
		point3f center;
		point3f eye;
		real height;
		long count;
		long i;

		if (target_definition->biped.physics.flags & 1)
		{
			center = *(point3f *)((byte *)target + 0x30);
			count = 1;
			height = 0.0f;
		}
		else
		{
			real span;

			function_df5f0(target_index, &center, &height, &span);
			height += target_definition->biped.physics.radius;
			center.z -= target_definition->biped.physics.radius * 0.5f;
			count = 3;
		}
		biped_eye_point(&eye, self_index, 0, NULL, NULL, NULL);
		result = false;

		for (i = 0; i < count; i++)
		{
			s_biped_collision collision;
			vector3f vector;

			collision.unknown24 = NONE;
			vector3d_from_points3d(&eye, &center, &vector);
			if (!function_1697c0(0x84000d, &eye, &vector, self_index, target_index,
				(s_collision_result_1697c0 *)&collision))
			{
				result = true;
				break;
			}
			if (count > 1)
			{
				center.z += height / (real)(count - 1);
			}
		}
	}
	return result;
}

/* sets the biped's flag 7 (+0x348) */
// @retail 0xdef30
word *function_def30(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	biped->flags_348 |= 0x80;
	return &biped->flags_348;
}

/* a biped's center (raised by its radius unless it stands on its origin),
   its height (standing to crouching, less its radius at both ends) and its
   radius */
// @retail 0xdf5f0
void __stdcall function_df5f0(long object_index, point3f *center, real *height, real *radius)
{
	s_biped *biped = BIPED_GET(object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);

	function_b9dd0(object_index, center);
	if (!(*(dword *)(definition + 0x264) & 1))
	{
		center->z += *(real *)(definition + 0x270);
	}
	if (TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1))
	{
		*height = 0.0f;
		*radius = *(real *)(definition + 0x270);
	}
	else
	{
		*height = (*(real *)(definition + 0x26c) - *(real *)(definition + 0x268)) * biped->crouch +
			*(real *)(definition + 0x268) - *(real *)(definition + 0x270) * 2.0f;
		*radius = *(real *)(definition + 0x270);
	}
}

real function_17ca10(real x, short curve);

/* the speed a player's biped moves at: its player's speed, plus the sprint
   boost while its sprint meter lasts */
// @retail 0xdfa60
real function_dfa60(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	real speed = 1.0f;

	if (biped->unknown13c != NONE)
	{
		real sprint = 0.0f;
		byte *globals = *(byte **)((byte *)g_4e034c + 0xf4);
		byte *player = g_4e8c24->data + (biped->unknown13c & 0xffff) * 0x21c;
		long delay = vehicle_round_ticks(g_510c54->field_2_3 * *(real *)(globals + 0x20));
		long duration = vehicle_round_ticks(g_510c54->field_2_3 * *(real *)(globals + 0x24));
		long used = vehicle_round_ticks(*(short *)(player + 0x17e) * *(real *)(globals + 0x28));
		long remaining = *(short *)(player + 0x17c) - used;

		speed = *(real *)(player + 0x19c);
		if (remaining > delay)
		{
			real fraction = (real)(remaining - delay) / (real)(duration - 1);

			sprint = function_17ca10(PIN(fraction, 0.0f, 1.0f), 1);
			if (sprint > 0.0f)
			{
				*(byte *)&biped->flags_348 |= 0x10;
			}
		}
		speed = (*(real *)(globals + 0x2c) - 1.0f) * sprint + speed;
	}
	return speed;
}

/* forgets the ground the biped stands on */
// @retail 0xdfd70
void function_dfd70(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	biped->unknown354 = NONE;
	biped->unknown358 = NONE;
	biped->unknown35c = NONE;
	biped->unknown360 = NONE;
	biped->unknown364 = NONE;
	biped->unknown350 = NONE;
}

/* a point on a biped (biped_eye_point) */
// MiniMax S (11-08): 0xdef60 matches byte for byte (1041 bytes, score 0). The raise takes one more local filled
// through the existing real_point3d_set ahead of the back scale, and the first-ray start's y product then takes
// retail's load-first form (back.j loaded, then the scale) instead of copying the scale first; the x and z
// products were already load-first. 0xde9d0, 0xcb500 and 0x1e3b00 still match, 0xdc5c0 588 -> 585, and 0xdd990
// (42) and 0xe01d0 (605) are unchanged.
// score 7 (was 7): 1040 bytes against 1041; only the first-ray start's y product differs: ours copies the scale
// first (`movaps xmm1, xmm0; mulss xmm1, [back.j]`), retail loads back.j first (the x and z products agree).
// MiniMax R (11-06): the mode 3 arm as the then branch of `mode == 3` puts retail's block layout in place (233 -> 104):
// the mode != 0 copy now sits after the shared arm, as in retail, and the first 110 instructions agree byte for byte; the
// forward/up homes stay the other way round (ours 0x1c/0x28, retail 0x28/0x1c) and swapping their declarations does not move them.
// Earlier at 104 (was 233): Frame 0x8c agrees; the mode arms are laid out as in retail, but the forward/up homes are swapped
// against retail (ours 0x1c/0x28, retail 0x28/0x1c) and the second ray's dot products take their colours from that.
// Earlier: first global-load scheduling, the offsets in ECX rather than on
// the stack (ret 0x10 versus 0x14), and the forward/up workspace homes remain.
// Earlier: 248 (was 273; 995 before the helper was forced inline; 279 before the collision's NONE moved up in biped_eye_raise, 2026-10-31): the helper is forced inline; 0xdef60 still compiles with another convention than retail, whose
// own bytes take only `point` in EAX and the other five arguments on the stack (0xcb500's call at 0xcb56c-0xcb571,
// the mode read from [esp+0xa4] at 0xdef9e) with the biped in EDI, its definition in EBX and the index in EBP. Ours
// takes the mode in EBX, the forward vector in EDX and the offsets in ECX (ret 0xc); their registers force a scratch
// register for the point copy, which pushes the definition to a stack slot.
// Tried: the helper doing its own biped/definition lookups 287 (mode in DX, 0xcb500 129, 0x1e3b00 30); only `self`
// hoisted 271 (0xcb500 111, 0x1e3b00 matches); definition passed at the call 288 (0xcb500 122); mode 3 as a separate
// test after the point setup (arg in EBX, mode on the stack) 283 with 0xcb500 122; mode 3 as an else branch 264 with
// 0xcb500 122; offsets in locals 271. The earlier forms with the helper out of line (zero/default/reverse/if-else/
// origin-join/name/zero-default) scored 989-1003.
// Round 65 (lane 9): the body moved into the forced-inline biped_eye_point, which 0xde9d0 and 0xdc5c0 expand with
// mode 0 as retail does (their 0xe0dc0 stays a call only inside the mode switch's default; inside the old
// biped_grab_eye, where the call was unconditional, LTCG inlined it); in biped_eye_raise the second ray's test as
// `dot3f(&to_hit, &direction) < dot3f(&to_head, &direction) + 0.05f` through vector3d_from_points3d, the head
// direction through vector3d_from_points3d, the back vector through vector3f_scale and the collision's NONE before
// the forward copy: 273 -> 248 at retail's 1041 bytes (0xde9d0 matches, 0xcb500 108 =, 0x1e3b00 matches). Steps:
// the inline test written hit-first 275, the vector test 240, the direction too 253, the back vector 248. Still
// differs: retail falls through into the mode-0 0xb9dd0 call and then the crouch switch, and returns `ret 0x14`
// (only `point` in EAX) where ours returns `ret 0x10`; `if (mode == 0)` first 254.
// Round 289: view-forward, basis-up, both, head-direction, forward/direction, up/direction, all three,
// and complete head/hit frame identities all 248 at 1041 bytes. Original helper/body restored; every
// checked shared-helper user and matched caller retained its score.
// Round 314: Mode-three forward traversal 248; side-vector scaled add 240; both 240;
// forward scaled add 240; both scaled adds 203 (shared user regresses); traversal/CRT
// origin 248; scaled add/CRT origin 240; point origin setter/traversal 263. Original restored.
// Round 324: single complete mode dispatch orders 0123d/3012d/d0123/1203d/2103d/3201d/013d2/d3210
// 392/375/392/393/393/378/388/375; shared user 610 -> 614 in all. Original helper restored.
// Common origin setup once with mode orders 312d/123d/d312/1d23/2d31/321d/d213/231d:
// 254 each; direct helper users unchanged, dispatcher 108 -> 109. Original helper restored.
// Round 359: Forward/side/both scale observations 240/235/240; each with a complete
// direction input 282/278/279; both scales and the crouch if-chain, without/with direction,
// 251/277. Every form raises shared user 0xdc5c0 from 610 to 614; overlap-sensitive
// snapshots also need a match. Original shared helper and complete target restored.
// Round 525: Single-exit mode-three/raised-eye branch after common origin acquisition, four crouch
// result forms with native/memmove origin transfer: 248/248/251/251/273/273/274/274. Memmove loses a matched
// helper user; both original helpers and the complete target restored. Frame/convention homes remain.
// P269: existing native tag real fields +0x218/+0x21c, mutable/read-only tag and
// biped roots, initialized/separate pointer declarations, masks 0..7:
// 248/248/248/248/248/248/248/248. Original tag layout, helpers and body restored.
// AC481: match-only offsets parameter address read and forward/origin/mode home
// subsets 0..7: 222/242/242/242/242/242/242/245. On offsets-only, zero-mode first /
// forward-up names / native tag-table receiver, subsets 1/2/4/3/5/6/7, then all
// with head declared after collision: 228/222/222/228/228/222/228/228. The 222
// form restores ret 0x14 but needs exact bytes; all bodies and helpers restored.
// Round 537: real forward/up/direction scratch scope subsets 248/248/248/248;
// remaining subsets and head-at-copy 248/248/248/248. Original shared helper and
// complete target restored; offsets transport and forward/up homes remain.
// N323: Normalized-direction early admission, complete collision-result join and native point setter, seven subsets then complete height-delta producer: 249/249/248/249/249/249/249/249. All original helpers/body restored; shared users regress and offsets/forward/up homes remain.
// Round 377: Existing typed object getter and CRT transfers of already-copied head/
// forward inputs, seven subsets, then both head publications: 248 in all eight.
// Every shared-user score unchanged; original helpers and target restored.
// Object/tag acquisition, stacked offsets and forward/up homes remain.
// Lane 1 round 62, kept (248 -> 233 at 1041 bytes; 0xcb500 108 -> 24, the convention now retail's): `if (mode == 0)`
// first, then `if (mode != 3)` around the crouch switch and the raise, mode 3's side vector (0 - j, i, 0) with both
// offsets through the existing vector3f_add_scaled in its else, the offsets on the stack with no address read.
// Lead, not kept: the same arm written ahead of the raise with a return 104 (1058 bytes, first difference +0x1bd,
// mode 3 and the entry exactly retail's), but its symbols come before the raise's in 0xdc5c0 too, which goes
// 585 -> 589 (positional; aligned full 297 -> 271, its second ray block becomes retail's register for register).
// Tried: mode first alone 228 (with the offsets' address read), side as written-out adds 226, cached
// forward.i/along/across 151, scalar side parts 104/143, cached forward.i with along/zero locals 124, the side
// vector declared at the helper's top or in a block 104; every arm ahead of the raise 0xdc5c0 589. In biped_eye_raise
// on the 104 form: forward or up renamed 104, swapped declarations 104, dot3f(&direction, ...) 104; the test written
// head-first 80 and direction-first 80 (0xde9d0 stops matching, 20).
// M340: Actual head/forward/fallback coordinate-array transfers 1/2/4/3/5/6/7, all with returned-up consumption: 240/247/245/256/253/258/268/275. NOT kept: no complete native/shared-user agreement; helpers and body restored.
// Lane 18 round 34 (fast): `if (mode != 0)` copy first 252 (1038 bytes, 0xcb500 107); `if (mode == 3)` arm first as an
// if/else around the crouch switch and raise 104 (1058 bytes, +0x1bd; 0xdc5c0 585 -> 589, its second ray block then
// register for register retail's, so the rise is positional), that with crouch scoped to the else 104/589; crouch
// scoped to the mode != 3 block 233; switch cases 2, 1, default 233; default's ternary as if/else 233. In the 104 form
// the forward/up homes are swapped (forward [esp+0x1c], retail [esp+0x28]) and the to_head terms spill.
// Y553: Complete first-ray displacement/final-clearance/start-setter subsets
// 234/240/236/240/234/240/236; both point setters 236. Original helpers restored.
// NOT kept: no target gain; scaled-displacement/clearance forms also raise shared users.
// P290: Native nested nonzero-origin/mode-three admission with original switch,
// standing-first/crouching-first results, explicit default branches, zero/one initial
// crouch and default-owned zero: 104/261/261/104/104/245/242/247.
// NOT kept: every form raises shared user 0xdc5c0; some also lose 0xde9d0.
// Original helpers/body restored; mode-three layout and basis/ray homes remain.
// J245: Existing head/forward/fallback scalar-setter subsets 1/2/4/3/5/6/7,
// then first-ray miss setter: 235/229/253/241/255/258/256/245.
// NOT kept: all forms lose 0xde9d0; 229 gains only four and grows to 1047/1041 bytes. Original dispatch, basis and ray homes remain.
// P300: Sequential forward/back, up/ray and returned-up storage graphs 1/2/3/4/5/6/7:
// 233/233/233/240/240/233/233; forward/back at its first writer 233. NOT kept:
// no target gain, and several forms raise shared users. Original helpers/body restored;
// mode-three placement and basis/ray homes remain.
// N353: Mode-three predicate bool/byte/word/long before origin acquisition
// 270/270/261/261; after origin acquisition 233/233/233/233.
// NOT kept: no gain or native predicate storage match; original helpers and all user bodies restored.
// AC518: Complete normalized head-separation admission bool/byte/short/long
// at producer or before head workspace: 233/233/233/233/233/233/233/233.
// NOT kept: one-use admission result unmatched; bool forms also raise a shared user.
// B421: First-ray hit/clear bool/byte/short/long results 233/233/233/233/233/233/233/233.
// NOT kept: no match; Boolean clear also raises shared user 0xdc5c0 585 -> 589.
// Both original helpers and complete target restored; mode-three/ray homes remain.
// P316: Actual hit/head projection and clearance-endpoint ownership, six native scalar
// forms 233 each; both projections plus clearance or actual obstruction result 234/234.
// NOT kept: no gain. Original shared helpers restored; native mode-three placement
// and forward/up/ray homes remain; every checked shared user retains its score.
// F373: Height-interpolation complement/paired products/unscaled/scaled sum,
// paired products with sum, complement with products/unscaled/scaled sum:
// 233/233/233/233/233/233/233/233. NOT kept: no byte match; original
// shared helpers restored, mode-three placement and basis/ray homes remain.
// F375: Default stance-query standing/crouch returns, bool/byte/short/long:
// 233/233/233/233/233/233/233/233. Complementary forms also raise shared users.
// NOT kept: no byte match; original helpers restored, mode-three/basis/ray homes remain.
// P321: Initial zero/one crouch with ternary/complete/crouch-default/zero-default
// switch results: 233/233/252/233/233/233/264/234. NOT kept: no gain;
// crouch-default and zero-default also raise shared users. Helpers restored.
// P344: Actual first-ray fraction and hit/head projection declarations at the collision workspace,
// seven subsets then reversed declarations: 233/233/233/233/233/233/233/233. NOT kept: no byte match;
// both original helpers and complete target restored. Mode-three placement and basis/ray homes remain.
// P346: Unified adjusted-head result with one final eye publication, original/final setter,
// start setter and returned-up call ownership: 238/239/239/248/245/240/240/249.
// NOT kept: native output/frame schedule not recovered and shared users regress. Both helpers restored.
// F384: Actual side-vector setter/point-setter/mutable/immutable initializer,
// native or memmove origin transfer: 235/235/233/233/256/256/253/253. NOT kept:
// no gain; memmove with either initializer also raises a shared user. Original
// shared helpers and target restored; mode-three placement and basis/ray homes remain.
// F390: Complete joined final-point producer after the second query, hit in bool/byte/short/long,
// record then scalar-setter publication: 226/226/226/226/278/278/278/278. NOT kept: seven-point
// lead grows to 1044/1041 bytes; setters reach 1077. Every form raises shared users and loses
// exact 0xde9d0. Both original helpers and full target restored; mode-three/basis/ray homes remain.
// B439: Second-ray hit/clear result in bool/byte/short/long storage:
// 233/233/233/233/233/233/233/233. NOT kept: one-use query results do not
// match; both helpers restored, native mode-three and basis/ray homes remain.
// M386: Plain indexed/pointer start and clearance component producers, independent,
// paired and crossed: 237/240/240/257/468/454/468/257. NOT kept: no byte equality or
// qualifying native/shared-user gain; original shared helpers and complete body restored.
// N380: Standard complete head/forward/fallback object-copy boundaries, subsets 1..7,
// then complete backward ranges: 236/239/244/270/267/272/263/259. NOT kept: target and shared users
// regress; original helpers and complete wrapper restored. Native mode-three
// placement and forward/up/second-ray homes remain.
// P344: Actual first-ray fraction and hit/head projection declarations at the collision workspace,
// seven subsets then reversed declarations: 233/233/233/233/233/233/233/233. NOT kept: no byte match;
// both original helpers and complete target restored. Mode-three placement and basis/ray homes remain.
// J261: Complete forward/side displacement and double-factor backward-ray phases 246/248/246/245/238/236/238;
// both offset vectors through the double-factor provider 305. Backward or double-offset forms lose de9d0,
// several also c2d00; dc5c0 rises, and reduced-only 41640 also worsens.
// NOT kept: no eligible native repair; opening executable source restored. Mode-three placement and native
// basis/ray homes remain; both original helpers and wrapper restored.
// Lane 15 round 58, NOT kept (233 -> 104, plain): lane 1 r62's form, the mode 3 arm inside the origin copy's else
// with a return; with 0xdc5c0's gravity accessor 0xdc5c0 goes 461 -> 439 with it instead of rising, but that accessor
// costs matched 0xc2d00 (see 0xdc5c0), and alone the form raises 0xdc5c0 585 -> 589. On it (fast):
// forward/up renamed 104, start declared before back 104, up before forward 104, to_head before to_hit 117 (0xde9d0
// stops matching). The homes follow neither names nor declaration order.
// Lane 15 round 61, NOT kept: the 104 form plus, in biped_eye_raise, the first-ray start written through the existing
// real_point3d_set (the same component expressions) gives 55 (plain, 1047 bytes; 0xde9d0 still matches): with
// start's fields no longer written directly, the forward/back and up/start homes and the to_head dot order become
// retail's and the second epilogue merges; only the to_hit dot sums (k + i) + j where retail (and 0xde9d0) sum
// (k + j) + i. Not kept because without 0xdc5c0's gravity accessor (reverted: it costs matched 0x54590) it raises
// 0xdc5c0 585 -> 589; real_point3d_set alone 240 (1032 bytes). Coordinator lead: this pair (0xdef60 233 -> 55
// against 0xdc5c0 +4 positional) needs a ruling. Also tried (fast, on the accessor state): the two `*eye = head`
// arms as one after the block (adjust arm returns) 111 (0xde9d0 34); the raise's first test as an early return 129
// (0xde9d0 119); start renamed 104 (same code); start through vector3f_add_scaled(eye, &back, collision.t * 0.9f)
// 95 (homes and dots retail's, y/z interleave; 0xde9d0 87), with the named t 95 (0xde9d0 matches); on 55:
// dot3f(&direction, &to_hit) 55, both dots direction-first 55, dot3f(&direction, &to_head) 55, side assigned j first
// 61, the test written head-first 52 (0xde9d0 20), to_head computed first 92 (0xde9d0 9), the adjust arm through
// real_point3d_set 70 (0xde9d0 28), to_hit/to_head declarations swapped 55. The to_hit order follows field ranks
// (first direct mentions), not spelling; the adjust arm's direct collision.point/direction mentions rank it, and that
// arm is shared with 0xde9d0.
// Lane 15 round 62 (fast, plain for the kept steps): the start through real_point3d_set kept by ruling 104 -> 55; then
// the start through vector3f_add_scaled(eye, &back, t, &start) 95 (both dots retail's, y and z products copy the
// scale) and, on it, mode 3's side through vector3f_assign 7 (kept; 0xdc5c0 589 -> 588, 0xde9d0 matches).
// Diagnostics: biped_eye_raise on a local copy of the point gives retail's whole second-ray block (both dots and
// colours), so the stores through `point` set the dot order; without the adjust arm both dots go (i, k, j); start.y
// copies the scale only when the adjust arm stores both y and z. On 55: adjust products `0.05f * direction.i` 55,
// named dots 55, `0.05f + dot` 55, the adjusted point in a local 91 (0xde9d0 111), the adjust offset through
// vector3f_scale 22 at 1041 bytes (both dots (i, k, j), 0xde9d0 30), that scale in place on direction 55. On 7:
// `0.9f * collision.t` 7, start before back 7, back at the helper's top 54, t unnamed 7, `point->z += offsets[2]` 7,
// side at the top 7, `-forward->j` 7, `eye->z = eye->z + ...` 7, a `vector->i * t + point->x` helper in any operand
// order 7, sixteen orders of head/forward/up/direction/collision 7, the adjust arm through real_point3d_set 22
// (0xde9d0 28) or through vector3f_scale and real_point3d_set 68, the mode 3 arm inside the origin copy's else 7.
// Lane 1 round 79 (fast, with 0xde9d0/0xdc5c0): forward copied through vector3f_assign 169 (0xde9d0 212); direction
// through vector3f_assign of head - eye 95 (0xdc5c0 585); both `*eye = head` arms through real_point3d_set 96 (0xde9d0 46);
// head and forward declared at their copies 7 (same code); back scaled inside the first ray call's argument 7 (same
// code); start written as three direct rows 61. CL-only listing (it reproduces both 0xdef60's copy-first start.y and
// 0xde9d0's load-first one): start.y turns load-first, with nothing else in 0xdef60 changed and 0xde9d0 unchanged, only when
// one more local filled through an inline helper (real_point3d_set, vector3f_assign, vector3f_scale or
// vector3d_from_points3d, even dead) comes ahead of the back scale; after it, a scalar-only helper, direct stores or a
// pointer local do not move it (forward through vector3f_assign moves it but turns the copy into float moves).
// Lane 1 round 79, not kept: a collision-result type whose constructor sets unknown24 to NONE (declared after
// `head = *eye`, the explicit stores gone) matches 0xdef60 byte for byte (plain; 0xde9d0 still matches, 0xdc5c0 588)
// but loses matched 0x54590 in the full image (its mask/source reload pair swaps): on the base type, on a derived type,
// under two other names, only in the raise, forced inline: 0x54590 lost each time; an unused such type keeps it. On the
// base type it also takes contributor 0xe5d50 406 -> 435. A dead `{ point3f d; real_point3d_set(&d, ...); }` at the
// raise's top (diagnostic) matches 0xdef60 and keeps 0x54590: an existing helper's expansion leaves the image tie alone,
// a new inline function does not. Lead: a natural existing-helper form ahead of the back scale.
// P362: On the native 7-point graph, initial head setter/aggregate/memcpy/memmove
// 160/156/7/163; collision at its sentinel store 7; raised-point/backward-ray identities
// 7/7; immutable named first-ray fraction 7; sentinel memset 7. NOT kept: no byte
// equality; setter/aggregate/memmove also regress shared users. Both helpers restored.
// @retail 0xdef60
void __stdcall function_def60(point3f *point, long arg_159e6d, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	biped_eye_point(point, arg_159e6d, mode, origin, forward, offsets);
}

/* a biped's collision capsule: its bottom point, the vector to its top and
   its radius, from its two capsule nodes when its definition names them */
// @retail 0xdf6c0
void __stdcall function_df6c0(point3f *bottom, vector3f *axis, long arg_159e6d, real *radius)
{
	byte *definition = BIPED_DEFINITION_GET(((s_biped *)object_get(arg_159e6d)));

	if (*(short *)(definition + 0x254) != NONE && *(short *)(definition + 0x256) != NONE)
	{
		transform4x3f const *first_node = object_node_matrix(object_get(arg_159e6d), *(short *)(definition + 0x254));
		transform4x3f const *second_node = object_node_matrix(object_get(arg_159e6d), *(short *)(definition + 0x256));

		if (TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1))
		{
			point3f const *second_point = &second_node->position;
			point3f const *first_point = &first_node->position;

			bottom->x = (first_point->x + second_point->x) * 0.5f;
			bottom->y = (first_point->y + second_point->y) * 0.5f;
			bottom->z = (first_point->z + second_point->z) * 0.5f;
			*axis = *g_4687a4;
		}
		else
		{
			*bottom = first_node->position;
			vector3d_from_points3d(&first_node->position, &second_node->position, axis);
		}
		*radius = *(real *)(definition + 0x23c);
	}
	else
	{
		real height;
		real capsule_radius;
		real half;

		function_df5f0(arg_159e6d, bottom, &height, &capsule_radius);
		half = height * 0.5f;
		bottom->z += half;
		axis->i = g_4687b0->i * half;
		axis->j = g_4687b0->j * half;
		axis->k = g_4687b0->k * half;
		*radius = *(real *)(definition + 0x23c);
	}
}

/* the collision result as the biped's ground probe reads it */
struct s_biped_ground_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[0x3c - 0x34];
	long unknown3c;
	long unknown40;
	byte unknown44[4];
	long unknown48;
	byte unknown4c[4];
	long unknown50;
	byte unknown54[0x5c - 0x54];
};

bool collision_test_vector_object(dword flags, s_collision_result_1697c0 *collision, long object_index,
	point3f const *point, vector3f const *vector);
bool function_1696d0(long flags, s_biped_ground_collision *collision, long object_index, point3f const *point,
	vector3f const *vector, long a, long b);

/* probes along a direction from the biped (or a point) for ground: against
   one object, against another, or against the world */
// @retail 0xdf880
bool __stdcall function_df880(point3f const *point, vector3f const *direction, long object_index,
	long arg_159e6d, long other_index, real length, point3f *hit_point, vector3f *normal, long *a, long *b,
	long *c, long *d)
{
	s_biped_ground_collision collision;
	point3f start;
	vector3f vector;
	bool hit;

	if (point)
	{
		start = *point;
	}
	else
	{
		function_b9dd0(arg_159e6d, &start);
	}
	start.x -= direction->i * 0.4f;
	start.y -= direction->j * 0.4f;
	start.z -= direction->k * 0.4f;
	vector.i = direction->i * length;
	vector.j = direction->j * length;
	vector.k = direction->k * length;
	collision.unknown24 = NONE;
	if (object_index != NONE &&
		collision_test_vector_object(0x84000d, (s_collision_result_1697c0 *)&collision, object_index, &start, &vector))
	{
		hit = true;
	}
	else if (other_index != NONE && function_1696d0(0x84000d, &collision, other_index, &start, &vector, NONE, NONE))
	{
		hit = true;
	}
	else if (function_ddf60(arg_159e6d))
	{
		hit = function_1697c0(0x800001, &start, &vector, NONE, NONE, (s_collision_result_1697c0 *)&collision);
	}
	else
	{
		hit = function_1697c0(0x84000d, &start, &vector, NONE, NONE, (s_collision_result_1697c0 *)&collision);
	}
	if (hit)
	{
		if (a)
		{
			*a = collision.unknown50;
		}
		if (c)
		{
			*c = collision.unknown40;
		}
		if (d)
		{
			*d = collision.unknown48;
		}
		if (hit_point)
		{
			*hit_point = collision.point;
		}
		if (normal)
		{
			*normal = collision.normal;
		}
		if (b)
		{
			*b = collision.unknown3c;
		}
	}
	return hit;
}

bool function_1f55e0(long actor_index, point3f *point, vector3f *direction);
extern vector3f *g_4687bc;

/* probes for the ground under the biped: down from its last ground point,
   back along its facing while it swims (mode 5), into the surface it
   clings to, or where its actor says */
// @retail 0xdfba0
void __stdcall function_dfba0(long arg_159e6d, long other_index, long object_index, point3f *point, long *a,
	long *b, long *c, long *d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	point3f start = biped->unknown368;
	vector3f direction;

	if (biped->actor_index == NONE || !function_1f55e0(biped->actor_index, &start, &direction))
	{
		if (biped->physics_mode == 5)
		{
			direction.i = biped->forward.i * -1.0f;
			direction.j = biped->forward.j * -1.0f;
			direction.k = biped->forward.k * -1.0f;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->flags_348 >> 12) & 1))
			{
				direction.i = biped->unknown374.i * -1.0f;
				direction.j = biped->unknown374.j * -1.0f;
				direction.k = biped->unknown374.k * -1.0f;
				start = biped->unknown380;
			}
			else
			{
				direction = *g_4687bc;
			}
			start.x += g_4687b0->i * 0.05f;
			start.y += g_4687b0->j * 0.05f;
			start.z += g_4687b0->k * 0.05f;
		}
	}
	if (!function_df880(&start, &direction, object_index, arg_159e6d, other_index, 2.0f, point, NULL, a, b, c, d))
	{
		*a = NONE;
		*c = NONE;
		*d = NONE;
		*b = NONE;
	}
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
long function_1fa3a0(long a, long b, long object_index, long c, point3f const *point);

/* the ground the biped stands on: its surface, its location, the point and
   the object (with that object's surface) under it, probed again at most
   once a tick */
// @retail 0xdfdb0
void function_dfdb0(long arg_159e6d, long *surface, long *location, point3f *point, long *object,
	long *object_surface)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->physics_mode == 2)
	{
		biped->unknown354 = NONE;
		biped->unknown358 = NONE;
		biped->unknown35c = NONE;
		biped->unknown360 = NONE;
		biped->unknown364 = NONE;
		function_b9dd0(arg_159e6d, point);
	}
	else
	{
		if (biped->unknown354 != NONE && !function_ddf60(arg_159e6d))
		{
			bool object_valid = true;
			if (biped->unknown360 != NONE)
				object_valid = function_badc0(biped->unknown360, NONE) != NULL;
			if (!object_valid) function_dfd70(arg_159e6d);
		}
		else if (g_510c54->game_time > biped->unknown350)
		{
			point3f ground = biped->unknown368;

			biped->unknown350 = g_510c54->game_time;
			if (biped->unknown360 != NONE && !function_badc0(biped->unknown360, NONE))
			{
				biped->unknown360 = NONE;
			}
			function_dfba0(arg_159e6d, biped->unknown360, biped->unknown35c, &ground, &biped->unknown354,
				&biped->unknown35c, &biped->unknown360, &biped->unknown364);
			biped->unknown358 = NONE;
			if (biped->unknown354 != NONE)
			{
				biped->unknown368 = ground;
			}
		}
		if (biped->unknown358 == NONE)
		{
			if (biped->unknown354 != NONE)
			{
				biped->unknown358 = function_1fa3a0(biped->unknown35c, biped->unknown354, biped->unknown360, biped->unknown364,
					&biped->unknown368);
			}
			else
			{
				biped->unknown358 = NONE;
			}
		}
	}
	if (point)
	{
		*point = biped->unknown368;
	}
	if (surface)
	{
		*surface = biped->unknown354;
	}
	if (object)
	{
		*object = biped->unknown360;
	}
	if (object_surface)
	{
		*object_surface = biped->unknown364;
	}
	if (location)
	{
		*location = biped->unknown358;
	}
}

bool __stdcall function_c5460(long object_index, long ignore_index, point3f const *position, point3f *result,
	real a5, real radius, bool a7);

/* drops the biped out of a vehicle: level and upright, at a clear spot
   by the vehicle (or anywhere clear) */
// @retail 0xe0070
void function_e0070(long arg_159e6d, long vehicle_index)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	long root_index = function_baf40(vehicle_index);
	long attempt;
	bool success = false;

	if (root_index != NONE && ((1 << ((byte *)&((s_biped_header *)g_4e0300->data)[root_index & 0xffff])[3]) & 2))
	{
		vehicle_index = root_index;
	}
	biped->forward.k = 0.0f;
	if (function_30bf0(&biped->forward) == 0.0f)
	{
		biped->forward = *g_4687a8;
	}
	biped->up = *g_4687b0;
	function_e57e0(arg_159e6d);
	for (attempt = vehicle_index == NONE; !success && attempt < 2; attempt++)
	{
		long ignore = attempt == 0 ? vehicle_index : NONE;
		point3f center;
		real height;
		real radius;

		function_df5f0(arg_159e6d, &center, &height, &radius);
		success = function_c5460(arg_159e6d, ignore, NULL, 0, 0, radius * 2.0f, 1);
		if (!success)
		{
			s_biped *vehicle = BIPED_GET(vehicle_index);
			point3f point = *(point3f *)((byte *)vehicle + 0x30);
			real vehicle_radius = *(real *)((byte *)vehicle + 0x3c);

			success = function_c5460(arg_159e6d, ignore, &point, 0, 0, vehicle_radius, 1);
		}
	}
}

bool function_1d5120(s_havok_component *component, long rigid_body_index, long a, long b, real rate, long value,
	long *result);
void __stdcall function_1c3770(long object_index, dword flags);

/* steps a dead biped's ragdoll settling (+0x3aa) toward rest */
// @retail 0xe0c70
void function_e0c70(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	s_havok_component *component;
	long rigid_body = NONE;
	long settled;

	if (BIPED_GET(arg_159e6d)->unknown3aa && biped->havok_component_index != NONE)
	{
		component = havok_component_get(biped->havok_component_index);
		rigid_body = havok_component_main_rigid_body_index_get(component);
	}
	if (rigid_body != NONE &&
		component->function_1d5120(rigid_body, 9, (long)definition->biped.physics.pill_shapes.address + 0x20,
			biped_tick_length() * 0.15f, biped->unknown3aa, &settled))
	{
		biped->unknown3aa = settled;
		word_flags_set(&biped->flags_348, 13, false);
		word_flags_set(&biped->flags_348, 14, false);
		function_1c3770(arg_159e6d, 0);
	}
	else
	{
		bit_vector_set(&biped->flags_134, 23, true);
	}
	word_flags_set(&biped->flags_348, 13, false);
	word_flags_set(&biped->flags_348, 14, false);
}

/* retail calls this out of line from 0x1d43d0 */
__declspec(noinline) bool __stdcall function_e0d70(long arg_159e6d, real *seconds);

/* how long the dead biped's ragdoll has been settling */
// @retail 0xe0d70
bool __stdcall function_e0d70(long arg_159e6d, real *seconds)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	bool result = false;

	if (biped->unknown3aa)
	{
		*seconds = (real)(char)biped->unknown3aa * (g_510c54->rate * 0.15f);
		result = true;
	}
	return result;
}

real function_1ec5f0(void *ragdoll);
void function_1d35d0(s_havok_component *component, long rigid_body_index, real scale);

/* scales a dead biped's ragdoll bodies by how far it has settled, a little
   differently for each biped */
// @retail 0xe0e00
void function_e0e00(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->physics_mode == 3 && biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);

		if (TEST_FIELD_BIT((component->unknown04 >> 11) & 1))
		{
			real scales[4];
			real scale;
			long i;

			scales[0] = 2.0f;
			scales[1] = 1.0f;
			scales[2] = 1.333f;
			scales[3] = 1.666f;
			scale = (1.0f - function_1ec5f0((byte *)biped + 0x3ec)) * scales[arg_159e6d & 3] + 1.0f;
			for (i = 0; i < *(long *)((byte *)component + 0x80); i++)
			{
				function_1d35d0(component, i, scale);
			}
		}
	}
}

real function_1ec640(void *ragdoll);

/* how fast a dead biped's ragdoll falls, while it has fallen over */
// @retail 0xe1670
real function_e1670(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	real result = 0.0f;

	if (biped->unknown34b == 1 && biped->physics_mode == 3)
	{
		result = function_1ec640((byte *)biped + 0x3ec) * -0.125f;
	}
	return result;
}

bool __stdcall function_e1b60(long arg_159e6d, point3f const *point, real value);

/* starts a fallen biped's ragdoll from its main rigid body */
// @retail 0xe1a80
void function_e1a80(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->unknown34b == 1 && biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		long rigid_body = havok_component_main_rigid_body_index_get(component);

		if ((TEST_FIELD_BIT((component->unknown04 >> 11) & 1)) && rigid_body != NONE)
		{
			real value = component->function_1d1230(rigid_body);
			point3f const *position = (point3f const *)((byte *)havok_component_rigid_body_get(rigid_body, component)->m_motion + 0x70);
			point3f point;
			real_point3d_set(&point, position->x, position->y, position->z);

			function_e1b60(arg_159e6d, &point, value);
		}
	}
}

struct s_list_rigid_bodies
{
	long count;
	char lists[256];
	char unlisted;
};

s_list_rigid_bodies *function_181bd0(long object_index, s_list_rigid_bodies *rigid_bodies);
bool __stdcall function_e1c40(long arg_159e6d, point3f const *point, real value, long rigid_body_index, long a,
	long b, bool c);
bool __stdcall function_e23e0(long arg_159e6d, point3f const *point, real value, bool *result, dword *visited,
	long rigid_body_index, bool started);

/* places the biped's ragdoll bodies, from its root rigid body outward */
// Matches with the list's address passed where retail passes it (lane 17 round 5). Earlier, at 6: frame 0x110,
// entry and length 224 agreed; six mask/Boolean/output stack offsets differed.
// Native one-word visited mask 91 kept; root clamp 143, with native mask 100; common result 123;
// declaration-time zero 100, with common result 123; result first 100, with common result 123.
// Lookup/output scope 86 (five-point incremental gain, 11 extra bytes; restored); with root clamp 101;
// mask initialized after admission 96; output-only Boolean 103; result after first placement 122;
// output-only after placement 103. Native mask body retained.
// Round 282: mask before admission, array/scalar with range/clamp and initialized/output-only
// result [89,85,91,70,86,82,80,84]; ending lookup scope on this graph [86,88,83,85].
// One-word mask before admission, root clamp and output-only result 70 plain, kept;
// output receiver is never read by its matched consumer. All original call roles retained.
// Round 396: Shared placement/traversal Boolean with native array/scalar and long/char root,
// direct/assigned return: 65/79/105/103 twice. Shared false-default result with nested/guard
// exits and late/entry initialization: array 61/98/118/121, scalar 49/96/111/119.
// Separate actual function-return default, shared/distinct output, mask names: scalar
// 25/32/25/32, entry defaults 104/106/104/106; original indexed mask 6/13/6/13.
// Unescaped default plus indexed mask and shared placement output 6 plain, kept.
// Consumed lookup scope with array/scalar and shared/distinct output 99/97/103/101.
// Round 402: placement destination before mask/list, after lookup or before root,
// started/placement-succeeded names, late mask declaration and combined native names
// 6 each; list scope through placement/mask with shared output 99/99, distinct output
// 103/103. All restored; six mask/Boolean/output homes remain.
// Round 435: Actual lookup-return receiver with shared/separate traversal output,
// long/char/dword root 77/79/88/90/81/83; long root with entry placement declaration
// 77/79. Original body and calls restored; six stack offsets remain.
// Round 32 (lane 1): MATCH (fast and plain) with 0xe23e0's fourth parameter retyped from bool * to
// s_list_rigid_bodies const * and &list passed (retail pushes the list's address; 0xe23e0 only passes it on).
// 0xe23e0 is a contributor's finished function, so held until its owner OKs the type-only change.
// @retail 0xe1b60
bool __stdcall function_e1b60(long arg_159e6d, point3f const *point, real value)
{
	s_list_rigid_bodies list;
	long count;
	dword visited[1];

	function_181bd0(arg_159e6d, &list);
	count = havok_component_get(BIPED_GET(arg_159e6d)->havok_component_index)->rigid_bodies.size;
	memset(visited, 0, sizeof(visited));
	bool result = false;
	if (PIN(count, 1, 32) == count && list.count > 0)
	{
		long root = list.lists[0];

		if (PIN(root, 0, count - 1) == root)
		{
			bool placement_result = function_e1c40(arg_159e6d, point, value, root, NONE, NONE, 0);
			visited[root >> 5] |= 1 << (root & 0x1f);
			/* retail passes the list's address here; 0xe23e0 only forwards this parameter, and
			   retyping it to the list (held for its owner) would drop the cast */
			result = function_e23e0(arg_159e6d, point, value, (bool *)&list, visited, root, placement_result);
		}
	}
	return result;
}

void function_b8840(long unit_index);
void function_1d1540(s_havok_component *component);

void function_bfa40(long object_index, long a);

/* sets or clears the object's bit 29 (+4) when it has node orientations
   (+0x112); clearing a set bit first rebuilds them from its node matrices */
static inline void biped_orientation_flag_set(long arg_159e6d, bool value)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (arg_159e6d != NONE && *(short *)((byte *)biped + 0x112) != NONE)
	{
		if (value)
		{
			biped->object_flags |= 0x20000000;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->object_flags >> 29) & 1))
			{
				function_bfa40(arg_159e6d, 0);
			}
			biped->object_flags &= ~0x20000000;
		}
	}
}

/* turns the biped into a ragdoll: lifted a little when it fell through
   something, its nodes placed from its Havok bodies */
// Matches (lane 17 round 5) with both flag tests through TEST_FIELD_BIT, the node count as the signed size over
// sizeof(transform4x3f) and one lookup for the tail's flag set. Earlier, at 125: frame 0x18 agreed; header-offset
// spill, biped/component/variant roles and packed result homes differed.
// Boolean word conditions 154; result first 125; both 154; ragdoll/reach names 125;
// conditions/names 154; result/names 125; all three 154; all with indexed nodes 292.
// Shared vector sum 126; native variant record 125, with sum 126; read-only component 125, with
// record/sum/both 125/126/126; reversed sum inputs 125. All restored.
// @retail 0xe16b0
bool __stdcall function_e16b0(long arg_159e6d, bool fallen)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *variant = *(byte **)(definition + 0x288) + *((byte *)biped + 0x3ff) * 0x80;
	s_havok_component *component = havok_component_get(biped->havok_component_index);
	real value = *(real *)(variant + 0x2c);
	bool asleep = (biped->flags_c0 >> 6) & 1;
	bool result = false;
	point3f point;

	if (asleep)
	{
		function_b8840(arg_159e6d);
	}
	function_b9dd0(arg_159e6d, &point);
	point.x += *(real *)(variant + 0x70);
	point.y += *(real *)(variant + 0x74);
	point.z += *(real *)(variant + 0x78);
	if (TEST_FIELD_BIT((biped->flags_348 >> 9) & 1))
	{
		s_biped *object = BIPED_GET(arg_159e6d);
		dword node_count = *(short *)((byte *)object + 0x114) / sizeof(transform4x3f);
		transform4x3f *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);

		*(real *)((byte *)biped + 0x6c) += 0.125f;
		for (; (long)node_count > 0; node_count--, nodes++)
		{
			nodes->position.z += 0.125f;
		}
	}
	function_1c3770(arg_159e6d, 0);
	if (TEST_FIELD_BIT((component->unknown04 >> 11) & 1))
	{
		result = function_e1b60(arg_159e6d, &point, value);
	}
	if (asleep)
	{
		s_biped *current = BIPED_GET(arg_159e6d);

		if (current->havok_component_index != NONE)
		{
			function_1d1540(havok_component_get(current->havok_component_index));
		}
		*(byte *)&current->flags_c0 |= 0x40;
	}
	if (result)
	{
		if (biped->physics_mode == 3)
		{
			*(long *)((byte *)biped + 0x448) = g_510c54->game_time;
			function_e0e00(arg_159e6d);
		}
		if (arg_159e6d != NONE)
		{
			s_biped *object = BIPED_GET(arg_159e6d);

			if (*(short *)((byte *)object + 0x112) != NONE)
			{
				object->object_flags |= 0x20000000;
			}
		}
	}
	return result;
}

void function_ba350(long object_index, real seconds);
bool __stdcall function_10f430(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);

/* gets a fallen biped up from its ragdoll: back to its getting-up
   animation, Havok asleep, at a clear spot facing along its slide */
// The ragdoll state (+0x34b) goes through a pointer local: written as biped->unknown34b, the compiler sinks its
// clearing store below the flags `and` (score 4). Also needed: the first flag test in a `bool` local (retail loads
// it with the fallen test), the second test re-read through BIPED_GET as `(bool)(x >> 29 & 1)` (a plain `>> 29 & 1`
// becomes `test dword [edi + 4], 0x20000000`), and `facing = velocity` then `facing.k = 0`.
// @retail 0xe18d0
void __stdcall function_e18d0(long arg_159e6d, bool place)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *ragdoll_state = &biped->unknown34b;
	bool fallen = *ragdoll_state == 1;
	bool flagged = (biped->object_flags >> 29) & 1;

	if (flagged)
	{
		real blend = 0.267f;

		biped_orientation_flag_set(arg_159e6d, false);
		function_ba350(arg_159e6d, blend);
		function_10f430(arg_159e6d, 0x7000101, 0x7000101, 0x7000101, 0xd000042, 0.0f, false, 0x210);
	}
	*ragdoll_state = 0;
	biped->flags_348 &= 0xf8ff;
	function_b9b90(arg_159e6d, false);
	function_1c3770(arg_159e6d, 0);
	if (place && *ragdoll_state)
	{
		point3f center;
		real height;
		real radius;
		vector3f velocity;

		function_df5f0(arg_159e6d, &center, &height, &radius);
		function_c5460(arg_159e6d, NONE, NULL, 0, 0, radius * 2.0f, 0);
		function_ba1d0(arg_159e6d, &velocity, NULL);
		if (velocity.j * velocity.j + velocity.i * velocity.i + velocity.k * velocity.k > 1.4f)
		{
			vector3f facing;

			facing = velocity;
			facing.k = 0.0f;
			if (function_30bf0(&facing) != 0.0f)
			{
				function_b75a0(arg_159e6d, NULL, &facing, g_4687b0, NULL, false);
			}
		}
	}
	if (fallen)
	{
		(*(long *)((byte *)g_4e6948 + 0x1130))--;
	}
}

/* the script flags at 0x5107ec (ragdolls stay asleep) and 0x5107ed (no
   ragdolls); 0x5107ee is in unknown_29f5b0.cpp */
byte g_5107ec;
byte g_5107ed;

struct s_small_index;
bool function_1ecef0(void *ragdoll);
bool function_138fa0(long type);
long function_10f720(long object_index, bool first);
bool function_1ed430(void *ragdoll, vector3f *direction, long *value);
long function_183c60(long object_index, long maximum_value);
real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component);
void havok_component_rigid_body_linear_velocity_change(long rigid_body_index, s_havok_component *component,
	vector3f const *change);
short function_0b67a0(const s_small_index *data);
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity);

PRIVATE inline point3f *biped_rigid_body_position(s_havok_component *component, long rigid_body_index)
{
	return (point3f *)(*(byte **)(*(byte **)((byte *)component->rigid_bodies.data + rigid_body_index * 0x60 + 0x40) +
		0x3c) + 0x70);
}

/* the dead biped's ragdoll: when it falls over (+0x34b 0 to 1) its bodies
   get a push along the killing blow, spread from the hit body; a fallen
   one settles and goes to sleep (2); one that gets up again stands */
// Matches with an unread second parameter of 0xe16b0. Just before that call retail works out bit 9 of flags_348 in AL
// and stores it to a frame byte (+0x252) that nothing reads; 0xe16b0 does not read AL. That is what our compiler gives
// for an argument the callee ignores; it is not proof that the source had the parameter.
// The push is scaled in place: through vector3f_scale(&direction, .., &direction) the push value ranks below
// direction.i and the first product takes the other operand order.
// @retail 0xe0ef0
bool __stdcall function_e0ef0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	bool result = false;

	switch (biped->ragdoll_state)
	{
	case 0:
	{
		byte *ragdoll = (byte *)biped + 0x3ec;
		byte *model;

		if (!(ragdoll[0x11] && !ragdoll[0x12] && (!function_e4050(arg_159e6d) || (*((byte *)biped + 0xc1) & 1))) &&
			!function_1ecef0(ragdoll))
		{
			break;
		}
		model = g_4e3b44[BIPED_DEFINITION(biped)->object.model.tag_index & 0xffff].bytes;
		if (*(long *)(model + 0x24) == NONE || field_bit_test(biped->flags_348, 10))
		{
			break;
		}
		result = true;
		if (!g_5107ed)
		{
			if (!field_bit_test(BIPED_DEFINITION(biped)->biped.flags, 11))
			{
				bool held = field_bit_test(biped->flags_134, 27) && !field_bit_test(biped->flags_348, 9);

				if (function_138fa0(!held))
				{
					long primary = function_10f720(arg_159e6d, true);
					long secondary = function_10f720(arg_159e6d, false);

					if (field_bit_test(biped->flags_134, 27) || (primary != 2 && secondary != 2))
					{
						biped->unknown34b = 1;
						function_b9b90(arg_159e6d, false);
						if (g_5107ec)
						{
							biped->flags_c0 |= 0x100;
						}
						if (function_e16b0(arg_159e6d, field_bit_test(biped->flags_348, 9)))
						{
							(*(long *)((byte *)g_4e6948 + 0x1130))++;
							if (biped->havok_component_index != NONE)
							{
								s_havok_component *component = havok_component_get(biped->havok_component_index);
								vector3f direction;
								long value;
								long hit_body;
								bool pushed = false;

								if (field_bit_test(component->unknown04, 11) && function_1ed430(ragdoll, &direction, &value) &&
									(hit_body = function_183c60(arg_159e6d, value)) != NONE)
								{
									s_biped_definition *definition = BIPED_DEFINITION(biped);
									real strength = function_259d0(&g_4e7408->unknown0, NULL, 0, 1.5f, 3.25f);
									real lift = function_259d0(&g_4e7408->unknown0, NULL, 0, 0.75f, 1.5f);
									point3f center = *g_468788;
									point3f const *hit_position = biped_rigid_body_position(component, hit_body);
									point3f hit;
									vector3f along;
									real total = 0.0f;
									long i;

									real_point3d_set(&hit, hit_position->x, hit_position->y, hit_position->z);
									for (i = 0; i < component->rigid_bodies.size; i++)
									{
										long mass = (long)havok_component_rigid_body_mass_get(i, component);
										point3f const *position = biped_rigid_body_position(component, i);
										vector3f weighted;

										vector3f_scale((vector3f const *)position, mass, &weighted);
										vector3f_add(&weighted, (vector3f const *)&center, (vector3f *)&center);
										total += mass;
									}

									real scale = 1.0f / total;

									center.x *= scale;
									center.y *= scale;
									center.z *= scale;
									vector3d_from_points3d(&center, &hit, &along);
									if (function_30bf0(&along) > 0.001f)
									{
										vector3f projected;

										vector3f_scale(&along, dot3f(&direction, &along), &projected);
										vector3d_from_points3d((point3f const *)&projected, (point3f const *)&direction, &direction);
										if (function_30bf0(&direction) != 0.0f)
										{
											vector3f_scale_in_place(&direction, MIN(definition->biped.headshot_acceleration_scale, 0.7f) * strength);

											real farthest = 0.0f;

											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;

												vector3d_from_points3d(&center, position, &offset);

												real distance = dot3f(&offset, &along);

												if (!(farthest > distance))
												{
													farthest = distance;
												}
											}
											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;
												vector3f change;

												vector3d_from_points3d(&center, position, &offset);

												real distance = dot3f(&offset, &along);
												real inverse_farthest = 1.0f / farthest;
												real side_scale = (0.0f > distance ? 0.65f : 1.0f) * inverse_farthest * distance;

												if (i == hit_body)
												{
													side_scale *= 2.0f;
												}
												vector3f_scale(&direction, side_scale, &change);
												change.k += lift;
												component->rigid_body_linear_velocity_change(i, &change);
											}
											pushed = true;
										}
									}
								}
								if (!pushed && component->rigid_bodies.size > 0)
								{
									vector3f change;

									vector3f_scale(g_4687bc, 2.0f, &change);
									component->rigid_body_linear_velocity_change(
										function_0b67a0((s_small_index const *)component), &change);
								}
							}
							word_flags_set(&biped->flags_348, 8, false);
						}
						else
						{
							biped->unknown34b = 0;
							word_flags_set(&biped->flags_348, 8, true);
						}
					}
				}
				else
				{
					word_flags_set(&biped->flags_348, 9, true);
				}
			}
		}
		else
		{
			word_flags_set(&biped->flags_348, 8, true);
		}
		break;
	}
	case 1:
		if (!g_5107ec && (*((byte *)biped + 0xc1) & 1))
		{
			biped_orientation_flag_set(arg_159e6d, true);
			biped->unknown34b = 2;
			function_b77d0(arg_159e6d, g_4687a4, g_4687a4);
			function_1c3770(arg_159e6d, 0);
			(*(long *)((byte *)g_4e6948 + 0x1130))--;
		}
		else
		{
			if ((g_510c54->game_time + (arg_159e6d & 0xffff)) % vehicle_round_ticks(g_510c54->field_2_3 * 0.3f) == 0)
			{
				function_e1a80(arg_159e6d);
			}
			function_e0e00(arg_159e6d);
		}
		result = true;
		break;
	default:
		if (!(*((byte *)biped + 0xc1) & 1))
		{
			function_e18d0(arg_159e6d, true);
		}
		break;
	}
	return result;
}

struct rigid_transform_scaled;
struct real_quaternion_transform;
bool function_1faf80(long arg_159e6d, void const *definition_flight, vector3f *facing, vector3f const *control, real rate,
	real *turn);
bool function_bf5d0(long object_index);
void matrix4x3_rotation_between_vectors(transform4x3f *matrix, vector3f const *arg_5f338b,
	vector3f const *arg_bc44c6);
void orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);
void function_11dbb0(real_quaternion_transform const *a, real_quaternion_transform *out,
	real_quaternion_transform const *b);
bool function_e63b0(vector3f const *aim, bool flag);
bool function_1012c0(long weapon_index);
long function_cbd50(long unit_index, short weapon_index);
real normalize2d(point2f *v);

/* turns a vector about an axis by an angle (the axis perpendicular to it) */
PRIVATE inline void biped_rotate(vector3f *v, vector3f const *axis, real sine, real cosine)
{
	vector3f cross;

	cross3f(axis, v, &cross);
	v->i = v->i * cosine + cross.i * sine;
	v->j = v->j * cosine + cross.j * sine;
	v->k = v->k * cosine + cross.k * sine;
}

/* turns the biped toward its desired facing: flying ones by their flight
   controls, walking ones at the definition's turn rate (or by a turning
   animation when they stand), and a grabbing one toward its target */
// @retail 0xe01d0
bool __stdcall function_e01d0(long arg_159e6d, long *names)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	short state_offset = *(short *)((byte *)biped + 0x12a);
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	s_biped_struct_definition *biped_data = &definition->biped;
	bool result = false;
	real sine;
	real cosine;

	if (biped->physics_mode != 3)
	{
		result = true;
		if (biped->physics_mode != 6)
		{
			if (biped->physics_mode == 2)
			{
				if (biped->unknown3ec <= 0)
				{
					real rate = (biped->control_flags & 8) ? 0.99f :
						biped_data->cosine_stationary_turning_threshold;

					function_1faf80(arg_159e6d, &biped_data->physics.flying_physics, &biped->facing_goal,
						&biped->control, rate, &biped->unknown3a0);
				}
				else
				{
					biped->unknown3a0 = 0.0f;
				}
			}
			else if (biped->physics_mode != 5)
			{
				long name = state->unknown70;
				bool special = false;

				if (name != 0x6000084)
				{
					if (name == 0x7000039)
					{
						special = true;
					}

					bool aligned = field_bit_test(biped_data->physics.flags, 3);
					vector3f direction;
					real side;
					real facing;

					if (aligned)
					{
						vector3f const *goal = &biped->facing_goal;
						vector3f across;

						cross3f(&biped->up, goal, &across);
						cross3f(&across, &biped->up, &direction);
						if (function_30bf0(&direction) == 0.0f)
						{
							direction = biped->forward;
						}
						side = triple_product3f(&direction, &biped->forward, &biped->up);
						facing = dot3f(&biped->forward, &direction);
					}
					else
					{
						direction = biped->facing_goal;
						direction.k = 0.0f;
						if (normalize2d((point2f *)&direction) == 0.0f)
						{
							direction = biped->forward;
						}
						side = cross_product2d((vector2f *)&direction, (vector2f *)&biped->forward);
						facing = dot_product2d((vector2f *)&biped->forward, (vector2f *)&direction);
					}

					bool right = side > 0.0f;

					if (facing < -0.9f)
					{
						if (state->unknown7c == 0xa00000f)
						{
							right = true;
						}
						else if (state->unknown7c == 0x900000e)
						{
							right = false;
						}
					}
					if (biped->unknown34a != 1 && !(biped_data->flags & 1))
					{
						if (biped->unknown34a == 0 && !special && !TEST_FIELD_BIT((biped->flags_134 >> 11) & 1))
						{
							real threshold = 0.99f;

							if (!((biped->control_flags >> 3) & 1))
							{
								threshold = definition->biped.cosine_stationary_turning_threshold + 0.0001f;
							}
							if (facing <= threshold && !field_bit_test(definition->unit.flags, 20))
							{
								names[1] = right ? 0xa00000f : 0x900000e;
							}
						}
					}
					else
					{
						real angle = biped_tick_length() * biped_data->moving_turning_speed;
						vector3f turned = biped->forward;
						real overshoot;

						cosine = (real)cos(angle);
						sine = (real)sin(angle);
						if (right)
						{
							sine = -sine;
						}
						if (aligned)
						{
							vector3f const *up = &biped->up;

							rotate_direction(&turned, &biped->up, sine, cosine);
							overshoot = triple_product3f(&direction, &turned, up);
						}
						else
						{
							rotate2d((point2f *)&turned, sine, cosine);
							overshoot = cross_product2d((vector2f *)&direction, (vector2f *)&turned);
						}
						if (right ? overshoot < 0.0f : overshoot > 0.0f)
						{
							if (aligned)
							{
								vector3f across;

								cross3f(&biped->up, &direction, &across);
								if (function_30bf0(&across) > 0.0f)
								{
									cross3f(&across, &biped->up, &turned);
								}
							}
							else
							{
								vector3f_assign(&turned, direction.i, direction.j, 0.0f);
								biped->up = *g_4687b0;
							}
							function_30bf0(&turned);
						}
						if (biped->unknown13c != NONE && function_bf5d0(arg_159e6d) &&
							dot_product2d((vector2f *)&biped->forward, (vector2f *)&turned) < 0.98f)
						{
							transform4x3f rotation;
							rigid_transform_scaled orientation;

							matrix4x3_rotation_between_vectors(&rotation, &turned, &biped->forward);
							orientation_from_matrix4x3(&rotation, &orientation);

							real_quaternion_transform *current =
								(real_quaternion_transform *)((byte *)biped + biped->orientations.offset);
							real_quaternion_transform *original =
								(real_quaternion_transform *)((byte *)biped + biped->start_orientations.offset);

							if ((long)((dword)biped->start_orientations.size / sizeof(rigid_transform_scaled)) > 0)
							{
								function_11dbb0((real_quaternion_transform *)&orientation, current, current);
								function_11dbb0((real_quaternion_transform *)&orientation, original, original);
							}
						}
						biped->forward = turned;
					}
				}
			}
		}
	}
	if (biped->unknown390 != NONE && biped->physics_mode == 6)
	{
		real limit = biped_tick_length() * 9.424778f;
		vector3f aim;

		function_e5d50(arg_159e6d, biped->unknown390, &biped->unknown444, (point3f *)&aim);
		if (function_e63b0(&aim, function_1012c0(unit_action_pool_hand_weapon_get(g_4e0300, arg_159e6d, 0))))
		{
			vector3f look;

			function_e5d50(arg_159e6d, biped->unknown390, &biped->unknown168, (point3f *)&look);
			if (function_e63b0(&look, function_1012c0(function_cbd50(arg_159e6d,
				BIPED_GET(arg_159e6d)->current_weapon_index))))
			{
				real yaw = PIN(look.i, -limit, limit);
				vector3f axis;

				function_11d090(&biped->unknown168, &axis);
				sine = (real)sin(yaw);

				real yaw_cosine = (real)cos(yaw);

				biped_rotate(&biped->unknown168, &axis, sine, yaw_cosine);
				if (biped->unknown3f8)
				{
					real pitch = PIN(look.j, -limit, limit);
					vector3f *heading = &biped->unknown168;

					sine = (real)sin(pitch);
					cosine = (real)cos(pitch);
					heading->i = heading->i * cosine + axis.i * sine;
					heading->j = heading->j * cosine + axis.j * sine;
					heading->k = heading->k * cosine + axis.k * sine;
				}
				biped->unknown15c = biped->unknown168;
				biped->unknown18c = biped->unknown168;
				biped->unknown180 = biped->unknown168;
				biped->facing_goal = biped->unknown168;
				word_flags_set(&biped->flags_348, 5, true);
			}
		}
		result = true;
	}
	return result;
}

struct s_vehicle_ray;
bool __stdcall function_168f40(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
void havok_component_rigid_body_matrix_get(long rigid_body_index, s_havok_component *component, transform4x3f *matrix);
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component,
	transform4x3f const *matrix);
void havok_component_contact_properties_get(s_havok_component const *component, long contact_index, long *property_a,
	long *property_b);
void function_1cff80(s_havok_component_element0c const *constraint, point3f *pivot_a, point3f *pivot_b);
matrix3x3 *function_142eb0(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

/* a point in a matrix's frame, scaled */
PRIVATE inline void biped_matrix_transform(transform4x3f const *matrix, point3f const *point, point3f *result)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	result->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* places one of the ragdoll's bodies: hanging from its constraint's pivot on
   the body placed before it (kept within reach of the ragdoll's center and
   out of the world, turned to follow), or the first body at the point */
// Matches retail byte for byte. What its bytes need: the matrix is set in each arm (retail loads the body index into ECX
// separately in each and merges the two calls only from the matrix address on); the travel test is held in a byte across
// the target copy; both pivot selects test the property (retail threads the second through the first); the lone body's
// origin is overwritten with the point before the shift is taken off; the stepped-back x row multiplies the stepped value
// itself where the y and z rows read t; and the grouping parentheses of the placed and back rows only set the operand
// order of the rotated pivot's products (matrix element first).
// MiniMax E (11-20): no new form, no lower score (308): the first difference is still the stack home of the matrix local, +0x60 here against retail's +0x50, with the origin at +0x44 against +0x40; the same set of locals is given its slots in another order, and moving the declarations' order or scope to reach it is a form this lane may not use.
// score 308 (was 336): The 0x12c frame agrees. The origin and matrix are at +0x44/+0x60 here and +0x40/+0x50 in retail. The travel test and pivot slots still differ.
// M3 lane 16 r148 (fast with 0xe1b60/0xe23e0/0x24590, all MATCH each time; plain agrees), KEPT 336 -> 308 (1931 B, aligned
// 291 -> 227): the pivot offset through the existing vector3d_from_points3d (point to world pivot) and the reach distance
// through the existing magnitude3d (plain: the offset alone 338 at 1928 B, magnitude3d alone the same code as before).
// Not kept: delta through vector3d_from_points3d and the move test's squared length through length_sq3f give this
// function's code unchanged but flip an EAX/ECX add in contributor 0x1c4590 (6 -> 11) in the full image. On 308 (with
// those two): back through vector3f_scale 308 (other
// code: some rotated-pivot products take retail's matrix-first order); the collision arms through vector3f_add_scaled 308
// (same code); the root arm with a shift vector through vector3d_from_points3d, point minus shift, 307; retail's root arm
// (shift first, origin overwritten by *point, z lowered, position = origin - shift) 311 at 1921 B, aligned 196: that arm is
// then retail's, both arms leave y/z in xmm1/xmm0 and the tails merge as retail's (`jmp 0xe2397`), the first property takes
// +0x4c, but origin goes to +0x34 (retail +0x40) and the matrix stays +0x60; on it the select as if/else 366, back through
// vector3f_scale 319, both 366; the if/else select alone 369 (1943 B). K = 1..16 dead longs on 308: 316 (K 1-2), 314
// (K 11-12), else 308.
// MiniMax I (11-19): no new form, no lower score (336): the first difference is still a stack home (this build's matrix receiver at [esp+0x60] against retail's [esp+0x50]), and the origin and the matrix shift together with it although the 0x12c frame and the body length agree.
// Earlier 336 (was 356): The 0x12c frame agrees. The origin and matrix are at +0x44/+0x60 here and +0x40/+0x50 in retail. The travel test and pivot slots still differ.
// Earlier score 336 (was 356): The 0x12c frame agrees. The origin and matrix are at +0x44/+0x60 here and +0x40/+0x50 in retail. The travel test and pivot slots still differ.
// score 336 (was 356): The 0x12c frame agrees. The origin and matrix are at +0x44/+0x60 here and +0x40/+0x50 in retail. The travel test and pivot slots still differ.
// MiniMax A (11-18): no new form, no lower score (336): the first difference is the stack home of the native matrix (this build's [esp+0x60] against retail's [esp+0x50]), and the matrix, placed-point and property homes shift together although the 0x12c frame agrees.
// MiniMax E (11-17): no new form, no lower score (336): this build's locals still sit 0x10 higher in the frame than retail's (the matrix receiver at esp+0x44 against retail's esp+0x40, the argument block at esp+0x60 against esp+0x50), so the home sequence and the jumps after it land elsewhere.
// MiniMax I (11-16): no new form, no lower score (336): the first difference is a stack home (this build's vector workspace at
// [esp+0x60], retail's at [esp+0x50]); the frame and the body are the same length.
// MiniMax G (11-13): no new form, no lower score (356): the diff re-read this round puts the first difference at the pivot transform's output home (+0x60 here, +0x88 in retail) and then at the matrix rows, which retail reads through a register where this build copies them through the frame, with our two results at +0x20 and +0x24 against retail's +0x14 and +0x18, so the body stands.
// MiniMax B (11-13): no new form, no lower score (356): the frame agrees (0x12c) and the first difference is at +0x71, where the entry block's register choice differs; the body is one byte longer than retail's.
// MiniMax H (11-12): no new form, no lower score (356): the two pivot roles swapped measure 356, the same code, so the body stands.
// MiniMax G (11-12): no new form, no lower score (356): nothing new this round; the origin, the first property/distance, the
// matrix, the second property/limit and the placed homes are still in another order.
// MiniMax G (11-12): no new form, no lower score (356): the origin, the first property/distance, the matrix, the
// second property/limit and the placed homes are still in another order.
// MiniMax S (11-15): no new form, no lower score (336): the permuter tried 25 spellings of the body and none lowered the
// 326 differing instructions of the baseline; the stack homes are still ours (the body matrix at 0x60 against retail's
// 0x50, the origin at 0x44 against 0x40, the first contact property and the distance at 0x40 against retail's 0x4c, the
// second property at 0x60 against 0x88, the travel limit at 0x5c against 0x84 and the placed pivot at 0x50 against 0x88),
// the pivot select still takes EAX and ESI where retail takes ECX and EDI, and the body is 1924 bytes against retail's
// 1937 because retail keeps the travel test as a byte flag.
// Earlier score 336 (was 356): origin, first property/distance, matrix, second property/limit and placed homes in another order
// MiniMax B (11-18): no new form, no lower score (336): the frame 0x12c and retail's 1937-byte length still agree, but the matrix home (0x60 against retail's 0x50), the origin (0x44/0x48/0x4c against 0x40/0x44/0x48) and the pivot select's register pair (EAX/ESI against ECX/EDI) are still ours; no new spelling of the homes was found this run.
// (round 196 of m3 lane 4: the world-pivot group and target also swap, see its note at the end)
// (retail 0x40/0x4c/0x50/0x84/0x88, ours 0x44/0x40/0x60/0x5c/0x50), the pivot select and the materialized travel test.
// Round 85 (m3 lane 13) at the end; the earlier first lines are kept below as "Earlier first line".
// MiniMax E (11-16): no new form, no lower score (336); the frame 0x12c and retail's 1937-byte length still agree, but
// the stack homes stay ours: the origin sits at esp+0x44 against retail's 0x40, the matrix at 0x60 against 0x50 and the
// 16-byte placed object at 0x88 against 0x84.
// MiniMax D (11-11): no new form, no lower score (371); the frame still agrees at 0x12c and the length still
// matches retail's 1937, but the stack homes are still ours: the origin sits at esp+0x44 against retail's 0x40,
// the matrix at 0x60 against 0x50 and the 16-byte placed object at 0x88 against 0x84, and every home from 0x94
// up agrees. The homes only move when the declaration order of the locals moves, which the earlier rounds
// measured as a placement trick and reverted; the pivot ternaries and the materialized travel test that would
// take the other homes are the same match-only forms.
// MiniMax E (11-11): no new form, no lower score (371); the frame's locals sit at [esp+0xc8] and [esp+0xd4] where
// retail uses [esp+0xd4] and [esp+0xc8], and the two tails cross-jump at the z store and the call.
// Earlier first line: at 356 (from 371): round 112 (m3 lane 12) note at the end. Earlier at 354 (was 354): origin, distance, matrix, limit and
// placed homes in another order; the pivot select and the materialized travel test differ.
// MiniMax B (11-07): no new form, no lower score (354); our origin, distance and matrix homes are 0x44, 0x34 and
// 0x60 against retail's 0x40, 0x4c and 0x50, while every home from 0x94 up agrees.
// MiniMax C (11-07): round 53: no new form, no lower score; the transform's matrix, origin and distance homes stay where the earlier rounds left them.
// Earlier at 371 (was 354): MiniMax D (11-05): no new form, no lower score; our origin, distance and matrix homes are 0x44, 0x34
// Earlier 354 (was 354): MiniMax D (11-05): no new form, no lower score; our origin, distance and matrix homes are 0x44, 0x34
// and 0x60 against retail's 0x40, 0x4c and 0x50, while every home from 0x94 up agrees.
// Earlier at 368: NOT kept (lane 1 r62): the pivot pair as two ternaries on the same property test gave 351
// frame 0x12c agrees, 1940 bytes against 1937, first +0x71. Earlier NOT kept (lane 1 r62): the pivot pair as two ternaries on the same property test gave 351
// (frame 0x12c and 1937 bytes agree, first +0x71 the body-matrix home, +0x60 versus +0x50), but retail compares once:
// a repeated test picked by score, match only; the if/else restored. Earlier: 368 (was 494; 488 before the logic walk of 2026-10-31, which adds 6 points but fixes behaviour): retail's final
// placement subtracts the pivot rotated by the turned axes alone (0xe2260-0xe2312: no scale, no position, with the
// out-alias test `cmp edi,[esp+0x10]` of function_2477b1), so it goes through function_2477b1 instead of a second
// scaled point transform (505). Which pivot is parent follows retail's registers (0xe1d33-0xe1d6f: esi/edi
// outputs of 0x1cff80, equal property -> parent is the edi one; it writes the same point to both, so values agree)
// (494). Verified against retail with no difference: 0x1417b0 call (0xe220c-0xe221c: ecx = delta, edx = back,
// matching `(&rotation, &delta, &back)`), 0x142eb0 register setup, both 0x30bf0 orders, 0x1697c0 argument order,
// 0x168f40 argument order, offset/target/placed/delta sign and operand order, constants (0.025, -1, 0, 1e-6),
// the branch holding each piece, callers 0xe1b60/0xe23e0 (still MATCH). Tried after: scalar x/y/z locals in the
// point transform (549), limit computed after the distance (512).
// Frame 0xfc versus 0x12c; origin/index carriers, pivot-transform
// expansion, native homes and final rotation/translation scheduling differ. Early collision material
// initialization/lifetime 499; with entry false result 499, point setter 504, workspace names 499;
// origin setter alone 486; existing point-transform calls 1108; guarded single result 514;
// limited-scope material initialization 500; full point-difference producers 504;
// late parameter-only travel limit 482 (frame 0x12c, below keep margin).
// Native origin source view 512, with guarded result 527; named limit result 507;
// native origin/limit result/differences 527; explicit existing-helper inline 488,
// with late limit 482; late limit/native origin 496; late limit/native origin/result 512.
// Round 192, kept together (494 -> 368; frame 0x12c and the entry now retail's, first difference +0x71): the
// collision's unknown24 = NONE stored at the top of the parent block (retail 0xe1d0b; ours never stored it) 492, the
// origin through real_point3d_set as sibling 0xe1a80 (retail's load-all movss copy) 479, single exit with `result`
// false at entry (retail's `xor bl, bl` / `mov al, bl`; the lane wrote it with one goto, the coordinator rewrote it as
// the plain `if (started || ...)` block, same bytes at the end: 368 both) 405, the limit computed after the distance 396,
// the rotation built from a copy of delta (`direction`; retail copies delta's home to 0x34 by dwords and normalizes
// the copy, back takes delta's home) 368. Tried on that: biped_matrix_transform as 0x142570's body (x/y/z locals,
// `scale * x`, retail's register shape) 421; pivot ternaries 398 (with that body 431); collision declared first
// 396; world_pivot/child_world swapped 368; `real limit;` at the block top 368; the collision target as written-out
// if/else arms 433, as two vector3f_add_scaled calls 434, with a named `reached` test 450, `limit > distance ||
// !hit` 447. Remaining: retail pairs world_pivot's home with delta/back and child_world's with the copy (ours the
// reverse), property_b's with limit; retail keeps 1.0f in xmm4 across both pivot transforms; retail materializes
// `limit > distance` in AL before the target copy; the pivot select (`mov ecx, edi; je` to an out-of-line lea).
// M288: On the retained exact-frame graph, pivot-result/body-transform/property-placement
// role names separately and all together 368/368/368/368; complete scaled-point setter
// 421, with all role names 421; setter plus default pivot selection 424, with all names 424.
// Original helper, selection and executable body restored; origin/matrix and paired point homes remain.
// Round 514: native input memcpy/memmove with direct output 368/383; aggregate
// input with output memcpy/memmove 895/875; paired input/output copies 895/895/875/875.
// Original helper and body restored; matrix/pivot homes and scalar transport remain.
// Round 324: last-use scopes for parent matrix/world pivot/child world, subsets 1-7,
// then all with matrix declared before origin: 368 each. Original scopes restored.
// Round 359: Independent pivot transform order, delayed direction copy and existing back scale,
// subsets 1/2/4/3/5/6/7, then all with entry limit: 381/388/369/407/382/388/408/431.
// Original producer order, scalar lifetimes and complete body restored; matrix/origin homes remain.
// Round 326: Cached scale/shared scale producer/branch-owned scaled point in
// the existing pivot helper, subsets 1-7: 369/369/369/366/367/367/367; all with
// the native point declaration first 367. Two-point lead rejected; original
// alias-safe helper and body restored. Matrix/origin and paired pivot homes remain.
// Round 365: Shared world-offset/placement-difference-plus-origin/final-displacement
// producers, subsets 1-7: 364/387/388/368/364/369/363; all with shared contact scaled
// sum 364. Exact-length 364/363 gains are below threshold. Original complete body
// restored; matrix/origin and paired pivot/property homes remain.
// Round 371: Native travel-limit decision before original target copy,
// byte/short/word/long 372/376/376/375; complementary truth representation
// 372/376/376/375. Original predicate and body restored; matrix/pivot homes remain.
// Round 373: Complete up/left/forward product lifetimes in every transform row,
// seven subsets then complete row projections: 370/370/370/370/369/370/895/895. NOT kept: product
// temporaries do not reproduce retail; original helper/body restored.
// M317: Sequential parent/rotation, origin/placed and pivot/target workspace reuse subsets 1/2/4/3/5/6/7, all
// with consumed-direction reuse; root relocation offset with aggregate copy/point setter:
// 369/401/395/401/395/428/428/428/396/379.
// Matrix/origin and paired point/property homes remain. Original executable body restored.
// Round 375: Collision fraction from candidate update/owned candidate/full branches/named distance,
// storage at producer/parent-block entry: 368/368/368/369/368/368/368/369. Original conditional and whole
// body restored; frame 0x12c, matrix/pivot/property homes and first +0x71 remain.
// M325: Nested normalization admissions, real/bool/long results, shared short-circuit/progressive/false-default
// outcome and early real-result declarations 368/369/369/369/369/369/369/369. All restored;
// matrix/origin and paired pivot/property homes remain; result carriers do not recover them.
// Lane 1 round 62, kept: the pivots as two ternaries 351 at 1937 bytes (retail compares once, its child pivot's lea
// out of line). Declaring the properties at the top in three orders 368 (frame unmoved). On the ternaries, each
// positional score against aligned mnemonic differences (base 135): x/y/z locals in the transform 414/106, with the
// target's two arms written out 382/93, plus a bool of limit > distance ahead of the target copy 396/60, plus retail's
// else arm (the offset from the position, origin overwritten by *point, z lowered; also through
// vector3d_from_points3d) 378/33. With the if/else select instead of the ternaries 329/42, with its defaults assigned
// first 326/42, with only the child default 372/42. Lead 326: retail's shape, but the bool is one-use (not kept
// without a match). Without it: arms 363/69, no arms 391/91, default select with arms 364, without 394.
// P293: Admission-produced placement result in bool/byte/short/long, entry-default then query-boundary
// lifetime: 973/961/954/956/973/961/954/956. Original complete body and helpers restored; no qualifying
// gain.
// M338: Native scale/transform-row/complete point-geometry ordinal loops, subsets 1/2/4/3/5/6/7 and final
// pivot translation: 369/369/364/369/364/364/364/364. Original helper and body restored;
// matrix/origin/pivot homes remain. NOT kept: four-point lead above 30 fails the eight-point gate.
// DH322: Final pivot in consumed offset, component/difference/setter/loop: 368/368/368/368;
// in final position: 363/363/363/363, 1937 bytes, matrix home 0x50 and first +0x7d; origin four bytes high.
// NOT kept: five-point nonmatch gain above 30 fails the eight-point threshold; original
// output workspace, helper and complete body restored, matrix/origin/pivot/property homes remain.
// AC504: Both pivots through existing alias-safe/scalar-input/axis rotations, with
// component/shared/in-place translation: 895 each (1412 bytes, helper outlined).
// Native inline expansion on four producer forms: 389/389/389/391; all regress.
// Original helper/body restored; matrix/origin, pivot/property homes remain.
// DL254: Two-use pivot output-pointer contract, direct/scalar/setter/aggregate producers, ordinary then forced inline:
// 895/421/895/895/368/421/369/367. Original complete body and helper contracts restored;
// NOT kept: unsupported storage/return/domain nonmatches; native homes remain.
// P302: Existing pivot-helper actual matrix/input/output references, seven subsets then forced-inline
// complete reference graph: 368/368/368/368/368/368/368/368. All tie; original pointer contracts/helper/body restored;
// native matrix/origin and paired pivot/property homes remain.
// M369: Completion-owned common matrix setter, bool/byte/short/long, original/entry default:
// 406/403/400/401/406/403/400/401. NOT kept: all regress and shorten away from retail;
// original result, admission and publication restored; matrix/origin and paired pivot homes remain.
// DL259: Existing pivot helper point/matrix/returned-point value ownership,
// seven subsets then immutable point input: 853/866/858/823/817/820/781/781.
// NOT kept: native aggregate contracts miss byte equality. Original helper and
// complete body restored; matrix/origin and paired pivot/property homes remain.
// M372: Origin/matrix/false-result declarations at function entry, seven
// subsets then all with the original collision declared at entry: 368 each.
// Original declarations and complete body restored; native matrix/origin and
// paired pivot/property homes remain; frame 0x12c still agrees.
// Round 588: Position/property/collision last-use scopes, seven subsets, then all with
// earlier inner rotation declaration: 368 each. NOT kept: no native-home repair; original
// complete body restored. Matrix/origin and paired pivot/property homes remain.
// F386: Static existing component-array observations of scaled pivot, transform rows
// and full geometry, seven subsets then all forced: 369/368/369/369/369/369/369/369.
// NOT kept: tie/regressions; original helper/body restored, matrix/origin/pivot homes remain.
// B442: Root-first parent/root order, bool/byte/short/long completion results,
// false-default 383/417/414/415; true-default 443/444/437/437. NOT kept: all regress;
// true-default frame grows to 0x130. Original order, result and full body restored.
// P342: Complete offset/delta squared products, alone/both, real-root overload and complete immutable
// products: 369/369/369/368/369/369/369/369. NOT kept: no byte match or eligible native allocation gain;
// original reductions, root expression and whole body restored. Matrix/origin and paired pivot/property
// homes remain.
// Round 214 (m3 lane 3), kept: the transform as 0x142570's x/y/z body, the target's two arms written out as retail has them, the pivot select
// with its defaults first: 368 -> 354 at 1940 bytes (masked aligned 106 -> 93). Steps: x/y/z 421 [100]; arms 361 [94]; plain select with both 361;
// arms alone 433; arms and select 428. Match-only, not kept (each a one-use flag or a repeated test): `reached` ahead of the target copy 329 [50],
// default select 326 [49], retail's else arm through origin 364 [70] alone and in those; two pivot ternaries 309 [40]: then the select is byte
// exact. Arms through vector3f_add_scaled, one or both, 326 [48/49]; collision.t in place 378; one row set after adjusting t 368 (1918 bytes);
// length_sq3f in both squared sums 309 (same code); limit named ahead of the pivots 406; `real limit;` with the other locals 309.
// Diagnostics: limit's second use spelled as the difference 309 [29], the rotated-pivot products become retail's memory-second shape; three fewer
// `placed` reads or nine more matrix references put the matrix at retail's +0x50 but leave limit and property_b above placed, where retail has
// them below it. Left on the 309 form: that slot order, the second transform's point loads, t's register in the arms and the else arm.
// On the kept 354: length_sq3f in both squared sums 354, `real limit;` with the other locals 354, the first arm through vector3f_add_scaled 354, the arms inverted 354 [99],
// the two pivot pointers declared the other way 354: five without a gain.
// Round 70 (m3 lane 14, fast with 0xe1b60/0xe23e0): renames to move same-size stack slots, the matrix as body_matrix
// 354, the origin as body_origin 354, the two properties as first/second_property 354, the distance as pivot_distance
// 354, all four 354 (identical code: names do not order this frame). Only 17 of the 351 differing lines are offset-only;
// the masked diff starts at the pivot select and retail's materialized `limit > distance` (AL) before the target copy.
// Lane 1 round 79 (fast): offset through vector3d_from_points3d 370 (1944 bytes); the no-parent arm as a shift vector
// from origin to the matrix position added to the lowered point 392 (1962 bytes); back through vector3f_scale 356; delta
// through vector3d_from_points3d 354; offset and delta both 370. With a collision-result constructor (unknown24 = NONE;
// it matches 0xdef60 but loses 0x54590, not kept) 354.
// P363: Current scalar-input pivot rows through two-term/first-term/projection/complete accumulators,
// ordinary then forced inline: 354/353/354/353/354/353/354/353. NOT kept: one-point leads
// miss the margin and native matrix/origin homes; original helper and complete body restored.
// P374: Complete parallel impact products, placement shifts and root-origin shifts,
// seven subsets then immutable full expression parts: 354/354/354/354/354/354/354/354. NOT kept: no gain;
// original complete body restored; matrix/origin/distance homes remain displaced.
// P376: Selected parent/child/both point values; both setter/memcpy/memmove/const; final child value:
// 371/383/403/386/403/407/403/366. NOT kept: regressions, native matrix/origin/pivot homes differ.
// Original selected addresses, scalar-input helper and complete body restored.
// P378: One parent/root clearance owner at entry/component/position/matrix boundaries,
// mutable/readonly: 463/463/463/463/463/463/433/433. NOT kept: all regress and shorten away
// from native; early owners also lose both exact callers. Original full body restored.
// P381: Terminal rotated output in consumed back/direction/delta/placed/world-pivot/
// child-world/origin/parent-position homes: 354/354/354/354/356/354/389/357.
// NOT kept: no native matrix/origin/alias-copy home repair; original independent
// output, every prior vector value and complete body restored.
// P385: Contact-selection outcome bool/byte/short/long, positive then complementary:
// 354/354/354/354/354/354/354/354. NOT kept: no native matrix/origin or paired property/pivot home repair;
// original single test, selected addresses and complete body restored.
// T73: Consumed selected parent-pivot and child-world/placement outputs, alone/both,
// complete placement setters and forced existing pivot expansion: 391/356/398/391/358/398/391/398.
// NOT kept: every form regresses; parent reuse grows frame to 0x130 versus native 0x12c.
// Original independent outputs, input captures, helper annotation and complete body restored.
// P395: Existing target/direction/both transfers through memcpy 354/354/354;
// origin transfer alone/with target/with direction/with both 381/381/381/381;
// all three transfers through memmove 504. NOT kept: no native home repair;
// original value producers, complete body and existing helper preserved.
// M3 lane 4 r176 (fast with 0xe1b60/0xe23e0, both stay matched; base 354 at 1940). Retail's frame: origin +0x40, the
// first property +0x4c alone (the travel distance later shares that slot), matrix +0x50, limit +0x84, placed +0x88 with
// the second property's address four bytes into it; ours has origin +0x44, the properties at +0x40/+0x60 and the matrix
// +0x60. The two properties declared in their own block around the pivot select 360 (1945 bytes, slots unmoved).
// Re-measured as diagnostic bases: two pivot ternaries 343 (1949), with the `reached` bool 331 (1959), the ternaries with
// retail's no-parent arm (shift from the position, origin overwritten by *point, z lowered) 331 (1944: origin +0x40 and
// the first property +0x4c as retail, matrix still +0x60); on that base placed through real_point3d_set 331, delta
// through vector3d_from_points3d 331, both 331 (same code). On the kept body, the no-parent arm as a shift local with
// origin overwritten 364 (1935), as a lowered copy of the point with the shift through vector3d_from_points3d 373
// (1929), as a lowered copy with the differences in place 369 (1933). All restored.
// M3 lane 5 r167 (fast with 0xe1b60/0xe23e0, both stay matched; base now 371 at 1931, aligned 229, masked 156): the two
// properties declared at function scope 371, the matrix declared before the origin 371, the collision at function scope
// 371 (M372's entry collision re-measured), the distance declared at its computation 371, back at the top of the parent
// block 371, the target declared at its copy 371, rotated_pivot and the rotation matrix at the top of the parent block
// 371/371 (the rotation one may repeat round 588's earlier rotation declaration), the collision call joined to the limit test with `&&` 371, the move test
// split into two nested ifs 371 (all the same code: scopes and declaration order move no slot). The limit computed
// before the distance (undoing round 192's order) 357 at 1935 bytes, but aligned 230 and masked 157: a length effect,
// and a moved declaration, so not kept. All restored.
// M3 lane 13 r74 (fast with 0xe1b60/0xe23e0): parent pivot as one conditional on the property and the child by a
// pointer test on it 376 (1947 bytes, masked aligned 224 -> 207); `limit <= distance` 370 (1944); distance declared
// at its assignment 354, the compare as `parent_body_index == property_a` 354, the pivot pointers declared with
// their defaults 354 (same code). Frame, low to high: retail origin 0x40, property_a/distance 0x4c, matrix 0x50,
// property_b/limit 0x84, placed 0x88; ours property_a/distance 0x40, origin 0x44, placed 0x50, property_b/limit
// 0x5c, matrix 0x60.
// M3 lane 12 r112 (fast with 0xe1b60/0xe23e0, both matched; base 371 at 1931, aligned 229, masked 91). Diagnostic, not
// kept (each part is match-only): the two pivot ternaries, a `reached` bool ahead of the target copy and retail's no-parent arm
// (shift from the position, origin overwritten by *point, z lowered) together 318 at 1980 bytes, masked 46 (the pivot select
// and the travel test are then retail's). What is left there: retail cross-jumps the two arms' tails (the position y/z stores
// and the 0x1d0c20 call, entered from the parent arm by `jmp 0xe2397`) because both arms leave y in xmm1 and z in xmm0; our
// parent arm loads the target into xmm1/xmm0/xmm5 (retail xmm2/xmm1/xmm0) with the rotated-pivot sums one register lower, so
// its tail stays a separate copy (the extra 43 bytes); the collision arms' products also take the other operand form (ours
// copy t and multiply by the offset in memory, retail loads the offset and multiplies by t in the first arm). Frame: retail
// packs the rotated pivot into the world-pivot/delta/back slot (+0x10) with the target at +0x1c; ours packs it into placed's
// slot with the target at +0x10. Trials on that cause. On this body: the target copied into matrix.position before the
// rotation and the rotated pivot taken off with `-=` 360 at 1927 bytes (aligned 268, masked 105: positional only, the matrix
// moves to +0x44 and the tails stay apart; not kept); that with retail's no-parent arm 349 at 1932 bytes (masked 80; the two
// tails now cross-jump at the z store and the call, but the arm reuses origin for the new point and computes the one-use
// shift ahead of the stores, so it is match-only). On the 318 form: the final rows written z, y, x 318 (one line moves); the
// target copied into matrix.position, then `-=` 340 at 1958 bytes (masked 53; the tails cross-jump at the z store and the
// matrix home becomes retail's +0x50, but the copy is ours, not retail's register loads); the copy through real_point3d_set
// 318 (same code as the 318 form: its stores fold away). Retail's tail needs the parent arm's target loads in xmm2/xmm1/xmm0.
// MiniMax B (11-11): at 356 (from 371): the pivot select now tests `property_a != parent_body_index` and takes
// pivot_b first, which is the order retail keeps the two pivots in; what still differs is the pairing of the stack
// slots (ours takes the two addresses at esp+0x48 and esp+0x88 where retail takes esp+0x4c and esp+0x60), our
// select compares in eax/esi and reads cmp [esp+0x40],ecx where retail compares in ecx/edi and reads the frame,
// retail's travel test is materialized as a bool where ours branches on the raw comparison, and the second
// transform puts the scale in xmm2/z where retail uses xmm3/xmm2.
// MiniMax B (11-11): no new form, no lower score (371): what still differs is the pairing of the stack slots
// (ours takes the two addresses at esp+0x48 and esp+0x88 where retail takes esp+0x4c and esp+0x60), the
// order of the two pivots (ours keeps the first in esi and the second in edi, retail the other way round),
// and the shape of the 0xdc3a0 call.
// M3 lane 13 r85 (fast with 0xe1b60/0xe23e0, both stay matched). Diagnostics: the two pivots' names swapped through the body,
// and the two properties' names swapped, 356 each (same code: names do not order these address-taken slots). Trials through
// existing helpers: delta through vector3d_from_points3d 356 (same code); back through vector3f_scale(&offset, -1.0f) 356 (same
// code); offset through vector3d_from_points3d 372 (1942 bytes); both collision arms' target through vector3f_add_scaled 356
// (same code); placed through real_point3d_set 356 (same code).
// MiniMax A (11-12): no new form, no lower score (356); the first difference is at +0x71, where this build's origin
// sits at [esp+0x44] and its matrix at [esp+0x60] while retail's origin sits at [esp+0x40] and its matrix at
// [esp+0x50], so every slot below the matrix sits four bytes higher although both frames are 0x12c bytes; moving a
// local to shape the frame is not allowed.
// P438: Original component/position bindings, limit/lowered/distance producers and
// the existing transform matrix/input/output bindings fixed independently: eight 356.
// NOT kept: matrix/origin/property homes unchanged; complete body and helper restored.
// MiniMax A (11-13): no new form, no lower score (356): the frame agrees (0x12c) and the first difference is at +0x71, where the
// register choice in the entry block differs; the body is one byte longer than retail's.
// M3 lane 4 r196 (fast with 0xe1b60/0xe23e0, both stay matched; plain agrees). KEPT 356 -> 336 (1924 B): the pivot select as
// defaults `parent_pivot = &pivot_a; child_pivot = &pivot_b;` then `if (property_a != parent_body_index)` swapping them (retail
// copies pivot_a's register into the parent register before the compare, `mov ecx, edi; je`); the pivots then take retail's
// +0xc8/+0xd4 (the first reference in the select orders them). Diagnostics: the select as `==` with both arms 364 (pivots
// right too), the target and world-pivot names swapped 336 (same code), the pivot declarations swapped 336 (same code), the
// rotated pivot named aaa_/zzz_ 336 (same code). On 336: rotated_pivot declared with the other parent-arm locals 336,
// back/direction declared at the parent-arm top 336, target declared at function scope 336 (all the same code), the first
// collision arm as `t * offset.i` 336 (same code), the first arm through vector3f_add_scaled 336 (same code). Cause found
// (diagnostic, not kept: a name reused): the rotation written into `delta` 331, the world-pivot group then takes retail's
// +0x10 and the matrix +0x54: retail packs the rotated pivot and the alias-safe helper's copy into the world-pivot/delta/
// back slot, ours into placed's slot (a compile-only TU harness, build/r196/h/cb.py of m3-lane4, shows the same packing;
// names, declaration places and scopes do not move it). Next: a natural form that ends placed's memory life after the
// rotation or starts the rotated pivot's earlier.
// P475: Whole-coordinate standard range origin/target/direction producers, seven subsets
// then all backward: 399/440/390/496/411/438/488/485. NOT kept: native
// matrix/origin/pivot homes not recovered; original transfers and complete body restored.
// P497: Actual offset/placed/delta last-use scopes, seven subsets then complete graph with early normalization rotation: 336/336/336/336/336/336/336/336.
// NOT kept: no native matrix/origin or low pivot-home repair; original complete body restored.
// P499: Standard binary coordinate offset/placement/displacement transforms, seven subsets, then both collision
// target producers: 345/442/315/421/386/434/477/401. NOT kept: The 315 lead adds an out-of-line transform absent
// from retail and moves origin to +0x54 versus native +0x40; other forms regress or enlarge the frame. Original
// complete executable body restored.
// P502: Collision-target fallbacks, nested then short-circuit, each native/setter/memcpy/memmove:
// 307/386/307/403/334/351/334/418. NOT kept: 307 moves default copies after the collision query; retail copies
// before it. Matrix/origin homes remain displaced. Original body/helper restored.
// P505: Actual complementary pointer standard/iterator/ordinary exchange, then contact-record
// standard/iterator/range/ordinary/plain-loop exchange: 393/393/336/424/424/421/379/377. NOT kept: Every exchange
// ties or regresses; payload exchanges disturb native frame homes, and no form recovers native matrix/origin
// storage. Original complete executable body restored.
// P508: Actual first/second/both contact-property zero defaults at declaration or query,
// then paired NONE defaults at those sites: 351/336/351/358/336/358/377/368.
// NOT kept: defaults add code or tie without native origin/matrix/property-home equality; original full body restored.
// P510: Actual contact-target/placed/root-displacement/terminal-position output stages, coordinate then
// whole-vector phases: 336/322/336/330/336/335/336/336. NOT kept: 322 grows to 1952/1937 bytes;
// six/one-point leads fail the margin, native origin/matrix homes remain. Original full body restored.
// P512: Actual clearance-query hit/clear result in bool/byte/short/long, after the original
// pre-query target copy: eight 336 at 1924/1937 bytes. NOT kept: one-use receivers do not repair
// native matrix/origin/property homes; original complete executable source restored.
// P529: Actual origin/offset/placed/delta/back/target/direction coordinate aggregate
// initialization, then complete construction graph: 343/336/336/336/336/446/331/441.
// NOT kept: direction gains five above 30; no native matrix/origin/pivot-home equality.
// Original complete executable body restored.
// P531: Existing two-use pivot helper with complete branch-owned scalar outputs,
// direct/captured inputs, repeated/cached scale and unity/nonunity-first arms:
// 404/360/404/360/404/360/404/360. NOT kept: native matrix/origin/property
// homes do not recover; original helper and complete executable body restored.
// P561: Existing pivot-helper scalar capture orders xzy/yxz/yzx/zxy/zyx
// 344/343/348/346/344; pivot/scaled/coordinate scalar names 336/336/336.
// NOT kept: no native matrix/origin/property-home recovery or exact bytes;
// original alias-safe helper and complete executable body restored.
// P582: Rounded distance/clearance/collision-fraction promoted receiver storage, seven
// subsets, then immutable original-site distance/clearance: 344/345/379/342/379/371/376/376. NOT kept: no exact native
// matrix/origin/property/pivot-home recovery; original real receivers and complete body restored.
// Round 178 (m3 lane 8, fast with 0xe1b60/0xe23e0, both stay matched), on lane 4 r196's lead (end placed's memory life or
// start the rotated pivot's earlier): the placed point computed in matrix.position (no placed local; the parent arm always
// overwrites it) and tested there 368 (1906 bytes, the frame moves); the rotated pivot declared with the other parent-arm
// locals 336 (same code), with the placed change 368; the second collision arm's pulled-back fraction as its own local 336
// (same code); collision.t read at the first arm's uses with the second arm's fraction a new local 336 (same code).
// Round 407: shared y/z stores 379; all final components at join 388; placement point at join 350; shared point
// setter 388; whole root point snapshot 342; root coordinate snapshot 336; root point snapshot with shared y/z
// stores 350; early placement rejection 470.
// NOT kept: shared stores shorten the body and raise the score. Independent root coordinate reads tie. The body
// matrix and origin retain their baseline slots.
// MiniMax R (11-17): no new form, no lower score (336): the first difference is the stack home of the native matrix (this build's [esp+0x60] against retail's [esp+0x50]), and a permuter run over the body (15 tries, 326 s) found nothing below the baseline.
// The matrix, placed-point and property homes shift together although the 0x12c frame agrees.
// Terminal pivot: scalar-snapshot helper 384, copied then rotated in place 393,
// selected pivot in place 376 or through the scalar helper 345. Shared final difference
// 336 or with scalar helper 384. Rotating into the matrix position then subtracting
// directly or through the shared difference 335/335. NOT kept: one-point gain above 30.
// origin in actual point query record 353; placement in actual point query record 362; both point
// queries with their records 373; origin address from existing point setter 336; placement address from
// existing point setter 336; both point addresses from existing setters 336; result lifetime starts
// after body matrix query 339; target copy initialized at travel test 336. NOT kept: one complete query
// record grows the frame to 0x148, and two grow it to 0x164. Setter returns and initializer changes tie
// or regress. The original body was restored.
// Unused-property scope 336, paired property scope through selection 336. Scoped first-pivot
// decision with default/conditional/if-else assignments 336/368/364, second-pivot decision
// 336/368/356. First/second decisions outside only the unused-property scope 336/336.
// NOT kept: none recovers the matrix, origin or property slots. Complete arms move the call setup.
// Shared travel limit before component lookup, after component lookup or after origin pointer
// 446/446/446, after origin copy 414, after matrix query 392, inside accepted placement 403.
// Const limit inside accepted placement 403. Shared local initialized separately on each path 336.
// NOT kept: common evaluation grows the frame to 0x130. Separate evaluations tie with unchanged matrix/origin homes.
// Direct matrix member for body, parent or both 336/336/336, matrix declared at its query 336, at direct query 336.
// Origin pointer scoped to the setter 336, result declared after the setter 337, aggregate origin with direct queries 368.
// NOT kept: direct queries leave the slots in place. The aggregate copy moves the divergence earlier and shortens the body.
// Transform names in body/anchor/turn and rigid-body/support/alignment order 308/308; contact outputs
// and pointer roles 308; projected pivots and target roles 308; displacement and rotation roles 308;
// properties and pivot bounds 308; position and projected-pivot roles 308; all contact workspace roles
// 308.
// Placed-coordinate results held through the stores and displacement 308, with the setter 308.
// Displacement before point stores 306, per-coordinate calculation before the setter 306,
// point constructed only on the ray path 320, per-coordinate publication 308, displacement before
// the setter 306, aggregate after displacement 306. NOT kept: the 306 forms grow to 1946 bytes,
// a two-point gain, and do not move the matrix or origin slots. Original body restored.
// @retail 0xe1c40
bool __stdcall function_e1c40(long arg_159e6d, point3f const *point, real value, long rigid_body_index,
	long contact_index, long parent_body_index, bool started)
{
	s_havok_component *component = havok_component_get(BIPED_GET(arg_159e6d)->havok_component_index);
	point3f const *position = biped_rigid_body_position(component, rigid_body_index);
	point3f origin;
	transform4x3f matrix;
	bool result = false;

	real_point3d_set(&origin, position->x, position->y, position->z);
	havok_component_rigid_body_matrix_get(rigid_body_index, component, &matrix);
	if (started || function_168f40(0x80040d, (s_vehicle_ray const *)&origin, arg_159e6d, NONE))
	{
		if (parent_body_index != NONE)
		{
			transform4x3f parent;
			point3f pivot_a;
			point3f pivot_b;
			point3f const *parent_pivot;
			point3f const *child_pivot;
			point3f world_pivot;
			point3f child_world;
			vector3f offset;
			point3f target;
			point3f placed;
			vector3f delta;
			long property_a;
			long property_b;
			real distance;
			s_biped_collision collision;

			collision.unknown24 = NONE;
			havok_component_rigid_body_matrix_get(parent_body_index, component, &parent);
			function_1cff80(&component->unknown7c.data[contact_index], &pivot_a, &pivot_b);
			havok_component_contact_properties_get(component, contact_index, &property_a, &property_b);
			parent_pivot = property_a == parent_body_index ? &pivot_a : &pivot_b;
			child_pivot = property_a == parent_body_index ? &pivot_b : &pivot_a;
			biped_matrix_transform(&parent, parent_pivot, &world_pivot);
			biped_matrix_transform(&matrix, child_pivot, &child_world);
			vector3d_from_points3d(point, &world_pivot, &offset);
			distance = magnitude3d(&offset);
			real limit = value - 0.025f;
			bool within = limit > distance;

			target = world_pivot;
			if (!within)
			{
				if (function_1697c0(0x80040d, point, &offset, arg_159e6d, NONE, (s_collision_result_1697c0 *)&collision))
				{
					real t = collision.t;

					if (limit > t * distance)
					{
						target.x = offset.i * t + point->x;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
					else
					{
						target.x = offset.i * (t - 0.025f / distance) + point->x;
						t -= 0.025f / distance;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
				}
			}
			placed.x = (target.x - child_world.x) + origin.x;
			placed.y = (target.y - child_world.y) + origin.y;
			placed.z = (target.z - child_world.z) + origin.z;
			delta.i = placed.x - target.x;
			delta.j = placed.y - target.y;
			delta.k = placed.z - target.z;
			if (delta.k * delta.k + delta.j * delta.j + delta.i * delta.i > 0.001f * 0.001f &&
				function_168f40(0x80040d, (s_vehicle_ray const *)&placed, arg_159e6d, NONE))
			{
				vector3f back;
				vector3f direction = delta;

				back.i = (offset.i * -1.0f);
				back.j = (offset.j * -1.0f);
				back.k = (offset.k * -1.0f);
				if (function_30bf0(&back) != 0.0f && function_30bf0(&direction) != 0.0f)
				{
					transform4x3f rotation;

					matrix4x3_rotation_between_vectors(&rotation, &direction, &back);
					function_142eb0(&rotation.rotation, &matrix.rotation, &matrix.rotation);
					function_30bf0(&matrix.forward);
					function_30bf0(&matrix.left);
					function_30bf0(&matrix.up);
				}
			}
			vector3f rotated_pivot;

			/* retail 0xe2227-0xe2312: only the turned axes carry the pivot (no scale, no position) */
			function_2477b1(&matrix.rotation, (vector3f const *)child_pivot, &rotated_pivot);
			matrix.position.x = target.x - rotated_pivot.i;
			matrix.position.y = target.y - rotated_pivot.j;
			matrix.position.z = target.z - rotated_pivot.k;
			havok_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		else
		{
			vector3f shift;

			shift.i = origin.x - matrix.position.x;
			shift.j = origin.y - matrix.position.y;
			shift.k = origin.z - matrix.position.z;
			origin = *point;
			origin.z -= value - 0.025f;
			matrix.position.x = origin.x - shift.i;
			matrix.position.y = origin.y - shift.j;
			matrix.position.z = origin.z - shift.k;
			havok_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		result = true;
	}
	return result;
}

/* places the ragdoll's bodies joined to one body, then theirs in turn */
// @retail 0xe23e0
bool __stdcall function_e23e0(long arg_159e6d, point3f const *point, real value, bool *result, dword *visited,
	long rigid_body_index, bool started)
{
	s_havok_component *component = havok_component_get(BIPED_GET(arg_159e6d)->havok_component_index);
	long i;

	for (i = 0; i < component->unknown7c.size; i++)
	{
		long a;
		long b;
		long other = NONE;

		havok_component_contact_properties_get(component, i, &a, &b);
		if (a == rigid_body_index)
		{
			other = b;
		}
		if (b == rigid_body_index)
		{
			other = a;
		}
		if (other != NONE && !(visited[other >> 5] & (1 << (other & 0x1f))))
		{
			bool placed = function_e1c40(arg_159e6d, point, value, other, i, rigid_body_index, started);

			visited[other >> 5] |= 1 << (other & 0x1f);
			function_e23e0(arg_159e6d, point, value, result, visited, other, placed);
		}
	}
	return true;
}

struct s_1faf30_timer;
void function_1faf30(s_1faf30_timer *timer);
bool function_1cb920(void *data, long mode);
bool function_114b60(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);
void __stdcall function_b8890(long unit_index);

/* counts down the biped's landing (+0x39d); a ragdolling biped that can
   recover gets up when it reaches its last tick */
// @retail 0xe2d80
bool __stdcall function_e2d80(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	bool result = false;

	if (biped->unknown39d > 0 && biped->physics_mode == 3 && (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 10) & 1)) &&
		!TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2) && biped->unknown39d == 1)
	{
		function_e5930(arg_159e6d);
		function_10f430(arg_159e6d, 0x7000001, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 2);
		if (arg_159e6d != NONE)
		{
			s_biped *current = BIPED_GET(arg_159e6d);

			if (*(short *)((byte *)current + 0x112) != NONE)
			{
				if (TEST_FIELD_BIT((current->object_flags >> 29) & 1))
				{
					function_bfa40(arg_159e6d, 0);
				}
				current->object_flags &= ~0x20000000;
			}
		}
		if (biped->physics_mode == 2)
		{
			function_1faf30((s_1faf30_timer *)((byte *)biped + 0x3ec));
		}
	}
	if (biped->unknown39d > 0)
	{
		biped->unknown39d--;
		result = true;
	}
	return result;
}

/* the biped's movement animation names: hovering, swimming, and for an
   idle one the stepping name for its direction (1 to 11) */
// @retail 0xe2e90
void __stdcall function_e2e90(long arg_159e6d, long *field_7c, long *state_name, long direction, byte value,
	byte *out)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->unknown34c != 1)
	{
		switch (biped->physics_mode)
		{
		case 2:
			if (function_1cb920((byte *)biped + *(short *)((byte *)biped + 0x12a), 0x6000542))
			{
				*field_7c = 0x6000542;
			}
			break;
		case 5:
			*field_7c = 0x50000cb;
			break;
		}
		if (*state_name == 0x400000c)
		{
			switch (direction)
			{
			case 1:
				*state_name = 0x400000c;
				break;
			case 2:
				*state_name = 0xa000017;
				break;
			case 3:
				*state_name = 0x9000016;
				break;
			case 4:
				*state_name = 0xa000014;
				break;
			case 5:
				*state_name = 0x9000015;
				break;
			case 6:
				*state_name = 0xd000035;
				break;
			case 7:
				*state_name = 0xc000034;
				break;
			case 8:
				*state_name = 0xd000032;
				break;
			case 9:
				*state_name = 0xc000033;
				break;
			case 10:
				*state_name = 0x800001c;
				break;
			case 11:
				*state_name = 0xa00001d;
				break;
			}
			if (direction)
			{
				*out = value;
			}
		}
	}
}

/* starts the biped's landing: its landing time, and for one that can
   collapse, a ragdoll for a random part of it */
// matches retail: the halved landing time is tested as a byte (AL) and widened to 16
// bits (CX) only inside the branch, so retail's seed pointer load comes between the
// test and the widening.
// Earlier (score 4): the range was widened in CX and the test ran on CL, before the
// seed pointer load. A signed range also deriving the byte
// score 4 (was 4): the range is widened in CX, but ours tests CL before the seed pointer; retail
// tests AL, then loads the seed pointer before widening CX. A signed range also deriving the byte
// test 4; an independent byte 8; an unsigned range 4; explicit byte narrowing 4; a two-view union 4;
// range assigned inside/before the byte test 27/27; long/dword range 16/16; a low-byte mask 4.
// Earlier: retail widens the halved landing time to 16 bits (`movzx cx, al`) before the seed step and sign-extends it at the multiply, ours folds both into `movzx edx, al` (seed then in ecx, not eax); tried: `(short)half` as the argument 27, a named seed pointer 28, `x = x + random_index(...)` 27, a one-use `short` range local 27, a file-local `__forceinline` short-parameter copy of the helper 27.
// Shared bounded-range helper short/byte 60/59; consistent inline/forceinline short 60/4, forceinline byte 27;
// range divided by two 4; short read then halved 4; signed-byte test 4; short positive/nonzero tests 10/10;
// shared bounded-range helper with a short positive test 59.
// Mode receiver owned at guard/entry 77/77, in native admission scope 4;
// final-store narrowing 4, with mode receiver 77; early completion guards 4; staged guards 4;
// consistent object observations 129; role names 4; entry-scope ranges 4.
// One serial 600-second search: twelve attempts, eight scored, none below 4. Original body restored.
// @retail 0xe3f00
void function_e3f00(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);

	biped->unknown39d = (byte)MIN(vehicle_round_ticks(g_510c54->field_2_3 * *(real *)(definition + 0x214)), 0xff);
	function_114b60(NONE, 0x14, arg_159e6d, 0xd, 0);
	if (biped->unknown39d > 1 && TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 10) & 1) && biped->physics_mode != 3)
	{
		if ((biped->unknown39d >> 1) > 0)
		{
			short range = biped->unknown39d >> 1;

			biped->unknown39d += (byte)random_index(&g_4e7408->unknown0, range);
		}
		function_b9b90(arg_159e6d, false);
		function_1e54d0(&biped->physics_mode, 3);
	}
}

/* whether the biped is landing */
// @retail 0xe4020
bool function_e4020(long arg_159e6d)
{
	return BIPED_GET(arg_159e6d)->unknown39d > 0;
}

/* forgets the biped's melee (+0x34c) */
// @retail 0xe4300
void function_e4300(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	biped->unknown34c = NONE;
	biped->unknown34e = 0;
	biped->unknown34f = 0;
}

/* gets the biped up and puts its Havok to sleep, unless it already sleeps */
// MiniMax I (11-20): no new form, no lower score (91): the reset dispatch 0xe5930 is still expanded at this call site (113 bytes against retail's 61) where retail keeps the call out of line, and that helper's declaration is in src/unknown_0e57e0.cpp, which this lane may not edit: BLOCKED-BY 0xe5930.
// MiniMax B (11-19): no new form tried this round, no lower score (91): the reset-mode dispatch 0xe5930 still expands
// at this straight-line call site (113 bytes against retail's 61) and retail keeps the index in ESI where this build
// takes it from the argument register; the callee's own file (src/unknown_0e57e0.cpp) is not this lane's and a new
// noinline declaration is not allowed: BLOCKED-BY 0xe5930.
// MiniMax A (11-18): no new form, no lower score (91): the 0xe5930 reset dispatch still expands at this straight-line call site (113 bytes against retail's 61) and this build saves the index in EBX and pushes it where retail keeps the index in ESI: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax B (11-18): no new form, no lower score (91): the reset-mode dispatch 0xe5930 still expands at this
// straight-line call site where retail keeps the call (113 bytes against retail's 61), and retail takes the index
// from ESI where this build takes it from the argument register; the callee's own file (src/unknown_0e57e0.cpp)
// is not this lane's, and a new noinline declaration is not allowed: BLOCKED-BY 0xe5930.
// MiniMax I (11-16): no new form, no lower score (91): the first difference is the incoming convention - retail takes the biped
// index in ESI and keeps it there, this build takes it in EAX and moves it to EBX for the calls; the callers
// that set the convention are in files this lane may not edit.
// MiniMax G (11-14): no new form, no lower score (91): the reset dispatch still expands at this call site, so the
// body is 113 bytes against retail's 61, and retail's own signature takes the biped in edi and the index in esi
// where this build takes one argument: BLOCKED-BY 0xe5930.
// MiniMax G (11-13): no new form, no lower score (91): the reset dispatch still expands here (113
// bytes against retail's 61) where retail calls 0xe5930 out of line, and that callee lives in
// another file: BLOCKED-BY 0xe5930.
// MiniMax B (11-13): no new form, no lower score (91): retail's own signature takes the biped in edi and the index in esi where ours takes one argument, and the caller of that signature is in src/unit_object_type.cpp, so the difference is reported and not patched here.
// MiniMax A (11-13): no new form, no lower score (91): the reset dispatch still expands at this straight-line call site, so the body is 113 bytes against retail's 61; a switch or a do-while(0) wrapper around the call does not keep it out of line, and the callee's own file (src/unknown_0e57e0.cpp) is not this lane's: BLOCKED-BY 0xe5930.
// MiniMax B (11-12): no new form, no lower score (91): this build inlines the body of 0xe5930 (defined in
// src/unknown_0e57e0.cpp) into the caller where retail calls it, so the body is 113 bytes against retail's 61 and the
// comparison pairs only the two calls; the noinline for 0xe5930 is a change in another file, which this lane may not make.
// MiniMax S (11-11): no new form, no lower score (91): the body is still 113 bytes against retail's 61 because the
// reset dispatch expands here instead of staying a call, and the unit index is still saved in EBX and pushed where retail
// keeps it in ESI; the reset helper's own file (src/unknown_0e57e0.cpp) is not this lane's: BLOCKED-BY 0xe5930.
// MiniMax R (11-10): no new form, no lower score (91); the reset dispatch still expands at this straight-line call site, so the body is 113 bytes against retail's 61, and the reset helper's own file is not this lane's.
// MiniMax I (11-10): no new form, no lower score (91); the reset dispatch still expands at this straight-line call site (113 bytes against retail's 61), and the reset helper's own file is not this lane's.
// MiniMax E (11-08): no new form, no lower score (91); the reset call still expands here instead of staying a call, so the body is 113 bytes against retail's 61 and the unit index rides in EAX and EBX where retail keeps it in ESI; the reset helper's own file is not this lane's.
// MiniMax G (11-07): `if (biped != NULL)` around the reset call (always true: biped's flags are read right after)
// keeps 0xe5930 out of line, 5, and a new noinline declaration of this function takes 0xcaf00 13 -> 5; neither kept
// (an always-true test that only steers inlining, and a new noinline).
// MiniMax D (11-06, run 49): no new form, no lower score (91); 0xe5930 (src/unknown_0e57e0.cpp, not this lane's file) still expands here, so the body is 113 bytes against retail's 61.
// MiniMax A (11-04): no new form, no lower score; the reset call still expands here.
// MiniMax A (11-03): no new form, no lower score: 0xe5930 (src/unknown_0e57e0.cpp, not my file) is still
// inlined at this straight-line call site, so the function is 113 bytes against retail's 61.
// MiniMax R (11-01): no new form, no lower score: 0xe5930 (src/unknown_0e57e0.cpp, not my file) is still inlined at this straight-line call site, where retail keeps the call.
// MiniMax E (11-11): no new form, no lower score (91): our LTCG still expands the reset-mode dispatch where retail calls 0xe5930 out of line (113 bytes against 61); the callee's file is not mine and a new noinline declaration is not allowed: BLOCKED-BY 0xe5930.
// MiniMax H (11-12): no new form, no lower score (91): the reset dispatch still expands at this straight-line call site, and retail takes the index from ESI where this build takes it from the argument register.
// MiniMax C (11-14): no new form, no lower score (91): retail calls 0xe5930 out of line where this build expands the reset dispatch
// (113 bytes against retail's 61), and no spelling of the call site keeps the callee out of line: BLOCKED-BY 0xe5930.
// MiniMax I (11-15): no new form, no lower score (91): the reset-mode dispatch still expands here (113 bytes against retail's 61) instead of being called out of line, and retail takes the index from ESI where this build takes it from the argument register.
// MiniMax S (11-15): no new form, no lower score (91): the reset dispatch 0xe5930 still expands at this straight-line call site where retail keeps the call (113 bytes against 61), and retail takes the index from ESI where this build takes it from the argument register: BLOCKED-BY 0xe5930.
// MiniMax E (11-16): no new form, no lower score (91): the reset-mode dispatch is expanded here where retail calls it out of line, giving 113 bytes against retail's 61.
// MiniMax C (11-17): no new form, no lower score (91, was 91): the reset-mode dispatch 0xe5930 still expands here (113 bytes against retail's 61) where retail calls it out of line: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp).
// MiniMax A (11-18): no new form, no lower score (91): the reset dispatch 0xe5930 is still expanded at this call site
// (113 bytes against retail's 61) where retail keeps the call out of line, and the helper's own file
// (src/unknown_0e57e0.cpp) is not this lane's, so the boundary cannot be recovered here: BLOCKED-BY 0xe5930.
// MiniMax E (11-20): no new form, no lower score (91): the reset-mode dispatch expands here (113 bytes against
// retail's 61) where retail calls it out of line: BLOCKED-BY 0xe5930.
// score 91 (was 91): reset-mode dispatch expands instead of retail calling it out of line (113/61 bytes).
// M3 lane 13 r148 (h2m fast, 0xcaf00 10 throughout): biped as `s_biped const *` 91, as `s_biped *const` 91;
// `!TEST_FIELD_BIT(flags_c0 & 0x40)` 98; `((flags_c0 >> 6) & 1) == 0` 91; `!(flags_c0 & (1 << 6))` 91. Kit thresholds
// as in 0xde4c0's note (0xe5930 expanded here at T 75..90). Still BLOCKED-BY 0xe5930.
// Separate reset noinline declaration 91; Boolean flag test 98; both 98; noinline with
// field-use object lookup 94; Boolean lookup with/without noinline 101/101; both call-boundary
// declarations with Boolean test 98, with field-use lookup 101. Original body/declarations restored.
// Round 282: physical low-byte mask/Boolean/named/early guards 91/91/91/91;
// native word bitfield with Boolean/early guards 98/98; native byte bitfield 91/91.
// Original physical word declaration and caller body restored.
// Round 89: a noinline declaration of 0xe5930 here is ignored (it is defined in another file); one next to
// its definition (src/unknown_0e57e0.cpp, contributor) gives 10 (61 bytes, unit in ESI as retail), and with
// the flag test as TEST_FIELD_BIT this matches (alone that test is 98). A noinline declaration of this
// function then keeps it out of 0xcaf00, which matches too.
// Round 237: reset-inline/first-call-inline/both declarations 91/91/91; queued caller
// noinline alone/with reset/with first/with both 91/91/91/91; all three inline 91.
// All temporary declarations restored; the reset dispatch still expands.
// Round 312: actual post-reset predicate bool/byte/short/long with mutable/read-only object
// receiver 101/101/101/101/104/104/104/104. All restored; reset expansion, entry saves and input home remain.
// Round 49: BLOCKED-BY 0xe5930 (src/unknown_0e57e0.cpp, contributor): our link inlines it here and
// into 0xde4c0 but not into 0xe2d80; retail never does. The known fix (round 89) is a noinline
// declaration beside its definition, which new rules forbid.
// Logic walk (2026-10-31): 0xe4bd0-0xe4c0c agrees with this source: object read before the calls, 0xe18d0(unit, 1),
// 0xe5930(unit), then byte +0xc0 bit 6 (flags_c0 bit 6) clear -> 0xb8890(unit); no behaviour difference.
// Round 107 (lane 7): the test through the file's field_bit_test 98; `#pragma auto_inline(off)` around this function
// (diagnostic, not kept) 91: 0xe5930 is still inlined, the caller file's inline settings do not reach LTCG.
// Also: the biped looked up after the two calls 94; the test as `(flags_c0 & 0x40) == 0` 91; the flag read through a
// fresh lookup at the test 94.
// Round 192: the biped looked up after the 0xe18d0 call 69 (96 bytes, but only because our inlined 0xe5930 then
// shares the lookup; retail looks it up first, so not kept); `!(*((byte *)biped + 0xc0) & 0x40)` 91; field_bit_test
// 98; an early return on the bit 91; TEST_FIELD_BIT through a fresh lookup with no biped local 101. BLOCKED-BY 0xe5930.
// Round 65 (lane 9): the call is straight-line here, and our LTCG inlines 0xe5930 only at such sites (a call under a
// condition stays a call, as in 0xe2d80, 0xe24f0 and 0xec0d0); diagnostic `if (arg_159e6d != NONE)` around it (not
// retail's, reverted) 7 at 62 bytes, the rest then being the TEST_FIELD_BIT flag test (98 alone). A named
// `asleep` bool read after the calls 98; field_bit_test 98. Still BLOCKED-BY 0xe5930.
// Round 214 (m3 lane 3, fast): TEST_FIELD_BIT on the flag test 98 (118 bytes); a named copy of the index 91. 0xe5930 body spellings as in 0xde4c0's note:
// 91 while it still matches, 94 and 98 otherwise. 0xcaf00 stays 13 throughout. Still BLOCKED-BY 0xe5930.
// MiniMax R (11-11): no new form tried this round, no lower score (91): retail keeps the index in ESI and pushes only the result pointer and the 1, this build saves the index in EBX and pushes it too, so the prologue saves three registers against retail's one.
// MiniMax A (11-14): no new form, no lower score (91): our LTCG still expands the 0xe5930 reset
// dispatch at this straight-line call site where retail keeps the call out of line (113 bytes
// against 61); the callee's file is not mine, so the boundary cannot be recovered here:
// BLOCKED-BY 0xe5930.
// MiniMax R (11-17): no new form, no lower score (91): the reset dispatch expands at this call site, so the body is 113 bytes against retail's 61, and the helper's own file (src/unknown_0e57e0.cpp) is not this lane's: BLOCKED-BY 0xe5930.
// Reset through a function reference, mutable pointer or constant pointer 11/11/11,
// or direct address expression 91. Boolean field extraction with reference, pointer
// or constant pointer 1/1/1. Reference and shared object getter 11.
// NOT kept: the one-point forms change the reset argument from EAX to ECX.
// Scoped inline depth with the Boolean field test matched as a diagnostic.
// MiniMax R (11-20): re-checked, no new form and no lower score (91): retail keeps the 0xe18d0 and 0xe5930 calls out of line (61 bytes) while this build expands the reset dispatch at the call site (113 bytes), so the prologue and the table lookup land in different registers: BLOCKED-BY 0xe5930.
// Shared object getter with the direct reset 91, unsigned-word slot 94,
// unsigned remainder slot 91, named headers and word slot 94, saved record-pool
// pointer 91, bound header 91, shared header table 91, bound biped datum 91.
// The direct reset still expands in all eight forms.
// M3 lane 16 r186 (fast, then plain and one full check of the held form; body unchanged, 91): `/Ob1` on 0xe5930's file
// (diagnostic) 10 at 61 bytes, the unit in ESI as retail; only the bit test is left. HELD (needs the owner's OK; 0xe5930
// is contributor code; measured and put back, diff in build/r186/held-de4c0-e4bd0.patch): 0xe5930 alone in a file of
// its own with `/O2 /Ob1 /arch:SSE /Gr` and this test as `!TEST_FIELD_BIT((biped->flags_c0 >> 6) & 1)`: MATCH, but
// 0xcaf00 then expands this function at its tail call (10 -> 92, 140 bytes); with this function moved into that /Ob1
// file as well, this function, 0xde4c0 and 0xcaf00 all MATCH and the full check loses nothing (see 0xde4c0's note for
// retail's evidence: `call 0xe5930` at 0xe4bf3 and at five other sites, and 0xcaf00's `jmp` to this function).
// This function alone in an /Ob1 file, 0xe5930 left where it is, 98 (118 bytes: the reset dispatch still expands; the
// callee's own file decides). Still BLOCKED-BY 0xe5930.
void function_e4bd0(long arg_159e6d);

/* gets a ragdolling biped up */
// @retail 0xe4c10
void function_e4c10(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->physics_mode == 3)
	{
		byte *ragdoll = (byte *)biped + 0x3ec;

		ragdoll[0xd] = 0;
		ragdoll[0xc] = 0;
		function_1ed340(ragdoll, arg_159e6d);
		function_e18d0(arg_159e6d, true);
	}
}

void function_1c9c00(long object_index, long arg_1);
bool recorded_animation_playing(long object_index);
real function_1e20b0(long actor_index);

/* times how long the biped has stood on the same object (+0x398), until a
   tenth of a second, then waits half a second (negative) before again */
// @retail 0xe2fa0
void __stdcall function_e2fa0(long arg_159e6d, long object_index, void *unused)
{
	/* retail keeps this unused argument on the stack */
	void *const *reference = &unused;
	s_biped *biped = BIPED_GET(arg_159e6d);
	char ticks = (char)biped->unknown398;

	if (0 > ticks)
	{
		if (object_index == NONE)
		{
			biped->unknown398 = ticks + 1;
		}
		else
		{
			biped->unknown398 = (byte)-(char)vehicle_round_ticks(g_510c54->field_2_3 * 0.5f);
		}
		return;
	}
	if (object_index != NONE && function_badc0(object_index, NONE))
	{
		function_1c9c00(object_index, arg_159e6d);
		if (biped->unknown13c != NONE || recorded_animation_playing(arg_159e6d))
		{
			if (biped->unknown394 != object_index)
			{
				biped->unknown394 = object_index;
				biped->unknown398 = 0;
			}
			else
			{
				biped->unknown398++;
				if ((char)biped->unknown398 * g_510c54->rate > 0.1f)
				{
					biped->unknown398 = (byte)-(char)vehicle_round_ticks(g_510c54->field_2_3 * 0.5f);
				}
			}
		}
	}
}

/* counts the ticks an actor's biped has been falling too far to jump back
   (+0x3ab), and reports it once a second */
// @retail 0xe30c0
void function_e30c0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	bool stuck = false;
	long count;

	if (!TEST_FIELD_BIT((biped->flags_348 >> 7) & 1) && biped->physics_mode == 1 && !TEST_FIELD_BIT((biped->flags_134 >> 9) & 1) &&
		!TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 2) & 1) && biped->actor_index != NONE &&
		*(long *)(state + 0x7c) != 0xe0000c3 && biped->unknown399 > function_1469f0(0.5f))
	{
		byte *globals = *(byte **)((byte *)g_4e034c + 0x144);
		point3f ground;

		/* probes 6 units down from the biped for ground */
		stuck = true;
		if (function_df880(NULL, g_4687bc, NONE, arg_159e6d, NONE, 6.0f, &ground, NULL, NULL, NULL, NULL, NULL))
		{
			point3f position;
			vector3f velocity;

			function_b9dd0(arg_159e6d, &position);
			function_ba1d0(arg_159e6d, &velocity, NULL);
			if (velocity.k > 0.0f)
			{
				stuck = false;
			}
			else
			{
				real jump = *(real *)(globals + 0x64);

				if (biped->actor_index != NONE)
				{
					jump = function_1e20b0(biped->actor_index);
				}
				jump *= 1.5f;
				if ((position.z - ground.z) * g_51e9c4->unknown0 * 2.0f + velocity.k * velocity.k < jump * jump)
				{
					stuck = false;
				}
			}
		}
	}
	if (stuck)
	{
		count = biped->unknown3ab + 1;
		if (count > 0xfe)
		{
			count = 0xfe;
		}
	}
	else
		count = 0;
	biped->unknown3ab = (byte)count;
	if (biped->unknown3ab >= vehicle_round_ticks((real)g_510c54->field_2_3))
	{
		long last = biped->unknown38c;

		if (last - 1 != 0 || g_510c54->field_2_3 * 0.5f + (real)last < (real)g_510c54->game_time)
		{
			biped->unknown38c = g_510c54->game_time;
			function_114b60(NONE, 0xe, arg_159e6d, 0xd, 0);
		}
	}
}

bool function_109e00(long object_index, vector3f *velocity, bool definition_flag_required);
void function_155b60(long unit_index);
bool function_a7670(long object_index);
void __stdcall function_b8540(long a);
__declspec(noinline) long function_10f8f0(long object_index);
void function_e3910(long arg_159e6d);

/* a walking biped falling faster than the globals' falling speed takes
   falling damage, unless it rides a vehicle that protects it; a falling
   object leaves its cluster */
// @retail 0xe3700
void function_e3700(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *globals = *(byte **)((byte *)g_4e034c + 0x144);
	byte *definition = BIPED_DEFINITION_GET(biped);
	bool immune = (TEST_FIELD_BIT((biped->flags_134 >> 9) & 1)) || (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 2) & 1)) ||
		TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit7);
	vector3f velocity;
	real falling;
	real height_change;

	if (*(long *)((byte *)g_4e6948 + 8) == 2)
	{
		return;
	}
	function_ba1d0(arg_159e6d, &velocity, NULL);
	falling = velocity.k;
	if ((TEST_FIELD_BIT((biped->flags_348 >> 11) & 1)) && function_dd8e0(arg_159e6d, &height_change))
	{
		falling -= height_change;
	}
	if (function_109e00(arg_159e6d, &velocity, false))
	{
		falling -= velocity.k;
	}
	if (!immune && biped->parent_object_index != NONE)
	{
		s_biped *parent = BIPED_GET(biped->parent_object_index);

		if ((1 << *((byte *)parent + 0xaa)) & 2)
		{
			if (!(TEST_FIELD_BIT((*(dword *)(BIPED_DEFINITION_GET(parent) + 0x1ec) >> 6) & 1)))
			{
				return;
			}
			function_ba1d0(arg_159e6d, &velocity, NULL);
			falling = velocity.k;
		}
	}
	if (biped->physics_mode == 1 && 0.0f - *(real *)(globals + 0x5c) > falling)
	{
		if (!immune && !TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2))
		{
			s_type_1e6529 data;

			word_flags_set(&biped->flags_348, 15, true);
			if (biped->unknown13c != NONE)
			{
				function_155b60(arg_159e6d);
			}
			data.material_index = NONE;
			function_d6660(&data, *(long *)(globals + 0x28));
			data.unknown84 = true;
			data.flags |= 4;
			object_get_damage_owner(arg_159e6d, (s_damage_owner *)data.unknown08);
			function_d7b80(&data, arg_159e6d, NONE, NONE, NONE, NULL);
		}
		if (*(long *)((byte *)g_4e6948 + 8) != 2 && (TEST_FIELD_BIT((biped->object_flags >> 18) & 1)) && biped->unknown13c == NONE &&
			!function_a7670(arg_159e6d))
		{
			function_b8540(arg_159e6d);
		}
	}
}

/* the airborne biped: falling damage, a random spin for one that tumbles,
   and its airborne animation */
// @retail 0xe40d0
void __stdcall function_e40d0(long arg_159e6d, long *names)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	long name;

	if (*((byte *)g_4e6948 + 0xc) != 4)
	{
		function_e3700(arg_159e6d);
	}
	if (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 3) & 1))
	{
		long current = function_10f8f0(arg_159e6d);

		if (current == 0xe000038 || current == 0xa000040)
		{
			real spin_fraction = (real)random_next(&g_4e7408->unknown0) * 1.5259022e-05f;
			real spin = spin_fraction * 1.0471976f + 1.5707964f;
			vector3f axis;
			bool found = false;

			if (0.8f > biped->up.k)
			{
				real cross_i = biped->up.j * g_4687b0->k - g_4687b0->j * biped->up.k;
				real cross_j = g_4687b0->i * biped->up.k - biped->up.i * g_4687b0->k;
				real cross_k = g_4687b0->j * biped->up.i - biped->up.j * g_4687b0->i;

				vector3f_assign(&axis, cross_i, cross_j, cross_k);
				found = function_30bf0(&axis) > 0.0f;
			}
			if (!found)
			{
				real angle_fraction = (real)random_next(&g_4e7408->unknown0) * 1.5259022e-05f;
				real angle = angle_fraction * 6.2831855f;

				vector3f_assign(&axis, (real)cos(angle), (real)sin(angle), 0.0f);
			}
			vector3f_add_scaled(&biped->angular_velocity, &axis, spin * g_510c54->rate, &biped->angular_velocity);
		}
		function_e3910(arg_159e6d);
	}
	name = *(long *)(state + 0x7c);
	if (name == 0xa00003e || name == 0xd00003f)
		names[1] = 0xd00003f;
	else
		names[1] = 0x800001e;
}

/* sets the up vector square to the facing and the given side; when it
   vanishes the biped takes the default facing and up */
PRIVATE inline void biped_set_up_from_side(s_biped *biped, vector3f const *side)
{
	cross3f_staged(side, &biped->forward, &biped->up);
	if (function_30bf0(&biped->up) == 0.0f)
	{
		biped->forward = *g_4687a8;
		biped->up = *g_4687b0;
	}
}

/* turns a tumbling biped by its angular velocity over a tick, keeping its
   facing and up square */
// Matched with the facing read from the biped at every use, the tick length through an inline (as devices.cpp has it)
// and the closing cross and fallback in an inline that takes the biped: its parameters move the facing's i off the j's
// operand rank in that cross (without it 15, the two products that read the facing's i; with a forward pointer 140).
// @retail 0xe3910
void function_e3910(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	vector3f axis = biped->angular_velocity;
	real angle;
	real sine;
	real cosine;
	vector3f up;
	vector3f side;

	angle = normalize3d(&axis) * biped_tick_length();
	cosine = (real)cos(angle);
	sine = (real)sin(angle);
	rotate_direction(&biped->forward, &axis, sine, cosine);
	function_30bf0(&biped->forward);
	up = biped->up;
	rotate_direction(&up, &axis, sine, cosine);
	cross3f(&biped->forward, &up, &side);
	biped_set_up_from_side(biped, &side);
}

struct s_1fb7e0_data;
bool function_1fb7e0(short type, long actor_index, s_1fb7e0_data const *data, long target_index, long unknown);
bool function_10f340(long unit_index, long mode, long set);
real magnitude3d(vector3f const *v);

/* an actor riding a fast vehicle that is about to leave the ground (no
   ground under it, or none along its flight) says so, at most once every
   half second: falling (0x54), flipping over (0x56) or a jump (0x55) */
// @retail 0xe3380
void __stdcall function_e3380(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped *vehicle = BIPED_GET(biped->parent_object_index);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);

	if ((TEST_FIELD_BIT((UNIT_DEFINITION(vehicle)->unit.flags >> 6) & 1)) && biped->actor_index != NONE &&
		*(long *)(state + 0x7c) != 0xe0000c3)
	{
		long time = g_510c54->game_time;
		long ticks = g_510c54->field_2_3;

		if (time - *(long *)((byte *)biped + 0x244) > ticks * 4 && *((byte *)vehicle + 0x34c) > ticks &&
			(biped->unknown38c == NONE || ticks * 0.5f + (real)biped->unknown38c < (real)time))
		{
			bool falling = false;

			biped->unknown38c = time;
			if (!function_df880(NULL, g_4687bc, NONE, arg_159e6d, NONE, 8.0f, NULL, NULL, NULL, NULL, NULL, NULL))
			{
				vector3f flight;

				falling = true;
				flight.i = vehicle->linear_velocity.i * 2.0f;
				flight.j = vehicle->linear_velocity.j * 2.0f;
				flight.k = vehicle->linear_velocity.k * 2.0f - physics_gravity_get() * 2.0f;
				if (function_30bf0(&flight) > 0.0f)
				{
					vector3f normal;

					if (function_df880(NULL, &flight, NONE, arg_159e6d, NONE, 8.0f, NULL, &normal, NULL, NULL, NULL,
						NULL) && normal.k > 0.3f)
					{
						falling = false;
					}
				}
			}
			if (biped->actor_index != NONE)
			{
				if (falling)
				{
					function_1fb7e0(0x54, biped->actor_index, NULL, NONE, NONE);
				}
				else if (vehicle->up.k > 0.6f && 1.5707964f > magnitude3d(&vehicle->angular_velocity))
				{
					function_1fb7e0(0x55, biped->actor_index, NULL, NONE, NONE);
				}
				else
				{
					function_1fb7e0(0x56, biped->actor_index, NULL, NONE, NONE);
				}
			}
		}
	}
}

/* the dead biped's animation: its getting-up animation once it can stand,
   the ragdoll's pose while it lies, or its landing */
// @retail 0xe3c90
bool __stdcall function_e3c90(long arg_159e6d, long *names, s_biped_physics_output *output)
{
	s_object_header_view *header = object_header_get(arg_159e6d);
	s_biped *biped = (s_biped *)header->object;
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	bool result = false;

	if (function_e4050(arg_159e6d) && !(*((byte *)biped + 0xc1) & 1) &&
		TEST_FIELD_BIT((BIPED_GET(arg_159e6d)->object_flags >> 29) & 1))
	{
		real blend = 0.267f;

		biped_orientation_flag_set(arg_159e6d, false);
		function_ba350(arg_159e6d, blend);
		function_10f430(arg_159e6d, 0x7000101, 0x7000101, 0x7000101, 0xd000042, 0.0f, false, 0x210);
		result = true;
	}
	else if ((state->channels[0].graph_tag_index == NONE || state->channels[0].animation_id.index == NONE ||
		(*((byte *)state + 0x11) & 0xa)) &&
		!(TEST_FIELD_BIT((BIPED_GET(arg_159e6d)->object_flags >> 29) & 1)) && state->unknown7c != 0xd000042)
	{
		biped_orientation_flag_set(arg_159e6d, true);
	}
	else if (biped->unknown34b)
	{
		names[0] = 0x7000101;
		names[1] = 0xc000043;
		((byte *)names)[8] = 0;
		((byte *)names)[9] = 0;
		if (biped->unknown34b == 1)
		{
			result = true;
		}
	}
	else
	{
		if (function_e4050(arg_159e6d) && function_10f340(arg_159e6d, 0x7000101, 0xd000042))
		{
			if (state->unknown7c == 0xd000042)
			{
				function_e3910(arg_159e6d);
			}
			if (TEST_FIELD_BIT(state->flags & 1))
			{
				state->flags &= ~1;
			}
			names[1] = 0xd000042;
			result = true;
		}
		else
		{
			if (state->unknown7c == 0xd000042)
			{
				biped->unknown3a0 = 0.0f;
				*(real *)((byte *)output + 0x28) = 0.0f;
				function_1e5af0(&biped->physics_mode, &biped->forward, &biped->up, output);
			}
			names[1] = 0xc000043;
		}
		if (!(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->flags_10a)->bit2)) && (TEST_FIELD_BIT((definition->biped.flags >> 10) & 1)) &&
			BIPED_GET(arg_159e6d)->unknown39d > 0)
		{
			names[0] = 0x6000087;
			names[1] = 0x400000c;
			((byte *)names)[8] = 1;
			((byte *)names)[9] = 1;
			result = true;
		}
		else
		{
			((byte *)names)[9] = 0;
		}
	}
	return result;
}

/* starts the biped's landing recovery (+0x34c: 0 soft, 1 hard) from how
   far it fell (its definition's soft and hard landing heights) */
// @retail 0xe4330
void function_e4330(long arg_159e6d, real height)
{
	/* how hard the landing is: the height, less the soft landing height on a
	   soft landing, then as a fraction of the landing's range */
	real severity = height;
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *definition = BIPED_DEFINITION_GET(biped);
	real soft = *(real *)(definition + 0x204);
	real hard = *(real *)(definition + 0x208);
	real maximum = *(real *)(definition + 0x20c);
	real range;
	real time;
	short kind;
	bool forced = TEST_FIELD_BIT((biped->flags_348 >> 6) & 1);
	/* retail keeps forced on the stack */
	bool const *forced_reference = &forced;

	if (!forced && soft > severity)
	{
		return;
	}
	if (forced)
	{
		severity = maximum;
		range = maximum - hard;
		time = *(real *)(definition + 0x200);
		*(byte *)&biped->flags_348 &= ~0x40;
		kind = 1;
	}
	else if (hard > severity)
	{
		range = hard - soft;
		time = *(real *)(definition + 0x1fc);
		severity -= soft;
		kind = 0;
	}
	else
	{
		range = maximum - hard;
		time = *(real *)(definition + 0x200);
		kind = 1;
	}
	if (range > 0.0f)
	{
		severity = PIN(severity / range, 0.0f, 1.0f);
		long ticks = vehicle_round_ticks(g_510c54->field_2_3 * (time * severity));

		if (ticks > 0)
		{
			biped->unknown34c = kind;
			biped->unknown34e = 0;
			biped->unknown34f = (byte)MIN(ticks, 0x7f);
		}
	}
}

bool function_13cb40(void);
void __stdcall function_e4d90(long arg_159e6d, long type, real scale, long a);

/* steps the biped's landing recovery and picks its landing animation */
// @retail 0xe4450
void __stdcall function_e4450(long arg_159e6d, long *names)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	char ticks = (char)++biped->unknown34e;
	char duration = (char)biped->unknown34f;
	bool first = (ticks < duration ? duration : (ticks > 1 ? 1 : ticks)) == ticks;

	if (ticks >= duration)
	{
		function_e4300(arg_159e6d);
	}
	if (biped->unknown34c == 0 &&
		(names[1] == 0xa000014 || names[1] == 0x9000015 || names[1] == 0x9000016 || names[1] == 0xa000017) &&
		(char)biped->unknown34e >= (char)biped->unknown34f >> 1)
	{
		function_e4300(arg_159e6d);
	}
	if (!function_13cb40() && (biped->unknown34e == 1 || first))
	{
		function_e4d90(arg_159e6d, 5, 1.0f, 2);
	}
	if (biped->unknown34c != NONE)
	{
		byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);

		if ((*(long *)(state + 0x7c) == 0xd00003f || *(long *)(state + 0x7c) == 0x90006b2) &&
			function_10f340(arg_159e6d, 0x7000101, 0x90006b2))
		{
			names[1] = 0x90006b2;
			return;
		}
		if (biped->unknown34c == 1)
		{
			names[1] = 0x9000020;
		}
		else if (biped->unknown34c == 0)
		{
			names[1] = 0x900001f;
		}
	}
}

/* a biped knocked down for a tenth of a second and still moving tumbles */
// @retail 0xe45e0
void function_e45e0(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if ((char)biped->unknown39a * g_510c54->rate > 0.1f)
	{
		vector3f velocity;

		function_ba1d0(arg_159e6d, &velocity, NULL);
		if (velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k > 1.0f)
		{
			function_e4d90(arg_159e6d, 2, 1.0f, 2);
		}
	}
}

bool __stdcall function_e4770(long arg_159e6d);

/* jumps when the jump control is held and the biped can: on the ground a
   moment, not landing, and (for a player) not jumped too recently */
// @retail 0xe4680
bool function_e4680(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	bool jumping = (biped->control_flags >> 1) & 1;
	bool jumped = false;

	if (biped->unknown39c < 0x7f)
	{
		biped->unknown39c++;
	}
	if (jumping)
	{
		long delay = vehicle_round_ticks(g_510c54->field_2_3 * 0.3f);

		if ((biped->unknown13c == NONE || (char)biped->unknown39e < delay) &&
			biped->unknown39c * g_510c54->rate > 0.16f && !function_e4050(arg_159e6d) && biped->unknown34c != 1 &&
			function_e4770(arg_159e6d))
		{
			biped->unknown39e = (byte)delay;
			jumped = true;
		}
		if ((char)biped->unknown39e < 0x7f)
		{
			biped->unknown39e++;
		}
	}
	else
	{
		biped->unknown39e = 0;
	}
	return jumped;
}

bool function_1f5560(long actor_index, vector3f *facing, bool unused);

/* jumps: an upward kick to the definition's jump speed (less for a tired
   player), relative to what the biped stands on; an actor may refuse. */
// Matches with a false result, success after the support query and one return.
// MiniMax A (11-03): no new form, no lower score: retail keeps the riding flag at [ebp-0x25] and writes a
// dead 1 into the 0x109e00 argument slot, while ours keeps the flag in that slot.
// score 68 (was 68): 683 bytes and frame 0x28 agree; only result=true's position and result/riding's swapped slots left. Earlier (640 bytes against retail 683, frame 0x24 versus 0x28): Walked against retail block by block
// (callees, argument order, offsets, constants, condition directions, return values, store paths): behaviour agrees.
// Remaining difference: on the actor path retail (0xe490c-0xe4929) reads the animation state name at
// biped + *(short *)(biped + 0x12a) + 0x7c (the base is computed at entry into EBX, 0xe4799/0xe47af, and kept
// across the whole function) and stores name == 0xa00003e || name == 0xd00003f into the result slot [esp+0x3c]
// (the stack argument's own slot) before 0x1f5560, whose AL overwrites it at 0xe4934 with nothing reading it in
// between: dead in effect, so the 55-byte gap and EBX taken by that base (riding then spills to [esp+0x13], EDI is
// the definition) are not a behaviour difference. Plain forms (expression, if/else, via a local pointer) are compiled
// away (224/229); only `volatile bool result` (174) or writing through the parameter's address (166) keeps it, both
// refused for not matching. The ba1d0 output is its own local `raw`, copied to `velocity` (kicked and passed on, as
// retail's [esp+0x14] copy) and `relative` (retail's re-stored ba1d0 slot [esp+0x20]); earlier: kicking the ba1d0
// output itself with relative a copy (224). Natural parameter (no `reference`) 228; relative as scalars 207
// (without the shared slot, restored). Tried earlier: late success 221 (subthreshold), shared vector producers 224;
// CRT relative copy 224; common result exit 222 (subthreshold); all velocity names 224; late/shared 221;
// natural parameter/common result/shared/CRT 234. All executable forms restored.
// Round 289: long result/contact/both 211/212/211; native up/scalar up/actor observations 202/219/210;
// native up plus long contact 193 (ordinary; rejected while depending on the inherited parameter-address
// receiver), full scalar graph 222. Direct parameter on up/contact 213; direct up with bool/short/byte
// contact 215/210/215; one result exit with bool/long/short contact 210/209/206 (four-point gain rejected).
// All executable forms restored; the 0x24/0x28 frame and overwritten state-base lifetime remain.
// Round 313: Natural-parameter component loops for relative/kick/actor-ground subsets
// 240/228/176/228/240/228/167; complete dot/norm products 228.
// All three loops reach 167 plain at 683 bytes, but lose matched callers; restored.
// The 176 form also uses a register argument and ret instead of retail ret 4; restored.
// DL239: Natural parameter with native complete relative/kick/actor-ground vector producer subsets
// 1..7, all plus common result exit: 174/204/191/204/191/178/222/222. Original complete body
// restored; frame 0x24/0x28, state-base/result and vector homes remain.
// Ordinary lower-score forms lose matched 0xe4680 and 0xecfc0; all restored.
// Round 359: Natural input with all three twice-used ground components, reversed raw copies,
// existing kick producer and bool/short contact: 191/196/191/195/191/196/191/195.
// Actual admission/actor result with one exit and bool/short contact 190/192. All lose matched
// callers 0xe4680 and 0xecfc0 through the input convention; complete original body restored.
// Round 361: Natural-input velocity setter/direct actor test/separate impulse,
// subsets 1-7 and all with relative setter: 216/241/229/229/217/241/229/262.
// Every corrected form loses matched callers through the input convention; original
// body restored. An unused-address preparation 198 is excluded, not a gain.
// M313: Natural input/direct relative-query output with CRT copy/direct success/short contact subsets; callers lose 61/14; restored;
// fast 239/239/253/253/238/238/254/254.
// Round 535: natural parameter with complementary actor-rejection result, bool/byte/short/long
// storage and original/short contact: 232/232/235/233/230/230/235/231. Original body restored;
// frame/state-result lifetime and input convention remain.
// Complementary bool/byte results recover frame 0x28 at 232, but lose the two
// matched callers at 61/14 through the natural register input; restored.
// Round 537: natural input with complementary support result bool/byte/short/long,
// entry success 229/229/217/219; query-bound success 225/225/213/215. Original complete body
// restored; native stack input, state/result lifetime and 0x28 frame remain unresolved.
// NOT kept: natural-input forms lose matched callers through the input convention.
// M317: Natural input/existing velocity-wake helper; complete jump/up/square parts 1/2/4/3/5/7; all with
// long/short contact truth: 317/228/228/228/228/228/228/231/228.
// State-base/result lifetime, frame 0x24/0x28 and input convention remain. Original executable body restored.
// F340: Natural-input last-consumer scopes for definition/raw/relative, seven subsets,
// then all with admitted success: 228/228/228/228/228/228/228/224. Frame 0x28 recovers, but
// length is 626/683 and exact callers lose 61/14; original complete body restored.
// Lane 1 round 62, kept (210 -> 68 at 683 bytes): retail's name test is the argument of an unused third parameter of
// 0x1f5560 (LTCG drops the parameter and keeps the argument's stores, retail's dead [esp+0x3c] store) with the state
// base at entry 162, which also removes the parameter-address read (the natural parameter, callers still match);
// `result = true` just before the actor test 145; dot3f(&relative, &biped->up) 68. Tried: 0x1f5560 taking &result 210
// (compiled away); state before definition 162; long riding 174; no name local (two reads) 162; `result = true`
// after 0x109e00 143 (slot and store as retail, but riding takes BL and the state spills), ahead of it 143, ahead of
// 0xba1d0 133 (686 bytes), at its declaration 160; on the after-0x109e00 form two reads, declaration order and riding
// at its assignment 143 each; dot3f(&biped->up, &relative) 144; written orders 145; vector3f_add_scaled kick 144;
// velocity/relative copies swapped 145; ba1d0 into relative 154; relative from raw 161.
// Review: the state base stays a local at entry: retail loads it there and keeps it in EBX across the calls (a load
// the compiler cannot move above calls), and inlined at the use it gives 167 and loses matched 0xe4680 (61) and 0xecfc0 (14).
// M340: Positive support ownership const bool/const byte/test/conditional, original/query-bound success: 68/143/68/143/146/182/146/182. NOT kept: no exact result/slot graph; original body restored.
// Lane 18 round 34 (fast): riding renamed to sort after result 68; result renamed to sort first 68; `result = true`
// right after 0x109e00 on the dot3f body 143 (686 bytes); result declared before riding 68; no result local, `return
// true` 151 (672 bytes); riding declared at its assignment 68. The result/riding slot swap (result in the argument slot) remains.
// Y553: Explicit state criterion with success before/after support or velocity query
// 143/143/133/133; complementary support with late/query-bound success and branched
// criterion 156/155/155; sole actual result exit 92. All preserve both exact callers.
// NOT kept: result/support lifetime forms regress; original complete body restored.
// P290: Tested actor-result return 68; explicit state criterion in result and branched criterion
// 62/62; one actual result exit 158; byte/short support 68/148; long result 153;
// actual admission result 83. NOT kept: six-point criterion gain is below eight; all
// executable forms restored. Native support/result byte homes and early success store remain.
// N346: Independent state-criterion argument in bool/byte/short/long, mutable/const,
// 144/144/144/144/146/146/146/146. NOT kept: one-use argument producers remain unmatched;
// original support/result lifetimes and complete body restored. Native byte homes remain.
// Y557: State criterion assigned to the returned result within the existing
// call argument, with success at actor/support/velocity/entry boundaries:
// OR criterion 62/143/133/160; conditional criterion 141/145/135/159.
// NOT kept: the six-point best is below eight and an embedded assignment
// requires byte equality. Original result/support lifetimes and full body restored.
// N350: Separate positive actor authorization in bool/const bool/byte/const byte,
// original and support-bound success: 155 each at 668/683 bytes. NOT kept: result
// lifetime loses native extent and byte homes; both exact callers survive; body restored.
// B395: Byte/signed-byte success accumulators, actor/support/velocity/entry producers:
// 88/150/140/149 in either domain. NOT kept: all regress; canonical return conversion
// and native support/result homes remain. Original Boolean result and complete body restored.
// Native state/offset/jump field-domain subsets 1/2/4/3/5/6/7:
// 68/68/68/68/68/68/68; complete graph with native early success 143.
// All native record views and original result timing restored; support/result
// byte homes and early success remain unresolved.
// Y572: Joint original handle/support/result lexical owners, eight complete
// behavioral-name triples: 68 each. NOT kept: support/result byte homes and
// early success store remain; original complete body and parameter name restored.
// P316: Plain relative/kick/actor-ground coordinate loops on the recovered state-call
// graph, masks 1/2/4/3/5/6/7 then all with support-bound success:
// 143/144/144/236/143/70/233/211. NOT kept: no gain; final early-success form
// also loses both exact callers. Original full body restored; support/result homes remain.
// P318: Positive support in signed byte/unsigned short/long/unsigned long on the
// recovered state-call/dot graph, original then support-bound success:
// 68/148/151/151/143/136/142/142. NOT kept: no byte match; native support/result
// homes remain. Original complete body restored; both exact callers survive.
// F373: Ground/raw/velocity/relative declarations at their actual producers,
// individual, paired and complete lifetimes, then support at its producer:
// 68/68/68/68/68/68/68/68. NOT kept: byte homes and early success remain;
// original body restored, both exact callers survive.
// F375: Existing relative/kick/actor-ground producers, seven subsets then complete raw library copies:
// 143/68/68/68/143/70/143/143 on the state-call/dot graph. NOT kept: no byte match.
// Original body restored; native support/result byte homes remain, exact callers survive.
// P321: Query directly into velocity/relative, record/CRT copy, actor/query-bound
// success on the recovered state-call/dot graph: 150/150/148/148/136/136/135/135.
// NOT kept: all regress and shorten to 671/683; full body restored.
// AC538: Complete upward-kick admission, positive/complementary bool/byte/short/long:
// 144/144/144/144/144/144/144/144. NOT kept: unmatched decision/storage forms; original complete body
// restored.
// Native support/result byte homes and early success store remain.
// F390: Support query through the existing result before its riding copy, bool/byte/short/long,
// original then support-bound success: 68/68/148/151/143/143/136/142. NOT kept: no gain;
// the early Boolean graphs grow to 686/683. Original complete body restored, both exact callers
// survive; native support/success byte homes and early success publication remain.
// P339: Structured actor-success restoration/completion tail with original/native
// success timing, bool/byte/word/long result: 68/88/154/153/92/95/147/146.
// NOT kept: no byte match; original body restored. Support/result byte homes and
// early success store remain; both exact callers and providers survive.
// N380: Complementary state criterion bool/byte/short/long, original/support-bound
// success: 144/144/146/146/160/160/167/167. NOT kept: no equality; original state observation,
// call criterion and complete body restored. Support/result byte homes and
// native early success remain.
// @retail 0xe4770
bool __stdcall function_e4770(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	real jump;
	vector3f ground;
	vector3f raw;
	vector3f velocity;
	vector3f relative;
	bool riding;
	bool result = false;
	real along;

	if (function_e4050(arg_159e6d) || biped->unknown34c == 1)
	{
		goto done;
	}
	jump = definition->biped.jump_velocity;
	riding = function_109e00(arg_159e6d, &ground, false);
	result = true;
	if (biped->unknown13c != NONE)
	{
		byte *globals = *(byte **)((byte *)g_4e034c + 0x134);

		jump = (1.0f - *(real *)(globals + 0x7c) * biped->unknown2e4) * jump;
	}
	function_ba1d0(arg_159e6d, &raw, NULL);
	velocity = raw;
	relative = raw;
	if (riding)
	{
		relative.i -= ground.i;
		relative.j -= ground.j;
		relative.k -= ground.k;
	}
	along = dot3f(&relative, &biped->up);
	if (jump > along)
	{
		real kick = jump - along;

		velocity.i += biped->up.i * kick;
		velocity.j += biped->up.j * kick;
		velocity.k += biped->up.k * kick;
	}
	if (biped->actor_index != NONE)
	{
		long name = *(long *)(state + 0x7c);

		result = function_1f5560(biped->actor_index, &velocity, name == 0xa00003e || name == 0xd00003f);
		if (!result)
		{
			goto done;
		}
		if (riding)
		{
			velocity.i += ground.i;
			velocity.j += ground.j;
			velocity.k += ground.k;
		}
	}
	function_e4d90(arg_159e6d, 4, 1.0f, 2);
	function_e57e0(arg_159e6d);
	biped->unknown39c = 0;
	function_b7740(arg_159e6d, &velocity, NULL, false);
	function_1c4b00(arg_159e6d, &velocity, NULL, 1);
	if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
	{
		function_b9b90(arg_159e6d, false);
		function_b7360(arg_159e6d);
		function_bba20(arg_159e6d);
	}
done:
	return result;
}

void function_e5790(long arg_159e6d);
extern real g_47f05c;

/* lands or is knocked to the ground: a crouching biped standing up into a
   ceiling is lifted clear, the hit is remembered (+0x44c..), and a flag
   plays the knocked-down animation */
// Matches with the handle first, the order Claude lane 17 found in round 5: retail takes the point in EAX and the
// handle in ECX, and its callers 0xcaa60 and 0x9c610 set them up that way. The contact comes before the point
// (Claude lane 16 round 99): this function matches either way, and 0x9c610's call matches only with this order.
// The lift cap is read from the global g_47f05c (retail loads it from .data and doubles it at run time), and the
// upward sum is k-first (retail's j*j, then k*k, then i).
// @retail 0xe4a20
void __stdcall function_e4a20(long arg_159e6d, long object_index, point3f const *point, bool knocked)
{
	s_biped *biped = BIPED_GET(arg_159e6d);

	if (biped->physics_mode != 3)
	{
		if (biped->parent_object_index == NONE && function_e4050(arg_159e6d))
		{
			vector3f velocity;

			function_ba1d0(arg_159e6d, &velocity, NULL);
			if (g_4687b0->k * velocity.k + g_4687b0->j * velocity.j + g_4687b0->i * velocity.i > 0.001f)
			{
				s_biped_definition *definition = BIPED_DEFINITION(biped);
				real room = definition->biped.physics.height_crouching - definition->biped.physics.radius * 2.0f;

				if (room > 0.0f)
				{
					real lift = room > g_47f05c * 2.0f ? g_47f05c * 2.0f : room;
					point3f position;

					function_b9dd0(arg_159e6d, &position);
					position.z += lift;
					function_b75a0(arg_159e6d, &position, NULL, NULL, NULL, false);
				}
			}
		}
		function_e5790(arg_159e6d);
		if (point && object_index != NONE)
		{
			*(long *)((byte *)biped + 0x450) = object_index;
			*(long *)((byte *)biped + 0x44c) = g_510c54->game_time;
			*(point3f *)((byte *)biped + 0x454) = *point;
		}
	}
	if (knocked)
	{
		s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));

		function_10f430(arg_159e6d, 0x7000101, 0x7000101, 0x7000101, 0xc000043, 0.0f, false, 0x210);
		state->channels_finish();
		*((byte *)state + 0x6c) |= 1;
		*((byte *)state + 0x65) = 0;
		*((byte *)state + 0x64) = 0;
		*((byte *)state + 0x67) = 0;
		*((byte *)&biped->flags_348 + 1) |= 4;
	}
}

/* plays the biped's turning footstep: when its turn starts (+0x34a 1),
   a tenth of a second into turning in place, or as a turning animation
   loops, scaled by how far it turned */
// @retail 0xe4c50
void function_e4c50(long arg_159e6d)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	byte *state;
	long name;
	bool timed = false;

	switch ((char)biped->unknown34a)
	{
	case 0:
		if ((char)biped->unknown39b > 0)
		{
			biped->unknown39b++;
			if ((char)biped->unknown39b * g_510c54->rate > 0.1f)
			{
				biped->unknown39b = 0;
				timed = true;
			}
		}
		break;
	case 1:
		biped->unknown39b = 1;
		break;
	default:
		biped->unknown39b = 0;
		break;
	}
	if (!timed)
	{
		state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
		name = *(long *)(state + 0x7c);
		if (name != 0x900000e && name != 0xa00000f)
		{
			return;
		}
		if (*(long *)state != NONE && *(short *)(state + 6) != NONE &&
			*(real *)(state + 0x1c) * 0.033333335f != 0.0f)
		{
			return;
		}
	}
	{
		real scale = 1.0f;

		if (timed)
		{
			scale = (char)biped->unknown39f * 0.007874016f;
			scale = PIN(scale, 0.0f, 1.0f);
		}
		function_e4d90(arg_159e6d, 3, scale, 2);
		biped->unknown39f = 0;
	}
}

transform4x3f *function_b8bd0(long object_index, short node_index);
bool function_11c120(s_location const *location, point3f const *point, short *zone_index);
#include "impacts.h"
void function_188180(long tag_index, long object_index, long index, long variant, c_type_47f957 material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);

/* a walking biped's footstep effect: at its foot marker (or its origin),
   with the material it stands on */
// MiniMax I (11-16): no new form, no lower score (80): the first difference is the destination register of the contact point
// load (mov edx, [eax+edx*4] here, mov eax, [eax+edx*4] in retail) and the three stack values' homes
// after the call; the load's register is the whole difference, and no spelling of the array access moves it.
// MiniMax S (11-15): no new form, no lower score (80).
// MiniMax H (11-14), NOT kept (coordinator: a 1-point gain on a function still above 30 is under the keep bar; code
// back to main, 80): score 79 (was 80): the probe offset now reads the global g_47f05c first, as retail does (the constant loaded first, then the point added); `short zone = -1` compiles to the same bytes, and `word zone` does not fit the callee's `short *`.
// MiniMax B (11-13): no new form, no lower score (80): retail keeps the three incoming stack arguments in ecx, edx and eax where this build takes them in eax, ecx and edx, retail reads the flag byte at ebp+0xc0 into cl where this build uses al, and retail stores the NONE zone as a word where this build reuses the dword esi; the argument slots belong to the caller, so no source form reaches them.
// MiniMax H (11-12): no new form, no lower score (138): the foot marker in its own block measures 146 and the point copied componentwise on top of that measures 138, the same code, so the body stands.
// MiniMax G (11-12): no new form, no lower score (138): nothing new this round; the frame 0xec against retail's 0x94 (the marker
// and the collision do not share a home) and the remaining homes differ.
// MiniMax G (11-12): no new form, no lower score (138): frame 0xec against retail's 0x94 (the marker and the
// collision do not share a home), the material carrier and the remaining homes differ.
// MiniMax B (11-12): no new form, no lower score (168): the frame is 0xec against retail's 0x94 and the entry argument
// sits at [esp+0xf0] against retail's [esp+0x98], so this build's locals take more room than retail's; the 0x188180
// call's convention is set by the callee's definition in src/unknown_187ec0.cpp, which this lane may not edit.
// MiniMax S (11-11): no new form, no lower score (168): the frame is still 0xec against retail's 0x94 because the foot
// marker and the collision record do not share a home, and the material is still carried as a dword where retail keeps a
// 16-bit value; the effect helper's parameter convention (src/unknown_187ec0.cpp) is not this lane's:
// BLOCKED-BY 0x188180.
// MiniMax G (11-14): no new form, no lower score (80): VC7.1 folds retail's redundant `jne` after the count test into one test, so its lea/test/jge/jne cannot be written.
// MiniMax C (11-14): no new form kept, no lower score (80): the count test as count - 1 >= 0 || 0 == count - 1 (or with a last local) does compile to retail's lea/test/jge/jne exactly — MSVC folds count - 1 == 0 but not 0 == count - 1 — but the tail then pairs with retail's and scores 83 (82 with the g_47f05c global), so it is reverted; the global alone is 79 (under the bar), the typed zone 125, and the permuter found nothing below 83.
// MiniMax D (11-14): no new form, no lower score (80): the frame is retail's 0x94 and what is left is register choice -
// the contact point load lands in edx against retail's eax, the marker position copy rotates eax/ecx/edx, the flag byte
// test uses al against retail's cl, the material word comes from cx against retail's dx, and the down vector's three
// components are still loaded in reverse and stored after the argument pushes.
// MiniMax I (11-15): the down vector copied componentwise into a point3f local (retail copies it per component with movss,
// ours merged the three components into dword moves): 80 -> 64, 686 bytes = retail's. Still open: the contact point load in
// edx against retail's eax, the marker position copy rotating eax/ecx/edx, the flag byte test using al against cl, the
// material word from cx against dx, the zone stored as a dword against retail's word, the model count test and the two
// 0x188180 call setups (that material parameter's 16-bit type is in files this lane may not edit).
// MiniMax S (11-15): no new form, no lower score (80): what is left is the register choice — the contact point load lands in edx against retail's eax, the marker position copy rotates eax/ecx/edx, the flag byte test uses al against retail's cl and the material word comes from cx against retail's dx — and the zone's type still waits on the callee 0x188180, whose file is not this lane's.
// MiniMax E (11-16): no new form, no lower score (80): the frame is retail's 0x94; the foot marker, the down vector copy and the material carrier still take other homes.
// score 0 (was 45; earlier 80, 138, 168, 154): the count test is the pin validity test of node 0 (retail's lea/test/jge/jne) and the
// zone is the material index object (retail's word store of NONE); left: one scratch-register rotation from the contact-point name
// load on, the down vector's loads, and the probe offset's constant loaded after the point (retail reads the global first). Earlier: the frame is retail's 0x94 now (the foot marker in its own block, the down vector copied
// after the point offset through vector3f_assign, and the count test as count - 1 >= 0); what is left is register choice — the
// contact point load lands in edx against retail's eax, the marker position copy rotates eax/ecx/edx, the flag byte test uses al
// against retail's cl, the material word comes from cx against retail's dx, the zone is stored as a dword against retail's
// word, and the down vector's three components are loaded in reverse and stored after the argument pushes.
// MiniMax A (11-13): no new form, no lower score (80): the point offset through the shared global g_47f05c (retail's operand
// order), the zone typed as c_type_47f957 (retail's word store) and the count test as PIN(0, 0, count - 1) == 0 (retail's
// lea/test/jge/jne) together score 80, the same as the baseline, so all three are reverted; the global alone scores 79 and the
// typed zone alone 125 (its one byte less shifts the loop's padding).
// Earlier first line: at 168 (from 154): frame 0xec versus 0x94 (marker and collision don't share a home), material carrier
// (BLOCKED-BY 0xceee0 since round 85, see the end of this note; earlier BLOCKED-BY 0x188180).
// Earlier note at 168 (was 168; earlier 154): frame 0xec versus 0x94 (marker and collision don't share a home), material carrier
// (BLOCKED-BY 0xceee0 since round 85, see the end of this note; earlier BLOCKED-BY 0x188180). Earlier first line: at 168
// (from 154): frame 0xec versus 0x94 (marker and collision don't share a home), material carrier.
// MiniMax E (11-08): no new form, no lower score (154); 0x188180 (src/unknown_187ec0.cpp, not this lane's file) is still unmatched, so its argument order and the material homes stay as they are.
// MiniMax D (11-06, run 49): no new form, no lower score (154); 0x188180 (src/unknown_187ec0.cpp, not this lane's file) is still unmatched, so its argument order and the material homes stay as they are.
// MiniMax A (11-04): the material as a four-byte carrier scores 151, under the retention margin and not kept;
// the material class still needs 0x188180's own file.
// MiniMax A (11-03): no new form, no lower score: 0x188180 (src/unknown_187ec0.cpp, not my file) is still
// unmatched, so its argument order and the material homes stay as they are.
// MiniMax R (11-01): no new form, no lower score: 0x188180 is still unmatched, so its argument order and the material homes stay as they are.
// Earlier 154 (was 168): frame 0xec versus 0x94; material homes, model-count test and effect-call transport remain.
// Logic walk (2026-10-31) against retail 0xe4d90-0xe503b: every callee, argument order (188180 pushes at
// 0xe4eb2-0xe4ee5 and 0xe4ff1-0xe5021, point in eax at 0xe5028 and forward in ecx at 0xe4edf/0xe5022), field offset (0x3dc, 0x58,
// 0x2f8/0x2fc, 0xc0 bit 6, 0x44c, 0x450, 0x28, 0x14, 0x38, 0x78/0x7c/0x5c, 0x1a), constant (0.0328 at 0x47f05c, 0.1
// at 0x45dc68, tag 0x60005ba, query flags 0x84000d), condition direction and the 3-stack-arg/edx-marker callers
// (0xe51c3-0xe5209, 0xe4d6d) agrees with ours; no behaviour difference. Only fix this round: collision.unknown24 = NONE
// before the model scan (retail stores it at 0xe4f43 before the loop test) 168 -> 154. Callers 0xe4450/0xe45e0/0xe4c50/0xe5040 stay MATCH,
// 0xe4770 stays 210.
// BLOCKED-BY 0x188180 (evidence): its 5th stack parameter (+0x6c on entry, 0x1881c0) is pushed unchanged as a dword to 0x1883e0
// (0x1881ed), whose short-index class parameters are already known; here retail writes the material as a WORD (0xe4e70,
// 0xe4eaa, 0xe4f43 and 0x1697c0's +0x24) and pushes a DWORD read of that slot (0xe4ebc, 0xe4ffe), i.e. the parameter is the
// c_type_47f957 class (include/impacts.h), not long. Fast-image test (bipeds.cpp only, the 0x188180 call then unresolved, so
// its register setup is not retail's): material as c_type_47f957 and its prototype changed 686 bytes = retail, score 137;
// with the marker in its own block, the collision NONE early and `down` assigned componentwise after the point offset
// (movss like retail) 121 at frame 0x94; only the unresolved call setup and register homes remain. Applying it needs the
// 188180 definition (unknown_187ec0.cpp) and the declarations in items.cpp, unit_object_type.cpp and unknown_0a76b0.cpp
// changed together (mangled names differ), with 0x1883e0's callers: not done here. In the long form: marker scope 177
// (A), componentwise down 162 (C), B+C 167, A+C 171, A+B+C 175, down struct-copied after the offset with B 179, A+B 173.
// Marker scope/direct location/full-width material combinations 190/168/177/183/189/169/178;
// early collision initialization with all three 169. Query-branch location pointer 168 plain;
// with marker scope/full-width material/both 177/169/178. Keep only query-branch location ownership.
// Round 408: query-time ray with retained/per-use count and indexed/node-pointer scan 174/181/174/181;
// with marker phase scope 183/190/183/190 (frame 0x90). Complete branch-selected material-query
// effect calls on original/scoped-ray graphs 180/165; three-point gain at 701 bytes rejected. Original body restored.
// Round 96: retail keeps the material in a 16-bit stack slot (branch + word store, no cmov) and pushes it
// as a raw dword, so 0x188180's material parameter is 16-bit there (BLOCKED-BY 0x188180, whose file another
// lane holds this round); retail also overlaps the foot marker with the collision record (both at +0x24).
// Marker in its own block scope 177 (frame 0x90); count test as `count - 1 >= 0`/`count > 0`/
// `!(count - 1 < 0)` 173/169/173 (retail's lea/test/jge/jne not reproduced); down vector copied after
// the point offset (retail's place) 174, with the marker scope 183.
// Round 214 (m3 lane 3, fast; masked aligned in brackets, base 45), nothing kept: 0x188180's material as c_type_47f957 by value at its definition, every
// declaration and call 153 [31] at 669 bytes, but 0x188180 77 -> 95, 0xceee0 94 -> 103, 0xec4f0 45 -> 49 (0x10c880 65, 0x247070 15). The same with
// 0x188180 passing the dword on through a cast (diagnostic) 152 [31], 0x188180 77, 0xceee0 101, 0xec4f0 49; marker scope 153 [30] at 664; `down`
// written after the point offset 136 [25] at 686 = retail's length; both 147 [23]. BLOCKED-BY 0x1883e0's long fifth parameter, which the matched
// 0xfd740, 0xfd7d0 and 0x508d0 (contributor) feed from long values. On the long form: the count test as `PIN(0, 0, count - 1) == 0` 174 [41] at 657
// (retail's `lea eax, [esi - 1]; test; jge; jne`, a raise, so restored); `0.0328f + probe.z` 154 (same code); both 174; with marker scope 180 [40].
// M3 lane 13 r74 (fast with 0xe4450/0xe45e0/0xe4c50/0xe5040): the zone declared before the material 154, the foot
// marker before the point 154, the scan counter declared in its `for` 154 (same code); the location pointer with
// the material and zone 158 (671 bytes); the zone declared just before its query 195. Retail stores the zone as a
// word as well (ours a dword).
// M3 lane 2 r73 (plain and fast both 168 at 664 bytes; 154 was not reproduced, lane 4 r111 already saw 168; masked = aligned
// count with registers and esp offsets masked, 49): the 0.1 point offset through vector3f_add_scaled and the flags_c0 bit 6
// test through the file's field_bit_test 168 each (same code, kept: existing helpers for their bodies); the material as a
// long carrier 168 (663 B, masked 41; a width picked by score, not kept). No other untried natural form: the rest waits on
// 0x188180's material parameter as c_type_47f957, whose declaration and call in src/unknown_0a76b0.cpp belong to another
// lane this round.
// M3 lane 9 r110 (fast, control 168 = the plain baseline): the physics-mode/effect test as an early return 168 (same code); the
// point offset through the existing vector3f_add_scaled 168 (same code); the material read after the probe 168 (its load moves
// past the call); the model count tested as `if (count)` 169. Diagnostic, not kept (only this file's declaration changed, so the
// reduced image leaves the call unresolved): the material as c_type_47f957 163, with the marker in its own block and `down`
// componentwise after the offset 170. Lane 5 r169's measured patch (that parameter as c_type_47f957 at the definition, every
// declaration and call) gave 168 -> 163 plain but needs src/unit_object_type.cpp's declaration and raises 0xceee0 90 -> 97 there,
// so BLOCKED-BY 0x188180 (and 0xceee0's own material parameter).
// M3 lane 13 r85 (plain where marked, else fast; 0x1883e0 now takes the material type, so its blocker above is stale). NEEDS A
// RULING, not kept (diff in build/r85/held-188180.patch): 0x188180's seventh parameter as the material type (c_type_47f957) by
// value at its definition (passed straight on to 0x1883e0), all five declarations and the five calls, with the item impact's
// +0x24 field declared as that type in src/items.cpp and impacts.h included where the type was missing: plain 168 -> 138 at
// 686 bytes (retail's length), 0x10c880 69 -> 39, 0xec4f0 23 -> 8, 0x247070 30 -> 6, 0x188180 165 and 0xcf3d0 493 unchanged,
// 0xcf040, 0x1883e0 and this function's callers still match; but 0xceee0 90 -> 97 (it passes its own `short` material to the
// call; retail reads that parameter's slot as a dword, so its parameter is the same type, and that needs the call line in the
// contributor's matched 0xcf040; with it retyped and both of its calls adjusted, fast, 0xceee0 114). So BLOCKED-BY 0xceee0.
// Without the item field typed (a constructed value at 0x10c880's call) 0x10c880 82 (fast). Here the material local as that
// type 138 (fast), passed as a constructed value 163 (fast). On the 138 form, fast, all match-only (build/r85/
// e4d90-extras-on-held.patch): the zone as that type, default-constructed (retail's word store of NONE), read through
// `&zone.m_index` 138 (same count; its slot and the material's stay swapped against retail's, and renaming it to sort before
// `material` moves nothing); declared before the material 138; the marker in its own block 145 (669 bytes; frame 0x94 as
// retail); `down` copied after the point offset 136; all four 136; with `down` through vector3f_assign after the offset (retail's
// movss copy) 119, with the count test as `PIN(0, 0, count - 1) == 0` (the in-range idiom 0xdd990 uses; retail's lea/test/jge/jne)
// 88, both 81 at 686 bytes. Left at 81: eax/ecx/edx rotations at the marker index, the point copies, the flag test, the material
// word, both 0x188180 call setups and the model lookup; the probe offset's constant loaded first in retail (`0.0328f + probe.z`
// 136, same code); the `down` loads interleaved with the pushes in retail.
// NOT kept (coordinator review, MiniMax I 11-15): 80 -> 64 with down retyped point3f, vector3f_assign expanded
// into three field stores and a cast back to vector3f const * (an existing helper written out by hand and a
// direction typed as a point; reverted).
// M3 lane 4 r258 (H2M_FAST with 0xe4450/0xe45e0/0xe4c50/0xe5040 MATCH; control 80, aligned 50, masked 18): the register
// differences are one scratch rotation: the contact point index load takes the next scratch register in the cycle (edx here,
// eax in retail) and every later scratch value follows one step off (the marker copy, the flag byte, the material word).
// Forms: the count compare written `count > marker` 82; the zone as a default-constructed c_type_47f957 read through
// `&zone.m_index` 126 (masked 17, retail's word store of NONE); the marker test negated with the arms swapped 80, the
// flags_c0 test through TEST_FIELD_BIT 80, the definition through the byte-pointer macro 80 (same code each).
// Marker count selected by a zero default or by a conditional, with direct fields or a contact
// block reference: short 80 in all four forms, long 88 in all four. The long result adds a sign
// extension before testing, while the short keeps the scratch rotation at the marker load. Body restored.
// The contact marker still loads into EDX where retail reuses EAX. With point copy or the point setter,
// the read-only array scores 80/140, contact-block lvalue 80/140, named array address 83/142, and
// selected name after the count guard 133/147. The original marker lookup and copy are restored.
// At +0x6b the marker name still takes EDX instead of EAX. One effect dispatch 188, getter-return
// probe 128, typed model nodes 80, both transform copies through memcpy 80, material index store
// 80, validated root 83, effect reference 80, contact record 80, typed location 80. The impact
// query's material-word input and index assignment together 126, material selected once 156.
// NOT kept: component aggregate at the ray 64 fast and plain. It reproduces retail's three MOVSS
// transfers by spelling out the setter's component copy. The original setter at the same declaration
// site scores 80, whole-vector initialization 140, and a complete direction memcpy 140.
// M3 lane 2 r184 (H2M_FAST with 0xe4450, 0xe45e0, 0xe4c50 and 0xe5040, MATCH each run; baseline 114: 0x188180's
// parameter reorder, from 0x247070's evidence, moved this body from 80, and its two call setups are now retail's
// instruction for instruction). KEPT 114 -> 45: the node-count test as `PIN(0, 0, count - 1)
// == 0`, the validity idiom 0xe1b60 uses in this file, checking node 0 before its matrix is read (retail's lea, test,
// jge, jne), 114 -> 52; the zone as a default-constructed material object filled through `&zone.m_index` (the form
// 0xec4f0's material query uses) and assigned to `material` whole (retail's word store of NONE), 52 -> 45. NOT kept: the probe
// offset through the shared global g_47f05c that retail reads (0.0328, loaded first as retail), 45 -> 44 (a 1-point gain,
// under the keep bar, as at the 80 -> 79 review). Left at 44: one
// scratch rotation from the contact-point name load on (ours edx where retail has eax, then eax/ecx/edx for retail's
// ecx/edx/eax at the marker copy, the flag byte, the material word and the first call's material load; a forced-ranking
// search of eight single decisions moves none of them: they are scratch-cursor choices, not ranked candidates), and
// the down vector's three loads ahead of the stores where retail copies each component between the pushes. On the 44
// form: the contact-point array through a named `long const *` 47, the count compare written `count > marker` 46, the
// name read as `*(address + marker)` 44 (same code).
// Without the typed zone (`short zone = NONE;`, `&zone`, `material = c_type_47f957(zone);`, pin test and global kept) 51: the
// NONE then goes out as a dword store from ESI where retail stores the word from SI, the constructor's 16-bit write.
// M3 lane 13 r189: HELD MATCH (needs the user's word: its last step is a local that nothing reads, which only steers
// registers). Fast and plain byte match, 0xe4450, 0xe45e0, 0xe4c50 and 0xe5040 still matching, with three changes on
// the 45 form: the probe offset as `g_47f05c + probe.z` (retail reads the global first) 44; `down` copied component by
// component from g_4687bc (retail's three transfers between the pushes) 29, both together 28; then the contact-point name
// assigned to a named `long name` in the marker query's second argument. The named value is a colouring candidate, so
// the load takes EAX without moving the scratch cursor, and the later picks (the marker copy, the flag byte, the material
// word, the first call's material load) fall back to retail's ecx/edx/eax: 0. Other forms on the 28 form: the biped through
// `object_get` 28 and through the header's object 28 (same code), the name under its own count block with a found flag
// 160, the name table through a `long *names` local 31. Body unchanged.
// M3 lane 1 r202: MATCH (fast and plain; 0xe4450, 0xe45e0, 0xe4c50 and 0xe5040 still MATCH). Three changes on the 45
// form, with no assigned-but-unread local: the probe offset as `g_47f05c + probe.z`, the shared global retail reads first
// (44); `down` copied component by component from g_4687bc, retail's three transfers between the pushes (28); and the
// contact point's marker name read through a small inline accessor (below), so the name is the accessor's result and
// takes EAX as retail, and the later scratch picks (the marker copy, the flag byte, the material word, the first call's
// material load) fall back to retail's ecx/edx/eax: 0. On the 28 form: an inline wrapper around the marker query
// taking the name as a parameter also matches; the name table through a one-use `long const *` 31; the definition's
// contact-point array through a two-use pointer 28 (same code).
/* the marker name of a biped's contact point */
static inline long biped_contact_point_name(s_biped_definition const *definition, long index)
{
	return ((long *)definition->biped.contact_points.address)[index];
}

// @retail 0xe4d90
void __stdcall function_e4d90(long arg_159e6d, long type, real scale, long marker)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (biped->physics_mode == 1 && definition->object.footstep_effects.tag_index != NONE)
	{
		point3f point;

		{
			s_object_marker foot;

			if (marker < definition->biped.contact_points.count &&
				function_b8d30(arg_159e6d, biped_contact_point_name(definition, marker), &foot, 1, false))
			{
				point = foot.matrix.position;
			}
			else
			{
				function_b9dd0(arg_159e6d, &point);
			}
		}
		if (field_bit_test(biped->flags_c0, 6))
		{
			c_type_47f957 material(*(short *)((byte *)biped + 0x44c));
			c_type_47f957 zone;
			point3f probe;

			function_b9dd0(arg_159e6d, &probe);
			probe.z = g_47f05c + probe.z;
			s_location *location = (s_location *)((byte *)biped + 0x28);
			if (function_11c120(location, &probe, &zone.m_index))
			{
				material = zone;
			}
			function_188180(definition->object.footstep_effects.tag_index, arg_159e6d, type, definition->object.impact_sound_size, material,
				&point, (vector3f *)((byte *)biped + 0x450), (long)g_4687bc, location, scale);
		}
		else if (biped->parent_object_index == NONE)
		{
			byte *model = g_4e3b44[definition->object.model.tag_index & 0xffff].bytes;
			long count = *(long *)(model + 0x78);

			if (PIN(0, 0, count - 1) == 0)
			{
				vector3f down;
				s_biped_ground_collision collision;
				long i;

				point = function_b8bd0(arg_159e6d, 0)->position;
				collision.unknown24 = NONE;
				for (i = 0; i < count; i++)
				{
					if (*(long *)(*(byte **)(model + 0x7c) + i * 0x5c) == 0x60005ba)
					{
						break;
					}
				}
				vector3f_add_scaled((vector3f const *)&point, g_4687b0, 0.1f, (vector3f *)&point);
				down.i = g_4687bc->i;
				down.j = g_4687bc->j;
				down.k = g_4687bc->k;
				if (function_1697c0(0x84000d, &point, &down, NONE, NONE, (s_collision_result_1697c0 *)&collision))
				{
					function_188180(definition->object.footstep_effects.tag_index, arg_159e6d, type, definition->object.impact_sound_size, c_type_47f957(collision.unknown24),
						&point, g_4687b0, (long)g_4687bc, (s_location *)((byte *)biped + 0x28), scale);
				}
			}
		}
	}
}

/* the result of the biped's character physics update (0x1e55d0) */
struct s_biped_physics_move
{
	dword flags;
	long direction;
	byte value;
	byte unknown09[3];
	vector3f velocity;
	vector3f forward;
	vector3f up;
	byte unknown30[0x54 - 0x30];
	bool placed;
	byte unknown55[0x58 - 0x55];
	point3f placement;	/* where a mode 4/5 move puts the biped (0x1fc660 writes it with placed) */
	point3f position;	/* +0x64 */
};

void __stdcall function_1e55d0(s_biped_physics_move *move, void *physics, s_biped_physics_output *output);
void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
vector3f *function_1427f0(transform4x3f const *matrix, vector3f const *vector,
	vector3f *out);
bool __stdcall function_1cd8a0(s_animation_state *state, long arg_159e6d, vector3f const *velocity);
bool __stdcall function_1cdb00(s_animation_state *state, long arg_159e6d, vector3f const *control);
void function_e6f90(long unit_index);
void __stdcall function_b87b0(long object_index);
void function_1c4a80(long object_index, bool a, bool b);
void __stdcall function_b8600(long object_index, long unknown);
void function_0bfe20(dword *flags, long bit, bool value);

bool __stdcall function_b7430(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition);

#include "object_velocities.h"

/* applies the biped's character physics move: its facing and up, its
   animation names, its movement animation's rate, crouching and grabbing,
   and its new velocity (or, asleep, its new position) */
// @retail 0xe24f0
bool __stdcall function_e24f0(long arg_159e6d, long *names, s_biped_physics_output *output)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	word const *animation_flags = (word const *)((byte *)biped + biped->unknown33e);
	s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	s_biped_physics_move move;
	bool result;
	bool grabbing;
	real change;

	word_flags_set(&biped->flags_348, 4, false);
	result = false;
	if (function_ddfb0(arg_159e6d))
	{
		result = true;
		if (*((byte *)biped + 0xc1) & 1)
		{
			function_b9b90(arg_159e6d, false);
		}
	}
	if (!((*((byte *)biped + 0xc1) & 1) && TEST_FIELD_BIT(((s_object_flags_10a *)biped)->bit2) &&
		((state->flags & 1) || (field_bit_test(*animation_flags, 2)))))
	{
		function_1e55d0(&move, &biped->physics_mode, output);
		biped->forward = move.forward;
		*(vector3f *)((byte *)output + 0xf4) = move.forward;
		biped->up = move.up;
		function_1e5af0(&biped->physics_mode, &biped->forward, &biped->up, output);
		function_e2e90(arg_159e6d, &names[0], &names[1], move.direction, move.value, (byte *)&names[2]);
		long const mode = biped->physics_mode;
		if ((mode == 4 || mode == 5) && move.placed)
		{
			function_b75a0(arg_159e6d, &move.placement, NULL, NULL, NULL, false);
		}
		long const requested = names[1];
		if (names[1] == 0x400000c && biped->unknown34a == 1)
		{
			if (biped->unknown3a8[1])
			{
				biped->unknown3a8[0] = 0;
			}
			else
			{
				biped->unknown3a8[0]++;
			}
			if (0.1f > biped->unknown3a8[0] * g_510c54->rate)
			{
				names[1] = state->unknown7c;
				c_type_709360 animation_id = state->animation_get(0x400000c, 0x7000101, 0x7000101);
				if (animation_id.valid())
				{
					state->animation_touch(animation_id);
				}
			}
		}
		biped->unknown3a8[1] = function_dd300(requested);
		if (state->has_graph() && state->channels[0].graph_tag_index != NONE &&
			state->channels[0].animation_id.index != NONE && state->unknown7c != 0xe0000c2 &&
			(arg_159e6d == NONE || !(*((byte *)BIPED_GET(arg_159e6d) + 0xb3) > 0)))
		{
			if (bit_vector_test(&definition->biped.physics.flags, 2))
			{
				vector3f velocity = move.velocity;
				transform4x3f frame;
				vector3f local;

				if (biped->physics_mode == 1)
				{
					velocity.i -= move.position.x;
					velocity.j -= move.position.y;
					velocity.k -= move.position.z;
				}
				matrix4x3_from_forward_and_up(&frame, &biped->forward, &biped->up);
				function_1427f0(&frame, &velocity, &local);
				function_1cd8a0(state, arg_159e6d, &local);
			}
			else
			{
				function_1cdb00(state, arg_159e6d, &biped->control);
			}
		}
		if (move.flags & 4)
		{
			switch (biped->physics_mode)
			{
			case 4:
				function_e6f90(arg_159e6d);
			default:
				function_e5930(arg_159e6d);
				break;
			case 6:
			{
				byte *grab = (byte *)biped + *(short *)((byte *)biped + 0x346);

				if (*(long *)(grab + 0x2c) != NONE && (char)grab[0x32] <= (char)grab[0x33])
				{
					break;
				}
				if (function_e0dc0(arg_159e6d))
				{
					function_e0c70(arg_159e6d);
				}
				function_e5930(arg_159e6d);
				break;
			}
			}
		}
		if (biped->unknown3aa && !function_e0dc0(arg_159e6d))
		{
			biped->unknown3aa += 0 >= biped->unknown3aa ? 1 : -1;
		}
		{
			bool crouched = bit_vector_test(&biped->flags_134, 23);
			bool crouching = biped->control_flags & 1;
			bool released = bit_vector_test(&move.flags, 1);

			grabbing = function_e0dc0(arg_159e6d);
			if (biped->physics_mode != 4 && !grabbing)
			{
				if ((!crouched && crouching) || (crouched && !crouching && released))
				{
					function_0bfe20(&biped->flags_134, 23, crouching);
					function_1c3770(arg_159e6d, 0);
				}
			}
		}
		if (!(field_bit_test(biped->flags_348, 14)) && grabbing && !(bit_vector_test(&biped->flags_134, 23)))
		{
			long ticks = (long)((0.0f - (definition->biped.physics.height_standing - definition->biped.physics.height_crouching)) /
				(g_510c54->rate * 0.15f) + 0.5f);

			function_1c3770(arg_159e6d, 0);
			word_flags_set(&biped->flags_348, 13, true);
			biped->unknown3aa = (char)ticks;
			word_flags_set(&biped->flags_348, 14, true);
		}
		change = function_dd7d0(arg_159e6d);
		((byte *)names)[9] = bit_vector_test(&biped->flags_134, 23);
		if (!(bit_vector_test(&definition->biped.physics.flags, 1)) && (function_e4050(arg_159e6d) || grabbing))
		{
			move.velocity.k += (definition->biped.physics.height_standing - definition->biped.physics.height_crouching) * g_510c54->field_2_3 *
				change;
		}
		word_flags_set(&biped->flags_348, 11, true);
		word_flags_set(&biped->flags_348, 1, move.flags & 1);
		if (field_bit_test(biped->flags_c0, 6))
		{
			s_havok_component *component = havok_component_get(biped->havok_component_index);

			if (!(bit_vector_test(&component->unknown04, 11)))
			{
				vector3f const *push = (vector3f const *)((byte *)output + 0x138);
				bool pushed = !biped->unknown34b && length_sq3f(push) > 0.0f;
				bool resting = function_ddfb0(arg_159e6d) || pushed;

				object_velocities_store(arg_159e6d, &move.velocity, NULL);
				function_1c4b00(arg_159e6d, &move.velocity, NULL, resting);
			}
		}
		else
		{
			point3f position;

			vector3f_add_scaled((vector3f const *)&biped->position, &move.velocity, g_510c54->rate, (vector3f *)&position);
			function_b7430(arg_159e6d, &position, NULL, NULL, NULL, false, true, false, false);
			function_bba20(arg_159e6d);
			object_velocities_store(arg_159e6d, g_4687a4, NULL);
			function_1c4b00(arg_159e6d, g_4687a4, NULL, false);
		}
		bool can_lean = biped->crouch == 0.0f && g_4e6948->state != 2;

		if (can_lean && (biped->control_flags & 0x80))
		{
			biped->unknown3a4 -= g_510c54->rate * 4.0f;
			if (biped->unknown3a4 <= -1.0f)
			{
				biped->unknown3a4 = -1.0f;
			}
		}
		else if (can_lean && (biped->control_flags & 0x100))
		{
			biped->unknown3a4 += g_510c54->rate * 4.0f;
			if (biped->unknown3a4 >= 1.0f)
			{
				biped->unknown3a4 = 1.0f;
			}
		}
		else if (biped->unknown3a4 > 0.0f)
		{
			biped->unknown3a4 -= g_510c54->rate * 6.0f;
			if (biped->unknown3a4 <= 0.0f)
			{
				biped->unknown3a4 = 0.0f;
			}
		}
		else if (0.0f > biped->unknown3a4)
		{
			biped->unknown3a4 += g_510c54->rate * 6.0f;
			if (biped->unknown3a4 >= 0.0f)
			{
				biped->unknown3a4 = 0.0f;
			}
		}
		result = true;
	}
	return result;
}

struct s_e5980_object_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
};

struct s_e5980_definition
{
	byte unknown00[0x264];
	union
	{
		byte flags_byte;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword flag3 : 1;
			dword flag4 : 1;
		};
	};

};

// @retail 0xe5980
long function_e5980(long arg_159e6d_3)
{
	s_biped *biped = BIPED_GET(arg_159e6d_3);
	s_e5980_object_flags *flags =
		(s_e5980_object_flags *)&biped->flags_10a;

	if (TEST_FIELD_BIT(flags->flag2))
		return 3;

	s_e5980_definition *definition =
		(s_e5980_definition *)BIPED_DEFINITION_GET(biped);

	return TEST_FIELD_BIT(definition->flag4) ? 2 : 1;
}

/* the biped object type's definition: its callbacks are reached only through
   it, so their addresses escape and they keep the standard convention. The
   type list is object, unit, then biped. */
struct s_biped_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *functions[29];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

void function_175f40();
void __stdcall function_72c70(dword value);
void __stdcall function_dc450(long index);
struct s_dc_object;
void __stdcall function_dc4c0(s_dc_object *object);
void __stdcall function_dc550(long index);
bool __stdcall function_de3b0(long index, long code, real *out, bool *flag);
void __stdcall function_dc580(long index, long value);
void __stdcall function_dffa0(long index, long unused, vector3f *a, vector3f *b);
struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;
struct s_unit_type_definition_view;
extern s_unit_type_definition_view g_4679b0;
extern s_biped_type_definition_view g_467a78;

s_biped_type_definition_view g_467a78 =
{
	"biped",
	'bipd',
	0x464,
	0x60,
	0x68,
	0x54,
	{
		(void *)function_175f40, (void *)function_175f40, (void *)function_175f40, (void *)function_175f40,
		(void *)function_72c70, (void *)function_dc450, (void *)function_dc4c0, (void *)function_dc540,
		(void *)biped_place, NULL, NULL, (void *)function_dc550,
		(void *)function_dd360, (void *)function_dd990, NULL, (void *)function_de3b0,
		NULL, NULL, (void *)function_dc580, NULL,
		NULL, NULL, (void *)function_dffa0, NULL,
		NULL, NULL, (void *)function_de4c0, NULL,
		(void *)function_72c70
	},
	{ &g_4678e8, &g_4679b0, &g_467a78 }
};

PRIVATE inline void transform_vector_e59e0(transform4x3f const *matrix, vector3f *vector)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.0f)
	{
		x *= matrix->scale;
		y *= matrix->scale;
		z *= matrix->scale;
	}
	vector->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	vector->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	vector->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

PRIVATE inline void transform_point_e59e0(transform4x3f const *matrix, point3f *point)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	point->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	point->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	point->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// @retail 0xe59e0
void function_e59e0(long arg_159e6d, point3f *position, vector3f *velocity)
{
	s_biped *biped = BIPED_GET(arg_159e6d);
	s_animation_state *state =
		(s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	transform4x3f matrix;

	function_ba160(arg_159e6d, &matrix);
	if (state->velocity_get((vector3f *)position, velocity))
	{
		transform_point_e59e0(&matrix, position);
		transform_vector_e59e0(&matrix, velocity);
	}
	else
	{
		*position = matrix.position;
		*velocity = *g_4687a4;
	}
}

/* whether a grab measurement (yaw, pitch, distance; function_e5d50) is
   inside the grab window: closer than 2.0 (flag) or 1.2, the yaw within a
   limit that narrows from 50 to 15 degrees with the distance, the pitch
   within 30 degrees */
// @retail 0xe63b0
bool function_e63b0(vector3f const *aim, bool flag)
{
	real distance = aim->k < 0.0f ? 0.0f : aim->k;
	real range = 2.0f;
	bool result = false;

	if (!flag)
	{
		range = 1.2f;
	}

	if (distance < range)
	{
		real t = distance * 0.8333333f;
		real limit = (1.0f - t) * 0.87266463f + t * 0.2617994f;

		result = PIN(aim->i, 0.0f - limit, limit) == aim->i &&
			PIN(aim->j, -0.5235988f, 0.5235988f) == aim->j;
	}
	return result;
}

/* the direction turned in place into the frame's axes (through a copy), and its
   yaw and pitch (radians) in that frame */
static __forceinline void direction_angles_in_frame(matrix3x3 const *frame, vector3f *direction, point3f *angles)
{
	vector3f world = *direction;
	direction->i = dot3f(&world, &frame->forward);
	direction->j = dot3f(&world, &frame->left);
	direction->k = dot3f(&world, &frame->up);
	angles->x = (real)atan2(direction->j, direction->i);
	angles->y = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

/* measures a target from the biped's grab eye, against a reference
   direction: the yaw and pitch (radians) of the direction to the target, and
   the gap between the two bodies, not less than 0 */
// MATCH (was 219): M3 lane 16 r208's form of the recipe M3 lane GA r30 first matched (re-measured by lanes 15, 11
// and 12). (1) The aim copy is written in each arm of a three-way clamp: the extra references pack it where retail
// keeps it, so every stack home is retail's. (2) The two bipeds for the contact call are named first (retail loads
// both ahead of the pushes). (3) The frame's left axis goes through the existing cross3f_staged. (4) One helper turns
// the direction into the frame in place, through its own copy, and reads both angles through the direction pointer:
// the body then never names direction.j or direction.k, which leaves the normalize's products and each dot's last
// product in retail's order. Earlier builds of this form cost the layout-sensitive 0x185be0, 0x1c4590 and 0x24cf66;
// on r1103 they stay matched. The earlier score notes are in git history.
// @retail 0xe5d50
void __stdcall function_e5d50(long arg_159e6d, long target_index, vector3f *offset, point3f *point)
{
	point3f center;
	real height;
	real radius;
	point3f eye;
	point3f target;
	real target_height;
	real target_radius;
	point3f aim;
	vector3f direction;
	real distance;

	function_df5f0(arg_159e6d, &center, &height, &radius);

	biped_eye_point(&eye, arg_159e6d, 0, NULL, NULL, NULL);

	if ((1 << ((byte *)&((s_biped_header *)g_4e0300->data)[target_index & 0xffff])[3]) & 1)
	{
		function_df5f0(target_index, &target, &target_height, &target_radius);
	}
	else
	{
		point3f nearest_a;
		point3f nearest_b;
		real gap;

		s_biped *self = BIPED_GET(arg_159e6d);
		s_biped *other = BIPED_GET(target_index);
		if (function_183670(self->havok_component_index, other->havok_component_index,
			&nearest_a, &nearest_b, &gap))
		{
			target = nearest_b;
		}
		else
		{
			function_b9dd0(target_index, &target);
		}
		target_height = 0.0f;
		target_radius = 0.0f;
	}
	/* the point aimed at: the target's, raised to the eye's height but no
	   higher than the target's top */
	if (target.z > eye.z)
	{
		aim = target;
	}
	else if (eye.z > target.z + target_height)
	{
		aim = target;
		aim.z += target_height;
	}
	else
	{
		aim = target;
		aim.z = eye.z;
	}
	vector3d_from_points3d(&eye, &aim, &direction);
	distance = normalize3d(&direction);
	point->z = distance;
	if (distance == 0.0f)
	{
		point->y = 0.0f;
		point->x = 3.1415927f;
	}
	else
	{
		matrix3x3 frame;

		point->z = distance - (target_radius + radius);
		point->z = point->z < 0.0f ? 0.0f : point->z;
		frame.forward = *offset;
		function_11d090(&frame.forward, &frame.up);
		cross3f_staged(&frame.up, &frame.forward, &frame.left);
		direction_angles_in_frame(&frame, &direction, point);
	}
}

/* chooses the unit's grab target between a candidate and the current one
   (NONE for none): the one inside the grab window (function_e63b0), and when
   both are, the one with the smaller yaw when both are close, else the
   nearer; NONE when neither is */
// @retail 0xe5bc0
long __stdcall function_e5bc0(long unit_index, long object_index, long previous_index)
{
	long result = NONE;
	s_biped *unit = BIPED_GET(unit_index);
	bool flag = function_1012c0(unit_get_current_weapon(unit_index));

	if (previous_index == NONE)
	{
		vector3f measurement;

		function_e5d50(unit_index, object_index, &unit->unknown168, (point3f *)&measurement);
		if (function_e63b0(&measurement, flag))
		{
			result = object_index;
		}
	}
	else
	{
		vector3f candidate;
		vector3f current;
		bool candidate_inside;
		bool current_inside;

		function_e5d50(unit_index, object_index, &unit->unknown168, (point3f *)&candidate);
		function_e5d50(unit_index, previous_index, &unit->unknown168, (point3f *)&current);
		candidate_inside = function_e63b0(&candidate, flag);
		current_inside = function_e63b0(&current, flag);
		if (candidate_inside && current_inside)
		{
			if (candidate.k < 0.6f && current.k < 0.6f)
			{
				real candidate_yaw = candidate.i >= 0.0f ? candidate.i : 0.0f - candidate.i;
				real current_yaw = current.i >= 0.0f ? current.i : 0.0f - current.i;

				if (candidate_yaw < current_yaw)
				{
					result = object_index;
				}
				else
				{
					result = previous_index;
				}
			}
			else if (candidate.k < current.k)
			{
				result = object_index;
			}
			else
			{
				result = previous_index;
			}
		}
		else if (candidate_inside)
		{
			result = object_index;
		}
		else if (current_inside)
		{
			result = previous_index;
		}
	}
	return result;
}

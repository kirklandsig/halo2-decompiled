// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_10F1E0.CPP: a unit's animation control: resetting the state at the
   object's offset +0x33e, and starting a unit's base animation, its weapon
   animations and its overlays on the animation state at offset +0x12a
   (unknown_1cafc0.cpp). The neighbouring queries are in unknown_10db60.cpp,
   unknown_10dc70.cpp and unknown_10ee20.cpp. */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1dacb0.h"
#include "unknown_1cafc0.h"
#include <string.h>
#include "object_markers.h"
#include <xmmintrin.h>
#include <math.h>
#include "unknown_11cc90.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
#include "reciprocal_normalize.h"

/* the unit (a view of the object data) */
struct s_unit_animation_object
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x10a - 0x18];
	word flag0 : 1;
	word flag1 : 1;
	word animation_frozen : 1;
	word : 13;
	byte unknown10c[0x116 - 0x10c];
	short node_matrices_offset;
	byte unknown118[0x12a - 0x118];
	short animation_state_offset;
	byte unknown12c[0x134 - 0x12c];
	byte unknown134[3];
	byte flags137;
	byte unknown138[4];
	long field_13c;
	byte unknown140[8];
	dword flags148;
	byte unknown14c[0x1f6 - 0x14c];
	char index1f6;
	char index1f7;
	byte unknown1f8[0x33e - 0x1f8];
	short control_offset;
};

struct s_unit_animation_object_header
{
	byte unknown00[8];
	s_unit_animation_object *object;
};

/* a 4 byte state of the control, five of them at +0x80 */
struct s_unit_animation_slot
{
	byte unknown0;
	byte unknown1;
	byte unknown2;
	byte unknown3;
};

/* the state at the unit's offset +0x33e */
struct s_unit_animation_control
{
	union
	{
		word flags;
		struct
		{
			word flag0 : 1;
			word overlay : 1;
			word : 5;
			word flag7 : 1;
			word flag8 : 1;
			word : 7;
		};
	};
	byte unknown02;
	byte unknown03;
	long unknown04[4];
	long unknown14[4];
	byte unknown24[0x28 - 0x24];
	long unknown28;
	byte unknown2c[0x7c - 0x2c];
	short marker_7c;
	short marker_7e;
	s_unit_animation_slot slots[5];
	long weapon_class;
	long weapon_type;
	c_animation_channel channel_9c;
	c_animation_channel channel_bc;
	c_animation_channel channel_dc;
	c_type_709360 animation_fc;
	c_type_709360 animation_100;
	c_type_709360 animation_104;
	c_type_709360 animation_108;
	c_type_709360 animation_10c;
	c_type_709360 animation_110;
	c_type_709360 animation_114;
	c_type_709360 overlays[3];
};

/* the unit's definition (its model at +0x38) and the model's (its animation
   graph at +0x14) */
struct s_unit_animation_definition
{
	byte unknown00[0x38];
	long model_tag_index;
	byte unknown3c[0xbc - 0x3c];
	dword flags;
};

struct s_unit_animation_model
{
	byte unknown00[0x14];
	long graph_tag_index;
};

#define UNIT_ANIMATION_OBJECT(index) (((s_unit_animation_object_header *)g_4e0300->data)[(index) & 0xffff].object)
#define UNIT_ANIMATION_STATE(unit) ((s_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ANIMATION_CONTROL(unit) ((s_unit_animation_control *)((byte *)(unit) + (unit)->control_offset))
#define TAG_BYTES(index) (g_4e3b44[(index) & 0xffff].bytes)
#define GRAPH_GET(index) ((s_graph_tag *)TAG_BYTES(index))

bool g_5107f8;
bool g_4686a4 = true;

bool function_0c7070(long object_index);

// score 6 (was 6): the parameter is masked in ECX where retail masks it in EAX; the argument is
// passed in the other register.
// @retail 0x111010
bool function_111010(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = true;
	if (function_0c7070(unit_index))
		result = false;
	else
	{
		switch (UNIT_ANIMATION_STATE(unit)->unknown7c)
		{
		case 0x400004a: case 0x400076c: case 0x400076d:
		case 0x500000a: case 0x5000024: case 0x50000c3:
		case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
		case 0x600005f: case 0x600008c: case 0x60000cc: case 0x60000cd: case 0x60006ac:
		case 0x700000d: case 0x700002c: case 0x7000543: case 0x700076e:
		case 0x80000c4: case 0x800061e: case 0x800076f:
		case 0x900000e: case 0x9000011: case 0x9000012: case 0x900001f: case 0x9000020:
		case 0xa00000f: case 0xa000010: case 0xa000013: case 0xa00002d: case 0xa00003e:
		case 0xa000040: case 0xa00022d: case 0xa0005b9: case 0xa000767:
		case 0xb00002e: case 0xb00022e: case 0xb0005b2:
		case 0xc000073: case 0xc000075: case 0xc000077: case 0xc0006b3: case 0xc0006cd:
		case 0xd000021: case 0xd00002b: case 0xd00022c:
		case 0xe00002a: case 0xe000038: case 0xe00003b: case 0xe0000c2: case 0xe0000c3: case 0xe00067d:
		case 0xf00003a: case 0x1000006c: case 0x11000074: case 0x11000076: case 0x140005b3:
			result = false;
		}
	}
	return result;
}

real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);

PRIVATE __forceinline short duration_ticks_1145f0(real seconds)
{
	long ticks;
	seconds *= g_510c54->field_2_3;
	__asm
	{
		fld seconds
		fistp ticks
	}
	return (short)ticks;
}

// @retail 0x1145f0
short function_1145f0(long definition_index, s_sound_permutation_reference const *reference, short type)
{
	if (definition_index != NONE)
		return duration_ticks_1145f0(sound_permutation_reference_duration(definition_index, reference));
	if (type == 12)
		return duration_ticks_1145f0(0.5f);
	return duration_ticks_1145f0(1.5f);
}

// @retail 0x113260
bool function_113260(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = false;
	if (!(bool)((definition->flags >> 11) & 1) && state->graph_tag_index != NONE &&
		state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
		g_4686a4 && ((unit->flags148 & 0x8000) || (unit->flags137 & 1)) &&
		(unit->index1f6 != NONE || unit->index1f7 != NONE))
		result = true;
	return result;
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// @retail 0x112dc0
void __stdcall function_112dc0(long unit_index, transform4x3f *matrix)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (control->unknown28 != NONE && function_badc0(control->unknown28, (dword)NONE))
	{
		s_unit_animation_object *parent = UNIT_ANIMATION_OBJECT(control->unknown28);
		transform4x3f *nodes = (transform4x3f *)((byte *)parent + parent->node_matrices_offset);
		function_142a60(nodes, matrix, matrix);
	}
}

/* Partial view of the callback table slot at 0x467a20. */
struct s_unit_matrix_callbacks
{
	void (__stdcall *update)(long, transform4x3f *);
};
s_unit_matrix_callbacks g_467a20 = { function_112dc0 };

void function_1420f0(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void function_141ce0(real yaw, real pitch, real roll, transform4x3f *out);
vector2f *function_11df30(vector2f *angles, vector3f const *v);

/* function_142700's body, which retail expands here (its own file is built /Ob1) */
PRIVATE inline point3f *transform_inverse_point_112e20(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	if (matrix->scale != 0.0f)
	{
		real x = point->x - matrix->position.x;
		real y = point->y - matrix->position.y;
		real z = point->z - matrix->position.z;
		if (matrix->scale != 1.0f)
		{
			real inverse = 1.0f / matrix->scale;
			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
		out->y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
		out->z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	}
	else
	{
		out->x = 0.0f;
		out->y = 0.0f;
		out->z = 0.0f;
	}
	return out;
}

PRIVATE __forceinline real angle_radians_112e20(real degrees)
{
	return degrees * 0.017453292f;
}


/* turns a node transform toward a target point, within yaw and pitch limits */
// Matched (was 64): M3 lane 5 r278 re-measured GA22's form on current main: the direction filled through a file-local
// copy of function_142700's body (retail expands it here; its own file is built /Ob1, so a call stays a call),
// normalised by the existing normalize_particle_direction_2b and turned into the angle pair by the existing
// function_11df30, function_112e21's asm gone. Byte match with 0x24cf66, 0x185be0 and 0x1c4590 still matching. Earlier
// notes:
// Earlier 64 (was 133): the frame, the offset's arithmetic and the direction's registers (i, j, k
// in xmm3, xmm1, xmm2) now match. Retail clears and stores the direction in i, j, k order (ours
// j, k, i), and its normalisation scales j and k in place where ours copies the factor first
// (3 bytes longer), so every later address is shifted. Tried: relative.i = inverse * relative.i
// with vector3d_from_points3d (133, the compiler commutes it); the offset as a vector3f (71,
// the j row regrouped as (left.j * y + left.i * x) + left.k * z); the direction as three
// scalars (105); the clearing in i, j, k order (91, i, j, k land in xmm1, xmm2, xmm3); the
// normalisation written i = inverse * i, j = j * inverse, k = k * inverse (no change). Tried at
// 133 (lane): shared normalization scale 133, relative scale 136, both scales 136, reciprocal-root
// intrinsic 168, two-angle helper precision probe 119 (rejected).
// b15H (11-17) walk against retail, fast build on r848: every statement, offset and branch sense matches (static
// limits, frame, offset arithmetic, both sums, the atan2 pair, both clamps, the rotation call, the scale restore). Only
// two spots differ. (1) The zero branch: retail 0x112f77-0x112f7d clears into xmm3, xmm1, xmm2 and stores i, j, k at
// 0x112fa4-0x112fb0 (the out->x, y, z order of function_142700, whose body retail inlines here); ours stores j, k, i.
// The register a component gets follows the first-assigned order (j, k, i gives retail's registers); every other
// clearing order (i, j, k 91; i, k, j 83; j, i, k 83; k, i, j 88; k, j, i 82) or a point3f direction scores the same,
// and the zero branch first as `== 0.0f` 110-116. (2) The scale: retail multiplies i into a copy of the factor
// (0x112fd1) but j and k in place (0x112fd5, 0x112fd9); ours copies for j. No spelling of the three products moves it
// (i = inverse * i, j * inverse, *=, every order), nor `real const inverse`, an initialised inverse or an inline
// pointer helper (all 64). Calling function_142700 instead of the body: 329 (not inlined in the fast build).
// GA22 (34 fast + 8 plain trials; exact byte MATCH 0 at 627/627 B held as a patch, body unchanged):
// accessing direction only by pointer across all four boundaries (inline inverse-point transform matching
// function_142700's body, normalize_particle_direction_2b(&direction) from reciprocal_normalize.h dropping
// function_112e21, and matched function_11df30((vector2f *)&angles, &direction)) matches 627/627 bytes (0 diffs;
// plain check verified all 44 file peers including caller 0x1132f0 and all 5 callees MATCH, 298 targets verified,
// 0 differ). Held because any net function addition (+1..+4) to this TU flips whole-image LTCG watch functions
// (0x24cf66:2 and either 0x1c4590:5 at +1/+2 fns or 0x185be0:2 at +3/+4 fns); 0-new-function forms score 91 (624 B).
// M3 lane 4 r268 (plain checks): that form (a file-local copy of function_142700's body, the existing
// normalize_particle_direction_2b, function_11df30 on a vector2f view, function_112e21 dropped; +4 functions) still
// matches 627/627 on current main, and the full check still loses 0x185be0 (2) and 0x24cf66 (2), both a swapped pair of
// independent loads. Diagnostics (restored): one empty inline helper called here, body otherwise main's, loses
// 0x1c4590 (5) and 0x24cf66 (2); the same helper in a file linked after the watch functions loses nothing; the match
// form plus 1/2/3/4 empty helpers loses 0x185be0+0x24cf66 / 0x24cf66 / 0x24cf66 / 0x24cf66; function_112e21 folded
// into this body (one function fewer, 65) loses nothing. So the flips follow the count of functions compiled ahead of
// those files, not this body: counts 0 and -1 keep them, +1 to +8 lose 0x24cf66. Every matching form needs at least
// one net helper, so this match waits on 0x24cf66's load-order tie (or a natural removal of helpers ahead of it).
// GB32 (held at review): a byte match with 0 lost in the full check came from replacing angle_radians_112e20 and
// function_112e21 with two new file-local helpers (the inverse-point transform and a normaliser with the reciprocal
// root written into it), chosen among trials by the TU's net function count, and the normaliser writes out
// reciprocal_normalize.h's helper instead of calling it. A spelling picked for the count is layout steering (same
// ruling as 0x296e60 on 11-27), so main's body stays; the form is kept as a held lead.
// M3 lane 11 r178 (fast screen with 0x1132f0, 0x11df30, 0x142a60, 0x141ce0, 0x1420f0; control 64): the normalisation
// through the existing normalize_particle_direction_2b 64 (630 B); only the products through the existing
// scale_particle_vector_2b (retail's mixed operand order) 64 (630 B: the products stay factor-first while the direction
// is a plain local); the angle pair through function_11df30 on a vector2f view 64; both 64; both with the transform as a
// call to function_142700 347 (417 B: its /Ob1 file keeps it a call, caller 0x1132f0 52). BLOCKED-BY 0x142700 (retail
// expands it here). Body unchanged.
// M3 lane 3 r333 (fast with 0x1132f0, 0x11df30, 0x142a60, 0x141ce0, 0x1420f0; control 64): the zero branch as
// `direction.i = direction.j = direction.k = 0.0f;` 82, as `direction.k = direction.j = direction.i = 0.0f;` 91; the
// inverse initialised at its declaration 64; the existing inverse_sqrt_2b96 (include/reciprocal_normalize.h) in place
// of this file's rsqrtss copy 64 (same code); the squared length through dot3f 64. BLOCKED-BY 0x142700 as above.
// M3 lane 5 r271 (reduced-image screens with 0x1132f0, 0x11df30, 0x142a60, 0x141ce0 and 0x1420f0, MATCH each run;
// control 64, aligned 9): the zero branch through the existing vector3f_assign 91 (aligned 39); the direction
// zero-initialised at its declaration with no else arm 166 (654 B); the normalisation test as `squared > 0.0f` 68 at
// retail's 627 B (comiss/jbe where retail has ucomiss/lahf/jnp: retail tests inequality); the squared length summed
// i, j, k 64 (same code); the scale factor declared at the top ahead of the direction 64 (same code). Retail multiplies
// i into a copy of the factor and j and k in place, the operand order the inlined 0x142700 body leaves; 0x142700's file
// is held by another lane this round, so still BLOCKED-BY 0x142700. Body unchanged.
// M3 lane 13 r183 (fast with 0x1132f0, MATCH each run; control 64). A forced-ranking search: the three direction
// components have identical per-block priority (98) and colour by creation order, which follows the zero branch's
// statement order, so retail's i, j, k clearing gives the wrong registers; on that order one ranking step (i one below
// j and k) is worth 91 -> 58 (first difference +0x196), and on main's body no single decision improves 64. Forms: 0x142700
// called with a `__forceinline` declaration in this file 344 (420 B, still a call: its /Ob1 file decides); the zero
// branch i, j, k with the products through the existing scale_particle_vector_2b 91, with the existing
// normalize_particle_direction_2b 91; the zero branch through the existing real_point3d_set 91, with the normaliser 91.
// Retail's mixed products (i factor-first into a copy, j and k in place) are scale_particle_vector_2b's written order,
// which survives only through a pointer the compiler does not resolve to the local (0x142700 expanded across files).
// Still BLOCKED-BY 0x142700. Body unchanged.
// M3 lane 3 r341 (H2M_FAST with 0x1132f0 MATCH; control 64). Reading: after the join retail stores the direction to
// its frame in i, j, k order and ours in the zero branch's statement order (j, k, i), while the registers follow
// candidate creation; in retail both come from the expanded 0x142700 writing through its out pointer. Forms: the
// zero branch as `memset(&direction, 0, sizeof(direction))` 124 (653 B); the direction declared at the top of the
// function 64 (same code); both 124; the zero branch i, j, k with the angle pair through the existing 0x11df30 on a
// vector2f view 91, with the existing normalize_particle_direction_2b as well 91. 0x142700's file is held by another
// lane this round, so still BLOCKED-BY 0x142700 (retail expands it here). Body unchanged.
// @retail 0x112e20
void function_112e20(transform4x3f *matrix, point3f const *target, transform4x3f const *orientation)
{
	static real yaw_limit = angle_radians_112e20(30.0f);
	static real pitch_limit = angle_radians_112e20(15.0f);
	real scale = matrix->scale;
	transform4x3f frame;
	function_1420f0(&frame, &matrix->position, &orientation->forward, &orientation->up);
	vector3f direction;
	transform_inverse_point_112e20(&frame, target, (point3f *)&direction);
	normalize_particle_direction_2b(&direction);
	s_view_angles angles;
	function_11df30((vector2f *)&angles, &direction);
	if (0.0f - yaw_limit > angles.yaw)
		angles.yaw = 0.0f - yaw_limit;
	else if (angles.yaw > yaw_limit)
		angles.yaw = yaw_limit;
	if (0.0f - pitch_limit > angles.pitch)
		angles.pitch = 0.0f - pitch_limit;
	else if (angles.pitch > pitch_limit)
		angles.pitch = pitch_limit;
	transform4x3f rotation;
	function_141ce0(angles.yaw, angles.pitch, 0.0f, &rotation);
	function_142a60(&frame, &rotation, matrix);
	matrix->scale = scale;
}


PRIVATE __forceinline void channel_reset_114240(c_animation_channel *channel)
{
	channel->graph_tag_index = NONE;
	channel->animation_id.graph_index = NONE;
	channel->animation_id.index = NONE;
	channel->frame_position = 0.0f;
	channel->unknown10 = 0;
	channel->unknown11 = 0;
	channel->flags = 0;
	channel->rate = 1.0f;
	channel->unknown14 = 0;
	channel->unknown16 = 0;
	channel->unknown08 = NONE;
	channel->unknown0c = NONE;
	channel->unknown0d = NONE;
	channel->unknown0e = NONE;
}

// @retail 0x114240
void function_114240(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	channel_reset_114240(&control->channel_9c);
	channel_reset_114240(&control->channel_bc);
}

// @retail 0x110fc0
bool function_110fc0(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = false;
	switch (UNIT_ANIMATION_CONTROL(unit)->channel_9c.unknown08)
	{
	case 0x9000008:
	case 0x9000009:
	case 0xa000066:
	case 0xf00067f:
		result = true;
	}
	return result;
}

/* the names whose animations mirror each other */
const long g_468684[4][2] =
{
	{ 0xa000014, 0x9000015 },
	{ 0x9000015, 0xa000014 },
	{ 0x9000016, 0xa000017 },
	{ 0xa000017, 0x9000016 },
};

void function_10f040(long object_index);
void unit_animation_channel_blend_reset(long object_index);
void unit_animation_periodic_layer_reset(long object_index);
long render_model_find_named_entry(long render_model_index, long name);
void function_11b710(long unit_index, long field_7c);
s_animation *function_1daea0(s_graph_tag *graph, c_type_709360 animation_id);

// @retail 0x111590
bool function_111590(long unit_index, long bit)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = true;
	if (state->channels[0].animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(state->channels[0].graph_tag_index);
		s_animation *animation = function_1daea0(graph, state->channels[0].animation_id);
		if (animation && ((1 << bit) & *(word *)((byte *)animation + 0x18)))
			result = false;
	}
	if (control->channel_9c.animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(control->channel_9c.graph_tag_index);
		s_animation *animation = function_1daea0(graph, control->channel_9c.animation_id);
		if (animation && ((1 << bit) & *(word *)((byte *)animation + 0x18)))
			return false;
	}
	return result;
}
void function_ba350(long object_index, real seconds);

struct s_1d9240;
void function_1d9240(s_1d9240 *slot, char flag, real seconds);
bool function_1d9320(s_1d9240 *slot);

void function_1d90e0(long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count);
void bit_vector_fill(dword *vector, long count, byte value);

// score 2 (was 2): only the back edge's two reloads differ (retail reloads the state, then the tag table; ours the
// other way round). The entry's node count and the arms' graph now come from the existing state members (same
// code). The pair's target name is still re-read into its local before the second lookup; round 163's lead below
// replaces that with an inline wrapper (build/r163/113980-wrapper.patch, 2, needs a ruling: a new helper called
// from this function only). The stacked notes below are in the order they were written.
// M3 lane 6 r180 (fast): the state parameter renamed to sort ahead of the table global (`animation_state`,
// `animation`; a test of name order for the reloads) 2 / 2; the graph local declared at the function's top 2; the
// node-count test joined into the entry guard 2; visited, target and marker declared in reverse order 2 (all the
// same code: the back edge still reloads the table first).
// MiniMax b (11-06): 2 with the pair's target name as a two-use local, re-read from the iterator just before the
// second lookup, and the mask test (bit_vector_test) in nested ifs; not kept: the re-read is a no-op that only
// steers registers (without it 49; without the local, or the local only in the test, 42). On that form the
// permuter tried 40 further bodies with no lower score; a graph-index local (2), the mode and weapon reads above
// the graph lookup (98) and the graph lookup above the two arms (143) do not help.
// Earlier 37 (was 37): frame 0x104 agrees. Retail tests the visited bit with a mask and still ORs
// it into memory after computing the word address; with the shift-form test ours gets that update
// but not the test, and with a mask test (the existing bit_vector_test) the update becomes
// load/OR/store and two call setups change registers (42, 545 bytes). The back-edge reloads of
// state and the tag table run in the other order, and the second lookup and 0x1d90e0 argument
// setups use other scratch registers.
// Round 49: bit_vector_test with/without bit_vector_set 42/42; mask test with 1UL, dword, `x = x |`
// or divide/modulo sets 42-47 (screened); the state's existing pairs method for the alternate arm
// much worse; node count tested inline 33 aligned (worse); do/while and while loops 37; the
// iterator self-reference and the count reference removed 37; the existing bit_vector_set 37
// (kept with the removals).
// Earlier (37-191): branch-local graph; saved mode 74; const model; visited base; iterator-result
// scope; unsigned source/target/handles; model member and external model/unit/definition
// references; shared entry count; entry/all graph queries; typed model; source/visited/lookup
// continues; shared lookup count; class value 89; visited extent; target-object and blend-weight
// lifetimes; shared visited-word address 105; unsigned-int words; class/mode iterator noinline;
// marker query/transform noinline and inline; mask-first assignment 42; Boolean lookup results;
// shared node mask 118; shared word index 109; iterator stores before the graph 99; graph_tag_get
// 42; call results > 0 38; iterator a before b 41; arms swapped 40; markers in the loop 41; visited
// declared first 37; shared exit 37; state pair helper 148; state graph queries 37; mode/graph/
// class orders 44-110; shifted word expression 37; clear before object chain 191; entry marker
// workspaces 37; complete workspace boundaries 191; model after clear 191.
// Round 32 (all 545 bytes unless noted): the existing bit_vector_test 42 (its test is retail's
// exactly; the set after 0x1d90e0 then becomes load/OR/store instead of retail's `or [eax], edx`);
// that with a direct `|=` set 42; a written-out mask test with a direct set 42, with
// bit_vector_set 42; the existing graph_tag_get for the three graph reads 37 (539, back-edge
// reload order unchanged); bit_vector_test with the second lookup nested 42; with the set through
// an explicit word pointer 42. A compile-only build gives the opposite set forms, so screen with
// --fast here.
// Complete unvisited decision with shift/mask tests and bool/byte/short/long iterator results
// 55/42/55/42/83/88/81/86; back-edge reload order and later call carriers remain.
// Round 17: our code is 536 bytes plus 3 of fill. A mask-form test (any spelling) computes the
// update's mask first and splits its OR into load/OR/store, as the matched 0x29df30 does after its
// own mask test, so retail's fused `or [word], mask` after a mask test needs another spelling. Tried:
// bit_vector_test 42; with the update as `visited[i >> 5] |= 1 << (i & 31)` 42; the test written as
// `(word & mask) == 0` 42; the second lookup in a nested if 37 (same code); the shared graph/iterator
// setup hoisted with a ternary call 167 (retail duplicates the setup in both arms).
// Round 81: the two markers as one `s_object_marker markers[2]` (they sit 0x70 apart) 37, with
// bit_vector_test 42; the clear through an inline helper taking the vector, shift/mask test 37/42; the
// existing graph_tag_get with bit_vector_test 42. With the mask test our update reuses the test's
// mask-first shape (load/OR/store); 0x2c39f0 (matched) shows retail giving that shape after a mask test
// too, so the update follows the register state rather than its spelling.
// Round 83: bit_vector_test with the set moved ahead of 0x1d90e0 44 (the update is then index-first but
// still load/OR/store); a block-scoped graph pointer per arm, `found` declared before the loop, `return`
// at the walk's end, and a direct `|=` update with the shift test 37 each.
// Round 85: with the mask test, an opaque call taking the marker or the visited vector right after
// 0x1d90e0 gives retail's index-first `or [word], mask` update (diagnostic, 48); one inside 0x1d90e0 or
// 0xb8d30 on its pointer does not (42). Trials: the set ahead of the 0x1d90e0 call 46, a direct `|=` ahead
// of it 46, the iterator pair as named locals 53, only the target name 50, the pair names with the mask
// test 52.
// Round 235: complete/conditional native pair-admission bool/byte, shift/shared mask
// tests 37/42/37/42/37/42/37/42. The mask still splits the update; original admission
// and complete executable body restored.
// Round 115 (all with the mask test, 545 bytes; the set after 0x1d90e0 then computes the mask before the word
// address and splits into load/OR/store): signed visited words 42; target declared before marker 42; model
// as a `long const *` read as model[1] 42; hand mask test with the mask on the left 42, on the right 42.
// Round 25 (fast): bit_vector_test re-measured 42 (aligned 24); with a long node index local used by
// the test, 0x1d90e0 and the set (nested ifs) 128, the same with the shift test 122, with a short
// local 45; the first marker query's result named 42 (same code); iterator a tested before b 46.
// The set still reuses the test's value numbers across 0x1d90e0. Body restored.
// Round 42 (lane 1): retail's fused set after a mask test needs the visited words to be clobberable
// by the calls between the test and the set: with the mask test, the clear through the existing
// bit_vector_fill gives retail's index-first `or [eax], edx` set, but our LTCG keeps that call out of
// line 213 (466 bytes; also with a forceinline declaration 213); with the entry written as
// `state->node_count() != 0` the fill inlines and the set is load/OR/store again 42 (shift test 37,
// identical code); the visited words and both markers as one local aggregate also give the fused set
// but realign the frame 190 (with the inlined fill 190); 0x1d90e0's marker matrix non-const 42.
// Diagnostics: a volatile node-index read in the set 42, an opaque no-argument call before it 47.
// Round 8 (lane 18, fast): with the mask test, a fresh node index read at the set (volatile diagnostic,
// reverted) still gives the mask-first load/OR/store set, so it is not the index's value number;
// mask test with `mask & word` operands 42; mask test with the set as `mask | word` 42, both swapped
// 42; memset through `&visited` 42; first lookup in its own if around the test and second lookup 42;
// the markers as `markers[2]` with the mask test re-measured 42. 0x120220 (in 0x1d90e0's calls) is
// unmatched: a lead if retail's set needs a call that may write the vector.
// Round 44 (lane 1, fast): 0x120220 is at 2 (not the blocker); bit_vector_test re-measured 42; on the shift
// test: the model as `long const *` read as model[1] 37; the entry tests as guard-clause returns 37; the
// render-model argument named before the call 37; `if (graph && graph->node_count != 0)` for the ternary
// 121 (520 bytes); each arm breaking on its own call result (no `found`) 37.
// Round 118 (lane 5, fast with 0x113ba0/0x113c60): the visited words grouped with both markers in one
// local struct (so the markers' escape covers the vector) with the mask test 190 (frame realigned to 8;
// the set is still mask-first load/OR/store, so the vector's escape does not give retail's fused set and
// 0x120220, which can only reach the markers, is a weak lead); a `break` on each arm's iterator call 37
// (same code); the state parameter renamed to sort before the tag table's name 37 (back-edge reloads
// unchanged, so names do not order them); that per-arm break with the mask test 42; the graph and
// iterator setup shared ahead of an if/else call 167.
// Round 44 (lane 10, fast): bit_vector_test with `found` declared before the loop 42; the unvisited
// test repeated after the second lookup (diagnostic) 74; the memset size as `sizeof(dword) * (...)`
// 37, with bit_vector_test 42; visited declared before the markers with bit_vector_test 42.
// Round 140 (lane 4): with the mask test the set repeats the test's own mask-first sequence before its
// load/OR/store, and the 0x1d90e0 setup forms the model value early (retail last, after the pushes).
// Tried: mask test with the set through pointer arithmetic 42; written-out mask test with a direct `|=`
// set 42 (round 32's form again); visited declared before the markers with bit_vector_test 42; the target
// marker declared first 37 (same code); `if (found) { one combined test } else break;` 37 (same code);
// the iterator's weapon class stored before its mode in both arms 44.
// Round 109 (lane 8, fast; aligned = difflib count): bit_vector_test re-measured 42 (aligned 17 against the shift
// test's 21: the test is retail's; left are the second lookup's argument loads (ours loads the target index into
// ECX ahead of the pushes, retail reuses EAX after them), the 0x1d90e0 setup (ours loads the model value before
// the last push, retail after it) and the set's load/OR/store). `byte const *model` read as `long const` 37, with
// bit_vector_test 42; the two markers in one declaration 37, with bit_vector_test 42; with bit_vector_test, the
// clear's byte count written `sizeof(dword) * (...)` 42 (all same code as their bases).
// Lane 18 round 15 (fast with the matched callees and 0x113ba0/0x113c60): the visited words as a 256-bit
// record cleared by its own member (memset inside), with the mask test 42, with the shift test 37; the set
// through the existing 0xbfe20 on `&visited[i >> 5]` with the shift test 37, with the mask test 42 (inlined,
// mask-first load/OR/store again); visited and both markers as one record cleared by its own member
// (diagnostic for lane 1's escaped aggregate) 42: the frame stays 0x104, but the set is load/OR/store.
// Round 68 (lane 9, fast): with the mask test the split set reloads the word as an array element
// (`mov ecx, [esp + eax*4 + 0x14]` beside `lea eax, [same]`), i.e. it reuses the test's values. Any opaque
// call (through a volatile function-pointer local; diagnostic, reverted) between the test and the set, taking the marker, a const pointer to
// the target or nothing at all, gives retail's fused index-first set (diagnostics 70-78, call included);
// the markers as `markers[2]` with the mask test still split (42). So our LTCG knows the second 0xb8d30
// call and 0x1d90e0 leave the marker alone, and retail's compiler did not; retail's fresh reloads of
// iterator->b after the first query and of the tag table at the back edge fit the same reading. Every
// callee under both calls matches (0x120220 at 2), none is __asm except 0x142a60 (which only sees the
// target), and retail's call graph has no cycle through here. Trials: `found` as a byte 37; the marker
// declared before the definition and visited before the target 37; both with the mask test 42; the
// markers scoped to the iterator-pair block with the mask test 42, with the shift test 37; a 600 s
// permuter run, best 36 (a short render-model read, a byte `found` and declaration moves; not kept).
// Round 127 (lane 5, fast with 0x113ba0/0x113c60): bit_vector_test re-measured 42; the render-model
// index named before the 0x1d90e0 call 37 (same code); both markers declared in the pair block 37 (same
// code), with bit_vector_test 42; the unit lookup folded into the definition read 37 (same code).
// Round 48 (lane 10, fast): the alternate arm as the existing `state->pairs_iterate(iterator)` 148 (kept out
// of line; with a forceinline declaration, diagnostic only, 37 with identical code, so the arms are already
// its inlined shape); `return` for the loop's break 37 and a do/while on `found` 37 (both identical code);
// the clear through the existing bit_vector_fill re-measured with the shift/mask test 216/213 (still out of
// line). With the mask test the set loads the word through the folded address and stores through a
// separate `lea`, so the load is not fused with the store.
// Round 115 (lane 7, fast): the node index named once after the second lookup for 0x1d90e0 and the set 44
// (LTCG keeps it in ESI across the call; retail reloads the field), with the mask test 40 (542 bytes; the set
// stays mask-first load/OR/store, so its shape follows the test's form, not the index's value number); the
// model looked up at the 0x1d90e0 call 122, with the mask test 132; each arm's iterator stores first and the
// graph looked up in the iterator call's argument 110.
// Round 52: retail's inline clear is exactly the body of the existing bit_vector_fill (0x12afc0, out of line
// in retail too), so retail likely called it here and LTCG inlined it, which also escapes the visited words
// (lane 1's cause for retail's fused set). Our LTCG keeps it out of line: with bit_vector_test 213 (fast and
// plain), with an `inline` declaration and the shift test 216, `#pragma inline_depth(255)` diagnostic 213.
// Lead: BLOCKED-BY 0x12afc0 (its file was held this round; try `inline` on its definition, checking 0x1253d0).
// Also `while (true)` 37, explicit `!= 0` pair tests 37, weight against the zero global g_45dbd8 37.
// Round 45 (lane 14, fast): the split set needs both the mask test and the variable-size memset: with the mask
// test, a constant-size memset 164 or no clear 228 (diagnostics) give retail's fused set, while a set on another
// index (target's, diagnostic 46), the second lookup writing the first marker 45 and an out-of-line call on the
// visited words before the set 60 or after the clear 104 keep it split (so it is not value reuse or escape). Shift
// test spellings: `(word & mask) >> shift` 59, `(... & 1) == 0` 37, signed visited words 37, a bool cast 37 (no form
// gives the mask test); the clear's size as `<< 2` 155, with the mask test 145 (stosd only, set still split).
// With the mask test the size taken from the node-count parameter 140 or the graph's count 141 (diagnostics)
// still splits the set: any variable-size memset of the visited words does.
// Round 201 (fast): the clear through bit_vector_fill with a __forceinline declaration here 216 (463 bytes:
// still called out of line), with `inline` on its definition instead (diagnostic, plain check too) 216,
// 0x1253d0 unchanged at 3; each arm's iterator stores before its graph lookup 110 (523 bytes); `found`
// declared before the loop 37 (same code); the mask test written out with bit_vector_set 42 (545 bytes).
// Round 209 (m3 lane 3, fast; masked = difflib count with branch targets masked, baseline 25): with the
// mask test (bit_vector_test, 42, masked 19) everything matches retail except the back-edge reload order
// and the second lookup, where ours loads target_index into ECX ahead of the pushes (retail: EAX after
// them); that one register choice also shifts the 0x1d90e0 setup's scratch registers and gives the
// mask-first load/OR/store set. Lead: the mask test with the pair's target name as a two-use local
// (`long target_name = iterator->b;` for the pair test and the second lookup) 49 at 539 bytes, masked 12:
// the set is then retail's fused `or [eax], edx` and the 0x1d90e0 setup is retail's exactly; left are
// the name held in ESI across the first lookup (retail reads it into EAX for the test and re-reads
// [ebp + 4] before the second lookup, one instruction more) and the back-edge reload order. Tried: the
// existing bit_vector_fill with a prototype identical to its definition 213 (still out of line, 466 B); a
// forceinline copy of it (diagnostic) 42, so an inlined fill does not give the fused set (the 0x12afc0
// lead is closed); with the mask test a byte `found` 42, each arm breaking on its own call 42, the source
// name as a two-use local 48 (both names 51); unused initialised locals at four positions (probes) 42.
// MiniMax C (11-05, held at m3 review): the mask test (the existing bit_vector_test) with the pair's target
// name as a two-use local gives 49 at 539 bytes, retail's length, with retail's fused `or [eax], edx` set and
// its 0x1d90e0 setup; with the second lookup in its own nested if that first re-reads the target name into
// that local (target_name = iterator->b, the same value) 2 at 539 bytes, only the back edge differing
// (retail reloads the state before the tag table); iterator->b passed directly there 46. The same-value
// re-read is a form picked by score, kept only with a byte match: build/held/mmc-1106-113980-reread-local.patch.
// MiniMax A (11-04, run 45): no new form, no lower score (37); a mask test in either signedness still splits the
// visited update (42) and the 0x1d90e0 arguments through locals are the same code (37).
// MiniMax A (11-04, run 41): no new form, no lower score (37); the mask form for the visited-bit test (the
// existing bit_vector_test, and the same set written out inline) matches retail's test but turns the following
// update into load/OR/store and shifts two call setups (42).
// Round 93 (m3 lane 9, fast, all on the held re-read form, 539 bytes): the existing graph_tag_get at the three
// graph reads 2; `found` before the loop 2; `while (true)` 2; markers swapped 2; visited first 2; arms swapped
// 5; the target name declared then assigned 2; guard-clause return 2; direct `|=` set 2; a 37-form screen of
// render-model index named, per-arm graph local, named word count, `found` outside, unit lookup folded into
// the definition read, markers in the pair block and the target name at loop scope (7 singles, 30 mixes) all
// 2; the second lookup with `iterator->b` direct, with or without the test local, 42/42. Diagnostics: the tag
// table as a named local at all five reads gives retail's back-edge order (state first) but spills it to a
// frame slot (80, frame 0x108); state copied into a local 135, an opaque call in the loop 21/82, either or
// both 0xb8d30 calls removed, and 0x142a60 non-naked: order unchanged. In our image the reversed pair (global
// before stack) occurs only here and in 0x14b6a0; retail never has it.
// Round 69 (m3 lane 13, fast, all on the held re-read form at 2): the function moved ahead of every tag-table use in
// the file (diagnostic for the table global's symbol order) 2; the entry graph through graph_tag_get 2; both arms'
// graphs through it 2; a block-scoped graph local per arm 2, with graph_tag_get 2; `found` declared before the loop 2;
// the unit lookup folded into the definition read 2; entry and arm graph_tag_get together 2; a tag-table local at the
// loop top for the two arms' lookups 2; the same local at the walk's entry 147 (frame 0x108); the source name as a
// two-use local 11; a do/while on `found` with the pair block under `if (found)` 2. Every callee under the loop's calls
// is matched C (0x142a60 under 0x1d90e0 is naked asm in our source); the re-read and the back-edge order
// both look like retail's compiler assuming the calls may write the iterator and the table, which our LTCG rules out.
// MiniMax C (11-09): 2 (was 2): only the back edge's two reloads still differ (retail
// reloads the state before the tag table). The state's register copy would have to come before
// the table's load in the entry schedule; reading the graph index into a local ahead of the
// table lookup leaves the order as it is (2), and moving the loop's statements ahead of the
// stores breaks the body (107).
// MiniMax C (11-09): 2 (was 37): the visited-bit test is retail's mask test (the existing
// bit_vector_test) in its own nested if, and the pair's target name is a two-use local that is
// re-read from the iterator just before the second lookup; the visited word's fused OR and both
// lookup setups now match retail; only the back edge's reload order differs (retail reloads the
// state before the tag table).
// Round 163 (m3 lane 5, fast, plain for the kept form): pair names read from the iterator at each use with the
// nested tests and no local 42 (545 bytes: the second lookup loads the target object into ECX ahead of the pushes);
// both lookups through the inline wrapper object_marker_get_first (the query with count 1 and no flag) with the
// names read at each use 2 (539 bytes), so the same-value re-read is gone; on it the three inner tests joined with
// `&&` 2 and all seven in one condition 2 (same code: the mask test needs no nested if of its own); the entry's node
// count through the existing `state->node_count() != 0` 2 (same code: inlined at the test, called for the clear,
// as retail); the arms' graph through the existing `state->graph_get()` 2 (same code), arm-scoped graph locals 2;
// the two member calls alone on the re-read body 2 (fast and plain, 0x113ba0, 0x113c60, 0x1cbe90, 0x1cbce0 MATCH):
// kept, the wrapper form is not (a full check of it: 11833 matched, nothing lost);
// do/while (true) 2; an inline iteration-step function under `if (!step) break;` or `while (step)` 190 (495 bytes:
// kept out of line, called at the top and bottom of the rotated loop), forced inline (diagnostic) 2 with the for
// loop's code; the step written in a for loop's initialiser and increment (diagnostic, forced inline) 218 (602
// bytes: the two copies do not merge); the iterator setup shared ahead of `if (alternate)` 164 (499 bytes).
// Diagnostics for the pair: a neutral `if` with a body right after the break test leaves it (101, own lines); the
// same `if` at the loop's end moves both reloads into its head block in retail's order (122), so the order is not
// a fixed rank of the two values. Retail's order is the order the loop head uses them. A 600 s permuter run on the
// new form: 63 tries, best 2 (its baseline build took 1024 s).
// Round 114 (m3 lane 9, fast = plain 2): the unit and definition lookups folded into the model read 2 (same code); re-measured on this
// base, the target marker declared first 2 and the visited words declared before the markers 2 (same code). In 0x263210 the same kind of
// difference (a preheader reload pair in the other order) went away when a local copy of a pool global with a re-read after a call was
// replaced by the global read at each use; here the matching change, `iterator->b` read at each use with no re-read, is listed at 42/46.
// Levers left outside this body: 0xb8d30's side-effect summary (its file, src/unknown_0b8ca0.cpp, was another lane's this round).
// Round 113 (m3 lane 16, fast): `found == false` 2; each arm breaking on its own call with no `found` 2; the visited words as
// long 2; the graph local declared in the loop body 2; the render model read as `((long const *)model)[1]` 2 (all the same
// code: our back edge still reloads the table before the state). Every callee under the loop (0xb8d30, 0x1dcfa0, 0x1dcf20,
// 0x1d90e0 and theirs) is matched, so the summaries that order the reloads cannot be changed without touching matched code.
// Also: `alternate` copied into a bool local for the loop's test 2; each arm's graph lookup and iterator stores in a
// forceinline helper returning the graph, called inside each arm's call 2.
// Round 80 (m3 lane 15, fast with 0x113ba0, 0x113c60, 0x1cbe90, 0x1cbce0; still only the back edge's pair): both
// pair-iterator functions (0x1dcf20, 0x1dcfa0) declared (iterator, graph), changed at the definitions, declarations and
// all three calls 2 (same code, both still match; restored); a block-scope extern redeclaration of the tag table in
// the body 2 (same code); the graph lookup once ahead of `if (alternate)` with the stores still in each arm 143 (517
// bytes); the graph looked up in each iterator call's argument 107 (526 bytes). Diagnostics for the pair's order (each adds code, measured for the order only): one more use
// of the tag table right after the break test, where EBX no longer holds it (a second load of it into EDX), gives
// retail's order (state first); the same extra use at the loop's top, or at the end of the innermost block, one more
// use of the state at the loop's top, after the calls or before the loop, one fewer table use before the loop, another
// global read after the calls, the arms' iterator stores ahead of the graph lookup, the graph accessor 700 lines
// further down its header, and the file of 0x142a60 built without link-time code generation (one compiler-setting
// diagnostic, restored at once; 0xb8d30 then differs) all leave ours (table first). So the order is neither the
// position of the last use, nor the use counts, nor a callee's side-effect summary: it flips only when the table also
// has to be loaded a second time inside the loop on the every-pass path.
// M3 lane 2 r86 (fast with 0x113ba0, 0x113c60): each failed pair test, lookup and visited test as a `continue` guard 2
// (same code); the unit, definition and model lookups moved to the 0x1d90e0 call inside the loop 191 (577 bytes: not
// hoisted back out); the three entry tests as nested ifs 2; the pair-name tests split into two nested ifs 2. A 600 s
// fast annealing permuter run (seed 86, 63 tries) found none below 2.
// Round 129 (m3 lane 12, fast), at 2: `graph` declared inside the node-count block 2; the two markers in one
// declaration 2; the weight test as `0.0f < weight` 2; the clear's word count named 2; the arms' graph through
// TAG_BYTES(state->graph_tag_index) 2 (all the same code). Retail's back-edge table load reads as a real in-loop load
// (the table global treated as possibly written by a loop callee, as the iterator re-read after 0xb8d30 also shows),
// where ours reloads a hoisted invariant: the lever is still the callees' side-effect summaries.
// Round 169 (m3 lane 7, fast): the state's +0x70 and +0x74 reads named at the loop top for both arms 98; only the +0x70
// read named 41 (545 B); the two markers as one two-element array 2 (same code); `found` as a long 81 (546 B); the target
// name declared bare at the loop top 2 (same code). Probe stores of 0, 1, -1, 2, 4 through the nodes pointer (diagnostic,
// reverted) leave the table first; no loop callee is opaque (all matched C or the naked 0x142a60).
// M3 lane 14 r105 (fast, all the same code at 2): the state read once per pass through a const pointer to the
// parameter 2; the loop under a redundant `if (target_index != NONE)`, `if (object_index != NONE)` or `if (weight >
// 0.0f)` 2/2/2, under a repeated node-count test 96; `s_animation_state &animation = *state;` in the loop body or
// ahead of the loop for the arms' reads 2/2; `s_graph_pair_iterator &pair = *iterator;` for the pair reads 2. Retail's
// 0xb8ca0 (reached through the first query) passes 0x10cf50's argument in ECX, so it is link-time compiled too.
// M3 lane 8 r240 (fast screen with 0x113ba0, 0x113c60, which stay matched), at 2. Reading: the back edge's two reloads have
// equal scheduler height (a forced-ranking search that raises either one matches), so they come out in code-generation order: the
// table's register candidate before the state's split piece, whose number comes from the free list after the pieces of
// the NONE and 0xffff constants and so lands above the table's. Forms (all the same code): `found` declared once beside
// the markers; the break braced; `graph` in the loop body (re-measured); the visited words ahead of the markers; the model
// lookup after the markers and the visited words.
// M3 lane 3 r313 (fast, plain for the kept call; control 2): the clear through the existing bit_vector_fill (the memset
// here was its body written out) 2, same code in the fast and plain checks: kept. Reading of the back edge: its two
// reloads come out in piece-number order; the table is a temporary numbered 25, and the state's piece, made when the
// iterator takes EBP, takes the free number 26 because the NONE and 0xffff constants' pieces are made first in that split
// and take the free numbers 10 and 3. One piece fewer ahead of it, or one more number freed by the first split (it frees
// the alternate flag's and a constant's), would number the state's piece below the table's (retail's order). Forms: both
// arms' graphs passed in the calls 107 (526 B, listed); the plain truth tests as `!= 0` 2; the definition read through the
// typed object definition header 2; the memset size as `sizeof(dword) * words` 2; the markers and visited words declared
// in reverse 2. Diagnostics (semantics changed, reverted): the entry's target NONE test dropped 151 (no back-edge block);
// the loop's target-name NONE test dropped 76 (the pair stays table first).
// M3 lane 14 r162 (fast with 0x113ba0, 0x113c60, which stay matched), at 2, all the same code: both markers and the
// visited words declared at the function's top 2; the node-count test joined to the entry condition as a fourth term 2;
// the target name declared bare beside the visited words and assigned in the loop 2; `graph` declared at the function's
// top 2; `bool found = false;` declared once ahead of the loop 2.
// M3 lane 15 r158 (fast with 0x113ba0, 0x113c60, 0x1cbce0, all MATCH): the alternate arm as the existing
// `state->pairs_iterate(iterator)` 2 (identical code: it now inlines, where round 48 measured 148 out of line), kept,
// since it replaces a copy of that member's body. On it: each arm breaking on its own result with no `found` 2; the
// graph local declared in the other arm only 2; both together 2 (same code each); the entry's node count named once
// for the test and the clear 146 (the count is then called at the top). Allocator view: the table is temporary #24
// (was #25 with the hand-copied arm) and the state's back-edge piece takes the fresh number 26 after the NONE and
// 0xffff constant pieces take the two freed numbers, so the reload order is unchanged.
// M3 lane 8 r252 (fast with 0x113ba0, 0x113c60, which stay matched; control 2), all the same code: `if
// (state->node_count())`; the pair-name tests as two nested ifs; `graph` declared in the loop body; the visited test as
// `== false`; the visited set with `1` for `true`. Allocator view re-read: the NONE constant (live from the entry tests
// to the pair tests) and the 0xffff mask (live from the entry lookups to the arms' graph lookups) are split ahead of the
// state and take the two freed numbers 10 and 3, so the state's piece is 26, above the table's temporary 24.
// M3 lane 5 r262 (h2m fast with 0x113ba0, 0x113c60, which stay matched; control 2). Reading: the back edge's two reloads
// tie on scheduler height (a forced-ranking search matches with either height moved by one), so they go out in piece
// order. Freed numbers are reused last-freed first: at the second split the free list holds 26, 3 and 10 (10 and 3
// freed by the first split, which takes the alternate flag and the zero constant, neither having a register left
// across the fill), the NONE and 0xffff constants take 10 and 3 and the state's piece 26. A third number freed by the
// first split would leave the state 3. Forms: the second lookup's name in its own `long const` (no reassignment) 2;
// the alternate flag copied into a `bool const` in the loop, ahead of the fill or at the top 2 / 2 / 2 (all the same
// code: the copy is coalesced); the marker's node index named once for the test, the call and the set 43; the unit,
// definition and model lookups after the fill 189 (498 B). All restored.
// M3 lane 1 r186 (h2m fast with 0x113ba0, 0x113c60, which stay matched; control 2), aimed at the constant candidates
// that take the freed numbers ahead of the state's back-edge piece: the pair-name tests against an unsigned
// 0xffffffff 2; the entry's index tests against it 2 (both the same code: the constant is one candidate whatever its
// type); the three entry lookups indexed through a 16-bit cast instead of the 0xffff mask 158 (519 B: 16-bit loads),
// the model lookup alone 139 (519 B); the pair-name test through a file-local inline predicate for both names 2; the
// fill value written `false` 2; the object index copied into a local for the unit lookup and the first query 2 (all
// the same code); the render-model index read once ahead of the loop instead of the model pointer 67.
// M3 lane 2 r170 (fast screen with 0x113ba0 and 0x113c60, which stay matched; control 2): the loop's arms swapped under
// `if (!alternate)` 5 (the branch sense flips; the back edge still reloads the table first); `found` initialised false
// in the loop 2; both markers declared inside the pair-name test's block 2; the target marker declared inside the
// visited test 2; the entry tests as an early `return` ahead of the body 2 (the 2s the same code). Body unchanged.
// M3 lane 1 r188 (fast screen with 0x113ba0, 0x113c60, which stay matched; control 2). The second lookup's name as a
// 64-bit read of the iterator's b field truncated back to long (the form that matched 0xbd090's lookup index): with
// the tests reading the field and no local 42 (545 B), with the test local kept 42 (the read joins the tested value
// and is held across the first query, as the plain direct read is), as the re-read's right side 2, as the test
// local's initialiser 2 (both the same code); the first query's source name as such a read of the a field 6.
// Allocator view re-read: the iterator's pick of EBP splits the NONE constant, the state and the object index in
// that order; the NONE piece takes the one low free number (10, the alternate flag's) and the state's piece the
// unused 26, above the table's 24. The state's piece would need that low number: one piece fewer ahead of it (no
// NONE piece for the entry tests) or a second low number freed together with the alternate flag's.
// M3 lane 4 r281 (fast screen with 0x113ba0, 0x113c60, 0x1dcf20, 0x1dcfa0 and 0x1dd560; control 2). Cause found. The
// state's back-edge reload is a piece the allocator makes when the iterator takes EBP, but the tag table's reload is
// already in the optimizer's code before allocation (in the first cost pass the table is referenced in the back-edge
// block, the only candidate there): our compiler loads the table again inside the loop because a call in the loop may
// write it. Both pair iterators call the sorted-array search 0x1dd560, whose file carries /GL-, and a callee outside
// link-time code generation may write any global as far as its callers know. Retail's order (state, then table) is
// what two allocator-made reloads give. HELD LEAD (held as a patch; this function's body does not change): /GL-
// dropped from src/sorted_array.cpp with the search's result in a local of its own (the search then still takes its
// three arguments on the stack and matches at 99 bytes; with the parameter reused as the result it is 5 there, the
// null store taking an immediate) gives MATCH here in the fast, plain and full checks, 0x1dcf20, 0x1dcfa0 and
// 0x1dd560 MATCH, and 0x1db170 and 0x1dbc80 812 -> 354 each; the full check then loses the layout flipper 0x24cf66
// (2: its two tied loads swap; its call tree does not reach the search) and 0x41640 (4), so main's code is back.
// Other forms: the non-alternate arm through a file-local inline step mirroring pairs_iterate 2 (same code, same
// candidate numbers); with /GL- dropped and the search's body as it is: this function MATCH, 0x1dd560 5; the lower
// bound declared ahead of the parameter's null store: 0x1dd560 MATCH; the null store after all three locals 41
// (100 B), after the upper and the lower bound 42.
// @retail 0x113980
void __stdcall function_113980(long object_index, long target_index, bool alternate, real weight,
	s_animation_state *state, s_graph_pair_iterator *iterator, long node_count, transform4x3f *nodes)
{
	if (object_index != NONE && target_index != NONE && weight > 0.0f)
	{
		s_graph_tag *graph;
		if (state->node_count() != 0)
		{
			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(object_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			byte *model = TAG_BYTES(definition->model_tag_index);
			s_object_marker marker;
			s_object_marker target;
			dword visited[8];
			bit_vector_fill(visited, state->node_count(), 0);
			for (;;)
			{
				bool found;
				if (alternate)
					found = state->pairs_iterate(iterator);
				else
				{
					graph = state->graph_get();
					iterator->mode = state->unknown70;
					iterator->weapon_class = state->unknown74;
					found = function_1dcf20(graph, iterator);
				}
				if (!found)
					break;
				long target_name = iterator->b;
				if (target_name != NONE && target_name && iterator->a != NONE && iterator->a)
				{
					if (function_b8d30(object_index, iterator->a, &marker, 1, false))
					{
						if (!bit_vector_test(visited, marker.node_index))
						{
							target_name = iterator->b;
							if (function_b8d30(target_index, target_name, &target, 1, false))
							{
								function_1d90e0(*(long *)(model + 4), marker.node_index, nodes, &marker.node_matrix,
									&target.matrix, weight, node_count);
								bit_vector_set(visited, marker.node_index, true);
							}
						}
					}
				}
			}
		}
	}
}
bool unit_animation_state_finished(s_animation_state *state);
bool function_10f630(long object_index, long *first, long *second);
long function_10f720(long object_index, bool first);

// @retail 0x113e40
bool function_113e40(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	return state && state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && !(state->flags & 1) && !unit_animation_state_finished(state);
}

// @retail 0x114040
bool function_114040(long unit_index, long name)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = false;
	if (control->channel_9c.unknown08 == name)
		result = true;
	else if (control->channel_bc.unknown08 == name)
		result = true;
	else
	{
		long second, first;
		if (function_10f630(unit_index, &first, &second))
		{
			if (second == name)
				result = true;
		}
	}
	return result;
}

// @retail 0x1143d0
bool function_1143d0(long unit_index)
{
	bool result = true;
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		s_animation_state *state = UNIT_ANIMATION_STATE(unit);
		long name = state->unknown7c;
		if (state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
			!(state->channels[0].unknown11 & 0xa))
		{
			if (name == 0x700005c)
			{
				if (function_10f720(unit_index, true) != 2)
					result = false;
			}
			else if (name == 0x700005d)
			{
				if (function_10f720(unit_index, true) != 1)
					result = false;
			}
		}
	}
	return result;
}

// @retail 0x113910
bool function_113910(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = function_1d9320((s_1d9240 *)&control->slots[0]);
	result |= function_1d9320((s_1d9240 *)&control->slots[1]);
	result |= function_1d9320((s_1d9240 *)&control->slots[2]);
	result |= function_1d9320((s_1d9240 *)&control->slots[3]);
	result |= function_1d9320((s_1d9240 *)&control->slots[4]);
	return result;
}

// @retail 0x113d20
void function_113d20(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		function_1d9240((s_1d9240 *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], false, seconds);
	}
}

// @retail 0x113d60
void function_113d60(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		function_1d9240((s_1d9240 *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], true, seconds);
	}
}

/* whether the slot is counting, up (bit 0 of its flags) or down; bit 1 is set
   once it has finished */
PRIVATE __forceinline bool animation_slot_running(s_unit_animation_slot const *slot, bool up)
{
	return slot->unknown1 && (slot->unknown3 & 1) == up;
}

// @retail 0x113da0
long function_113da0(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (!control->slots[2].unknown1 ||
		(animation_slot_running(&control->slots[2], false) && (control->slots[2].unknown3 & 2)))
		return 1;
	return 0;
}

// @retail 0x113df0
long function_113df0(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (animation_slot_running(&control->slots[2], true) && (control->slots[2].unknown3 & 2))
		return 1;
	return 0;
}

static __forceinline long mirrored_name_get(long name)
{
	for (long i = 0; i < 4; i++)
	{
		if (name == g_468684[i][0])
			return g_468684[i][1];
	}
	return NONE;
}

static inline bool name_is_mirrored(long name)
{
	return name == 0xa000014 || name == 0x9000015 || name == 0x9000016 || name == 0xa000017;
}

static inline void quad_clear(long *quad)
{
	quad[0] = 0;
	quad[1] = 0;
	quad[2] = 0;
	quad[3] = 0;
}

static inline bool channel_refresh_if_valid(s_animation_state *state, c_animation_channel *channel, long weapon_class,
	long weapon_type)
{
	bool result = false;

	if (state->graph_tag_index != NONE)
		result = state->channel_refresh(channel, weapon_class, weapon_type);
	return result;
}

static inline void slot_reset(s_unit_animation_slot *slot, byte value)
{
	slot->unknown0 = 0;
	slot->unknown1 = 0;
	slot->unknown2 = value;
	slot->unknown3 = 0;
}

PRIVATE __forceinline void function_113871(s_unit_animation_slot *arg_0)
{
	arg_0->unknown1 = 0;
	arg_0->unknown0 = 0;
	arg_0->unknown3 = 0;
}

// @retail 0x113870
void function_113870(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	function_113871(&control->slots[0]);
	function_113871(&control->slots[1]);
	function_113871(&control->slots[2]);
	function_113871(&control->slots[3]);
	function_113871(&control->slots[4]);
	control->slots[0].unknown2 = 1;
	control->slots[1].unknown2 = 1;
	control->slots[2].unknown2 = 2;
	control->slots[3].unknown2 = 1;
	control->slots[4].unknown2 = 1;
}


#include "channel_start_out_of_line.h"

// @retail 0x114330
void function_114330(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long weapon[2] = { state->unknown74, state->unknown78 };

	if (state->graph_tag_index != NONE)
	{
		c_type_709360 animation_id = GRAPH_GET(state->graph_tag_index)->overlay_get(state->unknown70, weapon[0],
			weapon[1], 0x10000551, NULL, NULL, NULL);

		if (animation_id.index != NONE &&
			channel_start_out_of_line(state, &control->channel_dc, animation_id, 0x10000551, NONE, NONE, 1, 0x803f))
		{
			control->flag7 = false;
		}
	}
}

// @retail 0x113410
void function_113410(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	if (state)
	{
		long first_set = NONE;
		long second_set = NONE;
		long weapon_class = state->unknown74;
		long weapon_type = state->unknown78;
		long other_weapon_type = control->weapon_type;

		switch (state->unknown7c)
		{
		case 0x400000c:
		case 0x700005c:
		case 0x700005d:
		case 0x800001e:
		case 0x900000e:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xb000059:
		case 0xb00005a:
		case 0xc000058:
		case 0xc00005b:
			first_set = 0xc000026;
			second_set = 0xe000028;
			break;
		case 0x400004a:
		case 0x5000049:
			if (unit->parent_index == NONE)
			{
				first_set = 0xc000026;
				second_set = 0xe000028;
			}
			break;
		case 0x9000015:
		case 0x9000016:
		case 0xa000014:
		case 0xa000017:
		case 0xa000019:
		case 0xa00001a:
		case 0xa00002d:
		case 0xb000018:
		case 0xb00001b:
		case 0xb00002e:
		case 0xc000033:
		case 0xc000034:
		case 0xd000032:
		case 0xd000035:
			first_set = 0xb000027;
			second_set = 0xd000029;
			break;
		}

		control->animation_fc = state->overlay_or_animation_get(weapon_class, first_set, weapon_type);
		control->animation_100 = state->overlay_or_animation_get(weapon_class, second_set, weapon_type);
		control->animation_114 = state->overlay_or_animation_get(weapon_class, 0x400004b, weapon_type);
		if (weapon_class == 0x400054b)
		{
			control->animation_104 = state->overlay_or_animation_get(weapon_class, 0xb00054a, weapon_type);
			control->animation_108 = state->overlay_or_animation_get(weapon_class, 0xb00054a,
				other_weapon_type);
			control->animation_10c = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
			control->animation_110 = state->overlay_or_animation_get(weapon_class, 0x400060b,
				other_weapon_type);
		}
		else
		{
			control->animation_104.graph_index = NONE;
			control->animation_104.index = NONE;
			control->animation_108.graph_index = NONE;
			control->animation_108.index = NONE;
			control->animation_10c = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
			control->animation_110 = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
		}
		function_114330(unit_index);

		bool any_overlay = false;
		for (long i = 0; i < 3; i++)
		{
			control->overlays[i] = state->overlay_kind_get(i);
			if (control->overlays[i].index != NONE)
				any_overlay = true;
		}
		if (any_overlay)
			control->overlay = true;
		else
			control->overlay = false;
	}
}

// @retail 0x113740
void function_113740(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	state->channel_refresh(&control->channel_9c, 0x7000101, 0x7000101);
	state->channel_refresh(&control->channel_dc, 0x7000101, 0x7000101);
	state->channel_refresh(&control->channel_bc, 0x400054b, control->weapon_type);
}

// @retail 0x1137b0
real function_1137b0(bool other, real minimum, bool changed, long set, long current_set)
{
	real result = 0.267f;

	if (set == 0x9000020 || set == 0x900001f || set == 0x90006b2)
		result = 0.1335f;
	if (changed || other)
		result = 0.267f;
	if (current_set == 0x400000c)
	{
		if (name_is_mirrored(set))
			result = 0.267f;
	}
	else if (name_is_mirrored(current_set) && (name_is_mirrored(set) || set == 0x400000c))
	{
		result = 0.267f;
	}
	return result > minimum ? result : minimum;
}

// @retail 0x10f260
void __stdcall function_10f260(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);

	function_10f040(unit_index);
	control->unknown28 = NONE;
	control->flags = 0;
	memset(control->unknown04, 0, sizeof(control->unknown04));
	memset(control->unknown14, 0, sizeof(control->unknown14));
	control->unknown02 = 0;
	control->unknown03 = 0;

	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	control->marker_7c = (short)render_model_find_named_entry(definition->model_tag_index, 0x80001a2);
	control->marker_7e = (short)render_model_find_named_entry(definition->model_tag_index, 0x90001a3);

	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state)
	{
		state->unknown74 = NONE;
		state->unknown78 = NONE;
	}
	unit_animation_channel_blend_reset(unit_index);
	unit_animation_periodic_layer_reset(unit_index);
	function_113870(unit_index);
	control->weapon_class = NONE;
	control->weapon_type = NONE;
}

// @retail 0x10f1e0
void function_10f1e0(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	long graph_tag_index = ((s_unit_animation_model *)TAG_BYTES(definition->model_tag_index))->graph_tag_index;

	UNIT_ANIMATION_CONTROL(unit)->unknown03 = 0;
	if (state->graph_tag_index != graph_tag_index)
	{
		state->initialize(graph_tag_index, definition->model_tag_index, true);
		state->unknown74 = NONE;
		state->unknown78 = NONE;
		function_10f260(unit_index);
	}
}

// @retail 0x10f430
bool __stdcall function_10f430(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend,
	bool force, long flags)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long current_set = state->unknown7c;
	long old_mode = state->unknown70;
	bool result;

	if (current_set != NONE)
	{
		if (current_set == set || set == 0x7000101)
			flags |= 0x20;
		else if (current_set == mirrored_name_get(set))
			flags |= 0x40;
	}
	if (unit->field_13c != NONE && !g_5107f8)
		flags |= 0x200;
	if (mode == 0x7000101 && set == 0x7000101)
		result = true;
	else
		result = state->animation_set(mode, weapon_class, weapon_type, set, flags, 0x3f);
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != 0x7000101 || force;
		bool set_changed = current_set != set && set != 0x7000101 || force;

		if (mode_changed)
		{
			function_113740(unit_index);
			if (state->overlay_exists())
				control->overlay = true;
			else
				control->overlay = false;
		}
		if (mode_changed || set_changed)
		{
			real seconds = function_1137b0(false, blend, mode_changed, set, current_set);

			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> 4) & 1))
				function_ba350(unit_index, seconds);
			function_113410(unit_index);
		}
	}
	return result;
}

// @retail 0x1140b0
bool function_1140b0(long unit_index, long name)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = false;
	if (control->channel_9c.unknown08 == name)
	{
		control->channel_9c.clear();
		function_ba350(unit_index, 0.267f);
		result = true;
	}
	else if (control->channel_bc.unknown08 == name)
	{
		control->channel_bc.clear();
		function_ba350(unit_index, 0.267f);
		result = true;
	}
	else
	{
		long first, second;
		if (function_10f630(unit_index, &first, &second) && second == name)
		{
			function_10f430(unit_index, 0x7000101, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 0);
			result = true;
		}
	}
	return result;
}

/* kept out of line: retail calls it from every caller */
__declspec(noinline) bool __stdcall function_113e90(long unit_index, long name, real blend, c_animation_channel **output, long mode);

// @retail 0x113e90
bool __stdcall function_113e90(long unit_index, long name, real blend, c_animation_channel **output, long mode)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_channel *channel = mode == 3 ? &control->channel_bc : &control->channel_9c;
	long weapon_type;
	long weapon_class = 0x7000101;
	weapon_type = 0x7000101;
	if (mode == 1 || mode == 3)
	{
		weapon_class = 0x400054b;
		weapon_type = control->weapon_type;
	}
	else if (mode == 2 && state->unknown74 == 0x400054b)
	{
		weapon_class = control->weapon_class;
		weapon_type = 0x7000101;
	}
	bool can_blend = true;
	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(channel->graph_tag_index);
		s_animation *animation = function_1daea0(graph, channel->animation_id);
		can_blend = !TEST_FIELD_BIT(animation->flag1);
	}
	if (state->overlay_play(channel, 0x803f, name, weapon_class, weapon_type))
	{
		if (blend > 0.0f && can_blend && channel->is_unflagged0())
			function_ba350(unit_index, blend);
		if (output)
			*output = channel;
		return true;
	}
	long first, second;
	if (function_10f630(unit_index, &first, &second) && second == name)
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[0];
		return true;
	}
	if (function_10f430(unit_index, 0x7000101, 0x7000101, 0x7000101, name, blend, false, 0))
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[0];
		return true;
	}
	return false;
}



// @retail 0x10f5c0
bool function_10f5c0(long unit_index, real blend, long flags, long mode, long set)
{
	return function_10f430(unit_index, mode, 0x7000101, 0x7000101, set, blend, false, flags);
}

// @retail 0x10fd40
bool function_10fd40(long unit_index, long weapon_type, long weapon_class, bool flag)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long old_weapon_class = state->unknown74;
	long old_weapon_type = state->unknown78;
	bool take_other = !flag && weapon_type != 0x7000001;
	bool drop_other = !flag && weapon_type == 0x7000001;

	if (TEST_FIELD_BIT(unit->animation_frozen))
		return true;

	long type = weapon_type;
	if (take_other)
	{
		weapon_class = 0x400054b;
		type = 0x7000101;
	}
	else if (drop_other)
	{
		weapon_class = control->weapon_class;
		type = 0x7000101;
	}

	bool result = state->animation_set(0x7000101, weapon_class, type, 0x7000101, 0x26, 0x3f);
	if (result)
	{
		bool class_changed = old_weapon_class != weapon_class && weapon_class != 0x7000101;
		bool type_changed = old_weapon_type != type && type != 0x7000101;

		if (class_changed || type_changed)
		{
			real seconds = function_1137b0(true, 0.0f, false, state->unknown7c, state->unknown7c);

			channel_refresh_if_valid(state, &control->channel_9c, 0x7000101, 0x7000101);
			channel_refresh_if_valid(state, &control->channel_dc, 0x7000101, 0x7000101);
			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> 4) & 1))
				function_ba350(unit_index, seconds);
			if (take_other)
			{
				control->weapon_class = old_weapon_class;
				control->weapon_type = weapon_type;
				control->channel_bc.clear();
				result = channel_refresh_if_valid(state, &control->channel_bc, 0x400054b, control->weapon_type);
			}
			else if (drop_other)
			{
				control->channel_bc.clear();
				control->weapon_type = NONE;
				control->weapon_class = NONE;
			}
			function_113410(unit_index);
		}
	}
	return result;
}

// @retail 0x1101e0
bool function_1101e0(long animation_graph_index, long unit_index, long animation_name, bool flag, bool global_flag)
{
	bool result = false;

	if (UNIT_ANIMATION_OBJECT(unit_index)->animation_state_offset != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(animation_graph_index);

		if (graph)
		{
			c_type_709360 first_id = graph->animation_by_name(animation_name);
			if (first_id.index == NONE)
				goto done_1101e0;

			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
			s_animation_state *state = UNIT_ANIMATION_STATE(unit);

			function_11b710(unit_index, 0x7000101);
			if (state->graph_tag_index != animation_graph_index &&
				!state->initialize(animation_graph_index, definition->model_tag_index, true))
			{
				goto done_1101e0;
			}

			c_type_709360 animation_id = GRAPH_GET(state->graph_tag_index)->animation_by_name(animation_name);
			function_10f260(unit_index);

			dword channel_flags = flag ? 0x4003 : 0x4001;
			s_graph_tag *state_graph = GRAPH_GET(state->graph_tag_index);
			if (function_1daea0(state_graph, animation_id)->type)
			{
				control->channel_9c.clear();
				result = state->channel_play(&control->channel_9c, animation_id, channel_flags);
			}
			else
			{
				result = state->play(animation_id, channel_flags);
				if (result)
				{
					if (!global_flag)
						control->flag8 = true;
					else
						control->flag8 = false;
				}
			}
			function_114330(unit_index);
		}
	}
done_1101e0:
	return result;
}

real function_1d9370(s_1d9240 const *slot);

// @retail 0x113ba0
void function_113ba0(long unit_index, long target_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && target_index != NONE && control->slots[0].unknown1)
	{
		real weight = function_1d9370((s_1d9240 *)&control->slots[0]);
		if (!(fabs(weight) < 0.0001f))
		{
			s_graph_pair_iterator iterator;
			iterator.a = NONE;
			iterator.b = NONE;
			iterator.index = NONE;
			iterator.step = 0;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			function_113980(unit_index, target_index, true, weight, state, &iterator, node_count, nodes);
		}
	}
}

// @retail 0x113c60
void function_113c60(long unit_index, long target_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && target_index != NONE && control->slots[1].unknown1)
	{
		real weight = function_1d9370((s_1d9240 *)&control->slots[1]);
		if (!(fabs(weight) < 0.0001f))
		{
			s_graph_pair_iterator iterator;
			iterator.a = NONE;
			iterator.b = NONE;
			iterator.index = NONE;
			iterator.step = 0;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			function_113980(unit_index, target_index, false, weight, state, &iterator, node_count, nodes);
		}
	}
}

// @retail 0x111490
bool function_111490(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = false;
	if (unit->parent_index != NONE && *(short *)((byte *)unit + 0x1fc) != NONE)
	{
		result = true;
		if (function_0c7070(unit_index))
			result = false;
		else
		{
			switch (UNIT_ANIMATION_STATE(unit)->unknown7c)
			{
			case 0x400004a: case 0x400076c: case 0x400076d:
			case 0x50000c3: case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
			case 0x600008c: case 0x700076e: case 0x80000c4: case 0x800076f:
			case 0xa000767: case 0xc000043: case 0xd00002b: case 0xd000042:
			case 0xe00002a: case 0xe00003b: case 0xe0000c3: case 0xf00003a:
				result = false;
			}
		}
		if (!function_111590(unit_index, 2))
			result = false;
	}
	return result;
}


// score 1 (was 1): the argument is copied into EAX where retail passes it in ECX, because the
// callee at 0xc7070 keeps its parameter in ECX. Split pointer declarations 1; read-only pointees 1;
// const pointer homes 1; an argument-address read 1; unsigned state selector 5;
// default-first channel/state switches 1 each; scoped favor-speed-off 114.
// @retail 0x1112f0
bool function_1112f0(long unit_index)
{
	bool result = true;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	switch (control->channel_9c.unknown08)
	{
	case NONE: case 0x500000a: case 0x6000006: case 0x6000007:
	case 0x9000004: case 0x9000005: case 0x9000008: case 0x9000009:
	case 0xa000040: case 0xa0005b9: case 0xa0005bb: case 0xb0005b2:
	case 0xc000073: case 0xc000075: case 0xc000077: case 0xc0006b3: case 0xc0006cd:
	case 0xe000038: case 0xe000607: case 0xe000608: case 0xe000609: case 0xe00060a: case 0xe00067d:
	case 0x11000074: case 0x11000076: case 0x130005bc: case 0x140005b3:
		break;
	default:
		result = false;
		break;
	}
	if (function_0c7070(unit_index))
		result = false;
	else
	{
		switch (state->unknown7c)
		{
		case 0x400004a: case 0x600008c: case 0xa00003e: case 0xb000059: case 0xb00005a:
		case 0xc000043: case 0xc000058: case 0xc00005b: case 0xd00003f: case 0xd000042:
		case 0xe00003b: case 0xe0000c2: case 0xf00003a: case 0x1000003c:
			result = false;
		}
	}
	if (!function_111590(unit_index, 3))
		result = false;
	return result;
}


bool function_c70b0(long unit_index);
long function_cbd50(long unit_index, short weapon_index);

// score 164 (was 164):
// MiniMax C (11-16): no new form, no lower score (164): the entry lookup and the two slot reads still fold the index into the address where retail holds index times twelve in edx and the pool's data in ebp, the three flag bytes still sit at +0x0e/+0x0f where retail has them at +0x11/+0x12/+0x13, and the prologue still pushes three registers against retail's four.
// MiniMax I (11-16): no new form, no lower score (164): the entry lookup and the two slot reads still fold the
// index into the address where retail holds index times twelve in EDX and the pool's data in EBP (four pushes
// against our three), and the three flag bytes still sit at +0x0e/+0x0f where retail has them at
// +0x11/+0x12/+0x13; the if-form for the depletion queries scores 330, and the permuter (two tries on the full
// image, since the reduced image cannot score this function) comes back to the same 164.
// MiniMax E (11-15): no new form, no lower score (164): the two depletion queries still merge into one lookup where retail re-derives the second one, and retail's depleted flag still lives in bl with a third stack slot.
// MiniMax B (11-12): no new form, no lower score (164); the permuter (57 tries, run with the 0xcbd50 context
// because retail inlines that callee) finds nothing better than the baseline, and retail keeps the pool data
// pointer in EBP, the unit index in ECX and the depleted flag in BL where ours keeps the data pointer in EDI
// and pushes ESI and EDI.
// MiniMax H (11-13): no new form, no lower score (164); retail holds index times twelve in EDX and adds it to the pool data in EBP, while this build folds the index into the address expression, and the two stack slots are a dword apart.
// MiniMax R (11-15): no new form, no lower score (164): re-measured at retail's 1286 bytes; the entry
// lookup and the two slot reads still keep the index folded into the address where retail holds index times
// twelve in EDX and the pool's data in EBP, the prologue still pushes three registers where retail pushes
// four, and the three flag bytes still sit at +0x0e/+0x0f and the overlay word at +0x10 where retail has the
// flags at +0x11/+0x12/+0x13 and the overlay in the dead argument slot at +0x14, so the body stands.
// MiniMax R (11-16): no new form, no lower score (164): the entry lookup still folds the index into the address where retail holds the index times twelve in EDX and the pool's data in EBP, and the prologue still pushes three registers against retail's four.
// MiniMax I (11-14): no new form, no lower score (164): the entry lookup and the two slot reads keep the index
// folded into the address where retail holds index times twelve in EDX and the pool's data in EBP (four pushes
// against our three), and the three flag bytes sit at +0x0e/+0x0f and the overlay word at +0x10 where retail has
// the flags at +0x11/+0x12/+0x13 and the overlay in the dead argument slot at +0x14.
// MiniMax B (11-11): no new form, no lower score (164); the body is unchanged, and the forms listed above are exhausted.
// MiniMax H (11-11): no new form, no lower score (164); retail keeps index*12 as a value and re-reads the unit and
// the pool's data for the second depletion query, and writes the first depletion with setle; the permuter (600 s) found nothing.
// retail keeps index*12 as a value, re-reads the unit (and the pool's data for the second query)
// for both depletion queries, writes the first depletion with setle and returns the result byte unnormalised.
// MiniMax S (11-09): no new form, no lower score (164); retail keeps index*12 as a value and re-reads
// the unit through that offset for both depletion queries, and writes the first depletion with setle.
// MiniMax H (11-06): the index masked in a local of its own gives 322, the unit pointer dropped in favour of
// the macro at every use gives 344 and the volatile cast on the argument read dropped gives 271; the slot
// argument taken from the unit local gives 164, the same code as retail's re-derived read.
// MiniMax H (11-06): the pool pointer, the header array and index*12 as a byte offset in locals reproduce
// retail's entry shape (headers in EBP, index*12 in EDX, the pool re-read for the second query) but the index
// still lands in EAX and the pool in EDX, 377; the score stays 164.
// MiniMax R (11-04): the case list with 0xb000061 (170), the split depletion queries (330) and a bool
// result (194) all lose against 164; splitting only the first query (328) and the retail-shaped second
// query that clears the flag on a positive value (330) lose too, though the latter reaches setle; no
// new form, no lower score.
// MiniMax R (10-31): no new form, no lower score.
// MiniMax I (11-08): no new form, no lower score (164): retail keeps the pool pointer in EAX and its data
// in EBP, re-reads the unit pointer for both depletion queries and writes the first depletion with setle;
// ours keeps the unit in EAX and builds the result with a branch.
// this round found no gain - retail keeps index*12 as a value (lea/shl) and re-reads
// Earlier (164, was 164): this round found no gain - retail keeps index*12 as a value (lea/shl) and re-reads
// the unit through that offset for both depletion queries, and it writes the first depletion with setle;
// the byte-offset entry with re-derived queries gives 325 and the if-form depletion gives 330.
// this round found no gain - retail keeps the pool pointer in EAX and the data in
// EBP, materialises index*12 and rematerialises the unit pointer for the first query, while ours keeps
// the unit in EAX, folds index*3 with a scale of 4 and builds the result with a branch instead of setle;
// the byte-offset header, a pool local, re-read queries and retail-shaped flag joins all score the same or worse.
// frame eight agrees; entry pool/state registers, signed-count joins and result
// Round 141: retail returns the result byte unnormalised (a bool) and keeps the depletion in BL with the
// interruptibility in memory; round 75's first-sets/second-clears depletion 330, with a bool result
// 361 (1243 bytes, aligned 132 -> 102: retail's setle and second test, but depleted in memory and
// interruptible in BL, no unit re-read), with interruptible/depleted/result declaration orders 362/363;
// controlling read first 164; name before overlay 164.
// normalization differ. Retail keeps the pool global in EAX and its data in EBP from entry, the state
// in EDI, re-reads the unit pointer for both held-weapon queries (the second through a fresh data load)
// and keeps the depletion's initial false in a stack byte (+0x12) beside the result (+0x11) and the
// interruptibility (+0x13); 0x1103a0 shows the same pattern.
// Tried: direct parameter plus word/native interruptibility 376/378, second depletion 337 (plain:
// thirteen caller matches lost), native result 382, held helper inline 358; second predicate 194; native
// interruptible 341; status names 347; size policy 602; overlay-first exits 415; conditional first 336,
// with native interruptible 335; original-unit slot reads 194; early interruptibility 316; guarded second
// count 338; byte result 164; unsigned identifiers 218; byte interruptible 164; signed-byte depletion 164;
// state-first receiver 164; direct interruptibility 348; query result first 332; signed-byte result 322;
// short result 355; entry held outputs 322; state-switch default 370; branch-local status defaults 253;
// entry byte result 164; valid first count 328; guarded second clear 328; state identifier before
// overlay 164; shared held query at both/first/second sites 164 each; signed-byte/native helper slot
// 169/327; helper result selection 363, with byte/native slot 357/348; native first/second/both slots
// 164 each; native first/second/both counts 164 each; combined native fields 164; existing
// channel-state member 164; complete first/second/both depletion selections 314/357/357; rejection
// predicates first/second/both 164 each; canonical true return 205, with selections 355; explicit name
// default/definite result 354/354; native/unsigned-word/signed-word result 381/377/377; separate overlay
// byte 183; natural overlay exits 302; definite result plus overlay exits 475; first/second/both query
// scopes 164 each; state/channel/both identifier lexical homes 164 each, with first/both scopes 164/164;
// on the success-byte graph short/long depletion 200/173, short/long interruptibility 304/172, paired
// 309/201/304/174; complementary depletion bool/byte/short/long 335/335/346/345; complementary
// interruptibility bool/byte/short/long 240/240/245/245; direct native control/state/unit receivers
// 164/165/344, control+state 165, unit+control 344, unit+state 367, all 367, plus direct controlling
// field 367. Round 75: the existing 0xcbd50 in place of a hand-written copy 164 (identical code; kept,
// also in 0x1103a0); depletion as `if (first != NONE) depleted = ...; if (second != NONE && count > 0)
// depleted = false;` 330 (frame four), with a byte depleted 330; without the parameter's volatile
// re-read at the 0xc70b0 call 322; depletion through an inline helper writing a pointer 330.
// Round 80: bool result 194 (head unchanged; the exits lose the normalisation but still lack retail's
// ebp pop); second query as `if (second != NONE && count > 0) depleted = false;` 345 (all four registers
// at entry, but frame four, depletion in memory, interruptibility in BL, unit kept live); with the
// overlay read at its switch 331; with cached-unit slot arguments 345; with short slot locals 345.
// Retail's unit reload at each query (`mov ecx, ebp; mov ecx, [ecx + edx + 8]`) occurs in only one
// other retail function (0x100130, unmatched). Original body restored.
// Round 162: pool/data receivers 378/345; shared word unit slot 368; pool/data plus word
// slot 400/368; data plus dword slot 350; pool plus long slot 390; data with native result
// 329. Original lookup observations, status graph and argument handling restored.
// Round 402: native unsigned first/second/controlling handle domains, seven subsets,
// all 164; all handles with both unsigned identifier domains 188. Original signed
// domains and body restored; pool/state allocation, count joins and byte normalization remain.
// Round 81: an object-headers local (the pool's data) for the unit and both depletion checks with a
// bool result 334 (1273 bytes; headers EBP, state EDI and name ESI as in retail, aligned 86 -> 58, but
// retail keeps the pool pointer in EAX for a fresh data load in the second query, which shifts the entry
// one instruction), with a byte result 339, with the flag set through an inline pointer helper 334, with
// a ternary depletion and both slot reads through the headers 340, with both slot reads through the unit
// 329. Retail re-reads the unit in both queries and the data in the second: loads are not reused there.
// Round 83: one depletion helper for 0x110ab0 and 0x1103a0, static inline (kept out of line) 419, forceinline
// 334 (frame four); the depletion flag renamed to sort between the other two 164; interruptible declared
// before depleted 165; result declared after the two flags 165.
// Round 85: `unit_index = *unit_reference;` at entry (0x1130f0's form) with a plain 0xc70b0 argument
// 271; an object-headers local with if-form depletion and bool/byte result 336/325, with a byte depletion
// 336; the headers local with the `&&` depletion, bool result and byte depletion 334.
// Round 210: Boolean success with depletion/interruptibility bool-short, bool-long, short-bool,
// short-short, short-long, long-bool, long-short and long-long 315/187/209/314/208/189/315/188.
// Native pairs reserve frame twelve and 1269 bytes; entry pool/state allocation and count joins
// remain. Original byte success, canonical statuses, signed counts, queries and argument handling
// restored.
// Round 243: Complete success/depletion/interruptibility status enums, subsets
// 1..7 381/173/386/172/403/174/384; all with entry success constant 384. Original byte
// result, Boolean statuses, queries, parameter observation and complete body restored.
// Round 45 (lane 14, fast): the three flags declared before the unit lookup 164, after the overlay/name reads
// with the controlling field tested directly 164, between the name and controlling reads 164, before the
// overlay/name reads 164, between the unit and control/state lookups 164 (all same code). Retail stores all three
// flags' zeroes at entry and re-derives the unit inside both inlined 0xcbd50 queries.
// Round 273: Complete complementary permission bool/byte/long/dword at the original
// phase 281/281/277/277; entry bool/byte/short/dword 281/281/290/277. Original byte
// result, status graph and argument observation restored. Two other reduced links
// produced no comparison and are excluded; pool/state/count/return differences remain.
// Round 297: existing generic header accessor at entry/paired slots/paired
// counts, all seven subsets, 164 each; complete header graph with the existing
// typed paired-slot accessor 164. Original body and includes restored; early
// pool/state allocation, signed-count materialization and byte normalization remain.
// Round 454: Nullable held-object lookups first/second/both, conditional and branch-produced
// pointers 328/321/344/328/321/344; both with native success 320/320. Original queries, canonical
// statuses, own-parameter observation, case sets and entire executable body restored; pool/state
// allocation and count joins remain.
// Round 305: plain two-slot traversal, long/short/word/byte index with original
// conjunction or guarded second publication 472/451/424/462/424/462/423/462.
// Original paired queries, signed-count domains, argument observation and body restored.
// AC460: Canonical permission assigned by status tests in primary dispatch, byte/bool/short/long
// 164/194/377/381; both dispatches 164/194/377/381. Original expression producers, byte result,
// unconditional queries, signed observations, parameter handling and complete body restored.
// Round 77 (m3 lane 12, fast; difflib-aligned counts in brackets, control 164 [132, registers masked 49]):
// if-form depletion (`if (first != NONE) depleted = count <= 0; if (second != NONE && count > 0) depleted =
// false;`) 330 [132]; with an object-headers local for the unit and both weapon lookups 325 [116]; with a bool
// result too 336 (1259 bytes) [92, masked 30]; the first query's slot read through the headers 340 [101];
// headers local for the two weapon lookups only, unit from the entry lookup, bool result 349 (1257 bytes)
// [83, masked 25]. The last reproduces retail's frame, pushes, EBP headers, ESI name, EDI state, the flag slots
// and the first query's re-derived unit (`mov eax, ebp; mov ecx, [ecx + eax + 8]`); left: retail loads the
// controlling field into EBX before its compare and reads the name before the state pointer, keeps depleted in
// BL (initial false reloaded from +2) with interruptible in memory where ours swaps them, and re-derives the
// unit from a fresh pool data load in the second query (29 bytes). Original body restored.
// Round 531: One shared held-object handle, controlled/entry scope, byte/bool result and guarded second
// clear 164/164/194/194/328/328/336/336. Original queries and complete body restored; pool/state
// ownership and count joins remain.
// N331: Read-only native unit/control/state receiver subsets 1..7 and complete
// read-only identifiers 164/164/164/164/164/164/164/164. Original receivers, byte
// result and complete body restored; pool/SETLE/default homes and normalization remain.
// Round 62 (m3 lane 10): result/depleted/interruptible names in all six sort orders 164 each, on the
// if-form depletion 330 each; if-form with the second clear nested/`depleted &&`-guarded/as a ternary
// 330/325/330; `if (first != NONE)` first with the `&&` second 328. Original body restored.
// Round 82 (m3 lane 12, fast): if-form first depletion with `depleted = depleted && count <= 0` under
// `if (second != NONE)` 349 (1301 B); interruptibility as `(flags & 0x10) != 0` 348 (1321 B); overlay and
// name read at their switches 381 (1232 B); both held lookups first, then one `&&` depletion 352 (1319 B);
// both held queries through `*unit_reference` 164 (same code). Original body restored.
// Round 39 (m3 lane 18, fast): a headers local for the entry unit and the first slot read, the second
// query on the global, 349 (1302 B); with both weapon-object lookups through it 349; plus the if-form
// depletion 325 (frame four, the three flags at retail's +0x11..+0x13, unit not re-derived, data in EDI);
// with the controlling field tested directly 325; with the overlay read at its switch 346 (1264 B).
// Round 209 (m3 lane 3, fast; masked = difflib count over the listing with branch targets masked, baseline
// 85): the pool's data as a headers local at entry used for both weapon-object counts, if-form depletion and
// a bool result 349 [65] (round 77's form: the first query then re-derives the unit through the headers
// copy as retail does); the headers local scoped to the controlled block 341 [72]; the depletion written
// through a pointer to it 349 (identical code: the address is resolved before allocation, so it is not
// what reloads the data in retail's second query); interruptible declared before depleted 351 [57]
// (depleted then in BL and interruptible in memory, as in retail; left: no memory home for depleted's
// initial false, retail's controlling field in EBX, the second query's fresh data load, result slot);
// the controlling field tested directly 351 (same code); with a byte result 322 [65].
// AC508: Joint false-default ownership in first conditional/valid-handle assignment and
// second conditional/depleted-valid assignment, bool then byte status: 357/327/349/322 twice.
// NOT kept: no exact default/SETLE producer match. Original complete body restored; pool/state
// ownership, signed-count joins and byte normalization remain.
// N352: Actual unit/control/state record-reference families 1..7 and complete
// read-only bindings: 164 each. NOT kept: pool/state/SETLE/result homes and
// byte normalization remain; original receivers, scalar argument read and body restored.
// Y580: Actual unit-header element in mutable/readonly pointer/reference forms,
// at entry/controlled scope: 347/347/347/347/344/344/344/344. NOT kept: all regress
// and lengthen to 1300/1299 versus 1286; original lookup observations and body restored.
// Native pool/displacement ownership, SETLE/default homes and byte normalization remain.
// P345: Joint false-default chain, success/depletion/interruptibility-owned defaults,
// byte then bool success: 164/165/165/164/194/193/195/194. NOT kept: no byte match;
// original complete body restored; pool/displacement, SETLE/default homes and normalization remain.
// P350: Shared negative depletion/base expressions, bool/byte/short/long, direct/branch producers:
// 397/397/424/424/404/404/434/434. NOT kept: all regress and lengthen; original status graph and body restored.
// N389: Paired held-presence bool/byte/short/long with conjunction/guarded count stores:
// 164/330/164/330/164/330/164/330. NOT kept: pool/SETLE/default/result homes remain;
// original predicates, queries and complete body restored.
// Round 93 (m3 lane 9, fast with all six queue functions): 0x1103a0's if-form depletion with a plain 0xc70b0
// argument (no parameter address) 324 (1287 B); if-form with byte depleted/interruptible 330 (1292 B); if-form
// with the interruptibility test first in the controlling block 330 (1292 B), plus the plain argument 327
// (1279 B); if-form, plain argument and bool result 367 (1238 B).
// Round 69 (m3 lane 13, fast; aligned/masked difflib counts in brackets, control [132/49]): a headers local (the pool's
// data) in the controlled block for both weapon-object reads with the if-form depletion 326 (1292 B) [100/61]: the flags
// take retail's +0x11..+0x13 slots and entry stores and the first query re-derives the unit through the data, but
// depleted stays in memory; the headers local at entry (unit read through it) 325 (1286 B, retail's length, EBP data
// from entry) [120/64], with interruptible declared before depleted 324 (only the entry store order moves), with the
// controlling field tested directly 325 (same code), with the first depletion as an expression 328 (1293 B) [118/60].
// On these forms the overlay keeps EBX for the whole body and depleted has no register; retail spills the overlay and
// splits depleted (memory home for the initial false, BL from the first query on) because EAX (pool) and EDX (index*12)
// stay live for the second query's fresh data load, which none of these forms reproduce. On the headers-at-entry form:
// the controlling read before the overlay and name reads 325; the second weapon object through the pool macro 325.
// Round 163 (m3 lane 5, fast): a headers local in the controlling block for both weapon-object reads with if-form
// depletion and a bool result 341 (1269 bytes, frame 4, all three flags in memory, overlay keeps EBX); if-form
// depletion with a bool result and the macro reads, flags declared in the six orders result/depleted/interruptible
// 361, r/i/d 362, i/d/r 363, d/i/r 362, d/r/i 361, i/r/d 363 (1241 to 1243 bytes, frame 4). Retail has the unit in
// ECX up to the three flag stores and derives it again right after them (`mov ecx, ebp; mov ecx, [ecx + edx + 8]`),
// so the re-derivation is not register pressure; the data pointer is copied from EBP there and re-read from the pool
// for the second query. The seven scores above re-measure rounds 141 and 209. New, the queries through inline
// functions with by-value parameters (0x113980's lead): the unit lookup as an inline function at both slot reads 164
// (same code); the weapon count as an inline function of the weapon index 164 (same code); a slot wrapper
// `(unit_index, slot offset)` doing its own unit lookup and the 0xcbd50 call 363 (1317 bytes), with the count
// function 363; slot wrapper with if-form depletion and a bool result 342 (1268 bytes, frame 8), plus the count
// function 342; count function alone with if-form and bool 361 (1243, frame 4); slot wrapper, count function,
// if-form and byte result 316 (1291, frame 8). In the wrapper forms 0xcbd50 stays out of line, and that call
// between the queries gives retail's second-query shape (the data re-read from the pool, the unit through the
// kept index*12, overlay spilled at +0x14): retail's second query looks like one compiled after a memory kill
// that the first query does not see.
// M3 lane 13 r72 (fast; brackets: aligned count with registers and stack offsets masked, control 164 [33]). Retail's
// second query reloads the pool's data through the pool pointer kept in EAX from entry and re-reads the unit, while
// both weapon-object reads use the entry's data in EBP; the first query copies EBP. Re-measured with the if-form
// depletion (earlier rounds' forms, scores agree): headers local at entry for the unit and both weapon objects, bool
// result 336 (1259 B) [26], byte result 325 (1286 B) [37], with the `&&` depletion 334 (1273 B) [26]; headers for the
// weapon objects only 349 (1257 B) [20]; the depletion written through a pointer local 349 (same code). New, each
// judged by whether a second `[pool + 0x44]` load appears after the first query (none did): result/interruptible/
// depleted declaration order on the entry-headers form 335; that form without the parameter's re-read 362 (1232 B)
// [33]; on the weapon-headers form: the depletion flag made memory-resident (diagnostic, reverted) 334 [23]; both
// handles in a two-element local array filled before the tests 330 (1278 B) [34]; both lookups ahead of both tests
// 330 (same code); the handles returned through an out-parameter inline getter 364 (1239 B: 0xcbd50 then stays out
// of line, and only then is the data reloaded, after the call); the second slot read as a byte-offset expression
// 349, the first 349, both 349 (same code as the macro). So neither a store to the flag nor another spelling of the
// lookup stops the sharing; only a real call between the queries did. NOT kept: body below unchanged.
// M3 lane 1 r88 (fast with 0xcbd50, 0xc70b0 and 0x1103a0, which stays 453): a headers local (the pool's data) for the
// two weapon-object reads only, combined with the result type and depletion form: in the controlled block with a bool
// result and the `&&` depletion 326 (1280 B); at entry with the byte result and the if-form depletion 326 (1280 B); at
// entry with the byte result and the `&&` depletion 351 (1309 B); re-measured in the controlled block with a bool result
// and the if-form 341 (1269 B) and at entry with a bool result and the if-form 349 (1257 B). Re-measured: the plain
// parameter at the 0xc70b0 call (no `unit_reference`, no volatile read) 322. New: that with a bool result 372 (1236 B);
// the interruptibility test spelled `state->channels[0].unknown14 & 0x10` as 0x1103a0 does 164 (same code).
// M3 lane 9 r105 (fast; "masked" = aligned count with registers and stack offsets ignored, control 164 masked 49): a
// grid of depletion (`&&` / if-form: first sets with `<= 0`, second clears on `> 0`) x an object-headers local (none /
// in the controlling block for the two weapon-object lookups / at entry for the unit and both lookups) x byte/bool
// result x slot reads (macro / entry unit): 24 forms 164-361, none below 164 (the bool result 194/1262, if-form 330/1292,
// if-form with bool 361/1243, entry headers 334/1273, 339 and 325/1286 cells re-measure listed forms); best masked the `&&` depletion with the
// block headers local and a bool result 326 (masked 23). The headers taken at entry for the weapon lookups only (unit
// by the macro) with the if-form and bool result 349 (masked 25; round 77's form, re-measured), other cells 323-351; on it the three flags in all six declaration orders
// 341-351, interruptible declared before depleted 351 (1255 bytes, masked 18: depleted then takes BL with retail's
// setle and interruptible goes to memory, as retail; left: retail loads the controlling field into EBX before the
// flag stores, stores all three zeroes to memory and reloads depleted's false from +0x12 at both joins, and re-reads
// the pool's data in the second query); with the controlling field tested directly 351 (same code); with a byte
// result 322 (masked 40).
// Round 153 (m3 lane 8, fast with 0xcbd50 and 0xc70b0): the controlling block as a forceinline helper writing the two
// flags through `bool *` out-parameters 164 (same code: the pointers resolve before allocation, no memory kill between the
// queries); the 0xc70b0 test negated with the switch in its then-arm and `result = true` in the else 325 (1295 B); a bool
// result with byte depletion/interruptibility 194 (1262 B, as the bool result alone); the overlay field read at its switch
// (no overlay local) 172 (1287 B); the controlling field tested directly 164 (same code). The helper and the direct test were
// measured before only on other bases (the one-flag pointer helper 334, the direct test 351); both re-measured on this body.
// Round 87 (m3 lane 11, fast): the two slot reads through slot_handler.h's object_get view 164 (same code, round 297's
// accessor re-measured); result set from 0xc70b0's return with the switches under `if (!result)` 332 (re-measure). New: the
// interruptibility test between the two queries 362 (1314 B); the second query as `if (second != NONE) depleted &= count
// <= 0;` 343 (1299 B); the 0xc70b0 test negated, switches first, `else result = true` 325 (1295 B). On lane 9 r105's
// entry-headers/if-form/bool-result/interruptible-first base (re-built: 351 at 1255 B): `controlling` read before the
// overlay and name 351 (same code); the second clear as `depleted &=` under `if (second != NONE)` 350 (1256 B).
// Round 172 (m3 lane 5, fast; aligned/masked counts in brackets, control [85/33]): a pool copy `objects` at entry for
// the entry unit and both slot reads (0xcbd50 keeps its own lookup) 362 (1315 B) [75/40]; at entry for the entry unit
// and both weapon-object reads 351 (1309 B) [67/42]; declared in the controlling block for both slot reads and both
// weapon-object reads 349 (1303 B) [69/32], the slot reads only 355 (1311 B) [60/31], the weapon-object reads only
// 331 (1292 B) [87/36]; at entry for everything 378 (round 162's pool receivers). See 0x152660's note for the
// copy/global load-sharing observation.
// Round 77 (m3 lane 15, fast with the five queue functions; brackets: aligned/masked difflib counts, control [132/49]):
// the queries through the existing unit_get_current_weapon and `function_cbd50(unit_index,
// unit_weapon_view_get(unit_index)->next_weapon_index)` 164 (same code); the depletion pair in a plain static helper
// writing through `bool *` 396 (it stays out of line); the entry lookup as a pool local, a header byte pointer and an
// index*12 byte offset 164 (same code); those existing helpers on the if-form depletion 330 (same code as the if-form);
// re-measured: the 0xc70b0 argument without the volatile 271 (MiniMax H), the three flags as one local array 194
// (scalar-replaced, round 209's record). A pool copy `objects` for the entry unit and both weapon-object lookups with
// the if-form: the first query written out over the copy (the current-weapon helper's body) 328 (1293 B) [79/47]: EBP
// data, the pool and index*12 kept, the second query's fresh `[pool + 0x44]` load and the +0x11..+0x13 flag homes as in
// retail, but the first query reuses the entry's unit; the same with a byte-offset entry or a forceinline header-array
// helper 328 (same code); with the first query back on 0xcbd50 326 (1280 B) [105/47] (lane 1 r88's cell): the first
// query is then retail's exact code (the data copied from EBP, the unit re-derived), but the second query merges with
// it, also with its slot read through unit_weapon_view_get (same code). Both queries through a non-inline `(unit_index,
// hand)` helper in another file 330 (LTCG inlines and merges it). The header array as a named local inside 0xcbd50's
// own lookup (contributor file, measured and restored) changes nothing. Retail's second query needs a lookup that none
// of these spellings give. Body unchanged.
// P496: Signed first/second count expression parts and serial slot workspace in seven subsets, then shared count storage:
// 314/327/164/327/314/327/327/327. NOT kept: no exact native storage/producer recovery; pool/state, first signed-count materialization and result normalization remain.
// Original complete executable body restored.
// M3 lane 15 r86 (fast with 0x1103a0/0x112070/0x10ff40/0x111650/0xcbd50/0xc70b0, all unchanged). Base: a pool copy `objects`
// for the entry unit and both weapon-object reads, the if-form depletion and a bool result 349 (1257 B; lane 9 r105's cell,
// re-measured; with the byte result 326, round 77's). New on it: the second seat read from the entry `unit` 348 (1258 B); the
// first seat read through the copy 329 (1276 B, register-masked 31 against this body's 70), with the byte result 336 (1299 B);
// both seat reads through the copy 353 (1319 B); the first query through the existing unit_get_current_weapon 349 (different
// code), plus the second as `function_cbd50(unit_index, unit_weapon_view_get(unit_index)->next_weapon_index)` 349; the second
// seat read through the copy 348. Same code: the second query's index through `*unit_reference` (349); the first seat read
// through the copy as a byte offset (329). Diagnostic (removed): both queries through a new `(unit_index, hand)` function in
// another file 349. Finding: with the first seat read through the copy, 0xcbd50's own lookup for the first query sits inside
// its NONE test, and the second query then reloads `[pool + 0x44]` and re-derives the unit from the pool kept since entry,
// which is retail's second query; whenever the first query's lookup on the global is unconditional, the second merges with
// it. Retail has both: the first query re-derived unconditionally and the second fresh. Body unchanged.
// MiniMax S (11-14): no lower score (164): the depletion queries keep the && form - the if-form for both queries
// gives 330 and the conditional-clear form 345 - and retail's depleted flag in bl with a third stack slot is not
// reproduced by any of the four spellings tried here.
// P533: Guard-owned first signed-count comparison bool/byte/short/long, then second:
// 328/328/328/328/327/327/327/327. NOT kept: no exact SETLE/default recovery;
// original complete body restored, pool/state/count joins and return normalization remain.
// P577: Scalar memcpy at controlling/control displacement/state displacement/overlay/name
// 334/320/164/164/164; first/second/both signed counts 314/327/327.
// NOT kept: no native pool/index, SETLE/default-home or return equality; original
// queries, argument handling, observations and complete executable body restored.
// M3 lane 14 r103 (fast with 0x1103a0/0xcbd50/0x10ff40/0x111650; none kept): a header-array local for the entry unit and
// both weapon-object reads 339 (1296 B: four pushes, EBP data and a materialised index*12 as in retail, but the first
// query reuses the entry's unit); the depletion pair as a forceinline helper shared with 0x1103a0 (first seat sets,
// second clears, `bool` local returned) 334 (1293 B: retail's setle / `jle; xor bl, bl` depletion code, but frame 4 with
// the overlay in EBP; 0x1103a0 445 -> 434), with the header-array local too 334 (same code), with a bool result 364
// (1240 B), with interruptible declared before depleted 335.
// b8F (11-17) walk against retail, fast build on r836: no behaviour difference found, score stays 164. Retail's tree
// for the state switch (0x110bb6-0x110e5a) and the overlay switch (0x110e67-0x110f9f) was emulated over every case
// constant and its neighbours: the state switch picks interruptible (0x110c06) for 39 values and depleted (0x110e5c)
// for 17, the overlay switch 3 (0x110f47) and 16 (0x110fa1), all equal to the lists here. Also equal: the entry
// reads (control word +0x33e, overlay +0xa4, state +0x12a, name +0x7c, controlling +0x13c; 0x110ab3-0x110af0), the
// three zero stores (0x110b00-0x110b05), the first query setting depleted from `count <= 0` (setle, 0x110b48) and
// keeping the initial false when the slot is NONE (0x110b4d), the second query clearing it on `count > 0`
// (0x110b8a-0x110b8c), the state flag 0x10 at +0x14 (0x110b8e), c70b0 on the unmasked stack argument
// (0x110b9f-0x110ba3) with its true result skipping the state switch (0x110bac), and the overlay switch running
// after either path. The raw +0x14 test now reads `state->channels[0].unknown14` as 0x1103a0 does (same code, 164).
// New: a `byte` return type drops the final setne but loses the epilogue shape, 194 (1262 B). Retail's reloads (the
// unit at 0x110b10 after the flag stores, the pool data at 0x110b51 before the second query) look like memory kills
// by stores to memory-resident flags.
// M3 lane 4 r268 (fast): the three flags volatile (diagnostic, removed) 363, depleted alone volatile 394: the queries
// still reuse the entry's unit, so stores to memory-resident flags are not what makes retail re-derive the unit and
// re-read the pool's data. A depletion helper shared with 0x1103a0 (first held weapon sets, a loaded second clears, an
// empty hand keeps the value): writing through `bool *` 396 (1208 B; 0x1103a0 580, with its depleted as bool 597),
// taking and returning the current value 426 (0x1103a0 573); the second clear as `depleted &= ...` 363 (1317 B); the
// second query as a named `loaded` bool cleared into depleted 374. Body unchanged.
// M3 lane 3 r325 (fast with 0x1103a0/0x10ff40/0x111650/0xcbd50; control 164, aligned 132; body unchanged): retail sets
// the first query's depletion in BL (`setle bl`) and stores nothing between the two queries, yet the second query
// re-reads the pool's data through the kept pool pointer (`mov eax, [eax + 0x44]`) and re-derives the unit, so the
// re-reads are loads the optimizer never merged, not loads killed by a store. Diagnostic (not keepable, it changes the
// contributor's 0xcbd50): the pool's data read through a by-value one-pointer accessor in 0xcbd50's unit lookup 366
// (1319 B) with aligned 132 -> 88: the prologue's four pushes, the data in EBP and the flag bytes at +0x12/+0x13 become
// retail's and each query re-derives the unit, but the slot read still uses the entry unit, the pool global itself is
// loaded again and 0xcbd50 scores 8; the accessor at this function's slot reads too 384 (aligned 120). 0x1103a0's note
// has the store diagnostics that reproduce both queries there.
// Natural forms re-measured with aligned counts (al, body 132): the depletion as 0x1103a0 writes it (first query sets,
// a loaded second clears) 330 (1292 B, al 132); a bool result 194 (1262 B, al 121); both 361 (1243 B, al 102); the
// set/clear form with the pool's data in a headers local for the entry unit and both weapon lookups 325 at retail's 1286 B
// (al 116), that with the bool result 336 (1259 B, al 92). Every one raises the positional count.
// M3 lane 16 r208 (fast screen; control 164): the state name read at its switch (no `name` local) 362 (1250 B, first
// +0x0); `state` declared ahead of `control` 164; the name switch and the overlay switch each with the depleted group
// listed first 164 each; the second seat byte read through the entry `unit` (the first still through the lookup) 164
// (the 164s the same code). Body unchanged.
// M3 lane 3 r332 (fast with 0x1103a0 and 0xcbd50; control 164, aligned 132, masked 50): whether a re-read unit index
// makes the two queries re-derive the unit (diagnostics through the parameter's re-read, reverted): index and slot
// reads both 403 (1349 B), with 0x1103a0's set/clear depletion 417 (1359 B), the 0xcbd50 index only 341 (aligned 207),
// the slot reads only 377 (1330 B); none re-derives the unit as retail does. The first seat byte read through the
// entry unit (as 0x82b70 reads its first seat) 164 (same code), with the set/clear depletion 330 (1292 B). Body
// unchanged; BLOCKED-BY 0xcbd50's lookup spelling (contributor), as before.
// M3 lane 11 r191 (H2M_FAST with 0x1103a0 and 0xcbd50; control 164, aligned 132, masked 50): interruptible declared
// before depleted with the controlling field tested in place (no local) 165 (1287 B); interruptible before depleted
// with its test as `(unknown14 & 0x10) != 0` 288 (1322 B); both seat bytes read through the entry `unit` with the
// second query clearing depleted (`if (second != NONE && count > 0) depleted = false;`) 345 (1299 B); `controlling`
// read before `name` 164 (same code); the clearing second query with interruptible first and its direct test 349
// (1305 B). Still BLOCKED-BY 0xcbd50's lookup spelling (contributor). Body unchanged.
// M3 lane 15 r171 (fast with 0x1103a0 and 0x298370; control 164). Retail keeps the depletion flag in a stack byte and
// reads it back when the first slot or weapon is NONE (`mov bl, [esp + 0x12]`), so its first query only sets the flag
// and its second only clears it, as 0x1103a0 writes them; each half alone here: the first query as `if (first !=
// NONE) depleted = ...` 328 (1294 B), the second as `if (second != NONE && count > 0) depleted = false` 345 (1299 B).
// Also: the 0xc70b0 result assigned to `result` and the name switch under `if (!result)` 332 (1277 B); the controlling
// field tested in place (no local) 164 (same code); the overlay read at its switch (no local) 172 (1287 B). Still
// BLOCKED-BY 0xcbd50's lookup spelling (contributor).
// M3 lane 16 r219 (fast screen with 0x1103a0/0x10ff40/0x111650/0xcbd50; control 164, aligned 132): `long first, second;`
// declared at the top 164; both slot reads through one `byte *` to the unit looked up inside the controlling block 164;
// `depleted` typed byte 164 (the three the same code); the state name read just ahead of the 0xc70b0 test 341 (1301 B);
// the overlay read just ahead of its switch 172 (1287 B). Diagnostic, restored: the 0xc70b0 argument as the plain
// parameter (no address read) 322. Still BLOCKED-BY 0xcbd50. Body unchanged.
// M3 lane 1 r197 (fast screen with 0x1103a0/0xcbd50/0x10ff40/0x111650; control 164, aligned 132, masked 49). Cause found:
// the matched 0xc9d00 has retail's exact two-query shape - its first weapon query reads the unit through a local copy of
// the object pool (`s_record_pool *objects = g_4e0300;`) and its second through the global (UNIT_GET + 0xcbd50), and
// retail keeps the pool pointer and reloads its data for the second; loads through a pool copy are not merged with loads
// through the global. Here: a pool copy at entry for the unit and both weapon-object reads, the first query through its
// own block-local pool copy (0xc9d00's and 0xd1540's written-out current-weapon query), the second as main's 0xcbd50 call,
// set/clear depletion: 172 (1306 B, aligned 64; the whole query block is retail's), with a bool result 45 (1286 B,
// aligned 43, masked 10), with the state name read before the overlay 40 (aligned 34, masked 2), held as a patch (the
// first query is a helper's body written out plus a second pool copy, match-only). Same 40: the first query as a
// file-local inline or `__forceinline` helper with its own pool copy, in 0xc9d00's spelling, the parameter pointer or the
// block pool copy declared at entry, a named masked index, no control local, a byte-offset entry lookup, the controlling
// field tested in place, the entry index read through the parameter pointer. Worse: the headers (data) local for the
// unit 316, with the bool result 341, plus the name first 339; the entry unit through the macro 333, no unit local 333,
// the weapon objects through the macro 348
// (1258 B), the first query over the entry pool copy 326 (it merges with the entry). Left on the 40: one rotation -
// retail keeps the pool in EAX from entry through the second query (unit and index in ECX, index*12 in EDX); the
// allocator ranks the pool 42 against the unit's 192 and gives it EDX. A forced-ranking search (380 single decisions)
// finds nothing under 22; the five entry picks as forced decisions leave 11 (both query results then in ECX).
// M3 lane 8 r277 (H2M_FAST with 0x1103a0/0xcbd50/0x10ff40/0x111650; control 164; the held 40 lead re-measured at 40,
// 1286 B, on this base). Forms on the lead: the first query through the existing slot helper `unit_weapon_in_slot`
// over a block pool copy 347 (1258 B), and through the existing `unit_get_current_weapon` 347 (same code: the slot and
// the weapon are then read from one unit pointer, where retail re-derives the unit for each); the first depletion as
// `first != NONE && count <= 0` 317; the second query's seat byte through the entry pool copy 354 (1325 B); the first
// weapon object through the macro 315. The helpers' header included alone 164 (same code). Body unchanged; the 40
// stays held (its written-out first query and second pool copy are match-only) with the one rotation left.
// M3 lane 8 r280 (fast screen with 0x1103a0/0xcbd50/0x10ff40/0x111650; control 164; the held 40 lead re-measured at
// 40, aligned 34 / masked 2, 1286 B). The first query as a call of the shared current-weapon helper given its own pool
// copy (so the query is an existing helper's call): with the helper's unit local 349 (1257 B); with the unit
// re-derived for each read 45, but matched 0xe5bc0 goes to 126 (retail merges that helper's unit load with its own
// lookup) and 0x13c250 to 1, so the helper cannot take it. Forms on the 40 lead: the weapon objects through the block
// pool copy 341 (1269 B); the first query's unit named 347 (1258 B); the second query's index through the parameter
// pointer and the controlling field read ahead of the name and overlay 40 each (same code); the second weapon's
// clear guarded by `depleted` 318 (1291 B). Body unchanged; the 40 stays held with the one rotation left.
// M3 lane 8 r282 (H2M_FAST with 0x1103a0/0xcbd50/0x10ff40/0x111650; control 164; old 40 lead re-measured 40).
// The depletion pair as one inline helper shared with 0x1103a0 (current hand sets, next hand clears, its own pool
// copy for the slot and weapon reads): `static inline` 466 (1143 B: kept out of line; 0x1103a0 589, 0x10ff40 211),
// `__forceinline` 344 (1259 B; the second query then reuses the entry's unit), weapon reads through the macro 466.
// New lead: both queries through one `__forceinline` `unit_weapon_in_hand(unit_index, hand)` (its own pool copy, the
// hand indexing the +0x212 slot bytes): on the old lead 40 (same code), hand `short` 40, returned by a ternary 40,
// with the unit read once into a local 347, without the pool copy 347; then no entry pool copy is needed: main's
// body with the helper and the && depletion 359 (1316 B), with set/clear depletion 172, plus `bool result` 45
// (1286 B, aligned 43), plus the name read before the overlay 40 (aligned 34; the old lead's one EAX/ECX/EDX
// rotation left); helper + set/clear + name first, byte result 169; helper + && + bool + name first 327. Held as
// a patch: a new one-caller helper (0x1103a0 through it goes 445 -> 494 and 0x10ff40 MATCH -> 145) and a declaration
// order are match-only. Body unchanged.
// M3 lane 14 r205 (fast screen with 0x1103a0, 0xcbd50 and 0x10ff40; control 164; the held 40 lead re-measured at 40).
// On the lead the 40 rows are one scratch permutation from the entry through both queries (ours the index, the pool
// and the index offset in EAX, EDX and ECX, retail in ECX, EAX and EDX). Colouring order: the name 203, the unit 192,
// the offset 138, ..., the pool 42; coloured first, the pool would take EAX and leave the other two retail's
// registers, but the unit's 192 comes from six entry-block references against the pool's 32 there. A forced-ranking
// search's best single decision is again the unit's EAX -> ECX choice (22). Forms on the lead: the three flags declared
// ahead of the unit lookup 345 (1309 B); the parameter-address line after the unit lookup 40; `state` ahead of
// `control` 40; the hand routine's parameters as (hand, unit index) 40 (same code each); the interruptibility as one
// direct `!= 0` assignment 334 (1272 B). Body unchanged; the lead stays held.
// M3 lane 16 r241 (fast screen with 0x1103a0, 0xcbd50, 0x10ff40 and 0x111650; control 164; the held 40 lead
// re-measured at 40). On the lead: the pool copy at entry used for the entry unit lookup 40; `bool result = false;`
// ahead of the unit lookup 40; the slot header included for its existing inline object accessor 40; the entry unit
// through that accessor 40 (same code each); control, state and the controlling field each through the pool lookup with
// no unit local 333 (1278 B). A forced-ranking search over 30 decisions: the search's best is 22 (the unit to ECX, or
// the offset ranked above the unit). Body unchanged; the lead stays held.
// M3 lane 15 r202 (fast screen with 0x1103a0, 0x10ff40 and 0x111650; control 164). unknown_0a76b0.cpp already has
// the pool-taking hand-weapon routine the held 40 lead needs (`unit_action_pool_hand_weapon_get(objects, unit_index,
// hand)`, which matched 0xe8de0 and 0xe9190 call with a pool copy per call): with its unit and header types copied in
// for the trial, both queries through it with a pool copy each, the set/clear depletion, `bool result` and the name
// read first 40 (the held lead's code), so the lead needs that routine moved to a shared header rather than a new
// helper; it stays match-only (two one-use pool copies, the declaration order) with the one EAX/ECX/EDX rotation left.
// The same routine shape in main's declaration order 45 (1286 B), with main's `byte result` 172 (1306 B), passed
// `g_4e0300` directly 361 (1243 B: the queries merge with the entry), one pool copy for both queries 349 (1257 B), a
// copy for the first only 348 (1258 B); on the 40: the controlling field tested in place 40, no control local 40.
// A forced-ranking search on the 45 (24 decisions): best 33 (the unit's EAX -> ECX pick); the allocator ranks the unit
// 192 and the index offset 138 above the pool's 42, and retail's registers need the pool coloured first. Body
// unchanged.
// @retail 0x110ab0
bool __stdcall function_110ab0(long unit_index)
{
	// Retail keeps this argument on the stack.
	long const *unit_reference = &unit_index;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long overlay = control->channel_9c.unknown08;
	long name = state->unknown7c;
	long controlling = unit->field_13c;
	byte result = false;
	bool depleted = false;
	bool interruptible = false;
	if (controlling != NONE)
	{
		long first = function_cbd50(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x212));
		depleted = first != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		long second = function_cbd50(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x213));
		depleted = depleted && (second == NONE || *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) <= 0);
		if (state->channels[0].unknown14 & 0x10)
			interruptible = true;
	}
	if (function_c70b0(*(long const volatile *)unit_reference))
		result = true;
	else
	{
		switch (name)
		{
		case 0x400004a:
		case 0x400076c:
		case 0x400076d:
		case 0x50000c3:
		case 0x5000768:
		case 0x5000769:
		case 0x500076a:
		case 0x500076b:
		case 0x600005f:
		case 0x600008c:
		case 0x60000cc:
		case 0x60000cd:
		case 0x60006ac:
		case 0x700002c:
		case 0x7000543:
		case 0x700076e:
		case 0x80000c4:
		case 0x800076f:
		case 0x9000011:
		case 0x9000012:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case 0xa00003e:
		case 0xa00022d:
		case 0xa000767:
		case 0xb00002e:
		case 0xb00022e:
		case 0xb0005b8:
		case 0xc000043:
		case 0xc0005b7:
		case 0xd00002b:
		case 0xd000042:
		case 0xd00022c:
		case 0xe00002a:
		case 0xe00003b:
		case 0xe0000c3:
		case 0xf00003a:
		case 0x1000003c:
			result = !interruptible;
			break;
		case 0x500000a:
		case 0x5000024:
		case 0xa000040:
		case 0xa0005b9:
		case 0xb0005b2:
		case 0xc000073:
		case 0xc000075:
		case 0xc000077:
		case 0xc0006b3:
		case 0xc0006cd:
		case 0xd000021:
		case 0xe000038:
		case 0xe00067d:
		case 0x1000006c:
		case 0x11000074:
		case 0x11000076:
		case 0x140005b3:
			result = !depleted;
			break;
		}
	}
	switch (overlay)
	{
	case 0xa00022d:
	case 0xb00022e:
	case 0xd00022c:
		result = !interruptible;
		break;
	case 0x500000a:
	case 0xa000040:
	case 0xa0005b9:
	case 0xb0005b2:
	case 0xc000073:
	case 0xc000075:
	case 0xc000077:
	case 0xc0006b3:
	case 0xc0006cd:
	case 0xd000021:
	case 0xe000038:
	case 0xe00067d:
	case 0x1000006c:
	case 0x11000074:
	case 0x11000076:
	case 0x140005b3:
		result = !depleted;
		break;
	}
	return result;
}


// score 445 (was 445): earlier 445 (was 453): retail keeps the result byte in the first argument's dead slot and re-derives the unit in both seat
// MiniMax C (11-16): no new form, no lower score (445): the frame is still eight bytes against retail's 0xc and the pool's global and data are still loaded into eax and edx where retail keeps them in ecx and esi; tried the interruptible and the depleted flags as longs (495 and 457) and the result as a long (550), and none of them reaches retail's frame.
// MiniMax I (11-16): no new form, no lower score (445): our frame is still 8 bytes against retail's 0xc and the
// pool's global and data are still loaded into EAX and EDX where retail keeps them in ECX and ESI, so every stack
// home sits one dword below retail's; the frame cannot be widened without a local the body never reads.
// MiniMax S (11-14): no new form, no lower score (445): retail's frame is 0xc against our 8, it keeps the pool pointer in ECX and the pool data in ESI where ours loads the global into EAX and the data into EDX, it forms the control pointer as base+offset where ours stores the bare offset, and it writes the true default at the entry where ours starts from the switch; declaring the two flags before the pointers gives 446 and dropping the switch's default arm gives 489, so neither spelling reaches retail's frame.
// MiniMax G (11-12): no new form, no lower score (445): the frame is still 0x8 against retail's 0xc — retail keeps the result byte in
// the first argument's dead slot, the two flag bytes at the frame bottom and the control and controlling words above them, and it writes
// the true default at the entry; declaring the two flags before the pointers gives 446, and the entry default with the switch's default
// arm dropped gives 489, so neither spelling reaches retail's frame.
// MiniMax H (11-13): no new form, no lower score (445); retail's frame is 0xc with four pushes against our 8 with two, it keeps the globals pointer in ECX and the pool data in ESI where ours loads them into EAX and EDX, and it holds index times twelve in EDX where ours folds the index into the address.
// MiniMax A (11-14): no new form, no lower score (445): retail keeps the pool pointer in ECX and the pool data
// in ESI, writes the true default at the entry and re-derives the unit in both seat queries, while this build
// loads the global into EAX and the data into EDX, so the frame's slots stay one dword off retail's.
// MiniMax R (11-15): no new form, no lower score (445): re-measured at retail's 1793 bytes; the frame's
// slots still sit at retail's offsets one dword off, retail still keeps its frame pointer and the early
// pointer where ours does not, and our frame is still eight bytes against retail's 0xc, so the body stands.
// MiniMax R (11-16): no new form, no lower score (445): the body is retail's 1793 bytes; retail keeps the object table and the mode index in EBP and ESI where ours uses EAX and EDX, and our two flag bytes sit at +0x1c where retail has them at +0x12 and +0x13.
// m3 lane 5 r185 (fast with 0x10ff40/0x111650, controls 12/557): the definition without `__stdcall` 445 (same code: LTCG
// keeps the stack convention from the body); the 0xc7070 result held in a named bool 445 (same code); depleted typed char
// 445 (same code); the 0x600008d group as `interruptible || requested == 0xc000043 || requested == 0xd000042` 445 (other
// code, same count); depleted typed short 469 (1809 B).
// MiniMax E (11-11): no new form, no lower score (445); the frame's slots sit at retail's offsets one dword off
// and retail keeps its frame pointer and the early pointer where ours does not.
// MiniMax S (11-11): no new form, no lower score (445); retail's frame is 0xc against our 8, it keeps the pool pointer in ECX and the pool data in ESI where ours loads the global into EAX and the data into EDX, it forms the control pointer as base+offset where ours stores the bare offset, and it writes the true default at the entry where ours starts from the switch; the entry default is the known lead but it costs the matched caller 0x10ff40 its score.
// MiniMax C (11-11): no new form, no lower score (445); `requested` still takes edi and the unit pointer is kept where retail keeps the pool data in esi and the index times twelve in edx.
// queries (rounds 85, 149 and 93 below).
// MiniMax R (11-04): no new form, no lower score.
// MiniMax R (10-31): no new form, no lower score.
// MiniMax H (11-06): the result initialised to true at the declaration gives 450, the same code as the
// uninitialised one; a second 900 s permuter search (seed 7) found no better form either.
// MiniMax H (11-06): the permuter's 300 s search found no better form (reduced 467, full 447, both the
// baseline); the frame word and the requested-in-EDI lifetime still differ.
// b4D walk (11-06, statement by statement against retail 0x1103a0-0x110aa0, with an emulation of retail's
// state-switch compare tree over every case constant of both files): no logic difference. The state switch
// (all 12 groups: interruptible, `requested == 0x600008c ? true : interruptible`, depleted, 0x600008c's
// requested set, the 0x600008d/e + 0xc000043 + 0xd000042 group, allow, false, default true), the
// 0xa000010 jump table, the depletion pair (first `<= 0` sets, second `> 0` clears, via the inlined
// function_cbd50 slot test) and both 11-value requested sets of the overlay switch (overlay 0xb0 bit 4 /
// depleted) all agree. Changes: `result = interruptible; if (requested == 0x600008c) result = true;`
// (value set then overridden) is now the ternary, 453 (1793 B, was 450 at 1789 B); the raw +0x14/+0xb0
// flag tests use the named `channels[0].unknown14` / `channel_9c.unknown14`, same code. Tried:
// `bool result = true;` with the default arm dropped 483 (1785 B).
// earlier 453 (was 450): this round found no gain - retail keeps the result byte in the first argument's dead
// slot (round 85's `bool result = true;` with no default arm is the spelling that lands it there) and holds
// index*12 in EDX so the unit is re-derived for the query; ours keeps the unit in a register.
// Earlier: this round found no gain - retail keeps the pool pointer live in ECX and the data in
// ESI, rematerialises the unit pointer for the query, reloads the data from the pool and writes the
// depletion with setle into the flag slot, while ours keeps the unit in a register and initialises the
// result byte differently; the retail-shaped query joins score 330 or worse.
// Earlier: Frame eight versus twelve, requested/state ownership and result joins remain.
// Earlier 453 (was 478): frame 8 versus 12 and requested/state registers still differ.
// Predicate names 478; byte result 538; byte depleted/overlay 453; global optimization off 1195;
// merged interruptible cases 473; byte depleted alone 458; byte overlay alone 477; merged cases with bytes 456.
// Earlier 451 (was 451): frame 8 versus 12 and requested/state homes remain.
// Byte-context word/native interruptible 456/453; named channel words 453;
// size policy 827; common requested override 754 (unchanged fast preview 453).
// Second depletion accumulation 468; bitwise depletion 482.
// Earlier 452 (was 451): Frame 8 versus 12 and requested/state homes remain; default first 451, overlay depletion cases first 451, opposite predicate arms 470, first/second count scalars 451/451.
// Earlier 430 (was 453): Frame 8 versus 12 and requested/state homes remain; requested success override 430 (plain); signed-byte result 506; initialized result/unit scope 451/451; early byte overlay 533; paired allow override 434; three override groups 454.
// Frame 8 versus 12 and requested/state homes remain;
// byte result 506; byte interruptibility 453; separate overlay result 508;
// direct inner membership 486; held-index names 451 (fast control 451). Opening body retained.
// Explicit true initialization / isolated two-request override / both 450/470/470;
// overlay-time control alone/with true initialization/with override/with both 513/513/530/530; entry result with both 530.
// Frame 8 versus 12, requested/state carriers and result joins remain.
// frame 8 versus 12 and requested/state registers still differ.
// frame 8 versus 12 and requested/state homes remain.
// Frame 8 versus 12 and requested/state homes remain; default first 451, overlay depletion cases first 451, opposite predicate arms 470, first/second count scalars 451/451.
// Frame 8 versus 12 and requested/state homes remain; requested success override 430 (plain); signed-byte result 506; initialized result/unit scope 451/451; early byte overlay 533; paired allow override 434; three override groups 454.
// Byte return with byte result 482; byte return alone 450; byte return/result with Boolean overlay 482;
// with controlling field at use 482; with separate final overlay byte 482. Original Boolean interface retained.
// Native signed count/slot/both fields 450/450/450; read-only receivers alone/with count/with slots/with both
// 450 each; typed read-only inputs plus native result 554. Original record and body restored.
// Round 222: retained slot-owner 450; controlling field at both uses 450; Boolean depletion/overlay/both 482/466/482; both with retained owner/entry result 482/482; pointer-home names 450.
// Round 224: First/second/both query scopes and branch-entry output declarations 450/450/450/450;
// branch-owned status defaults alone/with first/second/both scopes 485/485/485/485. Frame eight versus
// twelve and requested/state/result homes remain.
// Round 226: Shared held-query conditional/rejection returns 450/450; native signed-byte slot 451;
// byte slot with conditional/rejection returns 451/451; ordinary inline conditional/rejection
// returns 450/450, with byte conditional result 451. Frame/request/state homes remain.
// Round 241: Complete complementary permission bool/byte/short/long 572/572/616/609;
// with complementary base interruptibility 593/593/632/619. Original body restored;
// frame eight versus twelve and requested/state/result homes remain.
// Round 220: Shared eleven-request overlay membership bool/byte/short/long through logical OR
// 641/641/633/637; conditional-result counterparts 627/627/619/623. Original body restored.
// Round 30: Complete depletion complement bool/byte/short/long 450/450/466/477; with late overlay
// complement 458/458/445/477. The short pair recovers frame twelve but gains only five (dropped).
// On that frame: true result here/at entry 445/445; entry byte/signed byte 548/548; live entry true
// default bool/byte/short/long 511/563/559/548. All statuses, defaults and lifetimes restored.
// Round 168: Complete unsigned key/controlling/held-handle domains in seven subsets
// 451/450/450/451/451/450/451; all with unsigned unit 451. Original signed domains restored.
// Round 34: Native mutable/readonly object-header bases, with repeated/retained unit-slot
// lookup inputs 487/487/487/487; the same four with complete short depletion/overlay
// complements 504/504/504/504. Original pool observations, statuses and body restored.
// Native pool bases recover frame twelve at 487; the paired short graph reserves sixteen.
// On the native pool graph, default success bool/entry-bool/byte/entry-byte
// 474/474/514/514. Original result defaults and lifetimes restored.
// Round 169: whole primary result groups 0x400076c/0x500000a/0x50000c3/0x600008c/
// 0x600008d/0x60000cc/0x700005c moved first, and the false group after the first
// interruptibility group: eight forms 450 each. Original dispatch order and body restored.
// Round 389: Plain two-held-slot traversal with long/short/word/byte indices, slot-first
// validity joins 470/494/494/523; shared validity-first joins 470/494/494/491 (fast control
// 450). Original paired queries and complete body restored; frame eight and state homes remain.
// Round 174: transposed overlay/request dispatch with bool/byte/short/long
// permission 663/725/829/792; first/second/both overlay defaults before inner
// dispatch 497/478/581; both with byte permission 545. Original graph restored;
// frame eight versus twelve and requested/state/result homes remain.
// Round 81: an object-headers local for the unit and both depletion checks 446, but the unit index then
// travels in ECX (ret 8, retail ret 0xc) and both callers lose (0x10ff40 44 -> 157, 0x111650 666 -> 673);
// with a bool depletion 480; with the slot reads through the unit 487; the headers local for the two
// checks only, after/before the unit read, 480/480; with the unit index read once through its address
// 474 (callers unchanged); that address read alone 450.
// Round 83: depletion/interruptible declared before the unit lookup 450 (same code); that with `result = true`
// at its declaration and no state-switch default 483; interruptible before depleted 463; the overlay flag
// declared with the others 493; the 0xc7070 test inverted 473.
// Round 85: retail's state default reads a true byte kept in the unit index's dead slot (`bool result =
// true;` with no default arm): that with one read of the unit index through its address 474 (1793 bytes,
// callers unchanged, frame still 8), plus an object-headers local 478; with a short depletion 506, short
// depletion and overlay 510, both with the headers local 495; the depletion written through a forceinline
// `byte *` helper 474 (same code).
// Round 209: Base-permission observation before both read-only held queries, bool/byte/short/long
// 451/451/471/473; with the early overlay observation 506/495/512/504. Short/long overlay forms
// recover frame twelve but regress to 1833/1825 bytes. Overlay moves were exact-match-only.
// Original observations, paired queries, results, dispatch and complete body restored.
// Round 243: Reused long/word/dword header ordinal and long byte offset,
// at entry 491/469/491/489 and within controlled admission 495/461/495/476.
// Original pool observations and body restored; frame/state/request/result homes remain.
// Round 115 (lane 7, fast): slot bytes read through the unit local 450 (same code); the first depletion as one
// assignment 481; `bool result = true;` without the default arm re-measured 483 (the unit index then arrives in
// EDI); `controlling` read before the control/state pointers 444 (1793 bytes, a gain of 6 only), with bool
// depleted/byte interruptible/flags declared in reverse/bool overlay 470/472/461/453; state before control 450.
// Retail 0x110ab0 re-reads g_4e0300->data for the second slot block the same way with no store in between.
// Round 273: Reused two-request primary membership bool/byte/short/long before the
// predicate call 497/497/474/472; inside dispatch 482/482/478/482. Original request
// comparisons, case results and complete body restored; frame eight versus twelve remains.
// AC460: Live true permission with complete conditional failure stores for base status,
// depletion and conditional-request families, seven subsets, then all at entry:
// 487/491/499/483/475/499/511/511. Entry unit EDI/ret 8 and both caller scores regress;
// executable differences also rise. Original result graph, defaults and body restored.
// Round 297: finite depleted/base/overlay status domains, masks 1..7,
// 481/488/488/430/485/492/492; full finite result domain 695. Overlay-only
// 430 confirmed plain at 1793 bytes, but code differences remain 424; decoded
// trailing-table differences fall 22 to 6. Table/extent-only gain rejected; all
// original statuses, body and types restored. Frame eight versus twelve remains.
// Round 305: selected real header pointer/value, mutable/readonly at entry
// 497/497/512/512 and in the held-query admission 476/476/491/491. Original live
// pool observations, statuses and dispatch restored; frame and state/request homes remain.
// Round 531: Existing object-header accessor at entry/paired slots/paired counts, seven subsets
// 450/450/450/450/450/450/450; full accessor graph with read-only receivers 450. Original body and
// includes restored; frame eight versus twelve and header/state/request homes remain.
// N331: Nullable first/second/both held-object receivers, conditional/branch producers,
// 441/441/471/441/441/471; paired Boolean depletion 457/457. NOT kept: raw 441
// raises code differences 424 -> 431, adds null guards absent from retail, and only
// improves trailing data. Frame remains eight versus twelve. Original body restored.
// Round 62 (m3 lane 10): depleted/interruptible/overlay names in six sort orders 450 each; the
// 0x600008d group as a nested requested switch 519; `requested != 0x400000c || allow` 468; the 0xc7070
// test inverted with the switch first 473; first depletion as `first != NONE && count <= 0` 481.
// Round 82 (m3 lane 12, fast): bool depleted 482 (1773 B); bool overlay interruptibility 466 (1785 B);
// `result = requested == 0x600008c || interruptible;` 477 (1773 B); overlay test re-reading the controlling
// field 450 (same code); first depletion as `first != NONE && count <= 0` 481 (1777 B). Original body restored.
// Round 39 (m3 lane 18, fast): overlay flag computed inside the controlled block 519 (1749 B); case
// 0x600008c as `result = interruptible;` then an inner switch with no default 451; the state name read
// into a local at entry 530 (1865 B); the overlay read into a local at entry 464 (1793 B, but the unit
// index then arrives in EDI); a headers local for the unit, first slot and both weapon lookups 476.
// Round 209 (m3 lane 3, fast; masked = difflib count with branch targets masked, baseline 217): retail
// also keeps the result in DL (`mov al, dl` at the exits) and re-reads `requested` from its stack slot at
// every use, where ours holds `requested` in EDI and builds the result in AL. Tried: the pool's data as a
// headers local for both weapon counts with the parameter kept on the stack as in 0x110ab0 (address local
// plus the volatile read at the 0xc7070 call; a volatile diagnostic, not keepable) 454 (1793 B, masked 212;
// the first query then re-derives the unit; callers unchanged); that with `bool result = true;` and no
// state-switch default 480 (1801 B); that
// with interruptible declared before depleted 456; the headers local with `controlling` read before the
// control/state pointers 482 (unit index in ECX, ret 8; 0x10ff40 157, 0x111650 673); `result` declared
// first 450 (same code). A local record holding the three flags (diagnostic on 0x110ab0) is scalar-replaced
// with no memory home, so retail's flag homes are not an aggregate's.
// Y561: Complete uninitialized result short/word/long/dword at original
// declaration 574/574/554/554; before lookups 574/574/554/554. NOT kept:
// all regress and grow away from retail; original Boolean result/body restored.
// N352: Actual unit/control/state record-reference families 1..7 and complete
// read-only bindings: 450 each. NOT kept: frame stays eight versus twelve,
// with 424 code differences; original pointer receivers and full body restored.
// P327: Complete base/depletion/overlay true-false result producers, masks 1/2/4/3/5/6/7,
// then all with result at entry: 465/430/450/465/465/430/465/465. NOT kept: 430
// still has 424 code differences; only table/extent improves. Original full body restored.
// Y599: Terminal first/second/both overlay decisions return directly, original/Boolean
// overlay, then both with Boolean depletion: 450/560/560/466/567/567/575/581. NOT kept:
// no verified native frame/result-join gain; original full body restored.
// Best code prefix stays 424 differences; all frames remain eight versus twelve.
// DH372: First/second held-query presence bool/byte/short/long: 450 each.
// NOT kept: ties, 424 code/22 tail differences and frame eight versus twelve.
// Original body and queries restored; state/request/result homes remain.
// P350: Allow parameter byte/signed-byte/short/word/long/dword, then unsigned request
// with bool/byte allow: 441/441/441/441/441/441/451/444. NOT kept: 430/433 code
// differences versus 424; apparent gain is table/extent only. Original Boolean contract restored.
// N389: Actual base query owns the result or the true-default producer, bool/byte/short/long:
// 450/495/574/554/490/477/540/514. NOT kept: missing frame word and state/request/result
// homes remain; original query, permission graph and full body restored.
// Round 93 (m3 lane 9, fast with all six queue functions): 0x110ab0's `&&` depletion 512 (1829 B), with a bool
// depleted 490 (1817 B); the state name read into a local at entry for the first switch 530 (1865 B); the
// overlay identifier read into a local at entry for the second switch 464 at 1793 B, but the unit index then
// arrives in EDI (0x10ff40 218, 0x111650 686); name and overlay at entry plus the `&&` depletion 594 (1905 B).
// Round 163 (m3 lane 6, fast with 0x10ff40/0x111650, controls 12/621): retail keeps depleted at +0x12 and
// interruptible's home at +0x13 (reloaded into BL around the seat lookups, which use BX), the true result in the
// unit index's slot, `requested` never in a register, state in EDI and g_4e0300 in ECX for the second lookup's
// reload of ->data; ours holds `requested` in EDI and state in ESI. `requested` read through a const pointer to it
// 453 (same code); `controlling` read first with `bool result = true;` and no default arm 483 (1785 B, unit index
// in EDI, callers 217/655), that with `requested` through the pointer 483; depleted, interruptible and the overlay
// flag as char 448 (1801 B), interruptible alone as char 448 (the whole gain; a type picked by score, five points),
// the overlay flag alone as char 453; the overlay identifier read into a local before its flag 461 (1789 B);
// interruptible assigned directly (`= (... & 0x10) != 0`) 445 plain (1793 B, callers unchanged; state moves to EDI as
// retail, but the flag becomes `mov bl, [edi + 0x14]; shr; and` where retail has `test; je; mov bl, 1`, aligned 343 ->
// 351: not kept); the overlay flag initialized directly 453; the second depletion test as nested ifs 453; the 0x600008c
// and 0x400000c ternaries as if/else 453 each; the interruptible test ahead of the two lookups 453. All restored.
// Round 149 (m3 lane 8, fast; callers 0x10ff40/0x111650 in the same run): retail stores the `true` default in the unit
// index's dead slot at entry and reloads it at the joins (0x11053a/0x11053e); the 0x400076c group's true and the 0x700005c
// group's non-0x400000c result jump there, the 0x600008d group and the inner 0x600008c switch store an immediate 1. Every
// form with `bool result = true;` makes our first pass load the unit index into EDI, so it becomes a register argument
// (0x10ff40 12 -> 217). Re-measured `bool result = true;` with no default arm 483 (1785 bytes); on it: state before
// control 483, the result declared first 483 (same code); an object-headers local for both weapon lookups 489 (1809 bytes,
// 0x10ff40 154), that also for the unit 472 (1793 bytes, 0x10ff40 154, 0x111650 596); the 0x400076c and 0x700005c arms as
// `if (requested != 0x600008c) result = interruptible;` / `if (requested == 0x400000c) result = allow;` 519 (1749 bytes).
// Round 168 (m3 lane 5, fast, callers 0x10ff40/0x111650 checked in each): kept `interruptible = (state->channels[0].
// unknown14 & 0x10) != 0;` in place of the false-then-if flag (round 163's listed 445; it drops a flag set inside a
// test): 445 at 1793 bytes, callers 12/566 unchanged, state then in EDI and the index in EBP as retail; left: ours
// gives ESI to `requested` and keeps the unit pointer, where retail keeps the pool data in ESI and index*12 in EDX
// and reloads the unit for the seat reads (the second from g_4e0300 again). The slot lookups through the existing
// unit_get_current_weapon/unit_weapon_view_get (include/unknown_1e1f20.h) 453 (same code: LTCG merges the unit load
// across views). Re-measured: `bool result = true;` with the 0x400076c/0x700005c if-arms and no default 519 (1749 B;
// retail's default reloads that byte, `jne 0x11053e`), index in EDI, 0x10ff40 217; the direct overlay flag on 445
// 445, alone 453; a headers local for the unit and both weapon lookups on 445 445 (1789 B; data ESI and the seat
// reload as retail, but the index arrives in ECX: 0x10ff40 154, 0x111650 596). On 445: the headers local for the
// entry unit only 445; for the unit and both seat reads 478 (callers 154/596); for the seat reads and the weapon
// lookups 504 (154/596); the seat bytes read through the `unit` local 445 (round 115's listed form); the flag as a
// `? true : false` ternary 445; the flag as `(bool)((state->channels[0].unknown14 >> 4) & 1)` 452.
// Round 93 (m3 lane 10, fast with 0x10ff40/0x111650, unchanged unless given; al = difflib count of aligned lines, base
// 351): the first slot byte through `unit` with the second re-derived (0x82b70's mixed form) 445 (same code); the
// 0x600008d group as `(requested == 0xc000043 || requested == 0xd000042) ? true : interruptible` 505 (1749 B), as an
// if/else 505 (same code); `control` declared at the overlay section 507 (1749 B; unit index in ECX, 0x10ff40 154,
// 0x111650 596); the weapon counts through slot_handler.h's object_get 445 (same code). Lead, exact-only (it needs one
// read of the unit index through its address, as 0x1130f0 does): `bool result = true;` with the 0x400076c/0x700005c
// groups as `if (requested != 0x600008c) result = interruptible;` / `if (requested == 0x400000c) result = allow;` and no
// default 471 (1805 B, al 214: frame 0xc and the true byte in the unit index's home as retail, callers unchanged); with
// the 0x600008d group as that if/else 486 (1769 B, al 203); with a bool depleted 498 (1757 B, al 199); with the
// interruptible flag as the if-form 539. Left there: every first-switch arm stores to the true byte's slot, where retail
// keeps the result in DL and reloads the slot only on the default edge; `requested` takes EDI (retail: memory, ECX per
// region) because retail re-derives the unit in both seat queries (index*12 kept in EDX, the pool data in ESI).
// Round 77 (m3 lane 15, fast with 0x10ff40/0x111650): `result = true;` before the state switch with the default arm
// dropped 506 (1833 B); `bool result = true;` declared just before the 0xc7070 test, no default arm, 474 (1781 B; the
// unit index becomes a register argument in ESI: 0x10ff40 208, 0x111650 638); a pool copy for the entry lookup only 445
// (same code, round 168's re-measured); the pool copy for the entry and both weapon-object lookups 482 (1805 B: frame
// 0xc, the data in ESI and the first query re-derived through a copy of ESI as in retail, but the unit index arrives in
// ECX: callers 154/596); for the two weapon-object lookups only 454 (1797 B, callers 154/596); `result = interruptible
// || requested == 0x600008c` 468 (1789 B). Body unchanged.
// P443: Shared controlling truth, complete first depletion producer, independent held outcomes,
// state/control accessors at all uses, native-use primary/overlay keys and named base query:
// 474/464/500/534/521/445/445/445. NOT kept: no native frame/result repair; original complete body and macros restored.
// P445: Actual allow receiver, shared overlay-policy dispatch, existing field-test macro,
// declared set-field view, overlay-channel receiver, single/two-request local producers and immutable controlling handle:
// 445/644/445/445/445/445/445/445. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P447: First/second signed slot arguments; first/second count decisions; overlay/allow admissions; primary and paired-overlay inner request case order:
// 445/445/445/445/445/445/445/445. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P461: Complementary controlling-absence outcome bool/char/signed-char/byte
// 474 each, short/word 451/451, long/dword 467/467. NOT kept: frame stays eight
// versus twelve and every score regresses; original handle, queries and full body restored.
// P489: Standard linear search for primary-seven, paired-two and shared overlay-eleven request sets, seven
// subsets, then binary search over the same complete sets: 493/471/683/520/723/674/739/770. NOT kept: No
// native instruction/frame equality. Original sets, switch/defaults, signed counts, status domains, field
// observations, query/provider tuples, Boolean interface and complete body restored. No decoded table-tail-
// only gain retained.
// P496: Serial held handle/slot/count workspaces in seven subsets, then all at entry:
// 445/445/445/445/445/445/445/445. NOT kept: no exact native storage/producer recovery; frame eight versus twelve and pool/state/request/result homes remain.
// Original complete executable body restored.
// P507: Entry-read control/state displacements, short/long separately and paired, then complete
// use-site address formation: 507/521/445/445/507/521/520/520. NOT kept: no native frame or
// result-home recovery; original observations, pointers and complete body restored.
// P532: Incoming-permission ownership for whole/primary/overlay/input-seeded outcomes,
// positive then complementary: 577/516/445/492/642/551/599/663. NOT kept: no native
// frame/default-byte/result-join equality; original complete body and Boolean interface restored.
// P577: Actual scalar memcpy at controlling/control displacement/state displacement/both
// displacements 445/446/446/485; first/second/both signed counts 445/445/445;
// base-channel flag word 448. NOT kept: no native frame/default/result-home
// equality; original queries, observations and complete executable body restored.
// M3 lane 14 r103 (fast with 0x110ab0/0xcbd50/0x10ff40/0x111650; none kept): the depletion pair as a forceinline helper
// shared with 0x110ab0 (first seat sets, second clears, `bool` local returned) 434 (1793 B; 0x110ab0 164 -> 334, so not
// kept; the same as a one-caller helper is match-only), with the header-array local at entry too 434 (same code), with
// the interruptible test as `if (... & 0x10) interruptible = true;` 463 (1805 B), with `bool result = true;` and no
// state-switch default 491 (1837 B), with depleted typed bool 472 (1777 B); the helper in the && form for both
// functions 484 (1817 B; 0x110ab0 164, same code).
// GA22 (19 fast trials with 0x10ff40/0x111650/0x110ab0 + 6 matched peers, control 445 at 1793/1793 B, +0x2, fr=8, al=347, mk=394, body unchanged):
// bool depleted + bool overlay_interruptible 475 (1777 B); + 0x600008d if/else 532 (1729 B; ternary 532; + if-interruptible 539);
// second seat object_get 445 (same code). With bool depleted + bool overlay_interruptible + bool result = true + no state default +
// `if (requested != 0x600008c) result = interruptible;` + `if (requested == 0x400000c) result = allow;` + 0x600008d if/else:
// 497 (1761 B, +0x3, exact fr=0xc, al=195, mk=156, callers unchanged: 0x10ff40 12, 0x111650 557, 0x110ab0 164 -- no unit_ref/volatile needed).
// On that fr=0xc base (all keeping fr=0xc, +0x3 and callers unchanged): original 0x600008d || 459 (exact 1793/1793 B, ins=473/475, al=209, mk=170);
// `if (requested != 0xc000043 && requested != 0xd000042) result = interruptible;` 460 (1793/1793 B, ins=472/475);
// ternary 0x400076c/0x700005c arms 475 (1785 B, al=201, mk=139); byte depleted 489; byte overlay_interruptible 498;
// headers reload2 515; headers in if 522; decl reorder + inline overlay_interruptible 534.
// Changing interruptible to `if (... & 0x10) interruptible = true;` drops back to fr=8 and regresses 0x10ff40 to 217 (567; unit_ref/volatile
// diag forms keep callers unchanged at 563/524/550/550, fr=8). Still blocked by requested taking EDI instead of staying in [esp+0x24]
// (pushing result from DL into [esp+0x20]) and the overlay switch staying at the end instead of joining mid-switch at 0x11053a.
// M3 lane 4 r268 (fast): interruptible as `if (... & 0x10) interruptible = true;` 453; 0x110ab0's && depletion 484,
// with that if-form 514; bool depleted with the if-form 477; interruptible declared before depleted 469; the shared
// depletion helpers measured with 0x110ab0 (its note) 580/597/573. Body unchanged.
// M3 lane 3 r325 (fast with 0x10ff40/0x111650/0x110ab0, controls 12/557/164; al = aligned count, base 351): why the
// headers-local forms lose the stack convention: with the pool's data in a local for the entry unit and both weapon
// lookups, the unit index's candidate ranks below it and takes ECX (its preference from the 0xc7070 call) because ECX is
// free; retail holds the pool global's pointer value in ECX from the entry to the second seat query (`mov ecx, [ecx +
// 0x44]` there), which leaves the index EBP and the stack. So the convention follows the second query's real re-read.
// What gives that re-read (diagnostic, not keepable): one store through a heap pointer ahead of each query, on the
// headers local, reproduces both retail queries exactly (the pool's data read again through the kept pool pointer, the
// unit re-derived, BX for the slot, index*12 kept in EDX, the weapon lookups through the headers local): 514 at 1837 B
// with the two extra stores; the store ahead of the second query only 499 (1825 B), without the headers local 496
// (1833 B, callers unchanged). So retail's stores to the flag bytes count as stores through an unresolved pointer when
// loads are merged; its first re-read is then forwarded from ESI (`mov eax, esi`), the second is after a join.
// Not the cause (same code as the body unless given): the depletion written through a pointer local or a reference
// local to it; through a forceinline helper holding both queries and writing through `byte *` (with and without the
// headers passed in); the flag's address passed to an out-of-line call at the end, alone and with interruptible's; the
// two flags as members of a local record, direct and through a pointer to it. The flag's address stored in a global
// (truly escaped) 471, on the headers local 475 (1817 B): the second query then re-derives the unit, but through the
// headers local, with no re-read of the pool's data. The two flags as a two-byte local array 472 (1801 B, al 335: the
// first stays in memory, the unit is still shared). A static or inline (not forced) out-pointer helper is called, not
// expanded: both queries 589 (1677 B), with the headers passed 560 (1701 B), the whole controlled block with both flags
// 483 (1777 B). Re-measured: the entry-true result with if-arms and no default 470 (1805 B, al 219), with bool
// depleted/overlay flags 459 (1793 B, al 212); the headers local alone 445 (1789 B, al 335, 0x10ff40 154), with the
// entry-true form 504 (1761 B, al 331).
// Second diagnostic (not keepable: it changes 0xcbd50, a contributor's function, and uses a made-up one-pointer record):
// with nothing stored between the two queries in 0x110ab0 (its depletion is set in BL), the re-reads are not a kill but
// reads the optimizer does not merge. The pool's data read through a by-value one-pointer accessor inside 0xcbd50's
// unit lookup: 0x110ab0 366 at 1319 B but aligned 132 -> 88 (four pushes, the data in EBP, the flag homes at +0x12/
// +0x13 as retail, each query re-deriving the unit), this function 504 (al 340), 0xcbd50 itself 8 (its registers
// rotate). The same accessor at this function's two slot reads only 505 (1833 B: the slot read re-derives, the helper's
// weapon read still shares the entry unit); in both places 500, 0x110ab0 384 (al 120). Retail's one re-derived unit per
// query serves both the slot read and the helper's weapon read, and it keeps the pool global's pointer value in a
// register across both, so the unmerged read is of the pool's data only and is shared by caller and helper.
// The two flags as members of a local object with the two queries in a forceinline member function writing the
// depletion 445 (same code; with the headers passed 445 at 1789 B as the headers local alone); the same member function
// not forced is called, not expanded, 560 (1701 B).
// M3 lane 16 r208 (fast screen with 0x10ff40 (12) and 0x111650 (557); control 445): `state` declared ahead of
// `control` 445 and `bool result;` declared first 445 (same code each); both seat queries through a new forceinline
// (unit index, hand) helper over 0xcbd50 445 (same code: the expanded helper's lookups still merge with the entry's);
// `interruptible` without an initialiser, set false in an else arm of the controlling test 464 (1789 B; 0x10ff40 217);
// the 0x400076c group as `requested == 0x600008c || interruptible` 475 (1773 B). Body unchanged.
// M3 lane 8 r258 (fast screen with 0x10ff40 (12), 0x111650 (557), 0x110ab0 (164) and 0xcbd50 MATCH; control 445,
// 337 rows when the two listings are aligned; counts below are positional / aligned rows). Reading of retail's two
// seat queries: the caller's own lookups (entry unit, both weapon objects) share one read of the pool's data in ESI;
// the first expanded 0xcbd50 lookup copies it (`mov eax, esi`) and re-derives the unit, the second re-reads the data
// through the pool pointer kept in ECX and re-derives the unit again; the slot takes BX in the first query, so the
// base flag is homed at +0x13 and reloaded into BL. Retail clears BL again for the overlay flag. Forms: the base flag
// reused for the overlay phase (no separate overlay local) 455 / 390; that with the base flag set by an `if` 458 / 385
// (1789 B); that with `bool result = true;` and no default arm in the state switch 487 / 259 (1781 B; the unit index
// becomes a register argument, 0x10ff40 217, 0x111650 540); the reused flag with `bool result = true;` and no default
// arm 498 / 220 (1833 B: frame 0xc and the true byte in the unit index's home as retail, callers unchanged, but
// every result is stored to that byte where retail keeps DL); the if-form, entry-true result and a bool depleted
// 503 / 257 (1765 B, 0x10ff40 217); the reused flag with a bool depleted 475 / 390 (1777 B). BLOCKED-BY 0xcbd50: our
// build merges the second query's pool read with the entry's, retail's is a separate read through the kept pool
// pointer, and that is what leaves `requested` in memory and the result in DL.
// M3 lane 2 r174 (fast screens with 0x10ff40 (12), 0x111650 (557), 0x110ab0 (164) and 0xcbd50 MATCH; control 445, aligned
// 337). Forms: both slot reads through the entry's unit pointer 445 (same code); `interruptible` set by retail's
// `if (... & 0x10) interruptible = true;` at the top of the controlling block 453 (aligned 340); `bool result = true;`
// at the declaration with the default arm kept 445 (same code); the slot reads through the unit pointer with that
// interruptible form 453; that interruptible form with `result = true` 453. Still BLOCKED-BY 0xcbd50 (the two queries'
// lookups merge with the entry's).
// M3 lane 5 r271 (reduced-image screens with 0x10ff40 (12), 0x111650 (557), 0x110ab0 (164) and 0xcbd50 MATCH; control 445,
// aligned 351). Retail re-derives the unit once per seat query and reads both the seat's slot and the weapon through it.
// Forms: `depleted` alone declared ahead of the unit pointer 445 (same code); `interruptible` alone declared there 469
// (1801 B); `controlling` read right after the unit pointer, ahead of control and state 464 (1797 B); the second query's
// test nested (`if (second != NONE) { if (... > 0) ... }`) 445 (same code); the plain `interruptible` assignment at the top
// of the controlling block 446. Still BLOCKED-BY 0xcbd50. Body unchanged.
// M3 lane 16 r219 (fast screen with 0x110ab0/0x10ff40/0x111650/0xcbd50; control 445, aligned 336): the controlling field
// tested in place at both tests (no local) 445; `byte overlay_interruptible` declared with the other flags at the top 500
// (1765 B); `long first, second;` declared at the top 445; both slot reads through one `byte *` to the unit looked up
// inside the controlling block 445; the overlay flag initialised directly, re-measured, 445; `result = interruptible;`
// ahead of `if (!function_0c7070(unit_index))` with no else arm 519 (1737 B, aligned 259; 0x10ff40 12 -> 208). The 445s
// are the same code. Retail returns the depletion and overlay bytes as `mov al, dl` with no `setne` (bool-typed in
// retail); ours tests the byte flags. Still BLOCKED-BY 0xcbd50. Body unchanged.
// M3 lane 1 r197 (fast screen with 0x110ab0/0xcbd50/0x10ff40/0x111650; control 445, masked aligned 213). Retail's head
// is 0x110ab0's: the pool kept in ECX for the second query's data reload, the first query copying the data (ESI) and
// re-reading the unit, the second through the global (0x110ab0's note has the cause: 0xc9d00's pool-copy query). That
// structure here (an entry pool copy for the unit and both weapon objects, the first query through its own block pool
// copy, the second as main's 0xcbd50 call): 494 (1817 B; LTCG then passes the unit index in ECX straight through to
// 0xc7070, and 0x10ff40 rises 12 -> 154), the same with the first query as a file-local `__forceinline` helper 494, with
// the interruptibility as `if (... & 0x10) interruptible = true;` 503 (1829 B), plus `bool result = true;` 503 (same
// code). Keeping the argument on the stack: the 0xc7070 argument read through a parameter pointer 486 (1821 B, masked
// aligned 197: the entry and both queries become retail's apart from the pool and parameter registers and the frame),
// as a volatile read 473 (1813 B; diagnostic, reverted). 0x10ff40 back to 12 on both. Body unchanged.
// A two-slot walk with per-hand or common positive-count updates scored 454/454. Tracking primary exhaustion
// and secondary readiness separately scored 501. Collecting both handles before separate tests, a joint
// predicate, or a ready-slot search scored 523/521/524. Stopping at the first usable weapon scored 461 at
// 1793 bytes with the retail 0xc frame, but the unit arrives in EAX. Resolving overlay overrides before the
// primary fallback with returns or a switch default scored 536/506. The opening frame is still 0x08.
// M3 lane GD r9 (14 fast trials with 0x10ff40/0x111650/0x110ab0/0xcbd50 + 8 matched peers, all 9 matched peers MATCH
// except the && depletion form; control 445 at 1793/1793 B, +0x2, fr=8): on the fr=0xc caller-preserving base (bool
// depleted/overlay_interruptible, bool result = true, no state default, if-arms for 0x400076c/0x700005c), direct bool
// `overlay_interruptible = controlling != NONE && (control->channel_9c.unknown14 & 0x10) != 0` 459 (1793/1793 B, +0x3,
// fr=0xc, callers unchanged, drops the flag-set-in-test); nested `switch (requested)` for 0x600008d 497 (1761 B, +0x3,
// fr=0xc; with direct bool overlay_interruptible 497; on main's 445 base 505); reversed `if (!function_0c7070)` 480 (on
// main 471); merged interruptible cases 467 (on main 450); 0x600008c cases breaking without `result = true` 497; direct
// returns in the overlay switch 577 (1685 B); both hand slots via `unit` 459 (1793 B); single-expression && depletion
// 472 (fr=0x10, 0x10ff40 220); interruptible declared/computed first 504; combo (0x600008d switch + reversed 0xc7070 +
// direct overlay bool) 496. Still BLOCKED-BY 0xcbd50 (contributor-owned). Body unchanged.
// M3 lane 8 r280 (fast screen with 0x10ff40 and 0x111650, both unchanged; control 445, aligned 217 by a difflib count
// over the listing). Retail holds `requested` in no register (each arm re-reads it from the stack) because ESI keeps
// the pool's data from the entry through both weapon queries; only the pool-copy head (round 197's k4: entry pool
// copy, the first query written out over its own pool copy, the 0xc7070 argument read through a parameter pointer;
// match-only forms) gives that. k4 re-measured 486 (1821 B, aligned 200); on it: the result preset true with the
// default arm dropped 488 (1825 B, aligned 172), the overlay flag as one direct bool 480 (aligned 197), both 484,
// those plus `bool depleted` 483, the preset with the interruptibility set by an `if` and `bool depleted` 461 (1825
// B, aligned 159; held as a patch). Left on the 461: the pool and the unit index trade ECX and EBP at entry, the
// control and controlling homes are swapped, the result stays in its home across the state switch (retail: DL at
// the join, the true default read from the first argument's slot), and the switch is 32 B longer. The shared
// current-weapon helper given a pool copy (one or two lookups) does not help here: 445 either way, and it costs
// 0xe5bc0 its match (126; retail merges that helper's unit load with the caller's lookup there). Body unchanged.
// M3 lane 8 r282 (H2M_FAST with 0x110ab0/0xcbd50/0x10ff40/0x111650; control 445, aligned 337 by this round's row
// count). The weapon-in-hand routine of 0x110ab0's new lead (`__forceinline`, its own pool copy) for both weapon
// queries here: alone 494 (1817 B, aligned 305; 0x10ff40 MATCH -> 145); with round 280's parameter read through its
// address for the 0xc7070 call 486 (1821 B; 0x10ff40 MATCH again); plus the result preset true, no default arm,
// `bool depleted` and the interruptibility set by an `if` 461 (1825 B, aligned 202); the same with an entry pool
// copy for the weapon reads 461 (same code); with the overlay flag as one direct `bool` expression 463. No form
// with the routine comes back to retail's 1793 B, so the queries' spelling is not what is left here. Body unchanged.
// M3 lane 14 r205 (fast screen with 0x10ff40 and 0x111650; control 445, 333 rows aligned with stack offsets masked):
// the overlay flag's two tests nested 445 (same code); the 0x600008d group with `interruptible` first in its `||` 445
// (aligned 332); the second weapon's clear tested as `!(count <= 0)` 445 (same code); the 0x700005c group's ternary
// arms swapped on `!= 0x400000c` 456 (1797 B); the state switch's default arm ahead of the false group 445 (same code).
// Body unchanged.
// M3 lane 16 r241 (fast screen with 0x10ff40, 0x111650, 0x110ab0 and 0xcbd50; control 445). Round 280's 461 lead
// re-measured 461 (1825 B). The result's web fails and is split; its last piece covers the overlay phase and still fails
// (30 overlay blocks where it is live and unreferenced), so every arm stores the result to the unit index's dead slot
// where retail keeps it in DL and reloads the slot only on the two true edges; `requested` then gets EDX (retail ECX)
// because the overlay flag takes ECX first. On the lead: the 0x400076c group as `if (requested != 0x600008c) result =
// interruptible;` 433 (1789 B; held as a patch, match-only); the 0x700005c group as `if (requested == 0x400000c)
// result = allow;` 461 (same code); both 433 (same code); both with the overlay flag typed bool 435; on the 433 the
// overlay flag replaced by `interruptible` reset and set again 435, `byte depleted` 439 (1801 B), both 433 (1797 B,
// the result still in memory). Still BLOCKED-BY 0xcbd50. Body unchanged.
// M3 lane 15 r202 (fast screen with 0x110ab0, 0x10ff40 and 0x111650; control 445): both queries through the
// pool-taking hand routine of 0x110ab0's note (a pool copy per query) 494 (1817 B; 0x10ff40 MATCH -> 145: the unit
// index is then passed in a register); with `bool result = true;`, no default arm, `bool depleted` and the
// interruptibility set by an `if` 500 (1821 B); the routine form with the 0xc7070 argument read through a parameter
// pointer (volatile) 473 (1813 B, 0x10ff40 MATCH), with the preset forms too 493 (1813 B), that read plain 461 (1825
// B, round 280's lead shape). Body unchanged.
// M3 lane GC r21 (14 compiled untried fast trials with 0xcbd50 and 0x10ff40 MATCH unless noted, 0x111650 557, 0x110ab0
// 164; control 445 at 1793/1793 B, +0x2, fr=8, off=401, mk=195; body unchanged): on main's 445 base, 0x600008d ternary
// 505 (1749 B, off=390, mk=183), 0x600008d if/else 505, 0x400076c if/else 458, 0x700005c if/else 445 (same code), all
// three 508, `overlay_name` local 445, `state_name` local 445, empty `default: break;` with `bool result = true` 505
// (1841 B, fr=0xc, off=294), no `unit` local 452 (1797 B; 0x10ff40 145). On the fr=0xc caller-preserving base (`bool
// result = true`, `bool depleted`, no default, if-arms for 0x400076c/0x700005c): reusing `interruptible` for the
// overlay phase 459 (1793 B, +0x3, off=287, mk=170, 0x10ff40 MATCH), + 0x600008d ternary 497 (1761 B, off=273, mk=159;
// same without reuse), nested overlay `if` + 0x600008d `if` 460 (1793 B, off=288), `state_name` + `overlay_name` locals
// 459 (same code). Still BLOCKED-BY 0xcbd50. Body unchanged.
// @retail 0x1103a0
bool __stdcall function_1103a0(long unit_index, long requested, bool allow)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long controlling = unit->field_13c;
	bool result;
	byte depleted = false;
	bool interruptible = false;
	if (controlling != NONE)
	{
		long first = function_cbd50(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x212));
		if (first != NONE)
			depleted = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		long second = function_cbd50(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x213));
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			depleted = false;
		interruptible = (state->channels[0].unknown14 & 0x10) != 0;
	}
	if (function_0c7070(unit_index))
		result = interruptible;
	else
	{
		switch (state->unknown7c)
		{
		case 0x400004a:
		case 0xe0000c2:
			result = interruptible;
			break;
		case 0x400076c:
		case 0x400076d:
		case 0x5000768:
		case 0x5000769:
		case 0x500076a:
		case 0x500076b:
		case 0x600005f:
		case 0x700002c:
		case 0x7000543:
		case 0x700076e:
		case 0x800076f:
		case 0xa00003e:
		case 0xa00022d:
		case 0xa000767:
		case 0xb00022e:
		case 0xd000021:
		case 0xd00002b:
		case 0xd00022c:
		case 0xe00002a:
		case 0xe0000c3:
		case 0x1000006c:
			result = requested == 0x600008c ? true : interruptible;
			break;
		case 0x500000a:
		case 0x5000024:
		case 0xa000040:
		case 0xa0005b9:
		case 0xb0005b2:
		case 0xc000073:
		case 0xc000075:
		case 0xc000077:
		case 0xc0006b3:
		case 0xc0006cd:
		case 0xe000038:
		case 0xe00067d:
		case 0x11000074:
		case 0x11000076:
		case 0x140005b3:
			result = depleted;
			break;
		case 0x50000c3:
		case 0x80000c4:
			result = interruptible;
			break;
		case 0x600008c:
			switch (requested)
			{
			case 0x600008d: case 0x600008e: case 0x900001f: case 0x9000020: case 0x90006b2:
			case 0xc000043: case 0xd000042:
				result = true;
				break;
			default:
				result = interruptible;
				break;
			}
			break;
		case 0x600008d:
		case 0x600008e:
		case 0xc000043:
		case 0xd000042:
			result = requested == 0xc000043 || requested == 0xd000042 || interruptible;
			break;
		case 0x60000cc:
		case 0x60000cd:
		case 0x60006ac:
		case 0x9000011:
		case 0x9000012:
		case 0x90006b2:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case 0xb00002e:
			result = interruptible;
			break;
		case 0x700005c:
		case 0x700005d:
		case 0x800061e:
		case 0x900000e:
		case 0xa00000f:
			result = requested == 0x400000c ? allow : true;
			break;
		case 0x800001c:
		case 0xa00001d:
		case 0xb0005b8:
		case 0xc0005b7:
		case 0xe00003b:
		case 0xf00003a:
			result = false;
			break;
		default:
			result = true;
			break;
		}
	}
	byte overlay_interruptible = false;
	if (controlling != NONE && (control->channel_9c.unknown14 & 0x10))
		overlay_interruptible = true;
	switch (control->channel_9c.unknown08)
	{
	case 0xa00022d:
	case 0xb00022e:
	case 0xd00022c:
		switch (requested)
		{
		case 0x400000c:
		case 0x600008c:
		case 0x900000e:
		case 0x9000015:
		case 0x9000016:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xa000014:
		case 0xa000017:
			result = true;
			break;
		default:
			result = overlay_interruptible;
			break;
		}
		break;
	case 0x500000a:
	case 0xa000040:
	case 0xa0005b9:
	case 0xb0005b2:
	case 0xc000073:
	case 0xc000075:
	case 0xc000077:
	case 0xc0006b3:
	case 0xc0006cd:
	case 0xd000021:
	case 0xe000038:
	case 0xe00067d:
	case 0x1000006c:
	case 0x11000074:
	case 0x11000076:
	case 0x140005b3:
		switch (requested)
		{
		case 0x400000c:
		case 0x600008c:
		case 0x900000e:
		case 0x9000015:
		case 0x9000016:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xa000014:
		case 0xa000017:
			result = true;
			break;
		default:
			result = depleted;
			break;
		}
		break;
	}
	return result;
}

extern point2f *g_4687c4;
struct s_unit_seat_definition;
s_unit_seat_definition *function_c8fc0(long unit_index);
bool unit_animation_control_channel_playing(long object_index);
void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
vector2f *function_11df30(vector2f *angles, vector3f const *v);

PRIVATE __forceinline void bounds_112070(s_aiming_screen const *screen, real *bounds)
{
	bounds[0] = 0.0f - screen->right_frame_count * screen->right_yaw_per_frame;
	bounds[1] = screen->left_frame_count * screen->left_yaw_per_frame;
	bounds[2] = 0.0f - screen->down_frame_count * screen->down_pitch_per_frame;
	bounds[3] = screen->up_frame_count * screen->up_pitch_per_frame;
}

PRIVATE __forceinline void project_112070(transform4x3f const *matrix, vector3f const *v, vector3f *result)
{
	vector3f input_direction = *v;
	result->i = matrix->forward.k * input_direction.k + matrix->forward.j * input_direction.j + matrix->forward.i * input_direction.i;
	result->j = matrix->left.k * input_direction.k + matrix->left.j * input_direction.j + matrix->left.i * input_direction.i;
	result->k = matrix->up.k * input_direction.k + matrix->up.j * input_direction.j + matrix->up.i * input_direction.i;
}

// MiniMax C (11-16): no new form, no lower score (776): the first difference is still the frame - 0xcc against retail's 0xd4 - so every stack home sits eight bytes below retail's; the unit and the state are still in the opposite registers and the first angle conversion is still expanded here where retail calls out of line.
// MiniMax I (11-16): no new form, no lower score (776): the first difference is still the frame - 0xcc against
// retail's 0xd4 - so every stack home sits eight bytes below retail's; the locals the body declares account for
// only 0xcc, and the eight missing bytes would have to come from a local the body never reads.
// MiniMax S (11-14): no new form, no lower score (776): the body is 3418 bytes against retail's 3403 and our frame is 0xcc against retail's 0xd4, the unit and the state are in the opposite registers, the first angle conversion is expanded here and called out of line in retail, and retail's prologue still holds a chain of otherwise unused tag loads that ours does not have; the entry-default spelling that would take 0x1103a0's frame to retail's shape costs 0x10ff40 its 12.
// MiniMax A (11-13): no new form, no lower score (776); our frame is still 0xcc against retail's 0xd4, the
// first angle is still expanded where retail calls out of line, and retail's prologue chain of otherwise
// unused tag loads is still missing.
// MiniMax H (11-13): no new form, no lower score (776); the frame is short of retail's 0xd4, the unit and the state are in the opposite registers, the first angle conversion is a call here and expanded in retail, and retail does an extra model-linked lookup.
// MiniMax A (11-14): no new form, no lower score (776): the frame is still 0xcc against retail's 0xd4 and
// retail's prologue still holds the lookup chain this build lacks (the definition's model tag at +0x38 and
// that tag's bytes), so every stack home sits below retail's.
// m3 lane 5 r185 (fast with 0x10ff40/0x111650/0x1103a0; call lists compared): the overlay id as `c_type_709360 const &`
// 837 (3403 bytes by accident: frame 0xc8, calls unchanged); that in a `for` loop 884 (3346 B); the ratios through a
// `real const *` to unit+0x288 indexed per iteration 847 (3391 B), with the const reference id 862 (3379 B); `short i`
// 776 (same code); the id test as `control->overlays[i].index != NONE` with the id copied inside, as a `for` 873 (3337 B:
// the first 0x11df30 is then inlined as retail, but channel_play is still expanded in the loop) and as the do-loop 842
// (3389 B, call list unchanged); with `control->overlays[i]` passed straight to channel_play (no id local) as a `for`
// 884 (3346 B: first 0x11df30 inlined, channel_play still expanded) and as the do-loop 837 (3403 B, calls unchanged).
// The two inline decisions still do not move together.
// MiniMax R (11-15): no new form, no lower score (776): re-measured; the frame is still 0xcc against
// retail's 0xd4, the first angle expansion still differs and retail's prologue still holds the lookup chain
// ours does not have, so the body stands.
// MiniMax R (11-16): no new form, no lower score (776): the body is 15 bytes longer than retail's 3403 and the frame is 0xd4 against retail's 0xcc, so every slot sits eight bytes off; retail's first angle is expanded out of line where ours computes it in place.
// score 739 (was 755): frame 0xd8 versus 0xd4 and first angle expansion remain; retail calls channel_play
// MiniMax D (11-11): no new form, no lower score (776); the frame is still 0xcc against retail's 0xd4, and
// retail's prologue still holds the lookup chain ours does not have: the unit's definition index, then the
// definition's model tag at +0x38, then that tag's bytes, then +4 and one more tag, all stored into a frame
// slot that is overwritten before any read. Writing that chain out in the source only produces the dead
// store the compiler drops (the earlier round's unused-local form was eliminated as well), and the eight
// missing frame bytes are the same ones the earlier rounds' angle and overlay forms could not recover.
// MiniMax E (11-11): no new form, no lower score (776); retail's frame is 0xcc bytes where ours is 0xd4 and its
// first angle is expanded out of line, so every stack slot sits eight bytes off.
// MiniMax C (11-11): no new form, no lower score (776); the loop's channel play is still expanded two levels where retail calls 0x1cb490 out of line.
// (0x1cb490) out of line at five sites and expands only the final animation_10c start, ours expands the
// overlay loop's call. At entry retail also loads an otherwise unused render-model tag into a stack slot.
// Earlier at 790: frame 0xcc versus 0xd4 and first angle expansion remain. At entry retail also
// frame 0xcc/0xd4 and first angle/overlay inline allocation remain.
// Earlier: frame 0xcc versus 0xd4 and first angle expansion remain. At entry retail also
// frame 0xcc versus 0xd4 and first angle expansion remain. At entry retail also
// frame 0xcc versus 0xd4 and first angle/overlay inline allocation remain.
// frame 0xcc versus 0xd4 and first angle expansion remain. At entry retail also
// frame 0xcc versus 0xd4 and first angle expansion remain.
// computes the graph of the definition's +0x38 tag (+4) into a frame slot that is overwritten before any
// read (about 30 bytes ours lacks); retail keeps `active` in a stack byte cleared by a conditional store,
// computes the centred test once with x87 fabs before the blend block, copies the default angles as a
// struct and duplicates the seat-weight call setup in both arms. 0x1c6470 takes graph in ECX in
// both builds; its save placement and store scheduling still differ at the four calls.
// Tried: depth zero 1428, depth one 833, projection inline 833, bounds inline 1055, native centered 834,
// separate secondary activity 833; two inline levels 833, sequential channel construction 833, activity
// byte 833, short overlay counter 833, channels before curve weights 833; seat-weight branches 874,
// overlay pointer countdown 863, refreshed object 833, direct bounds fallback 859, size preference 1557,
// object pointer name 833, control-first declaration 833; primary direction snapshot 863; secondary 829
// (a one-use copy); both 865; native initial angles 848; centered predicate after channel preparation
// 871; partial j/k inputs 919; partial i input 899; early screen pointers 934; named state predicate 873;
// unsigned counter 879; direct eligibility accumulation 875 (kept then); state-guard accumulation 892;
// entry blend channels 1057; yaw/pitch values 875; centered tests at use 866; early blend products 853;
// whole projection output 880; centered tests plus early products 841; native projection return 889
// (frame 0xd4); float bound fields 841; byte overlay ordinal 841; joined bound receiver 912; named blend
// scalars 841; native projection inputs by value 1112; native projection output reference 841; native
// bounds-screen reference 841; signed-word activity 844; readonly retained tag 841; shared dot products
// with basis/direction first 841/841; uniform running projection sums 841; output-first 841; native
// input references 841; references plus output-first 841; running sums plus output-first/references
// 841/841. Round 181: direction input value/native copy 810/810; basis values/native copies 1067/1073;
// all native input copies 1125; direction/basis/all value inputs with vector return 900/1181/1166;
// direction copied once inside projection retained (810). Round 171: uniform named k/j/i product subsets
// all 810; uniform first k+j row sums 810. Round 188: immutable direction 810; ordinary inline 1151;
// complete result publication 900 (frame 0xd4); pointer result 810; direction/basis/all input
// references 810; output-first 810; row orders ikj/jik/jki/kij/kji 810/829/829/839/840; uniform k/j/all
// product operand order 810. Round 75: entry pointers in retail's load order 810; separate second
// projection vector 830; default angles copied as a struct 826; `active` cleared by a conditional
// assignment 884 (3358 bytes, aligned 846 -> 622); that plus the centred test as a named bool 875
// (aligned 584).
// Round 187: basis matrix 807; matrix/shared cross 858; matrix pointer/reference/value
// inputs 807/807/842; aggregate/member basis copies 1102/1102; matrix reference/shared
// cross 851. The three-count gain is dropped; original independent vectors restored.
// Round 7: graph looked up right after the state 805 (kept); with the final flags as a ternary 804;
// final test with its arms swapped 810; activity as a logical and 849; a fresh object pointer for the
// final test 810; definition first 810; definition before control 805; channel tests through a
// pointer helper 838; overlay ratio clamp as a ternary 805. Retail inlines the first 0x11df30 call
// and reads the projection input from the object in place.
// Round 26 (lane 9): ours inlines 0x1cb490 (and 0x1cb410 below it) in the overlay loop, where retail
// calls 0x1cb490 and inlines the first 0x11df30 instead (an inliner budget trade; 0x1cb490 can't be
// noinline: matched 0x105e80/0x1ccae0 inline it). Unused model-tag local for retail's dead entry
// lookup 805 (eliminated); ratio as 0.5f + x * 0.5f, x / 2.0f + 0.5f, (x + 1.0f) / 2.0f, 0.5f * x + 0.5f
// 805 each (all compile to (x + 1) * 0.5; retail multiplies first); overlay loop as a for 875 (3338
// bytes: the first 0x11df30 is then inlined as in retail, 0x1cb490 still inlined in the loop);
// `++i < 3` / short index 805/805; `active` declared at the top of the aiming block 805.
// Round 237: Native real bound fields/array-reference/screen-reference 805/805/805; screen
// value/native copy/typed copy/const copy 1003 each; native remote box fields 805. Original
// fields, helper inputs and outputs restored.
// Complementary activity across both aim stages, bool/byte/signed-byte/short at the
// original declaration 850/850/850/824; constant entry initialization 850/850/850/836.
// Original activity, input snapshots, helper boundaries and all smoothing values restored.
// Round 210: Animation-ID fields at every use: overlay/primary pair/secondary 867/863/833;
// overlay-primary/overlay-secondary/primary-secondary/all 879/857/856/874;
// graph at every use 873. Original ID ownership and all executable source restored.
// Round 380: on the complete-direction/early-graph body, Boolean definition bit 11/10/both
// 835/838/830; early two-use centered bool alone/with bit 11/with bit 10/both
// 858/854/859/790; combined byte predicate 790. Keep the Boolean combined form,
// plain confirmed at 790 (3386/3403); original floating grouping and all call roles retained.
// Round 258: Eight consistent basis/output formal orders at the existing projection boundary all
// 790. Original helper contract and both calls restored; frame 0xcc versus 0xd4 and first
// conversion expansion remain.
// Round 386: shared projected-vector setter/direction memcpy/both 790/790/790;
// default-angle memcpy alone/with setter/with direction/all 856/856/856/856;
// all with ordinary projection inline 1165. Original bodies and copies restored.
// Round 168: Native unit direction/ratio/weight fields in seven subsets and all with side bytes
// 790 each; on the newer flag/center graph, plain overlay for 882, with native default angles
// 911, with conditional activity clear 901, with both 897. Original body and records restored.
// Round 184: Complete aiming flag word/native tag value/encoded byte/separate predicates at entry
// 855/836/877/857; after persistent samples 848/880/867/850. Original live flags, native direction
// copy, helpers, arithmetic and call roles restored.
// Round 393: native external sample-channel references in seven subsets
// 793/793/839/790/793/793/839; all with scratch construction at first use 841. Original body restored.
// Round 172: complete bounds value return, field construction with pointer/reference/value
// screen inputs 1027/1027/1123; aggregate construction 1027/1027/1123;
// ordinary inline field/aggregate returns 1010/1010. Frame 0xcc remains;
// original bounds helper, direction snapshot and all consumers restored.
// Round 400: Actual bounds outputs as four-real reference/pointer, native interval pair and
// separate yaw/pitch intervals 790/790/790/790; each output-first
// 790/790/790/790. Original output contract and every arithmetic tree restored.
// Round 269: Existing projection boundary includes the angle-conversion call,
// caller pointer/reference, private vector and native angle value: forced
// 928/928/961/933; ordinary inline 1180/1180/1184/1230. Original two helpers,
// separate conversion calls, direction snapshot and complete body restored.
// DL176: Independent ID/ratio cursors and paired indexed traversal 882/882/903; ID-end with
// indexed ratio 897; paired ID-end/ratio-end 889/861; paired short/word ordinal 903/903. Original
// indexed do-loop, all input observations, helpers and complete body restored; frame and first-
// angle/overlay expansion remain.
// Staged side cross, overlap-safe direction, both, overlap-safe default angles, side/angles,
// direction/angles, all, then all with independent secondary projection: 820/842/824/891/847/892/869/882.
// Original body, complete input capture, helper and includes restored.
// Round 81: retail calls 0x11df30 once (its first use inlined), ours twice; every other callee's count
// agrees. The whole body in a helper the stdcall entry calls: static inline 4236 (kept out of line),
// forceinline 790 (same code), inline 4236; only the part after the overlay-flag clear in a helper:
// static inline 3727, forceinline 913.
// Round 83: the final slot test inverted with its arms swapped 790 (same code; retail lays the then-arm
// first); the relative angles declared with the defaults 790; the scratch channel declared first 801; the
// two aiming channels at the aiming block's top 789; the graph looked up after the definition 795.
// Round 85: the body in a forceinline helper taking the render model as an unused parameter 790 (same
// code); the overlay loop as `while` 790 (same code), as `for` with the play call under its own `if` 882,
// the play call under its own `if` in the do-loop 790 (same code), a `for` that skips empty ids with
// `continue` 882.
// Round 209: Main/blend-pair/all native channel value construction 790/790/790; immutable repeated
// curve values alone/main/pair/all 790 each; all with immutable animation IDs 790. Complete
// comparison listings unchanged. Original constructors, helpers, inputs and float grouping
// restored; frame 0xcc versus 0xd4 and first-angle/overlay expansion remain.
// Round 243: Complete two-use center predicate byte/short/long/dword storage
// 790/848/786/786; complementary bool/byte/short/long 844/844/836/831. Long/dword gain
// only four at 3392 bytes and are dropped. Original predicate, helper and complete body restored.
// Round 115 (lane 7, fast; aligned = difflib count, 584 at 790): the overlay ratio as the product then
// `ratio += 0.5f` 859 (retail's mulss/addss on one 0.5 register, aligned 577); the overlay `for` loop
// re-measured 882 (first 0x11df30 inlined as in retail, frame 0xc8), with that ratio 867; the projection
// reading its input in place 833 (3403 bytes, aligned 573), with the for loop 922, with the ratio 848; the
// projection's copy written field by field 911 (aligned 561), with the for loop 856 (aligned 542: the
// projection is then SSE in place as in retail), copy orders k,j,i / j,k,i with the for loop 859/857.
// Retail's frame also holds unreferenced bytes at +0x28, +0x70 and +0x98..+0xa3 (after the basis vectors).
// Round 273: Repeated native slot receivers 4/3/0, pairs 4-3/4-0/3-0, all and
// all declared at entry 790/796/793/796/793/799/799/796. Original receiver expressions,
// native direction copy, helpers and body restored; frame 0xcc versus 0xd4 remains.
// Round 305: paired pitch/yaw comparison values, bool logical/bitwise in both orders
// 854/828/824/825; byte equivalents 854/828/825/826. Original combined predicate,
// complete direction capture, helpers and body restored; frame and first-angle expansion remain.
// AC460: Both blend products inside the positive-weight admission, canonical activity
// bool/byte/short/long 881/881/857/861; both products inside the two-screen admission
// 881/881/857/861. Original product lifetimes, activity and complete body restored.
// M292: Exhaustive nonempty screen cases both/first, both/second, first/both, second/both, with
// original/direct bounds fallback:
// 853/886/859/858/856/894/861/861. Original executable body restored.
// Y522: Primary/secondary converter-output transfer modes 01/02/10/11/12/20/21/22
// 790/824/840/840/846/838/838/849; complete native component transfers and returned-value snapshots.
// Mixed primary transfer/secondary value reaches frame 0xd4 at 846, first +0x23, but regresses.
// Original escaped angle outputs, default values, helpers and complete body restored.
// Round 137 (m3 lane 6, fast control 790 = plain): ours calls 0x11df30 twice where retail inlines the first (two
// fpatan) and calls the second; every other callee count agrees. bounds_112070 as plain inline 1064 (3171 bytes,
// kept out of line), project_112070 as plain inline 1146, both 1378; a `__forceinline` redeclaration of 0x11df30
// 790 (still a call); the projection reading its input in place (no copy) 833 (3403 bytes, both 0x11df30 still calls).
// DH304: Existing bounds producer returns the following eligibility query, bool/byte/long/dword with forced/ordinary inline, 840/809/809/809/1057/1050/1050/1050.
// Original helper contract and complete body restored; frame 0xcc/0xd4 and first converter expansion remain.
// N333: Common terminal sample from start/set result, bool/byte/short/long,
// entry false/guarded calls 773/773/779/777; branch-owned results 793/793/793/793.
// NOT kept: one-use call-result/conditional-state locals and a retained branch test require a match.
// The 773 previews recover retail length only; original body restored; frame/expansion remain.
// Round 62 (m3 lane 10): post-centre activity as `if (...) active = false;` 856; bounds fallback as one
// call on `screen_a ? screen_a : screen_b` 912; each aiming flag set before its angle conversion 790/792;
// seat weight test as nested ifs 790. Original body restored.
// Round 82 (m3 lane 12, fast): centred test i first 790 (same code); overlay id copied inside a
// `control->overlays[i].index != NONE` test 875 (3357 B: 0x1cb490 then stays out of line in the loop as in
// retail, 0x11df30 still called twice), that with a `for` loop 905 (3305 B); final slot test through the
// entry unit pointer 815 (3365 B); seat weight as one ternary 792 (3382 B). Original body restored.
// Round 39 (m3 lane 18, fast): the final animation_10c start through the existing channel_play in place
// of its body written out 776 (3418 B, kept); before it: definition and render model in a local struct 802
// (frame 0xc8, the store still dropped); overlay loop without the id local 872; angles copied whole from
// g_4687c4 856; definition looked up right after the unit 795. On 776: id copied inside the index test
// 842; final slot test inverted with arms swapped 776 (same code); overlay loop as `for` 869 (first
// 0x11df30 inlined as retail, frame 0xc8); `for` with the id inside the test 873; ratio `0.5f + 0.5f * x` 776.
// Round 209 (m3 lane 3, fast; masked = difflib count with branch targets masked, baseline 423): retail's
// call list differs from ours only in the first 0x11df30 (inlined in retail) and the overlay loop's
// channel_play (inlined two levels deep in ours, a call in retail); retail's dead entry store of the render
// model's tag shares its frame slot with the overlay loop's `id`, whose own store is dead too. Tried: `id`
// declared before the loop 776 (same code); named unit fields for +0x168/+0x18c/+0x208/+0x212/+0x288 776
// (same code); `for` loop with the id copied inside the index test and the projection reading its input in
// place 928 (3312 B, frame 0xb8, masked 420: the first 0x11df30 inlines but the loop's channel_play stays
// inlined); the aiming channels renamed to sort after `channel` 776 (same code); both vector2f values
// declared together after the basis vectors 776 (same code).
// Y565: Existing channel_start at each direct set site, early/late pairs/all, then all with
// the original graph guard: 775/775/775/776/776/775/775/776. NOT kept: at most one
// point; frame stays 0xcc and first-angle/overlay expansion remains. Original body restored.
// F357: Complete persistent-channel admission results in bool/byte/long/dword:
// logical conjunctions 776/776/776/776; eager conjunctions 823/823/808/808.
// NOT kept: no gain; original direct guards, scratch lifetime, helpers and samples restored.
// B398: Overlay lower/upper independent clamps, upper-first exclusive/independent
// clamps 776/841/841; complete overlay center-admission bool/byte/short/long/dword
// storage 776 each. NOT kept: no gain or exact predicate/branch-layout form.
// Original body restored; frame 0xcc/0xd4 and first-angle/overlay expansion remain.
// F378: Secondary relative-sample eligibility after positive-weight admission, sample then skip
// bool/byte/short/long: 807/807/807/807/776/776/776/776. NOT kept: one-use decisions remain unmatched;
// original projection captures, angle tests, helpers and complete body restored.
// P326: Existing primary blend scalars/secondary weight/overlay ratio declarations at their
// owning phase, subsets 1..7, then all at entry: 776 each. Assignments stayed at their
// producers. NOT kept: no gain; original body restored, frame and first-angle expansion remain.
// N368: Nested persistent-valid/direct-set/default-and-overlay admissions, seven family
// subsets, then all with split outer definition/graph guard: 776 each. NOT kept: no gain;
// original admission graph restored, frame 0xcc/0xd4 and opposite selective expansion remain.
// Y597: Complete common primary sampling weights, both-first/single-first producers,
// sample-admission bool/byte/short/long: 860/860/834/837/869/869/842/851.
// NOT kept: no exact common-sample graph; original weights, decisions and complete body restored.
// AC533: Test-produced whole terminal paired-slot gate, missing/present bool/byte/short/long:
// 724 each (3413/3403; frame 0xcc). NOT kept: one-use/test-produced state needs equality;
// first-angle/overlay calls stay 2/4 versus native 1/5. Original complete body restored.
// N373: Ordered primary/secondary null-or-found screen producers, conditional/default/total-if forms
// 830/775/835/830/775/835/835/835. NOT kept: at most one point; original full body restored.
// Frame 0xcc/0xd4, entry computation and first-angle/overlay expansion remain.
// DL265: Existing set/sample/play inline policy subsets, then aiming-sample inline:
// 776/776/776/776/776/776/776/776. NOT kept: no qualifying provider contract; every provider/header restored.
// Frame 0xcc/0xd4 and first-angle/overlay expansion remain.
// Y597: Complete common primary sampling weights, both-first/single-first producers,
// sample-admission bool/byte/short/long: 860/860/834/837/869/869/842/851.
// NOT kept: no exact common-sample graph; original weights, decisions and complete body restored.
// P350: Complete unit/state/graph/control/definition lexical home orders, eight forms
// 776 each. NOT kept: no native frame or first-angle/overlay expansion repair; original body restored.
// AC552: Existing shared real clamp at the overlay-ratio producer, long/short/dword/word
// ordinals with ordinary/inline declaration: eight at 776. NOT kept: no gain; original
// direct clamp, ordinal, declarations and complete body restored; frame/expansion gaps remain.
// F395: All four native bound results before publication, mutable/immutable with yaw-first,
// pitch-first and two interleaved producer orders: 829/828/828/829/829/828/828/829.
// NOT kept: every form regresses; 3403-byte length agrees but frame stays 0xcc/0xd4.
// Original private helper and full body restored; first-angle/overlay expansion remains.
// b2B (11-06) walk against retail, all 849 instructions: no behaviour difference (fields, conditions, callees and
// arguments agree). Still differing: frame 0xcc versus 0xd4; retail inlines the first 0x11df30 and calls channel_play
// out of line; the x*0.5f+0.5f operand order. Score 776, unchanged.
// Round 163 (m3 lane 6, fast; aligned/masked = difflib counts with addresses, or also registers and stack offsets,
// masked: control 587/288): in the overlay loop ours inlines channel_play and channel_start (a direct set call)
// where retail calls channel_play; retail's dead entry store of the model's graph and the loop's dead `id` store
// share one slot (+0x20), ours stores `id` at +0x44. The overlay loop moved into a forceinline helper 776 (590/288,
// same calls); the ratio as `x * 0.5f` then `ratio += 0.5f` 847 (3414 B, 580/281: retail's mulss/addss on one 0.5
// register and its merged clamp store, rest shifted); `active` declared at function scope 776 (same code); the
// direction vectors declared at function scope 776 (same code); the id copied inside the index test with that
// ratio 856 (3385 B, 581/280; the loop still inlines both levels in the reduced build). The seat weight as an if/else
// 770 (3414 B; six points); the two relative-angle subtractions j first 773 (a statement order, not kept); the 0x114
// animation read from the control at both uses 843 (3425 B); the relative centred test j first 775; the final flags
// as an if/else 788 (3388 B, masked 250, tail layout unchanged); the default overlay's play call under its own if
// 776 (same code); the side vector through the existing cross3f 863 (3441 B); the default angles copied j first 776;
// the 0x20 flag set before the projection 776. All restored.
// Round 149 (m3 lane 8, fast): retail tests channels 0x9c/0xbc through the channel pointer (`lea eax, [ebp + 0x9c]`,
// then `cmp word ptr [eax + 6]`); the file's channel test function_111651 at the four channel tests gives that 819
// (3405 bytes; the local channel's test stays a call), with a `__forceinline` declaration of it 823 (3414 bytes), pointer
// locals for the first two channels 823 (3414 bytes, register-masked aligned 288 -> 286); the side vector through the
// existing cross3f 863 (3441 bytes); on round 39's `for` loop with the id inside the index test (re-measured 873:
// 41 calls and two fpatan as retail, frame 0xc4, 3337 bytes, but channel_play still expanded two levels in the loop and
// at the final start, where retail calls 0x1cb490 and 0x1cb410) the forced channel test 902 (3324 bytes) and retail's
// dead render-model lookup as an unused local 873 (eliminated). Re-measured: the id inside the index test with the
// projection reading its input in place 833 (3403 bytes, the in-place form's listed score; the loop's channel_play stays
// expanded). The function_111651 form may repeat round 7's pointer helper (838 then). The two blend products computed
// after the two aiming channel_play calls 769 at retail's 3403 bytes (length term only: differing lines 761 -> 769,
// aligned 288 -> 296); on it: the in-place projection 838 (3409), channel pointer locals 822 (3390), the cross3f side
// 837 (3417), the products inside the weight test 847 (3391), the forced channel test 822 (3390).
// Round 168 (m3 lane 5, fast then plain; masked = difflib count with registers and stack offsets masked, 162 at
// 776): the seat-weight block as two sample calls in an if/else (retail duplicates the push setup in both arms and
// cross-jumps them) with the overlay ratio as `x * 0.5f` then `ratio += 0.5f` (retail's mulss/addss on one 0.5
// register) 762 at 3403 bytes, length term only (`!!` lines 761 -> 762, aligned 400 -> 405, masked 150, frame 0xc8;
// not kept); alone 809 (3404 B, masked 153) and 847 (3414 B, masked 157). The forms after "On 762:" were measured on it.
// The overlay body in a plain inline helper 975 (3264 B, the helper stays out of line). Diagnostic: with the loop's
// body disabled the first 0x11df30 is still a call (845), so the loop's expansion does not block it. On 762: the 0x114
// id copied before the combined test, the test on id.index 830 (3407 B, masked 148: retail tests the copy, `mov edi,
// [ebp+0x114]; shr; cmp; mov [esp+0x20], edi`); the 0x114 test nested (unit test outside, the id copied and tested
// inside) 829 (3405 B, masked 145); that with the conditional `active` clear 834 (3403 B, masked 146), also with the
// default angles as one aggregate copy 847 (3385 B, masked 135); the blend products with their operands swapped 762
// (same code). Re-measured on 762: the `for` loop 881 (3348 B), the aggregate default angles 836 (3389 B, masked 142),
// the in-place projection 836 (3407 B, masked 157), the conditional `active` clear 840 (3391 B, masked 145),
// function_111651 at the four channel tests 767 (masked 154). Masked keeps falling with the retail-shaped forms while
// the positional count rises; the loop's channel_play still expands two levels where retail calls 0x1cb490.
// Round 93 (m3 lane 10, fast; call counts named through the reduced image's map): one `c_type_709360 id` at function
// scope for the overlay loop and the 0x114 block (retail stores both ids and its dead entry lookup to +0x20) 776 (only XMM
// choices move), at the top of the 0xe0000c2 block 776 (same code); a named `real const *ratios` base for the +0x288 reads
// 847 (3391 B). Re-measured: the do-loop with the id copied inside the index test 842 (3389 B; the loop's channel_play
// still inlined: set x5, channel_play x4, 0x11df30 x2); the `for` loop with it 873 (3337 B; the first 0x11df30 inlines,
// two fpatan, but the loop's call stays inlined two levels down to set). Retail also reloads `transforms` from its home on
// every loop pass, where ours hoists it into ESI, the register retail gives the ratio cursor. No other untried natural
// form was found for these two causes: no existing helper covers the twice-written `function_1d9240(slot, active, active ?
// 0.267f : 0.1335f)` call, the slot-flag-then-weight reads or the two-axis centred test (grep of include/ and this file).
// Round 77 (m3 lane 15, fast; brackets: aligned/masked difflib counts, control [587/288]): the definition through the
// typed unit definition (`unit.flags`) 776 (same code; the file's own view kept); the final slot test through
// unit_weapon_view_get 776 (same code, round 209's re-measured); the seat-weight update as an if/else with a constant
// per arm 833 (3403 B) [624/302]; the two screen pointers as ternaries 835 (3403 B) [643/293]; the bounds call's `else
// if (screen_b)` as a plain `else` 835 (3408 B) [596/298]; `wa < 0.0001f` and `wb < 0.0001f` for the two `0.0001f >`
// tests 776; re-measured `0.5f * x + 0.5f` 776 (same code). Body unchanged.
// MiniMax B (11-13): no new form, no lower score (776): the frame is retail's 0xd4 against our 0xcc and the first angle
// expansion still differs; the forms listed above are exhausted, and the retail-shaped ones measured before either
// restructured the function or left the score unchanged.
// P496: Complete serial ID/weight/screen workspaces in seven subsets, then all before lookups:
// 837/771/776/846/837/771/847/847. NOT kept: no exact native storage/producer recovery; frame 0xcc versus 0xd4 and first-angle/overlay expansion remain.
// Original complete executable body restored.
// P507: Persistent real/interval bound blocks primary/secondary/both, then vector pairs and two-by-two reals:
// 776/776/776/776/776/776/776/776. NOT kept: no native frame or selective angle/overlay expansion equality; original complete body restored.
// P532: Actual three-axis table inside the existing two-site projection, ordinary
// for/while with long/dword/short/word rows: 878/878/878/878/910/910/910/910.
// NOT kept: frame 0xe0 versus native 0xd4 and extent regress; original complete helper/body restored.
// P577: Scalar memcpy for overlay ID/primary ID pair/secondary ID, all seven
// complete subsets, 776 each; named complete pitch/yaw magnitudes 776.
// NOT kept: no native ID-home, frame or selective-expansion equality; original
// captures, helpers, constructors, observations and whole body restored.
// M3 lane 14 r103 (fast; none kept): the final seat test's arms swapped (`!= NONE && != NONE` first) 776 (same code: the
// else arm stays first in our layout, retail's then arm falls through); the overlay ratio clamp as one ternary 776 and the
// ratio as `0.5f + x * 0.5f` 776 (same code: the compiler factors `x * 0.5f + 0.5f` to `(x + 1.0f) * 0.5f` in every
// spelling, retail multiplies then adds on one 0.5 register); the overlay id read in place (no `id` local) 837 (3403 B, the
// loop's channel_play still inlined two levels); the blend products after the aiming channel_play calls re-measured 769
// (3403 B; seven points, below the gate), with the id in place too 853 (3386 B).
// M3 lane 11 r178 (fast screen with 0x111590, MATCH; control 776): the overlay loop through a file-local `inline`
// helper 1031 (3207 B: the helper stays out of line), `__forceinline` 776 (same code); the two aiming-screen lookups as
// ternary initialisers 835 (3403 B); the first slot update's rate as a named local 776 (same code); the projection
// output declared in each of its two blocks 764 (3406 B, frame 0xc8: a declaration moved into branches, match-only),
// with the ternary lookups as well 847 (3385 B). Lead: retail's dead store of the definition's model-tag chain at entry
// has the shape of an inlined callee's unread, memory-homed parameter (as 0x26d0e0's unread third parameter shows),
// not of a local of this body. Body unchanged.
// M3 lane 16 r208 (fast screen with 0x111590 MATCH; control 776): the shared channel local declared at its first use,
// after the seat-weight block, 831 (3420 B); the definition declared right after the unit (retail loads the definition
// index first) 781; the 0x104 and 0x108 starts through the existing channel_start (flags 0x400 and 0x800, the same
// behaviour: its variant, frame and rate steps need flags this call does not pass) 776 (same code); the else arm's
// 0x10c and 0x110 starts through it 775, all four 775. Diagnostics (another function's keyword, restored): `inline`
// dropped from channel_play's definition 776, from channel_play's and channel_start's 776, so those keywords do not
// decide which calls stay out of line. Diagnostic: the body as a forceinline helper taking the model-tag chain as
// an extra parameter whose address is taken (the wrapper computing the chain) 776 (same code: the expanded
// parameter's home and the chain are still dropped). Body unchanged.
// M3 lane 3 r332 (fast; control 776, aligned 587): retail reads the definition index before the state and stores the
// tag bytes of the definition's +0x38 tag's +4 tag into the slot the overlay loop's id reuses later, never reading
// it (a dead chain); the overlay loop's channel_play is expanded here under the same enclosing tests where retail
// calls it, which reads as the inliner's limit rather than a call-site shape. Entry orders: definition, state, graph,
// control 781; state, definition, graph, control 781; state, control, definition, graph 781; definition, state,
// control, graph 781 (aligned 586 each); the channel declared ahead of the pointers 787 (aligned 608). Body unchanged.
// M3 lane 11 r191 (H2M_FAST with 0x10ff40, 0x1103a0 and 0x111650; control 776): retail's entry chain (definition +0x38
// model, its +4 tag, that tag's bytes) stored to the slot the overlay loop's id reuses, read as a pointer local whose
// address is taken by a no-code statement (diagnostic, not keepable) 776: the store is still dropped and the frame
// stays 0xcc. With it, the overlay ratio as the product then `ratio += 0.5f` 847 (3414 B); the ratio two-step with the
// overlay loop as a `for` copying the id inside the index test 893 (3333 B), with the entry chain too 893; the entry
// chain with the projection reading its input in place 860 (3430 B). Body unchanged.
// M3 lane 15 r171 (fast with 0x111590 MATCH; control 776). Reading: retail's frame has three unreferenced areas (4 bytes at
// +0x28 and +0x70, 12 bytes at +0x98 after the up vector), which look like homes whose references all went to
// registers (retail's first projection reads the unit's +0x168 vector straight into XMM0-XMM2); the final seat test
// is laid out with the else arm first here (the else arm jumps into the then arm's shared sample tail) where retail
// lays the then arm first and jumps from it into the else arm's tail. Forms: the projection helper's input read into
// three named reals 879 (3360 B, frame 0xc8, both 0x11df30 still calls); the overlay id `const` 776 (same code); the
// 0x10c flags as one conditional initialiser 788 (3388 B); the overlay play test as `fabs(ratio - 0.5f) >= 0.0001f`
// 829 (3420 B); the first aiming activity as one `&&` expression with the state test 850 (3417 B).
// M3 lane 13 r183 (fast, call lists named through the reduced image's map; masked as above, control 288): the overlay
// play test as nested ifs (the channel_play call under its own `if`) 776 (same code); a `for` loop with that nested
// test 869 (3363 B: the first 0x11df30 then expands as in retail, the loop's channel_play still expands); the blend
// products computed inside the both-screens arm 847 (3391 B, masked 269); the 0x114 id copied before its combined test
// 851 (3425 B); the seat weight as a ternary argument 770 (3414 B, below the gate: the ternary is stored to a temporary
// and pushed, not retail's two push arms). Diagnostics, not keepable: the loop's channel_play through an out-of-line
// wrapper 840 (3406 B; the first 0x11df30 is still a call, so its expansion is not an inline-budget effect of the
// loop's); that wrapper with the `for` loop gives retail's call list (874, 3351 B) but the first projection then
// computes in x87; on it the projection input read as three reals k, j, i 843 (3389 B, masked 248), plus the ratio
// two-step and the conditional `active` clear 863 (3376 B, masked 235). Lead: retail keeps the loop's channel_play out
// of line while expanding the first 0x11df30; no allowed form found keeps the loop's call out of line. Body unchanged.
// M3 lane 3 r341 (H2M_FAST with 0x111590 MATCH; control 776, aligned 587, register-masked 288): the first 0x11df30
// call through a one-caller `__forceinline` wrapper (diagnostic) 869 (3363 B: that call then expands as in retail, but
// the frame shrinks to 0xc8); retail's entry chain (the definition's model tag, its +4 tag, that tag's bytes) as a
// local with an `__assume` that it is non-null (diagnostic) 776 (same code: the store is still dropped); the aiming
// block (bit-10 test through the second slot update) as a plain `inline` helper 2878 (1370 B, the helper stays out
// of line), as `__forceinline` 1051 (3574 B: every nested channel_play and both 0x11df30 calls are then expanded, so
// a `__forceinline` helper cannot hold retail's call list); the five base-channel samples as a plain `inline` helper
// 1209 (3038 B, out of line), as `__forceinline` 776 (same code). Body unchanged.
// The final sample uses animation_10c when either weapon slot is empty and animation_110 when both are occupied.
// Guarded exits give 772 in either branch order, a common start result 772, a default-false result 784. The variable
// start through channel_start gives 777, both two-slot starts through it 771 (3403 bytes, five points). Selecting
// the last id and flags for channel_start gives 832, for set 826, and selecting the id at each use 810.
// Every form retains the 0xcc frame and the first angle conversion call.
// Reject a neutral raw overlay ratio before bounding it, before or after channel setup 839/839. Skip neutral
// ratios only in the unit interval, or use loop exits before bounding or after setup 877/889/889. Finish the
// two screen weights before sampling 863; let the second sample reject its own small weight 839; promote
// the remaining weight then test both 853; set both endpoints explicitly 776. Separate the converted and
// relative angle pairs 776, carry the yaw and pitch differences as scalars 761, or use the shared 2-D
// difference helper 776. NOT kept: the scalar offsets shrink the frame to 0xc8 and occupy separate slots;
// retail writes both offsets back to the converter output. The three loop exits inline the first angle conversion
// but still expand overlay setup. All twelve retain four setup calls against retail's five.
// AO r10 (fast with the file's 44 other markers, the matched ones MATCH; control 776). Retail tests the 0x9c and 0xbc
// channels through a channel pointer that then becomes the sample call's `this`, but the 0xdc channel by direct field
// compares. Forms: the two definition bit tests as mask tests 838 (3409 B); the file's channel test helper at the 0x9c
// and 0xbc tests only 823 (3414 B); the screen bounds called once on `screen_a ? screen_a : screen_b` 887 (3345 B:
// retail keeps both expanded copies).
// M3 lane 1 r207 (H2M_FAST with 0x111590 and 0x10f890, MATCH each run; control 776, aligned 587, register-masked 288):
// the overlay id tested through a file-local inline taking it by `c_type_709360 const &` (one caller, so the copy's
// address is taken before inlining) 776, the same helper `__forceinline` 776 (both aligned 578: the loop's dead id
// store does not come back); diagnostic, reverted at once: retail's dead entry chain (the definition's +0x38 tag, its
// +4 tag, that tag's bytes) held in a volatile local 876 (3454 B; the store appears in a cell of its own, the frame
// stays 0xcc, and a volatile local is not keepable); the single-slot arm of the final seat test ending in `return;`
// 776 (same code); the two-slot arm written first, ending in `return;` 776 (same code: the arm order there is not a
// source-order effect). Reading: 0x107000 (matched, the same callback for another object type) keeps the same dead
// render-model store with a volatile local; retail's 12 unreferenced bytes at +0x88 sit where the first projection's
// output would be homed if its 0x11df30 call were expanded. Body unchanged.
// M3 lane GD r5 (40 fast trials across 4 batches with 0x10f890, 0x111590, 0x1130f0, 0x113410 all MATCH and 0x111650
// unchanged at 557; control 776, fr 0xcc, !! 761, al 587, mk 288): KEPT 755 (fr 0xc8, 3389/3403 B, !! 741, al 468,
// mk 213): two-arm if/else for channel_dc.sample (matching retail's two push arms, removing the weight local), existing
// state->channel_play replacing the four hand-expanded animation_104/108/10c/110 channel.set calls, and wa/wb computed
// inside if (screen_a && screen_b) where they are used. Other trials: existing channel_start_out_of_line at final
// animation_10c 776 (mk 257), + do/for inner id + 2-step ratio 856/893 (for inlines first 0x11df30, 2 fpatan), + blend
// after play 769 (3403 B); plain static/inline outer wrapper 4136/4200 (kept out of line); dot3f in project_112070 776;
// all four / early two / late two channel_play alone 775/776/775 (mk 249/284/253); all four + for/do inner id 894/843;
// all four + wa/wb inside both-screens 847 (al 520, mk 230); seat2 + wa/wb inside without all4 channel_play 755 (al 475,
// mk 252); with existing function_111651 on channel_9c/channel_bc (or all three) 761 (al 466, mk 211; + active=false if
// 848, + nested animation_114 id 830, + both 843, + in-place project_112070 839 at al 409, + whole angles copy 869, +
// 2-step ratio 855, + full retail bundle 857 at al 325, mk 180; without seat2 763); overlay channel_start directly 776.
// M3 lane 8 r277 (fast screens with 0x10f890, 0x111590, 0x1130f0, 0x113410 MATCH and 0x111650 557; control 755, aligned
// 468). Call lists: retail calls channel_play out of line at every flags-0 site (overlay default, overlay loop, both
// aiming channels, the 0x114 channel) and expands it at the 0x400/0x800 sites; at the final animation_10c start (variable
// flags) it expands channel_play but calls channel_start; ours expands the overlay loop's site and both levels at the
// final start, and calls the first angle conversion that retail expands. Forms: the activity clear as retail's
// `if ((... == 0x700005c || ... == 0x700005d) && !finished) active = false;` re-measured on this body 842 (3380 B); the
// projection output as a separate vector in each of its two blocks 767 (3380 B); both 852 (3371 B); the 0x114 id read
// from the control at both uses (no `id` local) 809 (3403 B); the two screen lookups as ternary initialisers re-measured
// 859 (3377 B). Body unchanged.
// M3 lane 3 r355 (H2M_FAST with 0x10f890, 0x111590, 0x1130f0 and 0x113410, MATCH each run; control 755, aligned 468,
// register-masked 213). Names and declaration order of the aiming block's same-size locals (machine 1's tip that
// slots of one size sort by name): `side` as `left` 755, `projected` as `direction` 755, the two angle pairs as
// `aiming_angles` and `relative_angles` 755, the three unit vectors as `unit_forward`, `unit_up` and `unit_left` 755,
// the four vectors declared one per line in the order forward, up, projected, side 755 (the same code each: the
// frame stays 0xc8). Body unchanged.
// M3 lane GD r11 (23 compiled fast trials across 2 batches + full check with 0x10f890, 0x111590, 0x1130f0, 0x113410
// all MATCH and 0x111650 unchanged at 557; control 755 at 3389/3403 B, +0x2, fr=0xc8, 42/41 calls, !! 741, al=380, mk=211).
// Structural reading: retail's unreferenced 4 bytes at +0x70 and 12 bytes at +0x98 bracketing forward (+0x74), side
// (+0x80) and up (+0x8c) are a `transform4x3f` (`scale` + `forward/left/up` + `position`, matching `function_1420f0`/
// `function_1427f0` in this file). KEPT 755 -> 739 (-16 fast and full check, 0 lost against HEAD; 3404/3403 B, fr=0xd8,
// !! 738, al=378, mk=208, 849/849 insns): replacing `forward, up, side` with `transform4x3f matrix` and passing `&matrix`
// to existing `project_112070` (5-arg `project_112070` also 739, `al=380, mk=211`; `+ matrix.scale = 1.f` 739;
// `+ definition` after unit 745; `+ function_111651` on 9c/bc 761; `+ separate projected` 737 at fr=0xd4, +0x23,
// al=388, mk=218, match-only). With `project_112070` reading `v->i/j/k` into three scalars (body of `function_1427f0`,
// no `input_direction` stack copy), `transform4x3f matrix` recovers retail's exact `fr=0xd4` and prologue through
// `+0x23` (`[esp+0x6c]`, `+0x74`, `+0x80`, `+0x8c`, `+0x3c..+0x44` all exact): alone 857 (`3355 B`, `al=364, mk=191`),
// `+ scale != 1.f` 913 (`+ scale = 1.f` after b9fc0 857), `+ aggregate angles` 889 (`al=256, mk=178`), `+ for` overlay
// loop 805 (`3390/3403 B, fr=0xd4, +0x23, 41/41 calls, 2 fpatan, al=339, mk=173`, held as a patch), `+ inner overlay id`
// 897 (`+ for` 796, `fr=0xd0, 41/41 calls, 2 fpatan`); reading `v->k/j/i` directly without scalars 845 (`+ for` 900 at
// `fr=0xcc`, `+ aggregate angles` 916 at `al=301`, `+ full retail bundle` 917 at `al=271, mk=201`, `+ function_111651 +
// active if` 912); final dual-wield arms swapped (`!= NONE && != NONE` first) 755 (same code on main and 857 on `t4x3`).
// M3 lane 11 r212 (H2M_FAST with 0x10f890, 0x111590, 0x1130f0 and 0x113410, MATCH each run; control 739, aligned 457,
// 210 with registers and stack offsets masked). The score pairs instructions by position, so retail's dead entry chain
// (about ten instructions ours lacks) shifts every later line; aligned counts are the measure until it exists. This
// build factors the overlay ratio `x * 0.5f + 0.5f` into `(x + 1.0f) * 0.5f`, where retail multiplies then adds with one
// 0.5 register and keeps its zero in XMM1, so both clamp arms share one store. Forms: the ratio as the product then
// `ratio += 0.5f` 834 (3403 B, aligned 445: the ratio block is retail's instruction for instruction); the ratio as
// `(x + 1.0f) * 0.5f` 739 (same code); the projection input as three reals re-measured 857 (frame 0xd4, aligned 421);
// with the overlay loop as a `for` 805 (aligned 359: retail's call counts, the first 0x11df30 expanded); with the
// two-step ratio as well 830 (aligned 344, masked 173); on that, the play test as `fabs(ratio - 0.5f) >= 0.0001f` 806
// and the NONE id skipped by `continue` 830. Diagnostic: one more test ahead of the loop's channel_play on the 830 form
// makes that site a call as in retail (793, the first 0x11df30 still expanded), so the loop site is one halving too
// hot. Lead: that form plus one retail-plausible halving at the loop site, with the dead chain still missing.
// M3 lane 4 r313 (fast screen with 0x10f890, 0x111590, 0x1130f0 and 0x113410, MATCH each run; control 739 at 3404 B,
// 849/849 instructions, aligned 336, masked 122). Our frame map is retail's +4 from +0x28 up; retail stores the dead
// render-model chain (the definition's +0x38 tag, that tag's +4 tag, then its bytes) at +0x20. Forms: the zero angles
// copied as one aggregate from the global 834 (3403 B, aligned 358); the overlay ratio as the product then `+= 0.5f`
// with a ternary clamp 834 (aligned 331, masked 119); both 845 (3389 B); the overlay loop as a `for` with the two-step
// ratio 874 (3345 B, first difference +0x23: frame 0xd4, the entry exact to there; aligned 305); with the aggregate
// angles copy as well 897 (3334 B). Diagnostic (restored): the chain fetched through a file-local `__forceinline`
// helper's out-parameter, the local never read, 739 (same code: the store is dropped). Body unchanged.
// M3 lane 15 r200 (H2M_FAST; control 739 at 3404 B). Retail's 4-byte cells are ours plus one: the dead render-model
// store at +0x20 (the cell the overlay id and the 0x114 weight spill reuse later), the definition at +0x24, an
// unreferenced cell at +0x28 and the unit at +0x2c, where ours has the definition at +0x20, an unreferenced +0x24, the
// unit at +0x28 and a separate cell at +0x3c for the overlay id and the weight. Forms: the overlay ratio through a
// file-local `(b - a) * t + a` lerp called with (0.5, 1, x) 739 (same code: the sum is still factored to (x + 1) * 0.5
// after inlining); the render-model chain held in an anonymous one-pointer aggregate in an entry block 739, in a
// class-type local with a constructor 739 (the store is dropped in both); the graph through the state's graph_get() 739
// (same code). Diagnostic, restored at once: the chain in a volatile local in an entry block 751 (3440 B: its own cell
// at +0x34 and the definition re-read, not the shared +0x20 cell). Body unchanged.
// M3 lane GB r82 (22 compiled fast trials across 2 batches + plain full-LTCG confirmation over all 45 markers in
// this file and the three layout flippers, all 41 matched peers + 0x185be0/0x1c4590/0x24cf66 MATCH, 0x110ab0 164,
// 0x1103a0 445, 0x111650 557; control 739 at 3404/3403 B, fr=0xd8, al=378, mk=208): LEAD 683, HELD at machine 3 review (an equivalent rewrite of the test that stands in for the inlined predicate; body stays at 739) (-56 pts, exact
// 3403/3403 B, al=279, mk=144, 0 lost): writing the final dual-wield test as `((slot0 != NONE && slot1 != NONE) ==
// false)` (matching retail's `cmp +0x212; je single; cmp +0x213; jne dual; single; dual` at 0x112c6e..0x112db8, where
// retail inlines the negated dual-wielding predicate and lays the entire 104-instruction tail single-arm first). Also
// tried: existing `function_cd660(unit_index)` 775 (3374 B, fr=0xd4, +0x23, al=282, mk=146: stays a call from its /Ob1
// file); `!(slot0 != NONE && slot1 != NONE)` 739 (folds back to dual-first); `== 0`, `!(bool)(...)`, `bool` local, and
// flag-set dual-wielding all 683 (same code, `if (dual)` dual-first 739); nested dual-arm ifs 739; nested outer guard
// 739; `cross3f(&matrix.up, &matrix.forward, &matrix.left)` 791 (3434 B); existing `function_1427f0` 1165 (3065 B,
// fr=0xd4, out of line from its /Ob1 file); on 739: nested `animation_114` id 817, `active = false` if 821, sibling
// `for` + 2-step ratio + ternary clamp 874 (fr=0xd4, 2 fpatan). On 683: scalar `project_112070` 861 (fr=0xd4, al=261,
// mk=123), + `for` loop 807 (fr=0xd4, 41 calls, 2 fpatan, al=236, mk=105), nested `animation_114` id 811, `active` if
// 830, 2-step ratio 832, `for` alone 896; full retail bundle (683 + scalar projection + `for` + 2-step ratio + aggregate
// angles + `active` if + nested `animation_114` id) 862 (3365 B, fr=0xd4, +0x23, 41 calls, 2 fpatan, al=105, mk=69).
// M3 lane 3 r362 (fast screen; control 739 at 3404 B). Call map: retail expands the first 0x11df30 and calls the
// overlay loop's channel_play; main does the reverse. The overlay loop as `for (long i = 0; i < 3; i++)` 884 (3349 B,
// frame 0xd4; the first 0x11df30 then expands as retail's, 41 calls) and as a `while` 739 (same code as main). What keeps
// the loop's channel_play expanded is its literal 0 flags argument: on the `for` form, the flags through a local set to
// 0 just before the call (match-only: a local that only holds a constant) makes it a call, 819 (3339 B), with every
// call retail's but the dual-wield tail order; with the held `== false` tail test as well the 41 calls are retail's
// in order, 821 (3334 B). One more test ahead of that call instead 879. The tail's flags local declared at function scope
// and passed in the loop (a moved declaration, match-only) 725 at 3420 B on main's do-while (the loop's expansion then
// calls 0x1cb410 instead of 0x1c6470; still expanded), 917 on the `for` form. Body unchanged.
// M3 lane GD r25 (19 compiled untried fast trials across 2 batches with 0x10f890, 0x111590, 0x1130f0 and 0x113410 all
// MATCH each run; control 739 at 3404/3403 B, +0x2, fr=0xd8, 42/41 calls, 0/2 fpatan, al=584, mk=208; body unchanged):
// `c_animation_channel *ch` on `channel_9c`/`channel_bc` (or all three with `channel_dc`) 761 (exact 3403/3403 B,
// al=583, mk=207: reproduces retail's exact `cmp word ptr [eax+6], bx` on 9c/bc and `[ebp+0xe2]` on dc); 2-iter loop
// over 9c/bc 889 (3371 B, fr=0xd4, 40 calls, 2 fpatan); existing `cross3f_staged(&matrix.up, &matrix.forward,
// &matrix.left)` from `vector_products.h` 874 (3453 B, fr=0xe0, mk=199: matches retail's cross-product schedule); `ch` +
// `cross3f_staged` 862 (3429 B, mk=191); overlay loop `for (short i)` / `for (byte i)` 884/884 (3349 B, fr=0xd4, +0x23,
// 41 calls, 2 fpatan), `short i` do-while 739, pointer-stepped `for` 874 (3359 B, fr=0xd4, 2 fpatan), `for (short i)` +
// 2-step ratio + `>= 0.0001f` 886 (3347 B, 2 fpatan); `real const half = 0.5f` (3 uses) 739 (same code);
// `s_unit_animation_slot *` locals for slots 4/3/0 745; separate `tail_unit` local 739 (+ `ch` 761); overlay default
// using `control` directly 858 (3373 B); tail reusing `unit` 836 (3387 B, fr=0xd0). Adding `ch` + `cross3f_staged` to
// the retail bundle (`scalar project_112070` + `for` + 2-step ratio + aggregate angles + `active = false` if + nested
// `animation_114` id) gives 827 (3403 B, fr=0xd4, +0x23, 41 calls, 2 fpatan, al=351, mk=120), and with the held
// dual-wield tail test drops masked diffs to 46 across all 849 instructions (826 at 3392 B, al=253, mk=46; without
// `cross3f_staged` 858, mk=68), leaving 0 masked diffs across the entire second half (0x11268a..0x112db8) and only the
// dead entry render-model store, the overlay loop's `channel_play` expansion and 7 first-projection scheduler lines.
// M3 lane 7 r282 (fast screen with 0x10f890, 0x111590, 0x1130f0 and 0x113410, MATCH each run; control 739, aligned
// 378, masked 208). Retail's +0x20 store of the render-model chain is never read: the later +0x20 references are the
// overlay id and the weight spill, each after its own store, and no call receives that address. Forms: the overlay
// ratio as `0.5f + x * 0.5f` 739 (same code, still factored); as `(real)(x * 0.5f) + 0.5f` 834 (3403 B, the two-step
// form's code); the definition looked up right after the unit 745; the default angles as a braced initialiser 739; a
// separate activity flag for the 0x114 block 739 (same code each). Body unchanged.
// M3 lane GB r89 (18 compiled untried fast trials + 2 unread-parameter diagnostics with 0x10f890, 0x111590, 0x1130f0
// and 0x113410 all MATCH each run; control 739 at 3404/3403 B, +0x2, fr=0xd8, al=630, mk=281; body unchanged): on main,
// nested outer bit-11/graph ifs 739, `!(slot0 != NONE) || !(slot1 != NONE)` 739, `channel_dc` pointer local 739 (same
// code each), `wa >= 0.0001f` first in both-screens 734 (-5, under keep bar, 3408 B, al=650, mk=306), explicit `else
// NULL` screen lookups 836 (3392 B, fr=0xd4), `for` loop with two `continue`s / two-if clamp / outer `long i` 874 / 874
// / 884 (fr=0xd4, 41 calls, 2 fpatan), `angles` aggregate + `cross3f_staged` 860 (3442 B, fr=0xe0), `function_111651`
// on 9c/bc 761 (3403 B), scalar `project_112070` with `x * forward.i` 857 (3355 B, fr=0xd4). On the retail bundle
// (clean / with held dual-wield tail): `z,y,x` `x * forward.i` with two `continue`s 828 (3403 B, al=359, mk=138) / 827
// (3391 B, al=262, mk=54; same 827 with standard `for`, two-if clamp + nested outer ifs, or nested play + reversed
// `fabs`; `x,y,z` `x * forward.i` 826, al=261, mk=60; pre-inc pointer loop + mask overlay 841). Diagnostics (reverted
// immediately, `0x1c6f60`/`0x1c7100`/`0x1c7200` MATCH): adding an unread `void const *` parameter to
// `c_animation_channel::sample` (`0x1c6f60`, like `0x2c3030`) and passing the definition's `+0x38` -> `+4` tag bytes
// reproduces retail's exact entry chain and dead `[esp+0x20]` spill (shared later with overlay `id` and `weight`): on
// main 724 (3440 B), and on the retail bundle **624** (3424 B, `fr=0xd4`, **first +0x2b4**, `al=230`, **`mk=36`**,
// 0 masked diffs across instructions 0..255 and 388..848 — leaving only the overlay loop's `channel_play` expansion and
// the first-projection scheduler). Body unchanged.
// @retail 0x112070
void __stdcall function_112070(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_graph_tag *graph = GRAPH_GET(state->graph_tag_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	c_animation_channel channel;
	if (control->channel_9c.graph_tag_index != NONE && control->channel_9c.animation_id.index != NONE)
		control->channel_9c.sample(1.0f, node_mask, node_count, transforms);
	if (control->channel_bc.graph_tag_index != NONE && control->channel_bc.animation_id.index != NONE)
		control->channel_bc.sample(1.0f, node_mask, node_count, transforms);
	if (control->channel_dc.graph_tag_index != NONE && control->channel_dc.animation_id.index != NONE)
	{
		s_unit_seat_definition *seat = function_c8fc0(unit_index);
		if (unit_animation_control_channel_playing(unit_index) && seat && *(real *)((byte *)seat + 0x1c) > 0.0f)
			control->channel_dc.sample(*(real *)((byte *)seat + 0x1c), node_mask, node_count, transforms);
		else
			control->channel_dc.sample(1.0f, node_mask, node_count, transforms);
	}
	if (control->animation_104.index != NONE && state->channel_play(&channel, control->animation_104, 0x400))
		channel.sample(1.0f, node_mask, node_count, transforms);
	if (control->animation_108.index != NONE && state->channel_play(&channel, control->animation_108, 0x800))
		channel.sample(1.0f, node_mask, node_count, transforms);
	control->flags &= ~0x60;
	if (!(bool)((definition->flags >> 11) & 1) && state->graph_tag_index != NONE)
	{
		if (*(real *)((byte *)unit + 0x208) > 0.0f &&
			*(short *)((byte *)UNIT_ANIMATION_CONTROL(UNIT_ANIMATION_OBJECT(unit_index)) + 0x36) == NONE)
		{
			c_type_709360 id = state->overlay_default_get();
			if (id.index != NONE && state->channel_play(&channel, id, 0))
				channel.sample(*(real *)((byte *)unit + 0x208), node_mask, node_count, transforms);
		}
		if (state->unknown7c != 0xe0000c2)
		{
			if (TEST_FIELD_BIT(control->overlay))
			{
				long i = 0;
				do
				{
					c_type_709360 id = control->overlays[i];
					if (id.index != NONE)
					{
						real ratio = *(real *)((byte *)unit + 0x288 + i * 4) * 0.5f + 0.5f;
						if (ratio < 0.0f) ratio = 0.0f;
						else if (ratio > 1.0f) ratio = 1.0f;
						if (!(fabs(ratio - 0.5f) < 0.0001f) && state->channel_play(&channel, id, 0))
							channel.sample_ratio(ratio, 1.0f, node_count, transforms, node_mask);
					}
					i++;
				} while (i < 3);
			}
			if (!(bool)((definition->flags >> 10) & 1))
			{
				vector2f angles;
				angles.i = g_4687c4->x;
				angles.j = g_4687c4->y;
				transform4x3f matrix;
				vector3f projected;
				function_b9fc0(unit_index, &matrix.forward, &matrix.up);
				matrix.left.i = matrix.forward.k * matrix.up.j - matrix.up.k * matrix.forward.j;
				matrix.left.j = matrix.up.k * matrix.forward.i - matrix.forward.k * matrix.up.i;
				matrix.left.k = matrix.forward.j * matrix.up.i - matrix.up.j * matrix.forward.i;
				c_type_709360 first = control->animation_fc;
				c_type_709360 second = control->animation_100;
				bool active = false;
				if (first.index != NONE || second.index != NONE)
				{
					s_aiming_screen const *screen_a = NULL;
					s_aiming_screen const *screen_b = NULL;
					if (first.index != NONE)
						screen_a = (s_aiming_screen const *)function_1daf30(graph, first);
					if (second.index != NONE)
						screen_b = (s_aiming_screen const *)function_1daf30(graph, second);
					if (screen_a || screen_b)
					{
						project_112070(&matrix, (vector3f *)((byte *)unit + 0x168), &projected);
						function_11df30(&angles, &projected);
						control->flags |= 0x20;
						if (screen_a) bounds_112070(screen_a, (real *)control->unknown04);
						else if (screen_b) bounds_112070(screen_b, (real *)control->unknown04);
						active = function_111590(unit_index, 4);
						active &= !((state->unknown7c == 0x700005c || state->unknown7c == 0x700005d) && !unit_animation_state_finished(state));
						bool angles_centered = fabs(angles.j) < 0.0001f && fabs(angles.i) < 0.0001f;
						if (control->slots[4].unknown1)
						{
							real weight = function_1d9370((s_1d9240 *)&control->slots[4]);
							real blend = function_1d9370((s_1d9240 *)&control->slots[2]);
							c_animation_channel a, b;
							state->channel_play(&a, first, 0);
							state->channel_play(&b, second, 0);
							if (weight > 0.0001f)
							{
								if (screen_a && screen_b)
								{
									real wa = (1.0f - blend) * weight;
									real wb = blend * weight;
									if (0.0001f > wa) wb = 1.0f;
									else
									{
										if (0.0001f > wb) { wa = 1.0f; wb = 0.0f; }
										if (wa > 0.0001f && (wa < 0.9999f || !(angles_centered)))
											a.sample_aiming(angles.i, angles.j, wa, node_mask, node_count, transforms);
									}
									if (wb > 0.0001f)
										b.sample_aiming(angles.i, angles.j, wb, node_mask, node_count, transforms);
								}
								else if (screen_a)
								{
									if (weight < 0.9999f || !(angles_centered))
										a.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
								}
								else if (screen_b)
									b.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
							}
						}
					}
				}
				function_1d9240((s_1d9240 *)&control->slots[4], active, active ? 0.267f : 0.1335f);
				active = false;
				if ((*(char *)((byte *)unit + 0x212) != NONE || unit->field_13c != NONE) && control->animation_114.index != NONE)
				{
					c_type_709360 id = control->animation_114;
					state->channel_play(&channel, id, 0);
					if (channel.graph_tag_index != NONE && channel.animation_id.index != NONE)
					{
						s_aiming_screen const *screen = (s_aiming_screen const *)function_1daf30(graph, id);
						if (screen)
						{
							project_112070(&matrix, (vector3f *)((byte *)unit + 0x18c), &projected);
							vector2f relative;
							function_11df30(&relative, &projected);
							control->flags |= 0x40;
							relative.i -= angles.i;
							relative.j -= angles.j;
							bounds_112070(screen, (real *)control->unknown14);
							active = function_111590(unit_index, 5);
							if (control->slots[3].unknown1)
							{
								real weight = function_1d9370((s_1d9240 *)&control->slots[3]);
								if (weight > 0.0001f && (weight < 0.9999f ||
									!(fabs(relative.i) < 0.0001f && fabs(relative.j) < 0.0001f)))
									channel.sample_aiming(relative.i, relative.j, weight, node_mask, node_count, transforms);
							}
						}
					}
				}
				function_1d9240((s_1d9240 *)&control->slots[3], active, active ? 0.267f : 0.1335f);
			}
		}
	}
	unit = UNIT_ANIMATION_OBJECT(unit_index);
	if (*(char *)((byte *)unit + 0x212) == NONE || *(char *)((byte *)unit + 0x213) == NONE)
	{
		if (control->animation_10c.index != NONE)
		{
			dword flags = 0;
			if (control->slots[0].unknown1 && function_1d9370((s_1d9240 *)&control->slots[0]) < 0.0001f)
				flags = 0x400;
			if (state->channel_play(&channel, control->animation_10c, flags))
				channel.sample(1.0f, node_mask, node_count, transforms);
		}
	}
	else
	{
		if (control->animation_10c.index != NONE && state->channel_play(&channel, control->animation_10c, 0x400))
			channel.sample(1.0f, node_mask, node_count, transforms);
		if (control->animation_110.index != NONE && state->channel_play(&channel, control->animation_110, 0x800))
			channel.sample(1.0f, node_mask, node_count, transforms);
	}
}

bool function_cd660(long unit_index);

// @retail 0x1130f0
void __stdcall function_1130f0(long unit_index, long node_count, transform4x3f *nodes)
{
	// Retail keeps the object argument on the stack.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (!(bool)((definition->flags >> 11) & 1) && state->graph_tag_index != NONE &&
		state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE)
	{
		bool parent = function_111490(unit_index);
		bool weapon = function_1112f0(unit_index);
		if (function_cd660(unit_index))
			weapon = false;
		function_1d9240((s_1d9240 *)&control->slots[1], parent, parent ? 0.267f : 0.06675f);
		function_1d9240((s_1d9240 *)&control->slots[0], weapon, weapon ? 0.267f : 0.06675f);
		function_113c60(unit_index, unit->parent_index, node_count, nodes);
		if (*(char *)((byte *)unit + 0x212) != NONE && state->unknown74 != NONE && state->unknown78 != NONE)
		{
			long held = function_cbd50(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x212));
			function_113ba0(unit_index, held, node_count, nodes);
			control->flag0 = false;
		}
	}
}

short function_20ba00(short index);
bool function_114520(long unit_index, short entry_index, short priority, long *previous, long *tag_index);
void function_114680(long unit_index, void const *request);

struct s_request_extra_114b60
{
	short marker;
	short unknown02;
	long object_index;
	long flags;
	byte unknown0c[0x1c - 0xc];
};

struct s_request_114b60
{
	short priority;
	short entry_index;
	long definition_index;
	short unknown08;
	short delay;
	s_sound_permutation_reference permutation;
	short unknown0e;
	long sound_index;
	s_request_extra_114b60 extra;
};

__declspec(noinline) bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);

/* The request's definition is a local of its own; the priority argument is kept in a register from entry, so the
   local takes the argument's stack home. */
// @retail 0x114b60
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra)
{
	bool result = false;
	if (entry_index == NONE)
		entry_index = function_20ba00(fallback_index);
	if (entry_index != NONE)
	{
		long definition_index = NONE;
		if (function_114520(unit_index, entry_index, (short)priority, NULL, &definition_index))
		{
			s_request_114b60 request;
			memset(&request, 0, sizeof(request));
			request.priority = (short)priority;
			request.entry_index = entry_index;
			request.definition_index = definition_index;
			request.delay = duration_ticks_1145f0(0.25f);
			request.sound_index = NONE;
			if (extra)
			{
				memcpy(&request.extra, extra, sizeof(request.extra));
			}
			else
			{
				request.extra.marker = NONE;
				request.extra.object_index = NONE;
				request.extra.flags = 0;
			}
			function_114680(unit_index, &request);
			result = true;
		}
	}
	return result;
}

/* the same request with the entry first, for callers written in that order */
bool function_114b60(short entry_index, short fallback_index, long unit_index, long priority, void const *extra)
{
	return unit_submit_entry_request(fallback_index, entry_index, unit_index, priority, extra);
}

real function_259a0(dword *seed);
void function_c96b0(long unit_index, long *result, real a, real b);

// @retail 0x1147e0
bool function_1147e0(long unit_index, bool a, real b, real c, long definition_index, bool hard)
{
	bool result = false;
	char outside = 0;
	short priority;
	short entry;
	long tag_index;
	bool local_0 = hard;
	bool local_1 = a;
	// Retail preserves the object argument on the stack throughout the request.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	byte *state = (byte *)unit + *(short *)((byte *)unit + 0x342);
	short type = 0;
	bool special = false;
	if (definition_index != NONE)
	{
		byte *definition = TAG_BYTES(definition_index);
		type = *(short *)(definition + 0x12);
		special = (*(dword *)(definition + 0x14) >> 7) & 1;
	}
	short selection;
	if (local_0)
	{
		long actor_index = *(long *)((byte *)unit + 0x12c);
		bool strong = false;
		if (actor_index != NONE)
			strong = *(short *)((byte *)g_4f55f0->data + (actor_index & 0xffff) * 0x888 + 0x86) >= 5;
		else if (*(real *)((byte *)unit + 0x100) > b + 0.2f)
			strong = true;
		if (type == 7 || special)
			selection = 3;
		else if (type == 1)
			selection = g_4e6948->mode != 4;
		else if (type == 3 || type == 4 || type == 9)
			selection = 2;
		else if (!strong && type == 6)
			selection = 5;
		else
			selection = local_1 ? 4 : 0;
	}
	else
	{
		if (*(short *)(state + 0x42))
			goto local_2;
		local_1 = *(real *)((byte *)unit + 0x100) > 0.0f;
		long range;
		function_c96b0(unit_index, &range, c, b);
		outside = range == 2;
		if (type == 1)
			selection = 11;
		else if (outside)
		{
			if (local_1)
				selection = function_259a0(&g_4e7408->unknown0) < 0.6667f ? 8 : 9;
			else
				selection = 10;
		}
		else
		{
			if (*(short *)(state + 0x40) || *(short *)(state + 0x3e) >= 3)
				goto local_2;
			if (*(short *)(state + 0xc) && !(function_259a0(&g_4e7408->unknown0) < 0.4f))
				goto local_2;
			selection = local_1 ? 7 : 10;
		}
	}
	tag_index = NONE;
	priority = local_0 ? 15 : 12;
	entry = function_20ba00(selection);
	if (entry != NONE && function_114520(unit_index, entry, priority, NULL, &tag_index))
	{
		s_request_114b60 request;
		memset(&request, 0, sizeof(request));
		request.priority = priority;
		request.entry_index = entry;
		request.definition_index = tag_index;
		request.delay = duration_ticks_1145f0(0.25f);
		request.sound_index = NONE;
		request.extra.marker = NONE;
		request.extra.object_index = NONE;
		request.extra.flags = 0;
		function_114680(unit_index, &request);
		result = true;
		if (outside)
			*(short *)(state + 0x42) = duration_ticks_1145f0(2.0f);
		else
		{
			*(short *)(state + 0x40) = duration_ticks_1145f0(0.5f);
			*(short *)(state + 0x3c) = duration_ticks_1145f0(1.5f);
			if (++*(short *)(state + 0x3e) == 3)
				*(short *)(state + 0x40) = duration_ticks_1145f0(2.0f);
		}
	}
local_2:
	return result;
}


void function_20d220(long record_index, long object_index, short type, long const *target);

// @retail 0x114710
void __stdcall function_114710(long arg_0, long arg_1, long arg_2)
{
    s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
    byte *local_1 = (byte *)local_0 + *(short *)((byte *)local_0 + 0x342);
    s_request_114b60 local_2;
    memset(&local_2, 0, sizeof(local_2));
    local_2.priority = 14;
    local_2.entry_index = NONE;
    local_2.definition_index = arg_1;
    local_2.delay = duration_ticks_1145f0(0.8f);
    local_2.sound_index = NONE;
    local_2.extra.marker = NONE;
    local_2.extra.object_index = NONE;
    local_2.extra.flags = 0;
    function_114680(arg_0, &local_2);
    if (*(long *)(local_1 + 0x10) == arg_1)
    {
        *(long *)(local_1 + 0x54) = arg_2;
        local_1[0x48] = 1;
        function_20d220(NONE, arg_0, NONE, (long const *)(local_1 + 0x20));
    }
}

void (__stdcall *g_467a2c)(long, long, long) = function_114710;


long players_first_active_local_player();
__declspec(noinline) s_player_state *function_16f3a0(long arg_0);
bool function_0bfe60(dword const *arg_0, long arg_1);

// @retail 0x1132f0
void function_1132f0(long arg_0, dword const *arg_1, long arg_2, transform4x3f *arg_3)
{
    (void)&arg_1;
    (void)&arg_2;
    (void)&arg_3;
    if (function_113260(arg_0))
    {
        s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
        point3f const *local_1;
        union
        {
            long field_0;
            char field_4[4];
        } local_6;
        local_6.field_0 = local_0->flags148;
        if ((local_6.field_4[1] & (char)0x80) != 0)
            local_1 = (point3f *)((byte *)local_0 + 0x1a4);
        else
        {
            if (!(local_0->flags137 & 1))
                return;
            long local_2 = players_first_active_local_player();
            if (local_2 == NONE)
                return;
            local_1 = (point3f const *)function_16f3a0(local_2);
        }
        if (local_1)
        {
            s_object_marker local_3;
            if (function_b8d30(arg_0, 0x4000095, &local_3, 1, false) > 0)
            {
                char local_4 = local_0->index1f6;
                if (local_4 >= 0 && local_4 < arg_2 && (!arg_1 || function_0bfe60(arg_1, local_4)))
                    function_112e20(&arg_3[local_4], local_1, &local_3.matrix);
                char local_5 = local_0->index1f7;
                if (local_5 >= 0 && local_5 < arg_2 && (!arg_1 || function_0bfe60(arg_1, local_5)))
                    function_112e20(&arg_3[local_5], local_1, &local_3.matrix);
            }
        }
    }
}

struct s_sound_label_play;
struct s_114c60
{
    long field_0;
    long field_4;
    real field_8;
    void const *field_c;
};

void sound_choose_permutation(long arg_0, s_sound_permutation_reference *arg_1, bool *arg_2);
long function_1891d0(long arg_0, long arg_1, s_sound_label_play const *arg_2);
void __stdcall function_20d570(short arg_1, long arg_0, long arg_2, void *arg_3);
void function_20fd50(long arg_0, long arg_1);

// @retail 0x114c60
void function_114c60(long arg_0)
{
    s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
    byte *local_1 = (byte *)local_0 + *(short *)((byte *)local_0 + 0x342);
    short local_2 = *(short *)(local_1 + 0x3c);
    if ((short)local_2 > 0)
    {
        local_2--;
        *(short *)(local_1 + 0x3c) = (short)local_2;
        if (!(short)local_2)
        {
            short local_3 = *(short *)(local_1 + 0x3e);
            if ((short)local_3 > 0)
            {
                *(short *)(local_1 + 0x3e) = (short)(local_3 - 1);
                *(short *)(local_1 + 0x3c) = duration_ticks_1145f0(1.5f);
            }
        }
    }
    short local_4 = *(short *)(local_1 + 0x42);
    if ((short)local_4 > 0)
        *(short *)(local_1 + 0x42) = (short)(local_4 - 1);
    short local_5 = *(short *)(local_1 + 0x40);
    if ((short)local_5 > 0)
        *(short *)(local_1 + 0x40) = (short)(local_5 - 1);
    if (*(short *)(local_1 + 0xc) > 0)
    {
        if (!local_1[0x48])
        {
            long local_6 = *(long *)(local_1 + 0x10);
            if (local_6 != NONE)
            {
                long local_7 = *(long *)(local_1 + 8);
                if (*(long *)(local_1 + 0x1c) == NONE)
                    sound_choose_permutation(local_6, (s_sound_permutation_reference *)(local_1 + 0x18), NULL);
                s_114c60 local_8;
                local_8.field_4 = *(long *)(local_1 + 0x10);
                local_8.field_8 = 1.0f;
                local_8.field_0 = local_7;
                local_8.field_c = local_1 + 0x18;
                *(long *)(local_1 + 0x54) = function_1891d0(arg_0, 0x4000095, (s_sound_label_play const *)&local_8);
            }
            function_20d220(*(long *)(local_1 + 0x1c), arg_0, *(word *)(local_1 + 0xe), (long const *)(local_1 + 0x20));
            local_1[0x48] = true;
        }
        short local_9 = *(short *)(local_1 + 0x4e);
        if ((short)local_9 > 0)
            *(short *)(local_1 + 0x4e) = (short)(local_9 - 1);
        short local_10 = *(short *)(local_1 + 0x4c);
        if ((short)local_10 > 0)
        {
            local_10--;
            *(short *)(local_1 + 0x4c) = (short)local_10;
            if (!(short)local_10)
                *(long *)(local_1 + 0x54) = NONE;
        }
        else
        {
            if (!local_1[0x4a])
                local_1[0x4a] = true;
            short local_11 = *(short *)(local_1 + 0x50);
            if ((short)local_11 > 0)
                *(short *)(local_1 + 0x50) = (short)(local_11 - 1);
        }
    }
    if (*(short *)(local_1 + 0xc) > 0 && !*(short *)(local_1 + 0x4e) && !local_1[0x49])
    {
        function_20d570(*(short *)(local_1 + 0xe), *(long *)(local_1 + 0x1c), arg_0, local_1 + 0x20);
        local_1[0x49] = true;
    }
    if (*(short *)(local_1 + 0xc) > 0 && !*(short *)(local_1 + 0x4c) && !*(short *)(local_1 + 0x50))
    {
        if (!local_1[0x49])
        {
            function_20d570(*(short *)(local_1 + 0xe), *(long *)(local_1 + 0x1c), arg_0, local_1 + 0x20);
            local_1[0x49] = true;
        }
        if (*(long *)(local_1 + 0x1c) != NONE)
            function_20fd50(arg_0, *(long *)(local_1 + 0x1c));
        *(short *)(local_1 + 0xc) = 0;
    }
    real local_12 = 0.0f - *(real *)((byte *)local_0 + 0x208);
    if (-0.1f > local_12)
        local_12 = -0.1f;
    else if (local_12 > 0.1f)
        local_12 = 0.1f;
    *(real *)((byte *)local_0 + 0x208) += local_12;
}

struct s_bit_owner;
long function_10eef0(long arg_0, bool arg_1, bool arg_2);
void __stdcall function_bf600(long arg_0, real arg_1, s_animation_frame_event const *arg_2);
void function_e6a20(long arg_0, long arg_1, bool arg_2, bool arg_3);
void function_e6b00(long arg_0, long arg_1, long *arg_2, long *arg_3);
bool function_bfc90(long arg_0);
void c_animation_channel_data_get(c_animation_channel const *arg_0, s_animation_data *arg_1);
bool function_10eea0(s_bit_owner *arg_0, short arg_1);
byte *function_10ee70(s_bit_owner *arg_0);
long bit_vector_count_bits(dword const *arg_0, long arg_1);
transform4x3f *function_ba160(long arg_0, transform4x3f *arg_1);
void c_animation_channel_node_position_get(c_animation_channel const *arg_0, point3f *arg_1, real arg_2, short arg_3);
point3f *transform4x3f_apply_point(transform4x3f const *arg_0, point3f const *arg_1, point3f *arg_2);
transform4x3f *function_b8bd0(long arg_0, short arg_1);
void function_e4300(long arg_0);
void function_e5840(long arg_0, vector3f const *arg_1, bool arg_2);
long function_10f5f0(long arg_0);
bool function_a7670(long arg_0);
void __stdcall function_d6bc0(long arg_0);
void function_1060a0(long arg_0, long arg_1);
void function_ba350(long arg_0, real arg_1);
bool function_10dc70(long arg_0);
bool function_10eaf0(long arg_0);
long g_55e70c;

PRIVATE __forceinline bool function_111651(c_animation_channel const *arg_0)
{
    return arg_0->graph_tag_index != NONE && arg_0->animation_id.index != NONE;
}

// MiniMax I (11-15): no new form, no lower score (557): the score is a desync rather than a count - our frame is
//   0x7c and retail's is 0x80, and `sub esp, 0x7c` is three bytes where `sub esp, 0x80` is six, so the two
//   listings compare unrelated instructions from the prologue on. The frame form with the decision byte in a slot
//   of its own needs a flag set by one test, which is kept only with a match, and the channel words that retail
//   passes whole to 0xe6a20 come from that caller's parameters, which are in another file. What still differs:
//   retail keeps the control pointer in esi and the object pointer at +0x1c where this build keeps the control
//   pointer in eax and the object at +0x20; the buffer address is re-formed after 0x1c7380; NONE is kept in esi
//   late; the tail's OR order.
// MiniMax H (11-14): no new form, no lower score (557): the score is a desync, not a count. Our frame is 0x7c and
// retail's is 0x80, and `sub esp, 0x7c` is three bytes where `sub esp, 0x80` is six, so the two listings compare
// unrelated instructions from the prologue on. With retail's frame (the decision flag in a byte of its own at +0x1b,
// as in `bool local_30 = false; if (local_6 || !local_28) local_30 = true;`) the streams line up and the honest
// count is about 680: retail keeps the control pointer in ESI and the object pointer at +0x1c where ours keeps the
// control pointer in EAX and the object at +0x20, and retail passes the channel's +0x14/+0x16 words whole to
// 0xe6a20 where ours passes bools. The frame form scores 681 with a body of 2579 bytes against retail's 2577, so
// the original stands. BLOCKED-BY 0xe6a20 (its parameters) and 0xe6b00.
// score 557 (was 566): earlier 566 (was 621), earlier 511 (was 670; 713 before round 92): frame 0x7c versus native 0x80; request/control/tag homes,
// request-byte normalization and selected validity expansion remain. Both arguments stay on the stack; ret 8 agrees.
// Earlier 666 (was 666): this round found no gain - the request pointer's three stack re-reads still need a
// pointer-to-parameter or volatile spelling the lane rules do not allow, and the const-reference spelling
// costs both callers in other lanes' files.
// Earlier 666 (was 666): this round found no gain - the request pointer's three stack re-reads need a
// pointer-to-parameter or volatile spelling the lane rules do not allow, and the const-reference spelling
// (663) costs both callers in other lanes' files.
// MiniMax R (10-31): no new form, no lower score.
// Earlier (666): this round found no gain - retail re-reads the request pointer from the stack three
// times and never registers it, spills the control pointer to [esp+0x24] and keeps the state in EBP, while
// ours caches the request pointer in EBP and the state in ESI, giving a 0x88 frame; spelling the argument as
// a const reference gains 3 but costs the two callers, so it was dropped.
// Earlier (666): Frame 0x80 agrees; request/control homes, validity expansion and ret 4 versus ret 8 remain.
// Earlier: frame 0x80 agrees; request/control homes, selected validity calls and ret 4 versus ret 8 differ.
// frame 0x80 agrees; request/control homes, selected validity calls and ret 4 versus ret 8 differ.
// Round 55: retail never enregisters the request pointer (esi holds the control pointer, spilled to
// +0x24) and copies the request bools at +8/+9 as plain bytes; its transition flag is a byte (+0x11).
// Request bools read as bool 707 (2545 bytes); with a bool transition flag 723 (frame 0x7c, but aligned
// diffs 496 -> 383); bool transition flag alone 710 (aligned 386); declared after the result 709; with
// only the +9 bool read 742. Retail's frame keeps a dword at +0x18 that ours does not.
// Earlier at 666 (was 666): Frame 0x80 agrees; request/control homes, selected validity calls and ret 4 versus ret 8 remain.
// frame 0x80 agrees; request/control homes and ret 4 versus ret 8 differ;
// ordinary validity inline 679; native final/override/validity 688/712/699; depth one 707;
// requested-name snapshots 709; inline plus native final/validity 696/707.
// ordinary-helper Boolean transition 712; native helper result 706;
// explicit helper result 679; size policy 1026; byte validity 679. Request/control
// homes and the second stack argument remain unresolved.
// request/control homes and second stack argument remain;
// force decision at use 723; late validity 677; final activity values 676;
// entry output scalars 679; early-invalid helper 710; late validity plus activity values 674.
// Request/control homes and second stack argument remain; native node selector 704, node ordinal 679, separate transformed point 686, completion cases first 679, early data construction 679.
// Request/control homes and the second stack argument remain;
// indexed three-channel completion 743; position field receiver 704; byte transition 711;
// direct eligibility 705; byte request flags 705. Opening body retained.
// Frame 0x80 agrees; request/control carriers and ret 4 versus ret 8 remain.
// Unsigned requested names 674; short held-slot count 674; word activity result 690; transition
// cases first 674; internal validity linkage 674. Original helper declaration restored.
// Forced validity on late-result body 707; reversed validity fields 722; fallback vector memcpy 674;
// current-frame request/workspace names 674; shared channel flag word 674. Opening body and helper retained.
// Validity tag/index scalars 702; native identifier value/reference 820/699; scalar independent tests 729;
// scalar/value/reference forced expansion 707/868/707; identifier-first scalar formals 702. Original helper and
// twelve calls restored.
// Round 222: word transition/override 672/714; byte permission/activity 694/674; separate final accumulator 666 kept plain; logical final OR 680; both native validity tests 716, with word transition 714; call-first/combined accumulator 666/666; byte activity with accumulator 669.
// Round 226: Boolean transition 710; byte override 666; byte permission 693; transition with
// override 710; transition with permission 662; both byte inputs 693; Boolean transition with both
// bytes 662; word transition with both bytes 704.
// Complete request value after/before initial activity 689/706; with all three request results
// constructed directly 705/712; complete library input copy after/before 689/706,
// with direct results 705/712. Native request record and copies restored; original interface retained.
// Late changed/forced status byte-bool, word-bool, bool-byte, bool-word, byte-byte, byte-word, word-byte,
// word-word: 666/676/666/693/666/693/676/682 (fast); all restored.
// Eight complete entry object/control/state/tag receiver lexical orders all 666; frame
// 0x80 unchanged, request ESI capture and tag/control homes remain. All names restored.
// Round 146: Complete channel-reference validity with bool/byte/short/long results 666/666/677/672;
// forced expansion 702/702/698/699. Original pointer helper, calls and body restored.
// frame 0x80 agrees; ours passes the request pointer in EAX (ret 4) where retail
// keeps both arguments on the stack (ret 8) and reloads the request pointer three times; retail keeps the
// control pointer in ESI early, the `force` flag in a byte at +0x11 and the force result in a byte at +0x1b,
// inlines every channel-validity test (ours calls it at the three 0x700005c checks) and passes the raw
// channel words to 0xe6a20 (`movzx`), whose contributor-owned definition takes bools: BLOCKED-BY 0xe6a20.
// Round 55: retail never enregisters the request pointer and copies the request bools at +8/+9 as plain
// bytes; its transition flag is a byte (+0x11). Request bools read as bool 707 (2545 bytes); with a bool
// transition flag 723 (frame 0x7c, aligned 496 -> 383); bool transition flag alone 710 (aligned 386);
// declared after the result 709; with only the +9 bool read 742.
// Tried: ordinary validity inline 679; native final/override/validity 688/712/699; depth one 707;
// requested-name snapshots 709; inline plus native final/validity 696/707; ordinary-helper Boolean
// transition 712; native helper result 706; explicit helper result 679; size policy 1026; byte validity
// 679; force decision at use 723; late validity 677; final activity values 676; entry output scalars 679;
// early-invalid helper 710; late validity plus activity values 674; native node selector 704, node
// ordinal 679, separate transformed point 686, completion cases first 679, early data construction 679;
// indexed three-channel completion 743; position field receiver 704; byte transition 711; direct
// eligibility 705; byte request flags 705; unsigned requested names 674; short held-slot count 674; word
// activity result 690; transition cases first 674; internal validity linkage 674; forced validity on
// late-result body 707; reversed validity fields 722; fallback vector memcpy 674; current-frame request/
// workspace names 674; shared channel flag word 674; validity tag/index scalars 702; native identifier
// value/reference 820/699; scalar independent tests 729; scalar/value/reference forced expansion
// 707/868/707; identifier-first scalar formals 702; word transition/override 672/714; byte permission/
// activity 694/674; separate final accumulator 666; logical final OR 680; both native validity tests
// 716, with word transition 714; call-first/combined accumulator 666/666; byte activity with
// accumulator 669; Boolean transition 710; byte override 666; byte permission 693; transition with
// override 710; transition with permission 662; both byte inputs 693; Boolean transition with both bytes
// 662; word transition with both bytes 704; complete request value after/before initial activity
// 689/706, with all three request results constructed directly 705/712; complete library input copy
// after/before 689/706, with direct results 705/712; late changed/forced status byte-bool, word-bool,
// bool-byte, bool-word, byte-byte, byte-word, word-byte, word-word 666/676/666/693/666/693/676/682;
// eight entry object/control/state/tag receiver lexical orders 666. Round 75: force-inline validity
// helper 702 (aligned 487 -> 476); validity result computed before the changed flag 668 (aligned 468);
// definition pointer computed second 663; both 665; with a Boolean force flag 706 (frame 0x7c, aligned
// 385); plus the force result as a flag set in a test 708 (aligned 361, frame still 0x7c).
// Round 187: primary/secondary request producers, original/input-first/complete branch:
// original/input 694; original/branch 708; input/original 722; input/input 727;
// input/branch 727; branch/original 713; branch/input 690; branch/branch 690.
// On the secondary input-first form (ret 8): tag second 694; state before control 694;
// Boolean transition 702; tag second with Boolean transition 702. Original body restored.
// Round 220: Control/state/both/tag/control-tag/state-tag/all receiver fields at every use
// 719/928/977/674/693/956/960; all with object-pool observations 1946. Original body restored.
// DH round 215: Eager native field comparisons with Boolean/byte/short/long
// results, ordinary inline 717/717/807/766; forced inline 726/726/872/829. Original
// short-circuit helper, interface, request values and complete body restored.
// Round 30: Complete transition complement bool/byte/short/long 727/727/668/667; coupled with
// permission-override complement 727/727/668/667. Original flags, helper and body restored;
// request/control homes and ret 4 versus ret 8 remain.
// Round 258: Complete native channel-value validity input, ordinary bool/byte/short/long results
// 994/994/1001/993; forced 1000/1000/1013/1004. Original pointer helper and twelve calls
// restored; request/control homes and validity expansion remain.
// Round 386: existing native pair-validity helper by primary/case/both/tail/primary-tail/
// case-tail/all phases 701/666/701/745/751/747/753; native triple state guard 762.
// Original private validity helper, request/control homes and body restored.
// Round 169: native incoming record, mutable/readonly byte flags 666/666; word flags
// 675/675; dword flags 666/666; unsigned keys with byte/word flags 666/675. Original
// flat input accesses, external signature, request homes and complete body restored.
// Round 172: shared point-difference producer on the corrected frame 699;
// with actual transform/point/both/direction/transform-direction/point-direction/
// all workspaces uninitialized at entry, 699 each. Frame 0x80 and ret 4
// remain; original displacement statements and every lifetime restored.
// Round 174: control/state/tag receiver initialization at the completed request
// phase, seven subsets, 709/708/714/675/702/704/705; all with Boolean transition
// 725. Original initializers and body restored; request/control homes and ret 4
// versus retail ret 8 remain.
// Round 81: the request kept on the stack by a const reference to the parameter, read at the first use,
// the last use, the first two, the first and last, or once into a local: 663 each (ret 8 as in retail,
// first difference +0x23), but the request pointer is then cached in ESI where retail re-reads it, and the
// callers lose (0xdd360 281 -> 282, 0xefde0 715 -> 721).
// Round 83: the held-slot calls as a plain counted loop 666 (same code, kept); the 0xc000043 flag as one
// expression 700; the first request flag copied as a bool 673; the change test as one `||` 673; the
// validity and the forced flag ahead of the change test (retail's order) 686.
// Round 85: the validity helper as static inline or plain 666 (same code); the 0x700005c case's three
// bit sets in a forceinline helper 702 (every validity test then inline, 47 calls as retail); the request
// read through its address at every use 663 (ret 8; callers 0xdd360 282, 0xefde0 721), with the bit-set
// helper 691.
// Round 68 (lane 9, fast; aligned = difflib over the listing's instructions, baseline 705 instructions
// against retail's 703, opcode ratio 0.790): BLOCKED-BY 0xe6b00 too: retail's 0xe6b00 takes the unit index
// in EBX, ours in ESI, so its three call sites differ (its file was held by another lane this round). The
// channel-clear test `local_5 == 0x7000101 ? unknown7c == 0x400000c : local_5 == 0x400000c` always
// materialises a sete (also as its own enclosing if, 666, same code); retail's threaded branches come from
// `((local_5 == 0x7000101 && unknown7c == 0x400000c) || local_5 == 0x400000c)`, which gives retail's exact
// shape and instruction count (703) but 2553 bytes and 688 positional (opcode ratio 0.794); with the
// validity of channel 0 computed before the change flag as well (retail's order) 690 (ratio 0.804). The
// select compared once, `(local_5 == 0x7000101 ? unknown7c : local_5) == 0x400000c`, 714 (no threading);
// the existing vector3d_from_points3d for the node offset 699. Retail also re-tests the state's frozen bit
// before each channel update (ours drops it as already tested) and threads each block's frozen exit to the
// end; the four-block pattern is the same knowledge difference as in 0x113980.
// Round 209 (m3 lane 3, fast with the six queue functions and both callers; masked = difflib count with
// branch targets masked, baseline 333): no pointer to 0x111650 exists in the retail image, so its
// all-stack convention is LTCG's own choice. Retail holds the control pointer in ESI through the opening
// block and re-reads both parameters from their stack homes at each use; ours receives the request
// pointer in EAX and keeps it in ESI. Tried: the request through a const reference to the parameter
// (ret 8; a parameter-address form, keepable only with a match) with the +8/+9 flags read as bools 684 (callers 0xdd360 224 -> 223, 0xefde0 565 -> 562); the
// reference with the threaded channel-clear test `((local_5 == 0x7000101 && unknown7c == 0x400000c) ||
// local_5 == 0x400000c)` 665 (callers 223/562; the request is still loaded into ESI at entry); all three
// 692; bool flags with the threaded test 698; the definition pointer computed second with the threaded
// test 685. BLOCKED-BY 0xe6a20 (contributor) and 0xe6b00 (held file) as before.
// P349: Complete transition producers on the all-stack graph, bool/byte/signed-char/short, positive/complementary:
// 670/670/670/670/670/670/708/682. Kept the original-polarity Boolean transition, plain 670 at 2579/2577.
// Its zero/one/comparison stores use native byte home +0x11; the other forms are restored.
// Round 93 (m3 lane 9, fast with all six queue functions): retail keeps the second decision (local_6 ||
// !local_28) in its own byte at +0x1b (the dword ours lacks), cleared with the change flag and set by a
// conditional store; ours folds it into local_6's dead slot. As a flag cleared with the change flag and set by
// `if (local_6 || !local_28)` 662 (2584 B, frame 0x80; a flag set in a test, so not kept without a match);
// plus the +8/+9 request bytes read as plain bools 591 (2570 B, diagnostic); the channel test moved ahead of
// the change flag 743, with the flag form 722/723 (declared second/first), cleared late 734; the decision in
// the `if` condition 672 (frame 0x80), with the channel test inline too 671; `!local_28 || local_6` 656 (2565
// B, still the reused slot and retail's opposite order, not kept); `local_6 ? true : !local_28` 669.
// Kept: the +8/+9 request bytes read as plain bools 620 (retail copies them unnormalised), then the channel
// flags read once into a long local for the 0x4000/2 decision 511 (retail's movzx and 32-bit test); plain
// confirmed. Not kept: the bools with the decision in the `if` condition 607 (plain; it moves the counter
// block away from retail's layout, aligned 233 -> 503), with the channel test inline too 627; __forceinline on
// function_111651 (retail expands it at every site, ours keeps three calls) 565 at 2577 B on the bool form,
// with the flags local 621 (aligned 213); channel test first with either/both 692/698/694; the flag-set
// decision with both (diagnostic) 575, aligned 128. On 511: channel_9c flags as word/long local 510/512;
// result accumulated in local_10 513, with the word local 512; `return local_10 | ... | ...` 509. Left: the
// frame dword (the decision's own byte), BLOCKED-BY 0xe6a20 (contributor; retail passes the +0x14/+0x16
// words whole), the buffer address re-formed after 0x1c7380, NONE kept in ESI late, the tail's OR order. The
// request wants a two-name, two-bool record type for the parameter (declared in bipeds.cpp and vehicles.cpp).
// Walk b3A2 (2026-11-06, statement by statement against 0x111650..0x11205e, fast + align.py): no logic difference
// found. Checked: the request words (+0, +4, +8, +9), the parent test and its four-way local_4 chain (0x1116f1-0x1117af),
// every 0xe6b00 out slot (0x1118b4), the switch tree (0xa00001d, 0x9000020, 0x700005c, 0x800001c and the 0xc000043 /
// 0xd000042 / 0xe0000c2 half) and each case body, the node-offset float code (0x111a13-0x111a43, no x87 and no rounding),
// the 0x111010 / 0xc7070 tail, the decision (0x111c69-0x111cbb), the 0x10f430 call (pushes at 0x111cf5-0x111d05), the
// periodic block (0x111d6f-0x111dd8) and the three channel blocks (0x111ddf-0x112037), the 0.267f / 0.1335f constants
// (0x3e88b439 / 0x3e08b439) and the OR tail. Kept: the node offset through vector3d_from_points3d(&local_22,
// &local_23->position, &local_19) (retail takes the position pointer once, `add eax, 0x28` at 0x111a1e, then [eax+4],
// [eax+8]; the written-out subtractions re-add the offsets); a NEW use of that shared inline in this file (visible through
// globals.h already) for the full check. The fast score reads 621 (was 511) only because the listing is positional and
// ours now has 701 instructions against 703 (align.py: 113 hunks, ratio 0.779, unchanged).
// Precision/type findings NOT kept (each needs other files or is a score-only form), with fast numbers on this base:
//  - 0xe6a20 (called only here, 0x11182a, 0x111ec6, 0x111fce) gets the channels' +0x14/+0x16 words whole, zero-extended
//    (movzx), not bools: its `active`/`keep` are integers (it only tests bit 0) and the channel fields are words.
//    With unknown_0a76b0.cpp `long active, long keep` (0xe6a20 stays MATCH), unknown_1c62f0.h `word unknown14; word
//    unknown16;` and the calls passing the fields raw, together with the two forms below: 345 (branch agent/b3A2-xfile).
//    `word` parameters alone gave `xor/mov` instead of retail's movzx (624).
//  - retail's decision byte is its own stack slot (+0x1b, cleared at 0x111c87, set at 0x111cb6) and function_111651
//    is expanded at all 8 sites: `bool local_30 = false; ... if (local_6 || !local_28) local_30 = true;` gives frame
//    0x80 and the first 0x165 bytes identical (align ratio 0.78 -> 0.91), `__forceinline` on function_111651 expands
//    the three calls in the 0x700005c case (ratio 0.93). A flag set in a test and a forced-inline helper are not
//    behaviour fixes, so they are not kept without a match.
//  - the channel-clear test as `((local_5 == 0x7000101 && unknown7c == 0x400000c) || local_5 == 0x400000c)` is retail's
//    threaded branch shape (0x111d14-0x111d33, the ternary always makes a sete); same behaviour, 622 against 621.
// Left (codegen only): the control pointer is cached in EBX where retail re-reads [esp+0x24] at each block, and
// retail keeps the `graph_tag_index != NONE && !(flags & 1)` guards of the three channel blocks (0x111e03-0x111e0c)
// that ours folds into the block's own test; `mov edx, edi` for the s_bit_owner where retail re-forms `lea edx` (0x1119b5,
// 0x1119ca); local_28 (0x111c69) is computed before the change flag in retail but moving it up costs 684-707 (slot homes
// swap); the OR order of the tail (0x112045).
// Round 149 (m3 lane 8, plain): `__forceinline` on function_111651's definition (retail expands it at all eight sites)
// 621 -> 566 at retail's 2577 bytes (differing lines 609 -> 566, length term 12 -> 0; offset-masked aligned 138 -> 127,
// register-masked 98 -> 87). Kept although the line above did not keep it: the base changed, the length now equals
// retail's, and a forceinline declaration on an existing helper is an accepted form.
// Round 77 (m3 lane 15, fast with the five queue functions, plain confirmed 557 at 2573 B; aligned/masked 213/87 ->
// 204/78): kept 566 -> 557: the tail accumulated in local_10 (`local_10 |= function_10dc70(arg_0); local_10 |=
// function_10eaf0(arg_0); return local_10;`, retail's exact tail, 559 alone) and the channel word read once into `short
// active_flags` at each 0xe6a20 site, tested and passed (retail's `mov cx, [ebp + 0x14]; test cx, cx`, 564 alone). Also
// kept, same code: the typed biped/unit definition fields for +0x254/+0x1cc, and the existing
// s_animation_state::channel_update in place of its body written out in the three channel blocks. Tried on the tail
// base: local_28 computed first with local_30 as a flag 709 (2607 B); local_30 as a flag set in a test 579 (2579 B,
// frame 0x80, aligned 122, masked 80); local_29 as one expression 601. On 557: the request names through stored_names,
// directly or by a pointer, 557 (same code); the 0x800001c case's `local_5 != local_14` named once 638; the 0x9c
// block's flags read once into a long under a nested test 598; the flags word declared before the name in the 0x9c/0xbc
// blocks 597; re-measured the threaded clear test 629 (2560 B, masked 73) and `return local_10 | ... | ...` on 566 566
// (2579 B). Left: frame 0x80 (local_30's flag byte), the 0xe6a20 word arguments (BLOCKED-BY 0xe6a20), the bit owner's
// lea, local_28's position, NONE in ESI for the request guard and the weapon loop, and the unit index in EBX with
// control re-read across the channel blocks.
// M3 lane 3 r332 (fast; control 557, aligned 204, masked 78): retail keeps the flags test of the inlined
// channel_update (`cmp [state + 0x68]`, `test byte [state + 0x6c], 1`) inside each channel block where ours folds it
// into the block's own guard. The three guards as `!TEST_FIELD_BIT(local_2->flags & 1)` bring that test back in all
// three blocks 634 (2591 B, aligned 200, masked 74; a cast that steers, not kept: a lead); `(local_2->flags & 1) == 0`
// 557 (same code); one guard around the three blocks 609 (2559 B); validity computed first with the decision byte
// cleared beside the change flag and set by an `if` 704 (2603 B), with the TEST_FIELD_BIT guards 729 (2621 B).
// Body unchanged.
// M3 lane 11 r191 (plain checks with 0xe6a20; control 557, aligned 204, masked 78). HELD (needs the owner's OK):
// 0xe6a20 (a contributor's function) taking `long active, long keep` (its stack reference typed to match, 0xe6a20
// stays MATCH) and the three sites passing the channel's +0x14/+0x16 words whole through a `word` local and a `word`
// cast: 447 at 2537 B (aligned 175, masked 56; each site's `movzx` pair is then retail's), held as a patch; on it the
// clear test as `((local_5 == 0x7000101 && local_2->unknown7c == 0x400000c) || local_5 == 0x400000c)` 444 (2524 B,
// aligned 170, masked 51), local_28 computed ahead of local_29 710, and the decision in retail's shape (local_28
// first, local_29 and local_30 cleared together, local_30 set by `if (local_6 || !local_28)`) 659 (frame 0x80, first
// +0x28, aligned 145, masked 80: local_4 then stays in ESI where retail keeps it in its slot). On main's body: the three
// channel pointers declared ahead of the first channel block 617 (2578 B, aligned 284). Allocator reading: in the
// channel blocks the control pointer's tail range (priority 3) takes EBX and the unit index is split into four ranges,
// where retail holds the unit index in EBX from the periodic block on and re-reads the control pointer. Body unchanged.
// M3 lane 15 r171 (fast with 0x111590 MATCH; control 557). A stack-reference map of retail's listing puts the decision
// byte alone at +0x1b (bytes at +0x11..+0x13, the dword at +0x14, +0x18..+0x1a padding), so retail's one extra 1-byte
// home is the whole 4-byte frame difference; in this body the decision folds into the branches and owns no home.
// Forms: local_30 declared (not initialised) with the other flags at the top 557; local_28 declared there 557 (same code
// each); local_29's false initialiser moved up there 622 (2580 B); local_28 folded into local_30's expression 623
// (2563 B); local_9 declared ahead of local_8 557 (same code).
// M3 lane 13 r183 (fast; control 557, masked 78): the clear test as `(local_5 == 0x7000101 ? local_2->unknown7c :
// local_5) == 0x400000c` 626 (2557 B, masked 76); as an if/else with the clear written in each arm 624 (2562 B, masked
// 74); local_28 and local_30 computed ahead of local_29 687 (2579 B, masked 133); the 0x9c block's flags read once into
// a `word` under a nested test 557 (same code); the three active_flags locals typed `word` 557 (same code). Reading:
// retail re-forms the bit owner's address after the void 0x1c7380 call where ours keeps it in EDI (the callee-side
// reload pattern seen at other callers of void buffer fillers), and in the channel blocks the unit index (split into
// ranges, the longest at priority -4) loses EBX to the control pointer's tail range (priority 3). Body unchanged.
// M3 lane 5 r278 (fast with 0x111650; control 557). 0xe6b00 now matches and takes the unit index in EBX as retail, so
// it no longer blocks this function. Forms: the three channel blocks without their channel pointer locals (the
// address at each use) 778 (2722 B); the decision as a flag cleared and then set by `if (local_6 || !local_28)` 527
// (2579 B: frame 0x80 and every stack home are then retail's; a flag set in a test, a lead, not kept); that with
// local_28 computed first and the flag cleared beside local_29 704 (2603 B: local_4 then lives in ESI where retail
// keeps it in its slot); that flag form with the threaded clear test `((local_5 == 0x7000101 && unknown7c ==
// 0x400000c) || local_5 == 0x400000c)` 600 (2566 B); that flag form with flag7 read as a plain bit-field 596 (2574 B:
// `cmp byte, 0; jns` where retail has TEST_FIELD_BIT's `shr al, 7; test al, 1`). Still BLOCKED-BY 0xe6a20. Body
// unchanged.
// Four weapon slots through the existing accessor 624, through a typed begin/end 617, indexed on the animation
// object 557, its member range with a saved handle 617. Mask lookup and rank in their own scope 557; missing-bit
// fallback first with that scope 548 at 2577 bytes, fallback first alone 557. NOT kept: order. Both still use a 0x7c
// frame. Using one mask for the shared bit test and rank gives 616 with either lifetime. Guarded node cases 557,
// the object kind and all four handles through the weapon view 628, inclusive node population across the lookup 617.
// GB r67 (27 fast trials with 0x111590/0x113910/0x10eef0/0xe6a20/0xe6b00/0x10dc70/0x10eaf0 all MATCH; control 557,
// aligned 208, masked 185): decision as `bool local_30 = false; local_30 |= local_6 || !local_28;` 554 (2579 B,
// aligned 188, masked 164; promotes to a 4-byte slot, -3 under keep bar); decision via `if (local_6 || !local_28)
// local_30 = true;` (match-only lead) + renamed byte/dword slots + channel-9c check inside its guard + word flags +
// threaded clear 597 (2568 B, frame 0x80, aligned 108, masked 71: all 18 stack homes match retail). Other forms:
// channel-9c check moved inside its guard alone 572 (2575 B, aligned 201, masked 179), threaded clear alone 629
// (2560 B), decision `local_6 | !local_28` or `(bool)(...)` 604, ternary or early-init/or-self 557, early `|=` 731,
// validity-first `|` 696 / plain 691, merged l28/l29 742, renamed slots / typed request / local_16-local_15 swap /
// weapon_short / channel-9c word flags all 557, channel-9c long flags 598, `oreq` + channel-9c inside 621 (aligned
// 180, masked 152), control declared after state 558, re-fetched control in channel blocks 714, weapon pointer loop
// 612, `local_10 |=` in the three channel blocks 651. Still BLOCKED-BY 0xe6a20. Body unchanged.
// M3 lane GD r9 (24 fast trials with 0x111590/0x113910/0x10eef0/0xe6a20/0xe6b00/0x10dc70/0x10eaf0/0x10ff40/0xcbd50
// all MATCH; control 557 at 2573/2577 B, +0x0, fr=0x7c, al=316, mk=106): inlining `local_6 || !local_28` (or `!local_28
// || local_6`, or `bool local_28 = !function_111651(...)` with `|| local_6 || local_28`) directly in the `if` recovers
// retail's `fr=0x80` and all 18 stack homes (`+0x28`) without a flag-set-in-test, but the 3-way `||` moves the 0x10f430
// arm after the periodic block: 608 (2593 B), `!local_28 || local_6` 608 (2593 B), negated `local_28` 618 (2598 B),
// `local_28` first 613/612/690, with threaded clear 613, with channel-9c active check inside 622/610, with `dword
// flags_9c` 620/608/615 (al 195-208). On main's fr=0x7c base: `dword flags_9c = local_34->flags` + channel-9c active
// check inside 572 (2573 B, al 147, mk 94); `word flags_9c` nested without bool cast 578 (al 148, mk 103); `(flags &
// 0x4002) != 0x4002` 555 (-2, under bar); nested `if (!(local_2->flags & 1))` chain across the 3 channel blocks 616
// (with 9c inside 616, with `|=` 608); `byte local_30 = 0; local_30 |= ...` 554 (-3, under bar); `local_30 = local_6`
// early + `|= !local_28` 604; `!local_28 || local_6` 623; `0x7000101` compared first in local_29 556 (-1); `|=` +
// threaded clear 626; `base_channel` pointer local for `&local_2->channels[0]` 557 (same code). Still BLOCKED-BY
// 0xe6a20 (contributor-owned). Body unchanged.
// M3 lane 8 r280 (fast screen; control 557, aligned 170 / register-masked 140 by a difflib count over the listing):
// local_29 as one direct `||` expression 555 (2575 B; under the bar); that with local_28 and local_30 written into the
// `if` 618; local_28 computed ahead of local_29 742 (2510 B); the three `(bool)` casts on shifted bit tests dropped
// 533 (2581 B) but aligned 171 / masked 142 (the 0x9c block loses retail's `shr ecx, 0xe; test cl, 1`; each cast
// alone 557/557/622, pairs 618/616/624: numbering noise, not kept). Lead (a flag set in a test, match-only): the
// direct local_29 with the decision byte cleared up front and set by `if (local_6 || !local_28)` 519 at retail's
// 2577 B (aligned 88, masked 55). Diagnostic on that lead with the held 0xe6a20 change (`long active, long keep`, the
// three sites passing the +0x14 word and a `(word)` +0x16, 0xe6a20 MATCH): 350 at 2545 B (aligned 66, masked 47; the
// first block is then retail's to +0x1cb), held as a patch; left there: retail tests channel 0 before local_29 and
// clears both flags from one zero (that order 659 at 2568 B: local_4 then lives in ESI), the clear test's branch
// shape (ours materialises it with `sete`), NONE hoisted into ESI ahead of the periodic test, the resource request's
// two field reads in the other order, and the tail's registers (retail holds the unit index in EBX and re-reads the
// control pointer at each channel block). Body unchanged.
// M3 lane 8 r282 (H2M_FAST with 0x111590/0x113910/0x10eef0/0xe6a20/0xe6b00/0x10dc70/0x10eaf0 MATCH each run;
// control 557, aligned 208). Tried whether the name-change tests and the restart decision were small inline
// routines of their own: local_29's two tests through one `requested != playing && requested != 0x7000101`
// helper 557 (same code); the decision as a helper taking local_6 and the channel 623 (2563 B, aligned 201), the
// same with the name helper too 623, both helpers with the decision computed first 771 (2480 B, aligned 362);
// the decision as a helper taking local_6 and local_28 557 (same code). Still BLOCKED-BY 0xe6a20. Body unchanged.
// M3 lane 14 r205 (fast screen with 0x113910 and 0x1103a0; control 557, 208 rows aligned with stack offsets masked).
// Beyond the frame shift the aligned rows are the decision block, the 0xe6a20 word arguments, the bit owner's address
// re-formed after the 0x1c7380 call, NONE in ESI and the unit index in EBX in the tail, and the request call's register
// arguments (ours loads +0x74 then +0x78, retail +0x78 first, as the matched 0x1cd070 does). Forms: `local_14` declared
// ahead of `local_13` 557 (same code); the periodic test as `== 0` 557 (same code); the periodic resource guard with
// the flags test first 557 (aligned 211); the 0x113910 result computed after the two request reads 674; the 0xc000043
// case's flag as one direct expression 615 (2575 B). Still BLOCKED-BY 0xe6a20. Body unchanged.
// M3 lane 16 r241 (fast screen with 0xe6a20, 0xe6b00, 0x113910 and 0x111590, all MATCH; control 557, 2573/2577 B).
// Retail re-tests the state's frozen bit inside each expanded channel update although the block's own guard has just
// tested it; ours folds that test away. On the held 0xe6a20 change (lane 8 r280's 350): the three channel guards
// through the existing field-bit test macro 328 (2563 B); plus the threaded clear test `(local_5 == 0x7000101 &&
// unknown7c == 0x400000c) || local_5 == 0x400000c` 318 (2558 B; held as a patch, needs 0xe6a20's owner); on 318,
// local_28 computed first 637, retail's decision shape (local_28 first, local_29 and local_30 cleared together, both
// set by ifs) 644. On main: the guard forms with the threaded test 607 (2578 B); the decision byte lead re-measured
// 519 (2577 B, match-only flag); that lead with the guard forms and threaded test 592. Rank order: the entry lookup's
// index product (depth 3) sorts above the pool-data load (depth 2), giving `[edx + edi + 8]` where retail has
// `[edi + edx + 8]`. Still BLOCKED-BY 0xe6a20. Body unchanged.
// M3 lane 15 r202 (fast screen; control 557, aligned count with stack offsets, globals and call targets masked 121):
// the periodic request's three names through `stored_names` (mode, weapon_class, weapon_type: matched 0x1cd070's
// spelling) 557 (same code; the +0x74/+0x78 loads keep our order); every unknown70/74/78/7c read through
// `stored_names` 557 (same code); the bit owner named once for 0x10eea0 and 0x10ee70 557 (same code; its address
// stays in EDI where retail forms it again after the 0x1c7380 call); `bool local_28;` declared at the top 557 (same
// code); local_29 and local_30 declared at the top and assigned in place 622 (2580 B). Still BLOCKED-BY 0xe6a20.
// Body unchanged.
// M3 lane GC r21 (15 compiled untried fast trials with 0xe6a20, 0xe6b00, 0x113910, 0x111590, 0x10ff40, 0x1cb5b0 and
// 0x1cd070 all MATCH each run; control 557 at 2573/2577 B, +0x0, fr=0x7c, off=310, mk=92; header and body restored):
// main's `local_30 = local_6 || !local_28` coalesces `local_30` into `local_6`'s dead `+0x11` slot, whereas initializing
// `local_30 = false` ahead of `local_6`'s read overlaps their live ranges and recovers retail's `fr=0x80` and all 18
// stack homes (`+0x28`, exact `+0x3c`/`+0x48` for `local_9`/`local_8`). Multi-if `local_30` accumulation (`if (local_29
// && ...) local_30 = true; if (local_30)`): with `local_30 = local_6 || !local_28` 557 (same code) / `local_28` first 691
// / direct `local_29` 555; with `local_30 = false; if (local_6 || !local_28) local_30 = true;` 526 (2578 B, +0x28,
// fr=0x80, al=150, mk=88; NOT kept: flag set in test, match-only) / `local_28` first 704 / separate `local_6` and
// `!local_28` ifs 615 / + ch9c inside + nested clear `if` 598 (2567 B, off=131, mk=73); nested clear `if` alone 629;
// `byte local_8` + `dword local_9` 612; `local_6 || !local_28` first in `if` 676; `local_30` first in `if` 617. Real
// 1-bit `flag0 : 1` union on `s_animation_state::flags` tested via `!TEST_FIELD_BIT(local_2->flag0)` at the 3 channel
// guards restores retail's re-tested `test byte ptr [ebp+0x6c], 1` inside all three inlined `channel_update` calls
// without a cast: alone 634 (2591 B, mk=87), + ch9c inside 637 (off=138, mk=78), all 5 guards 637, + multi-if `local_30`
// + nested clear `if` 591 (2585 B, fr=0x80, +0x28, off=127, mk=69). Still BLOCKED-BY 0xe6a20. Body unchanged.
// M3 lane GC r23 (11 untried fast trials with 0x111590/0x113910/0x10eef0/0xe6a20/0xe6b00/0x10dc70/0x10eaf0 all MATCH
// each run; control 557 at 2573/2577 B, +0x0, fr=0x7c, al=316, mk=106): reusing `local_6` via `if (!local_28) local_6 =
// true;` 636 (2557 B, al=301, mk=101) or `local_6 |= !local_28;` 602 (2573 B, al=273, mk=119); explicit `else { if
// (!((++g_55e70c ^ arg_0) & 0xf)) ... }` 557 (same code); `do { if (local_2->flags & 1) break; ... } while (0);` over
// the 3 channel blocks (shared frozen exit, ch9c check inside) 1330 (3096 B, fr=0x80, +0x28: loop inlining bonus expands
// deeper calls); `short local_17` (pelvis node index) 614 (2575 B); `short local_20` (bit count) 557 (same code);
// `word channel_flags` at channel 0 614 (2576 B); nested `if (frame_count > 1)` in channel 0 557 (same code); named
// `effective_action` in the clear check 626 (2557 B); `dword flags_9c` nested in channel_9c (active check outside) 598
// (2571 B); tail calls stored into `bool a`/`bool b` before `local_10 | a | b` 562 (2575 B). Retail's `cmp [ebp], -1;
// je 0x111c7a` jump-threads straight to `xor cl, cl` (channel-0 validity false), confirming `local_28` originally sat
// ahead of `local_29`, though that order still moves `local_4` into ESI. Still BLOCKED-BY 0xe6a20 (contributor-owned).
// Body unchanged.
// @retail 0x111650
bool __stdcall function_111650(long arg_0, long *arg_1)
{
    s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
    s_unit_animation_control *local_1 = UNIT_ANIMATION_CONTROL(local_0);
    s_animation_state *local_2 = UNIT_ANIMATION_STATE(local_0);
    s_unit_animation_definition *local_3 = (s_unit_animation_definition *)TAG_BYTES(local_0->definition_index);
    long local_4 = 0x7000101;
    long local_5 = 0x7000101;
    bool local_6 = false;
    bool local_7 = false;
    bool local_8 = false;
    long local_9 = 0;
    bool local_10 = function_113910(arg_0);
    if (arg_1[0] != NONE && arg_1[0])
        local_4 = arg_1[0];
    if (arg_1[1] != NONE && arg_1[1])
    {
        local_5 = arg_1[1];
        local_8 = ((bool *)arg_1)[8];
    }
    if (local_0->parent_index == NONE)
    {
        if (local_2->unknown70 == 0x20001b3)
            local_4 = 0x20001b3;
        else if (TEST_FIELD_BIT(local_0->animation_frozen))
            local_4 = 0x6000086;
        else
        {
            byte *local_11 = (byte *)UNIT_ANIMATION_OBJECT(arg_0);
            if (*(short *)(local_11 + *(short *)(local_11 + 0x346) + 0x36))
                local_5 = 0x7000101;
            else
            {
                if (local_4 == 0x7000101)
                    local_4 = function_10eef0(arg_0, ((bool *)arg_1)[9], false);
                if (*((byte *)local_0 + 0x1f4) > 0)
                    local_4 = 0x7000039;
                if (*(long *)((byte *)local_1 + 0x2c) != NONE)
                    local_4 = *(long *)((byte *)local_1 + 0x2c);
            }
        }
    }
    if (function_111651(&local_2->channels[0]))
    {
        byte *local_12 = (byte *)UNIT_ANIMATION_OBJECT(arg_0);
        local_2->update(function_bf600, arg_0,
            (unsigned long)(long)*(short *)(local_12 + 0x110) >> 5,
            (s_blend_orientation *)(local_12 + *(short *)(local_12 + 0x10e)),
            (s_blend_orientation *)(local_12 + *(short *)(local_12 + 0x112)));
        long local_13 = local_2->unknown70;
        long local_14 = local_2->unknown7c;
        short active_flags = local_2->channels[0].unknown14;
        if (active_flags)
            function_e6a20(arg_0, local_14, (active_flags & 1) != 0, (local_2->channels[0].unknown16 & 1) != 0);
        if (!(local_2->flags & 1) && (local_2->channels[0].flags & 1) &&
            !(local_2->channels[0].unknown11 & 9) && local_2->channels[0].function_1c6440()->frame_count > 1)
        {
            local_10 = true;
            if (local_2->channels[0].unknown11 & 0xa)
            {
                long channel_flags = local_2->channels[0].flags;
                if ((channel_flags & 0x4000) && (channel_flags & 2))
                    local_6 = false;
                else if ((channel_flags & 0x4000) && !(local_1->flags & 0x100))
                {
                    local_2->flags |= 1;
                    local_6 = false;
                }
                else
                {
                    long local_15 = 0x7000101;
                    long local_16 = 0x7000101;
                    function_e6b00(arg_0, local_14, &local_15, &local_16);
                    if (local_15 != 0x7000101 || local_16 != 0x7000101)
                    {
                        local_4 = local_15;
                        local_5 = local_16;
                        local_7 = true;
                    }
                    switch (local_14)
                    {
                    case 0x800001c:
                    case 0xa00001d:
                        if (!*((byte *)local_0 + 0xaa) && !function_bfc90(arg_0))
                        {
                            long local_17 = ((s_biped_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(arg_0)->definition_index))->biped.pelvis_node_index;
                            if (local_17 != NONE)
                            {
                                s_animation_data local_18;
                                c_animation_channel_data_get(&local_2->channels[0], &local_18);
                                vector3f local_19;
                                if (function_10eea0((s_bit_owner *)&local_18, (short)local_17))
                                {
                                    long local_20 = bit_vector_count_bits((dword *)function_10ee70((s_bit_owner *)&local_18), local_17 + 1) - 1;
                                    transform4x3f local_21;
                                    function_ba160(arg_0, &local_21);
                                    point3f local_22;
                                    c_animation_channel_node_position_get(&local_2->channels[0], &local_22, 0.0f, (short)local_20);
                                    transform4x3f_apply_point(&local_21, &local_22, &local_22);
                                    transform4x3f *local_23 = function_b8bd0(arg_0, (short)local_17);
                                    vector3d_from_points3d(&local_22, &local_23->position, &local_19);
                                }
                                else
                                    local_19 = *g_4687a4;
                                function_e5840(arg_0, &local_19, local_5 != local_14 || local_4 != local_13);
                                local_6 = local_5 != local_14;
                            }
                        }
                        break;
                    case 0x700005c:
                    case 0x700005d:
                        if (function_111651(&local_2->channels[2]) && (local_2->channels[2].flags & 1))
                            local_2->channels[2].unknown11 |= 1;
                        if (function_111651(&local_2->channels[0]) && (local_2->channels[0].flags & 1))
                            local_2->channels[0].unknown11 |= 1;
                        if (function_111651(&local_2->channels[1]) && (local_2->channels[1].flags & 1))
                            local_2->channels[1].unknown11 |= 1;
                        break;
                    case 0x900001f:
                    case 0x9000020:
                    case 0x90006b2:
                        if (!*((byte *)local_0 + 0xaa))
                        {
                            function_e4300(arg_0);
                            local_6 = true;
                        }
                        break;
                    case 0xe0000c2:
                        function_11b710(arg_0, local_4);
                        local_7 = true;
                        break;
                    case 0xd000042:
                        local_6 = false;
                        break;
                    case 0xc000043:
                        {
                            bool local_24 = false;
                            if ((bool)((local_3->flags >> 1) & 1))
                            {
                                if (function_10f5f0(arg_0) != 0xd000042 || (*((byte *)local_0 + 0xc1) & 1))
                                    local_24 = true;
                            }
                            if (!function_a7670(arg_0) && local_24)
                                function_d6bc0(arg_0);
                            else
                            {
                                local_1->flags |= 4;
                                local_2->flags |= 1;
                            }
                        }
                        break;
                    }
                    if (!function_111010(arg_0))
                    {
                        local_6 = true;
                        if (local_5 == 0x7000101)
                            local_5 = 0x400000c;
                    }
                    long local_25 = local_0->parent_index;
                    if (local_25 != NONE && function_0c7070(arg_0))
                    {
                        s_unit_definition *local_26 = (s_unit_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(local_25)->definition_index);
                        byte *local_27 = (byte *)local_26->unit.seats.address + *(short *)((byte *)local_0 + 0x1fc) * 0xb0;
                        if ((bool)((*(dword *)local_27 >> 11) & 1) && *(short *)(local_27 + 0x3e) != NONE)
                        {
                            local_9 = 4;
                            local_4 = 0x7000101;
                            local_5 = 0x400000c;
                        }
                    }
                }
            }
        }
    }
    bool local_29 = false;
    if (local_4 != local_2->unknown70 && local_4 != 0x7000101)
        local_29 = true;
    if (local_5 != local_2->unknown7c && local_5 != 0x7000101)
        local_29 = true;
    bool local_28 = function_111651(&local_2->channels[0]);
    bool local_30 = local_6 || !local_28;
    if ((local_29 && (local_7 || function_1103a0(arg_0, local_5, local_8))) || local_30)
    {
        if (!function_10f430(arg_0, local_4, 0x7000101, 0x7000101, local_5, 0.0f, false, local_9 | 0x401))
        {
            if ((local_5 == 0x7000101 ? local_2->unknown7c == 0x400000c : local_5 == 0x400000c) && !(local_2->unknown6e & 1))
                local_2->channels_clear();
        }
        if (local_2->graph_tag_index != NONE && function_111651(&local_2->channels[0]) && !unit_animation_state_finished(local_2))
            local_10 = true;
    }
    else if (!((++g_55e70c ^ arg_0) & 0xf))
    {
        if (local_2->graph_tag_index != NONE && !(local_2->flags & 1))
            local_2->resources_request(local_2->unknown70, local_2->unknown74, local_2->unknown78, true, true);
        for (long local_32 = 0; local_32 < 4; local_32++)
        {
            long local_31 = ((long *)((byte *)local_0 + 0x218))[local_32];
            if (local_31 != NONE)
                function_1060a0(local_31, arg_0);
        }
    }
    if (!(local_2->flags & 1))
    {
        c_animation_channel *local_33 = &local_1->channel_dc;
        if (function_111651(local_33))
        {
            local_2->channel_update(local_33, function_bf600, arg_0);
            if ((local_33->unknown11 & 0xa) && TEST_FIELD_BIT(local_1->flag7))
            {
                local_33->clear();
                local_1->flag7 = false;
                function_114330(arg_0);
            }
            if (function_111651(local_33) && (local_33->flags & 1) && !(local_33->unknown11 & 9))
                local_10 = true;
        }
    }
    if (!(local_2->flags & 1))
    {
        c_animation_channel *local_34 = &local_1->channel_9c;
        if (function_111651(local_34))
        {
            local_2->channel_update(local_34, function_bf600, arg_0);
            long local_35 = local_34->unknown08;
            short active_flags = local_34->unknown14;
            if (active_flags)
                function_e6a20(arg_0, local_35, (active_flags & 1) != 0, (local_34->unknown16 & 1) != 0);
            if ((local_34->unknown11 & 0xe) && !((local_34->flags & 0x4000) && (local_34->flags & 2)))
            {
                if ((bool)((local_34->flags >> 14) & 1))
                    function_11b710(arg_0, local_2->unknown70);
                function_e6b00(arg_0, local_35, NULL, NULL);
                if (local_34->unknown08 == local_35 && !function_110fc0(arg_0))
                {
                    local_34->clear();
                    if (*((byte *)local_0 + 0xaa) != 1)
                        function_ba350(arg_0, 0.267f);
                }
            }
        }
        if (function_111651(local_34) && (local_34->flags & 1) && !(local_34->unknown11 & 9))
            local_10 = true;
    }
    if (!(local_2->flags & 1))
    {
        c_animation_channel *local_36 = &local_1->channel_bc;
        if (function_111651(local_36))
        {
            local_2->channel_update(local_36, function_bf600, arg_0);
            long local_37 = local_36->unknown08;
            short active_flags = local_36->unknown14;
            if (active_flags)
                function_e6a20(arg_0, local_37, (active_flags & 1) != 0, (local_36->unknown16 & 1) != 0);
            if (local_36->unknown11 & 0xe)
            {
                function_e6b00(arg_0, local_37, NULL, NULL);
                if (local_36->unknown08 == local_37 && !function_110fc0(arg_0))
                {
                    local_36->clear();
                    if (*((byte *)local_0 + 0xaa) != 1)
                        function_ba350(arg_0, 0.1335f);
                }
            }
            if (function_111651(local_36) && (local_36->flags & 1) && !(local_36->unknown11 & 9))
                local_10 = true;
        }
    }
    local_10 |= function_10dc70(arg_0);
    local_10 |= function_10eaf0(arg_0);
    return local_10;
}

/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state function_e70b0(long unit_index);
bool function_e4050(long object_index);
const long g_4408f8[8] = { NONE, 0, 1, 2, 2, NONE, NONE, 3 };
const long g_440918[8] = { NONE, NONE, 0x600008c, 0xc000043, 0xc000043, 0xd000042, 0xc000043, 0xc000043 };
const long g_440938[8] = { NONE, NONE, NONE, 0x6000086, 0x6000086, 0x6000086, 0x6000086, 0x6000086 };
const long g_46fc30[4] = { 0x600008b, 0x600008c, 0x600008d, 0x600008e };

/* the time a channel has played, in seconds (none when it plays nothing) */
static inline real channel_elapsed_seconds(c_animation_channel const *channel)
{
    real elapsed = 0.0f;

    if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
        elapsed = channel->frame_position * (1.0f / 30.0f);
    return elapsed;
}

// MiniMax R (11-16): no new form, no lower score (12): re-measured in this round's nine-address set, the body is 668 bytes and the frame is retail's 0x38 with the animation kept in EBX as retail keeps it; the twelve remaining differences are the swapped definition and control homes (ours +0x1c and +0x20, retail +0x20 and +0x1c) and the two flag bytes, which this build clears after the set test where retail clears esp+0x11 then esp+0x10 before the lookup test; the flag initialisation moved into the entry block does put the two clears where retail has them, but the control pointer then takes EBX and the animation is spilled to +0x14, so the body grows to 682 bytes (204, 205 with the two flag declarations swapped, 202 with the state declaration moved after the table reads); the definition declared before the control leaves both homes where they are and changes only the prologue's read order (20), const-qualifying either pointer changes nothing, and the state declaration moved past the table reads puts its offset read after the set read (16).
// MiniMax C (11-16): no new form, no lower score (12): the definition and control stack homes are still swapped (ours +0x1c and +0x20, retail +0x20 and +0x1c) and the two flag bytes are still cleared after the set test where retail clears esp+0x11 then esp+0x10; exchanging the two declarations, the definition before the control and the overlay before the animation all leave the homes where they are (20 to 23).
// MiniMax E (11-15): no new form, no lower score (12): the definition and control stack homes are still swapped (ours 0x1c and 0x20, retail 0x20 and 0x1c), and the two flag bytes are still cleared after the set test where retail clears esp+0x11 then esp+0x10.
// MiniMax S (11-15): no new form, no lower score (12); the permuter's reduced image scores 202 against the full image's 12, so it cannot search this body.
// MiniMax S (11-14): no new form, no lower score (12): the definition and the control still take each other's stack homes (retail keeps the control at +0x1c and the definition at +0x20) and the two flag bytes are still cleared after the set test where retail clears them in the entry block; declaring the definition before the control gives 20, moving the two flags ahead of the lookup rebuilds the function at 682 bytes and takes the neighbouring 0x112070 to 3418, and the permuter (15 tries) found no candidate, so the body stands.
// MiniMax A (11-12): no new form, no lower score (12); the definition and the control still take each
// other's homes (retail keeps the control at +0x1c and the definition at +0x20, ours the other way round) and
// the two flag bytes are still cleared after the set test where retail clears them in the entry block; this
// round's forms (the definition declared before the control, the overlay declared before the animation, the
// force flag declared first, and the two flags declared ahead of the lookup, which rebuilds the function at
// 682 bytes) all leave 12 or more, and the permuter found no candidate.
// MiniMax H (11-13): no new form, no lower score (12); the definition and control stack slots are swapped and the two flag bytes are cleared after the test here and before it in retail.
// MiniMax A (11-14): no new form, no lower score (12): the definition and control stack homes stay swapped
// (retail 0x20 and 0x1c against our 0x1c and 0x20) and the two flag clears stay after the lookup's branch
// where retail clears them before it (retail's 0x11 before its 0x10).
// MiniMax C (11-14): no new form, no lower score (12): the twelve differences are the six that store the
// definition and the control into each other's homes (ours keeps the definition at +0x1c and the control at
// +0x20, retail the control at +0x1c and the definition at +0x20) and the six that clear the two flag bytes,
// which retail does at +0x11 and then +0x10 before the lookup's branch and this build does at +0x10 and then
// +0x11 after it; exchanging the two flag declarations flips the store order but rebuilds the function at 687
// bytes and reads 217, and the permuter over the reduced image (16 tries) finds nothing below 12.
// MiniMax R (11-15): no new form, no lower score (12): the two remaining causes are the swapped control
// and definition homes (retail's definition at frame+0x10 and control at frame+0x0c, ours the other way
// round) and the two flag clears, which retail makes before the lookup's branch and we make after it;
// exchanging the control and definition declarations 20 (the prologue's load order changes and the homes
// do not move), the two flags before the animation lookup 204 and the same with the animation's NONE
// still first 205 (the animation then needs a home and the frame grows to 682 bytes), and the lookup
// written as a ternary with the flags before it 207 (681 bytes) are all worse than the kept 12.
// MiniMax R (11-16): no new form, no lower score (12): the animation still takes a four-byte home at +0x14, so the set, control and mode homes sit four bytes above retail's, and the two flag bytes are still cleared after the lookup's branch where retail clears them before it (retail +0x11, then +0x10).
// score 0 (was 12): matches retail (m3 lane 16 r232, the last paragraph of this note). Earlier header: score 12 (was 12): earlier 12 (was 44): earlier BLOCKED-BY 0xe70b0 (its return type) for the frame 0x3c versus 0x38, lifted in lane 16 r97. Measured from
// MiniMax b (11-06): no new form, no lower score; the action short's four-byte slot is the whole frame
// difference, and it can only be a two-byte compiler temporary if 0xe70b0 returns its two-byte result
// through a hidden pointer in EAX, as retail's 0xe70b0 does (its definition is in src/unknown_0a76b0.cpp
// and its caller 0xc98a0 is contributor code), so this stays BLOCKED-BY 0xe70b0.
// MiniMax A (11-04, run 41): no new form, no lower score (44); the frame is still 0x3c against retail's 0x38,
// which waits on 0xe70b0's return type.
// MiniMax D (11-01): no new form, no lower score.
// MiniMax A (11-07, run 54): no new form, no lower score (44); the frame is still 0x3c against retail's
// 0x38 (the action short keeps a 4-aligned slot and the two bytes under the flags go unused), which
// waits on 0xe70b0's return type.
// the frame top every slot agrees except the action short (ours 4-aligned below the 4-byte slots,
// retail 2-aligned with the two flag bytes under it) and the control/definition pair; VC7.1 gives a
// lone 2-byte local, word, char[2], one-short struct or inlined short parameter a 4-aligned slot, so
// the packing needs a 4-byte aggregate. Round 17: success exit as `*flag = result = true` 52 (kept,
// retail's AL store and length); control declared before state 61; definition declared last 55; flag
// initializations before the lookup 206; force flag declared first 52; block-scoped action 52;
// overlay initialized at its declaration 54. Round 19: the action query in an inline helper owning
// the short 167 (kept out of line, so the frame is 0x38 but the bytes stay at +2/+3), forceinline 145
// (0xe70b0 then inlines too), forceinline with 0xe70b0 declared noinline 52 (the inlined short is
// 4-aligned as well); control renamed so it sorts after definition 52 (slot unchanged); only the force
// flag initialized before the lookup 206.
// Returned action comparison plus a separate existing channel-copy statement recover
// native query/play ordering at retail length; the shared result exit is retained.
// frame 0x3c versus 0x38; the escaped action short has its own
// aligned slot. The action and seat queries match; returned action-pointer comparison
// and channel-copy/play argument scheduling still differ.
// frame 0x3c versus 0x38; action/decision packing and copy schedule differ.
// Retail packs the address-taken action short at +2 beside the two flag bytes;
// ours gives it a 4-byte slot. The action query now matches and returns its output pointer.
// Tried: native channel workspace 139; copy return to play 152; accumulated channel failure 177;
// unsigned word result 173; short table index 188; dword channel backing 152; direct copy chain 152;
// mode at use 196 (frame 56); repeated table index 152; mode after animation 157; direct action
// decision 163; actual overlay-bit result 224; converged play operations 152; control/tag/table role
// names 152 each; selected-overlay initialization 178; word play flags 150; signed success/force/both
// bytes 147/152/147; word channel backing 152; mode fallback 154; unsigned play mask, const tag view
// and success fallthrough 152 each; language-char result 147; unsigned-word force 164;
// signed-byte/word animated result 147/156; base success test 153; success/force/both initialized
// before selection 187 each; separate copy-return boundaries 142 (exact-only, discarded);
// base-channel entry/selection 147/147; animation-result home 147; receiver/workspace copy split
// 162/162, with base channel 162/162; success/force/both role names 147 each; unsigned
// lookup/animation/mode 147 each; action-result assignment/positive completion 161/161; direct
// success return 154; copy statement before the play call 162 (aligned diff 71 -> 65); copy with
// direct success return 165; bool result 152, with the copy 162, with copy and return 162.
// Returned action query with Boolean-result/copy-boundary/direct-return combinations
// 196/207/198/209/200/200/202/202; three-field decision records 198/212/220 (exact-only, discarded);
// returned query with entry result/result-and-force/result-and-action homes 200/200/200.
// Complementary success/overlay decisions, individually and together with native widths
// and constant entry initialization: 207/198/207/207/207/207/215/207; restored.
// Unchanged reduced control 198/684 differs from full 155/668; original code retained.
// Round 210: State/control/tag reads at every use 196/202/222; state-control/state-tag/control-tag/all
// 205/216/202/217; unit at every use 188, plain 195. Reduced unchanged control 198;
// all restored against full baseline 155. Action query now matches; its return-use forms
// previously grew the frame and remain excluded.
// DH round 215: Mutually exclusive base/overlay eligibility join with signed-byte/Boolean/
// byte/short success storage 172/165/172/159; paired true publication chained
// 172/166/172/159. Original decisions, copy expression and complete body restored.
// Round 30: Immutable set/mode/lookup results at entry in seven subsets, then all with the constant
// animation default at entry: 173/173/167/194/189/199/189/173 (expanded control 155).
// Original table observations and all lifetimes restored; frame 0x3c versus 0x38 remains.
// Round 258: Immutable mode at every use on the repaired query graph, plus lookup/query/native-
// channel subsets 191/191/192/192/182/182/181/181. Frame 0x38 forms regress; original
// observations, action test, copy chain and body restored.
// Round 386: action/set-decision/channel-backing lifetimes in seven subsets
// 155/156/156/155/155/156/156; all with native constructed channel 157.
// Fixed caller/request roots reproduce full 155; original body restored.
// Round 168: Native paired timing fields/header status/parent slot in seven subsets and all
// with a shared absolute object index 155 each. Original records, copy chain and body restored.
// Round 169: returned query with action/force/both/backing/action-backing/force-backing/
// all scopes 149/150/150/149/149/150/150; all plus native channel 265. Scoped query
// plus direct true exit 148, Boolean result 151, separate copy 129, actual flag value 149;
// separate copy with original shared exit 122, also with original action home 122 (plain, kept).
// Local action comparison on copy graph 132; Boolean result on query/copy graph 127.
// Round 172: consistent inline copy/indexed-play/both/base-play/copy-base/
// indexed-base/all summaries 155 each; all with the actual returned-action word
// test 149. The six-count gain fails the eight-count gate; every declaration,
// provider contract and the complete caller restored. Frame 0x3c remains.
// Round 172 DL: Escaped action-role name 122; complete query/play/overlay role names 122;
// Boolean aggregate with completed-success exit 127, also with those names 127.
// Whole availability decision on returned-query/separate-copy graph, signed/Boolean
// aggregate and shared/direct success exit 156/158/163/158. All restored;
// frame 0x3c versus 0x38 and small-home packing remain.
// Round 174: chained/result-first successful publication with signed/Boolean aggregate
// 122/122/128/128; two-use base-channel entry/set lifetimes with original/chained
// publication 122 each. Original body restored; frame 0x3c and short packing remain.
// DL176: Selected-set guard/call carrier with signed/Boolean aggregate and shared/direct success
// 69/61/71/61; consistent mode-at-use combinations 171/194/200/194; single renamed set with
// Boolean/signed aggregate 127/122. Keep the two-use selected-set carrier and Boolean aggregate,
// plain confirmed 61; frame 0x3c versus 0x38 and action-short packing remain.
// Round 81: control declared before definition and state 44 (kept; the entry schedule then
// matches); force before result 44; the flags (either order) before the animation default 207, after it
// 207/207; the animation default before the three table reads 44. Retail packs the action short
// 2-aligned beside the two flag bytes, which VC7.1 does for a compiler temporary: 0xe70b0 written as
// returning a two-byte class with a constructor by value (hidden return pointer in EAX, returned
// unchanged, as retail's 0xe70b0 does) gives frame 0x38 and 20 here, 12 with the declaration order
// kept above (the control/definition slots and the two flag stores before the lookup's branch remain).
// Round 83: animation chosen by a ternary 189; the action short declared first 218; the no-overlay and
// overlay-busy exits as `return false` 225/225; the animation default before the table reads with both flags
// cleared before the lookup's `if` 232 (the clears then sit where retail has them, but NONE goes to EDI).
// Round 85: flags cleared before a ternary animation lookup 210; force then result between the NONE
// default and the lookup's test 207; only the result declared first 207; the lookup table read at each use
// 44 (same code); the overlay pointer declared before the flags 44 (same code). The return-type fix stays
// blocked: 0xe70b0's caller 0xc98a0 is contributor code.
// Round 36 (plain checks; --fast builds this function differently, 219 on unchanged source): the
// action short declared after the overlay pointer 52 (identical); the action query in an inline
// bool helper owning the short 167 (stays a call; frame 0x38), force-inlined 145 (frame 0x38, flags
// still at +2/+3, and LTCG then inlines 0xe70b0, which retail calls). Declared first, between or
// before the flags: identical under --fast.
// Round 85: flags cleared before a ternary animation lookup 210; force then result between the NONE
// default and the lookup's test 207; only the result declared first 207; the lookup table read at each use
// 44 (same code); the overlay pointer declared before the flags 44 (same code). The return-type fix stays
// blocked: 0xe70b0's caller 0xc98a0 is contributor code.
// Round 68 (lane 9, plain checks; --fast gives 218-219 at 687 bytes for any edit, even one giving the same
// code): 0xe70b0 and 0xc98a0 now count as ours, but 0xe70b0's definition sits in a file another lane held this
// round, so the class return (frame 0x38) waits for the next round. The overlay test through the file's
// channel-validity helper 44 (same code); the `type < 3` test as its own enclosing if 44; the force decisions
// as an else-if ladder 44; play flags as a ternary 99; the selected mode as a ternary 205.
// N303: Disjoint action/channel scratch unions, byte/word/dword at entry/set/paired scopes,
// 17 each: frame 0x38 recovered, action still in channel scratch (exact-only). Native
// two-byte/word decision records with byte-order and constant-init point/order combinations
// 134/135/240/238/134/135/238/240. All grouped storage restored; original action/flag homes remain.
// Round 90: one-short array with returned query 44; two-short output first/second 39 each
// (action in channel scratch; NOT kept: under eight and wrong frame); scalar/one-short local
// comparisons 60 each; set-scoped scalar 44; set-scoped second-short output 39, with the
// predicate declarations swapped 39. Original executable body restored.
// Round 65 (m3 lane 1, plain): overlay initialised to NULL at its declaration 46; `*flag = false` after the
// three table reads 65; the action short in the innermost else block 44 (same code); the `force` flag in the
// set block 46, with the action short there too 46. The 0xe70b0 two-byte return still waits on held files.
// Round 209 (m3 lane 3, fast with all six queue functions; a fast check of this address alone builds it
// differently, 204-218 for any edit): still BLOCKED-BY 0xe70b0 (its file was held again). Tried: the
// e4050 test's header byte read through the object-header struct 44 (same code); the overlay-busy test
// on the bit field without TEST_FIELD_BIT 204 (681 B); `mode != NONE` tested before the parent/seat test
// 97; the definition as the typed definition struct with fields at +0x108/+0x110 44 (same code); the
// overlay pointer declared with the entry pointers 44 (same code).
// Round 93 (m3 lane 9, fast with all six queue functions): still BLOCKED-BY 0xe70b0 (its file avoided again).
// The channel workspace at function scope 44; `result = force_overlay = false;` after plain declarations 44;
// `*flag = false;` first, before the unit lookup 79 (669 B); the state looked up before the definition 54;
// action and overlay declared before the flags with force before result 44.
// Round 69 (m3 lane 13, plain; --fast still builds any edit at 687 bytes): still BLOCKED-BY 0xe70b0 (its file avoided
// again). The state looked up before control and definition 55; definition declared before control 52; control declared
// after state 52; the action short declared before the two flags 44; the `force` flag declared before the result 44;
// the `type < 3` test after the state test 84; the set passed directly with no selected-set local 120.
// M3 lane 16 r97: kept 44 -> 12 (plain): 0xe70b0 now returns its two-byte action state by value (a record with a
// converting constructor), so the action is the call's temporary, the frame is retail's 0x38 and the BLOCKED-BY is
// gone. Left: the set and mode homes exchanged (ours set +0x1c, mode +0x20), and the two flag bytes cleared after the
// animation lookup where retail clears them (+0x11, then +0x10) ahead of its test. Plain trials on it: the two flags
// declared ahead of the animation lookup, result first 204 or force first 205 (682 bytes each: any edit to these
// declarations rebuilds the function at 682 bytes); the flags between the animation's NONE and its lookup 203; set
// and mode declared mode first with the flags early 205.
// MiniMax C (11-09): score 44 (was 44): the reduced image's 0xe70b0 writes its two-byte result
// through the pointer it is handed in EAX, so the word at +0x14 is that result's home and the
// action short we still declare keeps a two-byte home at +0x10 that nothing reads; retail has no
// such home, which is the whole frame difference (0x3c against 0x38). Dropping the dereference
// (207), merging the two play calls into one ternary (75) and hoisting the query's call out of
// the test (60) all keep the frame at 0x3c; the short's home needs 0xe70b0's file, which is not
// in this round's list.
// MiniMax C (11-09): score 44 (was 44): the frame is 0x3c against retail's 0x38: retail packs
// the action short beside the two flag bytes (the two-byte value 0xe70b0 returns) and clears the
// two flags before the lookup's branch; the short's own home needs 0xe70b0's file, which is not
// Round 77 (m3 lane 15; fast with the five queue functions builds it at 668 B, alone any edit builds 687 B): kept the
// definition typed as the unit definition, with the hard/soft ping interrupt times for +0x110/+0x108 (same code).
// `definition` renamed to sort after `control`, and `control` renamed to sort after `definition` (re-measured): same
// code, so names do not order these two slots; definition declared before control 20 (re-measured on frame 0x38); the
// two flags at the top, before `*flag = false`, before the set read or before the lookup read, either order, 204/205,
// and between the NONE and the `if` 203 (all 682 B, lane 16 r97's shapes: the clears move into the entry block as
// retail, but animation goes to memory, NONE to EDX and control to EBX); control re-derived through
// UNIT_ANIMATION_CONTROL(unit) at the overlay address / the flag7 test / the flag7 set 111/117/218, in pairs
// 117/226/233; the definition read at each use 211 (re-measured). No untried natural form found for the slot pair:
// retail's order needs definition at least as heavy as control by reference count.
// MiniMax I (11-16): no new form, no lower score (12): the two flag clears still land in the set block where retail
// clears them (+0x11, then +0x10) in the entry block ahead of its lookup branch, and the definition and control homes
// stay swapped (retail +0x20 and +0x1c, ours +0x1c and +0x20); the two flags declared before the unit pointer 205 and
// after it 204 (682 bytes each: the animation spills to +0x14), the two flag declarations swapped 12 (the clear order
// then matches retail's, the placement does not), the control and definition declared with their initializers and then
// assigned 12 (the set and mode homes then match retail's, the pair does not), both the flags and the pair assigned
// separately 12; the permuter cannot search the function, because its reduced image scores 202 against the full
// image's 12.
// MiniMax B (11-13): no new form, no lower score (12): aligned the two listings instruction by instruction: the control and
// definition homes stay swapped (retail 0x0c and 0x10 against our 0x10 and 0x0c) and the two flag clears stay after the
// lookup's branch where retail clears them before it; retail also clears them in the other order (its 0x11 before its
// 0x10); declaring the definition first changes the prologue but not the homes (20), moving the clears before the branch
// restructures the function (203 to 205, and 204 with the clears before the animation), and swapping the two flag
// declarations changes nothing (12); the flags moved between the lookup read and the animation measure 204 at 682
// bytes, and the permuter cannot search the function at all, because its reduced image scores 202 against the full
// image's 12.
// MiniMax I (11-17): no new form, no lower score (12): the control and definition homes stay the other way round
// (retail +0x1c and +0x20) - declaring the definition first or the control after the state leaves them as they are
// (20) - and the two flag bytes are still cleared after the lookup branch where retail clears them before it.
// MiniMax C (11-17): no new form, no lower score (12): the definition and control homes stay swapped (ours +0x1c
// and +0x20, retail +0x20 and +0x1c) and the two flag clears stay after the lookup's branch; the definition
// declared before the control 20 (the load order rotates, the homes do not move), the two flags ahead of that
// branch 205 and the same with the two declarations swapped 203, and the lookup written as a ternary with the
// flags before it 208 (all 681 or 682 bytes, the animation to memory); the retail-like declaration order (unit,
// state, definition, *flag = false, set, mode, lookup, animation = NONE, control, force_overlay = false,
// result = false, the lookup's branch) 200 and the same with the control declared before the animation 200
// (682 bytes both: the definition reaches retail's home +0x20 and the two clears reach the entry block in retail's
// order +0x11 then +0x10, but the control takes EBX, the animation spills to a slot and the tag table moves from
// ESI to EDX, which rotates the prologue); the definition retyped void * with casts at both uses 12 (the homes do
// not move); the two flags declared at the top and assigned early 205 (682 bytes, the clears in the entry block in
// retail's order, the prologue still breaks); the state declared second 23 (the control's offset load and the tag
// table swap homes). Every spelling that puts the clears in the entry block perturbs the register allocation, and
// every spelling that moves the definition past the control leaves the pair of homes where they are, so the flag
// placement and the register allocation cannot be had together in one form. The reduced image's score depends on
// the address set: the nine-address set gives 12 at 668 bytes, 0x10ff40 on its own gives 217 at 687 bytes, so
// every measure here used the nine-address set.
// b16D (11-17) walk against retail, fast build on r852 (nine-address set, 12 at 668 B, unchanged; 0x1103a0 445 and
// 0xc98a0 199 unchanged, the six matched callees stay MATCH): walked every statement: the three table reads
// (0x10ff8f, 0x10ff9a, 0x10ffa5), the 0x7c/hard-ping branches (0x10ffeb, 0x11001b), the soft-ping jae (0x110113),
// the call arguments, the flag7 set and the *flag stores: all equal retail, so the 12 are only the homes of definition
// and control (retail +0x20 stored at 0x10ff84, +0x1c at 0x10ffb6; ours +0x1c and +0x20) and the two flag clears
// (retail 0x10ffba, 0x10ffbf, ahead of the je at 0x10ffc4). Outside pieces: 0xe70b0 already returns by value; the
// byte read at 0x110056 is the object header's type byte, and a typed field for it is the same code (12, not kept,
// as Round 209); channel_elapsed_seconds is file-local with this one use. Tried: definition and control through
// forceinline accessor functions 12 (same code), with the flags cleared early 205 (682 B); the clears before the
// lookup's branch in five places and every order of control/definition/state at the top 204/205 (682 B: control takes
// EBX, animation spills); control or definition (or both) declared after the lookup's `if` 156-188, with the clears
// early 177-198 (the 668 B ones, 191, reach retail's size and clear order but form control after the branch,
// where retail forms it before 0x10ffc4); animation initialised at the top 182, as a ternary 177; byte flags 36.
// Roasted-Codes (#1598, 11-28): definition, and separately control, bound as a const reference to the pointer
// (`* const &`) with the rest unchanged: 12 each at 668 B, the same code (only two constant-pool operands move); no
// combined form tried, and the homes of definition and control stay swapped.
// M3 lane 3 r333 (fast, ten-address set: 0xc98a0 and the seven callees MATCH, 0x1103a0 445; control 12): the frame view
// shows definition and control with 3 references each (the store, two loads); the packer breaks the tie by who reaches
// the count first, and definition's third (the soft-ping read) comes before control's third (the flag-7 set), so
// definition gets the lower home. Retail's order needs one more control reference or a later definition one. A
// forced-ranking search over the scheduler (40 of 1584) found nothing. Definition and control both bound `* const &`
// 12; the flags cleared ahead of the lookup's branch, the overlay flag first 205 (682 B); both by one chained store there
// 205; with both const bindings 205; with definition declared before control 205. In those early forms the two
// clears lift the entry block's candidate count from 21 to 23, so control (entry cost 6) ranks 64 and takes EBX from
// the animation, which retail keeps in EBX.
// M3 lane 5 r271 (reduced-image screens with 0xc98a0 and the seven callees, MATCH each run, 0x1103a0 445; control 12,
// aligned 10). Frame view on main: definition and control have 3 references each and definition reaches its third (the
// soft-ping read) first, so it gets the lower home; retail has the same three references to each home, so its order
// does not come from these counts alone. Allocator reading of the early-clear forms: the two clears add two candidates
// to the entry block, and the lookup (84 on main, 92 there) then finds only the animation's register free and takes it
// (main: EAX), so the animation is split. Forms: the overlay flag and the result cleared right after the lookup read,
// the overlay flag first 205 (682 B); at the function's top 205; that with control formed after the lookup read 202;
// the animation's NONE ahead of `*flag = false` with the clears after the lookup read 203; the animation's NONE ahead
// of the lookup read 203 (all 682 B); the lookup table read at each use with no lookup local 12 (same code), that with
// the clears early 182 (688 B). Body unchanged.
// The definition and control homes remain exchanged and the decision bytes clear after the lookup.
// Admitted set 193, clearing the rejected set 165, preselected soft key 201, soft key from table
// slot 225, remap by original slot 217, remap the slot before lookup 225, selected table record
// 197, separate probe key and playback slot 222, admitted set with soft key 202, optional overlay
// owner 208, selected channel against overlay 210, selected channel against base 31, unit timing
// subrecord 208, subrecord with overlay owner 206.
// The control and definition homes still exchange, and the decision bytes clear after the lookup.
// Optional hard limit 177, timed base channel 12, optional soft limit 100, timed overlay channel
// 215, validated frame-position field 101, playback mask at probe 209, mask from probe success
// 208, mask from lookup ordinal 214, mask and key resolved together 209, provisional key from
// lookup 190, provisional key with decisions initialized first 200, absent key from failed arm
// 174, absent key with decisions initialized first 174, optional key cell at lookup only 226,
// optional key cell with decisions initialized first 226.
// Definition and control homes still exchange, and the decision bytes clear after the lookup.
// Independent probe result 12, overlay decision from missing set 179, presence from slot/key 248/242,
// common output/result reset 205, three-way reset 205, positive/negative playback guard 105/105.
// Missing key on unsupported remap 12, separate probe/playback keys 197, dispatch key snapshot 12,
// early clears with split/dispatch keys 219/205, overlay until base admission 212, early clears
// with missing-key remap 205, four-name request at dispatch 12. Current overlay checked before
// destination selection 208, nullable current overlay 218, current set compared to requested
// set/key 197/31, key comparison with early clears 207, four-name request from entry 36,
// base-first dispatch with alternate overlay guard 121. Saved tag index resolved after the unit
// blocks 22, with early clears 205, at both time checks 165, after the request table reads 178.
// Using the seat-query result after an idle action scored 66, with a shared header slot 215,
// with the scaled displacement 239. Clearing both decisions before lookup scored 211/228/239.
// Discarding the occupied seat's mode scored 12, an optional mode cell 97, an optional seat
// field 87, reading the mode cell on admission 193. With early clears these scored 203/212/210/192.
// The two timing-field addresses captured at entry, one limit reselected for overlay, or one
// limit selected at each channel scored 12 each, or 203 each with early clears. At 12 the
// definition and control homes remain exchanged and the clears still follow the key lookup.
// M3 lane 3 r340 (fast screens list the eight retail callees 0xc8fc0, 0xe4050, 0xe70b0, 0x10f430, 0x1103a0, 0x1c6390,
// 0x1cbb50 and 0x1cbcb0: with them the reduced image builds this body at 668 B and 12, as the full check; without them
// 687 B and 217). Why the flag clears cannot move: retail clears both flags in the entry block, and so does any form
// that initialises them ahead of the lookup, but the entry block then references two more candidates, which lifts the
// control pointer (three references there) above the animation (one there), 64 against 57, so the control takes EBX
// and the animation spills (682 B). A forced compile with that one ranking reversed gives 8 at 668 B (only the
// definition and control homes and the order of the two clears left). Forms on the early clears: the two flags
// declared ahead of the lookup 204; that with the control offset read into a named short first 204; with the definition
// declared ahead of the control 204; the flags declared first, ahead of the flag store 204, ahead of the unit 204; as a
// two-element bool array 206 (the elements still count as candidates); the `force` flag declared first 205; the selected
// set copy dropped (`set` tested and passed directly) 190, with the `force` flag first 191; the last `goto done` (a jump
// to the next statement) dropped 204; the flag7 set written as `flags |= 0x80` 12 (same code), 204 with the early clears,
// 205 with the `force` flag first (the set still counts two control references). Body unchanged.
// The definition and control still exchange homes, and the two decision clears follow the lookup.
// Carrying the signed control, state or both unit offsets scored 178/171, 220/197, 233/216
// with late/early clears. Selecting the probe copy source at lookup or base admission gave
// 200/222 or 197/191, and selecting its scratch receiver 224/224 or 205/201.
// Reading and publishing the control flag word from entry, from overlay admission, or as the
// playback recipient scored 202/202, 204/204, 229/229. Reusing the probe source
// as the overlay channel, retiring it on base acceptance or dispatching by set, gave 166/161
// or 191/185. Reusing the scratch receiver instead gave 193/189 or 201/197.
// With early clears, using the base channel directly for timing and copying scored 158/193
// on retirement/set dispatch, or 167 when selected at the probe. The corresponding
// scratch receiver forms scored 158/213/179.
// M3 lane 16 r232 (fast screen with its nine callers and callees, each matched but 0x1103a0; control 12): MATCH, plain
// check with every function of this file, 0xc98a0 and the callees. Two changes, both needed. (1) The set reset written
// in each rename arm (`animation = 0x600008b; set = NONE;` / `animation = 0x600008d; set = NONE;`, the `else goto done`
// as before) instead of once after the chain: 12 -> 6 at 668 B, and the definition and control homes become retail's
// (the reset written first in each arm 6, same code). (2) `bool force_overlay = false; bool result = false;` declared
// ahead of `long animation = NONE;`, retail's clear order ahead of the lookup branch: 6 -> 0. Without (1) that
// declaration order is 205 (682 B). On (1): the flags between `animation = NONE` and the lookup test 192 (the control
// pointer loses EBX to the animation as in retail, but the second colouring pass then cuts the entry block off from
// every memory value's range: the control pointer's entry piece ends at its store, and its later piece takes EBP from
// the set); the force flag alone early 191, the result alone early 190; the flags first with the animation as a
// conditional expression 208 (681 B); the flags in the other order where main had them 6 (same code); the flags
// declared ahead of the `*flag = false` store 0 as well (not the kept spelling). Earlier this round, on main's body:
// both flags memory-resident (diagnostics, reverted at once) cleared early force first 111 (670 B), late 116, early
// result first 112; the early clears with the unit index, the flag pointer, the two out pointers (0xc98a0 then 29) or
// the side and value read through their own addresses 203 each (same code as the early form), those reads on main's
// form 12 (same code).
// @retail 0x10ff40
bool function_10ff40(long unit_index, long type, short side, short value,
    bool *flag, short *side_out, short *value_out)
{
    s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
    s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
    s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
    s_animation_state *state = UNIT_ANIMATION_STATE(unit);
    *flag = false;
    long set = g_440918[type];
    long mode = g_440938[type];
    long lookup = g_4408f8[type];
    bool force_overlay = false;
    bool result = false;
    long animation = NONE;
    if (lookup != NONE) animation = g_46fc30[lookup];
    c_animation_channel *overlay;
    if (set != NONE)
    {
        overlay = NULL;
        if (type < 3 &&
            (state->unknown7c != 0x600008c || !(channel_elapsed_seconds(&state->channels[0]) > definition->unit.hard_ping_interrupt_time)))
        {
            if (!function_1103a0(unit_index, set, true) || function_c8fc0(unit_index))
                force_overlay = true;
            else
            {
                if (function_e70b0(unit_index).value != 0 ||
                    (*((byte *)g_4e0300->data + (unit_index & 0xffff) * 12 + 3) == 0 && function_e4050(unit_index)))
                    force_overlay = true;
            }
        }
        if (animation != NONE)
        {
            byte channel_storage[sizeof(c_animation_channel)];
            c_animation_channel *channel = (c_animation_channel *)channel_storage;
            channel->copy_from(&state->channels[0]);
            if (!state->channel_play_indexed(channel, animation, side, value, 0, 0))
                force_overlay = true;
        }
        if (force_overlay)
        {
            if (animation == 0x600008c)
            {
                animation = 0x600008b;
                set = NONE;
            }
            else if (animation == 0x600008e)
            {
                animation = 0x600008d;
                set = NONE;
            }
            else
                goto done;
        }
    }
    if (set == NONE)
    {
        overlay = &control->channel_dc;
        if (TEST_FIELD_BIT(control->flag7) && overlay->graph_tag_index != NONE &&
            overlay->animation_id.index != NONE &&
            definition->unit.soft_ping_interrupt_time >= overlay->frame_position * (1.0f / 30.0f))
            goto done;
    }
    long selected_set = set;
    if (selected_set != NONE)
    {
        long selected_mode = 0x7000101;
        long play_flags = 2;
        if (animation != NONE)
            play_flags = 14;
        if ((unit->parent_index == NONE || *(short *)((byte *)unit + 0x1fc) == NONE) && mode != NONE)
            selected_mode = mode;
        result = function_10f430(unit_index, selected_mode, 0x7000101, 0x7000101, selected_set, 0.0f, false, play_flags);
    }
    if (animation != NONE)
    {
        bool animated;
        if (overlay)
        {
            animated = state->channel_play_indexed(overlay, animation, side, value, side_out, value_out);
            if (animated)
                control->flag7 = true;
        }
        else
            animated = state->play_indexed(animation, side, value, side_out, value_out);
        if (animated)
        {
            *flag = result = true;
            goto done;
        }
    }
done:
    return result;
}

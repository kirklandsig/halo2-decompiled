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
#include "vector_products.h"
#include "unknown_1e1f20.h"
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
	byte unknown2c[0x34 - 0x2c];
	c_type_709360 periodic_animation;
	byte unknown38[0x7c - 0x38];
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
	byte unknown00[4];
	long render_model_tag_index;
	byte unknown08[0x14 - 8];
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

/* the name of the state the unit's animation is in, NONE while it plays nothing */
// @retail 0x10f5f0
long function_10f5f0(long unit_index)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(UNIT_ANIMATION_OBJECT(unit_index));
	long result = NONE;

	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE)
	{
		result = state->unknown7c;
	}
	return result;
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

// whether the unit's current animation state and overlay let it be interrupted now (the state name and the
// overlay against fixed sets; the interruptibility and weapon-depletion flags when the unit is controlled). Each
// hand query looks the unit up again through its own copy of the object pool, as retail does.
// @retail 0x110ab0
bool __stdcall function_110ab0(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long name = state->unknown7c;
	long overlay = control->channel_9c.unknown08;
	long controlling = unit->field_13c;
	bool result = false;
	bool depleted = false;
	bool interruptible = false;
	if (controlling != NONE)
	{
		s_record_pool *first_objects = g_4e0300;
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			depleted = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		s_record_pool *second_objects = g_4e0300;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			depleted = false;
		if (state->channels[0].unknown14 & 0x10)
			interruptible = true;
	}
	if (function_c70b0(unit_index))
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


// whether a requested animation may replace the unit's current one (the state name and the overlay against fixed
// sets of requests). Each hand query looks the unit up again through its own copy of the object pool, as retail
// does, and both flags start from one cleared value.
// @retail 0x1103a0
bool __stdcall function_1103a0(long unit_index, long requested, bool allow)
{
	s_record_pool *first_objects = g_4e0300;
	s_record_pool *second_objects = g_4e0300;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = true;
	byte cleared = false;
	bool depleted = cleared;
	bool interruptible = cleared;
	if (unit->field_13c != NONE)
	{
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			depleted = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			depleted = false;
		if (state->channels[0].unknown14 & 0x10)
			interruptible = true;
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
			if (requested != 0x600008c)
				result = interruptible;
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
			result = requested == 0xc000043 || requested == 0xd000042 ? true : interruptible;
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
			if (requested == 0x400000c)
				result = allow;
			break;
		case 0x800001c:
		case 0xa00001d:
		case 0xb0005b8:
		case 0xc0005b7:
		case 0xe00003b:
		case 0xf00003a:
			result = false;
			break;
		}
	}
	bool overlay_interruptible = false;
	if (unit->field_13c != NONE && (control->channel_9c.unknown14 & 0x10))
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

bool function_cd660(long unit_index);
PRIVATE __forceinline bool function_111651(c_animation_channel const *arg_0);

PRIVATE __forceinline bool near_zero_112070(real value)
{
	return fabs(value) < 0.0001f;
}

PRIVATE __forceinline void update_slot_112070(s_unit_animation_slot *slot, bool active)
{
	function_1d9240((s_1d9240 *)slot, active, active ? 0.267f : 0.1335f);
}

PRIVATE __forceinline bool use_aiming_weight_112070(real weight, bool centered)
{
	return weight < 0.9999f || !centered;
}

PRIVATE __forceinline void bounds_112070(s_aiming_screen const *screen, real *bounds)
{
	bounds[0] = 0.0f - screen->right_frame_count * screen->right_yaw_per_frame;
	bounds[1] = screen->left_frame_count * screen->left_yaw_per_frame;
	bounds[2] = 0.0f - screen->down_frame_count * screen->down_pitch_per_frame;
	bounds[3] = screen->up_frame_count * screen->up_pitch_per_frame;
}

PRIVATE __forceinline void project_112070(transform4x3f const *matrix, vector3f const *v, vector3f *result)
{
	real x = v->i;
	real y = v->j;
	real z = v->k;
	result->i = matrix->forward.k * z + matrix->forward.j * y;
	result->i += x * matrix->forward.i;
	result->j = matrix->left.k * z + matrix->left.j * y;
	result->j += x * matrix->left.i;
	result->k = matrix->up.k * z + matrix->up.j * y;
	result->k += x * matrix->up.i;
}

// @retail 0x112070
void __stdcall function_112070(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_graph_tag *graph = state->graph_get();
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	void const *render_model =
		TAG_BYTES(((s_unit_animation_model *)TAG_BYTES(definition->object.model_tag_index))->render_model_tag_index);
	c_animation_channel channel;
	dword flags;
	if (function_111651(&control->channel_9c))
		control->channel_9c.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (function_111651(&control->channel_bc))
		control->channel_bc.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (function_111651(&control->channel_dc))
	{
		s_unit_seat_definition *seat = function_c8fc0(unit_index);
		if (unit_animation_control_channel_playing(unit_index) && seat && *(real *)((byte *)seat + 0x1c) > 0.0f)
			control->channel_dc.sample(render_model, *(real *)((byte *)seat + 0x1c), node_mask, node_count, transforms, 0, unit_index);
		else
			control->channel_dc.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	}
	if (control->animation_104.valid() && state->channel_play(&channel, control->animation_104, 0x400))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (control->animation_108.valid() && state->channel_play(&channel, control->animation_108, 0x800))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	word_flags_set(&control->flags, 5, false);
	word_flags_set(&control->flags, 6, false);
	if (!bit_vector_test(&definition->unit.flags, 11) && state->has_graph())
	{
		flags = 0;
		if (*(real *)((byte *)unit + 0x208) > 0.0f &&
			!UNIT_ANIMATION_CONTROL(UNIT_ANIMATION_OBJECT(unit_index))->periodic_animation.valid())
		{
			c_type_709360 id = state->overlay_default_get();
			if (id.valid() && state->channel_play(&channel, id, flags))
				channel.sample(render_model, *(real *)((byte *)unit + 0x208), node_mask, node_count, transforms, 0, unit_index);
		}
		if (state->unknown7c != 0xe0000c2)
		{
			if (TEST_FIELD_BIT(control->overlay))
			{
				for (long i = 0; i < 3; i++)
				{
					c_type_709360 id = control->overlays[i];
					if (id.valid())
					{
						real ratio = *(real *)((byte *)unit + 0x288 + i * 4) * 0.5f;
						ratio += 0.5f;
						if (ratio < 0.0f) ratio = 0.0f;
						else if (ratio > 1.0f) ratio = 1.0f;
						if (!near_zero_112070(ratio - 0.5f) && state->channel_play(&channel, id, flags))
							channel.sample_ratio(ratio, 1.0f, node_count, transforms, node_mask);
					}
				}
			}
			if (!bit_vector_test(&definition->unit.flags, 10))
			{
				vector2f angles;
				memcpy(&angles, g_4687c4, sizeof(angles));
				transform4x3f matrix;
				vector3f projected;
				function_b9fc0(unit_index, &matrix.forward, &matrix.up);
				cross3f_staged(&matrix.up, &matrix.forward, &matrix.left);
				bool active = false;
				c_type_709360 first = control->animation_fc;
				c_type_709360 second = control->animation_100;
				if (first.valid() || second.valid())
				{
					s_aiming_screen const *screen_a = NULL;
					s_aiming_screen const *screen_b = NULL;
					if (first.valid())
						screen_a = (s_aiming_screen const *)function_1daf30(graph, first);
					if (second.valid())
						screen_b = (s_aiming_screen const *)function_1daf30(graph, second);
					if (screen_a || screen_b)
					{
						project_112070(&matrix, (vector3f *)((byte *)unit + 0x168), &projected);
						function_11df30(&angles, &projected);
						word_flags_set(&control->flags, 5, true);
						if (screen_a) bounds_112070(screen_a, (real *)control->unknown04);
						else if (screen_b) bounds_112070(screen_b, (real *)control->unknown04);
						active = function_111590(unit_index, 4);
						if ((state->unknown7c == 0x700005c || state->unknown7c == 0x700005d) && !unit_animation_state_finished(state))
							active = false;
						bool angles_centered = near_zero_112070(angles.j) && near_zero_112070(angles.i);
						if (control->slots[4].unknown1)
						{
							real weight = function_1d9370((s_1d9240 *)&control->slots[4]);
							real blend = function_1d9370((s_1d9240 *)&control->slots[2]);
							c_animation_channel a, b;
							state->channel_play(&a, first, flags);
							state->channel_play(&b, second, flags);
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
										if (wa > 0.0001f && use_aiming_weight_112070(wa, angles_centered))
											a.sample_aiming(angles.i, angles.j, wa, node_mask, node_count, transforms);
									}
									if (wb > 0.0001f)
										b.sample_aiming(angles.i, angles.j, wb, node_mask, node_count, transforms);
								}
								else if (screen_a)
								{
									if (use_aiming_weight_112070(weight, angles_centered))
										a.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
								}
								else if (screen_b)
									b.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
							}
						}
					}
				}
				update_slot_112070(&control->slots[4], active);
				active = false;
				if (*(char *)((byte *)unit + 0x212) != NONE || unit->field_13c != NONE)
				{
					c_type_709360 id = control->animation_114;
					if (id.valid())
					{
						state->channel_play(&channel, id, flags);
						if (function_111651(&channel))
						{
							s_aiming_screen const *screen = (s_aiming_screen const *)function_1daf30(graph, id);
							if (screen)
							{
								project_112070(&matrix, (vector3f *)((byte *)unit + 0x18c), &projected);
								vector2f relative;
								function_11df30(&relative, &projected);
								word_flags_set(&control->flags, 6, true);
								relative.i -= angles.i;
								relative.j -= angles.j;
								bounds_112070(screen, (real *)control->unknown14);
								active = function_111590(unit_index, 5);
								if (control->slots[3].unknown1)
								{
									real weight = function_1d9370((s_1d9240 *)&control->slots[3]);
									if (weight > 0.0001f && (weight < 0.9999f ||
										!(near_zero_112070(relative.i) && near_zero_112070(relative.j))))
										channel.sample_aiming(relative.i, relative.j, weight, node_mask, node_count, transforms);
								}
							}
						}
					}
				}
				update_slot_112070(&control->slots[3], active);
			}
		}
	}
	if ((unit_weapon_view_get(unit_index)->current_weapon_index != NONE &&
		unit_weapon_view_get(unit_index)->next_weapon_index != NONE) == false)
	{
		if (control->animation_10c.valid())
		{
			flags = 0;
			if (control->slots[0].unknown1 && function_1d9370((s_1d9240 *)&control->slots[0]) < 0.0001f)
				flags = 0x400;
			if (state->channel_play(&channel, control->animation_10c, flags))
				channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		}
	}
	else
	{
		if (control->animation_10c.valid() && state->channel_play(&channel, control->animation_10c, 0x400))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		if (control->animation_110.valid() && state->channel_play(&channel, control->animation_110, 0x800))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	}
}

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

long function_10eef0(long arg_0, bool arg_1, bool arg_2);
void __stdcall function_bf600(long arg_0, real arg_1, s_animation_frame_event const *arg_2);
void function_e6a20(long arg_0, long arg_1, long arg_2, long arg_3);
void function_e6b00(long arg_0, long arg_1, long *arg_2, long *arg_3);
bool function_bfc90(long arg_0);
void c_animation_channel_data_get(c_animation_channel const *arg_0, s_animation_data *arg_1);
long bit_vector_count_bits(dword const *arg_0, long arg_1);
transform4x3f *function_ba160(long arg_0, transform4x3f *arg_1);
void c_animation_channel_node_position_get(c_animation_channel const *arg_0, point3f *arg_1, real arg_2, short arg_3);
point3f *transform4x3f_apply_point(transform4x3f const *arg_0, point3f const *arg_1, point3f *arg_2);
transform4x3f *function_b8bd0(long arg_0, short arg_1);
void function_e4300(long arg_0);
void function_e5840(long arg_0, vector3f const *arg_1, bool arg_2);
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

/* whether the state's animations are held where they are */
static inline bool animation_state_frozen(s_animation_state const *state)
{
    return (bool)(state->flags & 1);
}

/* whether the channel's animation is still running: advancing, and at neither its end nor its hold frame */
static inline bool animation_channel_running(c_animation_channel const *channel)
{
    return (channel->flags & 1) && !(channel->unknown11 & 9);
}

// @retail 0x111650
bool __stdcall function_111650(long arg_0, long *arg_1)
{
    s_unit_animation_object_header *header = &((s_unit_animation_object_header *)g_4e0300->data)[arg_0 & 0xffff];
    s_unit_animation_object *local_0 = header->object;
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
        word active_flags = local_2->channels[0].unknown14;
        if (active_flags)
            function_e6a20(arg_0, local_14, active_flags, (word)local_2->channels[0].unknown16);
        if (!(local_2->flags & 1) && animation_channel_running(&local_2->channels[0]) &&
            local_2->channels[0].function_1c6440()->frame_count > 1)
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
                                if (local_18.function_10eea0((short)local_17))
                                {
                                    long local_20 = bit_vector_count_bits((dword *)local_18.function_10ee70(), local_17 + 1) - 1;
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
    bool local_28 = function_111651(&local_2->channels[0]);
    bool local_29 = false;
    bool local_30 = false;
    if (local_4 != local_2->unknown70 && local_4 != 0x7000101)
        local_29 = true;
    if (local_5 != local_2->unknown7c && local_5 != 0x7000101)
        local_29 = true;
    if (local_6 || !local_28)
        local_30 = true;
    if ((local_29 && (local_7 || function_1103a0(arg_0, local_5, local_8))) || local_30)
    {
        if (!function_10f430(arg_0, local_4, 0x7000101, 0x7000101, local_5, 0.0f, false, local_9 | 0x401))
        {
            if (((local_5 == 0x7000101 && local_2->unknown7c == 0x400000c) || local_5 == 0x400000c) && !(local_2->unknown6e & 1))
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
    if (!animation_state_frozen(local_2))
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
            if (function_111651(local_33) && animation_channel_running(local_33))
                local_10 = true;
        }
    }
    if (!animation_state_frozen(local_2))
    {
        c_animation_channel *local_34 = &local_1->channel_9c;
        if (function_111651(local_34))
        {
            local_2->channel_update(local_34, function_bf600, arg_0);
            long local_35 = local_34->unknown08;
            word active_flags = local_34->unknown14;
            if (active_flags)
                function_e6a20(arg_0, local_35, active_flags, (word)local_34->unknown16);
            if (local_34->unknown11 & 0xe)
            {
                long channel_flags = local_34->flags;
                if (!((channel_flags & 0x4000) && (channel_flags & 2)))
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
            if (function_111651(local_34) && animation_channel_running(local_34))
                local_10 = true;
        }
    }
    if (!animation_state_frozen(local_2))
    {
        c_animation_channel *local_36 = &local_1->channel_bc;
        if (function_111651(local_36))
        {
            local_2->channel_update(local_36, function_bf600, arg_0);
            long local_37 = local_36->unknown08;
            word active_flags = local_36->unknown14;
            if (active_flags)
                function_e6a20(arg_0, local_37, active_flags, (word)local_36->unknown16);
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
            if (function_111651(local_36) && animation_channel_running(local_36))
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

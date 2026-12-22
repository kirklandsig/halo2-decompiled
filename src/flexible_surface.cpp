// @flags /O2 /arch:SSE /Gr
#include "shader_storage.h"
#include "view_context_storage.h"
#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"
#include "effects.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "vertex_inputs.h"
#include <math.h>
#include <xtl.h>

struct s_surface_vertex { point3f position, previous; vector3f normal; };
struct s_surface_attachment { short vertex, marker, unknown4; };
struct s_surface_record
{
	short salt, unknown2;
	long tag_index, object_index;
	real unknown_c;
	point3f origin;
	real speed;
	s_surface_vertex vertices[128];
	dword pinned[4];
	s_surface_attachment attachments[6];
	short attachment_count, unknown1256;
};
struct s_surface_rest_vertex { point3f position; real u, v; };
struct s_surface_link { long unknown0; long a : 16, b : 16; real length; long unknownc; };
struct s_surface_definition
{
	word flags, unknown2;
	long marker_name;
	byte unknown8[8];
	short columns, rows;
	byte unknown14[10];
	short iterations;
	real gravity, damping, wind_scale, tangent_drag;
	byte unknown30[0x1c];
	long vertex_count;
	s_surface_rest_vertex *vertices;
	long triangle_index_count;
	short *triangle_indices;
	long strip_index_count;
	short *strip_indices;
	long link_count;
	s_surface_link *links;
};
struct s_surface_object_flags { byte unknown0[0x10a]; word bit0 : 1, bit1 : 1, bit2 : 1; };
struct s_surface_object_header { short salt; byte flags, inactive; long unknown4; byte *object; };

static inline s_surface_record *surface_record(long index)
{
	return (s_surface_record *)(g_4e0338->data + (index & 0xffff) * 0x1258);
}
static inline s_surface_definition *surface_definition(s_surface_record *record)
{
	return (s_surface_definition *)g_4e3b44[record->tag_index & 0xffff].bytes;
}
static inline s_surface_object_header *surface_object_header(long index)
{
	return (s_surface_object_header *)(g_4e0300->data + (index & 0xffff) * 12);
}

static inline real surface_normalize_horizontal(vector3f *v)
{
	real length = (real)sqrt(v->i*v->i + v->j*v->j);
	if (!(fabs(length) < 0.0001f))
	{
		real inverse = 1.0f / length;
		v->i *= inverse; v->j *= inverse;
	}
	else
		length = 0.0f;
	return length;
}

void function_ba1d0(long, vector3f *, vector3f *);
real function_30bf0(vector3f *);
long function_155760(long);
long function_14de70(long local_player_index);
void object_widget_delete(long, long);
extern dword g_4ba034;
long g_55e710;
bool g_55e714;
real g_55ecd0;
vector3f g_55ecd4;

bool function_1171a0(long);
bool function_1173e0(long, long);
void function_117510(long);
void __stdcall function_117790(long);
void function_117a80(long);
void function_117dd0(long, vector3f *);
void function_118140(long);
void __stdcall function_118430(long);
void function_117080(long);

// @retail 0x1168a0
void __stdcall function_1168a0(real elapsed)
{
	long index = data_datum_index(g_4e0338, function_16bc00(g_4e0338, 0));
	while (index != NONE)
	{
		long slot = index & 0xffff;
		s_surface_record *const &record = surface_record(index);
		record->unknown_c = 0.0f;
		function_117790(index);
		function_118140(index);
		function_117510(index);
		function_117080(index);
		long next = index == NONE ? 0 : slot + 1;
		index = data_datum_index(g_4e0338, data_find_index(g_4e0338, next));
	}
}

// @retail 0x116980
long __stdcall function_116980(long tag_index, long object_index)
{
	long result = NONE;
	if (tag_index != NONE && object_index != NONE)
	{
		result = record_pool_allocate(g_4e0338);
		if (result != NONE)
		{
			s_surface_record *record = surface_record(result);
			record->tag_index = tag_index;
			record->object_index = object_index;
			record->unknown_c = 0.0f;
			if (!function_1173e0(object_index, result))
			{
				record_pool_release(g_4e0338, result);
				result = NONE;
			}
		}
	}
	return result;
}

// @retail 0x117080
void function_117080(long index)
{
	long object_index = surface_record(index)->object_index;
	if (object_index != NONE)
	{
		s_surface_object_header *header = surface_object_header(object_index);
		byte *object = header->object;
		if (!header->inactive && TEST_FIELD_BIT(((s_surface_object_flags *)object)->bit2) &&
			(real)(g_510c54->game_time - *(long *)(object + 0xbc)) * g_510c54->rate > 10.0f)
			object_widget_delete(object_index, index);
	}
}

// @retail 0x117100
bool function_117100(long index)
{
	bool result = true;
	long object_index = surface_record(index)->object_index;
	long root = NONE;
	while (object_index != NONE)
	{
		root = object_index;
		object_index = *(long *)(surface_object_header(object_index)->object + 0x14);
	}
	s_surface_object_header *header = surface_object_header(root);
	if (!header->inactive && g_4b9ed8 != NONE && function_155760(g_4b9ed8) == 0)
	{
		byte *object = header->object;
		if (function_14de70(g_4b9ed8) == *(long *)(object + 0x13c))
			result = false;
	}
	return result;
}

// @retail 0x1171a0
bool function_1171a0(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_object_marker markers[6];
	long order[6] = {0, 1, 2, 3};
	long marker_name = definition->marker_name;
	long object_index = record->object_index;
	record->attachment_count = function_b8d30(object_index, marker_name, markers, 6, false);
	long axis = 2;
	if (definition->flags & 2) axis = 0;
	for (long i = 0; i < record->attachment_count; ++i)
	{
		for (long j = i + 1; j < record->attachment_count; ++j)
		{
			if (markers[i].matrix.position.n[axis] > markers[j].matrix.position.n[axis])
			{
				s_object_marker temporary = markers[i]; markers[i] = markers[j]; markers[j] = temporary;
				long swap = order[i]; order[i] = order[j]; order[j] = swap;
			}
		}
	}
	if (record->attachment_count > 0)
	{
		real step = (real)definition->rows / (real)record->attachment_count;
		for (long i = 0; i < record->attachment_count; ++i)
		{
			s_surface_attachment *attachment = &record->attachments[i];
			long vertex;
			if (i == 0) vertex = 0;
			else if (i == record->attachment_count - 1) vertex = (definition->rows - 1) * definition->columns;
			else vertex = (long)(ceil(i * step) * definition->columns);
			attachment->marker = (short)order[i];
			attachment->vertex = (short)vertex;
		}
	}
	return record->attachment_count > 0;
}

// @retail 0x1173e0
bool function_1173e0(long object_index, long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	bool result = function_1171a0(index);
	if (result)
	{
		byte *object = surface_object_header(object_index)->object;
		point3f origin = *(point3f *)(object + 0x30);
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			point3f *source = &definition->vertices[i].position;
			s_surface_vertex *vertex = &record->vertices[i];
			vertex->position.x = source->x + origin.x;
			vertex->position.y = source->y + origin.y;
			vertex->position.z = source->z + origin.z;
			record->pinned[i >> 5] &= ~(1 << (i & 31));
		}
		for (long iteration = 0; iteration < 5; ++iteration) function_117790(index);
	}
	return result;
}

// @retail 0x117510
void function_117510(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	for (long i = 0; i < definition->triangle_index_count; i += 3)
	{
		short a_index = definition->triangle_indices[i];
		short b_index = definition->triangle_indices[i+1];
		short c_index = definition->triangle_indices[i+2];
		s_surface_vertex *a = &record->vertices[a_index];
		s_surface_vertex *b = &record->vertices[b_index];
		s_surface_vertex *c = &record->vertices[c_index];
		vector3f v, u, normal;
		vector3d_from_points3d(&a->position, &b->position, &v);
		vector3d_from_points3d(&a->position, &c->position, &u);
		cross3f(&v, &u, &normal);
		real length = normalize3d(&normal);   // unused in this build; retail's code needs the named result
		vector3f_add(&a->normal, &normal, &a->normal);
		vector3f_add(&b->normal, &normal, &b->normal);
		vector3f_add(&c->normal, &normal, &c->normal);
	}
	for (long i = 0; i < definition->vertex_count; ++i)
		if (normalize3d(&record->vertices[i].normal) == 0.0f) record->vertices[i].normal = *g_4687a8;
}

// @retail 0x117790
void __stdcall function_117790(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	function_117a80(index);
	long iterations = (long)((real)definition->iterations + record->speed * 3.0f);
	if (iterations < 1) iterations = 1;
	else if (iterations > 15) iterations = 15;
	for (long iteration = 0; iteration < iterations; ++iteration)
	{
		for (long i = 0; i < definition->link_count; ++i)
		{
			s_surface_link *link = &definition->links[i];
			short first_index = link->a;
			short second_index = link->b;
			point3f *a = &record->vertices[first_index].position;
			point3f *b = &record->vertices[second_index].position;
			real rest_squared = link->length*link->length;
			vector3f delta;
			vector3d_from_points3d(a, b, &delta);
			real delta_i = delta.i, delta_j = delta.j;
			real squared = dot3f(&delta, &delta);
			long bits = (*(long *)&squared >> 1) + 0x1fc00000;
			real length = *(real *)&bits;
			if (length < 0.0001f) length = 0.0001f;
			real inverse = 1.0f / length;
			vector3f direction = { delta_i*inverse, delta_j*inverse, delta.k*inverse };
			length = (rest_squared / (length*length + rest_squared) - 0.5f) * length;
			vector3f_scale(&direction, length, &direction);
			if (!bit_vector_test(record->pinned, link->a))
			{
				vector3f_add_scaled((vector3f *)a, &direction, -1.0f, (vector3f *)a);
				if (bit_vector_test(record->pinned, link->b)) vector3f_add_scaled((vector3f *)a, &direction, -1.0f, (vector3f *)a);
			}
			if (!bit_vector_test(record->pinned, link->b))
			{
				vector3f_add((vector3f *)b, &direction, (vector3f *)b);
				if (bit_vector_test(record->pinned, link->a)) vector3f_add((vector3f *)b, &direction, (vector3f *)b);
			}
			if (fabs(length) > 2.0f) { function_118430(index); --iteration; }
		}
		function_117a80(index);
	}
}

// @retail 0x117a80
void function_117a80(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	byte *object = surface_object_header(record->object_index)->object;
	point3f origin = *(point3f *)(object + 0x30);
	vector3f delta;
	vector3d_from_points3d(&origin, &record->origin, &delta);
	if (length_sq3f(&delta) > 0.1600000113248825f)
	{
		delta.i = origin.x-record->origin.x; delta.j = origin.y-record->origin.y; delta.k = origin.z-record->origin.z;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			record->vertices[i].position.x += delta.i;
			record->vertices[i].position.y += delta.j;
			record->vertices[i].position.z += delta.k;
			record->vertices[i].previous = record->vertices[i].position;
		}
	}
	vector3f velocity;
	function_ba1d0(record->object_index, &velocity, NULL);
	record->origin = origin;
	record->speed = (real)sqrt(velocity.i*velocity.i + (velocity.j*velocity.j + velocity.k*velocity.k));
	for (long i = 0; i < record->attachment_count; ++i)
	{
		s_object_marker markers[6];
		long marker_name = definition->marker_name;
		long object_index = record->object_index;
		if (function_b8d30(object_index, marker_name, markers, 6, false) > 0)
		{
			s_surface_attachment *attachment = &record->attachments[i];
			record->vertices[attachment->vertex].position = markers[attachment->marker].matrix.position;
			record->pinned[attachment->vertex >> 5] |= 1 << (attachment->vertex & 31);
		}
	}
}

// @retail 0x117c80
void function_117c80(vector3f const *input, vector3f *output, real angle)
{
	real limit = (real)cos(angle);
	real magnitude = (real)fabs(input->k);
	*output = *input;
	if (magnitude > limit) output->k = input->k < 0.0f ? -limit : limit;
	if (fabs(output->i) < 0.01f && fabs(output->j) < 0.01f || fabs(surface_normalize_horizontal(output)) < 0.0001f)
	{
		output->i = 1.0f; output->j = 0.0f;
	}
	surface_normalize_horizontal(output);
	real horizontal = (real)sqrt(1.0f - output->k*output->k);
	output->i *= horizontal;
	output->j *= horizontal;
}

vector3f *random_unit_vector(dword *seed, vector3f *result);
void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* src/unknown_1eb8a0.cpp */

// score 114 (was 130): 884 bytes against 880 and frame 0x1c against 0x20; the turn axis drawn through random_unit_vector and the turn through rotate_direction
// MiniMax A (11-19): no new form, no lower score (130): 889 bytes against retail's 880 and the frame is 0x1c against
// retail's 0x20 - retail keeps the random fraction in a cell of its own (+0x18) and the sine in another (+0x14) where
// this build shares one cell (+0x14) for both - and retail loads the random-state pointer into esi before the time
// product where this build loads it after; retail's rotation is the scalar one, which the shared in-place helper
// cannot give.
// MiniMax C (11-19): no new form, no lower score (130): frame 0x1c against retail's 0x20, the seed pointer loaded after the surface lookup instead of in the prologue, and the random sample at [esp+0x14] against retail's [esp+0x18].
// M3 lane 2 r107 (fast with 0x118140, which stays MATCH; fast = plain 130): the convention is already retail's (index in EAX,
// wind in EBX, plain ret). Retail loads the random-state pointer into ESI right after `push esi` and finishes the seed
// update before the fimul; its sine and the fraction's integer take separate cells (ours share one). sine and cosine
// named before the axis draw 152 (880 B); the time product before the definition lookup 153 (887 B); a `seed` pointer
// local for the three draws, declared first or after the definition 174/174 (880 B; ESI still loaded after the time
// load). Diagnostic only: 1..7 dead initialised locals 130/152/154/154/154/154/138 (head schedule unchanged).
// 0x2551f0 inlines (include/axis_rotation.h), which loads the global's i, j and k up front and reloads j, where retail loads
// j and k early, i late, and spills two cross terms; retail also loads the random-state pointer before the time product.
// MiniMax E (11-15): no new form, no lower score (117, was 117): the rotation written out with scalar cross and dot
// terms in retail's own order (the dot as (axis.k*old.k + axis.j*old.j) + old.i*axis.i, then cross j, cross k and
// cross i inside the i row) gives 156 with the direction copy and 174 with three scalars, and the frame stays 0x24 or
// 0x1c against retail's 0x20; the fraction drawn with the shared random step instead of the shared random real gives
// 117 with the seed load still after the time product, and the seed pointer in a local gives 136. What still differs is
// the frame size (0x28 against 0x20) and the seed pointer load, which retail makes between the two pushes.
// MiniMax S (11-15): no new form, no lower score (117, was 117): on this body the row-i projection operand swapped to
// projection*axis.i compiles to retail's own order and changes no byte (round 41's projection*axis rows were on the field-wise
// `old` copy, not here), and a permuter run with a new seed stays at the starting score; the frame is still 0x28 against
// retail's 0x20, since retail keeps the old direction in xmm3-xmm5 while our copy's address reaches cross3f and dot3f, and its
// dot is summed k, j, i, an order the shared dot3f cannot produce.
// MiniMax B (11-13): no new form, no lower score (117): retail keeps the old direction in xmm3-xmm5 and sums the dot as (axis.k*old.k + axis.j*old.j) + old.i*axis.i, an order the shared dot3f cannot produce, and the frame stays 0x28 against retail's 0x20 because the old direction's address reaches cross3f and dot3f; the rotation in place is the shared rotate_vector_170d70 body written out, which is kept only with a match.
// MiniMax S (11-16): no new form, no lower score (117): the frame is still 0x28 against retail's 0x20 because retail keeps the old
// direction in xmm3-xmm5 while our copy's address reaches cross3f and dot3f, and retail's dot is summed k, j, i, an order the shared
// dot3f cannot produce; the seed and time register roles remain; the permuter (annealing, 420 s, 49 tries) found no variant
// below 117.
// Earlier (171, was 117): frame 0x28 versus 0x20; seed/time and rotation register roles remain.
// MiniMax I (11-10): no new form, no lower score (117); the draw before the time product (193) and the oscillation
// before the draw (197) move the seed update up but split the float chain, so both are worse.
// MiniMax D (11-05): no new form, no lower score.
// MiniMax S (11-06): no new form, no lower score: retail still loads the random-state pointer before the time multiply and keeps the old direction in registers, ours spills the old direction to the stack and frames 0x28 against retail's 0x20.
// MiniMax G (11-06): no new form, no lower score: the frame is 0x28 against retail's 0x20 because retail loads
// the random-state pointer before the seed read, so our locals sit eight bytes higher (esp+0x28 and esp+0x2c
// against retail's esp+0x18 and esp+0x20).
// Earlier (round 28 reached 104, not kept: its gain needs the rotation's cross product as scalar terms, which is
// cross3f's body written inline and is kept only with a match; with cross3f the round's other changes give 163).
// At 104: frame 0x1c versus 0x20 (retail spills cross j as well as k and keeps axis.i in memory, so its
// rotation registers differ: axis j/k in xmm2/xmm1, the global's j/k in xmm5/xmm4); retail loads the seed pointer
// into ESI at entry and finishes the seed update before the time product; its tail computes the 0.001 cosine before
// the 0.0006f one and stores sinf's argument.
// Round 28: the rotation in place on the global in matched 0x177d10's order (projection, cross j, k, i as scalars)
// 152, with sinf/cosf in the tail 142, with the tail split at `wave` (two float factors, as retail) 104 (kept, with
// dot3f and random_index). On 104: (real)sin 145, sinf((real)..)/(real)sin((real)..) 104/104, cos pair swapped/
// cosf/(real)cos 104/104/104, plain sin and cos 149; random-state local at entry 104, random_unit_vector 104;
// dot3f(&axis, ..)/axis-first i,j,k 104/104, k,j,i/j,k,i/retail operand order 165/166/166 (864 bytes); dot3f with
// cross i,j,k 165 (864); cross order j,k,i,P/i,P,j,k/P,i,j,k/P,k,j,i/j,k,P,i 160/168/104/161/160; cross3f
// after/before the projection 163/163, cross3f_staged 163, the same aggregate body in place 163, rotate_direction 150,
// a same-file forceinline copy of it 150, with scalar cross terms 173 (860), rotate_vector_170d70 172 (860);
// axis drawn before sine/cosine 104; axis-first cross/scalar-first rows/axis-first rows/split sine,cosine 104 each;
// fraction before time 191, at the top 203, oscillation before the fraction 191, fraction inline 196, product
// reordered 104, definition after the draws 146 (882). Before the rotation change: rotate_direction 170 (861),
// cross3f/projection on the global 181 (854), the new tail alone 165 (889), plain 154 (881).
// The tail's product without the (real) cast in one expression 105 (0.01 as a double); scaled in its own
// statement 104 (kept, no cast).
// Round 26: the float time product (fimul), the random fraction and a float oscillation/angle gave retail's head
// x87 code (160 -> 139). Then: random drawn before the time product 197; double oscillation with float constants
// 140; sinf/cosf in the tail 157 (883 bytes), three spellings 157; cos operand order compiles the same; in-place
// rotation helper projection-first 183 (849 bytes), cross-first 188, dot3f with an aggregate cross 170, cross3f in the
// helper 171; projection then cross3f on the global directly 181; projection before cross3f on the copy 161.
// Earlier: frame 0x28 against 0x20 and random/time/oscillation staging remain; shared cross product reaches retail length.
// Earlier frame 0x24 against 0x20 and the random-seed/oscillation schedule. Reading the frame
// count again after the 0x117c80 call (as retail does) gives retail's convention: wind in EBX, definition in EDI.
// Complete output staging 201; old before axis 199, before trigonometry 199; vector names 195;
// three named cross terms 195; named variation 195; scalar declarations first 195;
// projection before shared cross 182. Shared cross product 168 fast/plain, 880/880 bytes.
// Round 219: immutable axis pointer 210; shared final double scale 168; both 210; native rotation
// setter 168; axis/setter 210; scale/setter 168; all 210; readonly old with axis pointer 210.
// Restored.
// Round 381: RNG before time 199; oscillation before RNG 203; axis before/between trigs 168/168;
// RNG-first/axis-between 199; oscillation-first/axis-first 203; rotation-scoped angle 201,
// with shared final scale 201. Late angle reaches frame 0x20 but loses wind register; all restored.
// Round 238: live direction inputs 209; complete output 199, with live inputs 188;
// all three cosine products 188, with live inputs 183; sine/cosine role names 168/168;
// separate trigonometric declarations with live inputs 209. Original snapshots and output order restored.
// Round 32: shared initial RNG 160; shared table-index draws 160; both 160;
// complete axis/direction CRT captures 168, with initial/table/both 160/160/160;
// all with alternate shared RNG contract 160. Initial shared RNG retained, plain 160; frame 0x28 remains.
// Round 264: all six lexical orders of the three rotation objects on the shared
// cross/RNG graph 160 each; vector declarations at entry/after angle 160/160.
// Original names and scopes restored; frame 0x28 and time/rotation staging remain.
// Round 401: uniform seed receiver, time receiver and both 160/160/160; projection before cross on
// shared-random graph 174, with seed/time/both 174/174/174; both receivers and commuted time
// factors 174. Original complete body restored; frame and rotation scheduling remain.
// Round 412: Staged cross 160; native old-direction setter 187; native axis setter 199; staged/old
// 187; staged/axis 199; both setters 208; all producers 208; all with alternate random contract
// 208. All restored.
// Round 216: existing in-place scale of direction/axis/both 180/188/191; cross alone 174;
// direction-cross/axis-cross/all 188/194/181; direction scale and shared partial-sum producer 179.
// Original workspaces, snapshots, three row trees and all publications restored.
// Round 221: j/k projection pair 160, uniform direction-first factors 178; either projection before
// shared cross 176/176; existing dot-helper orders before cross 179/179; named cosine complement
// 176, with direction-first factors and staged cross 176. Original body restored; frame 0x28 remains.
// Round 49: old snapshot before axis/before trigonometry on the current shared graph 164/164;
// const old/both inputs/staged cross with both const 160 each; post-cross dot3f in either input order
// on the const staged graph 181 each; const staged inputs with shared random_index draws 160.
// Original body restored.
// DL210: native tail producer/clamp result/component output, masks 1-7, then all with existing vector setter; component-output frame with staged cross/projection-first/both/both and readonly inputs;
// DL210 earlier scores 139/139/139/169/169/169/169/143/169/165/165/165. Original source forms restored.
// Round 96 (one-link harness of this file with 0x30bf0's, exact at 139; the full build already passes wind in
// EBX with a plain ret as retail): cross3f(&axis, &old, &cross) with `+ cross*sine` rows 166, with the
// projection first 167 (864 bytes); rows as sine*cross / projection*axis / cosine*old 139 each (same code);
// cross3f on the global with the projection first and rows in place 181 (852 bytes). Diagnostics (scalar
// cross terms, kept only with a match): 0x177d10's in-place order on the global 181 (850 bytes; retail loads
// the global's j/k before the axis draw), the same on an `old` copy 163.
// Round 35 (lane 10, fast): matched 0x177d10's rotation (projection, cross j, k, i) as a shared forceinline helper
// (direction pointer, axis by value; 0x177d10 stays matched with it, with an axis pointer it scores 17): on the
// global 189 (845 bytes, frame 0x18: the global's fields are re-read at each use, as retail 0x177d10 does through
// its pointer but retail 0x117dd0 does not), with random_index 193, with a split float tail 177; on a local copy
// written back 174 (895), with the tail 191. Retail 0x117dd0 holds the old vector in registers, so it is not the
// same inline sequence as 0x177d10. Helper removed.
// Round 136 (lane 4, one-link harness exact at 139 and 104): tail with the cosines swapped, sinf, cosf last, a `wave`
// split before or after `* 0.01f` (48 forms) 139 at best (sinf 160, split inside the cast 154-165); `old` copy or direct
// global reads x dot3f / `(k + j) + i` projection x cross3f / scalar cross j,k,i or i,j,k x row order (48) 139 at best,
// direct global reads with scalar cross terms 152; round 28's global-in-place scalar cross + random_index + sinf/cosf
// tail split at `wave` 104 (--fast 104; scalar cross terms kept only with a match), with the cosines swapped, the fraction
// first 189-191, a seed pointer local, sinf/cosf for the angle 105, separate sine/cosine 104; on the cross3f body:
// sinf/cosf tail 160, split tail 165. At 104: frame 0x1c (retail spills cross j, keeps axis i in memory, global j/k in
// xmm5/xmm4), seed update before the time product, tail cosine order.
// Round 37 (lane 13, one-file LTCG harness equal to the full build, harness counts, base 119): random_index for both
// table draws in place of the file-local generator copy 119 (same code, kept); the unit-axis rotation helper of
// unknown_2551c0.cpp/unknown_050650.cpp (projection first, scalar cross i, j, k) as a file-local inline on the
// global 150 (849 bytes, frame 0x18), with dot3f 136 (866), forceinline 150, with random_index 153; the tail's
// float factors in their own `wave` statement 118; sinf/cosf in the tail in three spellings, with or without the
// split, 156 (883 bytes: the cos operands reorder, the sinf argument is not stored, 0.01f * 0.3f fold); cross3f
// on the global without the `old` copy 152 (854 bytes, frame stays 0x28), with the split tail 147.
// Round 39 (lane 13, harness, base 119): retail's frame 0x20 holds time, tick/angle/cosine, the 0x30bf0 result/cross k,
// sine, random int/cross j/a stored tail float and axis; the global is read straight into registers (j, k early, i
// late). Rotation on the global with cross3f(&g_55ecd4, ..) 152 (854), projection first 148 (852), dot3f(&axis,
// &g_55ecd4) 153 (856); diagnostics (scalar cross, kept only with a match): 0x177d10's own form with its axis_k local on
// the global 135 (862, aligned 101), on an `old` copy 148.
// Round 41 (lane 13, --fast): `old` copied field by field 159 (the global's j/k then load straight into xmm registers as in
// retail, but the frame grows to 0x34), declared before the axis 163, as `{ g.i, g.j, g.k }` 159; field-wise `old` with the
// projection before cross3f 148 (frame 0x28; retail's store/reload of the first cross product appears, but cross3f gives
// i, j, k where retail forms j, k, i), with dot3f(&old, &axis) 148, with cross3f_staged 148, with `projection*axis` rows
// 148; cross3f_staged alone 159; the projection before cross3f on the aggregate copy 161 (885 bytes). Diagnostics (scalar
// cross, kept only with a match): 0x177d10's j, k, i cross on the field-wise `old` 176 (853), on the global 181 (850).
// DH round 273: native real tail trigonometric results at first/second/third/fourth/first-pair/last-
// pair/all producers 155/139/155/139/155/155/138; all with real double-product arguments 163.
// Precision-only forms restored; frame and seed/rotation staging remain.
// M290: Completed rotation in the consumed direction/axis/cross workspace, then projection-first on each and staged cross with direction/axis output:
// 178/178/178/189/189/189/178/178. Original executable body restored.
// Round 154 (lane 4, one-link harness, exact here, then plain): dot3f(&axis, &old), the j and k rows projection-first and a
// `wave` split with (real)sin kept 117 (880, aligned 68). Not kept, written cross terms and dot (cross3f's and dot3f's bodies):
// sine, axis, cosine order with cosine-first rows 104 (aligned 63, frame 0x1c); the same inside a forceinline pointer helper
// with in-place trig args 104; scalar captures of the global's fields old_j/old_k (frame 0x20) 151 (aligned 58), old_i/old_j/old_k
// 130 (882), old_j/old_i/old_k 128 (882); rotation through scaled_old/scaled_axis/scaled_cross locals or vector3f_add_scaled 151+;
// cross3f_staged 117 (same code). Field-mention diagnostics on axis and the global 143-146 (scratch only). Retail's colouring
// (axis k/j xmm1/xmm2, global i/k/j xmm3/xmm4/xmm5) and spilled cross j/k are still open.
// Symmetric rows on the kept form: old-first 158 (882), cosine-first 158 (882), projection-first 134 (881); retail's own adds put the
// old i product first and the axis j and k products first, which the kept rows follow.
// Round 508: Source-local forceinline cross with publication ijk/ikj/jik/jki/kij/kji
// 139/139/139/139/157/157; staged-cross declaration with ijk/jki 139/139.
// Direct publication ikj/jik/jki/kij/kji and staged ikj/jki/kji
// 139/139/139/157/157/139/139/157. Original declarations and full body restored;
// frame 0x28 and input/rotation/tail homes remain.
// Round 299: Complete native-array rotation consumer; direct initialization result, staged cross,
// projection-first and final-output-loop interactions 169/172/169/172/165/165/169/183. All original
// source restored; frame, old-direction storage and seed/time/rotation/tail scheduling remain.
// N304: Uniform scalar direction/axis/cross product families, seven subsets
// then all immutable: 157/139/139/139/157/139/139/139. Original body restored;
// frame 0x28/0x20 and old-direction, seed/time and tail scheduling remain.
// Round 328: actual random-angle/rotation/clamp phase scopes in all seven
// subsets, then all with immutable complete rotation inputs, 117 each. Original
// scopes and full body restored; frame 0x28/0x20 and seed/direction/cross homes remain.
// P271: Consumer-scoped angle on retained projection/row/tail graph, independent
// entry old/axis/cross declarations masks 0..7: 165/165/165/165/165/165/165/165.
// Original body restored; frame and seed/direction/rotation homes remain.
// Round 364: Real-coordinate-array transfers for direction/axis/both/both plus output,
// long ordinals 167/183/190/190; short ordinals 117/141/141/152. Long axis forms shrink
// the frame to 0x24, direction alone grows it to 0x30; all original transfers and body
// restored; frame 0x28, seed/time and rotation homes remain.
// DH round 290: sampled axis ordinal short/word/long/dword reused for all three native
// component reads, aggregate producers 161/161/161/161; shared setter 173/173/173/173.
// Original draws, native axis/direction captures, cross/dot, all rows and tail restored.
// Round 533: Sequential real cosine or wave reuse from the initial envelope,
// original/immutable time/immutable angle/both input ownership: 117 each. Original
// scalar lifetimes and complete body restored; frame 0x28 versus 0x20, seed/time
// schedule and direction/axis/cross homes remain.
// AC480: Existing in-place double output scale / complete initialization result / named amplitude
// envelope, subsets 1/2/4/3/5/6/7, then double scale with weighted oscillation: 158/178/118/204/159/178/204/158.
// Original transfers, producers and complete body restored; frame and direction/cross homes remain.
// P275: Complete final wind value via native aggregate/existing setter, with uniform
// direction capture and final scale/result-only scope, subsets 0-7:
// 156/192/156/192/156/192/156/192. Original body restored; frame and seed/rotation homes remain.
// J241: Native tail argument producers at first/second/sine/last/first-pair/last-pair/all
// boundaries 117 each; real sine argument and result 164 at 888 bytes. NOT kept: unmatched
// precision and one-use argument/result storage. Original entire body and math APIs restored;
// frame 0x28 versus 0x20 and seed/time/direction/cross homes remain.
// P277: Actual time/fraction/envelope/angle/projection/wave/strength scalar home names,
// individually then all seven: 117 each, 880/880 bytes. Original names/body restored;
// seed/time and direction/cross residence remain, frame 0x28 versus 0x20.
// Round 345: existing fraction/bounded-draw/projection forceinline declarations, seven subsets; all with
// nested generator: 117/117/117/117/117/117/117/117. Original body and contracts restored. Frame 0x28
// versus 0x20 and seed/time/direction/cross homes remain.
// N332: Native clock-value and initial weighted-fraction producers, seven subsets
// then all immutable: 117 each. Original entire body restored; frame 0x28/0x20,
// seed/time scheduling and direction/axis/cross homes remain.
// N339: Initial sampled-direction table receiver with field/native-copy/array/complete-value
// transfers, direct then short sampled ordinal: 161/155/188/235/161/155/188/228.
// Original initial acquisition and complete body restored; frame 0x28/0x20 and
// seed/time/direction/cross storage remain.
// NOT kept: transfer/one-use ordinal and value-copy forms regress beyond native length.
// Round 199 (fast, with 0x118140): the convention already agrees (index EAX, wind EBX, plain ret); the 8 extra frame
// bytes are the stack copy of `old` (retail reads the global's j/k straight into XMM5/XMM4). `old` declared before
// the axis draw 121; the projection as `(1 - cosine) * dot3f(..)` 117; sine and cosine declared separately 117; `cross`
// declared ahead of the trig values 117; the frame-count store as a plain `g_55e710 = g_4ba034;` 207 (886 bytes,
// 0x118140 0 -> 53: the reload after the call is needed).
// Round 47 (lane 15, fast): scalar j, k, i rotation on the global, cross j and k in locals as retail spills them, 175 (856 bytes, frame
// 0x1c); casts on the sine argument and last cosine for retail's three float stores 164 (888); both 165 (864); both with the RNG first
// 209 (861); the dot on the global with cross3f and both casts 163 (880). Body unchanged at 117.
// N343: Initial definition record/tag-handle/tag-table receiver families, seven subsets then
// table-first, 117/117/117/117/117/117/117/117. Original acquisition and full body restored;
// frame, seed/time and direction/cross homes remain. NOT kept: unmatched one-use receivers.
// Round 206 (m3 lane 3, fast): sine, axis draw, then cosine 117 (same code); cross3f(&axis, &old) added 134 (881
// bytes); cross and dot on the global with the `old` copy after them 164 (893); diagnostic: 0x2551f0's unit-axis rotate
// body on the `old` copy, copied back 201 (918); the fraction draw before the time 193. Retail ret is plain, as ours.
// P322: Independent sine/cosine/projection entry declarations, seven subsets then
// all with immutable time: 117 each. Every producer stays at its original point;
// frame 0x28/0x20, seed/time and direction/cross homes remain. Original body restored.
// B422: Current-frame rotation admission, bool/byte/short/long, positive/complementary:
// 117/117/117/117/117/117/117/117. NOT kept: no byte match; all canonicalize to the original complete body.
// Original observations restored; frame 0x28/0x20 and seed/time/direction/cross homes remain.
// P324: Independent clock/fraction, envelope/angle and wave/strength entry
// declarations, masks 1-7, then all with the rotation scalar declarations:
// 117 each. All producers stay at their original statements; original body
// restored. Frame 0x28/0x20 and seed/time/direction/cross homes remain.
// N368: Complete double cosine-product/sum/full-wave boundaries and their sequential
// producers, then complete wave accumulation: 117 each; complete wave/strength
// accumulation 118. NOT kept: no equality or gain; original expression graph restored.
// Frame 0x28/0x20 and seed/time/direction/cross homes remain.
// Round 69 (lane 11, fast, compile-only screens exact for the tail): the tail alone is solved: `cos((real)(time * 0.001)) *
// cos(time * 0.0006f) + sin((real)(time * 0.005))`, times `cos(time * 0.0001f)`, gives retail's x87 sequence op for op (the
// first cast is retail's fxch pair and its cosine order, the sine cast its two fst stores). It adds 12 bytes that the rotation must
// give back: on the current rotation 171 (892 bytes), the first cast alone 164 (888), the sine cast alone 164 (888). With it,
// cross3f on the global 158 (880), projection before cross3f 163 (880); scalar cross on the global (kept only with a match) with
// dot3f 147 (884), `old_k`, `old_j` read before the axis 151 (880, aligned 49), read after the axis 148 (880, aligned 47). Those
// captures give retail's early xmm5/xmm4 loads and the store-and-reload of cross k; still open: retail adds the global's i term
// last with its load late, every direct read adds it first; capturing i as well ranks it last but loads it early and spills.
// J254: Existing record/tag/limiter declaration contracts, force subsets 1/2/4/3/5/6/7 and ordinary
// acquisition with inline limiter: 117/117/604/117/604/604/604/117. NOT kept: force-limiter forms
// grow to 1247/880 and lose matched 0x3db00. All provider bodies, definitions/declarations and
// complete target body restored; frame 0x28/0x20 and direction/cross homes remain.
// P339: Complete old-direction scalar captures ijk/ikj/jik/jki/kij/kji,
// immutable component aggregate and existing setter: 154/154/155/134/153/132/154/157.
// NOT kept: all regress; original full capture, products and body restored.
// Native 0x20 frame, seed/time order and old/cross homes remain; exact peers survive.
// N370: Input-owned cross result, old/axis native copies and component aggregates, projection-first copies and readonly aggregates:
// 181/196/164/159/180/234/164/159. NOT kept: no equality; original complete body restored.
// Frame 0x28/0x20 and old-direction/cross/seed/time homes remain.
// N377: Incremental row/complete-phase rotation outputs, partial-sum and first-product
// construction, then genuine local partial results/native setter/consumed old workspace:
// 117/153/116/183/182/205/182/182. NOT kept: unmatched publication/lifetime forms;
// original complete body restored. Frame 0x28/0x20 and direction/cross/seed homes remain.
// N380: Initial envelope/rotation sine/rotation cosine real APIs, masks 1..7, then
// all with complete angle accumulation: 117 each. NOT kept: no byte match; original
// producers and body restored. Frame 0x28/0x20 and seed/direction/cross homes remain.
// N382: All output rows read their original global component while shared cross/dot retain
// the complete old snapshot; staged-cross/projection-first/projection-accumulator masks 0..7:
// 159/159/157/157/159/159/157/157. NOT kept: unmatched mixed observations; original complete body restored.
// Frame 0x28/0x20 and seed/time/direction/cross homes remain.
// Round 56 (m3 lane 15; one-link harness: entry calling 0x118140 plus src/unknown_030290.cpp, exact, 2 s a form). Recipe, kept only with a match since it writes
// out dot3f and cross3f: sine, cosine, axis; `real axis_i = axis.i; real old_k = g.k; real old_j = g.j;`; the dot in stages `p = axis.k*old_k; p += axis.j*old_j; p += g.i*axis_i;
// p *= 1 - cosine`; scalar cross j, k, i and rows; tail `(cosf(time*0.001)*cosf(time*0.0006f) + sinf(time*0.005)) * cosf(time*0.0001f)`: 103 (885 B, masked 25: frame, spills, dot and
// tail are retail's). With `short ticks = field_2_3;`, the draw, then the time 96 (885 B, first difference +0x35); `long ticks` and a separate draw statement, harness, 159 (882 B, aligned 28).
// Left: `axis.k*g.i` and `axis.j*g.i` load g.i first where retail copies the axis, `sine*cross_j/k` reloads, the opening's RNG/time schedule. Source operand order, cross statement order,
// staged cross or rows, sine/cosine placed later, pointer or reference reads of the global and a rotation helper taking (vector, axis, sine, cosine) do not change them (about 6,500 forms).
// Fast: the float tail alone on this body 171 (892 B); dot3f with a scalar cross 104 (880 B); `short ticks` alone 110. NOT kept: helper bodies written out, one-use local under 8.
// T59: Consumed direction/axis/cross workspaces through the existing scaler on the retained
// mixed-row/split-wave graph, subsets 1/2/4/3/5/6/7 and all with staged cross:
// 172/181/164/182/180/187/174/174. NOT kept: frames and extents miss retail; original
// complete captures, shared products, row trees, observations and body restored.
// Round 59 (m3 lane 15, fast, base 117; the build already returns with a plain ret and takes wind in EBX): one seed pointer local for the
// three draws 136; the gust value and direction globals (0x55ecd0/0x55ecd4, only used here) as one struct 117 (same code); sinf/cosf for the
// angle 117; no `old` copy, cross/dot/rows on the global into a `rotated` local stored back 161 (885 B); the axis draw before sine/cosine 117;
// the frame-count and initialized-flag globals (0x55e710/0x55e714) as one struct 117 (same code).
// P384: Complete normalization admission, bool/byte/short/long positive then complementary:
// 117/117/117/117/117/117/117/117. NOT kept: no equality or native old/cross home recovery.
// Original direct unordered-safe test, true-only initialization store and complete body restored; frame 0x28/0x20 remains.
// MiniMax E (11-08): no new form, no lower score: our frame is eight bytes larger (sub esp, 0x28 against retail's 0x20) and the global load sits before the push edi.
// P396: Complete sine/cosine/projection double receivers, seven subsets then immutable all:
// 231/220/218/220/218/218/218/218. NOT kept: nonexact precision forms shrink to 804-818/880 bytes;
// original float coefficients, full captures, shared products, draws and whole body restored.
// MiniMax E (11-09): no new form, no lower score: our frame is eight bytes larger (sub esp, 0x28 against retail's 0x20) and the global load sits before the push edi.
// Round 141 (m3 lane 7, fast, 0x118140 matched; our build already returns with a plain ret and takes wind in EBX): `old` as a const
// reference to the global 173 (862 B, frame 0x28); the angle as `oscillation * oscillation * fraction * 0.15f` 117 (same code); the
// projection before the cross product 158 (883 B, frame 0x24); the oscillation squared in place 197 (882 B); the axis draw before
// sine/cosine 117 (same code); the length test as `>= 0.0001f` 170 (882 B); cosine computed before sine, own statements 118; the
// definition read only at the strength product 208; the time product's operands swapped 117, the frame-count compare's operands
// swapped 117 (same code).
// M3 lane 14 r74 (fast, base 117, aligned 72; 0x118140 stays matched in each; retail and ours both end in a plain ret): the rotation as a file-local
// inline of unknown_26db50.cpp's form (dot3f(axis, vector) scaled by 1 - cosine, the vector's i, j, k copied, rows `axis * along + old * cosine -
// (cross) * sine`) on the global 156 (880 bytes, aligned 84), the same forceinline 156, with dot3f(vector, axis) 156, with the i row old-first 156 (all
// the same code); the kept rows into a `rotated` local copied to the global 183 (903 bytes); cross3f and dot3f reading the global with the `old` copy
// kept for the rows 164 (893); the `old` copy taken after the cross and dot, just before the rows 173 (862). Body unchanged.
// (The first four are one compiled body; the cross/dot-on-the-global form re-measures round 206's 164 at 893 bytes.) On the opening: the time
// product with its factors swapped 117 (same code); the time globals through a pointer local used for both reads 117 (same code); the fraction
// held as a double 122; the angle as `fraction * (oscillation * oscillation) * 0.15f` 197 (882 bytes), the square as a named local 197 (882).
// Round 166 (m3 lane 6, fast with 0x118140; masked = register-masked aligned count, base 72; plain ret on both sides): `old`
// copied before the trig values and the axis draw 121 (masked 96); the cross from the global itself with the dot and rows
// from `old` 142 (889 bytes); row i with the axis term first, as rows j and k, 134 (881 bytes); axis and old in one
// declaration 117 (same code); the projection's factors the other way round 117 (same code). Body unchanged.
// Round 87 (m3 lane 1, fast with 0x118140, base 117, aligned/masked 68/56; ours and retail both end in a plain ret, the round
// prompt's ret 4 is not what this build gives): 0x2551f0's (vector, axis, sine, cosine) rotate helper applied in place on the
// global (same-file copy, diagnostic) 169 (864 bytes), with the sine and cosine computed in the call as 0x2551f0 does 148 (880,
// masked 49: the helper re-reads the global's j from memory at each use where retail keeps j and k in XMM5/XMM4). Matched 0x177d10
// draws its axis the same way (g_4417f0 by random_index 0x402) and writes the same rotation out (s, c, t, cross j/k/i, rows); round
// 41 measured that shape here (176/181); 0x177d10's exact statements on the global 143 (880, aligned 75); matched 0x23d260's
// staged shape (axis k local, staged projection, cross i/j/k, staged rows stored as they finish) on the global 188 (846 bytes).
// No other natural rotation or opening form outside this note's list is left. Not kept.
// Round 148 (m3 lane 8, fast with the file's other functions, 0x118140, 0x30bf0 and 0x117c80; base 117, aligned 68, masked 45),
// each the same code (117, 880 bytes): `old` as a const copy; dot3f(&old, &axis); the axis as a const copy; `cross` declared
// ahead of the axis and `old`; the three rows and the 0x117c80 call through a named direction pointer to the global.
// The frame's extra eight bytes are `old` kept in memory (its address goes to cross3f and dot3f); retail holds the global's
// j and k in XMM5/XMM4 and reads i late, and none of these forms changes that.
// M3 lane 16 r100 (fast, 0x118140 stays matched; the build already returns with a plain ret and takes wind in EBX), re-measured on
// the current body: the `old` copy dropped with cross3f, dot3f and the rows on the global 173 (862 B; round 37 had 152 at 854),
// the projection first 175 (858 B, frame 0x1c; round 39 had 148 at 852), that with dot3f(&g_55ecd4, &axis) or vector-first rows
// 175 (same code); the cross-file rotate_direction on the global (plain check) 183 (852 B; round 28 had 150): cross i then sinks
// into the i row and cross j, k form early as in retail, but the global's j/k reload in the i row. Round 69's tail (`cos((real)(time
// * 0.001))`, `(real)sin((real)(time * 0.005))`) re-measured 171 (892 B; retail's fxch pair and fst stores), with rotate_direction
// 171 (864 B), with rotate_vector_170d70 170 (864 B); with rotate_direction on an `old` copy stored back 161 (889 B). Body unchanged.
// m3 lane 2 r71 (fast with the file's functions and 0x30bf0): the axis as a pointer into the table (no axis copy)
// 159. Retail copies the axis into the frame with integer moves, keeps no copy of the global (its j and k load early
// into XMM5/XMM4, i late) and spills only cross j and k: no form that keeps cross3f/dot3f on the existing helpers
// gives that frame, and the hand-written rotation is match-only. Body unchanged.
// M3 lane 9 r109 (fast with 0x118140, 0x30bf0 and 0x117c80; base 117, aligned 100, masked 72; both sides end in a plain
// `ret`): the fraction drawn through random_next with `(real)... * (1.f / 65535.f)` in place of function_x82e52f 117 (same
// code, not kept); the clamp of g_55ecd0 through a file PIN macro (`PIN(x, lo, hi)` as other files define it) 117 (same code,
// not kept); the wind written through the existing scale_vector_by_double 118 plain, and matched 0x118140 drops to 50
// (round 219's shared final double scale on this base: not kept). No other untried natural form of the opening, rotation or
// tail. Body unchanged.
// M3 lane 14 r83 (fast with the file and 0x30bf0; both sides end in a plain `ret`, index in EAX): cross3f(&axis, &old) with
// `+ cross * sine` in the rows 134 (881 B); rows j and k written old-first 158 (882 B); the projection's dot on the global
// with cross3f on `old` 141 (890 B), that dot before cross3f 143 (894 B); the dot then cross3f, both on the global, with
// `old` for the rows only 162 (890 B). Same code: scalar-first products, the projection staged as `*= 1 - cosine`,
// parenthesised row sums, dot3f(&g_55ecd4, &axis). Retail keeps no `old` or `cross` copy in memory (the global's j/k in
// XMM5/XMM4, cross j/k spilled early, cross i formed inside the i row); only scalar code gives that.
// m3 lane 8 r158 (fast with 0x118140, 0x30bf0, 0x117c80; both sides end in a plain `ret`): the permuter (`--fast --anneal`,
// 600 s after an 856 s full-image baseline) tried 64 variants, best 117 (none lower); re-measured the listed definition
// read only at the strength product 208 (880 B; 0x118140 stays matched). Register-masked aligned 45: the frame (0x28 for 0x20: `old`
// lives in memory because its address reaches cross3f and dot3f), the seed pointer loaded after the time product (retail
// before it) and the rotation block (retail keeps no `old` or `cross` copy: the global's j/k in XMM5/XMM4, cross j/k spilled,
// cross i formed in the i row), which only the hand-written rotation (an existing helper's body, match-only) gives.
// M3 lane 7 r156 (fast with the file, 0x30bf0, 0x117c80; plain `ret` and index in EAX on both sides; base masked 72): tail
// `(real)sin((real)(time * 0.005))` 164 (888 B, an fxch pair before fsin; `sin((real)..)`, a `(real)` on the 0.0006f cosine and the
// cosine factors swapped the same code); with `(real)cos(time * 0.001)` too 165 (888 B: the sine term gets retail's `fst; fsin;
// fst`, the cosines still run 0.0006f first). Match-only, written-out cross and dot terms in retail's dataflow (dot3f(&axis,
// &g_55ecd4), scalar cross_j/cross_k, the i row's cross term inline, rows on the global): with that tail 142 (880 B, frame 0x1c,
// masked 53: ours copies the global's component in each product where retail copies the axis's; dot arguments swapped, a
// direction pointer, a const reference or a named cross_i the same code), with the base tail 145, cross terms first 159; old
// i/j/k scalar captures after the axis 165 (the axis is then the copied operand, but all three loads go early); an `old` copy after
// the axis with dot3f 157, with the dot written out 113 (880 B, masked 90, `old` in the frame, 0x24), that with the base tail 158,
// with `old` declared first 117 (other code); j/k captured and i read from the global 149 (frame 0x20, first difference +0x2a),
// that with retail's dot grouping `(k + j) + i` 124 (frame 0x20, masked 61), i captured after the j/k terms 164. Body unchanged.
// m3 lane 14 r88 (fast with 0x118140, 0x30bf0, 0x117c80; both sides end in a plain `ret`, frame 0x28 against 0x20):
// rotate_vector_170d70 on an `old` copy stored back 374 (664 B: the helper stays a call here). Every other rotation, seed
// and opening form found is listed above; retail's opening loads the random-state pointer into ESI before the time
// product and its rotation reads the global straight into XMM5/XMM4/XMM3 with the dot summed k, j, then i. Body unchanged.
// MiniMax B (11-12): no new form, no lower score (117): the frame is 0x28 against retail's 0x20 and the entry keeps the
// random's state pointer in ESI where retail reloads it, so the locals differ before the first compare; the body is
// retail's length (880 bytes).
// MiniMax H (11-11): no new form, no lower score (117); retail keeps the old direction in xmm3-xmm5 and computes the dot as (axis.k*old.k + axis.j*old.j) + old.i*axis.i, an order dot3f cannot produce, and the frame stays 0x28 against retail's 0x20 because the old direction's address reaches the cross and dot helpers.
// MiniMax D (11-11): no new form, no lower score (117); the frame is still 0x28 against retail's 0x20, and the
// eight extra bytes are still the copy of the old direction that has to live in memory because its address is
// handed to the cross and dot helpers; dropping that copy and reading the global at each use gives 173. Retail
// keeps the rotation scalar, so the cross terms are the shared helper's body written out, which is kept only
// with a match; with the helper in place the rotation stays in the vector form.
// MiniMax E (11-11): no new form, no lower score (117); retail's frame is 0x28 bytes where ours is 0x20 and the
// seed global is read later in ours than in retail.
// MiniMax S (11-11): no new form, no lower score (117): the frame stays 0x28 against retail's 0x20 because retail
// loads the random-state pointer before the seed read, and the old direction's address is passed to cross3f and
// dot3f here where retail keeps the old direction in registers.
// m3 lane 5 r181 (fast with 0x118140, 0x117c80, 0x30bf0, all MATCH; control 117, aligned 68, masked 45; both sides end in a
// plain `ret`): retail loads the random-state pointer into ESI before the definition's load and the time product. The
// fraction drawn before the time product 193; the definition lookup moved after both draws 157 (882 B). Rounds 87, 109
// and 148 above list every other opening, rotation and tail form; none is left untried. Body unchanged.
// T104: Returned direction/axis/both snapshot destinations, mutable/readonly memcpy, then
// complete memmove: 161/161/160/161/161/160/178/178. NOT kept: no equality or native frame/home
// recovery; original full captures, shared products, draws, row trees and entire body restored.
// MiniMax H (11-14): no new form, no lower score (117): retail keeps the old direction in xmm3-xmm5 and sums the dot as (axis.k*old.k + axis.j*old.j) + old.i*axis.i, an order the shared helpers cannot produce, and the frame stays 0x28 against retail's 0x20 while the old direction's address reaches them.
// M3 lane 12 r123 (fast with 0x118140, matched each time): no `old` copy, cross3f and dot3f on the global and the rows into
// named scalars stored after them 173 (862 B; frame still 0x28, cross3f's output stays in the frame), with cross3f_staged 173,
// with dot3f(&global, &axis) 173 (same code); that with the tail as `cos((real)(time * 0.001)) * cos(time * 0.0006f) +
// (real)sin((real)(time * 0.005))` 158 (880 B: the tail is retail's x87 sequence, its float store +0x14 for +0x18), with the
// projection before cross3f 163 (880 B). Body unchanged.
// M3 lane 16 r119 (fast with 0x118140, 0x117c80, 0x30bf0, all matched; control 117; both sides end in a plain `ret`, the
// convention is component EAX/output EBX in both): a `dword *seed` for the random state taken at entry and used by both
// draws 136; cosine computed before sine as two statements 118; the rotation pair through sinf/cosf 117 (other code); the
// definition lookup after the time product 160; the cross product as axis x old with the rows adding it 134 (881 B).
// Same code: cosf for the opening oscillation, the record in its own local first, the axis drawn before sine/cosine.
// M3 lane 11 r103 (fast with 0x118140, 0x117c80, 0x30bf0, all matched each time; both sides end in a plain `ret`):
// cross3f_staged for cross3f 117 (same code); the rows through the existing vector3f_scale and vector3f_add_scaled
// (old by cosine, then the axis by the projection, then the cross by -sine) 193 (914 B). Diagnostics with a file-local
// rotation (written-out helper bodies, match-only): an in-place scalar rotation on the global with the existing sine and
// cosine 183 (852 B); the path-rotate spelling (cross and result vectors, aggregate copy back) 182 (905 B); a rotation
// taking the angle, sine and cosine computed inside after the axis draw, 145 (880 B). Body unchanged.
// M3 lane 13 r96 (fast with 0x118140, 0x117c80, 0x30bf0, all MATCH; control 117; both sides end in a plain `ret`, so the
// queue's `ret 4` remark is stale): the tail with float-rounded trig arguments, `cos((real)(time * 0.001)) * cos(time *
// 0.0006f) + (real)sin((real)(time * 0.005))`, on this body 171 (892 B: the tail is then retail's x87 sequence, the 0.001
// cosine first, `fxch; fxch` and the `fst` stores of the sine argument and result, but the body grows 12 bytes); dot3f
// and cross3f reading the global while `old` serves only the rows 164 (893 B); `old` as the aggregate initializer `{
// g_55ecd4.i, g_55ecd4.j, g_55ecd4.k }` 154 (880 B, frame 0x34: the global is then read with movss, j first, as retail,
// but the cross product moves to the frame; cross3f_staged on it the same score), with the projection before cross3f
// 152 (884 B, frame 0x28), with `old` initialized before the axis draw 158 (frame 0x34).
// M3 lane 2 r88 (fast with 0x118140, 0x117c80, both MATCH; control 117): base for these, re-measured, round 69's tail (the
// float-overload casts: retail's fxch pair and three fst stores) with no `old` copy and cross3f/dot3f/rows on the global 158 at
// 880 B (the global's j/k then load right after the seed store, as retail). On it: the axis drawn before sine/cosine 158, cross3f_staged
// 158, sine then the axis draw then cosine 158 (all three the same code); the projection first (re-measured 163) with
// cross3f_staged 163, with dot3f(&global, &axis) 163. Retail computes the dot first, then cross j and k (spilled), then cross i inside
// the i row (0x177d10's statement order), which neither shared cross helper gives. Body unchanged.
// P537: Actual normalization return/absolute-magnitude producers, real/double/const-real/
// const-double: 117/118/117/118/117/118/117/118 at 880 bytes. NOT kept: no exact
// result or frame recovery; original call/test, shared products and complete body restored.
// P569: Existing shared cross: mutable/immutable product parts 117/117; component accumulator 117;
// mutable/immutable component results 117/117; entry product declarations 117;
// reused component result/accumulator 117/117. NOT kept: all tie; original helper/body restored.
// Frame 0x28 versus native 0x20 and direction/cross/seed homes remain.
// b9C (11-17) walk against retail, fast build on r839: fields, offsets, constants (readf), jcc senses with NaN, callee
// arguments and statement order all agree; no behaviour difference found. Checked: 0x30bf0 test `ja` skip (0x117ed1;
// NaN sets the flag), signed `jle` (0x117ee6), clamp `jbe`s (0x1180d8, 0x1180f7: NaN skips), 0x117c80 args (eax = ecx =
// &g_55ecd4, push 0x3eb2b8c2 at 0x118050), frame-count reload (0x118064), wind stores (0x118122-0x118137). The strength
// constant 0x45e208 is 0x3da3d70b, not 0.08f (0x3da3d70a); float products such as 0.1f * 0.8f round to it. Kept,
// retail's x87 sequence for the tail (0x118070-0x1180b4): cos(time * 0.001) first, then 0.0006f, with the float stores
// at 0x118098, 0x11809e and 0x1180b0 (copies only: st(0) keeps the unrounded value, so the result is the same);
// `cos((real)(time * 0.001)) * cos(time * 0.0006f) + (real)sin((real)(time * 0.005))` gives it op for op, 117 -> 171
// (892 bytes; round 69's form, measured again). Not kept, written-out rotation (cross3f/dot3f
// bodies; axis_i, old_j, old_k captured after the axis draw, dot staged k, j, i, scalar cross j, k, i in the i row),
// match-only: 100 (880 B, frame 0x20), with that tail 103 (885 B), with `short ticks` read before the draw and the time
// 93 (880 B: esi loads first as retail, but `mov dx,[ecx+2]; movsx` and `fst` where retail has movsx and fstp+fld); on
// 103: draw first 158, `dword *seed` 134; `long ticks` 194. Left at 100: retail copies the axis (xmm7, 0x117f85) where
// ours copies g.i; g.i stores before the row j loads (0x118006); sine*cross_j reads memory (0x118023).
// M3 lane 4 r207 (fast, plain for the kept form; 0x118140, 0x117c80, 0x30bf0 and 0x2551f0 matched each time): rotation
// bodies of matched functions that inline the same rotation, on the global with the axis copy: 0x29b2e0's angle-taking
// helper 173 (898 B); 0x29c860's 164 (880 B); 0x23d260's block as an in-place helper 156 (880 B), with the sine and
// cosine as call arguments 156; 0x177d10's in-place form with sine/cosine arguments 171 (863 B); 0x2551f0's in-place
// helper with the sine and cosine locals 152 (880 B), with them as call arguments 130 (889 B, kept: the helper moved to
// include/axis_rotation.h and called from both files; 0x2551f0 stays matched). On that helper: without the vector_k
// capture 147 (884 B) / 171 (864 B) with locals; dot3f and cross3f inside it 157 / 155 (880 B); its dot terms axis-first,
// its cross terms j, k, i, or its rows scalar-first 130 each (same code); the axis passed as a table pointer (no copy) 183
// (852 B); sine and cosine as two statements before the axis 152 (880 B); a `dword *seed` local at entry for the three
// draws 174 (880 B).
// M3 lane 6 r190 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1462e0; plain `ret` on both sides): both table draws through
// the existing random_unit_vector (0x1462e0, matched; the axis as its own statement or as the helper's argument, the
// first draw as its own statement or inside the length test) 125 (888 B; under the bar, not kept: retail still holds
// the global's j/k in xmm5/xmm4 and the axis i in memory); the axis draw alone through it 152 (880 B), the first draw
// alone 154 (880 B). On 125: sine and cosine as named locals around the axis draw 152; one `dword *seed` local for
// the three draws 149 (889 B); the shared helper capturing the vector's j as well as k 155 (893 B; 0x2551f0 63, lost).
// Clock fields retained across first draw 171 (short scale), 195 (long scale), 171 (clock
// reference), 201 (real elapsed ticks). Shared seed reference 174, with both clock operands 195.
// Integral random sample scaled with envelope 214, named first envelope product 130, local
// direction through shared rotation 201. Frame and rotation homes still differ.
// Round 614: one random-state object for all draws, taken before the record, between record and
// definition, or after the definition 130/152/130. Separate seed step before time 198, after both
// clock reads 192, between interval/count 199 or count/interval 190, and before time through the
// earlier state object 199. NOT kept: the early seed step gets ESI between the pushes but ahead of
// the clock reads, and all forms leave the frame at 0x1c against 0x20.
// Shared rotation with original i/k captured 150, all original components 164, all axis
// components 151, staged result 170, accumulated projection 129, scaled cross components 156,
// forced inline 130, both component sets captured 163. NOT kept: forced inline ties; the
// other forms break the other caller's match. The i/k capture and scaled cross restore
// frame 0x20 at 880 bytes but leave the initial random-state load order and raise the score.
// M3 lane 13 r108 (fast; 0x118140, 0x117c80 and 0x2551f0 matched): the axis declared at function scope and assigned in
// the block 130; the axis a const local 130; the time as `field_2_3 * (real)game_time` 130; the frame test written
// `g_55e710 < (long)g_4ba034` 130 (all the same code); the rotation's sine and cosine through sinf/cosf 132.
// Round 416: Angle initialized from the sample, first weighting or both weightings,
// with grouped or separate scale updates, and a named doubly weighted fraction
// all scored 130. The 0x1c frame and initial sample slot still differ.
// Separate bounded axis ordinal and named trig values: sine before the
// draw, cosine before or after sampling 152/158 and 152/158; sine after the
// draw, cosine after or before sampling 152/158 and 152/158. Each pair copies
// the table entry whole or by components. Whole-entry forms reach 880 bytes
// with the 0x1c frame. Direction read order and the frame still differ.
// Shared rotation snapshots direction j/k or k/j before the projection. Direct
// projection 150/148, with cross j/k before i 150/148, named unscaled dot 148/158,
// with both 148/158. The frame reaches 0x20, first difference +0x2a, with the seed
// still loaded late. NOT kept: all scores rise and the matched rotation user differs.
// Unit-range generator 154, directly in the angle 203; integral sample converted in the
// angle or after the oscillation 154/154; initial-direction and axis setters 152/149;
// shared draw value or separate const samples 130/130. NOT kept: sample and rotation
// homes remain different and none lowers the score.
// Wider receivers of the rounded time, fraction, oscillation, time/fraction,
// time/oscillation, fraction/oscillation and all three 207/130/130/207/207/130/207.
// Named initial direction length 154 at 880 bytes. The 0x1c frame and
// random sample slot still differ.
// Double argument for sine/cosine/both 159/132/162. Shared promoted argument
// before/after axis 165/165, with named sine/cosine 165/161. Round at the
// angle producer and hold the promoted argument 161. NOT kept: the last form
// recovers frame 0x20 at 880 bytes, but the seed placement and rotation differ and the score rises.
// Tick getter with a direct product, factor-first product, named short factor, or named tick count
// 130/130/152/130. With the shared vector sampler for both table draws, 126 each.
// NOT kept: the sampler's four-point gain misses the eight-point bar and leaves the 0x1c frame.
// The named short factor reaches 880 bytes but raises the score.
// The 0x1c frame and seed load still differ. Shared rotation cross names, original-k name,
// both, and reordered crosses with both names 130 each. Named cosine complement 152.
// Named left/right cross products 154/154. Named unscaled alignment 152.
// NOT kept: the complement, product and alignment forms reach 880 bytes but keep frame 0x1c and raise
// the score. Both product forms lose 0x2551f0 and 0x1ff360. The alignment form loses 0x1ff360.
// Initial-direction flag read before time, before the first draw, after the draw,
// or before angle weighting 130/130/130/130. With all draws using one seed
// pointer 174/174/174/174. NOT kept: shared seed reaches retail length with
// the frame difference and a higher score.
// M3 lane 16 r138 (fast with 0x118140, 0x2551f0, 0x1ff360; control 130), trials in the shared rotation helper: the dot's
// terms ordered j, k, i 130 (same code: the sum is canonicalised, the i product still formed first); cross i computed
// ahead of the projection 152 (880 B); cross k in two steps (`cross_k = v.i * a.j; cross_k -= v.j * a.i;`, for retail's
// store/reload of that product at +0x10) 130 here, 0x1ff360 93 and 0x2551f0 59 (lost); cross j in two steps 130 / 93 / 59;
// the axis j and k captured into locals 151 (880 B; 0x1ff360 104, 0x2551f0 182). All restored.
// Table-axis reference/direct argument 187/183, separate axis assignment 130,
// initial-direction/axis library copies 130/130, compound tick product 130,
// named frame test 130, random-state record reference 130, compound wave gain 130,
// shared double wind scale on the in-place rotation 154. NOT kept: direct table access
// shrinks the frame to 0x0c. The shared scale reaches 880 bytes and loses the caller match.
// Shared rotation cross differences staged as accumulators from products, axis values, or direction values
// 130/130/130. Named subtracted product, both products, difference with named subtrahend, and subtrahend
// scaled from the axis or direction 154/154/154/154/154. NOT kept: the frame is still 0x1c and both
// matched shared rotation callers differ in every preview. The opening shared helper and body are restored.
// M3 lane 11 r124 (fast with 0x118140, 0x117c80, 0x2551f0, 0x1ff360, all matched each time; control 130, aligned 93, register- and
// slot-masked aligned 69; both sides end in a plain `ret`). Unused locals at the top, 0-7 (diagnostic, the first such scan here):
// 130/130/152/154/154/154/154/138; 2-6 give retail's 880 bytes and 3-6 a masked count of 50, but the opening and the 0x1c frame never
// move. Retail's rotation follows one operand order throughout: axis j and k are always the multiplied register, then the
// direction's i/j/k and the projection, and axis i is always the memory operand (`[esp+0x1c]`, never loaded), which is what leaves
// room to keep the direction's j in XMM5 and costs the second spilled cross term (the frame's fifth dword). Named-local equivalents
// of those counts do not reproduce them: a record local with sine and cosine named ahead of the axis draw 152 (880 B, masked 73),
// named after it 152 (same code), that with one seed pointer for the three draws 171, with the absolute gust named 152. Opening
// orders (definition lookup D, draw F, time product T; the body is D, T, F): D, F, T 197 (886 B: ESI then loads between the two
// pushes as retail, but the seed read moves ahead of the clock reads and the clock pointer leaves EAX); F, D, T 208; F, T, D 152
// (891 B); T, F, D 152 (891 B); T, D, F 153 (887 B). Retail reads both clock fields through EAX, then the seed through EAX, and
// multiplies afterwards. Body unchanged.
// M3 lane 14 r115 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x2551f0, all matched each time; control 130):
// 0x146320's rotation shape (dot summed k, j, i, cross j and k named, cross i inside the i row) as a file-local inline
// taking the axis as three scalars, with both table draws through random_unit_vector 162 (880 bytes), with sine and
// cosine named before the draw 163, with only the axis draw through it 162, with both draws through random_index 162;
// the same shape taking the axis by pointer 147 (884 bytes), with random_index draws 147; re-measured: both draws
// through random_unit_vector with the shared helper 125 (888 bytes, under the bar alone).
// Named cosine complement before direction input 152, Named cosine complement after direction input 152, Named
// cosine complement after unweighted dot 152, Weighted projection after first cross difference 152, Weighted
// projection after second cross difference 151, Weighted projection after all cross differences 156, Projection
// accumulator weighted after first cross difference 130, Projection accumulator weighted after all cross
// differences 154. NOT kept: The 880-byte forms keep the 0x1c frame and score 151 or higher. Later weighting
// changes matched users 0x1ff360 and 0x2551f0. The opening shared helper and wind body are restored.
// M3 lane 13 r123 (fast with 0x118140, 0x117c80, 0x2551f0, 0x1ff360, all MATCH; control 130 at 889 B, difflib-aligned 93,
// register-masked 69; positional counts mislead here, the aligned ones are given). Read from the head: retail's first block
// runs the seed-pointer load (ESI, before `push edi`), the definition load, the tick loads in EAX, then the seed read in EAX
// and its multiply before the integer cell is stored for the time product; ours runs the whole time product first. Forms:
// the fraction drawn before the time product 197 (886 B, aligned 91, masked 67: ESI then loads before `push edi` as retail,
// but the seed read takes EAX ahead of the tick loads, which move to ECX); the fraction first of all 208 (aligned 128);
// the time product first of all 153 (aligned 135), then the fraction, then the definition 152 (aligned 118); sine and
// cosine named before the axis draw, re-measured, 152 (880 B, aligned 101), with the fraction before the time product 196
// (880 B, aligned 102), with the fraction first 213; a seed pointer local declared first or after the definition 174/174
// (880 B, aligned 134, masked 63: forwarded to its first use, ESI still loads after the tick loads), with sine and cosine
// named 171 (aligned 113); the tick count converted and the rate read into locals ahead of the draw, the product after it
// 201 (885 B: both conversions go through cvtsi2ss); the draw's integer taken first and converted in the angle product 201
// (880 B, aligned 118), taken after the time product 202; the fraction written inside the angle product 199 (aligned 100);
// the oscillation before the fraction 201 (aligned 96). No form puts the seed read between the tick loads and the integer
// cell's store. The frame stays 0x1c: retail's extra cell is the second cross term the rotation spills. Body unchanged.
// M3 lane 3 r271 (fast with 0x118140, 0x117c80, 0x30bf0, 0x2551f0 and 0x1ff360, all matched each time; control 130,
// aligned 93, masked 69). What retail's rotation evaluates, read from its listing: the vector's j and k loaded once ahead
// of the axis copy and its i after the first two dot products; the axis j and k reloaded into registers and its i used
// from the frame four times; the dot summed (axis.k * k + axis.j * j) + i * axis.i; cross j as `k * axis.i - axis.k * i`
// and cross k as `axis.j * i` stored, reloaded and then `- j * axis.i`, both spilled (+0x18 and +0x10) while the sine
// keeps +0x14, which is the frame's extra word; cross i formed inside the i row; rows `i * cosine + projection * axis.i`,
// `axis.j * projection + j * cosine`, `axis.k * projection + k * cosine`. Written out that way in place of the shared
// helper (match-only forms, none kept): with the vector's j and k in locals after the cosine 175 (859 B, frame 0x18;
// cross k in one or two statements, same code), with no locals (the global at each use) 162 (880 B, frame 0x1c), with
// j, k and i in locals 161 (880 B), with the j and k locals ahead of the axis draw 158 (880 B). The shared helper with
// the sine and cosine as named locals around the axis draw re-measured 152 (880 B, aligned 101). A compile-only descent
// over this written-out form (which locals, their place, the dot's order and sides, the projection's sides, named
// crosses, row orders and sides; about 170 variants scored on the SSE block alone) found nothing nearer than three of
// the block's 62 instructions: retail's block needs the two cross spills at once, and no spelling tried keeps both.
// Early random-state binding with the unit-vector sampler for initial direction/axis/both
// 126/126/154; with sine before axis 154/126/154. Early binding with table indexing,
// axis between sine and cosine or before both 152/152. NOT kept: the sampler's four-point
// gain is below the bar, and all forms retain the 0x1c frame and later seed load.
// M3 lane 7 r193 (fast with 0x118140, 0x117c80, 0x30bf0, 0x2551f0, 0x1ff360, all MATCH each time; control 130, aligned 65
// by difflib with addresses masked): the wind output through the existing vector3f_scale with the strength converted to
// real 154 at 880 B (aligned 68; one instruction earlier, the tail unchanged); `axis` declared bare ahead of the frame test
// and assigned in it 130 (same code); the draw inside the angle product after the oscillation (no fraction local) 199 (880
// B, aligned 69); the fraction declared after the oscillation 201 (885 B, aligned 67); the strength as a real local with
// float rows 130 (same code). Body unchanged.
// M3 lane 15 r115 (one-file LTCG harness with 0x30bf0's file linked in: aligned 93 at 889 bytes, as the real build; leads
// confirmed fast with 0x118140, 0x117c80, 0x30bf0, 0x2551f0, 0x1ff360, all MATCH; control 130). Both ends are a plain `ret`
// now (the ret 4 in older notes is gone). Fast: the draw's integer named as a dword local and converted in the fraction
// 154 (880 B, aligned 108); the definition lookup after the angle 156 (888 B, aligned 134); the rotation applied to a
// local copy of the wind direction stored back after 201 (916 B); the sine named ahead of the axis draw 154 (880 B); the
// cosine named after the axis draw 155 (880 B, aligned 114). Harness only (same code as the control): the seed pointer
// named and used for all three draws (876 B, aligned 130); the angle product as oscillation squared first; the time from a
// named tick count; a pointer local to the wind direction for the rotation and the scale; the axis declared bare and
// assigned; the axis index named. The frame cell retail has more is its random integer kept apart from the sine (+0x18
// against +0x14); in every form here the two share a cell.
// MiniMax E (11-19): no new form, no lower score (130, baseline): the frame is still 0x1c against retail's 0x20 and
// the random sample still lands at [esp+0x14] against retail's [esp+0x18]; the SSE rotation block still differs in
// every row's register assignment (retail keeps the seed pointer in ESI from the prologue, this build loads it after
// the surface lookup), and the function is still 889 bytes against retail's 880.
// M3 lane 12 r186 (fast with 0x118140, 0x117c80 and 0x30bf0, all MATCH; control 130). Read from the scheduler: in the
// opening block the random-state pointer load ranks 58 (height 24 plus its load bonus) against 93 to 146 for the
// definition and clock loads and the time product's integer store, because the seed update only reaches the fraction's
// conversion at the block end; retail's order (pointer load between the pushes, seed update ahead of the time product's
// integer store and its fimul) needs the seed update to feed the time chain. Read from the operand ranks of the rotation:
// retail's sides need the axis j and k above the direction's components and those above the axis i; ours ranks the
// direction's i and j above the axis j and k, the axis i above the captured k. Forms: the axis passed by value through a
// file-local inline (diagnostic, a one-caller helper) 453 plain inline (out of line, 590 B), 154 forced inline (880 B),
// with the sine and cosine as its arguments 152, with the axis drawn inside it 154; the oscillation as `cos(0.005f *
// time)` 130 and the angle as `0.15f * fraction * oscillation * oscillation` 130 (same code each). Body unchanged.
// Rounded angle held as double with clock record/interval across draw/tick
// count across draw/both clock fields 161/154/162/213. Early seed alone or
// with the early interval 131/122, bounded generator without or with early
// seed 155/160. Early interval with real angle 147; whole time after draw
// 195; elapsed time started before draw 137. Real angle promoted at the
// rotation with early interval/time before draw/time after draw/elapsed
// time scaled after draw 120/127/193/135.
// NOT kept: 122 and 120 both move the single-use interval read ahead of
// the seed update. The 120 form also leaves the 0x1c frame.
// The random sample and sine still share a word in the 0x1c frame. Limit the rotated global
// into the spent axis or separate result, with vector/field publication 197/193 and 197/198.
// Rotate a snapshot, then limit into the global, in place, or into the spent axis with vector/field
// publication 168/199/202/215. NOT kept: the direct-global output ties the opening extent and
// raises the score. Other destinations add copies, and none recovers the 0x20 frame.
// The 0x1c frame still shares the random sample and sine word. Bounded sample as unsigned short/signed long,
// converted at fraction/after oscillation/inside angle 199/199 at each point; drawn before the clock product
// 213/213. NOT kept: both widths remove the retail unsigned correction, keep the short frame and raise the score.
// The random sample and sine share a slot in the 0x1c frame. Capture rotation axis i/j/k
// individually 152/152/152, i+j/i+k/j+k 151/152/151, all in i/j/k or j/k/i order 151/151.
// NOT kept: all reach 880 bytes but leave the small frame, increase the score and
// disturb shared rotation users.
// Unsigned sample converted after direction setup, before axis, or after axis
// 204/201/206, with the oscillation delayed too 206/171/181. Normalized draw
// kept across setup or axis 206/202. NOT kept: all regress, integer forms
// shrink the frame to 0x18 and alter the caller. Sample and sine still share a home.
// On the rounded-real angle carried as double, shared integer draw 135, unsigned/signed
// draw converted after oscillation 135/194, unsigned conversion in the angle 135. With a
// named wave cosine product, product and rounded sine, sum and envelope, or two separate
// cosines 161 each. NOT kept: all raise the score despite restoring the 0x20 frame.
// M3 lane 12 r190 (h2m fast with 0x118140 and 0x117c80; control 130). Reading: the wave tail is retail's but for cell
// offsets, so the frame difference comes from the rotation: retail loads the global's j and k early, keeps them in
// XMM5/XMM4 through rows j and k and spills cross j and cross k (+0x18/+0x10), where the shared helper's body here
// re-reads j from the global for row j and spills one cross term, one cell fewer. A forced-ranking search over the
// XMM priorities moves the count by 2 at most, so the helper's shape, not a ranking, is the cause. Forms: sine and
// cosine named just before the rotation call 152; a `vector3f *direction = &g_55ecd4` local for the rotation and the
// limit call 130 (same code); the sine named ahead of the axis draw 154; the axis copy `const` 130 (same code); the
// cosine named before the call 155. Body unchanged.
// M3 GB r17 (fast with 0x118140, 0x117c80, 0x2551f0, 0x1ff360, 0x1161f0, 0x1e5bb0, 0x26d570; control 130; 23 real trials):
// in shared `include/axis_rotation.h`, `vector_j`+`vector_k` locals with `j+k+i` dot + `cross_j,k,i` or inline `cross_i` or
// staged cross order recover retail's `0x20` frame, `[esp+0x18]` sample slot, and all 53 wave-tail insns (`+0x2a`, `883/880 B`,
// 148-150; `0x1161f0` 144 -> 113 at `1369 B`), but break matched `0x2551f0` (63-70); 3 scalars (`vi`/`vj`/`vk` in ijk/jki/kij)
// hit `880/880 B` (`163-164`) but break `0x2551f0` (113-116) and `0x1ff360` (148); `0x11d180`-style / `j+k+i` plain ptr 147
// (`884 B`, breaks `0x2551f0` 122); `vector3f input = *vector` 161-184; `dot3f`+`cross3f` 157 (`880 B`, breaks both);
// keeping `vector_k` with `projection*axis` first or `cross_j,k,i` ties 130 (all peers intact). In `0x117dd0` alone:
// `s_random_globals *random = g_4e7408` before/after `definition` 130, `axis` at function top 130, `oscillation` ahead of
// `fraction` 199 (`880 B`, folds 1/65535*0.15), `double oscillation` 131, reversed cmp 175. Body unchanged.
// M3 lane 2 r154 (fast with 0x2551f0, 0x1ff360, 0x1e5bb0, 0x1161f0, 0x26d570 and 0x118140; control 130): in the shared
// rotation helper, cross i written inside the i row 130 (same code here; 0x1e5bb0 112); that with both table draws through
// random_unit_vector 130 (889 B); cross k named ahead of cross j with cross i in the row 158 (880 B; 0x2551f0 15 and
// 0x1ff360 60, lost); cross i in the row with only the axis draw through random_unit_vector 154 (880 B). In this function:
// the tick count read into a `short` local, then the draw, then the time product 123 (889 B: ESI loads between the pushes
// as retail, but the seed read moves ahead of the clock loads and the time stays on the x87 stack (`fst`) where retail
// stores and reloads it; a one-use local and a moved statement, so a lead only); the `short` local alone 130 (same code).
// Body unchanged.
// M3 lane 4 r266 (H2M_FAST with 0x118140 and 0x117c80, MATCH; control 130). Dead initialised longs at the top (diagnostic)
// K = 1..8, 12, 16: 130/152/154/154/154/154/138/138/136/136 (880 B for K = 2..6, 882 B from 7), the frame 0x1c at every K,
// so the missing cell is not a symbol-count state. In the shared rotation helper (with 0x2551f0, 0x1ff360, 0x1161f0,
// 0x26d570), the vector's j read into a local beside k, with or without the dot and cross written j, k, i: this function
// 150 (883 B) with retail's 0x20 frame (first difference moves to +0x2a: the global's j and k then stay in registers and
// two cross terms spill), but matched 0x2551f0 63 and 0x1ff360 93, so not kept. Here: the rotation through a
// file-local copy with separate input and result parameters, called with the global for both (diagnostic: a second
// spelling of the shared helper) 154 (880 B, frame 0x1c); the four globals only this function uses (g_55e710, g_55e714,
// g_55ecd0, g_55ecd4) declared `static`, all four or the direction alone, 162 each (880 B, frame 0x1c: the limit call's
// constant push is hoisted into the rotation). Body unchanged.
// M3 lane 5 r253 (fast screen with 0x2551f0, 0x1ff360, 0x26d570, 0x1161f0, 0x1e5bb0 and 0x118140; control 130). The
// dot product's order is the reassociation sort: each product ranks by its higher leaf plus twice its lower leaf, and
// here they sort j, i, k where retail has k, j, i (0x2551f0's retail k, i, j comes from the same helper text). A
// forced-ranking search over the allocator and the entry block's scheduling (32 decisions) moves nothing. In the shared
// rotation helper: a j local beside the k local 148 (0x2551f0 59, 0x1ff360 90, 0x26d570 39); the cross terms ahead of
// the projection 155 (0x2551f0 78, 0x26d570 200); the cross terms computed j, k, i 130 and the j and k rows as
// `sine * cross` 130 (same code everywhere); an i local beside the k local 150 (all three matched callers lost).
// Body and helper unchanged.
// M3 lane 8 r248 (fast screen with 0x118140 and 0x117c80, MATCH each run; control 130; body unchanged). Frame reading: the
// missing cell is the slot retail opens for its second spilled cross term in the rotation; the random sample and the
// tail's stored temporaries then join that newer slot (+0x18) instead of sharing the sine's (+0x14), so the frame follows
// the shared rotation helper's spills. Head forms: the rate cast `(real)field_2_3` 130 (same code); the rate read into a
// `short` local ahead of the draw, the time product after it 123 (ESI and the seed update as retail, but the rate is
// loaded as a word and widened later, and the time stays on the x87 stack with `fst`); the tick count read into a `long`
// ahead of the draw 204 (894 B); both read ahead 172 (885 B); the tick count converted to a real ahead of the draw with
// the rate as `short` 201, as `long` 173; the rate alone as `long` ahead of the draw 197.
// M3 lane GB r33 (10 fast trials with 0x118140, 0x117c80, 0x2551f0, 0x1ff360, 0x26d570, 0x1462e0 all MATCH unless noted;
// control 130 at 889/880 B; body and helper unchanged): both table draws through existing `random_unit_vector` (0x1462e0)
// 125 (888 B, under keep bar; al=102, mk=69); on `random_unit_vector`: `g_55ecd0` clamp as ternary `PIN` 125, `double wave`
// 125 (al=103), `random_next` fraction 125 (alone without `random_unit_vector` 154 at 880 B), `real strength` + `vector3f_scale`
// 125, combined `* 0.01f * 0.3f` gain 142 (883 B), `short ticks = g_510c54->field_2_3;` ahead of draw 119 (887 B, al=92,
// mk=62; `mov esi, [g_4e7408]` between pushes, frame still 0x1c; not kept: one-use local and moved statement); in shared
// `include/axis_rotation.h` on `random_unit_vector`: `axis->*` first in rows 125 (all matched peers intact), k/j/i dot +
// cross_k,j,i order 158 (880 B; breaks matched 0x2551f0 15, 0x1ff360 60, 0x26d570 23).
// M3 lane 2 r163 (H2M fast with 0x118140 and 0x1462e0, MATCH unless noted; control 130). The reassociation ranks of the
// rotation's dot read: the global's i and j leaves weigh 0x540/0x500 and the named k copy 0x280, the axis copy's j, k, i
// 0x320/0x3a0/0x3c0, so the products sort i, j, k where retail sums (k + j) + i. Both table draws through the existing
// random_unit_vector re-measured 125 (888 B); on it: the time product written rate first 125 and with the rate cast to
// real 125 (same code); the frame count stored as a plain read 214 (894 B, matched 0x118140 53: the address-of read stays);
// only the axis draw through random_unit_vector 154 (880 B); only the first draw through it 154 (880 B). Body unchanged.
// M3 lane 6 r259 (reduced-image screens with 0x118140 and 0x1462e0, MATCH each run; control 130, aligned 93, registers
// and slots masked 69). Retail's dot is (k + j) + i with the global's j and k loaded early and i late, the order the
// product ranks give when j is a named copy like k. Measured in the shared rotation helper (every user listed, body
// here unchanged, header restored): a `vector_j` copy declared ahead of `vector_k` and used in every row 150 (883 B,
// frame 0x20 as retail, first difference +0x2a, aligned 100, masked 56), but matched 0x1ff360 93, 0x2551f0 63 and
// 0x26d570 36, with 0x1e5bb0 111 -> 118 and 0x1161f0 95 unchanged; `vector_k` declared first, then `vector_j`, 148
// (883 B, frame 0x20, aligned 76, masked 52), matched 0x1ff360 90, 0x2551f0 59, 0x26d570 39, 0x1e5bb0 111; only
// `vector_j` named (k read from the vector) 157 (880 B, retail's length, frame 0x1c), matched 0x1ff360 96, 0x2551f0
// 116, 0x26d570 20. LEAD, held: the named j copy gives this function retail's frame and fewer aligned rows, but as the
// shared helper it loses three matched users, and a second spelling of the helper for this site is a twin form. On
// this body: the axis declared at the top of the function 130 (same code); the refresh test written `g_55e710 <
// (long)g_4ba034` 130. Body unchanged.
// M3 lane 5 r263 (reduced-image screens with 0x118140, 0x117c80 and 0x1462e0, MATCH each run; control 130, aligned 65). Rank reading
// of the rotation's dot: the global's i and j fields rank 0x10540 and 0x10500, the axis copy's i, j, k 0x103c0, 0x10320
// and 0x103a0, the helper's k copy 0x10280, so the products sort i, j, k; no numbering of the global's fields can put the
// k product first while the helper keeps only the k copy. Forms: both table draws through random_unit_vector re-measured
// 125 (888 B, aligned 64; a forced-ranking search over 30 single decisions on it finds 123 at best, every result keeping
// the 4-byte frame gap); on it: one seed pointer for the three draws 149; the rate converted with an explicit cast 125
// (same code); the gust and the direction as one two-member record global 125 (same code); the rotation's axis taken
// from the draw's returned pointer 125 (same code). Body unchanged.
// M3 lane 15 r164 (reduced-image screens with 0x118140, 0x117c80 and 0x1462e0, all MATCH; control 130). Forms: the rotation's sine
// and cosine as sinf/cosf 132; both table draws through random_unit_vector re-measured 125 (888 B); on it: the fraction
// drawn ahead of the time product 198 (885 B), the sine and cosine named ahead of the axis draw 152 (880 B), the
// magnitude test written `fabs(...) >= 0.0001f` 174 (890 B), the angle written oscillation first 125 (same code). A
// forced-ranking search over 40 spill, pick and priority decisions gives 128 at best, every result keeping the 4-byte
// frame gap. Body unchanged.
// DL281: The integer draw still shares the sine slot. Publish direction validity 183, with ranged fraction 140.
// Ranged fraction with both direction routines 154, normalized or rotated through either or both returned pointers 154.
// Ranged fraction with one generator owner for all indexed draws 125 (NOT kept: gain five), with direction routines 154;
// sine before the axis draw 152, double-precision output scale 154.
// The unsigned draw and rotation sine still share a stack slot (frame 0x1c instead of 0x20).
// Angle sampled from seed and time 154, fraction and time 154, seed and oscillator 203,
// seed and phase 154. Separate sampled turn 550, turn and limit 562, supplied axis with
// turn and limit 154, complete direction update 720. Forced inline turn and limit or
// complete direction update 130 each.
// M3 lane GA r48 (18 untried fast trials across 2 batches checking 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x2551f0,
// 0x1ff360, 0x26d570, 0x1e5bb0, 0x1161f0; control 130 at 889/880 B, +0x2, fr 0x1c, al 93, mk 69; body and
// axis_rotation.h unchanged): on random_unit_vector base: local g_55ecd4 copy around rotation 201 (916 B, fr 0x28,
// same on main), passed to 0x117c80 168 (889 B, fr 0x28, mk 54); definition after angle or at use 156/215;
// s_random_globals *random = g_4e7408 after/before definition 126/126 (887 B, fr 0x1c, al 91, mk 40, recovers retail's
// (j+k)+i dot order without touching axis_rotation.h, all 7 matched peers MATCH, -4 below keep bar; on main 130);
// random first + fraction before time 199 (884 B, mk 38); angle/wind mul orders 125; vector3f *direction = &g_55ecd4
// on ruv/main 238/238 (846 B, fr 0x18, 0x118140 53). Shared axis_rotation.h trials on ruv base: dot3f 114 (al 77,
// mk 47, breaks 0x2551f0/0x1ff360/0x26d570), one_minus_cosine local 154 (880 B, all 7 peers MATCH, same with random
// ptr), projection-first sum 125 (all peers MATCH), all three vector_{i,j,k} copies 163 (880 B, breaks 3 peers),
// dot3f + cross3f 142 (880 B, breaks 3 peers).
// M3 lane 16 r211 (reduced-image screen with 0x118140, 0x117c80, 0x1462e0 and 0x30bf0, all MATCH; control 130, aligned 93, masked
// 69). Forms: both table draws through the existing random_unit_vector re-measured 125 (888 B, masked 64); that with
// the random globals named once (`random`, used by all three draws, as the matched 0x153950 code reads them) ahead of
// the definition lookup 126 (887 B, masked 40: the rest is the 0x1c frame, the seed pointer loaded after the clock
// and the shared rotation's spills), after it 126; the named random globals on main ahead of or after the lookup 130
// (same code); the rotation through 0x146320's existing in-place helper shape (dot summed k, j, i, every cross term
// named) on main 171 (864 B). Body unchanged.
// M3 lane 6 r269 (reduced-image screens with 0x118140, 0x117c80, 0x1462e0 and 0x30bf0, all MATCH; control 130). Values
// bound to a const reference (the #1225 form, match-only): the rotation's sine named after the axis draw and passed
// through the reference 125 (888 B, frame still 0x1c: the int draw and the sine keep sharing a cell); the cosine the
// same way 157 (880 B); the random fraction 198 (893 B); the axis copy 151 (880 B); the angle 126 (887 B); the sine
// form with both table draws through random_unit_vector 154 (880 B). Body unchanged.
// M3 lane 2 r178 (reduced-image screens with 0x118140, 0x117c80, 0x1462e0 and 0x30bf0, all MATCH; control 130; body unchanged). Both
// table draws through random_unit_vector with the random globals named first re-measured 126 (887 B, under the bar).
// On it the rotation's sine and cosine named just ahead of the call 154 (880 B, retail's length, but the global's j is
// then read from memory and k first, against retail's j and k in XMM5/XMM4 ahead of the axis draw), cosine named
// first 158 (880 B); the named sine and cosine without the random pointer 152 (880 B); on this body 152 (880 B).
// M3 lane 2 r180 (reduced-image screens with 0x118140, 0x117c80, 0x1462e0 and 0x30bf0, all MATCH unless noted; control
// 130; body unchanged). Frame packer reading: ours packs the time, the angle, one cross spill, the sine with the integer
// draw's temporary, then the axis (0x1c); retail has one more 4-byte slot between the sine and the axis, a second spilled
// cross term of the shared rotation, and the integer draw (one reference, packed last) joins that newest slot instead of
// the sine's. Forms: the angle as `fraction * (oscillation * oscillation) * 0.15f` 202 (891 B); the squared oscillation
// named once 202; the axis bound by const reference to the table entry 187 (848 B); the frame count read once into a
// local for the test and the store 213 (895 B, matched 0x118140 53); the axis declared, then assigned 130 and the angle
// written oscillation first 130 (same code each).
// M3 lane GB r54 (20 fast trials with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50, 0x2551f0,
// 0x1ff360 and 0x26d570, all MATCH unless noted; control 130 at 889/880 B, fr=0x1c, al=139, mk=67; body and header
// unchanged): cross-TU existing `rotate_direction` + `random_unit_vector` + `s_random_globals *random = g_4e7408` 126
// (887 B, 209/209 rows, fr=0x1c, al=124, mk=38 -- new lowest masked distance without touching axis_rotation.h, -4 under
// keep bar; same 126 with `axis` at function scope or `clock` ptr; without `random` ptr 171 at 863 B, on main draws
// 171; with returned `random_unit_vector` ptr / named sine+cosine before or after / `random` after `definition` 153 at
// 880 B); cross-TU existing `rotate_vector_146320` on main 171 (864 B), + `random_unit_vector` 153 (880 B, mk=48), +
// `random` ptr 153; cross-TU `rotate_vector_170d70` + `random_unit_vector` + `random` ptr 162 (880 B);
// `scale_vector_by_double` 154 (880 B, breaks 0x118140), with `random_unit_vector` + `random` ptr + `function_146650()`
// 126 (breaks 0x118140; same with `rotate_vector_146320` 126); `function_146650()` alone 130 (same code); `function_259d0`
// [0,1] on main 154 (880 B), [0,0.15] with `random_unit_vector` + `random` ptr 156 (880 B); `double oscillation` on
// `random_unit_vector` + `random` ptr 127 (mk=39).
// M3 lane 7 r260 (reduced-image screens with 0x118140, 0x117c80, 0x1462e0 and 0x30bf0, all MATCH; control 130, aligned
// 93). Forms: the axis copy declared const 130; the oscillation written `cos(0.005f * time)` 130; the angle written
// `oscillation * oscillation * fraction * 0.15f` 130; the time written rate first on this body 130 (same code each);
// the rotation's sine and cosine taken of the angle converted to double 162 (880 B, retail's length; aligned 122).
// Body unchanged.
// M3 lane GA r62 (24 untried fast trials + 3 diagnostics across 2 batches checking 0x118140, 0x117c80, 0x1168a0,
// 0x30bf0, 0x1462e0, 0x146650, 0x1ecf50, 0x2551f0, 0x1ff360, 0x26d570, 0x293130, all MATCH; control 130 at 889/880 B,
// fr=0x1c, al=91, mk=67; body unchanged): existing cross-TU `function_293133` on main / with `random_unit_vector` /
// with `random` / with returned axis ptr 163 each (880 B, mk=90). On `rotate_direction` + `random_unit_vector` +
// `s_random_globals *random = g_4e7408` (126 at 887 B, fr=0x1c, al=64, mk=38): `random_unit_vector` on axis only or
// init only 121 each (884 B, al=68, mk=43: loads both g_55ecd4.j and g_55ecd4.k early, but axis.i still takes xmm6 so
// frame stays 0x1c); `short ticks` before draw (match-only one-use local) 119 (887 B, al=62, mk=36); `clock` ptr
// before definition 148; `sine` before axis 153 (880 B); `function_259d0(0, 1)` 153 (880 B); `double` time 185 (on
// main 206); split `wave * 0.01f * 0.3f` 138 (881 B); `direction` ptr, `function_146650()`, returned init ptr, `static`
// globals, `random` before definition, swapped time+angle, ternary clamp, and wind/frame global structs 126 each (same
// code); symbol-count diagnostic K=1..3 126/153/153 (all fr=0x1c).
// M3 lane 6 r280 (h2m fast with 0x118140, 0x117c80, 0x30bf0 and 0x1462e0, all MATCH; control 130, aligned 93).
// Same-file inline helper boundaries: the direction turn (axis draw,
// rotation, limit) 154 (880 B, aligned 108); the starting draw 130 (same code); the gust wave 142 (883 B); both table
// draws through random_unit_vector re-measured 125 (888 B), with the start and turn helpers 125 (same code), with the
// wave helper 142 (883 B). Body unchanged.
// M3 lane 16 r229 (fast screen with 0x118140, 0x117c80 and 0x2551f0, all MATCH; control 130, aligned 65): the axis
// draw alone through random_unit_vector 154 (880 B), the initial draw alone through it 154 (880 B), the fraction as
// random_next's result times 1/65535 154 (880 B, the same aligned rows each); the gust wave computed ahead of the refresh
// test 163 (880 B); the initial-direction block ahead of the time product 206 (880 B). Body unchanged.
// Carrying a seed value through all three draws scored 212 with table indexing or 227 with vector-output
// draws. Publishing once before initial normalization gave 219/228. Publishing before each table copy gave
// 209. With one generator pointer those forms scored 212/210, 219/211 and 209. All ten used a 0x18 frame
// and the caller at 0x118140 scored 53. Normalizing a sampled local before publishing it scored 205 from
// the table or 207 from the vector sampler, both with the original 0x1c frame and a matching caller.
// The first random sample and turn sine share +0x14 instead of separate words. Carry the initial
// direction to a global limit 220, through an in-place limit and wind scale 265, after global
// normalization 219, or publish once after both branches 225. Carry it in the wind output
// with the limit to the global 218, in place 237, after global normalization 188, or through
// a separate refresh copy 271 (caller 0x118140 57 in all four). The existing vector sampler
// for the carried direction alone or for both the direction and turn axis gave 220 each.
// The turn slot across initial normalization gives 217, both optional slots 231, the turn-table pointer 208,
// both table pointers 217. A preloaded axis gives 218, with the vector sampler and first slot 234.
// Keeping the fraction through both slot selections gives 238, or through the first pointer and loaded
// axis 230. All keep the 0x1c frame. The three preloaded-axis forms take caller 0x118140 to 34.
// M3 lane GD r2 (25 fast trials + 1 full check with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50, 0x146320,
// 0x170d70, 0x2551f0, 0x1ff360, 0x26d570, all MATCH unless noted; control 130 at 889/880 B, fr=0x1c, al=96, mk=71;
// body and axis_rotation.h unchanged). HELD LEAD (held as a patch): replacing both table draws with existing
// random_unit_vector, the axis rotation with existing cross-TU rotate_direction, and the wind scaling with existing
// vector3f_scale(&g_55ecd4, (real)((fabs(g_55ecd0) + 0.0075f) * definition->wind_scale * 0.08000000566244125f),
// wind) (no new locals, zero header edits, exact x87 tail preserved) drops 0x117dd0 to 121 in fast and plain full
// check (884/880 B, fr=0x1c, al=91, mk=62; loads g_55ecd4.j and .k early and sums (k+j)+i with .i late; gains
// 0x41640 and 0x24cf66, all peers MATCH), held because it costs layout flipper 0xc2d00 (2 at +0x12e) in the full
// build. Same 121 with s_random_globals *random = g_4e7408 + real strength local, or with random + axis-only
// random_unit_vector (+/- __FILE__, __LINE__ 121/121). Ablations/variants: scale_vector_by_double + rotate_direction
// (with random + both/axis random_unit_vector or main draws) 121/121/147 (breaks 0x118140 at 50, frame 0x4c);
// vector3f_scale alone on main 154 (880 B), with random + function_x84d9e8 + both random_unit_vector 126, with
// rotate_direction + random + main draws 147, with rotate_direction + random + both random_unit_vector (inline
// strength, + function_146650, or double strength cast) 126 each; rotate_direction + both random_unit_vector +
// random + __FILE__/__LINE__ or record local 126, + local gust clamp 146; main + record local 130; main + both
// random_unit_vector + __FILE__/__LINE__ 125; in-place dot3f + cross3f / cross3f_staged / + random_unit_vector +
// random 163 each (880 B); shared axis_rotation.h: separate dot 152 (breaks 0x1ff360 96), cross j/k/i or inline
// cross_i 130 each, cached axis_j/axis_k 151 (breaks 0x1ff360 104, 0x2551f0 182, 0x26d570 228). Left at 121:
// rotate_direction still reloads g_55ecd4.k twice instead of spilling cross_j to +0x18 and keeping axis.i in memory
// (0x1c vs 0x20), and mov esi, [g_4e7408] stays after push edi.
// Lane AO r11 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; control 130): the
// lane GD r2 form above (both draws through random_unit_vector, the turn through rotate_direction, the wind through
// vector3f_scale) rebuilt 121 (884 B); its plain check now keeps 0xc2d00 but loses the layout flipper 0x24cf66 (2, at
// +0x3bd), so it stays a held lead and main's body is restored. On it: the fraction drawn ahead of the time product
// 185 (881 B); the oscillation ahead of the fraction 187 (880 B); the turn axis taken from the draw's returned pointer
// 121 (same code); one seed pointer for the three draws 166; the axis declared at the top 121 (same code); the sine and
// cosine named ahead of the axis draw 169 (863 B), the sine alone 171 (863 B).
// M3 lane GD r4 (20 untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x146320,
// 0x1ecf50, 0x1ff360, 0x2551f0, 0x26d570 and 0x296e60, all MATCH unless noted; control 130 at 889/880 B, +0x2,
// fr=0x1c; body and axis_rotation.h unchanged): existing `rotate_vector_146320` + both `random_unit_vector` +
// inline `vector3f_scale` 126 (887 B, fr=0x1c; same 126 with `random` ptr, inline `random_unit_vector(&axis, ...)`
// arg, `__FILE__, __LINE__`, or ternary `PIN` clamp; with `s, c` locals 153 at 880 B; with `function_259d0` 153 at
// 880 B; without `fraction` local 200 at 880 B); `rotate_vector_170d70` + both `random_unit_vector` + `vector3f_scale`
// 421 (615 B, out of line, same with `random` ptr); `function_x84d9e8` + both `random_unit_vector` + `vector3f_scale`
// (no `random` ptr) 125 (888 B); on held `rotate_direction` + `random_unit_vector` + `vector3f_scale` (121): ternary
// `PIN` clamp 121, nested `random_unit_vector` inside `function_30bf0` and `rotate_direction` 121, `fabs >= 0.0001f`
// 169; on main: `random` before `definition` + `clock` after 152 (880 B), one-statement `PIN(g_55ecd0 + wave * 0.3f)`
// 155, no `fraction` local 199 (880 B), `oscillation` before `fraction` 201 (885 B); shared `include/axis_rotation.h`
// on `random_unit_vector` + `vector3f_scale`: `j, k, i` dot keeping `vector_k` 125 (all 10 peers MATCH, fr=0x1c),
// `j, k, i` dot dropping `vector_k` + `versine` 126 (breaks 0x1ff360 96, 0x2551f0 122, 0x26d570 71, fr=0x1c).
// M3 lane 12 r230 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; plain and full
// checks; control 130, aligned 93/91/67 raw/stack-masked/register-masked). Kept 130 -> 114 (884 B, 86/66/41): the turn
// axis drawn through random_unit_vector and the turn through rotate_direction (part of the lane GD r2 form), with the
// rate read into a `short` local ahead of the fraction's draw and the time product after it (ESI and the seed update
// now as retail's; the rate is still loaded as a word and widened later, and the time stays on the x87 stack with `fst`
// where retail stores and reloads it). The whole GD r2 form rebuilt 121 (884 B, 88/68/43), with the `short` rate 119
// (887 B, 70/62/36), but its full check lost 0x41640 and 0x24cf66 (2 at +0x3bd); with the starting draw left as the
// table lookup (the kept form) the full check loses nothing. Also tried on the rebuilt GD r2 form: the rate as `long`
// 198 (884 B, 69/60/34: `movsx` as retail's but three bytes short at the `fst`); the rate in a `short` and the tick
// count in a `long` ahead of the draw 214 (894 B); the rate as `long` read first with the time product ahead of the
// draw 126 (887 B, the head as main's); on its 119: `(real)time` in the oscillation's argument 198 (884 B), the rate
// read ahead of the definition lookup 142, the angle's factors reordered 119 (same code). Subsets with the `short`
// rate: without the wind through vector3f_scale 119; both draws through random_unit_vector with the shared header
// rotation 119 (887 B, 89/74/36), that with vector3f_scale 119; the axis draw alone through random_unit_vector with the
// header rotation 118 (888 B, 97/92/60); rotate_direction with both table draws 164 (864 B), with vector3f_scale 140.
// Frame packing reading: ours spills one rotation cross term (+0x10) and the random sample, the sine and the tail
// temporaries share +0x14; retail also spills cross j (+0x18), and the newer slot then takes the sample and the tail
// temporaries, which makes the 0x20 frame. Left: that spill (the shared rotation's register choice), the word load of
// the rate and the `fst`.
// M3 lane 12 r232 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; control 114):
// the time product ahead of the draw spelled rate first (`field_2_3 * (real)game_time`, no rate local) 147 (884 B:
// retail's movsx-first rate load and retail's store and reload of the time, but the seed pointer then loads after
// the time product and the rotation's registers move); that with the oscillation ahead of the draw 142 (880 B, the
// time kept with `fst` again); that with a seed pointer local for the three draws 166; on the current body the rate
// as `long` 185 (881 B); the turn through the header's function_x84d9e8 118 (888 B). Body unchanged.
// M3 lane GC r11 (38 untried fast trials across 3 batches on the 114 base with 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x1ecf50 and 0x2551f0 MATCH, plus 0xd0080, 0x1faa20 and 0x28dbd0 for rotate_direction; control 114 at 884/880 B,
// fr=0x1c, +0x2, al=45, mk=25; bodies unchanged): `s_random_globals *random = g_4e7408` (top or after definition) +
// `time = field_2_3 * (real)game_time` (or `game_time` first) 121 (884 B, al=46, mk=26: recovers retail's `movsx` and
// `fstp/fld [esp+8]` but `mov esi, [g_4e7408]` stays after `fild`; + `vector3f_scale` 121, + `function_146650()` 126,
// + `oscillation` before draw 187 at 880 B, no `fraction` local 191 at 880 B); `random` pointer / `record` local /
// `function_146650()` on 114 give 119 (887 B, al=42, mk=23: matches retail's `axis.j/k/i` store order and `(j+k)+i` dot
// while keeping `g_55ecd4.k` in `xmm5`, `axis.i` still takes `xmm6`); `vector3f_scale`, outer `axis`, ternary clamp,
// `(real)rate` cast all tie 114; `sinf`/`cosf` 114 (al=48, mk=28); `fraction` ahead of `time` (no `rate` local) 163
// (881 B, mk=24; with `random` / `long rate` / `short rate` after draw 185); `long rate` before `time` + `random` 126;
// `clock` ptr + `random` 126; nested `random_unit_vector` / named `sine`+`cosine` (before or after) 162 (863 B, fr=0x18);
// `double time` 174 (880 B, fr=0x20, wrong `fstp qword`); local `dir` copy 172 (901 B, fr=0x24); `rotate_vector_170d70`
// 140 (+ `random` 155 at 880 B, fr=0x18); one-statement `wave` 119 (880 B); `>= 0.0001f` 162; `(osc*osc)*fraction` 189.
// Shared `rotate_direction` (restored): `vector_j`+`vector_k` copies recover fr=0x20 and +0x35 (148, 893 B, al=38, mk=23)
// but break all 4 matched callers (0x1ecf50 197, 0xd0080 96, 0x1faa20 250, 0x28dbd0 87); `vector_k` only 119 (breaks all 4);
// `(j+k)+i` dot / `cross_j,k,i` order / `projected` first all tie 114 (all 4 MATCH). Body unchanged.
// M3 lane 12 r234 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; control 114).
// The rotation's XMM registers come from the per-block scratch allocator, not the global ranking: retail uses the
// axis's i member from its stack home at all four uses and keeps the vector's k in a register, ours loads the i member
// once and reads the vector's k from the global again. Unused initialised longs at the top (diagnostic only, not
// kept): 1-3 119 (887 B), 4 146 (880 B), 5-12 131 (882 B), 16-32 156 (891 B), so no symbol-count state beats the
// body. Forms: the time product ahead of the draw with the `short` rate 121 (retail's movsx load and the store and
// reload of the time, but the seed pointer loads after the tick count's fild where retail loads it between the
// pushes); that spelled rate first 121 (same code); a seed-state pointer local for the three draws with that order,
// declared first or after the definition, 126 each (887 B; the pointer load does not move); the draw inside the
// angle after the oscillation with no fraction local 191 (880 B). Body unchanged.
// M3 lane GA r79 (17 untried fast trials across 2 batches checking 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50,
// 0xd0080, 0x1faa20 and 0x28dbd0, all MATCH unless noted; control 114 at 884/880 B, fr=0x1c, +0x2; bodies unchanged):
// on 114 base: time before fraction without rate local (game_time first / cast rate) 147/147 (884 B); time via
// function_146650() or clock ptr before fraction (no rate local) 121/121 (884 B, movsx + fstp/fld, mov esi still late);
// swapped draws (init random_unit_vector, axis table) 114; cross-TU rotate_vector_146320 119 (887 B, retail axis.j/k/i
// order and g_55ecd4.k in xmm5, g_55ecd4.j in memory); 2-use direction ptr in refresh block 119; late g_55ecd4 def 114.
// Shared rotate_direction (restored): inline cross_i keeps all 4 matched callers and all 3 g_55ecd4 components in XMM
// (140, 884 B, spills axis.k instead of cross_j); versine local 119 (breaks 0x1ecf50); no dot local 140 (breaks 3);
// cross3f / cross3f_staged 135/135 (880 B, break all 4); all cross inline 153, staged out 162, local vector copy 153
// (fr=0x24), local axis copy 155 (880 B) all break all 4 callers. Body unchanged.
// M3 lane 5 r298 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; control 114 at
// 884 B). The rotation's XMM registers are given out by the per-block scratch pass (the global ranking holds only the
// integer values and one XMM value), so the colouring order says nothing about the axis's i member. Forms: the time
// product rate first ahead of the draw (no rate local) re-measured 147; on it the turn through the existing
// rotate_vector_146320 171 (863 B), through the header's function_x84d9e8 154 (880 B), the first with the axis taken
// from the table 171 (864 B); function_x84d9e8 with one random-state pointer for the three draws, declared first, 119
// (887 B), and that on the rate-first time product 125 (888 B). Body unchanged.
// M3 lane GA r81 (20 compiled untried fast trials across 2 batches checking 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x1ecf50 and 0x259a0, all MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2, al=45, mk=25; body unchanged):
// cross-TU `function_259a0` 114 (+ time-first 147, + both `random_unit_vector` 119 at 887 B, al=42, mk=23); cross-TU
// `function_2922b5` 441 (596 B, out of line; + time-first 448); `(real)game_time * (long)field_2_3` time-first 147;
// `game_time` + `short rate` ahead of draw 215 (894 B); `s_game_time_globals *clock` on 114 119 (887 B, al=42, mk=23);
// `record` local + time-first 121 (884 B, al=46, mk=26: exact 21 head insns with `mov esi` 5 lines late); `long rate` +
// time-first (no `random` ptr) 121; `random_next` on 114 114; `0.15f * fraction * osc * osc` + both `random_unit_vector`
// 119; match-pursuit inline/`__forceinline` `0x11eed0`-shaped rotations (`(i*i + (j*j + k*k))` + `cross_j/k/i`, and
// `(j*j + k*k) + i*i` with inline `cross_i`) 140 each (884 B; time-first 147) keep both `g_55ecd4.j/k` in XMM; adding
// `vj, vk` (+ `aj, ak`) locals recovers `fr=0x20` and `+0x35` with exact tail (`148` at 893 B, al=38, mk=23; time-first
// + both `random_unit_vector` 155, `+0x2a`) while keeping `axis.i` in `xmm3` and reloading `g_55ecd4.i`. Body unchanged.
// M3 lane 15 r201 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH; control
// 114). The time product ahead of the draw re-measured 121 (every head instruction is retail's; the scheduler emits the
// time chain first and loads the seed pointer after the tick count's fild, where retail loads it between the pushes
// and steps the seed before the fimul). On that 121: the turn's sine and cosine as function-scope locals, the sine
// ahead of the axis draw, 169 (863 B); sinf/cosf for the turn 121 (same code); the oscillation through cosf 121 (same
// code); the first draw's seed address in a local after the product 169 (863 B). The tick count converted into a named
// real first, then the rate, the draw and the product, 190 (894 B: the conversion goes to SSE). Body unchanged.
// M3 lane GB r82 (14 compiled untried fast trials with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50, 0x2551f0,
// 0xd0080, 0x1faa20 and 0x28dbd0 all MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2, al=66, mk=41; body
// unchanged): narrowing `(real)((double)game_time * rate)` on 114 195 (886 B: emits `fild; fmulp` instead of `fimul`;
// rate-first 195, + `(real)time` in cos 195, + `clock` ptr 180 at al=62/mk=36, + both `random_unit_vector` 180 at
// al=62/mk=36; time-first no `rate` local 205, + `random` ptr before definition 200; fraction-first no `rate` local
// 158 at 883 B); `long rate` + `(double)game_time * rate` 185 (881/880 B, al=64, mk=39: recovers `movsx` + `fimul`,
// keeps `fst` and loses 1 head insn shifting positional alignment); `(long)rate` cast and `rate * (real)game_time` on
// 114 114 each (same code); match-pursuit inline rotations on 114: 0x11d290 shape (`k,j,i` dot + `t0/t1/t2`) 156
// (880 B, fr=0x1c), 0x194a10 shape (`i,k,j` dot + `cross_j/k/i` + `axis*k`) 140 (884 B, fr=0x1c), retail-order inline
// (`(k+j)+i` dot + `cross_j/k` + inline `cross_i`, `axis*p` first) 140 (884 B, fr=0x1c, keeps both `g_55ecd4.j/k` in
// XMM and spills `axis.k` while `axis.i` still takes an XMM register).
// M3 lane GA r85 (32 untried fast trials across 3 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and
// 0x2551f0 all MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2; body unchanged): match-pursuit rotation
// calling existing `cross3f` / `cross3f_staged` (`dot3f` + `cross3f(v, a, &cr)` 135 at 880/880 B, plain inline /
// `dot3f(a, v)` + `vj, vk` 135, time-first 142, inline direct `g_55ecd4` 156, `vector3f_scale`+`vector3f_add_scaled`
// 173 at 901 B, + `vi, vj, vk` 163) keeps `axis.i` un-enregistered in `[esp+0x18]` (3-4 memory operands) and matches
// retail's `axis.j`/`axis.k`/`axis.i` dot sequence (`0x117f03..0x117f7d`), but computes `cr.i` first so `fr` stays
// `0x1c`; 3-scalar `vi, vj, vk` rotations (`item_spin_vector` / `vj, vk, vi` / 5-local / plain inline / late `vi`)
// 154-156 (880 B, hoist `1.0f` into `xmm7` and spill `v.j`); `axis_k`-only (`0x175bd0` shape) 155 (fr=0x18), `aj, ak`
// only 114, by-value `vector3f axis` 140 (plain inline 159 at fr=0x18), 5-arg `(in, a, s, c, out)` 162, `0x1ecf50`-style
// dot 141, inline body `vector3f v = g_55ecd4` 157 (fr=0x24), `rot_angle` wrapper 142 (880 B); `function_259d0` with
// `oscillation * oscillation * 0.15f` (NULL or `__FILE__/__LINE__`) 165 (882 B, emits `fld st(1); fmul st(2)`);
// `__FILE__, __LINE__` on 114 / time-first / + both `random_unit_vector` 114/147/121; whole-function `vector3f *dir`
// 119 (time-first 162); `random` + `clock` locals 126; inline `wind_time` helper 147. Body unchanged.
// M3 lane 1 r220 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH unless noted;
// control 114 at 884 B). Reading: about 25 of the 114 are tail rows (the wave, clamp and wind stores) that are the same
// instructions as retail's but sit 4 bytes later, so their address fields do not line up; a body at retail's 880 B
// would drop them. Forms: the frame-count test written `g_55e710 < (long)g_4ba034` 114 (same code); the frame count
// stored from a plain read of the global 211 (890 B, and 0x118140 53: main's address-taken read is needed by the
// caller); the definition lookup after the fraction's draw 222 (896 B, 0x118140 53); the record named before the
// definition lookup 119 (887 B); the wind strength as a `real` 114 (same code); the wave's first factor named as a
// `real` 114 (same code). Body unchanged.
// M3 lane GA r88 (21 untried compiled fast trials + 1 pragma diag across 3 batches with 0x118140, 0x117c80, 0x30bf0,
// 0x1462e0 and 0x1ecf50 MATCH throughout, plus 0xd0080 and 0x1faa20 MATCH on shared rotate_direction trials; control
// 114 at 884/880 B, fr=0x1c, +0x2, al=66, mk=41; body unchanged): Rodrigues forms using `vector3f_scale` +
// `vector3f_add_scaled` + `cross3f` keep `axis.i` as a memory operand at all uses and hold `v.j`/`v.k` in XMM:
// `cross3f(v, a)` + `-s` 127 (887 B, fr=0x24, 209/209 insns), `cross3f(a, v)` + `+s` 122 (892 B, fr=0x24, al=81, mk=67),
// in-place `vector3f_scale` + `vector3f_add_scaled` 133 (901 B, fr=0x18); `0x1055b0`-shape `(1-c)*dot3f` + `axis*dot`
// inline/`__forceinline` 156 (880 B)/140 (884 B, mk=43); `vector3f cr` in `j, k, i` order 147 (880 B); `cross3f` before
// `dot3f` 150 (880 B, fr=0x28); `cross3f(a, v)` + `+ cr*s` 150 (880 B, fr=0x18); `cross3f_staged` + `axis*projected` 135
// (880 B); shared `rotate_direction` with retail cross operand orders / `j, k, i` + `axis*projected` 114/114 (same code,
// matched callers intact). Head forms: `fraction` then `function_146650()` * inline `short` tick-rate 198 (884 B,
// al=62, mk=36: recovers `movsx`, keeps `fst`; + `function_x84d9e8` 199); `dword *seed` time-first 166 (884 B);
// `function_259a0` without `fraction` local (either factor order) 191/191 (880 B); `short rate` without `fraction` local
// 191 (880 B); `long rate` + `double oscillation` 185 (881 B, al=65, mk=40); inline `wind_time_ticks` 147 (884 B);
// `clock` ptr after `fraction` 185 (881 B); `sine` ahead of `axis` with inline `cos` 164 (863 B, fr=0x18); diag
// `#pragma optimize("p", on)` 374 (1033 B). Body unchanged.
// M3 lane 7 r282 (fast screen with 0x118140, 0x117c80 and 0x1eb640, all MATCH; control 114: without a function of the
// shared turn's file listed the reduced image calls the turn out of line, 615 B). Reading: retail's turn spills two cross
// terms (+0x18, shared with the fraction's integer, and +0x10) and gives the sine its own cell (+0x14); ours spills one
// and shares the sine's cell with the fraction's integer, hence the 0x1c frame. Forms: the turn axis read straight from
// the unit-vector table (the draw helper written out, probe) 164 (864 B); the sine named ahead of the axis draw 164 (863
// B); `long rate` 185 (881 B); `fraction * (oscillation * oscillation) * 0.15f` 189 (886 B); the time product and the
// oscillation ahead of the fraction draw 187 (880 B). Body unchanged.
// M3 lane 11 r219 (fast screen with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x1ecf50, all MATCH; control 114).
// Retail's head reads the rate straight from the field (`movsx edx, word [eax+2]`), starts the time product before the
// seed step, stores and reloads time (`fstp`/`fld`) before the cosine and converts the fraction after it. Time computed
// first with the rate read from the field, then the fraction, then the oscillation gives that x87 block (store, reload,
// cosine, then the fraction's `fild`) and puts the turn at retail's row, but 147 (884 B): the turn keeps the axis's i
// component in a register where retail multiplies it from memory (one spill fewer, the 0x1c frame, 4 bytes longer), so
// the tail rows shift. Other orders: time and oscillation ahead of the fraction 142 (880 B, `fst` without reload), with
// a three-use seed pointer local 141, with time from an inline helper 142 (same code); the product in double cast to
// real 161 (882 B), with the fraction between 205; on the 147 form, the sine and cosine named before the turn 171/173
// (864 B), the sine named before the axis draw 162 (880 B). Body unchanged.
// M3 lane GC r26 (18 compiled untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and
// 0x1ecf50 MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2, al=45, mk=25; body unchanged): grouping
// `g_55ecd0`/`g_55ecd4` into one 16-byte struct 114 (same code; + `g_55e710`/`g_55e714` struct 114; + time-first 147;
// + both `random_unit_vector` + `vector3f_scale` 119 at 887 B, al=42, mk=23; + `long rate` 185 at 881 B), moving the
// four globals right above `0x117dd0` 114, `scale_vector_by_double` on 114 114 (same code); raw `_random` step before
// `time` 163 (881 B, al=50, mk=24: recovers both early `mov esi` and `movsx` while keeping `fst`; + wind struct 163;
// + returned `axis_ptr` 202 at 880 B), raw `_random` after `time` 147 (884 B: `movsx` + `fstp/fld`, late `mov esi`);
// `(real)game_time * (long)field_2_3` or `(real)field_2_3` after `fraction` 163/163 (881 B), `(real)((real)game_time *
// (real)field_2_3)` before `fraction` 146 (884 B); `short rate` + `time` + `oscillation` + inline draw 191 (880 B);
// `(oscillation * oscillation) * fraction * 0.15f` 189 (886 B); `cross3f_staged(&axis, &g_55ecd4, &cr)` with `+ cr*s`
// 154 (880 B, fr=0x1c); inline retail-order `cj/ck/ci` Rodrigues with `axis*proj` first 156 (880 B, fr=0x1c, mk=27).
// Body unchanged.
// M3 lane GA r95 (26 compiled untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and
// 0x1ecf50 all MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2; body unchanged). New structural finding:
// copying only `real vj = vector->j;` at the top of an inline Rodrigues rotation (`T05`) recovers retail's `fr=0x20`,
// exact `880/880 B`, `+0x35` first diff, memory-resident `axis.i` (`[esp+0x1c]`) at all four uses, `cross_j` spill,
// and all 54 tail instructions at `[esp+0x18]` (`118`, `208/209` insns: `v.j`/`v.k` swap `xmm4`/`xmm5` and `cross_k`
// omits retail's 1-insn `axis.j*v.i` spill, shifting tail alignment by 4 B; same `118` with retail row order, `kji`/
// `jki` dot, plain inline, both `random_unit_vector`+`vector3f_scale`, or `(1-c)*dot`; with `short rate`+time-first
// `125` at `+0x2a, fr=0x20`; with time-first no rate `156` at `fr=0x1c`; with `versine` or `vk` before `vj` `148` at
// `fr=0x20, 893 B`; with inline `cross_i` `149` at `fr=0x1c`; with `vj` after `dot3f` `112` at `+0x35, fr=0x20, 881 B,
// 209/209` insns -- NOT kept: 1-caller helper and -2 under keep bar). Other Batch 1 trials: `0x23d030`-style staged
// rotation `149` (`880 B`, retail-signed `119` at `887 B`), `0x1f03e0`-style `contact_cross` `135` (`880 B`), `vi` only
// `164` (`864 B`), `vj, vi` `158` (`880 B`), 5-arg aliased `axis`-first `114`, `axis`-first `(cos, sin)` `164` (`863 B,
// fr=0x18`), `vector3f_scale`+`vector3f_add_scaled`+scalar cross `182` (`910 B, fr=0x28`), `vector3f_scale(axis, proj)`+
// `add_scaled` `151` (`880 B, fr=0x24`); head `double oscillation` on 114 / time-first `115`/`148`, `ticks` before
// `fraction` `198`, `(real)(time * 0.005f)` `114`. Body unchanged.
// M3 lane GA r97 (20 compiled untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and
// 0x1ecf50 all MATCH throughout; control 114 at 884/880 B, fr=0x1c, +0x2; body unchanged): on 114: `0.15f`-first /
// `osc`-first angle and ternary clamp all tie 114 (same code); existing header `rotate_vector_170d70` 140 (`884 B`),
// no-rate `fraction` before `time` (direct `field_2_3`, either factor order) 163 (`881 B`), `fabs >= 0.0001f` 162
// (`886 B`), `random` ptr at top / after `definition` + time-first 121 (`884 B`), time-first + `osc`-first 147, wave
// without inner `(real)` casts 138 (`880 B`). On `vj`-after-`dot3f` (`B05` repro 113 at `fr=0x20, +0x35, 881 B`):
// retail `j,k,i`/`k,j,i` dot + `cross_j/k/i` + `axis*proj` tie 113 (`+0x35, fr=0x20, 881 B`), inline `cross_i` 150
// (`fr=0x1c, 880 B`), `vk` alone after `dot3f` 227 (`801 B`), no-rate time-first / frac-first 157/205 (`fr=0x1c,
// 880 B`); `vj` at top + `k,j,i`/`j,k,i` dot + `cross_j/k/i` + `axis*proj` both 118 (`fr=0x20, +0x35, 880/880 B`).
// Body unchanged.
// M3 lane 5 r306 (reduced-image screen with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x1ecf50 MATCH each run; control
// 114 at 884 B, frame 0x1c): the rate a `long` local 185 (881 B); the `long` rate with the time computed ahead of the
// fraction 121 (884 B: retail's direct sign-extending rate load and the time's store and reload are then in place, but
// the random-state pointer loads after the time and the random sample keeps the shared cell, frame 0x1c); the `long`
// rate with the time and the oscillation ahead of the fraction 187 (880 B); the short rate widened `(long)rate` in the
// time product 114 (same code); the short rate with the time and the oscillation ahead of the fraction 187 (880 B).
// Diagnostic (a shared header, restored at once): the draw helper naming its random value in a `dword` local before the
// conversion, on the 121 form 126 (887 B). Body unchanged.
// M3 lane GC r37 (36 compiled untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and
// 0x1ecf50 all MATCH throughout; control 114 at 884/880 B, +0x2, fr 0x1c; body unchanged). Combining lane 5 r306's
// `long rate` + time-first lead with GA r95's `vj` rotation: `vj`-at-top helper reaches `125` (`880/880 B, +0x2a,
// fr 0x20, al 54, mk 43`; identical `125` with retail dot/cross ops, `j,k,i` dot, or plain `inline`), recovering
// `fr 0x20`, direct `movsx edx`, `fstp/fld [esp+8]`, memory-resident `axis.i`, `cross_j` spill, all 47 middle insns
// and all 54 tail insns at `[esp+0x18]`; `vj`-after-`dot3f` helper reaches `120` (`881 B, +0x2a, fr 0x20, 209/209
// insns, mk 40`; same `120` with retail ops or raw `_random` after time) and also emits the `axis.j*v.i` spill, but
// both leave `mov esi, [0x4e7408]` late (`+0x2a`). Writing `vj`-at-top/`vj`-after inline on `g_55ecd4` without a helper
// loses `fr 0x20` back to `0x1c` (`161`/`157` on `long rate`+time-first; `154`/`150` on HEAD), showing the pointer-param
// indirection causes `0x20`. Shared header helpers with `long rate`+time-first: `function_x84d9e8` `125` (`888 B,
// fr 0x1c`), `rotate_vector_170d70` `147` (`884 B, fr 0x1c`). Other `long rate`+time-first probes: inline `(long)` cast
// `147`/`157` (`rotate_direction`/`vj`-after, `fr 0x1c`), `dword *seed` local `166`/`177` (`fr 0x1c`), `g_4e7408` or
// `g_510c54` pointer local `126`/`155` (`esi` still late), raw `_random` before `long rate`+`vj`-after `183` (`880 B,
// +0x35, fr 0x20, esi` early, `fst` no reload). `long rate` before `fraction` before `time`: `vj`-at-top `200` (`880 B,
// +0x35, fr 0x20, al 53`; same with `(double)game_time * rate`, `185` on `rotate_direction`), `vj`-after `184` (`880 B,
// +0x35, mk 38`). Rotation-internal probes: `vj` before `vk` `148` (`893 B`), `axis` by value `153` (`fr 0x1c`),
// `vj`-after + retail ops on HEAD `113` (`881 B, +0x35, fr 0x20, 209/209 insns, mk 38` -- NOT kept: 1-caller helper and
// -1 under keep bar), `vj`-top + retail ops on HEAD `118` (`880 B, al 52`), named `aj_vi` or `dk` before `vj` `148`/
// `155` (`893 B, fr 0x20`), inline `cross_i` on `vj`-top `148`/`155` (`fr 0x1c`). Body unchanged at 114.
// M3 lane 16 r261 (reduced-image screen with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x1ecf50 MATCH; control 114).
// The shared rotate_direction reading the vector's j once at its top 113 (881 B, first +0x35), but every matched user
// of the helper breaks (0x1ecf50 161, 0xd0080 58, 0x1faa20 237, 0x28dbd0 48, 0xe3910 199): restored. The cosine's
// argument named 119 (887 B); the squared oscillation named for the angle 174 (889 B); on the `long` rate time-first
// form (re-measured 121, 884 B) the named argument 126 (887 B) and the named square 181 (889 B). A forced-ranking
// search on that 121 form (12 single scheduler decisions in the entry block) moved nothing. Body unchanged.
// M3 lane 8 r305 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x1ecf50, MATCH each run; control 114 at
// 884/880 B). Values bound to a const reference so they keep a home of their own: the fraction 208 (891 B); the time
// 119 (887 B); the angle 119 (887 B); the oscillation 119 (887 B); the `long` rate with the time first and the time
// through a const reference 126 (887 B: retail's store and reload of the time, but ESI still loads after it). Frame
// reading: the fraction's integer (one reference) joins the shared 4-byte temporary slot; retail has one more slot
// from a second spilled cross term of the rotation. Body unchanged.
// M3 lane 16 r263 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0 and 0x1ecf50, all MATCH each run; control 114 at
// 884 B, register-masked aligned 43). Forms: the initial wind direction drawn through random_unit_vector, as the turn
// axis is, 119 (887 B, masked 38); the draw as
// the length test's argument (`function_30bf0(random_unit_vector(...))`) 119 (same code); that first draw with a `long`
// rate 198 (884 B); with the time product ahead of the fraction 126 (887 B); the axis declared at function scope 114
// (same code). Unused initialised locals at the top (diagnostic) 1 to 8: 119, 119, 119, 146, 131, 131, 131, 131.
// Body unchanged.
// M3 lane 5 r319 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, MATCH each run; control
// 114 at 884/880 B, aligned 86, masked 43). Retail's turn keeps the direction's k in a register and multiplies the
// axis's i from memory; ours reloads k from the global and keeps i. Forms: the time product first with the rate read
// from the field and the axis declared at function scope 147 (884 B); the turn applied to a local copy of the
// direction, copied back after it, 172 (901 B); that with the time product first 179 (901 B); that with the axis at
// function scope 172 (901 B); the time product first with the turn's sine and cosine through sinf/cosf 148 (884 B).
// Body unchanged.
// M3 lane 15 r221 (reduced-image screen with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, MATCH each run; control
// 114 at 884/880 B). Frame reading: retail's fifth 4-byte cell comes from a second spilled cross term inside the turn,
// live with the sine's cell, so the sine keeps +0x14 alone and the fraction's integer, that spill and the tail's three
// stored wave terms share +0x18; ours spills one cross term and shares the sine's cell with the integer and the wave
// terms. Forms: the turn's sine and cosine named ahead of the axis draw 162 (863 B, frame 0x18); named after the draw
// 162 (same code); the angle as `oscillation * oscillation * fraction * 0.15f` 114 (same code); as `fraction *
// (oscillation * oscillation) * 0.15f` 189 (886 B); as `fraction * 0.15f * oscillation * oscillation` 114 (same
// code). Body unchanged.
// M3 lane 15 r222 (fast screens with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, MATCH each run unless
// noted; control 114 at 884/880 B). A forced-ranking search on this body (40 single decisions) gets nothing below 114.
// Forms: the angle as `0.15f * fraction * oscillation * oscillation` 114 (same code); as `oscillation * fraction *
// oscillation * 0.15f` 114 (same code); the flag set as `g_55e714 = !(fabs(...) < 0.0001f)` 171 (891 B); the frame
// count stored from a plain `g_4ba034` read 211 (890 B; 0x118140 also moves, 53 at +0xa); the clamp's upper test
// first 119 (886 B). Body unchanged.
// M3 lane 16 r267 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, MATCH each run; control
// 114 at 884/880 B). The time as two statements (`time = (real)game_time; time *= rate;`): with main's order 114 (same
// code); read ahead of the fraction with no rate local 147 (884 B); the clock first, then the oscillation, then the
// fraction and the angle 142 (880 B: the rate's `movsx` and the clock's `fild` become retail's rows, but the random
// state pointer still loads after the clock reads and the time is kept with `fst` where retail stores and reloads
// it, frame 0x1c); the rate local first and the time's multiply after the fraction 206 (891 B); no rate local with
// the multiply after the fraction 161 (889 B). On the 142 order, a `dword *seed` local for the three draws declared
// after the definition 141 (880 B; the state pointer still loads after the clock), declared ahead of the
// definition 141 (same code), declared after the time 166 (884 B); the one-statement time with a rate local 141 and
// 166 for the same two places; the fraction first with the seed local ahead of the definition, one-statement time
// 158 (881 B), two-statement time 158. Body unchanged.
// M3 lane GC r57 (16 compiled untried fast trials with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640
// MATCH throughout, plus 0xd0080, 0x1faa20, 0x28dbd0 and 0xe3910 on shared rotate_direction trials and 0x293130 on
// its trial; control 114 at 884/880 B, +0x2, fr=0x1c; body and rotate_direction unchanged): head forms: `real rate`
// converted before `fraction` 133 (`889 B`, SSE `cvtsi2ss`), two-statement `time = (real)field_2_3; time *= game_time;`
// before `fraction` 147 (`884 B`) or split across `fraction` 161 (`889 B`), `short rate` or `long rate` with
// `function_146650()` before `fraction` 126/126 (`887 B`, late `mov esi`), and file-local inline tick-rate and seed
// getters with `function_146650()` 126 (`887 B`); axis/call forms on 114: zero-initialised `axis = { 0, 0, 0 }` 155
// (`880 B`, with `long rate` time-first 162 at `880 B`), `axis = *g_4687a4` 114 (same code), axis-first pointer locals
// for `axis` and `g_55ecd4` 147 (`880 B`, `fr=0x18`), cross-TU `function_293133` 156 (`880 B`). Shared `rotate_direction`
// (restored): axis-first pointer copies 153 (`889 B`, breaks 4 callers), `cross_k, cross_j, cross_i` order 147 (`880 B`,
// breaks all 5 callers), inline `cross_i` + retail operand order + `dot3f(axis, vector)` 140 (`884 B`, breaks 0xe3910
// 141), inline `cross_i` + `cross_k` first 149 (`880 B`, breaks all 5), inline `cross_i` + axis-first pointers 153
// (`889 B`, breaks 4); all keep `fr=0x1c` on 0x117dd0. Body unchanged at 114.
// M3 lane 3 r383 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, MATCH each run; control
// 114 at 884/880 B, aligned 86, masked 43). Reading: the missing frame cell is the rotation's cross_j: retail keeps
// axis.i in memory and the global's k in XMM4 and spills cross_j to +0x18 (shared with the random integer and the wave
// temporaries), where ours loads axis.i into XMM6, re-reads the global's k and keeps cross_j in a register (cross_k is
// spilled to +0x10 in both). A forced-ranking search over 60 decisions left the count unchanged. Forms: the turn axis
// declared at function scope, first or after the definition, 114 each (same code); sine and cosine named after the axis
// draw 162 (863 B); the rate, then the time product, then the fraction 121 (884 B); that with the named sine and cosine
// 169 (863 B). Body unchanged.
// M3 lane GC r61 (19 untried fast trials + 3 re-measures + 1 repro across 2 batches checking 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640, all MATCH unless noted; control 114 at 884/880 B, +0x2, fr=0x1c, al=86,
// mk=43; body unchanged). Head forms on 114: `long rate` + `time = (real)game_time` before `fraction` + `time *= rate`
// after 144 (888 B, al=107, mk=48; re-measured: no-rate split 161, `short rate` split 206, `clock` ptr + `short rate`
// 119); file-local inline clock and seed getters time-first 171 (863 B, fr=0x18: direct `movsx` and `fstp/fld [esp+8]`,
// late `esi`) and fraction-first 212 (860 B, fr=0x18: early `esi` and direct `movsx`, `fst`); `function_146650()` after
// `fraction` with `short rate` 119 (887 B, al=70, mk=38), and `function_146650()` time-first with `random` ptr ahead of
// `definition` 126 (887 B, al=72, mk=40, direct `movsx` + `fstp/fld`, late `esi`). Other forms on 114: `double angle`
// 122 (884 B, +0x35, fr=0x20, al=99, mk=82: widens angle slot, reverses `fcos`/`fsin`); whole-function 5-use `wind_dir`
// ptr 246 (822 B, fr=0x14, breaks 0x118140 at 53); four named wave trig terms 146 (880 B, al=80, mk=48); `double wave`
// 114 (884 B, al=87, mk=44). On a file-local rotation helper copying `vector->j` (repro after `dot3f` 113 at 881/880 B,
// +0x35, fr=0x20, 209/209 insns, al=68, mk=38; match-only 1-caller helper): two-step `cross_k`, two-step `cross_j` +
// `cross_k`, reference `axis` parameter, reference `vector` and `axis` parameters, and after-`dot3f` + two-step `cross_k`
// + `vector3f_scale` all tie 113 (881 B, +0x35, fr=0x20, al=68, mk=38); inlining `dot3f` into `projected` 150 (880 B,
// fr=0x1c), + `double angle` 154 (880 B, +0x35, fr=0x20); split no-rate head 160 (880 B, fr=0x1c), split `long rate`
// head 142 (885 B, +0x2a, fr=0x20), inline getters time-first 155 (886 B, +0x2a, fr=0x20). Body unchanged at 114.
// M3 lane GA r128 (33 compiled untried fast trials + 1 repro across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x1ecf50 and 0x1eb640 MATCH throughout; control 114 at 884/880 B, +0x2, fr=0x1c; body unchanged): on clean 114: direct
// tag/pool definition lookup, `const` definition pointer, two separate clamp `if`s, `fabsf`, and `0.1f * 0.8f` tie 114
// (same code); `double oscillation` with `(real)(... * 0.15f)` 115, `double len = fabs(...)` 120, `vector3f_assign` wind
// output 123, RHS-parenthesised `strength` 127, local `gust` clamp 139, `(long)g_4ba034 - g_55e710 > 0` 156, named
// `real len` 162 (`863 B, fr=0x18`), `wind->n[0..2]` 164 (`863 B, fr=0x18`), and no-rate/no-fraction inline draw 191
// (`880 B`). On a file-local rotation helper copying `vector->j` (repro after `dot3f` 113 at `881 B, +0x35, fr=0x20,
// 209/209`): copying `vector->j` after `projected` gives 112 (`881 B, +0x35, fr=0x20`) and after `cross_i` gives 111
// (`883 B, +0x35, fr=0x20, 209/209, al=64`; same 111 with `k,j,i`/`j,k,i` dot, retail operand order, plain `inline`, or
// `const &` axis; 118 at `+0x2a` with `long`/`short` rate + time-first; 143 at `fr=0x1c` without `dot` local; NOT kept:
// one-caller helper and -3 under keep bar); after `cross_j` 115 (`885 B, fr=0x20`), after `cross_k` 119 (`887 B,
// fr=0x1c`), `vector->j` and `vector->i` after `dot3f` 159 (`880 B, fr=0x1c`), `vector3f_assign` output 172 (`903 B,
// fr=0x20`), no-rate/no-fraction draw 209 (`864 B, fr=0x1c`); on `vector->j` at top (`880 B, fr=0x20`): two-step `cross_k`
// and retail operand order tie 118 (`880 B`), dropping `dot` local 149 (`fr=0x1c`). Body unchanged at 114.
// M3 lane 1 r243 (fast screens with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x2551f0, all MATCH each run;
// control 114 at 884/880 B, +0x2, aligned 86, masked 43; without the last five the reduced image calls the turn out
// of line and reads 414 at 615 B). Forms: the rate read after the fraction's draw 185 (881 B: the `movsx` load is
// then retail's, but the whole seed step runs ahead of the clock's loads and the time keeps its `fst`); the same with
// no rate local (the field in the product) 163 (881 B, aligned 79); the rate `short const` 114; the time `real const`
// 114; the time's product under an explicit `(real)` cast 114 (the three 114s the same code); the oscillation's
// argument in a named real 119 (887 B, aligned 70, masked 38: the head is main's, so the rise is not kept).
// Re-measured, already listed: the gust clamped in a local 146 (896 B); the tick count in a named real ahead of the
// draw 190 (894 B). Body unchanged.
// M3 lane GB r131 (20 untried compiled fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x1ecf50 and 0x1eb640 all MATCH throughout, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c, 209/209 insns,
// al=146, mk=59; body unchanged): head forms on 114: `(long)g_510c54->field_2_3` cast after `fraction` 163 (`881 B`);
// `(real)game_time * (real)(long)field_2_3` with `oscillation` before inline draw 191 (`880 B`, same 191 with `long
// rate` or `oscillation * oscillation * draw`); `(real)(long)field_2_3 * (real)game_time` before `fraction` 147 (`884
// B`, recovers `fstp/fld [esp+8]`, late `esi`); first draw via `random_unit_vector` 119 (`887 B, al=128`). Rotation
// forms: inline `0x177d10` pattern (`s`/`c` locals, `g_4417f0` axis, `axis_k`, `cross_j/k/i`) 82 (`880/880 B, fr=0x1c,
// 209/209, al=130, mk=68`, NOT kept: expands existing `rotate_direction` by hand and worsens masked diff 68 vs 59;
// with `j,k,i` dot or `random_unit_vector` 159 at `864 B`, + `vj` 151 at `880 B`); file-local helpers with `axis_k`
// `cross_j/k/i` 155 (`880 B, fr=0x18`), `(1-c)*dot` `j,k,i` `cross_j/k/i` 140 (`884 B`), `vj` + `j,k,i` + inline
// `cross_i` 144 (`883 B, +0x35, fr=0x20`), `vj` + `j,k,i` + `cross_j/k/i` 112 (`881 B, +0x35, fr=0x20, 209/209, NOT
// kept: 1-caller helper and -2`), `vj` after `cross_j` 115 (`885 B, fr=0x20`), `vj` + `vk` 160 (`894 B, fr=0x24`),
// combined time-first + `random_unit_vector` + `vj` helper 197 (`880 B, +0x2a, fr=0x20`); `s`/`c` locals before
// `random_unit_vector` with `rotate_direction` 162 (`863 B`) or `function_x84d9e8` 145 (`880 B`); direct `g_4417f0`
// axis with `rotate_direction` 164 (`864 B`). Body unchanged at 114.
// M3 lane GB r133 (13 untried compiled fast trials + 1 re-check with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50
// and 0x1eb640 all MATCH, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c; body unchanged): head forms: `time`
// before `fraction` with `short rate` 121 (`884 B, al=68, mk=43`); `oscillation * oscillation * fraction * 0.15f` 114
// (same code); 3-use `dword *seed = &g_4e7408->seed` local 199 (`860 B, fr=0x18`), + `time` before `fraction` 201,
// + `time` before `oscillation` with inline draw 200 (`880 B, fr=0x1c`), + both draws through `random_unit_vector`
// 203 (`857 B, fr=0x18`), + `scale_vector_by_double` 172 (`880 B, fr=0x1c`); file-local inline clock/seed getters 126
// (`887 B, fr=0x1c, al=64, mk=34`). File-local force-inline rotation helpers: `vj`+`ak` copy 148 (`893 B, +0x35,
// fr=0x20, al=55, mk=37`, recovering retail's `0x20` frame and both `[esp+0x10]`/`[esp+0x18]` spills); `k,j,i` dot
// 140 (`884 B, fr=0x1c`); by-value `axis` 156 (`880 B, fr=0x1c`); reference parameters 114 (same code); `vj` copy with
// inline `cross_i` and retail multiply order 143 (`881 B, +0x35, fr=0x20, 208/209`). Re-check: `scale_vector_by_double`
// 114 (same code). Body unchanged at 114.
// M3 lane GA r135 (14 compiled untried fast trials with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x1ecf50 and 0x1eb640
// all MATCH throughout, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c, 209/209 insns, al=86, mk=43; body
// unchanged): passing `random_unit_vector`'s returned pointer directly to `rotate_direction` 162 (`863 B, fr=0x18`),
// `unit = &axis` pointer local 147 (`880 B, fr=0x18`), both draws returning pointer into `function_30bf0` and
// `rotate_direction` 146 (`880 B, fr=0x1c, al=68, mk=43`), `function_146650()` without rate local after `fraction` 185
// (`881 B, al=66, mk=41`), `long ticks` + `short rate` before `fraction` 215 (`894 B`), `clock` pointer after `fraction`
// 185 (`881 B, al=66, mk=41`); file-local force-inline rotation helpers matching `0x194a10` (`140`, `884 B, fr=0x1c`),
// `0x11d180` (`140`, `884 B, fr=0x1c`), `dot3f`+`cross3f` (`135`, `880 B, fr=0x1c, mk=41`), 5-arg copied-input
// (`154`, `884 B, fr=0x24`), and `0x194a10` + `j,k,i` dot + `vector->j` copy (plain or inline `cross_i` 143 at `881 B,
// +0x35, fr=0x20`; with `long rate` time-first 150 at `+0x2a, fr=0x20`); `0x177d10` inline pattern keeping
// `random_unit_vector` 82 (`880/880 B, fr=0x1c, 209/209, al=77, mk=53`, NOT kept: expands existing `rotate_direction`
// by hand and raises masked diffs 43 -> 53). Body unchanged at 114.
// M3 lane 8 r316 (plain checks with 0x118140, 0x2551f0 and 0x170d70, MATCH each run; the reduced image builds this
// one differently, 414; control 114 at 884 B): the turn through the shared header's function_x84d9e8 118 (888 B);
// through rotate_vector_170d70 140 (884 B); the rate read straight from the field in the time product, no rate
// local, 163 (881 B); the angle computed inside the frame-count branch 165 (888 B); the gust step written
// `0.3f * wave` 114 (same code). Body unchanged.
// M3 lane GA r138 (39 compiled untried fast trials + 2 repros across 5 batches with 0x118140, 0x117c80, 0x30bf0,
// 0x1462e0, 0x1ecf50 and 0x1eb640 all MATCH unless noted, plus 0x29c860, 0x259d0, 0x146650, 0x146320, 0x2551f0 and
// file peers on their trials, 0 caveats except 1 on function_x84d9e8; control 114 at 884/880 B, +0x2, fr=0x1c,
// al=87, mk=42; body unchanged). New opening lead (held as a patch, match-only: writing `(real)cos(time * 0.005f)`
// at both uses instead of the named `oscillation` local, plus moving `time` ahead of `fraction`): `real time =
// (real)function_146650() * g_510c54->field_2_3;` (or `short`/`long rate` with `g_510c54->game_time`) ahead of
// `fraction` with `fraction * (real)cos(time * 0.005f) * (real)cos(time * 0.005f) * 0.15f` (or double `cos` cast
// whole) drops to 103 (`884/880 B, +0x2, fr=0x1c, al=77, mk=31`), reproducing all 68 opening instructions verbatim
// (`mov esi, [g_4e7408]` between pushes, direct `movsx edx`, `fild`, interleaved seed step, `fimul`, and `fstp/fld
// [esp+8]`); paired with both draws via `random_unit_vector` or existing cross-TU `rotate_vector_146320` 108 (`887 B,
// al=61, mk=26`), with `function_x84d9e8` 107 (`888 B`), and with a file-local rotation helper copying `vector->j`
// after `cross_i` 101 (`883/880 B, +0x4d, fr=0x20, al=56, mk=27`, NOT kept: also a one-caller helper). Non-duplicated
// checks on `function_146650() * field_2_3` ahead of `fraction`: keeping `oscillation` 121 (`al=89, mk=44`; dropping
// `wave` 126 at `880 B`), file-local inline/forceinline square helpers 121/126, inline `fraction` with/without
// `oscillation` 191/146 (`880 B`), direct `game_time * field_2_3` (either order) without `oscillation` 129 (`al=70,
// mk=33`), `pow(cos(...), 2)` 252 (`922 B`, breaks `0x118140`). Other trials on 114: swapping parameters `(wind,
// index)` (updating `0x118140`), dropping `oscillation` on HEAD, `__forceinline` on `surface_record`/
// `surface_definition`, and file-local `n[0..2]`-indexed or axis-first rotation helpers all tie 114; returning `wind`
// 129 (`886 B`), existing cross-TU `function_29c9ee` 134 (`882 B`), `function_259d0(0, 0.15f)` 121 (`887 B`), record
// before fraction + definition after 233 (breaks `0x118140`), time-first + double `oscillation` 148, time-first
// inline draw without `oscillation` 146 (`880 B`); file-local rotation helpers with `vector3f` cross (`j, k` only,
// forceinline or inline `119` at `887 B, fr=0x28, mk=37`; all three `j, k, i` `147` at `880 B`; `j, k` + `vj` `148` at
// `fr=0x20`), `vj`+`vk` or `vj`+`vk`+`aj`+`ak` after `dot3f` `148`/`148` (`886 B, fr=0x20`), `aj`+`ak` after `dot3f`
// `146` (`880 B, fr=0x1c`), `cj`, `vj`, `ck`, `ci` `115` (`885 B, fr=0x20, al=63, mk=37`), and parallel/perpendicular
// decomposition `145` (`888 B, fr=0x28`). Body unchanged at 114.
// M3 lane GB r140 (22 compiled untried fast trials across 2 batches with 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x1ecf50 and 0x1eb640 all MATCH throughout, plus 0x29c860, 0x2551f0 and 0x146320 on their trials, 0 caveats; control
// 114 at 884/880 B, +0x2, fr=0x1c; body unchanged): on HEAD, rate-first `(real)g_510c54->field_2_3 *
// (real)function_146650()` before `fraction` keeping `oscillation` 121 (`884 B`), ternary clamp 114 (same code),
// `vector3f_scale` for `wind` 119 (`887 B`), inline `wave` 119 (`880 B`), `real strength` 114 (same code). Clean
// non-duplicated `oscillation` ahead of `fraction` after `time`: with `function_146650()` or `game_time * rate` 187
// (`880 B`, `fcos` runs before the seed step), with inline `fraction` 191, with `function_x84d9e8` 200, with
// `rotate_vector_146320` 201. Pairing the held match-only opening (`function_146650() * field_2_3` ahead of `fraction`
// with duplicated `cos`, 103) with rotation forms: hand-expanded `0x177d10` rotation keeping `random_unit_vector` 71
// (`880/880 B, +0x2, fr=0x1c`, held as a patch, NOT kept: expands existing `rotate_direction` by hand + match-only
// opening); existing `rotate_vector_170d70` 129 (`884 B`), cross-TU `function_29c9ee` 123 (`882 B`); file-local
// force-inline rotation helpers with `j,k,i` dot and inline `cross_i`: no component copies 129 (`fr=0x1c`, same
// axis-first or vector-first), `aj`/`ak` copies only 103 (`884 B, fr=0x1c`), direct in body without helper 146
// (`880 B, fr=0x1c`), five component copies including `vi` (inline or named `cross_i`) 155 (`880 B, fr=0x1c`), `vj`+`vk`
// copies 130 (`880/880 B, +0x118, fr=0x20`, matching all 75 opening instructions and all 56 tail instructions including
// `[esp+0x18]` byte for byte), and `vj`+`vk`+`aj`+`ak` copies (plain or separate `dot` + two-step `cross_k`) 136
// (`893 B, +0x118, fr=0x20`, matching retail's `axis.j`/`axis.k`/`axis.i` dot order and both cross spills, differing
// because `v->i` is hoisted early and reloaded from memory while `axis.i` stays in `XMM3`). Body unchanged at 114.
// M3 lane GC r79 (30 untried compiled fast trials + 2 repros across 2 batches with 0x118140, 0x117c80, 0x30bf0,
// 0x1462e0, 0x1ecf50 and 0x1eb640 all MATCH throughout, plus 0x146320 and 0x146650 on their trials, 0 caveats; control
// 114 at 884/880 B, +0x2, fr=0x1c; body unchanged): on HEAD (3 trials): existing cross-TU `rotate_vector_146320` 119
// (`887 B`), `function_146650()` after `fraction` + `double oscillation` 120 (`887 B`), and file-local inline seed
// getter + `function_146650()` 119 (`887 B`). On the held `103` verbatim opening (`function_146650() * field_2_3`
// ahead of `fraction` + duplicated `cos`, 27 trials + 2 repros: `vj`+`vk` repro 130 at `880 B, +0x118, fr=0x20`, `vj`
// after `cross_i` repro 101 at `883 B, +0x4d, fr=0x20`): `rotate_vector_146320` + both `random_unit_vector` 135 (`880 B,
// fr=0x1c`); file-local rotation helpers: `vj` after `cross_i` returning `vector3f *` chained into `function_117c80`
// ties 101 (`883 B, +0x4d, fr=0x20`), `vj` at top + two-step `cross_k` + `cross_j/k/i` 103 (`881 B, +0x4d, fr=0x20,
// 209 insns`), clean two-statement `(j+k)+i` dot with named `cross_i/j/k` 103 (`884 B, fr=0x1c, al=99, mk=45`) or
// inline `cross_i` 129 (`884 B, fr=0x1c`), `vj` after `j,k,i` dot + two-step `cross_k` + inline `cross_i` 131 (`881 B,
// +0x118, fr=0x20`), two-statement `(j+k)+i` dot + `vk` + late `vi` 132 (`880/880 B, +0x118, fr=0x20`), `vj`+`vk` with
// named `cross_j/k/i` / exact retail ops + two-step `cross_k` / two-statement `(j+k)+i` dot 136 each (`893 B, +0x118,
// fr=0x20`), `vj`+`ak` + `cross_j/k/i` 136 (`880 B, fr=0x1c`), `vj`+`vk` or `vk`+`vj` with named `cross_i/j/k` 138
// each (`886 B, fr=0x20`), `vector3f out` 149 (`890 B, fr=0x24`, + `vj` after `cross_i` 170 at `fr=0x28`), `vj`+`vk`
// after `dot3f` 151 (`894 B, fr=0x24`), `ri/rj/rk` scalars 161 (`890 B, fr=0x1c`), and two-statement `(j+k)+i` dot with
// late `vi` (`vi` alone 153 at `863 B`, `vj`+`vi` 157, `vj`+`vk`+`vi` / `vk`+`vj`+`vi` / two-step `cross_k` / named
// `cross_i/j/k` / plain `inline` / + `aj`+`ak` 155..156 at `880/880 B, fr=0x1c`). Body unchanged at 114.
// M3 lane GA r143 (44 untried compiled fast trials + 2 repros across 4 batches with 0x118140, 0x117c80, 0x30bf0,
// 0x1462e0, 0x1ecf50 and 0x1eb640 all MATCH every run, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c, 209/209
// insns, al=140, mk=41; body unchanged): on HEAD (4 trials): `0.15f`-first `angle` ties 114 (same code); inline
// `function_x82e52f` with a file-local force-inline squaring helper scores 164 (`880 B, fr=0x1c`, same with `short
// rate` or `function_146650()`, 191 with squaring ahead of draw). On the held `103` verbatim opening (repro `vj+vk`
// `136` at `893 B, +0x118, fr=0x20, mk=27`, 40 untried trials): declaring `vk = v->k` after `cross_i` in a file-local
// rotation helper (plain `inline` or `__forceinline`, with `dot3f`, 1-statement or 2-statement `(j+k)+i` dot, retail
// ops, or `vj` after `cross_k`) drops to **75** (`884/880 B, +0x118, fr=0x20, 209/209 insns, al=110, mk=38`; **87**
// at `+0x35, fr=0x20` on HEAD's opening; held as a patch, NOT kept: one-caller helper + mixed direct/local reads of
// `v->k` + match-only opening); `cross_i` ahead of `proj` with `vk` after `cross_i` 98 (`+0x118, fr=0x20`); `vk` after
// `dot`/`proj` with inline `cross_i` 97 (`880/880 B, +0x118, fr=0x20, mk=35`, same for `dot3f` or `(j+k)+i` dot; named
// `cross_i` 134); `vk` after `cross_j` 108 (`887 B, fr=0x1c, mk=25`); `cj`/`vk`/`ck` + inline `cross_i` 130 (`880 B,
// +0x118, fr=0x20`); `vk`+`vj` top forms 136 (`+0x118, fr=0x20, al=98..111, mk=27`); `vk` top + `vj` after `cross_i`
// 139 (`+0x4d, fr=0x20, mk=32`); `vj`-only no-`dot` helper 138 (`880 B, fr=0x1c`); `vj`+`vk` split across `dot`/`ci`/
// `cj` 128..161 (`fr=0x24`); `vj`+`vk`+`vi` (early or late `vi`, with or without `aj`/`ak`, retail rows, named `ci`,
// two-step `ck`) 155..156 (`880 B, fr=0x1c`, reordering `v->i` store ahead of `cj`/`ck`); early `vi` alone 153 (`863
// B, fr=0x1c`); `vector3f old = *v` 152 (`fr=0x24`, `176` with `vector3f c` at `fr=0x28`). Body unchanged at 114.
// M3 lane GB r146 (50 untried compiled fast trials + 1 repro across 3 batches with 0x118140, 0x117c80, 0x30bf0,
// 0x1462e0, 0x1ecf50 and 0x1eb640 all MATCH every run, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c, 209/209
// insns, al=110, mk=63; repro of held `75` lead 75 at 884/880 B, +0x118, fr=0x20, 209/209, al=71, mk=33; body
// unchanged): on HEAD (8 clean trials): `real time = (real)function_146650() * g_510c54->field_2_3` or `long rate`
// before `fraction` with `double oscillation` 122 (`884 B`; cast before `0.15f` 183; with `short rate` 127), `double
// oscillation` with `(oscillation * oscillation)` 189, `(double)` angle factors 119, outer `(real)` wave cast and
// `(real)` gust step both tie 114; `vk` at top with `dot` local on HEAD 119 (`887 B`). On the held `103` verbatim
// opening (41 untried trials): `vj` at top + `dot` local + `cross_i/j/k` or `cross_j/k/i` (or with `axis` at function
// scope) scores 106 (`880/880 B, +0x118, fr=0x20`, matching all 115 opening+dot+cross_j instructions 0x117dd0..0x117fa7
// except `v->j`/`v->k` swapped on `xmm4`/`xmm5` and `axis.i` ranking above `vj`/`projected`, keeping `axis.i` in
// `[esp+0x1c]` for `v->i` and `v->k`; + `versine` 136, no `dot` local or inline `cross_i` 138 at `fr=0x1c`); `vj` after
// `dot3f` / `projected` / `cross_j` with `cross_i/j/k` or `cross_j/k/i` 102..103 (`881..887 B, +0x4d, fr=0x20, 209/209`,
// inline `cross_i` 139 at `fr=0x1c`); `vj` after `cross_i` + `vk` after `cross_j` 101 (`883 B, +0x4d, fr=0x20`);
// `vk` at top + `dot` local (`cross_i/j/k`, `cross_j/k/i`, `dot3f`, `(j+k)+i` dot, plain `inline`, `axis` at top, or
// returning `vector3f *`) 108 each (`887 B, fr=0x1c`, inline `cross_i` 107 at `888 B`, `versine` or pre-axis `s`/`c`
// 136 at `880 B`, `unit` pointer 140, direct in body 160 at `857 B, fr=0x18`); `vk` after `projected` / `cross_j` /
// `cross_k` with `cross_j/k/i` 134 / 115 / 139; `aj`/`ak` or `versine` on `75` 95 each (`884 B, +0x118, fr=0x20`, no
// `dot` local 139); `vk+vj` / `vj+vk` + `dot3f` + inline `cross_i` 136 (`893 B`), `vk` after `projected` + `vj` after
// `cross_i` 158 (`fr=0x24`); two-statement `dot_jk` clean `cross_j/k/i` 103 (with late `ai` 108); by-value `axis`
// clean / `vj` top / `75` 145 / 145 / 133. Body unchanged at 114.
// M3 lane GA r147 (61 untried compiled fast trials + 2 repros across 4 batches with all 8 matched peers 0x118140,
// 0x117c80, 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH throughout, 0 caveats; control 114 at
// 884/880 B, +0x2, fr=0x1c, 209/209 insns; body unchanged): clean HEAD opening/wave forms (17 trials): `double
// oscillation` ahead of inline `function_x82e52f` with `function_146650()`, `short rate`, or direct `game_time *
// field_2_3` 142 each (`880 B, 209/209, mk=48`), before `fraction` or cast before `0.15f` or `scale_vector_by_double`
// or rate-first 187 (`880 B`), `fraction` cast before `0.15f` 196, `real oscillation` inline `function_x82e52f` with
// `function_146650()` or `short rate` 191 (`+` both `random_unit_vector` or `rotate_vector_146320` 217 at `853 B,
// fr=0x18`; `+ function_x84d9e8` 205; `+ vk` after `cross_i` 193 at `fr=0x20`), `(double)time` wave casts 136 (`880 B`),
// and file-local `0x23d260`-shaped / `0x177d10`-shaped helpers without `axis_k` 149 / 140. On the held `103` verbatim
// opening (`function_146650() * field_2_3` ahead of `fraction` + duplicated `cos`, 44 untried trials + 2 repros of
// `75`/`106`): file-local `rotate_direction` copy, retail multiply orders (`sine * cross_j/k`), `cross_j/k/i`,
// axis-first `dot`, angle-taking helper, and `(sine, cosine, vector, axis)` all tie 103 (`884 B, fr=0x1c, mk=30`;
// cosine-first angle helper 111, `(vector, axis, cosine, sine)` 163 at `fr=0x18`, direct table `axis` 129); existing
// cross-TU `rotate_vector_146320` (repro 108 at `887 B, 209/209, mk=25`, same for angle-taking helper; direct table
// `axis` 153) reproduces retail's `axis.j/k/i` dot and `axis.j*v.i` spill but keeps `axis.i` in `xmm6` and reloads
// `v.j`; file-local `vj`-at-top helper with retail multiply orders, `cross_j/k/i`, plain `inline`, two-statement
// `dot_jk`, angle-taking helper, or `(sine, cosine, vector, axis)` all tie 106 (`880/880 B, +0x118, fr=0x20, mk=30`,
// matching lines 1..115 except `v.j`/`v.k` swap `xmm4`/`xmm5`, `axis.i` ranks above `vj`/`projected` and `cross_j/k`
// above `sine`; staged first cross-k product 136 at `mk=27`, direct `dot3f` 103 at `881 B, +0x4d, fr=0x20, mk=27`, inline `cross_i` 138,
// `(vector, axis, cosine, sine)` 151); `vk`-late with retail multiply orders ties 75 (`884 B, +0x118, fr=0x20`; `j,k,i`
// dot 134, `146320` `versine` 95); `vk`+`vj` top 136 (`mk=27`), `aj`+`ak` top 135; `dot3f`+`cross3f`+`vector3f_scale`+
// `vector3f_add_scaled` 172 (`a x v` 153), `dot3f`+`cross3f` linear/staged 124 (`a x v` 139); `0x23d260` compound
// assignment (`axis_k` / none / `vj` / `vk`) 138 / 138 / 127 / 134; `0x177d10` inline rotation keeping
// `random_unit_vector`: `s`/`c` after draw with `axis_k` (named or inline `cross_i`) 71 (`880/880 B, fr=0x1c, 209/209,
// mk=42`, NOT kept: expands existing `rotate_direction` by hand + match-only opening), without `axis_k` (before or
// after) 129, with `vj` 140 / 144, as a file-local helper 144 (`fr=0x18`). Body unchanged at 114.
// M3 lane GC r87 (26 untried compiled fast trials across 2 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B,
// +0x2, fr=0x1c; body unchanged): on HEAD (6): inline tick-rate getter + `function_146650()` 119 (`887 B`), two-step
// `record`/`definition` alone 119 or with inline tick-rate and seed getters + time-first 126 (`887 B`), `double`
// `sin`/`cos` locals before or after draw 127 each (`887 B`), renamed time/angle/axis locals tie 114. On held `103`
// verbatim opening (20): existing `rotate_vector_146320` with 2-use direction pointer (alone or + both
// `random_unit_vector`), pre-draw `sine`/`cosine`, or returned axis pointer 135 each (`880 B, fr=0x1c`); existing
// `function_x84d9e8` + 2-use direction pointer 108 (`887 B, fr=0x1c`); existing `rotate_vector_170d70` + 2-use
// direction pointer 144 (`880 B, fr=0x18`); existing `rotate_direction` + pre-draw `sine`/`cosine` 151 (`863 B,
// fr=0x18`); file-local `vj`-at-top helper with `axis`-first pointer locals 122 (`892 B, +0x118, fr=0x20`, puts
// `axis.i` in `xmm2` and `v.i` in memory), reference parameters or `n[0..2]` indexing 106 each (`880 B, +0x118,
// fr=0x20`), un-named CSE projection 105 (`882 B, fr=0x1c`, + late `s` 176, no `dot` local 161), late `s = sine` 114
// (`888 B, fr=0x24`), angle-taking helper computing `cos`/`sin` after `cross_k` 137 (`880 B, +0x118, fr=0x20`); no-`vj`
// CSE projection + late `s` 139 (`883 B, +0x4d, fr=0x20`); `vk`-after-`cross_i` helper with `vj` after `cross_j` 161
// (`903 B, fr=0x24`), CSE projection 132 (`880 B, +0x118, fr=0x20`, + late `s` 147), or late `sin`/`cos` angle helper
// 135 (`880 B, fr=0x24`). Body unchanged at 114.
// M3 lane GA r151 (30 untried compiled fast trials across 4 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B,
// +0x2, fr=0x1c; body unchanged): on HEAD (12 trials): commuted `strength * g_55ecd4` ties 114 (same code); existing
// `normalize3d(&g_55ecd4)` (`880/880 B`) and `double oscillation` in HEAD order 115 each; `random_unit_vector` for the
// first draw alone, commuted `strength`, and upper-first `g_55ecd0` clamp 119 each; `function_146650()` + `double
// oscillation` in HEAD order 120; time-first `double` square helper 122; inline and `double wave` with exact `0.001`/
// `(real)cos(time * 0.0001f)` casts 135/137 (`880 B`); `normalize3d` + `function_x84d9e8` 139; `> 0.0001f` 162. On the
// held `103` verbatim opening (18 rotation trials): file-local `vj`/`vk` helper with `j,k,i` dot, inline `cross_i`,
// staged `a.j*v.i`/`v.i*c` and `p*a + v*c` rows hits 104 (`880/880 B, +0x118, fr=0x20`, keeping `axis.i` in `[esp+0x1c]`
// at all 4 uses with zero `g_55ecd4` reloads; `vk` before `vj` 108); adding `aj, ak, ai` locals with named `ci/cj/ck` or
// `cj/ck/ci` hits 119 (`892 B, +0x118, fr=0x20`, 91 opening+dot instructions verbatim with `v.j=xmm5, v.k=xmm4,
// sine=[esp+0x14]` and the two-step cross spill, mirrored on `a.i` in `xmm3` vs `v.i` in memory; inline `ci` 136);
// mirroring with `vi` copied (`vkvjvi` with or without `ak/aj`, or all 6) reorders `v->i` ahead of `cj/ck` at 155..156
// (`880 B, fr=0x1c`); `j,k,i` dot + `cj/ck/ci` clean 103 (`129` inline `ci`, `108` late `vk`); `dot3f` or `j,k,i` dot +
// `vk` after `cross_i` + `p*a+v*c` 75 (`884 B, +0x118, fr=0x20`, + `vj` after `ci` / top 161/141 at `fr=0x24`). Body
// unchanged at 114.
// M3 lane 16 r273 (838 fast trials in three searches over the rotation, each with 0x1eb640 listed and MATCH; control
// 114 at 884 B): a file-local rotation written out as scalars, varying the dot's term order and grouping, how the
// projection is formed, the cross products' order and operand order, two-step cross terms, the row form, and where
// one-use copies of the old direction's and the axis's members are declared. Best 51 (880 B, retail's length, 21 rows
// with registers and stack offsets masked): dot summed j, i, k with the axis first, the projection named with the dot
// inline as `(1 - c) * dot`, cross order i, k, j with j and k in two steps, copies of v.j after the first cross and v.k
// after the third, a.i after the first, a.j after the projection, a.k after the dot. Next 71 (the same with a.k after
// the second cross and the dot in right-grouped j, k, i) and 75 (884 B: i, j, k dot, v.k after the first cross). All
// need the helper's body written out and one-use copies, so they are match-only leads. Body unchanged at 114.
// M3 lane GC r97 (26 untried compiled fast trials across 2 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B,
// +0x2, fr=0x1c; body unchanged): on HEAD (12 trials): 5-arg `(in, axis, sine, cosine, out)` standard rotation helper
// and swapped parameter order `(wind, index)` with 0x118140 updated both tie 114 (`884 B, fr=0x1c`); existing
// `function_x84d9e8` 118 (`888 B`), `rotate_vector_146320` 119 (`887 B`), `rotate_vector_170d70` 140 (`884 B`);
// file-local inline two-field `vector3f` cross helper (0x29c860's shape, 5-arg, angle-taking, or in-place) 134 each
// (`882 B, fr=0x1c`); three-field `vector3f` cross struct 135 (`880 B`); `(real)cos(time * 0.0001f)` wave cast 136
// (`880 B`); 0x1055b0-shaped helper 140 (`884 B`); passing `random_unit_vector`'s returned pointer at both sites 146
// (`880 B`). On the held `103` verbatim opening (14 trials): 5-arg standard helper 103 (`884 B`); `random_unit_vector`
// at both draws with `rotate_direction`, `function_x84d9e8`, or swapped `(wind, index)` 108 each (`887 B, fr=0x1c`:
// matches retail's `axis.j, axis.k, axis.i` store order and keeps `g_55ecd4.k` in a register with 1 load while `axis.i`
// still takes `xmm6`), with `rotate_vector_146320` or inline rate/seed getters 135 (`880 B`), with
// `rotate_vector_170d70` 144 (`880 B, fr=0x18`), or passing returned pointers at both sites 135 (`880 B`); k,j,i dot
// with two-field `vector3f` cross 108 (`887 B, fr=0x28`); 0x29c860-shaped helpers (5-arg, angle, in-place) 123 each
// (`882 B`); three-field `vector3f` cross struct 124 (`880 B`); 0x1055b0-shaped helper 129 (`884 B`). Body unchanged
// at 114.
// F639. The axis copy through copy_vector gets XMM5 at +0x133 but loads K there instead
// of J and still shares +0x14 between sample and sine. Initial draw, axis, both through
// copy_vector 141/125/166. Axis matrix and vector3f_rotate_into_axes 331. Forming the
// cosine and projection sum before reusing the axis for a staged cross 123, subtracting
// by component 156, scaling the cross before vector3f_add 147 or 136 from the projected
// axis. Separate cross and sum 144 at 880 bytes reads J, K, I once each but spills the
// scaled J and K at +0x28 and +0x2c. In-place indexed rows on the global without an input
// copy 157 with cross3f, 144 staged.
// First weight through function_259d0 187. Two-step weighting loop with cosine or phase
// outside 232/267, clock first with cosine inside or outside 245/239. Cosine accumulator
// 114, clock first 121 or 122 in double precision. One real phase for both cosine calls
// after or before the draw 188/189, with the first call as range bound 197.
// Three separate scales with vector3f_add 149. Projecting in the axis with a separate
// scaled tangent 150 or 138 staged. Original cross sign and vector3f_assign on the
// differences 155, adding projection to the scaled direction 182, scaling the axis 136.
// Double phase for the first cosine 119. Clock first with phase before or after the
// sample 108 each, two cosines of that phase 103. Only frame and sample offsets differ
// through +0x115. NOT kept: earlier clock read and one-use phase at 108, earlier clock
// read and repeated cosine at 103. Held as patches.
// M3 lane 6 r326 (H2M_FAST with 0x118140, 0x117c80 and 0x1eb640 MATCH each run; control 114 at 884/880 B, fr=0x1c):
// a forced-ranking search over this body finds no single decision that moves the first difference (the opening's
// scheduling, the seed step ahead of the time product); in the rotation this build reloads the direction's k from
// memory twice once the cross-j product takes its register, where retail keeps k in XMM4 and spills cross j and k
// (its fourth frame cell). Forms: the length named before its test 162 (863 B); the random fraction as a double 119;
// the fraction drawn before the rate is read 185 (881 B); the definition lookup after the time product 212 (889 B);
// the turn's sine named before the axis draw 114 (same code). Body unchanged at 114.
// M3 lane GB r165 (14 compiled untried fast trials across 2 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B,
// +0x2, fr=0x1c; body unchanged): on clean HEAD (10 trials), signed `*(long const *)&g_4ba034`, duplicated double
// `cos(time * 0.005f)` in HEAD's `fraction`-first order, and explicit `(real)fabs(...)` at both `fabs` calls all tie
// 114 (`884 B`); double `0.15` literal with duplicated `(real)cos` 115 (`884 B`); dropping the `(real)` inside
// `cos((real)(time * 0.001))` 136 (`880 B`), dropping both inner `(real)` casts on `0.001` and `0.005` 138 (`880 B`),
// dropping only the `(real)` inside `sin((real)(time * 0.005))` 96 (`880/880 B, +0x2`, NOT kept: drops retail's
// `0x118098 fst` float truncation before `fsin`, which coincidentally frees a register in the rotation); `fabs(...) >=
// 0.0001f` 162 (`886 B`); `double oscillation` cast to `real` before `* 0.15f` in HEAD order 176 (`882 B`); `real rate`
// after `fraction` 185 (`881 B`). On the held `103` `function_146650()` opening (4 trials): `fabs >= 0.0001f` +
// `cos(time * 0.001)` + signed `g_4ba034` 125 (`882 B`); a file-local `vj`/`vk` helper with `(a.j*vj + a.k*vk) + v.i*a.i`
// dot, staged `cross_j`/`cross_k` and inline `cross_i` 136 (`893 B, +0x118`); parenthesized `(cos * cos)` 178 (`886 B`);
// `double oscillation` cast before `* 0.15f` 183 (`882 B`). Body unchanged at 114.
// M3 lane 15 r237 (H2M_FAST with 0x118140, 0x117c80, 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640,
// all MATCH; control 114). Reading: retail's extra frame cell (0x20 against 0x1c) holds a spilled cross term of the
// rotation, later reused for the random sample's integer and the wave's truncations; retail also loads the clock and
// rate ahead of the seed step and stores and reloads the time. Forms: the time product read straight from the clock
// and rate fields ahead of the draw (no `rate` local) 147; the axis declared at function scope 114 (same score); the
// turn angle computed inside the frame-count block ahead of the axis draw 165 (888 B); the wind strength as `real`
// 114 (same score); the drift clamp as one conditional assignment 114 (same score). Body unchanged at 114.
// M3 lane GB r171 (19 compiled untried fast trials across 2 batches checking all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B,
// +0x2, fr=0x1c; body unchanged): 3-use `seed` pointer local (`&g_4e7408->seed`) on HEAD 163 (`884 B`), and with
// `record`, `function_146650()` + `g_510c54->field_2_3` and both `random_unit_vector` draws: two-step `time *=` 189
// (191 without `record`), 1-step `time` with `rotate_direction` 189 (`fr=0x18`), `function_x84d9e8` 172 (`880 B`),
// `rotate_vector_146320` 175 (`880 B`), `rotate_vector_170d70` 190 (`fr=0x18`), inline `function_x82e52f` 203, and
// held 103 opening 178 / 161 / 180 (`fr=0x18`/`0x1c`); `sinf`/`cosf` wave on HEAD 136 (`880 B`, drops `0x118098 fst`
// and narrows `0x118074` qword); compound `angle *= oscillation` with both `random_unit_vector` 171 (`fr=0x18`); 2-use
// `clock` pointer + both `random_unit_vector` with `rotate_direction` or `function_x84d9e8` 126 each (`887 B`, same
// with function-scope 7-use direction pointer); 7-use direction pointer on HEAD with both `random_unit_vector` 119
// (`887 B`), and on held 103 opening (or `record` + held 103 opening + both `random_unit_vector`) 108 each (`887 B,
// fr=0x1c`, matching all 68 opening and 56 tail instructions while `axis.i` still ranks above `projected` and takes
// `xmm6`). Body unchanged at 114.
// M3 lane GB r175 (16 untried compiled fast trials with all 8 matched peers 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 differ / 0 demoted; control 114 at 884/880 B, +0x2,
// fr=0x1c, 209/209 insns; body unchanged): on HEAD (11 trials): `(real)rate * (real)g_510c54->game_time` after
// `fraction` ties 114 (`884 B`, same code); chaining `random_unit_vector`'s returned pointer into `function_30bf0` at
// the first draw alone (`887 B`) and `(real)((double)fraction * oscillation * oscillation * 0.15f)` (`884 B`) both
// give 119. `long rate` with `time` ahead of `fraction` keeping `real oscillation` 121 (`884 B`); file-local inline
// rotation helpers shaped like 0x11d3b0 or the `(1.0f - cosine) * dot3f` / `axis->* * dot` form 140 each (`884 B,
// 210/209 insns`), with existing `basis_dot_xzy` 148 (`880 B`) or `dot3f_kij` 157 (`880 B, fr=0x18`); dropping `short
// rate` for `(long)g_510c54->field_2_3` after `fraction` 163 (`881 B`); `long rate` alone on HEAD 185 (`881 B`); `long
// rate` with `function_146650()` after `fraction` 198 (`884 B`). On the held `103` verbatim opening (5 trials):
// chaining `random_unit_vector` into `function_30bf0` at the first draw alone 108 (`887 B, fr=0x1c`, matches opening
// lines 16..77 and retail's `axis.j/k/i` stores while `g_55ecd4.j` stays in memory and `axis.i` takes `xmm6`);
// file-local inline rotation helpers shaped like 0x11d3b0 or `(1.0f - cosine) * dot3f` / `axis->* * dot` 129 each
// (`884 B`), with `basis_dot_xzy` 137 (`880 B`), or `dot3f_kij` 146 (`880 B, fr=0x18`). Body unchanged at 114.
// M3 lane AO r20 (reduced-image screens with 0x118140, 0x117c80, 0x30bf0, 0x1eb640 and 0x1ecf50 MATCH each run; the
// screen needs 0x1eb640 or 0x1ecf50 in its list, or the rotation stays a call: 615 B, 414; control 114). Read: retail's
// cells are time 8, angle 0xc, the magnitude temporary and one rotation spill 0x10, the sine 0x14, the draw's integer,
// a second rotation spill and the wave's rounding stores 0x18, the axis 0x1c; ours spills the rotation once (axis.i
// held in a register), so the wave shares the sine's cell, the draw's integer shares 0x10 and the frame is one cell
// short. Forms: the axis passed to the rotation through the draw's returned pointer 162 (863 B); the axis renamed 114;
// `time` renamed to sort after the angle 114; the oscillation through the float cosine 114; the drift step
// constant-first 114; the strength as a real 114; the first draw's magnitude in a named local 162 (863 B); the first
// draw through the existing unit-vector draw 119 (887 B). Re-measured: `long rate` 185. Body unchanged.
// M3 lane 16 r288 (fast with 0x118140, 0x117c80, 0x30bf0, 0x1eb640 and 0x1ecf50 MATCH each run; control 114 at
// 884/880 B, +0x2). Forms: the first draw's count as the table's element count 114; the draw test as `g_55e714 ==
// false` 114; the drift's lower bound test written constant-first 114; the strength's sum written constant-first 114
// (same code each); the fraction held as a double 119 (884 B). Body unchanged at 114.
// M3 lane GB r181 (12 untried compiled fast trials with all 8 matched peers 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c;
// body unchanged): on HEAD (9 trials): `(fraction * 0.15f) * oscillation * oscillation` 116 (884 B), existing
// `function_146650()` with `short rate` after `fraction` 119 (887 B), direct table axis draw with `function_x84d9e8`
// 123 (889 B), post-draw `sine`/`cosine` locals with `function_x84d9e8` 145 (880 B), direct table axis draw with
// `rotate_vector_146320` 162 (863 B, fr=0x18) or `rotate_direction` 164 (864 B, fr=0x18), uncasted `field_2_3` after
// `fraction` 163 (881 B), direct assignment to the initialized flag 171 (891 B), and parenthesized `(oscillation *
// oscillation)` with `real oscillation` 189 (886 B). On the held 103 verbatim opening (3 trials): direct table axis
// with `function_x84d9e8` 184 (880 B), plain inline rotation with inline cross expressions and j,k,i dot 185 (880 B),
// and incoming-scalar inline-cross rotation helper 196 (880 B). Body unchanged at 114.
// M3 lane GB r184 (17 untried compiled fast trials across 2 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats on core trials; control 114
// at 884/880 B, +0x2, fr=0x1c; body unchanged): on HEAD: existing cross-TU `function_293133` 156 (880 B, 0x293130
// MATCH) and `function_29c9ee` 134 (882 B, 0x29c860 MATCH); two-step `time` (`real time = (real)function_146650();
// time *= g_510c54->field_2_3;`) before `fraction` 121 (884 B), after `fraction` 185 (881 B), or on HEAD keeping
// `short rate` 114 (884 B); reusing `angle` as accumulator on HEAD 140 (884 B). Single-expression `angle` without
// `fraction` or `oscillation` locals (`function_146650() * field_2_3` then `function_x82e52f * cos * cos * 0.15f`):
// double `cos`, `(real)cos`, and two-step `time` all score 146 (880/880 B, matching lines 2..32 verbatim while folding
// `1/65535 * 0.15f`), with `record` local 168 (880 B), with `function_x84d9e8` 184 (880 B), with `rotate_vector_146320`
// 197 (857 B, fr=0x18), with `function_259a0` 219 (860 B, 0x259a0 MATCH); splitting `angle *= 0.15f` 132 (884 B) and
// `angle = function_x82e52f(...); angle = ...` 129 (884 B). On the held 103 verbatim opening: existing `function_293133`
// 155 (880 B) and `function_29c9ee` 123 (882 B). Body unchanged at 114.
// M3 lane GB r188 (18 untried compiled fast trials with all 8 matched peers 0x118140, 0x117c80, 0x30bf0, 0x1462e0,
// 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH every run, 0 caveats; control 114 at 884/880 B, +0x2, fr=0x1c,
// 209/209 insns; body unchanged): on HEAD (10 trials): compound `*=` steps for `angle` (3-step or 2-step keeping
// `fraction` and `oscillation`) and flipped `!(0.0001f > fabs(...))` all tie 114 (same code); `(real)function_146650()
// * (real)rate` after `fraction`, double `0.15` literal with `real oscillation`, and splitting `double speed =
// fabs(g_55ecd0) + 0.0075f` all score 119 (884..887 B, fr=0x1c); `(real)function_146650() * (real)g_510c54->field_2_3`
// ahead of `fraction` (direct or with 2-step `*=`) scores 121 (884 B, fr=0x1c), paired with existing `function_x84d9e8`
// 125 (888 B) or cross-TU `rotate_vector_146320` 126 (887 B). File-local plain-inline rotation helpers without scalar
// direction/axis copies (8 trials): 2-step `(j+k)+i` dot with `cross_j/k/i` on HEAD ties 114 (same code); existing
// `basis_dot_xzy` 148 (880 B, fr=0x1c), existing `dot3f_kij` 157 (880 B, fr=0x18), and scalar axis-cross-direction
// with `+ cross * sine` 153 on HEAD / 152 on the 103 opening (880 B, fr=0x18); on the 103 opening, a `1.f - cosine`
// local with `(j+k)+i` dot and `cross_j/k/i` or with reference parameters both score 108 (887 B, fr=0x1c, same code
// shape as cross-TU `rotate_vector_146320`), while inlining `cross_i` drops to 153 (863 B, fr=0x18). Body unchanged at
// 114.
// M3 AC794 (16 shared rotation trials). First +0x2. Retail spills the j and k differences before scaling, as at
// 0x2922b0. Retail multiplies by axis i from the stack four times. Here direction k reloads twice and cross j stays in XMM4.
// In rotate_direction, subtract in each row 114, after all sums 148, split each cross or all three 114, scale the
// cross terms first 150 (880 B, frame 0x20, spills scaled terms), accumulate each row 172. vector3f_scale on the
// staged cross, axis or input 132/147/184, vector3f_add_scaled on axis or input 146/168, three scaled vectors 151.
// All cost matches. Same text in all four rotations, projection updated in place 140 (15 lost), paired cross products
// around the dot 149 (18 lost), axial sum first 146 (16 lost), axis and input via vector3f_scale 147 (18 lost).
// M3 lane GB r192 (18 valid untried compiled fast trials across 2 batches with all 8 matched peers 0x118140, 0x117c80,
// 0x30bf0, 0x1462e0, 0x146320, 0x146650, 0x1ecf50 and 0x1eb640 MATCH on every non-pow run, 0 caveats; control 114 at
// 884/880 B, +0x2, fr=0x1c, 209/209 insns; body unchanged): on HEAD (11 trials), existing `scale_vector_by_double`
// (keeping `strength` or inlining its expression) ties 114 (`884 B`, same code); inline `wave` +
// `scale_vector_by_double` 119 (`880 B`); `next` ternary clamp on `g_55ecd0` 139 (`891 B`); a file-local rotation
// helper shaped like 0x194a10 (`i,k,j` dot, `j,k,i` dot, or written directly in the body) 140 each (`884 B`); a
// file-local three-scalar incoming rotation helper with inline cross rows 156 (`880 B`); `pow(cos(time * 0.005f), 2)`
// (HEAD, time-first, or single-expression draw) 253 (`921..922 B, fr=0x18`, emits a `pow` call and breaks `0x118140` at
// 53). `short rate = g_510c54->field_2_3; real time = (real)g_510c54->game_time * rate;` ahead of `fraction` with
// duplicated `cos(time * 0.005f)` reproduces the 103 verbatim opening (`884 B, fr=0x1c`, NOT kept: earlier time read +
// repeated `cos`) without calling `function_146650()`. On that 103 opening (6 trials): the 0x194a10-shaped helper
// (`i,k,j` dot, `j,k,i` dot, or inline `cross_i`) 129 each (`884 B`), with `vj`/`vk` copies 136 (`893 B, +0x118,
// fr=0x20`), by-value `axis` 145 (`880 B`), and the three-scalar incoming helper 155 (`880 B`). Body unchanged at 114.
// @retail 0x117dd0
void function_117dd0(long index, vector3f *wind)
{
	s_surface_definition *definition = surface_definition(surface_record(index));
	short rate = g_510c54->field_2_3;
	real fraction = function_x82e52f(&g_4e7408->seed, NULL, 0);
	real time = (real)g_510c54->game_time * rate;
	real oscillation = (real)cos(time * 0.005f);
	real angle = fraction * oscillation * oscillation * 0.15f;
	if (!g_55e714)
	{
		g_55ecd4 = g_4417f0[random_index(&g_4e7408->seed, 1026)];
		if (!(fabs(function_30bf0(&g_55ecd4)) < 0.0001f)) g_55e714 = true;
	}
	if ((long)g_4ba034 > g_55e710)
	{
		vector3f axis;
		random_unit_vector(&g_4e7408->seed, &axis);
		rotate_direction(&g_55ecd4, &axis, (real)sin(angle), (real)cos(angle));
		function_117c80(&g_55ecd4, &g_55ecd4, 0.34906584f);
		/* retail reloads the frame count after the call, as for an address-taken global (0x4a7c0, 0x248620) */
		g_55e710 = *(dword const *)&g_4ba034;
	}
	real wave = (real)((cos((real)(time * 0.001)) * cos(time * 0.0006f) + (real)sin((real)(time * 0.005))) * cos(time * 0.0001f)) * 0.01f;
	g_55ecd0 += wave * 0.3f;
	if (g_55ecd0 < -0.1f) g_55ecd0 = -0.1f;
	else if (g_55ecd0 > 0.1f) g_55ecd0 = 0.1f;
	double strength = (fabs(g_55ecd0) + 0.0075f) * definition->wind_scale * 0.08000000566244125f;
	wind->i = (real)(g_55ecd4.i * strength); wind->j = (real)(g_55ecd4.j * strength); wind->k = (real)(g_55ecd4.k * strength);
}
// @retail 0x118140
void function_118140(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_surface_vertex *vertex;
	vector3f wind;
	function_117dd0(index, &wind);
	if (record->speed < 1.5f)
	{
		vector3f acceleration = *g_4687a4;
		real gravity = definition->gravity * -3.2086613178253174f;
		real current_weight = 2.0f - definition->damping;
		real previous_weight = 1.0f - definition->damping;
		acceleration.k += gravity / (real)g_510c54->field_2_3 * 0.03125f;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			vector3f force = wind;
			if (!bit_vector_test(record->pinned, i))
			{
				vertex = &record->vertices[i];
				point3f position = vertex->position;
				point3f previous = vertex->previous;
				position.x *= current_weight; position.y *= current_weight; position.z *= current_weight;
				previous.x *= previous_weight; previous.y *= previous_weight; previous.z *= previous_weight;
				position.x = position.x - previous.x; position.y = position.y - previous.y; position.z = position.z - previous.z;
				position.x = acceleration.i + position.x; position.y = acceleration.j + position.y; position.z = acceleration.k + position.z;
				real dot = vertex->normal.j*force.j + vertex->normal.k*force.k + vertex->normal.i*force.i;
				vector3f projected;
				projected.i = vertex->normal.i*dot; projected.k = vertex->normal.k*dot; projected.j = vertex->normal.j*dot;
				vector3f tangent;
				vector3d_from_points3d((point3f *)&projected, (point3f *)&force, &tangent);
				vector3f_scale(&tangent, definition->tangent_drag, &tangent);
				vector3d_from_points3d((point3f *)&tangent, (point3f *)&force, &force);
				vector3f_add((vector3f *)&position, &force, (vector3f *)&position);
				vertex->previous = vertex->position;
				vertex->position = position;
			}
		}
	}
	else for (long i = 0; i < definition->vertex_count; ++i)
	{
		vertex = &record->vertices[i];
		vertex->previous = vertex->position;
	}
}

// @retail 0x118430
void __stdcall function_118430(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	for (long i = 0; i < definition->vertex_count; ++i)
	{
		s_surface_vertex *vertex = &record->vertices[i];
		point3f *source = &definition->vertices[i].position;
		vertex->position = *source;
		vertex->previous = *source;
		vertex->normal = *g_4687ac;
	}
	record->origin = *g_468788;
	function_117a80(index);
}

#include "flexible_surface_calls.h"
#include "shader_cache.h"
extern s_record_pool *g_509434;
long __stdcall function_3ddd0(long);
void function_1cf50();
byte *g_485a80;
// Render-state storage read by the two external state helpers.
// Attribute pairs terminated by 255, as consumed by the retail state helper.

class c_surface_reference_view
{
public:
 virtual void slot0() = 0; virtual void slot1() = 0;
 virtual void slot2() = 0; virtual void slot3() = 0;
 virtual void slot4() = 0; virtual void slot5() = 0;
 virtual void slot6() = 0; virtual void slot7() = 0;
 virtual void slot8() = 0; virtual void slot9() = 0;
 virtual byte *reference() = 0;
};

static inline byte *surface_tag(long index) { return g_4e3b44[index & 0xffff].bytes; }
static inline byte *surface_pointer(byte *base, long offset) { return *(byte **)(base + offset); }

// @retail 0x116b00
void __stdcall function_116b00(long tag_index, long unused, long group, long variant, long pass, long index, void *context)
{
	if (!function_117100(index)) return;
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	long object_index = record->object_index;
	void *lighting = NULL;
	long lighting_index = function_3ddd0(object_index);
	if (lighting_index != NONE)
		lighting = g_509434->data + (lighting_index & 0xffff)*0x100 + 0x44;
	function_1bd50(lighting);
	function_1cdd0(0, 0);
	function_4b2d0(tag_index, group, ((byte *)context)[4], variant, pass);
	long material_index = tag_index == NONE ? *(long *)(g_485a80 + 0xd0) : tag_index;
	byte *reference;
	dword kind = *(dword *)&g_4e3b44[(short)material_index];
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_type_4e7709 *provider = function_137bd0(material_index);
		// This slot returns a tag-reference pointer in retail. The existing
		// interface leaves this slot untyped; keep its public declaration.
		reference = ((c_surface_reference_view *)provider)->reference();
	}
	else reference = surface_pointer(surface_tag(material_index), 0x24);
	byte *groups = surface_pointer(surface_tag(*(long *)reference), 0x5c);
	long group_offset = *(word *)(surface_pointer(groups, 4) + group*10) & 0x1ff;
	long variant_offset = *(word *)(surface_pointer(groups, 0xc) + (group_offset+variant)*2) & 0x1ff;
	long shader_index = *(long *)(surface_pointer(groups, 0x14) + (variant_offset+pass)*10 + 4);
	byte *shader = surface_pointer(surface_pointer(surface_tag(shader_index), 0x20), 4);
	byte *attributes = surface_pointer(surface_tag(*(long *)(shader + 0x100)), 8);
	long normal = vertex_input_index(attributes, 4);
	long tangent = vertex_input_index(attributes, 5);
	long binormal = vertex_input_index(attributes, 6);
	long uv = vertex_input_index(attributes, 3);
	DWORD old_cull;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
	select_immediate_descriptor(59);
	function_1c710(g_51f0f0);
	function_1cf50();
	for (long side = 0; side < 2; ++side)
	{
		real sign = (real)(side == 0 ? 1 : -1);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, side == 0 ? D3DCULL_CCW : D3DCULL_CW);
		if (tangent != NONE) D3DDevice_SetVertexData4f(tangent, g_4687ac->i*sign, g_4687ac->j*sign, g_4687ac->k*sign, 1.0f);
		if (binormal != NONE) D3DDevice_SetVertexData4f(binormal, g_4687a8->i, g_4687a8->j, g_4687a8->k, 1.0f);
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
		for (long i = 0; i < definition->strip_index_count; ++i)
		{
			short vertex_index = definition->strip_indices[i];
			s_surface_rest_vertex *rest = &definition->vertices[vertex_index];
			s_surface_vertex *vertex = &record->vertices[vertex_index];
			if (normal != NONE) D3DDevice_SetVertexData4f(normal, vertex->normal.i*sign, vertex->normal.j*sign, vertex->normal.k*sign, 1.0f);
			if (uv != NONE) D3DDevice_SetVertexData2f(uv, rest->u, rest->v);
			D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
		}
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_CULLMODE, old_cull);
}

// @retail 0x117060
void __stdcall function_117060(void *submission)
{
	function_40f60(submission, function_d4bc0, function_116b00);
}

s_shader_storage g_shader_storage;

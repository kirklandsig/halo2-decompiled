#include "render_source_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
// @flags /O2 /arch:SSE /Ob1 /Gr
#include "material_records_storage.h"
#include "material_shader_storage.h"
#include "material_constants_storage.h"
#include "shader_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
/* UNKNOWN_03BCB0.CPP: predicting one bitmap's texture (unknown_03bcb0.h);
   its own /Ob1 file because retail calls it out of line from 0x16e5e0 */

#include "unknown_11c920.h"
#include "unknown_03bcb0.h"
#include <xtl.h>
#include "globals.h"
#include "geometry_cache.h"
#include "unknown_044e90.h"
#include "unknown_0259d0.h"

void function_3c650(byte const *state);
void function_3d000(real const *state);

// @retail 0x3bf00
bool function_3bf00(byte const *state)
{
	function_3c650(state);
	function_3d000((real const *)state);
	return true;
}

extern byte g_4670bc;
extern long g_4858b8;
struct s_render_reset_state;
void function_16b10(s_render_reset_state *state);
void __stdcall function_352e0(long target, bool multiple);
void function_14bc0(short index, short element, bool use_depth);
byte g_509430;

// @retail 0x3bea0
bool function_3bea0(void)
{
    if (!g_509430)
    {
        g_4670bc = true;
        function_16b10((s_render_reset_state *)g_485b48);
        if (*(long *)((byte *)g_4e0348 + 0x214) > 0)
        {
            long target = g_4858b8;
            function_352e0(22, true);
            function_14bc0((short)target, 0, true);
        }
        g_509430 = true;
        g_4670bc = true;
        function_16b10((s_render_reset_state *)g_485b48);
    }
    return true;
}

#include <string.h>
struct s_frustum_1648d0;
struct s_camera_163db0;
bool function_163db0(s_camera_163db0 const *camera, long identifier, box2f const *rectangle, s_frustum_1648d0 *result);
void function_141590(transform4x3f const *in, transform4x3f *out);
real function_30bf0(vector3f *vector);

struct s_planar_camera
{
	bool disabled;
	byte unknown01[3];
	transform4x3f inverse;
	transform4x3f matrix;
	bool has_plane;
	byte unknown6d[3];
	real offset;
	plane3f plane;
	byte unknown84[4];
	real depth;
	bool valid;
	byte unknown8d[3];
	byte frustum[0x108];
	long count;
	point2f corners[4];
};

struct s_planar_camera_source
{
	point3f origin;
	vector3f normal;
	vector3f horizontal;
	byte unknown24[0x40 - 0x24];
	real offset;
	real depth;
};

PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out);

// Matched in a full build with stand-in SDK headers (was 4): the left axis is stored into the state's matrix
// directly and its address passed to 0x30bf0, with no `left` pointer local; the two products of the inlined
// matrix_cross then load up.j / up.k first as retail does.
// Before, 4 fast (was 7): only the operand order of two products in the inlined matrix_cross differs (retail loads
// up.j then multiplies by left.i, 0x4420e/0x4421c, and loads up.k then multiplies by left.i, 0x44221/0x44226; ours
// loads left.i first in both). Swapping the operands in matrix_cross (k and j terms, four spellings) gives identical
// bytes: the compiler canonicalizes them; 0x3c9a0 shares the helper and stays MATCH.
// Permuter (25 min on r643): best 6, only with volatile stores to the state's count and valid flag; not kept.
// b14K (11-17) walk against retail, fast build on r847: the statements agree with retail one for one (stores, calls,
// constants, corner copy order). Two source changes took 7 to 4: the cross product now takes the field addresses
// directly instead of the old `vector_reference` pointer-to-pointer (13 with the plain `left`, 11 with only the left
// field direct, 5 with both fields direct), and the corner stores go through a local `corners` pointer, which put the
// last corner store (0x1b8) before the `lea edi`/`push esi` of the 0x163db0 call as in retail (5 -> 4). Tried and
// dropped (no change or worse): all 64 operand spellings of the six products (5), every statement order of the
// three terms (no better, most also break 0x3c9a0), reference parameters, swapped helper parameters, `count`/`valid`
// stores moved or swapped (9-25), a frustum local (7). Callers 0x3f2c0 MATCH and 0x3f660 97 unchanged.
// @retail 0x441b0
void function_441b0(s_planar_camera_source const *source, s_planar_camera *state, byte const *view)
{
	memset(state, 0, sizeof(*state));
	state->disabled = false;
	state->matrix.left = source->horizontal;
	function_30bf0(&state->matrix.left);
	vector3f *up = &state->matrix.up;
	up->i = 0.0f - source->normal.i;
	up->j = 0.0f - source->normal.j;
	up->k = 0.0f - source->normal.k;
	function_30bf0(up);
	matrix_cross(&state->matrix.left, &state->matrix.up, &state->matrix.forward);
	function_30bf0(&state->matrix.forward);
	state->matrix.position = source->origin;
	state->matrix.scale = 1.0f;
	function_141590(&state->matrix, &state->inverse);
	state->has_plane = true;
	state->offset = source->offset;
	vector3f const &normal = source->normal;
	state->plane.n = normal;
	state->plane.d = normal.k * source->origin.z + normal.j * source->origin.y + normal.i * source->origin.x + source->offset;
	*(bool *)state->unknown84 = true;
	state->depth = source->depth;
	point2f *corners = state->corners;
	box2f const *rectangle = (box2f const *)(view + 0x68);
	corners[0].x = rectangle->x0;
	corners[0].y = rectangle->y0;
	corners[1].x = rectangle->x1;
	corners[1].y = rectangle->y0;
	corners[2].x = rectangle->x1;
	corners[2].y = rectangle->y1;
	corners[3].x = rectangle->x0;
	corners[3].y = rectangle->y1;
	state->count = 4;
	state->valid = true;
	function_163db0((s_camera_163db0 *)state, 0, rectangle, (s_frustum_1648d0 *)state->frustum);
}

struct s_3c9a0_matrix
{
	real scale;
	vector3f forward, left, up;
	point3f position;
};

real function_30bf0(vector3f *vector);

PRIVATE inline void matrix_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = b->j * a->i - b->i * a->j;
	real j = a->k * b->i - b->k * a->i;
	real i = b->k * a->j - a->k * b->j;
	out->i = i;
	out->j = j;
	out->k = k;
}

// @retail 0x3c9a0
void function_3c9a0(s_3c9a0_matrix *matrix, vector3f const *forward, vector3f const *up)
{
	matrix->scale = 1.0f;
	matrix->up = *up;
	matrix_cross(up, forward, &matrix->left);
	function_30bf0(&matrix->left);
	matrix_cross(&matrix->left, up, &matrix->forward);
	function_30bf0(&matrix->forward);
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
}

struct s_bitmap_view;
D3DTexture *fetch_bitmap_texture(s_bitmap_view *, dword, real);

// @retail 0x3bcb0
D3DTexture *function_3bcb0(s_bitmap_data *bitmap)
{
	return fetch_bitmap_texture((s_bitmap_view *)bitmap, 0xe, 0.0f);
}

struct s_sort_record
{
	word index;
	word key;
	byte unknown04;
	byte group;
	word subkey;
	word value08;
	word unknown0a;
	dword value0c;
	dword value10;
	dword unknown14;
};

struct s_record_source
{
	bool (__stdcall *fill)(long, void *, long, long, long, void *, s_sort_record *);
	dword unknown04;
	long key;
	void *context;
	dword flags;
	byte value14;
	byte value15;
	word unknown16;
};

class c_type_4e7709;
class c_particle_interface;
class c_particle_model_interface;
c_type_4e7709 *function_137bd0(long tag_index);
extern c_particle_interface g_479868;
extern c_particle_model_interface g_479874;

class c_record_reference_view
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7() = 0;
	virtual void slot8() = 0;
	virtual void slot9() = 0;
	virtual long *reference() = 0;
	virtual void slot11() = 0;
	virtual void slot12() = 0;
	virtual void slot13() = 0;
	virtual void slot14() = 0;
	virtual void slot15() = 0;
	virtual void slot16() = 0;
	virtual void slot17() = 0;
	virtual void slot18() = 0;
	virtual void slot19() = 0;
	virtual void initialize(long tag_index) = 0;
};

PRIVATE __forceinline byte *record_format_groups(long tag_index)
{
	long *reference;
	dword kind = *(dword *)g_4e3b44[(short)tag_index].unknown00;
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_record_reference_view *provider = (c_record_reference_view *)function_137bd0(tag_index);
		reference = provider->reference();
	}
	else
		reference = *(long **)(g_4e3b44[tag_index & 0xffff].bytes + 0x24);
	return *(byte **)(g_4e3b44[*reference & 0xffff].bytes + 0x5c);
}

long function_30cd0(bool a, bool b);
long function_30d10(bool a, bool b, bool c);
long function_30da0(bool a, bool b);
long function_30e00(bool a);
bool function_0226d0(void);

// @retail 0x15d70
long function_15d70(long tag, long stage, long pass, bool first, bool second)
{
	byte *definition = g_4e3b44[tag & 0xffff].bytes;
	long result = 0;
	byte *groups = record_format_groups(tag);
	long group = *(word *)(*(byte **)(groups + 4) + pass * 10) & 0x1ff;
	long count = (*(word **)(groups + 0xc))[group + stage] >> 9;
	if (count > 0)
	{
		switch (stage)
		{
		case 10: result = function_30cd0(second, first); break;
		case 11: result = function_30d10(*(word *)(definition + 0x3e) != 0, true, second); break;
		case 12: result = function_30da0(*(word *)(definition + 0x3e) != 0, true); break;
		case 13: result = function_30e00(*(word *)(definition + 0x3e) != 0); break;
		case 3: result = function_0226d0() ? NONE : 3; break;
		}
	}
	else
		result = NONE;
	return result;
}

__declspec(noinline) long function_4cbb0(long tag_index, dword block_index);

PRIVATE __forceinline byte *record_material(long tag, long pass, long stage, long entry)
{
	byte *groups = record_format_groups(tag);
	long group = *(word *)(*(byte **)(groups + 4) + pass * 10) & 0x1ff;
	long first = (*(word **)(groups + 0xc))[group + stage] & 0x1ff;
	long material = *(long *)(*(byte **)(groups + 0x14) + (first + entry) * 10 + 4);
	return *(byte **)(*(byte **)(g_4e3b44[material & 0xffff].bytes + 0x20) + 4);
}

// @retail 0x4dfa0
bool __stdcall function_4dfa0(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	byte *table = *(byte **)((byte *)g_4e0348 + 0x238);
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	s_geometry_block_info *block = (s_geometry_block_info *)(*(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c);
	if (function_12de70(block, 3) && *(word *)(record + 0xe) > 0)
	{
		out->value0c = handle;
		out->unknown04 = 0;
		out->group = 4;
		out->subkey = 0xffff;
		byte *material = record_material(tag, pass, stage, entry);
		out->value10 = (dword)material;
		out->value08 = 0;
		out->unknown14 = 0;
		// The helper returns 0 or 1, so its low byte is the bool result.
		union { long value; bool ready; } result;
		result.value = function_4cbb0(*(long *)((byte *)out->value10 + 0x100), 0);
		return result.ready;
	}
	return false;
}

// @retail 0x4de20
bool __stdcall function_4de20(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
    bool final_value;
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	out->unknown04 = 0;
	if (stage == 1) { final_value = false; goto complete; }
	byte *table = *(byte **)((byte *)g_4e0348 + 0x238);
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	long record_tag = (*(long **)((byte *)g_4e0350 + 0x37c))[(signed char)record[0] * 2 + 1];
	byte *definition = g_4e3b44[record_tag & 0xffff].bytes;
	s_geometry_block_info *block = (s_geometry_block_info *)(*(byte **)(table + 0x14) + *(short *)(record + 6) * 0x2c);
	if (function_12de70((s_geometry_block_info *)(definition + 0x38), 3) && function_12de70(block, 3))
	{
		dword index = out->unknown04;
		out->group = 1;
		out->subkey = 0xffff;
		out->value0c = handle;
		byte *material = record_material(tag, pass, stage, entry) + index * 0x132;
		out->value10 = (dword)material;
		out->value08 = 1;
		out->unknown14 = 0;
		union { long value; bool ready; } availability;
		availability.value = function_4cbb0(*(long *)((byte *)out->value10 + 0x100), 1);
		final_value = availability.ready;
		goto complete;
	}
	{ final_value = false; goto complete; }
complete:
    return final_value;
}

static __forceinline byte *record_format_groups_4e0d0(long tag_index)
{
	long *reference;
	dword const *kind_pointer = (dword const *)g_4e3b44[(short)tag_index].unknown00;
	dword const *const &kept_kind = kind_pointer;
	dword kind = *kept_kind;
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_record_reference_view *provider = (c_record_reference_view *)function_137bd0(tag_index);
		reference = provider->reference();
	}
	else
	{
		byte *definition = g_4e3b44[tag_index & 0xffff].bytes;
		byte *const &kept_definition = definition;
		reference = *(long **)(kept_definition + 0x24);
	}
	byte *format = g_4e3b44[*reference & 0xffff].bytes;
	byte *const &kept_format = format;
	return *(byte **)(kept_format + 0x5c);
}

static __forceinline byte *record_material_4e0d0(long tag, long pass, long stage, long entry)
{
	byte *groups = record_format_groups_4e0d0(tag);
	word const *group_pointer = (word const *)(*(byte **)(groups + 4) + pass * 10);
	word const *const &kept_group = group_pointer;
	long group = *kept_group & 0x1ff;
	word const *first_pointer = &(*(word **)(groups + 0xc))[group + stage];
	word const *const &kept_first = first_pointer;
	long first = *kept_first & 0x1ff;
	byte const *shader_entry = *(byte **)(groups + 0x14) + (first + entry) * 10;
	byte const *const &kept_entry = shader_entry;
	long material = *(long const *)(kept_entry + 4);
	byte *shader = g_4e3b44[material & 0xffff].bytes;
	byte *const &kept_shader = shader;
	byte *block = *(byte **)(kept_shader + 0x20);
	byte *const &kept_block = block;
	return *(byte **)(kept_block + 4);
}

// Matched in a full build with stand-in SDK headers (was 88): private inline copies of the two record helpers read
// each table pointer through a reference-bound local (kind, group word, first word, shader entry, definition,
// format, shader, block), which gives every `.bytes` load the register of its own index as in retail; the pair
// pointer is read the same way, and the 0x4dfa0 tail returns the union's ready byte directly.
// Before:
// score 88 (was 88): logic walked block by block against retail, no logic or behaviour difference. Retail returns 4cbb0's
// al directly (call 4cbb0; pop; ret) and `xor al,al` on the false path; the draft's `result` byte costs a push ebx/setne/test.
// The 4dfa0 union form (availability.ready, return false) gives that tail (381 bytes) but scores 109, because retail also
// keeps four pointers the draft folds: lea eax,[eax+edx*8] + [eax+4] for the g_4e0350+0x37c pair, `add eax,edi; mov eax,[eax]`
// for the tag instance, and lea eax,[eax+edx*2] before xor edx,edx/mov dx,[eax] (group), the movzx (first) and the dead lea
// (shader entry) in the record_material chain; +12 bytes. Tried: named pointers (pair, group, first, shader entry) as
// plain pointers, as a local struct pair and as bitfield structs, hoisted before `block` (105); dropping the (void)& lines (no change).
// Permuter (25 min on r643): best 82, only with volatile stores and reads and record_material's arguments
// reordered (a behaviour change); not kept.
// @retail 0x4e0d0
bool __stdcall function_4e0d0(long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out)
{
	(void)&tag; (void)&context; (void)&pass; (void)&stage;
	(void)&entry; (void)&handle; (void)&out;
	byte *table = *(byte **)((byte *)g_4e0348 + 0x238);
	byte *blocks = *(byte **)(table + 0x14);
	byte *record = *(byte **)(table + 0x1c) + (((dword)handle >> 8) & 0x3fffff) * 24;
	s_geometry_block_info *block = (s_geometry_block_info *)(blocks + *(short *)(record + 6) * 0x2c);
	long const *pair = &(*(long **)((byte *)g_4e0350 + 0x37c))[(signed char)record[0] * 2];
	long const *const &kept_pair = pair;
	long record_tag = kept_pair[1];
	byte *definition = g_4e3b44[record_tag & 0xffff].bytes;
	byte *part = *(byte **)(definition + 0x14) + record[1] * 20;
	if (function_12de70(block, 3) && *(word *)(record + 0xe) > 0)
	{
		out->value0c = handle;
		out->unknown04 = 0;
		out->group = 4;
		out->subkey = 0xffff;
		byte *material = record_material_4e0d0(tag, pass, stage, entry);
		out->value10 = (dword)material;
		switch (part[4])
		{
		case 3: out->value08 = 7; break;
		case 4: out->value08 = 8; break;
		default: out->value08 = 0; break;
		}
		out->unknown14 = 0;
		union { long value; bool ready; } availability;
		availability.value = function_4cbb0(*(long *)(material + 0x100), out->value08);
		return availability.ready;
	}
	return false;
}

typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);

// @retail 0x3b9d0
bool function_3b9d0(s_record_sources *data, long tag_index, long pass, dword and_mask, dword or_mask,
	t_record_fill fill, dword value04, void *context, byte value14)
{
	bool result = false;
	if (data->count < (long)data->unknown00)
	{
		byte *groups = record_format_groups(tag_index);
		dword flags = *(dword *)(*(byte **)(groups + 4) + pass * 10 + 2);
		s_record_source *source = &data->sources[data->count++];
		source->fill = fill;
		source->unknown04 = value04;
		source->context = context;
		source->key = tag_index;
		source->value14 = value14;
		source->value15 = (byte)pass;
		source->flags = (flags & and_mask) | or_mask;
		data->flags |= source->flags;
		result = true;
	}
	return result;
}

s_render_source_storage g_render_source_storage;

// @retail 0x3b8a0
void function_3b8a0(void)
{
	g_4c1a48[0].unknown00 = 0xa00;
	g_4c1a48[0].count = 0;
	void *buffer = VirtualAlloc(0, 0xf000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_4c1a48[0].sources = (s_record_source *)buffer;
	g_4c1a48[1].unknown00 = 0x400;
	g_4c1a48[1].count = 0;
	buffer = VirtualAlloc(0, 0x6000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_4c1a48[1].sources = (s_record_source *)buffer;
	g_4c1a48[2].unknown00 = 0x200;
	g_4c1a48[2].count = 0;
	buffer = VirtualAlloc(0, 0x3000, 0x101000, PAGE_READWRITE);
	if (!buffer) GetLastError();
	g_4c1a48[2].sources = (s_record_source *)buffer;
}

// @retail 0x3b950
void function_3b950(void)
{
	if (g_4c1a48[0].sources)
	{
		if (!VirtualFree(g_4c1a48[0].sources, 0, MEM_RELEASE)) GetLastError();
		g_4c1a48[0].sources = 0;
	}
	if (g_4c1a48[1].sources)
	{
		if (!VirtualFree(g_4c1a48[1].sources, 0, MEM_RELEASE)) GetLastError();
		g_4c1a48[1].sources = 0;
	}
	if (g_4c1a48[2].sources)
	{
		if (!VirtualFree(g_4c1a48[2].sources, 0, MEM_RELEASE)) GetLastError();
		g_4c1a48[2].sources = 0;
	}
}

// Returns bool: its one caller (0x2bcd0) stores AL straight to a byte slot (0x2c10e) with no 0/1 normalisation.
// @retail 0x3ba90
bool function_3ba90(long bit, s_record_sources const *data)
{
	long result;
	/* Retail keeps the source-table pointer on the stack. */
	s_record_sources const *const *reference = &data;
	result = 1 << bit;
	result &= (*reference)->flags;
	return !result;
}

// @retail 0x3bb80
bool __stdcall function_3bb80(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->value10 > right->value10) return true;
	if (left->value10 < right->value10) return false;
	if (left->key > right->key) return true;
	if (left->key < right->key) return false;
	if (left->group > right->group) return true;
	if (left->group < right->group) return false;
	if (left->value08 > right->value08) return true;
	if (left->value08 < right->value08) return false;
	return false;
}

// @retail 0x3bbd0
bool __stdcall function_3bbd0(void const *a, void const *b, void const *context)
{
	s_sort_record const *left = (s_sort_record const *)a;
	s_sort_record const *right = (s_sort_record const *)b;
	if (left->group > right->group) return true;
	if (left->group < right->group) return false;
	if (left->subkey > right->subkey) return true;
	if (left->subkey < right->subkey) return false;
	if (left->value10 > right->value10) return true;
	if (left->value10 < right->value10) return false;
	if (left->key > right->key) return true;
	if (left->key < right->key) return false;
	if (left->value0c > right->value0c) return true;
	if (left->value0c < right->value0c) return false;
	if (left->index > right->index) return true;
	if (left->index < right->index) return false;
	return false;
}

typedef bool (__stdcall *t_record_compare)(void const *, void const *, void const *);
typedef void (__stdcall *t_record_draw)(long, void *, long, long, long, void *, s_sort_record *);
void function_13da70(void *elements, unsigned long count, unsigned long element_size, t_record_compare compare, void const *context);

// @retail 0x3bab0
long function_3bab0(s_record_sources *data, void *context, long mode, s_sort_record *out)
{
	/* All four arguments occupy stack slots in retail. */
	(void)&data;
	(void)&context;
	(void)&mode;
	(void)&out;
	long count = 0;
	for (long i = data->first; i < data->count; ++i)
	{
		s_record_source *source = &data->sources[i];
		if (source->flags & (1 << mode))
		{
			long key = source->key;
			long value15 = source->value15;
			s_sort_record *record = &out[count++];
			record->index = (word)i;
			record->key = (word)source->key;
			if (!source->fill(key, context, value15, mode, source->value14, source->context, record))
				--count;
		}
	}
	t_record_compare compare = function_3bb80;
	if (mode == 5)
		compare = function_3bbd0;
	function_13da70(out, count, sizeof(s_sort_record), compare, data);
	return count;
}

// @retail 0x3bc30
void function_3bc30(void *context, s_record_sources *data, long mode)
{
    void *const *context_reference = &context;
    s_sort_record records[2560];
    long count = function_3bab0(data, *context_reference, mode, records);
    if (count > 0)
    {
        s_sort_record *record = records;
        volatile long remaining = count;
        do
        {
            s_record_source *source = &data->sources[record->index];
            if (*(long *)((byte *)record->value10 + 0x100) != NONE)
            {
                t_record_draw callback = (t_record_draw)source->unknown04;
                callback(source->key, *context_reference, source->value15, mode,
                    source->value14, source->context, record);
            }
            count = remaining;
            ++record;
            remaining = --count;
        } while (count);
    }
}


#include "flexible_surface_calls.h"

struct s_40f60_source
{
	long tag;
	long context;
};

// @retail 0x40f60
void function_40f60(void *submission, surface_render_test fill, surface_render_draw submit)
{
	s_40f60_source const *source = (s_40f60_source const *)submission;
	(void)&fill;
	(void)&submit;
	byte *groups = record_format_groups(source->tag);
	long group = **(word **)(groups + 4) & 0x1ff;
	long count = (*(word **)(groups + 0xc))[group + 15] >> 9;
	for (long i = 0; i < count; ++i)
	{
		s_sort_record record;
		if (fill(source->tag, 0, 0, 15, i, source->context, &record))
			submit(source->tag, 0, 0, 15, i, source->context, &record);
	}
}

bool __stdcall function_4cbf0(long, long, long, long, long, long, void *);
void __stdcall function_4d0b0(long, long, long, long, long, long, void *);

// @retail 0x41020
void __stdcall function_41020(void *submission)
{
	void *const *submission_reference = &submission;
	function_40f60(*submission_reference, function_4cbf0, function_4d0b0);
}

extern long g_467130;
void *g_467134 = (void *)NONE;
s_record_sources *g_467138;
long g_4858b0;
byte g_485a75, g_485a76;
extern byte g_4670bc;
struct s_render_reset_state;
void function_16b10(s_render_reset_state *state);

// @retail 0x44550
void function_44550(void)
{
    g_4858b0 = g_467130;
    g_4670bc = true;
    function_16b10((s_render_reset_state *)g_485b48);
    long mode = g_467130;
    if (((1 << mode) & 0xbffdee) &&
        (mode != 16 || g_48574c == 3 || g_485a75 || g_485a76))
        function_3bc30(g_467134, g_467138, mode);
    g_4858b0 = NONE;
}

extern bool g_4ba019;
extern real g_485b28[7];

// @retail 0x1bf50
bool function_1bf50(long level, long tag, real distance, long *out)
{
    long selected = 0;
    long const *tag_pointer = &tag;
    byte *groups = record_format_groups(*tag_pointer);
    long count = *(long *)groups;
    if (g_4ba019)
        distance *= 2.0f;
    if (level != 5)
    {
        real threshold = g_485b28[level] * distance;
        for (selected = 0; selected < count; ++selected)
        {
            long *reference;
            dword kind = *(dword *)g_4e3b44[(short)*tag_pointer].unknown00;
            if (kind == 0x5052544d || kind == 0x70727433)
            {
                c_record_reference_view *provider = 0;
                switch (kind)
                {
                case 0x5052544d: provider = (c_record_reference_view *)&g_479874; break;
                case 0x70727433: provider = (c_record_reference_view *)&g_479868; break;
                }
                if (provider)
                    provider->initialize(*tag_pointer);
                reference = provider->reference();
            }
            else
                reference = *(long **)(g_4e3b44[*tag_pointer & 0xffff].bytes + 0x24);
            byte *groups = *(byte **)(g_4e3b44[*reference & 0xffff].bytes + 0x5c);
            byte *entries = *(byte **)(groups + 4);
            if (threshold >= *(real *)(entries + selected * 10 + 6))
                break;
        }
    }
    *out = selected;
    long result;
    if (selected < 0)
        result = 0;
    else
        result = selected > count - 1 ? count - 1 : selected;
    *out = result;
    return result < count;
}

void function_1cf50(void);

struct s_4daa0_part
{
    byte unknown00[6];
    word first, count;
    short subpart, subpart_count;
};
struct s_4daa0_subpart
{
    word first, count;
    dword unknown04;
};
struct s_4daa0_geometry
{
    byte unknown00[0xc];
    s_4daa0_subpart *subparts;
    byte unknown10[0x14];
    word *indices;
};

// @retail 0x4daa0
long function_4daa0(bool filtered, bool strip, s_4daa0_geometry const *geometry,
    s_4daa0_part const *part, dword const *mask)
{
    long result = 0;
    if (!filtered)
    {
        long count = part->count;
        word *indices = geometry->indices + part->first;
        function_1cf50();
        D3DDevice_DrawIndexedVertices(strip ? D3DPT_TRIANGLESTRIP : D3DPT_TRIANGLELIST, count, indices);
        result = count;
    }
    else if (strip)
    {
        for (long i = part->subpart; i < part->subpart + part->subpart_count; ++i)
        {
            if (mask[i >> 5] & (1 << (i & 31)))
            {
                s_4daa0_subpart const *subpart = &geometry->subparts[i];
                long count = subpart->count;
                result += count;
                word *indices = geometry->indices + subpart->first;
                function_1cf50();
                D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, count, indices);
            }
        }
    }
    else
    {
        long first = NONE;
        long last = NONE;
        for (long i = part->subpart; i < part->subpart + part->subpart_count; ++i)
        {
            if (mask[i >> 5] & (1 << (i & 31)))
            {
                s_4daa0_subpart const *subpart = &geometry->subparts[i];
                if (first == NONE)
                {
                    first = subpart->first;
                    last = first + subpart->count - 1;
                }
                else if (subpart->first != last + 1)
                {
                    word *indices = geometry->indices + first;
                    function_1cf50();
                    D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, last - first + 1, indices);
                    result += last - first + 1;
                    first = subpart->first;
                    last = first + subpart->count - 1;
                }
                else
                    last = subpart->first + subpart->count - 1;
            }
        }
        if (first != NONE)
        {
            word *indices = geometry->indices + first;
            function_1cf50();
            D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, last - first + 1, indices);
            result += last - first + 1;
        }
    }
    return result;
}

void function_40e30(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context);

struct s_cache_record;
s_cache_record *function_1e2d0(void);
long function_40e10(bool first, bool second);



typedef void (__stdcall *t_41490_callback)(void *);

struct s_41490_record
{
    long type;
    real depth;
    long flags;
    byte active;
    byte unknown0d[0x13];
    void (__stdcall *callback)(void *);
    long tag;
    void *context;
    byte unknown2c[0x38];
    point3f position;
};

/* the definition bytes of a material tag */
PRIVATE __forceinline byte *record_definition(long tag_index)
{
    long index = tag_index & 0xffff;
    return g_4e3b44[index].bytes;
}

/* the level word of a material definition (+0x3c) */
PRIVATE __forceinline word record_definition_level(byte const *definition)
{
    return *(word const *)(definition + 0x3c);
}

/* the flags of one pass (10 bytes each) of a material's format groups */
PRIVATE __forceinline dword record_pass_flags(byte const *groups, long pass)
{
    byte const *passes = *(byte *const *)(groups + 4);
    byte const *entry = passes + pass * 10;
    return *(dword const *)(entry + 2);
}

/* the sort type of a material definition, from its two flag bits at +0x16 */
PRIVATE __forceinline long record_definition_sort_type(byte const *definition)
{
    bool first = (*(word const *)(definition + 0x16) & 1) != 0;
    bool second = ((*(word const *)(definition + 0x16) >> 1) & 1) != 0;
    return function_40e10(first, second);
}

/* the dot product a . b summed k, then i, then j (the order 0x41490 sums its depth in) */
PRIVATE __forceinline real dot3f_kij(vector3f const *a, vector3f const *b)
{
    real result = a->k * b->k;
    result += b->i * a->i;
    result += b->j * a->j;
    return result;
}

/* queues a material's render records for one group and, for a group-0 pass with flag 0x8000, a depth-sorted
   record at the position (its depth along the camera's forward axis, its sort type from the definition's flags) */
// @retail 0x41490
void function_41490(short group, long tag, long kind, real distance, t_record_fill fill,
    dword value, t_41490_callback callback, void *context, point3f const *position)
{
    byte *definition = record_definition(tag);
    long pass;
    function_1bf50(record_definition_level(definition), tag, distance, &pass);
    byte *groups = record_format_groups(tag);
    dword flags = record_pass_flags(groups, pass);
    if (flags & 0x10006e)
        function_40e30(group, tag, distance, record_definition_level(definition), kind,
            0xffffffff, 0, fill, value, context);
    if ((flags & 0x8000) && group == 0)
    {
        s_41490_record *record = (s_41490_record *)function_1e2d0();
        if (record)
        {
            vector3f delta;
            vector3d_from_points3d(&g_485618.position, position, &delta);
            record->context = context;
            record->tag = tag;
            record->type = record_definition_sort_type(definition);
            record->flags = 0;
            record->callback = callback;
            real depth = dot3f_kij(&delta, &g_485618.forward);
            record->depth = 0.0f - depth;
            record->position = *position;
        }
    }
}

#include <math.h>
dword __cdecl pack_color3f(color3f const *color);

// @retail 0x3d000
void function_3d000(real const *state)
{
    real direction[4] = { 1.0f, -1.0f, -1.0f, 0.5f };
    D3DDevice_SetVertexShaderConstant(-75, direction, 1);
    direction[0] = (real)(cos(state[29]) * sin(state[30]));
    direction[1] = (real)(sin(state[29]) * sin(state[30]));
    direction[2] = (real)cos(state[30]);
    direction[3] = state[25];
    real mapped[4];
    mapped[0] = (real)((direction[0] + 1.0f) * 0.5f);
    mapped[1] = (real)((direction[1] + 1.0f) * 0.5f);
    mapped[2] = (real)((direction[2] + 1.0f) * 0.5f);
    mapped[3] = 0.4970000088214874f;
    D3DDevice_SetVertexShaderConstant(-73, mapped, 1);
    if (state[34] > 0.0001f && state[40] > 0.0001f && state[41] > 0.0001f &&
        state[41] - state[40] > 0.0001f)
    {
        real inverse = 1.0f / state[34];
        struct { real b, a; } local_low_high_record;
        local_low_high_record.a = (real)(inverse * state[40] * 16777215.0);
        local_low_high_record.b = (real)(inverse * state[41] * 16777215.0);
        real inverse_range = 1.0f / (local_low_high_record.b - local_low_high_record.a);
        direction[0] = inverse_range;
        direction[1] = 0.0f - inverse_range * local_low_high_record.a;
        direction[2] = 0.0f;
        direction[3] = 0.0f;
        D3DDevice_SetVertexShaderConstant(-72, direction, 1);
    }
    else
    {
        direction[0] = 0.0f;
        direction[1] = 0.0f;
        direction[2] = 0.0f;
        direction[3] = 0.0f;
        D3DDevice_SetVertexShaderConstant(-72, direction, 1);
    }
    D3DDevice_SetRenderState(D3DRS_FOGCOLOR, pack_color3f((color3f const *)(state + 22)));
    real parameters[4];
    memcpy(parameters, state + 36, sizeof(parameters));
    if (parameters[2] > 0.0001f)
        parameters[2] = 1.0f / parameters[2];
    if (parameters[3] > 0.0001f)
        parameters[3] = 1.0f / parameters[3];
    parameters[1] = 0.0f - state[37];
    D3DDevice_SetVertexShaderConstant(-74, parameters, 1);
    parameters[0] = state[13];
    parameters[1] = state[14];
    parameters[2] = state[15];
    parameters[3] = 1.0f;
    D3DDevice_SetVertexShaderConstant(-71, parameters, 1);
}


#include <string.h>
#include "visibility_slot.h"
#include "sampler_state.h"
struct s_shader_cache;
extern byte *g_485a80;
extern long g_4858b8;
void function_1c590(s_shader_cache *state, long tag, long index);
void __stdcall function_1c710(void *state);
void function_14bc0(short index, short element, bool use_depth);
void function_12d50(bool scaled, real const *projection, real *output);
dword function_1cbe0(long mode, dword index, long slot_index);
point3f g_4c1b08[4];

#pragma inline_depth(0)
PRIVATE __forceinline void submit_quad_vertices(void)
{
    D3DDevice_Begin(D3DPT_QUADLIST);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_4c1b08[0].x, g_4c1b08[0].y, g_4c1b08[0].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_4c1b08[3].x, g_4c1b08[3].y, g_4c1b08[3].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_4c1b08[2].x, g_4c1b08[2].y, g_4c1b08[2].z, 1.0f);
    D3DDevice_SetVertexDataColor(9, 0xffffffff);
    D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, g_4c1b08[1].x, g_4c1b08[1].y, g_4c1b08[1].z, 1.0f);
    D3DDevice_End();
}
#pragma inline_depth()

// @retail 0x3bf20
long __stdcall function_3bf20(s_slot *slot, byte *data)
{
    g_4670bc = true;
    function_16b10((s_render_reset_state *)g_485b48);
    function_1cbe0(0, 0, 2);
    function_1c710(g_51f0f0);
    function_14bc0((short)g_4858b8, 0, true);
    D3DPIXELSHADERDEF program;
    memset(&program, 0, sizeof(program));
    program.PSRGBOutputs[0] = 0xc0;
    program.PSAlphaOutputs[0] = 0xc0;
    program.PSCombinerCount = 0x11101;
    program.PSTextureModes = 0;
    program.PSInputTexture = 0;
    program.PSDotMapping = 0;
    program.PSCompareMode = 0;
    program.PSRGBInputs[0] = 0xc4200000;
    program.PSAlphaInputs[0] = 0xd4301010;
    program.PSConstant0[0] = 0;
    program.PSConstant1[0] = 0;
    program.PSC0Mapping = 0xffffffff;
    program.PSC1Mapping = 0xffffffff;
    program.PSFinalCombinerConstants = 0x1ff;
    D3DDevice_SetPixelShaderProgram(&program);
    function_12d50(false, NULL, NULL);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(3, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(3, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
    D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
    D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
    D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
    D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    D3DDevice_SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    submit_quad_vertices();
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    return 0x4b000;
}



#include <math.h>
s_3c9a0_matrix g_4c1b9c;

PRIVATE __forceinline void set_bump_component(long stage, D3DTEXTURESTAGESTATETYPE component, real value)
{
    D3DDevice_SetTextureStageState(stage, component, *(dword *)&value);
}

// MATCH (M3 lane 12 r208, on the form lanes 15, 14 and 5 built up; their notes, in git history, list each form's score):
// the sine and cosine are plain locals taken through the float math entries, so each x87 result passes one
// float conversion step before its store; that step is what lets retail's cosine reload ahead of the x87 sine product
// (the matched 0x1544e0 shows the same order with a float angle). The offset and the heading are named doubles and
// atan2 takes double arguments (the scheduler works in 81-instruction windows, and these conversion steps place the
// window's end where retail's is); the squares and sine products are vectors filled i, j, k, the versine is written
// in each grouped shared product as 0x1544e0 groups its own, and the stores follow 0x1544e0's order.
// @retail 0x3c650
void function_3c650(byte const *state)
{
    vector3f view_forward = g_4b9dac;
    double offset = *(real const *)(state + 0x8c);
    double heading = atan2((double)view_forward.i, (double)view_forward.j);
    double angle = heading + offset;
    real sine = sinf(angle);
    real cosine = cosf(angle);
    vector3f const *axis = g_4687b0;
    vector3f squares;
    squares.i = axis->i * axis->i;
    squares.j = axis->j * axis->j;
    squares.k = axis->k * axis->k;
    vector3f sine_axis;
    sine_axis.i = axis->i * sine;
    sine_axis.j = axis->j * sine;
    sine_axis.k = axis->k * sine;
    g_4c1b9c.scale = 1.0f;
    g_4c1b9c.forward.i = (1.0f - squares.i) * cosine + squares.i;
    real xy = ((1.0f - cosine) * axis->i) * axis->j;
    g_4c1b9c.left.i = xy - sine_axis.k;
    g_4c1b9c.forward.j = xy + sine_axis.k;
    g_4c1b9c.left.j = (1.0f - squares.j) * cosine + squares.j;
    real xz = ((1.0f - cosine) * axis->i) * axis->k;
    g_4c1b9c.up.i = xz + sine_axis.j;
    g_4c1b9c.forward.k = xz - sine_axis.j;
    g_4c1b9c.up.k = (1.0f - squares.k) * cosine + squares.k;
    real zy = ((1.0f - cosine) * axis->k) * axis->j;
    g_4c1b9c.up.j = zy - sine_axis.i;
    g_4c1b9c.left.k = zy + sine_axis.i;
    g_4c1b9c.position.x = g_4c1b9c.position.y = g_4c1b9c.position.z = 0.0f;
    set_bump_component(1, D3DTSS_BUMPENVMAT00, *(real const *)(state + 0x68) * g_4c1b9c.forward.i);
    set_bump_component(1, D3DTSS_BUMPENVMAT01, *(real const *)(state + 0x68) * g_4c1b9c.forward.j);
    set_bump_component(1, D3DTSS_BUMPENVMAT10, *(real const *)(state + 0x68) * g_4c1b9c.left.i);
    set_bump_component(1, D3DTSS_BUMPENVMAT11, *(real const *)(state + 0x68) * g_4c1b9c.left.j);
    set_bump_component(2, D3DTSS_BUMPENVMAT00, 0.0f - *(real const *)(state + 0x6c) * g_4c1b9c.forward.i);
    set_bump_component(2, D3DTSS_BUMPENVMAT01, 0.0f - *(real const *)(state + 0x6c) * g_4c1b9c.forward.j);
    set_bump_component(2, D3DTSS_BUMPENVMAT10, 0.0f - *(real const *)(state + 0x6c) * g_4c1b9c.left.i);
    set_bump_component(2, D3DTSS_BUMPENVMAT11, 0.0f - *(real const *)(state + 0x6c) * g_4c1b9c.left.j);
    set_bump_component(3, D3DTSS_BUMPENVMAT00, *(real const *)(state + 0x70) * g_4c1b9c.forward.i);
    set_bump_component(3, D3DTSS_BUMPENVMAT01, *(real const *)(state + 0x70) * g_4c1b9c.forward.j);
    set_bump_component(3, D3DTSS_BUMPENVMAT10, *(real const *)(state + 0x70) * g_4c1b9c.left.i);
    set_bump_component(3, D3DTSS_BUMPENVMAT11, *(real const *)(state + 0x70) * g_4c1b9c.left.j);
}



byte function_016a90();
s_3c9a0_matrix g_4c1b68;

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// @retail 0x3ca90
void function_3ca90(byte const *state)
{
	if (*(real const *)(state + 0x7c) == 0.0f) return;
	real height = *(real const *)(state + 0x84);
	real offset = *(real const *)(state + 0xa8);
	point3f camera = g_485618.position;
	real distance = camera.z - height;
	if (distance < 0.0f) distance = 0.0f - distance;
	if (distance < 0.0001f) distance = 0.0001f;
	/* retail passes the view forward vector itself (eax = 0x4b9dac) */
	function_3c9a0(&g_4c1b68, (vector3f const *)&g_4b9dac, g_4687b0);
	g_4c1b68.position.x = camera.x;
	g_4c1b68.position.y = camera.y;
	g_4c1b68.position.z = height - distance * offset;
	g_4c1b68.scale = distance;
	real aspect = ((real)(short)g_48564e - (real)(short)g_48564a) / ((short)g_48564c - (short)g_485648);
	real tangent = tanf(*(real const *)(state + 0x7c) * 0.5f) * *(real const *)(state + 0x80);
	if (function_016a90())
		aspect *= 1.5f;
	real half_angle = MIN(g_485640 * 0.5f, 0.7806857824325562f);
	real view_tangent = tanf(half_angle) * aspect;
	real width_scale = MAX(view_tangent / tangent, 1.0f);
	if (1.0f < width_scale) width_scale *= 1.13f;
	width_scale *= distance;
	real (*matrix)[4] = g_4c1b38;
	matrix[0][0] = g_4c1b68.forward.i * distance;
	matrix[0][1] = g_4c1b68.left.i * width_scale;
	matrix[0][2] = g_4c1b68.up.i;
	matrix[0][3] = g_4c1b68.position.x;
	matrix[1][0] = g_4c1b68.forward.j * distance;
	matrix[1][1] = g_4c1b68.left.j * width_scale;
	matrix[1][2] = g_4c1b68.up.j;
	matrix[1][3] = g_4c1b68.position.y;
	matrix[2][0] = g_4c1b68.forward.k * distance;
	matrix[2][1] = g_4c1b68.left.k * width_scale;
	matrix[2][2] = g_4c1b68.up.k;
	matrix[2][3] = g_4c1b68.position.z;
	/* the near corners, then the far ones in the same two locals; the sums below read the near corners back */
	real corner_x = tanf(-12.0f * (*(real const *)(state + 0x7c) * 0.04f));
	real tangent2 = tanf(*(real const *)(state + 0x7c) * 0.5f) * *(real const *)(state + 0x80);
	real corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_4c1b08[0].x = corner_x;
	g_4c1b08[0].y = 0.0f - corner_y;
	g_4c1b08[0].z = 0.0f;
	g_4c1b08[1].x = corner_x;
	g_4c1b08[1].y = corner_y;
	g_4c1b08[1].z = 0.0f;
	corner_x = *(real const *)(state + 0x88);
	corner_y = sqrtf(corner_x * corner_x + 1.0f) * tangent2;
	g_4c1b08[2].x = corner_x;
	g_4c1b08[2].y = corner_y;
	g_4c1b08[2].z = 0.0f;
	g_4c1b08[3].x = corner_x;
	g_4c1b08[3].y = 0.0f - corner_y;
	g_4c1b08[3].z = 0.0f;
	/* each matrix row across the four corners; retail adds the far corners' y and z terms of the middle row first */
	point3f corners[4];
	corners[0].x = g_4c1b38[0][0] * g_4c1b08[0].x + g_4c1b38[0][1] * g_4c1b08[0].y + g_4c1b38[0][2] * g_4c1b08[0].z + g_4c1b38[0][3];
	corners[1].x = g_4c1b38[0][0] * g_4c1b08[1].x + g_4c1b38[0][1] * g_4c1b08[1].y + g_4c1b38[0][2] * g_4c1b08[1].z + g_4c1b38[0][3];
	corners[2].x = g_4c1b38[0][0] * g_4c1b08[2].x + g_4c1b38[0][1] * g_4c1b08[2].y + g_4c1b38[0][2] * g_4c1b08[2].z + g_4c1b38[0][3];
	corners[3].x = g_4c1b38[0][0] * g_4c1b08[3].x + g_4c1b38[0][1] * g_4c1b08[3].y + g_4c1b38[0][2] * g_4c1b08[3].z + g_4c1b38[0][3];
	corners[0].y = g_4c1b38[1][0] * g_4c1b08[0].x + g_4c1b38[1][1] * g_4c1b08[0].y + g_4c1b38[1][2] * g_4c1b08[0].z + g_4c1b38[1][3];
	corners[1].y = g_4c1b38[1][0] * g_4c1b08[1].x + g_4c1b38[1][1] * g_4c1b08[1].y + g_4c1b38[1][2] * g_4c1b08[1].z + g_4c1b38[1][3];
	corners[2].y = g_4c1b38[1][0] * g_4c1b08[2].x + (g_4c1b38[1][1] * g_4c1b08[2].y + g_4c1b38[1][2] * g_4c1b08[2].z) + g_4c1b38[1][3];
	corners[3].y = g_4c1b38[1][0] * g_4c1b08[3].x + (g_4c1b38[1][1] * g_4c1b08[3].y + g_4c1b38[1][2] * g_4c1b08[3].z) + g_4c1b38[1][3];
	corners[0].z = g_4c1b38[2][0] * g_4c1b08[0].x + g_4c1b38[2][1] * g_4c1b08[0].y + g_4c1b38[2][2] * g_4c1b08[0].z + g_4c1b38[2][3];
	corners[1].z = g_4c1b38[2][0] * g_4c1b08[1].x + g_4c1b38[2][1] * g_4c1b08[1].y + g_4c1b38[2][2] * g_4c1b08[1].z + g_4c1b38[2][3];
	corners[2].z = g_4c1b38[2][0] * g_4c1b08[2].x + g_4c1b38[2][1] * g_4c1b08[2].y + g_4c1b38[2][2] * g_4c1b08[2].z + g_4c1b38[2][3];
	corners[3].z = g_4c1b38[2][0] * g_4c1b08[3].x + g_4c1b38[2][1] * g_4c1b08[3].y + g_4c1b38[2][2] * g_4c1b08[3].z + g_4c1b38[2][3];
	memcpy(g_4c1b08, corners, sizeof(corners));
}


void *function_44940(short index, bool instance);
long function_1cb20(long mode, dword index, long tag);
extern byte *g_485a80;
extern byte g_485a75, g_485a76;

struct s_render_part_context
{
    long material;
    point3f position;
    real radius;
    byte active;
    byte unknown15[3];
    real values[4];
    real priority;
};
extern real g_4670e4;
long function_40de0(long index, bool first, bool second);

// Queues one visible part for drawing: its material passes through 0x40e30 and, for a sorted material, a depth record.
// @retail 0x41040
void function_41040(long index, long part_index, long group, byte weight,
    s_render_part_context const *context, long material_override, bool force,
    dword and_mask, dword or_mask)
{
    s_44940_entry const *entry = &g_4ba138[(short)index];
    byte const *geometry = visible_entry_geometry((short)index);
    byte const *part = *(byte **)(geometry + 4) + part_index * 0x48;
    dword handle = (((dword)weight << 16) | index) << 8 | part_index;
    real priority = weight * context->priority * g_4670e4 * 4.0f;
    long kind = *(word const *)part;
    if (kind == 0 || kind == 5 || context->material == NONE) return;
    long material = material_override;
    if (material == NONE) material = context->material;
    byte const *definition = record_definition(material);
    long pass;
    function_1bf50(record_definition_level(definition), material, priority, &pass);
    byte const *groups = record_format_groups(material);
    dword flags = record_pass_flags(groups, pass);
    if (material_override != NONE)
    {
        groups = record_format_groups(context->material);
        dword source_flags = record_pass_flags(groups, pass);
        groups = record_format_groups(material_override);
        if ((source_flags & 0x8080) && !(source_flags & 0xa) &&
            (*(dword const *)(*(byte **)(groups + 4) + 2) & 0x200000)) return;
    }
    if ((flags & 0xffff7fff) || force)
    {
        bool first = (entry->unknown00 & 2) != 0;
        bool second = (entry->unknown00 & 4) && group != 3;
        if (first && second && group != 0)
            function_40e30(2, material, priority, record_definition_level(definition), *(word const *)part,
                and_mask, or_mask, (t_record_fill)function_4cbf0, (dword)function_4d0b0, (void *)handle);
        function_40e30((short)function_40de0(group, first, second), material, priority,
            record_definition_level(definition), *(word const *)part, and_mask, or_mask,
            (t_record_fill)function_4cbf0, (dword)function_4d0b0, (void *)handle);
    }
    if ((flags & 0x8000) && !force && group == 0)
    {
        s_41490_record *record = (s_41490_record *)function_1e2d0();
        if (record)
        {
            vector3f delta;
            vector3d_from_points3d(&g_485618.position, &context->position, &delta);
            record->tag = material;
            record->context = (void *)handle;
            record->type = record_definition_sort_type(definition);
            record->flags = 0;
            record->callback = function_41020;
            real depth = dot3f(&delta, &g_485618.forward);
            record->depth = (0.0f - depth) - context->radius;
            record->position = context->position;
            record->active = context->active;
            if (record->active) memcpy((byte *)record + 0x10, context->values, sizeof(context->values));
        }
    }
}

// score 305 (was 352). M3 lane GA r29 reached 81 (1200/1204 B, +0x1b; all matched peers in the file incl. 0x4dfa0,
// 0x4de20 and 0x4e0d0 still MATCH, full check 0 lost): the shared `+ mode * 0x132` moved into a 5-argument
// `record_material(tag, pass, stage, entry, dword mode)` (0x4dfa0 passes 0, 0x4de20 index, 0x4cbf0 out->unknown04), the
// `material` and `instance` locals dropped, and `out->value10` read back for the 0x1cb20 and 0x4cbb0 arguments. Not kept
// at review: the gain rests on dropping the two named locals and reading the stored fields back in their place, which is
// kept only with a byte match; the 5-argument helper alone (with `(byte)mode` and both locals) 305, with
// `out->unknown04` and both locals 370 (machine 3 review trials). Still differs in the 81 form: `+0x1b` `add esi` vs
// retail's `mov [esi+g_4ba138]; lea esi` (4 B, from retail inlining 0x449e0), `out->value0c` load order (`tag` before
// `flags`), the 2-block primitive switch order (`0x11` before `0x10`), and `test eax, eax` vs `test al, al` on 0x4cbb0.
// M3 lane GA r29 (42 fast trials across 3 batches, all 10 peers MATCH; plain confirmed 81): `record_material` 5-arg
// with both locals dropped 81 (pre-computed `offset = mode * 0x132` breaks 0x4de20 at 51); factoring a 4-caller
// `material_block_ready` helper gave 80 (68 without `!= false`, 102 with `if (ready) result = true`) but shifted two
// unrelated LTCG functions (0x1c4590/0x24cf66) so dropped; with an inner `s_44940_entry *entry = &g_4ba138[index]`
// block (held as a patch) 20 at exact 1204/1204 B, +0x244; existing `visible_entry_geometry(index)` with
// `(bool)((byte)(...)&1)` / `!=0` / `(bool)` 182 (with `(byte)mode` arg 304, without 5-arg helper 335). Tried on the 20
// lead (all 20 unless noted): primitive switch default top/mid/top+sep45/goto/inline return helpers/signed char/sep
// cases/4-5 first dup 20, no-dup 66 (1184 B), no default 104 (1216 B); `out->value0c` signed/unsigned, `0x3fe00u`,
// tag-first, bitfield structs, `(tag<<11)&0x7fff800u`, sub-locals/renamed locals 20, `+` 22, `^` 22, two stores 310;
// 1-3 phase locals 20.
// Earlier (305, was 352): logic matches retail block by block (no behaviour difference found); what still differs is register
// allocation: retail keeps tag in ebp and stage in edi and leaves pass in its stack slot, ours puts pass in ebp and tag in
// edi, so the 0x15d70 call setup, the case 18 pass*10 and the record_material reads differ; retail also loads the source
// fields as [esi+g_4ba138] and takes the address afterwards (lea), and reloads out->value10 for the 0x4cbb0 call.
// Tried: volatile result/tag (352), (void)&param (no effect), direct g_4ba138[index] field reads (412), pass/tag address
// tricks (none), statement-order permutations of result/out/key/index (305-360), key as long (341), group as switch or
// if-chain (switch gives sub/dec instead of test/cmp; the nested != 1 form gives retail's cmp), selection as byte with one
// movsx (closer to retail, score 340-361 only because the size changes: 1196 vs 1204 bytes).
// M3 lane 15 r147 (fast screen, 305): retail splits the tag parameter: its early uses (the 0x15d70 call, the case 18
// and 19 definition reads) come from ebp, the override in cases 18/19 is stored to the parameter's own slot and the
// material lookup reads it back from there; stage is in edi only up to the switch, pass stays in its slot. Ours keeps
// one tag web in edi to the material lookup, pass in ebp, stage in memory. Forms: the source fields for the 0x15d70
// call read as g_4ba138[index] with the pointer formed after the call 376 (1248 B, the pointer is never formed); the
// override in a separate `material_tag` local initialised from tag 316 (1204 B, retail's length: pass now stays in its
// slot as retail, but tag takes edi and stage ebp, and the copy is stored to tag's slot); (void)& on tag/pass/stage
// 305 (same code), with the separate local 316; the 0x4cbb0 call reading out->value10 as retail does 305 (same code:
// the stored value is forwarded); the selection switch's default listed with cases 1-3 365 (1164 B). Retail's primitive
// switch shares one block for cases 1-3 and the default (same register), and tests the 0x4cbb0 result as a byte.
// M3 lane GA r15 (34 fast trials with 8 peers MATCH; control 305 at 1196/1204 B, aligned 181, masked 80; body unchanged).
// `(byte)function_4cbb0(...) != 0` gives retail's `test al, al` (304, -1 under bar); dropping the `material` local and
// reading `out->value10` for 0x1cb20/0x4cbb0 puts `tag` in EBP (+0x1b), reproduces retail's 2-block primitive switch and
// its `out->value10` reload after 0x1cb20 (334, with `case 4/5` first 320, with 449e0-shape inline geometry helper 329 at
// +0x31 matching lines 8-22 verbatim incl. `lea esi, [esi+0x4ba138]`, with `material_tag` 340/351); existing
// visible_entry_geometry(index) 332 (1208 B), with material_tag 357 (aligned 140, masked 69); 449e0-shape helper alone
// 308 (1204 B); `(byte)mode * 0x132` first 305; value0c order swap 305; out late/in if 305; pass=0 after object 304;
// shared override ptr/ref helpers 305; primitive init-before 356, signed char/long 305; result in else 364; stage/tag
// locals 305/328; g_4ba138[index] in 15d70 args 376; out->value08 in 4cbb0 304/334. Left: splitting `tag` at switch
// without an extra stack slot so stage takes EDI and pass stays on stack.
// M3 lane GB r23, NOT kept at review (305 -> 96 needs the one-use `material_offset` local and the `(byte)` cast on
// 0x4cbb0's long result, both match-only; the allowed parts alone, `out->value10` reads and no `instance` local, give 340):
// naming `dword material_offset = (byte)mode * 0x132;` ahead of `record_material`, dropping the
// `material` local to read `*(long *)((byte *)out->value10 + 0x100)` for 0x1cb20/0x4cbb0 (as siblings 0x4dfa0/0x4de20
// do), testing `(byte)function_4cbb0(...) != 0`, and dropping the `bool instance` local in favour of
// `(bool)((source->unknown00 >> 12) & 1)` at both uses frees `ebx`/`edi` after `switch (stage)`, recovering retail's
// exact register split (`ebp=tag->out`, `edi=stage->material`, `ebx=mode->g_4e3b44`, `pass` in `[esp+0x24]`), retail's
// `mov byte [esp+0x34], al; push eax` CSE across 0x44940, the 2-block primitive switch, the `out->value10` reload after
// 0x1cb20, and `test al, al; setne al` (305 -> 96, 1200/1204 B, al 205 -> 41, mk 112 -> 36, all 10 peers MATCH).
// Still differs: `+0x1b` `add esi` vs retail `mov [esi+g_4ba138]; lea esi` (4 B, from retail inlining 0x449e0),
// `imul edi, 0x132` scheduled before `record_format_groups` finishes instead of after, `out->value0c` operand order
// (`source->tag` before `source->flags`), and the 2-block primitive switch order (`0x11` before `0x10`).
// M3 GB r23 (77 real + 1 diag fast trials across 7 batches; plain confirmed 305 -> 96, 1200/1204 B, +0x1b, all 10 peers
// MATCH and 0x41040 unchanged at 189):
// Match-pursuit lead (not kept without a byte match: one-use `dword material_index = out->unknown04` + local `entry`
// lookup for inlined 0x449e0): reaches 20 at exact 1204/1204 B, `+0x244` (`al=12, mk=8`, matching 580+ bytes verbatim
// and leaving ONLY `out->value0c` load order and the 2-block primitive switch order); `material_offset` + `entry` block
// reaches 38 (with `bool instance` after 44940) or 140 (without `(bool)` CSE); `out->unknown04` index without `entry`
// block reaches 80 (1200 B). Also tried on the 20/96 base (all stayed 20 or worse): primitive switch case orders
// (default top/middle/sep breaks/54-321/signed char/inline return helper/1cb20 in cases/init-before-switch/long primitive)
// 20-359; `out->value0c` spellings (`(flags & 0x3fe00)>>9`, `* 2048`, `% 512`, `(word)tag`, bitfield view, temp locals,
// zero-or-or, inline pack helper, byte-offset ptrs, `if/else if`) 20-202; `visible_entry_geometry(index)` 182; `union`
// 4cbb0 215 (1180 B, `sub esp, 0xc`); `out->unknown04` inline 344; `bool instance` kept 182-207; `tag`/`pass` overrides
// (`material_tag`, `original_tag`, `&tag` diag, shared 18/19, `(void)&`, `key` long, case reorder) 305-390.
// M3 lane 16 r199 (H2M_FAST with 0x449e0, 0x44940, 0x402b0 and 0x44ac0; control 305). The geometry through the
// existing 0x449e0 itself (`function_449e0(index, instance, false)`): 402 at 1096 B while that lookup is declared
// noinline in its own file; with that declaration plain, 308 at retail's 1204 B (the lookup is expanded here as in
// retail, 0x402b0 keeps its call and still matches) but matched 0x44ac0 expands it too (282) and so does 0x3fdf0,
// whatever file or inline level they are built in and with 0x44ac0's guards nested like 0x402b0's: the expansion is
// decided per call site. On that form the 20 lead above holds without its local copy of the lookup's body (the index
// read from `out->unknown04` ahead of record_material, no `material` local, `(byte)` on 0x4cbb0's result, the
// instance bit written at both calls): 20 at 1204 B, first difference +0x244, the same two spots. The key's operand
// order: in the last reassociation pass the tag load ranks as a pointer read at level 2 and the `flags >> 9` leaf at
// level 0, so the tag part sorts first; retail needs the flags leaf at 2 or more. That level follows what is computed
// just ahead of the group test (a tag test there 2, a product of stage 4, a read through `out` 6, another entry field
// 0); unused locals, a second entry pointer and an inline helper for the group block do not move it. The primitive
// switch: with three distinct arms the default arm is always laid out last, so an equal default keeps its place and
// the +0x11 arm comes first; six separate arms as in matched 0x1caa0 20, the mode word read first 66, a long
// selection 55. In 0x1caa0 itself retail's order holds only in its exact form (grouped labels 31, the switch nested
// 52, a branch ahead of it 53, the mode word read after it 50, a second use of the index 74).
// M3 lane GA r38 (48 untried fast trials across 3 batches, control 305, 8/8 matched peers MATCH, 0x41040 189; body
// unchanged): clean trials on HEAD: dropping `bool instance` 335, dropping `material` 334, dropping both 340 (with
// `(byte)4cbb0` 340, direct `out->unknown04 * 0x132` 350, `union` 4cbb0 349, `switch` group 345), `if (4cbb0)` 319,
// zero-first group 304, hoisting `material_index = out->unknown04` to `if (mode != NONE)` top 246 (one-use copy).
// Match-pursuit lead on the 20 form (not kept without a byte match): testing `(signed char)out->unknown04 != NONE`
// (or `out->unknown04 != 0xff` / `(long)(signed char)`) fixes both `out->value0c` blocks verbatim and drops 20 -> 9 at
// exact 1204/1204 B (+0x21f), leaving only `cmp bl, 0xff` vs `cmp ebx, -1` (1 pt) and the 2-block primitive switch
// order (+0x11 before +0x10, 8 pts). On the 9/20 form: `mode != NONE && out->unknown04 != NONE` (either order) 221/222,
// `out->unknown04 = (byte)mode` inside if/else 242, late `out` decl 20, `> 1` group test 21, `flags` local 215,
// `switch`/zero-first/`value0c`-after/before group 58/67/359/225, `material_index` hoisted to top of `if` 316 (also
// fixes `value0c` but spills `material_index`), primitive switch `case 4,5` first (6 arms or grouped), `default` in
// middle, `long primitive` 6 arms, inline sel/shader helpers all stay 9/20 (`1,2,3,default` grouped 55, `if 4||5` 65,
// pre-init + break 80, no default 104, `1cb20` in cases 363).
// M3 lane 1 r181 (fast screen with the file's matched functions and 0x449e0/0x44940/0x402b0/0x44ac0/0x4cbb0/0x15d70, all
// MATCH; body unchanged). The allocator gives source ESI, material EDI (its range comes after tag's), mode EBX, the
// record pointer EBP, tag the left-over EDI and pass EBP, and stage no register at all; retail's tag EBP, stage EDI and
// pass in memory came only with the two locals dropped (match-only). Tried: case 16's enabled flag inside its arm 305
// and its flags read at each use 305 (same code), a long index 308, a const source pointer 305, the stage cases in
// ascending order 321 (1192 B).
// M3 lane 6 r258 (fast screen with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0 and 0x40f60, all MATCH;
// control 305). GA r38's match-only lead (the local lookup block, `material_index` from out->unknown04, `(byte)` on
// 0x4cbb0's result, the test `(signed char)out->unknown04 != NONE`) re-measured 9 at 1204 B. Reading: retail's jump table
// sends 1, 2, 3 and the default to its first arm (+0x10, placed right after the dispatch) and 4, 5 to the second, which
// falls into the join; in this build the +0x11 arm always comes first and the +0x10 arm falls into the join, and matched-
// shape 0x1caa0 (22 here) shows the same reversal. On the 9 form: the default grouped with cases 1-3 55 (1184 B: the cases
// are dropped for a range test), the default label first in that group 55, the default between the two arms 9, the default
// reading `*(byte *)(section + 0x10)` 9, a `(signed char)` cast in the default 9, six separate arms 9 (same order each);
// a range guard `primitive < 1 || primitive > 5` ahead of a default-free switch 136 (1240 B), the guard written the other
// way round with an else 136, the guarded switch with `default: __assume(0)` 89 (1192 B: both range tests stay).
// Diagnostic on a scratch copy of 0x1caa0's file (that function unchanged): the index initialised from +0x10 with no
// default, the default arm first, the 1-3 arms last: the +0x11 arm is laid out first in every case, so the order does
// not follow the arms' text; retail's layout reads as identical arms merged late, the first copy kept.
// M3 lane 1 r185 (h2m fast with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0, 0x40f60 and 0x41020, all
// MATCH; control 305). The seventh parameter typed `s_sort_record *out` as the peers declare it (no renaming local; the
// declaration and the 0x41020 call cast to match) 305 (same code); the shader value typed word 305 (same code); the
// availability read through the peers' long/bool overlay 336 (1188 B); the geometry lookup reading g_4e0348 at each use in
// place of the structure local 308 at retail's 1204 B (aligned rows 135 -> 121, the register split unchanged); the
// one-use sections local dropped 305 (same code).
// M3 lane 4 r278 (fast screen with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0, 0x40f60 and 0x41020,
// all MATCH; control 305). Lead (under the bar): 0x4cbb0 returns 0 or 1 through `mov eax, 1` / `xor eax, eax`, the code
// of a bool function returning one logical expression; typed `bool` and written as one `&&` expression (the tag table
// read at each use) it still matches, as do the three peers that read its result through the long/bool overlay; this
// function then gives retail's `test al, al` with `!= 0`, 304 (assigned without `!= 0` 336, 1188 B). The bool type with
// `if`/`return` arms 6 on 0x4cbb0 (57 B, a separate `xor al, al` exit); with one result variable 20 (the peers off).
// Tried: the stage-5 result without its bool cast 305 (same code); the primitive switch on the field without its local
// 305 (same code); `pass = 0` ahead of the tag override in both cases 305 (same code); the key declared after the
// source pointer 360 (1192 B). On the separate material tag local (316 at 1204 B, re-measured; the allocator ranks tag
// 135 against stage 36, so tag takes EDI where retail has stage in EDI and tag in EBP): the local also feeding the
// format group lookup 316; initialised at the top 340; a separate material pass local as well 312 (1208 B). The
// instance bit as `(unknown00 & 0x1000) != 0` 305 (same code).
// M3 lane 13 r175 (H2M_FAST with the record's users 0x4dfa0 0x4de20 0x4e0d0 0x41020 0x40f60 and 0x1caa0; control
// 305): a byte match, HELD at review. Built on the earlier 9 form: the primitive switch only sets a flag and
// `first ? section[0x10] : section[0x11]` follows it (switch arms are laid out by case value with the default last,
// so arms that load the byte themselves cannot give retail's order), and s_sort_record's unknown04 declared
// `byte unknown04 : 8`. That full-width bitfield emits no code; it only keeps the mask operators alive until the
// byte store forms, which gives retail's key operand order. A declaration chosen only to steer the compiler is not
// kept, and without it the form is 9 (its other parts are match-only), so the body stays as main's. The flag-then-
// choice form is also the likely route for the contributor function 0x1caa0 (22, the same reversed switch arms).
// w6c r1330 (fast, control 305 at 1196/1204 B; 0x1caa0 0x4cbb0 0x44940 0x449e0 0x4dfa0 0x4de20 0x4e0d0 0x15d70 0x40f60
// 0x41020 all MATCH). Every recorded form below 305 is marked above (9/20 match-only and HELD, 55 is that 9 form with
// the default grouped, 81/96 not kept, 246 a one-use copy), so no plain recorded form exists to adopt. Own plain trials
// on this body: early `if (mode == NONE) return false;` 362; primitive if/else `4 || 5` 366 (1164 B); `case 4,5` first
// with `1,2,3,default` grouped 365 (1164 B); matched 0x1caa0's flag-then-choice (`bool primary` set in the switch, then
// `primary ? section[0x10] : section[0x11]`, also with `signed char` casts) 341 at 1188 B: it does give retail's arm
// order at 0x4cfe9/0x4cff2 (+0x10 first, `jmp 0x4cff9`, +0x11 falls into the join), but `out->value10` is then
// forwarded instead of reloaded after 0x1cb20 (retail 0x4d00c) and the later rows shift; `pass = 0` after the object
// load in cases 18 and 19 305 (same code). Score mass (rough counts of differing aligned rows, align.py): prologue
// tag/stage/pass registers plus our `add esi` against retail's `mov edx, [esi + 0x4ba138]` (0x4cc0b) and `lea esi`
// (0x4cc17) ~12, case 18 `pass * 10` ~8, geometry lookup load order (retail 0x4cec1-0x4cf12) ~20, key/imul scheduling
// (0x4cf16-0x4cfd4) ~25, primitive switch arm order ~8, and the 8 B size gap after the code. Nothing plain moved it.
// M3 lane 8 r297 (fast screen with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0, 0x40f60 and 0x41020,
// all MATCH; control 305, aligned rows 135). The zero of case 19's `> 0.0f` test is a memory operand in both builds
// (retail reads 0x45dbd8 there), so that row is not a difference. Tried on this body: the key typed `word` 305 (same
// code); the key typed `byte` from `(byte)handle` 374 (1180 B); the group type in a `dword` local for its two tests 305
// (same code); the instance flag declared at the top of the `mode != NONE` block 305 (same code); the primitive word
// read ahead of record_material 327 (aligned 134). Body unchanged.
// M3 lane 4 r323 (fast screen with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0, 0x40f60, 0x41020,
// 0x1caa0 and 0x44ac0, all MATCH unless noted; control 305 at 1196 B, masked aligned rows 82). Candidate ledger on this
// body: the record pointer (58) is coloured ahead of tag (53) and takes EBP for the range after the stage switch; tag's
// single range then has only EDI left and holds it up to the material lookup, pass gets the free start of EBP, and
// stage, cut by the record's pick, is left with a piece that crosses 50 blocks unreferenced (weighted cost below zero)
// and gets no register. Retail's shape (tag in EBP and stage in EDI up to the switch, both read from their homes
// afterwards) needs tag's early references as a range that ends ahead of the record's and is coloured after it. Tried:
// the mode byte in a two-use `byte` local (the stored field and the material product) 305 (same code); that with the
// instance bit written at both uses 335 (1192 B); that with 0x4cbb0's argument read from out->value10 305 (same code);
// that with the instance bit at both uses and out->value10 read at both calls (no material local) 340 (1188 B).
// BLOCKED-BY 0x449e0: diagnostic with that lookup's noinline declarations made plain in its four files (matched
// 0x44ac0 then expands it, 282): the geometry through function_449e0(index, instance, false) 308 at 1204 B (a
// re-measure); with the instance bit written at both calls, as the lookup's other callers write it, and out->value10
// read at both calls 334 (1192 B); that with the two-use byte local 334 (same code). Body unchanged.
// M3 lane 1 r229 (H2M_FAST with 0x4dfa0, 0x4de20, 0x4e0d0, 0x15d70, 0x44940, 0x449e0, 0x4cbb0, 0x40f60, 0x41020,
// 0x1caa0 and 0x44ac0, all MATCH; control 305 at 1196 B). Retail stores the case 18/19 tag override into the tag's
// stack home and keeps the incoming tag in EBP only through the switch; ours holds the override in EDI. On main: the
// `out` local declared at its first use after the switch 305; case 16's enabled flag computed ahead of the switch 363
// (1212 B); the key a `long` 356 (1192 B); the index a `long` 308; the geometry test as `source->tag == NONE` with the
// arms swapped 309 at retail's 1204 B. Body unchanged.
// @retail 0x4cbf0
bool __stdcall function_4cbf0(long tag, long context, long pass, long stage,
    long entry_index, long handle, void *record)
{
    bool result = false;
    s_sort_record *out = (s_sort_record *)record;
    short key = handle & 0xff;
    short index = (short)(handle >> 8);
    s_44940_entry *source = &g_4ba138[index];
    long mode = function_15d70(tag, stage, pass, source->tag != NONE,
        (bool)((source->unknown00 >> 10) & 1));
    switch (stage)
    {
    case 3:
        switch (source->unknown00 >> 29)
        {
        case 0: mode = 0; break;
        case 1: mode = 1; break;
        case 2: mode = 2; break;
        case 3: mode = 3; break;
        case 4: mode = 4; break;
        default: mode = 3; break;
        }
        break;
    case 18:
    {
        byte *definition = g_4e3b44[tag & 0xffff].bytes;
        if (!(definition[0x16] & 4))
        {
            byte *groups = record_format_groups(tag);
            byte *pass_entry = *(byte **)(groups + 4) + pass * 10;
            tag = *(long *)(g_485a80 + 0xd0);
            pass = 0;
            byte *object = *(byte **)source->unknown10;
            if (object)
            {
                if (!(*(dword *)(pass_entry + 2) & 0x8000)) mode = object[0x76] >= 0xff;
                else mode = 2;
            }
        }
        break;
    }
    case 19:
    {
        byte *definition = g_4e3b44[tag & 0xffff].bytes;
        if (!(definition[0x16] & 4))
        {
            tag = *(long *)(g_485a80 + 0xd0);
            pass = 0;
            byte *object = *(byte **)source->unknown10;
            if (object && g_4b9f5c != NONE && !g_4b9f88 &&
                (g_4b9f78 > g_4b9f7c ? g_4b9f78 : g_4b9f7c) > 0.0f && object[0x76] < 0xff)
                mode = 0;
        }
        break;
    }
    case 16:
    {
        bool enabled = g_4ba004 && !g_485a75 && !g_485a76;
        dword bits = source->unknown00;
        if (bits & 0x80)
        {
            if (bits & 0x100) mode = enabled ? NONE : 1;
            else mode = enabled ? 2 : 0;
        }
        else
            mode = NONE;
        break;
    }
    }
    out->unknown04 = (byte)mode;
    if (mode != NONE)
    {
        if (source->flags >> 29)
        {
            if (source->flags >> 29 != 1)
            {
                out->group = 2;
                out->value0c = ((source->flags >> 9) & 0x1ff) | ((source->tag & 0xffff) << 11);
            }
            else
            {
                out->group = 1;
                out->value0c = ((source->flags >> 9) & 0x1ff) | ((source->tag & 0xffff) << 11);
            }
        }
        else
            out->group = 1;
        bool instance = (bool)((source->unknown00 >> 12) & 1);
        byte *section = (byte *)function_44940(index, instance);
        byte *geometry;
        if (source->tag != NONE)
        {
            byte *definition = g_4e3b44[source->tag & 0xffff].bytes;
            byte *sections = *(byte **)(definition + 0x28);
            geometry = *(byte **)(sections + ((source->flags >> 9) & 0x1ff) * 0x5c + 0x34);
        }
        else
        {
            byte *structure = (byte *)g_4e0348;
            if (!instance)
                geometry = *(byte **)(*(byte **)(structure + 0xa0) + ((source->flags >> 9) & 0x1ff) * 0xb0 + 0x50);
            else
            {
                short definition_index = *(short *)(*(byte **)(structure + 0x144) +
                    ((source->flags >> 18) & 0x7ff) * 0x58 + 0x34);
                geometry = *(byte **)(*(byte **)(structure + 0x13c) + definition_index * 0xc8 + 0x50);
            }
        }
        byte *geometry_entry = *(byte **)(geometry + 4) + (short)key * 72;
        byte *material = record_material(tag, pass, stage, entry_index) + (byte)mode * 0x132;
        out->value10 = (dword)material;
        word primitive = *(word *)geometry_entry;
        byte selection;
        switch (primitive)
        {
        case 1:
        case 2:
        case 3:
            selection = section[0x10];
            break;
        case 4:
        case 5:
            selection = section[0x11];
            break;
        default:
            selection = section[0x10];
            break;
        }
        long shader = function_1cb20(*(word *)(section + 0x14), (signed char)selection, *(long *)(material + 0x100));
        out->value08 = (word)shader;
        out->unknown14 = *(dword *)source->unknown10;
        result = function_4cbb0(*(long *)(material + 0x100), (word)shader) != 0;
        if (stage == 5)
            result = (bool)((source->unknown00 >> 13) & 1);
    }
    return result;
}

#if 0 // Activation changes matched rendering helpers.
struct s_projection_copy_3bd00
{
    transform4x3f transform;
    transform4x3f inverse;
    byte unknown68[0xc0 - 0x68];
};
void function_14ac0(void);
void function_12fa0(bool scaled, byte const *camera, real const *projection, long mode);
void function_3ede0(void);

// Retail 0x3bd00
bool __stdcall function_3bd00(real height, dword color)
{
    long target = g_4858b8;
    g_4670bc = true;
    function_16b10((s_render_reset_state *)g_485b48);
    __declspec(align(8)) s_projection_copy_3bd00 saved_projection = *(s_projection_copy_3bd00 const *)g_48568c;
    __declspec(align(8)) s_projection_copy_3bd00 projection = saved_projection;
    s_frame_camera saved_camera = g_485618;
    s_frame_camera camera = saved_camera;
    g_4858b8 = 21;
    function_14bc0(21, 0, false);
    if (g_485607 && !g_4858b8) function_14ac0();
    D3DDevice_Clear(0, 0, 0xf0, color, 1.0f, 0);
    projection.transform.up.i = 0.0f - projection.transform.up.i;
    projection.transform.up.j = 0.0f - projection.transform.up.j;
    projection.transform.up.k = 0.0f - projection.transform.up.k;
    projection.transform.position.z = height * 2.0f - projection.transform.position.z;
    camera.field_30 = 0;
    camera.field_32 = 0;
    camera.field_34 = 256;
    camera.field_36 = 512;
    function_141590(&projection.transform, &projection.inverse);
    function_12fa0(false, (byte const *)&camera, (real *)&projection, 21);
    function_3ede0();
    function_14bc0((short)target, 0, true);
    g_485618 = saved_camera;
    memcpy(g_48568c, &saved_projection, sizeof(saved_projection));
    g_4858b8 = target;
    function_12fa0(false, (byte const *)&saved_camera, (real *)&saved_projection, target);
    return true;
}
#endif


// Disabled: passing the shared source-list address violates the shared-global rule.
#if 0
// Retail 0x40e30
void function_40e30(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context)
{
    if (group != NONE && function_1bf50(level, tag, distance, &level))
        function_3b9d0(&g_4c1a48[group], tag, level, and_mask, or_mask, fill, value, context, 0);
}
#endif



// Disabled: retail passes shared render-table and reset-state addresses; their canonical declarations remain split.
#if 0
struct s_render_transform_record;
struct s_primitive_definition;
struct s_primitive_header;
struct s_24490_definition;
struct s_1c8c0_stream;
void function_1c0d0(long tag, long stage);
void function_4d830(s_render_transform_record const *record);
void function_4d7c0(dword const *record, word const *kind);
void function_24040(long key, long slot, s_24490_definition *definition);
void *function_24490(long key, s_24490_definition *definition, long entry);
s_primitive_header *function_4dc60(s_primitive_definition *, long, bool, long);
void function_15c90(long stage, long index, long element);
bool function_1caa0(long, byte const *, word const *, byte const *,
    s_1c8c0_stream const *, s_1c8c0_stream const *, s_1c8c0_stream const *);
void function_4d9c0(byte const *, long, byte, short, long, long, long, long);
void __stdcall function_4d640(short, long, bool);
void function_4d720(short, long, bool);

// Retail 0x4d0b0
void __stdcall function_4d0b0(long tag, long first, long second, long mode,
    long packed, long fourth, void *record_address)
{
    byte *definition = g_4e3b44[tag & 0xffff].bytes;
    long part_index = packed & 0xff;
    short index = (short)(packed >> 8);
    byte value = (byte)(packed >> 24);
    *(long *)(g_485b48 + 8) = tag;
    if ((mode == 18 || mode == 19) && !(definition[0x16] & 4))
    {
        tag = *(long *)(g_485a80 + 0xd0);
        second = 0;
    }
    bool compound = (definition[0x16] & 1) != 0;
    s_44940_entry *entry = &g_4ba138[index];
    if ((entry->unknown00 & 0x4000) && mode == 16) return;
    long section = (entry->flags >> 9) & 0x1ff;
    long primitive = (entry->flags >> 18) & 0x7ff;
    byte *geometry;
    if (entry->tag != NONE)
        geometry = *(byte **)(*(byte **)(g_4e3b44[entry->tag & 0xffff].bytes + 0x28) + section * 0x5c + 0x34);
    else if (!(entry->unknown00 & 0x1000))
        geometry = *(byte **)(*(byte **)((byte *)g_4e0348 + 0xa0) + section * 0xb0 + 0x50);
    else
    {
        short cluster = *(short *)(*(byte **)((byte *)g_4e0348 + 0x144) + primitive * 0x58 + 0x34);
        geometry = *(byte **)(*(byte **)((byte *)g_4e0348 + 0x13c) + cluster * 0xc8 + 0x50);
    }
    byte *part = *(byte **)(geometry + 4) + part_index * 0x48;
    function_1c0d0(tag, mode);
    function_4d830((s_render_transform_record *)entry);
    function_4d7c0((dword *)entry, (word *)part);
    byte const *selection = (byte const *)function_44940(index, (entry->unknown00 & 0x1000) != 0);
    void *extra = 0, *stream = 0, *mask = 0;
    if (mode == 5 && entry->tag != NONE && !compound)
    {
        byte *model = g_4e3b44[entry->tag & 0xffff].bytes;
        if (*(long *)(model + 0x74) > 0)
        {
            s_24490_definition *resource = *(s_24490_definition **)(model + 0x78);
            long key = **(long **)entry->unknown10;
            function_24040(key, entry->flags & 15, resource);
            extra = function_24490(key, resource, section);
        }
    }
    bool setup = false;
    if (mode == 3 && (entry->unknown00 >> 29) != 3 && !compound)
    {
        long bitmap = NONE;
        long texture = NONE;
        byte *data = *(byte **)((byte *)g_4e0344 + 0x84);
        if (primitive != 0x7ff)
        {
            if (entry->tag != NONE)
            {
                if ((entry->unknown00 >> 29) != 2)
                {
                    byte *group = *(byte **)(data + 0x64) + primitive * 12;
                    byte *buffer = *(byte **)(data + 0x44) + *(word *)(group + 2) * 0x38;
                    long size = ((word *)*(byte **)(group + 8))[section] * 4;
                    if (buffer[0] & 1)
                    {
                        mask = *(void **)(*(byte **)(buffer + 0x34) + 4);
                        ((long *)mask)[1] = size;
                        ((long *)mask)[2] = size;
                    }
                    stream = function_4dc60((s_primitive_definition *)data, primitive, false, section);
                }
            }
            else
            {
                byte *group = *(byte **)(data + 0x54) + primitive * 12;
                byte *buffer = *(byte **)(data + 0x44) + *(word *)(group + 2) * 0x38;
                long size = **(word **)(group + 8) * 4;
                if (buffer[0] & 1)
                {
                    mask = *(void **)(*(byte **)(buffer + 0x34) + 4);
                    ((long *)mask)[1] = size;
                    ((long *)mask)[2] = size;
                }
                stream = function_4dc60((s_primitive_definition *)data, primitive, true, NONE);
                byte *mapping = *(byte **)(data + 0x4c) + primitive * 4;
                bitmap = *(short *)mapping;
                texture = *(signed char *)(mapping + 2);
            }
        }
        else if (entry->tag == NONE)
        {
            byte *mapping = *(byte **)(data + 0x2c) + section * 4;
            bitmap = *(short *)mapping;
            texture = *(signed char *)(mapping + 2);
        }
        if (texture != NONE)
        {
            function_15c90(3, texture, bitmap);
            setup = true;
        }
        g_485a60 = bitmap;
    }
    for (short i = 0; i < *(long *)(geometry + 0x38); ++i)
        _mm_prefetch((char *)(geometry + 0x3c + i * 32), _MM_HINT_T0);
    _mm_prefetch((char *)selection, _MM_HINT_T0);
    _mm_prefetch((char *)mask, _MM_HINT_T0);
    _mm_prefetch((char *)part, _MM_HINT_T0);
    _mm_prefetch((char *)geometry, _MM_HINT_T0);
    _mm_prefetch((char *)extra, _MM_HINT_T0);
    _mm_prefetch((char *)stream, _MM_HINT_T0);
    byte *record = (byte *)record_address;
    if (compound)
    {
        byte *references = *(byte **)(definition + 0x24);
        for (long i = 0; i < *(long *)(references + 4); ++i)
        {
            long bitmap_tag = *(long *)(*(byte **)(references + 8) + i * 12);
            if (bitmap_tag == NONE) continue;
            byte *bitmap_definition = g_4e3b44[bitmap_tag & 0xffff].bytes;
            for (long j = 0; j < *(long *)(bitmap_definition + 0x44); ++j)
            {
                s_bitmap_predict_view *bitmap = (s_bitmap_predict_view *)(*(byte **)(bitmap_definition + 0x48) + j * 0x74);
                if (bitmap) bitmap_predict_inline(bitmap, 14);
            }
        }
        if (*(dword *)(*(byte **)(record + 0x10) + 0x118) & 0x100000)
            function_3bea0();
    }
    long shader = *(long *)(*(byte **)(record + 0x10) + 0x100);
    if (function_1caa0(shader, selection, (word *)part, geometry,
        (s_1c8c0_stream *)extra, (s_1c8c0_stream *)mask, (s_1c8c0_stream *)stream))
    {
        function_4d9c0(part, mode, value, index, first, second, fourth, record[4]);
        function_4d640(index, mode, setup);
        bool filtered = (entry->unknown00 & 0x200) && !(part[2] & 8);
        bool strip = (entry->unknown00 & 0x40) && *(long *)(entry->unknown10 + 4) && *(long *)(geometry + 8);
        function_4daa0(filtered, strip, (s_4daa0_geometry *)geometry,
            (s_4daa0_part *)part, *(dword **)(entry->unknown10 + 4));
        function_4d720(index, mode);
    }
}
#endif



// Disabled: retail passes shared shader state addresses and needs the blocked 14b60/3bd00 interfaces.
bool __stdcall function_3c270(dword value);
dword function_1cbb0(long mode, dword index, long tag);
void function_151c0(real const *constants);
struct s_stream_description;
void function_1cda0(s_stream_description const *stream);
void function_1bd50(void *state);
void function_1cdd0(real const *bounds, long flags);
void function_1bbf0(long tag, long first, long second, long third, long fourth, real scale);
bool __stdcall function_1c8a0(D3DPRIMITIVETYPE type, word const *indices, long count);
void __stdcall function_14b60(dword flags, dword color, real depth, byte stencil);
bool __stdcall function_3bd00(real height, dword color);

// score 74 (was 150): logic walked against retail, no logic or behaviour difference (calls, argument order, 0x7c==0 test,
// 0x100000 and >>19 flags, 12de70/3c270 order, both loops match). What differs is the frame: retail has none (push ebp after
// the first test, push ebx/esi/edi after the second, three epilogues, spills in the render/clear argument slots [esp+0x14]/
// [esp+0x18]); ours reserves one local slot (push ecx) so everything is pushed up front, shifting the rest. Retail also
// tests 0x100000 as `shr eax,0x14; test al,1` (TEST_FIELD_BIT((flags >> 20) & 1) gives that form but scores 186 until
// the prologue matches). Tried: nested ifs instead of early returns (same bytes), separate `fog`/`reference_tag` locals,
// record_format_groups(tag) for the table walk, tag re-read from state at each use (183, no spill), tag initialised
// before the 3c270 call (150, but moves the load before the call: not retail's order).
// Permuter (25 min on r643): best 139, only with the tag read as a short (a behaviour change); not kept.
// The frame was a stack-parity pad for 0x3ca90's double local (gone with its tangent as a real: 136); with the
// prologue retail's, the 0x100000 test as (bool)((flags >> 20) & 1) gives retail's shr/test al,1 (74). Left: the clear
// call's flags go in eax in retail (BLOCKED-BY 0x14b60, a stack-convention stub; with its real body this function gets
// a parity pad again, 194), and that 3-byte shift moves both loop pads; the outer loop adds the spilled i * 12 as a
// memory operand where ours loads it into ecx. Tried: the overlay bit in its own local in place of render (same code)
// or tested at its use 220; the depth argument as 0 (same code); a copied tag for 0x1bbf0 (same code); the element
// read as i * 12 + base or as a long array with [i * 3] (74, same code); the NONE test as an if around the inner loop,
// the bitmap pointer typed at its definition, the second tag read at both uses (all 74, same code).
// @retail 0x3c3c0
bool __stdcall function_3c3c0(bool render, bool clear)
{
    byte *structure = (byte *)g_4e0348;
    if (*(long *)(structure + 0x214) > 0)
    {
        byte *state = *(byte **)(structure + 0x218);
        if (*(real *)(state + 0x7c) != 0.0f && render)
        {
            function_3ca90(state);
            long tag;
            if (function_3c270((dword)state) && function_12de70((s_geometry_block_info *)(state + 0x10), 3) && (tag = *(long *)(state + 4)) != NONE)
            {
                s_tag_instance *instance = g_4e3b44 + (short)tag;
                byte *material_reference;
                switch (*(dword *)instance->unknown00)
                {
                case 0x5052544d:
                case 0x70727433:
                    material_reference = (byte *)((c_record_reference_view *)function_137bd0(tag))->reference();
                    break;
                default:
                    material_reference = *(byte **)(g_4e3b44[tag & 0xffff].bytes + 0x24);
                    break;
                }
                byte *material = g_4e3b44[*(long *)material_reference & 0xffff].bytes;
                byte *table = *(byte **)(material + 0x5c);
                long first = **(word **)(table + 4) & 0x1ff;
                long second = ((word *)(*(byte **)(table + 0xc) + 6))[first] & 0x1ff;
                long shader_tag = *(long *)(*(byte **)(table + 0x14) + second * 10 + 4);
                byte *shader = *(byte **)(*(byte **)(g_4e3b44[shader_tag & 0xffff].bytes + 0x20) + 4);
                long shader_index = *(long *)(shader + 0x100);
                dword flags = *(dword *)(shader + 0x118);
                render = (bool)((flags >> 19) & 1);
                if ((bool)((flags >> 20) & 1)) function_3bea0();
                if (render) function_3bd00(*(real *)(state + 0x84), pack_color3f((color3f const *)(state + 0x58)));
                if (clear) function_14b60(0x10, 0xffffff, 0.0f, 0);
                byte *geometry = *(byte **)(state + 0xc);
                function_1cbb0(1, 1, shader_index);
                function_151c0((real const *)g_4c1b38);
                function_1cda0(*(s_stream_description const **)(geometry + 0x3c));
                function_1c710(g_51f0f0);
                memset(g_4c1a90, 0, 0x78);
                function_1bd50(g_4c1a90);
                function_1cdd0(0, 0);
                function_1bbf0(tag, 0, 3, 0, 0, 100000.0f);
                function_12d50(false, 0, 0);
                function_3bf00(state);
                function_1c8a0((D3DPRIMITIVETYPE)8, *(word const **)(geometry + 0x24), *(long *)(geometry + 0x20));
            }
            tag = *(long *)(state + 4);
            if (tag != NONE)
            {
                byte *references = *(byte **)(g_4e3b44[tag & 0xffff].bytes + 0x24);
                for (long i = 0; i < *(long *)(references + 4); ++i)
                {
                    byte *reference = *(byte **)(references + 8) + i * 12;
                    if (*(long *)reference == NONE) continue;
                    long bitmap_tag = *(long *)reference;
                    byte *definition = g_4e3b44[bitmap_tag & 0xffff].bytes;
                    for (long j = 0; j < *(long *)(definition + 0x44); ++j)
                    {
                        byte *bitmap = *(byte **)(definition + 0x48) + j * 0x74;
                        if (bitmap) function_3bcb0((s_bitmap_data *)bitmap);
                    }
                }
            }
        }
    }
    return true;
}




// @retail 0x40e30
void function_40e30(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_record_fill fill, dword value, void *context)
{
    long const *level_reference = &level;
    long const *kind_reference = &kind;
    (void)*kind_reference;
    if (group != NONE && function_1bf50(*level_reference, tag, distance, (long *)&distance))
        function_3b9d0(&g_4c1a48[group], tag, *(long *)&distance, and_mask, or_mask, fill, value, context, 0);
}

s_material_constants_storage g_material_constants_storage;

s_material_shader_storage g_material_shader_storage;

struct s_render_transform_record;
struct s_primitive_definition;
struct s_primitive_header;
struct s_24490_definition;
struct s_1c8c0_stream;
void function_1c0d0(long tag, long stage);
void function_4d830(s_render_transform_record const *record);
void function_4d7c0(dword const *record, word const *kind);
struct s_surface_size;
void function_024040(long key, s_surface_size const *size, long index);
void *function_24490(long key, s_24490_definition *definition, long entry);
s_primitive_header *function_4dc60(s_primitive_definition *, long, bool, long);
void function_015c90(long stage, long index);
bool function_1caa0(long, byte const *, word const *, byte const *,
    s_1c8c0_stream const *, s_1c8c0_stream const *, s_1c8c0_stream const *);
void function_4d9c0(byte const *, long, byte, short, long, long, long, long);
void __stdcall function_4d640(short, long, bool);
void function_4d720(short, long, bool);

struct s_primitive_mapping_4d0b0
{
    short bitmap;
    signed char texture;
    byte pad;
};

struct s_primitive_storage_4d0b0
{
    byte pad00[4];
    long *mask_header;
};

struct s_primitive_buffer_4d0b0
{
    byte flags;
    byte pad01[0x33];
    s_primitive_storage_4d0b0 *storage;
};

struct s_primitive_group_4d0b0
{
    word unknown00;
    word buffer_index;
    dword unknown04;
    word *counts;
};

struct s_primitive_data_4d0b0
{
    byte pad00[0x2c];
    s_primitive_mapping_4d0b0 *section_mappings;
    byte pad30[0x14];
    s_primitive_buffer_4d0b0 *buffers;
    byte pad48[4];
    s_primitive_mapping_4d0b0 *group_mappings;
    byte pad50[4];
    s_primitive_group_4d0b0 *groups;
    byte pad58[0xc];
    s_primitive_group_4d0b0 *groups_alt;
};

PRIVATE inline void *primitive_mask_get(s_primitive_data_4d0b0 *data, long index, bool first, long element)
{
    void *result = NULL;
    s_primitive_group_4d0b0 *group;
    long size;
    if (first)
    {
        group = &data->groups[index];
        size = group->counts[0] * 4;
    }
    else
    {
        group = &data->groups_alt[index];
        size = group->counts[element] * 4;
    }
    s_primitive_buffer_4d0b0 *buffer = &data->buffers[group->buffer_index];
    if (buffer->flags & 1)
    {
        result = buffer->storage->mask_header;
        ((long *)result)[1] = size;
        ((long *)result)[2] = size;
    }
    return result;
}


// score 265 (was 290): the geometry lookup is the existing two-argument visible_entry_geometry (moved from
// unknown_044720.cpp to unknown_044e90.h, beside its one-argument sibling) on the entry's first word read once by
// index, `entry_flags`, which the 0x4000 test uses too (0x44c90's own spelling; retail reads the word once by index,
// tests `ch, 0x40`, forms the entry pointer by `lea` and tests the instance bit on the same register); exact
// 1418/1418 B (aligned 180 -> 178, masked 79 -> 66). Before (290, was 352): compound 0x100000 test as
// `(bool)((... >> 20) & 1)` (retail's `shr edx, 0x14; test dl, 1`) and
// direct shader argument inside `function_1caa0(...)` (dropping the one-use `shader` local, matching lines +0x4ad..+0x575);
// exact 1418/1418 B (al 292 -> 257, mk 86 -> 73). Before (352, was 370): mode-3 mask arms use a shared two-site inline helper `primitive_mask_get` on typed primitive
// records mirroring matched 0x4dc60, uniform direct mapping reads, and `long const &bitmap_tag` (0x3d600's walk);
// exact 1418/1418 B (al 246 -> 204, mk 166 -> 138). Still BLOCKED-BY 0x449e0's per-site expansion and the unread
// palette byte at [esp+0x58].
// Before (370, was 380): the two flags passed to 0x4daa0 were swapped (behaviour fix from lane GB r23, checked against
// retail at review): retail 0x4daa0 tests AL as `filtered` (the mask path) and CL as `strip`, and retail 0x4d0b0 puts the
// 0x40 && mask && subparts test in AL and the 0x200 test in CL.
// Before (380, was 499): size equals retail (1418); what still differs is register allocation and frame layout.
// Retail keeps mode in edi and the unextended packed >> 8 in esi, tag in edx and g_4e3b44 in ebx through the prologue,
// loads tag before packed, and puts value at [esp+0x13], compound at [esp+0x24], part_index at [esp+0x34].
// Section/primitive are re-read from entry->flags at every use (no locals): that took the score from 489 to 406.
// Retail passes the compound flag (its stack slot [esp+0x24]) as 4d640's third argument; the texture block's byte
// store at [esp+0x58] (0, then 1 after function_015c90) is never read, so the draft's `setup` was dropped.
// Tried: short primitive (489) vs long primitive (502) as locals, both locals replaced by inline reads (406); decode order of part_index/index/
// value/definition (391 to 411, definition last kept: 393); long index with (short) casts (393, same bytes);
// (byte)packed or short part_index (401, 18 bytes short); TEST_FIELD_BIT on the 0x100000 test (389) and on the
// 0x200 test (380, kept) or both (397); *(long*)(g_485b48+8) store moved first (same).
// Walk r719 (b2O), statement by statement against retail 4d0b0-4d637: no logic or behaviour difference found (decode, the
// mode 18/19 tag/second override with the global store of the ORIGINAL tag, 0x4000 early return, the three geometry
// sources, 1c0d0/4d830/4d7c0/44940 order, mode 5 extra, mode 3 mask/stream/bitmap/texture paths incl. the >>29 == 2 and
// 0x7ff cases, prefetch order, compound walk, 1caa0 stack order, 4d9c0/4d640/4daa0/4d720 arguments all agree, but the 0x4daa0 flags were swapped, see above). Retail facts:
// [esp+0x58] is packed's own incoming slot (a byte 0, then 1 after 15c90, is stored there and never read; the compound
// walk then reuses it as the bitmap offset), so the omitted `setup` is behaviourally a no-op; 4d640 reads its flag as a
// byte while retail pushes the 4-byte slot of compound (ours does too); part_index is read back with movsx word (the
// slot is stored as a dword), values 0..255 so no behaviour change. 0x100000 test: retail `shr edx,0x14; test dl,1` but
// every spelling (TEST_FIELD_BIT, bool local, (x >> 20) & 1) folds to `test [mem],0x100000` here (380 in all four).
// Also tried: definition first then part_index/value/index (402), index kept as long raw_index + short (393), value first (404).
// M3 lane 3 r309 (H2M_FAST; control 380). Retail decodes part_index as `xor ecx, ecx; mov cl, al; ... and ecx, 0xff`
// and reads it back as a short (`movsx eax, word ptr [esp + 0x34]`): `short part_index = (short)(packed & 0xff);` gives
// that exact sequence but 417 (part_index stays in EDI where retail spills it); with it, the definition lookup first
// 414, the definition and the tag store first 414, definition/part/value/index 406, definition/index/part/value 406.
// Other spellings: `short part_index = (byte)packed;` 401 (1399 B, `movzx di, al`), `(byte)packed & 0xff` into a long
// 401 (1400 B, `movzx ecx, al`), `(short)((byte)packed & 0xff)` 401 (1399 B). Lead: the short form plus whatever makes
// part_index spill.
// M3 lane GA r15 (49 fast trials, control 380, all 13 peers MATCH; plain verified 360, all 35 file peers + callers/callees MATCH):
// Not kept at review, 380 -> 360 (1399/1418 B, 418/420 insns, aligned 343 -> 299, masked 333 -> 277): short part_index = (short)(packed & 0xff) (retail's
// xor/mov cl,al/and 0xff/movsx word), existing visible_entry_geometry(index), and 2-caller prepare_mask_stream(buffer, size) (retail's NULL
// init + unconditional mask store in both mode==3 arms). Single-change fast scores: visible_entry_geometry 424 (aligned 243),
// prepare_mask_stream 413 (aligned 237), short part_index 417 (aligned 200), definition first 405, direct shader 378, arm1+arm2 texture first
// 349, 0x100000 TEST_FIELD_BIT/shift 380/380, short i prefetch 380, bit-4000 nested 380, compound/prefetch/tail order variants 380-433.
// Leads (not kept without a byte match: statement-order move or extra local): moving definition first on the 360 body gives 344 (1399 B,
// aligned 284, masked 99; direct shader 344 at 1398 B, aligned 261, masked 94; arm2 texture first 341; arm1+arm2 texture first 402 tail-merged;
// size before buffer 344); adding a 32-bit entry_index local gives 381/382 at exact 1418 B with first diff +0x47 (lines 1-22 byte-for-byte
// match) and masked 86; long index without extra local 407-429.
// Review: prepare_mask_stream is a new helper used only by this function (two sites), match-only; without it the
// short part_index and visible_entry_geometry(index) give 420, so the body stays at 380.
// M3 lane GB r23 (53 fast trials, control 380; plain confirmed 291, all 13 peers + file peers MATCH):
// Tried 380 -> 291 (-89); at review only (1) is kept (380 -> 370): the 291 needs (2), a statement order, and (5), new
// locals (both match-only), and the allowed parts (1), (3), (4), (6), (7) together give 421.
// (1) fixed swapped arguments to function_4daa0 (retail 0x4daa0 tests al for filtered and cl for strip;
// retail 0x4d0b0 computes strip into cl first and filtered into al second; fixing HEAD alone drops 380 -> 370),
// (2) definition loaded before packed decode (matching retail lines 14-21 before line 22; without it 307),
// (3) short part_index = (short)(packed & 0xff) (without it 426), (4) existing visible_entry_geometry(index) (without it 413),
// (5) typed long *stream_mask = NULL before if (buffer[0] & 1) then mask = stream_mask in both mode==3 arms (matching retail's
// xor/test/unconditional mask store without a 1-function helper; mask = NULL 377, omitted 393, ternary 402, else NULL 384),
// (6) (bool)((*(dword *)(*(byte **)(record + 0x10) + 0x118) >> 20) & 1) (same idiom as 0x3c3c0; emits retail's shr 0x14/test dl,1; without it 345),
// (7) inlined shader argument *(long *)(*(byte **)(record + 0x10) + 0x100) into function_1caa0 (without it 328).
// What still differs: tag/g_4e3b44 still swap ebx/ecx and value takes [esp+0x58] instead of [esp+0x13], shifting part..compound down 4 bytes
// and spilling bitmap to [esp+0x24] instead of keeping bitmap in ebx (rematerializing mov ebx, -1 after 0x4dc60); compound loop swaps ebx/edi.
// Also tried on 291 base: size before buffer + arm2 texture before bitmap (291, aligned 122/masked 122, same score),
// s_sort_record *record (291), ref ptr (291), texture decl before bitmap (291), tag store first (291),
// stream/mask decl swap (290), bool 44940 arg (291), mode==3 cond reorder (295), byte compound (302),
// hoisted data (389), compound moved after entry/guard (415/414), index/value/part decode order (417),
// entry_index local (386, +0x47, duplicates g_4ba138[index] lookup; without visible_entry_geometry 398, masked 104),
// entry_index + byte compound (390, +0x7d first 125 B exact; without visible_entry_geometry 392),
// redundant bitmap = NONE after arm1 0x4dc60 (379, keeps bitmap in ebx + fixes compound loop ebx/edi, aligned 95, shifted by 1 insn at 0x15c90).
// M3 lane 13 r164 (H2M_FAST; control 370): a long copy of the index (`long entry_index = index;`) for the entry lookup
// and the three closing calls 444 (1390 B; the prologue registers turn retail's: mode EDI, index ESI, tag EDX, the
// extended index stored at [esp+0x3c]), declared at the lookup 430; `byte compound` 393 (1420 B); the definition first +
// short part_index + that long copy 413, with the existing visible_entry_geometry(index) 375 (1403 B, first difference
// +0x47), with the early test read through the table and the caller's entry formed after the geometry 377 (the helper's
// entry pointer is never merged with the caller's). Reading: retail keeps an unread byte (0 at the entry test, 1 after
// 0x15c90) in packed's incoming slot, so value gets its own byte cell [esp+0x13]; without such a local, value takes
// packed's home, the whole frame sits one cell lower and the compound walk's bitmap offset loses that home.
// M3 lane 7 r236 (H2M_FAST; control 370): retail's unread byte in packed's incoming slot (0 stored just before the
// geometry lookup, 1 right after the 0x15c90 palette call) as a plain `bool` set after the call 370 (same code: it folds
// away); as a memory-resident flag (volatile, diagnostic only, reverted) 429 on this body and 360 at retail's 1418 B on
// GB r23's 291 form, where every frame cell becomes retail's (value [esp+0x13], compound [esp+0x24], definition
// [esp+0x30], geometry [esp+0x18]) and only the tag/table registers (EBX/ECX for retail's EDX/EBX), part_index kept in
// EDX (retail spills it to [esp+0x34]) and index spilled to [esp+0x38] (retail ESI plus an extended copy at [esp+0x3c])
// remain. So the byte is most likely an address-taken bool passed to an inline helper. Also: the entry read through
// `g_4ba138[index]` at every use 463 (1471 B); `short bitmap` 357 and `char texture` 356 (positional only: `char`
// emits `cmp al, 0xff` where retail has `movsx edx` + `cmp edx, -1`), both 370, `signed char` + `short` 370; on the
// 291 form each 291.
// M3 lane 16 r199 (H2M_FAST; control 370). The geometry through the existing 0x449e0 called with a false load flag
// needs that lookup's noinline dropped to be expanded (matched 0x44ac0 then expands it too: a diagnostic only): 428 at
// 1399 B, the instance bit computed ahead of the tag test because the lookup takes its parameter's address. With the
// lookup's parameters as (index, load, instance) and no address taken, 0x449e0 still matches and this is 407 at
// retail's 1418 B (the bit tested where retail tests it), but 0x2cbf0's call then evaluates its arguments in another
// order (3 -> 74), so the declared order stays. The unread byte in packed's home: as a bool set through a pointer
// parameter of an inline helper around the 0x15c90 call 455 (1461 B, the stores still fold away), on the 291 form 466;
// as the one member of a record local 370 and 291 (same code: the stores fold away). So only a memory-resident flag
// keeps retail's two stores, and none of the forms allowed here gives one. The 291 form rebuilt: 291 at 1399 B.
// M3 lane GA r31 (41 fast trials across 3 batches, control 370, all 13 peers MATCH; body unchanged): tested lane 7
// r236's inline-helper hypothesis directly: passing the flag's address or a `bool &` to a `static inline` helper setting
// `*flag = true` after 0x15c90 still folds both stores away once inlined (291 on GB r23's form; `static inline` wrapping
// 0x15c90 stays out of line under `/Ob1`, 423/300; `__forceinline` wrapping 0x15c90 inlines 0x15c90 itself and still
// drops the flag, 461/466), ruling out an inlined `bool*`/`bool&` helper as the cause of retail's [esp+0x58] byte stores.
// Also tried on HEAD: typed s_primitive_* structs matching 0x4dc60 in original order 370 (`s_primitive_header *mask`
// 370, with `size` before `buffer` 357, same as raw `size` before `buffer` 357; statement-order only, not kept),
// direct shader 400, `(bool)((... >> 20) & 1)` 398, texture before bitmap 370, inline visible_entry_geometry shape 423,
// inline 0x4dc60 color-stream twin 408 (on GB r23 401), mask = 0 430; on GB r23: `entry_index` for tail calls 383
// (masked 67), `entry_index` + inline geometry + arm1 bitmap reset + texture first 384 (masked 59).
// M3 lane GA r38 (29 untried fast trials across 2 batches, control 370 at 1418/1418 B, 14/14 peers MATCH; body
// unchanged): typed 12-byte reference elements in the compound walk reproduce retail's `add eax, [esp+0x28]; mov eax,
// [eax]` and drop HEAD 370 -> 367 (and GB r23's form 291 -> 290 at 1398 B; below keep bar). Other HEAD trials:
// `s_sort_record *record` 370, no `record` local 370, `(bool)((entry->unknown00 >> 12) & 1)` 370, `!compound`-first
// guards 370, non-TFB `strip` 370, `(bool)` compound 370, nested mode 18/19 370, `entry_index` + typed compound 367,
// `tag == NONE` first 386, `mask = 0` reset 422, legal GB r23 subset + typed compound 422, hoisted `g_4e0348` 423,
// `g_4ba138[index]` test before `entry` 435 (with short `part_index` + typed compound 425), `group_index` local 455.
// On GB r23's 291 base: typed compound 290, `g_4ba138[index]` first / `entry` after geometry / tag store first /
// `entry_idx` each 290, no `record` local 291, `mask = 0` reset 377, arm1 `bitmap = NONE` + size/texture order 382,
// inline `structure` geometry 410, index/value/part decode order 418, `group_index` 428.
// M3 lane 1 r183 (fast screens with 0x4daa0, 0x3bea0, 0x3c3c0 and 0x4cbf0 MATCH; body unchanged): the 0x100000 test as
// `(bool)((x >> 20) & 1)` with the shader read inline in the 0x1caa0 call 394 (aligned rows 200 -> 181); the inline
// shader alone 400 (aligned 188); the prefetch counter as a long 453 (1384 B); the compound walk without `continue`
// 370 (same code); the 0x44940 flag through TEST_FIELD_BIT on the shifted word 370 (same code). Its callee 0x1caa0 is
// still unmatched.
// M3 lane 7 r246 (H2M_FAST with 0x4daa0 and 0x3bea0, both MATCH; control 370): the top byte of the packed word
// computed at the 0x4d9c0 call (no local) 425 (1402 B); the stream declared ahead of the mask 370; the extra resource
// pointer declared just ahead of the selection call 371; the closing calls after an early return on the 0x1caa0
// test 370; the record pointer named at the top 370. All restored.
// M3 lane 3 r328 (H2M_FAST with 0x4daa0 and 0x3bea0, both MATCH; control 370): the compound walk through the matched
// 0x16e330's own record types (the shader's bitmap block, its 12-byte references and the bitmap group, with that
// function's loop counters) 367: the walk then lines up with retail's but for the group and counter registers (EDI/EBX
// for retail's EBX/EDI: the allocator ranks the group 36 above the counter 8, and retail's counter shares the outer
// loop's zero register); with the counters declared in the for statements 367, with the NONE test as `continue` 367,
// with the definition typed as that shader record for the 18/19 test and the compound flag 367 (same code), `char
// value` 367 (same code). Under the bar (-3), restored.
// M3 lane 4 r280 (H2M_FAST with 0x4daa0 and 0x3bea0, both MATCH; control 370). Frame packer reading: the 1-byte
// `value` joins packed's dead argument home here; retail's unread byte (same size and count, reaching its count first)
// takes that home, so `value` founds the lowest cell and every other cell sits 4 bytes higher. Kept-store probes, each
// 370 (same code: the stores fold away): the flag as the first member of a two-member record local set false after the
// 0x4000 test and true after the palette call, the same record declared after the early return, element 0 of a
// two-element bool array. Also the entry pointer to const 370 and the definition pointer to const 370 (same code).
// M3 lane GA r47 (byte match, not kept at review; control 370): the body matches retail with all three of (a) the
// geometry lookup of 0x449e0 copied into an __forceinline twin for this caller (0x449e0 stays out of line for its other
// callers), (b) a third, never-read bool parameter on 0x4d720 carrying a flag set to true after the 0x15c90 palette call
// (it keeps retail's two byte stores at [esp+0x58]), (c) a redundant `bitmap = NONE` after the first-arm 0x4dc60 call;
// together with the definition read first, a short part_index, a long copy of the index for the entry lookup, both mask
// arms through one two-site inline helper on typed primitive records, and the mappings read through a typed 4-byte record
// (texture before bitmap). The twin, the unread parameter and the redundant store are steering forms under the project
// rules, so the body stays at 370. Reading: retail's unread byte is a flag whose only consumer is an argument 0x4d720
// no longer takes.
// M3 lane 4 r284 (fast screen with 0x4daa0 and 0x3bea0, both MATCH; control 370). Only forms kept without a match,
// combined: the existing visible_entry_geometry(index) alone 434 (1399 B); the definition read ahead of the packed
// decode with it 433; that with the short part index 404 (1399 B); the definition first with the short part index
// 413; those two with the 0x100000 test as a shifted bool and the shader read inside the 0x1caa0 call 415, and with
// the geometry helper as well 405 (1399 B). Retail stores its unread byte (0, then 1 after 0x15c90) at the entry
// pointer's formation, ahead of the 0x4000 early return. All restored.
// M3 lane 4 r287 (fast screen with 0x4daa0 and 0x3bea0, both MATCH; control 370). Retail keeps the mode-3 bitmap in EBX
// with NONE written again (`mov ebx, -1`) after the first arm's 0x4dc60 call, where ours spills it to a stack cell for
// the whole block. LEAD (match-only: the initialiser moved into the branches): no initialiser on bitmap, NONE assigned
// on each path that leaves it unset (after the first arm, and in a closing else) 348 at 1418 B with retail's EBX use
// and post-call reload; the same with texture's per-path assignments as well 348; with bitmap short 360. Forms: extra,
// mask and stream declared together ahead of the mode-5 block 425 (1429 B); the two texture mappings read through a
// typed 4-byte record (bitmap, texture, pad) 370 (same code). Also seen: retail reloads mode into EDI from its home
// before the 0x4d720 call, ours keeps it in EDI across 0x4daa0. All restored.
// M3 lane GB r50 (17 fast trials across 2 batches with 0x4daa0/0x3bea0/0x4d720/0x449e0/0x4dc60, all MATCH; control
// 370 at 1418/1418 B, aligned 325, masked 333; body unchanged). On HEAD: hoisted `data` inside mode==3 412; `entry->tag
// != NONE` outer in mode==3 423 (1431 B); `0x4daa0` flags inlined 370 (same code); both TEST_FIELD_BIT 376; both plain
// `&` 393; pointer prefetch loop 451 (1385 B); typed 12-byte bitmap ref + `(bool)((... >> 20) & 1)` + direct shader 394
// (al 276, mk 311). On lane 4 r287's match-only per-path `bitmap = NONE` (no initializer, 348): adding `(bool)((... >>
// 20) & 1)` + direct shader in 0x1caa0 drops 348 -> 298 at exact 1418/1418 B (al 252, mk 324; bit20 only 319, direct
// shader only 354; with typed 12-byte bitmap ref still 298; texture first in arm 2 400; hoisted `data` 433; `short
// part_index` 421; `short part_index` + `visible_entry_geometry` 407, al 146; definition first + `short part_index`
// 413, al 185, mk 194). Not kept without a match (depends on match-only per-path `bitmap = NONE`).
// M3 lane 12 r217 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0 and 0x4dc60, all MATCH; control 370, aligned
// 246, masked 113). Retail's mask arms keep the mask in a register zeroed inside the arm (`xor ebx, ebx` ahead of the
// buffer test) and store it to the outer mask unconditionally: each arm through a named local set under the buffer
// test, written through twice and then assigned to the mask 402 (aligned 240, masked 109); with the 0x100000 test as
// a shifted bool and the shader read inside the 0x1caa0 call as well 413 (aligned 216, masked 96); the top byte as a
// 4-byte long 391; the geometry choice as one conditional expression 370 and the part index as a dword 370 (same code
// each). Reading: the unread byte in packed's home (0 after the entry pointer is formed, 1 right after the palette
// call inside the texture test) is a palette-set flag whose consumer retail no longer has; every callee that could
// take it (0x4d640, 0x4d720) sits in a file another lane holds, and an unread parameter is a steering form. Body unchanged.
// M3 lane GA r56 (18 fast trials across 2 batches with 0x4daa0/0x3bea0/0x4d720/0x449e0/0x4dc60/0x4d640/0x4d9c0 MATCH,
// control 370 at 1418/1418 B; body unchanged): `else` geometry with `byte *structure` + shared `byte *section` (`+0x50`)
// 401 (1399 B, + typed 12-byte ref 401, + bit20 + direct shader 402, + short part_index 423; without `structure` local
// 429 / 430 with tail; `structure` without shared `section` 423 / 423 with tail); shared `mapping` pointer set in arm 2
// and arm 3 with single `if (mapping)` palette call 384; direct `g_485a60` stores 400; `else mask = NULL` in both
// mode-3 arms 428 (1432 B); nested `if (mode == 5)` 370 and `if (mode == 3)` 370 (same code). Duplicating `if (texture
// != NONE) function_015c90(3, texture)` in arm 2 and arm 3 (374 on HEAD, 398 with tail; 354 with shared-section
// geometry, 297 at 1399 B with bit20 + direct shader, same with typed ref): not kept (duplicates shared code and moves
// length away from retail's 1418 B).
// M3 lane 6 r274 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH;
// control 370 at 1418 B). Frame reading: packed's dead home is the only argument home a byte fits; `value` (2
// references, its second at the 0x4d9c0 call) takes it here, where retail's unread palette flag (2 stores, its second
// right after the palette call) reaches its count first and takes it, leaving value its own cell. Forms: compound
// through TEST_FIELD_BIT 370 (same code); the top byte decoded ahead of the index 402; that with a short part index
// 416; the instance bit named once for the geometry test and the 0x44940 argument 418 (1402 B); the 0x4000 test as
// `TEST_FIELD_BIT((entry->unknown00 >> 14) & 1)` 421 (1427 B). BLOCKED-BY 0x449e0's per-site expansion (retail
// expands it here; our link then expands it at 0x44ac0 and 0x3fdf0 as well).
// M3 lane 5 r279 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x4d640 and 0x4dc60, all MATCH; control 370, aligned 246,
// masked 113). A forced-ranking search (30 compiles) found no single allocator decision below 370: the first difference
// is the scheduler's (retail reads the tag and the definition ahead of the packed decode). The frame packer puts `value`
// (the only one-byte object) into packed's dead home even when it is decoded ahead of the index (packed is read once into
// a register, so its home never interferes). Forms: the rest of the body under one test in place of the mode-16 early
// return 370 (same code); the entry's two bit fields named once (section, primitive) for every use 501 (1332 B); the
// geometry chosen into a named result assigned once 370 (same code), with the top byte decoded ahead of the index 402
// (that decode order alone 402 again); bitmap and texture declared with their NONE initialisers beside the mask 380, at
// the top of the body 408. Retail 0x4daa0, 0x4d640 and 0x4d720 all save EDI, so retail's reload of the mode before
// 0x4d720 is its own split, not a callee clobber. Still BLOCKED-BY 0x449e0's per-site expansion and the unread byte.
// M3 lane 8 r270 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH;
// control 370 at 1418 B). Retail's own load order taken one part at a time: the definition read ahead of the packed
// decode 383 (the prologue still decodes packed first and value keeps packed's home); with the mapping's texture read
// ahead of its bitmap 383; with each mask arm's size read ahead of its buffer 386; those with lane 4 r287's per-path
// bitmap NONE 417, and the size, texture and per-path forms without the definition move 407. The unread palette
// byte's consumer (0x4d720, round GA r47's form) sits in a file another lane held this round: not re-measured.
// M3 lane 5 r285 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x4d640, 0x4dc60 and 0x449e0, all MATCH; control 370).
// The entry pointer formed right after the packed decode 429 (1399 B); the compound flag read right after the
// definition, ahead of the tag store, 423 (1399 B); the top byte renamed to sort ahead of the compound flag 370 (same
// code: names do not order these cells); lane 13 r164's long copy of the index for the entry lookup and the three
// closing calls re-measured 444 (1390 B: the prologue registers become retail's, but the part index stays in EAX
// unspilled and the geometry arms move into EBX); a redundant `bitmap = NONE` after the first arm's 0x4dc60 call on
// this body 407. All restored.
// M3 lane 11 r208 (fast screen with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH;
// control 370 at 1418 B, aligned 246, register-and-stack-masked 114). Body unchanged. Reading of the mode-3 mapping
// arms: retail's second arm reads the texture and then the bitmap, both through the scaled table address (`movsx edx,
// byte ptr [ecx+eax*4+2]; movsx ebx, word ptr [ecx+eax*4]`), and forms the element pointer after them without using it
// (`lea eax, [ecx+eax*4]; jmp`); its third arm is this body's (bitmap, pointer, texture through the pointer). Forms,
// with a file-local 4-byte record (short bitmap, signed char texture, pad): the second arm through table indexing with
// the texture first and the third arm unchanged 358 (aligned 247, masked 112): the second arm's four rows are then
// retail's but for the register names; the same with the third arm through a typed element pointer 358 (same code). The
// gain needs the texture-first statement order (bitmap first 360, aligned 237, with the plain arm's row shape and the
// table in EDI), a form earlier reviews hold as match-only, so it is a lead. Both arms through table indexing 357,
// texture first in the second arm 357 (aligned 263, masked 115 either way: the second arm's texture read is merged into
// the third arm's, which retail does not do); each arm's record copied by value 420 (1431 B, one dword read and the
// fields cut out of it); texture first through the raw element pointer 370 and through a typed element pointer in both
// arms 370 (same code: the order of two reads through one pointer is the compiler's).
// Bit-field views in place of the shift-and-mask expressions: the entry's flags word (low 4 bits, section, group) at
// every use 370 (same code); the entry's first word (0x40, 0x200, 0x1000, 0x4000 and the top three bits) at every use
// 370 (same code); the shader's 0x100000 flag as a one-bit member read through TEST_FIELD_BIT 398 (retail's `shr edx,
// 0x14; test dl, 1`, aligned 248, masked 108: the same code and count as the shifted-bool spelling of earlier rounds);
// all three views 398. Still BLOCKED-BY 0x449e0's per-site expansion and the unread palette byte; both callees that
// could explain them sit in files this lane may not edit.
// M3 lane 16 r234 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH; control
// 370 at 1418 B, aligned 246, masked 114). The bitmap tag in the compound walk bound by `long const &` to its reference
// element, the spelling of the matched 0x3d600's identical walk, 367 (retail's `add eax, [esp+0x28]; mov eax, [eax]`,
// the same 3 points as the typed 12-byte elements above; under the bar); with it the short part index 418, the long
// copy of the index for the entry and the three closing calls 431 (1402 B, aligned 205, masked 101). The walk as a
// file-local inline helper taking the shader block (0x3d600's names and shape; one caller here, a diagnostic for a
// helper shared with 0x3d600) 367 with the reference, 370 without: the helper boundary changes nothing. Reading: retail
// pushes the sign-extended index (`movsx eax, si` kept at [esp+0x3c]) at 0x4d9c0, 0x4d640 and 0x4d720, whose retail
// bodies read it back as a short (`movsx esi, word ptr [esp+N]`), while 0x44940 gets the raw `sar`'d word in ESI; the
// three closing calls take the entry lookup's extended value. Body unchanged.
// M3 lane GB r68 (26 compiled trials across 3 batches, fast with 0x4daa0/0x3bea0/0x4d720/0x449e0/0x4dc60/0x4d640/0x4d9c0
// all MATCH; plain confirmed with flippers 0x185be0/0x1c4590/0x24cf66 MATCH; control 370 at 1418/1418 B, al=246, mk=166):
// KEPT 370 -> 352 plain (-18, 1418/1418 B, al=204, mk=138): typed s_primitive_*_4d0b0 records matching 0x4dc60's layout,
// shared two-site `primitive_mask_get` inline helper (size before buffer test, local NULL result; matches 25 consecutive
// arm-1 instructions verbatim), uniform direct `group_mappings`/`section_mappings` field reads in arms 2 and 3, and
// `long const &bitmap_tag` in the compound walk. Other trials (fast, 7/7 peers MATCH): raw-byte two-site mask helper 365
// (al=210, mk=144), + `long const &bitmap_tag` 362 (al=208, mk=143), + bit20 + direct shader 390 (al=184, mk=130), +
// arm-2 table indexing / arm-3 pointer 349 (al=201, mk=137) / 346 with `long const &` (al=199, mk=136; asymmetric across
// arms 2/3, not kept), uniform table indexing with locals 389/390, uniform pointers 365 (typed 362); typed mask helper
// with `size` inside `if (buffer->flags & 1)` 452..463 (1370..1379 B); mask+stream two-site helper 577 (1256 B); clean
// GA r47 subset (mask helper + btag_ref + bit20 + direct shader + definition first + short part_index + entry_index +
// visible_entry_geometry) 384 (1418 B, +0x47, al=134, mk=88); `mask_data` local in filtered/0x4daa0 380; no `record`
// local 370; typed `s_4d0b0_record` + btag_ref 367; `prefetch_count` local + btag_ref 367; `entry->unknown00` cached 434
// (1435 B); `entry->flags` cached 464 (1367 B); mode-5 direct model/key without locals 346 (al=237, mk=165; re-reads
// entry->unknown10 twice where retail caches it, not kept).
// GA r73 (23 compiled untried fast trials on the 352 base + plain confirm across all 40 file/peer/flipper targets, all
// 37 matched peers and 0x185be0/0x1c4590/0x24cf66 MATCH; control 352 at 1418/1418 B, al=292, mk=86): KEPT 352 -> 290
// plain (-62, 1418/1418 B, al=257, mk=73): `(bool)((... >> 20) & 1)` (alone 336) + direct shader read inside
// `function_1caa0(...)` (alone 352, al=269, mk=80). Other trials on 352: typed `s_1c8c0_stream *` 352; inverted
// `primitive_mask_get` 452 (1379 B); `short part_index` + `visible_entry_geometry` 394 (1398 B), + bit20/shader 396
// (al=209, mk=61), + definition first 379 (al=194, mk=46); `long entry_index` 434 (1402 B); `0x1caa0`-order prefetches
// 348, + bit20/shader 286 (al=253, mk=73; -4 prefetch statement order, not kept); `!compound`-first mode 3/5 352;
// uniform direct texture-first mappings 359, pointer texture-first 414, `const &` bitmap-first 362 / texture-first 414.
// On 290: `short part_index` alone 419; `visible_entry_geometry` alone 434 (mk=60); definition first alone 397 (mk=64);
// `entry->tag == NONE` first in mode 3 298; `texture` declared before `bitmap` 290; direct texture-first 297; typed
// 12-byte bitmap-ref struct 299. Still BLOCKED-BY 0x449e0's per-site expansion and the unread byte at [esp+0x58].
// M3 lane 15 r196 (fast screens with 0x4daa0, 0x41490 and 0x41040 MATCH; control 290): the record pointer named at the
// top 290; the top byte masked with 0xff 290; the compound flag through TEST_FIELD_BIT 290; the filtered terms compared
// with zero 290; the mask and stream declared separately 290 (the same code each). Round GA r47's byte match still needs
// its three steering pieces (a `__forceinline` copy of 0x449e0, an unread parameter on 0x4d720, a redundant store).
// M3 lane 7 r275 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH; control
// 290): the packed word read through its own address for the three decodes 290 (same code); the second mask arm's
// texture read ahead of its bitmap with the bitmap published ahead of the texture call 421 (1430 B, a diagnostic: the
// order of that publication against the call is behaviour); the constant-initialised extra, mask and stream pointers
// declared at the top 396 (1427 B); the compound flag read right after the definition lookup 398 (1398 B); the
// definition pointer as a pointer to const 290 (same code). Reading: retail keeps the mask arm's bitmap in EBX across
// the texture call and stores the unread byte 1 into packed's home right after that call; ours spills the bitmap.
// Body unchanged; still BLOCKED-BY 0x449e0's per-site expansion and the unread byte.
// M3 lane 5 r296 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH; control
// 290 at 1418 B): the geometry through the existing out-of-line 0x449e0 with a false load flag 545 (1288 B); the entry
// index decoded from the packed word at each use 399; the compound walk's bitmap tag as a plain long 299; the 0x100000
// test as a plain mask 352; the instance test as a plain 0x1000 mask 393. Reading: retail reloads the mode into EDI
// from its home just before the 0x4d720 call although 0x4daa0 keeps EDI, as round GA r47's dropped flag argument to
// 0x4d720 would leave it. Body unchanged.
// M3 lane 8 r284 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH; control
// 290 at 1418 B). A forced-ranking search on this body (10 compiles) found nothing below 290: the first difference is
// in the scheduler's first region (retail reads the tag and the definition ahead of the packed decode). Forms: the index
// decoded with an unsigned shift 290 (same code); the override block storing `second` ahead of the tag 290 (same
// code); the entry bound by reference first 290 (same code); the top byte decoded after the tag store 396; the part
// index read from the packed word at its one use (no local) 288, with the top byte decoded ahead of the index 288,
// with a `(short)` cast at that use 288, as `(byte)packed` 401. Reading: retail reloads the mode before 0x4d720 and
// keeps two stores (0, then 1 after the palette call) to an unread byte, the shape a call argument dropped late at
// link time leaves; no allowed form gives it. Body unchanged.
// M3 lane GD r17 (14 fast trials with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH each
// run; control 290 at 1418/1418 B, al 180, mk 79): per-path `bitmap`/`texture` NONE (no top init) 409 (1402 B, al 169,
// mk 76); arm-1 `bitmap = NONE` inside 423 (1401 B, al 162, mk 70); `else { byte *structure = (byte *)g_4e0348; ... }`
// geometry 395 (1400 B, al 175, mk 64), with `geometry = NULL` 395 (same), with shared `section` 408 (1398 B, al 163,
// mk 73); hoisted `data` pointer once in mode 3 436 (1398 B); typed `mapping` pointer in arms 2 and 3 390 (1418 B);
// `!compound` ahead of `(entry->unknown00 >> 29) != 3` 290 (al 184, mk 85); `byte part_index` + `signed char value` 401;
// `short part_index = (byte)(packed & 0xff)` 408 (1398 B, al 171, mk 69); compound inner `bitmaps` pointer 423 (1406 B);
// `strip`/`filtered` inlined into `function_4daa0` 290 (same code); per-path NONE + `structure` geometry 432 (1398 B,
// al 166, mk 63); per-path NONE + `short part_index` 428 (1386 B, al 163, mk 69). Fixing the `bitmap` spill and
// `g_4e0348` reload shrinks the body 16-20 B below retail's 1418 B (matching the missing unread byte and `0x4d720` mode
// reload), breaking lockstep alignment despite cutting masked diffs to 63. Body unchanged at 290.
// M3 lane GC r18 (15 compiled untried fast trials across 2 batches with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60,
// 0x4d640 and 0x4d9c0 MATCH each run; control 290 at 1418/1418 B, +0x4, al=147, mk=46; body unchanged): `packed`
// bitfield struct view, `primitive_mask_get` local `byte flags`, hoisted `data->buffers`, `TEST_FIELD_BIT(buffer->flags
// & 1)`, compound walk without `continue` + outer `j`, nested `if (mode == 3)`, inline `(packed & 0xff)` + mask
// `flags`/`buffers`, single-exit `if (!((entry->unknown00 & 0x4000) && mode == 16))`, nested `if (mode == 5)` +
// `texture` declared before `bitmap`, and nested mode 18/19 override check all tie 290 (`al=147, mk=46`). `entry->tag
// == NONE` first in mode 3 298 (`al=176, mk=76`); `s_primitive_mapping_4d0b0 const *mapping` (arm-2 texture-first) 390
// (`al=148, mk=46`); two-site `primitive_mapping_get` helper 390 (`al=148, mk=46`); `word part_index` + `char value`
// 419 (`1418 B, al=136, mk=48`); `long` prefetch counter 445 (`1390 B, al=178, mk=50`). Still BLOCKED-BY 0x449e0's
// per-site expansion and the unread byte at [esp+0x58].
// M3 lane 5 r300 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH each run;
// control 290 at 1418 B). Retail ends with `ret 0x1c`, so all seven parameters stay (none is dropped). Forms: the
// existing out-of-line marker taken off 0x449e0's four declarations with the geometry through a call to it 438 (1398 B; 0x44ac0
// and 0x3fdf0 then expand it too and lose their match), the call alone 545 (1288 B); the top byte read at its one
// use in the 0x4d9c0 call (no local) 432 (1401 B); the compound flag through TEST_FIELD_BIT 290, as an implicit bool
// conversion 290 (same code each), as a byte 317 (1419 B); the tag published ahead of the packed decode 290 (same
// code). Body unchanged; still BLOCKED-BY 0x449e0's per-site expansion and the unread byte.
// M3 lane GB r84 (14 compiled untried fast trials with all 14 matched peers 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60,
// 0x4d640, 0x4d9c0, 0x1caa0, 0x1c0d0, 0x4d830, 0x4d7c0, 0x44940, 0x15c90 and 0x12ccf0 MATCH each run; control 290 at
// 1418/1418 B, +0x4; body unchanged): typed `mode == 5` model struct, `0x44940` `TEST_FIELD_BIT((entry->unknown00 >> 12)
// & 1)`, `0x16e330`-style typed compound structs with outer `i, j`, and typed `s_1c8c0_stream *` for `extra`/`mask`/`stream`
// all 290 (same code); `word i` prefetch loop 291; `filtered` before `strip` 318; geometry `!(entry->unknown00 & 0x1000)`
// 393; cached compound loop counts 402 (1404 B); `long value = packed >> 24` 402; mode 3 grouped by `entry->tag == NONE`
// 417 (1421 B); geometry `entry->tag == NONE` first 436 (1398 B); `primitive_mask_get` using matched 0x4dc60's `word const
// *count` + typed `s_primitive_header_4d0b0` (size outside or inside `flags & 1`) 452/452 (1379 B; combined with inline
// `packed & 0xff`, `0x44940` `TEST_FIELD_BIT` and `s_1c8c0_stream *` 450). Still BLOCKED-BY 0x449e0's per-site expansion
// and the unread byte at [esp+0x58].
// M3 lane GD r25 (15 compiled untried fast trials with all 14 matched peers 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60,
// 0x4d640, 0x4d9c0, 0x1caa0, 0x1c0d0, 0x4d830, 0x4d7c0, 0x44940, 0x15c90 and 0x12ccf0 MATCH each run; control 290 at
// 1418/1418 B, +0x4, al=261, mk=77; body unchanged): `short bitmap`/`signed char texture` (and both mixed widths),
// `signed char value`, `long part_index = (byte)packed`, `__forceinline primitive_mask_get`, `!TEST_FIELD_BIT((part[2]
// >> 3) & 1)` on `strip`, `!TEST_FIELD_BIT((definition[0x16] >> 2) & 1)` on override, and `prefetch_base = geometry +
// 0x3c` pointer all tie 290 (same code). `definition` first + `short part_index = (short)(packed & 0xff)` 411 (1418 B,
// al=234, mk=70); `TEST_FIELD_BIT((entry->unknown00 >> 6) & 1)` on `filtered` 298 (1418 B, al=260, mk=76); 2-use
// `mask_data` local on 290 301 (1418 B); `short i, j` in compound walk 411 (1397 B); `primitive_mask_get` ternary
// group/size 477 (1349 B) and typed `s_primitive_mask_header_4d0b0` returning `s_1c8c0_stream *` 452 (1379 B). Still
// BLOCKED-BY 0x449e0's per-site expansion and the unread byte at [esp+0x58].
// M3 lane GD r27 (24 compiled untried fast trials across 3 batches with all 14 matched peers MATCH each run; control
// 290 at 1418/1418 B, +0x4, al=431, mk=87; body unchanged): `function_1caa0`-order and retail-order 6 prefetches 290
// each; typed 12-byte bitmap ref struct with `long const &` 290, with `long` 299; `texture` before `bitmap` in mode 3
// 297 (with 1caa0 prefetches 297); Arm-1 `bitmap = NONE` 423 (1401 B, mk=74); shared-tail `else` geometry 408 (1398 B,
// mk=84); `primitive_mask_get` `word const *count` keeping `void *` 452 (1379 B); `definition` first alone 397 (1418 B,
// mk=78; + prefetches 398); `long entry_index = index` for `entry` and tail calls alone 435 (1402 B, mk=74; + prefetches
// 435, + Arm-1 NONE 437 mk=56); `definition` first + `short part_index` + `entry_index` 414 (1402 B, mk=38; + prefetches
// 414; + shared geometry + mode3 393; + Arm-1 NONE + typed refs 421 mk=37, without shared geometry 431 at 1386 B, mk=20);
// `definition` first + `long index` everywhere 393, + `entry_index` at all 4 calls 436 (1398 B), + `entry_index` on
// `entry` only 397. NOT kept (combination whose parts alone regress and mixed short/long index copy): `definition` first
// + `long part_index` + `entry_index` on `entry` and the 3 tail calls 254 (1418/1418 B, 420/420 insns, +0x7, mk=74,
// recovers `mov edi, [esp+0x50]` before 0x4d720; + 1caa0 prefetches 251). Still BLOCKED-BY 0x449e0 and [esp+0x58].
// M3 lane 7 r283 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH each run;
// control 290 at 1418/1418 B, 77 rows with registers and offsets masked). Forms on this body: the compound flag read
// right after the definition, ahead of the tag store, 398 (1398 B); the entry pointer formed ahead of the override
// block 437 (1398 B); `extra`, `mask` and `stream` declared together ahead of the mode-5 block 414 (1430 B); the mode-5
// test with `!compound` ahead of the entry's tag 290 (same code). Lane GA r56's part index read at its one use (no
// local) re-measured 288 in the fast screen, the fast check and the plain check (this file's 32 functions and 14 peers
// otherwise as before), under the keep bar, so not kept. On that 288 form: the definition read first 398; the tag
// stored ahead of the packed decode 288; `!compound` ahead of the mode-3 type test 288; the entry pointer formed ahead
// of the override block 437 (1398 B); the compound flag ahead of the tag store 398 (1398 B). Retail decodes the part
// index at the top, zero-extended from the low byte and kept in a frame slot; the unread byte at [esp+0x58] is still
// the cause above. Body unchanged.
// M3 lane 8 r291 (H2M_FAST with 0x4daa0, 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640 and 0x4d9c0, all MATCH each run;
// control 290 at 1418/1418 B). Forms: the early return tested as `mode == 16` ahead of the 0x4000 bit 436 (1398 B);
// the part index as `(byte)packed & 0xff` 408 (1400 B); the top byte decoded first 396; the index decoded first 290
// (same code); the part index as a `dword` 290 (same code); the definition looked up with a `(word)` cast on the tag
// 407 (1401 B). Reading: retail zero-extends the part index from AL (`xor ecx,ecx; mov cl,al`, then `and ecx,0xff`)
// after forming the definition pointer and gives the top byte its own byte cell. Body unchanged.
// M3 lane 5 r305 (fast screen with the 14 matched peers above and 0x4cbf0, all as before each run; control 290 at
// 1418 B, aligned 147, 74 rows with registers and offsets masked; 30 screens, body unchanged). Diagnostics on the
// unread byte, all restored. The flag as a third, never-read bool parameter of 0x4d720 (0x4d720 still matches; a
// steering form by earlier review) and nothing else 415 (1430 B, aligned 132); with the definition read first, the
// short part index and a long copy of the index for the entry lookup and the three closing calls 409 (1404 B, aligned
// 81, masked 21); with the geometry through the shared header helper visible_entry_geometry on that copy as well 352
// at retail's 1418 B (aligned 79, masked 20): every frame cell is then retail's without a private copy of 0x449e0's
// lookup. On that form: NONE written again after the first mask arm's 0x4dc60 call 323 (1402 B, aligned 53, masked
// 11: the two mapping arms merge); that with the third arm's mapping through an element pointer 378 at 1418 B (aligned
// 43, masked 8, the closest: what is left is the head's three registers, the entry's first word re-read, the texture
// read order of the mapping arms and one prefetch); the second arm's texture read first as well 379; the 0x4000 test
// through the table ahead of the entry pointer 352 (same rows); the tag stored first 362; the flag declared at the
// top 372 (aligned 121); the top byte decoded ahead of the index 375 (first difference +0x26: tag EDX, table EBX and
// part index ECX as retail, but the index copy is then scheduled after the top byte).
// The head: retail keeps the entry's first word in ECX from the 0x4000 test to the instance test (an indexed read,
// `test ch, 0x40`, the entry pointer by `lea`, then `shr ecx, 0xc; test cl, 1` in the else arm). With this body's
// lookup and a bool for the instance bit set ahead of the early return the first 0x78 bytes are retail's (350,
// aligned 59, the bit computed early); with the word in a dword local for both tests the entry rows are retail's but
// the tag takes ECX and the word EDX (399 at 1422 B, aligned 76, masked 16; six declaration orders and spellings of
// that local give the same code), and with a long part index 263 at 1421 B (aligned 128). The existing 0x449e0 called
// here with its out-of-line marker off (0x44ac0 and 0x3fdf0 then expand it too) 418 (1431 B): its address-taken
// instance parameter computes the bit early, so the shared header helper is the closer form.
// HELD lead, not kept: the 378 form needs the unread parameter on 0x4d720 and the repeated NONE store, both steering
// forms. Still BLOCKED-BY 0x449e0's per-site expansion and the unread byte at [esp+0x58], whose consumer is 0x4d720.
// M3 lane 16 r249 (fast screens with the 14 peers above, 0x4d830, 0x4d7c0 and 0x44940; control 290 at 1418 B, aligned
// 180, masked 79; body unchanged). Lane 5's held 378 form rebuilt (aligned 49, masked 11 here). New cause for its
// prefetch residual: the six pointer prefetches come out with the fourth loaded pointer moved up to second place, so
// retail's emitted order (selection, mask, part, geometry, extra, stream) needs the statements in the order of the
// 0x1caa0 call's arguments: selection, part, geometry, extra, mask, stream. On the held form that gives retail's
// prefetch rows exactly (379, aligned 44); five other orders confirm the rule (378 to 379, aligned 48 to 52). On
// this body the same order is 286 (aligned 176), with geometry and mask or extra swapped 287 and 288; with the part
// index read at its one use as well 284, with the first mapping arm's texture read first 286: under the keep bar,
// not kept. On the held form with that order, the mapping arms: the first arm through an element pointer, texture
// first 379 (aligned 44, masked 10: the second arm's rows are then retail's but for the texture's register), bitmap
// first 379, indexed with texture first 379; any of them with the second arm indexed 323 at 1402 B (the two arms
// merge). What is left on the held form is one cause: retail keeps the entry's first word in ECX from the 0x4000
// test to the instance test, which is the argument of the expanded 0x449e0, so the tag takes EDX, the table EBX,
// the part index ECX, and the texture EDX one scratch step later. HELD lead, not kept (the unread parameter on
// 0x4d720 and the repeated NONE store are steering forms). Still BLOCKED-BY 0x449e0's per-site expansion.
// M3 lane GC r39 (32 compiled untried fast trials across 2 batches; all 14 matched peers MATCH every run; control 290 at
// 1418/1418 B, +0x4, fr 0x30, al 188, mk 77; plain confirmed 265 across all 32 file functions + 14 peers + 5 flippers, 0 lost).
// HELD lead 290 -> 265 (-25, exact 1418/1418 B, fr 0x30, al 154, mk 66): matched 0x44c90's entry_flags + structure geometry block
// (`dword entry_flags = g_4ba138[index].unknown00; s_44940_entry *entry = &g_4ba138[index];` + `else { byte *structure = (byte *)g_4e0348; ... }`
// keeping `TEST_FIELD_BIT`; same 265 with `(byte)` cast or 0x44c90 inner locals). Ablations: `entry_flags` alone without `structure` 290
// (al 188, mk 77; matches `mov/lea`), `structure` alone without `entry_flags` (or `entry` before `entry_flags`) 395 at 1400 B (al 151, mk 64:
// 4 B shorter `add/mov` crosses loop pad boundary). Other untried trials on HEAD: `entry_flags` for all reads 437 (1434 B, fr 0x34),
// `entry_flags` + 1caa0 prefetches 286, + def first 286 (al 173, mk 67), + short byte part 405, + inline part + prefetches 284,
// + typed bitmap index 286 (alone 290), + mode5 count local 290; mode3 `g_485a60` top 405, texture in arms 402 (+ entry_flags 423),
// mapping ref bitmap/texture first 390/414. Follow-ups on 265: `entry_flags` in 0x44940 286 (al 136), else-first geometry 391,
// 1caa0 prefetch order 261 (al 152, statement order, not kept), inline part 264 (+ prefetches 260, al 155, not kept), def first 385
// (+ prefetches 385), value first 397, short part 436 (mk 59), `long entry_index` for entry/tail calls 447 (1388 B, mk 58; + def first 433, mk 47).
// Still differs: head decode/store order, 0x449e0's per-site expansion, unread byte at [esp+0x58], and 0x4d720's mode reload.
// HELD by machine 3 (r39 review): the 265 body is a copy, in this function, of the geometry lookup that 0x44c90 reaches
// through the existing `visible_entry_geometry(entry, entry_flags)` in unknown_044720.cpp; a per-site copy of an inline
// helper is not kept. Lead: read `entry_flags` first and call that helper, made reachable from this file. Body unchanged.
// M3 lane 16 r251 (fast screens with the 14 peers above, 0x4cbf0 and the users of the helper and of 0x449e0: 0x44c90,
// 0x45560, 0x41040, 0x44e90, 0x458d0, 0x45a80, 0x40e30, 0x44ac0, 0x3fdf0, 0x402b0 and 0x2cbf0; control 290 at 1418 B,
// aligned 180, masked 79). Kept: r39's lead. The two-argument visible_entry_geometry moved to the shared header with
// its body unchanged (290, same code; 0x44c90 and 0x45560 still match) and called here with `dword entry_flags =
// g_4ba138[index].unknown00;` read ahead of the entry pointer and used by the 0x4000 test as well: 265 in the fast
// screen, the fast check and the plain check (91 functions listed: this file's 32, the 43 of the three other files
// that include the header, the peers and the three layout flippers; 87 match, 0x4cbf0 305, 0x4b5d0 74 and 0x185be0 2
// as before). Other spellings: the helper's second argument as `entry->unknown00` 395 (1400 B); `entry_flags` used by
// the helper only 305; the 0x44940 argument from `entry_flags` too 286; the word read as `entry->unknown00` after the
// entry pointer 395 (1400 B). 0x449e0 itself, diagnostics, all restored: called here with its out-of-line marker
// dropped 438 at 1398 B (it expands with the instance bit computed early, for its address-taken parameter, and
// 0x44ac0 and 0x3fdf0 expand it too, 282 and 488); with the marker kept 565 at 1270 B (a call); with the marker
// dropped and the `false` of 0x44ac0 and 0x3fdf0 passed through a local, those two are calls again and match (so do
// 0x402b0, 0x2cbf0 and 0x449e0) while it still expands here (438): the per-site expansion needs no marker, only
// non-literal arguments at the two sites retail keeps as calls (one-use locals there: a lead, not kept). 0x449e0
// declared (index, load, instance) with the instance read directly: itself, 0x44ac0, 0x3fdf0 and 0x402b0 match and
// its expansion here is the helper form's code exactly (265), but 0x2cbf0 is 75 (retail evaluates the load test
// ahead of the instance bit there), so the declared order stays (index, instance, load). Still differs: the head's
// decode and store order, the long copy of the index kept in the frame, the geometry kept in a frame cell, and the
// unread byte at [esp+0x58] (cleared after the entry pointer is formed, set after the 0x15c90 call).
// Still BLOCKED-BY 0x449e0's per-site expansion: its parameter's address is what computes the bit early.
// M3 lane GA r111 (25 compiled untried fast trials across 2 batches on the 265 base with all 14 matched peers 0x4daa0,
// 0x3bea0, 0x4d720, 0x449e0, 0x4dc60, 0x4d640, 0x4d9c0, 0x1caa0, 0x1c0d0, 0x4d830, 0x4d7c0, 0x44940, 0x15c90 and
// 0x12ccf0 MATCH every run, 0 caveats; control 265 at 1418/1418 B, +0x4, fr 0x30; body unchanged): `entry` formed after
// the mode-16 guard, single-exit `!((entry_flags & 0x4000) && mode == 16)`, typed 12-byte bitmap-ref struct with `long
// const &`, compound outer `i, j` without `continue`, nested `mode == 18 || mode == 19` override, typed `s_1c8c0_stream *`
// locals, `long entry_flags`, and arm-2 direct texture-first all tie 265 (same code except arm-2 texture-first swapping
// eax/ecx on texture); bitfield-unpacked `packed` struct 272 (1418 B); uniform direct texture-first 375 (1418 B);
// `entry_flags` in tail `strip`/`filtered` 377 (fr 0x34); two-use `byte definition_flags = definition[0x16]` 380;
// `long value` 396 (1399 B); `TEST_FIELD_BIT((entry_flags >> 14) & 1)` 397; `byte part_index` 398 (1398 B); `entry_flags`
// in mode 3 402 (1418 B); uniform `s_primitive_mapping_4d0b0 const *` bitmap-first 407 / texture-first 421 (1398 B);
// `definition` first + `short part_index` 411 (1398 B); `entry->tag == NONE` first in mode 3 411; per-path `bitmap = NONE`
// / both NONE 433/433 (1398 B); `long index` 433 (1398 B); `prefetch_base` pointer 435 (1399 B); `mode == 16` first in
// guard 437 (1398 B). Still BLOCKED-BY 0x449e0's per-site expansion and the unread byte at [esp+0x58].
// M3 lane 2 r211 (38 fast screens with the 14 matched peers above, 0x4cbf0, 0x44c90 and 0x45560, all as before in
// every run; control 265 at 1418/1418 B, +0x4, 144 lines apart by a masked line alignment; body unchanged). Cause
// tried: the earlier held form rebuilt on today's body, whose `entry_flags` read once and passed to the shared
// geometry helper (r251) had not been combined with it.
// HELD byte match, not kept (the fast screen, the fast check and a plain check of this function with those 17
// others, every other one unchanged): the definition read ahead of the packed decode, `short part_index =
// (short)(packed & 0xff)`, `long entry_index = index` for the entry lookup and the 0x4d9c0, 0x4d640 and 0x4d720
// calls, a bool set false after the entry pointer is formed and true after the 0x15c90 call and passed as a third,
// never-read parameter of 0x4d720, `bitmap = NONE` written again after the first mask arm's 0x4dc60 call, both
// mapping arms through an element pointer with the texture read ahead of the bitmap, and the six pointer prefetches
// in the order of the 0x1caa0 call's arguments. Two of those are forms the review reverts (the never-read
// parameter, by the earlier review of this function, and the repeated NONE store, which writes the value the local
// already holds), so the body stays and the diff is saved as this round's held patch for the coordinator's ruling.
// Steps to it, each on the form before: those pieces without the repeated store and with main's two mapping arms
// (indexed, bitmap first) 263 (+0x1da: the whole head is retail's; aligned 46); the repeated store 296 (1402 B, the
// two mapping arms merge; aligned 21); the third arm through an element pointer 16 (1418 B, aligned 10); the
// prefetch order 11 (aligned 6); then the arms' read order: second arm texture first with the third bitmap first
// 182 (aligned 7), both through pointers bitmap first 11, second bitmap first with the third texture first 12, both
// texture first MATCH (the second arm indexed or through a pointer alike).
// One piece taken back out of the match, each alone: main's prefetch order 5; the definition after the decode 428
// (1402 B); the long part index 416; no long index copy 391; the third arm indexed 296 (1402 B); the flag declared
// after the early return 98; the flag set but passed nowhere 419 (1402 B: its stores fold away); no repeated store
// 276 (1402 B, aligned 46: the bitmap takes a frame cell and the two mapping arms merge).
// The flag's callee is not fixed by the bytes: as a fourth, never-read parameter of 0x4d640 in place of 0x4d720's
// third the function matches as well (0x4d640 and 0x4d720 both still match), so the mode reload ahead of the
// 0x4d720 call is not evidence for that callee.
// Spellings of the second NONE that repeat nothing, on the match form without it (none matches): no initialiser on
// bitmap and NONE assigned on each path that needs it (after the first arm's calls, in an else of its type test,
// in a closing else) 214 with both arms texture first (1402 B, aligned 11: the first arm is retail's, with `mov
// ebx, -1` after the call, but the two mapping arms merge into one tail), the same with the second arm through a
// pointer; 182 with the third arm bitmap first (1418 B, aligned 7: the texture takes ECX); 12 with the second arm
// bitmap first; 296 with the third arm indexed, either read order (1402 B, aligned 17); NONE assigned once after
// the type test instead 292 (1402 B, aligned 32); texture without an initialiser as well, NONE written to both on
// every path 214 / 12 / 182 / 11 for both texture first, second bitmap first, third bitmap first, both bitmap
// first; the no-group side with NONE as a default ahead of its tag test 214; bitmap written ahead of texture on
// the NONE paths 214; texture declared first 214; the type-2 case tested first 214 (the last four are the first
// 214's code). Reading: when every path writes the bitmap the compiler merges the two mapping arms' equal tails;
// only the initialiser kept with NONE stored again in the first arm leaves them apart with the texture in EDX, so
// retail's source most likely had that second store. 0x449e0's per-site expansion is no longer a blocker (the
// shared helper on the entry's first word read once gives retail's rows); what is left is the unread byte's
// consumer and the second NONE store.
// M3 lane GD r55 (23 untried compiled fast trials + 1 repro across 2 batches with all 16 matched peers
// 0x4daa0/0x3bea0/0x4d720/0x449e0/0x4dc60/0x4d640/0x4d9c0/0x1caa0/0x1c0d0/0x4d830/0x4d7c0/0x44940/0x15c90/0x12ccf0/
// 0x44c90/0x45560 MATCH and 0x4cbf0=305 throughout; control 265 at 1418/1418 B, +0x4; body unchanged): on clean HEAD
// (no unread parameter, no repeated NONE store): `definition` first + `long entry_index` 433 (1399 B; + `0x1caa0`
// prefetch order 433; + `short part_index` 421 at 1402 B; + pointer mappings texture-first 397 at 1406 B); adding
// `if (texture != NONE)` inside both mapping arms with per-path `bitmap = NONE` 390 (1418 B), direct `g_485a60` per
// path 406 (1418 B), deferred `s_primitive_mapping_4d0b0 *mapping = NULL` 417 (1406 B), Arm 2 direct + Arm 3 pointer
// 425 (1399 B), a two-caller inline stream-lookup helper (`is_group` false/true) 497 (1488 B; on exact 265 head 504 at
// 1478 B), and exact 265 head + `if (texture != NONE)` inside arms 420 (1432 B). On the held byte match (reproduced at
// 0 diffs) removing the repeated Arm-1 `bitmap = NONE`: putting `if (texture != NONE)` inside both mapping arms keeps
// Arm 2 and Arm 3 separate without tail-merging their mapping reads: with single `bitmap = NONE` after the type-2
// check (`80` at 1418/1418 B, +0x1e8: Arm 2 jumps forward to Arm 3's merged `0x15c90` block and every line outside
// `0x4d2d6..0x4d420` matches, leaving `or ebx, -1` in the closing `else` and `texture` in `ESI` instead of `EDX`),
// with per-branch `bitmap = NONE` 278 (1419 B; Arm 3 bitmap-first 278), with top `bitmap = NONE` kept 256 (1418 B,
// spills `bitmap`); direct `g_485a60` per path 315 (1450 B), deferred `mapping` pointer 277 (1402 B), Arm 3 or Arm 2
// direct with per-path NONE 296/214 (1402 B), a file-local mapping-apply helper 378 (1514 B), and a two-caller inline
// stream-lookup helper writing both/bitmap/`noinit` 500/500/501 (1504/1504/1490 B). Body unchanged at 265.
// M3 lane 3 r370 (fast screen with 0x4daa0, 0x4d720 and 0x4d640, all MATCH each run; control 265, every row shifted
// by the frame cell retail gives the unread flag byte in the packed argument's dead home). Forms: the definition
// looked up ahead of the packed decode 385; the tag store ahead of the decode 265 (same code); the index decoded
// first 265 (same code); the compound flag read ahead of the mode 18/19 test 307; the entry pointer formed first with
// its flags read through it 395 (1400 B). Body unchanged.
// M3 lane GB r119 (20 untried compiled fast trials across 2 batches with all 16 matched peers 0x4daa0, 0x3bea0,
// 0x4d720, 0x449e0, 0x4dc60, 0x4d640, 0x4d9c0, 0x1caa0, 0x1c0d0, 0x4d830, 0x4d7c0, 0x44940, 0x15c90, 0x12ccf0,
// 0x44c90 and 0x45560 MATCH and 0 caveats on 0x4d0b0; control 265 at 1418/1418 B, +0x4, fr=0x30, al=155, mk=66; body
// unchanged): typed geometry/part views, typed record/shader views, mode-3 `dword` type local, hoisted buffers/byte
// flags/typed mask-header struct in `primitive_mask_get`, mode-5 local for the tag, hoisted prefetch count, nested
// mode-16 guard, typed array indexing in compound inner loop, and `second = 0` before `tag` in override all tie 265
// (1418 B, mk=66..68); `TEST_FIELD_BIT((entry->unknown00 >> 6) & 1)` on `filtered` 273 (1418 B, al=154, mk=65);
// two-use tail subpart-mask pointer 276 (1418 B, mk=74); plain `& 0x200` on `strip` 294 (1418 B, mk=74); bare `short
// part_index` 404 (1398 B, al=141); mode-3 outer `entry->tag != NONE` 404 (1398 B); mode-3 per-path `bitmap`/`texture`
// without top init via pointer 409 (1402 B, al=149, mk=63), direct 433 (1398 B, al=143, mk=62), and `short`/`signed
// char` 430 (1398 B, mk=69); mode-3 `dword` flags local 464 (1366 B). Still BLOCKED-BY the unread byte at [esp+0x58]
// (held unread parameter on 0x4d720/0x4d640).
// M3 lane 13 r218 (fast with 15 of the matched peers, 0x4daa0 to 0x44c90 as above, all MATCH each run; control 265 at
// 1418 B, +0x4, aligned 67 with registers and slots masked): the mode-3 group index named once (`long group =
// (entry->flags >> 18) & 0x7ff;`, six uses) 454 (1366 B), the section index named once (three uses) 427 (1398 B),
// both 493 (1334 B): retail decodes both again at each use; the 0x44940 argument through `entry_flags` 286, every
// first-word read through `entry_flags` 386 (1433 B). Body unchanged.
// M3 lane 7 r292 (fast screens; control 265 at 1418/1418 B; 120 rows differ once aligned with stack offsets
// masked, 39 with registers masked too): both indexed mapping arms reading the texture first 375 (1418 B); mask and
// stream declared in two statements 265, texture declared ahead of bitmap 265, the packed top byte as `char` 265,
// the compound flag through TEST_FIELD_BIT 265 (the same code each). Reading of the first mask arm: retail keeps
// bitmap in EBX, gives EBX to the mask result inside that arm and sets it to NONE again with `mov ebx, -1` after the
// 0x4dc60 call, where this build keeps bitmap in a frame cell; so that arm ends bitmap's first value in retail's
// source. Body unchanged.
// M3 lane 13 r220 (fast screen with 0x4daa0, 0x4d720, 0x4d640, 0x449e0 and 0x4dc60, MATCH each run; control 265 at
// 1418 B, 178 rows differ once aligned). A forced-ranking search (12 compiles) found no single decision below 265: the
// first difference is in the scheduler's first region (retail loads the tag and the definition ahead of the packed
// decode). Forms: the mode 18/19 override as two nested tests 265 (same code); the early return testing the mode
// first 437 (1398 B); the mode-5 test with the compound flag ahead of the tag 265 (same code); the prefetch counter as
// a long 441 (1391 B); the mask and stream pointers declared beside `extra` 416. Body unchanged.
// Machine 3 (lane 2 r211's form, landed 12-10): MATCH. 0x4d720 takes a third argument, set when the texture call
// runs; the group arm sets bitmap to NONE again after the 0x4dc60 call; the entry index is a long; the mask prefetch
// follows the extra one.
// @retail 0x4d0b0
void __stdcall function_4d0b0(long tag, long first, long second, long mode,
    long fourth, long packed, void *record_address)
{
    byte *definition = g_4e3b44[tag & 0xffff].bytes;
    short part_index = (short)(packed & 0xff);
    short index = (short)(packed >> 8);
    byte value = (byte)(packed >> 24);
    *(long *)(g_485b48 + 8) = tag;
    if ((mode == 18 || mode == 19) && !(definition[0x16] & 4))
    {
        tag = *(long *)(g_485a80 + 0xd0);
        second = 0;
    }
    bool compound = (definition[0x16] & 1) != 0;
    long entry_index = index;
    dword entry_flags = g_4ba138[entry_index].unknown00;
    s_44940_entry *entry = &g_4ba138[entry_index];
    bool texture_applied = false;
    if ((entry_flags & 0x4000) && mode == 16) return;
    byte *geometry = visible_entry_geometry(entry, entry_flags);
    byte *part = *(byte **)(geometry + 4) + part_index * 0x48;
    function_1c0d0(tag, mode);
    function_4d830((s_render_transform_record *)entry);
    function_4d7c0((dword *)entry, (word *)part);
    byte const *selection = (byte const *)function_44940(index, (entry->unknown00 & 0x1000) != 0);
    void *extra = 0;
    if (mode == 5 && entry->tag != NONE && !compound)
    {
        byte *model = g_4e3b44[entry->tag & 0xffff].bytes;
        if (*(long *)(model + 0x74) > 0)
        {
            s_24490_definition *resource = *(s_24490_definition **)(model + 0x78);
            long key = **(long **)entry->unknown10;
            function_024040(key, (s_surface_size const *)resource, entry->flags & 15);
            extra = function_24490(key, resource, ((entry->flags >> 9) & 0x1ff));
        }
    }
    void *mask = 0, *stream = 0;
    if (mode == 3 && (entry->unknown00 >> 29) != 3 && !compound)
    {
        long bitmap = NONE;
        long texture = NONE;
        if (((entry->flags >> 18) & 0x7ff) != 0x7ff)
        {
            if (entry->tag != NONE)
            {
                if ((entry->unknown00 >> 29) != 2)
                {
                    s_primitive_data_4d0b0 *data = *(s_primitive_data_4d0b0 **)((byte *)g_4e0344 + 0x84);
                    mask = primitive_mask_get(data, ((entry->flags >> 18) & 0x7ff), false, ((entry->flags >> 9) & 0x1ff));
                    stream = function_4dc60((s_primitive_definition *)data, ((entry->flags >> 18) & 0x7ff), false, ((entry->flags >> 9) & 0x1ff));
                    bitmap = NONE;
                }
            }
            else
            {
                s_primitive_data_4d0b0 *data = *(s_primitive_data_4d0b0 **)((byte *)g_4e0344 + 0x84);
                mask = primitive_mask_get(data, ((entry->flags >> 18) & 0x7ff), true, NONE);
                stream = function_4dc60((s_primitive_definition *)data, ((entry->flags >> 18) & 0x7ff), true, NONE);
                s_primitive_mapping_4d0b0 *mapping = &data->group_mappings[(entry->flags >> 18) & 0x7ff];
                texture = mapping->texture;
                bitmap = mapping->bitmap;
            }
        }
        else if (entry->tag == NONE)
        {
            s_primitive_data_4d0b0 *data = *(s_primitive_data_4d0b0 **)((byte *)g_4e0344 + 0x84);
            s_primitive_mapping_4d0b0 *mapping = &data->section_mappings[(entry->flags >> 9) & 0x1ff];
            texture = mapping->texture;
            bitmap = mapping->bitmap;
        }
        if (texture != NONE)
        {
            function_015c90(3, texture);
            texture_applied = true;
        }
        g_485a60 = bitmap;
    }
    for (short i = 0; i < *(long *)(geometry + 0x38); ++i)
        _mm_prefetch((char *)(geometry + 0x3c + i * 32), _MM_HINT_T0);
    _mm_prefetch((char *)selection, _MM_HINT_T0);
    _mm_prefetch((char *)part, _MM_HINT_T0);
    _mm_prefetch((char *)geometry, _MM_HINT_T0);
    _mm_prefetch((char *)extra, _MM_HINT_T0);
    _mm_prefetch((char *)mask, _MM_HINT_T0);
    _mm_prefetch((char *)stream, _MM_HINT_T0);
    byte *record = (byte *)record_address;
    if (compound)
    {
        byte *references = *(byte **)(definition + 0x24);
        for (long i = 0; i < *(long *)(references + 4); ++i)
        {
            long const &bitmap_tag = *(long *)(*(byte **)(references + 8) + i * 12);
            if (bitmap_tag == NONE) continue;
            byte *bitmap_definition = g_4e3b44[bitmap_tag & 0xffff].bytes;
            for (long j = 0; j < *(long *)(bitmap_definition + 0x44); ++j)
            {
                s_bitmap_predict_view *bitmap = (s_bitmap_predict_view *)(*(byte **)(bitmap_definition + 0x48) + j * 0x74);
                if (bitmap) bitmap_predict_inline(bitmap, 14);
            }
        }
        if ((bool)((*(dword *)(*(byte **)(record + 0x10) + 0x118) >> 20) & 1))
            function_3bea0();
    }
    if (function_1caa0(*(long *)(*(byte **)(record + 0x10) + 0x100), selection, (word *)part, geometry,
        (s_1c8c0_stream *)extra, (s_1c8c0_stream *)mask, (s_1c8c0_stream *)stream))
    {
        function_4d9c0(part, mode, value, entry_index, tag, second, fourth, record[4]);
        function_4d640(entry_index, mode, compound);
        bool strip = TEST_FIELD_BIT((entry->unknown00 >> 9) & 1) && !(part[2] & 8);
        bool filtered = (entry->unknown00 & 0x40) && *(long *)(entry->unknown10 + 4) && *(long *)(geometry + 8);
        function_4daa0(filtered, strip, (s_4daa0_geometry *)geometry,
            (s_4daa0_part *)part, *(dword **)(entry->unknown10 + 4));
        function_4d720(entry_index, mode, texture_applied);
    }
}

// @flags /O2 /arch:SSE /Gr
/* ITEMS.CPP: the item object type (weapons, equipment and garbage; its
   definition is at 0x467c08) */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "sound_sources.h"
#include "vector_products.h"
#include "bit_vector.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"

/* the item (the object data) */
struct s_item
{
	long definition_index;
	union
	{
		dword object_flags;
		struct { dword : 7; dword object_flag7 : 1; };
	};
	byte unknown008[0x14 - 8];
	long parent_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	byte unknown030[0x64 - 0x30];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown0a0[0xc1 - 0xa0];
	byte flags_c1;
	short location_c2;
	long location_c4;
	long location_c8;
	byte unknown0cc[0x12c - 0xcc];
	union
	{
		byte flags_12c;
		word flags_word;
		struct
		{
			word flag0 : 1;
			word flag1 : 1;
			word flag2 : 1;
			word flag3 : 1;
			word flag4 : 1;
			word flag5 : 1;
			word flag6 : 1;
			word flag7 : 1;
			word : 8;
		};
	};
	short value_12e;
	short bsp_index;
	short surface_index;
	short material_index;
	byte value_136;
	byte value_137;
	byte unknown138[0x13a - 0x138];
	byte value_13a;
	byte unknown13b[0x14c - 0x13b];
	long ignore_object_index;
	long creation_time;
	long unit_index;
	vector3f spin_axis;
	real spin_sine;
	real spin_cosine;
	word flag16c_0 : 1;
	word flag16c_1 : 1;
	word flag16c_2 : 1;
	word flag16c_3 : 1;
	word flag16c_4 : 1;
	word flag16c_5 : 1;
	word flag16c_6 : 1;
	word flag16c_7 : 1;
	word : 8;
};

struct s_item_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_item *item;
};

/* the unit holding an item (a view of the unit) */
struct s_item_unit
{
	byte unknown000[0x13c];
	long player_index;
};

#define ITEM_GET(index) (((s_item_header *)g_4e0300->data)[(index) & 0xffff].item)

void __stdcall function_b9b90(long object_index, bool disable);
point3f *function_b9dd0(long object_index, point3f *result);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// @retail 0x10c850
void function_10c850(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	function_b9b90(item_index, false);
	item->value_13a = 0;
	_ReadWriteBarrier();
	item->flag5 = false;
}

#pragma function(_ReadWriteBarrier)

// @retail 0x10cf50
bool function_10cf50(long item_index)
{
	bool result = false;
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->flag0) && !TEST_FIELD_BIT(item->flag1))
		result = true;
	return result;
}

// @retail 0x10da60
void function_10da60(long item_index, point3f *position)
{
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->flag0))
	{
		s_object_marker marker;

		function_b8d30(item->unit_index, 0x4000095, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		function_b9dd0(item_index, position);
	}
}

static __forceinline void item_vector_scale(vector3f *v, real scale)
{
	v->i *= scale;
	v->j *= scale;
	v->k *= scale;
}

/* normalizes the vector in place and returns its old length (0 when it is
   too short) */
static inline real item_axis_normalize(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);

	if (fabs(length) < 0.0001f)
	{
		length = 0.0f;
	}
	else
	{
		item_vector_scale(v, 1.0f / length);
	}
	return length;
}

// @retail 0x10d5f0
void function_10d5f0(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	vector3f axis = item->angular_velocity;
	real length = item_axis_normalize(&axis);

	if (length > 0.001f && !(item->flags_c1 & 1))
	{
		real angle = length * g_510c54->rate;

		item->flag4 = true;
		/* stored through a pointer: retail sets the flag before the copy */
		vector3f *spin_axis = &item->spin_axis;
		*spin_axis = axis;
		item->spin_sine = (real)sin(angle);
		item->spin_cosine = (real)cos(angle);
	}
	else
	{
		item->flag4 = false;
		/* through a pointer: retail clears the flag before loading the zero */
		real *sine = &item->spin_sine;
		*sine = 0.0f;
		item->spin_cosine = 1.0f;
	}
}

/* a collision result of function_1697c0 (as items read it) */
struct s_collision_result_1697c0
{
	long type;
	byte unknown04[0x24 - 4];
	short unknown24;
	byte unknown26[0x3c - 0x26];
	short surface_index;
	byte unknown3e[0x50 - 0x3e];
	short material_index;
	byte unknown52[0x58 - 0x52];
	byte value_58;
	byte value_59;
	byte unknown5a[2];
};

bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
extern vector3f *g_4687bc;

// @retail 0x10b190
void __stdcall function_10b190(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	if (item->parent_index == NONE && (item->flags_c1 & 1) && TEST_FIELD_BIT(item->flag5) && item->bsp_index != g_4686c4)
	{
		vector3f vector;
		s_collision_result_1697c0 collision;

		vector.i = g_4687bc->i * 0.1f;
		vector.j = g_4687bc->j * 0.1f;
		vector.k = g_4687bc->k * 0.1f;
		collision.unknown24 = NONE;
		if (function_1697c0(0x24909c0d, &item->position, &vector, item->ignore_object_index, NONE, &collision) &&
			(collision.type == 1 || collision.type == 3))
		{
			item->bsp_index = g_4686c4;
			item->surface_index = collision.surface_index;
			item->material_index = collision.material_index;
			item->value_136 = collision.value_58;
			item->value_137 = collision.value_59;
		}
		else
		{
			function_10c850(item_index);
		}
	}
}

void function_10dad0(long item_index);

// @retail 0x10b2c0
bool __stdcall function_10b2c0(long item_index, long a, long b)
{
	s_item *item = ITEM_GET(item_index);

	ITEM_GET(item_index)->object_flags |= 0x1000;
	item->spin_sine = 0.0f;
	item->spin_cosine = 1.0f;
	item->ignore_object_index = NONE;
	item->unit_index = NONE;
	item->spin_axis = *g_4687b0;
	ITEM_GET(item_index)->creation_time = g_510c54->game_time;
	function_10dad0(item_index);
	return true;
}

/* the item object type definition: its datum size, the callbacks it
   dispatches to, and its type list (object, then item) */
struct s_item_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

void function_175f40();
bool __stdcall function_10b4d0(long object_index);
struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;

s_item_type_definition g_467c08 =
{
	"item",
	'item',
	0x16c,
	NONE,
	NONE,
	{
		(void *)function_175f40, (void *)function_175f40, (void *)function_175f40, (void *)function_175f40,
		(void *)function_10b190, NULL, NULL, (void *)function_10b2c0,
		NULL, NULL, NULL, NULL,
		(void *)function_10b4d0
	},
	{ &g_4678e8, &g_467c08 }
};

void function_b7680(long object_index, real scale, real seconds);

struct s_item_definition
{
	byte unknown000[0xbc];
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword : 26;
	byte unknown0c0[4];
	real scale_multiplayer;
	real scale;
	byte unknown0cc[0x114 - 0xcc];
	real delay_lower;
	real delay_upper;
	byte unknown11c[4];
	long effect_tag_index;
};

// @retail 0x10dad0
void function_10dad0(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	real scale = 1.0f;

	if (!TEST_FIELD_BIT(item->flag0))
	{
		s_item_definition *definition = (s_item_definition *)g_4e3b44[item->definition_index & 0xffff].bytes;
		real value = g_4e6948->state == 2 ? definition->scale_multiplayer : definition->scale;

		if (value > 0.0f)
			scale = value < 0.5f ? 0.5f : (value > 3.0f ? 3.0f : value);
	}
	function_b7680(item_index, scale, 0.0f);
}

/* starts an iteration over the items (weapons, equipment and garbage) */
PRIVATE inline void item_iterator_new(s_type_f1af8e *iterator)
{
	iterator->signature = 0x86868686;
	iterator->type_mask = 0x1c;
	iterator->flags = 1;
	iterator->index = 0;
	iterator->object_index = NONE;
}

// @retail 0x10ca00
bool __stdcall function_10ca00(long *item_index)
{
	struct
	{
		s_item *item;
		s_type_f1af8e iterator;
	} iteration;

	bool result = false;

	item_iterator_new(&iteration.iterator);
	while ((iteration.item = (s_item *)function_baeb0(&iteration.iterator)) != NULL)
	{
		if (iteration.item->value_12e > 0)
		{
			*item_index = iteration.iterator.object_index;
			result = true;
			break;
		}
	}
	return result;
}

void function_15e300(long object_index);

static inline bool item_held_by_player(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	bool result = false;
	if (TEST_FIELD_BIT(item->flag0))
		result = ((s_item_unit *)ITEM_GET(item->unit_index))->player_index != NONE;
	return result;
}

// @retail 0x10ccc0
void function_10ccc0(long item_index)
{
	bool held_by_player = item_held_by_player(item_index);
	s_item *item = ITEM_GET(item_index);

	if (held_by_player)
		item->flag3 = true;
	else
		item->flag3 = false;
	if (((1 << ((s_item_header *)g_4e0300->data)[item_index & 0xffff].type) & 4) && TEST_FIELD_BIT(item->flag16c_6))
		function_15e300(item_index);
}

#include "effects.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* function_259d0 (0x259d0) on the first seed of g_4e7408, inlined */
inline real item_real_random_range(real lower, real upper)
{
	dword *seed = &g_4e7408->unknown0;
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return ((upper - lower) * ((real)(*seed >> 16) * (1.0f / 65535.0f)) + lower);
}

// score 2 (was 2): frame 0x14 and retail length agree; the final x87 add
// follows the third owner-field load, where retail puts it before that load.
// Earlier: writing the product before the lower bound fixed the other x87
// scheduling differences.
// Earlier 6 (was 6): the three x87 instructions around the effect call's argument
// pushes are still one slot early here (the fxch st(1) after the first push 0,
// the delay spill before the tag-index load and the fstp st(0) before the push
// eax); this round found no lower form of the argument setup
// Earlier 6 (was 6): the argument setup still keeps the fxch st(1) after the first
// push 0, the delay spill before the tag-index load and the fstp st(0) before the
// push eax; this round added no lower form (the owner's field order, the delay
// expression's spelling and the source permuter leave the three x87
// instructions where they are)
// Earlier 6 (was 6): the effect call's argument setup has three x87
// instructions one slot earlier in ours: the fxch st(1) before the first push 0,
// the delay spill before the tag-index load and the fstp st(0) before the push
// eax; the x87 sequence, the argument registers and the owner struct's stores
// all match
// Product-first range span/sample/offset named subsets 1..7: 2/76/76/61/61/61/61;
// scalar offset accumulator 61. Original range producer and complete body restored;
// frame 0x14 and last add/third owner-field load scheduling remain.
// b14E (11-17) walk against retail, fast build on r847: the body matches retail statement by statement (both ITEM_GET
// reloads, the seed store, the owner stores in the order unknown4/unknown0/unknown8, the 0.0f/NULL pushes). The one
// difference is 0x10d583 `fadd st(1)` (the delay's final add), which retail issues between the c4 field load (0x10d57d)
// and the c2 load `mov cx` (0x10d585); ours issues the c2 load first. Tried, same 2: each field read through
// ITEM_GET(item_index) (the loads fold into one pointer); `owner` declared before `delay` or before `owner_item`;
// `location_c2` as word; the helper returning `lower + span * sample`. Worse: the c2 copy before c4 (5, register
// assignment changes), brace-initialising the owner {c4, c8, c2} (6, c4 loaded first), the helper with a named sample
// local (76, SSE). No behaviour difference found against retail.
// existing full random-range helper with the item seed 76; existing slot sample feeding the product-first
// range 29; existing normalized sample with the explicit seed 29; existing integer draw with the original
// normalization 2; existing object getter for the post-draw owner source 2; existing object getter for both
// independently observed items 2; existing bounds type for the adjacent delay endpoints 2; owner source
// scoped to filling its packet 2. The integer draw, object lookups, bound pair and packet scope preserve the
// same two instructions. The normalized draws move other instructions, and the full range helper grows the
// body. Opening executable source restored.
// Matched in a full build with stand-in SDK headers (was 2): item_real_random_range returns its sum inside one pair
// of parentheses, which puts the delay's last fadd before the field load as in retail.
// @retail 0x10d4e0
void function_10d4e0(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	s_item_definition *definition = (s_item_definition *)g_4e3b44[item->definition_index & 0xffff].bytes;

	if (item->value_12e == 0)
	{
		real delay = item_real_random_range(definition->delay_lower, definition->delay_upper);
		s_item *owner_item = ITEM_GET(item_index);
		s_effect_owner owner;

		owner.unknown4 = owner_item->location_c8;
		owner.unknown0 = owner_item->location_c4;
		owner.unknown8 = owner_item->location_c2;
		function_176780(item_index, &owner, 0.0f, definition->effect_tag_index, 0.0f, NULL, NULL);
		item->value_12e = (short)real_to_long((real)g_510c54->field_2_3 * delay);
	}
}

void function_b9a90(long object_index);
void __stdcall function_bef30(long object_index, long a, long b, long c, bool d);
void function_b8b70(long object_index);
void function_b7300(long object_index);
void __stdcall function_b87b0(long object_index);
void function_b7290(long object_index);
bool function_b9d20(long object_index);

struct s_predicted_resource_block;
struct s_object_list;
extern s_object_list *g_4de2f4;
bool function_16e5e0(s_predicted_resource_block const *block, short mode);
void __stdcall function_b8600(long object_index, long unknown);

// @retail 0x10cdf0
void function_10cdf0(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	if (item->definition_index != NONE)
		function_16e5e0((s_predicted_resource_block *)(g_4e3b44[item->definition_index & 0xffff].bytes + 0xb4), 1);
	item->flag1 = false;
	item = ITEM_GET(object_index);
	item->object_flags &= ~0x80;
	if (!(bool)((item->object_flags >> 8) & 1) && g_4de2f4 && *(byte *)g_4de2f4)
		function_b8600(object_index, 0);
	item = ITEM_GET(object_index);
	if (*(byte *)&item->object_flags & 1)
	{
		item->object_flags &= ~1;
		if (function_b9d20(object_index))
			function_bef30(object_index, 0, 1, 0, false);
		function_b8b70(object_index);
	}
}

/* puts an item in an inventory: detaches it and takes it out of the world */
// @retail 0x10cd50
void function_10cd50(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	if (item->parent_index != NONE)
		function_b9a90(item_index);
	item->flags_12c |= 2;
	item = ITEM_GET(item_index);
	if (!(item->object_flags & 1))
	{
		if (function_b9d20(item_index))
			function_bef30(item_index, 1, 0, 0, false);
		item->object_flags |= 1;
		function_b8b70(item_index);
	}
	item = ITEM_GET(item_index);
	function_b7300(item_index);
	if ((bool)((item->object_flags >> 8) & 1))
		function_b87b0(item_index);
	item->object_flags |= 0x80;
	function_b7290(item_index);
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
struct s_bsp3d;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real function_30bf0(vector3f *vector);
void function_b75a0(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool flag);

static __forceinline void item_cross_product(vector3f const *a, vector3f const *b, vector3f *out)
{
	out->i = a->j * b->k - a->k * b->j;
	out->j = a->k * b->i - a->i * b->k;
	out->k = a->i * b->j - a->j * b->i;
}

// @retail 0x10b360
void function_10b360(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	byte *definition = g_4e3b44[item->definition_index & 0xffff].bytes;
	if (item->parent_index == NONE && !TEST_FIELD_BIT(item->object_flag7) &&
		(definition[0xbc] & 1) && !(fabs(item->up.k - 1.0f) < 0.0001f))
	{
		item->up = *g_4687b0;
		vector3f *up = &item->up;
		vector3f *forward = &item->forward;
		vector3f side;
		item_cross_product(&item->up, &item->forward, &side);
		real forward_k = up->j * side.i - up->i * side.j;
		real forward_j = up->i * side.k - up->k * side.i;
		real forward_i = up->k * side.j - up->j * side.k;
		forward->i = forward_i;
		forward->j = forward_j;
		forward->k = forward_k;
		if (function_30bf0(forward) == 0.0f)
			*forward = *g_4687a8;
		function_b75a0(object_index, &item->position, forward, up, &item->location, false);
	}
}
vector3f *random_unit_vector(dword *seed, vector3f *result);
struct s_location;
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity);

struct s_item_collision_surface
{
	short plane_index;
	byte unknown02[6];
};

struct s_item_collision_data
{
	byte unknown00[0x2c];
	s_item_collision_surface *surfaces;
};

struct s_item_collision_instance
{
	transform4x3f matrix;
	short section_index;
	byte unknown36[0x58 - 0x36];
};

struct s_item_collision_bsp
{
	byte unknown000[0x13c];
	byte *sections;
	byte unknown140[4];
	s_item_collision_instance *instances;
};

static __forceinline void item_support_plane_10cf80(s_item &item, plane3f &plane)
{
	short instance_index = item.surface_index;
	if (instance_index == NONE)
	{
		s_item_collision_data *collision = (s_item_collision_data *)g_4e0340;
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.material_index].plane_index, &plane);
	}
	else
	{
		s_item_collision_bsp *bsp = (s_item_collision_bsp *)g_4e0348;
		s_item_collision_instance const &instance = bsp->instances[instance_index];
		s_item_collision_data *collision = (s_item_collision_data *)(bsp->sections + instance.section_index * 0xc8 + 0x70);
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.material_index].plane_index, &plane);
		matrix_transform_vector(&instance.matrix, &plane.n, &plane.n);
		plane.d = dot3f((vector3f const *)&instance.matrix.position, &plane.n) + instance.matrix.scale * plane.d;
	}
}

// MATCH: machine 3 lane 1 r224's held form. The support-plane query (both arms, the in-place transform and d) is a
// file-local inline helper taking the item and the plane by reference; random_unit_vector takes (seed, result) at its
// definition, every declaration and every call, as retail's call setups show (EAX before EDX); the spin axis goes
// through cross3f and the angular sum through vector3f_add. It was held because the plain check lost layout flippers;
// on batch 582 it loses none (0x24cf66 now matches).
// @retail 0x10cf80
void function_10cf80(vector3f const *impulse, long item_index, bool trigger_effect)
{
	s_item *item = ITEM_GET(item_index);
	if (TEST_FIELD_BIT(item->flag7) || item->parent_index != NONE || (item->flags_12c & 1))
		return;

	if (trigger_effect && g_4e6948->state != 2)
	{
		s_item_definition *definition = (s_item_definition *)g_4e3b44[item->definition_index & 0xffff].bytes;
		if (TEST_FIELD_BIT(definition->flag1))
			function_10d4e0(item_index);
	}

	vector3f spin;
	s_object_marker marker;

	if (TEST_FIELD_BIT(item->flag5))
	{
		if (!(0.0001f > length_sq3f(impulse)))
		{
			if (function_b8d30(item_index, 0xc0000c1, &marker, 1, false))
			{
				plane3f plane;
				item_support_plane_10cf80(*item, plane);
				real distance = plane_distance_to_point(&plane, &marker.matrix.position);
				point3f position;
				point_offset_along_vector(&marker.matrix.position, &plane.n, 0.05f - distance, &position);
				function_b75a0(item_index, &position, NULL, NULL, NULL, false);
			}
			function_10c850(item_index);
		}
	}
	else
	{
		function_10c850(item_index);
	}

	real spin_scale;
	if (item->ignore_object_index == NONE && (item->flags_c1 & 1) &&
		(TEST_FIELD_BIT(item->flag5) || TEST_FIELD_BIT(item->flag6)))
	{
		vector3f axis;
		if (function_b8d30(item_index, 0xc0000c1, &marker, 1, false))
			axis = marker.matrix.up;
		else
			axis = *g_4687b0;
		spin_scale = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, -1.5707964f, 1.5707964f);
		vector3f_scale(&axis, spin_scale, &spin);
	}
	else
	{
		dword *seed = &g_4e7408->unknown0;
		real speed = (real)sqrt((impulse->j * impulse->j + impulse->k * impulse->k) + impulse->i * impulse->i);
		if (speed < 0.0001f)
		{
			*seed = *seed * 0x19660d + 0x3c6ef35f;
			speed = (real)(*seed >> 16) * (1.0f / 65535.0f);
		}
		cross3f(g_4687b0, impulse, &spin);
		if (!(function_30bf0(&spin) > 0.0f))
			random_unit_vector(seed, &spin);
		*seed = *seed * 0x19660d + 0x3c6ef35f;
		spin_scale = (real)(*seed >> 16) * (1.0f / 65535.0f);
		spin_scale *= speed;
		spin_scale *= 1.5707964f;
		vector3f_scale(&spin, spin_scale, &spin);
	}
	{
		vector3f velocity;
		vector3f angular_velocity;
		velocity.i = item->linear_velocity.i + impulse->i;
		velocity.j = item->linear_velocity.j + impulse->j;
		velocity.k = item->linear_velocity.k + impulse->k;
		vector3f_add(&spin, &item->angular_velocity, &angular_velocity);
		function_b77d0(item_index, &velocity, &angular_velocity);
	}
	function_10d5f0(item_index);
}

struct s_item_impact_definition
{
	byte unknown000[0x1a];
	byte kind;
	byte unknown01b[0x58 - 0x1b];
	long effect_index;
	byte unknown05c[0x100 - 0x5c];
	long sound_index;
};

#include "impacts.h"
struct s_item_impact
{
	long type;
	byte unknown04[4];
	point3f point;
	byte unknown14[8];
	s_location location;
	c_type_47f957 material;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[0x40 - 0x34];
	long object_index;
};

real function_1201a0(vector3f *v, vector3f const *fallback);
void function_188180(long tag_index, long object_index, long index, long variant, c_type_47f957 material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
dword vector3d_compress(vector3f const *vector);
long function_1895f0(s_sound_position const *position, real scale, long tag_index);

// @retail 0x10c880
void function_10c880(long item_index, s_item_impact const *impact, vector3f const *velocity, point3f const *point)
{
	s_item_header *headers = (s_item_header *)g_4e0300->data;
	s_item *item = headers[item_index & 0xffff].item;
	s_item_impact_definition *definition = (s_item_impact_definition *)g_4e3b44[item->definition_index & 0xffff].bytes;
	vector3f direction = *velocity;
	real scale = function_1201a0(&direction, g_4687bc) * (1.0f / 3.0f);
	scale = scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
	long effect_index = definition->effect_index;
	if (effect_index != NONE)
	{
		long kind = definition->kind;
		if (impact->type == 4)
		{
			s_item_impact_definition *other_definition = (s_item_impact_definition *)g_4e3b44[headers[impact->object_index & 0xffff].item->definition_index & 0xffff].bytes;
			kind = definition->kind > other_definition->kind ? other_definition->kind : definition->kind;
		}
		function_188180(effect_index, item_index, kind + 10, kind, impact->material,
			&impact->point, &impact->normal, (long)&direction, &impact->location, scale);
	}
	if (definition->sound_index != NONE)
	{
		s_sound_position sound;
		sound.position = *point;
		sound.compressed_forward = vector3d_compress(&impact->normal);
		sound.velocity = *g_4687a4;
		sound.location = item->location;
		function_1895f0(&sound, scale, definition->sound_index);
	}
}


void function_bfa40(long object_index, long a);
bool function_b9d20(long object_index);
void __stdcall function_bef30(long object_index, long remove, long add, long siblings, bool flags);
void function_b8b70(long object_index);
void function_bb950(long object_index, bool add, long delta);
void function_a7a60(long object_index);
void __stdcall function_a7870(long object_index);
bool function_100f00(long object_index);
void function_15e250(long object_index, long other_index);
void function_15e460(long object_index, long other_index);
void function_1060a0(long weapon_index, long unit_index);

// @retail 0x10ca80
void function_10ca80(long object_index, long owner_index)
{
    long const *owner_reference = &owner_index;
    s_record_pool *objects = g_4e0300;
    byte *data = objects->data;
    s_item *item = *(s_item **)(data + (object_index & 0xffff) * 12 + 8);
    byte *header = objects->data + (object_index & 0xffff) * 12;
    byte *item_flags = (byte *)item + 0x12c;
    struct s_node_flags { unsigned long : 29; unsigned long dirty : 1; unsigned long : 2; };
    s_node_flags *node_flags = (s_node_flags *)((byte *)item + 4);
    if (*owner_reference != NONE)
    {
        if (TEST_FIELD_BIT(node_flags->dirty) && object_index != NONE &&
            *(short *)((byte *)item + 0x112) != NONE)
        {
            if ((bool)((item->object_flags >> 29) & 1))
                function_bfa40(object_index, 0);
            item->object_flags &= ~0x20000000;
        }
        item->flag0 = true;
        item->flag2 = true;
        item->unit_index = *owner_reference;
        data = objects->data;
        byte *current = *(byte **)(data + (object_index & 0xffff) * 12 + 8);
        if (current[4] & 1)
        {
            *(dword *)(current + 4) &= ~1;
            if (function_b9d20(object_index))
                function_bef30(object_index, 0, 1, 0, false);
            function_b8b70(object_index);
        }
        item->flag1 = false;
        function_bb950(object_index, false, NONE);
        item->flag5 = false;
        item->flag6 = false;
        item->flag7 = false;
        *(long *)((byte *)item + 0x28) = NONE;
        *(short *)((byte *)item + 0x2c) = NONE;
        *(short *)((byte *)item + 0x2e) = g_4686c4;
        function_10dad0(object_index);
        function_a7a60(object_index);
        byte type = g_4e0300->data[(object_index & 0xffff) * 12 + 3];
        if ((1 << type) & 4)
        {
            if (TEST_FIELD_BIT(item->flag16c_6))
                function_15e250(object_index, *owner_reference);
            function_1060a0(object_index, *owner_reference);
            function_10ccc0(object_index);
            return;
        }
    }
    else
    {
        long old_owner = item->unit_index;
        if (g_4e6948->state == 1)
        {
            bool add = true;
            if (TEST_FIELD_BIT(item->flag3) && header[3] == 2 && function_100f00(object_index) &&
                !(((byte *)item)[0x12d] & 1))
                add = false;
            function_bb950(object_index, add, real_to_long((real)g_510c54->field_2_3 * 30.0f));
        }
        data = objects->data;
        s_item *current = *(s_item **)(data + (object_index & 0xffff) * 12 + 8);
        current->creation_time = g_510c54->game_time;
        *item_flags &= 0xf6;
        item->unit_index = NONE;
        function_10dad0(object_index);
        function_a7870(object_index);
        byte type = g_4e0300->data[(object_index & 0xffff) * 12 + 3];
        if (((1 << type) & 4) && TEST_FIELD_BIT(item->flag16c_6) && g_55e4d0[g_4e9ae8->engine_index])
            function_15e460(object_index, old_owner);
    }
    function_10ccc0(object_index);
}


#include <math.h>
void function_1420f0(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void function_b92d0(long index, s_object_marker const *old_parent, transform4x3f const *new_parent);
void quaternion_rotate_point(quaternionf const *q, point3f const *v, point3f *out);

// @retail 0x10d710
void function_10d710(long object_index, vector3f const *facing, point3f const *origin, point3f *position)
{
    s_item *item = ITEM_GET(object_index);
    if (item->parent_index == NONE && !(item->flags_12c & 1))
    {
        s_object_marker marker;
        if (function_b8d30(object_index, 0xc0000c1, &marker, 1, false))
        {
            if (!origin) origin = &marker.matrix.position;
            if (!position) position = &marker.matrix.position;
            vector3f up;
            real dot = dot3f(facing, &marker.matrix.up);
            real square = (dot + 1.0f) * 2.0f;
            if (square > 0.0001f)
            {
                real root = (real)sqrt(square);
                quaternionf rotation;
                vector3f axis;
                cross3f(&marker.matrix.up, facing, &axis);
                vector3f_scale(&axis, 1.0f / root, &rotation.vector);
                rotation.scalar = root * 0.5f;
                quaternion_rotate_point(&rotation, (point3f const *)&marker.matrix.forward, (point3f *)&up);
            }
            else
            {
                vector3f side;
                cross3f(facing, &marker.matrix.forward, &side);
                cross3f(&side, facing, &up);
            }
            function_30bf0(&up);
            transform4x3f transform;
            function_1420f0(&transform, origin, &up, facing);
            transform.scale = *(real *)((byte *)item + 0xa0);
            function_b92d0(object_index, &marker, &transform);
            *position = item->position;
        }
    }
}


void __stdcall function_b8ee0(long parent_index, long marker_name, long object_index, long a);
// @retail 0x10cec0
void function_10cec0(long weapon_index, long unit_index, long parent_marker_name, long marker_name)
{
    (void)&parent_marker_name;
    (void)&marker_name;
    function_10cdf0(weapon_index);
    function_b8ee0(unit_index, parent_marker_name, weapon_index, marker_name);
    byte *unit = (byte *)ITEM_GET(unit_index);
    s_item_definition *definition = (s_item_definition *)g_4e3b44[*(long *)unit & 0xffff].bytes;
    if (TEST_FIELD_BIT(definition->flag5))
    {
        s_item *item = ITEM_GET(weapon_index);
        if (!(*(byte *)&item->object_flags & 1))
        {
            if (function_b9d20(weapon_index)) function_bef30(weapon_index, 1, 0, 0, false);
            item->object_flags |= 1;
            function_b8b70(weapon_index);
        }
    }
}



#include "unknown_1eb550.h"
#include "unknown_1428b0.h"
struct s_vehicle_ray;
bool __stdcall function_168f40(long, s_vehicle_ray const *, long, long);
bool function_109a00(long, vector3f *, bool, vector3f *);
bool function_181db0(long, vector3f *);
void function_b7740(long, vector3f const *, vector3f const *, bool);
void function_1c4b00(long, void *, void *, bool);
transform4x3f *function_b8bd0(long, short);
void rotate_vector_146320(vector3f *v, vector3f const *axis, real sine, real cosine);

static __forceinline real item_dot(vector3f const &a, vector3f const &b)
{
    return a.j*b.j + a.i*b.i + a.k*b.k;
}
static __forceinline vector3f item_cross(vector3f const &a, vector3f const &b)
{
    vector3f result = {a.j*b.k-a.k*b.j, a.k*b.i-a.i*b.k, a.i*b.j-a.j*b.i};
    return result;
}
static __forceinline void item_add_scaled(vector3f *a, vector3f const &b, real scale)
{
    a->i += b.i*scale; a->j += b.j*scale; a->k += b.k*scale;
}

struct s_item_flags_view_10b850
{
    byte unknown000[0x12c];
    byte flag0 : 1;
    byte flag1 : 1;
    byte flag2 : 1;
    byte flag3 : 1;
    byte flag4 : 1;
    byte flag5 : 1;
    byte flag6 : 1;
    byte flag7 : 1;
};
// score 748 (was 764): Frame 0x14c versus 0x12c, entry byte stores, second gravity multiply and settle/bounce order still differ. GA16 (18 fast trials, control 813 at 4096/4096 B, al=807, mk=589, body unchanged): settle-first `((surface && floor && slow) || (slow && item->value_13a >= 4)) && !(collision.value_58 & 0x20)` reproduces retail's exact 0x10bb6f..0x10bc2f split bounce-header/settle CFG (alone 929, +if/else correction 913 mk=530, +single-store value_13a 919 mk=524, +cross3f & SSE ternary abs 882 fr=0x13c); rotate_direction-shape `item_spin_vector` (dot3f + unhoisted 1-cos) 841 (al=763, mk=552; direct ijk 883; by-val axis/sin/cos 821 al=752 mk=553, +cross3f_staged 823 mk=527; +settle_cond 897 al=683, +cross3f_staged 884 ins=877/877 al=644, +ifelse 912 mk=498); full clean combo (settle_cond + ifelse_corr + single_13a + spin_rot_dir + cross3f_staged + cross3f/SSE-abs + early settled/collision.unknown24 + TEST_FIELD_BIT flag4 + vector3f_add_scaled/vector3d_from_points3d) 888 (4061 B, fr=0x13c, al=567, mk=399), +word_flags_set+surface_early+bit14 877 (4073 B, mk=378; no vecray 871; no sse_flow 894 fr=0x14c; by-val spin 881 mk=364); diagnostic match-only fr=0x12c combo (1-caller 2-def flag helper + scoped ray) 814/808 (exact 4096/4096 B, +0x3e, fr=0x12c, al=469, mk=343, all 24 call sites within 0-1 insn of retail, NOT kept: blocked on 0x16a040 noinline and multi-caller flag helper). GB20 (24 fast trials, 8 peers MATCH, 0x10b4d0 140, body unchanged at 813): typed s_collision_result_1697c0 dropping byte* hit/normal/point refs 877 (fr=0x144, exact retail slow-dot registers); + cross3f/SSE ternary abs 955 (fr=0x13c, mk 430; + dot3f 955); + settle-first/if-else count/if-else correction 887 (mk 374); + word_flags_set/early settled+unknown24+surface/TEST_FIELD_BIT bit14+flag4 875 (mk 384; + vector3f_add_scaled/vector3d_from_points3d/vector3f_scale 875 mk 378); + by-val spin + cross3f_staged 843 (4096/4096 B, mk 308); + unhoisted item spin + cross3f_staged 869 (mk 362; + existing function_16a040 931 fr=0x130 al=761 mk=340); + existing include/axis_rotation.h function_x84d9e8 + cross3f_staged 879 (fr=0x13c, 870/877 insns, mk 276 vs baseline 513 — only the 5 entry dead-byte-store and 2 gravity-reload insns remain; + function_16a040 928 fr=0x130 al=653 mk=283); on 813 base: normalize3d.h vector3f_scale angular 822 (inline dot 822), cross3f orient 813, s_item_definition + TEST_FIELD_BIT 842, spin jki unhoist 823, spin cross3f+dot3f 1047, unhoist spin 829 (+ cross3f_staged 826), function_x84d9e8 + cross3f_staged 846, single-exit outer if 813, no-ternary single_13a 891, typed+SSE+wflags+spin+cstage without settle-first 906. GB22 (15 fast trials, 7 peers MATCH, 0x10b4d0 140, body unchanged at 813): on 813 base, 1-def field_bit_test 898 (+ typed s_collision_result_1697c0 859 at 4096 B), physics_gravity_get swapped 865, vector3f_add carrier 813, 1-bit s_item/s_item_definition bitfields + TEST_FIELD_BIT 813, separate update_position + vector3f_add 858; on GB20 clean stack (874, fr=0x13c), 1-def field_bit_test 856, separate update_position 878, vector3f_add 874, item_apply_gravity 878 (still folds gravity); match-pursuit probe combining typed collision + GB20 clean stack + 2-def flag helper + scoped ray reaches 771 (4101 B, +0x3e, fr=0x12c, al 807->361, mk 589->367, marker spin/tail byte-exact; + vector3f_add 771, + item_apply_gravity 773, without settle-first 836; NOT kept: 1-caller flag helper and scoped ray duplicating noinline 0x16a040).
// GA10 (17 fast trials, baseline 813 at 4096/4096 B, body unchanged): byte_flags_set 871 (fr=0x148); spin no-hoist / direct-mem +
// cross3f_staged 858/880 (mk 763->718/697); item_dot i+j+k 813; vector3f_add_scaled + vector3d_from_points3d 890 (fr=0x148, exact
// [edi]/[edi+4]/[edi+8] integration/ray); SSE >=0 flow abs 907 (fr=0x13c); TEST_FIELD_BIT flag14/flag4 + tail cross3f_staged 841;
// combined clean forms 857-921 (fr=0x13c, al 927->672, mk 763->487, exact flow/0x168f40..0xb8d30 sequence); entry local bools 882
// (still fold to shr/test); scoped ray 920/931 (fr=0x130, 4 B from 0x12c due to carrier spilling without the entry flag byte slot
// and 0x16a040 staying noinline).
// GB8 (36 fast trials, plain-confirmed 813 at 4096/4096 B, al 929->807, mk 622->589; 17 peers + 0x109a00 + 0x54590 MATCH):
// KEPT semantic/retail fixes: swapped `function_109a00` args fixed to `(object_index, &carrier_delta, true, &local_c01284_3)`
// (matches retail 0x10b901 and matched 0x109a00; alone 824), `switch (collision.type)` + `TEST_FIELD_BIT` bit-6 for `surface`
// (alone 878), and `switch (collision.type)` (cases 1/3, default) + `short node = *(short *)(hit + 0x46)` for settle (closes raw-dword node diff;
// alone 886; together 813). Not kept (match-only or worse): early coll/settled 824/822; `TEST_FIELD_BIT(item->flag4)` 822;
// plain carrier add 884; `surface = false` before 0x10c880 856; bounce-first 881/889; `flags_12c` byte ops 856; `0xcd0c0` local
// entry bools 904; `item_cross_product` + ternary abs + scoped ray 929 (fr=0x130) and with two-def `item_flag_bit_test` +
// `surface` before 0x10c880 + ternary settle 783 (4100 B, fr=0x12c, fd=+0x3e, match-only one-caller helper/hit local), bounce-first
// + `tag_definition` + `flag4` 853 (4043 B, fr=0x12c, fd=+0x3e, mk=496).
// GB11 (30 fast trials, control 813 at 4096 B, al=807, mk=589; all restored, body unchanged): existing `word_flags_set` 859
// (4096 B, fr=0x148, mk=572: exact unmerged `and/or byte ptr` settle flags at 0x10bd41/0x10bd78); `byte_flags_set` 871;
// `TEST_FIELD_BIT` at flag14+flag4 842 (mk=554), flag14 alone 846; single-store `value_13a` ternary 893 (mk=565); `if/else`
// `correction` 867; both 867; + `word_flags_set` + `TEST_FIELD_BIT` 898 (al=723, mk=545); `cross3f_staged` 818 (mk=555;
// tail-only 818, mk=552; + flag14 843); direct `item_spin_vector` 876; combined 857 (al=643, mk=529); SSE flow (`cross3f` +
// ternary abs + `vector3f_add_scaled`) 912 (fr=0x13c, mk=525), + early `settled`/`collision.unknown24` 914 (al=635, mk=477);
// bounce-first (`!((surface && floor && slow) || (slow && value_13a >= 4)) || (value_58 & 0x20)`) + single-store `value_13a`
// + `if/else` `correction` 902 (mk=505; `!((...) && slow && ...)` 890; ternary cond 818; without `if/else` 880); + `word_flags_set`
// + `TEST_FIELD_BIT` 913 / + `cross3f_staged` 903; full SSE (`item_cross_product` or `dot3f`) 877 each (4075 B, fr=0x13c, al=612,
// mk=408: 8 calls 0x168f40..0xb8d30 locked at constant -12 delta; + scoped ray diag 878, fr=0x130, mk=402); + `surface = false`
// before 0x10c880 858 (4096 B, fr=0x13c, 873/877 insns, mk=405; + direct spin 882, al=589, mk=393; alone 856, + cstage/early 860,
// + cstage/wflags 858, ternary bf 912). Positional score stays above 813 because entry flag-byte stores and 0x16a040 (noinline)
// shift all offsets by 0x10..0x28.
// Earlier (824, was 813): Frame 0x154 versus 0x12c, entry Boolean bytes and the carrier, collision and rotation
// stack homes still differ.
// MiniMax B (11-18, round 2): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, so
// forty bytes of frame are unaccounted for and every stack home sits further out than retail's; the entry flags are
// still held in registers where retail keeps them in stack bytes, and the forms the earlier rounds tried all grow
// past retail's 4096 bytes or land below the eight-point gate, while the permuter over the body (one job, --fast,
// 300 s) tried sixteen forms and its best is the 824 baseline, so the body stands.
// MiniMax B (11-18): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c (forty spare
// bytes below the homes), so every stack home sits further out; retail keeps the two entry flags in stack slots where
// this build holds them in registers, and the item walk still differs, so no form of the body's locals changes it.
// MiniMax H (11-18): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, so every
// stack home sits 0x28 further out; the two entry flags are still tested in registers where retail keeps them in stack
// bytes, and the item's own flag byte is still written with a load, a mask and a store where retail masks the byte in
// place (the byte's own view of the field, the bit-field view and a byte pointer all give the same bytes here). The
// collision result's home is at esp+0xdc here and at esp+0xb4 in retail, so the thirty-six bytes of difference sit
// below it in the locals of the main block; copying the normal and the point out of the result instead of taking a
// reference into it grows the frame to 0x168 and scores 895.
// MiniMax H (11-11): no new form, no lower score (824); the frame is 0x154 against retail's 0x12c from the first instruction, so every stack home sits 0x28 further out, and retail still keeps the two entry flags in stack slots where ours holds them in registers.
// MiniMax D (11-11): no new form, no lower score (824); the frame is still 0x154 against retail's 0x12c from the
// first instruction, so every stack home sits 0x28 further out, and retail still extracts the flag bits in place
// through a byte field view and folds the 0x20000000 bit into the field in memory where ours copies the word
// out first. The open behaviour differences stand as they were: the node handed to 0xb8bd0 as a raw dword and the
// type chain's compare at 0x10bd1c.
// MiniMax S (11-11): no new form, no lower score (824): the frame is 0x154 against retail's 0x12c, the two entry
// bit tests stay in registers here while retail keeps the bytes in stack slots and re-reads the flags word, and
// the definition pointer sits at 0x38 against retail's 0x1c.
// MiniMax A (11-10): no new form, no lower score (824): our frame is 0x154 against retail's 0x12c
// from the first instruction, so every stack home sits 0x28 further out and the two open behaviour
// differences - the node handed to 0xb8bd0 as a raw dword and the type chain's compare - stay.
// MiniMax E (11-11): no new form, no lower score (824); our frame is 0x154 bytes where retail's is 0x12c, so every
// stack slot sits 0x28 higher, and the entry flag test reads the definition's byte in the other order.
// MiniMax H (11-12): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, and the entry Boolean and the carrier, collision and rotation homes still differ.
// MiniMax S (11-14): no new form, no lower score (824): the frame here is 0x154 against retail's 0x12c, but the
// marker's address and the block copy's source sit at the same distance from the entry stack pointer in both, so
// the forty spare bytes lie below the homes and the rest of the gap is in the block bodies.
// MiniMax I (11-15): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, so every stack home
// sits 0x28 higher; the marker's address and the block copy's source are at the same distance from the entry stack pointer
// in both, so the forty spare bytes lie below the homes and the rest of the gap is in the block bodies, which this round
// did not move.
// MiniMax E (11-16): no new form, no lower score (824): the frame is 0x154 against retail's 0x12c, retail keeps the two entry flags in stack bytes where this build holds them in registers, and the item walk still differs.
// Earlier score 824 (was 813): statement-by-statement walk against retail (s1B, 11-06). Behaviour fixes, all kept even though
// the score rose 11: (1) the byte at [esp+0x12] is ONE flag: the definition's +0xbc bit 2 (skips gravity), set to true
// before the ray query (0x10ba18) and cleared only by the settle branch (0x10bcf8); the draft's separate
// `update_position = fixed` skipped the position update after a bounce when the bit was clear (retail 0x10c136
// tests the flag, bounce never touches it); (2) the 0.05 nudge before function_10c880 is added to the predicted
// `position`, not to the hit point (0x10bac7 adds [position], only the later bounce nudges at 0x10c0ca use the
// point); (3) the flow side vector is normal x flow (0x10beb0..0x10bef8), not flow x normal. Not kept: along_side and
// along_flow are i,j,k dots in retail (0x10bf06..0x10bf22, 0x10bf96..0x10bfc2; the other three are j,i,k, as item_dot); dot3f
// from vector_products.h gives that order and the same 824, but in the full build it costs matched 0x54590
// (src/network_voice.cpp, 0 -> 2) through LTCG, so both stay item_dot (a rounding-order difference only).
// Open behaviour differences: retail passes the node as a raw dword at hit+0x46 (push [esp+0x9e], 0x10bd2b) and
// stores its low byte, ours zero-extends one byte (callee 0xb8bd0 only reads the word, `long` forms 887/902);
// the type chain at 0x10bd1c compares 4 and falls into the same code either way (switch with case 4/default merges
// it away, 837). Frame 0x154 versus 0x12c; entry Boolean publications ([esp+8], [esp+0x10]) and slot homes remain.
// Frame forms (all behaviour-neutral): ray in an inner block 846 (frame 0x148); inner ray + scalar side vector 949
// (0x130); + `x < 0 ? -x : x` instead of fabs 940 (frame 0x12c, 4013 bytes, slots all differ); scalar side alone
// 925; cross3f into a vector 931; ternary abs alone 860; merged value_13a store 866; declaration reorders of
// carrier_delta/collision with the 0x12c form 940 each.
// MiniMax S (11-10): no new form, no lower score (824); the frame is 0x154 against retail's 0x12c, the two entry bit tests stay in registers here while retail keeps the bytes in stack slots and re-reads the flags word, and the definition pointer sits at 0x38 against retail's 0x1c. The 815 of the earlier round is the two-flag body (a separate flag for the definition bit and another for the position update); retail keeps one flag, set before the ray query and cleared only by the settle branch, so that body is not restored.
// Earlier: Frame 0x154 versus 0x12c; entry Boolean publications and carrier/collision/flow/marker/rotation homes differ.
// MiniMax I (11-19): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, so every stack home sits 0x28 further out, and retail still extracts the two flag bits into a byte in the frame (mov byte ptr [esp+8], al) where this build tests them in place.
// MiniMax I (11-16): no new form, no lower score (824): retail extracts the two flag bits into a byte in the frame (mov byte ptr
// [esp+8], al) where this build tests them in place, and this build's frame is forty bytes larger (0x154
// against 0x12c); a named bool for the bits measures the same 824.
// MiniMax E (11-15): no new form, no lower score (824): the frame is still 0x154 bytes against retail's 0x12c, so every stack home sits 0x28 further out, and retail keeps the two entry flags in stack slots where this build holds them in registers.
// MiniMax G (11-13): no new form, no lower score (824): the frame is 0x154 against retail's 0x12c,
// the entry's flag byte differs (retail shifts the value and stores the parity byte where this
// build tests a bit of a shifted register), and the walk still differs in the item table's own
// expressions.
// MiniMax B (11-12): no new form, no lower score (824): the frame is 0x154 against retail's 0x12c and the entry's flag
// byte differs - retail shifts the value and stores the parity byte where this build tests a bit of a shifted register;
// the permuter on this address was killed by its time limit without a result.
// Earlier: Frame 0x154 versus 0x12c, entry Boolean bytes and collision/carrier/rotation homes still differ.
// Earlier: Frame 0x154 versus 0x12c and Boolean/vector homes remain.
// Frame 0x154 versus 0x12c and Boolean/vector homes remain.
// frame 0x154 versus 0x12c; direction workspace 861;
// frame 0x154 versus 0x12c; direction workspace 861;
// bounce-first 894; shared support predicate 838; direct rotation first 819;
// correction assigned by branch 861. Original body retained.
// j91: frame 0x154 versus 0x12c and Boolean homes remain; native rotation copies reach 0x148 but regress.
// collision result predicate 819; settle result predicate 888; collision settle predicate 879; native rotation
// copies 885; shared native rotation 886
// Frame pointer 1103; inline depth one 819; trigonometric snapshots 891;
// flow output in dead motion workspace 818 (frame 0x148); cross scalars first 820.
// Normal value copy 882 (frame 0x15c); point value copy 852; marker
// matrix memcpy 819; settled result long 844; position decision long 887.
// Original body and helper operands kept.
// Frame 0x154 versus 0x12c and Boolean/vector homes remain; native contact fields 907; plus float absolute 880, shared addition loop 900, by-value cross inputs 928, named turn weight 907; contact pointers/float absolute 873 (fast).
// Direct byte saturation 878; fixed before vector copies 858; matrix assignment 858;
// flow-side assignment 858; support test before slow 821; reversed rotation input copies 858;
// ordinary cross inline 970; float absolute alone 873; support test plus float absolute 837.
// Round 349: Weighted cross terms 821; per-row cosine products 813 (plain); weighted terms before projection 822; both 813; later angular snapshot 819 (fast).
// Complete rotation-axis snapshot 953; named one-minus-cosine term 821; per-row direct sums 824; axis snapshot
// plus scale term 951; signed-byte floor and slow results 821. Frame 0x154 versus 0x12c and original
// Boolean/vector homes remain; all private helpers restored.
// Rotation helper explicit axis 853; explicit trigonometric inputs 893; all rotation inputs 892;
// native reference output 821; output return 821; ordinary rotation inline 1926.
// Frame/Boolean/native workspace homes remain; original body and every helper restored.
// dot products 880; scaled-add products 813.
// rotation projections 839; dot/add products 858.
// dot/projection products 864; add/projection products 839.
// all three product families 856; cross input products 834.
// Round 126: Native dot/scaled-add pointer inputs 813/813; complete rotation outputs 813 at retail length;
// component cross-result fill 813; ordinary dot inline 813; reused geometry predicate 858; reused contact
// kind 878; all velocity copies by memcpy 813 (fast); all restored.
// First-computation cosine 845; first-output sine 844; both 828; actual axis-field
// pointer 849; axis with cosine/sine/both 823/889/870; entry trigonometric declarations
// with unchanged late assignments 828 at retail length. Original helper and body restored.
// Round 134: separate vector input pointer/reference/value with pointer/reference output
// 816/816/816/816/936/936; actual vector return with pointer/reference input
// 939/939 (exact only).
// Complemented motion/floor/speed/surface 922/813/811/890; floor-speed/surface-floor/surface-speed/all 811/890/888/879 (fast). Two-count speed gain rejected; frame 0x154/0x12c and native workspace homes remain.
// Rotation publication ikj/jik/jki/kij/kji 814/819/814/807/815;
// scaled-add jki/kij/kji 859/818/860. Kij rotation with scaled-add
// ikj/jik/jki/kij/kji 811/811/858/812/859. Six-point 807 rejected;
// original complete body and helpers restored; frame and Boolean homes remain.
// Round 174: dot first/second/both native values 1039/1012/1200; scaled-add input value 942;
// dot first/second/both plus scaled-add value 1117/1200/1302; native add output reference with value input 942.
// Original helpers and body restored; frame 0x154/0x12c and Boolean/workspace homes remain.
// Rotation cross-term declaration orders ikj/jik/jki/kij/kji 814/813/813/814/814;
// cross-first orders jki/kij/kji 814/815/815. Frame 0x154/0x12c and Boolean/native
// rotation homes remain. Original complete body and all helpers restored.
// Record-returning cross pointer/reference inputs 813/813/813; first/second native
// values 894/863, with opposite pointer 894/863; both native values 927. Original
// result publication, helpers and complete body restored.
// Round 219: Independent motion-copy/gravity-update/floor-speed observation order masks 1-7; all
// with projection role names; existing direct-output side cross helper:
// 812/813/812/863/862/863/862/862/921. Original body restored.
// Round 373: Reused scalar axis components in ijk order, with sine/cosine/both
// snapshots 850/894/879/909; kji axis input order with the same four forms
// 864/845/879/909. Frame remains 0x154; all original helpers and body restored.
// Round 159: Native attachment fields 813; step field at each use and with attachment fields 893/893;
// named bounce coefficient and with attachment fields 887/887; step/coefficient and all three 893/893;
// direct bound selection 813. Native collision location/object-node/material/all layouts 887/863/859/894.
// All restored. Coefficient and collision layouts reach frame 0x148 without an eligible gain.
// Round 281: existing record-returning cross for all four orientation outputs 1084
// (4298 bytes, frame 0x148). Complete cosine products before projection, all six
// computation orders 825 each; kji before crosses/stores 824/824 (4103 bytes).
// All original helpers and body restored; frame and native Boolean/vector homes remain.
// Round 378: Existing shared scaled-add at all four sites, with carrier/settled/position
// polarity masks 0-7: 813/896/814/896/874/899/874/899. Original accumulation,
// result carriers, full body and helpers restored; frame 0x154/0x12c remains.
// Round 161: Native item flag8/flag29/state0/flag8-29/flag8-state/flag29-state/all-three 813 each;
// late flag14 view 846. Original actual item declaration and whole body restored.
// Round 176: Library input captures in rotation/dot/both/cross/rotation-cross/dot-cross/all
// 931/1229/1381/1400/1517/1736/1829; all with library matrix copy 1829.
// Original producers, scalar input captures, in-place behavior and flow operands restored.
// Round 33: Rotation source-component, turn-term and projection scalar role-name subsets,
// then complete cosine-product roles: 813/813/813/813/813/813/813/813. Original body and all helpers restored.
// Round 388: Native item receiver reference, with pointer/reference vector outputs and
// both complete formal orders, 813 each; reversed original pointer contract 813;
// reversed private dot formals on the latter and two new native receiver contracts 813 each.
// Original rotation helper, all four callers and every dot tuple restored; frame remains 0x154.
// Round 285: existing staged orientation cross at first/second/third/fourth/first-two/last-two/
// all sites, then all with staged flow cross: 821/821/821/818/813/820/820/935 fast.
// Original complete body and helpers restored; frame and Boolean/vector homes remain.
// Round 223: complete persistent decisions in signed-byte/byte/short/word storage 813/813/872/872;
// complete contact decisions in those domains 813/813/897/897. Original complete body restored.
// Round 237: Lexical persistent/contact/motion families 1/2/3/4/5/6/7, then all with earlier constant settled declaration: 813/813/813/813/813/813/813/813.
// Original executable body restored.
// Round 252: Native accumulated-vector return with pointer/reference/value accumulator and additive inputs
// 964/964/1106/964/964/1106/1092/1092. Original complete executable source restored; Frame 0x154 versus
// 0x12c and Boolean/native workspace homes remain.
// Round 266: library counter/correction/lift bounds, seven nonempty subsets and
// all with bounded unsigned count, 871/897/912/876/895/923/939/939. Correction/lift recover frame
// 0x148 but regress. Original bounds, flow operands, helpers and body restored.
// Round 276: Complete carrier-input/linear/angular/carrier-linear/carrier-angular/linear-angular/all
// scalar snapshot transfers 863/879/884/896/863/886/916; all with scalar ray construction 908. Initial
// forms recover frame 0x148 but regress.
// Original executable source restored; Original frame 0x154 versus 0x12c, Boolean publications and carrier/collision/rotation homes remain.
// Round 288: Paired contact-position setters with predicted-position/contact-copy/ray helper masks
// 0..7 894/887/883/883/821/886/876/882. Native point boundaries recover frame 0x148 in initial forms
// but regress; complete original constructions, copies, helpers, rotation and flow operands restored.
// DL224: Isolated staged flow cross 927; with complete rotation publication kij 934; with pre-
// projection cosine-product orders ijk/ikj/jik/jki/kij/kji 924 each. All original flow operands,
// private helpers and complete body restored; frame, entry Boolean publications and
// carrier/collision/rotation homes remain.
// Round 461: Overlap-safe carrier/linear/angular input transfers, subsets 1-7, then all
// with the marker-matrix transfer: 892/873/859/837/916/861/907/920.
// Original native copies, input observations, helper graph and complete body restored.
// Round 310: Explicit native active/attached/anchored gate producers in all Boolean subsets,
// then all byte carriers, 887 each (4068 bytes; frame 0x148). None matches; all one-use
// observations restored. Original frame 0x154/0x12c, entry publications and motion/rotation
// homes remain.
// Round 296: Standard carrier/linear/angular input-copy subsets 1..7 872/900/880/811/876/871/879;
// all with standard matrix transfer 896. Angular copy with rotation publication kij/kji 806/814;
// kij with angular-before-linear capture 805, angular role name 806. The 805 form reaches 4096
// bytes but plain loses 0x54590 by two reloads; nearby standard include and backward angular copy
// remain 805 with the same loss. Original body, rotation producer and includes restored.
// Round 309: Plain component loops at complete integration/ray, paired contact displacement and settled
// angular projection producers, subsets 1..7, then all unsigned counters: 862/871/970/856/866/833/929/929. Some loops
// reach frame 0x148 but regress. Original output producers and body restored; frame, entry Boolean
// and native workspace homes remain.
// Round 289: Narrow initial query-ray lifetime with early collision constant, narrow flow-side
// scope and complete rotation kij publication, eight subsets: 887/886/887/886/887/886/887/886.
// Frame falls to 0x13c and extent 4068 but scores regress; exact-only query result, original scopes,
// rotation helper and complete executable body restored.
// Round 312: Actual private producer output pointers consumed at basis-cross, cross-normalizer
// and carrier-add motion boundaries, subsets 1-7, then all with library matrix transfer:
// 813 each. Matched cross-helper sibling preserved throughout; all helper interfaces,
// consumers and entire body restored. Frame 0x154/0x12c and Boolean/native homes remain.
// N315: Complete axial-dot producer, direct/successive accumulation, original/
// early plain-cross phase and complementary-cosine node, masks 0..7:
// 813/823/814/823/813/823/814/823. Original helper/body restored; frame and native homes remain.
// N317: Successive destination rotation rows, two/three stores, immediate/early
// complete cosine products and compound/explicit updates: 877/914/902/915/
// 877/914/902/915. Frame stays 0x154; original helper and whole body restored;
// entry Boolean publications and native collision/carrier/rotation homes remain.
// N319: Retained cosine locals plus complete per-row sums, sequential/staged sums and cosine/sine products: 832/840/841/840/815/837/826/837. Original helper and full body restored; frame 0x154/0x12c and Boolean/vector homes remain.
// Round 541: Native flow-cross result through the shared scalar setter, first/second reused scalar
// inputs and ordinary inline boundary, masks 0..7: 813/821/821/887/969/969/969/932. Both
// scalar inputs recover frame 0x148 but regress; original helper, operands and body restored.
// Y551: Complete first-use contact-flag value in byte/char/word/long storage
// 887/887/873/872; with native contact-kind ownership 881/881/836/835. Frame
// falls to 0x148 but scores regress; all snapshots, original field reads, helpers
// and body restored. Entry Boolean and collision/carrier/rotation homes remain.
// DH321: Existing shared rotation dot/staged-cross/cosine-scale families, masks 1..7,
// then all with ordinary helper inline: 858/884/876/876/914/927/884/1926. NOT kept: mixed-read/native-
// vector storage forms lack equality; original helper, inputs, includes and full body restored.
// B392: Native rotation input/cross with plain output loops, direct/staged cross, immediate/separate
// cosine loops and long/unsigned ordinals: 1000/1024/1009/1041/1000/1024/1009/1041. Original complete
// helper and body restored; frame and Boolean/vector homes remain.
// B401: Independent fixed predicate with unified post-query position/settle outcomes,
// byte/word/long/dword bit results then three-state results: 859/880/880/880/882/905/902/902.
// NOT kept: unmatched conditional results enlarge length/frame; original full body and helpers restored.
// B403: Complete accumulator base/additive/both scalar inputs 820/813/816;
// base/additive/both with complete scaled products 816/849/813; reversed paired
// input priority without/with products 816/813. NOT kept: all remain unmatched;
// original accumulator and full body restored. Frame and entry Boolean homes remain.
// P307: Complete in-place cross differences, with component cosine ownership, cross sine
// ownership and full projection product: 832/834/832/834/811/813/811/813. The 811 forms
// reach 4096 bytes; NOT kept: two-count gain. Original helpers and complete body restored.
// M345: Complete free/fixed/settled motion state in char/signed-char/byte/short/word/int/long/dword:
// 853/853/853/909/909/905/905/905. Byte domains recover frame 0x150 but grow to 4113 bytes.
// NOT kept: scalar-state carriers miss; original separate flags, every consumer and full body restored.
// DH335: Axial-row scalar homes 839/860/864/878/839/860/864/878; first 839
// is prior-form calibration. Complete axial-vector component loop 1000.
// NOT kept: frame/length regress; original helper, inputs and full body restored.
// N352: Actual item/typed-tag/external-hit-header bindings, families 1..7 and
// complete read-only views: 813 each. NOT kept: one-use/combined record forms
// remain unmatched; original body/helpers restored, frame stays 0x154/0x12c.
// N356: Isolated late spin admission, bool/byte/short/long with positive/complementary truth:
// 880/880/880/880/863/863/863/863. NOT kept: unmatched storage/result-lifetime forms.
// Original executable source restored; Frame 0x154/0x12c, entry Boolean and carrier/collision/rotation homes remain.
// N358: One actual gate-test result reused across active/anchored/attached admissions, eight native scalar domains:
// 887/887/887/887/887/887/887/887. NOT kept: unmatched source/representation forms; original executable body restored.
// Frame 0x154/0x12c and entry Boolean/carrier/collision/rotation homes remain.
// N360: Planar subtotal dot producers, initialized/accumulating, with unchanged/initialized/accumulating/immutable axial subtotals:
// 875/893/861/884/858/880/861/884. NOT kept: unmatched source/result-storage forms; original executable source restored.
// Frame 0x154/0x12c, entry Boolean and carrier/collision/rotation homes remain.
// N362: Existing carrier/collision/material-flow/motion-publication inline call visibility,
// four individuals, three carrier pairs and all four: 813/813/813/813/813/813/813/813. Original
// declarations, helpers and complete body restored; frame and Boolean/carrier/collision/rotation homes remain.
// N366: Actual integration/query-ray/paired-contact adjacent destination producers and complete settled
// angular projection regress. Individual output producers reach retail length at 820; frame and entry
// Boolean/collision/carrier/rotation homes remain. Original body and helpers restored. Scores
// 820/820/858/820/858/858/855/906. NOT kept: unmatched result-ownership forms.
// P346: Actual flow-query available/missing bool/byte/short/long results:
// 887/887/887/887/887/887/887/887, 4068 bytes and frame 0x148. NOT kept:
// comparison regresses and length moves away from retail; original body and all helpers restored.
// N375: Actual collision impact-prefix member with direct/pointer/reference ownership
// and consistent point/normal fields: 911/887/887/887/887/904/858/858. NOT kept:
// all regress; original record, field observations, helpers and complete body restored.
// N377: Complete scaled-additive aggregate/shared-scaler/standard-range/copied-range
// producers, each with existing or standard vector sum: 864/924/865/924/1124/997/1214/1087.
// NOT kept: all regress/lengthen; every frame stays 0x154 versus native 0x12c.
// Original accumulator, helpers, observations and complete executable body restored.
// N380: Shared scaled-difference ray/angular scale/paired contact scaled-add masks
// 1..7, then all with predicted-position scaled-add: 856/813/856/813/856/813/856/871.
// NOT kept: no native-shape gain; original helpers, observations and body restored.
// Frame 0x154/0x12c and entry Boolean/carrier/collision/rotation homes remain.
// N382: Complete collision-kind switch with six geometry/object/default group priorities,
// then two reversed geometry-label priorities: 863/863/863/863/863/863/863/863. NOT kept: all regress and lengthen;
// original classification, observations, helpers and full body restored. Frame 0x154/0x12c
// and entry Boolean/carrier/collision/rotation homes remain.
// P460: Corrected single gravity/query/settle update carrier char/signed-char/byte/short/word/int/long/dword: 824/824/824/843/843/858/858/858. NOT kept: native frame and entry-byte homes remain; original behavior fixes and whole body restored.
// Earlier: the frame is 0x154 against retail's 0x12c, the entry's flag byte differs
// (retail shifts the value and stores the parity byte where this build tests a bit of a shifted
// register), and the walk still differs in the item table's own expressions.
// P482: Standard copies at settled velocity/published spin-axis/paired contact-position
// outputs, subsets 1..7, then all with fallback position: 824/862/862/824/824/862/862/862.
// NOT kept: ties/regressions; spin-axis copies grow to 4137 bytes. Original semantic fixes,
// every record assignment, input observation, include, helper and complete body restored.
// Frame 0x154/0x12c and entry Boolean/carrier/contact/rotation homes remain.
// P486: Existing shared direction rotation at matrix forward/up and item forward/up,
// individuals, matrix/item pairs, all and paired forward outputs:
// 821/838/843/821/830/823/841/824. NOT kept: three-/one-point best gains; frame remains 0x154.
// Original private helper, four call sites, declaration set and complete body restored.
// MiniMax H (11-14): no new form, no lower score (824): the frame is still 0x154 against retail's 0x12c, so every stack home sits 0x28 further out, and retail still keeps the two entry flags in stack slots where this build holds them in registers.
// T108: Ordinary inline motion/marker-query/marker-publish/inverse-point metadata: eight at 824;
// existing point-to-point query wrapper 857 (frame 0x148 versus native 0x12c), same 4096 bytes.
// NOT kept: no qualifying gain; original complete body and every provider declaration restored.
// P509: Exclusive geometry/object contact-result graphs with guarded/logical tag fallback:
// 852/897/857/878/828/877/821/876. NOT kept: best gains three at retail length;
// frame stays 0x154/0x12c. Original classifier, helpers and full body restored.
// P523: Actual collision-kind long/dword/int/unsigned-int full-width fields, flag-byte
// unsigned/signed fields and material/surface word fields: eight at 824/4096. NOT kept:
// frame remains 0x154/0x12c; original record, helpers, semantic fixes and body restored.
// P571: Actual flow-magnitude nonzero/zero decision at its consumer, bool/byte/short/long:
// 817/817/817/817/817/817/817/817. NOT kept: no byte match; the seven-point improvement is below the eight-
// point gate and grows beyond native 4096 bytes. Original magnitude test, corrected flow operands and
// complete body restored.
// P585: Existing carrier-query result on the corrected single-position-flag graph, false/true
// defaults, positive/complementary exhaustive bool, then false-default char/byte/short/long:
// 860/868/874/874/860/860/881/875. NOT kept: all grow beyond native extent; frame 0x150/0x154
// misses 0x12c and entry/carrier/contact/rotation homes remain. Original complete body restored.
// MiniMax S (11-17): no new form, no lower score (824): the frame still misses retail's size (0x150/0x154 against 0x12c) and the entry, carrier, contact and rotation homes stay in other registers; the seven forms tried earlier all grow past the native extent or land below the eight-point gate.
// Shared lateral direction 820; existing output cross 932; staged
// cross 928. With a ray scoped to its query 840/944/955.
// Shared direction with endpoint query 857; early collision and settle
// initialization 820. NOT kept: shared-motion forms miss the native
// frame or the gain threshold. Entry flag and motion workspaces still differ.
// Contacted object tag flags read through the typed definition field 824.
// position and collision result scoped through the position write 820; carrier and contact samples scoped
// through the carrier correction 820; geometry and carrier samples end at their separate last consumers 820;
// timestep scope ends immediately after position integration 824; timestep scope inside the position and
// collision scope 820; timestep scope inside the carrier and contact sample scope 820; separate timestep,
// geometry and carrier-sample scopes 820; bounded geometry workspace and flow magnitude declared at its test
// 820. NOT kept: limiting the geometry or carrier scope reaches 820 at 4096 bytes, four below baseline. All
// eight forms retain the 0x154 frame and first entry difference. The timestep scope alone ties at 824.
// Opening executable source restored.
// Ray and flow share storage, with the lateral result from a value-returning cross, direct cross, staged
// cross or existing item output helper. Component ray 881/943/944/943; point-difference ray
// 829/944/949/944; component ray and direct cross with real absolute value 923. NOT kept: the real absolute
// value recovers the 0x12c frame at 923 and 4029 bytes. The entry flags and later code still differ, and
// all forms raise the score.
// Lateral absolute value with ordered conditional 853, Lateral absolute value with unary negation 859, Named
// lateral distance from conditional 853, Lateral distance adjusted after initialization 854, Lateral distance
// selected by full branch 853, Float result of the absolute-value call 824, Float absolute-value function 849,
// Signed lateral interval 856. NOT kept: The ordered absolute value preserves 4096 bytes and cuts the frame to
// 0x150 at score 853. A float result from the original call ties 824 without changing the frame. The opening body
// is restored.
// Collision origin pointer used through integration and fallback 824, Collision origin reference used through
// integration and fallback 824, Linear-velocity field pointer shared across the carrier query 824, Linear-
// velocity field reference shared across the carrier query 824, Collision origin and linear-velocity field
// pointers 904, Collision origin and linear-velocity field references 904, Collision origin bound for the
// complete motion phase 868, Linear-velocity pointer scoped through the two carrier samples 824, Point-difference
// helper on the original collision origin 824, Point-difference helper on the shared collision origin 823. NOT
// kept: Paired fields cut the frame to 0x148 but score 904 at 4051 bytes. The ray helper with the shared origin
// saves one difference, below the retention threshold. The opening body is restored.
// Lateral response scope 824, correction step after lateral projection 845, shared reversed step 850,
// shared lateral magnitude and correction sign 878, branch-local lateral step 859, longitudinal step
// 892, or both 883, shared carrier addition 824. The 0x148 forms fall short of retail extent and raise
// the score. The motion frame remains 0x154.
// Point setter for pre-impact, bounce or both nudges 904/821/911. Bounce on the copied
// point with scalar adds, the point setter, both point setters or shared scaled addition
// 817/825/894/817. Named bounce displacement vector 870. NOT kept: the 821 and 817
// gains are below eight, and the 817 forms are three bytes past retail with frame 0x154.
// Separate lateral/longitudinal/both fluid response writebacks and existing scaled-add output:
// 905/901/894/884 through fabs, 903/902/899/890 through scalar absolute value. NOT kept: all grow
// past 4096 bytes and raise the score. The fluid response frame stays above 0x12c.
// MiniMax E (11-19): no new form, no lower score (824, baseline): the frame is still 0x154 against retail's 0x12c, so
// every stack home sits 0x28 further out, and retail still keeps the two entry flags in stack bytes (esp+8) where this
// build holds them in registers and shifts one of them right by eight.
// The frame remains 0x154 versus retail 0x12c and the entry flag bytes differ.
// Paired integration/ray, with shared origin component, with query origin, and with typed gravity flag
// 821/842/822/821. Copied origin and point difference, loop/scaled add 913/882;
// direct scaled add with ray initializer/point difference 885/877.
// NOT kept: the tied-length gains are below eight, and the helper forms change extent and regress.
// Separate local normal vector plus sum at impact/bounce/both 911/870/862.
// Shared scale plus sum at impact/bounce/both 904/855/863.
// Ray storage for both offsets 885, also with the shared scaler 885.
// Ray storage for bounce only 879, impact only 860. The local-sum forms
// reach frame 0x148, while the reused-ray forms stay above retail’s 0x12c.
// All score higher and the original position and ray expressions are restored.
// Shared integration and fluid step, before the cross or at the first response:
// single product 824/845, split multiplication 817/852. With a query-scoped ray,
// 846/862 and 815/843. NOT kept: the 815 form reaches the retail extent and frame
// 0x148, but the ray and flow still have separate slots and the scale stays in XMM4.
// The entry Boolean stores and the 0x12c frame remain unresolved.
// Motion-vector names for pre/post-query velocities, both query vectors, those
// vectors plus carrier output, and all same-size motion vectors: 824 each.
// Early collision sentinel 823, early settle result 822, both 823, and motion-entry
// collision declaration with early sentinel 823. NOT kept: gains below eight.
// The 0x154 frame and entry flag stores still differ.
// MiniMax H (11-20): no new form, no lower score (824); the frame is still 0x154 against retail's 0x12c, so every stack home sits 0x28 further out, and retail still keeps the two entry flags in stack bytes where this build holds them in registers; a permuter run over the whole body found no variant below the baseline.
// Typed item gravity bit, unscaled carrier add, both 824/824/824. Typed
// collision prefix through position write, alone or with either or both
// forms, 817/817/817/817. NOT kept: seven points at 4099 bytes, frame 0x154.
// Hit-scoped prefix with both 904. Entry flag stores and the motion frame differ.
// Shared scaled sum at lateral, longitudinal, both flow sites, contact, all contact/flow sites,
// or carrier with lateral/longitudinal/contact: 824 each. The frame stays 0x154 against 0x12c,
// and the reused entry Boolean bytes still differ.
// Working or sampled gravity step 837/837. Gravity-adjusted velocity initializer 868.
// Working, sampled or both conditional vertical values 851/858/858. Separate height 824.
// Single gravity observation 824. NOT kept: the frame remains 0x154 and the entry flag stores differ.
// Endpoint declared before the carrier 824, early or late point setter 904/904,
// copied-origin component or indexed integration 886/905, early ray setter 824,
// paired point and displacement setters 824, and component writes through the query origin 824.
// NOT kept: the tied forms retain the 0x154 frame. The point setter alone shortens the body and the copied-origin forms grow it.
// Shared forward/up spin cosine, sine, or both 852/853/848; shared axis 932;
// axis with cosine, sine, or both 872/878/878; all with shared cosine complement 861.
// NOT kept: all raise the score and retain or expand the 0x154 frame. Entry Boolean and motion homes remain.
// Settle eligibility from floor fallback, conditional fallback, slow gate, slow selection, rejected-floor
// fallback, surface arms, qualified publication, shared support and bounce rejection
// 859/862/871/871/892/886/817/875/903. NOT kept: the seven-point lead grows to 4099 bytes and retains frame
// 0x154. Entry flag bytes and low motion homes still differ.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): the four item_spin_vector calls through include/axis_rotation.h's helper (the item's axis, sine and
// cosine) 865 (4143 B); the first two only 829. Restored.
// Sign-selected lateral bound 878, shared direction test 858, nonnegative selection 901,
// direction-owned bound and step 861, direct/staged cross with bound 944/955,
// common query vector with bound 880, and with direct cross 918.
// NOT kept: the 918 form recovers frame 0x12c and first +0x3e, but shortens to
// 4034 bytes and raises the score. The entry Boolean byte stores still differ.
// One relocation decision shared with settling 885. A separate gravity test with one settled result
// before sampling, beside carrier output, beside gravity or at the query 884/884/885/885.
// A separate gravity test with one relocation result before sampling, beside carrier output or at the query 898/898/885.
// NOT kept: each reserves 0x150 and shortens to 4066 bytes. Retail uses separate relocation and settling bytes.
// The 0x154 frame still exceeds retail's 0x12c, and the entry Boolean homes differ.
// Cap within contact kind 824, capped initialization 873, conditional lift 824, lift floor in
// correction 824, shared inward speed 830, retained pre-impact projection 884, cap-result
// arms 873, named scaled lift 824. NOT kept: ties or regressions. Retail recomputes the
// normal projection after impact.
// Ray as lateral cross output with direct or staged cross and coordinate or shared point difference
// 901/902/909/914. With single-precision absolute value 879/880/885/892. NOT kept: all reduce the frame
// to 0x13c but shorten the body and raise the score. The entry Boolean stores still differ.
// Floor/slow test producers, true default on floor/slow/both, false default on both,
// explicit/complementary arms on both, true floor with complementary slow, or opposite defaults:
// 824/871/855/855/824/824/824/855/855. NOT kept: the equivalent test forms tie or regress, with the same 0x154 frame.
// Impact/bounce offsets as component stores, point setter, or shared scaled add:
// components/setter 821, components/scaled add 824; setter with components/setter/scaled add
// 904/911/904; scaled add with components/setter/scaled add 824/821/824.
// NOT kept: the bounce setter alone gains three and the impact setter shortens the body.
// Function scope for the incoming linear sample, working linear velocity and angular
// velocity, seven subsets and all with the carrier delta: eight at 824.
// The 0x154 frame, entry Boolean stores and ray/flow home still differ.
// First object bit, second object bit, both, second read and write, or both reads
// and the write as bit members: 824 each. Both reads, second read and write,
// or both reads and the write with the signed short field: 824 each.
// The entry flag bytes and 0x154 frame still differ.
// The entry Boolean stores and ray/flow home still differ. Zero magnitude on a missing
// flow query, selected by a conditional, a guarded default, or either branch order:
// 824 each with separate vectors, 881 each with shared ray and flow storage. NOT kept:
// the shared form shrinks the frame to 0x148 but shortens the body and raises the score.
// Shared predicted coordinates for aggregate stores, paired stores, displacement
// setter or both setters, then a staged step vector, step held in the ray with
// component or helper subtraction, and named steps in paired stores: 891/886/891/891/839/858/857/909.
// NOT kept: the smaller 0x148 frames fall short of 4096 bytes and raise the score.
// The entry Boolean stores and retail frame 0x12c still differ.
// The motion frame and entry Boolean byte stores still differ. Explicit real zero subtraction for slow speed,
// impact threshold, lift, both flow steps, lateral magnitude, complete flow, shared ray with complete flow,
// and shared ray with all subtractions: 855/842/813/813/878/878/891/871. NOT kept: the overlap forms shorten the frame to 0x144
// but expand the body and raise the score.
// GA22 (29 fast trials, control 813 at 4096/4096 B, al=773, mk=513, 15 peers MATCH, 0x10b4d0 140, body unchanged):
// on 813 base: default: case 4: settle 813 (with word_flags_set 859 fr=0x148), bit_vector_test entry/gravity/bit14 860,
// c_type_47f957 default ctor on s_collision_result_1697c0::unknown24 with early collision/settled 813 (ins 868, mk 496; + default: case 4: 813),
// vector3f_add_scaled/vector3f_add 813, typed s_item fields + s_item_definition 813, swapped gravity with physics_gravity_get() 865 (fr=0x148).
// On clean retail stack (c_type_47f957 + typed collision + settle-first + word_flags_set + cross3f/SSE abs + vector3f_add_scaled/vector3d_from_points3d +
// function_x84d9e8 + cross3f_staged): base 871 (4075 B, fr=0x138, al=567, mk=380), + bit_vector_test 880 (4074 B, fr=0x138, al=530, mk=222: locks
// collision [esp+0x58], flow [esp+0xb4], angular [esp+0x4c], velocity [esp+0x14], position [esp+0x28], matrix [esp+0x58]), + ternary value_13a 861
// (4097 B, fr=0x140, mk=273; if/else 866 fr=0x138 al=515; item_spin_vector 860 at 4096 B; no settle-first 909; typed s_item fields 861; case 4: only 868;
// s_item union bitfields 862; outer-cast / <=254 ternary 883); + scoped ray block: on base 876 (4073 B, +0x3e, fr=0x12c, al=514, mk=374, no flag helper),
// on bit_vector_test + ternary value_13a 861 (exact 4096/4096 B, fr=0x134, ins=876/877, al=461, mk=210, ray/flow shared at [esp+0xb8]; renaming ray/flow 861;
// item_spin_vector 860; outer-cast / <=254 ternary 885; + case 4: only 876; no ctor 894 fr=0x12c +0x3e; entry local bools diag 891 fr=0x12c +0x3e);
// calling noinline function_16a040 on clean stack 938 (4013 B, fr=0x12c, +0x3e). Still blocked on entry dead-byte stores (carrier slot reuse) and noinline 0x16a040.
// AO r6 (fast with 0x10d710; control 813): one `flag_set` bool for both entry tests 813; the flags_c1 bit and the
// carrier result in one bool 813; both 813 (same code: the tests stay in registers); the entry tests through the existing
// bit_vector_test 897 (4132 B); a two-assignment (if/else) flag for each entry test 858; the carrier add through
// vector3f_add with the carrier first 813; the second gravity product as `dt * gravity` 813 (still one product); the
// incoming velocity copy renamed `incoming` 813, carrier_delta renamed to sort last 813.
// GB26 (21 fast trials, control 813 at 4096 B, fr=0x154, al=985, mk=569; body unchanged): TEST_FIELD_BIT on bit 14 + flag4
// 842 (4126 B, mk=554); separate update_position 813; early settled + collision 813 (al=983, mk=568); 1-bit struct bitfields
// on s_item/s_item_definition 813; member flag-test methods 898 (fr=0x148); pointer-taking flag helpers 898 (fr=0x148);
// ternary `? true : false` flag tests 813; c_flag_bits_test<T> template 886 (4137 B, out of line); unswapped gravity getter
// 865 (fr=0x148); unswapped vector-pointer gravity helper 814 (al=970, mk=554, still folds gravity); explicit subtraction 813;
// typed s_collision_result_1697c0 on 813 base 860 (4096 B, fr=0x148, + settle-first + bit14/flag4 860 at 4104 B); dot3f 813;
// vector3f_add_scaled for velocity updates 813, for 0.05f offsets 813, with vector3d_from_points3d 890 (4065 B, fr=0x148,
// mk=547); cross3f for flow/orient 924 (4029 B, fr=0x13c); direct item->flag5/flag6 891 (4136 B); if/else bounce correction
// 867 (4144 B, fr=0x158); SSE ternary abs alone 851 (4096 B, fr=0x150, al=916, mk=539). Still blocked on entry dead-byte
// stores, double gravity reload, and noinline 0x16a040.
// GB31 (23 valid fast + 3 diag trials, control 813 at 4096/4096 B, fr=0x154, al=773, mk=513; body unchanged): gravity
// forms on 813 base: *(real *)g_51e9c4 813, swapped order (local_c01284_3 first) 813, both 813, g_510c54->rate 899,
// two if (!update_position) blocks 859, vector3f_add_scaled with g_4687bc 991, swapped physics_gravity_get() 865,
// real *gp 814 (all still CSE single gravity product); 2-element pointer array loop unrolls to double reload on 813 base
// at 895 (4146 B, does not unroll on clean stack: 779 at 4096 B with al=609, mk=318, not kept); existing rotate_direction
// on 813 base 821 (4099 B, al=708, mk=417; + cross3f_staged 823 mk=401; + flag4 823; + word_flags_set 878 mk=330);
// inline ITEM_GET orientation-flag re-read 879 (recovers direct `or dword ptr [ebp+4], 0x20000000`); on clean typed
// stack with rotate_direction 881 (fr=0x13c, al=414, mk=214; + renamed slots 881; + scoped ray 881 fr=0x130; + real *gp
// 881 al=388 mk=209; + local bools with/without goto done 888 al=397 mk=205, still no entry dead-byte stores); diagnostic
// 2-def flag helper + scoped ray + rotate_direction + exact slot names 790 (fr=0x12c, al=346, mk=154, all local stack
// offsets exact; + inline ITEM_GET re-read + dot3f flow 832, mk=155, lines 0x10b8ae..0x10b997 byte-exact). Still blocked
// on entry dead-byte stores, double gravity reload, and noinline 0x16a040.
// GB34 (22 clean + 1 diag fast trials across 2 batches, control 813 at 4096/4096 B, fr=0x154, 6 peers MATCH; body unchanged):
// diagnostic 1-def field_bit_test + default: __assume(0) in switch #2 reproduces all 4 entry/gravity dead-byte stores (reusing
// the first byte slot, as retail does) without any 2-def branch (877 at 4070 B, fr=0x144, peers MATCH; NOT kept, forbidden
// __assume), whereas 1-def field_bit_test + case 4: default: emits no dead-byte stores (898, fr=0x148); shared 1-def/2-def
// flag helpers across 0x10b850/0x10cf50/0x10da60 give 898/861 (break 0x10cf50/0x10da60); inline/forceinline c_flags templates
// 929 each; case 4: default: alone 813; switch #1/#2 as if/else 882/815; combined flags_12c mask 813; angular before velocity
// 813; flow if-abs 879 (fr=0x150); spin local sin/cos 899; gravity trials (all still CSE single product): physics_gravity_get()
// 865 (fr=0x148), mixed dt/g_510c54->rate 885/883, add-negated second 851 (4096 B), const down + vector3f_add_scaled 973,
// ordinary inline item_apply_gravity 814, real& item_sub_scaled 865 (fr=0x148), item->linear_velocity.k on first 850 (4096 B),
// split around angular 858, direct gravity test 858. Still blocked on entry dead-byte stores, double gravity reload, and noinline 0x16a040.
// M3 lane 7 r243 (fast; control 813): the entry tests without their `(bool)` casts 858; the active test as a mask
// `& 0x100` 880 (4076 B); the attached test as a mask `& 0x20000000` 878 (4078 B); the object flags read once into a named
// dword for both entry tests 813; `(bool)` on the 0xc1 test 813. Retail's entry results all go to one stack byte
// (frame offset 0) and the flags dword is read again after each store, as if that byte were a memory-resident bool.
// M3 lane 5 r262 (h2m fast with 0x10b360, 0x10d710, 0x10d5f0, 0x10c880; control 813). Reading: the two entry tests, the
// flags_c1 test and the carrier result all store to that one byte (the original [esp+8]); only the carrier is read
// back, so the three earlier stores are dead in retail. Forms: one bool assigned in turn by all four 813; the two entry
// tests in named bools 891 (4064 B); `default: break;` in the first collision-type switch 813; the floor, slow and
// surface bools declared bare ahead of the collision call 813 (the 813s the same code); the existing noinline taken
// off the two-point ray test and that function called for the ray 889 (4066 B; it is then expanded in 0x1c8df0 too,
// 450). All restored.
// M3 lane 1 r186, HELD lead (held as a patch; main's body restored because the form costs layout flippers): 777 at
// 4112 B in the fast and plain checks, but the full check then loses 0x1c4590, 0x24cf66 and 0x54590 (the two new
// inline helpers change what is created ahead of their files); with this file at main the same full check loses
// nothing. Screens: h2m fast with 0x10b360, 0x10d5f0, 0x10ca80, all MATCH; control 813; "al" = rows equal once ours and
// retail are aligned with stack offsets masked, 392 of 877 on main, 425 on the lead. The lead:
// - Retail's second collision-type switch compares case 4 and then jumps to the next instruction (0x10bd28 `dec eax`,
//   `je 0x10bd2b`): its default is unreachable. Written `case 4:` with `default: __assume(0)`, and with the four flag
//   tests through the one-definition helper bipeds.cpp uses (field_bit_test), retail's dead byte stores appear at the
//   entry and at the gravity test, in the slot the carrier result takes later (this pairing alone 877 at 4070 B).
// - Bit 29 is set through an inline helper with its own lookup (the items' twin of bipeds.cpp's orientation-flag
//   helper; retail's redundant index test and `or dword ptr [item + 4]` are its expansion), under a test that looks the
//   item up again, as the matched 0xe3c90 calls its copy: retail's reload of the flags word and its registers, the
//   entry then retail's instruction for instruction (with a named second pointer 794; the helper under the item
//   pointer's own test 886 at 4047 B; the first test through a lookup of its own instead 851).
// - The collision result as the file's typed impact record, declared with `settled` ahead of the carrier call: its
//   material member's constructor is retail's early 16-bit NONE store, and the point, normal, object and node reads
//   are fields (no byte-pointer references; retail's registers for the slow test's dot): 837 at 4072 B, al 409.
// - The gravity flag tested directly and the update flag declared where it is first set (retail stores the flag
//   byte and later a 1 to the same home): 794 with the two points above.
// - `surface` cleared ahead of the impact call as in retail (EBX from there, `slow` in memory) 842 (4134 B), and with
//   the settle test reading slow in both alternatives as retail does (0x10bb83 and 0x10bc0d; alone on the record form
//   793 at 4122 B), the bounce count stored once from one value and the correction as an if/else: 778 (al 432).
//   Without the settle form 838 (4065 B), without the count and correction forms 842, the correction if/else with the
//   old two-store count 808 at retail's 4096 B (al 440). Without the orientation helper and its lookup 809.
// Ties left out of the lead: the update flag declared ahead of the ray 778; the ray through the existing from-points
// helper 789 on the earlier base and 778 here, with the position through the add-scaled helper and point casts 789 /
// 778 (retail keeps the position's address in EDI as that form does); the lead with plain position and ray 777.
// Still differing on the lead: frame 0x140 against 0x12c; retail reads the gravity twice (the velocity's address
// escapes there: an opaque call taking it, as a diagnostic, gives the second load, 866 at 4170 B); the ray's home is
// shared with the flow vector's; the query's scratch registers; the settle arm's copy order and what follows.
// Tried: the entry tests through a const-reference bool helper 891 (4064 B, no stores); the flag helper taking the
// flags by const reference 854; its result's address taken (diagnostic) 851; a constructed one-byte temporary 862; an
// out-parameter helper writing one reused bool 848 (none reloads the flags word); the gravity through an inline helper
// with a local globals pointer 795 (still one load); the orientation helper called from 0x10ca80's clear path (its
// hand-written expansion) 162 there, 166 under a fresh lookup, so that function keeps its own form; `settled` and
// the collision record ahead of the carrier call on the entry form 837, with `settled` right after the tick length 836.
// M3 lane 16 r209 (screens of this address alone; control 813; body unchanged). 0..31 unused locals (diagnostic): 813 at 0
// and 1, 814 at 29 to 31, 822 at 28, 828 at 27, 833 at 25, 838 at 23 and 24, 840 at 26, 878 to 902 at 2 to 22: the body
// already sits in its best symbol-count state. Lane 1 r186's held lead rebuilt without its two new inline helpers (the flag
// tests as main writes them, bit 29 set in place): 859 (4097 B); with `surface` cleared after the impact call as main 855
// (4096 B); with main's settle test 881; both 892; those and main's bounce count 908, and main's correction too 877; main's
// bounce count alone 859; the collision record declared at its use 858, `settled` then at main's place too 859; the record,
// `settled` and `surface` at main's places 855, with main's settle test 892, that with main's bounce count 908, with main's
// correction 886, without the unreachable default 892. On main's body: the bounce count stored once 893, the correction as
// an if/else 867, both 867, the gravity flag tested directly and the update flag declared where it is set 813.
// M3 lane GB r44 (18 fast trials across 2 batches with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x10c880, 0x10d710 and
// 0x170d70, all matched peers MATCH; control 813 at 4096/4096 B, fr=0x154, al=868, mk=545; body unchanged): retail's spin
// tail matches the existing cross-file rotate_vector_170d70 (src/unknown_170d70.cpp, i/j/k dot order) plus cross3f_staged.
// On main's body: flags_12c direct byte RMW 813 (same code), + TEST_FIELD_BIT bit 14/flag4 834; existing rotate_direction +
// cross3f_staged 827 (mk 429), + cross3f & SSE ternary abs flow 930 (fr=0x13c, al 731, mk 365; + dot3f 930), + typed
// s_collision_result_1697c0 867 (fr=0x148, mk 441); full clean rotate_direction / function_x84d9e8 combos 901/875 (fr=0x13c,
// al 655/695, mk 326/383); existing rotate_vector_170d70 alone 845 (mk 451), + cross3f_staged 828 (mk 459), + word_flags_set
// 891 (fr=0x148, al 588, mk 332), + SSE >=0.0f abs alone 882 (fr=0x150, al 627, mk 340), + early s_item_impact record 878
// (fr=0x148, mk 403). Clean structural record (no new helpers, no __assume): early s_item_impact (c_type_47f957 ctor) +
// word_flags_set + rotate_vector_170d70 + cross3f_staged + cross3f/SSE >=0.0f abs/dot3f + vector3f_add_scaled/
// vector3d_from_points3d + settle-first/if-else correction/single-store value_13a + bit_vector_test gives 891 (4061 B,
// fr=0x13c, al=584, mk=193; without bit_vector_test 892/893, mk 314/321), matching the flags_12c RMW, flag4 shift-test and
// spin tail while still blocked on the entry dead-byte stores, double gravity reload and noinline 0x16a040.
// M3 lane 7 r250 (fast screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80 and 0x170d70, MATCH throughout; control 813).
// Frame packer reading: our extra 0x28 bytes come from separate 12-byte slots for the ray, the cross product's returned
// temporary and the carrier delta (none shares one), with the bytes and 4-byte cells in eight more slots. Forms: the side
// vector through the existing pointer cross product (no returned temporary) 924 (4029 B); the ray in a block of its own
// around the collision call 814 (4096 B); both 943 (4011 B); the first flag test held in a named bool 813; one bool
// reused for the first two flag tests 813 (same code). Body unchanged.
// M3 lane 4 r287 (fast screen with 0x10b190, 0x10b360, 0x10d5f0 and 0x10ca80, all MATCH; control 813). The second
// collision-type switch as `case 4:` with an unreachable `default: __assume(0)` alone 813 (same code); with the four flag
// tests through a local copy of the bool-result flag helper (diagnostic: a twin of another file's helper) the entry's
// dead byte stores return, 877 (4070 B, frame 0x144). Forms on main's body: the tick length read from its global at
// each use (no local) 888 (4127 B); the predicted position through the existing add-scaled helper 861; the settle test
// with `slow` first 853; `slow` as `dot > -1.5f` 854. Body unchanged.
// M3 lane 7 r254 (reduced-image screen with 0x10b190, 0x10b360, 0x10d5f0 and 0x10ca80, all MATCH; control 813). Frame
// reading: retail keeps the side vector in XMM1-XMM3 (no home), shares the ray's home with the flow vector's and
// tests the side dot through a compare-and-negate absolute value; ours gives the side, the cross product's returned
// copy and the ray their own 12-byte homes. Forms: `settled` declared right after the tick length 812; the collision
// record and its NONE store ahead of the carrier call 812; both 813; the side through cross3f, its dot through dot3f
// and the absolute value as a compare-and-negate 902 (4053 B, frame 0x13c); that with the ray in a block of its own
// around the collision call 903 (4052 B, frame 0x130). Body unchanged.
// M3 lane 11 r196 (reduced-image screens with 0x10b360, 0x10d5f0 and 0x10ca80, all MATCH; control 813). Diagnostic
// (reverted): the velocity's address passed to an opaque call gives retail's second gravity load wherever the call
// sits (after the settle call 903, ahead of the gravity test 898), so the reload follows from the velocity being
// address-exposed anywhere in the body, not at that point; but ours then stores velocity.k ahead of the reload where
// retail's stores both components after both products, so retail's cause is not a plain escape. Forms: the settle
// arm's angular projection through the existing vector3f_scale 822 (4103 B); the settle dot as `item_dot(normal,
// angular)` 813 (same code); the case-4 surface test as one `||` expression 853 (4129 B); the carrier delta declared
// ahead of the tick length 813; the collision record declared ahead of the predicted position 813. Body unchanged.
// M3 lane GA r58 (17 untried fast trials with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80 all MATCH; control 813; body
// unchanged): mixing existing physics_gravity_get() * dt with direct g_51e9c4->unknown0 * dt (either order 896 at
// 4142 B, al=813, mk=554; swapped 894) reproduces retail's double [eax] load and double `mulss reg, xmm3` with both
// velocity.k/local_c01284_3.k stores sunk to the end (both physics_gravity_get() 865 at fr=0x148, commuted dt * grav
// 813, velocity pointer local 839 at 4078 B all still CSE to one product; g_510c54->rate in second term 885 at 4137 B);
// `case 4: default:` in the second switch 813 (same code, no `dec eax; je +0` without unreachable default); `bool`
// 1-bit bitfields 893 (4119 B, mk=509); c_flags member `test(bit)` 898 (4057 B, fr=0x148, no dead byte stores);
// shared `hit_dot` local 914 (4040 B); `collision.type == 4` cap 881 (4073 B, al=721); `if (value_13a < 254) value_13a++`
// 860 (4102 B, mk=484); component-wise velocity/angular init 865 (4102 B).
// M3 lane 13 r188 (fast screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80 and 0x10b4d0, all MATCH; control 813): the ray
// through the existing vector3d_from_points3d 814; the ray as three component statements 813 and the predicted position
// as three component statements 813 (the same code each); `slow` computed ahead of `floor` 858; `update_position = true`
// ahead of the collision record's NONE store 813 (same code). Body unchanged.
// M3 lane 16 r226 (fast screen with 0x10b4d0, 0x10b360, 0x109a00, 0x10c880, 0x10d5f0, 0x10d710 and 0x54590; control
// 813): the entry tests as plain masks `& 0x100` 880 (4076 B), `& 0x20000000` 878 (4078 B), both 887 (4125 B); the 0xc1
// test through TEST_FIELD_BIT 813 (same code); the flow side through item_cross_product into a declared vector 924
// (4029 B). Frame reading: nine 12-byte vectors; the ray's address goes to the query, so it stays live to its block's
// end, and the by-value cross adds a 12-byte temporary. Body unchanged; BLOCKED-BY 0x16a040 (kept out of line here,
// inlined in retail).
// M3 lane 5 r285 (fast screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80 and 0x109a00, all MATCH; control 813).
// With the second collision-type switch written `case 4:` plus `default: __assume(0)`, named bools for the entry
// tests keep retail's dead byte stores without a bit-test helper: the active and bit-29 tests in two named bools 873
// (4069 B); with the flags_c1 test in a third 870 (4077 B: three stores, but in two homes where retail uses one, and
// the flags dword still read once where retail reads it again after each store); one bool assigned in turn by the
// three tests 844 (4096 B, only the third store kept); the three named bools with the +0x112 test and the bit-29 set
// through a fresh item lookup 873 (4121 B: retail's `or dword ptr [item + 4]`, but the lookup is recomputed); with
// `settled` and the collision record's NONE store declared ahead of the carrier call 873 (4077 B). All restored.
// M3 lane 14 r201 (H2M_FAST with 0x10b360, 0x10d5f0, 0x10ca80 and 0x10d710, all MATCH; control 813). Frame reading:
// nine 12-byte vectors get slots of their own here; retail keeps the side in XMM registers and shares the ray's home
// with the flow's, so the side, the cross product's returned copy and the ray hold the extra bytes. The impact callee
// that takes the velocity's address (0x10c880, unmatched) copies the vector, so it does not explain the second
// gravity load. Forms: the predicted position and the ray written per component, interleaved, 860 (4100 B);
// `settled` and the collision record declared ahead of the carrier call with `surface` cleared ahead of the impact
// call (retail's store order) 856 (4103 B); both 858 (4108 B); `surface` early with the interleaved rows 858; the
// early declarations with them 859 (4100 B). Body unchanged.
// M3 lane GA r74 (18 clean fast trials across 2 batches with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00,
// 0x10b4d0, 0x10d710, 0x170d70 and 0x54590 all MATCH each run; control 813 at 4096/4096 B, fr=0x154, al=985, mk=513;
// body unchanged). On 813 base: all four entry/gravity tests through TEST_FIELD_BIT 813 (same code); fresh ITEM_GET
// bit-29 check/set 880 (4107 B); point_offset_along_vector on pred + both 0.05f nudges 862 (4096 B), nudges only 813,
// pred + vector3d_from_points3d ray 890 (fr=0x148); ternary lift `(-dot < 1.5f ? 1.5f : -dot) * 1.8f` 813 (al 967);
// direct `*(short *)(hit + 0x46)` read + case 4: default: 846 (mk 475); nested cap if + lift + nudges 813 (al 968);
// mixed cross3f (matrix) + cross3f_staged (tail) 820 (al 949, mk 496); swapped bounce `||` + lift + direct node 906
// (fr=0x158); case 4: only (no default:) 856 (4102 B), + named entry bools (no __assume) 880 (4071 B, fr=0x148: no
// dead entry byte stores without unreachable default), + direct node + lift 886; TEST_FIELD_BIT bit14+flag4 + lift +
// nudges 842 (mk 480); SSE >=0 abs + lift + nudges 878 (fr=0x150, mk 435); typed s_collision_result_1697c0 + poav +
// lift + direct node 878 (fr=0x144, mk 461); full non-helper clean combo 865 (4096 B, fr=0x144, mk 456); clean flow +
// word_flags_set + cross3f_staged + case 4: only 945 (4011 B, fr=0x13c, mk 389). Blocked on entry dead-byte stores,
// double gravity reload and noinline 0x16a040.
// M3 lane 11 r211 (H2M_FAST with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0 and 0x10d710, all MATCH;
// control 813). Frame reading: the written-out ray stays live from the query to the end of its block, so it cannot
// share the flow's home as retail's does (there it is a local of the expanded two-point query). Forms: the flow side
// declared, then assigned from item_cross 813; the settle arm's projection under its own name 813; the side computed
// ahead of the push amount 850; the flow lookup's result in a named bool 813; angular declared ahead of velocity 813
// (the same code where 813). Body unchanged; BLOCKED-BY 0x16a040.
// M3 lane 4 r312 (fast screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0, 0x10d710 and 0x54590;
// 0x54590 2 in the control too; control 813). Frame reading: retail's three entry-test byte stores and the store of
// 0x109a00's result all go to one stack byte, which is read back for the carrier add, so one bool variable holds the
// three tests and then the carrier result. Forms: one bool assigned the three tests and then 0x109a00's result 813; the
// three tests in one bool and the carrier result in another 813; each with the second collision-type switch written
// `case 4:` plus `default: __assume(0)` 813 and 844; the shared variable typed byte 813, with that switch 813 (the same
// code where 813: the variable is split per assignment, and the dead stores are dropped). Body unchanged; still
// BLOCKED-BY 0x16a040.
// M3 lane 5 r297 (fast screens with 0x10b190, 0x10b360, 0x10d5f0 and 0x10ca80, all MATCH; control 813; body
// unchanged). The two-point ray test's out-of-line declaration is still on main, in a file another lane holds this
// round, so still BLOCKED-BY 0x16a040. Forms through the shared bit-vector helpers: the two entry tests through
// bit_vector_test 897 (4132 B); the bit-14 test through it 834 (4080 B); the gravity flag through it 813 (same code);
// all four 860 (re-measure); the bit-29 set through bit_vector_set 897 (4132 B: retail's `or dword ptr [item + 4]` on
// memory, but the entry tests lose their shape), with the bit-29 test through bit_vector_test too 860 (4096 B). On lane
// 1 r186's held lead (re-measured 777 at 4112 B), the bit-29 set through bit_vector_set in place of its one-caller
// orientation helper 787 (4111 B), with the test under the second lookup 789 (4125 B): that helper is worth ten there.
// M3 lane GC r16 (12 untried fast trials with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0 and 0x10d710
// all MATCH each run; 0x10c880 18; control 813 at 4096/4096 B, fr=0x154, al=582, mk=307; body unchanged): on 813 base,
// explicit flow if/else side/flow adds 893 (4130 B, fr=0x144, mk=305), item->flags_word RMW 891 (4136 B), swapped dot
// args / bounce position-before-velocity / commuted second gravity product / outer marker matrix / reordered switches /
// early spin_axis / typed s_item_tag_def_10b850 / commuted 12.0f and 15.0f multiplies all 813 (4096 B, mk 307-309); on
// GB44 clean stack (zero __assume, zero new helpers), adding mixed physics_gravity_get() + g_51e9c4->unknown0 drops
// masked diffs to 186 (876 at 4062 B, fr=0x13c, al=455, double gravity load restored), and with flow if/else + early
// bounce position + swapped dots reaches 854 (4080 B, fr=0x138, al=450, mk=201). Still blocked by noinline 0x16a040,
// entry dead-byte stores needing unreachable default, and double gravity reload.
// M3 lane 5 r299 (fast with 0x10b360 and 0x109a00 MATCH; control 813). With stack offsets masked only 391 of 869
// instructions line up. One bool for the three entry tests and the carrier result with its address taken (diagnostic,
// reverted) 889 (4131 B): retail's entry byte stores come back, but not its re-read of the object flags before the bit-29
// test nor the memory `or`, so retail wrote those results through a pointer (an inline helper's out-parameter, most
// likely); the same bool without the pointer 813 (same code). The gravity-flag test ahead of the velocity copy 861; the
// tick length read after the carrier call 872 (4110 B); the velocity and angular copies ahead of the carrier call 867.
// Body unchanged; still BLOCKED-BY 0x16a040.
// M3 lane 7 r279 (fast with 0x10b360, 0x109a00, 0x10d5f0 and 0x10ca80 all MATCH; control 813). One bool for the three
// entry tests, the flags_c1 test and 0x109a00's result, with its address stored to a global (diagnostic, reverted),
// gives retail's entry instruction for instruction: the byte stores, the flags dword read again after each, and the
// memory `or` for the bit-29 set (896 at 4138 B, frame 0x150); with the address stored after the last statement instead
// 866 (4136 B), the same entry. So retail's byte behaves as if its address escaped, though retail never forms that
// address. The same bool volatile (diagnostic) 920 (4152 B: the bool is reloaded, not the flags); the carrier result
// read through a const reference 845 (4121 B); one bool for all four read through a const reference 889 (4130 B); that
// bool and the velocity copy as one local aggregate (retail's copy sits right after the byte, and its address goes to
// three callees) 889 (4131 B: the stores come back but the flags are read once; the known callees do not keep the
// address). Body unchanged; still BLOCKED-BY 0x16a040.
// M3 lane 6 r299 (fast screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0 and 0x10d710, all MATCH;
// control 813). Retail's second collision-type switch tests 1, 3 and 4 separately and keeps a default; its settle arm
// stores the two flags ahead of the 0xb9b90 call. Forms: the bit-14 test spelled like the entry tests, `(bool)((flags >>
// 14) & 1)`, 846 (4122 B); the flow material as a short 813; the zero velocity copied after the angular projection
// 813; the 0xb9b90 call ahead of the two flag stores 813 (the same code each); the second nudge as `position = point;`
// then three `+=` rows 888 (4144 B). Body unchanged; still BLOCKED-BY 0x16a040.
// M3 lane 5 r304 (fast screen with 0x10b360, 0x109a00, 0x10d5f0 and 0x10ca80, all MATCH; control 813). Reading: retail
// loads the collision's surface flags byte into DL right after the impact call and tests that register at the settle
// test and again at the flow test (no call between), reading the field again only in the settle arm; ours tests the
// field in memory both times. With stack offsets and registers masked, 307 of 877 instructions still differ (the spin
// rows, the flow abs and the settle/bounce chain). Forms: the flags byte named after the impact call for those two tests
// 813 (same code: the local folds back into the memory tests); named after the surface switch 813 (same code); that
// local also stored to the settle arm's copy 857 (4102 B: it then lives in EBX, not DL); the collision type named once
// after the impact call for its five reads 859 (4107 B); both named 873 (4076 B). Body unchanged; still BLOCKED-BY
// 0x16a040.
// M3 lane GB r94 (31 compiled untried fast trials across 3 batches with 9 companions, all 8 matched peers MATCH;
// control 813 at 4096/4096 B, +0x2, fr=0x154; body unchanged): tail-focused clean trials on the 813 base combining
// bit-14 + TEST_FIELD_BIT(flag4) + existing rotate_vector_170d70 + cross3f_staged hit 801 (4109 B, ins=875) with
// bit_vector_test(14) vs 831 (4121 B) with TEST_FIELD_BIT(14) (flag4-only 829, bit14-only 817; + early settled/coll
// 830; + point_offset_along_vector nudges 831; + settle dot3f/vector3f_scale 806 at 4106 B); with function_x84d9e8
// 811 (4123 B, 97 exact lines) / with bit_vector_test(14) 846 (836 + settle vscale), with rotate_direction 831 (813
// with bvt14 + settle vscale); cross3f / item_cross_product 836/846/846. On the 801 base: + settle vscale / vscale
// alone / all shared vector helpers / nudges+vscale all 802 (4100 B, ins=875); + bit_vector_test(gravity) 789 (4120 B,
// ins=876, 112 exact lines locking tail calls/jumps L542..L837 and matching 46 new exact lines in the else spin tail
// L733..L846; NOT kept: lengthens body past retail 4096 B and bvt14/bvt_grav gain over TEST_FIELD_BIT comes from
// symbol-count phase alignment); + word_flags_set 882 (4072 B, fr=0x148; + vscale 872); + settle-first 922 (4162 B).
// Typed s_collision_result_1697c0 (fr=0x144) on 801/T01/T02 bases 861/860/866 (4098/4096/4096 B; + early 860,
// + vscale/allvec 888, + wflags+vscale 875, + settle-first 888). Body unchanged; still BLOCKED-BY 0x16a040.
// M3 lane 11 r220 (fast screen with 0x10b360 and 0x10d5f0, MATCH; control 813). With stack offsets and registers
// masked 570 of 877 rows line up; from the first 0x168f40 call on, both listings keep the same instruction count
// through the tail calls. Retail's spin rotation reads each component from the vector at every use, sums the dot
// product k, j, i, and forms `k*ai - i*ak` and `aj*i - j*ai` before the first store. Forms through item_spin_vector:
// every component read from the vector at each use in retail's order 883 (4158 B); the dot product written k, j, i
// with the component locals 813 (same code); that with retail's cross spelling and no direct_* locals 821 (4098 B);
// main's order without the direct_* locals 829 (4105 B); the projection read from the vector ahead of the component
// locals 840 (4116 B). Body unchanged; still BLOCKED-BY 0x16a040.
// M3 lane 16 r261 (reduced-image screen with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0 and 0x10d710,
// all MATCH; control 813). Diagnostic: 0x16a040's existing noinline declaration dropped and the written-out ray replaced
// by a call to 0x16a040: 889 (4066 B, frame 0x13c against main's 0x154 and retail's 0x12c). This body then expands the
// two-point query as retail does, and 0xcf040, 0x24da18 and 0x24e59f keep their out-of-line calls as retail does, but
// 0x1c8df0 expands all seven of its calls (450 at 1285 B), so the declaration has to stay: BLOCKED-BY 0x1c8df0 (its calls
// must stay out of line without the noinline). That file's collision record renamed and passed through an
// incomplete-type prototype, as 0xcf040's file passes it, does not stop the expansion (450). Forms on main's body: the
// predicted position assigned per member 813; the ray assigned per member 813; both 813; the gravity flag spelled
// `(bool)((... >> 2) & 1)` 813; the carrier add through vector3f_add_scaled 813 (the same code each). Body unchanged.
// M3 lane 2 r222 (fast screens with 0x10b360, 0x109a00, 0x10d5f0, 0x10ca80 and 0x10b190, all MATCH; control 813).
// Forms: 0x16a040's noinline declaration dropped, its body through vector3d_from_points3d and the ray here as a call
// to it 896 (4059 B; 0x1c8df0 450 again, all seven of its calls expanded); the tick length through the existing
// component_time_step() 813 (same code); the ray alone through vector3d_from_points3d 814; the predicted position
// through point_offset_along_vector 861. Diagnostics, reverted at once: an /Ob1 flag on 0x1c8df0's own file leaves its
// seven calls expanded (450), and so do helper expansions ahead of them (its three offset points through
// point_offset_along_vector), so the inline choice follows the callee's file, not the caller's; 120 unused initialised
// locals at the top 816 (frame still 0x154, the bools stay in registers, so the symbol count is not what keeps
// retail's bools in stack bytes). Body unchanged; still BLOCKED-BY 0x1c8df0.
// M3 lane 15 r220 (H2M_FAST with 0x10b360, 0x109a00, 0x10d5f0, 0x10ca80, 0x10b190 and 0x10d710, all MATCH each run;
// control 813). Forms: the bounce correction's test spelled `dot < -1.0f` 874 (4110 B); the 15.0 cap tested on the
// correction ahead of the two type compares 873 (4115 B); the slow test spelled `item_dot(...) > -1.5f` 854; `floor`
// declared at the settle test instead of beside `slow` 871 (4108 B, first difference +0x0); the spin axis stored ahead
// of the angular projection 813 (same code). Body unchanged; still BLOCKED-BY 0x1c8df0.
// End the marker scope before normalization 813, exit on disabled spin 813, direct turn
// first 813. Choose the arm by count or success 842/848. Share the two rotations by
// conditional arguments, paired pointers, redirected pointers or direction values 1356/1429/1414/1282.
// The shared forms lose the separate item rotation. With original lifetimes / scoped ray,
// cross3f and ordered magnitude, carry rest permission 900/916, flow eligibility 881/884, masked
// byte 850/900, TEST_FIELD_BIT 881/884, flow after classification 882/885, separate slow tests 900/820,
// shared world contact 881/900, world contact with permission and both slow tests 919/859.
// The byte mask reaches DL with AND. Retail tests DL twice. Entry flag stores still differ.
// M3 lane GA r125 (14 fast trials with 0x10d5f0, 0x10b190, 0x10b360, 0x10ca80, 0x10d710, 0x10b4d0, 0x109a00, 0x170d70
// and 0x10c880, all MATCH each run; control 813 at 4096/4096 B, +0x2, fr=0x154, ins=869, al=927, mk=763). Forms on
// main: outer `(byte)` cast on the value_13a clamp ternary, `if (count > 254) count = 254;`, and no-`count`-local
// clamp all 888 (4067 B, ins=863, al=883..907, mk=719..729: removes the extra movzx and duplicate store); flow type
// test before flag bit 859 (4096 B, ins=866); negated if/else bounce correction 909 (4148 B, fr=0x158); plain shift
// mask on bit 14 and with a named ticks local both 842 (4120 B, folds back to test ah, 0x40); plain shift masks on
// both bit 14 and flags_12c bit 4 839 (4078 B, both fold back to test); direct settle node read without node local 846
// (4122 B); swapped settle flag5/flag6 order and dropping the case-4 header local both 813 (4096 B, same code); inline
// i,j,k flow dots only 867 (4103 B); existing rotate_vector_170d70 + cross3f_staged + outer `(byte)` clamp + both
// shift masks 859 (4096/4096 B, ins=870, al=656, mk=561; with direct settle node and i,j,k flow dots 859 at 4101 B,
// mk=549). Body unchanged; still BLOCKED-BY 0x16a040 (0x1c8df0), entry dead-byte stores and double gravity reload.
// AC r700, prediction and query in one step, original flow / cross3f and ordered magnitude / separate
// flow response 860/900/908. Include gravity 881/908/904, also sample the velocities 881/908/904.
// The flow operation gives frame 0x130 but the first three flag stores are missing. On the prediction
// step with shared rotations and a single count store, constant bit positions in a template, direct /
// bit 29 update by handle / both lookups by handle / active check with update / also 0x10b360
// 886/895/888/896/896 (four extra calls). One non-template predicate 911/891/898/905/905.
// Plain tests with the update by handle or in the active check without / with 0x10b360 902/901/901.
// The separate update reloads the flags but still sets bit 29 through a register. Body unchanged.
// Return the carrier test with the incoming velocity sample, also the outgoing linear or both outgoing
// vectors at the original setup / with early collision and settled state: 813/813, 875/875, 996/996.
// The wider forms leave a separate call. Including gravity through fields, getters or a shared step
// with the typed item flag 993 each. Requiring expansion of the two wider samples, then of those three
// gravity forms 813/813, 813/855/855. Frame still 0x154. NOT kept: one-caller helpers.
// With an s_item_impact prefix through the position write, integration and ray scoped together,
// early collision and settled state, both slow alternatives, one count store, word_flags_set,
// cross3f / dot3f for flow, ordered magnitude and rotate_vector_170d70 / cross3f_staged:
// the short carrier operation / typed item flag 901/901. Frame 0x130, carrier at esp+0x37
// instead of esp+0x10. Active result in the outer if, negative results in all three conditions
// or separate positive test scopes 904/909/920. A predicate for the four entry and gravity tests
// returning a named bit, direct shift, if/else assignment, initially clear result or two returns
// 890/913/922/905/904. None stores all three entry bytes.
// On 890, limit the count in the slow arm with initial zero, explicit else zero, reset first,
// clamp after selection or select at the store 875/856/888/890/904. The 856 gets the bounce
// dot before settling and increment after it, 4096 bytes with four bytes of padding.
// On 890, bit_vector_set or second test / update by index 905/905/913. The setter updates
// memory directly but both tests still share one flags read. Gravity via both getters,
// getter then field or one pointer 915/887/890. The 887 loads twice but before either product.
// On 856, declare the carrier result early, both flags early, separate gravity, then start the
// position decision before integration 856/856/856/856. Separate update flag before integration
// or on contact return 856/884. Settled before sentinel, dot3f for normal projections,
// point_offset_along_vector for both offsets 856/856/859. Both getters or getter then field
// 896/865. NOT kept: order, one-caller helper and changed lifetimes. Body unchanged.
// M3 lane GC r63 (18 untried clean fast trials + 23 diagnostic probes across 5 batches with 0x10b190, 0x10b360,
// 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0, 0x10d710, 0x10c880, 0x170d70 and 0x1ecf50 all MATCH each run, 0 caveats;
// control 813 at 4096/4096 B, +0x2, fr=0x154, al=773, mk=307; body and headers unchanged): defining physics_gravity_get()
// out-of-line in src/unknown_1eb550.cpp (direct, local temp, or subtraction form) or changing include/unknown_1eb550.h
// to a local temp or static inline all score 865 (4102 B, fr=0x148, still CSEs to one gravity product; 0xdc5c0 158 and
// 0xe3380/0x1eb550/0x1eb5e0/0x1eb5f0 MATCH). Clean main-base forms: existing function_x84d9e8 + tail-only cross3f_staged
// 839 (4121 B, mk=252; + s_item_definition flag2 839; + cross3f/bit_vector_test(14)/TEST_FIELD_BIT(flag4) 843); inline
// ternary value_13a without count local 862 (4096 B); existing rotate_direction + tail-only cross3f_staged 820 (4097 B,
// mk=246; + marker cross3f_staged + flag4 827; + TEST_FIELD_BIT(flag4) 824; + TEST_FIELD_BIT(14) + flag4 831; + outer
// (byte) value_13a 858 at 4096 B; + point_offset_along_vector nudges 820; + vector3f_scale settle 821); rotate_direction
// + item_cross_product + TEST_FIELD_BIT(flag4) 823; rotate_direction + tail-only cross3f_staged + bit_vector_test(14) +
// TEST_FIELD_BIT(flag4) 755 (4108 B, al=439, mk=243; NOT kept: lengthens body past 4096 B and drops over TEST_FIELD_BIT(14)
// only by symbol-count phase alignment). Key diagnostic finding: default: __assume(0) in the second collision-type switch
// alone (868, fr=0x148) breaks CSE on two identical calls to existing physics_gravity_get() * dt and reproduces retail's
// double gravity reload without mixing direct reads; combined on the full fr=0x12c stack with the one-definition bit-test
// helper, a bit-29 getter and setter by handle, scoped ray, typed collision record, early surface/settled, settle-first
// condition, outer (byte) single-store value_13a, if/else correction, word_flags_set, cross3f/SSE abs/dot3f, existing
// rotate_direction and tail-only cross3f_staged, both the 4 entry/gravity dead-byte stores and the double gravity load
// match retail verbatim (92/92 entry+gravity and 57/57 post-collision matched), hitting 688 at exact 4096/4096 B (mk=128)
// with a normal reference or 712 at 4076 B (ins=872/877, al=229, mk=133) with exact stack offsets; a 4-argument inline
// spin helper scores 708..747 (or outlines at 1225). Still BLOCKED-BY noinline 0x16a040 (0x1c8df0), switch #2 unreachable
// default, and rotate_direction axis hoisting in the spin tail.
// M3 lane 5 r324 (reduced-image screen with 0x10b360, 0x10d5f0, 0x10ca80 and 0x109a00, all MATCH; control 813): the flow
// amount from the tick-length local 901 (4137 B); the lift as a ternary 813 (same code); the entry's early return as one
// enclosing `if` 813 (same code); the clamp's cast outside the ternary 888 (4067 B); `slow` declared ahead of `floor`
// 858. Body unchanged; still BLOCKED-BY 0x16a040.
// AC725 tried rotate_vector_146320 alone 845, with cross3f_staged on both bases 836. With TEST_FIELD_BIT
// for bits 14 and 4, 798 and 779 respectively. Kept all three. Both shifts are present, cosine stays in
// XMM2 across the copy and the last three stores are consecutive. 4111/4096 bytes. The marker calls at
// 0x10c52e..0x10c554 are one row early and the call at 0x10c7a7 one late.
// On the opening body, collision_test_points alone or with point_offset_along_vector 896/896.
// vector_basis_cross for flow or orientation 935/818, matrix_cross 818. Both point helpers with
// vector_basis_cross for flow 919, ordered absolute value 912, also dot3f 912. Ray and flow share
// esp+0xb8 in a 0x130 frame but the carrier stays at esp+0x37. Adding test_bit at entry and gravity,
// physics_gravity_get twice or word_flags_set on contact 862/892/949.
// test_bit on object reads, entry and gravity, or object reads plus function_0bfe20 862/838/860.
// Setter alone 897, all item and tag tests 855, late tests 950. game_seconds_to_ticks_round 813.
// Surface material field 813, full collision index 842, both 842, direct material argument 842.
// M3 lane GD r73 (10 untried compiled fast trials with 0x10b190, 0x10b360, 0x10d5f0, 0x10ca80, 0x109a00, 0x10b4d0,
// 0x10d710, 0x10c880, 0x170d70, 0x1ecf50, 0x168f40, 0x1697c0 and 0x181db0 all MATCH each run, 0 caveats; control 813
// at 4096/4096 B, +0x2, fr=0x154): s_object_definition::carries_objects bitfield 813 (same code); case-4 surface
// ternary with carries_objects 813; second collision-type switch with case 4 plus default: return, default: break, or
// case 4 first 856 each (4102 B, no unreachable default); flow 0.0f != length 857 (4096 B); flow retail-direction `>`
// compares (3.25f > fabs, length > along_flow, 1.5f > lift), 0.0f > sign compares, and combined with 0.0f - dot 813 each;
// function_b8d30(...) > 0 813 (same code). Body unchanged at 813; still BLOCKED-BY 0x16a040 and switch #2 unreachable
// default.
// Selecting the two products or scaling the projection in each arm 764. Kept the single expression.
// Retail multiplies at +0x3aa and +0x5aa. Ours has adjacent blocks, 705 differing rows and 4155/4096 bytes.
// component_scalar_magnitude 887, contact_cross 931, both 905, plus dot3f and collision_test_points 898.
// Plane member 861, full result and material fields 881, support fields / signed +0x112 member 779/779.
// cross_out_11ea30 on flow / both bases 931/798. impact_tag_get 806. object_header_get alone / with
// object_get 779/839, object_header_type with object_get 834. node_flags_test 886, function_0bfe40 891.
// Endpoint and flow helpers with shared motion and flag operations, typed result / 0x5c impact 918/918.
// Both slow paths, saturated count and product selection 923, early initializers 912 (frame 0x130).
// Scaling in each arm with one / two assignments in a flag template 884/884 (four extra calls), scalar
// helper 912/942. Five contact kinds with case 4 and default alone / on the typed result stack 779/912.
// M3 lane GD r76 (47 untried compiled fast trials across 4 batches on the 779 base with 0x10b4d0, 0x10b360, 0x10d5f0,
// 0x10ca80, 0x109a00, 0x10c880, 0x10d710, 0x10b190 and 0x146320 all MATCH each run, 0 caveats; control 779 at
// 4111/4096 B, +0x2, fr=0x154, 877/877 insns, al=802, mk=353; body unchanged): on 779, single-store value_13a outer
// cast 863 (4104 B), if-clamp 869 (4108 B); settle-first condition 906 (4150 B); if/else bounce correction 764 (eq 174,
// al 766, mk 298, aligns marker rotation/cross verbatim, NOT kept: grows body 4111 -> 4155 B and frame 0x154 -> 0x158);
// byte_flags_set 808 (4096/4096 B, fr=0x148), word_flags_set 892 (4063 B, fr=0x148); flow cross3f + dot3f + SSE abs
// 918 (4036 B, fr=0x13c), SSE abs alone 858 (4105 B, fr=0x150, al 746, mk 312); typed s_collision_result_1697c0 876
// (fr=0x148); point_offset_along_vector + collision_test_points 871 (4080 B, fr=0x13c); settle combo 913, + flow 870
// (mk 234); full clean retail stack without/with point helpers 884 (fr=0x13c) / 873 (4078 B, fr=0x130, al 629, mk 237,
// zero drift across calls #10..#17 at constant -4; + adjacent carrier bool diag 873 still fr=0x130; + entry
// bit_vector_test 869 at 4096/4096 B, mk 218); rotate_direction 831, rotate_vector_170d70 830, function_x84d9e8 811;
// if/else correction combined with byte_flags_set 873, word_flags_set 854 (4096/4096 B, fr=0x14c), SSE abs 889 (al 578,
// mk 236), outer byte cast 893, cross3f+SSE abs 911, typed collision 893 (+ SSE abs 831), point helpers 823, word/byte
// flags + SSE abs 862/888 (+ outer byte cast 885), rotate_direction 799, entry test_bit 929, entry bit_vector_test 905;
// s_item_definition + flag2, typed s_item attach fields, vector3f_add carrier, point_offset_along_vector nudges, dot3f,
// vector_basis_cross, matrix_cross and game_seconds_to_ticks_round all tie 779 (4111 B); vector3f_scale settle 807,
// vector3f_add_scaled 794, marker cross3f 784 (al 761), combined clean helpers 807, entry test_bit 858 (fr=0x14c);
// bit_vector_test on bit 14 scores 761 (4109 B, eq 129, NOT kept: emits identical shr/test at bit 14 and gains only by
// inline symbol-count phase alignment while raising aligned diffs 802 -> 946).
// Kept physics_gravity_get at both subtractions, 748 (4096 bytes including two bytes of padding).
// Per-velocity gravity conditions 849 (tag byte stored, one product). Contact bit member 854.
// cross3f_staged, dot3f and ordered magnitude, then both signed steps from zero 912/912.
// Object and tag bit members 764, type mask or carries_objects 852. One count store with
// slow selected by floor contact or tested on both paths 859/914. The latter splits the products.
// With the getter, three-word surface reference 890, angular vector3f_assign 844, word_flags_set 864,
// bit_vector_set at bit 29 854, point_offset_along_vector and vector3d_from_points3d 751,
// dot3f for the three normal projections 748, item_cross_product for flow 938.
// Typed result, both gravity conditions, early state, scoped ray, both slow paths and shared vector
// operations, then product branches, named tests and one gravity condition 867/876/866/875.
// NOT kept: moved initializers, ray lifetime and one-use results require a byte match.
// Typed point and locations with both offsets 761, plane with three dot3f projections 878.
// Prediction / query vector helpers separately 834/859. Face and material fields alone / with
// s_item_impact reads 833/820, byte_flags_set 892. Fluid dot3f / shared vector adds 748/748.
// Fluid dots with ordered magnitude 871 (23 mulss), also staged cross and shared adds 918.
// Object flag members with bit_vector_set 854, component_time_step at both reads 806, typed item tag 748.
// Object and node fields, also support fields, or direct index at the header 816/816/776.
// s_object_header_datum / carries_objects 748/748. Both with the direct index 728 at 4110 bytes,
// held as a patch. NOT kept: only the combination gains, starting at the marker rotation.
// Direct object and node reads throughout, alone / with typed header, tag bit and support 788/788.
// rotate_vector_170d70 / function_x84d9e8 813/854, cross3f / item_cross_product on both bases 810/810.
// Product branches 748 recover jbe, with both slow paths and one count store 874 (products
// 104 instructions apart vs 105). Point and displacement in s_vehicle_ray 867 (frame 0x10c).
// Full contact fields and shared motion helpers with those branches, early state and scoped ray,
// then named entry tests and bit_vector_set 880/861 (frame 0x130). NOT kept: grouping, order,
// lifetime and one-use tests need a byte match.
// M3 lane GC r78 (12 compiled untried fast trials on the 748 base with all 19 non-caveat matched peers including
// 0x10b4d0 and 0x146320 MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2, fr=0x14c, eq=130,
// al=748, mk=473; body unchanged): existing `point_offset_along_vector` on both `0.05f` nudges 747 (`4096 B, eq=131,
// mk=469`, -1 under bar); existing `vector3f_add_scaled` at all 4 sites, existing `dot3f` at all 5 sites, and `if/else`
// bounce `correction` (recovers `jbe`) all tie 748 (`4096 B`); `vector3f_scale` on settle `angular` 792 (`4145 B,
// fr=0x158`); `cross3f` on `matrix.left`+tail `side` 806 (`4100 B`), tail `side` alone 815 (`4110 B`), flow alone 938
// (`4018 B, fr=0x13c`), flow + SSE ternary abs 926 (`4029 B, fr=0x13c`); `point_offset_along_vector` on all 3 offsets +
// `vector3d_from_points3d` 806 (`4101 B`); `bit_vector_test` on bit 14 814 (`4101 B`); direct `*(short *)(hit + 0x46)`
// in settle `default` 865 (`4151 B, fr=0x158`). Still BLOCKED-BY `0x16a040` (`0x1c8df0`), entry dead-byte stores, and
// double gravity reload. Body unchanged at 748.
// M3 lane GC r81 (16 compiled untried fast trials on the 748 base with all 18 non-caveat matched items.cpp peers plus
// 0x146320, 0x170d70 and 0x1ecf50 MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2, fr=0x14c,
// eq=130, al=748; body unchanged): direct `item->flags_12c` byte RMW without the flag-view cast, explicit `case 4:`
// falling into `default:` in the settle switch, `TEST_FIELD_BIT` on the four entry and gravity bit tests, and
// `dt * physics_gravity_get()` all tie 748 (`4096 B`, identical code); `if (collision.type == 1 || collision.type == 3)`
// settle branch 747 (`4096 B, fr=0x14c, eq=130, al=747`, -1 under bar, retail uses `dec`/`sub` switch); existing
// `rotate_direction` 800 (`4103 B`), existing `item_cross_product` on `matrix.left` and tail `side` (keeping
// `cross3f_staged` on `forward`) 806 (`4100 B`), combined with `rotate_direction` 808 (`4104 B`), tail `side` only 815
// (`4110 B`); existing `point_offset_along_vector` on all three offsets (integration and both nudges) 833 (`4129 B,
// fr=0x158`); existing `bit_vector_test`/`bit_vector_set` on entry bits 8 and 29 and definition bit 2 861 (`4097 B`);
// direct `g_510c54->rate` without `dt` local 868 (`4136 B, fr=0x158`); `s_item` word `flag5`/`flag6` directly 870
// (`4111 B`); SSE ternary `abs` alone in flow 871 (`4114 B, fr=0x148`); `value_13a` outer `(byte)` cast 873 (`4146 B,
// fr=0x158`) and single-expression ternary 892 (`4133 B, fr=0x158`). Still BLOCKED-BY `0x16a040` (`0x1c8df0`), entry
// dead-byte stores, and switch #2 unreachable default. Body unchanged at 748.
// M3 lane GA r145 (15 compiled untried fast trials across 2 batches on the 748 base with all 21 non-caveat matched
// peers MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2, fr=0x14c; body unchanged): early
// `settled = false` and `collision.unknown24 = NONE` ahead of `function_109a00` gives 747 (`4096/4096 B, fr=0x14c`, -1
// under keep bar); `dot3f` at flow's two `i,j,k` dot sites only and typed `s_item` support/`+0x112` fields both tie
// 748 (`4096 B`); scoped ray with `ignore_object_index` local and `vector3d_from_points3d` gives 845 (`4140 B,
// fr=0x14c`), and paired with `cross3f` and SSE ternary `abs` in flow (with or without flow `dot3f`) gives 922
// (`4032 B, fr=0x130`; flow `cross3f` + `dot3f` + SSE `abs` alone 926 at `4029 B, fr=0x13c`); `cross3f` on
// `matrix.left` alone 815 (`4110 B`); existing `rotate_vector_170d70` / `function_x84d9e8` at all 4 spin sites 813 /
// 854 (`4112 / 4136 B`); explicit `case 4:` without `default:` in settle switch 858 (`4101 B`); `word_flags_set` on
// 748 base 864 (`4105 B`); fully typed `s_collision_result_1697c0` dropping `byte *hit` and refs 885 (`4068 B,
// fr=0x144`); settle-first condition + single-store `value_13a` + `if/else` correction 906 (`4162 B, fr=0x158`); full
// clean combo (scoped ray + typed collision + early `settled`/`unknown24` + settle-first + `word_flags_set` +
// `cross3f`/`dot3f`/SSE `abs` flow) 913 (`4038 B, fr=0x130`). Still BLOCKED-BY `0x16a040` (`0x1c8df0`), entry
// dead-byte stores, and switch #2 unreachable default. Body unchanged at 748.
// M3 lane 16 r271 (fast with 0x10b4d0, 0x10b360, 0x10c880, 0x10d5f0 and 0x10d710, MATCH each run; control 748 at
// 4096/4096 B): `bool surface = false;` ahead of the 0x10c880 call 855 (4102 B); the bit-29 setter as a nested test
// 748 (same code); the two entry tests through one bool local 797 (4098 B; the bool folds, no byte store); early
// `settled` and `collision.unknown24` ahead of 0x109a00 747 (re-measured, under the bar); the bit-29 test and setter
// as file-local inline getter/setter helpers taking the object index (diagnostic, a second copy of a helper) 870
// (4111 B): retail's flag re-read (`mov ecx, [ebp + 4]`) and memory `or dword [ebp + 4], 0x20000000` then match, so the
// entry is an inlined getter and setter pair; the setter exists only file-local in src/bipeds.cpp (lead: share it from
// a header with a getter when that file is open). Frame reading: ours holds three 12-byte vectors around the
// collision record where retail holds one (the by-value cross product's temporary, `side`/`flow` apart from the ray,
// and the ray kept live to the block's end because its address is taken) plus an x87 cell for `fabs(along_side)`.
// Body unchanged at 748.
// M3 lane GB r150 (16 compiled untried real fast trials across 2 batches on the 748 base with all 14 matched peers
// 0x10b190, 0x10b360, 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0,
// 0x181db0, 0x170d70 and 0x1ecf50 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c, 878/877
// insns, al=622, mk=399; body unchanged): typed `s_item_definition *definition` with `TEST_FIELD_BIT(definition->flag2)`,
// `vector3f_add` for carrier velocity, nested `if (correction > 15.0f)` bounce clamp, and commuted `dot * normal`
// settle angular scaling all tie 748 (`4096 B`, identical code); two-sided range `along_side < 3.25f && along_side >
// -3.25f` ties 748 (`4099 B, fr=0x148, mk=347`); `fabsf(along_side)` 764 (`4113 B, al=563, mk=356`), flow `dt * 12.0f`
// 783 (`4096 B`), typed `s_collision_result_1697c0` keeping `normal`/`point` refs 789 (`4105 B`), bounce nudge `+=`
// 805 (`4097 B`), `cross3f` on all four orientation crosses / tail both / tail forward only 810 / 816 / 818, flow
// without `materials` local 844 (`4138 B, fr=0x158`), SSE ternary `abs` `< 0.0f` / `>= 0.0f` 872 / 871 (`fr=0x148`),
// flow ternary `lift` 881 (`4118 B, fr=0x154`). Still BLOCKED-BY `0x16a040` (`0x1c8df0`), entry dead-byte stores, and
// switch #2 unreachable default. Body unchanged at 748.
// M3 lane 1 r246 (fast screen with 0x10b4d0, 0x10c880, 0x10b360, 0x10d5f0, 0x10ca80, 0x10d710 and 0x10b190, MATCH each
// run; control 748 at 4096/4096 B, +0x2, frame 0x14c). Base: a bit test on the flags dword through a bool helper with a
// named result, the bit-29 setter in a one-caller helper, the contact record typed to +0x5b, `settled` assigned before
// the nudge, gravity read twice through its getter, the ray in its own block, the slow test read in both settle
// alternatives, the bounce count stored once, the correction as if/else, cross3f and dot3f with an SSE absolute value
// in the flow arm, and `case 4:` with an unreachable default: 686 (retail's 0x12c frame).
// On it, one at a time: the position and ray through the shared point helpers 706; the surface flag declared before the
// nudge 682; the bounce count cleared first 686; the two flag bits through word_flags_set 712; vector3f_scale for the
// settle spin 710; vector3f_add_scaled everywhere 686; dot3f everywhere 686; the spin through rotate_direction 686,
// through 0x170d70 691, through its other twin 712; word_flags_set with rotate_direction 711, the same bits as bytes
// 692, with 0x170d70 713; all but the two everywhere-helpers 711.
// On those six together (B, 711): the unreachable default through an empty inline helper that holds it 705, through an
// empty helper ahead of it 705, `default: break;` 886, the default sharing case 4's body 896; the ignored object in a
// local before the ray 692; the whole query through a file-local helper with 0x16a040's signature 705; the target item
// through a `const &` pointer 696, through the item getter macro 711, through an inline item getter 697, its definition
// bit through the bool helper 700; `settled`/`update_position` set just before the velocity clears 708, split round the
// spin axis 711, swapped 711; the position stored before the correction 711. The helper default, the query helper, the
// bool helper on the definition bit and the late flags together 613, with the flags left in place 616.
// On the 613: the correction added by components 702, through vector3f_add_scaled 613, `correction` declared first in
// its block 613, declared in the enclosing block 613, the normal through a const reference 641, a scaled vector then
// vector3f_add 708, the correction as one ternary 604, through point_offset_along_vector 613, `correction` declared
// beside the time step 613, declared before the dot 613; one, two and three unread locals at the top (layout readings)
// 611, 696, 693; one, two and three extra parenthesis levels 613, 685, 685.
// With `settled` set before the velocity clear and the position flag after it 616; an inline definition getter 741,
// with a named object 741. Without the bool helper on the definition bit, and: the item through an inline getter 608,
// the same getter at all three item reads 693, no header local 610, a header-type getter 610, with the normal reference
// 635, the three-read getter with three unread locals 676; the bit tested by the macro 604, a named definition 693, a
// `const &` byte pointer 428 (a lucky alignment: its masked rows are no better), a named item 608, a tag-bytes getter
// 693.
// On the named definition (693), the orientation crosses in the tail and in the marker arm alike: cross3f then the
// staged cross 691, by-value then staged 691, cross3f twice 665, by-value twice 665, cross3f then by-value 665, staged
// then by-value 675; both nudges through point_offset_along_vector 585, with vector3f_add_scaled and dot3f everywhere
// 585, only the first nudge and up/forward pointers in the tail 622, both nudges with the forward row in named parts
// 675, with those parts stored by member 655, with the scaled vector and vector3f_add 672. The 622 form with the
// existing 0x146320 for the spin 618 (first difference +0x4d, held as a patch).
// On the 622 form: vector3f_add_scaled everywhere 622, dot3f everywhere 622, both 622, dot3f for the flow dot alone
// 622, the flow's side vector through the by-value cross 622, through the staged cross 601 (4100 B); the settle spin's
// dot through dot3f 622, written inside the vector3f_scale call as dot3f 573 or with its operands swapped 573 or as the
// by-value dot 573, through a by-reference scale helper with the dot inside 573, with the dot named 622, through a
// file-local projection helper (by components, by vector3f_scale with the dot inside, or with the dot named) 573 each;
// the slow test's dot through dot3f 622, with the bounce dot too 622, with the operands of the slow, side and flow dots
// swapped 622. On the 618 form the spin through 0x170d70 627, through its other twin 653 (4107 B, first difference
// +0x4a).
// Clean versions (no one-caller helper, no unreachable default, no copy of 0x16a040): the base without the bit-29
// helper 853; without the default 890; without either 883, and then without the bool bit helper 882; the surface flag
// before the nudge on the form without either 883, on the form without the default 890, with the point helpers on the
// form without the bit-29 helper 878; without either and with the shared helpers, the first nudge's helper and the late
// flags 857, that without the bool bit helper 866. Nothing that may be kept is below 748.
// Layout readings: 64 builds with unread locals or extra parentheses on the forms above, 558 to 699; then 71 builds
// with unread locals, parenthesis levels and expression sizes drawn at random on the held form; the fewest differing
// rows reached per part are opening 2, bounce dot 0, settle 9, clamp 0, flow 5, velocity add 0, marker spin 109, marker
// crosses 24, item spin 38, tail 19. So no layout gives the settle, flow, spin or tail parts in full, and those still
// differ in source form. Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GB r159 (16 compiled untried real fast trials on the 748 base with all 14 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70 and
// 0x1ecf50 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2; body unchanged): existing
// `point_offset_along_vector` on the first nudge alone or on both nudges 747 (`4096 B`, under the 8-point keep bar), on
// the second nudge alone 748 (`4096 B`), and on position integration 834 (`4130 B`); typed attachment fields on `s_item`
// replacing raw `+0x13b`/`+0x13c`/`+0x140` offsets tie 748 (`4096 B`); `spin_axis` pointer local across the four spin
// calls 786 (`4115 B`); `vector3f_scale` with `dot3f` or `item_dot` inlined inside for settle angular scaling 792
// (`4145 B`, also 792 paired with `dot3f` at slow/bounce and `point_offset_along_vector` on both nudges); asymmetric
// `cross3f` on marker crosses + `cross3f` on tail `side` + `cross3f_staged` on tail `forward` 808 (`4102 B`; with settle
// `vector3f_scale`/`dot3f` + both `point_offset_along_vector` nudges 794 at `4143 B`); `cross3f` on marker crosses alone
// 808 (`4102 B`); `cross3f` on tail `side` alone 815 (`4110 B`); `if/else if` for switch #1 855 (`4098 B`); flow `side`
// with `flow` on the left of each product 913 (`4041 B`); flow `cross3f` + `dot3f` + `vector3f_add_scaled` 938
// (`4018 B`). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GD r98 (15 untried compiled fast trials on the 748 base with all 14 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70 and
// 0x1ecf50 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c; body unchanged): existing dot3f at
// all five dot sites and vector3f_add_scaled at all four scaled-add sites tie 748 (4096 B); basis_dot_xzy on settle
// and flow 760 (4113 B) and at all five dot sites 797 (4097 B); dot3f_kij at all five dot sites 785 (4108 B);
// vector3f_scale on settle angular velocity 792 (4145 B, fr=0x158); existing rotate_vector_170d70 at all four spin
// sites 813 (4112 B); existing function_x84d9e8 at all four spin sites 854 (4136 B); vector3d_from_points3d on ray
// displacement 859 (4151 B, fr=0x158); single-expression bounce count cap 877 (4151 B, fr=0x158); flow cross3f +
// basis_dot_xzy 884 (4070 B, fr=0x13c; with SSE abs 921 at 4033 B); copy_vector on velocity copies 897 (4131 B); flow
// cross3f_staged 927 (4029 B, fr=0x13c); flow cross3f alone 938 (4018 B, fr=0x13c). Dropping item_cross in flow cuts
// the frame by 0x10 bytes (0x14c -> 0x13c). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GD r100 (12 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c; body unchanged):
// combining existing `object_header_get`, `point_offset_along_vector` on both nudges, `dot3f`, `vector3f_add_scaled`,
// `vector3f_add` on carrier and `function_b8d30(...) > 0` 747 (`4096 B`, -1 under bar); named `gravity_step` local,
// existing `object_header_get` in case 4, `b`-first subtracted terms inside `item_cross`, single-expression byte RMW
// for settle `flag5`/`flag6`, and typed `s_item` bitfield for `flags_c1` bit 0 all tie 748 (`4096 B`); existing
// `dot3f_kij` on slow+bounce 762 (`4117 B`) and on settle+flow 776 (`4114 B`); named `gravity` local 865 (`4157 B`);
// `if`/`else` sign branches for flow `item_add_scaled` 911 (`4139 B`); existing `item_vector_scale` on settle angular
// velocity (alone or with the shared-helper bundle) 930 (`4166 B`). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GA r162 (15 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c; body unchanged):
// member-assigned `item_cross`, `k,j,i` `item_dot`, scale-first non-compound `item_add_scaled`, `12.0f * rate`,
// `0.0f > ... ? 0.0f - amount : amount`, swapped bounce correction ternary, `0.0f - dot > 1.0f`, scaled-first `0.05f`
// nudges, explicit `(bool)` bit-14 shift with `15.0f`-first ticks, and enclosing bit-8 `if` all tie 748 (`4096 B,
// fr=0x14c`); direct `+=` carrier velocity 751 (`4113 B`); asymmetric `cross3f` on marker `left` alone or marker
// `forward` alone 815 each (`4110 B`); flow `>= 0.0f` sign ternaries 858 (`4100 B`); single-expression flow `lift`
// correction 881 (`4118 B, fr=0x154`). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GA r165 (11 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c, ins=878/877, al=724,
// mk=552; body unchanged): negated `!(collision.type == 1 || collision.type == 3)` bounce cap, `15.0f < correction`,
// `item->spin_axis = normal` moved ahead of settle `dot` (`al=727, mk=555`), swapped operand order at all five
// `item_dot` calls, and explicit `memcpy` for `marker.matrix` all tie 748 (`4096 B, fr=0x14c`); separate `no_gravity`
// and `update_position` bools 797 (`4098 B, mk=540`); raw `((item->flags_12c >> 4) & 1) != 0` spin guard 810 (`4096 B,
// al=693`); swapped flow `collision.type == 1 && (collision.value_58 & 0x20)` 855 (`4096 B`); `length > 0.0f` in flow
// 858 (`4096 B`); `slow && !(collision.value_58 & 0x20)`-first settle guard 861 (`4096 B`); direct `if (value_13a <
// 254) value_13a++` bounce-count clamp 874 (`4141 B, fr=0x158`). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GA r167 (12 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats; control 748 at 4096/4096 B, +0x2, fr=0x14c, ins=878/877, eq=130,
// al=670, mk=544; body unchanged): member-assigned `position` and `ray`, constant-first bounce/flow correction products
// (`-1.4f * dot`, `-1.8f * dot`, `1.8f * lift`), and reversed `floor`/`slow` compares with `short material` all tie 748
// (`4096 B`, identical code); `carrier_delta`-first explicit velocity addition 751 (`4113 B, eq=143, al=654`); existing
// `real_point3d_set` on both nudges 759 (`4112 B, eq=134`) and on predicted `position` plus both nudges 796 (`4102 B`);
// existing `basis_dot_xzy` at `slow` and `bounce` dots 784 (`4106 B`); multi-use `sine`/`cosine` locals across the four
// spin calls 840 (`4075 B`, hoists `1.0f - cosine` above the marker copy); existing `vector3f_assign` on `ray` 844
// (`4138 B, fr=0x158`); case-4 separate type lookup and `ITEM_GET` without `header` 844 (`4138 B, fr=0x158`); inline
// no-gravity test without reusing `update_position` 857 (`4096 B`, folds to `test byte, 4`); re-indexed `ITEM_GET` on
// bit 29 872 (`4106 B`, emits direct memory OR with an extra pool reload). Still BLOCKED-BY 0x16a040. Body unchanged at
// 748.
// M3 lane 5 r337 (reduced-image screen with 0x10b360, 0x109a00, 0x10c880 and 0x10d710 MATCH each run; control 748
// at 4096 B). The entry's bit 8 test through TEST_FIELD_BIT 748 and the attach bit test (+0xc1) through TEST_FIELD_BIT
// 748 (the same code alone and together); `settled = false` declared beside the velocity copy, ahead of the carrier
// call (retail stores it there) 746; that with the collision record and its NONE word declared there too 747. Still
// BLOCKED-BY 0x16a040. Body unchanged.
// M3 lane 16 r283 (fast screen with 0x10b360, 0x109a00, 0x10c880, 0x10d710 and 0x10d5f0, MATCH each run; control 748 at
// 4096 B, frame 0x14c against 0x12c). Retail's entry tests store their results in stack bytes never read again (bit 8 and
// bit 29 at +8, the attach bit at +0x10, the slot the carrier result takes next). Forms: the ray and the collision call
// in their own block with the call's result in a bool 797 (4098 B); the rate read at each use (no `dt`) 868 (4136 B);
// the bit-29 set through bit_vector_set 854 (4097 B); the definition looked up after the active test 763 (4098 B,
// +0x0); the collision record and its NONE word declared ahead of the carrier call (retail stores the word there) 747.
// Still BLOCKED-BY 0x16a040. Body unchanged.
// M3 lane GB r177 (14 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2, fr=0x14c; body
// unchanged): `normalize3d(&flow)` 744 (4096 B, -4 under keep bar; emits a static copy where retail calls `0x30bf0`);
// `TEST_FIELD_BIT(item->flags_c1 & 1)` in the spin guard, `dot3f` on settle alone, `vector3f_add_scaled` on bounce
// alone, and `vector3f_add_scaled` on both flow adds all tie 748 (4096 B, fr=0x14c); `rotate_vector_170d70` on the
// `else` item branch alone 774 (4096 B) and on the marker branch alone 818 (4115 B); `real_point3d_set` on nudge 1
// alone 806 (4107 B) and on predicted `position` alone 807 (4107 B); `dot3f_kij` on flow dots alone 808 (4106 B);
// existing `item_cross_product` on marker both 808 (4102 B), marker and tail `forward` 816 (4110 B), tail both 816
// (4110 B), and tail `forward` alone 818 (4111 B). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GB r181 (17 untried compiled fast trials across 2 batches on the 748 base with all 15 matched peers
// 0x10b190, 0x10b360, 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0,
// 0x181db0, 0x170d70, 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2,
// fr=0x14c; body unchanged): swapped `physics_gravity_get() * dt` subtraction order, switch #1 with `case 4:` before
// `case 1:`/`case 3:`, and 1-bit `s_item::object_flags` bitfields for bits 8, 14 and 29 via `TEST_FIELD_BIT` all tie
// 748 (4096 B, fr=0x14c); `basis_dot_xzy` on flow's two dots alone 751 (4114 B); cross-TU `rotate_direction` on the
// `else` branch alone 752 (4096 B) and on the marker branch alone 800 (4101 B); tail `up`/`forward` pointers with
// `cross3f_staged` 752 (4098 B); typed `s_location` member at `+0x1c` in `s_collision_result_1697c0` 797 (4098 B);
// 0x10b360-style tail cross (`item_cross_product` + staged `forward` components) with `up`/`forward` pointers 799
// (4102 B), without pointers using `item_cross_product` 814 (4113 B) or `cross3f_staged` 820 (4122 B);
// `function_x84d9e8` on the marker branch alone 801 (4100 B) and on the `else` branch alone 822 (4108 B); shared
// `s_item_header` pool-data pointer local across entry and case 4 801 (4096 B); single logical `||` in case 4 803
// (4096 B); direct `g_510c54->rate` in gravity subtractions only 838 (4102 B); positive-dot `slow` compare `> -1.5f`
// 861 (4102 B). Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 lane GA r184 (12 untried compiled fast trials on the 748 base with all 15 matched peers 0x10b190, 0x10b360,
// 0x10b4d0, 0x10c880, 0x10ca80, 0x10d5f0, 0x10d710, 0x109a00, 0x146320, 0x168f40, 0x1697c0, 0x181db0, 0x170d70,
// 0x1ecf50 and 0x1eb550 MATCH every run, 0 caveats on 0x10b850; control 748 at 4096/4096 B, +0x2, fr=0x14c; body
// unchanged): point-first predicted `position`, non-compound gravity subtractions, `TEST_FIELD_BIT` no-gravity reusing
// `update_position`, flow `0.0f - dot` with `1.5f > lift`, `0.0f - item_dot` in `slow`, case-4 byte-offset `+2`
// `TEST_FIELD_BIT`, and typed `s_item_collision_data` flow material lookup all tie 748 (`4096 B`, identical code);
// `0x10ca80`-style bit-29 bitfield test and store 789 (`4101 B`); in-place `+=` second nudge 805 (`4097 B`); existing
// `item_cross_product` on marker `matrix.left` alone 815 (`4110 B`); SSE ternary abs in flow alone 871 (`4114 B,
// fr=0x148`, dropping the x87 `fabs` cell); settle-first condition + `if/else` bounce correction on 748 891 (`4133 B`).
// Still BLOCKED-BY 0x16a040. Body unchanged at 748.
// M3 AC r796 (control 748). Retail and the opening body both call 0x1697c0 directly. Calling 0x16a040
// still leaves it out of line (861). collision_test_points expands correctly (855). vehicle_magnitude 871,
// vehicle_cross for the flow side 938, both 927, both with collision_test_points 925. Together these share
// the ray and flow at +0xb8 with all 24 call targets correct. Frame 0x130 vs 0x12c, carrier at +0x37 vs
// +0x10. No change to 0x16a040 needed for slot reuse. Entry flag stores and gravity reload still differ.
// function_bf5d0 at +0x112 837 (extra call), function_0bfe20 on bit 29 854 (memory OR, one flags read),
// test_bit on the four dword tests 959 when linked. function_f8070 for spin alone / with word_flags_set
// 819/870 (extra call). Sharing field_bit_test with the biped users 811, with function_0bfe20 864,
// on the 0x130 frame at the four byte stores / all eight flag tests 913/915. No carrier slot reuse.
// contact_dot for the three normal projections / all five / with dot3f for flow 797/767/797, with
// vector3f_scale on angular velocity 743 (4115 B, k added last on all three, most gains after the marker,
// NOT kept, five fewer differences and the two parts alone regress). Scaled angular projection alone /
// incoming dots alone / flow dots alone 844/760/760. function_1f087b for flow / both bases 927/749
// (last call back at row 871), cross_k_split_23de50 for both bases 791. Shared ray with the contact
// cross, separate normal and flow dots and ordered magnitude 925. Typed point, plane, object, node,
// location and word/dword face views on the vehicle / contact forms 894/902. Both get all three
// normal sums in retail's j, i, k order. On the latter, early settled and collision word 901,
// plus split admission with one count store and two correction branches 900, plus typed support,
// material and tag fields 905. Body unchanged.
// M3 lane 16 r298 (fast screens with 0x10b4d0, 0x10c880, 0x10b360, 0x10d5f0, 0x10ca80, 0x10d710 and 0x10b190, all MATCH
// each run; control 748 at 4096 B, frame 0x14c). HELD LEAD, NOT kept: 475 (4098 B, first +0x3e, frame 0x12c as retail,
// fast and full check agree), but the full check loses 0x185be0 and 0x2d140, two register flips of 2 each from what is
// built ahead of them. The form, every part an existing helper in place of code written out here: field_bit_test for
// the entry, resting and no-gravity tests, biped_orientation_flag_set under the bit-29 test, collision_test_points for
// the ray (all three moved to shared headers, their other users unchanged), point_offset_along_vector for the
// predicted position, vector3f_scale for the settle spin, vector3f_add_scaled, dot3f and cross3f throughout,
// word_flags_set for flags 5 and 6; the impact record typed to its whole 0x5c bytes and used for the hit in place of
// the two references and raw offsets; `settled` and the record declared ahead of the 0x109a00 call and `surface`
// ahead of 0x10c880 (retail stores all three there); `update_position` only for its own meaning; the settle test as
// `((surface && floor && slow) || (slow && item->value_13a >= 4)) && !(collision.value_58 & 0x20)` (retail tests slow
// at 0x10bb83 and 0x10bc0d); the flow's side speed as `x >= 0.0f ? x : -x` (retail's compare and subtract from zero);
// `case 4:` with `default: __assume(0);` in the settle switch (the query flags lack bit 1, so type 2 cannot come back).
// The opening, gravity, velocity and closing calls then have no differing rows but registers; left: the marker and
// item rotations and their crosses (operand order), and the switch's `dec eax; je` to the next instruction.
// Parts on that form: the first nudge alone through the offset helper 441 (4102 B; the two nudges then differ in form),
// both through it 540. On the 441 form: main's settle test 755; case 4's definition bit through field_bit_test 448. On
// the 441 form with bit 29 through a fresh object read (478, 4111 B): main's settle test 718; main's settle switch
// default 864; fabs for the side speed 655 (another frame size); the rotations through 0x170d70 478; the first tail
// cross through cross3f 478; update_position cleared ahead of the velocity copy 478; one count store after the test
// 643. Layout noise (unread locals ahead of the body, diagnostic) moves these forms between 441 and 586, always below
// main. On the earlier form with one count store: the correction as if / else 666 (4076 B) for main's ternary 637; no
// assume on the default 874; settle flags through word_flags_set without the spin scale 711; position after the count
// clear 637, before it 639; up / forward pointers in the tail 635; both tail crosses through cross3f 636; the rotations
// through 0x84d9e8 674, through the shared direction rotation 642; case 4 with a named target 653, with a fresh object
// read 642. Body unchanged.
// @retail 0x10b850
void __stdcall function_10b850(long object_index)
{
    s_item *item = ITEM_GET(object_index);
    byte *definition = g_4e3b44[item->definition_index & 0xffff].bytes;
    if (!(bool)((item->object_flags >> 8) & 1)) return;
    if (!(bool)((item->object_flags >> 29) & 1) && object_index != NONE && *(short *)((byte *)item + 0x112) != NONE)
        item->object_flags |= 0x20000000;
    function_10b360(object_index);
    if (!(item->flags_c1 & 1))
    {
        real dt = g_510c54->rate;
        vector3f local_c01284_3 = item->linear_velocity;
        vector3f carrier_delta;
        bool carrier = function_109a00(object_index, &carrier_delta, true, &local_c01284_3);
        vector3f velocity = item->linear_velocity;
        vector3f angular = item->angular_velocity;
        bool update_position = ((*(dword *)(definition + 0xbc) >> 2) & 1) != 0;
        bool settled = false;
        if (!update_position)
        {
            velocity.k -= physics_gravity_get() * dt;
            local_c01284_3.k -= physics_gravity_get() * dt;
        }
        point3f position = {velocity.i*dt + item->position.x, velocity.j*dt + item->position.y, velocity.k*dt + item->position.z};
        vector3f ray = {position.x-item->position.x, position.y-item->position.y, position.z-item->position.z};
        s_collision_result_1697c0 collision;
        collision.unknown24 = NONE;
        update_position = true;
        if (function_1697c0(0x24909c0d, &item->position, &ray, item->ignore_object_index, NONE, &collision))
        {
            byte *hit = (byte *)&collision;
            vector3f const &normal = *(vector3f *)(hit + 0x28);
            point3f const &point = *(point3f *)(hit + 8);
            bool floor = normal.k > 0.707099974155426f;
            bool slow = 1.5f > -item_dot(local_c01284_3, normal);
            position.x += normal.i*0.05f;
            position.y += normal.j*0.05f;
            position.z += normal.k*0.05f;
            function_10c880(object_index, (s_item_impact const *)&collision, &velocity, &position);
            bool surface = false;
            switch (collision.type)
            {
            case 1:
            case 3:
                surface = true;
                break;
            case 4:
                {
                    long other = *(long *)(hit + 0x40);
                    s_item_header *header = &((s_item_header *)g_4e0300->data)[other & 0xffff];
                    if (((1 << header->type) & 0x3c0) != 0)
                        surface = true;
                    else
                        surface = TEST_FIELD_BIT((((s_object_definition const *)g_4e3b44[header->item->definition_index & 0xffff].bytes)->flags >> 6) & 1);
                }
                break;
            }
            if (((surface && floor) || item->value_13a >= 4) && slow && !(collision.value_58 & 0x20))
            {
                position = point;
                item->value_13a = 0;
                function_10d710(object_index, &normal, &point, &position);
                velocity = *g_4687a4;
                real dot = item_dot(angular, normal);
                angular.i = normal.i*dot; angular.j = normal.j*dot; angular.k = normal.k*dot;
                item->spin_axis = normal;
                update_position = false;
                settled = true;
                function_b9b90(object_index, true);
                switch (collision.type)
                {
                case 1:
                case 3:
                    ((s_item_flags_view_10b850 *)item)->flag5 = true; ((s_item_flags_view_10b850 *)item)->flag6 = false;
                    item->bsp_index = g_4686c4;
                    item->surface_index = collision.surface_index;
                    item->material_index = collision.material_index;
                    item->value_136 = collision.value_58;
                    item->value_137 = collision.value_59;
                    break;
                default:
                    {
                        long other = *(long *)(hit + 0x40);
                        short node = *(short *)(hit + 0x46);
                        transform4x3f *matrix = function_b8bd0(other, node);
                        ((s_item_flags_view_10b850 *)item)->flag5 = false; ((s_item_flags_view_10b850 *)item)->flag6 = true;
                        *(long *)((byte *)item + 0x13c) = other;
                        *((byte *)item + 0x13b) = (byte)node;
                        function_142700(matrix, &point, (point3f *)((byte *)item + 0x140));
                    }
                    break;
                }
            }
            else
            {
                if (slow)
                {
                    long count = item->value_13a + 1;
                    item->value_13a = count > 254 ? 254 : (byte)count;
                }
                else item->value_13a = 0;
                real dot = item_dot(local_c01284_3, normal);
                real correction = (surface && floor) || -dot > 1.0f ? dot * -1.4f : dot * -1.8f;
                if (collision.type != 1 && collision.type != 3 && correction > 15.0f) correction = 15.0f;
                if ((collision.value_58 & 0x20) && collision.type == 1)
                {
                    byte *materials = *(byte **)((byte *)g_4e0340 + 0x2c);
                    long material = *(short *)(materials + *(long *)(hit + 0x50)*8 + 6);
                    vector3f flow;
                    if (function_181db0(material, &flow))
                    {
                        real length = function_30bf0(&flow);
                        if (length != 0.0f)
                        {
                            real amount = g_510c54->rate * 12.0f;
                            vector3f side = item_cross(normal, flow);
                            real along_side = item_dot(side, local_c01284_3);
                            if (fabs(along_side) < 3.25f) item_add_scaled(&velocity, side, along_side < 0.0f ? -amount : amount);
                            real along_flow = item_dot(flow, velocity);
                            if (along_flow < length) item_add_scaled(&velocity, flow, along_flow < 0.0f ? -amount : amount);
                            real lift = -dot;
                            if (lift < 1.5f) lift = 1.5f;
                            correction = lift * 1.8f;
                        }
                    }
                }
                item_add_scaled(&velocity, normal, correction);
                position = point;
                if (function_168f40(0x24909c0d, (s_vehicle_ray const *)&position, object_index, NONE))
                {
                    position.x = point.x + normal.i*0.05f;
                    position.y = point.y + normal.j*0.05f;
                    position.z = point.z + normal.k*0.05f;
                }
                if (function_168f40(0x24909c0d, (s_vehicle_ray const *)&position, object_index, NONE)) position = item->position;
            }
            item->ignore_object_index = NONE;
        }
        if (update_position) function_b75a0(object_index, &position, NULL, NULL, (s_location *)((byte *)&collision + 0x1c), false);
        if (carrier) item_add_scaled(&velocity, carrier_delta, 1.0f);
        function_b7740(object_index, &velocity, &angular, false);
        function_1c4b00(object_index, &velocity, &angular, 1);
        if (settled) function_10d5f0(object_index);
        if (TEST_FIELD_BIT((item->object_flags >> 14) & 1)) function_bb950(object_index, true, real_to_long((real)g_510c54->field_2_3 * 15.0f));
    }
    if (TEST_FIELD_BIT(item->flag4))
    {
        s_object_marker marker;
        if ((item->flags_c1 & 1) && function_b8d30(object_index, 0xc0000c1, &marker, 1, false))
        {
            transform4x3f matrix = marker.matrix;
            rotate_vector_146320(&matrix.forward, &item->spin_axis, item->spin_sine, item->spin_cosine);
            rotate_vector_146320(&matrix.up, &item->spin_axis, item->spin_sine, item->spin_cosine);
            cross3f_staged(&matrix.up, &matrix.forward, &matrix.left);
            cross3f_staged(&matrix.left, &matrix.up, &matrix.forward);
            function_30bf0(&matrix.forward); function_30bf0(&matrix.left); function_30bf0(&matrix.up);
            function_b92d0(object_index, &marker, &matrix);
        }
        else
        {
            rotate_vector_146320(&item->forward, &item->spin_axis, item->spin_sine, item->spin_cosine);
            rotate_vector_146320(&item->up, &item->spin_axis, item->spin_sine, item->spin_cosine);
        }
        function_30bf0(&item->up);
        vector3f side;
        cross3f_staged(&item->up, &item->forward, &side);
        cross3f_staged(&side, &item->up, &item->forward);
        function_30bf0(&item->forward);
    }
}


struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

/* a damage event (0x88 bytes) */
struct s_type_1e6529
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	long unknown1c;
	short unknown20;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real unknown54;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	c_type_47f957 unknown7c;
	short unknown7e;
	byte unknown80[4];
	bool unknown84;
	byte unknown85[3];
};


#include "object_queries.h"
struct s_16eb20_block;
void function_16eb20(s_16eb20_block const *);
void function_bc190(long, s_damage_owner *);
void function_d6660(s_type_1e6529 *, long);
long __stdcall function_d6c80(s_type_1e6529 *, long);
void function_bba20(long);
long function_184000(long index, long bit);
void __stdcall function_b8540(long);

/* updates an item each tick: drops it when what it rests on goes away, damps its spin and counts down
   its timer (a damage event at zero); returns whether it is still active */
// @retail 0x10b4d0
bool __stdcall function_10b4d0(long object_index)
{
    s_item *item;
    byte *definition;
    item = ITEM_GET(object_index);
    definition = g_4e3b44[item->definition_index & 0xffff].bytes;
    bool result = false;
    if ((bool)((item->object_flags >> 8) & 1))
    {
        if (item->flags_c1 & 1)
        {
            if (!(bool)((*(dword *)(definition + 0xbc) >> 2) & 1))
            {
                if (TEST_FIELD_BIT(item->flag5) && item->bsp_index == g_4686c4)
                {
                    if (item->value_136 & 8)
                    {
                        if (!(byte)function_184000(item->surface_index, item->value_137))
                        {
                            vector3f velocity;

                            word_flags_set(&item->flags_word, 5, false);
                            vector3f_scale(g_4687bc, g_510c54->rate * g_51e9c4->unknown0, &velocity);
                            function_10cf80(&velocity, object_index, false);
                        }
                        result = true;
                    }
                }
                else if (TEST_FIELD_BIT(item->flag6))
                {
                    long other = *(long *)((byte *)item + 0x13c);
                    if (function_badc0(other, ~0UL))
                    {
                        point3f point;
                        transform4x3f_apply_point(function_b8bd0(other, *((byte *)item + 0x13b)),
                            (point3f *)((byte *)item + 0x140), &point);
                        function_10d710(object_index, &item->spin_axis, &point, NULL);
                    }
                    else
                    {
                        vector3f velocity;

                        vector3f_scale(g_4687bc, g_510c54->rate * g_51e9c4->unknown0, &velocity);
                        word_flags_set(&item->flags_word, 6, false);
                        function_10cf80(&velocity, object_index, false);
                    }
                    result = true;
                }
            }
            if (TEST_FIELD_BIT(item->flag4))
            {
                vector3f_scale(&item->angular_velocity, 0.9f, &item->angular_velocity);
                function_10d5f0(object_index);
                result = true;
            }
        }
        if (!(item->flags_c1 & 1))
        {
            function_bba20(object_index);
            result = true;
        }
        if (item->value_12e > 0)
        {
            --item->value_12e;
            if (g_4e6948->mode != 4 && item->value_12e == 0)
            {
                s_damage_owner owner;
                function_bc190(object_index, &owner);
                long damage_index = *(long *)(definition + 0x110);
                if (damage_index != NONE)
                {
                    point3f position;
                    s_type_1e6529 data;
                    function_b9dd0(object_index, &position);
                    function_d6660(&data, damage_index);
                    *(byte *)&data.unknown84 = 4;
                    data.owner = owner;
                    data.unknown54 = 1.0f;
                    object_get_root_location(object_index, (s_location *)&data.unknown1c);
                    data.origin = position;
                    data.position = position;
                    function_d6c80(&data, NONE);
                }
                function_176780(object_index, (s_effect_owner const *)&owner, 0.0f, *(long *)(definition + 0x128), 0.0f, NULL, NULL);
                function_b8540(object_index);
            }
            result = true;
        }
        if (item->location_c8 != NONE && *(long *)(definition + 0x104) > 0)
            function_16eb20((s_16eb20_block *)(definition + 0x104));
    }
    else
    {
        if (item->parent_index != NONE && *(long *)(definition + 0x104) > 0)
            function_16eb20((s_16eb20_block *)(definition + 0x104));
    }
    function_10b850(object_index);
    return result;
}

// @flags /O2 /arch:SSE /Gr
/* ITEMS.CPP: the item object type (weapons, equipment and garbage; its
   definition is at 0x467c08) */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "sound_sources.h"
#include "vector_products.h"
#include "vector_scale.h"
#include "bit_vector.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "axis_rotation.h"
#include "collision_test_points.h"
#include "game_time_step.h"

/* an object's axes */
struct s_object_axes
{
	vector3f forward;
	vector3f up;
};

/* an object's velocities */
struct s_object_velocities
{
	vector3f linear;
	vector3f angular;
};

/* the object part of an item: the fields every object has */
struct s_item_object
{
	long definition_index;
	union
	{
		dword flags;
		struct { dword : 7; dword flag7 : 1; };
	};
	byte unknown008[0x14 - 8];
	long parent_index;
	byte unknown018[0x28 - 0x18];
	s_location location;
	byte unknown030[0x64 - 0x30];
	point3f position;
	s_object_axes axes;
	s_object_velocities velocities;
	byte unknown0a0[0xc1 - 0xa0];
	byte flags_c1;
	short location_c2;
	long location_c4;
	long location_c8;
	byte unknown0cc[0x112 - 0xcc];
	short node_orientations_offset;
	byte unknown114[0x12c - 0x114];
};

/* the structure surface an item rests on */
struct s_item_surface
{
	short bsp_index;
	short instance_index;
	short surface_index;
	byte surface_flags;
	byte plane_index;
};

/* the object an item rests on, and where, in the space of its node */
struct s_item_support
{
	long object_index;
	point3f point;
};

/* an item's spin: the axis and one tick's turn */
struct s_item_spin
{
	vector3f axis;
	real sine;
	real cosine;
};

/* how the item rests: the slow impacts it has had in a row (it comes to rest at four), then the structure surface or the
   object that holds it (the item part's flags 5 and 6 tell which) */
struct s_item_rest
{
	s_item_surface surface;
	byte unknown8[2];
	byte slow_impact_count;
	byte support_node_index;
	s_item_support support;
};

/* the item part (from +0x12c) */
struct s_item_data
{
	union
	{
		byte flag_byte;
		word flags;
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
	s_item_rest rest;
	long ignore_object_index;
	long creation_time;
	long unit_index;
	s_item_spin spin;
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

/* the item (the object data) */
struct s_item
{
	s_item_object object;
	s_item_data item;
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

/* the item's marker of that name; false when it has none */
static inline bool item_marker_get(long item_index, long marker_name, s_object_marker *marker)
{
	return function_b8d30(item_index, marker_name, marker, 1, false) != 0;
}

void __stdcall function_b9b90(long object_index, bool disable);
point3f *function_b9dd0(long object_index, point3f *result);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// @retail 0x10c850
void function_10c850(long item_index)
{
	s_item *item = ITEM_GET(item_index);

	function_b9b90(item_index, false);
	item->item.rest.slow_impact_count = 0;
	_ReadWriteBarrier();
	item->item.flag5 = false;
}

#pragma function(_ReadWriteBarrier)

// @retail 0x10cf50
bool function_10cf50(long item_index)
{
	bool result = false;
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.flag0) && !TEST_FIELD_BIT(item->item.flag1))
		result = true;
	return result;
}

// @retail 0x10da60
void function_10da60(long item_index, point3f *position)
{
	s_item *item = ITEM_GET(item_index);

	if (TEST_FIELD_BIT(item->item.flag0))
	{
		s_object_marker marker;

		function_b8d30(item->item.unit_index, 0x4000095, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		function_b9dd0(item_index, position);
	}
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
		vector3f_scale_in_place(v, 1.0f / length);
	}
	return length;
}

// @retail 0x10d5f0
void function_10d5f0(long item_index)
{
	s_item *item = ITEM_GET(item_index);
	vector3f axis = item->object.velocities.angular;
	real length = item_axis_normalize(&axis);

	if (length > 0.001f && !(item->object.flags_c1 & 1))
	{
		real angle = length * g_510c54->rate;

		item->item.flag4 = true;
		/* stored through a pointer: retail sets the flag before the copy */
		vector3f *spin_axis = &item->item.spin.axis;
		*spin_axis = axis;
		item->item.spin.sine = (real)sin(angle);
		item->item.spin.cosine = (real)cos(angle);
	}
	else
	{
		item->item.flag4 = false;
		/* through a pointer: retail clears the flag before loading the zero */
		real *sine = &item->item.spin.sine;
		*sine = 0.0f;
		item->item.spin.cosine = 1.0f;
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

	if (item->object.parent_index == NONE && (item->object.flags_c1 & 1) && TEST_FIELD_BIT(item->item.flag5) && item->item.rest.surface.bsp_index != g_4686c4)
	{
		vector3f vector;
		s_collision_result_1697c0 collision;

		vector.i = g_4687bc->i * 0.1f;
		vector.j = g_4687bc->j * 0.1f;
		vector.k = g_4687bc->k * 0.1f;
		collision.unknown24 = NONE;
		if (function_1697c0(0x24909c0d, &item->object.position, &vector, item->item.ignore_object_index, NONE, &collision) &&
			(collision.type == 1 || collision.type == 3))
		{
			item->item.rest.surface.bsp_index = g_4686c4;
			item->item.rest.surface.instance_index = collision.surface_index;
			item->item.rest.surface.surface_index = collision.material_index;
			item->item.rest.surface.surface_flags = collision.value_58;
			item->item.rest.surface.plane_index = collision.value_59;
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

	ITEM_GET(item_index)->object.flags |= 0x1000;
	item->item.spin.sine = 0.0f;
	item->item.spin.cosine = 1.0f;
	item->item.ignore_object_index = NONE;
	item->item.unit_index = NONE;
	item->item.spin.axis = *g_4687b0;
	ITEM_GET(item_index)->item.creation_time = g_510c54->game_time;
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
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword flag3 : 1;
			dword flag4 : 1;
			dword flag5 : 1;
			dword : 26;
		};
	};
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

	if (!TEST_FIELD_BIT(item->item.flag0))
	{
		s_item_definition *definition = (s_item_definition *)g_4e3b44[item->object.definition_index & 0xffff].bytes;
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
		if (iteration.item->item.value_12e > 0)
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
	if (TEST_FIELD_BIT(item->item.flag0))
		result = ((s_item_unit *)ITEM_GET(item->item.unit_index))->player_index != NONE;
	return result;
}

// @retail 0x10ccc0
void function_10ccc0(long item_index)
{
	bool held_by_player = item_held_by_player(item_index);
	s_item *item = ITEM_GET(item_index);

	if (held_by_player)
		item->item.flag3 = true;
	else
		item->item.flag3 = false;
	if (((1 << ((s_item_header *)g_4e0300->data)[item_index & 0xffff].type) & 4) && TEST_FIELD_BIT(item->item.flag16c_6))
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
	s_item_definition *definition = (s_item_definition *)g_4e3b44[item->object.definition_index & 0xffff].bytes;

	if (item->item.value_12e == 0)
	{
		real delay = item_real_random_range(definition->delay_lower, definition->delay_upper);
		s_item *owner_item = ITEM_GET(item_index);
		s_effect_owner owner;

		owner.unknown4 = owner_item->object.location_c8;
		owner.unknown0 = owner_item->object.location_c4;
		owner.unknown8 = owner_item->object.location_c2;
		function_176780(item_index, &owner, 0.0f, definition->effect_tag_index, 0.0f, NULL, NULL);
		item->item.value_12e = (short)real_to_long((real)g_510c54->field_2_3 * delay);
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
	if (item->object.definition_index != NONE)
		function_16e5e0((s_predicted_resource_block *)(g_4e3b44[item->object.definition_index & 0xffff].bytes + 0xb4), 1);
	item->item.flag1 = false;
	item = ITEM_GET(object_index);
	item->object.flags &= ~0x80;
	if (!(bool)((item->object.flags >> 8) & 1) && g_4de2f4 && *(byte *)g_4de2f4)
		function_b8600(object_index, 0);
	item = ITEM_GET(object_index);
	if (*(byte *)&item->object.flags & 1)
	{
		item->object.flags &= ~1;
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

	if (item->object.parent_index != NONE)
		function_b9a90(item_index);
	item->item.flag_byte |= 2;
	item = ITEM_GET(item_index);
	if (!(item->object.flags & 1))
	{
		if (function_b9d20(item_index))
			function_bef30(item_index, 1, 0, 0, false);
		item->object.flags |= 1;
		function_b8b70(item_index);
	}
	item = ITEM_GET(item_index);
	function_b7300(item_index);
	if ((bool)((item->object.flags >> 8) & 1))
		function_b87b0(item_index);
	item->object.flags |= 0x80;
	function_b7290(item_index);
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
struct s_bsp3d;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real function_30bf0(vector3f *vector);
void function_b75a0(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool flag);

/* the cross product a x b, the j and k components computed before the
   stores, so result may be either input */
static inline void item_cross_product(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;

	result->i = a->j * b->k - a->k * b->j;
	result->j = j;
	result->k = k;
}

// @retail 0x10b360
void function_10b360(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	byte *definition = g_4e3b44[item->object.definition_index & 0xffff].bytes;
	if (item->object.parent_index == NONE && !TEST_FIELD_BIT(item->object.flag7) &&
		(definition[0xbc] & 1) && !(fabs(item->object.axes.up.k - 1.0f) < 0.0001f))
	{
		item->object.axes.up = *g_4687b0;
		vector3f *up = &item->object.axes.up;
		vector3f *forward = &item->object.axes.forward;
		vector3f side;
		item_cross_product(&item->object.axes.up, &item->object.axes.forward, &side);
		item_cross_product(&side, up, forward);
		if (function_30bf0(forward) == 0.0f)
			*forward = *g_4687a8;
		function_b75a0(object_index, &item->object.position, forward, up, &item->object.location, false);
	}
}
vector3f *random_unit_vector(dword *seed, vector3f *result);
struct s_location;
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity);

struct s_item_collision_surface
{
	short plane_index;
	byte unknown02[4];
	short material_index;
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
	short instance_index = item.item.rest.surface.instance_index;
	if (instance_index == NONE)
	{
		s_item_collision_data *collision = (s_item_collision_data *)g_4e0340;
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
	}
	else
	{
		s_item_collision_bsp *bsp = (s_item_collision_bsp *)g_4e0348;
		s_item_collision_instance const &instance = bsp->instances[instance_index];
		s_item_collision_data *collision = (s_item_collision_data *)(bsp->sections + instance.section_index * 0xc8 + 0x70);
		bsp3d_get_plane((s_bsp3d *)collision, collision->surfaces[item.item.rest.surface.surface_index].plane_index, &plane);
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
	if (TEST_FIELD_BIT(item->item.flag7) || item->object.parent_index != NONE || (item->item.flag_byte & 1))
		return;

	if (trigger_effect && g_4e6948->state != 2)
	{
		s_item_definition *definition = (s_item_definition *)g_4e3b44[item->object.definition_index & 0xffff].bytes;
		if (TEST_FIELD_BIT(definition->flag1))
			function_10d4e0(item_index);
	}

	vector3f spin;
	s_object_marker marker;

	if (TEST_FIELD_BIT(item->item.flag5))
	{
		if (!(0.0001f > length_sq3f(impulse)))
		{
			if (item_marker_get(item_index, 0xc0000c1, &marker))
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
	if (item->item.ignore_object_index == NONE && (item->object.flags_c1 & 1) &&
		(TEST_FIELD_BIT(item->item.flag5) || TEST_FIELD_BIT(item->item.flag6)))
	{
		vector3f axis;
		if (item_marker_get(item_index, 0xc0000c1, &marker))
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
		velocity.i = item->object.velocities.linear.i + impulse->i;
		velocity.j = item->object.velocities.linear.j + impulse->j;
		velocity.k = item->object.velocities.linear.k + impulse->k;
		vector3f_add(&spin, &item->object.velocities.angular, &angular_velocity);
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
	byte unknown34[8];
	long instance_index;
	long object_index;
	byte unknown44[2];
	short node_index;
	byte unknown48[8];
	long surface_index;
	byte unknown54[4];
	byte surface_flags;
	byte plane_index;
	byte unknown5a[2];
};

real function_1201a0(vector3f *v, vector3f const *fallback);
void function_188180(long tag_index, long object_index, long index, long variant, c_type_47f957 material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
dword vector3d_compress(vector3f const *vector);
long function_1895f0(s_sound_position const *position, real scale, long tag_index);

// @retail 0x10c880
void function_10c880(long item_index, vector3f const *velocity, s_item_impact const *impact, point3f const *point)
{
	s_item_header *headers = (s_item_header *)g_4e0300->data;
	s_item *item = headers[item_index & 0xffff].item;
	s_item_impact_definition *definition = (s_item_impact_definition *)g_4e3b44[item->object.definition_index & 0xffff].bytes;
	vector3f direction = *velocity;
	real scale = function_1201a0(&direction, g_4687bc) * (1.0f / 3.0f);
	scale = scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
	long effect_index = definition->effect_index;
	if (effect_index != NONE)
	{
		long kind = definition->kind;
		if (impact->type == 4)
		{
			s_item_impact_definition *other_definition = (s_item_impact_definition *)g_4e3b44[headers[impact->object_index & 0xffff].item->object.definition_index & 0xffff].bytes;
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
		sound.location = item->object.location;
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
            if ((bool)((item->object.flags >> 29) & 1))
                function_bfa40(object_index, 0);
            item->object.flags &= ~0x20000000;
        }
        item->item.flag0 = true;
        item->item.flag2 = true;
        item->item.unit_index = *owner_reference;
        data = objects->data;
        byte *current = *(byte **)(data + (object_index & 0xffff) * 12 + 8);
        if (current[4] & 1)
        {
            *(dword *)(current + 4) &= ~1;
            if (function_b9d20(object_index))
                function_bef30(object_index, 0, 1, 0, false);
            function_b8b70(object_index);
        }
        item->item.flag1 = false;
        function_bb950(object_index, false, NONE);
        item->item.flag5 = false;
        item->item.flag6 = false;
        item->item.flag7 = false;
        *(long *)((byte *)item + 0x28) = NONE;
        *(short *)((byte *)item + 0x2c) = NONE;
        *(short *)((byte *)item + 0x2e) = g_4686c4;
        function_10dad0(object_index);
        function_a7a60(object_index);
        byte type = g_4e0300->data[(object_index & 0xffff) * 12 + 3];
        if ((1 << type) & 4)
        {
            if (TEST_FIELD_BIT(item->item.flag16c_6))
                function_15e250(object_index, *owner_reference);
            function_1060a0(object_index, *owner_reference);
            function_10ccc0(object_index);
            return;
        }
    }
    else
    {
        long old_owner = item->item.unit_index;
        if (g_4e6948->state == 1)
        {
            bool add = true;
            if (TEST_FIELD_BIT(item->item.flag3) && header[3] == 2 && function_100f00(object_index) &&
                !(((byte *)item)[0x12d] & 1))
                add = false;
            function_bb950(object_index, add, real_to_long((real)g_510c54->field_2_3 * 30.0f));
        }
        data = objects->data;
        s_item *current = *(s_item **)(data + (object_index & 0xffff) * 12 + 8);
        current->item.creation_time = g_510c54->game_time;
        *item_flags &= 0xf6;
        item->item.unit_index = NONE;
        function_10dad0(object_index);
        function_a7870(object_index);
        byte type = g_4e0300->data[(object_index & 0xffff) * 12 + 3];
        if (((1 << type) & 4) && TEST_FIELD_BIT(item->item.flag16c_6) && g_55e4d0[g_4e9ae8->engine_index])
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
    if (item->object.parent_index == NONE && !(item->item.flag_byte & 1))
    {
        s_object_marker marker;
        if (item_marker_get(object_index, 0xc0000c1, &marker))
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
            *position = item->object.position;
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
        if (!(*(byte *)&item->object.flags & 1))
        {
            if (function_b9d20(weapon_index)) function_bef30(weapon_index, 1, 0, 0, false);
            item->object.flags |= 1;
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


/* marks the object's node orientations (at +0x112, when it has any) as standing
   or not, bit 29 of its flags; clearing the bit first rebuilds them from the
   node matrices (biped_orientation_flag_set of bipeds.cpp, for an item) */
static inline void item_node_orientations_set_valid(long object_index, bool valid)
{
	s_item *item = ITEM_GET(object_index);

	if (object_index != NONE && item->object.node_orientations_offset != NONE)
	{
		if (valid)
		{
			bit_vector_set(&item->object.flags, 29, true);
		}
		else
		{
			if (bit_vector_test(&item->object.flags, 29))
				function_bfa40(object_index, 0);
			bit_vector_set(&item->object.flags, 29, false);
		}
	}
}

/* a case that cannot come (retail keeps the last case's compare and jumps to
   the next instruction, which `__assume(0)` in the switch itself removes) */
static inline void unreachable_case(void)
{
	__assume(0);
}

/* moves an item while it is in motion: the carrier's movement and gravity, the line tested along the step, the impact's
   effect, then either coming to rest on structure or on an object, or bouncing off (and drifting along a flowing surface);
   a spinning item is turned about its spin axis, held at its marker when it has one */
// @retail 0x10b850
void __stdcall function_10b850(long object_index)
{
	s_item *item = ITEM_GET(object_index);
	s_item_definition *definition = (s_item_definition *)g_4e3b44[item->object.definition_index & 0xffff].bytes;

	bool in_motion = bit_vector_test(&item->object.flags, 8);
	if (in_motion)
	{
		bool orientations_valid = bit_vector_test(&ITEM_GET(object_index)->object.flags, 29);
		if (!orientations_valid)
			item_node_orientations_set_valid(object_index, true);
		function_10b360(object_index);
		if (!field_bit_test(item->object.flags_c1, 0))
		{
			real seconds = component_time_step();
			vector3f carrier_delta;
			vector3f velocity;
			vector3f angular_velocity;
			point3f end_point;
			bool came_to_rest = false;
			vector3f relative_velocity = item->object.velocities.linear;
			s_item_impact collision;

			bool carried = function_109a00(object_index, &carrier_delta, true, &relative_velocity);
			velocity = item->object.velocities.linear;
			angular_velocity = item->object.velocities.angular;
			bool no_gravity = bit_vector_test(&definition->flags, 2);
			if (!no_gravity)
			{
				velocity.k -= physics_gravity_get() * seconds;
				relative_velocity.k -= physics_gravity_get() * seconds;
			}
			point_offset_along_vector(&item->object.position, &velocity, seconds, &end_point);
			bool moved = true;
			if (collision_test_points(0x24909c0d, &item->object.position, &end_point, item->item.ignore_object_index, NONE,
				(s_collision_result_1697c0 *)&collision))
			{
				bool flat = collision.normal.k > 0.7071f;
				bool slow = -dot3f(&collision.normal, &relative_velocity) < 1.5f;
				bool can_rest = false;

				vector3f_add_scaled((vector3f *)&end_point, &collision.normal, 0.05f, (vector3f *)&end_point);
				function_10c880(object_index, &velocity, &collision, &end_point);
				switch (collision.type)
				{
				case 1:
				case 3:
					can_rest = true;
					break;
				case 4:
					{
						s_item_header *header = &((s_item_header *)g_4e0300->data)[collision.object_index & 0xffff];

						if ((1 << header->type) & 0x3c0)
						{
							can_rest = true;
						}
						else
						{
							s_item *other = header->item;
							s_object_definition *other_definition = (s_object_definition *)g_4e3b44[other->object.definition_index & 0xffff].bytes;

							can_rest = field_bit_test(other_definition->flags, 6);
						}
					}
					break;
				}
				if (((can_rest && flat && slow) || (slow && item->item.rest.slow_impact_count >= 4)) && !(collision.surface_flags & 0x20))
				{
					item->item.rest.slow_impact_count = 0;
					end_point = collision.point;
					function_10d710(object_index, &collision.normal, &collision.point, &end_point);
					velocity = *g_4687a4;
					moved = false;
					vector3f_scale(&collision.normal, dot3f(&angular_velocity, &collision.normal), &angular_velocity);
					item->item.spin.axis = collision.normal;
					came_to_rest = true;
					function_b9b90(object_index, true);
					switch (collision.type)
					{
					case 1:
					case 3:
						word_flags_set(&item->item.flags, 5, true);
						word_flags_set(&item->item.flags, 6, false);
						item->item.rest.surface.bsp_index = g_4686c4;
						item->item.rest.surface.instance_index = (short)collision.instance_index;
						item->item.rest.surface.surface_index = (short)collision.surface_index;
						item->item.rest.surface.surface_flags = collision.surface_flags;
						item->item.rest.surface.plane_index = collision.plane_index;
						break;
					case 4:
						{
							transform4x3f *matrix = function_b8bd0(collision.object_index, collision.node_index);

							word_flags_set(&item->item.flags, 5, false);
							word_flags_set(&item->item.flags, 6, true);
							item->item.rest.support.object_index = collision.object_index;
							item->item.rest.support_node_index = (byte)collision.node_index;
							function_142700(matrix, &collision.point, &item->item.rest.support.point);
						}
						break;
					default:
						unreachable_case();
					}
				}
				else
				{
					real scale;

					item->item.rest.slow_impact_count = slow ? (item->item.rest.slow_impact_count + 1 > 0xfe ? 0xfe : item->item.rest.slow_impact_count + 1) : 0;
					real approach = dot3f(&collision.normal, &relative_velocity);
					if ((can_rest && flat) || -approach > 1.0f)
						scale = approach * -1.4f;
					else
						scale = approach * -1.8f;
					if (collision.type != 1 && collision.type != 3)
					{
						if (scale > 15.0f)
							scale = 15.0f;
					}
					if (field_bit_test(collision.surface_flags, 5) && collision.type == 1)
					{
						vector3f flow;

						if (function_181db0(((s_item_collision_data *)g_4e0340)->surfaces[collision.surface_index].material_index, &flow))
						{
							real length = function_30bf0(&flow);

							if (length != 0.0f)
							{
								real step = component_time_step() * 12.0f;
								vector3f side;

								item_cross_product(&collision.normal, &flow, &side);
								real side_speed = dot3f(&side, &relative_velocity);
								if ((side_speed >= 0.0f ? side_speed : -side_speed) < 3.25f)
									vector3f_add_scaled(&velocity, &side, side_speed < 0.0f ? -step : step, &velocity);
								real flow_speed = dot3f(&flow, &velocity);
								if (flow_speed < length)
									vector3f_add_scaled(&velocity, &flow, flow_speed < 0.0f ? -step : step, &velocity);
								scale = -approach;
								scale = (scale < 1.5f ? 1.5f : scale) * 1.8f;
							}
						}
					}
					vector3f_add_scaled(&velocity, &collision.normal, scale, &velocity);
					end_point = collision.point;
					if (function_168f40(0x24909c0d, (s_vehicle_ray *)&end_point, object_index, NONE))
						vector3f_add_scaled((vector3f *)&collision.point, &collision.normal, 0.05f, (vector3f *)&end_point);
					if (function_168f40(0x24909c0d, (s_vehicle_ray *)&end_point, object_index, NONE))
						end_point = item->object.position;
				}
				item->item.ignore_object_index = NONE;
			}
			if (moved)
				function_b75a0(object_index, &end_point, NULL, NULL, &collision.location, false);
			if (carried)
				vector3f_add(&carrier_delta, &velocity, &velocity);
			function_b7740(object_index, &velocity, &angular_velocity, false);
			function_1c4b00(object_index, &velocity, &angular_velocity, true);
			if (came_to_rest)
				function_10d5f0(object_index);
			bool keeps_active = bit_vector_test(&item->object.flags, 14);
			if (keeps_active)
				function_bb950(object_index, true, real_to_long((real)g_510c54->field_2_3 * 15.0f));
		}
		if (TEST_FIELD_BIT(item->item.flag4))
		{
			s_object_marker marker;

			if (field_bit_test(item->object.flags_c1, 0) && item_marker_get(object_index, 0xc0000c1, &marker))
			{
				transform4x3f matrix = marker.matrix;

				rotate_vector_170d70(&matrix.forward, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				rotate_vector_170d70(&matrix.up, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				item_cross_product(&matrix.up, &matrix.forward, &matrix.left);
				item_cross_product(&matrix.left, &matrix.up, &matrix.forward);
				function_30bf0(&matrix.forward);
				function_30bf0(&matrix.left);
				function_30bf0(&matrix.up);
				function_b92d0(object_index, &marker, &matrix);
			}
			else
			{
				rotate_vector_170d70(&item->object.axes.forward, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
				rotate_vector_170d70(&item->object.axes.up, &item->item.spin.axis, item->item.spin.sine, item->item.spin.cosine);
			}
			vector3f side;
			function_30bf0(&item->object.axes.up);
			item_cross_product(&item->object.axes.up, &item->object.axes.forward, &side);
			item_cross_product(&side, &item->object.axes.up, &item->object.axes.forward);
			function_30bf0(&item->object.axes.forward);
		}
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
#if GAME_BUILD
	byte unknown84; /* a kind of damage and two flags: see damage.cpp */
#else
	bool unknown84;
#endif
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
    definition = g_4e3b44[item->object.definition_index & 0xffff].bytes;
    bool result = false;
    if ((bool)((item->object.flags >> 8) & 1))
    {
        if (item->object.flags_c1 & 1)
        {
            if (!(bool)((*(dword *)(definition + 0xbc) >> 2) & 1))
            {
                if (TEST_FIELD_BIT(item->item.flag5) && item->item.rest.surface.bsp_index == g_4686c4)
                {
                    if (item->item.rest.surface.surface_flags & 8)
                    {
                        if (!(byte)function_184000(item->item.rest.surface.instance_index, item->item.rest.surface.plane_index))
                        {
                            vector3f velocity;

                            word_flags_set(&item->item.flags, 5, false);
                            vector3f_scale(g_4687bc, g_510c54->rate * g_51e9c4->unknown0, &velocity);
                            function_10cf80(&velocity, object_index, false);
                        }
                        result = true;
                    }
                }
                else if (TEST_FIELD_BIT(item->item.flag6))
                {
                    long other = *(long *)((byte *)item + 0x13c);
                    if (function_badc0(other, ~0UL))
                    {
                        point3f point;
                        transform4x3f_apply_point(function_b8bd0(other, *((byte *)item + 0x13b)),
                            (point3f *)((byte *)item + 0x140), &point);
                        function_10d710(object_index, &item->item.spin.axis, &point, NULL);
                    }
                    else
                    {
                        vector3f velocity;

                        vector3f_scale(g_4687bc, g_510c54->rate * g_51e9c4->unknown0, &velocity);
                        word_flags_set(&item->item.flags, 6, false);
                        function_10cf80(&velocity, object_index, false);
                    }
                    result = true;
                }
            }
            if (TEST_FIELD_BIT(item->item.flag4))
            {
                vector3f_scale(&item->object.velocities.angular, 0.9f, &item->object.velocities.angular);
                function_10d5f0(object_index);
                result = true;
            }
        }
        if (!(item->object.flags_c1 & 1))
        {
            function_bba20(object_index);
            result = true;
        }
        if (item->item.value_12e > 0)
        {
            --item->item.value_12e;
            if (g_4e6948->mode != 4 && item->item.value_12e == 0)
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
        if (item->object.location_c8 != NONE && *(long *)(definition + 0x104) > 0)
            function_16eb20((s_16eb20_block *)(definition + 0x104));
    }
    else
    {
        if (item->object.parent_index != NONE && *(long *)(definition + 0x104) > 0)
            function_16eb20((s_16eb20_block *)(definition + 0x104));
    }
    function_10b850(object_index);
    return result;
}

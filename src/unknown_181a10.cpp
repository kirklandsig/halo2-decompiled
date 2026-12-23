// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "unknown_1cec30.h"
#include "unknown_181a10.h"
#include <float.h>
#include <xmmintrin.h>

/* The collector base owns an eight-byte allocation. Its derived collector
   separately owns the array of 0x30-byte entries. */
struct s_batch_contact;

class c_query_collector
{
public:
	virtual ~c_query_collector() {}
	virtual void collect(s_batch_contact const *) = 0;
	static void operator delete(void *block)
	{
		g_480118->allocate((long)block, 8, 0x1a);
	}
	real maximum;
};

// @retail 0x1827d0 deleting c_query_collector

struct s_query_collector_entries
{
	void *data;
	long count;
	dword capacity_and_flags;
	~s_query_collector_entries()
	{
		if (!(capacity_and_flags & 0x80000000))
			g_480118->allocate((long)data, (capacity_and_flags & 0x7fffffff) * 0x30, 0x12);
	}
};

struct source_2df020;
class class_2df020
{
public:
	void function_2df020(source_2df020 const *source);
};

class c_query_array_collector : public c_query_collector
{
public:
	virtual ~c_query_array_collector();
	/* retail table 0x453b90 slot 1 (0x2df020): the contact appended to
	   the array at +0x10; empty, every query here found nothing (0x183910
	   gave explosions no closest point, so their damage fell off as if
	   from far away) */
	virtual void collect(s_batch_contact const *contact)
	{
		((class_2df020 *)this)->function_2df020((source_2df020 const *)contact);
	}
	byte unknown08[8];
	s_query_collector_entries entries;
};

// @retail 0x181a10 deleting
c_query_array_collector::~c_query_array_collector()
{
}

class hkEntity;
long havok_entity_component_index_get(hkEntity const *entity);

struct s_query_node : s_node
{
	byte unknown10[8];
	long type;
	long unknown1c;
	hkEntity *entity;
};

struct s_query_hit
{
	vector3f normal;
	byte unknown0c[8];
	real fraction;
};

struct s_query_result
{
	point3f origin;
	vector3f direction;
	real fraction;
	vector3f normal;
};

// @retail 0x181a60 deleting c_query_callback

class c_nearest_query_callback : public c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit);
	s_query_result *result;
	long excluded_component;
	bool found;
};

/* the entity behind the last node of a hit's chain, if that node is one */
static __forceinline hkEntity *query_node_entity(s_node *node)
{
	s_query_node *last = (s_query_node *)node->get_last();
	if (last->type == 1)
		return last->entity;
	return 0;
}

// @retail 0x1829b0
void c_nearest_query_callback::query(s_node *node, s_query_hit const *hit)
{
	long excluded;
	if (hit->fraction < 1.0f)
	{
		real distance = hit->fraction;
		s_query_result *query_result = result;
		if (query_result->fraction > distance)
		{
			excluded = excluded_component;
			hkEntity *entity = excluded != NONE ? query_node_entity(node) : 0;
			bool include = true;
			if (entity && havok_entity_component_index_get(entity) == excluded)
				include = false;
			if (include)
			{
				vector3f normal;
				normal.i = hit->normal.i;
				normal.j = hit->normal.j;
				normal.k = hit->normal.k;
				if (dot3f(&normal, &query_result->direction) < 0.0f)
				{
					found = true;
					query_result->fraction = distance;
					result->normal = normal;
					fraction = distance;
				}
			}
		}
	}
}

// s_query_batch_result moved to include/unknown_181a10.h

class c_query_batch_collector : public c_query_collector
{
public:
	virtual void collect(s_batch_contact const *contact);
	s_query_batch_result *results;
	real scale;
	long count;
	long component_index;
};

class c_query_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual void slot5() {}
	virtual void slot6() {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void slot10() {}
	virtual void query(c_query_collector *collector) {}
};

struct s_query_component
{
	long unknown00;
	struct
	{
		dword unknown : 5;
		dword has_shape : 1;
		dword other : 26;
	} flags;
	byte unknown08[0x98 - 8];
	c_query_shape *shape;
	long unknown9c;
};

extern short g_54e898;

// @retail 0x1821d0
void __stdcall function_1821d0(long component_index, real scale,
	s_query_batch_result *results, long count)
{
	s_query_component *component = &((s_query_component *)g_51e9b8->data)[component_index & 0xffff];
	c_query_shape *shape = TEST_FIELD_BIT(component->flags.has_shape) ? component->shape : NULL;
	for (long i = 0; i < count; i++)
	{
		results[i].found = false;
		results[i].fraction = FLT_MAX;
		results[i].index = NONE;
		results[i].other_index = NONE;
		// read through a pointer: retail reloads the default material on every pass
		results[i].material.m_index = *(short const *)&g_54e898;
		results[i].flag2c = false;
	}
	if (shape)
	{
		c_query_batch_collector collector;
		collector.maximum = FLT_MAX;
		collector.results = results;
		collector.scale = scale;
		collector.count = count;
		collector.component_index = component_index;
		_control87(0x9001f, 0x8001f);
		_mm_setcsr(_mm_getcsr() | 0x1f80);
		shape->query(&collector);
		_mm_setcsr(_mm_getcsr() & ~0x3f);
		_clearfp();
		_control87(0x9001f, 0xfffff);
	}
}

struct s_bounded_ray
{
	__m128 from;
	__m128 to;
	bool flag;
};

class c_bounded_query_world
{
public:
	void cast_ray(s_bounded_ray const *ray, c_query_callback *callback);
	bool function_182800(struct s_vehicle_ray *ray_data, long excluded_component);
	byte unknown00[0x60];
	__m128 lower;
	__m128 upper;
};

static inline real query_coordinate_pin(real value, real lower, real upper)
{
	return lower > value ? lower : (value > upper ? upper : value);
}

struct s_vehicle_ray;

__forceinline real function_182801(real arg_0, real const *arg_1, real const *arg_2)
{
    return *arg_1 > arg_0 ? *arg_1 : (arg_0 > *arg_2 ? *arg_2 : arg_0);
}

/* casts a ray through the bounded world and reports the nearest hit. A member: retail's callers load the
   world straight into ESI and test it there (0xf6670, 0x206090), which a free function's argument does not give */
// @retail 0x182800
bool c_bounded_query_world::function_182800(s_vehicle_ray *ray_data, long excluded_component)
{
	s_query_result *result = (s_query_result *)ray_data;
	point3f end;
	end.x = result->origin.x + result->direction.i;
	end.y = result->origin.y + result->direction.j;
	end.z = result->origin.z + result->direction.k;
	s_bounded_ray ray;
	ray.flag = false;
	c_nearest_query_callback collector;
	collector.fraction = 1.0f;
	collector.result = result;
	collector.excluded_component = excluded_component;
	collector.result->fraction = FLT_MAX;
	point3f origin;
	origin.x = result->origin.x;
	origin.y = result->origin.y;
	origin.z = result->origin.z;
	ray.from.m128_f32[3] = 0.0f;
	ray.to.m128_f32[3] = 0.0f;
	collector.found = false;
	for (long i = 0; i < 3; i++)
	{
		ray.from.m128_f32[i] = function_182801(origin.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
		ray.to.m128_f32[i] = function_182801(end.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
	}
	_control87(0x9001f, 0x8001f);
	_mm_setcsr(_mm_getcsr() | 0x1f80);
	cast_ray(&ray, &collector);
	_mm_setcsr(_mm_getcsr() & ~0x3f);
	_clearfp();
	_control87(0x9001f, 0xfffff);
	return collector.found;
}

class c_distance_query_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long shape_kind() { return 0; }
};

struct s_distance_query_body
{
	byte field_0[0xc];
	c_distance_query_shape *shape;
};

struct s_distance_query_entry
{
	byte field_0[0x40];
	s_distance_query_body *body;
	byte field_44[0x60 - 0x44];
};

struct s_distance_query_component
{
	long field_0;
	struct { dword field_4_0 : 5; dword field_4_5 : 1; } flags;
	byte field_8[0x70 - 8];
	s_distance_query_entry *bodies;
	long count;
	byte field_78[0xa0 - 0x78];
};

struct s_distance_query_context;
typedef void (__cdecl *t_distance_query)(void const *, void const *, s_distance_query_context *, c_query_collector *);
struct s_distance_query_dispatch
{
	byte field_0[0x218c];
	t_distance_query query[32][32];
};

struct __declspec(align(16)) s_distance_query_context
{
	s_distance_query_dispatch *dispatch;
	long field_4;
	real maximum;
	long field_c;
};

struct s_distance_query_world
{
	byte field_0[0xcc];
	s_distance_query_context *context;
};

struct s_distance_query_contact
{
	__m128 position_distance;
	__m128 normal;
	__m128 field_20;
};

/* the closest-point collector with room for eight contacts in place */
struct s_distance_query_collector
{
	c_query_array_collector collector;
	s_distance_query_contact contacts[8];
};

class hkWorld;
extern hkWorld *g_51e9a4;
void voice_fpu_enter();

__forceinline void function_183672(point3f *arg_0, point3f const *arg_1, __m128 const *arg_2, real arg_3)
{
    vector3f local_0;
    local_0.i = arg_2->m128_f32[0];
    local_0.j = arg_2->m128_f32[1];
    local_0.k = arg_2->m128_f32[2];
    arg_0->x = local_0.i * arg_3 + arg_1->x;
    arg_0->y = local_0.j * arg_3 + arg_1->y;
    arg_0->z = local_0.k * arg_3 + arg_1->z;
}

/* The collector and its eight in-place contacts are one aggregate, as 0x183910 declares them;
   that puts j, first and i in retail's spill slots. */
// @retail 0x183670
bool __stdcall function_183670(long component_a, long component_b, point3f *a, point3f *b, real *distance)
{
	bool result = false;
	if (component_a != NONE && component_b != NONE)
	{
		s_distance_query_component *first = &((s_distance_query_component *)g_51e9b8->data)[component_a & 0xffff];
		s_distance_query_component *second = &((s_distance_query_component *)g_51e9b8->data)[component_b & 0xffff];
		if (TEST_FIELD_BIT(first->flags.field_4_5) && TEST_FIELD_BIT(second->flags.field_4_5))
		{
			s_distance_query_context context = *((s_distance_query_world *)g_51e9a4)->context;
			voice_fpu_enter();
			*distance = FLT_MAX;
			context.maximum = FLT_MAX;
			for (long i = 0; i < first->count; i++)
			{
				for (long j = 0; j < second->count; j++)
				{
					s_distance_query_collector query;
					c_query_array_collector &collector = query.collector;
					collector.entries.capacity_and_flags = 0x80000008;
					collector.maximum = FLT_MAX;
					collector.entries.data = query.contacts;
					collector.entries.count = 0;
					s_distance_query_body *body_a = first->bodies[i].body;
					s_distance_query_body *body_b = second->bodies[j].body;
					c_distance_query_shape **local_0 = &body_a->shape;
					c_distance_query_shape **local_1 = &body_b->shape;
					c_distance_query_shape *body_a_shape = *local_0;
					c_distance_query_shape *body_b_shape = *local_1;
					long type_b = body_b_shape->shape_kind();
					long type_a = body_a_shape->shape_kind();
					context.dispatch->query[type_a][type_b](local_0, local_1, &context, &collector);
					s_distance_query_contact *contacts = (s_distance_query_contact *)collector.entries.data;
					for (long k = 0; k < collector.entries.count; k++)
					{
						if (*distance > contacts[k].position_distance.m128_f32[3])
						{
							*distance = contacts[k].position_distance.m128_f32[3];
							real_point3d_set(b, contacts[k].position_distance.m128_f32[0], contacts[k].position_distance.m128_f32[1], contacts[k].position_distance.m128_f32[2]);
							function_183672(a, b, &contacts[k].normal, *distance);
							result = true;
						}
					}
				}
			}
			_mm_setcsr(_mm_getcsr() & ~0x3f);
			_clearfp();
			_control87(0x9001f, 0xfffff);
		}
	}
	return result;
}

class c_material_shape;
struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
struct s_lookup_source;
struct s_bsp3d;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
short *function_1ee410(s_lookup_source const *source, short *result);
void function_182b90(c_material_shape *shape, hkEntity const *entity, real *friction, real *restitution, short *material);
long havok_entity_property_2002_get(hkEntity const *entity);
bool function_181db0(long index, vector3f *result);

class c_batch_contact_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long shape_kind() { return 0; }
	long field_4;
	dword data;
	real radius;
};
struct s_batch_contact_node
{
	c_batch_contact_shape *shape;
	long key;
	byte *transform;
	s_batch_contact_node *next;
	byte field_10[8];
	long type;
	long field_1c;
	hkEntity *entity;
};
struct s_batch_contact
{
	point3f position;
	real distance;
	vector3f normal;
	real field_1c;
	s_batch_contact_node *first;
	s_batch_contact_node *second;
};

PRIVATE __forceinline s_batch_contact_node *batch_contact_root(s_batch_contact_node *node)
{
	while (node->next) node = node->next;
	return node;
}
PRIVATE __forceinline bool batch_shape_pointer(c_batch_contact_shape const *shape)
{
	long value = (long)shape->data;
	long limited = value < 1 ? 1 : (value > 16 ? 16 : value);
	return limited != shape->data;
}

// score 238 (was 238): 238 in round 95's baseline, m3 lane 11 note near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end. frame 0x40 versus 0x44 (retail keeps origin y/z in reused slots and has two unused dwords below
// MiniMax B (11-20): no new form, no lower score (238): the frame is 0x40 where retail has 0x44, the node pointer's home is frame+0x14 where retail keeps frame+0x20, the 1..16 classifier folds its first compare where retail loads the word into ECX and compares the register, and the classifier's data is loaded once where retail reloads it; the form that reaches retail's frame needs the material output declared at function scope, a declaration move that is not keepable.
// MiniMax H (11-20): no new form, no lower score (238): the frame is still 0x40 where retail has 0x44, the second
// node is stored at frame+0x14 where retail keeps frame+0x20, and the node's type is still compared in memory
// where retail loads it into ECX and compares the register; a named local for the type measures the same 238, as
// the earlier rounds record.
// MiniMax S (11-20): no new form, no lower score (238): the frame is still 0x40 where retail has 0x44 and the second node's
// home is frame+0x14 where retail keeps frame+0x20; retail's 1..16 classifier holds the constant in the result register and
// compares it against the value register and re-reads the shape's data word three times, while ours folds the range check
// into immediate compares and loads the data once.
// MiniMax E (11-19): score 238 (was 238): no new form, no lower score. Read from the listing again: retail walks the
// node chain with the next pointer already in a register and tests the last node's type and entity, then scans the
// entity's property list for the key 0x2001; our body reads the root's type straight from the node and compares it
// with one, so the type's home and the compare's width differ. The frame stays 0x40 against retail's 0x44, the second
// node stays at frame+0x08 against retail's frame+0x14, and the shape's data pointer is still read twice where retail
// reads it three times and ends its test in a setne and a test pair. This round split the node-type guard five ways (the
// two tests apart, the type in a named local, the entity test first, and both named) and every one of them compiles to
// the same 238, so the load before the compare is not reached from the guard's spelling.
// frame 0x40 versus 0x44 (retail keeps origin y/z in reused slots and has two unused dwords below
// frame 0x40 versus 0x44. The second node and shape share the wrong stack slot.
// Retail keeps origin y/z in reused slots and has two unused dwords below the plane.
// Earlier at 238 in round 95. See the m3 lane 11, lane 2 r79 and lane 8 r164 forms below.
// frame 0x40 versus 0x44, with a different second-node slot.
// Retail reuses the origin y/z slots and leaves two dwords below the plane unused.
// Earlier score 238 in lane 11 round 95, lane 2 round 79 and lane 8 round 164.
// MiniMax E (11-17): no form kept; the score is unchanged at 238. New readings: the 1..16 classifier keeps retail's
// `mov ecx, 1; cmp ecx, edx; jg` form out of reach (an unsigned word, a signed long, the constant written first, two
// separate ifs and an if/else chain all compile to a compare with an immediate, 238 each, as in the earlier rounds);
// the plane-normal sum is evaluated right to left rather than in the written order, so writing the three products
// forward, left, up instead of up, left, forward flips the compiled tree to retail's (up + left) + forward and matches
// retail's rounding, but the score stays 238 since the load schedule and the register allocation still differ, so
// that edit was reverted; the origin and hit snapshot forms re-measured are 308 for three scalar origin coordinates
// with the aggregate hit, 309 for the descending z, y, x member assignment, and 362 when both are copied member by
// member, all above the aggregate form. The permuter's 35 tries in 240 s found nothing below the 235 differing
// instructions of the full image. Still differs: the frame is 0x40 against retail's 0x44, the second node's home is
// +0x14 against retail's +0x20, and retail reads the shape's data word three times in the classifier where ours
// reads it once.
// MiniMax E (11-15): no form kept; the permuter's 68 tries on the reduced image found no variant below the 235
// differing instructions of the full image (the reduced image agrees with the full one here). Still differs: the
// frame is 0x40 against retail's 0x44 (retail keeps the origin's y and z in reused slots and has two unused
// dwords below the plane), the second node's home is +0x14 against retail's +0x20, and retail reads the shape's
// data word three times in the 1..16 classifier (0x18237a-0x18239c) where ours reads it once.
// MiniMax R (11-14): no lower score (238): retail reads the origin and the contact position with float moves into separate
// slots, ours copies the two aggregates with dword moves; the origin as three real coordinate snapshots scores 308 in either
// read order, member-wise origin copies 309, a member-wise hit copy 325 and both 362.
// MiniMax A (11-13): no new form, no lower score (239); the frame is still 0x40 against retail's 0x44, the second
// node's home is still +0x14 against retail's +0x20, retail still reads the shape's data word three times where
// ours reads it once, and the plane index still leaves the frame as a short.
// Earlier 239 (was 239): frame 0x40 versus 0x44 (retail keeps origin y/z in reused slots and has two unused dwords below
// the plane); classifier clamp form, origin and hit copies, transformed-plane and output homes remain.
// MiniMax H (11-11): no new form, no lower score (239); the frame is still 0x40 against retail's 0x44, retail still re-reads
// the shape's data word three times in the clamp and ours copies it once, and the plane index still goes out as a short.
// MiniMax I (11-06): the node-type guard as a named local, as a field reference, against a
// constant held in a local, with an unsigned field and as an if/else all keep the folded memory
// compare; no lower score.
// MiniMax lane A (11-04): no new form, no lower score.
// normal component loop 319; material-output scope 319; direct validity 351;
// key-clamp result arms 319; optional entity result 319.
// j92: frame 0x48 versus 0x44 and node/plane/output homes remain; delayed reads and native rotation copy regress; coordinate names and positive root guard tie.
// hit snapshot after test 353; first node after root 352; origin coordinate homes 319; hit coordinate homes
// 319; native rotation copy 442; root positive body 319.
// Shape-input classifier with field equality 314 plain (1250/1243 bytes); root entity 319;
// native plane input 354; rotation/translation/both bases 319/319/319; final normal value 356;
// native plane output 348; shape-input sampled equality 319; ordinary inline classifier 356.
// Frame and plane/output homes remain. classifier bound result first 329; native classifier signed domain
// 321; classifier direct bounds 345; existing entity query boundary 321; native destination record 388;
// native output index values 321; validity after index defaults 321; readonly first node input 321.
// Plane normal setter 334; native matrix reference 321; entry/surface/both words
// 324/323/326; staged plane distance 321; origin field base 323; shape field reference 321.
// Native signed data, live classifier fields, both 321/321/321; material output names/scope/both 321/321/321; short material home 321; signed data with output names 321.
// Origin fields at uses 318 (three-count gain rejected); hit fields at publication 329; both 366;
// first/second node at uses 379/357; byte/long classifier results 321/321;
// classifier reference input 321. All existing input snapshots and helper contracts restored.
// Round 152: All normal-row partial sums/products 321/321; normal with distance products/stages 321/321; native normal library copy 321; copy with all row products/partials 321/321; all distance products 321.
// Component result 370; search index 338; property cursor 336; cursor result 338;
// bounded search condition 327; output index homes 321; hit distance home 321;
// component result with output homes 370. Original entry scan and scalar homes restored.
// Separate root guards 321; exclusion equality first 324; direct key-clamp test 321;
// publication/validity rejection guards 321/321; readonly instance transform 321;
// immutable material receiver/short material output before plane 321/321. Original body restored.
// Scalar origin Z/Y/X, hit Y/X/Z and both producer orders 321/321/321;
// side before normal publication 324; immutable normal 321, with late publication 324;
// encoded field at uses 358; consistent readonly second-node/root contract 321.
// Round 54: in-place normal (x/y/z then plane.n, d) 334 at retail length (frame 0x3c, contact in ESI);
// summed distance 334; shared matrix_transform_vector in place/into normal 334/321; constant-first
// clamp 321; clamp through an inline pin function 321.
// Round 350: complete plane helper 353; with origin fields, hit snapshot, both 324/337/335;
// transformed arm first 354, with origin fields/hit snapshot/both 343/339/350.
// Complete helper input context used; all forms restored, frame/plane/output homes remain.
// Round 96: retail lays out the instance-plane arm first and tests the type as `shr 29; dec; je` (a
// switch's shape; VC folds an if on (data >> 29) into a mask compare). Arms swapped as an if 323; with
// the plane distance in a local 323; distance local alone 321; switch with case 1 first/default first
// 316/315 (not kept: a switch for an if).
// Round 230: shared discarded coefficient output with branch/entry scratch and original/shared
// material scope 319/319/319/319; consuming the material return on those four graphs
// 317/317/320/320. Two/four-point gains rejected; original outputs and scopes restored.
// Lane 5 r77: retail's 1..16 clamp keeps each constant in the result register (`mov ecx, 1;
// cmp ecx, edx; jg`) and threads both clamped arms straight to the byte test, which keeps a
// `setne; test`. Entity as `type == 1 ? entity : NULL` 321; clamp as if/else-if on the local,
// constant-first if/else-if and the PIN macro 321/321/321 (identical code); side test written in
// each arm without the side local 352 (1289 bytes). All restored.
// Round 23: property count/base/both observations 321/338/338; next-link snapshot 364;
// link plus count/base/both 364/348/347; all with native property reference 346.
// Frame stays 0x48 versus 0x44; original input scans and helper contracts restored.
// Round 203: final native vector setter with transformed-normal construction, plane-normal
// publication and complete named exclusion combinations 321/321/334/334/321/321/334/334.
// Plane publication reaches 1243 bytes but regresses; frame 0x48 remains. All restored.
// Round 227: Positive admission byte/short/long/dword, rejected bool/byte/short/long 321/331/331/331/321/321/331/331.
// Original body and all helpers restored.
// Round 237: root/component/classifier noinline 359/358/349; root-component/root-classifier/
// component-classifier/all 384/365/401/414; all ordinary inline 401 (control 321).
// Entire original helper graph restored; frame and plane/output homes remain.
// Round 390: Native first/second shape values and admitted computed last-key observation,
// seven subsets plus signed encoded data: 369/321/359/320/359/322/358/358. Original body restored.
// Round 181: common exit with original/separate/compound/nested admission 321 each; reversed material arms on those four graphs 316 each. Five-count lead rejected; original body restored.
// Round 397: shared initial component query; marked getter, second-first acquisition and two-use entity masks 0..7
// 321/358/328/362/321/358/328/362; all restored.
// Key-continuation node/shape 322/353; shared admitted normal Z 317; native-position
// combinations 313/378/340/373 (exact-only grouping, rejected); position alone 344;
// shape plus shared Z 349. Original body restored; frame and plane/output homes remain.
// Round 427: complete scalar transformed normals with plane/side/material entry-scope
// masks 0..7, 334 each (1243 bytes, frame 0x3c); native shape entry/surface/kind bitfields
// with uniform at-use encoded data, masks 0..7, 358 each. Original shape layout, snapshots,
// normal workspace and full body restored; frame 0x48 versus 0x44 and classifier homes remain.
// Native unsigned interval/complement, material-case order and discarded coefficient masks
// 353/351/349/347/355/353/351/349; original classifier, outputs and complete body restored.
// Round 465: intact native normal at plane/entry/material/admitted scopes, each with existing/entry
// queried-plane scope, 321 each on the scalar-origin graph. Original declarations and full body restored.
// Round 221: material arm first through the common exit plus direct lookup-return consumption, with
// separate/shared discarded coefficient outputs, 379/377; both at entry scope 379/377; the four graphs
// with native byte validity 379/377/379/377. Frame grows to 0x4c and extents to 1288/1286 versus 1243.
// All thirteen matched controls survive. Original independent coefficient outputs, geometry-first arm,
// material receiver, Boolean validity, exits, normal/plane arithmetic and full body restored; frame 0x48
// versus 0x44 and classifier/plane/output homes remain.
// Round 45 (lane 13, fast): retail loads the shape data three times in the exclusion test and ends it
// with setne/test. data as a dword/byte-pointer union with the byte test through the pointer 321 (one
// shared load); pointer check and byte test as one && bool helper 319; the condition as a named bool 321
// (same code); a bool helper with early returns 331 (retail's setne/test, loads still shared); that as a
// single-exit result 331. Original body restored.
// Round 40 (m3 lane 15, fast = plain): the component check is the inline sequence of src/unknown_1c25a0.cpp's
// contact_shape_has_material (matched 0x1c5400/0x1d4880), but retail here loads the data field three times and clamps
// with the constant in the result register (`mov ecx, 1; cmp ecx, edx; jg`), unlike those siblings. A same-file copy
// of that helper shape 335 (1258 bytes, retail's setne/test), plus the key test through its pin 335; clamp
// `1 > v ? 1 : (16 < v ? 16 : v)` 321 (same code); MIN(16, MAX(1, v)) written out 341; result-register if form 329
// (both comparison spellings); two-step clamp 347.
// Round 23 (lane 18, fast control 321): in the 1..16 classifier, MIN(16, MAX(1, v)) as two named steps
// 321 (same code); max then an if for the upper bound 321; `limited = 1; if (v >= 1) limited = v > 16 ?
// 16 : v;` 332 (retail's `mov ecx, 1` preload); the nested preset (`limited = 1; if (v >= 1) { limited = 16;
// if (v <= 16) limited = v; } `) 329 and with constant-first tests 329 (both bounds preloaded as retail, but
// `cmp value, const` and the data copied to EAX; retail reads the data field three times, ours once);
// origin through a point pointer local read x, y, z / z, y, x 323/322. Diagnostics: the byte test in a bool
// helper 321 (folds); data test, classifier and byte test in a multi-return bool helper 331 (gives retail's
// `setne al; test al, al`); the data field as a dword/pointer union read as a pointer for the byte 321.
// Round 443: phase-specific final/surface/material output receivers, seven
// pointer subsets and full graph with final reference, 344/393/329/321/344/393/329/329.
// Original output observations, scalar samples, plane math and full body restored.
// Round 284: existing shared axis-rotation producer, separate/in-place plane output,
// without/with all four named distance products: 419/419/448/448; shared row-rotation
// producer 321/321/352/353. Grouping changes were exact-only; all helpers, includes,
// normal/plane expressions and complete body restored. Frame 0x48 versus 0x44 remains.
// Round 74 (m3 lane 12, fast): the material read back through 0x1ee410's returned pointer (retail's
// `mov ax, word ptr [eax]`) 319; the root entity as `root->type == 1 ? root->entity : NULL` then tested 321 (retail
// loads the type into ECX first; ours still compares memory); both 319; distance computed before the origin
// reads 322; index/other_index declared before valid 321.
// Round 451: Existing initial-entity/repeated-root/material-entity helper boundaries,
// subsets 1..7 and complete graph with shared discarded coefficient: 343/350/360/321/343/350/360/362. Original traversals,
// coefficient outputs, helper uses and full body restored; frame/classifier/plane homes remain.
// Round 241: Complete normal/distance/side multiplicand ownership, seven nonempty
// subsets 321 each; all with successive original-group normal/distance sums 321.
// Original producers, helper contracts and complete body restored.
// Round 458: Complete actual transform input ownership, mutable/immutable, with
// original/native plane input and original/memcpy normal publication:
// 468/468/514/514/468/468/514/514. Original matrix observations, plane inputs and publication
// restored; frame 0x48 versus 0x44, classifier and output homes remain.
// Round 77 (m3 lane 12; fast = plain): the instance-plane arm first as `if ((data >> 29) != 1)` (retail's block
// order) 323 alone but register-masked aligned 204 -> 154; origin as one point3f copy 310 alone (1247 bytes, frame
// 0x4c, aligned 212); with the hit point as one point3f copy too 310 (1243 bytes); both copies on the swapped arms
// 308 at 1243 bytes (kept, aligned 162); swapped arms with origin copy 313, with the hit copy only 312 (aligned
// 151); kept form plus the material read through 0x1ee410's returned pointer 310 (311 without the hit copy, 322 on
// the swapped arms alone); kept form with scalar transformed normals 357 (1208 bytes); scalar normals alone 334
// (frame 0x3c), with the origin copy 350, with origin and hit copies 368; origin assigned by components 322,
// through real_point3d_set 324; hit copied out by struct assignment 333. Retail copies origin and hit with movss
// (ours: dword moves) and keeps origin x at +0x28 above the hit point.
// On the kept form: the hit point through real_point3d_set 313; the hit copy declared before the origin copy
// 306 (two-count gain rejected), with the material through the returned pointer 308; distance, hit, origin in
// that order 307.
// Round 464: direct native normal-field accumulations, rowwise/leading-pair/leading-product/
// termwise schedules, with original/early plane-normal publication: 321/321/321/321/321/320/321/319.
// Early leading-pair/termwise publication gains one/two counts, rejected; original normal and plane restored.
// Current aggregate origin/hit graph: captured normal input/direct plane output, early
// normal publication, memcpy and vector setter 335/308/308/357; plane at entry 335/308/308/357.
// AC477: Native three-float origin/hit/completed-normal copy loops, subsets 1..7, then
// short copy ordinal: 315/313/326/357/344/329/342/307. One-point lead rejected; original
// aggregate copies, setters, plane math and body restored. Frame/point/plane homes remain.
// M323: Native instance/mesh-surface/direct-surface layouts, seven subsets and complete readonly inputs, all 308. Original input observations, types and body restored; frame 0x4c versus 0x44 and classifier/plane/output homes remain.
// Round 56 (m3 lane 13, fast): retail keeps origin as three scalars (x at +0x38, y and z in reused slots +0x14/+0x18)
// and copies the hit point out with dword moves. Origin as three named reals through a position pointer 315 (1251
// bytes, frame 0x48); read straight from the transform 312 (1248, frame 0x48); each with the hit copied out by
// struct assignment 322/319 (1228/1231); the struct assignment alone 331 (1218, frame 0x4c). Every 0x14a300 call
// here sign-extends the plane index in retail (a long parameter; needs src/unknown_17d9a0.cpp, avoided this round).
// Round 44 (m3 lane 2, fast = plain): retail's slots: origin y/z at +0x14/+0x18 (reused by the material and
// friction), hit +0x2c..+0x34, origin x +0x38, +0x3c/+0x40 never touched, plane +0x44..+0x50 (normal written
// in place); the untouched pair looks like a reserved aggregate home. Origin and hit copied by components
// 326 (1263 bytes); scalar origin read z/y/x with the hit by components 325; hit by components alone 313
// (1250); that with the in-place normal 328 (frame 0x40), with the normal copied into the plane by components
// 329; origin through real_point3d_set 315, with the in-place normal 344; the in-place normal on the kept form
// 357 (1208 bytes, frame 0x40); all 18 origin/hit/normal combinations at or above 308.
// Round 130 (m3 lane 8, fast): retail keeps first->next->shape in ECX for its test and the call (`mov ecx,
// [eax]; test ecx, ecx; mov eax, ecx`), ours compares memory and reloads. A next pointer and next-shape local
// assigned in the test 309 (gives the register load, EAX not ECX); a next pointer local alone 312; the clamp
// helper comparing with its own `value` 332 (1232 B); the second shape in a local for the exclusion test 346;
// the key range test as `key < 0 || key > count - 1` 308 (different code, aligned worse).
// Round 144 (m3 lane 6, fast; register-masked aligned [169]): `plane3f plane`, the transformed normal, and
// material/friction/restitution each declared at function scope 308 (same code); the classifier reading
// `shape->data` at each use 308 (same code); the exclusion test as a single-exit bool helper on the shape (result =
// byte test under the kind/data/classifier test) 320 [178] (retail's `setne al; test al, al`, but the shape stays in
// ESI where retail re-reads [ebx] after the virtual call); that helper on the contact node, reading `node->shape` at
// each use, 319 [162]. Retail's three loads of the data and its preloaded clamp constants are reproduced by no form;
// both matched siblings (0x1c5400, 0x1d4880) use the single-load clamp.
// P307: Existing plane-output returns at transformed/direct/both consumers, with original/returned
// material and earlier native outputs: 341/306/346/343/325/348/346/348. Direct return 306 at 1243
// bytes NOT kept: two-count gain and unmatched mixed receiver graph. Original body restored.
// DH331: Native origin/hit/position library-copy subsets 1..7, then all with completed-normal
// library publication: 308/308/308/331/331/331/331/331. Original copy boundaries and entire body restored;
// frame 0x4c versus 0x44 and classifier/plane/output homes remain.
// DH335: Standard backward origin/hit/normal transfers, subsets 1..7, then
// complete final position transfer: 312/303/372/305/376/352/354/377. NOT kept:
// hit-only gain five and paired gain three; original complete body restored.
// AC515: Complete exclusion result on the aggregate origin/hit graph, bool/byte/short/long,
// at computation or with entry-owned uninitialized storage: 308/308/308/308/308/308/308/308.
// NOT kept: unmatched result storage; original guards, observations and complete body restored.
// AC519: Standard forward origin/hit/completed-normal subsets 1..7, then final
// position transfer: 312/303/305/378/382/355/357/383. NOT kept: best gain five
// is below eight; normal forms shorten away from retail. Original body restored.
// AC524: Complete root admission bool/byte/short/long, then complementary
// rejection, 308 each at 1243 bytes. NOT kept: frame 0x4c versus 0x44, root-kind
// transport and classifier/plane/output homes remain; original collector restored.
// Lane 9 r87 (fast; aligned against 308/210): the classifier as `long limited = 1; if (limited <= data) { limited = 16; if (limited >= data)
// limited = data; }` keeps the constants in the result register and the unthreaded `mov ecx, eax` as retail 327/205 (retail also reads the
// data three times where ours shares one); data through a local 339 (1227 bytes), through a long reference 326; the byte test in a bool
// helper or a bool local, on either 326-327 (setne still folds). Plane normal as three scalars, stored before or after the side, 357/216,
// 357/216, 359/221 (frame 0x40, 1208 bytes). Root type in a local 308 (same code).
// AC539: Post-clamp bounded-key rejection result, positive then complementary
// bool/byte/short/long: eight at 308. NOT kept: unmatched one-use decision storage;
// original clamp, snapshots, plane math and full collector restored.
// Coordinated long plane-index formal/declarations: 308; callee matches but a caller
// rises 1 -> 103 (580 -> 576 bytes). NOT kept: shared-user regression; all declarations restored.
// AC541: Complete final validity/normal-threshold publication or rejection,
// bool/byte/short/long: eight at 308. NOT kept: no equality/gain;
// original guards, snapshots, plane math, publication and full body restored.
// AC543: Strict distance-improvement admission/complement at the original capture
// boundary, bool/byte/short/long: eight at 308, 1243 bytes. NOT kept: one-use
// outcomes unmatched; frame 0x4c versus 0x44 and classifier/plane/output homes remain.
// Original unordered rejection, snapshots, plane math, calls and full body restored.
// M381: Explicit plane-side-produced admission/rejection, bool/byte/short/long on
// the aggregate origin/hit graph: 325/325/311/309/328/328/315/316. NOT kept: all regress;
// original implicit success, plane publication, material outputs and full body restored.
// Round 64 (m3 lane 14, fast; rank on register- and stack-masked aligned counts, here 127 at 308): the side test in each plane arm with
// scalar normals, hit set by components, hit published by struct assignment 243 (1243 bytes, aligned 106); the shape read from second->shape at
// each use instead of a local gives retail's entry registers (second EBX, next EDI, ESI saved later) but with those copies 312 (1251, 175); with the hit as one
// copy and set at publication 242 (1249, 113, register-sensitive 178), plus the material through 0x1ee410's returned pointer 239 (1247, 112, 177, kept). On that: origin
// by components z, y, x 311 (1247, aligned 92, retail's loads, register-sensitive 166), x, y, z 312 (101), through real_point3d_set 252 (1260, 105); hit copied ahead of origin 238
// (one point, not kept); `limited = 1; if (limited <= v) { limited = 16; if (limited >= v) limited = v; }` 320 (1243, aligned 100: retail's preload and block
// order, `cmp edx, ecx` still reversed; negated tests the same code), with origin by components 319 (1243, aligned 80, the lowest), plus a
// long root type 319 (80), plus a next-shape local 319 (79), plus a one-use bool for the byte test 323 (79). Normal row terms in six orders 239 each (aligned 106-116).
// long plane index locals 239 (same `mov dx`: the short formal narrows; the callee's formal is the real blocker, a caller rose before). Hit through
// a contact position pointer 310 (folds). Left: contact takes a register once the hit is read by components (retail keeps it on the stack), three data reads.
// Round 153 (m3 lane 5, fast): a shape local inside the kind-24 block (retail keeps second->shape in EBX there for the data
// read and the 0x1ee410 call) 327 (1249 B); index/other_index declared at the top 274 (1244 B); that shape local with the hit
// read by components and published by aggregate assignment 248 (1243 B, entry registers move to EBP/ESI); hit by components
// with aggregate publication 312; aggregate publication alone 340 (1227 B). Retail's frame reads like a scalarized origin: x keeps
// the 12-byte home (+0x28, y/z slots unused) while y and z are spilled into first's and friction's slots (+4, +8); no form
// here (aggregate copy, components x/y/z or z/y/x, through a position pointer) does that in a compile-only screen.
// Y603: Separate queried planes, earlier uninitialized material/coefficient outputs and
// source-arm plane names: 239/231/239/231/239/231/239/231/231/239/231. NOT kept: 231 recovers frame 0x44
// but moves the first-node home to +0x14 (retail +0x10); unmatched frame-only steering.
// Material-only isolation also gives 231; original body and all declarations restored.
// DH377: On the scalar-normal/actual-node graph, typed final-normal setter, complete plane-normal
// setter and both 239/239/239; native hit publication alone/with either/both 340 each (1227 bytes),
// standard hit memcpy 340. NOT kept: no gain; original publications, captures and full body restored.
// Frame 0x40 versus 0x44, classifier observations and plane/point homes remain.
// DH380: Original predecessor/shape/query key-admission boundaries, seven partitions and complete
// partition with separate original root guards: 239/239/239/239/239/239/239/239. NOT kept: frame/receiver
// homes remain; original tests, observations, query contracts and complete collector restored.
// N395: Actual first/second/root/component/key/bounded-key names individually, then
// two complete node/key identity orders: 239/239/239/239/239/239/239/239. NOT kept: no equality or
// frame/home recovery; original names and complete collector restored.
// N397: Complete scalar origin xzy/yxz/yzx/zxy orders, original then early material output 308/308/308/308/311/311/311/311.
// NOT kept: no byte equality or eligible native-shape gain; original complete body restored.
// b5I (11-06) retail walk, statement by statement (0x1822f0..0x1827c6): root walk and 0x2001 property scan, the
// kind 24 / data / 1..16 clamp exclusion, kind 4 test, component_index test, key adjust (+ next->shape->data * 8 - 8),
// key clamp, origin (+0x50), distance + radius, fraction test, the kind 24 data decode (shr 0x1d; dec; je), both
// plane arms (operand orders and 0.0f tests), 0x1ee410 material, the final scale test and result stores: no
// behaviour difference found. Retail inlines 0x183da0 (get_last) and 0x1cf280 (property 0x2001 scan) at the top, plus
// one dead second get_last walk (0x18235a), and calls them only in the else arm (0x182778, 0x1827b2), so the top keeps
// their bodies written out (batch_contact_root / batch_contact_component). Calling the real helpers there instead
// (query_node_entity, havok_entity_component_index_get) stays out of line: 392 (1200 bytes); index_get alone 368,
// query_node_entity alone 361, with the dead walk inline 384, without it 404. The else arm calls query_node_entity and
// the normal publish uses vector3f_assign instead of a (point3f *) cast (same code, 239). `results[key].normal =
// contact->normal` 272 (1243 bytes), `results[key].position = hit` 340.
// Round 68 (m3 lane 2, fast): both plane side tests through the existing plane_distance_to_point 239 (aligned 183; arm 2's
// hand-written test is that helper's body, identical code; arm 1 alone 239, aligned 183); `first->shape->radius + contact->distance`
// 239 (same code); the normal rows written forward, left, up with plane.d's terms reversed 239 (masked 112 -> 107): writing the rows
// forward-first makes VC compute them as retail does, (up*k + left*j) + forward*i (lane 14 r64's row orders, re-measured: rows alone
// 239, masked 107); a shape local for the kind test and the kind-24 block 362 (1206 bytes); the structure global read at each use
// 239 (same code); re-measured: the normal through matrix_transform_vector 332 (1265 bytes).
// Round 163 (m3 lane 6, fast; aligned/masked = difflib counts, addresses or also registers and stack offsets
// masked, control 177/112): retail's 12-byte home at +0x38 holds only origin x, y and z sit in first's and
// friction's slots, as if the point were split into scalars; the clamp idiom (`mov ecx, 1; cmp ecx, edx; jg`)
// appears nowhere else in retail. Origin by components z, y, x from the transform 309 (1245 B, 167/90, origin
// still one 12-byte home); that with the hit by components, aggregate hit publication and a kind-24 shape local
// 361 (1273 B); the distance sum operands swapped 239 (same code); both side tests through the existing
// plane_distance_to_point 239 (183/112); origin z, y, x through a position pointer with the hit by components
// (y, x, z) and aggregate publication 346 (1247 B, 265/173); the dead second walk through the real get_last 357
// (1227 B: called out of line); our build pads that walk's loop head (`lea ebx, [ebx]`) where retail has none.
// The decode as `switch (data >> 29)` with default/case 1 (0xdd990 switches on the same key) 239 at 1243 B
// (179/114: retail's `shr 0x1d; dec; je`, but the surface index still sinks into the instance arm where retail
// computes it before the branch; a switch for an if, not kept); the structure global read at both uses in place of
// the `bsp` local 239 (same code). All restored.
// M3 lane 10 r88 (fast with 0x1829b0, 0x1821d0, 0x182800, 0x183670; base 239, aligned 177, masked 112): the kind-24 block reading
// `second->shape->data` at each use instead of the `data` local 237 (1245 bytes; two points, not kept; retail holds the shape in EBX
// there and decodes with `shr ecx, 0x10; shr eax, 0x1d; ... dec eax; je`, ours with `and eax, 0xe0000000; cmp`); the distance written
// radius-first 239; the 1..16 classifier as `value > 16 ? 16 : (value < 1 ? 1 : value)` 239 (same code); the classifier with no value
// local, `(long)shape->data` at each use, re-measured 239 (same code).
// m3 lane 15 r72 (fast with 0x1829b0/0x1821d0/0x182800): the material output declared at function scope re-measured 231
// (Y603's lead: frame 0x44 as retail, but first's home moves to +0x14 where retail has +0x10, second's to +0x18 where retail
// has +0x20; a declaration move, match-only), the same after `valid` 231. On it: the material renamed surface_material or
// material_index 231 each, the plane or friction/restitution at function scope too 231 each (all same code); the hit copy
// declared at entry with it 340. On main: friction and restitution at function scope 239 (same code). The other listed
// lever, a long plane-index parameter for 0x14a300 (retail sign-extends it at every call), needs src/unknown_17d9a0.cpp,
// which another lane holds this round.
// M3 lane 1 r89 (fast with 0x1829b0, 0x1821d0, 0x182800; control 239, aligned 109, masked 71): the origin through
// real_point3d_set from a position pointer local (the two listed parts together) 252 (1260 B, aligned 105; the inlined setter
// reads x, y, z into one 12-byte home, where retail reads z, y, x and keeps only x at +0x28); the setter with the cast written
// at each argument (the listed setter form, re-measured) 318; the node's transform as a typed record with a point3f member at
// +0x50, origin copied from it, 239 (same code); origin and hit both through real_point3d_set 348 (1273 B); origin as a brace
// initializer from the position pointer 312 (1248 B, aligned 99, origin still one home in x, y, z order), with the hit as a
// brace initializer too 362 (1261 B); the final test as `valid && scale < contact->normal.k` 239 (same code). Diagnostic,
// not kept: the dead second walk as an empty-body `next` chase 239 (the loop-head pad stays).
// Round 171 (m3 lane 5, fast with 0x1829b0, 0x1821d0, 0x182800; control 239, aligned 137, masked 71): the origin as
// three reals read z, y, x 308 (1245 B, 135/64); that plus the hit assigned by components 362 (1258 B); the hit by
// components alone 325 (1262 B); the hit as `point3f const &hit = contact->position` 335 (1243 B), with the scalar
// origin 333 (1243 B); the component scan at the top through the existing header havok_entity_property_get 239 (same
// code).
// M3 lane 13 r83 (fast with 0x1829b0, 0x1821d0 and 0x182800, all MATCH; control 239, fully masked aligned 71): the decoded
// key type named (`long type = data >> 29;` tested `!= 1`) 239 (same code: still folded to the mask compare); first->shape
// in a local for the kind test and the radius 329 (1264 B) [85]. Retail's two classifier uses read the data field three
// times and thread the 1 and 16 arms straight to the exits, while 0x182b90 (matched, same file family) reads it once
// through its PIN macro, so this one looks like a different helper boundary. Otherwise no untried natural form: the origin/hit copies, scalar origin
// orders, classifier clamp spellings, result receivers, plane-arm orders, helper boundaries and root/key forms are all listed
// above; what remains is the frame (0x40 versus 0x44, retail's two untouched dwords below the plane), the 1..16 classifier's
// three data reads with the constants in the result register, and the dead second walk's loop pad.
// MiniMax A (11-11, second pass): no new form, no lower score (239); what still differs is unchanged: the frame is 0x40 against retail's
// 0x44 (retail's two untouched dwords below the plane), the origin and hit copies keep their own homes, and the plane arm hands 0x14a300
// the plane index in the width our 0x14a300 takes where retail sign-extends it at every caller; that width is set in another file.
// MiniMax A (11-11): no new form, no lower score (239); our frame is still 0x40 against retail 0x44 (the two untouched dwords below the plane), the origin and hit copies keep their own homes, and the plane arm still hands 0x14a300 the plane index in the width our 0x14a300 takes while retail sign-extends it at every caller; that width is set in another file, so the arm cannot be finished from here.
// m3 lane 4 r191 (plain for the first two, fast with 0x1829b0/0x1821d0/0x182800 after; aligned/masked 177/97): a long
// plane index for bsp3d_get_plane (definition and all five declarations) 238 (174/94), with 0x245850 1 -> 103, 0x10cf80
// 202 -> 200, 0x1fa3a0 80 -> 79 (restored; two of those files hold contributor code); `inline` on 0x1cf280's definition
// (its file is /Ob1) with the top scan as a call to it 368 (1210 B; still called, and 0x1829b0 MATCH -> 34); both plane
// side tests' arms swapped (`!(d > 0.0f)` clears valid) 315, the record arm's alone 248; `contact->normal.k > scale &&
// valid` 284 (1243 B); the final block as an early return 239 (2 lines differ).
// M3 lane 11 r95 (fast with the file's functions; base 238, masked aligned 95). LEAD, 235 at 1243 bytes (masked 89; a gain of 3, kept
// only with a match): a `c_batch_contact_shape *shape = second->shape;` local in the kind-24 block for the data read and the
// 0x1ee410 call, the hit set by components and published by aggregate assignment, and `short material` declared beside
// index/other_index; the frame is then 0x44 as retail's and the hit copies with movss, but the entry registers move (second
// ESI, the walk EBX; retail EBX/EDI) and the origin still copies as one 12-byte home with dword moves at +0x2c, the hit at
// +0x38 (retail: hit +0x2c, origin x +0x38). On the lead: no shape local 313 (1249 B); the hit copied as one aggregate 359
// (1261 B); origin by components x, y, z 357 (1273 B); the decode as `switch (data >> 29)` with the instance arm as default
// first 243 (a switch for an if); the hit set before origin is copied 237 (masked 83). On main: the hit by components through
// real_point3d_set with aggregate publication and the material beside index/other_index 311 (1249 B); the exclusion test
// split into `if (component, kind, data) { if (pointer && byte) return; }` 238 (same code: the data field still loads once).
// The lead's diff is saved as build/r95/lead-0x1822f0-235.patch in m3-lane11's worktree.
// M3 lane 2 r79 (fast with the file's functions, all MATCH; base 238, register-masked aligned 135). Retail's frame, as offsets from
// the frame base: valid byte +3, first +4 (later origin.y, then the material), origin.z +8, index +0xc, other_index +0x10, second
// +0x14 (later the kind-24 shape, then friction), distance +0x18, hit +0x1c, a 12-byte origin home at +0x28 of which only x is
// stored (+0x2c/+0x30 never touched), plane +0x34. Tried: the data word through a small inline accessor 238 (same code: the three
// retail loads are not accessor temps); origin by components from a position pointer with both side tests through
// plane_distance_to_point(&plane, &origin) 312 (1248 B; origin keeps one home); on lane 11 r95's 235 lead (re-measured 235)
// origin by components z, y, x 364 (1275 B); z, y, x origin with `short material` beside index/other_index 311 (frame 0x44,
// masked 119; first/second at +8/+0xc); that plus the hit by components with aggregate publication 345. Diagnostic grid (origin
// aggregate / x,y,z / z,y,x / setter, side tests hand-written / helper, hit aggregate / components): none below 238; z, y, x
// components give retail's movss read sequence exactly (311) and plane_distance_to_point is the same code as the hand-written
// tests every time. The root entity as `root->type == 1 ? root->entity : NULL` re-measured 238 (the type compare still folds).
// Also: the hit by components in retail's y, x, z read order with aggregate publication 312 (1249 B), with main's setter
// publication 325 (1262 B; each a different code from the x, y, z forms at the same scores). The accessor form is the same
// code as the listed per-use reads and the plane_distance_to_point form the same as lane 14 r64's x, y, z origin (312).
// m3 lane 8 r164 (fast with 0x183670, MATCH each time; base 238): one `s_query_batch_result *result = &results[key]` for
// all 13 uses 438 (1148 B: retail forms results + key * 0x3c at each use); the hit distance as `radius + contact distance`
// 238 (same code); hit and distance copied before origin 238 (same code); lane 11 r95's kind-24 `shape` local alone on
// main 327 (1249 B); `component == component_index` 239. Diagnostic (reverted): the classifier reading the data word
// through a `long const *` view 238 (same code: still one load where retail loads it three times).
// P472: Overlap-safe origin/hit/paired-input/position/paired-plane-normal/origin+position/hit+position/all record transfers: 229/233/310/261/249/266/264/338.
// NOT kept: origin transfer adds a call absent from retail; hit-only gains five. Other forms regress; original body/includes restored.
// Frame, node and point homes remain.
// m3 lane 14 r93 (fast with 0x1829b0/0x1821d0/0x182800/0x183670, all matched throughout; control 238, register-masked 109): on
// the open helper-boundary lead, the 1..16 test as `limited = 1; if (!(limited > value)) { limited = 16; if (!(limited < value))
// limited = value; }` 320 (1243 B, masked 97: the constants are preloaded into ECX and compared register to register, `cmp eax,
// ecx; jl` for retail's `cmp ecx, edx; jg`, but the data is still copied to EAX and read once); the pointer test on the data
// value (`(v < 1 ? 1 : v > 16 ? 16 : v) != v` on a `long` argument, both uses) 320 (1243 B, masked 117: no copy, one read).
// A corpus scan of all matched retail code finds no other `mov reg, const; cmp reg, reg2; jg` clamp, so no matched source
// shows retail's form. Body unchanged.
// m3 lane 8 r168 (fast with 0x183670): matched 0x182b90's PIN compiles to our `cmp eax, 1; jge; mov ecx, 1` (tools/disasm.py), so
// retail's `mov ecx, 1; cmp ecx, edx; jg` here comes from another source shape. The classifier through a forced-inline pin(value,
// lower, upper) written `value < lower ? ...` or `lower > value ? ...` 238/238 (same code); `limited = 1; if (value >= 1) { limited =
// 16; if (value <= 16) limited = value; }` 320 (1243 B, `cmp eax, ecx; jl`); `limited = value; if (value < 1) ... else if (value >
// 16) ...` 238; an if/else chain on `1 > value` / `16 < value` 238; the 0x1e byte test through a forced-inline helper 238 (same code);
// a forced-inline material getter tested then fetched 377 (1284 B), inside a bool helper 318 (1245 B). The data word stays one load
// in every form. Body unchanged.
// m3 lane 15 r85 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, masked 135/109): on lane 11
// r95's 235 lead, the origin as three reals read z, y, x through a `point3f const *position` 366 (1275 B: ours then reads them
// exactly as retail, `movss [eax+0x58]` ahead of `add eax, 0x50`, but packs all three into 4-byte slots and keeps contact in
// ESI); `surface` declared before `entry` 238 (same code), on the lead 235 (same code as the lead); the origin copied from a
// `point3f const *position` local 239 (1248 B); `index` and `other_index` declared separately 238 (same code). Re-measured:
// the decoded type named 238 (a scheduling shuffle only). Diagnostic (reverted, not a source form): a full memory barrier
// ahead of the pointer test and of the byte test gives retail's three data loads but also reloads second->shape before each
// (retail loads the shape once), 331 (1255 B): only a reload of the data field alone fits retail, and no permitted form gives it.
// m3 lane 15 r88 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the material test nested
// under the component/kind test 238 (same code); the classifier comparing its own copy (`limited != value`, one data read)
// 320 (1243 B); the fraction test as `fraction <= distance` 304 (1243 B); `valid` declared at the top 263 (1246 B); `hit`
// declared ahead of the origin copy, assigned after it, 238 (same code). Body unchanged.
// P516: Binary-enumeration result domains at carried validity/root/key/distance producers,
// positive then complementary encoding: 284/248/238/238/249/248/238/238.
// NOT kept: no gain or frame recovery; original byte result, guards, observations and collector restored.
// M3 lane 2 r87 (fast with 0x1829b0/0x1821d0/0x182800/0x183670, all MATCH): lane 11 r95's lead rebuilt, 235 (1243 B, frame
// 0x44; second in ESI and the walk in EBX); on it the hit set y, x, z 235, through real_point3d_set 235, `hit` declared ahead
// of `origin` 235 (all the same code), `second` declared before `first` 237; on main `second` before `first` 245 (1247 B).
// Retail's homes from its listing: hit +0x1c..+0x24 (set by movss, published by dword copy), origin.x +0x28 with +0x2c/+0x30
// untouched, origin.y/z in +4/+8, and 0x182b90's outputs in +8 (friction) and second's +0x14. Original body restored.
// M3 lane 1 r113 (fast with 0x1829b0/0x1821d0/0x182800/0x183670, all MATCH; control 238, aligned with offsets masked 148, registers
// too 94): first->next and its shape named before the kind-9 test (`next`, `next_shape`) 307 (1245 B); the second shape named for the
// material guard inside a `component != NONE && kind != 24` block 318 (1245 B); the plane declared at the top of the kind-24 block 238
// (same code); the distance written `radius + distance` 238 (same code); `short material` declared with valid/index at the top 230
// (frame 0x44 as retail, first difference +0x1a: first/second homes +8/+0xc against retail's +4/+0x14; a declaration moved by score,
// match-only). A scan of retail finds the `mov ecx, 1; cmp ecx, edx; jg; mov ecx, 0x10` clamp only here (both sites); matched
// 0x182b90 compiles the same PIN guard as ours (`cmp eax, 1; jge`, one load), so retail's three data loads come from another shape.
// M3 lane 12 r132 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the root's type in a named
// local before the test 238 (same code: still compared in memory, where retail loads it into ECX); the next node and its shape
// in locals declared ahead of nested tests 307 (1245 B); the origin as a const reference to the transform's position 381 (1208
// B); the hit as a const reference to the contact position 335 (1243 B); the contact normal published by aggregate assignment
// 271 (1243 B). Reading: in the key adjustment retail clamps with the constants in ECX and still compares ECX with EDX after
// `mov ecx, edx` on the unclamped path (the self-compare is not folded), so the compare's second operand was a separate read
// of the data word when the clamp was folded. Original body restored.
// Round 189 (m3 lane 6, fast with the file and 0x183da0/0x1cf280/0x182b90; control 238, masked 109): the root entity
// through `switch (root->type)` with case 1 and a NULL default 301 (a register load, but `dec ecx` for retail's `cmp
// ecx, 1`); the entity as a ternary with the type tested again (`root->type != 1 || !entity`) 346 (1255 B); one
// function-scope local for second's shape at all ten uses 350 (1251 B); the data test ahead of the kind call in the
// exclusion test 257 (1249 B); the first node's kind-4 test ahead of the root walk 342 (1243 B). Reading: retail's `mov
// ecx, [eax+0x18]; cmp ecx, 1` is the code matched 0x1388e0 shows for a field compared twice (one CSE'd load).
// Earlier context (238 in round 95's baseline, m3 lane 11 note near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end).
// Shared plane-side distance with aggregate normal or setter, plane/collector scope 337/349 each;
// shared side predicate with the same publications and scopes 316/328 each. The shared publication
// shortens the body and keeps the 0x40 frame. The second node still needs retail's +0x20 slot.
// m3 lane 10 r115 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH throughout; control 238). KEPT, a
// behaviour fix at the same count (238, 1247 B): the three plane-normal rows written forward, left, up. VC orders a
// float sum's terms by its own ranking, not by the source: the old rows (up, left, forward) compiled to (forward +
// left) + up, where retail adds (up * n.k + left * n.j) + forward * n.i (0x182556-0x1825b4), a different rounding; the
// rows as written now compile to retail's association (checked on the listing's expression trees). Still different,
// not kept (it raises the positional count by one): the plane distance compiles to ((z + y) + x) + scale * d, where
// retail adds ((position.z * k + position.y * j) + scale * d) + position.x * i (0x1825bd-0x182608); written `((z + y)
// + scale * d) + x` (or `x + (z + y + scale * d)`, or with the x term in its own `+=` statement: all the same code)
// it compiles to retail's association at 239 (one positional line shifts; aligned 180 either way). The second arm's
// side test already adds as retail does (0x18267b-0x1826a7). New classifier forms, all worse: the 1..16 clamp through
// an inline pin taking const references and returning a const reference (the three reads then go through real stack
// temporaries), on a cast temporary 374 (1287 B), with the arms written value-first 374 (same code), bound to the data
// field 370 (1282 B), on a named local compared with itself 396 (1285 B), on a named local compared with the field 374
// (1287 B, other code); the same pin returning by value 238 (same code as the body). Reading: retail's `mov edx,
// [eax+8]` after the zero test, its constants in the result register and the unfolded `mov ecx, edx; cmp ecx, edx`
// say the clamp read the data through a form the first test's read was not merged with; a reference return is not it.
// Shifted upper value, split words, packed fields into longs and direct packed fields:
// 238/311/238/316; with material declared before plane processing 238/311/238/316.
// NOT kept: ties or regressions; the frame, second-node home and classifier reads still differ.
// AC564: Component property scan with end pointers < and !=, counted cursor,
// and indexed element pointer 327/327/339/341. Break with one result in the same
// forms 347/347/325/326. NOT kept: all raise the score and retain frame 0x40.
// The second-node spill, repeated classifier reads and plane homes remain.
// One material output with branch stores 250 or one later store 316, at
// either scope. Separate body material before/after the index lookups 261/258,
// also from branch entry 261/258. NOT kept: the shared output restores frame
// 0x44 but raises the score and grows the body; separate outputs also regress.
// DH393: Branch-owned plane with instance/level/both immutable returns 317/297/310.
// Both returned planes with shared pointer 310, branch-owned buffers with local/shared
// pointers 310/310, immutable returns 310, both with existing normal setter 305.
// NOT kept: frame 0x44 and 1243 bytes recover in several forms but every score regresses.
// Root classifier and output homes remain. Original collector restored.
// AC572: Full key selected by conditional or assigned in its two arms 238/238,
// optional unsigned adjustment set by branch or conditional 328/315. Same
// forms indexing with the validated clamp result 339/339/353/342.
// NOT kept: the frame and second-node spill remain. The distinct forms grow the body.
// Chained entity-index defaults 237; role names for entity indices/coefficients/both
// 238/238/238, with chained defaults 237/237/237. Separate named coefficients 238.
// NOT kept: the one-point gain leaves frame 0x40 and the second-node slot unchanged.
// Packed-contact shape reference 327. Material before shape or after data 327/327.
// Immutable shape pointer 327. Shared receiver used in the plane arm or both arms 327/327.
// Separate material-arm shape references 327. Shared receiver and early short material 328.
// NOT kept: the 0x44 frame form still spills the nodes to different slots and raises the score.
// Named signed distance in the instance/world/both plane arms 238/238/238;
// named projection in the same arms 238/238/238; all three products or both
// projection and distance stages 238/238. The frame and origin homes are unchanged.
// M3 lane 10 r119 (fast with the file; control 238), all in the 1..16 classifier: the data read through a `long const *`
// view 238 (same code: the loads still merge); `1 > value ? 1 : (16 < value ? 16 : value)` 238 (same code); `value > 16
// ? 16 : value` then `if (limited < 1) limited = 1;` 238; `1 > value ? 1 : value` then `16 < limited ? 16 : limited`
// 238; `limited = 1; if (!(limited > value)) { limited = 16; if (!(limited < value)) limited = value; }` 320 at retail's
// 1243 B (the bounds then sit in ECX as retail's `mov ecx, 1` / `mov ecx, 0x10`, but the compare is `cmp eax, ecx` on a
// copy of the zero test's load where retail reloads the data into EDX and compares `cmp ecx, edx`). Reading: matched
// 0x1c5400 and 0x1d4880 compile the same test with immediate compares and one load, so retail's three loads here go with
// the bounds-in-register form (the zero test's ECX is taken by the bound, so the data is reloaded, not copied).
// M3 lane 7 r179 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH each time; control 238, aligned 188, addresses
// masked 138). Reading: retail's three `cmp ecx, edx` in the 1..16 test have the same operands, the bound in the result register
// and the data in EDX, so the 1 and 16 arms were threaded past the final compare after the code was laid out (their `mov ecx`
// loads are dead), and the data is a memory operand loaded once per `&&` operand, not a copy of the zero test's load. Tried:
// the exclusion test through a helper that writes a bool through a pointer (stores between the reads) 333 (1255 bytes, one
// load); `limited = 1;` declared ahead of a `value` local with `!(limited > value)` tests 326; the same tests reading
// `shape->data` at each use, no value local 321 (`mov ecx, 1; mov eax, edx; cmp eax, ecx; jl`: the bounds are in ECX but the
// data is a copy of the zero test's load and the operands are swapped); those through a `long const &` to the field 320 (1244
// bytes); the at-each-use tests inside a multi-return bool helper on the node 263 (1247 bytes: retail's `setne al; test al, al`
// as well, still one load). Left as before: the zero test's load is shared with the classifier's in every form.
// Second node first 245, scoped root and entity 238, nested data guards 238,
// bound-specific classifier returns 336, validated result key 331,
// entity arm first 310 at 1243 bytes, named coefficient outputs 238,
// first-node scope ending at input capture 245. NOT kept: frame 0x40 and
// the second-node spill remain in all eight forms.
// M3 lane 3 r263 (fast; base 238; compile-only snippet harness for the classifier): every ternary, MIN/MAX nesting and if chain
// compares against an immediate; only the preset form (`limited = 1; if (limited <= value) { limited = 16; if (limited >= value)
// limited = value; }`, or a pin helper with that body) keeps the constants in the result register, and it compares
// `cmp value, limited` where retail has `cmp limited, value`. In the build: the preset clamp 320 (1243 B); the clamp compared
// with its own `value` 320 (1243 B); the classifier written inline on `second->shape->data` 320 (1243 B); the three early
// rejections after the component scan as one `||` chain 238 (same code); the component scan with a result local and `break`
// 333 (1257 B).
// M3 lane 4 r217 (fast with the file's other seven functions, all MATCH; control 238, aligned 138, masked 63). Kept: the 0x2001
// property scan through include/unknown_1cec30.h's existing havok_entity_property_get in place of the hand-written private
// copy (same code, 238; the copy and its two view types removed; the root walk stays written out, as 0x183da0's file is
// built /GL- and cannot be inlined). Tried: the exclusion's data test through a `dword const *` to the field 318 (still one
// data load: retail reads it three times, as three LTCG-inlined helpers would); the kind-24 shape in a local declared after
// the kind test and used for the material call 327 (the shape then takes EBX and its spill like retail's, but the second
// node moves to ESI where retail keeps both in EBX and one slot); that with the non-24 arm written first 330; the root's
// entity named once (`root->type == 1 ? root->entity : 0`) 238 (same code).
// Shared clamp with direct field reads, named or direct result and unsigned or signed
// data member: four at 238. Each with the short material output beside the input
// snapshots reaches 230 and frame 0x44. NOT kept: the declaration moves the first
// node out of its retail slot and does not recover the second-node and origin reuse.
// M3 lane 7 r187 (fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). Reading: the byte test at
// +0x1e with `setne al; test al, al` occurs in retail only inline (here, 0x1c5400 and 0x1d4880; no standalone copy), and
// matched 0x1c5400 loads the data word once for its zero test, clamp and byte test, where this body loads it three times.
// Tried: the byte test through a file-local inline bool helper on the shape 238 (same code), the same helper `static`
// without forceinline 238 (same code); the clamp's data bound to a `dword const &` 294 (1249 B, still one data load);
// the exclusion's last three tests nested under `if (component != NONE && kind != 24)` 238 (same code); the clamp's
// ternary written upper bound first 238 (same code).
// M3 lane 10 r126 (fast with the file's seven matched functions, all MATCH; control 238, aligned 180). Compile-only
// frame screen (the asm lists each local's home): ours puts origin (9 references) below hit (6), retail hit below a
// 12-byte home that keeps only origin x, with y and z in shared 4-byte cells; origin by components (x, y, z or z, y, x),
// with the hit by components and published by assignment, three real snapshots, a setter, and the hit declared first
// all leave origin whole. Tried: origin from a forceinline accessor returning the point by value 355 (1284 B); both
// plane-side tests through a forceinline helper taking the point by value 391 (1298 B); the snapshot distance as
// radius + distance 238 (same code); the property scan on `root->type == 1 ? root->entity : NULL` 238 (same code);
// `valid` declared after the indices 238 (aligned 182).
// Classifier outside result from successive tests, positive inline-index result, upper test on
// the bounded value, enum root kind, admitted entity pointer, immutable node pointers, immutable
// origin and hit, and shared plane validity assigned by each side test: 336/238/238/238/238/238/238/331.
// NOT kept: The frame and second-node home still differ, as does the classifier data reload sequence.
// Packed-branch material receiver before data 238; before both snapshots 230;
// admitted upper result index 238; separate signed key guards 306;
// named radius contribution 248; immutable origin component view 238;
// plane-arm signed distances 238; material receiver between snapshots 230;
// exclusive result-count bound 307. NOT kept: The 230 form restores the frame size but shifts
// both saved node homes and remains four bytes long.
// M3 lane 5 r210 (fast with the file's seven other functions; control 238, register-masked 89): the dead second root walk
// ahead of the property get 341 (1243 B); the key read ahead of the kind-4 test 251; the key adjust as `(data - 1) * 8`
// 238 (same code); friction and restitution declared at function scope 238 (same code); the material output declared at
// function scope 230 (frame 0x44 as retail, first difference +0x1a: second/first homes +0x14/+0x18 for retail's
// +0x10/+0x20; a declaration moved by score, not kept); the 1..16 pin as a non-inline static function taking its bounds
// 238 (inlined at compile time, same code), with the material at function scope 230.
// M3 lane 15 r114 (fast with the file's other seven functions, all MATCH; control 238): the 1..16 classifier given the node
// and reading `node->shape->data` at each use (the sibling helper's accessor shape) 320 (1243 B; still one data load); the
// byte test as a bool helper on the shape 238 (same code: no setne); the classifier as a preset result compared with the
// value (`limited = 1; if (limited <= value) { limited = 16; if (limited >= value) limited = value; }`) 320 (1243 B: retail's
// `mov ecx, 1` / `mov ecx, 0x10` preloads and the `mov ecx, value; cmp ecx, value` end, but `cmp eax, ecx; jl` for retail's
// `cmp ecx, edx; jg` and the data copied from the first read instead of loaded again; aligned 179 against the control's 181),
// that spelled `!(limited > value)` / `!(limited < value)` 320 (same code), with the field read at each use 321. The
// positional count rises only because the block's rows shift; the data field is still loaded once.
// M3 lane 5 r213 (fast with the file's eight other functions, matched throughout; control 238, aligned 138): the origin
// copied member-wise z, y, x through a source pointer (retail's float copies, z first) 311 (aligned 127, frame still
// 0x40); the hit copied member-wise 323 (aligned 166); both 361 (1260 B); the distance sum written radius first 238 (same
// code); the valid flag and the two indices declared ahead of the fraction test 328 (1243 B, aligned 222); the hit copy
// after the distance 305 (1245 B, aligned 137).
// Independent hit coordinates with setter XYZ/YXZ 322/322, YXZ aggregate 355 and YXZ
// member stores 325. With material beside the defaults 324/324/357/321.
// NOT kept: the wider-scope material recovers 0x44 but the hit transport grows the body.
// The second-node home and classifier loads still differ.
// Scalar transformed plane offset 240; instance projection or signed distance 238 each; scalar offset plus signed
// distance 240; direct projection, both projections or both signed distances 238 each; scalar-coefficient side
// test before the normal stores 240. NOT kept: all retain frame 0x40 and the original length.
// Late result bindings for found/position, normal/fraction, entity indices (subsets 1 through 7):
// 270/268/279/236/277/275/378. One final result binding 396. NOT kept: the entity-index binding
// gains two at 1244 bytes and retains frame 0x40. The second-node slot and frame still differ.
// M3 lane 16 r158 (fast with 0x1829b0, 0x1821d0, 0x182800, all MATCH; control 238), the 1..16 classifier helper's
// body only: `limited = 1; if (limited <= value) { limited = 16; if (limited >= value) limited = value; }` 320 (1243 B:
// retail's `mov ecx, 1` / `mov ecx, 0x10` preloads, but `cmp value, limited` where retail compares `limited, value`, and
// still one data load); the same reading the data field at each compare 321; as early returns of the comparison 336
// (1228 B); the tests as `!(limited > value)` / `!(limited < value)` 320, as empty-then arms 320 (the compare operands
// stay value-first in every spelling).
// M3 lane 8 r204 (fast with the file's 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the hit distance
// accumulated (`distance = contact->distance; distance += radius;`) 248; both plane-side tests with the zero on the left 238
// (same code); the fraction test as `!(distance < fraction)` 238 (same code); the final test as `!(normal.k <= scale)` 240;
// the position published by aggregate assignment alone 340 (1227 B), with the hit snapshot by components 310 (1249 B).
// M3 lane 3 r282 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): 1 to 7 dead
// longs at the top 238/238/238/238/239/238/238 (the symbol-count phase does not reach these integer compares or
// the frame); the preset 1..16 clamp with 0 to 7 dead longs 320 x7, 321 at 5 (the compare stays value-first);
// origin copied member-wise x, y, z from the transform 308 (1245 B), with the hit member-wise too 361 (1258 B);
// the decode's top bits in a named `kind` 238 (same code, the shift still folds into the mask compare).
// M3 lane 16 r162 (fast with 0x1829b0, 0x1821d0, 0x182800, all MATCH; control 238). Diagnostic (reverted, a compiler
// memory barrier is not a source form): the exclusion as a bool helper on the shape (zero test, barrier, preset clamp read
// from the field, barrier, byte test) 295 (1253 B) gives retail's three data loads, the `mov ecx, 1` / `mov ecx, 0x10`
// preloads and `setne al; test al, al`, but still compares value-first (`cmp eax, ecx; jl` for retail's `cmp ecx, edx;
// jg`); on it 1..8 initialised dead longs at the top of the helper or of the body 295 (one 296): the compare operand order
// is no symbol-phase effect; the clamp as a const-left ternary 331, through a pin(value, lower, upper) helper written
// `lower > value ? ...` 331 (both canonicalised to immediates); the preset on a named value declared after or before
// `limited` 258/258 (the equality keeps the source operand order, the two relational tests stay value-first). Real forms:
// the same two named-value helpers without the barrier 320/320; the body nested under `if (root->type == 1 &&
// root->entity)` as matched 0x1c5400 writes it 238 (same code); the entity through `entity = NULL; if (type == 1) entity
// = root->entity; if (!entity) return;` 238 (same code). Matched 0x1c5400 compiles the root test as `cmp dword ptr
// [eax + 0x18], 1` and immediate clamps, so this body's register load of the type, kept dead walk and unpropagated
// clamp bounds all point to one shape no natural form here reproduces.
// M3 lane 11 r144 (h2m fast with the file's seven other functions, 0x1c5400 and 0x1d4880, all MATCH unless said; control
// 238, aligned 180, masked 126). The 1..16 classifier only, new forms: a pin taking const references and returning by
// value (bound-first, value-first, upper-less-than spellings, a named result) 238 (same code); returning a const
// reference 374 (1287 B: the bounds become stack cells and the result an address); a template of that 386; pointer
// bounds to const locals (0x182800's shape) 238; a by-value one-member aggregate pin 238, with a converting
// constructor 382, returning long 248; a class-typed index with comparison operators 362-396; reference-returning
// minimum and maximum helpers over the field's address 365 (the field is then read three times, but the bounds stay in
// stack cells), returning by value 322; the data member overlaid as dword, long and byte pointer and read by role 238, with
// the preset pin 321, with a multi-return bool helper for the three tests 318-322 (still one data load: differently
// typed reads of one address are merged); the bounds as const objects (file-static or extern, by value or by
// reference, defined here or in src/unknown_1c25a0.cpp) 238 (folded to immediates). Calls to the existing helpers of
// src/unknown_1c25a0.cpp across files: its exclusion predicate contact_shape_has_material for the whole component
// test 252 (aligned 183, masked 123: retail's setne/test, still one load and immediates); its pin by value 238 (same
// code); that pin changed to const references 322 and 0x1c5400 then differs. Diagnostics (reverted): the bounds read
// from non-const objects (file-static, or globals defined in another file) 324 at 1246 B give retail's compare shape
// exactly (`mov ecx, <lower>; cmp ecx, value; jg; mov ecx, <upper>; cmp ecx, value; jl; mov ecx, value`, aligned 173,
// masked 114) with memory loads where retail has `mov ecx, 1` / `mov ecx, 0x10`: retail's bounds were operands the
// compiler could not fold when it shaped the compare and knew as constants afterwards; a pin as a plain function in
// another file stays a call (334); 64-512 dead locals 238/238/238/249 (no change of the classifier); an inline asm
// block 332 (no change of it); global optimization off for the function (the one compiler-setting diagnostic) 1266.
// M3 lane 6 r219 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the head written as
// the entity getter's ternary (`entity = root->type == 1 ? root->entity : NULL; if (!entity) return;`) 238; the type and the
// entity tested in two early returns through an entity local 238; the entity preset NULL and set under `if (root->type ==
// 1)` 238; the dead second walk's result assigned back to `root` 238 (all the same code: the type is still compared in
// memory); `switch (root->type)` with `case 1: break; default: return;` 301 (register load, `dec ecx`). Body unchanged.
// After distance rejection, defer origin only/hit only/both origin first/both hit first
// 237/306/306/306. Scope under the accepted distance test in the same order
// 237/306/306/306. NOT kept: deferred origin gains one at frame 0x40, and retail
// reads it before distance rejection. The second-node home still differs.
// M3 lane 7 r207 (h2m fast with 0x1829b0, 0x1821d0, 0x182800, 0x183670, all MATCH; control 238): diagnostic (never
// kept) global optimisation off around the body 1266 (1997 B, an EBP frame), so the head's register-held clamp bounds
// and data reloads are not that; the second node's shape in a local in the kind-24 arm 327 (1249 B); one shape local
// for the whole body 259 (1253 B); friction and restitution at function scope 238 (same code); the 1..16 helper
// comparing the clamp with the value it read 320 (1243 B), as `value < 1 || value > 16` 355 (1210 B).
// M3 lane 15 r129 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800, 0x183670, all MATCH; control 238): a shape local formed
// at the kind-24 test and used by both arms' material calls and the data read 362 (1206 B); the root's type through a
// `long const &` 238 (same code: still compared in memory); the 1..16 classifier as a preset result bound by reference
// (`limited = 1; long &result = limited; if (!(result > data)) { result = 16; if (!(result < data)) result = data; }`,
// the field read at each use) 321 (preloads as retail, compares still value-first, one data load); the classifier's
// bounds read from a file-static const two-member bounds aggregate 238 (folded to immediates); both plane side tests
// through the existing plane_distance_to_point 238.
// M3 lane 7 r209 (h2m fast with 0x183670, MATCH; control 238). Reading: retail's kind-24 arm loads the second node's
// shape into EBX and spills it into the second node's own home (+0x24 after the fourth push), passing it to 0x1ee410 in
// EDX; ours keeps the second node there. Tried: the 1..16 helper's bounds from a two-element local array set to 1 and 16
// (diagnostic) 238 (folded to immediates, same code); the helper's result through an if/else bool 238; the exclusion's
// data word named inside `if (component != NONE && kind != 24)` 238; the material buffer declared at the kind-24 arm's
// top 238 (all the same code); the arm-local shape for the decode and the 0x1ee410 call (re-measured for the slot
// reading above) 327 (1249 B).
// M3 lane 1 r152 (h2m fast, control 238): the kind decode named (`long kind = data >> 29;` then `if (kind != 1)`) 238
// (same code); `short material` declared at the top of the kind-24 block (ahead of `data`) 238 (frame stays 0x40); the
// two NONE outputs declared bare and set by one chained `index = other_index = NONE;` 237 (one point, under the bar);
// the hit read through real_point3d_set and published by aggregate assignment (retail's dword copy-out) 309 (1249 B);
// origin and hit declared `point3f const` 238 (same code).
// M3 lane 5 r230 (h2m fast with 0x183670, MATCH; control 238). Lead, not kept (a declaration moved, kept only with a
// match): `short material;` declared at the top of the body 230 (frame 0x44 as retail; first and second then sit at +8 and
// +0xc of the frame where retail has +4 and +0x14). On that lead: a kind-24 shape local for the data read and the material
// call 328 (1249 B); origin by components z, y, x from a position pointer 312; the hit through real_point3d_set with
// aggregate publication 311 (1249 B); friction and restitution declared beside the material 230 (same code). On the kept
// body: the plane declared at the top of the body 238; the entity declared at the top 238; `valid` declared after the two
// indices 238; the instance arm's side test written x, y, z 238 (same code each).
// M3 lane 12 r176 (h2m fast, control 238): origin as a brace initialiser through a position pointer 312 (1248 B);
// origin as three reals read z, y, x through a position pointer 310 (retail's load order, homes still packed in a 0x40
// frame); that with the hit through real_point3d_set and aggregate publication 348, with only the aggregate publication
// 350 (1243 B), with the hit read member-wise y, x, z and aggregate publication 346; origin through real_point3d_set from
// the position pointer re-measured 251 (1260 B: x, y, z loads into the one 12-byte home, no member leaves it). Body unchanged.
// M3 lane 16 r175 (H2M_FAST with 0x1829b0/0x1821d0/0x182800, all MATCH; control 238): retail's register-preset 1..16
// classifier occurs nowhere else in the retail text, and the 0x1e byte test only here and in matched 0x1c5400/0x1d4880 (both
// compiled as ours), so no existing out-of-line helper carries it. The origin through a `point3f const *` to the transform's
// position in both plane tests 381 (1208 B); the distance as `radius + contact->distance` 238 (same code); the root's type in
// a `long` local 238 (same code); the hit copy after the distance 305 (1245 B); the origin copy after the hit copy 237.
// M3 lane 6 r231 (h2m fast with 0x1829b0/0x1821d0/0x182800/0x183670, all MATCH; control 238): both plane-side tests as
// `valid = side > 0.0f; if (valid) ...` 331 (1253 B); with the normal copy hoisted after both arms 345 (1218 B); the kind-9
// key test with the next node's shape named for its null test and kind call 237 (1246 B, one point, under the bar), with the
// key's data read through it too 307 (1245 B: retail re-reads the shape there); the root test in the positive sense around
// the rest of the body 238 (same code). Body unchanged.
// M3 lane 7 r218 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). Reading: retail
// gives the origin a 12-byte home at +0x38 of which only x is used (+0x3c/+0x40 are the two untouched dwords), y and z
// moving to shared spill slots, the same first-member-only home as 0x22cf0's offset. Tried: the instance arm's side test
// through plane_distance_to_point 238, the record arm's 238 (same code each); the origin's members assigned z, y, x from a
// position pointer 311 (movss copies into one contiguous home, frame 0x40); that with the instance arm through
// plane_distance_to_point 311; the hit's members assigned y, x, z 323 (1262 B). Body unchanged.
// M3 lane 6 r235 (H2M_FAST with 0x1829b0/0x1821d0/0x182800/0x183670, all MATCH; control 238, aligned 180, masked 104):
// the kind test as `if ((data >> 29) - 1)` 238 at retail's 1243 B (masked 102: retail's `shr 0x1d; dec`, but the surface
// index is still computed inside the instance arm where retail computes it ahead of the branch); the hit distance as
// `first->shape->radius + contact->distance` 238; the normal test as `scale < contact->normal.k` 238; the entity test as
// `root->entity == NULL` 238 (same code each); the fraction test as `results[key].fraction <= distance` 304 (1243 B).
// Reading: retail copies the origin and the hit with float moves into separate cells (origin z +0x18, y +0x14, x +0x38;
// hit +0x2c..+0x34), ours with dword moves into two 12-byte aggregates. Body unchanged.
// M3 lane 3 r303 (H2M_FAST with 0x1829b0/0x1821d0/0x182800/0x183670, all MATCH; control 238, aligned 180): the 1..16
// classifier with its result preset to each bound over one named value (`limited = 1; if (!(limited > value)) { limited =
// 16; if (!(limited < value)) limited = value; }`, compared with the value) 326 at retail's 1243 B (aligned 215: the
// `mov ecx, 1` / `mov ecx, 0x10` preloads, but `cmp eax, ecx; jl` for retail's `cmp ecx, edx; jg`, the third arm folded and
// one data load); on it 0 to 40 initialised dead longs at the top of the body 326 at every count but 26 to 28 (327): the
// compare's operand order is no symbol-count state up to 40 either. A clamp taking and returning `long const &` with
// separate returns, called on a named copy of the data, 347 (1275 B: the bounds become stack cells and the result an
// address, as listed for the ternary form); the classifier as a plain function for the link step to expand 377 (1212 B,
// it stays a call, with the ternary or the preset body); a plain by-value clamp called from the inline classifier 238
// (expanded and folded to the kept code). Reading of retail's exclusion test: the shape pointer stays in EAX and the data
// is loaded three times from it (into ECX for the zero test, into EDX for the classifier, into EAX for the byte test), so
// the classifier compares its ECX bound with EDX; ours keeps one load in EAX or EDX for all three. Body unchanged.
// M3 lane 16 r184 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, aligned 180, masked
// 104). Frame packer reading: this build packs valid, first (shared with material and restitution), second (shared with
// friction), index, other_index, distance, then the origin (12 bytes, 9 references) below the hit (12 bytes, 6); retail
// has the hit below the origin and two more 4-byte cells for origin.y and origin.z, so retail's 12-byte origin object
// carries only x's references. In every form below the origin stays one 9-reference object (frame 0x40). Tried: the
// origin through a file-local point-copy helper 251 (1260 B), the hit through it too 347, with both plane tests through
// plane_distance_to_point 251; x stored directly with y and z through a pointer to the origin 315 (1256 B), that with
// both tests through plane_distance_to_point 315, written z, y then x 314; all three stored through the pointer with
// those tests 251; the origin's members assigned z, y, x from a position pointer with those tests 311 (aligned 170,
// masked 81); both tests through plane_distance_to_point alone 238 (same code); the hit's members assigned y, x, z 323;
// the origin through real_point3d_set from the position 251, from three casts 318. Body unchanged.
// The frame is still 0x40 and the second-node home is still displaced. Separate origin Y 308, Z 309, and both
// 310; extract Y and Z from a full snapshot 305, extract X 302. With the material receiver beside the output
// indices, split Y 311, Z 312, and both 313. Single-coordinate splits restore frame size but change the
// second-node spill and raise the score.
// M3 lane 6 r240 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, aligned 138). Reading
// of retail's copies (0x1824d8 on): the origin's z is loaded first, straight from the transform (+0x58), and stored to its
// own cell, then y to the cell below it, then x to the first slot of the 12-byte home; the hit's z, y and x go to one
// aggregate in that order, loaded y, x, z. Both store orders are those of three scalar arguments evaluated right to
// left, and the origin's y and z live where by-value arguments would, not in the aggregate. Tried on that reading: the
// origin through real_point3d_set from a position pointer, re-measured, 251 (1260 B: loads and stores run x, y, z into
// one home), with both plane tests through plane_distance_to_point 251 (same code), the hit through it as well 347
// (1273 B) with or without those tests; origin (and hit) through a file-local forceinline wrapper taking the three reals
// by pointer and calling real_point3d_set, one level deeper, 251 / 347 (the same code as the direct calls); the origin
// returned by value from a member-wise copier defined in another file, so only the link step expands it (diagnostic,
// removed) 355 (1284 B: float stores to a second home, then a dword copy). Body unchanged.
// The frame is still 0x40 and the second-node home is still displaced. Separate origin Y 308, Z 309, and both
// 310; extract Y and Z from a full snapshot 305, extract X 302. With the material receiver beside the output
// indices, split Y 311, Z 312, and both 313. Single-coordinate splits restore frame size but change the
// second-node spill and raise the score.
// Round 467: component-index defaults in each arm, before/after mesh material lookup
// 251/306. Alternate-index defaults 253/308. Both defaults after mesh material with
// entity else defaults, pre-test defaults or conditional outputs 313/315/313. Both
// conditional outputs with defaults before mesh material 260. Late defaults shrink
// the frame to 0x3c or 0x38, farther from retail's 0x44.
// Friction/restitution/both before origin 238/238/238; either before hit 238/238;
// friction before origin and restitution before hit 238. Either early coefficient with
// mesh material before hit 230/230. NOT kept: frame 0x44 agrees, but first/second
// node homes become +0x14/+0x18 instead of retail's +0x10/+0x20.
// M3 lane 15 r145 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). Frame packer
// reading with retail's cells counted: retail's four-byte objects pack first, origin y, origin z, index, other_index,
// second, distance (y and z carry three references each and are their own objects; `second` has two home references,
// its store at entry and its reload in the non-24 arm, because the kind-24 arm replaces it in EBX with the shape, which
// is spilled into the same slot), then the hit and a 12-byte origin that carries only x's three references. Tried: the
// origin through a file-local force-inlined setter taking x, y and z by `real const &` 251 (1260 B, the same code as
// real_point3d_set: one home), with the hit through it too and aggregate publication 334; a kind-24 shape local for the
// data read and the material call with aggregate publication 359 (1261 B), that with `short material` at the top of the
// body 359; the material at the top with aggregate publication 330 (1227 B). Body unchanged.
// M3 lane AO r1 (fast; control 238): the instance plane's normal through vector_products.h's vector3f_rotate_into_axes
// on the instance rotation, in place 427 (1130 B), into a separate vector then copied back 420 (1138 B: the shared
// helper is then not expanded the way retail's rows are); the key's upper bound named once (`long last = count - 1`)
// 238 (same code); `valid` declared after the two indices 238 (same code); the distance computed ahead of the origin and
// hit copies 305 (1245 B); one `shape` local for the second node's shape in the kind test, the data read and both
// material calls 362 (1206 B); the found flag stored last in the result block 255 (1251 B); the key clamp as `limited =
// key` with an if/else-if 238 (same code). Body unchanged.
// The 0x40 frame, second-node spill and root-kind comparison still differ.
// Query/target node names 238; distance and index names 238; shared admitted root
// entity 238; const hit/origin copies 238/238; instance normal setter 238, with
// const coefficients 238; direct plane normal setter 264.
// NOT kept: the direct setter adds six bytes and raises the score.
// M3 lane 16 r190 (fast screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, aligned 180; body
// unchanged). The exclusion test's three data loads through separate pointer variables. Three shape locals inside the
// kind test, one per `&&` operand (zero test, classifier, byte test) 309 (1246 B, aligned 172): the byte test then
// loads the data again from the kept shape register, as retail's third load does, but the zero test and the
// classifier still share one load (two of retail's three); two locals with the zero test through the node 309 (same
// code); the classifier alone reading through its own pointer local 320 (1243 B, aligned 216, one load); three bool
// helpers on the node, each with its own shape local 320 (aligned 197, one load: a helper's local merges with the
// caller's read where a local of this body does not); one multi-return bool helper on the node with a shape local
// per test 305 (1246 B, aligned 182: retail's `setne al; test al, al`, one load); the three body locals with the
// classifier's result preset to 1 and bound by reference 325 (1243 B, aligned 212: `mov ecx, 1` and `mov ecx, 0x10`
// preloads and the separate third load, but the two relational compares stay value-first and the zero test's load
// is still the classifier's). None kept: each raises the count and each is a match-only form.
// M3 lane 1 r171 (fast screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the classifier
// helper returning `limited != value` 320 (1243 B: the in-range compare folds away, not retail's three loads); the
// distance sum written radius first 238 (same code); the publish test as `contact->normal.k > scale && valid` 283
// (1243 B); `index` and `other_index` declared separately, other_index first 237 (one point, a declaration order);
// the root test with `root->entity == NULL` on its own return line 238 (same code). Body unchanged.
// M3 lane 5 r250 (fast; control 238): the root's type compared constant-first (`1 != root->type`) 238 (same code); the
// classifier clamp with the upper bound tested first 238; the classifier as the plain range test `value < 1 || value >
// 16` 355; the root walk written in the body instead of the walk helper 238 (same code); the key adjustment through a
// named first->next node 310. Body unchanged.
// M3 lane 15 r152 (h2m fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the data word as an
// anonymous three-view overlay (dword for the zero test, long for the classifier, byte pointer for the byte test) 320
// (1243 B: the views still share one load, the compiler unifies them); only the byte test through the pointer view 238
// (same code); the classifier reading the long view and comparing against the dword view 238 (same code); the overlay
// with three body pointer locals, one per test 319 (1243 B, one load); the root's type test as a one-case switch 301
// (the type is then loaded into ECX as retail, but tested with `dec ecx`, not `cmp ecx, 1`). Body unchanged.
// M3 lane 11 r177 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, difflib-aligned
// 180): the material output declared at function scope (a declaration move, match-only) 230 (frame 0x44 as retail,
// aligned 168); on it the decode as `switch (data >> 29)` (matched 0xdd990's switch on the same key; retail's `shr 0x1d;
// dec; je`) with the instance arm as default first 230 at retail's 1243 B (aligned 170), case 1 first 324 (1227 B,
// aligned 163); on that switch the origin through real_point3d_set 235 (1252 B), origin and hit through it 328 (1265 B).
// The classifier reading the data field at each use 238 (same code: one load). Left on the 1243-byte form: retail copies
// origin and hit with float moves into separate cells (origin z, y, x) and keeps the shape in EBX for the decode.
// Body unchanged.
// M3 lane GA r36 (`--fast` with the file's 7 matched peers, all MATCH unless noted; control 238, 1247/1243 B, fr=0x40,
// al=149, mk=101; 36 trials): plain non-union 3-real struct for origin aggregate 238, assigned z,y,x 311 (mk=80, retail's
// `[eax+0x58]` ahead of `add eax, 0x50` load sequence, still one 12-byte home), x,y,z 312, via setter 251 (mk=93), via
// constructor 251, via by-value helper / default+assign 355, with plane_distance pointer 311, with by-value coords 311,
// paired with hit setter/ctor + aggregate publish 334, with y,x,z hit + kind-24 shape 366, with hkVector4 helper 250
// (mk=87) / by-value both 392; hkVector4 operator() origin+hit+distance 334; hit setter + aggregate publish alone 309,
// hit y,x,z + agg pub + first->next/ns locals 308; first->next/ns locals alone 237 (1246 B, retail's register null test
// before kind-9 call; under bar), with plane.d retail assoc 238 (mk=97); double root->type inline helpers 238; classifier
// with limited=1 before value + field re-read 321 (1243 B, mk=94: keeps `mov ecx, eax; cmp ecx, eax`), combined with
// multi-return excluded bool helper 322 (1245 B, mk=87: adds retail's `setne al; test al, al`; value-compare form 322),
// non-const bounds struct 320 (1243 B), template pin_t 334 (out of line), min/max inline helpers 238, shape methods 238;
// instance plane via matrix_transform.h function_2477b1 separate/in-place 331/342 (fr=0x4c, mk=97), with shape +
// `(data>>29)-1` 333, combo 336 (mk=86); j,k,i plane locals + d assoc 239 (mk=96); /Ob1 diagnostic 238 (loses 0x182800/
// 0x183670). Body unchanged.
// M3 lane 12 r200 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, difflib-aligned 180):
// the surface index decoded before the entry index 238 (same code); the instance transform view declared ahead of the
// plane call 238 (same code); `short material` declared first in the kind-24 block 238 (same code: it still shares the
// sibling else block's restitution cell); `second` declared ahead of `first` 245; `restitution` declared ahead of
// `friction` 238 (same code). Body unchanged.
// M3 lane 4 r274 (fast screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): `first` read just
// ahead of its shape-kind test 341 (1245 B); the material output at function scope re-measured 230 (frame 0x44, first
// difference +0x1a), with `first` read late 338 (1245 B), with the two indices ahead of `valid` 230, with the material
// ahead of `valid` 230 (same code each). Body unchanged.
// M3 lane 6 r261 (fast screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). Frame packer
// reading: ours packs origin and hit as two 12-byte cells (frame 0x3d -> 0x40); retail stores origin z, y and x with
// float moves into three separate cells (0x18, 0x14 and 0x38 at that point) and hit next to origin x. Forms: the
// classifier's clamp spelled `1 > value ? 1 : (value > 16 ? 16 : value)` as the file's real-valued pin helper spells
// it 238; with `16 < value` as well 238; the distance as radius plus contact distance 238; the clamp as an if/else-if
// on the copied value 238 (same code each); the clamp preset to 1 and then to 16 inside the range tests on the field
// 321 (1243 B, retail's length; the earlier `limited = 1` form). Body unchanged.
// M3 lane 15 r164 (reduced-image screens with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). Frame packer
// reading: retail's 4-byte cells are {first, origin y, material} +4, {origin z, restitution} +8, index +0xc,
// other_index +0x10, {second, the kind-24 shape, friction} +0x14, distance +0x18, then hit (12) +0x1c, a 12-byte
// origin that carries only x +0x28, plane +0x34; so origin y and z are separate 4-byte objects and the kind-24 arm has
// its own shape object. Forms: origin y and z as two reals beside a point that keeps x, with the material output at
// function scope 313 (frame 0x48); the same split alone 310 (frame 0x48); the split with the material output in a block
// of its own 307 (frame 0x44, first difference +0x1e); that plus a kind-24 shape local for the data word and the
// material call 328 (retail's exact cell layout, but the callee-saved permutation moves: second ESI, next EBX,
// component EDI where retail has EBX, EDI, ESI; the search's best single pick, the property array pointer in ESI,
// gives 309); that with the hit copied y, x, z and published by aggregate assignment 364 (1275 B). On main's body the
// material read through a copy of the shape-material helper of src/unknown_182020.cpp (its output local scoped in the
// helper) 238 (frame still 0x40: the one-object origin keeps the cells packed). Body unchanged.
// Capturing the origin as xy, yz or xz plus its remaining coordinate gave 312/310/311. Loading the yz pair z first
// gave 310. The hit as xy or yz plus its remaining coordinate gave 322/322. Using yz for both captures, or z-first
// origin yz with xy for the hit, gave 360/360.
// Both meshes have a surface table at +0x2c. Shared record accessor 308, shared
// record and plane lookup 329. One plane call after selecting the surface number
// or record 372/345. Dispatch by transform after selecting the number or the
// direct record first 369/374. Consuming the returned plane in those two arms
// with number-first or direct-record-first selection 360/362. Embedded mesh
// addressing with separate calls, for the instance alone or both meshes, 308/308.
// All six single-call forms gave the 0x44 frame but changed the earlier spills.
// M3 lane 7 r249 (variant screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670; control 238). The fraction test as
// `fraction <= distance` 304; `valid` declared after the two indices 238 (same code); the hit copied after the fraction
// test, beside `valid` 306; the root's entity chosen by `type == 1 ? entity : NULL` and tested once 238 (same code); the
// material lookup writing straight into the result's field (no material local) 275. Body unchanged.
// M3 lane 6 r267 (h2m fast with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH each run; control 238; body
// unchanged). The data word's zero test moved into the pointer classifier 346 (1260 B); the classifier's clamp spelled as
// the existing integer pin macro 238 (same code); the root test as `!(root->type == 1 && root->entity)` 238 (same code);
// origin set through real_point3d_set from the transform's x, y, z 318 (1257 B); origin and hit both that way 373 (1270 B).
// M3 lane 3 r335 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238): the hit published by
// aggregate assignment 340 (1227 B) and a kind-24 shape local 327 (1249 B), both re-measured; the two together 359
// (1261 B); `valid` declared at the top 263 (re-measured); `valid` and the material output both at the top 250 (1246 B,
// first +0xc). Body unchanged.
// M3 lane 7 r255 (fast screen with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, aligned 180 / masked
// 104). The dead second root walk moved ahead of the component property read 341 (1243 B); the root's entity in a local
// used for the test and the property read 238; the component test as `component == component_index` 239; `other_index`
// and `index` declared as two statements, other first, 237 (aligned 182, one point and a declaration order: not kept);
// both indices set to NONE in each arm (an else for the entity test) 260 (1258 B). Body unchanged.
// M3 lane 11 r197 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). A byte scan of
// retail finds the register-held bounds of the 1..16 clamp (`mov ecx, 1; cmp ecx, edx; jg`, then 16) only here and in
// three unwritten functions, so no matched body shows its source form. Forms: origin as three reals read z, y, x through a
// position pointer 310; that with the hit published by aggregate assignment 350 (1243 B); the decode type named (`long
// type = data >> 29; if (type != 1)`) 238 (same code: still the mask compare); the hit as three reals published through
// real_point3d_set 322 (1262 B); both 360 (1260 B). Body unchanged.
// M3 lane GB r55 (18 fast trials with 0x1821d0, 0x182800, 0x1829b0, 0x183670 and cross-TU 0x182020/0x182b90; control
// 238 at 1247/1243 B, fr 0x40, +0x2, al 237, mk 101): __m128 contact position_distance and transform translation via
// setter + agg publish 334, z,y,x/y,x,z locals 349, 0x183910 x,z,y order 349, hit-only y,x,z + agg publish 309;
// non-union 3-real origin z,y,x setter + retail plane.d assoc 251 (mk 84); 3-local z,y,x origin 311 (mk 80); lane 11
// r95's 235 lead (1243 B, fr 0x44, mk 97) + next/next_shape + plane.d assoc 249 (mk 94), + (data>>29)-1 257 (1232 B,
// mk 90); clean combo next/next_shape + (data>>29)-1 + plane.d assoc on main 240 (1243 B), + named tag 240; cross-TU
// /O2 shared pin from unknown_182020.cpp ternary 238 (0x182b90 MATCH), preset 320 (0x182b90 115), pointer helper 320
// (0x182b90 112); cross-TU shape_material_index_get 238 (247 on kind-24 shape + component hit, fr 0x40);
// matrix_transform_vector vertical-plane transform 313; in-place j,k,i + += plane.d 239 (mk 96). Body unchanged.
// M3 lane 16 r224 (fast screens with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH each run; control 238 at
// 1247/1243 B): the node walk (0x183da0) moved into this machine's LTCG file next to 0x183d90, plain, with the
// standard marker, inline, and inline with the marker: retail calls it, ours expands it at both sites, 272 (1258 B)
// each with 0x1829b0 at 65; the published hit written through a result pointer 396 (1192 B); the clamp's `count - 1`
// named 238 (same code); the root's type bound to a reference local 300 (retail's register compare of the type comes
// back, but a loop pad then lands ahead of the dead walk loop and shifts the rest); the classifier's data bound to a
// reference local 238 (same code). A frame trace agrees with the notes above: origin x at +0x38 with the two unused
// dwords beside it. Body unchanged.
// M3 lane 14 r194 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238, aligned 180 / masked
// 104). The material output declared at function scope beside the validity flag 230 (frame 0x44 as retail, first +0x1a: the
// first and second node homes then sit at +0x14/+0x18 where retail has +0x10/+0x20; a moved declaration, so a lead only);
// the root's entity as a conditional (`type == 1 ? entity : 0`) then tested 238, the type tested first with the entity in a
// named local 238 (same code each); the dead second root walk ahead of the property scan 341 (1243 B); the distance sum
// ahead of the origin and hit copies 305 (1245 B). Body unchanged.
// M3 lane 4 r303 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238). The decode as
// `switch (data >> 29)` (the matched decoders of this key, 0x1ef3e0 and the biped one, switch on it) with the instance
// arm as default first re-measured 238 at retail's 1243 B (the surface index still sinks into the default arm, where
// retail computes it ahead of the `dec eax`; 0x1ef3e0 computes it ahead because several cases read it). On that
// switch: the kind-24 shape in a local for the data read and the material lookup 321 (retail keeps such a local in EBX
// and spills it, ours then reloads the data), with the surface decoded ahead of the entry 321; the material output
// declared at the kind-24 block's top 238; the surface declared inside the default arm 238; the kind named ahead of
// the entry and switched on 238 (same code each). Body unchanged.
// Carrying the accepted result key, validated slot, contact, contact normal or position snapshot
// across the material lookup gives 287/338/368/367/303 with per-arm normal stores and 323/323/364/359/370 with one
// normal store. Rejecting just after the mesh material write gives 275, the mesh-scoped validity
// flag 275, validity from the two plane tests 328, and consecutive plane/normal rejection guards 275.
// The key with a shared normal store reaches the 0x44 frame at 323. The mesh rejection reaches 1243 bytes at 275.
// Carrying the ordinary-shape entity across the material join with both NONE defaults 238,
// pair assigned under one entity test or two conditional expressions 324/324. Publish both
// indices directly on acceptance 347 (1243 bytes, frame 0x3c). Mesh defaults with conditional
// ordinary indices 260. One material across both paths, published before the joined property
// reads 367 or after the ordinary reads 296. Defer both reads to slope acceptance 299, finish
// the mesh side test before the joined reads 320, or defer them with a shared material 305.
// Stage a successful motion vector 335. Carry the direct distance, front-side test or origin projection across
// the motion query 305/323/305. Front-side test with staged velocity 356. Join the motion-entry field and
// signed distance 278, the surface record and side predicate 298, or the record, distance and staged velocity 306.
// The 278 form has retail's 0x44 frame and 1243 bytes. Its second node is at +0x18 against retail's +0x20.
// M3 lane GD r3 (24 fast trials with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247/1243 B, fr 0x40): void inline z,y,x origin helper + plane_distance_to_point 250 (reproduces retail's
// `[eax+0x58]` + `add eax, 0x50` load sequence, still one 12-byte home), both origin+hit + aggregate publish 333, x,y,z
// 251, by-value return point3f 354, non-union 3-real void z,y,x helper 250, + kind-24 shape + switch + agg publish 369,
// union `.n[2..0]` stores 309, `hkVector4::operator()` via `real_point3d_set` 251, `plane_distance_to_point` taking
// point3f by value 391 (`fr 0x4c`), `s_batch_contact` with `hkVector4` fields 323; `matrix_transform_vector` + `dot3f`
// + `plane_distance_to_point` 311, + retail `plane.d` assoc 314, `transform_vertical_plane_163db0` pointer idiom 313,
// inline `i,j,k` locals + retail `plane.d` assoc 312, `next_shape` local + retail `plane.d` assoc 238 (1246 B);
// kind-24 shape + switch + agg publish 351; `type` as enum-wrapper struct / an inline type getter 238/238; multi-return
// `pin(v,1,16)` forceinline / plain inline 238/238, `max(1,min(16,v))` 323 (1243 B), `min(16,max(1,v))` 238, `limited`
// before `value` 321 (1243 B), + multi-return `batch_shape_excluded` 311 (adds `setne al; test al, al`). Body unchanged.
// Lane AO r12 (fast with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control 238; body
// unchanged): the 1..16 classifier as a preset `limited = 1` compared as the left operand (`limited <= value`, then 16 and
// `limited >= value`) 320 (1243 B: the constants are still folded into immediates); as `value < 1 || value > 16` 355
// (1210 B); the root entity named for the test and the property scan 238; the key clamp's upper test as `count - 1 <
// key` 238, with a named `last` bound 238; the root's two tests as two returns 238 (all the same code); the material
// output declared after `valid` 230 (frame 0x44, first difference +0x1a), with the named bound 230 (NOT kept:
// declaration order, Y603's / r72's lead re-measured).
// M3 lane 6 r290 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238; body unchanged). The
// 1..16 classifier: a forceinline pin taking the value and bounds as `long const &` 374 (1287 B, the bounds go to stack
// cells); local `long const &` bounds 238 (same code); `16 < raised ? 16 : raised` over a named `1 > value ? 1 : value`
// 238 (same code); min of max and max of min as one nested expression 327 / 327 (1251 B); an if / else-if chain on a
// copy 238; an `if (1 > value) ... else if (16 < value) ... else` chain 238; the preset form re-measured 320 (1243 B) and
// spelled `!(value < limited)`, `limited <= value` or with `limited` declared first 320 / 320 / 321 (the compare stays
// `cmp value, limited`); the helper given the node and reading `node->shape->data` itself 321, preset 324 (still one
// data load), with the byte test as a bool helper on the node 321 / 324; the helper as a forceinline const member of the
// shape type 238, preset 320 (one load).
// M3 lane GC r8 (31 valid fast trials across 3 batches with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and
// 0x182b90, all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr=0x40, al=138, mk=65; body unchanged): void
// `z,y,x` origin helpers with direct `origin.x/y/z` plane reads (no `plane_distance_to_point`) still keep `origin` in
// one 12-byte home (`fr=0x40`): via `first->transform` offset (`__forceinline` / `static inline`) 318/318, via `(point3f
// const *)(first->transform + 0x50)` / non-union `s_pt3` / `point3f &` / `hkTransform::m_translation` 250 each (`349/349`
// insns, `al=135, mk=58`), + `k,j,i` plane-normal store order & retail `plane.d` association 251 (`al=133, mk=57`; `k,j,i`
// + `plane.d` alone 239); by-value `z,y,x` return without `plane_distance_to_point` 354; paired void `z,y,x` origin +
// `y,x,z` hit + aggregate publish 331. Non-union `s_pt3` init-list / `z,y,x` constructors 251/250 (`fr=0x40`), direct
// `z,y,x` without `pos` ptr 309 (`mk=56`), both ctors + agg publish 331; `hkVector4` direct `z,y,x` 311 (`mk=56`); plain
// `real origin[3]` (`2,1,0`) 311 (`al=129, mk=54`, still one 12-byte home at `fr=0x40`; + `real hit[3]` `1,0,2` with
// setter / agg publish 359/346, `real hit[3]` + agg publish alone 309, `origin[3]` + `next`/`ns` + `plane.d` assoc +
// `case 5: default:` switch 308 at `1243 B`, `mk=50`). Unpack helpers (`s_key_dec` struct / output pointers) and union
// bitfield / `case 5: default:` switches all 238-239 at `1243 B` (`surface` still sinks into `default:`); `plane_dot_xyz`
// by-value coords 238; `batch_node_entity` helper 238; `next`/`ns` + `plane.d` assoc 238; non-const local `lo=1, hi=16`
// passed by `long &` / struct clamp 238/238 (preset by `long &` or `enum` bounds 320/320, still `cmp value, limited`).
// M3 lane GD r26 (fast with the file's seven matched functions, all MATCH; control 238 at 1247/1243 B, fr 0x40, al 376,
// mk 126; 14 real trials, body unchanged): late-defined static or inline `pin_late` after `collect` (testing C2/LTCG vs
// C1XX folding) 238/238 (same code); late-defined three-helper exclusion (static or inline member methods) 377/377 (1212 B,
// folds further); late-defined preset pin after `collect` 326 (1243 B); late-defined `hkvec_to_point3f` for origin+hit 333,
// `pt_set_late` for origin alone 251 (mk 114, `movss` origin stores), `plane_dist_late` 238, `root_entity_late` 238, all
// late together 361; a typed transform struct 318 (mk 121); existing `c_type_47f957` material local in kind-24 arm
// 286 (assigned 286), at function scope 311 (recovers fr 0x44, +0x1e, al 359, still moves second-node home).
// M3 lane 4 r316 (fast screens with 0x1829b0, 0x1821d0, 0x182800 and 0x183670 MATCH; control 238, aligned 104): the
// fraction test as `results[key].fraction <= distance` 304 (1243 B); the hit copied after the fraction test 306 (1245 B);
// the origin and the hit both copied after it 306 (1245 B); the found flag stored last in the publication 255 (1251 B);
// the contact normal published as one aggregate 271 (1243 B). Body unchanged.
// M3 lane GA r91 (14 untried fast trials + 1 diag with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90
// all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): union `point3f` or non-union `s_pt3`
// `origin` assigned `z,y,x` (and union cross-arm `.n[2..0]` <-> `.x/.y/.z`) all 311 (`fr=0x40`, one 12-byte home);
// `s_pt3` `origin` + `y,x,z` `hit` + aggregate publish 346 (`fr=0x40`), + kind-24 `shape` local 366 (`fr=0x40`, moves
// `second` to `+0x20`); `__forceinline` `hk_pos_to_pt` + `plane_dist` 250 (`fr=0x40`); 16-byte `s_hkvec` `origin` 307
// (`1245 B`, `fr=0x44`, `+0x1e`, still one contiguous home); sequential double `root->type` check / two inline helpers
// 238 / 238, combined `root_entity = root->type == 1 ? root->entity : 0; if (root->type != 1 || !root_entity)` 346
// (`mov ecx, [eax+0x18]; cmp ecx, 1` with duplicate `cmp`); `shape_has_mat` bool helper (`0x1c5400` style) 335 (`1245 B`,
// `setne al; test al, al`), + preset `pin_1_16` 322 (`1248 B`, `mov ecx, 1`/`0x10` + `mov ecx, eax; cmp ecx, eax; je` +
// `setne al; test al, al`); diag embedded-assign ternary clamp 238; `plane.d = matrix->scale * plane.d + dot3f(...)`
// 237 (`1247 B`, under keep bar). Body unchanged.
// M3 lane 7 r284 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH each run;
// control 238 at 1247 B, frame 0x40). Frame packing on main: valid (1 byte), then first with the material and
// restitution sharing one slot, second with friction, index, other_index, distance, then the 12-byte origin and hit
// and the 16-byte plane. Forms: the key's step written `(data - 1) * 8` 238; the distance sum radius first 238 (both
// the same code); the hit copied ahead of the origin 237; `valid` declared after the two index locals 238;
// other_index declared ahead of index 237; the hit ahead of the origin with other_index first 237; on that 237 form:
// `valid` after the index locals 237, the distance computed ahead of the hit copy 305 (1245 B), the radius-first sum
// 237, the key range test as `key < 0 || key > count - 1` 306 (1243 B), the entity's property read ahead of its
// component read 239. Not kept (1 point, declaration order). Body unchanged.
// M3 lane GB r92 (14 compiled untried fast trials with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90
// all MATCH; control 238 at 1247/1243 B, +0x2, fr 0x40; body unchanged): `root_entity = root->type == 1 ? root->entity
// : NULL; if (!root_entity) return;` (ternary or `if`) 238/238 (folds to `cmp [eax+0x18], 1`); preset `limited = 1; if
// (limited <= value) { limited = 16; if (limited >= value) limited = value; }` 326 (1243 B), + `shape_has_material_flag`
// 320 (1243 B); `0x168b40`-style in-place plane transform (`x,y,z` copies, split or single `plane.d`) 312/312 (1250 B);
// kind-24 `shape` local + `(data >> 29) - 1` + `shape` to `0x1ee410` 321 (1243 B, moves `second` to +0x1c and shares
// its slot with `shape`; + `0x168b40` plane 327; + `root_entity` + `<=`/`>=` clamp + mat helper 266 at 1243 B);
// `origin.n[2..0]` + `dot3f(&plane.n, (vector3f const *)&origin)` 311, `origin.z` from `+0x58` + `tpos` +
// `plane_distance_to_point` 309 (1245 B), `vector3f_assign((vector3f *)&origin, ...)` + `plane_distance_to_point` 251
// (1260 B) all keep `origin` in one 12-byte home (`fr 0x40`); `z,y,x` `origin` (or 3-local `origin_z/y/x`) + `y,x,z`
// `hit` + aggregate publish + kind-24 `shape` + `0x168b40` plane 357/359 (1268 B).
// M3 lane GB r95 (22 compiled untried fast trials across 2 batches with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020
// and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body unchanged): retail scan confirms
// 0x1822f0 is the only game-speed function emitting `mov reg, imm; cmp reg, reg2; jg; mov reg, imm2; cmp reg, reg2; jl`.
// Classifier trials: `c_bounds(1,16)` ctor preset/ternary 320 (1243 B, al 234, mk 104)/238, late-defined static
// `pin(value,lo,hi)` preset/ternary/struct-by-value 320/238/320, `c_batch_contact_shape::get_data()` + preset 321,
// `dword limited` preset 320, and `0x1c5400`-style `get_shape()` + multi-return exclusion helper with preset pin 321
// (`setne al; test al, al` + `mov ecx, 1`/`0x10`, still one data load and value-first `cmp`). Root double `type == 1`
// check/helper 238/238 (still folds `cmp [eax+0x18], 1`). Late-defined `thiscall` ctor `s_pt3(x,y,z)` 251 (1260 B),
// `set` for `origin`+`hit`+agg publish 334, `set_from(transform)` in `z,y,x` order 250 (1259 B, mk 101: exact
// `[eax+0x58]; add eax, 0x50` load order, still one 12-byte home at fr 0x40); `point3f const &` `plane_dist` 238.
// `plane.n` `k,j,i`/`i,j,k` then `dot3f` `plane.d` 240/239 (+ `next`/`next_shape` 239 at 1246 B); `0x1da550`-style
// inline key decode + `switch (kind) { default: ... case 1: ... }` 238 (1243 B, `surface` still sinks). Non-overlapping
// `vector3f pub_normal` in `if (valid)` (fields/assign on HEAD 311/311, with `hit` setter+agg 344, with 3-real `z,y,x`
// `origin` 345 at 1279 B) stays at fr 0x40 without expanding `origin_x` into a 12-byte home.
// M3 lane GA r98 (28 compiled untried fast trials across 2 batches with 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40, al 149, mk 101; body
// unchanged): retail-matched `mov ecx, [eax+0x18]; cmp ecx, 1; jne` with zero extra compare is reproduced by an
// `if (root->type == 1) ... else if (root->type == 2)` (or `== 0`) root-entity check/helper 301 (1247 B, mk 99: 40
// consecutive prologue+root+scan insns exact; positional shift solely from a 3-byte loop-align NOP ahead of the dead
// 2nd walk; bare `if/else if` returns without entity local 238; 2-case `switch` still `dec ecx` 301, al 148, mk 100).
// Scoped `next_shape` inside `if (first->next)` without `next` local (reloading `first->next->shape->data`) 237
// (1246 B, register null test before kind-9 call; inline `batch_node_shape_is` 247). Shape-only exclusion helper after
// `shape_kind() != 24`: `static inline` stays out of line 351/351/353 (1216/1212 B); `__forceinline` multi-return 311
// (1250 B, mk 98, `setne`), single-expr 318 (1245 B), multi-return + preset pin 322 (1245 B, al 147, mk 87, `preset` +
// `setne`; with local `s` 322 at al 272). Local `bounds[2] = { 1, 16 }` bound-first ternary, late-defined static bound
// getters after `collect`, and late-defined static `data` getter all fold to HEAD 238. Brace-init `origin` (union or
// struct) 312 (1248 B), `vector3d_from_havok` into `(vector3f *)&origin` 251 (1260 B; both+agg publish 334), and
// late-defined static void `origin` setter after `collect` 251 (1260 B) all keep `origin` in one 12-byte home at fr
// 0x40. Inline `transform_plane` helper (`fwd+left+up` or `up+left+fwd` + retail `plane.d` `+=` assoc + `k,j,i` stores)
// 310 (1243 B, mk 92); inline `plane.d` `+=` + `k,j,i` 239 (mk 98); combo `next_shape` + `switch (data >> 29)` + inline
// `plane.d`/`k,j,i` 240 (1243 B), + `batch_root_entity` 301 (1243 B, mk 99), + `__forceinline` shape-excl + preset pin
// 306 (1243 B, al 153, mk 86: simultaneously hits `root_ecx`, `preset`, `setne`, `next_reg` and `dec eax`).
// M3 lane GC r36 (20 compiled untried fast trials across 2 batches with 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body unchanged): origin
// scalarization tests -- non-union `s_pt3` direct `z,y,x` 311 (`fr 0x40`, `[+0x28..+0x30]`), by-value `s_pt3` return
// `z,y,x` 354 (`1283 B, fr 0x40`), single-inheritance `{ real x; } : { real y, z; }` 311 (`fr 0x40`), non-union/union
// `z,y,x` `origin` + `y,x,z` `hit` + aggregate publish 346/346 (`fr 0x40`), by-value `point3f` plane side helper 382
// (`fr 0x4c`), and 16-byte `{ x, y, z, w }` `origin` (unwritten `w`) 309 (`fr 0x44, +0x1e`, still contiguous
// `[+0x44..+0x4c]`; + `hit` agg 347) -- all keep `origin` contiguous without splitting `y`/`z` to 4-byte cells.
// Classifier tests: `inline`/`__forceinline` template `pin_tmpl` preset 343/334 (out of line, `rev` 334, `T const &`
// bounds 361), preset `limited` before `value` (`limited != value` folds `mov ecx, eax`) 326 (`1243 B`), signed-vs-
// dword preset 321, no-`value`-local preset 321, `dword value` preset 326, and `union { dword raw; long id; byte *ptr; }`
// on `c_batch_contact_shape` preset/ternary 320 (`1243 B`)/238 all keep 1 data load and value-first `cmp eax, ecx`.
// `s_bsp_key` struct unpack + `switch (k.kind)` 238 (`1243 B`, `surface` still sinks), + `if (type == 1) ... else if
// (type == 2)` root check 300 (`1243 B`). Body unchanged at 238.
// M3 lane GA r102 (18 compiled untried fast trials + 1 `/Op` diagnostic with 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body unchanged): non-union
// `s_pt3` aggregate copy 238 (same code, `fr 0x40`), non-union `s_pt3` by-value plane side helper 382 (`fr 0x4c`),
// `hkTransform` + `hkVector4` + aggregate hit publish 349 (`fr 0x40`); runtime-stored non-const local `b[2]` bounds
// ternary 238 / preset 320 (`1243 B`), out-pointer `get_bounds(&lo, &hi)` 238, and `0x182800`-style pointer-bound
// `pin_ptr(v, &lo, &hi)` 238 all still constant-fold before compare canonicalization; separate plain `inline` exclusion
// helpers 377 (`1212 B`) and nested exclusion shape local 318 (`1245 B`) still keep 1 data load; plane transform
// `pj,pk,pi` `left*j`-first + local `plane_d` 240, separate `plane3f transformed` 351 (`fr 0x50`), `vector3f n = plane.n`
// 342 (`fr 0x4c`, + `next_shape` + aggregate publish 358), local `plane_d` alone 240 (`dot3f` 239), `switch (data >> 29)`
// `case 5: default:` 238 (`1243 B`, + `next_shape` + local `plane_d` 241, + `root->type == 1/2` 303); `/Op` diagnostic
// 248 (`1252 B, fr 0x40`). Body unchanged.
// M3 lane 3 r368 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238). Frame reading from the allocator's packing view: here the material word shares a cell with the first node and
// restitution, and origin is one 12-byte object with nine references, so the frame is 0x40. Retail's 0x44 frame has
// one more 4-byte cell: origin y and z are separate 4-byte objects (y shares the first node's and the material's
// cell), and only x keeps the 12-byte object, which then packs above the hit. LEAD (a declaration move, match-only):
// the material word declared at function scope (first line, after the index pair, or before the origin copy, all the
// same) 230 (1247 B, frame 0x44, first difference +0x1a): the frame size and the plane's cell become retail's, but the
// material then keeps a cell of its own and origin stays whole. Forms: origin as a three-real array 308 (1245 B);
// friction and restitution declared at function scope 238; the index pair declared first 275 (1244 B); the hit read
// member by member and published as one aggregate 310 (1249 B); the material word at the top of the surface arm 238;
// on the 230 lead: origin brace-initialised from the transform 308, origin assigned member by member 308 (origin stays
// one 12-byte object with nine references), the hit brace-initialised 326 (1262 B), both brace-initialised 360
// (1258 B). Body unchanged.
// M3 lane GB r106 (21 compiled untried fast trials + 1 `/Oa` diagnostic across 2 batches with 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body
// unchanged): parameter-ordered `pin_lhv(lo, hi, value)` preset/multi-return 326/320 (`1243 B`), direct preset vs
// `(long)shape->data` 321 (`1243 B, mk 94`), `limited` before `long const &val` 320, signed `long data` / `void *data`
// preset 321/321 (with shape local in exclusion 322, `mk 92`), and 3 shape methods `has_data`/`is_pointer`/`is_excluded`
// 351 (`1216 B`) all keep `cmp value, limited` and 1 exclusion data load. Non-union `s_pt3` without `&origin` anywhere
// (by-value setter `x,y,z` 251 `mk 93`, `z,y,x` 318, ctor `x,y,z` 251 `mk 93`, ctor `z,y,x` + hit + agg publish 333)
// and `__m128 const *` reads + agg publish 334 all keep `origin` contiguous at `fr 0x40`. Exact matched `0x168b40`
// in-place plane transform (`x,y,z` + `d` local) 312 (`1250 B, mk 88`, reproducing retail's `movaps` copy of old `j`;
// one-expr `plane.d` 312 `mk 91`); `s_batch_contact_node::get_shape`/`get_parent` accessors 237 (`1246 B`, register null
// test before kind-9 call, -1 under bar; + one-expr `168b40` 311 `mk 90`; + `168b40` + kind-24 shape + `switch (data>>29)`
// 326 `mk 87`; on match-only `short material` lead `fr 0x44`: 325 `+0x8, mk 87`, without `168b40`/shape 231 `1243 B, +0x1a`);
// 3-way `switch (root->type)` 301 (`dec ecx`); `/Oa` diagnostic 238.
// M3 lane 2 r211 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247/1243 B, frame 0x40, 138 lines apart by a masked line alignment; body unchanged). Retail's cells read
// off the listing at the final stack depth: +0x14 first node / origin y / material word, +0x18 origin z /
// restitution, +0x1c and +0x20 the index pair, +0x24 second node / the kind-24 shape / friction, +0x28 distance,
// +0x2c the hit, +0x38 a 12-byte object holding only origin x, +0x44 the plane. Retail reads the hit's members as
// floats into three registers (y, x, z) with two of the stores delayed past the fraction test, publishes it with a
// dword copy, and adds the radius from a register. Diagnostic forms (not source candidates): origin x in the record
// with y and z as two real locals 310 (frame 0x48, aligned 134: the two reals take cells of their own, +0x1c and
// +0x20, and do not join the node's or the material's); the same with the hit assigned member by member and
// published as one aggregate 347 (aligned 176); three real locals 310 (frame 0x40, aligned 130), with the member-wise
// hit and aggregate publish 348 (179); origin's members assigned z, y, x from a position pointer with the member-wise
// hit and aggregate publish 348 (176); main's origin with the member-wise hit and aggregate publish 310 (1249 B,
// 169). With a kind-24 `shape` local for the data read and the material lookup (retail keeps that shape in EBX and
// spills it to +0x24): alone 327 (1249 B, aligned 172); with the z, y, x member origin 328 (163); with the member-wise
// hit and aggregate publish 247 (1243 B, retail's length, aligned 173); with both 366 (1275 B); with the material
// word at function scope 328 (frame 0x44, 158), with all four 365 (1275 B, frame 0x44, 183); with the aggregate
// publish alone 359 (1261 B, 232); with three real locals 330 (162), with those and the member-wise hit 366 (1275 B).
// No form brings the aligned count under main's 138, so none is a lead; no two-real split reproduces retail's frame.
// M3 lane GB r115 (19 compiled untried source trials + 1 diagnostic across 2 batches with 0x1829b0, 0x1821d0, 0x182800,
// 0x183670, 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body unchanged):
// `0x182020`-style `if/else` clamp (`limited = 16; if (value <= limited)`) on `batch_shape_pointer` (alone or on both
// clamps) hits 233 (`1245/1243 B, mk 105`, -5 under keep bar, replacing immediate `cmp eax, 0x10` with `mov ecx, 0x10;
// cmp eax, ecx`; on `key` alone ties 238; sequential two-`if` clamp 321 at `1244 B`; 2-level inline id/pin helpers 377 at
// `1212 B`), + `get_parent`/`get_shape` node accessors hits 232 (`1244/1243 B, mk 103`, -6 under bar; + `switch (data >>
// 29)` 237/238 at `1243 B`; + typed BSP + match-only function-scope `short material` 230 at `1243 B, fr 0x44, +0x1a`).
// Untried `origin`/`hit` forms: `point3f *` returned by `real_point3d_set(&origin, ...)` in both `plane_distance_to_point`
// calls 251 (`1260 B`), 2-level inline Havok vector helper via `hkVector4::operator()` into `real_point3d_set` for
// `origin` 251 / both + aggregate publish 334, `0x183670`-layout `__m128` position-distance on `s_batch_contact` for `hit`
// + `distance` + aggregate publish 309 (`1249 B`) / + `hkTransform::m_translation` for `origin` 334 -- all keep `origin`
// contiguous at `fr 0x40`. Typed BSP structs tie 238 (same code); `short` `entry`/`surface` + `switch` 305 (`1243 B`);
// `0x168b40` in-place plane + retail `plane.d` assoc + `plane_distance_to_point` 312 (`1250 B, mk 104`); typed BSP +
// `switch` + kind-24 `shape` + `0x168b40` plane + `hit` setter + aggregate publish 329 (`1243 B`); node methods with
// `type == 1` / `else if (type == 2)` + typed BSP 301 (`1247 B`). Diagnostic `#pragma inline_depth(1)` 238. Body unchanged.
// M3 lane GA r121 (20 compiled untried source trials + 1 `/Ow` diagnostic across 2 batches with 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020 and 0x182b90 all MATCH throughout; control 238 at 1247/1243 B, +0x2, fr 0x40; body
// unchanged): file-local clamp taking `long const &` value with by-value `1`/`16` bounds (preset 320 at `1244 B`,
// ternary 322 at `1245 B`), `limited = 1` declared before reading `shape->data` with reversed `>`/`<` branches 321
// (`1243 B`) or with a file-local exclusion helper 322 (`1248 B`, emits `setne`), mixed `if` + ternary clamp 324
// (`1243 B`), preset-16-first clamp 320 (`1243 B`), and non-type template `<1, 16>` preset clamp 366 (`1223 B`, out of
// line) all keep `cmp value, limited` and 1 load of `shape->data`. Origin/hit tests: non-trivial default-ctor struct
// `z,y,x` 309 (`1245 B`), nested `{ struct { real x; } a; real y, z; }` `z,y,x` 309 (`1245 B`), `__forceinline` by-value
// `point3f` return `z,y,x` 350 (`1281 B`) and `x,y,z` for both + aggregate publish 394 (`1284 B`), `real_point3d_set`
// for `origin` alone 318 (`1257 B`), direct `z,y,x` `point3f` + `plane_distance_to_point` 311 (`1247 B`), `real_point3d_set`
// for `hit` + aggregate publish alone 309 (`1249 B`) or with `0x182020`-style clamp 321 (`1243 B`), and 3-scalar staged
// `hit` + aggregate publish 309 (`1249 B`) all keep `origin` contiguous at `fr 0x40`. `switch (data >> 29)` with
// `case 1` first + `surface` before `entry` + `plane.d` assoc 322 (`1227 B`) and explicit `case 5`/`case 1`/`default`
// 308 (`1248 B`) both emit `dec eax; je` while sinking `surface`. Combined `0x182020`-style clamp + node accessors +
// `plane.d` assoc 322 (`1243 B`), + `root->type == 1/2` + exclusion helper 349 (`1254 B`). Diagnostic `/Ow` 238. Body unchanged.
// M3 lane 16 r253 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247/1243 B, aligned 180, masked 104; body unchanged): the hit read member by member in retail's y, x, z order
// with the found result's position published as one aggregate, origin as main 310 (1249 B, aligned 237); the radius
// named ahead of the origin copy and added from it 248 (aligned 191); the distance computed ahead of the hit copy 305
// (1245 B, aligned 179); that with the aggregate position publish 340 (1227 B); the root's entity read once into a
// local for the test and the property call 238 (aligned 190). Body unchanged.
// M3 lane 14 r215 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247 B): the hit bound as a const reference to the contact's position 335 (1243 B); the first node's shape
// in a named local for its kind call and radius 330 (1264 B); the origin bound as a const reference to the transform's
// position 381 (1208 B); the component test written component first 313 (1245 B); the clamp's upper bound in a named
// local used twice 238 (aligned 184 against 180). Body unchanged.
// M3 lane 4 r324 (fast screen with 0x181db0, 0x182b90, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410, all
// MATCH; control 238 at 1247 B, aligned 180, masked 104). Forms: the key's range as `key < 0 || key >= count` with no
// clamp 307 (1243 B, aligned 193: retail keeps the clamp's register arms); the else arm's indices as `entity ? ... :
// NONE` ternaries 258 (1259 B); the result's fraction named ahead of its test 238 (same code); the instance arm's plane
// side test as `... > plane.d` 305 (1243 B, aligned 183: retail subtracts d and compares with zero); the contact
// normal's k named ahead of the final test 238 (same code). Body unchanged.
// M3 lane 13 r219 (fast screen with 0x181db0, 0x182b90, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300, 0x1ee410, 0x1829b0,
// 0x1821d0, 0x182800, 0x183670 and 0x182020, all MATCH; control 238 at 1247 B). Forms, each 238 with the same code:
// the instance arm's plane index passed straight to bsp3d_get_plane; the map global read at each use instead of the
// local; the matrix view declared right after the instance; the entry index as a dword; the record arm's map global
// in a local for both reads. Body unchanged.
// M3 lane 14 r218 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247 B). A forced-ranking search (12 single decisions) found nothing below 237. Forms: the root's type through
// a trivial const accessor on the node 238 (same code); the next node's shape through a trivial const accessor 237
// (1246 B: the kind-9 test then loads the shape into a register and tests it as retail does, but in EAX where retail
// uses ECX and copies it to EAX for the table load; lead, one point); every node shape read through that accessor 237;
// the same with the key adjustment through it 237; the next node read once into a named local with the accessor 310
// (1245 B); the shape's data word through a trivial accessor in the exclusion test 238 (same code); the three accessors
// together 237; the valid flag assigned from each arm's side test 331 (1253 B). Body unchanged.
// M3 lane 6 r310 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238): origin const; the fraction test as `!(distance < fraction)`; the instance arm's plane index as a long; the
// record arm's 0x20 flag through TEST_FIELD_BIT; friction and restitution declared ahead of the entity lookup: 238 each
// (same code). Body unchanged.
// M3 lane 6 r311 (fast screens with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control
// 238 at 1247 B). Retail reads the shape's data word three times (the zero test, the 1..16 classifier, the byte
// test) and, with its classifier free of an unconditional jump, places the property scan's found arm after the key
// clamp's jump where ours places it after the classifier's. Forms: the hit copied ahead of the origin 237 (1247 B, one
// point); index and other_index declared one per line ahead of `valid` 238; the key adjustment as `(data - 1) * 8`
// 238; the distance summed radius first 238 (same code each); the key range as one `key < 0 || key > count - 1`
// test with no clamp 306 (1243 B). Body unchanged.
// M3 lane 11 r230 (fast screens with 0x1829b0, 0x1821d0, 0x183670 and 0x182b90, all MATCH each run; control 238 at
// 1247 B, aligned 180, masked 104). Forms: the hit copy after the fraction test 306 (1245 B); origin and hit both
// after it 306; `plane` declared beside `valid` 238 (same code); the material out-value declared beside `valid` 230
// (1247 B, first +0x1a, aligned 168, masked 102: the frame is then retail's 0x44 with the out-value at retail's slot;
// a declaration placement, lead only); the two indices declared ahead of `valid` with friction and restitution ahead
// of the entity lookup 238 (same code). Body unchanged.
// M3 lane 3 r377 (fast screens with 0x1829b0, 0x1821d0, 0x183670, 0x182b90, 0x1c5400 and 0x1d4880, all MATCH each
// run; control 238 at 1247 B; lane 11 r230's out-value lead re-measured 230). Retail copies the hit point in with
// float moves and out with dword moves (ours the other way round), and its exclusion test is the sequence of
// src/unknown_1c25a0.cpp's contact_shape_has_material except that it reads the data word three times. Forms: the
// exclusion test as a call to that existing helper (inlined at link time) 252 (1248 B: retail's `setne al; test al,
// al`, still one data load and the classifier's immediate compares, as in 0x1c5400); that with the material out-value
// beside `valid` 242 (1248 B); on the out-value lead, the hit read through real_point3d_set and published by aggregate
// assignment 311 (1249 B); that on the helper form 323 (1250 B); the classifier's clamp through the existing
// contact_metadata_pin 238 (same code). Body unchanged.
// M3 lane 11 r234 (fast with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH; control 238 at
// 1247 B): the exclusion test's byte read as `*(byte *)(data + 0x1e)` 238; `hit` declared and then assigned 238; the key
// adjustment as `8 * data - 8` 238; `plane` declared at the top of the kind-24 arm 238 (same code each); the distance
// as the contact's distance then `+=` the radius 248 (1247 B). Body unchanged.
// M3 lane 3 r380 (fast screens with 0x1829b0, 0x1821d0, 0x183670, 0x182b90 and 0x1c5400, all MATCH each run; control
// 238 at 1247 B). Lane 11 r230's out-value lead (the material out-value declared beside `valid`) rebuilt 230; on it: the
// hit copied ahead of the origin 229 (1247 B); the decode as `switch (data >> 29)` with the instance arm as the default
// first 230 at retail's 1243 B; both 229 at 1243 B (one point, match-only: a declaration move and a switch for an if);
// that with the plane's normal stored before its distance is computed 229 (same code). On main: the switch alone 238 at
// 1243 B; the normal stored before the distance 238 (same code). Left on the 229 form: retail copies the origin and the
// hit with float moves into separate homes (origin x in its own 12-byte home, y and z in scalar cells, the same
// first-member-only home as 0x22cf0's offset), ours copies both aggregates with dword moves; the plane rows' schedule
// and the publication copy follow from that. Body unchanged.
// M3 lane 8 r309 (fast screens with 0x1829b0, 0x1821d0 and 0x182800, all MATCH each run; control 238 at 1247/1243 B):
// the root guard as `!(root->type == 1 && root->entity)` 238 (same code; the type compare still folds); the material
// output declared at the top of the kind-24 arm 238 (same code); the hit copy declared ahead of the origin copy 237
// (a declaration order, under the bar); the two entity indices declared ahead of the valid flag 238 (same code); the
// friction and restitution outputs declared in the other order 238 (same code). Body unchanged.
// M3 lane 2 r226 (reduced-image screens with 0x1829b0, 0x1821d0, 0x183670, 0x182b90 and 0x1c5400, all MATCH each run;
// control 238 at 1247/1243 B, frame 0x40, aligned 138). The array-member write that gives 0x22cf0's offset its
// first-member home does not split this origin: every form below keeps frame 0x40 with x, y and z in one 12-byte
// home. Forms: the origin's `n[0]`, `n[1]`, `n[2]` assigned from a position pointer's x, y, z 312 (1248 B); assigned
// `n[2]` first 311; that with both side tests reading `origin.n[]` 312 (same code); three reals read z, y, x and
// then stored through `n[0..2]` 312 (same code); the hit's `n[]` assigned x, y, z with the position published as one
// aggregate 309 (1249 B); both 349; the origin through a file-local setter storing `n[0..2]` 251 (1260 B, the same
// code as real_point3d_set), the hit through it too with the aggregate publish 334; x stored through a `real *` to
// the first member with y and z assigned directly 312 (1252 B); a three-real store helper taking `&origin.x` or
// `origin.n` 251 (same code as the setter), with the hit through it as well 334; a helper reading z, y, x from a
// `real const *` and storing through a `real *` 251, for both 334. Body unchanged.
// M3 lane 6 r317 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH each run;
// control 238 at 1247 B). Lane 3 r380's 229 lead rebuilt (the material out-value beside `valid`, the hit copied ahead
// of the origin, the decode as a switch with the instance arm as the default): 229 at 1243 B, first +0x1a, still
// 229 rows apart (the root type compare, the 1..16 clamp and the origin copies all differ), so no byte match is near.
// Forms on main: the hit set member by member and published by aggregate assignment 310 (1249 B); the origin read
// member by member from the transform 308 (1245 B); one entity local for the root guard (`type == 1 ? entity :
// NULL`, tested) reused by the else arm's lookup 238 (same code); the plane declared inside each decode arm 238
// (same code); the next node's shape in a named local inside an `if (first->next)` block 307 (1245 B). Body unchanged.
// M3 lane 13 r230 (H2M_FAST with 0x1829b0, 0x1821d0, 0x182800, 0x182020 and 0x182b90, all MATCH each run; control 238 at
// 1247/1243 B, frame 0x40). Retail's copy run after the key clamp loads the origin z, y, x and the hit y, x, z with
// float moves; the hit lands in one 12-byte home at +0x2c, the distance at +0x28, the origin's x at +0x38 and its y and
// z in the cells the node pointers used. Forms: the origin `point3f const` 238; declared, then assigned 238; the
// origin and the hit in one declaration 238; the hit `point3f const` 238 (all the same code); the distance computed
// ahead of both copies 305 (1245 B). Body unchanged.
// M3 lane GD r62 (26 compiled untried fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH throughout; control 238 at 1247/1243 B, +0x2, fr=0x40, al=149, mk=101; body unchanged): bound-first nested `if`
// clamp (`limited = 1; if (limited <= value) { limited = 16; if (limited >= value) limited = value; }`) in
// `batch_shape_pointer` (plain, empty-`if`/`else`, `const &` bounds, or with a file-local material-data helper) hits
// `320` (`1243/1243 B, al=146, mk=90`, emitting exact 9-insn `mov ecx, 1; cmp; mov ecx, 0x10; cmp; mov ecx, eax; cmp
// ecx, eax` while still keeping value-first `cmp eax, ecx` and 1 data load; same on both clamps `320` at `mk=100`);
// bound-first `const &` ternary clamp ties `238`. `switch (data >> 29)` with `case 5` / `case 1` / `default: __assume(0)`
// hits `238` (`1243 B, al=144, mk=100`), whereas `case 1` / `case 5` / `default: __assume(0)` (plain or through a
// file-local key-decode helper) hits `323` (`1227 B, al=129, mk=88`), matching all 20 consecutive decode+instance
// instructions `0x1824e2..0x182530` verbatim including unsunk `and ecx, 0x1fff` ahead of `dec eax; je`; combining that
// switch with the bound-first `if` clamp gives `340` (`1222 B, al=125, mk=76`), + kind-24 `shape` local `346` (`mk=77`),
// + `root->type == 1/2` + scoped `next_shape` `321` (`1221 B, al=132, mk=72`; with `default` switch `308`). On the
// match-only `short material` beside `valid` lead (`fr=0x44`, `229` repro at `1243 B`): `plane_distance_to_point` in
// both arms `230` (`1243 B, al=151`), + file-local in-place plane transform `309`, + `real_point3d_set` for `origin`
// `310` (`1249 B`), + `z,y,x` `origin` and `y,x,z` `hit` helpers + aggregate publish `315` (all keep `origin`
// contiguous); + `case 1`/`case 5`/`__assume(0)` `324` (`229` order `323`, decode helper `324`), + bound-first `if` clamp
// `338`/`339` (`al=125, mk=76`), + `shape` `345`, + all pieces `332` (`mk=73`); `229` + bound-first `if` clamp (default
// or `case 5`/`case 1`/`__assume(0)`) `327`/`327`. Body unchanged at 238.
// M3 lane GD r64 (33 compiled untried source trials + 1 `/Os` diagnostic across 2 batches with all 12 matched peers
// 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and
// 0x1ee410 MATCH throughout; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on clean HEAD: `const`
// `shape_kind()` with `get_shape`/`get_parent` accessors `237` (`1246 B`); unsigned `dword` ternary clamp, a file-local
// forceinline byte-0x1e helper re-reading `shape->data`, and surface-arm `k*z + j*y + i*x` dot order all tie `238` (same
// code); file-local `hkVector4` normal helper `239` (`1247 B`); `{ real x; real yz[2]; }` split struct via
// `real_point3d_set` cast `251` (`1260 B, fr=0x40`); passing `&second->shape->data` to a ternary or preset helper
// `294`/`319` (`1249`/`1244 B`); direct `origin.x/y/z` + `plane_distance_to_point` `308` (`1245 B`; + `hit.x/y/z` +
// aggregate publish `348`), `origin.n[0..2]` / `origin.n[2..0]` + `plane_distance_to_point` `312`/`311` (`1248`/`1247
// B`), `origin.n[0..2]` or `origin.x/y/z` + `dot3f` `312`/`312`, and all three `hkVector4` helpers + aggregate publish
// + `plane_distance_to_point` `334` (`1260 B`) all keep `origin` contiguous at `fr=0x40`; direct bound-first clamp macro
// `321` (`1243 B`); `do/while`-`break` or `goto` preset clamp `326`/`326` (`1243 B`, moving the property-scan found arm
// after the key clamp while keeping `cmp eax, ecx; jl` and 1 data load); aggregate `results[key].position = hit` alone
// `340` (`1227 B`); `0x184440`-style in-place plane transform `342` (`1271 B, fr=0x4c`); calling
// `havok_entity_component_index_get(root->entity)` at entry `368` (`1210 B`, stays out of line). On the match-only `229`
// lead (`short material` beside `valid` + `hit` ahead of `origin` + `default:` switch, `fr=0x44`): `0x182020`-style
// `if/else` clamp (alone, with `0x182020` `key` clamp, or with surface `k*z + j*y + i*x`) `228` (`1243 B, +0x1a`, NOT
// kept); `key` clamp alone, `0x182020` clamp + `const` accessors, and `0x182020` clamp + `hkVector4` normal `229`;
// `const` accessors alone `230`; `origin.n[0..2]` + `plane_distance_to_point` `306`; `root->type == 1/2` `310` (+
// `0x182020` clamp `312`); `0x184440` plane transform `335` (`fr=0x50`); aggregate publish alone `336` (`1221 B`).
// Diagnostic `#pragma optimize("s", on)` around `collect` `485` (`1103 B`): compiles the existing `batch_shape_pointer`
// ternary directly to retail's bound-first `cmp ecx, eax; jg; ...; cmp ecx, eax; jl; mov ecx, eax; cmp ecx, eax; je`
// pattern (with `/Os` constant encodings), pointing to a size-optimized helper TU inlined into `/O2` `collect`. Body
// unchanged at 238.
// M3 lane 11 r239 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670 and 0x182b90, all MATCH every run;
// control 238): the classifier helper reshaped for both call sites. The data word passed by value with the
// conditional clamp 320 (1243 B); by value with each bound preset in the result (`limited = 1; if (!(limited >
// value)) { limited = 16; ... }`) 326 (1243 B: the bounds sit in ECX as retail, but the word is loaded once and
// compared `cmp eax, ecx`, where retail reloads it into EDX for each bound); the shape pointer kept, with that
// preset reading the word at each use, 321; by value with `limited <= value` / `limited >= value` 326; the shape
// pointer with the preset on a named value and the result compared with a re-read word 320. Body unchanged at 238.
// M3 lane 6 r319 (reduced-image screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670 and 0x182b90, all MATCH every run; control
// 238 at 1247 B): both plane arms publishing the normal through vector3f_assign 322 (1229 B); the entity's two
// indices fetched other index first 240; the material out-value declared at the kind-24 arm's top beside the data word
// 238 (same code); the bsp global read at both uses (no local) 238 (same code); the key clamp written inside the
// rejection test (no `limited` local) 238 (same code). Body unchanged at 238.
// M3 lane GD r72 (12 compiled untried source trials + 1 `/Os` helper diagnostic with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410;
// control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): all 6 early guards nested in positive `if` blocks (zero
// early returns), `const` node pointers + `const shape_kind()`, nested `if (valid) { if (contact->normal.k > scale) }`,
// two early returns at the tail, `first->shape` read right after the key clamp, and `if (root->type == 1) { if
// (!root->entity) return; } else return;` all tie `238` (`1247 B`, identical code); separate nested `if` blocks with
// `bool excluded` `248` (`1247 B`, flips the `results[key]` SIB base/index order); `s_batch_contact_node` inheriting
// `s_node` with inline accessors `237` (`1246 B`, register null test before kind-9 call, -1 under keep bar); instance
// normal computed and stored in `k, j, i` order with explicit `plane.d` grouping `240` (`1247 B`); `for (long i = 0;
// i < 3; i++)` `origin` copy `251` (`1260 B, fr=0x40`) and descending `for (long i = 2; i >= 0; i--)` `origin` and
// `hit` copies + aggregate publish `333` (`1259 B, fr=0x40`, matching retail's `[eax+0x58]` + `add eax, 0x50` load order
// while keeping `origin` contiguous); SSE `_mm_load_ss`/`_mm_store_ss` `origin` copy `425` (`1306 B`, forces `and esp,
// -16` and breaks `0x182b90` 164 and `0x181db0` 69). Diagnostic `#pragma optimize("s", on)` on non-forceinline
// `batch_shape_pointer` `377` (`1212 B`, stays out of line at both call sites). Body unchanged at 238.
// M3 lane GB r134 (20 compiled untried source trials + 1 `/Os` helper diagnostic across 2 batches with all 12 matched
// peers 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300
// and 0x1ee410 MATCH every run, 0 caveats; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): sibling
// 0x182b90-style material-index inline helper, plain `static inline` root walk, late-defined static pointer-returning
// shape-data helper for the 0x1e byte test, nested `if (first->next)`, and `i*x + j*y + k*z` plane dot in both arms
// all tie `238` (`1247 B`); non-union or union late-defined static `origin` conversion helpers and `__cdecl` `origin`
// conversion helper all score `251` (`1260 B, fr=0x40`, keeping `origin` contiguous in x,y,z order; pairing `origin`
// and `hit` with aggregate publish and normal helper gives `334`); 1-case `switch (root->type)` `301` (same with
// 0x182020 key clamp and material helper); `distance >= results[key].fraction` `304` (`1243 B`); value-first direct
// clamp macro at both sites `321` (`1243 B`); 4-arg out-pointer key-unpack helper with `case 1`/`case 5`/`default:
// __assume(0)` `322` (`1227 B`, inline without shape local) / `333` (`1231 B`, late-defined static with kind-24 shape
// local); late-defined static 0x163db0-style in-place plane transform `348` (`1277 B, fr=0x4c`; combined with unpack,
// data helper and `__cdecl` vector helpers `390` at `1280 B, fr=0x54`); shared shape local across both `kind == 24` and
// `else` arms `362` (`1206 B, fr=0x44, +0x8`); late-defined static non-inline multi-return exclusion helper `381`
// (`1209 B`, out of line). Diagnostic `#pragma optimize("s", on)` on `__forceinline batch_shape_pointer` ties `238`
// (inherits caller `/O2`). Body unchanged at 238.
// M3 lane GC r72 (24 compiled untried fast trials across 2 batches with all 12 matched peers 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every
// run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): mirrored (`> 16` first) and
// `>= 1` `0x182020`-style clamps in `batch_shape_pointer` both hit `233` (`1245/1243 B`, -5 under keep bar; with
// `s_batch_contact_node` parent/shape accessors `232` at `1244/1243 B`, -6 under keep bar; same `232` using `0x182020`
// clamp with member root walk, both-arm `plane_distance_to_point` and record `bsp` local, `0x182020` key clamp, or
// accessors at every node use; with `0x163db0`-style `plane.d` `233`); `static long const` bounds, member root walk
// alone, and bitfield-union key with `if` all tie `238` (`1247 B`, same code); normal-first `0x163db0`-style `plane.d`
// `239` (`1247 B`); file-local `z,y,x` `point3f *` origin helper + `plane_distance_to_point` `250` (`1259 B, fr=0x40`,
// still contiguous; with `y,x,z` hit helper + aggregate publish `331`); `0x182020` shape clamp + mirrored key clamp
// `305`; value-arg `0x182020` shape clamp + accessors `322` (`1243 B`); existing `vector3f_rotate_into_axes` `341`
// (`1271 B, fr=0x4c`; with `0x163db0`-style `plane.d` `341`; with `0x182020` clamp + accessors `335`); double-eval
// `MAX`/`MIN` macros directly on `(long)shape->data` (either nesting) `348` (`1261 B`, still 1 load); non-forceinline
// `0x182020` clamp `377` (`1212 B`, out of line); `s_query_batch_result *` pointer in the publish block alone `396`
// (`1192 B`). Body unchanged at 238.
// M3 lane GA r141 (38 untried compiled fast trials + 1 repro across 3 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH unless noted, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40, mk=97; body unchanged).
// On HEAD (238, 22 trials): plain non-union 3-float POD struct aggregate copy and an entry node-entity inline helper
// tie `238` (`1247 B`); non-union POD `origin` via inline/static-above/late-static `z,y,x` `hkVector4` helper (alone
// or with static-above plane distance), `point3f` static-above `z,y,x` helper, descending `real[3]` loop, and
// private-field `class` with `z,y,x` setter all score `250` (`1259 B, fr=0x40, mk=83`), while `x,y,z` /
// `real_point3d_set` static-above helpers (union or non-union) score `251` (`1260 B, fr=0x40, mk=89`, all three
// static-above converters + aggregate publish `334`); direct `z,y,x` non-union POD `origin` (direct or inline-helper
// plane reads) and union `z,y,x` writes with `.n[]` reads score `311` (`1247 B, fr=0x40, mk=78`, matching retail's
// `[eax+0x58]; add eax, 0x50` load sequence while staying contiguous); `__m128` `position_distance`/`normal` on
// `s_batch_contact` + aggregate publish `315` (`1252 B, fr=0x40`); static-above `batch_shape_pointer` `377`
// (`1212 B`, out of line); by-value `point3f` plane-distance helper `382`/`391` (`1307`/`1298 B, fr=0x4c`); local
// `hkVector4` snapshot `412` (`1295 B, fr=0x44`, forces stack alignment and breaks `0x182b90` 164 and `0x181db0` 69).
// On the `232` base (`0x182020`-style clamp + `get_parent`/`get_shape` accessors, repro `232` at `1244/1243 B,
// mk=93`; 16 trials): entry node-entity helper (inline or static-above), `s_batch_contact_node` inheriting `s_node`,
// separate `root->type`/`entity` guards + file-local material-index helper, `radius`-first distance +
// `plane_distance_to_point`, `0x182020`-style `key` clamp + `(data - 1) * 8`, and `hkVector4` `contact->normal` all
// tie `232` (`1244 B, mk=93`, -6 under keep bar); `switch (data >> 29)` `case 5`/`case 1`/`default: __assume(0)`
// `234` (`1243 B`); `(data >> 29) - 1` (alone, normal before `plane.d`, or with `plane_distance_to_point`) `238`
// (`1243 B`); `fraction <= distance` `303` (`1243 B`); direct `z,y,x` non-union POD `origin` `305` (`1244 B, mk=74`);
// file-local `0x182020`-clamp exclusion helper `307` (`1247 B`); `case 1`/`case 5`/`default: __assume(0)` `319`
// (`1224 B, mk=81`); kind-24 `shape` local `321` (`1246 B`). Body unchanged at 238.
// M3 lane GB r144 (21 untried compiled fast trials + 1 repro across 2 batches with 12 matched peers MATCH, 0 caveats;
// control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (9), by-value `point3f` (`x,y,z` / `z,y,x` /
// `__forceinline`) and non-union 3-float POD (`z,y,x`) converters for `origin` score `355`/`354`/`354`/`354`
// (`1284`/`1283 B, fr=0x40`, contiguous; with `hit` + aggregate publish `394`/`392`); pointer-returning `point3f *`
// `z,y,x` converter for both + aggregate publish `333` (`1259 B, fr=0x40`); constructor-initialized `z,y,x` `origin`
// `250` (`1259 B, fr=0x40`); file-local `bool` `[0x1e] != 0xff` helper ties `238` (`1247 B`). On the clean `232` base
// (`0x182020`-style clamp + node parent/shape accessors, repro `232` at `1244/1243 B`; 12), `bool` `[0x1e]` helper,
// `parent_shape` local (alone or with `bool` `[0x1e]`), a data-field accessor, full node parent/shape accessors, typed
// transform with `position` at `+0x50`, a root-entity accessor, and a member root walk all tie `232` (`1244 B`, -6 under
// bar); constructor-initialized `z,y,x` `origin` `244` (`1256 B`); file-local pointer-returning material-data helper
// `315` (`1243/1243 B`); by-value `z,y,x` `origin` `348` (`1280 B`, with `hit` + aggregate publish `389`). Body unchanged at 238.
// M3 lane 3 r386 (fast screen with 0x1829b0, 0x1821d0, 0x182800, 0x183670 and 0x182b90, all MATCH every run; control
// 238): the hit set through real_point3d_set from the contact's three members with the published position an aggregate
// assignment (the origin unchanged) 309 (1249 B); the hit set that way alone 322 (1262 B); the root entity read into a
// local ahead of the type test, the property scan taking it, 238; `index` and `other_index` declared in two statements
// 238; the root guard testing the entity before the type 238 (the three 238s the same code: the type is still compared
// in memory). Body unchanged at 238.
// M3 lane GD r87 (32 compiled untried fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (13),
// a file-local pointer-bounds clamp helper, a file-local early-return clamp helper, record-arm `i*x + k*z + j*y` dot,
// `else`-arm ternary entity lookup, and `memcpy` for `origin` all tie `238` (`1247 B`); `dot3f` for `plane.d` `237`
// (`1247 B`), `0x182020`-style `key` clamp with node parent/shape accessors `237` (`1246 B`), explicit `plane.d`
// grouping `239`, `0x182b90`-style `short[2]` material buffer `239` (`fr=0x40`), full node/shape accessors `247`, `for`
// root walk `248`, `i, k, j` published normal `299` (`1243 B`), and `memcpy` for `hit` with aggregate publish `340`
// (`1227 B`). On the clean `232` base (`0x182020`-style clamp + node parent/shape accessors, repro `232` at `1244/1243 B`,
// -6 under bar; 19), record-arm `i*x + k*z + j*y` dot, nested positive entry `if`, `else`-arm ternary entity, and
// node/shape accessors for `first`/`second` shape, `data`, `key` and `transform` all tie `232` (`1244 B`); explicit
// `plane.d` grouping, `dot3f` `plane.d` and `short[2]` material buffer `233` (`fr=0x40`); pointer-bounds or
// early-return clamp helpers with parent/shape accessors `237` (`1246 B`); `radius` accessor or all accessors `242`;
// `c_type_47f957` material local `280` (`1251 B`); `root->type == 1/2` `297` (`1244 B`); `i, k, j` published normal
// `298` (`1243 B`); file-local exclusion helper `307` (`1247 B`); aggregate `hit` publish `342` (`1224 B`). Body
// unchanged at 238.
// M3 lane GC r86 (22 untried compiled fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD,
// `0x182020`-style clamp reading `(long)shape->data` directly without a `value` local `233` (`1245 B`, -5 under bar)
// and a file-local 3-temp `x, z, y` non-`__m128` point converter for `origin` `251` (`1260 B, fr=0x40`, still
// contiguous). On the clean `232` base (`0x182020`-style clamp + node parent/shape accessors, repro `232` at
// `1244/1243 B`, -6 under bar): `const shape_kind()`, signed `long data`, direct `(long)shape->data` clamp, `if/return`
// clamp exit, both-arm `k, j, i` plane side test, shared node entity getter across both entry and `else` arms,
// kind-24-scoped `plane`/`material`, shared 3-arg `0x182020`-style clamp across shape and key, a file-local shape
// material-index helper, 4-float non-`__m128` contact fields, and `dword entry`/`surface` all tie `232` (`1244 B`);
// direct `second->shape->data` reads in kind-24 reach exact `1243/1243 B` at `232` (`-6`, under keep bar); `0x163db0`
// `+=` `plane.d` + `k, j, i` normal `233`; `if/else if/else` clamp `237` (`1246 B`); 2-arm `switch (data >> 29)`
// (`default:` first / `case 1:` first, no `__assume(0)`) `238` (`1243 B`) / `323` (`1224 B`); 3-temp `x, z, y` point
// converter for `origin` `245` (`1257 B`, with `hit` + aggregate publish `331`); `short entry`/`surface` `297`
// (`1243 B`); `limited != value` clamp return `322` (`1243 B`). Body unchanged at 238.
// M3 lane GD r92 (24 untried compiled fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (7),
// file-local `const &`-bounds (value or all-ref) pin helpers and `1 > v ? 1 : (16 < v ? 16 : v)` both-left ternary tie
// `238` (`1247 B`); `origin.n[2..0]` union writes with `.x/.y/.z` reads `309` (`1245 B, fr=0x40`; + `hit.n[]` +
// aggregate publish `349`); `0x1c5400`-style exclusion helper `326` (`1250 B`); file-local `hkVector4` `real_point3d_set`
// helper for both + aggregate publish `334` (`1260 B`). On the clean `232` base (`0x182020`-style clamp + node
// `get_parent`/`get_shape` + direct kind-24 `second->shape->data`, repro `232` at `1243/1243 B`, -6 under bar; 17):
// two-helper min/max clamp (`1244 B`), inline key clamp (`1243 B`), and `0x182020`-style key clamp (`1243 B`) tie `232`;
// `case 5`/`case 1`/`default: __assume(0)` `switch` on direct `second->shape->data`, bitfield union, or a file-local
// 4-arg unpack helper `233` (`1243 B`, `case 1` first `318` at `1224 B`, with kind-24 `shape` local `256` at `1243 B`);
// `hkVector4` `real_point3d_set` helper on `origin` only `243` (`1255 B`; both + aggregate `331`); `hit`
// `real_point3d_set` + aggregate `301` (`1244 B`); `origin.n[2..0]` `304` (`1243 B`, same with `plane_distance_to_point`;
// + `hit.n[]` + aggregate `347`); 3-arg inline plane-transform helper `316` (`1230 B`); preset both-left `if` clamp
// `322` (`1243 B`); `0x1c5400`-style exclusion helper `323` (`1247 B`). Frame stayed `0x40` across all trials. Body
// unchanged at 238.
// M3 lane GB r156 (15 untried compiled fast trials + repros across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD,
// `0x168b40`-style `x, y, z` locals writing `plane.n` directly (stepwise or single-expr `plane.d`) `312`/`312`
// (`1250 B`), ascending 3-element loop copy for both `origin` and `hit` + aggregate publish `334` (`1260 B`); on
// the `322` (`limited != value`) base, `0x168b40`-style stepwise `plane.d` `321` (`1243 B, 349/349`), 1-case `switch
// (root->type)` `318` (`1243 B`, emits `mov ecx, [eax+0x18]`), 3-element loop `origin` + `plane_distance_to_point`
// `326` (`1249 B`), and `vector3f_rotate_into_axes` `341` (`1262 B, fr=0x4c`); on the exact-length `232` base
// (`0x182020`-style direct-data clamp + node parent/shape accessors + direct kind-24 `second->shape->data`, repro
// `232` at `1243/1243 B`): writing `plane.n` ahead of `plane.d` `231` (`1243 B`, `-7` under keep bar and match-only
// statement order), mirrored `16`-first direct-data clamp, `short material` at kind-24 top, and `shape_data()` inline
// method all tie `232` (`1243 B`), named `plane.d` retail-association step `233` (`1243 B`), `0x168b40`-style `x, y, z`
// locals (stepwise or single-expr `plane.d`) `304`/`304` (`1245 B`), and conditional `entity_node` guard `345`
// (`1250 B`). Body unchanged at 238.
// M3 lane GB r158 (20 untried compiled fast trials across 2 batches with all 12 matched peers 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every
// run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged). Single-exit exclusion lead:
// a single-exit `__forceinline` exclusion helper (`bool result = false; if (shape->data && batch_shape_pointer(shape))
// result = ((byte *)shape->data)[0x1e] != 0xff; return result;`) or its inline `bool excluded = false;` equivalent
// reproduces retail's exact `cmp byte ptr [eax + 0x1e], 0xff; setne al; test al, al; jne` tail (`311`/`328` on HEAD,
// `305`/`323` on the exact-length `232` base; `309` at `1243 B` with `switch (data >> 29)`; `306` at `+0x1a, 1243 B,
// fr=0x44` adding function-scope `short material`; `302` at `1243 B, fr=0x44` also adding `z, y, x` `origin`, `y, x, z`
// `hit` with aggregate publish, and `switch (root->type)`). Other trials on HEAD: local `lo = 1`/`hi = 16` bounds tie
// `238`; named `radius` local `248`; `real_point3d_set` `origin` with direct plane reads `251` (`1260 B`); direct
// `k, j, i` published normal `299` (`1243 B`); direct `z, y, x` union `point3f` `origin` (plain or `__m128 const *`
// read) + `plane_distance_to_point` `311`/`311` (`1247 B, fr=0x40`); `z, y, x` `origin` + `y, x, z` `hit` + aggregate
// publish (plain or `__m128 const *`) `346`/`346` (`1247 B, fr=0x40`). On `232`: `real_point3d_set` `origin` `243`
// (`1255 B`); `radius` local + `k, j, i` normal `275` (`1243 B`); direct `z, y, x` union `origin` (plain or `__m128
// const *`) + `plane_distance_to_point` `304`/`304` (`1243 B, fr=0x40`); `excl` + `z, y, x` `origin` + `y, x, z` `hit`
// `345` (`1249 B`). Body unchanged at 238.
// M3 lane GC r96 (23 untried compiled fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; body unchanged). On the exact-length 232 base (0x182020-style direct-data
// clamp + node parent/shape accessors + direct kind-24 second->shape->data, repro 232 at 1243/1243 B, -6 under bar):
// dot3f plane-side tests, typed BSP/instance/mesh/face structs, typed transform position, 0 > key if/else clamp,
// nested tail if (valid), and get_shape() on first->shape all tie 232 (1243 B); 1 > data / 16 < data ternary and
// if/else clamps tie 232 (1244 B); plane.n written ahead of scale*d + dot3f 233 (1243 B); direct k, j, i normal
// stores 270 (1243 B); chaining bsp3d_get_plane's return pointer in the world arm 289 (1243 B, +0x1e, fr=0x44);
// direct y, x, z hit copy with aggregate publish 301 (1244 B); single-exit exclusion helper 305 (1245 B); component
// kind-24 normal stores 307 (1243 B); exclusion shape local 317 (1243 B); preset direct-data clamp 323 (1243 B, with
// single-exit exclusion helper 320 at 1243 B emitting mov ecx, 1 / cmp / mov ecx, 16 / cmp / mov ecx, eax and
// setne/test at both sites); vector3f normal local 324 (1260 B). Combined single-exit exclusion + preset clamp +
// kind-24 shape local + switch (data >> 29) 337 (1243 B; with direct-data preset clamp and switch (root->type) 323 at
// 1243 B; with function-scope material, switch (root->type), y, x, z hit and aggregate publish: scalar z, y, x origin
// 328 at 1258 B, point3f z, y, x origin 326 at 1258 B, non-union z, y, x origin + i, k, j normal 346 at 1222 B).
// Body unchanged at 238.
// M3 lane GD r99 (24 valid untried compiled fast trials + 1 repro across 2 batches checking all 12 matched peers
// 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and
// 0x1ee410 MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; repro of clean exact-
// length 232 base 232 at 1243/1243 B, -6 under bar; body unchanged): on HEAD (3), renaming `origin` ahead of `hit` and
// `dot3f_kij` plane-side tests in both kind-24 arms tie 238 (`1247 B`), and `s_dwords3` publish copy for `hit` scores
// 340 (`1227 B`). On the clean 232 base (21): renaming `origin` ahead of `hit` (alone, with `hit` renamed after, with
// `plane` renamed too, or with `second` renamed), declaring `hit` before `origin`, uninitialized `origin`/`hit`
// declarations, top-of-function `hit`/`origin`/`plane` declarations, typed transform struct replacing `+0x50`, using
// `get_shape()` on `first`, `s_dwords3` `origin` copy, `dot3f_kij` plane-side tests, and `basis_dot_xzy` plane-side
// tests all tie 232 (`1243 B`, `fr=0x40`, keeping `origin` below `hit`); `dot3f_kij` `plane.d` 234 (`1243 B`); `switch
// (root->type)` 297 (`1243 B`); three scalar `z, y, x` `origin` locals 302 (`1243 B`, `fr=0x40`, moves `second` to
// retail's `[esp+0x20]` slot); non-union `z, y, x` `origin` 304 (`1243 B`); single-exit exclusion helper 305 (`1245 B`);
// kind-24 shape local 321 (`1246 B`); aggregate or `s_dwords3` `hit` publish 340 (`1226 B`); `hit`-before-`origin`
// declaration + `z, y, x` `origin` + `y, x, z` `hit` + aggregate publish 347 (`1243 B`). Body unchanged at 238.
// M3 lane 16 r274 (fast screens with 0x182020, 0x1821d0, 0x182800, 0x1829b0, 0x182b90 and 0x183670, MATCH each run;
// control 238 at 1247/1243 B, +0x2): the record's flag as a shifted bit test `(record[4] >> 5) & 1` 238 (same code); the
// surface masked before its shift `(data & 0x1fff0000) >> 16` 238 (same code); the entry as `(word)data` 304 (1243 B,
// retail's length); the key adjust's shape-pointer test ahead of the kind test 242 (1248 B); the masked surface with the
// word entry 304 (1243 B). Body unchanged at 238.
// M3 lane 15 r232 (fast screens with 0x1829b0, 0x1821d0, 0x182800 and 0x183670, all MATCH; control 238 at 1247/1243 B,
// +0x2): the origin point set member by member z, y, x through a `point3f const *position` local, the hit kept as an
// aggregate copy, 311 (1247 B); that plus the hit set y, x, z and published by aggregate assignment 346 (1247 B); both set
// x, y, z with the aggregate publish 349 (1248 B); the root's two tests as two returns 238 (same code, re-measured); the
// final block's two tests nested 238 (same code); the transform pointer declared beside the instance, ahead of the plane
// call, 238 (same code). Body unchanged.
// M3 lane 16 r277 (reduced-image screens with 0x182020, 0x1821d0, 0x182800, 0x1829b0, 0x182b90, 0x183670, 0x181db0,
// 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410, all MATCH each run; control 238 at 1247/1243 B, +0x2): the
// instance arm's plane index held as a long 238 (same code); the instance table named ahead of the instance 238 (same
// code); the material index read through a pointer local 238 (same code); `valid` as a long 249 (1253 B); the instance
// matrix as a pointer to const 238 (same code). Body unchanged.
// M3 lane GA r166 (11 untried compiled fast trials with all 12 matched peers 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every run, 0 caveats;
// control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (5): a file-local reference-taking `hkVector4`
// `z, y, x` helper for `origin` 250 (`1259 B, fr=0x40`; for both `origin` and `hit` with aggregate publish 333 at
// `1259 B`); aggregate `results[key].normal = contact->normal` 271 (`1243 B`); `origin.z/y/x` struct writes with
// `origin.n[2..0]` reads and mixed `origin.n[0]` + `.y`/`.z` writes both 311 (`1247 B, fr=0x40, mk=81`, keeping
// `origin` contiguous). On the clean exact-length 232 base (`0x182020`-style direct-data clamp + node parent/shape
// accessors + direct kind-24 `second->shape->data`, repro 232 at `1243/1243 B`, -6 under bar; 6): typed world-BSP
// record structs tie 232 (`1243 B`); inline node/shape accessors for key, transform, type, entity, radius and data
// 242 (`1243 B`); aggregate `results[key].normal = contact->normal` 273 (`1243 B`); `origin.z/y/x` writes with
// `origin.n[2..0]` reads and mixed `origin.n[0]` + `.y`/`.z` writes both 304 (`1243 B, fr=0x40, mk=73`, matching
// retail's `z, y, x` load schedule while keeping `origin` contiguous). Body unchanged at 238.
// M3 lane GB r171 (23 untried compiled fast trials + 1 repro across 2 batches checking all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (7):
// `plane.n.*`-first instance normal products, anonymous `plane.i/j/k` union fields, and `(data << 3) - 8` key offset
// all tie 238 (`1247 B`, same code); direct `results[key].position` member stores (in `x,y,z` or `z,y,x` order,
// dropping `real_point3d_set`) 289 (`1245 B`); direct `results[key].normal.i/j/k` member stores 299 (`1243 B`); both
// together 314 (`1243 B`). On the clean exact-length 232 base (`0x182020`-style direct-data clamp + node parent/shape
// accessors + direct kind-24 `second->shape->data`, repro 232 at `1243/1243 B`, -6 under bar; 16): `plane.n.*`-first
// products, anonymous `plane.i/j/k` fields, and two early tail returns tie 232 (`1243 B`, same code); `for`-loop root
// walk and node type/entity accessors tie 232 (`1243 B`); `component == component_index` 233 (`1243 B`); inline array-
// member `n[2..0]` or reference `z,y,x` `origin` helpers with `plane_distance_to_point` 242 (`1254 B, fr=0x40`);
// inline `n[0..2]` or reference-returning `x,y,z` `origin` helpers with direct reads 243 (`1255 B, fr=0x40`, all still
// keeping `origin` contiguous); direct `position.x/y/z` stores (alone or with `plane.n.*`-first and `(data << 3) - 8`)
// 267 (`1244 B`); direct `normal.i/j/k` stores 270 (`1243 B`); `distance >= results[key].fraction` 305 (`1243 B`); both
// direct publish stores 315 (`1243 B`); paired `n[2..0]` `origin` and `n[1],n[0],n[2]` `hit` helpers with aggregate
// publish 328 (`1256 B, fr=0x40`). Body unchanged at 238.
// M3 lane 15 r241 (reduced-image screens with 0x182020, 0x1821d0, 0x182800, 0x1829b0, 0x182b90 and 0x183670 MATCH;
// control 238 at 1247/1243 B, +0x2). Frame reading: retail's 0x44 holds hit at +0x1c, origin.x alone at +0x28 with
// +0x2c..+0x33 never touched, origin.y and origin.z in four-byte cells (+0x4, shared with `first` and the material, and
// +0x8, shared with friction), `second` at +0x14 (shared with restitution) and distance at +0x18. Forms: origin and hit
// declared const 238 (same code); `index` and `other_index` as two declarations 238 (same code); `valid` declared at the
// top 263 (1246 B); the material declared at the top 230 (1247 B, first +0x1a: the frame becomes 0x44, but the material
// takes a cell of its own at +0x4 and `first` moves to +0x8; a declaration move, match-only, a lead); on that, hit
// declared ahead of origin 229 (origin stays below hit), origin's x through `n[0]` with y and z as members read from a
// const pointer 312, origin renamed to sort ahead of hit 230 (same code: slot order here does not follow names);
// friction and restitution declared ahead of the entity lookup 238 (same code). Body unchanged.
// M3 lane 1 r265 (fast screens with 0x1829b0, 0x1821d0, 0x182800, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300,
// 0x1cf280, 0x1cf300 and 0x1ee410, all MATCH each run; control 238). On main: the root's entity through the file's
// existing query_node_entity on the second node (one walk and the type test in the helper) 362 (1225 B). On lane 15
// r241's material-at-the-top lead (rebuilt at 230, +0x1a): friction and restitution declared beside it 230; the plane
// declared beside it 230 (both the same code); distance, then hit, then origin 306 (1245 B); `second` read ahead of
// `first` (retail's load order at entry) 236 (+0xb). Body unchanged.
// M3 lane GA r175 (12 compiled untried fast trials with all 12 matched peers 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every run, 0 caveats on
// 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (3): whole `c_type_47f957` aggregate
// assignment from `function_1ee410`, `vector3f_assign(&plane.n, ...)` in the record arm, and a 2-site plane-side
// publish helper all tie 238 (1247 B, fr=0x40, same code). On the clean `232` base (0x182020-style direct-data clamp
// + node `get_parent`/`get_shape` + direct kind-24 `second->get_shape()->data`, 1244/1243 B, -6 under bar): whole
// material assignment, `vector3f_assign(&plane.n, ...)`, `(data - 1) << 3` key adjustment, `TEST_FIELD_BIT` +
// `plane_distance_to_point` in the record arm, the 2-site plane-side publish helper, and `memcpy` for `origin` all
// tie 232 (1244 B, fr=0x40); binding a `s_query_batch_result &` in the record arm on `232` 329 (1213 B, +0x1e,
// fr=0x44); moving the pointer-check clamp into a non-forced member method 378 (1211 B, stays a call). Body unchanged
// at 238.
// M3 lane GA r182 (19 untried compiled fast trials across 2 batches with all 12 matched peers 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every
// run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40, al=107, mk=92): 224 (-14, exact 1243/1243 B,
// +0x2, fr=0x40, al=107, mk=90, plain confirmed) needs a match-only part, so the body stays at 238. The 224 form
// combines matched 0x182020's direct-data `if/else` clamp in `batch_shape_pointer` (a real form: 233 at 1245 B alone,
// emitting retail's `mov ecx, 0x10; cmp`, under the keep bar) with direct `second->shape->data` reads in the kind-24
// arm in place of the `data` copy (match-only: 236 at 1245 B alone). Try the 224 form again with any change that
// could reach a byte match. Other trials on 224: `0x182020`-style
// key clamp, a file-local `0x182b90`-style material-index helper, split root checks + local world pointer, unsigned
// `entry`/`surface` + `long plane_index`, and `plane_distance_to_point` in both arms all tie 224 (`1243 B`); `dot3f`
// for `plane.d` 226 (`1243 B`); `second` read before `first` 231 (`1243 B`); `0x1829b0`-style `bool include` around
// the exclusion check 234 (`1243 B`); `for`-loop root walk + `root->type == 1/2` 295 (`1243 B`); chaining
// `bsp3d_get_plane`'s return pointer in both arms 311 (`1229 B, fr=0x44, +0x1e`) / instance arm only 318 (`1228 B`);
// `0x182020` clamp with a `value` local + direct kind-24 323 (`1243 B`); dropping `second` local 358 (`1220 B`). On
// HEAD: identity `* 1.0f` z,y,x origin helper 250 (`1259 B, fr=0x40`), plain inline z,y,x converters for origin/hit/
// normal keeping `real_point3d_set` publish 338 (`1264 B`), template if/if/return pin 344 (`1258 B`).
// M3 lane GA r187 (22 untried compiled fast trials + 1 repro across 2 batches with all 12 matched peers 0x1829b0,
// 0x1821d0, 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410
// MATCH every run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD (8),
// positive outer `if (root->type == 1 && root->entity)`, a file-local root-entity helper, and a file-local static
// 3-out-param key decoder all tie 238 (`1247 B`); a non-union 3-float `origin` with a file-local pointer writer
// (alone or also with a pointer plane-distance helper) and a `real origin[3]` array with a pointer writer all score
// 250 (`1259 B, fr=0x40`, matching `movss [eax+0x58]` ahead of `add eax, 0x50` while keeping `origin` contiguous);
// direct `real origin[3]` 309 (`1245 B`); non-union 3-float `origin` with direct z,y,x writes and a pointer
// plane-distance reader 311 (`1247 B`); a file-local static z,y,x point converter on both `origin` and `hit` with
// aggregate publish 333 (`1259 B`); non-aligned 4-float contact and transform views with z,y,x `origin`, y,x,z `hit`,
// and aggregate publish 349 (`1245 B`, all keep `fr=0x40`). On the held `224` base (repro 224 at `1243/1243 B`, 14):
// nested exclusion `if` with scoped byte pointer, `max_key` local, typed world-surface record with `world` local, and
// split `root->type != 1` / `!root->entity` checks all tie 224 (`1243 B`); `plane.d` `+=` x-term association 225
// (`1243 B`); signed `long` shape data field and nested `parent`/`parent_shape` (alone or with nested exclusion) 232
// (`1243-1244 B`); file-local inline 3-out-param key decoder 233 (`1245 B`, `if`) / 322 (`1225 B`, `case 1/5` switch
// with unreachable default, matching direct switch 322); file-local single-exit exclusion helper 307 (`1246 B`).
// M3 lane GA r193 (34 untried compiled fast trials across 3 batches with all 12 matched peers 0x1829b0, 0x1821d0,
// 0x182800, 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every
// run, 0 caveats on 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on HEAD, a 2-use
// `parent_shape` local in the `first->next` check scores 237 (`1246 B`, NOT kept: -1 under bar), and 232 (`1244 B`,
// -6 under bar; `232` at `1243 B` also with direct `second->shape->data`) paired with `0x182020`-style `if/else`
// `batch_shape_pointer`; `switch (data >> 29)` (`case 1` / `default`) scores 238 (`1243/1243 B`; `237` with
// `0x182020` clamp, `238` + `parent_shape`); `bool excluded` ties 238 (`1247 B`); 4-statement `z*k + y*j + scale*d +
// x*i` `plane.d` order scores 239 (`1247 B`, `239` combined on `0x182020` clamp + `parent_shape` + `switch`); preset-1
// `batch_shape_pointer` (`limited = 1; if (limited <= ...) { limited = 16; ... }`) recovers `mov ecx, 1` and `mov
// ecx, 0x10` at both sites at `1243/1243 B` (`321`, `321` with `parent_shape`, `322` with direct `second->shape->data`,
// `321` with `material` before kind-24 `if`); a 2-use kind-24 `shape` local scores 327 (`1249 B`, moving `second` to
// `esi`; `320..325` combined with `0x182020` clamp, `switch`, `parent_shape`, `plane.d`, `c_type_47f957` `material`,
// or `0x182020`-style `key` clamp); aggregate `results[key].position = hit` scores 340 (`1227 B`; `348..363` combined
// with `shape` local and `real_point3d_set` `origin`/`hit`). Match-only `short material` declared ahead of the kind-24
// `if` or at top on `0x182020` clamp + `parent_shape` + `switch` reaches 230 (`1243/1243 B, +0x1a, fr=0x44`, NOT kept:
// declaration move puts `material` ahead of `first`). Body unchanged at 238.
// M3 lane F r664. After saves, retail shares origin.y/z at +14/+18 with the material and friction outputs.
// The second node, then the shape or restitution, use +24. Our node at +18 stays a node and origin occupies
// +28..+30. One coordinate loop for both points as in 0x182800 with a motion record 373, with four-lane
// contact fields or both element operators 373 each, whole hit store 360. Transformed normal via up scale
// then two vector3f_add_scaled calls 239, consuming the scale return 238. Three scaled axes then vector3f_add
// 328, feeding the scales into the adds 241, separate completed normal 332. Two-component dots on j/k with
// i last in both tests 238, projected normal pairs 238, origin pair and scalar x 310, translation pair alone
// or shared with the side test 239 each. Shared convex, radius part and contact side records each 238.
// Shared placement via point setter 318, paired loop 373. Full contact_2ee8b0 with both setters and aggregate
// hit 360, copy_vector 361, both point prefixes and setter at output 238, hit or origin setter alone with
// aggregate output 309/345. Typed material record 238, separate sphere and sphere set types 238, kind-24
// radius base through lookup 327 (EBX shape saved at +20, second in ESI). The 0x182020 bounds with shared
// sides, typed material or distinct shape types each 233 (1245 bytes, frame 0x40, one data load, NOT kept,
// five under 238). Full contact with origin vector and dot3f in both arms via components 308, vector3f_assign
// 318, whole vector 238. Both outputs by aggregate with component inputs 342, adding kind-24 base 357.
// M3 lane GA r195 (13 untried compiled fast trials with all 12 matched peers 0x1829b0, 0x1821d0, 0x182800, 0x183670,
// 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every run, 0 caveats on
// 0x1822f0; control 238 at 1247/1243 B, +0x2, fr=0x40; body unchanged): on clean HEAD (7 trials), 3-statement
// `0x168b40`-style `plane.d` (`z*k + y*j`, then `+= scale*d`, `+= x*i`) scores 239 (`1247 B`); `real_point3d_set` on
// `origin` and `hit` + aggregate `results[key].position = hit` keeping direct `origin.x/y/z` (origin first or hit
// first) scores 334 (`1260 B, fr=0x40`); file-local `z,y,x` or `x,y,z` point-copy helper on `origin` and `hit` +
// aggregate publish keeping direct `origin.x/y/z` scores 333/334 (`1259/1260 B, fr=0x40`); direct `x,y,z` or `z,y,x`
// `origin` and `hit` writes + aggregate publish keeping direct `origin.x/y/z` scores 349/348 (`1248/1247 B, fr=0x40`).
// On the clean `232` base (`0x182020`-style `if/else` `batch_shape_pointer` + 2-use `parent_shape`; 6 trials): typed
// BSP/instance/definition/surface structs tie 232 (`1244 B`, NOT kept: -6 under bar); 3-statement `plane.d` scores
// 233 (`1244 B`); `real_point3d_set` on `origin` alone 245 (`1257 B`); `word` `entry`/`surface` 297 (`1243/1243 B`);
// `s_query_batch_result *result = &results[key]` in the publish block 399 (`1189 B`) or across the body 442 (`1145 B`).
// Body unchanged at 238.
// M3 lane GA r201 (109 compiled trials across 8 batches with all 12 matched peers 0x1829b0, 0x1821d0, 0x182800,
// 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every run, 0
// caveats on 0x1822f0; main 238 at 1247/1243 B, +0x2, fr=0x40, al=192; rewrite best 224 at 1249/1243 B, +0x1e,
// fr=0x44, al=164, and 224 at 1243/1243 B, +0x2, fr=0x40, al=191; body unchanged). Two findings: (1) Single-view
// record types for the +8 word: a one-field dword wrapper with inline decode methods, a typed material pointer (as
// in 0x182b90), a void pointer, and an inline data getter all tie 233 (`1245 B`) when snapshotted once and all emit
// the same 224 (`1243 B`) bytes as repeated field reads when read at each kind-24 use (NOT kept: same direct-read
// register shift as r182's rejected 224); pure non-overlapping bitfields score 337 (`1268 B`, OR-tested) or 233
// (`1243 B`, split words reloading +0xa); `if/else-if/else` clamp chains in `batch_shape_pointer` tie 236 (`1245 B`)
// on direct reads (same code as ternary). (2) Frame 0x44 and split-`origin` recovery: rewriting from retail with
// `0x182020`'s clamp, `real_point3d_set(&origin, ...)` from a typed motion transform (`hkTransform::m_translation` at
// +0x50), `plane_distance_to_point`, `switch (data >> 29)` (`case 5:` / `case 1:` / unreachable `default:`), and a
// block-scoped `short material` (or a file-local material-index helper as in 0x182b90) recovers retail's exact `0x44`
// frame, exact prologue through `+0x1d` (`first` at `+0x10`, `ebx=second`, `edi=second->next`), retail's split
// `origin` (`origin.z`/`origin.y` spilled to `+0x14/+0x18`, `origin.x` at `+0x38` with `+0x3c/+0x40` untouched), and
// retail's 20-instruction kind-24 decode (`225` at `1249 B, +0x1e, al=166` with zero new helpers; `224` at `1249 B,
// +0x1e, al=164` writing `plane.n` ahead of `plane.d`; `305` at exact `1243 B, +0x1e, fr=0x44, al=159` with a
// file-local in-place plane transformer, matching retail's exact `origin.z=+0x18, origin.y=+0x14, origin.x=+0x38`
// slots). NOT kept: requires the unreachable default (`316` at `fr=0x40` without it, `238` at `fr=0x40` with
// `default:` / `case 1:`) and grows to `1249 B` against retail's `1243 B`. Cause of first differing row on the 224
// rewrite (`+0x1e`): `second`/`restitution` takes `+0x1c` (`+0x18` before `push esi`) ahead of `index`/`other_index`
// (`+0x20/+0x24`) where retail places `index`/`other_index` at `+0x1c/+0x20` and `second`/`shape`/`restitution` at
// `+0x24` (renaming or reordering locals keeps `225`); remaining diffs are the memory root-type compare, the dead
// walk's alignment pad, the 1..16 classifier's three data loads, and `hit` via `real_point3d_set` + aggregate publish
// (`304..347`, moving `contact` into `esi`). Body unchanged at 238.
// M3 lane 13 r261 (fast screens with 0x1829b0, 0x1821d0, 0x182800, 0x183670, 0x182020 and 0x182b90, all MATCH each
// run; control 238 at 1247/1243 B). Origin and hit through a file-local writer taking a pointer to the first
// component, the hit published by assignment 334 (1260 B); the same with the point's array member passed 334; that
// writer calling real_point3d_set 334; that writer with three named components 334; the pointer writer on both with
// the hit still published through real_point3d_set 347 (1273 B); the pointer writer on origin alone 251 (1260 B). A
// converter defined in 0x182020's file (it calls real_point3d_set) on origin alone 251, on origin and hit with the
// hit published by assignment 334; that converter storing the members itself 251 / 334; a by-value setter defined
// there 251 / 334. Origin through a helper that loads and stores each component with the scalar SSE intrinsics
// through a float result 382 (1271 B, aligned frame), storing straight into the members 383 (1272 B); origin from a
// four-float record passed by value to the converter 312 (1254 B, frame 0x44); origin returned by value from a
// converter 355 (1284 B); the converter's stores under a null test of its output 251, with three named components
// read ahead of that test 251; the converter's setter call under a null test of its input 313 (1261 B). Diagnostics,
// reverted at once: y and z read into scalars ahead of origin.x and stored into origin, the later reads through
// origin 312 (1248 B: the scalars fold away and one 12-byte home is left); the same with the plane tests reading the
// two scalars 310 (1247 B, frame 0x48: z and y in four-byte cells and x alone in the 12-byte home, as retail has
// them); that with the hit through real_point3d_set and published by assignment 346 (1247 B); one arm reading the
// scalars and the other origin 310 either way (both arms then read the cells); that with the other arm through
// plane_distance_to_point 310. Reading: retail's layout (origin.y and origin.z in four-byte cells, origin.x alone in
// a 12-byte home whose other eight bytes are never written) is what the compiler gives when the y and z values are
// temporaries that outlive their stores: it forwards them to the later origin.y / origin.z reads and drops both
// stores, while x, copied straight from memory, stays in the home. Every converter or setter form above folds its
// temporaries first (each is used once), so the home stays whole; no form with a real second use was found. NOT kept
// (every form is above 238). Body unchanged at 238.
// F671. Main 238, rewrite best 224. First +0x2, frame 0x40 against 0x44. Origin stays
// together, retail shares y and z with first/material and friction. Common plane test
// and normal vector 386, scalar normal 409, branching on kind 397. Per-arm plane tests
// 328, one packed word 319, normal setter 346, whole inputs and both setters 238.
// Direct bounds and a 16/13/3 key copied, read in place or decoded before kind 311/313/224,
// signed metadata 313/224. NOT kept at 224, repeated views of one word for a register
// change need a match. One key including presence or one word in the condition 233 each,
// also on the original plane math, key alone 238. Keeping the shape for material 327,
// with scalar origin 330, also whole hit publish 366. Separate transformed normal with
// those inputs 337, keeping just the packed word 384. Second node still misses +0x20.
// M3 lane GA r201 (109 compiled trials across 8 batches with all 12 matched peers 0x1829b0, 0x1821d0, 0x182800,
// 0x183670, 0x182020, 0x182b90, 0x181db0, 0x183da0, 0x14a300, 0x1cf280, 0x1cf300 and 0x1ee410 MATCH every run, 0
// caveats on 0x1822f0; main 238 at 1247/1243 B, +0x2, fr=0x40, al=192; rewrite best 224 at 1249/1243 B, +0x1e,
// fr=0x44, al=164, and 224 at 1243/1243 B, +0x2, fr=0x40, al=191; body unchanged). Two findings: (1) Single-view
// record types for the +8 word: a one-field dword wrapper with inline decode methods, a typed material pointer (as
// in 0x182b90), a void pointer, and an inline data getter all tie 233 (`1245 B`) when snapshotted once and all emit
// the same 224 (`1243 B`) bytes as repeated field reads when read at each kind-24 use (NOT kept: same direct-read
// register shift as r182's rejected 224); pure non-overlapping bitfields score 337 (`1268 B`, OR-tested) or 233
// (`1243 B`, split words reloading +0xa); `if/else-if/else` clamp chains in `batch_shape_pointer` tie 236 (`1245 B`)
// on direct reads (same code as ternary). (2) Frame 0x44 and split-`origin` recovery: rewriting from retail with
// `0x182020`'s clamp, `real_point3d_set(&origin, ...)` from a typed motion transform (`hkTransform::m_translation` at
// +0x50), `plane_distance_to_point`, `switch (data >> 29)` (`case 5:` / `case 1:` / unreachable `default:`), and a
// block-scoped `short material` (or a file-local material-index helper as in 0x182b90) recovers retail's exact `0x44`
// frame, exact prologue through `+0x1d` (`first` at `+0x10`, `ebx=second`, `edi=second->next`), retail's split
// `origin` (`origin.z`/`origin.y` spilled to `+0x14/+0x18`, `origin.x` at `+0x38` with `+0x3c/+0x40` untouched), and
// retail's 20-instruction kind-24 decode (`225` at `1249 B, +0x1e, al=166` with zero new helpers; `224` at `1249 B,
// +0x1e, al=164` writing `plane.n` ahead of `plane.d`; `305` at exact `1243 B, +0x1e, fr=0x44, al=159` with a
// file-local in-place plane transformer, matching retail's exact `origin.z=+0x18, origin.y=+0x14, origin.x=+0x38`
// slots). NOT kept: requires the unreachable default (`316` at `fr=0x40` without it, `238` at `fr=0x40` with
// `default:` / `case 1:`) and grows to `1249 B` against retail's `1243 B`. Cause of first differing row on the 224
// rewrite (`+0x1e`): `second`/`restitution` takes `+0x1c` (`+0x18` before `push esi`) ahead of `index`/`other_index`
// (`+0x20/+0x24`) where retail places `index`/`other_index` at `+0x1c/+0x20` and `second`/`shape`/`restitution` at
// `+0x24` (renaming or reordering locals keeps `225`); remaining diffs are the memory root-type compare, the dead
// walk's alignment pad, the 1..16 classifier's three data loads, and `hit` via `real_point3d_set` + aggregate publish
// (`304..347`, moving `contact` into `esi`). Body unchanged at 238.
// M3 lane 13 r265 (one pinned function for the whole round, 117 compiled trials; main 238 at 1247/1243 B, +0x2,
// frame 0x40; rewrite best 320 at 1248 B with the property scan expanded and 362 at 1208 B with it called, both with
// retail's frame 0x44; nothing is below 238, body unchanged). The function was written once more from retail's
// listing, control flow first, with the body below unread until the rewrite compiled.
// (1) The rewrite and its first differing row. First form 378 (1202 B, +0x2, frame 0x48): early returns, a
// two-return exclusion helper, the origin and the hit point each through real_point3d_set, matrix_transform_plane
// and plane_distance_to_point in both arms, switch (data >> 29) with case 5, case 1 and an unreachable default, the
// component index through its out-of-line getter. Its first row differs because the frame is one cell too big: the
// kind-24 arm's material output (the short handed to 0x1ee410), declared in the arm, has its address taken and so
// is live for the whole arm and shares a cell with nothing. With that output living only around its call (a
// file-local inline getter holding the short, or a braced block around the call: same code) the frame is retail's
// 0x44 and every cell holds what retail's holds (valid 0x13; first and the output 0x14; friction 0x18; index 0x1c;
// other index 0x20; second, the kind-24 shape and restitution 0x24; distance 0x28; hit 0x2c; origin 0x38 with only
// x written; plane 0x44) except that origin.z lands at 0x14 and origin.y at 0x18, the other way round from retail:
// 362 at 1208 B, first +0xc. That row is the walk pointer taking ESI where retail has EDI: with the scan called
// nothing else wants ESI, while retail pushes ESI only after the early returns, for the expanded scan. With the
// scan expanded (havok_entity_property_get) and parent / parent shape locals 376 at 1274 B, first +0x3: `contact`
// takes ESI for the whole function, where retail reads it from its parameter cell at every use. With the hit as an
// aggregate copy published by components on top of that 320 at 1248 B, first +0x8: contact is out of registers but
// `second` sits in ESI and the walk in EBX (retail EBX and EDI). NOT kept: 320 and 362 are both above 238, and the
// output's own getter or braced block is a one-caller helper / a scope written to end a lifetime (match only).
// The same two output forms on the distance form without the type getter 369 each (1206 B, frame 0x44, +0xc).
// (2) How the frame is packed (read off the compiler's packing order for the body below and for the 362 form):
// locals are placed smallest first, then by reference count, ties to the one that reached the count first (a local
// enters the order at its first reference and only moves up on a later one); each joins the newest cell whose
// members' lifetimes it does not overlap, otherwise it opens a new cell; cells keep creation order, first cell
// lowest. An address-taken local is live for its whole enclosing scope, a helper-held or braced one only around
// its call. That is why the arm-wide material output costs a cell (frame 0x48) and the call-wide one does not.
// (3) The y/z pair: which of the two four-byte cells comes first follows which of origin.y / origin.z the surface
// arm's plane sum references first. Retail's surface arm sums (j*y + k*z) + i*x - d and its instance arm (k*z +
// j*y) + i*x - d. A written-out sum comes out in reverse source term order, so `i*x + k*z + j*y - d` in the surface
// arm gives retail's cells and retail's term order but turns each product's factors round: 351 (1220 B). The other
// forms on the 362 base: dot3f less d 363; `k*z + j*y + i*x - d` 352 and `j*y + k*z + i*x - d` 352 (1219 B);
// `i*x + (j*y + k*z) - d` 351; term orders x,z,y / z,x,y / y,x,z with the normal as first factor 351 each and with
// the origin as first factor 355 each. NOT kept (each is above 238).
// (4) The 1..16 clamp, two sites. No other function in the image has retail's bound-first rows (0x182b90,
// 0x1c32d0, 0x1d4880 and 0x1c5400 all have the value-first form with one load). A forced compile that leaves the
// tested data value out of a register turns the plain clamp into retail's exact rows (mov r,1; cmp r,x; jg; mov
// r,16; cmp r,x; jl; mov r,x; cmp r,x; je, with the value loaded again before the zero test's successor and before
// the 0x1e byte test), only with a stack cell as the value's home where retail reads the shape's field each time.
// So the bound-first rows and the three loads are one cause (the value is not in a register across the test and
// its home is the field itself), and the clamp's spelling is not the cause. No source form found for it; tried, all
// one load: the clamp as a template returning a const reference 400 (1296 B, also with __forceinline: the template
// instance is called, never expanded, in this build); const-reference parameters and a value return 366 / 363; a
// plain inline const-reference clamp as a conditional, as an if chain, and with __forceinline 339 each; the
// bound-first order written out in the helper 385 and in its own inline 385; MIN / MAX macros on a value local 378,
// in two statements 378, on the field at each use 359 (1220 B); inline max / min 372, the same on the field 372, as
// templates 363 (called); the data through an inline getter with a value clamp 378 (two spellings), with every
// helper plain inline 428 (1159 B, helpers called); an indexed test and a material pointer getter 395 (two
// spellings); those with __assume(lower <= upper) and __assume(lower <= value || value <= upper) 395 each (same
// code); on the 376 form, the value by const reference bound to the field with the bounds by reference or by value
// 376 / 376 / 375 / 375 / 376 and returning a reference 425 (1312 B); a by-value clamp with no data local 376; and,
// as diagnostics, a second root pointer or the root kept live across the test 394 / 421 / 392. NOT kept (each is
// above 238; the __assume and extra-live-value forms were diagnostics only).
// (5) `contact` in a register. Its weighted cost falls by 6 with each failed colouring pass (376 form: 18, 12, then
// 6, when it gets ESI; the body below: 14, 8, then split, with its six-reference piece at -2 and left on the
// stack). A forced-ranking search over costs on the 376 form: with contact's last-pass cost at 0 (one forced
// decision) the instruction distance falls 225 -> 86 and the score to 314, first +0x34, and all that is left is the
// two clamp sites, the y/z pair, the parent shape and key offset register pairs, where the scan-found block sits,
// two scheduling rows and one alignment pad. The search's best among the other single decisions tried was 347 (contact
// reloaded at its last use). So retail wants one more failed pass, or two fewer counted references, for contact.
// (6) Other forms. Root type: a by-value inline getter gives retail's unfolded `mov ecx,[eax+0x18]; cmp ecx,1` 365
// (1208 B; __forceinline or static inline the same), a const-reference getter 372, a switch 368, an entity getter
// with a switch 368, with an if 372, as a conditional 372, a const-reference equality helper 372, two locals 367.
// Distance: radius and contact distance named after both point conversions, radius first, summed distance + radius,
// gives retail's block 0x18243c-0x1824ab row for row but for stack offsets 372 (1206 B); the eight other placements
// 372; radius named early 372 / 372; read in place 378 (three spellings). On the scan-expanded first form 367: hit
// as an aggregate copy 362, the kind-24 shape read at each use 320 (1243 B), no sphere local 372, the root entity as
// a conditional 367. Scan expanded on the distance form 369, with the type getter 379, with parent locals too 378.
// Origin on the 362 base: a point copy helper by pointer, by real pointer or by reference 362 (same code), with
// member assignments 365 (frame 0x40, no split); z, y, x named first 362, x, y, z named first 364 (frame 0x3c);
// three member assignments 365 (frame 0x40); a real pointer indexed 362; three direct reads 364; the vector's
// component operator 362 (origin, both points) and an inline row reader 362. Scan expanded on the 362 base 377;
// parent locals alone 364; on the 376 form: hit as an aggregate copy 374, origin as one 380, both 371; component
// publish alone 393 (frame 0x4c), with the origin copy 393, with both copies 323 (1244 B, frame 0x40).
// Pieces of the rewrite moved onto the body below: origin through real_point3d_set 251 (1260 B); hit through it with
// an aggregate publish 309; both 334; both with the sphere / radius / separation locals 334; the exclusion through
// the two-return helper 311; hit through real_point3d_set alone 322; the aggregate publish alone 340. NOT kept
// (each is above 238). Body unchanged at 238.
// @retail 0x1822f0
void c_query_batch_collector::collect(s_batch_contact const *contact)
{
	s_batch_contact_node *first = contact->first;
	s_batch_contact_node *second = contact->second;
	s_batch_contact_node *root = batch_contact_root(second);
	if (root->type != 1 || !root->entity) return;
	long component = havok_entity_property_get(root->entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	batch_contact_root(second);
	if (component != NONE && second->shape->shape_kind() != 24 && second->shape->data &&
		batch_shape_pointer(second->shape) && ((byte *)second->shape->data)[0x1e] != 0xff) return;
	if (first->shape->shape_kind() != 4) return;
	if (component_index != NONE && component_index == component) return;
	long key = first->key;
	if (first->next && first->next->shape && first->next->shape->shape_kind() == 9 && !batch_shape_pointer(second->shape))
		key += first->next->shape->data * 8 - 8;
	long limited = key < 0 ? 0 : (key > count - 1 ? count - 1 : key);
	if (limited != key) return;
	point3f origin = *(point3f *)(first->transform + 0x50);
	point3f hit = contact->position;
	real distance = contact->distance + first->shape->radius;
	if (!(results[key].fraction > distance)) return;
	bool valid = true;
	long index = NONE, other_index = NONE;
	if (second->shape->shape_kind() == 24)
	{
		dword data = second->shape->data;
		if (data)
		{
			long entry = data & 0xffff;
			long surface = (data >> 16) & 0x1fff;
			plane3f plane;
			if ((data >> 29) != 1)
			{
				byte *bsp = (byte *)g_4e0348;
				byte *instance = *(byte **)(bsp + 0x144) + entry * 0x58;
				byte *definition = *(byte **)(bsp + 0x13c) + *(short *)(instance + 0x34) * 0xc8;
				short plane_index = *(short *)(*(byte **)(definition + 0x9c) + surface * 8);
				bsp3d_get_plane((s_bsp3d *)(definition + 0x70), plane_index, &plane);
				transform4x3f *matrix = (transform4x3f *)instance;
				/* VC sums these three products last term first: written forward, left, up it adds (up + left) + forward,
				   retail's order (0x182556-0x1825b4) */
				real normal_i = matrix->forward.i * plane.n.i + matrix->left.i * plane.n.j + matrix->up.i * plane.n.k;
				real normal_j = matrix->forward.j * plane.n.i + matrix->left.j * plane.n.j + matrix->up.j * plane.n.k;
				real normal_k = matrix->forward.k * plane.n.i + matrix->left.k * plane.n.j + matrix->up.k * plane.n.k;
				plane.d = matrix->position.z * normal_k + matrix->position.y * normal_j + matrix->scale * plane.d + matrix->position.x * normal_i;
				plane.n.i = normal_i;
				plane.n.j = normal_j;
				plane.n.k = normal_k;
				if (plane.n.k * origin.z + plane.n.j * origin.y + plane.n.i * origin.x - plane.d > 0.0f)
					results[key].normal = plane.n;
				else
					valid = false;
			}
			else
			{
				byte *record = *(byte **)((byte *)g_4e0340 + 0x2c) + entry * 8;
				bsp3d_get_plane((s_bsp3d *)g_4e0340, *(short *)record, &plane);
				if (record[4] & 0x20)
					results[key].flag2c = function_181db0(*(short *)(record + 6), &results[key].surface_vector);
				if (plane.n.j * origin.y + plane.n.k * origin.z + plane.n.i * origin.x - plane.d > 0.0f)
					results[key].normal = plane.n;
				else
					valid = false;
			}
		}
		short material;
		results[key].material.m_index = *function_1ee410((s_lookup_source *)second->shape, &material);
	}
	else
	{
		hkEntity *entity = query_node_entity((s_node *)second);
		real friction, restitution;
		function_182b90((c_material_shape *)second->shape, entity, &friction, &restitution, &results[key].material.m_index);
		if (entity)
		{
			index = havok_entity_component_index_get(entity);
			other_index = havok_entity_property_2002_get(entity);
		}
	}
	if (valid && contact->normal.k > scale)
	{
		results[key].found = true;
		real_point3d_set(&results[key].position, hit.x, hit.y, hit.z);
		vector3f_assign(&results[key].normal, contact->normal.i, contact->normal.j, contact->normal.k);
		results[key].fraction = distance;
		results[key].index = index;
		results[key].other_index = other_index;
	}
}

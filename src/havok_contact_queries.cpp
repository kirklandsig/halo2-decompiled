// @flags /O2 /arch:SSE /Gr
// Vehicle suspension and ground forces use ray and sphere queries to find nearby surfaces.
// Distance queries compare the bodies of two components to find their closest points.

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "havok_components.h"
#include "havok_contact_queries.h"
#include "matrix_transform.h"
#include "contact_shape.h"
#include "dot_product_jki.h"
#include <float.h>
#include <xmmintrin.h>

/* The collector base releases eight bytes. The array collector separately releases
   its 48-byte contact entries unless the capacity's high bit marks borrowed storage. */
struct s_batch_contact;

class c_query_collector
{
public:
	virtual ~c_query_collector() {}
	virtual void collect(s_batch_contact const *) = 0;
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, 8, 0x1a);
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
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * 0x30, 0x12);
	}
};

struct s_havok_found_contact;
class c_havok_contact_array_writer
{
public:
	void havok_contact_array_append(s_havok_found_contact const *source);
};

class c_query_array_collector : public c_query_collector
{
public:
	virtual ~c_query_array_collector();
	/* Slot 1 of the table at 0x453b90 appends to the array at offset 0x10.
	   Explosion damage uses the closest point from these contacts to calculate falloff. */
	virtual void collect(s_batch_contact const *contact)
	{
		((c_havok_contact_array_writer *)this)->havok_contact_array_append((s_havok_found_contact const *)contact);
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

/* Only a rigid body at the root of the hit chain supplies an entity. */
static __forceinline hkEntity *query_node_entity(s_node *node)
{
	s_query_node *last = (s_query_node *)node->get_last();
	if (last->type == 1)
		return last->entity;
	return 0;
}

// Keeps the nearest hit facing the ray, skipping the excluded component and the far endpoint.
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

extern short g_havok_default_material_index;

// Finds the nearest ground contact for each vehicle sphere. The upward component of the
// contact normal must exceed the slope threshold in scale.
// @retail 0x1821d0
void __stdcall havok_component_query_ground_contacts(long component_index, real scale,
	s_query_batch_result *results, long count)
{
	s_query_component *component = &((s_query_component *)g_havok_components->data)[component_index & 0xffff];
	c_query_shape *shape = TEST_FIELD_BIT(component->flags.has_shape) ? component->shape : NULL;
	for (long i = 0; i < count; i++)
	{
		results[i].found = false;
		results[i].fraction = FLT_MAX;
		results[i].index = NONE;
		results[i].other_index = NONE;
		// The pointer read reloads the default material on each pass to match the original's code.
		results[i].material.m_index = *(short const *)&g_havok_default_material_index;
		results[i].has_surface_velocity = false;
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
	bool havok_bounded_ray_find_nearest(struct s_vehicle_ray *ray_data, long excluded_component);
	byte unknown00[0x60];
	__m128 lower;
	__m128 upper;
};

static inline real query_coordinate_pin(real value, real lower, real upper)
{
	return lower > value ? lower : (value > upper ? upper : value);
}

struct s_vehicle_ray;

__forceinline real havok_clamp_ray_coordinate(real coordinate, real const *lower, real const *upper)
{
    return *lower > coordinate ? *lower : (coordinate > *upper ? *upper : coordinate);
}

/* Clamps both endpoints to the world bounds. The hit fraction measures progress along the clamped
   segment, but the normal must face against the original direction.
   This is a world member function to match the original's code. */
// @retail 0x182800
bool c_bounded_query_world::havok_bounded_ray_find_nearest(s_vehicle_ray *ray_data, long excluded_component)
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
		ray.from.m128_f32[i] = havok_clamp_ray_coordinate(origin.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
		ray.to.m128_f32[i] = havok_clamp_ray_coordinate(end.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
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
	struct { dword field_4_0 : 5; dword is_in_world : 1; } flags;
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

/* The collector and its eight inline contacts share one record to match the original's code. */
struct s_distance_query_collector
{
	c_query_array_collector collector;
	s_distance_query_contact contacts[8];
};

class hkWorld;
extern hkWorld *g_physics_simulation_world;
void voice_fpu_enter();

__forceinline void havok_get_opposite_contact_point(point3f *opposite_point, point3f const *contact_point, __m128 const *contact_normal, real distance)
{
    vector3f normal;
    normal.i = contact_normal->m128_f32[0];
    normal.j = contact_normal->m128_f32[1];
    normal.k = contact_normal->m128_f32[2];
    opposite_point->x = normal.i * distance + contact_point->x;
    opposite_point->y = normal.j * distance + contact_point->y;
    opposite_point->z = normal.k * distance + contact_point->z;
}

/* Tests every pair of bodies and keeps the smallest signed separation. The contact point
   lies on body B, so moving along the normal by that separation gives the point on A. */
// @retail 0x183670
bool __stdcall havok_components_find_closest_points(long component_a, long component_b, point3f *a, point3f *b, real *distance)
{
	bool result = false;
	if (component_a != NONE && component_b != NONE)
	{
		s_distance_query_component *first = &((s_distance_query_component *)g_havok_components->data)[component_a & 0xffff];
		s_distance_query_component *second = &((s_distance_query_component *)g_havok_components->data)[component_b & 0xffff];
		if (TEST_FIELD_BIT(first->flags.is_in_world) && TEST_FIELD_BIT(second->flags.is_in_world))
		{
			s_distance_query_context context = *((s_distance_query_world *)g_physics_simulation_world)->context;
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
					c_distance_query_shape **shape_a_slot = &body_a->shape;
					c_distance_query_shape **shape_b_slot = &body_b->shape;
					c_distance_query_shape *body_a_shape = *shape_a_slot;
					c_distance_query_shape *body_b_shape = *shape_b_slot;
					long type_b = body_b_shape->shape_kind();
					long type_a = body_a_shape->shape_kind();
					context.dispatch->query[type_a][type_b](shape_a_slot, shape_b_slot, &context, &collector);
					s_distance_query_contact *contacts = (s_distance_query_contact *)collector.entries.data;
					for (long k = 0; k < collector.entries.count; k++)
					{
						if (*distance > contacts[k].position_distance.m128_f32[3])
						{
							*distance = contacts[k].position_distance.m128_f32[3];
							real_point3d_set(b, contacts[k].position_distance.m128_f32[0], contacts[k].position_distance.m128_f32[1], contacts[k].position_distance.m128_f32[2]);
							havok_get_opposite_contact_point(a, b, &contacts[k].normal, *distance);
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
extern s_slot_entry_list *g_structure_collision_bsp;
struct s_lookup_source;
struct s_bsp3d;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
short *havok_surface_get_material_index(s_lookup_source const *source, short *result);
void havok_get_contact_material(c_material_shape *shape, hkEntity const *entity, real *friction, real *restitution, short *material);
long havok_entity_property_2002_get(hkEntity const *entity);
bool structure_get_surface_velocity(long index, vector3f *result);

struct s_batch_contact
{
	point3f position;
	real distance;
	vector3f normal;
	real field_1c;
	s_contact_body_view const *first;
	s_contact_body_view const *second;
};

PRIVATE __forceinline s_contact_body_view const *batch_contact_root(s_contact_body_view const *body)
{
	while (body->parent) body = body->parent;
	return body;
}

/* Type 1 identifies a rigid body. The single word is wrapped to match the original's code. */
struct s_contact_body_type
{
	long value;
};
PRIVATE __forceinline s_contact_body_type contact_body_type_get(s_contact_body_view const *body)
{
	return *(s_contact_body_type const *)&body->type;
}

/* The query shape and the component it touches travel together to match the original's code. */
struct s_batch_contact_pair
{
	long component;
	c_contact_shape_view *shape;
};
PRIVATE __forceinline s_batch_contact_pair batch_contact_pair_new(long component, c_contact_shape_view *shape)
{
	s_batch_contact_pair pair;
	pair.component = component;
	pair.shape = shape;
	return pair;
}

/* Callers already check the body. The repeated test matches the original's code. */
PRIVATE __forceinline c_contact_shape_view *contact_body_shape_get(s_contact_body_view const *body)
{
	return body ? body->shape : NULL;
}

/* Shape numbers occupy the inclusive range from 1 to 16. */
PRIVATE __forceinline bool contact_shape_is_numbered(c_contact_shape_view const *shape)
{
	return (contact_shape_word_get(shape).value < 1 ? 1 : contact_shape_word_get(shape).value > 16 ? 16 : contact_shape_word_get(shape).value) ==
		contact_shape_word_get(shape).value;
}

/* The separate setter matches the original's code. */
PRIVATE inline void vector3f_assign_from(vector3f *result, vector3f const *vector)
{
	vector3f_assign(result, vector->i, vector->j, vector->k);
}

/* Keeps the nearest eligible rigid body contact for each sphere. The sphere radius
   converts the signed separation into a distance from the center. */
// @retail 0x1822f0
void c_query_batch_collector::collect(s_batch_contact const *contact)
{
	s_contact_body_view const *first = contact->first;
	s_contact_body_view const *second = contact->second;
	s_contact_body_view const *root = batch_contact_root(second);
	if (contact_body_type_get(root).value != 1 || !root->entity) return;
	long component = havok_entity_property_get(root->entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	// The original walks the chain a second time and discards the result.
	batch_contact_root(second);
	if (component != NONE && contact_shape_has_material(second)) return;
	s_batch_contact_pair pair = batch_contact_pair_new(component, first->shape);
	if (pair.shape->type() != 4) return;
	if (component_index != NONE && component_index == pair.component) return;
	// When the second shape is numbered, the first shape's type 9 parent selects a group of eight results.
	long key = first->key;
	if (first->parent && contact_body_shape_get(first->parent) && contact_body_shape_get(first->parent)->type() == 9 &&
		contact_shape_is_numbered(second->shape))
		key += first->parent->shape->user_data().value * 8 - 8;
	long limited = key < 0 ? 0 : (key > count - 1 ? count - 1 : key);
	if (limited != key) return;
	point3f const *position = (point3f const *)(first->transform + 0x50);
	point3f origin;
	real_point3d_set(&origin, position->x, position->y, position->z);
	point3f hit;
	real_point3d_set(&hit, contact->position.x, contact->position.y, contact->position.z);
	real radius = first->shape->radius;
	real distance = contact->distance + radius;
	s_query_batch_result const *batch = results;
	if (!(batch[key].fraction > distance)) return;
	bool valid = true;
	long index = NONE, other_index = NONE;
	if (second->shape->type() == 0x18)
	{
		c_contact_shape_view *shape = second->shape;
		u_shape_user_data data = contact_shape_word_get(shape);
		if (data.value)
		{
			long entry = data.surface.index;
			long surface = data.surface.part;
			plane3f plane;
			switch (data.surface.kind)
			{
			case 5:
			{
				byte *bsp = (byte *)g_loaded_level_section;
				byte *instance = *(byte **)(bsp + 0x144) + entry * 0x58;
				byte *definition = *(byte **)(bsp + 0x13c) + *(short *)(instance + 0x34) * 0xc8;
				short plane_index = *(short *)(*(byte **)(definition + 0x9c) + surface * 8);
				bsp3d_get_plane((s_bsp3d *)(definition + 0x70), plane_index, &plane);
				matrix_transform_plane((transform4x3f const *)instance, &plane, &plane);
				if (plane_distance_to_point(&plane, &origin) > 0.0f)
					results[key].normal = plane.n;
				else
					valid = false;
				break;
			}
			case 1:
			{
				byte *record = *(byte **)((byte *)g_structure_collision_bsp + 0x2c) + entry * 8;
				bsp3d_get_plane((s_bsp3d *)g_structure_collision_bsp, *(short *)record, &plane);
				// Bit 5 marks a surface that can move with its scrolling material.
				if (record[4] & 0x20)
					results[key].has_surface_velocity = structure_get_surface_velocity(*(short *)(record + 6), &results[key].surface_vector);
				if (dot3f_jki(&plane.n, (vector3f const *)&origin) - plane.d > 0.0f)
					results[key].normal = plane.n;
				else
					valid = false;
				break;
			}
			/* The query assumes a nonzero surface code describes a structure or an instance. */
			default:
				__assume(0);
			}
		}
		results[key].material.m_index = contact_index_of_material(shape);
	}
	else
	{
		hkEntity *entity = query_node_entity((s_node *)second);
		real friction, restitution;
		havok_get_contact_material((c_material_shape *)second->shape, entity, &friction, &restitution, &results[key].material.m_index);
		if (entity)
		{
			index = havok_entity_component_index_get(entity);
			other_index = havok_entity_property_2002_get(entity);
		}
	}
	// A rejected candidate can still change the material, surface velocity or plane normal.
	// An accepted contact replaces the plane normal with the contact normal.
	if (valid && contact->normal.k > scale)
	{
		results[key].found = true;
		results[key].position = hit;
		vector3f_assign_from(&results[key].normal, &contact->normal);
		results[key].fraction = distance;
		results[key].index = index;
		results[key].other_index = other_index;
	}
}

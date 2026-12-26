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
#include "havok_bounded_ray.h"
#include "havok_bsp_surface_shapes.h"
#include "game_havok_world.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "havok_contact_properties.h"
#include "structure_surface_velocity.h"

#define k_datum_index_mask 0xffff
#define k_havok_array_borrowed_storage_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_query_contact_entry_size 0x30
#define k_distance_query_inline_contact_count 8
#define k_sse_exception_mask 0x1f80
#define k_sse_exception_status_mask 0x3f
#define k_sphere_set_result_group_size 8
#define k_collision_surface_moving_flag 0x20

enum
{
	_havok_allocation_tag_array = 0x12,
	_havok_world_object_kind_rigid_body = 1,
	_havok_shape_kind_sphere = 4,
	_havok_shape_kind_sphere_set = 9,
	_havok_shape_kind_surface = 0x18,
	k_havok_shape_kind_count = 32,
	_havok_level_surface_kind_structure = 1,
	_havok_level_surface_kind_instance_surface = 5,
	k_shape_user_data_minimum_number = 1,
	k_shape_user_data_maximum_number = 16,
	k_x87_default_control_word = 0x9001f,
	k_x87_exception_mask = 0x8001f,
	k_x87_all_control_bits_mask = 0xfffff
};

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
		g_havok_memory_allocator->release_block((long)block, sizeof(c_query_collector), 0x1a);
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
		if (!(capacity_and_flags & k_havok_array_borrowed_storage_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask) * k_query_contact_entry_size,
				_havok_allocation_tag_array);
		}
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
	/* Appends each contact to the entry array.
	   Explosion damage uses the closest point from these contacts to calculate falloff. */
	virtual void collect(s_batch_contact const *contact)
	{
		((c_havok_contact_array_writer *)this)->havok_contact_array_append((s_havok_found_contact const *)contact);
	}
	byte unknown08[8];
	s_query_collector_entries entries;
};

// Releases the collector's contact entries if the array owns its storage.
// @retail 0x181a10 deleting
c_query_array_collector::~c_query_array_collector()
{
}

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
	if (last->type == _havok_world_object_kind_rigid_body)
	{
		return last->entity;
	}
	return NULL;
}

// Keeps the nearest hit facing the ray, skipping the excluded component and the far endpoint.
// @retail 0x1829b0
void c_nearest_query_callback::query(s_node *node, s_query_hit const *hit)
{
	long excluded;
	if (hit->fraction < 1.0f)
	{
		real hit_fraction = hit->fraction;
		s_query_result *query_result = result;
		if (query_result->fraction > hit_fraction)
		{
			excluded = excluded_component;
			hkEntity *entity = excluded != NONE ? query_node_entity(node) : NULL;
			bool include = true;
			if (entity && havok_entity_component_index_get(entity) == excluded)
			{
				include = false;
			}
			if (include)
			{
				vector3f normal;
				normal.i = hit->normal.i;
				normal.j = hit->normal.j;
				normal.k = hit->normal.k;
				if (dot3f(&normal, &query_result->direction) < 0.0f)
				{
					found = true;
					query_result->fraction = hit_fraction;
					result->normal = normal;
					fraction = hit_fraction;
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
	real minimum_normal_z;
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
		dword is_in_world : 1;
		dword other : 26;
	} flags;
	byte unknown08[0x98 - 8];
	c_query_shape *shape;
	long unknown9c;
};

// Finds the nearest ground contact for each vehicle sphere. The upward component of the
// contact normal must exceed the slope threshold in minimum_normal_z.
// @retail 0x1821d0
void __stdcall havok_component_query_ground_contacts(long component_index, real minimum_normal_z,
	s_query_batch_result *results, long count)
{
	s_query_component *component = &((s_query_component *)g_havok_components->data)[component_index & k_datum_index_mask];
	// Even in the world, a component can lack a query volume.
	c_query_shape *shape = TEST_FIELD_BIT(component->flags.is_in_world) ? component->shape : NULL;
	for (long i = 0; i < count; i++)
	{
		results[i].found = false;
		results[i].distance = FLT_MAX;
		results[i].hit_component_index = NONE;
		results[i].hit_rigid_body_index = NONE;
		// The pointer read reloads the default material on each pass to match the original's code.
		results[i].material.m_index = *(short const *)&g_havok_default_material_index;
		results[i].has_surface_velocity = false;
	}
	if (shape)
	{
		c_query_batch_collector collector;
		collector.maximum = FLT_MAX;
		collector.results = results;
		collector.minimum_normal_z = minimum_normal_z;
		collector.count = count;
		collector.component_index = component_index;
		_control87(k_x87_default_control_word, k_x87_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
		shape->query(&collector);
		_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
		_clearfp();
		_control87(k_x87_default_control_word, k_x87_all_control_bits_mask);
	}
}

class c_havok_bounds_volume_ray_query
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

/* Clamps both endpoints to the volume's bounds. The hit fraction measures progress along the clamped
   segment, but the normal must face against the original direction. */
// @retail 0x182800
bool c_havok_bounds_volume_ray_query::havok_bounded_ray_find_nearest(s_vehicle_ray *ray_data, long excluded_component)
{
	s_query_result *result = (s_query_result *)ray_data;
	point3f end;
	end.x = result->origin.x + result->direction.i;
	end.y = result->origin.y + result->direction.j;
	end.z = result->origin.z + result->direction.k;
	s_bounded_ray ray;
	// The cast still copies the unset collision_filter word, as in the original.
	ray.filter_children = false;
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
	_control87(k_x87_default_control_word, k_x87_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	cast_ray(&ray, &collector);
	_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
	_clearfp();
	_control87(k_x87_default_control_word, k_x87_all_control_bits_mask);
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
	struct
	{
		dword field_4_0 : 5;
		dword is_in_world : 1;
	} flags;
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
	t_distance_query query[k_havok_shape_kind_count][k_havok_shape_kind_count];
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

/* The collector and its eight inline contacts share one record to match the original's code.
   Each body pair starts with eight borrowed slots; if the array grows, the collector owns the
   replacement block. */
struct s_distance_query_collector
{
	c_query_array_collector collector;
	s_distance_query_contact contacts[k_distance_query_inline_contact_count];
};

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
bool __stdcall havok_components_find_closest_points(long component_a, long component_b, point3f *point_a, point3f *point_b, real *distance)
{
	bool result = false;
	if (component_a != NONE && component_b != NONE)
	{
		s_distance_query_component *first_component = &((s_distance_query_component *)g_havok_components->data)[component_a & k_datum_index_mask];
		s_distance_query_component *second_component = &((s_distance_query_component *)g_havok_components->data)[component_b & k_datum_index_mask];
		if (TEST_FIELD_BIT(first_component->flags.is_in_world) && TEST_FIELD_BIT(second_component->flags.is_in_world))
		{
			s_distance_query_context context = *((s_distance_query_world *)g_physics_simulation_world)->context;
			// Masks x87 and SSE floating-point exceptions for the distance queries.
			voice_fpu_enter();
			*distance = FLT_MAX;
			context.maximum = FLT_MAX;
			for (long body_a_index = 0; body_a_index < first_component->count; body_a_index++)
			{
				for (long body_b_index = 0; body_b_index < second_component->count; body_b_index++)
				{
					s_distance_query_collector query;
					c_query_array_collector &collector = query.collector;
					collector.entries.capacity_and_flags = k_havok_array_borrowed_storage_flag | k_distance_query_inline_contact_count;
					collector.maximum = FLT_MAX;
					collector.entries.data = query.contacts;
					collector.entries.count = 0;
					s_distance_query_body *body_a = first_component->bodies[body_a_index].body;
					s_distance_query_body *body_b = second_component->bodies[body_b_index].body;
					c_distance_query_shape **shape_a_slot = &body_a->shape;
					c_distance_query_shape **shape_b_slot = &body_b->shape;
					c_distance_query_shape *body_a_shape = *shape_a_slot;
					c_distance_query_shape *body_b_shape = *shape_b_slot;
					long type_b = body_b_shape->shape_kind();
					long type_a = body_a_shape->shape_kind();
					context.dispatch->query[type_a][type_b](shape_a_slot, shape_b_slot, &context, &collector);
					s_distance_query_contact *contacts = (s_distance_query_contact *)collector.entries.data;
					for (long contact_index = 0; contact_index < collector.entries.count; contact_index++)
					{
						if (*distance > contacts[contact_index].position_distance.m128_f32[3])
						{
							*distance = contacts[contact_index].position_distance.m128_f32[3];
							real_point3d_set(point_b,
								contacts[contact_index].position_distance.m128_f32[0],
								contacts[contact_index].position_distance.m128_f32[1],
								contacts[contact_index].position_distance.m128_f32[2]);
							havok_get_opposite_contact_point(point_a, point_b, &contacts[contact_index].normal, *distance);
							result = true;
						}
					}
				}
			}
			_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
			_clearfp();
			_control87(k_x87_default_control_word, k_x87_all_control_bits_mask);
		}
	}
	return result;
}

class c_material_shape;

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
	while (body->parent)
	{
		body = body->parent;
	}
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

/* The query shape and the component it touches travel together to match the original's code.
   shape belongs to the vehicle's query sphere; component belongs to the body it hit. */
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
	return (contact_shape_word_get(shape).value < k_shape_user_data_minimum_number ?
		k_shape_user_data_minimum_number :
		contact_shape_word_get(shape).value > k_shape_user_data_maximum_number ?
		k_shape_user_data_maximum_number : contact_shape_word_get(shape).value) ==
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
	// Ignore contacts that do not hit a rigid body, or component contacts whose material excludes query hits.
	s_contact_body_view const *query_body = contact->first;
	s_contact_body_view const *hit_body = contact->second;
	s_contact_body_view const *hit_root = batch_contact_root(hit_body);
	if (contact_body_type_get(hit_root).value != _havok_world_object_kind_rigid_body || !hit_root->entity)
	{
		return;
	}
	long root_component_index = havok_entity_property_get(hit_root->entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	// The original walks the chain a second time and discards the result.
	batch_contact_root(hit_body);
	if (root_component_index != NONE && contact_shape_has_contact_exclusion(hit_body))
	{
		return;
	}

	// Accept only sphere queries outside this component, and map the sphere key to a result slot.
	s_batch_contact_pair query_pair = batch_contact_pair_new(root_component_index, query_body->shape);
	if (query_pair.shape->type() != _havok_shape_kind_sphere)
	{
		return;
	}
	if (component_index != NONE && component_index == query_pair.component)
	{
		return;
	}

	// The hit shape must be numbered, but the one-based group number comes from
	// the query sphere's parent. The sphere key selects a slot within that group of eight.
	long result_index = query_body->key;
	if (query_body->parent && contact_body_shape_get(query_body->parent) &&
		contact_body_shape_get(query_body->parent)->type() == _havok_shape_kind_sphere_set &&
		contact_shape_is_numbered(hit_body->shape))
	{
		result_index += query_body->parent->shape->user_data().value * k_sphere_set_result_group_size - k_sphere_set_result_group_size;
	}
	long clamped_result_index = result_index < 0 ? 0 : (result_index > count - 1 ? count - 1 : result_index);
	if (clamped_result_index != result_index)
	{
		return;
	}

	// Measure the distance from the sphere center and skip hits no closer than the current best.
	point3f const *position = (point3f const *)(query_body->transform + 0x50);
	point3f origin;
	real_point3d_set(&origin, position->x, position->y, position->z);
	point3f hit;
	real_point3d_set(&hit, contact->position.x, contact->position.y, contact->position.z);
	real radius = query_body->shape->radius;
	real distance = contact->distance + radius;
	s_query_batch_result const *batch = results;
	if (!(batch[result_index].distance > distance))
	{
		return;
	}

	bool valid = true;
	long hit_component_index = NONE;
	long hit_rigid_body_index = NONE;

	// For collision surfaces, verify the sphere center lies in front of the surface plane and read surface data.
	if (hit_body->shape->type() == _havok_shape_kind_surface)
	{
		c_contact_shape_view *shape = hit_body->shape;
		u_shape_user_data user_data = contact_shape_word_get(shape);
		if (user_data.value)
		{
			long entry_index = user_data.surface.index;
			long instance_surface_index = user_data.surface.part;
			plane3f plane;
			switch (user_data.surface.kind)
			{
			case _havok_level_surface_kind_instance_surface:
			{
				byte *level_section = (byte *)g_loaded_level_section;
				byte *instance = *(byte **)(level_section + 0x144) + entry_index * 0x58;
				byte *definition = *(byte **)(level_section + 0x13c) + *(short *)(instance + 0x34) * 0xc8;
				short plane_index = *(short *)(*(byte **)(definition + 0x9c) + instance_surface_index * 8);
				bsp3d_get_plane((s_bsp3d *)(definition + 0x70), plane_index, &plane);
				matrix_transform_plane((transform4x3f const *)instance, &plane, &plane);
				if (plane_distance_to_point(&plane, &origin) > 0.0f)
				{
					results[result_index].normal = plane.n;
				}
				else
				{
					valid = false;
				}
				break;
			}
			case _havok_level_surface_kind_structure:
			{
				byte *surface_record = *(byte **)((byte *)g_structure_collision_bsp + 0x2c) + entry_index * 8;
				bsp3d_get_plane((s_bsp3d *)g_structure_collision_bsp, *(short *)surface_record, &plane);
				if (surface_record[4] & k_collision_surface_moving_flag)
				{
					results[result_index].has_surface_velocity = structure_get_surface_velocity(
						*(short *)(surface_record + 6), &results[result_index].surface_vector);
				}
				if (dot3f_jki(&plane.n, (vector3f const *)&origin) - plane.d > 0.0f)
				{
					results[result_index].normal = plane.n;
				}
				else
				{
					valid = false;
				}
				break;
			}
			/* The query assumes a nonzero surface code describes a structure or an instance. */
			default:
				__assume(0);
			}
		}
		results[result_index].material.m_index = contact_index_of_material(shape);
	}
	else
	{
		hkEntity *entity = query_node_entity((s_node *)hit_body);
		real friction;
		real restitution;
		havok_get_contact_material((c_material_shape *)hit_body->shape, entity,
			&friction, &restitution, &results[result_index].material.m_index);
		if (entity)
		{
			hit_component_index = havok_entity_component_index_get(entity);
			hit_rigid_body_index = havok_entity_rigid_body_index_get(entity);
		}
	}

	// Record the contact if it passed the plane test and meets the slope threshold.
	// A rejected candidate can still change the material, surface velocity or plane normal.
	// An accepted contact replaces the plane normal with the contact normal.
	if (valid && contact->normal.k > minimum_normal_z)
	{
		results[result_index].found = true;
		results[result_index].position = hit;
		vector3f_assign_from(&results[result_index].normal, &contact->normal);
		results[result_index].distance = distance;
		results[result_index].hit_component_index = hit_component_index;
		results[result_index].hit_rigid_body_index = hit_rigid_body_index;
	}
}

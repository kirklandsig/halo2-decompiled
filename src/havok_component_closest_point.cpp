// @flags /O2 /arch:SSE /Gr
// The search for the point of an object's physics shapes that lies closest to a given point.
#include "base_definitions.h"
#include "globals.h"
#include "havok_component_query_volumes.h"
#include "havok_object_base.h"
#include <float.h>
#include <xmmintrin.h>
#include "havok_component_closest_point.h"
#include "game_havok_world.h"

enum
{
	_havok_allocator_tag_array = 0x12
};

enum
{
	k_havok_shape_type_count = 32
};

enum
{
	k_fpu_control_default = 0x9001f,
	k_fpu_exception_mask = 0x8001f,
	k_fpu_control_all_mask = 0xfffff
};

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_inline_contact_count 8
#define k_datum_index_mask 0xffff
#define k_sse_exception_mask 0x1f80
#define k_sse_exception_status_mask 0x3f
#define k_closest_point_query_radius 0.05f

struct s_batch_contact;

// The first three components give the point on the second shape. The fourth is the signed
// separation between the shapes.
struct s_havok_distance_contact
{
	__m128 position;
	__m128 normal;
	__m128 field_20;
};

// Receives the contacts that a query finds.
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

struct s_query_collector_entries
{
	void *data;
	long count;
	dword capacity_and_flags;
	~s_query_collector_entries()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_distance_contact),
				_havok_allocator_tag_array);
		}
	}
};

struct s_havok_found_contact;

class c_havok_contact_array_writer
{
public:
	void havok_contact_array_append(s_havok_found_contact const *source);
};

// Keeps every contact in an array.
class c_query_array_collector : public c_query_collector
{
public:
	virtual ~c_query_array_collector();
	virtual void collect(s_batch_contact const *contact)
	{
		((c_havok_contact_array_writer *)this)->havok_contact_array_append((s_havok_found_contact const *)contact);
	}
	byte unknown08[8];
	s_query_collector_entries entries;
};

class c_havok_sphere_shape : public c_havok_object_base
{
public:
	c_havok_sphere_shape(real radius);
	long field_8;
	real field_c;
};

class c_havok_query_shape_view
{
public:
	virtual void function_0() {}
	virtual void function_1() {}
	virtual void function_2() {}
	virtual void function_3() {}
	virtual void function_4() {}
	virtual long shape_kind() { return 0; }
};

struct s_havok_query_body_view
{
	byte field_0[0xc];
	c_havok_query_shape_view *collision_shape;
	byte field_10[0x30];
	byte is_immovable;
};

struct s_havok_query_body_entry
{
	byte field_0[0x40];
	s_havok_query_body_view *rigid_body;
	byte field_44[0x1c];
};

struct s_havok_query_component_view
{
	long field_0;
	struct
	{
		dword field_0 : 5;
		dword is_in_world : 1;
	} flags;
	byte field_8[0x68];
	s_havok_query_body_entry *rigid_bodies;
	long rigid_body_count;
	byte field_78[0x28];
};

struct s_havok_distance_context;
typedef void (__cdecl *t_havok_shape_distance_query)(void const *, void const *, s_havok_distance_context *, c_query_collector *);

// The function that finds the closest points of two shapes, for each pair of the 32 shape types.
struct s_havok_distance_dispatch
{
	byte field_0[0x218c];
	t_havok_shape_distance_query closest_point_queries[k_havok_shape_type_count][k_havok_shape_type_count];
};

struct __declspec(align(16)) s_havok_distance_context
{
	s_havok_distance_dispatch *dispatcher;
	long field_4;
	real tolerance;
	long field_c;
};

struct s_havok_query_world_view
{
	byte field_0[0xcc];
	s_havok_distance_context *collision_settings;
};

// A collector with room for its first eight contacts.
struct s_havok_distance_collector
{
	c_query_array_collector collector;
	s_havok_distance_contact inline_contacts[k_inline_contact_count];
};

// Queries nonfixed bodies with a sphere of radius 0.05 centered on query_point. The contact with
// the smallest distance supplies the point and normal. Returns false without changing either output
// if the component is outside the world or no contact qualifies.
// @retail 0x183910
bool havok_component_find_closest_point(long component_index, point3f const *query_point, point3f *closest_point, vector3f *closest_normal)
{
	s_havok_distance_context *world_settings = ((s_havok_query_world_view *)g_physics_simulation_world)->collision_settings;
	s_havok_distance_context context = *world_settings;
	s_havok_query_component_view *component =
		&((s_havok_query_component_view *)g_havok_components->data)[component_index & k_datum_index_mask];
	bool is_found = false;
	if (TEST_FIELD_BIT(component->flags.is_in_world))
	{
		// Mask floating-point exceptions for the query. The cleanup clears exception flags and sets
		// the game's control word without restoring the previous vector exception masks.
		_control87(k_fpu_control_default, k_fpu_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);

		// Build a small query sphere placed at query_point.
		c_havok_sphere_shape sphere(k_closest_point_query_radius);
		c_contact_query_transform_info volume_info;
		volume_info.transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
		volume_info.transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
		volume_info.transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
		volume_info.transform.m_rotation.m_col0.m_quad.m128_f32[0] = 1.0f;
		volume_info.transform.m_rotation.m_col1.m_quad.m128_f32[1] = 1.0f;
		volume_info.transform.m_rotation.m_col2.m_quad.m128_f32[2] = 1.0f;
		volume_info.transform.m_translation.m_quad.m128_f32[0] = query_point->x;
		volume_info.transform.m_translation.m_quad.m128_f32[1] = query_point->y;
		volume_info.transform.m_translation.m_quad.m128_f32[2] = query_point->z;
		volume_info.transform.m_translation.m_quad.m128_f32[3] = 0;
		volume_info.collision_shape = &sphere;
		c_contact_query_transform_volume volume(&volume_info);
		c_havok_query_shape_view *volume_shape = (c_havok_query_shape_view *)volume.collidable.body.shape;
		context.tolerance = FLT_MAX;
		real smallest_distance = FLT_MAX;

		// The sphere goes first so the returned point lies on the object's body.
		for (long body_index = 0; body_index < component->rigid_body_count; ++body_index)
		{
			if (!component->rigid_bodies[body_index].rigid_body->is_immovable)
			{
				s_havok_distance_collector collector_storage;
				c_query_array_collector &found_contacts = collector_storage.collector;
				found_contacts.entries.data = collector_storage.inline_contacts;
				found_contacts.entries.capacity_and_flags = k_havok_array_unowned_flag | k_inline_contact_count;
				found_contacts.entries.count = 0;
				found_contacts.maximum = FLT_MAX;
				// The shape pointer is the first field of the collidable body passed to the query.
				c_havok_query_shape_view **body_shape = &component->rigid_bodies[body_index].rigid_body->collision_shape;
				long body_shape_type = (*body_shape)->shape_kind();
				long volume_shape_type = volume_shape->shape_kind();
				context.dispatcher->closest_point_queries[volume_shape_type][body_shape_type](
					&volume.collidable.body, body_shape, &context, &found_contacts);

				s_havok_distance_contact *contacts = (s_havok_distance_contact *)found_contacts.entries.data;
				for (long contact_index = 0; contact_index < found_contacts.entries.count; ++contact_index)
				{
					if (smallest_distance > contacts[contact_index].position.m128_f32[3])
					{
						smallest_distance = contacts[contact_index].position.m128_f32[3];
						real contact_x = contacts[contact_index].position.m128_f32[0];
						real contact_z = contacts[contact_index].position.m128_f32[2];
						real contact_y = contacts[contact_index].position.m128_f32[1];
						closest_point->x = contact_x;
						closest_point->y = contact_y;
						closest_point->z = contact_z;
						real normal_i = contacts[contact_index].normal.m128_f32[0];
						real normal_k = contacts[contact_index].normal.m128_f32[2];
						real normal_j = contacts[contact_index].normal.m128_f32[1];
						closest_normal->i = normal_i;
						closest_normal->j = normal_j;
						closest_normal->k = normal_k;
						is_found = true;
					}
				}
			}
		}
		_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
		_clearfp();
		_control87(k_fpu_control_default, k_fpu_control_all_mask);
	}
	return is_found;
}

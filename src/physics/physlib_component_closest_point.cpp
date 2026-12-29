// @flags /O2 /arch:SSE /Gr
// Finds a contact point and normal on an object's nonfixed physics bodies.
// The search measures signed separation from a small sphere centered on the given point.
// If the sphere overlaps several shapes, the deepest overlap wins.
#include "physlib_floating_point.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_component_query_volumes.h"
#include "physlib_object_base.h"
#include "physlib_contact_array.h"
#include <float.h>
#include <xmmintrin.h>
#include "physlib_component_closest_point.h"
#include "game_physlib_world.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_dispatcher_views.h"
#include "layout_checks.h"

#define k_inline_contact_count 8
#define k_closest_point_query_radius 0.05f

// This view of s_query_collector_entries uses sizeof in its destructor to match the original's code.
struct s_query_collector_entries_view
{
	void *data;
	long count;
	dword capacity_and_flags;
	~s_query_collector_entries_view()
	{
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_stored_contact),
				k_physlib_array_block_tag);
		}
	}
};

#define PHYSLIB_DISTANCE_CONTACT_ENTRIES
#include "physlib_query_collector.h"
#undef PHYSLIB_DISTANCE_CONTACT_ENTRIES

CHECK_SIZE(s_query_collector_entries_view, sizeof(s_query_collector_entries));

// This view of c_physlib_sphere_shape in physlib_sphere_shape.cpp has only the constructor to match the original's
// code.
#define c_physlib_query_point_sphere_view c_physlib_sphere_shape
class c_physlib_query_point_sphere_view : public c_physlib_object_base
{
public:
	c_physlib_query_point_sphere_view(real radius);
	long user_value;
	real radius;
};
#undef c_physlib_query_point_sphere_view

/* A collision shape, asked only for its kind. The functions before shape_kind keep its place in the
   virtual function table. */
class c_physlib_query_shape_view
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
};

/* What the search reads of the component and its bodies. s_physlib_component and
   c_physlib_rigid_body_view in physlib_components.h have the rest. */
struct s_physlib_query_body_view
{
	byte reference_header_and_world[0xc];
	c_physlib_query_shape_view *collision_shape;
	byte collidable_properties_and_motion[0x30];
	byte is_immovable;
};

struct s_physlib_query_body_entry
{
	byte saved_body_state[0x40]; // Position, velocities and conveyor motion.
	s_physlib_query_body_view *rigid_body;
	byte surface_mode_flags_and_model_bodies[0x1c];
};

struct s_physlib_query_component_view
{
	long identifier_and_unknown02;
	struct
	{
		dword flags_before_is_in_world : 5;
		dword is_in_world : 1;
	} flags;
	byte object_state_and_transform[0x68];
	s_physlib_query_body_entry *rigid_bodies;
	long rigid_body_count;
	byte body_capacity_to_query_volumes[0x28];
};

CHECK_SIZE(s_physlib_query_body_entry, 0x60);
CHECK_SIZE(s_physlib_query_component_view, 0xa0);
CHECK_OFFSET(s_physlib_query_component_view, rigid_bodies, 0x70);

struct s_physlib_distance_context;
typedef void (__cdecl *t_physlib_shape_distance_query)(void const *, void const *, s_physlib_distance_context *, c_query_collector *);

// The function that finds the closest points of two shapes, for each pair of the 32 shape types.
struct s_physlib_distance_dispatch
{
	// Header, factories, masks, creation handlers and penetration queries.
	byte dispatcher_before_closest_points[offsetof(s_physlib_agent_reset_view, closest)];
	t_physlib_shape_distance_query closest_point_queries[k_dispatch_shape_count][k_dispatch_shape_count];
};

/* The query's own copy of the world's s_physlib_collision_input_fields. It keeps the filter and the step
   settings as plain addresses. */
struct __declspec(align(16)) s_physlib_distance_context
{
	s_physlib_distance_dispatch *dispatcher;
	long filter;
	real tolerance;
	long step_settings;
};

struct s_physlib_query_world_view
{
	byte world_before_collision_settings[0xcc];
	s_physlib_distance_context *collision_settings;
};

// A collector with room for its first eight contacts.
struct s_physlib_distance_collector
{
	c_query_array_collector collector;
	s_physlib_stored_contact inline_contacts[k_inline_contact_count];
};

// Returns true when it finds a contact on a nonfixed body and writes its point and normal.
// The point lies on the body. The normal points toward the query sphere for separated shapes.
// If the sphere center is inside a box before rounding, the normal points out through the nearest face.
// The search centers a sphere of radius 0.05 on query_point and takes the smallest signed separation.
// Among overlapping contacts, the deepest overlap wins.
// Returns false without changing either output if the component is outside the world or no contact qualifies.
// @retail 0x183910
bool physlib_component_find_closest_point(long component_index, point3f const *query_point, point3f *closest_point, vector3f *closest_normal)
{
	s_physlib_distance_context *world_settings = ((s_physlib_query_world_view *)g_physics_simulation_world)->collision_settings;
	s_physlib_distance_context context = *world_settings;
	s_physlib_query_component_view *component =
		&((s_physlib_query_component_view *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
	bool is_found = false;
	if (TEST_FIELD_BIT(component->flags.is_in_world))
	{
		// Mask floating-point exceptions for the query. The cleanup clears exception flags and sets
		// the game's control word without restoring the previous vector exception masks.
		_control87(k_fpu_default_control, k_fpu_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);

		// Build a small query sphere placed at query_point.
		c_physlib_sphere_shape sphere(k_closest_point_query_radius);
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
		c_physlib_query_shape_view *volume_shape = (c_physlib_query_shape_view *)volume.collidable.body.shape;
		context.tolerance = FLT_MAX;
		real smallest_distance = FLT_MAX;

		// The sphere goes first so the returned point lies on the object's body.
		for (long body_index = 0; body_index < component->rigid_body_count; ++body_index)
		{
			if (!component->rigid_bodies[body_index].rigid_body->is_immovable)
			{
				s_physlib_distance_collector collector_storage;
				c_query_array_collector &found_contacts = collector_storage.collector;
				found_contacts.entries.data = collector_storage.inline_contacts;
				found_contacts.entries.capacity_and_flags = k_physlib_array_unowned_flag | k_inline_contact_count;
				found_contacts.entries.count = 0;
				found_contacts.maximum_distance = FLT_MAX;
				// The shape pointer is the first field of the collidable body passed to the query.
				c_physlib_query_shape_view **body_shape = &component->rigid_bodies[body_index].rigid_body->collision_shape;
				long body_shape_type = (*body_shape)->shape_kind();
				long volume_shape_type = volume_shape->shape_kind();
				context.dispatcher->closest_point_queries[volume_shape_type][body_shape_type](
					&volume.collidable.body, body_shape, &context, &found_contacts);

				// A contact's position is the point on the body, with the signed separation of the two
				// shapes in the fourth component.
				s_physlib_stored_contact *contacts = (s_physlib_stored_contact *)found_contacts.entries.data;
				for (long contact_index = 0; contact_index < found_contacts.entries.count; ++contact_index)
				{
					if (smallest_distance > contacts[contact_index].position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane])
					{
						smallest_distance = contacts[contact_index].position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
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
		_control87(k_fpu_default_control, k_fpu_all_control_mask);
	}
	return is_found;
}

// @flags /O2 /arch:SSE /Gr
/* Before physics, moving platforms wake nearby objects and mark them as riders.
   After physics, platforms due for a late update record their motion so riders can follow it. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "globals.h"
#include "havok_components.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "physics_model_body_assembly.h"
#include "object_carrier_list.h"
#include "matrix_products.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "moving_platforms.h"
#include "havok_component_main_body.h"
#include "object_transforms.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "render_light_setup.h"
#include "matrix4x3.h"

/* Search options and result buffer limit for objects_search_by_radius. */
enum
{
	k_object_search_all_partitions = 0,
	k_platform_search_maximum_objects = 1024
};

/* Marks the physics model rigid body tracked for carrier motion. */
#define k_physics_body_carrier_motion_flag 0x10

/* This rate converts motion over one tick to world units per second. */
static inline real game_time_ticks_as_real(void)
{
	s_game_time_globals *globals = g_game_time_globals;
	short ticks = globals->ticks_per_second;
	real rate = (real)ticks;
	return rate;
}

// Only the root of an attachment chain moves directly with the platform.
static __forceinline bool carried_object_motion_apply(long object_index, vector3f *delta, bool rotate, vector3f *velocity)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & 0xffff].object;
	bool result = false;

	// Moving this rider needs two samples in the carrier slot and a main body.
	if (TEST_FIELD_BIT(object->carried_by_platform))
	{
		long platform_index = object->platform_index;
		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == platform_index)
			{
				s_object_carrier_list_entry *motion = &g_object_carrier_list->entries[i];
				if (motion->valid && motion->active && object->parent_index == NONE)
				{
					s_object_common_datum *platform = headers[platform_index & 0xffff].object;
					s_object_definition *definition =
						(s_object_definition *)g_tag_instances[platform->definition_index & 0xffff].bytes;
					long component_index = platform->havok_component_index;
					if (component_index != NONE &&
						havok_component_main_body_index((s_havok_component *)(g_havok_components->data +
							(component_index & 0xffff) * (long)sizeof(s_havok_component))) != NONE)
					{
						transform4x3f matrix;
						object_compute_world_transform(object_index, &matrix);
						if (rotate && TEST_FIELD_BIT(definition->rotates_riders))
						{
							// Subtract the old platform velocity at the rider before turning the rider's own velocity.
							transform4x3f moved;
							vector3f previous_velocity;
							matrix4x3_concatenate(&motion->delta_transform, &matrix, &moved);
							vector3f previous_offset;
							vector3d_from_points3d(&motion->previous_center, &matrix.position, &previous_offset);
							cross3f_staged(&motion->previous_angular_velocity, &previous_offset, &previous_velocity);
							vector3f_add(&motion->previous_linear_velocity, &previous_velocity, &previous_velocity);
							vector3f *object_velocity = &object->linear_velocity;
							object_velocity->i -= previous_velocity.i;
							object_velocity->j -= previous_velocity.j;
							object_velocity->k -= previous_velocity.k;
							matrix4x3_turn_and_scale_vector(&motion->delta_transform, object_velocity, object_velocity);
							carrier_point_velocity(&motion->center, &motion->linear_velocity,
								&motion->angular_velocity, &moved.position, delta);
							object_set_position_and_axes(object_index, &moved.position, &moved.forward, &moved.up, NULL, false);
							*velocity = *object_velocity;
						}
						else
						{
							// Keep the rider facing the same way and subtract the motion already applied to its position.
							point3f moved;
							transform4x3f_apply_point(&motion->delta_transform, &matrix.position, &moved);
							vector3f displacement;
							displacement.i = matrix.position.x - moved.x;
							real ticks_per_second = game_time_ticks_as_real();
							displacement.j = matrix.position.y - moved.y;
							displacement.k = matrix.position.z - moved.z;
							vector3f change =
							{
								displacement.i * ticks_per_second,
								displacement.j * ticks_per_second,
								displacement.k * ticks_per_second
							};
							object_set_position_and_axes(object_index, &moved, NULL, NULL, NULL, false);
							*velocity = object->linear_velocity;
							vector3f_add(&object->linear_velocity, &change, &object->linear_velocity);
							delta->i = change.i * -1.0f;
							delta->j = change.j * -1.0f;
							delta->k = change.k * -1.0f;
						}
						result = true;
					}
				}
				break;
			}
		}
	}
	return result;
}

// Moves an unparented rider with its platform and leaves the caller to add delta back after movement.
// When turning, delta is the new platform velocity at the rider and velocity is the rotated relative velocity.
// With facing fixed, delta is displacement per second and velocity is the rider's velocity before subtraction.
// @retail 0x109a00
bool object_move_with_platform(long object_index, vector3f *delta, bool rotate, vector3f *velocity)
{
	return carried_object_motion_apply(object_index, delta, rotate, velocity);
}

// Wakes nearby objects and marks them as riders. The first platform to find a rider keeps it for this tick.
// Weapons, equipment, garbage and projectiles wait until objects_finish_tick to use the platform's new motion.
// @retail 0x109580
void platform_mark_carried_objects(long object_index)
{
	// Taking the address here matches the original's code.
	(void)&object_index;
	long objects[k_platform_search_maximum_objects];
	s_record_pool *pool = g_object_headers;
	s_object_common_datum *object = ((s_object_header_datum *)pool->data)[object_index & 0xffff].object;
	long count = objects_search_by_radius(k_object_search_all_partitions,
		(k_object_unit_mask | k_object_item_mask | k_object_projectile_flag),
		&object->location, &object->bounds_center, object->bounds_radius, objects, k_platform_search_maximum_objects);
	for (long i = 0; i < count; i++)
	{
		long index = objects[i];
		s_object_header_datum *header = &((s_object_header_datum *)pool->data)[index & 0xffff];
		if ((header->flags & k_object_header_active) &&
			!(header->flags & (k_object_header_deferred | k_object_header_pending_deletion)))
		{
			s_object_common_datum *child = header->object;
			if (!TEST_FIELD_BIT(child->carried_by_platform))
			{
				// The stores use a second lookup through the rider's header to match the original's code.
				s_object_common_datum *attached = ((s_object_header_datum *)pool->data)[index & 0xffff].object;
				attached->carried_by_platform = true;
				attached->platform_index = object_index;
				object_wake_with_parents(index);
				if ((1 << header->type) & (k_object_item_mask | k_object_projectile_flag))
				{
					object_request_late_update(index);
					header->flags |= (long)k_object_header_deferred;
				}
			}
		}
	}
}

// Read the three components separately, including for the center of mass, to keep scalar loads.
struct s_carrier_vector4
{
	real n[4];

	real const &operator()(long component) const
	{
		return n[component];
	}
};

PRIVATE inline void carrier_make_vector3f(vector3f *vector, real x_component, real y_component, real z_component)
{
	vector->i = x_component;
	vector->j = y_component;
	vector->k = z_component;
}

PRIVATE inline void carrier_vector_from_havok(vector3f *vector, s_carrier_vector4 const *havok)
{
	carrier_make_vector3f(vector, (*havok)(0), (*havok)(1), (*havok)(2));
}

// Read the fixed flag as a byte in both velocity lookups. Fixed bodies contribute no velocity.
PRIVATE inline void carrier_body_velocity_get(hkRigidBody const *body, vector3f *velocity)
{
	if (!*(byte const *)&body->m_fixed)
	{
		carrier_vector_from_havok(velocity, (s_carrier_vector4 const *)&body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

PRIVATE inline void carrier_body_angular_velocity_get(hkRigidBody const *body, vector3f *velocity)
{
	if (!*(byte const *)&body->m_fixed)
	{
		carrier_vector_from_havok(velocity, (s_carrier_vector4 const *)&body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* Either input can also hold the difference. */
static __forceinline void vector3f_subtract(vector3f const *first, vector3f const *second, vector3f *result)
{
	result->i = first->i - second->i;
	result->j = first->j - second->j;
	result->k = first->k - second->k;
}

/* The current transform times the inverse of the previous one maps a rider's old pose to its
   new pose. Rebuilding the perpendicular unit axes keeps the rotation from distorting the rider. */
static __forceinline void carrier_motion_delta_update(s_object_carrier_list_entry *entry)
{
	transform4x3f inverse;
	matrix4x3_invert(&entry->previous_transform, &inverse);
	matrix4x3_concatenate(&entry->current_transform, &inverse, &entry->delta_transform);
	vector3f_normalize_get_length(&entry->delta_transform.forward);
	vector3f_normalize_get_length(&entry->delta_transform.left);
	vector3f_normalize_get_length(&entry->delta_transform.up);
	vector3f scaled;
	vector3f_scale(&entry->delta_transform.forward,
		dot3f(&entry->delta_transform.up, &entry->delta_transform.forward), &scaled);
	vector3f_subtract(&entry->delta_transform.up, &scaled, &entry->delta_transform.up);
	vector3f_normalize_get_length(&entry->delta_transform.up);
	cross3f_staged(&entry->delta_transform.up, &entry->delta_transform.forward, &entry->delta_transform.left);
	vector3f_normalize_get_length(&entry->delta_transform.left);
}

// Records the platform's pose and velocities so riders can follow its motion.
// The first body with the carrier motion flag takes precedence over the component's default body.
// A sample makes the slot active. The next sample in an active slot gives the change in pose.
// @retail 0x109660
void platform_update_motion(long object_index, long entry_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & 0xffff].object;
	// The carrier entry is located by a signed byte offset to match the original's code.
	// Direct indexing changes the stack frame and the motion calculation.
	s_object_carrier_list_entry *entry = (s_object_carrier_list_entry *)((byte *)g_object_carrier_list->entries +
		entry_index * (long)sizeof(s_object_carrier_list_entry));
	long component_index = object->havok_component_index;
	long body_index = NONE;
	s_havok_component *component;
	if (component_index != NONE)
	{
		component = (s_havok_component *)(g_havok_components->data +
			(component_index & 0xffff) * (long)sizeof(s_havok_component));
		long model_index =
			((s_object_definition const *)g_tag_instances[object->definition_index & 0xffff].bytes)->model_tag_index;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
		if (model->physics_model_index != NONE)
		{
			// A simulated body may combine several bodies from the physics model.
			s_shape_block_table *definition =
				(s_shape_block_table *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
			body_index = havok_component_main_rigid_body_index_get(component);
			bool found_carrier_body = false;
			for (long i = 0; i < component->rigid_bodies.size && !found_carrier_body; i++)
			{
				for (long j = 0; j < component->rigid_bodies.data[i].model_body_count; j++)
				{
					char physics_body_index = component->rigid_bodies.data[i].model_body_indices[j];
					if (definition->rigid_bodies[physics_body_index].flags & k_physics_body_carrier_motion_flag)
					{
						body_index = i;
						found_carrier_body = true;
						break;
					}
				}
			}
		}
	}

	// The slot starts out with its previous sample, since some ticks skip the update. As in the original,
	// a reused slot can supply the previous carrier's sample.
	bool valid;
	if (body_index != NONE)
	{
		if (entry->active)
		{
			entry->previous_transform = entry->current_transform;
			entry->previous_linear_velocity = entry->linear_velocity;
			entry->previous_angular_velocity = entry->angular_velocity;
			entry->previous_center = entry->center;
			entry->valid = true;
		}

		// The two velocities and the center of mass use separate body lookups to match the original's code.
		component->rigid_body_matrix_get(body_index, &entry->current_transform);
		carrier_body_velocity_get(havok_component_rigid_body_get(body_index, component), &entry->linear_velocity);
		carrier_body_angular_velocity_get(havok_component_rigid_body_get(body_index, component), &entry->angular_velocity);
		carrier_vector_from_havok((vector3f *)&entry->center,
			(s_carrier_vector4 const *)&havok_component_rigid_body_get(body_index, component)->m_motion->m_center_of_mass);
		entry->active = true;
		valid = entry->valid;
	}
	else
	{
		entry->active = false;
		entry->valid = false;
		valid = false;
	}

	// Riders use the change in pose to move from the last sample to this one.
	if (valid)
	{
		carrier_motion_delta_update(entry);
	}
}

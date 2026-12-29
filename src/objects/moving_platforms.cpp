// @flags /O2 /arch:SSE /Gr
/* Moving platforms, such as lifts, carry the objects near them, their riders. That takes three steps in a tick.
   Before physics, platform_mark_carried_objects wakes the objects near a platform and marks them as its riders.
   After physics, platform_update_motion takes a sample of the platform's pose and velocities, if the platform asked
   for a late update (one after physics). Two samples in a row give the change in pose.
   object_move_with_platform then moves one rider by that change. Items and projectiles call it as they update.
   Units are marked as riders too, but nothing here moves them. Bipeds read the platform's velocity instead
   (moving_platform_velocity.h).
   Read the three in this order, though the last stands first in the file. The samples are in
   g_object_carrier_list, which has one slot for each platform. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "globals.h"
#include "physlib_components.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "physics_model_body_assembly.h"
#include "object_carrier_list.h"
#include "matrix_products.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "moving_platforms.h"
#include "physlib_component_main_body.h"
#include "object_transforms.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "vector_magnitudes.h"
#include "matrix4x3.h"

/* Result buffer limit for objects_search_by_radius. */
enum
{
	k_platform_search_maximum_objects = 1024
};

/* In the flags of s_physics_rigid_body. Marks the body of the platform that riders follow. */
#define k_physics_body_carrier_motion_flag 0x10

/* Returns the number of game ticks in a second, which turns a distance moved in one tick into world units per second. */
static inline real game_time_ticks_per_second_as_real(void)
{
	s_game_time_globals *globals = g_game_time_globals;
	short ticks_per_second = globals->ticks_per_second;
	real rate = (real)ticks_per_second;
	return rate;
}

// Applies the platform's change in pose to a rider and returns true if it applies the change.
// The change can be zero. This is all of object_move_with_platform, whose comment describes
// both velocities. Only the root of an attachment chain moves here. What is attached to it
// follows its parent.
static __forceinline bool carried_object_motion_apply(long object_index, vector3f *platform_velocity, bool rotate,
	vector3f *impact_velocity)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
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
					s_object_common_datum *platform = headers[platform_index & k_object_pool_index_mask].object;
					s_object_definition *definition =
						(s_object_definition *)g_tag_instances[platform->definition_index & k_tag_index_mask].bytes;
					long component_index = platform->physlib_component_index;
					if (component_index != NONE &&
						physlib_component_main_body_index((s_physlib_component *)(g_physlib_components->data +
							(component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component))) != NONE)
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
								&motion->angular_velocity, &moved.position, platform_velocity);
							object_set_position_and_axes(object_index, &moved.position, &moved.forward, &moved.up, NULL, false);
							*impact_velocity = *object_velocity;
						}
						else
						{
							// Keep the rider facing the same way and subtract the motion already applied to its position.
							// displacement points from the new position back to the old one.
							point3f moved;
							transform4x3f_apply_point(&motion->delta_transform, &matrix.position, &moved);
							vector3f displacement;
							displacement.i = matrix.position.x - moved.x;
							real ticks_per_second = game_time_ticks_per_second_as_real();
							displacement.j = matrix.position.y - moved.y;
							displacement.k = matrix.position.z - moved.z;
							vector3f change =
							{
								displacement.i * ticks_per_second,
								displacement.j * ticks_per_second,
								displacement.k * ticks_per_second
							};
							object_set_position_and_axes(object_index, &moved, NULL, NULL, NULL, false);
							*impact_velocity = object->linear_velocity;
							vector3f_add(&object->linear_velocity, &change, &object->linear_velocity);
							platform_velocity->i = change.i * -1.0f;
							platform_velocity->j = change.j * -1.0f;
							platform_velocity->k = change.k * -1.0f;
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

// Moves an unparented rider with its platform and returns true if it applies the platform's motion.
// Even a stationary platform can give a true result. The function takes the platform's motion out of
// the rider's velocity. The caller moves the rider by what is left, then adds platform_velocity back.
// The rider turns too if both rotate and the platform's definition allow it. Then platform_velocity is measured
// at the new position and impact_velocity is the rider's rotated velocity relative to the platform.
// With facing fixed, platform_velocity is displacement per second and impact_velocity is the rider's
// velocity before subtraction.
// @retail 0x109a00
bool object_move_with_platform(long object_index, vector3f *platform_velocity, bool rotate,
	vector3f *impact_velocity)
{
	return carried_object_motion_apply(object_index, platform_velocity, rotate, impact_velocity);
}

// Wakes the objects near a platform and marks them as its riders. The first platform to find a rider keeps it for
// this tick.
// Weapons, equipment, garbage and projectiles wait until objects_finish_tick to use the platform's new motion.
// @retail 0x109580
void platform_mark_carried_objects(long object_index)
{
	// Taking the address here matches the original's code.
	(void)&object_index;
	long objects[k_platform_search_maximum_objects];
	s_record_pool *pool = g_object_headers;
	s_object_common_datum *object = ((s_object_header_datum *)pool->data)[object_index & k_object_pool_index_mask].object;
	long count = objects_search_by_radius(k_object_search_all_partitions,
		(k_object_unit_mask | k_object_item_mask | k_object_projectile_flag),
		&object->location, &object->bounds_center, object->bounds_radius, objects, k_platform_search_maximum_objects);
	for (long i = 0; i < count; i++)
	{
		long index = objects[i];
		s_object_header_datum *header = &((s_object_header_datum *)pool->data)[index & k_object_pool_index_mask];
		if ((header->flags & k_object_header_active) &&
			!(header->flags & (k_object_header_deferred | k_object_header_pending_deletion)))
		{
			s_object_common_datum *rider = header->object;
			if (!TEST_FIELD_BIT(rider->carried_by_platform))
			{
				// The stores use a second lookup through the rider's header to match the original's code.
				s_object_common_datum *marked_rider = ((s_object_header_datum *)pool->data)[index & k_object_pool_index_mask].object;
				marked_rider->carried_by_platform = true;
				marked_rider->platform_index = object_index;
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

// An s_physlib_vector4, a vector of the physics library, as four plain reals without its SSE type. Reading three of
// them one at a time through this view gives the scalar loads of the original's code.
struct s_carrier_vector4
{
	real n[4];

	real const &operator()(long component) const
	{
		return n[component];
	}
};

// Sets the three components of a vector.
PRIVATE inline void carrier_make_vector3f(vector3f *vector, real x_component, real y_component, real z_component)
{
	vector->i = x_component;
	vector->j = y_component;
	vector->k = z_component;
}

// Copies the first three components of a vector of the physics library.
PRIVATE inline void carrier_vector_from_physlib(vector3f *vector, s_carrier_vector4 const *physlib_vector)
{
	carrier_make_vector3f(vector, (*physlib_vector)(0), (*physlib_vector)(1), (*physlib_vector)(2));
}

// Reads the linear velocity of a rigid body, which is zero for a fixed one.
PRIVATE inline void carrier_body_velocity_get(c_physlib_rigid_body_view const *body, vector3f *velocity)
{
	if (!body->m_fixed)
	{
		carrier_vector_from_physlib(velocity, (s_carrier_vector4 const *)&body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Reads the angular velocity of a rigid body, which is zero for a fixed one.
PRIVATE inline void carrier_body_angular_velocity_get(c_physlib_rigid_body_view const *body, vector3f *velocity)
{
	if (!body->m_fixed)
	{
		carrier_vector_from_physlib(velocity, (s_carrier_vector4 const *)&body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* Subtracts the second vector from the first. Either input can also hold the difference. */
static __forceinline void vector3f_subtract(vector3f const *first, vector3f const *second, vector3f *result)
{
	result->i = first->i - second->i;
	result->j = first->j - second->j;
	result->k = first->k - second->k;
}

/* Works out the change in pose between the two samples of a slot. The current transform times the inverse of the
   previous one maps a rider's old pose to its new pose. Rebuilding the perpendicular unit axes keeps the rotation
   from distorting the rider. */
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

// Records the platform's pose and velocities so riders can follow its motion. entry_index is the platform's slot in
// g_object_carrier_list.
// The first body with the carrier motion flag takes precedence over the component's main body.
// A sample makes the slot active. The next sample in an active slot gives the change in pose.
// @retail 0x109660
void platform_update_motion(long object_index, long entry_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
	// The carrier entry is located by a signed byte offset to match the original's code.
	// Direct indexing changes the stack frame and the motion calculation.
	s_object_carrier_list_entry *entry = (s_object_carrier_list_entry *)((byte *)g_object_carrier_list->entries +
		entry_index * (long)sizeof(s_object_carrier_list_entry));
	long component_index = object->physlib_component_index;
	long body_index = NONE;
	s_physlib_component *component;
	if (component_index != NONE)
	{
		component = (s_physlib_component *)(g_physlib_components->data +
			(component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		long model_index =
			((s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->model_tag_index;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		if (model->physics_model_index != NONE)
		{
			// A simulated body may combine several bodies from the physics model.
			s_physics_model_tag *physics_model =
				(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			body_index = physlib_component_main_rigid_body_index_get(component);
			bool found_carrier_body = false;
			for (long i = 0; i < component->rigid_bodies.size && !found_carrier_body; i++)
			{
				for (long j = 0; j < component->rigid_bodies.data[i].model_body_count; j++)
				{
					char physics_body_index = component->rigid_bodies.data[i].model_body_indices[j];
					if (physics_model->rigid_bodies[physics_body_index].flags & k_physics_body_carrier_motion_flag)
					{
						body_index = i;
						found_carrier_body = true;
						break;
					}
				}
			}
		}
	}

	// The slot still holds its last sample, which now becomes the previous one. Some ticks skip the update, so it can
	// be more than a tick old. As in the original, in a reused slot it can be the previous carrier's sample.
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
		// Both centers are point3f. The scalar loads copy x, y and z through the vector views.
		// The fourth number after the source coordinates is the sweep fraction and is never read here.
		component->rigid_body_matrix_get(body_index, &entry->current_transform);
		carrier_body_velocity_get(physlib_component_rigid_body_get(body_index, component), &entry->linear_velocity);
		carrier_body_angular_velocity_get(physlib_component_rigid_body_get(body_index, component), &entry->angular_velocity);
		carrier_vector_from_physlib((vector3f *)&entry->center,
			(s_carrier_vector4 const *)&physlib_component_rigid_body_get(body_index, component)->m_motion->m_center_of_mass);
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

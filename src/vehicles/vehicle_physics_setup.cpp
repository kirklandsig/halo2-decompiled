// @flags /O2 /Oi /arch:SSE /Gr
// The first part of a vehicle's physics step: collects the state of its body, hover points and wheels before the
// drive applies forces.

#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "real_math_types.h"
#include "physlib_components.h"
#include "object_markers.h"
#include "vehicle_ground_forces.h"
#include <string.h>
#include "vehicle_physics_setup.h"
#include "object_queries.h"
#include "object_transforms.h"
#include "vector_magnitudes.h"
#include "physlib_vehicle_query_bounds.h"

/* Expresses the vector in local axes and removes the scale of the matrix. */
PRIVATE inline vector3f *vehicle_vector_to_local(transform4x3f const *matrix,
	vector3f const *vector, vector3f *result)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.f)
	{
		real inverse = 1.f / matrix->scale;
		x = inverse * x;
		y = inverse * y;
		z = inverse * z;
	}
	result->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
	result->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
	result->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	return result;
}

// Fills the vehicle's physics state with its motion, controls and the positions and condition of its
// hover points and contacts and returns true. A contact is a friction point such as a wheel. Returns false without
// changing state if the vehicle lacks a physics component or main body, or its physics step is disabled. The drive sets
// steering and wheel speeds afterward.
// @retail 0x205be0
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index)
{
	bool result;
	{
		// The lookup is written out, unlike OBJECT_DATUM_AT, to match the original's code.
		long header_offset = (vehicle_index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum);
		s_vehicle_record *vehicle = (s_vehicle_record *)((s_object_header_datum *)
			(g_object_headers->data + header_offset))->object;
		s_vehicle_physics_definition *definition =
			&((s_vehicle_tag_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes)->physics;
		result = false;
		if (vehicle->physlib_component_index == NONE)
			goto done;
		s_physlib_component *component = physlib_component_get(vehicle->physlib_component_index);
		if ((definition->flags_low & k_vehicle_disable_physics_step) || component->rigid_bodies.size <= 0)
			goto done;

		// Save the main body's inertia for flight and its center of mass for contact torques.
		vector3f linear_velocity;
		object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
		component->rigid_body_inertia_get(k_vehicle_main_body, &state->local_inertia_tensor);
		c_physlib_body_motion_state *body_motion =
			component->rigid_bodies.data[k_vehicle_main_body].rigid_body->m_motion;
		point3f const *center = &body_motion->m_center_of_mass;
		real_point3d_set(&state->mass_center, center->x, center->y, center->z);
		state->object_index = vehicle_index;
		state->definition = definition;
		state->mass = component->rigid_body_mass_get(k_vehicle_main_body);
		state->engine_load_torque = 0.0f;

		// Express travel in the vehicle's axes before applying driver input.
		transform4x3f *world_matrix = &state->matrix;
		object_compute_world_transform(vehicle_index, world_matrix);
		vector3f_normalize_get_length(vehicle_vector_to_local(world_matrix, &linear_velocity, &state->local_motion_direction));
		state->steering = 0.0f;
		state->movement_input = vehicle->throttle;
		memset(state->points, 0, definition->hover_point_count * sizeof(s_hover_point));
		memset(state->contacts, 0, definition->contact_count * sizeof(s_friction_point));
		long region_count;
		long region_records_address;
		object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, &region_records_address);
		s_damage_region_choice *regions = (s_damage_region_choice *)region_records_address;
		s_object_marker marker;

		// Both marker loops use the first node's transform when a marker is missing.
		// That fallback also passes the root-node test for lift. Banking uses the local position.
		for (long hover_index = 0; hover_index < definition->hover_point_count; hover_index++)
		{
			s_hover_point_definition *hover_definition = &definition->hover_points[hover_index];
			object_find_markers(vehicle_index, hover_definition->marker_name, &marker, 1, false);
			state->points[hover_index].base.matrix = *world_matrix;
			state->points[hover_index].base.position = marker.matrix.position;
			state->points[hover_index].node_local_position = marker.node_matrix.position;
			state->points[hover_index].active = marker.node_index == 0;
		}

		// Only contacts that use the handbrake inherit its state. A destroyed contact
		// supplies no support and drops out of the parking brake's grip test.
		for (long contact_index = 0; contact_index < definition->contact_count; contact_index++)
		{
			s_friction_point_definition *contact_definition = &definition->friction_points[contact_index];
			object_find_markers(vehicle_index, contact_definition->marker_name, &marker, 1, false);
			state->contacts[contact_index].base.matrix = *world_matrix;
			state->contacts[contact_index].base.position = marker.matrix.position;
			state->contacts[contact_index].braking = TEST_FIELD_BIT(contact_definition->flags.uses_handbrake) &&
				TEST_FIELD_BIT(((s_vehicle_driving_flags *)&vehicle->driving_flags)->is_handbrake_engaged);
			if (TEST_FIELD_BIT(contact_definition->flags.can_be_destroyed) && contact_definition->region_index != NONE &&
				regions[contact_definition->region_index].damage_state >= contact_definition->damage_state_threshold)
				state->contacts[contact_index].destroyed = true;
		}

		// Move both contact query volumes with the body, first the friction point spheres and then the box.
		physlib_component_query_shape_transform_set(component, world_matrix);
		if (definition->geometry_count)
		{
			s_vehicle_contact_geometry *geometry = definition->geometry;
			if (geometry->flags_low & k_vehicle_has_query_bounds)
			{
				s_vehicle_query_bounds query_bounds;
				memcpy(&query_bounds, &geometry->bounds, sizeof(query_bounds));
				physlib_component_update_query_bounds(component, world_matrix, &query_bounds);
			}
		}
		result = true;
	}
done:
	return result;
}

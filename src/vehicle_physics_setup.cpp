// @flags /O2 /Oi /arch:SSE /Gr
// Prepare the body and contact points before the drive applies forces.

#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "real_math_types.h"
#include "havok_components.h"
#include "object_markers.h"
#include "vehicle_ground_forces.h"
#include <string.h>
#include "vehicle_physics_setup.h"
#include "object_queries.h"
#include "object_transforms.h"
#include "render_light_setup.h"
#include "havok_vehicle_query_bounds.h"

// object_get_region_arrays returns one record per damage region.
struct s_vehicle_damage_region
{
	char permutation;
	char state;
	byte unknown02[6];
};
CHECK_SIZE(s_vehicle_damage_region, 8);
CHECK_OFFSET(s_vehicle_damage_region, state, 1);

struct s_vehicle_contact_brake_flags
{
	word : 5;
	word is_handbrake_engaged : 1;
	word : 10;
};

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

// A vehicle needs a main body and an enabled physics step. Steering and wheel speeds
// come from the drive after setup.
// @retail 0x205be0
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index)
{
	bool result;
	{
		long header_offset = (vehicle_index & 0xffff) * (long)sizeof(s_object_header_datum);
		s_vehicle_record *vehicle = (s_vehicle_record *)((s_object_header_datum *)
			(g_object_headers->data + header_offset))->object;
		s_vehicle_physics_definition *definition = (s_vehicle_physics_definition *)
			(g_tag_instances[vehicle->definition_index & 0xffff].bytes + (long)offsetof(s_vehicle_tag_definition, physics));
		result = false;
		if (vehicle->havok_component_index == NONE)
			goto done;
		s_havok_component *component = havok_component_get(vehicle->havok_component_index);
		if ((definition->flags_low & k_vehicle_disable_physics_step) || component->rigid_bodies.size <= 0)
			goto done;

		// Use the main body's inertia and center of mass for all contact torques.
		vector3f linear_velocity;
		object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
		component->rigid_body_inertia_get(k_vehicle_main_body, &state->world_inertia_tensor);
		c_havok_body_motion_state *body_motion = component->rigid_bodies.data[k_vehicle_main_body].rigid_body->m_motion;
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
		memset(state->points, 0, definition->point_count * sizeof(s_hover_point));
		memset(state->contacts, 0, definition->contact_count * sizeof(s_friction_point));
		long region_count;
		long region_records_address;
		object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, &region_records_address);
		s_vehicle_damage_region *regions = (s_vehicle_damage_region *)region_records_address;
		s_object_marker marker;

		// Keep the local position for banking. Only markers on the root supply lift.
		for (long hover_index = 0; hover_index < definition->point_count; hover_index++)
		{
			s_hover_point_definition *hover_definition = &definition->points[hover_index];
			object_find_markers(vehicle_index, hover_definition->marker_name, &marker, 1, false);
			state->points[hover_index].base.matrix = *world_matrix;
			state->points[hover_index].base.position = marker.matrix.position;
			state->points[hover_index].node_local_position = marker.node_matrix.position;
			state->points[hover_index].active = marker.node_index == 0;
		}

		// A contact can brake with the driver or stop supporting the vehicle after damage.
		for (long contact_index = 0; contact_index < definition->contact_count; contact_index++)
		{
			s_friction_point_definition *contact_definition = &definition->friction_points[contact_index];
			object_find_markers(vehicle_index, contact_definition->marker_name, &marker, 1, false);
			state->contacts[contact_index].base.matrix = *world_matrix;
			state->contacts[contact_index].base.position = marker.matrix.position;
			state->contacts[contact_index].braking = TEST_FIELD_BIT(contact_definition->flags.uses_handbrake) &&
				TEST_FIELD_BIT(((s_vehicle_contact_brake_flags *)&vehicle->driving_flags)->is_handbrake_engaged);
			if (TEST_FIELD_BIT(contact_definition->flags.can_be_destroyed) && contact_definition->region_index != NONE &&
				regions[contact_definition->region_index].state >= contact_definition->damage_state_threshold)
				state->contacts[contact_index].destroyed = true;
		}

		// Move the contact query box with the body.
		havok_component_transform_set(component, world_matrix);
		if (definition->geometry_count)
		{
			s_vehicle_contact_geometry *geometry = definition->geometry;
			if (geometry->flags_low & k_vehicle_has_query_bounds)
			{
				s_vehicle_query_bounds query_bounds;
				memcpy(&query_bounds, &geometry->bounds, sizeof(query_bounds));
				havok_component_update_query_bounds(component, world_matrix, &query_bounds);
			}
		}
		result = true;
	}
done:
	return result;
}

// @flags /O2 /arch:SSE /Gr
// The push that a vehicle gets from the weight of somebody who gets in or out.

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "unit_record.h"
#include "vehicle_tag_definition.h"
#include "havok_components.h"
#include "physics_globals.h"
#include "real_math_types.h"
#include "vehicle_seat_impulse.h"
#include "vector_basis_and_quaternion.h"
#include "simulation_entity_create.h"

#define BIPED_INTERACTION_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define BIPED_INTERACTION_OBJECT_GET(index) ((s_unit_record *)BIPED_INTERACTION_HEADER_GET(index)->object)

// Applies one tick of the rider's weight at the rider's position. The entry, boarding and exit
// actions call this for the first 0.2 seconds. Boarding uses the entry scale.
// Only a vehicle with a parent receives the push. The last rigid body with model bodies gets it.
// The preliminary search can hang if the seat node has a parent and neither node has a body.
// @retail 0xe5300
void biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type)
{
	s_unit_record *biped = BIPED_INTERACTION_OBJECT_GET(biped_index);

	if (biped->parent_index != NONE)
	{
		s_object_header_datum *vehicle_header = BIPED_INTERACTION_HEADER_GET(biped->parent_index);

		if ((1 << vehicle_header->type) & k_object_vehicle_flag)
		{
			s_biped_definition *rider_tag =
				(s_biped_definition *)g_tag_instances[biped->definition_index & k_tag_index_mask].bytes;
			s_unit_record *vehicle = (s_unit_record *)vehicle_header->object;

			if (vehicle->parent_index != NONE)
			{
				byte *vehicle_definition = g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
				point3f position;
				real impulse_scale;

				object_get_world_position(biped_index, &position);

				// The offset is selected before a single load of the scale to match the original's code.
				switch (impulse_type)
				{
				case _seat_impulse_exit:
					impulse_scale = *(real *)(vehicle_definition +
						(long)offsetof(s_vehicle_tag_definition, seat_exit_impulse_scale));
					break;
				case _seat_impulse_enter:
					impulse_scale = *(real *)(vehicle_definition +
						(long)offsetof(s_vehicle_tag_definition, seat_entry_impulse_scale));
					break;
				default:
					__assume(0);
				}

				if (impulse_scale > 0.0f && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					long rigid_body_index = havok_component_last_mapped_body(component, biped->attached_node_index);

					if (rigid_body_index != NONE)
					{
						real body_mass = havok_component_rigid_body_mass_get(rigid_body_index, component);
						real mass_ratio = rider_tag->biped.physics.mass / body_mass;
						real downward_velocity_change = mass_ratio * g_game_time_globals->seconds_per_tick *
							g_physics_globals->gravity * impulse_scale;
						vector3f velocity;

						velocity.i = g_real_math_down3d->i * downward_velocity_change;
						velocity.j = g_real_math_down3d->j * downward_velocity_change;
						velocity.k = g_real_math_down3d->k * downward_velocity_change;
						havok_component_rigid_body_point_impulse_apply(rigid_body_index, component, &position,
							&velocity);
					}
				}
			}
		}
	}
}

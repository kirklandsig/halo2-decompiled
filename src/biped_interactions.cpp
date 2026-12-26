// @flags /O2 /arch:SSE /Gr
// Seat impulses and the reach and aim tests for trading weapons with an AI unit.

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "unit_record.h"
#include "data_array.h"
#include "player_datum.h"
#include "vehicle_tag_definition.h"
#include "havok_components.h"
#include "physics_globals.h"
#include "unit_weapon_views.h"
#include "real_math_types.h"
#include "biped_interactions.h"
#include "vector_basis_and_quaternion.h"
#include "simulation_entity_create.h"
#include "unit_object_type.h"
#include "creature_object_type.h"
#include "render_light_setup.h"

#define k_weapon_trade_distance 1.0f
#define k_weapon_trade_aim_cosine 0.8f

#define BIPED_INTERACTION_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define BIPED_INTERACTION_OBJECT_GET(index) ((s_unit_record *)BIPED_INTERACTION_HEADER_GET(index)->object)

// For 0.2 seconds on entry, boarding or exit, apply the rider's weight at its position each tick.
// Only attached vehicles receive the push. Boarding uses the entry scale.
// The body search can hang if the seat node and its parent both lack bodies.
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

				// Select the offset before loading the scale. Direct field reads split the load.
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
					long rigid_body_index = havok_component_last_mapped_body(component, biped->parent_node);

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

/* The unused local_header matches the original's code. */
PRIVATE inline s_unit_record *trading_unit_get(long object_index)
{
	s_unit_record *object = BIPED_INTERACTION_OBJECT_GET(object_index);
	s_object_header_datum *local_header = BIPED_INTERACTION_HEADER_GET(object_index);

	return object;
}

// Read the primary hand's weapon as unit_get_current_weapon does. The repeated evaluation of the unit index and
// unused local_header match the original's code.
#define BIPED_INTERACTION_CURRENT_WEAPON(unit_index_expr, out_weapon) \
	do \
	{ \
		s_unit_weapon_view *local_unit = (s_unit_weapon_view *)BIPED_INTERACTION_OBJECT_GET(unit_index_expr); \
		s_object_header_datum *local_header = BIPED_INTERACTION_HEADER_GET(unit_index_expr); \
		(out_weapon) = unit_weapon_in_slot(local_unit, local_unit->current_weapon_index); \
	} while (0)

// The caller has ruled out hostile units. The two heads must be less than one world unit apart.
// The player must stand in front of the other unit and aim within about 37 degrees of its head.
// Each unit must be able to replace its primary weapon with the other's.
// Even a failed trade check can request weapon animations.
// @retail 0xe5470
bool __stdcall player_can_trade_weapons(long player_index, long unit_index)
{
	bool result = false;

	if (trading_unit_get(unit_index)->actor_index != NONE)
	{
		s_player_datum *player = (s_player_datum *)g_player_records->data + (player_index & k_record_pool_index_mask);
		long unit_weapon_index;
		long player_weapon_index;

		BIPED_INTERACTION_CURRENT_WEAPON(unit_index, unit_weapon_index);
		BIPED_INTERACTION_CURRENT_WEAPON(player->unit_index, player_weapon_index);

		if (unit_weapon_index != NONE && player_weapon_index != NONE)
		{
			point3f player_position;
			point3f unit_position;
			vector3f direction;
			real distance;

			// The two heads must be less than one world unit apart.
			unit_locate_head(player->unit_index, &player_position);
			unit_locate_head(unit_index, &unit_position);
			vector3d_from_points3d(&player_position, &unit_position, &direction);
			distance = vector3f_normalize_get_length(&direction);
			if (distance > 0.0f && distance < k_weapon_trade_distance)
			{
				vector3f aim;

				// Aim within about 37 degrees of the actor's head.
				unit_get_aim_direction(player->unit_index, &aim);
				if (dot3f(&direction, &aim) > k_weapon_trade_aim_cosine)
				{
					vector3f forward;

					// The player must stand in front of the actor.
					object_get_facing_vector(unit_index, &forward);
					if (dot3f(&forward, &direction) < 0.0f)
					{
						bool pickup_options[k_weapon_pickup_option_count];

						// Each must accept the other's weapon in the primary hand.
						if (unit_get_weapon_pickup_options(unit_index, player_weapon_index, pickup_options) &&
							pickup_options[_pickup_replace_primary] &&
							unit_get_weapon_pickup_options(player->unit_index, unit_weapon_index, pickup_options) &&
							pickup_options[_pickup_replace_primary])
						{
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}

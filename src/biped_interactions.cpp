// @flags /O2 /arch:SSE /Gr
/* Two effects of a biped on what is near it: the push that it gives a vehicle when it gets in, gets out or
   boards, and the test whether a player can trade weapons with an allied AI unit. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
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

struct s_biped_interaction_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_biped_interaction_object
{
	long definition_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	char parent_node;
	byte unknown019[0xb4 - 0x19];
	long havok_component_index;
	byte unknown0b8[0x12c - 0xb8];
	long actor_index;
};

#define BIPED_INTERACTION_HEADER_GET(index) (&((s_biped_interaction_header *)g_object_headers->data)[(index) & 0xffff])
#define BIPED_INTERACTION_OBJECT_GET(index) ((s_biped_interaction_object *)BIPED_INTERACTION_HEADER_GET(index)->object)

real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component);

/* The biped at biped_index pushes down at its position for one tick only if the vehicle itself has a parent.
   The impulse uses the rider's mass (+0x274) and a positive factor from the vehicle definition.
   Entry and boarding (1) use +0x274. Exit (0) uses +0x278. */
// @retail 0xe5300
void biped_apply_vehicle_seat_impulse(long biped_index, long entering)
{
	s_biped_interaction_object *biped = BIPED_INTERACTION_OBJECT_GET(biped_index);

	if (biped->parent_index != NONE)
	{
		s_biped_interaction_header *vehicle_header = BIPED_INTERACTION_HEADER_GET(biped->parent_index);

		if ((1 << vehicle_header->type) & k_object_vehicle_flag)
		{
			byte *rider_tag = g_tag_instances[biped->definition_index & 0xffff].bytes;
			s_biped_interaction_object *vehicle = (s_biped_interaction_object *)vehicle_header->object;

			if (vehicle->parent_index != NONE)
			{
				byte *vehicle_definition = g_tag_instances[vehicle->definition_index & 0xffff].bytes;
				point3f position;
				real factor;

				object_get_world_position(biped_index, &position);
				switch (entering)
				{
				case 0:
					factor = *(real *)(vehicle_definition + 0x278);
					break;
				case 1:
					factor = *(real *)(vehicle_definition + 0x274);
					break;
				default:
					__assume(0);
				}
				if (factor > 0.0f && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					long rigid_body_index = havok_component_last_mapped_body(component, biped->parent_node);

					if (rigid_body_index != NONE)
					{
						real mass = havok_component_rigid_body_mass_get(rigid_body_index, component);
						real weight = *(real *)(rider_tag + 0x274) / mass;
						real scale = weight * g_game_time_globals->seconds_per_tick * g_physics_globals->gravity * factor;
						vector3f velocity;

						velocity.i = g_real_math_down3d->i * scale;
						velocity.j = g_real_math_down3d->j * scale;
						velocity.k = g_real_math_down3d->k * scale;
						havok_component_rigid_body_point_impulse_apply(rigid_body_index, component, &position,
							&velocity);
					}
				}
			}
		}
	}
}

struct s_weapon_trade_player
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* The unused local_header matches the original's code. */
PRIVATE inline s_biped_interaction_object *e5470_object_get(long object_index)
{
	s_biped_interaction_object *object = BIPED_INTERACTION_OBJECT_GET(object_index);
	s_biped_interaction_header *local_header = BIPED_INTERACTION_HEADER_GET(object_index);

	return object;
}

/* This reads the held weapon as unit_get_current_weapon does. The repeated evaluation of the unit index
   and unused local_header match the original's code. */
#define BIPED_INTERACTION_CURRENT_WEAPON(unit_index_expr, out_weapon) \
	do \
	{ \
		s_unit_weapon_view *local_unit = (s_unit_weapon_view *)BIPED_INTERACTION_OBJECT_GET(unit_index_expr); \
		s_biped_interaction_header *local_header = BIPED_INTERACTION_HEADER_GET(unit_index_expr); \
		(out_weapon) = unit_weapon_in_slot(local_unit, local_unit->current_weapon_index); \
	} while (0)

/* Both the player and the AI unit must be able to trade the weapon in hand 0 (modes[2]).
   Their heads must be more than zero and less than one unit apart. The player must aim within about
   37 degrees of the unit's head, and the player must be in front of the unit. */
// @retail 0xe5470
bool __stdcall player_can_trade_weapons(long player_index, long unit_index)
{
	bool result = false;

	if (e5470_object_get(unit_index)->actor_index != NONE)
	{
		s_weapon_trade_player *player = (s_weapon_trade_player *)g_player_records->data + (player_index & 0xffff);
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

			unit_locate_head(player->unit_index, &player_position);
			unit_locate_head(unit_index, &unit_position);
			vector3d_from_points3d(&player_position, &unit_position, &direction);
			distance = vector3f_normalize_get_length(&direction);
			if (distance > 0.0f && distance < 1.0f)
			{
				vector3f aim;

				unit_get_aim_direction(player->unit_index, &aim);
				if (dot3f(&direction, &aim) > 0.8f)
				{
					vector3f forward;

					object_get_facing_vector(unit_index, &forward);
					if (dot3f(&forward, &direction) < 0.0f)
					{
						bool modes[4];

						if (unit_get_weapon_pickup_options(unit_index, player_weapon_index, modes) && modes[2] &&
							unit_get_weapon_pickup_options(player->unit_index, unit_weapon_index, modes) && modes[2])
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

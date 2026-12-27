// @flags /O2 /arch:SSE /Gr
// Sends weapon fire and projectile impacts to the other machines of a distributed game.
// Start at simulation_event_send_weapon_fire for a shot or simulation_event_send_projectile_impact for a hit.
// simulation_item_events.cpp decodes shots and weapon_fire_event.cpp replays them.
// simulation_object_entities.cpp decodes both kinds of impact and plays world impacts.
// projectile_object_impact_event.cpp plays impacts on objects.

#include "items.h"
#include "object_kinds.h"
#include "weapons.h"
#include "weapon_definition.h"
#include "simulation_control_packets.h"
#include "base_definitions.h"
#include "collision_result.h"
#include "unit_record.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "mouse_aim.h"
#include <string.h>
#include "simulation_event_shots.h"
#include "simulation_entity_create.h"
#include "simulation_objects.h"
#include "unit_object_type.h"
#include "weapon_holder.h"
#include "actor_behavior_vehicle_enter.h"
#include "game_loop.h"
#include "port_differences.h"

enum
{
	k_shot_object_count = 2,
	k_impact_object_count = 1
};

// Tells whether this machine sends the events that belong to the host. Clients leave them to it.
PRIVATE inline bool event_mode_sends(long mode)
{
	switch (mode)
	{
	case _simulation_synchronous_client:
	case _simulation_distributed_client:
		return false;
	default:
		return true;
	}
}

#define EVENT_OBJECT(index) OBJECT_DATUM_AT(index)
#define EVENT_UNIT(index) ((s_unit_record *)EVENT_OBJECT(index))

/* Returns the player whose machine the host tries to leave out when it sends the event.
   This is the unit's controlling player or, if it has none, the player of its gunner.
   Returns NONE if neither supplies a player. The sender still has to find that player's machine. */
PRIVATE __forceinline long event_player(s_object_header_datum const *headers, long index, long mode)
{
	long player = NONE;
	if (_simulation_distributed_client <= mode && _simulation_distributed_authority >= mode)
	{
		s_unit_record *object = (s_unit_record *)headers[index & k_object_pool_index_mask].object;
		if ((1 << object->object_type) & k_object_unit_mask)
		{
			player = object->controlling_player;
			if (player == NONE && object->gunner_index != NONE)
				player = ((s_unit_record *)headers[object->gunner_index & k_object_pool_index_mask].object)->controlling_player;
		}
	}
	return player;
}

/* The fields that impacts on the world and on objects have in common. A world impact ends here. An object
   impact goes on with the choice of effect and the hit node in s_collision_target_event_data.
   The encoder reads both sizes as s_projectile_impact_payload, which holds the material and the node as
   unsigned numbers and the position as a vector. The effect scale defaults to 1 and can depend on
   the impact angle or damage. Remaining vitality defaults to 0. The caller clamps both to 0 through 1. */
struct s_collision_event_data
{
	long definition_index;
	real effect_scale;
	real remaining_target_vitality;
	vector3f direction;
	point3f position;
	vector3f normal;
	short material_index;
	short padding_after_material;

	s_collision_event_data()
	{
		memset(&effect_scale, 0,
			offsetof(s_collision_event_data, material_index) - offsetof(s_collision_event_data, effect_scale));
	}
};
CHECK_SIZE(s_collision_event_data, 0x34);

/* An object impact also names the hit node. A stopped projectile can play the attached effect
   in place of the material effects and sounds. */
struct s_collision_target_event_data : s_collision_event_data
{
	bool use_attached_effect;
	byte padding_before_node[3];
	long node_index;

	s_collision_target_event_data()
	{
		memset(&use_attached_effect, 0, sizeof(s_collision_target_event_data) - sizeof(s_collision_event_data));
	}
};
CHECK_SIZE(s_collision_target_event_data, 0x3c);

// Reports a shot from the host or from the client of the player who fired it.
// A carried weapon must occupy an inventory slot. If the caller records an immediate hit on a replicated
// object, target_index names that object and point is relative to the struck node.
// Otherwise target_index is NONE, even if the projectile hit something.
// @retail 0xa7d50
void simulation_event_send_weapon_fire(
	long weapon_index, long barrel_index, long target_index, long node_index, point3f const *point)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_weapon_firing_view *weapon = (s_weapon_firing_view *)headers[weapon_index & k_object_pool_index_mask].object;

		// A barrel of _weapon_projectile_local needs no event: the receivers fire it from the trigger state in the
		// control packet. One of _weapon_projectile_local_with_event also fires locally but sends the shot.
		s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
		// barrel points to definition->barrels[barrel_index]. The byte stride preserves
		// the stack layout to match the original's code.
		byte *barrel = (byte *)definition->barrels + barrel_index * (long)sizeof(s_weapon_barrel_definition);
		if (((s_weapon_barrel_definition *)barrel)->projectile_mode != _weapon_projectile_local)
		{
			// The shot identifies a carried weapon by owner and slot, a loose weapon by its own index.
			long owner_index = NONE;
			if (weapon->item_flags & k_item_carried_flag)
				owner_index = weapon->unit_index;
			long slot = weapon_get_inventory_slot(weapon_index);
			long object_indices[k_shot_object_count] = {NONE, NONE};
			long aim_unit_index = NONE;
			if (owner_index != NONE)
			{
				if (slot >= 0 && slot < k_unit_weapon_slot_count)
				{
					long gunner_index = ((s_unit_record *)headers[owner_index & k_object_pool_index_mask].object)->gunner_index;
					object_indices[0] = owner_index;
					aim_unit_index = gunner_index != NONE ? gunner_index : owner_index;
				}
			}
			else if (slot == NONE)
				object_indices[0] = weapon_index;

			// If no player controls the gunner, the outermost vehicle supplies the controlling player.
			// The shot still names the original carrier and uses the same aim unit.
			long control_object_index = object_indices[0];
			s_object_header_datum *header = &headers[control_object_index & k_object_pool_index_mask];
			if (header->type == _object_kind_vehicle)
			{
				long gunner_index = ((s_unit_record *)header->object)->gunner_index;
				if (gunner_index == NONE ||
					((s_unit_record *)headers[gunner_index & k_object_pool_index_mask].object)->controlling_player == NONE)
					control_object_index = vehicle_get_outermost(control_object_index);
			}
			if (control_object_index != NONE)
			{
				// A client sends only local shots. The host excludes the firing player's machine if it can find it.
				long excluded_player;
				bool send = true;
				if (mode != _simulation_distributed_client)
					excluded_player = event_player(headers, control_object_index, mode);
				else
				{
					send = simulation_unit_is_local_on_client(control_object_index, _control_fallback_gunner);
					excluded_player = NONE;
				}
				if (send)
				{
					// The shot starts without a target or lock. The receiver ignores the direction for a loose weapon.
					s_weapon_fire_event_data shot;
					memset(&shot, 0, sizeof(shot));
					shot.slot = slot;
					shot.definition_index = weapon->definition_index;
					shot.barrel = barrel_index;
					shot.aim_target.primary_strength = 0;
					shot.aim_target.secondary_strength = 0;
					shot.aim_target.entity_identifier = NONE;
					shot.aim_target.marker_index = NONE;
					shot.direction = *g_real_math_forward3d;

					// An object struck as the shot was fired gets the hit point in the coordinates of its node.
					if (target_index != NONE)
					{
						object_indices[1] = target_index;
						shot.node = (short)node_index;
						shot.point = *point;
						shot.has_relative_aim_point = true;
					}

					// Carried weapons take their aim target and direction from the gunner, or else the owner.
					// s_object_aim_target treats the unit's aim flags as an unsigned word.
					// The PC checks them to decide how to send the target. The flags themselves stay local.
					if (aim_unit_index != NONE)
					{
						PORT_IF(shot_target_is_sent(EVENT_UNIT(aim_unit_index)->controlling_player, barrel,
							(s_object_aim_target *)&EVENT_UNIT(aim_unit_index)->aim_target))
						SEND_SHOT_TARGET(EVENT_UNIT(aim_unit_index)->controlling_player,
							(s_object_aim_target *)&EVENT_UNIT(aim_unit_index)->aim_target, &shot.aim_target);
						unit_get_aim_direction(aim_unit_index, &shot.direction);
					}

					// A stored weapon lock is independent of the aim target.
					if (TEST_FIELD_BIT(((s_weapon_barrel_definition *)barrel)->tracks_stored_target))
					{
						long lock_target_index = weapon->target_object_index;
						if (lock_target_index != NONE)
						{
							long target_entity_index = game_is_distributed_client() ?
								simulation_object_get_received_entity(lock_target_index) :
								simulation_object_get_owned_entity(lock_target_index);
							if (target_entity_index != NONE)
							{
								shot.target_entity_index = target_entity_index;
								shot.target_marker_index = weapon->target_marker_index;
								shot.has_lock_target = true;
							}
						}
					}
					simulation_event_send_excluding_player(excluded_player, _simulation_event_weapon_fire,
						k_shot_object_count, (long)object_indices, sizeof(shot), &shot,
						g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].send_timeout);
				}
			}
		}
	}
}

// Reports from the host where a projectile hit. Projectiles without an entity are left out. A hit on an object
// with an entity includes the hit node and a flag for attachment or near rest before the fuse starts.
// Other hits use the world impact event.
// @retail 0xa85c0
void simulation_event_send_projectile_impact(long projectile_index, vector3f const *direction,
	s_collision_test_result const *collision, bool use_attached_effect,
	real effect_scale, real remaining_target_vitality)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_object_common_datum *projectile = EVENT_OBJECT(projectile_index);
		if (projectile->replication_entity_index != NONE)
		{
			// A replicated target lets other machines identify the struck node.
			long target_index;
			if (collision->type == _collision_hit_object && (target_index = collision->struck_object_index) != NONE &&
				EVENT_OBJECT(target_index)->replication_entity_index != NONE)
			{
				struct
				{
					long target_index;
					s_collision_target_event_data impact;
				} packet;
				s_collision_target_event_data &impact = packet.impact;
				packet.target_index = target_index;
				impact.definition_index = projectile->definition_index;
				impact.direction = *direction;
				impact.effect_scale = effect_scale;
				impact.remaining_target_vitality = remaining_target_vitality;
				impact.normal = collision->plane.n;
				impact.position = collision->point;
				impact.material_index = collision->material_type;
				impact.node_index = collision->node_index;
				impact.use_attached_effect = use_attached_effect;
				simulation_event_send_excluding_player(NONE, _simulation_event_projectile_object_impact,
					k_impact_object_count, (long)&packet.target_index, sizeof(impact), &impact,
					g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].send_timeout);
			}
			else
			{
				// Hits on unreplicated objects travel as world impacts.
				struct
				{
					long target_index;
					s_collision_event_data impact;
				} packet;
				s_collision_event_data &impact = packet.impact;
				impact.definition_index = projectile->definition_index;
				impact.effect_scale = effect_scale;
				impact.remaining_target_vitality = remaining_target_vitality;
				impact.direction = *direction;
				impact.normal = collision->plane.n;
				impact.position = collision->point;
				impact.material_index = collision->material_type;
				simulation_event_send_excluding_player(NONE, _simulation_event_projectile_impact,
					0, 0, sizeof(impact), &impact,
					g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].send_timeout);
			}
		}
	}
}

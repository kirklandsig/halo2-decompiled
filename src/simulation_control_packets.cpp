// @flags /O2 /arch:SSE /Gr
// Players and actors send movement, aim and weapon activity in the same packet.
// A separate update carries the motion of the player's unit or the vehicle it drives.

#include "weapons.h"
#include "weapon_definition.h"
#include "player_datum.h"
#include "object_kinds.h"
#include "simulation_control.h"
#include "unit_control_input.h"
#include "player_action.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "mouse_aim.h"
#include <string.h>
#include <math.h>

#include "simulation_control_packets.h"
#include "unit_weapon_queries.h"
#include "unit_object_type.h"
#include "simulation_entity_create.h"
#include "simulation_objects.h"
#include "object_attachment.h"
#include "object_queries.h"
#include "radar_blips.h"
#include "player_lifecycle.h"
#include "simulation_entity_object.h"
#include "simulation_object_correction_choice.h"
#include "simulation_object_motion.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

enum
{
	_replicate_fire_request = 1,
	_replicate_charge = 2,
	_weapon_projectile_local = 1,
	k_trigger_requesting_fire = 0x20,
	k_barrel_unreported_dry_fire = 0x80,
	k_barrel_clear_unreported_dry_fire = 0xff7f,
	_motion_from_controlling_player = 2
};

static inline s_unit_record *control_unit_get(long object_index)
{
	return (s_unit_record *)OBJECT_DATUM_AT(object_index);
}

// Only the root unit's gunner gets its two weapons. Leave other riders' slots alone.
// @retail 0x82b70
void gunner_get_vehicle_weapons(long object_index, long *weapons)
{
	long index = object_index;
	if (index != NONE)
	{
		long root;
		do
		{
			root = index;
			index = control_unit_get(root)->parent_index;
		} while (index != NONE);
		if (root != NONE)
		{
			s_unit_record *unit = control_unit_get(root);
			if (((1 << unit->type_code) & k_object_unit_mask) && unit->gunner_index == object_index)
			{
				weapons[_control_main_hand] = unit_inventory_weapon_index(root, unit->current_weapon_indices[_control_main_hand]);
				weapons[_control_offhand] = unit_inventory_weapon_index(root, control_unit_get(root)->current_weapon_indices[_control_offhand]);
			}
		}
	}
}

static __forceinline long object_query_weapon(s_unit_record *unit, short slot)
{
	long result = NONE;
	if (slot != NONE)
		result = unit->weapon_object_indices[slot];
	return result;
}

// Search the root's children for turrets whose chain of gunners ends at this unit.
// Each turret fills only the weapon slots that are still empty.
// @retail 0x82c10
void __stdcall gunner_get_mounted_turret_weapons(long object_index, long *weapons)
{
	if (object_index != NONE)
	{
		long root;
		long index = object_index;
		do
		{
			root = index;
			index = control_unit_get(root)->parent_index;
		} while (index != NONE);
		if (root != NONE)
		{
			for (long child = control_unit_get(root)->first_child_index; child != NONE; )
			{
				s_unit_record *unit = control_unit_get(child);
				if (((1 << unit->type_code) & k_object_unit_mask) && unit->gunner_index != NONE &&
					unit_get_last_gunner(child) == object_index)
				{
					if (weapons[_control_main_hand] == NONE)
						weapons[_control_main_hand] = object_query_weapon(control_unit_get(child),
							control_unit_get(child)->current_weapon_indices[_control_main_hand]);
					if (weapons[_control_offhand] == NONE)
						weapons[_control_offhand] = object_query_weapon(control_unit_get(child),
							control_unit_get(child)->current_weapon_indices[_control_offhand]);
				}
				child = unit->next_sibling_index;
			}
		}
	}
}

// object_index is an entity identifier until the receiver maps it back to an object.
struct s_player_object_motion
{
	long object_index;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear;
	vector3f angular;
};
CHECK_SIZE(s_player_object_motion, 0x40);

// Drivers send their vehicle's motion. Other riders send none.
// On success object_index holds the simulation entity for the unit or vehicle.
// @retail 0x828b0
bool simulation_player_get_motion(long player_index, s_player_object_motion *result)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	bool valid = false;
	if (player->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		s_unit_record *unit = control_unit_get(unit_index);
		if (unit->parent_index != NONE)
		{
			s_unit_record *parent = control_unit_get(unit->parent_index);
			if (!((1 << parent->type_code) & k_object_unit_mask) || unit_index != parent->driver_index)
				goto return_validity;
			unit_index = unit->parent_index;
		}
		if (unit_index != NONE)
		{
			long entity_index = simulation_object_get_received_entity(unit_index);
			if (entity_index != NONE)
			{
				memset(result, 0, sizeof(*result));
				result->object_index = entity_index;
				object_get_world_position(unit_index, &result->position);
				object_get_facing_in_world(unit_index, &result->forward, &result->up);
				object_root_read_velocities(unit_index, &result->linear, &result->angular);
				valid = true;
			}
		}
		// The shared return is written this way to match the original's code.
		goto return_validity;
	}
return_validity:
	return valid;
}

// The barrel tag determines whether a fire request needs a separate shot event.
struct s_control_barrel_definition
{
	byte flags_low;
	byte unknown01[0x34 - 1];
	short projectile_mode;
	byte unknown36[0xec - 0x36];
};
CHECK_OFFSET(s_control_barrel_definition, projectile_mode, 0x34);
CHECK_SIZE(s_control_barrel_definition, 0xec);

// Each hand has two trigger flags for held or charging weapons. The packet reports a dry fire
// once per hand, even if both triggers share a barrel.
// @retail 0x82d20
void simulation_control_read_weapon_triggers(long object_index, s_object_relevance_source *source, s_simulation_control_packet *result)
{
	result->aim_target.entity_identifier = NONE;
	result->aim_target.marker_index = NONE;
	result->aim_target.primary_strength = 0.0f;
	result->aim_target.secondary_strength = 0.0f;
	result->trigger_active[_control_main_hand][0] = false;
	result->trigger_active[_control_main_hand][1] = false;
	result->trigger_active[_control_offhand][0] = false;
	result->trigger_active[_control_offhand][1] = false;
	result->did_dry_fire[_control_main_hand] = false;
	result->did_dry_fire[_control_offhand] = false;
	result->send_aim_target = false;
	if (object_index == NONE)
		return;
	long weapons[k_unit_hand_count];
	s_unit_record *unit = control_unit_get(object_index);
	weapons[_control_main_hand] = object_query_weapon(unit, unit->current_weapon_indices[_control_main_hand]);
	weapons[_control_offhand] = object_query_weapon(control_unit_get(object_index),
		control_unit_get(object_index)->current_weapon_indices[_control_offhand]);

	// A weapon in either hand takes precedence over the vehicle and its mounted turrets.
	if (weapons[_control_main_hand] == NONE && weapons[_control_offhand] == NONE)
	{
		gunner_get_vehicle_weapons(object_index, weapons);
		if (weapons[_control_main_hand] == NONE && weapons[_control_offhand] == NONE)
			gunner_get_mounted_turret_weapons(object_index, weapons);
	}

	// Use each trigger's barrel to report any dry fire, then sample the trigger itself.
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		long weapon_index = weapons[hand];
		if (weapon_index != NONE)
		{
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)control_unit_get(weapon_index);
			s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index_bits & 0xffff].bytes;
			if (definition->trigger_count > 0)
			{
				for (long trigger_index = 0; trigger_index < definition->trigger_count; trigger_index++)
				{
					// The original loop walks both state arrays by byte stride.
					s_trigger_state_view *trigger_state = (s_trigger_state_view *)((byte *)weapon
						+ (long)offsetof(s_weapon_firing_view, triggers) + trigger_index * (long)sizeof(s_trigger_state_view));
					s_weapon_trigger_definition *trigger = &definition->triggers[trigger_index];
					long barrel_index = trigger->barrel_index;
					if (PIN(barrel_index, 0, definition->barrel_count - 1) == barrel_index)
					{
						s_barrel_state_view *barrel_state = (s_barrel_state_view *)((byte *)control_unit_get(weapon_index)
							+ (long)offsetof(s_weapon_firing_view, barrels) + barrel_index * (long)sizeof(s_barrel_state_view));
						word flags = barrel_state->flags;
						if (flags & k_barrel_unreported_dry_fire)
						{
							barrel_state->flags = flags & k_barrel_clear_unreported_dry_fire;
							result->did_dry_fire[hand] = true;
						}
					}
					switch (trigger->replication_mode)
					{
					case _replicate_charge:
						if (trigger_state->state == _trigger_charging || trigger_state->state == _trigger_charged)
							result->trigger_active[hand][trigger_index] = true;
						break;
					case _replicate_fire_request:
						// The receiving machine fires these projectiles locally without a shot event.
						if ((trigger_state->flags_low & k_trigger_requesting_fire) && trigger->barrel_index != NONE &&
							((s_control_barrel_definition *)definition->barrels)[trigger->barrel_index].projectile_mode
								== _weapon_projectile_local)
						{
							result->trigger_active[hand][trigger_index] = true;
#if GAME_BUILD
							if (shot_target_is_sent(unit->controlling_player, (byte *)definition->barrels
								+ trigger->barrel_index * (long)sizeof(s_control_barrel_definition), source))
								result->send_aim_target = true;
#else
							result->send_aim_target = true;
#endif
						}
						break;
					}
				}
			}
		}
	}

	// Both hands use the same target. Resolve it once after checking all the barrels.
	if (result->send_aim_target)
#if GAME_BUILD
		send_shot_target(unit->controlling_player, source, &result->aim_target);
#else
		simulation_aim_target_to_entity(source, &result->aim_target);
#endif
}

// The unit supplies the current weapon slots and zoom unless the player requests a change.
// A weapon choice must match the unit's weapon set, and the two hands cannot use the same slot.
// @retail 0x823d0
void simulation_control_from_player_action(s_simulation_control_packet *output, const byte *input_data, long object_index)
{
	const s_player_action *input = (const s_player_action *)input_data;
	memset(output, 0, sizeof(*output));
	output->facing_yaw_bits = input->facing_yaw_bits;
	output->facing_pitch_bits = input->facing_pitch_bits;
	output->throttle_i_bits = input->throttle_i_bits;
	output->throttle_j_bits = input->throttle_j_bits;

	// Setting a flag writes a word. Clearing one writes only the low byte.
	if (input->buttons & k_control_crouch)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_crouch;
	else
		output->low_buttons &= ~k_packet_crouch;
	if (input->buttons & k_control_jump)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_jump;
	else
		output->low_buttons &= ~k_packet_jump;
	if (input->buttons & k_control_boost)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_boost;
	else
		output->low_buttons &= ~k_packet_boost;
	if (input->buttons & k_control_lower_weapon)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_lower_weapon;
	else
		output->low_buttons &= ~k_packet_lower_weapon;

	// Fall back to the current loadout when the requested revision is stale.
	if (object_index != NONE)
	{
		s_unit_record *object = control_unit_get(object_index);
		output->weapons.bits = object->weapon_set;
		output->zoom_level = object->zoom_level;
		output->motion_sensor_active = motion_sensor_object_moving(object_index);
	}
	else
	{
		output->weapons.identifier = NONE;
		output->weapons.primary_index = NONE;
		output->weapons.secondary_weapon_index = NONE;
		output->zoom_level = NONE;
	}
	if (input->weapon_set_identifier == output->weapons.identifier)
		output->weapons.bits = input->desired_weapons.bits;
	if (input->desired_zoom_level != NONE)
		output->zoom_level = input->desired_zoom_level;
	if (output->weapons.primary_index != NONE && output->weapons.primary_slot == output->weapons.secondary_slot)
		output->weapons.secondary_weapon_index = NONE;
	simulation_control_read_weapon_triggers(object_index, (s_object_relevance_source *)&input->target_object_index, output);
}

// The actor uses the same transmitted direction for facing, aiming and looking.
// The packet carries no vertical throttle, so the unit receives zero on that axis.
// @retail 0x82740
void simulation_control_to_actor_state(const s_simulation_control_packet *input, s_unit_control_input *state)
{
	unit_control_state_set_defaults(state);
	vector3f *direction = &state->target_direction;
#if GAME_BUILD
	// The PC version keeps the cosines and sine in double precision through the horizontal products.
	double pitch_cos = cos(input->facing_pitch);
	direction->i = (real)(cos(input->facing_yaw) * pitch_cos);
	direction->j = (real)(sin(input->facing_yaw) * pitch_cos);
#else
	real pitch_cos = (real)cos(input->facing_pitch);
	direction->i = pitch_cos * (real)cos(input->facing_yaw);
	direction->j = pitch_cos * (real)sin(input->facing_yaw);
#endif
	direction->k = (real)sin(input->facing_pitch);
	state->desired_heading = state->target_direction;
	state->head_direction = state->target_direction;
	state->throttle_i_bits = input->throttle_i_bits;
	state->throttle_j_bits = input->throttle_j_bits;
	state->vertical_throttle = 0.0f;

	// Expand the four packet buttons into the unit control word.
	if (input->low_buttons & k_packet_crouch)
		state->buttons |= k_control_crouch;
	else
		state->buttons &= ~k_control_crouch;
	if (input->low_buttons & k_packet_jump)
		state->buttons |= k_control_jump;
	else
		state->buttons &= ~k_control_jump;
	if (input->low_buttons & k_packet_boost)
		state->buttons |= k_control_boost;
	else
		state->buttons &= ~k_control_boost;
	if (input->low_buttons & k_packet_lower_weapon)
		state->buttons |= k_control_lower_weapon;
	else
		state->buttons &= ~k_control_lower_weapon;
	state->weapons.bits = input->weapons.bits;
	state->magnification_step = input->zoom_level;

	// Each hand has a primary and secondary trigger.
	if (input->trigger_flags[_packet_main_primary])
		state->buttons |= k_main_replicated_primary;
	else
		state->buttons &= ~k_main_replicated_primary;
	if (input->trigger_flags[_packet_main_secondary])
		state->buttons |= k_main_replicated_secondary;
	else
		state->buttons &= ~k_main_replicated_secondary;
	if (input->trigger_flags[_packet_offhand_primary])
		state->buttons |= k_offhand_replicated_primary;
	else
		state->buttons &= ~k_offhand_replicated_primary;
	if (input->trigger_flags[_packet_offhand_secondary])
		state->buttons |= k_offhand_replicated_secondary;
	else
		state->buttons &= ~k_offhand_replicated_secondary;

	// A target needs a positive aim weight and a local object for the received entity.
	if (input->aim_target.primary_strength > 0.0f || input->aim_target.secondary_strength > 0.0f)
	{
		long entity_index = input->aim_target.entity_identifier;
		if (entity_index != NONE)
		{
			long object_index = simulation_entity_get_object(entity_index);
			if (object_index != NONE)
			{
				state->tail.target_object_index = object_index;
				state->tail.target_marker_index = input->aim_target.marker_index;
				state->tail.primary_aim_strength = input->aim_target.primary_strength;
				state->tail.secondary_aim_strength = input->aim_target.secondary_strength;
			}
		}
	}
}

// The update applies to the player's living unit or the vehicle it drives. The object must have
// no parent. Mode 2 identifies motion from the player's machine and rejects large position errors.
// @retail 0x82980
void simulation_player_apply_motion(long player_index, s_player_object_motion *motion)
{
	long object_index = simulation_entity_get_object(motion->object_index);
	if (object_index != NONE)
	{
		s_unit_record *object = control_unit_get(object_index);
		if ((1 << object->type_code) & k_object_unit_mask)
		{
			if (((object->controlling_player == player_index && !TEST_FIELD_BIT(object->body_depleted)) ||
				(object->driver_index != NONE && control_unit_get(object->driver_index)->controlling_player == player_index)) &&
				object->parent_index == NONE)
			{
				// The order of the axes and the volatile reads match the original's code.
				const vector3f *axes[2] = { &motion->up, &motion->forward };
				const vector3f *angular = &motion->angular;
				const vector3f *linear = &motion->linear;
				const point3f *position = &motion->position;
				long selection = simulation_object_choose_correction(object_index, _motion_from_controlling_player, position);
				simulation_object_correct_motion(selection, object_index, linear, _motion_from_controlling_player,
					position, *(const vector3f *volatile *)&axes[1], *(const vector3f *volatile *)&axes[0], angular);
			}
		}
	}
}

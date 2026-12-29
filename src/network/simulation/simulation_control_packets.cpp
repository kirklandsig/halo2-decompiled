// @flags /O2 /arch:SSE /Gr
// This file builds and reads control packets, the movement, aim and weapon activity that a player or an actor
// (a character run by the AI) sends to the other machines of a network game. Both use the same packet.
// simulation_control_from_player_action builds a player's packet. simulation_control_to_player_action in
// simulation_control_to_action.cpp reads it back. simulation_control_to_actor_state reads an AI actor's packet.
// The two gunner_ functions find the weapons that a unit fires as the gunner of a vehicle or turret.
// simulation_player_get_motion and simulation_player_apply_motion handle a separate report: the motion of the
// player's unit or of the vehicle it drives.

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
#include "value_limits.h"
#include "port_differences.h"
#include "float_rounding.h"

enum
{
	_control_primary_trigger = 0,
	_control_secondary_trigger = 1,

	/* what a trigger reports (s_weapon_trigger_definition::replication_mode) */
	_replicate_fire_request = 1,
	_replicate_charge = 2,

	k_trigger_requesting_fire = 0x20,
	k_barrel_unreported_dry_fire = 0x80, /* the player pulled the trigger of an empty weapon */
	k_barrel_clear_unreported_dry_fire = 0xff7f
};

// Returns the record of any object. The fields that all objects share come first in a unit's record.
static inline s_unit_record *control_object_as_unit(long object_index)
{
	return (s_unit_record *)OBJECT_DATUM_AT(object_index);
}

// Gets the two weapons of the vehicle that a unit rides, if the unit is its gunner. The vehicle is the
// outermost parent. For any other rider the slots stay as they are.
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
			index = control_object_as_unit(root)->parent_index;
		} while (index != NONE);
		if (root != NONE)
		{
			s_unit_record *unit = control_object_as_unit(root);
			if (((1 << unit->signed_object_type) & k_object_unit_mask) && unit->gunner_index == object_index)
			{
				weapons[_control_main_hand] = unit_inventory_weapon_index(root, unit->current_slots[_control_main_hand]);
				weapons[_control_offhand] = unit_inventory_weapon_index(root,
					control_object_as_unit(root)->current_slots[_control_offhand]);
			}
		}
	}
}

// Returns the weapon in an inventory slot. An empty hand has the slot NONE and gives NONE.
static __forceinline long object_query_weapon(s_unit_record *unit, short slot)
{
	long result = NONE;
	if (slot != NONE)
		result = unit->weapon_object_indices[slot];
	return result;
}

// Gets the weapons of the turrets that a unit mans. They are children of the vehicle it rides, and their
// chain of gunners ends at this unit. Each turret fills only the weapon slots that are still empty.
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
			index = control_object_as_unit(root)->parent_index;
		} while (index != NONE);
		if (root != NONE)
		{
			for (long child = control_object_as_unit(root)->first_child_index; child != NONE; )
			{
				s_unit_record *unit = control_object_as_unit(child);
				if (((1 << unit->signed_object_type) & k_object_unit_mask) && unit->gunner_index != NONE &&
					unit_get_last_gunner(child) == object_index)
				{
					if (weapons[_control_main_hand] == NONE)
						weapons[_control_main_hand] = object_query_weapon(control_object_as_unit(child),
							control_object_as_unit(child)->current_slots[_control_main_hand]);
					if (weapons[_control_offhand] == NONE)
						weapons[_control_offhand] = object_query_weapon(control_object_as_unit(child),
							control_object_as_unit(child)->current_slots[_control_offhand]);
				}
				child = unit->next_sibling_index;
			}
		}
	}
}

// Returns true if it writes the motion and entity identifier of the player's unit or the vehicle it drives.
// Another machine must own the entity. Other riders send no motion.
// Returns false and leaves result untouched if there is no eligible unit or no such entity.
// @retail 0x828b0
bool simulation_player_get_motion(long player_index, s_player_object_motion *result)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	bool valid = false;
	if (player->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		s_unit_record *unit = control_object_as_unit(unit_index);
		if (unit->parent_index != NONE)
		{
			s_unit_record *parent = control_object_as_unit(unit->parent_index);
			if (!((1 << parent->signed_object_type) & k_object_unit_mask) || unit_index != parent->driver_index)
				goto return_validity;
			unit_index = unit->parent_index;
		}
		if (unit_index != NONE)
		{
			long entity_identifier = simulation_object_get_received_entity(unit_index);
			if (entity_identifier != NONE)
			{
				memset(result, 0, sizeof(*result));
				result->entity_identifier = entity_identifier;
				object_get_world_position(unit_index, &result->position);
				object_get_facing_in_world(unit_index, &result->forward, &result->up);
				object_root_read_velocities(unit_index, &result->linear_velocity, &result->angular_velocity);
				valid = true;
			}
		}
		// The shared return is written this way to match the original's code.
		goto return_validity;
	}
return_validity:
	return valid;
}

// Fills the packet's trigger, dry fire and aim target fields from the weapons a unit holds or mans.
// Leaves the other fields alone. Clears these fields even if object_index is NONE.
// A fire request can also send the shared aim target from source.
// Each hand has a primary trigger at index 0 and a secondary trigger at index 1.
// Each trigger can report a fire request or a charge. A rejected shot can register as a dry fire
// even if the magazine still holds some rounds.
// Only the first barrel of each trigger is checked for dry fire. Reading a dry fire clears that barrel's
// flag. All dry fires for one hand share a single bit in the packet.
// @retail 0x82d20
void simulation_control_read_weapon_triggers(long object_index, s_object_aim_target *source, s_simulation_control_packet *result)
{
	result->aim_target.entity_identifier = NONE;
	result->aim_target.marker_index = NONE;
	result->aim_target.primary_strength = 0.0f;
	result->aim_target.secondary_strength = 0.0f;
	result->trigger_active[_control_main_hand][_control_primary_trigger] = false;
	result->trigger_active[_control_main_hand][_control_secondary_trigger] = false;
	result->trigger_active[_control_offhand][_control_primary_trigger] = false;
	result->trigger_active[_control_offhand][_control_secondary_trigger] = false;
	result->did_dry_fire[_control_main_hand] = false;
	result->did_dry_fire[_control_offhand] = false;
	result->send_aim_target = false;
	if (object_index == NONE)
		return;
	long weapons[k_unit_hand_count];
	s_unit_record *unit = control_object_as_unit(object_index);
	weapons[_control_main_hand] = object_query_weapon(unit, unit->current_slots[_control_main_hand]);
	weapons[_control_offhand] = object_query_weapon(control_object_as_unit(object_index),
		control_object_as_unit(object_index)->current_slots[_control_offhand]);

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
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)control_object_as_unit(weapon_index);
			s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[weapon->definition_index_bits & k_tag_index_mask].bytes;
			if (definition->trigger_count > 0)
			{
				for (long trigger_index = 0; trigger_index < definition->trigger_count; trigger_index++)
				{
					// Read weapon->triggers[trigger_index] and the weapon->barrels[barrel_index] that its
					// definition selects. The loop walks both arrays by byte stride to match the original's code.
					s_trigger_state_view *trigger_state = (s_trigger_state_view *)((byte *)weapon
						+ (long)offsetof(s_weapon_firing_view, triggers) + trigger_index * (long)sizeof(s_trigger_state_view));
					s_weapon_trigger_definition *trigger = &definition->triggers[trigger_index];
					long barrel_index = trigger->first_barrel_index;
					if (PIN(barrel_index, 0, definition->barrel_count - 1) == barrel_index)
					{
						// The separate weapon lookup also matches the original's code.
						s_barrel_state_view *barrel_state = (s_barrel_state_view *)((byte *)control_object_as_unit(weapon_index)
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
						if ((trigger_state->flags_low & k_trigger_requesting_fire) && trigger->first_barrel_index != NONE &&
							definition->barrels[trigger->first_barrel_index].projectile_mode == _weapon_projectile_local)
						{
							result->trigger_active[hand][trigger_index] = true;
							// The PC version keeps back the target of a player with a mouse, unless the shot tracks it.
							PORT_IF(shot_target_is_sent(unit->controlling_player,
								&definition->barrels[trigger->first_barrel_index], source))
							result->send_aim_target = true;
						}
						break;
					}
				}
			}
		}
	}

	// Both hands use the same target. Resolve it once after checking all the triggers.
	if (result->send_aim_target)
		SEND_SHOT_TARGET(unit->controlling_player, source, &result->aim_target);
}

// Packs the player's action and the unit's weapon activity into a simulation control packet.
// The unit supplies the weapon slots and zoom unless the player requests a change.
// The requested slots take effect only if the request names the current version of the unit's inventory.
// If both hands select the same weapon slot, the secondary choice is cleared.
// Reading the weapons clears pending dry fire flags on the first barrel of each trigger.
// The action's fields from target_object_index through targeting_weights have the layout of an
// s_object_aim_target and are passed on as one.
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
		output->buttons |= k_packet_crouch;
	else
		output->low_buttons &= ~k_packet_crouch;
	if (input->buttons & k_control_jump)
		output->buttons |= k_packet_jump;
	else
		output->low_buttons &= ~k_packet_jump;
	if (input->buttons & k_control_boost)
		output->buttons |= k_packet_boost;
	else
		output->low_buttons &= ~k_packet_boost;
	if (input->buttons & k_control_lower_weapon)
		output->buttons |= k_packet_lower_weapon;
	else
		output->low_buttons &= ~k_packet_lower_weapon;

	// A stale weapon request leaves the current loadout in place.
	if (object_index != NONE)
	{
		s_unit_record *object = control_object_as_unit(object_index);
		output->weapons.bits = object->weapon_set;
		output->zoom_level = object->current_zoom_level;
		output->shows_on_motion_sensor = motion_sensor_object_moving(object_index);
	}
	else
	{
		output->weapons.identifier = NONE;
		output->weapons.primary_index = NONE;
		output->weapons.secondary_index = NONE;
		output->zoom_level = NONE;
	}
	if (input->weapon_set_identifier == output->weapons.identifier)
		output->weapons.bits = input->desired_weapons.bits;
	if (input->desired_zoom_level != NONE)
		output->zoom_level = input->desired_zoom_level;
	if (output->weapons.primary_index != NONE && output->weapons.primary_index == output->weapons.secondary_index)
		output->weapons.secondary_index = NONE;
	simulation_control_read_weapon_triggers(object_index, (s_object_aim_target *)&input->target_object_index, output);
}

// Rebuilds an actor's unit controls from a simulation control packet.
// The actor uses the same direction for facing, aiming and looking and receives no vertical throttle.
// The actor ignores dry fire and motion sensor flags.
// @retail 0x82740
void simulation_control_to_actor_state(const s_simulation_control_packet *input, s_unit_control_input *state)
{
	unit_control_state_set_defaults(state);
	vector3f *direction = &state->target_direction;
	unrounded_real pitch_cos = (unrounded_real)cos(input->facing_pitch);
	direction->i = pitch_cos * (unrounded_real)cos(input->facing_yaw);
	direction->j = pitch_cos * (unrounded_real)sin(input->facing_yaw);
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
		long entity_identifier = input->aim_target.entity_identifier;
		if (entity_identifier != NONE)
		{
			long object_index = simulation_entity_get_object(entity_identifier);
			if (object_index != NONE)
			{
				state->aim_target.target_object_index = object_index;
				state->aim_target.target_marker_index = input->aim_target.marker_index;
				state->aim_target.primary_aim_strength = input->aim_target.primary_strength;
				state->aim_target.secondary_aim_strength = input->aim_target.secondary_strength;
			}
		}
	}
}

// Corrects an object to the position and motion that the player's machine reported. The report applies to the
// player's living unit or the vehicle it drives, and the object must have no parent. As motion from the
// controlling player it is dropped if the position is too far off.
// @retail 0x82980
void simulation_player_apply_motion(long player_index, s_player_object_motion *motion)
{
	long object_index = simulation_entity_get_object(motion->entity_identifier);
	if (object_index != NONE)
	{
		s_unit_record *object = control_object_as_unit(object_index);
		if ((1 << object->signed_object_type) & k_object_unit_mask)
		{
			if (((object->controlling_player == player_index && !TEST_FIELD_BIT(object->body_depleted)) ||
				(object->driver_index != NONE && control_object_as_unit(object->driver_index)->controlling_player == player_index)) &&
				object->parent_index == NONE)
			{
				// The order of the axes and the volatile reads match the original's code. The correction takes
				// forward first, then up.
				const vector3f *axes[2] = { &motion->up, &motion->forward };
				const vector3f *angular = &motion->angular_velocity;
				const vector3f *linear = &motion->linear_velocity;
				const point3f *position = &motion->position;
				long selection = simulation_object_choose_correction(object_index, _motion_from_controlling_player, position);
				simulation_object_correct_motion(selection, object_index, linear, _motion_from_controlling_player,
					position, *(const vector3f *volatile *)&axes[1], *(const vector3f *volatile *)&axes[0], angular);
			}
		}
	}
}

// @flags /O2 /arch:SSE /Gr
/* Control packets carry movement, aim and weapon activity for players and actors.
   A separate motion update carries the position, orientation and velocities of the player's
   unit or the vehicle it drives. */

#include "weapons.h"
#include "object_kinds.h"
#include "simulation_control.h"
#include "unit_control_input.h"
#include "player_action.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "mouse_aim.h"
#include <string.h>

#include "simulation_control_packets.h"
#include "unit_weapon_queries.h"
#include "unit_object_type.h"
#include "simulation_entity_create.h"
#include "object_attachment.h"
#include "object_queries.h"
#include "simulation_objects.h"
#include "radar_blips.h"
#include "simulation_control_from_actor.h"
#include "player_lifecycle.h"
#include "simulation_entity_object.h"
#include "simulation_object_correction_choice.h"
#include "simulation_object_motion.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

struct s_control_unit_view
{
	byte unknown000[0xc];
	long next;
	long child;
	long parent;
	byte unknown018[0xaa - 0x18];
	char type;
	byte unknown0ab[0x10a - 0xab];
	struct { word bit0 : 1; word bit1 : 1; word body_depleted : 1; word unused : 13; } vitality_state;
	byte unknown10c[0x13c - 0x10c];
	long controller;
	byte unknown140[0x212 - 0x140];
	char weapon_slots[2];
	byte unknown214[4];
	long weapons[4];
	byte unknown228[0x248 - 0x228];
	long driver_index;
	long gunner_index;
};

struct s_control_unit_header_view
{
	byte unknown00[8];
	s_control_unit_view *object;
};

static inline s_control_unit_view *control_unit_get(long object_index)
{
	return ((s_control_unit_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Follow the attachments to the root unit. Only its gunner gets the root's two weapons.
   For any other rider the caller's weapon slots stay unchanged. */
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
			index = control_unit_get(root)->parent;
		} while (index != NONE);
		if (root != NONE)
		{
			s_control_unit_view *unit = control_unit_get(root);
			if (((1 << unit->type) & k_object_unit_mask) && unit->gunner_index == object_index)
			{
				weapons[0] = unit_inventory_weapon_index(root, unit->weapon_slots[0]);
				weapons[1] = unit_inventory_weapon_index(root, control_unit_get(root)->weapon_slots[1]);
			}
		}
	}
}

static __forceinline long object_query_weapon(s_control_unit_view *unit, short slot)
{
	long result = NONE;
	if (slot != NONE)
		result = unit->weapons[slot];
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
			index = control_unit_get(root)->parent;
		} while (index != NONE);
		if (root != NONE)
		{
			for (long child = control_unit_get(root)->child; child != NONE; )
			{
				s_control_unit_view *unit = control_unit_get(child);
				if (((1 << unit->type) & k_object_unit_mask) && unit->gunner_index != NONE && unit_get_last_gunner(child) == object_index)
				{
					if (weapons[0] == NONE)
						weapons[0] = object_query_weapon(control_unit_get(child), control_unit_get(child)->weapon_slots[0]);
					if (weapons[1] == NONE)
						weapons[1] = object_query_weapon(control_unit_get(child), control_unit_get(child)->weapon_slots[1]);
				}
				child = unit->next;
			}
		}
	}
}

struct s_player_object_motion
{
	long object_index;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear;
	vector3f angular;
};

/* Each entry in g_player_records spans 0x21c bytes. */
struct s_controlled_unit_player_view
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* A driver sends the vehicle's motion. Other riders send no motion of their own.
   On success, object_index holds the simulation entity for the moving unit or vehicle.
   The result stays untouched if the player has no eligible unit or the unit has no received entity. */
// @retail 0x828b0
bool simulation_player_get_motion(long player_index, s_player_object_motion *result)
{
	s_controlled_unit_player_view *player = (s_controlled_unit_player_view *)g_player_records->data + (player_index & 0xffff);
	bool valid = false;
	if (player->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		s_control_unit_view *unit = control_unit_get(unit_index);
		if (unit->parent != NONE)
		{
			s_control_unit_view *object = control_unit_get(unit->parent);
			if (!((1 << object->type) & k_object_unit_mask) || unit_index != object->driver_index)
				goto return_validity;
			unit_index = unit->parent;
		}
		if (unit_index != NONE)
		{
			long mapped = simulation_object_get_received_entity(unit_index);
			if (mapped != NONE)
			{
				memset(result, 0, sizeof(*result));
				result->object_index = mapped;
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

struct s_object_relevance_source;
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_aim_target_result *result);

struct s_weapon_trigger_view
{
 byte unknown00[8];
 short barrel;
 byte unknown0a[2];
 short mode;
 byte unknown0e[0x40 - 0xe];
};

struct s_weapon_definition_view
{
 byte unknown00[0x2c8];
 long trigger_count;
 s_weapon_trigger_view *triggers;
 long barrel_count;
 byte *barrels;
};

// Each hand has two trigger flags for held or charging weapons. The packet reports a dry fire
// once per hand, even if both triggers share a barrel.
// @retail 0x82d20
void simulation_control_read_weapon_triggers(long object_index, s_object_relevance_source *source, s_weapon_activity_result *result)
{
 result->relevance.entity_identifier = NONE;
 result->relevance.marker_index = NONE;
 result->relevance.primary_strength = 0.0f;
 result->relevance.secondary_strength = 0.0f;
 result->active[0][0] = false;
 result->active[0][1] = false;
 result->active[1][0] = false;
 result->active[1][1] = false;
 result->consumed[0] = false;
 result->consumed[1] = false;
 result->update_relevance = false;
 if (object_index == NONE)
  return;
 long weapons[2];
 s_control_unit_view *unit = control_unit_get(object_index);
 weapons[0] = object_query_weapon(unit, unit->weapon_slots[0]);
 weapons[1] = object_query_weapon(control_unit_get(object_index), control_unit_get(object_index)->weapon_slots[1]);
 // A weapon in either hand takes precedence over the vehicle and its mounted turrets.
 if (weapons[0] == NONE && weapons[1] == NONE)
 {
  gunner_get_vehicle_weapons(object_index, weapons);
  if (weapons[0] == NONE && weapons[1] == NONE)
   gunner_get_mounted_turret_weapons(object_index, weapons);
 }
 for (long hand = 0; hand < 2; hand++)
 {
  long weapon_index = weapons[hand];
  if (weapon_index != NONE)
  {
   byte *weapon = (byte *)control_unit_get(weapon_index);
   s_weapon_definition_view *definition = (s_weapon_definition_view *)g_tag_instances[*(dword *)weapon & 0xffff].bytes;
   if (definition->trigger_count > 0)
   {
    for (long trigger_index = 0; trigger_index < definition->trigger_count; trigger_index++)
    {
     byte *trigger_state = weapon + 0x20c + trigger_index * 0xc;
     s_weapon_trigger_view *trigger = &definition->triggers[trigger_index];
     long barrel = trigger->barrel;
     if (PIN(barrel, 0, definition->barrel_count - 1) == barrel)
     {
      byte *state = (byte *)control_unit_get(weapon_index) + 0x1a4 + barrel * 0x34;
      word flags = *(word *)(state + 4);
      // Bit 7 stays set until a control packet picks up the barrel's dry fire.
      if (flags & 0x80)
      {
       *(word *)(state + 4) = flags & 0xff7f;
       result->consumed[hand] = true;
      }
     }
     switch (trigger->mode)
     {
     case 2:
      // A trigger counts as active both while charging (1) and at full charge (2).
      if (*trigger_state == _trigger_charging || *trigger_state == _trigger_charged)
       result->active[hand][trigger_index] = true;
      break;
     case 1:
      // In distributed games, barrel mode 1 creates projectiles locally without a fire event.
      // A fire request in this mode includes the aim target only if it maps to an entity.
      if ((trigger_state[4] & 0x20) && trigger->barrel != NONE &&
       *(short *)(definition->barrels + trigger->barrel * 0xec + 0x34) == 1)
      {
       result->active[hand][trigger_index] = true;
#if GAME_BUILD
       if (shot_target_is_sent(unit->controller, definition->barrels + trigger->barrel * 0xec, source))
#endif
       result->update_relevance = true;
      }
      break;
     }
    }
   }
  }
 }
 if (result->update_relevance)
#if GAME_BUILD
  send_shot_target(unit->controller, source, &result->relevance);
#else
  simulation_aim_target_to_entity(source, &result->relevance);
#endif
}

// The unit supplies the current weapon slots and zoom unless the player requests a change.
// A weapon choice must match the unit's weapon set, and the two hands cannot use the same slot.
// @retail 0x823d0
void simulation_control_from_player_action(s_weapon_activity_result *output, const byte *input_data, long object_index)
{
 const s_player_action *input = (const s_player_action *)input_data;
 memset(output, 0, 0x34);
 output->facing_yaw_bits = input->facing_yaw_bits;
 output->facing_pitch_bits = input->facing_pitch_bits;
 output->throttle_i_bits = input->throttle_i_bits;
 output->throttle_j_bits = input->throttle_j_bits;
 // Crouch and jump keep bits 0 and 1. Action bits 11 and 14 occupy packet bits 2 and 3.
 if (input->buttons & 1) *(word *)((byte *)output + 0x10) |= 1; else output->low_buttons &= ~1;
 if (input->buttons & 2) *(word *)((byte *)output + 0x10) |= 2; else output->low_buttons &= ~2;
 if (input->buttons & 0x800) *(word *)((byte *)output + 0x10) |= 4; else output->low_buttons &= ~4;
 if (input->buttons & 0x4000) *(word *)((byte *)output + 0x10) |= 8; else output->low_buttons &= ~8;
 if (object_index != NONE)
 {
  s_unit_record *object = (s_unit_record *)control_unit_get(object_index);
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

#include <math.h>

void simulation_aim_target_to_object(const s_aim_target_result *source, s_object_relevance_source *result);

// The actor uses the same transmitted direction for facing, aiming and looking.
// The packet carries no vertical throttle, so the unit receives zero on that axis.
// @retail 0x82740
void simulation_control_to_actor_state(const s_weapon_activity_result *input, s_unit_control_input *state)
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
 if (input->low_buttons & 1) state->buttons |= 1; else state->buttons &= ~1;
 if (input->low_buttons & 2) state->buttons |= 2; else state->buttons &= ~2;
 if (input->low_buttons & 4) state->buttons |= 0x800; else state->buttons &= ~0x800;
 if (input->low_buttons & 8) state->buttons |= 0x4000; else state->buttons &= ~0x4000;
 state->weapons.bits = input->weapons.bits;
 state->magnification_step = input->zoom_level;
 if (input->trigger_flags[0]) state->buttons |= 0x40000; else state->buttons &= ~0x40000;
 if (input->trigger_flags[1]) state->buttons |= 0x80000; else state->buttons &= ~0x80000;
 if (input->trigger_flags[2]) state->buttons |= 0x800000; else state->buttons &= ~0x800000;
 if (input->trigger_flags[3]) state->buttons |= 0x1000000; else state->buttons &= ~0x1000000;
 // A target needs a positive aim weight and a local object for the received entity.
 if (input->relevance.primary_strength > 0.0f || input->relevance.secondary_strength > 0.0f)
 {
  long index = input->relevance.entity_identifier;
  if (index != NONE)
  {
   long object = simulation_entity_get_object(index);
   if (object != NONE)
   {
    state->tail.target_object_index = object;
    state->tail.target_marker_index = input->relevance.marker_index;
    state->tail.primary_aim_strength = input->relevance.primary_strength;
    state->tail.secondary_aim_strength = input->relevance.secondary_strength;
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
  s_control_unit_view *object = control_unit_get(object_index);
  if ((1 << object->type) & k_object_unit_mask)
  {
   if (((object->controller == player_index && !TEST_FIELD_BIT(object->vitality_state.body_depleted)) ||
    (object->driver_index != NONE && control_unit_get(object->driver_index)->controller == player_index)) &&
    object->parent == NONE)
   {
    // The order of the axes and the volatile reads match the original's code.
    const vector3f *axes[2] = { &motion->up, &motion->forward };
    const vector3f *angular = &motion->angular;
    const vector3f *linear = &motion->linear;
    const point3f *position = &motion->position;
    long selection = simulation_object_choose_correction(object_index, 2, position);
    simulation_object_correct_motion(selection, object_index, linear, 2, position, *(const vector3f *volatile *)&axes[1], *(const vector3f *volatile *)&axes[0], angular);
   }
  }
 }
}

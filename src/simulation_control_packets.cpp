// @flags /O2 /arch:SSE /Gr
/* Control packets carry movement, aim and weapon activity for players and actors.
   A separate motion update carries the position, orientation and velocities of the player's
   unit or the vehicle it drives. */

#include "base_definitions.h"
#include "globals.h"
#include "mouse_aim.h"
#include <string.h>

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* For a vehicle, occupant is the unit that steers and driver is the unit that controls the weapons. */
struct s_control_unit_view
{
	byte unknown000[0xc];
	long next;
	long child;
	long parent;
	byte unknown018[0xaa - 0x18];
	char type;
	byte unknown0ab[0x10a - 0xab];
	struct { word bit0 : 1; word bit1 : 1; word is_body_depleted : 1; word unused : 13; } vitality_state;
	byte unknown10c[0x13c - 0x10c];
	long controller;
	byte unknown140[0x212 - 0x140];
	char weapon_slots[2];
	byte unknown214[4];
	long weapons[4];
	byte unknown228[0x248 - 0x228];
	long occupant;
	long driver;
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

long unit_inventory_weapon_index(long unit_index, short weapon_index);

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
			if (((1 << unit->type) & 3) && unit->driver == object_index)
			{
				weapons[0] = unit_inventory_weapon_index(root, unit->weapon_slots[0]);
				weapons[1] = unit_inventory_weapon_index(root, control_unit_get(root)->weapon_slots[1]);
			}
		}
	}
}

long unit_get_last_gunner(long unit_index);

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
				if (((1 << unit->type) & 3) && unit->driver != NONE && unit_get_last_gunner(child) == object_index)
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

point3f *object_get_world_position(long object_index, point3f *result);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
void object_root_read_velocities(long object_index, vector3f *linear, vector3f *angular);
long simulation_object_get_received_entity(long index);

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
			if (!((1 << object->type) & 3) || unit_index != object->occupant)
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
struct s_object_relevance_result
{
 real first;
 real second;
 long object_index;
 long identifier;
};
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_object_relevance_result *result);

// The first 24 bytes hold facing, throttle, buttons, the weapon set and zoom.
// The rest carries two triggers per hand, an optional aim target, dry fires and motion sensor activity.
struct s_weapon_activity_result
{
 byte unknown00[0x18];
 bool active[2][2];
 bool update_relevance;
 byte unknown1d[3];
 s_object_relevance_result relevance;
 bool consumed[2];
};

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
 result->relevance.object_index = NONE;
 result->relevance.identifier = NONE;
 result->relevance.first = 0.0f;
 result->relevance.second = 0.0f;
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
      if (*trigger_state == 1 || *trigger_state == 2)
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
       if (shot_target_is_sent(control_unit_get(object_index)->controller, definition->barrels + trigger->barrel * 0xec))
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
  simulation_aim_target_to_entity(source, &result->relevance);
}

bool motion_sensor_object_moving(long object_index);

// The unit supplies the current weapon slots and zoom unless the player requests a change.
// A weapon choice must match the unit's weapon set, and the two hands cannot use the same slot.
// @retail 0x823d0
void simulation_control_from_player_action(s_weapon_activity_result *output, const byte *input, long object_index)
{
 byte *result = (byte *)output;
 memset(output, 0, 0x34);
 *(long *)(result + 0) = *(const long *)(input + 4);
 *(long *)(result + 4) = *(const long *)(input + 8);
 *(long *)(result + 8) = *(const long *)(input + 0xc);
 *(long *)(result + 0xc) = *(const long *)(input + 0x10);
 // Crouch and jump keep bits 0 and 1. Action bits 11 and 14 occupy packet bits 2 and 3.
 if (*(const dword *)input & 1) *(word *)(result + 0x10) |= 1; else result[0x10] &= ~1;
 if (*(const dword *)input & 2) *(word *)(result + 0x10) |= 2; else result[0x10] &= ~2;
 if (*(const dword *)input & 0x800) *(word *)(result + 0x10) |= 4; else result[0x10] &= ~4;
 if (*(const dword *)input & 0x4000) *(word *)(result + 0x10) |= 8; else result[0x10] &= ~8;
 if (object_index != NONE)
 {
  byte *object = (byte *)control_unit_get(object_index);
  *(long *)(result + 0x12) = *(long *)(object + 0x210);
  *(short *)(result + 0x16) = *(signed char *)(object + 0x240);
  result[0x32] = motion_sensor_object_moving(object_index);
 }
 else
 {
  *(short *)(result + 0x12) = NONE;
  *(char *)(result + 0x14) = NONE;
  *(char *)(result + 0x15) = NONE;
  *(short *)(result + 0x16) = NONE;
 }
 if (*(const short *)(input + 0x1e) == *(short *)(result + 0x12))
  *(long *)(result + 0x12) = *(const long *)(input + 0x1e);
 if (*(const short *)(input + 0x24) != NONE)
  *(short *)(result + 0x16) = *(const short *)(input + 0x24);
 if (*(char *)(result + 0x14) != NONE && result[0x14] == result[0x15])
  *(char *)(result + 0x15) = NONE;
 simulation_control_read_weapon_triggers(object_index, (s_object_relevance_source *)(input + 0x34), output);
}

#include <math.h>

void simulation_control_from_actor_state(const byte *input, s_weapon_activity_result *output, long object_index);

struct s_player_action;
void player_action_initialize(s_player_action *action);
void simulation_aim_target_to_object(const s_object_relevance_result *source, s_object_relevance_source *result);

struct s_unit_control_input;
void unit_control_state_set_defaults(s_unit_control_input *state);
long simulation_entity_get_object(long index);

// The actor uses the same transmitted direction for facing, aiming and looking.
// The packet carries no vertical throttle, so the unit receives zero on that axis.
// @retail 0x82740
void simulation_control_to_actor_state(const s_weapon_activity_result *input, s_unit_control_input *state)
{
 unit_control_state_set_defaults(state);
 const byte *source = (const byte *)input;
 byte *result = (byte *)state;
 vector3f *direction = (vector3f *)(result + 0x34);
#if GAME_BUILD
 // The PC version keeps the cosines and sine in double precision through the horizontal products.
 double pitch_cos = cos(*(const real *)(source + 4));
 direction->i = (real)(cos(*(const real *)source) * pitch_cos);
 direction->j = (real)(sin(*(const real *)source) * pitch_cos);
#else
 real pitch_cos = (real)cos(*(const real *)(source + 4));
 direction->i = pitch_cos * (real)cos(*(const real *)source);
 direction->j = pitch_cos * (real)sin(*(const real *)source);
#endif
 direction->k = (real)sin(*(const real *)(source + 4));
 *(vector3f *)(result + 0x28) = *(vector3f *)(result + 0x34);
 *(vector3f *)(result + 0x40) = *(vector3f *)(result + 0x34);
 *(long *)(result + 0x14) = *(const long *)(source + 8);
 *(long *)(result + 0x18) = *(const long *)(source + 0xc);
 *(real *)(result + 0x1c) = 0.0f;
 if (source[0x10] & 1) *(dword *)(result + 0x10) |= 1; else *(dword *)(result + 0x10) &= ~1;
 if (source[0x10] & 2) *(dword *)(result + 0x10) |= 2; else *(dword *)(result + 0x10) &= ~2;
 if (source[0x10] & 4) *(dword *)(result + 0x10) |= 0x800; else *(dword *)(result + 0x10) &= ~0x800;
 if (source[0x10] & 8) *(dword *)(result + 0x10) |= 0x4000; else *(dword *)(result + 0x10) &= ~0x4000;
 *(long *)(result + 6) = *(const long *)(source + 0x12);
 *(short *)(result + 0xc) = *(const short *)(source + 0x16);
 if (source[0x18]) *(dword *)(result + 0x10) |= 0x40000; else *(dword *)(result + 0x10) &= ~0x40000;
 if (source[0x19]) *(dword *)(result + 0x10) |= 0x80000; else *(dword *)(result + 0x10) &= ~0x80000;
 if (source[0x1a]) *(dword *)(result + 0x10) |= 0x800000; else *(dword *)(result + 0x10) &= ~0x800000;
 if (source[0x1b]) *(dword *)(result + 0x10) |= 0x1000000; else *(dword *)(result + 0x10) &= ~0x1000000;
 // A target needs a positive aim weight and a local object for the received entity.
 if (input->relevance.first > 0.0f || input->relevance.second > 0.0f)
 {
  long index = input->relevance.object_index;
  if (index != NONE)
  {
   long object = simulation_entity_get_object(index);
   if (object != NONE)
   {
    *(long *)(result + 0x58) = object;
    *(long *)(result + 0x5c) = input->relevance.identifier;
    *(real *)(result + 0x74) = input->relevance.first;
    *(real *)(result + 0x78) = input->relevance.second;
   }
  }
 }
}

long __stdcall simulation_object_choose_correction(long object_index, long mode, const point3f *position);
void simulation_object_correct_motion(long selection, long object_index, const vector3f *linear, long mode,
 const point3f *position, const vector3f *forward, const vector3f *up, const vector3f *angular);

// The update applies to the player's living unit or the vehicle it drives. The object must have
// no parent. Mode 2 identifies motion from the player's machine and rejects large position errors.
// @retail 0x82980
void simulation_player_apply_motion(long player_index, s_player_object_motion *motion)
{
 long object_index = simulation_entity_get_object(motion->object_index);
 if (object_index != NONE)
 {
  s_control_unit_view *object = control_unit_get(object_index);
  if ((1 << object->type) & 3)
  {
   if (((object->controller == player_index && !TEST_FIELD_BIT(object->vitality_state.is_body_depleted)) ||
    (object->occupant != NONE && control_unit_get(object->occupant)->controller == player_index)) &&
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

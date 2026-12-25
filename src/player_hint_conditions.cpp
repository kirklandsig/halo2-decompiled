// @flags /O2 /arch:SSE /Gr
/* The conditions of the 32 control hints: when each may be shown to a local player, and when the player has
   done what it asks for. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include <string.h>
#include "units.h"
#include "object_tag_definitions.h"
#include <xmmintrin.h>

#include "player_hint_conditions.h"
#include "player_hint_state.h"
#include "local_player_lookup.h"
#include "player_hints.h"
#include "weapons.h"
#include "simulation_entity_create.h"
#include "unit_object_type.h"
#include "unit_weapon_queries.h"
#include "vehicles.h"
#include "game_engine_state_queries.h"
#include "cutscene_state.h"
#include "radar_blips.h"
#include "game_engine_scoreboard.h"
#include "object_queries.h"

inline s_player_hint_definition *entry_420_get(long index)
{
	s_player_hint_definition *result = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
		result = &table->entries[index];
	return result;
}

#include "input_gamepads.h"
#include <math.h>

struct s_weapon_status_magazine
{
 bool active;
 bool idle;
 short loaded_round_count;
 short magazine_capacity;
 short reserve_round_count;
 short reserve_capacity;
};

struct s_weapon_status
{
 real heat;
 real battery_used_fraction;
 bool flag8;
 bool flag9;
 byte unknown0a[2];
 real fraction;
 bool charging;
 bool target_available;
 bool target_charging;
 bool target_ready;
 real target_fraction;
 point3f target_position;
 short magazine_count;
 s_weapon_status_magazine magazines[2];
};

/* the angle turned from the previous one, within half a turn either way */
PRIVATE __forceinline real player_hint_angle_delta(real angle, real previous)
{
 real delta = angle - previous;
 if (delta > 3.1415927410125732f) delta -= 6.2831854820251465f;
 if (delta < -3.1415927410125732f) delta += 6.2831854820251465f;
 return delta;
}

bool voice_port_can_talk(long port);

struct s_unit_child_iterator
{
 long object_index;
 long unit_index;
 short seat_index;
 long next_index;
};

/* Each object header points to its object at offset eight. Both lookups are macros to match
   the original code. */
#define player_hint_get_unit(object_index, headers) \
 (*(byte **)((headers) + ((object_index) & 0xffff) * 12 + 8))

/* the weapon in the player's main hand (slot 0) or other hand (slot 1), or -1 */
#define player_hint_get_weapon(player, slot, headers) \
 unit_inventory_weapon_index((player)->unit_index, *(signed char *)(player_hint_get_unit((player)->unit_index, (headers)) + 0x212 + (slot)))

// Tests whether the hint applies to the local player's unit. Bit 0 at +0x10 in the hint definition
// excludes multiplayer. Scripts request hints 0 and 31 for the light or camouflage button and 1 for
// crouching. Hints 3 and 19 never start.
// @retail 0x1e7ab0
bool player_hint_can_start(long local_index, long type)
{
 s_player_hint_state *state = &g_player_hint_globals->signed_in_players[local_index];
 byte *data = (byte *)state;
 bool result = false;
 long player_index = player_get_index(local_index);
 s_player_hint_definition *entry = player_hint_get_definition(type);
 if (player_index != NONE && entry &&
  (!(entry->flags & 1) || g_current_game->game_type != 2))
 {
  s_player_datum *player = PLAYER_DATUM_AT(player_index);
  long unit_index = player->unit_index;
  if (unit_index != NONE)
  {
   s_unit_record *unit = (s_unit_record *)player_hint_get_unit(unit_index, g_object_headers->data);
   switch (type)
   {
   /* Hints 10 and 11 cover looking and driving in a vehicle, 12 and 13 looking and walking on foot.
      When one of these hints qualifies and is not current, its first goal test needs a new baseline. */
   case 10:
    if (!cutscene_is_playing() && unit->parent_seat_index != NONE && unit->parent_index != NONE && player_is_driving_vehicle_type(unit_index, NONE, true))
    { result = true; if (*(long *)(data + 0x80) != 10) data[0x1a0] = false; }
    break;
   case 11:
    if (!cutscene_is_playing() && unit->parent_seat_index != NONE && unit->parent_index != NONE && player_is_driving_vehicle_type(unit_index, NONE, true))
    { result = true; if (*(long *)(data + 0x80) != 11) data[0x1a0] = false; }
    break;
   case 12:
    if (!cutscene_is_playing() && unit->parent_index == NONE)
    { result = true; if (*(long *)(data + 0x80) != 12) data[0x1a0] = false; }
    break;
   case 13:
    if (!cutscene_is_playing() && unit->parent_index == NONE)
    { result = true; if (*(long *)(data + 0x80) != 13) data[0x1a0] = false; }
    break;
   /* Prompt the player to stop zooming only while the zoom hint (16) has no progress. */
   case 14:
    if (player_hint_get_progress(local_index, 16) == 0 && unit_current_magnification_step(unit_index) != NONE) result = true;
    break;
   /* Looking to both sides follows the basic on-foot look hint. */
   case 2:
    if (!cutscene_is_playing() && player_hint_is_complete(local_index, 12) && unit->parent_index == NONE)
    { result = true; if (*(long *)(data + 0x80) != 2) data[0x1a0] = false; }
    break;
   case 4: /* in a seat that neither steers, fires nor boards, of a vehicle without a driver */
    if (!cutscene_is_playing())
    {
     long parent = unit->parent_index;
     if (parent != NONE)
     {
      short seat = unit->parent_seat_index;
      if (seat != NONE)
      {
       s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[((s_object_common_datum *)player_hint_get_unit(parent, g_object_headers->data))->definition_index & 0xffff].bytes;
       s_unit_seat_definition const *seat_data = &((s_unit_seat_definition const *)definition->unit.seats.address)[seat];
       if (!((bool)seat_data->flags.can_steer) && !((bool)seat_data->flags.controls_weapon) && !((bool)seat_data->flags.is_boarding_seat))
       {
        s_unit_child_iterator iterator;
        attached_unit_iterator_begin(parent, &iterator);
        bool blocked = false;
        while (attached_unit_iterator_next(&iterator))
        {
         if (iterator.seat_index != NONE && iterator.unit_index != unit_index &&
          ((bool)((s_unit_seat_definition const *)definition->unit.seats.address)[iterator.seat_index].flags.can_steer))
         { blocked = true; break; }
        }
        if (!blocked) result = true;
       }
      }
     }
    }
    break;
   /* The weapon kill hint (15) precedes the melee kill hint (18). A recent grenade pickup
      enables the grenade kill hint (17) outside a seat. */
   case 15:
    if (player_hint_get_weapon(player, false, g_object_headers->data) != NONE && !motion_sensor_enemy_nearby(local_index)) result = true;
    break;
   case 18:
    if (player_hint_get_weapon(player, false, g_object_headers->data) != NONE && !motion_sensor_enemy_nearby(local_index) && player_hint_is_complete(local_index, 15)) result = true;
    break;
   case 0: result = (state->pending_hint_flags & 1) != 0; break;
   case 1: result = ((state->pending_hint_flags >> 1) & 1) != 0; break;
   case 31: result = ((state->pending_hint_flags >> 2) & 1) != 0; break;
   case 17: if (state->grenade_pickup_ticks > 0 && unit->parent_seat_index == NONE) result = true; break;
   /* The team chat hint needs a recent talker and a port that can transmit. */
   case 30:
    if (g_current_game->game_type == 2 && game_engine_is_team_game() && voice_get_recent_talker(local_index) != NONE)
    {
     long gamepad = player->controller_index;
     if (gamepad != NONE && voice_port_can_talk(gamepad)) result = true;
    }
    break;
   case 16:
    if (!motion_sensor_enemy_nearby(local_index) && player_hint_get_weapon(player, false, g_object_headers->data) != NONE &&
     player_hint_get_weapon(player, true, g_object_headers->data) == NONE && weapon_has_zoom(player_hint_get_weapon(player, false, g_object_headers->data)) &&
     weapon_get_next_zoom_level(player_hint_get_weapon(player, false, g_object_headers->data), 0) != NONE)
    { result = true; if (*(long *)(data + 0x80) != 16) data[0x1a0] = false; }
    break;
   /* Hint 20 prompts boarding an enemy vehicle. Hint 23 prompts a reload at half a magazine
      or less with spare ammunition. Hint 9 prompts firing the second weapon. */
   case 20:
    if (motion_sensor_enemy_vehicle_outside_front_cone(local_index) && unit->parent_seat_index == NONE) result = true;
    break;
   case 23:
    if (!motion_sensor_enemy_nearby(local_index) && player_hint_get_weapon(player, false, g_object_headers->data) != NONE)
    {
     s_weapon_status status;
     weapon_get_status(player_hint_get_weapon(player, false, g_object_headers->data), &status);
     if (status.magazine_count > 0 && status.magazines[0].magazine_capacity != 0 &&
      status.magazines[0].loaded_round_count * 2 <= status.magazines[0].magazine_capacity &&
      status.magazines[0].reserve_capacity != 0 && status.magazines[0].reserve_round_count > 0) result = true;
    }
    break;
   case 9:
    if (player_hint_get_weapon(player, true, g_object_headers->data) != NONE && weapon_has_ammunition(player_hint_get_weapon(player, true, g_object_headers->data))) result = true;
    break;
   /* Hints 24 through 29 teach controls specific to each vehicle type. */
   case 25:
   case 28: if (player_is_driving_vehicle_type(unit_index, 3, false)) result = true; break;
   case 24: if (player_is_driving_vehicle_type(unit_index, 1, false)) result = true; break;
   case 26:
   case 27:
   case 29: if (player_is_driving_vehicle_type(unit_index, 4, false)) result = true; break;
   /* Both shield recharge hints can start below a quarter shield. Hint 21 also requires bit 9. */
   case 22:
    if (unit->shield_vitality < 0.25f || (*(long *)(data + 0x80) == 22 && player_hint_is_complete(local_index, 21))) result = true;
    break;
   case 21:
    if ((bool)(((dword)unit->vitality_flags_word >> 9) & 1))
     if (unit->shield_vitality < 0.25f || *(long *)(data + 0x80) == 21) result = true;
    break;
   /* Using a device (5), entering a vehicle (6) and picking up a weapon (7) require at least three
      releases at the same target. Taking a second weapon (8) requires three recent switch requests. */
   case 5:
    if (*(word *)(data + 0x140) == 3 && *(word *)(data + 0x148) >= 3) result = true;
    break;
   case 6:
    if (*(word *)(data + 0x140) == 5 && *(word *)(data + 0x148) >= 3)
    {
     byte *target = (byte *)object_try_get(state->interaction.object_index, k_object_vehicle_flag);
     if (target && *(short *)(g_tag_instances[*(long *)target & 0xffff].bytes + 0x21a) != 0) result = true;
    }
    break;
   case 7:
    if (*(word *)(data + 0x140) == 1 && ((*(word *)(data + 0x14c) & 1) || (*(word *)(data + 0x14c) & 2)) && *(word *)(data + 0x148) >= 3) result = true;
    break;
   case 8:
    if (*(word *)(data + 0x140) == 1 && (data[0x14c] & 12) && state->weapon_switch_count >= 3) result = true;
    break;
   case 3: break;
   case 19: break;

   }
  }
 }
 return result;
}

// Tests the player's action or recent events against the hint goal. A successful kill test clears its timer.
// A successful test for hint 0, 1 or 31 clears only that hint's pending script request.
// @retail 0x1e83c0
bool player_hint_has_met_goal(long local_index, long type)
{
 s_player_hint_state *state = &g_player_hint_globals->signed_in_players[local_index];
 byte *data = (byte *)state;
 bool result = false;
 long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
 if (player_index != NONE)
 {
  s_player_datum *player = PLAYER_DATUM_AT(player_index);
  long unit_index = player->unit_index;
  if (unit_index != NONE)
  {
   s_unit_record *unit = UNIT_RECORD_AT(unit_index);
   switch (type)
   {
   case 10: /* 10 and 12: turned the view by more than 10 degrees */
    if (*(long *)(data + 0x80) == 10)
    {
     if (!data[0x1a0])
     {
      *(point2f *)(data + 0x1a4) = *(point2f *)(data + 0x8c);
      state->initialized = true;
     }
     else
     {
      real yaw = *(real *)(data + 0x8c) - *(real *)(data + 0x1a4);
      real pitch = *(real *)(data + 0x90) - *(real *)(data + 0x1a8);
      if (yaw > 3.1415927410125732f) yaw -= 6.2831854820251465f;
      if (yaw < -3.1415927410125732f) yaw += 6.2831854820251465f;
      if (fabs(yaw) > 0.1745329201221466f || fabs(pitch) > 0.1745329201221466f) result = true;
     }
    }
    break;
   case 11: /* 11 and 13: moved by more than half a unit of length */
    if (*(long *)(data + 0x80) == 11)
    {
     if (!data[0x1a0])
     {
      object_get_world_position(unit_index, (point3f *)(data + 0x1a4));
      state->initialized = true;
     }
     else
     {
      point3f point;
      object_get_world_position(unit_index, &point);
      real x = *(real *)(data + 0x1a4) - point.x;
      real y = state->start_position.y - point.y;
      real z = state->start_position.z - point.z;
      if (z * z + y * y + x * x > 0.25f) result = true;
     }
    }
    break;
   case 12:
    if (*(long *)(data + 0x80) == 12)
    {
     if (!data[0x1a0])
     {
      *(point2f *)(data + 0x1a4) = *(point2f *)(data + 0x8c);
      state->initialized = true;
     }
     else
     {
      real yaw = *(real *)(data + 0x8c) - *(real *)(data + 0x1a4);
      real pitch = *(real *)(data + 0x90) - *(real *)(data + 0x1a8);
      if (yaw > 3.1415927410125732f) yaw -= 6.2831854820251465f;
      if (yaw < -3.1415927410125732f) yaw += 6.2831854820251465f;
      if (fabs(yaw) > 0.1745329201221466f || fabs(pitch) > 0.1745329201221466f) result = true;
     }
    }
    break;
   case 13:
    if (*(long *)(data + 0x80) == 13)
    {
     if (!data[0x1a0])
     {
      *(point3f *)(data + 0x1a4) = unit->position;
      state->initialized = true;
     }
     else
     {
      point3f point = unit->position;
      real x = *(real *)(data + 0x1a4) - point.x;
      real y = state->start_position.y - point.y;
      real z = state->start_position.z - point.z;
      if (z * z + y * y + x * x > 0.25f) result = true;
     }
    }
    break;
   case 14: if (unit_current_magnification_step(unit_index) == NONE) result = true; break;
   case 2: /* turned more than 20 degrees to each side of the start; +0x1ac and +0x1ad note which are done */
    if (*(long *)(data + 0x80) == 2)
    {
     if (!data[0x1a0])
     {
      data[0x1ac] = false; data[0x1ad] = false;
      *(real *)(data + 0x1a4) = *(real *)(data + 0x8c);
      state->initialized = true;
     }
     else
     {
      real delta = player_hint_angle_delta(*(real *)(data + 0x8c), *(real *)(data + 0x1a4));
      if (delta < -0.3490658402442932f) state->turned_negative = true;
      if (delta > 0.3490658402442932f) state->turned_positive = true;
      if (state->turned_positive && state->turned_negative) result = true;
     }
    }
    break;
   /* Hints 4, 6 and 20 count requests to leave (0x1d), enter (0x1c) or board (0x1f) a vehicle
      less than a second ago, regardless of the result. */
   case 4: if (player_request_is_recent(state->requests, _unit_request_vehicle_exit, g_game_time_globals->ticks_per_second)) result = true; break;
   case 15: if (state->weapon_kill_ticks > 0) { result = true; state->weapon_kill_ticks = 0; } break;
   case 18: if (state->melee_kill_ticks > 0) { result = true; state->melee_kill_ticks = 0; } break;
   case 0:
    if (data[0x88] & 4) { result = true; state->pending_hint_flags &= ~1; }
    break;
   case 1:
    if (data[0x88] & 1) { result = true; state->pending_hint_flags &= ~2; }
    break;
   case 31: if (data[0x88] & 4) { result = true; state->pending_hint_flags &= ~4; } break;   case 17: if (state->grenade_kill_ticks > 0) { result = true; state->grenade_kill_ticks = 0; } break;
   case 30:
    if (g_current_game->game_type == 2 && game_engine_is_team_game())
    {
     if (player->controller_index != NONE)
     {
      const s_input_controller_sample *input = input_current_buttons_and_sticks(player->controller_index_low);
      if (input && (((const byte *)input)[0x15] > 0 || ((const byte *)input)[0x18] > 0)) result = true;
     }
    }
    break;
   case 16: /* zoomed for more than half a second */
    if (*(long *)(data + 0x80) == 16)
    {
     if (!data[0x1a0]) { data[0x1a0] = true; *(long *)(data + 0x1a4) = 0; }
     else
     {
      if (unit_current_magnification_step(unit_index) != NONE) ++*(long *)(data + 0x1a4);
      else *(long *)(data + 0x1a4) = 0;
      if (state->zoom_ticks > g_game_time_globals->ticks_per_second / 2) result = true;
     }
    }
    break;
   case 20: if (player_request_is_recent(state->requests, _unit_request_vehicle_board, g_game_time_globals->ticks_per_second)) result = true; break;
   case 23:
    if (unit_inventory_weapon_index(player->unit_index, UNIT_RECORD_AT(player->unit_index)->weapon_slots[0]) != NONE)
    {
     s_weapon_status status;
     s_unit_record *current_unit = UNIT_RECORD_AT(player->unit_index);
     weapon_get_status(unit_inventory_weapon_index(player->unit_index, current_unit->weapon_slots[0]), &status);
     if (status.magazine_count > 0 && status.magazines[0].magazine_capacity != 0 &&
      status.magazines[0].loaded_round_count < status.magazines[0].magazine_capacity && (unit->input_button_bits & 0x10000000)) result = true;
    }
    break;
   case 9: if (*(dword *)(data + 0x88) & 0x200000) result = true; break;
   case 25: if (*(dword *)(data + 0x88) & 0x10000) result = true; break;
   case 29:
    if (player_is_driving_vehicle_type(unit_index, 4, false) && vehicle_is_performing_trick(unit->parent_index)) result = true;
    break;
   case 27: if (*(dword *)(data + 0x88) & 0x20000000) result = true; break;
   case 24: if (*(dword *)(data + 0x88) & 0x4000) result = true; break;
   case 26: if (*(dword *)(data + 0x88) & 0x800) result = true; break;
   case 28: if (*(dword *)(data + 0x88) & 0x800) result = true; break;
   case 21: if (unit->shield_vitality >= 0.9999f) result = true; break;
   case 22: if (unit->shield_vitality >= 0.9999f) result = true; break;
   case 5: if (state->device_use_ticks > 0) result = true; break;
   case 6: if (player_request_is_recent(state->requests, _unit_request_vehicle_entry, g_game_time_globals->ticks_per_second)) result = true; break;
   case 7:
    if (*(word *)(data + 0x140) == 1 && ((*(word *)(data + 0x14c) & 1) || (*(word *)(data + 0x14c) & 2)) &&
     *(word *)(data + 0x148) >= 3 && (data[0xa4] & 2)) result = true;
    break;
   case 8:
    if (*(word *)(data + 0x140) == 1 && (data[0x14c] & 12) && (data[0xa4] & 0x20)) result = true;
    break;
   case 3: break;
   case 19: break;

   }
  }
 }
 return result;
}

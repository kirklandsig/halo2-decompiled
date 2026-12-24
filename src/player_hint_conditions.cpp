// @flags /O2 /arch:SSE /Gr
/* The conditions of the 32 control hints: when each may be shown to a local player, and when the player has
   done what it asks for. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "units.h"
#include "object_tag_definitions.h"
#include <xmmintrin.h>

/* a player (g_player_records, 0x21c bytes) */
struct s_player_request_view
{
	byte unknown00[0x28];
	short local_player_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

/* a recorded unit request: when, its type and its result */
struct s_time_entry
{
	long time;
	short a;
	short b;
};

/* a hint's state (see player_hint_update) and the ticks left in it */
struct s_request_transition
{
	short state;
	short ticks;
};

/* A local player's state in g_player_request_globals (0x1b0 bytes). The functions below also read it by
   offset: +0x80 the active hint, +0x88 the player's action of this tick (its buttons, then yaw and pitch,
   the interaction bits at +0xa4), +0x140 the kind of the interaction target, +0x144 its object, +0x148 how
   often the player releases the interaction button there, +0x14c the target's hand flags or seat.
   The byte at +0x1a0 marks the data at +0x1a4 as initialized for the active hint. That data holds
   starting angles, a starting position or the count of consecutive zoom ticks. */
struct s_local_player_state_view
{
	s_request_transition transitions[32];
	byte unknown080[0x150 - 0x80];
	s_time_entry requests[4];
	dword request_flags[8];
	long version;
	byte pending_hint_flags;
	byte device_use_ticks;
	byte field_196;
	byte weapon_switch_count;
	byte grenade_kill_ticks;
	byte melee_kill_ticks;
	byte weapon_kill_ticks;
	byte grenade_pickup_ticks;
	byte unknown19c[0x1b0 - 0x19c];
};

struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;

/* a hint in the HUD settings tag */
struct s_player_hint_definition
{
	long value;
	word field_04;
	word limit;
	word field_08;
	short duration;
	byte field_0c[8];
};

struct s_player_hint_table
{
	byte field_00[0x420];
	long count;
	s_player_hint_definition *entries;
};

inline s_player_hint_definition *entry_420_get(long index)
{
	s_player_hint_definition *result = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
		result = &table->entries[index];
	return result;
}

long player_get_index(long local_player_index);
s_player_hint_definition *player_hint_get_definition(long index);
bool player_request_is_recent(s_time_entry *entries, long type, long age_limit);
bool player_hint_is_complete(long player, long index);
long player_hint_get_progress(long player, long index);
bool player_is_driving_vehicle_type(long object_index, long type, bool any_nonzero);

#include "input_gamepads.h"
#include <math.h>

struct s_weapon_status_magazine
{
 bool active;
 bool idle;
 short loaded;
 short loaded_maximum;
 short unloaded;
 short total_maximum;
};

struct s_weapon_status
{
 real value;
 real heat;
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

void weapon_get_status(long weapon_index, s_weapon_status *status);
point3f *object_get_world_position(long object_index, point3f *result);
short unit_current_magnification_step(long unit_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
bool vehicle_is_performing_trick(long vehicle_index);
bool game_engine_is_team_game(void);

/* the angle turned from the previous one, within half a turn either way */
PRIVATE __forceinline real request_angle_delta(real angle, real previous)
{
 real delta = angle - previous;
 if (delta > 3.1415927410125732f) delta -= 6.2831854820251465f;
 if (delta < -3.1415927410125732f) delta += 6.2831854820251465f;
 return delta;
}

bool cutscene_is_playing(void);
bool motion_sensor_enemy_vehicle_ahead(long local_player_index);
bool motion_sensor_enemy_nearby(long local_player_index);
long voice_get_recent_talker(long index);
bool voice_port_can_talk(long port);
bool weapon_has_ammunition(long weapon_index);
bool weapon_has_zoom(long weapon_index);
short weapon_get_next_zoom_level(long weapon_index, short index);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

struct s_unit_child_iterator
{
 long object_index;
 long unit_index;
 short seat_index;
 long next_index;
};
struct s_damage_object;
void attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator);
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator);

/* The object of an index. This and request_weapon are macros to match the original's code. */
#define request_unit(object_index, headers) \
 (*(byte **)((headers) + ((object_index) & 0xffff) * 12 + 8))

/* the weapon in the player's main hand (slot 0) or other hand (slot 1), or -1 */
#define request_weapon(player, slot, headers) \
 unit_inventory_weapon_index((player)->unit_index, *(signed char *)(request_unit((player)->unit_index, (headers)) + 0x212 + (slot)))

// Tests whether the hint applies to the local player's unit. Bit 0 at +0x10 in the hint definition
// excludes multiplayer. Scripts request hints 0 and 31 for the light or camouflage button and 1 for
// crouching. Hints 3 and 19 never start.
// @retail 0x1e7ab0
bool player_hint_can_start(long local_index, long type)
{
 s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[local_index];
 byte *data = (byte *)state;
 bool result = false;
 long player_index = player_get_index(local_index);
 s_player_hint_definition *entry = player_hint_get_definition(type);
 if (player_index != NONE && entry &&
  (!(*((byte *)entry + 0x10) & 1) || g_current_game_options->state != 2))
 {
  s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
  long unit_index = player->unit_index;
  if (unit_index != NONE)
  {
   byte *unit = request_unit(unit_index, g_object_headers->data);
   switch (type)
   {
   /* Hints 10 and 11 cover looking and driving in a vehicle, 12 and 13 looking and walking on foot.
      When one of these hints qualifies and is not current, its first goal test needs a new baseline. */
   case 10:
    if (!cutscene_is_playing() && *(short *)(unit + 0x1fc) != NONE && *(long *)(unit + 0x14) != NONE && player_is_driving_vehicle_type(unit_index, NONE, true))
    { result = true; if (*(long *)(data + 0x80) != 10) data[0x1a0] = false; }
    break;
   case 11:
    if (!cutscene_is_playing() && *(short *)(unit + 0x1fc) != NONE && *(long *)(unit + 0x14) != NONE && player_is_driving_vehicle_type(unit_index, NONE, true))
    { result = true; if (*(long *)(data + 0x80) != 11) data[0x1a0] = false; }
    break;
   case 12:
    if (!cutscene_is_playing() && *(long *)(unit + 0x14) == NONE)
    { result = true; if (*(long *)(data + 0x80) != 12) data[0x1a0] = false; }
    break;
   case 13:
    if (!cutscene_is_playing() && *(long *)(unit + 0x14) == NONE)
    { result = true; if (*(long *)(data + 0x80) != 13) data[0x1a0] = false; }
    break;
   /* Prompt the player to stop zooming only while the zoom hint (16) has no progress. */
   case 14:
    if (player_hint_get_progress(local_index, 16) == 0 && unit_current_magnification_step(unit_index) != NONE) result = true;
    break;
   /* Looking to both sides follows the basic on-foot look hint. */
   case 2:
    if (!cutscene_is_playing() && player_hint_is_complete(local_index, 12) && *(long *)(unit + 0x14) == NONE)
    { result = true; if (*(long *)(data + 0x80) != 2) data[0x1a0] = false; }
    break;
   case 4: /* in a seat that neither steers, fires nor boards, of a vehicle without a driver */
    if (!cutscene_is_playing())
    {
     long parent = *(long *)(unit + 0x14);
     if (parent != NONE)
     {
      short seat = *(short *)(unit + 0x1fc);
      if (seat != NONE)
      {
       s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[*(long *)request_unit(parent, g_object_headers->data) & 0xffff].bytes;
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
    if (request_weapon(player, false, g_object_headers->data) != NONE && !motion_sensor_enemy_nearby(local_index)) result = true;
    break;
   case 18:
    if (request_weapon(player, false, g_object_headers->data) != NONE && !motion_sensor_enemy_nearby(local_index) && player_hint_is_complete(local_index, 15)) result = true;
    break;
   case 0: result = (state->pending_hint_flags & 1) != 0; break;
   case 1: result = ((state->pending_hint_flags >> 1) & 1) != 0; break;
   case 31: result = ((state->pending_hint_flags >> 2) & 1) != 0; break;
   case 17: if (state->grenade_pickup_ticks > 0 && *(short *)(unit + 0x1fc) == NONE) result = true; break;
   /* The team chat hint needs a recent talker and a port that can transmit. */
   case 30:
    if (g_current_game_options->state == 2 && game_engine_is_team_game() && voice_get_recent_talker(local_index) != NONE)
    {
     long gamepad = *(long *)((byte *)player + 0x24);
     if (gamepad != NONE && voice_port_can_talk(gamepad)) result = true;
    }
    break;
   case 16:
    if (!motion_sensor_enemy_nearby(local_index) && request_weapon(player, false, g_object_headers->data) != NONE &&
     request_weapon(player, true, g_object_headers->data) == NONE && weapon_has_zoom(request_weapon(player, false, g_object_headers->data)) &&
     weapon_get_next_zoom_level(request_weapon(player, false, g_object_headers->data), 0) != NONE)
    { result = true; if (*(long *)(data + 0x80) != 16) data[0x1a0] = false; }
    break;
   /* Hint 20 prompts boarding an enemy vehicle. Hint 23 prompts a reload at half a magazine
      or less with spare ammunition. Hint 9 prompts firing the second weapon. */
   case 20:
    if (motion_sensor_enemy_vehicle_ahead(local_index) && *(short *)(unit + 0x1fc) == NONE) result = true;
    break;
   case 23:
    if (!motion_sensor_enemy_nearby(local_index) && request_weapon(player, false, g_object_headers->data) != NONE)
    {
     s_weapon_status status;
     weapon_get_status(request_weapon(player, false, g_object_headers->data), &status);
     if (status.magazine_count > 0 && status.magazines[0].loaded_maximum != 0 &&
      status.magazines[0].loaded * 2 <= status.magazines[0].loaded_maximum &&
      status.magazines[0].total_maximum != 0 && status.magazines[0].unloaded > 0) result = true;
    }
    break;
   case 9:
    if (request_weapon(player, true, g_object_headers->data) != NONE && weapon_has_ammunition(request_weapon(player, true, g_object_headers->data))) result = true;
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
    if (*(real *)(unit + 0xf0) < 0.25f || (*(long *)(data + 0x80) == 22 && player_hint_is_complete(local_index, 21))) result = true;
    break;
   case 21:
    if ((bool)(((dword)*(word *)(unit + 0x10a) >> 9) & 1))
     if (*(real *)(unit + 0xf0) < 0.25f || *(long *)(data + 0x80) == 21) result = true;
    break;
   /* Using a device (5), entering a vehicle (6) and picking up a weapon (7) require at least three
      releases at the same target. Taking a second weapon (8) requires three recent switch requests. */
   case 5:
    if (*(word *)(data + 0x140) == 3 && *(word *)(data + 0x148) >= 3) result = true;
    break;
   case 6:
    if (*(word *)(data + 0x140) == 5 && *(word *)(data + 0x148) >= 3)
    {
     byte *target = (byte *)object_try_get(*(long *)(data + 0x144), 2);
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
 s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[local_index];
 byte *data = (byte *)state;
 bool result = false;
 long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
 if (player_index != NONE)
 {
  s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
  long unit_index = player->unit_index;
  if (unit_index != NONE)
  {
   byte *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
   switch (type)
   {
   case 10: /* 10 and 12: turned the view by more than 10 degrees */
    if (*(long *)(data + 0x80) == 10)
    {
     if (!data[0x1a0])
     {
      *(point2f *)(data + 0x1a4) = *(point2f *)(data + 0x8c);
      data[0x1a0] = true;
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
      data[0x1a0] = true;
     }
     else
     {
      point3f point;
      object_get_world_position(unit_index, &point);
      real x = *(real *)(data + 0x1a4) - point.x;
      real y = *(real *)(data + 0x1a8) - point.y;
      real z = *(real *)(data + 0x1ac) - point.z;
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
      data[0x1a0] = true;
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
      *(point3f *)(data + 0x1a4) = *(point3f *)(unit + 0x64);
      data[0x1a0] = true;
     }
     else
     {
      point3f point = *(point3f *)(unit + 0x64);
      real x = *(real *)(data + 0x1a4) - point.x;
      real y = *(real *)(data + 0x1a8) - point.y;
      real z = *(real *)(data + 0x1ac) - point.z;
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
      data[0x1a0] = true;
     }
     else
     {
      real delta = request_angle_delta(*(real *)(data + 0x8c), *(real *)(data + 0x1a4));
      if (delta < -0.3490658402442932f) data[0x1ac] = true;
      if (delta > 0.3490658402442932f) data[0x1ad] = true;
      if (data[0x1ad] && data[0x1ac]) result = true;
     }
    }
    break;
   /* Hints 4, 6 and 20 count requests to leave (0x1d), enter (0x1c) or board (0x1f) a vehicle
      less than a second ago, regardless of the result. */
   case 4: if (player_request_is_recent(state->requests, 0x1d, g_game_time_globals->ticks_per_second)) result = true; break;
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
    if (g_current_game_options->state == 2 && game_engine_is_team_game())
    {
     if (*(long *)((byte *)player + 0x24) != NONE)
     {
      const s_input_controller_sample *input = input_current_buttons_and_sticks(*(short *)((byte *)player + 0x24));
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
      if (*(long *)(data + 0x1a4) > g_game_time_globals->ticks_per_second / 2) result = true;
     }
    }
    break;
   case 20: if (player_request_is_recent(state->requests, 0x1f, g_game_time_globals->ticks_per_second)) result = true; break;
   case 23:
    if (unit_inventory_weapon_index(player->unit_index, *(signed char *)(*(byte **)(g_object_headers->data + (player->unit_index & 0xffff) * 12 + 8) + 0x212)) != NONE)
    {
     s_weapon_status status;
     byte *current_unit = *(byte **)(g_object_headers->data + (player->unit_index & 0xffff) * 12 + 8);
     weapon_get_status(unit_inventory_weapon_index(player->unit_index, *(signed char *)(current_unit + 0x212)), &status);
     if (status.magazine_count > 0 && status.magazines[0].loaded_maximum != 0 &&
      status.magazines[0].loaded < status.magazines[0].loaded_maximum && (*(dword *)(unit + 0x148) & 0x10000000)) result = true;
    }
    break;
   case 9: if (*(dword *)(data + 0x88) & 0x200000) result = true; break;
   case 25: if (*(dword *)(data + 0x88) & 0x10000) result = true; break;
   case 29:
    if (player_is_driving_vehicle_type(unit_index, 4, false) && vehicle_is_performing_trick(*(long *)(unit + 0x14))) result = true;
    break;
   case 27: if (*(dword *)(data + 0x88) & 0x20000000) result = true; break;
   case 24: if (*(dword *)(data + 0x88) & 0x4000) result = true; break;
   case 26: if (*(dword *)(data + 0x88) & 0x800) result = true; break;
   case 28: if (*(dword *)(data + 0x88) & 0x800) result = true; break;
   case 21: if (*(real *)(unit + 0xf0) >= 0.9999f) result = true; break;
   case 22: if (*(real *)(unit + 0xf0) >= 0.9999f) result = true; break;
   case 5: if (state->device_use_ticks > 0) result = true; break;
   case 6: if (player_request_is_recent(state->requests, 0x1c, g_game_time_globals->ticks_per_second)) result = true; break;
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

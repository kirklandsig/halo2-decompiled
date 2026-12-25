// @flags /O2 /Gr
/* The control hints shown to local players: records what each player does, chooses the hint to show, and
   keeps in the player's profile how often each hint was followed. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "player_datum.h"
#include "globals.h"
#include "game_loop.h"
#include <string.h>
#include <xmmintrin.h>

#include "player_hints.h"
#include "player_hint_state.h"
#include "character_motion_and_contacts.h"
#include "player_hint_conditions.h"
#include "game_allegiances.h"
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
#include "game_time_conversion.h"

// Notes for one second that a player used a device, which fulfils the hint for it.
// @retail 0x1e8f60
void player_hint_on_device_use(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
		g_player_hint_globals->signed_in_players[index].device_use_ticks = (byte)g_game_time_globals->ticks_per_second;
}

// Notes for one second that a player picked up a grenade, so that the grenade hint can be shown.
// @retail 0x1e9070
void player_hint_on_grenade_pickup(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
		g_player_hint_globals->signed_in_players[index].grenade_pickup_ticks = (byte)g_game_time_globals->ticks_per_second;
}

/* the next local player slot in use after the given one, from the first for -1; -1 at the end */
PRIVATE inline long player_hint_next_player(long current)
{
	long result = NONE;
	long start;
	if (current == NONE)
		start = 0;
	else
		start = current + 1;
	for (long index = start; index < 4; index++)
	{
		if (g_local_player_assignments->entries[index] != NONE)
		{
			result = index;
			break;
		}
	}
	return result;
}

/* Mask 1 requests the light or camouflage hint, 2 requests crouch and 4 gives the first hint priority. */
PRIVATE inline void player_hint_set_request_flag(long local_index, byte flag)
{
	long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long index = player->user_index;
		if (index != NONE)
		{
			s_player_hint_state *state = &g_player_hint_globals->signed_in_players[index];
			byte flags = state->pending_hint_flags;
			state->pending_hint_flags = flags | flag;
		}
	}
}

// Requests the standard hint for the light or camouflage button for every local player.
// @retail 0x1e7800
void player_hint_request_toggle_button(void)
{
	for (long index = player_hint_next_player(NONE); index != NONE; index = player_hint_next_player(index))
		player_hint_set_request_flag(index, 1);
}

// Requests the crouch hint for every local player.
// @retail 0x1e78b0
void player_hint_request_crouch(void)
{
	for (long index = player_hint_next_player(NONE); index != NONE; index = player_hint_next_player(index))
		player_hint_set_request_flag(index, 2);
}

// Requests the light or camouflage hint that takes priority when it first qualifies.
// @retail 0x1e7960
void player_hint_prioritize_toggle_button(void)
{
	for (long index = player_hint_next_player(NONE); index != NONE; index = player_hint_next_player(index))
		player_hint_set_request_flag(index, 4);
}

inline s_player_hint_definition *entry_420_get(long index)
{
	s_player_hint_definition *result = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
		result = &table->entries[index];
	return result;
}

// Returns the text identifier for a hint or zero if the HUD has no such entry.
// @retail 0x1e8cb0
long player_hint_get_string_id(long index)
{
	long result = 0;
	s_player_hint_definition *entry = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
	{
		/* The table is read a second time; written this way to match the original's code. */
		s_player_hint_table *entry_table = (s_player_hint_table *)g_hud_tag_settings;
		entry = &entry_table->entries[index];
	}
	if (entry)
		result = entry->value;
	return result;
}

// Returns the HUD settings for a hint index or null if the table or entry is missing.
// @retail 0x1e8d50
s_player_hint_definition *player_hint_get_definition(long index)
{
	s_player_hint_definition *result = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
	{
		/* The table is read a second time; written this way to match the original's code. */
		s_player_hint_table *entry_table = (s_player_hint_table *)g_hud_tag_settings;
		result = &entry_table->entries[index];
	}
	return result;
}

// Adds a unit request and its result to the history of the local player who controls the unit.
// @retail 0x1e77c0
void player_request_record_unit_action(long player_index, long type, byte result)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	if (player->user_index != NONE)
		player_request_history_record(g_player_hint_globals->signed_in_players[player->user_index].requests, (short)type, result);
}

// Tells whether one of the four recorded requests has the given type and is younger than the limit in ticks.
// @retail 0x1e69d0
bool player_request_is_recent(s_player_request_history_entry *entries, long type, long age_limit)
{
	long now = g_game_time_globals->game_time;
	bool result = false;
	long i = 0;
	do
	{
		if ((word)entries[i].request_type == type && now - entries[i].time < age_limit)
		{
			result = true;
			break;
		}
		i++;
	} while (i < 4);
	return result;
}

// Stores the progress of a hint, from 0 to 3; 3 means complete.
// @retail 0x1e6a00
void player_hint_set_progress(long value, s_flag_pair *flags, long index)
{
	bool high = (bool)(((dword)value >> 1) & 1);
	if (value & 1)
		flags->low |= 1 << index;
	else
		flags->low &= ~(1 << index);
	if (high)
		flags->high |= 1 << index;
	else
		flags->high &= ~(1 << index);
}

// Tells whether a local player has completed a hint, so that it is not shown again.
// @retail 0x1e7a10
bool player_hint_is_complete(long player, long index)
{
	bool result = false;
	if (player != NONE)
	{
		s_flag_pair *flags = (s_flag_pair *)((byte *)g_player_hint_globals + player * 0x1b0 + 0x170);
		long value = ((flags->high & (1 << index)) ? 2 : 0) + ((flags->low & (1 << index)) ? 1 : 0);
		result = value == 3;
	}
	return result;
}

// Returns the progress of a hint for a local player, from 0 to 3, or 0 for player -1.
// @retail 0x1e7a60
long player_hint_get_progress(long player, long index)
{
	long result = 0;
	if (player != NONE)
	{
		s_flag_pair *flags = (s_flag_pair *)((byte *)g_player_hint_globals + player * 0x1b0 + 0x170);
		result = ((flags->high & (1 << index)) ? 2 : 0) + ((flags->low & (1 << index)) ? 1 : 0);
	}
	return result;
}

// Counts how often the player lets go of the interaction button at one target; another target starts at 0.
// Only weapons (1), controls (3) and seats that can be entered (4 to 6) count.
// @retail 0x1e8ce0
void player_hint_track_interaction(s_hint_interaction_state *state, s_player_action *source)
{
	short type = source->target.reference.kind;
	long stored_type = state->type;
	long const &incoming_type = (long)type;
	if (incoming_type != stored_type || source->target.reference.index != state->object_index)
	{
		state->type = type;
		state->object_index = source->target.reference.index;
		state->value = source->target.reference.value;
		state->count = 0;
		state->unknown0a = 0;
	}
	if (state->type == 1 || state->type == 3 || state->type == 4 || state->type == 5 || state->type == 6)
	{
		if (source->interaction_bits & 8)
			state->count++;
	}
}

struct s_hint_object
{
	byte field_000[0xaa];
	byte type;
	byte field_0ab[0x138 - 0xab];
	short team;
	byte field_13a[0x1fc - 0x13a];
	short seat_index;
	byte field_1fe[0x216 - 0x1fe];
	byte main_hand_slot;
};

struct s_hint_object_header
{
	byte field_00[8];
	s_hint_object *object;
};

// Saves the last two actions and tracks interaction attempts. Outside a seat, each action requesting
// a different main hand slot counts as a switch. Two seconds without another request reset the count.
// @retail 0x1e6b00
void player_hint_record_action(long player_index, s_player_action *source)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
	{
		s_player_action *current = &g_player_hint_globals->signed_in_players[index].action;
		g_player_hint_globals->signed_in_players[index].previous_action = *current;
		*current = *source;
		if (player->unit_index != NONE)
		{
			s_hint_object *unit = ((s_hint_object_header *)g_object_headers->data)[player->unit_index & 0xffff].object;
			if (unit->seat_index == NONE && source->main_hand_slot != 0xff && source->main_hand_slot != unit->main_hand_slot)
			{
				g_player_hint_globals->signed_in_players[index].weapon_switch_count++;
				g_player_hint_globals->signed_in_players[index].weapon_switch_reset_ticks = (byte)(g_game_time_globals->ticks_per_second * 2);
			}
		}
		player_hint_track_interaction((s_hint_interaction_state *)&g_player_hint_globals->signed_in_players[index].interaction, source);
	}
}

// Counts that the player followed a hint: it is complete, or it pauses before it can be shown again. A hint
// whose limit is not 1 to 3 never completes. Hint 21 counts for hint 22 too. Returns whether it is complete.
// @retail 0x1e8d80
bool __stdcall player_hint_advance_progress(long index, s_player_hint_state *state, s_player_hint_definition *entry, s_player_hint_transition *output)
{
	bool completed = false;
	s_flag_pair *flags = (s_flag_pair *)((byte *)state + 0x170);
	long value = ((flags->high & (1 << index)) ? 2 : 0) + ((state->hint_progress[0] & (1 << index)) ? 1 : 0);
	if (index == 21)
		player_hint_advance_progress(22, state, entry_420_get(22), (s_player_hint_transition *)((byte *)state + 0x58));
	if (!entry)
	{
		output->state = 4;
		output->ticks = g_game_time_globals->ticks_per_second * 5;
	}
	else if (entry->limit != 0 && entry->limit <= 3)
	{
		if (value + 1 >= entry->limit)
		{
			completed = true;
			output->state = 5;
			output->ticks = 0;
			player_hint_set_progress(3, flags, index);
		}
		else
		{
			output->state = 4;
			output->ticks = g_game_time_globals->ticks_per_second * entry->duration;
			player_hint_set_progress(value + 1, flags, index);
		}
	}
	else
	{
		output->state = 4;
		output->ticks = g_game_time_globals->ticks_per_second * entry->duration;
	}
	return completed;
}

// Notes for one second that a local player killed an enemy unit, and by the kind of damage whether it was
// with a grenade, a melee attack or a weapon.
// @retail 0x1e8fa0
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	s_hint_object *object = ((s_hint_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long local_index = player->user_index;
	if (local_index != NONE && ((1 << object->type) & k_object_unit_mask) && game_is_team_hostile(player->team, object->team))
	{
		s_player_hint_state *state = &g_player_hint_globals->signed_in_players[local_index];
		byte type = kind & 0x3f;
		if (type == 0x15 || type == 0x16)
			state->grenade_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
		else if (type == 3)
			state->melee_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
		else if ((type >= 5 && type <= 0x13) || (type >= 0x27 && type <= 0x28))
			state->weapon_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
	}
}

struct s_parent_seat_object
{
	long definition_index;
	byte field_4[0x14 - 4];
	long parent_index;
	byte field_18[0x1fc - 0x18];
	short seat_index;
};

struct s_parent_seat_header
{
	short salt;
	byte flags;
	byte type;
	byte field_4[4];
	s_parent_seat_object *object;
};

/* a seat of a unit's tag; enabled marks the driver's seat */
struct s_parent_seat
{
	dword : 2;
	dword enabled : 1;
	dword : 29;
	byte field_4[0xb0 - 4];
};

struct s_parent_seat_definition
{
	byte field_0[0x1cc];
	s_parent_seat *seats;
	byte field_1d0[0x21a - 0x1d0];
	short type;
};

// Tells whether a unit sits in the driver's seat of a vehicle of the given type or, with any_nonzero, of any
// type but 0.
// @retail 0x1e8eb0
bool player_is_driving_vehicle_type(long object_index, long type, bool any_nonzero)
{
	s_parent_seat_header *headers = (s_parent_seat_header *)g_object_headers->data;
	s_parent_seat_object *object = headers[object_index & 0xffff].object;
	bool result = false;
	const long *type_reference = &type;
	const bool *any_reference = &any_nonzero;
	if (object->parent_index != NONE && object->seat_index != NONE)
	{
		short seat_index = object->seat_index;
		s_parent_seat_header *parent = &headers[object->parent_index & 0xffff];
		if ((1 << parent->type) & k_object_vehicle_flag)
		{
			s_parent_seat_definition *definition = (s_parent_seat_definition *)g_tag_instances[parent->object->definition_index & 0xffff].bytes;
			if (TEST_FIELD_BIT(definition->seats[seat_index].enabled))
			{
				if (definition->type == *type_reference || (*any_reference && definition->type != 0))
					result = true;
			}
		}
	}
	return result;
}

/* the settings of a player's profile; flags is the progress of the hints */
struct s_hint_profile
{
	__int64 field_0[0x128 / 8];
	dword flags[8];
	byte field_148[0x1e0 - 0x148];
};

// Skips players without a controller. For each remaining player, load hint progress from the profile
// or clear it if no profile is available. Completed hints start in state 5 and the rest in state 0.
// @retail 0x1e73b0
void player_hint_state_load_profiles()
{
	for (long local_index = player_hint_next_player(NONE); local_index != NONE;
		local_index = player_hint_next_player(local_index))
	{
		long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
		if (player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(player_index);
			if (player->controller_index != NONE)
			{
				s_hint_profile profile;
				long profile_index;
				s_player_slot *slot = &g_player_slots[player->controller_index];
				if (slot && (*(byte *)slot & 0x10))
				{
					profile = *(s_hint_profile *)((byte *)slot + 0x18);
					profile_index = *(long *)((byte *)slot + 0x1f8);
				}
				else
				{
					memset(&profile, 0, sizeof(profile));
					profile_index = NONE;
				}
				memcpy(((s_player_hint_state *)g_player_hint_globals)[local_index].hint_progress, profile.flags, sizeof(profile.flags));
				((s_player_hint_state *)g_player_hint_globals)[local_index].profile_index = profile_index;
				for (long i = 0; i < 32; i += 4)
				{
					((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i].ticks = 0;
					if (player_hint_is_complete(local_index, i))
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i].state = 5;
					else
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i].state = 0;
					((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 1].ticks = 0;
					if (player_hint_is_complete(local_index, i + 1))
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 1].state = 5;
					else
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 1].state = 0;
					((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 2].ticks = 0;
					if (player_hint_is_complete(local_index, i + 2))
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 2].state = 5;
					else
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 2].state = 0;
					((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 3].ticks = 0;
					if (player_hint_is_complete(local_index, i + 3))
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 3].state = 5;
					else
						((s_player_hint_state *)g_player_hint_globals)[local_index].transitions[i + 3].state = 0;
				}
			}
		}
	}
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
PRIVATE inline real player_hint_angle_delta(real angle, real previous)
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

PRIVATE inline byte *player_hint_get_unit(long object_index)
{
 return (byte *)OBJECT_DATUM_AT(object_index);
}

PRIVATE inline long player_hint_get_weapon(s_player_datum *player, bool secondary)
{
 long unit_index = player->unit_index;
 byte *unit = player_hint_get_unit(unit_index);
 return unit_inventory_weapon_index(unit_index, *(signed char *)(unit + (secondary ? 0x213 : 0x212)));
}

// Updates enabled hints except on campaign difficulties 2 and 3. A lower-numbered waiting hint can
// replace the current hint. Hint 31 wins the tick it starts but can itself be replaced next tick.
// States are waiting (0), display delay (1), active (2), grace period (3), pause (4) and complete (5).
// @retail 0x1e6bd0
void player_hint_update(long player_index)
{
 long local_index = PLAYER_DATUM_AT(player_index)->user_index;
 s_current_game *options = g_current_game;
 bool restricted = options->game_type == _game_state_campaign &&
  (game_options_difficulty(options) == 3 || game_options_difficulty(options) == 2);
 if (local_index != NONE && *((byte *)g_player_hint_globals + 0x6c5) && !restricted)
 {
  s_player_hint_state *state = &((s_player_hint_state *)g_player_hint_globals)[local_index];
  long selected = state->current_hint_index;
  if (state->device_use_ticks > 0) --state->device_use_ticks;
  if (state->weapon_switch_reset_ticks > 0 && --state->weapon_switch_reset_ticks == 0) state->weapon_switch_count = 0;
  if (state->grenade_kill_ticks > 0) --state->grenade_kill_ticks;
  if (state->melee_kill_ticks > 0) --state->melee_kill_ticks;
  if (state->weapon_kill_ticks > 0) --state->weapon_kill_ticks;
  if (state->grenade_pickup_ticks > 0) --state->grenade_pickup_ticks;
  for (long i = 0; i < 32; ++i)
  {
   s_player_hint_transition *transition = &state->transitions[i];
   switch ((word)transition->state)
   {
   case 0:
   {
    if (selected == NONE || selected > i || i == 31)
     if (player_hint_can_start(local_index, i)) selected = i;
    break;
   }
   case 4:
   {
    if (--transition->ticks <= 0) { transition->ticks = 0; transition->state = 0; }
    break;
   }
   }
  }
  if (selected != NONE)
  {
   s_player_hint_definition *entry = entry_420_get(selected);
   long old_current = state->current_hint_index;
   s_player_hint_transition *transition = &state->transitions[selected];
   if (selected != old_current)
   {
    if (old_current != NONE)
    {
     state->transitions[old_current].ticks = 0;
     state->transitions[old_current].state = 0;
    }
    state->current_hint_index = selected;
    state->elapsed_ticks = 0;
   }
   switch ((word)transition->state)
   {
   case 0:
    transition->state = 1;
    transition->ticks = entry ? game_time_seconds_to_ticks(entry->display_delay_time) : 0;
    break;
   case 1:
    if (player_hint_has_met_goal(local_index, selected))
    {
     player_hint_advance_progress(selected, state, entry, transition);
     state->current_hint_index = NONE;
    }
    else if (player_hint_can_start(local_index, selected))
    {
     if (--transition->ticks <= 0) { transition->state = 2; transition->ticks = 0; }
    }
    else
    {
     transition->state = 0;
     transition->ticks = 0;
     state->current_hint_index = NONE;
    }
    break;
   case 2:
    ++state->elapsed_ticks;
    if (player_hint_has_met_goal(local_index, selected))
    {
     player_hint_advance_progress(selected, state, entry, transition);
     state->current_hint_index = NONE;
     state->elapsed_ticks = 0;
    }
    else if (!player_hint_can_start(local_index, selected))
    {
     transition->state = 3;
     transition->ticks = entry ? g_game_time_globals->ticks_per_second * entry->grace_period_time : 0;
    }
    break;
   case 3:
    ++state->elapsed_ticks;
    if (player_hint_has_met_goal(local_index, selected))
    {
     player_hint_advance_progress(selected, state, entry, transition);
     state->current_hint_index = NONE;
     state->elapsed_ticks = 0;
    }
    else if (player_hint_can_start(local_index, selected))
    {
     transition->state = 2;
     transition->ticks = 0;
    }
    else if (--transition->ticks <= 0)
    {
     transition->ticks = 0;
     transition->state = 0;
     state->current_hint_index = NONE;
     state->elapsed_ticks = 0;
    }
    break;
   case 4:
    if (--transition->ticks <= 0) { transition->ticks = 0; transition->state = 0; }
    break;
   }
  }
  /* Kill, reload and team chat goals also count when their hints are not selected, even in a pause. */
  for (long i = 0; i < 32; ++i)
  {
   if (i != state->current_hint_index)
   {
    if (!player_hint_is_complete(local_index, i))
    {
     switch (i)
     {
     case 15: case 17: case 18: case 23: case 30:
      if (player_hint_has_met_goal(local_index, i))
       player_hint_advance_progress(i, state, entry_420_get(i), &state->transitions[i]);
      break;
     }
    }
   }
  }
 }
}

struct s_player_profile;
struct s_player_profile_settings;
void __stdcall player_slot_change_profile(long index, s_player_profile *settings, long profile_index);
void __stdcall player_slot_store_profile(long index, s_player_profile_settings *settings, long profile_index);

struct __declspec(align(8)) s_hint_profile_settings
{
	byte values[0x1e0];
};

struct s_hint_profile_slot
{
	dword flags;
	byte field_4[0x18 - 4];
	s_hint_profile_settings settings;
	long profile_index;
	byte field_1fc[0xc70 - 0x1fc];
};

// Saves hint progress only if the same profile is still in the slot. Without flush, changes update
// the slot and set the local hint state's unsaved flag at +0x19d. A flush stores any pending changes.
// The local settings are aligned this way to match the original's code.
// @retail 0x1e75d0 standard
void __stdcall player_hint_state_save_profiles(dword flush)
{
	__declspec(align(8)) s_hint_profile_settings settings;
	for (long index = player_hint_next_player(NONE); index != NONE; index = player_hint_next_player(index))
	{
		long player_index = index == NONE ? NONE : g_local_player_assignments->entries[index];
		if (player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(player_index);
			long slot_index = player->controller_index;
			if (slot_index != NONE)
			{
				s_hint_profile_slot *slot = (s_hint_profile_slot *)g_player_slots + slot_index;
				long profile_index;
				if (slot && (slot->flags & 0x10))
				{
					settings = slot->settings;
					profile_index = slot->profile_index;
				}
				else
				{
					memset(&settings, 0, sizeof(settings));
					profile_index = NONE;
				}
				if (profile_index != NONE)
				{
					s_player_hint_state *state = &((s_player_hint_state *)g_player_hint_globals)[index];
					if (state->profile_index == profile_index)
					{
						bool changed = false;
						int comparison = memcmp(settings.values + 0x128, state->hint_progress, sizeof(state->hint_progress));
						if (comparison != 0)
						{
							memcpy(settings.values + 0x128, state->hint_progress, sizeof(state->hint_progress));
							*((byte *)state + 0x19d) = 1;
							changed = true;
						}
						if (!flush)
						{
							if (changed)
								player_slot_change_profile(player->controller_index, (s_player_profile *)&settings, profile_index);
						}
						else if (*((byte *)state + 0x19d))
						{
							player_slot_store_profile(player->controller_index, (s_player_profile_settings *)&settings, profile_index);
							*((byte *)g_player_hint_globals + index * 0x1b0 + 0x19d) = 0;
						}
					}
				}
			}
		}
	}
}

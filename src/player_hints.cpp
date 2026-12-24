// @flags /O2 /Gr
/* PLAYER_HINTS.CPP: recording a unit request in its player's local state
   (the e6900 callee) */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include <string.h>
#include <xmmintrin.h>

/* a player (g_player_records, 0x21c bytes): +0x28 is its local player slot */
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

struct s_time_entry
{
	long time;
	short a;
	short b;
};

struct s_request_transition
{
	short state;
	short ticks;
};

/* a local player's state in g_player_request_globals (src/player_request_state.cpp), 0x1b0 bytes:
   the four last unit requests at +0x150 */
struct s_local_player_state_view
{
	s_request_transition transitions[32];
	long current_request;
	long elapsed_ticks;
	byte unknown088[0x150 - 0x88];
	s_time_entry requests[4];
	dword request_flags[8];
	long version;
	byte pending_hint_flags;
	byte device_use_ticks;
	byte weapon_switch_reset_ticks;
	byte weapon_switch_count;
	byte grenade_kill_ticks;
	byte melee_kill_ticks;
	byte weapon_kill_ticks;
	byte grenade_pickup_ticks;
	byte unknown19c[0x1b0 - 0x19c];
};

struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;

void player_request_history_record(s_time_entry *entries, short a, byte b);
bool player_hint_can_start(long local_index, long type);
bool player_hint_has_met_goal(long local_index, long type);

// Records a device activation for one second so the local player can finish the interaction hint.
// @retail 0x1e8f60
void player_hint_on_device_use(long player_index)
{
	s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long index = player->local_player_index;
	if (index != NONE)
		((s_local_player_state_view *)g_player_request_globals)[index].device_use_ticks = (byte)g_game_time_globals->ticks_per_second;
}

// Marks a grenade pickup for one second so the local player can receive the grenade hint.
// @retail 0x1e9070
void player_hint_on_grenade_pickup(long player_index)
{
	s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long index = player->local_player_index;
	if (index != NONE)
		((s_local_player_state_view *)g_player_request_globals)[index].grenade_pickup_ticks = (byte)g_game_time_globals->ticks_per_second;
}

struct s_request_screen_bounds
{
	short top, left, bottom, right;
};



PRIVATE inline long next_request_player(long current)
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

PRIVATE inline void set_request_flag(long local_index, byte flag)
{
	long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
	if (player_index != NONE)
	{
		s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
		long index = player->local_player_index;
		if (index != NONE)
		{
			s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[index];
			byte flags = state->pending_hint_flags;
			state->pending_hint_flags = flags | flag;
		}
	}
}

// Requests the standard hint for the light or camouflage button for every local player.
// @retail 0x1e7800
void player_hint_request_toggle_button(void)
{
	for (long index = next_request_player(NONE); index != NONE; index = next_request_player(index))
		set_request_flag(index, 1);
}

// Requests the crouch hint for every local player.
// @retail 0x1e78b0
void player_hint_request_crouch(void)
{
	for (long index = next_request_player(NONE); index != NONE; index = next_request_player(index))
		set_request_flag(index, 2);
}

// Requests the hint for the light or camouflage button that can override another active hint.
// @retail 0x1e7960
void player_hint_prioritize_toggle_button(void)
{
	for (long index = next_request_player(NONE); index != NONE; index = next_request_player(index))
		set_request_flag(index, 4);
}

struct s_player_hint_definition
{
	long value;
	word field_04;
	word limit;
	word grace_period_time;
	short duration;
	byte display_delay_time[8];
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

// Returns the text identifier for a hint or zero if the HUD has no such entry.
// @retail 0x1e8cb0
long player_hint_get_string_id(long index)
{
	long result = 0;
	s_player_hint_definition *entry = NULL;
	s_player_hint_table *table = (s_player_hint_table *)g_hud_tag_settings;
	if (table && index >= 0 && index < table->count)
	{
		/* the table is read a second time for the lookup (retail does; with one read the index lands in another register) */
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
		/* the table is read a second time for the lookup (retail does; with one read the index lands in another register) */
		s_player_hint_table *entry_table = (s_player_hint_table *)g_hud_tag_settings;
		result = &entry_table->entries[index];
	}
	return result;
}

// Records the request type and result in the history of the local player controlling the unit.
// @retail 0x1e77c0
void player_request_record_unit_action(long player_index, long type, byte result)
{
	s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

	if (player->local_player_index != NONE)
		player_request_history_record(((s_local_player_state_view *)g_player_request_globals)[player->local_player_index].requests, (short)type, result);
}

// Checks whether any of the four recorded requests has the given type and is younger than the tick limit.
// @retail 0x1e69d0
bool player_request_is_recent(s_time_entry *entries, long type, long age_limit)
{
	long now = g_game_time_globals->game_time;
	bool result = false;
	long i = 0;
	do
	{
		if ((word)entries[i].a == type && now - entries[i].time < age_limit)
		{
			result = true;
			break;
		}
		i++;
	} while (i < 4);
	return result;
}

struct s_flag_pair
{
	dword low;
	dword high;
};

// Stores a hint progress value across the two flag words used by the player profile.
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

// Checks whether the saved progress for a local player marks the hint as complete.
// @retail 0x1e7a10
bool player_hint_is_complete(long player, long index)
{
	bool result = false;
	if (player != NONE)
	{
		s_flag_pair *flags = (s_flag_pair *)((byte *)g_player_request_globals + player * 0x1b0 + 0x170);
		long value = ((flags->high & (1 << index)) ? 2 : 0) + ((flags->low & (1 << index)) ? 1 : 0);
		result = value == 3;
	}
	return result;
}

// Returns the stored progress for one hint or zero if there is no local player.
// @retail 0x1e7a60
long player_hint_get_progress(long player, long index)
{
	long result = 0;
	if (player != NONE)
	{
		s_flag_pair *flags = (s_flag_pair *)((byte *)g_player_request_globals + player * 0x1b0 + 0x170);
		result = ((flags->high & (1 << index)) ? 2 : 0) + ((flags->low & (1 << index)) ? 1 : 0);
	}
	return result;
}

struct s_request_source
{
	byte field_00[0x1c];
	dword flags;
	byte main_hand_slot;
	byte field_21[7];
	short type;
	byte value;
	byte field_2b;
	long id;
	byte field_30[0x2c];
};

struct s_request_state
{
	word type;
	word field_02;
	long id;
	short count;
	short field_0a;
	short value;
};

// Resets the counter when the interaction or target changes and counts button releases for supported actions.
// @retail 0x1e8ce0
void player_hint_track_interaction(s_request_state *state, s_request_source *source)
{
	short type = source->type;
	long stored_type = state->type;
	long const &incoming_type = (long)type;
	if (incoming_type != stored_type || source->id != state->id)
	{
		state->type = type;
		state->id = source->id;
		state->value = source->value;
		state->count = 0;
		state->field_0a = 0;
	}
	if (state->type == 1 || state->type == 3 || state->type == 4 || state->type == 5 || state->type == 6)
	{
		if (source->flags & 8)
			state->count++;
	}
}

struct s_request_object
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

struct s_request_object_header
{
	byte field_00[8];
	s_request_object *object;
};

bool game_is_team_hostile(short team_a, short team_b);

// Keeps the current and previous actions and counts interaction attempts and recent weapon changes.
// @retail 0x1e6b00
void player_hint_record_action(long player_index, s_request_source *source)
{
	s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long index = player->local_player_index;
	if (index != NONE)
	{
		s_request_source *current = (s_request_source *)((byte *)&((s_local_player_state_view *)g_player_request_globals)[index] + 0x88);
		*(s_request_source *)((byte *)&((s_local_player_state_view *)g_player_request_globals)[index] + 0xe4) = *current;
		*current = *source;
		if (player->unit_index != NONE)
		{
			s_request_object *unit = ((s_request_object_header *)g_object_headers->data)[player->unit_index & 0xffff].object;
			if (unit->seat_index == NONE && source->main_hand_slot != 0xff && source->main_hand_slot != unit->main_hand_slot)
			{
				((s_local_player_state_view *)g_player_request_globals)[index].weapon_switch_count++;
				((s_local_player_state_view *)g_player_request_globals)[index].weapon_switch_reset_ticks = (byte)(g_game_time_globals->ticks_per_second * 2);
			}
		}
		player_hint_track_interaction((s_request_state *)((byte *)&((s_local_player_state_view *)g_player_request_globals)[index] + 0x140), source);
	}
}

// Advances progress for a successful action and marks the hint complete or starts its cooldown.
// @retail 0x1e8d80
bool __stdcall player_hint_advance_progress(long index, s_local_player_state_view *state, s_player_hint_definition *entry, s_request_transition *output)
{
	bool completed = false;
	s_flag_pair *flags = (s_flag_pair *)((byte *)state + 0x170);
	long value = ((flags->high & (1 << index)) ? 2 : 0) + ((state->request_flags[0] & (1 << index)) ? 1 : 0);
	if (index == 21)
		player_hint_advance_progress(22, state, entry_420_get(22), (s_request_transition *)((byte *)state + 0x58));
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

// Starts a one-second timer for the damage category when a local player kills an enemy unit.
// @retail 0x1e8fa0
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind)
{
	s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	s_request_object *object = ((s_request_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long local_index = player->local_player_index;
	if (local_index != NONE && ((1 << object->type) & 3) && game_is_team_hostile(player->team, object->team))
	{
		s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[local_index];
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

// Checks for a driver seat in the requested vehicle type or, if allowed, any nonzero type.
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
		if ((1 << parent->type) & 2)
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

struct s_request_profile
{
	__int64 field_0[0x128 / 8];
	dword flags[8];
	byte field_148[0x1e0 - 0x148];
};

/* copies each requesting player's profile flags into its local state and resets the 32 transitions */
// @retail 0x1e73b0
void player_request_state_load_profiles()
{
	for (long local_index = next_request_player(NONE); local_index != NONE;
		local_index = next_request_player(local_index))
	{
		long player_index = local_index == NONE ? NONE : g_local_player_assignments->entries[local_index];
		if (player_index != NONE)
		{
			s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
			if (*(long *)((byte *)player + 0x24) != NONE)
			{
				s_request_profile profile;
				long version;
				s_player_slot *slot = &g_player_slots[*(long *)((byte *)player + 0x24)];
				if (slot && (*(byte *)slot & 0x10))
				{
					profile = *(s_request_profile *)((byte *)slot + 0x18);
					version = *(long *)((byte *)slot + 0x1f8);
				}
				else
				{
					memset(&profile, 0, sizeof(profile));
					version = NONE;
				}
				memcpy(((s_local_player_state_view *)g_player_request_globals)[local_index].request_flags, profile.flags, sizeof(profile.flags));
				((s_local_player_state_view *)g_player_request_globals)[local_index].version = version;
				for (long i = 0; i < 32; i += 4)
				{
					((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i].ticks = 0;
					if (player_hint_is_complete(local_index, i))
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i].state = 5;
					else
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i].state = 0;
					((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 1].ticks = 0;
					if (player_hint_is_complete(local_index, i + 1))
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 1].state = 5;
					else
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 1].state = 0;
					((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 2].ticks = 0;
					if (player_hint_is_complete(local_index, i + 2))
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 2].state = 5;
					else
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 2].state = 0;
					((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 3].ticks = 0;
					if (player_hint_is_complete(local_index, i + 3))
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 3].state = 5;
					else
						((s_local_player_state_view *)g_player_request_globals)[local_index].transitions[i + 3].state = 0;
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

PRIVATE inline real request_angle_delta(real angle, real previous)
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

PRIVATE inline byte *request_unit(long object_index)
{
 return *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
}

PRIVATE inline long request_weapon(s_player_request_view *player, bool secondary)
{
 long unit_index = player->unit_index;
 byte *unit = request_unit(unit_index);
 return unit_inventory_weapon_index(unit_index, *(signed char *)(unit + (secondary ? 0x213 : 0x212)));
}

long game_time_seconds_to_ticks(real seconds);
// Selects a hint for the local player, advances its display timers and checks for completed actions.
// @retail 0x1e6bd0
void player_hint_update(long player_index)
{
 long local_index = ((s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c))->local_player_index;
 s_game_options_view *options = g_current_game_options;
 bool restricted = options->state == _game_state_campaign &&
  (game_options_difficulty(options) == 3 || game_options_difficulty(options) == 2);
 if (local_index != NONE && *((byte *)g_player_request_globals + 0x6c5) && !restricted)
 {
  s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[local_index];
  long selected = state->current_request;
  if (state->device_use_ticks > 0) --state->device_use_ticks;
  if (state->weapon_switch_reset_ticks > 0 && --state->weapon_switch_reset_ticks == 0) state->weapon_switch_count = 0;
  if (state->grenade_kill_ticks > 0) --state->grenade_kill_ticks;
  if (state->melee_kill_ticks > 0) --state->melee_kill_ticks;
  if (state->weapon_kill_ticks > 0) --state->weapon_kill_ticks;
  if (state->grenade_pickup_ticks > 0) --state->grenade_pickup_ticks;
  for (long i = 0; i < 32; ++i)
  {
   s_request_transition *transition = &state->transitions[i];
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
   long old_current = state->current_request;
   s_request_transition *transition = &state->transitions[selected];
   if (selected != old_current)
   {
    if (old_current != NONE)
    {
     state->transitions[old_current].ticks = 0;
     state->transitions[old_current].state = 0;
    }
    state->current_request = selected;
    state->elapsed_ticks = 0;
   }
   switch ((word)transition->state)
   {
   case 0:
    transition->state = 1;
    transition->ticks = entry ? game_time_seconds_to_ticks(*(real *)entry->display_delay_time) : 0;
    break;
   case 1:
    if (player_hint_has_met_goal(local_index, selected))
    {
     player_hint_advance_progress(selected, state, entry, transition);
     state->current_request = NONE;
    }
    else if (player_hint_can_start(local_index, selected))
    {
     if (--transition->ticks <= 0) { transition->state = 2; transition->ticks = 0; }
    }
    else
    {
     transition->state = 0;
     transition->ticks = 0;
     state->current_request = NONE;
    }
    break;
   case 2:
    ++state->elapsed_ticks;
    if (player_hint_has_met_goal(local_index, selected))
    {
     player_hint_advance_progress(selected, state, entry, transition);
     state->current_request = NONE;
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
     state->current_request = NONE;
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
     state->current_request = NONE;
     state->elapsed_ticks = 0;
    }
    break;
   case 4:
    if (--transition->ticks <= 0) { transition->ticks = 0; transition->state = 0; }
    break;
   }
  }
  for (long i = 0; i < 32; ++i)
  {
   if (i != state->current_request)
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

struct __declspec(align(8)) s_request_settings
{
	byte values[0x1e0];
};

struct s_request_profile_slot
{
	dword flags;
	byte field_4[0x18 - 4];
	s_request_settings settings;
	long profile_index;
	byte field_1fc[0xc70 - 0x1fc];
};

// Retail realigns the stack before the aligned request settings.
// @retail 0x1e75d0 standard
void __stdcall player_request_state_save_profiles(dword flush)
{
	__declspec(align(8)) s_request_settings settings;
	for (long index = next_request_player(NONE); index != NONE; index = next_request_player(index))
	{
		long player_index = index == NONE ? NONE : g_local_player_assignments->entries[index];
		if (player_index != NONE)
		{
			s_player_request_view *player = (s_player_request_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
			long slot_index = *(long *)((byte *)player + 0x24);
			if (slot_index != NONE)
			{
				s_request_profile_slot *slot = (s_request_profile_slot *)g_player_slots + slot_index;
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
					s_local_player_state_view *state = &((s_local_player_state_view *)g_player_request_globals)[index];
					if (state->version == profile_index)
					{
						bool changed = false;
						int comparison = memcmp(settings.values + 0x128, state->request_flags, sizeof(state->request_flags));
						if (comparison != 0)
						{
							memcpy(settings.values + 0x128, state->request_flags, sizeof(state->request_flags));
							*((byte *)state + 0x19d) = 1;
							changed = true;
						}
						if (!flush)
						{
							if (changed)
								player_slot_change_profile(*(long *)((byte *)player + 0x24), (s_player_profile *)&settings, profile_index);
						}
						else if (*((byte *)state + 0x19d))
						{
							player_slot_store_profile(*(long *)((byte *)player + 0x24), (s_player_profile_settings *)&settings, profile_index);
							*((byte *)g_player_request_globals + index * 0x1b0 + 0x19d) = 0;
						}
					}
				}
			}
		}
	}
}

// @flags /O2 /Gr
// Records local players' actions, chooses which control hint to show and saves progress with each player's profile.
// Start at player_hint_update, near the end. player_hint_conditions.cpp tests when a hint can start and when its
// goal is met.
// The player_request functions keep four requests made to a player's unit, such as leaving a vehicle.
// A new request replaces the first entry with the oldest game tick.
// The hints for entering, leaving and boarding a vehicle look there to see if the player has tried it.

#include "player_hints.h"
#include "player_hint_state.h"
#include "player_hint_conditions.h"
#include "damage.h"
#include "game_allegiances.h"
#include "game_loop.h"
#include "game_time_conversion.h"
#include "object_kinds.h"
#include "player_control_gamepad_input.h"
#include "player_datum.h"
#include "player_interaction.h"
#include "player_slots.h"
#include "unit_record.h"
#include "units.h"
#include "vehicle_tag_definition.h"
#include <string.h>

void __stdcall player_slot_change_profile(long index, s_player_profile *settings, long profile_index);
void __stdcall player_slot_store_profile(long index, s_player_profile_settings *settings, long profile_index);

enum
{
	k_hint_switch_window_seconds = 2,
	k_hint_default_pause_seconds = 5,
	k_hint_no_weapon_slot = 0xff,

	// Two ranges of damage reporting kinds that count towards the weapon kill goal.
	// The grenade and melee goals use the names in damage.h.
	_hint_damage_weapon_first = 5,
	_hint_damage_weapon_last = 0x13,
	_hint_damage_other_weapon_first = 0x27,
	_hint_damage_other_weapon_last = 0x28
};

// Notes for one second that a player tried to use a device, which fulfills the hint for it.
// @retail 0x1e8f60
void player_hint_on_device_use(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
		g_player_hint_globals->players[index].device_use_ticks = (byte)g_game_time_globals->ticks_per_second;
}

// Notes a grenade pickup for one second, even on a client that has yet to receive the grenade.
// @retail 0x1e9070
void player_hint_on_grenade_pickup(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
		g_player_hint_globals->players[index].grenade_pickup_ticks = (byte)g_game_time_globals->ticks_per_second;
}

// Adds one kind of scripted hint request to those pending for a local player.
PRIVATE inline void player_hint_set_request_flag(long local_index, byte request_flag)
{
	long player_index = local_index == NONE ? NONE : g_local_player_assignments->players_by_user[local_index];
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long index = player->user_index;
		if (index != NONE)
		{
			s_player_hint_state *state = &g_player_hint_globals->players[index];
			byte flags = state->pending_hint_flags;
			state->pending_hint_flags = flags | request_flag;
		}
	}
}

// Requests the standard hint for the light or camouflage button for every local player.
// @retail 0x1e7800
void player_hint_request_toggle_button(void)
{
	for (long index = local_player_next_inline(NONE); index != NONE; index = local_player_next_inline(index))
		player_hint_set_request_flag(index, k_hint_request_toggle);
}

// Requests the crouch hint for every local player.
// @retail 0x1e78b0
void player_hint_request_crouch(void)
{
	for (long index = local_player_next_inline(NONE); index != NONE; index = local_player_next_inline(index))
		player_hint_set_request_flag(index, k_hint_request_crouch);
}

// Requests the light or camouflage hint that takes priority when it first qualifies.
// @retail 0x1e7960
void player_hint_prioritize_toggle_button(void)
{
	for (long index = local_player_next_inline(NONE); index != NONE; index = local_player_next_inline(index))
		player_hint_set_request_flag(index, k_hint_request_priority_toggle);
}

// Returns the hint settings or null for a missing table or invalid index.
// Progress and updates use this inline lookup. The public queries read the table twice.
inline s_player_hint_definition *player_hint_definition_at(long index)
{
	s_player_hint_definition *result = NULL;
	s_hud_globals_definition *table = g_hud_tag_settings;
	if (table && index >= 0 && index < table->hint_count)
		result = &table->hints[index];
	return result;
}

// Returns the text identifier for a hint or zero if the HUD has no such entry.
// @retail 0x1e8cb0
long player_hint_get_string_id(long index)
{
	long result = 0;
	s_player_hint_definition *entry = NULL;
	s_hud_globals_definition *table = g_hud_tag_settings;
	if (table && index >= 0 && index < table->hint_count)
	{
		/* The table is read a second time; written this way to match the original's code. */
		s_hud_globals_definition *entry_table = g_hud_tag_settings;
		entry = &entry_table->hints[index];
	}
	if (entry)
		result = entry->hint_string_id;
	return result;
}

// Returns the HUD settings for a hint index or null if the table or entry is missing.
// @retail 0x1e8d50
s_player_hint_definition *player_hint_get_definition(long index)
{
	s_player_hint_definition *result = NULL;
	s_hud_globals_definition *table = g_hud_tag_settings;
	if (table && index >= 0 && index < table->hint_count)
	{
		/* The table is read a second time; written this way to match the original's code. */
		s_hud_globals_definition *entry_table = g_hud_tag_settings;
		result = &entry_table->hints[index];
	}
	return result;
}

// Adds a unit request and its result to the history of the local player who controls the unit.
// @retail 0x1e77c0
void player_request_record_unit_action(long player_index, long request_type, byte result)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	if (player->user_index != NONE)
		player_request_history_record(g_player_hint_globals->players[player->user_index].requests,
			(short)request_type, result);
}

// Tells whether the history contains a request of the given type younger than age_limit ticks.
// Even a rejected request counts.
// @retail 0x1e69d0
bool player_request_is_recent(s_player_request_history_entry *entries, long request_type, long age_limit)
{
	long now = g_game_time_globals->game_time;
	bool result = false;
	long i = 0;
	do
	{
		if ((word)entries[i].request_type == request_type && now - entries[i].time < age_limit)
		{
			result = true;
			break;
		}
		i++;
	} while (i < k_player_request_history_count);
	return result;
}

// Stores a hint's progress. The low and high bits go in separate words so the same mask selects the hint in both.
// @retail 0x1e6a00
void player_hint_set_progress(long progress, s_hint_progress_bits *flags, long index)
{
	bool high = (bool)(((dword)progress >> 1) & 1);
	if (progress & 1)
		flags->low |= 1 << index;
	else
		flags->low &= ~(1 << index);
	if (high)
		flags->high |= 1 << index;
	else
		flags->high &= ~(1 << index);
}

// Tells whether a local player has completed a hint. Both progress bits must be set.
// Both progress queries keep byte addressing so inlining them preserves the caller's loads.
// @retail 0x1e7a10
bool player_hint_is_complete(long local_index, long hint_index)
{
	bool result = false;
	if (local_index != NONE)
	{
		s_hint_progress_bits *flags = (s_hint_progress_bits *)((byte *)g_player_hint_globals +
			local_index * (long)sizeof(s_player_hint_state) +
			(long)offsetof(s_player_hint_state, hint_progress));
		long progress = ((flags->high & (1 << hint_index)) ? 2 : 0) +
			((flags->low & (1 << hint_index)) ? 1 : 0);
		result = progress == k_hint_progress_complete;
	}
	return result;
}

// Returns the progress of a hint for a local player, from 0 to 3, or 0 for player -1.
// @retail 0x1e7a60
long player_hint_get_progress(long local_index, long hint_index)
{
	long result = 0;
	if (local_index != NONE)
	{
		s_hint_progress_bits *flags = (s_hint_progress_bits *)((byte *)g_player_hint_globals +
			local_index * (long)sizeof(s_player_hint_state) +
			(long)offsetof(s_player_hint_state, hint_progress));
		result = ((flags->high & (1 << hint_index)) ? 2 : 0) + ((flags->low & (1 << hint_index)) ? 1 : 0);
	}
	return result;
}

// Counts releases of the use button at a weapon, control or seat. Only a new interaction kind or target
// object resets the count and updates target_value. Changing hands on the same weapon can leave the
// previous pickup flags in use.
// @retail 0x1e8ce0
void player_hint_track_interaction(s_hint_interaction_state *state, s_player_action *source)
{
	short type = source->target.reference.kind;
	long stored_type = state->type;
	// Keep the reference so the compiler widens the incoming kind before comparing it.
	long const &incoming_type = (long)type;
	if (incoming_type != stored_type || source->target.reference.index != state->object_index)
	{
		state->type = type;
		state->object_index = source->target.reference.index;
		state->target_value = source->target.reference.interaction_low_byte;
		state->release_count = 0;
		state->unknown0a = 0;
	}
	if (state->type == _interaction_weapon || state->type == _interaction_control ||
		state->type == _interaction_friendly_occupied_seat || state->type == _interaction_available_seat ||
		state->type == _interaction_boarding_seat)
	{
		if (source->interaction_bits & (1 << (long)_interaction_use_released_bit))
			state->release_count++;
	}
}

// Saves the local player's last two actions and tracks interaction attempts and weapon switches for hints.
// Outside a seat, each request for a primary slot other than the desired slot counts as a switch,
// even while a switch is underway. Two seconds without another request reset the count.
// @retail 0x1e6b00
void player_hint_record_action(long player_index, s_player_action *source)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long index = player->user_index;
	if (index != NONE)
	{
		s_player_action *current = &g_player_hint_globals->players[index].action;
		g_player_hint_globals->players[index].previous_action = *current;
		*current = *source;
		if (player->unit_index != NONE)
		{
			s_unit_record *unit = UNIT_RECORD_AT(player->unit_index);
			if (unit->parent_seat_index == NONE && source->weapon_index_byte != k_hint_no_weapon_slot &&
				source->weapon_index_byte != (byte)unit->desired_primary_slot)
			{
				g_player_hint_globals->players[index].weapon_switch_count++;
				g_player_hint_globals->players[index].weapon_switch_reset_ticks =
					(byte)(g_game_time_globals->ticks_per_second * k_hint_switch_window_seconds);
			}
		}
		player_hint_track_interaction(&g_player_hint_globals->players[index].interaction, source);
	}
}

// Credits the player for meeting a hint's goal and returns whether the hint is complete.
// An incomplete hint pauses before it can repeat. A zero limit or one too large to store lets it repeat indefinitely.
// @retail 0x1e8d80
bool __stdcall player_hint_advance_progress(long index, s_player_hint_state *state,
	s_player_hint_definition *entry, s_player_hint_transition *output)
{
	bool completed = false;
	// The first two words of hint_progress hold one low bit and one high bit per hint.
	s_hint_progress_bits *flags = (s_hint_progress_bits *)state->hint_progress;
	long progress = ((flags->high & (1 << index)) ? 2 : 0) + ((state->hint_progress[0] & (1 << index)) ? 1 : 0);
	// A successful recharge also advances the low-shield hint toward its own completion limit.
	if (index == _hint_shield_recharging)
		player_hint_advance_progress(_hint_low_shield, state, player_hint_definition_at(_hint_low_shield),
			&state->transitions[_hint_low_shield]);
	if (!entry)
	{
		output->state = _hint_pause;
		output->ticks = g_game_time_globals->ticks_per_second * k_hint_default_pause_seconds;
	}
	else if (entry->completion_limit != 0 && entry->completion_limit <= k_hint_progress_complete)
	{
		if (progress + 1 >= entry->completion_limit)
		{
			completed = true;
			output->state = _hint_complete;
			output->ticks = 0;
			player_hint_set_progress(k_hint_progress_complete, flags, index);
		}
		else
		{
			output->state = _hint_pause;
			output->ticks = g_game_time_globals->ticks_per_second * entry->pause_seconds;
			player_hint_set_progress(progress + 1, flags, index);
		}
	}
	else
	{
		output->state = _hint_pause;
		output->ticks = g_game_time_globals->ticks_per_second * entry->pause_seconds;
	}
	return completed;
}

// Notes that a local player killed an enemy unit with a grenade, in melee or with a weapon, by the kind of
// damage. Other kinds note nothing. The note lasts for one second or until the goal test of its hint uses it up.
// @retail 0x1e8fa0
void player_hint_on_enemy_kill(long player_index, long object_index, byte kind)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	s_unit_record *object = UNIT_RECORD_AT(object_index);
	long local_index = player->user_index;
	if (local_index != NONE && ((1 << object->object_type) & k_object_unit_mask) &&
		game_is_team_hostile(player->team, object->team))
	{
		s_player_hint_state *state = &g_player_hint_globals->players[local_index];
		byte type = kind & k_damage_reporting_mask;
		if (type == _damage_nonsticky_grenade || type == _damage_sticky)
			state->grenade_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
		else if (type == _damage_melee_ordinary)
			state->melee_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
		else if ((type >= _hint_damage_weapon_first && type <= _hint_damage_weapon_last) ||
			(type >= _hint_damage_other_weapon_first && type <= _hint_damage_other_weapon_last))
			state->weapon_kill_ticks = (byte)g_game_time_globals->ticks_per_second;
	}
}

// Tells whether the unit can steer its vehicle and the vehicle belongs to the requested hint group.
// With any_nonzero, any vehicle with a driving hint group also qualifies.
// @retail 0x1e8eb0
bool player_drives_vehicle_for_hint(long unit_index, long hint_type, bool any_nonzero)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_unit_record *object = (s_unit_record *)headers[unit_index & k_object_pool_index_mask].object;
	bool result = false;
	// Taking these addresses keeps both arguments on the stack.
	const long *type_reference = &hint_type;
	const bool *any_reference = &any_nonzero;
	if (object->parent_index != NONE && object->parent_seat_index != NONE)
	{
		short seat_index = object->parent_seat_index;
		s_object_header_datum *parent = &headers[object->parent_index & k_object_pool_index_mask];
		if ((1 << parent->type) & k_object_vehicle_flag)
		{
			s_vehicle_tag_definition *definition =
				(s_vehicle_tag_definition *)g_tag_instances[parent->object->definition_index & k_tag_index_mask].bytes;
			if (TEST_FIELD_BIT(((s_unit_seat_definition *)definition->unit.seats.address)[seat_index].flags.can_steer))
			{
				if (definition->hint_type == *type_reference ||
					(*any_reference && definition->hint_type != _vehicle_hint_none))
					result = true;
			}
		}
	}
	return result;
}

// Restores hint progress for players with controllers. Signed-out players start with a blank profile.
// @retail 0x1e73b0
void player_hint_state_load_profiles()
{
	for (long local_index = local_player_next_inline(NONE); local_index != NONE;
		local_index = local_player_next_inline(local_index))
	{
		long player_index = local_index == NONE ? NONE : g_local_player_assignments->players_by_user[local_index];
		if (player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(player_index);
			if (player->controller_index != NONE)
			{
				s_player_profile profile;
				long profile_index;
				// The full slot includes the saved profile and its file index.
				s_player_slot_view *slot = (s_player_slot_view *)&g_player_slots[player->controller_index];
				if (slot && (slot->flags & _player_slot_flag_signed_in))
				{
					profile = slot->profile;
					profile_index = slot->profile_index;
				}
				else
				{
					memset(&profile, 0, sizeof(profile));
					profile_index = NONE;
				}
				memcpy(g_player_hint_globals->players[local_index].hint_progress,
					profile.hint_progress, sizeof(profile.hint_progress));
				g_player_hint_globals->players[local_index].profile_index = profile_index;

				// The loop resets four hints at a time to match the original's code.
				for (long i = 0; i < k_player_hint_count; i += 4)
				{
					g_player_hint_globals->players[local_index].transitions[i].ticks = 0;
					if (player_hint_is_complete(local_index, i))
						g_player_hint_globals->players[local_index].transitions[i].state = _hint_complete;
					else
						g_player_hint_globals->players[local_index].transitions[i].state = _hint_waiting;
					g_player_hint_globals->players[local_index].transitions[i + 1].ticks = 0;
					if (player_hint_is_complete(local_index, i + 1))
						g_player_hint_globals->players[local_index].transitions[i + 1].state = _hint_complete;
					else
						g_player_hint_globals->players[local_index].transitions[i + 1].state = _hint_waiting;
					g_player_hint_globals->players[local_index].transitions[i + 2].ticks = 0;
					if (player_hint_is_complete(local_index, i + 2))
						g_player_hint_globals->players[local_index].transitions[i + 2].state = _hint_complete;
					else
						g_player_hint_globals->players[local_index].transitions[i + 2].state = _hint_waiting;
					g_player_hint_globals->players[local_index].transitions[i + 3].ticks = 0;
					if (player_hint_is_complete(local_index, i + 3))
						g_player_hint_globals->players[local_index].transitions[i + 3].state = _hint_complete;
					else
						g_player_hint_globals->players[local_index].transitions[i + 3].state = _hint_waiting;
				}
			}
		}
	}
}

// Chooses the local player's control hint and updates hint timers and progress each tick when hints are enabled
// and the campaign difficulty permits them. An eligible hint with a lower index can interrupt the current hint.
// A priority toggle request wins the tick it starts, then competes normally.
// @retail 0x1e6bd0
void player_hint_update(long player_index)
{
	long local_index = PLAYER_DATUM_AT(player_index)->user_index;
	s_current_game *options = g_current_game;
	bool restricted = options->game_mode == _game_mode_campaign_level &&
		(game_options_difficulty(options) == _game_difficulty_legendary ||
		 game_options_difficulty(options) == _game_difficulty_heroic);
	if (local_index != NONE && g_player_hint_globals->hints_enabled && !restricted)
	{
		s_player_hint_state *state = &g_player_hint_globals->players[local_index];
		long selected = state->current_hint_index;

		// Expire recent events before choosing a hint.
		if (state->device_use_ticks > 0)
			--state->device_use_ticks;
		if (state->weapon_switch_reset_ticks > 0 && --state->weapon_switch_reset_ticks == 0)
			state->weapon_switch_count = 0;
		if (state->grenade_kill_ticks > 0)
			--state->grenade_kill_ticks;
		if (state->melee_kill_ticks > 0)
			--state->melee_kill_ticks;
		if (state->weapon_kill_ticks > 0)
			--state->weapon_kill_ticks;
		if (state->grenade_pickup_ticks > 0)
			--state->grenade_pickup_ticks;

		// A pause that ends this tick makes the hint eligible next tick.
		for (long i = 0; i < k_player_hint_count; ++i)
		{
			s_player_hint_transition *transition = &state->transitions[i];
			switch ((word)transition->state)
			{
			case _hint_waiting:
			{
				if (selected == NONE || selected > i || i == _hint_priority_toggle)
					if (player_hint_can_start(local_index, i))
						selected = i;
				break;
			}
			case _hint_pause:
			{
				if (--transition->ticks <= 0)
				{
					transition->ticks = 0;
					transition->state = _hint_waiting;
				}
				break;
			}
			}
		}

		// An interrupted hint must qualify and wait through its display delay again.
		if (selected != NONE)
		{
			s_player_hint_definition *entry = player_hint_definition_at(selected);
			long old_current = state->current_hint_index;
			s_player_hint_transition *transition = &state->transitions[selected];
			if (selected != old_current)
			{
				if (old_current != NONE)
				{
					state->transitions[old_current].ticks = 0;
					state->transitions[old_current].state = _hint_waiting;
				}
				state->current_hint_index = selected;
				state->elapsed_ticks = 0;
			}
			switch ((word)transition->state)
			{
			case _hint_waiting:
				transition->state = _hint_display_delay;
				transition->ticks = entry ? game_time_seconds_to_ticks(entry->display_delay_time) : 0;
				break;

			// Give credit during the delay, even if the player never sees the hint.
			case _hint_display_delay:
				if (player_hint_has_met_goal(local_index, selected))
				{
					player_hint_advance_progress(selected, state, entry, transition);
					state->current_hint_index = NONE;
				}
				else if (player_hint_can_start(local_index, selected))
				{
					if (--transition->ticks <= 0)
					{
						transition->state = _hint_active;
						transition->ticks = 0;
					}
				}
				else
				{
					transition->state = _hint_waiting;
					transition->ticks = 0;
					state->current_hint_index = NONE;
				}
				break;

			// The HUD checks its display limit against elapsed_ticks. The count continues through
			// the grace period even if the HUD has already hidden the hint.
			case _hint_active:
				++state->elapsed_ticks;
				if (player_hint_has_met_goal(local_index, selected))
				{
					player_hint_advance_progress(selected, state, entry, transition);
					state->current_hint_index = NONE;
					state->elapsed_ticks = 0;
				}
				else if (!player_hint_can_start(local_index, selected))
				{
					transition->state = _hint_grace_period;
					transition->ticks = entry ? g_game_time_globals->ticks_per_second * entry->grace_period_time : 0;
				}
				break;

			// Resume without another delay if the condition returns in time.
			case _hint_grace_period:
				++state->elapsed_ticks;
				if (player_hint_has_met_goal(local_index, selected))
				{
					player_hint_advance_progress(selected, state, entry, transition);
					state->current_hint_index = NONE;
					state->elapsed_ticks = 0;
				}
				else if (player_hint_can_start(local_index, selected))
				{
					transition->state = _hint_active;
					transition->ticks = 0;
				}
				else if (--transition->ticks <= 0)
				{
					transition->ticks = 0;
					transition->state = _hint_waiting;
					state->current_hint_index = NONE;
					state->elapsed_ticks = 0;
				}
				break;
			case _hint_pause:
				if (--transition->ticks <= 0)
				{
					transition->ticks = 0;
					transition->state = _hint_waiting;
				}
				break;
			}
		}

		/* Give credit for kills, reloads and team chat even if their hint is not the current one.
		   Clearing current_hint_index lets this pass recheck an incomplete hint even during a pause.
		   As in the original, reload and team chat can count twice in one tick. Kill tests consume their events. */
		for (long i = 0; i < k_player_hint_count; ++i)
		{
			if (i != state->current_hint_index)
			{
				if (!player_hint_is_complete(local_index, i))
				{
					switch (i)
					{
					case _hint_weapon_kill:
					case _hint_grenade_kill:
					case _hint_melee_kill:
					case _hint_reload:
					case _hint_team_chat:
						if (player_hint_has_met_goal(local_index, i))
							player_hint_advance_progress(i, state, player_hint_definition_at(i), &state->transitions[i]);
						break;
					}
				}
			}
		}
	}
}

// Saves each local player's hint progress only to the profile it came from.
// With flush clear, a change updates the slot immediately. During play the write waits
// for the next flush, even if the player makes no more progress. In the main menu or
// outside a game, the slot requests a save at once.
// The local settings are aligned this way to match the original's code.
// @retail 0x1e75d0 standard
void __stdcall player_hint_state_save_profiles(dword flush)
{
	__declspec(align(8)) s_player_profile settings;
	for (long index = local_player_next_inline(NONE); index != NONE; index = local_player_next_inline(index))
	{
		long player_index = index == NONE ? NONE : g_local_player_assignments->players_by_user[index];
		if (player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(player_index);
			long slot_index = player->controller_index;
			if (slot_index != NONE)
			{
				// The full slot includes the saved profile and its file index.
				s_player_slot_view *slot = (s_player_slot_view *)g_player_slots + slot_index;
				long profile_index;
				if (slot && (slot->flags & _player_slot_flag_signed_in))
				{
					settings = slot->profile;
					profile_index = slot->profile_index;
				}
				else
				{
					memset(&settings, 0, sizeof(settings));
					profile_index = NONE;
				}
				if (profile_index != NONE)
				{
					s_player_hint_state *state = &g_player_hint_globals->players[index];
					if (state->profile_index == profile_index)
					{
						bool changed = false;
						int comparison = memcmp(settings.hint_progress, state->hint_progress, sizeof(state->hint_progress));
						// Use byte addresses for the pending write to preserve the order of the profile accesses.
						if (comparison != 0)
						{
							memcpy(settings.hint_progress, state->hint_progress, sizeof(state->hint_progress));
							*((byte *)state + (long)offsetof(s_player_hint_state, progress_unsaved)) = 1;
							changed = true;
						}
						if (!flush)
						{
							if (changed)
								player_slot_change_profile(player->controller_index, &settings, profile_index);
						}
						else if (*((byte *)state + (long)offsetof(s_player_hint_state, progress_unsaved)))
						{
							// The slot writer takes the menu view of the same profile bytes.
							player_slot_store_profile(player->controller_index,
								(s_player_profile_settings *)&settings, profile_index);
							*((byte *)g_player_hint_globals + index * (long)sizeof(s_player_hint_state) +
								(long)offsetof(s_player_hint_state, progress_unsaved)) = 0;
						}
					}
				}
			}
		}
	}
}

// Records the request type and result at the current tick in the oldest of four slots.
// Ties go to the first slot with that time.
// @retail 0x1e6980
void player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result)
{
	long index = 0;
	long oldest = entries[0].time;
	if (entries[1].time < oldest)
	{
		index = 1;
		oldest = entries[1].time;
	}
	if (entries[2].time < oldest)
	{
		index = 2;
		oldest = entries[2].time;
	}
	if (entries[3].time < oldest)
	{
		index = 3;
	}
	entries[index].time = g_game_time_globals->game_time;
	entries[index].request_type = request_type;
	entries[index].result = result;
}

// @flags /O2 /arch:SSE /Gr
/* The port lets three or four players share a campaign made for two. Extra players start beside teammates,
   share the two roles known to level scripts and can wait offscreen for a place to return.
   Start at campaign_start_beside_teammate for spawning, campaign_script_units for the two roles
   and campaign_players_wait_for_riders for players who must wait for a ride to end.
   For where the AI keeps its records of the extra players, see campaign_reserve_extra_ai_players. */

#if GAME_BUILD

#include "base_definitions.h"
#include "campaign_players.h"
#include "game_state_memory.h"
#include "globals.h"
#include "hs_game_evaluators.h"
#include "hud_message_display.h"
#include "object_attachment.h"
#include "object_deletion.h"
#include "object_kinds.h"
#include "object_list_creation.h"
#include "object_datum.h"
#include "object_queries.h"
#include "player_datum.h"
#include "player_lifecycle.h"
#include "player_relocation.h"
#include "unit_record.h"
#include "script_object_list.h"
#include "player_interaction.h"

/* the players that a level has starting places for, and that its scripts know */
enum { k_level_player_count = 2 };

/* the same as in players_start_countdown */
#define k_respawn_delay_seconds 3.0f

void player_reserve_unit_for_respawn(long player_index, long target_object_index);
void players_start_countdown(void);

// Returns true when both the campaign limit and the player count exceed two in campaign play.
bool campaign_has_extra_players()
{
	return g_current_game->game_mode == _game_mode_campaign_level && port_campaign_players() > k_level_player_count
		&& g_local_player_assignments->player_count > k_level_player_count;
}

// Returns how many player slots the AI searches, including empty slots.
long campaign_ai_player_count()
{
	return campaign_has_extra_players() ? MAXIMUM_CAMPAIGN_PLAYERS : k_level_player_count;
}

s_ai_player *g_extra_ai_player_records;

// Sets aside the last two AI player records at the end of saved memory so the original blocks stay in place.
void campaign_reserve_extra_ai_players()
{
	s_ai_player *end = (s_ai_player *)(g_game_state_globals.base_address + k_game_state_cpu_bytes);

	g_extra_ai_player_records = end - (MAXIMUM_CAMPAIGN_PLAYERS - k_level_player_count);
}

// Positions the iterator before the first player slot.
static void players_iterator_begin(s_data_datum_iterator *iterator)
{
	iterator->data = g_player_records;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

// Returns the next player unit and leaves the iterator on its player, or returns NONE at the end.
static long next_player_unit(s_data_datum_iterator *iterator)
{
	while (data_datum_iterator_next(iterator))
		if (((s_player_datum *)iterator->datum)->unit_index != NONE)
			return ((s_player_datum *)iterator->datum)->unit_index;
	return NONE;
}

// Return the first other player's unit. Return NONE without extra players or if there is no teammate to start beside.
long campaign_find_unit_to_start_beside(long player_index)
{
	if (!campaign_has_extra_players())
		return NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long unit_index = next_player_unit(&iterator);
	return iterator.datum_index == player_index ? next_player_unit(&iterator) : unit_index;
}

// Returns true if the player has a unit reserved for the first spawn and a teammate to start beside.
bool campaign_first_unit_was_kept(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	return player->kept_unit_index != NONE && player->is_initial_spawn &&
		campaign_find_unit_to_start_beside(player_index) != NONE;
}

// Assigns the first starting place to a player without one and returns true if this is an initial spawn.
// The level must have a starting place and the player must have a teammate to start beside.
// On a later spawn the location can change even though the function returns false.
bool campaign_share_starting_place(long player_index, short *location_index)
{
	if (*location_index != NONE || g_scenario->starting_location_count <= 0 ||
		campaign_find_unit_to_start_beside(player_index) == NONE)
		return false;
	*location_index = 0;
	return PLAYER_DATUM_AT(player_index)->is_initial_spawn;
}

// Ends the wait for a ride and returns true if no move is needed or the player reaches a teammate.
// On later spawns the countdown has already chosen a grounded teammate for the move.
bool campaign_finish_spawn(long player_index, bool starts_beside_teammate)
{
	PLAYER_DATUM_AT(player_index)->waits_for_ride = false;
	return !starts_beside_teammate || campaign_start_beside_teammate(player_index);
}

// Returns the riding and placement retry flags as they stand before anyone respawns.
// The local assignments are the start of s_players_globals, which also holds the respawn flags.
s_campaign_respawn campaign_respawn_begin()
{
	s_campaign_respawn respawn;

	respawn.all_ride = campaign_all_players_ride();
	respawn.is_retry = ((s_players_globals *)g_local_player_assignments)->bypass_respawn_checks;
	return respawn;
}

// Returns true if the countdown must skip this player on this pass.
// First skip an initial spawn beside a teammate, which happens outside the countdown.
// On a placement retry, also skip fallen players. Neither case changes the countdown or *failed.
// Otherwise, if the player waits for a ride and everyone still rides, restart the countdown,
// set *failed and skip the player. All other cases leave *failed unchanged.
bool campaign_respawn_must_wait(s_campaign_respawn const *respawn, long player_index, bool *failed)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	if (player->is_initial_spawn && campaign_find_unit_to_start_beside(player_index) != NONE)
		return true;
	if (respawn->is_retry && campaign_player_has_fallen(player_index))
		return true;
	if (player->waits_for_ride && respawn->all_ride)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

		globals->bypass_respawn_checks = false;
		globals->respawn_delay_ticks = (long)(k_respawn_delay_seconds * g_game_time_globals->ticks_per_second + 0.5f);
		*failed = true;
		return true;
	}
	return false;
}

// Reserves the unit for the player and returns true in a campaign with extra players.
// Recomputes both death flags because player_reserve_unit_for_respawn clears them.
// target_index names the object supplied when reserving the unit. The countdown can choose
// a different teammate for placement. After the first spawn, NONE requests another placement attempt.
bool campaign_keep_unit(long player_index, long unit_index, long target_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	if (!campaign_has_extra_players())
		return false;
	player->kept_unit_index = unit_index;
	players_update_dead_flags();
	if (target_index == NONE && !player->is_initial_spawn)
		campaign_retry_placement();
	return true;
}

// Try each teammate in turn and return true if the new unit is placed beside one.
// If all attempts fail, keep the unit for a later spawn and remember the last teammate tried.
bool campaign_start_beside_teammate(long player_index)
{
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long last_teammate = NONE;
	long unit_index;
	while ((unit_index = next_player_unit(&iterator)) != NONE)
	{
		if (iterator.datum_index == player_index)
			continue;
		s_object_common_datum *unit = (s_object_common_datum *)object_try_get(unit_index, k_object_unit_mask);
		if (!unit)
			continue;
		last_teammate = unit_index;
		point3f position = unit->bounds_center;
		if (player_teleport_biped(player_index, last_teammate, &position))
			return true;
	}
	player_reserve_unit_for_respawn(player_index, last_teammate);
	return false;
}

// Fill the array with unit indices in player order. Leave NONE for missing units so the pairs stay intact.
// Players 1 and 3 form one pair, 2 and 4 the other.
static void campaign_player_units(long units[MAXIMUM_CAMPAIGN_PLAYERS])
{
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS; ++slot)
		units[slot] = NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS && data_datum_iterator_next(&iterator); ++slot)
		units[slot] = ((s_player_datum *)iterator.datum)->unit_index;
}

// Choose the units that represent the two players known to level scripts.
// Slot 0 takes player 1's unit or, failing that, player 3's. Slot 1 takes player 2's or player 4's.
// If one pair has no units and the other has both, the latter fills both slots.
static void campaign_script_units(long const units[MAXIMUM_CAMPAIGN_PLAYERS], long script_units[k_level_player_count])
{
	for (long pair = 0; pair < k_level_player_count; ++pair)
		script_units[pair] = units[pair] != NONE ? units[pair] : units[pair + k_level_player_count];
	if (script_units[0] == NONE && units[1] != NONE)
		script_units[0] = units[1 + k_level_player_count];
	if (script_units[1] == NONE && units[0] != NONE)
		script_units[1] = units[0 + k_level_player_count];
}

// Build the player list for a campaign with extra players and return true even if no units are available.
// Without extra players, leave the list alone and return false.
// Prepend the script pair last so slot 1 comes before slot 0 and both precede the extra units.
bool campaign_list_player_units(long list_index)
{
	if (!campaign_has_extra_players())
		return false;
	long units[MAXIMUM_CAMPAIGN_PLAYERS], script_units[k_level_player_count];
	campaign_player_units(units);
	campaign_script_units(units, script_units);
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS; ++slot)
		if (units[slot] != NONE && units[slot] != script_units[0] && units[slot] != script_units[1])
			object_list_prepend(list_index, units[slot]);
	for (long i = 0; i < k_level_player_count; ++i)
		if (script_units[i] != NONE)
			object_list_prepend(list_index, script_units[i]);
	return true;
}

// Returns the unit paired with one of the two original players, or NONE if there is no partner.
long campaign_script_partner(long unit_index)
{
	if (unit_index == NONE || !campaign_has_extra_players())
		return NONE;
	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	campaign_player_units(units);
	for (long slot = 0; slot < k_level_player_count; ++slot)
		if (units[slot] == unit_index)
			return units[slot + k_level_player_count];
	return NONE;
}

// After a script tries to move a teammate to a cutscene flag (a position and facing),
// try to place the follower beside the teammate's unit. Request another placement on failure.
// If the unit has lost its player, try the flag directly instead.
void campaign_player_follows_to_flag(long follower_unit, long placed_unit, short flag_index)
{
	s_unit_record *follower = (s_unit_record *)object_try_get(follower_unit, k_object_unit_mask);
	s_unit_record *placed = (s_unit_record *)object_try_get(placed_unit, k_object_unit_mask);
	if (!follower || !placed || flag_index == NONE)
		return;
	if (placed->controlling_player == NONE)
	{
		hs_object_apply_cutscene_flag(follower_unit, flag_index, true, true);
		return;
	}
	point3f position = placed->bounds_center;
	if (!player_teleport_biped(follower->controlling_player, placed_unit, &position))
		campaign_retry_placement();
}

// Hides or shows the extra player paired with this unit.
void campaign_players_hide_with_unit(long unit_index, bool hidden)
{
	long partner = campaign_script_partner(unit_index);
	if (partner != NONE)
		object_hide_or_show(partner, hidden);
}

/* ---- players kept back without their unit ----
   The unit is out of sight and out of the player's hands, but it stays the player's own. */

// Returns true if any player has this unit reserved for respawn in a campaign with extra players.
bool campaign_unit_is_kept(long unit_index)
{
	if (unit_index == NONE || !campaign_has_extra_players())
		return false;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	while (data_datum_iterator_next(&iterator))
		if (((s_player_datum *)iterator.datum)->kept_unit_index == unit_index)
			return true;
	return false;
}

// Forgets the reserved unit and requests its deletion when the campaign allows extra players.
void campaign_release_kept_unit(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->kept_unit_index != NONE && g_current_game->game_mode == _game_mode_campaign_level &&
		port_campaign_players() > k_level_player_count)
	{
		long unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		object_request_deletion(unit_index);
	}
}

// Return true if a player in a campaign with extra players has lost the unit after the initial spawn
// and has no unit kept for respawn. Waiting for either kind of placement does not count as dying.
bool campaign_player_has_fallen(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	return campaign_has_extra_players() && player->unit_index == NONE && player->kept_unit_index == NONE &&
		!player->is_initial_spawn;
}

// Requests another placement without the usual countdown or danger checks.
// Respawn flags and timers follow the local assignments in s_players_globals.
void campaign_retry_placement()
{
	// Make the request even on difficulties where a dead player cannot respawn. player_relocate_on_bsp_switch
	// does the same after a change of the loaded section of the level.
	// players_update_respawn_countdown still waits for a cutscene to end.
	s_players_globals *state = (s_players_globals *)g_local_player_assignments;
	state->is_respawn_pending = true;
	state->bypass_respawn_checks = true;
	state->respawn_delay_ticks = 0;
}

/* After a script orders a list of units into a vehicle, players outside the pair chosen by
   campaign_script_units wait for the ride to end and keep any units they have in reserve.
   The wait starts if either member of the pair heads the list and at least one entry request
   succeeds. accepted_entry_count includes requests accepted for later units on the list.
   The rider may still be climbing in.
   The countdown waits until at least one player has an unattached unit. Another player
   in a grounded vehicle can still supply the respawn position. An initial spawn can go ahead.
   The wait ends when the player has a unit again (player_spawn_unit). */
void campaign_players_wait_for_riders(long accepted_entry_count, long list_index)
{
	if (accepted_entry_count <= 0 || !campaign_has_extra_players())
		return;

	long reference_index;
	long head_unit_index = object_list_begin_walk(list_index, &reference_index);
	if (head_unit_index == NONE)
		return;

	long units[MAXIMUM_CAMPAIGN_PLAYERS], script_units[k_level_player_count];
	campaign_player_units(units);
	campaign_script_units(units, script_units);
	if (head_unit_index != script_units[0] && head_unit_index != script_units[1])
		return;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	while (data_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;
		if (player->unit_index != NONE)
		{
			if (player->unit_index == script_units[0] || player->unit_index == script_units[1])
				continue;
			player_reserve_unit_for_respawn(iterator.datum_index, head_unit_index);
		}
		player->waits_for_ride = true;
		// The ride can be long, so take the last prompt off the screen now.
		if (player->user_index != NONE)
			hud_prompt_set_visible(player->user_index, false);
	}
	((s_players_globals *)g_local_player_assignments)->is_respawn_pending = false;
	players_start_countdown();
}

// Return true if no player has an unattached unit, even if nobody has a unit.
// One unattached unit is enough to let the waiting players return.
bool campaign_all_players_ride()
{
	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	campaign_player_units(units);
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS; ++slot)
		if (units[slot] != NONE && object_get_root(units[slot]) == units[slot])
			return false;
	return true;
}

#endif

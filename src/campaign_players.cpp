// @flags /O2 /arch:SSE /Gr
/* A campaign for three or four players on one screen. The levels, their scripts and the respawn rules are made for
   two. Only the port has this file, and with one or two players nothing here takes part in the game. */

#if GAME_BUILD

#include "base_definitions.h"
#include "campaign_players.h"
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

/* the players that a level has starting places for, and that its scripts know */
enum { k_level_player_count = 2 };

void player_reserve_unit_for_respawn(long player_index, long target_index);
void players_start_countdown(void);

bool campaign_has_extra_players()
{
	return g_current_game->game_type == _game_state_campaign && port_campaign_players() > k_level_player_count
		&& ((s_players_globals *)g_local_player_assignments)->player_count > k_level_player_count;
}

long campaign_ai_player_count()
{
	return campaign_has_extra_players() ? MAXIMUM_CAMPAIGN_PLAYERS : k_level_player_count;
}

static void players_iterator_begin(s_data_datum_iterator *iterator)
{
	iterator->data = g_player_records;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

static long next_player_unit(s_data_datum_iterator *iterator)
{
	while (data_datum_iterator_next(iterator))
		if (((s_player_datum *)iterator->datum)->unit_index != NONE)
			return ((s_player_datum *)iterator->datum)->unit_index;
	return NONE;
}

// Once both starts are taken, try the first teammate who has a unit.
long campaign_find_unit_to_start_beside(long player_index)
{
	if (!campaign_has_extra_players())
		return NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long unit_index = next_player_unit(&iterator);
	return iterator.datum_index == player_index ? next_player_unit(&iterator) : unit_index;
}

// Try each live teammate before reserving the new unit for another attempt next tick.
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

// Preserve player order even when a player has no unit. Players 1 and 3 form one pair, 2 and 4 the other.
static void campaign_player_units(long units[MAXIMUM_CAMPAIGN_PLAYERS])
{
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS; ++slot)
		units[slot] = NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	for (long slot = 0; slot < MAXIMUM_CAMPAIGN_PLAYERS && data_datum_iterator_next(&iterator); ++slot)
		units[slot] = ((s_player_datum *)iterator.datum)->unit_index;
}

// Give each script slot the first available unit of its pair. If the pair is absent,
// a full pair on the other side can supply both slots.
static void campaign_script_units(long const units[MAXIMUM_CAMPAIGN_PLAYERS], long script_units[k_level_player_count])
{
	for (long pair = 0; pair < k_level_player_count; ++pair)
		script_units[pair] = units[pair] != NONE ? units[pair] : units[pair + k_level_player_count];
	if (script_units[0] == NONE && units[1] != NONE)
		script_units[0] = units[1 + k_level_player_count];
	if (script_units[1] == NONE && units[0] != NONE)
		script_units[1] = units[0 + k_level_player_count];
}

// Add the script pair last. Prepending puts the second player at the head of the list.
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

// Find the extra player paired with one of the two original players.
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

// Follow a teammate to a script flag. If the teammate lost control of the unit, try the flag directly.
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
	point3f position = ((s_object_common_datum *)placed)->bounds_center;
	if (!player_teleport_biped(follower->controlling_player, placed_unit, &position))
		campaign_retry_placement();
}

void campaign_players_hide_with_unit(long unit_index, bool hidden)
{
	long partner = campaign_script_partner(unit_index);
	if (partner != NONE)
		object_hide_or_show(partner, hidden);
}

// A unit waiting for a clear spawn stays hidden and belongs to its player.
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

void campaign_release_kept_unit(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->kept_unit_index != NONE && g_current_game->game_type == _game_state_campaign &&
		port_campaign_players() > k_level_player_count)
	{
		long unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		object_request_deletion(unit_index);
	}
}

// Waiting for an initial spawn or for room to place a kept unit does not count as dying.
bool campaign_player_has_fallen(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	return campaign_has_extra_players() && player->unit_index == NONE && player->kept_unit_index == NONE &&
		!player->is_initial_spawn;
}

void campaign_retry_placement()
{
	// As after a BSP switch, wait for the scene to end even on difficulties
	// where a dead player cannot respawn.
	s_players_globals *state = (s_players_globals *)g_local_player_assignments;
	state->is_respawn_pending = true;
	state->bypass_respawn_checks = true;
	state->respawn_delay_ticks = 0;
}

// When a script seats a player, hold back extra riders until a teammate is on foot.
// Players already without units wait too.
void campaign_players_wait_for_rider(long rider_index)
{
	if (rider_index == NONE || !campaign_has_extra_players())
		return;

	long units[MAXIMUM_CAMPAIGN_PLAYERS], script_units[k_level_player_count];
	campaign_player_units(units);
	campaign_script_units(units, script_units);
	if (rider_index != script_units[0] && rider_index != script_units[1])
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
			player_reserve_unit_for_respawn(iterator.datum_index, rider_index);
		}
		player->waits_for_ride = true;
		// The ride can be long, and nothing else takes the last prompt off the screen.
		if (player->user_index != NONE)
			hud_prompt_set_visible(player->user_index, false);
	}
	((s_players_globals *)g_local_player_assignments)->is_respawn_pending = false;
	players_start_countdown();
}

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

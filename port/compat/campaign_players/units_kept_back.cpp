/* A player who finds no room keeps the unit, out of sight, and gets the same one back. In the meantime it counts as
   the player's own. */

#include "game.h"
#include "game_option_records.h"
#include "object_memory_and_update.h"
#include "player_interaction.h"
#include "unit_object_type.h"

/* Send the first player to flag 8 and deny the third player room to follow. */
static void keep_third_player_at_flag()
{
	refused = 1 << 2;
	script_places(0, 8);
}

static void each_gets_the_own_unit_back()
{
	campaign_begin(4);
	keep_third_player_at_flag();
	check(PLAYER(2)->kept_unit_index == HANDLE(2) && players_state()->reserved_unit_index == NONE,
		"only the player who could not move keeps the unit");
	check(players_state()->is_respawn_pending && players_state()->bypass_respawn_checks &&
		!players_state()->respawn_delay_ticks, "a failed placement requests immediate respawn");
	refused |= 1 << 3;
	script_places(1, 9);
	check(PLAYER(2)->kept_unit_index == HANDLE(2) && PLAYER(3)->kept_unit_index == HANDLE(3),
		"two failures keep separate units");
	refused = 0;
	check(player_spawn_unit(HANDLE(3)) && player_spawn_unit(HANDLE(2)) && PLAYER(2)->unit_index == HANDLE(2) &&
		PLAYER(3)->unit_index == HANDLE(3) && PLAYER(2)->kept_unit_index == NONE,
		"each gets the same unit back in reverse order");
	refused = 1 << 3;
	script_places(1, 8);
	campaign_release_kept_unit(HANDLE(3));
	check(deleted == HANDLE(3) && PLAYER(3)->kept_unit_index == NONE, "a player who leaves gives up the hidden unit");
}

/* Once the scene ends, the kept unit moves beside the last grounded teammate on the first try. */
static void a_scene_holds_the_retry()
{
	campaign_begin(4);
	airborne = 1 << 3;
	keep_third_player_at_flag();
	refused = attempts = 0;
	scene = true;
	tick();
	check(!attempts && players_state()->is_respawn_pending, "a scene holds the retry");
	scene = false;
	tick();
	check(attempts == 1 && moved_to == 1 && !players_state()->is_respawn_pending && PLAYER(2)->unit_index == HANDLE(2),
		"the countdown moves once beside the last grounded teammate");
}

/* Checks that a kept unit and what it carries still belong to the player. The structure is the loaded section
   of the level. A change of structure can hide or delete what belongs to no player. */
static void a_change_of_structure_leaves_it()
{
	campaign_begin(4);
	keep_third_player_at_flag();
	check(object_is_tied_to_player(HANDLE(0)), "a unit on the map is its player's");
	check(object_is_tied_to_player(HANDLE(2)), "a unit kept back is its player's as well");
	check(!object_is_tied_to_player(HANDLE(MACHINE)), "a machine is nobody's");
	units[MACHINE].parent_index = HANDLE(2);
	check(object_is_tied_to_player(HANDLE(MACHINE)), "but what a kept unit carries is its player's");
	for (setting = 2; setting <= 4; ++setting)
	{
		campaign_begin(2);
		falls(1);
		check(!object_is_tied_to_player(HANDLE(1)), "a unit that died is nobody's", setting, 2);
	}
	setting = 4;
}

long unit_find_unused_weapon(long) { return NONE; }

/* Return the player's first loadout for the next level. Its field valid says whether
   the player has a loadout. Each call rebuilds the same options and overwrites
   the previous result. Copy the bytes before calling again to compare two results. */
static s_player_loadout const *taken_along(long number)
{
	static s_game_options next_level;
	memset(&next_level, 0, sizeof(next_level));
	for (long i = 0; i < MOST_PLAYERS; ++i)
	{
		memset(PLAYER(i)->key, 1 + i, sizeof(PLAYER(i)->key));
		memset(&next_level.players[i].id, 1 + i, sizeof(next_level.players[i].id));
	}
	players_save_loadouts(&next_level);
	return &next_level.players[number].loadouts[0];
}

static void the_next_level_gets_what_it_carries()
{
	campaign_begin(4);
	units[2].grenade_counts[0] = 1;
	units[2].grenade_counts[1] = 3;
	s_player_loadout const on_the_map = *taken_along(2);
	check(on_the_map.valid && on_the_map.grenades[0] == 1 && on_the_map.grenades[1] == 3,
		"a player takes the grenades along");
	keep_third_player_at_flag();
	check(!memcmp(&on_the_map, taken_along(2), sizeof(on_the_map)), "and does so where the unit is kept back");
	falls(3);
	check(!taken_along(3)->valid, "one who fell takes nothing along");
}

void campaign_test()
{
	each_gets_the_own_unit_back();
	a_scene_holds_the_retry();
	a_change_of_structure_leaves_it();
	the_next_level_gets_what_it_carries();
}

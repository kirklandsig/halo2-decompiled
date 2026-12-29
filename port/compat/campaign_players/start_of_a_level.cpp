/* In a campaign with extra players, a player without a starting place can start beside a teammate.
   Sharing a starting place requires at least one on the level. A kept unit can try again without one.
   Check the order of the attempts and when a player can try again. */

#include "game.h"

static void who_begins_beside_whom()
{
	for (setting = 2; setting <= 4; setting++)
		for (long players = 1; players <= setting; players++)
		{
			campaign_begin(players, players - 1);
			long beside = campaign_find_unit_to_start_beside(HANDLE(players - 1));
			check(beside == (players > 2 ? HANDLE(0) : NONE), "beside whom the last player begins", setting, players);
			campaign_begin(players, 0);
			beside = campaign_find_unit_to_start_beside(HANDLE(0));
			check(beside == (players > 2 ? HANDLE(1) : NONE), "beside whom the first player begins", setting, players);
		}
	setting = 4;
	multiplayer_begin(4);
	check(campaign_find_unit_to_start_beside(HANDLE(3)) == NONE, "nobody does in a multiplayer game");
}

static void no_room_at_the_start()
{
	campaign_begin(4);
	PLAYER(3)->is_initial_spawn = true;
	/* Attempts accumulate across the three placements, which try two, three and three teammates. */
	blocked = 1 << 0;
	check(campaign_start_beside_teammate(HANDLE(3)) && attempts == 2 && moved_to == 1 && !hidden_units(),
		"a second teammate has room");
	blocked = k_all_players;
	check(!campaign_start_beside_teammate(HANDLE(3)) && attempts == 5 && hidden_units() == 1 << 3 &&
		PLAYER(3)->kept_unit_index == HANDLE(3), "no room beside any teammate");
	blocked = (1 << 0) | (1 << 1);
	check(player_spawn_unit(HANDLE(3)) && moved_to == 2 && attempts == 8 && !PLAYER(3)->is_initial_spawn,
		"retry the initial placement with the same unit");
}

/* A player waiting for room at the start stays hidden until the opening scene ends. */
static void nobody_begins_in_a_scene()
{
	campaign_begin(4);
	PLAYER(3)->is_initial_spawn = true;
	refused = 1 << 3;
	campaign_start_beside_teammate(HANDLE(3));
	refused = attempts = 0;
	scene = true;
	wait_seconds(5);
	check(!attempts && hidden_units() == 1 << 3 && players_without_unit() == 1 << 3,
		"nobody begins in the middle of a scene");
	check(!everybody_has_fallen() && !somebody_has_fallen(), "nor counts as fallen until then");
	scene = false;
	tick();
	check(!hidden_units() && !players_without_unit(), "but as soon as it is over");
}

void campaign_test()
{
	who_begins_beside_whom();
	no_room_at_the_start();
	nobody_begins_in_a_scene();
}

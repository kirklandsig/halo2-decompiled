/* Tests when fallen campaign players can respawn. With four players, an immediate retry after a failed
   placement still leaves a fallen teammate waiting for the countdown and the usual safety checks. */

#include "game.h"
#include "player_interaction.h"

/* The third player finds no room at a flag, and the fourth has just died. */
static void one_kept_back_and_one_fallen()
{
	campaign_begin(4);
	refused = 1 << 2;
	script_places(0, 8);
	refused = 0;
	falls(3);
}

/* Check when the fallen player first tries to respawn. The usual countdown takes three seconds.
   The test level has no spawn locations. */
static void the_fallen_wait_for_their_own_countdown()
{
	one_kept_back_and_one_fallen();
	check(!everybody_has_fallen() && somebody_has_fallen(), "one has fallen, the other is kept back");
	enemy_near = true;
	tick();
	check(players_without_unit() == 1 << 3 && !spawn_tried,
		"the one kept back returns at once, the fallen one does not");
	wait_seconds(10);
	check(!spawn_tried, "nor later, with an enemy near");
	enemy_near = false;
	tick();
	check(spawn_tried == 1 << 3, "and returns when the enemy is gone");

	one_kept_back_and_one_fallen();
	wait_seconds(2);
	check(!spawn_tried, "with no enemy near the fallen one waits the usual seconds");
	wait_seconds(2);
	check(spawn_tried == 1 << 3, "and then returns");
}

/* While the game reverts to a checkpoint, a kept unit can return but a fallen player cannot respawn. */
static void the_fallen_stay_dead_on_legendary()
{
	one_kept_back_and_one_fallen();
	legendary = true;
	g_current_game->is_reverting = true;
	wait_seconds(5);
	check(players_without_unit() == 1 << 3 && !spawn_tried && somebody_has_fallen(),
		"on legendary a retry brings no fallen player back, and the game goes back to its checkpoint");
}

/* With only two players, a forced retry still lets a fallen player try to respawn immediately. */
static void two_player_retry_skips_the_countdown()
{
	campaign_begin(2);
	falls(1);
	players_state()->is_respawn_pending = true;
	players_state()->bypass_respawn_checks = true;
	tick();
	check(spawn_tried == 1 << 1, "a retry for two players is the original's", 4, 2);
}

void campaign_test()
{
	the_fallen_wait_for_their_own_countdown();
	the_fallen_stay_dead_on_legendary();
	two_player_retry_skips_the_countdown();
}

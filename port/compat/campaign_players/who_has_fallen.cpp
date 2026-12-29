/* Tests when fallen campaign players can respawn. With four players, an immediate retry after a failed
   placement still leaves a fallen teammate waiting for the countdown and the usual safety checks. */

#include "game.h"
#include "player_interaction.h"

/* The third player finds no room at a flag, and the fourth has just died. */
static void one_kept_back_and_one_fallen()
{
	campaign_begin(4);
	deny_third_player_room_to_follow();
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
		"the kept unit returns at once while the fallen player waits to respawn");
	wait_seconds(10);
	check(!spawn_tried, "no respawn attempt while an enemy stays near");
	enemy_near = false;
	tick();
	check(spawn_tried == 1 << 3, "the fallen player tries to respawn as soon as the enemy leaves");

	one_kept_back_and_one_fallen();
	wait_seconds(2);
	check(!spawn_tried, "even with no enemy near, two seconds is too soon to try");
	wait_seconds(2);
	check(spawn_tried == 1 << 3, "the fallen player has tried to respawn by four seconds");
}

/* While the game reverts to a checkpoint, a kept unit can return but a fallen player cannot respawn.
   The test sets the revert flag itself. */
static void the_fallen_stay_dead_on_legendary()
{
	one_kept_back_and_one_fallen();
	legendary = true;
	g_current_game->is_reverting = true;
	wait_seconds(5);
	check(players_without_unit() == 1 << 3 && !spawn_tried && somebody_has_fallen(),
		"during a checkpoint revert on Legendary, the kept unit returns and the fallen player makes no respawn attempt");
}

/* With only two players, a forced retry still lets a fallen player try to respawn immediately. */
static void two_player_retry_skips_the_countdown()
{
	campaign_begin(2);
	falls(1);
	players_state()->is_respawn_pending = true;
	players_state()->bypass_respawn_checks = true;
	tick();
	check(spawn_tried == 1 << 1, "a forced retry lets the second player try to respawn on the next tick", 4, 2);
}

void campaign_test()
{
	the_fallen_wait_for_their_own_countdown();
	the_fallen_stay_dead_on_legendary();
	two_player_retry_skips_the_countdown();
}

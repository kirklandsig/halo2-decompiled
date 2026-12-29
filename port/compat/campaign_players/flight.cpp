/* A flight script seats two players. Check who gets a seat, who waits and when the others can return.
   The game's respawn delay is three seconds. While everybody rides on the ground, each try starts it again.
   So 10 seconds show that nobody comes back, and 4 seconds are enough once somebody is on foot.
   While the vehicle is in the air the delay runs out, and 1 second is enough after that. */

#include "game.h"
#include "object_transforms.h"
#include "player_interaction.h"
#include "unit_script_functions.h"

void player_reserve_unit_for_respawn(long player_index, long target_object_index);

enum
{
	k_first_rider = 1 << 0,
	k_riders = k_first_rider | (1 << 1),
	k_waiting_players = k_all_players & ~k_riders,
	k_positive_airborne_ticks = 200  /* Any positive count keeps the vehicle in the air. */
};

static long seated;                   /* whom the script seated */

short vehicle_load_units_from_list(long, long, long list)
{
	long reference, unit = object_list_begin_walk(list, &reference);
	if (unit == NONE)
		return 0;
	long rider = slot_of(unit);
	seated |= 1 << rider;
	ride(rider, true);
	return 1;
}

/* Seat the player at this position in the script's current list. */
static void script_seats_player_at(long list_index)
{
	arguments[0].long_integer = HANDLE(MACHINE);
	arguments[2].long_integer = object_list_create();
	object_list_prepend(arguments[2].long_integer, HANDLE(script_player(list_index)));
	script_calls(g_hs_vehicle_load_units_signature);
}

static void both_seated()
{
	script_seats_player_at(1);
	script_seats_player_at(0);
}

static void who_rides_and_who_waits()
{
	s_players_globals *state = players_state();
	for (setting = 2; setting <= 4; setting++)
		for (long players = 2; players <= setting; players++)
		{
			long others = ((1 << players) - 1) & ~k_riders;
			campaign_begin(players);
			/* The script list puts the second player first because it prepends each unit. */
			check(script_player(0) == 1 && script_player(1) == 0,
				"a script's two players are the first two", setting, players);
			/* Check the end of the list for every player count. Only a four-player
			   game also checks the order of the extra players. */
			check(script_player(players) == -1 && (players < 4 || (script_player(2) == 3 && script_player(3) == 2)),
				"the list has the right length and the four-player order ends with slots 3 and 2", setting, players);

			seated = 0;
			both_seated();
			check(seated == k_riders, "the first two get the machines", setting, players);
			check(players_without_unit() == others && hidden_units() == others,
				"the others wait, and nobody sees them", setting, players);
			check(state->is_respawn_pending == (others != 0), "their wait has begun", setting, players);
			check(!everybody_has_fallen() && !somebody_has_fallen(), "none of them counts as fallen", setting, players);

			attempts = 0;
			wait_seconds(10);
			check(!attempts && players_without_unit() == others,
				"nobody comes back beside a machine on the ground", setting, players);
			units[MACHINE].airborne_ticks = k_positive_airborne_ticks;
			wait_seconds(10);
			e_respawn_block_reason reason = others ? _respawn_blocked_by_airborne_teammate : _respawn_clear;
			check(!attempts && state->respawn_block_reason == reason,
				"no move in the air, with the airborne reason set only if someone waits", setting, players);

			ride(0, false);
			wait_seconds(1);
			check(!players_without_unit() && moved == others && (!others || moved_to == 0.0f),
				"they come back beside the first who gets out", setting, players);
			check(!state->is_respawn_pending && PLAYER(players - 1)->unit_index == HANDLE(players - 1),
				"each in the same unit", setting, players);
		}
	setting = 4;
}

/* Waiting players cannot keep the team alive when both riders fall. */
static void both_riders_fall()
{
	campaign_begin(4);
	both_seated();
	falls(0);
	check(!everybody_has_fallen() && somebody_has_fallen(), "one rider has fallen");
	falls(1);
	check(everybody_has_fallen(), "with both riders the team has fallen");
}

/* A rider who finds no room on exit can return as soon as the vehicle is grounded.
   The other players still wait for a teammate on foot. */
static void a_rider_without_room()
{
	campaign_begin(4);
	both_seated();
	units[MACHINE].airborne_ticks = k_positive_airborne_ticks;
	player_set_unit(HANDLE(0), NONE);
	PLAYER(0)->kept_unit_index = HANDLE(0);
	players_state()->bypass_respawn_checks = true;
	ride(0, false);
	wait_seconds(5);
	check(players_without_unit() == (k_waiting_players | k_first_rider),
		"nobody comes back beside a machine in the air");
	units[MACHINE].airborne_ticks = 0;  /* Ground the vehicle without simulating a collision. */
	wait_seconds(1);
	check(players_without_unit() == k_waiting_players && moved == k_first_rider,
		"only the rider returns when the vehicle is back on the ground");
	wait_seconds(4);
	check(!players_without_unit(), "and the others some seconds later, with a teammate on foot");
}

/* Without a script seating the riders, a failed placement beside the car retries on the next tick. */
static void no_room_beside_a_car()
{
	campaign_begin(4);
	ride(0, true);
	ride(1, true);
	ride(2, true);
	player_reserve_unit_for_respawn(HANDLE(3), HANDLE(0));
	players_state()->is_respawn_pending = true;
	blocked = k_all_players | (1 << MACHINE);
	tick();
	blocked = 0;
	check(players_without_unit() == 1 << 3, "no room beside a car");
	tick();
	check(!players_without_unit() && moved_to == (real)MACHINE, "and the next try comes at once");
}

/* The flight also delays a retry already pending at a script flag. The script places player 0 at flag 8,
   and player 2, the partner of player 0, finds no room there. */
static void no_room_before_the_flight()
{
	campaign_begin(4);
	deny_third_player_room_to_follow();
	refused = attempts = 0;
	both_seated();
	wait_seconds(10);
	check(!attempts && players_without_unit() == k_waiting_players, "a retry from before the flight waits as well");
}

/* A fallen player must also wait. Respawning on foot would let the others return early. */
static void somebody_fell_before_the_flight()
{
	campaign_begin(4);
	falls(2);
	both_seated();
	wait_seconds(10);
	check(!spawn_tried && players_without_unit() == k_waiting_players,
		"the third player makes no respawn attempt while the first two ride");
	ride(0, false);
	wait_seconds(4);
	check(spawn_tried == 1 << 2 && players_without_unit() == 1 << 2,
		"once a teammate is on foot, the fourth returns and the third tries to respawn but still has no unit");

	campaign_begin(3);
	falls(1);
	falls(2);
	script_seats_player_at(0);
	wait_seconds(10);
	check(!spawn_tried, "neither fallen player tries to respawn while the survivor rides", 4, 3);
}

/* An initial spawn clears the wait for a ride, so a later death follows the usual respawn rules. */
static void a_new_start_ends_the_wait()
{
	campaign_begin(4);
	both_seated();
	PLAYER(2)->is_initial_spawn = true;
	tick();
	check(players_without_unit() == 1 << 3, "the third player begins");
	falls(2);
	wait_seconds(10);
	check(spawn_tried == 1 << 2, "after a fresh start the third player tries to respawn while the first two ride");
}

static long prompts;                  /* whose screen shows a prompt */

void hud_prompt_set_visible(long user_index, bool is_visible)
{
	prompts = is_visible ? prompts | 1 << user_index : prompts & ~(1 << user_index);
}

static void waiting_players_lose_their_prompts()
{
	campaign_begin(4);
	prompts = k_all_players;
	for (long i = 0; i < 4; ++i)
		PLAYER(i)->user_index = (short)i;
	both_seated();
	check(prompts == k_riders, "the last prompt leaves the screen of those who wait");
}

void campaign_test()
{
	who_rides_and_who_waits();
	both_riders_fall();
	a_rider_without_room();
	no_room_beside_a_car();
	no_room_before_the_flight();
	somebody_fell_before_the_flight();
	a_new_start_ends_the_wait();
	waiting_players_lose_their_prompts();
}

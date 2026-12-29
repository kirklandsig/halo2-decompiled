/* A level script acts on two players. The third follows the first and the fourth follows the second.
   Check the pairs when a player falls or finds no room at a flag. */

#include "game.h"
#include "unit_request_dispatch.h"

static long reached, calls;           /* mask of players reached and total number of calls to them */

static void reaches(long unit)
{
	if (unit == NONE)
		return;
	reached |= 1 << slot_of(unit);
	++calls;
}

/* Record a request to leave a vehicle. This takes the place of the function in game.cpp.
   campaign_players_test.py links the test first, and the first definition wins. */
bool unit_request_by_type(long unit, long type)
{
	if (type == _unit_request_vehicle_exit)
		reaches(unit);
	return true;
}
void unit_apply_starting_profile(long unit, short, bool, bool) { reaches(unit); }
void unit_set_motion_stopped(long unit, bool) { reaches(unit); }
void unit_leave_seat_by_mode(long unit, short) { reaches(unit); }
long unit_get_player_index(long unit) { return unit; }
void hud_nav_set_player_waypoint(long player, short, short, long, real) { reaches(player); }
void hud_nav_remove_player_waypoint(long player, short, long) { reaches(player); }

static void who_goes_along()
{
	for (setting = 2; setting <= 4; setting++)
		for (long players = 1; players <= setting; players++)
		{
			long third = players > 2 ? 1 << 2 : 0;
			campaign_begin(players);
			campaign_players_hide_with_unit(HANDLE(0), true);
			check(hidden_units() == third, "who is hidden with a unit that a scene hides", setting, players);
			campaign_players_hide_with_unit(HANDLE(0), false);
			check(hidden_units() == 0, "and shown with it", setting, players);
			script_places(0, 8);
			check(moved == (1 | third) && moved_to == 8, "who follows a unit that a script placed", setting, players);
			campaign_begin(players);
			script_places(MACHINE, 8);
			campaign_players_hide_with_unit(HANDLE(MACHINE), true);
			campaign_players_hide_with_unit(NONE, true);
			check(!moved && !hidden_units(), "nobody follows what is no player's", setting, players);
		}
	setting = 4;
	multiplayer_begin(4);
	campaign_players_hide_with_unit(HANDLE(0), true);
	script_places(0, 8);
	check(!hidden_units() && moved == 1, "a multiplayer game");

	campaign_begin(4, 0);
	campaign_players_hide_with_unit(HANDLE(1), true);
	check(hidden_units() == 1 << 3, "with the first player fallen the fourth follows the second");
	campaign_begin(4);
	campaign_players_hide_with_unit(HANDLE(2), true);
	script_places(3, 8);
	check(!hidden_units() && moved == 1 << 3, "an extra player acts alone");
	script_places(0, 8);
	script_places(1, 9);
	check(moved == k_all_players && place_of(2) == 8 && place_of(3) == 9 && attempts == 5, "one companion per flag");
}

/* Tries to move the script's two players to their respective flags in the requested order.
   Each move looks up its player afresh because a failed first move can change the list. */
static void script_places_both(long first_list_index, long second_list_index)
{
	script_places(script_player(first_list_index), 8 + first_list_index);
	script_places(script_player(second_list_index), 8 + second_list_index);
}

static void who_goes_along_when_somebody_is_missing()
{
	campaign_begin(4);
	falls(0);
	check(script_player(0) == 1 && script_player(1) == 2, "the third player stands for a fallen first");
	script_places_both(0, 1);
	check(place_of(1) == 8 && place_of(3) == 8 && place_of(2) == 9, "and the fourth still goes with the second");
	campaign_begin(4);
	falls(1);
	check(script_player(0) == 3 && script_player(1) == 0, "the fourth player stands for a fallen second");
	script_places_both(0, 1);
	check(place_of(0) == 9 && place_of(2) == 9 && place_of(3) == 8, "and the third still goes with the first");
	campaign_begin(4);
	falls(1);
	falls(3);
	check(script_player(0) == 2 && script_player(1) == 0 && script_player(2) == -1,
		"with a whole pair fallen a script knows the other two");
	falls(0);
	check(script_player(0) == 2 && script_player(1) == -1, "and one alone is its only player");

	/* Try both flag orders. Only the player who finds no room should stay behind. */
	for (long without_room = 0; without_room < 4; ++without_room)
		for (long first_list_index = 0; first_list_index < 2; ++first_list_index)
		{
			campaign_begin(4);
			refused = 1 << without_room;
			script_places_both(first_list_index, 1 - first_list_index);
			check(moved == (k_all_players & ~refused) && players_without_unit() == refused,
				"with no room for one of the four a script still takes all the others along");
		}

	/* If the second and fourth players cannot move, the first and third must still reach flag 9. */
	campaign_begin(4);
	refused = 1 << 1 | 1 << 3;
	script_places_both(0, 1);
	check(place_of(0) == 9 && place_of(2) == 9, "nor does a pair without room leave the other pair behind");
}

static void two_script_calls_reach_all_four_players()
{
	s_hs_builtin_signature const *actions[] = {
		&g_hs_unit_exit_mode_signature, &g_hs_unit_stop_motion_signature, &g_hs_unit_starting_profile_signature,
		&g_hs_player_mark_flag_signature, &g_hs_player_mark_object_signature,
		&g_hs_player_unmark_flag_signature, &g_hs_player_unmark_object_signature,
		&g_hs_unit_request_exit_signature
	};
	campaign_begin(4);
	for (long i = 0; i < MOST_PLAYERS; ++i)
		ride(i, true);
	for (long i = 0; i < NUMBEROF(actions); ++i)
	{
		/* Marking a waypoint takes the unit as its second argument. The other actions take it first. */
		bool mark = actions[i] == &g_hs_player_mark_flag_signature || actions[i] == &g_hs_player_mark_object_signature;
		reached = calls = 0;
		for (long player = 0; player < 2; ++player)
		{
			arguments[0].bits = arguments[1].bits = 0;
			arguments[mark ? 1 : 0].long_integer = HANDLE(player);
			script_calls(*actions[i]);
		}
		check(reached == k_all_players && calls == 4, "each player gets the script action once");
	}
	for (long player = 0; player < 2; ++player)
	{
		arguments[0].long_integer = HANDLE(player);
		arguments[1].short_integer = 0; /* face flag 0 */
		script_calls(g_hs_object_orientation_signature);
	}
	check(turned == k_all_players && !attempts, "and turns to a flag");
	campaign_begin(4);
	script_places(0, NONE);
	check(!attempts && !turned, "neither player moves or turns for a missing flag");
}

void campaign_test()
{
	who_goes_along();
	who_goes_along_when_somebody_is_missing();
	two_script_calls_reach_all_four_players();
}

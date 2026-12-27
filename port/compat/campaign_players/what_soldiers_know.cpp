/* Checks that the AI keeps a separate record and seat reservation for each campaign player.
   The first two records occupy the original block. The extra two sit at the end of saved memory. */

#include "game.h"
#include "ai.h"
#include "ai_player_vehicle_events.h"
#include "ai_vehicle_events.h"

void ai_globals_clear();
void ai_globals_initialize_for_new_map();

static s_ai_player first_two[2], others[2];
static s_ai_globals soldiers;
s_ai_globals *g_ai_shared_state = &soldiers;

void unit_rider_iterator_begin(struct s_object_child_iterator *, long) {}
bool unit_rider_iterator_next(struct s_object_child_iterator *) { return false; }

static void level_begins(long players)
{
	campaign_begin(players);
	g_ai_player_records.first_two = first_two;
	g_extra_ai_player_records = others;
	ai_globals_initialize_for_new_map();
	soldiers.active = true;
}

static bool has_own_ai_record(long number)
{
	s_ai_player *record = ai_player_get(HANDLE(number));
	return record == &g_ai_player_records[number] && record->player_index == HANDLE(number);
}

static void each_player_is_known()
{
	for (long players = 1; players <= 4; ++players)
	{
		level_begins(players);
		for (long i = 0; i < players; ++i)
			check(has_own_ai_record(i), "each player has a record", 4, players);
	}

	/* Clear the AI records before anyone joins. The extra slots must be free when players join later. */
	campaign_begin(4);
	memset(others, 0, sizeof(others));
	players_state()->player_count = 0;
	ai_globals_clear();
	for (long i = 0; i < 4; ++i)
	{
		players_state()->player_count++;
		ai_player_add(HANDLE(i));
	}
	check(has_own_ai_record(2) && has_own_ai_record(3), "also where they come one by one");
}

static void a_seat_is_held_for_ten_seconds()
{
	for (long i = 0; i < 4; ++i)
	{
		level_begins(4);
		ai_player_vehicle_exited(HANDLE(i), HANDLE(MACHINE), 1);
		s_ai_player *player = ai_player_get(HANDLE(i));
		check(player && player->reserved_vehicle_index == HANDLE(MACHINE) && player->reserved_seat_index == 1,
			"a seat is held for each player");
		units[MACHINE].bounds_center.x = 50.0f;      /* Put the vehicle far enough away for the timer to run. */
		for (long t = 0; t < 10 * TEST_TICKS_PER_SECOND - 1; ++t)
			ai_players_update_vehicles();
		check(player && player->reserved_vehicle_index == HANDLE(MACHINE), "for ten seconds");
		ai_players_update_vehicles();
		check(player && player->reserved_vehicle_index == NONE, "and then no longer");
	}
}

/* Checks that the AI ignores the extra player records in a two-player game. A save can leave them
   full of zeros, which would make ai_player_get(0) find a player who is absent. */
static void with_two_players_the_others_do_not_exist()
{
	level_begins(2);
	memset(others, 0, sizeof(others));
	for (long t = 0; t < TEST_TICKS_PER_SECOND; ++t)
		ai_players_update_vehicles();
	ai_players_unit_deleted(0);
	static s_ai_player zeros[2];
	check(!memcmp(others, zeros, sizeof(others)) && !ai_player_get(0) && !ai_player_get(NONE),
		"with two players nobody looks at the others", 4, 2);
}

void campaign_test()
{
	each_player_is_known();
	a_seat_is_held_for_ten_seconds();
	with_two_players_the_others_do_not_exist();
}

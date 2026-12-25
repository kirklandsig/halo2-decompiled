#!/usr/bin/env python3
"""port/compat/campaign_players_test.py: what the game's source does with three and four players in a campaign, by the
setting HALO2_PORT_CAMPAIGN_PLAYERS (include/campaign_players.h), and that without it nothing changes.

The game's own session, spawn, relocation and script functions run on a made-up game, whose setting the test chooses:

- how many players the options of a campaign may have, which the game asks as a level begins and at each checkpoint;
- beside whom a player begins who found no free starting place;
- that a script's two players are the first two, and who acts with each of them;
- which unit a player gets back after a move fails;
- who rides where a script has a machine for each of two, how the others wait, and when they come back.

    python3 port/compat/campaign_players_test.py

Needs clang with a 32-bit host C library; no game data."""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

SOURCES = ("src/session_options.cpp", "src/player_relocation.cpp", "src/record_pool.cpp", "src/hs_game_evaluators.cpp",
           "src/player_lifecycle.cpp", "src/player_interaction.cpp", "src/object_list_creation.cpp",
           "src/object_list_storage.cpp", "src/script_object_list.cpp")
TEST = r"""
#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include "session_options.h"
#include "player_datum.h"
#include "unit_record.h"
#include "record_pool.h"
#include "player_relocation.h"
#include "player_lifecycle.h"
#include "object_deletion.h"
#include "hs_game_evaluators.h"
#include "object_list_creation.h"
#include "script_object_list.h"
#include "unit_script_functions.h"
#include <string.h>
extern "C" int __cdecl printf(char const *format, ...);
extern "C" int __cdecl fflush(void *file);

/* the setting, as port/runtime/console.c would answer it */
static long setting;
extern "C" long __cdecl port_campaign_players(void) { return setting; }

static int failed;
static void check(bool right, char const *what, long asked, long players)
{
	if (right)
		return;
	failed++;
	printf("FAIL: %s (setting %ld, %ld players)\n", what, asked, players);
	fflush(0);
}

/* ---- the options of a campaign ---- */

static bool campaign_is_valid(long players)
{
	static s_session_options options;
	memset(&options, 0, sizeof(options));
	options.type = 1;
	options.updates_per_second = 30;
	strcpy(options.name, "a");
	options.is_cooperative = players > 1;
	options.machine_mask = 1;
	options.local_machine_valid = true;
	memset(&options.machines[0], 1, sizeof(options.machines[0]));
	for (long i = 0; i < players; i++)
	{
		options.players[i].active = true;
		options.players[i].index = (short)(i % 4);
		options.players[i].machine = options.machines[0];
		memset(&options.players[i].id, 1 + i, sizeof(options.players[i].id));
	}
	return session_options_are_valid(&options);
}

/* ---- a made-up game: the players' records and a unit for each, at x = its player's number ---- */

#define MOST 4
#define UNIT 0x10000
static vector3f up = { 0.0f, 0.0f, 1.0f }, zero;
s_current_game *g_current_game;
static s_game_time_globals game_time;
s_game_time_globals *g_game_time_globals = &game_time;
void object_make_active(long) {}
bool object_root_is_in_clusters(long) { return false; }
void object_refresh_cluster_record(long) {}
static long deleted;
void object_request_deletion(long index) { deleted = index; }
s_loaded_scenario *g_scenario;
s_record_pool *g_player_records, *g_object_headers;
vector3f *g_real_math_up3d = &up, *g_real_math_zero_vector3d = &zero;
short g_scenario_loaded_structure;
static s_vehicle_record units[MOST + 1];        /* the last is nobody's: a machine */
static byte headers[(MOST + 1) * 12], records[MOST * sizeof(s_player_datum)];
static dword used[1];
static long blocked, riding, attempts;
static bool scene;
bool cutscene_is_playing() { return scene; }
bool __stdcall units_find_attacking_or_dying(long *) { return false; }
bool ai_is_respawn_blocked() { return false; }
bool biped_is_airborne(long index) { return index == (UNIT | 3); }
void players_update_respawn_countdown();
static long globals[0x130 / 4];
s_index_table *g_local_player_assignments = (s_index_table *)globals;
static long hidden, moved;                      /* bits: whose unit was hidden, whose was moved */
static real moved_to;

/* (inline in src/data_iterator.cpp, so no object of the game's has it to link with) */
__attribute__((used)) bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->index = record_pool_get_next_used_index(iterator->data, iterator->index + 1);
	iterator->datum = iterator->index == NONE ? NULL : iterator->data->data + iterator->index * iterator->data->size;
	iterator->datum_index = iterator->index == NONE ? NONE : UNIT | iterator->index;
	return iterator->datum != NULL;
}
s_object *object_try_get(long index, dword kinds)
{
	bool machine = (index & 0xffff) == MOST;
	if (index == NONE || (kinds == k_object_biped_flag && machine) || (kinds == k_object_vehicle_flag && !machine))
		return NULL;
	return (s_object *)&units[index & 0xffff];
}
long object_get_root(long index) { return riding & (1 << (index & 0xffff)) ? UNIT | MOST : index; }
void player_set_unit(long player, long index) { PLAYER_DATUM_AT(player)->unit_index = index; }
void players_update_dead_flags();
void object_make_inactive(long) {}
s_object *object_get(long index) { return object_try_get(index, 3); }
static void record(long unit);
bool unit_request_by_type(long unit, long type)
{
	if (type == 0x1d)
		record(unit);
	return true;
}
void object_hide_or_show(long index, bool hide) { hidden = hide ? hidden | 1 << (index & 0xffff) : hidden & ~(1 << (index & 0xffff)); }
bool __stdcall object_move_to_clear_spot(long index, long, point3f const *position, point3f *, real, real, bool)
{
	attempts++;
	if (blocked & (1 << (long)position->x))
		return false;
	moved |= 1 << (index & 0xffff);
	moved_to = position->x;
	return true;
}
bool object_get_platform_velocity(long, vector3f *, bool) { return false; }
/* a place beside a machine: its middle, as nothing here has a size */
static byte machine_definition[0x300];
static s_tag_instance machine_tag;
s_tag_instance *g_tag_instances = &machine_tag;
static s_random_globals random_globals;
s_random_globals *g_random_seeds = &random_globals;
vector3f g_random_unit_vector_table[1026];
real vector3f_normalize_get_length(vector3f *) { return 1.0f; }
void matrix4x3_from_position_and_axes(transform4x3f *frame, point3f const *position, vector3f const *, vector3f const *)
{
	memset(frame, 0, sizeof(*frame));
	frame->position = *position;
}
void player_reserve_unit_for_respawn(long player_index, long target_index);

/* the lists of objects that scripts work with: the game's own, of the sizes it gives them */
static s_record_pool list_heads, list_references;
s_record_pool *g_object_list_headers = &list_heads, *g_object_list_references = &list_references;
static byte head_records[48 * 12], reference_records[128 * 12];
static dword heads_used[2], references_used[4];

static void object_pool_begin(s_record_pool *pool, byte *data, dword *bitmap, long count)
{
	memset(pool, 0, sizeof(*pool));
	memset(data, 0, count * 12);
	memset(bitmap, 0, (count + 31) / 32 * 4);
	pool->maximum_count = count;
	pool->size = 12;
	pool->valid = true;
	pool->next_salt = 1;
	pool->data = data;
	pool->bitmap = bitmap;
}

static void object_lists_begin()
{
	object_pool_begin(&list_heads, head_records, heads_used, 48);
	object_pool_begin(&list_references, reference_records, references_used, 128);
}

static void game_begin(long state, long players, long without_unit)
{
	static s_record_pool pool, objects;
	static s_current_game options;
	static s_loaded_scenario scenario;
	memset(records, 0, sizeof(records));
	memset(globals, 0, sizeof(globals));
	globals[0] = players;
	globals[0xac / 4] = NONE;
	blocked = riding = attempts = 0;
	options.game_type = state;
	g_current_game = &options;
	g_scenario = &scenario;
	pool.maximum_count = MOST;
	pool.size = sizeof(s_player_datum);
	pool.high_water_index = pool.actual_count = players;
	pool.data = records;
	pool.bitmap = used;
	used[0] = (1 << players) - 1;
	g_player_records = &pool;
	objects.data = headers;
	g_object_headers = &objects;
	for (long i = 0; i <= MOST; i++)
	{
		*(byte **)(headers + i * 12 + 8) = (byte *)&units[i];
		((s_object_common_datum *)&units[i])->bounds_center.x = (real)i;
		((s_object_common_datum *)&units[i])->parent_index = NONE;
		units[i].airborne_ticks = 0;
		units[i].controlling_player = i < players ? UNIT | i : NONE;
	}
	for (long i = 0; i < players; i++)
	{
		s_player_datum *player = (s_player_datum *)(records + i * sizeof(s_player_datum));
		*(short *)player = UNIT >> 16;
		player->flags_word = 1;
		player->unit_index = i == without_unit ? NONE : UNIT | i;
		player->user_index = NONE;
		player->kept_unit_index = NONE;
	}
	hidden = moved = 0;
	moved_to = -1.0f;
	object_lists_begin();
	machine_tag.bytes = machine_definition;
}

/* Give each script call the same four arguments and record which units it reaches. */
extern real const g_player_look_pitch_threshold = 0;
static long arguments[4], affected, calls;
s_hs_builtin_signature *g_hs_functions_table[1];
long *__stdcall hs_evaluate_frame_collect_parameters(long, short, short const *, bool) { return arguments; }
void hs_thread_return_value(long, long) {}
static void record(long unit)
{
	if (unit != NONE)
	{
		affected |= 1 << (unit & 0xffff);
		++calls;
	}
}
void unit_apply_starting_profile(long unit, short, bool, bool) { record(unit); }
void unit_set_motion_stopped(long unit, bool) { record(unit); }
void unit_leave_seat_by_mode(long unit, short) { record(unit); }
long unit_get_player_index(long unit) { return unit; }
void hud_nav_set_player_waypoint(long player, short, short, long, real) { record(player); }
void hud_nav_remove_player_waypoint(long player, short, long) { record(player); }
void __stdcall hs_object_apply_cutscene_flag(long unit, short, bool, bool) { record(unit); }

static void script_actions()
{
	s_hs_builtin_signature const *actions[] = {
		&g_hs_unit_exit_mode_signature, &g_hs_unit_stop_motion_signature, &g_hs_unit_starting_profile_signature,
		&g_hs_player_mark_flag_signature, &g_hs_player_mark_object_signature,
		&g_hs_player_unmark_flag_signature, &g_hs_player_unmark_object_signature,
		&g_hs_object_orientation_signature, &g_hs_unit_request_exit_signature
	};
	for (long i = 0; i < MOST; ++i)
		((s_object_common_datum *)&units[i])->parent_index = UNIT | MOST;
	for (long i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i)
	{
		g_hs_functions_table[0] = (s_hs_builtin_signature *)actions[i];
		affected = calls = 0;
		for (long player = 0; player < 2; ++player)
		{
			arguments[0] = arguments[1] = 0;
			bool mark = actions[i] == &g_hs_player_mark_flag_signature || actions[i] == &g_hs_player_mark_object_signature;
			arguments[mark ? 1 : 0] = UNIT | player;
			actions[i]->evaluate(0, 0, false);
		}
		check(affected == 15 && calls == 4, "each player gets the script action once", 4, 4);
	}
	arguments[0] = UNIT;
	arguments[1] = NONE;
	g_hs_functions_table[0] = (s_hs_builtin_signature *)&g_hs_place_at_flag_builtin;
	g_hs_place_at_flag_builtin.evaluate(0, 0, false);
	check(!attempts, "no partner moves for a missing flag", 4, 4);
}

/* ---- a flight: a script puts each of its two players into a machine ---- */

long object_list_from_players();
static long seated;                            /* bits: whom the script seated */

static void ride(long player, bool on)
{
	riding = on ? riding | 1 << player : riding & ~(1 << player);
	((s_object_common_datum *)&units[player])->parent_index = on ? UNIT | MOST : NONE;
}

short vehicle_load_units_from_list(long, long, long list)
{
	long reference, unit = script_list_head_object(list, &reference);
	if (unit == NONE)
		return 0;
	seated |= 1 << (unit & 0xffff);
	ride(unit & 0xffff, true);
	return 1;
}

/* the player that a script finds at a place of its list, or -1 */
static long script_player(long place)
{
	long reference, unit = script_list_head_object(object_list_from_players(), &reference);
	while (place-- > 0 && unit != NONE)
		unit = object_list_advance_reference(&reference);
	return unit == NONE ? -1 : unit & 0xffff;
}

static void script_seats(long place)
{
	arguments[0] = UNIT | MOST;
	arguments[2] = object_list_create();
	object_list_prepend(arguments[2], UNIT | script_player(place));
	g_hs_functions_table[0] = (s_hs_builtin_signature *)&g_hs_vehicle_load_units_signature;
	g_hs_vehicle_load_units_signature.evaluate(0, 0, false);
}

/* the ticks of so many seconds, for the wait of the players who have no unit */
static void wait_seconds(long seconds)
{
	for (long tick = 0; tick < seconds * 30; ++tick)
		players_update_respawn_countdown();
}

static long players_without_unit()
{
	long who = 0;
	for (long i = 0; i < *globals; ++i)
		if (PLAYER_DATUM_AT(UNIT | i)->unit_index == NONE)
			who |= 1 << i;
	return who;
}

static void flights()
{
	byte *state = (byte *)globals;
	game_time.ticks_per_second = 30.0f;
	for (setting = 2; setting <= 4; setting++)
		for (long players = 2; players <= setting; players++)
		{
			long others = (1 << players) - 1 & ~3;
			game_begin(1, players, NONE);
			check(script_player(0) == 1 && script_player(1) == 0, "a script's two players are the first two", setting, players);
			check(script_player(players) == -1 && (players < 4 || (script_player(2) == 3 && script_player(3) == 2)),
				"the others come behind them, each once", setting, players);

			seated = 0;
			script_seats(1);
			script_seats(0);
			check(seated == 3, "the first two get the machines", setting, players);
			check(players_without_unit() == others && hidden == others, "the others wait, and nobody sees them", setting, players);
			check(state[0x9e] == (others != 0), "their wait has begun", setting, players);
			check(!state[4] && !state[5], "none of them counts as fallen", setting, players);

			attempts = 0;
			wait_seconds(10);
			check(!attempts && players_without_unit() == others, "nobody comes back beside a machine on the ground", setting, players);
			units[MOST].airborne_ticks = 200;
			wait_seconds(10);
			check(!attempts && *(short *)(state + 0x9c) == (others ? 6 : 0), "nor in the air, and the screen says why", setting, players);

			ride(0, false);
			wait_seconds(1);
			check(!players_without_unit() && moved == others && (!others || moved_to == 0.0f),
				"they come back beside the first who gets out", setting, players);
			check(!state[0x9e] && PLAYER_DATUM_AT(UNIT | (players - 1))->unit_index == (UNIT | (players - 1)),
				"each in the same unit", setting, players);
		}

	/* the team has fallen when both riders have: the game then goes back to the last checkpoint */
	setting = 4;
	game_begin(1, 4, NONE);
	script_seats(1);
	script_seats(0);
	player_set_unit(UNIT, NONE);
	players_update_dead_flags();
	check(!state[4] && state[5], "one rider has fallen", 4, 4);
	player_set_unit(UNIT | 1, NONE);
	players_update_dead_flags();
	check(state[4], "with both riders the team has fallen", 4, 4);

	/* one rider got out where there was no room, and comes back beside the other's machine as it touches a wall */
	game_begin(1, 4, NONE);
	script_seats(1);
	script_seats(0);
	units[MOST].airborne_ticks = 200;
	player_set_unit(UNIT, NONE);
	PLAYER_DATUM_AT(UNIT)->kept_unit_index = UNIT;
	state[0x9f] = true;
	ride(0, false);
	wait_seconds(5);
	check(players_without_unit() == 13, "nobody comes back beside a machine in the air", 4, 4);
	units[MOST].airborne_ticks = 0;
	wait_seconds(1);
	check(players_without_unit() == 12 && moved == 1, "only the rider comes back as it touches a wall", 4, 4);
	wait_seconds(4);
	check(!players_without_unit(), "and the others some seconds later, with a teammate on foot", 4, 4);

	/* no room beside a car whose riders all stay in it: that is no flight to wait for */
	game_begin(1, 4, NONE);
	ride(0, true);
	ride(1, true);
	ride(2, true);
	player_reserve_unit_for_respawn(UNIT | 3, UNIT);
	state[0x9e] = true;
	blocked = 31;
	players_update_respawn_countdown();
	blocked = 0;
	check(players_without_unit() == 8, "no room beside a car", 4, 4);
	players_update_respawn_countdown();
	check(!players_without_unit() && moved_to == (real)MOST, "and the next try comes at once", 4, 4);

	/* the place before the flight had no room for one of them, whose retry is still to come */
	game_begin(1, 4, NONE);
	blocked = 15;
	campaign_players_follow_placed_unit(UNIT);
	blocked = attempts = 0;
	script_seats(1);
	script_seats(0);
	wait_seconds(10);
	check(!attempts && players_without_unit() == 12, "a retry from before the flight waits as well", 4, 4);
}

int main_test()
{
	for (setting = 2; setting <= 4; setting++)
	{
		for (long players = 1; players <= 5; players++)
			check(campaign_is_valid(players) == (players <= setting), "the options of a campaign", setting, players);
		for (long players = 1; players <= setting; players++)
		{
			long third = players > 2 ? 4 : 0;
			game_begin(1, players, NONE);
			campaign_players_hide_with_unit(UNIT, true);
			check(hidden == third, "who is hidden with a unit that a scene hides", setting, players);
			campaign_players_hide_with_unit(UNIT, false);
			check(hidden == 0, "and shown with it", setting, players);
			campaign_players_follow_placed_unit(UNIT);
			check(moved == third && (!third || moved_to == 0.0f), "who follows a unit that a script placed", setting, players);
			game_begin(1, players, NONE);
			campaign_players_follow_placed_unit(UNIT | MOST);
			campaign_players_hide_with_unit(UNIT | MOST, true);
			campaign_players_hide_with_unit(NONE, true);
			check(!moved && !hidden, "nobody follows what is no player's", setting, players);
			game_begin(1, players, players - 1);
			long beside = campaign_find_unit_to_start_beside(UNIT | (players - 1));
			check(beside == (players > 2 ? UNIT : NONE), "beside whom the last player begins", setting, players);
			game_begin(1, players, 0);
			beside = campaign_find_unit_to_start_beside(UNIT);
			check(beside == (players > 2 ? UNIT | 1 : NONE), "beside whom the first player begins", setting, players);
		}
	}
	/* one of four has fallen: scripts then know the first two who have a unit */
	setting = 4;
	game_begin(1, 4, 0);
	campaign_players_hide_with_unit(UNIT | 1, true);
	check(hidden == 8, "with the first player fallen the fourth follows the second", 4, 4);
	game_begin(1, 4, NONE);
	script_actions();
	game_begin(1, 4, NONE);
	campaign_players_hide_with_unit(UNIT | 2, true);
	campaign_players_follow_placed_unit(UNIT | 3);
	check(!hidden && !attempts, "an extra player acts alone", 4, 4);
	campaign_players_follow_placed_unit(UNIT);
	campaign_players_follow_placed_unit(UNIT | 1);
	check(moved == 12 && moved_to == 1 && attempts == 2, "one companion per flag", 4, 4);
	game_begin(1, 4, NONE);
	riding = 5;
	campaign_players_follow_placed_unit(UNIT);
	check(!attempts, "riders on the same root stay together", 4, 4);
	game_begin(1, 4, NONE);
	PLAYER_DATUM_AT(UNIT | 3)->is_initial_spawn = true;
	blocked = 1;
	check(campaign_start_beside_teammate(UNIT | 3) && attempts == 2 && moved_to == 1 && !hidden,
		"a second teammate has room", 4, 4);
	blocked = 15;
	check(!campaign_start_beside_teammate(UNIT | 3) && attempts == 5 && hidden == 8 &&
		PLAYER_DATUM_AT(UNIT | 3)->kept_unit_index == (UNIT | 3), "no room beside any teammate", 4, 4);
	blocked = 3;
	check(player_spawn_unit(UNIT | 3) && moved_to == 2 && attempts == 8 && !PLAYER_DATUM_AT(UNIT | 3)->is_initial_spawn,
		"retry the initial placement with the same unit", 4, 4);
	game_begin(1, 4, NONE);
	blocked = 15;
	campaign_players_follow_placed_unit(UNIT);
	check(PLAYER_DATUM_AT(UNIT | 2)->kept_unit_index == (UNIT | 2) && globals[0xac / 4] == NONE,
		"only the player who could not move keeps the unit", 4, 4);
	byte *state = (byte *)globals;
	check(state[0x9e] && state[0x9f] && !globals[0xa0 / 4], "a failed placement requests immediate respawn", 4, 4);
	player_teleport_biped(UNIT | 3, UNIT | 1, &((s_object_common_datum *)&units[1])->bounds_center);
	check(PLAYER_DATUM_AT(UNIT | 2)->kept_unit_index == (UNIT | 2) && PLAYER_DATUM_AT(UNIT | 3)->kept_unit_index == (UNIT | 3),
		"two failures keep separate units", 4, 4);
	blocked = 0;
	check(player_spawn_unit(UNIT | 3) && player_spawn_unit(UNIT | 2) && PLAYER_DATUM_AT(UNIT | 2)->unit_index == (UNIT | 2) &&
		PLAYER_DATUM_AT(UNIT | 3)->unit_index == (UNIT | 3) && PLAYER_DATUM_AT(UNIT | 2)->kept_unit_index == NONE,
		"each gets the same unit back in reverse order", 4, 4);
	blocked = 15;
	campaign_players_follow_placed_unit(UNIT | 1);
	campaign_release_kept_unit(UNIT | 3);
	check(deleted == (UNIT | 3) && PLAYER_DATUM_AT(UNIT | 3)->kept_unit_index == NONE,
		"a player who leaves gives up the hidden unit", 4, 4);
	game_begin(1, 4, NONE);
	blocked = 15;
	campaign_players_follow_placed_unit(UNIT);
	blocked = attempts = 0;
	scene = true;
	players_update_respawn_countdown();
	check(!attempts && state[0x9e], "a scene holds the retry", 4, 4);
	scene = false;
	players_update_respawn_countdown();
	check(attempts == 1 && moved_to == 1 && !state[0x9e] && PLAYER_DATUM_AT(UNIT | 2)->unit_index == (UNIT | 2),
		"the countdown moves once beside the last grounded teammate", 4, 4);
	flights();
	/* a game of several players that is no campaign goes on as it was */
	setting = 4;
	game_begin(2, 4, NONE);
	campaign_players_hide_with_unit(UNIT, true);
	campaign_players_follow_placed_unit(UNIT);
	check(!hidden && !moved && campaign_find_unit_to_start_beside(UNIT | 3) == NONE, "a multiplayer game", 4, 4);
	return failed;
}
"""
START = "extern int run(void) __asm__(\"?main_test@@YIHXZ\");\nint main(void) { return run(); }\n"


def main():
    compiler = game_tests.Compiler()
    with tempfile.TemporaryDirectory() as folder:
        test, start, image = (os.path.join(folder, name) for name in ("test.cpp", "start.c", "image"))
        Path(test).write_text(TEST)
        Path(start).write_text(START)
        objects = []
        steps = []
        for source in SOURCES + (test,):
            objects.append(os.path.join(folder, "%d.o" % len(objects)))
            steps.append(compiler.command(source, folder) + ["-O1", "-c", "-o", objects[-1]])
        steps.append(["clang", "--target=i686-linux-gnu", "-w", "-no-pie", "-Wl,--unresolved-symbols=ignore-all",
                      "-Wl,--allow-multiple-definition", start, objects[-1]] + objects[:-1] + ["-lm", "-o", image])
        for step in steps:
            p = subprocess.run(step, capture_output=True, text=True, errors="replace")
            if p.returncode:
                print("FAIL: a step of the build: %s" % (p.stdout + p.stderr)[-1500:])
                return 1
        p = subprocess.run([image], capture_output=True, text=True)
        print(p.stdout, end="")
        if p.returncode:
            print("campaign players: FAIL (status %d)" % p.returncode)
            return 1
    print("campaign players: 2, 3 and 4 by the setting: all in order")
    return 0


if __name__ == "__main__":
    sys.exit(main())

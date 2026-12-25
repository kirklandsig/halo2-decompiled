#!/usr/bin/env python3
"""port/compat/campaign_players_test.py: what the game's source does with three and four players in a campaign, by the
setting HALO2_PORT_CAMPAIGN_PLAYERS (include/campaign_players.h), and that without it nothing changes.

The game's own src/session_options.cpp and src/player_relocation.cpp are built as the port builds them and run on a made-up
game, whose setting the test chooses:

- how many players the options of a campaign may have, which the game asks as a level begins and at each checkpoint;
- beside whom a player begins who found no free starting place;
- who follows the unit that a level's script put at a place, and who is hidden with one that a scene hides.

    python3 port/compat/campaign_players_test.py

Needs clang with a 32-bit host C library; no game data."""

import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ("src/session_options.cpp", "src/player_relocation.cpp", "src/record_pool.cpp")
TEST = r"""
#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include "session_options.h"
#include "player_datum.h"
#include "unit_record.h"
#include "record_pool.h"
#include "player_relocation.h"
#include <string.h>
extern "C" int __cdecl printf(char const *format, ...);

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
s_game_options_view *g_current_game_options;
s_scenario_globals *g_scenario;
s_record_pool *g_player_records, *g_object_headers;
vector3f *g_real_math_up3d = &up, *g_real_math_zero_vector3d = &zero;
short g_scenario_loaded_structure;
static s_unit_record units[MOST + 1];           /* the last is nobody's */
static byte headers[(MOST + 1) * 12], records[MOST * sizeof(s_player_datum)];
static dword used[1];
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
s_object *object_try_get(long index, dword kinds) { return index == NONE ? NULL : (s_object *)&units[index & 0xffff]; }
long object_get_root(long index) { return index; }
void object_hide_or_show(long index, bool hide) { hidden = hide ? hidden | 1 << (index & 0xffff) : hidden & ~(1 << (index & 0xffff)); }
bool __stdcall object_move_to_clear_spot(long index, long, point3f const *position, point3f *, real, real, bool)
{
	moved |= 1 << (index & 0xffff);
	moved_to = position->x;
	return true;
}
bool object_get_platform_velocity(long, vector3f *, bool) { return false; }

static void game_begin(long state, long players, long without_unit)
{
	static s_record_pool pool, objects;
	static s_game_options_view options;
	static s_scenario_globals scenario;
	memset(records, 0, sizeof(records));
	options.state = state;
	g_current_game_options = &options;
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
		units[i].controlling_player = i < players ? UNIT | i : NONE;
	}
	for (long i = 0; i < players; i++)
	{
		s_player_datum *player = (s_player_datum *)(records + i * sizeof(s_player_datum));
		*(short *)player = UNIT >> 16;
		player->unit_index = i == without_unit ? NONE : UNIT | i;
		player->user_index = NONE;
	}
	hidden = moved = 0;
	moved_to = -1.0f;
}

int main_test()
{
	for (setting = 2; setting <= 4; setting++)
	{
		for (long players = 1; players <= 5; players++)
			check(campaign_is_valid(players) == (players <= setting), "the options of a campaign", setting, players);
		for (long players = 1; players <= setting; players++)
		{
			long unknown = players > 2 ? (1 << (players - 2)) - 1 : 0;     /* all but the last two */
			game_begin(1, players, NONE);
			campaign_players_hide_with_unit(UNIT | (players - 1), true);
			check(hidden == unknown, "who is hidden with a unit that a scene hides", setting, players);
			campaign_players_hide_with_unit(UNIT | (players - 1), false);
			check(hidden == 0, "and shown with it", setting, players);
			campaign_players_follow_placed_unit(UNIT | (players - 1));
			check(moved == unknown && (!unknown || moved_to == (real)(players - 1)), "who follows a unit that a script placed", setting, players);
			game_begin(1, players, NONE);
			campaign_players_follow_placed_unit(UNIT | MOST);
			campaign_players_hide_with_unit(UNIT | MOST, true);
			campaign_players_hide_with_unit(NONE, true);
			check(!moved && !hidden, "nobody follows what is no player's", setting, players);
			game_begin(1, players, players - 1);
			long beside = campaign_find_unit_to_start_beside(UNIT | (players - 1));
			check(beside == (setting > 2 && players > 1 ? UNIT : NONE), "beside whom the last player begins", setting, players);
			game_begin(1, players, 0);
			beside = campaign_find_unit_to_start_beside(UNIT);
			check(beside == (setting > 2 && players > 1 ? UNIT | 1 : NONE), "beside whom the first player begins", setting, players);
		}
	}
	/* one of four has fallen: scripts then know the last two who have a unit */
	setting = 4;
	game_begin(1, 4, 3);
	campaign_players_hide_with_unit(UNIT | 2, true);
	check(hidden == 1, "with the fourth player fallen the first follows", 4, 4);
	/* a game of several players that is no campaign goes on as it was */
	game_begin(2, 4, NONE);
	campaign_players_hide_with_unit(UNIT | 3, true);
	campaign_players_follow_placed_unit(UNIT | 3);
	check(!hidden && !moved && campaign_find_unit_to_start_beside(UNIT | 3) == NONE, "a multiplayer game", 4, 4);
	return failed;
}
"""
START = "extern int run(void) __asm__(\"?main_test@@YIHXZ\");\nint main(void) { return run(); }\n"


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    os.chdir(ROOT)
    results, probe = load("results", "port/compat/console_results_test.py"), load("probe", "port/probe.py")
    with tempfile.TemporaryDirectory() as folder:
        test, start, image = (os.path.join(folder, name) for name in ("test.cpp", "start.c", "image"))
        Path(test).write_text(TEST)
        Path(start).write_text(START)
        objects = []
        steps = []
        for source in SOURCES + (test,):
            objects.append(os.path.join(folder, "%d.o" % len(objects)))
            steps.append(results.game_command(probe, source, folder) + ["-O1", "-c", "-o", objects[-1]])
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

/* How many players the options of a campaign may have. The game asks when starting a session or loading a save. */

#include "game.h"
#include "game_loop.h"
#include "network_session_records.h"
#include "game_option_records.h"
#include "session_options.h"

/* Build the options of a campaign with this many players and return whether the game accepts them.
   Only the count may be wrong. The fifth player therefore shares index 0, since an index must be from 0 to 3
   but need not be unique. The IDs differ and are not zero, because the game takes zeros for an empty ID. */
static bool campaign_is_valid(long players)
{
	static s_game_options options;
	memset(&options, 0, sizeof(options));
	options.game_mode = _game_mode_campaign_level;
	options.ticks_per_second = TEST_TICKS_PER_SECOND;
	strcpy(options.map_path, "a");
	options.is_cooperative = players > 1;
	options.machine_mask = 1;
	options.local_machine_valid = true;
	memset(&options.machines[0], 1, sizeof(options.machines[0]));
	for (long i = 0; i < players; i++)
	{
		options.players[i].active = true;
		options.players[i].machine_user_index = (short)(i % MOST_PLAYERS);
		options.players[i].machine = options.machines[0];
		memset(&options.players[i].id, 1 + i, sizeof(options.players[i].id));
	}
	return session_options_are_valid(&options);
}

void campaign_test()
{
	for (setting = 2; setting <= 4; setting++)
		for (long players = 1; players <= MOST_PLAYERS + 1; players++)
			check(campaign_is_valid(players) == (players <= setting), "the options of a campaign", setting, players);
}

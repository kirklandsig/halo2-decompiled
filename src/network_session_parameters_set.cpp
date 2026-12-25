// @flags /O2 /Gr
// Only the host can change these settings. Each write advances the version sent to peers.
// The unused state copies on peers match the original's code.

#include "base_definitions.h"
#include "network_session_records.h"
#include <string.h>

// The player limit counts every player, including those who share a machine.
// @retail 0x5c490
bool c_network_game_session::set_max_player_count(long value)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			max_player_count = value;
			update_count++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// The host supplies the low and high halves of the new game's ID in that order.
// @retail 0x5c4e0
bool c_network_game_session::set_game_id(long a, long b)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			game_id_low = a;
			update_count++;
			game_id_high = b;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// The host clears the previous game's end request before starting the next game.
// @retail 0x5c530
bool c_network_game_session::clear_end_requested()
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			is_end_requested = 0;
			update_count++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// The game starts on each machine with the same random seed.
// @retail 0x5c570
bool c_network_game_session::write_initial_random_seed(long value)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			initial_random_state = value;
			update_count++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// The machine and player lists form the starting roster. A null machine list clears both.
// @retail 0x5c5c0
bool c_network_game_session::set_game_roster(const s_game_roster_machines *a, const s_game_roster_players *b)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			if (a)
			{
				has_game_roster = 1;
				game_machines = *a;
				game_players = *b;
			}
			else
			{
				has_game_roster = 0;
				memset(&game_machines, 0, sizeof(game_machines));
				memset(&game_players, 0, sizeof(game_players));
			}
			update_count++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// A null listing ID clears the presence flag but leaves the stored ID in place.
// @retail 0x5c660
bool c_network_game_session::set_listing_id(const s_long_pair *data)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			if (!data)
			{
				has_listing_id = 0;
			}
			else
			{
				has_listing_id = 1;
				listing_id = *data;
			}
			update_count++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// This returns false even when the host changes the member that relays voice.
// @retail 0x5c6d0
bool c_network_game_session::set_voice_relay_index(long value)
{
	if (state > 2 && state <= 8)
	{
		if (state == 5 || state == 6 || state == 7 || state == 8)
		{
			voice_relay_index = value;
			update_count++;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return false;
}

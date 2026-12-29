// @flags /O2 /Gr
// The host sets the player limit, game ID, starting roster, random seed, listing ID and voice relay
// and clears the end request. Each update advances the version sent to peers.
// A peer's call keeps an unused copy of the state on its stack, as the original does wherever a host test fails.

#include "base_definitions.h"
#include "network_session_records.h"
#include <string.h>

// Sets the player limit and returns true if this machine hosts a live session.
// The limit is for the whole session, 1 to 16 players on all machines together. Players who share a machine
// each count.
// @retail 0x5c490
bool c_network_game_session::set_max_player_count(long player_limit)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			max_player_count = player_limit;
			parameters_version++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Sets the new game's ID and returns true if this machine hosts a live session.
// low and high are the halves of the ID used to match game results.
// @retail 0x5c4e0
bool c_network_game_session::set_game_id(long low, long high)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			game_id_low = low;
			parameters_version++;
			game_id_high = high;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Clears the end request and returns true if this machine hosts a live session.
// The host clears the previous game's request before starting the next game.
// @retail 0x5c530
bool c_network_game_session::clear_end_requested()
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			is_end_requested = FALSE;
			parameters_version++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Sets the game's starting random seed and returns true if this machine hosts a live session.
// Every machine starts with this seed.
// @retail 0x5c570
bool c_network_game_session::write_initial_random_seed(long seed)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			initial_random_state = seed;
			parameters_version++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Sets or clears the game's starting roster and returns true if this machine hosts a live session.
// The roster lists machines and players. A machine list requires a player list as well.
// A null machine list clears both.
// @retail 0x5c5c0
bool c_network_game_session::set_game_roster(
	const s_game_roster_machines *roster_machines, const s_game_roster_players *roster_players)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			if (roster_machines)
			{
				has_game_roster = TRUE;
				game_machines = *roster_machines;
				game_players = *roster_players;
			}
			else
			{
				has_game_roster = FALSE;
				memset(&game_machines, 0, sizeof(game_machines));
				memset(&game_players, 0, sizeof(game_players));
			}
			parameters_version++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Sets or clears the online listing ID and returns true if this machine hosts a live session.
// The online service lists the session under this ID.
// A null listing ID clears the presence flag but leaves the stored ID in place.
// @retail 0x5c660
bool c_network_game_session::set_listing_id(const s_session_id *new_listing_id)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			if (!new_listing_id)
			{
				has_listing_id = FALSE;
			}
			else
			{
				has_listing_id = TRUE;
				listing_id = *new_listing_id;
			}
			parameters_version++;
			result = true;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return result;
}

// Sets the member that relays voice for the others, or NONE for no relay. Returns false even when
// the host makes the change.
// @retail 0x5c6d0
bool c_network_game_session::set_voice_relay_index(long member_index)
{
	if (SESSION_STATE_IS_LIVE(state))
	{
		if (SESSION_STATE_IS_HOSTING(state))
		{
			voice_relay_index = member_index;
			parameters_version++;
		}
		else
		{
			volatile long unused = state;
		}
	}

	return false;
}

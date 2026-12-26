// @flags /O2 /arch:SSE /Gr
// The session supplies the map, rules and roster for a new game. The local machine's role
// determines which simulation mode runs when the map loads.

#include "base_definitions.h"
#include "network_session_records.h"
#include "game_option_records.h"
#include "session_states.h"
#include "globals.h"
#include <string.h>
#include <xtl.h>
#include "game_options_defaults.h"
#include "session_options.h"
#include "main_map_transitions.h"
#include "network_session_host_and_peers.h"
#include "game_loop.h"
#include <stddef.h>
#if GAME_BUILD // how many players a campaign on one screen takes
#include "campaign_players.h"
#endif

// The union gives the game defaults and the session settings the same storage. Its last member only aligns it.
union s_game_options_storage
{
	s_game_options options;
	byte option_bytes[sizeof(s_game_options)];
	__int64 alignment;
};

// Checks the session's map, rules and roster and tries to start the game with those settings.
// Matchmaking requires a playlist index. A selected difficulty means a campaign game,
// limited to one machine and, on the console, two players.
// @retail 0x6ec80
bool network_session_start_game(c_network_game_session *session, bool require_playlist)
{
	s_game_roster_machines *machines;
	short difficulty;
	byte *multiplayer_rules;
	byte *scenario_path;
	long simulation_kind;
	long map_id;
	s_game_roster_players *players;
	long campaign_id;
	long hopper_index;
	long initial_random_state;
	__int64 game_id;
	s_machine_address machine;
	long network_type;
	bool started = false;
	bool can_start = true;

	// What the session says about the game.
	campaign_id = NONE;
	map_id = NONE;
	scenario_path = NULL;
	initial_random_state = NONE;
	if (session_state_is_live(session))
		initial_random_state = session->initial_random_state;
	game_id = session->get_game_id();
	multiplayer_rules = NULL;
	if (session_state_is_live(session))
		multiplayer_rules = session->multiplayer_rules;
	difficulty = NONE;
	if (session_state_is_live(session))
		difficulty = session->selected_difficulty;
	simulation_kind = NONE;
	if (session_state_is_live(session))
		simulation_kind = session->simulation_kind;
	hopper_index = NONE;
	network_type = session->network_type;
	session->get_map_selection(&campaign_id, &map_id, &scenario_path);
	machines = NULL;
	players = NULL;
	if (session_state_is_live(session) && session->has_game_roster)
	{
		machines = &session->game_machines;
		players = &session->game_players;
	}

	// A game needs a map, rules, a machine and a player.
	if (require_playlist)
	{
		hopper_index = session->get_hopper_index();
		if (hopper_index == NONE)
			can_start = false;
	}
	if (map_id == NONE)
		can_start = false;
	if (!scenario_path || !*scenario_path)
		can_start = false;
	if (!multiplayer_rules)
		can_start = false;
	if (machines && players)
	{
		// The roster starts with a machine mask.
		// The placement of the mask and player index declarations matches the original's code.
		dword active_mask = 0;
		long player_index = 0;
		do
		{
			if (((s_session_player *)players)[player_index].active)
				active_mask |= 1 << player_index;
			player_index++;
		} while (player_index < MAXIMUM_PLAYERS_PER_SESSION);
		if (!machines->data[0] || !active_mask)
			can_start = false;
	}
	else
		can_start = false;

	if (simulation_kind >= 0 && simulation_kind < k_session_simulation_kind_count && can_start)
	{
		long local_member_index = session->local_member_index;
		long host_member_index = session->host_member_index;
		bool is_host = local_member_index == host_member_index;
		long total_players = session->player_count;
		const s_session_member *member = &session->members[local_member_index];
		long machine_count = session->member_count;
		machine = member->identity.machine;

		// The campaign is played on one machine.
		if (difficulty != NONE)
		{
#if GAME_BUILD /* three or four on one screen, where the player asks for them */
			if (total_players > port_campaign_players())
#else
			if (total_players > k_console_campaign_player_limit)
#endif
				can_start = false;
			if (machine_count > 1)
				can_start = false;
		}
		if (can_start)
		{
			long mode;
			switch (simulation_kind)
			{
			case _session_simulation_local:
				mode = _simulation_local;
				break;
			case _session_simulation_synchronous:
				mode = is_host ? _simulation_synchronous_authority : _simulation_synchronous_client;
				break;
			case _session_simulation_distributed:
				mode = is_host ? _simulation_distributed_authority : _simulation_distributed_client;
				break;
			default:
				__assume(0);
			}

			// The options of the game.
			s_game_options_storage storage;
			game_options_set_defaults(&storage.options);
			s_game_options *settings = &storage.options;
			storage.options.campaign_id = campaign_id;
			storage.options.map_id = map_id;
			strncpy(settings->map_path, (char *)scenario_path, sizeof(settings->map_path));
			settings->map_path[sizeof(settings->map_path) - 1] = 0;
			settings->simulation_mode = (char)mode;

			// Game options reserve zero for a game without a network session.
			switch (network_type)
			{
			case _network_session_type_offline:
				settings->network_session_type_plus_one = 1 + _network_session_type_offline;
				break;
			case _network_session_type_system_link:
				settings->network_session_type_plus_one = 1 + _network_session_type_system_link;
				break;
			case _network_session_type_online:
				settings->network_session_type_plus_one = 1 + _network_session_type_online;
				break;
			}
			*(__int64 *)(storage.option_bytes + offsetof(s_game_options, game_id)) = game_id;
			storage.options.initial_random_state = initial_random_state;
			if (difficulty != NONE)
			{
				settings->game_type = _game_state_campaign;
				settings->selected_difficulty = difficulty;
				settings->is_cooperative = total_players > 1;
				settings->is_solo_start = false;
			}
			else
			{
				settings->game_type = _game_state_multiplayer;
				memcpy(settings->multiplayer_rules, multiplayer_rules, sizeof(settings->multiplayer_rules));
				storage.options.hopper_index = hopper_index;
			}
			memcpy(&settings->machine_mask, machines, sizeof(*machines));
			memcpy(settings->players, players, sizeof(*players));
			settings->local_machine_valid = true;
			settings->local_machine = machine;

			// Let network time advance during loading, then take a fresh timestamp for the session.
			g_network_time_is_fixed = false;
			g_network_time_fixed_value = GetTickCount();
			if (session_options_are_valid(settings) && main_change_map(settings))
				started = true;
			g_network_time_is_fixed = true;
			g_network_time_fixed_value = GetTickCount();
		}
	}
	return started;
}

// Tries to start the party's game and saves its ID so that leaving the in-game state can halt only that game.
// If the launch fails, the host returns to the lobby and the other machines leave.
// @retail 0x6ec10
void c_session_state::session_state_launch_game(c_network_game_session *session)
{
	if (network_session_start_game(session, false))
	{
		c_session_state_in_game *session_state = (c_session_state_in_game *)this;
		session_state->game_id_low = g_current_game->id_a;
		session_state->game_id_high = g_current_game->id_b;
	}
	else
	{
		long session_state = session->state;
		if (SESSION_STATE_IS_HOSTING(session_state))
			network_session_set_mode(session, _network_session_mode_lobby);
		else
		{
			// The extra copy matches the original's code.
			volatile long saved_state = session_state;
			network_session_leave(session, false);
		}
	}
}

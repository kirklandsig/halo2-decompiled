// @flags /O1 /Oi /arch:SSE /Gr
/* The lobby turns party and match state into the menus and messages players see.
   It checks who can join, which games the party can play and when the countdown can start.
   It also handles session searches, party membership, game settings and the activity shown to friends.
   Start at session_lobby_update_screen for menu changes and session_lobby_get_status for lobby messages. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "data_array.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "saved_preferences.h"
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "game_variant_validation.h"
#include "screen_widgets.h"
#include "session_lobby.h"
#include "network_session_leader_query.h"
#include "network_session_state_queries.h"
#include "network_session_manager_state.h"
#include "session_local_users.h"
#include "player_slots.h"
#include "link_connection.h"
#include "recent_players_cache.h"
#include "player_slot_state.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "user_interface_allocator.h"
#include "session_search_lists.h"
#include "session_search_results.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "session_join_status_screen.h"
#include "session_lobby_hosting.h"
#include "dialog_screens.h"
#include "screen_ids.h"
#include "network_session_manager_stage.h"
#include "window_manager.h"
#include "window_channels.h"
#include "session_leave_task.h"
#include "simulation_world_and_updates.h"
#include "network_bandwidth_estimate.h"
#include "game_loop.h"
#include "online_tasks.h"
#include "main_map_resources.h"
#include "window_manager_events.h"
#include "dialog_callbacks.h"
#include "signin_screen.h"
#include "network_session_screens.h"
#include "menu_screens.h"
#include "main_requests.h"
#include "game_loop_status.h"
#include "session_joining_screen.h"
#include "simulation_session_tracking.h"
#include "map_types.h"
#include "online_player_status_texts.h"
#include "value_limits.h"
#include "window_manager_variables.h"
#include "campaign_players.h"
#include "port_differences.h"

#define k_map_fraction_per_percent 0.01f

// The lobby recognizes these screen IDs, but no screen class identifies them further.
enum
{
	_screen_lobby_unknown_18 = 0x18,
	_screen_lobby_unknown_a8 = 0xa8,
	_screen_lobby_unknown_a9 = 0xa9,
	_screen_lobby_unknown_aa = 0xaa,
	_screen_lobby_unknown_ac = 0xac,
	_screen_lobby_unknown_ad = 0xad,
	_screen_lobby_unknown_af = 0xaf,
	_screen_lobby_unknown_b0 = 0xb0,
	_screen_lobby_unknown_bf = 0xbf
};

/* Extra dialogs explaining why this machine lost its session. */
enum
{
	_dialog_online_game_lost = 0x2,
	_dialog_system_link_game_lost = 0x5,
	_dialog_booted_from_session = 0xb9
};

enum
{
	/* Open silently and clear history without saving the current screen. */
	k_screen_starts_over_flags = k_screen_is_return_flag | k_screen_skips_history_flag | k_screen_clears_history_flag,
	k_maximum_found_sessions = 32,
	k_milliseconds_per_minute = 60000,
	k_session_player_slot_mask = 0xffff,
	k_countdown_step_seconds = 1,
	k_minimum_teams = 1,
	k_system_link_mode_offset = _lobby_mode_system_link_custom_game - _lobby_mode_local_custom_game
};

// String IDs of the messages on the joining screen.
enum
{
	_text_join_waiting_for_map = 0x1300079e,
	_text_join_running = 0xf00079f,
	_text_join_joining_session = 0x120007a0,
	_text_join_joining_world = 0xf0007a1,
	_text_join_changing_host = 0x160007a2,
	_text_join_leaving = 0xf0007a3,
	_text_join_default = 0xf00079d
};

// String IDs of the lobby's messages, chosen by e_lobby_status. session_lobby.h has the one for loading a map.
enum
{
	_text_lobby_no_party = 0x0a0001e3,
	_text_lobby_not_in_lobby = 0x0b0001e4,
	_text_lobby_unused_2 = 0x0f000205,
	_text_lobby_map_failed_elsewhere = 0x11000209,
	_text_lobby_map_failed_here = 0x190007bb,
	_text_lobby_ready = 0x240001ef,
	_text_lobby_playlist_without_party = 0x0c0001f2,
	_text_lobby_playlist_unknown = 0x0e0001f3,
	_text_lobby_unused_13_or_14 = 0x210001f4,
	_text_lobby_unused_15 = 0x230001f5,
	_text_lobby_too_few_players = 0x0f0001f7,
	_text_lobby_too_many_players = 0x0f0001f8,
	_text_lobby_player_without_clan = 0x140001f9,
	_text_lobby_different_clans = 0x190001fa,
	_text_lobby_too_little_bandwidth = 0x160001fb,
	_text_lobby_maps_missing = 0x0f0001fc,
	_text_lobby_has_guests = 0x1c0001f6,
	_text_lobby_checking_maps = 0x0f000206,
	_text_lobby_access_level_too_low = 0x1a000207
};

// Gets the campaign and map that the active session has selected and returns true if there is a selection.
// A multiplayer map has no campaign ID (NONE). On failure both IDs stay untouched.
// @retail 0x19a84e
bool session_lobby_get_map(long *campaign_id, long *map_id)
{
	byte *scenario_path;
	return network_session_interface_get_map_selection(campaign_id, map_id, &scenario_path);
}

// The game engine table has no games in slots 5 and 6.
#define IS_KNOWN_ENGINE(engine_type) \
	((engine_type) > _match_engine_inactive && ((engine_type) <= _match_engine_king_of_the_hill || \
	(engine_type) > _match_engine_juggernaut - 1 && (engine_type) <= _match_engine_assault))

// Returns the network and kind of game that the lobby is set to, an e_lobby_mode, or NONE if it cannot tell.
// When the party sets up its own game, a selected campaign level means a campaign. Otherwise a known game type
// in the variant, the set of game rules, means a custom game.
// @retail 0x19989d
long session_lobby_get_mode(void)
{
	long default_result = NONE;
	long result;
	long network_type = network_session_interface_get_network_type();
	s_game_variant const *variant = (s_game_variant const *)network_session_interface_get_game_variant();
	long campaign_id;
	long map_id;

	if (!session_lobby_get_map(&campaign_id, &map_id))
	{
		campaign_id = NONE;
	}
	switch (network_type)
	{
	case _network_session_type_offline:
	case _network_session_type_system_link:
		// Local and System Link lobbies recognize the same game types.
		if (campaign_id != NONE)
		{
			result = network_type != _network_session_type_offline ?
				_lobby_mode_system_link_campaign : _lobby_mode_local_campaign;
			goto done;
		}
		if (variant)
		{
			long engine_type = variant->engine_type;
			if (IS_KNOWN_ENGINE(engine_type))
			{
				result = (network_type != _network_session_type_offline) * (long)k_system_link_mode_offset +
					(long)_lobby_mode_local_custom_game;
				goto done;
			}
		}
		break;
	case _network_session_type_online:
		// The lobby recognizes matchmaking even without a map or variant.
		switch (network_session_interface_get_party_purpose())
		{
		case _party_purpose_own_game:
			if (campaign_id != NONE)
			{
				result = _lobby_mode_online_campaign;
				goto done;
			}
			if (variant)
			{
				long engine_type = variant->engine_type;
				if (IS_KNOWN_ENGINE(engine_type))
				{
					result = _lobby_mode_online_custom_game;
					goto done;
				}
			}
			break;
		case _party_purpose_matchmaking:
			result = _lobby_mode_matchmaking;
			goto done;
		}
		break;
	}
	// The volatile read matches the original's code.
	result = *(long const volatile *)&default_result;
done:
	return result;
}

// Returns true for a local, System Link or online custom game.
// The session_mode tests take an e_lobby_mode. The session_lobby tests use the lobby's current mode.
// @retail 0x199951
bool session_mode_is_custom_game(long mode)
{
	return mode == _lobby_mode_local_custom_game || mode == _lobby_mode_system_link_custom_game ||
		mode == _lobby_mode_online_custom_game;
}

// Returns true when the lobby is set to a custom game on any network or locally.
// @retail 0x199967
bool session_lobby_is_custom_game(void)
{
	return session_mode_is_custom_game(session_lobby_get_mode());
}

// Returns true when the lobby is set to matchmaking.
// @retail 0x199971
bool session_lobby_is_matchmaking(void)
{
	return session_lobby_get_mode() == _lobby_mode_matchmaking;
}

// Returns true for a campaign on any network or locally.
// @retail 0x19997f
bool session_mode_is_campaign(long mode)
{
	return mode == _lobby_mode_local_campaign || mode == _lobby_mode_system_link_campaign ||
		mode == _lobby_mode_online_campaign;
}

// Returns true when the lobby is set to campaign play.
// @retail 0x199994
bool session_lobby_is_campaign(void)
{
	return session_mode_is_campaign(session_lobby_get_mode());
}

// Returns true for a local campaign or custom game.
// @retail 0x19999e
bool session_mode_is_offline(long mode)
{
	return mode == _lobby_mode_local_campaign || mode == _lobby_mode_local_custom_game;
}

// Returns true when the lobby is set to local play.
// @retail 0x1999b3
bool session_lobby_is_offline(void)
{
	return session_mode_is_offline(session_lobby_get_mode());
}

// Returns true for a campaign or custom game over System Link, the local network.
// @retail 0x1999bf
bool session_mode_is_system_link(long mode)
{
	return mode == _lobby_mode_system_link_campaign || mode == _lobby_mode_system_link_custom_game;
}

// Returns true for a System Link lobby with a known game type.
// @retail 0x1999d7
bool session_lobby_is_system_link(void)
{
	return session_mode_is_system_link(session_lobby_get_mode());
}

// Returns true for Xbox Live campaign play, custom games and matchmaking.
// @retail 0x1999e3
bool session_mode_is_online(long mode)
{
	return mode == _lobby_mode_online_campaign || mode == _lobby_mode_online_custom_game ||
		mode == _lobby_mode_matchmaking;
}

// Returns true when the lobby uses an Xbox Live mode.
// @retail 0x1999f9
bool session_lobby_is_online(void)
{
	return session_mode_is_online(session_lobby_get_mode());
}

// Returns the flag that the leader sets while editing the game settings, or zero without a live party.
// @retail 0x199eaa
byte session_leader_is_in_settings(void)
{
	byte result = 0;
	byte *editing = network_session_interface_get_leader_editing_flags();
	if (editing)
	{
		result = *editing;
	}
	return result;
}

// Counts the players in the party. The count is zero until the session is established.
// @retail 0x199ebc
long session_party_player_count(void)
{
	long result = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, &result, NULL, NULL);
	}
	return result;
}

// Counts the players in the match. The count is zero until the session is established.
// @retail 0x199ef8
long session_match_player_count(void)
{
	long result = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_match(&session))
	{
		network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, &result, NULL, NULL);
	}
	return result;
}

// Counts the machines in the party. Several local players on one machine count once.
// @retail 0x199f34
long session_party_machine_count(void)
{
	long result = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		network_session_get_membership(session, NULL, NULL, NULL, NULL, &result, NULL, NULL, NULL, NULL);
	}
	return result;
}

// Counts the party's unused player slots out of all 16, even if the game sets a lower player limit.
// Without a roster all 16 count as free.
// @retail 0x199fd6
long session_party_free_slots(void)
{
	long count = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, &count, NULL, NULL);
	}
	return MAXIMUM_PLAYERS_PER_SESSION - count;
}

// Tells whether the party has a free slot and its privacy, player limit and game mode allow a new player.
// @retail 0x19a015
bool session_party_can_add_player(void)
{
	if (network_session_interface_can_add_player() && session_party_free_slots() > 0)
	{
		return true;
	}
	return false;
}

// Returns who may join the party, an e_lobby_privacy. Unknown settings appear as closed.
// Without a live party the lobby appears open.
// @retail 0x19a161
long session_lobby_get_privacy(void)
{
	switch (network_session_interface_get_privacy())
	{
	case _network_session_privacy_public:
		return _lobby_privacy_open;
	case _network_session_privacy_private:
		return _lobby_privacy_invite_only;
	}
	return _lobby_privacy_closed;
}

// Returns true if networking is running and the menu can offer to join a friend.
// Starting a game, joining another session and matchmaking through the end of play block the offer.
// During a party game the menu saves the join until this machine leaves the game.
// @retail 0x19a250
bool session_lobby_can_join_friend(void)
{
	bool result = false;

	if (g_network_subsystems_running)
	{
		long state = network_session_manager_current_state();

		if (state <= _session_manager_state_pre_game ||
			state != _session_manager_state_start_game && (state <= _session_manager_state_post_game ||
				state > _session_manager_state_in_match))
			result = true;
		else
			result = false;
	}
	return result;
}

// Returns the part of the menus that fits the state of the session, an e_session_menu_state.
// @retail 0x19a279
long session_lobby_get_menu_state(void)
{
	long result = _session_menu_none;

	if (g_network_subsystems_running)
	{
		switch (network_session_manager_current_state())
		{
		case _session_manager_state_none:
			result = _session_menu_none;
			break;
		case _session_manager_state_joining:
			result = _session_menu_joining;
			break;
		case _session_manager_state_matchmaking:
		case _session_manager_state_start_match:
			result = _session_menu_matchmaking;
			break;
		case _session_manager_state_pre_game:
		case _session_manager_state_start_game:
			result = _session_menu_lobby;
			break;
		case _session_manager_state_in_game:
		case _session_manager_state_in_match:
			result = _session_menu_playing;
			break;
		case _session_manager_state_post_game:
		case _session_manager_state_post_match:
			result = _session_menu_results;
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// Tells whether the countdown is waiting for all machines to have the map ready.
// For the party's own game the host adds a second whenever the timer reaches zero before then.
// @retail 0x19a8ef
bool session_countdown_is_waiting(void)
{
	bool result = false;
	if (network_session_interface_get_countdown_mode() == _countdown_delay_by_machines)
	{
		result = true;
	}
	return result;
}

// Tells whether the party's session uses Xbox Live. It can do so before the party selects a game and gets a lobby mode.
// @retail 0x19a935
bool session_network_is_xbox_live(void)
{
	return network_session_interface_get_network_type() == _network_session_type_online;
}

/* Records the session's other players in the recent players cache when the session or its roster changes.
   The first read and a read after a failed one count as a change.
   Matchmaking can pair the match roster with the party ID.
   Skips players on this machine, guests and users with local IDs. */
// @retail 0x19b304
void session_refresh_recent_players(void)
{
	c_network_game_session *session;
	long local_member_index;
	long membership_version;
	dword player_mask;
	s_network_session_player *players;
	s_session_id id;

	if (network_session_manager_get_session(&session)
		&& network_session_get_membership(session, &membership_version, &local_member_index, NULL, NULL, NULL, NULL,
			NULL, &player_mask, &players)
		&& network_session_interface_get_id(&id, NULL))
	{
		if (!g_session_lobby_state.has_cached_membership || memcmp(&id, g_session_lobby_state.session_id,
			sizeof(id)) != 0 || membership_version != g_session_lobby_state.membership_version)
		{
			long index;

			for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
			{
				s_network_session_player *player = &players[index];

				if ((player_mask & (1 << index)) && player->member_index != local_member_index &&
					!(player->user_flags & k_user_guest_number_mask) &&
					player->user_flags != k_local_user_signature)
				{
					player_configuration_cache_record_session_player(player);
				}
			}
		}
		g_session_lobby_state.has_cached_membership = true;
		g_session_lobby_state.membership_version = membership_version;
		memcpy(g_session_lobby_state.session_id, &id, sizeof(id));
	}
	else
	{
		g_session_lobby_state.has_cached_membership = false;
	}
}

// Counts the controllers with a signed-in player.
// @retail 0x19b3e3
long session_count_signed_in_controllers(void)
{
	long count = 0;
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		if (TEST_FIELD_BIT(g_player_slots[index].signed_in))
		{
			count++;
		}
	}
	return count;
}

bool session_hopper_is_party_unrestricted(void);

// Returns the next controller index, or NONE after the last or for any negative index.
inline long presence_controller_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < MAXIMUM_PLAYERS_PER_MACHINE - 1)
	{
		next = index + 1;
	}
	return next;
}

/* Prepares each Xbox Live player's activity, elapsed minutes and party privacy for friends.
   The timer restarts when the activity changes. Multiplayer also records whether a playlist, called a hopper,
   limits party size. The friends menu shows games in either kind of playlist as unjoinable. */
// @retail 0x19b40b
void session_update_controller_presence(void)
{
	long activity;
	dword minutes;
	long privacy_setting;
	long multiplayer_mode;
	long controller;
	s_loaded_scenario *scenario = g_scenario;

	// The loaded map determines the activity shown to friends.
	if (scenario)
	{
		switch (scenario->type)
		{
		default:
			activity = _friend_presence_in_menus;
			break;
		case _map_type_main_menu:
			activity = _friend_presence_in_menus;
			break;
		case _map_type_multiplayer:
		case _map_type_shared:
			activity = _friend_presence_in_multiplayer;
			break;
		case _map_type_campaign:
		case _map_type_campaign_shared:
			activity = _friend_presence_in_campaign;
			break;
		}
	}
	else
	{
		activity = _friend_presence_in_menus;
	}

	// Changing activities starts a new clock, even when the party stays together.
	if (activity != g_session_lobby_state.presence_state)
	{
		g_session_lobby_state.presence_state = activity;
		g_session_lobby_state.presence_start_time = g_window_manager_time_ms;
	}
	minutes = (g_window_manager_time_ms - g_session_lobby_state.presence_start_time) / k_milliseconds_per_minute;

	// Friends get a _friend_lobby value. These follow the order of e_lobby_privacy but start one higher, because
	// zero, _friend_lobby_none, means that this machine has no party or has begun to leave it.
	if (network_session_manager_has_active_party())
	{
		privacy_setting = session_lobby_get_privacy() + 1;
	}
	else
	{
		privacy_setting = _friend_lobby_none;
	}
	if (activity == _friend_presence_in_multiplayer)
	{
		if (session_hopper_has_party_limits())
		{
			multiplayer_mode = _friend_plays_in_limited_hopper;
		}
		else
		{
			multiplayer_mode = session_hopper_is_party_unrestricted() ?
				_friend_plays_in_open_hopper : _friend_plays_without_hopper;
		}
	}
	else
	{
		multiplayer_mode = _friend_not_in_multiplayer;
	}

	// All slots share the minutes of the current activity. The lobby never supplies the session's own minutes.
	for (controller = 0; controller != NONE; controller = presence_controller_next(controller))
	{
		player_slot_set_presence(controller, activity, multiplayer_mode, privacy_setting, (short)minutes,
			0 /* session_minutes */);
	}
	g_session_lobby_state.presence_session_minutes = 0;
	g_session_lobby_state.presence_state = activity;
	g_session_lobby_state.presence_minutes = (short)minutes;
}

// Counts the players of the party on this machine.
// @retail 0x199f6d
long session_party_local_player_count(void)
{
	long count = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long local_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &local_member_index, NULL, NULL, NULL, NULL, NULL,
			&player_mask, &players))
		{
			long index;

			for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
			{
				if ((player_mask & (1 << index)) && players[index].member_index == local_member_index)
				{
					count++;
				}
			}
		}
	}
	return count;
}

// Tells whether the party has a player in this slot. The low 16 bits of the player index select a bit
// in the mask of occupied slots.
// @retail 0x19a951
bool session_party_has_player(long player_index)
{
	bool result = false;

	if (player_index != NONE)
	{
		c_network_game_session *session = NULL;
		long index = player_index & k_session_player_slot_mask;

		dword player_mask;

		if (network_session_manager_get_party(&session) && network_session_get_membership(session, NULL, NULL, NULL,
			NULL, NULL, NULL, NULL, &player_mask, NULL))
		{
			if (index >= 0 && index < MAXIMUM_PLAYERS_PER_SESSION && (player_mask & (1 << index)))
			{
				result = true;
			}
			else
			{
				result = false;
			}
		}
	}
	return result;
}

// Tells whether the match has a player in this slot.
// @retail 0x19a9b4
bool session_match_has_player(long player_index)
{
	bool result = false;

	if (player_index != NONE)
	{
		c_network_game_session *session = NULL;
		long index = player_index & k_session_player_slot_mask;

		dword player_mask;

		if (network_session_manager_get_match(&session) && network_session_get_membership(session, NULL, NULL, NULL,
			NULL, NULL, NULL, NULL, &player_mask, NULL))
		{
			if (index >= 0 && index < MAXIMUM_PLAYERS_PER_SESSION && (player_mask & (1 << index)))
			{
				result = true;
			}
			else
			{
				result = false;
			}
		}
	}
	return result;
}

// Finds the party's player index for a controller of this machine, or NONE if the controller has no player.
// @retail 0x19aa17
long session_party_find_controller_player(long controller)
{
	long result = NONE;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long local_member_index;
		long member_count;
		s_session_member *members;
		long player_count;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &local_member_index, NULL, NULL, &member_count, &members,
			&player_count, &player_mask, &players))
		{
			long index;

			for (index = 0; index < MAXIMUM_PLAYERS_PER_MACHINE; index++)
			{
				long player_index = members[local_member_index].player_indices[index];
				if (player_index != NONE && players[player_index].controller_index == controller)
				{
					result = player_index;
					break;
				}
			}
		}
	}
	return result;
}

// Returns the party player's s_player_properties, or null for a missing roster or empty slot.
// The properties stay zero until the host assigns them.
// @retail 0x19aaa5
byte *session_party_get_player_properties(long player_index)
{
	long index = player_index & k_session_player_slot_mask;
	byte *result = NULL;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, &players) &&
			(player_mask & (1 << index)))
		{
			result = players[index].assigned_properties;
		}
	}
	return result;
}

// Returns the match player's s_player_properties, or null for a missing roster or empty slot.
// The properties stay zero until the host assigns them.
// @retail 0x19ab0e
byte *session_match_get_player_properties(long player_index)
{
	long index = player_index & k_session_player_slot_mask;
	byte *result = NULL;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_match(&session))
	{
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, &players) &&
			(player_mask & (1 << index)))
		{
			result = players[index].assigned_properties;
		}
	}
	return result;
}

// Returns true if the occupied party slot belongs to this machine.
// @retail 0x19ab77
bool session_party_player_is_local(long player_index)
{
	bool result = false;
	long index = player_index & k_session_player_slot_mask;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long local_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &local_member_index, NULL, NULL, NULL, NULL, NULL,
			&player_mask, &players) &&
			(player_mask & (1 << index)) && players[index].member_index == local_member_index)
		{
			result = true;
		}
	}
	return result;
}

// Tells whether a player is on the party leader's machine. Leadership belongs to a machine, so all
// players on it pass this test.
// @retail 0x19abe4
bool session_leader_has_player(long player_index)
{
	bool result = false;
	long index = player_index & k_session_player_slot_mask;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long leader_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, &leader_member_index, NULL, NULL, NULL,
			&player_mask, &players) &&
			(player_mask & (1 << index)) && players[index].member_index == leader_member_index)
		{
			result = true;
		}
	}
	return result;
}

// Returns the first player index on the party leader's machine, or NONE if it has no players.
// @retail 0x19ac53
short session_party_get_leader(void)
{
	short result = NONE;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long leader_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, &leader_member_index, NULL, NULL, NULL,
			&player_mask, &players))
		{
			short index;

			for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
			{
				if ((player_mask & (1 << index)) && players[index].member_index == leader_member_index)
				{
					result = index;
					break;
				}
			}
		}
	}
	return result;
}

// Returns the first remote player's party slot, or NONE. This is the default leadership transfer target.
// @retail 0x19b4e4
long session_party_first_remote_player(void)
{
	long result = NONE;
	long index;

	for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
	{
		if (session_party_has_player(index) && !session_party_player_is_local(index))
		{
			result = index;
			break;
		}
	}
	return result;
}

// Tells whether the party's playlist restricts the size of a party. It can require solo play, set a separate
// limit or cap a party at one team.
// @retail 0x19a0c5
bool session_hopper_has_party_limits(void)
{
	bool result = false;
	long index = network_session_interface_get_hopper_index();

	if (index != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(index);
		if (hopper)
		{
			result = matchmaking_hopper_is_party_limited(hopper);
		}
	}
	return result;
}

// Tells whether the party's playlist takes a party of any size, even one that fills the game.
// @retail 0x19a0e6
bool session_hopper_is_party_unrestricted(void)
{
	bool result = false;
	long index = network_session_interface_get_hopper_index();

	if (index != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(index);
		if (hopper)
		{
			result = matchmaking_hopper_allows_any_party(hopper);
		}
	}
	return result;
}

// Tells whether each party of the playlist forms a team of its own.
// @retail 0x19a107
bool session_hopper_party_forms_team(void)
{
	bool result = false;
	long index = network_session_interface_get_hopper_index();

	if (index != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(index);
		if (hopper)
		{
			result = hopper->type == _matchmaking_hopper_type_teams_party_of_team;
		}
	}
	return result;
}

// Tells whether the party's playlist has games with teams.
// @retail 0x19a127
bool session_hopper_has_teams(void)
{
	bool result = false;
	long index = network_session_interface_get_hopper_index();

	if (index != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(index);
		if (hopper)
		{
			result = matchmaking_hopper_has_teams(hopper);
		}
	}
	return result;
}

// Tells whether this machine can ask for a player's removal from the party. Only the leader can.
// Joining, matchmaking and starting a game block requests. During a match the playlist must also have no party limits.
// @retail 0x19a203
bool session_party_can_boot_player(void)
{
	bool result = false;

	if (g_network_subsystems_running && network_session_manager_is_leader())
	{
		switch ((long)network_session_manager_current_state())
		{
		case _session_manager_state_none:
		case _session_manager_state_start_game:
		case _session_manager_state_joining:
		case _session_manager_state_matchmaking:
		case _session_manager_state_start_match:
			result = false;
			break;
		case _session_manager_state_pre_game:
			result = true;
			break;
		case _session_manager_state_in_match:
			result = !session_hopper_has_party_limits();
			break;
		default:
			result = true;
			break;
		}
	}
	return result;
}

// Requests removal of a remote player and everyone else on that machine. Returns true if the leader makes the request.
// Supply a slot from 0 through 15. Only the preliminary checks use the low 16 bits.
// Success guarantees neither delivery nor removal.
// @retail 0x19a1d4
bool session_party_boot_player(long player_index)
{
	bool result = false;

	if (session_party_can_boot_player() && session_party_has_player(player_index) &&
		!session_party_player_is_local(player_index))
	{
		result = network_session_interface_boot_player_machine(player_index);
	}
	return result;
}

// Passes party leadership to a remote player's machine. Returns true if this machine is the leader and makes
// the change as host or requests it from the host, even if the request goes unsent.
// Supply a slot from 0 through 15 or NONE for the first remote player.
// Only the preliminary checks use the low 16 bits.
// @retail 0x19a179
bool session_party_transfer_leadership(long player_index)
{
	bool result = false;

	if (network_session_manager_is_leader())
	{
		if (player_index == NONE)
		{
			player_index = session_party_first_remote_player();
		}
		if (player_index != NONE && session_party_has_player(player_index) &&
			!session_party_player_is_local(player_index))
		{
			result = network_session_interface_delegate_leader(player_index);
		}
	}
	return result;
}

/* Tracks the search, recent players, presence and reasons for leaving.
   Matchmaking can pair the party's session ID with the match's roster version. */
s_session_lobby_globals g_session_lobby_state;

// Tries to open the shared search for the session browser, the menu that lists games to join.
// The first caller chooses online or System Link.
// @retail 0x199b33
void session_search_menu_open(bool is_online)
{
	g_session_lobby_state.is_search_open = session_search_open(k_maximum_found_sessions, &g_ui_pool_allocator, is_online);
}

// Closes the browser's search. The shared search ends when its last user closes it.
// @retail 0x199b45
void session_search_menu_close(void)
{
	if (g_session_lobby_state.is_search_open)
	{
		session_search_close();
		g_session_lobby_state.is_search_open = false;
	}
}

// Starts or stops the browser's shared search. Stopping frees everyone's results but keeps callers
// registered. Starting an active search does nothing.
// @retail 0x199b5b
void session_search_menu_set_running(bool start)
{
	if (g_session_lobby_state.is_search_open)
		session_search_set_running(start);
}

// Returns the next used, listed result slot after start, or NONE at the end.
// NONE as start begins at slot zero.
// @retail 0x199b6a
long session_search_menu_next(long start)
{
	long result = NONE;

	if (g_session_lobby_state.is_search_open)
	{
		long index;

		for (index = start != NONE ? start + 1 : 0; index < g_session_search_globals.entry_count; index++)
		{
			if (session_search_results_get(index))
			{
				result = index;
				break;
			}
		}
	}
	return result;
}

// Tells whether this slot of the browser's open search has a listed result, even before the host replies.
// @retail 0x199ba5
bool session_search_menu_has_result(long index)
{
	bool result = false;

	if (g_session_lobby_state.is_search_open && session_search_results_get(index))
	{
		result = true;
	}
	return result;
}

// Returns the result's description, or null for a missing result or a player count outside 0 to 16.
// An online description can be all zeros before the host replies.
// @retail 0x199bbf
byte *session_search_menu_get_description(long index)
{
	byte *result = NULL;

	if (g_session_lobby_state.is_search_open)
	{
		s_session_search_result *entry = session_search_results_get(index);
		if (entry)
		{
			s_session_description *description = &entry->description;
			short count = description->player_count;
			if (count >= 0 && count <= MAXIMUM_PLAYERS_PER_SESSION)
			{
				result = (byte *)description;
			}
		}
	}
	return result;
}

// Sets the names that this machine and its session show to others and returns true if networking is running.
// The leader supplies the browser's session name.
// The session name is required (31 characters maximum). The machine name holds 15 or is empty if null.
// @retail 0x199bef
bool session_lobby_set_names(const word *machine_name, const word *session_name)
{
	bool result = false;

	if (g_network_subsystems_running)
	{
		word machine[k_machine_name_length];
		word session[k_session_name_length];

		if (machine_name)
		{
			unicode_string_copy(machine, machine_name, k_machine_name_length);
		}
		else
		{
			unicode_string_snprintf(machine, k_machine_name_length, (const word *)L"%S", "");
		}
		unicode_string_copy(session, session_name, k_session_name_length);
		network_session_interface_set_local_name((const wchar_t *)machine, (const wchar_t *)session);
		result = true;
	}
	return result;
}

/* Tries to join a search result with all local session users and opens the status screen.
   The attempt reads the description unchecked, so session_search_menu_get_description must return a pointer.
   Even a failed attempt marks any active online round to end early without statistics. */
// @retail 0x199c47
void session_search_menu_join(long index)
{
	byte *description;
	XUID users[MAXIMUM_PLAYERS_PER_MACHINE];
	long count;
	long user_index;

	network_session_manager_request_join_cancellation();
	description = session_search_menu_get_description(index);
	count = 0;
	for (user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
	{
		if (network_session_interface_get_user_xuid(user_index, &users[count]))
			count++;
	}
	network_session_manager_join_description((s_session_description *)description, count, users);
	session_join_status_screen_open();
}

// Starts an attempt to join a friend's session with all local session users. An invitation allows a private session.
// The attempt marks an online round to end early without statistics. If nobody is signed in, only the requesting
// controller can answer the shared failure dialog.
// @retail 0x199c94
void session_lobby_join_target(const void *friend_record, long controller, bool is_invited)
{
	if (session_count_signed_in_controllers() > 0)
	{
		XUID users[MAXIMUM_PLAYERS_PER_MACHINE];
		long count = 0;
		long user_index;

		network_session_manager_request_join_cancellation();
		for (user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
		{
			if (network_session_interface_get_user_xuid(user_index, &users[count]))
				count++;
		}
		network_session_manager_join(friend_record, count, users, is_invited);
		session_join_status_screen_open();
	}
	else
	{
		dialog_ok_show(_window_channel_dialog, _dialog_join_failed, k_window_channel_shared_window, 1 << controller, 0,
			0);
	}
}

// Returns the matchmaking screen's stage, or _matchmaking_stage_none for a failure or unknown
// or missing step. The lobby reports failures separately.
// @retail 0x199d7c
long session_matchmaking_get_stage(void)
{
	switch (network_session_manager_get_matchmaking_status())
	{
	case _matchmaking_status_inactive:
		return _matchmaking_stage_inactive;
	case _matchmaking_status_match_started:
		return _matchmaking_stage_match_found;
	case _matchmaking_status_stopped:
		return _matchmaking_stage_stopped;
	case _matchmaking_status_running:
		break;
	default:
		return _matchmaking_stage_none;
	}
	long result;
	switch (network_session_manager_matchmaking_step())
	{
	case _matchmaking_step_none:
		return _matchmaking_stage_none;
	case _matchmaking_step_searching:
		result = _matchmaking_stage_searching;
		break;
	case _matchmaking_step_gathering:
		result = _matchmaking_stage_gathering;
		break;
	case _matchmaking_step_joining:
		result = _matchmaking_stage_joining;
		break;
	case _matchmaking_step_registering:
		result = _matchmaking_stage_match_ready;
		break;
	case _matchmaking_step_starting:
		result = _matchmaking_stage_starting;
		break;
	default:
		return _matchmaking_stage_none;
	}
	return result;
}

// Gets the match's player count and its limits while matchmaking gathers or registers players.
// Returns true if the live match reports them. False leaves outputs unchanged.
// Each output takes the address of a long, passed as a long, or zero. Without a playlist, requesting the maximum
// writes the capacity to both limits, so supply both addresses. A minimum alone stays unchanged.
// @retail 0x199dc9
bool session_matchmaking_get_counts(long player_count_out, long maximum_players_out, long minimum_players_out)
{
	bool result = false;

	if (session_matchmaking_get_stage() == _matchmaking_stage_gathering ||
		session_matchmaking_get_stage() == _matchmaking_stage_match_ready)
	{
		result = network_session_manager_player_counts(player_count_out, maximum_players_out,
			minimum_players_out);
	}
	return result;
}

/* Starts leaving the party and match and shows a wait screen until the session menu state is _session_menu_none.
   Both sessions close immediately if the party reports at most one machine or no count. */
// @retail 0x199e3c
void session_lobby_begin_leave(long controller)
{
	bool close = session_party_machine_count() <= 1;
	/* Taking the address of close matches the original's code. */
	bool const *close_reference = &close;

	session_lobby_leave_both(close);
	online_task_screen_open(controller, NONE, (long)session_leave_task_screen_update, 0, 0);
}

// Returns true if the party qualifies for the selected playlist.
// @retail 0x199e6d
bool session_lobby_can_enter_hopper(long hopper_index)
{
	return network_session_interface_check_hopper(hopper_index) == _hopper_party_eligible;
}

/* Gives the joining screen its message for the connection stage. Its progress bar stays empty. */
// @retail 0x19a02d
void __stdcall session_join_get_progress(long *string_handle, real *progress)
{
	switch (simulation_get_connection_stage())
	{
	case _connection_stage_waiting_for_map:
		*string_handle = _text_join_waiting_for_map;
		break;
	case _connection_stage_local_game:
	case _connection_stage_running:
		*string_handle = _text_join_running;
		break;
	case _connection_stage_in_session:
	case _connection_stage_joining_session:
		*string_handle = _text_join_joining_session;
		break;
	case _connection_stage_hosting:
	case _connection_stage_joining_world:
		*string_handle = _text_join_joining_world;
		break;
	case _connection_stage_host_handoff:
	case _connection_stage_host_transition:
	case _connection_stage_election:
		*string_handle = _text_join_changing_host;
		break;
	case _connection_stage_disbanding:
	case _connection_stage_leaving_join:
	case _connection_stage_leaving:
		*string_handle = _text_join_leaving;
		break;
	default:
		*string_handle = _text_join_default;
		break;
	}
	*progress = 0.0f;
}

// Requests a party playlist as lobby leader and saves it on success without waiting for the host.
// NONE requests a reset but keeps the saved playlist.
// @retail 0x19a0af
void session_lobby_set_hopper(long hopper_index)
{
	if (network_session_interface_set_hopper(hopper_index))
		global_preferences_set_playlist(hopper_index);
}

// Records the s_qos_result of a connection probe. It updates the bandwidth estimate, and the session interface keeps
// it with the NAT type, the kind of address translation between this machine and the internet.
// @retail 0x19adf6
void session_record_connection_probe(const byte *probe, long nat_type)
{
	bandwidth_estimate_add_probe_result((const s_qos_result *)probe);
	network_session_interface_set_connection_probe(probe, nat_type);
}

/* The last lobby mode recognized while the session was active, kept even if the map or variant disappears.
   The return to the menus uses it once when the session ends, then sets it to NONE. */
long g_session_lobby_pending_mode = NONE;

/* Keeps the last lobby mode while the session is active and returns the player to a menu when it ends. Runs on every
   update. The saved mode and the focused screen determine which menu or disconnect dialog opens. The saved mode
   serves one update and is then cleared.
   An online campaign or custom game lobby stays open for that update. If it still has focus on the next
   update, the player returns to the Xbox Live menu or, if signed out, the initial screen.
   A pending map change delays the return and preserves the mode. */
// @retail 0x19ae0f
void session_lobby_track_mode_or_return_to_menu(long focused_menu, long session_menu, long screen_id)
{
	/* Reading the screen ID through its address matches the original's code. */
	long const volatile *screen_id_reference = &screen_id;

	// Remember the last recognizable game even if the session loses its map or variant.
	if (session_menu != _session_menu_none)
	{
		long mode = session_lobby_get_mode();

		if (mode != NONE)
		{
			g_session_lobby_pending_mode = mode;
		}
	}
	else if (!g_main_map_change_pending)
	{
		word user_flags = player_slots_signed_in_mask();
		long mode = g_session_lobby_pending_mode;
		bool show_local_signin = false;
		bool show_system_link_browser = false;
		bool show_start_menu = false;
		s_screen_parameters parameters;
		screen_load_proc load;

		// Once the session is gone, choose a return screen from the menu that had focus.
		g_session_lobby_pending_mode = NONE;
		parameters.unused0c = 0;
		switch (focused_menu)
		{
		case _session_menu_none:
			break;
		case _session_menu_browser:
			break;
		case _session_menu_matchmaking:
			network_session_manager_request_matchmaking_stop();
			if (window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
				_screen_xbox_live_menu))
			{
				return;
			}
			// If the Xbox Live menu is no longer in the history, use the lobby's return path.
		case _session_menu_lobby:
		{
			// Reuse a screen in the menu history when possible.
			bool return_path_found = false;

			switch (mode)
			{
			case _lobby_mode_local_campaign:
			case _lobby_mode_local_custom_game:
				if (*screen_id_reference == _screen_signin)
				{
					return;
				}
				if (*screen_id_reference == _screen_lobby)
				{
					show_local_signin = true;
					return_path_found = true;
				}
				break;
			case _lobby_mode_system_link_campaign:
			case _lobby_mode_system_link_custom_game:
				// System Link prefers Find Party to the sign-in screen.
				if (*screen_id_reference == _screen_lobby)
				{
					if (window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
						_screen_find_party) ||
						window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
							_screen_signin))
					{
						return;
					}
					show_system_link_browser = true;
					return_path_found = true;
				}
				break;
			case _lobby_mode_online_campaign:
			case _lobby_mode_online_custom_game:
				if (*screen_id_reference == _screen_lobby)
				{
					return;
				}
				break;
			case _lobby_mode_matchmaking:
			{
				// Matchmaking leaves an open playlist screen in place.
				long focused_screen_id = *screen_id_reference;

				if (focused_screen_id == _screen_lobby)
				{
					return_path_found = window_manager_return_to_screen(_window_channel_menu,
						k_window_channel_shared_window, _screen_xbox_live_menu);
				}
				else if (focused_screen_id == _screen_playlists ||
					focused_screen_id == _screen_playlists_as_submenu || focused_screen_id == _screen_saved_playlists)
				{
					return_path_found = true;
				}
				break;
			}
			}
			if (return_path_found)
			{
				break;
			}
		}
		// Fall through to check for match results before taking the default path.
		case _session_menu_results:
			if (*screen_id_reference == _screen_match_results)
			{
				switch (mode)
				{
				case _lobby_mode_local_campaign:
				case _lobby_mode_local_custom_game:
					show_local_signin = true;
					break;
				case _lobby_mode_system_link_campaign:
				case _lobby_mode_system_link_custom_game:
					show_system_link_browser = true;
					break;
				case _lobby_mode_online_campaign:
				case _lobby_mode_online_custom_game:
				case _lobby_mode_matchmaking:
					show_start_menu = true;
					break;
				}
				break;
			}
		default:
			show_start_menu = true;
			break;
		case _session_menu_playing:
		{
			// Ignore a running local game. A network game can end while its simulation still runs.
			long dialog_id = NONE;

			if (!simulation_is_halted() && !game_simulation_uses_network())
			{
				return;
			}
			// A player who chose to leave skips the lost connection dialog.
			if (g_session_lobby_state.leave_was_chosen)
			{
				main_menu_request(_menu_open_reason_none);
				return;
			}

			// A boot takes precedence. Losing Xbox Live offers settings or sign-out. Losing only the game needs an OK.
			bool offer_network_settings = false;
			dialog_choice_callback first_chosen = dialog_callback_return_to_main_menu;
			dialog_choice_callback second_chosen = 0;
			if (g_session_lobby_state.session_booted)
			{
				dialog_id = _dialog_booted_from_session;
				g_session_lobby_state.session_booted = false;
			}
			else
			{
				switch (mode)
				{
				case _lobby_mode_local_campaign:
				case _lobby_mode_local_custom_game:
					main_menu_request(_menu_open_reason_none);
					break;
				case _lobby_mode_system_link_campaign:
				case _lobby_mode_system_link_custom_game:
					dialog_id = _dialog_system_link_game_lost;
					break;
				case _lobby_mode_online_campaign:
				case _lobby_mode_online_custom_game:
				case _lobby_mode_matchmaking:
					if (online_is_logged_on())
					{
						dialog_id = _dialog_online_game_lost;
					}
					else
					{
						dialog_id = _dialog_online_connection_lost;
						offer_network_settings = true;
						first_chosen = dialog_callback_dashboard_network_configuration;
						second_chosen = dialog_callback_sign_out_to_main_menu;
					}
					break;
				}
			}

			// A disconnect dialog may already be open on the shared window.
			if (dialog_id != NONE && !window_manager_window_has_dialog(_window_channel_dialog,
				k_window_channel_shared_window, dialog_id))
			{
				if (offer_network_settings)
				{
					dialog_choice_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window,
						player_slots_signed_in_mask(), first_chosen, second_chosen, 0);
				}
				else
				{
					dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window,
						player_slots_signed_in_mask(), first_chosen, 0);
				}
			}
			return;
		}
		}

		// Open the chosen screen with fresh menu history.
		if (show_local_signin)
		{
			load = session_mode_is_campaign(mode) ? signin_screen_load_campaign : signin_screen_load_split_screen;
			screen_parameters_initialize(&parameters, k_screen_starts_over_flags, 0, user_flags,
				_window_channel_menu, k_window_channel_shared_window, (long)load);
			parameters.load(&parameters);
		}
		else if (show_system_link_browser)
		{
			load = network_squad_browser_screen_load_system_link;
			screen_parameters_initialize(&parameters, k_screen_starts_over_flags, 0, user_flags,
				_window_channel_menu, k_window_channel_shared_window, (long)load);
			parameters.load(&parameters);
		}
		else if (show_start_menu)
		{
			if (online_is_logged_on())
			{
				load = xbox_live_menu_screen_load;
				screen_parameters_initialize(&parameters, k_screen_starts_over_flags, 0,
					user_flags, _window_channel_menu, k_window_channel_shared_window, (long)load);
				parameters.load(&parameters);
			}
			else
			{
				player_slots_sign_out_all();
				window_manager_open_initial_screen(_menu_open_reason_none);
			}
		}
		else
		{
			return;
		}
	}
}

// Returns the part of the menus that the focused screen belongs to, an e_session_menu_state.
// Gameplay overrides the screen.
// Map and variant choices belong to the lobby only while it has a game mode.
// @retail 0x19b0e1
long session_lobby_classify_screen(long screen_id)
{
	long result = _session_menu_none;

	if (game_loop_running() && g_current_game->game_mode != _game_mode_main_menu)
	{
		result = _session_menu_playing;
	}
	else
	{
		long mode = session_lobby_get_mode();

		switch (screen_id)
		{
		case _screen_find_party:
			result = _session_menu_browser;
			break;
		case _screen_lobby:
			result = _session_menu_lobby;
			break;
		case _screen_party_options:
		case _screen_lobby_unknown_18:
		case _screen_squad_privacy:
			result = _session_menu_lobby;
			break;
		case _screen_lobby_unknown_a8:
		case _screen_lobby_unknown_a9:
		case _screen_lobby_unknown_aa:
			result = _session_menu_lobby;
			break;
		case _screen_lobby_unknown_ac:
		case _screen_lobby_unknown_ad:
			result = _session_menu_lobby;
			break;
		case _screen_lobby_unknown_af:
		case _screen_lobby_unknown_b0:
			result = _session_menu_lobby;
			break;
		case _screen_lobby_unknown_bf:
			result = _session_menu_lobby;
			break;
		case _screen_saved_playlists:
			result = _session_menu_lobby;
			break;
		case _screen_variants:
		case _screen_maps:
		case _screen_variant_engines:
		case _screen_maps_for_squad:
			result = mode != NONE ? _session_menu_lobby : _session_menu_none;
			break;
		case _screen_variant_engines_for_squad:
		case _screen_variants_for_squad:
			result = mode != NONE ? _session_menu_lobby : _session_menu_none;
			break;
		case _screen_match_results:
			result = _session_menu_results;
			break;
		case _screen_playlist_editing:
		case _screen_playlists:
		case _screen_playlists_as_submenu:
			result = _session_menu_none;
			break;
		case _screen_matchmaking:
			result = _session_menu_matchmaking;
			break;
		}
	}
	return result;
}

// Opens the screen the session needs when the focused menu no longer fits its state.
// A session in play without a local game makes this machine leave both sessions.
// @retail 0x19b1c9
void session_lobby_sync_menu(long screen_id, long focused_menu, long session_menu)
{
	if (focused_menu == _session_menu_playing && simulation_is_waiting_to_run() && game_simulation_uses_network())
	{
		// Show the joining screen until the network simulation can run or halts.
		if (screen_id != _screen_joining)
		{
			window_manager_open_menu_screen(player_slots_signed_in_mask(), (long)session_joining_screen_load);
		}
	}
	// With nobody signed in, return to the main menu's initial screen if needed.
	else if (session_menu == _session_menu_none || session_menu == focused_menu)
	{
		if (screen_id != _screen_title && screen_id != _screen_signin && game_loop_running() &&
			g_current_game->game_mode == _game_mode_main_menu && !player_slot_count_active())
		{
			main_menu_request(_menu_open_reason_none);
		}
	}
	// When the session moves past play, tell the main menu whether to show results.
	else if (focused_menu == _session_menu_playing)
	{
		switch (session_menu)
		{
		case _session_menu_unused_5:
			break;
		case _session_menu_results:
			main_menu_request(_menu_open_reason_match_over);
			break;
		default:
			main_menu_request(_menu_open_reason_none);
			break;
		}
	}
	else
	{
		// Open the session's menu. A failed matchmaking screen load makes us leave both sessions.
		if (session_menu != _session_menu_playing)
		{
			bool stay_in_session = true;

			switch (session_menu)
			{
			case _session_menu_browser:
				stay_in_session = false;
				if (focused_menu == _session_menu_browser)
					stay_in_session = true;
				break;
			case _session_menu_matchmaking:
				if (focused_menu != _session_menu_matchmaking)
					stay_in_session = window_manager_open_menu_screen(player_slots_signed_in_mask(),
						(long)matchmaking_screen_load) != 0;
				break;
			case _session_menu_lobby:
			{
				// Enter the lobby only from a different menu with a local player.
				bool outside_lobby_or_game = false;

				switch (focused_menu)
				{
				case _session_menu_none:
					outside_lobby_or_game = true;
					break;
				case _session_menu_browser:
					outside_lobby_or_game = true;
					break;
				case _session_menu_matchmaking:
					outside_lobby_or_game = true;
					break;
				case _session_menu_results:
					outside_lobby_or_game = true;
					break;
				}

				bool has_local_players = player_slot_count_active() > 0;

				if (outside_lobby_or_game & has_local_players)
				{
					// NONE sets every bit in the controller mask, so all controllers share the lobby.
					window_manager_open_menu_screen(NONE, (long)session_lobby_screen_load);
					return;
				}
				stay_in_session = false;
				break;
			}
			case _session_menu_unused_5:
				return;
			case _session_menu_results:
				window_manager_open_postgame_statistics();
				return;
			case _session_menu_joining:
				if (screen_id != _screen_join_status)
				{
					window_manager_open_menu_screen(player_slots_signed_in_mask(),
						(long)session_join_status_screen_load);
				}
				return;
			default:
				stay_in_session = false;
				break;
			}
			if (stay_in_session)
				return;
		}

		// Leave both sessions if the local menus cannot follow the session into its new state.
		network_session_manager_leave_party(false);
		network_session_manager_leave_match(false);
	}
}

// Keeps the menus in step with the session and handles the return when the session ends.
// Both steps use the screen that has focus after the windows update.
// @retail 0x199b08
void session_lobby_update_screen(void)
{
	long screen_id = window_manager_focused_screen_id();
	long focused_menu = session_lobby_classify_screen(screen_id);
	long session_menu = session_lobby_get_menu_state();

	session_lobby_sync_menu(screen_id, focused_menu, session_menu);
	session_lobby_track_mode_or_return_to_menu(focused_menu, session_menu, screen_id);
}

/* Requests custom game rules, simulation settings and a countdown stop as lobby leader. Returns true if all are
   requested. A remote host must apply them. Null or inactive variants skip validation and request empty rules.
   On success any nonnull variant also requests a campaign difficulty reset and saves its name. */
// @retail 0x19a728 standard
bool __stdcall session_lobby_set_variant(s_game_variant *variant)
{
	bool result = false;

	if (!variant || variant->engine_type == _match_engine_inactive || game_variant_is_valid(variant))
	{
		result = network_session_interface_set_variant(variant);
		if (result && variant)
		{
			session_lobby_set_difficulty(NONE);
			global_preferences_set_game_variant_name(variant->name);
		}
	}
	return result;
}

// Requests a campaign difficulty and a countdown stop as lobby leader. Returns true if both are requested.
// On success the leader also asks to clear the variant unless the difficulty is NONE.
// The result of clearing the variant does not affect the return value.
// @retail 0x19a76d
bool session_lobby_set_difficulty(short difficulty)
{
	bool result = network_session_interface_set_campaign_difficulty(difficulty);

	if (result && difficulty != NONE)
	{
		session_lobby_set_variant(NULL);
	}
	return result;
}

/* Tries to restore the custom game map and variant independently as lobby leader.
   Campaign play can also set the saved map ID. The fallbacks are the lowest multiplayer
   map ID and the default Slayer rules. */
// @retail 0x19a864
void session_lobby_restore_custom_game(void)
{
	s_game_variant variant;
	long map_id = global_preferences_globals.current.last_map_id;

	if (map_id == NONE || !session_lobby_set_map(NONE, map_id))
	{
		map_id = level_first_multiplayer_map();
		session_lobby_set_map(NONE, map_id);
	}
	if (global_preferences_get_game_variant(&variant) == NONE || !session_lobby_set_variant(&variant))
	{
		game_variant_initialize_defaults(&variant, _variant_defaults_slayer);
		session_lobby_set_variant(&variant);
	}
}

// Clears local campaign and playlist choices and selects Easy.
// Only the lobby leader can request a session variant and playlist reset.
// @retail 0x199a57
void session_lobby_reset_settings(void)
{
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	g_window_manager.selected_challenge_level = _game_difficulty_easy;
	g_window_manager.has_selected_hopper = false;
	if (network_session_manager_is_leader())
	{
		session_lobby_set_variant(NULL);
	}
	session_lobby_set_hopper(NONE);
}

// Translates the joining state's result into an e_session_join_result. The join screen shows a dialog for
// each failure or cancellation and closes when the session manager leaves the joining state.
// @retail 0x199cfc
long session_join_get_result(void)
{
	switch (g_session_lifecycle_state.state_joining.join_result)
	{
	case _session_join_result_pending:
		return _session_join_pending;
	case _session_join_result_canceled:
		return _session_join_cancelled;
	case _session_join_result_joined:
		return _session_join_succeeded;
	case _session_join_result_not_found:
		return _session_join_host_not_found;
	case _session_join_result_no_probe:
		return _session_join_host_unreachable;
	case _session_join_result_no_reply:
		return _session_join_host_unreachable;
	case _session_join_result_bad_reply:
		return _session_join_bad_reply;
	case _session_join_result_full:
		return _session_join_game_full;
	case _session_join_result_closed:
		return _session_join_not_allowed;
	case _session_join_result_other_version:
		return _session_join_other_version;
	case _session_join_result_unused_11:
		return _session_join_other_version;
	case _session_join_result_in_match:
		return _session_join_host_busy;
	case _session_join_result_target_joining:
		return _session_join_host_busy;
	case _session_join_result_failed:
		return _session_join_failed;
	default:
		return _session_join_failed;
	}
}

// Returns the default string ID for a lobby status, or zero for screen-supplied messages
// and a playlist refusal over a missing account.
// @retail 0x19a50f
long session_lobby_status_string(long status)
{
	long result = 0;

	switch (status)
	{
	case _lobby_status_no_party:
		result = _text_lobby_no_party;
		break;
	case _lobby_status_not_in_lobby:
		result = _text_lobby_not_in_lobby;
		break;
	case _lobby_status_unused_2:
		result = _text_lobby_unused_2;
		break;
	case _lobby_status_map_failed_elsewhere:
		result = _text_lobby_map_failed_elsewhere;
		break;
	case _lobby_status_map_failed_here:
		result = _text_lobby_map_failed_here;
		break;
	case _lobby_status_loading_map:
		result = _text_lobby_loading_map;
		break;
	case _lobby_status_ready:
		result = _text_lobby_ready;
		break;
	case _lobby_status_playlist_without_party:
		result = _text_lobby_playlist_without_party;
		break;
	case _lobby_status_playlist_unknown:
		result = _text_lobby_playlist_unknown;
		break;
	case _lobby_status_unused_13:
	case _lobby_status_unused_14:
		result = _text_lobby_unused_13_or_14;
		break;
	case _lobby_status_unused_15:
		result = _text_lobby_unused_15;
		break;
	case _lobby_status_playlist_too_few_players:
		result = _text_lobby_too_few_players;
		break;
	case _lobby_status_playlist_too_many_players:
		result = _text_lobby_too_many_players;
		break;
	case _lobby_status_playlist_player_without_clan:
		result = _text_lobby_player_without_clan;
		break;
	case _lobby_status_playlist_different_clans:
		result = _text_lobby_different_clans;
		break;
	case _lobby_status_playlist_too_little_bandwidth:
		result = _text_lobby_too_little_bandwidth;
		break;
	case _lobby_status_playlist_maps_missing:
		result = _text_lobby_maps_missing;
		break;
	case _lobby_status_playlist_has_guests:
		result = _text_lobby_has_guests;
		break;
	case _lobby_status_unused_3:
	case _lobby_status_playlist_checking_maps:
		result = _text_lobby_checking_maps;
		break;
	case _lobby_status_playlist_access_level_too_low:
		result = _text_lobby_access_level_too_low;
		break;
	}

	return result;
}

long session_lobby_hopper_status(long eligibility);

/* Returns an e_lobby_status indicating readiness, a countdown or why the party must wait.
   Matchmaking checks playlist eligibility. Other games check the map and roster. Optional progress stays zero
   outside an established party lobby, in matchmaking or on map failure. Otherwise it gives the slowest reported
   copy from 0 to 1, or 1 if none is in progress. Machines without a map status do not count. */
// @retail 0x19a2ce
long session_lobby_get_status(real *progress)
{
	/* Taking the address of progress matches the original's code. */
	real *const *progress_reference = &progress;
	long state = session_lobby_get_menu_state();
	long result;
	c_network_game_session *session = NULL;

	// A party outside the lobby cannot start a game.
	if (*progress_reference)
	{
		**progress_reference = 0.0f;
	}
	if (state == _session_menu_none || !network_session_manager_get_party(&session) ||
		!network_session_is_live(session))
	{
		result = _lobby_status_no_party;
		goto done;
	}
	if (state != _session_menu_lobby)
	{
		result = _lobby_status_not_in_lobby;
		goto done;
	}

	// In matchmaking the playlist decides whether the whole party can enter.
	result = _lobby_status_ready;
	if (session_lobby_is_matchmaking())
	{
		result = session_lobby_hopper_status(
			network_session_interface_check_hopper(network_session_interface_get_hopper_index()));
	}
	else
	{
		long mode = session_lobby_get_mode();
		bool is_campaign = mode == _lobby_mode_local_campaign || mode == _lobby_mode_system_link_campaign ||
			mode == _lobby_mode_online_campaign;

		// Report the slowest copy and distinguish a failure here from one on another machine.
		long percent;
		long map_status = network_session_interface_get_members_status(&percent);
		real members_progress = (real)PIN(percent, 0, k_map_load_complete_percent) * k_map_fraction_per_percent;

		switch (map_status)
		{
		case _map_load_status_failed:
			if (network_session_interface_get_map_load_status(&percent) == _map_load_status_failed)
			{
				result = _lobby_status_map_failed_here;
				goto done;
			}
			result = _lobby_status_map_failed_elsewhere;
			break;
		case _map_load_status_copying:
			result = _lobby_status_loading_map;
			// Fall through to report partial progress too.
		case _map_load_status_ready:
		case _map_load_status_in_game:
			if (*progress_reference)
			{
				**progress_reference = members_progress;
			}
			break;
		}
		if (result == _lobby_status_ready || result == _lobby_status_loading_map)
		{
			// Co-op is local only, with two players on console and two to CAMPAIGN_PLAYER_LIMIT on the port.
			if (is_campaign)
			{
				long local_players = 0;
				long total_players = 0;
				long index;

				for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
				{
					if (session_party_has_player(index))
					{
						total_players++;
						if (session_party_player_is_local(index))
						{
							local_players++;
						}
					}
				}
				if (PORT_OR_CONSOLE(
						local_players < k_console_campaign_player_limit || local_players > CAMPAIGN_PLAYER_LIMIT,
						local_players != k_console_campaign_player_limit) ||
					total_players != local_players)
				{
					result = _lobby_status_wrong_players_or_teams;
				}
			}
			else
			{
				s_game_variant const *variant = (s_game_variant const *)network_session_interface_get_game_variant();

				if (variant && (variant->rule_flags & k_variant_teams_flag))
				{
					// Use the map's team limit for this game type, with room for at least one team.
					long maximum_teams = k_minimum_teams;
					long team_count;
					dword team_mask;
					team_count = team_mask = 0;
					long campaign_id;
					long map_id;
					s_multiplayer_level_entry *map;
					long index;

					session_lobby_get_map(&campaign_id, &map_id);
					map = level_find_multiplayer_map(map_id);
					if (map)
					{
						long engine_type = variant->engine_type;

						if (engine_type >= _match_engine_capture_the_flag && engine_type <= _match_engine_assault)
						{
							maximum_teams = map->maximum_teams[engine_type];
							if (maximum_teams <= k_minimum_teams)
								maximum_teams = k_minimum_teams;
						}
					}

					// Count each assigned team once, ignoring empty slots and players without a team.
					for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
					{
						if (session_party_has_player(index))
						{
							s_player_properties const *player =
								(s_player_properties const *)session_party_get_player_properties(index);

							if (player)
							{
								char team = player->team;

								if (team >= 0 && team < MAXIMUM_PLAYERS_PER_SESSION && !(team_mask & (1 << team)))
								{
									team_mask |= 1 << team;
									team_count++;
								}
							}
						}
					}
					if (team_count < k_minimum_teams || team_count > maximum_teams)
					{
						result = _lobby_status_wrong_players_or_teams;
					}
				}
			}
		}
	}
	if (result == _lobby_status_ready || result == _lobby_status_loading_map)
	{
		// The leader can start the countdown while maps are still copying.
		// At zero the host checks every machine's map for the party's own game.
		// For matchmaking it checks the party's eligibility for the playlist again.
		if (network_session_interface_get_countdown_seconds() >= 0)
		{
			result = _lobby_status_counting_down;
		}
		else if (network_session_manager_is_leader())
		{
			result = _lobby_status_ready;
		}
		else if (result == _lobby_status_ready)
		{
			result = _lobby_status_waiting_for_leader;
		}
	}
done:
	return result;
}

/* Starts the countdown or shortens it by a second for a controller's user. Returns true if the request is made.
   The host may leave the timer unchanged.
   Only the leader can request a start with the given number of seconds when the party is ready.
   While the timer shows more than the minimum, any local user can request one second less. */
// @retail 0x19a78e
bool session_lobby_advance_countdown(long controller, long countdown, long minimum)
{
	bool result = false;
	long status = session_lobby_get_status(NULL);
	long user_index = ((s_player_slot_view *)g_player_slots)[controller].session_user_index;

	if (user_index != NONE)
	{
		if (status == _lobby_status_ready)
		{
			if (network_session_manager_is_leader() &&
				network_session_interface_request_countdown_change(user_index, true, countdown, _countdown_delay_none))
			{
				result = true;
			}
		}
		else if (status == _lobby_status_counting_down)
		{
			long seconds = session_lobby_countdown_seconds();

			if (seconds > minimum && network_session_interface_request_countdown_change(user_index, true,
				seconds - k_countdown_step_seconds, _countdown_delay_none))
			{
				result = true;
			}
		}
	}
	return result;
}

/* Stops the countdown for the leader or sets it back for another local user. Returns true if the request is made.
   The host may leave the timer unchanged. The leader can stop a hidden timer. Others can request a new time
   in seconds only while the timer shows. A delay identifies the player. */
// @retail 0x19a7e9
bool session_lobby_interrupt_countdown(long controller, long seconds)
{
	bool result = false;
	long user_index = ((s_player_slot_view *)g_player_slots)[controller].session_user_index;

	if (user_index != NONE && network_session_interface_get_countdown_seconds() != NONE)
	{
		bool start;
		long delay_mode = _countdown_delay_none;

		if (network_session_manager_is_leader())
		{
			start = false;
		}
		else
		{
			if (session_lobby_get_status(NULL) != _lobby_status_counting_down)
			{
				goto done;
			}
			start = true;
			delay_mode = _countdown_delay_by_player;
		}
		if (network_session_interface_request_countdown_change(user_index, start, seconds, delay_mode))
		{
			result = true;
		}
	}
done:
	return result;
}

// Returns the seconds left on the lobby countdown, or zero when it ends or the lobby no longer shows it.
// @retail 0x19a8d0
long session_lobby_countdown_seconds(void)
{
	long result = 0;

	if (session_lobby_get_status(NULL) == _lobby_status_counting_down)
	{
		result = network_session_interface_get_countdown_seconds();
		if (result <= 0)
		{
			result = 0;
		}
	}
	return result;
}

// Returns true while the lobby shows the countdown or the party's own game starts or runs.
// A running timer hidden by another lobby status does not count. The matchmaking countdown
// in the lobby counts. The start and play states of a match do not.
// @retail 0x19a902
bool session_lobby_is_counting_down_starting_or_playing(void)
{
	long state = _session_manager_state_none;
	long status = session_lobby_get_status(NULL);
	bool result = false;

	if (g_network_subsystems_running)
	{
		state = network_session_manager_current_state();
	}
	if (status == _lobby_status_counting_down)
		result = true;
	else if (state == _session_manager_state_in_game || state == _session_manager_state_start_game)
		result = true;
	return result;
}

// Translates playlist eligibility into a lobby status. Eligible counts as ready here.
// The table includes three refusals that the playlist check never returns.
// @retail 0x19a5fd
long session_lobby_hopper_status(long eligibility)
{
	long result = _lobby_status_no_party;
	struct s_hopper_status
	{
		long eligibility;
		long lobby_status;
	};
	s_hopper_status table[k_hopper_eligibility_count] =
	{
		{ _hopper_party_eligible, _lobby_status_ready },
		{ _hopper_refusal_no_party, _lobby_status_playlist_without_party },
		{ _hopper_refusal_invalid_hopper, _lobby_status_playlist_unknown },
		{ _hopper_refusal_unused_3, _lobby_status_unused_13 },
		{ _hopper_refusal_unused_4, _lobby_status_unused_14 },
		{ _hopper_refusal_unused_5, _lobby_status_unused_15 },
		{ _hopper_refusal_too_few_players, _lobby_status_playlist_too_few_players },
		{ _hopper_refusal_too_many_players, _lobby_status_playlist_too_many_players },
		{ _hopper_refusal_player_without_clan, _lobby_status_playlist_player_without_clan },
		{ _hopper_refusal_different_clans, _lobby_status_playlist_different_clans },
		{ _hopper_refusal_no_host_for_match, _lobby_status_playlist_too_little_bandwidth },
		{ _hopper_refusal_maps_missing, _lobby_status_playlist_maps_missing },
		{ _hopper_refusal_guest, _lobby_status_playlist_has_guests },
		{ _hopper_refusal_player_without_account, _lobby_status_playlist_player_without_account },
		{ _hopper_refusal_maps_unchecked, _lobby_status_playlist_checking_maps },
		{ _hopper_refusal_access_level, _lobby_status_playlist_access_level_too_low },
	};
	for (dword i = 0; i < k_hopper_eligibility_count; i++)
	{
		if (table[i].eligibility == eligibility)
		{
			result = table[i].lobby_status;
			break;
		}
	}
	return result;
}

// Tells the party whether its leader is editing the game settings. Returns true if the leader sets the flag or
// prepares a request for the host. The flag changes the message players see while waiting for the leader.
// @retail 0x199e7e
bool session_leader_set_editing(byte leader_edits)
{
	bool result = false;

	if (network_session_interface_get_leader_editing_flags())
	{
		// Keep the local copy so the original compiler passes the address of a stack byte.
		byte editing_flags = leader_edits;

		if (network_session_interface_set_leader_editing_flags(&editing_flags))
			result = true;
	}
	return result;
}

// Sets who may join the party. Returns true if the party leader sets privacy or prepares a request for the host.
// Any e_lobby_privacy except open or invite-only selects closed.
// @retail 0x19a148
bool session_lobby_set_privacy(long privacy)
{
	long session_privacy;

	switch (privacy)
	{
	case _lobby_privacy_open:
		session_privacy = _network_session_privacy_public;
		break;
	case _lobby_privacy_invite_only:
		session_privacy = _network_session_privacy_private;
		break;
	default:
		session_privacy = _network_session_privacy_closed;
		break;
	}
	return network_session_interface_set_privacy(session_privacy);
}

// Requests an early end to the party's own running game. Returns true if the party leader makes the request.
// @retail 0x19a1bd
bool session_party_request_game_end(void)
{
	bool result = false;

	if (network_session_manager_is_leader())
		result = network_session_interface_request_end();
	return result;
}

// Requests a map for the party and a stop to the countdown as lobby leader. Returns true if both are requested.
// Only then does the leader save the map ID, without waiting for the host.
// @retail 0x19a6f2
bool session_lobby_set_map(long campaign_id, long map_id)
{
	bool result = false;
	const char *path = level_get_scenario_path(campaign_id, map_id);

	if (path)
	{
		result = network_session_interface_set_map_selection_and_stop_countdown(campaign_id, map_id, path);
		if (result)
		{
			global_preferences_globals.current.last_map_id = map_id;
			global_preferences_globals.dirty = true;
		}
	}
	return result;
}

// Tells whether the party has the player with this XUID, the online ID. Its guest number distinguishes players
// who share the same account. Both searches below read user_id and the following user_flags as one XUID.
// @retail 0x19acc6
bool session_party_has_xuid(XUID const *xuid)
{
	bool found = false;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, &players))
		{
			long index;

			for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
			{
				if (found)
					break;
				if (player_mask & (1 << index))
					found = xuid_equal((XUID const *)&players[index].user_id, xuid, true);
			}
		}
	}
	return found;
}

// Returns the player slot with this XUID, or NONE on a miss. The search requires an established session
// and an exact guest number.
// @retail 0x19ad39
long network_session_find_xuid(c_network_game_session *session, XUID const *xuid)
{
	long result = NONE;

	if (session && xuid && network_session_is_live(session))
	{
		long index;

		for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
		{
			if ((session->player_mask & (1 << index)) && xuid_equal((XUID const *)&session->players[index].user_id,
				xuid, true))
			{
				result = index;
				break;
			}
		}
	}
	return result;
}

// Finds a player's slot in the active session by Xbox Live ID.
// The search uses the match from its start through its results, and otherwise the party.
// @retail 0x19ad9c
long session_active_find_xuid(XUID const *xuid)
{
	c_network_game_session *session = NULL;
	long result = NONE;

	if (network_session_manager_get_active((s_network_session_state_view **)&session))
		result = network_session_find_xuid(session, xuid);
	return result;
}

// Finds a party slot by Xbox Live ID, or returns NONE if there is no match.
// @retail 0x19adca
long session_party_find_xuid(XUID const *xuid)
{
	c_network_game_session *session = NULL;
	long result = NONE;

	if (network_session_manager_get_party(&session))
		result = network_session_find_xuid(session, xuid);
	return result;
}

// Requests cancellation of a pending join if this machine leads the party or has none. The lobby then forgets
// its open search, the session ID and membership version it saw last, the presence and the reasons for leaving.
// @retail 0x19987f
void session_lobby_reset_tracking(void)
{
	network_session_manager_request_join_cancellation();
	memset(&g_session_lobby_state, 0, sizeof(g_session_lobby_state));
}

/* Updates the recent players list, which follows session membership, and the activity shown to friends, which
   follows the scenario. */
// @retail 0x199893
void session_lobby_update_presence(void)
{
	session_refresh_recent_players();
	session_update_controller_presence();
}

// Requests a return to the pregame lobby as party leader. A remote host must apply the request.
// @retail 0x19a942
void session_party_return_to_lobby(void)
{
	if (network_session_manager_is_leader())
		network_session_manager_return_to_lobby();
}

// Selects the last chosen level of the main campaign. The first level available to a party replaces
// a missing, lower or unlisted choice. If the level exists, the menus cancel resume and limit the difficulty.
// The leader requests the map and Normal difficulty independently.
// @retail 0x199a92
void session_lobby_select_campaign(void)
{
	g_window_manager.campaign_id = k_main_campaign_id;
	if (level_get_campaign_list())
	{
		long map_id = player_slots_get_campaign_level();
		s_campaign_path_entry *level;

		if (map_id < k_first_campaign_map_id_for_party)
			map_id = k_first_campaign_map_id_for_party;
		if (!level_find_campaign_scenario(k_main_campaign_id, map_id))
			map_id = k_first_campaign_map_id_for_party;
		level = level_find_campaign_scenario(k_main_campaign_id, map_id);
		if (level)
		{
			g_window_manager.campaign_map_id = level->map_id;
			window_manager_set_campaign_difficulty(g_window_manager.selected_challenge_level);
			g_window_manager.is_campaign_resume_requested = false;
			if (network_session_manager_is_leader())
			{
				session_lobby_set_map(k_main_campaign_id, level->map_id);
				session_lobby_set_difficulty(_game_difficulty_normal);
			}
		}
	}
}

// Sets up a new lobby game. With networking running, the machine and session take the first signed-in player's name.
// For campaign the leader requests a level and Normal difficulty. Custom games try to restore the saved map and rules.
// @retail 0x199a03
void session_lobby_initialize_game(long game)
{
	long index;

	for (index = 0; index != NONE; index = player_slot_iterate_next(index))
	{
		word *name = player_slot_get_name(index);

		if (name)
		{
			session_lobby_set_names(name, name);
			break;
		}
	}
	if (game == _lobby_game_campaign)
	{
		network_session_interface_set_party_purpose(_party_purpose_own_game);
		session_lobby_select_campaign();
	}
	else if (game == _lobby_game_custom)
	{
		network_session_interface_set_party_purpose(_party_purpose_own_game);
		session_lobby_restore_custom_game();
	}
}

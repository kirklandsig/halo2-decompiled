// @flags /O1 /Oi /arch:SSE /Gr
/* The lobby turns party and match state into the menus and messages players see.
   It checks who can join, which games the party can play and when the countdown can start. */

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
#include "ui_widget_base.h"

#include "session_lobby.h"
#include "network_session_leader_query.h"
#include "online_mutelist.h"
#include "network_session_manager_state.h"
#include "session_local_users.h"
#include "player_slots.h"
#include "link_connection.h"
#include "record_pool.h"
#include "recent_players_cache.h"
#include "player_slot_state.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "user_interface_allocator.h"
#include "session_search_lists.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "session_join_status_screen.h"
#include "session_lobby_hosting.h"
#include "dialog_screens.h"
#include "screen_ids.h"
#include "network_session_manager_stage.h"
#include "window_manager.h"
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
#include "render_device.h"
#include "simulation_session_tracking.h"
#include "map_tags_and_load_progress.h"
#include "online_player_status_texts.h"
#include "cache_copy_requests.h"
#if GAME_BUILD // how many players a campaign on one screen takes
#include "campaign_players.h"
#endif

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* A playlist that turns the party away gives a status of its own for each e_hopper_eligibility: this and the
   number of the refusal. */
enum { k_lobby_status_hopper_refusal = 10 };

/* The dialogs that tell why a game ended, beside those of e_dialog. */
enum
{
	_dialog_online_game_lost = 0x2,
	_dialog_system_link_game_lost = 0x5,
	_dialog_booted_from_session = 0xb9
};

enum
{
	/* a screen opened with these goes back to an earlier part of the menus */
	k_screen_starts_over_flags = k_screen_is_return_flag | k_screen_skips_history_flag | k_screen_clears_history_flag,
	k_maximum_found_sessions = 32,
	k_milliseconds_per_minute = 60000,
	k_introduction_map_id = 0x69
};

// Gets the map that the party plays next, if one is selected. A multiplayer map has no campaign ID (NONE).
// @retail 0x19a84e
bool session_lobby_get_map(long *campaign_id, long *map_id)
{
	byte *scenario_path;
	return network_session_interface_get_map_selection(campaign_id, map_id, &scenario_path);
}

/* The engines that a variant can name (e_match_engine). The table has no games in slots 5 and 6. */
#define IS_KNOWN_ENGINE(engine_type) \
	((engine_type) > _match_engine_inactive && ((engine_type) <= _match_engine_king_of_the_hill || \
	(engine_type) > _match_engine_juggernaut - 1 && (engine_type) <= _match_engine_assault))

// An e_lobby_mode, or NONE if the lobby cannot identify one. Without matchmaking, a selected campaign level
// means a campaign, and a known kind of variant a custom game.
// @retail 0x19989d
long session_lobby_get_mode(void)
{
	long default_result = NONE;
	long result;
	long network_type = network_session_interface_get_network_type();
	byte *variant = network_session_interface_get_game_variant();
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
		if (campaign_id != NONE)
		{
			result = network_type ? _lobby_mode_system_link_campaign : _lobby_mode_local_campaign;
			goto done;
		}
		if (variant)
		{
			long engine_type = *(long *)(variant + k_game_variant_engine_offset);
			if (IS_KNOWN_ENGINE(engine_type))
			{
				result = (network_type != 0) * 2 + 1; /* a custom game, local or on the system link */
				goto done;
			}
		}
		break;
	case _network_session_type_online:
		switch (network_session_interface_get_lobby_mode())
		{
		case _party_purpose_own_game:
			if (campaign_id != NONE)
			{
				result = _lobby_mode_online_campaign;
				goto done;
			}
			if (variant)
			{
				long engine_type = *(long *)(variant + k_game_variant_engine_offset);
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

// @retail 0x199951
bool session_mode_is_custom_game(long mode)
{
	return mode == _lobby_mode_local_custom_game || mode == _lobby_mode_system_link_custom_game ||
		mode == _lobby_mode_online_custom_game;
}

// @retail 0x199967
bool session_lobby_is_custom_game(void)
{
	return session_mode_is_custom_game(session_lobby_get_mode());
}

// @retail 0x199971
bool session_lobby_is_matchmaking(void)
{
	return session_lobby_get_mode() == _lobby_mode_matchmaking;
}

// @retail 0x19997f
bool session_mode_is_campaign(long mode)
{
	return mode == _lobby_mode_local_campaign || mode == _lobby_mode_system_link_campaign ||
		mode == _lobby_mode_online_campaign;
}

// @retail 0x199994
bool session_lobby_is_campaign(void)
{
	return session_mode_is_campaign(session_lobby_get_mode());
}

// @retail 0x19999e
bool session_mode_is_offline(long mode)
{
	return mode == _lobby_mode_local_campaign || mode == _lobby_mode_local_custom_game;
}

// @retail 0x1999b3
bool session_lobby_is_offline(void)
{
	return session_mode_is_offline(session_lobby_get_mode());
}

// @retail 0x1999bf
bool session_mode_is_system_link(long mode)
{
	return mode == _lobby_mode_system_link_campaign || mode == _lobby_mode_system_link_custom_game;
}

// @retail 0x1999d7
bool session_lobby_is_system_link(void)
{
	return session_mode_is_system_link(session_lobby_get_mode());
}

// @retail 0x1999e3
bool session_mode_is_online(long mode)
{
	return mode == _lobby_mode_online_campaign || mode == _lobby_mode_online_custom_game ||
		mode == _lobby_mode_matchmaking;
}

// @retail 0x1999f9
bool session_lobby_is_online(void)
{
	return session_mode_is_online(session_lobby_get_mode());
}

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

// The party and match counts are zero until their respective sessions are established.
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

// Each machine counts as one member even when several local players share it.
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

// This counts unused slots out of all 16, even if the game sets a lower player limit.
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

// An open slot is usable only if the session's privacy, player limit and game mode allow a new player.
// @retail 0x19a015
bool session_party_can_add_player(void)
{
	if (network_session_interface_can_add_player() && session_party_free_slots() > 0)
	{
		return true;
	}
	return false;
}

// An e_lobby_privacy. Unknown settings appear as closed.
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

// The menu blocks joining a friend while a game starts, while another join is in progress
// and from the start of matchmaking through the end of the match.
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

// The part of the menus that fits the state of the session, an e_session_menu_state.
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

// The host adds a second whenever the timer reaches zero before all machines have the map ready.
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

// The session can use Xbox Live before the party selects a game and gets a lobby mode.
// @retail 0x19a935
bool session_network_is_xbox_live(void)
{
	return network_session_interface_get_network_type() == _network_session_type_online;
}

/* The game refreshes recent players when the session ID or membership version changes.
   It skips local players, guests and users with a local ID. */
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
			sizeof(id)) != 0 || membership_version != g_session_lobby_state.membership_value)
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
		g_session_lobby_state.membership_value = membership_version;
		memcpy(g_session_lobby_state.session_id, &id, sizeof(id));
	}
	else
	{
		g_session_lobby_state.has_cached_membership = false;
	}
}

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

#if !GAME_BUILD // The PC version shares the window manager's clock through globals.h.
extern dword g_window_manager_time_ms;
#endif
bool session_hopper_is_party_unrestricted(void);

inline long presence_controller_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < MAXIMUM_PLAYERS_PER_MACHINE - 1)
	{
		next = index + 1;
	}
	return next;
}

/* Friends see the minutes spent in the menus, a campaign or multiplayer. The timer restarts when the activity
   changes. Multiplayer also tells whether the playlist limits the size of a party. */
// @retail 0x19b40b
void session_update_controller_presence(void)
{
	long state;
	dword minutes;
	long privacy_setting;
	long mode;
	long index;
	s_loaded_scenario *scenario = g_scenario;

	if (scenario)
	{
		switch (scenario->type)
		{
		default:
			state = _friend_presence_in_menus;
			break;
		case _map_type_main_menu:
			state = _friend_presence_in_menus;
			break;
		case _map_type_multiplayer:
		case _map_type_shared:
			state = _friend_presence_in_multiplayer;
			break;
		case _map_type_campaign:
		case _map_type_campaign_shared:
			state = _friend_presence_in_campaign;
			break;
		}
	}
	else
	{
		state = _friend_presence_in_menus;
	}
	if (state != g_session_lobby_state.presence_state)
	{
		g_session_lobby_state.presence_state = state;
		g_session_lobby_state.presence_start_time = g_window_manager_time_ms;
	}
	minutes = (g_window_manager_time_ms - g_session_lobby_state.presence_start_time) / k_milliseconds_per_minute;
	// An e_lobby_privacy plus one, or zero outside a party.
	if (network_session_manager_has_active_party())
	{
		privacy_setting = session_lobby_get_privacy() + 1;
	}
	else
	{
		privacy_setting = 0;
	}
	if (state == _friend_presence_in_multiplayer)
	{
		if (session_hopper_has_party_limits())
		{
			mode = _friend_plays_in_limited_hopper;
		}
		else
		{
			mode = session_hopper_is_party_unrestricted() ? _friend_plays_in_open_hopper : _friend_plays_without_hopper;
		}
	}
	else
	{
		mode = 0;
	}
	for (index = 0; index != NONE; index = presence_controller_next(index))
	{
		player_slot_set_presence(index, state, mode, privacy_setting, (short)minutes, 0);
	}
	g_session_lobby_state.unknown16 = 0;
	g_session_lobby_state.presence_state = state;
	g_session_lobby_state.presence_minutes = (short)minutes;
}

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

// Party and match lookups use the low 16 bits of the player index to select a slot in the occupancy mask.
// @retail 0x19a951
bool session_party_has_player(long player_index)
{
	bool result = false;

	if (player_index != NONE)
	{
		c_network_game_session *session = NULL;
		long index = player_index & 0xffff;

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

// @retail 0x19a9b4
bool session_match_has_player(long player_index)
{
	bool result = false;

	if (player_index != NONE)
	{
		c_network_game_session *session = NULL;
		long index = player_index & 0xffff;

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

// The search covers the four player slots on this machine and returns NONE for an unassigned controller.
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

// The party and match lists read the assigned properties. An empty slot returns a null pointer.
// @retail 0x19aaa5
byte *session_party_get_player_properties(long player_index)
{
	long index = player_index & 0xffff;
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

// @retail 0x19ab0e
byte *session_match_get_player_properties(long player_index)
{
	long index = player_index & 0xffff;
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

// @retail 0x19ab77
bool session_party_player_is_local(long player_index)
{
	bool result = false;
	long index = player_index & 0xffff;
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

// Leadership belongs to a machine, so all players on that machine pass this test.
// @retail 0x19abe4
bool session_leader_has_player(long player_index)
{
	bool result = false;
	long index = player_index & 0xffff;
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

// This returns the first player index on the leader's machine, or NONE if it has no players.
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

// A leadership transfer without a target uses this slot. The result is NONE if all players are local.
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

/* Each matchmaking playlist has a hopper that sets the rules for parties and teams. */

// Restricted playlists require solo play, set a separate party size limit or cap a party at one team.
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

// In an unrestricted playlist a single party can fill the game.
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
bool session_hopper_is_team_limited(void)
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

// Only the party leader can remove players. A playlist with party limits blocks removals during a match.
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

// Removing a remote player removes everyone on that machine from the party.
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

// The leader can pass control to another player's machine. NONE selects the first remote player.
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

#include "session_search_results.h"

/* The lobby tracks its search, the last membership it saw, player presence and reasons for leaving. */
s_peer_list_globals g_session_lobby_state;

/* Defined in user_interface_allocator.cpp. */
class c_user_interface_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block);
};

// The browser has room for 32 sessions, found online or on the system link.
// @retail 0x199b33
void session_search_menu_open(bool is_online)
{
	g_session_lobby_state.active = session_search_open(k_maximum_found_sessions, &g_ui_pool_allocator, is_online);
}

// The shared search ends when its last user closes it.
// @retail 0x199b45
void session_search_menu_close(void)
{
	if (g_session_lobby_state.active)
	{
		session_search_close();
		g_session_lobby_state.active = false;
	}
}

// Stopping the search frees the results but keeps the browser registered for a restart.
// @retail 0x199b5b
void session_search_menu_set_running(bool start)
{
	if (g_session_lobby_state.active)
		session_search_set_running(start);
}

// Pass NONE to begin at slot zero. Each call skips empty slots and returns NONE at the end.
// @retail 0x199b6a
long session_search_menu_next(long start)
{
	long result = NONE;

	if (g_session_lobby_state.active)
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

// @retail 0x199ba5
bool session_search_menu_has_result(long index)
{
	bool result = false;

	if (g_session_lobby_state.active && session_search_results_get(index))
	{
		result = true;
	}
	return result;
}

// The browser ignores a description with an impossible number of players.
// @retail 0x199bbf
byte *session_search_menu_get_description(long index)
{
	byte *result = NULL;

	if (g_session_lobby_state.active)
	{
		byte *entry = (byte *)session_search_results_get(index);
		if (entry)
		{
			byte *data = entry + offsetof(s_session_search_result, description);
			short count = *(short *)(data + offsetof(s_session_description, player_count));
			if (count >= 0 && count <= MAXIMUM_PLAYERS_PER_SESSION)
			{
				result = data;
			}
		}
	}
	return result;
}

// The session name is required and can hold 31 characters. The machine name can hold 15
// and defaults to an empty string when the caller passes a null pointer.
// @retail 0x199bef
bool session_lobby_set_names(const word *machine_name, const word *session_name)
{
	bool result = false;

	if (g_network_subsystems_running)
	{
		word machine[k_member_name_length];
		word session[k_member_description_length];

		if (machine_name)
		{
			unicode_string_copy(machine, machine_name, k_member_name_length);
		}
		else
		{
			unicode_string_snprintf(machine, k_member_name_length, (const word *)L"%S", "");
		}
		unicode_string_copy(session, session_name, k_member_description_length);
		network_session_interface_set_local_name((const wchar_t *)machine, (const wchar_t *)session);
		result = true;
	}
	return result;
}

typedef bool (__stdcall *dialog_choice_callback)(long controller_index);
class c_ui_screen;
typedef bool (__stdcall *dialog_closed_callback)(c_ui_screen *screen, long dialog_id);

/* All local session users join the selected squad together. The status screen tracks the attempt. */
// @retail 0x199c47
void session_search_menu_join(long index)
{
	byte *description;
	XUID users[MAXIMUM_PLAYERS_PER_MACHINE];
	long count;
	long i;

	network_session_manager_check_joining_leader();
	description = session_search_menu_get_description(index);
	count = 0;
	for (i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (network_session_interface_get_user_xuid(i, &users[count]))
			count++;
	}
	network_session_manager_join_description((s_session_description *)description, count, users);
	session_join_status_screen_open();
}

/* An invitation lets local users join a friend's private session. If nobody is signed in, only the controller that requested the join gets the dialog. */
// @retail 0x199c94
void session_lobby_join_target(const void *target, long controller, bool is_invited)
{
	if (session_count_signed_in_controllers() > 0)
	{
		XUID users[MAXIMUM_PLAYERS_PER_MACHINE];
		long count = 0;
		long i;

		network_session_manager_check_joining_leader();
		for (i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
		{
			if (network_session_interface_get_user_xuid(i, &users[count]))
				count++;
		}
		network_session_manager_join(target, count, users, is_invited);
		session_join_status_screen_open();
	}
	else
	{
		dialog_ok_show(_window_channel_dialog, _dialog_join_failed, k_window_channel_shared_window, 1 << controller, 0,
			0);
	}
}

/* The matchmaking screen uses a single stage number, an e_matchmaking_stage, for how matchmaking goes and for
   the steps of the search. */
// @retail 0x199d7c
long session_matchmaking_get_stage(void)
{
	switch (network_session_manager_get_matchmaking_status())
	{
	case _matchmaking_status_inactive:
		return _matchmaking_stage_mode_1;
	case _matchmaking_status_match_started:
		return _matchmaking_stage_match_found;
	case _matchmaking_status_stopped:
		return _matchmaking_stage_mode_4;
	case _matchmaking_status_running:
		break;
	default:
		return _matchmaking_stage_none;
	}
	long result;
	switch (network_session_manager_matchmaking_stage())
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

// Tells how many players have gathered, in the two stages that wait for players. The arguments are the
// addresses of the counts.
// @retail 0x199dc9
bool session_matchmaking_get_counts(long player_count, long maximum_players, long minimum_players)
{
	bool result = false;

	if (session_matchmaking_get_stage() == _matchmaking_stage_gathering ||
		session_matchmaking_get_stage() == _matchmaking_stage_match_ready)
	{
		result = network_session_manager_player_counts(player_count, maximum_players, minimum_players);
	}
	return result;
}

/* The task screen covers the return to the main menu. Both sessions close immediately
   if the party has no other machines. Otherwise the session manager handles the departure. */
// @retail 0x199e3c
void session_lobby_begin_leave(long controller)
{
	bool close = session_party_machine_count() <= 1;
	/* Taking the address of close matches the original's code. */
	bool const *close_reference = &close;

	session_lobby_leave_both(close);
	online_task_screen_open(controller, NONE, (long)session_leave_task_screen_begin, 0, 0);
}

// @retail 0x199e6d
bool session_lobby_can_enter_hopper(long hopper_index)
{
	return network_session_interface_check_hopper(hopper_index) == _hopper_party_eligible;
}

/* The joining screen changes its message with the connection stage. Its progress bar stays empty. */
// @retail 0x19a02d
void __stdcall session_join_get_progress(long *string_handle, real *progress)
{
	switch (simulation_get_connection_stage())
	{
	case _connection_stage_waiting_for_map:
		*string_handle = 0x1300079e;
		break;
	case _connection_stage_local_game:
	case _connection_stage_running:
		*string_handle = 0xf00079f;
		break;
	case _connection_stage_in_session:
	case _connection_stage_joining_session:
		*string_handle = 0x120007a0;
		break;
	case _connection_stage_hosting:
	case _connection_stage_joining_world:
		*string_handle = 0xf0007a1;
		break;
	case _connection_stage_host_handoff:
	case _connection_stage_host_transition:
	case _connection_stage_election:
		*string_handle = 0x160007a2;
		break;
	case _connection_stage_disbanding:
	case _connection_stage_leaving_join:
	case _connection_stage_leaving:
		*string_handle = 0xf0007a3;
		break;
	default:
		*string_handle = 0xf00079d;
		break;
	}
	*progress = 0.0f;
}

// The saved playlist changes only when the session accepts the selection.
// @retail 0x19a0af
void session_lobby_set_hopper(long hopper_index)
{
	if (network_session_interface_set_hopper(hopper_index))
		global_preferences_set_playlist(hopper_index);
}

// The probe updates the bandwidth estimate. The session also receives the kind of address translation.
// @retail 0x19adf6
void session_record_connection_probe(const byte *data, long nat_type)
{
	bandwidth_estimate_add_probe_result((const s_qos_result *)data);
	network_session_interface_set_connection_probe(data, nat_type);
}

/* The last known lobby mode determines where the player returns after leaving the session. */
long g_session_lobby_pending_mode = NONE;

/* While a session is active, the lobby remembers its mode. When the session ends, that mode
   and the focused screen determine which menu or disconnect dialog appears. */
// @retail 0x19ae0f
void session_lobby_on_state_change(long menu, long session_menu_state, long screen_id)
{
	/* Reading the screen ID through its address matches the original's code. */
	long const volatile *screen_id_reference = &screen_id;

	/* The session is there: only remember the mode. */
	if (session_menu_state)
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
		bool show_game_menu = false;
		bool show_lobby = false;
		bool show_main_menu = false;
		s_screen_parameters parameters;
		screen_load_proc load;

		g_session_lobby_pending_mode = NONE;
		parameters.unused0c = 0;
		switch (menu)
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
			bool handled = false;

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
					show_game_menu = true;
					handled = true;
				}
				break;
			case _lobby_mode_system_link_campaign:
			case _lobby_mode_system_link_custom_game:
				if (*screen_id_reference == _screen_lobby)
				{
					if (window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
						_screen_find_party) ||
						window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
							_screen_signin))
					{
						return;
					}
					show_lobby = true;
					handled = true;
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
				long focused_screen_id = *screen_id_reference;

				if (focused_screen_id == _screen_lobby)
				{
					handled = window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window,
						_screen_xbox_live_menu);
				}
				else if (focused_screen_id == _screen_playlists ||
					focused_screen_id == _screen_playlists_as_submenu || focused_screen_id == _screen_saved_playlists)
				{
					handled = true;
				}
				break;
			}
			}
			if (handled)
			{
				break;
			}
		}
		case _session_menu_results:
			if (*screen_id_reference == _screen_match_results)
			{
				switch (mode)
				{
				case _lobby_mode_local_campaign:
				case _lobby_mode_local_custom_game:
					show_game_menu = true;
					break;
				case _lobby_mode_system_link_campaign:
				case _lobby_mode_system_link_custom_game:
					show_lobby = true;
					break;
				case _lobby_mode_online_campaign:
				case _lobby_mode_online_custom_game:
				case _lobby_mode_matchmaking:
					show_main_menu = true;
					break;
				}
				break;
			}
		default:
			show_main_menu = true;
			break;
		case _session_menu_playing:
		{
			long dialog_id = NONE;

			if (!simulation_is_halted() && !game_mode_uses_network())
			{
				return;
			}
			// A player who chose to leave skips the lost connection dialog.
			if (g_session_lobby_state.leave_was_chosen)
			{
				main_menu_request(_menu_open_reason_none);
				return;
			}
			bool choice = false;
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
						choice = true;
						first_chosen = dialog_callback_dashboard_network_configuration;
						second_chosen = dialog_callback_sign_out_to_main_menu;
					}
					break;
				}
			}
			if (dialog_id != NONE && !window_manager_window_has_dialog(_window_channel_dialog,
				k_window_channel_shared_window, dialog_id))
			{
				if (choice)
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

		/* Open the menu that was chosen. */
		if (show_game_menu)
		{
			load = session_mode_is_campaign(mode) ? signin_screen_load_campaign : signin_screen_load_split_screen;
			screen_parameters_initialize((s_screen_parameters *)&parameters, k_screen_starts_over_flags, 0, user_flags,
				_window_channel_menu, k_window_channel_shared_window, (long)load);
			parameters.load(&parameters);
		}
		else if (show_lobby)
		{
			load = network_squad_browser_screen_load_system_link;
			screen_parameters_initialize((s_screen_parameters *)&parameters, k_screen_starts_over_flags, 0, user_flags,
				_window_channel_menu, k_window_channel_shared_window, (long)load);
			parameters.load(&parameters);
		}
		else if (show_main_menu)
		{
			if (online_is_logged_on())
			{
				load = xbox_live_menu_screen_load;
				screen_parameters_initialize((s_screen_parameters *)&parameters, k_screen_starts_over_flags, 0,
					user_flags,
				_window_channel_menu, k_window_channel_shared_window, (long)load);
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

/* The part of the menus that a screen belongs to, an e_session_menu_state. The screens for choosing a map or a
   variant count as part of the lobby only while a lobby mode is known. No class of the game has the screens that
   are numbers here. */
// @retail 0x19b0e1
long session_lobby_classify_screen(long screen_id)
{
	long result = _session_menu_none;

	if (game_loop_running() && g_current_game->game_type != _game_loop_state_main_menu)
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
		case 0x18:
		case _screen_squad_privacy:
			result = _session_menu_lobby;
			break;
		case 0xa8:
		case 0xa9:
		case 0xaa:
			result = _session_menu_lobby;
			break;
		case 0xac:
		case 0xad:
			result = _session_menu_lobby;
			break;
		case 0xaf:
		case 0xb0:
			result = _session_menu_lobby;
			break;
		case 0xbf:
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

/* The lobby opens the screen for the current session state, such as matchmaking or results.
   If the session is in play but the game is not running locally, the player leaves both sessions. */
// @retail 0x19b1c9
void session_lobby_sync_menu(long screen_id, long menu, long state)
{
	if (menu == _session_menu_playing && simulation_is_waiting_to_run() && game_mode_uses_network())
	{
		// The game waits on the joining screen until the simulation can run.
		if (screen_id != _screen_joining)
		{
			window_manager_open_menu_screen(player_slots_signed_in_mask(), (long)session_joining_screen_load);
		}
	}
	else if (!state || state == menu)
	{
		// The menus already fit the session. Without any players they go back to the title.
		if (screen_id != _screen_title && screen_id != _screen_signin && game_loop_running() &&
			g_current_game->game_type == _game_loop_state_main_menu && !player_slot_count_active())
		{
			main_menu_request(_menu_open_reason_none);
		}
	}
	else if (menu == _session_menu_playing)
	{
		// The session has left the game.
		switch (state)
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
		// Open what the state of the session needs. If there is nothing for it, leave the session.
		if (state != _session_menu_playing)
		{
			bool stay = true;

			switch (state)
			{
			case _session_menu_browser:
				stay = false;
				if (menu == _session_menu_browser)
					stay = true;
				break;
			case _session_menu_matchmaking:
				if (menu != _session_menu_matchmaking)
					stay = window_manager_open_menu_screen(player_slots_signed_in_mask(),
						(long)matchmaking_screen_load) != 0;
				break;
			case _session_menu_lobby:
			{
				bool outside_lobby_or_game = false;

				switch (menu)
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

				bool players = player_slot_count_active() > 0;

				if (outside_lobby_or_game & players)
				{
					window_manager_open_menu_screen(NONE, (long)session_lobby_screen_load);
					return;
				}
				stay = false;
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
				stay = false;
				break;
			}
			if (stay)
				return;
		}
		network_session_manager_leave_party(false);
		network_session_manager_leave_match(false);
	}
}

/* Both steps use the screen that had focus before the menu changed. */
// @retail 0x199b08
void session_lobby_update_screen(void)
{
	long screen_id = window_manager_focused_screen_id();
	long menu = session_lobby_classify_screen(screen_id);
	long state = session_lobby_get_menu_state();

	session_lobby_sync_menu(screen_id, menu, state);
	session_lobby_on_state_change(menu, state, screen_id);
}

/* Choosing a variant clears the campaign difficulty and saves the variant name.
   A null pointer clears the variant. A variant with no game type skips validation.
   The calling convention matches the original's code. */
// @retail 0x19a728 standard
bool __stdcall session_lobby_set_variant(s_game_variant *variant)
{
	bool result = false;

	if (!variant || !variant->engine_type || game_variant_is_valid(variant))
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

// Choosing a campaign difficulty clears the variant. Passing NONE leaves the variant in place.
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

/* The lobby restores the last map and variant independently. If either is unavailable,
   the first multiplayer map or the default rules take its place. */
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
	if (global_preferences_get_game_variant((byte *)&variant) == NONE || !session_lobby_set_variant(&variant))
	{
		game_variant_initialize_defaults(&variant, _variant_defaults_slayer);
		session_lobby_set_variant(&variant);
	}
}

#include "window_channels.h"

// The lobby clears local campaign choices and requests a playlist reset. Only the leader
// clears the session's variant.
// @retail 0x199a57
void session_lobby_reset_settings(void)
{
	g_window_manager.selected_hopper_index = NONE;
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	g_window_manager.selected_challenge_level = 0;
	g_window_manager.has_selected_hopper = false;
	if (network_session_manager_is_leader())
	{
		session_lobby_set_variant(NULL);
	}
	session_lobby_set_hopper(NONE);
}

// Translates the result of the joining state into an e_session_join_result. The join screen shows a dialog for
// each failure and closes once the session manager leaves the joining state.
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
	case 11: /* nothing gives this result */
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

/* The text for a status. The lobby screen has its own for those that need details about the party or game. No
   status is ever one of those that are numbers here. */
// @retail 0x19a50f
long session_lobby_status_string(long status)
{
	long result = 0;

	switch (status)
	{
	case _lobby_status_no_party:
		result = 0x0a0001e3;
		break;
	case _lobby_status_not_in_lobby:
		result = 0x0b0001e4;
		break;
	case 2:
		result = 0x0f000205;
		break;
	case _lobby_status_map_failed_elsewhere:
		result = 0x11000209;
		break;
	case _lobby_status_map_failed_here:
		result = 0x190007bb;
		break;
	case _lobby_status_loading_map:
		result = 0x0a000208;
		break;
	case _lobby_status_ready:
		result = 0x240001ef;
		break;
	case _lobby_status_playlist_without_party:
		result = 0x0c0001f2;
		break;
	case _lobby_status_playlist_unknown:
		result = 0x0e0001f3;
		break;
	case 13:
	case 14:
		result = 0x210001f4;
		break;
	case 15:
		result = 0x230001f5;
		break;
	case _lobby_status_playlist_too_few_players:
		result = 0x0f0001f7;
		break;
	case _lobby_status_playlist_too_many_players:
		result = 0x0f0001f8;
		break;
	case _lobby_status_playlist_player_without_clan:
		result = 0x140001f9;
		break;
	case _lobby_status_playlist_different_clans:
		result = 0x190001fa;
		break;
	case _lobby_status_playlist_too_little_bandwidth:
		result = 0x160001fb;
		break;
	case _lobby_status_playlist_maps_missing:
		result = 0x0f0001fc;
		break;
	case _lobby_status_playlist_has_guests:
		result = 0x1c0001f6;
		break;
	case 3:
	case _lobby_status_playlist_checking_maps:
		result = 0x0f000206;
		break;
	case _lobby_status_playlist_level_too_low:
		result = 0x1a000207;
		break;
	}

	return result;
}

long session_lobby_hopper_status(long eligibility);

/* What keeps the party from starting, an e_lobby_status. Matchmaking checks whether the playlist admits the party.
   Other games check that all machines have the map, and the number of players or teams. If asked for, progress
   gives how much of the map the slowest machine has loaded, from 0 to 1. */
// @retail 0x19a2ce
long session_lobby_get_status(real *progress)
{
	/* Taking the address of progress matches the original's code. */
	real *const *progress_reference = &progress;
	long state = session_lobby_get_menu_state();
	long result;
	c_network_game_session *session = NULL;

	if (*progress_reference)
	{
		**progress_reference = 0.0f;
	}
	if (!state || !network_session_manager_get_party(&session) || !network_session_is_established(session))
	{
		result = _lobby_status_no_party;
		goto done;
	}
	if (state != _session_menu_lobby)
	{
		result = _lobby_status_not_in_lobby;
		goto done;
	}
	result = _lobby_status_ready;
	if (session_lobby_is_matchmaking())
	{
		result = session_lobby_hopper_status(network_session_interface_check_hopper(network_session_interface_get_hopper_index()));
	}
	else
	{
		long mode = session_lobby_get_mode();
		bool is_campaign = mode == _lobby_mode_local_campaign || mode == _lobby_mode_system_link_campaign ||
			mode == _lobby_mode_online_campaign;
		long percent;
		long map_status = network_session_interface_get_members_status(&percent);
		real members_progress = (real)PIN(percent, 0, 100) * 0.01f;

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
			// Campaign requires exactly two local players and no remote players.
			if (is_campaign)
			{
				long ready = 0;
				long present = 0;
				long index;

				for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
				{
					if (session_party_has_player(index))
					{
						present++;
						if (session_party_player_is_local(index))
						{
							ready++;
						}
					}
				}
#if GAME_BUILD /* three or four on one screen, where the player asks for them */
				if (ready < 2 || ready > port_campaign_players() || present != ready)
#else
					if (ready != 2 || present != ready)
#endif
					{
					result = _lobby_status_wrong_players_or_teams;
					}
			}
			else
			{
				byte *variant = network_session_interface_get_game_variant();

				if (variant && (*(dword *)(variant + k_game_variant_rule_flags_offset) & 1))
				{
					// A team game needs at least one team and no more than the map has room for.
					long maximum = 1;
					long count;
					dword teams;
					count = teams = 0;
					long campaign_id;
					long map_id;
					s_multiplayer_level_entry *map;
					long index;

					session_lobby_get_map(&campaign_id, &map_id);
					map = level_find_multiplayer_map(map_id);
					if (map)
					{
						long engine_type = *(long *)(variant + k_game_variant_engine_offset);

						if (engine_type >= _match_engine_capture_the_flag && engine_type <= _match_engine_assault)
						{
							maximum = map->maximum_teams[engine_type];
							if (maximum <= 1)
								maximum = 1;
						}
					}
					for (index = 0; index < MAXIMUM_PLAYERS_PER_SESSION; index++)
					{
						if (session_party_has_player(index))
						{
							byte *player = session_party_get_player_properties(index);

							if (player)
							{
								char team = (char)player[offsetof(s_player_properties, team)];

								if (team >= 0 && team < MAXIMUM_PLAYERS_PER_SESSION && !(teams & (1 << team)))
								{
									teams |= 1 << team;
									count++;
								}
							}
						}
					}
					if (count < 1 || count > maximum)
					{
						result = _lobby_status_wrong_players_or_teams;
					}
				}
			}
		}
	}
	if (result == _lobby_status_ready || result == _lobby_status_loading_map)
	{
		// A countdown takes priority. Otherwise the leader may start, and the others wait for the leader or
		// for the map.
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

/* The leader starts the countdown at the requested number of seconds when the party is ready. While it runs, each
   press removes one second until the timer reaches minimum. */
// @retail 0x19a78e
bool session_lobby_advance_countdown(long controller, long countdown, long minimum)
{
	bool result = false;
	long status = session_lobby_get_status(NULL);
	long user = ((s_player_slot_view *)g_player_slots)[controller].session_user_index;

	if (user != NONE)
	{
		if (status == _lobby_status_ready)
		{
			if (network_session_manager_is_leader() && network_session_interface_start_countdown(user, true,
				countdown, _countdown_delay_none))
			{
				result = true;
			}
		}
		else if (status == _lobby_status_counting_down)
		{
			long seconds = session_lobby_countdown_seconds();

			if (seconds > minimum && network_session_interface_start_countdown(user, true, seconds - 1,
				_countdown_delay_none))
			{
				result = true;
			}
		}
	}
	return result;
}

/* The leader stops the countdown. Other players can delay it by requesting a new time in seconds, and the lobby
   tells who did. */
// @retail 0x19a7e9
bool session_lobby_interrupt_countdown(long controller, long seconds)
{
	bool result = false;
	long user = ((s_player_slot_view *)g_player_slots)[controller].session_user_index;

	if (user != NONE && network_session_interface_get_countdown_seconds() != NONE)
	{
		bool start;
		long delay = _countdown_delay_none;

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
			delay = _countdown_delay_by_player;
		}
		if (network_session_interface_start_countdown(user, start, seconds, delay))
		{
			result = true;
		}
	}
done:
	return result;
}

/* The clock reads zero both when the countdown ends and when it is inactive. */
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

/* Tells whether the countdown runs, or the session manager starts or plays the game. */
// @retail 0x19a902
bool session_lobby_is_starting(void)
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

/* Translates an e_hopper_eligibility into a status of the lobby. The rows with numbers are never looked up. */
// @retail 0x19a5fd
long session_lobby_hopper_status(long eligibility)
{
	long result = _lobby_status_no_party;
	long table[k_hopper_eligibility_count][2] =
	{
		{ _hopper_party_eligible, _lobby_status_ready },
		{ _hopper_refusal_no_party, _lobby_status_playlist_without_party },
		{ _hopper_refusal_invalid_hopper, _lobby_status_playlist_unknown },
		{ 3, k_lobby_status_hopper_refusal + 3 },
		{ 4, k_lobby_status_hopper_refusal + 4 },
		{ 5, k_lobby_status_hopper_refusal + 5 },
		{ _hopper_refusal_too_few_players, _lobby_status_playlist_too_few_players },
		{ _hopper_refusal_too_many_players, _lobby_status_playlist_too_many_players },
		{ _hopper_refusal_player_without_clan, _lobby_status_playlist_player_without_clan },
		{ _hopper_refusal_different_clans, _lobby_status_playlist_different_clans },
		{ _hopper_refusal_no_host_for_match, _lobby_status_playlist_too_little_bandwidth },
		{ _hopper_refusal_maps_missing, _lobby_status_playlist_maps_missing },
		{ _hopper_refusal_guest, _lobby_status_playlist_has_guests },
		{ _hopper_refusal_player_without_account, _lobby_status_playlist_player_without_account },
		{ _hopper_refusal_maps_unchecked, _lobby_status_playlist_checking_maps },
		{ _hopper_refusal_access_level, _lobby_status_playlist_level_too_low },
	};
	for (dword i = 0; i < k_hopper_eligibility_count; i++)
	{
		if (table[i][0] == eligibility)
		{
			result = table[i][1];
			break;
		}
	}
	return result;
}

// Other players see a different waiting message while the leader edits the game settings.
// @retail 0x199e7e
bool session_leader_set_editing(byte leader_edits)
{
	bool result = false;

	if (network_session_interface_get_leader_editing_flags())
	{
		byte copy = leader_edits;

		if (network_session_interface_set_leader_editing_flags(&copy))
			result = true;
	}
	return result;
}

// Any value but open and invite-only closes the party to new join requests.
// @retail 0x19a148
bool session_lobby_set_privacy(long privacy)
{
	long value;

	switch (privacy)
	{
	case _lobby_privacy_open:
		value = _network_session_privacy_public;
		break;
	case _lobby_privacy_invite_only:
		value = _network_session_privacy_private;
		break;
	default:
		value = _network_session_privacy_closed;
		break;
	}
	return network_session_interface_set_privacy(value);
}

// @retail 0x19a1bd
bool session_party_request_game_end(void)
{
	bool result = false;

	if (network_session_manager_is_leader())
		result = network_session_interface_request_end();
	return result;
}

// Changing the map stops the countdown. The lobby saves the map ID only if the session accepts its path.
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

// The guest number distinguishes players who share the same account.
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

// The search requires an established session and an exact guest number. It returns NONE on a miss.
// @retail 0x19ad39
long network_session_find_xuid(c_network_game_session *session, XUID const *xuid)
{
	long result = NONE;

	if (session && xuid && network_session_is_established(session))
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

// @retail 0x19adca
long session_party_find_xuid(XUID const *xuid)
{
	c_network_game_session *session = NULL;
	long result = NONE;

	if (network_session_manager_get_party(&session))
		result = network_session_find_xuid(session, xuid);
	return result;
}

/* The lobby tries to cancel a pending join before clearing its saved membership and presence state. */
// @retail 0x19987f
void session_lobby_reset_tracking(void)
{
	network_session_manager_check_joining_leader();
	memset(&g_session_lobby_state, 0, sizeof(g_session_lobby_state));
}

void session_refresh_recent_players(void);
void session_update_controller_presence(void);

/* The recent players list follows session membership. The activity shown to friends follows the scenario. */
// @retail 0x199893
void session_lobby_update_presence(void)
{
	session_refresh_recent_players();
	session_update_controller_presence();
}

// Only the party leader can send the party back to the pregame lobby.
// @retail 0x19a942
void session_party_return_to_lobby(void)
{
	if (network_session_manager_is_leader())
		network_session_manager_return_to_lobby();
}


/* The first signed-in profile or the global preferences supply the last campaign map.
   Without a level that a new campaign can start with, the lobby takes the first of those. The leader sets the
   session's map and starts with normal difficulty. */
// @retail 0x199a92
void session_lobby_select_campaign(void)
{
	g_window_manager.campaign_id = k_main_campaign_id;
	if (level_get_campaign_list())
	{
		long map_id = player_slots_get_campaign_level();
		s_campaign_path_entry *level;

		if (map_id < k_introduction_map_id)
			map_id = k_introduction_map_id;
		if (!level_find_campaign_scenario(k_main_campaign_id, map_id))
			map_id = k_introduction_map_id;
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

/* The first signed-in player gives the machine and session their names. The campaign (e_lobby_game) also selects a
   level and a custom game restores the last one. Other values only set the names. */
// @retail 0x199a03
void session_lobby_initialize_game(long mode)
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
	if (mode == _lobby_game_campaign)
	{
		network_session_interface_set_lobby_mode(_party_purpose_own_game);
		session_lobby_select_campaign();
	}
	else if (mode == _lobby_game_custom)
	{
		network_session_interface_set_lobby_mode(_party_purpose_own_game);
		session_lobby_restore_custom_game();
	}
}

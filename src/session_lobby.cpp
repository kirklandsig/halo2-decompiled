// @flags /O1 /Oi /arch:SSE /Gr
/* The lobby turns party and match state into the menus and messages players see.
   It checks who can join, which games the party can play and when the countdown can start. */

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
#include "game_variant_validation.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* The membership block starts at offset 0x4c in the session. The first two fields hold the
   membership version and the index of the machine that leads the party. */
struct s_network_session_membership
{
	long value4c;
	long value50;
	long member_count;
	s_session_member members[16];
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};

bool network_session_manager_get_party(c_network_game_session **session);
bool network_session_manager_get_match(c_network_game_session **session);
bool network_session_manager_is_leader(void);
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *current_member, long *member_index);
bool network_session_is_established(c_network_game_session *s);
dword network_session_manager_current_state(void);

long network_session_interface_get_value_18(void);
long network_session_interface_get_value_49a4(void);
long network_session_interface_get_value_498c(void);
byte *network_session_interface_get_data_49a1(void);
byte *network_session_interface_get_data_4db0(void);
bool network_session_interface_get_values_4d08(long *a, long *b, byte **c);
long network_session_interface_get_value_49b0(void);
bool network_session_interface_can_add_player(void);
long player_slot_iterate_next(long value);

bool network_session_get_membership(c_network_game_session *session, long *value4c, long *host_member_index, long *local_member_index, long *value50, long *member_count, s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players);

extern bool g_network_subsystems_running;

bool network_session_interface_set_value49a1(const byte *value);
bool network_session_interface_set_value498c(long value);
bool network_session_interface_set_value49c4(void);
bool network_session_interface_set_value4d08_and_stop_countdown(long value4d08, long value4d0c, const char *string);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
const char *level_get_scenario_path(long campaign_id, long map_id);

// On success, a receives the campaign ID and b receives the map ID. A multiplayer map has no campaign ID.
// @retail 0x19a84e
bool session_lobby_get_map(long *a, long *b)
{
	byte *c;
	return network_session_interface_get_values_4d08(a, b, &c);
}

// Campaign and custom games form pairs, with campaign first. Local play uses modes 0 and 1,
// system link uses 2 and 3, and Xbox Live uses 4 and 5. Matchmaking uses 6.
// The lobby returns NONE (-1) if it cannot identify a mode.
// @retail 0x19989d
long session_lobby_get_mode(void)
{
	long default_result = NONE;
	long result;
	long value = network_session_interface_get_value_18();
	byte *data = network_session_interface_get_data_4db0();
	long a;
	long b;

	if (!session_lobby_get_map(&a, &b))
	{
		a = NONE;
	}
	switch (value)
	{
	case 0:
	case 1:
		if (a != NONE)
		{
			result = value ? 2 : 0;
			goto done;
		}
		if (data)
		{
			// Only game types 1 through 4 and 7 through 9 identify a custom game.
			long state = *(long *)(data + 0x44);
			if (state > 0 && (state <= 4 || state > 6 && state <= 9))
			{
				result = (value != 0) * 2 + 1;
				goto done;
			}
		}
		break;
	case 2:
		switch (network_session_interface_get_value_49a4())
		{
		case 1:
			if (a != NONE)
			{
				result = 4;
				goto done;
			}
			if (data)
			{
				long state = *(long *)(data + 0x44);
				if (state > 0 && (state <= 4 || state > 6 && state <= 9))
				{
					result = 5;
					goto done;
				}
			}
			break;
		case 2:
			result = 6;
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
bool session_mode_is_custom_game(long state)
{
	return state == 1 || state == 3 || state == 5;
}

// @retail 0x199967
bool session_lobby_is_custom_game(void)
{
	return session_mode_is_custom_game(session_lobby_get_mode());
}

// @retail 0x199971
bool session_lobby_is_matchmaking(void)
{
	return session_lobby_get_mode() == 6;
}

// @retail 0x19997f
bool session_mode_is_campaign(long state)
{
	return state == 0 || state == 2 || state == 4;
}

// @retail 0x199994
bool session_lobby_is_campaign(void)
{
	return session_mode_is_campaign(session_lobby_get_mode());
}

// Both local campaign and split screen run on one machine.
// @retail 0x19999e
bool session_mode_is_offline(long state)
{
	return state == 0 || state == 1;
}

// @retail 0x1999b3
bool session_lobby_is_offline(void)
{
	return session_mode_is_offline(session_lobby_get_mode());
}

// @retail 0x1999bf
bool session_mode_is_system_link(long state)
{
	return state == 2 || state == 3;
}

// @retail 0x1999d7
bool session_lobby_is_system_link(void)
{
	return session_mode_is_system_link(session_lobby_get_mode());
}

// @retail 0x1999e3
bool session_mode_is_online(long state)
{
	return state == 4 || state == 5 || state == 6;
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
	byte *data = network_session_interface_get_data_49a1();
	if (data)
	{
		result = *data;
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
	return 16 - count;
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

// The party can be open (0), invite-only (1) or closed (2). Unknown settings appear as closed.
// @retail 0x19a161
long session_lobby_get_privacy(void)
{
	switch (network_session_interface_get_value_498c())
	{
	case 0:
		return 0;
	case 1:
		return 1;
	}
	return 2;
}

// The menu blocks joining a friend while a game starts, while another join is in progress
// and from the start of matchmaking through the end of the match.
// @retail 0x19a250
bool session_lobby_can_join_friend(void)
{
	bool result = false;

	if (g_network_subsystems_running)
	{
		long mode = network_session_manager_current_state();

		if (mode <= 1 || mode != 2 && (mode <= 4 || mode > 8))
			result = true;
		else
			result = false;
	}
	return result;
}

// The session and the focused screen use the same menu codes. Matchmaking uses 2, the lobby uses 3,
// play uses 4, results use 6 and joining uses 7. Zero means there is no active session.
// @retail 0x19a279
long session_lobby_get_menu_state(void)
{
	long result = 0;

	if (g_network_subsystems_running)
	{
		switch (network_session_manager_current_state())
		{
		case 0:
			result = 0;
			break;
		case 5:
			result = 7;
			break;
		case 6:
		case 7:
			result = 2;
			break;
		case 1:
		case 2:
			result = 3;
			break;
		case 3:
		case 8:
			result = 4;
			break;
		case 4:
		case 9:
			result = 6;
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// In mode 2 the host adds a second whenever the timer reaches zero before all machines have the map ready.
// @retail 0x19a8ef
bool session_countdown_is_waiting(void)
{
	bool result = false;
	if (network_session_interface_get_value_49b0() == 2)
	{
		result = true;
	}
	return result;
}

// The session can use Xbox Live before the party selects a game and gets a lobby mode.
// @retail 0x19a935
bool session_network_is_xbox_live(void)
{
	return network_session_interface_get_value_18() == 2;
}

bool network_session_manager_get_session(c_network_game_session **session);
bool network_session_interface_get_id(s_session_id *id, byte *key);
void __fastcall player_configuration_cache_record_session_player(s_network_session_player *player);

/* The game refreshes recent players when the session ID or membership version changes.
   It skips local players, guests (low two flag bits) and users with a local ID (signature 0xbad00000). */
// @retail 0x19b304
void session_refresh_recent_players(void)
{
	c_network_game_session *session;
	long host_member_index;
	long member_value;
	dword player_mask;
	s_network_session_player *players;
	s_session_id id;

	if (network_session_manager_get_session(&session)
		&& network_session_get_membership(session, &member_value, &host_member_index, NULL, NULL, NULL, NULL, NULL, &player_mask, &players)
		&& network_session_interface_get_id(&id, NULL))
	{
		if (!g_session_lobby_state.has_cached_membership || memcmp(&id, g_session_lobby_state.session_id, sizeof(id)) != 0 || member_value != g_session_lobby_state.membership_value)
		{
			long index;

			for (index = 0; index < 16; index++)
			{
				s_network_session_player *player = &players[index];

				if ((player_mask & (1 << index)) && player->member_index != host_member_index && !(player->user_flags & 3) && player->user_flags != 0xbad00000)
				{
					player_configuration_cache_record_session_player(player);
				}
			}
		}
		g_session_lobby_state.has_cached_membership = true;
		g_session_lobby_state.membership_value = member_value;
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

/* The scenario type determines the activity that friends see. */
struct s_presence_scenario_view
{
	byte unknown00[0x10];
	short type;
};

#if !GAME_BUILD // The PC version shares the window manager's clock through globals.h.
extern dword g_window_manager_time_ms;
#endif
bool network_session_manager_session_unready(void);
long session_lobby_get_privacy(void);
bool session_hopper_has_party_limits(void);
bool session_hopper_is_party_unrestricted(void);
void player_slot_set_presence(long index, long state, long unknown08, long unknown04, short minutes_a, short minutes_b);

inline long presence_controller_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < 3)
	{
		next = index + 1;
	}
	return next;
}

/* Friends see the minutes spent in a menu (1), a campaign (5) or multiplayer (6).
   The timer restarts when the activity changes. Multiplayer also reports the playlist's party limits. */
// @retail 0x19b40b
void session_update_controller_presence(void)
{
	long state;
	dword minutes;
	long players;
	long mode;
	long index;
	s_presence_scenario_view *scenario = (s_presence_scenario_view *)g_scenario;

	if (scenario)
	{
		switch (scenario->type)
		{
		default:
			state = 1;
			break;
		case 2:
			state = 1;
			break;
		case 1:
		case 3:
			state = 6;
			break;
		case 0:
		case 4:
			state = 5;
			break;
		}
	}
	else
	{
		state = 1;
	}
	if (state != g_session_lobby_state.presence_state)
	{
		g_session_lobby_state.presence_state = state;
		g_session_lobby_state.presence_start_time = g_window_manager_time_ms;
	}
	minutes = (g_window_manager_time_ms - g_session_lobby_state.presence_start_time) / 60000;
	// The value in players is the privacy code (1 to 3). It is zero outside a party or when leaving.
	if (network_session_manager_session_unready())
	{
		players = session_lobby_get_privacy() + 1;
	}
	else
	{
		players = 0;
	}
	if (state == 6)
	{
		if (session_hopper_has_party_limits())
		{
			mode = 2;
		}
		else
		{
			mode = session_hopper_is_party_unrestricted() ? 3 : 1;
		}
	}
	else
	{
		mode = 0;
	}
	for (index = 0; index != NONE; index = presence_controller_next(index))
	{
		player_slot_set_presence(index, state, mode, players, (short)minutes, 0);
	}
	g_session_lobby_state.unknown16 = 0;
	g_session_lobby_state.presence_state = state;
	g_session_lobby_state.presence_minutes = (short)minutes;
}

// The membership query puts the local machine's index in host_member_index, even on a client.
// @retail 0x199f6d
long session_party_local_player_count(void)
{
	long count = 0;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long host_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &host_member_index, NULL, NULL, NULL, NULL, NULL, &player_mask, &players))
		{
			long index;

			for (index = 0; index < 16; index++)
			{
				if ((player_mask & (1 << index)) && players[index].member_index == host_member_index)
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

		if (network_session_manager_get_party(&session) && network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, NULL))
		{
			if (index >= 0 && index < 16 && (player_mask & (1 << index)))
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

		if (network_session_manager_get_match(&session) && network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, NULL))
		{
			if (index >= 0 && index < 16 && (player_mask & (1 << index)))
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
long session_party_find_controller_player(long value)
{
	long result = NONE;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long host_member_index;
		long member_count;
		s_session_member *members;
		long player_count;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &host_member_index, NULL, NULL, &member_count, &members, &player_count, &player_mask, &players))
		{
			long index;

			for (index = 0; index < 4; index++)
			{
				long player_index = members[host_member_index].player_indices[index];
				if (player_index != NONE && players[player_index].controller_index == value)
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

		if (network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, &players) && (player_mask & (1 << index)))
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

		if (network_session_get_membership(session, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &player_mask, &players) && (player_mask & (1 << index)))
		{
			result = players[index].assigned_properties;
		}
	}
	return result;
}

// Here host_member_index receives this machine's index, even when another machine hosts the party.
// @retail 0x19ab77
bool session_party_player_is_local(long player_index)
{
	bool result = false;
	long index = player_index & 0xffff;
	c_network_game_session *session = NULL;

	if (network_session_manager_get_party(&session))
	{
		long host_member_index;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, &host_member_index, NULL, NULL, NULL, NULL, NULL, &player_mask, &players) &&
			(player_mask & (1 << index)) && players[index].member_index == host_member_index)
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
		long value50;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, &value50, NULL, NULL, NULL, &player_mask, &players) &&
			(player_mask & (1 << index)) && players[index].member_index == value50)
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
		long value50;
		dword player_mask;
		s_network_session_player *players;

		if (network_session_get_membership(session, NULL, NULL, NULL, &value50, NULL, NULL, NULL, &player_mask, &players))
		{
			short index;

			for (index = 0; index < 16; index++)
			{
				if ((player_mask & (1 << index)) && players[index].member_index == value50)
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

	for (index = 0; index < 16; index++)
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
struct s_surface_description;
long network_session_interface_get_value_49c8(void);
s_surface_description *matchmaking_hopper_get(long index);
bool matchmaking_hopper_is_party_limited(s_surface_description *p);
bool matchmaking_hopper_allows_any_party(s_surface_description *p);
bool matchmaking_hopper_has_teams(s_surface_description *p);
bool network_session_interface_kick_player(long player_index);
bool network_session_interface_ban_player(long player_index);

// Restricted playlists require solo play, set a separate party size limit or cap a party at one team.
// @retail 0x19a0c5
bool session_hopper_has_party_limits(void)
{
	bool result = false;
	long index = network_session_interface_get_value_49c8();

	if (index != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_get(index);
		if (variant)
		{
			result = matchmaking_hopper_is_party_limited(variant);
		}
	}
	return result;
}

// In an unrestricted playlist a single party can fill the game.
// @retail 0x19a0e6
bool session_hopper_is_party_unrestricted(void)
{
	bool result = false;
	long index = network_session_interface_get_value_49c8();

	if (index != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_get(index);
		if (variant)
		{
			result = matchmaking_hopper_allows_any_party(variant);
		}
	}
	return result;
}

// In a type 5 hopper each party forms a team of its own.
// @retail 0x19a107
bool session_hopper_is_team_limited(void)
{
	bool result = false;
	long index = network_session_interface_get_value_49c8();

	if (index != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_get(index);
		if (variant)
		{
			result = *(long *)variant == 5;
		}
	}
	return result;
}

// @retail 0x19a127
bool session_hopper_has_teams(void)
{
	bool result = false;
	long index = network_session_interface_get_value_49c8();

	if (index != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_get(index);
		if (variant)
		{
			result = matchmaking_hopper_has_teams(variant);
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
		case 0:
		case 2:
		case 5:
		case 6:
		case 7:
			result = false;
			break;
		case 1:
			result = true;
			break;
		case 8:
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

	if (session_party_can_boot_player() && session_party_has_player(player_index) && !session_party_player_is_local(player_index))
	{
		result = network_session_interface_ban_player(player_index);
	}
	return result;
}

// The leader can pass control to another machine. NONE selects the first remote player.
// Here network_session_interface_kick_player delegates leadership to the selected player's machine.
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
		if (player_index != NONE && session_party_has_player(player_index) && !session_party_player_is_local(player_index))
		{
			result = network_session_interface_kick_player(player_index);
		}
	}
	return result;
}

#include "session_search_results.h"

/* The lobby tracks its search, the last membership it saw, player presence and reasons for leaving. */
s_peer_list_globals g_session_lobby_state;

class c_user_interface_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block);
};

extern c_user_interface_allocator g_ui_pool_allocator;

bool session_search_open(long count, c_data_allocator *allocator, bool flag);
void session_search_close(void);
void session_search_set_running(bool start);

// The browser requests space for 32 sessions from the menu allocator. A true flag selects
// an online search and a false flag selects system link.
// @retail 0x199b33
void session_search_menu_open(bool flag)
{
	g_session_lobby_state.active = session_search_open(0x20, &g_ui_pool_allocator, flag);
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

// The browser ignores a description if the reported player count falls outside the range 0 to 16.
// @retail 0x199bbf
byte *session_search_menu_get_description(long index)
{
	byte *result = NULL;

	if (g_session_lobby_state.active)
	{
		byte *entry = (byte *)session_search_results_get(index);
		if (entry)
		{
			byte *data = entry + 0x70;
			short count = *(short *)(data + 0xbc);
			if (count >= 0 && count <= 16)
			{
				result = data;
			}
		}
	}
	return result;
}

void unicode_string_copy(word *destination, const word *source, long maximum_count);
void unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...);
void network_session_interface_set_local_name(const wchar_t *machine_name, const wchar_t *session_name);

// The session name is required and can hold 31 characters. The machine name can hold 15
// and defaults to an empty string when the caller passes a null pointer.
// @retail 0x199bef
bool session_lobby_set_names(const word *machine_name, const word *session_name)
{
	bool result = false;

	if (g_network_subsystems_running)
	{
		word machine[16];
		word session[32];

		if (machine_name)
		{
			unicode_string_copy(machine, machine_name, 16);
		}
		else
		{
			unicode_string_snprintf(machine, 16, (const word *)L"%S", "");
		}
		unicode_string_copy(session, session_name, 32);
		network_session_interface_set_local_name((const wchar_t *)machine, (const wchar_t *)session);
		result = true;
	}
	return result;
}

bool network_session_interface_get_user_xuid(long index, XUID *xuid);
void network_session_manager_join(const void *target, long count, const void *entries, bool flag);
void network_session_manager_join_description(const s_session_description *description, long count, const void *entries);
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key);
bool network_session_manager_host_offline(void);
bool network_session_manager_host_online(void);
void session_join_status_screen_open();
void session_lobby_leave_both(bool close);
void network_session_manager_check_joining_leader(void);

typedef bool (__stdcall *dialog_choice_callback)(long controller_index);
class c_ui_screen;
typedef bool (__stdcall *dialog_closed_callback)(c_ui_screen *screen, long dialog_id);
void dialog_ok_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback chosen, dialog_closed_callback closed);

/* All local session users join the selected squad together. The status screen tracks the attempt. */
// @retail 0x199c47
void session_search_menu_join(long index)
{
	byte *description;
	XUID users[4];
	long count;
	long i;

	network_session_manager_check_joining_leader();
	description = session_search_menu_get_description(index);
	count = 0;
	for (i = 0; i < 4; i++)
	{
		if (network_session_interface_get_user_xuid(i, &users[count]))
			count++;
	}
	network_session_manager_join_description((s_session_description *)description, count, users);
	session_join_status_screen_open();
}

/* The caller sets flag for an invitation so local users can join a friend's private session.
   If nobody is signed in, only the controller that requested the join gets the dialog. */
// @retail 0x199c94
void session_lobby_join_target(const void *target, long controller, bool flag)
{
	if (session_count_signed_in_controllers() > 0)
	{
		XUID users[4];
		long count = 0;
		long i;

		network_session_manager_check_joining_leader();
		for (i = 0; i < 4; i++)
		{
			if (network_session_interface_get_user_xuid(i, &users[count]))
				count++;
		}
		network_session_manager_join(target, count, users, flag);
		session_join_status_screen_open();
	}
	else
	{
		dialog_ok_show(1, 0x44, 4, 1 << controller, 0, 0);
	}
}

long network_session_manager_get_match_mode(void);
long network_session_manager_matchmaking_stage(void);
bool __stdcall network_session_manager_player_counts(long a, long b, long c);

/* The matchmaking screen uses a single stage number. In mode 3, the five steps of the search
   and match startup occupy stages 3 through 7. Zero means there is no stage to show. */
// @retail 0x199d7c
long session_matchmaking_get_stage(void)
{
	switch (network_session_manager_get_match_mode())
	{
	case 1:
		return 1;
	case 2:
		return 8;
	case 4:
		return 2;
	case 3:
		break;
	default:
		return 0;
	}
	long result;
	switch (network_session_manager_matchmaking_stage())
	{
	case 0:
		return 0;
	case 1:
		result = 3;
		break;
	case 2:
		result = 4;
		break;
	case 3:
		result = 5;
		break;
	case 4:
		result = 6;
		break;
	case 5:
		result = 7;
		break;
	default:
		return 0;
	}
	return result;
}

// Stages 4 and 6 report how many players have gathered. The arguments a, b and c hold
// the addresses of the current count, maximum and minimum, respectively.
// @retail 0x199dc9
bool session_matchmaking_get_counts(long a, long b, long c)
{
	bool result = false;

	if (session_matchmaking_get_stage() == 4 || session_matchmaking_get_stage() == 6)
	{
		result = network_session_manager_player_counts(a, b, c);
	}
	return result;
}

void online_task_screen_open(long a, long b, long load, long c, long d);
class c_online_task_screen;
void __stdcall session_leave_task_screen_begin(c_online_task_screen *screen);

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

long __stdcall network_session_interface_check_hopper(long index);

// @retail 0x199e6d
bool session_lobby_can_enter_hopper(long index)
{
	return network_session_interface_check_hopper(index) == 0;
}

bool network_session_interface_set_hopper(long value);
void global_preferences_set_playlist(long value);

long simulation_get_connection_stage(void);

/* The joining screen changes its message with the connection stage. Its progress bar stays empty. */
// @retail 0x19a02d
void __stdcall session_join_get_progress(long *string_handle, real *progress)
{
	switch (simulation_get_connection_stage())
	{
	case 2:
		*string_handle = 0x1300079e;
		break;
	case 1:
	case 3:
		*string_handle = 0xf00079f;
		break;
	case 9:
	case 11:
		*string_handle = 0x120007a0;
		break;
	case 4:
	case 10:
		*string_handle = 0xf0007a1;
		break;
	case 5:
	case 7:
	case 8:
		*string_handle = 0x160007a2;
		break;
	case 6:
	case 12:
	case 13:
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
void session_lobby_set_hopper(long value)
{
	if (network_session_interface_set_hopper(value))
		global_preferences_set_playlist(value);
}

void __stdcall bandwidth_estimate_add_probe_result(const byte *data);
void network_session_interface_set_unknown64(const byte *data, long unknown84);

// The probe updates the bandwidth estimate. The session also receives the NAT type in value.
// @retail 0x19adf6
void session_record_connection_probe(const byte *data, long value)
{
	bandwidth_estimate_add_probe_result(data);
	network_session_interface_set_unknown64(data, value);
}

/* The last known lobby mode determines where the player returns after leaving the session. */
long g_session_lobby_pending_mode = NONE;

word player_slots_signed_in_mask(void);
bool simulation_is_halted();
bool game_mode_uses_network();
bool online_is_logged_on();
void __stdcall main_menu_request(long a);
void network_session_manager_request_mode_acknowledge(void);
bool window_manager_return_to_screen(long channel, long index, long value);
bool window_manager_window_has_dialog(long channel, long index, long dialog_id);
void player_slots_sign_out_all(void);
void __stdcall window_manager_open_initial_screen(long reason);
void dialog_choice_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_closed_callback closed);
bool __stdcall dialog_callback_return_to_main_menu(long controller);
bool __stdcall dialog_callback_dashboard_network_configuration(long controller_index);
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);
c_ui_screen *__stdcall signin_screen_load_campaign(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters);
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
extern bool g_main_map_change_pending;

/* While a session is active, the lobby remembers its mode. When the session ends, that mode
   and the focused screen determine which menu or disconnect dialog appears.
   The caller passes the menu in change, the session's menu state in pending and the screen ID in error. */
// @retail 0x19ae0f
void session_lobby_on_state_change(long change, long pending, long error)
{
	/* Reading the screen ID through its address matches the original's code. */
	long const volatile *error_reference = &error;

	if (pending)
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
		parameters.field_c = 0;
		switch (change)
		{
		case 0:
			break;
		case 1:
			break;
		case 2:
			network_session_manager_request_mode_acknowledge();
			if (window_manager_return_to_screen(5, 4, 0xba))
			{
				return;
			}
			// If the Xbox Live menu is no longer in the history, use the lobby's return path.
		case 3:
		{
			bool handled = false;

			switch (mode)
			{
			case 0:
			case 1:
				if (*error_reference == 0x1e)
				{
					return;
				}
				if (*error_reference == 0xe)
				{
					show_game_menu = true;
					handled = true;
				}
				break;
			case 2:
			case 3:
				if (*error_reference == 0xe)
				{
					if (window_manager_return_to_screen(5, 4, 0xd) || window_manager_return_to_screen(5, 4, 0x1e))
					{
						return;
					}
					show_lobby = true;
					handled = true;
				}
				break;
			case 4:
			case 5:
				if (*error_reference == 0xe)
				{
					return;
				}
				break;
			case 6:
			{
				long error_code = *error_reference;

				if (error_code == 0xe)
				{
					handled = window_manager_return_to_screen(5, 4, 0xba);
				}
				else if (error_code == 0xdb || error_code == 0xed || error_code == 0xdc)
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
		case 6:
			if (*error_reference == 0x10)
			{
				switch (mode)
				{
				case 0:
				case 1:
					show_game_menu = true;
					break;
				case 2:
				case 3:
					show_lobby = true;
					break;
				case 4:
				case 5:
				case 6:
					show_main_menu = true;
					break;
				}
				break;
			}
		default:
			show_main_menu = true;
			break;
		case 4:
		{
			long dialog_id = NONE;

			if (!simulation_is_halted() && !game_mode_uses_network())
			{
				return;
			}
			// A player who chose to leave skips the lost connection dialog.
			if (g_session_lobby_state.leave_was_chosen)
			{
				main_menu_request(0);
				return;
			}
			bool choice = false;
			dialog_choice_callback first_chosen = dialog_callback_return_to_main_menu;
			dialog_choice_callback second_chosen = 0;
			if (g_session_lobby_state.session_booted)
			{
				dialog_id = 0xb9;
				g_session_lobby_state.session_booted = false;
			}
			else
			{
				switch (mode)
				{
				case 0:
				case 1:
					main_menu_request(0);
					break;
				case 2:
				case 3:
					dialog_id = 5;
					break;
				case 4:
				case 5:
				case 6:
					if (online_is_logged_on())
					{
						dialog_id = 2;
					}
					else
					{
						dialog_id = 0x38;
						choice = true;
						first_chosen = dialog_callback_dashboard_network_configuration;
						second_chosen = dialog_callback_sign_out_to_main_menu;
					}
					break;
				}
			}
			if (dialog_id != NONE && !window_manager_window_has_dialog(1, 4, dialog_id))
			{
				if (choice)
				{
					dialog_choice_show(1, dialog_id, 4, player_slots_signed_in_mask(), first_chosen, second_chosen, 0);
				}
				else
				{
					dialog_ok_show(1, dialog_id, 4, player_slots_signed_in_mask(), first_chosen, 0);
				}
			}
			return;
		}
		}
		if (show_game_menu)
		{
			load = session_mode_is_campaign(mode) ? signin_screen_load_campaign : signin_screen_load_split_screen;
			screen_parameters_initialize((s_message *)&parameters, 7, 0, user_flags, 5, 4, (long)load);
			parameters.load(&parameters);
		}
		else if (show_lobby)
		{
			load = network_squad_browser_screen_load_system_link;
			screen_parameters_initialize((s_message *)&parameters, 7, 0, user_flags, 5, 4, (long)load);
			parameters.load(&parameters);
		}
		else if (show_main_menu)
		{
			if (online_is_logged_on())
			{
				load = xbox_live_menu_screen_load;
				screen_parameters_initialize((s_message *)&parameters, 7, 0, user_flags, 5, 4, (long)load);
				parameters.load(&parameters);
			}
			else
			{
				player_slots_sign_out_all();
				window_manager_open_initial_screen(0);
			}
		}
		else
		{
			return;
		}
	}
}

bool game_loop_running();

/* The squad browser has menu code 1. Other screens use the codes from session_lobby_get_menu_state.
   Some screens count as part of the lobby only while a lobby mode is known. */
// @retail 0x19b0e1
long session_lobby_classify_screen(long screen_id)
{
	long result = 0;

	if (game_loop_running() && g_current_game_options->state != 3)
	{
		result = 4;
	}
	else
	{
		long mode = session_lobby_get_mode();

		switch (screen_id)
		{
		case 0x0d:
			result = 1;
			break;
		case 0x0e:
			result = 3;
			break;
		case 0x17:
		case 0x18:
		case 0x19:
			result = 3;
			break;
		case 0xa8:
		case 0xa9:
		case 0xaa:
			result = 3;
			break;
		case 0xac:
		case 0xad:
			result = 3;
			break;
		case 0xaf:
		case 0xb0:
			result = 3;
			break;
		case 0xbf:
			result = 3;
			break;
		case 0xdc:
			result = 3;
			break;
		case 0x0f:
		case 0x11:
		case 0x3c:
		case 0xce:
			result = mode != NONE ? 3 : 0;
			break;
		case 0xcf:
		case 0xd0:
			result = mode != NONE ? 3 : 0;
			break;
		case 0x10:
			result = 6;
			break;
		case 0xb3:
		case 0xdb:
		case 0xed:
			result = 0;
			break;
		case 0xd2:
			result = 2;
			break;
		}
	}
	return result;
}

bool simulation_is_waiting_to_run(void);
short player_slot_count_active(void);
void window_manager_open_postgame_statistics(void);
long window_manager_focused_screen_id();
void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
c_ui_screen *window_manager_open_channel_5_screen(short user_flags, long load);
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall session_join_status_screen_load(s_screen_parameters *parameters);

/* The lobby opens the screen for the current session state, such as matchmaking or results.
   If the session is in play but the game is not running locally, the player leaves both sessions. */
// @retail 0x19b1c9
void session_lobby_sync_menu(long screen_id, long menu, long state)
{
	if (menu == 4 && simulation_is_waiting_to_run() && game_mode_uses_network())
	{
		// The game waits on the joining screen until the simulation can run.
		if (screen_id != 0xe7)
		{
			window_manager_open_channel_5_screen(player_slots_signed_in_mask(), (long)session_joining_screen_load);
		}
	}
	else if (!state || state == menu)
	{
		if (screen_id != 9 && screen_id != 0x1e && game_loop_running() && g_current_game_options->state == 3 && !player_slot_count_active())
		{
			main_menu_request(0);
		}
	}
	else if (menu == 4)
	{
		switch (state)
		{
		case 5:
			break;
		case 6:
			main_menu_request(6);
			break;
		default:
			main_menu_request(0);
			break;
		}
	}
	else
	{
		if (state != 4)
		{
			bool stay = true;

			switch (state)
			{
			case 1:
				stay = false;
				if (menu == 1)
					stay = true;
				break;
			case 2:
				if (menu != 2)
					stay = window_manager_open_channel_5_screen(player_slots_signed_in_mask(), (long)matchmaking_screen_load) != 0;
				break;
			case 3:
			{
				bool in_game = false;

				switch (menu)
				{
				case 0:
					in_game = true;
					break;
				case 1:
					in_game = true;
					break;
				case 2:
					in_game = true;
					break;
				case 6:
					in_game = true;
					break;
				}

				bool players = player_slot_count_active() > 0;

				if (in_game & players)
				{
					window_manager_open_channel_5_screen(NONE, (long)session_lobby_screen_load);
					return;
				}
				stay = false;
				break;
			}
			case 5:
				return;
			case 6:
				window_manager_open_postgame_statistics();
				return;
			case 7:
				if (screen_id != 0xcc)
				{
					window_manager_open_channel_5_screen(player_slots_signed_in_mask(), (long)session_join_status_screen_load);
				}
				return;
			default:
				stay = false;
				break;
			}
			if (stay)
				return;
		}
		network_session_manager_leave_session_a(false);
		network_session_manager_leave_session_b(false);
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

bool __stdcall network_session_interface_set_variant(s_game_variant *variant);
bool network_session_interface_set_value5dd0(short value);
void global_preferences_set_game_variant_name(wchar_t const *name);
bool session_lobby_set_difficulty(short index);
bool __stdcall session_lobby_set_variant(s_game_variant *variant);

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
bool session_lobby_set_difficulty(short index)
{
	bool result = network_session_interface_set_value5dd0(index);

	if (result && index != NONE)
	{
		session_lobby_set_variant(NULL);
	}
	return result;
}

long level_first_multiplayer_map(void);
bool session_lobby_set_map(long campaign_id, long map_id);
long __stdcall global_preferences_get_game_variant(byte *buffer);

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
		game_variant_initialize_defaults(&variant, 0);
		session_lobby_set_variant(&variant);
	}
}

#include "window_channels.h"

// The lobby clears local campaign choices and requests a playlist reset. Only the leader
// clears the session's variant.
// @retail 0x199a57
void session_lobby_reset_settings(void)
{
	g_window_manager.selected_variant_index = NONE;
	g_window_manager.campaign_id = NONE;
	g_window_manager.campaign_map_id = NONE;
	g_window_manager.selected_challenge_level = 0;
	g_window_manager.has_selected_variant = false;
	if (network_session_manager_is_leader())
	{
		session_lobby_set_variant(NULL);
	}
	session_lobby_set_hopper(NONE);
}

// The join screen waits on 0 and shows no dialog on success (3). Other results select a message,
// with 11 as the fallback. The screen closes once the session manager leaves the joining state.
// @retail 0x199cfc
long session_join_get_result(void)
{
	switch (g_session_lifecycle_state.state_joining.join_result)
	{
	case 0:
		return 0;
	case 1:
		return 2;
	case 2:
		return 3;
	case 3:
		return 4;
	case 4:
		return 5;
	case 5:
		return 5;
	case 6:
		return 6;
	case 7:
		return 7;
	case 8:
		return 8;
	case 9:
		return 9;
	case 11:
		return 9;
	case 12:
		return 10;
	case 13:
		return 10;
	case 16:
		return 11;
	default:
		return 11;
	}
}

/* The lobby uses these default messages unless the status needs details about the party or game. */
// @retail 0x19a50f
long session_lobby_status_string(long state)
{
	long result = 0;

	switch (state)
	{
	case 0:
		result = 0x0a0001e3;
		break;
	case 1:
		result = 0x0b0001e4;
		break;
	case 2:
		result = 0x0f000205;
		break;
	case 5:
		result = 0x11000209;
		break;
	case 6:
		result = 0x190007bb;
		break;
	case 4:
		result = 0x0a000208;
		break;
	case 9:
		result = 0x240001ef;
		break;
	case 11:
		result = 0x0c0001f2;
		break;
	case 12:
		result = 0x0e0001f3;
		break;
	case 13:
	case 14:
		result = 0x210001f4;
		break;
	case 15:
		result = 0x230001f5;
		break;
	case 16:
		result = 0x0f0001f7;
		break;
	case 17:
		result = 0x0f0001f8;
		break;
	case 18:
		result = 0x140001f9;
		break;
	case 19:
		result = 0x190001fa;
		break;
	case 20:
		result = 0x160001fb;
		break;
	case 21:
		result = 0x0f0001fc;
		break;
	case 22:
		result = 0x1c0001f6;
		break;
	case 3:
	case 24:
		result = 0x0f000206;
		break;
	case 25:
		result = 0x1a000207;
		break;
	}

	return result;
}

long network_session_interface_get_members_status(long *progress);
long network_session_interface_get_value_90(long *value94);
long network_session_interface_get_value_49ac(void);
long session_lobby_hopper_status(long state);
struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long key);

/* The lobby uses the map's limit for each game type to cap the number of distinct teams. */
struct s_session_map_view
{
	byte unknown000[0xc54];
	byte maximum_players[10];
};

/* Matchmaking checks playlist eligibility. Other games check map loading and player or team counts.
   Status 0 means there is no established party. Status 1 means the party is outside the lobby.
   When requested, progress gives the slowest machine's map load as a fraction from 0 to 1. */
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
		result = 0;
		goto done;
	}
	if (state != 3)
	{
		result = 1;
		goto done;
	}
	result = 9;
	if (session_lobby_is_matchmaking())
	{
		result = session_lobby_hopper_status(network_session_interface_check_hopper(network_session_interface_get_value_49c8()));
	}
	else
	{
		long mode = session_lobby_get_mode();
		bool host = mode == 0 || mode == 2 || mode == 4;
		long percent;
		long status = network_session_interface_get_members_status(&percent);
		real members_progress = (real)PIN(percent, 0, 100) * 0.01f;

		switch (status)
		{
		case 1:
			// Status 6 means the map copy failed here. Status 5 means it failed elsewhere.
			if (network_session_interface_get_value_90(&percent) == 1)
			{
				result = 6;
				goto done;
			}
			result = 5;
			break;
		case 2:
			// Status 4 means at least one machine is still loading the map.
			result = 4;
		case 3:
		case 4:
			if (*progress_reference)
			{
				**progress_reference = members_progress;
			}
			break;
		}
		if (result == 9 || result == 4)
		{
		// The host flag is true in campaign modes. The lobby reports 7 unless the party
		// has exactly two local players and no remote players.
		if (host)
		{
			long ready = 0;
			long present = 0;
			long index;

			for (index = 0; index < 16; index++)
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
			if (ready != 2 || present != ready)
			{
				result = 7;
			}
		}
		else
		{
			byte *data = network_session_interface_get_data_4db0();

			if (data && (*(dword *)(data + 0x48) & 1))
			{
				// Team games report 7 for no teams or more teams than the map allows.
				long maximum = 1;
				long count;
				dword teams;
				count = teams = 0;
				long a;
				long b;
				s_session_map_view *map;
				long index;

				session_lobby_get_map(&a, &b);
				map = (s_session_map_view *)level_find_multiplayer_map(b);
				if (map)
				{
					long setting = *(long *)(data + 0x44);

					if (setting >= 1 && setting <= 9)
					{
						maximum = map->maximum_players[setting];
						if (maximum <= 1)
							maximum = 1;
					}
				}
				for (index = 0; index < 16; index++)
				{
					if (session_party_has_player(index))
					{
						byte *player = session_party_get_player_properties(index);

						if (player)
						{
							char team = (char)player[0x7c];

							if (team >= 0 && team < 16 && !(teams & (1 << team)))
							{
								teams |= 1 << team;
								count++;
							}
						}
					}
				}
				if (count < 1 || count > maximum)
				{
					result = 7;
				}
			}
		}
		}
	}
	if (result == 9 || result == 4)
	{
		// A countdown takes priority (10). Otherwise the leader gets the start prompt (9)
		// and other players see the leader's status (8) unless they are waiting for the map (4).
		if (network_session_interface_get_value_49ac() >= 0)
		{
			result = 10;
		}
		else if (network_session_manager_is_leader())
		{
			result = 9;
		}
		else if (result == 9)
		{
			result = 8;
		}
	}
done:
	return result;
}

bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long mode);
long session_lobby_countdown_seconds(void);

/* Each controller has a 0xc70-byte player slot. Countdown requests use its session user index. */
struct s_countdown_controller_view
{
	dword flags;
	long session_user;
	byte unknown008[0xc70 - 8];
};

/* The leader starts the countdown at the requested number of seconds in status 9.
   In status 10 each press removes one second until the timer reaches minimum. */
// @retail 0x19a78e
bool session_lobby_advance_countdown(long controller, long countdown, long minimum)
{
	bool result = false;
	long state = session_lobby_get_status(NULL);
	long user = ((s_countdown_controller_view *)g_player_slots)[controller].session_user;

	if (user != NONE)
	{
		if (state == 9)
		{
			if (network_session_manager_is_leader() && network_session_interface_start_countdown(user, true, countdown, 0))
			{
				result = true;
			}
		}
		else if (state == 10)
		{
			long seconds = session_lobby_countdown_seconds();

			if (seconds > minimum && network_session_interface_start_countdown(user, true, seconds - 1, 0))
			{
				result = true;
			}
		}
	}
	return result;
}

/* The leader stops the countdown. Other players can delay it by requesting a new time in seconds.
   Mode 1 records which player requested the delay so the lobby can explain the wait. */
// @retail 0x19a7e9
bool session_lobby_interrupt_countdown(long controller, long value)
{
	bool result = false;
	long user = ((s_countdown_controller_view *)g_player_slots)[controller].session_user;

	if (user != NONE && network_session_interface_get_value_49ac() != NONE)
	{
		bool start;
		long mode = 0;

		if (network_session_manager_is_leader())
		{
			start = false;
		}
		else
		{
			if (session_lobby_get_status(NULL) != 10)
			{
				goto done;
			}
			start = true;
			mode = 1;
		}
		if (network_session_interface_start_countdown(user, start, value, mode))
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

	if (session_lobby_get_status(NULL) == 10)
	{
		result = network_session_interface_get_value_49ac();
		if (result <= 0)
		{
			result = 0;
		}
	}
	return result;
}

/* The lobby treats the game as starting during the countdown and while the session manager
   is starting the game (state 2) or already in play (state 3). */
// @retail 0x19a902
bool session_lobby_is_starting(void)
{
	long mode = 0;
	long state = session_lobby_get_status(NULL);
	bool result = false;

	if (g_network_subsystems_running)
	{
		mode = network_session_manager_current_state();
	}
	if (state == 10)
		result = true;
	else if (mode == 3 || mode == 2)
		result = true;
	return result;
}

/* Passing the playlist checks gives status 9. Failures map to lobby statuses 11 through 25.
   An unknown result gives status zero. */
// @retail 0x19a5fd
long session_lobby_hopper_status(long state)
{
	long result = 0;
	long table[16][2] =
	{
		{ 0, 0x9 },
		{ 1, 0xb },
		{ 2, 0xc },
		{ 3, 0xd },
		{ 4, 0xe },
		{ 5, 0xf },
		{ 6, 0x10 },
		{ 7, 0x11 },
		{ 8, 0x12 },
		{ 9, 0x13 },
		{ 0xa, 0x14 },
		{ 0xb, 0x15 },
		{ 0xc, 0x16 },
		{ 0xd, 0x17 },
		{ 0xe, 0x18 },
		{ 0xf, 0x19 },
	};
	for (dword i = 0; i < 16; i++)
	{
		if (table[i][0] == state)
		{
			result = table[i][1];
			break;
		}
	}
	return result;
}

// Other players see a different waiting message while the leader edits the game settings.
// @retail 0x199e7e
bool session_leader_set_editing(byte value)
{
	bool result = false;

	if (network_session_interface_get_data_49a1())
	{
		byte copy = value;

		if (network_session_interface_set_value49a1(&copy))
			result = true;
	}
	return result;
}

// Any choice other than 0 or 1 closes the party to new join requests.
// @retail 0x19a148
bool session_lobby_set_privacy(long privacy)
{
	long value;

	switch (privacy)
	{
	case 0:
		value = 0;
		break;
	case 1:
		value = 1;
		break;
	default:
		value = 2;
		break;
	}
	return network_session_interface_set_value498c(value);
}

// @retail 0x19a1bd
bool session_party_request_game_end(void)
{
	bool result = false;

	if (network_session_manager_is_leader())
		result = network_session_interface_set_value49c4();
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
		result = network_session_interface_set_value4d08_and_stop_countdown(campaign_id, map_id, path);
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

			for (index = 0; index < 16; index++)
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

		for (index = 0; index < 16; index++)
		{
			if ((session->player_mask & (1 << index)) && xuid_equal((XUID const *)&session->players[index].user_id, xuid, true))
			{
				result = index;
				break;
			}
		}
	}
	return result;
}

struct s_network_session_state_view;
bool network_session_manager_get_active(s_network_session_state_view **out);

// The search uses the party in states 1 through 6, then the match from startup through results (7 to 9).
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

void network_session_manager_check_joining_leader(void);
void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
bool network_session_manager_set_mode(void);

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
		network_session_manager_set_mode();
}

long player_slots_get_campaign_level(void);
s_record_pool *level_get_campaign_list();
void window_manager_set_campaign_difficulty(long value);


/* The first signed-in profile or the global preferences supply the last campaign map.
   The lobby uses its first map (0x69) if the saved map is missing or has a lower ID.
   The leader sets the session's map and starts with difficulty 1. */
// @retail 0x199a92
void session_lobby_select_campaign(void)
{
	g_window_manager.campaign_id = 1;
	if (level_get_campaign_list())
	{
		long map_id = player_slots_get_campaign_level();
		s_entry_a *level;

		if (map_id < 0x69)
			map_id = 0x69;
		if (!level_find_campaign_scenario(1, map_id))
			map_id = 0x69;
		level = level_find_campaign_scenario(1, map_id);
		if (level)
		{
			g_window_manager.campaign_map_id = level->key1;
			window_manager_set_campaign_difficulty(g_window_manager.selected_challenge_level);
			g_window_manager.is_campaign_resume_requested = false;
			if (network_session_manager_is_leader())
			{
				session_lobby_set_map(1, level->key1);
				session_lobby_set_difficulty(1);
			}
		}
	}
}

word *player_slot_get_name(long index);
bool network_session_interface_set_value49a4(long value);
void session_lobby_restore_custom_game(void);

/* The first signed-in player gives the machine and session their names.
   Mode 0 selects the campaign and mode 2 restores a custom game. Other values only set the names. */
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
	if (mode == 0)
	{
		network_session_interface_set_value49a4(1);
		session_lobby_select_campaign();
	}
	else if (mode == 2)
	{
		network_session_interface_set_value49a4(1);
		session_lobby_restore_custom_game();
	}
}

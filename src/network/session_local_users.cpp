// @flags /O2 /Ob1 /Gr
/* The session interface keeps up to four local users in sync with the players on each session's roster.
   As the host it also assigns every player's settings. The lobby reads and changes the party's settings here,
   checks the active session for map progress and checks whether the party can enter a playlist, which the code
   calls a hopper. Start at network_session_interface_update near the end.
   A member is a machine on the roster. Its players can each have their own controller and voice settings.
   voice_update_local_properties and network_session_interface_update_ratings refresh local users' records.
   The host also uses sort_key_less_than to rank players by score for the session browser.
   The manager declares party_session as a pointer to an incomplete type. The casts to c_network_game_session
   let this file read the session state, roster and settings.
   The party stays the active session through matchmaking. The match takes over from its start to its results. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "online_tasks.h"
#include "network_configuration_records.h"
#include "network_session_codecs.h"
#include "session_states.h"
#include "game_variant_validation.h"
#include "layout_checks.h"
#include "network_session_host_and_peers.h"
#include "network_session_leave_query.h"
#include "network_session_leader_query.h"
#include "network_session_state_queries.h"
#include "online_session_and_ratings.h"
#include "session_local_users.h"
#include "session_interface_globals.h"
#include "network_bandwidth_estimate.h"
#include "matchmaking_hopper_list.h"
#include "player_team_colors.h"
#include "cached_language.h"
#include "network_session_map_status.h"
#include "network_voice.h"
#include "recent_players_cache.h"
#include "matchmaking_hopper.h"
#include "session_channel_observer.h"
#include "online_round_state.h"
#include "network_lifecycle.h"
#include "player_slots.h"

#define k_lowest_signed_long 0x80000000
#define k_highest_signed_long 0x7fffffff

enum
{
	k_member_latency_minimum = 50, /* milliseconds */
	k_first_custom_game_team = 0,
	k_highest_custom_game_team = k_variant_team_limit - 1,
	_player_handicap_none = 0
};

// Returns the player limit that the lobby uses to warn about insufficient host bandwidth.
// The best host candidate's upload rate and the configured minimum set this limit.
// The roster has a separate player limit. Without a party the function returns zero.
// @retail 0x63ec0
long network_session_interface_player_limit(void)
{
	long result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		// The roster in the session starts at membership_version.
		if (session->state != _network_session_state_none)
			network_session_estimate_hosting_capacity(session->host_member_index,
				(const s_network_session_membership *)((byte *)session +
					offsetof(c_network_game_session, membership_version)), 0, 0, 0, &result);
	}
	return result;
}

s_session_interface_globals g_network_session_interface_globals;

// Returns the live party session or NULL. A leaving or disbanding party can still be live.
// The party supplies lobby settings even during a match.
static inline c_network_game_session *session_interface_get_live_party(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long state = session->state;
		if (state != _network_session_state_none && SESSION_STATE_IS_LIVE(state))
			result = session;
	}
	return result;
}

/* Returns true if both online IDs (XUIDs) have the same account ID and, when requested, the same guest number.
   Guests share an account ID. Their guest numbers distinguish them from the other players on that account.
   A null pointer never matches. */
// @retail 0x63d00
inline bool xuid_equal(XUID const *left, XUID const *right, bool compare_guest_number)
{
	bool result = false;

	if (left && right)
	{
		if (compare_guest_number)
			result = XOnlineAreUsersIdentical(left, right);
		else
			result = left->qwUserID == right->qwUserID;
	}
	return result;
}

// Clears the local users and settings, keeps the list of the three sessions and always returns true.
// @retail 0x63d50
bool network_session_interface_initialize(s_network_session_list *session_list)
{
	memset(&g_network_session_interface_globals, 0, sizeof(g_network_session_interface_globals));
	g_network_session_interface_globals.session_list = session_list;
	g_network_session_interface_globals.initialized = true;
	g_network_session_interface_globals.hopper_index = NONE;
	return true;
}

// Clears a session's properties update time and all four users' request times and failed addition flags for it.
// The update calls this after the session resets.
// @retail 0x63dc0
void network_session_interface_clear_session_slot(long session_index)
{
	g_network_session_interface_globals.last_properties_update_time[session_index] = 0;
	for (short user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
	{
		g_network_session_interface_globals.users[user_index].add_request_times[session_index] = 0;
		g_network_session_interface_globals.users[user_index].update_request_times[session_index] = 0;
		g_network_session_interface_globals.users[user_index].remove_request_times[session_index] = 0;
		g_network_session_interface_globals.users[user_index].add_request_failed[session_index] = 0;
	}
}

// Returns true and stores the party's session in *session if the session is open.
// Any state except closed counts as open. Callers check separately whether the roster is available.
static inline bool session_interface_find_open_party(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (current->state != _network_session_state_none)
		{
			*session = current;
			result = true;
		}
	}
	return result;
}

// Tells whether this machine leads a party that is in the lobby and so can change its settings.
// Another machine can host the session.
// @retail 0x63f00
bool network_session_interface_local_is_lobby_leader(void)
{
	bool result = false;
	c_network_game_session *session;
	if (session_interface_find_open_party(&session) && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session) && session->session_mode == _network_session_mode_lobby)
			result = true;
	}
	return result;
}

// Tells whether the party sets up its own game or looks for a match. Returns _party_purpose_none without a live party.
// @retail 0x64160
long network_session_interface_get_party_purpose(void)
{
	long result = _party_purpose_none;
	c_network_game_session *session = session_interface_get_live_party();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->party_purpose;
	return result;
}

// Requests a countdown stop. Returns true for a live session even if the request goes unsent.
static inline bool session_interface_stop_countdown(c_network_game_session *session)
{
	return network_session_request_countdown_change(session, false, 0 /* seconds left */, _countdown_delay_none, 0);
}

// Requests game rules, how the machines share the simulation and a countdown stop as lobby leader.
// Each request depends on the previous one succeeding. A null or inactive variant requests empty rules.
// Returns true if all three succeed locally, even without a channel to the host.
// @retail 0x64060
bool __stdcall network_session_interface_set_variant(s_game_variant *variant)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = 0;
		session_interface_find_open_party(&session);
		long simulation_kind;
		if (session->network_type == _network_session_type_offline)
			simulation_kind = _session_simulation_local;
		else if (!variant)
			simulation_kind = _session_simulation_synchronous;
		else
			simulation_kind = game_variant_get_simulation_kind(variant);
		result = network_session_parameters_set_game_variant(session, (const s_session_game_variant *)variant) &&
			network_session_parameters_set_simulation_kind(session, simulation_kind) &&
			session_interface_stop_countdown(session);
	}
	return result;
}

// Returns the party's playlist index, or NONE without a selection.
// The inline declaration controls how the original compiler expands this lookup.
inline long network_session_interface_get_hopper_index(void);

// Returns the index of the party's playlist, the hopper, or NONE without a selection.
// @retail 0x641f0
long network_session_interface_get_hopper_index(void)
{
	long result = NONE;
	c_network_game_session *session = session_interface_get_live_party();
	if (session)
		result = session->get_hopper_index();
	return result;
}

// Returns who may join the party, an e_network_session_privacy. Without a live party that is public.
// @retail 0x64260
long network_session_interface_get_privacy(void)
{
	long result = _network_session_privacy_public;
	c_network_game_session *session = session_interface_get_live_party();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

// Returns the party's flag for a leader who is editing the settings, or a null pointer without a live party.
// @retail 0x642d0
byte *network_session_interface_get_leader_editing_flags(void)
{
	byte *result = 0;
	c_network_game_session *session = session_interface_get_live_party();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->leader_is_editing;
	return result;
}

// Sets the names that this machine reports to its sessions. Longer names are cut off.
// @retail 0x645d0
void network_session_interface_set_local_name(const wchar_t *machine_name, const wchar_t *session_name)
{
	wcsncpy(g_network_session_interface_globals.machine_name, machine_name, k_machine_name_length - 1);
	g_network_session_interface_globals.machine_name[k_machine_name_length - 1] = 0;
	wcsncpy(g_network_session_interface_globals.session_name, session_name, k_session_name_length - 1);
	g_network_session_interface_globals.session_name[k_session_name_length - 1] = 0;
}

// Frees a local slot. Roster updates then request removal of its player.
// @retail 0x64690
void network_session_interface_clear_user(long user_index)
{
	memset(&g_network_session_interface_globals.users[user_index], 0, sizeof(s_session_interface_user));
}

struct s_local_user_identifier;
inline void local_user_identifier_build(s_local_user_identifier *identifier, long index);

// Takes the first free local slot for a user and returns its index. The caller makes sure that there is one.
// The caller can supply a local or online ID. A null pointer makes the function build a local ID
// from the machine address and the new slot index.
// @retail 0x64610
long __stdcall network_session_interface_allocate_user(dword *xuid)
{
	long user_index = NONE;
	XUID generated;
	// The extra reference to the ID matches the original's code.
	dword *const *xuid_reference = &xuid;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (!g_network_session_interface_globals.users[i].valid)
		{
			user_index = i;
			break;
		}
	}
	if (!xuid)
	{
		local_user_identifier_build((s_local_user_identifier *)&generated, user_index);
		xuid = (dword *)&generated;
	}
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	memset(user, 0, sizeof(*user));
	g_network_session_interface_globals.users[user_index].valid = true;
	g_network_session_interface_globals.users[user_index].xuid = *(XUID *)xuid;
	return user_index;
}

// Supplies the requested roster fields and returns true if the session is live.
// Keep this inline declaration for the original compiler's calls before the definition.
inline bool network_session_get_membership(c_network_game_session *session, long *membership_version,
	long *local_member_index, long *host_member_index, long *leader_member_index, long *member_count,
	s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players);

// What a local user needs from the session's roster next, by network_session_interface_get_user_state.
enum e_local_user_state
{
	_local_user_not_wanted,          /* absent, or known only on this machine while online */
	_local_user_waiting_for_session,
	_local_user_to_be_added,
	_local_user_add_failed,          /* the session was full, or the request was refused or could not be made */
	_local_user_without_controller,  /* the session has the player but no settings yet */
	_local_user_outdated,            /* the controller, requested settings or voice flags differ */
	_local_user_up_to_date
};

// Tells whether the session needs to add, update or remove the local user's player, an e_local_user_state.
// While signed in online, a user with only a local ID counts as absent in every session.
// @retail 0x646b0
long network_session_interface_get_user_state(c_network_game_session *session, long user_index)
{
	if (g_network_session_interface_globals.users[user_index].valid &&
		!(online_logon_connected() &&
			g_network_session_interface_globals.users[user_index].xuid.dwUserFlags == k_local_user_signature))
	{
		long local_member_index;
		s_session_member *members;
		s_network_session_player *players;
		if (network_session_get_membership(session, NULL, &local_member_index, NULL, NULL, NULL,
			&members, NULL, NULL, &players))
		{
			long player_index = members[local_member_index].player_indices[user_index];
			if (player_index != NONE)
			{
				s_network_session_player *player = &players[player_index];
				if (player->controller_index != NONE)
				{
					if (player->controller_index == g_network_session_interface_globals.users[user_index].controller_index &&
						memcmp(player->requested_properties,
							g_network_session_interface_globals.users[user_index].properties,
							sizeof(player->requested_properties)) == 0 &&
						player->voice_flags == g_network_session_interface_globals.users[user_index].voice_flags)
						return _local_user_up_to_date;
					return _local_user_outdated;
				}
				return _local_user_without_controller;
			}
			return g_network_session_interface_globals.users[user_index].add_request_failed[session->owner_index] ?
				_local_user_add_failed : _local_user_to_be_added;
		}
		return _local_user_waiting_for_session;
	}
	return _local_user_not_wanted;
}

// Copies the user's XUID and returns true if the local slot is in use.
// The ID can come from an online account or from this machine. An empty slot leaves the output untouched
// and returns false.
// @retail 0x647a0
bool network_session_interface_get_user_xuid(long user_index, XUID *xuid)
{
	bool result = false;
	if (g_network_session_interface_globals.users[user_index].valid)
	{
		*xuid = g_network_session_interface_globals.users[user_index].xuid;
		result = true;
	}
	return result;
}

// Copies a local user's controller index, settings and voice flags and returns true if the slot is in use.
// The caller can omit any output. An unused slot returns false and leaves all outputs untouched.
// @retail 0x647d0
inline bool network_session_interface_get_user_properties(long user_index, long *controller_index,
	byte *properties, long *voice_flags)
{
	bool result = false;
	if (g_network_session_interface_globals.users[user_index].valid)
	{
		if (controller_index)
			*controller_index = g_network_session_interface_globals.users[user_index].controller_index;
		if (properties)
			memcpy(properties, g_network_session_interface_globals.users[user_index].properties,
				sizeof(g_network_session_interface_globals.users[user_index].properties));
		if (voice_flags)
			*voice_flags = g_network_session_interface_globals.users[user_index].voice_flags;
		result = true;
	}
	return result;
}

// Stores the online ID for this local slot, even if the slot is inactive.
// @retail 0x64820
void network_session_interface_set_user_xuid(long user_index, const XUID *xuid)
{
	g_network_session_interface_globals.users[user_index].xuid = *xuid;
}

// Stores a local user's controller index, settings and voice flags for the next roster update.
// @retail 0x64840
void network_session_interface_set_user_properties(long user_index, long controller_index,
	const byte *properties, long voice_flags)
{
	g_network_session_interface_globals.users[user_index].controller_index = controller_index;
	memcpy(g_network_session_interface_globals.users[user_index].properties, properties,
		sizeof(g_network_session_interface_globals.users[user_index].properties));
	g_network_session_interface_globals.users[user_index].voice_flags = voice_flags;
}

// Saves the connection probe (s_qos_result), NAT type, upload estimate and player limit.
// The probe measures connection quality. nat_type describes the network address translation (NAT)
// between the console and the internet.
// @retail 0x64870
void network_session_interface_set_connection_probe(const byte *probe, long nat_type)
{
	g_network_session_interface_globals.has_qos_result = true;
	memcpy(&g_network_session_interface_globals.connection_probe, probe,
		sizeof(g_network_session_interface_globals.connection_probe));
	g_network_session_interface_globals.address_translation_mode = nat_type;
	g_network_session_interface_globals.estimated_bandwidth = g_transport_and_bandwidth_globals.estimated_bandwidth;
	g_network_session_interface_globals.player_limit = g_transport_and_bandwidth_globals.player_limit;
}

// Copies the saved connection probe with the NAT type, upload estimate and player limit and returns true
// if there is one. Without a saved probe it returns false and leaves all outputs untouched.
// @retail 0x648b0
bool network_session_interface_get_connection_probe(byte *probe, long *nat_type, long *estimated_bandwidth,
	long *player_limit)
{
	bool result = false;
	if (g_network_session_interface_globals.has_qos_result)
	{
		memcpy(probe, &g_network_session_interface_globals.connection_probe,
			sizeof(g_network_session_interface_globals.connection_probe));
		*nat_type = g_network_session_interface_globals.address_translation_mode;
		*estimated_bandwidth = g_network_session_interface_globals.estimated_bandwidth;
		*player_limit = g_network_session_interface_globals.player_limit;
		result = true;
	}
	return result;
}

/* Finds the active session and returns true if it is open. The caller checks whether it is live.
   The party is active from pre-game through matchmaking, the match from start-match through post-match.
   network_session_interface_update_map_status chooses differently. It uses no session while the manager is in its
   joining state, and it already uses the match during matchmaking. */
static inline bool session_interface_find_active_session(c_network_game_session **session)
{
	return network_session_manager_get_active((s_network_session_state_view **)session);
}

// Gets the campaign ID, map ID and scenario path that the active session has selected. The path stays in the session.
// Returns true if the session is live and has a map ID and a nonempty path.
// Otherwise it returns false and leaves all three outputs untouched.
// @retail 0x64970
bool network_session_interface_get_map_selection(long *campaign_id, long *map_id, byte **scenario_path)
{
	bool result = false;
	c_network_game_session *session = 0;
	if (session_interface_find_active_session(&session) && SESSION_STATE_IS_LIVE(session->state))
		result = session->get_map_selection(campaign_id, map_id, scenario_path);
	return result;
}

// Returns the multiplayer rules as bytes, or NULL outside a live session.
static inline byte *session_get_live_rules(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->multiplayer_rules;
	return result;
}

// Returns the active session's multiplayer rules, an s_game_variant, or a null pointer unless the session is live.
// The repeated state checks here and in the difficulty lookup match the original's code.
// @retail 0x649c0
byte *network_session_interface_get_game_variant(void)
{
	byte *result = 0;
	c_network_game_session *session = 0;
	bool found = session_interface_find_active_session(&session);
	if (found)
	{
		long state = session->state;
		if (state > _network_session_state_leaving_join)
		{
			if (state <= _network_session_state_host_transition)
				result = session_get_live_rules(session);
		}
	}
	return result;
}

// Returns the campaign difficulty, or NONE outside a live session.
static inline short session_get_campaign_difficulty(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// Returns the active session's campaign difficulty, or NONE if none is available.
// @retail 0x64a10
short network_session_interface_get_campaign_difficulty(void)
{
	c_network_game_session *session = 0;
	short result = NONE;
	bool found = session_interface_find_active_session(&session);
	if (found)
	{
		long state = session->state;
		if (state > _network_session_state_leaving_join)
		{
			if (state <= _network_session_state_host_transition)
				result = session_get_campaign_difficulty(session);
		}
	}
	return result;
}

// Returns the seconds left on the party's countdown, or NONE while it is inactive.
// @retail 0x64a60
long network_session_interface_get_countdown_seconds(void)
{
	long result = NONE;
	c_network_game_session *session = session_interface_get_live_party();
	if (session)
	{
		result = NONE;
		if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active)
			result = session->countdown_time;
	}
	return result;
}

// Returns an e_countdown_delay, which tells whether a player or the machines are delaying the party's countdown.
// An inactive countdown has no delay.
// @retail 0x64ab0
long network_session_interface_get_countdown_mode(void)
{
	long result = _countdown_delay_none;
	c_network_game_session *session = session_interface_get_live_party();
	if (session)
	{
		result = _countdown_delay_none;
		if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active)
			result = session->countdown_mode;
	}
	return result;
}

// Returns the ID of the player delaying the countdown, or NULL for any other countdown state.
static inline byte *session_get_delaying_player_id(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active &&
		session->countdown_mode == _countdown_delay_by_player)
		result = session->delaying_player_id;
	return result;
}

// Returns the delaying player's party slot, or NONE if there is no delay or no matching player.
// @retail 0x64b00
long network_session_interface_find_delaying_player(void)
{
	long result = NONE;
	c_network_game_session *session = session_interface_get_live_party();
	if (session)
	{
		byte *delaying_player_id = session_get_delaying_player_id(session);
		if (delaying_player_id)
		{
			for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
			{
				if ((session->player_mask & (1 << player_index)) &&
					!memcmp(&session->players[player_index].user_id, delaying_player_id, sizeof(session->delaying_player_id)))
				{
					result = player_index;
					break;
				}
			}
		}
	}
	return result;
}

// Copies a session's ID and key and returns true if the session is open and has a key.
// The caller can omit either or both outputs. Any state except closed counts as open.
// Nothing in the source calls this function. network_session_interface_get_id below repeats the lookup.
// It stays separate to match the original's code and preserve the layout of the port's jump tables.
bool session_get_id(c_network_game_session *session, s_session_id *id, byte *key)
{
	bool result = false;
	if (session->state != _network_session_state_none && session->has_session_key)
	{
		if (id)
		{
			id->low = session->session_id_low;
			id->high = session->session_id_high;
		}
		if (key)
			memcpy(key, session->session_key, sizeof(session->session_key));
		result = true;
	}
	return result;
}

// Copies the active session's ID and key and returns true if the session is live and has a key.
// Both outputs are optional. The session needs a key even if the caller asks only for the ID.
// Keep the lookup here so the original compiler sees both state checks.
// @retail 0x64bc0
bool network_session_interface_get_id(s_session_id *id, byte *key)
{
	bool result = false;
	c_network_game_session *session = 0;
	if (session_interface_find_active_session(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		result = false;
		if (session->state != _network_session_state_none && session->has_session_key)
		{
			if (id)
			{
				id->low = session->session_id_low;
				id->high = session->session_id_high;
			}
			if (key)
				memcpy(key, session->session_key, sizeof(session->session_key));
			result = true;
		}
	}
	return result;
}

// Returns the party's e_network_session_type, or NONE without a live party.
// @retail 0x64c40
long network_session_interface_get_network_type(void)
{
	long result = NONE;
	c_network_game_session *session = session_interface_get_live_party();
	if (session)
		result = session->network_type;
	return result;
}

// Returns the player in an occupied roster slot, or NULL for an empty slot.
static inline s_network_session_player *session_get_player(c_network_game_session *session, dword index)
{
	s_network_session_player *result = 0;
	if (session->player_mask & (1 << index))
		result = &session->players[index];
	return result;
}

// Tells whether the live active session has a player with this account and guest number. Null never matches.
// @retail 0x64c70
bool network_session_interface_has_user(const XUID *xuid)
{
	// The union and shared return match the original's code.
	union
	{
		byte match_byte;
		bool has_match;
	} found;
	found.match_byte = 0;
	c_network_game_session *session = 0;
	if (session_interface_find_active_session(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		for (dword player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			s_network_session_player *player = session_get_player(session, player_index);
			if (player && xuid && player->user_id == xuid->qwUserID &&
				XOnlineUserGuestNumber(player->user_flags) == XOnlineUserGuestNumber(xuid->dwUserFlags))
			{
				found.match_byte = 1;
				goto done;
			}
		}
	}
done:
	return found.has_match;
}

// Returns the ID of the live party's entry in the online listings, or a null pointer if it has none.
// @retail 0x64cf0
s_session_id *network_session_interface_get_listing_id(void)
{
	s_session_id *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		long state = ((c_network_game_session *)g_session_lifecycle_state.party_session)->state;
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (state != _network_session_state_none && SESSION_STATE_IS_LIVE(state) && session->has_listing_id)
			result = &session->listing_id;
	}
	return result;
}

// Tells whether the left player ranks below the right one. Team score takes precedence over individual score.
// On a tie the player with the higher index ranks lower. The sort passes a context that this comparison does not use.
// @retail 0x64d30
bool __stdcall sort_key_less_than(const s_sort_key *left, const s_sort_key *right, void *unused)
{
	if (left->team_score < right->team_score)
		return true;
	else if (left->team_score > right->team_score)
		return false;
	else
	{
		if (left->score < right->score)
			return true;
		else if (left->score > right->score)
			return false;
		else if (left->player_index < right->player_index)
			return false;
		else
		{
			byte higher_index = left->player_index > right->player_index;
			return higher_index;
		}
	}
}

// Returns this machine's map load status and optional percentage. The lobby uses it to distinguish
// a local failure from one on another machine. During matchmaking it reports the match's map.
// @retail 0x65280
long network_session_interface_get_map_load_status(long *percent)
{
	if (percent)
		*percent = g_network_session_interface_globals.map_load_percent;
	return g_network_session_interface_globals.map_load_status;
}

// One member's map load status and percentage, two neighboring fields of s_session_member_properties.
// status is map_load_status and percent is map_load_percent. network_session_interface_get_members_status
// points this record at the first member's fields and advances it by sizeof(s_session_member) to reach
// the same fields in the next member, to match the original's code.
struct s_member_map_progress
{
	long status;
	long percent;
};
CHECK_LAYOUT(offsetof(s_session_member_properties, map_load_percent) -
	offsetof(s_session_member_properties, map_load_status) == offsetof(s_member_map_progress, percent));

// Combines the active session's map load reports into one e_map_load_status and an optional percentage.
// Any failure gives failed and 0%. Otherwise any copy gives copying and the percentage of the slowest copy.
// With no failures or copies, it returns 100% and either ready if reported or in game.
// Machines that report none are skipped. Without a live session it returns none and 0%.
// @retail 0x652a0
long network_session_interface_get_members_status(long *progress)
{
	c_network_game_session *session = 0;
	long status = _map_load_status_none;
	long lowest_percent = 0;
	if (session_interface_find_active_session(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		long member_count = session->member_count;
		status = _map_load_status_in_game;
		lowest_percent = k_map_load_complete_percent;
		long member_index = 0;
		if (member_count > 0)
		{
			s_member_map_progress *map = (s_member_map_progress *)&session->members[0].properties.map_load_status;
			do
			{
				long member_status = map->status;
				if (member_status == _map_load_status_failed)
				{
					status = _map_load_status_failed;
					lowest_percent = 0;
					break;
				}
				if (member_status != _map_load_status_in_game)
				{
					if (member_status == _map_load_status_ready)
					{
						if (status == _map_load_status_in_game)
							status = member_status;
					}
					else if (member_status == _map_load_status_copying)
					{
						status = member_status;
						if (lowest_percent > map->percent)
							lowest_percent = map->percent;
					}
				}
				member_index++;
				map = (s_member_map_progress *)((byte *)map + sizeof(s_session_member));
			} while (member_index < member_count);
		}
	}
	if (progress)
		*progress = lowest_percent;
	return status;
}

// Returns the session privacy setting, or public whenever the session is not live.
static inline long session_get_privacy(c_network_game_session *session)
{
	long result = _network_session_privacy_public;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

// Returns the player limit, or the full roster size whenever the session is not live.
static inline long session_get_maximum_player_count(c_network_game_session *session)
{
	long result = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->max_player_count;
	return result;
}

/* Returns the selected campaign difficulty, or NONE unless the session is live.
   The original expands the same lookup as session_get_campaign_difficulty here again. */
static __forceinline short session_get_selected_difficulty(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// Tells whether another player can join a live public party below its limit. A campaign difficulty
// selection or any stage from matchmaking through post-match blocks additions. Check local slots separately.
// @retail 0x63e00
bool network_session_interface_can_add_player(void)
{
	bool result = false;
	c_network_game_session *session;
	if (session_interface_find_open_party(&session) && session_state_is_live(session))
		result = session_get_privacy(session) == _network_session_privacy_public &&
			session->player_count < session_get_maximum_player_count(session) &&
			g_session_lifecycle_state.state != _session_manager_state_matchmaking &&
			g_session_lifecycle_state.state != _session_manager_state_start_match &&
			g_session_lifecycle_state.state != _session_manager_state_in_match &&
			g_session_lifecycle_state.state != _session_manager_state_post_match &&
			session_get_selected_difficulty(session) == NONE;
	return result;
}

// Supplies the requested fields of a session's roster and returns true if the session is live.
// Otherwise it returns false and leaves all outputs untouched. The caller can omit any output.
// The member and player arrays belong to the session.
// @retail 0x656e0
bool network_session_get_membership(c_network_game_session *session, long *membership_version,
	long *local_member_index, long *host_member_index, long *leader_member_index, long *member_count,
	s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players)
{
	bool result = false;
	if (network_session_is_live(session))
	{
		long local;
		long host;
		s_network_session_membership *membership = network_session_get_membership_block(session, &local, &host);
		if (membership_version)
			*membership_version = membership->version;
		if (local_member_index)
			*local_member_index = local;
		if (host_member_index)
			*host_member_index = host;
		if (leader_member_index)
			*leader_member_index = membership->leader_index;
		if (member_count)
			*member_count = membership->member_count;
		if (members)
			*members = membership->members;
		if (player_count)
			*player_count = membership->player_count;
		if (player_mask)
			*player_mask = membership->player_mask;
		if (players)
			*players = membership->players;
		result = true;
	}
	return result;
}

// Transfers party leadership to a remote player's machine or asks the host to do so.
// This machine must be the leader. The host and roster stay the same.
// Returns true even if the leader has no channel to the host. A remote host can still reject the request.
// @retail 0x64310
bool network_session_interface_delegate_leader(long player_index)
{
	bool result = false;
	c_network_game_session *session;
	long local_member_index;
	long leader_member_index;
	s_session_member *members;
	dword player_mask;
	s_network_session_player *players;
	if (session_interface_find_open_party(&session) &&
		network_session_get_membership(session, NULL, &local_member_index, NULL, &leader_member_index, NULL,
			&members, NULL, &player_mask, &players) &&
		local_member_index == leader_member_index && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != local_member_index &&
			network_session_delegate_leader(session, &members[player.member_index].identity))
			result = true;
	}
	return result;
}

// Removes a remote player and everyone else on that machine from the party, or asks the host to do so.
// This machine must be the leader. Returns true if it is and names a remote player.
// Success guarantees neither delivery nor removal.
// @retail 0x643f0
bool network_session_interface_boot_player_machine(long player_index)
{
	bool result = false;
	c_network_game_session *session;
	long local_member_index;
	long leader_member_index;
	s_session_member *members;
	dword player_mask;
	s_network_session_player *players;
	if (session_interface_find_open_party(&session) &&
		network_session_get_membership(session, NULL, &local_member_index, NULL, &leader_member_index, NULL,
			&members, NULL, &player_mask, &players) &&
		local_member_index == leader_member_index && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != local_member_index &&
			network_session_boot_machine(session, &members[player.member_index].identity))
			result = true;
	}
	return result;
}

// Returns the party's session in any state but closed, otherwise NULL.
static inline c_network_game_session *session_interface_get_open_party(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state != _network_session_state_none)
			result = session;
	}
	return result;
}

// Returns true if the session is live. Keep the direct range test here for the original compiler.
// session_state_is_live uses nested tests.
static inline bool session_is_established(c_network_game_session *session)
{
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		return true;
	}
	return false;
}

// Requests the campaign, map and scenario path as leader. Returns true for any live party,
// even for a nonleader who changes nothing or a leader without a channel to the host.
// @retail 0x63f50
bool network_session_interface_set_map_selection(long campaign_id, long map_id,
	const char *scenario_path)
{
	bool result = false;
	c_network_game_session *session = session_interface_get_open_party();
	if (session && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session))
			result = network_session_parameters_set_map_selection(session, campaign_id, map_id, scenario_path);
		else
			result = true;
	}
	return result;
}

// Changes the party's purpose as lobby leader or asks the host to change it.
// Returns true for the leader even without a channel to the host.
// @retail 0x63fb0
bool network_session_interface_set_party_purpose(long party_purpose)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
		result = network_session_parameters_set_party_purpose(session_interface_get_open_party(), party_purpose);
	return result;
}

// Requests a map change as lobby leader and, if that succeeds, a stop to the countdown.
// Returns true if both requests succeed locally, even without a channel to the host.
// @retail 0x63ff0
bool network_session_interface_set_map_selection_and_stop_countdown(long campaign_id, long map_id,
	const char *scenario_path)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = session_interface_get_open_party();
		result = network_session_parameters_set_map_selection(session, campaign_id, map_id, scenario_path) &&
			network_session_request_countdown_change(session, false, 0 /* seconds left */, _countdown_delay_none, 0);
	}
	return result;
}

// Requests a campaign difficulty as lobby leader and, on success, a countdown stop.
// Both can succeed locally without a host channel. NONE selects multiplayer at game start.
// @retail 0x64100
bool network_session_interface_set_campaign_difficulty(short difficulty)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = session_interface_get_open_party();
		result = network_session_parameters_set_campaign_difficulty(session, difficulty) &&
			network_session_request_countdown_change(session, false, 0 /* seconds left */, _countdown_delay_none, 0);
	}
	return result;
}

// Sets the party's playlist or asks the host to set it. Returns true for the lobby leader, even without a channel.
// The leader tries to update statistics and local players even if the request fails.
// Other machines return false and skip both updates.
// @retail 0x641a0
bool network_session_interface_set_hopper(long hopper_index)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = session_interface_get_open_party();
		result = network_session_parameters_set_hopper_index(session, hopper_index);
		matchmaking_statistics_update();
		network_session_interface_update_session(session);
	}
	return result;
}

// Sets who may join the party, an e_network_session_privacy, or asks the host to set it.
// Returns true for the live party's leader, even without a channel to the host.
// @retail 0x64230
bool network_session_interface_set_privacy(long privacy)
{
	bool result = false;
	c_network_game_session *session = session_interface_get_open_party();
	if (session && session_is_established(session))
		result = network_session_parameters_set_privacy(session, privacy);
	return result;
}

// Sets the flag that tells players whether the leader is editing the settings, or asks the host to set it.
// Returns true for the live party's leader, even without a channel to the host.
// @retail 0x642a0
bool network_session_interface_set_leader_editing_flags(const byte *leader_edits)
{
	bool result = false;
	c_network_game_session *session = session_interface_get_open_party();
	if (session && session_is_established(session))
		result = network_session_parameters_set_leader_editing_flags(session, leader_edits);
	return result;
}

// Requests an early end to the game. Returns true for the live party's leader in
// _session_manager_state_in_game, even without a channel to the host.
// @retail 0x643a0
bool network_session_interface_request_end(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == _session_manager_state_in_game)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state != _network_session_state_none && network_session_local_is_leader(session) &&
			network_session_parameters_request_end(session))
			result = true;
	}
	return result;
}

// Requests a countdown change in seconds. Returns true for a valid local user in a live party,
// even without a channel or a change to the timer. Only the leader can start or stop it.
// delay_mode gives the reason (e_countdown_delay). A player delay names the requester.
// @retail 0x64900
bool network_session_interface_request_countdown_change(long user_index, bool start, long countdown, long delay_mode)
{
	bool result = false;
	c_network_game_session *session = session_interface_get_open_party();
	if (session && session_is_established(session))
	{
		s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
		if (user->valid)
		{
			// The request takes the delaying player's XUID as 32-bit words.
			if (network_session_request_countdown_change(session, start, countdown, delay_mode, (const long *)&user->xuid))
				result = true;
		}
	}
	return result;
}

// Returns the time in milliseconds for roster requests. All requests share the fixed network time
// during a network update. Otherwise this reads GetTickCount. Keep the local copy for the original compiler.
static inline long session_interface_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
		time = g_network_time_fixed_value;
	else
		time = GetTickCount();
	return time;
}

// The host's refusals by local slot. refused_players already holds s_session_refused_player records. The byte cast
// keeps the original compiler's address calculation.
#define REFUSED_PLAYERS(session) ((const s_session_refused_player *)(const byte *)(session)->refused_players)

// Requests a place on the session's roster for a local user. Between attempts it checks for a refusal
// by slot and XUID. A peer starts the retry interval even without a channel to the host.
// A recorded failure stops retries until the session resets refusals or the local slot is cleared.
// @retail 0x65a60
void network_session_interface_add_user(c_network_game_session *session, long user_index)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long session_index = session->owner_index;
	long last_request_time = user->add_request_times[session_index];
	long elapsed = session_interface_time_get() - last_request_time;
	if (SESSION_STATE_IS_LIVE(session->state) &&
		(session->member_count > session->max_member_count || session->player_count + 1 > session->max_player_count))
	{
		user->add_request_failed[session_index] = true;
	}
	else if (elapsed >= g_network_configuration.player_add_retry_time)
	{
		if (network_session_player_add(session, user_index, &user->xuid, user->controller_index,
			user->properties, user->voice_flags))
			user->add_request_times[session_index] = session_interface_time_get();
		else
			user->add_request_failed[session_index] = true;
	}
	else
	{
		if (REFUSED_PLAYERS(session)[user_index].is_refused &&
			!memcmp(&user->xuid, &REFUSED_PLAYERS(session)[user_index].user_id, sizeof(XUID)))
			user->add_request_failed[session_index] = true;
	}
}

// Requests removal of a player from the roster by local user slot. player_index only tells
// whether the player is present. Removal restarts the host's retry timer.
// A live peer restarts its timer even without a channel to the host.
// @retail 0x65b80
void network_session_interface_remove_user(c_network_game_session *session, long user_index, long player_index)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long session_index = session->owner_index;
	if (player_index != NONE)
	{
		long last_request_time = user->remove_request_times[session_index];
		if (session_interface_time_get() - last_request_time >= g_network_configuration.player_remove_retry_time &&
			network_session_player_remove(session, user_index))
			user->remove_request_times[session_index] = session_interface_time_get();
	}
}

// Updates a local player's requested settings, controller index and voice flags.
// The timer restarts on a host update or a live peer's request, even without a channel.
// @retail 0x65c10
void network_session_interface_update_user(long user_index, c_network_game_session *session)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long session_index = session->owner_index;
	long last_request_time = user->update_request_times[session_index];
	if (session_interface_time_get() - last_request_time >= g_network_configuration.player_properties_update_time &&
		network_session_player_set_properties(session, user->properties, user_index, user->controller_index,
			user->voice_flags))
		user->update_request_times[session_index] = session_interface_time_get();
}

/* This machine's report of its latency to the other members. It has the layout of
   s_session_member_properties::member_latency, whose words e_member_latency_index names.
   The mask includes this machine and peers with probe results. Round-trip times are in milliseconds. */
struct s_session_member_latency
{
	dword member_mask;
	long minimum;
	long average;
	long maximum;
};

// Returns the channel index for a member, or NONE for a missing member or channel.
static inline long session_member_channel_get(c_network_game_session *session, long member_index)
{
	long result = NONE;
	if (member_index >= 0 && member_index < session->member_count && session->member_states[member_index].has_channel)
		result = session->member_states[member_index].channel_index;
	return result;
}

// Copies the connection probe results and returns true if they are valid on an established channel.
static inline bool observer_channel_get_qos(s_network_observer *observer, long channel_index, s_qos_result *qos)
{
	bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state == _network_observer_channel_state_established &&
		(channel->flags & _network_observer_channel_qos_valid_flag))
	{
		*qos = channel->qos_result;
		result = true;
	}
	return result;
}

// Returns true if it obtains connection quality measurements for this member.
static inline bool session_member_get_qos(s_network_observer *observer, c_network_game_session *session,
	long member_index, s_qos_result *qos)
{
	bool result = false;
	long channel_index = session_member_channel_get(session, member_index);
	if (channel_index != NONE)
		result = observer_channel_get_qos(observer, channel_index, qos);
	return result;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Calculates minimum, maximum and mean latency in milliseconds from peers' median round-trip times.
// Each median is limited to the range from 50 to 2,000 milliseconds before the calculation.
// The mean drops the same number of samples from each end of the sorted list, possibly none.
// The mask includes this machine and peers with valid probes on established channels. No samples give three zeros.
// @retail 0x64480
void network_session_get_member_latency(c_network_game_session *session, s_session_member_latency *latency)
{
	s_network_observer *observer = 0;
	long sample_count = 0;
	long maximum = k_lowest_signed_long;
	long minimum = k_highest_signed_long;
	long medians[MAXIMUM_PLAYERS_PER_SESSION];
	if (g_session_lifecycle_state.initialized)
		observer = (s_network_observer *)g_session_lifecycle_state.observer;
	long local_member_index = session->local_member_index;
	memset(latency, 0, sizeof(*latency));
	for (long member_index = 0; member_index < session->member_count; member_index++)
	{
		if (member_index != local_member_index)
		{
			s_qos_result qos;
			/* Reading the member count again matches the original's code. */
			_ReadWriteBarrier();
			if (!session_member_get_qos(observer, session, member_index, &qos))
				continue;
			long median = qos.rtt_median;
			if (median < k_member_latency_minimum)
				median = k_member_latency_minimum;
			else if (median > k_member_latency_maximum)
				median = k_member_latency_maximum;
			medians[sample_count++] = median;
			if (maximum <= median)
				maximum = median;
			if (minimum > median)
				minimum = median;
		}
		latency->member_mask |= 1 << member_index;
	}
	if (sample_count > 0)
	{
		latency->minimum = minimum;
		latency->maximum = maximum;
		latency->average = samples_trimmed_mean(medians, sample_count);
	}
}

/* Returns the e_online_round_status of this console's online round, the match it registers with Xbox Live.
   key is the session's round ID. If this console's round has a different round ID, the result is
   _online_round_status_none. The status lookup uses the game ID saved at round start. */
static inline long session_round_get_status(s_session_id key)
{
	long result = _online_round_status_none;
	// Each key stores its low and high words side by side for one 64-bit comparison.
	if (*(__int64 *)&ONLINE_ROUND->round_key == *(__int64 *)&key)
		result = online_round_get_status(ONLINE_ROUND->results_round_id.low, ONLINE_ROUND->results_round_id.high);
	return result;
}

// Returns the online round status, or _online_round_status_none if the session is not live,
// lacks a round ID or has a different round ID from this console's round.
static inline long session_get_online_round_status(c_network_game_session *session)
{
	long result = _online_round_status_none;
	if (SESSION_STATE_IS_LIVE(session->state) && session->has_round_id)
	{
		s_session_id key;
		key.low = session->round_id_low;
		key.high = session->round_id_high;
		result = session_round_get_status(key);
	}
	return result;
}

/* Reports this machine's names, connection quality, map progress and online round status to the session
   when they are new or changed and the update interval has passed.
   A live peer can restart the timer even without a host channel. */
// @retail 0x658c0
static void network_session_interface_update_local_properties(c_network_game_session *session, s_session_member *member)
{
	long session_index = session->owner_index;
	long last_update_time = g_network_session_interface_globals.last_properties_update_time[session_index];
	if (session_interface_time_get() - last_update_time >= g_network_configuration.member_properties_update_time)
	{
		s_session_member_properties properties;
		wcsncpy(properties.machine_name, g_network_session_interface_globals.machine_name, k_machine_name_length - 1);
		properties.machine_name[k_machine_name_length - 1] = 0;
		wcsncpy(properties.session_name, g_network_session_interface_globals.session_name, k_session_name_length - 1);
		properties.session_name[k_session_name_length - 1] = 0;

		// Use the current bandwidth estimate even if the connection probe has not returned.
		properties.downstream_bandwidth = 0;
		properties.estimated_bandwidth = 0;
		properties.address_translation_mode = _online_nat_type_unknown;
		network_session_get_member_latency(session, (s_session_member_latency *)properties.member_latency);
		if (g_network_session_interface_globals.has_qos_result)
		{
			properties.downstream_bandwidth = g_network_session_interface_globals.connection_probe.downstream_bits_per_second;
			properties.address_translation_mode = g_network_session_interface_globals.address_translation_mode;
		}
		properties.estimated_bandwidth = g_transport_and_bandwidth_globals.estimated_bandwidth;

		// Report progress on the selected map and map availability for each playlist.
		properties.map_load_status = g_network_session_interface_globals.map_load_status;
		properties.map_load_percent = g_network_session_interface_globals.map_load_percent;
		for (long hopper = 0; hopper < k_matchmaking_hopper_count; hopper++)
			properties.hopper_map_status[hopper] = matchmaking_hopper_get_map_status(hopper);
		properties.online_round_status = session_get_online_round_status(session);

		if (!member->properties_valid || memcmp(&member->properties, &properties, sizeof(properties)) != 0)
		{
			if (network_session_set_local_properties(session, &properties))
				g_network_session_interface_globals.last_properties_update_time[session_index] = session_interface_time_get();
		}
	}
}

/* What a player asked for, and what the host has given that player. */
#define REQUESTED(session, index) ((const s_player_properties *)(session)->players[index].requested_properties)
#define ASSIGNED(session, index) ((const s_player_properties *)(session)->players[index].assigned_properties)

// Assigns every player's settings as the host when the roster or game rules change.
// It keeps assigned names and tries to choose unique names for players who request a name before they have one.
// @retail 0x65cb0
void network_session_interface_update_player_properties(c_network_game_session *session)
{
	// Leave the roster alone while the host disbands the session or hands it over,
	// and while the new host waits for the peers to confirm the change.
	long state = session->state;
	if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
		state == _network_session_state_host_transition)
		return;

	long session_index = session->owner_index;
	const s_game_variant *variant = (const s_game_variant *)session_get_live_rules(session);
	if (variant)
	{
		// Either the rules or the roster can change the assignments.
		if (!memcmp(g_network_session_interface_globals.cached_game_variants[session_index], variant,
			sizeof(g_network_session_interface_globals.cached_game_variants[session_index])) &&
			g_network_session_interface_globals.membership_version[session_index] == session->membership_version)
			return;

		// Keep pointers into the roster so each new assignment is visible to the next name lookup.
		const wchar_t *assigned_names[MAXIMUM_PLAYERS_PER_SESSION];
		long name_count = 0;
		long player_index;
		dword player_mask = session->player_mask;
		for (player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if (player_mask & (1 << player_index))
				assigned_names[name_count++] = ASSIGNED(session, player_index)->name;
		}

		// Build each assignment from defaults so old settings cannot carry over to a new player.
		for (player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if (session->player_mask & (1 << player_index))
			{
				s_player_properties properties;

				memset(&properties, 0, sizeof(properties));
				memset(properties.appearance, 0, sizeof(properties.appearance));
				memset(properties.clan_id, 0, sizeof(properties.clan_id));
				properties.team = k_first_custom_game_team;
				properties.displayed_level = (byte)NONE;
				properties.highest_level = (byte)NONE;
				properties.hopper_index = NONE;
				properties.hopper_rating = NONE;
				properties.adjusted_level = NONE;
				properties.hopper_level = NONE;
				properties.handicap = _player_handicap_none;

				// Keep the assigned name even if the player asks for another one.
				if (wcslen(REQUESTED(session, player_index)->name) > 0 &&
					wcslen(ASSIGNED(session, player_index)->name) == 0)
				{
					player_name_choose_unique(properties.name, k_session_player_name_length,
						REQUESTED(session, player_index)->name, name_count, assigned_names);
				}
				else
				{
					wcsncpy(properties.name, ASSIGNED(session, player_index)->name, k_session_player_name_length - 1);
					properties.name[k_session_player_name_length - 1] = 0;
				}
				memcpy(properties.appearance, REQUESTED(session, player_index)->appearance,
					sizeof(properties.appearance));
				memcpy(properties.clan_id, REQUESTED(session, player_index)->clan_id, sizeof(properties.clan_id));
				memcpy(properties.clan_name, REQUESTED(session, player_index)->clan_name,
					sizeof(properties.clan_name));

				if (session->session_kind == _network_session_kind_party)
				{
					// In a game with teams the player gets the team asked for, within the limits. Otherwise each
					// player is a team. A request for NONE always keeps that value.
					char team = REQUESTED(session, player_index)->team;
					if (team == NONE)
						properties.team = team;
					else if (variant->rule_flags & k_variant_teams_flag)
					{
						if (team < 0)
							properties.team = k_first_custom_game_team;
						else
						{
							long requested_team = team;
							if (requested_team > k_highest_custom_game_team)
								properties.team = k_highest_custom_game_team;
							else
								properties.team = (char)requested_team;
						}
					}
					else
						properties.team = (char)player_index;
					properties.hopper_index = REQUESTED(session, player_index)->hopper_index;
					properties.hopper_rating = REQUESTED(session, player_index)->hopper_rating;
					properties.hopper_level = REQUESTED(session, player_index)->hopper_level;
					properties.adjusted_level = REQUESTED(session, player_index)->adjusted_level;
				}
				else
				{
					// In a match, preserve the team, playlist and ratings set by matchmaking_assign_teams.
					properties.team = ASSIGNED(session, player_index)->team;
					properties.hopper_index = ASSIGNED(session, player_index)->hopper_index;
					properties.hopper_rating = ASSIGNED(session, player_index)->hopper_rating;
					properties.hopper_level = ASSIGNED(session, player_index)->hopper_level;
					properties.adjusted_level = ASSIGNED(session, player_index)->adjusted_level;
				}

				// Both kinds of session accept the player's displayed levels and personal settings.
				properties.displayed_level = REQUESTED(session, player_index)->displayed_level;
				properties.highest_level = REQUESTED(session, player_index)->highest_level;
				properties.handicap = REQUESTED(session, player_index)->handicap;
				properties.has_reached_betrayal_limit = REQUESTED(session, player_index)->has_reached_betrayal_limit;
				properties.access_level = REQUESTED(session, player_index)->access_level;
				if (memcmp(ASSIGNED(session, player_index), &properties, sizeof(properties)) != 0)
					network_session_host_set_player_properties(session, player_index, (const byte *)&properties);
			}
		}

		// Save the version after the host has applied the changes.
		g_network_session_interface_globals.membership_version[session_index] = session->membership_version;
		memcpy(g_network_session_interface_globals.cached_game_variants[session_index], variant,
			sizeof(g_network_session_interface_globals.cached_game_variants[session_index]));
	}
	else
	{
		memset(g_network_session_interface_globals.cached_game_variants[session_index], 0,
			sizeof(g_network_session_interface_globals.cached_game_variants[session_index]));
	}
}

/* Brings one session up to date with this machine while the session is live and the machine has not begun to leave.
   It reports this machine's properties and requests changes for the four local users. If this machine is the host,
   it also checks every player's settings when the roster or rules change, unless a host change is underway.
   After a session reset it first clears the old request times and refusals, even if the session is not live. */
// @retail 0x65770
void network_session_interface_update_session(c_network_game_session *session)
{
	long session_index = session->owner_index;
	long reset_count = session->user_reset_count;
	// A reused session slot must not inherit old request timers or refusals.
	if (reset_count != g_network_session_interface_globals.session_reset_count[session_index])
	{
		network_session_interface_clear_session_slot(session_index);
		g_network_session_interface_globals.session_reset_count[session_index] = reset_count;
	}

	// The party leader supplies the language. Each machine reports its own name and map progress.
	if (session_state_is_live(session) && !network_session_has_begun_leaving(session))
	{
		s_session_member *member = &session->members[session->local_member_index];
		if (network_session_local_is_leader(session) && session->session_kind == _network_session_kind_party)
		{
			long language = language_get_current();
			if (language != network_session_get_language(session))
				network_session_parameters_set_language(session, language);
		}
		network_session_interface_update_local_properties(session, member);

		// Compare each local user with the slot the host has for that user.
		for (long user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
		{
			long user_state = network_session_interface_get_user_state(session, user_index);
			long player_index = member->player_indices[user_index];
			// Keeping the unused player pointer matches the original's code.
			s_network_session_player *volatile player = 0;
			if (player_index != NONE)
				player = &session->players[player_index];
			switch (user_state)
			{
			case _local_user_to_be_added:
				network_session_interface_add_user(session, user_index);
				break;
			case _local_user_without_controller:
				network_session_interface_update_user(user_index, session);
				break;
			case _local_user_outdated:
				network_session_interface_update_user(user_index, session);
				break;
			case _local_user_not_wanted:
				network_session_interface_remove_user(session, user_index, player_index);
				break;
			case _local_user_waiting_for_session:
				break;
			case _local_user_add_failed:
				break;
			case _local_user_up_to_date:
				break;
			default:
				__assume(0);
			}
		}

		// Only the host can publish the assignments for the whole roster.
		if (session->is_session_host())
			network_session_interface_update_player_properties(session);
	}
}

// Refreshes map progress and local player levels and ratings once, then updates each open session.
// @retail 0x63d80
void network_session_interface_update(void)
{
	network_session_interface_update_map_status();
	for (long session_index = 0; session_index < k_network_session_count; session_index++)
	{
		c_network_game_session *session = g_network_session_interface_globals.session_list->sessions[session_index];
		if (session->state != _network_session_state_none)
			network_session_interface_update_session(session);
	}
}

// Refreshes a local user's controller index and voice flags and preserves the other settings.
// @retail 0x54fe0
void voice_update_local_properties(long controller_index)
{
	// Taking the controller's address keeps the original compiler's argument placement.
	long const *controller_reference = &controller_index;
	long user_index = ((s_player_slot_view *)g_player_slots)[controller_index].session_user_index;
	if (user_index != NONE && g_network_session_interface_globals.users[user_index].valid)
	{
		// Keep the copy in 64-bit words for the original compiler's stack layout.
		unsigned __int64 properties[sizeof(s_player_properties) / sizeof(unsigned __int64)];
		memcpy(properties, g_network_session_interface_globals.users[user_index].properties, sizeof(properties));
		dword voice_flags = voice_get_controller_voice_state(controller_index);
		g_network_session_interface_globals.users[user_index].controller_index = controller_index;
		memcpy(g_network_session_interface_globals.users[user_index].properties, properties, sizeof(properties));
		g_network_session_interface_globals.users[user_index].voice_flags = voice_flags;
	}
}

/* True for a ranked playlist. Ranked playlists exclude guests. */
#define HOPPER_IS_RANKED(hopper) \
	((hopper)->type == _matchmaking_hopper_type_teams_party_of_team || \
	(hopper)->type == _matchmaking_hopper_type_players_alone || \
	(hopper)->type == _matchmaking_hopper_type_teams_party_limits)

// Read fields from the bytes. Casting the whole s_player_properties changes the original compiler's code.
#define USER_PROPERTY(index, type, field) \
	(*(type *)&g_network_session_interface_globals.users[index].properties[offsetof(s_player_properties, field)])

// Updates the local user's highest and displayed levels and the level and rating for the party's playlist.
// A failed lookup stops the scan of ranked playlists with maps present and clears the highest level.
// Levels already read remain available for the displayed level. Its playlist is the hopper_index
// that network_session_interface_update_map_status saves.
// @retail 0x65530
void __stdcall network_session_interface_update_ratings(long user_index)
{
	// One failed lookup invalidates the highest level found so far.
	long highest_level = NONE;
	long levels[k_matchmaking_hopper_count];
	memset(levels, NONE, sizeof(levels));
	for (long playlist = 0; playlist < k_matchmaking_hopper_count; playlist++)
	{
		if (matchmaking_hopper_get_map_status(playlist) == _hopper_map_status_present)
		{
			s_matchmaking_hopper *hopper = matchmaking_hopper_at(playlist);
			if (hopper && HOPPER_IS_RANKED(hopper))
			{
				if (!matchmaking_statistics_get_value(playlist, user_index, _hopper_statistic_level, &levels[playlist]))
				{
					highest_level = NONE;
					break;
				}
				if (highest_level <= levels[playlist])
					highest_level = levels[playlist];
			}
		}
	}

	// Show the level for the playlist saved by network_session_interface_update_map_status, which uses the match's
	// playlist from matchmaking on.
	USER_PROPERTY(user_index, byte, highest_level) = (byte)highest_level;
	if (g_network_session_interface_globals.hopper_index >= 0 &&
		g_network_session_interface_globals.hopper_index < k_matchmaking_hopper_count)
		USER_PROPERTY(user_index, byte, displayed_level) =
			(byte)levels[g_network_session_interface_globals.hopper_index];
	else
		USER_PROPERTY(user_index, byte, displayed_level) = (byte)NONE;

	// Matchmaking needs both the rating and the level for the party's playlist.
	long hopper_index = network_session_interface_get_hopper_index();
	long rating, level;
	if (hopper_index != NONE &&
		matchmaking_statistics_get_value(hopper_index, user_index, _hopper_statistic_rating, &rating) &&
		matchmaking_statistics_get_value(hopper_index, user_index, _hopper_statistic_level, &level))
	{
		USER_PROPERTY(user_index, long, hopper_index) = hopper_index;
		USER_PROPERTY(user_index, long, hopper_rating) = rating;
		USER_PROPERTY(user_index, short, hopper_level) = (short)level;
	}
	else
	{
		USER_PROPERTY(user_index, long, hopper_index) = NONE;
		USER_PROPERTY(user_index, long, hopper_rating) = NONE;
		USER_PROPERTY(user_index, short, hopper_level) = NONE;
	}
	USER_PROPERTY(user_index, word, adjusted_level) = (word)NONE;

	// Skip guests and local IDs when updating the player cache.
	if (!(g_network_session_interface_globals.users[user_index].xuid.dwUserFlags & k_user_guest_number_mask) &&
		g_network_session_interface_globals.users[user_index].xuid.dwUserFlags != k_local_user_signature)
		player_configuration_cache_update_player(
			(const s_cached_player_identity *)&g_network_session_interface_globals.users[user_index].xuid,
			(const s_cached_player_source *)g_network_session_interface_globals.users[user_index].properties, true, false);
}

// These optimization settings match the original's code.
#pragma optimize("t", on)
#pragma inline_depth(0)

// Returns the first reason the playlist cannot take this party, or _hopper_party_eligible.
// A clan playlist has the type _matchmaking_hopper_type_teams_party_of_team. It also needs a common clan ID
// and a host whose player limit covers a full game.
// @retail 0x66050
long network_session_check_hopper_eligibility(c_network_game_session *session, long selected_hopper_index)
{
	long result;
	// Keep the local copy for the original compiler's argument placement.
	long hopper_index = selected_hopper_index;
	bool different_clans;
	bool same_clan;
	bool missing_clan;
	long host_index_or_capacity = session->host_member_index;
	// Gather the clan flags for the clan check further down. It reports a missing clan before different clans.
	missing_clan = false;
	s_network_session_membership *membership = (s_network_session_membership *)&session->membership_version;
	same_clan = session_players_share_clan(membership, 0, &missing_clan, &different_clans);
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	result = _hopper_party_eligible;
	if (!hopper)
	{
		result = _hopper_refusal_invalid_hopper;
		goto return_eligibility;
	}
	{
		// Ranked playlists exclude guests even if the account holder can play.
		if (HOPPER_IS_RANKED(hopper))
		{
			for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
			{
				if ((membership->player_mask & (1 << player_index)) &&
					(membership->players[player_index].user_flags & k_user_guest_number_mask))
				{
					result = _hopper_refusal_guest;
					goto return_eligibility;
				}
			}
		}

		// Every playlist rejects players with only a local ID.
		dword player_mask = membership->player_mask;
		for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if ((player_mask & (1 << player_index)) &&
				membership->players[player_index].user_flags == k_local_user_signature)
			{
				result = _hopper_refusal_player_without_account;
				goto return_eligibility;
			}
		}

		// Every machine needs the maps of the playlist.
		for (long member_index = 0; member_index < membership->member_count; member_index++)
		{
			const s_session_member *member = &membership->members[member_index];
			if (member->properties.hopper_map_status[hopper_index] != _hopper_map_status_present)
			{
				long map_status = member->properties.hopper_map_status[hopper_index];
				if (map_status == _hopper_map_status_unknown)
					result = _hopper_refusal_maps_unchecked;
				else
				{
					long refusal = map_status == _hopper_map_status_invalid_hopper ?
						_hopper_refusal_invalid_hopper : _hopper_refusal_maps_missing;
					result = refusal;
					goto return_eligibility;
				}
				goto return_eligibility;
			}
		}

		// Check the access levels before applying the clan requirement.
		for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if ((player_mask & (1 << player_index)) &&
				(signed char)ASSIGNED(membership, player_index)->access_level < hopper->required_level)
			{
				result = _hopper_refusal_access_level;
				goto return_eligibility;
			}
		}
		const long &hopper_type = hopper->type;
		if (hopper_type == _matchmaking_hopper_type_teams_party_of_team && !same_clan)
		{
			long refusal = missing_clan ? _hopper_refusal_player_without_clan : _hopper_refusal_different_clans;
			result = refusal;
			goto return_eligibility;
		}

		// Some team playlists set a separate minimum for a party.
		long minimum_party_size;
		if (hopper_type > _matchmaking_hopper_type_teams)
		{
			if (hopper_type != _matchmaking_hopper_type_teams_party_limits)
				minimum_party_size = hopper->teams.minimum_size;
			else
				minimum_party_size = hopper->teams.minimum_party_size;
		}
		else
			minimum_party_size = 1;
		long party_size = membership->player_count;
		if (party_size < minimum_party_size)
		{
			result = _hopper_refusal_too_few_players;
			goto return_eligibility;
		}
		if (party_size > matchmaking_hopper_maximum_party_size(hopper))
		{
			result = _hopper_refusal_too_many_players;
			goto return_eligibility;
		}

		// A clan match needs a host for the full roster. The call replaces the current host index with the
		// chosen host's player limit.
		if (hopper_type == _matchmaking_hopper_type_teams_party_of_team)
		{
			network_session_estimate_hosting_capacity(host_index_or_capacity, membership,
				0, 0, 0, &host_index_or_capacity);
			long match_capacity;
			switch (hopper->type)
			{
			case _matchmaking_hopper_type_players:
				match_capacity = hopper->players.maximum_count;
				break;
			case _matchmaking_hopper_type_players_alone:
				match_capacity = hopper->players.maximum_count;
				break;
			case _matchmaking_hopper_type_teams:
				match_capacity = hopper->teams.count * hopper->teams.maximum_size;
				break;
			case _matchmaking_hopper_type_teams_party_limits:
				match_capacity = hopper->teams.count * hopper->teams.maximum_size;
				break;
			case _matchmaking_hopper_type_teams_party_of_team:
				match_capacity = hopper->teams.count * hopper->teams.maximum_size;
				break;
			default:
				__assume(0);
			}
			if (host_index_or_capacity < match_capacity)
				result = _hopper_refusal_no_host_for_match;
		}
	}
return_eligibility:
	return result;
}
#pragma inline_depth(8)
#pragma optimize("", on)

// Returns _hopper_party_eligible if this party can enter the playlist, or the first reason it cannot.
// Without an open party that reason is _hopper_refusal_no_party.
// @retail 0x63e90
long __stdcall network_session_interface_check_hopper(long hopper_index)
{
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state != _network_session_state_none)
			return network_session_check_hopper_eligibility(session, hopper_index);
	}
	return _hopper_refusal_no_party;
}

// @flags /O2 /Ob1 /Gr
/* The session interface keeps up to four local users in sync with the players on each session's roster.
   The lobby uses the party session for its settings and checks the active session for map progress. */

#include "transport_and_player_cache.h"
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
#include "game_engine_scoreboard.h"
#include "network_session_host_and_peers.h"
#include "network_session_leave_query.h"
#include "render_device.h"
#include "network_session_leader_query.h"
#include "online_mutelist.h"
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

// The best host candidate's upload rate sets the player limit. Without a party the limit is zero.
// @retail 0x63ec0
long network_session_interface_player_limit(void)
{
	long result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state)
			network_session_choose_best_host(session->host_member_index,
				(const s_member_quality_collection *)((byte *)session + offsetof(c_network_game_session,
				membership_version)), 0, 0, 0, &result);
	}
	return result;
}

s_session_interface_globals g_network_session_interface_globals;

static inline c_network_game_session *network_session_get_live(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long state = session->state;
		if (state && SESSION_STATE_IS_LIVE(state))
			result = session;
	}
	return result;
}

/* Guests share an account ID. Comparing guest numbers distinguishes players on the same account. */
// @retail 0x63d00
inline bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number)
{
	bool result = false;

	if (a && b)
	{
		if (compare_guest_number)
			result = XOnlineAreUsersIdentical(a, b);
		else
			result = a->qwUserID == b->qwUserID;
	}
	return result;
}

// @retail 0x63d50
bool network_session_interface_initialize(void *session_manager)
{
	memset(&g_network_session_interface_globals, 0, sizeof(g_network_session_interface_globals));
	g_network_session_interface_globals.session_manager = session_manager;
	g_network_session_interface_globals.initialized = true;
	g_network_session_interface_globals.matchmaking_list_index = NONE;
	return true;
}

// The index selects a session. A reset clears its request timers and failed additions for all four users.
// @retail 0x63dc0
void network_session_interface_clear_session_slot(long index)
{
	g_network_session_interface_globals.last_properties_update_time[index] = 0;
	for (short i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		g_network_session_interface_globals.users[i].add_request_times[index] = 0;
		g_network_session_interface_globals.users[i].update_request_times[index] = 0;
		g_network_session_interface_globals.users[i].remove_request_times[index] = 0;
		g_network_session_interface_globals.users[i].add_request_failed[index] = 0;
	}
}

static inline bool network_session_get_current_if_valid(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (current->state)
		{
			*session = current;
			result = true;
		}
	}
	return result;
}

// The party leader can change lobby settings even when another machine hosts the session.
// @retail 0x63f00
bool network_session_interface_local_is_lobby_leader(void)
{
	bool result = false;
	c_network_game_session *session;
	if (network_session_get_current_if_valid(&session) && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session) && session->session_mode == _network_session_mode_lobby)
			result = true;
	}
	return result;
}

// @retail 0x64160
long network_session_interface_get_lobby_mode(void)
{
	long result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->lobby_mode;
	return result;
}

struct s_game_variant;
struct s_session_game_variant;

static inline bool session_interface_stop_countdown(c_network_game_session *session)
{
	return network_session_start_countdown(session, false, 0, _countdown_delay_none, 0);
}

// The lobby leader selects the rules and the corresponding simulation mode before stopping the countdown.
// @retail 0x64060
bool __stdcall network_session_interface_set_variant(s_game_variant *variant)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = 0;
		network_session_get_current_if_valid(&session);
		long simulation_kind;
		if (session->network_type == _network_session_type_offline)
			simulation_kind = _session_simulation_local;
		else if (!variant)
			simulation_kind = _session_simulation_synchronous;
		else
			simulation_kind = game_variant_get_session_kind((const s_game_variant_type_view *)variant);
		result = network_session_parameters_set_game_variant(session, (const s_session_game_variant *)variant) &&
			network_session_parameters_set_simulation_kind(session, simulation_kind) &&
			session_interface_stop_countdown(session);
	}
	return result;
}

inline long network_session_interface_get_hopper_index(void);

// The party's matchmaking list index selects the hopper. NONE means there is no selection.
// @retail 0x641f0
long network_session_interface_get_hopper_index(void)
{
	long result = NONE;
	c_network_game_session *session = network_session_get_live();
	if (session)
		result = session->get_hopper_index();
	return result;
}

// Returns an e_network_session_privacy. Without a live party it is public.
// @retail 0x64260
long network_session_interface_get_privacy(void)
{
	long result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

// @retail 0x642d0
byte *network_session_interface_get_leader_editing_flags(void)
{
	byte *result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->leader_is_editing;
	return result;
}

// @retail 0x645d0
void network_session_interface_set_local_name(const wchar_t *machine_name, const wchar_t *session_name)
{
	wcsncpy(g_network_session_interface_globals.machine_name, machine_name, k_member_name_length - 1);
	g_network_session_interface_globals.machine_name[k_member_name_length - 1] = 0;
	wcsncpy(g_network_session_interface_globals.session_name, session_name, k_member_description_length - 1);
	g_network_session_interface_globals.session_name[k_member_description_length - 1] = 0;
}

// @retail 0x64690
void network_session_interface_clear_user(long index)
{
	memset(&g_network_session_interface_globals.users[index], 0, sizeof(s_session_interface_user));
}

struct s_local_user_identifier;
inline void machine_identifier_build(s_local_user_identifier *identifier, long index);

// The caller needs a free slot. Without an online ID, the machine address and slot index form a local ID.
// @retail 0x64610
long __stdcall network_session_interface_allocate_user(dword *xuid)
{
	long index = NONE;
	XUID generated;
	// The extra reference to the ID matches the original's code.
	dword *const *xuid_reference = &xuid;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_MACHINE; i++)
	{
		if (!g_network_session_interface_globals.users[i].valid)
		{
			index = i;
			break;
		}
	}
	if (!xuid)
	{
		machine_identifier_build((s_local_user_identifier *)&generated, index);
		xuid = (dword *)&generated;
	}
	s_session_interface_user *user = &g_network_session_interface_globals.users[index];
	memset(user, 0, sizeof(*user));
	g_network_session_interface_globals.users[index].valid = true;
	g_network_session_interface_globals.users[index].xuid = *(XUID *)xuid;
	return index;
}

inline bool network_session_get_membership(c_network_game_session *session, long *membership_version, long *local_member_index, long *host_member_index, long *leader_member_index, long *member_count, s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players);

/* How far a session is with the player for a local user. */
enum e_local_user_state
{
	_local_user_not_wanted,          /* absent, or known only on this machine while online */
	_local_user_waiting_for_session,
	_local_user_to_be_added,
	_local_user_refused,
	_local_user_without_controller,  /* the session has the player but no settings yet */
	_local_user_outdated,            /* the session has other settings than the user */
	_local_user_up_to_date
};

/* Compares a local user with the player that the session has for that user. */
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
		if (network_session_get_membership(session, NULL, &local_member_index, NULL, NULL, NULL, &members, NULL, NULL, &players))
		{
			long player_index = members[local_member_index].player_indices[user_index];
			if (player_index != NONE)
			{
				s_network_session_player *player = &players[player_index];
				if (player->controller_index != NONE)
				{
					if (player->controller_index == g_network_session_interface_globals.users[user_index].controller_index &&
						memcmp(player->requested_properties, g_network_session_interface_globals.users[user_index].properties,
							sizeof(player->requested_properties)) == 0 &&
						player->voice_flags == g_network_session_interface_globals.users[user_index].voice_flags)
						return _local_user_up_to_date;
					return _local_user_outdated;
				}
				return _local_user_without_controller;
			}
			return g_network_session_interface_globals.users[user_index].add_request_failed[session->owner_index] ?
				_local_user_refused : _local_user_to_be_added;
		}
		return _local_user_waiting_for_session;
	}
	return _local_user_not_wanted;
}

// @retail 0x647a0
bool network_session_interface_get_user_xuid(long index, XUID *xuid)
{
	bool result = false;
	if (g_network_session_interface_globals.users[index].valid)
	{
		*xuid = g_network_session_interface_globals.users[index].xuid;
		result = true;
	}
	return result;
}

// For a valid slot the caller can request any combination of controller index, settings and voice flags.
// @retail 0x647d0
inline bool network_session_interface_get_user_properties(long index, long *controller_index, byte *properties, long *voice_flags)
{
	bool result = false;
	if (g_network_session_interface_globals.users[index].valid)
	{
		if (controller_index)
			*controller_index = g_network_session_interface_globals.users[index].controller_index;
		if (properties)
			memcpy(properties, g_network_session_interface_globals.users[index].properties, sizeof(g_network_session_interface_globals.users[index].properties));
		if (voice_flags)
			*voice_flags = g_network_session_interface_globals.users[index].voice_flags;
		result = true;
	}
	return result;
}

// @retail 0x64820
void network_session_interface_set_user_xuid(long index, const XUID *xuid)
{
	g_network_session_interface_globals.users[index].xuid = *xuid;
}

// @retail 0x64840
void network_session_interface_set_user_properties(long index, long controller_index, const byte *properties, long voice_flags)
{
	g_network_session_interface_globals.users[index].controller_index = controller_index;
	memcpy(g_network_session_interface_globals.users[index].properties, properties, sizeof(g_network_session_interface_globals.users[index].properties));
	g_network_session_interface_globals.users[index].voice_flags = voice_flags;
}

// The connection probe and the current bandwidth estimates form one snapshot for the lobby.
// @retail 0x64870
void network_session_interface_set_connection_probe(const byte *data, long nat_type)
{
	g_network_session_interface_globals.has_qos_result = true;
	memcpy(g_network_session_interface_globals.connection_probe, data, sizeof(g_network_session_interface_globals.connection_probe));
	g_network_session_interface_globals.address_translation_mode = nat_type;
	g_network_session_interface_globals.estimated_bandwidth = g_transport_and_bandwidth_globals.estimated_bandwidth;
	g_network_session_interface_globals.maximum_machine_count = g_transport_and_bandwidth_globals.player_limit;
}

// @retail 0x648b0
bool network_session_interface_get_connection_probe(byte *data, long *nat_type, long *estimated_bandwidth,
	long *maximum_machine_count)
{
	bool result = false;
	if (g_network_session_interface_globals.has_qos_result)
	{
		memcpy(data, g_network_session_interface_globals.connection_probe, sizeof(g_network_session_interface_globals.connection_probe));
		*nat_type = g_network_session_interface_globals.address_translation_mode;
		*estimated_bandwidth = g_network_session_interface_globals.estimated_bandwidth;
		*maximum_machine_count = g_network_session_interface_globals.maximum_machine_count;
		result = true;
	}
	return result;
}

/* From pre-game through matchmaking this selects the party. From start-match through post-match
   it selects the match. The map updater switches to the match earlier, during matchmaking. */
static inline bool network_session_get(c_network_game_session **session)
{
	return network_session_manager_get_active((s_network_session_state_view **)session);
}

// A valid map supplies its campaign ID, map ID and scenario path together.
// @retail 0x64970
bool network_session_interface_get_map_selection(long *campaign_id, long *map_id, byte **scenario_path)
{
	bool result = false;
	c_network_game_session *session = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
		result = session->get_map_selection(campaign_id, map_id, scenario_path);
	return result;
}

static inline byte *session_get_live_rules(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->multiplayer_rules;
	return result;
}

// The active session supplies the multiplayer rules only while live.
// The repeated state checks here and in the difficulty lookup match the original's code.
// @retail 0x649c0
byte *network_session_interface_get_game_variant(void)
{
	byte *result = 0;
	c_network_game_session *session = 0;
	bool found = network_session_get(&session);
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

static inline short session_get_campaign_difficulty(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// The active session supplies the campaign difficulty. NONE means no difficulty is available.
// @retail 0x64a10
short network_session_interface_get_campaign_difficulty(void)
{
	c_network_game_session *session = 0;
	short result = NONE;
	bool found = network_session_get(&session);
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

// The lobby counts down in seconds. NONE means the countdown is inactive.
// @retail 0x64a60
long network_session_interface_get_countdown_seconds(void)
{
	long result = NONE;
	c_network_game_session *session = network_session_get_live();
	if (session)
	{
		result = NONE;
		if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active)
			result = session->countdown_time;
	}
	return result;
}

// Returns an e_countdown_delay: what holds the countdown up.
// @retail 0x64ab0
long network_session_interface_get_countdown_mode(void)
{
	long result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session)
	{
		result = 0;
		if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active)
			result = session->countdown_mode;
	}
	return result;
}

static inline byte *session_get_delaying_player_id(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active &&
		session->countdown_mode == _countdown_delay_by_player)
		result = session->delaying_player_id;
	return result;
}

// A delay stores a player ID. The lobby needs the matching slot in the current roster.
// @retail 0x64b00
long network_session_interface_find_delaying_player(void)
{
	long result = NONE;
	c_network_game_session *session = network_session_get_live();
	if (session)
	{
		byte *key = session_get_delaying_player_id(session);
		if (key)
		{
			for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				if ((session->player_mask & (1 << i)) && !memcmp(&session->players[i], key, sizeof(session->delaying_player_id)))
				{
					result = i;
					break;
				}
			}
		}
	}
	return result;
}

// Any nonzero session state suffices here if the session has a key. Both outputs are optional.
bool session_get_id(c_network_game_session *session, s_session_id *id, byte *key)
{
	bool result = false;
	if (session->state && session->has_session_key)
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

// A live session must have a key even if the caller asks only for the session ID.
// Both outputs are optional.
// @retail 0x64bc0
bool network_session_interface_get_id(s_session_id *id, byte *key)
{
	bool result = false;
	c_network_game_session *session = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		result = false;
		if (session->state && session->has_session_key)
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
	c_network_game_session *session = network_session_get_live();
	if (session)
		result = session->network_type;
	return result;
}

static inline s_network_session_player *session_get_player(c_network_game_session *session, dword index)
{
	s_network_session_player *result = 0;
	if (session->player_mask & (1 << index))
		result = &session->players[index];
	return result;
}

// The guest number must match as well as the account ID.
// @retail 0x64c70
bool network_session_interface_has_user(const XUID *xuid)
{
	// The union and shared return match the original's code.
	union { byte match_byte; bool has_match; } found;
	found.match_byte = 0;
	c_network_game_session *session = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		for (dword i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			s_network_session_player *player = session_get_player(session, i);
			if (player && xuid && player->user_id == xuid->qwUserID && XOnlineUserGuestNumber(player->user_flags) == XOnlineUserGuestNumber(xuid->dwUserFlags))
			{
				found.match_byte = 1;
				goto done;
			}
		}
	}
done:
	return found.has_match;
}

static inline s_session_id *session_get_listing_id(c_network_game_session *session)
{
	s_session_id *result = 0;
	if (session->has_listing_id)
		result = &session->listing_id;
	return result;
}

// @retail 0x64cf0
s_session_id *network_session_interface_get_listing_id(void)
{
	s_session_id *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		long state = ((c_network_game_session *)g_session_lifecycle_state.party_session)->state;
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (state && SESSION_STATE_IS_LIVE(state) && session->has_listing_id)
			result = &session->listing_id;
	}
	return result;
}

// Team score takes precedence over individual score. A tie reverses the comparison for the player index.
// @retail 0x64d30
bool __stdcall sort_key_less_than(const s_sort_key *left, const s_sort_key *right, void *context)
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

// The lobby uses this machine's map status to distinguish a local failure from one on another machine.
// @retail 0x65280
long network_session_interface_get_map_load_status(long *percent)
{
	if (percent)
		*percent = g_network_session_interface_globals.map_load_percent;
	return g_network_session_interface_globals.map_load_status;
}

// Sums up how far the members are with the map (e_map_load_status). One failed copy is enough for failure, with
// no progress. While copies run, the slowest machine sets the percentage. A machine without a status changes
// nothing, so a live session with only those counts as in the game, at 100 percent.
// @retail 0x652a0
long network_session_interface_get_members_status(long *progress)
{
	c_network_game_session *session = 0;
	long status = 0;
	long lowest = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		long member_count = session->member_count;
		status = _map_load_status_in_game;
		lowest = 100;
		long i = 0;
		if (member_count > 0)
		{
			long *map_fields = &session->members[0].properties.map_load_status;
			do
			{
				long member_status = map_fields[0];
				if (member_status == _map_load_status_failed)
				{
					status = _map_load_status_failed;
					lowest = 0;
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
						if (lowest > map_fields[1])
							lowest = map_fields[1];
					}
				}
				i++;
				map_fields = (long *)((byte *)map_fields + sizeof(s_session_member));
			} while (i < member_count);
		}
	}
	if (progress)
		*progress = lowest;
	return status;
}

static inline long session_get_privacy(c_network_game_session *session)
{
	long result = 0;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

static inline long session_get_maximum_player_count(c_network_game_session *session)
{
	long result = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->max_player_count;
	return result;
}

/* The same as session_get_campaign_difficulty, which the original expands here again. */
static __forceinline short session_get_selected_difficulty(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// Adding a player requires a public party with room for another player. A campaign difficulty
// selection or any stage from matchmaking through post-match blocks additions.
// @retail 0x63e00
bool network_session_interface_can_add_player(void)
{
	bool result = false;
	c_network_game_session *session;
	if (network_session_get_current_if_valid(&session) && session_state_is_live(session))
		result = session_get_privacy(session) == _network_session_privacy_public &&
			session->player_count < session_get_maximum_player_count(session) &&
			g_session_lifecycle_state.state != _session_manager_state_matchmaking &&
			g_session_lifecycle_state.state != _session_manager_state_start_match &&
			g_session_lifecycle_state.state != _session_manager_state_in_match &&
			g_session_lifecycle_state.state != _session_manager_state_post_match &&
			session_get_selected_difficulty(session) == NONE;
	return result;
}

// The caller can omit any output. The member and player arrays belong to the live session.
// @retail 0x656e0
bool network_session_get_membership(c_network_game_session *session, long *membership_version, long *local_member_index, long *host_member_index, long *leader_member_index, long *member_count, s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players)
{
	bool result = false;
	if (network_session_is_established(session))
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

/* The party leader uses network_session_delegate_leader to pass leadership to the player's machine.
   The player stays in the session and the host stays the same. */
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
	if (network_session_get_current_if_valid(&session) &&
		network_session_get_membership(session, NULL, &local_member_index, NULL, &leader_member_index, NULL, &members, NULL, &player_mask, &players) &&
		local_member_index == leader_member_index && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != local_member_index &&
			network_session_delegate_leader(session, (const s_session_member_identity *)members[player.member_index].words))
			result = true;
	}
	return result;
}

/* The party leader calls network_session_boot_machine to remove all players on the selected
   remote machine. The leader cannot target a player on the local machine. */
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
	if (network_session_get_current_if_valid(&session) &&
		network_session_get_membership(session, NULL, &local_member_index, NULL, &leader_member_index, NULL, &members, NULL, &player_mask, &players) &&
		local_member_index == leader_member_index && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != local_member_index &&
			network_session_boot_machine(session, (const s_session_member_identity *)members[player.member_index].words))
			result = true;
	}
	return result;
}

static inline c_network_game_session *network_session_get_current(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state)
			result = session;
	}
	return result;
}

static inline bool session_is_established(c_network_game_session *session)
{
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		return true;
	}
	return false;
}

static inline bool session_is_leader(c_network_game_session *session)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		result = session->local_member_index == session->leader_index;
	}
	return result;
}

// Only the leader changes the campaign, map and scenario path. Other members of a live party
// report success without changing the selection.
// @retail 0x63f50
bool network_session_interface_set_map_selection(long campaign_id, long map_id, const char *scenario_path)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session))
			result = network_session_parameters_set_map_selection(session, campaign_id, map_id, scenario_path);
		else
			result = true;
	}
	return result;
}

// @retail 0x63fb0
bool network_session_interface_set_lobby_mode(long lobby_mode)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
		result = network_session_parameters_set_lobby_mode(network_session_get_current(), lobby_mode);
	return result;
}

// A successful map selection by the lobby leader cancels the countdown.
// @retail 0x63ff0
bool network_session_interface_set_map_selection_and_stop_countdown(long campaign_id, long map_id, const char *scenario_path)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_map_selection(session, campaign_id, map_id, scenario_path) &&
			network_session_start_countdown(session, false, 0, _countdown_delay_none, 0);
	}
	return result;
}

// Changing the campaign difficulty cancels the countdown. NONE clears the difficulty.
// @retail 0x64100
bool network_session_interface_set_campaign_difficulty(short difficulty)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_campaign_difficulty(session, difficulty) &&
			network_session_start_countdown(session, false, 0, _countdown_delay_none, 0);
	}
	return result;
}

// After the lobby leader requests a hopper, the interface refreshes statistics and local players
// even if the request fails.
// @retail 0x641a0
bool network_session_interface_set_hopper(long hopper_index)
{
	bool result = false;
	if (network_session_interface_local_is_lobby_leader())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_hopper_index(session, hopper_index);
		matchmaking_statistics_update();
		network_session_interface_update_session(session);
	}
	return result;
}

// @retail 0x64230
bool network_session_interface_set_privacy(long privacy)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
		result = network_session_parameters_set_privacy(session, privacy);
	return result;
}

// @retail 0x642a0
bool network_session_interface_set_leader_editing_flags(const byte *flags)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
		result = network_session_parameters_set_leader_editing_flags(session, flags);
	return result;
}

// The leader can request an early finish while the party is in a game.
// @retail 0x643a0
bool network_session_interface_request_end(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == _session_manager_state_in_game)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state && network_session_local_is_leader(session) && network_session_parameters_request_end(session))
			result = true;
	}
	return result;
}

// The leader can start or stop the timer. Other players can request a delay in seconds, and the host learns
// which user did. delay is an e_countdown_delay.
// @retail 0x64900
bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long delay)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
	{
		s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
		if (user->valid)
		{
			if (network_session_start_countdown(session, start, countdown, delay, (const long *)&user->xuid))
				result = true;
		}
	}
	return result;
}

static inline long session_interface_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
		time = g_network_time_fixed_value;
	else
		time = GetTickCount();
	return time;
}

/* Read as bytes first: any other form changes how the original adds up the address. */
#define REFUSED_PLAYERS(session) ((const s_session_refused_player *)(const byte *)(session)->refused_players)

// A peer can receive a refusal after sending an add request. Until the retry interval expires,
// the interface checks for a refusal instead of sending another request.
// @retail 0x65a60
void network_session_interface_add_user(c_network_game_session *session, long user_index)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	long last = user->add_request_times[owner];
	long elapsed = session_interface_time_get() - last;
	if (SESSION_STATE_IS_LIVE(session->state) &&
		(session->member_count > session->max_member_count || session->player_count + 1 > session->max_player_count))
	{
		user->add_request_failed[owner] = true;
	}
	else if (elapsed >= g_network_configuration.player_add_retry_time)
	{
		if (network_session_player_add(session, user_index, (const XUID *)&user->xuid, user->controller_index,
			user->properties, user->voice_flags))
			user->add_request_times[owner] = session_interface_time_get();
		else
			user->add_request_failed[owner] = true;
	}
	else
	{
		if (REFUSED_PLAYERS(session)[user_index].is_refused &&
			!memcmp(&user->xuid, &REFUSED_PLAYERS(session)[user_index].user_id, sizeof(XUID)))
			user->add_request_failed[owner] = true;
	}
}

// The roster index tells whether a player exists. The removal request uses the local user index.
// @retail 0x65b80
void network_session_interface_remove_user(c_network_game_session *session, long user_index, long player_index)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	if (player_index != NONE)
	{
		long last = user->remove_request_times[owner];
		if (session_interface_time_get() - last >= g_network_configuration.player_remove_retry_time &&
			network_session_player_remove(session, user_index))
			user->remove_request_times[owner] = session_interface_time_get();
	}
}

// @retail 0x65c10
void network_session_interface_update_user(long user_index, c_network_game_session *session)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	long last = user->update_request_times[owner];
	if (session_interface_time_get() - last >= g_network_configuration.player_properties_update_time &&
		network_session_player_set_properties(session, user->properties, user_index, user->controller_index, user->voice_flags))
		user->update_request_times[owner] = session_interface_time_get();
}

/* The mask includes this machine and peers with probe results. Round-trip times are in milliseconds. */
struct s_session_member_latency
{
	dword member_mask;
	long minimum;
	long average;
	long maximum;
};

static inline s_network_observer *network_session_observer_get(void)
{
	s_network_observer *result = 0;
	if (g_session_lifecycle_state.initialized)
		result = (s_network_observer *)g_session_lifecycle_state.channel_monitor;
	return result;
}

static inline s_network_session_member_state *session_member_state_get(c_network_game_session *session, long member_index)
{
	s_network_session_member_state *result = 0;
	if (member_index >= 0 && member_index < session->member_count && session->member_states[member_index].has_channel)
		result = &session->member_states[member_index];
	return result;
}

static inline long session_member_channel_get(c_network_game_session *session, long member_index)
{
	long result = NONE;
	if (member_index >= 0 && member_index < session->member_count && session->member_states[member_index].has_channel)
		result = session->member_states[member_index].channel_index;
	return result;
}

static inline bool observer_channel_get_qos(s_network_observer *observer, long channel_index, s_qos_result *qos)
{
	bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state == _network_observer_channel_state_established &&
		(channel->flags & _network_observer_channel_probe_valid_flag))
	{
		*qos = channel->probe_metrics;
		result = true;
	}
	return result;
}

static inline bool session_member_get_qos(s_network_observer *observer, c_network_game_session *session, long member_index, s_qos_result *qos)
{
	bool result = false;
	long channel_index = session_member_channel_get(session, member_index);
	if (channel_index != NONE)
		result = observer_channel_get_qos(observer, channel_index, qos);
	return result;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* The round-trip times between which a machine's median counts as it is, in milliseconds. */
enum
{
	k_member_latency_minimum = 50
};

// Each remote machine with a probe result contributes its median round-trip time, within limits. The mask
// includes this machine but the trimmed mean excludes it.
// @retail 0x64480
void network_session_get_member_latency(c_network_game_session *session, s_session_member_latency *latency)
{
	s_network_observer *observer = 0;
	long count = 0;
	long maximum = 0x80000000;
	long minimum = 0x7fffffff;
	long times[MAXIMUM_PLAYERS_PER_SESSION];
	if (g_session_lifecycle_state.initialized)
		observer = (s_network_observer *)g_session_lifecycle_state.channel_monitor;
	long local = session->local_member_index;
	memset(latency, 0, sizeof(*latency));
	for (long i = 0; i < session->member_count; i++)
	{
		if (i != local)
		{
			s_qos_result qos;
			/* Reading the member count again matches the original's code. */
			_ReadWriteBarrier();
			if (!session_member_get_qos(observer, session, i, &qos))
				continue;
			long time = qos.rtt_median;
			if (time < k_member_latency_minimum)
				time = k_member_latency_minimum;
			else if (time > k_member_latency_maximum)
				time = k_member_latency_maximum;
			times[count++] = time;
			if (maximum <= time)
				maximum = time;
			if (minimum > time)
				minimum = time;
		}
		latency->member_mask |= 1 << i;
	}
	if (count > 0)
	{
		latency->minimum = minimum;
		latency->maximum = maximum;
		latency->average = samples_trimmed_mean(times, count);
	}
}

/* The session supplies the registration key. If it matches, look up the status by the
   game ID saved with the results. A different key gives _online_round_status_none. */
static inline long session_round_get_status(s_session_id key)
{
	long result = 0;
	if (*(__int64 *)&ONLINE_ROUND->round_key == *(__int64 *)&key)
		result = online_round_get_status(ONLINE_ROUND->results_round_id.low, ONLINE_ROUND->results_round_id.high);
	return result;
}

static inline long session_get_online_round_status(c_network_game_session *session)
{
	long result = 0;
	if (SESSION_STATE_IS_LIVE(session->state) && session->has_round_id)
	{
		s_session_id key;
		key.low = session->round_id_low;
		key.high = session->round_id_high;
		result = session_round_get_status(key);
	}
	return result;
}

/* After the update interval, the machine reports changes to its names, connection quality,
   map progress and online round status. Only a successful update restarts the timer. */
// @retail 0x658c0
static void network_session_interface_update_local_properties(c_network_game_session *session, s_session_member *member)
{
	long owner = session->owner_index;
	long last = g_network_session_interface_globals.last_properties_update_time[owner];
	if (session_interface_time_get() - last >= g_network_configuration.member_properties_update_time)
	{
		s_session_parameters properties;
		wcsncpy(properties.name, g_network_session_interface_globals.machine_name, k_member_name_length - 1);
		properties.name[k_member_name_length - 1] = 0;
		wcsncpy(properties.description, g_network_session_interface_globals.session_name, k_member_description_length - 1);
		properties.description[k_member_description_length - 1] = 0;
		properties.downstream_bandwidth = 0;
		properties.estimated_bandwidth = 0;
		properties.address_translation_mode = 0;
		network_session_get_member_latency(session, (s_session_member_latency *)properties.member_latency);
		if (g_network_session_interface_globals.has_qos_result)
		{
			properties.downstream_bandwidth = g_network_session_interface_globals.downstream_bandwidth;
			properties.address_translation_mode = g_network_session_interface_globals.address_translation_mode;
		}
		properties.estimated_bandwidth = g_transport_and_bandwidth_globals.estimated_bandwidth;
		properties.map_load_status = g_network_session_interface_globals.map_load_status;
		properties.map_load_percent = g_network_session_interface_globals.map_load_percent;
		for (long i = 0; i < k_matchmaking_hopper_count; i++)
			((long *)properties.hopper_map_status)[i] = matchmaking_hopper_get_map_status(i);
		properties.online_round_status = session_get_online_round_status(session);
		if (!member->properties_valid || memcmp(&member->properties, &properties, sizeof(properties)) != 0)
		{
			if (network_session_set_local_properties(session, &properties))
				g_network_session_interface_globals.last_properties_update_time[owner] = session_interface_time_get();
		}
	}
}

/* What a player asked for, and what the host has given that player. */
#define REQUESTED(session, index) ((const s_player_properties *)(session)->players[index].requested_properties)
#define ASSIGNED(session, index) ((const s_player_properties *)(session)->players[index].assigned_properties)

enum { k_highest_custom_game_team = 7 };

/* The host updates player settings when the roster or game rules change. It keeps assigned names
   and chooses unique names for players who request a name before they have one. */
// @retail 0x65cb0
void network_session_interface_update_player_properties(c_network_game_session *session)
{
	long state = session->state;
	if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
		state == _network_session_state_host_transition)
		return;

	long owner = session->owner_index;
	byte *parameters = session_get_live_rules(session);
	if (parameters)
	{
		if (!memcmp(g_network_session_interface_globals.cached_game_variants[owner], parameters,
			sizeof(g_network_session_interface_globals.cached_game_variants[owner])) &&
			g_network_session_interface_globals.membership_version[owner] == session->membership_version)
			return;

		// Keep pointers into the roster so each new assignment is visible to the next name lookup.
		const wchar_t *names[MAXIMUM_PLAYERS_PER_SESSION];
		long name_count = 0;
		long i;
		dword mask = session->player_mask;
		for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (mask & (1 << i))
				names[name_count++] = ASSIGNED(session, i)->name;
		}
		for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->player_mask & (1 << i))
			{
				s_player_properties properties;

				memset(&properties, 0, sizeof(properties));
				memset(properties.appearance, 0, sizeof(properties.appearance));
				memset(properties.clan_id, 0, sizeof(properties.clan_id));
				properties.team = 0;
				properties.displayed_level = (byte)NONE;
				properties.highest_level = (byte)NONE;
				properties.matchmaking_list_index = NONE;
				properties.hopper_rating = NONE;
				properties.adjusted_level = NONE;
				properties.hopper_level = NONE;
				properties.handicap = 0;

				if (wcslen(REQUESTED(session, i)->name) > 0 && wcslen(ASSIGNED(session, i)->name) == 0)
				{
					player_name_choose_unique(properties.name, k_session_player_name_length, REQUESTED(session,
						i)->name, name_count, names);
				}
				else
				{
					wcsncpy(properties.name, ASSIGNED(session, i)->name, k_session_player_name_length - 1);
					properties.name[k_session_player_name_length - 1] = 0;
				}
				memcpy(properties.appearance, REQUESTED(session, i)->appearance, sizeof(properties.appearance));
				memcpy(properties.clan_id, REQUESTED(session, i)->clan_id, sizeof(properties.clan_id));
				memcpy(properties.group_title, REQUESTED(session, i)->group_title, sizeof(properties.group_title));
				if (session->session_kind == _network_session_kind_party)
				{
					// In a game with teams the player gets the team asked for, within the limits. Otherwise each
					// player is a team. A request for NONE always keeps that value.
					char team = REQUESTED(session, i)->team;
					if (team == NONE)
						properties.team = team;
					else if (parameters[k_game_variant_rule_flags_offset] & 1)
					{
						if (team < 0)
							properties.team = 0;
						else
						{
							long team_value = team;
							if (team_value > k_highest_custom_game_team)
								properties.team = k_highest_custom_game_team;
							else
								properties.team = (char)team_value;
						}
					}
					else
						properties.team = (char)i;
					properties.matchmaking_list_index = REQUESTED(session, i)->matchmaking_list_index;
					properties.hopper_rating = REQUESTED(session, i)->hopper_rating;
					properties.hopper_level = REQUESTED(session, i)->hopper_level;
					properties.adjusted_level = REQUESTED(session, i)->adjusted_level;
				}
				else
				{
					// In a match, preserve the team, playlist and ratings set by matchmaking_assign_teams.
					properties.team = ASSIGNED(session, i)->team;
					properties.matchmaking_list_index = ASSIGNED(session, i)->matchmaking_list_index;
					properties.hopper_rating = ASSIGNED(session, i)->hopper_rating;
					properties.hopper_level = ASSIGNED(session, i)->hopper_level;
					properties.adjusted_level = ASSIGNED(session, i)->adjusted_level;
				}
				properties.displayed_level = REQUESTED(session, i)->displayed_level;
				properties.highest_level = REQUESTED(session, i)->highest_level;
				properties.handicap = REQUESTED(session, i)->handicap;
				properties.has_reached_betrayal_limit = REQUESTED(session, i)->has_reached_betrayal_limit;
				properties.access_level = REQUESTED(session, i)->access_level;
				if (memcmp(ASSIGNED(session, i), &properties, sizeof(properties)) != 0)
					network_session_host_set_player_properties(session, i, (const byte *)&properties);
			}
		}
		g_network_session_interface_globals.membership_version[owner] = session->membership_version;
		memcpy(g_network_session_interface_globals.cached_game_variants[owner], parameters,
			sizeof(g_network_session_interface_globals.cached_game_variants[owner]));
	}
	else
	{
		memset(g_network_session_interface_globals.cached_game_variants[owner], 0, sizeof(g_network_session_interface_globals.cached_game_variants[owner]));
	}
}

/* The interface updates the local machine's properties and checks all four slots in each live session.
   The host then assigns player settings. Updates stop as soon as the machine starts leaving. */
// @retail 0x65770
void network_session_interface_update_session(c_network_game_session *session)
{
	long owner = session->owner_index;
	long reset_count = session->user_reset_count;
	if (reset_count != g_network_session_interface_globals.session_reset_count[owner])
	{
		network_session_interface_clear_session_slot(owner);
		g_network_session_interface_globals.session_reset_count[owner] = reset_count;
	}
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
			case _local_user_refused:
				break;
			case _local_user_up_to_date:
				break;
			default:
				__assume(0);
			}
		}
		if (session->is_session_host())
			network_session_interface_update_player_properties(session);
	}
}

// @retail 0x63d80
void network_session_interface_update(void)
{
	network_session_interface_update_map_status();
	for (long i = 0; i < k_network_session_count; i++)
	{
		c_network_game_session *session = ((c_network_game_session **)g_network_session_interface_globals.session_manager)[i];
		if (session->state)
			network_session_interface_update_session(session);
	}
}

// A voice update preserves the user's other settings while refreshing the controller and voice flags.
// @retail 0x54fe0
void voice_update_local_properties(long controller_index)
{
	long const *controller_reference = &controller_index;
	long user_index = *(long *)g_player_slots[controller_index].session_user_index;
	if (user_index != NONE && g_network_session_interface_globals.users[user_index].valid)
	{
		unsigned __int64 properties[0x12];
		memcpy(properties, g_network_session_interface_globals.users[user_index].properties, sizeof(properties));
		dword flags = voice_get_controller_voice_state(controller_index);
		g_network_session_interface_globals.users[user_index].controller_index = controller_index;
		memcpy(g_network_session_interface_globals.users[user_index].properties, properties, sizeof(properties));
		g_network_session_interface_globals.users[user_index].voice_flags = flags;
	}
}

/* The kinds of playlist whose results count for a level. They admit no guests. */
#define HOPPER_IS_RANKED(hopper) \
	((hopper)->type == _matchmaking_hopper_type_teams_party_of_team || \
	(hopper)->type == _matchmaking_hopper_type_players_alone || \
	(hopper)->type == _matchmaking_hopper_type_teams_party_limits)

/* A field of a user's s_player_properties. Read from the bytes: a cast of the whole record makes other code. */
#define USER_PROPERTY(index, type, field) \
	(*(type *)&g_network_session_interface_globals.users[index].properties[offsetof(s_player_properties, field)])

// A failed level lookup stops the scan of ranked playlists with maps present and clears the highest level.
// Levels already read remain available for display. The map updater selects the playlist to display.
// Matchmaking takes its level and rating separately from the party's playlist.
// @retail 0x65530
void __stdcall network_session_interface_update_ratings(long user_index)
{
	long maximum = NONE;
	long levels[k_matchmaking_hopper_count];
	memset(levels, NONE, sizeof(levels));
	for (long i = 0; i < k_matchmaking_hopper_count; i++)
	{
		if (matchmaking_hopper_get_map_status(i) == _hopper_map_status_present)
		{
			s_matchmaking_hopper *hopper = matchmaking_hopper_at(i);
			if (hopper && HOPPER_IS_RANKED(hopper))
			{
				if (!matchmaking_statistics_get_value(i, user_index, _hopper_statistic_level, &levels[i]))
				{
					maximum = NONE;
					break;
				}
				if (maximum <= levels[i])
					maximum = levels[i];
			}
		}
	}
	USER_PROPERTY(user_index, byte, highest_level) = (byte)maximum;
	if (g_network_session_interface_globals.matchmaking_list_index >= 0 &&
		g_network_session_interface_globals.matchmaking_list_index < k_matchmaking_hopper_count)
		USER_PROPERTY(user_index, byte, displayed_level) = (byte)levels[g_network_session_interface_globals.matchmaking_list_index];
	else
		USER_PROPERTY(user_index, byte, displayed_level) = (byte)NONE;
	long hopper_index = network_session_interface_get_hopper_index();
	long rating, level;
	if (hopper_index != NONE && matchmaking_statistics_get_value(hopper_index, user_index, _hopper_statistic_rating, &rating) &&
		matchmaking_statistics_get_value(hopper_index, user_index, _hopper_statistic_level, &level))
	{
		USER_PROPERTY(user_index, long, matchmaking_list_index) = hopper_index;
		USER_PROPERTY(user_index, long, hopper_rating) = rating;
		USER_PROPERTY(user_index, short, hopper_level) = (short)level;
	}
	else
	{
		USER_PROPERTY(user_index, long, matchmaking_list_index) = NONE;
		USER_PROPERTY(user_index, long, hopper_rating) = NONE;
		USER_PROPERTY(user_index, short, hopper_level) = NONE;
	}
	USER_PROPERTY(user_index, word, adjusted_level) = (word)NONE;
	if (!(g_network_session_interface_globals.users[user_index].xuid.dwUserFlags & k_user_guest_number_mask) &&
		g_network_session_interface_globals.users[user_index].xuid.dwUserFlags != k_local_user_signature)
		player_configuration_cache_update_player((const s_cached_player_identity *)&g_network_session_interface_globals.users[user_index].xuid,
			(const s_cached_player_source *)g_network_session_interface_globals.users[user_index].properties, true, false);
}

struct s_message_identities;

// These optimization settings match the original's code.
#pragma optimize("t", on)
#pragma inline_depth(0)

/* An s_session_member, read for the state of its maps (an e_hopper_map_status for each playlist). */
struct s_session_member_map_status_view
{
	byte unknown00[0xac];
	long hopper_map_status[k_matchmaking_hopper_count];
	byte unknownec[0x20];
};

// Returns an e_hopper_eligibility, the first thing against the party. A clan game also requires a common clan ID
// and enough host bandwidth for a full match.
// @retail 0x66050
long network_session_check_hopper_eligibility(c_network_game_session *session, long selected_hopper_index)
{
	long result;
	long hopper_index = selected_hopper_index;
	bool different;
	bool compatible;
	bool missing;
	long current = session->host_member_index;
	missing = false;
	s_network_session_membership *membership = (s_network_session_membership *)&session->membership_version;
	compatible = session_players_share_group((const s_message_identities *)membership, 0, &missing, &different);
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	result = _hopper_party_eligible;
	if (!hopper)
	{
		result = _hopper_refusal_invalid_hopper;
		goto return_eligibility;
	}
	{
		if (HOPPER_IS_RANKED(hopper))
		{
			for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				if ((membership->player_mask & (1 << i)) && (membership->players[i].user_flags & k_user_guest_number_mask))
				{
					result = _hopper_refusal_guest;
					goto return_eligibility;
				}
			}
		}
		// A player without an account cannot enter any playlist.
		dword mask = membership->player_mask;
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((mask & (1 << i)) && membership->players[i].user_flags == k_local_user_signature)
			{
				result = _hopper_refusal_player_without_account;
				goto return_eligibility;
			}
		}
		// Every machine needs the maps of the playlist.
		for (long member = 0; member < membership->member_count; member++)
		{
			const s_session_member_map_status_view *entry = (const s_session_member_map_status_view *)&membership->members[member];
			if (entry->hopper_map_status[hopper_index] != _hopper_map_status_present)
			{
				long state = entry->hopper_map_status[hopper_index];
				if (!state)
					result = _hopper_refusal_maps_unchecked;
				else
				{
					long outcome = state == _hopper_map_status_invalid_hopper ? _hopper_refusal_invalid_hopper : _hopper_refusal_maps_missing;
					result = outcome;
					goto return_eligibility;
				}
				goto return_eligibility;
			}
		}
		// The requirement applies to the access level the host assigned to each player.
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((mask & (1 << i)) &&
				(signed char)membership->players[i].assigned_properties[offsetof(s_player_properties,
					access_level)] < hopper->required_level)
			{
				result = _hopper_refusal_access_level;
				goto return_eligibility;
			}
		}
		const long &type = hopper->type;
		if (type == _matchmaking_hopper_type_teams_party_of_team && !compatible)
		{
			long outcome = missing ? _hopper_refusal_player_without_clan : _hopper_refusal_different_clans;
			result = outcome;
			goto return_eligibility;
		}
		// The size of the party.
		long minimum;
		if (type > _matchmaking_hopper_type_teams)
		{
			if (type != _matchmaking_hopper_type_teams_party_limits)
				minimum = hopper->teams.minimum_size;
			else
				minimum = hopper->teams.minimum_party_size;
		}
		else
			minimum = 1;
		long count = membership->player_count;
		if (count < minimum)
		{
			result = _hopper_refusal_too_few_players;
			goto return_eligibility;
		}
		if (count > matchmaking_hopper_maximum_party_size(hopper))
		{
			result = _hopper_refusal_too_many_players;
			goto return_eligibility;
		}
		// The best host among the members must serve a full match. From here on current is the number of players
		// that it can serve.
		if (type == _matchmaking_hopper_type_teams_party_of_team)
		{
			network_session_choose_best_host(current, (const s_member_quality_collection *)membership, 0, 0, 0, &current);
			long required;
			switch (hopper->type)
			{
			case _matchmaking_hopper_type_players:
				required = hopper->players.maximum_count;
				break;
			case _matchmaking_hopper_type_players_alone:
				required = hopper->players.maximum_count;
				break;
			case _matchmaking_hopper_type_teams:
				required = hopper->teams.count * hopper->teams.maximum_size;
				break;
			case _matchmaking_hopper_type_teams_party_limits:
				required = hopper->teams.count * hopper->teams.maximum_size;
				break;
			case _matchmaking_hopper_type_teams_party_of_team:
				required = hopper->teams.count * hopper->teams.maximum_size;
				break;
			default:
				__assume(0);
			}
			if (current < required)
				result = _hopper_refusal_no_host_for_match;
		}
	}
return_eligibility:
	return result;
}
#pragma inline_depth(8)
#pragma optimize("", on)

// The same for the party of this machine.
// @retail 0x63e90
long __stdcall network_session_interface_check_hopper(long hopper_index)
{
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (session->state)
			return network_session_check_hopper_eligibility(session, hopper_index);
	}
	return _hopper_refusal_no_party;
}

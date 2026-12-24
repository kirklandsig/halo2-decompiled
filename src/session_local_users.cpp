#include "transport_and_player_cache.h"
// @flags /O2 /Ob1 /Gr
/* SESSION_LOCAL_USERS.CPP: the session interface globals (g_network_session_interface_globals)
   and the queries on the current game session (the manager's session_a) */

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

struct s_member_quality_collection;
void network_session_choose_best_host(long current, const s_member_quality_collection *collection,
	long *selected, long *first, long *second, long *level);

// Returns how many players the best host candidate's connection can serve, or 0 without a session.
// @retail 0x63ec0
long network_session_interface_player_limit(void)
{
	long result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (session->state)
			network_session_choose_best_host(session->member_index, (const s_member_quality_collection *)((byte *)session + 0x4c), 0, 0, 0, &result);
	}
	return result;
}

/* one local user's state (0xd0 bytes) */
#pragma pack(push, 1)
struct s_session_interface_user
{
	bool valid;
	XUID xuid;
	byte unknown0d[3];
	long controller_index;
	byte properties[0x90];
	long voice_flags;
	long add_request_times[3];
	long update_request_times[3];
	long remove_request_times[3];
	byte add_request_failed[4];
};
#pragma pack(pop)

struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[16];
	wchar_t session_name[32];
	bool has_qos_result;
	byte unknown63;
	union
	{
		byte connection_probe[32];
		struct
		{
			byte unknown64_00[0x14];
			long downstream_bandwidth;
		};
	};
	long address_translation_mode;
	long estimated_bandwidth;
	long maximum_machine_count;
	long map_load_status;
	long map_load_percent;
	long matchmaking_list_index;
	s_session_interface_user users[4];
	long session_reset_count[3];
	long last_properties_update_time[3];
	long membership_version[3];
	byte cached_game_variants[3][0x130];
	byte unknown790[0x7d4 - 0x790];
	void *session_manager;
};

s_session_interface_globals g_network_session_interface_globals;

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

static inline c_network_game_session *network_session_get_live(void)
{
	c_network_game_session *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
		long state = session->state;
		if (state && SESSION_STATE_IS_LIVE(state))
			result = session;
	}
	return result;
}

/* compares two Xbox Live user ids, and their guest numbers if asked to */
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

// @retail 0x63dc0
void network_session_interface_clear_user_slot(long index)
{
	g_network_session_interface_globals.last_properties_update_time[index] = 0;
	for (short i = 0; i < 4; i++)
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
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (current->state)
		{
			*session = current;
			result = true;
		}
	}
	return result;
}

// @retail 0x63f00
bool network_session_interface_local_machine_is_host(void)
{
	bool result = false;
	c_network_game_session *session;
	if (network_session_get_current_if_valid(&session) && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session) && session->type == 1)
			result = true;
	}
	return result;
}

// @retail 0x64160
long network_session_interface_get_value_49a4(void)
{
	long result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->lobby_mode;
	return result;
}

struct s_game_variant;
struct s_session_data4db0;
struct s_game_variant_type_view;
long game_variant_get_session_kind(const s_game_variant_type_view *value);
bool network_session_parameters_set_data4db0(c_network_game_session *session, const s_session_data4db0 *data);
bool network_session_parameters_set_value4dac(c_network_game_session *session, long value);

static inline bool session_interface_stop_countdown(c_network_game_session *session)
{
	return network_session_start_countdown(session, false, 0, 0, 0);
}

// Makes the game variant the session's and stops the countdown, when this machine leads the lobby.
// @retail 0x64060
bool __stdcall network_session_interface_set_variant(s_game_variant *variant)
{
	bool result = false;
	if (network_session_interface_local_machine_is_host())
	{
		c_network_game_session *session = 0;
		network_session_get_current_if_valid(&session);
		long mode;
		if (session->network_type == 0)
			mode = 0;
		else if (!variant)
			mode = 1;
		else
			mode = game_variant_get_session_kind((const s_game_variant_type_view *)variant);
		result = network_session_parameters_set_data4db0(session, (const s_session_data4db0 *)variant) &&
			network_session_parameters_set_value4dac(session, mode) &&
			session_interface_stop_countdown(session);
	}
	return result;
}

inline long network_session_interface_get_value_49c8(void);

// @retail 0x641f0
long network_session_interface_get_value_49c8(void)
{
	long result = NONE;
	c_network_game_session *session = network_session_get_live();
	if (session)
		result = session->get_value_49c8();
	return result;
}

// @retail 0x64260
long network_session_interface_get_value_498c(void)
{
	long result = 0;
	c_network_game_session *session = network_session_get_live();
	if (session && SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

// @retail 0x642d0
byte *network_session_interface_get_data_49a1(void)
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
	wcsncpy(g_network_session_interface_globals.machine_name, machine_name, 15);
	g_network_session_interface_globals.machine_name[15] = 0;
	wcsncpy(g_network_session_interface_globals.session_name, session_name, 31);
	g_network_session_interface_globals.session_name[31] = 0;
}

// @retail 0x64690
void network_session_interface_clear_user(long index)
{
	memset(&g_network_session_interface_globals.users[index], 0, sizeof(s_session_interface_user));
}

struct s_local_user_identifier;
inline void machine_identifier_build(s_local_user_identifier *identifier, long index);

// Takes a free local user slot for the user id, or for a made-up one without an id, and returns its index.
// @retail 0x64610
long __stdcall network_session_interface_allocate_user(dword *xuid)
{
	long index = NONE;
	XUID generated;
	dword *const *xuid_reference = &xuid;
	for (long i = 0; i < 4; i++)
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

/* the membership getter below, expanded at the user-state query */
inline bool network_session_get_membership(c_network_game_session *session, long *value4c, long *host_member_index, long *local_member_index, long *value50, long *member_count, s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players);

/* how far a local user has got into the session: 0 none, 1 the session is
   not live, 2/3 no player yet, 4 no slot, 5 player out of date, 6 up to date */
// @retail 0x646b0
long network_session_interface_get_user_state(c_network_game_session *session, long user_index)
{
	if (g_network_session_interface_globals.users[user_index].valid &&
		!(online_logon_connected() && g_network_session_interface_globals.users[user_index].xuid.dwUserFlags == 0xbad00000))
	{
		long host_member_index;
		s_session_member *members;
		s_network_session_player *players;
		if (network_session_get_membership(session, NULL, &host_member_index, NULL, NULL, NULL, &members, NULL, NULL, &players))
		{
			long player_index = members[host_member_index].player_indices[user_index];
			if (player_index != NONE)
			{
				s_network_session_player *player = &players[player_index];
				if (player->controller_index != NONE)
				{
					if (player->controller_index == g_network_session_interface_globals.users[user_index].controller_index &&
						memcmp(player->requested_properties, g_network_session_interface_globals.users[user_index].properties, sizeof(player->requested_properties)) == 0 &&
						player->voice_flags == g_network_session_interface_globals.users[user_index].voice_flags)
						return 6;
					return 5;
				}
				return 4;
			}
			return g_network_session_interface_globals.users[user_index].add_request_failed[session->owner_index] ? 3 : 2;
		}
		return 1;
	}
	return 0;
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

// @retail 0x647d0
inline bool network_session_interface_get_user_properties(long index, long *unknown10, byte *properties, long *unknowna4)
{
	bool result = false;
	if (g_network_session_interface_globals.users[index].valid)
	{
		if (unknown10)
			*unknown10 = g_network_session_interface_globals.users[index].controller_index;
		if (properties)
			memcpy(properties, g_network_session_interface_globals.users[index].properties, sizeof(g_network_session_interface_globals.users[index].properties));
		if (unknowna4)
			*unknowna4 = g_network_session_interface_globals.users[index].voice_flags;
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
void network_session_interface_set_user_properties(long index, long unknown10, const byte *properties, long unknowna4)
{
	g_network_session_interface_globals.users[index].controller_index = unknown10;
	memcpy(g_network_session_interface_globals.users[index].properties, properties, sizeof(g_network_session_interface_globals.users[index].properties));
	g_network_session_interface_globals.users[index].voice_flags = unknowna4;
}




// @retail 0x64870
void network_session_interface_set_unknown64(const byte *data, long unknown84)
{
	g_network_session_interface_globals.has_qos_result = true;
	memcpy(g_network_session_interface_globals.connection_probe, data, sizeof(g_network_session_interface_globals.connection_probe));
	g_network_session_interface_globals.address_translation_mode = unknown84;
	g_network_session_interface_globals.estimated_bandwidth = g_transport_and_bandwidth_globals.estimated_bandwidth;
	g_network_session_interface_globals.maximum_machine_count = g_transport_and_bandwidth_globals.player_limit;
}

// @retail 0x648b0
bool network_session_interface_get_unknown64(byte *data, long *unknown84, long *unknown88, long *unknown8c)
{
	bool result = false;
	if (g_network_session_interface_globals.has_qos_result)
	{
		memcpy(data, g_network_session_interface_globals.connection_probe, sizeof(g_network_session_interface_globals.connection_probe));
		*unknown84 = g_network_session_interface_globals.address_translation_mode;
		*unknown88 = g_network_session_interface_globals.estimated_bandwidth;
		*unknown8c = g_network_session_interface_globals.maximum_machine_count;
		result = true;
	}
	return result;
}

/* the session the current mode works on (render_device.cpp) */
bool network_session_manager_get_active(s_network_session_state_view **out);

static inline bool network_session_get(c_network_game_session **session)
{
	return network_session_manager_get_active((s_network_session_state_view **)session);
}

// @retail 0x64970
bool network_session_interface_get_values_4d08(long *a, long *b, byte **c)
{
	bool result = false;
	c_network_game_session *session = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
		result = session->get_values_4d08(a, b, c);
	return result;
}

static inline byte *session_get_data_4db0(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->multiplayer_rules;
	return result;
}

// @retail 0x649c0
byte *network_session_interface_get_data_4db0(void)
{
	byte *result = 0;
	c_network_game_session *session = 0;
	bool found = network_session_get(&session);
	if (found)
	{
		long state = session->state;
		if (state > 2)
		{
			if (state <= 8)
				result = session_get_data_4db0(session);
		}
	}
	return result;
}

static inline short session_get_value_5dd0(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// @retail 0x64a10
short network_session_interface_get_value_5dd0(void)
{
	c_network_game_session *session = 0;
	short result = NONE;
	bool found = network_session_get(&session);
	if (found)
	{
		long state = session->state;
		if (state > 2)
		{
			if (state <= 8)
				result = session_get_value_5dd0(session);
		}
	}
	return result;
}

// @retail 0x64a60
long network_session_interface_get_value_49ac(void)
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

// @retail 0x64ab0
long network_session_interface_get_value_49b0(void)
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

static inline byte *session_get_data_49b8(c_network_game_session *session)
{
	byte *result = 0;
	if (SESSION_STATE_IS_LIVE(session->state) && session->is_countdown_active && session->countdown_mode == 1)
		result = session->delaying_player_id;
	return result;
}

// @retail 0x64b00
long network_session_interface_find_player_49b8(void)
{
	long result = NONE;
	c_network_game_session *session = network_session_get_live();
	if (session)
	{
		byte *key = session_get_data_49b8(session);
		if (key)
		{
			for (long i = 0; i < 16; i++)
			{
				if ((session->player_mask & (1 << i)) && !memcmp(&session->players[i], key, 12))
				{
					result = i;
					break;
				}
			}
		}
	}
	return result;
}

bool session_get_id(c_network_game_session *session, s_session_id *id, byte *key)
{
	bool result = false;
	if (session->state && session->has_session_key)
	{
		if (id)
		{
			id->a = session->session_id_low;
			id->b = session->session_id_high;
		}
		if (key)
			memcpy(key, session->session_key, sizeof(session->session_key));
		result = true;
	}
	return result;
}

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
				id->a = session->session_id_low;
				id->b = session->session_id_high;
			}
			if (key)
				memcpy(key, session->session_key, sizeof(session->session_key));
			result = true;
		}
	}
	return result;
}

// @retail 0x64c40
long network_session_interface_get_value_18(void)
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

// @retail 0x64c70
bool network_session_interface_has_user(const XUID *xuid)
{
	union { byte motion_sample; bool unit_marker; } local_0;
 local_0.motion_sample = 0;
	c_network_game_session *session = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		for (dword i = 0; i < 16; i++)
		{
			s_network_session_player *player = session_get_player(session, i);
			if (player && xuid && player->user_id == xuid->qwUserID && XOnlineUserGuestNumber(player->user_flags) == XOnlineUserGuestNumber(xuid->dwUserFlags))
				{ local_0.motion_sample = 1; goto local_1; }
		}
	}
local_1:
	return local_0.unit_marker;
}

static inline s_long_pair *session_get_data_4999(c_network_game_session *session)
{
	s_long_pair *result = 0;
	if (session->has_listing_id)
		result = &session->listing_id;
	return result;
}

// @retail 0x64cf0
s_long_pair *network_session_interface_get_data_4999(void)
{
	s_long_pair *result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		long state = ((c_network_game_session *)g_session_lifecycle_state.session_a)->state;
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (state && SESSION_STATE_IS_LIVE(state) && session->has_listing_id)
			result = &session->listing_id;
	}
	return result;
}

/* a 12-byte key compared from its last dword to its first */
struct s_sort_key
{
	long low;
	long middle;
	long high;
};

// @retail 0x64d30
bool __stdcall sort_key_less_than(const s_sort_key *a, const s_sort_key *b, void *context)
{
 if (a->high < b->high)
  return true;
 else if (a->high > b->high)
  return false;
 else
 {
  if (a->middle < b->middle)
   return true;
  else if (a->middle > b->middle)
   return false;
  else if (a->low < b->low)
   return false;
  else
  {
   byte local_0 = a->low > b->low;
   return local_0;
  }
 }
}

// @retail 0x65280
long network_session_interface_get_value_90(long *value94)
{
	if (value94)
		*value94 = g_network_session_interface_globals.map_load_percent;
	return g_network_session_interface_globals.map_load_status;
}

// @retail 0x652a0
long network_session_interface_get_members_status(long *progress)
{
	c_network_game_session *session = 0;
	long status = 0;
	long lowest = 0;
	if (network_session_get(&session) && SESSION_STATE_IS_LIVE(session->state))
	{
		long member_count = session->member_count;
		status = 4;
		lowest = 100;
		long i = 0;
		if (member_count > 0)
		{
			long *local_0 = &session->members[0].map_status;
			do
			{
				long member_status = local_0[0];
				if (member_status == 1)
				{
					status = 1;
					lowest = 0;
					break;
				}
				if (member_status != 4)
				{
					if (member_status == 3)
					{
						if (status == 4)
							status = member_status;
					}
					else if (member_status == 2)
					{
						status = member_status;
						if (lowest > local_0[1])
							lowest = local_0[1];
					}
				}
				i++;
				local_0 = (long *)((byte *)local_0 + 0x10c);
			} while (i < member_count);
		}
	}
	if (progress)
		*progress = lowest;
	return status;
}

static inline long session_get_value_498c(c_network_game_session *session)
{
	long result = 0;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->privacy;
	return result;
}

static inline long session_get_maximum_player_count(c_network_game_session *session)
{
	long result = 16;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->max_player_count;
	return result;
}

static __forceinline short session_get_value_5dd0_inline(c_network_game_session *session)
{
	short result = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->selected_difficulty;
	return result;
}

// @retail 0x63e00
bool network_session_interface_can_add_player(void)
{
	bool result = false;
	c_network_game_session *session;
	if (network_session_get_current_if_valid(&session) && session_state_is_live(session))
		result = session_get_value_498c(session) == 0 &&
			session->player_count < session_get_maximum_player_count(session) &&
			g_session_lifecycle_state.state != 6 && g_session_lifecycle_state.state != 7 && g_session_lifecycle_state.state != 8 && g_session_lifecycle_state.state != 9 &&
			session_get_value_5dd0_inline(session) == NONE;
	return result;
}

/* the membership block at +0x4c of the session (network_session_leader_query.cpp) */
struct s_network_session_membership
{
	long version;
	long leader_index;
	long member_count;
	s_session_member members[16];
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};

s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *current_member, long *member_index);
bool network_session_is_established(c_network_game_session *s);

// @retail 0x656e0
bool network_session_get_membership(c_network_game_session *session, long *value4c, long *host_member_index, long *local_member_index, long *value50, long *member_count, s_session_member **members, long *player_count, dword *player_mask, s_network_session_player **players)
{
	bool result = false;
	if (network_session_is_established(session))
	{
		long host;
		long local;
		s_network_session_membership *membership = network_session_get_membership_block(session, &host, &local);
		if (value4c)
			*value4c = membership->version;
		if (host_member_index)
			*host_member_index = host;
		if (local_member_index)
			*local_member_index = local;
		if (value50)
			*value50 = membership->leader_index;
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


/* passes the member record of a player's machine to 0x5aba0, when the
   session's current member is its value50 member */
// @retail 0x64310
bool network_session_interface_kick_player(long player_index)
{
	bool result = false;
	c_network_game_session *session;
	long host_member_index;
	long value50;
	s_session_member *members;
	dword player_mask;
	s_network_session_player *players;
	if (network_session_get_current_if_valid(&session) &&
		network_session_get_membership(session, NULL, &host_member_index, NULL, &value50, NULL, &members, NULL, &player_mask, &players) &&
		host_member_index == value50 && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != host_member_index &&
			network_session_delegate_leader(session, (const s_session_member_identity *)members[player.member_index].words))
			result = true;
	}
	return result;
}

/* the same, through 0x5acc0 */
// @retail 0x643f0
bool network_session_interface_ban_player(long player_index)
{
	bool result = false;
	c_network_game_session *session;
	long host_member_index;
	long value50;
	s_session_member *members;
	dword player_mask;
	s_network_session_player *players;
	if (network_session_get_current_if_valid(&session) &&
		network_session_get_membership(session, NULL, &host_member_index, NULL, &value50, NULL, &members, NULL, &player_mask, &players) &&
		host_member_index == value50 && (player_mask & (1 << player_index)))
	{
		s_network_session_player const &player = players[player_index];
		if (player.member_index != host_member_index &&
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
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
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
		result = session->current_member == session->leader_index;
	}
	return result;
}

// @retail 0x63f50
bool network_session_interface_set_value4d08(long value4d08, long value4d0c, const char *string)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_state_is_live(session))
	{
		if (network_session_local_is_leader(session))
			result = network_session_parameters_set_value4d08(session, value4d08, value4d0c, string);
		else
			result = true;
	}
	return result;
}

// @retail 0x63fb0
bool network_session_interface_set_value49a4(long value)
{
	bool result = false;
	if (network_session_interface_local_machine_is_host())
		result = network_session_parameters_set_value49a4(network_session_get_current(), value);
	return result;
}

// @retail 0x63ff0
bool network_session_interface_set_value4d08_and_stop_countdown(long value4d08, long value4d0c, const char *string)
{
	bool result = false;
	if (network_session_interface_local_machine_is_host())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_value4d08(session, value4d08, value4d0c, string) && network_session_start_countdown(session, false, 0, 0, 0);
	}
	return result;
}

// @retail 0x64100
bool network_session_interface_set_value5dd0(short value)
{
	bool result = false;
	if (network_session_interface_local_machine_is_host())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_value5dd0(session, value) &&
			network_session_start_countdown(session, false, 0, 0, 0);
	}
	return result;
}

bool network_session_parameters_set_value49c8(c_network_game_session *session, long value);
void matchmaking_statistics_update(void);
void network_session_interface_update_session(c_network_game_session *session);

// Sets the session's matchmaking hopper, when this machine leads the lobby, and updates the local users.
// @retail 0x641a0
bool network_session_interface_set_hopper(long value)
{
	bool result = false;
	if (network_session_interface_local_machine_is_host())
	{
		c_network_game_session *session = network_session_get_current();
		result = network_session_parameters_set_value49c8(session, value);
		matchmaking_statistics_update();
		network_session_interface_update_session(session);
	}
	return result;
}

// @retail 0x64230
bool network_session_interface_set_value498c(long value)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
		result = network_session_parameters_set_value498c(session, value);
	return result;
}

// @retail 0x642a0
bool network_session_interface_set_value49a1(const byte *value)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
		result = network_session_parameters_set_value49a1(session, value);
	return result;
}

// @retail 0x643a0
bool network_session_interface_set_value49c4(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == 3)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (session->state && network_session_local_is_leader(session) && network_session_parameters_set_value49c4(session))
			result = true;
	}
	return result;
}

// @retail 0x64900
bool network_session_interface_start_countdown(long user_index, bool start, long countdown, long mode)
{
	bool result = false;
	c_network_game_session *session = network_session_get_current();
	if (session && session_is_established(session))
	{
		s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
		if (user->valid)
		{
			if (network_session_start_countdown(session, start, countdown, mode, (const long *)&user->xuid))
				result = true;
		}
	}
	return result;
}

/* ---- the local users' players in a session ---- */

bool network_session_player_add(c_network_game_session *session, long slot, const dword *identity, long unknown18, const byte *properties, long unknownac);
bool network_session_player_set_properties(c_network_game_session *session, const byte *properties, long slot, long volatile unknown0c, long unknowna0);
bool network_session_player_remove(c_network_game_session *session, long slot);

static inline long session_interface_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
		time = g_network_time_fixed_value;
	else
		time = GetTickCount();
	return time;
}

/* a reserved place of a local user (session +0x761c, 13 bytes each) */
#pragma pack(push, 1)
struct s_session_user_reservation
{
	bool valid;
	XUID xuid;
};
#pragma pack(pop)

// @retail 0x65a60
void network_session_interface_add_user(c_network_game_session *session, long user_index)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	long last = user->add_request_times[owner];
	long elapsed = session_interface_time_get() - last;
	if (SESSION_STATE_IS_LIVE(session->state) && (session->member_count > session->max_member_count || session->player_count + 1 > session->max_player_count))
	{
		user->add_request_failed[owner] = true;
	}
	else if (elapsed >= g_network_configuration.player_add_retry_time)
	{
		if (network_session_player_add(session, user_index, (const dword *)&user->xuid, user->controller_index, user->properties, user->voice_flags))
			user->add_request_times[owner] = session_interface_time_get();
		else
			user->add_request_failed[owner] = true;
	}
	else
	{
		if (((s_session_user_reservation *)session->refused_players)[user_index].valid &&
			!memcmp(&user->xuid, &((s_session_user_reservation *)session->refused_players)[user_index].xuid, sizeof(XUID)))
			user->add_request_failed[owner] = true;
	}
}

// @retail 0x65b80
void network_session_interface_remove_user(c_network_game_session *session, long user_index, long slot)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	if (slot != NONE)
	{
		long last = user->remove_request_times[owner];
		if (session_interface_time_get() - last >= g_network_configuration.player_remove_retry_time && network_session_player_remove(session, user_index))
			user->remove_request_times[owner] = session_interface_time_get();
	}
}

// @retail 0x65c10
void network_session_interface_update_user(long user_index, c_network_game_session *session)
{
	s_session_interface_user *user = &g_network_session_interface_globals.users[user_index];
	long owner = session->owner_index;
	long last = user->update_request_times[owner];
	if (session_interface_time_get() - last >= g_network_configuration.player_properties_update_time && network_session_player_set_properties(session, user->properties, user_index, user->controller_index, user->voice_flags))
		user->update_request_times[owner] = session_interface_time_get();
}
/* ---- the periodic update of a session's local users and properties ---- */

#include "session_channel_observer.h"

long samples_trimmed_mean(const long *samples, long count);
long game_variant_get_map_status(long index);
long __stdcall online_round_get_status(long a, long b);
bool __stdcall player_name_choose_unique(wchar_t *name, long length, const wchar_t *requested, long count, const wchar_t **names);
long language_get_current(void);
long network_session_get_language(c_network_game_session *session);
bool network_session_parameters_set_language(c_network_game_session *session, long language);
bool network_session_set_local_properties(c_network_game_session *session, const s_session_parameters *properties);
bool network_session_host_set_player_properties(c_network_game_session *session, long player_index, const byte *properties);

#include "online_round_state.h"

/* the round trip times to the session's other members */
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
	if (channel->state == 7 && (channel->flags & 0x10))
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

// @retail 0x64480
void network_session_get_member_latency(c_network_game_session *session, s_session_member_latency *latency)
{
	s_network_observer *observer = 0;
	long count = 0;
	long maximum = 0x80000000;
	long minimum = 0x7fffffff;
	long times[16];
	if (g_session_lifecycle_state.initialized)
		observer = (s_network_observer *)g_session_lifecycle_state.channel_monitor;
	long host = session->current_member;
	memset(latency, 0, sizeof(*latency));
	for (long i = 0; i < session->member_count; i++)
	{
		if (i != host)
		{
			s_qos_result qos;
			/* the member count is read again for the member check */
			_ReadWriteBarrier();
			if (!session_member_get_qos(observer, session, i, &qos))
				continue;
			long time = qos.rtt_median;
			if (time < 50)
				time = 50;
			else if (time > 2000)
				time = 2000;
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

static inline long network_session_time_matches(s_session_id key)
{
	long result = 0;
	if (*(__int64 *)&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->round_key == *(__int64 *)&key)
		result = online_round_get_status(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.a, ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.b);
	return result;
}

static inline long session_get_value_49f0(c_network_game_session *session)
{
	long result = 0;
	if (SESSION_STATE_IS_LIVE(session->state) && session->has_round_id)
	{
		s_session_id key;
		key.a = session->round_id_low;
		key.b = session->round_id_high;
		result = network_session_time_matches(key);
	}
	return result;
}

/* sends the local machine's properties to the session when they change */
// @retail 0x658c0
static void network_session_interface_update_local_properties(c_network_game_session *session, s_session_member *member)
{
	long owner = session->owner_index;
	long last = g_network_session_interface_globals.last_properties_update_time[owner];
	if (session_interface_time_get() - last >= g_network_configuration.member_properties_update_time)
	{
		s_session_parameters properties;
		wcsncpy(properties.name, g_network_session_interface_globals.machine_name, 15);
		properties.name[15] = 0;
		wcsncpy(properties.description, g_network_session_interface_globals.session_name, 31);
		properties.description[31] = 0;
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
		for (long i = 0; i < 16; i++)
			((long *)properties.hopper_map_status)[i] = game_variant_get_map_status(i);
		properties.online_round_status = session_get_value_49f0(session);
		if (!member->properties_valid || memcmp(&member->properties, &properties, sizeof(properties)) != 0)
		{
			if (network_session_set_local_properties(session, &properties))
				g_network_session_interface_globals.last_properties_update_time[owner] = session_interface_time_get();
		}
	}
}

/* the host gives the players their properties: unique names, and teams when
   the game has teams */
// @retail 0x65cb0
void network_session_interface_update_player_properties(c_network_game_session *session)
{
	long state = session->state;
	if (state == 7 || state == 6 || state == 8)
		return;

	long owner = session->owner_index;
	byte *parameters = session_get_data_4db0(session);
	if (parameters)
    {
	if (!memcmp(g_network_session_interface_globals.cached_game_variants[owner], parameters, sizeof(g_network_session_interface_globals.cached_game_variants[owner])) && g_network_session_interface_globals.membership_version[owner] == session->membership_version)
		return;

	const wchar_t *names[16];
	long name_count = 0;
	long i;
	dword mask = session->player_mask;
	for (i = 0; i < 16; i++)
	{
		if (mask & (1 << i))
			names[name_count++] = (const wchar_t *)session->players[i].assigned_properties;
	}
	for (i = 0; i < 16; i++)
	{
		if (session->player_mask & (1 << i))
		{
			s_player_properties properties;

			memset(&properties, 0, sizeof(properties));
			memset(properties.appearance, 0, sizeof(properties.appearance));
			memset(properties.clan_id, 0, sizeof(properties.clan_id));
			properties.team = 0;
			properties.displayed_level = 0xff;
			properties.highest_level = 0xff;
			properties.matchmaking_list_index = NONE;
			properties.hopper_rating = NONE;
			properties.adjusted_level = NONE;
			properties.hopper_level = NONE;
			properties.handicap = 0;

			if (wcslen(((const s_player_properties *)session->players[i].requested_properties)->name) > 0 && wcslen(((const s_player_properties *)session->players[i].assigned_properties)->name) == 0)
			{
				player_name_choose_unique(properties.name, 32, ((const s_player_properties *)session->players[i].requested_properties)->name, name_count, names);
			}
			else
			{
				wcsncpy(properties.name, ((const s_player_properties *)session->players[i].assigned_properties)->name, 31);
				properties.name[31] = 0;
			}
			memcpy(properties.appearance, ((const s_player_properties *)session->players[i].requested_properties)->appearance, sizeof(properties.appearance));
			memcpy(properties.clan_id, ((const s_player_properties *)session->players[i].requested_properties)->clan_id, sizeof(properties.clan_id));
			memcpy(properties.group_title, ((const s_player_properties *)session->players[i].requested_properties)->group_title, sizeof(properties.group_title));
			if (session->session_kind == 1)
			{
				char team = ((const s_player_properties *)session->players[i].requested_properties)->team;
				if (team == NONE)
					properties.team = team;
				else if (parameters[0x48] & 1)
				{
					if (team < 0)
						properties.team = 0;
					else
					{
						long team_value = team;
						if (team_value > 7)
							properties.team = 7;
						else
							properties.team = (char)team_value;
					}
				}
				else
					properties.team = (char)i;
				properties.matchmaking_list_index = ((const s_player_properties *)session->players[i].requested_properties)->matchmaking_list_index;
				properties.hopper_rating = ((const s_player_properties *)session->players[i].requested_properties)->hopper_rating;
				properties.hopper_level = ((const s_player_properties *)session->players[i].requested_properties)->hopper_level;
				properties.adjusted_level = ((const s_player_properties *)session->players[i].requested_properties)->adjusted_level;
			}
			else
			{
				properties.team = ((const s_player_properties *)session->players[i].assigned_properties)->team;
				properties.matchmaking_list_index = ((const s_player_properties *)session->players[i].assigned_properties)->matchmaking_list_index;
				properties.hopper_rating = ((const s_player_properties *)session->players[i].assigned_properties)->hopper_rating;
				properties.hopper_level = ((const s_player_properties *)session->players[i].assigned_properties)->hopper_level;
				properties.adjusted_level = ((const s_player_properties *)session->players[i].assigned_properties)->adjusted_level;
			}
			properties.displayed_level = ((const s_player_properties *)session->players[i].requested_properties)->displayed_level;
			properties.highest_level = ((const s_player_properties *)session->players[i].requested_properties)->highest_level;
			properties.handicap = ((const s_player_properties *)session->players[i].requested_properties)->handicap;
			properties.has_reached_betrayal_limit = ((const s_player_properties *)session->players[i].requested_properties)->has_reached_betrayal_limit;
			properties.access_level = ((const s_player_properties *)session->players[i].requested_properties)->access_level;
			if (memcmp(((const s_player_properties *)session->players[i].assigned_properties), &properties, sizeof(properties)) != 0)
				network_session_host_set_player_properties(session, i, (const byte *)&properties);
		}
	}
	g_network_session_interface_globals.membership_version[owner] = session->membership_version;
	memcpy(g_network_session_interface_globals.cached_game_variants[owner], parameters, sizeof(g_network_session_interface_globals.cached_game_variants[owner]));
    }
	else
	{
		memset(g_network_session_interface_globals.cached_game_variants[owner], 0, sizeof(g_network_session_interface_globals.cached_game_variants[owner]));
	}
}

/* the periodic update of one session: the local users' players, the local
   machine's properties and, on the host, the players' properties */
// @retail 0x65770
void network_session_interface_update_session(c_network_game_session *session)
{
	long owner = session->owner_index;
	long update = session->user_reset_count;
	if (update != g_network_session_interface_globals.session_reset_count[owner])
	{
		network_session_interface_clear_user_slot(owner);
		g_network_session_interface_globals.session_reset_count[owner] = update;
	}
	if (session_state_is_live(session) && !network_session_has_begun_leaving(session))
	{
		s_session_member *member = &session->members[session->current_member];
		if (network_session_local_is_leader(session) && session->session_kind == 1)
		{
			long language = language_get_current();
			if (language != network_session_get_language(session))
				network_session_parameters_set_language(session, language);
		}
		network_session_interface_update_local_properties(session, member);
		for (long user_index = 0; user_index < 4; user_index++)
		{
			long user_state = network_session_interface_get_user_state(session, user_index);
			long player_index = member->player_indices[user_index];
			s_network_session_player *volatile player = 0;
			if (player_index != NONE)
				player = &session->players[player_index];
			switch (user_state)
			{
			case 2:
				network_session_interface_add_user(session, user_index);
				break;
			case 4:
				network_session_interface_update_user(user_index, session);
				break;
			case 5:
				network_session_interface_update_user(user_index, session);
				break;
			case 0:
				network_session_interface_remove_user(session, user_index, player_index);
				break;
			case 1:
				break;
			case 3:
				break;
			case 6:
				break;
			default:
				__assume(0);
			}
		}
		if (session->is_session_host())
			network_session_interface_update_player_properties(session);
	}
}

void network_session_interface_update_map_status(void);

// @retail 0x63d80
void network_session_interface_update(void)
{
	network_session_interface_update_map_status();
	for (long i = 0; i < 3; i++)
	{
		c_network_game_session *session = ((c_network_game_session **)g_network_session_interface_globals.session_manager)[i];
		if (session->state)
			network_session_interface_update_session(session);
	}
}

dword voice_get_player_flags(long index);

// @retail 0x54fe0
void voice_update_local_properties(long controller_index)
{
	long const *controller_reference = &controller_index;
	long user_index = *(long *)g_player_slots[controller_index].session_user_index;
	if (user_index != NONE && g_network_session_interface_globals.users[user_index].valid)
	{
		unsigned __int64 properties[0x12];
		memcpy(properties, g_network_session_interface_globals.users[user_index].properties, sizeof(properties));
		dword flags = voice_get_player_flags(controller_index);
		g_network_session_interface_globals.users[user_index].controller_index = controller_index;
		memcpy(g_network_session_interface_globals.users[user_index].properties, properties, sizeof(properties));
		g_network_session_interface_globals.users[user_index].voice_flags = flags;
	}
}

#include "matchmaking_hopper.h"

long game_variant_get_map_status(long index);
bool matchmaking_statistics_get_value(long player, long group_index, long field, long *value);
struct s_cached_player_identity;
struct s_cached_player_source;
void player_configuration_cache_update_player(const s_cached_player_identity *identity, const s_cached_player_source *source,
 bool local, bool recent);

// Writes a local user's highest level, and the level and rating in the chosen hopper, to its properties.
// @retail 0x65530
void __stdcall network_session_interface_update_ratings(long user_index)
{
 long maximum = NONE;
 long levels[16];
 memset(levels, NONE, sizeof(levels));
 for (long i = 0; i < 16; i++)
 {
  if (game_variant_get_map_status(i) == 1)
  {
   s_surface_description *variant = matchmaking_hopper_at(i);
   if (variant && (variant->type == 5 || variant->type == 2 || variant->type == 4))
   {
    if (!matchmaking_statistics_get_value(i, user_index, 1, &levels[i]))
    {
     maximum = NONE;
     break;
    }
    if (maximum <= levels[i])
     maximum = levels[i];
   }
  }
 }
 g_network_session_interface_globals.users[user_index].properties[0x7f] = (byte)maximum;
 if (g_network_session_interface_globals.matchmaking_list_index >= 0 && g_network_session_interface_globals.matchmaking_list_index < 16)
  g_network_session_interface_globals.users[user_index].properties[0x7e] = (byte)levels[g_network_session_interface_globals.matchmaking_list_index];
 else
  g_network_session_interface_globals.users[user_index].properties[0x7e] = 0xff;
 long variant = network_session_interface_get_value_49c8();
 long value, level;
 if (variant != NONE && matchmaking_statistics_get_value(variant, user_index, 0, &value) &&
  matchmaking_statistics_get_value(variant, user_index, 1, &level))
 {
  *(long *)&g_network_session_interface_globals.users[user_index].properties[0x84] = variant;
  *(long *)&g_network_session_interface_globals.users[user_index].properties[0x8c] = value;
  *(short *)&g_network_session_interface_globals.users[user_index].properties[0x8a] = (short)level;
 }
 else
 {
  *(long *)&g_network_session_interface_globals.users[user_index].properties[0x84] = NONE;
  *(long *)&g_network_session_interface_globals.users[user_index].properties[0x8c] = NONE;
  *(short *)&g_network_session_interface_globals.users[user_index].properties[0x8a] = NONE;
 }
 *(word *)&g_network_session_interface_globals.users[user_index].properties[0x88] = 0xffff;
 if (!(g_network_session_interface_globals.users[user_index].xuid.dwUserFlags & 3) && g_network_session_interface_globals.users[user_index].xuid.dwUserFlags != 0xbad00000)
  player_configuration_cache_update_player((const s_cached_player_identity *)&g_network_session_interface_globals.users[user_index].xuid,
   (const s_cached_player_source *)g_network_session_interface_globals.users[user_index].properties, true, false);
}

struct s_message_identities;
struct s_message_identity;
bool session_players_share_group(const s_message_identities *message, s_message_identity *common, bool *missing, bool *different);
long matchmaking_hopper_maximum_party_size(s_surface_description *variant);

struct s_session_membership_view
{
    long field_0;
    long field_4;
    long member_count;
    s_session_member members[16];
    long player_count;
    dword player_mask;
    s_network_session_player players[16];
};

#pragma optimize("t", on)
#pragma inline_depth(0)
struct s_session_member_map_status_view
{
 byte unknown00[0xac];
 long hopper_map_status[16];
 byte unknownec[0x20];
};
// Returns 0 if the session's party may enter the matchmaking hopper, or the number of the reason why not.
// @retail 0x66050
long network_session_check_hopper_eligibility(c_network_game_session *session, long variant_index)
{
 long result;
 long local_1 = variant_index;
 bool different;
 bool compatible;
 bool missing;
 long current = session->member_index;
 missing = false;
 s_session_membership_view *local_0 = (s_session_membership_view *)&session->membership_version;
 compatible = session_players_share_group((const s_message_identities *)local_0, 0, &missing, &different);
 s_surface_description *variant = matchmaking_hopper_get(local_1);
 result = 0;
 if (!variant)
 {
  result = 2;
  goto return_eligibility;
 }
 {
 if (variant->type == 5 || variant->type == 2 || variant->type == 4)
 {
  for (long i = 0; i < 16; i++)
   if ((local_0->player_mask & (1 << i)) && (local_0->players[i].user_flags & 3))
   {
    result = 12;
    goto return_eligibility;
   }
 }
 dword mask = local_0->player_mask;
 for (long i = 0; i < 16; i++)
  if ((mask & (1 << i)) && local_0->players[i].user_flags == 0xbad00000)
  {
   result = 13;
   goto return_eligibility;
  }
 for (long member = 0; member < local_0->member_count; member++)
 {
  const s_session_member_map_status_view *entry = (const s_session_member_map_status_view *)&local_0->members[member];
  if (entry->hopper_map_status[local_1] != 1)
  {
   long state = entry->hopper_map_status[local_1];
   if (!state)
    result = 14;
   else
    {
     long outcome = state == 3 ? 2 : 11;
     result = outcome;
     goto return_eligibility;
    }
   goto return_eligibility;
  }
 }
 for (long i = 0; i < 16; i++)
  if ((mask & (1 << i)) && (signed char)local_0->players[i].assigned_properties[0x81] < variant->required_level)
  {
   result = 15;
   goto return_eligibility;
  }
 const long &type = variant->type;
 if (type == 5 && !compatible)
 {
  long outcome = missing ? 8 : 9;
  result = outcome;
  goto return_eligibility;
 }
 long minimum;
 if (type > 3)
 {
  if (type != 4)
   minimum = variant->teams.minimum_size;
  else
   minimum = variant->teams.minimum_party_size;
 }
 else
  minimum = 1;
 long count = local_0->player_count;
 if (count < minimum)
 {
  result = 6;
  goto return_eligibility;
 }
 if (count > matchmaking_hopper_maximum_party_size(variant))
 {
  result = 7;
  goto return_eligibility;
 }
 if (type == 5)
 {
  network_session_choose_best_host(current, (const s_member_quality_collection *)local_0, 0, 0, 0, &current);
  long required;
  switch (variant->type)
  {
  case 1: required = variant->players.maximum_count; break;
  case 2: required = variant->players.maximum_count; break;
  case 3: required = variant->teams.count * variant->teams.maximum_size; break;
  case 4: required = variant->teams.count * variant->teams.maximum_size; break;
  case 5: required = variant->teams.count * variant->teams.maximum_size; break;
  default: __assume(0);
  }
  if (current < required)
   result = 10;
 }
 }
return_eligibility:
 return result;
}
#pragma inline_depth(8)
#pragma optimize("", on)

// Tells why the current session may not enter the matchmaking hopper: 0 if it may, 1 without a session.
// @retail 0x63e90
long __stdcall network_session_interface_check_hopper(long index)
{
 if (g_session_lifecycle_state.initialized)
 {
  c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
  if (session->state)
   return network_session_check_hopper_eligibility(session, index);
 }
 return 1;
}

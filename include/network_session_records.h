/* A network session tracks the machines in a party or match and the players on each machine.
   The host sends changes to the membership and game settings separately. The session keeps
   a copy of each so it can send just the changes to peers that have the previous version. */

#ifndef NETWORK_SESSION_RECORDS_H
#define NETWORK_SESSION_RECORDS_H

#include "base_definitions.h"
#include <wchar.h>
#include <string.h>
#include "network_channel_owner.h"

#define MAXIMUM_PLAYERS_PER_SESSION 16

/* The game roster identifies each machine by six bytes from its session member identity. */
struct s_session_machine
{
	byte address[6];
};

struct s_session_player_id
{
	byte index;
	byte unknown1;
	byte unknown2;
	byte unknown3;
	byte unknown4[8];
};

struct s_session_player
{
	byte active;
	byte has_left_game;
	short index;
	long controller;
	s_session_machine machine;
	s_session_player_id id;
	byte unknown1a[2];
	wchar_t name[32];
	byte appearance[16];
	byte unknown6c[0x98 - 0x6c];
	byte team_index;
	byte unknown99[0xe4 - 0x99];
};

/* The game starts with the selected map, rules and roster. Each machine adds its own address. */
struct s_session_options
{
	long type;
	char simulation_mode;
	byte network_type;
	short updates_per_second;
	byte unknown8[0x1c - 0x8];
	char name[0x104];
	short starting_bsp_index;
	byte unknown122[0x12a - 0x122];
	short selected_difficulty;
	byte is_cooperative;
	byte is_solo_start[0x134 - 0x12d];
	byte multiplayer_rules[0x130];
	byte unknown264[4];
	long machine_mask;
	s_session_machine machines[MAXIMUM_PLAYERS_PER_SESSION];
	byte local_machine_valid;
	s_session_machine local_machine;
	byte unknown2d3;
	s_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
};

struct s_session_id
{
	long a;
	long b;
};

/* Each member reports 0xc8 bytes of properties, including its map progress and connection quality. */
struct s_session_parameters
{
	wchar_t name[16];
	wchar_t description[32];
	long map_load_status;
	long map_load_percent;
	long downstream_bandwidth;
	long estimated_bandwidth;
	long address_translation_mode;
	/* The mask includes this machine and each peer with a probe result. The next three values
	   give the minimum, trimmed mean and maximum of the peers' median round-trip times.
	   Each median is clamped to 50 through 2000 milliseconds. */
	byte member_latency[16];
	long hopper_map_status[16];
	long online_round_status;
};

/* Each flag covers a group of member properties. A clear flag leaves that group unchanged. */
struct s_session_parameters_update
{
	bool name_changed;
	byte unknown01;
	wchar_t name[16];
	wchar_t description[32];
	bool map_status_changed;
	byte unknown63;
	long map_load_status;
	long map_load_percent;
	bool network_quality_changed;
	byte unknown6d[3];
	long downstream_bandwidth;
	long estimated_bandwidth;
	long address_translation_mode;
	byte member_latency[16];
	bool hopper_map_status_changed;
	byte unknown8d[3];
	byte hopper_map_status[0x40];
	bool online_round_status_changed;
	byte unknownd1[3];
	long online_round_status;
};

/* Each 0x10c-byte member record maps up to four local slots to indices in the session's player list. */
struct s_session_member
{
	dword words[9];
	union
	{
		struct
		{
			byte unknown24[0x88 - 0x24];
			long map_status;
			long unknown8c;
			long unknown90;
			long bandwidth_estimate;
			byte unknown98[0xf0 - 0x98];
		};
		struct
		{
			bool properties_valid;
			byte unknown25[3];
			s_session_parameters properties;
		};
	};
	s_session_id id;
	long player_count;
	long player_indices[4];
};

struct s_long_pair
{
	long a;
	long b;
};

/* The game roster starts with a machine mask followed by six-byte addresses in member order. */
struct s_unknown_108
{
	long data[27];
};

/* The player part of the roster holds 16 records of type s_session_player. */
struct s_unknown_3648
{
	long data[0x390];
};

/* The player's requested settings and the host's assigned settings each occupy 0x90 bytes. */
struct s_player_properties
{
	wchar_t name[32];
	long appearance[4];
	byte group_title[32];
	long clan_id[3];
	char team;
	byte handicap;
	byte displayed_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte access_level;
	byte unknown82[2];
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
};

#pragma pack(push, 1)
/* The first 12 bytes of each 0x13c-byte player record identify the user by online ID and flags. */
struct s_network_session_player
{
	unsigned __int64 user_id;
	dword user_flags;
	long member_index;
	long slot;
	long controller_index;
	byte requested_properties[0x90];
	byte assigned_properties[0x90];
	long voice_flags;
};

/* The table at offset 0x72dc uses 0x14 bytes per member to track its channel and last updates. */
struct s_network_session_member_state
{
	byte is_initialized;
	bool has_channel;
	bool owes_mode_ack;
	bool needs_reestablishment;
	long channel_index;
	long last_membership_version;
	long last_parameters_version;
	long join_time;
};

/* Each reservation occupies 0x24 bytes. It holds a slot until the player joins.
   The timeout is in milliseconds. NONE keeps the reservation from expiring. */
struct s_network_session_reservation
{
	bool active;
	bool joined;
	byte id[8];
	byte identity[12];
	byte unknown16[2];
	long unknown18;
	long time;
	long timeout;
};

class c_network_game_session : public c_network_channel_owner
{
public:
	bool channel_is_host_or_local(long channel_index);
	bool channel_is_trusted(long channel_index);
	bool channel_may_send(long channel_index, bool force);
	void channel_connection_changed(long channel_index, long remote_index, bool connected);
	long find_member_by_channel(long channel_index);

	void *out_of_band_sender;
	struct s_network_observer *observer;
	byte session_list[4];
	long owner_index;
	long session_kind;
	long network_type;
	long session_id_low;
	long session_id_high;
	byte has_session_key;
	byte session_key[16];
	byte unknown35[3];
	long key_index;
	long uses_local_addresses;
	/* The host's index is member_index. The leader can change lobby settings from another machine. */
	long member_index;
	long pending_host_index;
	bool has_membership_error;
	byte unknown49[3];
	long membership_version;
	long leader_index;
	long member_count;
	s_session_member members[16];
	long player_count;
	/* Member indices are consecutive. Player indices can have gaps, so each occupied slot has a bit. */
	dword player_mask;
	s_network_session_player players[16];
	long baseline_membership_version;
	byte data24e4[0x4974 - 0x24e4];
	byte unknown4974[4];
	long update_count;
	long mode_change_count;
	long type;
	long mode_start_time;
	long language;
	long privacy;
	long max_member_count;
	long max_player_count;
	byte has_listing_id;
	s_long_pair listing_id;
	byte leader_is_editing[3];
	long lobby_mode;
	bool is_countdown_active;
	byte unknown49a9[3];
	long countdown_time;
	long countdown_mode;
	long delay_start_time;
	byte delaying_player_id[12];
	byte is_end_requested;
	byte unknown49c5[3];
	long matchmaking_list_index;
	dword matchmaking_progress[7];
	bool has_round_id;
	byte unknown49e9[7];
	long round_id_low;
	long round_id_high;
	long lobby_status_code;
	bool is_matchmaking_stop_requested;
	byte has_roster_summary;
	byte unknown49fe[2];
	byte roster_summary[0x308];
	long campaign_id;
	long map_id;
	union
	{
		byte scenario_path_start;
		char string4d10[0x80];
	};
	byte unknown4d90[0x4da0 - 0x4d90];
	union
	{
		__int64 value4da0_pair;
		struct
		{
			long game_id_low;
			long game_id_high;
		};
	};
	long initial_random_state;
	long simulation_kind;
	byte multiplayer_rules[0x130];
	wchar_t replicated_name[32];
	byte has_game_roster;
	byte unknown4f21[3];
	s_unknown_108 game_machines;
	s_unknown_3648 game_players;
	short selected_difficulty;
	byte unknown5dd2[6];
	bool has_join_destination;
	byte unknown5dd9[3];
	dword join_destination[0x11];
	long voice_relay_index;
	byte unknown5e24[4];
	long baseline_parameters_version;
	byte data5e2c[0x72d8 - 0x5e2c];
	/* The host can move this machine to a new index when another member leaves. */
	long current_member;
	s_network_session_member_state member_states[16];
	/* The session state at offset 0x741c determines how to read the data that follows. */
	long state;
	union
	{
		bool is_leaving_after_handoff;
		long state_payload;
	};
	dword host_candidate_mask;
	long host_search_time;
	long selected_host_index;
	bool is_handoff_proposed;
	byte unknown7431[0x743c - 0x7431];
	bool is_handoff_committed;
	byte unknown743d[0x7618 - 0x743d];
	long membership_change_count;
	byte refused_players[0x34];
	long user_reset_count;
	long last_sync_reply_time;
	long last_sync_request_time;
	bool is_awaiting_mode_acks;
	byte unknown765d[3];
	long previous_mode;
	long mode_ack_start_time;
	s_network_session_reservation reservations[16];
	/* The listener at offset 0x78a8 handles join requests and receives departure notices. */
	class c_network_session_listener *listener;
	bool has_clock_offset;
	byte unknown78ad[3];
	long clock_offset_ticks;
	long creation_time;

	/* The map, roster and game ID are available only in a live session. */
	byte get_value_49c4();
	long get_value_49c8();
	byte *get_data_4a00();
	long get_value_5e20();
	bool get_values_4d08(long *a, long *b, byte **c);
	__int64 get_values_4da0();

	/* Only the host writes these settings directly. */
	bool set_value_4994(long value);
	bool set_values_4da0(long a, long b);
	bool clear_value_49c4();
	bool set_value_4da8(long value);
	bool set_data_4f24(const s_unknown_108 *a, const s_unknown_3648 *b);
	bool set_data_4999(const s_long_pair *data);
	bool set_value_5e20(long value);

	bool is_session_host();

	void leave(bool immediately);
};
#pragma pack(pop)

/* A member keeps the same 0x24-byte identity at the start of its record even if its index changes. */
struct s_session_member_identity
{
	dword words[9];
};

/* All session states share the storage that starts at offset 0x7420. */
#define SESSION_STATE_DATA_SIZE 0x1f8

/* The new state may use less space than the previous one, so the entire block starts clear. */
static inline void network_session_enter_state_with_data(c_network_game_session *session, long state, void const *data, long size)
{
	memset(&session->state_payload, 0, SESSION_STATE_DATA_SIZE);
	memcpy(&session->state_payload, data, size);
	session->state = state;
}

inline void network_session_leave(c_network_game_session *session, bool immediately)
{
	session->leave(immediately);
}
bool network_session_stop_countdown(c_network_game_session *session);
bool __stdcall network_session_delegate_leader(c_network_game_session *session, const s_session_member_identity *identity);
bool __stdcall network_session_boot_machine(c_network_game_session *session, const s_session_member_identity *identity);
bool network_session_parameters_set_value49a4(c_network_game_session *session, long value);
bool network_session_parameters_set_value49c4(c_network_game_session *session);
bool network_session_parameters_set_value4d08(c_network_game_session *session, long value4d08, long value4d0c, const char *string);
bool network_session_parameters_set_value49a1(c_network_game_session *session, const byte *value);
bool network_session_parameters_set_value5dd0(c_network_game_session *session, short value);
bool network_session_parameters_set_value498c(c_network_game_session *session, long value);
bool network_session_start_countdown(c_network_game_session *session, bool start, long countdown, long mode, const long *time);
void network_session_set_mode(c_network_game_session *session, long mode);
bool network_session_host_set_value49f8(c_network_game_session *session, long value);
bool network_session_get_key(c_network_game_session *session, s_session_id *id, byte *key, long *key_index, long *local);
struct s_parameters_part;
bool network_session_get_data5ddc(c_network_game_session *session, s_parameters_part *data);
bool network_session_host_set_data5ddc(c_network_game_session *session, const s_parameters_part *data);

#endif

/* The host sends lobby, matchmaking and game settings to the other machines.
   Start with s_session_parameters_snapshot, the settings that every machine keeps in full.
   s_message_parameters_update carries a full update or the groups that changed since a specified
   version. A flag marks each group present. A peer applies those groups to its own copy. */

#ifndef SESSION_PARAMETERS_UPDATE_H
#define SESSION_PARAMETERS_UPDATE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "matchmaking_progress.h"
#include "network_session_records.h"
#include "network_session_summary.h"
#include "saved_game_variant_types.h"
#include <stddef.h>

/* The bytes of an s_session_player from its name to its end. */
enum
{
	k_session_roster_player_properties_size = sizeof(s_session_player) - offsetof(s_session_player, name)
};

/* The settings in c_network_game_session from parameters_version on. The host keeps the previous
   snapshot as a baseline. A peer starts with its current snapshot and replaces the groups it receives. */
struct s_session_parameters_snapshot
{
	long version; /* Version of the session settings, or NONE while waiting for the first update. */
	/* Goes up by one at each change of mode. A peer's confirmation repeats it, so the host can tell
	   an old reply from a new one even if the mode is the same. */
	long mode_change_count;
	long mode; /* e_network_session_mode */
	long mode_start_time; /* Peers record local network time in ms on each mode update, even if the mode stays the same. */
	long language;
	long privacy; /* e_network_session_privacy */
	long max_member_count; /* Machines, each of which can have several players. */
	long max_player_count;

	byte has_listing_id;
	byte listing_id[sizeof(XNKID)];
	byte leader_is_editing;
	byte leader_is_editing_padding[0x2];
	long party_purpose; /* e_party_purpose */

	byte is_countdown_active;
	byte countdown_active_padding[0x3];
	long countdown_time; /* Seconds left. */
	long countdown_mode; /* e_countdown_delay */
	long countdown_time_at_delay; /* Seconds left when the delay began, or NONE. */
	byte delaying_player_id[sizeof(XUID)]; /* Only a player delay carries an identity. */
	byte is_end_requested;
	byte end_requested_padding[0x3];

	long hopper_index; /* The matchmaking playlist, which the code calls a hopper. NONE if none is selected. */
	s_matchmaking_progress progress;
	byte has_round_id; /* A round is one match registered with Xbox Live. The match host creates its ID. */
	byte round_id_padding[0x7];
	byte round_id[sizeof(__int64)];
	long lobby_status_code; /* e_matchmaking_status */
	byte is_matchmaking_stop_requested;
	byte has_roster_summary;
	byte roster_summary_padding[0x2];
	byte roster_summary[sizeof(s_session_summary)]; /* Includes players with reserved places who have yet to join. */

	long campaign_id;
	long map_id;
	char scenario_path[k_session_scenario_path_length];
	byte untransmitted_after_scenario_path[0x10];
	long game_id_low;
	long game_id_high;
	long initial_random_state; /* The seed from which every machine starts its random numbers. */
	long simulation_kind; /* e_session_simulation_kind */
	byte multiplayer_rules[k_game_variant_size]; /* s_game_variant */
	wchar_t replicated_name[k_session_replicated_name_length]; /* The game never requests a change to it or shows it. */

	byte has_game_roster;
	byte game_roster_padding[0x3];
	byte game_machines[sizeof(s_game_roster_machines)];
	byte game_players[sizeof(s_game_roster_players)];
	word selected_difficulty; /* NONE as a signed short for multiplayer. */
	byte untransmitted_after_difficulty[0x6];

	byte has_join_destination;
	byte join_destination_padding[0x3];
	byte join_destination[sizeof(s_session_join_destination)];
	long voice_relay_index; /* Member index, or NONE for no relay. */
	byte untransmitted_after_voice_relay[0x4];
};
CHECK_SIZE(s_session_parameters_snapshot, k_session_parameters_snapshot_size);
CHECK_OFFSET(s_session_parameters_snapshot, version, 0x0);
CHECK_OFFSET(s_session_parameters_snapshot, mode_change_count, 0x4);
CHECK_OFFSET(s_session_parameters_snapshot, mode, 0x8);
CHECK_OFFSET(s_session_parameters_snapshot, mode_start_time, 0xc);
CHECK_OFFSET(s_session_parameters_snapshot, language, 0x10);
CHECK_OFFSET(s_session_parameters_snapshot, privacy, 0x14);
CHECK_OFFSET(s_session_parameters_snapshot, max_member_count, 0x18);
CHECK_OFFSET(s_session_parameters_snapshot, max_player_count, 0x1c);
CHECK_OFFSET(s_session_parameters_snapshot, has_listing_id, 0x20);
CHECK_OFFSET(s_session_parameters_snapshot, listing_id, 0x21);
CHECK_OFFSET(s_session_parameters_snapshot, leader_is_editing, 0x29);
CHECK_OFFSET(s_session_parameters_snapshot, party_purpose, 0x2c);
CHECK_OFFSET(s_session_parameters_snapshot, is_countdown_active, 0x30);
CHECK_OFFSET(s_session_parameters_snapshot, countdown_time, 0x34);
CHECK_OFFSET(s_session_parameters_snapshot, countdown_mode, 0x38);
CHECK_OFFSET(s_session_parameters_snapshot, countdown_time_at_delay, 0x3c);
CHECK_OFFSET(s_session_parameters_snapshot, delaying_player_id, 0x40);
CHECK_OFFSET(s_session_parameters_snapshot, is_end_requested, 0x4c);
CHECK_OFFSET(s_session_parameters_snapshot, hopper_index, 0x50);
CHECK_OFFSET(s_session_parameters_snapshot, progress, 0x54);
CHECK_OFFSET(s_session_parameters_snapshot, has_round_id, 0x70);
CHECK_OFFSET(s_session_parameters_snapshot, round_id, 0x78);
CHECK_OFFSET(s_session_parameters_snapshot, lobby_status_code, 0x80);
CHECK_OFFSET(s_session_parameters_snapshot, is_matchmaking_stop_requested, 0x84);
CHECK_OFFSET(s_session_parameters_snapshot, has_roster_summary, 0x85);
CHECK_OFFSET(s_session_parameters_snapshot, roster_summary, 0x88);
CHECK_OFFSET(s_session_parameters_snapshot, campaign_id, 0x390);
CHECK_OFFSET(s_session_parameters_snapshot, map_id, 0x394);
CHECK_OFFSET(s_session_parameters_snapshot, scenario_path, 0x398);
CHECK_OFFSET(s_session_parameters_snapshot, game_id_low, 0x428);
CHECK_OFFSET(s_session_parameters_snapshot, game_id_high, 0x42c);
CHECK_OFFSET(s_session_parameters_snapshot, initial_random_state, 0x430);
CHECK_OFFSET(s_session_parameters_snapshot, simulation_kind, 0x434);
CHECK_OFFSET(s_session_parameters_snapshot, multiplayer_rules, 0x438);
CHECK_OFFSET(s_session_parameters_snapshot, replicated_name, 0x568);
CHECK_OFFSET(s_session_parameters_snapshot, has_game_roster, 0x5a8);
CHECK_OFFSET(s_session_parameters_snapshot, game_machines, 0x5ac);
CHECK_OFFSET(s_session_parameters_snapshot, game_players, 0x618);
CHECK_OFFSET(s_session_parameters_snapshot, selected_difficulty, 0x1458);
CHECK_OFFSET(s_session_parameters_snapshot, has_join_destination, 0x1460);
CHECK_OFFSET(s_session_parameters_snapshot, join_destination, 0x1464);
CHECK_OFFSET(s_session_parameters_snapshot, voice_relay_index, 0x14a8);

/* One player in the host's game roster, laid out like s_session_player. Departed players keep
   their identity and properties. For a departed player, the receiver skips the address
   and sets both control indices to NONE. */
struct s_message_parameters_update_player
{
	bool is_present;
	bool has_left;
	short local_user_index;
	dword controller_index;
	byte address[sizeof(s_machine_address)];
	byte user_identity[sizeof(XUID)];
	byte player_properties_padding[2];
	/* Name through loadouts. The codec skips the loadouts. */
	byte player_properties[k_session_roster_player_properties_size];
};
CHECK_SIZE(s_message_parameters_update_player, 0xe4);

/* What the host sends: the settings of s_session_parameters_snapshot under the same names, in groups with a flag
   each. The host sends only groups marked present. For optional values such as a listing ID,
   a clear first flag leaves the old value alone. Otherwise the second flag tells the receiver
   whether to install the new value or mark it absent. An absent listing ID can retain its old bytes.
   NONE clears the playlist or voice relay. The codec reads bool flags.
   The session compares and copies them as bytes. */
struct s_message_parameters_update
{
	s_message_header header;
	long update_version; /* Version of the session settings. */
	long base_version; /* Required local version, or NONE for a full update. */
	union
	{
		bool has_mode_update;
		byte has_mode_update_byte;
	};
	union
	{
		bool requires_mode_acknowledgement;
		byte requires_mode_acknowledgement_byte;
	};
	byte mode_padding[2];
	long mode; /* e_network_session_mode */
	long mode_change_count; /* Number of mode changes so far. The confirmation repeats it, even for the same mode. */

	union
	{
		bool has_language;
		byte has_language_byte;
	};
	byte language_padding[3];
	long language;
	union
	{
		bool has_privacy;
		byte has_privacy_byte;
	};
	byte privacy_padding[3];
	long privacy; /* e_network_session_privacy */
	union
	{
		bool has_capacity_limits;
		byte has_capacity_limits_byte;
	};
	byte max_member_count_padding[3];
	long max_member_count; /* Machine and player limits each range from 1 to 16. */
	long max_player_count;
	union
	{
		bool has_listing_update;
		byte has_listing_update_byte;
	};
	union
	{
		bool has_listing_id;
		byte has_listing_id_byte;
	};
	byte listing_id[sizeof(XNKID)];
	union
	{
		bool has_party_purpose;
		byte has_party_purpose_byte;
	};
	byte party_purpose_padding;
	long party_purpose; /* e_party_purpose */
	union
	{
		bool has_end_request_update;
		byte has_end_request_update_byte;
	};
	union
	{
		bool is_end_requested;
		byte is_end_requested_byte;
	};

	union
	{
		bool has_hopper_update;
		byte has_hopper_update_byte;
	};
	byte hopper_index_padding;
	long hopper_index; /* NONE clears the selection. */
	union
	{
		bool has_stop_request_update;
		byte has_stop_request_update_byte;
	};
	union
	{
		bool is_matchmaking_stop_requested;
		byte is_matchmaking_stop_requested_byte;
	};
	union
	{
		bool has_matchmaking_progress;
		byte has_matchmaking_progress_byte;
	};
	byte progress_padding;
	union
	{
		s_matchmaking_progress progress;
		struct
		{
			long progress_kind;
			long search_step;
			long maximum_search_step;
			long valid_result_count; /* The query counts valid sessions, including those seen before. */
			long public_player_count; /* Filled public slots in those sessions. */
			long remaining_gather_time; /* Seconds left to gather players. */
			long remaining_start_time; /* The playlist's remaining start delay is limited to 0-1023 seconds. */
		};
	};
	union
	{
		bool has_lobby_status_update;
		byte has_lobby_status_update_byte;
	};
	byte lobby_status_code_padding[3];
	long lobby_status_code; /* e_matchmaking_status: how matchmaking goes or why it ended */
	union
	{
		bool has_round_update;
		byte has_round_update_byte;
	};
	union
	{
		bool has_round_id;
		byte has_round_id_byte;
	};
	byte round_id_padding[6];
	byte round_id[sizeof(__int64)];
	union
	{
		bool has_summary_update;
		byte has_summary_update_byte;
	};
	union
	{
		bool has_roster_summary;
		byte has_roster_summary_byte;
	};
	byte roster_summary_padding[2];
	byte roster_summary[sizeof(s_session_summary)];

	union
	{
		bool has_map_update;
		byte has_map_update_byte;
	};
	byte campaign_id_padding[3];
	long campaign_id; /* NONE for multiplayer. */
	long map_id; /* NONE if no map is selected. */
	union
	{
		byte scenario_path[k_session_scenario_path_length];
		char scenario_text[k_session_scenario_path_length];
	};
	union
	{
		bool has_game_id;
		byte has_game_id_byte;
	};
	byte game_id_padding[7];
	byte game_id[sizeof(__int64)];
	union
	{
		bool has_initial_random_state;
		byte has_initial_random_state_byte;
	};
	byte initial_random_state_padding[3];
	long initial_random_state;
	union
	{
		bool has_simulation_kind;
		byte has_simulation_kind_byte;
	};
	byte simulation_kind_padding[3];
	long simulation_kind; /* e_session_simulation_kind */
	union
	{
		bool has_multiplayer_rules;
		byte has_multiplayer_rules_byte;
	};
	byte multiplayer_rules_padding[3];
	byte multiplayer_rules[k_game_variant_size];
	union
	{
		bool has_name;
		byte has_name_byte;
	};
	byte replicated_name_padding;
	union
	{
		word replicated_name[k_session_replicated_name_length];
		wchar_t name_text[k_session_replicated_name_length];
	};

	union
	{
		bool has_roster_update;
		byte has_roster_update_byte;
	};
	union
	{
		bool has_game_roster;
		byte has_game_roster_byte;
	};
	union
	{
		byte game_machines[sizeof(s_game_roster_machines)];
		struct
		{
			dword game_machine_mask; /* Set bits select machine addresses, low slot first. */
			byte addresses[MAXIMUM_PLAYERS_PER_SESSION][sizeof(s_machine_address)];
			/* Space for the local machine flag, address and trailing byte in s_game_options.
			   Each machine supplies its own flag and address when it starts the game. */
			byte local_machine_fields[offsetof(s_game_options, players) -
				offsetof(s_game_options, local_machine_valid)];
		};
	};
	s_message_parameters_update_player game_players[MAXIMUM_PLAYERS_PER_SESSION];

	union
	{
		bool has_editing_status;
		byte has_editing_status_byte;
	};
	union
	{
		bool leader_is_editing;
		byte leader_is_editing_byte;
	};
	union
	{
		bool has_difficulty_update;
		byte has_difficulty_update_byte;
	};
	byte selected_difficulty_padding;
	union
	{
		short selected_difficulty;
		word selected_difficulty_bits;
	};
	union
	{
		bool has_countdown_update;
		byte has_countdown_update_byte;
	};
	union
	{
		bool is_countdown_active;
		byte is_countdown_active_byte;
	};
	long countdown_time;
	long countdown_mode; /* e_countdown_delay */
	long countdown_time_at_delay; /* Countdown seconds at the start of the delay, or NONE. */
	byte delaying_player_id[sizeof(XUID)]; /* Only a player delay carries an identity. */

	union
	{
		bool has_destination_update;
		byte has_destination_update_byte;
	};
	union
	{
		bool has_join_destination;
		byte has_join_destination_byte;
	};
	byte join_destination_padding[2];
	union
	{
		s_session_join_destination join_destination;
		byte join_destination_bytes[sizeof(s_session_join_destination)];
	};
	union
	{
		bool has_voice_relay_update;
		byte has_voice_relay_update_byte;
	};
	byte voice_relay_index_padding[3];
	long voice_relay_index; /* NONE clears the relay. */
	byte trailing_padding[4];
};
CHECK_SIZE(s_message_parameters_update, 0x14d8);
CHECK_OFFSET(s_message_parameters_update, update_version, 0x8);
CHECK_OFFSET(s_message_parameters_update, base_version, 0xc);
CHECK_OFFSET(s_message_parameters_update, has_mode_update_byte, 0x10);
CHECK_OFFSET(s_message_parameters_update, requires_mode_acknowledgement_byte, 0x11);
CHECK_OFFSET(s_message_parameters_update, mode, 0x14);
CHECK_OFFSET(s_message_parameters_update, mode_change_count, 0x18);
CHECK_OFFSET(s_message_parameters_update, has_language_byte, 0x1c);
CHECK_OFFSET(s_message_parameters_update, language, 0x20);
CHECK_OFFSET(s_message_parameters_update, has_privacy_byte, 0x24);
CHECK_OFFSET(s_message_parameters_update, privacy, 0x28);
CHECK_OFFSET(s_message_parameters_update, has_capacity_limits_byte, 0x2c);
CHECK_OFFSET(s_message_parameters_update, max_member_count, 0x30);
CHECK_OFFSET(s_message_parameters_update, max_player_count, 0x34);
CHECK_OFFSET(s_message_parameters_update, has_listing_update_byte, 0x38);
CHECK_OFFSET(s_message_parameters_update, has_listing_id_byte, 0x39);
CHECK_OFFSET(s_message_parameters_update, listing_id, 0x3a);
CHECK_OFFSET(s_message_parameters_update, has_party_purpose_byte, 0x42);
CHECK_OFFSET(s_message_parameters_update, party_purpose, 0x44);
CHECK_OFFSET(s_message_parameters_update, has_end_request_update_byte, 0x48);
CHECK_OFFSET(s_message_parameters_update, is_end_requested_byte, 0x49);
CHECK_OFFSET(s_message_parameters_update, has_hopper_update_byte, 0x4a);
CHECK_OFFSET(s_message_parameters_update, hopper_index, 0x4c);
CHECK_OFFSET(s_message_parameters_update, has_stop_request_update_byte, 0x50);
CHECK_OFFSET(s_message_parameters_update, is_matchmaking_stop_requested_byte, 0x51);
CHECK_OFFSET(s_message_parameters_update, has_matchmaking_progress_byte, 0x52);
CHECK_OFFSET(s_message_parameters_update, progress, 0x54);
CHECK_OFFSET(s_message_parameters_update, has_lobby_status_update_byte, 0x70);
CHECK_OFFSET(s_message_parameters_update, lobby_status_code, 0x74);
CHECK_OFFSET(s_message_parameters_update, has_round_update_byte, 0x78);
CHECK_OFFSET(s_message_parameters_update, has_round_id_byte, 0x79);
CHECK_OFFSET(s_message_parameters_update, round_id, 0x80);
CHECK_OFFSET(s_message_parameters_update, has_summary_update_byte, 0x88);
CHECK_OFFSET(s_message_parameters_update, has_roster_summary_byte, 0x89);
CHECK_OFFSET(s_message_parameters_update, roster_summary, 0x8c);
CHECK_OFFSET(s_message_parameters_update, has_map_update_byte, 0x394);
CHECK_OFFSET(s_message_parameters_update, campaign_id, 0x398);
CHECK_OFFSET(s_message_parameters_update, map_id, 0x39c);
CHECK_OFFSET(s_message_parameters_update, scenario_text, 0x3a0);
CHECK_OFFSET(s_message_parameters_update, has_game_id_byte, 0x420);
CHECK_OFFSET(s_message_parameters_update, game_id, 0x428);
CHECK_OFFSET(s_message_parameters_update, has_initial_random_state_byte, 0x430);
CHECK_OFFSET(s_message_parameters_update, initial_random_state, 0x434);
CHECK_OFFSET(s_message_parameters_update, has_simulation_kind_byte, 0x438);
CHECK_OFFSET(s_message_parameters_update, simulation_kind, 0x43c);
CHECK_OFFSET(s_message_parameters_update, has_multiplayer_rules_byte, 0x440);
CHECK_OFFSET(s_message_parameters_update, multiplayer_rules, 0x444);
CHECK_OFFSET(s_message_parameters_update, has_name_byte, 0x574);
CHECK_OFFSET(s_message_parameters_update, name_text, 0x576);
CHECK_OFFSET(s_message_parameters_update, has_roster_update_byte, 0x5b6);
CHECK_OFFSET(s_message_parameters_update, has_game_roster_byte, 0x5b7);
CHECK_OFFSET(s_message_parameters_update, game_machines, 0x5b8);
CHECK_OFFSET(s_message_parameters_update, game_players, 0x624);
CHECK_OFFSET(s_message_parameters_update, has_editing_status_byte, 0x1464);
CHECK_OFFSET(s_message_parameters_update, leader_is_editing_byte, 0x1465);
CHECK_OFFSET(s_message_parameters_update, has_difficulty_update_byte, 0x1466);
CHECK_OFFSET(s_message_parameters_update, selected_difficulty_bits, 0x1468);
CHECK_OFFSET(s_message_parameters_update, has_countdown_update_byte, 0x146a);
CHECK_OFFSET(s_message_parameters_update, is_countdown_active_byte, 0x146b);
CHECK_OFFSET(s_message_parameters_update, countdown_time, 0x146c);
CHECK_OFFSET(s_message_parameters_update, countdown_mode, 0x1470);
CHECK_OFFSET(s_message_parameters_update, countdown_time_at_delay, 0x1474);
CHECK_OFFSET(s_message_parameters_update, delaying_player_id, 0x1478);
CHECK_OFFSET(s_message_parameters_update, has_destination_update_byte, 0x1484);
CHECK_OFFSET(s_message_parameters_update, has_join_destination_byte, 0x1485);
CHECK_OFFSET(s_message_parameters_update, join_destination_bytes, 0x1488);
CHECK_OFFSET(s_message_parameters_update, has_voice_relay_update_byte, 0x14cc);
CHECK_OFFSET(s_message_parameters_update, voice_relay_index, 0x14d0);
CHECK_OFFSET(s_message_parameters_update, game_machine_mask, 0x5b8);
CHECK_OFFSET(s_message_parameters_update, join_destination, 0x1488);

#endif

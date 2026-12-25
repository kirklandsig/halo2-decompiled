#ifndef SESSION_PARAMETERS_UPDATE_H
#define SESSION_PARAMETERS_UPDATE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "session_property_value.h"
#include "network_session_records.h"
#include <stddef.h>

struct s_session_parameters_snapshot
{
	long update_count;
	long mode_change_count;
	long mode;
	long mode_start_time;
	long language;
	long privacy;
	long max_member_count;
	long max_player_count;
	byte has_listing_id;
	byte listing_id[8];
	byte leader_is_editing;
	byte unknown2a[0x2];
	long lobby_mode;
	byte is_countdown_active;
	byte unknown31[0x3];
	long countdown_time;
	long countdown_mode;
	long delay_start_time;
	byte delaying_player_id[12];
	byte is_end_requested;
	byte unknown4d[0x3];
	long matchmaking_list_index;
	s_session_property_value progress;
	byte has_round_id;
	byte unknown71[0x7];
	byte round_id[8];
	long lobby_status_code;
	byte is_matchmaking_stop_requested;
	byte has_roster_summary;
	byte unknown86[0x2];
	byte roster_summary[0x308];
	long campaign_id;
	long map_id;
	char scenario_path[0x80];
	byte unknown418[0x10];
	long game_id_low;
	long game_id_high;
	long initial_random_state;
	long simulation_kind;
	byte multiplayer_rules[0x130];
	wchar_t replicated_name[32];
	byte has_game_roster;
	byte unknown5a9[0x3];
	byte game_machines[0x6c];
	byte game_players[0xe40];
	word selected_difficulty;
	byte unknown145a[0x6];
	byte has_join_destination;
	byte unknown1461[0x3];
	byte join_destination[0x44];
	long voice_relay_index;
	byte unknown14ac[0x4];
};
CHECK_SIZE(s_session_parameters_snapshot, 0x14b0);
CHECK_OFFSET(s_session_parameters_snapshot, update_count, 0x0);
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
CHECK_OFFSET(s_session_parameters_snapshot, lobby_mode, 0x2c);
CHECK_OFFSET(s_session_parameters_snapshot, is_countdown_active, 0x30);
CHECK_OFFSET(s_session_parameters_snapshot, countdown_time, 0x34);
CHECK_OFFSET(s_session_parameters_snapshot, countdown_mode, 0x38);
CHECK_OFFSET(s_session_parameters_snapshot, delay_start_time, 0x3c);
CHECK_OFFSET(s_session_parameters_snapshot, delaying_player_id, 0x40);
CHECK_OFFSET(s_session_parameters_snapshot, is_end_requested, 0x4c);
CHECK_OFFSET(s_session_parameters_snapshot, matchmaking_list_index, 0x50);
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

/* The game roster has 16 entries of 0xe4 bytes each, starting at offset 0x624 in the update.
   Entries for departed players retain their identity and properties but omit the address and controls. */
struct s_message_parameters_update_player
{
	bool is_present;
	bool has_left;
	short local_user_index;
	dword controller_index;
	byte address[6];
	byte user_identity[12];
	byte unknown1a[2];
	byte player_properties[0xc8];
};
CHECK_SIZE(s_message_parameters_update_player, 0xe4);

/* The host sends only the parameter groups marked present in the update. The codec
   uses bool flags. The host copies the same flags as bytes when comparing and applying snapshots. */
struct s_message_parameters_update
{
	s_message_header header;
	long update_count;
	long baseline_update_count;
	union { bool has_mode_update; byte has_mode_update_byte; };
	union { bool requires_mode_acknowledgement; byte requires_mode_acknowledgement_byte; };
	byte unknown12[2];
	long session_mode;
	long mode_change_count;
	union { bool has_language; byte has_language_byte; };
	byte unknown1d[3];
	long language;
	union { bool has_privacy; byte has_privacy_byte; };
	byte unknown25[3];
	long privacy;
	union { bool has_capacity_limits; byte has_capacity_limits_byte; };
	byte unknown2d[3];
	long maximum_member_count;
	long player_capacity;
	union { bool has_listing_update; byte has_listing_update_byte; };
	union { bool has_listing_id; byte has_listing_id_byte; };
	byte listing_id[8];
	union { bool has_lobby_mode; byte has_lobby_mode_byte; };
	byte unknown43;
	long lobby_mode;
	union { bool has_end_request_update; byte has_end_request_update_byte; };
	union { bool game_end_requested; byte game_end_requested_byte; };
	union { bool has_hopper_update; byte has_hopper_update_byte; };
	byte unknown4b;
	long hopper_index;
	union { bool has_stop_request_update; byte has_stop_request_update_byte; };
	union { bool matchmaking_stop_requested; byte matchmaking_stop_requested_byte; };
	union { bool has_matchmaking_progress; byte has_matchmaking_progress_byte; };
	byte unknown53;
	union
	{
		s_session_property_value progress;
		struct
		{
			long progress_kind;
			long search_step;
			long search_step_limit;
			long search_result_count;
			long filled_public_slot_count;
			long gathering_time;
			long start_delay_time;
		};
	};
	union { bool has_matchmaking_result; byte has_matchmaking_result_byte; };
	byte unknown71[3];
	long lobby_status;
	union { bool has_round_update; byte has_round_update_byte; };
	union { bool has_round_id; byte has_round_id_byte; };
	byte unknown7a[6];
	byte round_id[8];
	union { bool has_summary_update; byte has_summary_update_byte; };
	union { bool has_summary; byte has_summary_byte; };
	byte unknown8a[2];
	byte session_summary[0x308];
	union { bool has_map_update; byte has_map_update_byte; };
	byte unknown395[3];
	long campaign_id;
	long map_id;
	union { byte scenario_path[0x80]; char scenario_text[0x80]; };
	union { bool has_game_id; byte has_game_id_byte; };
	byte unknown421[7];
	byte game_id[8];
	union { bool has_random_seed; byte has_random_seed_byte; };
	byte unknown431[3];
	long initial_random_seed;
	union { bool has_simulation_kind; byte has_simulation_kind_byte; };
	byte unknown439[3];
	long simulation_kind;
	union { bool has_game_variant; byte has_game_variant_byte; };
	byte unknown441[3];
	byte game_variant[0x130];
	union { bool has_name; byte has_name_byte; };
	byte unknown575;
	union { word replicated_name[32]; wchar_t name_text[32]; };
	union { bool has_roster_update; byte has_roster_update_byte; };
	union { bool has_game_roster; byte has_game_roster_byte; };
	union
	{
		byte game_machines[0x6c];
		struct
		{
			dword game_machine_mask;
			byte addresses[16][6];
			byte unknown61c[8];
		};
	};
	s_message_parameters_update_player entries[16];
	union { bool has_editing_status; byte has_editing_status_byte; };
	union { bool leader_is_editing; byte leader_is_editing_byte; };
	union { bool has_difficulty_update; byte has_difficulty_update_byte; };
	byte unknown1467;
	union { short difficulty_index; word difficulty_bits; };
	union { bool has_countdown_update; byte has_countdown_update_byte; };
	union { bool countdown_active; byte countdown_active_byte; };
	long countdown_seconds;
	long countdown_mode;
	long countdown_delay_time;
	byte delaying_player_id[12];
	union { bool has_destination_update; byte has_destination_update_byte; };
	union { bool has_destination; byte has_destination_byte; };
	byte unknown1486[2];
	union { s_session_join_destination destination; byte destination_bytes[0x44]; };
	union { bool has_voice_relay_update; byte has_voice_relay_update_byte; };
	byte unknown14cd[3];
	long voice_relay_member_index;
	byte unknown14d4[4];
};
CHECK_SIZE(s_message_parameters_update, 0x14d8);
CHECK_OFFSET(s_message_parameters_update, update_count, 0x8);
CHECK_OFFSET(s_message_parameters_update, baseline_update_count, 0xc);
CHECK_OFFSET(s_message_parameters_update, has_mode_update_byte, 0x10);
CHECK_OFFSET(s_message_parameters_update, requires_mode_acknowledgement_byte, 0x11);
CHECK_OFFSET(s_message_parameters_update, session_mode, 0x14);
CHECK_OFFSET(s_message_parameters_update, mode_change_count, 0x18);
CHECK_OFFSET(s_message_parameters_update, has_language_byte, 0x1c);
CHECK_OFFSET(s_message_parameters_update, language, 0x20);
CHECK_OFFSET(s_message_parameters_update, has_privacy_byte, 0x24);
CHECK_OFFSET(s_message_parameters_update, privacy, 0x28);
CHECK_OFFSET(s_message_parameters_update, has_capacity_limits_byte, 0x2c);
CHECK_OFFSET(s_message_parameters_update, maximum_member_count, 0x30);
CHECK_OFFSET(s_message_parameters_update, player_capacity, 0x34);
CHECK_OFFSET(s_message_parameters_update, has_listing_update_byte, 0x38);
CHECK_OFFSET(s_message_parameters_update, has_listing_id_byte, 0x39);
CHECK_OFFSET(s_message_parameters_update, listing_id, 0x3a);
CHECK_OFFSET(s_message_parameters_update, has_lobby_mode_byte, 0x42);
CHECK_OFFSET(s_message_parameters_update, lobby_mode, 0x44);
CHECK_OFFSET(s_message_parameters_update, has_end_request_update_byte, 0x48);
CHECK_OFFSET(s_message_parameters_update, game_end_requested_byte, 0x49);
CHECK_OFFSET(s_message_parameters_update, has_hopper_update_byte, 0x4a);
CHECK_OFFSET(s_message_parameters_update, hopper_index, 0x4c);
CHECK_OFFSET(s_message_parameters_update, has_stop_request_update_byte, 0x50);
CHECK_OFFSET(s_message_parameters_update, matchmaking_stop_requested_byte, 0x51);
CHECK_OFFSET(s_message_parameters_update, has_matchmaking_progress_byte, 0x52);
CHECK_OFFSET(s_message_parameters_update, progress, 0x54);
CHECK_OFFSET(s_message_parameters_update, has_matchmaking_result_byte, 0x70);
CHECK_OFFSET(s_message_parameters_update, lobby_status, 0x74);
CHECK_OFFSET(s_message_parameters_update, has_round_update_byte, 0x78);
CHECK_OFFSET(s_message_parameters_update, has_round_id_byte, 0x79);
CHECK_OFFSET(s_message_parameters_update, round_id, 0x80);
CHECK_OFFSET(s_message_parameters_update, has_summary_update_byte, 0x88);
CHECK_OFFSET(s_message_parameters_update, has_summary_byte, 0x89);
CHECK_OFFSET(s_message_parameters_update, session_summary, 0x8c);
CHECK_OFFSET(s_message_parameters_update, has_map_update_byte, 0x394);
CHECK_OFFSET(s_message_parameters_update, campaign_id, 0x398);
CHECK_OFFSET(s_message_parameters_update, map_id, 0x39c);
CHECK_OFFSET(s_message_parameters_update, scenario_text, 0x3a0);
CHECK_OFFSET(s_message_parameters_update, has_game_id_byte, 0x420);
CHECK_OFFSET(s_message_parameters_update, game_id, 0x428);
CHECK_OFFSET(s_message_parameters_update, has_random_seed_byte, 0x430);
CHECK_OFFSET(s_message_parameters_update, initial_random_seed, 0x434);
CHECK_OFFSET(s_message_parameters_update, has_simulation_kind_byte, 0x438);
CHECK_OFFSET(s_message_parameters_update, simulation_kind, 0x43c);
CHECK_OFFSET(s_message_parameters_update, has_game_variant_byte, 0x440);
CHECK_OFFSET(s_message_parameters_update, game_variant, 0x444);
CHECK_OFFSET(s_message_parameters_update, has_name_byte, 0x574);
CHECK_OFFSET(s_message_parameters_update, name_text, 0x576);
CHECK_OFFSET(s_message_parameters_update, has_roster_update_byte, 0x5b6);
CHECK_OFFSET(s_message_parameters_update, has_game_roster_byte, 0x5b7);
CHECK_OFFSET(s_message_parameters_update, game_machines, 0x5b8);
CHECK_OFFSET(s_message_parameters_update, entries, 0x624);
CHECK_OFFSET(s_message_parameters_update, has_editing_status_byte, 0x1464);
CHECK_OFFSET(s_message_parameters_update, leader_is_editing_byte, 0x1465);
CHECK_OFFSET(s_message_parameters_update, has_difficulty_update_byte, 0x1466);
CHECK_OFFSET(s_message_parameters_update, difficulty_bits, 0x1468);
CHECK_OFFSET(s_message_parameters_update, has_countdown_update_byte, 0x146a);
CHECK_OFFSET(s_message_parameters_update, countdown_active_byte, 0x146b);
CHECK_OFFSET(s_message_parameters_update, countdown_seconds, 0x146c);
CHECK_OFFSET(s_message_parameters_update, countdown_mode, 0x1470);
CHECK_OFFSET(s_message_parameters_update, countdown_delay_time, 0x1474);
CHECK_OFFSET(s_message_parameters_update, delaying_player_id, 0x1478);
CHECK_OFFSET(s_message_parameters_update, has_destination_update_byte, 0x1484);
CHECK_OFFSET(s_message_parameters_update, has_destination_byte, 0x1485);
CHECK_OFFSET(s_message_parameters_update, destination_bytes, 0x1488);
CHECK_OFFSET(s_message_parameters_update, has_voice_relay_update_byte, 0x14cc);
CHECK_OFFSET(s_message_parameters_update, voice_relay_member_index, 0x14d0);
CHECK_OFFSET(s_message_parameters_update, game_machine_mask, 0x5b8);
CHECK_OFFSET(s_message_parameters_update, destination, 0x1488);

#endif

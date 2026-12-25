#ifndef PLAYER_DATUM_H
#define PLAYER_DATUM_H

#include "machine_address.h"
#include <stddef.h>

/* The settings a player brings into the game (0x90 bytes). */
struct s_player_settings_block
{
	byte unknown00[0x44];
	char representation_index;
	byte unknown45[0x7c - 0x45];
	char team_index;
	char handicap;
	char active_hopper_level;
	char highest_hopper_level;
	byte unknown80;
	char playlist_access_level;
	byte unknown82[2];
	long rated_playlist_index;
	short adjusted_skill_level;
	short hopper_skill_level;
	long rating_points;
};
typedef char assert_player_settings_block_size[(sizeof(s_player_settings_block) == 0x90) ? 1 : -1];
typedef char assert_player_settings_block_team_index[(offsetof(s_player_settings_block, team_index) == 0x7c) ? 1 : -1];

#pragma pack(push, 1)
union u_player_emblem
{
	dword bits;
	long value;
};
#pragma pack(pop)
typedef char assert_player_emblem_size[(sizeof(u_player_emblem) == 4) ? 1 : -1];

/* A player record (0x21c bytes). */
struct s_player_datum
{
	short identifier;
	union
	{
		struct
		{
			word connected : 1;
			word has_left : 1;
			word unknown : 14;
		} connection;
		struct { byte flags, flags_high; };
		struct
		{
			word : 3;
			word is_initial_spawn : 1;
			word : 5;
			word has_requested_boot : 1;
			word can_request_boot : 1;
			word : 5;
		};
		word flags_word;
	};
	dword key[3];
	long leave_time;
	s_machine_address machine_address;
	/* the player's machine, and the user and controller it plays with there */
	short machine_index;
	short machine_user_index;
	byte unknown1e[2];
	long machine_controller_index;
	union { long controller_index; short controller_index_low; };
	short user_index;
	short cluster_index;
	long unit_index;
	long previous_unit_index;
	long kept_unit_index;
	dword latched_buttons;
	word latched_flags;
	byte outside_world_ticks;
	union { char melee_ticks; signed char signed_melee_ticks; byte melee_ticks_byte; };
	union { char secondary_melee_ticks; signed char signed_secondary_melee_ticks; byte secondary_melee_ticks_byte; };
	byte unknown41[3];
	union
	{
		s_player_settings_block settings;
		struct
		{
			byte unknown44[0xc0 - 0x44];
			union { char team; signed char signed_team; byte team_byte; };
			char handicap;
		};
		struct
		{
			byte unknown44_emblem[0x89 - 0x44];
			u_player_emblem emblem;
		};
	};
	s_player_settings_block submitted_settings;
	long respawn_ticks;
	byte unknown168[4];
	long death_warning_ticks;
	long respawn_time;
	long last_shot_target_index;
	long last_shot_target_time;
	short sprint_ticks;
	short sprint_rest_ticks;
	short vehicle_entry_ban_ticks;
	byte unknown182[2];
	long latched_object_index;
	short latched_node_index;
	byte unknown18a[2];
	long latched_ticks;
	long unknown190;
	long spawn_protection_ticks;
	long effect_timers;
	real speed_scale;
	long unknown1a0;
	short unknown1a4;
	byte unknown1a6;
	byte unknown1a7;
	char alive_ticks;
	byte unknown1a9[7];
	long last_betrayer_index;
	byte unknown1b4[0x1c4 - 0x1b4];
	short unknown1c4;
	byte unknown1c6[0x218 - 0x1c6];
	short spawn_count;
	byte unknown21a[2];
};
typedef char assert_player_datum_size[(sizeof(s_player_datum) == 0x21c) ? 1 : -1];
typedef char assert_player_datum_identifier[(offsetof(s_player_datum, identifier) == 0x0) ? 1 : -1];
typedef char assert_player_datum_flags[(offsetof(s_player_datum, flags) == 0x2) ? 1 : -1];
typedef char assert_player_datum_flags_word[(offsetof(s_player_datum, flags_word) == 0x2) ? 1 : -1];
typedef char assert_player_datum_flags_high[(offsetof(s_player_datum, flags_high) == 0x3) ? 1 : -1];
typedef char assert_player_datum_leave_time[(offsetof(s_player_datum, leave_time) == 0x10) ? 1 : -1];
typedef char assert_player_datum_machine_address[(offsetof(s_player_datum, machine_address) == 0x14) ? 1 : -1];
typedef char assert_player_datum_machine_index[(offsetof(s_player_datum, machine_index) == 0x1a) ? 1 : -1];
typedef char assert_player_datum_machine_user_index[(offsetof(s_player_datum, machine_user_index) == 0x1c) ? 1 : -1];
typedef char assert_player_datum_machine_controller_index[(offsetof(s_player_datum, machine_controller_index) == 0x20) ? 1 : -1];
typedef char assert_player_datum_controller_index[(offsetof(s_player_datum, controller_index) == 0x24) ? 1 : -1];
typedef char assert_player_datum_controller_index_low[(offsetof(s_player_datum, controller_index_low) == 0x24) ? 1 : -1];
typedef char assert_player_datum_user_index[(offsetof(s_player_datum, user_index) == 0x28) ? 1 : -1];
typedef char assert_player_datum_cluster_index[(offsetof(s_player_datum, cluster_index) == 0x2a) ? 1 : -1];
typedef char assert_player_datum_unit_index[(offsetof(s_player_datum, unit_index) == 0x2c) ? 1 : -1];
typedef char assert_player_datum_previous_unit_index[(offsetof(s_player_datum, previous_unit_index) == 0x30) ? 1 : -1];
typedef char assert_player_datum_kept_unit_index[(offsetof(s_player_datum, kept_unit_index) == 0x34) ? 1 : -1];
typedef char assert_player_datum_outside_world_ticks[(offsetof(s_player_datum, outside_world_ticks) == 0x3e) ? 1 : -1];
typedef char assert_player_datum_signed_melee_ticks[(offsetof(s_player_datum, signed_melee_ticks) == 0x3f) ? 1 : -1];
typedef char assert_player_datum_signed_secondary_melee_ticks[(offsetof(s_player_datum, signed_secondary_melee_ticks) == 0x40) ? 1 : -1];
typedef char assert_player_datum_melee_ticks_byte[(offsetof(s_player_datum, melee_ticks_byte) == 0x3f) ? 1 : -1];
typedef char assert_player_datum_secondary_melee_ticks_byte[(offsetof(s_player_datum, secondary_melee_ticks_byte) == 0x40) ? 1 : -1];
typedef char assert_player_datum_settings[(offsetof(s_player_datum, settings) == 0x44) ? 1 : -1];
typedef char assert_player_datum_emblem_bits[(offsetof(s_player_datum, emblem.bits) == 0x89) ? 1 : -1];
typedef char assert_player_datum_emblem_value[(offsetof(s_player_datum, emblem.value) == 0x89) ? 1 : -1];
typedef char assert_player_datum_team[(offsetof(s_player_datum, team) == 0xc0) ? 1 : -1];
typedef char assert_player_datum_signed_team[(offsetof(s_player_datum, signed_team) == 0xc0) ? 1 : -1];
typedef char assert_player_datum_team_byte[(offsetof(s_player_datum, team_byte) == 0xc0) ? 1 : -1];
typedef char assert_player_datum_handicap[(offsetof(s_player_datum, handicap) == 0xc1) ? 1 : -1];
typedef char assert_player_datum_submitted_settings[(offsetof(s_player_datum, submitted_settings) == 0xd4) ? 1 : -1];
typedef char assert_player_datum_respawn_ticks[(offsetof(s_player_datum, respawn_ticks) == 0x164) ? 1 : -1];
typedef char assert_player_datum_death_warning_ticks[(offsetof(s_player_datum, death_warning_ticks) == 0x16c) ? 1 : -1];
typedef char assert_player_datum_respawn_time[(offsetof(s_player_datum, respawn_time) == 0x170) ? 1 : -1];
typedef char assert_player_datum_last_shot_target_index[(offsetof(s_player_datum, last_shot_target_index) == 0x174) ? 1 : -1];
typedef char assert_player_datum_last_shot_target_time[(offsetof(s_player_datum, last_shot_target_time) == 0x178) ? 1 : -1];
typedef char assert_player_datum_sprint_ticks[(offsetof(s_player_datum, sprint_ticks) == 0x17c) ? 1 : -1];
typedef char assert_player_datum_sprint_rest_ticks[(offsetof(s_player_datum, sprint_rest_ticks) == 0x17e) ? 1 : -1];
typedef char assert_player_datum_vehicle_entry_ban_ticks[(offsetof(s_player_datum, vehicle_entry_ban_ticks) == 0x180) ? 1 : -1];
typedef char assert_player_datum_latched_object_index[(offsetof(s_player_datum, latched_object_index) == 0x184) ? 1 : -1];
typedef char assert_player_datum_latched_node_index[(offsetof(s_player_datum, latched_node_index) == 0x188) ? 1 : -1];
typedef char assert_player_datum_latched_ticks[(offsetof(s_player_datum, latched_ticks) == 0x18c) ? 1 : -1];
typedef char assert_player_datum_unknown190[(offsetof(s_player_datum, unknown190) == 0x190) ? 1 : -1];
typedef char assert_player_datum_spawn_protection_ticks[(offsetof(s_player_datum, spawn_protection_ticks) == 0x194) ? 1 : -1];
typedef char assert_player_datum_speed_scale[(offsetof(s_player_datum, speed_scale) == 0x19c) ? 1 : -1];
typedef char assert_player_datum_unknown1a0[(offsetof(s_player_datum, unknown1a0) == 0x1a0) ? 1 : -1];
typedef char assert_player_datum_unknown1a4[(offsetof(s_player_datum, unknown1a4) == 0x1a4) ? 1 : -1];
typedef char assert_player_datum_unknown1a7[(offsetof(s_player_datum, unknown1a7) == 0x1a7) ? 1 : -1];
typedef char assert_player_datum_alive_ticks[(offsetof(s_player_datum, alive_ticks) == 0x1a8) ? 1 : -1];
typedef char assert_player_datum_last_betrayer_index[(offsetof(s_player_datum, last_betrayer_index) == 0x1b0) ? 1 : -1];
typedef char assert_player_datum_unknown1c4[(offsetof(s_player_datum, unknown1c4) == 0x1c4) ? 1 : -1];
typedef char assert_player_datum_spawn_count[(offsetof(s_player_datum, spawn_count) == 0x218) ? 1 : -1];

typedef char assert_player_datum_effect_timers[(offsetof(s_player_datum, effect_timers) == 0x198) ? 1 : -1];
typedef char assert_player_datum_key[(offsetof(s_player_datum, key) == 0x4) ? 1 : -1];

#define PLAYER_DATUM_AT(index) ((s_player_datum *)(g_player_records->data + ((index) & 0xffff) * sizeof(s_player_datum)))

#endif

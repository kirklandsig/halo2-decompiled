#ifndef PLAYER_DATUM_H
#define PLAYER_DATUM_H

#include "machine_address.h"
#include "layout_checks.h"

/* The settings a player brings into the game (0x90 bytes). */
struct s_player_settings_block
{
	byte unknown00[0x44];
	union { char representation_index; byte representation_byte; };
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
CHECK_SIZE(s_player_settings_block, 0x90);
CHECK_OFFSET(s_player_settings_block, representation_byte, 0x44);
CHECK_OFFSET(s_player_settings_block, team_index, 0x7c);

#pragma pack(push, 1)
union u_player_emblem
{
	dword bits;
	long value;
};
#pragma pack(pop)
CHECK_SIZE(u_player_emblem, 4);

// Masks for callers that read the low byte of the player flags.
enum
{
	k_player_has_left_bit = 1,
	k_player_has_left_flag = 1 << k_player_has_left_bit,
	k_player_initial_spawn_flag = 8
};

// player_shot_log_add reuses a slot when its identifier is NONE or the shot has expired.
struct s_player_shot
{
	short identifier;
	byte code;
	byte unknown03;
	long time;
};
CHECK_SIZE(s_player_shot, 8);

/* A player record (0x21c bytes). */
struct s_player_datum
{
	enum
	{
		k_name_capacity = 32,
		k_appearance_size = 0x10,
		k_active_camouflage_effect = 0,
		k_second_timed_effect = 1,
		k_timed_effect_count = 2,
		k_shot_log_capacity = 8
	};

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
#if GAME_BUILD
	bool waits_for_ride; /* a third or a fourth player of a campaign, until a teammate leaves a machine */
	byte unknown42[2];
#else
	byte unknown41[3];
#endif
	union
	{
		s_player_settings_block settings;
		struct
		{
			word name[k_name_capacity];
			byte appearance[k_appearance_size];
			byte unknown94[0xc4 - 0x94];
			bool active;
		};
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
	long respawn_seconds;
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
	long betrayal_prompt_start_time;
	long spawn_protection_ticks;
	short effect_timers[k_timed_effect_count];
	real speed_scale;
	union
	{
		long unknown1a0;
		long name_target_index;  // The old name fades out before the new target takes its place.
	};
	short unknown1a4;
	byte unknown1a6;
	byte unknown1a7;
	char alive_ticks;
	byte unknown1a9;
	short name_opacity;     // 0 to 256
	short remaining_life_count;
	byte unknown1ae[2];
	long betrayer_player_index;
	long death_round_ticks;
	// The current game type owns these bytes. Slayer tracks its target here.
	union
	{
		long slayer_target_player_index;
		short ticks_in_hill;
	};
	byte unknown1bc[0x1c4 - 0x1bc];
	short uncredited_kills;
	byte unknown1c6[0x1d8 - 0x1c6];
	s_player_shot marks[k_shot_log_capacity];
	short spawn_count;
	byte unknown21a[2];
};
CHECK_SIZE(s_player_datum, 0x21c);
CHECK_OFFSET(s_player_datum, identifier, 0x0);
CHECK_OFFSET(s_player_datum, flags, 0x2);
CHECK_OFFSET(s_player_datum, flags_word, 0x2);
CHECK_OFFSET(s_player_datum, flags_high, 0x3);
CHECK_OFFSET(s_player_datum, leave_time, 0x10);
CHECK_OFFSET(s_player_datum, machine_address, 0x14);
CHECK_OFFSET(s_player_datum, machine_index, 0x1a);
CHECK_OFFSET(s_player_datum, machine_user_index, 0x1c);
CHECK_OFFSET(s_player_datum, machine_controller_index, 0x20);
CHECK_OFFSET(s_player_datum, controller_index, 0x24);
CHECK_OFFSET(s_player_datum, controller_index_low, 0x24);
CHECK_OFFSET(s_player_datum, user_index, 0x28);
CHECK_OFFSET(s_player_datum, cluster_index, 0x2a);
CHECK_OFFSET(s_player_datum, unit_index, 0x2c);
CHECK_OFFSET(s_player_datum, previous_unit_index, 0x30);
CHECK_OFFSET(s_player_datum, kept_unit_index, 0x34);
CHECK_OFFSET(s_player_datum, outside_world_ticks, 0x3e);
CHECK_OFFSET(s_player_datum, signed_melee_ticks, 0x3f);
CHECK_OFFSET(s_player_datum, signed_secondary_melee_ticks, 0x40);
CHECK_OFFSET(s_player_datum, melee_ticks_byte, 0x3f);
CHECK_OFFSET(s_player_datum, secondary_melee_ticks_byte, 0x40);
CHECK_OFFSET(s_player_datum, settings, 0x44);
CHECK_OFFSET(s_player_datum, name, 0x44);
CHECK_OFFSET(s_player_datum, appearance, 0x84);
CHECK_OFFSET(s_player_datum, active, 0xc4);
CHECK_OFFSET(s_player_datum, emblem.bits, 0x89);
CHECK_OFFSET(s_player_datum, emblem.value, 0x89);
CHECK_OFFSET(s_player_datum, team, 0xc0);
CHECK_OFFSET(s_player_datum, signed_team, 0xc0);
CHECK_OFFSET(s_player_datum, team_byte, 0xc0);
CHECK_OFFSET(s_player_datum, handicap, 0xc1);
CHECK_OFFSET(s_player_datum, submitted_settings, 0xd4);
CHECK_OFFSET(s_player_datum, respawn_ticks, 0x164);
CHECK_OFFSET(s_player_datum, death_warning_ticks, 0x16c);
CHECK_OFFSET(s_player_datum, respawn_seconds, 0x170);
CHECK_OFFSET(s_player_datum, last_shot_target_index, 0x174);
CHECK_OFFSET(s_player_datum, last_shot_target_time, 0x178);
CHECK_OFFSET(s_player_datum, sprint_ticks, 0x17c);
CHECK_OFFSET(s_player_datum, sprint_rest_ticks, 0x17e);
CHECK_OFFSET(s_player_datum, vehicle_entry_ban_ticks, 0x180);
CHECK_OFFSET(s_player_datum, latched_object_index, 0x184);
CHECK_OFFSET(s_player_datum, latched_node_index, 0x188);
CHECK_OFFSET(s_player_datum, latched_ticks, 0x18c);
CHECK_OFFSET(s_player_datum, betrayal_prompt_start_time, 0x190);
CHECK_OFFSET(s_player_datum, spawn_protection_ticks, 0x194);
CHECK_OFFSET(s_player_datum, speed_scale, 0x19c);
CHECK_OFFSET(s_player_datum, unknown1a0, 0x1a0);
CHECK_OFFSET(s_player_datum, name_target_index, 0x1a0);
CHECK_OFFSET(s_player_datum, name_opacity, 0x1aa);
CHECK_OFFSET(s_player_datum, unknown1a4, 0x1a4);
CHECK_OFFSET(s_player_datum, unknown1a7, 0x1a7);
CHECK_OFFSET(s_player_datum, alive_ticks, 0x1a8);
CHECK_OFFSET(s_player_datum, remaining_life_count, 0x1ac);
CHECK_OFFSET(s_player_datum, betrayer_player_index, 0x1b0);
CHECK_OFFSET(s_player_datum, death_round_ticks, 0x1b4);
CHECK_OFFSET(s_player_datum, slayer_target_player_index, 0x1b8);
CHECK_OFFSET(s_player_datum, ticks_in_hill, 0x1b8);
CHECK_OFFSET(s_player_datum, uncredited_kills, 0x1c4);
CHECK_OFFSET(s_player_datum, marks, 0x1d8);
CHECK_OFFSET(s_player_datum, spawn_count, 0x218);

CHECK_OFFSET(s_player_datum, effect_timers, 0x198);
CHECK_OFFSET(s_player_datum, key, 0x4);

#define PLAYER_DATUM_AT(index) ((s_player_datum *)(g_player_records->data + ((index) & 0xffff) * sizeof(s_player_datum)))

#endif

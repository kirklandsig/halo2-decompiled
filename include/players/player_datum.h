/* Defines the record the game keeps for each player across lives. Start at s_player_datum.
   It holds the player's identity, settings, current unit, respawn timers, weapon targets,
   power-ups and shots still eligible for hit credit. PLAYER_DATUM_AT looks up the record. */

#ifndef PLAYER_DATUM_H
#define PLAYER_DATUM_H

#include "machine_address.h"
#include "layout_checks.h"
#include "port_differences.h"

/* Masks for callers that read the low byte of the player flags. */
enum
{
	k_player_has_left_bit = 1,
	k_player_has_left_flag = 1 << k_player_has_left_bit,
	k_player_initial_spawn_bit = 3,
	k_player_initial_spawn_flag = 1 << k_player_initial_spawn_bit
};

/* The low word of a player handle is the slot in g_player_records. */
#define k_player_slot_mask 0xffff

/* NONE as it reads in the team bytes of s_player_datum and s_session_player. */
enum { k_no_team_byte = 0xff };

/* The settings that the session sends for a player: name, colors, model, emblem, team and ranks. The player keeps
   both the copy sent and the copy checked by the game (player_configuration_verify). The bytes are those of an
   s_player_properties in network_session_records.h, which describes the levels more fully. A hopper is a
   matchmaking playlist. */
struct s_player_settings_block
{
	enum
	{
		k_name_and_color_bytes = 0x44,
		k_emblem_and_group_bytes = 0x7c - 0x45
	};

	/* The name occupies 32 words, followed by the four palette indices. */
	byte name_and_colors[k_name_and_color_bytes];
	union
	{
		char representation_index; /* player model */
		byte representation_byte;
	};
	/* The rest of s_player_appearance, then the clan name at 0x50 and clan ID at 0x70. */
	byte emblem_and_group[k_emblem_and_group_bytes];
	char team_index;
	char handicap;
	/* Both levels are from 0 to 127, or NONE. */
	char displayed_level; /* the lobby level for the active session's playlist, or NONE */
	char highest_level; /* highest level in ranked playlists with maps present, or NONE if a lookup fails */
	byte has_reached_betrayal_limit;
	char playlist_access_level;
	byte unknown82[2];
	long rated_playlist_index;
	/* The player's standing in the rated playlist, each NONE without one. */
	short adjusted_skill_level; /* the level used for matching: the player's own level, raised if needed to suit the
		best player in the party (session_summary_get_adjusted_level) */
	short hopper_skill_level; /* the player's own level */
	long rating_points;
};
CHECK_SIZE(s_player_settings_block, 0x90);
CHECK_OFFSET(s_player_settings_block, name_and_colors, 0x0);
CHECK_OFFSET(s_player_settings_block, representation_byte, 0x44);
CHECK_OFFSET(s_player_settings_block, emblem_and_group, 0x45);
CHECK_OFFSET(s_player_settings_block, team_index, 0x7c);
CHECK_OFFSET(s_player_settings_block, has_reached_betrayal_limit, 0x80);

/* The player record also exposes four bytes starting at the emblem foreground as one packed value. */
#pragma pack(push, 1)
union u_player_emblem
{
	dword bits;
	long value;
};
#pragma pack(pop)
CHECK_SIZE(u_player_emblem, 4);

/* A shot awaiting hit credit in the player's log. New shots take a free slot (identifier NONE),
   one older than a minute, or the oldest remaining slot. */
struct s_player_shot
{
	short identifier;
	byte damage_type;
	byte unknown03;
	long time; /* game tick when fired */
};
CHECK_SIZE(s_player_shot, 8);

/* One entry in g_player_records. Only local players have a local user slot. */
struct s_player_datum
{
	enum
	{
		k_name_capacity = 32,
		k_appearance_size = 0x10,
		k_key_words = 3,
		k_active_camouflage_effect = 0,
		/* Equipment of the kind _equipment_second_timed_effect (equipment.h) starts this timer.
		   It counts down like camouflage, and another pickup adds ticks.
		   Only camouflage changes the unit when its timer starts, extends or expires. */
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
			word : 14;
		} connection;
		struct
		{
			byte flags;
			byte flags_high;
		};
		struct
		{
			word : 2;
			word blocking_teleporter : 1;
			word is_initial_spawn : 1;
			word use_consumed : 1; /* an interaction has used up this press of Use, until its release */
			word switch_consumed : 1; /* clears the switch interaction flags through the next check
				that finds the button up. A drop on release can also block the next press. */
			word : 3;
			word has_requested_boot : 1;
			word can_request_boot : 1;
			word vehicle_ban : 1;
			word betrayal_prompt_started : 1;
			word teleport_effect : 1;
			word respawn_held : 1; /* waits for a place under the living player limit or team balance rules */
			word : 1;
		};
		word flags_word;
	};
	dword key[k_key_words]; /* player identity from the session */
	long leave_time; /* game tick of departure, NONE before leaving */
	/* Machine, user and controller in the session. */
	s_machine_address machine_address;
	short machine_index;
	short machine_user_index;
	byte unknown1e[2];
	long machine_controller_index;
	/* Controller and user on this machine, NONE if unassigned. */
	union
	{
		long controller_index;
		short controller_index_low;
	};
	short user_index;
	short cluster_index; /* Last known area of the level used to find which other areas are visible. NONE if unknown. */
	long unit_index; /* NONE between lives */
	long previous_unit_index; /* last unit or relocation target, or NONE */
	long kept_unit_index; /* campaign unit saved for a later spawn, or NONE */
	/* Buttons and interaction flags remembered across ticks to detect presses and releases. */
	dword latched_buttons;
	word latched_flags;
	byte outside_world_ticks;
	union
	{
		char melee_ticks; /* counts down after a lunge */
		signed char signed_melee_ticks;
		byte melee_ticks_byte;
	};
	union
	{
		char secondary_melee_ticks; /* counts down after a melee strike and holds back the melee button */
		signed char signed_secondary_melee_ticks;
		byte secondary_melee_ticks_byte;
	};
	/* Tells the campaign's respawn countdown to wait while all teammates with units are riding. The console leaves this
	   byte unused, like the two behind it. */
	PORT_ONLY(bool waits_for_ride;)
	byte unknown41[PORT_OR_CONSOLE(2, 3)];
	union
	{
		s_player_settings_block settings; /* verified settings */
		struct
		{
			word name[k_name_capacity];
			byte appearance[k_appearance_size];
			byte group_through_levels[0xc4 - 0x94]; /* group, clan, team, handicap and levels */
			bool has_reached_betrayal_limit;
		};
		struct
		{
			byte settings_before_team[0xc0 - 0x44];
			union
			{
				char team;
				signed char signed_team;
				byte team_byte;
			};
			char handicap;
		};
		struct
		{
			byte settings_before_emblem[0x89 - 0x44];
			u_player_emblem emblem;
		};
	};
	s_player_settings_block submitted_settings; /* before verification */
	long respawn_ticks;
	long respawn_penalty_ticks; /* added for a suicide or betrayal */
	long death_warning_ticks; /* builds up while blocking a teleporter, falls one tick at a time otherwise */
	long respawn_seconds; /* whole seconds left on the respawn countdown, sent to clients */
	long last_shot_target_index;
	long last_shot_target_time; /* game tick */
	short sprint_ticks;
	short sprint_rest_ticks;
	short vehicle_entry_ban_ticks;
	byte unknown182[2];
	/* A tracking weapon remembers its last target for up to five seconds after losing aim. */
	long latched_object_index;
	short latched_marker_index;
	byte unknown18a[2];
	long latched_ticks;
	long betrayal_prompt_start_time; /* game tick when the boot prompt opened */
	long spawn_protection_ticks;
	short effect_timers[k_timed_effect_count]; /* ticks left, zero when inactive */
	real speed_scale;
	/* The player whose name shows because this local player aims at them, or NONE.
	   The old name fades out before the new target takes its place. */
	long name_target_index;
	short unused_after_join; /* Set to NONE on joining or rejoining, never read. */

	byte seat_ticks; /* normally counts down two seconds while seated. Fellow riders' names fade in the second second.
		The countdown uses a signed byte. Changing seats directly does not restart the timer. */
	byte dead_ticks; /* normally counts down one second after losing the unit as other players' names fade in.
		The countdown uses a signed byte. */
	char alive_ticks; /* saturates at 127, NONE without a unit */
	byte unknown1a9;
	short name_opacity; /* 0 to 256 */
	short remaining_life_count; /* NONE for unlimited lives */
	byte unknown1ae[2];
	long betrayer_player_index; /* Cleared to NONE at the start of a life except on distributed clients.
		Those clients receive the value in a player update. */
	long death_round_ticks; /* ticks from the start of the round to the player's death */
	/* The current game type owns these bytes. Slayer tracks its target here. */
	union
	{
		long slayer_target_player_index;
		short ticks_in_hill;
	};
	byte unknown1bc[0x1c4 - 0x1bc];
	short uncredited_kills; /* kills for which the victim was friendly or had no player */
	byte unknown1c6[0x1d8 - 0x1c6];
	s_player_shot shot_log[k_shot_log_capacity];
	short spawn_count;
	byte unknown21a[2];
};
CHECK_SIZE(s_player_datum, 0x21c);
CHECK_OFFSET(s_player_datum, identifier, 0x0);
CHECK_OFFSET(s_player_datum, flags, 0x2);
CHECK_OFFSET(s_player_datum, flags_word, 0x2);
CHECK_OFFSET(s_player_datum, flags_high, 0x3);
CHECK_OFFSET(s_player_datum, key, 0x4);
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
CHECK_OFFSET(s_player_datum, melee_ticks_byte, 0x3f);
CHECK_OFFSET(s_player_datum, signed_secondary_melee_ticks, 0x40);
CHECK_OFFSET(s_player_datum, secondary_melee_ticks_byte, 0x40);
CHECK_OFFSET(s_player_datum, settings, 0x44);
CHECK_OFFSET(s_player_datum, name, 0x44);
CHECK_OFFSET(s_player_datum, appearance, 0x84);
CHECK_OFFSET(s_player_datum, emblem.bits, 0x89);
CHECK_OFFSET(s_player_datum, emblem.value, 0x89);
CHECK_OFFSET(s_player_datum, team, 0xc0);
CHECK_OFFSET(s_player_datum, signed_team, 0xc0);
CHECK_OFFSET(s_player_datum, team_byte, 0xc0);
CHECK_OFFSET(s_player_datum, handicap, 0xc1);
CHECK_OFFSET(s_player_datum, has_reached_betrayal_limit, 0xc4);
CHECK_OFFSET(s_player_datum, submitted_settings, 0xd4);
CHECK_OFFSET(s_player_datum, respawn_ticks, 0x164);
CHECK_OFFSET(s_player_datum, respawn_penalty_ticks, 0x168);
CHECK_OFFSET(s_player_datum, death_warning_ticks, 0x16c);
CHECK_OFFSET(s_player_datum, respawn_seconds, 0x170);
CHECK_OFFSET(s_player_datum, last_shot_target_index, 0x174);
CHECK_OFFSET(s_player_datum, last_shot_target_time, 0x178);
CHECK_OFFSET(s_player_datum, sprint_ticks, 0x17c);
CHECK_OFFSET(s_player_datum, sprint_rest_ticks, 0x17e);
CHECK_OFFSET(s_player_datum, vehicle_entry_ban_ticks, 0x180);
CHECK_OFFSET(s_player_datum, latched_object_index, 0x184);
CHECK_OFFSET(s_player_datum, latched_marker_index, 0x188);
CHECK_OFFSET(s_player_datum, latched_ticks, 0x18c);
CHECK_OFFSET(s_player_datum, betrayal_prompt_start_time, 0x190);
CHECK_OFFSET(s_player_datum, spawn_protection_ticks, 0x194);
CHECK_OFFSET(s_player_datum, effect_timers, 0x198);
CHECK_OFFSET(s_player_datum, speed_scale, 0x19c);
CHECK_OFFSET(s_player_datum, name_target_index, 0x1a0);
CHECK_OFFSET(s_player_datum, unused_after_join, 0x1a4);
CHECK_OFFSET(s_player_datum, seat_ticks, 0x1a6);
CHECK_OFFSET(s_player_datum, dead_ticks, 0x1a7);
CHECK_OFFSET(s_player_datum, alive_ticks, 0x1a8);
CHECK_OFFSET(s_player_datum, name_opacity, 0x1aa);
CHECK_OFFSET(s_player_datum, remaining_life_count, 0x1ac);
CHECK_OFFSET(s_player_datum, betrayer_player_index, 0x1b0);
CHECK_OFFSET(s_player_datum, death_round_ticks, 0x1b4);
CHECK_OFFSET(s_player_datum, slayer_target_player_index, 0x1b8);
CHECK_OFFSET(s_player_datum, ticks_in_hill, 0x1b8);
CHECK_OFFSET(s_player_datum, uncredited_kills, 0x1c4);
CHECK_OFFSET(s_player_datum, shot_log, 0x1d8);
CHECK_OFFSET(s_player_datum, spawn_count, 0x218);

/* Returns the player record at the given index. The caller supplies a valid index because
   this lookup skips the identifier check. */
#define PLAYER_DATUM_AT(index) \
	((s_player_datum *)(g_player_records->data + ((index) & k_player_slot_mask) * sizeof(s_player_datum)))

#endif

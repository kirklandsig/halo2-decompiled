/* Each player's HUD takes a snapshot of the unit, weapons and score for its widgets, in s_hud_player_status.
   Between frames s_new_hud_user keeps the fading shield, warning flashes and sounds of one local player.
   s_new_hud_globals holds these records for all local players and what they share. */

#ifndef HUD_STATUS_H
#define HUD_STATUS_H

#include "player_team_colors.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* HUD limits. Text capacities count 16-bit characters including the terminator. */
enum
{
	k_hud_user_count = 4,
	k_last_timer_corner = 4, /* Highest corner index accepted for the shared countdown. */
	k_hud_variant_name_capacity = 32,
	k_hud_score_text_capacity = 8,
	k_hud_zone_capacity = 8,
	k_hud_warning_sound_count = 6
};

/* The kind of game that a score belongs to. */
enum e_score_display_type
{
	_score_display_none = 0,
	_score_display_normal,
	_score_display_flag,
	_score_display_bomb
};

/* The local player's score and rival, clock and objectives, passed from the game rules to the HUD.
   name holds the game variant's name. limit is the score or number of rounds that fills the HUD bar.
   charge_fraction measures bomb charge in Assault or progress toward neutralizing or capturing a territory in Territories.
   The zones are the territories of a Territories game that have a map marker. For a held territory zone_progress is
   the fraction left to defend. For a neutral one it is the progress of the player furthest along. */
struct s_player_score_display
{
	long score_display_type; /* e_score_display_type, which the HUD never reads. */
	bool teams;
	byte unknown05[3];
	long limit;
	word name[k_hud_variant_name_capacity];
	bool timer;
	byte unknown4d;
	word timer_text[k_hud_score_text_capacity];
	byte unknown5e[2];
	color3f color;
	bool leading;
	byte unknown6d[3];
	long player_index;
	long score;
	word score_text[k_hud_score_text_capacity];
	bool rival;
	byte unknown89[3];
	long rival_index;
	color3f rival_color;
	long rival_score;
	word rival_text[k_hud_score_text_capacity];
	bool charge;
	byte unknownb1[3];
	real charge_fraction;
	long zone_count;
	dword zone_colors[k_hud_zone_capacity];
	real zone_progress[k_hud_zone_capacity];
};
CHECK_SIZE(s_player_score_display, 0xfc);

/* The weapons of a HUD status. A layout of the unit, its seat or the score display belongs to none. */
enum e_hud_weapon_role
{
	_hud_weapon_none = 0,
	_hud_weapon_primary,
	_hud_weapon_secondary,
	_hud_weapon_stowed,
	_hud_weapon_vehicle
};

/* s_hud_player_status::game_mode */
enum e_hud_game_mode
{
	_hud_game_mode_campaign = 0,
	_hud_game_mode_cooperative,
	_hud_game_mode_free_for_all,
	_hud_game_mode_teams
};

/* s_hud_player_status::vitality_flags, copied from the unit. */
enum e_hud_vitality_flags
{
	k_hud_vitality_body_depleted_flag = 1 << 2,
	k_hud_vitality_shield_recharging_flag = 1 << 9
};

/* s_hud_player_status::target_flags. At full primary aim strength, the HUD copies two bits
   from the selected model target's lock_on_flags. They are k_model_target_first_hud_mark_flag
   and k_model_target_second_hud_mark_flag. The target check leaves k_hud_target_unused_flag clear. */
enum e_hud_target_flags
{
	k_hud_target_not_hostile_flag = 1 << 0,
	k_hud_target_unused_flag = 1 << 1,
	k_hud_target_second_mark_flag = 1 << 2,
	k_hud_target_trackable_flag = 1 << 3,
	k_hud_target_first_mark_flag = 1 << 4
};

/* The current ammunition warning for one hand. It returns to none when the warning condition ends. */
enum e_ammunition_warning_kind
{
	_ammunition_warning_none = 0,
	_ammunition_warning_rounds,
	_ammunition_warning_battery
};

/* The warning icons in the order of s_hud_globals_definition::warning_icons. The flag icons appear for the
   players whose own flag was dropped or is carried, and the last one for the team a planted bomb threatens. */
enum e_hud_warning_icon
{
	_hud_warning_no_grenade = 0,
	_hud_warning_low_reserve,
	_hud_warning_no_reserve,
	_hud_warning_low_battery,
	_hud_warning_empty_battery,
	_hud_warning_flag_dropped,
	_hud_warning_flag_carried,
	_hud_warning_reload,
	_hud_warning_bomb_planted,
	k_hud_warning_icon_count
};

/* Special values in s_new_hud_user. shown_shield is k_no_shown_shield before the HUD has shown a shield.
   shield_fade_time is k_no_shield_fade before the first drop and again when the shield rises above the shown level. */
#define k_no_shown_shield -1.0f
#define k_no_shield_fade -1.0f

/* The HUD copies the first magazine, trigger and target of a held, stowed or vehicle weapon. */
struct s_hud_weapon_record
{
	long object_index; /* Use only when valid is set. */
	bool valid;
	byte unknown05[0x1];
	short loaded_round_count;
	short reserve_round_count;
	short magazine_capacity;
	short reserve_capacity;
	byte unknown0e[0x2];
	real battery_used_fraction;
	real heat;
	real barrel_cycle_fraction;
	byte unknown1c[0x4];
	bool is_overheated;
	bool is_magazine_busy;
	bool is_trigger_pressed;
	bool is_charged; /* The first trigger, held to charge a shot, has reached its full charge. */
	bool can_lock_on;
	bool is_locking_on;
	bool has_target_lock;
	byte unknown27[0x1];
	real target_fraction; /* Progress toward a target lock. Zero again once the target is locked. */
	point3f target_position; /* World point projected for the lock indicator. */
};
CHECK_SIZE(s_hud_weapon_record, 0x38);
CHECK_OFFSET(s_hud_weapon_record, object_index, 0x0);
CHECK_OFFSET(s_hud_weapon_record, valid, 0x4);
CHECK_OFFSET(s_hud_weapon_record, loaded_round_count, 0x6);
CHECK_OFFSET(s_hud_weapon_record, reserve_round_count, 0x8);
CHECK_OFFSET(s_hud_weapon_record, magazine_capacity, 0xa);
CHECK_OFFSET(s_hud_weapon_record, reserve_capacity, 0xc);
CHECK_OFFSET(s_hud_weapon_record, battery_used_fraction, 0x10);
CHECK_OFFSET(s_hud_weapon_record, heat, 0x14);
CHECK_OFFSET(s_hud_weapon_record, barrel_cycle_fraction, 0x18);
CHECK_OFFSET(s_hud_weapon_record, is_overheated, 0x20);
CHECK_OFFSET(s_hud_weapon_record, is_magazine_busy, 0x21);
CHECK_OFFSET(s_hud_weapon_record, is_trigger_pressed, 0x22);
CHECK_OFFSET(s_hud_weapon_record, is_charged, 0x23);
CHECK_OFFSET(s_hud_weapon_record, can_lock_on, 0x24);
CHECK_OFFSET(s_hud_weapon_record, is_locking_on, 0x25);
CHECK_OFFSET(s_hud_weapon_record, has_target_lock, 0x26);
CHECK_OFFSET(s_hud_weapon_record, target_fraction, 0x28);
CHECK_OFFSET(s_hud_weapon_record, target_position, 0x2c);

/* One player's snapshot for a HUD draw. Each layout index names a tag or is NONE if absent.
   The renderer reuses the last complete snapshot while text or bitmaps load. */
struct s_hud_player_status
{
	long unit_layout_index;
	long seat_layout_index;
	long vehicle_weapon_layout_index;
	long primary_weapon_layout_index;
	long secondary_weapon_layout_index;
	long stowed_weapon_layout_index;
	long score_layout_index;
	byte has_unit;
	byte unknown1d[0x1];
	union
	{
		short signed_vitality_flags;
		word vitality_flags;
		byte low_vitality_flags;
	};
	union
	{
		long primary_aim_strength_bits;
		real primary_aim_strength;
	};
	long secondary_aim_strength_bits;
	union
	{
		long body_vitality_bits;
		real body_vitality;
	};
	union
	{
		long shield_vitality_bits;
		real shield_vitality;
	};
	byte holds_one_weapon;
	byte holds_two_weapons;
	byte seat_disallows_weapons;
	byte unknown33[0x1];
	short selected_grenade_count;
	short selected_grenade_type; /* With a unit, NONE when no type is selected. Without a unit, zero. */
	short first_grenade_count;
	short second_grenade_count;
	short magnification_step; /* With a unit, NONE when unzoomed and zero at the first zoom step. Without a unit, zero. */
	byte zoomed_with_nonzooming_weapon; /* Zoomed while the primary weapon is present but cannot currently zoom. */
	byte has_motion_sensor;
	byte has_shields;
	byte unknown41[0x3];
	real camouflage_spent_fraction;
	byte in_seat;
	byte unknown49[0x3];
	dword target_flags;
	s_hud_weapon_record vehicle_weapon;
	s_hud_weapon_record primary_weapon;
	s_hud_weapon_record secondary_weapon;
	s_hud_weapon_record stowed_weapon;
	byte updates_score_lead; /* Whether the lead indicator moves. The score itself needs score_layout_index. */
	byte game_mode; /* e_hud_game_mode */
	byte teams;
	byte leading;
	word variant_name[k_hud_variant_name_capacity];
	byte timer; /* Whether to show timer_text. */
	byte unknown175[0x1];
	word timer_text[k_hud_score_text_capacity];
	byte unknown186[0x2];
	long player_index;
	color3f color;
	byte unknown198[0x24];
	word score_text[k_hud_score_text_capacity];
	/* Both scores divide by the score limit, or by the higher score (at least one) without a limit. */
	real score_fraction;
	byte has_rival;
	byte unknown1d1[0x3];
	long rival_index;
	color3f rival_color;
	byte unknown1e4[0x24];
	word rival_text[k_hud_score_text_capacity];
	real rival_score_fraction;
	byte show_charge;
	byte unknown21d[0x3];
	real charge_fraction; /* Bomb charge in Assault or the player's capture progress in Territories. */
	union
	{
		byte has_talker;
		bool has_talker_bool; /* The text widget reads the same byte as a bool. */
	};
	byte unknown225[0x3];
	long recent_talker; /* In multiplayer, a player index or NONE. */
	long zone_count;
	dword zone_colors[k_hud_zone_capacity];
	real zone_progress[k_hud_zone_capacity];
};
CHECK_SIZE(s_hud_player_status, 0x270);
CHECK_OFFSET(s_hud_player_status, unit_layout_index, 0x0);
CHECK_OFFSET(s_hud_player_status, seat_layout_index, 0x4);
CHECK_OFFSET(s_hud_player_status, vehicle_weapon_layout_index, 0x8);
CHECK_OFFSET(s_hud_player_status, primary_weapon_layout_index, 0xc);
CHECK_OFFSET(s_hud_player_status, secondary_weapon_layout_index, 0x10);
CHECK_OFFSET(s_hud_player_status, stowed_weapon_layout_index, 0x14);
CHECK_OFFSET(s_hud_player_status, score_layout_index, 0x18);
CHECK_OFFSET(s_hud_player_status, has_unit, 0x1c);
CHECK_OFFSET(s_hud_player_status, signed_vitality_flags, 0x1e);
CHECK_OFFSET(s_hud_player_status, vitality_flags, 0x1e);
CHECK_OFFSET(s_hud_player_status, low_vitality_flags, 0x1e);
CHECK_OFFSET(s_hud_player_status, primary_aim_strength_bits, 0x20);
CHECK_OFFSET(s_hud_player_status, primary_aim_strength, 0x20);
CHECK_OFFSET(s_hud_player_status, secondary_aim_strength_bits, 0x24);
CHECK_OFFSET(s_hud_player_status, body_vitality_bits, 0x28);
CHECK_OFFSET(s_hud_player_status, body_vitality, 0x28);
CHECK_OFFSET(s_hud_player_status, shield_vitality_bits, 0x2c);
CHECK_OFFSET(s_hud_player_status, shield_vitality, 0x2c);
CHECK_OFFSET(s_hud_player_status, holds_one_weapon, 0x30);
CHECK_OFFSET(s_hud_player_status, holds_two_weapons, 0x31);
CHECK_OFFSET(s_hud_player_status, seat_disallows_weapons, 0x32);
CHECK_OFFSET(s_hud_player_status, selected_grenade_count, 0x34);
CHECK_OFFSET(s_hud_player_status, selected_grenade_type, 0x36);
CHECK_OFFSET(s_hud_player_status, first_grenade_count, 0x38);
CHECK_OFFSET(s_hud_player_status, second_grenade_count, 0x3a);
CHECK_OFFSET(s_hud_player_status, magnification_step, 0x3c);
CHECK_OFFSET(s_hud_player_status, zoomed_with_nonzooming_weapon, 0x3e);
CHECK_OFFSET(s_hud_player_status, has_motion_sensor, 0x3f);
CHECK_OFFSET(s_hud_player_status, has_shields, 0x40);
CHECK_OFFSET(s_hud_player_status, camouflage_spent_fraction, 0x44);
CHECK_OFFSET(s_hud_player_status, target_flags, 0x4c);
CHECK_OFFSET(s_hud_player_status, vehicle_weapon, 0x50);
CHECK_OFFSET(s_hud_player_status, primary_weapon, 0x88);
CHECK_OFFSET(s_hud_player_status, secondary_weapon, 0xc0);
CHECK_OFFSET(s_hud_player_status, stowed_weapon, 0xf8);
CHECK_OFFSET(s_hud_player_status, updates_score_lead, 0x130);
CHECK_OFFSET(s_hud_player_status, game_mode, 0x131);
CHECK_OFFSET(s_hud_player_status, teams, 0x132);
CHECK_OFFSET(s_hud_player_status, leading, 0x133);
CHECK_OFFSET(s_hud_player_status, variant_name, 0x134);
CHECK_OFFSET(s_hud_player_status, timer, 0x174);
CHECK_OFFSET(s_hud_player_status, timer_text, 0x176);
CHECK_OFFSET(s_hud_player_status, player_index, 0x188);
CHECK_OFFSET(s_hud_player_status, color, 0x18c);
CHECK_OFFSET(s_hud_player_status, score_text, 0x1bc);
CHECK_OFFSET(s_hud_player_status, score_fraction, 0x1cc);
CHECK_OFFSET(s_hud_player_status, has_rival, 0x1d0);
CHECK_OFFSET(s_hud_player_status, rival_index, 0x1d4);
CHECK_OFFSET(s_hud_player_status, rival_color, 0x1d8);
CHECK_OFFSET(s_hud_player_status, rival_text, 0x208);
CHECK_OFFSET(s_hud_player_status, rival_score_fraction, 0x218);
CHECK_OFFSET(s_hud_player_status, show_charge, 0x21c);
CHECK_OFFSET(s_hud_player_status, charge_fraction, 0x220);
CHECK_OFFSET(s_hud_player_status, has_talker, 0x224);
CHECK_OFFSET(s_hud_player_status, has_talker_bool, 0x224);
CHECK_OFFSET(s_hud_player_status, recent_talker, 0x228);
CHECK_OFFSET(s_hud_player_status, zone_count, 0x22c);
CHECK_OFFSET(s_hud_player_status, zone_colors, 0x230);
CHECK_OFFSET(s_hud_player_status, zone_progress, 0x250);

/* One per hand. A change of weapon clears the warning. */
struct s_ammunition_warning_state
{
	long weapon_index;
	byte warning_kind;
	byte repeat_ticks; /* Countdown to the next flash. */
	byte unknown06[0x2];
};
CHECK_SIZE(s_ammunition_warning_state, 0x8);
CHECK_OFFSET(s_ammunition_warning_state, weapon_index, 0x0);
CHECK_OFFSET(s_ammunition_warning_state, warning_kind, 0x4);
CHECK_OFFSET(s_ammunition_warning_state, repeat_ticks, 0x5);

/* The timers of a warning icon that flashes and then fades out. */
struct s_interface_pulse
{
	char flash_ticks;       /* left of the current flash */
	char fade_ticks;        /* left of the fade that follows */
	char flashes_left;
	byte unknown03;
};
CHECK_SIZE(s_interface_pulse, 0x4);
CHECK_OFFSET(s_interface_pulse, flash_ticks, 0x0);
CHECK_OFFSET(s_interface_pulse, fade_ticks, 0x1);
CHECK_OFFSET(s_interface_pulse, flashes_left, 0x2);

/* The HUD's state for one local player. When the shield drops, shown_shield holds the old level.
   The half-second hold starts at the drop if no fade has begun or the fade timer exceeds one second.
   Otherwise it starts at the last shield update. During the hold, shield_fade_time stays at zero.
   A further drop does not prolong the hold. When it ends, shown_shield takes the current level
   and the fade timer advances by the elapsed time in seconds. A rise above the shown level
   ends both the hold and the fade at once. */
struct s_new_hud_user
{
	real shown_shield;
	real shield_fade_time;
	long shield_update_time; /* Initially NONE. Records the tick from which the hold runs, or the last shield update outside a hold. */
	byte unknown0c[0xc];
	s_ammunition_warning_state primary_warning;
	s_ammunition_warning_state secondary_warning;
	real shown_lead; /* Moves toward one while leading and zero otherwise. */
	s_interface_pulse pulses[k_hud_warning_icon_count];
	long warning_sound_indices[k_hud_warning_sound_count]; /* NONE when no sound is assigned. */
	long active_sound_mask; /* One bit per triggered sound entry, even if it failed to play. */
};
CHECK_SIZE(s_new_hud_user, 0x6c);
CHECK_OFFSET(s_new_hud_user, shown_shield, 0x0);
CHECK_OFFSET(s_new_hud_user, shield_fade_time, 0x4);
CHECK_OFFSET(s_new_hud_user, shield_update_time, 0x8);
CHECK_OFFSET(s_new_hud_user, primary_warning, 0x18);
CHECK_OFFSET(s_new_hud_user, secondary_warning, 0x20);
CHECK_OFFSET(s_new_hud_user, shown_lead, 0x28);
CHECK_OFFSET(s_new_hud_user, pulses, 0x2c);
CHECK_OFFSET(s_new_hud_user, warning_sound_indices, 0x50);
CHECK_OFFSET(s_new_hud_user, active_sound_mask, 0x68);

/* The HUD's part of the game state (g_new_hud_state). The opacity
   belongs to the whole HUD and moves towards its target by opacity_step each tick. */
struct s_new_hud_globals
{
	s_new_hud_user users[k_hud_user_count];
	long text_count; /* Quantity to insert into the current HUD message. */
	long player_index; /* Player supplying shader colors, initially NONE. */
	long betrayer_player_index; /* Set while building the betrayal prompt and reset to NONE afterwards. */
	union
	{
		s_hud_player_status *current_status; /* Cleared after drawing the HUD. */
		dword status_address;
	};
	s_player_appearance appearance;
	/* Index of the range that holds the player's level, set by the emblem widget before it draws. The menu shows an
	   icon for each range of levels. Starts at NONE. The shader reads this divided by 64. */
	short level_range_index;
	bool is_visible;
	/* Both flags start true on a new map. The game never reads either one. */
	bool unused_flag_1d3;
	bool unused_flag_1d4;
	byte unknown1d5[0x1d8 - 0x1d5];
	real opacity;
	real target_opacity;
	real opacity_step;
};
CHECK_SIZE(s_new_hud_globals, 0x1e4);
CHECK_OFFSET(s_new_hud_globals, users, 0x0);
CHECK_OFFSET(s_new_hud_globals, text_count, 0x1b0);
CHECK_OFFSET(s_new_hud_globals, player_index, 0x1b4);
CHECK_OFFSET(s_new_hud_globals, betrayer_player_index, 0x1b8);
CHECK_OFFSET(s_new_hud_globals, current_status, 0x1bc);
CHECK_OFFSET(s_new_hud_globals, status_address, 0x1bc);
CHECK_OFFSET(s_new_hud_globals, appearance, 0x1c0);
CHECK_OFFSET(s_new_hud_globals, level_range_index, 0x1d0);
CHECK_OFFSET(s_new_hud_globals, is_visible, 0x1d2);
CHECK_OFFSET(s_new_hud_globals, unused_flag_1d3, 0x1d3);
CHECK_OFFSET(s_new_hud_globals, unused_flag_1d4, 0x1d4);
CHECK_OFFSET(s_new_hud_globals, opacity, 0x1d8);
CHECK_OFFSET(s_new_hud_globals, target_opacity, 0x1dc);
CHECK_OFFSET(s_new_hud_globals, opacity_step, 0x1e0);

#endif

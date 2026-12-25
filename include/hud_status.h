#ifndef HUD_STATUS_H
#define HUD_STATUS_H

#include "player_team_colors.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_hud_weapon_record
{
	long object_index;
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
	bool is_charged;
	bool can_lock_on;
	bool is_locking_on;
	bool has_target_lock;
	byte unknown27[0x1];
	real target_fraction;
	point3f target_position;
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
	byte has_primary_weapon;
	byte has_secondary_weapon;
	byte seat_disallows_weapons;
	byte unknown33[0x1];
	short selected_grenade_count;
	short selected_grenade_type;
	short grenade_count_0;
	short grenade_count_1;
	short magnification_step;
	byte zoom_without_weapon;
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
	byte show_score;
	byte game_mode;
	byte teams;
	byte leading;
	word variant_name[32];
	byte timer;
	byte unknown175[0x1];
	word timer_text[8];
	byte unknown186[0x2];
	long player_index;
	color3f color;
	byte unknown198[0x24];
	word score_text[8];
	real score_fraction;
	byte has_rival;
	byte unknown1d1[0x3];
	long rival_index;
	color3f rival_color;
	byte unknown1e4[0x24];
	word rival_text[8];
	real rival_score_fraction;
	byte show_charge;
	byte unknown21d[0x3];
	real charge_fraction;
	union
	{
		byte has_talker;
		bool has_player;
	};
	byte unknown225[0x3];
	long recent_talker;
	long zone_count;
	dword zone_colors[8];
	real zone_progress[8];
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
CHECK_OFFSET(s_hud_player_status, has_primary_weapon, 0x30);
CHECK_OFFSET(s_hud_player_status, has_secondary_weapon, 0x31);
CHECK_OFFSET(s_hud_player_status, seat_disallows_weapons, 0x32);
CHECK_OFFSET(s_hud_player_status, selected_grenade_count, 0x34);
CHECK_OFFSET(s_hud_player_status, selected_grenade_type, 0x36);
CHECK_OFFSET(s_hud_player_status, grenade_count_0, 0x38);
CHECK_OFFSET(s_hud_player_status, grenade_count_1, 0x3a);
CHECK_OFFSET(s_hud_player_status, magnification_step, 0x3c);
CHECK_OFFSET(s_hud_player_status, zoom_without_weapon, 0x3e);
CHECK_OFFSET(s_hud_player_status, has_motion_sensor, 0x3f);
CHECK_OFFSET(s_hud_player_status, has_shields, 0x40);
CHECK_OFFSET(s_hud_player_status, camouflage_spent_fraction, 0x44);
CHECK_OFFSET(s_hud_player_status, target_flags, 0x4c);
CHECK_OFFSET(s_hud_player_status, vehicle_weapon, 0x50);
CHECK_OFFSET(s_hud_player_status, primary_weapon, 0x88);
CHECK_OFFSET(s_hud_player_status, secondary_weapon, 0xc0);
CHECK_OFFSET(s_hud_player_status, stowed_weapon, 0xf8);
CHECK_OFFSET(s_hud_player_status, show_score, 0x130);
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
CHECK_OFFSET(s_hud_player_status, has_player, 0x224);
CHECK_OFFSET(s_hud_player_status, recent_talker, 0x228);
CHECK_OFFSET(s_hud_player_status, zone_count, 0x22c);
CHECK_OFFSET(s_hud_player_status, zone_colors, 0x230);
CHECK_OFFSET(s_hud_player_status, zone_progress, 0x250);

struct s_ammunition_warning_state
{
	long weapon_index;
	byte warning_kind;
	byte repeat_ticks;
	byte unknown06[0x2];
};
CHECK_SIZE(s_ammunition_warning_state, 0x8);
CHECK_OFFSET(s_ammunition_warning_state, weapon_index, 0x0);
CHECK_OFFSET(s_ammunition_warning_state, warning_kind, 0x4);
CHECK_OFFSET(s_ammunition_warning_state, repeat_ticks, 0x5);

/* a warning icon: ticks left of the current flash, ticks left of its fade out, and flashes left */
struct s_interface_pulse
{
	char delay;
	union { char ticks; bool is_fading; };
	char repeats;
	byte unknown03;
};
CHECK_SIZE(s_interface_pulse, 0x4);
CHECK_OFFSET(s_interface_pulse, delay, 0x0);
CHECK_OFFSET(s_interface_pulse, ticks, 0x1);
CHECK_OFFSET(s_interface_pulse, is_fading, 0x1);
CHECK_OFFSET(s_interface_pulse, repeats, 0x2);

struct s_new_hud_user
{
	real shown_shield;
	real shield_fade_time;
	long shield_update_time;
	byte unknown0c[0xc];
	s_ammunition_warning_state primary_warning;
	s_ammunition_warning_state secondary_warning;
	real shown_lead;
	s_interface_pulse pulses[9];
	long warning_sound_indices[6];
	long active_sound_mask;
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

/* the HUD's part of the game state (g_new_hud_state, 0x1e4 bytes); a shown shield of -1 means none yet */
struct s_new_hud_globals
{
	s_new_hud_user users[4];
	long text_count;
	long player_index;
	long spectated_player;
	union { s_hud_player_status *current_status; dword status_address; };
	s_player_appearance appearance;
	short quantity;
	bool is_visible;
	bool unknown1d3;
	bool unknown1d4;
	byte unknown1d5[0x1d8 - 0x1d5];
	real current;
	real target;
	real rate;
};
CHECK_SIZE(s_new_hud_globals, 0x1e4);
CHECK_OFFSET(s_new_hud_globals, users, 0x0);
CHECK_OFFSET(s_new_hud_globals, text_count, 0x1b0);
CHECK_OFFSET(s_new_hud_globals, player_index, 0x1b4);
CHECK_OFFSET(s_new_hud_globals, spectated_player, 0x1b8);
CHECK_OFFSET(s_new_hud_globals, current_status, 0x1bc);
CHECK_OFFSET(s_new_hud_globals, status_address, 0x1bc);
CHECK_OFFSET(s_new_hud_globals, appearance, 0x1c0);
CHECK_OFFSET(s_new_hud_globals, quantity, 0x1d0);
CHECK_OFFSET(s_new_hud_globals, is_visible, 0x1d2);
CHECK_OFFSET(s_new_hud_globals, unknown1d3, 0x1d3);
CHECK_OFFSET(s_new_hud_globals, unknown1d4, 0x1d4);
CHECK_OFFSET(s_new_hud_globals, current, 0x1d8);
CHECK_OFFSET(s_new_hud_globals, target, 0x1dc);
CHECK_OFFSET(s_new_hud_globals, rate, 0x1e0);

#endif

#ifndef UNIT_RECORD_H
#define UNIT_RECORD_H

#include "object_datum.h"

/* what a unit's aim is locked on, and how strongly for each hand: the end of its control input
   (s_unit_control_input) */
struct s_unit_state_tail
{
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	byte unknown0c[0x18 - 0xc];
	short aim_flags;
	byte unknown1a[2];
	real primary_aim_strength;
	real secondary_aim_strength;
};
typedef char assert_unit_state_tail_size[(sizeof(s_unit_state_tail) == 0x24) ? 1 : -1];
typedef char assert_unit_state_tail_primary_aim_strength[(offsetof(s_unit_state_tail, primary_aim_strength) == 0x1c) ? 1 : -1];
typedef char assert_unit_state_tail_secondary_aim_strength[(offsetof(s_unit_state_tail, secondary_aim_strength) == 0x20) ? 1 : -1];

/* A unit, the data of the object. Weapons, grenades and other objects are read through this struct too, for
   the fields that all objects have. type: 0 a biped, 1 a vehicle, 2 a weapon, 7 a machine.
   state_flags: bit 1 something controls the unit, so its controls are not reset each tick, bits 3 and 4 fade
   in camouflage_strength and extended_camouflage_fade, bit 5 its actor pursues aggressively, bit 6 placed
   dead, bit 12 players cannot enter its seats, bit 16 what it drops is deleted, bit 18 the function value
   0x90005a1 is off, bit 19 no reaction to damage, bit 21 it wanders, bit 22 it takes no controls from its
   driver and gunner, bits 25 and 26 its ride acceleration is above a limit, bit 27 hit on a lethal region,
   bit 28 the acceleration is smoothed more for one tick, bit 29 the flashlight is on.
   camouflage_state is for the camouflage that a player switches on: 0 ready, 1 on, 2 recovering, with the
   ticks left in camouflage_ticks. weapon_object_indices are the four weapon slots; current_weapon_index and
   next_weapon_index are the slots of the weapons in the first and second hand, and the two desired slots are
   those that the hands are to change to. */
struct s_unit_record : s_object_common_datum
{
	long actor_index;
	union { long actor_slot_index; short actor_slot; };
	dword state_flags;
	short team;
	byte unknown13a[2];
	union { long controlling_player; short controlling_player_index; };
	long previous_player_index;
	byte unknown144[4];
	union { long input_buttons; dword input_button_bits; };
	long stance_name;
	vector3f facing_goal;
	vector3f aim_goal;
	vector3f aim_direction;
	vector3f aim_angular_velocity;
	vector3f look_goal;
	union
	{
		vector3f look_vector;
		struct { real look_direction; real unknown190; byte unknown194[4]; };
	};
	vector3f look_angular_velocity;
	vector3f eye_target_point;
	vector3f throttle;
	char aiming_mode;
	byte unknown1bd[3];
	long primary_trigger_pull;
	long secondary_trigger_pull;
	union
	{
		s_unit_state_tail aim_target;
		struct
		{
			byte unknown1c8[0x1c];
			long primary_aim_strength_bits;
			long secondary_aim_strength_bits;
		};
	};
	long forced_button_ticks;
	long forced_buttons;
	byte death_delay_ticks;
	union { char weapon_drop_ticks; signed char signed_weapon_drop_ticks; };
	char first_eye_node_index;
	char second_eye_node_index;
	byte horizontal_aim_speed_fraction;
	byte unknown1f9;
	byte primary_fire_blend_ticks;
	byte secondary_fire_blend_ticks;
	short parent_seat_index;
	byte unknown1fe[0x208 - 0x1fe];
	real default_overlay_weight;
	byte unknown20c[0x210 - 0x20c];
	union
	{
		long weapon_set;
		struct
		{
			short weapon_set_version;
			union
			{
				struct { char current_weapon_index, next_weapon_index; };
				signed char weapon_slots[2];
			};
		};
	};
	union
	{
		long desired_weapon_set;
		struct
		{
			short weapon_selection_version;
			char desired_primary_slot;
			char desired_secondary_slot;
		};
	};
	long weapon_object_indices[4];
	long last_weapon_ready_time[4];
	long equipment_index;
	union { char current_grenade_index; signed char grenade_type; };
	char next_grenade_index;
	union { char grenade_counts[2]; short both_grenade_counts; };
	union { char current_magnification_step; signed char zoom_level; };
	char desired_zoom_level;
	byte unknown242;
	byte aim_speed_fraction;
	long last_weapon_input_time;
	long driver_index;
	long gunner_index;
	long unknown250;
	long unknown254;
	byte seat_impulse_ticks;
	byte unknown259;
	short last_squad_index;
	real seat_power[2];
	real flashlight_brightness;
	real flashlight_grace_time;
	real zoom_transition;
	point3f previous_ride_position;
	vector3f previous_ride_velocity;
	vector3f smoothed_ride_acceleration;
	vector3f local_ride_acceleration;
	long replicated_parent_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_index;
	real camouflage_strength;
	real extended_camouflage_fade;
	real camouflage_fade_rate;
	char camouflage_state;
	byte unknown2bd;
	short camouflage_ticks;
	byte unknown2c0[0x2c4 - 0x2c0];
	real crouch;
	word pending_damage_category;
	short damage_report_delay_ticks;
	real peak_recent_damage;
	long pending_attacker_index;
	long unknown2d4;
	real wander_angle;
	real wander_turn_rate;
	long death_time;
	real stun_strength;
	short stun_ticks;
	short recent_enemy_kill_count;
	long last_enemy_kill_time;
	byte unknown2f0[0x330 - 0x2f0];
	byte damage_codes[4];
	real boost_cycle_time;
	real boost_cooldown_time;
	short unknown33c;
	short animation_control_offset;
	short unknown340;
	short dialogue_offset;
	short actions_size;
	short actions_offset;
};
typedef char assert_unit_record_look_vector[(offsetof(s_unit_record, look_vector) == 0x18c) ? 1 : -1];
typedef char assert_unit_record_size[(sizeof(s_unit_record) == 0x348) ? 1 : -1];
typedef char assert_unit_record_actor_index[(offsetof(s_unit_record, actor_index) == 0x12c) ? 1 : -1];
typedef char assert_unit_record_actor_slot_index[(offsetof(s_unit_record, actor_slot_index) == 0x130) ? 1 : -1];
typedef char assert_unit_record_actor_slot[(offsetof(s_unit_record, actor_slot) == 0x130) ? 1 : -1];
typedef char assert_unit_record_state_flags[(offsetof(s_unit_record, state_flags) == 0x134) ? 1 : -1];
typedef char assert_unit_record_team[(offsetof(s_unit_record, team) == 0x138) ? 1 : -1];
typedef char assert_unit_record_controlling_player[(offsetof(s_unit_record, controlling_player) == 0x13c) ? 1 : -1];
typedef char assert_unit_record_controlling_player_index[(offsetof(s_unit_record, controlling_player_index) == 0x13c) ? 1 : -1];
typedef char assert_unit_record_previous_player_index[(offsetof(s_unit_record, previous_player_index) == 0x140) ? 1 : -1];
typedef char assert_unit_record_input_button_bits[(offsetof(s_unit_record, input_button_bits) == 0x148) ? 1 : -1];
typedef char assert_unit_record_facing_goal_i[(offsetof(s_unit_record, facing_goal.i) == 0x150) ? 1 : -1];
typedef char assert_unit_record_facing_goal[(offsetof(s_unit_record, facing_goal) == 0x150) ? 1 : -1];
typedef char assert_unit_record_facing_goal_j[(offsetof(s_unit_record, facing_goal.j) == 0x154) ? 1 : -1];
typedef char assert_unit_record_facing_goal_k[(offsetof(s_unit_record, facing_goal.k) == 0x158) ? 1 : -1];
typedef char assert_unit_record_aim_goal_i[(offsetof(s_unit_record, aim_goal.i) == 0x15c) ? 1 : -1];
typedef char assert_unit_record_aim_goal[(offsetof(s_unit_record, aim_goal) == 0x15c) ? 1 : -1];
typedef char assert_unit_record_aim_goal_j[(offsetof(s_unit_record, aim_goal.j) == 0x160) ? 1 : -1];
typedef char assert_unit_record_aim_goal_k[(offsetof(s_unit_record, aim_goal.k) == 0x164) ? 1 : -1];
typedef char assert_unit_record_aim_direction_i[(offsetof(s_unit_record, aim_direction.i) == 0x168) ? 1 : -1];
typedef char assert_unit_record_aim_direction[(offsetof(s_unit_record, aim_direction) == 0x168) ? 1 : -1];
typedef char assert_unit_record_aim_direction_j[(offsetof(s_unit_record, aim_direction.j) == 0x16c) ? 1 : -1];
typedef char assert_unit_record_aim_direction_k[(offsetof(s_unit_record, aim_direction.k) == 0x170) ? 1 : -1];
typedef char assert_unit_record_look_goal_i[(offsetof(s_unit_record, look_goal.i) == 0x180) ? 1 : -1];
typedef char assert_unit_record_look_goal[(offsetof(s_unit_record, look_goal) == 0x180) ? 1 : -1];
typedef char assert_unit_record_look_goal_j[(offsetof(s_unit_record, look_goal.j) == 0x184) ? 1 : -1];
typedef char assert_unit_record_look_goal_k[(offsetof(s_unit_record, look_goal.k) == 0x188) ? 1 : -1];
typedef char assert_unit_record_look_direction[(offsetof(s_unit_record, look_direction) == 0x18c) ? 1 : -1];
typedef char assert_unit_record_throttle_i[(offsetof(s_unit_record, throttle.i) == 0x1b0) ? 1 : -1];
typedef char assert_unit_record_throttle[(offsetof(s_unit_record, throttle) == 0x1b0) ? 1 : -1];
typedef char assert_unit_record_throttle_j[(offsetof(s_unit_record, throttle.j) == 0x1b4) ? 1 : -1];
typedef char assert_unit_record_throttle_k[(offsetof(s_unit_record, throttle.k) == 0x1b8) ? 1 : -1];
typedef char assert_unit_record_aim_target_target_object_index[(offsetof(s_unit_record, aim_target.target_object_index) == 0x1c8) ? 1 : -1];
typedef char assert_unit_record_primary_aim_strength_bits[(offsetof(s_unit_record, primary_aim_strength_bits) == 0x1e4) ? 1 : -1];
typedef char assert_unit_record_aim_target_primary_aim_strength[(offsetof(s_unit_record, aim_target.primary_aim_strength) == 0x1e4) ? 1 : -1];
typedef char assert_unit_record_secondary_aim_strength_bits[(offsetof(s_unit_record, secondary_aim_strength_bits) == 0x1e8) ? 1 : -1];
typedef char assert_unit_record_signed_weapon_drop_ticks[(offsetof(s_unit_record, signed_weapon_drop_ticks) == 0x1f5) ? 1 : -1];
typedef char assert_unit_record_parent_seat_index[(offsetof(s_unit_record, parent_seat_index) == 0x1fc) ? 1 : -1];
typedef char assert_unit_record_default_overlay_weight[(offsetof(s_unit_record, default_overlay_weight) == 0x208) ? 1 : -1];
typedef char assert_unit_record_weapon_set[(offsetof(s_unit_record, weapon_set) == 0x210) ? 1 : -1];
typedef char assert_unit_record_weapon_set_version[(offsetof(s_unit_record, weapon_set_version) == 0x210) ? 1 : -1];
typedef char assert_unit_record_current_weapon_index[(offsetof(s_unit_record, current_weapon_index) == 0x212) ? 1 : -1];
typedef char assert_unit_record_primary_slot[(offsetof(s_unit_record, weapon_slots) == 0x212) ? 1 : -1];
typedef char assert_unit_record_next_weapon_index[(offsetof(s_unit_record, next_weapon_index) == 0x213) ? 1 : -1];
typedef char assert_unit_record_desired_weapon_set[(offsetof(s_unit_record, desired_weapon_set) == 0x214) ? 1 : -1];
typedef char assert_unit_record_weapon_selection_version[(offsetof(s_unit_record, weapon_selection_version) == 0x214) ? 1 : -1];
typedef char assert_unit_record_weapon_object_indices_0[(offsetof(s_unit_record, weapon_object_indices) == 0x218) ? 1 : -1];
typedef char assert_unit_record_grenade_type[(offsetof(s_unit_record, grenade_type) == 0x23c) ? 1 : -1];
typedef char assert_unit_record_both_grenade_counts[(offsetof(s_unit_record, both_grenade_counts) == 0x23e) ? 1 : -1];
typedef char assert_unit_record_zoom_level[(offsetof(s_unit_record, zoom_level) == 0x240) ? 1 : -1];
typedef char assert_unit_record_last_weapon_input_time[(offsetof(s_unit_record, last_weapon_input_time) == 0x244) ? 1 : -1];
typedef char assert_unit_record_driver_index[(offsetof(s_unit_record, driver_index) == 0x248) ? 1 : -1];
typedef char assert_unit_record_gunner_index[(offsetof(s_unit_record, gunner_index) == 0x24c) ? 1 : -1];
typedef char assert_unit_record_unknown250[(offsetof(s_unit_record, unknown250) == 0x250) ? 1 : -1];
typedef char assert_unit_record_unknown254[(offsetof(s_unit_record, unknown254) == 0x254) ? 1 : -1];
typedef char assert_unit_record_replicated_parent_index[(offsetof(s_unit_record, replicated_parent_index) == 0x2a0) ? 1 : -1];
typedef char assert_unit_record_replicated_seat_index[(offsetof(s_unit_record, replicated_seat_index) == 0x2a4) ? 1 : -1];
typedef char assert_unit_record_replicated_player_index[(offsetof(s_unit_record, replicated_player_index) == 0x2a8) ? 1 : -1];
typedef char assert_unit_record_replicated_actor_index[(offsetof(s_unit_record, replicated_actor_index) == 0x2ac) ? 1 : -1];
typedef char assert_unit_record_camouflage_strength[(offsetof(s_unit_record, camouflage_strength) == 0x2b0) ? 1 : -1];
typedef char assert_unit_record_camouflage_fade_rate[(offsetof(s_unit_record, camouflage_fade_rate) == 0x2b8) ? 1 : -1];
typedef char assert_unit_record_death_time[(offsetof(s_unit_record, death_time) == 0x2e0) ? 1 : -1];
typedef char assert_unit_record_stun_strength[(offsetof(s_unit_record, stun_strength) == 0x2e4) ? 1 : -1];
typedef char assert_unit_record_dialogue_offset[(offsetof(s_unit_record, dialogue_offset) == 0x342) ? 1 : -1];
typedef char assert_unit_record_actions_offset[(offsetof(s_unit_record, actions_offset) == 0x346) ? 1 : -1];

struct s_biped_record : s_unit_record
{
	union { word biped_flags; byte biped_flags_low; };
	byte animation_movement_class;
	byte ragdoll_mode;
	short landing_kind;
	byte landing_ticks;
	byte landing_duration_ticks;
	byte unknown350[0x399 - 0x350];
	signed char airborne_ticks;
	byte unknown39a[0x3d8 - 0x39a];
	long character_definition_index;
	byte physics_mode;
	byte unknown3dd[3];
	long physics_object_index;
	long carrier_object_index;
	long settled_carrier_index;
	long flight_recovery_ticks;
};
typedef char assert_biped_record_size[(sizeof(s_biped_record) == 0x3f0) ? 1 : -1];
typedef char assert_biped_record_biped_flags_low[(offsetof(s_biped_record, biped_flags_low) == 0x348) ? 1 : -1];
typedef char assert_biped_record_biped_flags[(offsetof(s_biped_record, biped_flags) == 0x348) ? 1 : -1];
typedef char assert_biped_record_landing_kind[(offsetof(s_biped_record, landing_kind) == 0x34c) ? 1 : -1];
typedef char assert_biped_record_landing_ticks[(offsetof(s_biped_record, landing_ticks) == 0x34e) ? 1 : -1];
typedef char assert_biped_record_landing_duration_ticks[(offsetof(s_biped_record, landing_duration_ticks) == 0x34f) ? 1 : -1];
typedef char assert_biped_record_airborne_ticks[(offsetof(s_biped_record, airborne_ticks) == 0x399) ? 1 : -1];
typedef char assert_biped_record_character_definition_index[(offsetof(s_biped_record, character_definition_index) == 0x3d8) ? 1 : -1];
typedef char assert_biped_record_carrier_object_index[(offsetof(s_biped_record, carrier_object_index) == 0x3e4) ? 1 : -1];
typedef char assert_biped_record_settled_carrier_index[(offsetof(s_biped_record, settled_carrier_index) == 0x3e8) ? 1 : -1];
typedef char assert_biped_record_flight_recovery_ticks[(offsetof(s_biped_record, flight_recovery_ticks) == 0x3ec) ? 1 : -1];

struct s_vehicle_record : s_unit_record
{
	byte vehicle_flags_low;
	byte unknown349[3];
	byte airborne_ticks;
	byte unknown34d[2];
	byte contact_ticks;
	byte unknown350[0x370 - 0x350];
	real unknown370;
	byte unknown374[0x3a0 - 0x374];
	union { long squad_index; word squad_index_low; };
	long next_squad_vehicle_index;
	long starting_location_name;
};
typedef char assert_vehicle_record_size[(sizeof(s_vehicle_record) == 0x3ac) ? 1 : -1];
typedef char assert_vehicle_record_airborne_ticks[(offsetof(s_vehicle_record, airborne_ticks) == 0x34c) ? 1 : -1];
typedef char assert_vehicle_record_unknown370[(offsetof(s_vehicle_record, unknown370) == 0x370) ? 1 : -1];
typedef char assert_vehicle_record_squad_index[(offsetof(s_vehicle_record, squad_index) == 0x3a0) ? 1 : -1];
typedef char assert_vehicle_record_squad_index_low[(offsetof(s_vehicle_record, squad_index_low) == 0x3a0) ? 1 : -1];
typedef char assert_vehicle_record_next_squad_vehicle_index[(offsetof(s_vehicle_record, next_squad_vehicle_index) == 0x3a4) ? 1 : -1];
typedef char assert_vehicle_record_vehicle_flags_low[(offsetof(s_vehicle_record, vehicle_flags_low) == 0x348) ? 1 : -1];
typedef char assert_vehicle_record_contact_ticks[(offsetof(s_vehicle_record, contact_ticks) == 0x34f) ? 1 : -1];

#define UNIT_RECORD_AT(index) ((s_unit_record *)OBJECT_DATUM_AT(index))

#endif

#ifndef UNIT_RECORD_H
#define UNIT_RECORD_H

#include "unit_aim_target.h"
#include "object_datum.h"
#include "layout_checks.h"

// Bits of state_flags shared by scripts, units and damage handling.
enum
{
	_unit_extended_camouflage_bit = 4,
	_unit_suppress_idle_turn_bit = 11,
	_unit_block_player_entry_bit = 12,
	_unit_delete_drops_bit = 16,
	_unit_suppress_function_bit = 18,
	_unit_motion_stopped_bit = 20,
	_unit_require_team_one_damage_bit = 31
};

enum { k_unit_damage_source_count = 4 };

struct s_unit_damage_source
{
	long time;
	real amount;
	long object_index;
	long player_index;
};

CHECK_SIZE(s_unit_damage_source, 0x10);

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
   secondary_weapon_index are the slots of the weapons in the first and second hand, and the two desired slots are
   those that the hands are to change to. */
struct s_unit_record : s_object_common_datum
{
	long actor_index;
	union { long actor_slot_index; short actor_slot; };
	union
	{
		dword state_flags;
		struct
		{
			dword : 16;
			dword delete_dropped_items : 1;
			dword : 2;
			dword hit_reactions_disabled : 1;
			dword : 12;
		};
	};
	short team;
	short last_noise_priority;
	union { long controlling_player; short controlling_player_index; };
	long previous_player_index;
	long last_noise_time;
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
				struct { char current_weapon_index, secondary_weapon_index; };
				signed char weapon_slots[2];
				char current_weapon_indices[2];
			};
		};
	};
	union
	{
		long desired_weapon_set;
		struct
		{
			short weapon_selection_version;
			union
			{
				struct { char desired_primary_slot, desired_secondary_slot; };
				char desired_slots[2];
			};
		};
	};
	long weapon_object_indices[4];
	long last_weapon_ready_time[4];
	long equipment_index;
	union { char current_grenade_index; signed char grenade_type; };
	char next_grenade_index;
	union { char grenade_counts[2]; short both_grenade_counts; };
	union { char current_zoom_level; signed char zoom_level; };
	char desired_zoom_level;
	byte unknown242;
	byte aim_speed_fraction;
	long last_weapon_input_time;
	long driver_index;
	long gunner_index;
	// Both leaving a seat and flipping a vehicle update this pair.
	long last_vehicle_index;
	long last_vehicle_interaction_time;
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
	s_unit_damage_source damage_sources[k_unit_damage_source_count];
	byte damage_codes[k_unit_damage_source_count];
	real boost_cycle_time;
	real boost_cooldown_time;
	short animation_control_size;
	short animation_control_offset;
	short dialogue_size;
	short dialogue_offset;
	short actions_size;
	short actions_offset;
};
CHECK_OFFSET(s_unit_record, look_vector, 0x18c);
CHECK_OFFSET(s_unit_record, primary_fire_blend_ticks, 0x1fa);
CHECK_OFFSET(s_unit_record, secondary_fire_blend_ticks, 0x1fb);
CHECK_OFFSET(s_unit_record, desired_slots, 0x216);
CHECK_OFFSET(s_unit_record, seat_impulse_ticks, 0x258);
CHECK_OFFSET(s_unit_record, smoothed_ride_acceleration, 0x288);
CHECK_OFFSET(s_unit_record, local_ride_acceleration, 0x294);
CHECK_SIZE(s_unit_record, 0x348);
CHECK_OFFSET(s_unit_record, damage_sources, 0x2f0);
CHECK_OFFSET(s_unit_record, actor_index, 0x12c);
CHECK_OFFSET(s_unit_record, actor_slot_index, 0x130);
CHECK_OFFSET(s_unit_record, actor_slot, 0x130);
CHECK_OFFSET(s_unit_record, state_flags, 0x134);
CHECK_OFFSET(s_unit_record, team, 0x138);
CHECK_OFFSET(s_unit_record, last_noise_priority, 0x13a);
CHECK_OFFSET(s_unit_record, last_noise_time, 0x144);
CHECK_OFFSET(s_unit_record, controlling_player, 0x13c);
CHECK_OFFSET(s_unit_record, controlling_player_index, 0x13c);
CHECK_OFFSET(s_unit_record, previous_player_index, 0x140);
CHECK_OFFSET(s_unit_record, input_button_bits, 0x148);
CHECK_OFFSET(s_unit_record, facing_goal.i, 0x150);
CHECK_OFFSET(s_unit_record, facing_goal, 0x150);
CHECK_OFFSET(s_unit_record, facing_goal.j, 0x154);
CHECK_OFFSET(s_unit_record, facing_goal.k, 0x158);
CHECK_OFFSET(s_unit_record, aim_goal.i, 0x15c);
CHECK_OFFSET(s_unit_record, aim_goal, 0x15c);
CHECK_OFFSET(s_unit_record, aim_goal.j, 0x160);
CHECK_OFFSET(s_unit_record, aim_goal.k, 0x164);
CHECK_OFFSET(s_unit_record, aim_direction.i, 0x168);
CHECK_OFFSET(s_unit_record, aim_direction, 0x168);
CHECK_OFFSET(s_unit_record, aim_direction.j, 0x16c);
CHECK_OFFSET(s_unit_record, aim_direction.k, 0x170);
CHECK_OFFSET(s_unit_record, look_goal.i, 0x180);
CHECK_OFFSET(s_unit_record, look_goal, 0x180);
CHECK_OFFSET(s_unit_record, look_goal.j, 0x184);
CHECK_OFFSET(s_unit_record, look_goal.k, 0x188);
CHECK_OFFSET(s_unit_record, look_direction, 0x18c);
CHECK_OFFSET(s_unit_record, throttle.i, 0x1b0);
CHECK_OFFSET(s_unit_record, throttle, 0x1b0);
CHECK_OFFSET(s_unit_record, throttle.j, 0x1b4);
CHECK_OFFSET(s_unit_record, throttle.k, 0x1b8);
CHECK_OFFSET(s_unit_record, aim_target.target_object_index, 0x1c8);
CHECK_OFFSET(s_unit_record, primary_aim_strength_bits, 0x1e4);
CHECK_OFFSET(s_unit_record, aim_target.primary_aim_strength, 0x1e4);
CHECK_OFFSET(s_unit_record, secondary_aim_strength_bits, 0x1e8);
CHECK_OFFSET(s_unit_record, signed_weapon_drop_ticks, 0x1f5);
CHECK_OFFSET(s_unit_record, parent_seat_index, 0x1fc);
CHECK_OFFSET(s_unit_record, default_overlay_weight, 0x208);
CHECK_OFFSET(s_unit_record, weapon_set, 0x210);
CHECK_OFFSET(s_unit_record, weapon_set_version, 0x210);
CHECK_OFFSET(s_unit_record, current_weapon_index, 0x212);
CHECK_OFFSET(s_unit_record, weapon_slots, 0x212);
CHECK_OFFSET(s_unit_record, secondary_weapon_index, 0x213);
CHECK_OFFSET(s_unit_record, desired_weapon_set, 0x214);
CHECK_OFFSET(s_unit_record, weapon_selection_version, 0x214);
CHECK_OFFSET(s_unit_record, weapon_object_indices, 0x218);
CHECK_OFFSET(s_unit_record, last_weapon_ready_time, 0x228);
CHECK_OFFSET(s_unit_record, grenade_type, 0x23c);
CHECK_OFFSET(s_unit_record, both_grenade_counts, 0x23e);
CHECK_OFFSET(s_unit_record, zoom_level, 0x240);
CHECK_OFFSET(s_unit_record, last_weapon_input_time, 0x244);
CHECK_OFFSET(s_unit_record, driver_index, 0x248);
CHECK_OFFSET(s_unit_record, gunner_index, 0x24c);
CHECK_OFFSET(s_unit_record, last_vehicle_index, 0x250);
CHECK_OFFSET(s_unit_record, last_vehicle_interaction_time, 0x254);
CHECK_OFFSET(s_unit_record, replicated_parent_index, 0x2a0);
CHECK_OFFSET(s_unit_record, replicated_seat_index, 0x2a4);
CHECK_OFFSET(s_unit_record, replicated_player_index, 0x2a8);
CHECK_OFFSET(s_unit_record, replicated_actor_index, 0x2ac);
CHECK_OFFSET(s_unit_record, camouflage_strength, 0x2b0);
CHECK_OFFSET(s_unit_record, camouflage_fade_rate, 0x2b8);
CHECK_OFFSET(s_unit_record, death_time, 0x2e0);
CHECK_OFFSET(s_unit_record, stun_strength, 0x2e4);
CHECK_OFFSET(s_unit_record, dialogue_offset, 0x342);
CHECK_OFFSET(s_unit_record, actions_offset, 0x346);

enum e_biped_physics_mode
{
	_biped_physics_walking = 1,
	_biped_physics_flying = 2,
	_biped_physics_ragdoll = 3,
	_biped_physics_animation = 4,
	_biped_physics_vertical_animation = 5,
	_biped_physics_lunge = 6
};

/* s_biped_record.ragdoll_mode. A frozen body stays in its pose. */
enum
{
	_ragdoll_inactive = 0,
	_ragdoll_active = 1,
	_ragdoll_frozen = 2
};

struct s_biped_motion_flags
{
	word is_airborne : 1;
	word : 15;
};
CHECK_SIZE(s_biped_motion_flags, 2);

struct s_biped_record : s_unit_record
{
	union { word biped_flags; byte biped_flags_low; s_biped_motion_flags motion_flags; };
	byte animation_movement_class;
	byte ragdoll_mode;
	short landing_kind;
	byte landing_ticks;
	byte landing_duration_ticks;
	long ground_probe_time;
	long ground_surface_index;
	long ground_sector_index;
	long ground_instance_index;
	long ground_object_index;
	long ground_bsp_key;
	byte unknown368[0x390 - 0x368];
	long melee_target_index;
	byte unknown394[0x399 - 0x394];
	signed char airborne_ticks;
	byte unknown39a[0x39d - 0x39a];
	byte biped_stun_ticks;
	byte unknown39e;
	byte footstep_scale;
	byte unknown3a0[0x3c8 - 0x3a0];
	bool has_camera_offset;
	byte unknown3c9[3];
	point3f camera_head_offset;
	long character_definition_index;
	byte physics_mode;
	byte unknown3dd[3];
	long physics_object_index;
	long carrier_object_index;
	long settled_carrier_index;
	// Flight and melee use the same space for their mode-specific timers.
	union { long flight_recovery_ticks; long lunge_ticks_left; };
};
CHECK_SIZE(s_biped_record, 0x3f0);
CHECK_OFFSET(s_biped_record, biped_flags_low, 0x348);
CHECK_OFFSET(s_biped_record, biped_flags, 0x348);
CHECK_OFFSET(s_biped_record, landing_kind, 0x34c);
CHECK_OFFSET(s_biped_record, landing_ticks, 0x34e);
CHECK_OFFSET(s_biped_record, landing_duration_ticks, 0x34f);
CHECK_OFFSET(s_biped_record, ragdoll_mode, 0x34b);
CHECK_OFFSET(s_biped_record, ground_probe_time, 0x350);
CHECK_OFFSET(s_biped_record, ground_bsp_key, 0x364);
CHECK_OFFSET(s_biped_record, melee_target_index, 0x390);
CHECK_OFFSET(s_biped_record, airborne_ticks, 0x399);
CHECK_OFFSET(s_biped_record, biped_stun_ticks, 0x39d);
CHECK_OFFSET(s_biped_record, footstep_scale, 0x39f);
CHECK_OFFSET(s_biped_record, has_camera_offset, 0x3c8);
CHECK_OFFSET(s_biped_record, camera_head_offset, 0x3cc);
CHECK_OFFSET(s_biped_record, physics_mode, 0x3dc);
CHECK_OFFSET(s_biped_record, character_definition_index, 0x3d8);
CHECK_OFFSET(s_biped_record, carrier_object_index, 0x3e4);
CHECK_OFFSET(s_biped_record, settled_carrier_index, 0x3e8);
CHECK_OFFSET(s_biped_record, flight_recovery_ticks, 0x3ec);
CHECK_OFFSET(s_biped_record, lunge_ticks_left, 0x3ec);

struct s_vehicle_record : s_unit_record
{
	union
	{
		byte vehicle_flags_low;
		word driving_flags;
	};
	byte unknown34a[2];
	byte airborne_ticks;
	byte flip_mode;
	byte flip_ticks;
	byte contact_ticks;
	byte trick;
	byte trick_ticks;
	byte unknown352[0x370 - 0x352];
	union { real traction_fraction; real lift_speed; };
	byte unknown374[0x38e - 0x374];
	word contact_flags; // Set for each contact that slides or misses the ground.
	byte unknown390[0x3a0 - 0x390];
	union { long squad_index; word squad_index_low; };
	long next_squad_vehicle_index;
	long starting_location_name;
};
CHECK_OFFSET(s_vehicle_record, driving_flags, 0x348);
CHECK_OFFSET(s_vehicle_record, flip_mode, 0x34d);
CHECK_OFFSET(s_vehicle_record, flip_ticks, 0x34e);
CHECK_SIZE(s_vehicle_record, 0x3ac);
CHECK_OFFSET(s_vehicle_record, airborne_ticks, 0x34c);
CHECK_OFFSET(s_vehicle_record, trick, 0x350);
CHECK_OFFSET(s_vehicle_record, trick_ticks, 0x351);
CHECK_OFFSET(s_vehicle_record, traction_fraction, 0x370);
CHECK_OFFSET(s_vehicle_record, contact_flags, 0x38e);
CHECK_OFFSET(s_vehicle_record, squad_index, 0x3a0);
CHECK_OFFSET(s_vehicle_record, squad_index_low, 0x3a0);
CHECK_OFFSET(s_vehicle_record, next_squad_vehicle_index, 0x3a4);
CHECK_OFFSET(s_vehicle_record, vehicle_flags_low, 0x348);
CHECK_OFFSET(s_vehicle_record, contact_ticks, 0x34f);

#define UNIT_RECORD_AT(index) ((s_unit_record *)OBJECT_DATUM_AT(index))

#endif

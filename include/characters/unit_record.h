/* Every biped and vehicle keeps its controls, weapons, riders and damage history in the object pool.
   Start with s_unit_record for the fields they share. s_biped_record adds ground contact and movement.
   s_vehicle_record adds driving, suspension and squad state.
   The biped and vehicle records here stop short of the full records in bipeds.cpp and vehicles.cpp. */

#ifndef UNIT_RECORD_H
#define UNIT_RECORD_H

#include "unit_aim_target.h"
#include "unit_object_type.h"
#include "object_datum.h"
#include "layout_checks.h"

/* The bits of s_unit_record::state_flags. The acceleration of a rough ride is over one of the two limits that the tag
   sets for the seat, or for a unit on foot. */
enum
{
	_unit_active_bit = 0, /* set and cleared by unit_set_active */
	_unit_controlled_bit = 1, /* Without it, the unit resets its own controls unless it wanders. Scripts can set it. */
	_unit_camouflage_active_bit = 3, /* Normal camouflage fades in, or out while the bit is clear. */
	_unit_extended_camouflage_bit = 4, /* the same for a second fade with a fixed rate of its own */
	_unit_aggressive_bit = 5, /* The actor pursues aggressively. The unit takes at most a soft flinch. */
	_unit_placed_dead_bit = 6, /* The level places the unit as a body. */
	_unit_ignored_by_ai_bit = 7,
	_unit_target_priority_bonus_bit = 8, /* The AI prefers the unit as a target. */
	_unit_fall_immune_bit = 9, /* Falls do not hurt the biped. */
	_unit_suppress_idle_turn_bit = 11, /* An idle biped does not step round on the spot. */
	_unit_block_player_entry_bit = 12, /* Players cannot get in. */
	_unit_camouflage_toggle_bit = 15, /* flips each time the player presses the camouflage button */
	_unit_delete_drops_bit = 16, /* What the unit drops disappears. */
	_unit_alternate_camera_bit = 17, /* The following camera requests its second track if available. */
	_unit_suppress_living_function_bit = 18, /* The function "living" reports zero even while the unit is alive. */
	_unit_ignore_reaction_bit = 19, /* A hit causes neither a flinch nor an impulse. */
	_unit_motion_stopped_bit = 20, /* unit_set_motion_stopped clears velocity when it sets or clears this bit. */
	_unit_wander_bit = 21, /* The unit wanders, using its actor's movement direction when available. */
	_unit_ignore_crew_controls_bit = 22, /* The driver's and gunner's controls do not reach the vehicle. */
	_unit_crouching_bit = 23,
	_unit_eyes_follow_player_bit = 24, /* The eyes follow the first local player's camera unless given a target. */
	_unit_ride_blocks_actions_bit = 25, /* The ride is too rough for actions such as a reload. */
	_unit_ride_unseats_rider_bit = 26, /* The ride is so rough that the rider has to leave the seat. */
	_unit_hit_lethal_region_bit = 27, /* set by a lethal region hit or a scripted ragdoll death */
	_unit_smooth_acceleration_bit = 28, /* The ride's acceleration is smoothed more for one tick. */
	_unit_flashlight_bit = 29,
	_unit_shows_on_motion_sensor_bit = 30, /* The player's controls report movement to the motion sensor. */
	/* In the campaign, a unit that owns the damage must be on the players' team.
	   Use its gunner's team if it has one. Damage without a unit owner still counts. */
	_unit_only_hurt_by_player_team_bit = 31,
	k_unit_active_flag = 1 << _unit_active_bit,
	k_unit_camouflage_active = 1 << _unit_camouflage_active_bit
};

/* s_unit_record::camouflage_state, for the camouflage that a player switches on */
enum
{
	_camouflage_ready = 0,
	_camouflage_on = 1,
	_camouflage_recovering = 2
};

enum
{
	k_unit_damage_source_count = 4,
	k_unit_seat_power_count = 2,
	k_vehicle_suspension_words = 2
};

enum e_biped_physics_mode
{
	_biped_physics_walking = 1,
	_biped_physics_flying = 2,
	_biped_physics_fallen = 3,  /* dead or knocked down. ragdoll_mode says whether its ragdoll runs. */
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

/* The victim accumulates damage by attacker. A full list protects its largest contributor
   and replaces the oldest of the others. */
struct s_unit_damage_source
{
	long time; /* Game tick of the last hit, or NONE for an empty entry. */
	real amount;
	long object_index;
	long player_index;
};

CHECK_SIZE(s_unit_damage_source, 0x10);

/* Shared part of a biped or vehicle. Indices of absent controllers, riders and equipment are NONE.
   Timestamps are game ticks. Animation, dialogue and action blocks follow the fixed data.
   For other objects only the inherited s_object_common_datum fields apply. */
struct s_unit_record : s_object_common_datum
{
	long actor_index;
	/* One of the simulation's control slots for actors, or NONE. */
	union
	{
		long actor_slot_index;
		short actor_slot;
	};
	union
	{
		dword state_flags; /* The bits from _unit_active_bit to _unit_only_hurt_by_player_team_bit stand above. */
		struct /* two of these bits by name: _unit_delete_drops_bit and _unit_ignore_reaction_bit */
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
	/* The long holds the full player reference. The short reads the slot number from its low
	   half for network updates. */
	union
	{
		long controlling_player;
		short controlling_player_index;
	};
	long previous_player_index;
	long last_noise_time;

	/* Controls for this tick. The unit can turn its head independently of its aim. */
	long input_buttons;
	long stance_name; /* Animation mode from the control input. */
	vector3f facing_goal;
	vector3f aim_goal;
	vector3f aim_direction;
	vector3f aim_angular_velocity; /* Turn axis scaled by radians per second. */
	vector3f look_goal;
	union
	{
		vector3f look_vector;
		struct
		{
			real look_direction; /* First component. Some callers take its address as a vector. */
			real look_direction_j;
			byte look_direction_k_bits[sizeof(real)];
		};
	};
	vector3f look_angular_velocity; /* Turn axis scaled by radians per second. */
	vector3f eye_target_point;
	vector3f throttle;
	char aiming_mode; /* _unit_aim_default or _unit_aim_casual (unit_object_type.h). A recorded animation can store any value. */
	byte unknown1bd[3];
	long main_fire_pull; /* How far the trigger for each hand is pulled, as the bits of a real. */
	long offhand_fire_pull;
	union
	{
		s_unit_aim_target aim_target;
		struct
		{
			byte unknown1c8[0x1c]; /* Skip the target and flags to read the two strengths as bits. */
			long primary_aim_strength_bits;
			long secondary_aim_strength_bits;
		};
	};
	long forced_button_ticks;
	long forced_buttons;
	byte death_delay_ticks;
	union
	{
		char weapon_drop_ticks;
		signed char signed_weapon_drop_ticks;
	};
	char first_eye_node_index; /* Either eye node can be NONE. */
	char second_eye_node_index;
	byte horizontal_aim_speed_fraction; /* 0 to 255 for zero to full speed. */
	byte unknown1f9;
	byte primary_fire_blend_ticks;
	byte secondary_fire_blend_ticks;
	short parent_seat_index; /* NONE if the unit is not in a seat. */
	byte unknown1fe[0x208 - 0x1fe];
	real default_overlay_weight;
	byte unknown20c[0x210 - 0x20c];

	/* Each hand selects an inventory slot or NONE. A new inventory version invalidates old input.
	   weapon_slots and current_slots are the same two slots, as signed and as plain characters.
	   In weapon_holder.cpp, s_holder_weapon_slots places these slots over the weapon triggers. */
	union
	{
		long weapon_set;
		struct
		{
			short weapon_set_version;
			union
			{
				struct
				{
					char primary_weapon_slot;
					char secondary_weapon_slot;
				};
				signed char weapon_slots[k_unit_hand_count];
				char current_slots[k_unit_hand_count];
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
				struct
				{
					char desired_primary_slot;
					char desired_secondary_slot;
				};
				char desired_slots[k_unit_hand_count];
			};
		};
	};
	long weapon_object_indices[k_unit_weapon_slot_count]; /* NONE for empty slots. */
	long last_weapon_ready_time[k_unit_weapon_slot_count];
	long equipment_index;

	/* Both grenade and zoom selections start at NONE. Zoom levels count from zero. */
	signed char current_grenade_index;
	char next_grenade_index;
	union
	{
		char grenade_counts[k_unit_grenade_type_count];
		short both_grenade_counts;
	};
	signed char current_zoom_level;
	char desired_zoom_level;
	byte unknown242;
	byte aim_speed_fraction; /* 0 to 255 for zero to full speed. */
	long last_weapon_input_time;

	long driver_index;
	long gunner_index;
	/* Both leaving a seat and flipping a vehicle update this pair. */
	long last_vehicle_index;
	long last_vehicle_interaction_time;
	char seat_impulse_ticks;
	byte unknown259;
	short last_squad_index;
	real seat_power[k_unit_seat_power_count]; /* Driver then gunner, fading between 0 and 1. */
	real flashlight_brightness;
	real flashlight_grace_time; /* Seconds left. */
	real zoom_transition;

	/* Successive positions give the rider acceleration along forward, left and up. */
	point3f previous_ride_position;
	vector3f previous_ride_velocity;
	vector3f smoothed_ride_acceleration;
	vector3f local_ride_acceleration;

	/* Last seat and controller received from the host. NONE clears the assignment. */
	long replicated_parent_index;
	short replicated_seat_index;
	byte unknown2a6[2];
	long replicated_player_index;
	long replicated_actor_slot_index;

	real camouflage_strength; /* 0 to 1. */
	real extended_camouflage_fade;
	real camouflage_fade_rate; /* Change in strength per second. */
	char camouflage_state; /* _camouflage_ready, _camouflage_on or _camouflage_recovering, for a player's camouflage */
	byte unknown2bd;
	short camouflage_ticks; /* Time left in the current phase. */
	byte unknown2c0[0x2c4 - 0x2c0];
	real crouch; /* 0 standing, 1 crouched. */

	/* A hit delays the AI report if lingering body and shield damage add up to more than zero.
	   For these hits the unit keeps the highest sum, the latest category and the last attacker
	   whose object index is not NONE. */
	word pending_damage_category;
	short damage_report_delay_ticks;
	real peak_recent_damage;
	long pending_attacker_index;
	long unused2d4; /* Initialized to NONE. No code reads it. */
	real wander_angle; /* Radians from actor movement, or from world forward without it. */
	real wander_turn_rate; /* Radians per second. */
	long death_time; /* NONE while alive before the first death. */
	real stun_strength;
	short stun_ticks;
	short recent_enemy_kill_count;
	long last_enemy_kill_time;
	s_unit_damage_source damage_sources[k_unit_damage_source_count];
	byte damage_codes[k_unit_damage_source_count]; /* Kind of the last damage from the attacker in the same entry of damage_sources.
	   e_damage_reporting_kind in damage.h names the kinds. The high two bits are a modifier. */
	real boost_cycle_time; /* Seconds spent boosting, then seconds left in recovery and cooldown. */
	real boost_cooldown_time; /* Duration of the cooldown alone, held constant until the cycle ends. */

	/* Sizes and offsets in bytes. Each offset is relative to the start of the object. */
	short animation_control_size;
	short animation_control_offset;
	short dialogue_size;
	short dialogue_offset;
	short actions_size;
	short actions_offset;
};
CHECK_OFFSET(s_unit_record, actor_index, 0x12c);
CHECK_OFFSET(s_unit_record, actor_slot_index, 0x130);
CHECK_OFFSET(s_unit_record, actor_slot, 0x130);
CHECK_OFFSET(s_unit_record, state_flags, 0x134);
CHECK_OFFSET(s_unit_record, team, 0x138);
CHECK_OFFSET(s_unit_record, last_noise_priority, 0x13a);
CHECK_OFFSET(s_unit_record, controlling_player, 0x13c);
CHECK_OFFSET(s_unit_record, controlling_player_index, 0x13c);
CHECK_OFFSET(s_unit_record, previous_player_index, 0x140);
CHECK_OFFSET(s_unit_record, last_noise_time, 0x144);
CHECK_OFFSET(s_unit_record, input_buttons, 0x148);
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
CHECK_OFFSET(s_unit_record, look_vector, 0x18c);
CHECK_OFFSET(s_unit_record, look_direction, 0x18c);
CHECK_OFFSET(s_unit_record, look_direction_j, 0x190);
CHECK_OFFSET(s_unit_record, look_direction_k_bits, 0x194);
CHECK_OFFSET(s_unit_record, throttle.i, 0x1b0);
CHECK_OFFSET(s_unit_record, throttle, 0x1b0);
CHECK_OFFSET(s_unit_record, throttle.j, 0x1b4);
CHECK_OFFSET(s_unit_record, throttle.k, 0x1b8);
CHECK_OFFSET(s_unit_record, aim_target.target_object_index, 0x1c8);
CHECK_OFFSET(s_unit_record, primary_aim_strength_bits, 0x1e4);
CHECK_OFFSET(s_unit_record, aim_target.primary_aim_strength, 0x1e4);
CHECK_OFFSET(s_unit_record, secondary_aim_strength_bits, 0x1e8);
CHECK_OFFSET(s_unit_record, signed_weapon_drop_ticks, 0x1f5);
CHECK_OFFSET(s_unit_record, primary_fire_blend_ticks, 0x1fa);
CHECK_OFFSET(s_unit_record, secondary_fire_blend_ticks, 0x1fb);
CHECK_OFFSET(s_unit_record, parent_seat_index, 0x1fc);
CHECK_OFFSET(s_unit_record, default_overlay_weight, 0x208);
CHECK_OFFSET(s_unit_record, weapon_set, 0x210);
CHECK_OFFSET(s_unit_record, weapon_set_version, 0x210);
CHECK_OFFSET(s_unit_record, primary_weapon_slot, 0x212);
CHECK_OFFSET(s_unit_record, weapon_slots, 0x212);
CHECK_OFFSET(s_unit_record, secondary_weapon_slot, 0x213);
CHECK_OFFSET(s_unit_record, desired_weapon_set, 0x214);
CHECK_OFFSET(s_unit_record, weapon_selection_version, 0x214);
CHECK_OFFSET(s_unit_record, desired_slots, 0x216);
CHECK_OFFSET(s_unit_record, weapon_object_indices, 0x218);
CHECK_OFFSET(s_unit_record, last_weapon_ready_time, 0x228);
CHECK_OFFSET(s_unit_record, current_grenade_index, 0x23c);
CHECK_OFFSET(s_unit_record, both_grenade_counts, 0x23e);
CHECK_OFFSET(s_unit_record, current_zoom_level, 0x240);
CHECK_OFFSET(s_unit_record, last_weapon_input_time, 0x244);
CHECK_OFFSET(s_unit_record, driver_index, 0x248);
CHECK_OFFSET(s_unit_record, gunner_index, 0x24c);
CHECK_OFFSET(s_unit_record, last_vehicle_index, 0x250);
CHECK_OFFSET(s_unit_record, last_vehicle_interaction_time, 0x254);
CHECK_OFFSET(s_unit_record, seat_impulse_ticks, 0x258);
CHECK_OFFSET(s_unit_record, smoothed_ride_acceleration, 0x288);
CHECK_OFFSET(s_unit_record, local_ride_acceleration, 0x294);
CHECK_OFFSET(s_unit_record, replicated_parent_index, 0x2a0);
CHECK_OFFSET(s_unit_record, replicated_seat_index, 0x2a4);
CHECK_OFFSET(s_unit_record, replicated_player_index, 0x2a8);
CHECK_OFFSET(s_unit_record, replicated_actor_slot_index, 0x2ac);
CHECK_OFFSET(s_unit_record, camouflage_strength, 0x2b0);
CHECK_OFFSET(s_unit_record, camouflage_fade_rate, 0x2b8);
CHECK_OFFSET(s_unit_record, death_time, 0x2e0);
CHECK_OFFSET(s_unit_record, stun_strength, 0x2e4);
CHECK_OFFSET(s_unit_record, damage_sources, 0x2f0);
CHECK_OFFSET(s_unit_record, dialogue_offset, 0x342);
CHECK_OFFSET(s_unit_record, actions_offset, 0x346);
CHECK_SIZE(s_unit_record, 0x348);

/* This view of s_object_header_datum uses an s_unit_record pointer to match the original's code.
   The object need not be a unit. The weapon lookups of scripted animation use only definition_index,
   which all objects share. Several firing paths in weapons.cpp keep a particular header table across callbacks.
   units.cpp and unit_eye_position.cpp use their own object pointer types. */
struct s_unit_header
{
	byte unknown00[8];
	s_unit_record *unit;
};
CHECK_SIZE(s_unit_header, 0xc);

/* The low bit of the biped flags records loss of ground support. bipeds.h and bipeds.cpp name other bits. */
struct s_biped_motion_flags
{
	word is_airborne : 1;
	word : 15;
};
CHECK_SIZE(s_biped_motion_flags, 2);

/* The common part of s_biped in bipeds.cpp, ending after the first dword of mode-specific storage.
   It keeps the last ground contact for movement, landing effects and pathfinding.
   Physics reads s_character_motion_header from physics_mode.
   For eye height, unit_eye_position.cpp reads bit 13 of biped_flags to tell whether a lunge
   forces the biped to crouch. It also reads is_fast_lunge from the full s_biped beyond this record. */
struct s_biped_record : s_unit_record
{
	union
	{
		word biped_flags;
		byte biped_flags_low;
		s_biped_motion_flags motion_flags;
	};
	byte animation_movement_class; /* 0 for idle or a turn, 1 for a step or airborne, 2 for any other animation. */
	byte ragdoll_mode;
	short landing_kind; /* NONE outside landing recovery, 0 for a soft landing, 1 for a hard one. */
	byte landing_ticks;
	byte landing_duration_ticks;
	long ground_probe_time; /* Game tick of the last probe, or NONE after reset. */
	long ground_surface_index;
	long ground_sector_index;
	long ground_instance_index;
	long ground_object_index;
	long ground_bsp_key; /* Selects the collision mesh (BSP) of ground_object_index. NONE on level geometry. */
	point3f last_ground_position;
	vector3f contact_normal;
	point3f ground_hit_position;
	long last_fall_dialogue_time; /* Game tick of the last fall line, or NONE. */
	long melee_target_index;
	long bump_object_index; /* Last object bumped, or NONE. */
	byte bump_ticks; /* Read as signed. Negative ticks delay the next bump. */
	signed char airborne_ticks;
	byte slipping_ticks;
	byte pivot_effect_ticks;
	char jump_ticks; /* Ticks since takeoff, capped at 127. */
	byte biped_stun_ticks;
	byte jump_hold_ticks; /* A successful jump uses up the player's window until release. */
	byte footstep_scale; /* 127 gives full strength. */
	real bank_angle;
	real torso_lean_fraction; /* From -1 to 1, returning to zero at rest. */
	byte idle_request_ticks;
	byte last_requested_movement_class;
	char lunge_height_steps; /* Remaining vertical correction, one step per tick. */
	byte long_fall_ticks;
	byte unknown3ac[0x3c8 - 0x3ac];
	bool has_camera_offset;
	byte unknown3c9[3];
	point3f camera_head_offset;
	long character_definition_index;
	byte physics_mode; /* e_biped_physics_mode selects the motion state after the carrier indices. */
	byte lunge_countdown; /* Ticks left in which the biped ignores impacts. Each tick of a lunge resets this to 0.3 seconds.
	   An impact still counts if the other body's physics component index is NONE.
	   A missing index property gives zero, so that impact is ignored too. */
	byte unknown3de[2];
	long physics_object_index;
	long carrier_object_index; /* Current support object, or NONE. */
	long settled_carrier_index; /* Support confirmed by repeated contact. */
	/* Flight and melee share the same timer storage. */
	union
	{
		long flight_recovery_ticks;
		long lunge_ticks_left;
	};
};
CHECK_OFFSET(s_biped_record, biped_flags_low, 0x348);
CHECK_OFFSET(s_biped_record, biped_flags, 0x348);
CHECK_OFFSET(s_biped_record, ragdoll_mode, 0x34b);
CHECK_OFFSET(s_biped_record, landing_kind, 0x34c);
CHECK_OFFSET(s_biped_record, landing_ticks, 0x34e);
CHECK_OFFSET(s_biped_record, landing_duration_ticks, 0x34f);
CHECK_OFFSET(s_biped_record, ground_probe_time, 0x350);
CHECK_OFFSET(s_biped_record, ground_bsp_key, 0x364);
CHECK_OFFSET(s_biped_record, last_ground_position, 0x368);
CHECK_OFFSET(s_biped_record, contact_normal, 0x374);
CHECK_OFFSET(s_biped_record, ground_hit_position, 0x380);
CHECK_OFFSET(s_biped_record, last_fall_dialogue_time, 0x38c);
CHECK_OFFSET(s_biped_record, melee_target_index, 0x390);
CHECK_OFFSET(s_biped_record, bump_object_index, 0x394);
CHECK_OFFSET(s_biped_record, bump_ticks, 0x398);
CHECK_OFFSET(s_biped_record, airborne_ticks, 0x399);
CHECK_OFFSET(s_biped_record, slipping_ticks, 0x39a);
CHECK_OFFSET(s_biped_record, pivot_effect_ticks, 0x39b);
CHECK_OFFSET(s_biped_record, jump_ticks, 0x39c);
CHECK_OFFSET(s_biped_record, biped_stun_ticks, 0x39d);
CHECK_OFFSET(s_biped_record, jump_hold_ticks, 0x39e);
CHECK_OFFSET(s_biped_record, footstep_scale, 0x39f);
CHECK_OFFSET(s_biped_record, bank_angle, 0x3a0);
CHECK_OFFSET(s_biped_record, idle_request_ticks, 0x3a8);
CHECK_OFFSET(s_biped_record, lunge_height_steps, 0x3aa);
CHECK_OFFSET(s_biped_record, long_fall_ticks, 0x3ab);
CHECK_OFFSET(s_biped_record, has_camera_offset, 0x3c8);
CHECK_OFFSET(s_biped_record, camera_head_offset, 0x3cc);
CHECK_OFFSET(s_biped_record, lunge_countdown, 0x3dd);
CHECK_OFFSET(s_biped_record, character_definition_index, 0x3d8);
CHECK_OFFSET(s_biped_record, physics_mode, 0x3dc);
CHECK_OFFSET(s_biped_record, carrier_object_index, 0x3e4);
CHECK_OFFSET(s_biped_record, settled_carrier_index, 0x3e8);
CHECK_OFFSET(s_biped_record, flight_recovery_ticks, 0x3ec);
CHECK_OFFSET(s_biped_record, lunge_ticks_left, 0x3ec);
CHECK_SIZE(s_biped_record, 0x3f0);

/* The vehicle keeps driving inputs and wheel motion here. Squad placement links vehicles through this record. */
struct s_vehicle_record : s_unit_record
{
	/* s_vehicle_driving_flags in vehicle_ground_forces.h names the bits. */
	union /* one field, read as two types to match the original's code */
	{
		byte driving_flags_low;
		word driving_flags;
	};
	byte idle_ticks; /* The parking brake waits for the vehicle to idle. */
	byte inverted_contact_ticks;
	byte airborne_ticks;
	byte flip_mode; /* Zero when not flipping, otherwise one of the _flip directions. */
	byte flip_ticks;
	byte contact_ticks;
	byte trick; /* 0 for none, 1 to roll left, 2 to roll right, 3 to loop. */
	byte trick_ticks; /* Ticks since the trick began, including its cooldown. Starts at 0xff. */
	word damage_flags; /* On a skating vehicle, bit 4 reduces the acceleration and bit 5 halves it. */
	real speed; /* Forward control speed. */
	real turn; /* Drives a turn on tracks and a sideways slide on a hover vehicle. */
	real steering_angle; /* Radians. */
	/* Wheel and track animations wrap at the wheel spin limit in the vehicle definition. */
	real wheel_spin;
	real braked_wheel_spin; /* Stops advancing with the handbrake on. */
	real left_wheel_spin;
	real right_wheel_spin;
	union
	{
		real traction_fraction; /* Grip of a skating vehicle, 0 to 1. */
		real lift_speed; /* Target speed of a hover vehicle along its up axis. */
	};
	real turn_rate_fraction;
	real engine_angular_velocity; /* The gear ratio converts this to drive speed. */
	real load_torque;
	real engine_load;
	byte brake_ticks;
	byte shift_ticks;
	byte time_in_gear_ticks;
	byte upshift_ticks;
	byte downshift_ticks;
	byte unknown389[2];
	char gear; /* NONE before selection, 0 for reverse. */
	char pending_gear; /* 0xfe when no shift is pending. */
	byte unknown38d;
	/* The idle test in vehicles.cpp reads these bits as a signed short. */
	word contact_flags; /* One bit per contact that slides or is off the ground. */
	/* One byte per suspension animation, from 0 to 255. Compression smooths the ray samples. */
	long suspension_samples[k_vehicle_suspension_words];
	long suspension_compression[k_vehicle_suspension_words];
	union
	{
		long squad_index; /* NONE outside a squad. */
		word squad_index_low;
	};
	long next_squad_vehicle_index; /* NONE ends the squad list. */
	long starting_location_name;
};
CHECK_OFFSET(s_vehicle_record, driving_flags, 0x348);
CHECK_OFFSET(s_vehicle_record, driving_flags_low, 0x348);
CHECK_OFFSET(s_vehicle_record, idle_ticks, 0x34a);
CHECK_OFFSET(s_vehicle_record, inverted_contact_ticks, 0x34b);
CHECK_OFFSET(s_vehicle_record, airborne_ticks, 0x34c);
CHECK_OFFSET(s_vehicle_record, flip_mode, 0x34d);
CHECK_OFFSET(s_vehicle_record, flip_ticks, 0x34e);
CHECK_OFFSET(s_vehicle_record, contact_ticks, 0x34f);
CHECK_OFFSET(s_vehicle_record, trick, 0x350);
CHECK_OFFSET(s_vehicle_record, trick_ticks, 0x351);
CHECK_OFFSET(s_vehicle_record, damage_flags, 0x352);
CHECK_OFFSET(s_vehicle_record, speed, 0x354);
CHECK_OFFSET(s_vehicle_record, steering_angle, 0x35c);
CHECK_OFFSET(s_vehicle_record, wheel_spin, 0x360);
CHECK_OFFSET(s_vehicle_record, traction_fraction, 0x370);
CHECK_OFFSET(s_vehicle_record, turn_rate_fraction, 0x374);
CHECK_OFFSET(s_vehicle_record, engine_angular_velocity, 0x378);
CHECK_OFFSET(s_vehicle_record, brake_ticks, 0x384);
CHECK_OFFSET(s_vehicle_record, gear, 0x38b);
CHECK_OFFSET(s_vehicle_record, pending_gear, 0x38c);
CHECK_OFFSET(s_vehicle_record, contact_flags, 0x38e);
CHECK_OFFSET(s_vehicle_record, suspension_samples, 0x390);
CHECK_OFFSET(s_vehicle_record, suspension_compression, 0x398);
CHECK_OFFSET(s_vehicle_record, squad_index, 0x3a0);
CHECK_OFFSET(s_vehicle_record, squad_index_low, 0x3a0);
CHECK_OFFSET(s_vehicle_record, next_squad_vehicle_index, 0x3a4);
CHECK_SIZE(s_vehicle_record, 0x3ac);

#define UNIT_RECORD_AT(index) ((s_unit_record *)OBJECT_DATUM_AT(index))

#endif

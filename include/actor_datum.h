#ifndef ACTOR_DATUM_H
#define ACTOR_DATUM_H

#include "globals.h"
#include "object_queries.h"
#include "slot_owner.h"
#include "path_point_positions.h"
#include "layout_checks.h"
#include "actor_vehicle_turns.h"

enum
{
	k_maximum_actors = 0x100,
	k_actor_behavior_depth = 4,
	k_actor_path_step_count = 4,
	k_actor_crouch_request_flag = 1,
	k_firing_position_history_count = 4,
	k_dynamic_firing_position_flag = 0x8000,
	k_character_default_team_count = 20,
	_behavior_class_mounted_weapon = 15
};

enum
{
	_actor_direction_path = 0,
	_actor_direction_prop = 1,
	_actor_direction_target = 2,
	_actor_direction_point = 3,
	_actor_direction_vector = 4,
	_actor_direction_hazard = 5,
	_actor_direction_object = 6
};

enum
{
	_actor_firing_idle = 0,
	_actor_firing_initial_delay = 1,
	_actor_firing_burst = 2,
	_actor_firing_burst_delay = 3,
	_actor_firing_primary_only = 4
};

enum
{
	_actor_target_none = 0,
	k_actor_target_prop = 1
};

enum
{
	_activity_inactive = 0,
	_activity_low = 1,
	_activity_default_stance = 2,
	_activity_intermediate = 3,
	_activity_alert = 4,
	_activity_retreat = 5
};

enum
{
	k_alert_inactive = 0,
	k_alert_baseline = 1,
	k_alert_hazard = 2,
	k_alert_fast_notice = 3,
	k_actor_combat_alertness = 7 // Combat for both the actor and its squad.
};

/* an invitation to a joint behavior (memory in s_actor_view, s_joint_invitation in slot_owner.h); time is the
   game time at which it expires */
struct s_slot_memory_entry
{
	short type;
	short participant_index;
	long joint_index;
	long time;
};

/* a location in the world (path_find_root_ground_point fills one) */
struct s_location_view
{
	s_path_node_position point;
	long sector_index;
};

/* an entry of firing_position_history in s_actor_view */
struct s_reference_entry
{
	bool is_marked;
	byte unknown1;
	s_reference reference;
};

/* a target of the actor: a point, a direction or an object */
union u_actor_target
{
	point3f point;
	vector3f vector;
	long object_index;
};

/* a point the actor moves to or aims at (16 bytes) */
typedef s_path_node_position s_actor_point_target;

/* the actor's part in regrouping after combat (actor_behavior_postcombat.cpp) */
struct s_actor_flags314
{
	dword has_started_regrouping : 1;
	dword was_chosen_for_regrouping : 1;
	dword unknown : 30;
};

/* a step of the actor's path (path_entries in s_actor_view) */
struct s_actor_point_entry
{
	short type;
	short unknown02;
	long node_index;
	short surface_index;
	short unknown0a;
	s_path_node_position point;
};

struct s_actor_jump_parameters
{
	point2f jump_direction;
	real horizontal_jump_speed;
	real vertical_jump_speed;
};
CHECK_SIZE(s_actor_jump_parameters, 0x10);

#define k_hazard_prediction_seconds 1.5f

// A higher type takes precedence. For equal types the nearer object wins.
enum
{
	_hazard_none = 0,
	_hazard_unit = 1,
	_hazard_projectile = 2,
	_hazard_moving_vehicle = 3,
	_hazard_damaged_vehicle = 4
};

enum
{
	_hazard_hostile_or_unassigned = 0,
	_hazard_friendly = 1,
	_hazard_own = 2
};

/* The actor (an element of g_actors, 0x888 bytes), as the behaviors see it. slots holds its running
   behaviors, one for each level, and current is the deepest level in use. memory holds its invitations to
   joint behaviors. times are the game times at which its timers were last set, or NONE; a child of a group
   can wait for one of the timers (s_slot_child). */
struct s_actor_view
{
	byte unknown000[0x4 - 0x0];
	short behavior_class;
	byte can_update;
	bool is_swarm;
	byte needs_reactivation;
	union { bool is_awake; byte awake_flag; };
	union { bool is_unassigned; byte unassigned_flag; };
	bool flag00b;
	union { bool is_cleanup_eligible; byte cleanup_flag; };
	byte pending_deletion;
	byte unknown00e[2];
	long deactivation_time;
	long last_active_cluster_time;
	long unit_index;
	long swarm_index;
	long next_actor_index;
	short team;
	byte unknown026[2];
	union { long reassignment_squad_index; word reassignment_squad_index_low; };
	short reassignment_ticks;
	byte unknown02e[2];
	union { long squad_index; short squad_index_low; };
	long previous_squad_index;
	long starting_location_name;
	union { bool is_awaiting_squad; byte awaiting_squad_flag; };
	byte unknown03d;
	short bsp_index;
	bool can_update_path;
	byte unknown041;
	short path_update_ticks;
	bool is_tracking_update_due;
	byte unknown045;
	short tracking_update_ticks;
	bool can_run_sight_check;
	byte unknown049[3];
	long creation_time;
	short sight_check_threshold;
	byte unknown052[2];
	long character_index;
	long first_prop_ref_index;
	byte tracked_prop_indices[0x7c - 0x5c];
	long clump_index;
	long next_index;
	short activity_mode;
	union
	{
		short alert_state;
		byte alert_state_low_byte;
	};
	union { long alert_decay_ticks; short alert_decay_ticks_low; };
	bool unknown8c;
	byte unknown08d[3];
	s_slot slots[k_actor_behavior_depth];
	short current;
	byte unknown192[0x194 - 0x192];
	s_slot_memory_entry memory[4];
	s_slot_entry behavior_requests[3];
	/* Child cooldowns include melee [3], leap melee [4], cover pressure [9] and sideways evasion [10]. */
	long times[14];
	union { bool is_searching; byte searching_flag; };
	union { bool can_share_sightings; byte share_sightings_flag; };
	byte is_retreat_blocked;
	union { bool is_close_approach_enabled; byte close_approach_flag; };
	union { byte avoids_vehicles; bool should_avoid_vehicles; };
	union { bool is_pursuing_aggressively; byte pursuit_flag; };
	union { bool has_handled_pursuit_action; byte pursuit_action_flag; };
	union { bool has_reached_firing_position; byte reached_firing_position_flag; };
	union { bool is_blind; byte blind_flag; };
	union { byte is_flying; bool flying; };
	union { bool has_deployable_weapon; byte deployable_weapon_flag; };
	byte unknown22b;
	point3f head_position;
	point3f position;
	byte unknown244[0xc];
	s_location object_location;
	vector3f velocity;
	bool is_airborne;
	union { bool is_submerged; byte submerged_flag; };
	byte is_driver;
	byte is_passenger;
	byte is_gunner;
	union { byte is_in_boarding_seat; bool in_boarding_seat; };
	byte unknown26a[2];
	long vehicle_index;
	short steering_mode;
	byte unknown272[0x274 - 0x272];
	long weapon_holder_index;
	union { bool has_cached_location; byte cached_location_flag; };
	byte unknown279[3];
	s_location_view path_location;
	vector3f forward;
	vector3f aim_direction;
	vector3f look_direction;
	vector3f look_left;
	vector3f look_upward;
	real combat_strength;
	union { real body_vitality; long body_vitality_bits; };
	union { real shield_vitality; long shield_vitality_bits; };
	union { real recent_body_damage; long recent_body_damage_bits; };
	union { real recent_shield_damage; long recent_shield_damage_bits; };
	byte has_cached_player_weight;
	byte unknown2e1[3];
	real cached_player_weight;
	long last_vehicle_index;
	short last_seat_index;
	short vehicle_memory_ticks;
	union { bool was_vehicle_overturned; byte overturned_flag; };
	byte unknown2f1;
	short seat_reentry_delay_ticks;
	short vehicle_exit_delay_ticks;
	byte unknown2f6[2];
	long vehicle_crouch_start_time;
	long last_casualty_time;
	long transition_object_index;
	short transition_memory_ticks;
	short combat_inactivity_ticks;
	long last_damage_callout_time;
	union { bool watched_by_player; byte player_gaze_flag; };
	byte unknown30d;
	short player_gaze_ticks;
	short watching_player_index;
	byte unknown312[2];
	s_actor_flags314 postcombat_regroup_flags;
	real damage_since_taunt;
	short attention_player_index;
	short player_attention_ticks;
	short player_attention_loss_ticks;
	byte unknown322[2];
	char hostile_prop_count;
	char detected_hostile_count;
	char close_ally_count;
	char nearby_ally_count;
	short threat_level;
	byte unknown32a[2];
	long highest_threat_prop_ref_index;
	byte unknown330[8];
	long prop_ref_index;
	long target_marker;
	union { bool target_marker_valid; byte target_marker_flag; };
	byte unknown341[3];
	long threat_prop_ref_index;
	long sight_blocker_index;
	byte unknown34c[4];
	long low_threat_ticks;
	union { bool reduces_target_bonus; byte reduce_target_bonus_flag; };
	byte unknown355[0x358 - 0x355];
	short hazard_type;
	short hazard_allegiance;
	bool can_dive;
	byte unknown35d;
	bool is_hazard_attached;
	byte unknown35f[0x360 - 0x35f];
	long hazard_object_index;
	long hazard_owner_index;
	long hazard_prop_ref_index;
	union { real hazard_radius; dword hazard_radius_bits; };
	point3f hazard_position;
	vector3f hazard_velocity;
	point3f predicted_hazard_position;
	real hazard_distance;
	real hazard_midpoint_distance_squared;
	real hazard_bounds_radius;
	union { point3f hazard_midpoint; long hazard_midpoint_bits[3]; };
	short hazard_ticks;
	byte unknown3ae[2];
	short surprise_level;
	byte unknown3b2[0x3b4 - 0x3b2];
	long surprise_prop_ref_index;
	bool has_pending_impulse;
	byte unknown3b9[0x3bc - 0x3b9];
	real impulse_magnitude;
	vector3f impulse_direction;
	long support_ally_index;
	short support_behavior_type;
	short support_dialogue_type;
	real felt_threat;
	real smoothed_threat;
	union
	{
		byte firing_line_flags[4];
		struct
		{
			bool in_player_firing_line;
			bool entering_player_firing_line;
			bool in_friendly_firing_line;
			bool friend_blocks_target;
		};
	};
	short firing_line_crouch_ticks;
	short firing_line_pause_ticks;
	byte can_cross_broken_surfaces[4];
	long last_vehicle_charge_time;
	byte unknown3ec[0x3f0 - 0x3ec];
	bool can_reuse_firing_position;
	bool has_evaded;
	union { bool uses_search_areas; byte search_areas_flag; };
	byte unknown3f3;
	long location_record_index;
	long location_record_owner_index;
	short location_record_update_count;
	short position_history_index;
	s_reference_entry firing_position_history[k_firing_position_history_count];
	s_reference claimed_firing_position;
	short aiming_mode;
	byte unknown41e[0x420 - 0x41e];
	short aiming_direction_type;
	byte unknown422[0x424 - 0x422];
	u_actor_target aiming_target;
	short looking_mode;
	byte unknown432[0x434 - 0x432];
	short looking_direction_type;
	byte unknown436[0x438 - 0x436];
	u_actor_target looking_target;
	short unknown444;
	byte unknown446[0x449 - 0x446];
	bool should_crouch_at_rest;
	bool should_crouch_while_moving;
	byte animation_mode_flags[0x44d - 0x44b];
	bool requests_precise_facing;
	byte unknown44e[0x450 - 0x44e];
	dword requested_animation_mode;
	byte axis_override[0x456 - 0x454];
	bool has_direct_movement;
	byte unknown457[0x458 - 0x457];
	vector3f direct_movement_vector;
	bool has_pending_jump;
	bool uses_preparation_animation;
	bool has_jump_direction;
	byte unknown467[0x468 - 0x467];
	union
	{
		s_actor_jump_parameters jump_parameters;
		struct { point2f jump_direction; real horizontal_jump_speed; real vertical_jump_speed; };
	};
	union
	{
		byte steering_overrides[8];
		struct { bool ignores_obstacles; byte unknown479[3]; real turn_scale; };
	};
	union { bool should_stop_moving; byte stop_moving_flag; };
	byte should_weave;
	bool can_flight_boost;
	bool uses_half_throttle;
	bool allows_idle_animation;
	bool allows_moving_idle_animation;
	byte unknown486[0x488 - 0x486];
	bool wants_to_fire;
	byte firing_override_flags[0x48c - 0x489];
	bool has_point_target;
	byte unknown48d[0x490 - 0x48d];
	union
	{
		struct
		{
			point3f requested_target_point;
			short target_output_index;
		};
		s_path_node_position requested_target_position;
	};
	bool ignores_visibility;
	bool wants_weapon_lowered;
	bool wants_weapon_raised;
	byte unknown4a3;
	byte swarm_order_type;
	byte swarm_target_type;
	byte unknown4a6[0x4a8 - 0x4a6];
	long swarm_target_index;
	short goal_type;
	bool can_pass_through;
	byte unknown4af[0x4b0 - 0x4af];
	real pass_through_speed;
	real speed_scale;
	union
	{
		s_path_node_position goal_target;
		s_reference firing_position_reference;
		struct
		{
			byte reference_bytes[sizeof(s_reference)];
			byte is_final_perch_approach;
		};
		long goal_prop_ref_index;
		struct { word unknown4b8; word goal_position_block_or_type; };
	};
	long goal_sector_index;
	real arrival_radius_override;
	real prop_radius;
	bool has_pass_direction;
	bool has_facing_override;
	byte unknown4d6[0x4d8 - 0x4d6];
	vector3f goal_facing;
	long target_object_index;
	bool is_cover_goal;
	byte unknown4e9[0x4ec - 0x4e9];
	// The goal resolves to this destination before the search builds the path.
	s_path_node_position destination;
	long destination_node;
	real destination_radius;
	short route_status;
	bool has_attempted_path_search;
	byte unknown507[0x50c - 0x507];
	bool has_valid_path;
	byte unknown50d[0x510 - 0x50d];
	s_path_node_position path_destination;
	long path_destination_sector_index;
	real path_destination_gap;
	byte path_start[0x539 - 0x528];
	union { char path_count; signed char signed_path_count; };
	union { char path_index; signed char signed_path_index; };
	byte unknown53b;
	s_actor_point_entry path_entries[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action;
	byte is_goal_obstructed[0x5b4 - 0x5b2];
	short path_exclusion_mask;
	short saved_link_count;
	byte unknown5b8[0x5d0 - 0x5b8];
	union { bool is_moving; byte moving_flag; };
	union { bool movement_aiming_valid; byte movement_aiming_flag; };
	union { bool has_reached_waypoint; byte reached_waypoint_flag; };
	bool is_steering_blocked;
	bool is_crouching;
	byte unknown5d5;
	short movement_axis;
	union { bool is_stuck; byte stuck_flag; };
	byte unknown5d9;
	short stuck_ticks;	/* ticks in which the actor has stayed within 0.03 of stuck_reference_position */
	point3f stuck_reference_position;
	short isolated_search_count;
	byte unknown5ea[0x5ec - 0x5ea];
	vector3f path_direction;
	vector3f movement_aiming_direction;
	union { bool is_turning_in_place; byte turning_in_place_flag; };
	union { bool has_movement_override; byte movement_override_flag; };
	byte unknown606[0x61e - 0x606];
	short movement_pause_ticks;
	short fire_inhibit_ticks;
	bool has_jump_velocity;
	byte unknown623;
	real jump_direction_x;
	real jump_direction_y;
	real launch_horizontal_speed;
	real launch_vertical_speed;
	long perch_expiration_time;
	s_path_node_position perch_target;
	vector3f perch_normal;
	union
	{
		struct
		{
			bool is_hovering;
			bool is_stopped;
			short flight_steering_mode;
			real previous_flight_yaw;
			real flight_yaw;
			real previous_flight_pitch;
			real flight_pitch;
			real flight_turn_scale;
			vector3f flight_throttle;
			vector3f previous_flight_throttle;
		};
		struct
		{
			real previous_yaw;
			real previous_strafing_throttle;
			real steering_yaw;
			real forward_throttle;
			short travel_mode;
		};
		s_actor_vehicle_turn vehicle_turn;
		struct
		{
			byte pad_654[0x14];
			real previous_heading;
			short turn_candidate_index;
			byte unknown66e[2];
			real arc_throttle;
			real previous_arc_throttle;
			bool has_previous_turn;
		};
	};
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_target_index;
	byte unknown690[8];
	long idle_aiming_timer;
	long idle_looking_timer;
	short idle_aiming_direction_type;
	byte unknown6a2[2];
	long idle_aiming_object_index;
	byte unknown6a8[8];
	short idle_looking_direction_type;
	byte unknown6b2[2];
	long idle_looking_object_index;
	byte unknown6b8[8];
	union { byte can_play_idle_animation; bool idle_animation_allowed; };
	byte unknown6c1[3];
	long idle_animation_timer;
	long pending_animation;
	union { bool requires_facing_alignment; byte requires_facing_alignment_byte; };
	byte unknown6cd;
	short dialogue_animation_ticks;
	union { byte is_weapon_lowered; bool weapon_lowered; };
	union { bool can_look_freely; byte can_look_freely_byte; };
	bool requires_precise_facing;
	byte unknown6d3;
	vector3f reference_facing;
	vector3f aiming_direction;
	vector3f looking_direction;
	byte aiming;
	byte unknown6f9;
	short weave_ticks;
	union
	{
		dword weapon_status_flags;
		struct { short weapon_flags; short firing_state; };
	};
	short firing_state_ticks;
	short firing_delay_ticks;
	short shot_delay;
	short blocked_ticks;
	byte unknown708[2];
	short remaining_charge_count;
	byte unknown70c[0x710 - 0x70c];
	union { long firing_pattern_blend; real firing_pattern_blend_fraction; };
	union { bool has_moved_during_burst; byte moved_during_burst_flag; };
	byte unknown715[3];
	long burst_start_time;
	real burst_distance;
	short short_impact_count;
	short target_type;
	long target_prop_ref_index;
	byte unknown728[0xc];
	long target_ticks;
	byte unknown738[0x20];
	vector3f combat_direction;
	real aim_distance;
	byte unknown768[0x79c - 0x768];
	point3f aim_point;
	byte ballistic_arc_flag;
	byte unknown7a9[3];
	real projectile_speed;
	vector3f launch_direction;
	real projectile_error;
	real outgoing_damage_scale;
	short grenade_attempt_ticks;
	bool uses_alternate_throw_arc;
	byte unknown7c7;
	long last_throw_time;
	union { bool tracks_target; byte tracks_target_flag; };
	byte unknown7cd[3];
	s_path_node_position planned_destination;
	long grenade_target_prop_ref_index;
	long grenade_target_vehicle_index;
	vector3f throw_direction;
	real throw_speed;
	long last_jump_attempt_time;
	long animation_mode;
	long unknown800;
	byte unknown804[8];
	short output_aiming_mode;
	byte unknown80e[2];
	union
	{
		struct
		{
			dword unknown0 : 13;
			dword bit13 : 1;
			dword unknown14 : 18;
		} unknown810;
		dword unit_action_requests;
	};
	vector3f movement;
	real primary_weapon_trigger;
	real secondary_weapon_trigger;
	vector3f output_reference;
	vector3f output_aiming;
	vector3f output_looking;
	vector3f output_point;
	long first_command_script_index;
	long active_command_script_index;	/* the command script that the actor runs, or NONE */
	byte unknown860[8];
	short script_result;
	byte unknown86a[0x888 - 0x86a];
};

CHECK_SIZE(s_slot_memory_entry, 0xc);
CHECK_OFFSET(s_slot_memory_entry, participant_index, 0x2);
CHECK_OFFSET(s_slot_memory_entry, joint_index, 0x4);
CHECK_OFFSET(s_slot_memory_entry, time, 0x8);
CHECK_SIZE(s_location_view, 0x14);
CHECK_OFFSET(s_location_view, sector_index, 0x10);
CHECK_SIZE(s_reference_entry, 0x6);
CHECK_OFFSET(s_reference_entry, reference, 0x2);
CHECK_SIZE(u_actor_target, 0xc);
CHECK_SIZE(s_actor_flags314, 0x4);
CHECK_SIZE(s_actor_point_entry, 0x1c);
CHECK_OFFSET(s_actor_point_entry, surface_index, 8);
CHECK_OFFSET(s_actor_point_entry, point, 0xc);
CHECK_SIZE(s_actor_view, 0x888);
CHECK_OFFSET(s_actor_view, behavior_class, 0x4);
CHECK_OFFSET(s_actor_view, is_swarm, 0x7);
CHECK_OFFSET(s_actor_view, needs_reactivation, 0x8);
CHECK_OFFSET(s_actor_view, awake_flag, 0x9);
CHECK_OFFSET(s_actor_view, is_awake, 0x9);
CHECK_OFFSET(s_actor_view, unassigned_flag, 0xa);
CHECK_OFFSET(s_actor_view, is_unassigned, 0xa);
CHECK_OFFSET(s_actor_view, flag00b, 0xb);
CHECK_OFFSET(s_actor_view, cleanup_flag, 0xc);
CHECK_OFFSET(s_actor_view, is_cleanup_eligible, 0xc);
CHECK_OFFSET(s_actor_view, pending_deletion, 0xd);
CHECK_OFFSET(s_actor_view, deactivation_time, 0x10);
CHECK_OFFSET(s_actor_view, last_active_cluster_time, 0x14);
CHECK_OFFSET(s_actor_view, unit_index, 0x18);
CHECK_OFFSET(s_actor_view, swarm_index, 0x1c);
CHECK_OFFSET(s_actor_view, next_actor_index, 0x20);
CHECK_OFFSET(s_actor_view, team, 0x24);
CHECK_OFFSET(s_actor_view, reassignment_squad_index, 0x28);
CHECK_OFFSET(s_actor_view, reassignment_squad_index_low, 0x28);
CHECK_OFFSET(s_actor_view, reassignment_ticks, 0x2c);
CHECK_OFFSET(s_actor_view, squad_index, 0x30);
CHECK_OFFSET(s_actor_view, previous_squad_index, 0x34);
CHECK_OFFSET(s_actor_view, is_awaiting_squad, 0x3c);
CHECK_OFFSET(s_actor_view, awaiting_squad_flag, 0x3c);
CHECK_OFFSET(s_actor_view, bsp_index, 0x3e);
CHECK_OFFSET(s_actor_view, can_update_path, 0x40);
CHECK_OFFSET(s_actor_view, path_update_ticks, 0x42);
CHECK_OFFSET(s_actor_view, tracking_update_ticks, 0x46);
CHECK_OFFSET(s_actor_view, creation_time, 0x4c);
CHECK_OFFSET(s_actor_view, character_index, 0x54);
CHECK_OFFSET(s_actor_view, first_prop_ref_index, 0x58);
CHECK_OFFSET(s_actor_view, clump_index, 0x7c);
CHECK_OFFSET(s_actor_view, activity_mode, 0x84);
CHECK_OFFSET(s_actor_view, alert_state, 0x86);
CHECK_OFFSET(s_actor_view, alert_decay_ticks, 0x88);
CHECK_OFFSET(s_actor_view, alert_decay_ticks_low, 0x88);
CHECK_OFFSET(s_actor_view, unknown8c, 0x8c);
CHECK_OFFSET(s_actor_view, current, 0x190);
CHECK_OFFSET(s_actor_view, searching_flag, 0x220);
CHECK_OFFSET(s_actor_view, share_sightings_flag, 0x221);
CHECK_OFFSET(s_actor_view, is_retreat_blocked, 0x222);
CHECK_OFFSET(s_actor_view, close_approach_flag, 0x223);
CHECK_OFFSET(s_actor_view, avoids_vehicles, 0x224);
CHECK_OFFSET(s_actor_view, is_pursuing_aggressively, 0x225);
CHECK_OFFSET(s_actor_view, pursuit_flag, 0x225);
CHECK_OFFSET(s_actor_view, pursuit_action_flag, 0x226);
CHECK_OFFSET(s_actor_view, reached_firing_position_flag, 0x227);
CHECK_OFFSET(s_actor_view, blind_flag, 0x228);
CHECK_OFFSET(s_actor_view, flying, 0x229);
CHECK_OFFSET(s_actor_view, deployable_weapon_flag, 0x22a);
CHECK_OFFSET(s_actor_view, head_position, 0x22c);
CHECK_OFFSET(s_actor_view, position, 0x238);
CHECK_OFFSET(s_actor_view, position.x, 0x238);
CHECK_OFFSET(s_actor_view, position.y, 0x23c);
CHECK_OFFSET(s_actor_view, position.z, 0x240);
CHECK_OFFSET(s_actor_view, object_location.leaf_index, 0x250);
CHECK_OFFSET(s_actor_view, object_location, 0x250);
CHECK_OFFSET(s_actor_view, object_location.cluster_index, 0x254);
CHECK_OFFSET(s_actor_view, object_location.bsp_index, 0x256);
CHECK_OFFSET(s_actor_view, is_submerged, 0x265);
CHECK_OFFSET(s_actor_view, is_driver, 0x266);
CHECK_OFFSET(s_actor_view, is_passenger, 0x267);
CHECK_OFFSET(s_actor_view, is_gunner, 0x268);
CHECK_OFFSET(s_actor_view, in_boarding_seat, 0x269);
CHECK_OFFSET(s_actor_view, vehicle_index, 0x26c);
CHECK_OFFSET(s_actor_view, steering_mode, 0x270);
CHECK_OFFSET(s_actor_view, weapon_holder_index, 0x274);
CHECK_OFFSET(s_actor_view, has_cached_location, 0x278);
CHECK_OFFSET(s_actor_view, cached_location_flag, 0x278);
CHECK_OFFSET(s_actor_view, path_location.point.output_index, 0x288);
CHECK_OFFSET(s_actor_view, path_location.sector_index, 0x28c);
CHECK_OFFSET(s_actor_view, forward, 0x290);
CHECK_OFFSET(s_actor_view, aim_direction, 0x29c);
CHECK_OFFSET(s_actor_view, look_direction, 0x2a8);
CHECK_OFFSET(s_actor_view, look_upward, 0x2c0);
CHECK_OFFSET(s_actor_view, combat_strength, 0x2cc);
CHECK_OFFSET(s_actor_view, body_vitality_bits, 0x2d0);
CHECK_OFFSET(s_actor_view, shield_vitality_bits, 0x2d4);
CHECK_OFFSET(s_actor_view, recent_body_damage_bits, 0x2d8);
CHECK_OFFSET(s_actor_view, recent_body_damage, 0x2d8);
CHECK_OFFSET(s_actor_view, recent_shield_damage_bits, 0x2dc);
CHECK_OFFSET(s_actor_view, recent_shield_damage, 0x2dc);
CHECK_OFFSET(s_actor_view, has_cached_player_weight, 0x2e0);
CHECK_OFFSET(s_actor_view, cached_player_weight, 0x2e4);
CHECK_OFFSET(s_actor_view, last_vehicle_index, 0x2e8);
CHECK_OFFSET(s_actor_view, last_seat_index, 0x2ec);
CHECK_OFFSET(s_actor_view, vehicle_memory_ticks, 0x2ee);
CHECK_OFFSET(s_actor_view, overturned_flag, 0x2f0);
CHECK_OFFSET(s_actor_view, seat_reentry_delay_ticks, 0x2f2);
CHECK_OFFSET(s_actor_view, vehicle_exit_delay_ticks, 0x2f4);
CHECK_OFFSET(s_actor_view, vehicle_crouch_start_time, 0x2f8);
CHECK_OFFSET(s_actor_view, last_casualty_time, 0x2fc);
CHECK_OFFSET(s_actor_view, transition_object_index, 0x300);
CHECK_OFFSET(s_actor_view, transition_memory_ticks, 0x304);
CHECK_OFFSET(s_actor_view, combat_inactivity_ticks, 0x306);
CHECK_OFFSET(s_actor_view, last_damage_callout_time, 0x308);
CHECK_OFFSET(s_actor_view, watched_by_player, 0x30c);
CHECK_OFFSET(s_actor_view, player_gaze_flag, 0x30c);
CHECK_OFFSET(s_actor_view, player_gaze_ticks, 0x30e);
CHECK_OFFSET(s_actor_view, watching_player_index, 0x310);
CHECK_OFFSET(s_actor_view, damage_since_taunt, 0x318);
CHECK_OFFSET(s_actor_view, attention_player_index, 0x31c);
CHECK_OFFSET(s_actor_view, player_attention_ticks, 0x31e);
CHECK_OFFSET(s_actor_view, player_attention_loss_ticks, 0x320);
CHECK_OFFSET(s_actor_view, detected_hostile_count, 0x325);
CHECK_OFFSET(s_actor_view, close_ally_count, 0x326);
CHECK_OFFSET(s_actor_view, nearby_ally_count, 0x327);
CHECK_OFFSET(s_actor_view, hostile_prop_count, 0x324);
CHECK_OFFSET(s_actor_view, threat_level, 0x328);
CHECK_OFFSET(s_actor_view, highest_threat_prop_ref_index, 0x32c);
CHECK_OFFSET(s_actor_view, prop_ref_index, 0x338);
CHECK_OFFSET(s_actor_view, target_marker, 0x33c);
CHECK_OFFSET(s_actor_view, target_marker_valid, 0x340);
CHECK_OFFSET(s_actor_view, target_marker_flag, 0x340);
CHECK_OFFSET(s_actor_view, threat_prop_ref_index, 0x344);
CHECK_OFFSET(s_actor_view, sight_blocker_index, 0x348);
CHECK_OFFSET(s_actor_view, low_threat_ticks, 0x350);
CHECK_OFFSET(s_actor_view, reduces_target_bonus, 0x354);
CHECK_OFFSET(s_actor_view, reduce_target_bonus_flag, 0x354);
CHECK_OFFSET(s_actor_view, hazard_type, 0x358);
CHECK_OFFSET(s_actor_view, hazard_allegiance, 0x35a);
CHECK_OFFSET(s_actor_view, can_dive, 0x35c);
CHECK_OFFSET(s_actor_view, hazard_object_index, 0x360);
CHECK_OFFSET(s_actor_view, hazard_owner_index, 0x364);
CHECK_OFFSET(s_actor_view, hazard_prop_ref_index, 0x368);
CHECK_OFFSET(s_actor_view, hazard_radius, 0x36c);
CHECK_OFFSET(s_actor_view, hazard_radius_bits, 0x36c);
CHECK_OFFSET(s_actor_view, hazard_position, 0x370);
CHECK_OFFSET(s_actor_view, hazard_velocity, 0x37c);
CHECK_OFFSET(s_actor_view, predicted_hazard_position.x, 0x388);
CHECK_OFFSET(s_actor_view, predicted_hazard_position, 0x388);
CHECK_OFFSET(s_actor_view, predicted_hazard_position.y, 0x38c);
CHECK_OFFSET(s_actor_view, predicted_hazard_position.z, 0x390);
CHECK_OFFSET(s_actor_view, hazard_distance, 0x394);
CHECK_OFFSET(s_actor_view, hazard_midpoint_distance_squared, 0x398);
CHECK_OFFSET(s_actor_view, hazard_bounds_radius, 0x39c);
CHECK_OFFSET(s_actor_view, hazard_midpoint, 0x3a0);
CHECK_OFFSET(s_actor_view, hazard_ticks, 0x3ac);
CHECK_OFFSET(s_actor_view, felt_threat, 0x3d4);
CHECK_OFFSET(s_actor_view, smoothed_threat, 0x3d8);
CHECK_OFFSET(s_actor_view, in_player_firing_line, 0x3dc);
CHECK_OFFSET(s_actor_view, entering_player_firing_line, 0x3dd);
CHECK_OFFSET(s_actor_view, in_friendly_firing_line, 0x3de);
CHECK_OFFSET(s_actor_view, friend_blocks_target, 0x3df);
CHECK_OFFSET(s_actor_view, firing_line_crouch_ticks, 0x3e0);
CHECK_OFFSET(s_actor_view, firing_line_pause_ticks, 0x3e2);
CHECK_OFFSET(s_actor_view, can_cross_broken_surfaces, 0x3e4);
CHECK_OFFSET(s_actor_view, last_vehicle_charge_time, 0x3e8);
CHECK_OFFSET(s_actor_view, search_areas_flag, 0x3f2);
CHECK_OFFSET(s_actor_view, location_record_index, 0x3f4);
CHECK_OFFSET(s_actor_view, location_record_owner_index, 0x3f8);
CHECK_OFFSET(s_actor_view, location_record_update_count, 0x3fc);
CHECK_OFFSET(s_actor_view, claimed_firing_position, 0x418);
CHECK_OFFSET(s_actor_view, requests_precise_facing, 0x44d);
CHECK_OFFSET(s_actor_view, jump_direction, 0x468);
CHECK_OFFSET(s_actor_view, horizontal_jump_speed, 0x470);
CHECK_OFFSET(s_actor_view, vertical_jump_speed, 0x474);
CHECK_OFFSET(s_actor_view, ignores_obstacles, 0x478);
CHECK_OFFSET(s_actor_view, turn_scale, 0x47c);
CHECK_OFFSET(s_actor_view, stop_moving_flag, 0x480);
CHECK_OFFSET(s_actor_view, allows_idle_animation, 0x484);
CHECK_OFFSET(s_actor_view, allows_moving_idle_animation, 0x485);
CHECK_OFFSET(s_actor_view, goal_prop_ref_index, 0x4b8);
CHECK_OFFSET(s_actor_view, goal_position_block_or_type, 0x4ba);
CHECK_OFFSET(s_actor_view, has_facing_override, 0x4d5);
CHECK_OFFSET(s_actor_view, is_final_perch_approach, 0x4bc);
CHECK_OFFSET(s_actor_view, goal_facing, 0x4d8);
CHECK_OFFSET(s_actor_view, firing_position_reference, 0x4b8);
CHECK_OFFSET(s_actor_view, destination, 0x4ec);
CHECK_OFFSET(s_actor_view, destination_radius, 0x500);
CHECK_OFFSET(s_actor_view, destination_node, 0x4fc);
CHECK_OFFSET(s_actor_view, has_valid_path, 0x50c);
CHECK_OFFSET(s_actor_view, path_entries, 0x53c);
CHECK_OFFSET(s_actor_view, signed_path_count, 0x539);
CHECK_OFFSET(s_actor_view, signed_path_index, 0x53a);
CHECK_OFFSET(s_actor_view, path_index, 0x53a);
CHECK_OFFSET(s_actor_view, blocking_object_index, 0x5ac);
CHECK_OFFSET(s_actor_view, obstacle_action, 0x5b0);
CHECK_OFFSET(s_actor_view, path_destination_sector_index, 0x520);
CHECK_OFFSET(s_actor_view, path_exclusion_mask, 0x5b4);
CHECK_OFFSET(s_actor_view, is_moving, 0x5d0);
CHECK_OFFSET(s_actor_view, moving_flag, 0x5d0);
CHECK_OFFSET(s_actor_view, movement_aiming_valid, 0x5d1);
CHECK_OFFSET(s_actor_view, movement_aiming_flag, 0x5d1);
CHECK_OFFSET(s_actor_view, has_reached_waypoint, 0x5d2);
CHECK_OFFSET(s_actor_view, is_crouching, 0x5d4);
CHECK_OFFSET(s_actor_view, movement_axis, 0x5d6);
CHECK_OFFSET(s_actor_view, stuck_flag, 0x5d8);
CHECK_OFFSET(s_actor_view, stuck_ticks, 0x5da);
CHECK_OFFSET(s_actor_view, stuck_reference_position, 0x5dc);
CHECK_OFFSET(s_actor_view, isolated_search_count, 0x5e8);
CHECK_OFFSET(s_actor_view, path_direction, 0x5ec);
CHECK_OFFSET(s_actor_view, movement_aiming_direction, 0x5f8);
CHECK_OFFSET(s_actor_view, turning_in_place_flag, 0x604);
CHECK_OFFSET(s_actor_view, movement_override_flag, 0x605);
CHECK_OFFSET(s_actor_view, movement_pause_ticks, 0x61e);
CHECK_OFFSET(s_actor_view, fire_inhibit_ticks, 0x620);
CHECK_OFFSET(s_actor_view, perch_expiration_time, 0x634);
CHECK_OFFSET(s_actor_view, is_hovering, 0x654);
CHECK_OFFSET(s_actor_view, previous_yaw, 0x654);
CHECK_OFFSET(s_actor_view, is_stopped, 0x655);
CHECK_OFFSET(s_actor_view, flight_steering_mode, 0x656);
CHECK_OFFSET(s_actor_view, previous_flight_yaw, 0x658);
CHECK_OFFSET(s_actor_view, previous_strafing_throttle, 0x658);
CHECK_OFFSET(s_actor_view, flight_yaw, 0x65c);
CHECK_OFFSET(s_actor_view, steering_yaw, 0x65c);
CHECK_OFFSET(s_actor_view, previous_flight_pitch, 0x660);
CHECK_OFFSET(s_actor_view, forward_throttle, 0x660);
CHECK_OFFSET(s_actor_view, flight_pitch, 0x664);
CHECK_OFFSET(s_actor_view, travel_mode, 0x664);
CHECK_OFFSET(s_actor_view, flight_turn_scale, 0x668);
CHECK_OFFSET(s_actor_view, vehicle_turn, 0x654);
CHECK_OFFSET(s_actor_view, previous_heading, 0x668);
CHECK_OFFSET(s_actor_view, flight_throttle, 0x66c);
CHECK_OFFSET(s_actor_view, turn_candidate_index, 0x66c);
CHECK_OFFSET(s_actor_view, arc_throttle, 0x670);
CHECK_OFFSET(s_actor_view, previous_arc_throttle, 0x674);
CHECK_OFFSET(s_actor_view, previous_flight_throttle, 0x678);
CHECK_OFFSET(s_actor_view, has_previous_turn, 0x678);
CHECK_OFFSET(s_actor_view, override_priority, 0x684);
CHECK_OFFSET(s_actor_view, override_ticks, 0x686);
CHECK_OFFSET(s_actor_view, override_direction_type, 0x688);
CHECK_OFFSET(s_actor_view, override_target_index, 0x68c);
CHECK_OFFSET(s_actor_view, idle_aiming_direction_type, 0x6a0);
CHECK_OFFSET(s_actor_view, idle_aiming_object_index, 0x6a4);
CHECK_OFFSET(s_actor_view, idle_looking_direction_type, 0x6b0);
CHECK_OFFSET(s_actor_view, idle_looking_object_index, 0x6b4);
CHECK_OFFSET(s_actor_view, idle_animation_allowed, 0x6c0);
CHECK_OFFSET(s_actor_view, can_play_idle_animation, 0x6c0);
CHECK_OFFSET(s_actor_view, idle_animation_timer, 0x6c4);
CHECK_OFFSET(s_actor_view, pending_animation, 0x6c8);
CHECK_OFFSET(s_actor_view, requires_facing_alignment_byte, 0x6cc);
CHECK_OFFSET(s_actor_view, requires_facing_alignment, 0x6cc);
CHECK_OFFSET(s_actor_view, dialogue_animation_ticks, 0x6ce);
CHECK_OFFSET(s_actor_view, is_weapon_lowered, 0x6d0);
CHECK_OFFSET(s_actor_view, can_look_freely, 0x6d1);
CHECK_OFFSET(s_actor_view, requires_precise_facing, 0x6d2);
CHECK_OFFSET(s_actor_view, reference_facing, 0x6d4);
CHECK_OFFSET(s_actor_view, aiming_direction, 0x6e0);
CHECK_OFFSET(s_actor_view, looking_direction, 0x6ec);
CHECK_OFFSET(s_actor_view, aiming, 0x6f8);
CHECK_OFFSET(s_actor_view, weave_ticks, 0x6fa);
CHECK_OFFSET(s_actor_view, weapon_flags, 0x6fc);
CHECK_OFFSET(s_actor_view, firing_state, 0x6fe);
CHECK_OFFSET(s_actor_view, firing_state_ticks, 0x700);
CHECK_OFFSET(s_actor_view, firing_delay_ticks, 0x702);
CHECK_OFFSET(s_actor_view, shot_delay, 0x704);
CHECK_OFFSET(s_actor_view, blocked_ticks, 0x706);
CHECK_OFFSET(s_actor_view, firing_pattern_blend_fraction, 0x710);
CHECK_OFFSET(s_actor_view, moved_during_burst_flag, 0x714);
CHECK_OFFSET(s_actor_view, has_moved_during_burst, 0x714);
CHECK_OFFSET(s_actor_view, burst_start_time, 0x718);
CHECK_OFFSET(s_actor_view, burst_distance, 0x71c);
CHECK_OFFSET(s_actor_view, short_impact_count, 0x720);
CHECK_OFFSET(s_actor_view, target_type, 0x722);
CHECK_OFFSET(s_actor_view, target_prop_ref_index, 0x724);
CHECK_OFFSET(s_actor_view, target_ticks, 0x734);
CHECK_OFFSET(s_actor_view, combat_direction, 0x758);
CHECK_OFFSET(s_actor_view, aim_distance, 0x764);
CHECK_OFFSET(s_actor_view, projectile_speed, 0x7ac);
CHECK_OFFSET(s_actor_view, aim_point, 0x79c);
CHECK_OFFSET(s_actor_view, ballistic_arc_flag, 0x7a8);
CHECK_OFFSET(s_actor_view, launch_direction, 0x7b0);
CHECK_OFFSET(s_actor_view, projectile_error, 0x7bc);
CHECK_OFFSET(s_actor_view, grenade_attempt_ticks, 0x7c4);
CHECK_OFFSET(s_actor_view, uses_alternate_throw_arc, 0x7c6);
CHECK_OFFSET(s_actor_view, last_throw_time, 0x7c8);
CHECK_OFFSET(s_actor_view, tracks_target, 0x7cc);
CHECK_OFFSET(s_actor_view, tracks_target_flag, 0x7cc);
CHECK_OFFSET(s_actor_view, planned_destination, 0x7d0);
CHECK_OFFSET(s_actor_view, grenade_target_prop_ref_index, 0x7e0);
CHECK_OFFSET(s_actor_view, grenade_target_vehicle_index, 0x7e4);
CHECK_OFFSET(s_actor_view, throw_direction, 0x7e8);
CHECK_OFFSET(s_actor_view, throw_speed, 0x7f4);
CHECK_OFFSET(s_actor_view, last_jump_attempt_time, 0x7f8);
CHECK_OFFSET(s_actor_view, can_run_sight_check, 0x48);
CHECK_OFFSET(s_actor_view, has_pending_impulse, 0x3b8);
CHECK_OFFSET(s_actor_view, aiming_mode, 0x41c);
CHECK_OFFSET(s_actor_view, requested_animation_mode, 0x450);
CHECK_OFFSET(s_actor_view, axis_override, 0x454);
CHECK_OFFSET(s_actor_view, firing_position_history, 0x400);
CHECK_OFFSET(s_actor_view, goal_type, 0x4ac);
CHECK_OFFSET(s_actor_view, has_attempted_path_search, 0x506);
CHECK_OFFSET(s_actor_view, animation_mode, 0x7fc);
CHECK_OFFSET(s_actor_view, unknown800, 0x800);
CHECK_OFFSET(s_actor_view, output_aiming_mode, 0x80c);
CHECK_OFFSET(s_actor_view, primary_weapon_trigger, 0x820);
CHECK_OFFSET(s_actor_view, secondary_weapon_trigger, 0x824);
CHECK_OFFSET(s_actor_view, output_reference, 0x828);
CHECK_OFFSET(s_actor_view, output_aiming, 0x834);
CHECK_OFFSET(s_actor_view, output_looking, 0x840);
CHECK_OFFSET(s_actor_view, output_point, 0x84c);
CHECK_OFFSET(s_actor_view, unit_action_requests, 0x810);
CHECK_OFFSET(s_actor_view, first_command_script_index, 0x858);
CHECK_OFFSET(s_actor_view, active_command_script_index, 0x85c);
CHECK_OFFSET(s_actor_view, script_result, 0x868);
CHECK_OFFSET(s_actor_view, look_left, 0x2b4);
CHECK_OFFSET(s_actor_view, slots, 0x90);
CHECK_OFFSET(s_actor_view, memory, 0x194);
CHECK_OFFSET(s_actor_view, behavior_requests, 0x1c4);
CHECK_OFFSET(s_actor_view, times, 0x1e8);
CHECK_OFFSET(s_actor_view, can_reuse_firing_position, 0x3f0);

#endif

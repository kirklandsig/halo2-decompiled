/* s_actor_view, the record of one actor in g_actors. An actor is an AI character. It controls a unit
   (a biped or a vehicle) or leads a swarm of creatures.
   The fields stand in groups, each with a comment: who the actor is, the behaviors it runs, what its
   unit does, what it knows of targets and hazards, what the behaviors ask for this tick, how it moves
   and fires, and last the controls that it sends to the unit. The values of the coded fields are the
   enumerations below or in the header that the field's comment names.
   The layout checks after the record give record sizes and selected field offsets in bytes. */

#ifndef ACTOR_DATUM_H
#define ACTOR_DATUM_H

#include "globals.h"
#include "object_queries.h"
#include "actor_behavior_slots.h"
#include "path_point_positions.h"
#include "layout_checks.h"
#include "actor_vehicle_turns.h"

enum
{
	k_maximum_actors = 0x100,
	k_actor_behavior_depth = k_slot_stack_depth,
	k_actor_child_timer_count = 14,
	k_actor_firing_line_flag_count = 4,
	k_actor_animation_mode_flag_count = 2,
	k_fire_override_priority = 1, /* A temporary direction can override even an aim to fire. */
	k_actor_firing_override_count = 3,
	k_actor_crouch_request_flag = 1, /* In s_actor_view::unit_action_requests. */
	k_firing_position_history_count = 4,
	k_dynamic_firing_position_flag = 0x8000, /* In s_reference::block_or_type, for a point of a dynamic firing set. */
	k_actor_team_unspecified = 0,
	k_character_default_team_count = 20
};

/* The values of s_actor_view::behavior_class that the code asks for. g_actor_types_table in actor_props.cpp
   has the names of all 20 classes. */
enum
{
	_behavior_class_elite = 0,
	_behavior_class_grunt = 2,
	_behavior_class_mounted_weapon = 15,
	_behavior_class_prophet = 17
};

/* Values of s_actor_view::flight_steering_mode. actor_update_flight_movement chooses one and a new goal can reset it.
   actor_update_forward_flight can set it to NONE. */
enum
{
	_flight_steering_reset = 0,
	_flight_steering_stationary = 1,
	_flight_steering_forward = 2,
	_flight_steering_hover = 3
};

/* The bit of s_actor_view::weapon_status_flags for a current weapon that is overheated. */
enum
{
	_actor_weapon_overheated_bit = 0,
	k_actor_weapon_overheated_flag = 1 << _actor_weapon_overheated_bit
};

/* Indices in s_actor_view::times shared by the behaviors that set and test the timers. */
enum
{
	k_melee_timer = 3,
	k_cover_pressure_timer = 9,
	_vehicle_board_timer = 13
};

#define k_board_retry_seconds 1.0f

/* What an actor aims or looks at, the values of the direction_type fields in s_actor_view. A prop is the
   record of an object or swarm that a group of nearby actors shares (s_ai_prop in props.h). An actor knows
   it by a prop reference of its own (s_prop_ref). */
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

/* Values of s_actor_view::firing_state */
enum
{
	_actor_firing_idle = 0,
	_actor_firing_initial_delay = 1,
	_actor_firing_burst = 2,
	_actor_firing_burst_delay = 3,
	_actor_firing_primary_only = 4
};

/* Values of s_actor_view::target_type, what the actor fires at */
enum
{
	_actor_target_none = 0,
	k_actor_target_prop = 1,
	k_actor_target_point = 2
};

/* Values of s_actor_view::activity_mode */
enum
{
	_activity_inactive = 0,
	_activity_low = 1,
	_activity_default_stance = 2,
	_activity_intermediate = 3,
	_activity_alert = 4,
	_activity_retreat = 5
};

/* Values of s_actor_view::alert_state. g_actor_threat_alert_table in actor_threat_assessment.cpp gives the
   initial alert request for each threat level unless a script overrides it. */
enum
{
	k_alert_inactive = 0,
	k_alert_baseline = 1,
	k_alert_hazard = 2,
	k_alert_fast_notice = 3,
	k_alert_for_remembered_enemy = 4,
	k_alert_for_recent_sighting = 6,
	k_actor_combat_alertness = 7, /* Sets has_reached_combat_alertness. The squad also requires a target. */
	k_alert_for_nearby_or_facing = 8,
	k_highest_threat_alert = 9
};

#define k_hazard_prediction_seconds 1.5f

/* Values of s_actor_view::hazard_type, a danger to move away from. Higher types win. A tie requires another
   object closer than hazard_distance. Selection zeros the distance until the next measurement. */
enum
{
	_hazard_none = 0,
	_hazard_unit = 1,
	_hazard_projectile = 2,
	_hazard_moving_vehicle = 3,
	_hazard_damaged_vehicle = 4
};

/* Values of s_actor_view::hazard_allegiance, whose hazard it is */
enum
{
	_hazard_hostile_or_unassigned = 0,
	_hazard_friendly = 1,
	_hazard_own = 2
};

/* A ground point and its pathfinding sector, cached by the actor or used in a position search.
   A sector is a patch of walkable ground. */
struct s_location_view
{
	s_path_node_position point;
	long sector_index;
};

/* A firing position, a place to fight from, in the actor's circular history of the last four.
   Empty entries hold g_firing_position_none.
   Adopting a position requests a mark on the old one. Direct claims skip history.
   Recording a position again can only clear its mark. The history test counts marked and unmarked positions. */
struct s_reference_entry
{
	bool is_marked;
	byte unknown1;
	s_reference reference;
};

/* What to aim or look at. The direction type beside it (_actor_direction_) tells which member is in use. */
union u_actor_target
{
	point3f point;
	vector3f vector;
	long prop_ref_index; /* _actor_direction_prop */
	long object_index; /* _actor_direction_object */
};

/* A point the actor moves to or aims at, relative to its reference frame. */
typedef s_path_node_position s_actor_point_target;

/* The actor remembers whether it was chosen to regroup after combat and whether it has begun. */
struct s_actor_regroup_flags
{
	dword has_started_regrouping : 1;
	dword was_chosen_for_regrouping : 1;
	dword unknown : 30;
};

/* The actor requests a jump in the horizontal direction with separate horizontal and vertical speeds. */
struct s_actor_jump_parameters
{
	point2f jump_direction;
	real horizontal_jump_speed;
	real vertical_jump_speed;
};
CHECK_SIZE(s_actor_jump_parameters, 0x10);

/* A slot in the pool of objects. Behaviors and movement use a byte pointer for the different object types. */
struct s_object_header_view
{
	short salt;
	byte flags;
	byte type;
	short cluster_index;
	short size; /* Allocated bytes. */
	byte *object;
};

/* How an order of a command script stands (s_cs_state::order_result). The functions that start and update an order
   for one participant (command_scripts.cpp) return it too. */
enum
{
	_script_order_ongoing = 0,
	_script_order_done = 1,
	_script_order_failed = 2
};

/* s_cs_state::action_flags, what the order has the actor or creature do */
#define k_cs_action_move_direction 1 /* move along direction */
#define k_cs_action_update_facing 2 /* Turn direction with the actor or object. No order sets this bit. */
#define k_cs_action_jumping 4
#define k_cs_action_jump_requested 8
#define k_cs_action_jump_no_post_run 0x10
#define k_cs_action_behavior_started 0x20
#define k_cs_action_swarm_go_to 0x40 /* move to swarm_destination */

/* What the present order of a command script (cs) keeps for the actor, or for each creature of its swarm.
   For a move by heading, direction is the travel direction and facing_mode_or_ticks the facing axis.
   For a jump, direction.i and .j hold forward and upward speeds. facing_mode_or_ticks counts down
   the run before or after the jump request, while ticks limits the whole order.
   In a swarm, k_cs_action_move_direction takes precedence over k_cs_action_swarm_go_to. */
struct s_cs_state
{
	short ticks; /* Swarm movement orders finish by distance and leave this timer unused. */
	byte wait_flags; /* k_script_wait_ (command_scripts.cpp). Unused by swarm orders. */
	byte action_flags; /* k_cs_action_ */
	short order_result; /* _script_order_ongoing, _script_order_done or _script_order_failed */
	byte unknown6[2];
	union
	{
		struct
		{
			short facing_mode_or_ticks;
			byte unknowna[2];
			vector3f direction;
		};
		s_path_node_position swarm_destination;
	};
	point3f origin;
};

CHECK_SIZE(s_cs_state, 0x24);
CHECK_OFFSET(s_cs_state, order_result, 0x4);

/* One entry in g_actors. The squad code uses s_actor_datum in squads.h for the squad links
   and packed status flags. Path following uses s_actor_moving to step between route points.
   Times are game ticks. NONE means the actor has no such reference.
   Some unions give one flag two names, such as is_awake and awake_flag. Both mean the same,
   once as a bool and once as a byte. */
struct s_actor_view
{
	short salt;
	byte unknown002[2];
	short behavior_class; /* The kind of character, such as elite or grunt. See _behavior_class_ above. */
	byte can_update;
	bool is_swarm;
	byte needs_reactivation;
	union
	{
		bool is_awake;
		byte awake_flag;
	};
	union
	{
		bool is_unassigned;
		byte unassigned_flag;
	};
	bool unassigned_actor_flag; /* Scripts can set this while the actor is unassigned. No code here reads it by name. */
	bool is_cleanup_eligible;
	byte pending_deletion;
	byte unknown00e[2];
	long deactivation_time;
	long last_active_cluster_time;

	/* The unit or swarm under control and the squad this actor belongs to. */
	long unit_index;
	long swarm_index;
	long next_actor_index; /* Next in the squad or the unassigned list. */
	short team;
	byte unknown026[2];
	union
	{
		long return_squad_index; /* Squad saved on vehicle entry, or NONE. Pending reassignment keeps the old value. */
		word return_squad_index_low;
	};
	short reassignment_ticks; /* Ticks to next squad search. Starts at NONE, zero on success. */
	byte unknown02e[2];
	union
	{
		long squad_index;
		short squad_index_low;
	};
	long intended_squad_index; /* Squad an unassigned actor joins when it can activate, or NONE. */
	long starting_location_name;
	union
	{
		bool is_awaiting_squad;
		byte awaiting_squad_flag;
	};
	byte unknown03d;
	short bsp_index;

	/* The update schedule controls when the actor can plan a path, track props and check sight. */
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

	/* Each prop reference records what this actor knows about one object or swarm. */
	long first_prop_ref_index;
	byte tracked_prop_ref_indices[0x7c - 0x5c]; /* Eight long indices, cleared to NONE. See props.h. */
	long clump_index; /* Group of nearby actors on the same team. */
	long next_clump_actor_index; /* Next actor in the clump. */

	/* alert_state rates how alarmed the actor is, from k_alert_inactive upward.
	   activity_mode is an _activity_ value. It helps to choose the animation mode and how fast the
	   actor notices props. The actor derives it from alert_state, and a behavior can change it.
	   Scripts can fix alertness. The decay timer builds during a pending drop.
	   An unchanged level adds one tick even after a reset. */
	short activity_mode;
	union
	{
		short alert_state;
		byte alert_state_low_byte;
	};
	union
	{
		long alert_decay_ticks;
		short alert_decay_ticks_low;
	};
	bool has_reached_combat_alertness;
	byte unknown08d[3];

	/* A group runs its chosen child one level deeper in the stack. */
	s_slot slots[k_actor_behavior_depth];
	short deepest_slot_index; /* Index in slots of the deepest running behavior, or NONE. */
	byte unknown192[0x194 - 0x192];
	/* Other actors can invite this one to share a behavior, called a joint. */
	s_joint_invitation joint_invitations[k_maximum_joint_invitations];
	s_behavior_request behavior_requests[k_slot_request_count];
	/* Each child timer holds the tick when it was last set or NONE. Melee uses 3, leap melee 4,
	   cover pressure 9 and sideways evasion 10. */
	long times[k_actor_child_timer_count];

	/* Conditions the behaviors consult when deciding what to do next. */
	union
	{
		bool is_searching;
		byte searching_flag;
	};
	bool can_share_sightings;
	byte is_retreat_blocked;
	bool is_close_approach_enabled;
	bool avoids_vehicles;
	bool is_pursuing_aggressively;
	bool has_handled_pursuit_action;
	union
	{
		bool has_reached_firing_position;
		byte reached_firing_position_flag;
	};
	union
	{
		bool is_blind;
		byte blind_flag;
	};
	union
	{
		byte is_flying;
		bool flying;
	};
	union
	{
		bool has_deployable_weapon;
		byte deployable_weapon_flag;
	};
	byte unknown22b;

	/* Unit motion, seat and health. Drivers face along the vehicle.
	   Swarms clear this block and sample their first creature's motion. */
	point3f head_position;
	point3f position;
	vector3f object_forward; /* Facing of the sampled object. */
	s_location object_location;
	vector3f velocity;
	bool is_airborne;
	union
	{
		bool is_submerged;
		byte submerged_flag;
	};
	byte is_driver;
	byte is_passenger;
	byte is_gunner;
	union
	{
		byte is_in_boarding_seat;
		bool in_boarding_seat;
	};
	byte unknown26a[2];
	long vehicle_index; /* NONE on foot. */
	short steering_mode; /* e_actor_steering_mode in actor_movement.h. */
	byte unknown272[0x274 - 0x272];
	long weapon_holder_index;
	union
	{
		bool has_cached_location;
		byte cached_location_flag;
	};
	byte unknown279[3];
	s_location_view path_location;
	vector3f forward;
	vector3f aim_direction;
	vector3f look_direction;
	vector3f look_left;
	vector3f look_upward;
	real combat_strength;
	union
	{
		real body_vitality;
		long body_vitality_bits;
	};
	union
	{
		real shield_vitality;
		long shield_vitality_bits;
	};
	real recent_body_damage;
	real recent_shield_damage;
	byte has_cached_player_weight;
	byte unknown2e1[3];
	real cached_player_weight;

	/* The last vehicle and seat have a memory timer separate from the delay before reentry. */
	long last_vehicle_index;
	short last_seat_index;
	short vehicle_memory_ticks;
	bool was_vehicle_overturned;
	byte unknown2f1;
	short seat_reentry_delay_ticks;
	short vehicle_exit_delay_ticks;
	byte unknown2f6[2];
	long vehicle_crouch_start_time;

	/* Recent events, player attention and regrouping after combat. */
	long last_casualty_time;
	long transition_object_index; /* Obstacle treated as ordinary to avoid repeating a maneuver, or NONE. */
	short transition_memory_ticks;
	short combat_inactivity_ticks;
	long last_damage_callout_time;
	bool watched_by_player;
	byte unknown30d;
	short player_gaze_ticks;
	short watching_player_index;
	byte unknown312[2];
	s_actor_regroup_flags postcombat_regroup_flags;
	real damage_since_taunt;
	short attention_player_slot; /* Index in g_ai_player_records of the player it watches, or NONE. */
	short player_attention_ticks;
	short player_attention_loss_ticks;
	byte unknown322[2];

	/* The actor counts allies and threats and selects targets from its prop references.
	   Close allies are within 8 units or fighting the same target. Nearby allies are at least partly visible within 3 units. */
	char hostile_prop_count;
	char detected_hostile_count;
	char close_ally_count;
	char nearby_ally_count;
	short threat_level; /* e_prop_threat_level in actor_threat_assessment.h. */
	byte unknown32a[2];
	long highest_threat_prop_ref_index;
	byte unknown330[8];
	long current_target_prop_ref_index; /* NONE without a target. */
	long target_marker;
	bool has_checked_target_marker;
	byte unknown341[3];
	long threat_prop_ref_index; /* Threat to retreat from. */
	long sight_blocker_index;
	byte threat_detection_flags[0x350 - 0x34c]; /* Byte 0 stays set after a target reaches _threat_recently_seen or higher. */
	long lost_contact_ticks; /* NONE until the tracked target reaches _threat_perceived or higher. That resets it to zero. */
	bool reduces_target_bonus;
	byte unknown355[0x358 - 0x355];

	/* The most pressing hazard. A sphere covers its path from here to the predicted position. */
	short hazard_type; /* _hazard_none through _hazard_damaged_vehicle */
	short hazard_allegiance; /* _hazard_hostile_or_unassigned through _hazard_own */
	bool can_dive;
	byte unknown35d;
	bool is_hazard_attached;
	byte unknown35f[0x360 - 0x35f];
	long hazard_object_index;
	/* Projectile owner or vehicle driver, or NONE. Unit hazards leave this and hazard_prop_ref_index zero. */
	long hazard_owner_index;
	long hazard_prop_ref_index;
	union
	{
		real hazard_radius;
		dword hazard_radius_bits;
	};
	point3f hazard_position;
	vector3f hazard_velocity;
	point3f predicted_hazard_position;
	real hazard_distance;
	real hazard_midpoint_distance_squared; /* Squared distance to the previous midpoint when the origin is available. */
	real hazard_bounds_radius;
	union
	{
		point3f hazard_midpoint;
		long hazard_midpoint_bits[sizeof(point3f) / sizeof(long)];
	};
	short hazard_ticks; /* Ticks left or NONE if unknown. Starts at zero and stays zero for moving vehicles. */
	byte unknown3ae[2];

	/* Events that can interrupt a behavior or bring the actor to an ally's aid. */
	short surprise_level; /* 0 without a surprise, 3 for an enemy found close by and 5 for a hit (actor_props.cpp). */
	byte unknown3b2[0x3b4 - 0x3b2];
	long surprise_prop_ref_index;
	bool has_pending_impulse;
	byte unknown3b9[0x3bc - 0x3b9];
	real impulse_magnitude;
	vector3f impulse_direction;
	long support_ally_index; /* The ally that asked this actor for covering fire, or NONE. */
	short support_ally_behavior_type; /* What that ally must be running while it is supported. Not an order to this actor. */
	short support_dialogue_type; /* Spoken reply when the support starts, or NONE. */
	real felt_threat;
	real smoothed_threat;

	/* Only a player's firing line extends crouching. Recent player fire can also halt an approach. */
	union
	{
		byte firing_line_flags[k_actor_firing_line_flag_count];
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
	byte can_cross_broken_surfaces[0x3e8 - 0x3e4]; /* Pathfinding reads the first byte. */
	long last_vehicle_charge_time;
	byte unknown3ec[0x3f0 - 0x3ec];

	/* The firing position search remembers previous choices and the position the actor currently claims. */
	bool can_reuse_firing_position;
	bool has_evaded;
	bool uses_search_areas;
	byte unknown3f3;
	/* An object can supply moving firing points. Passing the attachment test resets
	   failures, so only failed attachment tests can raise the count above one. */
	long dynamic_firing_points_index; /* The set of these points in g_ai_dynamic_firing_points, or NONE. */
	long dynamic_firing_set_owner_index; /* The object that these points surround, or NONE. */
	short dynamic_firing_set_failed_update_ticks; /* Ticks for which the actor has failed to attach to a set. */
	short position_history_index; /* The index starts at the last slot and advances only for new entries, wrapping to zero. */
	s_reference_entry firing_position_history[k_firing_position_history_count];
	s_reference claimed_firing_position; /* g_firing_position_none until the actor claims one. */

	/* Each behavior tick clears aim, gaze, posture and movement requests but keeps the movement goal. */
	short aiming_mode; /* From _actor_aim_default in actor_aim_and_gaze.cpp to _actor_aim_to_fire in actor_behavior.h. */
	byte unknown41e[0x420 - 0x41e];
	short aiming_direction_type; /* An _actor_direction_ value, as for every direction_type below. */
	byte unknown422[0x424 - 0x422];
	u_actor_target aiming_target;
	short looking_mode; /* _actor_look_default and _actor_look_idle in actor_aim_and_gaze.cpp, _actor_look_requested in actor_behavior.h. */
	byte unknown432[0x434 - 0x432];
	short looking_direction_type;
	byte unknown436[0x438 - 0x436];
	u_actor_target looking_target;
	short unused_look_parameter; /* Every explicit look request sets this to NONE. */
	byte unknown446[0x448 - 0x446];
	byte unused_retreat_flag; /* Only retreat sets this after the orders are cleared. */
	bool should_crouch_at_rest;
	bool should_crouch_while_moving;
	byte animation_mode_flags[k_actor_animation_mode_flag_count]; /* Retreat, then skip idle turn. */
	bool requests_precise_facing;
	byte unknown44e[0x450 - 0x44e];
	dword requested_animation_mode; /* NONE lets the actor choose from its activity and flags. */
	/* Walking axis relative to facing (_movement_axis_ in actor_path_maneuvers.h), or NONE for automatic selection.
	   Scripts specify facing relative to the path (unit_facing_axes.h). Facing left means walking right. */
	short axis_override;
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
		struct
		{
			point2f jump_direction;
			real horizontal_jump_speed;
			real vertical_jump_speed;
		};
	};
	union
	{
		byte steering_overrides[0x480 - 0x478];
		struct
		{
			bool ignores_obstacles;
			byte unknown479[3];
			real turn_scale;
		};
	};
	bool should_stop_moving;
	byte should_weave;
	bool can_flight_boost;
	bool uses_half_throttle;
	bool allows_idle_animation;
	bool allows_moving_idle_animation;
	byte unknown486[0x488 - 0x486];

	/* Fire at the current target or at a point supplied by the behavior. */
	bool wants_to_fire;
	byte firing_override_flags[k_actor_firing_override_count]; /* Scatter, ignore firing direction, force fire. */
	bool has_point_target;
	byte unknown48d[0x490 - 0x48d];
	union
	{
		struct
		{
			point3f requested_target_point;
			short target_binding_index; /* NONE for a point in world space. */
		};
		s_path_node_position requested_target_position;
	};
	bool ignores_visibility;
	bool wants_weapon_lowered;
	bool wants_weapon_raised;
	byte unknown4a3;

	/* Orders for the swarm as a whole. */
	byte swarm_order_type; /* A _swarm_order_ value from swarm.h. */
	byte swarm_target_type; /* e_swarm_target_type in swarm.h, or zero for no target. */
	byte unknown4a6[0x4a8 - 0x4a6];
	long swarm_target_index;

	/* A movement goal can name a point, a firing position or a prop to follow. */
	short goal_type; /* A _goal_ value from actor_path_movement.h. It tells which member of the union below is in use. */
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
		struct
		{
			word goal_position_entry_index;
			word goal_position_block_or_type;
		};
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

	/* The goal resolves to this destination before the search builds the path. */
	s_path_node_position destination;
	long destination_sector_index;
	real destination_radius;
	short route_status; /* k_route_none through k_route_incomplete in actor_path_movement.h. */
	bool has_attempted_path_search;
	byte path_failure_data[0x50c - 0x507]; /* s_behavior_actor_view counts failed attempts at 0x508. */

	/* The current route and the links to exclude on a new search. */
	bool has_valid_path;
	byte unknown50d[0x510 - 0x50d];
	s_path_node_position path_destination;
	long path_destination_sector_index;
	real path_destination_gap;
	byte path_start[0x539 - 0x528]; /* Path point followed by the route completion flag. */
	union
	{
		char path_count;
		signed char signed_path_count;
	};
	union
	{
		char path_index;
		signed char signed_path_index;
	};
	byte unknown53b;
	s_actor_point_entry path_entries[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action; /* An _obstacle_ value from actor_path_maneuvers.h, or NONE. */
	byte is_goal_obstructed[0x5b4 - 0x5b2]; /* The first byte records an obstruction at the goal. */
	short path_exclusion_mask; /* Bit i excludes saved link i. The bit after the last saved link
	                              lets the search try a route through destructible obstacles.
	                              This field starts the s_path_link_exclusions record in path.h. */
	short saved_link_count; /* Number of targets in use. */
	byte saved_link_targets[0x5d0 - 0x5b8]; /* Three s_path_link_target records in s_path_link_exclusions. */

	/* Steering follows the route one waypoint at a time and checks for lack of progress. */
	union
	{
		bool is_moving;
		byte moving_flag;
	};
	bool movement_aiming_valid;
	union
	{
		bool has_reached_waypoint;
		byte reached_waypoint_flag;
	};
	bool is_steering_blocked;
	bool is_crouching;
	byte unknown5d5;
	short movement_axis; /* A _movement_axis_ value from actor_path_maneuvers.h. */
	union
	{
		bool is_stuck;
		byte stuck_flag;
	};
	byte unknown5d9;
	short stuck_ticks;	/* Moving ticks within 0.03 units of the reference position. */
	point3f stuck_reference_position;
	short isolated_search_count;
	byte unknown5ea[0x5ec - 0x5ea];
	vector3f path_direction;
	vector3f movement_aiming_direction;
	union
	{
		bool is_turning_in_place;
		byte turning_in_place_flag;
	};
	union
	{
		bool has_movement_override;
		byte movement_override_flag;
	};
	/* s_actor_moving keeps a plane, a distance limit and a timer here, starting at 0x608. */
	byte movement_override_data[0x61e - 0x606];
	short movement_pause_ticks;
	short fire_inhibit_ticks;

	/* Jump velocity, perch position and surface normal saved before takeoff. */
	bool has_jump_velocity;
	byte unknown623;
	real jump_direction_x;
	real jump_direction_y;
	real launch_horizontal_speed;
	real launch_vertical_speed;
	long perch_expiration_time;
	s_path_node_position perch_target;
	vector3f perch_normal;

	/* Flying and driving share steering history. Yaw and pitch are in radians. */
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
			real previous_forward_throttle;
			real steering_yaw;
			real forward_throttle;
			short travel_mode; /* _travel_forward or _travel_strafe in actor_vehicle_strafing.cpp. */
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

	/* A temporary direction can override idle aim and gaze. Each index shares space with a direction vector. */
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_target_index;
	byte override_vector_tail[sizeof(vector3f) - sizeof(long)];
	long idle_aiming_timer; /* Ticks left on the idle aim unless replaced early. */
	long idle_looking_timer; /* Ticks left on the glance. A new idle aim resets both timers. */
	short idle_aiming_direction_type;
	byte unknown6a2[2];
	long idle_aiming_target_index;
	byte idle_aiming_vector_tail[sizeof(vector3f) - sizeof(long)];
	short idle_looking_direction_type;
	byte unknown6b2[2];
	long idle_looking_target_index;
	byte idle_looking_vector_tail[sizeof(vector3f) - sizeof(long)];

	/* Animation and facing after the actor has resolved the behavior requests. */
	bool can_play_idle_animation;
	byte unknown6c1[3];
	long idle_animation_timer; /* Ticks, or NONE when unset. */
	long pending_animation;
	union
	{
		bool requires_facing_alignment;
		byte requires_facing_alignment_byte;
	};
	byte unknown6cd;
	short dialogue_animation_ticks;
	union
	{
		byte is_weapon_lowered;
		bool weapon_lowered;
	};
	union
	{
		bool can_turn_freely; /* The body can turn to follow the aim. The actor skips the aim cone and idle
		                         look limit tests. */
		byte can_turn_freely_byte;
	};
	bool requires_precise_facing;
	byte unknown6d3;
	vector3f reference_facing;
	vector3f aiming_direction;
	vector3f looking_direction;
	byte aiming;
	byte unknown6f9;
	short weave_ticks;

	/* The firing update reads the low word as flags and the high word as the firing state. */
	union
	{
		dword weapon_status_flags;
		struct
		{
			short weapon_flags; /* k_actor_weapon_overheated_flag */
			short firing_state; /* _actor_firing_idle through _actor_firing_primary_only */
		};
	};
	short firing_state_ticks;
	short firing_delay_ticks;
	short shot_delay; /* Ticks. */
	short blocked_ticks;
	byte special_cooldown_bytes[sizeof(short)]; /* Ticks before another special fire attempt. */
	/* After selecting a gunner special attack, the driver must attempt three charges with a gunner special
	   weapon before the next special attack. Attempts without a target count. */
	short remaining_vehicle_charge_attempts;
	byte special_fire_flags[0x710 - 0x70c]; /* Pending special fire and barrel choices. */
	real firing_pattern_blend;
	union
	{
		bool has_moved_during_burst;
		byte moved_during_burst_flag;
	};
	byte unknown715[3];
	long burst_start_time; /* Game tick of the last burst start. NONE initially and during primary-only fire. */
	real burst_distance; /* Head to initial target in world units, including scatter. */
	/* Counts shots that fall short of the target, so actor_has_obstructed_fire can detect an obstacle.
	   Movement resets this count across bursts and stops counting for the current burst. Only shots with
	   aims_with_gravity clear and fired since the latest burst began count. The biped must target a prop at impact.
	   Add one if travel before
	   the impact step falls at least 0.5 units short of burst_distance, unless the hit object and target share the same
	   outermost parent. Otherwise subtract two, down to zero. */
	short short_impact_count;

	/* The current shot can follow a prop or a point. s_actor_combat_view spells out the aim and burst fields. */
	short target_type; /* _actor_target_none, k_actor_target_prop or k_actor_target_point */
	long target_prop_ref_index; /* The prop it fires at. Shares storage with the start of a point target. */
	byte point_target_tail[sizeof(s_path_node_position) - sizeof(long)];
	long target_ticks;
	byte target_tracking_data[0x758 - 0x738]; /* Visibility, aim position and target distance. */
	vector3f combat_direction;
	real aim_distance;
	byte burst_aim_data[0x79c - 0x768]; /* Aim bases, offset and offset per step. */
	point3f aim_point;
	byte ballistic_arc_flag;
	byte unknown7a9[3];
	real projectile_speed;
	vector3f launch_direction;
	real projectile_error;
	real outgoing_damage_scale;

	/* The grenade plan records a destination, any moving target and the velocity of the throw. */
	short grenade_attempt_ticks;
	bool uses_high_throw_arc;
	byte unknown7c7;
	long last_throw_time; /* Tick when the unit last accepted a grenade throw request, or NONE before the first acceptance. */
	union
	{
		bool tracks_target;
		byte tracks_target_flag;
	};
	byte unknown7cd[3];
	s_path_node_position planned_destination;
	long grenade_target_prop_ref_index;
	long grenade_target_vehicle_index;
	vector3f throw_direction;
	real throw_speed;

	/* Animation and controls sent to the unit. */
	long last_jump_attempt_time;
	long animation_mode; /* A string handle from string_handles.h, as in requested_animation_mode. */
	long unused_control_value; /* Reset to NONE, never sent to the unit. */
	byte unknown804[8];
	short output_aiming_mode; /* 1 (_unit_aim_casual in unit_object_type.h) below k_alert_hazard, else 0. */
	byte unknown80e[2];
	union
	{
		struct
		{
			// Bit numbers refer to the whole unit_action_requests word copied to the unit's buttons.
			// Crouch is bit 0, jump 1, precise facing 3 and boost 11.
			dword low_action_flags : 13;
			dword phantom_power_button : 1; /* Vehicle melee sets this within horizontal range. */
			// Bit 15 supplies a look point. Primary and secondary triggers use bits 16 and 17
			// for the main hand and 21 and 22 for the offhand. Bit 27 requests a lowered weapon.
			dword high_action_flags : 18;
		} unit_action_bits;
		dword unit_action_requests;
	};
	vector3f movement; /* Movement throttle. */
	real primary_weapon_trigger;
	real offhand_weapon_trigger;
	vector3f output_facing; /* The direction the body should face. */
	vector3f output_aiming;
	vector3f output_looking;
	vector3f output_point; /* World look point when bit 15 of unit_action_requests is set. */

	/* Command scripts queued for this actor. */
	long first_command_script_index;
	long active_command_script_index;	/* Active script, including a suspended script, or NONE. */
	byte unknown860[4];
	s_cs_state order;
};

/* Layout checks for the records above, then for the fields of s_actor_view. */
CHECK_SIZE(s_joint_invitation, 0xc);
CHECK_OFFSET(s_joint_invitation, participant_index, 0x2);
CHECK_OFFSET(s_joint_invitation, joint_index, 0x4);
CHECK_OFFSET(s_joint_invitation, expiration_time, 0x8);
CHECK_SIZE(s_location_view, 0x14);
CHECK_OFFSET(s_location_view, sector_index, 0x10);
CHECK_SIZE(s_reference_entry, 0x6);
CHECK_OFFSET(s_reference_entry, reference, 0x2);
CHECK_SIZE(u_actor_target, 0xc);
CHECK_SIZE(s_actor_regroup_flags, 0x4);
CHECK_SIZE(s_actor_point_entry, 0x1c);
CHECK_OFFSET(s_actor_point_entry, link_index, 8);
CHECK_OFFSET(s_actor_point_entry, point, 0xc);
CHECK_SIZE(s_actor_view, 0x888);
CHECK_OFFSET(s_actor_view, salt, 0);
CHECK_OFFSET(s_actor_view, behavior_class, 0x4);
CHECK_OFFSET(s_actor_view, is_swarm, 0x7);
CHECK_OFFSET(s_actor_view, needs_reactivation, 0x8);
CHECK_OFFSET(s_actor_view, awake_flag, 0x9);
CHECK_OFFSET(s_actor_view, is_awake, 0x9);
CHECK_OFFSET(s_actor_view, unassigned_flag, 0xa);
CHECK_OFFSET(s_actor_view, is_unassigned, 0xa);
CHECK_OFFSET(s_actor_view, unassigned_actor_flag, 0xb);
CHECK_OFFSET(s_actor_view, is_cleanup_eligible, 0xc);
CHECK_OFFSET(s_actor_view, pending_deletion, 0xd);
CHECK_OFFSET(s_actor_view, deactivation_time, 0x10);
CHECK_OFFSET(s_actor_view, last_active_cluster_time, 0x14);
CHECK_OFFSET(s_actor_view, unit_index, 0x18);
CHECK_OFFSET(s_actor_view, swarm_index, 0x1c);
CHECK_OFFSET(s_actor_view, next_actor_index, 0x20);
CHECK_OFFSET(s_actor_view, team, 0x24);
CHECK_OFFSET(s_actor_view, return_squad_index, 0x28);
CHECK_OFFSET(s_actor_view, return_squad_index_low, 0x28);
CHECK_OFFSET(s_actor_view, reassignment_ticks, 0x2c);
CHECK_OFFSET(s_actor_view, squad_index, 0x30);
CHECK_OFFSET(s_actor_view, intended_squad_index, 0x34);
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
CHECK_OFFSET(s_actor_view, has_reached_combat_alertness, 0x8c);
CHECK_OFFSET(s_actor_view, deepest_slot_index, 0x190);
CHECK_OFFSET(s_actor_view, searching_flag, 0x220);
CHECK_OFFSET(s_actor_view, can_share_sightings, 0x221);
CHECK_OFFSET(s_actor_view, is_retreat_blocked, 0x222);
CHECK_OFFSET(s_actor_view, is_close_approach_enabled, 0x223);
CHECK_OFFSET(s_actor_view, avoids_vehicles, 0x224);
CHECK_OFFSET(s_actor_view, is_pursuing_aggressively, 0x225);
CHECK_OFFSET(s_actor_view, has_handled_pursuit_action, 0x226);
CHECK_OFFSET(s_actor_view, reached_firing_position_flag, 0x227);
CHECK_OFFSET(s_actor_view, blind_flag, 0x228);
CHECK_OFFSET(s_actor_view, flying, 0x229);
CHECK_OFFSET(s_actor_view, deployable_weapon_flag, 0x22a);
CHECK_OFFSET(s_actor_view, head_position, 0x22c);
CHECK_OFFSET(s_actor_view, position, 0x238);
CHECK_OFFSET(s_actor_view, object_forward, 0x244);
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
CHECK_OFFSET(s_actor_view, path_location.point.binding_index, 0x288);
CHECK_OFFSET(s_actor_view, path_location.sector_index, 0x28c);
CHECK_OFFSET(s_actor_view, forward, 0x290);
CHECK_OFFSET(s_actor_view, aim_direction, 0x29c);
CHECK_OFFSET(s_actor_view, look_direction, 0x2a8);
CHECK_OFFSET(s_actor_view, look_upward, 0x2c0);
CHECK_OFFSET(s_actor_view, combat_strength, 0x2cc);
CHECK_OFFSET(s_actor_view, body_vitality_bits, 0x2d0);
CHECK_OFFSET(s_actor_view, shield_vitality_bits, 0x2d4);
CHECK_OFFSET(s_actor_view, recent_body_damage, 0x2d8);
CHECK_OFFSET(s_actor_view, recent_shield_damage, 0x2dc);
CHECK_OFFSET(s_actor_view, has_cached_player_weight, 0x2e0);
CHECK_OFFSET(s_actor_view, cached_player_weight, 0x2e4);
CHECK_OFFSET(s_actor_view, last_vehicle_index, 0x2e8);
CHECK_OFFSET(s_actor_view, last_seat_index, 0x2ec);
CHECK_OFFSET(s_actor_view, vehicle_memory_ticks, 0x2ee);
CHECK_OFFSET(s_actor_view, was_vehicle_overturned, 0x2f0);
CHECK_OFFSET(s_actor_view, seat_reentry_delay_ticks, 0x2f2);
CHECK_OFFSET(s_actor_view, vehicle_exit_delay_ticks, 0x2f4);
CHECK_OFFSET(s_actor_view, vehicle_crouch_start_time, 0x2f8);
CHECK_OFFSET(s_actor_view, last_casualty_time, 0x2fc);
CHECK_OFFSET(s_actor_view, transition_object_index, 0x300);
CHECK_OFFSET(s_actor_view, transition_memory_ticks, 0x304);
CHECK_OFFSET(s_actor_view, combat_inactivity_ticks, 0x306);
CHECK_OFFSET(s_actor_view, last_damage_callout_time, 0x308);
CHECK_OFFSET(s_actor_view, watched_by_player, 0x30c);
CHECK_OFFSET(s_actor_view, player_gaze_ticks, 0x30e);
CHECK_OFFSET(s_actor_view, watching_player_index, 0x310);
CHECK_OFFSET(s_actor_view, damage_since_taunt, 0x318);
CHECK_OFFSET(s_actor_view, attention_player_slot, 0x31c);
CHECK_OFFSET(s_actor_view, player_attention_ticks, 0x31e);
CHECK_OFFSET(s_actor_view, player_attention_loss_ticks, 0x320);
CHECK_OFFSET(s_actor_view, detected_hostile_count, 0x325);
CHECK_OFFSET(s_actor_view, close_ally_count, 0x326);
CHECK_OFFSET(s_actor_view, nearby_ally_count, 0x327);
CHECK_OFFSET(s_actor_view, hostile_prop_count, 0x324);
CHECK_OFFSET(s_actor_view, threat_level, 0x328);
CHECK_OFFSET(s_actor_view, highest_threat_prop_ref_index, 0x32c);
CHECK_OFFSET(s_actor_view, current_target_prop_ref_index, 0x338);
CHECK_OFFSET(s_actor_view, target_marker, 0x33c);
CHECK_OFFSET(s_actor_view, has_checked_target_marker, 0x340);
CHECK_OFFSET(s_actor_view, threat_prop_ref_index, 0x344);
CHECK_OFFSET(s_actor_view, sight_blocker_index, 0x348);
CHECK_OFFSET(s_actor_view, lost_contact_ticks, 0x350);
CHECK_OFFSET(s_actor_view, reduces_target_bonus, 0x354);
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
CHECK_OFFSET(s_actor_view, uses_search_areas, 0x3f2);
CHECK_OFFSET(s_actor_view, dynamic_firing_points_index, 0x3f4);
CHECK_OFFSET(s_actor_view, dynamic_firing_set_owner_index, 0x3f8);
CHECK_OFFSET(s_actor_view, dynamic_firing_set_failed_update_ticks, 0x3fc);
CHECK_OFFSET(s_actor_view, claimed_firing_position, 0x418);
CHECK_OFFSET(s_actor_view, unused_look_parameter, 0x444);
CHECK_OFFSET(s_actor_view, unused_retreat_flag, 0x448);
CHECK_OFFSET(s_actor_view, requests_precise_facing, 0x44d);
CHECK_OFFSET(s_actor_view, jump_direction, 0x468);
CHECK_OFFSET(s_actor_view, horizontal_jump_speed, 0x470);
CHECK_OFFSET(s_actor_view, vertical_jump_speed, 0x474);
CHECK_OFFSET(s_actor_view, ignores_obstacles, 0x478);
CHECK_OFFSET(s_actor_view, turn_scale, 0x47c);
CHECK_OFFSET(s_actor_view, should_stop_moving, 0x480);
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
CHECK_OFFSET(s_actor_view, destination_sector_index, 0x4fc);
CHECK_OFFSET(s_actor_view, has_valid_path, 0x50c);
CHECK_OFFSET(s_actor_view, path_entries, 0x53c);
CHECK_OFFSET(s_actor_view, signed_path_count, 0x539);
CHECK_OFFSET(s_actor_view, signed_path_index, 0x53a);
CHECK_OFFSET(s_actor_view, path_index, 0x53a);
CHECK_OFFSET(s_actor_view, blocking_object_index, 0x5ac);
CHECK_OFFSET(s_actor_view, obstacle_action, 0x5b0);
CHECK_OFFSET(s_actor_view, path_destination_sector_index, 0x520);
CHECK_OFFSET(s_actor_view, path_exclusion_mask, 0x5b4);
CHECK_OFFSET(s_actor_view, saved_link_count, 0x5b6);
CHECK_OFFSET(s_actor_view, saved_link_targets, 0x5b8);
CHECK_OFFSET(s_actor_view, is_moving, 0x5d0);
CHECK_OFFSET(s_actor_view, moving_flag, 0x5d0);
CHECK_OFFSET(s_actor_view, movement_aiming_valid, 0x5d1);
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
CHECK_OFFSET(s_actor_view, previous_forward_throttle, 0x658);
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
CHECK_OFFSET(s_actor_view, idle_aiming_target_index, 0x6a4);
CHECK_OFFSET(s_actor_view, idle_looking_direction_type, 0x6b0);
CHECK_OFFSET(s_actor_view, idle_looking_target_index, 0x6b4);
CHECK_OFFSET(s_actor_view, can_play_idle_animation, 0x6c0);
CHECK_OFFSET(s_actor_view, idle_animation_timer, 0x6c4);
CHECK_OFFSET(s_actor_view, pending_animation, 0x6c8);
CHECK_OFFSET(s_actor_view, requires_facing_alignment_byte, 0x6cc);
CHECK_OFFSET(s_actor_view, requires_facing_alignment, 0x6cc);
CHECK_OFFSET(s_actor_view, dialogue_animation_ticks, 0x6ce);
CHECK_OFFSET(s_actor_view, is_weapon_lowered, 0x6d0);
CHECK_OFFSET(s_actor_view, can_turn_freely, 0x6d1);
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
CHECK_OFFSET(s_actor_view, remaining_vehicle_charge_attempts, 0x70a);
CHECK_OFFSET(s_actor_view, firing_pattern_blend, 0x710);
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
CHECK_OFFSET(s_actor_view, uses_high_throw_arc, 0x7c6);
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
CHECK_OFFSET(s_actor_view, target_binding_index, 0x49c);
CHECK_OFFSET(s_actor_view, goal_type, 0x4ac);
CHECK_OFFSET(s_actor_view, has_attempted_path_search, 0x506);
CHECK_OFFSET(s_actor_view, animation_mode, 0x7fc);
CHECK_OFFSET(s_actor_view, unused_control_value, 0x800);
CHECK_OFFSET(s_actor_view, output_aiming_mode, 0x80c);
CHECK_OFFSET(s_actor_view, primary_weapon_trigger, 0x820);
CHECK_OFFSET(s_actor_view, offhand_weapon_trigger, 0x824);
CHECK_OFFSET(s_actor_view, output_facing, 0x828);
CHECK_OFFSET(s_actor_view, output_aiming, 0x834);
CHECK_OFFSET(s_actor_view, output_looking, 0x840);
CHECK_OFFSET(s_actor_view, output_point, 0x84c);
CHECK_OFFSET(s_actor_view, unit_action_requests, 0x810);
CHECK_OFFSET(s_actor_view, first_command_script_index, 0x858);
CHECK_OFFSET(s_actor_view, active_command_script_index, 0x85c);
CHECK_OFFSET(s_actor_view, order, 0x864);
CHECK_OFFSET(s_actor_view, order.order_result, 0x868);
CHECK_OFFSET(s_actor_view, look_left, 0x2b4);
CHECK_OFFSET(s_actor_view, slots, 0x90);
CHECK_OFFSET(s_actor_view, joint_invitations, 0x194);
CHECK_OFFSET(s_actor_view, behavior_requests, 0x1c4);
CHECK_OFFSET(s_actor_view, times, 0x1e8);
CHECK_OFFSET(s_actor_view, can_reuse_firing_position, 0x3f0);

#endif

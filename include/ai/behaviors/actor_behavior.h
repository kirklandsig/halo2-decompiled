/* An actor runs a stack of behaviors. Groups choose children, triggers suggest new behaviors and each running
   behavior keeps its own state in one slot. The enum beginning with _behavior_empty gives each behavior's index in
   g_actor_behavior_handler_table. The records below it describe what individual behaviors save in their
   slots. The functions at the end start behaviors, queue requests and update the running behavior.
   An action has no children. It can direct movement and set controls. A joint behavior can involve
   several actors. A prop reference records what one actor knows about an object or swarm. */

#ifndef ACTOR_BEHAVIOR_H
#define ACTOR_BEHAVIOR_H

#include "slot_handler.h"
#include "layout_checks.h"

enum
{
	_slot_trigger = 0,
	_slot_group = 1,
	_slot_action = 2,
	k_initial_decision_stamp = -2 /* For disabled_decision_stamp: no decision has barred the behavior yet. */
};

/* The priorities a behavior gives itself, then two answers of an evaluator or chooser. An answer can also be
   a behavior type to start or NONE. g_actor_behavior_result_continue and g_actor_behavior_result_abort hold the
   same two values. */
enum
{
	k_actor_priority_none = 0,
	k_actor_priority_minimum = 1,
	k_actor_priority_high = 3,
	k_actor_result_continue = -2, /* Keep the running child. */
	k_actor_result_abort = -3 /* End the group. */
};

/* The melee request selects a strike animation unless a rising or airborne strike takes precedence. */
enum
{
	_actor_strike_normal = 0,
	_actor_strike_rear = 1,
	_actor_strike_restricted = 2,
	_actor_strike_extended = 3
};

enum
{
	_slot_running = 0,
	_slot_stopped = 1,
	_slot_failed = 2,
	k_behavior_is_joint = 1,
	k_behavior_type_word_shift = 5,
	k_behavior_type_bit_mask = 31
};

enum
{
	_actor_look_requested = 2,
	_actor_aim_requested = 2,
	_actor_aim_while_moving = 3,
	_actor_aim_to_fire = 4
};

enum
{
	k_child_can_interrupt_flag = 1, /* The child can challenge the running child. */
	_group_start_timer = -2 /* Only on the tick when the group began. */
};

/* The group start check compares ticks directly and ignores the child's delay in seconds. */
#define k_group_start_unused_delay -1.0f

/* Handler masks use bits 0 to 9 for alertness, 11 for drivers, 12 for passengers and 10 for everyone else.
   Both the alertness bit and the movement bit must be set. NONE (-1) allows every combination.
   Alert states run from 0 (inactive) to 9. The actor enters combat at 7. actor_datum.h names some of
   them, from k_alert_inactive to k_actor_combat_alertness. */
enum
{
	k_any_alert_on_foot_or_driver_mask = 0xfff,
	k_target_search_states = 0xffc, /* Alert states 2 through 9 on foot or driving. */
	k_any_alert_driver_mask = 0xbff,
	k_alert_driver_mask = 0xbfe, /* Alert states 1 through 9 driving. */
	k_any_alert_on_foot_mask = 0x7ff,
	k_alert_states_2_to_9 = 0x1ffc, /* On foot, driving or riding as a passenger. */
	k_behavior_alert_states = 0x1ff8, /* Alert states 3 through 9 in any movement mode. */
	k_ranged_attack_states = 0x17f8, /* Alert states 3 through 9 on foot or riding as a passenger. */
	k_alert_on_foot_mask = 0x7fe, /* Alert states 1 through 9 on foot. */
	k_rally_and_retreat_states = 0xff0, /* Alert states 4 through 9 on foot or driving. */
	k_combat_on_foot_mask = 0x780, /* Alert states 7 through 9 on foot. */
	k_grenade_on_foot_mask = 0x7f0, /* Alert states 4 through 9 on foot. */
	k_vehicle_seat_capacity = 0x40 /* Not a mask. The length of the arrays that receive a vehicle's seats. */
};

/* The behavior types, which index g_actor_behavior_handler_table. Some handlers there have another name than
   their type: root for _behavior_top, idle for _behavior_at_rest, cover for _behavior_take_cover,
   aggression for _behavior_aggression_trigger, rally_group for _behavior_rally,
   vehicle_board for _behavior_boarding_vehicle, postcombat for _behavior_after_combat, postcombat_allies for
   _behavior_after_combat_allies, patrol for _behavior_patrol_route and formation for _behavior_hold_formation. */
enum
{
	_behavior_empty = 0, /* No handler occupies this entry. */
	_behavior_top = 0x1,
	_behavior_at_rest = 0x2,
	_behavior_immediate_finish = 0x3,
	_behavior_command_script = 0x4,
	_behavior_hold_position = 0x5,
	_behavior_follow_leader = 0x6,
	_behavior_wait = 0x7,
	_behavior_smash_obstacle = 0x8,
	_behavior_shoot_obstacle = 0x9,
	_behavior_cover_wait = 0xa,
	_behavior_support_ally = 0xb,
	_behavior_flee_projectile = 0xc,
	_behavior_combat = 0xe,
	_behavior_ranged_attack = 0xf,
	_behavior_melee = 0x10,
	_behavior_leap_melee = 0x11,
	_behavior_stalk = 0x12,
	_behavior_infantry_grenade = 0x13,
	_behavior_vehicle_grenade = 0x14,
	_behavior_close_approach = 0x15,
	_behavior_squad_area_trigger = 0x16,
	_behavior_lone_aggression = 0x18,
	_behavior_threat_aggression = 0x19,
	_behavior_joint_search = 0x1b,
	_behavior_inspect_trigger = 0x1c,
	_behavior_shoot_blocker = 0x1d,
	_behavior_suppressive_fire = 0x1e,
	_behavior_grenade_probe = 0x1f,
	_behavior_blocker_leap = 0x20,
	_behavior_target_search = 0x22,
	_behavior_inspect = 0x23,
	_behavior_track_target = 0x24,
	_behavior_share_sightings = 0x25,
	_behavior_search_area = 0x26,
	_behavior_after_search = 0x27,
	_behavior_request_support = 0x28,
	_behavior_cover_group = 0x2a,
	_behavior_take_cover = 0x2b,
	_behavior_peek = 0x2c,
	_behavior_avoid_threat = 0x2d,
	_behavior_evade_trigger = 0x2e,
	_behavior_dive_trigger = 0x2f,
	_behavior_cover_pressure = 0x30,
	_behavior_crouch_trigger = 0x31,
	_behavior_cover_melee = 0x32,
	_behavior_cover_proximity = 0x33,
	_behavior_cover_unreachable = 0x34,
	_behavior_cover_outmatched = 0x35,
	_behavior_cover_regroup = 0x36,
	_behavior_retreat_group = 0x38,
	_behavior_retreat_grenade = 0x39,
	_behavior_retreat = 0x3a,
	_behavior_retreat_wait = 0x3b,
	_behavior_retreat_shield = 0x3c,
	_behavior_retreat_outmatched = 0x3d,
	_behavior_retreat_leader = 0x3e,
	_behavior_retreat_casualty = 0x3f,
	_behavior_retreat_pressure = 0x40,
	_behavior_retreat_proximity = 0x41,
	_behavior_aggression_trigger = 0x42,
	_behavior_retreat_surprise = 0x43,
	_behavior_retreat_overheat = 0x44,
	_behavior_rally = 0x46,
	_behavior_joint_rally = 0x47,
	_behavior_rally_range = 0x48,
	_behavior_rally_attention = 0x49,
	_behavior_retreat_rally = 0x4a,
	_behavior_vehicle_enter = 0x4c,
	_behavior_player_vehicle = 0x4d,
	_behavior_vehicle_reentry = 0x4e,
	_behavior_vehicle_seek = 0x4f,
	_behavior_boarding_vehicle = 0x50,
	_behavior_vehicle_combat = 0x51,
	_behavior_vehicle_charging = 0x52,
	_behavior_vehicle_ram = 0x53,
	_behavior_vehicle_reposition = 0x54,
	_behavior_cover_vehicle = 0x55,
	_behavior_cover_rear = 0x56,
	_behavior_cover_passenger = 0x57,
	_behavior_driver_evasion = 0x58,
	_behavior_vehicle_collect = 0x59,
	_behavior_vehicle_halt = 0x5a,
	_behavior_vehicle_exit = 0x5b,
	_behavior_vehicle_escape = 0x5c,
	_behavior_vehicle_flip = 0x5d,
	_behavior_vehicle_crouch = 0x5e,
	_behavior_vehicle_patrol = 0x5f,
	_behavior_vehicle_area = 0x60,
	_behavior_after_combat = 0x62,
	_behavior_after_combat_allies = 0x63,
	_behavior_ally_body = 0x64,
	_behavior_enemy_body = 0x65,
	_behavior_regroup = 0x66,
	_behavior_default = 0x68,
	_behavior_standby = 0x6a,
	_behavior_squad_area = 0x6b,
	_behavior_point_circuit = 0x6c,
	_behavior_patrol_route = 0x6d,
	_behavior_never_trigger = 0x6e,
	_behavior_group_pause = 0x70,
	_behavior_swarm_root = 0x72,
	_behavior_swarm_attack = 0x73,
	_behavior_swarm_hold_distance = 0x74,
	_behavior_swarm_claim_body = 0x75,
	_behavior_swarm_scatter = 0x76,
	_behavior_release_creature = 0x77,
	_behavior_group_assault = 0x78,
	_behavior_taunt = 0x79,
	_behavior_choose_weapon = 0x7b,
	_behavior_vehicle_melee = 0x7c,
	_behavior_hold_formation = 0x7e,
	_behavior_provoke_ally = 0x7f,
	_behavior_impulse_reaction = 0x80,
	_behavior_path_recovery = 0x81,
	_behavior_deploy_weapon = 0x82
};

enum
{
	k_flee_request_ticks = 1,
	k_flee_request_priority = 3
};

enum
{
	k_joint_invitation_priority = 3,
	k_joint_pair_size = 2
};

/* Default score for equally preferred guests. Excess guests with the lowest scores
   lose their places but count until they leave. The leader is exempt. */
#define k_joint_default_invitation_score 1.0f

/* Retreat triggers can supply a threat other than the current target and override this default line.
   Without a threat, the retreat group requests no line. */
enum { _dialogue_retreat_default = 0x3d };

/* How long to investigate if the character has no tracking settings. */
#define k_default_investigation_seconds 8.0f

/* The target search group times the search and remembers which target its children are pursuing. */
struct s_target_search_slot
{
	s_slot_header header;
	bool unused_search_flag; // The search clears this flag and never reads it.
	byte unknown0d;
	short duration_ticks;
	short callout_delay_ticks; /* Ticks from start, or NONE if no sighting is on record then. */
	byte unknown12[2];
	long start_time; /* Game tick when the search began. */
	long prop_ref_index;
	byte unknown1c[sizeof(s_slot) - 0x1c];
};
CHECK_SIZE(s_target_search_slot, sizeof(s_slot));
CHECK_OFFSET(s_target_search_slot, prop_ref_index, 0x18);

/* The script waits while child_active is set and the child is eligible, running
   and asks to continue. Otherwise it steps. Interruption suspends the actor's
   active script for later resumption only if finished is clear. */
struct s_command_script_behavior_state
{
	s_slot_header header;
	byte unknown0c[5];
	bool finished;          /* the script ends, has no thread or is no longer active */
	bool child_active;      /* the script selected a child other than at-rest for the next level */
	byte unknown13[sizeof(s_slot) - 0x13];
};
CHECK_SIZE(s_command_script_behavior_state, sizeof(s_slot));

enum { k_retreat_dialogue_priority = 0xd };

/* The retreat group saves the requested threat or, without a request, the current target. */
struct s_retreat_group_slot
{
	s_slot_header header;
	bool has_retreat_request;
	byte unknown0d[3];
	long threat_prop_ref_index;
	short callout_type; /* NONE selects the usual retreat line. */
	byte unknown16[sizeof(s_slot) - 0x16];
};

CHECK_SIZE(s_retreat_group_slot, sizeof(s_slot));
CHECK_OFFSET(s_retreat_group_slot, threat_prop_ref_index, 0x10);
CHECK_OFFSET(s_retreat_group_slot, callout_type, 0x14);

/* The requesting behavior can supply a threat actor and minimum duration. Otherwise retreat
   requires a current threat and sets no minimum. A successful start clears unused_search_flag.
   No code sets it, and no code reads the copy in the request for a firing position. With a current threat reference
   that search runs from the threat, otherwise from the remembered actor's position. */
struct s_actor_retreat_route
{
	short forced_retreat_ticks;
	union
	{
		byte unused_search_flag_byte;
		bool unused_search_flag;
	};
	bool needs_new_position;
	s_reference destination_reference; /* g_firing_position_none if no destination is set. */
	bool can_reuse_position;
	bool has_given_up;
	bool has_reached_safety;
	byte unknown0b;
	long elapsed_ticks;
	long threat_actor_index; /* Fallback when the threat prop is lost, or NONE. */
	bool is_initialized;
	byte unknown15;
	short dialogue_delay_ticks;
	byte unknown18[sizeof(s_slot) - sizeof(s_slot_header) - 0x18];
};
CHECK_SIZE(s_actor_retreat_route, 0x34);

/* The retreat behavior keeps its route across movement and control updates. */
struct s_retreat_slot_state
{
	s_slot_header header;
	s_actor_retreat_route route;
};
CHECK_SIZE(s_retreat_slot_state, sizeof(s_slot));
CHECK_OFFSET(s_retreat_slot_state, route.forced_retreat_ticks, 0xc);
CHECK_OFFSET(s_retreat_slot_state, route.needs_new_position, 0xf);
CHECK_OFFSET(s_retreat_slot_state, route.destination_reference, 0x10);
CHECK_OFFSET(s_retreat_slot_state, route.can_reuse_position, 0x14);
CHECK_OFFSET(s_retreat_slot_state, route.has_given_up, 0x15);
CHECK_OFFSET(s_retreat_slot_state, route.has_reached_safety, 0x16);
CHECK_OFFSET(s_retreat_slot_state, route.elapsed_ticks, 0x18);
CHECK_OFFSET(s_retreat_slot_state, route.threat_actor_index, 0x1c);
CHECK_OFFSET(s_retreat_slot_state, route.is_initialized, 0x20);
CHECK_OFFSET(s_retreat_slot_state, route.dialogue_delay_ticks, 0x22);

/* A body visit saves the destination and how long the actor can spend getting there and waiting.
   A successful body visit start clears only this part of the slot, through the radius. */
struct s_actor_body_visit_state
{
	long prop_ref_index;
	short wait_ticks;
	short timeout_ticks;
	short unused_visit_value; // Both visits set this to 2. No callback reads it.
	bool has_requested_callout; /* Set even if the visit or casualty line was refused. The start line is separate. */
	bool has_move_goal;
	bool arrived;
	bool can_regroup;
	byte unknown0e[2];
	s_path_node_position destination;
	long sector_index;
	real radius; /* Allies request a hold inside this radius and mark arrival within two units. Enemy fire has a separate range. */
};
CHECK_SIZE(s_actor_body_visit_state, 0x28);
CHECK_OFFSET(s_actor_body_visit_state, destination, 0x10);
CHECK_OFFSET(s_actor_body_visit_state, radius, 0x24);

/* Body visits and both postcombat groups share this layout. Visits count wait_ticks down
   when has_move_goal is set and the route reports arrival, or when arrived is set.
   The first group counts up to a casualty callout. */
struct s_postcombat_slot_state
{
	s_slot_header header;
	s_actor_body_visit_state visit;
	byte unknown34[sizeof(s_slot) - 0x34];
};
CHECK_SIZE(s_postcombat_slot_state, sizeof(s_slot));
CHECK_OFFSET(s_postcombat_slot_state, visit.has_move_goal, 0x17);
CHECK_OFFSET(s_postcombat_slot_state, visit.sector_index, 0x2c);
CHECK_OFFSET(s_postcombat_slot_state, visit.destination, 0x1c);
CHECK_OFFSET(s_postcombat_slot_state, visit.radius, 0x30);

/* The point circuit keeps the next point index here. The wait behavior counts down ticks instead. */
struct s_counter_behavior_state
{
	s_slot_header header;
	short counter;
	byte unknown0e[sizeof(s_slot) - 0xe];
};
CHECK_SIZE(s_counter_behavior_state, sizeof(s_slot));

/* The boarding behavior tracks the approach seat and the seat of the rider it attacks. */
struct s_boarding_state
{
	long prop_ref_index;
	long vehicle_index;
	short target_seat_index;
	short boarding_seat_index;
	bool entry_complete;
	bool requested_boarding_action;
	bool approach_vertically;
	bool has_aim_direction;
	point3f aim_direction;
	byte unknown1c[sizeof(s_slot) - sizeof(s_slot_header) - 0x1c];
};
CHECK_SIZE(s_boarding_state, sizeof(s_slot) - sizeof(s_slot_header));
CHECK_OFFSET(s_boarding_state, aim_direction, 0x10);

struct s_vehicle_board_slot_state
{
	s_slot_header header;
	s_boarding_state boarding;
};
CHECK_SIZE(s_vehicle_board_slot_state, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_board_slot_state, boarding.target_seat_index, 0x14);
CHECK_OFFSET(s_vehicle_board_slot_state, boarding.entry_complete, 0x18);
CHECK_OFFSET(s_vehicle_board_slot_state, boarding.aim_direction, 0x1c);

/* The close approach (_behavior_close_approach) brings the actor close to its target.
   Its state names the target and tells whether the actor has settled near it.
   After a search, the actor settles below 1.25 units. Until then it uses half throttle
   and requests a moving crouch below 2.5 units. With a target it always requests a crouch at rest.
   A new target or a distance over 3.75 units after a search clears both flags. */
struct s_close_approach_slot_state
{
	s_slot_header header;
	long prop_ref_index; /* Last saved target, or NONE if removed. */
	bool has_searched_for_position; /* Set even when the search finds none. */
	bool settled; /* Stays set even if the distance grows back past 1.25 units. */
	byte unknown12[sizeof(s_slot) - 0x12];
};
CHECK_SIZE(s_close_approach_slot_state, sizeof(s_slot));

enum { k_deployment_exclusion_count = 4 };

// What an actor remembers while it takes a weapon to a deployment point and sets it up: the placed weapon,
// the facing, a point from the script and the points that failed.
// Only automatic deployment skips points with failed movement requests.
// Both automatic and scripted deployment count failures toward the retry limit.
struct s_weapon_deployment_state
{
	bool was_deployment_accepted;
	byte unknown01[3];
	long deployed_weapon_index; /* NONE before the callback or after deletion. */
	point3f facing;
	bool has_facing;
	bool has_script_point;
	byte unknown16[2];
	long script_point_reference;
	long excluded_positions[k_deployment_exclusion_count];
	short excluded_count;
	byte unknown2e[k_slot_local_bytes - 0x2e];
};

// The command script supplies its point in this slot before the behavior starts.
struct s_deploy_weapon_slot_state
{
	s_slot_header header;
	s_weapon_deployment_state deployment;
};

CHECK_SIZE(s_deploy_weapon_slot_state, sizeof(s_slot));
CHECK_OFFSET(s_deploy_weapon_slot_state, deployment.was_deployment_accepted, 0xc);
CHECK_OFFSET(s_deploy_weapon_slot_state, deployment.deployed_weapon_index, 0x10);
CHECK_OFFSET(s_deploy_weapon_slot_state, deployment.excluded_positions, 0x28);
CHECK_OFFSET(s_deploy_weapon_slot_state, deployment.excluded_count, 0x38);

/* The wait behavior draws its delay in seconds from this range in the character tag. */
struct s_character_wait_range
{
	real lower;
	real upper;
};

/* Returns the insertion level, or NONE if there is no room. Without a required parent,
   uses level + 1. Otherwise searches up from level and returns the level below the
   first required group or command script, or level 1 if neither appears. */
short __fastcall actor_behavior_get_insert_level(short type, s_behavior_actor_view *owner, short level);

/* Returns true if the behavior starts at level. Pass 0 through 3. Pass null state only
   if the start callback permits it or is absent. The callback runs before anything stops.
   Failure preserves the stack but can change state. Success replaces the stack from level
   down, copying state with any group child cleared. Null state sets only the type,
   running state and start time. */
bool __fastcall actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level);

/* Returns true if it queues a request to try type as a child of group_type.
   The timer starts at duration_ticks. Each time an action accepts a decision, the actor
   subtracts one tick and removes the request if the count is zero or less.
   A request that starts at zero can still take part in the first decision.
   The queue compares and stores queue_priority as a signed short.
   It needs a free entry or a converted priority above the lowest priority in the full queue.
   insertion_mode selects first (0), before (1), in place of (2), after (3) or last (4).
   Modes 1 to 3 require the first matching reference_type. Replacement skips requests
   after that child. A child's priority comes from its callback or defaults to zero.
   A trigger gives its eligible selection high priority. */
bool __fastcall actor_behavior_queue_request(
	long actor_index, short type, short duration_ticks, long queue_priority,
	short group_type, short reference_type, short insertion_mode);

/* Runs the deepest behavior's tick callback if it has one. */
void __fastcall actor_behavior_current_tick(long actor_index);

/* Lets the deepest behavior set the actor's controls if it has a control callback. */
void __fastcall actor_behavior_current_update_controls(long actor_index);

/* Requests weaving, aim along the retreat path and a crouch at rest. Without a destination
   it requests a hold. With a destination it makes no movement request until path updates are
   allowed. A failed path update can release the claim and prompt a new search. */
void __stdcall actor_behavior_retreat_update_controls(long actor_index, s_slot *slot);

/* Requests a hold inside the visit radius. With a body reference, the actor suppresses fire
   throughout the visit and aims at its target until within two units. There it marks arrival,
   requests the arrival line once, aims and looks at the ally and requests a crouch only at rest. */
void __stdcall actor_behavior_visit_ally_body_control(long actor_index, s_slot *slot);

/* Requests aim along the saved seat entry direction if the boarding behavior supplies one. */
void __stdcall actor_behavior_vehicle_board_control(long actor_index, s_slot *slot);

/* Clears the slot's prop reference when the actor loses that reference. Body visits, the close approach
   and other behaviors share this callback because they store the reference index right after the slot header. */
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_ref_index);

#endif

// Behavior types, priorities and the state each behavior keeps after its slot header.

#ifndef ACTOR_BEHAVIOR_H
#define ACTOR_BEHAVIOR_H

#include "slot_handler.h"
#include "layout_checks.h"

enum
{
	_slot_trigger = 0,
	_slot_group = 1,
	_slot_with_callbacks = 2,
	k_initial_decision_stamp = -2
};

enum
{
	k_actor_priority_none = 0,
	k_actor_priority_minimum = 1,
	k_actor_priority_high = 3,
	k_actor_result_continue = -2,
	k_actor_result_abort = -3
};

// The melee request selects the strike animation before airborne overrides.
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
	k_behavior_candidate_limit = 0x200,
	k_behavior_is_joint = 1,
	k_behavior_type_word_shift = 5,
	k_behavior_type_bit_mask = 31
};

enum
{
	k_behavior_look_requested = 2,
	_actor_aim_requested = 2,
	_actor_aim_while_moving = 3,
	_actor_aim_to_fire = 4
};

// The start timer limits a child to the tick when its group began.
enum
{
	k_reconsider_child_flag = 1,
	_group_start_timer = -2
};

// The group start check compares ticks directly and ignores the child's delay in seconds.
#define k_group_start_unused_delay -1.0f

// Handler masks use bits 0 to 9 for alertness, 10 for walking, 11 for driving and 12 for riding.
enum
{
	k_any_alert_on_foot_or_driver_mask = 0xfff,
	k_target_search_states = 0xffc, // Alert states 2 through 9 on foot or driving.
	k_any_alert_driver_mask = 0xbff,
	k_any_alert_on_foot_mask = 0x7ff,
	k_retreat_wait_states = 0x1ffc,
	k_behavior_alert_states = 0x1ff8, // Alert states 3 through 9 in any movement mode.
	k_alert_on_foot_mask = 0x7fe,
	k_grenade_probe_or_vehicle_states = 0x7f0, // Alert states 4 through 9 on foot.
	k_vehicle_seat_capacity = 0x40
};

// Indices in g_actor_behavior_handler_table.
enum
{
	_behavior_top = 0x1,
	_behavior_at_rest = 0x2,
	_behavior_immediate_finish = 0x3,
	_behavior_command_script = 0x4,
	_behavior_hold_position = 0x5,
	_behavior_follow_leader = 0x6,
	_behavior_wait = 0x7,
	_behavior_smash_obstacle = 0x8,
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
	_behavior_keep_distance = 0x15,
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
	_behavior_take_vehicle = 0x50,
	_behavior_vehicle_combat = 0x51,
	_behavior_vehicle_charging = 0x52,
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
	_behavior_group_pause = 0x70,
	_behavior_swarm_root = 0x72,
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

// Members of a joint search compare their targets before sharing sightings.
struct s_target_search_slot
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d;
	short duration_ticks;
	short callout_delay_ticks;
	byte unknown12[2];
	long start_time;
	long prop_ref_index;
	byte unknown1c[sizeof(s_slot) - 0x1c];
};
CHECK_SIZE(s_target_search_slot, sizeof(s_slot));
CHECK_OFFSET(s_target_search_slot, prop_ref_index, 0x18);

enum
{
	k_joint_invitation_priority = 3,
	k_joint_pair_size = 2,
	k_joint_behavior_flag = 1,
	_joint_running = 1
};

/* In behavior 4 the actor runs the script named by its active_command_script_index. */
struct s_command_script_behavior_state
{
	s_slot_header header;
	byte unknown0c[5];
	bool finished;          /* the script ended or lost its thread */
	bool child_active;      /* the script started the behavior one level down */
	byte unknown13[0x40 - 0x13];
};
CHECK_SIZE(s_command_script_behavior_state, 0x40);

// The retreat triggers supply a threat and may override the group's usual line.
enum { _dialogue_retreat_default = 0x3d };

struct s_retreat_group_slot
{
	s_slot_header header;
	bool has_retreat_request;
	byte unknown0d[3];
	long threat_prop_ref_index;
	short callout_type;
	byte unknown16[0x40 - 0x16];
};

CHECK_SIZE(s_retreat_group_slot, sizeof(s_slot));
CHECK_OFFSET(s_retreat_group_slot, threat_prop_ref_index, 0x10);
CHECK_OFFSET(s_retreat_group_slot, callout_type, 0x14);

// Entry can inherit a minimum duration and a threat from the behavior that requested retreat.
struct s_actor_retreat_route
{
	short forced_retreat_ticks;
	union { byte search_flag_byte; bool search_flag; };
	bool needs_new_position;
	s_reference destination_reference;
	bool can_reuse_position;
	bool has_given_up;
	bool has_reached_safety;
	byte unknown0b;
	long elapsed_ticks;
	long threat_actor_index;
	bool is_initialized;
	byte unknown15;
	short dialogue_delay_ticks;
	byte unknown18[0x34 - 0x18];
};
CHECK_SIZE(s_actor_retreat_route, 0x34);

struct s_retreat_slot_state
{
	s_slot_header header;
	s_actor_retreat_route route;
};
CHECK_SIZE(s_retreat_slot_state, 0x40);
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

/* Body visits and the two postcombat groups use the same slot. A visit counts wait_ticks
   down after arrival. The first group counts up to its callout instead. */
struct s_visit_ally_body_slot_state
{
	s_slot_header header;
	long prop_ref_index;
	short wait_ticks;
	short timeout_ticks;
	short unknown14;
	bool vocalized;
	bool has_move_goal;
	bool arrived;
	bool can_regroup;
	byte unknown1a[2];
	s_path_node_position destination;
	long sector_index;
	real radius;            /* movement stops inside it */
	byte unknown34[0x40 - 0x34];
};
CHECK_SIZE(s_visit_ally_body_slot_state, 0x40);
CHECK_OFFSET(s_visit_ally_body_slot_state, has_move_goal, 0x17);
CHECK_OFFSET(s_visit_ally_body_slot_state, sector_index, 0x2c);
CHECK_OFFSET(s_visit_ally_body_slot_state, destination, 0x1c);
CHECK_OFFSET(s_visit_ally_body_slot_state, radius, 0x30);

/* behavior type 0x6c moves the actor from point to point; type 7 waits a random time. Both keep one counter:
   the index of the next point, or the ticks left. */
struct s_counter_behavior_state
{
	s_slot_header header;
	short counter;
	byte unknown0e[0x40 - 0xe];
};
CHECK_SIZE(s_counter_behavior_state, 0x40);

/* Behavior 0x50 directs the actor while boarding a vehicle. */
struct s_vehicle_board_slot_state
{
	s_slot_header header;
	long prop_ref_index;
	long vehicle_index;
	short target_seat_index;
	short boarding_seat_index;
	bool entry_complete;
	bool requested_target_seat;
	bool can_approach_vertically;
	bool has_aim_direction;
	point3f aim_direction;
	byte unknown28[0x40 - 0x28];
};
CHECK_SIZE(s_vehicle_board_slot_state, 0x40);
CHECK_OFFSET(s_vehicle_board_slot_state, target_seat_index, 0x14);
CHECK_OFFSET(s_vehicle_board_slot_state, entry_complete, 0x18);
CHECK_OFFSET(s_vehicle_board_slot_state, aim_direction, 0x1c);

/* behavior type 0x15: the actor keeps its distance from its target */
struct s_keep_distance_slot_state
{
	s_slot_header header;
	long prop_ref_index;        /* the actor's target when the behavior took it */
	bool repositioned;      /* it searched for a new position */
	bool settled;           /* Stays set once a search is followed by a target distance below 1.25. */
	byte unknown12[0x40 - 0x12];
};
CHECK_SIZE(s_keep_distance_slot_state, 0x40);

/* The weapon deployed by behavior 0x82. */
struct s_deploy_weapon_slot_state
{
	s_slot_header header;
	byte unknown0c[4];
	long deployed_weapon_index;
};

/* the range of seconds a character waits, which actor_get_character_wait_range returns */
struct s_character_wait_range
{
	real lower;
	real upper;
};

short __fastcall actor_behavior_get_insert_level(short type, s_slot_owner_entry *owner, short level);

/* Tries the new behavior's start callback before stopping anything on the stack. */
bool __fastcall actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level);

/* Offers an extra child to a behavior group for a limited time. */
bool __fastcall actor_behavior_queue_request(
	long actor_index, short type, short duration_ticks, long priority, short group_type, short reference_type, short insertion_mode);

/* Runs the callback that the current behavior has for every tick, if any. */
void __fastcall actor_behavior_current_tick(long actor_index);

/* Runs the callback with which the current behavior sets the actor's controls, if any. */
void __fastcall actor_behavior_current_update_controls(long actor_index);

void __stdcall actor_behavior_retreat_update_controls(long actor_index, s_slot *slot);
void __stdcall actor_behavior_visit_ally_body_control(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_board_control(long actor_index, s_slot *slot);

/* Forgets the slot's prop when that prop goes away. Shared by the behaviors that keep a prop index right
   after the slot header, including body visits and close approach. */
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_ref_index);

#endif

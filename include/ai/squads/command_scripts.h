/* Each actor has a queue of command scripts. The script thread issues one order at a time,
   while settings for movement, gaze and weapons stay in effect across orders.
   Start with s_command_script for the order and its settings. Follow command_script_update_queue,
   command_script_step_behavior and command_script_apply_controls to see how the actor carries them out.
   actor_behavior_tick_requests also maintains the actor's separate requests for behaviors. */

#ifndef COMMAND_SCRIPTS_H
#define COMMAND_SCRIPTS_H

#include "base_definitions.h"
#include "globals.h"
#include "path_point_positions.h"

#define k_command_script_index_mask 0xffff

/* The script writes one order at a time. A point reference packs the point set in
   the high word and the point in the low word. The order determines how to read
   selector, primary_argument and secondary_argument. */
enum
{
	_script_order_wait = 0,                    /* primary_argument holds the wait in ticks */
	_script_order_move_to = 1,                 /* primary_argument is pass-through speed, zero to request a stop.
	                                             Reused goals can retain the old setting. Swarms ignore it. */
	_script_order_move_to_and_pass = 2,        /* pass the destination toward second_reference */
	_script_order_move_to_and_face = 3,        /* face second_reference on arrival. May inherit pass-through speed. */
	_script_order_move_by_heading = 4,         /* distance, then heading in degrees. selector gives the facing,
	                                             a _facing_axis_ value of unit_facing_axes.h. */
	_script_order_throw_grenade = 5,           /* throw at point reference */
	_script_order_enter_vehicle = 6,           /* enter vehicle reference */
	_script_order_jump_by_angle = 7,           /* angle in degrees, then speed */
	_script_order_jump_by_velocity = 8,        /* forward speed, then upward speed */
	_script_order_play_recording = 9,          /* look up the recording by reference */
	_script_order_play_animation = 10,         /* selector requests a single animation, such as a flinch or dive.
	                                             Selectors 9 and 10 only wait until the current animation can be interrupted. */
	_script_order_wait_for_dialogue = 11,      /* Never starts, so the script goes on to its next order.
	                                             The test of dialogue priority on update is never reached. */
	_script_order_wait_for_condition = 12,     /* selector chooses an alertness test or a signal.
	                                             No script command issues this order. */
	_script_order_kill = 13,                   /* selector controls whether the kill is silent */
	_script_order_run_behavior = 14,           /* selector names the behavior */
	/* All three flight orders use primary_argument as the arrival radius.
	   Zero selects the actor's usual arrival radius. */
	_script_order_fly_to_point = 15,           /* fly to the destination */
	_script_order_fly_through = 16,            /* pass within the arrival radius of the point */
	_script_order_fly_to_point_and_face = 17,  /* face second_reference on arrival */
	_script_order_formation = 18,              /* selector gives the shape, a line (0) or a wedge (5).
	                                             Values 1 through 4 are accepted but leave positions unset.
	                                             primary_argument holds the bits of the AI index to invite,
	                                             or NONE for the squad. The actors face from reference
	                                             toward second_reference. They gather at the point whose
	                                             coordinates are the vector between the two, not at reference
	                                             itself. Once all are in place, the leader heads for
	                                             second_reference. */
	_script_order_start_move = 19,             /* The script continues while the actor moves. */
	_script_order_follow = 20,                 /* The actor follows an object or the nearest player in range.
	                                             A follow resumes the thread on acquisition. An approach sets
	                                             waits_for_arrival and waits for arrival or loss of the target. */
	_script_order_deploy_weapon = 21,          /* deploy at point reference */
	_script_order_select_joint_role = 0x16,    /* resume immediately if the same actor still leads */
	_script_order_end = 0x17                   /* finish the script */
};

/* Transfer modes accepted by command_script_transfer. */
enum
{
	_script_transfer_overwrite = 0,
	_script_transfer_push = 1,
	_script_transfer_enqueue = 2
};

/* Outcomes returned by command_script_step_behavior. */
enum
{
	_script_step_continue = 0,
	_script_step_finished = 1,
	_script_step_no_thread = 2
};

/* Look and aim target kinds on a command script. */
enum
{
	_script_target_object = 1,
	_script_target_point = 2
};

/* One entry in g_command_scripts. Script commands write the order from type through second_reference.
   The queue reads retries_failed_paths as a byte and the order as a unit through
   s_command_script_runtime_view in command_scripts.cpp. */
struct s_command_script
{
	short salt;
	byte unknown02[2];

	short type;
	short selector;
	real primary_argument; /* Formation stores the bits of the invited AI index here. */
	real secondary_argument;
	byte unknown10[0x28 - 0x10];
	long reference;
	long second_reference;

	short state; /* _script_state_ (command_scripts.cpp): running an order, thread ready, finished, suspended or no thread */
	byte unknown32[2];
	long script_index;
	long thread_index; /* NONE after a failed start or transfer to another script */
	long next_index; /* NONE at the end of the queue */
	long joint_index; /* NONE for an independent script */
	bool is_joint_follower;

	/* Look controls the gaze. Aim controls the weapon. Each index names an object or a script point. */
	bool is_firing;
	bool has_look_target;
	byte unknown47;
	short look_target_type;
	byte unknown4a[2];
	long look_target_index;
	bool should_face_target;
	bool lowers_weapon;
	bool has_aim_target;
	byte unknown53;
	short aim_target_type;
	byte unknown56[2];
	long aim_target_index;

	bool should_crouch;
	byte unknown5d[3];
	real crouch_speed; /* 1 / last requested duration above 0.0001, zero for no override */
	bool has_speed_override;
	byte unknown65[3];
	real speed_override;
	bool has_flight_turn_override;
	byte unknown6d[3];
	real flight_turn_scale;
	bool should_boost;
	bool ignores_obstacles;
	bool retries_failed_paths;
	bool has_move_goal;
	bool continues_moving;

	bool ends_on_alert;
	bool ends_on_damage;
	byte unknown7b;
	short alert_limit; /* reaching or exceeding this state ends the script. 10 or more disables the test. */
	bool is_pending_removal;
	bool allows_targeting;
	bool allows_looking;
	bool allows_movement;
	bool allows_vocalizations; /* This actor can be chosen to speak. The first script in its queue decides. */
	bool suppresses_vocalizations; /* Applying this script's controls raises the shared silence timer
	                                  to at least two seconds. */
	short alertness_override; /* desired alert state plus one, zero leaves it to the actor */
	bool has_style_override;
	byte unknown87;
	long style_tag_index;

	bool has_pending_animation;
	byte unknown8d[3];
	long animation_name;
	long animation_mode_name; /* NONE for no override */
	byte unknown98;
	bool is_throw_prepared;
	short grenade_throw_selector;
	s_path_node_position grenade_target;

	bool is_follow_pending;
	byte unknownad[3];
	long follow_target_index; /* NONE while searching for a player or when not following */
	real stop_distance_squared;
	real acquisition_radius_squared;
	real follow_radius_squared;
	s_path_node_position follow_origin; /* starting point, replaced on first arrival */
	bool waits_for_arrival;
	bool has_reached_target;
	byte unknownd2[2];
};

CHECK_SIZE(s_command_script, 0xd4);
CHECK_OFFSET(s_command_script, type, 0x4);
CHECK_OFFSET(s_command_script, selector, 0x6);
CHECK_OFFSET(s_command_script, primary_argument, 0x8);
CHECK_OFFSET(s_command_script, secondary_argument, 0xc);
CHECK_OFFSET(s_command_script, reference, 0x28);
CHECK_OFFSET(s_command_script, second_reference, 0x2c);
CHECK_OFFSET(s_command_script, state, 0x30);
CHECK_OFFSET(s_command_script, thread_index, 0x38);
CHECK_OFFSET(s_command_script, is_joint_follower, 0x44);
CHECK_OFFSET(s_command_script, has_move_goal, 0x77);
CHECK_OFFSET(s_command_script, is_pending_removal, 0x7e);
CHECK_OFFSET(s_command_script, alertness_override, 0x84);
CHECK_OFFSET(s_command_script, style_tag_index, 0x88);
CHECK_OFFSET(s_command_script, has_pending_animation, 0x8c);
CHECK_OFFSET(s_command_script, animation_name, 0x90);
CHECK_OFFSET(s_command_script, is_throw_prepared, 0x99);
CHECK_OFFSET(s_command_script, grenade_target, 0x9c);
CHECK_OFFSET(s_command_script, follow_origin, 0xc0);
CHECK_OFFSET(s_command_script, has_reached_target, 0xd1);

/* This is the script's index while the scheduler checks or runs its thread, then NONE. */
extern long g_command_script_current_index;

/* The script thread runs with these AI indices for its actor and squad. */
extern long g_ai_script_context_actor;
extern long g_ai_script_context_squad;

/* Returns the script in the slot given by the low 16 bits. Supply a live index.
   The lookup ignores the salt and makes no checks. */
inline s_command_script *command_script_get(long cs_index)
{
	return &((s_command_script *)g_command_scripts->data)[cs_index & k_command_script_index_mask];
}

/* Allocates both pools, with room for 40 command scripts and 10 joint scripts. */
void __fastcall command_script_pools_initialize(void);

/* The three queue operations create a queued instance of the script definition named by script_index.
   They return the instance's index in g_command_scripts or NONE if the script pool is full.
   Passing NONE for thread_index requests a new thread. If it cannot start, the script is still
   queued with thread_index set to NONE. */

/* Replaces the actor's queue with a new script. The actor loses its old queue even if allocation fails.
   If one of the actor's own scripts requests the replacement, this call only marks the old scripts.
   command_script_update_queue removes them. */
long __fastcall command_script_replace_queue(long actor_index, short script_index, long thread_index);

/* Puts a new script first and suspends the previous script's running order for retry.
   Failure leaves the queue unchanged. */
long __fastcall command_script_push(long actor_index, short script_index, long thread_index);

/* Adds a script to the end of the queue and makes it current if the queue was empty. */
long __fastcall command_script_enqueue(long actor_index, short script_index, long thread_index);

/* Starts a shared script and returns true if it creates the joint record and thread.
   Up to ten actors share the thread. The first successful push chooses the leader.
   Failed pushes replace the corresponding actor indices with NONE.
   The call succeeds even if every individual push fails. */
bool __fastcall joint_command_script_start(
	short scene_index, short script_index, long *actor_indices, short count);

/* Transfers the script to another actor. Returns true on allocation and orders the old script to end.
   Takes the old thread or requests one if absent. A failed thread start still counts as success.
   Replaces the first matching joint participant and copies the follower flag, leaving joint_index at NONE.
   Returns false for an unknown mode or failed allocation. */
bool __fastcall command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index);

/* Selects the participant to run the shared thread and returns true if the joint script survives.
   If the participant's cs_index is NONE, the joint script ends and the result is false.
   A failed push leaves cs_index at zero, which passes this test.
   participant_index must be nonnegative. An index at or above the participant count changes
   nothing and returns true. */
bool __fastcall joint_command_script_set_leader(short participant_index, long joint_index);

/* Removes every command script queued for the actor. */
void __fastcall command_script_clear_queue(long actor_index);

/* Drops finished or threadless scripts from the front of the queue.
   Runs a ready thread until it starts an order, waits or ends.
   Activates running or suspended orders for the behavior to advance or retry. */
void __fastcall command_script_update_queue(long actor_index);

/* Carries out orders until one needs more time, the script ends or it has no thread.
   Returns the _script_step outcome. A waiting thread selects the at-rest behavior.
   An order that starts a behavior writes its type to behavior_type_out and any parameters
   to the slot whose address is behavior_parameters. The order stays active while that behavior runs.
   An order that continues without selecting a behavior leaves both outputs alone, so the caller
   sets a type beforehand. */
short __fastcall command_script_step_behavior(
	long actor_index, long behavior_parameters, long cs_index, short *behavior_type_out);

/* Suspends the script and stops its order for retry when the script resumes. */
void __fastcall command_script_suspend(long cs_index, long actor_index);

/* Cancels a pending or active follow order and clears its target.
   Cancellation disables all scripted look and aim targets but keeps their indices.
   With no pending or active follow, nothing changes. */
void __fastcall command_script_clear_follow_target(long cs_index);

/* Clears the deleted object's index from active look and aim targets and follow targets
   in every queued script. Losing the follow target disables other scripted look and aim
   targets but keeps their indices. */
void __fastcall command_script_forget_object(long actor_index, long object_index);

/* Returns true and writes the crouch speed if the actor is outside a swarm and its first script
   supplies a positive speed while running an order or ready to run its thread.
   Otherwise returns false and leaves crouch_speed_out untouched. */
bool __fastcall command_script_get_crouch_speed(long actor_index, real *crouch_speed_out);

/* Returns true if the scenario contains both the referenced point set and the point within it. */
bool __fastcall command_script_point_is_valid(long reference);

/* Applies the first script's settings only while running an order or ready to run the thread.
   Firing takes priority over lowering the weapon. */
void __fastcall command_script_apply_controls(long actor_index);

/* Clears the pending impulse reaction and counts down active requests in the three request slots
   after a successful behavior decision. Expiry clears the request but leaves its insertion mode and tick count. */
void __fastcall actor_behavior_tick_requests(long actor_index);

#endif

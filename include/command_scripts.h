/* A command script gives one actor its orders. Script commands fill this record
   and command_scripts.cpp runs the orders. */

#ifndef COMMAND_SCRIPTS_H
#define COMMAND_SCRIPTS_H

#include "base_definitions.h"
#include "globals.h"

/* The script writes one order at a time. A point reference packs the point set in
   the high word and the point in the low word. The order determines how to read
   selector, primary_argument and secondary_argument. */
enum
{
	_script_order_wait = 0,                    /* primary_argument holds the wait in ticks */
	_script_order_move_to = 1,                 /* primary_argument gives the pass-through speed, zero to stop */
	_script_order_move_to_and_pass = 2,        /* pass the destination toward second_reference */
	_script_order_move_to_and_face = 3,        /* face second_reference on arrival */
	_script_order_move_by_heading = 4,         /* distance first, heading in degrees second, facing axis in selector */
	_script_order_throw_grenade = 5,           /* throw at point reference */
	_script_order_enter_vehicle = 6,           /* enter vehicle reference */
	_script_order_jump_by_angle = 7,           /* angle in degrees, then speed */
	_script_order_jump_by_velocity = 8,        /* forward speed, then upward speed */
	_script_order_play_recording = 9,          /* look up the recording by reference */
	_script_order_play_animation = 10,         /* selector chooses an impulse animation */
	_script_order_wait_for_dialogue = 11,      /* the update checks dialogue priority, but this order fails to start */
	_script_order_wait_for_condition = 12,     /* selector chooses an alertness test or a signal */
	_script_order_kill = 13,                   /* selector controls whether the kill is silent */
	_script_order_run_behavior = 14,           /* selector names the behavior */
	_script_order_fly_to_point = 15,           /* primary_argument gives the arrival radius */
	_script_order_fly_through = 16,            /* pass within primary_argument of the point */
	_script_order_fly_to_point_and_face = 17,  /* face second_reference on arrival */
	_script_order_formation = 18,              /* form up between reference and second_reference */
	_script_order_start_move = 19,             /* continue the script while the actor moves */
	_script_order_follow = 20,                 /* approach an object or the nearest player */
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

/* Facing axes relative to the reference direction (see unit_snap_facing_to_axis). In
   actor_update_biped_movement, 2 faces left to walk right and 3 faces right to walk left. */
enum
{
	_facing_axis_forward = 0,
	_facing_axis_backward = 1,
	_facing_axis_left = 2,
	_facing_axis_right = 3
};

/* The current order runs from type through second_reference (s_cs_order in command_scripts.cpp).
   The remaining fields track the queue, joint script, settings and follow order.
   The look target directs the gaze and the aim target directs the weapon. */
struct s_command_script
{
	byte unknown00[4];
	short type;
	short selector;
	real primary_argument;
	real secondary_argument;
	byte unknown10[0x28 - 0x10];
	long reference;
	long second_reference;
	byte unknown30[4];
	long script_index;
	byte unknown38[4];
	long next_index;
	long joint_index;
	byte unknown44;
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
	real crouch_speed;
	bool has_speed_override;
	byte unknown65[3];
	real speed_override;
	bool has_flight_turn_override;
	byte unknown6d[3];
	real flight_turn_scale;
	bool should_boost;
	bool ignores_obstacles;
	bool retries_failed_paths;
	byte unknown77[2];
	bool ends_on_alert;
	bool ends_on_damage;
	byte unknown7b;
	short alert_limit;
	byte unknown7e;
	bool allows_targeting;
	bool allows_looking;
	bool allows_movement;
	bool allows_vocalizations;
	bool suppresses_vocalizations;
	short alertness_override;
	bool has_style_override;
	byte unknown87;
	long style_tag_index;
	byte unknown8c[0x94 - 0x8c];
	long animation_mode_name;
	byte unknown98[0xac - 0x98];
	bool is_follow_pending;
	byte unknownad[3];
	long follow_target_index;
	real stop_distance_squared;
	real acquisition_radius_squared;
	real follow_radius_squared;
	byte unknownc0[0xd0 - 0xc0];
	bool waits_for_arrival;
	byte unknownd1[3];
};

CHECK_SIZE(s_command_script, 0xd4);
CHECK_OFFSET(s_command_script, type, 0x4);
CHECK_OFFSET(s_command_script, selector, 0x6);
CHECK_OFFSET(s_command_script, primary_argument, 0x8);
CHECK_OFFSET(s_command_script, secondary_argument, 0xc);
CHECK_OFFSET(s_command_script, reference, 0x28);
CHECK_OFFSET(s_command_script, second_reference, 0x2c);
CHECK_OFFSET(s_command_script, alertness_override, 0x84);

/* This is the index of the script whose thread is running, or NONE. */
extern long g_command_script_current_index;

inline s_command_script *command_script_get(long index)
{
	return &((s_command_script *)g_command_scripts->data)[index & 0xffff];
}

/* Allocate room for 40 command scripts and 10 joint scripts. */
void __fastcall command_script_pools_initialize(void);

/* Replaces the actor's queue by a new script. If one of the actor's own scripts asks for it, the old ones
   are only marked, and command_script_update_queue removes them. */
long __fastcall command_script_replace_queue(long actor_index, short script_index, long thread_index);

/* Puts a new script first in the queue. An order that was being carried out starts again after it. */
long __fastcall command_script_push(long actor_index, short script_index, long thread_index);

/* Adds a script to the end of the queue and makes it current if the queue was empty. */
long __fastcall command_script_enqueue(long actor_index, short script_index, long thread_index);

/* Pushes a shared script onto up to ten actors' queues. */
bool __fastcall joint_command_script_start(
	short scene_index, short script_index, long *actor_indices, short count);

/* Transfer the script to another actor, replacing the queue or adding to either end. */
bool __fastcall command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index);

/* Lets another participant run the shared thread. If its script is gone, the joint script ends and the
   result is false. A participant_index that is too high changes nothing. */
bool __fastcall joint_command_script_set_leader(short participant_index, long joint_index);

/* Removes every command script queued for the actor. */
void __fastcall command_script_clear_queue(long actor_index);

/* Removes finished scripts and runs the first queued script until it starts an order or waits. */
void __fastcall command_script_update_queue(long actor_index);

/* Updates orders until the actor must wait, the script ends or there is no thread. */
short __fastcall command_script_step_behavior(long actor_index, long behavior_parameters, long cs_index, short *behavior_type_out);

/* Stops the current order, which starts again when the script goes on. */
void __fastcall command_script_suspend(long index, long actor_index);

/* Cancels a pending or active follow order and clears its object, look and aim settings. */
void __fastcall command_script_clear_follow_target(long cs_index);

/* Removes references to the deleted object from every queued script. Losing a follow target also disables
   looking and aiming even if those targets refer to something else. */
void __fastcall command_script_forget_object(long actor_index, long object_index);

/* Reads a positive crouch speed from the first script in state 0 or 1 for a non-swarm actor. Otherwise
   returns false and leaves value unchanged. */
bool __fastcall command_script_get_crouch_speed(long actor_index, real *value);

/* Checks that both the point set and the point within it exist in the scenario. */
bool __fastcall command_script_point_is_valid(long reference);

/* Applies the settings of the actor's script each tick: aiming, looking, firing, movement, following and
   crouching. */
void __fastcall command_script_apply_controls(long actor_index);

/* Counts down the three behavior request timers and clears each request that expires. */
void __fastcall actor_behavior_tick_requests(long actor_index);

extern long g_ai_script_context_actor;
extern long g_ai_script_context_squad;

#endif

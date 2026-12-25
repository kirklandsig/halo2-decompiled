/* The record of a command script, the script that gives one actor its orders, as the script commands write
   it, and the index of the script that is being run. command_scripts.cpp runs the scripts. */

#ifndef COMMAND_SCRIPTS_H
#define COMMAND_SCRIPTS_H

#include "base_definitions.h"
#include "globals.h"

/* Each record in g_command_scripts holds the current order from type through second_reference.
   See s_cs_order in command_scripts.cpp for the order types. The remaining fields track the queue,
   joint script, settings and follow order. Target type 1 denotes an object and type 2 a script point.
   The look target directs the gaze and the aim target directs the weapon. */
struct s_command_script
{
	byte unknown00[4];
	short type;
	short value_short;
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
CHECK_OFFSET(s_command_script, alertness_override, 0x84);

/* This is the index of the script whose thread is running, or NONE. */
extern long g_command_script_current_index;

inline s_command_script *command_script_get(long index)
{
	return &((s_command_script *)g_command_scripts->data)[index & 0xffff];
}

/* Creates the pools: 40 command scripts and 10 joint ones. */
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

/* Moves the script to another actor, where it replaces the queue (mode 0) or goes to its front (1) or its
   end (2). */
bool __fastcall command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index);

/* Lets another participant run the shared thread. If its script is gone, the joint script ends and the
   result is false. A participant_index that is too high changes nothing. */
bool __fastcall joint_command_script_set_leader(short participant_index, long joint_index);

/* Removes every command script queued for the actor. */
void __fastcall command_script_clear_queue(long actor_index);

/* Removes finished scripts and runs the first queued script until it starts an order or waits. */
void __fastcall command_script_update_queue(long actor_index);

/* Updates orders until one needs more time (return 0), the script ends (1) or it has no thread (2). */
short __fastcall command_script_step_behavior(long actor_index, long unknown, long cs_index, short *result);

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

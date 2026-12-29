// @flags /O2 /arch:SSE /Gr
/* Command scripts give actors their orders. An actor controls one unit or a swarm of creatures.
   Each actor runs the first script in its queue (g_command_scripts). A joint script
   (g_joint_command_scripts) shares one thread among several actors. Each creature in a swarm
   tracks its own progress. The thread issues one order at a time. Settings such as aim and
   crouch persist across orders. In names, cs stands for command script.
   Start at command_script_update_queue, then command_script_step_behavior and command_script_apply_controls.
   Separately, actor_behavior_tick_requests expires the actor's requests for behaviors. */

#include "angles.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "actor_movement.h"
#include "actor_vehicle_slots.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "swarm.h"
#include <string.h>
#include <stddef.h>
#include "vector2f_products.h"
#include "player_queries.h"

#include "x87_round.h"
#include "path_node_bindings.h"
#include "record_pool.h"
#include "ai.h"
#include "hs_scheduler.h"
#include "ai_script_commands.h"
#include "vector_magnitudes.h"
#include "command_scripts.h"
#include "actor_movement_goals.h"
#include "hs_script_execution.h"
#include "actor_threat_assessment.h"
#include "hs_game_evaluators.h"
#include "unit_animation_control.h"
#include "ai_path_locations.h"
#include "creature_object_type.h"
#include "view_projection_and_weather.h"
#include "actor_unit_availability.h"
#include "actor_path_maneuvers.h"
#include "unit_facing_axes.h"
#include "actor_path_planning.h"
#include "unit_grenade_state.h"
#include "unit_request_ticks.h"
#include "scenario_unit_playback.h"
#include "actor_grenade_preparation.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior_formation.h"
#include "object_queries.h"
#include "actor_path_movement.h"
#include "actor_state_and_controls.h"
#include "actor_behavior.h"
#include "simulation_entity_create.h"
#include "recorded_animation_lookup.h"
#include "character_tag_accessors.h"
#include "unit_object_type.h"
#include "unit_recording_playback.h"
#include "unit_dialogue_state.h"
#include "port_differences.h"
#include "script_order_checks.h"

enum
{
	k_maximum_command_scripts = 0x28,
	k_maximum_joint_command_scripts = 10,
	k_maximum_joint_cs_participants = 10,
	k_cs_alert_limit_disabled = 10,
	k_recording_name_stride = 0x28,
	k_cs_default_grenade_throw_selector = 0,
	k_cs_grenade_throw_selector_count = 3,
	k_dialogue_adopted_priority = 14,
	k_follow_request_ticks = 1,
	k_follow_request_priority = 3
};

/* Lifecycle states of a command script in g_command_scripts. */
enum
{
	_script_state_running_order = 0,
	_script_state_thread_ready = 1,
	_script_state_finished = 2,
	_script_state_suspended = 3,
	_script_state_no_thread = 4
};

/* command_script_run_thread adds one outcome to e_hs_command_result. */
enum
{
	_script_thread_no_thread = 3
};

/* Index in the actor's firing_override_flags for a shot at the script's target. */
enum
{
	_actor_firing_override_forced = 2
};

/* Selectors for wait-condition and kill orders. */
enum
{
	_script_wait_alert = 0,
	_script_wait_combat = 1,
	_script_wait_flag = 2,
	_script_kill_silent = 1
};

/* Values of selector for a play-animation order. The last two waits have the same effect. */
enum
{
	_script_animation_flinch = 0,
	_script_animation_surprise_front = 1,
	_script_animation_surprise_rear = 2,
	_script_animation_evade_left = 3,
	_script_animation_evade_right = 4,
	_script_animation_dive_forward = 5,
	_script_animation_dive_back = 6,
	_script_animation_dive_left = 7,
	_script_animation_dive_right = 8,
	_script_animation_wait_9 = 9,
	_script_animation_wait_10 = 10
};

/* s_cs_state::wait_flags, for an order that waits for a signal (_script_wait_flag). The order marks its wait
   pending until it sees a signal, which clears both bits and ends the wait. Nothing in the source sends one:
   no script command issues _script_order_wait_for_condition, and nothing sets k_script_wait_signaled. */
enum
{
	k_script_wait_signaled = 8,
	k_script_wait_pending = 0x10,
	k_script_wait_mask = k_script_wait_signaled | k_script_wait_pending
};

#define k_follow_arrival_radius_fraction 0.75f
#define k_vocalization_silence_seconds 2.f
#define k_jump_running_forward_speed 2.f
#define k_jump_run_up_seconds 0.33f
#define k_jump_timeout_seconds 2.f
#define k_grenade_throw_timeout_seconds 2.f
#define k_swarm_order_completion_fraction 0.8f
#define k_swarm_arrival_distance_squared 1.f
#define k_goal_facing_alignment_cosine 0.984f
#define k_vehicle_enter_script_radius 1000.f
#define k_jump_preparation_slope_ratio 0.7f
#define k_jump_post_launch_run_seconds 0.5f

/* The current order. Each thread run resets the type and both references to NONE.
   Most references pack the point set in the high word and the point in the low word. */
struct s_cs_order
{
	short type;
	short selector;
	real primary_argument;
	real secondary_argument;
	byte unknown0c[0x24 - 0xc];
	long reference;
	long second_reference;
};

/* The same record as s_command_script in command_scripts.h. This view names the order as one s_cs_order
   and reads retries_failed_paths as a byte.
   Reaching or exceeding the first script's enabled alert_limit ends it. */
struct s_command_script_runtime_view
{
	short salt;
	byte unknown02[2];
	union
	{
		struct
		{
			short type;
			short selector;
			real primary_argument;
			real secondary_argument;
			byte unknown10[0x28 - 0x10];
			long reference;
			long second_reference;
		};
		s_cs_order command;
	};
	short state;
	byte unknown32[2];
	long script_index;
	long thread_index;
	long next_index;
	long joint_index;
	bool is_joint_follower;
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
	byte retries_failed_paths;
	bool has_move_goal;
	bool continues_moving;
	bool ends_on_alert;
	bool ends_on_damage;
	byte unknown7b;
	short alert_limit;
	bool is_pending_removal;
	bool allows_targeting;
	bool allows_looking;
	bool allows_movement;
	bool allows_vocalizations;
	bool suppresses_vocalizations;
	short alertness_override;
	bool has_style_override;
	byte unknown87;
	long style_tag_index;
	bool has_pending_animation;
	byte unknown8d[3];
	long animation_name;
	long animation_mode_name;
	byte unknown98;
	bool is_throw_prepared;
	short grenade_throw_selector;
	s_path_node_position grenade_target;
	/* Acquire from the actor's current position. Inside the stop radius, clear the path.
	   New goals use the acquisition radius around the start until first arrival, then the
	   follow radius around that arrival's path location. All three radii are squared. */
	bool is_follow_pending;
	byte unknownad[3];
	long follow_target_index;
	real stop_distance_squared;
	real acquisition_radius_squared;
	real follow_radius_squared;
	s_path_node_position follow_origin;
	bool waits_for_arrival;
	bool has_reached_target;
	byte unknownd2[2];
};

CHECK_SIZE(s_command_script_runtime_view, sizeof(s_command_script));
CHECK_OFFSET(s_command_script_runtime_view, style_tag_index, 0x88);

/* One actor of a joint script, with the copy of the script in that actor's queue. */
struct s_joint_cs_participant
{
	long actor_index;
	long cs_index;
	short participant_index;
	byte unknowna[2];
};

/* The leader field indexes the participant whose script runs the shared thread. The others wait.
   If every push fails, leader stays zero. scene_index names a scenario scene or is NONE. */
struct s_joint_cs_datum
{
	short salt;
	byte unknown02[2];
	long script_index;
	short scene_index;
	short participant_count;
	long thread_index;
	s_joint_cs_participant participants[k_maximum_joint_cs_participants];
	short leader;
	bool unused_startup_flag; /* Cleared at startup and never read. */
	byte unknown8b;
};

/* A step of an order for one participant (the actor's unit or one creature of its swarm), called by
   command_script_visit_participants.
   Returns _script_order_ongoing while running, _script_order_done when finished and _script_order_failed on error. */
typedef short (__stdcall *cs_iterate_proc)(long actor_index, long object_index, s_cs_state *state, long cs_index);

/* The AI index of the actor whose script is running, or NONE. */
long g_ai_script_context_actor;

long command_script_allocate(long script_index, long thread_index);
long joint_command_script_allocate(long script_index);

short command_script_visit_participants(long actor_index, cs_iterate_proc proc, long cs_index);
short __stdcall command_script_reset_participant(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_start_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_update_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_stop_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
void command_script_unlink(long actor_index, long cs_index);
void joint_command_script_remove_actor(long joint_index, long actor_index);
void joint_command_script_destroy(long joint_index);

/* Returns the command script, joint script or actor at a live pool index.
   The low word selects the slot. The high word distinguishes successive occupants
   of that slot (the salt). The script code skips the salt check. */
inline s_command_script_runtime_view *cs_get(long cs_index)
{
	return (s_command_script_runtime_view *)(g_command_scripts->data +
		(cs_index & k_command_script_index_mask) * sizeof(s_command_script_runtime_view));
}

inline s_joint_cs_datum *joint_cs_get(long joint_index)
{
	return (s_joint_cs_datum *)(g_joint_command_scripts->data +
		(joint_index & k_record_pool_index_mask) * sizeof(s_joint_cs_datum));
}

inline s_actor_view *actor_cs_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

// Creates the pools for command scripts and joint command scripts.
// Both pass zero alignment bits, so the allocator reserves no extra space for alignment.
// @retail 0x257d00
void command_script_pools_initialize(void)
{
	g_command_scripts = data_new_inlined("command scripts", k_maximum_command_scripts,
		sizeof(s_command_script_runtime_view), 0, g_game_state_allocator);
	g_joint_command_scripts = data_new_inlined("joint command scripts", k_maximum_joint_command_scripts,
		sizeof(s_joint_cs_datum), 0, g_game_state_allocator);
}

// Allocates a script with default settings and the thread given, or requests a new thread if that is NONE.
// Returns the pool index or NONE if the pool is full. The script survives a failed thread allocation.
// @retail 0x257d80
long command_script_allocate(long script_index, long thread_index)
{
	long cs_index = record_pool_allocate(g_command_scripts);

	if (cs_index != NONE)
	{
		s_command_script_runtime_view *cs = cs_get(cs_index);

		// Joint scripts supply the same thread to every participant.
		cs->script_index = script_index;
		if (thread_index != NONE)
		{
			cs->thread_index = thread_index;
		}
		else
		{
			cs->thread_index = hs_thread_start_command_script(script_index);
		}

		cs->is_firing = false;
		cs->has_look_target = false;
		cs->lowers_weapon = false;
		cs->has_aim_target = false;
		cs->should_crouch = false;
		cs->has_speed_override = false;
		cs->has_flight_turn_override = false;
		cs->should_boost = false;
		cs->ignores_obstacles = false;
		cs->is_pending_removal = false;
		cs->ends_on_alert = false;
		cs->ends_on_damage = false;
		// These defaults clear combat focus but still allow scripted moves.
		cs->allows_targeting = false;
		cs->allows_looking = false;
		cs->allows_movement = false;
		cs->allows_vocalizations = false;
		cs->suppresses_vocalizations = false;
		// Zero leaves alertness to the actor. Overrides store the state plus one.
		cs->alertness_override = 0;
		cs->has_style_override = false;
		cs->has_pending_animation = false;
		cs->is_throw_prepared = false;
		cs->has_move_goal = false;
		cs->continues_moving = false;
		cs->state = _script_state_thread_ready;
		cs->joint_index = NONE;
		cs->next_index = NONE;
		cs->crouch_speed = 0.f;
		cs->alert_limit = k_cs_alert_limit_disabled;
		cs->animation_name = NONE;
		cs->animation_mode_name = NONE;
		cs->grenade_throw_selector = NONE;
		command_script_clear_follow_target(cs_index);
	}

	return cs_index;
}

// Allocates an empty joint script and releases it if its shared thread cannot start.
// Returns the joint index or NONE if either allocation fails.
// @retail 0x257e70
long joint_command_script_allocate(long script_index)
{
	long joint_index = record_pool_allocate(g_joint_command_scripts);

	if (joint_index != NONE)
	{
		s_joint_cs_datum *joint = joint_cs_get(joint_index);

		joint->participant_count = 0;
		joint->script_index = script_index;
		joint->thread_index = hs_thread_start_command_script(script_index);
		if (joint->thread_index == NONE)
		{
			record_pool_release(g_joint_command_scripts, joint_index);
			joint_index = NONE;
		}
	}

	return joint_index;
}

// Replaces the actor's queue by a new script. If one of the actor's own scripts asks for it, the old ones
// are only marked, and command_script_update_queue removes them. Failure still costs the actor its old queue.
// Returns the new entry's index in g_command_scripts or NONE if allocation fails.
// @retail 0x257ed0
long command_script_replace_queue(long actor_index, short script_index, long thread_index)
{
	s_actor_view *actor = actor_cs_get(actor_index);

	if (g_ai_script_context_actor != NONE && actor_index == ai_index_resolve_actor(g_ai_script_context_actor))
	{
		for (long cs_index = actor->first_command_script_index; cs_index != NONE; )
		{
			s_command_script_runtime_view *cs = cs_get(cs_index);
			cs->is_pending_removal = true;
			cs_index = cs->next_index;
		}
		return command_script_enqueue(actor_index, script_index, thread_index);
	}

	while (actor->first_command_script_index != NONE)
	{
		command_script_unlink(actor_index, actor->first_command_script_index);
	}

	long cs_index = command_script_allocate(script_index, thread_index);

	actor->first_command_script_index = cs_index;
	actor->active_command_script_index = cs_index;
	if (cs_index != NONE)
	{
		command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
	}
	return cs_index;
}

// Puts a new script first in the queue. A suspended order starts again when its script resumes.
// Returns the new entry's index in g_command_scripts or NONE if allocation fails.
// @retail 0x257fa0
long command_script_push(long actor_index, short script_index, long thread_index)
{
	s_actor_view *actor = actor_cs_get(actor_index);
	long cs_index = command_script_allocate(script_index, thread_index);

	if (cs_index != NONE)
	{
		s_command_script_runtime_view *cs = cs_get(cs_index);

		if (actor->first_command_script_index != NONE)
		{
			s_command_script_runtime_view *first = cs_get(actor->first_command_script_index);
			if (first->state == _script_state_running_order)
			{
				first->state = _script_state_suspended;
			}
		}

		cs->next_index = actor->first_command_script_index;
		actor->first_command_script_index = cs_index;
		actor->active_command_script_index = cs_index;
		command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
	}

	return cs_index;
}

// Adds a script to the end of the queue and makes it current if the queue was empty.
// Returns the new entry's index in g_command_scripts or NONE if the pool is full.
// @retail 0x258040
long command_script_enqueue(long actor_index, short script_index, long thread_index)
{
	s_actor_view *actor = actor_cs_get(actor_index);
	long cs_index = command_script_allocate(script_index, thread_index);

	if (cs_index != NONE)
	{
		long *link = &actor->first_command_script_index;

		while (*link != NONE)
		{
			link = &cs_get(*link)->next_index;
		}
		*link = cs_index;

		if (actor->first_command_script_index == cs_index)
		{
			actor->active_command_script_index = cs_index;
		}
	}

	return cs_index;
}

// Starts a shared script and returns true if it creates the joint record and thread.
// It pushes the script onto up to ten actors' queues. The first successful push chooses the leader.
// Failed pushes set the corresponding actor_indices entries to NONE. Even if all pushes fail,
// leader stays zero and the call succeeds.
// @retail 0x2580c0
bool joint_command_script_start(short scene_index, short script_index, long *actor_indices, short count)
{
	bool result;
	s_joint_cs_datum *joint;
	bool needs_leader;
	s_ai_scene *scene;
	long joint_index = joint_command_script_allocate(script_index);

	if (joint_index != NONE)
	{
		joint = joint_cs_get(joint_index);
		needs_leader = true;
		scene = NULL;

		// A scene can forbid speech. Its scripts then set suppresses_vocalizations, which extends a silence timer
		// shared by all actors, whatever allows_vocalizations says.
		if (scene_index != NONE)
		{
			scene = &g_scenario->ai_scenes[scene_index];
		}

		joint->participant_count = count > k_maximum_joint_cs_participants ? (short)k_maximum_joint_cs_participants : count;
		joint->scene_index = scene_index;
		joint->unused_startup_flag = false;
		// In a scene, i is also the actor's role (joint_command_script_select_role), so a failed push does not move
		// the later actors up. It leaves the actor and script of its own entry at zero.
		for (short i = 0; i < joint->participant_count; i++)
		{
			long cs_index = command_script_push(actor_indices[i], script_index, joint->thread_index);

			if (cs_index != NONE)
			{
				s_command_script_runtime_view *cs = cs_get(cs_index);

				cs->joint_index = joint_index;
				if (scene)
				{
					cs->suppresses_vocalizations = !(scene->flags & k_scene_allows_vocalizations_flag);
				}
				// Only the leader runs the shared thread.
				if (needs_leader)
				{
					needs_leader = false;
					joint->leader = i;
				}
				else
				{
					cs->is_joint_follower = true;
				}
				joint->participants[i].actor_index = actor_indices[i];
				joint->participants[i].cs_index = cs_index;
				joint->participants[i].participant_index = i;
			}
			else
			{
				actor_indices[i] = NONE;
			}
		}

		result = joint->leader != NONE;

		if (!result)
		{
			joint_command_script_destroy(joint_index);
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// Transfers the script to another actor and tells the old script to end. Returns true if the new
// script gets a slot. With no thread to transfer, it requests one and can succeed without it.
// The mode replaces the destination queue, pushes to the front or appends to the end. An unknown mode returns false.
// The new script starts with default settings. It replaces the first matching joint participant and inherits
// the follower flag but not the joint index.
// @retail 0x258230
bool command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index)
{
	s_command_script_runtime_view *new_cs;
	s_command_script_runtime_view *cs = cs_get(cs_index);
	long new_cs_index;
	long thread_index = cs->thread_index;

	switch (mode)
	{
	case _script_transfer_overwrite:
		new_cs_index = command_script_replace_queue(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case _script_transfer_push:
		new_cs_index = command_script_push(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case _script_transfer_enqueue:
		new_cs_index = command_script_enqueue(new_actor_index, (short)cs->script_index, thread_index);
		break;
	default:
		return false;
	}

	if (new_cs_index != NONE)
	{
		new_cs = cs_get(new_cs_index);

		if (cs->joint_index != NONE)
		{
			s_joint_cs_datum *joint = joint_cs_get(cs->joint_index);

			for (short i = 0; i < joint->participant_count; i++)
			{
				if (joint->participants[i].actor_index == actor_index)
				{
					joint->participants[i].actor_index = new_actor_index;
					joint->participants[i].cs_index = new_cs_index;
					break;
				}
			}
		}

		new_cs->state = _script_state_thread_ready;
		new_cs->is_joint_follower = cs->is_joint_follower;
		cs->joint_index = NONE;
		cs->thread_index = NONE;
		cs->type = _script_order_end;
		return true;
	}
	return false;
}

// Returns the joint script at the given pool index, as joint_cs_get does.
// Written this way to match the original's code.
PRIVATE __forceinline s_joint_cs_datum *joint_command_script_get(long joint_index)
{
	return (s_joint_cs_datum *)(g_joint_command_scripts->data +
		(joint_index & k_record_pool_index_mask) * sizeof(s_joint_cs_datum));
}

// Selects the participant to run the shared thread and returns true if the joint script survives.
// If the participant's cs_index is NONE, the joint script ends and the result is false.
// A failed push leaves cs_index at zero, which passes this test.
// participant_index must be nonnegative. An index too high changes nothing and returns true.
// @retail 0x258340
bool joint_command_script_set_leader(short participant_index, long joint_index)
{
	bool joint_exists = true;
	// Taking the index by address matches the original code.
	long const *joint_index_address = &joint_index;
	s_joint_cs_datum *joint = joint_command_script_get(*joint_index_address);

	if (participant_index < joint->participant_count)
	{
		long cs_index = joint->participants[joint->leader].cs_index;
		if (cs_index != NONE)
		{
			cs_get(cs_index)->is_joint_follower = true;
		}

		cs_index = joint->participants[participant_index].cs_index;
		if (cs_index != NONE)
		{
			cs_get(cs_index)->is_joint_follower = false;
			joint->leader = participant_index;
			goto finish;
		}

		joint_exists = false;
		joint_command_script_destroy(joint_index);
	}

finish:
	return joint_exists;
}

// Unlinks participant scripts and releases the shared thread and joint record.
// Failed pushes leave zero indices. The unlink call then searches actor slot zero for index zero
// and releases script slot zero even if the search finds no matching queue entry.
// @retail 0x2583e0
void joint_command_script_destroy(long joint_index)
{
	s_joint_cs_datum *joint = joint_cs_get(joint_index);

	for (short i = 0; i < joint->participant_count; i++)
	{
		if (joint->participants[i].actor_index != NONE)
		{
			long cs_index = joint->participants[i].cs_index;
			s_command_script_runtime_view *cs = cs_get(cs_index);

			cs->thread_index = NONE;
			cs->joint_index = NONE;
			command_script_unlink(joint->participants[i].actor_index, cs_index);
		}
	}

	if (joint->thread_index != NONE)
	{
		record_pool_release(g_hs_threads, joint->thread_index);
	}
	record_pool_release(g_joint_command_scripts, joint_index);
}

// Removes the actor and marks the other participants' scripts to end.
// A failed push leaves zero indices, so script zero can count and get marked too.
// The last participant frees the shared thread and joint record.
// @retail 0x258480
void joint_command_script_remove_actor(long joint_index, long actor_index)
{
	// Taking the index by address matches the original code.
	long const *joint_index_address = &joint_index;
	s_joint_cs_datum *joint = joint_cs_get(*joint_index_address);
	byte has_other_participants = 0;

	for (short i = 0; i < joint->participant_count; i++)
	{
		s_joint_cs_participant *participant = &joint->participants[i];

		if (participant->cs_index != NONE)
		{
			s_command_script_runtime_view *cs = cs_get(participant->cs_index);

			if (joint->participants[i].actor_index == actor_index)
			{
				cs->joint_index = NONE;
				joint->participants[i].actor_index = NONE;
				joint->participants[i].cs_index = NONE;
			}
			else if (joint->participants[i].actor_index != NONE)
			{
				has_other_participants = 1;
				cs->is_pending_removal = (bool)has_other_participants;
			}
		}
	}

	if (!has_other_participants)
	{
		if (joint->thread_index != NONE)
		{
			record_pool_release(g_hs_threads, joint->thread_index);
		}
		record_pool_release(g_joint_command_scripts, joint_index);
	}
}

// Removes a script from the actor's queue and releases its pool slot.
// With a joint index, the last participant frees the shared thread. Without one, this frees any thread
// immediately, even a shared thread that the script receives in a transfer.
// @retail 0x258540
void command_script_unlink(long actor_index, long cs_index)
{
	s_command_script_runtime_view *cs = cs_get(cs_index);
	s_actor_view *actor = actor_cs_get(actor_index);

	if (cs->joint_index != NONE)
	{
		joint_command_script_remove_actor(cs->joint_index, actor_index);
	}
	else if (cs->thread_index != NONE)
	{
		record_pool_release(g_hs_threads, cs->thread_index);
	}

	long *link = &actor->first_command_script_index;
	while (*link != NONE)
	{
		if (*link == cs_index)
		{
			*link = cs->next_index;
			break;
		}
		link = &cs_get(*link)->next_index;
	}

	if (actor->active_command_script_index == cs_index)
	{
		actor->active_command_script_index = NONE;
	}
	record_pool_release(g_command_scripts, cs_index);
}

// Removes every command script queued for the actor. Other participants' joint scripts are marked to end.
// @retail 0x258600
void command_script_clear_queue(long actor_index)
{
	long cs_index = actor_cs_get(actor_index)->first_command_script_index;

	while (cs_index != NONE)
	{
		long next_index = cs_get(cs_index)->next_index;
		command_script_unlink(actor_index, cs_index);
		cs_index = next_index;
	}
}

/* Returns the actor whose squad the thread exposes to script expressions.
   The queue and thread keep separate inline lookups to match the original code. */
inline s_actor_view *actor_cs_run_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

long g_ai_script_context_squad;

/* The barriers in command_script_run_thread match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Runs the thread in the actor's context and reports whether it sleeps, yields, finishes or is absent.
// On a yield the caller tries to start the order, which can be NONE.
// After role selection the thread runs again if this actor still leads. Followers with a thread report sleeping.
// @retail 0x258880
short command_script_run_thread(long actor_index, long cs_index)
{
	short result;
	s_command_script_runtime_view *cs = cs_get(cs_index);
	s_actor_view *actor = actor_cs_run_get(actor_index);

	while (cs->thread_index != NONE)
	{
		if (cs->is_joint_follower)
		{
			cs->state = _script_state_thread_ready;
			result = _hs_command_sleeping;
			goto finish;
		}

		// Expose this actor and its squad to script expressions while the thread runs.
		g_ai_script_context_actor = (actor_index & k_ai_index_value_mask) | k_ai_index_actor_flag;
		_ReadWriteBarrier();
		if (actor->squad_index != NONE)
		{
			g_ai_script_context_squad = actor->squad_index & k_ai_index_value_mask;
		}
		else
		{
			g_ai_script_context_squad = k_ai_index_none;
		}
		g_command_script_current_actor_index = actor_index;
		long const *thread_index = &cs->thread_index;
		cs->type = NONE;
		cs->reference = NONE;
		cs->second_reference = NONE;
		g_command_script_current_index = cs_index;
		result = hs_thread_run_if_due(*thread_index);
		g_ai_script_context_actor = NONE;
		_ReadWriteBarrier();
		g_command_script_current_actor_index = NONE;
		g_command_script_current_index = NONE;

		// Stop if another actor took over the joint thread; otherwise map the thread outcome to script state.
		if (cs->is_joint_follower)
		{
			cs->state = _script_state_thread_ready;
			result = _hs_command_sleeping;
			goto finish;
		}
		if (cs->type != _script_order_select_joint_role)
		{
			if (cs->type == _script_order_end)
			{
				cs->state = _script_state_finished;
				result = _hs_command_finished;
			}
			else if (result == _hs_command_sleeping)
			{
				cs->state = _script_state_thread_ready;
			}
			else if (result == _hs_command_finished)
			{
				cs->state = _script_state_finished;
			}
			else if (result == _hs_command_yielded)
			{
				cs->state = _script_state_running_order;
			}
			goto finish;
		}
		cs = cs_get(cs_index);
		actor = actor_cs_run_get(actor_index);
	}
	cs->state = _script_state_no_thread;
	result = _script_thread_no_thread;
	goto finish;
finish:
	return result;
}
#pragma function(_ReadWriteBarrier)

/* Returns the actor whose alert state and recent damage can interrupt the script. */
inline s_actor_view *actor_cs_update_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

/* Removes finished scripts and runs the first queued script until it starts an order or waits.
   The first script controls targeting and movement. Disabling targeting clears combat focus.
   The command script behavior runs the active script. A sleeping script stays first and keeps its settings.
   Unless a previous move continues, it loses active status and requests a stop if movement is disabled. */
// @retail 0x258660
void command_script_update_queue(long actor_index)
{
	s_actor_view *actor = actor_cs_update_get(actor_index);
	byte should_continue = true;

	while (actor->first_command_script_index != NONE && should_continue)
	{
		long cs_index = actor->first_command_script_index;
		s_command_script_runtime_view *cs;
		byte should_finish;

		should_continue = false;
		cs = cs_get(cs_index);
		// Danger or damage can interrupt even a sleeping script.
		should_finish = false;
		if (cs->ends_on_alert)
		{
			should_finish = actor->alert_state >= k_alert_hazard;
		}
		if (!should_finish && cs->ends_on_damage)
		{
			should_finish = actor->recent_body_damage > 0.f || actor->recent_shield_damage > 0.f;
		}
		if (!should_finish && cs->alert_limit < k_cs_alert_limit_disabled)
		{
			should_finish = actor->alert_state >= cs->alert_limit;
		}
		if (cs->is_pending_removal || should_finish)
		{
			cs->state = _script_state_finished;
		}

		switch (cs->state)
		{
		case _script_state_no_thread:
			command_script_unlink(actor_index, cs_index);
			actor->active_command_script_index = NONE;
			command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
			should_continue = true;
			break;
		case _script_state_finished:
			// Finishing a joint script releases every participant.
			if (cs->joint_index != NONE)
			{
				joint_command_script_destroy(cs->joint_index);
			}
			else
			{
				command_script_unlink(actor_index, cs_index);
			}
			actor->active_command_script_index = NONE;
			command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
			should_continue = true;
			break;
		case _script_state_thread_ready:
			{
				short thread_status = command_script_run_thread(actor_index, cs_index);

				if (thread_status == _hs_command_yielded)
				{
					// If the order cannot start, try the next one immediately. An empty swarm ends the script.
					short order_status = command_script_visit_participants(actor_index, command_script_start_order, cs_index);

					if (order_status == _script_order_ongoing)
					{
						actor->active_command_script_index = cs_index;
						break;
					}
					if (order_status == _script_order_failed)
					{
						should_continue = true;
						cs->state = _script_state_thread_ready;
					}
					else
					{
						should_continue = true;
						cs->state = _script_state_finished;
					}
				}
				else if (thread_status == _hs_command_finished || thread_status == _script_thread_no_thread)
				{
					should_continue = true;
				}
				if (!cs->continues_moving)
				{
					actor->active_command_script_index = NONE;
				}
			}
			break;
		case _script_state_running_order:
		case _script_state_suspended:
			actor->active_command_script_index = cs_index;
			break;
		}
	}
	// The first script still queued controls targeting and movement.
	if (actor->first_command_script_index != NONE)
	{
		s_command_script_runtime_view *cs = cs_get(actor->first_command_script_index);

		if (!cs->allows_targeting)
		{
			actor_change_combat_focus(NONE, actor_index);
		}
		if (cs->state == _script_state_thread_ready && !cs->allows_movement && !cs->continues_moving)
		{
			actor->should_stop_moving = true;
		}
	}
}

/* Where an order that starts a behavior writes the behavior's type and its parameters. Both addresses come from
   the caller of command_script_step_behavior. */
short *g_command_script_behavior_result;
long g_command_script_behavior_parameters;

/* Advances orders until one needs more time, the thread waits or the script ends.
   Returns _script_step_continue, _script_step_finished or _script_step_no_thread.
   The caller supplies a default in behavior_type_out. A waiting thread selects at-rest.
   A selected behavior replaces the default and writes any parameters to the slot at
   behavior_parameters. An order that selects no behavior leaves both outputs alone. */
// @retail 0x258a00
short command_script_step_behavior(long actor_index, long behavior_parameters, long cs_index, short *behavior_type_out)
{
	short outcome = _script_step_continue;
	s_command_script_runtime_view *cs = cs_get(cs_index);

	g_command_script_behavior_result = behavior_type_out;
	g_command_script_behavior_parameters = behavior_parameters;
	if (cs->is_pending_removal)
	{
		cs->state = _script_state_finished;
	}
	for (;;)
	{
		short status;

		// A finished or failed order lets the thread issue another order on this tick.
		if (cs->state == _script_state_running_order)
		{
			status = command_script_visit_participants(actor_index, command_script_update_order, cs_index);
			if (status == _script_order_done)
			{
				command_script_visit_participants(actor_index, command_script_stop_order, cs_index);
				cs->state = _script_state_thread_ready;
			}
			else if (status == _script_order_failed)
			{
				cs->state = _script_state_thread_ready;
			}
			else
			{
				return status;
			}
		}
		else if (cs->state == _script_state_suspended)
		{
			// The comparison gives _script_state_thread_ready (1) on failure and _script_state_running_order (0) otherwise.
			cs->state = command_script_visit_participants(actor_index, command_script_start_order, cs_index) == _script_order_failed;
		}
		else if (cs->state == _script_state_thread_ready)
		{
			status = command_script_run_thread(actor_index, cs_index);
			if (status == _hs_command_sleeping)
			{
				*behavior_type_out = _behavior_at_rest;
				outcome = _script_step_continue;
				goto finish;
			}
			if (status == _hs_command_finished)
			{
				outcome = _script_step_finished;
				goto finish;
			}
			if (status == _hs_command_yielded)
			{
				if (command_script_visit_participants(actor_index, command_script_start_order, cs_index) == _script_order_failed)
				{
					cs->state = _script_state_thread_ready;
				}
			}
			else if (status == _script_thread_no_thread)
			{
				outcome = _script_step_no_thread;
				goto finish;
			}
		}
		else
		{
			return (cs->state != _script_state_finished) + (long)_script_step_finished;
		}
	}
finish:
	return outcome;
}

// Writes the cross product of a and b to result, which must be neither of them.
static inline void cs_cross_product3d(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

// Writes the opposite of source to negated, to turn forward into backward and left into right.
PRIVATE __forceinline void command_script_negate_vector(vector3f const *source, vector3f *negated)
{
	negated->i = 0.f - source->i;
	negated->j = 0.f - source->j;
	negated->k = 0.f - source->k;
}

/* Computes the cross product of left and right, as cs_cross_product3d does.
   Written this way to match the original's code. */
PRIVATE __forceinline void command_script_cross_product(vector3f const *left, vector3f const *right, vector3f *product)
{
	vector3f const &first = *left;
	product->i = right->k * first.j;
	product->i -= first.k * right->j;
	product->j = right->i * first.k;
	product->j -= first.i * right->k;
	product->k = right->j * first.i;
	product->k -= first.j * right->i;
}

// Points state->direction, the way a move by heading goes, to the front, back, left or right of the object.
// state->facing_mode_or_ticks chooses the side, a _facing_axis_ value. Any other value leaves the direction alone.
// The front is the actor's heading for its own unit and the object's facing for any other object.
// @retail 0x25a130
void command_script_update_facing(long actor_index, long object_index, s_cs_state *state)
{
	// The actor lookup stays inline here to match the original code.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	vector3f forward;

	// Use the actor's heading for its own unit.
	if (object_index == actor->unit_index)
	{
		forward = actor->forward;
	}
	else
	{
		object_get_facing_vector(object_index, &forward);
	}

	short mode = state->facing_mode_or_ticks;

	switch (mode)
	{
	case _facing_axis_forward:
		state->direction = forward;
		break;
	case _facing_axis_backward:
		command_script_negate_vector(&forward, &state->direction);
		break;
	case _facing_axis_left:
	case _facing_axis_right:
		{
			vector3f side;

			// Keep sideways movement level when possible.
			command_script_cross_product(g_real_math_up3d, &forward, &side);
			if (vector3f_normalize_get_length(&side) == 0.f)
			{
				// When facing vertically, try the object's up axis before using world forward as left.
				s_object_common_datum *object =
					((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;

				cs_cross_product3d(&object->up, &forward, &side);
				if (vector3f_normalize_get_length(&side) == 0.f)
				{
					side = *g_real_math_forward3d;
				}
			}
			if (mode == _facing_axis_left)
			{
				state->direction = side;
			}
			else
			{
				command_script_negate_vector(&side, &state->direction);
			}
		}
		break;
	}
}

// Suspends the script and stops the order. On resuming, it tries the order again
// and runs the thread if the restart fails.
// @retail 0x258b20
void command_script_suspend(long cs_index, long actor_index)
{
	s_command_script_runtime_view *cs = cs_get(cs_index);

	command_script_visit_participants(actor_index, command_script_stop_order, cs_index);
	cs->state = _script_state_suspended;
}

// Clears the state of the order for one participant and reports it as ongoing.
// @retail 0x258cc0
short __stdcall command_script_reset_participant(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	memset(state, 0, sizeof(s_cs_state));
	state->order_result = _script_order_ongoing;
	return _script_order_ongoing;
}

// Cancels a pending or active follow. It disables even unrelated look and aim targets but keeps their indices.
// With no follow, it does nothing.
// @retail 0x259e70
void command_script_clear_follow_target(long cs_index)
{
	s_command_script_runtime_view *cs = cs_get(cs_index);

	if (cs->is_follow_pending || cs->follow_target_index != NONE)
	{
		cs->is_follow_pending = false;
		cs->follow_target_index = NONE;
		cs->has_reached_target = false;
		cs->has_aim_target = false;
		cs->has_look_target = false;
	}
}

/* the script point that a reference names: the point set in the high word, the point in the low word */
#define cs_point_get(reference) \
	(&g_scenario->scripting_data->point_sets[((reference) >> k_high_word_shift) & k_point_reference_mask] \
		.points[(reference) & k_point_reference_mask])

#define cs_point_set_get(set_index) \
	(&g_scenario->scripting_data->point_sets[(set_index)])

// Sets the movement goal for a point order and returns true on success. Without a unit it sets no goal and returns
// true. Ground orders need a path sector. A distinct second point can give the arrival facing or pass-through
// direction. A nearby goal in the same sector can retain the old movement options. The volatile result and the pools
// read first match the original's code.
// @retail 0x259ec0
bool command_script_set_move_goal(long actor_index, long cs_index)
{
	s_record_pool *script_pool = g_command_scripts;
	s_record_pool *actor_pool = g_actors;
	s_actor_view *actor = (s_actor_view *)(actor_pool->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	s_command_script_runtime_view *cs = (s_command_script_runtime_view *)(script_pool->data +
		(cs_index & k_command_script_index_mask) * sizeof(s_command_script_runtime_view));
	volatile bool result = true;
	s_scenario_script_point *point = cs_point_get(cs->reference);

	if (actor->unit_index == NONE)
	{
		return result;
	}

	bool can_pass_through = cs->type == _script_order_move_to_and_pass || cs->type == _script_order_fly_through;

	// Flight orders use the point directly. Ground orders also need its pathfinding sector.
	actor->ignores_obstacles = cs->ignores_obstacles;
	switch (cs->type)
	{
	case _script_order_fly_to_point:
	case _script_order_fly_through:
	case _script_order_fly_to_point_and_face:
		{
			bool was_goal_set = actor_set_point_goal(actor_index, &point->position, NONE, actor->unit_index, can_pass_through);
			result = was_goal_set;
			if (!was_goal_set)
			{
				return result;
			}
		}
		actor->arrival_radius_override = cs->primary_argument;
		break;
	case _script_order_move_to:
	case _script_order_move_to_and_pass:
	case _script_order_move_to_and_face:
	case _script_order_start_move:
		if (point->sector_index != NONE)
		{
			// Move-and-face and start-move can reuse the previous order's argument as speed, as in the original.
			can_pass_through |= cs->primary_argument != 0.f;
			{
				bool was_goal_set = actor_set_point_goal(actor_index, &point->position, point->sector_index, NONE, can_pass_through);
				result = was_goal_set;
				if (!was_goal_set)
				{
					return result;
				}
			}
			if (can_pass_through)
			{
				actor->pass_through_speed = cs->primary_argument;
			}
		}
		else
		{
			result = false;
			return result;
		}
		break;
	}

	if (cs->type == _script_order_fly_to_point_and_face || cs->type == _script_order_move_to_and_face)
	{
		vector3f *facing = &actor->goal_facing;

		path_point_vector_between(&point->position, &cs_point_get(cs->second_reference)->position, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->has_facing_override = true;
		}
	}
	else if (cs->type == _script_order_move_to_and_pass)
	{
		vector3f *facing = &actor->goal_facing;

		path_point_vector_between(&point->position, &cs_point_get(cs->second_reference)->position, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->has_pass_direction = true;
		}
	}
	return result;
}

// Clears the deleted object's index from active look and aim targets and from follow orders in the queue.
// Losing the follow target also disables unrelated look and aim targets without erasing their indices.
// @retail 0x25aa10
void command_script_forget_object(long actor_index, long object_index)
{
	long cs_index = actor_cs_get(actor_index)->first_command_script_index;

	while (cs_index != NONE)
	{
		s_command_script_runtime_view *cs = cs_get(cs_index);

		if (cs->has_look_target && cs->look_target_type == _script_target_object && cs->look_target_index == object_index)
		{
			cs->has_look_target = false;
			cs->look_target_index = NONE;
		}
		if (cs->has_aim_target && cs->aim_target_type == _script_target_object && cs->aim_target_index == object_index)
		{
			cs->has_aim_target = false;
			cs->aim_target_index = NONE;
		}
		if (cs->follow_target_index == object_index)
		{
			command_script_clear_follow_target(cs_index);
		}
		cs_index = cs->next_index;
	}
}

// Returns true and writes the crouch speed if the actor is outside a swarm and its first queued
// script supplies a positive speed while running an order or ready to run its thread.
// Otherwise returns false and leaves the output unchanged.
// @retail 0x25aad0
bool command_script_get_crouch_speed(long actor_index, real *crouch_speed_out)
{
	s_actor_view *actor = actor_get(actor_index);
	long cs_index = actor->first_command_script_index;
	bool result = false;

	if (cs_index != NONE && !actor->is_swarm)
	{
		s_command_script_runtime_view *cs = cs_get(cs_index);

		if ((cs->state == _script_state_running_order || cs->state == _script_state_thread_ready) && cs->crouch_speed > 0.f)
		{
			*crouch_speed_out = cs->crouch_speed;
			result = true;
		}
	}
	return result;
}

// Returns true if the scenario contains both the referenced point set and the point within it.
// @retail 0x25ab50
bool command_script_point_is_valid(long reference)
{
	bool result = false;

	if (reference != NONE)
	{
		s_loaded_scenario *scenario = g_scenario;

		if (scenario->scripting_data_count > 0)
		{
			long set_index = (reference >> k_high_word_shift) & k_point_reference_mask;

			if (set_index >= 0 && set_index < scenario->scripting_data->point_set_count)
			{
				long point_index = reference & k_point_reference_mask;

				if (point_index >= 0 && point_index < cs_point_set_get(set_index)->point_count)
					result = true;
			}
		}
	}
	return result;
}

inline real path_point_world_distance_squared(s_path_node_position const *path_point, point3f const *world_position);

// Applies the first queued script's settings for aiming, looking, firing, movement, following
// and crouching. The script must be running an order or ready to run its thread.
// @retail 0x25a380
void command_script_apply_controls(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long cs_index = actor->first_command_script_index;
	if (cs_index == NONE)
	{
		return;
	}
	s_command_script_runtime_view *cs = cs_get(cs_index);
	if (cs->state != _script_state_running_order && cs->state != _script_state_thread_ready)
	{
		return;
	}
	// Firing takes precedence over the script setting that lowers the weapon.
	if (cs->is_firing)
	{
		actor->wants_to_fire = true;
		actor->wants_weapon_raised = true;
		actor->wants_weapon_lowered = false;
	}
	else if (cs->has_aim_target)
	{
		if (!cs->lowers_weapon)
		{
			actor->wants_weapon_raised = true;
			actor->wants_weapon_lowered = false;
		}
		else
		{
			actor->wants_weapon_raised = false;
			actor->wants_weapon_lowered = true;
		}
	}
	else if (!cs->allows_targeting)
	{
		actor->wants_weapon_raised = false;
		actor->wants_weapon_lowered = true;
	}

	// Look at the script's target. Accept an object index without checking it.
	// Look straight ahead for an invalid point or an unknown target type.
	// Without a look target, look straight ahead only when the thread is ready,
	// the script restricts looking and it has no aim target.
	if (cs->has_look_target)
	{
		bool target_set = false;
		switch (cs->look_target_type)
		{
		case _script_target_object:
			actor->looking_mode = _actor_look_requested;
			actor->looking_direction_type = _actor_direction_object;
			actor->looking_target.object_index = cs->look_target_index;
			target_set = true;
			break;
		case _script_target_point:
			if (command_script_point_is_valid(cs->look_target_index))
			{
				point3f look_position;
				path_point_get_world_position(&cs_point_get(cs->look_target_index)->position, &look_position);
				actor->looking_direction_type = _actor_direction_point;
				actor->looking_target.point = look_position;
				actor->looking_mode = _actor_look_requested;
				target_set = true;
			}
			break;
		}
		if (!target_set)
		{
			actor->looking_target.vector = actor->forward;
			actor->looking_direction_type = _actor_direction_vector;
			actor->looking_mode = _actor_look_requested;
		}
		actor->unused_look_parameter = NONE;
	}
	else if (cs->state == _script_state_thread_ready && !cs->allows_looking && !cs->has_aim_target)
	{
		actor->looking_target.vector = actor->forward;
		actor->looking_direction_type = _actor_direction_vector;
		actor->looking_mode = _actor_look_requested;
		actor->unused_look_parameter = NONE;
	}
	// Resolve the aim point separately so the actor can look elsewhere.
	if (cs->has_aim_target)
	{
		s_path_node_position aim_point;
		bool has_aim_point = false;
		switch (cs->aim_target_type)
		{
		case _script_target_point:
			if (command_script_point_is_valid(cs->aim_target_index))
			{
				s_scenario_script_point *script_point = cs_point_get(cs->aim_target_index);
				point3f aim_position;
				path_point_get_world_position(&script_point->position, &aim_position);
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_point;
				actor->aiming_target.point = aim_position;
				aim_point = script_point->position;
				has_aim_point = true;
			}
			break;
		case _script_target_object:
			if (object_try_get(cs->aim_target_index, (dword)NONE))
			{
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_object;
				actor->aiming_target.object_index = cs->aim_target_index;
				ai_object_get_position(cs->aim_target_index, &aim_point.point);
				aim_point.binding_index = NONE;
				has_aim_point = true;
			}
			break;
		}
		// A scripted shot need not have a visible target.
		if (has_aim_point)
		{
			if (cs->is_firing)
			{
				actor->has_point_target = true;
				actor->requested_target_position = aim_point;
				actor->ignores_visibility = true;
				actor->firing_override_flags[_actor_firing_override_forced] = true;
			}
		}
		else
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_vector;
			actor->aiming_target.vector = actor->forward;
		}
		actor->requests_precise_facing = cs->should_face_target;
	}
	else if (cs->state == _script_state_thread_ready && !cs->allows_looking)
	{
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.vector = actor->forward;
	}
	else if (cs->allows_targeting)
	{
		if (cs->is_firing)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
		}
		else
		{
			actor->aiming_mode = _actor_aim_requested;
			actor->aiming_direction_type = _actor_direction_target;
		}
	}
	actor->ignores_obstacles = cs->ignores_obstacles;
	// A move can outlast its order while the script issues other commands.
	if (cs->continues_moving)
	{
		if (actor_is_following_path(actor_index) ||
			(actor_get(actor_index)->route_status == k_route_failed && !cs->retries_failed_paths))
		{
			cs->continues_moving = true;
		}
		else
		{
			cs->continues_moving = false;
		}
	}
	if (cs->state == _script_state_thread_ready && !cs->allows_movement && !cs->continues_moving)
	{
		actor->should_stop_moving = true;
	}
	if (cs->should_boost)
	{
		actor_set_boost(actor_index, true);
	}

	// An active follow drops the current path inside the stop radius or tries to update it outside.
	if (!cs->is_follow_pending && cs->follow_target_index != NONE)
	{
		// The separate pointer keeps the original form of the follow lookups.
		s_command_script_runtime_view *follow = cs;
		point3f target_position;
		vector3f actor_to_target;
		object_get_world_position(cs->follow_target_index, &target_position);
		vector3d_from_points3d(&actor->position, &target_position, &actor_to_target);
		if (follow->stop_distance_squared > length_sq3f(&actor_to_target))
		{
			if (actor_is_following_path(actor_index))
			{
				actor_reset_movement_goal(actor_index);
			}
			// First arrival fixes the center of the follow radius.
			if (!cs->has_reached_target)
			{
				actor_update_path_location(actor_index);
				follow->follow_origin = actor->path_location.point;
				cs->has_reached_target = true;
			}
		}
		else
		{
			real range_squared = cs->has_reached_target ? follow->follow_radius_squared : follow->acquisition_radius_squared;
			point3f origin_position;
			vector3f origin_to_target;
			path_point_get_world_position(&follow->follow_origin, &origin_position);
			vector3d_from_points3d(&origin_position, &target_position, &origin_to_target);
			if (!(length_sq3f(&origin_to_target) > range_squared) && actor->can_update_path)
			{
				long target_sector_index;
				// The lookup writes only the first member of s_location_view here and can leave it untouched if the
				// sector is NONE.
				s_path_node_position ground_point;
				path_find_root_ground_point(cs->follow_target_index, &target_sector_index, (s_location_view *)&ground_point);
				if (actor_set_point_goal(actor_index, &ground_point, target_sector_index, cs->follow_target_index, false) &&
					follow->stop_distance_squared > 0.f)
				{
					actor->arrival_radius_override = (real)sqrt(follow->stop_distance_squared) * k_follow_arrival_radius_fraction;
				}
			}
		}
		// Request the immediate finish behavior for the next decision, after the dive trigger. It has the minimum
		// priority, so a child of the root group with a higher one still wins.
		// Even inside the stop radius, the follow cancels any earlier request to stop moving.
		actor_behavior_queue_request(actor_index, _behavior_immediate_finish, k_follow_request_ticks,
			k_follow_request_priority, _behavior_top, _behavior_dive_trigger, _insertion_after);
		actor->should_stop_moving = false;
	}
	// Extend the shared silence timer without shortening a longer request.
	if (cs->suppresses_vocalizations)
	{
		long silence_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_vocalization_silence_seconds);
		if ((short)silence_ticks > g_ai_shared_state->vocalization_silence_ticks)
		{
			g_ai_shared_state->vocalization_silence_ticks = (short)silence_ticks;
		}
	}
	// Restore the default movement settings when the script releases its overrides.
	if (cs->has_flight_turn_override)
	{
		actor->turn_scale = cs->flight_turn_scale;
	}
	else
	{
		actor->turn_scale = 0.f;
	}
	if (cs->has_speed_override)
	{
		actor->speed_scale = cs->speed_override;
	}
	else
	{
		actor->speed_scale = 0.f;
	}
	if (cs->animation_mode_name != NONE)
	{
		actor->requested_animation_mode = cs->animation_mode_name;
	}
	actor->should_crouch_at_rest = cs->should_crouch;
	actor->should_crouch_while_moving = cs->should_crouch;
}

// Starts the script's order for one participant: returns _script_order_ongoing, or _script_order_failed if it
// cannot start. Dialogue waits always fail to start.
// Swarms only carry out _script_order_move_to and _script_order_move_by_heading.
// Fields are read partly through command and partly through cs to match the original's code.
// @retail 0x258cf0
short __stdcall command_script_start_order(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_command_script_runtime_view *cs = cs_get(cs_index);
	s_cs_state *order_state = state;
	s_cs_order const *command = &cs->command;
	bool success = false;
	bool allowed = true;
	long swarm_index = actor->swarm_index;
	if (swarm_index != NONE)
	{
		switch (command->type)
		{
		case _script_order_move_to:
		case _script_order_move_by_heading:
			break;
		default:
			allowed = false;
			break;
		}
	}
	if (allowed)
	{
		// These orders cancel a pending or active follow even if they then fail to start.
		switch (command->type)
		{
		case _script_order_move_to:
		case _script_order_move_to_and_pass:
		case _script_order_move_to_and_face:
		case _script_order_move_by_heading:
		case _script_order_enter_vehicle:
		case _script_order_jump_by_angle:
		case _script_order_jump_by_velocity:
		case _script_order_play_recording:
		case _script_order_run_behavior:
		case _script_order_fly_to_point:
		case _script_order_fly_through:
		case _script_order_fly_to_point_and_face:
		case _script_order_formation:
		case _script_order_start_move:
		case _script_order_deploy_weapon:
			command_script_clear_follow_target(cs_index);
			break;
		}
		switch (command->type)
		{
		case _script_order_wait:
			order_state->ticks = (short)command->primary_argument;
			success = true;
			break;
		// With retries enabled, a flight can start without a path.
		case _script_order_fly_to_point_and_face:
			if (!command_script_point_is_valid(cs->command.second_reference))
			{
				break;
			}
		case _script_order_fly_to_point:
		case _script_order_fly_through:
			if (!command_script_point_is_valid(cs->command.reference))
			{
				break;
			}
			{
				success = command_script_set_move_goal(actor_index, cs_index);
				if (success)
				{
					cs->has_move_goal = true;
				}
				else if (cs->retries_failed_paths)
				{
					cs->has_move_goal = false;
					success = true;
				}
				break;
			}

		// Ground movement orders (and swarm point movement when the actor has no unit).
		case _script_order_move_to_and_face:
			order_state->ticks = 0;
		case _script_order_move_to_and_pass:
			if (!command_script_point_is_valid(cs->command.second_reference))
			{
				break;
			}
		case _script_order_move_to:
		case _script_order_start_move:
			if (!command_script_point_is_valid(cs->command.reference))
			{
				break;
			}
			if (actor->unit_index != NONE)
			{
				success = command_script_set_move_goal(actor_index, cs_index);
				if (success)
				{
					cs->has_move_goal = true;
				}
				else if (cs->retries_failed_paths)
				{
					cs->has_move_goal = false;
					success = true;
				}
				break;
			}
			order_state->swarm_destination = cs_point_get(command->reference)->position;
			order_state->action_flags |= k_cs_action_swarm_go_to;
			success = true;
			break;
		case _script_order_move_by_heading:
			{
				// Measure progress along this heading from the starting position.
				object_get_world_position(object_index, &order_state->origin);
				real heading = command->secondary_argument * k_radians_per_degree;
				order_state->direction.k = 0.f;
				order_state->direction.i = (real)cos(heading);
				order_state->direction.j = (real)sin(heading);
				short facing_mode = command->selector;
				if (facing_mode >= _facing_axis_forward && facing_mode <= _facing_axis_right)
				{
					order_state->facing_mode_or_ticks = facing_mode;
				}
				else
				{
					order_state->facing_mode_or_ticks = NONE;
				}
				if (actor->unit_index == object_index)
				{
					actor_reset_movement_goal(actor_index);
				}
				order_state->action_flags = (order_state->action_flags & ~k_cs_action_update_facing) | k_cs_action_move_direction;
				success = true;
				break;
			}

		// Jump orders on foot (with optional run-up for jump-by-angle).
		case _script_order_jump_by_angle:
			{
				if (object_index == actor->unit_index && actor->vehicle_index != NONE)
				{
					break;
				}
				order_state->action_flags = (order_state->action_flags & ~(k_cs_action_jump_requested | k_cs_action_jump_no_post_run)) | k_cs_action_jumping;
				bool runs_forward;
				if (object_index == actor->unit_index)
				{
					runs_forward = actor->is_moving && actor->movement_axis == (int)_movement_axis_forward;
				}
				else
				{
					s_slot_object_view *creature = object_get(object_index);
					runs_forward = creature->parent_index == NONE && dot3f(&creature->velocity, &creature->forward) > k_jump_running_forward_speed;
				}
				long run_ticks;
				if (runs_forward)
				{
					run_ticks = 0;
				}
				else
				{
					run_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_jump_run_up_seconds);
				}
				order_state->facing_mode_or_ticks = (short)run_ticks;
				order_state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_jump_timeout_seconds);
				order_state->direction.i = (real)cos(command->primary_argument * k_radians_per_degree) * command->secondary_argument;
				order_state->direction.j = (real)sin(command->primary_argument * k_radians_per_degree) * command->secondary_argument;
				success = true;
				break;
			}
		case _script_order_jump_by_velocity:
			{
				if (object_index == actor->unit_index && actor->vehicle_index != NONE)
				{
					break;
				}
				order_state->action_flags = (order_state->action_flags & ~k_cs_action_jump_requested) | (k_cs_action_jumping | k_cs_action_jump_no_post_run);
				order_state->facing_mode_or_ticks = 0;
				order_state->direction.i = command->primary_argument;
				order_state->direction.j = command->secondary_argument;
				order_state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_jump_timeout_seconds);
				success = true;
				break;
			}
		// Queue one attempt to play the animation when the unit allows a new action.
		case _script_order_play_animation:
			cs->has_pending_animation = false;
			switch (command->selector)
			{
			case _script_animation_flinch:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_flinch;
				break;
			case _script_animation_surprise_front:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_surprise_front;
				break;
			case _script_animation_surprise_rear:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_surprise_rear;
				break;
			case _script_animation_evade_left:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_evade_left;
				break;
			case _script_animation_evade_right:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_evade_right;
				break;
			case _script_animation_dive_forward:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_dive_forward;
				break;
			case _script_animation_dive_back:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_dive_back;
				break;
			case _script_animation_dive_left:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_dive_left;
				break;
			case _script_animation_dive_right:
				cs->has_pending_animation = true;
				cs->animation_name = _animation_dive_right;
				break;
			// These two request no animation and finish one update after the unit allows a new action.
			case _script_animation_wait_9:
			case _script_animation_wait_10:
				cs->animation_name = NONE;
				cs->has_pending_animation = true;
				break;
			}
			success = cs->has_pending_animation;
			break;
		// The script supplies a grenade before the actor prepares the throw.
		// Selectors outside 0 through 2 become 0. The throw ignores the stored selector.
		case _script_order_throw_grenade:
			{
				// The character lookup returns an untyped block of grenade settings.
				s_character_grenade_settings *grenade_settings = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
				if (!grenade_settings || !command_script_point_is_valid(cs->command.reference))
				{
					break;
				}
				s_scenario_script_point *target_point = cs_point_get(command->reference);
				unit_give_grenades(actor->unit_index, grenade_settings->grenade_type, 1);
				cs->is_throw_prepared = false;
				cs->grenade_target = target_point->position;
				cs->grenade_throw_selector = k_cs_default_grenade_throw_selector;
				short throw_selector = command->selector;
				if (throw_selector >= 0 && throw_selector < k_cs_grenade_throw_selector_count)
				{
					cs->grenade_throw_selector = throw_selector;
				}
				order_state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_grenade_throw_timeout_seconds);
				success = true;
				break;
			}
		// The script names a recording through the scenario's list.
		// The flags argument is 0, so the recording asks for no action at its end. If the unit reuses its
		// finished playback slot before cleanup, the slot keeps its old end flags.
		case _script_order_play_recording:
			{
				long recording_reference = command->reference;
				if (recording_reference < 0 || recording_reference >= g_scenario->recording_name_count)
				{
					break;
				}
				// The lookup takes a view of the scenario that contains its recordings.
				short recording_index = recorded_animation_find_by_name((s_scenario_recordings_view *)g_scenario,
					g_scenario->recording_names + recording_reference * k_recording_name_stride);
				if (recording_index == NONE)
				{
					break;
				}
				success = recorded_animation_start(object_index, recording_index, 0);
				break;
			}
		case _script_order_kill:
			{
				s_slot_object_view *object = object_get(object_index);
				// The swarm view exposes the two pending kill bits on the object.
				if (command->selector == _script_kill_silent)
				{
					((s_swarm_object *)object)->is_silent_kill_pending = true;
				}
				else
				{
					((s_swarm_object *)object)->is_kill_pending = true;
				}
				object_wake_with_parents(object_index);
				success = true;
				break;
			}
		// The starting point centers the pursuit limit until the actor first reaches the target.
		case _script_order_follow:
			actor_update_path_location(actor_index);
			cs->has_reached_target = false;
			cs->follow_origin = actor->path_location.point;
			cs->is_follow_pending = true;
			actor_reset_movement_goal(actor_index);
			success = true;
			break;

		// These orders test their condition or select a behavior on update.
		case _script_order_enter_vehicle:
			success = true;
			break;
		case _script_order_wait_for_condition:
			success = true;
			break;
		case _script_order_run_behavior:
			success = true;
			break;
		case _script_order_formation:
			success = true;
			break;
		case _script_order_deploy_weapon:
			success = true;
			break;
		}
	}
	if (success)
	{
		return _script_order_ongoing;
	}
	return _script_order_failed;
}

// The loop advances a pointer to the timer. Each index counts shorts from that field.
#define REQUEST_TIMER_INDEX(field) \
	(((long)offsetof(s_behavior_request, field) - (long)offsetof(s_behavior_request, remaining_ticks)) / (long)sizeof(short))

// Clears the pending impulse flag and counts down each active request in the three behavior slots.
// The caller advances these timers after a behavior decision succeeds. Each expired request is cleared.
// @retail 0x25aba0
void actor_behavior_tick_requests(long actor_index)
{
	s_actor_view *actor = actor_cs_get(actor_index);

	actor->has_pending_impulse = false;
	short *request_timer = &actor->behavior_requests[0].remaining_ticks;
	long requests_left = k_slot_request_count;
	do
	{
		/* request_timer points to s_behavior_request::remaining_ticks at byte 8. In units of short,
		   type is four places before it, group_type two before it, reference_behavior_type
		   one before it and priority one after it. Expiry leaves insertion_mode at [-3] alone.
		   The indexed accesses match the original's code. */
		if (request_timer[REQUEST_TIMER_INDEX(type)] != NONE)
		{
			(*request_timer)--;
			if (*request_timer <= 0)
			{
				request_timer[REQUEST_TIMER_INDEX(type)] = NONE;
				request_timer[REQUEST_TIMER_INDEX(group_type)] = NONE;
				request_timer[REQUEST_TIMER_INDEX(reference_behavior_type)] = NONE;
				request_timer[REQUEST_TIMER_INDEX(priority)] = 0;
			}
		}
		request_timer += (long)(sizeof(s_behavior_request) / sizeof(short));
	}
	while (--requests_left);
}

#undef REQUEST_TIMER_INDEX

/* Advances the iterator and returns the next creature, or NULL at the end of the swarm.
   Controller type zero means swarm. A different controller ends the chain after this object.
   It follows the same links as swarm_creature_iterator_next. Written this way to match
   the original's code. */
__forceinline s_object_controller_view *cs_creature_iterator_next(s_swarm_creature_iterator *iterator)
{
	s_object_controller_view *object = NULL;

	if (iterator->next_index != NONE)
	{
		// ai_offset locates the creature links and order inside the object.
		s_object_ai_data *creature;

		object = object_controller_view_get(iterator->next_index);
		iterator->index = iterator->next_index;
		if (!object->controller_type)
		{
			creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		}
		else
		{
			creature = NULL;
		}
		if (creature != NULL)
		{
			iterator->next_index = creature->next_creature_index;
		}
		else
		{
			iterator->next_index = NONE;
		}
	}

	return object;
}

/* Returns proc's result for the unit or combines results for a swarm. A missing swarm index fails.
   The first object with a different controller ends the walk without a callback.
   At least 80% of participants must report done or failed on this visit to end the order.
   The more common result wins.
   A tie or no participants gives done. */
// @retail 0x258b60
short command_script_visit_participants(long actor_index, cs_iterate_proc proc, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = _script_order_failed;

	if (actor->is_swarm)
	{
		long swarm_index = actor->swarm_index;
		if (swarm_index != NONE)
		{
			short failed_count = 0;
			short done_count = 0;
			short count = 0;
			s_swarm_creature_iterator iterator;
			s_object_controller_view *object;

			// Visit each creature's own order regardless of its last result.
			// The caller repeats the iterator's lookup to get the order at ai_offset.
			iterator.next_index = swarm_get(swarm_index)->first_creature_index;
			while ((object = cs_creature_iterator_next(&iterator)) != NULL)
			{
				s_object_ai_data *creature_ai_data;
				if (!object->controller_type)
				{
					creature_ai_data = (s_object_ai_data *)((byte *)object + object->ai_offset);
				}
				else
				{
					creature_ai_data = NULL;
				}
				if (creature_ai_data != NULL)
				{
					short outcome = proc(actor_index, iterator.index, &creature_ai_data->order, cs_index);
					creature_ai_data->order.order_result = outcome;
					if (outcome == _script_order_failed)
					{
						failed_count++;
					}
					else if (outcome == _script_order_done)
					{
						done_count++;
					}
					count++;
				}
			}

			// Failures also count toward the swarm's completion threshold.
			if ((real)(done_count + failed_count) >= (real)count * k_swarm_order_completion_fraction)
			{
				result = (failed_count > done_count) + (long)_script_order_done;
			}
			else
			{
				result = _script_order_ongoing;
			}
		}
	}
	else
	{
		result = proc(actor_index, actor->unit_index, &actor->order, cs_index);
		actor->order.order_result = result;
	}
	return result;
}

// Stops one participant's order and returns _script_order_done even if the order was interrupted.
// Depending on the order, it requests a hold or clears movement or behavior flags.
// Stopping a start-move order leaves the actor's movement goal alone.
// @retail 0x259d90
short __stdcall command_script_stop_order(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);

	switch (cs_get(cs_index)->type)
	{
	case _script_order_move_to:
	case _script_order_move_to_and_pass:
	case _script_order_move_to_and_face:
	case _script_order_fly_to_point:
	case _script_order_fly_through:
	case _script_order_fly_to_point_and_face:
		if (actor->unit_index != NONE)
		{
			actor_hold_position(actor_index);
			return _script_order_done;
		}
		state->action_flags &= ~k_cs_action_swarm_go_to;
		break;
	case _script_order_move_by_heading:
		state->action_flags &= ~k_cs_action_move_direction;
		state->facing_mode_or_ticks = NONE;
		break;
	case _script_order_jump_by_angle:
	case _script_order_jump_by_velocity:
		state->action_flags &= ~k_cs_action_jumping;
		state->facing_mode_or_ticks = 0;
		break;
	case _script_order_enter_vehicle:
	case _script_order_run_behavior:
	case _script_order_formation:
		// Weapon deployment is missing here, so the next order can inherit this bit, as in the original.
		state->action_flags &= ~k_cs_action_behavior_started;
		break;
	}
	return _script_order_done;
}

// Returns the squared distance between two points: here, from an actor to a target that it could follow.
static inline real distance_squared(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

// Advances one participant's order for a tick and returns _script_order_done or _script_order_ongoing.
// Only ongoing orders reach the shared countdown and control code at the end.
// An order that selects a child behavior stays ongoing until its next update, regardless of the child's result.
// Without retries, failure to set a goal ends the order at once. Failure to reach it still allows a turn.
// The actor requests a jump only while grounded and free to act. A jump by angle also requests
// forward motion during the run-up and briefly after the request, until the actor leaves the ground.
// @retail 0x259430
short __stdcall command_script_update_order(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_command_script_runtime_view *cs = cs_get(cs_index);
	bool done = true;
	short result = _script_order_ongoing;

	switch (cs->type)
	{
	case _script_order_move_to:
		if (actor->swarm_index != NONE)
		{
			point3f position;

			object_get_world_position(object_index, &position);
			if (path_point_world_distance_squared(&state->swarm_destination, &position) > k_swarm_arrival_distance_squared)
				done = false;
			break;
		}
	case _script_order_move_to_and_pass:
	case _script_order_move_to_and_face:
	case _script_order_fly_to_point:
	case _script_order_fly_through:
	case _script_order_fly_to_point_and_face:
	case _script_order_start_move:
		// Retry the destination when the actor can plan a path again.
		if (!cs->has_move_goal)
		{
			done = false;
			if (actor->can_update_path)
			{
				if (command_script_set_move_goal(actor_index, cs_index))
					cs->has_move_goal = true;
				else if (!cs->retries_failed_paths)
					done = true;
			}
		}
		if (cs->has_move_goal)
		{
			done = false;
			if (actor_has_arrived(actor_index) ||
				(actor_has_failed_to_arrive(actor_index) && !cs->retries_failed_paths) ||
				cs->type == _script_order_start_move)
			{
				bool turning = false;

				// The actor may still need to turn after arriving.
				if (actor->has_facing_override && actor->steering_mode == _actor_steer_unit)
				{
					vector2f facing;

					facing.xy = actor->goal_facing.xy;
					// The turn test reads actor->forward.xy as a vector2f for the dot product.
					turning = normalize2d(&facing.xy) > 0.f && dot_product2d((vector2f *)&actor->forward, &facing) < k_goal_facing_alignment_cosine;
				}
				if (turning)
				{
					actor->aiming_mode = _actor_aim_while_moving;
					actor->aiming_direction_type = _actor_direction_vector;
					actor->aiming_target.vector = actor->goal_facing;
					actor->requests_precise_facing = true;
				}
				else
				{
					if (cs->type == _script_order_start_move)
						cs->continues_moving = true;
					else
						actor_hold_position(actor_index);
					done = true;
					break;
				}
			}
			if (!actor_has_arrived(actor_index) && !actor_is_following_path(actor_index) && !actor_has_failed_to_arrive(actor_index))
				cs->has_move_goal = false;
		}
		break;
	case _script_order_move_by_heading:
		{
			// Only distance along the requested heading counts.
			point3f position;
			vector3f offset;

			object_get_world_position(object_index, &position);
			vector3d_from_points3d(&state->origin, &position, &offset);
			done = dot3f(&state->direction, &offset) > cs->primary_argument;
		}
		break;
	case _script_order_jump_by_angle:
	case _script_order_jump_by_velocity:
		if (state->action_flags & k_cs_action_jumping)
		{
			bool can_end_jump = object_index == actor->unit_index ? actor->is_airborne : true;

			if (state->action_flags & k_cs_action_jump_requested && can_end_jump)
				state->ticks = 0;
			done = state->ticks == 0;
		}
		break;
	case _script_order_wait:
		done = state->ticks == 0;
		break;
	case _script_order_throw_grenade:
		// A prepared throw keeps its timer alive until the action ends, even after release.
		if (object_index == actor->unit_index)
		{
			if (cs->is_throw_prepared)
				state->ticks = unit_action_get_grenade_state(object_index) == _grenade_idle ? 0 : g_game_time_globals->ticks_per_second;
			else if (!unit_animation_blocks_new_action(object_index))
			{
				if (actor_prepare_grenade_throw(&cs->grenade_target, actor_index, NONE, NONE, false))
					cs->is_throw_prepared = true;
			}
			done = state->ticks == 0;
		}
		break;
	case _script_order_play_recording:
		if (actor->unit_index == object_index)
			done = !recorded_animation_playing(object_index);
		break;
	case _script_order_play_animation:
		done = !cs->has_pending_animation;
		break;
	case _script_order_wait_for_condition:
		switch (cs->command.selector)
		{
		case _script_wait_alert:
			done = actor->alert_state > k_alert_baseline;
			break;
		case _script_wait_combat:
			done = actor->alert_state >= k_actor_combat_alertness;
			break;
		case _script_wait_flag:
			// A signal releases only one wait.
			if (state->wait_flags & k_script_wait_signaled)
			{
				state->wait_flags &= ~(long)k_script_wait_mask;
			}
			else
			{
				state->wait_flags |= (long)k_script_wait_pending;
				done = false;
			}
			break;
		}
		break;
	case _script_order_wait_for_dialogue:
		if (actor->unit_index == object_index)
		{
			// The unit stores its dialogue state in a block at dialogue_offset.
			s_unit_record *unit = (s_unit_record *)object_get(object_index);

			done = ((s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset))->request.priority != k_dialogue_adopted_priority;
		}
		break;

	// These orders select a child behavior at most once per attempt.
	// They finish on the first update that selects none.
	// Vehicle entry, formation and weapon deployment write parameters to the caller's slot.
	// The run-behavior order supplies only the behavior type.
	case _script_order_enter_vehicle:
		if (!(state->action_flags & k_cs_action_behavior_started) && object_index == actor->unit_index)
		{
			long vehicle_index = cs->reference;
			s_vehicle_entry_slot *slot = (s_vehicle_entry_slot *)g_command_script_behavior_parameters;

			slot->selection.seat_index = NONE;
			slot->selection.object_index = vehicle_index;
			slot->selection.near_radius = k_vehicle_enter_script_radius;
			slot->selection.far_radius = k_vehicle_enter_script_radius;
			// The scripted order checks range on approach. The two boarding commands in ai_script_commands.cpp
			// skip this check.
			slot->selection.flags |= (long)k_entry_check_range_flag | (long)k_entry_may_switch_flag |
				(long)k_entry_has_vehicle_flag;
			// The original reads the global slot pointer again for the second write to flags.
			((s_vehicle_entry_slot *)g_command_script_behavior_parameters)->selection.flags |=
				(long)k_entry_may_switch_flag | (long)k_entry_scripted_flag;
			state->action_flags |= k_cs_action_behavior_started;
			*g_command_script_behavior_result = _behavior_vehicle_enter;
			done = false;
		}
		break;
	// A scripted formation needs both a start and a destination.
	case _script_order_formation:
		if (!(state->action_flags & k_cs_action_behavior_started))
		{
			long start_point = cs->reference;

			if (command_script_point_is_valid(start_point))
			{
				long end_point = cs->second_reference;

				if (command_script_point_is_valid(end_point))
				{
					short selector = cs->command.selector;
					// The order carries this index in the bits of a real.
					long invite_ai_index = *(long *)&cs->primary_argument;
					s_formation_slot *slot = (s_formation_slot *)g_command_script_behavior_parameters;

					slot->mode = selector;
					slot->invite_ai_index = invite_ai_index;
					slot->is_scripted = true;
					slot->start_point_index = start_point;
					slot->end_point_index = end_point;
					state->action_flags |= k_cs_action_behavior_started;
					*g_command_script_behavior_result = _behavior_hold_formation;
					done = false;
				}
			}
		}
		break;
	case _script_order_deploy_weapon:
		if (!(state->action_flags & k_cs_action_behavior_started))
		{
			if (command_script_point_is_valid(cs->reference))
			{
				actor_deployment_set_script_point((s_deploy_weapon_slot_state *)g_command_script_behavior_parameters, cs->reference);
				state->action_flags |= k_cs_action_behavior_started;
				*g_command_script_behavior_result = _behavior_deploy_weapon;
				done = false;
			}
		}
		break;
	case _script_order_run_behavior:
		if (!(state->action_flags & k_cs_action_behavior_started))
		{
			PORT_BREAK_WITH_NOTE_IF(!behavior_can_be_ordered(cs->command.selector),
				"a script of this level names a behavior that the game does not have: the script goes on without it");
			state->action_flags |= k_cs_action_behavior_started;
			*g_command_script_behavior_result = cs->command.selector;
			done = false;
		}
		break;

	// The actor acquires a target within range. A follow lets the thread continue immediately.
	// An approach waits for arrival or loss of the target.
	// command_script_apply_controls updates the path only while the target stays within the permitted radius.
	case _script_order_follow:
		if (cs->is_follow_pending)
		{
			// Without a target, follow the nearest player in range.
			if (cs->follow_target_index == NONE)
			{
				real nearest_distance_squared = cs->acquisition_radius_squared;
				s_data_datum_iterator iterator;

				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (data_datum_iterator_next(&iterator))
				{
					s_player_datum *player = (s_player_datum *)iterator.datum;

					if (player->unit_index != NONE)
					{
						point3f position;

						object_get_world_position(player->unit_index, &position);
						real player_distance_squared = distance_squared(&position, &actor->position);
						if (player_distance_squared < nearest_distance_squared)
						{
							cs->is_follow_pending = false;
							cs->follow_target_index = player->unit_index;
							nearest_distance_squared = player_distance_squared;
						}
					}
				}
				// Set the chosen player's unit as the script's look and aim target.
				if (cs->follow_target_index != NONE)
				{
					cs->has_aim_target = true;
					cs->aim_target_type = _script_target_object;
					cs->aim_target_index = cs->follow_target_index;
					cs->has_look_target = true;
					cs->look_target_type = _script_target_object;
					cs->look_target_index = cs->follow_target_index;
				}
			}
			else
			{
				point3f position;

				object_get_world_position(cs->follow_target_index, &position);
				if (cs->acquisition_radius_squared > distance_squared(&position, &actor->position))
					cs->is_follow_pending = false;
			}
			done = false;
			if (!cs->is_follow_pending && !cs->waits_for_arrival)
				done = true;
		}
		else
			done = cs->follow_target_index == NONE || cs->has_reached_target;
		break;
	}

	// Skip the shared countdown and control requests once the order is done.
	if (done)
		result = _script_order_done;
	else
	{
		if (state->ticks > 0)
			state->ticks--;
		if (state->action_flags & k_cs_action_jumping && state->facing_mode_or_ticks > 0)
			state->facing_mode_or_ticks--;
		if ((state->action_flags & k_cs_action_move_direction) && (state->action_flags & k_cs_action_update_facing))
			command_script_update_facing(actor_index, object_index, state);
		if (!actor->is_swarm)
		{
			if (cs->has_pending_animation && !actor_has_uninterruptible_animation(actor_index))
			{
				long animation = cs->animation_name;

				if (animation != NONE)
				{
					point2f facing = actor->reference_facing.xy;

					normalize2d(&facing);
					// On foot, the animation request copies both components as raw words.
					actor_request_animation(actor_index, animation, (long const *)&facing);
				}
				cs->has_pending_animation = false;
			}
			if (state->action_flags & k_cs_action_move_direction)
			{
				actor->has_direct_movement = true;
				actor->direct_movement_vector = state->direction;
				actor->axis_override = state->facing_mode_or_ticks;
			}
			// The actor can keep running briefly after requesting the jump.
			if (state->action_flags & k_cs_action_jumping)
			{
				bool should_run_forward;

				if (state->action_flags & k_cs_action_jump_requested)
					should_run_forward = state->facing_mode_or_ticks > 0;
				else if (state->facing_mode_or_ticks != 0 || actor->is_airborne)
					should_run_forward = true;
				else
				{
					long unit_index = actor->unit_index;

					should_run_forward = unit_animation_blocks_new_action(unit_index);
					if (!should_run_forward)
					{
						point2f facing = actor->forward.xy;

						if (normalize2d(&facing) == 0.f)
							facing = g_real_math_unit_i2d->xy;
						actor->has_pending_jump = true;
						actor->uses_preparation_animation = state->direction.i * k_jump_preparation_slope_ratio > state->direction.j;
						actor->has_jump_direction = true;
						actor->jump_parameters.jump_direction = facing;
						// Separate stores to horizontal_jump_speed and vertical_jump_speed change the generated code.
						// For a jump, direction.i holds horizontal speed and direction.j holds vertical speed.
						*(vector2f *)&actor->jump_parameters.horizontal_jump_speed = *(vector2f *)&state->direction;
						state->action_flags |= k_cs_action_jump_requested;
						if (!(state->action_flags & k_cs_action_jump_no_post_run))
							state->facing_mode_or_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_jump_post_launch_run_seconds);
					}
				}
				if (should_run_forward)
				{
					actor->has_direct_movement = true;
					actor->direct_movement_vector = actor->forward;
					actor->axis_override = _facing_axis_forward;
				}
			}
		}
	}
	return result;
}

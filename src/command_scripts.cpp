// @flags /O2 /arch:SSE /Gr
/* COMMAND_SCRIPTS.CPP: the ai's command scripts: the "command scripts"
   (g_command_scripts) an actor runs, chained from the actor's +0x858, and the "joint
   command scripts" (g_joint_command_scripts) that run one script on several actors */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
#include "ai_object_iterators.h"
#include "swarm.h"
#include <string.h>
#include "vector2f_products.h"
#include "player_queries.h"

/* the command a command script runs (0x2c bytes, at +0x4 of a command
   script): its type, a per-type selector, two values and two references
   (most types pack a point set in the high word and a point in the low word);
   the datum also names these fields directly */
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

/* a command script (0xd4 bytes) */
struct s_cs_datum
{
	short salt;
	byte unknown02[2];
	union
	{
		struct
		{
			short type;
			byte unknown06[2];
			real primary_argument;
			byte unknown0c[0x28 - 0xc];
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
	bool has_aim_target;
	byte unknown47;
	short aim_target_type;
	byte unknown4a[2];
	long aim_target_index;
	byte should_face_target;
	bool lowers_weapon;
	bool has_look_target;
	byte unknown53;
	short look_target_type;
	byte unknown56[2];
	long look_target_index;
	bool should_crouch;
	byte unknown5d[3];
	real crouch_speed;
	bool has_speed_override;
	byte speed_override[7];
	bool has_flight_turn_override;
	byte flight_turn_scale[7];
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
	byte unknown87[5];
	bool has_pending_animation;
	byte unknown8d[3];
	long animation_name;
	long animation_mode;
	byte unknown98;
	bool is_throw_prepared;
	short unknown9a;
	byte grenade_target[0xac - 0x9c];
	bool is_follow_pending;
	byte unknownad[3];
	long follow_target_index;
	byte unknownb4[0xb8 - 0xb4];
	real acquisition_radius_squared;
	byte unknownbc[0xd0 - 0xbc];
	bool waits_for_arrival;
	bool has_reached_target;
	byte unknownd2[2];
};

/* a participant of a joint command script */
struct s_joint_cs_participant
{
	long actor_index;
	long cs_index;
	short participant_index;
	byte unknowna[2];
};

/* a joint command script (0x8c bytes) */
struct s_joint_cs_datum
{
	short salt;
	byte unknown02[2];
	long script_index;
	short scene_index;
	short participant_count;
	long thread_index;
	s_joint_cs_participant participants[10];
	short leader;
	bool unknown8a;
	byte unknown8b;
};

/* the actor fields the command scripts keep */
struct s_actor_cs_view
{
	byte unknown000[0x1c4];
	struct
	{
		short type;
		byte unknown2[2];
		short unknown4;
		short unknown6;
		short timer;
		short unknowna;
	} entries[3];
	byte unknown1e8[0x3b8 - 0x1e8];
	bool has_pending_impulse;
	byte unknown3b9[0x858 - 0x3b9];
	long first_cs_index;
	long current_cs_index;
	byte unknown860[0x888 - 0x860];
};

/* the scenario's command script point sets (g_scenario +0x1d8) */
struct s_cs_point_set
{
	byte unknown00[0x20];
	long point_count;
	struct s_cs_point *points;
	byte unknown28[0x30 - 0x28];
};

struct s_cs_scenario_data
{
	long point_set_count;
	s_cs_point_set *point_sets;
};

struct s_cs_scenario_view
{
	byte unknown000[0x1d8];
	long script_data_count;
	s_cs_scenario_data *script_data;
};

/* the state a command script keeps per participant (0x24 bytes) */
struct s_cs_state
{
	short ticks;
	byte wait_flags;
	byte action_flags;
	short order_result;
	byte unknown6[2];
	short facing_mode_or_ticks;
	byte unknowna[2];
	vector3f direction;
	point3f origin;
};

/* the fields a command script sets in the state of slot 0x4c */
struct s_cs_slot_4c
{
	byte unknown00[0x1c];
	long vehicle_index;
	short seat_index;
	byte flags;
	byte unknown23[0x28 - 0x23];
	real near_radius;
	real far_radius;
};

/* the fields a command script sets in the state of slot 0x7e */
struct s_cs_slot_7e
{
	byte unknown00[0x1e];
	short formation_mode;
	long group_index;
	bool uses_script_points;
	byte unknown25[3];
	long start_point_index;
	long end_point_index;
};

typedef short (__stdcall *cs_iterate_proc)(long actor_index, long object_index, s_cs_state *state, long cs_index);

/* the scenario's squads (g_scenario +0x174, 0x18 bytes each) as the joint
   command scripts read them */
struct s_cs_squad
{
	byte unknown00[4];
	struct
	{
		dword flag0 : 1;
		dword allows_vocalizations : 1;
		dword unknown : 30;
	} flags;
	byte unknown08[0x18 - 0x8];
};

struct s_cs_squad_scenario_view
{
	byte unknown000[0x174];
	s_cs_squad *squads;
};

/* a point of a command script point set (0x3c bytes) */
struct s_cs_point
{
	byte unknown00[0x20];
	s_path_node_position point;
	long sector_index;
	byte unknown34[0x3c - 0x34];
};

/* the actor fields command_script_set_move_goal sets */
struct s_actor_cs_move_view
{
	byte unknown000[0x478];
	bool ignores_obstacles;
	byte unknown479[0x4d8 - 0x479];
	vector3f goal_facing;
};

extern s_record_pool *g_joint_command_scripts;
extern s_record_pool *g_hs_threads;

/* the ai index whose actor gets command scripts queued (ai_script_commands.cpp) */
long g_ai_script_context_actor;

long ai_index_resolve_actor(long ai_index);
real vector3f_normalize_get_length(vector3f *v);
long command_script_allocate(long script_index, long thread_index);
long joint_command_script_allocate(long script_index);
long command_script_push(long actor_index, short script_index, long thread_index);
long command_script_enqueue(long actor_index, short script_index, long thread_index);

bool __stdcall actor_hold_position(long actor_index);
long hs_thread_start_command_script(short script_index);
void actor_change_combat_focus(long prop_index, long actor_index);

short command_script_visit_participants(long actor_index, cs_iterate_proc proc, long cs_index);
short __stdcall command_script_reset_participant(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_start_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_update_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall command_script_stop_order(long actor_index, long object_index, s_cs_state *state, long cs_index);
void command_script_clear_follow_target(long cs_index);
void command_script_unlink(long actor_index, long cs_index);
void joint_command_script_remove_actor(long joint_index, long actor_index);
void joint_command_script_destroy(long joint_index);

inline s_cs_datum *cs_get(long cs_index)
{
	return (s_cs_datum *)(g_command_scripts->data + (cs_index & 0xffff) * sizeof(s_cs_datum));
}

inline s_joint_cs_datum *joint_cs_get(long joint_index)
{
	return (s_joint_cs_datum *)(g_joint_command_scripts->data + (joint_index & 0xffff) * sizeof(s_joint_cs_datum));
}

inline s_actor_cs_view *actor_cs_get(long actor_index)
{
	return (s_actor_cs_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_cs_view));
}

// Creates separate record pools for individual and joint command scripts.
// @retail 0x257d00
void command_script_pools_initialize(void)
{
	g_command_scripts = data_new_inlined("command scripts", 0x28, sizeof(s_cs_datum), 0, g_game_state_allocator);
	g_joint_command_scripts = data_new_inlined("joint command scripts", 10, sizeof(s_joint_cs_datum), 0, g_game_state_allocator);
}

// Allocates a script with default settings and attaches the supplied thread or starts a new one.
// @retail 0x257d80
long command_script_allocate(long script_index, long thread_index)
{
	long cs_index = record_pool_allocate(g_command_scripts);

	if (cs_index != NONE)
	{
		s_cs_datum *cs = cs_get(cs_index);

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
		cs->has_aim_target = false;
		cs->lowers_weapon = false;
		cs->has_look_target = false;
		cs->should_crouch = false;
		cs->has_speed_override = false;
		cs->has_flight_turn_override = false;
		cs->should_boost = false;
		cs->ignores_obstacles = false;
		cs->is_pending_removal = false;
		cs->ends_on_alert = false;
		cs->ends_on_damage = false;
		cs->allows_targeting = false;
		cs->allows_looking = false;
		cs->allows_movement = false;
		cs->allows_vocalizations = false;
		cs->suppresses_vocalizations = false;
		cs->alertness_override = 0;
		cs->has_style_override = false;
		cs->has_pending_animation = false;
		cs->is_throw_prepared = false;
		cs->has_move_goal = false;
		cs->continues_moving = false;
		cs->state = 1;
		cs->joint_index = NONE;
		cs->next_index = NONE;
		cs->crouch_speed = 0.f;
		cs->alert_limit = 10;
		cs->animation_name = NONE;
		cs->animation_mode = NONE;
		cs->unknown9a = NONE;
		command_script_clear_follow_target(cs_index);
	}

	return cs_index;
}

// Allocates an empty joint script and releases it if its shared thread cannot start.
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

// Replaces the actor queue, deferring removal of the old scripts when the actor itself requests the change.
// @retail 0x257ed0
long command_script_replace_queue(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);

	if (g_ai_script_context_actor != NONE && actor_index == ai_index_resolve_actor(g_ai_script_context_actor))
	{
		for (long cs_index = actor->first_cs_index; cs_index != NONE; )
		{
			s_cs_datum *cs = cs_get(cs_index);
			cs->is_pending_removal = true;
			cs_index = cs->next_index;
		}
		return command_script_enqueue(actor_index, script_index, thread_index);
	}

	while (actor->first_cs_index != NONE)
	{
		command_script_unlink(actor_index, actor->first_cs_index);
	}

	long cs_index = command_script_allocate(script_index, thread_index);

	actor->first_cs_index = cs_index;
	actor->current_cs_index = cs_index;
	if (cs_index != NONE)
	{
		command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
	}
	return cs_index;
}

// Puts a new script first and suspends the previous order if it was running.
// @retail 0x257fa0
long command_script_push(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);
	long cs_index = command_script_allocate(script_index, thread_index);

	if (cs_index != NONE)
	{
		s_cs_datum *cs = cs_get(cs_index);

		if (actor->first_cs_index != NONE)
		{
			s_cs_datum *first = cs_get(actor->first_cs_index);
			if (first->state == 0)
			{
				first->state = 3;
			}
		}

		cs->next_index = actor->first_cs_index;
		actor->first_cs_index = cs_index;
		actor->current_cs_index = cs_index;
		command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
	}

	return cs_index;
}

// Adds a script to the end of the queue and makes it current if the queue was empty.
// @retail 0x258040
long command_script_enqueue(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);
	long cs_index = command_script_allocate(script_index, thread_index);

	if (cs_index != NONE)
	{
		long *link = &actor->first_cs_index;

		while (*link != NONE)
		{
			link = &cs_get(*link)->next_index;
		}
		*link = cs_index;

		if (actor->first_cs_index == cs_index)
		{
			actor->current_cs_index = cs_index;
		}
	}

	return cs_index;
}

// Shares one script thread among up to ten actors and makes the first successful participant the leader.
// @retail 0x2580c0
bool joint_command_script_start(short squad_index, short script_index, long *actor_indices, short count)
{
	bool result;
	s_joint_cs_datum *joint;
	bool first;
	s_cs_squad *squad;
	long joint_index = joint_command_script_allocate(script_index);

	if (joint_index != NONE)
	{
		joint = joint_cs_get(joint_index);
		first = true;
		squad = NULL;

		if (squad_index != NONE)
		{
			squad = &((s_cs_squad_scenario_view *)g_scenario)->squads[squad_index];
		}

		joint->participant_count = count > 10 ? (short)10 : count;
		joint->scene_index = squad_index;
		joint->unknown8a = false;
		for (short i = 0; i < joint->participant_count; i++)
		{
			long cs_index = command_script_push(actor_indices[i], script_index, joint->thread_index);

			if (cs_index != NONE)
			{
				s_cs_datum *cs = cs_get(cs_index);

				cs->joint_index = joint_index;
				if (squad)
				{
					cs->suppresses_vocalizations = !TEST_FIELD_BIT(squad->flags.allows_vocalizations);
				}
				if (first)
				{
					first = false;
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

// Moves the script thread to another actor and updates its entry in any joint script.
// @retail 0x258230
bool command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index)
{
	s_cs_datum *new_cs;
	s_cs_datum *cs = cs_get(cs_index);
	long new_cs_index;
	long thread_index = cs->thread_index;

	switch (mode)
	{
	case 0:
		new_cs_index = command_script_replace_queue(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case 1:
		new_cs_index = command_script_push(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case 2:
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

		new_cs->state = 1;
		new_cs->is_joint_follower = cs->is_joint_follower;
		cs->joint_index = NONE;
		cs->thread_index = NONE;
		cs->type = 0x17;
		return true;
	}
	return false;
}

PRIVATE __forceinline s_joint_cs_datum *joint_command_script_get(long arg_0)
{
	return (s_joint_cs_datum *)(g_joint_command_scripts->data + (arg_0 & 0xffff) * sizeof(s_joint_cs_datum));
}

// Gives the selected participant control of the shared thread or ends the group if that script is gone.
// @retail 0x258340
bool joint_command_script_set_leader(short participant_index, long joint_index)
{
	bool local_0 = true;
	long const *local_1 = &joint_index;
	s_joint_cs_datum *joint = joint_command_script_get(*local_1);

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
			goto local_2;
		}

		local_0 = false;
		joint_command_script_destroy(joint_index);
	}

local_2:
	return local_0;
}

// Removes each participant script and releases the shared thread and joint record.
// @retail 0x2583e0
void joint_command_script_destroy(long joint_index)
{
	s_joint_cs_datum *joint = joint_cs_get(joint_index);

	for (short i = 0; i < joint->participant_count; i++)
	{
		if (joint->participants[i].actor_index != NONE)
		{
			long cs_index = joint->participants[i].cs_index;
			s_cs_datum *cs = cs_get(cs_index);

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

// Detaches one actor and marks the other scripts to end, freeing the group if nobody remains.
// @retail 0x258480
void joint_command_script_remove_actor(long joint_index, long actor_index)
{
	long const *local_0 = &joint_index;
	s_joint_cs_datum *joint = joint_cs_get(*local_0);
	byte local_1 = 0;

	for (short i = 0; i < joint->participant_count; i++)
	{
		s_joint_cs_participant *participant = &joint->participants[i];

		if (participant->cs_index != NONE)
		{
			s_cs_datum *cs = cs_get(participant->cs_index);

			if (joint->participants[i].actor_index == actor_index)
			{
				cs->joint_index = NONE;
				joint->participants[i].actor_index = NONE;
				joint->participants[i].cs_index = NONE;
			}
			else if (joint->participants[i].actor_index != NONE)
			{
				local_1 = 1;
				cs->is_pending_removal = (bool)local_1;
			}
		}
	}

	if (!local_1)
	{
		if (joint->thread_index != NONE)
		{
			record_pool_release(g_hs_threads, joint->thread_index);
		}
		record_pool_release(g_joint_command_scripts, joint_index);
	}
}

// Releases the thread or joint membership and removes the script from the actor queue and pool.
// @retail 0x258540
void command_script_unlink(long actor_index, long cs_index)
{
	s_cs_datum *cs = cs_get(cs_index);
	s_actor_cs_view *actor = actor_cs_get(actor_index);

	if (cs->joint_index != NONE)
	{
		joint_command_script_remove_actor(cs->joint_index, actor_index);
	}
	else if (cs->thread_index != NONE)
	{
		record_pool_release(g_hs_threads, cs->thread_index);
	}

	long *link = &actor->first_cs_index;
	while (*link != NONE)
	{
		if (*link == cs_index)
		{
			*link = cs->next_index;
			break;
		}
		link = &cs_get(*link)->next_index;
	}

	if (actor->current_cs_index == cs_index)
	{
		actor->current_cs_index = NONE;
	}
	record_pool_release(g_command_scripts, cs_index);
}

// Removes every command script queued for the actor.
// @retail 0x258600
void command_script_clear_queue(long actor_index)
{
	long cs_index = actor_cs_get(actor_index)->first_cs_index;

	while (cs_index != NONE)
	{
		long next_index = cs_get(cs_index)->next_index;
		command_script_unlink(actor_index, cs_index);
		cs_index = next_index;
	}
}

/* the actor's field the running command script publishes in g_ai_script_context_squad */
struct s_actor_cs_run_view
{
	byte unknown00[0x30];
	long squad_index;
};

inline s_actor_cs_run_view *actor_cs_run_get(long actor_index)
{
	return (s_actor_cs_run_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_cs_view));
}

extern long g_command_script_current_actor_index;
extern long g_command_script_current_index;
long g_ai_script_context_squad;
short hs_thread_run_if_due(long thread_index); /* hs_script_execution.cpp */

/* runs the command script's thread for the actor, again while it ends in
   type 0x16: 0 when it is done, 1 while it sleeps, 2 while it waits, 3 when
   it has no thread */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Runs the thread in the context of its actor and records whether it waits, issues an order or ends.
// @retail 0x258880
short command_script_run_thread(long actor_index, long cs_index)
{
	short result;
	s_cs_datum *cs = cs_get(cs_index);
	s_actor_cs_run_view *actor = actor_cs_run_get(actor_index);

	while (cs->thread_index != NONE)
	{
		if (cs->is_joint_follower)
		{
			cs->state = 1;
			result = 2;
			goto local_9;
		}
		g_ai_script_context_actor = (actor_index & 0xffff) | 0x80000000;
		_ReadWriteBarrier();
		if (actor->squad_index != NONE)
		{
			g_ai_script_context_squad = actor->squad_index & 0xffff;
		}
		else
		{
			g_ai_script_context_squad = 0xc3e703e7;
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
		if (cs->is_joint_follower)
		{
			cs->state = 1;
			result = 2;
			goto local_9;
		}
		if (cs->type != 0x16)
		{
			if (cs->type == 0x17)
			{
				cs->state = 2;
				result = 0;
			}
			else if (result == 2)
			{
				cs->state = 1;
			}
			else if (result == 0)
			{
				cs->state = 2;
			}
			else if (result == 1)
			{
				cs->state = 0;
			}
			goto local_9;
		}
		cs = cs_get(cs_index);
		actor = actor_cs_run_get(actor_index);
	}
	cs->state = 4;
	result = 3;
	goto local_9;
local_9:
	return result;
}
#pragma function(_ReadWriteBarrier)

/* the actor fields the command scripts' update reads */
struct s_actor_cs_update_view
{
	byte unknown000[0x86];
	short alert_state;
	byte unknown088[0x2d8 - 0x88];
	real recent_body_damage;
	real recent_shield_damage;
	byte unknown2e0[0x480 - 0x2e0];
	bool should_stop_moving;
	byte unknown481[0x858 - 0x481];
	long first_cs_index;
	long current_cs_index;
	byte unknown860[0x888 - 0x860];
};

inline s_actor_cs_update_view *actor_cs_update_get(long actor_index)
{
	return (s_actor_cs_update_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_cs_update_view));
}

/* updates the actor's command scripts: runs the first until one blocks */
// @retail 0x258660
void command_script_update_queue(long actor_index)
{
	s_actor_cs_update_view *actor = actor_cs_update_get(actor_index);
	byte again = true;

	while (actor->first_cs_index != NONE && again)
	{
		long cs_index = actor->first_cs_index;
		s_cs_datum *cs;
		byte finish;

		again = false;
		cs = cs_get(cs_index);
		finish = false;
		if (cs->ends_on_alert)
		{
			finish = actor->alert_state >= 2;
		}
		if (!finish && cs->ends_on_damage)
		{
			finish = actor->recent_body_damage > 0.f || actor->recent_shield_damage > 0.f;
		}
		if (!finish && cs->alert_limit < 10)
		{
			finish = actor->alert_state >= cs->alert_limit;
		}
		if (cs->is_pending_removal || finish)
		{
			cs->state = 2;
		}

		switch (cs->state)
		{
		case 4:
			command_script_unlink(actor_index, cs_index);
			actor->current_cs_index = NONE;
			command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
			again = true;
			break;
		case 2:
			if (cs->joint_index != NONE)
			{
				joint_command_script_destroy(cs->joint_index);
			}
			else
			{
				command_script_unlink(actor_index, cs_index);
			}
			actor->current_cs_index = NONE;
			command_script_visit_participants(actor_index, command_script_reset_participant, cs_index);
			again = true;
			break;
		case 1:
			{
				short result = command_script_run_thread(actor_index, cs_index);

				if (result == 1)
				{
					short next = command_script_visit_participants(actor_index, command_script_start_order, cs_index);

					if (next == 0)
					{
						actor->current_cs_index = cs_index;
						break;
					}
					if (next == 2)
					{
						again = true;
						cs->state = 1;
					}
					else
					{
						again = true;
						cs->state = 2;
					}
				}
				else if (result == 0 || result == 3)
				{
					again = true;
				}
				if (!cs->continues_moving)
				{
					actor->current_cs_index = NONE;
				}
			}
			break;
		case 0:
		case 3:
			actor->current_cs_index = cs_index;
			break;
		}
	}
	if (actor->first_cs_index != NONE)
	{
		s_cs_datum *cs = cs_get(actor->first_cs_index);

		if (!cs->allows_targeting)
		{
			actor_change_combat_focus(NONE, actor_index);
		}
		if (cs->state == 1 && !cs->allows_movement && !cs->continues_moving)
		{
			actor->should_stop_moving = true;
		}
	}
}

long g_command_script_behavior_result;
long g_command_script_behavior_parameters;

/* runs the command script through its states for the actor: 1 when it is
   done, 2 when it has no thread; 0 with *result 2 while it waits */
// @retail 0x258a00
short command_script_step_behavior(long actor_index, long unknown, long cs_index, short *result)
{
	short local_0 = 0;
	s_cs_datum *cs = cs_get(cs_index);

	g_command_script_behavior_result = (long)result;
	g_command_script_behavior_parameters = unknown;
	if (cs->is_pending_removal)
	{
		cs->state = 2;
	}
	for (;;)
	{
		short status;

		if (cs->state == 0)
		{
			status = command_script_visit_participants(actor_index, command_script_update_order, cs_index);
			if (status == 1)
			{
				command_script_visit_participants(actor_index, command_script_stop_order, cs_index);
				cs->state = 1;
			}
			else if (status == 2)
			{
				cs->state = 1;
			}
			else
			{
				return status;
			}
		}
		else if (cs->state == 3)
		{
			cs->state = command_script_visit_participants(actor_index, command_script_start_order, cs_index) == 2;
		}
		else if (cs->state == 1)
		{
			status = command_script_run_thread(actor_index, cs_index);
			if (status == 2)
			{
				*result = 2;
				local_0 = 0;
				goto local_1;
			}
			if (status == 0)
			{
				local_0 = 1;
				goto local_1;
			}
			if (status == 1)
			{
				if (command_script_visit_participants(actor_index, command_script_start_order, cs_index) == 2)
				{
					cs->state = 1;
				}
			}
			else if (status == 3)
			{
				local_0 = 2;
				goto local_1;
			}
		}
		else
		{
			return (cs->state != 2) + 1;
		}
	}
local_1:
	return local_0;
}

/* a command script's facing (mode at +8, the direction at +0xc) */
struct s_cs_facing
{
	byte unknown00[8];
	short mode;
	byte unknown0a[2];
	vector3f direction;
};

/* the actor's unit forward at +0x290 */
struct s_actor_cs_facing_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x290 - 0x1c];
	vector3f forward;
	byte unknown29c[0x888 - 0x29c];
};

/* the object's up vector at +0x7c */
struct s_cs_facing_object
{
	byte unknown00[0x7c];
	vector3f up;
};

struct s_cs_facing_object_header
{
	byte unknown0[8];
	s_cs_facing_object *object;
};

void object_get_facing_vector(long object_index, vector3f *forward); /* creature_object_type.cpp */

static inline void cs_cross_product3d(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

PRIVATE __forceinline void command_script_negate_vector(vector3f const *arg_0, vector3f *arg_1)
{
	arg_1->i = 0.f - arg_0->i;
	arg_1->j = 0.f - arg_0->j;
	arg_1->k = 0.f - arg_0->k;
}

/* sets the facing from the object's forward: along it (0), against it (1),
   or to its side (2, 3 the other side) */
PRIVATE __forceinline void command_script_cross_product(vector3f const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	vector3f const &first = *arg_0;
	arg_2->i = arg_1->k * first.j;
	arg_2->i -= first.k * arg_1->j;
	arg_2->j = arg_1->i * first.k;
	arg_2->j -= first.i * arg_1->k;
	arg_2->k = arg_1->j * first.i;
	arg_2->k -= first.j * arg_1->i;
}

// Sets the direction to face along, against or to either side of the forward vector.
// @retail 0x25a130
void command_script_update_facing(long actor_index, long object_index, s_cs_facing *facing)
{
	s_actor_cs_facing_view *actor = (s_actor_cs_facing_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_cs_facing_view));
	vector3f forward;

	if (object_index == actor->unit_index)
	{
		forward = actor->forward;
	}
	else
	{
		object_get_facing_vector(object_index, &forward);
	}

	short mode = facing->mode;

	switch (mode)
	{
	case 0:
		facing->direction = forward;
		break;
	case 1:
		command_script_negate_vector(&forward, &facing->direction);
		break;
	case 2:
	case 3:
		{
			vector3f side;

			command_script_cross_product(g_real_math_up3d, &forward, &side);
			if (vector3f_normalize_get_length(&side) == 0.f)
			{
				s_cs_facing_object *object = ((s_cs_facing_object_header *)g_object_headers->data)[object_index & 0xffff].object;

				cs_cross_product3d(&object->up, &forward, &side);
				if (vector3f_normalize_get_length(&side) == 0.f)
				{
					side = *g_real_math_forward3d;
				}
			}
			if (mode == 2)
			{
				facing->direction = side;
			}
			else
			{
				command_script_negate_vector(&side, &facing->direction);
			}
		}
		break;
	}
}

// Stops the current order on each participant and marks it for restart when the script resumes.
// @retail 0x258b20
void command_script_suspend(long index, long actor_index)
{
	s_cs_datum *cs = cs_get(index);

	command_script_visit_participants(actor_index, command_script_stop_order, index);
	cs->state = 3;
}

// Clears the timers, flags and movement state for one actor or swarm creature.
// @retail 0x258cc0
short __stdcall command_script_reset_participant(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	memset(state, 0, sizeof(s_cs_state));
	state->order_result = 0;
	return 0;
}

// Cancels a pending or active follow order and clears its object, look and aim settings.
// @retail 0x259e70
void command_script_clear_follow_target(long cs_index)
{
	s_cs_datum *cs = cs_get(cs_index);

	if (cs->is_follow_pending || cs->follow_target_index != NONE)
	{
		cs->is_follow_pending = false;
		cs->follow_target_index = NONE;
		cs->has_reached_target = false;
		cs->has_look_target = false;
		cs->has_aim_target = false;
	}
}

/* the point a command script reference names: the set in the high word, the
   point in the low word */
#define cs_point_get(reference) \
	(&((s_cs_scenario_view *)g_scenario)->script_data->point_sets[((reference) >> 16) & 0xffff].points[(reference) & 0xffff])

/* the point set a command script reference's high word names */
#define cs_point_set_get(set_index) \
	(&((s_cs_scenario_view *)g_scenario)->script_data->point_sets[(set_index)])

// Sets a movement goal from a script point and optionally derives a facing direction from a second point.
// @retail 0x259ec0
bool command_script_set_move_goal(long actor_index, long cs_index)
{
	s_record_pool *local_1 = g_command_scripts;
	s_record_pool *local_2 = g_actors;
	s_actor_view *actor = (s_actor_view *)(local_2->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	s_cs_datum *cs = (s_cs_datum *)(local_1->data + (cs_index & 0xffff) * sizeof(s_cs_datum));
	volatile bool result = true;
	s_cs_point *point = cs_point_get(cs->reference);

	if (actor->unit_index == NONE)
	{
		return result;
	}

	bool exact = cs->type == 2 || cs->type == 16;

	((s_actor_cs_move_view *)actor)->ignores_obstacles = cs->ignores_obstacles;
	switch (cs->type)
	{
	case 15:
	case 16:
	case 17:
		{
			bool local_0 = actor_set_point_goal(actor_index, &point->point, NONE, actor->unit_index, exact);
			result = local_0;
			if (!local_0)
			{
				return result;
			}
		}
		actor->arrival_radius_override = cs->primary_argument;
		break;
	case 1:
	case 2:
	case 3:
	case 19:
		if (point->sector_index != NONE)
		{
			exact |= cs->primary_argument != 0.f;
			{
				bool local_0 = actor_set_point_goal(actor_index, &point->point, point->sector_index, NONE, exact);
				result = local_0;
				if (!local_0)
				{
					return result;
				}
			}
			if (exact)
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

	if (cs->type == 17 || cs->type == 3)
	{
		vector3f *facing = &((s_actor_cs_move_view *)actor)->goal_facing;

		path_point_vector_between(&point->point, &cs_point_get(cs->second_reference)->point, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->has_facing_override = true;
		}
	}
	else if (cs->type == 2)
	{
		vector3f *facing = &((s_actor_cs_move_view *)actor)->goal_facing;

		path_point_vector_between(&point->point, &cs_point_get(cs->second_reference)->point, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->has_pass_direction = true;
		}
	}
	return result;
}

// Clears references to the removed object from the look, aim and follow targets of every queued script.
// @retail 0x25aa10
void command_script_forget_object(long actor_index, long object_index)
{
	long cs_index = actor_cs_get(actor_index)->first_cs_index;

	while (cs_index != NONE)
	{
		s_cs_datum *cs = cs_get(cs_index);

		if (cs->has_aim_target && cs->aim_target_type == 1 && cs->aim_target_index == object_index)
		{
			cs->has_aim_target = false;
			cs->aim_target_index = NONE;
		}
		if (cs->has_look_target && cs->look_target_type == 1 && cs->look_target_index == object_index)
		{
			cs->has_look_target = false;
			cs->look_target_index = NONE;
		}
		if (cs->follow_target_index == object_index)
		{
			command_script_clear_follow_target(cs_index);
		}
		cs_index = cs->next_index;
	}
}

// Returns the positive crouch speed override if the actor has an active script that supplies one.
// @retail 0x25aad0
bool command_script_get_crouch_speed(long actor_index, real *value)
{
	s_actor_view *actor = actor_get(actor_index);
	long cs_index = ((s_actor_cs_view *)actor)->first_cs_index;
	bool result = false;

	if (cs_index != NONE && !actor->is_swarm)
	{
		s_cs_datum *cs = cs_get(cs_index);

		if ((cs->state == 0 || cs->state == 1) && cs->crouch_speed > 0.f)
		{
			*value = cs->crouch_speed;
			result = true;
		}
	}
	return result;
}

// Checks that both the point set and the point within it exist in the scenario.
// @retail 0x25ab50
bool command_script_point_is_valid(long reference)
{
	bool result = false;

	if (reference != NONE)
	{
		s_cs_scenario_view *scenario = (s_cs_scenario_view *)g_scenario;

		if (scenario->script_data_count > 0)
		{
			long set_index = (reference >> 16) & 0xffff;

			if (set_index >= 0 && set_index < scenario->script_data->point_set_count)
			{
				long point_index = reference & 0xffff;

				if (point_index >= 0 && point_index < cs_point_set_get(set_index)->point_count)
					result = true;
			}
		}
	}
	return result;
}

inline real path_point_world_distance_squared(s_path_node_position const *arg_0, point3f const *arg_1);
real normalize2d(point2f *v);
bool actor_has_uninterruptible_animation(long actor_index);
bool actor_request_animation(long actor_index, long animation, long const *target);
bool actor_has_arrived(long index);
bool actor_has_failed_to_arrive(long index);
long unit_action_get_grenade_state(long unit_index);
bool recorded_animation_playing(long object_index);
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *arg_0, long arg_4, long arg_1, long arg_2, bool arg_3);
struct s_slot_82;
void actor_deployment_set_script_point(s_slot_82 *state, long reference);
extern vector2f *g_real_math_unit_i2d;

struct s_command_script_follow_view
{
	byte field_0[0xb4];
	real stop_radius_squared;
	real acquisition_radius_squared;
	real follow_radius_squared;
	s_path_node_position follow_origin;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void ai_object_get_position(long object_index, point3f *position);
bool actor_is_following_path(long index);
void actor_reset_movement_goal(long index);
void actor_set_boost(long actor_index, bool value);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);
point3f *object_get_world_position(long object_index, point3f *result);

// Applies the active script settings for aiming, looking, firing, movement and following an object.
// @retail 0x25a380
void command_script_apply_controls(long arg_0)
{
	s_actor_view *local_0 = actor_get(arg_0);
	long local_1 = ((s_actor_cs_view *)local_0)->first_cs_index;
	if (local_1 == NONE)
	{
		return;
	}
	s_cs_datum *local_2 = cs_get(local_1);
	if (local_2->state != 0 && local_2->state != 1)
	{
		return;
	}
	if (local_2->is_firing)
	{
		local_0->wants_to_fire = true;
		local_0->wants_weapon_raised = true;
		local_0->wants_weapon_lowered = false;
	}
	else if (local_2->has_look_target)
	{
		if (!local_2->lowers_weapon)
		{
			local_0->wants_weapon_raised = true;
			local_0->wants_weapon_lowered = false;
		}
		else
		{
			local_0->wants_weapon_raised = false;
			local_0->wants_weapon_lowered = true;
		}
	}
	else if (!local_2->allows_targeting)
	{
		local_0->wants_weapon_raised = false;
		local_0->wants_weapon_lowered = true;
	}
	if (local_2->has_aim_target)
	{
		bool target_set = false;
		switch (local_2->aim_target_type)
		{
		case 1:
			local_0->looking_mode = 2;
			local_0->looking_direction_type = 6;
			local_0->looking_target.object_index = local_2->aim_target_index;
			target_set = true;
			break;
		case 2:
			if (command_script_point_is_valid(local_2->aim_target_index))
			{
				point3f local_3;
				path_point_get_world_position(&cs_point_get(local_2->aim_target_index)->point, &local_3);
				local_0->looking_direction_type = 3;
				local_0->looking_target.point = local_3;
				local_0->looking_mode = 2;
				target_set = true;
			}
			break;
		}
		if (!target_set)
		{
			local_0->looking_target.vector = local_0->forward;
			local_0->looking_direction_type = 4;
			local_0->looking_mode = 2;
		}
		local_0->unknown444 = NONE;
	}
	else if (local_2->state == 1 && !local_2->allows_looking && !local_2->has_look_target)
	{
		local_0->looking_target.vector = local_0->forward;
		local_0->looking_direction_type = 4;
		local_0->looking_mode = 2;
		local_0->unknown444 = NONE;
	}
	if (local_2->has_look_target)
	{
		s_path_node_position local_4;
		bool local_5 = false;
		switch (local_2->look_target_type)
		{
		case 2:
			if (command_script_point_is_valid(local_2->look_target_index))
			{
				s_cs_point *local_6 = cs_point_get(local_2->look_target_index);
				point3f local_7;
				path_point_get_world_position(&local_6->point, &local_7);
				local_0->aiming_mode = 3;
				local_0->aiming_direction_type = 3;
				local_0->aiming_target.point = local_7;
				local_4 = local_6->point;
				local_5 = true;
			}
			break;
		case 1:
			if (object_try_get(local_2->look_target_index, (dword)NONE))
			{
				local_0->aiming_mode = 3;
				local_0->aiming_direction_type = 6;
				local_0->aiming_target.object_index = local_2->look_target_index;
				ai_object_get_position(local_2->look_target_index, &local_4.point);
				local_4.output_index = NONE;
				local_5 = true;
			}
			break;
		}
		if (local_5)
		{
			if (local_2->is_firing)
			{
				local_0->has_point_target = true;
				local_0->unknown490_point = local_4;
				local_0->ignores_visibility = true;
				local_0->firing_override_flags[2] = true;
			}
		}
		else
		{
			local_0->aiming_mode = 3;
			local_0->aiming_direction_type = 4;
			local_0->aiming_target.vector = local_0->forward;
		}
		local_0->requests_precise_facing = *(bool *)&local_2->should_face_target;
	}
	else if (local_2->state == 1 && !local_2->allows_looking)
	{
		local_0->aiming_mode = 3;
		local_0->aiming_direction_type = 4;
		local_0->aiming_target.vector = local_0->forward;
	}
	else if (local_2->allows_targeting)
	{
		if (local_2->is_firing)
		{
			local_0->aiming_mode = 3;
			local_0->aiming_direction_type = 2;
		}
		else
		{
			local_0->aiming_mode = 2;
			local_0->aiming_direction_type = 2;
		}
	}
	((s_actor_cs_move_view *)local_0)->ignores_obstacles = local_2->ignores_obstacles;
	if (local_2->continues_moving)
	{
		if (actor_is_following_path(arg_0) || (actor_get(arg_0)->route_status == 3 && !local_2->retries_failed_paths))
		{
			local_2->continues_moving = true;
		}
		else
		{
			local_2->continues_moving = false;
		}
	}
	if (local_2->state == 1 && !local_2->allows_movement && !local_2->continues_moving)
	{
		local_0->should_stop_moving = true;
	}
	if (local_2->should_boost)
	{
		actor_set_boost(arg_0, true);
	}
	if (!local_2->is_follow_pending && local_2->follow_target_index != NONE)
	{
		s_command_script_follow_view *local_8 = (s_command_script_follow_view *)local_2;
		point3f local_9;
		vector3f local_10;
		object_get_world_position(local_2->follow_target_index, &local_9);
		vector3d_from_points3d(&local_0->position, &local_9, &local_10);
		if (local_8->stop_radius_squared > length_sq3f(&local_10))
		{
			if (actor_is_following_path(arg_0))
			{
				actor_reset_movement_goal(arg_0);
			}
			if (!local_2->has_reached_target)
			{
				actor_update_path_location(arg_0);
				local_8->follow_origin = local_0->location.point;
				local_2->has_reached_target = true;
			}
		}
		else
		{
			real local_11 = local_2->has_reached_target ? local_8->follow_radius_squared : local_8->acquisition_radius_squared;
			point3f local_12;
			vector3f local_13;
			path_point_get_world_position(&local_8->follow_origin, &local_12);
			vector3d_from_points3d(&local_12, &local_9, &local_13);
			if (!(length_sq3f(&local_13) > local_11) && local_0->can_update_path)
			{
				long local_14;
				s_path_node_position local_15; /* path_find_root_ground_point fills only the point */
				path_find_root_ground_point(local_2->follow_target_index, &local_14, (s_location_view *)&local_15);
				if (actor_set_point_goal(arg_0, &local_15, local_14, local_2->follow_target_index, false) && local_8->stop_radius_squared > 0.f)
				{
					local_0->arrival_radius_override = (real)sqrt(local_8->stop_radius_squared) * 0.75f;
				}
			}
		}
		actor_behavior_queue_request(arg_0, 3, 1, 3, 1, 0x2f, 3);
		local_0->should_stop_moving = false;
	}
	if (local_2->suppresses_vocalizations)
	{
		long local_17 = real_to_long(g_game_time_globals->ticks_per_second * 2.f);
		if ((short)local_17 > g_ai_shared_state->vocalization_silence_ticks)
		{
			g_ai_shared_state->vocalization_silence_ticks = (short)local_17;
		}
	}
	if (local_2->has_flight_turn_override)
	{
		*(real *)&local_0->steering_overrides[4] = *(real *)&local_2->flight_turn_scale[3];
	}
	else
	{
		*(real *)&local_0->steering_overrides[4] = 0.f;
	}
	if (local_2->has_speed_override)
	{
		local_0->speed_scale = *(real *)&local_2->speed_override[3];
	}
	else
	{
		local_0->speed_scale = 0.f;
	}
	if (local_2->animation_mode != NONE)
	{
		local_0->requested_animation_mode = local_2->animation_mode;
	}
	local_0->should_crouch_at_rest = local_2->should_crouch;
	local_0->should_crouch_while_moving = local_2->should_crouch;
}

struct s_command_script_order_state
{
	short remaining_ticks;
	byte field_2;
	byte action_flags;
	short field_4;
	byte field_6[2];
	short facing_mode_or_ticks;
	byte field_a[2];
	vector3f direction;
	point3f origin;
};

struct s_named_entry_owner;
short named_entry_find(s_named_entry_owner const *owner, char const *name);
void *actor_get_current_grenade_settings(long actor_index);
short unit_give_grenades(long unit_index, short grenade_type, short delta);
bool recorded_animation_start(long unit_index, short recording_index, long flags);
void object_wake_with_parents(long object_index);

// The command fields are read through `command` and the two reference validations through the datum
// itself: retail reloads the reference after each validation call instead of keeping it across.
// HELD (needs the owner's OK): the datum's command fields as one `s_cs_order command;` member read as
// `cs->command.x` everywhere (no union) also matches, but renames five field reads in command_script_run_thread (same code).
// @retail 0x258cf0
short __stdcall command_script_start_order(long arg_0, long arg_1, s_cs_state *arg_2, long arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_cs_datum *local_1 = cs_get(arg_3);
	s_command_script_order_state *local_2 = (s_command_script_order_state *)arg_2;
	s_cs_order const *command = &local_1->command;
	bool success = false;
	bool allowed = true;
	long perception_index = ((s_handler_actor_view *)local_0)->perception_index;
	if (perception_index != NONE)
	{
		switch (command->type)
		{
		case 1: case 4: break;
		default: allowed = false; break;
		}
	}
	if (allowed)
	{
		switch (command->type)
		{
		case 1: case 2: case 3: case 4: case 6: case 7: case 8: case 9:
		case 14: case 15: case 16: case 17: case 18: case 19: case 21:
			command_script_clear_follow_target(arg_3);
			break;
		}
		switch (command->type)
		{
		case 0:
			local_2->remaining_ticks = (short)command->primary_argument;
			success = true;
			break;
		case 17:
			if (!command_script_point_is_valid(local_1->command.second_reference))
			{
				break;
			}
		case 15:
		case 16:
			if (!command_script_point_is_valid(local_1->command.reference))
			{
				break;
			}
			{
				success = command_script_set_move_goal(arg_0, arg_3);
				if (success)
				{
					local_1->has_move_goal = true;
				}
				else if (local_1->retries_failed_paths)
				{
					local_1->has_move_goal = false;
					success = true;
				}
				break;
			}
		case 3:
			local_2->remaining_ticks = 0;
		case 2:
			if (!command_script_point_is_valid(local_1->command.second_reference))
			{
				break;
			}
		case 1:
		case 19:
			if (!command_script_point_is_valid(local_1->command.reference))
			{
				break;
			}
			if (local_0->unit_index != NONE)
			{
				success = command_script_set_move_goal(arg_0, arg_3);
				if (success)
				{
					local_1->has_move_goal = true;
				}
				else if (local_1->retries_failed_paths)
				{
					local_1->has_move_goal = false;
					success = true;
				}
				break;
			}
			*(s_path_node_position *)((byte *)local_2 + 8) = cs_point_get(command->reference)->point;
			local_2->action_flags |= 0x40;
			success = true;
			break;
		case 4:
			{
				object_get_world_position(arg_1, &local_2->origin);
				real local_5 = command->secondary_argument * 0.01745329238474369f;
				local_2->direction.k = 0.f;
				local_2->direction.i = (real)cos(local_5);
				local_2->direction.j = (real)sin(local_5);
				short local_6 = command->selector;
				if (local_6 >= 0 && local_6 <= 3)
				{
					local_2->facing_mode_or_ticks = local_6;
				}
				else
				{
					local_2->facing_mode_or_ticks = NONE;
				}
				if (local_0->unit_index == arg_1)
				{
					actor_reset_movement_goal(arg_0);
				}
				local_2->action_flags = (local_2->action_flags & ~2) | 1;
				success = true;
				break;
			}
		case 7:
			{
				if (arg_1 == local_0->unit_index && local_0->vehicle_index != NONE)
				{
					break;
				}
				local_2->action_flags = (local_2->action_flags & ~0x18) | 4;
				bool local_7;
				if (arg_1 == local_0->unit_index)
				{
					local_7 = local_0->is_moving && *(short *)((byte *)local_0 + 0x5d6) == 0;
				}
				else
				{
					s_slot_object_view *local_8 = object_get(arg_1);
					local_7 = local_8->parent_index == NONE && dot3f(&local_8->velocity, &local_8->forward) > 2.f;
				}
				long local_9;
				if (local_7)
				{
					local_9 = 0;
				}
				else
				{
					local_9 = real_to_long(g_game_time_globals->ticks_per_second * 0.33f);
				}
				local_2->facing_mode_or_ticks = (short)local_9;
				local_2->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
				local_2->direction.i = (real)cos(command->primary_argument * 0.01745329238474369f) * command->secondary_argument;
				local_2->direction.j = (real)sin(command->primary_argument * 0.01745329238474369f) * command->secondary_argument;
				success = true;
				break;
			}
		case 8:
			{
				if (arg_1 == local_0->unit_index && local_0->vehicle_index != NONE)
				{
					break;
				}
				local_2->action_flags = (local_2->action_flags & ~8) | 0x14;
				local_2->facing_mode_or_ticks = 0;
				local_2->direction.i = command->primary_argument;
				local_2->direction.j = command->secondary_argument;
				local_2->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
				success = true;
				break;
			}
		case 10:
			local_1->has_pending_animation = false;
			switch (command->selector)
			{
			case 0: local_1->has_pending_animation = true; local_1->animation_name = 0x700002c; break;
			case 1: local_1->has_pending_animation = true; local_1->animation_name = 0xe00002a; break;
			case 2: local_1->has_pending_animation = true; local_1->animation_name = 0xd00002b; break;
			case 3: local_1->has_pending_animation = true; local_1->animation_name = 0xa00002d; break;
			case 4: local_1->has_pending_animation = true; local_1->animation_name = 0xb00002e; break;
			case 5: local_1->has_pending_animation = true; local_1->animation_name = 0xa000010; break;
			case 6: local_1->has_pending_animation = true; local_1->animation_name = 0x9000011; break;
			case 7: local_1->has_pending_animation = true; local_1->animation_name = 0x9000012; break;
			case 8: local_1->has_pending_animation = true; local_1->animation_name = 0xa000013; break;
			case 9: case 10: local_1->animation_name = NONE; local_1->has_pending_animation = true; break;
			}
			success = local_1->has_pending_animation;
			break;
		case 5:
			{
				byte *local_14 = (byte *)actor_get_current_grenade_settings(arg_0);
				if (!local_14 || !command_script_point_is_valid(local_1->command.reference))
				{
					break;
				}
				s_cs_point *local_15 = cs_point_get(command->reference);
				unit_give_grenades(local_0->unit_index, *(short *)(local_14 + 4), 1);
				local_1->is_throw_prepared = false;
				*(s_path_node_position *)local_1->grenade_target = local_15->point;
				local_1->unknown9a = 0;
				short local_16 = command->selector;
				if (local_16 >= 0 && local_16 < 3)
				{
					local_1->unknown9a = local_16;
				}
				local_2->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
				success = true;
				break;
			}
		case 9:
			{
				long local_19 = command->reference;
				if (local_19 < 0 || local_19 >= *(long *)((byte *)g_scenario + 0x198))
				{
					break;
				}
				short local_21 = named_entry_find((s_named_entry_owner *)g_scenario,
					*(char **)((byte *)g_scenario + 0x19c) + local_19 * 0x28);
				if (local_21 == NONE)
				{
					break;
				}
				success = recorded_animation_start(arg_1, local_21, 0);
				break;
			}
		case 13:
			{
				s_slot_object_view *local_object = object_get(arg_1);
				if (command->selector == 1)
				{
					((s_swarm_object *)local_object)->is_silent_kill_pending = true;
				}
				else
				{
					((s_swarm_object *)local_object)->is_kill_pending = true;
				}
				object_wake_with_parents(arg_1);
				success = true;
				break;
			}
		case 20:
			actor_update_path_location(arg_0);
			local_1->has_reached_target = false;
			((s_command_script_follow_view *)local_1)->follow_origin = local_0->location.point;
			local_1->is_follow_pending = true;
			actor_reset_movement_goal(arg_0);
			success = true;
			break;
		case 6:
			success = true;
			break;
		case 12:
			success = true;
			break;
		case 14:
			success = true;
			break;
		case 18:
			success = true;
			break;
		case 21:
			success = true;
			break;
		}
	}
	if (success)
	{
		return 0;
	}
	return 2;
}

// Counts down the three behavior request timers and clears each request that expires.
// @retail 0x25aba0
void actor_behavior_tick_requests(long actor_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);

	actor->has_pending_impulse = false;
	short *local_0 = &actor->entries[0].timer;
	long local_1 = 3;
	do
	{
		if (local_0[-4] != NONE)
		{
			(*local_0)--;
			if (*local_0 <= 0)
			{
				local_0[-4] = NONE;
				local_0[-2] = NONE;
				local_0[-1] = NONE;
				local_0[1] = 0;
			}
		}
		local_0 += 6;
	}
	while (--local_1);
}

/* swarm_creature_iterator_next, inlined; this copy reads the next creature
   before it records the current one, which keeps the current index in ebx
   and the actor index in ebp as retail does (with the shared one,
   command_script_visit_participants takes the actor index in ebx and its callers stop
   matching) */
__forceinline s_handler_object_view *cs_creature_iterator_next(s_ai_object_iterator *iterator)
{
	s_handler_object_view *object = NULL;

	if (iterator->next_index != NONE)
	{
		s_object_ai_data *creature;

		object = handler_object_get(iterator->next_index);
		iterator->index = iterator->next_index;
		if (!object->creature_controller_type)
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

/* runs a command script step on an actor, or on each creature of its
   perception; with creatures, the result is 0 unless at least 80% of them
   finished or failed, then 2 when more finished than failed, else 1 */
// @retail 0x258b60
short command_script_visit_participants(long actor_index, cs_iterate_proc proc, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 2;

	if (actor->is_swarm)
	{
		long perception_index = ((s_handler_actor_view *)actor)->perception_index;
		if (perception_index != NONE)
		{
			short succeeded = 0;
			short failed = 0;
			short count = 0;
			s_ai_object_iterator iterator;
			s_handler_object_view *object;

			iterator.next_index = perception_get(perception_index)->object_index;
			while ((object = cs_creature_iterator_next(&iterator)) != NULL)
			{
				byte *data;
				if (!object->creature_controller_type)
				{
					data = (byte *)object + object->ai_offset;
				}
				else
				{
					data = NULL;
				}
				if (data != NULL)
				{
					short outcome = proc(actor_index, iterator.index, (s_cs_state *)(data + 0x28), cs_index);
					*(short *)(data + 0x2c) = outcome;
					if (outcome == 2)
					{
						succeeded++;
					}
					else if (outcome == 1)
					{
						failed++;
					}
					count++;
				}
			}

			if ((real)(failed + succeeded) >= (real)count * 0.8f)
			{
				result = (succeeded > failed) + 1;
			}
			else
			{
				result = 0;
			}
		}
	}
	else
	{
		result = proc(actor_index, actor->unit_index, (s_cs_state *)((byte *)actor + 0x864), cs_index);
		*(short *)((byte *)actor + 0x868) = result;
	}
	return result;
}

// Stops scripted movement or clears the flags for the action that just ended or was interrupted.
// @retail 0x259d90
short __stdcall command_script_stop_order(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);

	switch (cs_get(cs_index)->type)
	{
	case 1:
	case 2:
	case 3:
	case 15:
	case 16:
	case 17:
		if (actor->unit_index != NONE)
		{
			actor_hold_position(actor_index);
			return 1;
		}
		state->action_flags &= ~0x40;
		break;
	case 4:
		state->action_flags &= ~1;
		state->facing_mode_or_ticks = NONE;
		break;
	case 7:
	case 8:
		state->action_flags &= ~4;
		state->facing_mode_or_ticks = 0;
		break;
	case 6:
	case 14:
	case 18:
		state->action_flags &= ~0x20;
		break;
	}
	return 1;
}

static inline real distance_squared(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

// Advances one participant action, updates controls and timers and reports when the order is complete.
// @retail 0x259430
short __stdcall command_script_update_order(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_cs_datum *cs = cs_get(cs_index);
	bool done = true;
	short result = 0;

	switch (cs->type)
	{
	case 1:
		if (*(long *)actor->perception_index != NONE)
		{
			point3f position;

			object_get_world_position(object_index, &position);
			if (path_point_world_distance_squared((s_path_node_position *)&state->facing_mode_or_ticks, &position) > 1.f)
				done = false;
			break;
		}
	case 2:
	case 3:
	case 15:
	case 16:
	case 17:
	case 19:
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
			if (actor_has_arrived(actor_index) || (actor_has_failed_to_arrive(actor_index) && !cs->retries_failed_paths) || cs->type == 19)
			{
				bool turning = false;

				if (actor->has_facing_override && actor->steering_mode == 0)
				{
					vector2f facing = *(vector2f *)&actor->goal_facing;

					turning = normalize2d((point2f *)&facing) > 0.f && dot_product2d((vector2f *)&actor->forward, &facing) < 0.984f;
				}
				if (turning)
				{
					actor->aiming_mode = 3;
					actor->aiming_direction_type = 4;
					actor->aiming_target.vector = actor->goal_facing;
					actor->requests_precise_facing = true;
				}
				else
				{
					if (cs->type == 19)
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
	case 4:
		{
			point3f position;
			vector3f offset;

			object_get_world_position(object_index, &position);
			vector3d_from_points3d(&state->origin, &position, &offset);
			done = dot3f(&state->direction, &offset) > cs->primary_argument;
		}
		break;
	case 7:
	case 8:
		if (state->action_flags & 4)
		{
			bool stopped = object_index == actor->unit_index ? actor->is_airborne : true;

			if (state->action_flags & 8 && stopped)
				state->ticks = 0;
			done = state->ticks == 0;
		}
		break;
	case 0:
		done = state->ticks == 0;
		break;
	case 5:
		if (object_index == actor->unit_index)
		{
			if (cs->is_throw_prepared)
				state->ticks = unit_action_get_grenade_state(object_index) == 0 ? 0 : g_game_time_globals->ticks_per_second;
			else if (!unit_animation_blocks_new_action(object_index))
			{
				if (actor_prepare_grenade_throw((s_path_node_position *)cs->grenade_target, actor_index, NONE, NONE, false))
					cs->is_throw_prepared = true;
			}
			done = state->ticks == 0;
		}
		break;
	case 9:
		if (actor->unit_index == object_index)
			done = !recorded_animation_playing(object_index);
		break;
	case 10:
		done = !cs->has_pending_animation;
		break;
	case 12:
		switch (cs->command.selector)
		{
		case 0:
			done = actor->alert_state > 1;
			break;
		case 1:
			done = actor->alert_state >= 7;
			break;
		case 2:
			if (state->wait_flags & 8)
			{
				state->wait_flags &= ~0x18;
			}
			else
			{
				state->wait_flags |= 0x10;
				done = false;
			}
			break;
		}
		break;
	case 11:
		if (actor->unit_index == object_index)
		{
			byte *unit = (byte *)object_get(object_index);

			done = *(short *)(unit + *(short *)(unit + 0x342) + 0xc) != 14;
		}
		break;
	case 6:
		if (!(state->action_flags & 0x20) && object_index == actor->unit_index)
		{
			long vehicle_index = cs->reference;
			s_cs_slot_4c *slot = (s_cs_slot_4c *)g_command_script_behavior_parameters;

			slot->seat_index = NONE;
			slot->vehicle_index = vehicle_index;
			slot->near_radius = 1000.f;
			slot->far_radius = 1000.f;
			slot->flags |= 0x29;
			((s_cs_slot_4c *)g_command_script_behavior_parameters)->flags |= 0x48;
			state->action_flags |= 0x20;
			*(short *)g_command_script_behavior_result = 0x4c;
			done = false;
		}
		break;
	case 18:
		if (!(state->action_flags & 0x20))
		{
			long first = cs->reference;

			if (command_script_point_is_valid(first))
			{
				long second = cs->second_reference;

				if (command_script_point_is_valid(second))
				{
					short selector = cs->command.selector;
					long value = *(long *)&cs->primary_argument;
					s_cs_slot_7e *slot = (s_cs_slot_7e *)g_command_script_behavior_parameters;

					slot->formation_mode = selector;
					slot->group_index = value;
					slot->uses_script_points = true;
					slot->start_point_index = first;
					slot->end_point_index = second;
					state->action_flags |= 0x20;
					*(short *)g_command_script_behavior_result = 0x7e;
					done = false;
				}
			}
		}
		break;
	case 21:
		if (!(state->action_flags & 0x20))
		{
			if (command_script_point_is_valid(cs->reference))
			{
				actor_deployment_set_script_point((s_slot_82 *)g_command_script_behavior_parameters, cs->reference);
				state->action_flags |= 0x20;
				*(short *)g_command_script_behavior_result = 0x82;
				done = false;
			}
		}
		break;
	case 14:
		if (!(state->action_flags & 0x20))
		{
			state->action_flags |= 0x20;
			*(short *)g_command_script_behavior_result = cs->command.selector;
			done = false;
		}
		break;
	case 20:
		if (cs->is_follow_pending)
		{
			if (cs->follow_target_index == NONE)
			{
				real nearest = cs->acquisition_radius_squared;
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
						real distance = distance_squared(&position, &actor->position);
						if (distance < nearest)
						{
							cs->is_follow_pending = false;
							cs->follow_target_index = player->unit_index;
							nearest = distance;
						}
					}
				}
				if (cs->follow_target_index != NONE)
				{
					cs->has_look_target = true;
					cs->look_target_type = 1;
					cs->look_target_index = cs->follow_target_index;
					cs->has_aim_target = true;
					cs->aim_target_type = 1;
					cs->aim_target_index = cs->follow_target_index;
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
	if (done)
		result = 1;
	else
	{
		if (state->ticks > 0)
			state->ticks--;
		if (state->action_flags & 4 && state->facing_mode_or_ticks > 0)
			state->facing_mode_or_ticks--;
		if ((state->action_flags & 1) && (state->action_flags & 2))
			command_script_update_facing(actor_index, object_index, (s_cs_facing *)state);
		if (!actor->is_swarm)
		{
			if (cs->has_pending_animation && !actor_has_uninterruptible_animation(actor_index))
			{
				long animation = cs->animation_name;

				if (animation != NONE)
				{
					vector2f facing = *(vector2f *)&actor->reference_facing;

					normalize2d((point2f *)&facing);
					actor_request_animation(actor_index, animation, (long const *)&facing);
				}
				cs->has_pending_animation = false;
			}
			if (state->action_flags & 1)
			{
				actor->has_direct_movement = true;
				actor->direct_movement_vector = state->direction;
				*(short *)actor->axis_override = state->facing_mode_or_ticks;
			}
			if (state->action_flags & 4)
			{
				bool stand;

				if (state->action_flags & 8)
					stand = state->facing_mode_or_ticks > 0;
				else if (state->facing_mode_or_ticks != 0 || actor->is_airborne)
					stand = true;
				else
				{
					long unit_index = actor->unit_index;

					stand = unit_animation_blocks_new_action(unit_index);
					if (!stand)
					{
						vector2f facing = *(vector2f *)&actor->forward;

						if (normalize2d((point2f *)&facing) == 0.f)
							facing = *g_real_math_unit_i2d;
						actor->has_pending_jump = true;
						actor->uses_preparation_animation = state->direction.i * 0.7f > state->direction.j;
						actor->has_jump_direction = true;
						*(vector2f *)&actor->jump_parameters.point.x = facing;
						*(vector2f *)&actor->jump_parameters.point.z = *(vector2f *)&state->direction;
						state->action_flags |= 8;
						if (!(state->action_flags & 0x10))
							state->facing_mode_or_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
					}
				}
				if (stand)
				{
					actor->has_direct_movement = true;
					actor->direct_movement_vector = actor->forward;
					*(short *)actor->axis_override = 0;
				}
			}
		}
	}
	return result;
}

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
	real unknown04;
	real unknown08;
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
			real unknown08;
			byte unknown0c[0x28 - 0xc];
			long unknown28;
			long unknown2c;
		};
		s_cs_order command;
	};
	short state;
	byte unknown32[2];
	long script_index;
	long thread_index;
	long next_index;
	long joint_index;
	bool unknown44;
	bool unknown45;
	bool unknown46;
	byte unknown47;
	short unknown48;
	byte unknown4a[2];
	long unknown4c;
	byte unknown50;
	bool unknown51;
	bool unknown52;
	byte unknown53;
	short unknown54;
	byte unknown56[2];
	long unknown58;
	bool unknown5c;
	byte unknown5d[3];
	real unknown60;
	bool unknown64;
	byte unknown65[7];
	bool unknown6c;
	byte unknown6d[7];
	bool unknown74;
	bool unknown75;
	byte unknown76;
	bool unknown77;
	bool unknown78;
	bool unknown79;
	bool unknown7a;
	byte unknown7b;
	short unknown7c;
	bool unknown7e;
	bool unknown7f;
	bool unknown80;
	bool unknown81;
	bool unknown82;
	bool unknown83;
	short unknown84;
	bool unknown86;
	byte unknown87[5];
	bool unknown8c;
	byte unknown8d[3];
	long unknown90;
	long unknown94;
	byte unknown98;
	bool unknown99;
	short unknown9a;
	byte unknown9c[0xac - 0x9c];
	bool unknownac;
	byte unknownad[3];
	long unknownb0;
	byte unknownb4[0xb8 - 0xb4];
	real unknownb8;
	byte unknownbc[0xd0 - 0xbc];
	bool unknownd0;
	bool unknownd1;
	byte unknownd2[2];
};

/* a participant of a joint command script */
struct s_joint_cs_participant
{
	long actor_index;
	long cs_index;
	short unknown8;
	byte unknowna[2];
};

/* a joint command script (0x8c bytes) */
struct s_joint_cs_datum
{
	short salt;
	byte unknown02[2];
	long script_index;
	short unknown08;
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
	bool unknown3b8;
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
	byte flags2;
	byte flags3;
	short unknown4;
	byte unknown6[2];
	short unknown8;
	byte unknowna[2];
	vector3f direction;
	point3f origin;
};

/* the fields a command script sets in the state of slot 0x4c */
struct s_cs_slot_4c
{
	byte unknown00[0x1c];
	long unknown1c;
	short seat_index;
	byte flags;
	byte unknown23[0x28 - 0x23];
	real unknown28;
	real unknown2c;
};

/* the fields a command script sets in the state of slot 0x7e */
struct s_cs_slot_7e
{
	byte unknown00[0x1e];
	short unknown1e;
	long unknown20;
	bool unknown24;
	byte unknown25[3];
	long unknown28;
	long unknown2c;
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
		dword flag1 : 1;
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
	long unknown30;
	byte unknown34[0x3c - 0x34];
};

/* the actor fields command_script_set_move_goal sets */
struct s_actor_cs_move_view
{
	byte unknown000[0x478];
	bool unknown478;
	byte unknown479[0x4d8 - 0x479];
	vector3f unknown4d8;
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

		cs->unknown45 = false;
		cs->unknown46 = false;
		cs->unknown51 = false;
		cs->unknown52 = false;
		cs->unknown5c = false;
		cs->unknown64 = false;
		cs->unknown6c = false;
		cs->unknown74 = false;
		cs->unknown75 = false;
		cs->unknown7e = false;
		cs->unknown79 = false;
		cs->unknown7a = false;
		cs->unknown7f = false;
		cs->unknown80 = false;
		cs->unknown81 = false;
		cs->unknown82 = false;
		cs->unknown83 = false;
		cs->unknown84 = 0;
		cs->unknown86 = false;
		cs->unknown8c = false;
		cs->unknown99 = false;
		cs->unknown77 = false;
		cs->unknown78 = false;
		cs->state = 1;
		cs->joint_index = NONE;
		cs->next_index = NONE;
		cs->unknown60 = 0.f;
		cs->unknown7c = 10;
		cs->unknown90 = NONE;
		cs->unknown94 = NONE;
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
			cs->unknown7e = true;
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
		joint->unknown08 = squad_index;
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
					cs->unknown83 = !TEST_FIELD_BIT(squad->flags.flag1);
				}
				if (first)
				{
					first = false;
					joint->leader = i;
				}
				else
				{
					cs->unknown44 = true;
				}
				joint->participants[i].actor_index = actor_indices[i];
				joint->participants[i].cs_index = cs_index;
				joint->participants[i].unknown8 = i;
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
		new_cs->unknown44 = cs->unknown44;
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
			cs_get(cs_index)->unknown44 = true;
		}

		cs_index = joint->participants[participant_index].cs_index;
		if (cs_index != NONE)
		{
			cs_get(cs_index)->unknown44 = false;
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
				cs->unknown7e = (bool)local_1;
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
	long unknown30;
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
		if (cs->unknown44)
		{
			cs->state = 1;
			result = 2;
			goto local_9;
		}
		g_ai_script_context_actor = (actor_index & 0xffff) | 0x80000000;
		_ReadWriteBarrier();
		if (actor->unknown30 != NONE)
		{
			g_ai_script_context_squad = actor->unknown30 & 0xffff;
		}
		else
		{
			g_ai_script_context_squad = 0xc3e703e7;
		}
		g_command_script_current_actor_index = actor_index;
		long const *thread_index = &cs->thread_index;
		cs->type = NONE;
		cs->unknown28 = NONE;
		cs->unknown2c = NONE;
		g_command_script_current_index = cs_index;
		result = hs_thread_run_if_due(*thread_index);
		g_ai_script_context_actor = NONE;
		_ReadWriteBarrier();
		g_command_script_current_actor_index = NONE;
		g_command_script_current_index = NONE;
		if (cs->unknown44)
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
	short unknown086;
	byte unknown088[0x2d8 - 0x88];
	real unknown2d8;
	real unknown2dc;
	byte unknown2e0[0x480 - 0x2e0];
	bool unknown480;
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
		if (cs->unknown79)
		{
			finish = actor->unknown086 >= 2;
		}
		if (!finish && cs->unknown7a)
		{
			finish = actor->unknown2d8 > 0.f || actor->unknown2dc > 0.f;
		}
		if (!finish && cs->unknown7c < 10)
		{
			finish = actor->unknown086 >= cs->unknown7c;
		}
		if (cs->unknown7e || finish)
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
				if (!cs->unknown78)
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

		if (!cs->unknown7f)
		{
			actor_change_combat_focus(NONE, actor_index);
		}
		if (cs->state == 1 && !cs->unknown81 && !cs->unknown78)
		{
			actor->unknown480 = true;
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
	if (cs->unknown7e)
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
	state->unknown4 = 0;
	return 0;
}

// Cancels a pending or active follow order and clears its object, look and aim settings.
// @retail 0x259e70
void command_script_clear_follow_target(long cs_index)
{
	s_cs_datum *cs = cs_get(cs_index);

	if (cs->unknownac || cs->unknownb0 != NONE)
	{
		cs->unknownac = false;
		cs->unknownb0 = NONE;
		cs->unknownd1 = false;
		cs->unknown52 = false;
		cs->unknown46 = false;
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
	s_cs_point *point = cs_point_get(cs->unknown28);

	if (actor->unknown018 == NONE)
	{
		return result;
	}

	bool exact = cs->type == 2 || cs->type == 16;

	((s_actor_cs_move_view *)actor)->unknown478 = cs->unknown75;
	switch (cs->type)
	{
	case 15:
	case 16:
	case 17:
		{
			bool local_0 = actor_set_point_goal(actor_index, &point->point, NONE, actor->unknown018, exact);
			result = local_0;
			if (!local_0)
			{
				return result;
			}
		}
		actor->unknown4cc = cs->unknown08;
		break;
	case 1:
	case 2:
	case 3:
	case 19:
		if (point->unknown30 != NONE)
		{
			exact |= cs->unknown08 != 0.f;
			{
				bool local_0 = actor_set_point_goal(actor_index, &point->point, point->unknown30, NONE, exact);
				result = local_0;
				if (!local_0)
				{
					return result;
				}
			}
			if (exact)
			{
				actor->unknown4b0 = cs->unknown08;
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
		vector3f *facing = &((s_actor_cs_move_view *)actor)->unknown4d8;

		path_point_vector_between(&point->point, &cs_point_get(cs->unknown2c)->point, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->unknown4d5 = true;
		}
	}
	else if (cs->type == 2)
	{
		vector3f *facing = &((s_actor_cs_move_view *)actor)->unknown4d8;

		path_point_vector_between(&point->point, &cs_point_get(cs->unknown2c)->point, facing);
		if (vector3f_normalize_get_length(facing) != 0.f)
		{
			actor->unknown4d4 = true;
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

		if (cs->unknown46 && cs->unknown48 == 1 && cs->unknown4c == object_index)
		{
			cs->unknown46 = false;
			cs->unknown4c = NONE;
		}
		if (cs->unknown52 && cs->unknown54 == 1 && cs->unknown58 == object_index)
		{
			cs->unknown52 = false;
			cs->unknown58 = NONE;
		}
		if (cs->unknownb0 == object_index)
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

	if (cs_index != NONE && !actor->unknown007)
	{
		s_cs_datum *cs = cs_get(cs_index);

		if ((cs->state == 0 || cs->state == 1) && cs->unknown60 > 0.f)
		{
			*value = cs->unknown60;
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
	real field_b4;
	real field_b8;
	real field_bc;
	s_path_node_position field_c0;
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
	if (local_2->unknown45)
	{
		local_0->unknown488 = true;
		local_0->unknown4a2 = true;
		local_0->unknown4a1 = false;
	}
	else if (local_2->unknown52)
	{
		if (!local_2->unknown51)
		{
			local_0->unknown4a2 = true;
			local_0->unknown4a1 = false;
		}
		else
		{
			local_0->unknown4a2 = false;
			local_0->unknown4a1 = true;
		}
	}
	else if (!local_2->unknown7f)
	{
		local_0->unknown4a2 = false;
		local_0->unknown4a1 = true;
	}
	if (local_2->unknown46)
	{
		bool target_set = false;
		switch (local_2->unknown48)
		{
		case 1:
			local_0->unknown430 = 2;
			local_0->unknown434 = 6;
			local_0->unknown438.object_index = local_2->unknown4c;
			target_set = true;
			break;
		case 2:
			if (command_script_point_is_valid(local_2->unknown4c))
			{
				point3f local_3;
				path_point_get_world_position(&cs_point_get(local_2->unknown4c)->point, &local_3);
				local_0->unknown434 = 3;
				local_0->unknown438.point = local_3;
				local_0->unknown430 = 2;
				target_set = true;
			}
			break;
		}
		if (!target_set)
		{
			local_0->unknown438.vector = local_0->unknown290;
			local_0->unknown434 = 4;
			local_0->unknown430 = 2;
		}
		local_0->unknown444 = NONE;
	}
	else if (local_2->state == 1 && !local_2->unknown80 && !local_2->unknown52)
	{
		local_0->unknown438.vector = local_0->unknown290;
		local_0->unknown434 = 4;
		local_0->unknown430 = 2;
		local_0->unknown444 = NONE;
	}
	if (local_2->unknown52)
	{
		s_path_node_position local_4;
		bool local_5 = false;
		switch (local_2->unknown54)
		{
		case 2:
			if (command_script_point_is_valid(local_2->unknown58))
			{
				s_cs_point *local_6 = cs_point_get(local_2->unknown58);
				point3f local_7;
				path_point_get_world_position(&local_6->point, &local_7);
				local_0->unknown41c = 3;
				local_0->unknown420 = 3;
				local_0->unknown424.point = local_7;
				local_4 = local_6->point;
				local_5 = true;
			}
			break;
		case 1:
			if (object_try_get(local_2->unknown58, (dword)NONE))
			{
				local_0->unknown41c = 3;
				local_0->unknown420 = 6;
				local_0->unknown424.object_index = local_2->unknown58;
				ai_object_get_position(local_2->unknown58, &local_4.point);
				local_4.output_index = NONE;
				local_5 = true;
			}
			break;
		}
		if (local_5)
		{
			if (local_2->unknown45)
			{
				local_0->unknown48c = true;
				local_0->unknown490_point = local_4;
				local_0->unknown4a0 = true;
				local_0->unknown489[2] = true;
			}
		}
		else
		{
			local_0->unknown41c = 3;
			local_0->unknown420 = 4;
			local_0->unknown424.vector = local_0->unknown290;
		}
		local_0->unknown44d = *(bool *)&local_2->unknown50;
	}
	else if (local_2->state == 1 && !local_2->unknown80)
	{
		local_0->unknown41c = 3;
		local_0->unknown420 = 4;
		local_0->unknown424.vector = local_0->unknown290;
	}
	else if (local_2->unknown7f)
	{
		if (local_2->unknown45)
		{
			local_0->unknown41c = 3;
			local_0->unknown420 = 2;
		}
		else
		{
			local_0->unknown41c = 2;
			local_0->unknown420 = 2;
		}
	}
	((s_actor_cs_move_view *)local_0)->unknown478 = local_2->unknown75;
	if (local_2->unknown78)
	{
		if (actor_is_following_path(arg_0) || (actor_get(arg_0)->unknown504 == 3 && !local_2->unknown76))
		{
			local_2->unknown78 = true;
		}
		else
		{
			local_2->unknown78 = false;
		}
	}
	if (local_2->state == 1 && !local_2->unknown81 && !local_2->unknown78)
	{
		local_0->unknown480 = true;
	}
	if (local_2->unknown74)
	{
		actor_set_boost(arg_0, true);
	}
	if (!local_2->unknownac && local_2->unknownb0 != NONE)
	{
		s_command_script_follow_view *local_8 = (s_command_script_follow_view *)local_2;
		point3f local_9;
		vector3f local_10;
		object_get_world_position(local_2->unknownb0, &local_9);
		vector3d_from_points3d(&local_0->position, &local_9, &local_10);
		if (local_8->field_b4 > length_sq3f(&local_10))
		{
			if (actor_is_following_path(arg_0))
			{
				actor_reset_movement_goal(arg_0);
			}
			if (!local_2->unknownd1)
			{
				actor_update_path_location(arg_0);
				local_8->field_c0 = local_0->unknown27c.point;
				local_2->unknownd1 = true;
			}
		}
		else
		{
			real local_11 = local_2->unknownd1 ? local_8->field_bc : local_8->field_b8;
			point3f local_12;
			vector3f local_13;
			path_point_get_world_position(&local_8->field_c0, &local_12);
			vector3d_from_points3d(&local_12, &local_9, &local_13);
			if (!(length_sq3f(&local_13) > local_11) && local_0->unknown040)
			{
				long local_14;
				s_path_node_position local_15; /* 0x26bfa0 fills only the point */
				path_find_root_ground_point(local_2->unknownb0, &local_14, (s_location_view *)&local_15);
				if (actor_set_point_goal(arg_0, &local_15, local_14, local_2->unknownb0, false) && local_8->field_b4 > 0.f)
				{
					local_0->unknown4cc = (real)sqrt(local_8->field_b4) * 0.75f;
				}
			}
		}
		actor_behavior_queue_request(arg_0, 3, 1, 3, 1, 0x2f, 3);
		local_0->unknown480 = false;
	}
	if (local_2->unknown83)
	{
		long local_17 = real_to_long(g_game_time_globals->field_2_3 * 2.f);
		if ((short)local_17 > g_ai_shared_state->unknown22)
		{
			g_ai_shared_state->unknown22 = (short)local_17;
		}
	}
	if (local_2->unknown6c)
	{
		*(real *)&local_0->unknown478[4] = *(real *)&local_2->unknown6d[3];
	}
	else
	{
		*(real *)&local_0->unknown478[4] = 0.f;
	}
	if (local_2->unknown64)
	{
		local_0->unknown4b4 = *(real *)&local_2->unknown65[3];
	}
	else
	{
		local_0->unknown4b4 = 0.f;
	}
	if (local_2->unknown94 != NONE)
	{
		local_0->unknown450 = local_2->unknown94;
	}
	local_0->unknown449 = local_2->unknown5c;
	local_0->unknown44a = local_2->unknown5c;
}

struct s_command_script_order_state
{
	short field_0;
	byte field_2;
	byte field_3;
	short field_4;
	byte field_6[2];
	short field_8;
	byte field_a[2];
	vector3f field_c;
	point3f field_18;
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
// `cs->command.x` everywhere (no union) also matches, but renames five field reads in 0x258880 (same code).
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
			local_2->field_0 = (short)command->unknown04;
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
					local_1->unknown77 = true;
				}
				else if (local_1->unknown76)
				{
					local_1->unknown77 = false;
					success = true;
				}
				break;
			}
		case 3:
			local_2->field_0 = 0;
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
			if (local_0->unknown018 != NONE)
			{
				success = command_script_set_move_goal(arg_0, arg_3);
				if (success)
				{
					local_1->unknown77 = true;
				}
				else if (local_1->unknown76)
				{
					local_1->unknown77 = false;
					success = true;
				}
				break;
			}
			*(s_path_node_position *)((byte *)local_2 + 8) = cs_point_get(command->reference)->point;
			local_2->field_3 |= 0x40;
			success = true;
			break;
		case 4:
			{
				object_get_world_position(arg_1, &local_2->field_18);
				real local_5 = command->unknown08 * 0.01745329238474369f;
				local_2->field_c.k = 0.f;
				local_2->field_c.i = (real)cos(local_5);
				local_2->field_c.j = (real)sin(local_5);
				short local_6 = command->selector;
				if (local_6 >= 0 && local_6 <= 3)
				{
					local_2->field_8 = local_6;
				}
				else
				{
					local_2->field_8 = NONE;
				}
				if (local_0->unknown018 == arg_1)
				{
					actor_reset_movement_goal(arg_0);
				}
				local_2->field_3 = (local_2->field_3 & ~2) | 1;
				success = true;
				break;
			}
		case 7:
			{
				if (arg_1 == local_0->unknown018 && local_0->unknown26c != NONE)
				{
					break;
				}
				local_2->field_3 = (local_2->field_3 & ~0x18) | 4;
				bool local_7;
				if (arg_1 == local_0->unknown018)
				{
					local_7 = local_0->unknown5d0 && *(short *)((byte *)local_0 + 0x5d6) == 0;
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
					local_9 = real_to_long(g_game_time_globals->field_2_3 * 0.33f);
				}
				local_2->field_8 = (short)local_9;
				local_2->field_0 = (short)real_to_long(g_game_time_globals->field_2_3 * 2.f);
				local_2->field_c.i = (real)cos(command->unknown04 * 0.01745329238474369f) * command->unknown08;
				local_2->field_c.j = (real)sin(command->unknown04 * 0.01745329238474369f) * command->unknown08;
				success = true;
				break;
			}
		case 8:
			{
				if (arg_1 == local_0->unknown018 && local_0->unknown26c != NONE)
				{
					break;
				}
				local_2->field_3 = (local_2->field_3 & ~8) | 0x14;
				local_2->field_8 = 0;
				local_2->field_c.i = command->unknown04;
				local_2->field_c.j = command->unknown08;
				local_2->field_0 = (short)real_to_long(g_game_time_globals->field_2_3 * 2.f);
				success = true;
				break;
			}
		case 10:
			local_1->unknown8c = false;
			switch (command->selector)
			{
			case 0: local_1->unknown8c = true; local_1->unknown90 = 0x700002c; break;
			case 1: local_1->unknown8c = true; local_1->unknown90 = 0xe00002a; break;
			case 2: local_1->unknown8c = true; local_1->unknown90 = 0xd00002b; break;
			case 3: local_1->unknown8c = true; local_1->unknown90 = 0xa00002d; break;
			case 4: local_1->unknown8c = true; local_1->unknown90 = 0xb00002e; break;
			case 5: local_1->unknown8c = true; local_1->unknown90 = 0xa000010; break;
			case 6: local_1->unknown8c = true; local_1->unknown90 = 0x9000011; break;
			case 7: local_1->unknown8c = true; local_1->unknown90 = 0x9000012; break;
			case 8: local_1->unknown8c = true; local_1->unknown90 = 0xa000013; break;
			case 9: case 10: local_1->unknown90 = NONE; local_1->unknown8c = true; break;
			}
			success = local_1->unknown8c;
			break;
		case 5:
			{
				byte *local_14 = (byte *)actor_get_current_grenade_settings(arg_0);
				if (!local_14 || !command_script_point_is_valid(local_1->command.reference))
				{
					break;
				}
				s_cs_point *local_15 = cs_point_get(command->reference);
				unit_give_grenades(local_0->unknown018, *(short *)(local_14 + 4), 1);
				local_1->unknown99 = false;
				*(s_path_node_position *)local_1->unknown9c = local_15->point;
				local_1->unknown9a = 0;
				short local_16 = command->selector;
				if (local_16 >= 0 && local_16 < 3)
				{
					local_1->unknown9a = local_16;
				}
				local_2->field_0 = (short)real_to_long(g_game_time_globals->field_2_3 * 2.f);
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
					((s_swarm_object *)local_object)->flag6 = true;
				}
				else
				{
					((s_swarm_object *)local_object)->flag5 = true;
				}
				object_wake_with_parents(arg_1);
				success = true;
				break;
			}
		case 20:
			actor_update_path_location(arg_0);
			local_1->unknownd1 = false;
			((s_command_script_follow_view *)local_1)->field_c0 = local_0->unknown27c.point;
			local_1->unknownac = true;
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

	actor->unknown3b8 = false;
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
		if (!object->flags134)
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

	if (actor->unknown007)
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
				if (!object->flags134)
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
		result = proc(actor_index, actor->unknown018, (s_cs_state *)((byte *)actor + 0x864), cs_index);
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
		if (actor->unknown018 != NONE)
		{
			actor_hold_position(actor_index);
			return 1;
		}
		state->flags3 &= ~0x40;
		break;
	case 4:
		state->flags3 &= ~1;
		state->unknown8 = NONE;
		break;
	case 7:
	case 8:
		state->flags3 &= ~4;
		state->unknown8 = 0;
		break;
	case 6:
	case 14:
	case 18:
		state->flags3 &= ~0x20;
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
		if (*(long *)actor->unknown01c != NONE)
		{
			point3f position;

			object_get_world_position(object_index, &position);
			if (path_point_world_distance_squared((s_path_node_position *)&state->unknown8, &position) > 1.f)
				done = false;
			break;
		}
	case 2:
	case 3:
	case 15:
	case 16:
	case 17:
	case 19:
		if (!cs->unknown77)
		{
			done = false;
			if (actor->unknown040)
			{
				if (command_script_set_move_goal(actor_index, cs_index))
					cs->unknown77 = true;
				else if (!cs->unknown76)
					done = true;
			}
		}
		if (cs->unknown77)
		{
			done = false;
			if (actor_has_arrived(actor_index) || (actor_has_failed_to_arrive(actor_index) && !cs->unknown76) || cs->type == 19)
			{
				bool turning = false;

				if (actor->unknown4d5 && actor->unknown270 == 0)
				{
					vector2f facing = *(vector2f *)&actor->unknown4d8;

					turning = normalize2d((point2f *)&facing) > 0.f && dot_product2d((vector2f *)&actor->unknown290, &facing) < 0.984f;
				}
				if (turning)
				{
					actor->unknown41c = 3;
					actor->unknown420 = 4;
					actor->unknown424.vector = actor->unknown4d8;
					actor->unknown44d = true;
				}
				else
				{
					if (cs->type == 19)
						cs->unknown78 = true;
					else
						actor_hold_position(actor_index);
					done = true;
					break;
				}
			}
			if (!actor_has_arrived(actor_index) && !actor_is_following_path(actor_index) && !actor_has_failed_to_arrive(actor_index))
				cs->unknown77 = false;
		}
		break;
	case 4:
		{
			point3f position;
			vector3f offset;

			object_get_world_position(object_index, &position);
			vector3d_from_points3d(&state->origin, &position, &offset);
			done = dot3f(&state->direction, &offset) > cs->unknown08;
		}
		break;
	case 7:
	case 8:
		if (state->flags3 & 4)
		{
			bool stopped = object_index == actor->unknown018 ? actor->unknown264 : true;

			if (state->flags3 & 8 && stopped)
				state->ticks = 0;
			done = state->ticks == 0;
		}
		break;
	case 0:
		done = state->ticks == 0;
		break;
	case 5:
		if (object_index == actor->unknown018)
		{
			if (cs->unknown99)
				state->ticks = unit_action_get_grenade_state(object_index) == 0 ? 0 : g_game_time_globals->field_2_3;
			else if (!unit_animation_blocks_new_action(object_index))
			{
				if (actor_prepare_grenade_throw((s_path_node_position *)cs->unknown9c, actor_index, NONE, NONE, false))
					cs->unknown99 = true;
			}
			done = state->ticks == 0;
		}
		break;
	case 9:
		if (actor->unknown018 == object_index)
			done = !recorded_animation_playing(object_index);
		break;
	case 10:
		done = !cs->unknown8c;
		break;
	case 12:
		switch (cs->command.selector)
		{
		case 0:
			done = actor->unknown086 > 1;
			break;
		case 1:
			done = actor->unknown086 >= 7;
			break;
		case 2:
			if (state->flags2 & 8)
			{
				state->flags2 &= ~0x18;
			}
			else
			{
				state->flags2 |= 0x10;
				done = false;
			}
			break;
		}
		break;
	case 11:
		if (actor->unknown018 == object_index)
		{
			byte *unit = (byte *)object_get(object_index);

			done = *(short *)(unit + *(short *)(unit + 0x342) + 0xc) != 14;
		}
		break;
	case 6:
		if (!(state->flags3 & 0x20) && object_index == actor->unknown018)
		{
			long vehicle_index = cs->unknown28;
			s_cs_slot_4c *slot = (s_cs_slot_4c *)g_command_script_behavior_parameters;

			slot->seat_index = NONE;
			slot->unknown1c = vehicle_index;
			slot->unknown28 = 1000.f;
			slot->unknown2c = 1000.f;
			slot->flags |= 0x29;
			((s_cs_slot_4c *)g_command_script_behavior_parameters)->flags |= 0x48;
			state->flags3 |= 0x20;
			*(short *)g_command_script_behavior_result = 0x4c;
			done = false;
		}
		break;
	case 18:
		if (!(state->flags3 & 0x20))
		{
			long first = cs->unknown28;

			if (command_script_point_is_valid(first))
			{
				long second = cs->unknown2c;

				if (command_script_point_is_valid(second))
				{
					short selector = cs->command.selector;
					long value = *(long *)&cs->unknown08;
					s_cs_slot_7e *slot = (s_cs_slot_7e *)g_command_script_behavior_parameters;

					slot->unknown1e = selector;
					slot->unknown20 = value;
					slot->unknown24 = true;
					slot->unknown28 = first;
					slot->unknown2c = second;
					state->flags3 |= 0x20;
					*(short *)g_command_script_behavior_result = 0x7e;
					done = false;
				}
			}
		}
		break;
	case 21:
		if (!(state->flags3 & 0x20))
		{
			if (command_script_point_is_valid(cs->unknown28))
			{
				actor_deployment_set_script_point((s_slot_82 *)g_command_script_behavior_parameters, cs->unknown28);
				state->flags3 |= 0x20;
				*(short *)g_command_script_behavior_result = 0x82;
				done = false;
			}
		}
		break;
	case 14:
		if (!(state->flags3 & 0x20))
		{
			state->flags3 |= 0x20;
			*(short *)g_command_script_behavior_result = cs->command.selector;
			done = false;
		}
		break;
	case 20:
		if (cs->unknownac)
		{
			if (cs->unknownb0 == NONE)
			{
				real nearest = cs->unknownb8;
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
							cs->unknownac = false;
							cs->unknownb0 = player->unit_index;
							nearest = distance;
						}
					}
				}
				if (cs->unknownb0 != NONE)
				{
					cs->unknown52 = true;
					cs->unknown54 = 1;
					cs->unknown58 = cs->unknownb0;
					cs->unknown46 = true;
					cs->unknown48 = 1;
					cs->unknown4c = cs->unknownb0;
				}
			}
			else
			{
				point3f position;

				object_get_world_position(cs->unknownb0, &position);
				if (cs->unknownb8 > distance_squared(&position, &actor->position))
					cs->unknownac = false;
			}
			done = false;
			if (!cs->unknownac && !cs->unknownd0)
				done = true;
		}
		else
			done = cs->unknownb0 == NONE || cs->unknownd1;
		break;
	}
	if (done)
		result = 1;
	else
	{
		if (state->ticks > 0)
			state->ticks--;
		if (state->flags3 & 4 && state->unknown8 > 0)
			state->unknown8--;
		if ((state->flags3 & 1) && (state->flags3 & 2))
			command_script_update_facing(actor_index, object_index, (s_cs_facing *)state);
		if (!actor->unknown007)
		{
			if (cs->unknown8c && !actor_has_uninterruptible_animation(actor_index))
			{
				long animation = cs->unknown90;

				if (animation != NONE)
				{
					vector2f facing = *(vector2f *)&actor->unknown6d4;

					normalize2d((point2f *)&facing);
					actor_request_animation(actor_index, animation, (long const *)&facing);
				}
				cs->unknown8c = false;
			}
			if (state->flags3 & 1)
			{
				actor->unknown456 = true;
				actor->unknown458 = state->direction;
				*(short *)actor->unknown454 = state->unknown8;
			}
			if (state->flags3 & 4)
			{
				bool stand;

				if (state->flags3 & 8)
					stand = state->unknown8 > 0;
				else if (state->unknown8 != 0 || actor->unknown264)
					stand = true;
				else
				{
					long unit_index = actor->unknown018;

					stand = unit_animation_blocks_new_action(unit_index);
					if (!stand)
					{
						vector2f facing = *(vector2f *)&actor->unknown290;

						if (normalize2d((point2f *)&facing) == 0.f)
							facing = *g_real_math_unit_i2d;
						actor->unknown464 = true;
						actor->unknown465 = state->direction.i * 0.7f > state->direction.j;
						actor->unknown466 = true;
						*(vector2f *)&actor->unknown468.point.x = facing;
						*(vector2f *)&actor->unknown468.point.z = *(vector2f *)&state->direction;
						state->flags3 |= 8;
						if (!(state->flags3 & 0x10))
							state->unknown8 = (short)real_to_long(g_game_time_globals->field_2_3 * 0.5f);
					}
				}
				if (stand)
				{
					actor->unknown456 = true;
					actor->unknown458 = actor->unknown290;
					*(short *)actor->unknown454 = 0;
				}
			}
		}
	}
	return result;
}

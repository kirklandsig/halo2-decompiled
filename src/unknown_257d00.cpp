// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_257D00.CPP: the ai's command scripts: the "command scripts"
   (g_502408) an actor runs, chained from the actor's +0x858, and the "joint
   command scripts" (g_502404) that run one script on several actors */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
#include "unknown_2551c0.h"
#include "swarm.h"
#include <string.h>
#include "vector2f_products.h"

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
	byte unknownb4[0xd1 - 0xb4];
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

/* the scenario's command script point sets (g_4e0350 +0x1d8) */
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
	byte unknown0[3];
	byte flags3;
	short unknown4;
	byte unknown6[2];
	short unknown8;
	byte unknowna[0x24 - 0xa];
};

typedef short (__stdcall *cs_iterate_proc)(long actor_index, long object_index, s_cs_state *state, long cs_index);

/* the scenario's squads (g_4e0350 +0x174, 0x18 bytes each) as the joint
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
	s_type_c3b527 point;
	long unknown30;
	byte unknown34[0x3c - 0x34];
};

/* the actor fields function_259ec0 sets */
struct s_actor_cs_move_view
{
	byte unknown000[0x478];
	bool unknown478;
	byte unknown479[0x4d8 - 0x479];
	vector3f unknown4d8;
};

extern s_record_pool *g_502404;
extern s_record_pool *g_4f9384;

/* the ai index whose actor gets command scripts queued (unknown_272b70.cpp) */
long g_502428;

long function_272b70(long ai_index);
real function_30bf0(vector3f *v);
long function_257d80(long script_index, long thread_index);
long function_257e70(long script_index);
long function_257fa0(long actor_index, short script_index, long thread_index);
long function_258040(long actor_index, short script_index, long thread_index);

bool __stdcall function_1f4280(long actor_index);
long function_209520(short script_index);
void function_267770(long prop_index, long actor_index);

short function_258b60(long actor_index, cs_iterate_proc proc, long cs_index);
short __stdcall function_258cc0(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall function_258cf0(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall function_259430(long actor_index, long object_index, s_cs_state *state, long cs_index);
short __stdcall function_259d90(long actor_index, long object_index, s_cs_state *state, long cs_index);
void function_259e70(long cs_index);
void function_258540(long actor_index, long cs_index);
void function_258480(long joint_index, long actor_index);
void function_2583e0(long joint_index);

inline s_cs_datum *cs_get(long cs_index)
{
	return (s_cs_datum *)(g_502408->data + (cs_index & 0xffff) * sizeof(s_cs_datum));
}

inline s_joint_cs_datum *joint_cs_get(long joint_index)
{
	return (s_joint_cs_datum *)(g_502404->data + (joint_index & 0xffff) * sizeof(s_joint_cs_datum));
}

inline s_actor_cs_view *actor_cs_get(long actor_index)
{
	return (s_actor_cs_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_cs_view));
}

// @retail 0x257d00
void function_257d00(void)
{
	g_502408 = data_new_inlined("command scripts", 0x28, sizeof(s_cs_datum), 0, g_510c2c);
	g_502404 = data_new_inlined("joint command scripts", 10, sizeof(s_joint_cs_datum), 0, g_510c2c);
}

// @retail 0x257d80
long function_257d80(long script_index, long thread_index)
{
	long cs_index = record_pool_allocate(g_502408);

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
			cs->thread_index = function_209520(script_index);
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
		function_259e70(cs_index);
	}

	return cs_index;
}

// @retail 0x257e70
long function_257e70(long script_index)
{
	long joint_index = record_pool_allocate(g_502404);

	if (joint_index != NONE)
	{
		s_joint_cs_datum *joint = joint_cs_get(joint_index);

		joint->participant_count = 0;
		joint->script_index = script_index;
		joint->thread_index = function_209520(script_index);
		if (joint->thread_index == NONE)
		{
			record_pool_release(g_502404, joint_index);
			joint_index = NONE;
		}
	}

	return joint_index;
}

// @retail 0x257ed0
long function_257ed0(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);

	if (g_502428 != NONE && actor_index == function_272b70(g_502428))
	{
		for (long cs_index = actor->first_cs_index; cs_index != NONE; )
		{
			s_cs_datum *cs = cs_get(cs_index);
			cs->unknown7e = true;
			cs_index = cs->next_index;
		}
		return function_258040(actor_index, script_index, thread_index);
	}

	while (actor->first_cs_index != NONE)
	{
		function_258540(actor_index, actor->first_cs_index);
	}

	long cs_index = function_257d80(script_index, thread_index);

	actor->first_cs_index = cs_index;
	actor->current_cs_index = cs_index;
	if (cs_index != NONE)
	{
		function_258b60(actor_index, function_258cc0, cs_index);
	}
	return cs_index;
}

// @retail 0x257fa0
long function_257fa0(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);
	long cs_index = function_257d80(script_index, thread_index);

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
		function_258b60(actor_index, function_258cc0, cs_index);
	}

	return cs_index;
}

// @retail 0x258040
long function_258040(long actor_index, short script_index, long thread_index)
{
	s_actor_cs_view *actor = actor_cs_get(actor_index);
	long cs_index = function_257d80(script_index, thread_index);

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

// @retail 0x2580c0
bool function_2580c0(short squad_index, short script_index, long *actor_indices, short count)
{
	bool result;
	s_joint_cs_datum *joint;
	bool first;
	s_cs_squad *squad;
	long joint_index = function_257e70(script_index);

	if (joint_index != NONE)
	{
		joint = joint_cs_get(joint_index);
		first = true;
		squad = NULL;

		if (squad_index != NONE)
		{
			squad = &((s_cs_squad_scenario_view *)g_4e0350)->squads[squad_index];
		}

		joint->participant_count = count > 10 ? (short)10 : count;
		joint->unknown08 = squad_index;
		joint->unknown8a = false;
		for (short i = 0; i < joint->participant_count; i++)
		{
			long cs_index = function_257fa0(actor_indices[i], script_index, joint->thread_index);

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
			function_2583e0(joint_index);
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// @retail 0x258230
bool function_258230(long cs_index, short mode, long actor_index, long new_actor_index)
{
	s_cs_datum *new_cs;
	s_cs_datum *cs = cs_get(cs_index);
	long new_cs_index;
	long thread_index = cs->thread_index;

	switch (mode)
	{
	case 0:
		new_cs_index = function_257ed0(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case 1:
		new_cs_index = function_257fa0(new_actor_index, (short)cs->script_index, thread_index);
		break;
	case 2:
		new_cs_index = function_258040(new_actor_index, (short)cs->script_index, thread_index);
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

PRIVATE __forceinline s_joint_cs_datum *function_258341(long arg_0)
{
	return (s_joint_cs_datum *)(g_502404->data + (arg_0 & 0xffff) * sizeof(s_joint_cs_datum));
}

// @retail 0x258340
bool function_258340(short participant_index, long joint_index)
{
	bool local_0 = true;
	long const *local_1 = &joint_index;
	s_joint_cs_datum *joint = function_258341(*local_1);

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
		function_2583e0(joint_index);
	}

local_2:
	return local_0;
}

// @retail 0x2583e0
void function_2583e0(long joint_index)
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
			function_258540(joint->participants[i].actor_index, cs_index);
		}
	}

	if (joint->thread_index != NONE)
	{
		record_pool_release(g_4f9384, joint->thread_index);
	}
	record_pool_release(g_502404, joint_index);
}

// @retail 0x258480
void function_258480(long joint_index, long actor_index)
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
			record_pool_release(g_4f9384, joint->thread_index);
		}
		record_pool_release(g_502404, joint_index);
	}
}

// @retail 0x258540
void function_258540(long actor_index, long cs_index)
{
	s_cs_datum *cs = cs_get(cs_index);
	s_actor_cs_view *actor = actor_cs_get(actor_index);

	if (cs->joint_index != NONE)
	{
		function_258480(cs->joint_index, actor_index);
	}
	else if (cs->thread_index != NONE)
	{
		record_pool_release(g_4f9384, cs->thread_index);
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
	record_pool_release(g_502408, cs_index);
}

// @retail 0x258600
void function_258600(long actor_index)
{
	long cs_index = actor_cs_get(actor_index)->first_cs_index;

	while (cs_index != NONE)
	{
		long next_index = cs_get(cs_index)->next_index;
		function_258540(actor_index, cs_index);
		cs_index = next_index;
	}
}

/* the actor's field the running command script publishes in g_50242c */
struct s_actor_cs_run_view
{
	byte unknown00[0x30];
	long unknown30;
};

inline s_actor_cs_run_view *actor_cs_run_get(long actor_index)
{
	return (s_actor_cs_run_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_cs_view));
}

extern long g_50240c;
extern long g_502410;
long g_50242c;
short hs_thread_run_if_due(long thread_index); /* unknown_209520.cpp */

/* runs the command script's thread for the actor, again while it ends in
   type 0x16: 0 when it is done, 1 while it sleeps, 2 while it waits, 3 when
   it has no thread */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Matched in a full build with stand-in SDK headers (was 2): the thread index is read through a pointer taken
// before the three stores, so its load is ordered after them, and the second barrier is gone.
// @retail 0x258880
short function_258880(long actor_index, long cs_index)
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
		g_502428 = (actor_index & 0xffff) | 0x80000000;
		_ReadWriteBarrier();
		if (actor->unknown30 != NONE)
		{
			g_50242c = actor->unknown30 & 0xffff;
		}
		else
		{
			g_50242c = 0xc3e703e7;
		}
		g_50240c = actor_index;
		long const *thread_index = &cs->thread_index;
		cs->type = NONE;
		cs->unknown28 = NONE;
		cs->unknown2c = NONE;
		g_502410 = cs_index;
		result = hs_thread_run_if_due(*thread_index);
		g_502428 = NONE;
		_ReadWriteBarrier();
		g_50240c = NONE;
		g_502410 = NONE;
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
	return (s_actor_cs_update_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_cs_update_view));
}

/* updates the actor's command scripts: runs the first until one blocks */
// @retail 0x258660
void function_258660(long actor_index)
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
			function_258540(actor_index, cs_index);
			actor->current_cs_index = NONE;
			function_258b60(actor_index, function_258cc0, cs_index);
			again = true;
			break;
		case 2:
			if (cs->joint_index != NONE)
			{
				function_2583e0(cs->joint_index);
			}
			else
			{
				function_258540(actor_index, cs_index);
			}
			actor->current_cs_index = NONE;
			function_258b60(actor_index, function_258cc0, cs_index);
			again = true;
			break;
		case 1:
			{
				short result = function_258880(actor_index, cs_index);

				if (result == 1)
				{
					short next = function_258b60(actor_index, function_258cf0, cs_index);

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
			function_267770(NONE, actor_index);
		}
		if (cs->state == 1 && !cs->unknown81 && !cs->unknown78)
		{
			actor->unknown480 = true;
		}
	}
}

long g_502400;
long g_5023fc;

/* runs the command script through its states for the actor: 1 when it is
   done, 2 when it has no thread; 0 with *result 2 while it waits */
// @retail 0x258a00
short function_258a00(long actor_index, long unknown, long cs_index, short *result)
{
	short local_0 = 0;
	s_cs_datum *cs = cs_get(cs_index);

	g_502400 = (long)result;
	g_5023fc = unknown;
	if (cs->unknown7e)
	{
		cs->state = 2;
	}
	for (;;)
	{
		short status;

		if (cs->state == 0)
		{
			status = function_258b60(actor_index, function_259430, cs_index);
			if (status == 1)
			{
				function_258b60(actor_index, function_259d90, cs_index);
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
			cs->state = function_258b60(actor_index, function_258cf0, cs_index) == 2;
		}
		else if (cs->state == 1)
		{
			status = function_258880(actor_index, cs_index);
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
				if (function_258b60(actor_index, function_258cf0, cs_index) == 2)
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

void function_118e80(long object_index, vector3f *forward); /* unknown_118e80.cpp */

static inline void cs_cross_product3d(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

PRIVATE __forceinline void function_25a1b3(vector3f const *arg_0, vector3f *arg_1)
{
	arg_1->i = 0.f - arg_0->i;
	arg_1->j = 0.f - arg_0->j;
	arg_1->k = 0.f - arg_0->k;
}

/* sets the facing from the object's forward: along it (0), against it (1),
   or to its side (2, 3 the other side) */
PRIVATE __forceinline void function_25a131(vector3f const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	vector3f const &first = *arg_0;
	arg_2->i = arg_1->k * first.j;
	arg_2->i -= first.k * arg_1->j;
	arg_2->j = arg_1->i * first.k;
	arg_2->j -= first.i * arg_1->k;
	arg_2->k = arg_1->j * first.i;
	arg_2->k -= first.j * arg_1->i;
}

// @retail 0x25a130
void function_25a130(long actor_index, long object_index, s_cs_facing *facing)
{
	s_actor_cs_facing_view *actor = (s_actor_cs_facing_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_cs_facing_view));
	vector3f forward;

	if (object_index == actor->unit_index)
	{
		forward = actor->forward;
	}
	else
	{
		function_118e80(object_index, &forward);
	}

	short mode = facing->mode;

	switch (mode)
	{
	case 0:
		facing->direction = forward;
		break;
	case 1:
		function_25a1b3(&forward, &facing->direction);
		break;
	case 2:
	case 3:
		{
			vector3f side;

			function_25a131(g_4687b0, &forward, &side);
			if (function_30bf0(&side) == 0.f)
			{
				s_cs_facing_object *object = ((s_cs_facing_object_header *)g_4e0300->data)[object_index & 0xffff].object;

				cs_cross_product3d(&object->up, &forward, &side);
				if (function_30bf0(&side) == 0.f)
				{
					side = *g_4687a8;
				}
			}
			if (mode == 2)
			{
				facing->direction = side;
			}
			else
			{
				function_25a1b3(&side, &facing->direction);
			}
		}
		break;
	}
}

// @retail 0x258b20
void function_258b20(long index, long actor_index)
{
	s_cs_datum *cs = cs_get(index);

	function_258b60(actor_index, function_259d90, index);
	cs->state = 3;
}

// @retail 0x258cc0
short __stdcall function_258cc0(long actor_index, long object_index, s_cs_state *state, long cs_index)
{
	memset(state, 0, sizeof(s_cs_state));
	state->unknown4 = 0;
	return 0;
}

// @retail 0x259e70
void function_259e70(long cs_index)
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
	(&((s_cs_scenario_view *)g_4e0350)->script_data->point_sets[((reference) >> 16) & 0xffff].points[(reference) & 0xffff])

/* the point set a command script reference's high word names */
#define cs_point_set_get(set_index) \
	(&((s_cs_scenario_view *)g_4e0350)->script_data->point_sets[(set_index)])

#pragma inline_depth(0)
// @retail 0x259ec0
bool function_259ec0(long actor_index, long cs_index)
{
	s_record_pool *local_1 = g_502408;
	s_record_pool *local_2 = g_4f55f0;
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
			bool local_0 = function_1f4460(actor_index, &point->point, NONE, actor->unknown018, exact);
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
				bool local_0 = function_1f4460(actor_index, &point->point, point->unknown30, NONE, exact);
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

		function_210be0(&point->point, &cs_point_get(cs->unknown2c)->point, facing);
		if (function_30bf0(facing) != 0.f)
		{
			actor->unknown4d5 = true;
		}
	}
	else if (cs->type == 2)
	{
		vector3f *facing = &((s_actor_cs_move_view *)actor)->unknown4d8;

		function_210be0(&point->point, &cs_point_get(cs->unknown2c)->point, facing);
		if (function_30bf0(facing) != 0.f)
		{
			actor->unknown4d4 = true;
		}
	}
	return result;
}
#pragma inline_depth(255)

// @retail 0x25aa10
void function_25aa10(long actor_index, long object_index)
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
			function_259e70(cs_index);
		}
		cs_index = cs->next_index;
	}
}

// @retail 0x25aad0
bool function_25aad0(long actor_index, real *value)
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

// @retail 0x25ab50
bool function_25ab50(long reference)
{
	bool result = false;

	if (reference != NONE)
	{
		s_cs_scenario_view *scenario = (s_cs_scenario_view *)g_4e0350;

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

inline real function_210b60(s_type_c3b527 const *arg_0, point3f const *arg_1);
real normalize2d(point2f *v);
bool function_1f50e0(long actor_index);
bool function_1f57f0(long actor_index, long animation, long const *target);
bool function_1f86f0(long index);
bool function_1f8720(long index);
long function_e70e0(long unit_index);
bool recorded_animation_playing(long object_index);
bool __stdcall function_1ffa30(s_type_c3b527 const *arg_0, long arg_4, long arg_1, long arg_2, bool arg_3);
struct s_slot_82;
void function_1c1080(s_slot_82 *state, long reference);
extern vector2f *g_468778;

struct s_25a380
{
	byte field_0[0xb4];
	real field_b4;
	real field_b8;
	real field_bc;
	s_type_c3b527 field_c0;
};

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
void function_1caa40(long object_index, point3f *position);
bool function_1f8660(long index);
void function_1f86a0(long index);
void function_1e4290(long actor_index, bool value);
void function_26bfa0(long object_index, long *location_index, s_location_view *location);
bool function_1a8220(long index, short a, short b, long unknown, short c, short d, short e);
point3f *function_b9dd0(long object_index, point3f *result);

// @retail 0x25a380
void function_25a380(long arg_0)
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
			if (function_25ab50(local_2->unknown4c))
			{
				point3f local_3;
				function_210850(&cs_point_get(local_2->unknown4c)->point, &local_3);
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
		s_type_c3b527 local_4;
		bool local_5 = false;
		switch (local_2->unknown54)
		{
		case 2:
			if (function_25ab50(local_2->unknown58))
			{
				s_cs_point *local_6 = cs_point_get(local_2->unknown58);
				point3f local_7;
				function_210850(&local_6->point, &local_7);
				local_0->unknown41c = 3;
				local_0->unknown420 = 3;
				local_0->unknown424.point = local_7;
				local_4 = local_6->point;
				local_5 = true;
			}
			break;
		case 1:
			if (function_badc0(local_2->unknown58, (dword)NONE))
			{
				local_0->unknown41c = 3;
				local_0->unknown420 = 6;
				local_0->unknown424.object_index = local_2->unknown58;
				function_1caa40(local_2->unknown58, &local_4.point);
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
		if (function_1f8660(arg_0) || (actor_get(arg_0)->unknown504 == 3 && !local_2->unknown76))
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
		function_1e4290(arg_0, true);
	}
	if (!local_2->unknownac && local_2->unknownb0 != NONE)
	{
		s_25a380 *local_8 = (s_25a380 *)local_2;
		point3f local_9;
		vector3f local_10;
		function_b9dd0(local_2->unknownb0, &local_9);
		vector3d_from_points3d(&local_0->position, &local_9, &local_10);
		if (local_8->field_b4 > length_sq3f(&local_10))
		{
			if (function_1f8660(arg_0))
			{
				function_1f86a0(arg_0);
			}
			if (!local_2->unknownd1)
			{
				function_26c180(arg_0);
				local_8->field_c0 = local_0->unknown27c.point;
				local_2->unknownd1 = true;
			}
		}
		else
		{
			real local_11 = local_2->unknownd1 ? local_8->field_bc : local_8->field_b8;
			point3f local_12;
			vector3f local_13;
			function_210850(&local_8->field_c0, &local_12);
			vector3d_from_points3d(&local_12, &local_9, &local_13);
			if (!(length_sq3f(&local_13) > local_11) && local_0->unknown040)
			{
				long local_14;
				s_type_c3b527 local_15; /* 0x26bfa0 fills only the point */
				function_26bfa0(local_2->unknownb0, &local_14, (s_location_view *)&local_15);
				if (function_1f4460(arg_0, &local_15, local_14, local_2->unknownb0, false) && local_8->field_b4 > 0.f)
				{
					local_0->unknown4cc = (real)sqrt(local_8->field_b4) * 0.75f;
				}
			}
		}
		function_1a8220(arg_0, 3, 1, 3, 1, 0x2f, 3);
		local_0->unknown480 = false;
	}
	if (local_2->unknown83)
	{
		long local_17 = real_to_long(g_510c54->field_2_3 * 2.f);
		if ((short)local_17 > g_4f55d0->unknown22)
		{
			g_4f55d0->unknown22 = (short)local_17;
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

struct s_258cf0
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
void *function_1e5380(long actor_index);
short function_cccd0(long unit_index, short grenade_type, short delta);
bool function_1fb360(long unit_index, short recording_index, long flags);
void function_b7360(long object_index);

#pragma inline_depth(2)
// The command fields are read through `command` and the two reference validations through the datum
// itself: retail reloads the reference after each validation call instead of keeping it across.
// HELD (needs the owner's OK): the datum's command fields as one `s_cs_order command;` member read as
// `cs->command.x` everywhere (no union) also matches, but renames five field reads in 0x258880 (same code).
// @retail 0x258cf0
short __stdcall function_258cf0(long arg_0, long arg_1, s_cs_state *arg_2, long arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_cs_datum *local_1 = cs_get(arg_3);
	s_258cf0 *local_2 = (s_258cf0 *)arg_2;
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
			function_259e70(arg_3);
			break;
		}
		switch (command->type)
		{
		case 0:
			local_2->field_0 = (short)command->unknown04;
			success = true;
			break;
		case 17:
			if (!function_25ab50(local_1->command.second_reference))
			{
				break;
			}
		case 15:
		case 16:
			if (!function_25ab50(local_1->command.reference))
			{
				break;
			}
			{
				success = function_259ec0(arg_0, arg_3);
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
			if (!function_25ab50(local_1->command.second_reference))
			{
				break;
			}
		case 1:
		case 19:
			if (!function_25ab50(local_1->command.reference))
			{
				break;
			}
			if (local_0->unknown018 != NONE)
			{
				success = function_259ec0(arg_0, arg_3);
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
			*(s_type_c3b527 *)((byte *)local_2 + 8) = cs_point_get(command->reference)->point;
			local_2->field_3 |= 0x40;
			success = true;
			break;
		case 4:
			{
				function_b9dd0(arg_1, &local_2->field_18);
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
					function_1f86a0(arg_0);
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
					local_9 = real_to_long(g_510c54->field_2_3 * 0.33f);
				}
				local_2->field_8 = (short)local_9;
				local_2->field_0 = (short)real_to_long(g_510c54->field_2_3 * 2.f);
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
				local_2->field_0 = (short)real_to_long(g_510c54->field_2_3 * 2.f);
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
				byte *local_14 = (byte *)function_1e5380(arg_0);
				if (!local_14 || !function_25ab50(local_1->command.reference))
				{
					break;
				}
				s_cs_point *local_15 = cs_point_get(command->reference);
				function_cccd0(local_0->unknown018, *(short *)(local_14 + 4), 1);
				local_1->unknown99 = false;
				*(s_type_c3b527 *)local_1->unknown9c = local_15->point;
				local_1->unknown9a = 0;
				short local_16 = command->selector;
				if (local_16 >= 0 && local_16 < 3)
				{
					local_1->unknown9a = local_16;
				}
				local_2->field_0 = (short)real_to_long(g_510c54->field_2_3 * 2.f);
				success = true;
				break;
			}
		case 9:
			{
				long local_19 = command->reference;
				if (local_19 < 0 || local_19 >= *(long *)((byte *)g_4e0350 + 0x198))
				{
					break;
				}
				short local_21 = named_entry_find((s_named_entry_owner *)g_4e0350,
					*(char **)((byte *)g_4e0350 + 0x19c) + local_19 * 0x28);
				if (local_21 == NONE)
				{
					break;
				}
				success = function_1fb360(arg_1, local_21, 0);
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
				function_b7360(arg_1);
				success = true;
				break;
			}
		case 20:
			function_26c180(arg_0);
			local_1->unknownd1 = false;
			((s_25a380 *)local_1)->field_c0 = local_0->unknown27c.point;
			local_1->unknownac = true;
			function_1f86a0(arg_0);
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
#pragma inline_depth(255)

// @retail 0x25aba0
void function_25aba0(long actor_index)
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
   function_258b60 takes the actor index in ebx and its callers stop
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
// score 21 (was 100): the loop keeps the next index in esi and the creature data in edi where retail swaps them,
// and ours steps the next index through edx where retail writes edi directly.
// Matched in a full build with stand-in SDK headers (was 21): the creature iterator step stores index first and
// then next_index in an if/else (retail's shape), and at both sites the ai data pointer is set in each arm of the
// flags134 test and tested for NULL after it.
// @retail 0x258b60
short function_258b60(long actor_index, cs_iterate_proc proc, long cs_index)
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

// @retail 0x259d90
short __stdcall function_259d90(long actor_index, long object_index, s_cs_state *state, long cs_index)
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
			function_1f4280(actor_index);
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

// score 399 (was 429): r261 case 4's dot written `facing.x * displacement.x` in every product; r130 kept the post-switch result as an if/else (same code); r160 layout cause found, no keepable form (see the r160 lines below); r137 case 2's turn-test dot through the existing dot_product2d; r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// m3 lane 2 r139 unchanged, its lines just above the marker; m3 lane 5 r233 unchanged; earlier 431, r173 case 20's squared lengths through length_sq3f; m3 lane 8 r220 unchanged.
// Earlier header line, a stack merged here in m3 lane 2 r139: 429 (was 431; r173 case 20's squared lengths through length_sq3f; m3 lane 8 r220 and m3 lane 11 r152 unchanged, their lines just above the marker): r130 kept the post-switch result as an if/else (same code); r160 layout cause found, no keepable form (see the r160 lines below); r137 case 2's turn-test dot through the existing dot_product2d; r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// Earlier header line, a stack merged here in m3 lane 4 r256: 429 (was 429; m3 lane 13 r147, m3 lane 5 r233, m3 lane 8 r220 and m3 lane 11 r152 unchanged, their lines just above the marker; earlier 431, r173 case 20's squared lengths through length_sq3f; two stacked header lines merged here, r147): r130 kept the post-switch result as an if/else (same code); r160 layout cause found, no keepable form (see the r160 lines below); r137 case 2's turn-test dot through the existing dot_product2d; r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// MiniMax S (11-20): no new form, no lower score (433): the prologue matches and the first difference is the switch's jump table, so every case body sits at another offset and the dispatch-default branch, the return placement and the timer and request scheduling differ.
// Earlier 433 (was 433): r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// Earlier note. r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// Earlier note: r209, r155, r116 unchanged (one note: a second header line further down merged, r116). The dispatch-default branch span, return placement and timer and request scheduling
// still differ. The 0x1c frame and entry register ownership agree.
// r209 unchanged. The dispatch-default branch span, return placement and timer and request scheduling still
// differ. The 0x1c frame and entry register ownership agree.
// Earlier: The dispatch branch span and timer/exit layout still differ. The 0x1c frame and entry registers agree. Earlier 479.
// Earlier score 433 (was 433): The dispatch branch span and timer/exit layout still differ. The 0x1c frame and entry registers agree. Earlier 479.
// MiniMax I (11-19): no new form, no lower score (433): the case-13 body still returns through its own 16-bit move instead of
// retail's shared 32-bit return-1 block, the turn-facing sum is still added in the other order, and the case-4 dot product is
// still computed with the vector helper from the other file where retail inlines it.
// Earlier note (433): The dispatch branch span and timer/exit layout still differ. The 0x1c frame and entry registers agree. Earlier 479.
// MiniMax E (11-16): no new form, no lower score (479): our body still runs eight bytes longer than retail's, so the jump table lands later; the two floats read from the actor view still reach the local through eax/ecx with the store before the lea, and the aggregate copy at +0x424 and case 4's direct facing reads are still not reproduced.
// MiniMax H (11-18): score 433 (was 479): the switch's cases now sit in retail's order and case 13 returns 1;
// what still differs is the shared return-1 block, which this build keeps at the end of the function where retail
// places it after case 0's body at the case-13 slot, the case-13 body, which returns through a 16-bit move
// where retail's is the shared 32-bit one, the turn-facing sum, which is added in the other order, the case-4
// dot product, which this build computes with another file's helper where retail inlines it, and the facing
// and colour copies, which choose the other registers. The turn-facing sum written with its terms in the other
// order measures 431, a gain of two, which is below the keep bar.
// m3 lane 14 r111 (fast with 0x110ab0; control 433 = full; aligned counts with the jump table cut off, control 126).
// What differs: the `if (local_3)` test sits after case 20 where retail places it after case 0, falling into case
// 13's return-1 epilogue (retail joins the two return-1 blocks there); case 20's else arm stores and reloads the flag
// where retail loads it into AL and jumps past the reload; case 5's `field_0 == 0` is one join where retail repeats it
// (with the EBX/EDI reloads) in each arm and shares case 0's `sete`; case 4 copies the facing; case 2 copies the turn
// facing as floats; case 6 folds its two flag sets into `or 0x69`; case 7/8's flag is normalised. Forms: case 4 reading
// the state's facing directly 611 (2400 B: actor EDI, state EBX); case 2's copy as an aggregate assignment 611; both
// 623 (2384 B); case 18's targets in nested two-use locals 583 (flipped too), with case 4 direct 609; those three
// together 616, with every form below 630 (2368 B; with EBX/EDI swapped back the rest is aligned 136); case 13 as the
// shared `local_30 = 1; goto` exit 481 (2404 B: the joined epilogue moves to the end with the test), as `break` 481,
// removed 481; case 0 moved after case 20 525, with case 13's goto 447; case 7/8's flag as `arg_1 == unknown018 ?
// unknown264 : true` 493 (case 7/8 then exactly retail's; match-only, as listed); case 5 as `!function_e70e0(arg_1) ? 0 :
// rate` 404 (retail's arm order, AX reused; NOT kept: arms swapped with the condition negated, match-only), as an
// if/else 592; the two together 494, with case 13's goto 474; the turn-facing products' operands commuted 433 (same
// code), the two terms swapped 431 (NOT kept: two lower); the 0x465 flag through a long cast 433 (2420 B); case 20's
// else as `&& !d1` / nested `if (!d1) local_3 = false;` 537/537 (2440 B); the flag as bool 433 (same code); case 21's
// target in a two-use local 433 (same code); case 20's iterator as data, index, datum_index 433; plain `return 1;` /
// `return 0;` exits 485 (2400 B), with the case 7/8 and case 5 forms 485.
// m3 lane 16 r120 (fast control 479 = full; all restored): every result goto as a plain `return 1;`
// frame 0x1c and entry agree. Dispatch span, planar copy and request flag stores differ.
// Earlier m3 lane 16 r120 (fast control 479 = full; all restored): every result goto as a plain `return 1;`
// / `return 0;` 483 (re-measured on this base); one `turn_facing` pointer for case 2's copy and publish (same code); case
// 2's aggregate copy, case 4's facing reads and case 18's and case 21's targets held across 0x25ab50, together 636
// (re-measured), with the plain returns 640; case 2 + case 4 only 639; cases 18 + 21 only 619. Each still gives the
// actor EDI and the state EBX (retail: actor EBX, state EDI, the state re-read from its argument slot after calls that
// take EDI, and that slot reused for case 18's first target and case 20's nearest distance).
// MiniMax C (11-14): no new form, no lower score (479 in the full build, 474 in the reduced one): the two
// floats read from [actor+0x6d4] and [actor+0x6d8] go into [esp+0x10] and [esp+0x14] in ours through
// eax/ecx with the store before the lea of the destination, in retail through ecx/edx with the lea first;
// the twelve-byte copy from [edi+0xc] into [actor+0x458] rotates the same way (ours edx/ecx/eax, retail
// eax/edx/ecx), and the case-2 dot product's first product is formed as the stack value times the field
// in retail and as the field times the stack value here (that order measures 477 in the full build, below
// the gain threshold). The body runs eight bytes longer than retail's, so the jump table lands later and
// the branches after it differ.
// MiniMax A (11-12): the case 2 dot product's terms in retail's order, `local_6.x * local_0->unknown290.i +
// local_0->unknown290.j * local_6.y` (the x term first, the y term second): the full build goes 479 -> 477
// (2404 bytes); the reduced image reads 474 before the change and 477 after it, so the gain holds in the
// full build only; left: retail's aggregate copy at +0x424, case 4's direct facing reads, case 18's held
// references, case 14's block after 21, case 6's two flag stores and the post-switch test laid out after
// case 0.
// MiniMax S (11-11): no new form, no lower score (479; 474 when only this function's own units are in the
// reduced image); our body is longer than retail's (eight bytes in that image), so the jump table lands later
// and every branch after it differs.
// Earlier 479 (was 479): earlier 477, 610, 469; fast with 0x110ab0 listed. Case 1 now tests `!(d > 1.f)`, retail's compare
// MiniMax I (11-15): no new form, no lower score (479): case 2's publication of the turn vector still copies the twelve
// bytes at +0x4d8 as one dword and two floats where retail copies three dwords through `lea ecx, [ebx+0x424]`; with the
// aggregate copy the body is 2396 bytes like retail's, but the whole layout moves and the score rises to 610, so the
// component copy stays.
// Earlier 479 (was 479): earlier 477, 610, 469; fast with 0x110ab0 listed. Case 1 now tests `!(d > 1.f)`, retail's compare
// earlier 610, 469; fast with 0x110ab0 listed. Case 1 now tests `!(d > 1.f)`, retail's compare
// MiniMax R (11-10): no new form, no lower score.
// Earlier 610 (was 469; fast with 0x110ab0 listed): case 1 now tests `!(d > 1.f)`, retail's compare
// (0x2594b5 `comiss xmm0, [1.0]; jbe 0x2597fa`, true for a NaN distance); `d <= 1.f` compiled to
// `comiss 1.0, d; jae`, false for NaN. The body is now 2396 bytes like retail, but the positional
// count rises because retail reloads the state there (`mov eax, [esp+0x38]; add eax, 8`, 0x2594a7)
// where ours forms `lea eax, [ebx+8]`, which moves every later line by one; revert this line if
// the score matters more than the NaN edge.
// Walk b2I (11-06), every block against retail 0x259430-0x259d33 (types 0-21 through the jump table
// 0x259d34, countdown tail 0x2594c6-0x259d2f): conditions, fields and widths, callees and their
// registers/stack arguments, constants (1.0, 0.0, 0.984, 0.7, 0.5, 1000.0 read from the XBE), the
// copy sizes and the exits all agree with the draft. Only the case-1 compare above differed in
// behaviour. Layout-only differences left: retail places case 14 after 21 (0x259a5d), the retail
// case 6 flag byte gets two stores (`or 0x29` at 0x259989, then `or 0x48` at 0x2599a1) where ours
// folds them to `or 0x69`, and the sums in cases 4 and 20 are written in retail's order
// (k+j)+i / (z2+y2)+x2, which dot3f and length_sq3f (i first) would change for floats.
// The frame agrees at 0x1c; retail computes the actor base in EBX
// and spills it at [esp+0x10] before the type dispatch, ours computes it in EDI just
// before its use and reuses EBX for the state pointer.
// Earlier: retail keeps the object index in EBX and pushes EBP and ESI before EDI, ours keeps the index in EDI and pushes EBP, ESI and EDI in the other order, so the prologue, the jump table and every case body differ; the actor/output acquisition and the length deficit remain.
// Earlier 478 (was 478): Frame 0x1c agrees; actor/state registers and first point home still differ; eight scope trials restored.
// Earlier: frame 28 agrees; actor/state registers and first point home still differ.
// Short completion 531; iterator name 505; first point name 505; short countdown snapshots 505;
// deferred completion else block 505 (unchanged reduced preview 505).
// actor/state registers and the first point home differ;
// signed completion 502; direct point result 628; captured unit 503; direct state access 502; inline depth one 502; staged alignment 503; staged squared distance 502.
// Unsigned result 502; completion-test result 712; native unit predicate 490; iterator initializer 490;
// first/facing countdown values 636/621; planar memcpy 502; facing vector value 483;
// unit plus iterator 490; facing plus unit 486; facing plus iterator 486.
// Actor-position cursor 478; actor-facing cursor 574; facing-output cursor 573; state-flag cursor 510;
// actor handle 478; position/facing 574; position/flags 510; combined subobjects 597.
// Native actor/command/state record references, their pairs and all three 478 each;
// actor/command/state pointer role names 478. All eight restored. Canonical state type
// and canonical direct output in both callbacks 478/478, restored.
// Native actor scalar/vector/both members 484/478/484; shared short/native command selector 583/552;
// post-dispatch result 646; shared length producer 478 (grouping diagnostic restored); complete facing mask 609.
// Uninitialized first point, case-four point/vector, both groups, all spatial buffers,
// planar buffers, first plus planar, iterator and all workspaces at entry: 478 each.
// Complete facing CRT copy, twice-used selected target and consistent vector-before-enable publication: seven
// separate/composite forms 478 each; constant-first distance admission 478. Original body restored;
// actor/state registers and first point home remain.
// Position/distance/motion/alternate-motion helper inline and noinline declarations 478 each.
// Shared point/displacement/both workspaces 479/478/479; point or displacement
// with shared planar direction 479/478, all three 479; case-twenty point or
// displacement sharing 478/478. Opening workspaces and every call restored.
// Round 377: Complete pending-result bool/byte/short/long 603/603/637/632;
// entry-initialized pending results 605/605/636/631 (fast control 478). Boolean
// forms reach retail length but preserve actor/state reversal and regress.
// All result producers, iterator, facing value and original update graph restored.
// Single-bit equality tests across dispatch/clear/tail, separately and combined,
// and one shared case flag observation: eight forms all 478. Original body restored.
// Round 237: native state bit updates 488; actor/command/both at uses 1149/940/1417;
// actor-state/command-state/all receivers 1149/940/1417; both getters with bit updates 1438
// (fast control 491; full 478). Actor/state and first-point homes remain; all restored.
// Round 240: Internal turning-result byte/short/long 491/491/491; facing-completion
// byte/short/long 491/583/584; both short/long 583/584 (fast control 491, full 478).
// Actor/state ownership and first point home persist; original predicates restored.
// Round 175: consistent case-disjoint position/displacement/planar-direction names,
// seven family subsets and all with iterator/completion/result names, 491 each
// (unchanged reduced control 491; full 478). Original lexical identities restored.
// Round 31: conditional failure producers for spatial/countdown/both admissions 491/604/604;
// scalar-predicate admissions 631; spatial+scalar 631; countdown+scalar 611; all 611; all with Boolean completion 611.
// Reduced control 491 versus full 478; original default, all decision producers and complete body restored.
// Round 174: coordinated animation/state-query inline and noinline contracts,
// each boundary and four paired forms, 478 each; all provider declarations restored.
// Actor/state ownership and first point home remain.
// Round 259: separate inline/noinline declarations for the dispatch, facing, animation
// and notification callees 491/491/491/491/491/491/491/491 (fast control 491, full 478).
// All declarations and every call restored; actor/state and first point homes remain.
// Round 262: reference-check/state-publication/secondary-motion/request-admission
// inline and noinline declarations 491/491/491/491/491/491/491/491 (fast control 491; full 478).
// Every declaration and complete callback body restored; actor/state and point homes remain.
// Round 280: Entry-produced return result short/long with zero/one defaults 491 each; byte/bool with
// zero/one defaults 642 each (fast control 491, full 478). Original return storage, completion byte and
// actor/state acquisitions restored.
// Round 218: Nearest/candidate/distance scalar role names, seven subsets, 491 each; all three
// uninitialized at entry 491 (reduced control 491, full 478). Actor/state ownership and first point
// home remain; original scalar lifetimes restored.
// Round 312: first/second/both request receivers at uses 489/491/489; physical selector alone/first/second/both
// 491/489/491/489; both receivers and selector with the two-stage native flag value 491 (reduced control 491,
// full 478). Two-point reduced gains rejected; every receiver, physical declaration and original body restored.
// Round 322: Shared vector assignment at turning/state/current publication subsets 1-7: 566/586/624/618/632/639/639; all plus facing initialization 618 (fast control 491). All original vector copies, helper boundaries, case order and body restored; actor/state ownership remains.
// Round 238: complementary dispatch-ready/same-unit/facing-incomplete decisions, seven
// subsets 491/491/491/493/493/493/493; all as long 583 (fast control 491; full 478).
// Original internal decisions, byte completion, iterator and every vector/call restored.
// Complete actor-object/motion/position observations, seven subsets and case-owned position with both other
// values: 629/624/645/617/637/667/674/653. Original complete executable source restored.
// Round 469: Facing before pure displacement/all three planar aggregates/iterator object
// field uniformly at uses in seven subsets, then all with facing aggregate: 492/620/621/491/492/620/621/513.
// Isolated turning/animation/motion constructors and pairs, then turning/all with facing
// aggregate: 591/506/506/612/600/514/512/513. Turning construction restores actor/state ownership and point +0x10
// but regresses; constant-first distance/common result exit on turning/all graphs: 591/629/620/616.
// Original complete body restored; actor/state ownership and first-point home remain.
// Round 327: Complete pending-request arm orders 6/18/14/21, 6/21/18/14, 6/14/18/21, 18/6/21/14,
// 18/21/6/14, 21/6/18/14, 14/6/18/21, 14/21/18/6 give 471/474/469/480/476/480/472/480. Order
// 6/14/18/21 retained at 469 by ordinary full validation; all arm bodies remain unchanged.
// Round 331: Separate scalar initialization of turning/animation/motion planar copies, subsets 1-7:
// 591/502/612/490/600/510/620; all with Boolean completion 620 (fast control 485; full 469). Original
// copies and complete body restored; turning forms recover the entry but regress overall.
// Round 273: On the recovered turning-constructor register prefix, coherent
// admission/alignment/search workspace names in seven subsets and all with
// planar role names 591/591/591/591/591/591/591/591 (fast control 491; full 478).
// First point/prefix recover but later homes regress; original complete body restored.
// DH269: Independent timer/animation arm swaps 7/0, 9/10, 12/11, their pairs/all,
// 485,487,487,487,487,485,485; all with case 5 before the timer pair 502. Reduced control 485
// versus full 469; first +9 actor/state ownership persists. Original arms and entire body restored.
// Round 499: One candidate handle for query and publication, crossed with candidate/point scopes
// and both distance-comparison orientations: 490 each (fast control 485; full 469). Original
// observations, scopes, case order and body restored; actor/state and point homes remain.
// Round 223: Complete search arm before 1/4/7/0/5/9/10/12 gives
// 630/481/469/489/489/488/464/468; five-point gain rejected. On before-ten graph,
// first/both request receivers at uses and native bit updates alone/with both receivers
// 481/481/502/489. Original body restored; actor/state and first point homes remain.
// Round 335: Complete turning/alignment/both-distance product parts, subsets 1-7,
// 485 each; all parts const 485 (fast control 485; full 469). Actor/state allocation
// and first point home remain; all original products, cases and body restored.
// Round 305: Actor/command/state/completion initialization orders C-A-S-R, S-A-C-R, A-S-C-R, C-S-A-R,
// S-C-A-R, R-A-C-S, R-S-A-C, R-C-S-A: fast 614/485/485/614/614/502/502/616 against control 485.
// Original full 469 body restored; actor/state and point homes remain.
// M294: Query/count-state arm orders 9/10/11/12, 9/11/10/12, 9/11/12/10, 10/9/12/11,
// 10/12/9/11, 11/9/10/12, 12/9/10/11, 12/11/10/9:
// 469/469/469/469/469/472/469/472. Original complete executable source restored.
// Round 517: Complete facing fields at uses, existing dot and both squared-length helpers, subsets
// 1-7: 505/470/496/469/505/470/503; direct fields with threshold-first comparison 505. Original
// facing value, helper boundaries, all sums and body restored; actor/state ownership and first-point
// home remain.
// Round 359: Complete spatial/countdown arm priorities 4/0/7/5, 7/4/0/5, 0/4/7/5,
// 5/4/7/0, 0/5/4/7, 7/0/5/4, 5/7/0/4, 0/7/4/5: 469/473/469/478/478/492/476/473.
// Original arms and full body restored; actor/state ownership and first-point home remain.
// Round 361: Complete case-one/fallthrough group after arms 4/7/0/5/9/10/12/11:
// 625/618/618/624/620/628/618/613 (fast control 485; full 469). Original full
// case graph and body restored; actor/state ownership and first-point home remain.
// Round 363: Complete native CRT vector publications turning/state/current, subsets 1/2/4/3/5/6/7
// 485/485/485/485/485/485/485; all with facing input copy 485 (fast control 485; full baseline 469). Original
// transfers and body restored; actor/state registers and first-point home remain.
// Round 365: Native command target/range/readiness fields, subsets 1-7, and all with the
// existing actor perception view: 485 each (fast control 485; full 469). Original complete
// record layout, observations and executable body restored; actor/state and point homes remain.
// Round 200 (m3 lane 3): case-1 test as `if (d > 1.f) local_3 = false;` 610 plain (retail's
// comiss xmm0, [c]/jbe and retail length 2396, but the positional compare shifts a line); case-5
// ternary as if/else 499 fast (loses the movsx store); case 7/8 arm last (retail lays it before the
// shared sete tail) 492; that with the case-1 test 613; dot terms `x*i + j*y` 484, `i*x + j*y` 484
// (fast control 485). All restored.
// B384: Complete branch-produced spatial/countdown/scalar completion values, subsets 1-7,
// then all with canonical Boolean completion: 469/665/480/665/480/688/688/688. Original value producers,
// cases, iterator, facing copy and complete body restored; actor/state and first point homes remain.
// Round 40 (lane 17, fast; control 485, full 469): plain `return 1;`/`return 0;` for every result
// goto 500; the case 7/8 bool written in its test 515 (2372 bytes); case 1 as `!(distance > 1.f)` 622
// (2384 bytes); the last arm's two actor stores swapped 484 (same store order emitted); case 1's
// helper argument and the facing callback argument through the state local 485. All restored.
// Round 64 (lane 10, fast only, under a builds-differently CAVEAT, so these are not plain scores; control 485, full 469): retail's case table order is 1, 2.., 4, 7/8, 0, 13 (the exit), 5, 9, 10, 12, 11, 6, 18, 21, 14, 20, with the tail after case 0 and the sete
// shared by every `== 0` result. Case 14 moved before 20 491 (2400); with `!(distance > 1.f)` 615 (2396, masked aligned 101); that comparison alone or as an if 622 (2384, masked 94, retail's
// comiss with the memory constant); an explicit case 13 before 5 485 (same code); command before actor 614; the result first 502 (frame 0x20).
// F364: Native command-record lookup, global/explicit pool input, pointer/reference
// returns and ordinary/forced boundaries: 485/485/485/485/485/485/485/485 (fast control 485). Original shared
// lookup, record and callback restored; actor/state ownership and first-point home remain.
// Round 40 (m3 lane 18, fast; control 485, full 469): retail's case-block order 1, 2.., 4, 7/8, 0, 5, 9, 10, 12, 11, 6, 18, 21,
// 14, 20 (from its jump table) 491; case 20's point and vector declared outside the iterator loop 485; case 1's point declared
// at the case top 485; the result declared after the other locals 485; the state local for case 1's point and the facing
// call, declared after the flag 485. Retail's actor (EBX) is spilled to [esp+0x10] and that slot is shared with the case
// 1/4/20 points; ours keeps the actor in EDI, which 0x210b60's EDI argument clobbers in case 1, so its slot cannot be shared.
// B416: Completed search-scan/candidate-geometry/selected-target-geometry lifetimes,
// seven subsets then all with complete search role names: 485 each (fast control 485;
// full baseline 469). Original complete body restored; actor/state and first-point homes remain.
// B418: Real state bitfields at dispatch/tail/secondary observations, seven subsets
// and all with raw member tests: 485 each (fast control 485; full 469). Original
// type and body restored; actor/state registers and first-point home remain.
// B420: Complete structured outcome gates the post-dispatch continuation,
// completed/pending in bool/byte/short/long: 766/766/726/718/694/694/672/668.
// NOT kept: no exact match; original complete body restored.
// B423: Both nearest-candidate/selected-target range admissions classified as in/out
// bool/byte/short/long, 469 each at 2400/2396. NOT kept: no exact match;
// original thresholds, squared sums, iterator, publications and full body restored.
// B428: Native overlap-safe turning/animation/motion input transfers, seven subsets
// and all with the default direction transfer: 541/603/610/601/580/611/615/621 (fast control 485;
// full 469). NOT kept: all regress; original input copies and whole body restored.
// Actor/state ownership and first-point home remain.
// B430: Existing byte-flag writers at classification/request/motion publications,
// masks 1/2/3/4/5/6/7: 488/485/488/485/488/485/488; all plus pooled flags 513
// (fast control 485; full 469). NOT kept: no match or gain; original body restored.
// M3 lane 13 r63 (fast, control 485, masked aligned 167; restored): case 1 as `if (d > 1.f)` 622 (2384, masked 159); the facing fields written at each use 519 (2368, masked 142); the existing dot3f for case 4 508 (2368, masked 133); both with dot3f
// 656 (2356, masked 128); with field writes 639 (2368, masked 137); the state local first 485 (same code); case 14 before 20 491 (2400, masked 178), with `!(d > 1.f)` 615, with dot3f 508 (masked 124), all three 644 (masked 121). The callee store
// from 0x258cf0's note 485 (masked 215), with the fields 639 (masked 186): retail keeps the reference across 0x25ab50 at cases 18 and 21, so those would need a local. Retail lays the post-switch test right after the case 7/8 and case 0 `sete` tail.
// Y595: Complete turning/fallback normalization admissions, positive/complementary bool/byte/short/long results:
// 469/469/469/469/469/469/469/469. NOT kept: no byte equality; original complete body restored.
// B432: Native counted turning/state/current vector publications, seven subsets,
// 560/581/625/608/615/622/620; all with facing input loop 597. Turning-only recovers
// actor/state and point +0x10 but regresses. Original aggregate copies and full
// callback restored; actor/state/point homes, later geometry and tail remain.
// B434: Four untried nested subtype orders 0/2/1, 1/0/2, 1/2/0, 2/0/1; pending-first
// state arm; classification default refinements; combined graph: seven fast 485; shared
// classification phase 488 (fast control 485, full 469). NOT kept: no gain; original body restored.
// B436: Both live countdown computations in int/long/short/word storage, mutable/readonly:
// 615/615/615/615/469/469/469/469 on the retained request graph. NOT kept: no exact
// storage form or gain; signed admissions and gated observations preserved, original body restored.
// B438: Candidate-handle sentinel admission, positive/complementary bool/byte/short/long:
// eight fast 485 (unchanged reduced control; full 469). NOT kept: no exact lifetime
// form or gain; original body restored. Actor/state and first-point homes remain.
// B441: Complete state/actor arm after query/request arms 9/10/12/11/6/14/18/21:
// 500/501/502/499/497/497/500/507 (fast control 485; full 469). NOT kept: all regress and shorten
// away from retail; original complete body restored. Actor/state and first-point homes remain.
// B443: Native/CRT turning-anchor snapshots before/after the point query,
// with original/early facing capture: 502/502/517/517/500/500/517/517. NOT kept: all regress
// and grow to 2420 bytes; early facing grows frame 0x1c to 0x28.
// Original anchor observations/facing/full body restored; actor/state and first-point homes remain.
// Round 66 (m3 lane 14, fast with 0x110ab0 listed, which removes the reduced build's caveat and gives the full 469; alone
// the reduced image gives 485): case 1's point read through the state local 469 and the state read through the parameter at
// every use 469 (same code: retail reloads the parameter there, `mov eax, [esp+0x38]`, where ours forms `lea eax, [ebx+8]`);
// case 1 as `!(d > 1.f)` (retail's NaN-true `jbe`) 610; plain returns in place of the result/goto exits 493; the command
// script looked up before the actor 617. A register-masked aligned diff of the baseline gives 152 (case 4's facing copy, the
// countdown tail and retail's duplicated `if (result) return 1` epilogue).
// M3 lane 11 r71 (fast, control 485 at 2396 bytes; plain 469 at 2400). No state local, every use through the
// parameter 485 (same code); the result as bool 485 (same code); actor and datum written directly from the pools 485
// (same code); the two remaining parameter uses through the local 485 (same code); the case 7/8 bool written at its
// condition 515 (2372); case 1 as an if setting the result false 622 (2384). Diagnostics, not kept: extra actor or
// state references before the post-switch test 630-710, any such `if` moves the result into BL and leaves the actor
// and state registers swapped. Left: actor EBX and state EDI for ours EDI and EBX, and the post-switch test's layout.
// Y610: Paired countdown/state-byte/motion-direction lvalue identities,
// subsets 1/2/4/3/5/6/7, then all with actual classification-byte identities:
// 590/500/577/590/588/500/588/604 (fast control 469).
// NOT kept: no exact identity-form match; original complete body restored.
// Round 66 (m3 lane 14, fast with 0x110ab0 listed, which removes the reduced build's caveat and gives the full 469; alone
// the reduced image gives 485): case 1's point read through the state local 469 and the state read through the parameter at
// every use 469 (same code: retail reloads the parameter there, `mov eax, [esp+0x38]`, where ours forms `lea eax, [ebx+8]`);
// case 1 as `!(d > 1.f)` (retail's NaN-true `jbe`) 610; plain returns in place of the result/goto exits 493; the command
// script looked up before the actor 617. A register-masked aligned diff of the baseline gives 152 (case 4's facing copy, the
// countdown tail and retail's duplicated `if (result) return 1` epilogue).
// MiniMax B (11-06) round 2: no new form, no lower score (469); the only variant the permuter
// found in this file is the argument swap on the recording call, which belongs to 0x258cf0 and
// raises this function to 485 when it is applied together with the field rewrite, so it is not
// kept; the actor and state pointers still take the exchanged registers and the first point
// still sits at +0x1c where retail keeps it at +0x10; the body is unchanged.
// MiniMax B (11-06): no new form, no lower score (469); the actor and state pointers still take
// the exchanged registers (ours EDI for the actor and EBX for the state, retail the other way
// round), the first point still sits at +0x1c where retail keeps it at +0x10, and the post-switch
// test and the countdown tail keep our layout; the case-1 point read, the plain returns in place
// of the shared exit and the command script lookup before the actor all stay at 469 or worse,
// so the body is unchanged.
// Round 179 (m3 lane 4, fast with 0x110ab0, 0x258cf0, 0x25a130 and the file's matched functions, plain-confirmed):
// kept: case 2's turn-command vector published through the existing vector3f_assign into `unknown424.vector` from a
// `turn_facing` pointer (in place of the aggregate copy) 610 -> 479 (2404 bytes): the actor takes EBX and the
// state EDI as in retail, the first point moves to +0x10 and case 1 reloads the state from its home as retail, so the
// prologue, the dispatch and case 1 agree; first difference +0x51. Tried, not kept: the same three member stores
// written out 466 (2400 bytes; that is vector3f_assign's body by hand), with two pointers 466; case 2's planar copy by
// components 615, as two scalar stores 615. On the 466 form: case 4's facing read at each use (retail's form there)
// 636 and case 18's two point references held in locals across the 0x25ab50 calls (retail's command reads then agree
// one for one) 618, both 628: each gives the state EBX again; the tail's current-facing publication per component
// 576, with both 551; the case 2 dot's terms i-first in four operand orders 464, j-first in three 466; the case 7/8
// flag as `c ? true : byte` or an if/else 475; plain returns for the three goto exits 474. Left: retail's aggregate
// copy at +0x424 (`lea ecx`), case 4's direct facing reads, case 18's held references, case 14's block after 21, case
// 6's two flag stores and the post-switch test laid out after case 0.
// m3 lane 2 r70 (fast with the file and 0x110ab0; control 479, aligned 199, masked 135): case 6's `|= 0x29` moved ahead of the
// two 1000.f stores 479 (same code: ours still folds both into `or 0x69`, retail stores 0x29 and then 0x48); case 21's
// reference in a local across 0x25ab50 (retail's ESI) 617; with case 18's two references in locals as well 612; with case 2's
// aggregate copy and case 4's facing read from the state's fields too (retail's local forms in all four cases) 635 (2372
// bytes, masked 188); with case 7/8's flag as `arg_1 == actor ? byte : true` 632 (2368). Each flips the actor to EDI and the
// state to EBX. Lead: retail cross-jumps the `sete [esp+0x3c]` tails of cases 7/8, 0, 5 and 10 into one block that sits
// right before the post-switch test (case 9/12/20 jump past it to the test); ours keeps three setes and the test after case 20.
// m3 lane 16 r107 (fast with the file, 0x110ab0 and 0x25a130; control 479, aligned 146, masked 90; all restored): case 7/8
// ending with `break` when bit 4 is clear and falling into case 0's result 479 (same code); case 2's copy as an aggregate
// assignment through a named destination pointer 610 (retail's `lea ecx, [ebx+0x424]` copy, actor/state flip); case 5's
// result written in each arm 634 (2416 bytes); case 20's iterator set up as data, index, datum_index (the order of ai.cpp,
// game_loop.cpp and teleporters.cpp) 479 (retail's store order, aligned 145, masked 89; may repeat the listed "iterator
// initializer"); with the distance limit read after it 479 (aligned 146); cases 9 and 11 as `local_0->unknown018 == arg_1`
// 479 (retail's `cmp [ebx+0x18], reg` in both, aligned 144, masked 88). The last two leads are retail's forms but move no
// positional line while the body is 8 bytes long. Case 6's two flag stores (compile-only): `|= 0x29; |= 0x48`, bitfield
// sets and inline set-up helpers all fold to `or 0x69`; only a branch between the two sets keeps retail's second store.
// NOT kept (coordinator review, MiniMax A 11-12): 479 -> 477 is under the keep bar (8+ on a function still above 30); the body is main's again.
// P423: Complete case four after 9/10/12/11/6/14/18/21:
// 483/483/483/470/470/470/476/472. NOT kept: the 470 forms move the case away from its
// retail position; no byte match. Original complete callback restored.
// T95: Native entry and first point now agree; first +0x51 is a branch displacement.
// Motion/animation/both last-consumer scopes 479/479/479; paired final planar
// memcpy/memmove 479/479; state/current/both existing vector setters 565/592/594.
// NOT kept: no exact transfer-form repair; original complete body restored.
// P433: Explicit case-thirteen/default completion to the sole return before
// 1/4/7/0/5/9/12/20: 621/621/621/621/621/621/621/621. NOT kept:
// native length recovered but entry registers regress; original callback restored.
// T99: Real animation-to-countdown fallthrough group before outer cases
// 4/7/9/10/12/11/6/14: 475/483/479/483/483/483/468/474.
// NOT kept: the 468 form needs the selected group placement without byte
// equality; original complete case graph and countdown comparisons restored.
// P444: animation planar setter 501f; motion planar setter 494f; turning planar setter 490f; fallback planar setter 633f; case-four array difference 479f; nearest-candidate array difference 479f; retained-target array difference 479f; facing-input vector setter 627f.
// NOT kept: native entry remains, but planar/case/exit transport does not match; original complete body restored.
// P446: Actual case-five request, animation query, native mode, both subtype results, case-18/21 admissions and secondary-countdown producer;
// 479/479/479/479/479/479/479/479. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// P449: Primary countdown, actor, animation release/index, facing, turn, delay and motion decisions:
// 479/479/479/479/479/479/483/479. NOT kept: no exact scratch-register or completion-tail repair.
//
// Earlier note: the body gives the actor EBX and the state EDI as retail but is 20 bytes long (case 2's facing
// copy, case 4's facing reads, case 7/8's flag, the +0x465 byte); the 2396-byte forms exchange the two registers unless
// case 21's state use after the 0x1c1080 call reads the parameter's stack home (r238 below).
// M3 lane 16 r114 (fast with the file and 0x110ab0; control 479, aligned 215; all restored): the +0x465 flag as `c ? 1 : 0` or
// through a long cast 482 (2408 bytes: retail's `mov eax, 1` / `xor eax, eax`, aligned 214, four bytes longer); case 18's two
// references in two-use locals under nested tests 619 (2400 bytes; actor EDI, state EBX); case 21's reference in a two-use local
// under a nested test 479 (same code); case 4's facing from the state's fields 627 (2384 bytes); case 2's vector as an aggregate
// assignment 610 (2396 bytes); cases 9 and 11 as `local_0->unknown018 == arg_1` 479 (aligned 213), the iterator set up data,
// index, datum_index 479 (aligned 214), both 479 (aligned 212); all of these together 636 (2372 bytes, aligned 296), cases 18,
// 4 and 2 alone 636; on that set the state pointer declared first 636, the script and state ahead of the actor 640, the result
// flag first 640; the state pointer declared first on this body 479 (same code). Each retail-shaped form of cases 2, 4 and 18
// still exchanges the actor and state registers, and no declaration order brings the actor back to EBX.
// P467: Sole-return success default with redundant success assignments removed,
// short/long/byte/bool at entry 604/604/630/630, after lookups 605/605/631/631.
// NOT kept: all regress; wide forms reach 2396 bytes but lose native entry allocation.
// Existing actor Boolean observations/control publications/spatial inputs, seven
// canonical-field subsets: 479/482/482/479/479/482/482; all with the existing
// perception accessor 625. NOT kept: no equality or gain; publication forms grow
// to 2408 bytes. Original complete callback restored; later copy and exit carriers remain.
// m3 lane 3 r241 (fast with the file and 0x110ab0, which agrees with the full build here; all restored): case 6 with
// g_5023fc read at each use (no local copy) 478 (2400 B: `or byte ptr [eax+0x22], 0x69` in place); on it case 7/8's
// one-use flag folded into its `if` 473 (2396 B, retail's length; alone on main 478, but retail computes that flag as a
// value before the bit-8 test, `mov al, 1` / `mov al, [ebx+0x264]`, so main's local is retail's shape and its removal
// was not kept), with the listed `c ? true : byte` flag instead 474 (2396; alone 477, re-measured); on the 473 form the
// `local_21` block's `unknown456 = true` before the 0x458 copy 471 (a statement order: match-only lead; retail stores the
// byte between the copy's second and third dwords). On 471: the 0x454 store before the copy in the field_3 & 1 block 471,
// in the `local_21` block 480, the 0x465 flag before the 0x464 byte 471, the 0x470 pair before the 0x468 pair 479, the
// `field_3 |= 8` first 488 (2380 B). Also: case 6's flags through a named byte (`flags = x | 0x29`, two stores) 617
// (actor and state exchange registers), the 0x48 set after the state flag and the global store 482 (two `or byte
// ptr` RMWs, not retail's load / two stores), on the 478 form 482; case 5's tick reset as an if/else 618; the
// post-switch bit pair as `(field_3 & 3) == 3` 598; case 0 as `!field_0`, case 20 as `!(ac || d0)`, case 18's global
// at each use and the 0x1c/0x20 store order all the same code as their bases. A per-bit bitfield view for the 0x48
// set still folds to `or 0x69` (same code).
// Round 198 (m3 lane 4, fast with the file and 0x110ab0, control 479 / aligned 199; all restored): every arm through
// the existing local_2 for arg_2 479 (same code); the 0x456 flag stored after the 0x458/0x454 copy 480; g_502400
// typed `short *` 479 (same code). LEAD (match-only: case order and swapped arms): retail's jump table puts the case
// blocks in the order 1, 2/3, 4, 7/8, 0, 5, 9, 10, 12, 11, 6, 18, 21, 14, 20 with case 0's compare as the shared
// tail that falls into the post-switch `if (local_3)` test. Case 14 after case 21 481 (aligned 185); + case 7/8's
// flag as `arg_1 != actor->unknown018 ? true : unknown264` 477 (2400 B); as `arg_1 == actor->unknown018 ?
// unknown264 : true` 476 (retail's branch shape there, aligned 174); + case 5 as `!function_e70e0(arg_1) ? 0 :
// rate` 476 (aligned 167); + case 0 moved to the end of the switch 445 (2408 B, aligned 148: the post-switch test
// then sits after case 0 as in retail); + cases 9 and 11 as `local_0->unknown018 == arg_1` 445 (aligned 146). On
// that 445 form: case 5's result written in each arm 635; case 4's facing read from local_2->field_c 578 (2396 B,
// retail's length, but the actor takes EDI and the state EBX); with case 20's two distances written per component
// from the actor's +0x238 579 (still flipped); case 10 as `unknown8c == false` 445 (same code); case 0 back after
// case 7/8 with 7/8 breaking on a clear bit 4 and falling into it 476 (2400 B).
// M3 lane 15 r89 (fast with 0x110ab0; control 479; all restored): case 4 reading the state's facing directly (no `facing`
// copy, retail's form) 627 alone at 2384 B (first +0x9: the actor and state exchange EBX/EDI); that with the state alias
// `local_2` declared ahead of the actor 627 (same code); case 14's block moved after case 21 (retail's jump-table layout:
// 1, 2-group, 4, 7/8, 0, 5, 9, 10, 12, 11, 6, 18, 21, 14, 20) 481 (the case 14 block then sits where retail's does; case
// 18's registers rotate and an alignment pad appears), with cases 9 and 11 as `local_0->unknown018 == arg_1` 481; the result
// flag `local_3` as `bool` 479 (same code).
// M3 lane 15 r92 (plain unless marked; the fast image is not faithful here: fast control 474 at 2400 B against the full
// 479 at 2404 B): case 4 with the facing read from the field at each use, no aggregate copy, 627 (2384 B; fast 467 at
// retail's 2396 B: the copy is retail's missing 8 instructions, but the full build then gives the actor EDI and the
// state EBX from +0x9); the facing through a const pointer 627; that with `displacement` declared first 627; case 4 as
// `dot3f(&local_2->field_c, &displacement)` 627 (retail's k, j, i product order); dot3f with the operands swapped 627.
// M3 lane 16 r129 (fast with 0x110ab0, confirmed plain with the file; control 479, aligned 199, register-masked 146).
// Kept (behaviour, count unchanged): case 4's dot and case 20's two squared distances written i, j, k. VC emits these
// three-term float sums in the reverse of their written order, so the k, j, i spellings compiled to (i + j) + k
// where retail computes (k + j) + i (0x259771-0x2597ad, 0x259ae5-0x259b2b, 0x259b93-0x259bde); written i, j, k all
// three now round as retail's, and case 20's two blocks are retail's instructions and registers: 479 (aligned 172,
// register-masked 131; the case 20 change alone 168/133). The walk above that called these sums retail's order read
// the source, not the compiled code. On the case 2 aggregate copy (610, re-measured, actor EDI and state EBX): case 18's
// targets in nested two-use locals 612 (2400 B); case 21's target in a nested local 610 (same code); the +0x465 flag
// as `c ? 1 : 0` 610; cases 9 and 11 as `local_0->unknown018 == arg_1` 610; case 6 with g_5023fc read at each use 610
// (same code); case 1's point at function scope 610 (same code); case 4's facing read from the state's fields 639 (as
// listed). Every one still gives the actor EDI and the state EBX.
// Two-field planar initializers at the animation release, turning and fallback sites 501/488/494;
// release+turning/release+fallback/turning+fallback 502/509/503; all three 510; separate component assignments
// at all three 510. NOT kept: component transfers grow the body to 2412 to 2440 bytes against retail's 2396;
// the first difference is still the dispatch displacement at +0x51.
// cases 7/8 fall through to 0 479;
// cases 7/8 else-break then fall through 479;
// grouped timer cases 611;
// case 1 commits completion first 619;
// case 1 commits pending first 619;
// case 5 falls through to 0 479;
// cases 7/8 fall through with direct case 1 completion 619;
// case 5 falls through with direct case 1 completion 620;
// Original body restored.
// The 0x1c frame and entry ownership agree. The default branch span, animation
// copy registers and post-dispatch completion placement still differ.
// Case 20 inactive guard 488; existing target first 484; missing-target
// continue 479; missing-target and distance continues 479; for with a
// result-tested iterator and missing-target guard 479; inactive and missing
// guards 488; inactive guard with existing target first 487; clear completion
// from active-search or wait state 479. NOT kept: tied or longer forms.
// N408: Planar input transfers into animation/turn/fallback workspaces, memcpy 474/474/474,
// memmove 578/507/491. Animation pair through its named actor field 474. All three memcpy 474.
// Request bit setter for 0x29/0x48/both 453/445/452. NOT kept: copy forms tie or regress versus the
// reduced control 474. Setters increase length to 2416-2432/2396 bytes and give different store sequences.
// MiniMax R (11-17): no new form, no lower score (479): the switch's jump table still lays the case blocks out in the source's order rather than retail's (1, 2-group, 4, 7/8, 0, 5, 9, 10, 12, 11, 6, 18, 21, 14, 20), so the actor takes edi where retail keeps the state in ebx, and the rounds above record that no case order or arm spelling moves them.
// guarded pending tail 657; three facing branches 474; delayed facing first 578; negative delay admission
// 474; fallback point selection 478; carried turn admission 474; separate active timer paths 481; selected
// animation ticks 627. NOT kept: The delayed-facing branch forms tie the reduced control at 474. Selecting
// the fallback point by address reaches 2396 bytes at 478 in that image, but changes the load boundary and
// scores above the reduced control. The other variants regress.
// The dispatch span, state-bit completion layout and animation copy registers still
// differ. Shared subtype flags 479; subtype completion from the flag 618; incomplete
// subtype guard 479; signed tick-reset value 477; shared countdown/facing flags 479;
// retained selected object 479; facing scalars 627; playback admission guard 479;
// committed turn flags 475. NOT kept: the tick and turn forms shorten to 2400 bytes,
// but gain only two and four points and leave the dispatch span different.
// DH406: Direct completed returns for case 1 distance, case 4 facing, or the clear timer flag in cases
// 7/8 at 574/452/482. The three pairs 559/574/451; all three 559; all three with the default and case
// 13 sharing a return 619. NOT kept: every form regresses at 2416 bytes. The native full-width
// completion tail and dispatch span still differ.
// M3 lane 4 r215 (fast with the file and 0x110ab0, control 433, aligned/masked 111/75): kept, the selector read as the new typed
// command field (`local_1->command.selector`, three sites) and the 0x4d5 flag and the 0x6d4 vector through the actor view's typed
// fields, 433 each (same code). Measured: the command fields through an `s_cs_order const *` (0x258cf0's matching form), all of
// them 433 (same code), all but the two validation arguments 433 (masked 94); the result local as `long` 433 (same code: the
// returns stay `mov ax, 1` where retail has `mov eax, 1`); one to four extra referenced locals (diagnostic) 433 each (case 2's dot
// keeps its reassociated order); cases 9 and 11 as `local_0->unknown018 == arg_1` 432 (aligned 109, masked 73; one, not kept).
// Retail evidence for a lead: case 18 reads every value (unknown04, selector, both references, held across the two validation
// calls in [esp+0x38] and ESI) before the first store into the record, as an inlined setter taking them as arguments would;
// ours re-reads the references after the byte stores. Case 6's two ORs stay separate in retail (0x29, then 0x48 from the copy).
// M3 lane 4 r217 (fast; control 433, aligned 111, masked 75): case 2's turn vector as an aggregate copy with case 4's facing
// read from the state at each use 624 (2384 B, masked 61: retail's code there, actor EDI / state EBX); that with plain
// `return 1` / `return 0` exits and no result local 639 (2368 B, masked 75); with case 18's references in two named locals
// checked one at a time and case 6's flag byte named for two stores 624 (masked 54; case 6 still folds to `or 0x69`); case
// 18's named references alone 528 (2424 B, swapped); case 13 through the shared exit 478 (2400 B, masked 84).
// M3 lane 6 r203 (fast with 0x110ab0/0x258b60/0x258a00; control 433, aligned 117/118): retail sends case 13 and the
// default to one return-1 block that follows case 0 with the post-switch test, and cases 5 and 10 jump into case 0's
// `sete`. That reads as the test and epilogue copied into each case and merged back into the first copy. Ours places
// the test after case 20, whose else arm stores the flag and falls into the reload. Retail's short sibling 0x258cf0
// returns through `xor ax, ax`, so the 32-bit `mov eax, 1` here comes from the merged result path, not the type.
// Tried: a long return type (declaration, definition and the 0x258a00 call cast) with the result gotos 481 (2404 B:
// case 13 merges into the end block), the same with plain returns 481; case 20's else arm as one assignment
// `local_3 = unknownb0 == NONE || unknownd1` 527 (2432 B); local_2 declared ahead of local_0 433 (same code), and on
// the case 2 aggregate copy + case 4 direct facing base 623 (same as that base, 623: actor EDI / state EBX; with the
// two registers swapped back it is aligned 131 against the baseline's 117, so those forms are not retail's alone).
// The frame and entry ownership hold, with a longer dispatch branch and different
// copy-carrier registers. Release-direction assignment 433; requested and settled
// direction snapshots 519/433; release and delayed workspace names 433; inverted
// turn decision 433; byte turn decision 433; fallback value selection 589; named
// delay mode 518; staged turn-direction test 433.
// NOT kept: the equal scores leave the copy schedule and dispatch span different;
// the regressing forms disturb the entry register roles or lengthen the tail.
// M3 lane 5 r204 (fast with 0x110ab0; control 433; all restored): case 6's second OR through a signed char view 433
// (same code: still `or 0x69`); case 4 reading the state's facing at each use 611 (2400 B, re-measured on this base:
// actor EDI, state EBX); on it one, two or three unused locals in the case 611 each (same code: the exchange is not a
// symbol-count tie), the case 2 vector written as three member copies from the actor 611; `default:` joined to case
// 13's `return 1` 613 (2416 B).
// Further forms on the 433 base:
//
// MiniMax B (11-20): no new form, no lower score (480 measured, the line below still reads 433): the
// dispatch-default branch span, the return placement and the timer and request scheduling still differ. The
// selector orders tie at 433, the direct acknowledged return gives 477, and the case 2 turn vector as an
// aggregate copy with case 4's facing read from the state at each use measures 624 (2400 bytes, masked 84 in an
// earlier round). No form found this round.
//
// Further forms (433 base):
// Select the observed zero zoom 433; explicit zoom branches 592; raw busy byte by identity branch 493;
// busy default with same-actor update 493; zero-zoom selection and raw busy byte 493; zero-countdown
// fallthrough 506; countdown result before fallthrough 504; fallthrough to sole return 448.
// The dispatch and timer paths still reach the late completion block.
// Selector case order 0-2-1 433, Selector case order 1-0-2 433, Selector case order 1-2-0 433, Selector case
// order 2-0-1 433, Selector case order 2-1-0 433, Selector acknowledgement exits directly 477, Reverse selector
// order with direct acknowledgement exit 477, Unsupported selector exits as completed 433. NOT kept: The selector
// orders and unsupported-selector return tie. The direct acknowledged return shortens the body to 2400 bytes at
// 477. The checked callee stays at 164.
// Early pending returns for a busy actor 586, disabled delayed facing 565, or both 590. Timer and
// turn-start exits 588 with nested admission, 567 with admission guards. Separate mode guards 566.
// Conditional settled or pending facing 599/618. NOT kept: All scores rise. The shortest form
// leaves the dispatch and planar transfer different.
// M3 lane 5 r209 (fast with 0x110ab0 at 164; control 433, aligned 151, register-masked 130). Retail's jump table sends
// type 13 to the same return-1 block as the default (`ja`) target, after the post-switch result test that retail lays
// out right after case 0 (cases 7/8, 0, 5 and 10 cross-jump into its `sete`). On retail's case order: case 13 removed
// 481 (2404 B), as `break` 481, through the shared exit 481, removed with case 7/8 falling into case 0 481 (all with
// the test moved to the end after case 20); case 13 moved after case 20 as `return 1` 515 (2432 B), as the shared exit
// 447 (2420 B, aligned 139, masked 97: the result test then sits after case 0 as in retail, case 20's first arm jumps
// back to it where retail has its own return-1 epilogue, and its else arm still stores the d1 flag; a case moved by
// score, match-only), `default: return 1` last 613, with case 13 613, `default:` through the shared exit last 641.
// The dispatch default and shared success target still span different blocks.
// Direct type-19 release 475; direct ordinary release 473; direct returns in both release arms 474.
// Direct completion at the unit request 679, playback 493, animation 405, object mode 438, all four 622.
// NOT kept: The animation form adds a short-return epilogue where retail joins the shared completion test.
// M3 lane 12 r155 (fast with 0x258a00 matched; control 433, aligned 151). Retail's jump table keeps this case order and lays
// the post-switch test (`mov al, [esp+0x3c]; test; je tail`) between case 0 and case 13's return-1 block, which the `ja`
// default shares; the tail sits after case 1. Forms: `case 13: default: return 1;` in case 13's place 608 (aligned 205);
// `case 13: default:` through the shared exit 645 (2372 B); `case 13: default: break;` 478 (2400 B, aligned 178); only the
// post-switch test as a plain `return 1;` 478 (2400 B, aligned 154); case 7/8 breaking early when bit 4 is clear and
// falling into case 0 (case 13 kept) 480 (aligned 153). All restored.
// The dispatch bounds branch still targets a late completion block. Signed type guard 671;
// direct active-search completion 494, also with inactive-target guard 494; shared publication
// for 18/21 604, 21/14 609, or all four request cases 626; shared dispatched type 626;
// pending assigned on request admission 433. NOT kept: the shared requests shorten past
// retail and move the dispatch or entry. The other forms tie or raise the score.
// M3 lane 2 r116 (fast with 0x110ab0, 0x258cf0 and 0x25a130; control 433): case 6 through a typed slot-0x4c record (the
// layout the slot-0x4c setters elsewhere use: element, seat, flags byte at +0x22, two reals) 433 (same code: the two
// ORs still fold to `or 0x69`), with the 0x29 set ahead of the two 1000.f stores 433; case 20's first arm as a
// conditional clear of the result (`if (ac || d0) result = false`) 433 (same code); that arm as a direct return 1
// through the shared exit with the result cleared after it 502 (2432 B); its else arm as a conditional clear 537
// (2440 B). Retail compares the actor field first in cases 9 and 11 only (`cmp [ebx + 0x18], reg`; cases 5, 6, 7/8
// compare arg_1 first); listed above at 432. All restored.
// M3 lane 11 r137 (fast with the file and 0x110ab0, plain-confirmed; control 433, aligned 152): kept, 433 -> 431: case 2's
// turn test through the existing dot_product2d in place of the 2-D dot written out (either operand order, same code). On
// it: the turn vector as an aggregate copy through `turn_facing` 611 (2404 B); case 4 as `dot3f(&displacement,
// &local_2->field_c)` with no facing copy 611 (2400 B); both 623 (2384 B, register-masked 120 against 137: each is
// retail's code there, but the actor takes EDI and the state EBX); both with case 6's flags through a named byte and two
// stores 623 (masked 118); both with `long local_30` 623.
// M3 lane 5 r217 (fast with 0x258cf0, 0x25a130, 0x258a00; control 433 at 2416 B, aligned 151 rows, 130 with registers
// masked; each form given as score / bytes / masked rows). Read from retail, block by block: case 7/8's flag is a
// conditional (`jne; mov al, [actor + 0x264]; jmp; mov al, 1`, no normalising test); the turn-side byte at +0x465 is
// set from a 32-bit 1 or 0 (`mov eax, 1` / `xor eax, eax`, then `mov [x + 0x465], al`); case 2 copies the facing as
// three dwords through `lea ecx, [actor + 0x424]`; case 4 reads the state's facing at each use; case 18 holds both
// references across the two validation calls (one in the state argument's dead home, one in ESI); case 6 keeps two
// ORs with a store between them and loads the flags byte ahead of the first store.
// Single forms: case 7/8's flag as `arg_1 == actor->unit ? actor->flag264 : true` 493 / 2416 / 103 (retail's code
// there), as an if/else 493 / 2416 / 103 (same code), as `!= ? true : flag` 494 / 2416 / 131, started true with an
// `if` 493 / 2416 / 113 (`mov al, 1` ahead of the jump); the +0x465 byte as `comparison ? 1 : 0` 433 / 2420 / 129
// (retail's 32-bit pair); the tail's hold flag as a long 516 / 2416 / 107 (`test eax, eax` where retail tests AL);
// cases 9 and 11 comparing the actor field first 432 / 2416 / 128; case 13 through the shared exit 481 / 2404 / 138;
// case 6 with the 0x29 OR right after the first store 433 (same code, still one `or 0x69`), through an inline
// request-fill helper ending in the 0x29 OR 433 (same code: the helper boundary does not stop the fold); case 18's
// references in two named locals tested one at a time 583 / 2416 / 125 (actor EDI / state EBX); the case 2 aggregate
// copy 611 / 2404 / 136 and case 4's direct facing 611 / 2400 / 155, each alone exchanging the actor and state
// registers, both 623 / 2384 / 112.
// LEAD, not kept (the score rises): the conditional flag, the `? 1 : 0` byte, the actor-first compares, the
// aggregate copy and the direct facing together give retail's 2396 bytes, 604, masked 111 (107 with stack offsets
// masked); with case 18's named references 604 / 2396 / 106 (100). Everything left on it follows from one exchange:
// ours gives the actor EDI and the state EBX, retail the reverse, so ours reloads the actor around the 0x210b60 and
// 0x1c1080 calls and homes case 1's point at +0x1c, where retail shares +0x10 with the actor's spill. The register
// references are equal in number in both builds (actor 59, state about 46), so the choice is not a use count.
// Tried on the lead for the exchange, all still exchanged: the state read as the parameter at every use, or only
// in case 1, or only at the 0x25a130 call (same code each); the datum declared ahead of the actor 618; the result
// byte and the state declared first 629 / 2376; a pointer local for the turn facing 622 / 2376; one to three
// parenthesis pairs in case 4's dot 622 / 2376 (regrouped, no phase effect). The switch as an inlined predicate
// with the tail on the caller's own locals 645 / 2384 (frame changes, aligned 532).
// m3 lane 4 r238 (fast with 0x110ab0 at 164, 0x258cf0, 0x25a130, 0x258a00; brackets = aligned / register-masked
// counts; control 431 [109 / 82]; lane 5 r217's lead rebuilt on today's file 604 at 2396 B [191 / 64], actor EDI /
// state EBX). The exchange is a use-count threshold after all, and one statement decides it. Diagnostics on the lead,
// reverted: case 21's `field_3 |= 0x20` (the state's one use after the 0x1c1080 call, where EDI carries that call's
// argument) removed gives retail's registers (440 at 2376 B, first difference back at +0x51); so does that statement
// reading the state through a re-read of the function's own state parameter (`*(T *const volatile *)&arg_2`):
// **421 at 2396 B [84 / 51]**, with case 18's two references in named locals 425 [82 / 46] (patch
// build/r238/lead-259430-425-own-param.patch, m3-lane4; match-only, the function does not match, so not kept).
// Retail does the same there: `mov eax, [esp + 0x38]; or byte ptr [eax + 3], 0x20`, and again in case 1 (`mov eax,
// [esp + 0x38]; add eax, 8`) and at the end of each arm of case 5 (`mov edx, [esp + 0x38]; cmp word ptr [edx], ..;
// mov edi, edx` with the actor reloaded from +0x10, although the arm's own store just before still goes through EDI).
// Four extra actor uses in the tail (probe reads) flip the lead the same way, three do not; one or two do not.
// On the lead, still exchanged (604 unless given): the tail's or the hold block's flag byte in a two-use local (same
// code, also on main 431); the request cases' `|= 0x20` and type store through an inline helper taking the state, all
// four cases or only case 21 (same code), on main 453 (2420 B); case 5's timer store through a pointer or a reference
// to the field, declared at the case's top or in the arm (same code); the state read once through the parameter's
// address (`T *const *home = &arg_2`) forwarded, same code, on main 431; case 18's named references 604 [183 / 61].
// Diagnostic: the register copy made opaque (an added global offset) with case 21 reading the parameter gives the
// actor EBX with frame 0x20 (624), with case 21 on the copy the exchange again (626).
// Left on the 421: the tail's scratch rotation one step off from the first aggregate copy on (ECX/EDX for our
// EAX/ECX), the 2-D dot's operand sides, case 4's first product (retail multiplies the displacement in place), the
// post-switch test's place with the shared `sete` and `mov eax, 1`, case 5's reloads, case 6's two separate ORs and
// global re-reads, the iterator's setup order and case 20's last arm.
// M3 lane 16 r160 (fast with 0x110ab0; base 431 at 2416 B, difflib-aligned 165; each form as positional / bytes / aligned).
// Layout cause: the post-switch `if (local_3)` block is placed after the first predecessor that leaves the flag in AL;
// with case 20 last its else arm falls into it (the base), otherwise it follows case 9's call-result store. Retail has
// it after case 0. Diagnostics (wrong code): case 9 removed puts it after case 0 and gives retail's case 5 (compare in
// each arm) and case 10 (jump into case 0's `sete`); case 0 as a call result puts it after case 0; a byte from CL does
// not. Case 9 spellings (field first, `== false`, `? 0 : 1`, `? : true` ternary, early break, named bool, inline
// helper) all keep it after case 9. Forms: case 20 before case 14 419 / 2400 (case 20's else arm becomes retail's
// `mov al, [d1]; jmp` into the test); case 13 as `break` or `default: break` after case 20 479; case 13 as the shared
// exit placed after case 20 445 / 2420 / 144 (test after case 0, cases 5, 9, 10 exactly retail's; a case moved by
// score, match-only), as `return 1` there 513; on that base: case 7/8's flag as `arg_1 == unknown018 ? unknown264 :
// true` 492 / 2420 / 142; case 20's main arm as `if (!ac && !d0) { local_30 = 1; goto local_31; } local_3 = false;`
// 503 / 2428 / 134 (retail's own return-1 epilogue there; `!(ac || d0)` and the conditional clear 492, `ac ? false :
// !d0` 464 / 2396 / 165); its else arm as `else local_3 = b0 == NONE || d1;` 504 / 2424 / 150 (retail's AL form, the
// tail's scratch rotation moves), `d1 != 0` 501; plus `? 1 : 0` at +0x465 and cases 9 and 11 field first 509 / 2428 /
// 147; plus case 5 as `!function_e70e0(arg_1) ? 0 : rate` 385 / 2416 / 130 (arms swapped, match-only); plus the
// second facing publish in the first's order (0x456, 0x458, 0x454) 384 / 2416 / 129 (that order alone on the base 429).
// LEAD, not kept (case moved and arms swapped, match-only): the 384 form. Adding case 2's aggregate copy or case 4's
// direct facing reads (retail's code at both) gives retail's 2396 bytes but exchanges actor and state again (518 /
// 2384 / 207 with both; 504 / 2396 / 183 with case 18's targets held); the margin is two or three references (removing
// case 14's two state references, wrong code, restores actor EBX). Not flipped by: case 4's facing through a pointer
// local or a const reference, case 2 member by member (no exchange, but not retail's `lea` copy, 494 / 2416 / 184),
// declarations state first 518, flag first 540, datum first 584, `arg_2` for `local_2` at both uses 518, a repeated
// actor read in one condition (folded) 518, case 7/8 falling into case 0 518.
// The dispatch bounds branch still reaches a later completion block.
// Early pending assignment, joined or split motion exits, motion-result clear with nested or early guards,
// inactive animation guard, named admission and switch-joined release 431 each. NOT kept: all tie.
// One completion result through the sole return, byte/bool/short/long 708/708/672/669;
// the same result guarding the whole pending tail 708/708/672/669.
// NOT kept: every form lengthens the callback and loses the agreeing dispatch prefix.
// Animation and base timers with case admission 556, Animation and base timers with shared rejection
// 628, Turn and base timers with case admission 627, Turn and base timers with shared rejection 647,
// Animation, turn and base timers with case admission 688, Animation, turn and base timers with shared
// rejection 709, Timer object guard and separate animation start tests 431, Timer object guard and
// branch stores 592.
// NOT kept: Grouping the timer cases adds subtype tests and changes the agreeing entry. The separate animation start tests tie, and branch stores disturb allocation.
// The bounds branch still reaches the late success epilogue and the countdown tests have different joins.
// M3 lane 5 r223 (H2M_FAST with 0x110ab0 and 0x258a00; control 431 at 2416 B, aligned 149 / register-masked 128).
// Retail loads the result pointer global right before its store in cases 6 and 18 where ours loads it at the top of
// the case; diagnostic, reverted at once: that global's address held in a file-scope pointer 427, but 0x258a00 then
// stops matching (7: it stores both globals ahead of the state byte read), so the global is not address-taken in
// retail and the late load is scheduling. Lane 5 r217's lead (case 7/8 conditional flag, `? 1 : 0` byte, actor-first
// compares, case 2 aggregate copy, case 4 direct facing) re-measured 604 at retail's 2396 B (aligned 245 / 109,
// actor EDI and state EBX); on it: case 1's argument through `local_2` 604, the 0x25a130 argument through
// `local_2` 604, both 604 (same code each: the two names are one value), the facing publish with the flag store
// last 604; the lead without case 4's direct facing 593 (2404 B). Body unchanged.
// The dispatch bounds branch still reaches a later completion block.
// Compound playback pending test 486. Nested playback pending test 486.
// Unit guard then playback pending test 486. Complete playback disjunction 499.
// Inactive target pending test 535. Active search pending test 431.
// Pending-only search results 535. Pending-only playback and search 531.
// NOT kept: The active-search-only update ties the calibrated control. The other calibrated forms raise
// the score. The playback disjunction reaches 427 on the single-address image and 499 on the calibrated
// image, where it grows to 2432 bytes and changes the retail playback result sequence.
// The 0x1c frame and entry register assignments agree. The first difference is the default branch span at +0x51. Test whether completion produced within each switch arm makes the default and case 13 share the retail completion block.
// Arm-local completion defaults 596.
// Arm-local Boolean defaults 596.
// Arm-local defaults and direct case-13 default 630.
// Arm-local Boolean defaults and direct case-13 default 630.
// Arm-local defaults with exhaustive playback 596.
// Arm-local defaults with exhaustive timer 596.
// Arm-local defaults with exhaustive search 596.
// Arm-local defaults with exhaustive subtype completion 596.
// NOT kept: Every arm-local form swaps the actor and state registers at entry. Sharing the default with case 13 shortens the code by four bytes but scores 630. The original completion lifetime is restored.
// M3 lane 2 r130 (h2m fast with 0x110ab0 and 0x258a00, control 431; without them the image gives 478): kept, the
// post-switch result as an if/else (`local_30 = 1;`, else the tail then `local_30 = 0;`) in place of its two `goto local_31`
// exits, 431 (same code). Measured: case 13 through the shared exit 479 (2404 B, re-measured); `default: return 1;` in
// case 13's place with case 13 dropped 613 (the dispatch differs from +0x8); `long local_30` 431 (same code); on the kept
// form, case 2's early exit as `return 1;` with the label dropped 474 (2400 B: both its epilogues become `mov ax, 1`).
// Reading: retail's case 20 else arm loads d1 into AL and jumps to the test's `test al, al` (0x2597f2), an `if (d1)`
// test cross-jumped into the post-switch test, and that test sits right before the return-1 block case 13 and the
// default share, so case 0's `sete` falls into it and cases 5 and 10 jump to its `sete`.
// M3 lane 2 r132 (h2m fast with 0x110ab0 and 0x258a00; control 431 at 2416 B, masked aligned 77/78 unmatched): case 9
// as a conditional clear (`if (arg_1 == unknown018 && playing) local_3 = false;`) 486 (2416 B; retail computes `!call`
// with neg/sbb/inc, so this is not its form); that with case 20's else arm as `else if (b0 != NONE && !d1) local_3 =
// false;` 531 (2440 B); both with case 13 dropped 467 (2424 B); case 20's else arm clear with case 13 dropped 505 (2424 B,
// aligned 65/63: the post-switch test then sits after case 0 with the shared `mov eax, 1` block after it and case 5's
// reloads and jump into case 0's `sete` exactly retail's; left: case 7/8's normalised flag, case 5's zero arm, case 6's
// globals, cases 2 and 4, case 20's main arm `je; jmp` for retail's `jne tail` + epilogue copy, and its else arm
// `test al, al; jne` for retail's `mov al, d1; jmp` into the test); case 9's clear with case 13 dropped 475 (2400 B, test
// after case 20). Diagnostic: case 13 dropped alone 479 (2404 B, test after case 20). Reading: the post-switch test
// follows case 20 whenever case 20's else arm stores the flag (it falls through into the test); retail's arm never
// stores it (AL is tested in place), so its test went to the first predecessor, case 0. Restored.
// The 0x1c frame agrees. The default dispatch still spans to a late success exit.
// Selector comparison chains 0/1/2, 0/2/1, 1/0/2, 1/2/0, 2/0/1 and 2/1/0:
// 596/596/596/595/596/595. Long selector 615, pending flag arm first 596.
// NOT kept: the chains reverse the retail entry allocation and raise the score.
// M3 lane 8 r220 (h2m fast with 0x110ab0 and 0x258a00; control 431; without 0x110ab0 listed the image gives 477-484, so
// list it): case 20's iterator set up data, index, datum_index (the order the matched player walks use and retail's stores
// show) 431 (same score); that with cases 9 and 11 comparing the actor field first 430; that with the second facing publish
// storing the flag ahead of the copy (retail's store order) 428 (three retail-evidenced changes, under the bar); case 6's
// 0x48 OR written through the global (two stores as retail, but the global is reloaded) 484 (2432 B); case 4's dot terms
// written k, j, i 431 (same code: the sum is re-sorted to i, j, k, where retail forms k*dz + j*dy first from the state's
// facing read in place). Body unchanged.
// M3 lane 12 r173 (h2m fast with 0x110ab0 and 0x258a00, both as before; control 431): kept, case 20's two squared
// lengths through the existing length_sq3f in place of the written-out sums 429 (plain 429). On it: cases 9 and 11
// comparing the actor field first 428; that with the iterator set up data, index, datum_index 428; that with the
// second facing publish storing the flag ahead of the copy 426; the flag-first publish alone 427 (retail-evidenced
// orders, together 3 under the kept body, not kept).
// Use direct returns through the function, with search success on acknowledgement,
// absence or acknowledgement, active completion, or both active and inactive paths
// 521/517/494/540. Share the explicit default with case 13 on these forms
// 653/565/633/666. NOT kept: the closest form still misses the retail dispatch
// displacement. Three explicit-default forms also change the entry allocation.
// The default completion remains late, and the animation copy uses EAX before forming its receiver. Native
// planar vector at animation release 431, turning 431, fallback 431, turning and release 431, release and
// fallback 431, turning and fallback 431, all three 431, release with separate declaration and assignment
// 431. All retain the 0x1c frame and the existing copy schedule.
// M3 lane 16 r177 (h2m fast with 0x110ab0; control 429; the r160 lead re-measured 403 at 2416 B, with case 2's aggregate
// copy and case 4's direct facing reads 518 at 2384 B, actor EDI / state EBX). New forms, same code on both bases: case
// 20's actor position named once for its two difference calls 429 / 518; the state local declared `const` 518; case 2's
// two short stores ahead of the aggregate copy 518; case 21's 0x20 flag set through the parameter's own flags field 429 /
// 518, and through one read of the parameter's address 518. The exchange is not a matter of names or order. Body unchanged.
// M3 lane 5 r233 (h2m fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429, aligned 129/130, register-masked
// 81/82; body unchanged). Case 2's record written as the matched siblings write it (0x1ac090, 0x1bd3b0, 0x1c10a0: type,
// mode, vector, flag, typed fields) with the vector read straight from the actor (`actor->unknown424.vector = *(vector3f
// const *)((byte *)actor + 0x4d8)`, no pointer local) gives retail's copy schedule exactly (two loads ahead of the first
// store, the type and mode stores ahead of the copy's last store) but exchanges the actor and state registers 608
// (2404 B); the same order through the `turn_facing` pointer 606, with vector3f_assign kept 431 (same code as main but
// for the store order). 64 subsets of {case 13 dropped, case 20's else arm as a conditional clear, case 7/8's
// conditional flag, case 5's swapped arms, case 18's held targets, the second publish flag-first} on that case 2 form
// with case 4's direct facing: every one exchanged (first difference +0x9), best 551. A closing `default: local_3 = true;`
// arm with case 13 dropped 477 (2404 B: the restated store goes before layout, case 20's else arm still falls into the
// post-switch test). The state parameter as a by-value one-pointer aggregate (diagnostic) 429 (same code as the plain
// pointer; it does not pin the parameter here).
// DIAGNOSTIC LEAD, not keepable (it needs a volatile read): case 13 dropped, case 20's arms as conditional clears, case
// 7/8's conditional flag, case 5's swapped arms, case 2 in the siblings' form above, case 4 as `dot3f(&displacement,
// &local_2->field_c)` with no facing copy, case 18's two targets in named locals tested one at a time, `? 1 : 0` at
// +0x465, cases 9 and 11 actor field first, the iterator set up data, index, datum_index, the second publish flag-first,
// and case 21's `field_3 |= 0x20` reading the state through the parameter's own address with a volatile cast: 249 at
// retail's 2396 B, first difference +0x171, aligned 58/64, register-masked 28/34 (with case 4's facing read member by
// member 394; dot3f with its operands the other way round 394; without the volatile read 631, exchanged). On it the
// prologue, dispatch, cases 1, 2 (but one product's operand side in the turn test), 4, 7/8, 0, 5, 9, 10, 12, 11, 21 and
// 14, the post-switch test after case 0 with the shared return-1 block and the tail's first half are retail's. Left: the
// turn test's first product (retail loads the copied x and multiplies by the actor's field; main's body has it right, so
// it follows the function's local count), case 6's two ORs and late global load, case 18's selector read ahead of the
// record pointer's load, case 20's subtraction and sum order in both arms and its arms' exits (retail `jne tail; jne
// tail;` + its own return-1 epilogue, then `mov al, [d1]; jmp` into the test, ours `je; jmp` and `test; jne; jmp`), and a
// one-step scratch rotation from the tail's 0x110ab0 argument on (retail EAX, ours EDX; the second publish and the
// planar copy after it follow). Case 6's flags through a named byte with two stores on the lead 504 (exchanged again,
// even with the volatile read). Case 14 placed after case 20 (a case moved, match-only; listed above as 419) 417 on
// main: case 20's else arm is then retail's `mov al, [d1]; jmp` into the test and case 14's own block is retail's.
// Reading: retail colours the actor before the state (the actor takes EBX, whose one conflict is the 0x1ffa30
// argument; the state is left EDI with holes at the 0x210b60 and 0x1c1080 arguments, read from its home there); every
// natural retail-shaped body here colours the state first, and only removing the state's use after 0x1c1080 turns it.
// M3 lane 11 r152 (h2m fast with 0x110ab0 and 0x258a00; control 429): retail's jump table sends case 13 and the bounds
// default to the shared `mov eax, 1` block after the post-switch test. On main: case 20's main arm returning 1 itself
// (`{ local_30 = 1; goto local_31; } local_3 = false;`) 498 (2432 B); its else arm as `local_3 = b0 == NONE || d1;`
// 523 (2432 B); `case 13: break;` 477 (2404 B); the first with it 490, the second with it 494 (2416 B each).
// M3 lane 2 r139 (h2m fast with 0x110ab0 and 0x258a00; control 429, register-masked aligned 97). A 56-subset grid of
// six retail-evidenced forms on main (cases 9/11 actor field first, iterator data/index/datum_index, second publish
// flag-first, case 7/8's flag as `== ? flag264 : true`, `? 1 : 0` at +0x465, `case 13: return 1;` dropped): best 426
// (the first, third and fifth together); every subset with case 13 dropped 470-477, with the case 7/8 flag 487-493.
// Layout cause: the post-switch test stays after case 20 because that last case's else arm falls into it; with case 13
// dropped and the else arm as `local_3 = b0 == NONE || d1;` (threaded: retail's `mov al, [d1]; jmp` into the test) the
// test moves after case 0 with the shared return-1 block as in retail, 494 (2416 B, register-masked 82); on that base the
// grid's forms 492-498 (masked 80-87). With case 13 dropped, the else arm as `d1 != 0`, `d1 ? 1 : 0` or `!!d1` 485 each
// (a `setne` store that still falls into the test), `(bool)d1` 477; `d1 != 0` alone 481. The flag returned as the result
// (`if (!local_3) { tail } return local_3;`, case 2's exits setting the flag) 734 on main, 743 on the 494 base (2496 B),
// as a short 670.
// M3 lane 13 r147 (h2m fast with 0x110ab0 and 0x258a00; control 429, difflib-aligned 59 groups): the tail's turn copy
// (`local_20`) member by member 500 (2432 B); the second publish's facing copy member by member 570 (2420 B); case 6's
// second OR written through the global (`((byte *)g_5023fc)[0x22] |= 0x48`, the reload mix: match-only) 482 (2432 B,
// aligned 57: case 6 then has retail's two stores and `mov cl, dl; or cl, 0x48`, only the first store's schedule and
// the 0x502400 load left; the extra bytes are a loop alignment pad before case 20); that with the 0x29 OR ahead of the
// two 1000.f stores 482 (same code); every case 6 store through the global read at each use 428 (still one `or 0x69`).
// Body unchanged.
// M3 lane 1 r161 (h2m fast with 0x110ab0 and 0x258a00; control 429): case 6's 0x29 OR moved ahead of the 0x20 store
// (the 0x48 OR after the 1000.f stores) 429 (same code: still one `or 0x69`); the 0x29 OR as the case's first statement
// 605 (exchanged, first difference +0x9); case 9's test written actor field first alone 428; the tail's 0x1f57f0 target
// named once for its test and call 429 (same code); case 14's type store ahead of the 0x20 flag 604 (exchanged). Body
// unchanged.
// M3 lane 4 r256 (h2m fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429, aligned 130, register-masked
// 82; body unchanged). Lane 5 r233's retail-shaped lead rebuilt on today's file (case 13 dropped, case 20's arms as
// conditional clears, case 7/8's conditional flag, case 5's swapped arms, case 2 in the siblings' order with the vector read
// straight from the actor, case 4 through dot3f(&displacement, &state facing), case 18's held targets, `? 1 : 0` at +0x465,
// cases 9 and 11 actor field first, the iterator set up data, index, datum_index, the second publish flag-first) 631 at
// 2380 B (first difference +0x9, actor EDI / state EBX); with the own-parameter re-read at case 21's flag set (diagnostic)
// 249 at 2396 B as before. Looked for a plain form that turns the exchange on that lead; every one still exchanged
// (first difference +0x9): 1 to 6 unused initialised longs at the top 520 each (2384 B: the exchange does not follow the
// symbol count); case 21's target in a two-use named local 520 (2384 B); case 21's flag set ahead of the 0x1c1080 call
// 570 (2396 B); that flag set through the parameter cast 631 (same code); one extra actor read inside case 20's loop
// (diagnostic) 616 (2400 B: a loop use does not outweigh the margin either); the tail's 0x468 pair stored member by
// member 503 (2396 B), the 0x470 pair member by member 631 (same code), both 503; both on main 619 (2432 B).
// Reading: on the 249 form the tail's scratch registers are off from the 0x110ab0 argument on, and the cases still
// differing ahead of it (6: one flags temporary for retail's two, 18, 20) each use a different number of scratch values,
// so the tail's rotation may follow from them and not be a difference of its own.
// Round 114: Case 0 falling through to the success return 502, case 1 returning success at the distance test 574,
// and the case 4 dot helper with its facing copy 467. One facing-flag load for the timer tests 429, signed timer
// values 431, and selector read before the request destination 600 (actor/state exchange). Case 20 completion arms
// 429, inactive clear 533, retained publication target 429, and case 11 named short state 429. The shared success
// return and excess length remain.
// The dispatch span and shared success target remain. Prior target snapshot 429, selected target snapshot 429,
// both snapshots 431, skip invalid candidate 429, skip non-winning distance 429, both scan skips 429, direct
// completed search 490, inactive search first 505.
// M3 lane 2 r145 (h2m fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged). Allocator
// ranking read for the actor/state exchange: the datum is coloured first and takes EBP, which leaves the actor and the
// state without a whole-function register, so both are cut into pieces and ranked again; on main the actor's piece then
// ranks 184 against the state's 180 (actor EBX, the state cut once more for EDI with its own small piece after the
// 0x1c1080 call, retail's shape). Case 2's aggregate copy from the actor costs the actor 22 (the copy counts as one
// reference where the helper's three reads and three stores count six), case 4 through dot3f on the state's facing
// gives the state 12 and case 18's held targets 8 (two more values in that block), so the retail-shaped body ranks the
// state 196 over the actor 158 and the state takes EBX; lane 5 r233's own-parameter read removes the state's reference
// after the 0x1c1080 call, worth 40, which is why it alone turns it (156 against 158). The state's references in the
// four request blocks (cases 6, 18, 21 and 14) carry 138 of its 196: a block that jumps straight into the countdown
// tail is weighted four higher than its own count. Forms on that reading, each still exchanged (first difference
// +0x9): the keepable set (case 2 in the siblings' order with the copy straight from the actor, dot3f on the state's
// facing, case 18's targets in two-use locals, case 13 dropped, the iterator set up data, index, datum_index) 643
// (2368 B); that with case 6's flags in a named byte and two stores 635 (2372 B); with case 20's two arms as
// conditional clears 555 (2396 B); without case 18's locals 639 (2368 B); without dot3f 612 (2400 B). To turn it
// without the own-parameter read the actor's piece has to gain 39 on the state's; no declaration order, name or
// case spelling tried so far moves either count by more than 2.
// Playback result reused as ticks 490, stopped result in the tick selection 429, separate running
// and stopped stores 592/592, playback fallthrough to countdown 432, facing fallthrough to countdown
// 429, playback fallthrough with separate stores 474 or retained timer result 491. NOT kept: the
// best forms tie at 2416 bytes and the dispatch still reaches a late success epilogue.
// Direct acceptance exits, type 19 first or notification first, 483/479 with a success return after dispatch.
// Joined acceptance exits in the same orders 483/479. Running the tail only on a pending result 609 in all four forms.
// NOT kept: the 2400-byte forms narrow the length gap but keep the late dispatch success branch and raise the score.
// Direct completion on rejection of the actor, paired target, single target or selector request 429 each.
// Both target requests, actor and selector requests, all four requests, or separate guard exits 429 each.
// NOT kept: the dispatch still reaches the late success block, with the original 20-byte excess.
// M3 lane GA r1 (fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429, aligned 165, masked 135; 0x258a00/0x258cf0/0x25a130
// MATCH throughout; 28 trials, all restored): on main's 429 base (actor EBX, state EDI), tail flags/flags2 locals 431; direct
// vector3f_assign from actor->unknown4d8 + tail flags/flags2 536; dropping case 13 + direct return 1 in cases 2/12/20 (no goto) 498
// (masked 118); dropping case 13 + case 20 conditional clears + case 7/8 conditional flag + case 5 swapped arms + cases 9/11 actor-first +
// iterator data/index/datum_index + ? 1 : 0 at +0x465 + second publish flag-first (keeping main's case 2/4/18 and goto local_31) 452
// (2416 B, aligned 148, masked 90); + tail flags/flags2 454; + direct vector3f_assign 452; + case 20 first arm via `{ local_30 = 1;
// goto local_31; }` 454 (2424 B, aligned 140, masked 82: keeps actor EBX / state EDI and matches retail's prologue, case 1, tail,
// cases 7/8, 0, 5, 9, 10, 12, 11, 21, 14, case 20 return-1 epilogue and second publish, leaving only case 2/4's 20-byte length excess).
// Adding case 18 held targets (614), case 4 dot3f (583), or case 2 aggregate copy on that base still exchanges actor/state even with
// scalar local_6/local_20/local_22/+0x468/+0x470 copies and direct position.x/y/z in case 20's loop (614-658). On the 2380 B
// retail-shaped lead (control 632, aligned 205, masked 66, actor EDI / state EBX): tail flags/flags2 locals drop score 632 -> 549
// (2380 B, masked 70), and restoring `short local_30; goto local_31;` reaches 520 (2384 B, aligned 194, masked 63, retail's 32-bit
// mov eax, 1 / xor eax, eax epilogues); case 2 destination-pointer scalar copy 627; + tail actor scalars 642; + tail flags/flags2 620;
// direct vector3f_assign combo 651; request early return 1 in cases 6/18/21/14 632 (same code); case 12/20 direct return 1 639;
// + direct position.x/y/z in case 20 642; + case 6 split global OR 604; without case 4 dot3f 649.
// State flags, facing timer and direction through the native state and existing
// facing declarations, in seven subsets and with both facing fields from their view,
// 429 each. NOT kept: the dispatch span and late completion block are unchanged.
// M3 lane 16 r187 (h2m fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; lane 5 r233's retail-shaped lead
// rebuilt 631 at 2380 B, with the own-parameter volatile read 249; body unchanged). Ranking read on the lead: once the
// datum has EBP the allocator ranks the state's piece 196 and the actor's 158. The state's four request blocks carry 138
// of that, because every block that jumps straight into the countdown tail also counts one entry per constant that is
// used both ahead of the tail and inside it (0, 4, 8 and 0x10 here: case 2's mode 4, the case 7/8 and case 12 masks and
// the tail's masks), so their candidate counts are 4 higher than the blocks' own; the actor is live and unused there and
// loses by the same counts. Forms on the lead, each 631 with the same code and the same ranking (196 / 164): the request
// flag set as a byte bit-field assignment; its test and set both through the bit-field; every flag test and set of the
// tail and case 7/8 through byte bit-fields; all of them together (on main 429 each, same code). The two flag bytes as
// one 16-bit flags word (tail, case 7/8 and the request cases; a view in the record type) 326 at 2408 B with the actor in
// EBX and the state in EDI (state 175, actor 183: the tail's masks are then 0x400, 0x800 and 0x1000 and no longer shared
// with the earlier 4, 8 and 0x10), with case 12 through the word as well 351 (2412 B); as bit-fields in a 16-bit
// container 326 / 351 (same code as the masks); on main 522 (2448 B) and 509 (2436 B). Not kept: the word form loads
// `mov cx, [edi + 2]; test ch, 4` where retail loads the byte at +3, and the request cases hold 0x2000 in a register (a
// type picked by score; patch build/r187/lead-259430-wordflags-326.patch in the m3-lane16 worktree). Diagnostics (wrong
// code, removed): the tail's 0x10 test on another bit lowers the state to 177, the tail without a -1 compare 195, case
// 7/8 and case 12 on other bits 172, while the actor's piece stays at 158 to 166: two of the three shared mask constants
// have to go before the actor is ranked first.
// GB2 (fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130; control 429; body unchanged): on the retail-shaped body
// (case 13 dropped, case 20 else as `b0 == NONE || d1`, case 2 aggregate copy, case 4 dot3f, case 18 held targets,
// case 7/8 ternary, case 5 swapped, case 9/11 actor-first, iterator order, flag-first publish, `? 1 : 0` +0x465):
// early exit on actor+7 640 (2372 B, masked 78), case 2 without `local_5` 640, both 640, early `local_3`+actor+7 640,
// direct `return 1`/`0` without `local_5` 557 (masked 88), request early-break/early-ret 640/640/640, case 20 main-arm
// inline return-1 + dot3f 632 (2380 B, masked 70), plus case 6 second OR via global 610 (2396 B, masked 66), plus
// `s_cs_order const *command` 519 (2384 B, masked 79), diagnostic `#pragma inline_depth(2)` 632 — every one keeps
// actor EDI / state EBX (+0x9). On main's actor-EBX base: early actor+7 + no `local_5` 431, plus case 13/20/4 579
// (swapped), plus case 13/20/2-agg 620 (swapped), main + case 13 dropped + case 20 inline return-1 + else arm +
// case 5/7/8 swaps 404 (2416 B, actor EBX, masked 92; match-only swaps), without the swaps 510 (2428 B). NOT kept.
// The dispatch bounds branch still reaches the late completion block. Direct completion for playback 471,
// animation readiness 401, object animation state 478, playback plus readiness 491, playback plus object
// state 491, readiness plus object state 462, all three 500, all three plus shared case 13/default 597. NOT
// kept: the 401 form adds a separate 16-bit success return where retail sends readiness to the shared SETE
// and leaves the bounds target late.
// The default still jumps to the late completion block. Update only for nonzero countdown, case 0/cases
// 7–8/both 453/532/509; conjoin each countdown result with the inherited completion, case 0/cases
// 7–8/both 510/511/613; guard the conditional timer and write only on pending 512, with case 0 the
// same 485. NOT kept: all increase the score and none brings the success exit to the timer cases.
// M3 lane GA r6 (12 trials, fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130; control 429, peers MATCH; body unchanged):
// on the clean retail-shaped base (no volatile, no case-5 swap): base 580 (2380 B, aligned 180, masked 45, actor/state swapped);
// nested request `if`s in cases 6/21 580 (same code); tail direct `return 0`/`return 1` keeping `local_5` 640 (2372 B, masked 192);
// restoring `vector3f_assign` (through pointer or direct reads) 627/627 (2412 B, still swapped); case 2 `memcpy` 580 (same code);
// keeping case 2 aggregate copy without case 4 dot3f and case 18 held targets 605 (2412 B, still swapped); caching `local_2->field_3`
// in tail locals 594 (2384 B, masked 48); case 6 split global OR + case 20 main-arm shared exit + `b0 == NONE || d1` 546
// (2396/2396 B, aligned 166, masked 32, still swapped); case 20 y/x/z subtraction + `b0 == NONE || d1` 602 (2376 B, masked 48).
// On main's actor-EBX base (keeping case 13 and cases 2/4/18): case 20 conditional clear + `b0 == NONE || d1` 526 (2436 B, EBX, masked 71),
// with main-arm shared exit 540 (2444 B, EBX, masked 69).
// GB6 (fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130; control 429, 2416/2396 B, al=172, mk=123; 24 trials, restored):
// isolating the 404 form (case 13 dropped + case 20 inline goto return-1 + else `b0==NONE||d1` + case 7/8 ternary + case 5
// swapped) 408 (al=153, mk=87), case 7/8 only 502, case 5 only 503; + minor retail forms (cases 9/11 field-first, iter
// index/datum_index, `? 1 : 0` +0x465, flag-first publish) 404 (al=143, mk=82: 129 straight insns match retail across cases
// 7/8..11); + direct return 1/0 (no goto) 421/423 (2412/2416 B, short `mov ax, 1`/`xor ax, ax`); + natural if/else in case 5
// or both case 5/7/8 556/621 (exchanged, two stores bump state weight); without case 20 goto 444 (2408 B), old case 20 else
// 479; + direct `vector3f_assign` (no `turn_facing` local) 413; + case 20 `z,y,x` inline dist_sq 391 (al=133, mk=76; + iter
// order 392, mk=74; diagnostic/hand-inlined); + case 6 typed `s_slot_4c` bitfield/split OR 404/404 (on main 429), split via
// global 512 (2428 B); + case 21 `arg_2->flags3` 404 (same code); adding case 4 direct/kji/dot3f (583), case 18 held refs
// (619, matches case 18 + case 20 init), or case 2 aggregate copy (629) all exchange actor/state (+0x9). NOT kept (404/391
// depend on match-only case 5/7/8 swaps).
// GB9 (fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130; control 429 at 2416/2396 B, aligned 330, masked 127; 16 compiled trials, body unchanged):
// `bool local_3` on main 429 (same code), on the 2380 B retail-shaped lead 632 (masked 70, actor EDI/state EBX), on the 404 actor-EBX form 404 (2416 B, aligned 299, masked 84);
// case 6 bitfield split on main 429, lead 632, 404 form 404 (still folds into `0x69`); case 6 direct global writes on lead 632 (masked 122);
// `arg_2` unioned directly without `local_2` cast on lead 632, plus direct `return 1`/`0` (no goto) 548 (2380 B, masked 67);
// tail goto + `bool local_3` on lead 632, on 404 form 404; tail nested flag ifs on lead 632; case 12 flipped `case 2` test on lead 630 (masked 85);
// case 4 inline `k/j/i` dot on lead 519 (2384 B, masked 62); `s_cs_order const *command` in request cases on lead 519 (2384 B, masked 62);
// case 20 loop inline `dy/dx/dz` squared distance on lead 632 (masked 66). State still outranks actor (+0x9) on the 2380/2384 B lead; 404 depends on match-only swaps, so body stays at 429.
// M3 lane GB r12 (37 fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130; control 429 at 2416/2396 B, al=172, mk=137, all 3 matched peers MATCH; body unchanged): on the clean retail-shaped lead (no volatile, no case-5/7/8 swaps; control 613 at 2396 B, +0x9, al=270, mk=155): shift-mask tests `((flags >> bit) & 1)` (all, 4/8/0x10, tail-only, dword/bool cast) 613 each (same code: front-end folds back to 4/8/0x10; on main 429); 4-caller `cs_post_behavior_request` inline helper 613; `cs_slot_4c_fill` (matching 0x1b9640/0x1b9890/0x1bc850's 5-field fill) + `((byte *)g_5023fc)[0x22] |= 0x48` 608 (2396 B, mk 135: matches case 6's split `or dl, 0x29`/`mov cl, dl; or cl, 0x48`, + `b0 == NONE || d1` 613 at mk 98; on main 484 / + minor retail orders 483 at 2432/2436 B); inline tail helper 622 (2416 B); `actor_get(arg_0)` in cases 2/20/tail 660-853 (on main 716); case 2 vector-first 613; `byte flags` local in case 7/8 & tail 617; case 18 held targets + minor on main 584 (swapped). Forms that flip actor=EBX, state=EDI on the full retail-shaped lead with zero volatile and zero case-5/7/8 swaps: `dword` bitfield tests 488 (2432 B, +0x51, al=165, mk=134; wrong load width); shared `short request_type = NONE` or `bool post_request` across all 4 request cases (6/18/21/14, before or inside tail, with/without dot3f swap or direct returns) 598-626 (2356-2384 B, +0x51: breaks case 1 fallthrough into tail; flag-only 544 swapped; on main 615); diagnostic/match-only (asymmetric: `request_type` in cases 6/18/14 only, leaving case 21 inline so case 1 keeps its fallthrough) 415 with `cs_slot_4c_fill` (`al=111, mk=87`) and **263** plain (`2396/2396 B`, 618/618 insns, `al=91, mk=69`, prologue/case 1/case 2 incl. turn dot/cases 7-11/case 21/case 20 else/tail exact; not kept: adds a shared `cmp ax, -1` post-request block retail does not have).
// M3 lane 1 r168 (fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; 0x110ab0 differs at 164 as in the
// full check): case 13 through the shared exit (`local_30 = 1;` and the goto) 477 (2404 B); case 4 reading the facing
// from local_2->field_c with no copy 611 (2400 B, first difference +0x9); case 7/8's condition written inline (no
// local_9) 479 (2404 B); case 6's stores written through the global with no local_8 428 (one point, under the bar: the
// two flag ORs still merge into one `or byte [eax + 0x22], 0x69`); cases 6 and 18 both through the global 428 (same).
// Body unchanged.
// M3 lane GA r13 (40 trials across 3 batches, fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, all matched peers MATCH;
// control 429 at 2416/2396 B, al=315, mk=125; body unchanged): on the 2396 B retail-shaped lead (613, mk=73, actor EDI/state
// EBX): typed actor fields 613, signed char flags 613, case 12 word flags_23 635 (mk=68), dword header flags 638, case 2
// dword/real member copy 633/633, case 2 by-value helper 625 (2380 B), case 2 + tail member-wise unknown458 587 (moves state
// to EDI and actor above state to EBP while datum takes EBX), `*(short *)g_502400` before `field_3 |= 0x20` 512 (2396 B,
// mk=68), tail-first `!local_3` 636, case 20 k/j/i 617, case 5 if/else 544 (on main 592, flips actor/state), `short *g_502400`
// + `void *g_5023fc` 508 (2396 B, mk=59: matches retail's case 18/14 global load order); clean lead + `short *g_502400` + case 2
// dot2d swap + case 5 zero-first + case 6 split + case 20 k/j/i 615 (mk=53; direct return 612 at 2396 B, mk=56; `local_2` in
// case 1 & 0x25a130 615; tail `local_22` y-first 621; ablating case 18/4/2/13/20 all stay swapped 608-657); + case 7/8 ternary
// 610 (2396 B, mk=57). On main's actor-EBX base: `short *g_502400` alone 429; + case 6 split + case 20 k/j/i 480 (EBX); +
// case 5/6/2/7-8 449 (EBX, mk=119), + case 20 retail 539 (EBX, mk=73), + case 18 held flips to SWAP (633-682); case 5
// `!function_e70e0(arg_1) ? 0 : rate` alone 400 (fast & plain, 2416 B, mk=122, NOT kept: match-only arm swap already listed).
// M3 lane 14 r157 (fast screens with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429). Allocator reading (the
// allocator's per-block priorities, on a reduced image with those four callees kept, as the fast build): the actor
// colours second (184) and the state third (91), but case 4 reading the facing from local_2->field_c with no copy lifts
// the state's priority to 192 against the actor's 179, because the state is then coloured in the pass ahead of the
// actor, where more candidates share its blocks (cases 6, 18 and 20 and the tail count 8 to 10 candidates per block
// instead of 5 or 6), and the two registers exchange (+0x9). Forms: case 4 with no facing copy 611 (2400 B) re-measured;
// the state read through local_2 at case 1 and at the facing call too 429 (same code), with case 4's direct facing 611;
// case 20's second arm as `local_3 = b0 == NONE || d1;` 523 (2432 B), with case 4's direct facing 635 (2416 B, +0x9).
// M3 lane GA r19 (12 fast trials with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429, peers MATCH; body unchanged):
// on main's actor-EBX base: `s_cs_order const *command = &local_1->command;` everywhere 429 (same code); dropping case 13
// alone 477 (2404 B), with clean minor retail forms 475, plus case 20 main-arm shared exit 492 (2420 B). On the clean
// 2396 B retail-shaped lead (no volatile, no match-only swaps, still actor EDI / state EBX at +0x9): `command` everywhere
// 500 (2396 B), plus `local_0->position` direct dist 497 (2396 B), plus direct returns 610 (2384 B); single or both tail
// `unknown458` member-wise keeping case 2 aggregate copy 588/589/566 (2396/2396/2412 B); case 0 before 7/8 610; numeric
// case order 647 (2364 B). Body unchanged.
// Body unchanged.
// M3 lane 4 r264 (h2m fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged). On the 2396 B
// retail-length lead without the own-parameter read (604, actor EDI / state EBX): a forced-ranking search puts the
// state's final piece at 198 and the actor's at 160; either one moved past the other gives retail's registers at 425
// (first difference +0x4f), so the flip alone does not beat 429. Forms: the actor's typed fields (position, 41c, 420,
// 44d, 464, 466, 040, 007) on main 429 and on the lead 604 (same code); case 21's flag set through one plain read of
// the state parameter's address 604 (forwarded); the request flag set after the type store in all four request
// cases 604 (same code); the switch's type as a named local also used by the two type-19 tests 558 on the lead (the
// actor's piece 172, still exchanged) and 539 on main (2432 B); that with case 18's two references read in place 553.
// M3 lane 1 r173 (fast with 0x258a00, 0x258cf0, 0x25a130; control 429): in the pass that colours them the actor ranks
// 184 over the state's 180 on main; the turn vector as an aggregate copy drops the actor to 167 against the state's 178
// (exchange), and a forced-ranking search with the actor first then gives 457 at best. Forms: that aggregate copy 608
// (2404 B), without the turn_facing pointer 608; case 4's facing read straight from the state 611 (2400 B); both 623
// (2384 B); case 1's range argument formed from the state view's +8 member 429 (same code), with the aggregate copy 608.
// M3 lane 3 r318 (fast screens with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged). On main:
// case 20's two squared distances through the existing out-of-line distance_sq3f (the link inlines it) 431; through a
// file-local `dz * dz + dy * dy + dx * dx` helper of the point and the actor's position (the shape of other files'
// squared-distance helpers) 431 at 2416 B, with case 20's arithmetic then exactly retail's (aligned 165 -> 149); that
// with the iterator set up data, index, datum_index 431. On lane 5 r233's 249 lead (its match-only forms and the
// parameter re-read, as listed): + that helper 399 (case 4's dot flips, a symbol-count state; with 1 or 2 unused
// initialised longs 254); + case 20's main arm returning through `{ local_30 = 1; goto local_31; }` 229 (2404 B,
// retail's epilogue copy there); + case 6's four fields and the 0x29 flags through a file-local fill helper, the 0x48 OR
// through the global, 228 (case 6's two ORs then split as retail's); + case 20's else arm as `else local_3 = b0 == NONE
// || d1;` 216 at 2396 B (aligned 35; its `mov al, [d1]; jmp` into the test is then retail's); the two request globals
// typed as pointers 229; the two facing publishes through one helper 643 (actor/state exchange). The 216 state holds
// for 1, 2, 9, 10, 17, 25-27, 33 and 34 unused longs; at 4, 5, 12, 13, 20, 28-30, 36 and 37 (293) case 2's x-term
// order is right but cases 4 and 20 are not. Left on 216: the tail's scratch rotation (the second publish, the 0x110ab0
// argument, the 0x290 pair, the 0x470 pair and the timer conversion are one register step off; on main they are
// retail's), case 2's x-term order, case 6's first flag store and result-pointer load, case 18's selector load. On 216:
// the fill helper's stores in other orders 215 to 216 (two orders exchange actor and state, 506 to 508); case 18's
// selector stored before the 0x20 field 218. Held as a patch (match-only forms).
// M3 lane GA r33 (46 fast trials, 0x258a00/0x258cf0/0x25a130/0x259ec0 MATCH, 0x110ab0 164; control 429 at 2416/2396 B,
// body unchanged): on the clean 2396 B retail-shaped lead (no volatile, no match-only swaps, actor EDI / state EBX),
// passing local_0->unknown018 in cases 5/9/11 495 (2396 B; + cs_dist_sq_kji 474 at 2396 B; on main 465 at 2416 B);
// scalar 2-D inits / scalar +0x468+0x470 / direct case 20 pos / all combined (+ pub1/pub2/no-c4/no-c18/assign-c2)
// 562-677 (main + scalar +0x468 619, flips); arg_2 direct 613; bool local_3 / separate tail state / byte bitfields /
// TEST_FIELD_BIT byte / local_2 after local_3 495 each; direct return-1 epilogues 507; case-1 early return 622;
// actor ref 489; pub2_member alone 590 (EDI), + any 1-4 u18 sites flips state to EDI and overshoots actor to EBP
// (act=EBP, dat=EBX, st=EDI: 450-566; same with c2_mem + 4 u18 518); ZERO-VOLATILE EXACT RETAIL REGISTERS
// (act=EBX, dat=EBP, st=EDI, +0x51, automatically matching retail's case 1/5/21 arg_2 live-range splits) reached by
// u18 (4 sites) + pub2_member + direct case-18 reads (noc18) 454 (2412 B, 623/623 insns), + cs_dist_sq_kji + case-2
// type/mode/vector order 433 (2412 B; fewer u18 sites or single-ref case 18 revert to EDI 605-633).
// M3 lane 8 r248 (fast screen with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged): the result
// flag as `bool local_3 = true;` 429 (same code); the flag declared ahead of the two getters 465 (first difference +0x2);
// the state view `local_2` declared first 429 (same code); both first 465; `local_30` declared after the flag 429.
// Reading: retail loads the result-pointer global after the state flag's `or` in cases 6 and 21, where ours hoists it
// to the case's top, and keeps case 6's two flag ORs as two stores (the first result forwarded in DL).
// M3 lane 11 r181 (fast screen with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged): retail's jump
// table lays the case blocks out in this body's source order (case 13's entry is the shared return-1 block after case
// 0). Case 4's dot through dot3f with the state's facing first and no copy 611 (2400 B, exchanged at +0x9); an
// explicit `default: break;` 429 (same code); case 21 placed after case 20 522 (2440 B), case 6 there 516 (2432 B),
// case 18 there 522 (2436 B).
// M3 lane 16 r204 (fast with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130 listed, which gives the full check's 429; the
// function alone builds 476 there; body unchanged). Reading of case 6: retail ORs the slot's flag byte in two steps
// (`or dl, 0x29`, a store, `mov cl, dl; or cl, 0x48`, a second store), so DL and CL are both busy and the result
// pointer's load waits for EAX until the slot pointer dies; ours folds the two into one `or cl, 0x69`, leaves EDX free
// and loads the result pointer at the top of the block (the same early load in cases 18, 21 and 14). Forms: the flag
// byte as eight single-bit fields set one by one (bits 0, 3, 5, then 3 and 6) 426 (one `or byte ptr [eax + 0x22],
// 0x69`); the first OR moved ahead of the +0x20 store, the +0x28 store or the +0x2c store 429 each (same code), ahead
// of the +0x1c store 605; the two slot globals as one record 429 (same code); as one two-element array 426 (the result
// pointer then loads late as retail, but 0x258a00 7: its flag read no longer rises above the two stores), the same
// through two address-taking pointer locals in 0x258a00 426 (0x258a00 7), the result global set as `*&g = ...` 429
// (same code).
// M3 lane 11 r186 (fast screen with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 429; body unchanged). A forced-ranking
// search over 24 single allocator decisions leaves every one at 429 (first difference +0x4f), so the first difference is
// the block layout, not a register choice. Forms: case 7/8 leaving early when bit 4 is clear and falling into case 0's
// flag test 429 (same code); case 10 as `unknown8c == false` 429 (same code); case 11's object read through a `short *`
// 429 (same code); case 14's request pointer named ahead of the state flag store 429 (same code); case 9 as one
// expression, `local_3 = arg_1 != unknown018 || !playing` 497 (2432 B); case 20's else arm as `local_3 = b0 == NONE ||
// d1` with no test 523 (2432 B).
// AC671: the default branch still spans the late completion block. One minimum comparison for the two level selectors 635,
// acknowledgement first with inclusive level comparisons 596, selecting both acknowledgement flags from the completion bit 482.
// Paired assignments to the target consumers 429, copying the first consumer's fields to the second 429. Choosing held facing
// before turn initialization 559, final motion result for the latch clear 429, activation result for the latch set 486.
// Grouping the three status queries before the countdown cases 494 (2424 B). Body unchanged.
// Using the position query's returned point for projection, nearest-object scan or selected
// object scored 601/423/421. NOT kept: the 421 form still differs on 409 instruction rows.
// Its eight-point gain comes from shorter loads through EAX where retail reads the stack.
// Both distance queries through their returns scored 505, all three 464. A shared position
// query and subtraction filling a displacement scored 653 with either the stack point or
// the returned pointer. Returning the displacement by value scored 735. A shared squared-
// distance query in both tracking paths with the direct projection scored 728.
// M3 lane GA r48 (67 fast trials across 6 batches + plain check across all 30 file functions, 0x110ab0, 0x185be0,
// 0x1c4590, 0x24cf66; control 429 at 2416/2396 B, +0x51, al 165, mk 135): a 413 lead, not kept, (2404/2396 B, +0x51, al 166,
// mk 115; all 32 matched peers MATCH) by combining: case 4 existing dot3f(&displacement, &local_2->field_c) dropping the
// facing copy, case 7/8 ternary `arg_1 == local_0->unknown018 ? local_0->unknown264 : true` (verbatim case 7/8), removing
// `case 13: return 1;` so local_31 is the sole return, passing local_0->unknown018 in cases 5/9/11 to keep act=ebx,
// testing `!local_1->unknownac` first in case 20 with `{ local_30 = 1; goto local_31; }` (places `if (local_3) return 1;`
// at retail's 0x2597ee right after case 0, matching 21 insns across case 7/8/0/return-1 and 36 insns across cases 9/10/12
// verbatim), and `? 1 : 0` in case 1's tail (verbatim 64-insn tail with `mov eax, 1; xor eax, eax`). Also tried (not kept):
// with cs_dist_sq_kji + kji case 4 dot 411 (2404 B, al 155, mk 106; inline kji 412); case 2 whole-vector copy 608 (flips act/st);
// case 4 kji direct/disp alone 613/611 (flips act/st); case 7/8 ternary alone 489 (mk 109); drop case 13 / case 13 break
// 477; direct returns 483 (mov ax, 1); case 5 if/else 592; case 18 cached refs 583/486; case 20 kji alone 431 (al 149);
// case 20 early ret alone 498; case 20 both goto 536 / + u18 + c4disp 437; case 20 unknownac first with else-goto 453/455
// (2396 B, dot3f 472 al 137 mk 96); u18 only in case 5 or 5+9 638/635; GA33 lead combinations 477-638.
// Review: the 413 needs match-only forms (the goto, `? 1 : 0` on a comparison, the operand swaps, case 20's reorder)
// and each ordinary part alone scores worse, so the body stays as it was (lead only, kept as a note).
// M3 lane 8 r260 (plain checks; the reduced image builds this function differently, 476 there; control 429 at 2416 B):
// case 4 as `dot3f(&local_2->field_c, &displacement)` with no facing copy 611 (2400 B, first difference +0x9: the actor
// EDI / state EBX exchange); that with case 5's closing compare read through the state parameter (`((s_258cf0
// *)arg_2)->field_0`, where retail reloads the parameter's home) 611 (same code: the parameter and the local merge),
// with case 21's `|= 0x20` so 611 (same code); those three with case 2's aggregate copy 623 (2384 B); case 2's
// aggregate copy with the two parameter reads and no case 4 change 608 (2404 B). Allocator reading on the first form
// (reduced image): the datum ranks 227 (EBP), the state 192 (the only free register then EBX), the actor 179 (EDI).
// Body unchanged.
// M3 lane 16 r214 (fast with 0x258a00, 0x258cf0 and 0x25a130, all MATCH; control 429; body unchanged). Reading: case 7/8
// falls into case 0's `sete` and the post-switch test follows it, then the 32-bit return-1 block that case 13, the
// default and case 12's default share; every return in retail is 32-bit (`mov eax, 1` / `xor eax, eax`). Forms: case 13
// through the function's own exit idiom (`{ local_30 = 1; goto local_31; }`, as case 2) 477 (2404 B); the post-switch
// arms exchanged (`if (!local_3) {...} else local_30 = 1;`, diagnostic) 591 at retail's 2396 B (the decrement block then
// moves to the end, where retail keeps it after case 1); `local_3` declared first 465 (first difference +0x2); the
// result initialised at its declaration 429 (same code); case 20's else arm as `unknownd1 != 0` 481 (2420 B).
// M3 lane GA r54 (24 fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0; all matched peers MATCH; control
// 429 at 2416/2396 B, +0x51, al 161, mk 125; body unchanged): tail second publish with `unknown456 = true` before the
// vector copy 427 (al 159, mk 123, -2 under keep bar); dropping case 13 with case 20's else as `local_3 = b0 == NONE ||
// d1;` (zero gotos) moves `if (local_3)` cleanly after case 0 (0x2597ee), tail-duplicates case 5's merge and matches case
// 20's else and tail 0x110ab0 reg, cutting mk 125 -> 92 (494 at 2416 B, +0x51; + pub2 flag first 493, mk 90; + case 7/8
// ternary 492, + case 9/11/iter 492, + tail state_flags 492, + case 20 goto return-1 501 mk 85, + case 20 inline dz/dy/dx
// 494 al 150); both case 20 arms via `if (...) local_3 = false;` 503 (+ pub2 + member local_20 463, al 155; with case 13
// 533; + case 1/4 cond-false 502); case 1/4/20-ac cond-false alone 429 each (same code); member-wise point2f copies
// (local_20 500, local_6 498, all three 522); case 5 split check 676 (+0x9); case 20 player ptr / tail state_flags alone
// 429 each; clean retail-shaped base with drop-13 + else-or + case 2 agg + case 4 dot3f + case 18 locals + tail state_flags
// 606 (2372 B, +0x9, mk 72; + inline dz/dy/dx 592, mk 69).
// M3 lane 4 r291 (fast screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0; control 429; body unchanged):
// reference-bound reads: case 4's facing as `vector3f const &` with no copy 620 (2400 B, first +0x9: the actor/state
// exchange); the tail's facing source through a `point2f const &` 429 (same code); case 18's two references as
// `long const &` in a case block 431; case 21's 429 (same code); both 431; case 6's slot pointer bound by `byte *const &`
// to the global 643 (2448 B; 0x258a00 7). Reading: retail reads case 18's +0x8 and +0x6 before any slot store and keeps
// both references from before the calls, where ours reads them again after the slot stores; 0x25ab50 is a pure leaf in
// both builds, so this is not a callee write-summary difference.
// M3 lane GA r57 (18 fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0, all matched
// peers MATCH; control 429 at 2416/2396 B, +0x51, al 315, mk 125; body unchanged): tail `local_21` preset true or false
// 429 each (same code); case 20 `if (ac || d0) local_3 = false;` 429 (with drop-13 and else-or 494, mk 92), two-use
// `actor_pos` 429; case 12 `case 2` explicit `local_3 = true` 429; `long local_30` 429; direct `(s_258cf0 *)arg_2` casts
// 431; case 2 `41c/420` before `vector3f_assign` 431; case 2 `memcpy` / `s_actor_cs_move_view` / `vector3f turn_dir` /
// `41c/420` before aggregate copy 608 each (2404 B, +0x9: `41c/420` before aggregate copy matches retail's 10-insn
// interleaved turn publish verbatim while keeping the actor/state exchange); case 18 nested `0x25ab50` checks with
// scoped `ref_a`/`ref_b` (matching all 24 insns of case 18 up to `param`/`sel` order) 583 (with or without `param`/`sel`;
// on drop-13+else-or 634, mk 103); case 5 `!0xe70e0` if/else + pub2 flag-first 592 (with drop-13/c20/9-11/iter 633).
// M3 lane GA r59 (20 compiled fast trials across 2 batches with 0x110ab0 164 and 0x258a00/0x258cf0/0x25a130/0x259ec0 all
// MATCH; control 429 at 2416/2396 B, +0x51, al 315, mk 125; body unchanged): tail 0x465 `if/else` 594 (+0x9, flips
// actor/state) vs `? 1 : 0` 429 (2420 B, al 312, mk 124: 32-bit mov/xor); case 9/11 `unknown018 == arg_1` + pub2
// flag-first + 0x465 ternary 426 (2420 B, +0x51, al 308, mk 120, -3 under keep bar; + case 20 k,j,i `position` 428,
// al 300, mk 119); case 7/8 plain `if/else` (no ternary) 489 (+0x51, al 299, mk 98; with minor retail + iter order 491,
// al 291, mk 93); case 20 `index` before `datum_index` 429 (al 314), `local_0->position` 429, reusing `local_14` 451;
// case 2 split `goto local_31` 429, split `&&` 429; `local_1->command.*` directly 429; case 4 k,j,i with facing copy
// 475 (2432 B); case 5 true-first `if/else` 592 (+0x9); case 18 nested refs without `local_11` 583 (+0x9, mk 114);
// case 12 `case 2` goto + drop case 13 618 (2400 B, +0x9); preset `local_30 = 1` + drop case 13 659 (2356 B, +0x8);
// combined zero-volatile zero-swap retail-shaped body (minor retail + iter order + case 7/8 `if/else` + drop 13 +
// case 2 41c/420+agg + case 4 k,j,i direct + case 18 nested + case 20 else-or) 602 (2376 B, +0x9, mk 70; + u18 605,
// + pub2 member-wise 540 at 2396 B, +0xa).
// M3 lane 7 r261 (fast screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0, peers MATCH; control 429). Kept:
// case 4's dot with every product spelt `facing.x * displacement.x` (main mixed `displacement.i * facing.i` with
// `facing.j * displacement.j`) 399 at 2416 B: case 4 three bytes shorter and the case 20 loop head then padded as in
// retail; every product `displacement.x * facing.x` 466 (2432 B). Forms on main: case 2's publish stores through the
// actor view's typed fields 429; the two request globals typed as pointers 429; case 20's 0xb8 / 0xd0 reads through
// typed record fields 429 (same code each). On the 399 body: case 4 without the facing copy 611 (2400 B, +0x9, the
// actor/state exchange); case 4 as `dot3f(&local_2->field_c, &displacement)` 611; case 2's turn vector as an aggregate
// copy 607 (exchange); `case 13: return 1;` dropped 471 (2400 B); case 20's else arm as `local_3 = b0 == NONE || d1;`
// 514 (2432 B).
// M3 lane 5 r282 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0, peers MATCH; control 399; body
// unchanged): case 7/8's flag test written inline with no named bool 463 (2400 B); the tail's planar facing copy declared
// at the top of the tail block and assigned in place 399 (same code); case 18's selector stored ahead of the +0x20 value
// (the order retail reads them) 399 (same code); the 0x465 flag as `? 1 : 0` 399 (2420 B, retail's 32-bit mov/xor there);
// case 4's dot through the existing dot3f on the facing copy 468 (2432 B). Allocator reading: main colours the datum (227,
// EBP), then the actor (184, EBX) and only in a later pass the state (91, EDI); with case 4 reading the state's facing in
// place the state is coloured in the actor's pass (192, ahead of the actor's 179), because the case 6 and case 18 blocks
// then count ten candidates each (six and five on main); a forced decision lifting the actor one step gives 524, not retail.
// The dispatch default still jumps past the countdown exit. Unavailable-actor break 540, completion assigned in
// the two inactive paths 411, inactive post-call break 540, direct entry on successful start 631. Carrying failed
// completion to the latch read 596, grouping the point test with movement 649, with inactive exits 647, carrying
// start eligibility 581, sequential motion observers after the unavailable-actor exit 512. Both 2396-byte forms
// change the prologue at +0x3.
// Resolving the point command's movement fallback before dispatch scores 612, peeling its point test 778.
// A shared position query before the switch scores 736, or 608 inside the spatial cases.
// Classifying a non-owner observer as complete gives 633, a common early return 644, dispatching
// observers inside the ownership check 637, and leaving on mismatch before selecting the observer 593.
// The default still reaches the later completed exit. Publishing the nearest handle after the scan
// scores 438, the winning datum 450, just the active clear 450, and just the handle 450. Testing
// the final squared-distance improvement gives 448, retaining the absolute player index 466.
// Sharing the range verdict with the tracked-object path gives 494, or 536 with the delayed handle.
// The datum form keeps the 0x1c frame. The shared verdict at 494 is 2400 bytes.
// M3 lane GA r64 (20 fast trials across 2 batches with 0x110ab0 164 and 0x258a00/0x258cf0/0x25a130/0x259ec0 MATCH;
// control 399 at 2416/2396 B, +0x51, al=313, mk=97; body unchanged): tail unknown456=true before vector copy 397
// (al=311, mk=95); cases 9/11 unknown018==arg_1 398 (mk=95); both + case 4 k,j,i on facing copy + case 20 k,j,i +
// iterator index-first 396 (al=352, mk=94, under keep bar); typed pointer globals g_502400/g_5023fc 399 (direct slot
// writes 401); case 20 k,j,i alone 399; case 20 iterator index-first 399; case 4 k,j,i on copy 399; drop case 13 +
// case 20 else-or 494 (mk=90); case 18 cached refs 635 (+0x9); case 20 reuse local_14 421; case 1 <=1.f 522; u18 in
// cases 5/9/11 488 (+ case 4 direct k,j,i + case 2 aggregate 622 at 2384 B, +0x9); case 6 split via global 444; case 5
// default-zero if 609 (+0x9); case 10 conditional clear 399 (623/623 insns, al=297); case 12 case 2 goto 631 (+0x9);
// tail !(field_3&8) first 554; GA48 actor-EBX lead with k,j,i direct dot 455 (2396 B, +0x51).
// M3 lane GB r64 (25 fast trials across 2 batches with 0x110ab0 unchanged and 0x258a00/0x258cf0/0x25a130/0x259ec0
// all MATCH; control 399 at 2416/2396 B, +0x51, act=ebx, al=179, mk=127; body unchanged): on the 399 base, case 4
// `dot3f(&facing, &displacement)` 468 (2432 B), direct subtraction without `displacement` 402, `facing` declared
// before subtraction or before `0xb9dd0` 400/400; case 2 `vector3f_assign` without `turn_facing` pointer 401, `2D+z`
// copy 481, `41c/420/44d` before `vector3f_assign` 401, value-copied `turn_facing` with `vector3f_assign` 669 (2448 B,
// +0x9); case 5 `short ticks = 0` local 488; case 7/8 ternary `arg_1 == unknown018 ? unknown264 : true` alone 474
// (2408 B, al=176, mk=123); case 6 `cs_slot_4c_fill` helper + `((byte *)g_5023fc)[0x22] |= 0x48` 445 (2420 B,
// al=177, mk=125: emits retail's split `or dl, 0x29`/`or cl, 0x48` without reloading `g_5023fc`), plain `local_8`
// + global `|= 0x48` 443 (2420 B, al=175, mk=123); case 20 direct `dz*dz + dy*dy + dx*dx` subtraction 401 (al=163,
// mk=114; y,x,z loop order 401; + minor retail orders 398, al=162, mk=117, -1 under keep bar); case 7/8 ternary +
// case 6 fill 443 (2416 B, al=174, mk=121), + case 20 direct sub 443 (al=160, mk=114; `0x1b9640` store order 443),
// + minor retail orders 441 (2420 B, al=152, mk=106). On the zero-volatile zero-swap retail-shaped base: adding
// `unknown018` at all 4 call sites in cases 5/9/11 + scalar 2-D inits (`local_6`/`local_20`/`local_22`) + scalar
// `+0x468/+0x470` still exchanges actor/state (+0x9: 624, without case 18 locals 591, with case 4 copy 643, with
// direct case 20 sub 591); restoring GA r33's `pub2_member` with `unknown018` + case 6 fill + case 7/8 ternary +
// case 20 direct sub + minor retail forms keeps `act=ebx` at exact 2396/2396 B (`+0x51`, 527, 615/623 insns).
// M3 lane GC r4 (20 compiled fast trials across 2 batches with 0x110ab0 164 and 0x258a00/0x258cf0/0x25a130/0x259ec0
// MATCH; control 399 at 2416/2396 B, +0x51, al=157, mk=99; body unchanged): on the 399 base, unsigned flag masks
// (`4u`/`8u`/`0x10u`/`0x20u`), `(byte)` masks, `case 20` `target` local, `case 20` top-scoped iterator, `case 2` typed
// fields with nested `case 6`, `case 2` `dot_product2d` operand swap, and tail `byte tail_flags` local all tie 399
// (same code: unsigned/byte masks fold to the same shared constant candidates); early `local_30 = 1; goto local_31;`
// exits in case 1 (582), case 4 (497), cases 1+4 (646), cases 1+4+20 with case 13 dropped (647, + case 12 665 at +0x9;
// + `!d1` else 614), and request cases 6/18/21/14 (580) all regress; `case 4` k/j/i subtraction with facing copy 447
// (2432 B, al=139); `case 20` `!unknownac` first 497. On the clean zero-volatile zero-swap retail-shaped base (case 2
// typed aggregate copy, case 4 `dot3f`, case 18 held refs, case 13 dropped, case 20 else-or): unsigned masks 566, early
// request gotos 566, tail `tail_flags` local 563, and cases 1+4+12+20 gotos 631 all keep actor EDI / state EBX (+0x9).
// M3 lane 12 r230 (fast with 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0, all MATCH; control 399, aligned 162/161/106).
// Readings: the first difference is the tail's 0x6d4 pair copied through EAX/ECX where retail uses ECX/EDX (the
// scratch cursor one step behind; temporaries are given out walking the code backward, so the cause lies after it);
// case 18 reads all four datum fields ahead of every store into the shared record, where ours re-reads 0x6, 0x28 and
// 0x2c after the first store. Forms: case 20's else arm as `local_3 = unknownb0 == NONE || unknownd1` 514 (2432 B);
// case 6's second flag OR after the 0x20 flag store 402 (2416 B); case 4 through the existing dot3f (state facing
// first) 611 (2400 B, first +0x9); with the else arm 635 (2416 B); all three 637. Body unchanged.
// m3 lane 13 r197 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0 and 0x25a130; control 399 at 2416 B; body unchanged): case 4
// reading the state's facing at each use, re-measured on the r261 dot, 611 (2400 B, first +0x9, exchanged); that with
// the actor's held unit index passed in cases 5, 9 and 11 471 (2400 B, registers back, aligned 126 against 114); plus
// case 2's turn vector as an aggregate copy 622 (2384 B, +0x9); the tail's two planar copies member by member 471
// (2428 B); case 5's zoom level named before the rate test 399 (same code).
// M3 lane GD r11 (52 compiled fast trials across 5 batches with 0x110ab0 (164) and 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 all MATCH; control 399 at 2416/2396 B, +0x51, act=ebx, !! 379, al=157, mk=99; body unchanged). Structural
// findings: (1) case 5 as `!function_e70e0(...) ? 0 : g_510c54->field_2_3` matches retail's `jne; mov [edi], ax`
// without `xor eax, eax` (`489` on main, `al=153, mk=95`); (2) writing case 20 with no runtime assignment to `local_3`
// (`if (unknownac || d0) local_3 = false; else if (unknownb0 != NONE && !unknownd1) local_3 = false;`, zero `goto`)
// with `default: break;` (dropping `case 13: return 1;`) moves the post-switch `if (local_3)` exit back to retail's
// exact slot immediately after case 7/8 and case 0 (`0x2597ee`), restoring all three retail case 5 reload arms,
// case 7/8, case 0, case 10, and case 20's `if` arm verbatim: on main 464 (`2424 B, act=ebx, mk=94`; `+ c5/c78/c6/minor`
// 506 at `al=143, mk=97`), and on the direct-facing + `unknown018` (cases 5, 9, 11) + case 5 `!0xe70e0` + case 7/8
// ternary base **419 at exact 2396/2396 B** (`act=ebx, +0x51, al=167, mk=96`, held as a patch; `+ case 6 split OR` 421
// at `2396 B, mk=94`, `+ minor` 424 at `2400 B, mk=92`, `i,j,k` dot 421 at `2396 B, al=159, mk=94`; `+ case 18 refs`
// 615 at `2396 B, mk=84, +0x9`; `+ case 2 aggregate` 599 at `2384 B, mk=87, +0x9`). (3) Without moving the exit,
// direct-facing `k,j,i` + `unknown018` (cases 5, 9, 11) + case 5 `!0xe70e0` + case 7/8 ternary gives 466 (`2384 B,
// act=ebx, al=146, mk=88`), and with case 6 split OR + minor retail (`9/11 unknown018 == arg_1`, `tail 456`,
// `0x465 ? 1 : 0`, `c20 index-first`) 460 (`2404 B, act=ebx, al=139, mk=83`, held as a patch). Other trials: `case 13`
// as `break;` / `default: break;` / `local_3 = true; break;` / `local_30 = 1; goto local_31;` 471 each (`2400 B`;
// `+ c5/c78/minor` 465 at `2396 B, al=149`), eliminating `local_30`/`goto` 480 (`2400 B`), `unknown018` subsets
// (c5 / c5+c9 / c5+c11 / c9+c11 / c11 alone) all exchange actor/state (`+0x9`, `584..628`), proving all three cases
// are needed to hold `actor=EBX` without case 4's facing copy (while case 9's `unknown018` drops one instruction
// shifting cases 9-20 by 1 line in the 419 lead).
// M3 lane 12 r234 (H2M_FAST with 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0 MATCH, 0x110ab0 164; control 399, aligned
// 125, register-masked 69). Allocator ranking on main: the datum 227 (EBP), the actor 184 (EBX), the state 91 (EDI,
// with a second two-use web of the state parameter); with case 4 through dot3f the state is one web at 192 and passes
// the actor's 179, hence the exchange. Retail reads the same actor and state fields as that form (per-offset counts
// agree) but joins the state into EDI six times (`mov edi, edx` after a reload from the parameter's home: both case 5
// arms repeat the `field_0 == 0` test with the reloads, and the case 5 ternary, case 9 and later arms do the same),
// so its state webs are split where ours is one. Forms: case 4 through dot3f 611 (2400 B, +0x9); case 5's ternary
// negated alone 489; with the dot 603; the dot with case 2's turn vector as an aggregate copy 623 (2384 B); the dot
// with the displacement declared ahead of the point 611 (same code as the dot). Body unchanged.
// M3 lane GC r14 (12 fast trials with 0x110ab0 164 and 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0 all MATCH; control
// 399 at 2416/2396 B, +0x51, al=313, mk=96; body unchanged): on main: case 4 k,j,i sub with facing copy + minor retail
// orders (case 9/11 cmp, case 20 k,j,i + idx-first, tail 456-first + 465 ternary) 397 (2420 B, mk=92, -2 under keep
// bar); dropping local_30/goto keeping case 13 480 (2400 B). On GD r11's 419 base (2396 B, act=ebx, +0x51): adding
// minor retail orders + case 6 split OR hits 470 at exact 2396/2396 B (al=289, mk=61: tail, case 5 reloads, cases
// 7/8/0/10/12 and case 20 scan match); `else if (b0 != NONE) local_3 = d1` 496 (2368 B); dropping local_30/goto + case
// 12 direct return 636 (+0x9). On the full retail-shaped base (case 2 agg, case 4 direct k,j,i, case 5/7-8/6/18/20, no
// u18): splitting `arg_2` into switch vs tail `s_258cf0 *` locals, switch-scoped state local, case 5 `((s_258cf0
// *)arg_2)->field_0` compare, and `__forceinline` slot 4c/7e helpers all copy-propagate and tie 633 (2380 B, +0x9,
// mk=60/64); `__forceinline` tail helper 614 (2412 B, +0x2, mk=98/101); direct returns without local_30/goto 638
// (2372 B, +0x9).
// M3 lane 5 r298 (H2M_FAST with 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0 MATCH, 0x110ab0 164; control 399 at 2416 B,
// aligned 125, masked 76). The extra 20 bytes sit in the switch's cases (about 12 by case 2's block, 16 more by case 6,
// then the tail gives some back). Combinations on main: case 5's ternary negated with the +0x465 byte as `? 1 : 0` 493
// (2420 B); case 20's result written as two clears (`if (unknownac || d0) local_3 = false;` and `else if (b0 != NONE &&
// !d1) local_3 = false;`) with case 5 negated 509 (2428 B), with the +0x465 form too 513 (2432 B); case 13 through the
// shared exit with the +0x465 form 475 (2404 B); case 18's two targets read into block-scope locals ahead of the
// validation calls 613 (+0x9, actor and state exchanged), with case 5 negated 610. Body unchanged.
// M3 lane GA r81 (26 fast trials across 2 batches with 0x110ab0 164 and 0x258a00/0x258cf0/0x25a130/0x259ec0/0x259d90
// MATCH; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): still differs in case 2's 3-word turn-facing
// copy, case 4's direct facing dot (removing the facing copy without unknown018 in cases 5/9/11 flips actor/state),
// the switch join block after case 7/8, case 6's split OR, case 18's held targets, and case 20's inline return-1 /
// cross-jump. Tried on 399: typing s_cs_state directly (no local_2 cast) 401; case 2 member-wise i/j/k + unknown41c/420
// 479 (act=ebx); case 20 no-runtime-assignment clears alone or else-only 524/524 (2440 B); case 20 direct y,x,z/z,y,x
// subtraction 401 (+ minor retail orders 398, -1 under bar); case 20 direct dz/dx/dy loop + dx/dy/dz else (matches
// retail's 17-insn else FP verbatim) + minor 398; case 18 nested 2-use ref_a/ref_b 635 (+0x9, act=edi); drop case 13 +
// case 5 !0xe70e0 + case 7/8 ternary + case 20 inline `{ local_30 = 1; goto local_31; }` (matches retail's 0x2597ee
// join, all three case 5 reload arms, and case 20's 13-insn if-arm epilogue verbatim, shifted +4 insns by case 4's
// facing copy) 499 (+ exact FP + minor 502; + case 6 split OR 538; + case 2 member i/j/k 517/529; if-arm-only goto
// 484 / + FP+minor 483, al=157, mk=87; without case 5/7-8 swaps 537). On the 419 (2396 B, act=ebx) direct-dot + u18
// base: typed s_cs_state 417 (without u18 578, act=edi); case 2 member i/j/k 438 (2380 B, mk=95); + case 20 y,x,z/z,y,x
// + minor 430 (2384 B, mk=86); + typed s_cs_state + case 6 split OR 419 (2396 B, mk=90); case 20 direct y,x,z/z,y,x
// 417; case 20 inline goto + exact FP + minor + case 6 split + member i/j/k 446 (2416 B, mk=83; without i/j/k 450;
// without case 6 split 444).
// w5h r1328 (fast with 0x110ab0 164 and 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 MATCH; control 399 at 2416/2396 B,
// +0x51; body unchanged). Leads, match-only under the 11-25 ruling (flipped compares, moved stores): cases 9 and 11
// comparing `local_0->unknown018 == arg_1` 398 (retail `cmp [ebx + 0x18], eax` at 0x259898 and `cmp [ebx + 0x18], edx`
// at 0x259925; cases 5, 6 and 7/8 keep the argument first, 0x25980d, 0x25996a, 0x2597c8); with the second facing
// publish storing `unknown456 = true` ahead of the `unknown458` copy as well 396 (retail stores the byte at 0x2595ca,
// between the copy's second and third dwords). On 396: `? 1 : 0` at +0x465 396 (2420 B, same code); `*(short
// *)g_502400` ahead of `field_3 |= 0x20` in case 14 627 (+0x9, the actor and state registers exchanged). Left: case 2's
// `vector3f_assign`, which retail copies into `unknown424` as dwords at 0x2596cf (every aggregate spelling exchanges
// the registers), and the tail's scratch-register rotation.
// M3 lane GA r84 (24 compiled fast trials across 2 batches with 0x110ab0 164 and 0x258a00/0x258cf0/0x25a130/0x259ec0/
// 0x259d90 MATCH; control 399 at 2416/2396 B, +0x51; body unchanged): `case 2` `vector3f_assign` reading `unknown4d8`
// directly (dropping `turn_facing`) 401 (act=ebx; still `movss`; + direct `case 4` `dot3f`/`k,j,i` 611/611, + `B01`
// join 587/587, + `clear` 578 at 2396 B, + `case 18` nested refs 635/593, + `case 5` `if/else` 623, all `+0x9`
// exchanged); `case 2` `memcpy` or local `vector3f` copy matches retail's `mov edx/eax; lea ecx, [reg+0x424]; mov
// [ecx], edx; mov edx, [reg+0x4e0]; mov [ecx+4/8]` verbatim at 607 (`+0x9`; + direct `case 4` `k,j,i` 624, + direct
// `case 20` pos 624); `case 2` by-value helper 607 (out of line; + `case 4` 632); `case 2` dword copy + `case 4` 611;
// `case 5` negated/positive `if/else` on main 608/635 (`+0x9`); `case 12` / tail `0x10` early gotos 631/631 (`+0x9`);
// tail `0x468` before `0x466` 401; `case 1` through `local_2` 399 (same code).
// M3 lane GD r22 (21 compiled untried fast trials across 2 batches with 0x110ab0 164 and 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout; control 399 at 2416/2396 B, +0x51, act=ebx, al=194, mk=109; body
// unchanged): on 399: `default: break;` + case 20 inline `{ local_30 = 1; goto local_31; }` + `else if (b0 != NONE)
// local_3 = d1` 488 (`2416 B, act=ebx`), + `else if` inline goto 531 (`2444 B, act=ebx, mk=104`); zero-`goto` `short
// local_30 = 0; ... { local_30 = 1; return local_30; }` + `default: break;` 471 (`2400 B, act=ebx, al=184`), + case
// 5/7-8/20 473; case 4 `dot3f(&displacement, &local_2->field_c)` 611 (`+0x9, act=edi`), `vector3f const *facing`
// `(k+j)+i` 620 (`+0x9, act=edi`), facing copy `(k+j)+i` 399 (`al=192`); case 20 parenthesized `(k*k+j*j)+i*i` 401;
// `cs_slot_7e_fill` inline helper in case 18 (with or without `ref1`/`ref2` locals) 635 (`+0x9, act=edi`, even without
// `ref1`/`ref2`, proving extra case 18 temporaries push `state` above `actor`); 2-site tail `cs_actor_publish_facing`
// helper (flag-first or facing-first) 417 (`act=ebx`); `local_2` in case 1 and tail 399 (same code). On GD r11's 419
// (`2396 B, act=ebx`) base: case 20 inline goto + `else if d1` 468 (`2384 B, act=ebx`, moves exit to case 20 end;
// keeping case 9 `arg_1` 628 `+0x9`, + dropping case 2 `turn_facing` 628 `+0x9`); case 20 dual inline gotos 441 (`2412
// B, act=ebx, mk=107`: matches retail `0x259bee..0x259c16` verbatim while tail-duplicating `d1`); `cs_slot_7e_fill` with
// `ref1`/`ref2` matches retail's entire case 18 load/spill/`g_502400` schedule verbatim (`617` on 419, `613` on dual-goto
// at `mk=103`, `+0x9, act=edi`); case 4 `(displacement*facing)` `(k+j)+i` 419; 2-site tail helper + case 20 `(k+j)+i`
// 477 (`2396 B, +0xa`: swaps `actor` EBP / `datum` EBX).
// M3 lane 12 r239 (H2M_FAST with 0x258a00, 0x258cf0 and 0x25a130, all MATCH; control 399 at 2416 B; body unchanged):
// allocator ranking on the body with case 2's aggregate copy and case 4's facing read in place: the state 190 over the
// actor 187 in the deciding pass (ties go to the state); a forced-ranking search with the state below gives 417 (2384 B),
// so the flip alone does not beat 399. On lane 3 r318's 216 lead (re-applied: 216) the state's margin comes from case
// 21's flag set after the 0x1c1080 call (+32: two pointer uses in a block of eight candidates); retail reloads the state
// from its argument slot there (0x259a46) because EDI carries the call's argument. That lead with its volatile read only
// 295 (2400 B, registers right), with its unused local only 610, with neither 486 (2396 B, exchanged); on the last,
// case 6's fill helper dropped 486, case 18's held targets dropped 480, both 480, one inline helper for the four request
// cases' flag set and type post 485, that helper with both drops 370 (2396 B, 618/618 instructions, still exchanged; it
// keeps the lead's match-only forms; its last pass ranks the state 202 over the actor 171).
// M3 lane 5 r302 (H2M_FAST with 0x110ab0 (164) and 0x258a00, 0x258cf0, 0x25a130 MATCH; control 399): case 20's flag
// cleared by an if (`if (ac || d0) local_3 = false;`) 399, that with local_3 a bool initialised true 399, the bool alone
// 399 (same code each); the clear with case 7/8's flag as `arg_1 == unknown018 ? unknown264 : true` 474 (2408 B); case
// 20's else arm as `local_3 = unknownd1 != 0` 466 (2420 B). Body unchanged.
// M3 lane 11 r219 (fast screen with 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x110ab0, all MATCH; control 399): case
// 6's flag byte as a named two-use local (`flags = local_8[0x22] | 0x29;` stored, then `flags | 0x48` stored) 631 (+0x9,
// the actor and state registers exchanged; the two stores still merge into one `or 0x69`); the tail's facing copy
// (`local_20`) member by member 463 (2420 B); the first facing publish through a `vector3f const *` local 399 (same
// code); case 5's `local_3 = field_0 == 0` written in both arms of the unknown99 test (retail repeats the compare per
// arm) 608 (+0x9, exchanged); that with the e70e0 ternary as an if/else and the compare in each of the three arms 667
// (2440 B). Body unchanged.
// M3 lane GC r26 (27 compiled untried fast trials across 3 batches with 0x258a00/0x258cf0/0x25a130/0x259ec0/0x259d90
// MATCH and 0x110ab0 164 unchanged; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on the clean retail-
// shaped base (518 at 2384 B, +0x9, act=edi, al=204, mk=63): storing unknown41c=3/unknown420=4 before unknown424.vector
// matches case 2's turn-copy schedule verbatim (518, al=202, mk=61); adding case 6 fill helper + global |= 0x48, case
// 18/21 held refs and typed g_502400/g_5023fc reaches 632 (2380 B, +0x9, al=164, mk=38), with case 20 distance_sq3f
// 519 (mk=44/56) or direct dy/dx/dz + continue 519 (al=149, mk=40). Typing s_258cf0+2 as word flags_w flips actor=EBX,
// state=EDI at 352 (2412 B, +0x51, al=79, mk=34, snapping cases 1/2/4/7-8/0/5/9/10/11/18/21/20 to retail; on main 529),
// but emits wrong-width 16-bit word loads where retail reads byte ptr [edi+3] (not kept); 1-bit byte bitfields emit
// identical 8-bit code (632, act=edi). Also tried on retail base: direct returns + if (!local_3) + case 12 return 1 619;
// case 1 `if (d > 1.f)` 518; named s_actor_view fields 518; tail early `if (unknown007) return 0` 547 (on main + drop13
// + case 12 return 1 482, act=ebx); tail `!(field_3 & 8)` first 556; case 20 `if (ac || d0)` clear 530; case 5 if/else
// 577; case 12 if/else 531; nested unknown4d5 632; case 4 no-displacement 633 / swapped dot3f 519; *g_502400 before
// field_3 |= 0x20 632; early-break request cases 632; case 21 arg_2->flags3 + case 1 local_2 632; keeping case 4 copy
// 634 or case 2 vector3f_assign 584; main + 41c-first + case 1 > + distance_sq3f + minor 400 (act=ebx). Body unchanged.
// M3 lane GD r33 (33 compiled untried fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0
// and 0x259d90 all MATCH; control 399 at 2416/2396 B, +0x51, act=ebx, al=191, mk=121; body unchanged): on the clean
// retail-shaped base with matched 0x110ab0 (520 at 2384 B, +0x9, act=edi, al=209, mk=69): case 20 `else { local_30 = 1;
// goto local_31; }` reaches exact 2396 B at 508 (620/623, al=202, mk=62, act=edi); keeping `else if (unknownb0 != NONE)
// local_3 = unknownd1;` hits 623/623 at 2396 B (602, act=edi; unifying s_cs_state with s_258cf0 to drop the local_2 alias
// 602 identical code; direct returns without local_30/goto 614 at 2384 B; case 20 k/j/i 602; + case 6 global |= 0x48 604;
// case 2 component copy 615; tail memcpy+component copy 613; swapped case 4 dot3f 635; keeping case 4 facing copy 615).
// Also on r00: dropping local_5 via goto 520, inline 2D dot 631, case 1/4 `if (...) local_3 = false` 520, case 20 iter-first
// + direct dy/dx/dz 520 (+ case 6 global |= 0x48 485 at 2396 B), tail flag locals 631, passing local_2 520, nested
// `!(field_3 & 0x20)` 520, direct k/j/i case 4 632, case 2 two exits 520, local_0->unknown018 args with matched 0x110ab0 605,
// keeping case 4 copy 631. Standalone ablations on main (399): drop case 13 471 (act=ebx), case 7/8 ternary 474 (act=ebx),
// case 20 ret1 468 (act=ebx), drop local_5 401 (act=ebx), case 1 if + case 20 iter-first 399 (act=ebx), case 2 two exits
// 399 (act=ebx); case 4 dot3f 611 (act=edi), case 18 held refs 635 (act=edi), and case 2/5/9/11/tail cleanups 596 (act=edi)
// each independently tip state above actor. Body unchanged.
// M3 lane GD r36 (102 compiled untried fast trials across 8 batches + 1 plain check confirming all 29 file peers,
// 0x110ab0, layout flippers and fragiles MATCH; control 399 at 2416/2396 B, +0x51, al=191, mk=121): HELD 399 -> 270
// (-129, exact 2396/2396 B, 623/623 insns, +0x171, al=88, mk=46, actor=EBX/datum=EBP/state=EDI). On the retail-shaped
// base (drop case 13, case 2 aggregate copy after 41c/420, case 4 dot3f, case 5 `!e70e0 ? 0 : rate`, case 7/8 ternary,
// case 18 held ref_a/ref_b, case 20 single-exit goto return 1 + `unknownb0 == NONE || unknownd1`), multi-use byte flag
// locals (`tail_flags`, `updated_flags = field_3 | 8`, and case 7/8, 12, 14, 6, 18 byte flag locals) lower state's
// allocator weight enough for actor to reclaim EBX with zero wrong-width word reads and zero tail field re-reads,
// snapping the first 369 bytes verbatim plus cases 1, 2, 4, 7/8, 0, 5, 10, 12, 21 and 14. Other trials: retail base +
// flags_4d4..flags4 614-628 (act=edi); + case 2 m2a / scalar 2D / case 20 direct pos 627-672 (act=edi); + tail 0x458
// member copy overshoots datum to act=ebp (560-605, or 530/537 act=ebx at 2396/2408 B, al=98, mk=52 with agg + flags);
// case 2 direct member 0x424 / direct vector3f_assign + flags5 424 / 374-390 (act=ebx, 2408-2416 B); agg + case 6/18/21
// flag locals 545-553 (case 21 spills across 0x1c1080); case 6 alone 597 / case 18 alone 591 (act=edi); case 6+18 +
// case 6 global |= 0x48 289 (2408 B, al=79, mk=40; + case 9/11 cmp swap 287; + case 20 direct pos 422; without case 5
// swap 373); without case 6 global |= 0x48 276 (2400 B, 623/623, al=77, mk=41); dropping jump_flags + minor ordering
// edits reaches kept 270 at exact 2396 B (with minor ordering 274 / + case 9/11 swap 272; dropping f78/c12/c14 417-426;
// dropping updated_flags 616 act=edi; arg_2->flags3 in request cases 489 act=edi).
// HELD by machine 3: the kept form adds a second `goto local_31` exit in case 20 and drops case 13's `return 1`,
// beside match-only forms (aggregate copy, moved stores, restructured conditions); body unchanged (399).
// M3 lane GD r38 (99 compiled untried fast trials across 8 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged):
// `case 7: case 8:` falling through into `case 0:` (`if (!(flags & 4)) break; ... case 0: local_3 = local_2->field_0 == 0;`)
// matches retail's `0x2597e0 -> 0x2597e5` jump-table fallthrough and drops one real `local_2` IR use before register
// allocation, eliminating `case 18`'s `byte flags` local completely: with `case 20` direct `dx/dy/dz` `(dz*dz+dy*dy)+dx*dx`
// in both loop and else (matching all of `case 20` verbatim), `case 21` held `ref`, and `case 6` `byte flags` only,
// scores **175** (`2396/2396 B, +0x171, al=50, mk=22, act=ebx, dat=ebp`; without `c78` fallthrough collapses to `597`
// `act=edi`); adding `cur_flags = local_2->field_3; local_2->field_3 = cur_flags | 8; if (!(cur_flags & 0x10))` and
// `c6` merged `|= 0x69` reaches **124** (`2396/2396 B, 618/618 insns, +0x182, al=49, mk=25, act=ebx`; with `c6` global
// `|= 0x48` + `case 18` `sel` **163** at `+0x171, al=52`; with zero extra `goto` in case 20 via `if (ac || d0) local_3 = false;
// else if (b0 != NONE && !d1) local_3 = false;` **203** at `2396/2396 B, +0x171, al=59, mk=32`; with direct `return 1`
// in case 20 **181** at `2396 B`, emits `mov ax, 1`; all held as patches: still unmatched and rely on held forms).
// Dropping BOTH `case 6` and `case 18` `byte flags` locals: `case 21` `byte flags` alone flips `act=ebx` (`266` at
// `2408 B, al=57, mk=26`), and tail `wait8 = local_2->field_8` + merged `pub_flags = local_2->field_3` flips `act=ebx`
// with ZERO request-case flag locals (`436` at `2396/2396 B, 623/623 insns, al=55, mk=22`, matching cases 4/7-8/0/5/9-12/
// 21/14/20 verbatim; `wait8` alone `410` `act=edi`). With ZERO extra flag locals (`c78` fallthrough + `case 20` `dx/dy/dz`
// + `c21` held `ref` + clean tail `|= 8`), hits exact `2396/2396 B` and `623/623` insns matching `0x259cc2..0x259cf4`
// (`0x46c`, `mov al, cl`) verbatim (`612, mk=53, act=edi`), with all 39 retail `state` and 50 `actor` accesses matching
// 1-to-1; also tried on the clean base without flipping `act=ebx`: `timer0`/`timer8` locals, `short *` pointers,
// `target_facing` 3-use ptr, inline 2D dot orders, `case 6` `slot_flags`/`radius`/`veh`, `case 18` `val`/`sel`, typed
// `g_502400`/`g_5023fc`, early-break cases, nested `if`s, `case 20` `continue`/swapped `b0`, inverted `local_21`,
// `case 5` `if/else`, `case 1`/`4` clears, prologue reorder/renames, direct returns (`488-643`, all `act=edi`). Body unchanged.
// M3 lane GB r99 (167 compiled untried hand trials across 12 batches + 40 annealed permuter tries, fast check with
// 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 all MATCH, 0 caveats; control 399 at 2416/2396 B,
// +0x51, act=ebx; body unchanged): solved both remaining request cases 100% verbatim -- case 18 via an inline helper
// storing `+0x1e` selector before `long` `+0x20` value (on the 124 base: 124 at 2396 B, +0x182, al=49, mk=22, 65
// straight equal insns across cases 18/21/14/20) and case 6 via a split-bit inline helper (`flags |= 0x01` before
// vehicle, `|= 0x08` after seat, `|= 0x20` after far radius; or 2-bit `0x01`/`0x28`) plus a second inline helper
// (`flags |= 0x48`), matching all 22 insns of case 6 verbatim including `mov [eax+0x22], dl` after `0x2c` and
// `mov eax, [g_502400]` after `or [edi+3], 0x20` (inline without helpers fails to merge into `or dl, 0x29`, 364;
// case 18 inline without helper 351). Case 2's `{ local_30 = 1; goto local_31; }` simplifies to `local_3 = true; break;`
// with identical code (632); combining exact case 6 + exact case 18 + case 2 zero-goto on the clean base with zero
// flag locals scores 346 (full and fast, 2396/2396 B, 596/596 insns, al=161, mk=38, act=edi; with verbatim tail
// `t08` timer locals 615 at 595/596, al=157, mk=32 -- zero structural diffs left across all cases and tail, only the
// actor=EDI/state=EBX swap, 2-line case 2 dot side and -1 tail scratch cursor). Diagnostic probes on that 346 base:
// adding +1/+3/+8 actor GPR reads outside the loop (561/582/643) or +1 actor GPR read inside case 20's `while` loop
// (480) still keeps act=edi, proving actor weight is not the lever -- only lowering `local_2`/`state` priority (2
// non-CSE'd `local_2` refs) flips act=ebx. Flippers found with exact case 6 + case 18: `f18`+`cur_flags` 269 (al=43,
// mk=16, 213 straight equal insns across case 2..case 6, act=ebx); zero-flag-local tail `horiz`/`vert` 220 (2400 B,
// al=41, mk=19, act=ebx; flips back to act=edi 620 with split case 6); `vector3f const *state_vec` across tail publish
// and jump 542 (al=44, mk=22, act=ebx, 212 straight equal insns, adds `lea esi`); `byte tflags` across all 4 tail
// publish/jump uses 541 (596/596, al=56, mk=29, act=ebx, clears tail scratch cursor shift at 0x2595b1/0x259c4a/0x259cfa).
// Also tried on the 346 base without flipping act=ebx: 40 annealed permuter tries (602 s, best 346), `if (!((field_3 |= 8)
// & 0x10))` 346, `byte f = field_3 | 8` 376, `else if` tail forms 346, 1-byte `s_258cf0` bitfields 346, signed `char`
// flags 346, `bool local_3` 346, named `s_actor_view` fields 346, direct `arg_2` union 346, `s_cs_order *command` 346,
// `#pragma inline_depth(2)` 346, `case 13: break` 346, `s_258cf0` jump union 346, split `point2f`/`vector3f` fields
// 507-615, case 4 origin/facing copies 656-684, case 5 timer local 610, `__forceinline` switch/tail/post/dec/pub
// helpers 344-664, numerical switch order 629, retail file order before 0x259d90 346. HEAD 10-way bisection: case 2
// agg/break (607), case 4 dot3f (611) and case 18/21 held refs (635) each flip HEAD to act=edi; case 20 `dx/dy/dz`
// (401, al=136, mk=95) and tail `456`/`465` order (397, al=150, mk=110) stay act=ebx below keep bar. Body unchanged.
// M3 lane 11 r221 (fast screens with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 MATCH; control
// 399 at 2416 B; body unchanged): case 7/8's flag as `bool local_9 = true; if (arg_1 == unknown018) local_9 =
// unknown264;` 490; case 7/8 ending in a fallthrough into `case 0` 399 (same code); case 20's last arm as `else local_3 =
// unknownb0 == NONE || unknownd1;` 514 (2432 B) and as `else if (unknownb0 != NONE && !unknownd1) local_3 = false;` 524
// (2440 B); the facing test as `(field_3 & 3) == 3` 576 (a re-measure).
// M3 lane GA r108 (49 compiled untried fast trials across 4 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): multi-use
// `point2f jump_vel = *(point2f *)&local_2->field_c` across the tail 0x465 compare and 0x470 copy is the first
// zero-flag-local, zero-volatile, zero-word-cast form that holds `actor=EBX, datum=EBP, state=EDI` WITH exact split
// case 6 and exact case 18: on the full retail-shaped base (case 2 `41c/420`+agg+`local_3=true;break`, case 4 `dot3f`,
// case 7/8->0 fallthrough, drop case 13, case 5 `!e70e0`, exact case 6/18 helpers, case 21 held ref, case 20 `dx/dy/dz`)
// it scores 126 with case 20 `goto` (`2408/2396 B, +0x5c, al=210, mk=15`, matching 106 straight prologue/tail insns incl.
// `0x6d4`/first-publish scratch cursor and 285 straight case 2..20 insns verbatim; case 2 dot swap 362; merged case 6 255;
// short-circuit case 7/8 418; without `goto` at exact `2396/2396 B` **139**, `+0x171, al=216, mk=23`, zero gotos in the
// function; NOT kept: relies on match-only 1-caller helpers, hand-inlined `length_sq3f`, arm/ternary swaps, and `jump_vel`
// spills to `[esp+0x10..0x14]` where retail reads `[edi+0xc/0x10]` twice). Clean zero-swap/zero-1-caller-helper ablations
// with `jump_vel`: all-clean keeping case 13 `433` (`2412 B, act=ebx`), dropping case 13 `414` (`2396 B, act=ebx`), +
// `case 20` `nogoto` overshoots to `act=ebp` (`452`; + `cs_slot_4c_init` `405` `act=ebx`; keeping case 18 plain `384` at
// `2396 B, act=ebx` only with hand-inlined `dx/dy/dz`, `404`/`407` with `length_sq3f`; dropping 1-caller helpers on `139`
// overshoots to `act=ebp` `446`). On HEAD `399`: `case 7/8 -> case 0` fallthrough keeps `act=ebx` with `case 4 dot3f`
// (`467` clean / `472` ternary, `2404/2400 B`, exact 39/39 `[edi]` accesses; + `cs_slot_4c_init` `492`; + drop 13/c5/c20
// `477` at `2396 B, mk=54`) or with `case 18/21` held refs (`424` clean / `474` ternary), while both together (`609`/`616`)
// or `case 2` agg (`618`) or exact `case 6` (`631`/`613`/`635`) flip `act=edi`, and `jump_vel` alone overshoots `act=ebp`
// (`524`/`530`). On the `346` base without `jump_vel`, `point2f const *` (`636`), 4-caller `cs_post_request` (`636`),
// nested request/flipped case 12 (`637`), case 1/4 cond-false (`636`), `unknown018` in cases 5/9/11 (`639`), 2-caller tail
// countdown helper (`636`), prologue reorder (`643`), `horiz`/`vert` with split case 6 (`396`), and zero-spill locals
// `t0`/`t8`/`f2`/`wait8`/`f78`/`f_top`/`f_jump`/`f_set`/`f14` (`367..615`, `2396 B`, `mk` down to `29`) all stay `act=edi`.
// Body unchanged.
// M3 lane GD r48 (48 compiled untried fast trials + 1 repro across 3 batches with 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged):
// combining multi-use tail `horiz`/`vert` (`hv`) with `byte f_set = local_2->field_3 | 8; local_2->field_3 = f_set;
// if (!(f_set & 0x10))` on the full retail-shaped base (exact case 6 + `long` case 18 + `dot3f(&displacement,
// &local_2->field_c)` + `case 7/8->0` fallthrough + `case 5 !e70e0` + `case 20` `goto` and `b0 == NONE || d1` +
// `dx/dy/dz`) hits **87** (`2400/2396 B, +0x5c, 622/623 insns, al=35, mk=13, act=ebx`, held as a patch): zero stack
// spill and zero request-case flag locals, matching 570/588 insns verbatim (105 straight prologue/tail insns and 362
// straight insns across cases 2..20 including case 4 and case 20 loop `nop`, leaving only 2 lines in case 2's 2D dot
// and the tail jump block's `hv`/`fset`/scratch rotation; not kept: relies on match-only helpers/swaps/goto). Ablations
// on that base: `hv` alone `620`, `hv+f2` `620` (`+ c2 dot swap` `620`, `+ 0x464 first` `620`, `+ length_sq3f` `390`,
// `nogoto` `616`), `hv+t0+t8` `375`, `hv+4z` `375`, `hv+ftop+fjump` `375`, `hv+6` (no `fset`) `375` all stay `act=edi`,
// proving the 3 `local_2` refs dropped inside the tail jump block (`hv`+`fset`) are the flip trigger; `hv+all7` `326`
// (`al=57, mk=30, act=ebx`; `nogoto` `344` at `2396 B`; `k,j,i` case 4 `329`), `hv+f6` `177` (`+0x5c, 623/623, al=48,
// mk=25, act=ebx`). Without `hv`: `all8` (`t0/t8/f2/f14/ftop/fjump/fset/f78`) `376`, `all7` (no `fset`) `346` (`618/618`),
// `wait8+all7` `409`, `tflags+fset` `484` stay `act=edi`, while `tflags+all6` `541` (`623/623`), `tflags+wait8+all6`
// `558`, `all8+f6` `395`, `all8+f18` `420` and `all8+f6+f18` `287` (`al=52, mk=26`) flip `act=ebx`. On the `else if
// (b0 != NONE) local_3 = d1` + `dot3f(&local_2->field_c, &displacement)` base (repro `602` `act=edi`), `hv` paired with
// any of `f2`/`f14`/`t0`/`t8`/`ftop`/`fjump`/`f78`/`c5_arg2`/`length_sq3f` flips `act=ebx` at `414` (`2396 B, +0x51,
// al=87, mk=74`; `+ fset` or `all7+hv` `415`), while zero-spill groups without `hv` stay `act=edi` (`602..627`). On
// clean HEAD `399`: `hv` `432`, `+ c4 dot3f` `477`, `+ c18/c21` refs `466` (all `act=ebx`), `+ c2 agg` `605` (`act=edi`).
// Body unchanged at 399.
// M3 lane 3 r369 (fast screens with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH; control
// 399 at 2416 B; body unchanged): the three views declared as const pointers 399 (same code); case 12's selector
// switch as an if chain 608 (first difference +0x9, the actor and state registers exchanged); case 5's two calls as
// nested ifs 399 (same code); case 2's exit arms the other way round (`type != 19` first) 394 at 2416 B, a positional
// gain only: the aligned count rises from 162 to 179 and main's order is already retail's there (`cmp word [x+4],
// 0x13; jne` with the 0x78 store on the fall-through side), so not kept; case 20's last test as `local_3 = false;
// if (!unknownac) local_3 = !flag_d0;` 399 (same code); the tail's facing gate as two nested ifs 399 (same code).
// M3 lane GC r48 (27 compiled untried fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): tested
// whether sub-struct pointers/references to `local_2` fields lower state's allocator weight without spilling. On the
// retail-shaped base (merged-0x69 case 6 = 525 at 2380 B, `act=edi`): case 4 `s_258cf0_plane const *` and `orig`/`fac`
// pointers tie 525 (on HEAD: plane ptr + `dot3f` 611, `act=edi`); case 12 `byte &flags2`, tail `byte &flags3`, tail
// `point2f const *jump_vel` + `fset`, tail `byte &jf` + `jump_vel`, and tail `s_258cf0_jump *` (with or without `fset`)
// all fold back into `local_2` at 635 (`2376 B`, `act=edi`); plane ptr + `fset` / + `flags2` / + `p2f`+`fset` (with
// `dot_product2d_stepwise` or inline `j,i` dot) 529/525/529, tail `short &t0`/`t8`+`byte &f3` 533 (all `act=edi`). On
// the exact split-case-6 `2396/2396 B` base (388, `al=190, mk=51, act=edi`): `all8` (`t0/t8/f12/f14/ftop/fjump/fset/f78`)
// 399 (`2396 B`, identical with direct `arg_2` or `arg_2->flags3` in request cases); adding case 4 `facing`/`origin`
// value copies (`651`/`653`, +28 B, same with swapped or stepwise case 2 dot), tail `facing` value copy (`447`), or
// tail jump timer `short jt` (`459`, + case 4 `facing` `564`) all stay `act=edi`. Body unchanged.
// M3 lane GD r54 (30 compiled untried fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged):
// on the exact 2396 B retail-shaped base without case 20 `goto` (`if (ac || d0) local_3 = false;` or `if (!ac && !d0)
// { local_3 = true; break; } local_3 = false;`): `407` (`2396 B, 621/623, al=162, mk=54, act=edi`; with `hv+fset` `117`
// at `2396 B, +0x5c, al=48, mk=26, act=ebx`, jumping to the shared epilogue instead of tail-duplicating `0x259c0a`;
// on `hv+fset`, `vector2f local_6` ties `117`, `dot_product2d_stepwise` / inline 2D dot `344` at `617/623`). Wrapping
// `local_2` flags in `s_byte_flags` inline methods / ptr helpers / `s_258cf0` methods, tail-only `local_2`, `arg_2` in
// request cases, 2-caller `point_distance_squared3d`, outer `local_21`, `(s_cs_facing *)arg_2` in case 4/tail, and
// nested case 5 `else` all tie `407` (`act=edi`); `length_sq3f` `616` (`al=186, mk=63`), `short local_30 = 1` `616`
// (`2400 B`). On HEAD `399`: `s_byte_flags` flips `act=edi` (`631` at `2416 B`, splitting `or [mem], 0x20` into
// load/or/store while snapping case 20's `length_sq3f` to `(dz^2+dy^2)+dx^2`); zero-`goto` case 2+20 ties `399`
// (`al=157, mk=106`). Mirror actor-weight tests on the exact `goto` base: sub-object `actor` inline getters/setters
// hit `483` (`2396 B, 618/618, al=125, mk=28, act=edi`, snapping case 4 verbatim; with `length_sq3f` `496`, `mk=33`;
// with `break` `550`; without 1-caller helpers `618`); standalone `actor` getters `actor_pos` `346` (`mk=33`),
// `actor_pos` + a named unit-index local `338` (`2396 B, 618/618, al=128, mk=32, act=edi`), larger `static inline` actor
// helpers outline at `759..800` (`2212..2252 B`). Body unchanged at 399.
// M3 lane GB r116 (33 compiled untried fast trials across 3 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx, al=329, mk=128;
// body unchanged): on the zero-flag-local retail-shaped base (case 2 `41c/420` before aggregate copy + `local_3 = true;
// break;`, case 4 `dot3f(&displacement, &local_2->field_c)`, `case 7/8 -> case 0` fallthrough, case 13 dropped, case 5
// `!function_e70e0(arg_1) ? 0 : rate`, two-part slot-0x4c fill/finish helpers for case 6, held `ref_a`/`ref_b` + 5-arg
// slot-0x7e helper for case 18, held `ref` for case 21, direct `dx/dy/dz` + `if (ac || d0) local_3 = false;` for
// case 20; control `642` at `2368 B, +0x9, act=edi`), splitting scalar tail `actor` reads/stores to raise `actor` weight
// without touching `local_2` stays `act=edi` (`+0x468/+0x46c` `626`, `+0x470/+0x474` `642`, `0x290` `634`, `0x6d4` `642`
// `mk 119->110`, `0x468+0x290` `614` at `2396 B`, `0x468+0x290+0x6d4` `614`, `+ 0x458` 3-scalar `624`, `0x458` alone
// `636`, all four pairs + `0x465 ? 1 : 0` `613`); with the 3-bit (`0x01`/`0x08`/`0x20` + `0x48`) slot-0x4c helper
// (`642`, `mk=114`), adding single-load tail byte flag locals (`top_flags`, `jump_flags`, `set_flags = field_3 | 8`) +
// `0x465 ? 1 : 0` without `horiz`/`vert` (`649` at `2360 B, mk=110`) and combining all three tail flag locals with the
// three scalar `actor` pairs (`0x468`+`0x290`+`0x6d4`, `614` at `2396 B`) still stay `act=edi`. On HEAD `399` (`act=ebx`
// throughout): `0x465 ? 1 : 0` (`399`, `2420 B, mk=124`), clean case 20 clear (`399`, same), case 18 selector-first
// (`399`), case 2 `41c/420` before `vector3f_assign` (`401`), and all four non-regressing cleanups (`0x465 ? 1 : 0` +
// clean case 20 + case 18 selector-first + `0x456` before `0x458`) `397` (`2420 B, mk=125`, -2 under keep bar);
// `horiz`/`vert` + `set_flags` `445` (`2424 B`); case 5 `!e70e0` `489`, case 20 direct `return 1` / `goto` `484`/`468`,
// case 7/8 fallthrough + case 5 + `0x465` (+ case 20 / `0x456` / case 18 selector / `dx/dy/dz`) `466..468` (`2404 B`);
// dropping case 13 (`471`, `2400 B`) or `case 13: break;` (`471`) with case 7/8, case 5, `0x465`, scalar `0x468`, clean
// case 20 and case 18 selector `471..486` (`2384..2404 B`). Body unchanged at 399.
// M3 lane GD r58 (20 valid compiled untried fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged):
// on HEAD `399`: swapped `dot_product2d` args (`&local_0->unknown290` first), `byte` bitfield view on `field_2`/`field_3`,
// and eliminating `local_5` in case 2 all tie `399` (same code); case 20 direct `dx/dy/dz` (`(dz*dz+dy*dy)+dx*dx`) `401`
// (`2416 B, act=ebx`); `__forceinline` jump-publish helper taking `field_c.i/j` by value `430` (`2424 B, act=ebx`, plain
// `inline` outlines `650` at `2360 B`); scalar case 2 `local_6.x/y` `503` (`2432 B`); `word` flags view at `+2` `531`
// (`2448 B, act=ebx`, emits `mov cx, [edi+2]; test ch`); existing `byte_flags_set` `631` (`2416 B, act=edi`). On the
// zero-`goto`, zero-`hv`, zero-`fset` clean retail-shaped base: `word` flags view at `+2` (`440`, `2404 B, +0x51`) and
// `__forceinline` jump-publish helper (`411`, `2376 B, +0x51`, same `411` with `byte` bitfields) both flip `act=ebx`
// without `fset` or request-case flag locals (plain `inline` outlines `681..711` at `2300..2328 B`); `byte` bitfields
// alone and `byte_flags_set` stay `act=edi` (`651`/`651` at `2360 B`). On the held `87` lead with `hv` replaced by the
// `__forceinline` jump-publish helper: without `fset` `375` (`act=edi`), with `fset` `326` (`2400 B, act=ebx`; scalar
// `dir->x/y` `335` at `2416 B`). Body unchanged at 399.
// M3 lane 7 r290 (fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). The command type named once (`short type = local_1->type;`) for the switch and
// both `== 19` tests 544 (2432 B, +0x38: the kept type becomes a register value), as `long` 558 (2432 B); for the switch
// only 399 (same code); case 1's state offset and the 0x25a130 argument spelled through `local_2` 399, case 1's only
// 399 (both the same code). Body unchanged.
// M3 lane 13 r218 (fast with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51, aligned 117 with registers masked): case 11's per-unit state block named as a
// pointer (`local_10 + *(short *)(local_10 + 0x342)`, the form other unit readers use) 399, case 20's else arm with
// the length on the left (`length_sq3f(&local_19) < b8`) and its vector declared after the point lookup 399, the
// tail's 0x6d4 direction copied as a vector2f 399, case 20's loop locals declared together ahead of the lookup 399
// (all four the same code); case 12's selector-2 arm with the clear test first (`if (!(field_2 & 8))`) 410. Body
// unchanged.
// M3 lane 16 r256 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Tail forms, all 399 (the same code): the 0x6d4 pair's local declared and then
// assigned; that local declared at the top of the guarded block ahead of the index test; the second publish's 0x454
// clear ahead of its 0x458 copy and 0x456 flag; the guarded index named once for its test and the call; the flag and
// query test split into two nested ifs. Body unchanged.
// M3 lane 8 r301 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B). Case 6's two ORs into the flags byte as one `|= 0x69` 399 (same code: they are merged
// already); case 7/8's one-use bool folded into its test 463 (2400 B); the state view declared ahead of the actor and
// command lookups 399 (same code); the result short declared after the flag 399 (same code); the first publish
// block's 0x456 flag stored after the 0x458 copy and the 0x454 short 400. Body unchanged.
// M3 lane 2 r217 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Reading of the tail's first rows: the 0x6d4 pair and the first publish's
// twelve-byte copy use the scratch registers one step behind retail's rotation (pair EAX/ECX for ECX/EDX, copy
// EDX/ECX/EAX for EAX/EDX/ECX), although every row ahead of them in the tail is retail's. Forms: case 20's two arms
// the other way round (`!unknownac` first) 497 (2424 B); case 20's last arm as `local_3 = unknownd1 != false` 466
// (2420 B); the result flag as a `long` 563 (2444 B, first +0x4a); case 20 written ahead of case 14 470 (2400 B);
// case 10 written last 504 (2432 B); the 0x6d4 pair copied member by member 463 (2420 B: the pair goes through XMM0,
// and with its two integer temporaries gone the first publish's copy takes retail's EAX/EDX/ECX). The case 20 and
// case order forms leave the pair on EAX/ECX, so the rotation is not set by the switch's last arm. Body unchanged.
// M3 lane 8 r303 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Allocator order on main: the datum 227 (EBP), the actor 184 (EBX), the state 91
// (EDI). Forms: the second publish's 0x456 flag stored ahead of its 0x458 copy (the first publish's order) 397 (2416 B;
// a statement order, under the bar); case 14's request stored ahead of the state flag store (retail loads the request
// global first there) 627 (2408 B, +0x9); case 2's turn facing as an aggregate copy with the second publish flag-first
// 607 (2400 B), with case 14's request first 584 (2400 B), with both 584. Body unchanged.
// M3 lane 1 r234 (fast screens with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each
// run; control 399 at 2416/2396 B, +0x51). Retail's case 4 reads the facing from the state three times with no copy
// (k, j, i sum) and case 6 stores the flags byte twice (`or 0x29`, store, `or 0x48`, store). Forms: case 4 through
// dot3f on the state's facing (no copy) 611 (2400 B, first +0x9: the actor and state registers trade); case 4 through
// dot3f on the copy 468 (2432 B); case 12's selector switch as an if / else-if chain 608 (first +0x9); case 5's rate as
// an if/else (not inverted) 635 (first +0x9); the result zeroed at its declaration with the tail's store dropped 707
// (2468 B, first +0x2). Body unchanged.
// M3 lane 5 r318 (fast screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Retail copies case 2's turn facing into 0x424 with three integer moves through
// one address (an aggregate copy, not the float moves of the three-value assign). Allocator reading: on main the state
// pointer is split into two webs in a later colouring pass (91 and a two-reference piece), which leaves it under the
// actor (184, EBX); with the aggregate copy it stays one web (178) and outranks the actor (167), so the actor takes
// EDI. Forms: the aggregate copy 607 (2400 B, first +0x9; 88 rows with registers masked against main's 72), the same
// through the existing turn-facing pointer 607 (same code), with case 4's facing read from the state at each use 623
// (2384 B), with the pointer formed ahead of the 2-D copy and used for both 607, with the state view declared first
// 607. Body unchanged.
// M3 lane 1 r238 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Readings: retail's jump table sends case 13 to the default's block (the shared
// `mov eax, 1` exit), so retail has no separate `return 1` there (ours is `mov ax, 1`); retail's case 7/8 flag is
// `cmp; jne; mov al, [actor + 0x264]; jmp; mov al, 1` (the bool member taken as it is, not normalized as `||` does);
// retail lays the post-switch flag test (`mov al, [esp + 0x3c]; test al, al`) and the `mov eax, 1` exit right after
// case 7/8's tail, where ours has them after case 20, and case 20's last arm jumps into that test with the flag in AL
// and no store. Forms: the flag as `a != b ? true : member` 477 (2404 B); case 13 as `break` 471 (2400 B), as
// `{ local_30 = 1; goto local_31; }` 471 (2400 B), dropped from the switch 471 (2400 B); `? true :` with case 13 as
// `break` 469 (2396 B), with the goto form 469 (2396 B); the flag as an if/else 469 (2396 B; the same code);
// `a == b ? member : true` (retail's case 7/8 rows exactly) with case 13 as `break` 473 (2400 B), dropped 473; on that,
// case 7/8 falling into case 0 473, the post-switch if/else arms swapped 621 (2364 B); case 0 written after case 20
// 432 (2404 B: the flag test and exit then sit after case 7/8 as retail; left are case 2's turn facing copy, case 4's
// facing copy and the tail's scratch rotation), case 7/8 and case 0 both after case 20 485 (2420 B). On the 432 form:
// case 2's turn facing as an aggregate copy 620 (2404 B, first +0x9), case 4 through dot3f on the state's facing 612
// (2396 B, +0x9), both 601 (2376 B, +0x9; the allocator then ranks the datum 227 EBP, the state 192 EBX and the
// actor 169 EDI, where retail has the actor in EBX and the state in EDI). Lead only (a case moved by score, a
// ternary's arms by score): the 432 form. Body unchanged.
// M3 lane 3 r380 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Allocator ledger: on main the actor ranks 184 (EBX) over the state's split piece
// 91 (EDI); with case 2's turn facing as retail's aggregate copy the state stays one web, 178 (EBX), over the actor 167
// (EDI), with the state's weight in the request cases' blocks (four blocks of 32 to 80) and the actor's in the entry
// and tail blocks (96 and 60): retail needs the actor at least 12 above. Forms: the aggregate copy 607 (2400 B, +0x9);
// that with case 1's target address taken from the cast state view instead of the argument 607 (same code); the
// argument form alone 399 (same code); case 7/8 ending on `if (!(flags & 4)) break;` and falling into case 0's test
// 399 (same code: the build already merges the two tests), with the aggregate copy 607. Body unchanged.
// M3 lane 8 r309 (fast; control 399 at 2416/2396 B, +0x51). Aimed at the tail's first scratch rotation (the facing
// pair copied into the 2-D local through EAX/ECX with the store ahead of the `lea`, where retail loads ECX/EDX and forms
// the address first): the 2-D local from the two members in an initialiser list 463 (2420 B, float moves); declared and
// then assigned 399 (same code); the command index read into a named local for its test and the call 399 (same code);
// copied through a pointer to const 399 (same code); the 2-D local as the planar vector type 399 (same code); the
// pending flag cleared ahead of the facing call 585 (2408 B); the pending test and the busy call as nested ifs 399
// (same code). Body unchanged.
// M3 lane 16 r266 (reduced-image screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Combinations on lane 1 r238's case-0-after-case-20 form (on today's body that move
// alone no longer gives its 432): with the second publish's 0x456 flag stored ahead of its 0x458 copy 510 (2436 B);
// with the 0x465 flag as `? 1 : 0` 511 (2436 B); with case 7/8's flag as `a == b ? member : true` 496 (2420 B); with
// the publish flag first and the 0x465 conditional 509 (2436 B); all four together 498 (2424 B). Reading: the tail's
// first two-member copy (0x6d4) is the first integer scratch pair the allocator hands out (EAX, ECX from a reset
// cursor), where retail's starts one step later (ECX, EDX). Body unchanged.
// M3 lane 3 r382 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). The tail's rotation localised with a throwaway byte copy (datum +0xd1 to actor
// +0x6dc): placed after the 0x1f50e0 call, ahead of the index test, 579 (2432 B), or at the head of the pair's block 601
// (2424 B), it turns every tail row from the 0x6d4 pair on into retail's (the pair in ECX/EDX with the `lea eax` ahead of
// its stores, the first publish copy in EAX/EDX/ECX, CX for 0x454); placed at the entry ahead of the switch 641 with the
// tail unchanged. So retail takes one more scratch step between the 0x1f50e0 call and the pair, where ours loads the
// index straight into ESI. Forms (none takes the step): the pair copied through a pointer to the local 399; with memcpy
// 399; memcpy inside normalize2d's argument (address formed first) 399 (all the same code); the result as `long`
// returned as `(short)` 399 (same code), with case 13 as `{ local_30 = 1; goto local_31; }` 471 (2400 B). Body
// unchanged.
// M3 lane GD r61 (16 compiled untried fast trials across 2 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0
// and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx, al=134, mk=65; body unchanged):
// on HEAD: interleaving case 6's `0x29` and `0x48` ORs across the two `1000.f` stores (plain byte ORs or a byte bitfield
// view) still folds both into `0x69` (`399`, same code each); `cmd = &local_1->command` + `&local_0->position` `399` (same
// code); replacing raw `local_0` byte offsets with typed `s_actor_view` fields `399` (`2420 B, act=ebx, al=131, mk=64`);
// copying `local_0->unknown458` as a typed `vector3f` in the tail `619` (`2416 B, +0x9, act=edi`); keeping `vector3f_assign`
// and case 4's facing copy while applying retail case 7/8->0, case 5, no case 13, held case 18/21 refs, direct case 20
// `dx/dy/dz`, `0x465 ? 1 : 0`, and `0x456` before `0x458` `475` (`2396/2396 B, +0x51, act=ebx, 611/623`). With case 2's
// turn facing as an aggregate copy (dropping `actor` below `state` -> `act=edi`, `+0x9`): + case 20 `dx/dy/dz` `607`
// (`2400 B`); + inline case 2 2D dot `607` (both `607`; + tail scalar copies `633`); + `arg_2->flags3` in cases 6/18/21/14
// `607`; + case 7/8->0, case 5, no case 13, typed actor fields `644` (`2368 B`); full clean retail base (case 2 aggregate,
// case 4 `dot3f`, case 7/8->0, case 5, no case 13, held case 18/21 refs, case 20 `dx/dy/dz`) `652` (`2356 B, mk=69`), +
// inline 2D dot + `0x465`/`0x456` `655` (`mk=66`), + `arg_2->flags3`/`unknown8` everywhere `652`, without case 4 `dot3f`
// `640` (`2372 B`). Body unchanged at 399.
// M3 lane 1 r242 (H2M_FAST with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Allocator trace on main: the tail's 0x6d4 pair is the first pair of scratch
// temporaries after the cursor reset (EAX, ECX) and normalize2d's argument then reuses EAX without moving the cursor,
// where retail forms that address (`lea eax`) ahead of the pair, which then takes ECX and EDX. Forms aimed at an address
// temporary ahead of the pair: the pair as one 64-bit copy 399; the copy as the argument itself
// (`normalize2d(&(local_20 = pair))`) 399; a file inline copy that returns its destination, passed to normalize2d 399
// (all three the same code); the pair as a two-long array with an initialiser 401 (2416 B: only case 2's dot operands
// swap); the 2-D local declared at function scope 399 (same code). Body unchanged.
// M3 lane GD r65 (14 compiled untried fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90
// all MATCH, 0 caveats; control 399 at 2416/2396 B, +0x51, 622/623 insns, aligned 157, masked 99, actor in EBX; body
// unchanged): tail 0x6d4 pair forms: `vector3f` copy 619 (flips actor to EDI via `lea`), with `k = 0.0f` 643 (2432 B);
// component-wise `x`/`y` assignment 463 (2420 B, SSE moves); a file-local destination-first inline copy 399 (same code);
// `normalize2d` in a comma expression inside the 0x1f57f0 argument 399 (same code). Switch-case forms on main:
// `local_0->unknown018 == arg_1` in cases 9 and 11 398 (-1 under bar, aligned 155, masked 97, actor in EBX); case 6
// through a typed record and a file-local inline fill setting 0x29 plus a separate 0x48 OR through `g_5023fc` 445
// (2420 B, aligned 156, masked 98, actor in EBX, matching retail's split ORs); case 20 iterator `index` before
// `datum_index` 399 (same code); case 18 two-use target locals 635 (flips actor to EDI, + case 20/9/11 635); direct
// returns dropping `local_30`, `goto local_31` and case 13 480 (2400 B, actor in EBX). Case 2 aggregate copy with case
// 5 as an `if/else` 591 (2400 B, still flips actor to EDI); full retail bundle (case 2 aggregate, case 5 `if/else`,
// split case 6, case 7/8 conditional, no case 13, case 9/11 actor-first, case 18 locals, case 20 iterator order) 616
// (exact 2396/2396 B, actor in EDI; keeping `vector3f_assign` in case 2 620 at 2400 B, still EDI from case 18/5). Body
// unchanged at 399.
// M3 lane GD r67 (36 compiled untried fast trials across 4 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, 622/623 insns, aligned 162,
// masked 106, actor in EBX; body unchanged): on main (all actor in EBX): reversed case 2 planar dot sum (`0.984f >
// (j*y + x*i)`) 403; case 20 iterator `data` set ahead of `local_12` 399 (aligned 161); case 20 `dy, dx, dz` order 401;
// case 2 `return 1` dropping case 13 471 (2400 B, masked 104); case 5 closing `field_0 == 0` read through `arg_2` 399;
// case 1 target offset through `local_2` 399; cases 6/18 through typed slot records 399; clean combo of case 20
// iterator-first + case 5 `arg_2` + cases 9/11 actor-first + `0x465 ? 1 : 0` 400 (2420 B, masked 104). On the retail-
// shaped lead (case 2 aggregate copy, case 4 `dot3f` with `vector3d_from_points3d`, case 7/8->0 fallthrough, case 5
// `!e70e0`, case 13 dropped, cases 18/21 target locals, case 20 direct `dx/dy/dz` + `goto local_31`, and file-local
// inline slot-0x4c/0x7e helpers): with plain `inline` helpers reading `g_5023fc` directly (MSVC outlines both slot
// fills, 2348..2356 B, actor in EBX): base 332 (+0x5c, masked 54), + `0x465 ? 1 : 0` / cases 9,11 actor-first /
// iterator-first 326, + second publish `0x456` before `0x458` 325, + case 5 `arg_2` without the jump-flag local 322
// (aligned 88, masked 50), reversed/inline case 2 dots 462/464, without jump-velocity locals with jump-flag local 459
// (actor in EBX; dropping jump-flag local + case 7/8 `arg_2` flips actor to EDI at 559). With file-local `inline`
// pointer-parameter helpers (inlined, merged 0x69 in case 6, `real` value in case 18, `dy/dx/dz` in case 20): with
// jump-velocity locals + case 5 `arg_2` and no jump-flag local 402 (2400 B, +0x51, aligned 86, masked 41, actor in EBX:
// matches all 106 prologue + tail 0x6d4 + first-publish instructions verbatim including the ECX/EDX scratch cursor;
// with reversed case 2 dot 408 at 2396 B, + `0x465`/cases 9,11 413; without jump-velocity locals or scoped tail state
// 611..637, actor in EDI). With file-local force-inline slot-0x4c/0x7e helpers (`g_5023fc` split 0x29/0x48 in case 6,
// `long` value in case 18, `dx/dy/dz` in case 20): without jump-velocity or jump-flag locals + second publish `0x456`
// first + case 5 `arg_2` reaches 346 at exact 2396/2396 B (618/623 insns, aligned 144, masked 33, actor in EDI; same
// 346 with `arg_2` in the jump-flag or request cases; with jump-flag local 376, with `local_6`-first dot 616): every
// block in the function (including case 6, case 18, case 20 and the entire jump tail) is structurally retail's except
// case 2's two-insn `mulss` operand swap and the actor-EDI/state-EBX swap. Adding both jump-velocity and jump-flag
// locals on the same force-inline base (match-only; held as a patch) flips actor back to EBX at 87 (2400/2396 B,
// +0x5c, 622/623 insns, aligned 37, masked 13, identical with `local_2` or `arg_2` in case 5; dropping the jump-flag
// local, `local_9`, or `g_5023fc` split all flip back to EDI at 613..627): lines 0..105 and 418 of 420 instructions
// across cases 2..20 match retail byte-for-byte, leaving only the second publish's scratch rotation, case 2's `mulss`
// swap and the jump-velocity/jump-flag placeholders themselves (11 of the 13 masked diffs). Body unchanged at 399.
// M3 lane GD r69 (38 compiled untried fast trials across 3 batches with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX; body
// unchanged): standalone on main: scalar `0x470`/`0x474` writes 399 (2416 B, same code), + typed `s_actor_view` fields
// 399 (2420 B); case 2 inline `j*y + x*i` dot 403 (both alone and with typed actor fields). On the retail-shaped
// force-inline slot-0x4c/0x7e base (`case 7/8 -> case 0` fallthrough): typed actor fields + scalar `0x470`/`0x474` 604
// (2396 B, actor in EDI; + scalar `0x468`/`0x46c` 606; + case 2 inline dot 618; + tail flags local 604); a file-local
// force-inline jump helper taking `point2f` direction + `vector3f const *` velocity stays EDI at 604, while taking
// `point2f` direction + scalar `real` velocities by value flips actor to EBX without `fset` at 421 (2408 B, +0x51,
// masked 76, matching `hv+fset` 416 at +0x51; with inline case 2 dot `hv+fset` 395 at 2396 B, `458`-first second
// publish 397; `fset` + scalar `0x468..0x474` without `hv` stays EDI at 612). On the `case 0` after `case 20` +
// `dot3f(&displacement, &local_2->field_c)` + force-inline slot helpers base (held as a patch, match-only): `hv+fset`
// reaches 221 (2400 B, +0x5c, actor in EBX, masked 32; with `0x1b9640`-order slot-0x4c fill and `real` slot-0x7e value
// 220; without case 20 `goto` 230 at 2396 B; with case 2 inline dot 344..346; with case 5 `if/else` 319..440); the
// by-value jump helper reaches 345 with `fset` (2404 B, +0x51, EBX, masked 47) and 474 without `fset` (EDI; 570 with
// case 5 `if/else`); the pointer-velocity jump helper stays EDI at 469 (566 with case 5 `if/else`, identical to clean
// scalar jump 566). Body unchanged at 399.
// M3 lane GA r132 (66 untried compiled fast trials + 2 repros across 5 batches with 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX;
// body unchanged): on main: 3-use tail-flags local, 2-use `point2f const *` velocity pointer, swapped `dot_product2d`,
// and `dot_product2d_stepwise` all tie 399 (same code); tail-flags local + velocity pointer 401; 2-use `point2f`
// velocity copy 524 (actor in EBP). On `case 7/8 -> case 0` fallthrough + file-local force-inline slot-0x4c/0x7e
// helpers (612 EDI, 416 EBX with jump-velocity + jump-flag locals): a 2-use `point2f` velocity copy flips actor to EBX
// without jump-velocity or jump-flag locals at 408 (2400 B, +0x51, masked 56; + 3-use tail-flags local 406, masked 54;
// + `0x458`-first publish 410), while pointer/flag/no-`local_2`/`arg_2`-case forms stay EDI (612); inline `j*y + x*i`
// case 2 dot on the EBX jump-velocity/flag form 408 (2396 B; swapped `dot_product2d` 418). Keeping `case 13: return 1`,
// `case 4` `dot3f(&displacement, &local_2->field_c)`, and ternary cases 7/8 and 5: clean 620 (EDI), jump-velocity +
// jump-flag locals 397 (623/623, EBX, aligned 67, masked 45), 2-use `point2f` velocity copy forms 415..421 (EBX;
// dropping force-inline slot helpers 415, masked 45; no case 20 `goto` / pure inline slots 409 at 2396/2396 B, masked
// 48). On `case 0` after `case 20` + ternary case 7/8 + `!e70e0` `if/else` case 5 (match-only; held as a patch): clean
// 580 (EDI), jump-velocity + jump-flag locals 361 (2400 B, +0x5c, EBX, masked 35; `0x458`-first 363; swapped case 2 dot
// 361; inline case 2 dot 412), 2-use `point2f` velocity copy forms stay EDI (575..604). With `!e70e0 ? 0 :
// g_510c54->field_2_3` case 5, split `0x29`/`0x48` case 6, and value-first case 18: on `case 7/8 -> case 0`: jump-
// velocity + jump-flag locals 393 (2396 B, EBX), clean 604 (EDI), 2-use `point2f` velocity copy 419..421 (EBX; 416 at
// 2396 B without case 20 `goto` or force-inline helpers, masked 47). On `case 0` after `case 20` (match-only; held as a
// patch): jump-velocity + jump-flag locals 223 (2400 B, +0x5c, EBX, 621/623, aligned 40, masked 21; `0x458`-first 225;
// no case 20 `goto` 233 at 2396 B), clean 469 (EDI), 2-use `point2f` velocity copy + force-inline helpers 495 (EDI; 360
// EBX with jump-flag local), and dropping force-inline slot helpers with the 2-use `point2f` velocity copy + tail-flags
// locals flips actor to EBX without jump-velocity or jump-flag locals at 361 (-38 vs 399, 2412 B, +0x51, aligned 51,
// masked 29; NOT kept: match-only `case 0` order and case 20 `goto`). Body unchanged at 399.
// M3 lane GA r134 (39 untried compiled fast trials + 6 ref repros across 3 batches with 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, 622/623 insns,
// aligned 157, masked 106, actor in EBX; body unchanged): on main, multi-use flags locals across case 7/8, tail and jump
// 401 (2416 B, aligned 143, masked 105, EBX). On `case 7/8 -> case 0` + `!e70e0` ternary case 5 + `else if (unknownb0 !=
// NONE) local_3 = unknownd1` + file-local force-inline slot-0x4c/0x7e helpers (repros 604 EDI, 393 EBX with jump-velocity
// + jump-flag locals): multi-use flags locals across case 7/8, tail, jump and cases 12/14 stay EDI at 604..614 (2384..2396
// B, same 614 with `local_2` in case 5; + scalar `0x468..0x474` on `local_0` 606 at 2400 B); without force-inline slot
// helpers or case 20 `goto` 630..635 (2368..2376 B, EDI); on the 393 EBX form, `0x458`-first second publish 395 and
// swapped `dot_product2d` 393. With `if (!e70e0)` `if/else` case 5 on that base (repros 602 EDI, 393 EBX): multi-use flags
// locals stay EDI (602..615; 626 without force-inline helpers/goto); a 2-use `point2f` velocity copy flips actor to EBX
// without jump-velocity/flag locals at 435 (2412 B, masked 84; same 435 with multi-use flags; 426 with jump-flag local),
// and dropping force-inline helpers + case 20 `goto` gives 428 (2384 B, EBX) and 409 with multi-use flags (2380 B, aligned
// 121, masked 91, EBX, same 409 with jump-flag local); inline case 2 dot on the 393 EBX form 427 (masked 85). Using
// retail's `else local_3 = (local_1->unknownb0 == NONE) || local_1->unknownd1;` in case 20 (putting `if (local_3)` after
// `case 0`, dropping the force-inline base to 488 at 2396/2396 B, masked 55, EDI, and the jump-velocity + jump-flag EBX
// form to 228 at 2400 B, +0x5c, aligned 50, masked 29): case 4 origin/direction pointers (488, 491 with jump-flag local),
// `s_cs_facing` pointer in the tail (488; + in case 4 609; + multi-use flags 488), `local_2` in case 1 + `function_25a130`
// (488), and `arg_2` in case 4 or tail jump (488) all stay EDI; adding the 2-use `point2f` velocity copy flips actor to
// EBX without jump-velocity/flag locals at 342 (2412 B, +0x51, aligned 72, masked 44; NOT kept: match-only force-inline
// helpers, case 20 `goto`, hand-inlined `dx/dy/dz` and velocity copy; held as a patch; without force-inline helpers/goto
// overshoots to EBP at 448, 2396 B); putting case 2's `0x41c`/`0x420` ahead of the aggregate copy + swapped `dot_product2d`
// on the 228 EBX form reaches 225 (2400 B, +0x5c, aligned 48, masked 27, match-only, held as a patch). Body unchanged at
// 399.
// M3 lane GD r75 (21 untried compiled fast trials + 7 single-form controls across 2 batches with 0x110ab0, 0x258a00,
// 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51,
// 622/623 insns, aligned 313, masked 99, actor in EBX; body unchanged): on main, combining case 20 `else local_3 =
// (unknownb0 == NONE) || unknownd1` with early `return 1` or `goto local_31` keeps actor in EBX at 505/527 (2424/2440 B,
// masked 85/118), with ternary case 7/8 and `!function_e70e0` case 5 gives 502 (2420 B, aligned 302, masked 82, EBX),
// and with case 4 `dot3f` + case 7/8->0 fallthrough keeps EBX at 457 (2416 B), while pairing case 4 `dot3f` + case 20
// `b0 == NONE || d1` with `return 1`, ternary case 7/8, case 2 aggregate copy, `!function_e70e0` case 5, or cases 9/11
// actor-first flips actor to EDI at 616..637 (2400..2416 B); case 7/8->0 fallthrough with ternary condition alone 491
// (2416 B, EBX). Direct `(k + j) + i` dot in case 4 flips actor to EDI at 611 (2400 B), while keeping the `facing` copy
// with `(k + j) + i` ties 399 (masked 97, EBX); tail `(s_258cf0 *)arg_2` cast ties 399 (same code); both-arm `(dz*dz +
// dy*dy) + dx*dx` in case 20 ties 399 (EBX; + copied `(k + j) + i` case 4 + cases 9/11 actor-first 398, -1 under keep
// bar, masked 96, EBX); eliminating `local_21` in the tail overshoots actor to EBP at 551 (550 with copied `(k + j) + i`
// case 4 and both-arm case 20); eliminating `local_5` in case 2 with `return 1` gives 472 (2400 B, EBX; + raw-bool case
// 7/8 + `!function_e70e0` case 5 + both-arm case 20 + cases 9/11 actor-first 471 at 2396/2396 B, EBX); raw-bool case 7/8
// + `!function_e70e0` case 5 alone 476 (2404 B, EBX). Body unchanged at 399.
// M3 lane GA r137 (26 untried compiled fast trials + 2 repros across 2 batches with 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX;
// body unchanged): on main: `local_21` as `else if (...) local_21 = true;` or `bool local_21 = false;` `else if` both
// tie 399 (same code); typed clean combo (`&local_0->position`, index-first iterator, `(s_cs_facing *)local_2`,
// `0x465 ? 1 : 0`, selector-first case 18) ties 399 (2420 B, aligned 164, EBX); `case 5` falling into `case 0` 400
// (EBX; + case 2 aggregate + case 4 `dot3f` 623, EDI); keeping `vector3f_assign` and `facing` copy while applying
// `case 7/8->0`, no case 13, `!function_e70e0` case 5, cases 9/11 actor-first, `b0 == NONE || d1` and `0x465 ? 1 : 0`
// 469 (2404 B, aligned 153, masked 100, EBX); 16-bit `word` bitfield at `+2` 531 (2448 B, EBX). Eliminating `local_21`
// in the tail (duplicating the second publish, zero jump-velocity/flag locals) cancels the case 2/4 `EDI` flip and
// holds `actor` in `EBX` with case 2 aggregate copy (513 at 2400 B, +0x51) or case 2 aggregate + case 4 `dot3f` (540
// at 2384 B, +0x51; case 4 `dot3f` alone overshoots to EBP at 568; + case 18/21 refs drops to EDI at 627), overshoots
// to EBP on the full clean retail-shaped cases (548 at 2396/2396 B, masked 85; keeping `local_21` 528 EDI; without
// `c78->0` 548; + `dx/dy/dz` 495; + case 20 `goto` 546; + both 493, masked 65), lands on `actor` in `EBX` with only
// the split case-6 helper added (520 at 2396/2396 B, +0x51, aligned 89, masked 69), and drops back to EDI with both
// case-6 and case-18 helpers (615 at 2396 B, with `dx/dy/dz` or `length_sq3f`). On the force-inline `346`/`87` bases:
// `local_21` `else if` / `= false` tie the `346` base (371); 16-bit `word` bitfield at `+2` flips it to `EBX` at 469
// (2428 B, +0x51, aligned 104, masked 72); mixed `x*i + j*y` case 2 dot on the `87` base scores 352 (2400 B, +0x51,
// EBX, leaving the `mulss` operand order swapped). Body unchanged at 399.
// M3 lane GD r78 (17 untried compiled fast trials + 1 repro across 2 batches with 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51, 622/623 insns,
// aligned 313, masked 99, actor in EBX; body unchanged): on main: case 1 `if (function_210b60(...) > 1.f) local_3 =
// false;`, case 2 `vector2f local_6`, case 20 `if (local_14 == NONE) continue;`, and tail `bool local_21 = true`
// `else if` all tie 399 (same code); case 2 direct `*(vector3f *)` copy from `+0x4d8` flips actor to EDI at 607
// (2400 B, +0x9); case 4 direct `(k + j) + i` dot 611 (2400 B, EDI); case 20 explicit `dx/dy/dz` on both arms
// (with `local_0->position`) 401 (EBX); case 2 eliminating `local_5` via `goto local_31` 401 (2416 B, EBX); tail
// `bool local_21 = true` with negated `!(local_2->field_3 & 8)` jump arm first 554 (2420 B, EBX, masked 179); clean
// HEAD combo (`case 1 if`, `vector2f`, `continue`, both-arm `dx/dy/dz`, `local_21 = true` `else if`) 400 (2420 B,
// EBX). On the exact-size `2396 B` retail-shaped case bundle (repro 611 at `2396/2396 B, +0x9, 620/623 insns,
// aligned 365, masked 71, actor in EDI`): case 20 `continue`, tail `local_21 = true` `else if`, direct `+0x4d8` copy
// + `continue` + `local_21 = true` (masked 69), adding case 1 `if` + no `local_5` `goto` (masked 67), early tail
// `goto` on `local_3` and `*(byte *)local_0 + 7`, and `arg_2` in case 21 all tie 611 (`2396/2396 B, EDI`); negated
// `!(field_3 & 8)` jump-first 546 (`2396 B, EDI, masked 168`); direct `return 1`/`return 0` exits dropping `local_30`/
// `local_31` 626 (`2384 B, EDI`). Still blocked on `state` outranking `actor` into EBX once case 2/4 are simplified.
// Body unchanged at 399.
// M3 lane 13 r233 (fast screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Allocator reading: on main the actor is ranked in the third pass (184, EBX) and
// the state in the fourth (91, EDI); with case 2's aggregate copy the state moves to the third pass (178, its request
// case blocks then counting ten candidates each) and the actor to the fourth (167), so the exchange is a pass-order
// change. Forms: case 2's turn vector as `= *turn_facing` 607 (2400 B, exchanged); that with the tail's 0x6d4 pair
// member by member 623; case 2's copy straight from the actor's +0x4d8 607 (2400 B); the tail's pair typed `vector2f`
// 399 (same code); case 2's type-19 test as `!= 19` with the arms swapped 394 (a positional artefact: main's block
// order there is retail's already; not kept). Body unchanged.
// M3 lane GC r80 (19 untried compiled fast trials + 1 inline-depth diagnostic + 2 repros with 0x110ab0, 0x258a00,
// 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 all MATCH throughout, 0 caveats; control 399 at 2416/2396 B, +0x51,
// actor in EBX, al=157, mk=106; body unchanged): on HEAD: ternary jump-direction copy from `g_468778` 630 (`2412 B,
// +0x9, actor in EDI`); `point2f const *` jump-direction ternary from `g_468778` 439 (`2412 B, +0x51, EBX`); `0.7f *`
// and `0.5f *` left-hand constants, `!unknown270` + De Morgan `!(function_1f86f0 || function_1f8660 || function_1f8720)`,
// case 20 `found` local across aim/look stores, a file-local inline target-pair setter in case 20, a typed jump-block
// pointer at `+0x464`, split case 12 `&= ~8; &= ~0x10;`, and a file-local force-inline case-2 turn helper all tie 399
// (same code). On the exact-size `2396/2396 B` retail-shaped base (repro 488 at `+0x9, EDI, al=177, mk=55`): ternary
// jump-direction copy 610 (`mk=67`), pointer ternary 491 (`mk=70`), typed `+0x464` jump pointer / force-inline case-2
// turn helper / `local_1->command.*` everywhere / inline case-20 target-pair setter / `#pragma inline_depth(1)` diag
// all tie 488 (same code, `EDI`), 2-site force-inline facing-publish helper 488 (`mk=60, EDI`), plain `inline` case-2
// turn helper outlines at 774 (`2236 B, EDI`). On the jump-velocity + jump-flag `EBX` base (repro 222 at `2400/2396 B,
// +0x5c, EBX, al=67, mk=29`): inline `j*y + x*i` case-2 dot 356 (`2404 B, +0x51, EBX`); dropping the jump-flag local
// with the `g_468778` ternary copy flips back to `EDI` at 490 (`2396 B`). Body unchanged at 399.
// M3 lane GD r85 (18 untried compiled fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90
// all MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX, 622/623 insns, al=313, mk=126;
// body unchanged): on HEAD (12), clean micro-bundle (`0x456` before `0x458` in second publish + `0x465 ? 1 : 0` +
// cases 9/11 `local_0->unknown018 == arg_1` + case 20 iterator `index` first) 396 (`2420 B, +0x51, EBX, al=305,
// mk=121`, -3 under keep bar, NOT kept); typed `s_actor_view` bool/pos/short subset (`unknown040`, `unknown007`,
// `position`, `unknown41c`/`420`/`44d`), case 12 explicit `local_3 = true`, nested `!(local_2->field_3 & 0x20)` in
// cases 6/18/21, case 20 named `target` local, case 20 both-arm `<` distance compares, and nested tail flag/timer
// `if`s all tie 399 (`2416 B, EBX`, same code); case 2 `memcpy` and `s_actor_cs_move_view::unknown4d8` aggregate copy
// 607 each (`2400 B, +0x9, EDI`); case 4 `dot3f` through `(s_258cf0 *)arg_2` 611 (`2400 B, EDI`); case 4 direct
// `(k+j)+i` without `displacement` 613 (`2396/2396 B, EDI`); case 5 `if/else` with closing `(s_258cf0 *)arg_2` 635
// (`2416 B, EDI`). On the clean retail-shaped cases base (6): case 2 `memcpy`, `(s_258cf0 *)arg_2` across cases
// 4/7/8/0/5, and nested `0x20` + micro-bundle (`mk=94`) 530 each (`2372 B, +0x9, EDI`); case 20 `actor_get(arg_0)`
// 627 (`2416 B, EDI`); separate tail `(s_258cf0 *)arg_2` pointer 643 (`2368 B, EDI`); case 4 direct `(k+j)+i` 644
// (`2368 B, EDI`). Body unchanged at 399.
// M3 lane GC r84 (31 valid untried compiled fast trials + 2 repros across 2 batches with 0x110ab0, 0x258a00,
// 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 all MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51,
// actor in EBX; body unchanged): on HEAD (12), tail `if (!((local_2->field_3 |= 8) & 0x10))` ties 399 (`2416 B, EBX`),
// + micro-bundle and `long` case 18 value store 396 (`2420 B, EBX`, -3 under keep bar); case 2 `0x41c`/`0x420`/`0x44d`
// before `vector3f_assign` 401 (`EBX`); case 7/8 ternary + case 5 `!e70e0`/`arg_2` + micro-bundle + `|= 8 & 0x10` 477
// (`2408 B, EBX`); case 2 direct scalar `+0x4d8` copy 481 (`EBX`); case 20 `return 1` + `else (b0 == NONE || d1)` 505
// (`EBX`), `if`-clear + `else` 514 (`EBX`); case 1 `goto local_31` 624 (`EBX`); case 4 `dot3f(&local_2->field_c,
// &displacement)` 611 (`2400 B, EDI`), case 12 `case 2 goto` 631 (`EDI`), micro-bundle + case 18/21 held refs 639
// (`EDI`), and tail jump retail store order (`0x46c`, `0x466`, `0x468`, scalar `0x470`/`0x474`, `|= 8 & 0x10`) 651
// (`EDI`). On the retail-shaped `2396 B` bases (19 untried + 2 repros): on the force-inline slot + `case 7/8 -> case 0`
// base (repros 604 `EDI`, 393 `EBX` with jump-velocity + jump-flag locals), replacing the jump-flag local with
// `if (!((local_2->field_3 |= 8) & 0x10))` keeps `actor` in `EBX` and reaches 391 (`2396/2396 B, +0x51`; held as a
// patch, match-only jump-velocity locals and one-caller slot helpers), while adding `case 5` `if/else` + `case 20`
// `else ||` flips it to `EDI` at 567 (same with `0x41c`/`0x420` first; 422 `EBX` with jump-flag local; 435 `EBX` with
// 2-use `point2f` velocity copy + `|= 8 & 0x10`; 579 `EDI` without jump-velocity locals); clean without slot helpers +
// `|= 8 & 0x10` + 2-use `point2f` velocity copy keeps `EBX` at 430 (`2384 B`); all other clean/force-inline variants
// without jump-velocity locals (`case 21 arg_2` only, `case 1`/`case 12 goto`, retail jump stores, second publish
// `vector3f_assign`, case 2 direct scalar `+0x4d8`, in-loop `actor->position` ptr, `local_2` scoped to tail only, tail
// flags local, `case 5` `if/else` + `case 20` `else ||`) stay `EDI` at 577..631. Body unchanged at 399.
// M3 lane GA r148 (15 untried compiled fast trials + 1 repro with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0
// and 0x259d90 all MATCH every run; control 399 at 2416/2396 B, +0x51, actor in EBX; body unchanged): on main:
// file-local force-inline tail-jump helper taking `point2f const *` + scalar velocities 430 (`2424 B, +0x51, EBX`),
// normalizing `unknown290` inside the helper 485 (`2448 B, +0x51, EBX`), dropping `case 13` alone 471 (`2400 B, EBX`),
// `case 7/8` ternary fallthrough into `case 0` alone 477 (`2404 B, EBX`), both together 469 (`2396/2396 B, +0x51,
// EBX`), case 20 `goto` exit alone 468 (`2432 B, EBX`), case 5 `!function_e70e0` `if/else` + `arg_2` alone 608
// (`2416 B, +0x9, EDI`), and file-local force-inline slot-0x4c/0x7e helpers on main 629 (`2420 B, +0x9, EDI`). On the
// exact-size `2396/2396 B` retail-shaped case bundle with force-inline slot helpers (repro 612 at `+0x9, EDI`):
// file-local force-inline jump helpers taking `point2f const *` or `point2f` by value + scalar velocities, two-use
// scalar horizontal/vertical velocity locals (with or without `if (!((local_2->field_3 |= 8) & 0x10))`), and the
// by-value jump helper + `|= 8 & 0x10` all stay `612` (`2396/2396 B, +0x9, EDI`), and the normalize-inside jump helper
// (with or without `|= 8 & 0x10`) gives `632` (`2416 B, +0x9, EDI`). Body unchanged at 399.
// M3 lane GA r150 (11 genuinely untried compiled fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0
// and 0x259d90 all MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX; body unchanged): on
// HEAD: typed `s_handler_actor_view::perception_index` and `command.type/reference/second_reference` tie `399` (`2416 B,
// EBX`, same code); existing `copy_vector` in case 2 `481` (`2416 B, +0x51, EBX`), in tail `unknown458` copies `594`
// (`2432 B, +0xa, EBP`), and at all three vector-copy sites `594` (`2432 B, +0xa, EBP`). On the exact-size retail-shaped
// base (case 2 aggregate after `0x41c`/`0x420`, case 4 `dot3f`, `case 7/8 -> case 0`, case 5 `!e70e0`, split case-6 and
// case-18 inline helpers, held case-21 ref, direct case-20 `dx/dy/dz`): `copy_vector` in case 2 only `615` (`2396/2396 B,
// EDI`), in tail `unknown290 -> unknown458` only `626` (`2384 B, EDI`), at all three sites `580` (`2416 B, EBP`), at
// both actor-to-actor sites `571` (`2408 B, EBP`; same `571` also reading `arg_2` in case 21 or in the tail), and reading
// `arg_2` in cases 4 and 5 `614` (`2384 B, EDI`). Body unchanged at 399.
// M3 lane GC r89 (16 genuinely untried compiled fast trials + 1 repro with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 all MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX; body
// unchanged): on HEAD (10): existing `s_dwords3` on both tail `unknown458` copies and storing `0x454` before
// `unknown458` tie 399 (`2416 B, +0x51, EBX`, same code); `s_dwords3` in case 2 (alone or at all three vector-copy
// sites) flips actor to EDI at 607 (`2400 B, +0x9`, same as `vector3f` copy); shared `vector3f const turn_dir` in case
// 2 661 (`2432 B, +0x9, EDI`); case 12 `case 2` direct `return 1` 469 (`2400 B, +0x51, EBX`); case 5 `field_0 = 0; if
// (function_e70e0)` 609 (`2416 B, +0x9, EDI`); case 5 `!local_1->unknown99` first 488 (`2416 B, +0x51, EBX`); case 20
// `local_1->unknownb0 = local_14` 421 (`2420 B, +0x51, EBX`); tail `0x6d4` member-by-member `x`/`y` 463 (`2420 B,
// +0x51, EBX`). On the clean retail-shaped case base (repro 636 at `2372 B, +0x9, EDI`, 6): `s_dwords3` in case 2 or
// all three sites ties 636 (`EDI`), shared `turn_dir` 624 (`2404 B, EDI`), case 12 `return 1` + case 5 zero-init 655
// (`2356 B, EDI`), case 5 `!unknown99` first + case 20 `local_14` 652 (`2356 B, EDI`), and tail `0x6d4` `x`/`y` +
// `0x454` first 631 (`2376 B, EDI`). Body unchanged at 399.
// M3 lane GB r155 (18 genuinely untried compiled fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0
// and 0x259d90 all MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX, 622/623 insns, al=191,
// mk=139; body unchanged): on HEAD (10): tail `bool local_21 = true;` `else if (field_8 == 0 && !unknown264 &&
// !function_110ab0(...))`, `0x465` `<` compare (`field_c.j < field_c.i * 0.7f`), case 2 `local_3 = true; break;`, case
// 2 `local_6` declared at block top, nested `if (unknown4d5) { if (unknown270 == 0) }`, case 20 typed player view with
// `&local_0->position`, and case 20 `for` iterator loop all tie `399` (`2416 B, EBX`, same code); member-wise
// `g_468778` fallback `650` (`2432 B, +0x9, EDI`); case 2 `unknown77` `else`-assigned `local_3` `528` (`2380 B, +0x3,
// EBX`); case 1 `if (d > 1.f) local_3 = false; else local_3 = true;` `598` (`2416 B, +0x51, EBX`). On the minimal
// case-2-aggregate + case-4-`dot3f` base (4): negated-`&&` `local_21` `623` (`2384 B, +0x9, EDI`), member-wise
// `g_468778` + `0x465` `<` `615` (`2400 B, EDI`), `for` iterator + case 2 `local_3 = true; break;` `623` (`2384 B,
// EDI`), and `local_0->unknown018` in cases 5/9/11 + negated-`&&` `local_21` `622` (`2384 B, EDI`). On the clean
// retail-shaped case base (4): negated-`&&` `local_21` `626` (`2372 B, EDI`), + case 20 `goto`/`||` `519` (`2384 B,
// EDI, mk=62`), and with `local_0->unknown018` in cases 5/9/11 `639`/`605` (`2360`/`2380 B, EDI`). Body unchanged at
// 399.
// M3 lane GD r94 (16 compiled untried fast trials checking 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and
// 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on HEAD (9): early
// `goto local_31` on `*((byte *)local_0 + 7)` ties 399 (`2416 B, EBX`); `0x465` 32-bit ternary `? 1 : 0` 399 (`2420 B,
// EBX`, matches `mov eax, 1; jmp; xor eax, eax` verbatim), + `unknown456` before `unknown458` + cases 9/11
// `local_0->unknown018 == arg_1` + case 20 `index` first 396 (`2420 B, EBX`, -3 under keep bar, NOT kept); early
// `return 0` on dead actor + direct returns 480 (`2400 B, EBX`); dropping `case 13` + case 20 direct `return 1` 484
// (`2412 B, EBX`); `case 7/8 -> case 0` fallthrough + drop `case 13` + case 18/21 two-use refs + `0x465 ? 1 : 0` holds
// `act=ebx` at 486 (`2404 B`); direct-return jump without `local_21` 549 (`2404 B, EBX`); case 18 two-use refs alone
// 635 (`2416 B, EDI`) and + case 21 ref + `0x465 ? 1 : 0` 639 (`2420 B, EDI`). On the clean retail-shaped case base
// (7): early returns on dead actor, `!(field_3 & 4)`, jump setup, and direct `arg_2->flags3`/`unknown8` tail timers
// all stay `act=edi` at 636 (`2376 B`); flipped `!(field_3 & 8)` + early return 613 (`2396/2396 B, EDI`); case 20
// `local_0->position` direct `dx/dy/dz` + early dead return 614 (`2384 B, EDI`); direct-return jump without `local_21`
// 643 (`2368 B, EDI`). Body unchanged at 399.
// M3 lane GA r157 (23 genuinely untried compiled fast trials across 2 batches checking 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body
// unchanged): on HEAD (11): `bool local_3 = true`, `case 2` nested `bool local_5 = true` (zero `goto` in case 2), and
// `local_3 = false` ahead of `g_502400` in cases 6/18/21/14 all tie `399` (`2416 B, act=ebx`); dropping `local_2` via
// typed `s_cs_state` (`arg_2` directly everywhere) `401` (`2416 B, EBX`); `case 20` retail `(dy,dx,dz)` loop +
// `(dz,dy,dx)` else `401` (`2416 B, EBX`); micro-bundle + `command` pointer `396` (`2420 B, EBX`, -3 under keep bar,
// NOT kept), + `arg_2` + `bool local_3` `398` (`2420 B, EBX`); `case 7/8` inline test dropping `local_9` `463` (`2400 B,
// EBX`); tail nested `flag & 8` `else if` (`local_21 = false`) `561` (`2416 B, EBX`); `case 12: case 2` `goto local_31`
// `631` (`2416 B, EDI`); zero-`goto` `short result = 1; if (!local_3) { ... result = 0; }` dropping `case 13` `677`
// (`2340 B, EDI`). On the clean retail-shaped base (12): adding `s_cs_order const *command = &local_1->command;` snaps
// length from `2372 B` (`609`, `arg_2` alone or + `case 20` `jix/kji`) to exact `2396/2396 B` at `577` (`619/623, EDI`,
// identical with `arg_2` directly or `case 2` nested `bool local_5`), and with force-inline slot-0x4c/0x7e helpers +
// `case 0` after `case 20` + `case 20` `jix/kji` reaches `563` (`2396/2396 B, 621/623, EDI`, identical across `arg_2`,
// `local_2` and nested `case 2`); keeping `case 2` `vector3f_assign` + `case 4` `facing` copy on the `command`-pointer
// base `609` (`2404 B, EDI`); zero-`goto` `result = 1` `655` (`2352 B, EDI`, + nested `case 2` + `arg_2` `661`); `arg_2`
// + no-`local_9` + nested flag-8 `640` (`2372 B, EDI`). Body unchanged at 399.
// The inactive case 20 byte selected against true or the incoming result in either arm 399,
// both scan outcomes selected or the blocker tested on completion 399, idle break first 497.
// Testing the published speeds before or after the direction copy, pair 428/422, members 428/432.
// With split requests and the updated flags byte those give 329/333 and 329/389. Building the
// speed pair from components or publishing a copied pair by member 403. With a flags local the
// turn dot agrees but case 4 changes. Whole pair, vector or byte copy 340, also 340 testing
// the old flags. Member stores 322 keep the speeds in float registers instead of reloading them.
// NOT kept: order, one-caller request helpers, direct distance terms and the case 20 exit.
// Held as patches. The original dispatch span and the +0x102 pair registers still differ.
// M3 lane GD r99 (12 untried compiled fast trials checking 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and
// 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, actor in EBX; body unchanged): on HEAD (9):
// case 20 `dot3f` self-dot and `s_25a380::field_b8` both tie `399` (`2416 B, EBX`, same code); keeping `facing` copy
// with `dot3f_kij` `467` (`2432 B, EBX`); case 1 direct `<= 1.f` `522` (`2416 B, EBX`, + flag-first second publish +
// `s_25a380` + `dot3f` self `523`); `dot3f_kij` (both argument orders) and `basis_dot_xzy` in case 4 `610` each
// (`2400 B, +0x9, EDI`); `byte_flags_set` on `field_2`/`field_3` updates `632` (`2416 B, +0x9, EDI`). On the clean
// retail-shaped base (3): `byte_flags_set` `608` (`2396/2396 B, +0x9, EDI`), `dot3f_kij` `636` (`2372 B, EDI`), and
// reversed `dot3f_kij` + `s_25a380` + `dot3f` self `641` (`2372 B, EDI`). Body unchanged at 399.
// M3 lane GB r164 (16 untried compiled fast trials checking 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and
// 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51; body unchanged): on HEAD (11): `local_3 =
// false` at the top of `if (local_1->unknown77)`, 2-use case 20 `local_0->position` reference, typed slot-0x4c/0x7e
// views, typed pointer globals `g_502400`/`g_5023fc` across 0x258a00 and 0x259430, tail reading `arg_2` directly, case
// 21 `arg_2->flags3`, and a 2-site file-local force-inline aim/look pair helper in case 20 all tie `399` (`2416 B,
// +0x51`); named `s_actor_view` fields (`unknown007`, `unknown040`, `unknown41c`/`420`/`44d`, `unknown464`/`465`/`466`)
// tie `399` at `2420 B` (`+0x51`: assigning `bool unknown465` emits retail's 32-bit `mov eax, 1 / xor eax, eax` without
// a ternary); function-scope shared `point3f` across cases 1/4/20 and a 2-site file-local force-inline `(z,y,x)`
// distance-squared helper in case 20 both `401` (`2416 B, +0x51`); existing `actor_perception_index(arg_0)` in case 1
// `612` (`2416 B, +0x3`, loses EBX). On the clean retail-shaped base (5): tail `arg_2` + case 21 `arg_2->flags3` and the
// 2-site aim/look pair helper `528` (`2376 B, +0x9`, exchanged); `actor_perception_index(arg_0)` `537` (`2376 B, +0x3`);
// shared `point3f` + `position` reference + early `local_3 = false`, and the `(z,y,x)` helper + `*g_502400` ahead of
// `arg_2->flags3` in case 21 both `640` (`2372 B, +0x9`, exchanged). Body unchanged at 399.
// M3 lane 16 r277 (reduced-image screens with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130 and 0x259ec0, all MATCH each run;
// control 399 at 2416/2396 B, +0x51). Reading again: the tail's first two copies (the 0x6d4 pair, the first publish)
// take the rotating registers one step behind retail, and the case bodies that follow the tail in the layout are where
// the step goes missing; case 6's two flag ORs still fold into one. Forms: the tail's look target named for its test and
// the 0x1f57f0 argument 399; the post-switch result cleared at the top of the tail instead of its end 587 (2460 B); case
// 20's closer-target compare with its operands the other way round 399; the tail's planar facing declared at the top of
// its block and assigned under the target test 399; the hold flag declared at the top of the tail 399. Body unchanged.
// M3 lane GA r166 (11 untried compiled fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90
// MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on HEAD: `&local_0->position`
// in both case 20 sites, caching `local_1->unknownb0` for both case 20 target writes, and naming `function_e70e0(arg_1)`
// in case 5 all tie 399 (`2416 B, act=ebx`, same code); a typed jump struct at `+0x464` with `position` and `unknownb0`
// 401 (`2420 B, EBX`); a typed override struct at `+0x454` 403 (`2416 B, EBX`); a typed target-record copy to `+0x52`/
// `+0x46` 404 (`2420 B, EBX`); `>= 1` with prefix `--` on both tail timers 415 (`2416 B, EBX`); a typed slot-0x4c struct
// plus `((byte *)g_5023fc)[0x22] |= 0x48` directly without a helper 443 (`2420 B, EBX, mk=109`); single `unknown77`
// test via early `break` in case 2 605 (`2396/2396 B, +0x9, EDI`); `unknown086 >= 2` / `> 6` in case 12 631 (`2416 B,
// +0x9, EDI`). On the clean retail-shaped base (case 2 aggregate, case 4 `dot3f`, case 7/8 ternary fallthrough into
// case 0, no case 13) with single `unknown77`, `position` and `unknownb0`: 666 (`2344 B, +0x9, EDI`). Body unchanged
// at 399.
// M3 lane GB r171 (12 untried compiled fast trials checking 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and
// 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on HEAD (10):
// passing `local_2` in case 1 and `function_25a130` ties 399 (`2416 B, act=ebx`, same code); `local_0->unknown018 ==
// arg_1` in cases 9 and 11 alone 398 (`2416 B, act=ebx`, -1 under bar) and across all four cases 5/9/11/6 399 (`2416 B,
// act=ebx`); typed `unknown464`/`465`/`466` + `0x456` before `0x458` + cases 9/11 actor-first + iterator `index` first
// + `local_2` in case 1/`25a130` 396 (`2420 B, act=ebx`, -3 under bar; + `local_3 = !unknown76` and case-2 `return 1`
// 547 at `2368 B, +0x3, act=ebx`); case 11 `== 14` clear 400 (`2416 B, act=ebx`); case 2 direct `return 1` 470 (`2400 B,
// act=ebx`); cases 9/10 conditional `local_3 = false` 487 (`2416 B, act=ebx`); case 2 direct `local_3 = !unknown76`
// without pre-clear 528 (`2380 B, +0x3, act=ebx`); case 12 conditional `local_3 = false` flips actor to EDI at 608
// (`2416 B, +0x9`). On the clean retail-shaped base (2): conditional clears + `!unknown76` + case-2 `return 1` 669
// (`2344 B, +0x8, act=edi`), and `local_2` + `!unknown76` + case-2 `return 1` + typed jump bools 677 (`2332 B, +0x3,
// act=edi`). Body unchanged at 399.
// M3 lane 15 r241 (reduced-image screens with 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x110ab0 MATCH; control 399
// at 2416/2396 B, +0x51): case 9 as one assignment (`local_3 = arg_1 != unknown018 || !recorded_animation_playing(...)`)
// 479 (2420 B); case 5's else arm as a nested `if` 399 (same code); case 10 as `if (unknown8c) local_3 = false;` 399
// (same code); case 11 as `if (... == 14) local_3 = false;` 400 (2416 B); case 20's found target named for its two
// stores and its test 399 (same code). Body unchanged.
// M3 lane 1 r265 (fast screen with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each run;
// control 399; case 2's turn facing as retail's aggregate copy rebuilt at 607: that copy's rows are retail's apart from
// the actor's register). Allocator ledger on that form: the state ranks 178 in its third pass (the request cases 6 and
// 18 give it 40 each, the tail block 80) over the actor's 167 in its fourth (187 in the first: the tail block drops
// from 108 to 60 as candidates there are settled); on main the turn facing's three-value assign gives the actor 54 in
// case 2's block (32 with the aggregate copy) and the state splits to 91. A forced-ranking search of 16 decisions on the
// aggregate form found nothing under 607. Forms: on main, the busy call's result named and tested through a `bool const
// &` 401, named alone 399 (same code; the 0x6d4 pair still starts at EAX); on the aggregate form, case 7/8's flag as
// `a == b ? member : true` 591, cases 9 and 11 tested actor field first 607, case 4 reading the state's facing at each
// use 623 (2384 B) (the actor stays in EDI in each). Body unchanged.
// M3 lane GA r175 (10 untried compiled fast trials with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and
// 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on HEAD (9): a
// typed move-substruct view in case 2 ties 399 (2416 B, act=ebx, same code); naming the actor's unit index in cases
// 17 and 25, and naming case 12's alertness and flags2 locals both 401 (2416 B, act=ebx); a 4-site behavior-request
// post helper 417 (2416 B, act=ebx) and paired with cases 9/11 actor-first and flag-first second publish 415 (2416 B,
// act=ebx); a case-2 moving reference 594 (2400 B, +0x9, act=edi); a 2-site tail-timer decrement helper 632 (2416 B,
// +0x9, act=edi), paired with the 4-site post helper 630 (same 630 with early `local_3 = false` in case 2). On the
// clean retail-shaped base (aggregate copy, `dot3f`, break-on-clear case 7/8, no case 13, inverted case 24 ternary)
// with both multi-site helpers 631 (2368 B, +0x9, act=edi). Body unchanged at 399.
// M3 lane GB r183 (12 untried compiled fast trials checking all 6 matched peers 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body
// unchanged): on HEAD (8): inverted `bool should_finish = true` in case 2 (keeping `goto local_31`), 8-bit byte
// bitfields on `field_3` (`b0..b5`), and 8-bit byte bitfields on both `field_2` and `field_3` all tie 399 (`2416 B,
// act=ebx`, identical code); typed unit/dialogue-state views with `local_0->unknown018 == arg_1` in case 11 398
// (`2416 B, act=ebx`, -1 under bar, NOT kept); shared `point3f` across cases 1 and 4 only 401 (`2416 B, act=ebx`);
// 16-bit word bitfield view at `+0x22` in case 6 449 (`2416 B, act=ebx`, still folds all four bit sets into one
// store); swapped `!local_1->unknownac` first in case 20 497 (`2424 B, act=ebx`); `if`/`else if` replacing case 12's
// inner `switch` flips actor to EDI even on HEAD at 608 (`2416 B, +0x9`). On the clean retail-shaped base (case 2
// aggregate copy, case 4 `dot3f`, `case 7/8 -> case 0` ternary fallthrough, no case 13, case 5 `!function_e70e0`,
// cases 9/11 actor-first, `0x465 ? 1 : 0`, `0x456` first in second publish; 4 trials): 8-bit byte bitfields on
// `field_3` alone or on both `field_2` and `field_3` stay `act=edi` at 627 (`2372 B, +0x9`, confirming only wider
// word/dword load widths changed register weights); adding case 6's 16-bit word bitfield and cases 18/21 two-use
// target locals 637 (`2360 B, act=edi`); case 12 `if`/`else if` + case 20 `!unknownac` first + case 2 inverted
// `should_finish` 546 (`2380 B, +0x9, act=edi`). Body unchanged at 399.
// M3 lane GB r188 (17 untried compiled fast trials checking all 6 matched peers 0x110ab0, 0x258a00, 0x258cf0,
// 0x25a130, 0x259ec0 and 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx, al=157,
// mk=102; body unchanged): on HEAD (9 trials): `case 12` `case 2` first, `arg_2->flags3` in the request cases
// (6/18/21/14), `arg_2->flags3`/`unknown8` everywhere, prefix `--` on `> 0` tail timers, and a typed `+0x41c` turn
// struct all tie 399 (`2416 B, +0x51, act=ebx`, same code); `case 20` aggregate iterator initialiser + De Morgan
// `!(unknownac || unknownd0)` 403 (`2420 B, act=ebx`); `case 4` manual displacement subtraction 447 (`2432 B, al=139,
// act=ebx`); `case 7/8` nested `if` dropping `local_9` 463 (`2400 B, act=ebx`); `long local_3` 563 (`2444 B,
// act=ebx`). On the clean retail-shaped base (case 2 aggregate copy, case 4 `dot3f`, `case 7/8 -> case 0` fallthrough,
// no `case 13`; 8 trials): `arg_2->flags3` in request cases, `arg_2->flags3`/`unknown8` everywhere, `case 20`
// aggregate iterator + De Morgan, and `case 12` `case 2` first all stay `act=edi` at 639 (`2368 B, +0x9`); `long
// local_3` 638 (`2364 B, act=edi`); `case 7/8/0` before `case 1` 646 (`2368 B, act=edi`); nested `case 7/8`
// fallthrough 649 (`2356 B, act=edi`); request cases before `case 5` 651 (`2356 B, act=edi`). Body unchanged at 399.
// M3 lane GB r193 (12 genuinely untried compiled fast trials checking all 6 matched peers 0x110ab0, 0x258a00,
// 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx;
// body unchanged): on HEAD (7 trials): existing shared `particle_direction_squared_2b` (`include/reciprocal_normalize.h`)
// in both `case 20` arms matches every instruction of both the loop (`y, x, z`) and `else` (`z, y, x`) squared-distance
// schedules verbatim while tying `399` (`2416 B, +0x51, act=ebx`, masked by the upstream 4-line shift); combined with
// named `s_actor_view` fields, `s_handler_actor_view::perception_index`, `cases 9/11` actor-first, `0x456` first in
// second publish and `index`-first iterator `396` (`2420 B, +0x51, act=ebx`, -3 under keep bar, NOT kept); `0x1ab300`-style
// 4-dword indexed stores to `unknown468` with named `s_actor_view` fields `401` (`2420 B, act=ebx`); adding 3-dword
// indexed stores to both `unknown458` publishes overshoots actor to `EBP` at `594` (`2432 B, +0xa`); `case 4`
// `dot3f(&displacement, &facing)` keeping `facing` `468` (`2432 B, act=ebx`); `case 2` 3-dword indexed copy to
// `unknown424.vector` `481` (`2416 B, +0x51, act=ebx`); `case 2` `else if (!unknown76) break;` avoiding pre-clear `496`
// (`2396/2396 B, +0x3, act=ebx`). On the clean retail-shaped base (`case 2` aggregate copy, `case 4` `dot3f`, `case
// 7/8 -> case 0` ternary fallthrough, no `case 13`, `case 5` `!function_e70e0`, `case 20` `particle_direction_squared_2b`
// and `else unknownb0 == NONE || unknownd1`; 5 trials): `case 2` 3-dword indexed copy `638` (`2372 B, +0x9, act=edi`),
// + `unknown468` 4-dword stores and named fields `640` (`2372 B, act=edi`), `unknown468` 4-dword stores alone `642`
// (`2368 B, act=edi`), `case 2` `break` on `!unknown76` + named fields `663` (`2348 B, +0x3, act=edi`), and all three
// actor dword-indexed copies (`unknown424`, `unknown458`, `unknown468`) overshoot actor to `EBP` at `571` (`2384 B,
// +0xa`, dropping retail's `lea ecx, [ebx+0x458]` aggregate copy). Body unchanged at 399.
// M3 lane GA r195 (12 untried compiled fast trials with all 6 matched peers 0x110ab0, 0x258a00, 0x258cf0, 0x25a130,
// 0x259ec0 and 0x259d90 MATCH every run, 0 caveats; control 399 at 2416/2396 B, +0x51, act=ebx; body unchanged): on
// clean HEAD (10 trials), swapped `dot_product2d` args in `case 2`, typed slot views for `g_5023fc` in `cases 6/18`,
// 2-use `anim` local in tail, `case 1` `if` clear, and the clean bundle (`particle_direction_squared_2b` + `0x465 ?
// 1 : 0` + `0x456` first + `anim` + `case 20` `target` + `case 18` selector-first, `2420 B`) all tie 399 (`act=ebx`);
// 2-use `case 20` `target` local (alone or with `particle_direction_squared_2b`), and sharing one `point3f` across
// all four `function_b9dd0` sites (alone or with shared `vector3f` + `particle_direction_squared_2b`) score 401
// (`2416 B, act=ebx`); `case 5` `if (!function_e70e0(arg_1))` / `else` alone flips `actor` to `EDI` at 608 (`2416 B,
// +0x9`). Clean retail-shaped base with `particle_direction_squared_2b`, shared `point3f` and `anim` local stays
// `act=edi` at 640 (`2372 B`); match-pursuit probe adding file-local `cases 6/18` fill helpers, `horiz`/`vert`+
// `f_set`, `case 20` `goto`, `particle_direction_squared_2b` and swapped `case 2` `dot_product2d` keeps `act=ebx` at
// 323 (`2400 B, +0x51`, NOT kept: one-caller helpers and match-only forms). Body unchanged at 399.
// M3 lane 16 r295 (fast screens, every matched peer MATCH each run; control 399 at 2416 B, +0x51): case 6's flag bits
// or'ed in three statements 399 (same code: they are folded again); case 0 as a test that clears the flag 464 (2432
// B); case 2's `unknown77` assigned from the call and then tested 530 (2416 B); the script record fetched ahead of the
// actor 608 (2416 B, +0x3); case 4 reading the facing in place with case 13 as a plain break 627 (2384 B, +0x9). Body
// unchanged.
// M3 lane 13 r261 (fast screens with 0x110ab0, 0x258a00, 0x258cf0, 0x25a130, 0x259ec0 and 0x259d90, all MATCH each
// run; control 399 at 2416/2396 B, aligned 157, register-masked 132). On this body the actor pointer holds EBX and
// the state parameter EDI, as in retail; every retail-shaped form below exchanges the two (first difference +0x9).
// Re-measured: case 2's turn facing as an aggregate copy 607 (2400 B); case 4 through the shared dot on the state's
// facing 611 (2400 B); both 623 (2384 B); case 0 written last in the switch with case 13 left to the default 491
// (2420 B, aligned 150, the flag test then follows case 0 as in retail); all four 603 at retail's 2396 B
// (exchanged). New forms: case 0 last, case 13 to the default, case 4 through the shared dot, and case 2's turn
// record written as the matched siblings write it (type, mode, the vector read in place, the flag) 603 (2396 B,
// exchanged); that with cases 9 and 11 comparing the actor's unit first 603; that with case 7/8's flag as `unit ==
// actor's unit ? flag : true` 601 (2376 B); that with case 18's two targets read once into nested two-use locals 601
// (2376 B, register-masked 107; with EBX and EDI swapped back the aligned count is 159); the first form with case
// 18's two locals only 549 (2396 B); case 0 last with case 2's turn record in the siblings' order and case 4 as
// written here 619 (2404 B); the 601 form with the four request cases' flag set and type store through one
// file-local inline 601 (2376 B), with case 5's timer written as an if/else 573 (2396 B), with case 20's else arm as
// `flag = target == NONE || done` 605 (2372 B); the request inline alone on this body 417 (2416 B, not exchanged).
// Register ledger: on this body the datum ranks 227 (EBP), the actor 184 (EBX) and the state parameter is coloured
// one step later at 91 (EDI); with the 601 form the datum ranks 215, the state parameter is coloured second at 198
// (EBX) and the actor after it at 165 (EDI). The state's rank is made mostly in the four request cases (their blocks
// give 40, 48, 32 and 18 of its 410 points; case 18's block rises from 40 to 48 with the two locals), in the tail's
// publish block (80) and in case 4 (36 with direct reads, 24 as written here); the actor's in its definition block
// (96), the tail's publish block (108) and case 2's store block (32 with the aggregate copy, 54 with this body's
// float copy). So the retail-shaped case 2 and case 4 together move about 34 points from the actor to the state, and
// none of the forms above gives them back. NOT kept (every form is above 399). Body unchanged at 399.
// @retail 0x259430
short __stdcall function_259430(long arg_0, long arg_1, s_cs_state *arg_2, long arg_3)
{
	short local_30;
	s_actor_view *local_0 = actor_get(arg_0);
	s_cs_datum *local_1 = cs_get(arg_3);
	s_258cf0 *local_2 = (s_258cf0 *)arg_2;
	byte local_3 = 1;
	switch (local_1->type)
	{
	case 1:
		if (*(long *)((byte *)local_0 + 0x1c) != NONE)
		{
			point3f local_4;
			function_b9dd0(arg_1, &local_4);
			local_3 = !(function_210b60((s_type_c3b527 *)((byte *)arg_2 + 8), &local_4) > 1.f);
			break;
		}
	case 2: case 3: case 15: case 16: case 17: case 19:
		if (!local_1->unknown77)
		{
			local_3 = false;
			if (*((byte *)local_0 + 0x40))
			{
				if (function_259ec0(arg_0, arg_3))
					local_1->unknown77 = true;
				else if (!local_1->unknown76)
					local_3 = true;
			}
		}
		if (local_1->unknown77)
		{
			if (function_1f86f0(arg_0) || (function_1f8720(arg_0) && !local_1->unknown76) || local_1->type == 19)
			{
				bool local_5 = false;
				if (local_0->unknown4d5 && local_0->unknown270 == 0)
				{
					point2f local_6 = *(point2f *)((byte *)local_0 + 0x4d8);
					if (normalize2d(&local_6) > 0.f &&
						dot_product2d((vector2f const *)&local_6, (vector2f const *)&local_0->unknown290) < 0.984f)
					{
						vector3f const *turn_facing = (vector3f const *)((byte *)local_0 + 0x4d8);
						vector3f_assign(&local_0->unknown424.vector, turn_facing->i, turn_facing->j, turn_facing->k);
						*(short *)((byte *)local_0 + 0x41c) = 3;
						*(short *)((byte *)local_0 + 0x420) = 4;
						*((byte *)local_0 + 0x44d) = 1;
						local_5 = true;
					}
				}
				if (!local_5)
				{
					if (local_1->type == 19)
						local_1->unknown78 = true;
					else
						function_1f4280(arg_0);
					{ local_30 = 1; goto local_31; }
				}
			}
			if (!function_1f86f0(arg_0) && !function_1f8660(arg_0) && !function_1f8720(arg_0))
				local_1->unknown77 = false;
			local_3 = false;
		}
		break;
	case 4:
		{
			point3f local_7;
			function_b9dd0(arg_1, &local_7);
			vector3f displacement;
			vector3d_from_points3d(&local_2->field_18, &local_7, &displacement);
			vector3f facing = local_2->field_c;
			local_3 = facing.i * displacement.i +
				facing.j * displacement.j +
				facing.k * displacement.k > local_1->unknown08;
		}
		break;
	case 7: case 8:
		if (local_2->field_3 & 4)
		{
			bool local_9 = arg_1 != local_0->unknown018 || local_0->unknown264;
			if ((local_2->field_3 & 8) && local_9)
				local_2->field_0 = 0;
			local_3 = local_2->field_0 == 0;
		}
		break;
	case 0:
		local_3 = local_2->field_0 == 0;
		break;
	case 13:
		return 1;
	case 5:
		if (arg_1 == local_0->unknown018)
		{
			if (local_1->unknown99)
				local_2->field_0 = function_e70e0(arg_1) ? g_510c54->field_2_3 : 0;
			else if (!function_110ab0(arg_1) &&
				function_1ffa30((s_type_c3b527 *)((byte *)local_1 + 0x9c), arg_0, NONE, NONE, false))
				local_1->unknown99 = true;
			local_3 = local_2->field_0 == 0;
		}
		break;
	case 9:
		if (arg_1 == local_0->unknown018)
			local_3 = !recorded_animation_playing(arg_1);
		break;
	case 10:
		local_3 = !local_1->unknown8c;
		break;
	case 12:
		switch (local_1->command.selector)
		{
		case 0: local_3 = local_0->unknown086 > 1; break;
		case 1: local_3 = local_0->unknown086 >= 7; break;
		case 2:
			if (local_2->field_2 & 8)
				local_2->field_2 &= ~0x18;
			else
			{
				local_2->field_2 |= 0x10;
				local_3 = false;
			}
			break;
		}
		break;
	case 11:
		if (arg_1 == local_0->unknown018)
		{
			byte *local_10 = (byte *)object_get(arg_1);
			local_3 = *(short *)(local_10 + *(short *)(local_10 + 0x342) + 0xc) != 14;
		}
		break;
	case 6:
		if (!(local_2->field_3 & 0x20) && arg_1 == local_0->unknown018)
		{
			byte *local_8 = (byte *)g_5023fc;
			*(long *)(local_8 + 0x1c) = local_1->unknown28;
			*(short *)(local_8 + 0x20) = NONE;
			*(real *)(local_8 + 0x28) = 1000.f;
			*(real *)(local_8 + 0x2c) = 1000.f;
			local_8[0x22] |= 0x29;
			local_8[0x22] |= 0x48;
			local_2->field_3 |= 0x20;
			*(short *)g_502400 = 0x4c;
			local_3 = false;
		}
		break;
	case 18:
		if (!(local_2->field_3 & 0x20) && function_25ab50(local_1->unknown28) && function_25ab50(local_1->unknown2c))
		{
			byte *local_11 = (byte *)g_5023fc;
			*(real *)(local_11 + 0x20) = local_1->unknown08;
			*(short *)(local_11 + 0x1e) = local_1->command.selector;
			local_11[0x24] = 1;
			*(long *)(local_11 + 0x28) = local_1->unknown28;
			*(long *)(local_11 + 0x2c) = local_1->unknown2c;
			local_2->field_3 |= 0x20;
			*(short *)g_502400 = 0x7e;
			local_3 = false;
		}
		break;
	case 21:
		if (!(local_2->field_3 & 0x20) && function_25ab50(local_1->unknown28))
		{
			function_1c1080((s_slot_82 *)g_5023fc, local_1->unknown28);
			local_2->field_3 |= 0x20;
			*(short *)g_502400 = 0x82;
			local_3 = false;
		}
		break;
	case 14:
		if (!(local_2->field_3 & 0x20))
		{
			local_2->field_3 |= 0x20;
			*(short *)g_502400 = local_1->command.selector;
			local_3 = false;
		}
		break;
	case 20:
		if (local_1->unknownac)
		{
			if (local_1->unknownb0 == NONE)
			{
				real local_12 = *(real *)((byte *)local_1 + 0xb8);
				s_data_datum_iterator local_13;
				local_13.data = g_4e8c24;
				local_13.datum_index = NONE;
				local_13.index = NONE;
				while (data_datum_iterator_next(&local_13))
				{
					long local_14 = *(long *)(local_13.datum + 0x2c);
					if (local_14 != NONE)
					{
						point3f local_15;
						function_b9dd0(local_14, &local_15);
						vector3f local_16;
						vector3d_from_points3d((point3f *)((byte *)local_0 + 0x238), &local_15, &local_16);
						real local_17 = length_sq3f(&local_16);
						if (local_12 > local_17)
						{
							local_1->unknownac = false;
							local_1->unknownb0 = *(long *)(local_13.datum + 0x2c);
							local_12 = local_17;
						}
					}
				}
				if (local_1->unknownb0 != NONE)
				{
					local_1->unknown52 = true;
					local_1->unknown54 = 1;
					local_1->unknown58 = local_1->unknownb0;
					local_1->unknown46 = true;
					local_1->unknown48 = 1;
					local_1->unknown4c = local_1->unknownb0;
				}
			}
			else
			{
				point3f local_18;
				vector3f local_19;
				function_b9dd0(local_1->unknownb0, &local_18);
				vector3d_from_points3d((point3f *)((byte *)local_0 + 0x238), &local_18, &local_19);
				if (*(real *)((byte *)local_1 + 0xb8) > length_sq3f(&local_19))
					local_1->unknownac = false;
			}
			local_3 = !local_1->unknownac && !*((byte *)local_1 + 0xd0);
		}
		else if (local_1->unknownb0 != NONE)
			local_3 = local_1->unknownd1;
		break;

	}
	if (local_3)
		local_30 = 1;
	else
	{
		if (local_2->field_0 > 0)
			local_2->field_0--;
		if ((local_2->field_3 & 4) && local_2->field_8 > 0)
			local_2->field_8--;
		if ((local_2->field_3 & 1) && (local_2->field_3 & 2))
			function_25a130(arg_0, arg_1, (s_cs_facing *)arg_2);
		if (!*((byte *)local_0 + 7))
		{
			if (local_1->unknown8c && !function_1f50e0(arg_0))
			{
				if (local_1->unknown90 != NONE)
				{
					point2f local_20 = *(point2f *)&local_0->unknown6d4;
					normalize2d(&local_20);
					function_1f57f0(arg_0, local_1->unknown90, (long const *)&local_20);
				}
				local_1->unknown8c = false;
			}
			if (local_2->field_3 & 1)
			{
				local_0->unknown456 = true;
				local_0->unknown458 = local_2->field_c;
				*(short *)((byte *)local_0 + 0x454) = local_2->field_8;
			}
			if (local_2->field_3 & 4)
			{
				bool local_21;
				if (local_2->field_3 & 8)
					local_21 = local_2->field_8 > 0;
				else
				{
					local_21 = local_2->field_8 != 0 || local_0->unknown264 || function_110ab0(local_0->unknown018);
					if (!local_21)
					{
						point2f local_22 = *(point2f *)&local_0->unknown290;
						if (normalize2d(&local_22) == 0.f)
							local_22 = *(point2f *)g_468778;
						*((byte *)local_0 + 0x464) = 1;
						*((byte *)local_0 + 0x465) = local_2->field_c.i * 0.7f > local_2->field_c.j;
						*((byte *)local_0 + 0x466) = 1;
						*(point2f *)((byte *)local_0 + 0x468) = local_22;
						*(point2f *)((byte *)local_0 + 0x470) = *(point2f *)&local_2->field_c;
						local_2->field_3 |= 8;
						if (!(local_2->field_3 & 0x10))
						{
							local_2->field_8 = (short)real_to_long(g_510c54->field_2_3 * 0.5f);
						}
					}
				}
				if (local_21)
				{
					local_0->unknown458 = local_0->unknown290;
					local_0->unknown456 = true;
					*(short *)((byte *)local_0 + 0x454) = 0;
				}
			}
		}
		local_30 = 0;
	}
local_31:
	return local_30;
}

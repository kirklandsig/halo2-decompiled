// port/compat/two_forms/script_behavior_slot.cpp: the slot that a script's behaviour hands on,
// actor_behavior_command_script_choose.
// @part a differ: the slot a script's behaviour hands on

#include "../../../src/actor_behavior_command_script.cpp"
#include "numbers.h"

/* one actor whose script runs a behaviour of type 0x2b, one of those that write to the slot they are handed */
s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];
long g_actor_behavior_decision_stamp = 1;
dword g_actor_behavior_state_mask, g_actor_behavior_allowed_types[5];
short g_actor_behavior_result_none = -1, g_actor_behavior_result_continue = -2;
s_record_pool *g_actors;
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static long port_argument;

static short __stdcall port_evaluate(long, s_slot *, long argument)
{
	port_argument = argument;
	return g_actor_behavior_result_continue;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_slot_handler handler;
	s_actor_view *actor = (s_actor_view *)port_actor;

	g_actors = &pool;
	pool.data = (byte *)actor;
	handler.evaluate_argument = port_evaluate;
	g_actor_behavior_handler_table[0x2b] = &handler;
	g_actor_behavior_allowed_types[0x2b >> 5] = 0xffffffff;
	actor->slots[1].type = 0x2b;
	((s_command_script_behavior_state *)&actor->slots[0])->child_active = true;
	for (int i = 0; i < 20000; i++)
	{
		long slot = i == 0 ? 0 : i == 1 ? (long)0xffffff00 : (long)port_step();
		port_argument = ~slot;
		short result = actor_behavior_command_script_choose(0, 0, (t_slot_choice_argument)slot);
		port_put('a', true, slot, port_argument); /* the console pushes all four bytes */
		port_put('a', true, g_actor_behavior_result_continue, result);
	}
}

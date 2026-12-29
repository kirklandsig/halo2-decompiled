// Checks the slot address a command script passes to its child behavior.
// The console pushes all four bytes of the address, and the evaluator needs them all.
// With GAME_BUILD off, the original callback type declares the argument as bool.
// The cast in this test turns every nonzero address into true before the call.
// With GAME_BUILD on, the argument is a long and keeps all four bytes.
// @part a differ: the slot a script's behaviour hands on

#include "../../../src/ai/behaviors/actor_behavior_command_script.cpp"
#include "numbers.h"

s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];
long g_actor_behavior_decision_stamp = 1;
dword g_actor_behavior_state_mask, g_actor_behavior_allowed_types[k_actor_behavior_mask_words];
short g_actor_behavior_result_none = -1, g_actor_behavior_result_continue = -2;
s_record_pool *g_actors;
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static long port_argument;

/* Record the address passed to the child evaluator and return the
   result that keeps the behavior running. The game's take-cover
   evaluator can use the address to write to the next slot. */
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
	g_actor_behavior_handler_table[_behavior_take_cover] = &handler;
	g_actor_behavior_allowed_types[_behavior_take_cover >> k_behavior_type_word_shift] = 0xffffffff;
	actor->slots[1].type = _behavior_take_cover;
	((s_command_script_behavior_state *)&actor->slots[0])->child_active = true;
	for (int i = 0; i < 20000; i++)
	{
		/* The first two slot values have the same low byte but different upper bytes before the cast. */
		long slot = i == 0 ? 0 : i == 1 ? (long)0xffffff00 : (long)port_step();
		port_argument = ~slot; /* A missing call must also fail the comparison. */
		short result = actor_behavior_command_script_choose(0, 0, (t_slot_choice_argument)slot);
		port_put('a', true, slot, port_argument); /* the console pushes all four bytes */
		port_put('a', true, g_actor_behavior_result_continue, result);
	}
}

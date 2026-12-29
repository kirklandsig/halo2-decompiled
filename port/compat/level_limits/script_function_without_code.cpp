// Tests that a script call returns zero when the function has no code.
// The conditional pairs function takes pairs of conditions and results. The level compiler
// normally expands it into other calls, but an edited level can call it directly.
// @with src/scripts/hs_evaluation.cpp

#include "../../../src/scripts/hs_script_execution.cpp"
#include "record_pools.h"

enum { CONDITIONAL_PAIRS = 3, UNWRITTEN_RESULT = -77 };
enum { CALL_NODE, NAME_NODE, FIRST_ARGUMENT, SECOND_ARGUMENT, SCRIPT_NODES };

s_record_pool *g_hs_expression_nodes;
s_loaded_scenario *g_scenario;
s_current_game *g_current_game;

static s_hs_expression_node nodes[SCRIPT_NODES];

/* Runs a script that calls the selected function with 1.5 and 2.0.
   Returns the bits of the result from the thread's first frame. */
static long runs(short function_index)
{
	static s_hs_script script;
	static s_loaded_scenario scenario;
	s_hs_thread *thread = (s_hs_thread *)memory_before_a_wall(sizeof(s_hs_thread));

	memset(nodes, 0, sizeof(nodes));
	nodes[CALL_NODE].function_index = function_index;
	nodes[CALL_NODE].type = _hs_type_real;
	nodes[CALL_NODE].value = NAME_NODE;
	nodes[NAME_NODE].next_node_index = FIRST_ARGUMENT;
	nodes[FIRST_ARGUMENT].flags = nodes[SECOND_ARGUMENT].flags = _hs_expression_node_flag_primitive;
	nodes[FIRST_ARGUMENT].constant_type = nodes[SECOND_ARGUMENT].constant_type = _hs_type_real;
	nodes[FIRST_ARGUMENT].type = nodes[SECOND_ARGUMENT].type = _hs_type_real;
	*(real *)&nodes[FIRST_ARGUMENT].value = 1.5f;
	*(real *)&nodes[SECOND_ARGUMENT].value = 2.0f;
	nodes[FIRST_ARGUMENT].next_node_index = SECOND_ARGUMENT;
	nodes[SECOND_ARGUMENT].next_node_index = NONE;
	script.type = _hs_script_startup;
	script.root_node_index = CALL_NODE;
	scenario.scripts = &script;
	g_scenario = &scenario;
	g_hs_scheduler_active = true;
	thread->type = _hs_thread_kind_script;
	thread->frame = &thread->stack;
	thread->stack.expression_node_index = NONE;
	*(long *)thread->stack.data = UNWRITTEN_RESULT;
	g_hs_threads = pool_of(thread);
	g_hs_expression_nodes = pool_of(nodes);
	hs_thread_run(0);
	limit_check(thread->frame == &thread->stack && thread->sleep_until == k_hs_thread_finished, "the script comes to its end");
	return *(long *)thread->stack.data;
}

static void port_test(void)
{
	real sum = 3.5f;

	limit_seconds(3);
	limit_check(runs(_hs_function_add) == *(long *)&sum, "a function gives its result");
	limit_check(runs(CONDITIONAL_PAIRS) == 0, "the one without code gives zero");
}

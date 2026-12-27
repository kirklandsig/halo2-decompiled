// A call in a level's scripts. The function with number 3 is one that the tool which made the levels turned into
// others, so that the game has no code for it. A level that somebody changed can call it all the same.
// @with src/hs_evaluation.cpp

#include "../../../src/hs_script_execution.cpp"
#include "../network_limits/limits.h"

enum { CONDITIONAL_PAIRS = 3, LEFT = -77 };

s_record_pool *g_hs_expression_nodes;
s_loaded_scenario *g_scenario;
s_current_game *g_current_game;

static s_hs_expression_node nodes[4];

static s_record_pool *pool_of(void *records)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	pool->data = (byte *)records;
	return pool;
}

/* Runs a script that calls the selected function with 1.5 and 2.0.
   Returns the bits of the result from the thread's first frame. */
static long runs(short function_index)
{
	static s_hs_script script;
	static s_loaded_scenario scenario;
	s_hs_thread *thread = (s_hs_thread *)memory_before_a_wall(sizeof(s_hs_thread));

	memset(nodes, 0, sizeof(nodes));
	nodes[0].function_index = function_index;
	nodes[0].type = _hs_type_real;
	nodes[0].value = 1;                     /* the node of the function's name, before those of what it is given */
	nodes[1].next_node_index = 2;
	nodes[2].flags = nodes[3].flags = _hs_expression_node_flag_primitive;
	nodes[2].constant_type = nodes[3].constant_type = _hs_type_real;
	nodes[2].type = nodes[3].type = _hs_type_real;
	*(real *)&nodes[2].value = 1.5f;
	*(real *)&nodes[3].value = 2.0f;
	nodes[2].next_node_index = 3;
	nodes[3].next_node_index = NONE;
	script.type = _hs_script_startup;
	script.root_node_index = 0;
	scenario.scripts = &script;
	g_scenario = &scenario;
	g_hs_scheduler_active = true;
	thread->type = _hs_thread_kind_script;
	thread->frame = &thread->stack;
	thread->stack.expression_node_index = NONE;
	*(long *)thread->stack.data = LEFT;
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
	limit_check(runs(7) == *(long *)&sum, "a function gives its result");
	limit_check(runs(CONDITIONAL_PAIRS) == 0, "the one without code gives zero");
}

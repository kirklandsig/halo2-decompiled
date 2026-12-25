// port/compat/console_results/script_result.cpp: a script function's result (src/hs_script_execution.cpp): the word
// stored for the caller, of which a function sets as many bytes as its type has.
// @with src/hs_evaluation.cpp

#include "../../../src/hs_script_execution.cpp"
#include <string.h>
#include "check.h"

/* One script thread and the three functions that hand back a truth value: the comparison of two numbers, the test for
   equality and the one that joins truth values. Each sets the low byte of a word and hands the word to the function that
   stores it for the caller, in src/hs_evaluation.cpp. The console's code stores the other three bytes as its stack had
   them, so a second compiler, or the same one at another level, stores another word. In the game build that one function
   keeps as many bytes as the result's type has, by the game's own table of sizes, and every function's result goes
   through it. */
static s_record_pool port_threads, port_nodes;
s_record_pool *g_hs_expression_nodes = &port_nodes;
static byte port_scenario[0x240];
s_loaded_scenario *g_scenario = (s_loaded_scenario *)port_scenario;
static s_hs_script port_script;
static s_hs_builtin_signature port_definition;
static byte port_thread_memory[sizeof(s_hs_thread)];
static s_hs_expression port_node_memory[4];
static long port_values[2];
static long port_stored;

/* the two arguments of a comparison, worked out already */
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	return port_values;
}

/* leaves a pattern where the next call's locals will lie */
__attribute__((noinline)) static void port_soil_stack(void)
{
	byte volatile soil[512];

	for (int i = 0; i < 512; i++)
		soil[i] = 0xa5;
}

/* a caller's frame that waits for a word and, above it, the frame of a call:
   of function WHICH, or of script WHICH with FLAGS 2. The call's node wants
   the type WANTED; the node after its name is the first argument's, of the
   type ARGUMENT. */
static s_hs_frame *port_call(short which, short wanted, byte flags, short argument)
{
	s_hs_thread *thread = (s_hs_thread *)port_thread_memory;
	s_hs_frame *caller = &thread->stack;
	s_hs_frame *frame = (s_hs_frame *)((byte *)caller + 0x40);

	memset(port_thread_memory, 0, sizeof(port_thread_memory));
	memset(port_node_memory, 0, sizeof(port_node_memory));
	port_node_memory[0].value_type = which;
	port_node_memory[0].type = wanted;
	port_node_memory[0].flags = flags;
	port_node_memory[0].value = 1;
	*(long *)((byte *)&port_node_memory[1] + 8) = 2;
	port_node_memory[2].type = argument;
	caller->result = &port_stored;
	frame->next = caller;
	frame->expression_index = 0;
	thread->frame = frame;
	port_stored = 0x7fffffff;
	return frame;
}

static void port_test(void)
{
	int wrong = 0, calls = 0, shorter = 0, types = 0;

	port_threads.data = port_thread_memory;
	g_hs_threads = &port_threads;
	port_nodes.data = (byte *)port_node_memory;
	*(s_hs_script **)(port_scenario + 0x1bc) = &port_script;

	/* the three functions, each for a false and a true result */
	for (int truth = 0; truth < 2; truth++)
	{
		real numbers[2] = { 1.0f, truth ? 0.5f : 2.0f };
		long *slots;

		/* (> 1 0.5) and (> 1 2) */
		port_call(15, _hs_type_boolean, 0, _hs_type_real);
		memcpy(port_values, numbers, 8);
		port_soil_stack();
		hs_evaluate_numeric_comparison(15, 0, false);
		wrong += port_stored != truth;
		/* (= 7 7) and (= 7 8), as shorts: the words' upper halves differ */
		port_call(13, _hs_type_boolean, 0, _hs_type_short_integer);
		port_values[0] = 0x11110007;
		port_values[1] = 0x22220008 - truth;
		port_soil_stack();
		hs_evaluate_compare_typed_values(13, 0, false);
		wrong += port_stored != truth;
		/* (and true TRUTH): no expression is left to work out, TRUTH came back last */
		slots = (long *)((byte *)port_call(5, _hs_type_boolean, 0, _hs_type_boolean) + offsetof(s_hs_frame, local_values));
		slots[0] = NONE;
		slots[1] = truth;
		*(bool *)&slots[2] = true;
		port_soil_stack();
		hs_evaluate_and_or(5, 0, false);
		wrong += port_stored != truth;
		calls += 3;
	}
	printf("%d of %d truth values stored with bytes nobody set (the last word 0x%lx)\n", wrong, calls,
		(unsigned long)port_stored);
	port_check(!wrong, "a script's truth value is stored as a whole word");

	/* the storing function alone, for a function of each type and a script of each: a word with every byte set */
	wrong = 0;
	g_hs_functions_table[900] = &port_definition;
	for (short type = 0; type < 62; type++)
	{
		static const long words[2] = { (long)0xd6a5ff80, (long)0xd6a51234 };

		for (int i = 0; i < 2; i++)
		{
			long expected = g_hs_type_size_table[type] == 1 ? (byte)words[i] : g_hs_type_size_table[type] == 2 ? (short)words[i] : words[i];

			port_definition.return_type = type;
			port_call(900, type, 0, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != expected;
			shorter += port_stored != words[i];
			/* a script's result was stored by a function before: it is handed on as it is */
			port_script.return_type = type;
			port_call(0, type, 2, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != words[i];
		}
		types += g_hs_type_size_table[type] == 1 || g_hs_type_size_table[type] == 2;
	}
	printf("%d of 248 words stored otherwise than by their type's size; %d of 62 types have one or two bytes, "
		"and %d words were stored without the bytes above them\n", wrong, types, shorter);
	port_check(!wrong && shorter == 2 * types, "a function's result is stored by the size of its type");
}

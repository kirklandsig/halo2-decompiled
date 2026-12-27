// Check the word a script caller receives from a function. A byte result must be zero-extended and a short
// result sign-extended, regardless of the contents of the stack.
// @with src/hs_evaluation.cpp

#include "../../../src/hs_script_execution.cpp"
#include <string.h>
#include "check.h"

/* Greater than, equality and AND each pass a word to hs_thread_return_value.
   On the console these operators set only the low byte. The port clears the other three bytes.
   hs_thread_return_value looks up the result width in the script type table. */
enum { k_equal = 13, k_test_function = 900 };
static s_record_pool port_threads, port_nodes;
s_record_pool *g_hs_expression_nodes = &port_nodes;
static byte port_scenario[sizeof(s_loaded_scenario)];
s_loaded_scenario *g_scenario = (s_loaded_scenario *)port_scenario;
static s_hs_script port_script;
static s_hs_builtin_signature port_definition;
static byte port_thread_memory[sizeof(s_hs_thread)];
static s_hs_expression_node port_node_memory[4];
static script_value port_values[2];
static long port_stored;

/* the two arguments of a comparison, worked out already */
script_value *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count,
	short const *parameter_types, bool initialize)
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

/* Builds and returns a function or script call frame above a caller waiting for one word.
   The expression nodes describe the call, its name and the first argument. */
static s_hs_frame *port_call(short which, short wanted, byte flags, short argument)
{
	s_hs_thread *thread = (s_hs_thread *)port_thread_memory;
	s_hs_frame *caller = &thread->stack;
	s_hs_frame *frame = (s_hs_frame *)((byte *)caller + 0x40);

	memset(port_thread_memory, 0, sizeof(port_thread_memory));
	memset(port_node_memory, 0, sizeof(port_node_memory));
	port_node_memory[0].function_index = which;
	port_node_memory[0].type = wanted;
	port_node_memory[0].flags = flags;
	port_node_memory[0].value = 1;
	port_node_memory[1].next_node_index = 2;
	port_node_memory[2].type = argument;
	caller->result = &port_stored;
	frame->next = caller;
	frame->expression_node_index = 0;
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
	*(s_hs_script **)(port_scenario + offsetof(s_loaded_scenario, scripts)) = &port_script;

	/* the three functions, each for a false and a true result */
	for (int truth = 0; truth < 2; truth++)
	{
		real numbers[2] = { 1.0f, truth ? 0.5f : 2.0f };
		long *slots;

		/* (> 1 0.5) and (> 1 2) */
		port_call(_hs_function_greater, _hs_type_boolean, 0, _hs_type_real);
		memcpy(port_values, numbers, 8);
		port_soil_stack();
		hs_evaluate_numeric_comparison(_hs_function_greater, 0, false);
		wrong += port_stored != truth;
		/* (= 7 7) and (= 7 8), as shorts: the words' upper halves differ */
		port_call(k_equal, _hs_type_boolean, 0, _hs_type_short_integer);
		port_values[0].bits = 0x11110007;
		port_values[1].bits = 0x22220008 - truth;
		port_soil_stack();
		hs_evaluate_compare_typed_values(k_equal, 0, false);
		wrong += port_stored != truth;
		/* Resume (and true TRUTH) after the last operand. Slot 0 says no expression remains.
		   Slot 1 holds TRUTH, the last operand. The first byte of slot 2 holds the running
		   result, which is true before AND combines it with TRUTH. */
		slots = (long *)((byte *)port_call(_hs_function_and, _hs_type_boolean, 0, _hs_type_boolean) + offsetof(s_hs_frame, data));
		slots[0] = NONE;
		slots[1] = truth;
		*(bool *)&slots[2] = true;
		port_soil_stack();
		hs_evaluate_and_or(_hs_function_and, 0, false);
		wrong += port_stored != truth;
		calls += 3;
	}
	printf("%d of %d truth values stored with bytes nobody set (the last word 0x%lx)\n", wrong, calls,
		(unsigned long)port_stored);
	port_check(!wrong, "a script's truth value is stored as a whole word");

	/* the storing function alone, for a function of each type and a script of each: a word with every byte set */
	wrong = 0;
	g_hs_functions_table[k_test_function] = &port_definition;
	for (short type = 0; type < k_hs_type_count; type++)
	{
		static const long words[2] = { (long)0xd6a5ff80, (long)0xd6a51234 };

		for (int i = 0; i < 2; i++)
		{
			long expected = g_hs_type_size_table[type] == 1 ? (byte)words[i] : g_hs_type_size_table[type] == 2 ? (short)words[i] : words[i];

			port_definition.return_type = type;
			port_call(k_test_function, type, 0, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != expected;
			shorter += port_stored != words[i];
			/* a script's result was stored by a function before: it is handed on as it is */
			port_script.return_type = type;
			port_call(0, type, _hs_expression_node_flag_script_call, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != words[i];
		}
		types += g_hs_type_size_table[type] == 1 || g_hs_type_size_table[type] == 2;
	}
	printf("%d of 248 words stored otherwise than by their type's size; %d of 62 types have one or two bytes, "
		"and %d words were stored without the bytes above them\n", wrong, types, shorter);
	port_check(!wrong && shorter == 2 * types, "a function's result is stored by the size of its type");
}

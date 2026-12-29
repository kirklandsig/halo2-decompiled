// Check the word a caller receives from a function or a script. A function's byte result must be
// zero-extended and its short result sign-extended, regardless of the contents of the stack.
// A script must pass the whole word through unchanged when the caller requests the same type.
// @with src/scripts/hs_evaluation.cpp

#include "../../../src/scripts/hs_script_execution.cpp"
#include <string.h>
#include "check.h"

/* Greater than, equality and AND each pass a word to hs_thread_return_value.
   On the console these operators set only the low byte. The port clears the other three bytes.
   hs_thread_return_value looks up the result width in the script type table.
   The two numbers are indices into g_hs_functions_table. k_equal is the equality test, which the game's own list of
   indices leaves out. k_test_function is the entry that port_check_result_widths replaces with a function of its own. */
enum { k_equal = 13, k_test_function = 900 };
static s_record_pool port_threads, port_nodes;
s_record_pool *g_hs_expression_nodes = &port_nodes;
static s_loaded_scenario port_scenario;
s_loaded_scenario *g_scenario = &port_scenario;
static s_hs_script port_script;
static s_hs_builtin_signature port_definition;
static s_hs_thread port_thread;
static s_hs_expression_node port_node_memory[3];
static script_value port_values[k_hs_comparison_operands];
static long port_stored;

/* the two arguments of a comparison, worked out already */
script_value *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count,
	short const *parameter_types, bool initialize)
{
	return port_values;
}

/* Builds and returns a function or script call frame above a caller waiting for one word.
   The expression nodes describe the call, its name and the first argument. */
static s_hs_frame *port_call(short function_or_script_index, short wanted_type, byte flags, short argument_type)
{
	long const caller_reserved_bytes = 0x40; /* Includes room for locals after the frame. */
	s_hs_frame *caller = &port_thread.stack;
	s_hs_frame *frame = (s_hs_frame *)((byte *)caller + caller_reserved_bytes);

	memset(&port_thread, 0, sizeof(port_thread));
	memset(port_node_memory, 0, sizeof(port_node_memory));
	port_node_memory[0].function_index = function_or_script_index;
	port_node_memory[0].type = wanted_type;
	port_node_memory[0].flags = flags;
	port_node_memory[0].value = 1;
	port_node_memory[1].next_node_index = 2;
	port_node_memory[2].type = argument_type;
	caller->result = &port_stored;
	frame->next = caller;
	frame->expression_node_index = 0;
	port_thread.frame = frame;
	port_stored = 0x7fffffff;
	return frame;
}

/* Check that the three Boolean operators return a whole word for both false and true. */
static void port_check_truth_values(void)
{
	enum { k_stack_fill_bytes = 512, k_unset_byte = 0xa5 };
	int wrong = 0, calls = 0;

	for (int truth = 0; truth < 2; truth++)
	{
		real numbers[k_hs_comparison_operands] = { 1.0f, truth ? 0.5f : 2.0f };

		/* (> 1 0.5) and (> 1 2) */
		port_call(_hs_function_greater, _hs_type_boolean, 0, _hs_type_real);
		memcpy(port_values, numbers, sizeof(numbers));
		port_fill_stack<byte, k_stack_fill_bytes>(k_unset_byte);
		hs_evaluate_numeric_comparison(_hs_function_greater, 0, false);
		wrong += port_stored != truth;
		/* (= 7 7) and (= 7 8), as shorts: the words' upper halves differ */
		port_call(k_equal, _hs_type_boolean, 0, _hs_type_short_integer);
		port_values[0].bits = 0x11110007;
		port_values[1].bits = 0x22220008 - truth;
		port_fill_stack<byte, k_stack_fill_bytes>(k_unset_byte);
		hs_evaluate_compare_typed_values(k_equal, 0, false);
		wrong += port_stored != truth;
		/* Resume (and true TRUTH) after the last operand. Slot 0 says no expression remains.
		   Slot 1 holds TRUTH, the last operand. The first byte of slot 2 holds the running
		   result, which is true before AND combines it with TRUTH. */
		s_hs_frame *frame = port_call(_hs_function_and, _hs_type_boolean, 0, _hs_type_boolean);
		long *slots = (long *)((byte *)frame + offsetof(s_hs_frame, data));
		slots[0] = NONE;
		slots[1] = truth;
		*(bool *)&slots[2] = true;
		port_fill_stack<byte, k_stack_fill_bytes>(k_unset_byte);
		hs_evaluate_and_or(_hs_function_and, 0, false);
		wrong += port_stored != truth;
		calls += 3;
	}
	printf("%d of %d truth values stored with bytes nobody set (the last word 0x%lx)\n", wrong, calls,
		(unsigned long)port_stored);
	port_check(!wrong, "a script's truth value is stored as a whole word");
}

/* Check how each type stores a function result and how a script passes the stored word on. */
static void port_check_result_widths(void)
{
	static long const words[] = { (long)0xd6a5ff80, (long)0xd6a51234 };
	int const word_count = NUMBEROF(words);
	int const calls_per_word = 2; /* One function and one script. */
	int wrong = 0, changed_words = 0, narrow_types = 0;

	g_hs_functions_table[k_test_function] = &port_definition;
	for (short type = 0; type < k_hs_type_count; type++)
	{
		short const size = g_hs_type_size_table[type];
		for (int i = 0; i < word_count; i++)
		{
			long expected = size == 1 ? (byte)words[i] : size == 2 ? (short)words[i] : words[i];

			port_definition.return_type = type;
			port_call(k_test_function, type, 0, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != expected;
			changed_words += port_stored != words[i];
			/* A script passes on a result that a function already stored.
			   Give the script the original test word so a second extension would show up. */
			port_script.return_type = type;
			port_call(0, type, _hs_expression_node_flag_script_call, 0);
			hs_thread_return_value(0, words[i]);
			wrong += port_stored != words[i];
		}
		narrow_types += size == 1 || size == 2;
	}
	printf("%d of %d words stored otherwise than by their type's size; %d of %d types have one or two bytes, "
		"and %d words were stored without the bytes above them\n",
		wrong, k_hs_type_count * word_count * calls_per_word, narrow_types, k_hs_type_count, changed_words);
	port_check(!wrong && changed_words == word_count * narrow_types,
		"a function's result is stored by the size of its type");
}

static void port_test(void)
{
	port_threads.data = (byte *)&port_thread;
	g_hs_threads = &port_threads;
	port_nodes.data = (byte *)port_node_memory;
	port_scenario.scripts = &port_script;

	port_check_truth_values();
	port_check_result_widths();
}

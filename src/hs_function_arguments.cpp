// @flags /O2 /Gr
/* HS_FUNCTION_ARGUMENTS.CPP: evaluates the arguments of a script function, one per
   call, into the thread's current frame (script_thread_runner; the front end of lane
   A's script functions) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "hs.h"

/* a frame of a thread's stack (hs_script_execution.cpp): its data follows the
   size at +0xe */
struct s_hs_macro_frame
{
	s_hs_macro_frame *next;
	long expression_index;
	long *result;
	short size;
	byte data[2];
};

struct s_hs_macro_thread
{
	byte unknown00[0x10];
	s_hs_macro_frame *frame;
	byte unknown14[0x418 - 0x14];
};

/* an expression node (g_hs_expression_nodes, 20 bytes) */
struct s_hs_macro_expression
{
	short salt;
	short value_type;
	short type;
	byte flags;
	byte unknown07;
	long next_index;
	byte unknown0c[4];
	long value;
};

extern s_record_pool *g_hs_threads;
extern s_record_pool *g_hs_expression_nodes;

void hs_thread_evaluate_expression(long thread_index, long *result, long expression_index); /* hs_script_execution.cpp */

static inline s_hs_macro_thread *hs_macro_thread_get(long thread_index)
{
	return (s_hs_macro_thread *)(g_hs_threads->data + (thread_index & 0xffff) * sizeof(s_hs_macro_thread));
}

static inline s_hs_macro_expression *hs_macro_expression_get(long expression_index)
{
	return (s_hs_macro_expression *)(g_hs_expression_nodes->data + (expression_index & 0xffff) * sizeof(s_hs_macro_expression));
}

/* room in the thread's current frame */
static inline void hs_frame_reserve_bytes(long thread_index, short size, void *&block)
{
	s_hs_macro_frame *frame = hs_macro_thread_get(thread_index)->frame;
	block = frame->data + frame->size;
	frame->size += size;
}

// Evaluates one argument per call and returns the array when the list ends or the next type differs.
// @retail 0x209d50
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	s_hs_macro_frame **frame = &hs_macro_thread_get(thread_index)->frame;
	void *block;

	hs_frame_reserve_bytes(thread_index, parameter_count * sizeof(long), block);
	long *result = (long *)block;
	long *volatile arguments = result;

	hs_frame_reserve_bytes(thread_index, sizeof(short), block);
	short &argument_index = *(short *)block;

	hs_frame_reserve_bytes(thread_index, sizeof(long), block);
	long &expression_index = *(long *)block;

	if (initialize)
	{
		argument_index = 0;
		expression_index = hs_macro_expression_get(hs_macro_expression_get((*frame)->expression_index)->value)->next_index;
	}
	if (argument_index < parameter_count &&
		hs_macro_expression_get(expression_index)->type == parameter_types[argument_index])
	{
		long *argument = &arguments[argument_index];
		hs_thread_evaluate_expression(thread_index, argument, expression_index);
		expression_index = hs_macro_expression_get(expression_index)->next_index;
		(argument_index)++;
		result = NULL;
	}
	return result;
}

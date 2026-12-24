// @flags /O2 /Gr
/* A script function collects its arguments one at a time in the current stack frame.
   A nested call can suspend evaluation, so the frame keeps both the results and the next argument. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "hs.h"

/* The frame's local storage starts at byte 0x0e, immediately after the size. */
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

/* Each 20-byte node in g_hs_expression_nodes links to the next argument through next_index. */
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

void hs_thread_evaluate_expression(long thread_index, long *result, long expression_index);

static inline s_hs_macro_thread *hs_macro_thread_get(long thread_index)
{
	return (s_hs_macro_thread *)(g_hs_threads->data + (thread_index & 0xffff) * sizeof(s_hs_macro_thread));
}

static inline s_hs_macro_expression *hs_macro_expression_get(long expression_index)
{
	return (s_hs_macro_expression *)(g_hs_expression_nodes->data + (expression_index & 0xffff) * sizeof(s_hs_macro_expression));
}

/* hs_thread_run resets the frame size on each visit but leaves its data intact.
   Reserving the same blocks in the same order recovers the previous values. */
static inline void hs_frame_reserve_bytes(long thread_index, short size, void *&block)
{
	s_hs_macro_frame *frame = hs_macro_thread_get(thread_index)->frame;
	block = frame->data + frame->size;
	frame->size += size;
}

// Evaluates one matching argument and returns NULL. The caller gets the array on the visit
// after the last argument or as soon as the next expression has a different type.
// @retail 0x209d50
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	s_hs_macro_frame **frame = &hs_macro_thread_get(thread_index)->frame;
	void *block;

	hs_frame_reserve_bytes(thread_index, parameter_count * sizeof(long), block);
	long *result = (long *)block;
	/* The volatile pointer matches the original's code. */
	long *volatile arguments = result;

	hs_frame_reserve_bytes(thread_index, sizeof(short), block);
	short &argument_index = *(short *)block;

	hs_frame_reserve_bytes(thread_index, sizeof(long), block);
	long &expression_index = *(long *)block;

	if (initialize)
	{
		argument_index = 0;
		/* The call points to the function name, whose next node is the first argument. */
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

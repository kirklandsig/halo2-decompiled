// @flags /O2 /Gr
/* A script function collects its arguments one at a time in the current stack frame.
   A nested call can suspend evaluation, so the frame keeps both the results and the next argument. */

#include "hs_game_evaluators.h"
#include "hs_script_execution.h"

// The high half of a datum index holds the salt. The low half selects the pool slot.
#define k_datum_index_mask 0xffff

static inline s_hs_thread *hs_thread_get(long thread_index)
{
	return (s_hs_thread *)(g_hs_threads->data + (thread_index & k_datum_index_mask) * sizeof(s_hs_thread));
}

static inline s_hs_expression_node *hs_expression_get(long expression_index)
{
	return (s_hs_expression_node *)(g_hs_expression_nodes->data +
		(expression_index & k_datum_index_mask) * sizeof(s_hs_expression_node));
}

/* hs_thread_run resets the frame size on each visit but leaves its data intact.
   Reserving the same blocks in the same order recovers the previous values. */
static inline void hs_frame_reserve_bytes(long thread_index, short byte_count, void *&block)
{
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	block = frame->data + frame->size;
	frame->size += byte_count;
}

// Evaluates one matching argument and returns NULL. The caller gets the array on the visit
// after the last argument or as soon as the next expression has a different type.
// @retail 0x209d50
long *__stdcall hs_evaluate_frame_collect_parameters(
	long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	s_hs_frame **current_frame = &hs_thread_get(thread_index)->frame;
	void *slot;

	hs_frame_reserve_bytes(thread_index, parameter_count * sizeof(long), slot);
	long *result = (long *)slot;
	/* The volatile pointer matches the original's code. */
	long *volatile arguments = result;

	hs_frame_reserve_bytes(thread_index, sizeof(short), slot);
	short &argument_index = *(short *)slot;

	hs_frame_reserve_bytes(thread_index, sizeof(long), slot);
	long &argument_node_index = *(long *)slot;

	if (initialize)
	{
		// The call points to the function name. Its next node is the first argument.
		argument_index = 0;
		argument_node_index = hs_expression_get(
			hs_expression_get((*current_frame)->expression_node_index)->value)->next_node_index;
	}

	// A nested call writes into this frame's slot when it returns. Resume at the next argument.
	if (argument_index < parameter_count &&
		hs_expression_get(argument_node_index)->type == parameter_types[argument_index])
	{
		long *argument_slot = &arguments[argument_index];
		hs_thread_evaluate_expression(thread_index, argument_slot, argument_node_index);
		argument_node_index = hs_expression_get(argument_node_index)->next_node_index;
		argument_index++;
		result = NULL;
	}
	return result;
}

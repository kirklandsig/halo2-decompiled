// @flags /O2 /Gr
/* Collects the arguments of a built-in script function for its evaluator, the routine that runs it.
   Each pass of the loop in hs_thread_run calls the evaluator of the top call frame. One such call
   is a visit. A visit starts at most one argument, because the argument can itself be a call that
   has to finish first.
   The frame keeps the values, the next parameter's position and the node that supplies it. */

#include "hs_game_evaluators.h"
#include "hs_script_execution.h"

static inline s_hs_thread *hs_thread_get(long thread_index)
{
	return (s_hs_thread *)(g_hs_threads->data + (thread_index & k_record_pool_index_mask) * sizeof(s_hs_thread));
}

static inline s_hs_expression_node *hs_expression_get(long expression_index)
{
	return (s_hs_expression_node *)(g_hs_expression_nodes->data +
		(expression_index & k_record_pool_index_mask) * sizeof(s_hs_expression_node));
}

/* Gives the caller the next block in the current frame and advances the used byte count.
   hs_thread_run resets the frame size on each visit but leaves its data intact.
   Reserving the same blocks in the same order recovers the previous values. */
static inline void hs_frame_reserve_bytes(long thread_index, short byte_count, void *&block)
{
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	block = frame->data + frame->size;
	frame->size += byte_count;
}

// Collects a built-in function's arguments into an array in its call frame, one per visit.
// The caller sets initialize on the first visit only. Starts evaluating the next matching
// argument and returns NULL, even if its value is available immediately. Returns the argument
// array on the next visit after the last argument, or early on a type mismatch with only the
// preceding slots filled.
// @retail 0x209d50
script_value *__stdcall hs_evaluate_frame_collect_parameters(
	long thread_index, short parameter_count, short const *parameter_types, bool initialize)
{
	s_hs_frame **frame_reference = &hs_thread_get(thread_index)->frame;
	void *block;

	hs_frame_reserve_bytes(thread_index, parameter_count * sizeof(script_value), block);
	script_value *result = (script_value *)block;
	/* The volatile pointer matches the original's code. It addresses the argument array even on visits that return
	   NULL. */
	script_value *volatile arguments = result;

	hs_frame_reserve_bytes(thread_index, sizeof(short), block);
	short &argument_index = *(short *)block;

	hs_frame_reserve_bytes(thread_index, sizeof(long), block);
	long &argument_node_index = *(long *)block;

	if (initialize)
	{
		// The call points to the function name. Its next node is the first argument.
		argument_index = 0;
		argument_node_index = hs_expression_get(
			hs_expression_get((*frame_reference)->expression_node_index)->value)->next_node_index;
	}

	// A nested call writes into this frame's slot when it returns. Resume at the next argument.
	if (argument_index < parameter_count &&
		hs_expression_get(argument_node_index)->type == parameter_types[argument_index])
	{
		long *argument_slot = &arguments[argument_index].long_integer;
		hs_thread_evaluate_expression(thread_index, argument_slot, argument_node_index);
		argument_node_index = hs_expression_get(argument_node_index)->next_node_index;
		argument_index++;
		result = NULL;
	}
	return result;
}

// @flags /O2 /GL-
// One simulation step of an island that has joints or contacts. An island is a group of bodies that touch or are joined
// and are solved together. Begin at physlib_island_solve_constraints, at the end of the file. It does the step:
// 1. it finds room for all that the solver reads and writes;
// 2. each body writes a record there, with its velocities and its mass;
// 3. each joint and contact writes its rows and operations, which physlib_solver_rows.h explains;
// 4. the solver (physlib_iterative_constraint_solver.cpp) changes the velocities in the records;
// 5. each body takes its new velocities and moves.
// The room is the solver's own workspace. An island that needs more also gets a block of the allocator's stack for the
// time of the step.
#include "physlib_motion_accessors.h"
#include "physlib_body_motion_entity.h"
#include "physlib_constraint_types.h"
#include "physlib_solver_dispatch.h"
#include <string.h>
#include "physlib_stack_arrays.h"
#include "physlib_timer_marks.h"
#include "physlib_solver_workspace.h"
#include "physlib_simulation_island.h"

// Where two records have a field that the code below reads by its offset in bytes.
#define k_entity_motion_offset 0x3c
#define k_inverse_iteration_count_offset 0x20
CHECK_OFFSET(c_physlib_rigid_body, motion, k_entity_motion_offset);
CHECK_OFFSET(s_physlib_solver_step, inverse_iteration_count, k_inverse_iteration_count_offset);

#define k_solver_block_alignment_mask 15 // The allocator's stack goes on in steps of 16 bytes.

// Beside the island's bodies the list has one that stands still and the mark that ends it. The mark is one byte. It
// gets 16, which keeps the rows behind it aligned.
#define k_solver_body_end_bytes 16
#define k_solver_extra_body_bytes (k_physlib_solver_body_size + k_solver_body_end_bytes)

#define k_impulse_bytes 4 // One float for each row.
#define k_spare_impulse_bytes 8 // Room for two impulses more than there are rows. Nothing in the source uses it.

// The workspace that all islands use, one after the other. The library makes it when it starts
// (physlib_service_records.h).
s_physlib_solver_workspace *g_484b38;

// The label under which the number of rows goes into the timing buffer. It is 16 bytes long in the original. The M
// tells the recorder that a value follows and no time (physlib_timing_stream_save.cpp). Such a mark is the address of
// its label and then the value, a float.
char g_physlib_solver_jacobian_count_label[16] = "MiNumJacobians";
#define k_value_mark_value_offset 4
#define k_value_mark_bytes 8

// Gives the motion of a body. c_physlib_keyframed_motion serves for every kind of motion here, as the functions are
// virtual.
static __forceinline c_physlib_keyframed_motion *physlib_solver_get_entity_motion(void const *entity)
{
	return *(c_physlib_keyframed_motion *const *)((char const *)entity + k_entity_motion_offset);
}

// Takes a block of size bytes, rounded up to 16, from the top of the allocator's stack, or from a new page when too
// little is left there. The free size is read after the rounding, to match the original's code.
static __forceinline char *physlib_solver_stack_allocate(long size)
{
	c_physlib_memory_allocator *memory = g_physlib_block_allocator;
	long rounded = (size + k_solver_block_alignment_mask) & ~k_solver_block_alignment_mask;
	long free = memory->stack_free;
	if (rounded > free)
	{
		return (char *)memory->allocate_stack_overflow(rounded);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + rounded;
	memory->stack_free = free - rounded;
	return block;
}

// Finds room for the bodies, the rows (terms), an impulse for each row and the operations with the one that ends them,
// in this order. needs and impulse_bytes tell how much each part takes. The workspace goes from workspace_begin to end.
// What does not fit there goes into a block of the allocator's stack.
// The references take the answers. solver_bodies, terms, impulses and operations are where the parts begin. When only a
// part of the rows fits, the first row at term_limit or later has to go to late_terms, in the block. block stays as it
// is when the workspace is large enough. Otherwise it is the block, and end is the end of it.
static __forceinline void physlib_solver_reserve_workspace(c_physlib_island_solver_usage const *needs,
	long impulse_bytes, char *workspace_begin, char *&solver_bodies, char *&end, char *&block, char *&late_terms,
	char *&term_limit, char *&terms, char *&impulses, char *&operations)
{
	char *cursor = workspace_begin;

	// Both loops begin again at most once. By then there is a block with room for all that is left.
	for (;;)
	{
		solver_bodies = cursor;
		cursor += needs->motion_state_bytes + k_solver_extra_body_bytes;
		terms = cursor;
		cursor += needs->term_bytes;
		term_limit = cursor;
		for (;;)
		{
			impulses = cursor;
			cursor += impulse_bytes;
			operations = cursor;
			cursor += needs->operation_bytes + k_physlib_plain_operation_size;
			if (cursor <= end)
				return;

			// Not even the bodies fit, or no room is left behind them.
			if (terms >= end)
				break;

			if (term_limit >= end)
			{
				// The rows begin here and go on in the block. One constraint may write maximum_term_bytes, so the
				// last that starts here has to start that much before the end. Up to maximum_term_bytes can stay
				// free here that way. The block has room for that, and for as much again.
				long late_term_bytes = 2 * needs->maximum_term_bytes + terms + needs->term_bytes - end;
				long block_bytes = late_term_bytes + impulse_bytes + needs->operation_bytes
					+ k_physlib_plain_operation_size;
				block = physlib_solver_stack_allocate(block_bytes);
				term_limit = end - needs->maximum_term_bytes;
				end = block + block_bytes;
				late_terms = block;
				cursor = block;
				cursor += late_term_bytes;
			}
			else
			{
				// Only the impulses and the operations need the block.
				long block_bytes = impulse_bytes + needs->operation_bytes + k_physlib_plain_operation_size;
				block = physlib_solver_stack_allocate(block_bytes);
				end = block + block_bytes;
				cursor = block;
			}
		}

		// Begin again in a block that has room for everything.
		long block_bytes = cursor - workspace_begin;
		block = physlib_solver_stack_allocate(block_bytes);
		end = block + block_bytes;
		cursor = block;
	}
}

// Solves the joints and contacts of an island and moves its bodies by one step. The parameters are addresses:
// - step_timing: an s_physlib_motion_step, the seconds of the step;
// - solver_parameters: an s_physlib_solver_step, which goes to the solver as it is;
// - constraint_input: an s_physlib_constraint_row_input. It comes with the times of one iteration. Its two bodies are
//   set here for each constraint;
// - gravity: a vector;
// - island: the c_physlib_simulation_island, read for what its bodies and constraints need;
// - bodies: the island's list of c_physlib_entity_view addresses, body_count of them;
// - constraints: its list of c_physlib_constraint addresses, constraint_count of them.
// @retail 0x31c100
void __cdecl physlib_island_solve_constraints(void *step_timing, void *solver_parameters, void *constraint_input,
	void *gravity, void *island, void *bodies, long body_count, long constraints, long constraint_count)
{
	c_physlib_island_solver_usage *needs = (c_physlib_island_solver_usage *)island;

	// First the number of impulses. The line with k_impulse_bytes makes it their size in bytes.
	long impulse_bytes = needs->result_count;
	char *block = 0;
	char *late_terms = 0;
	s_physlib_solver_workspace *workspace = g_484b38;
	impulse_bytes = impulse_bytes * k_impulse_bytes + k_spare_impulse_bytes;
	workspace->active = 1;
	char *workspace_begin = workspace->data;
	char *end = workspace_begin + g_484b38->size;
	char *solver_bodies;
	char *term_limit;
	char *terms;
	char *impulses;
	char *operations;
	physlib_solver_reserve_workspace(needs, impulse_bytes, workspace_begin, solver_bodies, end, block, late_terms,
		term_limit, terms, impulses, operations);

	// The first record is a body that stands still and that nothing can move: its velocities, its inverse inertia and
	// its inverse mass are zero. The motion of a fixed body keeps the offset 0 that it is made with, so a constraint on
	// a fixed body finds this record. The order of the rows and the store of its own for rows[5] match the original's
	// code.
	s_physlib_motion_output *still_body = (s_physlib_motion_output *)solver_bodies;
	still_body->kind = k_physlib_solver_body_kind;
	still_body->rows[2] = _mm_setzero_ps();
	still_body->rows[0] = _mm_setzero_ps();
	still_body->rows[1] = _mm_setzero_ps();
	still_body->rows[3] = _mm_setzero_ps();
	still_body->rows[4] = _mm_setzero_ps();
	_mm_store_ps(still_body->rows[5].m128_f32, _mm_setzero_ps());
	void **entity = (void **)bodies;
	void **entity_end = entity + body_count;
	still_body->rows[6] = _mm_setzero_ps();

	// Each body writes its record and gives the place of the next one. Its motion keeps the offset of the record, by
	// which the constraints find it.
	char *solver_body = solver_bodies + k_physlib_solver_body_size;
	for (; entity < entity_end; ++entity)
	{
		c_physlib_keyframed_motion *motion = physlib_solver_get_entity_motion(*entity);
		long offset = solver_body - solver_bodies;
		if (motion->solver_body_offset != offset)
			motion->solver_body_offset = offset;
		solver_body = motion->export_state((long)step_timing, (long)gravity, (s_physlib_motion_output *)solver_body);
	}
	*solver_body = k_physlib_solver_body_end_kind;

	// Each joint and contact writes its rows and operations and moves the two cursors of output on. When the rows come
	// to their limit they go on at late_terms, and from there on there is no limit.
	char *limit = term_limit;
	c_physlib_constraint **constraint = (c_physlib_constraint **)constraints;
	c_physlib_constraint **constraint_end = constraint + constraint_count;
	{
		s_physlib_solver_output_cursors output;
		output.terms = (__m128 *)terms;
		output.operations = (unsigned long *)operations;
		for (; constraint < constraint_end; ++constraint)
		{
			// The input begins with the addresses of its two bodies.
			void **input_bodies = (void **)constraint_input;
			c_physlib_keyframed_motion *motion_b = physlib_solver_get_entity_motion((*constraint)->body_b);
			input_bodies[0] = solver_bodies +
				physlib_solver_get_entity_motion((*constraint)->body_a)->solver_body_offset;
			input_bodies[1] = solver_bodies + motion_b->solver_body_offset;
			if ((char *)output.terms >= limit)
			{
				output.terms = (__m128 *)late_terms;
				limit = (char *)0xffffffff;
			}
			(*constraint)->build((s_physlib_solver_input *)constraint_input, (s_physlib_solver_output *)&output);
		}
		*output.operations = k_physlib_end_opcode;
	}

	// The solver adds up the impulses of each row, so they begin at zero.
	for (long i = 0; i < needs->result_count; ++i)
		((float *)impulses)[i] = 0;
	long success = physlib_solver_execute_constraints((s_physlib_solver_step *)solver_parameters,
		(unsigned char *)operations, (s_physlib_solver_velocity_accumulator *)solver_bodies, (float *)impulses);

	// Note the number of rows for the timing recorder.
	if (g_physlib_timing_buffer_cursor < g_physlib_timing_buffer_limit)
	{
		char *mark = g_physlib_timing_buffer_cursor;
		*(char const **)mark = g_physlib_solver_jacobian_count_label;
		*(float *)(mark + k_value_mark_value_offset) = (float)needs->result_count;
		g_physlib_timing_buffer_cursor = mark + k_value_mark_bytes;
	}

	// Each body takes its new velocities from its record and moves. The record also holds the sums of the velocities
	// over all iterations. The inverse of the number of iterations turns them into the mean velocities of the step.
	if (success == 1)
	{
		float inverse_iteration_count = *(float *)((char *)solver_parameters + k_inverse_iteration_count_offset);
		solver_body = solver_bodies + k_physlib_solver_body_size;
		for (entity = (void **)bodies; entity < entity_end; ++entity)
			solver_body = physlib_solver_get_entity_motion(*entity)->integrate_output((s_physlib_motion_step *)step_timing,
				inverse_iteration_count, (s_physlib_motion_output *)solver_body);
	}

	// Give the room back. The size of the block is rounded as it was when the block was taken.
	g_484b38->active = 0;
	if (block)
		g_physlib_block_allocator->release_stack(block,
			(end - block + k_solver_block_alignment_mask) & ~k_solver_block_alignment_mask);
}

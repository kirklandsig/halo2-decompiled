// @flags /O2 /GL-
// One simulation step of an island that has joints or contacts. An island is a group of bodies that touch or are joined
// and are solved together. Begin at havok_island_solve_constraints, at the end of the file. It does the step:
// 1. it finds room for all that the solver reads and writes;
// 2. each body writes a record there, with its velocities and its mass;
// 3. each joint and contact writes its rows and operations, which havok_solver_rows.h explains;
// 4. the solver (havok_iterative_constraint_solver.cpp) changes the velocities in the records;
// 5. each body takes its new velocities and moves.
// The room is the solver's own workspace. An island that needs more also gets a block of the allocator's stack for the
// time of the step.
#include "havok_motion_accessors.h"
#include "havok_constraint_types.h"
#include "havok_solver_dispatch.h"
#include <string.h>
#include "havok_stack_arrays.h"

#define k_entity_motion_offset 0x3c
#define k_inverse_iteration_count_offset 0x20
#define k_solver_block_alignment_mask 15
#define k_solver_extra_body_bytes 0x90 // The body that stands still and the mark that ends the list, in steps of 16.

CHECK_OFFSET(s_havok_solver_step, inverse_iteration_count, k_inverse_iteration_count_offset);

// The solver's workspace (s_havok_solver_workspace) under the name that it has where the library registers it.
struct s_havok_solver_scratch_buffer
{
	unsigned char unknown00[8];
	char *data;
	long size;
	unsigned char active;
};

s_havok_solver_scratch_buffer *g_484b38;

// The label of the number of rows in the timing buffer, 16 bytes long in the original.
char g_havok_solver_jacobian_count_label[16] = "MiNumJacobians";
extern char *g_havok_timing_buffer_cursor;
extern char *g_havok_timing_buffer_limit;

// What the bodies and constraints of an island need in the workspace (c_havok_island_solver_usage).
struct s_havok_solver_space_requirements
{
	unsigned char unknown00[8];
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long motion_state_bytes;
	long result_count;
};

// The motion of a body. The class stands for every kind of motion here: its functions are virtual.
static __forceinline c_havok_keyframed_motion *havok_solver_get_entity_motion(void const *entity)
{
	return *(c_havok_keyframed_motion *const *)((char const *)entity + k_entity_motion_offset);
}

// A block of size bytes, rounded up to 16, from the top of the allocator's stack, or from a new page when too little is
// left there. The free size is read after the rounding, to match the original's code.
static __forceinline char *havok_solver_stack_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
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

// Lays out the workspace with one cursor: the bodies, the rows (terms), an impulse for each row (results) and the
// operations, one behind the other. What does not fit before end goes into a block from the allocator's stack. Rows
// that begin at term_limit or later go to late_terms.
static __forceinline void havok_solver_reserve_workspace(s_havok_solver_space_requirements const *sizes,
	long result_bytes, char *scratch_begin, char *&solver_bodies, char *&end, char *&block, char *&late_terms,
	char *&term_limit, char *&terms, char *&results, char *&operations)
{
	char *cursor = scratch_begin;

	for (;;)
	{
		solver_bodies = cursor;
		cursor += sizes->motion_state_bytes + k_solver_extra_body_bytes;
		terms = cursor;
		cursor += sizes->term_bytes;
		term_limit = cursor;
		for (;;)
		{
			results = cursor;
			cursor += result_bytes;
			operations = cursor;
			cursor += sizes->operation_bytes + k_havok_plain_operation_size;
			if (cursor <= end)
				return;

			// Not even the bodies fit.
			if (terms >= end)
				break;

			if (term_limit >= end)
			{
				// The rows begin here and go on in the block. A constraint may write maximum_term_bytes, so the last
				// one that starts here has to start that much before the end.
				long late_term_bytes = 2 * sizes->maximum_term_bytes + terms + sizes->term_bytes - end;
				long block_bytes = late_term_bytes + result_bytes + sizes->operation_bytes
					+ k_havok_plain_operation_size;
				block = havok_solver_stack_allocate(block_bytes);
				term_limit = end - sizes->maximum_term_bytes;
				end = block + block_bytes;
				late_terms = block;
				cursor = block;
				cursor += late_term_bytes;
			}
			else
			{
				// Only the impulses and the operations need the block.
				long block_bytes = result_bytes + sizes->operation_bytes + k_havok_plain_operation_size;
				block = havok_solver_stack_allocate(block_bytes);
				end = block + block_bytes;
				cursor = block;
			}
		}

		// Start again in a block that has room for everything.
		long block_bytes = cursor - scratch_begin;
		block = havok_solver_stack_allocate(block_bytes);
		end = block + block_bytes;
		cursor = block;
	}
}

// Solves the joints and contacts of an island and moves its bodies. islands holds its island_count bodies, field_58
// its field_5c joints and contacts, and simulation the record of the room that they need. step_50 is an
// s_havok_constraint_row_input: the times in it are set, and the two bodies are filled in here for each constraint.
// @retail 0x31c100
void __cdecl havok_island_solve_constraints(void *step_10, void *step_20, void *step_50, void *world_info,
	void *simulation, void *islands, long island_count, long field_58, long field_5c)
{
	s_havok_solver_space_requirements *sizes = (s_havok_solver_space_requirements *)simulation;
	long result_bytes = sizes->result_count;
	char *allocated = 0;
	char *overflow = 0;
	s_havok_solver_scratch_buffer *scratch = g_484b38;
	result_bytes = result_bytes * 4 + 8;
	scratch->active = 1;
	char *initial = scratch->data;
	char *end = initial + g_484b38->size;
	char *base;
	char *term_limit;
	char *terms;
	char *results;
	char *operations;
	havok_solver_reserve_workspace(sizes, result_bytes, initial, base, end, allocated, overflow, term_limit,
		terms, results, operations);
	s_havok_motion_output *zero = (s_havok_motion_output *)base;
	zero->kind = 2;
	zero->rows[2] = _mm_setzero_ps();
	zero->rows[0] = _mm_setzero_ps();
	zero->rows[1] = _mm_setzero_ps();
	zero->rows[3] = _mm_setzero_ps();
	zero->rows[4] = _mm_setzero_ps();
	_mm_store_ps(zero->rows[5].m128_f32, _mm_setzero_ps());
	void **entity = (void **)islands;
	void **entity_end = entity + island_count;
	zero->rows[6] = _mm_setzero_ps();
	char *body = base + 0x80;
	for (; entity < entity_end; ++entity)
	{
		c_havok_keyframed_motion *motion = havok_solver_get_entity_motion(*entity);
		long offset = body - base;
		if (motion->solver_body_offset != offset) motion->solver_body_offset = offset;
		body = motion->export_state((long)step_10, (long)world_info, (s_havok_motion_output *)body);
	}
	*body = 3;
	char *limit = term_limit;
	c_havok_constraint **constraint = (c_havok_constraint **)field_58;
	c_havok_constraint **constraint_end = constraint + field_5c;
	{
	s_havok_solver_output_cursors output;
	output.terms = (__m128 *)terms;
	output.operations = (unsigned long *)operations;
	for (; constraint < constraint_end; ++constraint)
	{
		void **pair = (void **)step_50;
		c_havok_keyframed_motion *second = havok_solver_get_entity_motion((*constraint)->body_b);
		pair[0] = base + havok_solver_get_entity_motion((*constraint)->body_a)->solver_body_offset;
		pair[1] = base + second->solver_body_offset;
		if ((char *)output.terms >= limit)
		{
			output.terms = (__m128 *)overflow;
			limit = (char *)0xffffffff;
		}
		(*constraint)->build((s_havok_solver_input *)step_50, (s_havok_solver_output *)&output);
	}
	*output.operations = 0x400;
	}
	for (long i = 0; i < sizes->result_count; ++i) ((float *)results)[i] = 0;
	long success = havok_solver_execute_constraints((s_havok_solver_step *)step_20,
		(unsigned char *)operations, (s_havok_solver_velocity_accumulator *)base, (float *)results);
	if (g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit)
	{
		char *record = g_havok_timing_buffer_cursor;
		*(char const **)record = g_havok_solver_jacobian_count_label;
		*(float *)(record + 4) = (float)sizes->result_count;
		g_havok_timing_buffer_cursor = record + 8;
	}
	if (success == 1)
	{
		float mode = *(float *)((char *)step_20 + 0x20);
		body = base + 0x80;
		for (entity = (void **)islands; entity < entity_end; ++entity)
			body = havok_solver_get_entity_motion(*entity)->integrate_output((s_havok_motion_step *)step_10,
				mode, (s_havok_motion_output *)body);
	}
	g_484b38->active = 0;
	if (allocated) g_havok_block_allocator->release_stack(allocated, (end - allocated + 15) & ~15);
}

// @flags /O2 /GL-
// Assemble solver workspace, export motions, build rows, solve and import.
#include "havok_motion_accessors.h"
#include "havok_constraint_types.h"
#include "havok_solver_rows.h"
#include <string.h>
#include "havok_stack_arrays.h"

struct s_havok_solver_step;
struct s_havok_solver_velocity_accumulator;
long __cdecl havok_solver_execute_constraints(s_havok_solver_step *, unsigned char *, s_havok_solver_velocity_accumulator *, float *);

struct s_havok_solver_scratch_buffer
{
	unsigned char unknown00[8];
	char *data;
	long size;
	unsigned char active;
};
s_havok_solver_scratch_buffer *g_484b38;
char g_havok_solver_jacobian_count_label[16] = "MiNumJacobians"; // verified at g_havok_solver_jacobian_count_label
extern char *g_havok_timing_buffer_cursor;
extern char *g_havok_timing_buffer_limit;

struct s_havok_solver_space_requirements
{
	unsigned char unknown00[8];
	long maximum_term_bytes, term_bytes, op_bytes, body_bytes, result_count;
};

static __forceinline c_havok_keyframed_motion *havok_solver_get_entity_motion(void const *entity)
{
	return *(c_havok_keyframed_motion *const *)((char const *)entity + 0x3c);
}

// a block of size bytes (rounded up to 16) from the top of the allocator's
// stack area, or from its overflow allocator when the area is too small
static __forceinline char *havok_solver_stack_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long rounded = (size + 15) & ~15;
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

// Lay the workspace out from the scratch buffer, moving to blocks from the
// allocator's stack until the terms, results and operations all fit.
static __forceinline void havok_solver_reserve_workspace(s_havok_solver_space_requirements const *sizes, long result_bytes,
	char *initial, char *&base, char *&end, char *&allocated, char *&overflow, char *&term_limit,
	char *&terms, char *&results, char *&operations)
{
	char *cursor = initial;
	for (;;)
	{
		base = cursor;
		cursor += sizes->body_bytes + 0x90;
		terms = cursor;
		cursor += sizes->term_bytes;
		term_limit = cursor;
		for (;;)
		{
			results = cursor;
			cursor += result_bytes;
			operations = cursor;
			cursor += sizes->op_bytes + 4;
			if (cursor <= end) return;
			if (terms >= end) break;
			if (term_limit >= end)
			{
				long spill = 2 * sizes->maximum_term_bytes + terms + sizes->term_bytes - end;
				long allocation_size = spill + result_bytes + sizes->op_bytes + 4;
				allocated = havok_solver_stack_allocate(allocation_size);
				term_limit = end - sizes->maximum_term_bytes;
				end = allocated + allocation_size;
				overflow = allocated;
				cursor = allocated;
				cursor += spill;
			}
			else
			{
				long allocation_size = result_bytes + sizes->op_bytes + 4;
				allocated = havok_solver_stack_allocate(allocation_size);
				end = allocated + allocation_size;
				cursor = allocated;
			}
		}
		long allocation_size = cursor - initial;
		allocated = havok_solver_stack_allocate(allocation_size);
		end = allocated + allocation_size;
		cursor = allocated;
	}
}

// The workspace is laid out with one cursor that is advanced past each part in turn
// (bodies, terms, results, operations) and replaced by the block the allocator returns.
// The allocator reads its free size after rounding the request, as retail does; that
// order decides which dead register the memory operands of the size arithmetic get.
// The mode for the last loop is a float argument; the first body's address is saved
// for the last loop. The zero motion's sixth row is stored through its float lanes:
// that store may overlap the rows written before it, which is why retail emits the
// first body's lea after the fifth row store rather than right after the entry test.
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

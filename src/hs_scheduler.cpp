// @flags /O2 /Ob1 /Gr
/* The scheduler attaches the script runtime to the current map and runs threads as they wake.
   hs_init creates the pools and calls hs_map_begin. Each tick, hs_scheduler_update runs the
   threads that are due. The AI resumes command scripts separately. At map end, hs_map_end
   detaches the scenario's records and stops the scheduler. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "hs_scheduler.h"
#include "hs_global_values.h"
#include "hs_script_execution.h"
#include "object_list_storage.h"
#include "record_pool.h"
#include "string_compare_ignore_case.h"
#include "script_object_list.h"
#include "hs_game_evaluators.h"
#include "hs_cast_table.h"

/* The scheduler stops all threads and releases only the scenario's global slots.
   The slots reserved for engine globals stay allocated across maps. */
// @retail 0x209290
void hs_scheduler_map_end(void)
{
	g_hs_threads->valid = false;
	s_record_pool_iterator iterator;
	iterator.data = g_hs_global_values;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		long global_value_index = iterator.datum_index;
		if ((global_value_index & k_record_pool_index_mask) >= k_hs_engine_global_count)
			record_pool_release(iterator.data, global_value_index);
	}
	g_hs_scheduler_active = false;
}

/* Runs an AI command thread if it is due and returns its status.
   A script function can hand control to the AI, for example after a move order. It then leaves the
   thread in k_hs_thread_sleep_command_script, and the AI's next call here resumes it immediately.
   A timed sleep must expire first.
   The result is 0 if the script finishes, 1 if it yields to the AI again, or 2 if the
   thread is not due or goes to sleep. */
// @retail 0x209580
short hs_thread_run_if_due(long thread_index)
{
	short result = _hs_command_sleeping;
	s_record_pool *threads = g_hs_threads;
	s_hs_thread *thread = (s_hs_thread *)(threads->data + (thread_index & k_record_pool_index_mask) * sizeof(s_hs_thread));

	if (thread->sleep_until == k_hs_thread_sleep_command_script)
	{
		thread->sleep_until = k_hs_run_immediately;
	}
	if (thread->sleep_until >= 0 && thread->sleep_until <= g_game_time_globals->game_time)
	{
		hs_thread_run(thread_index);
		result = _hs_command_finished;
		if (thread->sleep_until != k_hs_thread_finished)
		{
			// A yield returns control to the AI (1). Any other unfinished wait gives it sleeping (2).
			result = (thread->sleep_until != k_hs_thread_sleep_command_script) + (long)_hs_command_yielded;
		}
	}
	return result;
}

/* Returns the next occupied record's index or NONE at the end of the pool. The index includes
   the slot's salt, an identifier that changes when the slot is reused.
   Passing NONE starts the search at the first slot. Otherwise the search skips the given slot. */
PRIVATE inline long hs_data_iterate_next(s_record_pool *pool, long index)
{
	long next = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
	return data_datum_index(pool, record_pool_get_next_used_index(pool, next));
}

/* Runs the threads due on this tick, except for command scripts, which the AI runs on demand.
   The scheduler checks every wake time against the same tick. After the pass it frees object
   lists with a reference count of zero. */
// @retail 0x209310
void hs_scheduler_update(void)
{
	if (g_hs_scheduler_active)
	{
		long current_time = g_game_time_globals->game_time;
		s_record_pool *threads = g_hs_threads;
		long thread_index = hs_data_iterate_next(threads, NONE);
		do
		{
			if (thread_index == NONE)
				break;
			long absolute_index = thread_index & k_record_pool_index_mask;
			s_hs_thread *thread = (s_hs_thread *)(threads->data + absolute_index * sizeof(s_hs_thread));
			if (thread->type != _hs_thread_kind_command_script &&
				thread->sleep_until >= 0 && thread->sleep_until <= current_time)
			{
				hs_thread_run(thread_index);
				threads = g_hs_threads;
			}
			thread_index = data_datum_index(threads, record_pool_get_next_used_index(threads, absolute_index + 1));
		} while (g_hs_scheduler_active);
		object_lists_garbage_collect();
	}
}

/* Returns the first thread index for script_index, or NONE if no thread matches.
   Sleeping and finished threads both qualify. */
// @retail 0x209e70
long hs_thread_for_script(short script_index)
{
	s_record_pool *threads = g_hs_threads;
	for (long thread_index = hs_data_iterate_next(threads, NONE); thread_index != NONE;
		thread_index = hs_data_iterate_next(threads, thread_index))
	{
		s_hs_thread *thread = (s_hs_thread *)(threads->data + (thread_index & k_record_pool_index_mask) * sizeof(s_hs_thread));
		if (thread->script_index == script_index)
			return thread_index;
	}
	return NONE;
}

/* Returns the first thread index for the named script, or NONE if no name matches.
   The search ignores case and skips threads without a script. */
// @retail 0x209f00
long __stdcall hs_thread_for_script_name(char const *name)
{
	s_record_pool *threads = g_hs_threads;
	long thread_index = data_datum_index(threads, record_pool_get_next_used_index(threads, 0));
	while (thread_index != NONE)
	{
		s_hs_thread *thread = &((s_hs_thread *)threads->data)[thread_index & k_record_pool_index_mask];
		if (thread->script_index != NONE)
		{
			char const *script_name = g_scenario->scripts[thread->script_index].name;
			if (!string_compare_ignore_case(script_name, name))
				return thread_index;
			threads = g_hs_threads;
		}
		long next = thread_index == NONE ? 0 : (thread_index & k_record_pool_index_mask) + 1;
		thread_index = data_datum_index(threads, data_next_absolute_index_inlined(threads, next));
	}
	return NONE;
}

void hs_temporary_data_release(void);

/* Detaches the records from the pool and marks the pool invalid.
   The scenario owns the records, so their storage stays intact. */
PRIVATE __forceinline void hs_data_disconnect(s_record_pool *pool)
{
	if (!pool->is_disconnected)
	{
		pool->is_disconnected = true;
		pool->data = NULL;
		pool->valid = false;
	}
}

/* Shuts down the script runtime for the current map. It clears temporary nodes before
   detaching the scenario's storage. It then stops the scheduler and invalidates both
   object list pools. */
// @retail 0x20a7d0
void hs_map_end(void)
{
	hs_temporary_data_release();
	hs_data_disconnect(g_hs_expression_nodes);
	hs_scheduler_map_end();
	g_object_list_headers->valid = false;
	g_object_list_references->valid = false;
}

/* Frees temporary expression nodes even if the scheduler has stopped.
   If the scheduler is active, it first releases the threads that hs_start_expression_thread
   started and that are still pending. */
// @retail 0x20a850
void hs_temporary_data_release(void)
{
	if (g_hs_scheduler_active)
	{
		s_record_pool *threads = g_hs_threads;
		for (long thread_index = hs_data_iterate_next(threads, NONE); thread_index != NONE;
			thread_index = hs_data_iterate_next(threads, thread_index))
		{
			s_hs_thread *thread = (s_hs_thread *)(threads->data + (thread_index & k_record_pool_index_mask) * sizeof(s_hs_thread));
			if (thread->type == _hs_thread_kind_runtime_evaluate)
				record_pool_release(threads, thread_index);
		}
	}
	s_record_pool *expression_nodes = g_hs_expression_nodes;
	for (long node_index = hs_data_iterate_next(expression_nodes, NONE); node_index != NONE; )
	{
		s_hs_expression_node *node = (s_hs_expression_node *)(expression_nodes->data +
			(node_index & k_record_pool_index_mask) * sizeof(s_hs_expression_node));
		if (!(node->flags & _hs_expression_node_flag_permanent))
			record_pool_release(expression_nodes, node_index);
		long next = node_index == NONE ? 0 : (node_index & k_record_pool_index_mask) + 1;
		node_index = data_datum_index(expression_nodes, data_next_absolute_index_inlined(expression_nodes, next));
	}
}

extern long g_loaded_scenario_datum; /* NONE means no scenario is loaded. */

/* Sets up the script runtime for the map and starts the scheduler with empty object lists.
   The node pool uses the loaded scenario's own records. String binding turns source offsets
   into pointers to scenario strings. It skips this step if the scenario has no scripts
   and string_binding_skip_block_count is positive. The block contents are unknown. */
// @retail 0x20a750
void hs_map_begin(void)
{
	s_loaded_scenario *scenario = g_scenario;
	if (g_loaded_scenario_datum == NONE ? NULL : scenario)
	{
		if (g_hs_expression_nodes->is_disconnected)
			record_pool_adopt_records(g_hs_expression_nodes, scenario->expression_node_count,
				(byte *)scenario->expression_nodes);
		if (scenario->script_count || scenario->string_binding_skip_block_count <= 0)
			hs_bind_string_nodes();
	}
	g_object_list_headers->valid = true;
	record_pool_release_all(g_object_list_headers);
	g_object_list_references->valid = true;
	record_pool_release_all(g_object_list_references);
	hs_scheduler_map_begin();
}

/* Allocates the thread and global value pools and initializes the script type conversion table.
   The first global slots have fixed indices so every map can use the same engine globals. */
// @retail 0x208ff0
void hs_scheduler_init(void)
{
	g_hs_threads = data_new_inlined("hs thread", k_maximum_hs_threads, sizeof(s_hs_thread), 0, g_game_state_allocator);
	g_hs_global_values = data_new_inlined("hs globals", k_maximum_hs_globals,
		(long)sizeof(s_hs_global_value), 0, g_game_state_allocator);
	if (g_hs_threads && g_hs_global_values)
	{
		g_hs_global_values->valid = true;
		record_pool_release_all(g_hs_global_values);
		for (long global_index = 0; global_index < k_hs_engine_global_count; global_index++)
			record_pool_allocate_at_index(g_hs_global_values, global_index);
	}
	hs_cast_table_initialize();
}

/* Creates a pool without records. The map supplies them later.
   The header shares an allocation with a bitmap of occupied slots,
   one bit per slot rounded up to whole 32-bit words. */
PRIVATE inline s_record_pool *hs_data_new_unattached(char const *name, long count, long record_size,
	c_data_allocator *allocator)
{
	long bitmap_size = ((count + k_record_pool_bit_mask) >> k_record_pool_word_shift) * sizeof(dword);
	s_record_pool *pool = (s_record_pool *)allocator->allocate(sizeof(s_record_pool) + bitmap_size);
	if (pool)
		data_array_construct(pool, name, count, record_size, 0, allocator, (dword *)(pool + 1));
	return pool;
}

/* The script system creates its pools once and immediately sets up the current map. */
// @retail 0x20a700
void hs_init(void)
{
	g_hs_expression_nodes = hs_data_new_unattached("script node", k_maximum_hs_expression_nodes,
		sizeof(s_hs_expression_node), g_memory_virtual_allocator);
	object_list_allocate_pools();
	hs_scheduler_init();
	hs_map_begin();
}

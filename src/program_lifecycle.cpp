// @flags /O2 /Ob1 /arch:SSE /Gr

#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include "static_memory_pool_state.h"
#include "xmemalloc_overrides.h"
#include "saved_preferences.h"
#include "font_table_startup.h"
#include "map_cache_startup.h"
#include "animation_cache.h"
#include "game_state_memory.h"
#include "render_device.h"
#include "input_gamepads.h"
#include "sound_playback.h"
#include "game_state_cache.h"
#include "font_character_loading.h"
#include "main_run_and_shut_down.h"
#include "program_lifecycle.h"

#include "async.h"
#include <float.h>
#include "game_startup.h"

/* program_run reserves physical memory, starts the game, runs the main loop and releases
   the reservation. program_initialize and program_dispose manage the devices and caches. */

enum
{
	k_static_memory_pool_size = 0x23000
};

/* Base virtual address of the game's physical memory range (0x61000 with the high bit set). */
#define k_physical_memory_virtual_base 0x80061000

// Sets up the game's memory, caches and devices. The demo launch check always returns true.
// Without a render device, returns false before starting input and sound.
// @retail 0x12000
bool program_initialize()
{
	bool result = false;
	XMountSecondaryUtilityDrive();
	g_static_memory_pool.base = (dword)VirtualAlloc(0, k_static_memory_pool_size, MEM_COMMIT, PAGE_READWRITE);
	g_static_memory_pool.size = 0;
	if (launch_data_check_demo())
	{
		_control87(k_game_x87_control, k_game_x87_control_mask);
		async_queue_start();
		global_preferences_initialize();
		fonts_initialize();
		cache_files_reset_and_open();
		animation_cache_initialize();
		game_state_allocate_storage();
		render_device_initialize();
		if (g_render_device)
		{
			input_open_devices();
			sound_system_initialize();
			result = true;
		}
	}
	return result;
}

#include "game_state_globals_block.h"
#include "font_loading_storage.h"
#if GAME_BUILD
/* The job queue's thread, two locks and semaphore are fields of async_globals (async.h). As separate globals
   they would be second copies that nothing sets. The other build has them to match the original's code. */
#define g_async_worker_handle async_globals.thread
#define g_async_unused_task_lock async_globals.free_list_mutex
#define g_async_queued_task_lock async_globals.work_list_mutex
#define g_async_work_semaphore async_globals.work_semaphore
#else
HANDLE g_async_worker_handle, g_async_unused_task_lock, g_async_queued_task_lock, g_async_work_semaphore;
#endif

// Shuts down sound, rendering and the caches, closes the job thread handles and frees the pool.
// @retail 0x12080
void program_dispose()
{
	if (g_game_state_globals.state.initialized)
	{
		g_game_state_cache_allocation_attempted = false;
		game_state_cache_files_close();
		memset(&g_game_state_globals.state, 0, sizeof(g_game_state_globals.state));
	}
	sound_system_dispose();
	input_close_all();
	render_device_dispose();
	animation_cache_dispose();
	font_cache_pixels_dispose();
	font_cache_dispose();
	memset(&g_font_loading_storage.entries, 0, sizeof(g_font_loading_storage.entries));
	CloseHandle(g_async_worker_handle);
	CloseHandle(g_async_work_semaphore);
	CloseHandle(g_async_queued_task_lock);
	CloseHandle(g_async_unused_task_lock);
	if (g_static_memory_pool.base)
	{
		VirtualFree((void *)g_static_memory_pool.base, 0, MEM_RELEASE);
		memset(&g_static_memory_pool, 0, sizeof(g_static_memory_pool));
	}
}

#include "physical_memory_bounds.h"
extern "C" void __stdcall MmFreeContiguousMemory(void *base);

#include "physical_memory_stages.h"

// Reserves physical memory, initializes the game, runs the main loop and shuts down the game.
// If initialization fails, skips the main loop and device shutdown but still releases the memory.
// @retail 0x12190
void program_run()
{
	render_device_show_blank_frame();
	physical_memory_reserve_game_range();
	int depth = g_physical_memory_stages.heap_depth;
	long next_depth = depth + 1;
	g_physical_memory_stages.stage_bottoms[depth + 1] = g_physical_memory_stages.stage_bottoms[depth];
	// Reload heap_depth to match the original's code.
	long reloaded_depth = *(long const *)&g_physical_memory_stages.heap_depth;
	g_physical_memory_stages.stage_tops[reloaded_depth + 1] = g_physical_memory_stages.stage_tops[reloaded_depth];
	g_physical_memory_stages.heap_depth = next_depth;
	if (program_initialize())
	{
		main_loop_run_until_exit();
		program_dispose();
	}
	memset(&g_physical_memory_stages.heap_depth, 0, sizeof(g_physical_memory_stages));
	MmFreeContiguousMemory((void *)k_physical_memory_virtual_base);
	__assume(0);
}

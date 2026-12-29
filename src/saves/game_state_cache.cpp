// @flags /O2 /Gr
/* The memory of the game state and its two saved copies in cache files. A copy is written in the background
   from memory borrowed from the texture cache; when none is free, the game waits for the write instead. */

#include "base_definitions.h"
#include "async.h"
#include "async_file_tasks.h"
#include "async_write.h"
#include "physical_memory_stages.h"
#include "game_state_cache.h"
#include <xtl.h>
#include <string.h>
#include "version_compatibility.h"
#include "string_format.h"
#include "texture_cache_bitmaps.h"
#include "sound_playback.h"

enum
{
	k_checkpoint_path_capacity = 200,
	// Reserve this much on disk. Reads and writes transfer only the CPU and video blocks.
	k_checkpoint_file_size = 0x40b000,

	// places in the queue of file work, where the higher number goes first
	k_checkpoint_background_priority = 2,
	k_checkpoint_direct_priority = 3
};

char const *g_game_state_cache_path_format = g_game_state_cache_path_template;

bool g_game_state_cache_allocation_attempted;
s_game_state_cache g_game_state_cache;

// Allocates the game state as one block, cpu_size bytes followed by gpu_size bytes, and returns its address.
// Sets the allocation flag even if allocation fails.
// @retail 0x214f10
void *game_state_cache_allocate(long cpu_size, long gpu_size)
{
	long size = cpu_size + gpu_size;
	void *memory = physical_memory_malloc_fixed(size, PAGE_READWRITE);

	g_game_state_cache.memory = (dword)memory;
	g_game_state_cache.size = size;
	g_game_state_cache_allocation_attempted = true;
	return memory;
}

// Tries to open or create both checkpoint files and resize each one.
// Sets files_open_attempted even if an open or resize fails.
// @retail 0x214f80
void game_state_cache_files_open(void)
{
	for (short slot = 0; slot < k_checkpoint_slot_count; slot++)
	{
		char path[k_checkpoint_path_capacity];
		bool volatile done;
		/* volatile because the thread that does the file work stores the result of the resize here */
		bool volatile success;

		string_format_bounded(path, sizeof(path), g_game_state_cache_path_format, slot);
		async_open_queue_task(path, _async_file_access_read | _async_file_access_write, _async_file_open_or_create,
			0, _async_category_saved_state, k_async_priority_waited_for, &g_game_state_cache.files[slot], &done);
		async_wait_until_done(&done, false);
		success = (long)(g_game_state_cache.files[slot].handle != INVALID_HANDLE_VALUE);
		if (success)
		{
			async_resize_queue_task(g_game_state_cache.files[slot], k_checkpoint_file_size,
				_async_category_saved_state, k_async_priority_waited_for, (bool *)&success, &done);
			async_wait_until_done(&done, false);
		}
	}
	g_game_state_cache.files_open_attempted = true;
}

// Closes both checkpoint files.
// Waits for each file to close before requesting the next close, yielding while it waits.
// @retail 0x2150f0
void game_state_cache_files_close(void)
{
	for (short slot = 0; slot < k_checkpoint_slot_count; slot++)
	{
		bool volatile done;

		async_close_queue_task(g_game_state_cache.files[slot], _async_category_saved_state, k_async_priority_waited_for, &done);
		if (!done)
		{
			while (!done)
			{
				SwitchToThread();
			}
		}
	}
	g_game_state_cache.files_open_attempted = false;
}

/* Ends a background write: notes whether all of it was written and gives the borrowed memory back. */
static __forceinline void game_state_cache_write_finish(void)
{
	g_game_state_cache.slot_valid[g_game_state_cache.slot] = g_game_state_cache.bytes_written == g_game_state_cache.size;
	texture_cache_take_back_block(g_game_state_cache.borrowed_memory);
	g_game_state_cache.borrowed_memory = 0;
}

// Returns the borrowed memory to the texture cache if the background write is complete.
// The texture cache calls this during an update. It does not wait.
// @retail 0x215140
void __stdcall game_state_cache_borrowed_memory_update(void *address, long user_data)
{
	if (g_game_state_cache.write_done)
	{
		game_state_cache_write_finish();
	}
}

// Waits for the background write to finish and returns the borrowed memory to the texture cache.
// The texture cache calls this to reclaim the block. The checkpoint code also calls it before
// the next read or write.
// @retail 0x215180
void __stdcall game_state_cache_borrowed_memory_release(void *address, long user_data)
{
	while (g_game_state_cache.borrowed_memory)
	{
		if (g_game_state_cache.write_done)
		{
			game_state_cache_write_finish();
		}
		else
		{
			SwitchToThread();
		}
	}
}

// Writes the game state to the slot's cache file. With memory borrowed from the texture cache, it writes
// a copy in the background. Otherwise it waits for the live state to be written and keeps sound playing.
// Only a complete write makes the slot valid.
// @retail 0x2151f0
void game_state_cache_write(short slot)
{
	void const *source;
	long priority;

	if (g_game_state_cache.borrowed_memory)
	{
		game_state_cache_borrowed_memory_release((void *)g_game_state_cache.borrowed_memory, 0);
	}
	g_game_state_cache.slot_valid[slot] = false;
	// The texture cache takes the addresses of its two callbacks as numbers.
	g_game_state_cache.borrowed_memory = texture_cache_borrow_memory_with_timeout(
		_texture_loan_try_once, g_game_state_cache.size, 0,
		(long)game_state_cache_borrowed_memory_update, (long)game_state_cache_borrowed_memory_release);
	g_game_state_cache.slot = slot;
	source = (void const *)g_game_state_cache.memory;
	priority = k_checkpoint_direct_priority;
	if (g_game_state_cache.borrowed_memory)
	{
		memcpy((void *)g_game_state_cache.borrowed_memory, (void const *)g_game_state_cache.memory, g_game_state_cache.size);
		source = (void const *)g_game_state_cache.borrowed_memory;
		priority = k_checkpoint_background_priority;
	}
	async_write_queue_task_no_flush(g_game_state_cache.files[slot], source, g_game_state_cache.size, 0,
		_async_category_saved_state, priority, &g_game_state_cache.bytes_written, &g_game_state_cache.write_done);
	if (!g_game_state_cache.borrowed_memory)
	{
		if (!g_game_state_cache.write_done)
		{
			while (!g_game_state_cache.write_done)
			{
				SwitchToThread();
				sound_system_update_while_waiting();
			}
		}
		g_game_state_cache.slot_valid[slot] = g_game_state_cache.bytes_written == g_game_state_cache.size;
	}
}

// Reads the checkpoint and returns true if the slot is marked valid and the byte count equals
// the full state size. Waits for the read. An invalid slot or a short read gives false.
// It reads into the live game state, and a failed first seek leaves its byte count uninitialized. The PC version
// reads with game_state_read_back.h instead.
// @retail 0x2152e0
bool game_state_cache_read(short slot)
{
	bool result = false;

	if (g_game_state_cache.borrowed_memory)
	{
		game_state_cache_borrowed_memory_release((void *)g_game_state_cache.borrowed_memory, 0);
	}
	if (g_game_state_cache.slot_valid[slot])
	{
		dword bytes_read;
		bool volatile done;

		async_read_queue_task(g_game_state_cache.files[slot], (void *)g_game_state_cache.memory, g_game_state_cache.size, 0,
			_async_category_saved_state, k_async_priority_waited_for, &bytes_read, &done);
		if (!done)
		{
			while (!done)
			{
				SwitchToThread();
			}
		}
		result = bytes_read == g_game_state_cache.size;
	}
	return result;
}

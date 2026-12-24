// @flags /O2 /Gr
/* The memory of the game state and its two saved copies in cache files. A copy is written in the background
   from memory borrowed from the texture cache; when none is free, the game waits for the write instead. */

#include "base_definitions.h"
#include "async.h"
#include "async_write.h"
#include "physical_memory_stages.h"
#include "game_state_memory.h"
#include "game_state_cache.h"
#include <xtl.h>
#include <string.h>

extern char const g_game_state_cache_path_template[];

char *string_format_bounded(char *buffer, long size, const char *format, ...);
long texture_cache_borrow_memory_with_timeout(long type, long size, long user_data, long update, long release);
void texture_cache_take_back_block(long address);
void sound_system_update_while_waiting(void);

/* the path of a cache file, with the number of its slot */
char const *g_game_state_cache_path_format = g_game_state_cache_path_template;

bool g_game_state_cache_allocated;
s_game_state_cache g_game_state_cache;

// Allocates the game state as one block: cpu_size bytes followed by gpu_size bytes.
// @retail 0x214f10
void *game_state_cache_allocate(long cpu_size, long gpu_size)
{
	long size = cpu_size + gpu_size;
	void *memory = physical_memory_malloc_fixed(size, PAGE_READWRITE);

	g_game_state_cache.memory = (dword)memory;
	g_game_state_cache.size = size;
	g_game_state_cache_allocated = true;
	return memory;
}

// Tries to open or create both cache files and resize each to 0x40b000 bytes for a 0x3fe000-byte state.
// Sets files_open even if an open or resize fails.
// @retail 0x214f80
void game_state_cache_files_open(void)
{
	for (short i = 0; i < 2; i++)
	{
		char path[200];
		bool volatile done;
		/* volatile because the thread that does the file work stores the result of the resize here */
		bool volatile success;

		string_format_bounded(path, sizeof(path), g_game_state_cache_path_format, i);
		async_open_queue_task(path, 3, 3, 0, 8, 6, &g_game_state_cache.files[i], &done);
		async_wait_until_done(&done, false);
		success = (long)(g_game_state_cache.files[i].handle != INVALID_HANDLE_VALUE);
		if (success)
		{
			async_resize_queue_task(g_game_state_cache.files[i], 0x40b000, 8, 6, (bool *)&success, &done);
			async_wait_until_done(&done, false);
		}
	}
	g_game_state_cache.files_open = true;
}

// Waits for each file to close before requesting the next close, yielding while it waits.
// @retail 0x2150f0
void game_state_cache_files_close(void)
{
	for (short i = 0; i < 2; i++)
	{
		bool volatile done;

		async_close_queue_task(g_game_state_cache.files[i], 8, 6, &done);
		if (!done)
		{
			while (!done)
			{
				SwitchToThread();
			}
		}
	}
	g_game_state_cache.files_open = false;
}

/* Ends a background write: notes whether all of it was written and gives the borrowed memory back. */
static __forceinline void game_state_cache_write_finish(void)
{
	g_game_state_cache.slot_valid[g_game_state_cache.slot] = g_game_state_cache.bytes_written == g_game_state_cache.size;
	texture_cache_take_back_block(g_game_state_cache.lock);
	g_game_state_cache.lock = 0;
}

// The texture cache's update callback for the borrowed memory: gives it back once the write is done.
// @retail 0x215140
void __stdcall game_state_cache_lock_update(void *address, long user_data)
{
	if (g_game_state_cache.write_done)
	{
		game_state_cache_write_finish();
	}
}

// The texture cache's release callback for the borrowed memory: waits until the write is done, then gives it
// back. Also called here to finish a write before the next read or write.
// @retail 0x215180
void __stdcall game_state_cache_lock_release(void *address, long user_data)
{
	while (g_game_state_cache.lock)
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

// Writes the game state to the cache file of a slot. With memory borrowed from the texture cache it writes a
// copy in the background, at a lower priority. Without it writes the game state itself and waits, keeping the
// sound going. The slot is not valid until all of it is written.
// @retail 0x2151f0
void game_state_cache_write(short slot)
{
	void const *source;
	long priority;

	if (g_game_state_cache.lock)
	{
		game_state_cache_lock_release((void *)g_game_state_cache.lock, 0);
	}
	g_game_state_cache.slot_valid[slot] = false;
	g_game_state_cache.lock = texture_cache_borrow_memory_with_timeout(0, g_game_state_cache.size, 0, (long)game_state_cache_lock_update, (long)game_state_cache_lock_release);
	g_game_state_cache.slot = slot;
	source = (void const *)g_game_state_cache.memory;
	priority = 3;
	if (g_game_state_cache.lock)
	{
		memcpy((void *)g_game_state_cache.lock, (void const *)g_game_state_cache.memory, g_game_state_cache.size);
		source = (void const *)g_game_state_cache.lock;
		priority = 2;
	}
	function_1a1050_no_flush(g_game_state_cache.files[slot], source, g_game_state_cache.size, 0, 8, priority, &g_game_state_cache.bytes_written, &g_game_state_cache.write_done);
	if (!g_game_state_cache.lock)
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

// Reads the game state back from the cache file of a slot and waits for it. False when the slot holds no
// complete copy or the read comes back short.
// @retail 0x2152e0
bool game_state_cache_read(short slot)
{
	bool result = false;

	if (g_game_state_cache.lock)
	{
		game_state_cache_lock_release((void *)g_game_state_cache.lock, 0);
	}
	if (g_game_state_cache.slot_valid[slot])
	{
		dword bytes_read;
		bool volatile done;

		async_read_queue_task(g_game_state_cache.files[slot], (void *)g_game_state_cache.memory, g_game_state_cache.size, 0, 8, 6, &bytes_read, &done);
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

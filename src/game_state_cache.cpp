// @flags /O2 /Gr
/* GAME_STATE_CACHE.CPP: the game state's memory and its two copies on the
   utility drive: game_state_memory.cpp allocates the memory here, and saves it to
   (and reads it back from) the cache file of one of two slots, through a
   block of the texture cache when one is free. Decompiled by lane L for
   game_state_memory.cpp (0x123b30..0x123e20). */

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

/* the name of a slot's cache file */
char const *g_game_state_cache_path_format = g_game_state_cache_path_template;

bool g_game_state_cache_allocated;
s_game_state_cache g_game_state_cache;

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

// @retail 0x214f80
void game_state_cache_files_open(void)
{
	for (short i = 0; i < 2; i++)
	{
		char path[200];
		bool volatile done;
		/* the read's result is written by the worker thread, so retail keeps
		   the flag in memory: it stores the handle test and reads the byte
		   back before branching on it */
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

/* the write from the texture cache block has finished: give the block back */
static __forceinline void game_state_cache_write_finish(void)
{
	g_game_state_cache.slot_valid[g_game_state_cache.slot] = g_game_state_cache.bytes_written == g_game_state_cache.size;
	texture_cache_take_back_block(g_game_state_cache.lock);
	g_game_state_cache.lock = 0;
}

// @retail 0x215140
void __stdcall game_state_cache_lock_update(void *address, long user_data)
{
	if (g_game_state_cache.write_done)
	{
		game_state_cache_write_finish();
	}
}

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

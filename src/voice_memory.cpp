// @flags /O2 /Gr
/* Selects the voice mode when the game changes memory stages. A stage is a share of physical memory for one
   kind of game, freed as a whole when the stage ends. Full voice chat reserves a pool in physical memory and
   starts the voice engine if needed. */

#include "base_definitions.h"
#include "loop_allocator.h"
#include "network_voice.h"
#include "physical_memory_stages.h"
#include <string.h>
#include "game_memory_stage_callbacks.h"

enum { k_voice_pool_size = 0x78000 };

c_physical_memory_source g_voice_physical_memory_source;

// Takes the memory from the current stage. It is given back when the stage ends.
// @retail 0x531b0
void *c_physical_memory_source::allocate(long size)
{
	return physical_memory_malloc_fixed(size, PAGE_READWRITE);
}

// Selects the voice mode for the memory stage and sets up the pool and engine for full voice chat.
// The shared stage gets full chat. A local campaign gets voice mail only when online and no voice otherwise.
// Chat assumes its pool allocation succeeds. Failed engine creation can still leave the initialized flag set.
// @retail 0x53310
void __stdcall voice_memory_initialize(long stage)
{
	long voice_type;
	long pool_size = 0;
	long pool_mode = _voice_pool_none;
	c_memory_source *source = &g_voice_physical_memory_source;
	s_loop_allocator *loop;

	if (stage > _game_memory_stage_shared)
	{
		// The comparison gives _voice_pool_mail or _voice_pool_none.
		voice_type = (stage <= _game_memory_stage_online_cooperative_campaign);
	}
	else
	{
		voice_type = _voice_pool_chat;
	}

	switch (voice_type)
	{
	case _voice_pool_mail:
		pool_mode = _voice_pool_mail;
		break;
	case _voice_pool_chat:
		pool_size = k_voice_pool_size;
		pool_mode = _voice_pool_chat;
		break;
	}

	g_voice_globals.stage_pool_mode = voice_type;
	g_voice_globals.pool_mode = pool_mode;

	if (voice_type == _voice_pool_chat)
	{
		loop = (s_loop_allocator *)source->allocate(pool_size + k_loop_allocator_overhead);
		if (loop)
		{
			loop_allocator_initialize(loop, pool_size, "voice pool", source);
		}
		g_voice_globals.chat_pool = loop;
		g_voice_globals.chat_pool->disables_compaction = 1;
		g_voice_globals.chat_pool->reuses_gaps = 1;
		g_voice_globals.chat_pool->voice_pool_flag = 1;

		if (!g_voice_xhv.initialized)
		{
			g_voice_xhv.engine = 0;
			g_voice_xhv.mode = pool_mode;
			voice_xhv_reset_masks(&g_voice_xhv);
			voice_xhv_reset_port_modes(&g_voice_xhv);
			g_voice_xhv.initialized = voice_xhv_create(&g_voice_xhv);
		}
	}
}

// Clears the pool's header and gives its storage back to its memory source. The physical source does
// nothing on release, so the pages stay allocated until the stage ends.
// This is loop_allocator_destroy written out, to match the original's code.
PRIVATE __forceinline void voice_pool_release(s_loop_allocator *pool)
{
	c_memory_source *memory_source = pool->source;
	memset(pool, 0, sizeof(*pool));
	memory_source->release(pool);
}

// Shuts down the voice engine and releases the voice pool when the memory stage ends.
// Stages without a pool leave the engine alone.
// @retail 0x533e0
void voice_memory_dispose(void)
{
	if (g_voice_globals.chat_pool)
	{
		voice_xhv_dispose(&g_voice_xhv);
		voice_pool_release(g_voice_globals.chat_pool);
		g_voice_globals.chat_pool = 0;
	}
}

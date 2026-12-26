// @flags /O2 /Gr
/* Selects the voice mode when the game changes memory stages. Full voice chat reserves a pool in physical
   memory and starts the voice engine if needed. */

#include "base_definitions.h"
#include "loop_allocator.h"
#include "network_voice.h"
#include "physical_memory_stages.h"
#include <string.h>
#include "record_pool.h"
#include "game_memory_stage_callbacks.h"

enum
{
	k_voice_pool_size = 0x78000,
	k_loop_allocator_overhead = 0x50        /* loop_allocator_create */
};

c_physical_memory_source g_voice_physical_memory_source;

// Takes the memory from the current stage. It is given back when the stage ends.
// @retail 0x531b0
void *c_physical_memory_source::allocate(long size)
{
	return physical_memory_malloc_fixed(size, PAGE_READWRITE);
}

// Picks what voice is used for in a memory stage: nothing in a campaign without the online service, voice mail
// only in one with it, and the full voice chat otherwise. Voice chat also gets a pool and the voice engine. The
// code goes on as if the allocation of the pool could not fail.
// @retail 0x53310
void __stdcall voice_memory_initialize(long stage)
{
	long type;
	long size = 0;
	long mode = _voice_pool_none;
	c_memory_source *source = &g_voice_physical_memory_source;
	s_loop_allocator *loop;

	if (stage > _game_memory_stage_shared)
	{
		type = (stage <= _game_memory_stage_online_cooperative_campaign);	/* _voice_pool_mail or none */
	}
	else
	{
		type = _voice_pool_chat;
	}

	switch (type)
	{
	case _voice_pool_mail:
		mode = _voice_pool_mail;
		break;
	case _voice_pool_chat:
		size = k_voice_pool_size;
		mode = _voice_pool_chat;
		break;
	}

	g_voice_globals.type = type;
	g_voice_globals.pool_mode = mode;

	if (type == _voice_pool_chat)
	{
		loop = (s_loop_allocator *)source->allocate(size + k_loop_allocator_overhead);
		if (loop)
		{
			loop_allocator_initialize(loop, size, "voice pool", source);
		}
		g_voice_globals.pool = loop;
		g_voice_globals.pool->disables_compaction = 1;
		g_voice_globals.pool->reuses_gaps = 1;
		g_voice_globals.pool->field3e = 1;

		if (!g_voice_xhv.initialized)
		{
			g_voice_xhv.engine = 0;
			g_voice_xhv.mode = mode;
			voice_xhv_reset_masks(&g_voice_xhv);
			voice_xhv_reset_port_modes(&g_voice_xhv);
			g_voice_xhv.initialized = voice_xhv_create(&g_voice_xhv);
		}
	}
}

// Clears the pool header. The physical memory source leaves the pages allocated until the stage ends.
PRIVATE __forceinline void voice_pool_release(s_loop_allocator *pool)
{
 c_memory_source *memory_source = pool->source;
 memset(pool, 0, sizeof(*pool));
 memory_source->release(pool);
}

// Only stages with a voice pool shut down the engine here.
// @retail 0x533e0
void voice_memory_dispose(void)
{
	if (g_voice_globals.pool)
	{
		voice_xhv_dispose(&g_voice_xhv);
		voice_pool_release(g_voice_globals.pool);
		g_voice_globals.pool = 0;
	}
}
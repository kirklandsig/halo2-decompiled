// @flags /O2 /Gr
/* Selects the voice mode when the game changes memory stages. Full voice chat reserves a pool in physical
   memory and starts the voice engine if needed. */

#include "base_definitions.h"
#include "loop_allocator.h"
#include "network_voice.h"
#include "physical_memory_stages.h"
#include <string.h>

c_physical_memory_source g_voice_physical_memory_source;

// Takes the memory from the current stage. It is given back when the stage ends.
// @retail 0x531b0
void *c_physical_memory_source::allocate(long size)
{
	return physical_memory_malloc_fixed(size, PAGE_READWRITE);
}

void voice_xhv_reset_masks(c_voice_xhv *xhv);
void voice_xhv_reset_port_modes(c_voice_xhv *xhv);
bool voice_xhv_create(c_voice_xhv *xhv);
void voice_xhv_dispose(c_voice_xhv *xhv);

// Picks the voice mode of a game stage: none for an offline campaign (stages 4 and 5), voice mail only for a
// campaign while online (2 and 3), and the full voice chat otherwise (1). The full mode also gets a pool of
// 480 KB and the voice engine. The code goes on as if the allocation of the pool could not fail.
// @retail 0x53310
void __stdcall voice_memory_initialize(long stage)
{
	long type;
	long size = 0;
	long mode = 0;
	c_memory_source *source = &g_voice_physical_memory_source;
	s_loop_allocator *loop;

	if (stage > 1)
	{
		type = (stage <= 3);
	}
	else
	{
		type = 2;
	}

	switch (type)
	{
	case 1:
		mode = 1;
		break;
	case 2:
		size = 0x78000;
		mode = 2;
		break;
	}

	g_voice_globals.type = type;
	g_voice_globals.pool_mode = mode;

	if (type == 2)
	{
		loop = (s_loop_allocator *)source->allocate(size + 0x50);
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
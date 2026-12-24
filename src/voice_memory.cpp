// @flags /O2 /Gr
#include "base_definitions.h"
#include "loop_allocator.h"
#include "network_voice.h"
#include "physical_memory_stages.h"
#include <string.h>

c_physical_memory_source g_voice_physical_memory_source;

// @retail 0x531b0
void *c_physical_memory_source::allocate(long size)
{
	return physical_memory_malloc_fixed(size, PAGE_READWRITE);
}

void voice_xhv_reset_masks(c_voice_xhv *xhv);
void voice_xhv_reset_port_modes(c_voice_xhv *xhv);
bool voice_xhv_create(c_voice_xhv *xhv);
void voice_xhv_dispose(c_voice_xhv *xhv);

// Picks the voice mode of a game stage and, when voice is fully used, creates its pool and engine.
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

PRIVATE __forceinline void voice_pool_release(s_loop_allocator *arg_0)
{
 c_memory_source *local_0 = arg_0->source;
 memset(arg_0, 0, sizeof(*arg_0));
 local_0->release(arg_0);
}

// Disposes the voice engine and releases the voice pool.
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
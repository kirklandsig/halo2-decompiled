// @flags /O2 /Gr
#include "base_definitions.h"
#include "loop_allocator.h"
#include "network_voice.h"
#include "physical_memory_stages.h"
#include <string.h>

c_physical_memory_source g_476fbc;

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
	c_memory_source *source = &g_476fbc;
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

	g_4c9878.type = type;
	g_4c9878.pool_mode = mode;

	if (type == 2)
	{
		loop = (s_loop_allocator *)source->allocate(size + 0x50);
		if (loop)
		{
			loop_allocator_initialize(loop, size, "voice pool", source);
		}
		g_4c9878.pool = loop;
		g_4c9878.pool->field3c = 1;
		g_4c9878.pool->field3d = 1;
		g_4c9878.pool->field3e = 1;

		if (!g_476fc8.initialized)
		{
			g_476fc8.engine = 0;
			g_476fc8.mode = mode;
			voice_xhv_reset_masks(&g_476fc8);
			voice_xhv_reset_port_modes(&g_476fc8);
			g_476fc8.initialized = voice_xhv_create(&g_476fc8);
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
	if (g_4c9878.pool)
	{
		voice_xhv_dispose(&g_476fc8);
		voice_pool_release(g_4c9878.pool);
		g_4c9878.pool = 0;
	}
}
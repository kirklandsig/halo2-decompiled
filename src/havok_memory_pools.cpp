// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_146A20.CPP: the memory Havok allocates from. One block of virtual
   memory (g_479888) holds the allocators, built in place: a fixed buffer, a
   Havok pool, and two fixed buffers made when the pool runs short, one in
   the ai's scratch buffers (g_47989c) and one in physical memory
   (g_4798a0). The game's own c_havok_abstract_allocator (vtable 0x45378c, 0x147110 and on)
   allocates from them. */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_146a20.h"
#include "game_havok_memory.h"
#include "physical_memory.h"
#include "unknown_223b60.h"
/* retail has the texture cache's update in place in 0x146e30's retry loop */
#include "texture_cache_update.h"
#define PHYSICAL_MEMORY_UPDATE texture_cache_update_inlined
#include "unknown_080e10.h"
#include <xtl.h>
#include <new.h>

/* the texture cache's physical memory (unknown_12c0d0.cpp) */
extern s_physical_object *g_4e6464;

long __stdcall function_12d2f0(long a, long b, long c, long d);
void function_12c600(void);
void function_12d520(long a);
double timing_ticks_to_seconds(__int64 ticks);

/* the havok system (unknown_1c25a0.cpp and later) */
void function_1c27a0(void);
void function_1c2690(void);
void __stdcall function_1c4590(long unknown);
bool function_1c4040(long attempt, bool active, bool any_object, bool even_if_unknown, long excluded_component_index);

/* the block the allocators live in (unknown_1c25a0.cpp) */
extern void *g_479888;

/* the ai's scratch buffers (ai.cpp) */
extern byte *g_510c44;
extern bool g_510c48;

/* the fixed buffer in physical memory (unknown_147090.cpp) */
extern c_havok_fixed_memory *g_4798a0;

#define HAVOK_SCRATCH_MEMORY_SIZE 0x452e8

/* destroys an allocator built in place and clears its pointer */
static inline void havok_allocator_dispose(c_havok_abstract_allocator **allocator)
{
	(*allocator)->~c_havok_abstract_allocator();
	*allocator = NULL;
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

void function_146b80(void);
void function_146da0(void);
void function_146de0(void);
long function_146fd0(void);

bool g_479880;
long g_479884 = NONE;
long g_47988c;
long g_479890;
c_havok_abstract_allocator *g_479894;
c_havok_abstract_allocator *g_479898;

// The singleton installs its first stack page before the service walker runs.
c_game_havok_memory::c_game_havok_memory()
{
	function_2d6fc0(stack_storage, sizeof(stack_storage));
}

c_game_havok_memory g_4798b0;

/* the reference count of the game's Havok allocator g_4798b0: its field at +4, after its
   table pointer (verified at 0x4798b0: 0x45378c, then 1), which 0x146a20 increments at 0x146a97 */
#define g_4798b4 (*(long *)((byte *)&g_4798b0 + 4))
bool g_47f05a;
bool g_47f05b;

// Matches retail. The start-up allocator's memory lies right behind its header and is built in place there; that is why
// this construction alone keeps the abstract allocator's table store (0x146a49).
// @retail 0x146a20
void function_146a20(void)
{
	g_479884 = NONE;
	g_479890 = 1;
	g_479880 = true;
	g_479894 = new (g_479888) c_havok_fixed_memory(sizeof(s_havok_fixed_storage));
	g_479898 = new ((byte *)g_479888 + 0x15040) c_havok_page_pool_allocator;
	g_4798b4++;
}


// @retail 0x146ac0
void function_146ac0(void)
{
	if (g_47989c)
	{
		function_146de0();
	}
	if (g_4798a0)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_4798a0);
		function_12d520(g_47988c);
		g_47988c = 0;
	}
	havok_allocator_dispose(&g_479894);
	havok_allocator_dispose(&g_479898);
	g_479890 = 0;
	g_479880 = false;
}


/* a page aligned block of virtual memory: its size and the offset back to
   the allocation sit before it */
static void virtual_memory_allocate_aligned(void **block_out, long size)
{
	void *result = NULL;
	byte *block = (byte *)VirtualAlloc(result, size + 0x1000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	if (!block)
	{
		GetLastError();
	}
	else
	{
		byte *aligned = (byte *)(((dword)block + 0x1000) & ~0xfff);

		((long *)aligned)[-2] = size;
		((long *)aligned)[-1] = aligned - block;
		result = aligned;
	}
	*block_out = result;
}

// @retail 0x146b30
void function_146b30(void)
{
	virtual_memory_allocate_aligned(&g_479888, 0x105470);
}

// @retail 0x146b80
void function_146b80(void)
{
	byte *buffer = g_510c44;
	long size = HAVOK_SCRATCH_MEMORY_SIZE;

	g_510c48 = true;
	if ((dword)buffer & 0xf)
	{
		long adjustment = -(long)buffer & 0xf;

		buffer += adjustment;
		size -= adjustment;
	}
	g_47989c = new ((byte *)g_479888 + 0x105410) c_havok_fixed_memory(buffer, size);
}

// Matches only while function_1c4040 keeps retail's link-time convention (AL for the active flag; see the comment
// above it in src/unknown_1c25a0.cpp).
// @retail 0x146bf0
void function_146bf0(void)
{
	if (!g_47f05b)
	{
		long level = function_146fd0();
		long last_time = g_479884;
		long attempt;

		g_47f05b = true;
		for (attempt = 0; attempt < 3 && level >= 2; attempt++)
		{
			long count = 0;
			long pass;

			if (level >= 3)
			{
				function_1c4590(1);
				last_time = g_479884;
			}
			level = function_146fd0();
			for (pass = 0; pass < 3 && level >= 2; pass++)
			{
				bool active = pass == 2;
				bool any_object = pass > 1;
				long tries = 0;

				do
				{
					bool recent = last_time != NONE && g_510c54->game_time - last_time < 10;

					if (!function_1c4040(attempt, active, any_object, recent, NONE))
					{
						if (!attempt && !recent)
						{
							function_146da0();
							level = function_146fd0();
							g_479884 = last_time = g_510c54->game_time;
							break;
						}
						last_time = g_479884;
						break;
					}
					level = function_146fd0();
					if (level < 2)
					{
						last_time = g_479884;
						break;
					}
					tries++;
					if (++count % 8 == 0)
					{
						function_146da0();
						level = function_146fd0();
						g_479884 = last_time = g_510c54->game_time;
					}
					else
					{
						last_time = g_479884;
					}
				}
				while (tries <= 50);
			}
		}
		g_47f05b = false;
	}
}

// @retail 0x146da0
void function_146da0(void)
{
	bool scratch = g_47989c != NULL;

	function_1c27a0();
	g_47f05a = true;
	function_1c2690();
	g_47f05a = false;
	if (scratch && !g_47989c)
	{
		function_146b80();
	}
}

// @retail 0x146de0
void function_146de0(void)
{
	if (g_47989c)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_47989c);
		g_510c48 = false;
	}
	if (g_4798a0)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_4798a0);
		function_12d520(g_47988c);
		g_47988c = 0;
	}
}

// @retail 0x146e30
c_havok_abstract_allocator *function_146e30(void)
{
	if (!g_4798a0)
	{
		long size = 0x800000;
		byte *block;

		do
		{
			block = (byte *)function_80e14(size, 0, 0, 0, 90, 1.0f);
			g_47988c = (long)block;
		}
		while (!block && ((size >>= 1) >= 0x100000));

		long padding = (((long)block + 0xf) & ~0xf) - (long)block;
		g_4798a0 = new ((byte *)g_479888 + 0x105440) c_havok_fixed_memory(block, size - padding);
		function_1c4590(1);
	}
	return g_4798a0;
}

// @retail 0x146fd0
long function_146fd0(void)
{
	long physical_level = 0;
	long pool_level;

	if (g_4798a0 && g_4798a0->m_count > 0)
	{
		physical_level = 3;
	}
	long scratch_level = 0;
	if (g_47989c && g_47989c->m_count > 0)
	{
		scratch_level = 3;
	}
	if (g_479898)
	{
		long level;
		c_havok_page_pool_allocator *pool = (c_havok_page_pool_allocator *)g_479898;

		level = 3;
		if ((real)pool->page_count * (1.0f / 118.0f) < 0.8f)
		{
			real used = pool->get_used_fraction();

			if (used < 0.85f)
			{
				level = 2;
				if (used < 0.75f)
				{
					level = 1;
					if (used < 0.65f)
					{
						level = 0;
					}
				}
			}
		}
		pool_level = level;
	}
	else
	{
		pool_level = 0;
	}
	return MAX(scratch_level, MAX(pool_level, physical_level));
}

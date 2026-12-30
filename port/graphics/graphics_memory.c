/* port/graphics/graphics_memory.c: maps the device's video memory at both
   console addresses and allocates blocks from it. This memory occupies
   the part of the console's memory above the game's own.

   port_video_usage counts used and free bytes in that window.
   The last section, port_addresses_left, estimates how much address
   space remains free in the whole process.

   A resource's data word is a physical address. The game reads it at data | 0x80000000
   (decal_vertex_cache_get_vertices, lightmap_palette_get_color for a palette's colors),
   sets render_target_create's surfaces at data + offset and accesses bits at bits | 0xf0000000
   (back_buffer_swap, screen_overlay_draw). So the device's memory lies at 0x80000000 + p, and the
   same memory at 0xf0000000 + p, for p from 0x3145000 to 0x4000000: the part of the console's 64 MB
   above the game's own (physical_memory_reserve_game_range maps 0x61000 to 0x3145000 for itself,
   kept by port/runtime). */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_core.h"
#include "../runtime/host_memory.h"

#ifdef _WIN32
/* Ask kernel32 for the host's memory figures. The runtime supplies
   GlobalMemoryStatus to the game (port/runtime/memory.c). */
struct port_system_memory
{
	uint32_t length, load;
	uint64_t physical, physical_free, paged, paged_free, addresses, addresses_free, extended_free;
};
__declspec(dllimport) int __stdcall GlobalMemoryStatusEx(struct port_system_memory *memory);
#endif

/* ---- the memory's two views, and the blocks in use ---- */

#define PORT_VIDEO_LENGTH (PORT_VIDEO_PHYSICAL_END - PORT_VIDEO_PHYSICAL_START)

static unsigned char *port_video_cached;          /* 0x83145000, or NULL */
static unsigned char *port_video_write_combined;  /* 0xf3145000, or NULL */
static pthread_mutex_t port_video_lock = PTHREAD_MUTEX_INITIALIZER;

/* the blocks in use, in address order (offsets into the window) */
struct port_video_block
{
	DWORD offset;
	DWORD size;
};
#define PORT_VIDEO_BLOCKS 4096
static struct port_video_block port_video_blocks[PORT_VIDEO_BLOCKS];
static int port_video_block_count;

/* port_host_map_twin maps one block at both addresses. On Windows the
   mapping starts 0x5000 bytes earlier to align both views to 64 KB.
   The device still hands out the same addresses on every host.

   port_video_map_views returns 0 on success, PORT_HOST_TWIN_TAKEN if
   either address range is occupied, and -1 on other failures. */
#define PORT_VIDEO_FIRST ((void *)(uintptr_t)(PORT_VIDEO_CACHED | PORT_VIDEO_PHYSICAL_START))
#define PORT_VIDEO_SECOND ((void *)(uintptr_t)(PORT_VIDEO_WRITE_COMBINED | PORT_VIDEO_PHYSICAL_START))

static int port_video_map_views(void)
{
	int result = port_host_map_twin(PORT_VIDEO_FIRST, PORT_VIDEO_SECOND, PORT_VIDEO_LENGTH);
	if (result == 0)
	{
		port_video_cached = PORT_VIDEO_FIRST;
		port_video_write_combined = PORT_VIDEO_SECOND;
	}
	return result;
}

/* Maps the first view alone, for when the two views cannot both be mapped.
   The device then has its memory, and port_video_has_write_combined_view
   says that the locked bits' view is missing. If this fails too, the device
   has no video memory and port_video_alloc returns NULL. */
static void port_video_map_first_alone(void)
{
	if (port_host_map_twin(PORT_VIDEO_FIRST, NULL, PORT_VIDEO_LENGTH) == 0)
		port_video_cached = PORT_VIDEO_FIRST;
}

/* Map the views after the runtime tries to reserve the fixed addresses
   (priority 101) and before the game's constructors can allocate there.
   The runtime handles occupied addresses, including restarts where
   possible (port/runtime/memory.c, places_windows.c). */
__attribute__((constructor(102))) static void port_video_map(void)
{
	if (port_video_map_views() != 0)
		port_video_map_first_alone();
}

int port_video_has_write_combined_view(void)
{
	return port_video_write_combined != NULL;
}

/* Return a zero-filled block in the cached view, or NULL on failure.
   Round the size up to whole pages. Align the offset from the start
   of the window to at least one page. Alignment must be a power of two. */
void *port_video_alloc(size_t size, size_t alignment)
{
	DWORD at = 0, length;
	int i, place = -1;
	void *result = NULL;
	if (!port_video_cached || size == 0 || size > PORT_VIDEO_LENGTH)
		return NULL;
	if (alignment < PORT_VIDEO_PAGE)
		alignment = PORT_VIDEO_PAGE;
	length = (DWORD)((size + PORT_VIDEO_PAGE - 1) & ~(size_t)(PORT_VIDEO_PAGE - 1));
	pthread_mutex_lock(&port_video_lock);
	if (port_video_block_count < PORT_VIDEO_BLOCKS)
	{
		/* first fit: the gap before each block, then the end */
		for (i = 0; i <= port_video_block_count; i++)
		{
			DWORD end = i < port_video_block_count ? port_video_blocks[i].offset : PORT_VIDEO_LENGTH;
			DWORD start = (DWORD)((at + alignment - 1) & ~(alignment - 1));
			if (start <= end && end - start >= length)
			{
				place = i;
				at = start;
				break;
			}
			if (i < port_video_block_count)
				at = port_video_blocks[i].offset + port_video_blocks[i].size;
		}
	}
	if (place >= 0)
	{
		memmove(&port_video_blocks[place + 1], &port_video_blocks[place],
			(size_t)(port_video_block_count - place) * sizeof(port_video_blocks[0]));
		port_video_blocks[place].offset = at;
		port_video_blocks[place].size = length;
		port_video_block_count++;
		result = port_video_cached + at;
		/* a block comes back zero-filled, as fresh memory does */
		memset(result, 0, length);
	}
	pthread_mutex_unlock(&port_video_lock);
	if (!result)
		port_graphics_note(
			"graphics: the video memory window is full or could not be mapped: pictures will be missing. End other "
			"programs and start the game again");
	return result;
}

void port_video_free(void *block)
{
	int i;
	if (!block || !port_video_cached)
		return;
	pthread_mutex_lock(&port_video_lock);
	for (i = 0; i < port_video_block_count; i++)
	{
		if (port_video_cached + port_video_blocks[i].offset == (unsigned char *)block)
		{
			memmove(&port_video_blocks[i], &port_video_blocks[i + 1],
				(size_t)(port_video_block_count - i - 1) * sizeof(port_video_blocks[0]));
			port_video_block_count--;
			break;
		}
	}
	pthread_mutex_unlock(&port_video_lock);
}

/* Returns 1 if the whole physical range lies in the mapped window, and 0
   if it does not or nothing is mapped. The range may include free space
   between allocated blocks. */
int port_video_contains(DWORD physical, size_t bytes)
{
	return port_video_cached && physical >= PORT_VIDEO_PHYSICAL_START && physical < PORT_VIDEO_PHYSICAL_END &&
		bytes <= PORT_VIDEO_PHYSICAL_END - physical;
}

void port_video_usage(size_t *used, size_t *free_bytes)
{
	size_t total = 0;
	int i;
	pthread_mutex_lock(&port_video_lock);
	for (i = 0; i < port_video_block_count; i++)
		total += port_video_blocks[i].size;
	pthread_mutex_unlock(&port_video_lock);
	*used = total;
	*free_bytes = (port_video_cached ? PORT_VIDEO_LENGTH : 0) - total;
}

DWORD port_video_physical(void const *pointer)
{
#ifdef PORT_APP
	DWORD address = PORT_APP_WORD(pointer);
#else
	DWORD address = (DWORD)(uintptr_t)pointer;
#endif
	/* either view of the console's memory: the low 28 bits, as the game
	   itself keeps them (texture_cache_bitmap_build_texture) */
	if ((address & 0xf0000000u) == PORT_VIDEO_CACHED || (address & 0xf0000000u) == PORT_VIDEO_WRITE_COMBINED)
		return address & 0x0fffffffu;
	return address;
}

void *port_video_pointer(DWORD physical)
{
	return (void *)(uintptr_t)(physical | PORT_VIDEO_CACHED);
}

/* ---- the program's own addresses ---- */

#ifndef _WIN32
/* The megabytes of addresses a 32-bit program has on Linux: 4 GB, or 3 where the
   system itself is a 32-bit one. The first thread's stack lies at their end, so
   this is looked at once as the program starts: another thread's stack may lie
   anywhere */
static unsigned port_addresses_all;
__attribute__((constructor(102))) static void port_addresses_count(void)
{
	int here;
	port_addresses_all = (uintptr_t)&here > 0xc0000000u ? 4096 : 3072;
}
#endif

/* Returns 1 if the process has an estimated MEGABYTES or more of free address space
   in total, or if the estimate is unavailable. Any thread may ask.
   Reserving space to test it could briefly deprive the driver of it. */
#ifdef _WIN32
int port_addresses_left(unsigned megabytes)
{
	struct port_system_memory memory;
	memset(&memory, 0, sizeof(memory));
	memory.length = sizeof(memory);
	return !GlobalMemoryStatusEx(&memory) || memory.addresses_free >> 20 >= megabytes;
}
#else
int port_addresses_left(unsigned megabytes)
{
	unsigned long pages = 0;
	FILE *counts = sizeof(void *) == 4 ? fopen("/proc/self/statm", "r") : NULL;
	int const read = counts && fscanf(counts, "%lu", &pages) == 1;
	if (counts)
		fclose(counts);
	return !read || (pages >> 8) + megabytes <= port_addresses_all;   /* (256 pages of 4 KB are a megabyte) */
}
#endif

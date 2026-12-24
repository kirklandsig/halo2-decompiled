/* port/graphics/graphics_memory.c: the headless device's video memory (the
   window above the game's own physical memory, seen at the console's two
   views), the format facts the device sizes resources with, the layout of
   a texture's faces and levels, and the bookkeeping of the headers the
   device creates.

   What the callers rely on:
   - A resource's data word is a physical address: the game reads it at
     data | 0x80000000 (decal_vertex_cache_get_vertices, lightmap_palette_get_color for a
     palette's colours, render_target_create's surfaces at data + offset) and
     reads locked bits at bits | 0xf0000000 (back_buffer_swap, screen_overlay_draw).
     So the device's memory lives at 0x80000000 + p, with the same memory
     at 0xf0000000 + p, for p from 0x3145000 to 0x4000000: the part of the
     console's 64 MB above the game's own (physical_memory_reserve_game_range maps 0x61000 to
     0x3145000 for itself, kept by port/runtime).
   - Sizes come from the game's own tables: g_texture_hardware_format_table maps the game's
     bitmap formats to the device's (row 0 swizzled, row 1 linear) and
     g_bitmap_bits_per_pixel_table gives each bitmap format's bits per pixel; bitmap_format_from_surface_format
     lists the linear formats; the compressed ones are those whose bitmaps
     round their sizes up to 4 (bitmap_from_surface flags bitmap formats 14 to
     16, bitmap_level_count_pixels rounds when that flag is set).
   - A linear header's size word holds the width - 1, the height - 1 and
     the pitch / 64 - 1 (texture_cache_level_build_texture; frame_buffers_create's 0x271df27f is
     640 x 480 at 2560 bytes a row). */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "../runtime/host_memory.h"

#ifdef _WIN32
/* what the system says of the program's memory (kernel32's; its plain
   sister is the runtime's own there, for the game) */
struct port_system_memory
{
	uint32_t length, load;
	uint64_t physical, physical_free, paged, paged_free, addresses, addresses_free, extended_free;
};
__declspec(dllimport) int __stdcall GlobalMemoryStatusEx(struct port_system_memory *memory);
#endif

/* ---- the window ---- */

#define PORT_VIDEO_LENGTH (PORT_VIDEO_PHYSICAL_END - PORT_VIDEO_PHYSICAL_START)
#define PORT_VIDEO_PAGE 0x1000u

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

/* The window's two views are one block of the host's memory, which the
   runtime's host layer maps at both addresses (port_host_map_twin,
   port/runtime/host_memory.h: an in-memory file mapped twice on Linux, a
   section with two views on Windows, where the block starts 0x5000 bytes
   lower so both views sit on 64 KB boundaries; the addresses the device
   hands out are the same on both). 0 when both views are in place, else
   what the call gave: PORT_HOST_TWIN_TAKEN when something already sits
   at one of the addresses, -1 for any other failure. */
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

/* without the second view: the first alone (the device then has its
   memory, and port_video_has_write_combined_view says that the locked
   bits' view is missing) */
static void port_video_map_first_alone(void)
{
	if (port_host_map_twin(PORT_VIDEO_FIRST, NULL, PORT_VIDEO_LENGTH) == 0)
		port_video_cached = PORT_VIDEO_FIRST;
}

/* mapped when the program starts, after the runtime's start-up function
   (priority 101) has every fixed place, and before the game's constructors
   and its large VirtualAllocs can take the addresses. On both hosts
   something else may sit in a place as a program starts (the C library on
   Linux; a library or another program's part on Windows): the runtime then
   has started the program again before this runs (port/runtime/memory.c,
   places_windows.c), and says so when no start helped */
__attribute__((constructor(102))) static void port_video_map(void)
{
	if (port_video_map_views() != 0)
		port_video_map_first_alone();
}

int port_video_has_write_combined_view(void)
{
	return port_video_write_combined != NULL;
}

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
		port_graphics_note("graphics: the video memory window is full or could not be mapped: pictures will be missing. End other "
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

/* ---- formats ---- */

/* g_texture_hardware_format_table (texture_creation.cpp): the device format of each of the game's
   24 bitmap formats, swizzled (row 0) and linear (row 1), -1 for none */
static long const port_format_table[2][24] = {
	{0x19, 0, 1, 0x1a, -1, -1, 5, -1, 2, 4, 7, 6, -1, -1, 0xc, 0xe, 0xf, 0xb, 0xb, -1, -1, -1, 0x28, 0x28},
	{0x1f, 0x13, 0x1b, 0x20, -1, -1, 0x11, -1, 0x10, 0x1d, 0x1e, 0x12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0x17, 0x17}
};
/* g_bitmap_bits_per_pixel_table (bitmap_pixels.cpp): bits per pixel of each bitmap format */
static short const port_bitmap_bits[24] = {8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32, 0, 0, 4, 8, 8, 8, 8, 128, 96, 48, 16, 16};

int port_format_bits(DWORD format)
{
	int row, b;
	for (row = 0; row < 2; row++)
		for (b = 0; b < 24; b++)
			if (port_format_table[row][b] == (long)format && port_bitmap_bits[b])
				return port_bitmap_bits[b];
	/* formats no table lists: the game's 32-bit ones (texture_cache_bitmap_build_texture
	   and texture_cache_level_build_texture use 0x33 and 0x36 for 32-bit bitmaps, frame_buffers_create
	   0x3f for its view of the 32-bit depth buffer, render_device_create_basic 0x2a for the
	   depth buffer itself, which back_buffer_swap reads at 4 bytes a pixel); any
	   other is taken as 32 bits, the widest the tables give a device format */
	return 32;
}

int port_format_compressed(DWORD format)
{
	/* bitmap formats 14 to 16 */
	return format == (DWORD)port_format_table[0][14] || format == (DWORD)port_format_table[0][15] ||
		format == (DWORD)port_format_table[0][16];
}

int port_format_linear(DWORD format)
{
	switch (format)
	{
	case 0x10: case 0x11: case 0x12: case 0x13: case 0x16: case 0x17:
	case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: case 0x20:
	case 0x35: case 0x37: case 0x3d: case 0x3e: case 0x3f: case 0x40: case 0x41:
		return 1;
	}
	return 0;
}

DWORD port_format_linear_of(DWORD format)
{
	int b;
	for (b = 0; b < 24; b++)
		if (port_format_table[0][b] == (long)format && port_format_table[1][b] >= 0)
			return (DWORD)port_format_table[1][b];
	return format;
}

DWORD port_linear_size_word(DWORD width, DWORD height, DWORD pitch)
{
	return (((pitch / 64 - 1) & 0xff) << 24) | (((height - 1) & 0xfff) << 12) | ((width - 1) & 0xfff);
}

/* ---- the layout of faces and levels ---- */

/* the port's layout (the device's own resources only; the game lays out
   its own): levels one after the other from the largest, each 128-byte
   aligned, and a cube map's six faces one after the other */
#define PORT_LEVEL_ALIGNMENT 0x80u

static DWORD port_align(DWORD value, DWORD alignment)
{
	return (value + alignment - 1) & ~(alignment - 1);
}

/* round 366: the format's bits and whether it is compressed taken once by
   the caller (port_format_bits searches its tables), not again at each
   level */
static void port_level_shape(DWORD bits, int compressed, DWORD width, DWORD height, DWORD depth, struct port_level *out)
{
	out->width = width;
	out->height = height;
	out->depth = depth;
	if (compressed)
	{
		/* rows of 4x4 blocks */
		DWORD blocks_across = (width + 3) / 4, blocks_down = (height + 3) / 4;
		out->pitch = blocks_across * bits * 16 / 8;
		out->slice = out->pitch * blocks_down;
	}
	else
	{
		out->pitch = (width * bits + 7) / 8;
		out->slice = out->pitch * height;
	}
	out->size = out->slice * depth;
}

int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	DWORD format, levels, width, height, depth, offset = 0, face_bytes = 0, bits;
	int compressed;
	UINT i;
	if (!container)
		return 0;
	format = (container->Format >> 8) & 0xff;
	memset(out, 0, sizeof(*out));
	if (container->Size)
	{
		/* linear: one level, the size word gives its shape */
		if (level != 0 || face != 0)
			return 0;
		out->width = (container->Size & 0xfff) + 1;
		out->height = ((container->Size >> 12) & 0xfff) + 1;
		out->depth = 1;
		out->pitch = ((container->Size >> 24) + 1) * 64;
		out->slice = out->pitch * out->height;
		out->size = out->slice;
		return 1;
	}
	levels = (container->Format >> 16) & 0xf;
	width = 1u << ((container->Format >> 20) & 0xf);
	height = 1u << ((container->Format >> 24) & 0xf);
	depth = 1u << ((container->Format >> 28) & 0xf);
	if (levels == 0)
		levels = 1;
	if (level >= levels || face >= ((container->Format & PORT_FORMAT_CUBEMAP) ? 6u : 1u))
		return 0;
	/* round 366 (speed): on the first face the levels after the one asked
	   for change nothing (only a later face's place needs the whole
	   face's bytes), so the walk stops at it; the pixel stage asks for
	   each level of each stage's texture in turn at every draw, and the
	   walk over every level took 2% of the main thread on map C */
	if (face == 0)
		levels = level + 1;
	bits = (DWORD)port_format_bits(format);
	compressed = port_format_compressed(format);
	for (i = 0; i < levels; i++)
	{
		struct port_level shape;
		port_level_shape(bits, compressed, width >> i ? width >> i : 1, height >> i ? height >> i : 1,
			depth >> i ? depth >> i : 1, &shape);
		if (i == level)
		{
			*out = shape;
			out->offset = offset;
		}
		offset = port_align(offset + shape.size, PORT_LEVEL_ALIGNMENT);
	}
	face_bytes = offset;
	out->offset += face * face_bytes;
	return 1;
}

DWORD port_container_bytes(struct D3DPixelContainer const *container)
{
	struct port_level level;
	DWORD faces = (container->Format & PORT_FORMAT_CUBEMAP) ? 6 : 1;
	DWORD levels = (container->Format >> 16) & 0xf, last;
	if (container->Size)
		return port_container_level(container, 0, 0, &level) ? level.size : 0;
	if (levels == 0)
		levels = 1;
	if (!port_container_level(container, faces - 1, levels - 1, &level))
		return 0;
	last = level.offset + level.size;
	return port_align(last, PORT_LEVEL_ALIGNMENT);
}

/* ---- the headers the device creates ---- */

#define PORT_RESOURCE_MAGIC 0x50475258u

static struct port_resource *port_resources;
static pthread_mutex_t port_resource_lock = PTHREAD_MUTEX_INITIALIZER;

struct port_resource *port_resource_lookup(void const *header)
{
	struct port_resource *r, *found = NULL;
	if (!header)
		return NULL;
	pthread_mutex_lock(&port_resource_lock);
	for (r = port_resources; r; r = r->next)
		if ((void const *)r == header)
		{
			found = r;
			break;
		}
	pthread_mutex_unlock(&port_resource_lock);
	return found && found->magic == PORT_RESOURCE_MAGIC ? found : NULL;
}

struct port_resource *port_resource_new(DWORD type, size_t bytes)
{
	struct port_resource *r = calloc(1, sizeof(*r));
	if (!r)
		return NULL;
	if (bytes)
	{
		r->memory = port_video_alloc(bytes, PORT_VIDEO_PAGE);
		if (!r->memory)
		{
			free(r);
			return NULL;
		}
		r->header.resource.Data = port_video_physical(r->memory);
	}
	r->header.resource.Common = type | PORT_COMMON_CREATED | 1;
	r->magic = PORT_RESOURCE_MAGIC;
	pthread_mutex_lock(&port_resource_lock);
	r->next = port_resources;
	port_resources = r;
	pthread_mutex_unlock(&port_resource_lock);
	return r;
}

void port_resource_free(struct port_resource *resource)
{
	struct port_resource **link;
	if (!resource)
		return;
	/* round 363 (the coordinator's request, at the place lane 2's round 249
	   found): a software draw still queued (graphics_raster.c) may read or
	   write this memory, and a block given out again is zero-filled by
	   port_video_alloc, so every queued draw is drawn first. Every path that
	   gives the device's memory back comes here: the game's last release
	   of a texture, a level's surface (and through it its texture), a
	   palette or a surface (port_D3DResource_Release), and the device's
	   own frame buffers (a new device, a reset, the device's release). A
	   queued draw keeps only memory (its target's, the depth buffer's, each
	   stage's texture and palette bytes), never a header, and a header a
	   stage still has set does not come here (port_D3DResource_Release),
	   so the header freed below needs nothing more */
	port_raster_wait(PORT_STEP_FREE);
	pthread_mutex_lock(&port_resource_lock);
	for (link = &port_resources; *link; link = &(*link)->next)
		if (*link == resource)
		{
			*link = resource->next;
			break;
		}
	pthread_mutex_unlock(&port_resource_lock);
	/* the device reads the render target's header at the next clear: a
	   surface that goes while it is the target is the target no longer */
	if ((void *)port_graphics.render_target == (void *)resource)
		port_graphics.render_target = NULL;
	if ((void *)port_graphics.depth_target == (void *)resource)
		port_graphics.depth_target = NULL;
	/* an image the drawing backend keeps over this memory goes with it */
	port_target_forget(resource->memory);
	port_video_free(resource->memory);
	resource->magic = 0;
	free(resource);
}

/* ---- notes ---- */

/* the kinds of messages kept (the device has about 60) */
#define PORT_NOTES_MOST 128

/* Whether the program has so many megabytes of addresses left, as the system
   counts them. (Taking them to see would leave a driver without, for a moment,
   just where there are few.) A 32-bit program on Linux has 4 GB, its stack at
   their end, or 3 where the system itself is a 32-bit one; 1 where nothing can
   be told */
int port_addresses_left(unsigned megabytes)
{
#ifdef _WIN32
	struct port_system_memory memory;
	memset(&memory, 0, sizeof(memory));
	memory.length = sizeof(memory);
	return !GlobalMemoryStatusEx(&memory) || memory.addresses_free >> 20 >= megabytes;
#else
	unsigned long pages = 0;
	FILE *counts = sizeof(void *) == 4 ? fopen("/proc/self/statm", "r") : NULL;
	int const read = counts && fscanf(counts, "%lu", &pages) == 1;
	unsigned const all = (uintptr_t)&pages > 0xc0000000u ? 4096 : 3072;
	if (counts)
		fclose(counts);
	return !read || (pages >> 8) + megabytes <= all;
#endif
}

void port_graphics_note(char const *message)
{
	/* each distinct message once (by its address: the callers pass
	   literals). Lane 7's round 348: under a lock, as the drawing threads
	   and the window's have words of their own to say, and with the table
	   full one line says so and the rest stay quiet (before, each of them
	   was printed every time, which can be at every draw) */
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static char const *seen[PORT_NOTES_MOST];
	static int count, full;
	int i;
	pthread_mutex_lock(&lock);
	for (i = 0; i < count && seen[i] != message; i++)
	{
	}
	if (i == count && !full)
	{
		if (count < PORT_NOTES_MOST)
			seen[count++] = message;
		else
		{
			full = 1;
			message = "graphics: more kinds of notes than the device keeps: the others are not printed";
		}
		fprintf(stderr, "%s\n", message);
	}
	pthread_mutex_unlock(&lock);
}

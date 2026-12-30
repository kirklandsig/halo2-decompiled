/* port/checks/page_caches.c: the game's page caches under the address checker. Textures, geometry, animations and sounds
   each live in one piece of the console's memory that a manager of the game's cuts into blocks of whole pages
   (physical_memory.h, physical_memory.cpp). The manager keeps no address, only page numbers, so the piece's
   address is read from the global its owner keeps it in (texture_cache_bitmaps.cpp, geometry_cache_memory.cpp,
   animation_cache.cpp, sound_cache.cpp). The pages no block has are closed, and of a new block only the bytes its owner asked
   for are opened, with the rest of the 512 bytes they end in (marks.h says what closed, opened and marked mean). The
   game
   reads an entry from the map file in whole sectors of 512 bytes (all four owners round the size up so), on the
   console as
   here. A read or a write further past an entry's end is reported unless it lands in the next block.

   The manager's functions are called from other files (the linker's wrap stands in front of them there); what it throws out
   by itself inside such a call is found by comparing its blocks with those marked before. HALO2_PORT_CHECKS_CACHES=pages
   opens a block's pages whole, and =0 leaves the caches unmarked.

   Two smaller caches work the same way and never read a file, so a new entry is opened in its own bytes, to the end of their
   last 8: the letters' pixels, in a block of the page allocator, and the decals' vertices, in the game state. No
   global holds
   the address of the decals' piece: the first call for one entry's memory tells it. A seventh manager, the vertex
   programs',
   is left unmarked: it gives out places in the graphics chip's own program store, which is no memory a program could
   read
   past.

   Begin at port_checks_block_new: it finds the manager's cache, calls the game's function, and has port_checks_cache_follow
   close the blocks that are gone and open the new ones. */

#include "marks.h"

#ifdef PORT_CHECKS_ADDRESS

#define NAME_BLOCK_NEW "?physical_memory_allocator_reserve@@YGJPAUs_page_cache_allocator@@JJ@Z"
#define NAME_BLOCK_DELETE "?block_delete@s_page_cache_allocator@@QAEXJ@Z"
#define NAME_BLOCKS_FLUSH "?physical_memory_flush@@YIXPAUs_page_cache_allocator@@@Z"
#define NAME_CACHE_PAGES "?set_page_count@s_page_cache_allocator@@QAEXJ@Z"
#define NAME_DECAL "?decal_vertex_cache_get_vertices@@YIPAXJ@Z"

struct port_checks_manager;
int32_t PORT_CHECKS_STD port_checks_real_block_new(struct port_checks_manager *manager, int32_t size, int32_t minimum_age)
	PORT_CHECKS_REAL(NAME_BLOCK_NEW);
void PORT_CHECKS_THIS port_checks_real_block_delete(struct port_checks_manager *manager, int32_t handle)
	PORT_CHECKS_REAL(NAME_BLOCK_DELETE);
void PORT_CHECKS_CALL port_checks_real_blocks_flush(struct port_checks_manager *manager)
	PORT_CHECKS_REAL(NAME_BLOCKS_FLUSH);
void PORT_CHECKS_THIS port_checks_real_cache_pages(struct port_checks_manager *manager, int32_t pages)
	PORT_CHECKS_REAL(NAME_CACHE_PAGES);
void *PORT_CHECKS_CALL port_checks_real_decal(int32_t handle) PORT_CHECKS_REAL(NAME_DECAL);

int32_t PORT_CHECKS_STD port_checks_block_new(struct port_checks_manager *manager, int32_t size, int32_t minimum_age)
	PORT_CHECKS_WRAP(NAME_BLOCK_NEW);
void PORT_CHECKS_THIS port_checks_block_delete(struct port_checks_manager *manager, int32_t handle)
	PORT_CHECKS_WRAP(NAME_BLOCK_DELETE);
void PORT_CHECKS_CALL port_checks_blocks_flush(struct port_checks_manager *manager)
	PORT_CHECKS_WRAP(NAME_BLOCKS_FLUSH);
void PORT_CHECKS_THIS port_checks_cache_pages(struct port_checks_manager *manager, int32_t pages)
	PORT_CHECKS_WRAP(NAME_CACHE_PAGES);
void *PORT_CHECKS_CALL port_checks_decal(int32_t handle) PORT_CHECKS_WRAP(NAME_DECAL);

volatile unsigned long port_checks_blocks_opened, port_checks_blocks_closed, port_checks_caches_marked;

/* the game's page manager (include/memory/physical_memory.h, s_page_cache_allocator:
   0x70 bytes) and one of its blocks (s_physical_block: 0x18 bytes) */
struct port_checks_manager
{
	char name[0x20];
	void *delete_proc, *busy_proc, *state_proc; /* +0x20 */
	int32_t choice;                             /* +0x2c: which block is thrown out first */
	int32_t page_count;                         /* +0x30 */
	int32_t page_shift;                         /* +0x34 */
	int32_t time, first, last;                  /* +0x38 */
	int32_t limits[8];                          /* +0x44 */
	struct port_checks_pool *blocks;            /* +0x64 */
	uint32_t signature;                         /* +0x68 */
	void *allocator;                            /* +0x6c */
};
struct port_checks_block
{
	int16_t salt, unknown02;
	int32_t pages;  /* +0x4 */
	int32_t offset; /* +0x8: its first page */
	int32_t next, previous, time;
};
typedef char port_checks_manager_size[sizeof(struct port_checks_manager) == 0x70 ? 1 : -1];
typedef char port_checks_block_size[sizeof(struct port_checks_block) == 0x18 ? 1 : -1];

#define PORT_CHECKS_MANAGER_SIGNATURE 0x77656565u
/* the most blocks a cache has: 1024 for the decals, 512 for each of the others. The pages of a further block would
   count as
   free and be closed */
#define PORT_CHECKS_BLOCKS 0x400
#define PORT_CHECKS_DECALS "decal vertex cache"

/* the globals the caches' owners keep their piece's address in; weak, so
   that a program without the game's files links */
extern uint32_t port_checks_texture_base __asm__("?g_bitmap_pages_address@@3KA") __attribute__((weak));
extern uint32_t port_checks_geometry_base __asm__("?g_geometry_cache_memory@@3KA") __attribute__((weak));
extern uint32_t port_checks_animation_base __asm__("?g_animation_cache_memory@@3KA") __attribute__((weak));
extern uint32_t port_checks_sound_base __asm__("?g_sound_cache_memory@@3KA") __attribute__((weak));
extern uint32_t port_checks_font_base __asm__("?g_font_cache_pixel_buffer@@3PAEA") __attribute__((weak));
/* the decals' vertices: no global has their address by itself, so it is
   learnt from the first address the game asks for (port_checks_decal) */
static uint32_t port_checks_decal_base;

struct port_checks_cache
{
	const char *name;      /* the manager's own name */
	uint32_t *base_place;  /* where its owner keeps the piece's address */
	uint32_t step;         /* a new entry is open to the end of its last so many bytes */
	int times_marked;      /* the log has the first 16 times, then each power of two */
	struct port_checks_manager *seen;    /* the manager of this name, marked or not */
	struct port_checks_manager *manager; /* NULL: not marked now */
	uintptr_t base;
	int32_t pages, shift;
	struct { int16_t salt; int32_t offset, pages; } mine[PORT_CHECKS_BLOCKS]; /* the blocks as marked */
};
static struct port_checks_cache port_checks_caches[] = {
	{ "xbox texture cache", &port_checks_texture_base, PORT_CHECKS_SECTOR },
	{ "xbox geometry cache", &port_checks_geometry_base, PORT_CHECKS_SECTOR },
	{ "xbox animation cache", &port_checks_animation_base, PORT_CHECKS_SECTOR },
	{ "xbox sound cache", &port_checks_sound_base, PORT_CHECKS_SECTOR },
	{ "font pixel data", &port_checks_font_base, PORT_CHECKS_OPEN },
	{ PORT_CHECKS_DECALS, &port_checks_decal_base, PORT_CHECKS_OPEN },
};
#define PORT_CHECKS_CACHE_COUNT ((int)(sizeof(port_checks_caches) / sizeof(port_checks_caches[0])))

/* where the piece is now, by its owner's word; 0 when it has none */
static uintptr_t port_checks_cache_place(const struct port_checks_cache *cache)
{
	return cache->base_place ? *cache->base_place : 0;
}

static uintptr_t port_checks_cache_bytes(const struct port_checks_cache *cache, int32_t pages)
{
	return (uintptr_t)pages << cache->shift;
}

static int port_checks_cache_in_state(const struct port_checks_cache *cache)
{
	return port_checks_in_state(cache->base, cache->base + port_checks_cache_bytes(cache, cache->pages));
}

/* Reads one block of the manager's as it is now. Returns 1 and writes its salt, its first page and its number of pages.
   Returns 0 when the record is free. The salt is the number in a record's first two bytes, and it is 0 in a free one.
   A free
   record is closed past its first bytes, so only the salt is read there. */
static int port_checks_block_now(const struct port_checks_manager *manager, int32_t index, int16_t *salt,
	int32_t *offset, int32_t *pages)
{
	const uint8_t *record = manager->blocks->data + (size_t)index * sizeof(struct port_checks_block);
	memcpy(salt, record, sizeof(*salt));
	if (!*salt)
		return 0;
	memcpy(pages, record + offsetof(struct port_checks_block, pages), sizeof(*pages));
	memcpy(offset, record + offsetof(struct port_checks_block, offset), sizeof(*offset));
	return 1;
}

static int32_t port_checks_block_count(const struct port_checks_manager *manager)
{
	int32_t count = manager->blocks ? manager->blocks->maximum_count : 0;
	return count < 0 ? 0 : count > PORT_CHECKS_BLOCKS ? PORT_CHECKS_BLOCKS : count;
}

/* Opens the whole piece of a cache that is marked. The cache is not marked from then on. */
static void port_checks_cache_open(struct port_checks_cache *cache)
{
	if (cache->manager)
		__asan_unpoison_memory_region((void *)cache->base, port_checks_cache_bytes(cache, cache->pages));
	cache->manager = NULL;
}

/* the manager's blocks as they are, noted as the ones that are marked */
static void port_checks_cache_note(struct port_checks_cache *cache, const struct port_checks_manager *manager)
{
	int32_t count = port_checks_block_count(manager), index;
	for (index = 0; index < PORT_CHECKS_BLOCKS; index++)
		cache->mine[index].salt = 0;
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		if (port_checks_block_now(manager, index, &salt, &offset, &pages) && offset >= 0 && pages > 0 &&
			offset + pages <= cache->pages)
		{
			cache->mine[index].salt = salt;
			cache->mine[index].offset = offset;
			cache->mine[index].pages = pages;
		}
	}
}

/* the pages that no noted block has are closed, in the order of the pages, so that no byte of a block in use is closed at
   any moment (other threads read them) */
static void port_checks_cache_close_free(const struct port_checks_cache *cache)
{
	int32_t index, cursor = 0;
	for (;;)
	{
		/* the block that begins lowest at or after the cursor */
		int32_t next = cache->pages, end = cache->pages;
		for (index = 0; index < PORT_CHECKS_BLOCKS; index++)
			if (cache->mine[index].salt && cache->mine[index].offset + cache->mine[index].pages > cursor &&
				cache->mine[index].offset < next)
			{
				next = cache->mine[index].offset;
				end = next + cache->mine[index].pages;
			}
		if (next > cursor)
			__asan_poison_memory_region((void *)(cache->base + port_checks_cache_bytes(cache, cursor)),
				port_checks_cache_bytes(cache, next - cursor));
		if (next >= cache->pages)
			return;
		cursor = end;
	}
}

/* Marks the cache: notes the blocks the manager has now and closes the pages that none of them has. The blocks that
   are there
   stay open whole. The cache is left unmarked when it has no piece, or when the piece lies neither in the game state
   nor in
   memory that is followed. So is one with pages of less than 8 bytes, for which the checker keeps one mark, or of
   more than
   1 MB. */
static void port_checks_cache_mark(struct port_checks_cache *cache, struct port_checks_manager *manager)
{
	uintptr_t base = port_checks_cache_place(cache);
	uintptr_t bytes = (uintptr_t)manager->page_count << manager->page_shift;
	port_checks_cache_open(cache);
	if (!base || manager->page_count <= 0 || manager->page_shift < 3 || manager->page_shift > 20 ||
		base + bytes <= base ||
		!(port_checks_in_state(base, base + bytes) || port_checks_followed(base, base + bytes)))
		return;
	cache->base = base;
	cache->pages = manager->page_count;
	cache->shift = manager->page_shift;
	port_checks_cache_note(cache, manager);
	port_checks_cache_close_free(cache);
	cache->manager = manager;
	port_checks_caches_marked++;
	if (cache->times_marked++ >= 16 && !port_checks_doubled(cache->times_marked))
		return;
	fprintf(stderr, "port checks: the %s is at %p, %ld pages of %ld bytes: the pages no block has are closed%s\n",
		cache->name, (void *)base, (long)cache->pages, 1L << cache->shift,
		port_checks_cache_mode != PORT_CHECKS_ENTRY_ENDS ? "" : cache->step == PORT_CHECKS_SECTOR ?
		", and the bytes after each new entry's last 512" : ", and the bytes after each new entry");
}

/* Returns the cache of a manager, or NULL when that cache is not marked now. With mark set, one that is not marked yet is
   marked first where it can be. A cache whose owner gave it another piece is opened before that. The result is always NULL
   for a manager this file does not mark (the vertex programs': its pages are places in the graphics chip's own store, and no
   memory of the game's). */
static struct port_checks_cache *port_checks_cache_of(struct port_checks_manager *manager, int mark)
{
	int i;
	port_checks_settings();
	if (!port_checks_cache_mode || !manager || manager->signature != PORT_CHECKS_MANAGER_SIGNATURE || !manager->blocks)
		return NULL;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
	{
		struct port_checks_cache *cache = &port_checks_caches[i];
		if (!cache->base_place || strncmp(manager->name, cache->name, sizeof(manager->name)) != 0)
			continue;
		cache->seen = manager;
		if (cache->manager == manager && (cache->base != port_checks_cache_place(cache) ||
			cache->pages != manager->page_count))
			port_checks_cache_open(cache); /* its owner gave it another piece */
		if (cache->manager != manager && mark)
			port_checks_cache_mark(cache, manager);
		return cache->manager == manager ? cache : NULL;
	}
	return NULL;
}

/* Closes the pages of each noted block that the manager no longer has or has changed, and drops its note. It is called
   after each call of the manager's. */
static void port_checks_cache_close_gone(struct port_checks_cache *cache)
{
	struct port_checks_manager *manager = cache->manager;
	int32_t count = port_checks_block_count(manager), index;
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		int live = port_checks_block_now(manager, index, &salt, &offset, &pages);
		if (cache->mine[index].salt && (!live || cache->mine[index].salt != salt ||
			cache->mine[index].offset != offset || cache->mine[index].pages != pages))
		{
			__asan_poison_memory_region((void *)(cache->base + port_checks_cache_bytes(cache, cache->mine[index].offset)),
				port_checks_cache_bytes(cache, cache->mine[index].pages));
			cache->mine[index].salt = 0;
			port_checks_blocks_closed++;
		}
	}
}

/* Opens the manager's blocks that are not noted yet, and notes them. The one just made (handle, or -1 for none) is
   opened in
   the size bytes its owner asked for, to the end of their last cache->step bytes. Any other is opened whole, and so
   is that
   one with HALO2_PORT_CHECKS_CACHES=pages. */
static void port_checks_cache_open_new(struct port_checks_cache *cache, int32_t handle, int32_t size)
{
	struct port_checks_manager *manager = cache->manager;
	int32_t count = port_checks_block_count(manager), index;
	const uintptr_t asked = ((uintptr_t)size + cache->step - 1) & ~(uintptr_t)(cache->step - 1);
	for (index = 0; index < count; index++)
	{
		int16_t salt;
		int32_t offset = 0, pages = 0;
		uintptr_t bytes;
		if (cache->mine[index].salt || !port_checks_block_now(manager, index, &salt, &offset, &pages))
			continue;
		if (offset < 0 || pages <= 0 || offset + pages > cache->pages)
			continue;
		bytes = port_checks_cache_bytes(cache, pages);
		if (port_checks_cache_mode == PORT_CHECKS_ENTRY_ENDS && handle != -1 && index == (handle & 0xffff) && size > 0 &&
			asked < bytes)
			bytes = asked;
		__asan_unpoison_memory_region((void *)(cache->base + port_checks_cache_bytes(cache, offset)), bytes);
		cache->mine[index].salt = salt;
		cache->mine[index].offset = offset;
		cache->mine[index].pages = pages;
		if (port_checks_doubled(++port_checks_blocks_opened))
			port_checks_say("blocks of the caches");
	}
}

static void port_checks_cache_follow(struct port_checks_cache *cache, int32_t handle, int32_t size)
{
	port_checks_cache_close_gone(cache);
	port_checks_cache_open_new(cache, handle, size);
}

int32_t PORT_CHECKS_STD port_checks_block_new(struct port_checks_manager *manager, int32_t size, int32_t minimum_age)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	int32_t handle = port_checks_real_block_new(manager, size, minimum_age);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, handle, size);
	return handle;
}

void PORT_CHECKS_THIS port_checks_block_delete(struct port_checks_manager *manager, int32_t handle)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	port_checks_real_block_delete(manager, handle);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, -1, 0);
}

void PORT_CHECKS_CALL port_checks_blocks_flush(struct port_checks_manager *manager)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 1);
	port_checks_real_blocks_flush(manager);
	if (cache && cache->manager == manager)
		port_checks_cache_follow(cache, -1, 0);
}

/* Opens the piece that the cache had, has the game's function set the number of pages, and marks the cache anew. With 0
   pages the cache gives its piece up and is not marked. With more it gets a piece, and its owner has put the address in
   its global just before. */
void PORT_CHECKS_THIS port_checks_cache_pages(struct port_checks_manager *manager, int32_t pages)
{
	struct port_checks_cache *cache = port_checks_cache_of(manager, 0);
	if (cache)
		port_checks_cache_open(cache);
	port_checks_real_cache_pages(manager, pages);
	if (pages > 0)
		port_checks_cache_of(manager, 1);
}

/* Learns where the piece of the decals' vertices starts, and marks their cache, from the address the game gets for
   one entry
   (src/rendering/render_visibility_lists.cpp). The piece starts as many pages before that address as the entry's
   first page
   says. Returns what the game's function gave. */
void *PORT_CHECKS_CALL port_checks_decal(int32_t handle)
{
	uint8_t *place = port_checks_real_decal(handle);
	struct port_checks_manager *manager = NULL;
	int32_t index = handle & 0xffff, offset, pages;
	int16_t salt;
	int i;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
		if (!strcmp(port_checks_caches[i].name, PORT_CHECKS_DECALS))
			manager = port_checks_caches[i].seen;
	if (place && manager && index < port_checks_block_count(manager) &&
		port_checks_block_now(manager, index, &salt, &offset, &pages))
	{
		port_checks_decal_base = (uint32_t)(uintptr_t)place - ((uint32_t)offset << manager->page_shift);
		port_checks_cache_of(manager, 1);
	}
	return place;
}

/* [start, end) gets a new owner: a cache in it, but for one in the game state, is opened and forgotten */
void port_checks_caches_handed(uintptr_t start, uintptr_t end)
{
	int i;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
	{
		struct port_checks_cache *cache = &port_checks_caches[i];
		if (cache->manager && !port_checks_cache_in_state(cache) && cache->base < end &&
			cache->base + port_checks_cache_bytes(cache, cache->pages) > start)
			port_checks_cache_open(cache);
	}
}

/* Opens the whole cache in the game state for a pass over the state, which reads or fills it too.
   port_checks_caches_state_close closes its free pages again, but not the bytes after an entry's end. */
void port_checks_caches_state_open(void)
{
	int i;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
		if (port_checks_caches[i].manager && port_checks_cache_in_state(&port_checks_caches[i]))
			__asan_unpoison_memory_region((void *)port_checks_caches[i].base,
				port_checks_cache_bytes(&port_checks_caches[i], port_checks_caches[i].pages));
}

void port_checks_caches_state_close(void)
{
	int i;
	for (i = 0; i < PORT_CHECKS_CACHE_COUNT; i++)
		if (port_checks_caches[i].manager && port_checks_cache_in_state(&port_checks_caches[i]))
			port_checks_cache_mark(&port_checks_caches[i], port_checks_caches[i].manager);
}

#endif

/* port/checks/heaps.c: the game's heaps under the address checker (loop_allocator.cpp): blocks of any size cut from one
   piece, each with a header of the heap's own in front. Of the heaps that are marked, what lies between two blocks is closed,
   and so is the rest after the bytes a new block was asked for. Three of them (the menus' and the two of the voices) have
   their headers closed too; the objects' heap, in the game state, keeps them open, as one of the game's functions gives a
   block of it back in its own lines. So does one kind of the menus' blocks, an online message, for itself and its two
   neighbours. HALO2_PORT_CHECKS_HEAPS=0 leaves the heaps unmarked.

   Begin at port_checks_heap_new. It has the order that the functions in front of the game's follow: open what is closed,
   call the game's function, close what is free now. */

#include "marks.h"

#ifdef PORT_CHECKS_ADDRESS

#define NAME_HEAP_NEW "?loop_allocate@@YI_NPAUs_loop_allocator@@PAPAXJPBDJ@Z"
#define NAME_HEAP_FREE "?loop_free@@YIXPAUs_loop_allocator@@PAPAX@Z"
#define NAME_HEAP_RESIZE "?loop_reallocate@@YI_NPAUs_loop_allocator@@PAPAXJPBDJ@Z"
#define NAME_HEAP_COMPACT "?loop_compact@@YIXPAUs_loop_allocator@@@Z"
#define NAME_HEAP_GONE "?loop_allocator_destroy@@YIXPAUs_loop_allocator@@@Z"
#define NAME_MESSAGE_FREE "?online_message_block_free@@YIXPAUs_online_message_block@@@Z"

struct port_checks_heap;
uint8_t PORT_CHECKS_CALL port_checks_real_heap_new(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line) PORT_CHECKS_REAL(NAME_HEAP_NEW);
void PORT_CHECKS_CALL port_checks_real_heap_free(struct port_checks_heap *heap, uint8_t **pointer)
	PORT_CHECKS_REAL(NAME_HEAP_FREE);
uint8_t PORT_CHECKS_CALL port_checks_real_heap_resize(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line) PORT_CHECKS_REAL(NAME_HEAP_RESIZE);
void PORT_CHECKS_CALL port_checks_real_heap_compact(struct port_checks_heap *heap) PORT_CHECKS_REAL(NAME_HEAP_COMPACT);
void PORT_CHECKS_CALL port_checks_real_heap_gone(struct port_checks_heap *heap) PORT_CHECKS_REAL(NAME_HEAP_GONE);
void PORT_CHECKS_CALL port_checks_real_message_free(void *message) PORT_CHECKS_REAL(NAME_MESSAGE_FREE);

uint8_t PORT_CHECKS_CALL port_checks_heap_new(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line) PORT_CHECKS_WRAP(NAME_HEAP_NEW);
void PORT_CHECKS_CALL port_checks_heap_free(struct port_checks_heap *heap, uint8_t **pointer)
	PORT_CHECKS_WRAP(NAME_HEAP_FREE);
uint8_t PORT_CHECKS_CALL port_checks_heap_resize(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line) PORT_CHECKS_WRAP(NAME_HEAP_RESIZE);
void PORT_CHECKS_CALL port_checks_heap_compact(struct port_checks_heap *heap) PORT_CHECKS_WRAP(NAME_HEAP_COMPACT);
void PORT_CHECKS_CALL port_checks_heap_gone(struct port_checks_heap *heap) PORT_CHECKS_WRAP(NAME_HEAP_GONE);
void PORT_CHECKS_CALL port_checks_message_free(void *message) PORT_CHECKS_WRAP(NAME_MESSAGE_FREE);

/* the heaps that are marked */
#define PORT_CHECKS_HEAPS 16
static struct port_checks_heap_noted
{
	struct port_checks_heap *heap;
	uint8_t *base;
	uint32_t size;
	int headers, in_state; /* whether its headers are closed too; whether it lies in the game state */
} port_checks_heaps[PORT_CHECKS_HEAPS];
static int port_checks_heap_count;
static volatile unsigned long port_checks_heap_blocks;

/* the game's heap of blocks (include/memory/loop_allocator.h, s_loop_allocator:
   0x40 bytes; its room follows) and what stands in front of each block
   (s_loop_block: 16 bytes) */
struct port_checks_heap_block
{
	int32_t size; /* with these 16 bytes, in steps of 16 */
	void **owner;
	struct port_checks_heap_block *next, *previous;
};
struct port_checks_heap
{
	uint32_t signature;
	char name[0x20];
	void *source;  /* +0x24 */
	uint8_t *base; /* +0x28 */
	int32_t size;  /* +0x2c */
	int32_t free;
	struct port_checks_heap_block *first, *last; /* +0x34 */
	uint8_t no_owners, gaps, unknown3e, debug_headers;
};
typedef char port_checks_heap_size[sizeof(struct port_checks_heap) == 0x40 ? 1 : -1];
typedef char port_checks_heap_block_size[sizeof(struct port_checks_heap_block) == 0x10 ? 1 : -1];

#define PORT_CHECKS_HEAP_SIGNATURE 0x706f6f6cu
/* a message's block (include/network/online/online_message_entries.h, s_online_message_block): the
   one kind of block in the menus' heap that a file of the game gives
   back by itself. That writes to the headers on both its sides too, so all
   three stay open */
#define PORT_CHECKS_MESSAGE_BYTES 0x220

/* the heaps that are marked, by their own names. A heap whose blocks only
   its own functions give back can have its headers closed as well, so that
   a block has closed bytes on both its sides. The heap a packed block is
   made in is none of them: it lives for one call, and the packer gives its
   blocks back by itself */
static const struct { const char *name; int headers; } port_checks_heap_names[] = {
	{ "ui memory pool", 1 },
	{ "voice pool", 1 },
	{ "voice y menu pool", 1 },
	{ "objects", 0 }, /* the objects' own memory, in the game state: object_memory_and_update.cpp gives a block back itself */
};
#define PORT_CHECKS_HEAP_NAMES ((int)(sizeof(port_checks_heap_names) / sizeof(port_checks_heap_names[0])))

/* Whether a block's header must stay open: the block is a message's, or the one before or after it in the list is.
   The size
   alone tells a message's block, so any other block of that size counts as one too. */
__attribute__((no_sanitize("address"))) static int port_checks_heap_header_open(
	const struct port_checks_heap_block *block)
{
	const int32_t message = (int32_t)((sizeof(*block) + PORT_CHECKS_MESSAGE_BYTES + 15) & ~15u);
	return block->size == message || (block->next && block->next->size == message) ||
		(block->previous && block->previous->size == message);
}

/* Closes what lies between a heap's blocks and behind the last one when close is 1, and opens it when close is 0. Opening
   takes in the blocks' headers. Closing takes them in only where the heap's note says so (headers), and leaves out those
   that port_checks_heap_header_open names. The bytes behind the header of a block in use are not touched, so a read of
   them by another thread is never reported. The walk ends at a block that does not fit the list, or after 0x10000 blocks,
   more than any heap here has. The headers are closed for this file too: it reads them unchecked. */
__attribute__((no_sanitize("address"))) static void port_checks_heap_gaps(const struct port_checks_heap_noted *noted,
	int close)
{
	const struct port_checks_heap *heap = noted->heap;
	const struct port_checks_heap_block *block;
	uintptr_t cursor = (uintptr_t)noted->base, end = cursor + noted->size;
	int32_t count = 0;
	for (block = heap->first; block && count < 0x10000; block = block->next, count++)
	{
		uintptr_t start = (uintptr_t)block;
		if (start < cursor || start + sizeof(*block) > end || block->size < (int32_t)sizeof(*block))
			return; /* no list this file understands: nothing further is touched */
		if (!close)
			__asan_unpoison_memory_region((void *)cursor, start + sizeof(*block) - cursor);
		else if (noted->headers && !port_checks_heap_header_open(block))
			__asan_poison_memory_region((void *)cursor, start + sizeof(*block) - cursor);
		else if (start > cursor)
			__asan_poison_memory_region((void *)cursor, start - cursor);
		cursor = start + (uintptr_t)block->size;
	}
	if (cursor < end)
	{
		if (close)
			__asan_poison_memory_region((void *)cursor, end - cursor);
		else
			__asan_unpoison_memory_region((void *)cursor, end - cursor);
	}
}

/* Returns the note of a heap, and makes it when the heap has none yet. NULL
   for a heap that is not marked: one of another name, one with debug headers,
   one in memory that is not followed, or one that comes when all
   PORT_CHECKS_HEAPS notes are taken. With HALO2_PORT_CHECKS_HEAPS=0 the result
   is always NULL */
static struct port_checks_heap_noted *port_checks_heap_of(struct port_checks_heap *heap)
{
	uintptr_t base, end;
	int i, name;
	port_checks_settings();
	if (!port_checks_heaps_on || !heap || heap->signature != PORT_CHECKS_HEAP_SIGNATURE || heap->debug_headers)
		return NULL;
	for (i = 0; i < port_checks_heap_count; i++)
		if (port_checks_heaps[i].heap == heap)
		{
			if (port_checks_heaps[i].base == heap->base && port_checks_heaps[i].size == (uint32_t)heap->size)
				return &port_checks_heaps[i];
			port_checks_heaps[i] = port_checks_heaps[--port_checks_heap_count]; /* made anew in the same place */
			break;
		}
	for (name = 0; name < PORT_CHECKS_HEAP_NAMES; name++)
		if (!strncmp(heap->name, port_checks_heap_names[name].name, sizeof(heap->name)))
			break;
	base = (uintptr_t)heap->base;
	end = base + (uint32_t)heap->size;
	if (name == PORT_CHECKS_HEAP_NAMES || end <= base || port_checks_heap_count == PORT_CHECKS_HEAPS ||
		!(port_checks_in_state(base, end) || port_checks_followed(base, end)))
		return NULL;
	i = port_checks_heap_count++;
	port_checks_heaps[i].heap = heap;
	port_checks_heaps[i].base = heap->base;
	port_checks_heaps[i].size = (uint32_t)heap->size;
	port_checks_heaps[i].headers = port_checks_heap_names[name].headers;
	port_checks_heaps[i].in_state = port_checks_in_state(base, end);
	fprintf(stderr, "port checks: the heap \"%s\" is at %p, %lu bytes: what lies between its blocks is closed%s\n",
		port_checks_heap_names[name].name, (void *)heap->base, (unsigned long)heap->size,
		port_checks_heaps[i].headers ? ", their headers too" : "");
	return &port_checks_heaps[i];
}

/* Opens every byte of the heap, the closed ends of its blocks too. port_checks_heap_close closes the gaps again, but not
   those ends. */
static void port_checks_heap_open(const struct port_checks_heap_noted *noted)
{
	__asan_unpoison_memory_region(noted->base, noted->size);
}

static void port_checks_heap_close(const struct port_checks_heap_noted *noted)
{
	if (!noted->in_state || !port_checks_passes_running)
		port_checks_heap_gaps(noted, 1);
}

/* Opens the bytes of a block, then closes those past the size its owner asked for: the rest of its last 16. A size of -1
   leaves the whole block open. So does a pass over the whole game state, for a heap that lies in it. */
__attribute__((no_sanitize("address"))) static void port_checks_heap_end(const struct port_checks_heap_noted *noted,
	uint8_t *bytes, int32_t size)
{
	const struct port_checks_heap_block *block = (const struct port_checks_heap_block *)bytes - 1;
	int32_t room = block->size - (int32_t)sizeof(*block);
	__asan_unpoison_memory_region(bytes, (size_t)room);
	if (size >= 0 && size < room && (!noted->in_state || !port_checks_passes_running))
		__asan_poison_memory_region(bytes + size, (size_t)(room - size));
}

uint8_t PORT_CHECKS_CALL port_checks_heap_new(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line)
{
	struct port_checks_heap_noted *noted = port_checks_heap_of(heap);
	uint8_t made;
	if (noted)
		port_checks_heap_gaps(noted, 0);
	made = port_checks_real_heap_new(heap, pointer, size, file, line);
	if (noted)
	{
		if (made)
			port_checks_heap_end(noted, *pointer, size);
		port_checks_heap_close(noted);
		if (port_checks_doubled(++port_checks_heap_blocks) && port_checks_heap_blocks >= 1024)
			port_checks_say("blocks of the heaps");
	}
	return made;
}

void PORT_CHECKS_CALL port_checks_heap_free(struct port_checks_heap *heap, uint8_t **pointer)
{
	struct port_checks_heap_noted *noted = port_checks_heap_of(heap);
	if (noted)
		port_checks_heap_gaps(noted, 0);
	port_checks_real_heap_free(heap, pointer);
	if (noted)
		port_checks_heap_close(noted);
}

/* Makes a block longer or shorter, in its place or in another, and returns what the game's function gave: 0 when there is
   no room. The block is opened whole before the call, since the game copies the old one whole, its last bytes too. After
   it the bytes behind the new size are closed. A block that the game could not change stays open to its end. */
uint8_t PORT_CHECKS_CALL port_checks_heap_resize(struct port_checks_heap *heap, uint8_t **pointer, int32_t size,
	const char *file, int32_t line)
{
	struct port_checks_heap_noted *noted = port_checks_heap_of(heap);
	uint8_t made;
	if (noted)
	{
		port_checks_heap_gaps(noted, 0);
		port_checks_heap_end(noted, *pointer, -1);
	}
	made = port_checks_real_heap_resize(heap, pointer, size, file, line);
	if (noted)
	{
		if (made)
			port_checks_heap_end(noted, *pointer, size);
		port_checks_heap_close(noted);
	}
	return made;
}

void PORT_CHECKS_CALL port_checks_heap_compact(struct port_checks_heap *heap)
{
	struct port_checks_heap_noted *noted = port_checks_heap_of(heap);
	if (noted)
		port_checks_heap_open(noted); /* the blocks move, their last bytes with them */
	port_checks_real_heap_compact(heap);
	if (noted)
		port_checks_heap_close(noted);
}

void PORT_CHECKS_CALL port_checks_heap_gone(struct port_checks_heap *heap)
{
	struct port_checks_heap_noted *noted = port_checks_heap_of(heap);
	if (noted)
	{
		port_checks_heap_open(noted);
		*noted = port_checks_heaps[--port_checks_heap_count];
	}
	port_checks_real_heap_gone(heap);
}

/* Closes what is free in the menus' heap after a message gave its own block
   back, without the heap's own function
   (src/network/online/online_messages.cpp). The loop takes every heap whose
   headers are closed, so the voices' two as well, where the message changed
   nothing */
void PORT_CHECKS_CALL port_checks_message_free(void *message)
{
	int i;
	port_checks_real_message_free(message);
	for (i = 0; i < port_checks_heap_count; i++)
		if (port_checks_heaps[i].headers)
			port_checks_heap_close(&port_checks_heaps[i]);
}

/* Closes what is free in the objects' heap when a record of the game's table of objects was given back. Any other pool
   changes nothing. The object's place in the table goes last, by the pool's own call, and its block is out of the heap's
   list by then. */
void port_checks_heap_released(const struct port_checks_pool *pool)
{
	int i;
	for (i = 0; i < port_checks_heap_count; i++)
		if (port_checks_heaps[i].in_state && port_checks_in_state((uintptr_t)pool, (uintptr_t)(pool + 1)) &&
			!strncmp(pool->name, "object", sizeof(pool->name)))
			port_checks_heap_close(&port_checks_heaps[i]);
}

/* Forgets the heaps in the game state, since the game takes the state's memory anew. It opens nothing: its caller,
   port_checks_state_memory in checks.c, opens the whole new block. */
void port_checks_heaps_new_state(void)
{
	int i;
	port_checks_take();
	for (i = port_checks_heap_count - 1; i >= 0; i--)
		if (port_checks_heaps[i].in_state)
			port_checks_heaps[i] = port_checks_heaps[--port_checks_heap_count];
	port_checks_give();
}

/* Forgets each heap that [start, end) touches, but for one in the game state, since these bytes get a new owner. It opens
   nothing: its caller, port_checks_handed in checks.c, opens the bytes. */
void port_checks_heaps_handed(uintptr_t start, uintptr_t end)
{
	int i;
	for (i = port_checks_heap_count - 1; i >= 0; i--)
	{
		struct port_checks_heap_noted *noted = &port_checks_heaps[i];
		if (!noted->in_state && (uintptr_t)noted->base < end && (uintptr_t)noted->base + noted->size > start)
			*noted = port_checks_heaps[--port_checks_heap_count];
	}
}

/* Opens the heaps in the game state for a pass over the whole state, which reads or fills the objects' heap too.
   port_checks_heaps_state_close closes what lies between the blocks again, but not the ends of the blocks. */
void port_checks_heaps_state_open(void)
{
	int i;
	for (i = 0; i < port_checks_heap_count; i++)
		if (port_checks_heaps[i].in_state)
			port_checks_heap_open(&port_checks_heaps[i]);
}

void port_checks_heaps_state_close(void)
{
	int i;
	for (i = 0; i < port_checks_heap_count; i++)
		if (port_checks_heaps[i].in_state)
			port_checks_heap_close(&port_checks_heaps[i]);
}

#endif

/* Allocates memory for the game's network records.
   It divides runs of 4 KB pages (spans) into equal-sized slots.
   Start at allocate to see how a request gets a slot. If no suitable slot
   is free, new_span asks the game's heap for more pages.
   release() frees a slot. compact() returns empty spans to the game's heap.
   The method tables match the game's layout. */
#include <limits.h>
#ifdef PORT_ARM64_32
/* For ARM this file is compiled as the game's code is, with four-byte addresses.
   The lock lies with the host's code (compat/not_x86/low_memory.c, and for the
   Mac macos/host/stubs.c). */
void port_pages_lock(void);
void port_pages_unlock(void);
#else
#include <pthread.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../compat/symbol_names.h"

struct c_page_allocator;
/* The method table of the game's page heap (c_page_allocator in include/memory/page_heap.h).
   free_pages takes the address, the size in bytes and a number that has no use.
   allocate_pages takes the alignment in bytes less one, the size in bytes and a number that has no use. */
struct page_methods {
	void (__thiscall *free_pages)(struct c_page_allocator *heap, unsigned char *address, long size, long unused);
	long (__thiscall *get_page_size)(struct c_page_allocator *heap);
	void *(__thiscall *allocate_pages)(struct c_page_allocator *heap, long alignment_mask, long size, long unused);
};
enum { unused_page_argument = 0 };

struct c_page_allocator {
	const struct page_methods *methods;
};

/* The game installs the page heap's method table. The base class has
   no other state to initialize or destroy. */
struct c_page_allocator *__thiscall page_base_construct(struct c_page_allocator *heap)
	__asm__("??0c_page_allocator@@QA" PORT_CC("E") "@XZ");
struct c_page_allocator *__thiscall page_base_construct(struct c_page_allocator *heap)
{
	return heap;
}

void __thiscall page_base_destroy(struct c_page_allocator *heap) __asm__("??1c_page_allocator@@UA" PORT_CC("E") "@XZ");
void __thiscall page_base_destroy(struct c_page_allocator *heap)
{
	(void)heap;
}

/* A run of pages in equal slots. The record lies in the host's memory and not
   among the pages, so any address can be looked up without reading from it. */
struct span {
	struct span *next;
	unsigned char *base;
	long bytes, stride;    /* of the whole run, and from one slot to the next */
	unsigned slots, live;  /* how many there are, and how many hold a block */
	unsigned search_start; /* the slot to try first */
	long sizes[];          /* what was asked for in each slot; -1: it is free */
};

struct allocator_methods;
/* Lies where the game has its own allocator object, of 0x34 bytes. */
struct c_paged_heap_allocator {
	const struct allocator_methods *methods;
	const unsigned long (*small)[4]; /* the game's two tables of slot sizes */
	const unsigned long (*large)[4];
	struct c_page_allocator *heap;
	struct span *spans;
	long page_size; /* Zero disables allocation if the heap is absent or its page size is invalid. */
	long split;     /* from this size on only the large table counts */
};

typedef char check_base_size[sizeof(struct c_paged_heap_allocator) <= 0x34 ? 1 : -1];
#ifndef PORT_ARM64_32
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define port_pages_lock() pthread_mutex_lock(&lock)
#define port_pages_unlock() pthread_mutex_unlock(&lock)
#endif

/* The network allocator's method table (c_allocator in include/main/globals.h).
   The game calls no method in the unused places. */
struct allocator_methods {
	void (__thiscall *release)(struct c_paged_heap_allocator *self, void *block, long size);
	bool (__thiscall *get_info)(struct c_paged_heap_allocator *self, void *block, void *size_out);
	void *unused2[3];
	void *(__thiscall *allocate)(struct c_paged_heap_allocator *self, long size, long option1, long option2);
	void *unused6[4];
	void (__thiscall *compact)(struct c_paged_heap_allocator *self, long size);
	void *unused11[2];
	void (__thiscall *dispose)(struct c_paged_heap_allocator *self, long flags);
};

/* Each four-word row gives the slot size in word 0 and the preferred span
   size in word 2, both in bytes. A row of zeros ends the table. */
enum { slot_capacity = 0, preferred_span = 2 };

/* The first row whose slots hold SIZE bytes, or NULL. */
static const unsigned long *size_row(const unsigned long (*rows)[4], unsigned long size)
{
	if (rows)
		for (; (*rows)[slot_capacity]; ++rows)
			if (size <= (*rows)[slot_capacity])
				return *rows;
	return NULL;
}

/* Adds and returns a span of STRIDE-byte slots, or returns NULL on failure.
   The caller holds the lock. Try the preferred byte count first, then
   the fewest pages that hold one slot. */
static struct span *new_span(struct c_paged_heap_allocator *self, long stride, unsigned long preferred)
{
	long page = self->page_size;
	unsigned long mask = (unsigned long)page - 1;
	if (preferred < (unsigned long)stride)
		preferred = stride;
	if (preferred > LONG_MAX - mask)
		return NULL;
	long bytes = (long)((preferred + mask) & ~mask);
	long minimum = (long)(((unsigned long)stride + mask) & ~mask);
	struct c_page_allocator *heap = self->heap;
	unsigned char *base = heap->methods->allocate_pages(heap, mask, bytes, unused_page_argument);
	/* A small heap may only have enough pages for one slot of this class. */
	if (!base && bytes > minimum) {
		bytes = minimum;
		base = heap->methods->allocate_pages(heap, mask, bytes, unused_page_argument);
	}
	if (!base)
		return NULL;
	unsigned slots = bytes / stride;
	struct span *span = malloc(sizeof(*span) + slots * sizeof(*span->sizes));
	if (!span) {
		heap->methods->free_pages(heap, base, bytes, unused_page_argument);
		return NULL;
	}
	span->next = self->spans;
	span->base = base;
	span->bytes = bytes;
	span->stride = stride;
	span->slots = slots;
	span->live = 0;
	span->search_start = 0;
	for (unsigned i = 0; i < slots; ++i)
		span->sizes[i] = -1;
	self->spans = span;
	return span;
}

/* Returns the address of a free slot for size bytes. Returns NULL if size is negative or too large, if there is no
   usable page heap, or if no span can be had.
   The slot size is the first in the game's tables that fits. Beyond the tables, the allocator rounds the requested
   size up to a multiple of four bytes.
   A zero-byte request still gets a slot. The game passes 0 for both options. */
static void *__thiscall allocate(struct c_paged_heap_allocator *self, long size, long option1, long option2)
{
	(void)option1;
	(void)option2;
	if (size < 0 || !self->page_size)
		return NULL;
	unsigned long needed = size ? (unsigned long)size : 1;
	const unsigned long *row = NULL;
	if (size < self->split)
		row = size_row(self->small, needed);
	if (!row)
		row = size_row(self->large, needed);
	unsigned long capacity = row ? row[slot_capacity] : needed;
	if (capacity > LONG_MAX - 3)
		return NULL;
	long stride = (long)((capacity + 3) & ~3ul);
	port_pages_lock();
	struct span *span = self->spans;
	while (span && (span->stride != stride || span->live == span->slots))
		span = span->next;
	if (!span)
		span = new_span(self, stride, row ? row[preferred_span] : capacity);
	void *result = NULL;
	if (span) {
		unsigned slot = span->search_start;
		while (span->sizes[slot] >= 0)
			slot = (slot + 1) % span->slots;
		span->sizes[slot] = size;
		++span->live;
		span->search_start = (slot + 1) % span->slots;
		result = span->base + slot * (unsigned long)stride;
	}
	port_pages_unlock();
	return result;
}

/* Returns the span and writes the slot number to *slot if block is the
   first address of a live allocation. Otherwise returns NULL.
   The caller holds the lock. */
static struct span *find_block(struct c_paged_heap_allocator *self, const void *block, unsigned *slot)
{
	for (struct span *span = self->spans; span; span = span->next) {
		uintptr_t offset = (uintptr_t)block - (uintptr_t)span->base;
		if (offset >= (unsigned long)span->bytes || offset % span->stride)
			continue;
		unsigned index = offset / span->stride;
		if (index < span->slots && span->sizes[index] >= 0) {
			*slot = index;
			return span;
		}
	}
	return NULL;
}

/* Return true if BLOCK starts a live allocation. If size_out is supplied,
   write the requested size there, or -1 for an unrecognized address. */
static bool __thiscall get_info(struct c_paged_heap_allocator *self, void *block, void *size_out)
{
	unsigned slot;
	port_pages_lock();
	struct span *span = find_block(self, block, &slot);
	long size = span ? span->sizes[slot] : -1;
	if (size_out)
		memcpy(size_out, &size, sizeof(size));
	port_pages_unlock();
	return size >= 0;
}

static void __thiscall release(struct c_paged_heap_allocator *self, void *block, long size)
{
	(void)size;
	unsigned slot;
	port_pages_lock();
	struct span *span = find_block(self, block, &slot);
	if (span) {
		span->sizes[slot] = -1;
		--span->live;
		span->search_start = slot;
	}
	port_pages_unlock();
}

/* Returns empty spans to the page heap, or every span if all is true.
   The caller holds the lock. */
static void return_spans(struct c_paged_heap_allocator *self, bool all)
{
	struct span **link = &self->spans;
	while (*link) {
		struct span *span = *link;
		if (all || !span->live) {
			*link = span->next;
			self->heap->methods->free_pages(self->heap, span->base, span->bytes, unused_page_argument);
			free(span);
		} else {
			link = &span->next;
		}
	}
}

static void __thiscall compact(struct c_paged_heap_allocator *self, long size)
{
	(void)size;
	port_pages_lock();
	return_spans(self, false);
	port_pages_unlock();
}

/* Match the game's operator new with its operator delete.
   The build with Linux symbol names defines __thiscall as a macro. */
#ifdef __thiscall
#define PAGE_DELETE_NAME "_ZdlPv"
#else
#define PAGE_DELETE_NAME "??3@YAXPAX@Z"
#endif
extern void __cdecl port_operator_delete(void *) __asm__(PAGE_DELETE_NAME);

/* Returns every span to the page heap and frees its bookkeeping.
   If bit 0 of flags is set, also deletes the allocator object. */
static void __thiscall dispose(struct c_paged_heap_allocator *self, long flags)
{
	port_pages_lock();
	return_spans(self, true);
	port_pages_unlock();
	if (flags & 1)
		port_operator_delete(self);
}

/* The method table of the game's class that is derived from this one. The game's
   constructor puts it in after the one below has returned; its own table is weak
   and has one method, so the link takes this. */
const struct allocator_methods c_network_page_allocator __asm__("??_7c_network_page_allocator@@6B@") = {
	.release = release, .get_info = get_info, .allocate = allocate, .compact = compact, .dispose = dispose
};

/* Initializes an empty allocator with the network allocator's methods.
   It borrows the game's two size tables and page heap.
   The parameters follow src/network/network_memory_initialize.cpp. For requests of
   page_list_count (0x400) bytes or more, the port searches only the large table.
   For smaller requests, it tries the small table first. */
struct c_paged_heap_allocator *__thiscall c_paged_heap_allocator(
	struct c_paged_heap_allocator *, void *, void *, long, long, long, long, void *, void *, long, long, long, long, long)
	__asm__("??0c_paged_heap_allocator@@QA" PORT_CC("E") "@PAX0JJJJ00JJJJJ@Z");
struct c_paged_heap_allocator *__thiscall c_paged_heap_allocator(
	struct c_paged_heap_allocator *self, void *small, void *large,
	long recent_page_count, long recent_page_delay, long page_list_count, long kept_free_bytes,
	void *bit_vector_sizes, void *heap, long reuses_freed_blocks, long shares_pages,
	long small_step, long large_step, long needs_locks)
{
	(void)recent_page_count;
	(void)recent_page_delay;
	(void)kept_free_bytes;
	(void)bit_vector_sizes;
	(void)reuses_freed_blocks;
	(void)shares_pages;
	(void)small_step;
	(void)large_step;
	(void)needs_locks;
	self->methods = &c_network_page_allocator;
	self->small = small;
	self->large = large;
	self->split = page_list_count;
	self->spans = NULL;
	self->heap = heap;
	long page = heap ? self->heap->methods->get_page_size(self->heap) : 0;
	self->page_size = page > 0 && !(page & (page - 1)) ? page : 0;
	return self;
}

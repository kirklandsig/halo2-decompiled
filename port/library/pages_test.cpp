/* Tests pages.c through the game's network allocator and page heap, including placement
   construction and a zero-byte heap. The heap header and bitmap take the first page
   of each arena, leaving tiny with one usable page. */
#include "replication_entity_channel.h"
#include "page_heap.h"
#include <new>
#include "checks.h"

extern "C" s_allocator_globals *__cdecl make_holder(void *storage, unsigned bytes, void *arena, long size, long **page_counter);
extern "C" c_allocator *__cdecl make_network_allocator(void *storage, unsigned bytes, void *heap);
extern "C" void __cdecl real_page_delete(void *);

static void *expected_delete;
static unsigned matching_deletes;

/* The linker redirects scalar delete here. Count calls for the allocator and forward every call. */
extern "C" void __cdecl observe_page_delete(void *block)
{
	if (block == expected_delete)
		++matching_deletes;
	real_page_delete(block);
}

s_network_heap_globals g_network_heap;
void *network_heap_allocate(long size);
static byte arena[37 * k_page_heap_page_size] __attribute__((aligned(k_page_heap_page_size)));
static byte tiny[2 * k_page_heap_page_size] __attribute__((aligned(k_page_heap_page_size)));

static void query_and_release(s_allocator_globals *g, void *block, long expected)
{
	struct
	{
		long before, size, after;
	} info = {82, -7, 91};
	CHECK("owned address and exact requested size", g->allocator->get_info(block, &info.size) && info.size == expected);
	CHECK("one word of query output", info.before == 82 && info.after == 91);
	allocator_globals_release(g, block);
}

/* Room for a holder, the game's s_allocator_holder. It has the allocator, its count of live blocks and the count of
   pages in use. The struct is private to the game's file. make_holder returns null if this room is too small for it. */
typedef long holder_storage[4];

/* Builds the game's holder in storage and its page heap in memory. Installs the holder in g_network_heap only if it has
   an allocator. Points *counter at the holder's count of pages in use.
   Returns the holder, or null if it does not fit or lacks a page counter. */
static s_allocator_globals *install_holder(holder_storage &storage, byte *memory, long size, long **counter)
{
	s_allocator_globals *g = make_holder(storage, sizeof(storage), memory, size, counter);
	if (!g || !*counter)
		return 0;
	if (g->allocator)
		g_network_heap.allocator = g;
	return g;
}

static void normal_heap()
{
	holder_storage storage;
	long *counter = 0;
	s_allocator_globals *g = install_holder(storage, arena, sizeof(arena), &counter);
	CHECK("game holder fits", g);
	if (!g)
		return;
	CHECK("holder starts empty", g->allocator && !g->count && !*counter);

	/* two blocks in one page */
	byte *a = (byte *)network_heap_allocate(13);
	byte *b = (byte *)network_heap_allocate(15);
	CHECK("game allocation counts both", a && b && a != b && g->count == 2);
	if (!a || !b)
		return;
	CHECK("both blocks belong to page heap", a >= arena + k_page_heap_page_size && a + 13 <= arena + sizeof(arena) &&
		b >= arena + k_page_heap_page_size && b + 15 <= arena + sizeof(arena));
	CHECK("one page serves both requests", *counter == 1);
	memset(a, 0x35, 13);
	memset(b, 0xa6, 15);
	CHECK("independent payloads", a[0] == 0x35 && a[12] == 0x35 && b[0] == 0xa6 && b[14] == 0xa6);

	/* Query a live block without an output buffer, then try invalid addresses. */
	long info = 0;
	CHECK("query without output", g->allocator->get_info(a, 0));
	CHECK("interior address", !g->allocator->get_info(a + 1, &info) && info == -1);
	CHECK("foreign address", !g->allocator->get_info(&info, &info) && info == -1);
	CHECK("empty address", !g->allocator->get_info(0, &info) && info == -1);
	g->allocator->release(a + 1, -1);
	allocator_globals_release(g, 0);
	CHECK("interior and empty release preserve ownership", g->count == 2 && g->allocator->get_info(a, &info) && info == 13);

	/* Requests for 13, 15 and 16 bytes share a slot size. Only an empty page can go back. */
	query_and_release(g, a, 13);
	CHECK("released address", !g->allocator->get_info(a, &info) && info == -1);
	g->allocator->release(a, -1);
	g->allocator->compact(0);
	CHECK("partial page survives compact", *counter == 1 && b[14] == 0xa6);
	byte *again = (byte *)network_heap_allocate(16);
	CHECK("released slot reused", again == a && g->count == 2);
	query_and_release(g, again, 16);
	query_and_release(g, b, 15);
	g->allocator->compact(0);
	CHECK("empty page returned", !*counter && !g->count);

	/* sizes at the edge */
	byte *empty = (byte *)network_heap_allocate(0);
	CHECK("empty state has a releasable address", empty && g->allocator->get_info(empty, &info) && info == 0);
	query_and_release(g, empty, 0);
	CHECK("invalid requests leave count intact", !network_heap_allocate(-1) && !network_heap_allocate(0x7fffffff) && !g->count);

	/* two pages of slots of 2 KB, and 17 pages for one block */
	byte *medium = (byte *)network_heap_allocate(1025);
	byte *large = (byte *)network_heap_allocate(65537);
	CHECK("two page classes", medium && large && medium != large && *counter >= 19);
	if (medium && large) {
		memset(medium, 0x6f, 1025);
		memset(large, 0xb7, 65537);
		CHECK("large span is contiguous", large[0] == 0xb7 && large[65536] == 0xb7 && medium[1024] == 0x6f);
		query_and_release(g, medium, 1025);
		CHECK("large exact size", g->allocator->get_info(large, &info) && info == 65537);
	}

	/* Leave the large block live. Destroying the holder must return both live and cached pages. */
	matching_deletes = 0;
	expected_delete = g->allocator;
	g->~s_allocator_globals();
	CHECK("holder releases its allocator through scalar delete once", matching_deletes == 1);
	expected_delete = 0;
	CHECK("game teardown returns live and cached pages", !*counter && !storage[0]);
	g_network_heap.allocator = 0;
}

static void exhaustion()
{
	holder_storage storage;
	long *counter = 0;
	s_allocator_globals *g = install_holder(storage, tiny, sizeof(tiny), &counter);
	CHECK("game holder fits", g);
	if (!g)
		return;
	enum { slot_bytes = 32, slots = k_page_heap_page_size / slot_bytes };
	void *blocks[slots] = {};
	bool all = true;
	for (unsigned i = 0; i < slots; ++i) {
		blocks[i] = network_heap_allocate(slot_bytes);
		all &= blocks[i] != 0;
	}
	CHECK("one hundred twenty eight slots on one page", all && *counter == 1 && g->count == slots);
	CHECK("game compact and retry fails cleanly when full", !network_heap_allocate(slot_bytes) && g->count == slots);
	for (unsigned i = 0; i < slots; ++i)
		allocator_globals_release(g, blocks[i]);
	CHECK("empty span is cached for its class", !g->count && *counter == 1);
	byte *whole = (byte *)network_heap_allocate(k_page_heap_page_size);
	CHECK("game compact and retry lends the page to another class",
		whole == tiny + k_page_heap_page_size && g->count == 1 && *counter == 1);
	CHECK("oversize fails without losing existing block",
		!network_heap_allocate(k_page_heap_page_size + 1) && g->allocator->get_info(whole, 0));
	query_and_release(g, whole, k_page_heap_page_size);
	g->~s_allocator_globals();
	CHECK("small heap balanced at teardown", !*counter);
	g_network_heap.allocator = 0;
}

static void placement()
{
	enum { expected_allocator_bytes = 0x34 };
	struct {
		long before;
		byte bytes[expected_allocator_bytes];
		long after;
	} storage = {};
	storage.before = 29;
	storage.after = 31;
	long pages;
	c_page_heap *heap = new (tiny) c_page_heap(sizeof(tiny), &pages);
	c_allocator *a = make_network_allocator(storage.bytes, sizeof(storage.bytes), heap);
	CHECK("placement size", a);
	if (!a)
		return;
	void *block = a->allocate(12, 0, 0);
	CHECK("placement object and real page dispatch", (void *)a == storage.bytes && block && pages == 1);
	a->dispose(0);
	CHECK("nondeleting disposal returns pages", pages == 0 && !a->get_info(block, 0));
	CHECK("constructor and members fit game storage", storage.before == 29 && storage.after == 31);
	a = make_network_allocator(storage.bytes, sizeof(storage.bytes), 0);
	CHECK("missing heap yields empty allocator", !a->allocate(12, 0, 0));
	a->dispose(0);
}

static void startup_heap()
{
	holder_storage storage;
	long *counter = 0;
	/* the game's first heap has an address and no bytes */
	s_allocator_globals *g = install_holder(storage, tiny, 0, &counter);
	CHECK("zero-byte startup heap constructs", g && g->allocator);
	if (!g || !g->allocator)
		return;
	CHECK("empty provider refuses the game retry", !network_heap_allocate(16) && !g->count && !*counter);
	g->~s_allocator_globals();
	CHECK("empty provider balances teardown", !storage[0] && !*counter);
	g_network_heap.allocator = 0;
}

int main()
{
	normal_heap();
	exhaustion();
	placement();
	startup_heap();
	return finish();
}

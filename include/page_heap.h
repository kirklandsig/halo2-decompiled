/* Hands out runs of whole pages of 4 KiB from the memory of the network heap. c_page_heap reserves the first page
   for itself. There a bit for each remaining page tells whether it is in use. The network allocator reaches
   the heap through the interface c_page_allocator. */

#ifndef PAGE_HEAP_H
#define PAGE_HEAP_H

#include "base_definitions.h"
#include <string.h>

#define k_page_heap_page_size 0x1000
enum { k_page_heap_bitmap_words = 1019 };  /* what the header page has room for beside the other fields */

/* The network allocator requests and returns whole pages through this interface. */
class c_page_allocator
{
public:
	c_page_allocator();
	/* Releases every page touched by size bytes starting at address. */
	virtual void free_pages(byte *address, long size, long unused) = 0;

	/* Returns the page size in bytes. */
	virtual long get_page_size() = 0;

	/* Allocates a run of pages and returns its starting address. Rounds size bytes up to whole pages.
	   The alignment in bytes is alignment_mask + 1, a power of two from 4 KiB through 64 KiB.
	   Returns NULL for other alignments or when no run fits. */
	virtual void *allocate_pages(long alignment_mask, long size, long unused) = 0;
	virtual ~c_page_allocator();
};

/* The first 4 KiB of g_network_heap_memory hold this heap header and its allocation bits. */
class c_page_heap : public c_page_allocator
{
public:
	virtual void free_pages(byte *address, long size, long unused);
	virtual long get_page_size();
	virtual void *allocate_pages(long alignment_mask, long size, long unused);

	/* Initializes an empty heap and sets the caller's count of allocated pages to zero.
	   size includes the header page. The heap updates counter on each allocation and release. */
	__forceinline c_page_heap(long size, long *counter)
	{
		base = (byte *)this + k_page_heap_page_size;
		end = (long)((byte *)this + size);
		used_pages = counter;
		memset(bits, 0, sizeof(bits));
		page_count = size / k_page_heap_page_size - 1;
		*used_pages = 0;
	}

private:
	byte *base;  /* the first page after the header */
	long end;  /* address behind the last page, never read */
	long page_count;  /* pages after the header */
	dword bits[k_page_heap_bitmap_words];  /* one for each page after the header, set while it is in use */
	long *used_pages;  /* caller's count of allocated pages, excluding the header */
};

#endif

// The network heap allocates memory in 4 KiB pages and tracks each page with one bit.

#ifndef RING_BUFFER_AND_PAGE_HEAP_H
#define RING_BUFFER_AND_PAGE_HEAP_H

#include <string.h>

// The library supplies the constructor and destructor for this allocator interface.
class c_page_allocator
{
public:
	c_page_allocator();
	virtual void free_pages(byte *address, long size, long unused) = 0;
	virtual long get_page_size() = 0;
	virtual void *allocate_pages(long alignment_mask, long size, long unused) = 0;
	virtual ~c_page_allocator();
};

// The first 4 KiB of g_network_heap_memory hold the heap header and allocation bits.
class c_page_heap : public c_page_allocator
{
public:
	virtual void free_pages(byte *address, long size, long unused);
	virtual long get_page_size();
	virtual void *allocate_pages(long alignment_mask, long size, long unused);

	__forceinline c_page_heap(long size, long *counter)
	{
		base = (byte *)this + 0x1000;
		end = (long)((byte *)this + size);
		used_pages = counter;
		memset(bits, 0, sizeof(bits));
		page_count = size / 0x1000 - 1;
		*used_pages = 0;
	}

private:
	byte *base;
	long end;
	long page_count;
	dword bits[1019];
	long *used_pages;
};

#endif

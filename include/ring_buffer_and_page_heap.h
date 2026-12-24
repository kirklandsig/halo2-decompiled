#ifndef RING_BUFFER_AND_PAGE_HEAP_H
#define RING_BUFFER_AND_PAGE_HEAP_H

#include <string.h>

// the page allocator interface c_page_heap implements; its destructor is
// library code in retail (0x329e10, vtable 0x41661c), as is its constructor
// (0x329d20)
class c_page_allocator
{
public:
	c_page_allocator();
	virtual void free_pages(byte *address, long size, long unused) = 0;
	virtual long get_page_size() = 0;
	virtual void *allocate_pages(long alignment_mask, long size, long unused) = 0;
	virtual ~c_page_allocator();
};

// the page heap over g_network_heap_memory (vtable 0x454970): a 0x1000 byte header, then
// the pages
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

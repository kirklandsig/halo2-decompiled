// c_page_heap hands out and takes back runs of whole 4 KiB pages from the memory of the network heap.
// Its bitmap tells which pages are in use. allocate_pages searches it for the first aligned run of free pages.

#include "base_definitions.h"
#include "bit_vector.h"
#include "page_heap.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

#define k_page_heap_page_shift 12
#define k_page_heap_page_mask 0xfff

enum
{
	k_page_heap_align_8k_mask = 0x1fff,
	k_page_heap_align_16k_mask = 0x3fff,
	k_page_heap_align_32k_mask = 0x7fff,
	k_page_heap_align_64k_mask = 0xffff
};

// Marks the pages covering [address, address + size) as free and updates the used page count.
// @retail 0x1a1a00
void c_page_heap::free_pages(byte *address, long size, long unused)
{
	long offset = address - base;
	long start_page = offset / k_page_heap_page_size;
	long end_page = (offset + size + k_page_heap_page_mask) / k_page_heap_page_size;
	for (long page = start_page; page < end_page; page++)
		bits[page >> k_bit_vector_dword_shift] &= ~(1 << (page & k_bit_vector_dword_mask));
	*used_pages += start_page - end_page;
}

// @retail 0x1a1a80
long c_page_heap::get_page_size()
{
	return k_page_heap_page_size;
}

// Reserves the first aligned run of free pages large enough for size bytes and returns its address.
// Returns NULL if no run fits or the alignment is unsupported. The mask is one less than the
// alignment in bytes. Only powers of two from 4 KiB to 64 KiB work.
// @retail 0x1a1a90
void *c_page_heap::allocate_pages(long alignment_mask, long size, long unused)
{
	void *result = NULL;
	long page_alignment_shift;

	switch (alignment_mask)
	{
	case k_page_heap_page_mask:
		page_alignment_shift = 0;
		break;
	case k_page_heap_align_8k_mask:
		page_alignment_shift = 1;
		break;
	case k_page_heap_align_16k_mask:
		page_alignment_shift = 2;
		break;
	case k_page_heap_align_32k_mask:
		page_alignment_shift = 3;
		break;
	case k_page_heap_align_64k_mask:
		page_alignment_shift = 4;
		break;
	default:
		goto return_result;
	}
	long pages = (size + k_page_heap_page_mask) / k_page_heap_page_size;
	long byte_alignment_mask = (1 << (page_alignment_shift + k_page_heap_page_shift)) - 1;
	long index = ((((long)base + byte_alignment_mask) & ~byte_alignment_mask) - (long)base) / k_page_heap_page_size;
	long first_aligned_page = index;
	long run_end = index + pages;
	while (run_end <= page_count)
	{
		bool free_run = true;
		long next_candidate = index;
		long page = index;
		while (page < run_end && free_run)
		{
			free_run = !(bits[page >> k_bit_vector_dword_shift] & (1 << (page & k_bit_vector_dword_mask)));
			page++;
			next_candidate++;
		}
		if (free_run)
			break;
		if (index + 1 <= next_candidate)
			index = next_candidate;
		else
			index++;

		// The failed scan stopped just past an occupied page. Round up in pages from the first aligned page.
		alignment_mask = (1 << page_alignment_shift) - 1;
		index = first_aligned_page + ((index - first_aligned_page + alignment_mask) & ~alignment_mask);
		run_end = index + pages;
	}
	if (index + pages <= page_count)
	{
		for (long allocated_page = index; allocated_page < index + pages; allocated_page++)
			bits[allocated_page >> k_bit_vector_dword_shift] |= 1 << (allocated_page & k_bit_vector_dword_mask);
		result = base + (index << k_page_heap_page_shift);
		*used_pages += pages;
	}
return_result:
	return result;
}

// @retail 0x1a1c20 deleting c_page_heap

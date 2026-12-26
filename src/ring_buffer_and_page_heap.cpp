// The ring buffer holds game state waiting to go to a joining machine.
// The network heap finds aligned runs of free pages.

#include "base_definitions.h"
#include "bit_vector.h"
#include "ring_buffer_and_page_heap.h"
#include "ring_buffer_record.h"
#include <string.h>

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

// Copies count bytes into the ring buffer at offset, wrapping to the start if needed.
// @retail 0x1a1940
void s_ring_buffer::write_wrapped(long count, long offset, const void *source)
{
	long first_count = size - offset > count ? count : size - offset;
	long wrapped_count = count - first_count;
	if (first_count > 0)
		memcpy(data + offset, source, first_count);
	if (wrapped_count > 0)
		memcpy(data, (const byte *)source + first_count, wrapped_count);
}

// Copies count bytes out of the ring buffer from offset, wrapping to the start if needed.
// @retail 0x1a19a0
void s_ring_buffer::read_wrapped(long offset, long count, void *destination)
{
	long first_count = size - offset > count ? count : size - offset;
	long wrapped_count = count - first_count;
	if (first_count > 0)
		memcpy(destination, data + offset, first_count);
	if (wrapped_count > 0)
		memcpy((byte *)destination + first_count, data, wrapped_count);
}

// Returns the starting offset of the appended block, or NONE if it does not fit.
// @retail 0x1a1900
long s_ring_buffer::write(long count, const void *source)
{
	long result = NONE;

	if (used + count <= size)
	{
		result = (start + used) % size;
		if (count > 0)
			write_wrapped(count, result, source);
		used += count;
	}
	return result;
}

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

// The mask is one less than the alignment in bytes. Only powers of two from 4 KiB to 64 KiB work.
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

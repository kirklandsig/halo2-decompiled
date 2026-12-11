#ifndef WELDED_CONTACT_ENTRIES_H
#define WELDED_CONTACT_ENTRIES_H

#include "block_2f9b40.h"
#include "growable_array_2d91d0.h"

struct entry_2fa0d0;
ELEMENTS_2D91D0_ALIGNED(blocks_2f9e80, block_2f9b40);
class class_2f9e80
{
public:
	// The array appends a raw 0x80-byte block and the solver reads its contact fields.
	union
	{
		blocks_2f9e80 blocks;
		struct
		{
			entry_2fa0d0 *data;
			long size;
			union { unsigned long capacity_and_flags; unsigned long capacity; };
		};
	};

	block_2f9b40 *function_2f9e80();
};

// the entries, held in place while there are four or fewer (raw storage: the
// entries are not constructed)
struct welded_2fa2f0 : class_2f9e80
{
	__declspec(align(16)) float storage[4 * 0x80 / sizeof(float)];

	welded_2fa2f0()
	{
		data = (entry_2fa0d0 *)storage;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~welded_2fa2f0();
};

typedef char assert_welded_block_stride[sizeof(block_2f9b40) == 0x80 ? 1 : -1];
#include "../src/unknown_2f9ef0.cpp"
#endif

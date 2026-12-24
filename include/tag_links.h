/* The two ways in which the data of a tag points elsewhere: a reference to another tag, and a block of
   elements. Each takes 8 bytes in a map. */

#ifndef TAG_LINKS_H
#define TAG_LINKS_H

#include "base_definitions.h"

/* A reference to another tag: its group and its index. */
struct s_tag_reference
{
	dword group_tag;
	long tag_index;
};

/* A block: the number of its elements and, in a loaded map, the address of the first. What the elements
   are is told where the block is declared. */
struct s_tag_array
{
	long count;
	void *address;
};

typedef char assert_tag_reference_size[(sizeof(s_tag_reference) == 0x8) ? 1 : -1];
typedef char assert_tag_array_size[(sizeof(s_tag_array) == 0x8) ? 1 : -1];

#endif

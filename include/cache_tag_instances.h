/* The lookup of a tag in the table of tags of the loaded map. */

#ifndef CACHE_TAG_INSTANCES_H
#define CACHE_TAG_INSTANCES_H

#include "layout_checks.h"

/* The low word of a tag index selects its slot in the map. */
#define k_tag_index_mask 0xffff

/* The loader reads the tag group, full index and untyped address. In globals.h,
   s_tag_instance gives the same address a type for each reader. */
struct s_cache_tag_instance
{
	long group_tag;
	long datum_index;
	void *address;
	long size;
};

CHECK_SIZE(s_cache_tag_instance, 0x10);
CHECK_OFFSET(s_cache_tag_instance, datum_index, 4);

/* Uses the signed low word as a slot in the loaded map. Returns null for an out-of-range slot
   or if the stored tag index differs from the full index supplied. */
s_cache_tag_instance *__fastcall cache_tag_instance_get(long tag_index);

#endif

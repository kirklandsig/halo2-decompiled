#ifndef RECORD_POOL_SLOT_H
#define RECORD_POOL_SLOT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Every slot starts with a salt. Allocation writes its bits as a word.
   Lookup compares it with the signed high half of the datum index. */
struct s_record_pool_slot
{
	union
	{
		short salt;
		word salt_bits;
	};
};
CHECK_SIZE(s_record_pool_slot, sizeof(short));

// The pool supplies the stride because only the salt is common to all records.
#define RECORD_POOL_SLOT_AT(pool, index) \
	((s_record_pool_slot *)((pool)->data + (pool)->size * (index)))

#endif

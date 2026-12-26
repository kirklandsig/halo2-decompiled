/* The salt at the start of a pool record distinguishes successive occupants of the same slot. */

#ifndef RECORD_POOL_SLOT_H
#define RECORD_POOL_SLOT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Free slots have salt zero. Allocation writes its bits as a word.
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

/* Takes a slot number without a salt. The pool supplies the stride. */
#define RECORD_POOL_SLOT_AT(pool, index) \
	((s_record_pool_slot *)((pool)->data + (pool)->size * (index)))

#endif

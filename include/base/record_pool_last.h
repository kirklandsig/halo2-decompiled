/* Finding the last occupied slot when a list wraps from its first item to its last. */

#ifndef RECORD_POOL_LAST_H
#define RECORD_POOL_LAST_H

struct s_record_pool;

/* Returns the datum index of the highest occupied slot, or NONE for an empty pool. */
long __fastcall data_last_index(s_record_pool *pool);

#endif

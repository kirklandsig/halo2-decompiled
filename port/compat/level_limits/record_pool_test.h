/* Give a level test a pool whose header ends at the guard page. The caller owns the records. */

#include "../network_limits/limits.h"

static s_record_pool *pool_of(void *records)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	pool->data = (byte *)records;
	return pool;
}

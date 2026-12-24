// @flags /O2 /arch:SSE /Gr
/* CSERIES_MEMORY.CPP: Bungie's memory comparison wrapper. Retail inlines it
   everywhere, so it has no address of its own; it lives in its own file so
   that the memcmp intrinsic is expanded here, before LTCG inlines it, as in
   retail (a full three-way comparison even where callers test only for
   equality). */

#include "base_definitions.h"
#include <string.h>

long memory_compare_blocks(void const *a, void const *b, long size)
{
	return memcmp(a, b, size);
}

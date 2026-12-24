// @flags /O2 /GL-
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "havok_agent_queries.h"

void __cdecl havok_capsule_capsule_penetrations(void const *a, void const *b, void const *input, void *collector);

// the query passed on to the free function that runs it
// @retail 0x2f4290
void c_havok_capsule_capsule_overlap_view::havok_capsule_capsule_agent_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	havok_capsule_capsule_penetrations(a, b, input, collector);
}

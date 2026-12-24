// @flags /O2 /GL-
// Havok (third-party physics library): the overlap query of the agent for two capsules.
#include "havok_agent_queries.h"

void __cdecl havok_capsule_capsule_penetrations(void const *a, void const *b, void const *input, void *collector);

// Reports the pair to the collector when the two capsules overlap. The agent's own state is not used.
// @retail 0x2f4290
void c_havok_capsule_capsule_overlap_view::havok_capsule_capsule_agent_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	havok_capsule_capsule_penetrations(a, b, input, collector);
}

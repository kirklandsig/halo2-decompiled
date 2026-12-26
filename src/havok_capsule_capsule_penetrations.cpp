// @flags /O2 /GL-
// Havok (third-party physics library): the overlap query of the agent for two capsules.
#include "havok_agent_queries.h"
#include "havok_capsule_capsule_queries.h"

// Reports the pair to the collector when the two capsules overlap. The agent's own state is not used.
// @retail 0x2f4290
void c_havok_capsule_capsule_overlap_view::havok_capsule_capsule_agent_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	havok_capsule_capsule_penetrations(first_body, second_body, input, collector);
}

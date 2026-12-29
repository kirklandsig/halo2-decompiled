// @flags /O2 /GL-
// The overlap query of the agent for two capsules.
#include "physlib_agent_queries.h"
#include "physlib_capsule_capsule_queries.h"

// Reports the pair to the collector when the two capsules overlap. The agent's own state is not used.
// @retail 0x2f4290
void c_physlib_capsule_capsule_overlap_view::physlib_capsule_capsule_agent_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	physlib_capsule_capsule_penetrations(first_body, second_body, input, collector);
}

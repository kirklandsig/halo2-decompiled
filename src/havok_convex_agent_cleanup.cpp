// @flags /O2 /GL-
// A convex pair agent saves contacts between two convex shapes across queries.
// Before it destroys itself, it returns the contact IDs to the pair's contact manager.

#include "havok_convex_pair.h"
#include "layout_checks.h"

enum
{
	k_destroy_free_memory_flag = 1
};

// Cleanup and contact processing share the ID offset in each entry of the contact manifold
// (the set of up to four saved contacts).
CHECK_SIZE(s_havok_contact_manifold_point, 0x30);
CHECK_OFFSET(s_havok_contact_manifold_point, id, 0x1c);
CHECK_OFFSET(c_havok_convex_pair_agent, points, 0x30);

// Returns all saved contact IDs to the owner and frees this agent.
// @retail 0x2ee2b0
void c_havok_convex_pair_agent::release_contacts()
{
	havok_contact_manifold_clear(points, &contact_count_int, owner);
	destroy(k_destroy_free_memory_flag);
}

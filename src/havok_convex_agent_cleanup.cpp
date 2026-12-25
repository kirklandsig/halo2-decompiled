// @flags /O2 /GL-
// A convex pair agent returns its contact IDs to their owner before it destroys itself.

#include "havok_convex_pair.h"
#include "layout_checks.h"

// Cleanup and contact processing share the ID offset in each of the four manifold entries.
CHECK_SIZE(s_havok_contact_manifold_point, 0x30);
CHECK_OFFSET(s_havok_contact_manifold_point, id, 0x1c);
CHECK_OFFSET(c_havok_convex_pair_agent, entries, 0x30);

// @retail 0x2ee2b0
void c_havok_convex_pair_agent::release_contacts()
{
	havok_contact_manifold_clear(entries, &count, owner);
	destroy(1);
}

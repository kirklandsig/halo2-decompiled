// @flags /O2 /GL-
// A convex pair agent returns its contact IDs to their owner before it destroys itself.

#include "havok_convex_pair.h"
#include <stddef.h>

// Cleanup and contact processing share the ID offset in each of the four manifold entries.
typedef char assert_release_point_size[(sizeof(s_havok_contact_manifold_point) == 0x30) ? 1 : -1];
typedef char assert_release_point_id[(offsetof(s_havok_contact_manifold_point, id) == 0x1c) ? 1 : -1];
typedef char assert_release_points_offset[(offsetof(c_havok_convex_pair_agent, entries) == 0x30) ? 1 : -1];

// @retail 0x2ee2b0
void c_havok_convex_pair_agent::release_contacts()
{
	havok_contact_manifold_clear(entries, &count, owner);
	destroy(1);
}

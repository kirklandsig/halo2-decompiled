// @flags /O2 /GL-
// Havok (third-party physics library): an object that hands back its
// entries' ids to their owner and then destroys itself.

#include "convex_pair_2ee2e0.h"
#include <stddef.h>

// The pair stores four 0x30-byte entries. Its cleanup and its contact
// processor return the ID in the same lane of each entry.
typedef char assert_release_point_size[(sizeof(s_havok_contact_manifold_point) == 0x30) ? 1 : -1];
typedef char assert_release_point_id[(offsetof(s_havok_contact_manifold_point, id) == 0x1c) ? 1 : -1];
typedef char assert_release_points_offset[(offsetof(c_havok_convex_pair_agent, entries) == 0x30) ? 1 : -1];

// @retail 0x2ee2b0
void c_havok_convex_pair_agent::release_contacts()
{
	havok_contact_manifold_clear(entries, &count, owner);
	destroy(1);
}

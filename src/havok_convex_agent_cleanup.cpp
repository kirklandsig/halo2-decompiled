// @flags /O2 /GL-
// Havok (third-party physics library): an object that hands back its
// entries' ids to their owner and then destroys itself.

#include "convex_pair_2ee2e0.h"
#include <stddef.h>

// The pair stores four 0x30-byte entries. Its cleanup and its contact
// processor return the ID in the same lane of each entry.
typedef char assert_release_point_size[(sizeof(point_302a10) == 0x30) ? 1 : -1];
typedef char assert_release_point_id[(offsetof(point_302a10, id) == 0x1c) ? 1 : -1];
typedef char assert_release_points_offset[(offsetof(convex_pair_2ee2e0, entries) == 0x30) ? 1 : -1];

// @retail 0x2ee2b0
void convex_pair_2ee2e0::release_contacts()
{
	function_3029d0(entries, &count, owner);
	destroy(1);
}

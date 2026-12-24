// @flags /O2 /GL-
// Havok (third-party physics library): copying a block of vectors, words and
// two flags, member by member.
#include "havok_weld_entry.h"

// Stores one contact and its surface, part references and flags for copying into the welding array.
// @retail 0x2f9b40
s_havok_weld_entry_block::s_havok_weld_entry_block(s_havok_weld_entry_block const &other)
	: local_normal(other.local_normal), point_a(other.point_a), separation(other.separation), fraction(other.fraction),
	  point_b(other.point_b), world_normal(other.world_normal), surface_point(other.surface_point), surface_direction(other.surface_direction),
	  agent(other.agent), child_geometry(other.child_geometry), shape_key(other.shape_key),
	  is_weldable(other.is_weldable), has_contact(other.has_contact)
{
}

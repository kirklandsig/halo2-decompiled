// @flags /O2 /GL-
// The weld array copies the contact geometry and flags by value. The new entry
// refers to the same child shape and collision agent as the source.
#include "physlib_weld_entry.h"

// @retail 0x2f9b40
s_physlib_weld_entry_block::s_physlib_weld_entry_block(s_physlib_weld_entry_block const &other)
	: local_normal(other.local_normal), local_point_a(other.local_point_a), distance(other.distance), weight(other.weight),
	  local_point_b(other.local_point_b), world_normal(other.world_normal), surface_point(other.surface_point), surface_direction(other.surface_direction),
	  agent(other.agent), child_geometry(other.child_geometry), shape_key(other.shape_key),
	  can_be_hidden(other.can_be_hidden), has_contact(other.has_contact)
{
}

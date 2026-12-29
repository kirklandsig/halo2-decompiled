// Check that a new contact record starts with its flags clear and its scalar fields zero.
// The welder of the physics library discards contacts hidden by neighboring parts. It appends a record for each
// convex part it checks, even on a miss, when the part's collision agent finds no new contact. It then fills in
// the agent, child geometry and shape key.
// The copy reads the whole record, so no field should depend on the previous contents of the stack.
// @flags -ftrivial-auto-var-init=pattern

#include "../../../src/physics_library/compound_contacts/physlib_weld_entry_append.cpp"
#include "../../../src/physics_library/compound_contacts/physlib_weld_entry_copy.cpp"
#include "check.h"

static void port_test(void)
{
	s_physlib_inline_weld_array entries;
	s_physlib_weld_entry_block *entry = entries.physlib_weld_entry_append();
	port_check(!entry->has_contact && !entry->can_be_hidden && !entry->distance && !entry->weight &&
		!entry->agent && !entry->child_geometry && !entry->shape_key, "a miss has empty contact data");
}

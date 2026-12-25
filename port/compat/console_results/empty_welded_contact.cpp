// port/compat/console_results/empty_welded_contact.cpp: a contact that missed becomes an entry of which only the
// flags are set, and then every field of it is read (src/havok_weld_entry_append.cpp). What the stack held must not
// count.
// @flags -ftrivial-auto-var-init=pattern

#include "../../../src/havok_weld_entry_append.cpp"
#include "../../../src/havok_weld_entry_copy.cpp"
#include "check.h"

static void port_test(void)
{
	s_havok_inline_weld_array entries;
	s_havok_weld_entry_block *entry = entries.havok_weld_entry_append();
	port_check(!entry->has_contact && !entry->is_weldable && !entry->separation && !entry->fraction &&
		!entry->agent && !entry->child_geometry && !entry->shape_key, "a miss has empty contact data");
}

// @flags /O2 /Ob1 /arch:SSE /Gr
/* When a section of the map (BSP) loads, assigns portals to machines such as doors and sets
   the portals' initial open bits.
   A portal is an opening between two regions of the level. The BSP lists which machines control
   the portals and which portals start closed. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "structure_cluster_portals.h"
#include "object_iterator.h"
#include "slot_handler.h"
#include <string.h>
#include "machine_portals.h"
#include "object_datum.h"
#include "placement_identifier.h"
#include "bit_vector.h"

void machine_portals_apply_initial_flags(void);
void machine_portals_assign_references(void);

// Prepares the portals of a new BSP: sets all 512 open bits, gives the machines the portals they control, and closes
// those that start closed.
// @retail 0x210df0
void machine_portals_initialize_for_bsp(void)
{
	memset(g_machine_portal_open_bits->open_bits, 0xff, sizeof(g_machine_portal_open_bits->open_bits));
	machine_portals_assign_references();
	machine_portals_apply_initial_flags();
}

// Closes the portals that the BSP marks to start closed.
// @retail 0x210e20
void machine_portals_apply_initial_flags(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	long i;

	for (i = 0; i < structure->portal_count; i++)
	{
		if (structure->portals[i].flags & k_portal_starts_closed_flag)
		{
			// Each update clears one bit in a 32-bit word of the byte array.
			((dword *)g_machine_portal_open_bits->open_bits)[i >> k_bit_vector_dword_shift] &=
				~(1 << (i & k_bit_vector_dword_mask));
		}
	}
}

// Tells which placed object a machine is. It is an s_placement_identifier with type and source as unsigned bytes,
// the way this file compares them. In s_object_common_datum they are object_type and placement_source after
// origin_bsp_index.
struct s_machine_portal_key
{
	long identifier;
	short origin_bsp_index;
	byte type;
	byte source;
};
CHECK_SIZE(s_machine_portal_key, sizeof(s_placement_identifier));

/* Each placed machine controls a range of portal references. A portal reference is a position in
   portal_indices of s_machine_portal_references, which gives the portal. The key is the placement identifier
   described in placement_identifier.h. On the live object it spans unique_id and origin_bsp_type_source
   in s_object_common_datum. */
struct s_machine_portal_range
{
	s_machine_portal_key key;
	short first_portal_reference;
	short portal_reference_count;
};

/* The part of s_machine (machine_object_type.cpp) that this file uses: the key and the range of portals. */
struct s_machine_portal_view
{
	byte unknown000[offsetof(s_object_common_datum, unique_id)];
	s_machine_portal_key key;
	// The key ends just before name_index. The portal fields start at 0x1da in s_machine.
	byte unknown0ac[0x1da - offsetof(s_object_common_datum, name_index)];
	short first_portal_reference;
	short portal_reference_count;
};

// Clears the portal references on every machine without changing which portals are open.
// @retail 0x210e80
void machine_portals_clear_references(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_machine_flag, 0);

	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		s_machine_portal_view *object = (s_machine_portal_view *)OBJECT_DATUM_AT(state.iterator.object_index);

		object->first_portal_reference = NONE;
		object->portal_reference_count = 0;
	}
}

// Gives each machine the portals that the BSP lists for it. The identifier, type and placement source must match.
// For _placement_source_with_origin_bsp the originating BSP must match too.
// @retail 0x210f00
void machine_portals_assign_references(void)
{
	machine_portals_clear_references();
	s_machine_portal_references *references = g_loaded_level_section->portal_references;
	for (long i = 0; i < references->machine_count; i++)
	{
		s_machine_portal_range *entry = &references->machines[i];
		struct
		{
			s_object *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, k_object_machine_flag, 0);
		while ((state.object = object_advance_walk(&state.iterator)) != NULL)
		{
			s_machine_portal_view *object = (s_machine_portal_view *)OBJECT_DATUM_AT(state.iterator.object_index);
			s_machine_portal_key const *key = &object->key;
			bool matches = true;
			matches &= entry->key.type == key->type;
			matches &= entry->key.source == key->source;
			matches &= entry->key.identifier == key->identifier;
			if (matches)
			{
				if (entry->key.source == _placement_source_with_origin_bsp)
					matches &= entry->key.origin_bsp_index == key->origin_bsp_index;
				if (matches)
				{
					object->first_portal_reference = entry->first_portal_reference;
					object->portal_reference_count = entry->portal_reference_count;
					break;
				}
			}
		}
	}
}

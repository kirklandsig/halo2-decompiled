// @flags /O2 /Gr
/* The list of the objects that carry others, such as moving platforms: up to 32 objects whose definition
   marks them so, kept in the game state. */

#include "object_dispatch.h"
#include "crc.h"
#include "game_state_memory.h"
#include "object_carrier_list.h"
#include <string.h>
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "bipeds.h"

s_object_carrier_list_state *g_object_carrier_list;

/* Takes the list's memory from the game state and adds its size to the checksum of the allocation sizes. */
// @retail 0x109300
void object_carrier_list_initialize(void)
{
	long size = sizeof(s_object_carrier_list_state);
	s_object_carrier_list_state *state = (s_object_carrier_list_state *)(game_state_globals.base_address + game_state_globals.cpu_allocation_size);

	game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	memset(state, 0, sizeof(s_object_carrier_list_state));
	g_object_carrier_list = state;
}

// @retail 0x109350
void object_carrier_list_dispose(void)
{
	g_object_carrier_list = 0;
}

/* Empties the list for a new map. */
// @retail 0x109360
void object_carrier_list_initialize_for_new_map(void)
{
	memset(g_object_carrier_list, 0, sizeof(s_object_carrier_list_state));
	g_object_carrier_list->locked = true;
}

// @retail 0x109380
void object_carrier_list_dispose_from_old_map(void)
{
	g_object_carrier_list->locked = false;
}

/* Adds an object to the list if its definition says that it carries others and there is room. */
// @retail 0x109390
void object_carrier_list_insert(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	if (TEST_FIELD_BIT(((s_object_definition *)g_tag_instances[object->definition_index & 0xFFFF].bytes)->carries_objects))
	{
		if (g_object_carrier_list->object_count < 32)
		{
			object->in_carrier_list = true;
			g_object_carrier_list->object_indices[g_object_carrier_list->object_count] = object_index;
			g_object_carrier_list->object_count++;
		}
	}
}

/* Removes a carrier and fills the gap with the last index. Wakes active weapons, equipment, garbage
   and bipeds it carries or carried last tick, except those marked for deletion. */
// @retail 0x109400
void __stdcall object_carrier_list_erase(long object_index)
{
    s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
    if (TEST_FIELD_BIT(((s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->carries_objects))
    {
        s_object_carrier_list_state *state = g_object_carrier_list;
        for (long i = 0; i < state->object_count; ++i)
        {
            if (state->object_indices[i] == object_index)
            {
                object->in_carrier_list = false;
                state->object_indices[i] = state->object_indices[state->object_count - 1];
                --state->object_count;
                s_record_pool_iterator iterator;
                iterator.data = g_object_headers;
                iterator.index = NONE;
                s_object_header_datum *header;
                while ((header = (s_object_header_datum *)data_iterator_next_inlined(&iterator)) != 0)
                {
                    long carried_index = iterator.datum_index;
                    s_object_common_datum *carried = OBJECT_DATUM_AT(carried_index);
                    if ((header->flags & 1) && !(header->flags & 0x10) &&
                        (TEST_FIELD_BIT(carried->was_carried_by_platform) || TEST_FIELD_BIT(carried->carried_by_platform)) &&
                        carried->platform_index == object_index)
                    {
                        long type_mask = 1 << header->type;
                        if (type_mask & ((1 << _object_kind_weapon) | (1 << _object_kind_equipment) | (1 << _object_kind_garbage)))
                        {
                            object_set_physics_at_rest(carried_index, false);
                            object_wake_with_parents(carried_index);
                        }
                        else if (type_mask & (1 << _object_kind_biped))
                        {
                            biped_on_platform_removed(carried_index);
                            object_set_physics_at_rest(carried_index, false);
                            object_wake_with_parents(carried_index);
                        }
                    }
                }
                break;
            }
        }
    }
}

// @flags /O2 /Ob1 /arch:SSE /Gr
// Scripts can delete objects by type. The search skips children and objects tied to players.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "player_datum.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "object_regions.h"
#include "unit_requests.h"
#include <string.h>
#include "object_memory_and_update.h"
#include "object_deletion.h"
#include "hs_game_evaluators.h"

struct s_hs_object_deletion_iterator
{
	s_object *current_candidate;
	s_object_table_cursor iterator;
};

// Starts a walk over the selected object types, or all types for a zero mask.
// This is the same walk as object_iterator_new with no required header flags.
// The iterator setup is inlined to match the original's code.
PRIVATE __forceinline void object_iterator_start_by_type(s_object_table_cursor *cursor, dword mask)
{
	cursor->signature = k_object_iterator_signature;
	if (!mask)
		mask = NONE;
	cursor->type_mask = mask;
	cursor->flags = 0;
	cursor->index = 0;
	cursor->object_index = NONE;
}

// Requests deletion of objects of the selected types, skipping children and objects tied to players.
// Zero and NONE both select all types. A mask with the vehicle bit set, including NONE,
// first asks attached player units to exit. With any mask, the search skips a vehicle
// that still carries a player-controlled unit.
// @retail 0x29fe10
void __stdcall hs_objects_delete_by_type(long type_mask)
{
	if (type_mask & k_object_vehicle_flag)
	{
		s_record_pool_iterator players;
		players.data = g_player_records;
		players.index = NONE;
		s_player_datum *player;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&players)) != NULL)
		{
			long player_unit = player->unit_index;
			if (player_unit != NONE)
			{
				// Any parent prompts an exit request, regardless of the parent's type.
				long current_index = player_unit;
				long root_index;
				do
				{
					root_index = current_index;
					current_index = object_get(current_index)->parent_index;
				} while (current_index != NONE);
				if (root_index != player_unit)
				{
					s_unit_request exit_request;
					memset(&exit_request, 0, sizeof(exit_request));
					exit_request.type = _unit_request_vehicle_exit_immediate;
					unit_request_dispatch(player_unit, &exit_request);
				}
			}
		}
	}

	s_hs_object_deletion_iterator objects;
	object_iterator_start_by_type(&objects.iterator, type_mask);
	while ((objects.current_candidate = object_advance_walk(&objects.iterator)) != NULL)
	{
		if (objects.current_candidate->parent_index == NONE && !object_is_tied_to_player(objects.iterator.object_index))
			object_request_deletion(objects.iterator.object_index);
	}
}

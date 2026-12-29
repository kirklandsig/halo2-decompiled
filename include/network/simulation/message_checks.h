/* The PC version checks object indices, node numbers and event groups from other machines
   before using them. The object index check accepts NONE or a slot within the table.
   It does not check whether the slot holds an object. The console trusts the numbers. */

#ifndef MESSAGE_CHECKS_H
#define MESSAGE_CHECKS_H

#include "port_differences.h"

#if GAME_BUILD

#include "globals.h"
#include "game_engine_events.h"
#include "object_nodes_access.h"

/* Returns true if the node number is in range for this object.
   The caller must supply an existing object. */
inline bool object_node_exists(long object_index, long node_index)
{
	long node_count = 0;
	object_nodes_get(object_index, &node_count);
	return node_index >= 0 && node_index < node_count;
}

/* Tells whether the table of objects has a place for this index, or whether it is NONE. The game looks an object up by
   the low 16 bits without a test. */
inline bool object_index_has_place(long object_index)
{
	return object_index == NONE ||
		(g_object_headers && (object_index & k_record_pool_index_mask) < g_object_headers->maximum_count);
}

/* Returns true if game_engine_event_find_response has a response table for this event group.
   A message can carry any four-bit value up to 15. Groups 5 and 7 and numbers after the
   last group have no table. */
inline bool event_group_has_responses(long group)
{
	switch (group)
	{
	case _game_event_group_general:
	case _game_event_group_kill_bonus:
	case _game_event_group_slayer:
	case _game_event_group_ctf:
	case _game_event_group_oddball:
	case _game_event_group_king_of_the_hill:
	case _game_event_group_juggernaut:
	case _game_event_group_territories:
	case _game_event_group_assault:
		return true;
	}
	return false;
}

#endif

#endif

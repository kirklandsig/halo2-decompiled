// @flags /O1 /Gr
/* The game state holds each campaign objective's progress. The pause screen uses
   the same index to look up the objective's text in the scenario's string list. */

#include "base_definitions.h"
#include "mission_objectives.h"
#include "game_state_memory.h"
#include "value_limits.h"

// The scenario keys its objective text by the strings "1" through "5" (string_id_numbers.cpp).
enum
{
	_mission_objective_text_0 = 0x100030b,
	_mission_objective_text_1 = 0x100030c,
	_mission_objective_text_2 = 0x100030d,
	_mission_objective_text_3 = 0x100030e,
	_mission_objective_text_4 = 0x100030f
};

/* The script handlers in hs_game_evaluators.cpp reset and complete objectives in this array. */
extern long *g_mission_objective_states;

/* Reserves one state per campaign objective in game state memory.
   The interface calls this once and clears the states for each new map. */
// @retail 0x22c033
void mission_objectives_init()
{
	g_mission_objective_states = (long *)game_state_reserve_block("mission objectives", NULL,
		k_mission_objective_count * sizeof(long));
}

/* Reveal hidden objectives through last_index, preserving completed ones.
   An index outside the list leaves all objectives unchanged. */
// @retail 0x22c041
void mission_objectives_reveal_through(long last_index)
{
	if (PIN(last_index, 0, k_mission_objective_count - 1) == last_index)
	{
		for (long index = 0; index <= last_index; index++)
		{
			if (g_mission_objective_states[index] == _mission_objective_state_hidden)
			{
				g_mission_objective_states[index] = _mission_objective_state_shown;
			}
		}
	}
}

/* Returns the objective's current state. An index outside the list counts as hidden. */
// @retail 0x22c075
long mission_objectives_state(long index)
{
	long state = _mission_objective_state_hidden;

	if (PIN(index, 0, k_mission_objective_count - 1) == index)
	{
		state = g_mission_objective_states[index];
	}
	return state;
}

/* Returns the string ID for the objective's text in the scenario's list.
   The caller must supply an index from 0 through 4. */
// @retail 0x232371
long mission_objectives_text_id(long index)
{
	long objective_text_id;

	switch (index)
	{
	case 0:
		objective_text_id = _mission_objective_text_0;
		break;
	case 1:
		objective_text_id = _mission_objective_text_1;
		break;
	case 2:
		objective_text_id = _mission_objective_text_2;
		break;
	case 3:
		objective_text_id = _mission_objective_text_3;
		break;
	case 4:
		objective_text_id = _mission_objective_text_4;
		break;
	}
	return objective_text_id;
}

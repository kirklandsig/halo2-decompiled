/* Finds the multiplayer settings of the loaded map, and in them the tags of the flag, the bomb and the ball.
   The settings also supply the ring material for hills and Assault bomb sites.
   The settings are in the multiplayer globals tag, whose index is in the globals tag. */

#ifndef ENGINE_OBJECT_DEFINITION_H
#define ENGINE_OBJECT_DEFINITION_H

#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_starting_weapons.h"

enum e_engine_object
{
	_engine_object_flag,
	_engine_object_bomb,
	_engine_object_held_item /* the ball */
};

/* Returns the multiplayer settings and objective definitions for the loaded map. */
static inline s_multiplayer_globals_data *mp_globals_block()
{
	long index = g_globals_tag->multiplayer_globals_tag_index;

	return ((s_multiplayer_globals *)g_tag_instances[index & k_tag_index_mask].bytes)->data;
}

/* Returns the tag index of the flag, bomb or ball that object_type (e_engine_object) selects.
   Returns NONE for an unknown choice or if no engine is active. An engine is the rules of a game type. */
static inline long engine_object_definition(long object_type)
{
	long definition_index = NONE;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		s_multiplayer_globals_data *block = mp_globals_block();

		switch (object_type)
		{
		case _engine_object_flag:
			definition_index = block->flag_definition_index;
			break;
		case _engine_object_bomb:
			definition_index = block->bomb_definition_index;
			break;
		case _engine_object_held_item:
			definition_index = block->held_item_definition_index;
			break;
		}
	}

	return definition_index;
}

#endif

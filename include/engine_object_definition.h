/* Multiplayer rules look up the flag, bomb, ball and the material for objective rings in the globals tag. */

#ifndef ENGINE_OBJECT_DEFINITION_H
#define ENGINE_OBJECT_DEFINITION_H

#include "base_definitions.h"
#include "globals.h"

enum e_engine_object
{
	_engine_object_flag,
	_engine_object_bomb,
	_engine_object_held_item /* the ball */
};

/* Hills and assault sites use the same material for their rings. Flags and bombs use the pickup radius. */
struct s_ctf_constants
{
	byte unknown00[0xc4];
	long ring_material_index;
	byte unknownc8[0xd8 - 0xc8];
	real pickup_radius;  /* world units within which an eligible player counts as nearby, even for a planted bomb */
};

/* The runtime block of the multiplayer globals tag, as the objective games read it. */
struct s_mp_globals_block
{
	byte unknown00[4];
	long flag_definition_index;
	byte unknown08[0x0c - 0x08];
	long held_item_definition_index;
	byte unknown10[0x3c - 0x10];
	long bomb_definition_index;
	byte unknown40[0x534 - 0x40];
	s_ctf_constants *constants;
};

/* The main globals tag names this multiplayer tag by index. */
struct s_mp_globals_tag
{
	byte unknown00[0xc];
	s_mp_globals_block *block;
};

static inline s_mp_globals_block *mp_globals_block()
{
	long index = g_globals_tag->index;

	return ((s_mp_globals_tag *)g_tag_instances[index & 0xffff].bytes)->block;
}

/* Returns the objective tag index, or NONE for an unknown choice or no active engine. */
static inline long engine_object_definition(long object_type)
{
	long definition_index = NONE;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		s_mp_globals_block *block = mp_globals_block();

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

/* Updates to the state of the multiplayer game engine. */

#ifndef GAME_ENGINE_STATE_SYNC_H
#define GAME_ENGINE_STATE_SYNC_H

#include "base_definitions.h"

class c_game_engine_entity_definition;
struct s_game_engine_globals_update;
struct s_bitstream;

/* Writes the names of the parts of an update into a text. */
void __fastcall game_engine_globals_describe_update(
	c_game_engine_entity_definition const *definition, dword const *flags, unsigned long size,
	char *buffer);

/* Reads an update and adds the bits of the parts it held to read. */
bool __fastcall game_engine_globals_read_update(
	c_game_engine_entity_definition const *definition, s_game_engine_globals_update *update,
	s_bitstream *stream, dword *read);

#endif

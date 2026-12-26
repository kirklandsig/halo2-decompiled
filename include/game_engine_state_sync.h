/* Reading the teams, round and clock sent to clients for every multiplayer game type. */

#ifndef GAME_ENGINE_STATE_SYNC_H
#define GAME_ENGINE_STATE_SYNC_H

#include "base_definitions.h"

class c_game_engine_entity_definition;
struct s_game_engine_globals_update;
struct s_bitstream;

/* Writes labels into a buffer of size bytes, including the terminator. The labels can disagree with the
   packet because this tests bit numbers as masks. It never labels the team mapping. */
void __fastcall game_engine_globals_describe_update(
	c_game_engine_entity_definition const *definition, dword const *flags, unsigned long size,
	char *buffer);

/* Reads the fields present and adds their bits to read, leaving absent fields alone.
   Returns false for inconsistent team masks or a team index outside 0 through 7. */
bool __fastcall game_engine_globals_read_update(
	c_game_engine_entity_definition const *definition, s_game_engine_globals_update *update,
	s_bitstream *stream, dword *read);

#endif

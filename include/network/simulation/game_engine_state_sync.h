/* Reads and describes the shared match state sent to clients for every multiplayer game type.
   It has the team mapping, round state, game finish flag, round number and round timer. */

#ifndef GAME_ENGINE_STATE_SYNC_H
#define GAME_ENGINE_STATE_SYNC_H

#include "base_definitions.h"

class c_game_engine_entity_definition;
struct s_game_engine_globals_update;
struct s_bitstream;

/* Writes the names of the groups in *flags into a buffer of size bytes, including the terminator. size must
   be at least 1. The names can disagree with the packet because this tests bit numbers as masks. The team
   mapping is never named. */
void __fastcall game_engine_globals_describe_update(
	c_game_engine_entity_definition const *definition, dword const *flags, unsigned long size,
	char *buffer);

/* Reads the update and returns true if the team mapping is absent or passes its checks.
   Adds the bits of the groups present to *read and leaves absent groups alone.
   Inconsistent team masks or a team index outside 0 through 7 stop the team mapping and make the
   function return false. Reading then goes on at the next bit without skipping the team indices left in
   the packet, so the remaining groups can come out wrong. They are still stored and added to *read. */
bool __fastcall game_engine_globals_read_update(
	c_game_engine_entity_definition const *definition, s_game_engine_globals_update *update,
	s_bitstream *stream, dword *read);

#endif

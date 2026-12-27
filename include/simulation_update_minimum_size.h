/* The simulation estimates how many bits the smallest pending match update needs. */

#ifndef SIMULATION_UPDATE_MINIMUM_SIZE_H
#define SIMULATION_UPDATE_MINIMUM_SIZE_H

#include "base_definitions.h"

class c_game_engine_entity_definition;

/* Returns the estimate for the smallest waiting group of a match update, or zero if none waits. The low five
   bits of *flags_pointer tell which groups of s_game_engine_globals_update wait. The estimate includes the
   five presence bits, which tell whether each group follows. The team estimate is fixed at 74 bits.
   A game type with fields of its own adds their presence bits to the result. */
long __fastcall game_engine_globals_minimum_update_bits(
	c_game_engine_entity_definition const *definition, dword *flags_pointer);

#endif

/* The simulation estimates how many bits the smallest pending match update needs. */

#ifndef SIMULATION_UPDATE_MINIMUM_SIZE_H
#define SIMULATION_UPDATE_MINIMUM_SIZE_H

#include "base_definitions.h"

class c_game_engine_entity_definition;

/* Returns the smallest estimate for a pending match update, including five presence bits,
   or zero if none are pending. The low five bits of *flags_pointer select pending groups
   in s_game_engine_globals_update. The team estimate is fixed at 74 bits.
   Each game type budgets for its extra fields separately. */
long __fastcall game_engine_globals_minimum_update_bits(
	c_game_engine_entity_definition const *definition, dword *flags_pointer);

#endif

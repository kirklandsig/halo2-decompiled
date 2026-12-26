/* The simulation estimates how many bits the smallest pending match update needs. Object updates
   look up damage settings in the model. */

#ifndef SIMULATION_UPDATE_MINIMUM_SIZE_H
#define SIMULATION_UPDATE_MINIMUM_SIZE_H

#include "base_definitions.h"

class c_game_engine_entity_definition;

/* The low five bits of *flags_pointer select pending groups in s_game_engine_globals_update.
   Returns the smallest estimate including five presence bits, or zero if none are pending.
   The team estimate is fixed at 74 bits. Each game type budgets for its extra fields separately. */
long __fastcall game_engine_globals_minimum_update_bits(
	c_game_engine_entity_definition const *definition, dword *flags_pointer);

/* Returns the address of the model's damage information, or zero for NONE or a missing model or block. */
long __fastcall object_get_damage_info(long object_index);

#endif

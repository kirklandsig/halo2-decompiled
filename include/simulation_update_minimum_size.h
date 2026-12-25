/* The size of the smallest part of an update that waits to be sent, for the state of a multiplayer match
   and for the state that all objects share. */

#ifndef SIMULATION_UPDATE_MINIMUM_SIZE_H
#define SIMULATION_UPDATE_MINIMUM_SIZE_H

#include "base_definitions.h"

class c_game_engine_entity_definition;

/* Estimates the smallest pending part of s_game_engine_globals_update, including five presence bits. */
long __fastcall game_engine_globals_minimum_update_bits(
	c_game_engine_entity_definition const *definition, dword *flags_pointer);

/* Gets the address of the damage info in the model of an object, or 0 when it has none. */
long __fastcall object_get_damage_info(long object_index);

#endif

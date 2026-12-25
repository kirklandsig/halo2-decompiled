/* The two passes over the module callbacks of the game state, one before a load and one after it. */

#ifndef GAME_STATE_MODULES_H
#define GAME_STATE_MODULES_H

#include "base_definitions.h"

/* Runs the callbacks 5 to 9 of the table, which get the game ready for its state to be overwritten. */
void __fastcall game_state_modules_call_before_load(dword flags);

/* Runs the callbacks 10 to 29 of the table, which bring everything outside the game state in line with it. */
void __fastcall game_state_modules_call_after_load(dword flags);

#endif

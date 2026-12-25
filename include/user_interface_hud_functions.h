/* The hud functions: values that the widgets and shaders of the hud read by name while they are drawn,
   such as a color, an opacity or a part of the player's emblem. */

#ifndef USER_INTERFACE_HUD_FUNCTIONS_H
#define USER_INTERFACE_HUD_FUNCTIONS_H

#include "base_definitions.h"

struct s_interface_function_context;

/* The name's string ID selects the local user's HUD style, a draw input, a quantity in 64ths or a player
   appearance value. */
real __stdcall new_hud_function_evaluate(long context, long name);

/* Sets up the hud's function context, which belongs to no object and takes its values from
   new_hud_function_evaluate. */
void __fastcall new_hud_function_context_initialize(void);

extern s_interface_function_context g_new_hud_function_context;

#endif

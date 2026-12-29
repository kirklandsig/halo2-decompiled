/* HUD widgets and shaders look up draw inputs, HUD style and player emblem values by name. */

#ifndef USER_INTERFACE_HUD_FUNCTIONS_H
#define USER_INTERFACE_HUD_FUNCTIONS_H

#include "base_definitions.h"

struct s_shader_input_context;

/* The shader context for the bitmaps and texts of the HUD. */
extern s_shader_input_context g_new_hud_function_context;

/* Returns the current view's value for the given string ID. _hud_function_level_range_fraction gives
   level_range_index divided by 64. The emblem widget stores the index of the range that contains the player's
   level or NONE if it has no range. With no player selected, appearance comes from the HUD. Unknown names return 1.
   The callback ignores context. */
real __stdcall new_hud_function_evaluate(long context, long name);

/* Sets up g_new_hud_function_context, which belongs to no object, to look values up with new_hud_function_evaluate. */
void __fastcall new_hud_function_context_initialize(void);

#endif

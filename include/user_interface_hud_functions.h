/* HUD widgets and shaders look up draw inputs, HUD style and player emblem values by name. */

#ifndef USER_INTERFACE_HUD_FUNCTIONS_H
#define USER_INTERFACE_HUD_FUNCTIONS_H

#include "base_definitions.h"

struct s_shader_input_context;

extern s_shader_input_context g_new_hud_function_context;

/* Return the current view's value for the given string ID. The quantity fraction is the HUD's
   quantity divided by 64. The emblem widget puts its bitmap index there. With no player selected,
   appearance comes from the HUD. Unknown names return 1. The callback ignores context. */
real __stdcall new_hud_function_evaluate(long context, long name);

/* Installs the lookup in a shader context with no object. */
void __fastcall new_hud_function_context_initialize(void);

#endif

#ifndef NEW_HUD_FUNCTIONS_H
#define NEW_HUD_FUNCTIONS_H

/* The hud functions: values that the widgets and shaders of the hud read by name, such as a color or the
   opacity of what is being drawn. src/user_interface_hud_functions.cpp evaluates them. */

#include <stddef.h>
#include "base_definitions.h"
#include "player_team_colors.h"

/* the parts of the hud's game state (g_new_hud_state) that new_hud_function_evaluate reads: the player whose
   colors the hud uses, the appearance used when there is no such player, and a value kept in 64ths */
struct s_new_hud_function_inputs
{
	byte unknown00[0x1b4];
	long player_index;
	byte unknown1b8[0x1c0 - 0x1b8];
	s_player_appearance appearance;
	short quantity;
};

typedef char assert_new_hud_player_offset[(offsetof(s_new_hud_function_inputs, player_index) == 0x1b4) ? 1 : -1];
typedef char assert_new_hud_appearance_offset[(offsetof(s_new_hud_function_inputs, appearance) == 0x1c0) ? 1 : -1];
typedef char assert_new_hud_quantity_offset[(offsetof(s_new_hud_function_inputs, quantity) == 0x1d0) ? 1 : -1];

real __stdcall new_hud_function_evaluate(long context, long name);
void new_hud_function_context_initialize(void);

#endif

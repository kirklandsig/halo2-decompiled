// @flags /O1 /Ob1 /arch:SSE /Gr
/* The hud functions: values that the widgets and shaders of the hud read by name while they are drawn, such
   as a color, an opacity or a part of the player's emblem. The function context hands them to the shaders. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "player_team_colors.h"
#include "new_hud_functions.h"
#include "layout_checks.h"
#include "user_interface_hud_functions.h"
#include "hs_game_evaluators.h"
#include "new_hud_player_style.h"
#include "player_lifecycle.h"
#include "fullscreen_passes.h"

/* The name's string ID selects the local user's HUD style, a draw input, a quantity in 64ths
   or a player appearance value. With no player index, the HUD uses its stored appearance.
   Unknown names return 1. The context parameter is unused. */
// @retail 0x22ace7
real __stdcall new_hud_function_evaluate(long context, long name)
{
	real result = 1.0f;
	switch (name)
	{
	case 0x090005ce:
		result = new_hud_is_alternate_style(g_render_view_storage.view_context.local_user) ? 1.0f : 0.0f;
		break;
	case 0x0a0005cf:
		result = g_interface_draw_inputs.widget_inputs[0];
		break;
	case 0x0a0005d0:
		result = g_interface_draw_inputs.widget_inputs[1];
		break;
	case 0x0a0005d1:
		result = g_interface_draw_inputs.widget_inputs[2];
		break;
	case 0x0a0005d2:
		result = g_interface_draw_inputs.widget_inputs[3];
		break;
	case 0x0c0005cb:
		result = g_interface_draw_inputs.marker_opacity;
		break;
	case 0x0c0005cc:
		result = g_interface_draw_inputs.icon_timer_fraction;
		break;
	case 0x0d0005ca:
		result = g_interface_draw_inputs.marker_input;
		break;
	case 0x0e0005cd:
		result = g_interface_draw_inputs.marker_fill_fraction;
		break;
	case 0x11000600:
		result = ((s_new_hud_globals *)g_new_hud_state)->quantity * (1.0f / 64.0f);
		break;
	case 0x0d0005ff:
	case 0x170005fa:
	case 0x170005fb:
	case 0x180005fc:
	case 0x1d0005fd:
	case 0x1d0005fe:
		{
			s_new_hud_globals *inputs = (s_new_hud_globals *)g_new_hud_state;
			if (inputs->player_index != NONE)
				player_get_function_value(inputs->player_index, name, &result);
			else
				player_appearance_get_function_value(name, &inputs->appearance, &result);
		}
		break;
	}
	return result;
}

/* HUD shaders call evaluate to look up a value by name. */
struct s_interface_function_context
{
	long index;
	real (__stdcall *evaluate)(long context, long name);
	byte unknown08[0x70];
};

s_interface_function_context g_new_hud_function_context;

/* Sets up the hud's function context, which belongs to no object and takes its values from
   new_hud_function_evaluate. */
// @retail 0x22a648
void new_hud_function_context_initialize(void)
{
	render_context_initialize(&g_new_hud_function_context);
	g_new_hud_function_context.index = NONE;
	g_new_hud_function_context.evaluate = new_hud_function_evaluate;
}

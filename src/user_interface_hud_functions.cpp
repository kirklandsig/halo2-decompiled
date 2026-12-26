// @flags /O1 /Ob1 /arch:SSE /Gr
/* The hud functions: values that the widgets and shaders of the hud read by name while they are drawn, such
   as a color, an opacity or a part of the player's emblem. The function context hands them to the shaders. */

#include "string_handles.h"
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

#define k_hud_quantity_divisor 64.0f

/* The name's string ID selects the local user's HUD style, a draw input, a quantity in 64ths
   or a player appearance value. With no player index, the HUD uses its stored appearance.
   Unknown names return 1. The context parameter is unused. */
// @retail 0x22ace7
real __stdcall new_hud_function_evaluate(long context, long name)
{
	real result = 1.0f;
	switch (name)
	{
	case _hud_function_alternate_style:
		result = new_hud_is_alternate_style(g_render_view_storage.view_context.local_user) ? 1.0f : 0.0f;
		break;
	case _hud_function_widget_input_0:
		result = g_interface_draw_inputs.widget_inputs[0];
		break;
	case _hud_function_widget_input_1:
		result = g_interface_draw_inputs.widget_inputs[1];
		break;
	case _hud_function_widget_input_2:
		result = g_interface_draw_inputs.widget_inputs[2];
		break;
	case _hud_function_widget_input_3:
		result = g_interface_draw_inputs.widget_inputs[3];
		break;
	case _hud_function_marker_opacity:
		result = g_interface_draw_inputs.marker_opacity;
		break;
	case _hud_function_icon_timer_fraction:
		result = g_interface_draw_inputs.icon_timer_fraction;
		break;
	case _hud_function_marker_input:
		result = g_interface_draw_inputs.marker_input;
		break;
	case _hud_function_marker_fill_fraction:
		result = g_interface_draw_inputs.marker_fill_fraction;
		break;
	case _hud_function_quantity_fraction:
		result = ((s_new_hud_globals *)g_new_hud_state)->quantity * (1.0f / k_hud_quantity_divisor);
		break;
	case _hud_function_appearance_one:
	case _hud_function_emblem_foreground:
	case _hud_function_emblem_background:
	case _hud_function_appearance_bit_0_clear:
	case _hud_function_appearance_bit_1_sign:
	case _hud_function_appearance_bit_2_sign:
		{
			s_new_hud_globals *hud_globals = (s_new_hud_globals *)g_new_hud_state;
			if (hud_globals->player_index != NONE)
				player_get_function_value(hud_globals->player_index, name, &result);
			else
				player_appearance_get_function_value(name, &hud_globals->appearance, &result);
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

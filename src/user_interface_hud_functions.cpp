// @flags /O1 /Ob1 /arch:SSE /Gr
/* USER_INTERFACE_HUD_FUNCTIONS.CPP: the named values the new hud draws
   with, and the function context that hands them to its shaders (named to
   link after unknown_*.cpp, which keeps 0x73360 matching) */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "player_team_colors.h"
#include "new_hud_functions.h"
#include <stddef.h>

/* the hud's draw inputs, cleared each map: the color at 0x30 and the
   values before it are set by whatever is drawing, the per-user values by
   new_hud_set_opacity */
struct s_shader_player_values
{
	byte unknown00[0x18];
	real value18;
	real marker_opacity;
	real icon_timer_fraction;
	real marker_fill_fraction;
	byte unknown28[8];
	color4f color;
	byte unknown40[0x30];
	real user_values[4];
};

extern s_shader_player_values g_interface_draw_inputs;
struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

typedef char check_interface_value_view_size[sizeof(s_shader_player_values) == 0x80 ? 1 : -1];
typedef char check_interface_color_offset[offsetof(s_shader_player_values, color) == 0x30 ? 1 : -1];

bool new_hud_is_alternate_style(long local_player_index);
bool player_get_function_value(long player_index, long name, real *value);
bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value);

/* the value of the hud function name (a string id): the draw inputs, the
   shown player's own values, or 1 */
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
		result = g_interface_draw_inputs.color.alpha;
		break;
	case 0x0a0005d0:
		result = g_interface_draw_inputs.color.red;
		break;
	case 0x0a0005d1:
		result = g_interface_draw_inputs.color.green;
		break;
	case 0x0a0005d2:
		result = g_interface_draw_inputs.color.blue;
		break;
	case 0x0c0005cb:
		result = g_interface_draw_inputs.marker_opacity;
		break;
	case 0x0c0005cc:
		result = g_interface_draw_inputs.icon_timer_fraction;
		break;
	case 0x0d0005ca:
		result = g_interface_draw_inputs.value18;
		break;
	case 0x0e0005cd:
		result = g_interface_draw_inputs.marker_fill_fraction;
		break;
	case 0x11000600:
		result = ((s_new_hud_function_inputs *)g_new_hud_state)->quantity * (1.0f / 64.0f);
		break;
	case 0x0d0005ff:
	case 0x170005fa:
	case 0x170005fb:
	case 0x180005fc:
	case 0x1d0005fd:
	case 0x1d0005fe:
		{
			s_new_hud_function_inputs *inputs = (s_new_hud_function_inputs *)g_new_hud_state;
			if (inputs->player_index != NONE)
				player_get_function_value(inputs->player_index, name, &result);
			else
				player_appearance_get_function_value(name, &inputs->appearance, &result);
		}
		break;
	}
	return result;
}

/* the function context the hud draws with: its values come from
   new_hud_function_evaluate */
struct s_interface_function_context
{
	long index;
	real (__stdcall *evaluate)(long context, long name);
	byte unknown08[0x70];
};

s_interface_function_context g_new_hud_function_context;
void render_context_initialize(s_interface_function_context *context);

/* sets up the hud's function context */
// @retail 0x22a648
void new_hud_function_context_initialize(void)
{
	render_context_initialize(&g_new_hud_function_context);
	g_new_hud_function_context.index = NONE;
	g_new_hud_function_context.evaluate = new_hud_function_evaluate;
}

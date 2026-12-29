// @flags /O2 /arch:SSE /Gr
/* Draws a message at the center of the player's safe area and the panel behind it. The safe area is
   the part of the view inside the margins for a television's edges and the lines of a split screen.
   Start at player_hint_draw. It chooses a betrayal prompt (after a teammate kills the player or helps kill them), a
   scripted
   message or the control hint selected in player_hints.cpp. player_hint_draw_background draws the panel
   when available and tells the caller whether to draw the text. player_hint_build_quad gives the corners
   of each piece of the panel. */

#include "hs_game_evaluators.h"
#include "hud_status.h"
#include "first_person_users.h"
#include "bitmap_sequences.h"
#include "player_datum.h"
#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include <limits.h>
#include <wchar.h>
#include "interface_draw_inputs.h"
#include "slot_handler.h"
#include "game_engine_shared_rules.h"
#include "player_hint_drawing.h"
#include "render_device.h"
#include "player_betrayal_limits.h"
#include "player_betrayal_prompt.h"
#include "render_queue.h"
#include "interface_bitmap_quad.h"
#include "ui_widget_base.h"
#include "player_hint_state.h"
#include "shader_external_vector.h"
#include "new_hud_state_and_layouts.h"
#include "localized_string_tables.h"
#include "user_interface_text_parser.h"
#include "new_hud_player_style.h"
#include "text_layout.h"
#include "player_hints.h"
#include "render_view_storage.h"
#include "string_handles.h"

void player_hint_build_quad(short_rectangle2d const *bounds, point2f *points, long first_corner);

#define k_hint_alternate_red 0.9647059f
#define k_hint_alternate_green 0.8627451f
#define k_hint_default_red 0.7137255f
#define k_hint_default_green 0.85882354f

enum
{
	k_hint_panel_inset = 8,
	k_hint_edge_width = 10,
	k_hint_panel_image = 0,
	k_hint_full_screen_font = 6,
	k_hint_split_screen_font = 5,
	k_hint_center_alignment = 2,
	k_hint_horizontal_padding = 5,
	k_hint_vertical_padding = 1
};

// Draws the panel in the player's HUD style and returns true if the caller should draw the text.
// bounds holds the padded text, measured from the top left corner of the view.
// An unset shader or bitmap allows text alone. With all of them set, a texture that is not ready hides both.
// @retail 0x1e9140
bool __stdcall player_hint_draw_background(short_rectangle2d const *bounds)
{
	s_hud_globals_definition *definition = g_hud_tag_settings;
	long shader_index = definition->hint_shader_index;
	// Read the four bitmap references from hint_panel or alternate_hint_panel.
	// The corner bitmap covers the upper left and lower right. The diagonal bitmap covers the other
	// two corners. The edge bitmap covers all four sides. The center bitmap fills the panel.
	// The byte base lets the compiler select offsets before loading the four tag indices to match the original's code.
	byte *hud_settings_bytes = (byte *)definition;
	bool result = true;
	long diagonal, corner, edge, center;
	bool alternate = false;

	// Choose the texture set for this view.
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			// As in PLAYER_DATUM_AT, the current handle needs no identifier check.
			// The written-out product keeps the byte offset signed.
			s_player_datum *player = (s_player_datum *)(g_player_records->data +
				(player_index & k_player_slot_mask) * (long)sizeof(s_player_datum));
			alternate = player->settings.representation_byte == _campaign_representation_alternate_hud ||
				player->settings.representation_byte == _multiplayer_representation_alternate_hud;
		}
	}
	if (alternate)
	{
		corner = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.corner.tag_index));
		diagonal = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.diagonal.tag_index));
		edge = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.edge.tag_index));
		center = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.center.tag_index));
	}
	else
	{
		corner = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, hint_panel.corner.tag_index));
		diagonal = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, hint_panel.diagonal.tag_index));
		edge = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, hint_panel.edge.tag_index));
		center = *(long *)(hud_settings_bytes + (long)offsetof(s_hud_globals_definition, hint_panel.center.tag_index));
	}

	// Request all four textures before drawing any part of the panel.
	if (shader_index != NONE && corner != NONE && diagonal != NONE && edge != NONE && center != NONE)
	{
		// Texture prediction takes the bitmap data view of the first element in each tag.
		s_bitmap_data *corner_bitmap = (s_bitmap_data *)g_tag_instances[corner & k_tag_index_mask].bitmap->bitmaps;
		s_bitmap_data *diagonal_bitmap = (s_bitmap_data *)g_tag_instances[diagonal & k_tag_index_mask].bitmap->bitmaps;
		s_bitmap_data *edge_bitmap = (s_bitmap_data *)g_tag_instances[edge & k_tag_index_mask].bitmap->bitmaps;
		s_bitmap_data *center_bitmap = (s_bitmap_data *)g_tag_instances[center & k_tag_index_mask].bitmap->bitmaps;
		if (!bitmap_predict_texture(corner_bitmap))
			result = false;
		if (!bitmap_predict_texture(diagonal_bitmap))
			result = false;
		if (!bitmap_predict_texture(edge_bitmap))
			result = false;
		if (!bitmap_predict_texture(center_bitmap))
			result = false;
		if (result)
		{
			// Inset the text bounds and translate them into screen coordinates.
			short_rectangle2d inner;
			inner.left = bounds->left + k_hint_panel_inset;
			inner.top = bounds->top + k_hint_panel_inset;
			inner.right = bounds->right - k_hint_panel_inset;
			inner.bottom = bounds->bottom - k_hint_panel_inset;
			inner.left += g_render_view_storage.camera.left;
			inner.right += g_render_view_storage.camera.left;
			inner.bottom += g_render_view_storage.camera.top;
			inner.top += g_render_view_storage.camera.top;

			// Fill the center with the whole texture.
			short_rectangle2d piece = inner;
			// The renderer takes the four points as a quad and the part of the texture as a rectangle, here in the
			// order of s_float_rect: x0, x1, y0 and y1. From 0 to 1 is the whole texture.
			// Each draw uses image zero, the first image in its bitmap tag.
			real texture_bounds[4];
			texture_bounds[0] = 0.0f;
			texture_bounds[1] = 1.0f;
			texture_bounds[2] = 0.0f;
			texture_bounds[3] = 1.0f;
			point2f points[k_quad_corner_count];
			player_hint_build_quad(&piece, points, _quad_top_left);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				center, k_hint_panel_image, shader_index);

			// Rotate the edge texture for each side. For this piece and the seven that follow, the order of
			// the stores and the calls written out in full stand to match the original's code.
			short top = inner.top - k_hint_edge_width;
			piece.top = top;
			piece.left = inner.left;
			piece.right = inner.right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, _quad_top_left);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				edge, k_hint_panel_image, shader_index);
			piece.top = inner.bottom;
			short bottom = inner.bottom + k_hint_edge_width;
			piece.bottom = bottom;
			piece.left = inner.left;
			piece.right = inner.right;
			player_hint_build_quad(&piece, points, _quad_bottom_right);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				edge, k_hint_panel_image, shader_index);
			short left = inner.left - k_hint_edge_width;
			piece.left = left;
			piece.bottom = inner.bottom;
			piece.top = inner.top;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, _quad_top_right);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				edge, k_hint_panel_image, shader_index);
			short right = inner.right + k_hint_edge_width;
			piece.right = right;
			piece.bottom = inner.bottom;
			piece.left = inner.right;
			piece.top = inner.top;
			player_hint_build_quad(&piece, points, _quad_bottom_left);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				edge, k_hint_panel_image, shader_index);

			// Opposite corners share a texture, rotated half a turn.
			piece.left = left;
			piece.top = top;
			piece.right = inner.left;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, _quad_top_left);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				corner, k_hint_panel_image, shader_index);
			piece.top = inner.bottom;
			piece.right = right;
			piece.bottom = bottom;
			piece.left = inner.right;
			player_hint_build_quad(&piece, points, _quad_bottom_right);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				corner, k_hint_panel_image, shader_index);
			piece.left = inner.right;
			piece.top = top;
			piece.right = right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, _quad_top_left);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				diagonal, k_hint_panel_image, shader_index);
			piece.left = left;
			piece.top = inner.bottom;
			piece.bottom = bottom;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, _quad_bottom_right);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)texture_bounds,
				diagonal, k_hint_panel_image, shader_index);
		}
	}
	return result;
}

extern long g_render_player_view_count;

/* Returns the HUD opacity for a local user, or 1 for an index outside the four user slots. */
PRIVATE inline real player_hint_get_view_alpha(long local_user_index)
{
	real result;
	if (local_user_index >= 0 && local_user_index < k_hud_user_count)
		result = g_interface_draw_inputs.hud_opacity[local_user_index];
	else
		result = 1.0f;
	return result;
}

// Draws one message at the center of the player's safe area.
// A betrayal prompt takes priority over a message that a script has set and switched on. Without either, the
// selected control hint appears in its active and grace periods until its display limit.
// Only the first that applies is used, so if its text is empty, nothing is drawn.
// Disabling hints suppresses all three.
// The caller must pass a local user slot. NONE skips only the betrayal check. The control hint still
// uses it as an index.
// @retail 0x1e6fe0
void player_hint_draw(long local_user_index)
{
	s_player_hint_globals *globals = g_player_hint_globals;
	if (!globals->hints_enabled)
		return;
	word text[k_engine_text_capacity];
	word temporary[k_engine_text_capacity];
	text[0] = 0;
	bool show_betrayal_prompt = false;

	// A betrayal prompt takes precedence even if its text turns out to be empty.
	if (local_user_index != NONE)
	{
		// The lookup is written out to match the original's code.
		long player_index = g_local_player_assignments->players_by_user[local_user_index];
		long betrayer_player_index;
		if (player_index != NONE && game_engine_has_betrayal_prompt(player_index, &betrayer_player_index))
		{
			// The text's token for the betrayer's name reads the player from here (parse_hud_betraying_player).
			g_new_hud_state->betrayer_player_index = betrayer_player_index;
			temporary[0] = 0;
			if (player_can_boot_betrayer(player_index))
				hud_get_message_text(g_hud_tag_settings->boot_betrayer_prompt, temporary);
			else
				hud_get_message_text(g_hud_tag_settings->betrayal_message, temporary);
			wcsncpy((wchar_t *)text, (wchar_t const *)temporary, k_engine_text_capacity - 1);
			text[k_engine_text_capacity - 1] = 0;
			parse_text_substitutions(text, k_engine_text_capacity);
			g_new_hud_state->betrayer_player_index = NONE;
			show_betrayal_prompt = true;
		}
	}

	// A scripted message hides the control hint but does not stop player_hint_update from choosing and timing hints.
	// With no message set (_string_id_none or NONE), the hint appears even if the script's override is on.
	if (!show_betrayal_prompt)
	{
		long string_handle;
		if (globals->is_hint_overridden && globals->scripted_hint_string_id != _string_id_none &&
			globals->scripted_hint_string_id != NONE)
			string_handle = globals->scripted_hint_string_id;
		else
		{
			s_player_hint_state *players = globals->players;
			// The user's entry is looked up three times to match the original's code.
			long index = players[local_user_index].current_hint_index;
			s_player_hint_state *state = &players[local_user_index];
			if (index == NONE)
				return;
			s_player_hint_transition *transition = &players[local_user_index].transitions[index];
			// A hint can stay visible for a grace period after its conditions end.
			if (transition->state != _hint_active && transition->state != _hint_grace_period)
				return;
			s_player_hint_definition *entry = player_hint_get_definition(index);
			if (!entry)
				return;
			// The limit covers active and grace time in seconds. Zero means unlimited.
			word display_limit_seconds = entry->display_limit_seconds;
			if (display_limit_seconds && g_game_time_globals->ticks_per_second * display_limit_seconds <= state->elapsed_ticks)
				return;
			string_handle = player_hint_get_string_id(state->current_hint_index);
		}
		temporary[0] = 0;
		if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
			localized_text_copy(g_hud_tag_settings->string_list, string_handle, temporary);
		wcsncpy((wchar_t *)text, (wchar_t const *)temporary, k_engine_text_capacity - 1);
		text[k_engine_text_capacity - 1] = 0;
		parse_text_substitutions(text, k_engine_text_capacity);
	}
	if (!text[0])
		return;

	// Choose the font by the number of player views and the color by the HUD style.
	color4f shadow_color = *(color4f const *)g_color_argb_black;
	long font = g_render_player_view_count <= 1 ? k_hint_full_screen_font : k_hint_split_screen_font;
	color4f color;
	bool alternate = new_hud_is_alternate_style(g_render_view_storage.view_context.local_user);
	if (alternate)
	{
		color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
		color.red = k_hint_alternate_red;
		color.green = k_hint_alternate_green;
	}
	else
	{
		color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
		color.red = k_hint_default_red;
		color.green = k_hint_default_green;
	}
	color.blue = 1.0f;
	shadow_color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
	text_set_style(font, NONE, k_hint_center_alignment, 0, &color, &shadow_color);
	text_set_color(&color);

	// Measure without clipping, then center the padded text in the safe area. The result is measured from the
	// top left corner of the view.
	short_rectangle2d limits;
	limits.left = SHRT_MIN;
	limits.top = SHRT_MIN;
	limits.right = SHRT_MAX;
	limits.bottom = SHRT_MAX;
	short_rectangle2d ink_bounds, line_bounds;
	text_measure_string(text, &limits, &ink_bounds, &line_bounds, 1.0f);
	long center_x = (g_render_view_storage.camera.safe_area.left + g_render_view_storage.camera.safe_area.right) / 2 -
		g_render_view_storage.camera.left;
	long center_y = (g_render_view_storage.camera.safe_area.top + g_render_view_storage.camera.safe_area.bottom) / 2 -
		g_render_view_storage.camera.top;
	long half_width = (short)(ink_bounds.right - ink_bounds.left) / 2 + k_hint_horizontal_padding;
	long half_height = (short)(ink_bounds.bottom - ink_bounds.top) / 2 + k_hint_vertical_padding;
	limits.left = (short)(center_x - half_width);
	limits.top = (short)(center_y - half_height);
	limits.right = (short)(center_x + half_width);
	limits.bottom = (short)(center_y + half_height);

	// While a texture of the panel is not ready, neither the panel nor the text appears.
	if (player_hint_draw_background(&limits))
		text_draw_string(&limits, text, NULL, NULL, 0, 1.0f, 0, NULL);
}

/* Writes the four corners of a rectangle, for one piece of the hint panel. first_corner selects where the top left corner
   falls in the clockwise sequence of points, rotating the texture in quarter turns.
   The point pointers match the original's code. */
// @retail 0x1e90b0
void player_hint_build_quad(const short_rectangle2d *bounds, point2f *points, long first_corner)
{
	real left = (real)bounds->left;
	real right = (real)bounds->right;
	real top = (real)bounds->top;
	real bottom = (real)bounds->bottom;
	point2f *point = &points[first_corner % k_quad_corner_count];
	point->x = left;
	point->y = top;
	point = &points[(first_corner + 1) % k_quad_corner_count];
	point->x = right;
	point->y = top;
	point = &points[(first_corner + 2) % k_quad_corner_count];
	point->x = right;
	point->y = bottom;
	point = &points[(first_corner + 3) % k_quad_corner_count];
	point->x = left;
	point->y = bottom;
}

// @flags /O1 /Oi /arch:SSE /Gr
/* Many of the game's smaller menus: profiles and their settings, game variants, campaigns, playlists, teams, squads,
   feedback, the passcode, notifications and the Y menu for friends, clans and messages. The file also draws images,
   player emblems and previews of 3D models, fills the loading bar of a campaign, and probes the connection after an
   online sign-in to estimate its bandwidth.
   Start with c_profile_variant_menu::handle_item for settings, c_campaign_options_list for campaigns,
   y_menu_player_update_actions for the Y menu and c_ui_image::render for images.

   Screens, lists, rows, labels and images are all widgets, the elements of a menu. A screen opens on a channel, the
   layer for its kind of screen, in a window slot there: a controller's own window or the one that all share.
   Most loaders create and queue a screen. get_load_proc lets menu history reopen it.
   A list keeps its entries as records in a pool. bind_item_row fills a row from its record. handle_item acts on
   the choice, and its item argument points to the index of the chosen record. In a list with fixed rows the low half
   of that index is the number of the row.

   The c_widget casts use the alternate list view in ui_widget_base.h. Qualified calls forward to c_ui_item_list.
   Several loaders store an unused screen tag in a volatile local to match the original's code. */

#include "saved_game_variant_types.h"
#include "render_pass_states.h"
#include "settings_menu_rows.h"
#include "gamepad_preferences.h"
#include "online_player_status_texts.h"
#include "xbox_live_message_send_screen.h"
#include "game_loop.h"
#include "object_kinds.h"
#include "object_datum.h"
#include "layout_checks.h"
#include "object_tag_definitions.h"
#include "string_handles.h"
#include "bitmap_sequences.h"
#include <string.h>
#include "visible_geometry_list.h"
#include "visibility_query_record.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "x87_round.h"
#include <xtl.h>
#include "globals.h"
#include "screen_widgets.h"
#include "progress_screen.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"
#include "player_slot_online_status.h"
#include "online_y_menu_selected_player.h"
#include "online_y_menu.h"
#include "network_qos.h"
#include "profile_select_screen.h"
#include "player_slot_sign_in.h"
#include "player_slots.h"
#include "player_model_names.h"

#include "window_manager.h"
#include "ui_drawing_and_resources.h"
#include "record_pool.h"
#include "squad_settings_screen.h"
#include "list_widget_navigation.h"
#include "unicode_strings.h"
#include "ui_widgets.h"
#include "ui_definition.h"
#include "screen_widget_core.h"
#include "bitmap_tag_lookups.h"
#include "menu_screens.h"
#include "profile_and_variant_screens.h"
#include "player_slot_state.h"
#include "signin_screen.h"
#include "game_state_profile_file.h"
#include "async.h"
#include "input_gamepads.h"
#include "session_lobby.h"
#include "online_presence.h"
#include "online_feedback.h"
#include "online_clan_name_cache.h"
#include "online_logon.h"
#include "cached_language.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "matchmaking_hopper_list.h"
#include "matchmaking_hopper.h"
#include "saved_game_catalog.h"
#include "saved_game_storage.h"
#include "network_session_leader_query.h"
#include "network_session_records.h"
#include "session_lobby_hosting.h"
#include "party_and_match_sessions.h"
#include "session_local_users.h"
#include "saved_game_storage_blocks.h"
#include "screen_text_entry.h"
#include "network_session_screens.h"
#include "dialog_callbacks.h"
#include "window_manager_events.h"
#include "online_player_actions.h"
#include "friends_and_clan_lists.h"
#include "online_teams.h"
#include "game_engine_shared_rules.h"
#include "online_mutelist.h"
#include "location_queries.h"
#include "object_base_type.h"
#include "unit_animation_control.h"
#include "animation_state.h"
#include "object_regions.h"
#include "render_lights_shadows_sky.h"
#include "main_menu_music.h"
#include "map_tags_and_load_progress.h"
#include "online_messages.h"
#include "render_device.h"
#include "resource_requests.h"
#include "loading.h"
#include "hs_game_evaluators.h"
#include "new_hud_state_and_layouts.h"
#include "hud_status.h"
#include "interface_bitmap_quad.h"
#include "player_hud_markers.h"
#include "scoreboard_cells.h"
#include "visibility_object_lists.h"
#include "object_memory_and_update.h"
#include "dynamic_lights.h"
#include "vector_magnitudes.h"
#include "render_visibility_lists.h"
#include "visible_geometry_parts.h"
#include "render_single_views.h"
#include "screen_ids.h"
#include "text_layout.h"
#include "window_manager_variables.h"
#include "port_differences.h"

c_ui_screen *__stdcall level_select_screen_load_campaign(s_screen_parameters *parameters);
c_ui_screen *__stdcall level_select_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall campaign_loading_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall profile_select_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_game_engine_type_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_game_engine_type_screen_load_create(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_game_engine_type_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_game_engine_type_screen_load_with_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_appear_offline_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall voice_mask_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall voice_output_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_member_privileges_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall controller_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall multiplayer_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall subtitle_setting_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_empty(s_screen_parameters *parameters);
c_ui_screen *__stdcall multiple_choice_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load_after_variant(s_screen_parameters *parameters);
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters);
c_ui_screen *__stdcall difficulty_screen_load_squad(s_screen_parameters *parameters);

/* An s_widget_item says what one group of widgets shows, such as a player's name and level. Its flags tell which fields
   are set, and the getters below give a default for a field that is not. widget_group_apply_item uses them to choose
   what to show. For text it tries a string ID, then inline text, then a pointer. */

// Returns the item's text pointer, or zero if it has none.
// @retail 0x2b014f
long widget_item_record_text_pointer(s_widget_item *item)
{
	return item->has_display_text ? item->display_text : 0;
}

// Returns the string ID of the item's text, or NONE.
// @retail 0x2b015b
long widget_item_get_text_id(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_text_string_id) ? item->text_string_id : NONE;
}

// Returns the item's team index, or NONE.
// @retail 0x2b016d
long widget_item_get_team(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_team_index) ? item->team_index : NONE;
}

// Returns true if the item requests default colors. When the item supplies a player's appearance,
// these colors make the first two tints white even if the player has a team.
// Without an appearance, the group ignores this flag and uses the team color for the first tint if available.
// @retail 0x2b0180
bool widget_item_uses_default_colors(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_default_colors_flag) ? item->uses_default_colors : false;
}

// Returns true if the item requests placeholder images and labels, as a new profile does.
// @retail 0x2b0191
bool widget_item_shows_placeholder(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_placeholder_flag) ? item->shows_placeholder : false;
}

// Sets which icon the item shows for a value such as a player's level. The interface settings divide the levels into
// ranges, and the index of the range is the frame of its icon. NONE hides the icon.
// @retail 0x2b01b5
void widget_item_set_range(s_widget_item *item, short range)
{
	item->range_index = range;
	if (range != NONE)
		item->flags |= k_widget_item_has_range_flag;
	else
		item->flags &= ~k_widget_item_has_range_flag;
}

// Returns the item's range index, or NONE to hide the range icon.
// @retail 0x2b01c7
long widget_item_get_range(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_range_index) ? item->range_index : NONE;
}

// Gives the frame of the item's color icon. Color icon frames start at 1. If the item specifies no frame, the group
// treats 0 as the first image.
// @retail 0x2b01da
long widget_item_get_color_icon_frame(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_color_icon_frame) ? item->color_icon_frame : 0;
}

// Selects a frame from the widget's bitmap tag. An invalid frame leaves the selection unchanged.
// A bitmap supplied by the screen still takes priority over the selected frame.
// @retail 0x2b0a14
void bitmap_widget_set_frame(c_ui_image *widget, short frame_index)
{
	long tag_index = widget->definition->tag_index;

	if (tag_index != NONE && frame_index >= 0)
	{
		s_bitmap_tag *tag = g_tag_instances[tag_index & k_tag_index_mask].bitmap;

		if (frame_index < tag->bitmap_count)
			widget->frame_index = frame_index;
	}
}

// Tells whether the image is left out of its parent's bounds. The parent skips such an image when it measures its
// children.
// @retail 0x2b0a48
bool bitmap_widget_is_excluded_from_bounds(c_ui_image *widget)
{
	s_bitmap_block *definition = widget->definition;

	return definition ? TEST_FIELD_BIT(definition->excluded_from_bounds) : false;
}

// Tells whether the image's frame shows where its row is relative to the row with the focus. If so, frame 0 marks the
// focused row, 1 a row before it and 2 a row after it. Without focus every row uses frame 1.
// @retail 0x2b0a57
bool bitmap_widget_has_focus_frames(c_ui_image *widget)
{
	s_bitmap_block *definition = widget->definition;

	return definition ? TEST_FIELD_BIT(definition->has_focus_frames) : false;
}

// Tells whether the widget draws a solid bar in place of an image.
// @retail 0x2b0a68
long bitmap_widget_is_progress_bar(c_ui_image *widget)
{
	s_bitmap_block *definition = widget->definition;

	return definition && (definition->flags & k_bitmap_is_progress_bar_flag);
}

void __stdcall bitmap_widget_draw_bitmap(c_ui_image *widget, long screen_rect_address);
void __stdcall bitmap_widget_draw_progress_bar(c_ui_image *widget, long screen_rect_address);

#include "window_channels.h"

enum { k_widget_number_text_capacity = 16, k_clamp_to_image_edges = 1 };
#define k_widget_color_channel_scale 255.0f /* full intensity in one color byte */

/* The debug display draws an orange definition index and outline on screen images outside
   the background channel. The index uses the first font (0), no text flags (0) and no style (NONE).
   Progress bars require right > left and bottom > top for both, though widget coordinates normally
   increase upward. Other images need nonzero width and height only for the label. */
color3f const *g_color_rgb_orange = &g_color_opaque_orange.rgb;
color4f const *g_color_argb_orange = &g_color_opaque_orange;

// Draws the widget as a solid bar. The image update sets the bar's width. The bar uses the interface color or opaque
// white by default.
// @retail 0x2b07e2
void __stdcall bitmap_widget_draw_progress_bar(c_ui_image *widget, long screen_rect_address)
{
	s_ui_globals_definition *globals = ui_definition_get();
	// the bar's color
	dword alpha = (long)(globals ? globals->progress_bar_color.alpha * k_widget_color_channel_scale : k_widget_color_channel_scale);
	dword red = (long)(globals ? globals->progress_bar_color.red * k_widget_color_channel_scale : k_widget_color_channel_scale);
	dword green = (long)(globals ? globals->progress_bar_color.green * k_widget_color_channel_scale : k_widget_color_channel_scale);
	dword blue = (long)(globals ? globals->progress_bar_color.blue * k_widget_color_channel_scale : k_widget_color_channel_scale);
	dword color = (((alpha << k_ui_color_channel_bits) | red) << k_ui_color_channel_bits | green)
		<< k_ui_color_channel_bits | blue;
	short y, x;
	ui_get_split_screen_offset((short_rectangle2d const *)screen_rect_address, &x, &y);
	bool show_label = g_window_manager.debug_display_flags[_debug_display_widget_numbers] &&
		widget->has_screen() && widget->get_screen_channel() != _window_channel_background;
	// where the bar is on the screen
	s_float_rect rectangle;
	widget_project_bounds(widget, &rectangle, (short_rectangle2d const *)screen_rect_address);
	s_widget_bounds bounds;
	s_widget_bounds outline;
	bounds.left = (short)rectangle.x0;
	bounds.right = (short)rectangle.x1;
	bounds.top = (short)rectangle.y0;
	bounds.bottom = (short)rectangle.y1;
	bounds.left += x;
	bounds.right += x;
	bounds.top += y;
	bounds.bottom += y;
	window_fill_rectangle((short_rectangle2d const *)&bounds, color);
	if (show_label)
	{
		// the debug display: the widget's number and an outline
		c_user_interface_text_buffer_32 text;
		real depth = widget->get_depth();
		word label[k_widget_number_text_capacity];
		unicode_string_snprintf(label, (long)NUMBEROF(label), (word const *)L"%d", widget->definition_index);
		text.setup(label, 0, g_color_rgb_orange, 0, NONE, _text_justification_left, NONE);
		outline.left = widget->bounds.left;
		outline.right = widget->bounds.right;
		outline.top = widget->bounds.top;
		outline.bottom = widget->bounds.bottom;
		if (outline.bottom - outline.top > 0 && outline.right - outline.left > 0)
		{
			outline.left += x;
			outline.right += x;
			outline.top += y;
			outline.bottom += y;
			widget_text_draw(&text, (short_rectangle2d const *)&outline, (short_rectangle2d const *)&outline,
				depth, widget->animation.opacity, (short_rectangle2d const *)screen_rect_address);
			ui_draw_rectangle_outline((short_rectangle2d const *)&outline, depth,
				(short_rectangle2d const *)screen_rect_address, g_color_argb_orange);
		}
	}
}

// Draws the widget as a solid bar or as an image, whichever its definition asks for. The argument is the address of
// the rectangle that the window takes on the screen.
// @retail 0x2b0540
void c_ui_image::render(long screen_rect_address)
{
	if (definition)
	{
		if ((byte)bitmap_widget_is_progress_bar(this))
			bitmap_widget_draw_progress_bar(this, screen_rect_address);
		else
			bitmap_widget_draw_bitmap(this, screen_rect_address);
	}
}

s_bitmap_element *bitmap_widget_get_bitmap(c_ui_image *widget);

// Draws the image in the widget's color, with the opacity of its animation. Scrolling splits the image at the current
// offset. A definition without a bitmap tag draws only the debug display, even if the screen supplied an image.
// @retail 0x2b0565
void __stdcall bitmap_widget_draw_bitmap(c_ui_image *widget, long screen_rect_address)
{
	real alpha = widget->animation.opacity;
	short x, y;
	ui_get_split_screen_offset((short_rectangle2d const *)screen_rect_address, &x, &y);
	bool show_label = g_window_manager.debug_display_flags[_debug_display_widget_numbers] &&
		widget->has_screen() && widget->get_screen_channel() != _window_channel_background;
	if (widget->definition->tag_index != NONE)
	{
		long mode = _blend_mode_alpha;
		// Pack the animation's alpha with the widget's color.
		dword color = real_to_long(alpha * k_widget_color_channel_scale);
		color = (color << k_ui_color_channel_bits) | real_to_long(widget->color.red * k_widget_color_channel_scale);
		color = (color << k_ui_color_channel_bits) | real_to_long(widget->color.green * k_widget_color_channel_scale);
		color = (color << k_ui_color_channel_bits) | real_to_long(widget->color.blue * k_widget_color_channel_scale);
		s_bitmap_element *bitmap = bitmap_widget_get_bitmap(widget);
		// the whole image, and its place on the screen
		s_float_rect source;
		source.x0 = source.y0 = 0.0f;
		source.x1 = (real)bitmap->width;
		source.y1 = (real)bitmap->height;
		s_float_rect rectangle;
		widget_project_bounds(widget, &rectangle, (short_rectangle2d const *)screen_rect_address);
		real offset_y = (real)-y;
		real offset_x = (real)x;
		rectangle.x0 += offset_x;
		rectangle.y0 += offset_y;
		rectangle.x1 += offset_x;
		rectangle.y1 += offset_y;
		// Draw mode 1 multiplies the colors. All other modes use alpha blending.
		switch (widget->definition->draw_mode)
		{
		case _blend_mode_multiply:
			mode = _blend_mode_multiply;
			break;
		}
		// Both draws read the bitmap's leading sprite fields and the texture flags that follow.
		if (widget->definition->scroll_speed_x == 0.0f &&
			widget->definition->scroll_speed_y == 0.0f)
		{
			ui_draw_sprite((s_sprite_element *)bitmap, &source, &rectangle, color, k_clamp_to_image_edges, mode);
		}
		else
		{
			// The adjacent horizontal and vertical offsets form the scroll position.
			ui_draw_scrolling_bitmap((s_sprite_element *)bitmap, &rectangle, (point2f const *)&widget->scroll_offset_x,
				color, (short)mode);
		}
	}
	if (show_label)
	{
		// the debug display: the widget's number and an outline
		c_user_interface_text_buffer_32 text;
		real depth = widget->get_depth();
		word label[k_widget_number_text_capacity];
		unicode_string_snprintf(label, (long)NUMBEROF(label), (word const *)L"%d", widget->definition_index);
		c_ui_text_base *label_text = &text;
		label_text->setup(label, 0, g_color_rgb_orange, 0, NONE, _text_justification_left, NONE);
		s_widget_bounds outline;
		outline.left = widget->bounds.left;
		outline.right = widget->bounds.right;
		outline.top = widget->bounds.top;
		outline.bottom = widget->bounds.bottom;
		widget_text_draw(label_text, (short_rectangle2d const *)&outline, (short_rectangle2d const *)&outline,
			depth, alpha, (short_rectangle2d const *)screen_rect_address);
		outline.left += x;
		outline.right += x;
		outline.top += y;
		outline.bottom += y;
		ui_draw_rectangle_outline((short_rectangle2d const *)&outline, depth,
			(short_rectangle2d const *)screen_rect_address, g_color_argb_orange);
	}
}

/* Returns the image that the widget shows: the one its screen supplied, or else the current frame of its bitmap tag,
   which must then be valid. An invalid frame index gives the tag's first image. */
// @retail 0x2b0b19
s_bitmap_element *bitmap_widget_get_bitmap(c_ui_image *widget)
{
	s_bitmap_element *result = 0;
	if (widget->bitmap)
		result = widget->bitmap;
	else
	{
		s_bitmap_tag *tag = g_tag_instances[widget->definition->tag_index & k_tag_index_mask].bitmap;
		short index = widget->frame_index;
		if (index >= 0 && index < tag->bitmap_count)
			result = &tag->bitmaps[index];
		else
			result = tag->bitmaps;
	}
	return result;
}

/* Sets the widget's image and bounds. Null restores the current frame and requires a valid bitmap tag.
   The definition gives the position and the image gives the size. A null lookup zeros the bounds. */
// @retail 0x2b0a7b
void bitmap_widget_set_bitmap(c_ui_image *widget, s_bitmap_element *bitmap)
{
	s_widget_bounds bounds;
	s_bitmap_element *shown;

	memset(&bounds, 0, sizeof(bounds));

	widget->bitmap = bitmap;
	shown = bitmap_widget_get_bitmap(widget);
	if (shown)
	{
		short x = widget->definition->x;
		short y = widget->definition->y;
		short right = x + shown->width;
		bounds.top = y;
		bounds.left = x;
		bounds.right = right;
		bounds.bottom = y - shown->height;
	}
	widget->bounds = bounds;
}

/* Shows an image from one of the bitmap tags that belong to the widget's screen. screen_bitmap_index selects the tag
   and bitmap_index the image in it.
   A missing screen or reference leaves the image unchanged. The tag slot must be valid.
   An empty slot or an invalid signed 16-bit image index restores the widget's own image. */
// @retail 0x2b0ad3
void bitmap_widget_set_screen_bitmap(long screen_bitmap_index, c_ui_image *widget, long bitmap_index)
{
	c_ui_screen *screen = widget->get_screen();

	if (screen)
	{
		s_screen_definition *definition = screen_get_definition(screen);

		if (definition && screen_bitmap_index >= 0 && screen_bitmap_index < definition->bitmap_count)
		{
			s_tag_reference *reference = &definition->bitmaps[screen_bitmap_index];

			if (reference)
			{
				bitmap_widget_set_bitmap(widget, bitmap_tag_get_bitmap(reference->tag_index, (short)bitmap_index));
			}
		}
	}
}

// Tells whether the emblem is left out of its parent's bounds. The parent skips such an emblem when it measures its
// children.
// @retail 0x2b12ba
bool emblem_widget_is_excluded_from_bounds(c_emblem_widget *widget)
{
	s_emblem_block *definition = widget->definition;

	return definition ? (definition->flags & k_emblem_is_excluded_from_bounds_flag) : false;
}

// Sets the player whose emblem the widget shows. The widget stores the team index but draws the emblem in the player's
// own colors. Some emblem widgets stay hidden without a range index.
// @retail 0x2b12ca
void emblem_widget_set_appearance(c_emblem_widget *widget, short team_index, short range_index,
	void const *appearance)
{
	bool disabled;

	memcpy(widget->appearance, appearance, sizeof(widget->appearance));
	widget->team_index = team_index;
	widget->range_index = range_index;
	if (range_index == NONE && widget->definition && (widget->definition->flags & k_emblem_needs_range_index_flag))
		disabled = true;
	else
		disabled = false;
	widget->is_visible = !disabled;
}

// Steps to the next record of a list and returns whether there is one.
// @retail 0x2b2327
bool list_item_iterator_next(s_list_item_iterator *iterator)
{
	iterator->item = record_pool_iterator_step(&iterator->iterator);
	return iterator->item != 0;
}

// Tells whether the tab with the friends is showing. The online Y menu keeps a pointer to the tab that shows, and each
// list asks whether that is its own before it fills in its rows.
// @retail 0x2b2d81
long y_menu_friends_list_is_current(c_online_y_menu_screen *screen)
{
	void *tab = &screen->friends;

	return tab && tab == screen->tab_bar.focused;
}

/* Returns 1 if the recent players tab has focus, otherwise 0.
   The original keeps this function out of line though it is inline. */
inline __declspec(noinline) long y_menu_recent_players_list_is_current(c_online_y_menu_screen *screen);

// Tells whether the tab with the recent players is showing.
// @retail 0x2b3923
inline long y_menu_recent_players_list_is_current(c_online_y_menu_screen *screen)
{
	void *tab = &screen->recent_players;

	return tab && tab == screen->tab_bar.focused;
}

// Tells whether the tab with the clan members is showing.
// @retail 0x2b3efc
long y_menu_clan_list_is_current(c_online_y_menu_screen *screen)
{
	void *tab = &screen->clan;

	return tab && tab == screen->tab_bar.focused;
}

c_ui_screen *__stdcall playlist_listing_screen_load_saved(s_screen_parameters *parameters);

/* The start of c_xbox_live_message_display_screen, a class private to profile_and_variant_screens.cpp.
   This view reaches the one field that is set from here. */
struct s_message_display_screen_view
{
	byte screen_and_list[sizeof(c_screen_with_menu) + sizeof(c_xbox_live_message_list)];
	long menu_mode; /* an e_selected_player_source */
};
CHECK_OFFSET(s_message_display_screen_view, menu_mode, 0xdb8);

// Opens the screen that changes a clan member's rights. Only the player who opens it can give input.
// Like every request in this file, it passes 0 for no opening flags (e_screen_open_flags) and NULL for the
// saved focus, so the screen opens without one.
// @retail 0x2b6068
void clan_member_privileges_screen_open(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)clan_member_privileges_screen_load);
	parameters.load(&parameters);
}

// Opens and returns the selected player's message screen, or null if allocation fails.
// The mode identifies the source of the selection in the Y menu or postgame statistics.
// It selects the action list to return to. Only friends mode allows friend requests
// and only clan mode allows clan invitations.
// @retail 0x2b61ce
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long mode)
{
	s_screen_parameters parameters;
	s_message_display_screen_view *screen;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, user_flags, _window_channel_submenu,
		k_window_channel_shared_window, (long)message_display_screen_load);
	screen = (s_message_display_screen_view *)parameters.load(&parameters);
	if (screen)
		screen->menu_mode = mode;
	return (c_ui_screen *)screen;
}

// Opens the squad's map submenu for the controller that made the choice.
// The next four functions do the same for game types, levels, difficulty and privacy.
// @retail 0x2bb8ac
void squad_settings_open_maps(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)custom_game_maps_screen_load);
	parameters.load(&parameters);
}

// @retail 0x2bb8df
void squad_settings_open_game_types(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)variant_game_engine_type_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb912
void squad_settings_open_levels(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)level_select_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb945
void squad_settings_open_difficulty(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)difficulty_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb9ce
void squad_settings_open_privacy(s_widget_event_header **controller)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
		_window_channel_submenu, k_window_channel_shared_window, (long)squad_privacy_screen_load);
	parameters.load(&parameters);
}

// Opens the list of matchmaking playlists or that of the saved ones.
// @retail 0x2bbf06
void playlist_listing_screen_open(long controller_index, bool matchmaking)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, 1 << controller_index,
		_window_channel_submenu,
		k_window_channel_shared_window, (long)(matchmaking ? playlist_listing_screen_load_matchmaking :
		playlist_listing_screen_load_saved));
	parameters.load(&parameters);
}

/* Gives the delay before the opening animation in milliseconds. Images, models and emblems have one. */
// @retail 0x2b116a
long c_ui_image::get_intro_delay()
{
	if (definition)
		return definition->intro_delay;
	return 0;
}

#include "player_profile_storage.h"

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

__forceinline c_level_select_screen::c_level_select_screen(long channel, long window_slot, word user_flags) :
 c_screen_with_menu(_screen_level_select, channel, window_slot, user_flags, &list),
 list(user_flags, false)
{
}

// @retail 0x2b130a
c_ui_screen *__stdcall level_select_screen_load_campaign(s_screen_parameters *parameters)
{
	c_level_select_screen *screen = new c_level_select_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2b136d
c_ui_screen *__stdcall level_select_screen_load_squad(s_screen_parameters *parameters)
{
	c_level_select_screen *screen = new c_level_select_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, true);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Sets up the level list for solo or squad play.
// Solo play requires a save file reservation before difficulty selection.
// The squad list closes after a choice even if the reservation fails.
// @retail 0x2b13b3
c_level_select_screen::c_level_select_screen(long channel, long window_slot, word user_flags, bool is_for_squad) :
	c_screen_with_menu(_screen_level_select, channel, window_slot, user_flags, &list),
	list(user_flags, is_for_squad)
{
}

// @retail 0x2b13fe deleting c_level_select_screen
// @retail 0x2b1452 destructor c_level_select_screen
// @retail 0x2b141c destructor c_campaign_level_handles_list

// @retail 0x2b13ea
screen_load_proc c_level_select_screen::get_load_proc()
{
	return list.is_for_squad ? level_select_screen_load_squad : level_select_screen_load_campaign;
}

// @retail 0x2b14a3
c_campaign_loading_screen::c_campaign_loading_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_campaign_loading, channel, window_slot, user_flags),
	loading_mode(_campaign_loading_chosen_map),
	has_requested_return(false)
{
}

// @retail 0x2b1467
c_ui_screen *__stdcall campaign_loading_screen_load(s_screen_parameters *parameters)
{
	c_campaign_loading_screen *screen = new c_campaign_loading_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b14d6
screen_load_proc c_campaign_loading_screen::get_load_proc()
{
	return campaign_loading_screen_load;
}

long player_slot_get_single_signed_in_slot(void);
long player_slot_get_single_profile_index(void);
long __stdcall campaign_options_read_progress(void *context, long *description, real *fraction, long *error);

/* The rows of the campaign menu. The last two do the same as Choose Level and Play Together under other labels. They
   replace them in a menu that finds no progress to continue. */
enum e_campaign_option
{
	_campaign_option_resume = 0,
	_campaign_option_choose_level,
	_campaign_option_play_together,
	_campaign_option_first_campaign,
	_campaign_option_first_campaign_together,
	k_campaign_option_count,
	k_shown_campaign_option_limit = 3
};

enum
{
	_text_campaign_resume = 0x14000425,
	_text_campaign_choose_level = 0x15000426,
	_text_campaign_play_together = 0x15000427,
	_text_first_campaign = 0x4000424,

	_text_campaign_resume_help = 0x10000779,
	_text_campaign_choose_level_help = 0x1100077a,
	_text_campaign_play_together_help = 0x900077b,
	_text_first_campaign_help = 0x900077c,

	_text_reading_saved_campaign = 0x1b000719
};

// Builds the campaign menu. The saved campaign flag adds Resume even before the save finishes.
// The first campaign choices appear unless exactly one player is signed in and has
// a recognized level or the saved campaign flag.
// @retail 0x2b14dc
c_campaign_options_list::c_campaign_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_campaign_options_list::handle_item),
	reading(false)
{
	long best_difficulty;
	long index;
	bool has_saved_campaign_flag;

	data = user_interface_data_new("campaign options list", k_shown_campaign_option_limit, sizeof(s_list_item_record));
	record_pool_activate(data);
	index = player_slot_get_single_signed_in_slot();
	has_saved_campaign_flag = index != NONE && player_slot_has_saved_campaign(index);
	// Replace the slot index with the furthest recognized map ID, or NONE if unavailable.
	player_slot_get_furthest_level(index, &index, &best_difficulty);
	if (has_saved_campaign_flag)
	{
		list_item_add(this, _campaign_option_resume);
		list_item_add(this, _campaign_option_choose_level);
		list_item_add(this, _campaign_option_play_together);
	}
	else if (index != NONE)
	{
		list_item_add(this, _campaign_option_choose_level);
		list_item_add(this, _campaign_option_play_together);
	}
	else
	{
		list_item_add(this, _campaign_option_first_campaign);
		list_item_add(this, _campaign_option_first_campaign_together);
	}
	delegate_register(&item_handlers, &handler);
	read.done = false;
}

// Handles the campaign choice. Resume reads the saved header in the background.
// Cooperative play opens sign-in. Solo level selection requires exactly one signed-in player.
// A player with a built-in profile must name a new one and choose again.
// @retail 0x2b166d
void c_campaign_options_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		switch (datum->item)
		{
		case _campaign_option_resume:
			// Resume ignores extra presses while it reads the save.
			if (!reading)
			{
				long profile = player_slot_get_single_profile_index();
				if (profile != NONE)
				{
					reading = game_state_profile_begin_header_read(profile, &header, &read);
					if (reading)
					{
						progress_screen_show(k_window_channel_shared_window, 1 << (*controller)->controller_index,
							_text_reading_saved_campaign,
							campaign_options_read_progress, 0, this);
					}
				}
				if (!reading)
				{
					dialog_ok_show(_window_channel_dialog, _dialog_unreadable_campaign, k_window_channel_shared_window,
						(word)(1 << (*controller)->controller_index), 0, 0);
				}
			}
			return;
		case _campaign_option_choose_level:
		case _campaign_option_first_campaign:
			// Solo level selection requires exactly one signed-in player.
			if (player_slot_get_single_signed_in_slot() == NONE)
			{
				goto animate;
			}
			if (SAVED_GAME_INDEX_IS_BUILTIN(player_slot_get_single_profile_index()))
			{
				profile_edit_prompt_new_name((*controller)->controller_index, _virtual_keyboard_new_profile_without_editing);
				return;
			}
			screen_parameters_initialize(&parameters, 0, NULL,
				(word)(1 << (*controller)->controller_index), _window_channel_menu, k_window_channel_shared_window,
				(long)level_select_screen_load_campaign);
			parameters.load(&parameters);
			goto animate;
		case _campaign_option_play_together:
		case _campaign_option_first_campaign_together:
			// Cooperative play starts at the sign-in screen.
			screen_parameters_initialize(&parameters, 0, NULL,
				(word)(1 << (*controller)->controller_index), _window_channel_menu, k_window_channel_shared_window,
				(long)signin_screen_load_campaign);
			parameters.load(&parameters);
			goto animate;
		}
	}
animate:
	get_screen()->start_animation(_widget_animation_close);
}

// Releases the list's records and calls dispose on its children. The list owns the saved header,
// so it asks any pending reader to stop and waits for it to finish.
// @retail 0x2b1845
void c_campaign_options_list::dispose()
{
	((c_widget *)this)->c_widget::dispose();
	if (reading)
	{
		read.is_cancellation_requested = true;
		async_wait_until_done(&read.done, true);
	}
}

// Resumes the campaign once the saved header has been read. The loading screen uses the
// saved map and difficulty, clamped to Easy through Legendary. The same dialog reports
// a failed read or a read that could not start.
// @retail 0x2b178e
void c_campaign_options_list::update_tree()
{
	((c_widget *)this)->c_widget::update_tree();
	if (reading && read.done)
	{
		reading = false;
		if (read.succeeded)
		{
			s_screen_parameters parameters;
			c_campaign_loading_screen *screen;

			long difficulty = header.selected_difficulty;
			long level = header.map_id;
			g_window_manager.campaign_id = k_main_campaign_id;
			g_window_manager.campaign_map_id = level;
			window_manager_set_campaign_difficulty(difficulty);
			g_window_manager.is_campaign_resume_requested = true;
			parameters.unused0c = 0;
			screen_parameters_initialize(&parameters, 0, NULL, user_flags, _window_channel_menu,
				k_window_channel_shared_window, (long)campaign_loading_screen_load);
			screen = (c_campaign_loading_screen *)parameters.load(&parameters);
			screen->loading_mode = _campaign_loading_chosen_map;
			get_screen()->start_animation(_widget_animation_close);
		}
		else
		{
			dialog_ok_show(_window_channel_dialog, _dialog_unreadable_campaign, k_window_channel_shared_window,
				user_flags, 0, 0);
		}
	}
}

/* Reports the fraction read and returns true if the first check finds the read complete.
   If the read finishes between checks, the function writes zero or the task's error code
   but still returns false. */
// @retail 0x2b186e
long __stdcall campaign_options_read_progress(void *context, long *description, real *fraction, long *error)
{
	long done = ((c_campaign_options_list *)context)->read.done != 0;

	*fraction = ((c_campaign_options_list *)context)->read.progress;
	if (((c_campaign_options_list *)context)->read.done)
	{
		if (((c_campaign_options_list *)context)->read.succeeded)
		{
			*error = 0;
		}
		else
		{
			*error = ((c_campaign_options_list *)context)->read.error;
		}
	}
	return done;
}

// Sets up the game type list for variant editing or creation, squad setup or map selection.
// With all flags clear, initialization tries to focus the preferred variant's game type.
// @retail 0x2b1ab3
c_variant_game_engine_type_screen::c_variant_game_engine_type_screen(long channel, long window_slot, word user_flags,
	long screen_id, bool edit_settings, bool create, bool chooses_map_next) :
	c_screen_with_menu(screen_id, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	this->edit_settings = edit_settings;
	this->create = create;
	this->chooses_map_next = chooses_map_next;
}

// @retail 0x2b1b01
c_ui_screen *__stdcall variant_game_engine_type_screen_load_edit(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, _screen_variant_engines, true, false, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1b43
c_ui_screen *__stdcall variant_game_engine_type_screen_load_create(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, _screen_variant_engines, false, true, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1b85
c_ui_screen *__stdcall variant_game_engine_type_screen_load_squad(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, _screen_variant_engines_for_squad, false, false, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the list for a player who chooses a variant and then a map.
// @retail 0x2b1bc9
c_ui_screen *__stdcall variant_game_engine_type_screen_load_with_maps(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, _screen_variant_engines, false, false, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1c61 deleting c_variant_game_engine_type_screen
// @retail 0x2b1cb5 destructor c_variant_game_engine_type_screen
// @retail 0x2b1c7f destructor c_game_engine_variant_category_list

// Hands the screen's three flags on to its list.
// @retail 0x2b1c0b
void c_variant_game_engine_type_screen::before_load()
{
	list.edit_settings = edit_settings;
	list.create = create;
	list.chooses_map_next = chooses_map_next;
}

// @retail 0x2b1c30
screen_load_proc c_variant_game_engine_type_screen::get_load_proc()
{
	if (create)
		return variant_game_engine_type_screen_load_create;
	if (edit_settings)
		return variant_game_engine_type_screen_load_edit;
	return chooses_map_next ? variant_game_engine_type_screen_load_with_maps :
		variant_game_engine_type_screen_load_squad;
}

class c_xbox_live_appear_offline_screen : public c_screen_with_menu
{
public:
	c_xbox_live_appear_offline_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_xbox_live_appear_offline_list list;
};

// @retail 0x2b2801
c_ui_screen *__stdcall xbox_live_appear_offline_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_appear_offline_screen *screen = new c_xbox_live_appear_offline_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b283f
c_xbox_live_appear_offline_screen::c_xbox_live_appear_offline_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_showing_offline_choice, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b2871
screen_load_proc c_xbox_live_appear_offline_screen::get_load_proc()
{
	return xbox_live_appear_offline_screen_load;
}

// @retail 0x147494 deleting c_xbox_live_appear_offline_screen
// @retail 0x2b2877 destructor c_xbox_live_appear_offline_screen

/* Lets the player choose a mask that changes the sound of their voice. This and the next seven settings screens have
   two loaders. The one for the pause menu (_in_game) requests a save after each choice. The other one is for the
   profile editor, which saves later. Both try to apply voice choices immediately. */
class c_voice_mask_screen : public c_screen_with_menu
{
public:
	c_voice_mask_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_voice_mask_list list;
};

// @retail 0x2b288c
c_ui_screen *__stdcall voice_mask_screen_load(s_screen_parameters *parameters)
{
	c_voice_mask_screen *screen = new c_voice_mask_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4ed2
c_ui_screen *__stdcall voice_mask_screen_load_in_game(s_screen_parameters *parameters)
{
	c_voice_mask_screen *screen = new c_voice_mask_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b28ca
c_voice_mask_screen::c_voice_mask_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_choose_voice, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b28fc
screen_load_proc c_voice_mask_screen::get_load_proc()
{
	return voice_mask_screen_load;
}

/* Lets the player choose where the other players' voices play: automatic, speakers, headset or off. */
class c_voice_output_screen : public c_screen_with_menu
{
public:
	c_voice_output_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_voice_through_tv_list list;
};

// @retail 0x2b2917
c_ui_screen *__stdcall voice_output_screen_load(s_screen_parameters *parameters)
{
	c_voice_output_screen *screen = new c_voice_output_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4f17
c_ui_screen *__stdcall voice_output_screen_load_in_game(s_screen_parameters *parameters)
{
	c_voice_output_screen *screen = new c_voice_output_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b2955
c_voice_output_screen::c_voice_output_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_voice_output, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b2987
screen_load_proc c_voice_output_screen::get_load_proc()
{
	return voice_output_screen_load;
}

/* The screens of the stick and button layouts have a pane with a diagram for each of the four layouts, first those
   of the alternate gamepad, then those of the standard one. */
enum { k_standard_gamepad_first_pane = 4 };

class c_thumbstick_settings_screen : public c_screen_with_menu
{
public:
	c_thumbstick_settings_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_thumbstick_settings_edit_list list;
	long gamepad_type;
};

// @retail 0x2b4274
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters)
{
	c_thumbstick_settings_screen *screen = new c_thumbstick_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b42b6
c_ui_screen *__stdcall thumbstick_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_thumbstick_settings_screen *screen = new c_thumbstick_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets up the thumbstick layout menu. A single controller's window uses a separate screen definition.
// @retail 0x2b42ff
c_thumbstick_settings_screen::c_thumbstick_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_thumbstick_settings, channel, window_slot, user_flags, &list),
	list(user_flags),
	gamepad_type(NONE)
{
	if (window_slot != k_window_channel_shared_window)
	{
		set_screen_id(_screen_thumbstick_settings_of_one_user);
	}
}

// Focuses the thumbstick layout of the profile being edited, or the default layout for an unknown value.
// @retail 0x2b434c
void c_thumbstick_settings_screen::on_loaded()
{
	switch (g_window_manager.profile_edit.settings.thumbstick_layout)
	{
	case _stick_layout_default:
		list.select_item(_stick_layout_default);
		break;
	case _stick_layout_swapped:
		list.select_item(_stick_layout_swapped);
		break;
	case _stick_layout_look_sideways_on_left:
		list.select_item(_stick_layout_look_sideways_on_left);
		break;
	case _stick_layout_look_sideways_on_right:
		list.select_item(_stick_layout_look_sideways_on_right);
		break;
	default:
		list.select_item(_stick_layout_default);
		break;
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b4391
screen_load_proc c_thumbstick_settings_screen::get_load_proc()
{
	return thumbstick_settings_screen_load;
}

// Updates the focused thumbstick layout's diagram when the gamepad type changes.
// Only a standard gamepad uses the second set of diagrams.
// @retail 0x2c6170
void c_thumbstick_settings_screen::update_tree()
{
	long controller_index;

	c_ui_widget::update_tree();
	controller_index = get_controller_index();
	if (controller_index != NONE)
	{
		long type = input_get_gamepad_type((short)controller_index);

		if (type != gamepad_type)
		{
			long datum;

			switch (type)
			{
			case _gamepad_type_standard:
				first_pane_index = k_standard_gamepad_first_pane;
				break;
			default:
				first_pane_index = 0;
				break;
			}
			datum = list.get_focused_datum();
			// The low half of the list handle is the row index within this set of panes.
			select_pane((short *)&datum);
			gamepad_type = type;
		}
	}
}

// @retail 0x2b4688 deleting c_thumbstick_settings_screen
// @retail 0x2b8bf0 destructor c_thumbstick_settings_screen
// @retail 0x2b83a5 destructor c_thumbstick_settings_edit_list

class c_look_sensitivity_settings_screen : public c_screen_with_menu
{
public:
	c_look_sensitivity_settings_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_look_sensitivity_settings_edit_list list;
};

// @retail 0x2b4397
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters)
{
	c_look_sensitivity_settings_screen *screen = new c_look_sensitivity_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b43d5
c_ui_screen *__stdcall look_sensitivity_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_look_sensitivity_settings_screen *screen = new c_look_sensitivity_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b441a
c_look_sensitivity_settings_screen::c_look_sensitivity_settings_screen(long channel, long window_slot,
	word user_flags) :
	c_screen_with_menu(_screen_look_speed, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Focuses the profile's look sensitivity, clamped to 1 through 10 for rows 0 through 9.
// @retail 0x2b444c
void c_look_sensitivity_settings_screen::on_loaded()
{
	byte sensitivity = g_window_manager.profile_edit.settings.look_sensitivity;
	short clamped_sensitivity = sensitivity < k_lowest_look_sensitivity ? k_lowest_look_sensitivity :
		sensitivity > k_highest_look_sensitivity ? k_highest_look_sensitivity : sensitivity;

	list.select_item(clamped_sensitivity - 1);
	c_ui_screen::on_loaded();
}

// @retail 0x2b447f
screen_load_proc c_look_sensitivity_settings_screen::get_load_proc()
{
	return look_sensitivity_settings_screen_load;
}

class c_invert_look_settings_screen : public c_screen_with_menu
{
public:
	c_invert_look_settings_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_invert_look_settings_edit_list list;
};

// @retail 0x2b4485
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters)
{
	c_invert_look_settings_screen *screen = new c_invert_look_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b44c3
c_ui_screen *__stdcall invert_look_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_invert_look_settings_screen *screen = new c_invert_look_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4508
c_invert_look_settings_screen::c_invert_look_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_invert_look, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Selects On or Off according to the invert look setting in the profile being edited.
// @retail 0x2b453a
void c_invert_look_settings_screen::on_loaded()
{
	if (TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.invert_look))
	{
		list.select_item(_setting_row_on);
	}
	else
	{
		list.select_item(_setting_row_off);
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b455f
screen_load_proc c_invert_look_settings_screen::get_load_proc()
{
	return invert_look_settings_screen_load;
}

// @retail 0x2b4789 deleting c_invert_look_settings_screen
// @retail 0x2b2902 destructor c_invert_look_settings_screen
// @retail 0x2b488c destructor c_invert_look_settings_edit_list

class c_button_settings_screen : public c_screen_with_menu
{
public:
	c_button_settings_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_button_settings_edit_list list;
	long gamepad_type;
};

// Updates the focused button layout's diagram when the gamepad type changes.
// Only a standard gamepad uses the second set of panes.
// @retail 0x2c65bf
void c_button_settings_screen::update_tree()
{
	long controller_index = get_controller_index();

	if (controller_index != NONE)
	{
		long type = input_get_gamepad_type((short)controller_index);

		if (type != gamepad_type)
		{
			long datum;

			switch (type)
			{
			case _gamepad_type_standard:
				first_pane_index = k_standard_gamepad_first_pane;
				break;
			default:
				first_pane_index = 0;
				break;
			}
			datum = list.get_focused_datum();
			// The low half of the list handle is the row index within this set of panes.
			select_pane((short *)&datum);
			gamepad_type = type;
		}
	}
	c_ui_widget::update_tree();
}

// @retail 0x2b4565
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters)
{
	c_button_settings_screen *screen = new c_button_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b45a7
c_ui_screen *__stdcall button_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_button_settings_screen *screen = new c_button_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets up the button layout menu. A single controller's window uses its own definition if available.
// @retail 0x2b45f0
c_button_settings_screen::c_button_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_button_layout_choice, channel, window_slot, user_flags, &list),
	list(user_flags),
	gamepad_type(NONE)
{
	if (window_slot != k_window_channel_shared_window)
	{
		set_screen_id(_screen_button_layout_choice_of_one_user);
	}
}

// Focuses the button layout of the profile being edited, or the first layout for an unknown value.
// @retail 0x2b463d
void c_button_settings_screen::on_loaded()
{
	switch (g_window_manager.profile_edit.settings.button_layout)
	{
	case _button_layout_default:
		list.select_item(_button_layout_default);
		break;
	case _button_layout_swapped_triggers:
		list.select_item(_button_layout_swapped_triggers);
		break;
	case _button_layout_melee_on_left_trigger:
		list.select_item(_button_layout_melee_on_left_trigger);
		break;
	case _button_layout_melee_on_right_stick:
		list.select_item(_button_layout_melee_on_right_stick);
		break;
	default:
		list.select_item(_button_layout_default);
		break;
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b4682
screen_load_proc c_button_settings_screen::get_load_proc()
{
	return button_settings_screen_load;
}

class c_auto_level_settings_screen : public c_screen_with_menu
{
public:
	c_auto_level_settings_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_auto_level_settings_edit_list list;
};

// @retail 0x2b46a6
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters)
{
	c_auto_level_settings_screen *screen = new c_auto_level_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b46e4
c_ui_screen *__stdcall auto_level_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_auto_level_settings_screen *screen = new c_auto_level_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4729
c_auto_level_settings_screen::c_auto_level_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_auto_level, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Selects On or Off according to the auto-level setting in the profile being edited.
// @retail 0x2b475b
void c_auto_level_settings_screen::on_loaded()
{
	if (TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.auto_level))
	{
		list.select_item(_setting_row_on);
	}
	else
	{
		list.select_item(_setting_row_off);
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b4783
screen_load_proc c_auto_level_settings_screen::get_load_proc()
{
	return auto_level_settings_screen_load;
}

class c_vibration_settings_screen : public c_screen_with_menu
{
public:
	c_vibration_settings_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_vibration_settings_edit_list list;
};

// @retail 0x2b47a7
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters)
{
	c_vibration_settings_screen *screen = new c_vibration_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b47e5
c_ui_screen *__stdcall vibration_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_vibration_settings_screen *screen = new c_vibration_settings_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b482a
c_vibration_settings_screen::c_vibration_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_vibration, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Selects On unless the profile being edited disables vibration.
// @retail 0x2b485f
void c_vibration_settings_screen::on_loaded()
{
	if (!TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.vibration_disabled))
	{
		list.select_item(_setting_row_on);
	}
	else
	{
		list.select_item(_setting_row_off);
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b4886
screen_load_proc c_vibration_settings_screen::get_load_proc()
{
	return vibration_settings_screen_load;
}

// @retail 0x2b5406
c_ui_screen *__stdcall clan_member_privileges_screen_load(s_screen_parameters *parameters)
{
	c_clan_member_privileges_screen *screen = new c_clan_member_privileges_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b5444
c_clan_member_privileges_screen::c_clan_member_privileges_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_clan_rights, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b547f deleting c_clan_member_privileges_screen
// @retail 0x2b549d destructor c_clan_member_privileges_screen
// @retail 0x2b53ea deleting c_clan_member_privileges_list

// @retail 0x2b5479
screen_load_proc c_clan_member_privileges_screen::get_load_proc()
{
	return clan_member_privileges_screen_load;
}

/* The background of the main menu, the only screen on the background channel. */
class c_menu_background_screen : public c_ui_screen
{
public:
	c_menu_background_screen(long channel, long window_slot);

	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();
};

/* Pauses keyframe advancement on the widget and its descendants. Interpolation can still wrap the frame index. */
// @retail 0x2b730e
void __stdcall widget_pause_animation_tree(c_ui_widget *widget)
{
	widget->animation.flags.is_paused = true;
	for (c_ui_widget *child = widget->child; child; child = child->next)
	{
		widget_pause_animation_tree(child);
	}
}

// Builds the main menu background. It starts with its idle animation paused.
// The layout asks for one pane without buttons or a list. Other screens below that have neither use the same layout.
// @retail 0x2b7289
void c_menu_background_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, 0, 0 } /* without buttons or a list */
		}
	};

	build(&layout);
	c_ui_widget::initialize();
	start_animation(_widget_animation_idle);
	widget_pause_animation_tree(this);
}

// @retail 0x2b7263
screen_load_proc c_menu_background_screen::get_load_proc()
{
	return main_menu_background_screen_load;
}

// @retail 0x2b7269
c_menu_background_screen::c_menu_background_screen(long channel, long window_slot) :
	c_ui_screen(_screen_menu_background, channel, window_slot, 0)
{
}

// Returns a new main menu background. The caller must make it current and call load.
// @retail 0x2b72e6
c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *parameters)
{
	c_menu_background_screen *screen = new c_menu_background_screen(parameters->channel,
		parameters->window_slot);

	screen->is_heap_allocated = true;
	return screen;
}

/* Tells the player that the online menu can be opened. */
class c_online_menu_prompt_screen : public c_ui_screen
{
public:
	c_online_menu_prompt_screen(long channel, long window_slot, word user_flags);

	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();
};

// @retail 0x2b7372
c_online_menu_prompt_screen::c_online_menu_prompt_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_online_menu_prompt, channel, window_slot, user_flags)
{
}

/* Builds the online menu prompt without queuing it. The online menu window calls this
   when it needs to show the prompt. The prompt can appear while a dialog blocks the menu. */
// @retail 0x2b7333
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *parameters)
{
	c_online_menu_prompt_screen *screen = new c_online_menu_prompt_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->load(parameters);
	return screen;
}

// Builds the prompt, which has neither buttons nor a list.
void c_online_menu_prompt_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, 0, 0 } /* without buttons or a list */
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

// @retail 0x2b732d
screen_load_proc c_online_menu_prompt_screen::get_load_proc()
{
	return online_menu_prompt_screen_load;
}

// Builds and returns the notification, or null if allocation fails.
// The caller supplies the sender's name and message icon afterward.
// @retail 0x2b739a
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters)
{
	c_notification_screen *screen = new c_notification_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->load(parameters);
	}
	return screen;
}

// @retail 0x2b73dd
c_notification_screen::c_notification_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_notification, channel, window_slot, user_flags)
{
	text[0] = 0;
}

// Copies the sender's name as Unicode for the notification.
// @retail 0x2b7460
void c_notification_screen::set_text(const char *sender_name)
{
	ascii_string_to_unicode(sender_name, text, k_notification_name_length);
}

enum { k_notification_icon_image = 0, k_notification_name_label = 1 };

// Selects the requested notification icon frame if available.
// @retail 0x2b746e
void c_notification_screen::set_bitmap(short frame_index)
{
	c_ui_image *icon = (c_ui_image *)find_child(_ui_widget_image, k_notification_icon_image, false);

	if (icon)
	{
		bitmap_widget_set_frame(icon, frame_index);
	}
}

// Copies the sender's name to the label. An empty name leaves the label unchanged.
// @retail 0x2b748b
void c_notification_screen::update_tree()
{
	c_ui_widget::update_tree();
	if (text[0])
	{
		c_ui_widget *widget = find_child(_ui_widget_label, k_notification_name_label, false);

		if (widget)
		{
			widget->widget_get_text()->set_text(text);
		}
	}
}

// Builds the notification and requests its sound once.
// @retail 0x2b740a
void c_notification_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, 0, 0 } /* without buttons or a list */
		}
	};

	build(&layout);
	c_ui_widget::initialize();
	ui_play_sound(_ui_sound_notification);
}

// @retail 0x2b7394
screen_load_proc c_notification_screen::get_load_proc()
{
	return notification_screen_load;
}

class c_controller_settings_screen : public c_screen_with_menu
{
public:
	c_controller_settings_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_controller_settings_edit_list list;
};

// @retail 0x2b7714
c_ui_screen *__stdcall controller_settings_screen_load(s_screen_parameters *parameters)
{
	c_controller_settings_screen *screen = new c_controller_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b7752
c_controller_settings_screen::c_controller_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_controller_settings, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b7784
screen_load_proc c_controller_settings_screen::get_load_proc()
{
	return controller_settings_screen_load;
}

class c_multiplayer_settings_screen : public c_screen_with_menu
{
public:
	c_multiplayer_settings_screen(long channel, long window_slot, word user_flags);
	virtual void update_tree();

	virtual screen_load_proc get_load_proc();

	c_multiplayer_settings_edit_list list;
};

// Queues and returns the multiplayer settings menu with its live appearance preview.
// @retail 0x2b77a8
c_ui_screen *__stdcall multiplayer_settings_screen_load(s_screen_parameters *parameters)
{
	c_multiplayer_settings_screen *screen = new c_multiplayer_settings_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b77e6
c_multiplayer_settings_screen::c_multiplayer_settings_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_multiplayer_settings, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b7818
screen_load_proc c_multiplayer_settings_screen::get_load_proc()
{
	return multiplayer_settings_screen_load;
}

// @retail 0x2b781e deleting c_multiplayer_settings_screen
// @retail 0x2b7872 destructor c_multiplayer_settings_screen

class c_subtitle_setting_screen : public c_screen_with_menu
{
public:
	c_subtitle_setting_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_subtitle_setting_list list;
};

// @retail 0x2b7887
c_ui_screen *__stdcall subtitle_setting_screen_load(s_screen_parameters *parameters)
{
	c_subtitle_setting_screen *screen = new c_subtitle_setting_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b78c5
c_subtitle_setting_screen::c_subtitle_setting_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_subtitle_setting, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b78fa
screen_load_proc c_subtitle_setting_screen::get_load_proc()
{
	return subtitle_setting_screen_load;
}

/* A row can carry a value beside its item number: a player's index or the string ID of a choice. */
struct s_list_item_value
{
	short salt; /* The pool's own field. It tells a record from an earlier one in the same slot (data_array.h). */
	short item;
	long value;
};

enum
{
	k_party_player_slot_count = 16,
	k_visible_leader_count = 4
};

/* The players on other machines who could take over as squad leader. should_join_friend is set when the leader asked to
   join a friend, and the join goes on after the choice. */
class c_potential_squad_leader_player_list : public c_ui_item_list
{
public:
	c_potential_squad_leader_player_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	void handle_item(s_widget_event_header **controller, long *item);
	void fill();

	c_ui_list_entry items[k_visible_leader_count];
	bool should_join_friend;
	c_list_item_handler handler;
};

class c_squad_leader_screen : public c_ui_screen
{
public:
	c_squad_leader_screen(long channel, long window_slot, word user_flags);

	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_potential_squad_leader_player_list list;
};

// Builds and initializes the screen with the list of possible squad leaders.
// @retail 0x2b85d9
void c_squad_leader_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, &list, 0 } /* with the list and no buttons */
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

// @retail 0x2b8536
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters)
{
	c_squad_leader_screen *screen = new c_squad_leader_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b8572
c_squad_leader_screen::c_squad_leader_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_squad_leader, channel, window_slot, user_flags),
	list(user_flags)
{
}

// @retail 0x2b831d
screen_load_proc c_squad_leader_screen::get_load_proc()
{
	return squad_leader_screen_load;
}

// @retail 0x2b85a6 deleting c_squad_leader_screen
// @retail 0x2b85c4 destructor c_squad_leader_screen

// Creates the list and fills it with the players who could lead the squad.
// @retail 0x2b8323
c_potential_squad_leader_player_list::c_potential_squad_leader_player_list(word user_flags) :
	c_ui_item_list(user_flags),
	should_join_friend(false),
	handler(this, (list_item_method)&c_potential_squad_leader_player_list::handle_item)
{
	data = user_interface_data_new("potential squad leader player list", k_party_player_slot_count,
		sizeof(s_list_item_value));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
	fill();
}

// Lists possible squad leaders from other machines in reverse slot order, up to four at a time.
// @retail 0x2b8446
void c_potential_squad_leader_player_list::fill()
{
	long players[k_party_player_slot_count];
	long count = 0;

	for (long i = 0; i < k_party_player_slot_count; i++)
	{
		if (session_party_has_player(i) && !session_party_player_is_local(i))
		{
			players[count++] = i;
		}
	}
	while (--count >= 0)
	{
		((s_list_item_value *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].value = players[count];
	}
}

/* What the feedback is about. The Y menu opens it for a player, the message screen for the sender of a message.
   The empty dialog has no choices. */
enum e_feedback_mode
{
	_feedback_mode_empty = 0,
	_feedback_mode_player,
	_feedback_mode_message
};

/* The choices follow the table in online_feedback_send. The first two are praise.
   The last two are the complaints about a message. The code does not show how they differ. Only their labels on
   the disc do. online_feedback_send uses service code 11 for the first and 10 for the second. */
enum e_feedback_kind
{
	_feedback_good_attitude = 0,
	_feedback_good_session,
	_feedback_bad_nickname,
	_feedback_bad_gameplay,
	_feedback_screaming,
	_feedback_harassment,
	_feedback_lewdness,
	_feedback_bad_clan,
	_feedback_message_1,
	_feedback_message_2,
	k_feedback_kind_count,
	k_last_praise = _feedback_good_session
};

enum
{
	_text_feedback_good_attitude = 0xd000291,
	_text_feedback_good_session = 0xb000292,
	_text_feedback_bad_nickname = 0xc000293,
	_text_feedback_bad_gameplay = 0x8000294,
	_text_feedback_screaming = 0x10000295,
	_text_feedback_harassment = 0xa000296,
	_text_feedback_lewdness = 0x8000297,
	_text_feedback_bad_clan = 0xd000298,
	_text_feedback_message_1 = 0xc000299,
	_text_feedback_message_2 = 0x1500029a
};

enum { k_visible_feedback_count = 4 };

/* The kinds of feedback that a player can give about another. */
class c_feedback_list : public c_ui_item_list
{
public:
	c_feedback_list(word user_flags, long mode);
	~c_feedback_list();

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_visible_feedback_count];
	c_list_item_handler handler;
	long kind; /* the e_feedback_kind chosen last */
	long mode; /* an e_feedback_mode */
};

class c_live_feedback_dialog_screen : public c_screen_with_menu
{
public:
	c_live_feedback_dialog_screen(long channel, long window_slot, word user_flags, long mode);

	virtual screen_load_proc get_load_proc();

	c_feedback_list list;
	long mode; /* an e_feedback_mode */
};

// Returns a pointer to the online ID (XUID) in the selected user or friend record.
// The ID can be zero. A typed gamertag or an empty selection gives null.
static __forceinline XUID const *feedback_target_xuid(s_target_player_selection *target)
{
	XUID const *xuid = 0;

	switch (target->type)
	{
	case _target_player_user:
		xuid = &target->xuid;
		break;
	case _target_player_friend:
		xuid = &target->xuid;
		break;
	}
	return xuid;
}

/* The confirmation dialog uses this list to remember which kind of feedback to send. */
c_feedback_list *g_online_feedback_pending_list;

// Builds feedback choices for a player or message. A clan complaint requires
// a current, nonzero clan ID in the player's cache entry.
// @retail 0x2b86fa
c_feedback_list::c_feedback_list(word user_flags, long mode) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_feedback_list::handle_item)
{
#pragma pack(push, 4)
	struct s_feedback_scratch
	{
		wchar_t clan_name[k_clan_name_length];
		s_target_player_selection target;
		XUID clan;
	};
#pragma pack(pop)
	s_feedback_scratch scratch;
	bool in_clan;
	XUID const *xuid;

	this->mode = mode;
	// The cache can report that the player has no clan.
	window_manager_get_target_player(&scratch.target);
	xuid = feedback_target_xuid(&scratch.target);
	if (clan_name_cache_find_team(&g_online_clan_name_cache, 0, xuid, scratch.clan_name, &scratch.clan) &&
		scratch.clan.qwUserID)
	{
		in_clan = true;
	}
	else
	{
		in_clan = false;
	}
	data = user_interface_data_new("feedback list", k_feedback_kind_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	// Only the player feedback list offers praise.
	if (this->mode == _feedback_mode_player)
	{
		list_item_add(this, _feedback_good_attitude);
		list_item_add(this, _feedback_good_session);
		list_item_add(this, _feedback_bad_nickname);
		list_item_add(this, _feedback_bad_gameplay);
		list_item_add(this, _feedback_screaming);
		list_item_add(this, _feedback_harassment);
		list_item_add(this, _feedback_lewdness);
		if (in_clan)
		{
			list_item_add(this, _feedback_bad_clan);
		}
	}
	else if (this->mode == _feedback_mode_message)
	{
		list_item_add(this, _feedback_message_1);
		list_item_add(this, _feedback_message_2);
	}
	delegate_register(&item_handlers, &handler);
}

// Clears the pending list so a later confirmation sends nothing, even for another list.
// @retail 0x2b862d
c_feedback_list::~c_feedback_list()
{
	g_online_feedback_pending_list = 0;
}

// @retail 0x2b8670 deleting c_feedback_list

// Labels the row with its feedback kind if known.
// @retail 0x2b88d1
void c_feedback_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, widget_as_list_row(widget)->datum_index);

	if (text && datum)
	{
		long string_handle;

		switch (datum->item)
		{
		case _feedback_good_attitude:
			string_handle = _text_feedback_good_attitude;
			break;
		case _feedback_good_session:
			string_handle = _text_feedback_good_session;
			break;
		case _feedback_bad_nickname:
			string_handle = _text_feedback_bad_nickname;
			break;
		case _feedback_bad_gameplay:
			string_handle = _text_feedback_bad_gameplay;
			break;
		case _feedback_screaming:
			string_handle = _text_feedback_screaming;
			break;
		case _feedback_harassment:
			string_handle = _text_feedback_harassment;
			break;
		case _feedback_lewdness:
			string_handle = _text_feedback_lewdness;
			break;
		case _feedback_bad_clan:
			string_handle = _text_feedback_bad_clan;
			break;
		case _feedback_message_2:
			string_handle = _text_feedback_message_2;
			break;
		case _feedback_message_1:
			string_handle = _text_feedback_message_1;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Tries to send the confirmed complaint and always returns true to close the dialog.
   Rechecks the target's ID and closes the pending list even if the ID is missing or zero. */
// @retail 0x2b8989
bool __stdcall dialog_callback_send_feedback(long controller)
{
	if (g_online_feedback_pending_list)
	{
		s_target_player_selection target;
		XUID const *xuid;

		window_manager_get_target_player(&target);
		xuid = feedback_target_xuid(&target);
		if (xuid && xuid->qwUserID)
		{
			online_feedback_send(xuid, controller, g_online_feedback_pending_list->kind);
		}
		window_manager_go_back(g_online_feedback_pending_list->get_screen_channel(),
			g_online_feedback_pending_list->get_screen_window_slot());
	}
	return true;
}

// Tries to send praise at once or asks for confirmation of a complaint.
// A missing or zero target ID closes the list without sending.
// @retail 0x2b89ee
void c_feedback_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		s_target_player_selection target;
		XUID const *xuid;
		long feedback = datum->item;

		kind = feedback;
		window_manager_get_target_player(&target);
		xuid = feedback_target_xuid(&target);
		if (xuid && xuid->qwUserID)
		{
			if (feedback > k_last_praise)
			{
				g_online_feedback_pending_list = this;
				dialog_choice_show(_window_channel_dialog, _dialog_send_complaint, k_window_channel_shared_window,
					1 << (*controller)->controller_index, dialog_callback_send_feedback, 0, 0);
				return;
			}
			online_feedback_send(xuid, (*controller)->controller_index, feedback);
		}
		window_manager_go_back(get_screen_channel(), get_screen_window_slot());
	}
}

// @retail 0x2b868e
c_live_feedback_dialog_screen::c_live_feedback_dialog_screen(long channel, long window_slot, word user_flags,
	long mode) :
	c_screen_with_menu(_screen_live_feedback, channel, window_slot, user_flags, &list),
	list(user_flags, mode)
{
	this->mode = mode;
}

// @retail 0x2b86c7 deleting c_live_feedback_dialog_screen
// @retail 0x2b86e5 destructor c_live_feedback_dialog_screen

// @retail 0x2b8a89
c_ui_screen *live_feedback_dialog_load(s_screen_parameters *parameters, long mode)
{
	c_live_feedback_dialog_screen *screen = new c_live_feedback_dialog_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, mode);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2b8acd
c_ui_screen *__stdcall live_feedback_dialog_load_empty(s_screen_parameters *parameters)
{
	return live_feedback_dialog_load(parameters, _feedback_mode_empty);
}

// @retail 0x2b8add
c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters)
{
	return live_feedback_dialog_load(parameters, _feedback_mode_player);
}

// Opens the feedback dialog with the two complaints about a message from the selected sender.
// @retail 0x2b8aed
c_ui_screen *__stdcall live_feedback_dialog_load_message(s_screen_parameters *parameters)
{
	return live_feedback_dialog_load(parameters, _feedback_mode_message);
}

// @retail 0x2b8afd
screen_load_proc c_live_feedback_dialog_screen::get_load_proc()
{
	screen_load_proc result = live_feedback_dialog_load_empty;

	switch (mode)
	{
	case _feedback_mode_player:
		result = live_feedback_dialog_load_player;
		break;
	case _feedback_mode_message:
		result = live_feedback_dialog_load_message;
		break;
	}
	return result;
}

/* Handles the choice and returns true to start the dialog's closing animation.
   The arguments are the controller's index and the choice number, starting at 0. */
typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long item);

/* The title is the third label directly under the dialog. */
enum { k_multiple_choice_row_count = 4, k_multiple_choice_title_label = 2 };

class c_multiple_choice_list : public c_ui_item_list
{
public:
	c_multiple_choice_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	void handle_item(s_widget_event_header **controller, long *item);
	void set_choices(long count, long *string_ids);

	c_ui_list_entry items[k_multiple_choice_row_count];
	multiple_choice_callback callback;
	c_list_item_handler handler;
};

class c_multiple_choice_screen : public c_screen_with_menu
{
public:
	c_multiple_choice_screen(long channel, long window_slot, word user_flags);

	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_multiple_choice_list list;
	long title_string_id; /* the title that the caller supplies */
};

// @retail 0x2b8b2d
c_ui_screen *__stdcall multiple_choice_screen_load(s_screen_parameters *parameters)
{
	c_multiple_choice_screen *screen = new c_multiple_choice_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b8b71
c_multiple_choice_screen::c_multiple_choice_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_multiple_choice, channel, window_slot, user_flags, &list),
	list(user_flags),
	title_string_id(0)
{
}

// Shows the caller's title in the third direct child label if that label exists.
// @retail 0x2b8bad
void c_multiple_choice_screen::on_loaded()
{
	c_label_widget_base *text =
		(c_label_widget_base *)find_child(_ui_widget_label, k_multiple_choice_title_label, false);

	if (text)
	{
		text->widget_text_set_from_screen(title_string_id);
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2b8b6b
screen_load_proc c_multiple_choice_screen::get_load_proc()
{
	return multiple_choice_screen_load;
}

// Gives the number of rows, up to four at once. The dialog reserves all four rows until the list has data.
// @retail 0x2b8b1a
long c_multiple_choice_list::get_item_count()
{
	if (data)
	{
		dword count = data->actual_count;

		if (count <= k_multiple_choice_row_count)
			return count;
	}
	return k_multiple_choice_row_count;
}

// Creates the list without choices or a callback. dialog_multiple_choice_show supplies both.
// @retail 0x2b8c51
c_multiple_choice_list::c_multiple_choice_list(word user_flags) :
	c_ui_item_list(user_flags),
	callback(0),
	handler(this, (list_item_method)&c_multiple_choice_list::handle_item)
{
	delegate_register(&item_handlers, &handler);
}

// Passes the choice to the caller's callback if one is set.
// Only a true result starts the dialog's closing animation.
// @retail 0x2b8d07
void c_multiple_choice_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (callback)
	{
		s_list_item_value *entry = &((s_list_item_value *)data->data)[*item & k_record_pool_index_mask];

		if (callback((*controller)->controller_index, entry->item))
		{
			get_screen()->start_animation(_widget_animation_close);
		}
	}
}

// Stores each choice's number and string ID. Up to four choices appear at once.
// @retail 0x2b8d50
void c_multiple_choice_list::set_choices(long count, long *string_ids)
{
	data = user_interface_data_new("multiple choice list", count, sizeof(s_list_item_value));
	record_pool_activate(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);
		s_list_item_value *entry = &((s_list_item_value *)data->data)[datum_index & k_record_pool_index_mask];

		entry->item = (short)i;
		entry->value = string_ids[i];
	}
}

// Stores the choices in the caller's order.
// @retail 0x2b8bd6
void multiple_choice_screen_set_choices(c_multiple_choice_screen *screen, long count, long *string_ids)
{
	screen->list.set_choices(count, string_ids);
}

/* Opens a dialog with several choices. The caller supplies a title and one string ID per choice. The list keeps the
   choices in that order. */
// @retail 0x2b8c05
void dialog_multiple_choice_show(long channel, long window_slot, word user_flags, multiple_choice_callback callback,
	long title, long count, long *string_ids)
{
	s_screen_parameters parameters;
	c_multiple_choice_screen *screen;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, NULL, user_flags, channel, window_slot,
		(long)multiple_choice_screen_load);
	screen = (c_multiple_choice_screen *)parameters.load(&parameters);
	screen->title_string_id = title;
	screen->list.callback = callback;
	multiple_choice_screen_set_choices(screen, count, string_ids);
}

/* The screen has an indicator image for each position of the passcode, after four other images. The indicator's second
   frame shows that a button was entered, but not which one. */
enum
{
	k_passcode_length = 4,
	k_passcode_button_table_count = 18, /* Two unused entries follow the 16 gamepad buttons. */
	k_first_passcode_indicator_image = 4,
	k_passcode_indicator_filled_frame = 1,
	k_not_a_passcode_button = 0xff
};

class c_passcode_screen : public c_ui_screen
{
public:
	c_passcode_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	byte entered_buttons[k_passcode_length];
	long entered_count;
	c_ui_widget *indicators[k_passcode_length]; /* null for one that is missing on the screen */
};

/* Handles passcode entry and returns true if the base screen handler consumes the event.
   Each accepted button fills an indicator if present. The fourth button requests sign-in
   on a match or shows an error. Either result closes the screen. */
// @retail 0x2ba531
bool c_passcode_screen::on_event(s_widget_event *event)
{
	switch (event->param)
	{
	// B and Back cancel the whole passcode.
	case _gamepad_button_b:
	case _gamepad_button_back:
		start_animation(_widget_animation_close);
		break;
	case _gamepad_button_x:
	case _gamepad_button_y:
	case _gamepad_button_left_trigger:
	case _gamepad_button_right_trigger:
	case _gamepad_button_pad_up:
	case _gamepad_button_pad_down:
	case _gamepad_button_pad_left:
	case _gamepad_button_pad_right:
		if ((dword)entered_count < k_passcode_length)
		{
			byte buttons[k_passcode_button_table_count] =
			{
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				_gamepad_button_x,
				_gamepad_button_y,
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				_gamepad_button_left_trigger,
				_gamepad_button_right_trigger,
				_gamepad_button_pad_up,
				_gamepad_button_pad_down,
				_gamepad_button_pad_left,
				_gamepad_button_pad_right,
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				k_not_a_passcode_button,
				k_not_a_passcode_button
			};
			byte button = buttons[event->param];

			if (button != k_not_a_passcode_button)
			{
				// The indicator hides which button the player pressed.
				if (indicators[entered_count])
				{
					bitmap_widget_set_frame((c_ui_image *)indicators[entered_count],
						k_passcode_indicator_filled_frame);
				}
				entered_buttons[entered_count] = online_passcode_from_button(button);
				entered_count++;
				// The controller that finishes the code supplies the profile.
				if (entered_count == k_passcode_length)
				{
					long controller_index = event->controller_index;
					s_player_slot_profile *profile = player_slot_profile_get(controller_index);

					// One 32-bit comparison covers all four buttons.
					if (*(dword *)profile->user.passcode == *(dword *)entered_buttons)
					{
						profile->sign_in(0);
						window_manager_go_back(get_window_channel(), get_window_slot());
					}
					else
					{
						dialog_ok_show(_window_channel_dialog, _dialog_wrong_passcode, k_window_channel_shared_window,
							1 << controller_index, 0, 0);
						window_manager_go_back(get_window_channel(), get_window_slot());
					}
				}
			}
		}
		break;
	}
	return c_ui_screen::on_event(event);
}

// Builds the passcode screen and finds each position's indicator, or null if missing.
// @retail 0x2ba4c0
void c_passcode_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0, /* no container */
		1, /* one pane */
		{
			{ 0, 0, 0, 0 } /* without buttons or a list */
		}
	};
	word i;

	build(&layout);
	for (i = 0; i < k_passcode_length; i++)
	{
		indicators[i] = find_child(_ui_widget_image, i + k_first_passcode_indicator_image, false);
	}
	c_ui_widget::initialize();
}

// @retail 0x2ba497
c_passcode_screen::c_passcode_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_passcode, channel, window_slot, user_flags)
{
	entered_count = 0;
}

// @retail 0x2ba45b
c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters)
{
	c_passcode_screen *screen = new c_passcode_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2ba455
screen_load_proc c_passcode_screen::get_load_proc()
{
	return passcode_screen_load;
}

/* The rows of the actions menu. */
enum
{
	_actions_row_edit = 0,
	_actions_row_rename = 1,
	_actions_row_delete = 2,
	k_actions_row_count
};

enum { k_actions_prompt_label = 2 };

enum
{
	_text_actions_edit = 0x400019e,
	_text_actions_rename = 0x600019f,
	_text_actions_delete = 0x60001a0,
	_text_actions_title_unknown = 0x6000233,
	_text_actions_title_profile = 0xe00019d,
	_text_actions_title_variant = 0xe00019c,
	_text_actions_prompt_profile = 0x1e000199,
	_text_actions_prompt_variant = 0x2300019a
};

// @retail 0x2baa9b
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters)
{
	c_actions_screen *screen = new c_actions_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->mode = _actions_screen_profile;
	screen->list.mode = _actions_screen_profile;
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2baae7
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters)
{
	c_actions_screen *screen = new c_actions_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->mode = _actions_screen_game_variant;
	screen->list.mode = _actions_screen_game_variant;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Sets the title and prompt for a profile or game variant if the third child label exists.
// An unknown mode sets only the fallback title.
// @retail 0x2baba2
void c_actions_screen::on_loaded()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, k_actions_prompt_label, false);

	if (text)
	{
		long string_handle;
		long title_id = _text_actions_title_unknown;

		switch (mode)
		{
		case _actions_screen_profile:
			string_handle = _text_actions_prompt_profile;
			title_id = _text_actions_title_profile;
			break;
		case _actions_screen_game_variant:
			string_handle = _text_actions_prompt_variant;
			title_id = _text_actions_title_variant;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
		title.widget_text_set_from_screen(title_id);
	}
	c_ui_screen::on_loaded();
}

// @retail 0x2bab33
c_actions_screen::c_actions_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_actions, channel, window_slot, user_flags, &list),
	mode(_actions_screen_profile),
	list(user_flags)
{
}

// @retail 0x2bab6f deleting c_actions_screen
// @retail 0x2bab8d destructor c_actions_screen

// Cancels the edit before navigation on B or Back. Returns true if the base handler consumes the event.
// Profile cancellation clears the same edit state that profile_edit_end clears after a save attempt.
// @retail 0x2bac18
bool c_actions_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			switch (mode)
			{
			case _actions_screen_profile:
				profile_edit_cancel();
				break;
			case _actions_screen_game_variant:
				game_variant_edit_cancel();
				break;
			default:
				__assume(0);
			}
			break;
		}
	}
	return c_ui_screen::on_event(event);
}

// @retail 0x2bac02
screen_load_proc c_actions_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case _actions_screen_profile:
		result = actions_screen_load_profile;
		break;
	case _actions_screen_game_variant:
		result = actions_screen_load_game_variant;
		break;
	default:
		__assume(0);
	}
	return result;
}

/* Lets the player choose a campaign's difficulty. The list saves the choice and then opens the solo loading screen or
   closes the squad menu. */
class c_difficulty_screen : public c_screen_with_menu
{
public:
	c_difficulty_screen(long channel, long window_slot, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_difficulty_list list;
};

// @retail 0x2bb3ed
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters)
{
	c_difficulty_screen *screen = new c_difficulty_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.is_for_squad = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb432
c_ui_screen *__stdcall difficulty_screen_load_squad(s_screen_parameters *parameters)
{
	c_difficulty_screen *screen = new c_difficulty_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.is_for_squad = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb477
c_difficulty_screen::c_difficulty_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_difficulty, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2bb4a9
screen_load_proc c_difficulty_screen::get_load_proc()
{
	return list.is_for_squad ? difficulty_screen_load_squad : difficulty_screen_load_campaign;
}

/* Lets the player choose a multiplayer map and shows a picture and a description of the one with the focus. */
class c_custom_game_maps_screen : public c_screen_with_menu
{
public:
	c_custom_game_maps_screen(long channel, long window_slot, word user_flags, long screen_id,
		bool follows_variant_choice);

	virtual void update_tree();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_custom_game_maps_list list;
	bool follows_variant_choice;
};

// @retail 0x2bb2db
c_ui_screen *__stdcall custom_game_maps_screen_load(s_screen_parameters *parameters)
{
	c_custom_game_maps_screen *screen = new c_custom_game_maps_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _screen_maps_for_squad, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the map list that follows a variant choice. Picking a map leaves the squad's map unchanged
// and takes the menu back only if the requested screen is in its history.
// @retail 0x2bb31d
c_ui_screen *__stdcall custom_game_maps_screen_load_after_variant(s_screen_parameters *parameters)
{
	c_custom_game_maps_screen *screen = new c_custom_game_maps_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _screen_maps, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb29f
c_custom_game_maps_screen::c_custom_game_maps_screen(long channel, long window_slot, word user_flags, long screen_id,
	bool follows_variant_choice) :
	c_screen_with_menu(screen_id, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	this->follows_variant_choice = follows_variant_choice;
}

// @retail 0x2bb384 deleting c_custom_game_maps_screen
// @retail 0x2bb3d8 destructor c_custom_game_maps_screen

// Tells the list whether it follows the choice of a variant.
// @retail 0x2bb373
void c_custom_game_maps_screen::on_loaded()
{
	list.follows_variant_choice = follows_variant_choice;
	c_ui_screen::on_loaded();
}

enum { k_map_picture_image = 1, k_map_description_label = 2 };

/* Shows the focused map's first image and localized description if the map is found.
   A null bitmap restores the widget's own image. */
// @retail 0x2c9b7c
void c_custom_game_maps_screen::update_tree()
{
	c_ui_widget *picture = find_child(_ui_widget_image, k_map_picture_image, false);
	c_ui_widget *text = find_child(_ui_widget_label, k_map_description_label, false);
	s_record_pool *data = list.data;
	s_level_datum *datum = (s_level_datum *)record_pool_lookup(data, list.get_focused_datum());

	if (datum)
	{
		s_multiplayer_level_entry *map = level_find_multiplayer_map(datum->map_id);

		if (map)
		{
			if (picture)
			{
				bitmap_widget_set_bitmap((c_ui_image *)picture,
					bitmap_tag_get_bitmap(map->picture.tag_index, 0));
			}
			if (text)
			{
				wchar_t *description = map->descriptions[language_get_current()];

				text->widget_get_text()->set_text((word *)description);
			}
		}
	}
	c_ui_widget::update_tree();
}

// @retail 0x2bb35f
screen_load_proc c_custom_game_maps_screen::get_load_proc()
{
	return follows_variant_choice ? custom_game_maps_screen_load_after_variant : custom_game_maps_screen_load;
}

// Returns the number of campaign options currently in the list.
// @retail 0x2b160c
long c_campaign_options_list::get_item_count()
{
	return data->actual_count;
}

// Returns the fixed number of rows available to display profiles.
// @retail 0x2b198a
long c_profile_select_list::get_item_count()
{
	return k_profile_select_row_count;
}

// Returns the visible rows' cached profile records and writes their capacity to count.
// @retail 0x2b198e
void *c_profile_select_list::get_companion_entries(long *count)
{
	*count = k_profile_select_row_count;
	return items;
}

// Calls the list's own method for the row that the player chose.
// @retail 0x2b27f9
void c_list_item_handler::invoke(s_widget_event_header **controller, long *item)
{
	(owner->*method)(controller, item);
}

/* The rows of the settings menu. */
enum
{
	_settings_row_profiles = 0,
	_settings_row_variants,
	k_settings_row_count
};

// Creates the rows for profiles and game variants.
// @retail 0x2b1cca
c_profile_variant_menu::c_profile_variant_menu(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_profile_variant_menu::handle_item)
{
	has_third_row = false;
	data = user_interface_data_new("settings list", k_settings_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

enum
{
	_text_settings_profiles = 0x17000196,
	_text_settings_variants = 0x10000197
};

/* Opens the selected editor. The first row asks which profile to edit.
   The second asks which game type to edit before choosing a variant. */
// @retail 0x2b1da9
void c_profile_variant_menu::handle_item(s_widget_event_header **controller, long *item)
{
	s_record_pool *items = data;

	if (record_pool_lookup(items, *item))
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		switch ((short)*item)
		{
		case _settings_row_profiles:
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_menu, k_window_channel_shared_window, (long)profile_select_screen_load);
			parameters.load(&parameters);
			break;
		case _settings_row_variants:
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_menu, k_window_channel_shared_window, (long)variant_game_engine_type_screen_load_edit);
			parameters.load(&parameters);
			break;
		}
	}
}

// Returns the settings menu's row count. The third row is never enabled.
// @retail 0x2b1d60
long c_profile_variant_menu::get_item_count()
{
	return has_third_row ? k_settings_row_count + 1 : k_settings_row_count;
}

enum
{
	k_visible_playlist_count = 16,
	k_maximum_saved_playlists = 0x1000,
	k_playlist_name_label = 3,
	k_playlist_description_label = 4
};

/* The screen lists matchmaking playlists or saved playlists.
   Edit mode adds a Create Playlist row above the saved files. Selecting it does nothing. */
enum e_playlist_listing_mode
{
	_playlist_listing_matchmaking = 0,
	_playlist_listing_edit,
	_playlist_listing_saved
};

enum { _text_create_playlist = 0x130001a1 };

/* The list looks up a saved playlist by cache entry type and file index. */
enum
{
	_playlist_cache_saved_file = 0,
	k_playlist_cache_entry_bytes = 0x2d9c,
	k_playlist_name_offset = 0x0c
};

/* The cached playlist starts after the file key, which is the type and index of the entry.
   Nothing reads the four bytes of playlist_start. The playlist's name follows them. */
struct s_playlist_data
{
	long playlist_start;
	word name[(k_playlist_cache_entry_bytes - k_playlist_name_offset) / (long)sizeof(word)];
};

struct s_playlist_entry
{
	s_playlist_entry();

	byte type;
	byte padding_after_type[3];
	long index;
	s_playlist_data playlist;
};
CHECK_SIZE(s_playlist_entry, k_playlist_cache_entry_bytes);
CHECK_OFFSET(s_playlist_entry, playlist.name, k_playlist_name_offset);

/* A row represents a matchmaking playlist (hopper), Create Playlist or, with neither flag set,
   a saved playlist. A hopper sets the rules for matching players and choosing maps and variants.
   The index selects a hopper or saved file. Create Playlist keeps index zero and previews hopper zero. */
struct s_playlist_item
{
	// The list tests creates through the flags word. A direct bit-field test changes
	// the loads in both the focus and label lookups.
	union
	{
		struct
		{
			word salt;
			short flags;
		};
		struct
		{
			dword : 16;  /* salt */
			dword is_hopper : 1;
			dword creates : 1;
			dword unused : 14;
		};
	};
	long index;
};
CHECK_SIZE(s_playlist_item, 8);
CHECK_OFFSET(s_playlist_item, flags, 2);

/* s_playlist_item::flags */
enum
{
	_playlist_item_hopper_bit = 0,
	_playlist_item_creates_bit,

	k_playlist_item_is_hopper_flag = 1 << _playlist_item_hopper_bit,
	k_playlist_item_creates_flag = 1 << _playlist_item_creates_bit
};

/* The rows of all three playlist screens. The flags choose whether the list offers matchmaking playlists, saved
   playlists or Create Playlist. The class takes its name from the pool label "playlist saved game file list",
   although the matchmaking screen shows no saved files. */
class c_playlist_saved_game_file_list : public c_ui_item_list
{
public:
	c_playlist_saved_game_file_list(word user_flags);

	virtual void initialize();
	virtual void update_tree();
	virtual bool on_event(s_widget_event *event) { return c_ui_item_list::on_event(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	void handle_item(s_widget_event_header **controller, long *item);
	void fill();
	s_playlist_data *find_playlist(byte type, long index);

	c_ui_list_entry items[k_visible_playlist_count];
	s_playlist_entry playlists[k_visible_playlist_count];
	bool includes_hoppers;
	bool includes_saved_files;
	bool includes_create_item;
	long unknown_2e24c; // The constructor sets this to NONE and nothing reads it.
	c_list_item_handler handler;
};

class c_playlist_listing_screen : public c_screen_with_menu
{
public:
	c_playlist_listing_screen(long channel, long window_slot, word user_flags, long mode);

	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_playlist_saved_game_file_list list;
	byte unknown2e87c[0x2e97c - 0x2e87c]; // Nothing sets or reads these 256 bytes.
	long mode;
};

// Marks this playlist cache entry as having no file.
// @retail 0x2b1ece
s_playlist_entry::s_playlist_entry()
{
	index = NONE;
}

// Creates an empty list with room for all saved playlists and Create Playlist. initialize fills it.
// @retail 0x2b1e08
c_playlist_saved_game_file_list::c_playlist_saved_game_file_list(word user_flags) :
	c_ui_item_list(user_flags),
	includes_hoppers(false),
	includes_saved_files(false),
	includes_create_item(false),
	unknown_2e24c(NONE),
	handler(this, (list_item_method)&c_playlist_saved_game_file_list::handle_item)
{
	data = user_interface_data_new("playlist saved game file list", k_maximum_saved_playlists + 1,
		sizeof(s_playlist_item));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b1eb0 deleting c_playlist_saved_game_file_list
// @retail 0x230e4d destructor c_playlist_saved_game_file_list

#include "saved_preferences.h"

void playlist_list_focus_playlist(c_playlist_saved_game_file_list *list);

/* Fills the playlist list according to its flags. The editor puts Create Playlist first.
   Matchmaking requires a valid hopper with readable maps and variants.
   Always-listed hoppers appear even below the access level required to enter. */
// @retail 0x2b1ff4
void c_playlist_saved_game_file_list::fill()
{
	long i;

	// Clearing the indices prevents matches against stale playlist names.
	record_pool_release_all(data);
	for (i = 0; i < k_visible_playlist_count; i++)
	{
		playlists[i].index = NONE;
	}
	if (includes_create_item)
	{
		s_playlist_item *item = &((s_playlist_item *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask];

		item->flags = (item->flags & ~k_playlist_item_is_hopper_flag) | k_playlist_item_creates_flag;
	}
	if (includes_hoppers)
	{
		for (i = 0; i < k_matchmaking_hopper_count; i++)
		{
			if (matchmaking_hopper_index_is_valid(i) &&
				(matchmaking_hopper_is_always_listed(i) ||
					((s_player_slot_view *)g_player_slots)[get_controller_index()].bungienet_user_level >=
						matchmaking_hopper_get_required_level(i)))
			{
				byte block[k_matchmaking_hopper_map_block_size];

				// The list skips hoppers whose map data cannot be read.
				if (matchmaking_hopper_read_map_block(i, (s_matchmaking_hopper_map_block *)block))
				{
					long datum = record_pool_allocate(data);
					s_playlist_item *item;

					if (datum == NONE)
					{
						break;
					}
					item = &((s_playlist_item *)data->data)[datum & k_record_pool_index_mask];
					item->index = i;
					item->flags = (item->flags & ~k_playlist_item_creates_flag) | k_playlist_item_is_hopper_flag;
				}
			}
		}
	}
	// Saved rows keep file indices for later name lookups.
	if (includes_saved_files)
	{
		long files[k_maximum_saved_playlists];
		long count = k_maximum_saved_playlists;

		// The list leaves out built-in files. The call reads and writes only the low half of count.
		saved_game_list_by_type(get_controller_index(), _saved_game_type_playlist, (word *)&count, files, false);
		for (i = 0; i < (word)count; i++)
		{
			long datum = record_pool_allocate(data);
			s_playlist_item *item;

			if (datum == NONE)
			{
				break;
			}
			item = &((s_playlist_item *)data->data)[datum & k_record_pool_index_mask];
			item->flags &= ~(k_playlist_item_is_hopper_flag | k_playlist_item_creates_flag);
			item->index = files[i];
		}
	}
}

// Builds the list and restores the last matchmaking selection when it is available.
// @retail 0x2b1ed5
void c_playlist_saved_game_file_list::initialize()
{
	fill();
	((c_widget *)this)->c_widget::initialize();
	playlist_list_focus_playlist(this);
}

// Focuses the playlist that was chosen last. Only the matchmaking list restores the index saved by
// global_preferences_set_playlist. If the player can no longer see that playlist, the default focus stays in place.
// @retail 0x2b1eef
void playlist_list_focus_playlist(c_playlist_saved_game_file_list *list)
{
	if (list->includes_create_item || global_preferences_globals.current.last_playlist_selection == NONE)
		return;
	long index = global_preferences_globals.current.last_playlist_selection;
	s_list_item_iterator iterator;
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	iterator.iterator.data = list->data;
	while (list_item_iterator_next(&iterator))
	{
		s_playlist_item *item = (s_playlist_item *)iterator.item;
		if (!(bool)(((dword)item->flags >> _playlist_item_creates_bit) & 1) &&
			list->includes_hoppers && TEST_FIELD_BIT(item->is_hopper) && item->index == index)
		{
			list->select_datum(iterator.iterator.datum_index);
			break;
		}
	}
}

// Finds the cached data of a saved playlist by its type and file index.
// A match returns the start of the cached playlist data. Its name starts four bytes later.
// The search returns null if no slot matches.
// @retail 0x2b221d
s_playlist_data *c_playlist_saved_game_file_list::find_playlist(byte type, long index)
{
	dword i;
	s_playlist_data *result = 0;

	for (i = 0; i < k_visible_playlist_count; i++)
	{
		if (playlists[i].type == type && playlists[i].index == index)
		{
			dword const offset = i * sizeof(s_playlist_entry);
			/* The result is &playlists[i].playlist. The original adds the offset of the entry last. */
			dword const &entry_offset = offset;

			result = (s_playlist_data *)((byte *)&playlists[0].playlist + entry_offset);
			break;
		}
	}
	return result;
}

/* Labels the row with the hopper name, cached playlist name or Create Playlist.
   Saved names stay blank because the list clears the cache indices and never fills them. */
// @retail 0x2b1f5f
void c_playlist_saved_game_file_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	long datum = widget_as_list_row(widget)->datum_index;

	if (datum != NONE)
	{
		c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

		if (text)
		{
			s_playlist_item *item = &((s_playlist_item *)data->data)[datum & k_record_pool_index_mask];

			if ((bool)(((dword)item->flags >> _playlist_item_creates_bit) & 1))
			{
				((c_label_widget_base *)text)->widget_text_set_from_screen(_text_create_playlist);
			}
			else
			{
				word *name = (word *)L"";

				PORT_ONLY(word hopper_name[k_matchmaking_hopper_name_length];) // the text widget copies the name below both branches
				if (item->is_hopper)
				{
					CONSOLE_ONLY(word hopper_name[k_matchmaking_hopper_name_length];)

					if (matchmaking_hopper_get_name(item->index, hopper_name))
					{
						name = hopper_name;
					}
				}
				else
				{
					s_playlist_data *playlist = find_playlist(_playlist_cache_saved_file, item->index);

					if (playlist)
					{
						name = playlist->name;
					}
				}
				text->widget_get_text()->set_text(name);
			}
		}
	}
}

long g_playlist_unreadable_file_index;

// Requests file deletion and reindexing and always returns true to close the dialog.
// The hopper dialog supplies no index, so the first call passes zero.
// Clearing the index even on failure makes later calls pass NONE.
// @retail 0x2b2310
bool __stdcall dialog_callback_delete_unreadable_playlist(long controller_index)
{
	saved_game_delete_and_reindex(g_playlist_unreadable_file_index);
	g_playlist_unreadable_file_index = NONE;
	return true;
}

/* Tries to set up matchmaking with the chosen hopper. An unreadable map block opens an error dialog.
   The party leader reuses the session. Other machines leave both sessions and must host a new party.
   The global preference is saved before the request. Even on rejection, a signed-in player's
   profile records the choice and the list starts to close. */
// @retail 0x2b2181
void playlist_list_choose_playlist(c_playlist_saved_game_file_list *list, long controller_index, long index)
{
	byte block[k_matchmaking_hopper_map_block_size];

	if (matchmaking_hopper_read_map_block(index, (s_matchmaking_hopper_map_block *)block))
	{
		if (network_session_manager_is_leader() || (session_lobby_leave_both(true),
			network_session_manager_host_session(_network_session_type_online, NULL, NULL)))
		{
			session_lobby_reset_settings();
			session_lobby_initialize_game(_lobby_game_matchmaking);
			network_session_interface_set_party_purpose(_party_purpose_matchmaking);
			window_manager_set_hopper_index(index);
			session_lobby_set_hopper(index);
			player_slot_set_last_playlist(controller_index, index);
			list->get_screen()->start_animation(_widget_animation_close);
		}
	}
	else
	{
		dialog_choice_show(_window_channel_dialog, _dialog_unreadable_playlist, k_window_channel_shared_window,
			1 << controller_index, dialog_callback_delete_unreadable_playlist, 0, 0);
	}
}

// Requests matchmaking for the chosen hopper. Saved files and the create command are ignored.
// @retail 0x2b2149
void c_playlist_saved_game_file_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_playlist_item *datum = (s_playlist_item *)record_pool_lookup(data, *item);

		if (datum && datum->is_hopper)
		{
			playlist_list_choose_playlist(this, (*controller)->controller_index, datum->index);
		}
	}
}

// Creates the screen without a definition (NONE). Each loader then chooses one with set_screen_id.
// @retail 0x230dce
c_playlist_listing_screen::c_playlist_listing_screen(long channel, long window_slot, word user_flags, long mode) :
	c_screen_with_menu(NONE, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	this->mode = mode;
}

// @retail 0x230e2f deleting c_playlist_listing_screen
// @retail 0x230e83 destructor c_playlist_listing_screen

/* Updates the preview with the name and description of the hopper at the focused row's index.
   Even the saved playlist screen treats every index except NONE as a hopper slot.
   Each failed lookup leaves the corresponding text unchanged. */
// @retail 0x2b225a
void c_playlist_listing_screen::update_tree()
{
	long datum = list.get_focused_datum();

	if (datum != NONE)
	{
		s_playlist_item *item = (s_playlist_item *)list.get_record(datum);

		if (item)
		{
			long stored_index = item->index;
			bool has_index = stored_index != NONE;
			long hopper_index = stored_index;

			if (has_index)
			{
				c_ui_widget *name_text = find_child(_ui_widget_label, k_playlist_name_label, false);
				c_ui_widget *description_text = find_child(_ui_widget_label, k_playlist_description_label, false);

				if (name_text)
				{
					word name[k_matchmaking_hopper_name_length];

					if (matchmaking_hopper_get_name(hopper_index, name))
					{
						name_text->widget_get_text()->set_text(name);
					}
				}
				if (description_text)
				{
					word description[k_matchmaking_hopper_description_length];

					if (matchmaking_hopper_get_description(hopper_index, description))
					{
						description_text->widget_get_text()->set_text(description);
					}
				}
			}
		}
	}
	c_ui_widget::update_tree();
}

// Opens the list of matchmaking playlists. The lobby submenu uses a different screen definition for the same list.
// @retail 0x230c8d
c_ui_screen *__stdcall playlist_listing_screen_load_matchmaking(s_screen_parameters *parameters)
{
	long screen_id = parameters->channel == _window_channel_submenu ? _screen_playlists_as_submenu : _screen_playlists;
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _playlist_listing_matchmaking);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = true;
	screen->list.includes_saved_files = false;
	screen->list.includes_create_item = false;
	screen->set_screen_id(screen_id);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Opens the list of the playlist editor. It has a create command above the saved files.
// @retail 0x230d08
c_ui_screen *__stdcall playlist_listing_screen_load_edit(s_screen_parameters *parameters)
{
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _playlist_listing_edit);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = false;
	screen->list.includes_saved_files = true;
	screen->list.includes_create_item = true;
	screen->set_screen_id(_screen_playlist_editing);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230d6b
c_ui_screen *__stdcall playlist_listing_screen_load_saved(s_screen_parameters *parameters)
{
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _playlist_listing_saved);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = false;
	screen->list.includes_saved_files = true;
	screen->list.includes_create_item = false;
	screen->set_screen_id(_screen_saved_playlists);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230e09
screen_load_proc c_playlist_listing_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case _playlist_listing_matchmaking:
		result = playlist_listing_screen_load_matchmaking;
		break;
	case _playlist_listing_edit:
		result = playlist_listing_screen_load_edit;
		break;
	case _playlist_listing_saved:
		result = playlist_listing_screen_load_saved;
		break;
	default:
		result = 0;
		break;
	}
	return result;
}

// Runs the standard list update for all playlist modes.
// @retail 0x2b1f5a
void c_playlist_saved_game_file_list::update_tree()
{
	((c_widget *)this)->c_widget::update_tree();
}

// Initializes the selected player's action list. update_tree fills it later for a valid online ID.
// @retail 0x2b5575
void c_y_menu_player_selected_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
}

enum
{
	_text_player_show_message = 0xc0002a7,
	_text_player_send_message = 0xc0002a6,
	_text_player_join_game = 0xa0002a8,
	_text_player_join_game_of_other_title = 0x90002a9,
	_text_player_make_leader = 0x1300042d,
	_text_player_invite_to_squad = 0x100002ae,
	_text_player_cancel_game_invite = 0x120002af,
	_text_player_send_friend_request = 0x130002b4,
	_text_player_cancel_friend_request = 0x150002b8,
	_text_player_invite_to_clan = 0x110002ba,
	_text_player_change_clan_rank = 0x160002c0,
	_text_player_mute = 0x40002c1,
	_text_player_unmute = 0x60002c2,
	_text_player_boot = 0xf0002c3,
	_text_player_remove_friend = 0x180002b9,
	_text_player_remove_from_clan = 0x100002bf,
	_text_player_cancel_clan_invite = 0x130002be
};

// Labels each action of the player menu. The action number finds the text, since the list leaves out the actions that
// do not fit the player.
// @retail 0x2b5c16
void c_y_menu_player_selected_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_player_action_count];

	table[0].item = _player_action_show_message;
	table[0].string_handle = _text_player_show_message;
	table[1].item = _player_action_accept_friend_request;
	table[1].string_handle = _text_accept_friend_request;
	table[2].item = _player_action_decline_friend_request;
	table[2].string_handle = _text_decline_friend_request;
	table[3].item = _player_action_send_message;
	table[3].string_handle = _text_player_send_message;
	table[4].item = _player_action_join_game;
	table[4].string_handle = _text_player_join_game;
	table[5].item = _player_action_join_game_of_other_title;
	table[5].string_handle = _text_player_join_game_of_other_title;
	table[6].item = _player_action_make_leader;
	table[6].string_handle = _text_player_make_leader;
	table[7].item = _player_action_send_feedback;
	table[7].string_handle = _text_send_feedback;
	table[8].item = _player_action_invite_to_squad;
	table[8].string_handle = _text_player_invite_to_squad;
	table[9].item = _player_action_cancel_game_invite;
	table[9].string_handle = _text_player_cancel_game_invite;
	table[10].item = _player_action_send_friend_request;
	table[10].string_handle = _text_player_send_friend_request;
	table[11].item = _player_action_cancel_friend_request;
	table[11].string_handle = _text_player_cancel_friend_request;
	table[12].item = _player_action_invite_to_clan;
	table[12].string_handle = _text_player_invite_to_clan;
	table[13].item = _player_action_change_clan_rank;
	table[13].string_handle = _text_player_change_clan_rank;
	table[14].item = _player_action_mute;
	table[14].string_handle = _text_player_mute;
	table[15].item = _player_action_unmute;
	table[15].string_handle = _text_player_unmute;
	table[16].item = _player_action_boot;
	table[16].string_handle = _text_player_boot;
	table[17].item = _player_action_remove_friend;
	table[17].string_handle = _text_player_remove_friend;
	table[18].item = _player_action_remove_from_clan;
	table[18].string_handle = _text_player_remove_from_clan;
	table[19].item = _player_action_cancel_clan_invite;
	table[19].string_handle = _text_player_cancel_clan_invite;
	list_item_set_table_text(this, item, table, 0, k_player_action_count);
}

bool online_is_logged_on();

// Builds the squad privacy menu with open and closed access. It adds invite-only access while logged on
// to the online service.
// @retail 0x2b51ee
c_squad_privacy_setting_list::c_squad_privacy_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_squad_privacy_setting_list::handle_item)
{
	data = user_interface_data_new("squad privacy setting list", k_lobby_privacy_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _lobby_privacy_open);
	if (online_is_logged_on())
	{
		list_item_add(this, _lobby_privacy_invite_only);
	}
	list_item_add(this, _lobby_privacy_closed);
	delegate_register(&item_handlers, &handler);
}

/* Focuses the current squad privacy setting if listed. Searches by value because the middle choice can be absent. */
// @retail 0x2b5361
void squad_privacy_setting_list_focus_current(c_squad_privacy_setting_list *list)
{
	long privacy = session_lobby_get_privacy();
	s_list_item_iterator iterator;

	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	iterator.iterator.data = list->data;
	while (list_item_iterator_next(&iterator))
	{
		if (((s_list_item_record *)iterator.item)->item == privacy)
		{
			list->select_datum(iterator.iterator.datum_index);
			break;
		}
	}
}

// Initializes the list and focuses the current party privacy setting if listed.
// @retail 0x2b52d5
void c_squad_privacy_setting_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	squad_privacy_setting_list_focus_current(this);
}

/* The rows of the player's settings in the pause menu. */
enum
{
	_player_setting_controller = 0,
	_player_setting_voice_output,
	_player_setting_voice_mask,
	_player_setting_online_visibility,
	k_player_setting_count
};

/* Opens the chosen setting of this player in the current window. The pause menu first tries to save any profile
   already being edited. */
// @retail 0x2b50d9
void c_mp_player_settings_game_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*item & k_record_pool_index_mask];
		s_screen_parameters parameters;

		long window;
		long channel;

		parameters.unused0c = 0;
		window = get_screen_window_slot();
		channel = get_screen_channel();
		screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
			channel, window, 0);
		switch (datum->item)
		{
		case _player_setting_controller:
			parameters.load = mp_controller_settings_screen_load;
			break;
		case _player_setting_voice_output:
			parameters.load = voice_output_screen_load_in_game;
			break;
		case _player_setting_voice_mask:
			parameters.load = voice_mask_screen_load_in_game;
			break;
		case _player_setting_online_visibility:
			parameters.load = xbox_live_appear_offline_screen_load;
			break;
		}
		if (parameters.load)
		{
			s_player_profile profile;
			long profile_index;

			if (g_window_manager.profile_edit.profile_index != NONE)
			{
				profile_edit_end();
			}
			player_slot_get_profile(get_controller_index(), &profile, &profile_index);
			profile_edit_begin(get_controller_index(), (s_player_profile_settings *)&profile, profile_index);
			parameters.load(&parameters);
		}
	}
}

// Requests the selected privacy setting and goes back even if the request fails.
// A missing row leaves the menu open.
// @retail 0x2b5324
void c_squad_privacy_setting_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		session_lobby_set_privacy(datum->item);
		window_manager_go_back(get_screen_channel(), get_screen_window_slot());
	}
}

// Returns the fixed number of row widgets. The list has three even when it omits invite-only access.
// @retail 0x2b51ea
long c_squad_privacy_setting_list::get_item_count()
{
	return k_lobby_privacy_count;
}

// Returns the rows shared by the profile and game variant actions menus.
// @retail 0x2ba65f
void *c_actions_list::get_item_data()
{
	return items;
}

// Creates the rows for editing, renaming and deleting.
// @retail 0x2ba6ae
c_actions_list::c_actions_list(word user_flags) :
	c_ui_item_list(user_flags),
	mode(_actions_screen_profile),
	handler(this, (list_item_method)&c_actions_list::handle_item)
{
	data = user_interface_data_new("actions list", k_actions_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2ba744 deleting c_actions_list
// @retail 0x2ba762 destructor c_actions_list

// Labels the rows for editing, renaming and deleting a file. Profiles and variants share the three labels.
// @retail 0x2ba798
void c_actions_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _actions_row_edit:
			string_handle = _text_actions_edit;
			break;
		case _actions_row_rename:
			string_handle = _text_actions_rename;
			break;
		case _actions_row_delete:
			string_handle = _text_actions_delete;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Returns true if the file index has the built-in bit set, including NONE.
   Built-in profiles and variants exist only in memory. The menu refuses all three actions on them. */
static inline bool saved_game_file_is_builtin(long file_index)
{
	return SAVED_GAME_INDEX_IS_BUILTIN(file_index);
}

bool player_slot_profile_in_use(long profile_index);

// Requests deletion of the custom game variant and returns true to close the dialog.
// @retail 0x2ba6a4
bool __stdcall dialog_callback_delete_game_variant(long controller)
{
	game_variant_remove_custom();
	return true;
}

// Requests deletion of the edited profile and returns true to close the dialog.
// @retail 0x2ba949
bool __stdcall dialog_callback_delete_profile(long controller)
{
	profile_edit_delete();
	return true;
}

/* Opens the editor for the current profile. A built-in one plays the error sound instead, as does a built-in variant
   in actions_list_edit_game_variant below. */
// @retail 0x2ba8a0
void actions_list_edit_profile(long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.profile_edit.profile_index))
	{
		ui_play_sound(_ui_sound_error);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, NULL, 1 << controller, _window_channel_menu,
			k_window_channel_shared_window, (long)profile_edit_screen_load_existing);
		parameters.load(&parameters);
	}
}

/* Opens the keyboard to rename a saved profile if space permits.
   Insufficient or unknown free space brings up an offer to open the dashboard's memory page. */
// @retail 0x2ba8e9
void actions_list_rename_profile(long controller)
{
	long profile_index = g_window_manager.profile_edit.profile_index;
	long blocks = saved_game_file_type_size_in_blocks(_saved_game_type_profile);

	if (saved_game_file_is_builtin(profile_index))
	{
		ui_play_sound(_ui_sound_error);
	}
	else if (saved_game_storage_has_free_blocks(blocks))
	{
		virtual_keyboard_open(controller, _virtual_keyboard_profile_name, g_window_manager.profile_edit.settings.name,
			k_profile_name_capacity);
	}
	else
	{
		dialog_choice_show(_window_channel_submenu, _dialog_no_space_for_profile, k_window_channel_shared_window,
			1 << controller, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
	}
}

/* Asks to delete the current profile unless it is built in or a signed-in player uses it. */
// @retail 0x2ba953
void actions_list_delete_profile(long controller)
{
	long profile_index = g_window_manager.profile_edit.profile_index;

	if (saved_game_file_is_builtin(profile_index))
	{
		dialog_ok_show(_window_channel_dialog, _dialog_profile_is_builtin, k_window_channel_shared_window,
			1 << controller, 0, 0);
	}
	else if (player_slot_profile_in_use(profile_index))
	{
		dialog_ok_show(_window_channel_dialog, _dialog_profile_is_in_use, k_window_channel_shared_window,
			1 << controller, 0, 0);
	}
	else
	{
		dialog_choice_show(_window_channel_dialog, _dialog_delete_profile, k_window_channel_shared_window,
			1 << controller, dialog_callback_delete_profile, 0, 0);
	}
}

// Opens the variant editor or plays the error sound for a built-in variant.
// @retail 0x2ba9ab
void actions_list_edit_game_variant(long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(_ui_sound_error);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, NULL, 1 << controller, _window_channel_menu,
			k_window_channel_shared_window, (long)variant_editing_screen_load);
		parameters.load(&parameters);
	}
}

/* Opens the keyboard to rename a saved variant after a fixed-size space check.
   Insufficient or unknown space prompts an offer to open dashboard memory.
   Done requests a save of the new name and pending edits. */
// @retail 0x2ba9f4
void actions_list_rename_game_variant(long controller)
{
	long blocks = saved_game_file_type_size_in_blocks(k_saved_game_file_first_variant_type);

	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(_ui_sound_error);
	}
	else if (saved_game_storage_has_free_blocks(blocks))
	{
		virtual_keyboard_open_for_variant(controller, _virtual_keyboard_saved_variant_name,
			saved_game_file_type_from_variant(&g_window_manager.edited_variant),
			(word *)g_window_manager.edited_variant.name, k_variant_name_capacity);
	}
	else
	{
		dialog_choice_show(_window_channel_submenu, _dialog_no_space_for_variant, k_window_channel_shared_window,
			1 << controller, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
	}
}

// Asks for confirmation before deleting a custom variant. A built-in variant plays the error sound.
// @retail 0x2baa60
void actions_list_delete_game_variant(c_actions_list *list, long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(_ui_sound_error);
	}
	else
	{
		dialog_confirm_show(_window_channel_submenu, list->get_screen_window_slot(), 1 << controller,
			dialog_callback_delete_game_variant, _dialog_delete_variant);
	}
}

// Starts editing, renaming or confirming deletion of the current profile or variant.
// The screen starts its exit animation even if the action fails or the item is missing.
// @retail 0x2ba7e3
void c_actions_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		switch ((short)*item)
		{
		case _actions_row_edit:
			switch (mode)
			{
			case _actions_screen_profile:
				actions_list_edit_profile((*controller)->controller_index);
				break;
			case _actions_screen_game_variant:
				actions_list_edit_game_variant((*controller)->controller_index);
				break;
			}
			break;
		case _actions_row_rename:
			switch (mode)
			{
			case _actions_screen_profile:
				actions_list_rename_profile((*controller)->controller_index);
				break;
			case _actions_screen_game_variant:
				actions_list_rename_game_variant((*controller)->controller_index);
				break;
			}
			break;
		case _actions_row_delete:
			switch (mode)
			{
			case _actions_screen_profile:
				actions_list_delete_profile((*controller)->controller_index);
				break;
			case _actions_screen_game_variant:
				actions_list_delete_game_variant(this, (*controller)->controller_index);
				break;
			}
			break;
		}
	}
	get_screen()->start_animation(_widget_animation_close);
}

// Creates a row for each controller setting.
// @retail 0x2b48c2
c_mp_controller_settings_game_list::c_mp_controller_settings_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_controller_settings_game_list::handle_item)
{
	data = user_interface_data_new("mp controller settings game list", k_controller_setting_count,
		sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _controller_setting_thumbsticks);
	list_item_add(this, _controller_setting_buttons);
	list_item_add(this, _controller_setting_look_sensitivity);
	list_item_add(this, _controller_setting_invert_look);
	list_item_add(this, _controller_setting_auto_level);
	list_item_add(this, _controller_setting_vibration);
	delegate_register(&item_handlers, &handler);
}

// Labels each controller setting in the pause menu by the option that opens its screen.
// @retail 0x2b49e6
void c_mp_controller_settings_game_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_controller_setting_count];

	table[0].item = _controller_setting_thumbsticks;
	table[0].string_handle = _text_thumbstick_settings;
	table[1].item = _controller_setting_buttons;
	table[1].string_handle = _text_button_settings;
	table[2].item = _controller_setting_look_sensitivity;
	table[2].string_handle = _text_look_sensitivity;
	table[3].item = _controller_setting_invert_look;
	table[3].string_handle = _text_invert_look;
	table[4].item = _controller_setting_auto_level;
	table[4].string_handle = _text_auto_level;
	table[5].item = _controller_setting_vibration;
	table[5].string_handle = _text_vibration;
	list_item_set_table_text(this, item, table, 0, k_controller_setting_count);
}

/* Handicap scales maximum shield and multiplayer damage to others to 100%, 75%, 50% or 25%. */
enum e_player_handicap
{
	_player_handicap_none = 0,
	_player_handicap_1,
	_player_handicap_2,
	_player_handicap_3,
	k_player_handicap_count
};

enum
{
	_text_handicap_none = 0xa0003d9,
	_text_handicap_1 = 0xa0003da,
	_text_handicap_2 = 0xa0003db,
	_text_handicap_3 = 0xa0003dc
};

// Creates a row for each level of handicap.
// @retail 0x2b4b43
c_handicap_settings_edit_list::c_handicap_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_handicap_settings_edit_list::handle_item)
{
	data = user_interface_data_new("handicap settings edit list", k_player_handicap_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Labels each row with the handicap level given by its row index.
// @retail 0x2b4bf0
void c_handicap_settings_edit_list::bind_item_row(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case _player_handicap_none:
			string_handle = _text_handicap_none;
			break;
		case _player_handicap_1:
			string_handle = _text_handicap_1;
			break;
		case _player_handicap_2:
			string_handle = _text_handicap_2;
			break;
		case _player_handicap_3:
			string_handle = _text_handicap_3;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Sets the player's handicap for a recognized row, then sends any local player record to the session and goes back. */
// @retail 0x2b4c45
void c_handicap_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	switch ((short)*item)
	{
	case _player_handicap_none:
		((s_player_slot_view *)g_player_slots)[(*controller)->controller_index].handicap = _player_handicap_none;
		break;
	case _player_handicap_1:
		((s_player_slot_view *)g_player_slots)[(*controller)->controller_index].handicap = _player_handicap_1;
		break;
	case _player_handicap_2:
		((s_player_slot_view *)g_player_slots)[(*controller)->controller_index].handicap = _player_handicap_2;
		break;
	case _player_handicap_3:
		((s_player_slot_view *)g_player_slots)[(*controller)->controller_index].handicap = _player_handicap_3;
		break;
	}
	player_slot_send_session_record((*controller)->controller_index);
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

/* Opens the chosen controller setting in the player's window. The pause menu first ends any
   previous edit even if saving fails. Each new choice triggers an immediate save attempt. */
// @retail 0x2b4a4d
void c_mp_controller_settings_game_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*item & k_record_pool_index_mask];
		s_screen_parameters parameters;

		long window;
		long channel;

		// The setting opens in the pause menu's window.
		parameters.unused0c = 0;
		window = get_screen_window_slot();
		channel = get_screen_channel();
		screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
			channel, window, 0);
		switch (datum->item)
		{
		case _controller_setting_thumbsticks:
			parameters.load = thumbstick_settings_screen_load_in_game;
			break;
		case _controller_setting_buttons:
			parameters.load = button_settings_screen_load_in_game;
			break;
		case _controller_setting_look_sensitivity:
			parameters.load = look_sensitivity_settings_screen_load_in_game;
			break;
		case _controller_setting_invert_look:
			parameters.load = invert_look_settings_screen_load_in_game;
			break;
		case _controller_setting_auto_level:
			parameters.load = auto_level_settings_screen_load_in_game;
			break;
		case _controller_setting_vibration:
			parameters.load = vibration_settings_screen_load_in_game;
			break;
		}
		// Each setting starts with a fresh profile copy or zeroed settings if the player is absent.
		if (parameters.load)
		{
			s_player_profile profile;
			long profile_index;

			if (g_window_manager.profile_edit.profile_index != NONE)
			{
				profile_edit_end();
			}
			player_slot_get_profile(get_controller_index(), &profile, &profile_index);
			profile_edit_begin(get_controller_index(), (s_player_profile_settings *)&profile, profile_index);
			parameters.load(&parameters);
		}
	}
}

// @retail 0x2b49c8 deleting c_mp_controller_settings_game_list
// @retail 0x2324e3 destructor c_mp_controller_settings_game_list

/* Each row opens a settings page if the game type has one. */
enum e_variant_editing_row
{
	_variant_editing_score = 0,
	_variant_editing_players,
	_variant_editing_teams,
	_variant_editing_own_rules,
	_variant_editing_vehicles,
	_variant_editing_weapons,
	k_variant_editing_row_count
};

enum
{
	_text_variant_score = 0xd000434,
	_text_variant_players = 0xe000430,
	_text_variant_teams = 0xc000435,
	_text_variant_own_rules = 0x1100042e,
	_text_variant_vehicles = 0xf000433,
	_text_variant_weapons = 0x11000436
};

// Creates a row for each category of variant settings.
// @retail 0x2b74c3
c_variant_editing_options_list::c_variant_editing_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_variant_editing_options_list::handle_item)
{
	data = user_interface_data_new("variant editing options list", k_variant_editing_row_count,
		sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		((s_list_item_record *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].item = (short)i;
	}
	delegate_register(&item_handlers, &handler);
}

// Labels the variant settings categories the same way for every game type.
// @retail 0x2b7581
void c_variant_editing_options_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_variant_editing_row_count];

	table[0].item = _variant_editing_score;
	table[0].string_handle = _text_variant_score;
	table[1].item = _variant_editing_players;
	table[1].string_handle = _text_variant_players;
	table[2].item = _variant_editing_teams;
	table[2].string_handle = _text_variant_teams;
	table[3].item = _variant_editing_own_rules;
	table[3].string_handle = _text_variant_own_rules;
	table[4].item = _variant_editing_vehicles;
	table[4].string_handle = _text_variant_vehicles;
	table[5].item = _variant_editing_weapons;
	table[5].string_handle = _text_variant_weapons;
	list_item_set_table_text(this, item, table, 0, k_variant_editing_row_count);
}

/* Opens the selected category of variant settings. The score, teams and game rules need a page for the
   variant's game type. If none exists, the menu stays open. Players, vehicles and weapons have pages
   common to all game types. */
// @retail 0x2b75e8
void c_variant_editing_options_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		long page = NONE;

		// Score, teams and rules use separate sets of pages indexed by game type.
		switch (datum->item)
		{
		case _variant_editing_score:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case _match_engine_capture_the_flag:
				page = k_first_variant_score_page + _variant_page_type_capture_the_flag;
				break;
			case _match_engine_slayer:
				page = k_first_variant_score_page + _variant_page_type_slayer;
				break;
			case _match_engine_oddball:
				page = k_first_variant_score_page + _variant_page_type_oddball;
				break;
			case _match_engine_king_of_the_hill:
				page = k_first_variant_score_page + _variant_page_type_king_of_the_hill;
				break;
			case _match_engine_juggernaut:
				page = k_first_variant_score_page + _variant_page_type_juggernaut;
				break;
			case _match_engine_territories:
				page = k_first_variant_score_page + _variant_page_type_territories;
				break;
			case _match_engine_assault:
				page = k_first_variant_score_page + _variant_page_type_assault;
				break;
			default:
				break;
			}
			break;
		case _variant_editing_players:
			page = _variant_page_players;
			break;
		case _variant_editing_teams:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case _match_engine_capture_the_flag:
				page = k_first_variant_team_page + _variant_page_type_capture_the_flag;
				break;
			case _match_engine_slayer:
				page = k_first_variant_team_page + _variant_page_type_slayer;
				break;
			case _match_engine_oddball:
				page = k_first_variant_team_page + _variant_page_type_oddball;
				break;
			case _match_engine_king_of_the_hill:
				page = k_first_variant_team_page + _variant_page_type_king_of_the_hill;
				break;
			case _match_engine_juggernaut:
				page = k_first_variant_team_page + _variant_page_type_juggernaut;
				break;
			case _match_engine_territories:
				page = k_first_variant_team_page + _variant_page_type_territories;
				break;
			case _match_engine_assault:
				page = k_first_variant_team_page + _variant_page_type_assault;
				break;
			default:
				break;
			}
			break;
		case _variant_editing_own_rules:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case _match_engine_capture_the_flag:
				page = k_first_variant_game_rules_page + _variant_page_type_capture_the_flag;
				break;
			case _match_engine_slayer:
				page = k_first_variant_game_rules_page + _variant_page_type_slayer;
				break;
			case _match_engine_oddball:
				page = k_first_variant_game_rules_page + _variant_page_type_oddball;
				break;
			case _match_engine_king_of_the_hill:
				page = k_first_variant_game_rules_page + _variant_page_type_king_of_the_hill;
				break;
			case _match_engine_juggernaut:
				page = k_first_variant_game_rules_page + _variant_page_type_juggernaut;
				break;
			case _match_engine_territories:
				page = k_first_variant_game_rules_page + _variant_page_type_territories;
				break;
			case _match_engine_assault:
				page = k_first_variant_game_rules_page + _variant_page_type_assault;
				break;
			default:
				break;
			}
			break;
		case _variant_editing_vehicles:
			page = _variant_page_vehicles;
			break;
		case _variant_editing_weapons:
			page = _variant_page_weapons;
			break;
		default:
			break;
		}

		// Score, teams and game rules leave the menu open if the game type has no page for that choice.
		if (page != NONE)
			variant_category_screen_open(page, _window_channel_menu, k_window_channel_shared_window,
				1 << (*controller)->controller_index);
	}
}

// @retail 0x2b7563 deleting c_variant_editing_options_list

/* The rows of the profile editor. */
enum
{
	_profile_edit_controller = 0,
	_profile_edit_multiplayer,
	_profile_edit_voice_output,
	_profile_edit_voice_mask,
	_profile_edit_online_visibility,
	_profile_edit_subtitles,
	k_profile_edit_row_count
};

// Creates a row for each group of profile settings.
// @retail 0x2b7900
c_player_profile_edit_list::c_player_profile_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_player_profile_edit_list::handle_item)
{
	data = user_interface_data_new("player profile edit list", k_profile_edit_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Labels each option of the profile editor by the index of its row.
// @retail 0x2b7990
void c_player_profile_edit_list::bind_item_row(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case _profile_edit_controller:
			string_handle = _text_controller_settings;
			break;
		case _profile_edit_multiplayer:
			string_handle = _text_multiplayer_settings;
			break;
		case _profile_edit_voice_output:
			string_handle = _text_voice_output;
			break;
		case _profile_edit_voice_mask:
			string_handle = _text_voice_mask;
			break;
		case _profile_edit_online_visibility:
			string_handle = _text_online_visibility;
			break;
		case _profile_edit_subtitles:
			string_handle = _text_subtitles;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Opens the selected profile setting. Controller and multiplayer settings have menus of their own.
   The other settings open as submenus, online visibility in the shared window and voice and subtitles
   in the current window. */
// @retail 0x2b79f9
void c_player_profile_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (record_pool_lookup(data, *item))
	{
		s_screen_parameters parameters;
		long window;

		switch ((short)*item)
		{
		case _profile_edit_controller:
			window_manager_open_menu_screen(1 << (*controller)->controller_index,
				(long)controller_settings_screen_load);
			break;
		case _profile_edit_multiplayer:
			window_manager_open_menu_screen(1 << (*controller)->controller_index,
				(long)multiplayer_settings_screen_load);
			break;
		case _profile_edit_voice_output:
			parameters.unused0c = 0;
			window = get_screen_window_slot();
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_submenu, window, (long)voice_output_screen_load);
			parameters.load(&parameters);
			break;
		case _profile_edit_voice_mask:
			parameters.unused0c = 0;
			window = get_screen_window_slot();
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_submenu, window, (long)voice_mask_screen_load);
			parameters.load(&parameters);
			break;
		case _profile_edit_online_visibility:
			parameters.unused0c = 0;
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_submenu, k_window_channel_shared_window, (long)xbox_live_appear_offline_screen_load);
			parameters.load(&parameters);
			break;
		case _profile_edit_subtitles:
			parameters.unused0c = 0;
			window = get_screen_window_slot();
			screen_parameters_initialize(&parameters, 0, NULL, 1 << (*controller)->controller_index,
				_window_channel_submenu, window, (long)subtitle_setting_screen_load);
			parameters.load(&parameters);
			break;
		}
	}
}

/* The rows of the friends' options. */
enum
{
	_friends_option_add_friend = 0,
	_friends_option_message_all,
	_friends_option_invite_all_to_game,
	_friends_option_voice_output,
	_friends_option_voice_mask,
	_friends_option_online_visibility,
	k_friends_option_count
};

enum
{
	_text_friends_message_all = 0x180002a0,
	_text_friends_invite_all_to_game = 0x170002a1
};

// Builds the friends' options. The one to invite friends to the game appears only in an online session.
// @retail 0x2b298d
c_friends_options_list::c_friends_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	name(0),
	recipient_buffer(0),
	recipient_capacity(0),
	source(0),
	handler(this, (list_item_method)&c_friends_options_list::handle_item)
{
	bool online = session_network_is_xbox_live();

	data = user_interface_data_new("friends options list", k_friends_option_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _friends_option_add_friend);
	list_item_add(this, _friends_option_message_all);
	if (online)
	{
		list_item_add(this, _friends_option_invite_all_to_game);
	}
	list_item_add(this, _friends_option_voice_output);
	list_item_add(this, _friends_option_voice_mask);
	list_item_add(this, _friends_option_online_visibility);
	delegate_register(&item_handlers, &handler);
}

// Labels each friends menu row by option number so the labels still fit when the menu omits game invitations.
// @retail 0x2b2ad9
void c_friends_options_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_friends_option_count];

	table[0].item = _friends_option_add_friend;
	table[0].string_handle = _player_text_add_friend;
	table[1].item = _friends_option_message_all;
	table[1].string_handle = _text_friends_message_all;
	table[2].item = _friends_option_invite_all_to_game;
	table[2].string_handle = _text_friends_invite_all_to_game;
	table[3].item = _friends_option_voice_output;
	table[3].string_handle = _text_voice_output;
	table[4].item = _friends_option_voice_mask;
	table[4].string_handle = _text_voice_mask;
	table[5].item = _friends_option_online_visibility;
	table[5].string_handle = _text_online_visibility;
	list_item_set_table_text(this, item, table, 0, k_friends_option_count);
}

// @retail 0x2b2abb deleting c_friends_options_list

// Builds the player's settings list. Guests see only controller settings.
// Others get voice options with System Link or account permission,
// and Appear Offline while connected to Xbox Live.
// @retail 0x2b4f5c
c_mp_player_settings_game_list::c_mp_player_settings_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_player_settings_game_list::handle_item)
{
	data = user_interface_data_new("mp player settings game list", k_player_setting_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _player_setting_controller);
	if (!player_slot_is_guest(get_controller_index()))
	{
		if (player_slot_can_use_voice(get_controller_index()))
		{
			list_item_add(this, _player_setting_voice_output);
			list_item_add(this, _player_setting_voice_mask);
		}
		if (online_is_logged_on())
		{
			list_item_add(this, _player_setting_online_visibility);
		}
	}
	delegate_register(&item_handlers, &handler);
}

// Labels the row by setting so omitted voice options leave the visibility label in the right place.
// @retail 0x2b508c
void c_mp_player_settings_game_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_player_setting_count];

	table[0].item = _player_setting_controller;
	table[0].string_handle = _text_controller_settings;
	table[1].item = _player_setting_voice_output;
	table[1].string_handle = _text_voice_output;
	table[2].item = _player_setting_voice_mask;
	table[2].string_handle = _text_voice_mask;
	table[3].item = _player_setting_online_visibility;
	table[3].string_handle = _text_online_visibility;
	list_item_set_table_text(this, item, table, 0, k_player_setting_count);
}

/* The rows of the clan's options. */
enum
{
	_clan_option_invite_player = 0,
	_clan_option_message_all,
	_clan_option_invite_all_to_game,
	_clan_option_leave,
	k_clan_option_count
};

enum
{
	_text_clan_message_all = 0x1a0002a3,
	_text_clan_invite_all_to_game = 0x190002a4,
	_text_clan_leave = 0xa0002a5
};

// Builds the clan menu from the stored rank. The lowest rank or a missing clan ID allows only Leave.
// Higher ranks can invite players by name, message the clan and invite it to a game on Xbox Live.
// The menu then clears the player's clan records and requests fresh data for online players except guests.
// @retail 0x2b233d
c_clan_options_list::c_clan_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	name(0),
	recipient_buffer(0),
	recipient_capacity(0),
	source(0),
	handler(this, (list_item_method)&c_clan_options_list::handle_item)
{
	long controller = get_controller_index();
	bool online = session_network_is_xbox_live();
	s_clan_membership membership;

	data = user_interface_data_new("clan options list", k_clan_option_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	if (player_slot_get_clan_roster_entry(controller, (s_player_clan_roster_entry *)&membership))
	{
		// The original repeats the rank test for each option.
		bool may_invite = membership.rank >= _clan_rank_may_invite;
		bool may_message = membership.rank >= _clan_rank_may_invite;

		bool may_invite_to_game = online && membership.rank >= _clan_rank_may_invite;
		if (may_invite)
		{
			list_item_add(this, _clan_option_invite_player);
		}
		if (may_message)
		{
			list_item_add(this, _clan_option_message_all);
		}
		if (may_invite_to_game)
		{
			list_item_add(this, _clan_option_invite_all_to_game);
		}
	}
	list_item_add(this, _clan_option_leave);
	delegate_register(&item_handlers, &handler);
	player_slot_refresh_clan(get_controller_index());
}

// Labels each clan option by its number, since the menu leaves out those that the player's rank or session rules out.
// @retail 0x2b24b2
void c_clan_options_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_clan_option_count];

	table[0].item = _clan_option_invite_player;
	table[0].string_handle = _player_text_invite_player_to_clan;
	table[1].item = _clan_option_message_all;
	table[1].string_handle = _text_clan_message_all;
	table[2].item = _clan_option_invite_all_to_game;
	table[2].string_handle = _text_clan_invite_all_to_game;
	table[3].item = _clan_option_leave;
	table[3].string_handle = _text_clan_leave;
	list_item_set_table_text(this, item, table, 0, k_clan_option_count);
}

// @retail 0x2b2494 deleting c_clan_options_list

bool player_slot_get_clan(long index, s_local_clan_info *identity);

/* Requests that the player leave the clan and always returns true to close the dialog.
   With at most one member, it requests deletion of the clan. If a task starts, the game
   opens the task screen. */
// @retail 0x2b278e
bool __stdcall dialog_callback_leave_clan(long controller_index)
{
	XONLINE_USER user;
	s_local_clan_info clan;

	// The slot copies the complete online user through a buffer of 32-bit words.
	player_slot_get_online_user(controller_index, (dword *)&user);
	if (player_slot_get_clan(controller_index, &clan))
	{
		long task_index;

		if (clan.member_count > 1)
		{
			task_index = online_team_member_remove(controller_index, &clan.xuid, &user.xuid);
		}
		else
		{
			task_index = online_team_delete(&clan.xuid, controller_index);
		}
		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_change, 0, 0);
		}
	}
	return true;
}

/* Handles clan invitations, group messages, game invitations and requests to leave.
   Unless the member count is one, the menu blocks leaving if the player's stored rank is leader
   and the available list contains no other leader of that clan. The menu closes even if nothing happens. */
// @retail 0x2b24ff
void c_clan_options_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		switch (datum->item)
		{
		case _clan_option_invite_player:
			if (name)
			{
				name[0] = 0;
				virtual_keyboard_open((*controller)->controller_index, _virtual_keyboard_clan_invite_gamertag, name,
					XONLINE_GAMERTAG_SIZE);
			}
			break;
		case _clan_option_invite_all_to_game:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.unused0c = 0;
			if (source && source->actual_count > 0)
			{
				if (!online_squad_can_invite_players((*controller)->controller_index))
				{
					break;
				}
				// gathers the members to write to
				count = 0;
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				while (count < recipient_capacity)
				{
					s_friend *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_friend *)iterator.item;

					// Both actions skip players with open clan invitations. Game invites also skip offline players and
					// squad members.
					if (member->xuid.qwUserID && !session_party_has_xuid(&member->xuid) &&
						!(member->status_flags & k_friend_open_clan_invite_flags) &&
							(member->status_flags & k_friend_is_online_flag))
					{
						XUID *recipient = &((XUID *)recipient_buffer)[count];
						++count;
						*recipient = member->xuid;
					}
				}
				if (count > 0)
				{
					// one message to all of them
					c_xbox_live_message_send_screen *screen;

					screen_parameters_initialize(&parameters, 0, NULL,
						1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
						(long)xbox_live_message_send_screen_load_game_invite);
					screen = (c_xbox_live_message_send_screen *)parameters.load(&parameters);
					if (screen)
					{
						XUID *recipients = (XUID *)recipient_buffer;

						screen->opener = _message_send_from_clan_options;
						screen->list.recipients = recipients;
						screen->list.recipient_count = count;
					}
					break;
				}
			}
			ui_play_sound(_ui_sound_error);
			break;
		}
		case _clan_option_message_all:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.unused0c = 0;
			if (source && source->actual_count > 0)
			{
				// gathers the members to write to
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				while (count < recipient_capacity)
				{
					s_friend *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_friend *)iterator.item;

					if (member->xuid.qwUserID && !(member->status_flags & k_friend_open_clan_invite_flags))
					{
						XUID *recipient = &((XUID *)recipient_buffer)[count];
						++count;
						*recipient = member->xuid;
					}
				}
				if (count > 0)
				{
					// one message to all of them
					c_xbox_live_message_send_screen *screen;

					screen_parameters_initialize(&parameters, 0, NULL,
						1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
						(long)xbox_live_message_send_screen_load_message);
					screen = (c_xbox_live_message_send_screen *)parameters.load(&parameters);
					if (screen)
					{
						XUID *recipients = (XUID *)recipient_buffer;

						screen->opener = _message_send_from_clan_options;
						screen->list.recipients = recipients;
						screen->list.recipient_count = count;
					}
					break;
				}
			}
			ui_play_sound(_ui_sound_error);
			break;
		}
		case _clan_option_leave:
		{
			long controller_index = (*controller)->controller_index;
			s_local_clan_info identity;

			if (player_slot_get_clan(controller_index, &identity))
			{
				bool is_only_leader = clan_user_is_only_leader(controller_index, &identity.xuid);

				if (identity.member_count != 1 && is_only_leader)
				{
					dialog_ok_show(get_screen_channel(), _dialog_last_clan_leader, get_screen_window_slot(),
						1 << (*controller)->controller_index, 0, 0);
				}
				else
				{
					dialog_confirm_show(get_screen_channel(), get_screen_window_slot(),
						1 << (*controller)->controller_index, dialog_callback_leave_clan, _dialog_leave_clan);
				}
			}
			break;
		}
		}
	}
	get_screen()->start_animation(_widget_animation_close);
}

// Handles friend requests by gamertag (the player's online name), group messages,
// voice settings and the option to appear offline. Xbox Live sessions also offer game invitations.
// @retail 0x2b2b40
void c_friends_options_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		switch (datum->item)
		{
		case _friends_option_add_friend:
			// A new friend request starts with no player selected.
			if (name)
			{
				window_manager_set_target_player(0, _target_player_clan_forget);
				name[0] = 0;
				virtual_keyboard_open((*controller)->controller_index, _virtual_keyboard_friend_gamertag, name,
					XONLINE_GAMERTAG_SIZE);
			}
			break;
		case _friends_option_invite_all_to_game:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.unused0c = 0;
			if (source && source->actual_count > 0)
			{
				// A closed squad or 16 occupied slots rules out invitations regardless of the game's player limit.
				if (!online_squad_can_invite_players((*controller)->controller_index))
				{
					break;
				}
				// gathers the friends to write to
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				while (count < recipient_capacity)
				{
					s_friend *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_friend *)iterator.item;
					// Both group actions leave out friends whose request is still open. Game invitations go only to
					// friends who are online and outside the squad.
					if (member->xuid.qwUserID && !session_party_has_xuid(&member->xuid) &&
						!(member->status_flags & k_friend_open_request_flags) &&
							(member->status_flags & k_friend_is_online_flag))
					{
						XUID *recipient = &((XUID *)recipient_buffer)[count];
						++count;
						*recipient = member->xuid;
					}
				}
				if (count > 0)
				{
					// one message to all of them
					c_xbox_live_message_send_screen *screen;

					screen_parameters_initialize(&parameters, 0, NULL,
						1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
						(long)xbox_live_message_send_screen_load_game_invite);
					screen = (c_xbox_live_message_send_screen *)parameters.load(&parameters);
					if (screen)
					{
						XUID *recipients = (XUID *)recipient_buffer;

						screen->opener = _message_send_from_friends_options;
						screen->list.recipients = recipients;
						screen->list.recipient_count = count;
					}
				}
				else
				{
					ui_play_sound(_ui_sound_error);
				}
			}
			else
			{
				ui_play_sound(_ui_sound_error);
			}
			break;
		}
		case _friends_option_message_all:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.unused0c = 0;
			if (source && source->actual_count > 0)
			{
				// gathers the friends to write to
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				iterator.iterator.data = source;
				while (count < recipient_capacity)
				{
					s_friend *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_friend *)iterator.item;
					// Ordinary messages can include offline friends and squad members.
					if (member->xuid.qwUserID && !(member->status_flags & k_friend_open_request_flags))
					{
						XUID *recipient = &((XUID *)recipient_buffer)[count];
						++count;
						*recipient = member->xuid;
					}
				}
				if (count > 0)
				{
					// one message to all of them
					c_xbox_live_message_send_screen *screen;

					screen_parameters_initialize(&parameters, 0, NULL,
						1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
						(long)xbox_live_message_send_screen_load_message);
					screen = (c_xbox_live_message_send_screen *)parameters.load(&parameters);
					if (screen)
					{
						XUID *recipients = (XUID *)recipient_buffer;

						screen->opener = _message_send_from_friends_options;
						screen->list.recipients = recipients;
						screen->list.recipient_count = count;
					}
				}
			}
			else
			{
				ui_play_sound(_ui_sound_error);
			}
			break;
		}
		// Voice and visibility use the same screens as profile editing.
		case _friends_option_voice_output:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.unused0c = 0;
			screen_parameters_initialize(&screen_parameters, 0, NULL,
				1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
				(long)voice_output_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		case _friends_option_voice_mask:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.unused0c = 0;
			screen_parameters_initialize(&screen_parameters, 0, NULL,
				1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
				(long)voice_mask_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		case _friends_option_online_visibility:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.unused0c = 0;
			screen_parameters_initialize(&screen_parameters, 0, NULL,
				1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
				(long)xbox_live_appear_offline_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		}
	}
	get_screen()->start_animation(_widget_animation_close);
}

enum
{
	_text_team_0 = 0x30001be,
	_text_team_1 = 0x40001bf,
	_text_team_2 = 0x50001c0,
	_text_team_3 = 0x60001c1,
	_text_team_4 = 0x60001c2,
	_text_team_5 = 0x60001c3,
	_text_team_6 = 0x50001c4,
	_text_team_7 = 0x40001c5
};

// Lists the available teams if teams are enabled. A separate rule allows no team (-1).
// @retail 0x2b4ce1
c_mp_change_teams_list::c_mp_change_teams_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_change_teams_list::handle_item)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();

	data = user_interface_data_new("mp change teams list", k_variant_team_limit + 1, sizeof(s_list_item_record));
	record_pool_activate(data);
	if (variant->rule_flags & k_variant_teams_flag)
	{
		dword teams = game_engine_get_selectable_teams();
		for (long team = 0; team < k_variant_team_limit; team++)
		{
			if (teams & (1 << team))
			{
				long datum = record_pool_allocate(data);
				if (datum != NONE)
				{
					((s_list_item_record *)data->data)[datum & k_record_pool_index_mask].item = (short)team;
				}
			}
		}
	}
	if (TEST_FIELD_BIT((variant->rule_flags >> _variant_optional_team_bit) & 1))
	{
		long datum = record_pool_allocate(data);
		if (datum != NONE)
		{
			((s_list_item_record *)data->data)[datum & k_record_pool_index_mask].item = NONE;
		}
	}
	delegate_register(&item_handlers, &handler);
}

// Labels each row by team number, with a separate label for playing without a team.
// @retail 0x2b4dcd
void c_mp_change_teams_list::bind_item_row(c_ui_widget *item, long unused)
{
	s_list_item_text table[k_variant_team_limit + 1];

	table[0].item = 0;
	table[0].string_handle = _text_team_0;
	table[1].item = 1;
	table[1].string_handle = _text_team_1;
	table[2].item = 2;
	table[2].string_handle = _text_team_2;
	table[3].item = 3;
	table[3].string_handle = _text_team_3;
	table[4].item = 4;
	table[4].string_handle = _text_team_4;
	table[5].item = 5;
	table[5].string_handle = _text_team_5;
	table[6].item = 6;
	table[6].string_handle = _text_team_6;
	table[7].item = 7;
	table[7].string_handle = _text_team_7;
	table[8].item = NONE;
	table[8].string_handle = _text_no_team;
	list_item_set_table_text(this, item, table, 0, k_variant_team_limit + 1);
}

/* Handles the team choice and closes the menu. If the party player's team changes,
   it saves the choice in the controller slot and requests a session update. */
// @retail 0x2b4e5a
void c_mp_change_teams_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*item & k_record_pool_index_mask];
		long player_index = session_party_find_controller_player((*controller)->controller_index);

		if (player_index != NONE)
		{
			s_player_properties *player = (s_player_properties *)session_party_get_player_properties(player_index);
			short team = player->team;

			if (team != datum->item)
			{
				((s_player_slot_view *)g_player_slots)[(*controller)->controller_index].team = datum->item;
				player_slot_send_session_record((*controller)->controller_index);
			}
		}
	}
	get_screen()->start_animation(_widget_animation_close);
}

// Labels the profile and variant rows. The menu never uses its third row widget.
// @retail 0x2b1d6e
void c_profile_variant_menu::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _settings_row_profiles:
			text->widget_text_set_from_screen(_text_settings_profiles);
			break;
		case _settings_row_variants:
			text->widget_text_set_from_screen(_text_settings_variants);
			break;
		}
	}
}

// Labels each kind of squad access by its number, since the menu can leave out the invite-only one.
// @retail 0x2b52e4
void c_squad_privacy_setting_list::bind_item_row(c_ui_widget *widget, long unused)
{
	s_list_item_text table[k_lobby_privacy_count];

	table[0].item = _lobby_privacy_open;
	table[0].string_handle = _text_lobby_open;
	table[1].item = _lobby_privacy_invite_only;
	table[1].string_handle = _text_lobby_invite_only;
	table[2].item = _lobby_privacy_closed;
	table[2].string_handle = _text_lobby_closed;
	list_item_set_table_text(this, widget, table, 0, k_lobby_privacy_count);
}

// Labels the row with the string ID that the caller of the dialog gave for this choice.
// @retail 0x2b8ccf
void c_multiple_choice_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(
			((s_list_item_value *)data->data)[widget_as_list_row(widget)->datum_index & k_record_pool_index_mask].value);
	}
}

// Labels each campaign option by its number, since the menu offers two or three of the five.
// @retail 0x2b1613
void c_campaign_options_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	s_list_item_text table[k_campaign_option_count];

	table[0].item = _campaign_option_resume;
	table[0].string_handle = _text_campaign_resume;
	table[1].item = _campaign_option_choose_level;
	table[1].string_handle = _text_campaign_choose_level;
	table[2].item = _campaign_option_play_together;
	table[2].string_handle = _text_campaign_play_together;
	table[3].item = _campaign_option_first_campaign;
	table[3].string_handle = _text_first_campaign;
	table[4].item = _campaign_option_first_campaign_together;
	table[4].string_handle = _text_cooperative_campaign;
	list_item_set_table_text(this, widget, table, 0, k_campaign_option_count);
}

/* Shows the name of the player now in the saved squad slot. An empty slot leaves the label blank. */
// @retail 0x2b83db
void c_potential_squad_leader_player_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

	if (text && widget_as_list_row(widget)->datum_index != NONE)
	{
		s_list_item_value *datum = &((s_list_item_value *)data->data)[widget_as_list_row(widget)->datum_index & k_record_pool_index_mask];

		if (session_party_has_player(datum->value))
		{
			word *name = (word *)((s_player_properties *)session_party_get_player_properties(datum->value))->name;

			text->widget_get_text()->set_text(name);
		}
		else
		{
			text->widget_get_text()->set_text((word *)L"");
		}
	}
}

// Returns a pointer to the user or friend ID in the caller's selection. feedback_target_xuid above does the same.
// Keep the record in place while using the pointer. A typed gamertag or no selection gives null.
static inline _XUID const *player_selection_get_xuid(s_target_player_selection *selection)
{
	_XUID const *result = 0;

	switch (selection->type)
	{
	case _target_player_user:
		result = &selection->xuid;
		break;
	case _target_player_friend:
		result = &selection->xuid;
		break;
	}
	return result;
}

/* The 12 bytes of an XUID and four spare bytes. The original clears all 16 bytes before it copies the selected
   player's XUID. The functions below reach the first 12 by a cast. The original also clears the last eight bytes
   in one go, which a member of type XUID would split in two. */
struct s_player_xuid_16
{
	unsigned __int64 id;
	dword flags;
	dword spare;
};

/* View of c_y_menu_player_selected_screen, a class private to online_y_menu_selected_player.cpp.
   It reaches the class's last field, the only one that is read from here. */
struct s_player_selected_screen_view
{
	byte fields_before_mode[0x10e8];
	long mode; /* an e_selected_player_source */
};
CHECK_SIZE(s_player_selected_screen_view, 0x10ec);

// Requests removal of the selected clan member and returns true to close the confirmation dialog.
// A rank of -1 requests removal.
// @retail 0x2b5f9b
bool __stdcall dialog_callback_remove_clan_member(long controller_index)
{
	clan_member_change_rank(controller_index, NONE);
	return true;
}

// Asks to join the selected player's game if the selection holds a friend record.
// Always returns true to close the confirmation dialog.
// @retail 0x2b5eeb
bool __stdcall dialog_callback_join_selected_player(long controller_index)
{
	online_friend_join_selected(controller_index);
	return true;
}

// Opens the selected player's message for the controller that chose it.
// @retail 0x2b5ecb
void y_menu_player_show_message(c_ui_widget *list, s_widget_event_header **controller)
{
	xbox_live_message_display_screen_open(1 << (*controller)->controller_index,
		((s_player_selected_screen_view *)list->parent)->mode);
}

// Requests to join the selected player's game. During a campaign the player must first
// confirm leaving it. For another title, the attempt can be reported to Xbox Live without joining.
// @retail 0x2b5ef9
void y_menu_player_join_game(s_widget_event_header **controller)
{
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		dialog_choice_show(_window_channel_dialog, _dialog_leave_game_to_join, k_window_channel_shared_window,
			1 << (*controller)->controller_index, dialog_callback_join_selected_player, 0, 0);
	}
	else
	{
		online_friend_join_selected((*controller)->controller_index);
	}
}

// Asks for a transfer of the squad's leadership to the selected player. The menu closes even if the player has
// already left.
// @retail 0x2b5f2e
void y_menu_player_promote_to_leader(bool *close)
{
	s_target_player_selection selection;

	_XUID const *xuid;

	window_manager_get_target_player(&selection);
	xuid = player_selection_get_xuid(&selection);
	if (xuid && session_party_has_xuid(xuid))
	{
		session_party_transfer_leadership(session_party_find_xuid(xuid));
	}
	*close = true;
}

// Opens feedback for the selected player and leaves the player menu open.
// @retail 0x2b5f6a
void y_menu_player_open_feedback(s_widget_event_header **controller, bool *close)
{
	live_feedback_open_for_player((*controller)->controller_index);
	*close = false;
}

// Opens the game invitation editor if the squad allows invitations.
// The check counts free slots out of 16 even when the game sets a lower player limit.
// @retail 0x2b5f7e
void y_menu_player_send_squad_invite(s_widget_event_header **controller)
{
	if (online_squad_can_invite_players((*controller)->controller_index))
	{
		online_message_open_composer((*controller)->controller_index, _online_message_kind_game_invite);
	}
}

// Asks for confirmation before removing the selected player from the clan.
// @retail 0x2b5fab
void y_menu_player_remove_from_clan(s_widget_event_header **controller)
{
	dialog_choice_show(_window_channel_submenu, _dialog_remove_clan_member, k_window_channel_shared_window,
		1 << (*controller)->controller_index, dialog_callback_remove_clan_member, 0, 0);
}

// Requests that Xbox Live mute the selected user or friend and lets the menu close.
// The latest read of this controller's mute list must have supplied a count.
// @retail 0x2b5fcb
void __stdcall y_menu_player_mute(s_widget_event_header **controller, bool *close)
{
	s_target_player_selection selection;
	s_player_xuid_16 xuid = { 0 };

	window_manager_get_target_player(&selection);
	switch (selection.type)
	{
	case _target_player_user:
		*(XUID *)&xuid = selection.xuid;
		break;
	case _target_player_friend:
		*(XUID *)&xuid = selection.xuid;
		break;
	default:
		__assume(0);
	}
	online_mutelist_add((*controller)->controller_index, (_XUID const *)&xuid);
	*close = true;
}

// Asks to hear the selected player's voice again and lets the menu close.
// The records of a user and a friend store the ID at the same offset, so either can be read through xuid.
// @retail 0x2b6021
void __stdcall y_menu_player_unmute(s_widget_event_header **controller, bool *close)
{
	s_target_player_selection selection;
	s_player_xuid_16 xuid = { 0 };

	window_manager_get_target_player(&selection);
	*(XUID *)&xuid = selection.xuid;
	online_mutelist_remove((*controller)->controller_index, (_XUID const *)&xuid);
	*close = true;
}

// Requests removal of the player's machine from the session unless the player has already left.
// Failure plays the error sound. Success can mean only a request to the host.
// Always returns true to close the dialog.
// @retail 0x2b609b
bool __stdcall dialog_callback_boot_selected_player(long controller_index)
{
	s_target_player_selection selection;

	_XUID const *xuid;

	window_manager_get_target_player(&selection);
	xuid = player_selection_get_xuid(&selection);
	if (xuid && session_party_has_xuid(xuid) && !session_party_boot_player(session_party_find_xuid(xuid)))
	{
		ui_play_sound(_ui_sound_error);
	}
	return true;
}

// Asks for confirmation before removing the selected player's machine from the party.
// @retail 0x2b60e3
void y_menu_player_boot(s_widget_event_header **controller)
{
	dialog_choice_show(_window_channel_submenu, _dialog_boot_player, k_window_channel_shared_window,
		1 << (*controller)->controller_index, dialog_callback_boot_selected_player, 0, 0);
}

// Creates the list without actions. update_tree adds them once the friends list is ready.
// @retail 0x2b54f4
c_y_menu_player_selected_list::c_y_menu_player_selected_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_y_menu_player_selected_list::handle_item),
	mode(_selected_player_any),
	has_built_actions(false)
{
	data = user_interface_data_new("Y-menu player selected list", k_player_action_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

/* Carries out the chosen action for the selected player. The player menu stays open under the feedback
   dialog. The other actions close it. */
// @retail 0x2b5d3b
void c_y_menu_player_selected_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	bool close = true;

	if (*datum_index != NONE)
	{
		s_list_item_record *datum = &((s_list_item_record *)data->data)[*datum_index & k_record_pool_index_mask];

		switch (datum->item)
		{
		case _player_action_show_message:
			y_menu_player_show_message(this, controller);
			break;
		case _player_action_accept_friend_request:
			online_friend_request_accept((*controller)->controller_index);
			break;
		case _player_action_decline_friend_request:
			online_friend_request_decline((*controller)->controller_index);
			break;
		case _player_action_send_message:
			online_message_open_composer((*controller)->controller_index, _online_message_kind_plain);
			break;

		// Joining a friend uses the same request even when the friend is playing another game.
		case _player_action_join_game:
			y_menu_player_join_game(controller);
			break;
		case _player_action_join_game_of_other_title:
			y_menu_player_join_game(controller);
			break;
		case _player_action_make_leader:
			y_menu_player_promote_to_leader(&close);
			break;
		case _player_action_send_feedback:
			y_menu_player_open_feedback(controller, &close);
			break;

		case _player_action_invite_to_squad:
			y_menu_player_send_squad_invite(controller);
			break;
		case _player_action_cancel_game_invite:
			online_player_cancel_game_invite((*controller)->controller_index);
			break;
		case _player_action_send_friend_request:
			online_message_open_composer((*controller)->controller_index, _online_message_kind_friend_request);
			break;
		case _player_action_cancel_friend_request:
			online_friend_request_cancel((*controller)->controller_index);
			break;
		case _player_action_invite_to_clan:
			online_message_open_composer((*controller)->controller_index, _online_message_kind_clan_invite);
			break;
		case _player_action_change_clan_rank:
			clan_member_privileges_screen_open(controller);
			break;

		case _player_action_mute:
			y_menu_player_mute(controller, &close);
			break;
		case _player_action_unmute:
			y_menu_player_unmute(controller, &close);
			break;
		case _player_action_boot:
			y_menu_player_boot(controller);
			break;
		case _player_action_remove_friend:
			online_friend_prompt_removal((*controller)->controller_index);
			break;
		case _player_action_remove_from_clan:
			y_menu_player_remove_from_clan(controller);
			break;
		// A rank of -1 also requests cancellation of an outstanding clan invitation.
		case _player_action_cancel_clan_invite:
			clan_member_change_rank((*controller)->controller_index, NONE);
			break;
		default:
			__assume(0);
		}
	}
	if (close)
	{
		get_screen()->start_animation(_widget_animation_close);
	}
}

long online_get_nat_type(void);

extern long g_online_logon_qos_probe;

/* Passes the result of the sign-in probe to the session to update its bandwidth estimate
   and record the type of network address translation (NAT). The probe measures the quality of
   service (QoS) of the connection.
   Requests release of the probe and clears its handle even without a result. */
// @retail 0x2bb0e9
void online_logon_finish_qos_probe(void)
{
	if (g_online_logon_qos_probe != NONE)
	{
		s_qos_result result;

		if (qos_target_result(g_online_logon_qos_probe, 0, &result))
		{
			session_record_connection_probe((const byte *)&result, online_get_nat_type());
		}
		qos_release(g_online_logon_qos_probe);
		g_online_logon_qos_probe = NONE;
	}
}

/* Gives the option number of the row with the focus, or -1 without one. */
// @retail 0x2b18b7
short list_options_focused_option(c_ui_item_list *list)
{
	long datum_index = list->get_focused_datum();
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(list->data, datum_index);
	short result;

	if (datum)
	{
		result = datum->item;
	}
	else
	{
		result = NONE;
	}
	return result;
}

/* the third label directly under the dialog */
enum { k_campaign_option_description_label = 2 };

/* Shows the description of the focused option. Both campaign sign-in entries use the same description. */
// @retail 0x2b18d5
void c_campaign_options_dialog::update_tree()
{
	short item = list_options_focused_option(&list);
	c_label_widget_base *text =
		(c_label_widget_base *)find_child(_ui_widget_label, k_campaign_option_description_label, false);
	long string_handle;

	switch (item)
	{
	case _campaign_option_resume:
		string_handle = _text_campaign_resume_help;
		break;
	case _campaign_option_choose_level:
		string_handle = _text_campaign_choose_level_help;
		break;
	case _campaign_option_play_together:
		string_handle = _text_campaign_play_together_help;
		break;
	case _campaign_option_first_campaign:
		string_handle = _text_first_campaign_help;
		break;
	case _campaign_option_first_campaign_together:
		string_handle = _text_campaign_play_together_help;
		break;
	default:
		string_handle = NONE;
		break;
	}
	if (text && string_handle != NONE)
	{
		text->widget_text_set_from_screen(string_handle);
	}
	c_ui_widget::update_tree();
}

// @retail 0x2b19bd destructor c_profile_select_list

// Copies the player's emblem to the bipeds (two-legged characters) of the preview. The widget's definition names them,
// and the scenario's table of object names leads from a name to its object.
// @retail 0x2b102f
void model_widget_set_emblem(c_ui_model_view *widget, dword const *emblem)
{
	s_scenario_name_table *table = (s_scenario_name_table *)g_scenario;
	for (long i = 0; i < widget->definition->object_count; ++i)
	{
		char const *name = widget->definition->objects[i];
		if (name[0])
		{
			short index = scenario_find_object_name(name, table);
			if (index != NONE)
			{
				long object_index = object_from_scenario_name(index);
				if (object_index != NONE)
				{
					s_object_header_datum *header =
						&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
					if (header->type == _object_kind_biped)
						header->object->emblem_settings = *emblem;
				}
			}
		}
	}
}

// Requests an animation mode for each preview biped, continuing past failures.
// @retail 0x2b0eeb
void model_widget_play_animation(c_ui_model_view *widget, long mode)
{
	s_model_block *definition = widget->definition;
	if (definition && definition->object_count > 0)
	{
		s_scenario_name_table *table = (s_scenario_name_table *)g_scenario;
		for (long i = 0; i < definition->object_count; ++i)
		{
			char const *name = definition->objects[i];
			if (name[0])
			{
				short index = scenario_find_object_name(name, table);
				if (index != NONE)
				{
					long object_index = object_from_scenario_name(index);
					if (object_index != NONE && ((s_object_header_datum *)g_object_headers->data)
						[object_index & k_object_pool_index_mask].type == _object_kind_biped)
						unit_animation_set_mode(object_index, 0.0f, k_animation_set_tries_default_set_flag, mode,
							_string_id_current);
				}
			}
			/* The original reads the definition again after each object. */
			definition = widget->definition;
		}
	}
}

// Gives the bipeds of the preview a tint. Each named biped that has this color slot takes the new tint as both its
// base and current color. Change colors are enabled on the shared object definition.
// @retail 0x2b0f76
void model_widget_set_tint_color(c_ui_model_view *widget, long color_index, point3f const *color)
{
	for (long i = 0; i < widget->definition->object_count; ++i)
	{
		char const *name = widget->definition->objects[i];
		if (name[0])
		{
			short named_index = scenario_find_object_name(name, (s_scenario_name_table *)g_scenario);
			if (named_index != NONE)
			{
				long object_index = object_from_scenario_name(named_index);
				if (object_index != NONE && ((s_object_header_datum *)g_object_headers->data)
					[object_index & k_object_pool_index_mask].type == _object_kind_biped)
				{
					object_change_color_store(object_index, color_index, color);
					long tag = ((s_object_header_datum *)g_object_headers->data)
						[object_index & k_object_pool_index_mask].object->definition_index;
					((s_object_definition *)g_tag_instances[tag & k_tag_index_mask].bytes)->runtime_flags |=
						k_object_shows_change_colors_flag;
				}
			}
		}
	}
}

#include "online_tasks.h"

// Polls sign-in and starts a connection probe on success. The caller waits while the return value is true and
// completion is false.
// A failed lookup allows a retry. A finished probe sets completion and releases its handle even without a result.
// Both cases return true. Missing or failed sign-in returns false when no probe is active.
// @retail 0x2bb04e
bool online_logon_update_qos_probe(long task_index, bool *completion)
{
	bool result = false;
	*completion = false;
	if (g_online_logon_qos_probe != NONE)
	{
		result = true;
		bool probe_complete = qos_is_complete(g_online_logon_qos_probe);
		// The original keeps this answer on the stack.
		bool const &kept = probe_complete;
		if (kept)
			*completion = true;
	}
	else
	{
		if (task_index != NONE)
		{
			s_online_operation_record *task = online_task_from_index(task_index);
			if (task)
			{
				long status = online_task_get_logon_status(task_index);
				long type = online_task_get_type(task_index);
				if (status != _online_logon_in_progress)
				{
					if (status == _online_logon_connected)
					{
						g_online_logon_qos_probe = qos_service_lookup();
						result = true;
					}
					else if (type == _online_task_type_change_users)
						dialog_show_online_logon_error(status, true);
				}
				else if (!(task->flags & _online_task_finished_flag) &&
					(type == _online_task_type_logon || type == _online_task_type_change_users))
					result = true;
			}
		}
	}
	if (!result || *completion)
		online_logon_finish_qos_probe();
	return result;
}

void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode);

// Tries to give squad leadership to the chosen player's machine. Even a request to the host counts as success.
// On success, requests a countdown interruption if the party is counting down, starting or playing.
// online_player_actions.cpp sets should_join_friend if the leader chooses a successor in order to join a friend.
// Then a failed transfer is tried again with the first remote player, and the join follows even if both fail.
// An empty slot skips both attempts, but not the join.
// @retail 0x2b8497
void c_potential_squad_leader_player_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_value *entry = (s_list_item_value *)record_pool_lookup(data, *item);
	if (entry && session_party_has_player(entry->value))
	{
		if (!session_party_transfer_leadership(entry->value))
		{
			if (!should_join_friend)
			{
				goto animate;
			}
			if (!session_party_transfer_leadership(NONE))
				goto finish;
		}
		if (session_lobby_is_counting_down_starting_or_playing())
		{
			session_party_machine_count();
			session_lobby_interrupt_countdown((*controller)->controller_index, k_countdown_restart_seconds);
		}
	}
finish:
	if (should_join_friend)
	{
		s_target_player_selection selection;
		window_manager_get_target_player(&selection);
		online_friend_join_game(&selection.friend_record, (*controller)->controller_index,
			_friend_join_after_leader_choice);
	}
animate:
	get_screen()->start_animation(_widget_animation_close);
}

#define k_music_share_of_loading_bar 0.3f
#define k_map_share_of_loading_bar 0.7f
#define k_campaign_initial_progress_tolerance 0.001f
#define k_campaign_loading_bar_tolerance 0.0001f

real g_campaign_loading_initial_progress;
real g_campaign_loading_bar_fraction;
dword g_campaign_loading_update_time;

struct s_main_menu_music;

// Advances the loading bar toward an estimate based on the map, its dependencies and the menu music timer.
// The timer starts when the game asks the music to stop. Its share stays zero while music is enabled,
// while the loop has a sound index or if the silence interval is one millisecond or less.
// A positive interval also limits how fast the bar advances.
// @retail 0x2c52e7
void __stdcall campaign_loading_update_progress(char const *map_path)
{
	real progress = map_load_get_progress((byte *)map_path, _map_load_progress_fraction, _map_type_campaign);
	real step = 1.0f;
	real duration = (real)(long)main_menu_music_silence_time();
	dword now = GetTickCount();
	real elapsed = (real)(now - g_campaign_loading_update_time);
	g_campaign_loading_update_time = now;
	if (duration > 0.0f)
	{
		real clamped = elapsed > 0.0 ? elapsed : 0.0;
		step = clamped / duration;
	}
	// The map's share of the bar counts from what had been loaded at the first sample. If at most 0.1 percent was
	// left then, the share is full from the start.
	if (0.0f > g_campaign_loading_initial_progress)
		g_campaign_loading_initial_progress = progress;
	if (!(k_campaign_initial_progress_tolerance >= 1.0f - g_campaign_loading_initial_progress))
	{
		if (g_campaign_loading_initial_progress > progress) progress = g_campaign_loading_initial_progress;
		else if (progress > 1.0f) progress = 1.0f;
		progress = (progress - g_campaign_loading_initial_progress) / (1.0f - g_campaign_loading_initial_progress);
		if (0.0f > progress) progress = 0.0f;
		else if (progress > 1.0f) progress = 1.0f;
	}
	else progress = 1.0f;
	// The music state includes the stop tick just past the window manager's music fields.
	real target =
		main_menu_music_silence_fraction((s_main_menu_music const *)&g_window_manager.main_menu_music) *
			k_music_share_of_loading_bar + progress * k_map_share_of_loading_bar;
	// A lower estimate leaves the bar in place.
	if (target >= g_campaign_loading_bar_fraction)
	{
		g_campaign_loading_bar_fraction += step;
		if (!(target > g_campaign_loading_bar_fraction)) g_campaign_loading_bar_fraction = target;
	}
}

// Builds the loading screen, discards its children and starts the bar at zero.
// The transition reads the fraction by address. Initial progress of -1 makes the first
// update measure how much of the map is already loaded.
// @retail 0x2c5224
void c_campaign_loading_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout = { 0, 1, { { 0, 0, 0, 0 } } }; // no container, one pane without buttons or a list
	build(&layout);
	c_ui_widget::dispose();
	delete_children();
	g_campaign_loading_initial_progress = -1.0f;
	g_campaign_loading_bar_fraction = 0.0f;
	g_campaign_loading_update_time = GetTickCount();
	screen_transition_start((long)&g_campaign_loading_bar_fraction);
	c_ui_widget::initialize();
}

// Sets up the profile selector. It keeps six profile records for the six rows it can show at once.
// @retail 0x2b1942
c_profile_select_list::c_profile_select_list(word user_flags) : c_profile_selection_list_base(user_flags)
{
}

// @retail 0x2b19a1 deleting c_profile_select_list

// @retail 0x2b1a7c
screen_load_proc c_profile_select_screen::get_load_proc()
{
	return profile_select_screen_load;
}

// Sets up profile editing with a preview. Selecting a readable saved profile opens
// its actions without signing in.
// @retail 0x2b1a1c
c_profile_select_screen::c_profile_select_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_profile_select, channel, window_slot, user_flags, &profile_choices),
	profile_choices(user_flags)
{
	is_new_entry_focused = false;
	profile_choices.is_edit_mode = true;
	// As in the original, this overwrites the inline constructor's NONE profile index with zero.
	memset(&selected, 0, sizeof(selected));
}

// @retail 0x2b1a9e destructor c_profile_select_screen

// Requests the menu preview animation for the named bipeds when the model widget opens.
// @retail 0x2b0b96
void c_ui_model_view::initialize()
{
	c_ui_widget::initialize();
	model_widget_play_animation(this, _animation_mode_menu_preview);
}

#include "player_team_colors.h"

// Shows only the model matching the player's appearance, with the profile's emblem
// and all four colors without a team override.
// @retail 0x2b10a3
void model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long model)
{
	bool visible = false;
	if (appearance)
		visible = model == ((s_player_appearance const *)appearance)->model;
	widget->is_visible = visible;
	if (visible)
	{
		color3f colors[k_appearance_color_count];
		player_get_appearance_colors(NONE, false, (s_player_appearance const *)appearance, colors);
		model_widget_set_emblem(widget, (dword const *)&((s_player_appearance const *)appearance)->emblem_foreground);
		// The tint setter takes the three RGB components as the coordinates of a point.
		model_widget_set_tint_color(widget, 0, (point3f *)&colors[0]);
		model_widget_set_tint_color(widget, 1, (point3f *)&colors[1]);
		model_widget_set_tint_color(widget, 2, (point3f *)&colors[2]);
		model_widget_set_tint_color(widget, 3, (point3f *)&colors[3]);
	}
}

/* Builds the selected player's action list. The list update calls this separately to match the original's code. */
PRIVATE __declspec(noinline) void y_menu_player_update_actions(c_y_menu_player_selected_list *list);

// Builds Y menu actions from the players' relationship, session status and source list.
// Feedback comes last. A zero user ID marks the list as built without changing its records.
// @retail 0x2b55ae
PRIVATE void y_menu_player_update_actions(c_y_menu_player_selected_list *list)
{
	long controller = list->get_controller_index();
	s_target_player_selection selection;
	XONLINE_USER identity;
	s_player_clan_roster_entry own_clan_entry;
	window_manager_get_target_player(&selection);
	// The slot copies the complete online user through a buffer of 32-bit words.
	player_slot_get_online_user(controller, (dword *)&identity);
	player_slot_get_clan_roster_entry(controller, &own_clan_entry);
	XUID const *xuid = player_selection_get_xuid(&selection);
	if (xuid && xuid->qwUserID)
	{
		record_pool_release_all(list->data);
		// what the lists, the parties and the messages tell about the player
		bool listed_friend, on_clan_members_list, has_listed_session_id;
		dword flags;
		DWORD title;
		friends_lists_get_user(xuid, &listed_friend, &on_clan_members_list, &flags, &title, &has_listed_session_id, 0);
		// The clan list can supply an XONLINE_FRIEND too.
		bool has_friend_record = selection.type == _target_player_friend;
		bool self = xuid_equal(xuid, &identity.xuid, false);
		bool online = (bool)(flags & k_friend_is_online_flag);
		bool in_active_session = network_session_interface_has_user(xuid);
		long player = session_party_find_xuid(xuid);
		bool in_party = session_party_has_xuid(xuid);
		bool joinable = ((flags & k_friend_is_joinable_flag) != 0 || in_active_session);
		bool can_join = online && has_listed_session_id && joinable && !self && !in_party && has_friend_record;
		bool can_join_title = online_title_is_this_title(title) && can_join;
		long mode = list->mode;
		bool has_message = online_messages_find_from(xuid, controller, mode);
		bool is_muted = online_mutelist_contains(controller, xuid);
		bool online_party = session_network_is_xbox_live();
		bool is_leader = network_session_manager_is_leader();
		bool on_this_machine = in_active_session && player != NONE && session_party_player_is_local(player);
		s_local_clan_info own_clan;
		bool in_clan = local_clan_get(&own_clan);
		// which of the actions fit
		bool confirmed_friend = listed_friend && !(flags & k_friend_open_request_flags);
		bool confirmed_clan_member = on_clan_members_list && !(flags & k_friend_open_clan_invite_flags);
		bool allow_join = session_lobby_can_join_friend();
		bool can_answer_friend_request = list->mode == _selected_player_friend &&
			!online_messages_has_friend_request_from(xuid, controller) && (flags & k_friend_received_request_flag);
		bool can_send_message = (confirmed_friend || confirmed_clan_member) && !self;
		bool can_join_game = can_join_title && !self && allow_join;
		bool can_join_other_title = !can_join_game && can_join && !self && allow_join;
		bool can_promote_leader = is_leader && in_party && !on_this_machine;
		bool can_send_feedback = !self && (list->mode == _selected_player_recent ||
			list->mode == _selected_player_postgame);
		bool can_invite_to_squad = !in_party && !self && ((list->mode == _selected_player_postgame && in_active_session) ||
			(list->mode != _selected_player_recent && can_send_message));
		// The user has invited the player to the game, who has not declined yet.
		bool can_cancel_game_invite = online_party && !self && (flags & k_friend_sent_game_invite_flag);
		bool can_add_friend = !listed_friend && !self;
		bool can_cancel_friend_request = listed_friend && (flags & k_friend_sent_request_flag) &&
			(list->mode == _selected_player_friend || list->mode == _selected_player_recent);
		bool can_remove_friend = listed_friend && !(flags & k_friend_open_request_flags) &&
			list->mode == _selected_player_friend;
		// The slot holds the packed clan record as bytes.
		long rank = ((s_clan_membership *)&own_clan_entry)->rank;
		bool can_invite_to_clan = in_clan && !on_clan_members_list && !self && rank >= _clan_rank_may_invite &&
			list->mode != _selected_player_postgame && list->mode != _selected_player_clan_member;
		bool can_cancel_clan_invite = !can_invite_to_clan && on_clan_members_list && !self &&
			(flags & k_friend_sent_clan_invite_flag) && list->mode == _selected_player_clan_member;
		bool can_remove_member = !can_cancel_clan_invite && confirmed_clan_member && rank >= _clan_rank_may_change_members &&
			!self && list->mode == _selected_player_clan_member;
		bool can_change_member_privileges = confirmed_clan_member && rank >= _clan_rank_may_change_members && !self &&
			list->mode == _selected_player_clan_member;
		bool can_mute = !is_muted && !self;
		bool can_unmute = !can_mute && is_muted && !self;
		bool can_boot_player = is_leader && in_party && !on_this_machine && session_party_can_boot_player();
		// the list, in the order in which the menu shows it
		if (has_message)
			list_item_add(list, _player_action_show_message);
		if (can_answer_friend_request)
		{
			list_item_add(list, _player_action_accept_friend_request);
			list_item_add(list, _player_action_decline_friend_request);
		}
		if (can_send_message)
			list_item_add(list, _player_action_send_message);
		if (can_join_game)
			list_item_add(list, _player_action_join_game);
		if (can_join_other_title)
			list_item_add(list, _player_action_join_game_of_other_title);
		if (can_promote_leader)
			list_item_add(list, _player_action_make_leader);
		if (can_invite_to_squad)
			list_item_add(list, _player_action_invite_to_squad);
		if (can_cancel_game_invite)
			list_item_add(list, _player_action_cancel_game_invite);
		if (can_add_friend)
			list_item_add(list, _player_action_send_friend_request);
		if (can_cancel_friend_request)
			list_item_add(list, _player_action_cancel_friend_request);
		if (can_invite_to_clan)
			list_item_add(list, _player_action_invite_to_clan);
		if (can_change_member_privileges)
			list_item_add(list, _player_action_change_clan_rank);
		if (can_mute)
			list_item_add(list, _player_action_mute);
		if (can_unmute)
			list_item_add(list, _player_action_unmute);
		if (can_boot_player)
			list_item_add(list, _player_action_boot);
		if (can_remove_friend)
			list_item_add(list, _player_action_remove_friend);
		if (can_remove_member)
			list_item_add(list, _player_action_remove_from_clan);
		if (can_cancel_clan_invite)
			list_item_add(list, _player_action_cancel_clan_invite);
		if (can_send_feedback)
			list_item_add(list, _player_action_send_feedback);
		list_assign_initial_records((c_widget *)list);
	}
	list->has_built_actions = true;
}

// Tries once to build the player's actions when the friends list has its first results or its task finishes without
// an error. A failed task does not count.
// An open or queued screen on a lower-numbered channel in the same window delays the attempt.
// @retail 0x2b557a
void c_y_menu_player_selected_list::update_tree()
{
	((c_widget *)this)->c_widget::update_tree();
	if (!has_built_actions && !screen_lower_channel_window_in_use(get_screen()) && friends_list_is_ready())
		y_menu_player_update_actions(this);
}

// @retail 0x2b1a82 deleting c_profile_select_screen

// @retail 0x2b19dc
c_ui_screen *__stdcall profile_select_screen_load(s_screen_parameters *parameters)
{
	c_profile_select_screen *screen = new c_profile_select_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

struct s_bitmap_view;

/* Where a shader tag keeps its list of resources to request ahead of time. The field is
   s_shader_resource_view::expected_resources, but that record is private to hs_game_evaluators.cpp,
   whose hs_evaluate_shader_resources requests the same list. The widget reaches it by its offset. */
enum { k_shader_predicted_resources_offset = 0x2c };

// Requests the emblem's bitmap and the resources its shader expects to need before drawing.
// @retail 0x2b1179
void c_emblem_widget::update_tree()
{
	c_ui_widget::update_tree();
	s_bitmap_element *bitmap = bitmap_tag_get_bitmap(definition->tag_index, definition->bitmap_index);
	if (bitmap)
		bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
	long tag = definition->shader_tag_index;
	if (tag != NONE)
		predicted_resources_request(
			(s_predicted_resource_block const *)(g_tag_instances[tag & k_tag_index_mask].bytes + k_shader_predicted_resources_offset),
			_predicted_resources_all);
}

enum { k_loading_indicator_image = 1 };

// Loads the campaign map and starts play when the copy is ready, the bar is nearly full
// and the music and silence interval are over. It tests the bar before advancing it.
// An open or queued dialog on a dialog or submenu channel, or a load failure, makes it
// ask once to go back. A failed load also shows an error on that first request.
// @retail 0x2c542b
void c_campaign_loading_screen::update_tree()
{
	c_ui_widget::update_tree();
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		if (window_manager_channel_has_dialog(_window_channel_priority_dialog) ||
			window_manager_channel_has_dialog(_window_channel_dialog) ||
			window_manager_channel_has_dialog(_window_channel_submenu))
		{
			if (!has_requested_return)
			{
				window_manager_go_back(get_window_channel(), get_window_slot());
				has_requested_return = true;
			}
		}
		else if (loading_mode == _campaign_loading_chosen_map)
		{
			// With a typed entry pointer the compiler drops the null check on map_path.
			byte *entry = (byte *)window_manager_get_campaign_map();
			char *map_path = 0;
			long copy_state = _map_copy_failed;
			if (entry)
			{
				map_path = (char *)(entry + offsetof(s_campaign_path_entry, map_path));
				if (map_path)
					copy_state = map_copy_state_get(map_path);
			}
			switch (copy_state)
			{
			case _map_copy_ready:
				if (window_manager_main_menu_music_silence_done() &&
					fabs(g_campaign_loading_bar_fraction - 1.0f) < k_campaign_loading_bar_tolerance)
				{
					campaign_start_selected_map();
					start_animation(_widget_animation_close);
				}
				break;
			case _map_copy_failed:
				if (!has_requested_return)
				{
					window_manager_go_back(get_window_channel(), get_window_slot());
					dialog_ok_show(_window_channel_dialog, _dialog_campaign_load_failed, k_window_channel_shared_window,
						player_slots_signed_in_mask(), campaign_load_failed_acknowledged, 0);
					has_requested_return = true;
				}
				break;
			default:
				map_copy_request_by_mode(map_path, _map_request_soon);
				break;
			}
			if (map_path)
				campaign_loading_update_progress(map_path);
			// Slide the loading indicator across the screen at a fixed width.
			short width = bounds.right - bounds.left;
			c_ui_widget *indicator = find_child(_ui_widget_image, k_loading_indicator_image, false);
			if (indicator)
			{
				s_widget_bounds indicator_bounds;
				indicator->get_bounds(&indicator_bounds);
				short indicator_span = indicator_bounds.right - indicator_bounds.left;
				indicator_bounds.left = (short)(width * g_campaign_loading_bar_fraction) - width / 2;
				indicator_bounds.right = indicator_bounds.left + indicator_span;
				indicator->bounds = indicator_bounds;
			}
		}
	}
}

// Draws the emblem with the widget's bitmap and the player's colors.
// The HUD state passes the index of the player's level range to the shader. The animation supplies the opacity.
// A missing required range index prevents drawing.
// @retail 0x2b11c9
void c_emblem_widget::render(long screen_rect_address)
{
	if (definition && (!(definition->flags & k_emblem_needs_range_index_flag) || range_index != NONE))
	{
		real opacity = animation.opacity;
		s_float_rect coordinates;
		coordinates.x0 = coordinates.y0 = 0.0f;
		coordinates.x1 = coordinates.y1 = 1.0f;
		s_float_rect rectangle;
		widget_project_bounds(this, &rectangle, (short_rectangle2d const *)screen_rect_address);
		shader_state_invalidate();
		s_new_hud_globals *state = g_new_hud_state;
		state->player_index = NONE;
		new_hud_set_player_colors((s_player_appearance const *)appearance);
		s_widget_quad quad;
		quad.corners[_quad_top_left].x = rectangle.x0;
		quad.corners[_quad_top_left].y = rectangle.y0;
		quad.corners[_quad_top_right].x = rectangle.x1;
		quad.corners[_quad_top_right].y = rectangle.y0;
		quad.corners[_quad_bottom_right].x = rectangle.x1;
		quad.corners[_quad_bottom_right].y = rectangle.y1;
		quad.corners[_quad_bottom_left].x = rectangle.x0;
		quad.corners[_quad_bottom_left].y = rectangle.y1;
		state->level_range_index = range_index;
		g_interface_draw_inputs.marker_opacity = opacity;
		interface_render_textured_widget(&quad, &coordinates, definition->tag_index,
			definition->bitmap_index, definition->shader_tag_index);
	}
}

#define k_slowest_animated_image 0.001f
#define k_image_milliseconds_per_second 1000.0f
#define k_image_seconds_per_millisecond 0.001f

// Updates image size, scrolling and animation. Bars use a fill fraction clamped to [0, 1].
// A screen bitmap overrides the animated frame. Frames stop below 0.001 frames per second
// or above 1000, where the duration rounds down to zero milliseconds.
// @retail 0x2b0328
void c_ui_image::update_tree()
{
	dword now = g_window_manager_time_ms;
	c_ui_widget::update_tree();
	if (definition)
	{
		// how long a frame shows, and the time since the last update
		s_bitmap_block *block = definition;
		real rate = block->frames_per_second;
		real period;
		if (rate >= k_slowest_animated_image)
			period = k_image_milliseconds_per_second / block->frames_per_second;
		else
			period = 0.0f;
		dword frame_duration = (long)period;
		dword elapsed = now - start_time;
		real seconds = (dword)previous_frame_time > 0 ?
			(real)(dword)(now - previous_frame_time) * k_image_seconds_per_millisecond : 0.0f;
		// the size: that of the filled part of a bar, or that of the frame to show
		if ((byte)bitmap_widget_is_progress_bar(this))
		{
			real progress = fill_fraction < 0.0f ? 0.0f : fill_fraction > 1.0f ? 1.0f : fill_fraction;
			real width = (real)(block->progress_right - block->x) * progress;
			bounds.right = bounds.left + (short)real_to_long(width);
		}
		else if (block->tag_index != NONE)
		{
			if (frame_duration > 0)
			{
				s_bitmap_tag *tag = g_tag_instances[block->tag_index & k_tag_index_mask].bitmap;
				frame_index = (elapsed / frame_duration) % tag->bitmap_count;
			}
			s_bitmap_element *shown = bitmap_widget_get_bitmap(this);
			bounds.right = bounds.left + shown->width;
			bounds.bottom = bounds.top - shown->height;
			bitmap_request_texture((s_bitmap_view *)shown, 0.0f);
		}
		// Scroll speeds are in image widths and heights per second. Each offset wraps between 0 and 1.
		scroll_offset_x += definition->scroll_speed_x * seconds;
		scroll_offset_y += definition->scroll_speed_y * seconds;
		while (scroll_offset_x > 1.0f)
			scroll_offset_x -= 1.0f;
		while (scroll_offset_y > 1.0f)
			scroll_offset_y -= 1.0f;
		while (scroll_offset_x < 0.0f)
			scroll_offset_x += 1.0f;
		while (scroll_offset_y < 0.0f)
			scroll_offset_y += 1.0f;
	}
	previous_frame_time = now;
}

#define k_half_degree_in_radians 0.008726646f
#define k_least_preview_angle 1.0f
#define k_greatest_preview_angle 359.0f

enum
{
	k_preview_object_limit = 32,
	k_preview_light_limit = 8
};

// This is &g_visibility_camera_query viewed as s_visibility_object_lists. The preview uses
// the four named lists at the start of the query.
static s_visibility_object_lists *const model_visibility_lists =
	(s_visibility_object_lists *)((byte *)g_visibility_camera_query.lists - offsetof(s_visibility_query, lists));

// Draws the model preview, and only in the shared window. The widget looks up the objects and lights by name
// and leaves the objects set to never fade.
// @retail 0x2b0baa
void c_ui_model_view::render(long screen_rect_address)
{
	// The window manager declares this window slot as the bytes of a long.
	if (*(long *)g_window_manager.render_window_index != k_window_channel_shared_window)
		return;
	// the objects and the lights of the scene that the definition names
	long object_indices[k_preview_object_limit];
	long light_indices[k_preview_light_limit];
	long object_count = 0;
	long light_count = 0;
	for (long i = 0; i < definition->object_count; ++i)
	{
		char const *name = definition->objects[i];
		if (*name)
		{
			short index = scenario_find_object_name(name, (s_scenario_name_table *)g_scenario);
			if (index != NONE)
			{
				long object_index = object_from_scenario_name(index);
				if (object_index != NONE)
				{
					object_indices[object_count++] = object_index;
					object_set_never_fades(object_index, true);
				}
			}
		}
	}
	for (long j = 0; j < definition->light_count; ++j)
	{
		char const *name = definition->lights[j];
		if (*name)
		{
			short index = scenario_find_object_name(name, (s_scenario_name_table *)g_scenario);
			if (index != NONE)
			{
				long light_index = light_find_by_scenario_name(index);
				if (light_index != NONE)
					light_indices[light_count++] = light_index;
			}
		}
	}
	if (object_count > 0)
	{
		// the part of the screen that the preview takes
		s_widget_bounds const *screen_rectangle = (s_widget_bounds const *)screen_rect_address;
		short_rectangle2d const *screen = (short_rectangle2d const *)screen_rect_address;
		long width = screen_rectangle->right - screen_rectangle->left;
		long height = screen_rectangle->bottom - screen_rectangle->top;
		long left = (width >> 1) + definition->bounds.left;
		long top = (height >> 1) - definition->bounds.top;
		long right = (width >> 1) + definition->bounds.right;
		long bottom = (height >> 1) - definition->bounds.bottom;
		// The camera takes half of the field of view.
		real degrees = k_least_preview_angle > definition->field_of_view ? k_least_preview_angle :
			(definition->field_of_view > k_greatest_preview_angle ? k_greatest_preview_angle :
				definition->field_of_view);
		real angle = degrees * k_half_degree_in_radians;
		bool show_label = g_window_manager.debug_display_flags[_debug_display_widget_numbers] &&
			has_screen() && get_screen_channel() != _window_channel_background;
		short y, x;
		ui_get_split_screen_offset(screen, &x, &y);
		// the camera, which moves with the widget's animation
		point3f animation_translation = this->animation.offset;
		point3f position;
		position.x = definition->camera_position.x - definition->camera_shift[0] * animation_translation.x;
		position.y = definition->camera_position.y - definition->camera_shift[1] * animation_translation.z;
		position.z = definition->camera_position.z - definition->camera_shift[2] * animation_translation.y;
		vector3f camera_forward = { 0.0f, 1.0f, 0.0f };
		vector3f camera_up = { 0.0f, 0.0f, 1.0f };
		vector3f_normalize_get_length(&camera_forward);
		vector3f_normalize_get_length(&camera_up);
		g_visible_geometry.list.query = (s_visibility_query *)model_visibility_lists;
		// Draw preview objects and attachments without level geometry. Keep existing lights if none turn up.
		visibility_object_lists_add(light_indices, light_count, model_visibility_lists, object_indices, object_count,
			false);
		visible_geometry_collect(true);
		visible_entries_mark_parts();
		render_scene_in_rectangle((short)(left + x), (short)(top + y), (short)(right + x),
			(short)(bottom + y), &camera_forward, angle, &camera_up, &position);
		if (show_label)
		{
			// the debug display: the widget's number and an outline
			c_user_interface_text_buffer_32 text;
			real depth = get_depth();
			real alpha = animation.opacity;
			word label[k_widget_number_text_capacity];
			unicode_string_snprintf(label, (long)NUMBEROF(label), (word const *)L"%d", definition_index);
			c_ui_text_base *label_text = &text;
			label_text->setup(label, 0, g_color_rgb_red, 0, NONE, _text_justification_left, NONE);
			s_widget_bounds outline;
			outline.left = bounds.left;
			outline.right = bounds.right;
			outline.top = bounds.top;
			outline.bottom = bounds.bottom;
			widget_text_draw(label_text, (short_rectangle2d const *)&outline, (short_rectangle2d const *)&outline,
				depth, alpha, screen);
			outline.left += x;
			outline.right += x;
			outline.top += y;
			outline.bottom += y;
			ui_draw_rectangle_outline((short_rectangle2d const *)&outline, depth, screen, g_color_argb_red);
		}
	}
}

// Previews the unsaved name, emblem and model. The full appearance starts at settings.colors.
// @retail 0x2c8d7c
void c_multiplayer_settings_screen::update_tree()
{
	c_ui_widget::update_tree();
	s_widget_item item;
	memcpy(item.appearance, g_window_manager.profile_edit.settings.colors, sizeof(item.appearance));
	item.display_text = (long)g_window_manager.profile_edit.settings.name;
	item.flags = k_widget_item_has_text_flag | k_widget_item_has_appearance_flag;
	widget_populate_item_groups(&item, this, 1);
	// one model widget for each of the two models
	c_ui_model_view *model = (c_ui_model_view *)find_child(_ui_widget_model, 0, false);
	// The original keeps the pointer on the stack; reading it through its address does that here.
	c_ui_model_view **model_reference = &model;
	model_widget_show_player(*model_reference, (dword const *)g_window_manager.profile_edit.settings.colors, _profile_model_first);
	model = (c_ui_model_view *)find_child(_ui_widget_model, 1, false);
	model_widget_show_player(*model_reference, (dword const *)g_window_manager.profile_edit.settings.colors, _profile_model_second);
}

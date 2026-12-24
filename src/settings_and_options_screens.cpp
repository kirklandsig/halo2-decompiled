// @flags /O1 /Oi /arch:SSE /Gr
/* These menus let players edit profiles and game variants, start campaigns and manage online squads.
   The lists handle the player's choices. Their screens use shared widgets to preview maps,
   player models and settings as the focus moves. */

#include <string.h>
#include "material_records_storage.h"
#include "visibility_storage.h"
#include "base_definitions.h"
#include "x87_round.h"
#include <xtl.h>
#include "globals.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"
#include "player_slot_online_status.h"
#include "online_y_menu_selected_player.h"
#include "network_qos.h"
#include "loop_allocator.h"
#include "player_slot_sign_in.h"

long ui_definition_get_screen_tag(long screen_id);
void ui_play_sound(long sound);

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
c_ui_screen *__stdcall voice_through_tv_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_member_privileges_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall controller_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall multiplayer_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall subtitle_setting_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_empty(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_clan(s_screen_parameters *parameters);
c_ui_screen *__stdcall multiple_choice_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters);
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall custom_game_maps_screen_load_coop(s_screen_parameters *parameters);
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters);
c_ui_screen *__stdcall difficulty_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters);

/* The flags tell widget_group_apply_item which parts of an entry to show. For text it tries
   a string ID, then inline text, then a pointer. The accessors return null for a missing
   text pointer and -1 for a missing string ID or team index. */

// @retail 0x2b014f
long widget_item_record_text_pointer(s_widget_item *item)
{
	return item->has_value4 ? item->display_text : 0;
}

// @retail 0x2b015b
long widget_item_get_text_id(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value58) ? item->text_string_id : NONE;
}

// @retail 0x2b016d
long widget_item_get_team(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value5c) ? item->team_index : NONE;
}

// The default colors make the first two tints white even when the player has a team.
// @retail 0x2b0180
bool widget_item_uses_default_colors(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value5f) ? item->uses_default_colors : false;
}

// The new profile entry uses this flag to show an extra bitmap and label.
// @retail 0x2b0191
bool widget_item_shows_placeholder(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value5e) ? item->shows_placeholder : false;
}

// Bit 6 makes the range icon visible. A range of -1 hides it.
// @retail 0x2b01b5
void widget_item_set_range(s_widget_item *item, short value)
{
	item->range_index = value;
	if (value != NONE)
		item->flags |= 0x40;
	else
		item->flags &= ~0x40;
}

// @retail 0x2b01c7
long widget_item_get_range(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value60) ? item->range_index : NONE;
}

// Color icon frames start at 1. If the item specifies no frame, the group treats 0 as the first image.
// @retail 0x2b01da
long widget_item_get_color_icon_frame(s_widget_item *item)
{
	return TEST_FIELD_BIT(item->has_value64) ? item->color_icon_frame : 0;
}

/* Each image in a bitmap tag has a 0x74-byte record. */
struct s_bitmap_element
{
	byte unknown00[4];
	short width;
	short height;
	byte unknown08[0x74 - 8];
};

/* Bitmap and emblem widgets both keep their definition at offset 0x70. */
struct s_picture_widget_view
{
	byte unknown00[0x20];
	s_widget_bounds widget_bounds;
	byte unknown28[0x6e - 0x28];
	bool enabled;
	byte unknown6f;
	s_widget_item *definition;
	byte bounds[0x10];
	short team_index;
	short bitmap_index;
	short frame_index;
	byte unknown8a[2];
	s_bitmap_element *bitmap;
};

struct s_bitmap_tag_images_view
{
	byte unknown00[0x44];
	long count;
	s_bitmap_element *bitmaps;
};

// An invalid frame leaves the current image in place.
// @retail 0x2b0a14
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index)
{
	long tag_index = *(long *)((byte *)widget->definition + 0x1c);

	if (tag_index != NONE && index >= 0)
	{
		s_bitmap_tag_images_view *tag = (s_bitmap_tag_images_view *)g_tag_instances[tag_index & 0xffff].bytes;

		if (index < tag->count)
			widget->frame_index = index;
	}
}

// The parent skips this image when measuring its children if bit 0 is set.
// @retail 0x2b0a48
bool bitmap_widget_is_outside_bounds(s_picture_widget_view *widget)
{
	s_widget_item *definition = widget->definition;

	return definition ? TEST_FIELD_BIT(definition->has_value4) : false;
}

// Bit 1 selects frames by list position. Frame 0 marks the focused item, 1 an item before it
// and 2 an item after it.
// @retail 0x2b0a57
bool bitmap_widget_has_focus_frames(s_picture_widget_view *widget)
{
	s_widget_item *definition = widget->definition;

	return definition ? TEST_FIELD_BIT(definition->has_appearance) : false;
}

// @retail 0x2b0a68
long bitmap_widget_is_progress_bar(s_picture_widget_view *widget)
{
	s_widget_item *definition = widget->definition;

	return definition && (definition->flags & 4);
}

void __stdcall bitmap_widget_draw_bitmap(c_ui_image *widget, long frame);
void __stdcall bitmap_widget_draw_progress_bar(c_ui_image *widget, long frame);

#include "window_channels.h"
struct s_short_rectangle_edges;
void window_fill_rectangle(s_short_rectangle_edges const *window, dword color);
void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);
void ui_draw_rectangle_outline(short_rectangle2d const *rectangle, real depth,
    short_rectangle2d const *screen, color4f const *color);
s_float_rect *widget_project_bounds(c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *frame);
void widget_text_draw(c_ui_text_base *text, short_rectangle2d const *bounds,
    short_rectangle2d const *clip, real depth, real alpha, short_rectangle2d const *screen);

/* When labels are on, each image outside channel 6 gets its definition index and an orange outline.
   window_manager_initialize clears the label flag in debug_display_flags[2]. */
color3f const *g_color_rgb_orange = (color3f const *)&g_color_opaque_orange.red;
color4f const *g_color_argb_orange = &g_color_opaque_orange;

// The image update sets the bar's width. The bar uses the interface color or opaque white by default.
// @retail 0x2b07e2
void __stdcall bitmap_widget_draw_progress_bar(c_ui_image *widget, long frame)
{
    s_ui_globals_definition *globals = ui_definition_get();
    dword alpha = (long)(globals ? *(real *)((byte *)globals + 0x50) * 255.0f : 255.0f);
    dword red = (long)(globals ? *(real *)((byte *)globals + 0x54) * 255.0f : 255.0f);
    dword green = (long)(globals ? *(real *)((byte *)globals + 0x58) * 255.0f : 255.0f);
    dword blue = (long)(globals ? *(real *)((byte *)globals + 0x5c) * 255.0f : 255.0f);
    dword color = (((alpha << 8) | red) << 8 | green) << 8 | blue;
    short y, x;
    ui_get_split_screen_offset((short_rectangle2d const *)frame, &x, &y);
    bool show_label = (*(bool *)&g_window_manager.debug_display_flags[2]) && widget->has_screen() && widget->v11() != 6;
    s_float_rect rectangle;
    widget_project_bounds(widget, &rectangle, (short_rectangle2d const *)frame);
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
    window_fill_rectangle((s_short_rectangle_edges const *)&bounds, color);
    if (show_label)
    {
        c_user_interface_text_buffer_32 text;
        real depth = widget->get_depth();
        word label[16];
        unicode_string_snprintf(label, 16, (word const *)L"%d", widget->definition_index);
        text.setup(label, 0, g_color_rgb_orange, 0, NONE, 0, NONE);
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
                depth, widget->animation.scale, (short_rectangle2d const *)frame);
            ui_draw_rectangle_outline((short_rectangle2d const *)&outline, depth, (short_rectangle2d const *)frame, g_color_argb_orange);
        }
    }
}

// Bit 2 selects a solid progress bar. The frame argument points to the screen rectangle.
// @retail 0x2b0540
void c_ui_image::v4(long frame)
{
	if (definition)
	{
		if ((byte)bitmap_widget_is_progress_bar((s_picture_widget_view *)this))
			bitmap_widget_draw_progress_bar(this, frame);
		else
			bitmap_widget_draw_bitmap(this, frame);
	}
}

void ui_draw_scrolling_bitmap(s_sprite_element *element, s_float_rect const *from, point2f const *split, dword color, short mode);
s_bitmap_element *bitmap_widget_get_bitmap(s_picture_widget_view *widget);

// A nonzero scroll speed on either axis splits the image at the current scroll offset.
// @retail 0x2b0565
void __stdcall bitmap_widget_draw_bitmap(c_ui_image *widget, long frame)
{
    real alpha = widget->animation.scale;
    short x, y;
    ui_get_split_screen_offset((short_rectangle2d const *)frame, &x, &y);
    bool show_label = (*(bool *)&g_window_manager.debug_display_flags[2]) && widget->has_screen() && widget->v11() != 6;
    if (*(long *)((byte *)widget->definition + 0x1c) != NONE)
    {
        long mode = 0;
        dword color = real_to_long(alpha * 255.0f);
        color = (color << 8) | real_to_long(widget->color.red * 255.0f);
        color = (color << 8) | real_to_long(widget->color.green * 255.0f);
        color = (color << 8) | real_to_long(widget->color.blue * 255.0f);
        s_bitmap_element *bitmap = bitmap_widget_get_bitmap((s_picture_widget_view *)widget);
        s_float_rect source;
        source.x0 = source.y0 = 0.0f;
        source.x1 = (real)bitmap->width;
        source.y1 = (real)bitmap->height;
        s_float_rect rectangle;
        widget_project_bounds(widget, &rectangle, (short_rectangle2d const *)frame);
        real offset_y = (real)-y;
        real offset_x = (real)x;
        rectangle.x0 += offset_x;
        rectangle.y0 += offset_y;
        rectangle.x1 += offset_x;
        rectangle.y1 += offset_y;
        /* Written this way to match the original's code. */
        switch (*(short *)((byte *)widget->definition + 8))
        {
        case 1:
            mode = 1;
            break;
        }
        if (*(real *)((byte *)widget->definition + 0x10) == 0.0f &&
            *(real *)((byte *)widget->definition + 0x14) == 0.0f)
        {
            ui_draw_sprite((s_sprite_element *)bitmap, &source, &rectangle, color, 1, mode);
        }
        else
        {
            ui_draw_scrolling_bitmap((s_sprite_element *)bitmap, &rectangle, (point2f const *)((byte *)widget + 0x7c), color, (short)mode);
        }
    }
    if (show_label)
    {
        c_user_interface_text_buffer_32 text;
        real depth = widget->get_depth();
        word label[16];
        unicode_string_snprintf(label, 16, (word const *)L"%d", widget->definition_index);
        c_ui_text_base *label_text = &text;
        label_text->setup(label, 0, g_color_rgb_orange, 0, NONE, 0, NONE);
        s_widget_bounds outline;
        outline.left = widget->bounds.left;
        outline.right = widget->bounds.right;
        outline.top = widget->bounds.top;
        outline.bottom = widget->bounds.bottom;
        widget_text_draw(label_text, (short_rectangle2d const *)&outline, (short_rectangle2d const *)&outline,
            depth, alpha, (short_rectangle2d const *)frame);
        outline.left += x;
        outline.right += x;
        outline.top += y;
        outline.bottom += y;
        ui_draw_rectangle_outline((short_rectangle2d const *)&outline, depth, (short_rectangle2d const *)frame, g_color_argb_orange);
    }
}

/* A bitmap supplied by the screen takes priority over the current frame of the widget's own tag.
   An invalid frame index selects the first image in that tag. */
// @retail 0x2b0b19
s_bitmap_element *bitmap_widget_get_bitmap(s_picture_widget_view *widget)
{
    s_bitmap_element *result = 0;
    if (widget->bitmap)
        result = widget->bitmap;
    else
    {
        s_bitmap_tag_images_view *tag = (s_bitmap_tag_images_view *)g_tag_instances[*(long *)((byte *)widget->definition + 0x1c) & 0xffff].bytes;
        short index = widget->frame_index;
        if (index >= 0 && index < tag->count)
            result = &tag->bitmaps[index];
        else
            result = tag->bitmaps;
    }
    return result;
}

/* Passing null restores the image from the definition. The widget takes the size of the image it shows. */
// @retail 0x2b0a7b
void bitmap_widget_set_bitmap(s_picture_widget_view *widget, s_bitmap_element *bitmap)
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
	widget->widget_bounds = bounds;
}

s_screen_definition *screen_get_definition(c_ui_screen *screen);
s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index);

/* The first index picks a bitmap tag from the screen. The second picks an image in that tag. */
// @retail 0x2b0ad3
void bitmap_widget_set_screen_bitmap(long index, s_picture_widget_view *widget, long bitmap_index)
{
	c_ui_screen *screen = ((c_ui_widget *)widget)->get_screen();

	if (screen)
	{
		s_screen_definition *definition = screen_get_definition(screen);

		if (definition && index >= 0 && index < definition->bitmap_count)
		{
			s_tag_reference *reference = &definition->bitmaps[index];

			if (reference)
			{
				bitmap_widget_set_bitmap(widget, bitmap_tag_get_bitmap(reference->tag_index, (short)bitmap_index));
			}
		}
	}
}

// Bit 0 excludes the emblem when its parent measures its children.
// @retail 0x2b12ba
bool emblem_widget_is_outside_bounds(s_picture_widget_view *widget)
{
	s_widget_item *definition = widget->definition;

	return definition ? (definition->flags & 1) : false;
}

// The bounds argument holds the player's appearance. The team is b and the bitmap index is a.
// Bit 1 of the definition hides the emblem when the index is missing.
// @retail 0x2b12ca
void emblem_widget_set_appearance(s_picture_widget_view *widget, short b, short a, void const *bounds)
{
	bool disabled;

	memcpy(widget->bounds, bounds, sizeof(widget->bounds));
	widget->team_index = b;
	widget->bitmap_index = a;
	if (a == NONE && widget->definition && (widget->definition->flags & 2))
		disabled = true;
	else
		disabled = false;
	widget->enabled = !disabled;
}

// @retail 0x2b2327
bool list_item_iterator_next(s_list_item_iterator *iterator)
{
	iterator->item = record_pool_iterator_step(&iterator->iterator);
	return iterator->item != 0;
}

/* The online Y menu stores a pointer to its active list at offset 0x684.
   Each list compares that pointer with its own address before filling in its rows. */
struct s_y_menu_friends_screen_view
{
	byte unknown00[0x684];
	void *current;
	byte item[4];
};

// @retail 0x2b2d81
long y_menu_friends_list_is_current(s_y_menu_friends_screen_view *screen)
{
	void *item = screen->item;

	return item && item == screen->current;
}

struct s_y_menu_recent_players_screen_view
{
	byte unknown00[0x684];
	void *current;
	byte unknown688[0x29a8 - 0x688];
	byte item[4];
};

inline __declspec(noinline) long y_menu_recent_players_list_is_current(s_y_menu_recent_players_screen_view *screen);

// @retail 0x2b3923
inline long y_menu_recent_players_list_is_current(s_y_menu_recent_players_screen_view *screen)
{
	void *item = screen->item;

	return item && item == screen->current;
}

struct s_y_menu_players_screen_view
{
	byte unknown00[0x684];
	void *current;
	byte unknown688[0x1818 - 0x688];
	byte item[4];
};

// The Y menu uses this list for clan members.
// @retail 0x2b3efc
long y_menu_players_list_is_current(s_y_menu_players_screen_view *screen)
{
	void *item = screen->item;

	return item && item == screen->current;
}

c_ui_screen *__stdcall playlist_listing_screen_load_matchmaking(s_screen_parameters *parameters);
c_ui_screen *__stdcall playlist_listing_screen_load_saved(s_screen_parameters *parameters);
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters);

struct s_message_display_screen_view
{
	byte unknown00[0xdb8];
	long value;
};

// The controller mask limits input to the player who opened the privileges screen.
// @retail 0x2b6068
void clan_member_privileges_screen_open(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)clan_member_privileges_screen_load);
	parameters.load(&parameters);
}

// The value tells the message screen which list the sender came from in the Y menu.
// @retail 0x2b61ce
c_ui_screen *xbox_live_message_display_screen_open(long user_flags, long value)
{
	s_screen_parameters parameters;
	s_message_display_screen_view *screen;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, 3, 4, (long)message_display_screen_load);
	screen = (s_message_display_screen_view *)parameters.load(&parameters);
	if (screen)
		screen->value = value;
	return (c_ui_screen *)screen;
}

// @retail 0x2bb8ac
void squad_settings_open_maps(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)custom_game_maps_screen_load);
	parameters.load(&parameters);
}

// @retail 0x2bb8df
void squad_settings_open_game_types(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)variant_game_engine_type_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb912
void squad_settings_open_levels(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)level_select_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb945
void squad_settings_open_difficulty(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)difficulty_screen_load_squad);
	parameters.load(&parameters);
}

// @retail 0x2bb9ce
void squad_settings_open_privacy(s_controller_reference **controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)squad_privacy_screen_load);
	parameters.load(&parameters);
}

// The alternate list shows matchmaking playlists. The regular list shows saved playlists.
// @retail 0x2bbf06
void playlist_listing_screen_open(long controller_index, bool alternate)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)(alternate ? playlist_listing_screen_load_matchmaking : playlist_listing_screen_load_saved));
	parameters.load(&parameters);
}

/* Images, models and emblems read the delay before their opening animation in milliseconds. */
// @retail 0x2b116a
long c_ui_image::v6()
{
	if (definition)
		return definition->intro_delay;
	return 0;
}

struct s_player_profile
{
	dword data[0x78];
};

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters);

/* Screen constructors take the window channel in a and the window index in b.
   Window 4 is shared. Windows 0 through 3 belong to individual controllers. */
__forceinline c_level_select_screen::c_level_select_screen(long a, long b, word user_flags) :
 c_screen_with_menu(0xb, a, b, user_flags, &list),
 list(user_flags, false)
{
}

// @retail 0x2b130a
c_ui_screen *__stdcall level_select_screen_load_campaign(s_screen_parameters *parameters)
{
	c_level_select_screen *screen = new c_level_select_screen(parameters->a, parameters->b, parameters->user_flags);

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
	c_level_select_screen *screen = new c_level_select_screen(parameters->a, parameters->b, parameters->user_flags, true);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// In a solo campaign, picking a level opens the difficulty menu. The squad list closes
// after picking a level and can proceed without reserving a save file.
// @retail 0x2b13b3
c_level_select_screen::c_level_select_screen(long a, long b, word user_flags, bool alternate) :
	c_screen_with_menu(0xb, a, b, user_flags, &list),
	list(user_flags, alternate)
{
}

// @retail 0x2b13fe deleting c_level_select_screen
// @retail 0x2b1452 destructor c_level_select_screen
// @retail 0x2b141c destructor c_campaign_level_handles_list

// @retail 0x2b13ea
screen_load_proc c_level_select_screen::get_load_proc()
{
	return list.alternate ? level_select_screen_load_squad : level_select_screen_load_campaign;
}

// @retail 0x2b14a3
c_campaign_options_screen::c_campaign_options_screen(long a, long b, word user_flags) :
	c_ui_screen(0xd1, a, b, user_flags),
	loading_mode(0),
	has_requested_return(false)
{
}

// @retail 0x2b1467
c_ui_screen *__stdcall campaign_loading_screen_load(s_screen_parameters *parameters)
{
	c_campaign_options_screen *screen = new c_campaign_options_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b14d6
screen_load_proc c_campaign_options_screen::get_load_proc()
{
	return campaign_loading_screen_load;
}

long player_slot_get_single_profile(void);
long player_slot_get_single_profile_index(void);
bool player_slot_has_saved_campaign(long index);
void player_slot_get_furthest_level(long index, long *best_key, long *best_index);
void window_manager_set_campaign_difficulty(long value);
bool profile_edit_prompt_new_name(long controller, long type);
c_ui_screen *__stdcall signin_screen_load_campaign(s_screen_parameters *parameters);
bool game_state_profile_begin_header_read(long index, s_saved_game_header *header, s_saved_game_read *read);
void __stdcall progress_screen_show(long a, long user_flags, long string_handle, bool (__stdcall *progress)(c_campaign_options_list *list, long unused, real *fraction, long *error), long b, c_campaign_options_list *list);
void async_wait_until_done(bool volatile *done, bool idle);
long __stdcall campaign_options_read_progress(c_campaign_options_list *list, long unused, real *fraction, long *error);



// A saved campaign adds the option to resume. With no recorded level, the menu uses different
// labels for solo play and campaign sign-in.
// @retail 0x2b14dc
c_campaign_options_list::c_campaign_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_campaign_options_list::handle_item),
	reading(false)
{
	long key;
	long index;
	bool has_saved_game;

	data = user_interface_data_new("campaign options list", 3, 4);
	record_pool_activate(data);
	index = player_slot_get_single_profile();
	has_saved_game = index != NONE && player_slot_has_saved_campaign(index);
	// This call replaces the slot index with the furthest level recorded in the profile.
	player_slot_get_furthest_level(index, &index, &key);
	if (has_saved_game)
	{
		list_item_add(this, 0);
		list_item_add(this, 1);
		list_item_add(this, 2);
	}
	else if (index != NONE)
	{
		list_item_add(this, 1);
		list_item_add(this, 2);
	}
	else
	{
		list_item_add(this, 3);
		list_item_add(this, 4);
	}
	delegate_register(&item_handlers, &handler);
	read.done = false;
}

// Resume starts a background read of the saved header. The other choices open level selection
// or campaign sign-in. Before level selection, players using a built-in profile (bit 21)
// must name a new profile.
// @retail 0x2b166d
void c_campaign_options_list::handle_item(s_controller_reference **controller, long *item)
{
	short *datum = (short *)record_pool_lookup(data, *item);

	if (datum)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		switch (datum[1])
		{
		case 0:
			if (!reading)
			{
				long profile = player_slot_get_single_profile_index();
				if (profile != NONE)
				{
					reading = game_state_profile_begin_header_read(profile, &header, &read);
					if (reading)
					{
						progress_screen_show(4, 1 << (*controller)->controller_index, 0x1b000719, (bool (__stdcall *)(c_campaign_options_list *, long, real *, long *))campaign_options_read_progress, 0, this);
					}
				}
				if (!reading)
				{
					dialog_ok_show(1, 0x81, 4, (word)(1 << (*controller)->controller_index), 0, 0);
				}
			}
			return;
		case 1:
		case 3:
			if (player_slot_get_single_profile() == NONE)
			{
				goto animate;
			}
			if ((bool)(((dword)player_slot_get_single_profile_index() >> 21) & 1))
			{
				profile_edit_prompt_new_name((*controller)->controller_index, 3);
				return;
			}
			screen_parameters_initialize((s_message *)&parameters, 0, 0, (word)(1 << (*controller)->controller_index), 5, 4, (long)level_select_screen_load_campaign);
			parameters.load(&parameters);
			goto animate;
		case 2:
		case 4:
			screen_parameters_initialize((s_message *)&parameters, 0, 0, (word)(1 << (*controller)->controller_index), 5, 4, (long)signin_screen_load_campaign);
			parameters.load(&parameters);
			goto animate;
		}
	}
animate:
	get_screen()->start_animation(3);
}

// The list owns the saved header, so it waits for the reader to stop before closing.
// @retail 0x2b1845
void c_campaign_options_list::v2()
{
	((c_widget *)this)->c_widget::v10();
	if (reading)
	{
		read.cancel = true;
		async_wait_until_done(&read.done, true);
	}
}

// A successful read opens the loading screen with the saved level and difficulty.
// The same error dialog covers both a failed read and a read that could not start.
// @retail 0x2b178e
void c_campaign_options_list::v3()
{
	((c_widget *)this)->c_widget::v11();
	if (reading && read.done)
	{
		reading = false;
		if (read.success)
		{
			s_screen_parameters parameters;
			c_campaign_options_screen *screen;

			long difficulty = header.difficulty;
			long level = header.level;
			g_window_manager.campaign_id = 1;
			g_window_manager.campaign_map_id = level;
			window_manager_set_campaign_difficulty(difficulty);
			g_window_manager.is_campaign_resume_requested = true;
			parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, 5, 4, (long)campaign_loading_screen_load);
			screen = (c_campaign_options_screen *)parameters.load(&parameters);
			screen->loading_mode = 0;
			get_screen()->start_animation(3);
		}
		else
		{
			dialog_ok_show(1, 0x81, 4, user_flags, 0, 0);
		}
	}
}

/* The dialog polls the read progress as a fraction. The error code is valid only when the read ends. */
// @retail 0x2b186e
long __stdcall campaign_options_read_progress(c_campaign_options_list *list, long unused, real *fraction, long *error)
{
	long done = list->read.done != 0;

	*fraction = list->read.progress;
	if (list->read.done)
	{
		if (list->read.success)
		{
			*error = 0;
		}
		else
		{
			*error = list->read.error;
		}
	}
	return done;
}

// The same game type list serves the variant editor, new variants, squad setup and map selection.
// With all three flags clear, it looks up the last game type saved in the preferences.
// @retail 0x2b1ab3
c_variant_game_engine_type_screen::c_variant_game_engine_type_screen(long a, long b, word user_flags, long screen_id, bool edit_settings, bool create, bool edit_alternate) :
	c_screen_with_menu(screen_id, a, b, user_flags, &list),
	list(user_flags)
{
	this->edit_settings = edit_settings;
	this->create = create;
	this->edit_alternate = edit_alternate;
}

// @retail 0x2b1b01
c_ui_screen *__stdcall variant_game_engine_type_screen_load_edit(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->a, parameters->b, parameters->user_flags, 0x3c, true, false, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1b43
c_ui_screen *__stdcall variant_game_engine_type_screen_load_create(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->a, parameters->b, parameters->user_flags, 0x3c, false, true, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1b85
c_ui_screen *__stdcall variant_game_engine_type_screen_load_squad(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->a, parameters->b, parameters->user_flags, 0xcf, false, false, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// In this mode the player picks a map after choosing a variant.
// @retail 0x2b1bc9
c_ui_screen *__stdcall variant_game_engine_type_screen_load_with_maps(s_screen_parameters *parameters)
{
	c_variant_game_engine_type_screen *screen = new c_variant_game_engine_type_screen(parameters->a, parameters->b, parameters->user_flags, 0x3c, false, false, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b1c61 deleting c_variant_game_engine_type_screen
// @retail 0x2b1cb5 destructor c_variant_game_engine_type_screen
// @retail 0x2b1c7f destructor c_game_engine_variant_category_list

// @retail 0x2b1c0b
void c_variant_game_engine_type_screen::v17()
{
	list.edit_settings = edit_settings;
	list.create = create;
	list.edit_alternate = edit_alternate;
}

// @retail 0x2b1c30
screen_load_proc c_variant_game_engine_type_screen::get_load_proc()
{
	if (create)
		return variant_game_engine_type_screen_load_create;
	if (edit_settings)
		return variant_game_engine_type_screen_load_edit;
	return edit_alternate ? variant_game_engine_type_screen_load_with_maps : variant_game_engine_type_screen_load_squad;
}

class c_xbox_live_appear_offline_screen : public c_screen_with_menu
{
public:
	c_xbox_live_appear_offline_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_xbox_live_appear_offline_list list;
};

// @retail 0x2b2801
c_ui_screen *__stdcall xbox_live_appear_offline_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_appear_offline_screen *screen = new c_xbox_live_appear_offline_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b283f
c_xbox_live_appear_offline_screen::c_xbox_live_appear_offline_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x3a, a, b, user_flags, &list),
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

/* The pause menu saves each voice or controller choice immediately. The profile editor
   keeps these changes pending until the player saves the profile. */
class c_voice_mask_screen : public c_screen_with_menu
{
public:
	c_voice_mask_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_voice_mask_list list;
};

// @retail 0x2b288c
c_ui_screen *__stdcall voice_mask_screen_load(s_screen_parameters *parameters)
{
	c_voice_mask_screen *screen = new c_voice_mask_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4ed2
c_ui_screen *__stdcall voice_mask_screen_load_in_game(s_screen_parameters *parameters)
{
	c_voice_mask_screen *screen = new c_voice_mask_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b28ca
c_voice_mask_screen::c_voice_mask_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x36, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b28fc
screen_load_proc c_voice_mask_screen::get_load_proc()
{
	return voice_mask_screen_load;
}

class c_voice_through_tv_screen : public c_screen_with_menu
{
public:
	c_voice_through_tv_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_voice_through_tv_list list;
};

// @retail 0x2b2917
c_ui_screen *__stdcall voice_through_tv_screen_load(s_screen_parameters *parameters)
{
	c_voice_through_tv_screen *screen = new c_voice_through_tv_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4f17
c_ui_screen *__stdcall voice_through_tv_screen_load_in_game(s_screen_parameters *parameters)
{
	c_voice_through_tv_screen *screen = new c_voice_through_tv_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b2955
c_voice_through_tv_screen::c_voice_through_tv_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x37, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b2987
screen_load_proc c_voice_through_tv_screen::get_load_proc()
{
	return voice_through_tv_screen_load;
}

class c_thumbstick_settings_screen : public c_screen_with_menu
{
public:
	c_thumbstick_settings_screen(long a, long b, word user_flags);

	virtual void v3();
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_thumbstick_settings_edit_list list;
	long gamepad_type;
};

// @retail 0x2b4274
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters)
{
	c_thumbstick_settings_screen *screen = new c_thumbstick_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b42b6
c_ui_screen *__stdcall thumbstick_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_thumbstick_settings_screen *screen = new c_thumbstick_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// The thumbstick layout uses a separate screen definition outside shared window 4.
// @retail 0x2b42ff
c_thumbstick_settings_screen::c_thumbstick_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x29, a, b, user_flags, &list),
	list(user_flags),
	gamepad_type(NONE)
{
	if (b != 4)
	{
		set_screen_id(0xeb);
	}
}

// The first layout is the fallback for a profile value outside 0 through 3.
// @retail 0x2b434c
void c_thumbstick_settings_screen::v19()
{
	switch (g_window_manager.profile_edit.settings.thumbstick_layout)
	{
	case 0:
		list.select_item(0);
		break;
	case 1:
		list.select_item(1);
		break;
	case 2:
		list.select_item(2);
		break;
	case 3:
		list.select_item(3);
		break;
	default:
		list.select_item(0);
		break;
	}
	c_ui_screen::v19();
}

// @retail 0x2b4391
screen_load_proc c_thumbstick_settings_screen::get_load_proc()
{
	return thumbstick_settings_screen_load;
}

long input_get_gamepad_type(short gamepad_index);

// A change in gamepad type switches the diagram and keeps the focused thumbstick layout.
// The four diagrams for a standard gamepad start at pane 4. The others start at pane 0.
// @retail 0x2c6170
void c_thumbstick_settings_screen::v3()
{
	long controller_index;

	c_ui_widget::v3();
	controller_index = get_controller_index();
	if (controller_index != NONE)
	{
		long type = input_get_gamepad_type((short)controller_index);

		if (type != gamepad_type)
		{
			long datum;

			switch (type)
			{
			case 1:
				first_pane_index = 4;
				break;
			default:
				first_pane_index = 0;
				break;
			}
			datum = list.get_focused_datum();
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
	c_look_sensitivity_settings_screen(long a, long b, word user_flags);

	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_look_sensitivity_settings_edit_list list;
};

// @retail 0x2b4397
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters)
{
	c_look_sensitivity_settings_screen *screen = new c_look_sensitivity_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b43d5
c_ui_screen *__stdcall look_sensitivity_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_look_sensitivity_settings_screen *screen = new c_look_sensitivity_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b441a
c_look_sensitivity_settings_screen::c_look_sensitivity_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x2a, a, b, user_flags, &list),
	list(user_flags)
{
}

// The profile stores sensitivity from 1 to 10. The menu numbers those rows from 0 to 9.
// @retail 0x2b444c
void c_look_sensitivity_settings_screen::v19()
{
	byte sensitivity = g_window_manager.profile_edit.settings.look_sensitivity;
	short item = sensitivity < 1 ? 1 : sensitivity > 10 ? 10 : sensitivity;

	list.select_item(item - 1);
	c_ui_screen::v19();
}

// @retail 0x2b447f
screen_load_proc c_look_sensitivity_settings_screen::get_load_proc()
{
	return look_sensitivity_settings_screen_load;
}

class c_invert_look_settings_screen : public c_screen_with_menu
{
public:
	c_invert_look_settings_screen(long a, long b, word user_flags);

	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_invert_look_settings_edit_list list;
};

// @retail 0x2b4485
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters)
{
	c_invert_look_settings_screen *screen = new c_invert_look_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b44c3
c_ui_screen *__stdcall invert_look_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_invert_look_settings_screen *screen = new c_invert_look_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4508
c_invert_look_settings_screen::c_invert_look_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x2b, a, b, user_flags, &list),
	list(user_flags)
{
}

// The first choice inverts vertical look.
// @retail 0x2b453a
void c_invert_look_settings_screen::v19()
{
	if (TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.invert_look))
	{
		list.select_item(0);
	}
	else
	{
		list.select_item(1);
	}
	c_ui_screen::v19();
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
	c_button_settings_screen(long a, long b, word user_flags);

	virtual void v3();
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_button_settings_edit_list list;
	long gamepad_type;
};

// A change in gamepad type switches the button diagram while keeping the selected layout.
// The standard gamepad uses panes 4 through 7.
// @retail 0x2c65bf
void c_button_settings_screen::v3()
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
			case 1:
				first_pane_index = 4;
				break;
			default:
				first_pane_index = 0;
				break;
			}
			datum = list.get_focused_datum();
			select_pane((short *)&datum);
			gamepad_type = type;
		}
	}
	c_ui_widget::v3();
}

// @retail 0x2b4565
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters)
{
	c_button_settings_screen *screen = new c_button_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b45a7
c_ui_screen *__stdcall button_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_button_settings_screen *screen = new c_button_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// The button diagram uses a separate screen definition for an individual controller window.
// @retail 0x2b45f0
c_button_settings_screen::c_button_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x28, a, b, user_flags, &list),
	list(user_flags),
	gamepad_type(NONE)
{
	if (b != 4)
	{
		set_screen_id(0xea);
	}
}

// The menu starts on the saved button layout, or the first layout for an unknown value.
// @retail 0x2b463d
void c_button_settings_screen::v19()
{
	switch (g_window_manager.profile_edit.settings.button_layout)
	{
	case 0:
		list.select_item(0);
		break;
	case 1:
		list.select_item(1);
		break;
	case 2:
		list.select_item(2);
		break;
	case 3:
		list.select_item(3);
		break;
	default:
		list.select_item(0);
		break;
	}
	c_ui_screen::v19();
}

// @retail 0x2b4682
screen_load_proc c_button_settings_screen::get_load_proc()
{
	return button_settings_screen_load;
}

class c_auto_level_settings_screen : public c_screen_with_menu
{
public:
	c_auto_level_settings_screen(long a, long b, word user_flags);

	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_auto_level_settings_edit_list list;
};

// @retail 0x2b46a6
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters)
{
	c_auto_level_settings_screen *screen = new c_auto_level_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b46e4
c_ui_screen *__stdcall auto_level_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_auto_level_settings_screen *screen = new c_auto_level_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b4729
c_auto_level_settings_screen::c_auto_level_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x2c, a, b, user_flags, &list),
	list(user_flags)
{
}

// The first choice makes the view level itself.
// @retail 0x2b475b
void c_auto_level_settings_screen::v19()
{
	if (TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.auto_level))
	{
		list.select_item(0);
	}
	else
	{
		list.select_item(1);
	}
	c_ui_screen::v19();
}

// @retail 0x2b4783
screen_load_proc c_auto_level_settings_screen::get_load_proc()
{
	return auto_level_settings_screen_load;
}

class c_vibration_settings_screen : public c_screen_with_menu
{
public:
	c_vibration_settings_screen(long a, long b, word user_flags);

	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_vibration_settings_edit_list list;
};

// @retail 0x2b47a7
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters)
{
	c_vibration_settings_screen *screen = new c_vibration_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b47e5
c_ui_screen *__stdcall vibration_settings_screen_load_in_game(s_screen_parameters *parameters)
{
	c_vibration_settings_screen *screen = new c_vibration_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.saves_on_selection = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b482a
c_vibration_settings_screen::c_vibration_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xb7, a, b, user_flags, &list),
	list(user_flags)
{
}

// The vibration list puts Off first and On second.
// @retail 0x2b485f
void c_vibration_settings_screen::v19()
{
	if (!TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.vibration))
	{
		list.select_item(0);
	}
	else
	{
		list.select_item(1);
	}
	c_ui_screen::v19();
}

// @retail 0x2b4886
screen_load_proc c_vibration_settings_screen::get_load_proc()
{
	return vibration_settings_screen_load;
}

// @retail 0x2b5406
c_ui_screen *__stdcall clan_member_privileges_screen_load(s_screen_parameters *parameters)
{
	c_clan_member_privileges_screen *screen = new c_clan_member_privileges_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b5444
c_clan_member_privileges_screen::c_clan_member_privileges_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xec, a, b, user_flags, &list),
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

class c_default_channel_screen : public c_ui_screen
{
public:
	c_default_channel_screen(long a, long b);

	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();
};

/* Bit 3 pauses the animation on the widget and all its descendants. */
// @retail 0x2b730e
void __stdcall widget_mark_animated_in(c_ui_widget *widget)
{
	widget->animation.flags.is_paused = true;
	for (c_ui_widget *child = widget->child; child; child = child->next)
	{
		widget_mark_animated_in(child);
	}
}

// The main menu background starts with its idle animation paused.
// @retail 0x2b7289
void c_default_channel_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
	start_animation(4);
	widget_mark_animated_in(this);
}

// @retail 0x2b7263
screen_load_proc c_default_channel_screen::get_load_proc()
{
	return main_menu_background_screen_load;
}

// @retail 0x2b7269
c_default_channel_screen::c_default_channel_screen(long a, long b) :
	c_ui_screen(5, a, b, 0)
{
}

// @retail 0x2b72e6
c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *parameters)
{
	c_default_channel_screen *screen = new c_default_channel_screen(parameters->a, parameters->b);

	screen->is_heap_allocated = true;
	return screen;
}

class c_online_menu_prompt_screen : public c_ui_screen
{
public:
	c_online_menu_prompt_screen(long a, long b, word user_flags);

	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();
};

// @retail 0x2b7372
c_online_menu_prompt_screen::c_online_menu_prompt_screen(long a, long b, word user_flags) :
	c_ui_screen(0x1b, a, b, user_flags)
{
}

/* The notification channel builds the prompt immediately when the online menu becomes available. */
// @retail 0x2b7333
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *parameters)
{
	c_online_menu_prompt_screen *screen = new c_online_menu_prompt_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->v18(parameters);
	return screen;
}

void c_online_menu_prompt_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}

// @retail 0x2b732d
screen_load_proc c_online_menu_prompt_screen::get_load_proc()
{
	return online_menu_prompt_screen_load;
}

void ascii_string_to_unicode(const char *source, word *destination, long maximum_count);

// The window manager supplies the sender's name and message icon after the notification is built.
// @retail 0x2b739a
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters)
{
	c_notification_screen *screen = new c_notification_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->v18(parameters);
	}
	return screen;
}

// @retail 0x2b73dd
c_notification_screen::c_notification_screen(long a, long b, word user_flags) :
	c_ui_screen(0xc0, a, b, user_flags)
{
	text[0] = 0;
}

// @retail 0x2b7460
void c_notification_screen::set_text(const char *string)
{
	ascii_string_to_unicode(string, text, 0x10);
}

// @retail 0x2b746e
void c_notification_screen::set_bitmap(short index)
{
	s_picture_widget_view *bitmap = (s_picture_widget_view *)find_child(8, 0, false);

	if (bitmap)
	{
		bitmap_widget_set_frame(bitmap, index);
	}
}

// An empty sender name leaves the label unchanged.
// @retail 0x2b748b
void c_notification_screen::v3()
{
	c_ui_widget::v3();
	if (text[0])
	{
		c_ui_widget *widget = find_child(6, 1, false);

		if (widget)
		{
			widget->widget_get_text_buffer()->set_text(text);
		}
	}
}

// The alert sounds once when the notification opens.
// @retail 0x2b740a
void c_notification_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
	ui_play_sound(8);
}

// @retail 0x2b7394
screen_load_proc c_notification_screen::get_load_proc()
{
	return notification_screen_load;
}

class c_controller_settings_screen : public c_screen_with_menu
{
public:
	c_controller_settings_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_controller_settings_edit_list list;
};

// @retail 0x2b7714
c_ui_screen *__stdcall controller_settings_screen_load(s_screen_parameters *parameters)
{
	c_controller_settings_screen *screen = new c_controller_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b7752
c_controller_settings_screen::c_controller_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x27, a, b, user_flags, &list),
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
	c_multiplayer_settings_screen(long a, long b, word user_flags);
	virtual void v3();

	virtual screen_load_proc get_load_proc();

	c_multiplayer_settings_edit_list list;
};

// The multiplayer settings menu previews the player's appearance as the profile changes.
// @retail 0x2b77a8
c_ui_screen *__stdcall multiplayer_settings_screen_load(s_screen_parameters *parameters)
{
	c_multiplayer_settings_screen *screen = new c_multiplayer_settings_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b77e6
c_multiplayer_settings_screen::c_multiplayer_settings_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x2f, a, b, user_flags, &list),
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
	c_subtitle_setting_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_subtitle_setting_list list;
};

// @retail 0x2b7887
c_ui_screen *__stdcall subtitle_setting_screen_load(s_screen_parameters *parameters)
{
	c_subtitle_setting_screen *screen = new c_subtitle_setting_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b78c5
c_subtitle_setting_screen::c_subtitle_setting_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xf2, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2b78fa
screen_load_proc c_subtitle_setting_screen::get_load_proc()
{
	return subtitle_setting_screen_load;
}

bool session_party_has_player(long player_index);
bool session_party_player_is_local(long player_index);

/* A row can carry a value such as a player index or a string ID alongside its item number. */
struct s_list_item_value
{
	short salt;
	short item;
	long value;
};

class c_potential_squad_leader_player_list : public c_ui_item_list
{
public:
	c_potential_squad_leader_player_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 4; }
	virtual void v20(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void fill();

	c_ui_list_entry items[4];
	bool should_join_friend;
	c_list_item_handler handler;
};

class c_squad_leader_screen : public c_ui_screen
{
public:
	c_squad_leader_screen(long a, long b, word user_flags);

	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_potential_squad_leader_player_list list;
};

// @retail 0x2b85d9
void c_squad_leader_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}

// @retail 0x2b8536
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters)
{
	c_squad_leader_screen *screen = new c_squad_leader_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b8572
c_squad_leader_screen::c_squad_leader_screen(long a, long b, word user_flags) :
	c_ui_screen(0xb1, a, b, user_flags),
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

// @retail 0x2b8323
c_potential_squad_leader_player_list::c_potential_squad_leader_player_list(word user_flags) :
	c_ui_item_list(user_flags),
	should_join_friend(false),
	handler(this, (list_item_method)&c_potential_squad_leader_player_list::handle_item)
{
	data = user_interface_data_new("potential squad leader player list", 16, 8);
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
	fill();
}

// The list offers remote players as possible leaders, four at a time in reverse slot order.
// @retail 0x2b8446
void c_potential_squad_leader_player_list::fill()
{
	long players[16];
	long count = 0;

	for (long i = 0; i < 16; i++)
	{
		if (session_party_has_player(i) && !session_party_player_is_local(i))
		{
			players[count++] = i;
		}
	}
	while (--count >= 0)
	{
		((s_list_item_value *)data->data)[record_pool_allocate(data) & 0xffff].value = players[count];
	}
}

/* The Y menu opens player feedback in mode 1. The message screen uses mode 2 for feedback
   about the sender. Mode 0 has no choices. */
class c_feedback_list : public c_ui_item_list
{
public:
	c_feedback_list(word user_flags, long mode);
	~c_feedback_list();

	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 4; }
	virtual void v20(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[4];
	c_list_item_handler handler;
	long kind;
	long mode;
};

class c_live_feedback_dialog_screen : public c_screen_with_menu
{
public:
	c_live_feedback_dialog_screen(long a, long b, word user_flags, long mode);

	virtual screen_load_proc get_load_proc();

	c_feedback_list list;
	long mode;
};

/* window_manager_get_target_player copies a 0x78-byte record.
   The target ID starts at offset 4, immediately after the type. */
#pragma pack(push, 4)
struct s_feedback_target
{
	long type;
	union
	{
		unsigned __int64 user_id;
		unsigned __int64 clan_id;
	};
	byte unknown0c[0x78 - 0x0c];
};
#pragma pack(pop)

static __forceinline unsigned __int64 *feedback_target_xuid(s_feedback_target *target)
{
	unsigned __int64 *xuid = 0;

	switch (target->type)
	{
	case 1:
		xuid = &target->user_id;
		break;
	case 2:
		xuid = &target->clan_id;
		break;
	}
	return xuid;
}

struct s_window_manager_target_player;
void window_manager_get_target_player(s_window_manager_target_player *settings);
bool __stdcall presence_name_cache_find_team(void *cache, long a, unsigned __int64 *xuid, void *data, unsigned __int64 *clan_id);
struct _XUID;
void online_feedback_send(const _XUID *xuid, unsigned long controller_index, long kind);
void window_manager_go_back(long channel, long index);

struct s_presence_name_cache;
extern s_presence_name_cache g_online_presence_name_cache;

/* The confirmation dialog uses this list to remember which kind of feedback to send. */
c_feedback_list *g_online_feedback_pending_list;

// The player menu adds choice 7 only if the name cache lists a clan for the player.
// @retail 0x2b86fa
c_feedback_list::c_feedback_list(word user_flags, long mode) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_feedback_list::handle_item)
{

#pragma pack(push, 4)
	struct s_feedback_scratch
	{
		byte buffer[0x20];
		s_feedback_target target;
		unsigned __int64 clan_id;
		dword unknown_tail;
	};
#pragma pack(pop)
	s_feedback_scratch scratch;
	bool in_clan;
	unsigned __int64 *xuid;

	this->mode = mode;
	window_manager_get_target_player((s_window_manager_target_player *)&scratch.target);
	xuid = feedback_target_xuid(&scratch.target);
	if (presence_name_cache_find_team(&g_online_presence_name_cache, 0, xuid, scratch.buffer, &scratch.clan_id) && scratch.clan_id)
	{
		in_clan = true;
	}
	else
	{
		in_clan = false;
	}
	data = user_interface_data_new("feedback list", 10, 4);
	record_pool_activate(data);
	if (this->mode == 1)
	{
		list_item_add(this, 0);
		list_item_add(this, 1);
		list_item_add(this, 2);
		list_item_add(this, 3);
		list_item_add(this, 4);
		list_item_add(this, 5);
		list_item_add(this, 6);
		if (in_clan)
		{
			list_item_add(this, 7);
		}
	}
	else if (this->mode == 2)
	{
		list_item_add(this, 8);
		list_item_add(this, 9);
	}
	delegate_register(&item_handlers, &handler);
}

// Closing the list prevents a later confirmation from sending feedback.
// @retail 0x2b862d
c_feedback_list::~c_feedback_list()
{
	g_online_feedback_pending_list = 0;
}

// @retail 0x2b8670 deleting c_feedback_list

// The item numbers select both the labels here and the feedback types in online_feedback_send.
// @retail 0x2b88d1
void c_feedback_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, widget_item(widget)->datum_index);

	if (text && datum)
	{
		long string_handle;

		switch (datum->item)
		{
		case 0:
			string_handle = 0xd000291;
			break;
		case 1:
			string_handle = 0xb000292;
			break;
		case 2:
			string_handle = 0xc000293;
			break;
		case 3:
			string_handle = 0x8000294;
			break;
		case 4:
			string_handle = 0x10000295;
			break;
		case 5:
			string_handle = 0xa000296;
			break;
		case 6:
			string_handle = 0x8000297;
			break;
		case 7:
			string_handle = 0xd000298;
			break;
		case 9:
			string_handle = 0x1500029a;
			break;
		case 8:
			string_handle = 0xc000299;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Confirmation looks up the target again and closes the list even if the ID is gone. */
// @retail 0x2b8989
bool __stdcall dialog_callback_send_feedback(long controller)
{
	if (g_online_feedback_pending_list)
	{
		s_feedback_target target;
		unsigned __int64 *xuid;

		window_manager_get_target_player((s_window_manager_target_player *)&target);
		xuid = feedback_target_xuid(&target);
		if (xuid && *xuid)
		{
			online_feedback_send((const _XUID *)xuid, controller, g_online_feedback_pending_list->kind);
		}
		window_manager_go_back(g_online_feedback_pending_list->v11(), g_online_feedback_pending_list->v12());
	}
	return true;
}

// Praise (choices 0 and 1) goes out immediately. Complaints require confirmation.
// @retail 0x2b89ee
void c_feedback_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		s_feedback_target target;
		unsigned __int64 *xuid;
		long feedback = datum->item;

		kind = feedback;
		window_manager_get_target_player((s_window_manager_target_player *)&target);
		xuid = feedback_target_xuid(&target);
		if (xuid && *xuid)
		{
			if (feedback > 1)
			{
				g_online_feedback_pending_list = this;
				dialog_choice_show(1, 0xa5, 4, 1 << (*controller)->controller_index, dialog_callback_send_feedback, 0, 0);
				return;
			}
			online_feedback_send((const _XUID *)xuid, (*controller)->controller_index, feedback);
		}
		window_manager_go_back(v11(), v12());
	}
}

// @retail 0x2b868e
c_live_feedback_dialog_screen::c_live_feedback_dialog_screen(long a, long b, word user_flags, long mode) :
	c_screen_with_menu(0x22, a, b, user_flags, &list),
	list(user_flags, mode)
{
	this->mode = mode;
}

// @retail 0x2b86c7 deleting c_live_feedback_dialog_screen
// @retail 0x2b86e5 destructor c_live_feedback_dialog_screen

// @retail 0x2b8a89
c_ui_screen *live_feedback_dialog_load(s_screen_parameters *parameters, long mode)
{
	c_live_feedback_dialog_screen *screen = new c_live_feedback_dialog_screen(parameters->a, parameters->b, parameters->user_flags, mode);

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
	return live_feedback_dialog_load(parameters, 0);
}

// @retail 0x2b8add
c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters)
{
	return live_feedback_dialog_load(parameters, 1);
}

// The message screen uses this loader to offer feedback choices 8 and 9 about the sender.
// @retail 0x2b8aed
c_ui_screen *__stdcall live_feedback_dialog_load_clan(s_screen_parameters *parameters)
{
	return live_feedback_dialog_load(parameters, 2);
}

// @retail 0x2b8afd
screen_load_proc c_live_feedback_dialog_screen::get_load_proc()
{
	screen_load_proc result = live_feedback_dialog_load_empty;

	switch (mode)
	{
	case 1:
		result = live_feedback_dialog_load_player;
		break;
	case 2:
		result = live_feedback_dialog_load_clan;
		break;
	}
	return result;
}

/* The callback receives the controller index and the zero-based choice number. */
typedef bool (__stdcall *multiple_choice_callback)(long controller_index, long item);

class c_multiple_choice_list : public c_ui_item_list
{
public:
	c_multiple_choice_list(word user_flags);

	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void v20(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void set_choices(long count, long *string_ids);

	c_ui_list_entry items[4];
	multiple_choice_callback callback;
	c_list_item_handler handler;
};

class c_multiple_choice_screen : public c_screen_with_menu
{
public:
	c_multiple_choice_screen(long a, long b, word user_flags);

	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_multiple_choice_list list;
	long title_string_id;
};

// @retail 0x2b8b2d
c_ui_screen *__stdcall multiple_choice_screen_load(s_screen_parameters *parameters)
{
	c_multiple_choice_screen *screen = new c_multiple_choice_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2b8b71
c_multiple_choice_screen::c_multiple_choice_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xe6, a, b, user_flags, &list),
	list(user_flags),
	title_string_id(0)
{
}

// The third text widget holds the title supplied by the caller.
// @retail 0x2b8bad
void c_multiple_choice_screen::v19()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 2, false);

	if (text)
	{
		text->widget_text_set_from_screen(title_string_id);
	}
	c_ui_screen::v19();
}

// @retail 0x2b8b6b
screen_load_proc c_multiple_choice_screen::get_load_proc()
{
	return multiple_choice_screen_load;
}

// The dialog shows up to four choices at once. It reserves all four rows until the list has data.
// @retail 0x2b8b1a
long c_multiple_choice_list::get_item_count()
{
	if (data)
	{
		dword count = data->actual_count;

		if (count <= 4)
			return count;
	}
	return 4;
}

// @retail 0x2b8c51
c_multiple_choice_list::c_multiple_choice_list(word user_flags) :
	c_ui_item_list(user_flags),
	callback(0),
	handler(this, (list_item_method)&c_multiple_choice_list::handle_item)
{
	delegate_register(&item_handlers, &handler);
}

// A true result from the callback starts the dialog's closing animation.
// @retail 0x2b8d07
void c_multiple_choice_list::handle_item(s_controller_reference **controller, long *item)
{
	if (callback)
	{
		s_list_item_value *entry = &((s_list_item_value *)data->data)[*item & 0xffff];

		if (callback((*controller)->controller_index, entry->item))
		{
			get_screen()->start_animation(3);
		}
	}
}

// @retail 0x2b8d50
void c_multiple_choice_list::set_choices(long count, long *string_ids)
{
	data = user_interface_data_new("multiple choice list", count, 8);
	record_pool_activate(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);
		s_list_item_value *entry = &((s_list_item_value *)data->data)[datum_index & 0xffff];

		entry->item = (short)i;
		entry->value = string_ids[i];
	}
}

// @retail 0x2b8bd6
void multiple_choice_screen_set_choices(c_multiple_choice_screen *screen, long count, long *string_ids)
{
	screen->list.set_choices(count, string_ids);
}

/* The caller supplies a title and one string ID per choice. The list keeps the choices in that order. */
// @retail 0x2b8c05
void dialog_multiple_choice_show(long a, long b, word user_flags, multiple_choice_callback callback, long title, long count, long *string_ids)
{
	s_screen_parameters parameters;
	c_multiple_choice_screen *screen;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, a, b, (long)multiple_choice_screen_load);
	screen = (c_multiple_choice_screen *)parameters.load(&parameters);
	screen->title_string_id = title;
	screen->list.callback = callback;
	multiple_choice_screen_set_choices(screen, count, string_ids);
}

class c_passcode_screen : public c_ui_screen
{
public:
	c_passcode_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	byte entered_buttons[4];
	long entered_count;
	c_ui_widget *bitmaps[4];
};

byte online_passcode_from_button(byte button);

/* Each accepted button fills one indicator. The fourth press signs the user in on a match
   or shows an error. Either result returns to the previous screen. */
// @retail 0x2ba531
bool c_passcode_screen::v10(s_widget_event *event)
{
	switch (event->param)
	{
	case 1:
	case 13:
		start_animation(3);
		break;
	case 2:
	case 3:
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
		if ((dword)entered_count < 4)
		{
			byte buttons[18] = { 0xff, 0xff, 2, 3, 0xff, 0xff, 6, 7, 8, 9, 10, 11, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
			byte button = buttons[event->param];

			if (button != 0xff)
			{
				if (bitmaps[entered_count])
				{
					bitmap_widget_set_frame((s_picture_widget_view *)bitmaps[entered_count], 1);
				}
				entered_buttons[entered_count] = online_passcode_from_button(button);
				entered_count++;
				if (entered_count == 4)
				{
					long player = event->controller_index;
					s_player_slot_profile *profile = player_slot_profile_get(player);

					if (*(dword *)profile->user.passcode == *(dword *)entered_buttons)
					{
						profile->sign_in(0);
						window_manager_go_back(v20(), v21());
					}
					else
					{
						dialog_ok_show(1, 0x3c, 4, 1 << player, 0, 0);
						window_manager_go_back(v20(), v21());
					}
				}
			}
		}
		break;
	}
	return c_ui_screen::v10(event);
}

/* Bitmap widgets 4 through 7 mark the four positions in the passcode. */
// @retail 0x2ba4c0
void c_passcode_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};
	word i;

	build(&layout);
	for (i = 0; i < 4; i++)
	{
		bitmaps[i] = find_child(8, i + 4, false);
	}
	c_ui_widget::v1();
}

// @retail 0x2ba497
c_passcode_screen::c_passcode_screen(long a, long b, word user_flags) :
	c_ui_screen(0x15, a, b, user_flags)
{
	entered_count = 0;
}

// @retail 0x2ba45b
c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters)
{
	c_passcode_screen *screen = new c_passcode_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2ba455
screen_load_proc c_passcode_screen::get_load_proc()
{
	return passcode_screen_load;
}

void game_variant_edit_cancel();
void profile_edit_cancel();

/* The actions menu works on a player profile in mode 0 and a game variant in mode 1.
   The screen uses the mode for its prompts and the list uses it to select the editor. */
class c_actions_list : public c_ui_item_list
{
public:
	c_actions_list(word user_flags);

	virtual void *get_item_data();
	virtual long get_item_count() { return 3; }
	virtual void v20(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	long mode;
	c_ui_list_entry items[3];
	c_list_item_handler handler;
};

class c_actions_screen : public c_screen_with_menu
{
public:
	c_actions_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	long mode;
	c_actions_list list;
};

// @retail 0x2baa9b
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters)
{
	c_actions_screen *screen = new c_actions_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->mode = 0;
	screen->list.mode = 0;
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2baae7
c_ui_screen *__stdcall actions_screen_load_game_variant(s_screen_parameters *parameters)
{
	c_actions_screen *screen = new c_actions_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->mode = 1;
	screen->list.mode = 1;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// The title and prompt identify which kind of saved file the actions affect.
// @retail 0x2baba2
void c_actions_screen::v19()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 2, false);

	if (text)
	{
		long string_handle;
		long title_id = 0x6000233;

		switch (mode)
		{
		case 0:
			string_handle = 0x1e000199;
			title_id = 0xe00019d;
			break;
		case 1:
			string_handle = 0x2300019a;
			title_id = 0xe00019c;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
		title.widget_text_set_from_screen(title_id);
	}
	c_ui_screen::v19();
}

// @retail 0x2bab33
c_actions_screen::c_actions_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xc2, a, b, user_flags, &list),
	mode(0),
	list(user_flags)
{
}

// @retail 0x2bab6f deleting c_actions_screen
// @retail 0x2bab8d destructor c_actions_screen

// B and Back discard the current edit before the screen handles navigation.
// For profiles, profile_edit_cancel clears the same state that profile_edit_end clears after saving.
// @retail 0x2bac18
bool c_actions_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			switch (mode)
			{
			case 0:
				profile_edit_cancel();
				break;
			case 1:
				game_variant_edit_cancel();
				break;
			default:
				__assume(0);
			}
			break;
		}
	}
	return c_ui_screen::v10(event);
}

// @retail 0x2bac02
screen_load_proc c_actions_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case 0:
		result = actions_screen_load_profile;
		break;
	case 1:
		result = actions_screen_load_game_variant;
		break;
	default:
		__assume(0);
	}
	return result;
}

/* Choosing a difficulty starts a solo campaign. In squad setup the menu saves the lobby
   difficulty and closes. */
class c_difficulty_screen : public c_screen_with_menu
{
public:
	c_difficulty_screen(long a, long b, word user_flags);

	virtual screen_load_proc get_load_proc();

	c_difficulty_list list;
};

// @retail 0x2bb3ed
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters)
{
	c_difficulty_screen *screen = new c_difficulty_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.alternate = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb432
c_ui_screen *__stdcall difficulty_screen_load_squad(s_screen_parameters *parameters)
{
	c_difficulty_screen *screen = new c_difficulty_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->list.alternate = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb477
c_difficulty_screen::c_difficulty_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xc, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2bb4a9
screen_load_proc c_difficulty_screen::get_load_proc()
{
	return list.alternate ? difficulty_screen_load_squad : difficulty_screen_load_campaign;
}

class c_custom_game_maps_screen : public c_screen_with_menu
{
public:
	c_custom_game_maps_screen(long a, long b, word user_flags, long screen_id, bool alternate);

	virtual void v3();
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_custom_game_maps_list list;
	bool alternate;
};

// @retail 0x2bb2db
c_ui_screen *__stdcall custom_game_maps_screen_load(s_screen_parameters *parameters)
{
	c_custom_game_maps_screen *screen = new c_custom_game_maps_screen(parameters->a, parameters->b, parameters->user_flags, 0xce, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// The alternate list opens after variant selection. Picking a map returns to an earlier screen
// and leaves the squad's map unchanged.
// @retail 0x2bb31d
c_ui_screen *__stdcall custom_game_maps_screen_load_coop(s_screen_parameters *parameters)
{
	c_custom_game_maps_screen *screen = new c_custom_game_maps_screen(parameters->a, parameters->b, parameters->user_flags, 0x11, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2bb29f
c_custom_game_maps_screen::c_custom_game_maps_screen(long a, long b, word user_flags, long screen_id, bool alternate) :
	c_screen_with_menu(screen_id, a, b, user_flags, &list),
	list(user_flags)
{
	this->alternate = alternate;
}

// @retail 0x2bb384 deleting c_custom_game_maps_screen
// @retail 0x2bb3d8 destructor c_custom_game_maps_screen

// @retail 0x2bb373
void c_custom_game_maps_screen::v19()
{
	list.coop = alternate;
	c_ui_screen::v19();
}

long language_get_current(void);
struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long key);

struct s_map_list_item
{
	short salt;
	bool downloaded;
	byte unknown03;
	long map_id;
};

struct s_map_description_view
{
	long map_id;
	byte unknown04[4];
	long bitmap_tag_index;
	byte unknown0c[0x24c - 0xc];
	wchar_t descriptions[8][0x80];
};

/* The preview pairs the focused map's first image with its description in the current language. */
// @retail 0x2c9b7c
void c_custom_game_maps_screen::v3()
{
	c_ui_widget *bitmap = find_child(8, 1, false);
	c_ui_widget *text = find_child(6, 2, false);
	s_record_pool *data = list.data;
	s_map_list_item *datum = (s_map_list_item *)record_pool_lookup(data, list.get_focused_datum());

	if (datum)
	{
		s_map_description_view *map = (s_map_description_view *)level_find_multiplayer_map(datum->map_id);

		if (map)
		{
			if (bitmap)
			{
				bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(map->bitmap_tag_index, 0));
			}
			if (text)
			{
				wchar_t *description = map->descriptions[language_get_current()];

				text->widget_get_text_buffer()->set_text((word *)description);
			}
		}
	}
	c_ui_widget::v3();
}

// @retail 0x2bb35f
screen_load_proc c_custom_game_maps_screen::get_load_proc()
{
	return alternate ? custom_game_maps_screen_load_coop : custom_game_maps_screen_load;
}

// @retail 0x2b160c
long c_campaign_options_list::get_item_count()
{
	return data->actual_count;
}

// @retail 0x2b198a
long c_profile_select_list::get_item_count()
{
	return 6;
}

// @retail 0x2b198e
void *c_profile_select_list::get_items(long *count)
{
	*count = 6;
	return items;
}

// @retail 0x2b27f9
void c_list_item_handler::invoke(s_controller_reference **controller, long *item)
{
	(owner->*method)(controller, item);
}

// @retail 0x2b1cca
c_profile_variant_menu::c_profile_variant_menu(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_profile_variant_menu::handle_item)
{
	extended = false;
	data = user_interface_data_new("settings list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* The first settings entry opens the profile selector. The second starts the variant editor
   by asking which game type to edit. */
// @retail 0x2b1da9
void c_profile_variant_menu::handle_item(s_controller_reference **controller, long *item)
{
	s_record_pool *items = data;

	if (record_pool_lookup(items, *item))
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		switch (*(short *)item)
		{
		case 0:
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)profile_select_screen_load);
			parameters.load(&parameters);
			break;
		case 1:
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)variant_game_engine_type_screen_load_edit);
			parameters.load(&parameters);
			break;
		}
	}
}

// @retail 0x2b1d60
long c_profile_variant_menu::get_item_count()
{
	return extended ? 3 : 2;
}

/* The list looks up a saved playlist by file type and file index. */
struct s_playlist_entry
{
	s_playlist_entry();

	byte type;
	byte unknown01[3];
	long index;
	/* The playlist data starts here, four bytes before its name. */
	long unknown08;
	word name[(0x2d9c - 0x0c) / 2];
};

/* A row with neither flag set refers to a saved playlist. The other rows represent
   matchmaking variants or the command to create a playlist. */
struct s_playlist_item
{
	dword salt : 16;
	dword variant : 1;
	dword create : 1;
	dword unused : 14;
	long index;
};

class c_playlist_saved_game_file_list : public c_ui_item_list
{
public:
	c_playlist_saved_game_file_list(word user_flags);

	virtual void v1();
	virtual void v3();
	virtual bool v10(s_widget_event *event) { return c_ui_item_list::v10(event); }
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return 0x10; }
	virtual void v20(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void fill();
	long *find_playlist(byte type, long index);

	c_ui_list_entry items[16];
	s_playlist_entry playlists[16];
	bool includes_hoppers;
	bool includes_saved_files;
	bool includes_create_item;
	long value2e24c;
	c_list_item_handler handler;
};

class c_playlist_listing_screen : public c_screen_with_menu
{
public:
	c_playlist_listing_screen(long a, long b, word user_flags, long mode);

	virtual void v3();
	virtual screen_load_proc get_load_proc();

	c_playlist_saved_game_file_list list;
	byte unknown2e87c[0x2e97c - 0x2e87c];
	long mode;
};

// @retail 0x2b1ece
s_playlist_entry::s_playlist_entry()
{
	index = NONE;
}

// @retail 0x2b1e08
c_playlist_saved_game_file_list::c_playlist_saved_game_file_list(word user_flags) :
	c_ui_item_list(user_flags),
	includes_hoppers(false),
	includes_saved_files(false),
	includes_create_item(false),
	value2e24c(NONE),
	handler(this, (list_item_method)&c_playlist_saved_game_file_list::handle_item)
{
	data = user_interface_data_new("playlist saved game file list", 0x1001, 8);
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b1eb0 deleting c_playlist_saved_game_file_list
// @retail 0x230e4d destructor c_playlist_saved_game_file_list

/* In the flags word, bit 0 marks a matchmaking variant and bit 1 marks the create command. */
struct s_playlist_item_view
{
	word salt;
	short flags;
	long index;
};

#include "saved_preferences.h"

void playlist_list_focus_playlist(c_playlist_saved_game_file_list *list);
void record_pool_release_all(s_record_pool *data);
bool matchmaking_hopper_index_is_valid(long index);
long matchmaking_hopper_get_required_level(long index);
bool matchmaking_hopper_is_always_listed(long index);
struct s_game_variant_block;
bool game_variant_block_read(long index, s_game_variant_block *block);
void __stdcall saved_game_list_by_type(long controller_index, long type, word *count, long *files, bool a);

/* Matchmaking compares the access level at offset 0x204 in the player slot with each playlist's minimum. */
struct s_player_slot_playlist_access_view
{
	byte unknown000[0x204];
	long access_level;
	byte unknown208[0xc70 - 0x208];
};

/* The editor puts the create command before the saved playlists. Matchmaking requires readable
   variant data for every entry. Playlists marked for everyone skip the player level check. */
// @retail 0x2b1ff4
void c_playlist_saved_game_file_list::fill()
{
	long i;

	record_pool_release_all(data);
	for (i = 0; i < 16; i++)
	{
		playlists[i].index = NONE;
	}
	if (includes_create_item)
	{
		s_playlist_item_view *item = &((s_playlist_item_view *)data->data)[record_pool_allocate(data) & 0xffff];

		item->flags = (item->flags & ~1) | 2;
	}
	if (includes_hoppers)
	{
		for (i = 0; i < 16; i++)
		{
			if (matchmaking_hopper_index_is_valid(i) &&
				(matchmaking_hopper_is_always_listed(i) || ((s_player_slot_playlist_access_view *)g_player_slots)[get_controller_index()].access_level >= matchmaking_hopper_get_required_level(i)))
			{
				byte block[0x15cb8];

				if (game_variant_block_read(i, (s_game_variant_block *)block))
				{
					long datum = record_pool_allocate(data);
					s_playlist_item_view *item;

					if (datum == NONE)
					{
						break;
					}
					item = &((s_playlist_item_view *)data->data)[datum & 0xffff];
					item->index = i;
					item->flags = (item->flags & ~2) | 1;
				}
			}
		}
	}
	if (includes_saved_files)
	{
		long files[0x1000];
		long count = 0x1000;

		saved_game_list_by_type(get_controller_index(), 10, (word *)&count, files, 0);
		for (i = 0; i < (word)count; i++)
		{
			long datum = record_pool_allocate(data);
			s_playlist_item_view *item;

			if (datum == NONE)
			{
				break;
			}
			item = &((s_playlist_item_view *)data->data)[datum & 0xffff];
			item->flags &= ~3;
			item->index = files[i];
		}
	}
}

// @retail 0x2b1ed5
void c_playlist_saved_game_file_list::v1()
{
	fill();
	((c_widget *)this)->c_widget::v9();
	playlist_list_focus_playlist(this);
}

// Only the matchmaking list restores the index saved by global_preferences_set_playlist.
// If the player can no longer see that playlist, the default focus stays in place.
// @retail 0x2b1eef
void playlist_list_focus_playlist(c_playlist_saved_game_file_list *list)
{
    if (list->includes_create_item || global_preferences_globals.current.last_playlist_selection == NONE) return;
    long index = global_preferences_globals.current.last_playlist_selection;
    s_list_item_iterator iterator;
    iterator.iterator.index = NONE;
    iterator.iterator.datum_index = NONE;
    iterator.iterator.data = list->data;
    while (list_item_iterator_next(&iterator))
    {
        s_playlist_item *item = (s_playlist_item *)iterator.item;
        if (!(bool)(((dword)((s_playlist_item_view *)item)->flags >> 1) & 1) && list->includes_hoppers && TEST_FIELD_BIT(item->variant) && item->index == index)
        {
            list->select_datum(iterator.iterator.datum_index);
            break;
        }
    }
}

// A match returns the start of the cached playlist data. Its name starts four bytes later.
// The search returns null if none of the 16 slots matches.
// @retail 0x2b221d
long *c_playlist_saved_game_file_list::find_playlist(byte type, long index)
{
	dword i;
	long *result = 0;

	for (i = 0; i < 16; i++)
	{
		if (playlists[i].type == type && playlists[i].index == index)
		{
			dword const offset = i * sizeof(s_playlist_entry);
			/* Written this way to match the original's code. */
			dword const &entry_offset = offset;

			result = (long *)((byte *)&playlists[0].unknown08 + entry_offset);
			break;
		}
	}
	return result;
}

bool game_variant_get_name(long index, word *name);

/* Matchmaking rows use the variant name. Saved rows stay blank until the cache has a name. */
// @retail 0x2b1f5f
void c_playlist_saved_game_file_list::v20(c_ui_widget *widget, long index)
{
	long datum = widget_item(widget)->datum_index;

	if (datum != NONE)
	{
		c_ui_widget *text = widget->find_child(6, 0, false);

		if (text)
		{
			s_playlist_item *item = &((s_playlist_item *)data->data)[datum & 0xffff];

			if ((bool)(((dword)((s_playlist_item_view *)item)->flags >> 1) & 1))
			{
				((c_label_widget_base *)text)->widget_text_set_from_screen(0x130001a1);
			}
			else
			{
				word *name = (word *)L"";

				if (item->variant)
				{
					word variant_label[0x10];

					if (game_variant_get_name(item->index, variant_label))
					{
						name = variant_label;
					}
				}
				else
				{
					long *playlist = find_playlist(0, item->index);

					if (playlist)
					{
						name = (word *)(playlist + 1);
					}
				}
				text->widget_get_text_buffer()->set_text(name);
			}
		}
	}
}

bool network_session_manager_is_leader(void);
void session_lobby_leave_both(bool close);
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key);
void session_lobby_reset_settings(void);
void session_lobby_initialize_game(long mode);
bool network_session_interface_set_value49a4(long value);
void window_manager_set_variant_index(long value);
void session_lobby_set_hopper(long value);
void player_slot_set_last_playlist(long index, long value);
void __stdcall saved_game_delete_and_reindex(long index);

long g_playlist_unreadable_file_index;

// Confirmation requests deletion using the stored file index, then clears it even if deletion fails.
// @retail 0x2b2310
bool __stdcall dialog_callback_delete_unreadable_playlist(long controller_index)
{
	saved_game_delete_and_reindex(g_playlist_unreadable_file_index);
	g_playlist_unreadable_file_index = NONE;
	return true;
}

/* The leader can reuse the current session for matchmaking. Other players leave and try to host.
   The global preference changes only if the session accepts the playlist. A signed-in player's
   profile records the choice even if the session rejects it. */
// @retail 0x2b2181
void playlist_list_choose_playlist(c_playlist_saved_game_file_list *list, long controller_index, long index)
{
	byte block[0x15cb8];

	if (game_variant_block_read(index, (s_game_variant_block *)block))
	{
		if (network_session_manager_is_leader() || (session_lobby_leave_both(true), network_session_manager_host_session(2, NULL, NULL)))
		{
			session_lobby_reset_settings();
			session_lobby_initialize_game(3);
			network_session_interface_set_value49a4(2);
			window_manager_set_variant_index(index);
			session_lobby_set_hopper(index);
			player_slot_set_last_playlist(controller_index, index);
			list->get_screen()->start_animation(3);
		}
	}
	else
	{
		dialog_choice_show(1, 0x7b, 4, 1 << controller_index, dialog_callback_delete_unreadable_playlist, 0, 0);
	}
}

// Only a matchmaking entry triggers an action here. Saved files and the create command are ignored.
// @retail 0x2b2149
void c_playlist_saved_game_file_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_playlist_item *datum = (s_playlist_item *)record_pool_lookup(data, *item);

		if (datum && datum->variant)
		{
			playlist_list_choose_playlist(this, (*controller)->controller_index, datum->index);
		}
	}
}

// @retail 0x230dce
c_playlist_listing_screen::c_playlist_listing_screen(long a, long b, word user_flags, long mode) :
	c_screen_with_menu(NONE, a, b, user_flags, &list),
	list(user_flags)
{
	this->mode = mode;
}

// @retail 0x230e2f deleting c_playlist_listing_screen
// @retail 0x230e83 destructor c_playlist_listing_screen

bool game_variant_get_description(long index, word *description);

/* The preview uses the focused row's index as a variant index without checking the row type.
   It looks up the name and description independently. A failed lookup leaves that text unchanged. */
// @retail 0x2b225a
void c_playlist_listing_screen::v3()
{
	long datum = list.get_focused_datum();

	if (datum != NONE)
	{
		s_playlist_item *item = (s_playlist_item *)list.list_widget_get_datum(datum);

		if (item)
		{
			long candidate = item->index;
			bool valid = candidate != NONE;
			long index = candidate;

			if (valid)
			{
				c_ui_widget *name_text = find_child(6, 3, false);
				c_ui_widget *description_text = find_child(6, 4, false);

				if (name_text)
				{
					word name[0x10];

					if (game_variant_get_name(index, name))
					{
						name_text->widget_get_text_buffer()->set_text(name);
					}
				}
				if (description_text)
				{
					word description[0x80];

					if (game_variant_get_description(index, description))
					{
						description_text->widget_get_text_buffer()->set_text(description);
					}
				}
			}
		}
	}
	c_ui_widget::v3();
}

// Channel 3 uses a different screen definition for the same matchmaking list.
// @retail 0x230c8d
c_ui_screen *__stdcall playlist_listing_screen_load_matchmaking(s_screen_parameters *parameters)
{
	long screen_id = parameters->a == 3 ? 0xed : 0xdb;
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->a, parameters->b, parameters->user_flags, 0);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = true;
	screen->list.includes_saved_files = false;
	screen->list.includes_create_item = false;
	screen->set_screen_id(screen_id);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// The playlist editor adds a create command above the saved files.
// @retail 0x230d08
c_ui_screen *__stdcall playlist_listing_screen_load_edit(s_screen_parameters *parameters)
{
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->a, parameters->b, parameters->user_flags, 1);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = false;
	screen->list.includes_saved_files = true;
	screen->list.includes_create_item = true;
	screen->set_screen_id(0xb3);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230d6b
c_ui_screen *__stdcall playlist_listing_screen_load_saved(s_screen_parameters *parameters)
{
	c_playlist_listing_screen *screen = new c_playlist_listing_screen(parameters->a, parameters->b, parameters->user_flags, 2);

	screen->is_heap_allocated = true;
	screen->list.includes_hoppers = false;
	screen->list.includes_saved_files = true;
	screen->list.includes_create_item = false;
	screen->set_screen_id(0xdc);
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x230e09
screen_load_proc c_playlist_listing_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case 0:
		result = playlist_listing_screen_load_matchmaking;
		break;
	case 1:
		result = playlist_listing_screen_load_edit;
		break;
	case 2:
		result = playlist_listing_screen_load_saved;
		break;
	default:
		result = 0;
		break;
	}
	return result;
}

// @retail 0x2b1f5a
void c_playlist_saved_game_file_list::v3()
{
	((c_widget *)this)->c_widget::v11();
}

// @retail 0x2b5575
void c_y_menu_player_selected_list::v1()
{
	((c_widget *)this)->c_widget::v9();
}

// The Y menu uses the action number to find a label even when it omits earlier actions.
// @retail 0x2b5c16
void c_y_menu_player_selected_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[20];

	table[0].item = 0;
	table[0].string_handle = 0xc0002a7;
	table[1].item = 1;
	table[1].string_handle = 0x150002b5;
	table[2].item = 2;
	table[2].string_handle = 0x160002b6;
	table[3].item = 3;
	table[3].string_handle = 0xc0002a6;
	table[4].item = 4;
	table[4].string_handle = 0xa0002a8;
	table[5].item = 5;
	table[5].string_handle = 0x90002a9;
	table[6].item = 6;
	table[6].string_handle = 0x1300042d;
	table[7].item = 7;
	table[7].string_handle = 0xd0002ac;
	table[8].item = 8;
	table[8].string_handle = 0x100002ae;
	table[9].item = 9;
	table[9].string_handle = 0x120002af;
	table[10].item = 10;
	table[10].string_handle = 0x130002b4;
	table[11].item = 11;
	table[11].string_handle = 0x150002b8;
	table[12].item = 12;
	table[12].string_handle = 0x110002ba;
	table[13].item = 13;
	table[13].string_handle = 0x160002c0;
	table[14].item = 14;
	table[14].string_handle = 0x40002c1;
	table[15].item = 15;
	table[15].string_handle = 0x60002c2;
	table[16].item = 16;
	table[16].string_handle = 0xf0002c3;
	table[17].item = 17;
	table[17].string_handle = 0x180002b9;
	table[18].item = 18;
	table[18].string_handle = 0x100002bf;
	table[19].item = 19;
	table[19].string_handle = 0x130002be;
	list_item_set_table_text(this, item, table, 0, 20);
}

bool online_is_logged_on();
bool session_lobby_set_privacy(long privacy);

// Privacy option 1 appears only while the game is connected to the online service.
// @retail 0x2b51ee
c_squad_privacy_setting_list::c_squad_privacy_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_squad_privacy_setting_list::handle_item)
{
	data = user_interface_data_new("squad privacy setting list", 3, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	if (online_is_logged_on())
	{
		list_item_add(this, 1);
	}
	list_item_add(this, 2);
	delegate_register(&item_handlers, &handler);
}

long session_lobby_get_privacy(void);

/* The menu finds the current setting by value because the middle choice can be absent. */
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
		if (((s_list_item_datum *)iterator.item)->item == privacy)
		{
			list->select_datum(iterator.iterator.datum_index);
			break;
		}
	}
}

// @retail 0x2b52d5
void c_squad_privacy_setting_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	squad_privacy_setting_list_focus_current(this);
}

/* The pause menu saves any profile already being edited before it opens this player's settings
   in the current window. */
// @retail 0x2b50d9
void c_mp_player_settings_game_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];
		s_screen_parameters parameters;

		long window;
		long channel;

		parameters.field_c = 0;
		window = v12();
		channel = v11();
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, 0);
		switch (datum->item)
		{
		case 0:
			parameters.load = mp_controller_settings_screen_load;
			break;
		case 1:
			parameters.load = voice_through_tv_screen_load_in_game;
			break;
		case 2:
			parameters.load = voice_mask_screen_load_in_game;
			break;
		case 3:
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

// @retail 0x2b5324
void c_squad_privacy_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		session_lobby_set_privacy(datum->item);
		window_manager_go_back(v11(), v12());
	}
}

// @retail 0x2b51ea
long c_squad_privacy_setting_list::get_item_count()
{
	return 3;
}

// @retail 0x2ba65f
void *c_actions_list::get_item_data()
{
	return items;
}

// @retail 0x2ba6ae
c_actions_list::c_actions_list(word user_flags) :
	c_ui_item_list(user_flags),
	mode(0),
	handler(this, (list_item_method)&c_actions_list::handle_item)
{
	data = user_interface_data_new("actions list", 3, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2ba744 deleting c_actions_list
// @retail 0x2ba762 destructor c_actions_list

// Profiles and variants share the same three labels for editing, renaming and deleting a file.
// @retail 0x2ba798
void c_actions_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_item(widget)->datum_index)
		{
		case 0:
			string_handle = 0x400019e;
			break;
		case 1:
			string_handle = 0x600019f;
			break;
		case 2:
			string_handle = 0x60001a0;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Bit 21 marks a built-in profile or variant held in memory. The menu blocks all three actions
   on these files. */
static inline bool saved_game_file_is_builtin(long file_index)
{
	return (bool)(((dword)file_index >> 21) & 1);
}

void ui_play_sound(long sound);
void game_variant_remove_custom();
void profile_edit_delete();
bool player_slot_profile_in_use(long profile_index);
bool saved_game_storage_has_free_blocks(long blocks);
long saved_game_file_type_size_in_blocks(long type);
long saved_game_file_type_from_variant(s_game_variant *variant);
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count);
void virtual_keyboard_open_for_variant(long controller, long mode, long type, word *name, long maximum_count);
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters);
bool __stdcall dialog_callback_accept(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_profile(long controller);
bool __stdcall dialog_callback_dashboard_memory_for_game_variant(long controller);

// @retail 0x2ba6a4
bool __stdcall dialog_callback_delete_game_variant(long controller)
{
	game_variant_remove_custom();
	return true;
}

// @retail 0x2ba949
bool __stdcall dialog_callback_delete_profile(long controller)
{
	profile_edit_delete();
	return true;
}

/* Trying to edit a built-in file plays the error sound for both profiles and variants. */
// @retail 0x2ba8a0
void actions_list_edit_profile(long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.profile_edit.profile_index))
	{
		ui_play_sound(2);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller, 5, 4, (long)profile_edit_screen_load_existing);
		parameters.load(&parameters);
	}
}

/* Keyboard mode 4 renames the current profile. The game first checks for enough free space
   to store a profile and offers to open the dashboard if space runs short. */
// @retail 0x2ba8e9
void actions_list_copy_profile(long controller)
{
	long profile_index = g_window_manager.profile_edit.profile_index;
	long blocks = saved_game_file_type_size_in_blocks(0);

	if (saved_game_file_is_builtin(profile_index))
	{
		ui_play_sound(2);
	}
	else if (saved_game_storage_has_free_blocks(blocks))
	{
		virtual_keyboard_open(controller, 4, g_window_manager.profile_edit.settings.name, 0x20);
	}
	else
	{
		dialog_choice_show(3, 0x4e, 4, 1 << controller, dialog_callback_dashboard_memory_for_profile, dialog_callback_accept, 0);
	}
}

/* Only an unused profile saved by the player can be deleted. The menu asks for confirmation first. */
// @retail 0x2ba953
void actions_list_delete_profile(long controller)
{
	long profile_index = g_window_manager.profile_edit.profile_index;

	if (saved_game_file_is_builtin(profile_index))
	{
		dialog_ok_show(1, 0x53, 4, 1 << controller, 0, 0);
	}
	else if (player_slot_profile_in_use(profile_index))
	{
		dialog_ok_show(1, 0x57, 4, 1 << controller, 0, 0);
	}
	else
	{
		dialog_choice_show(1, 0x70, 4, 1 << controller, dialog_callback_delete_profile, 0, 0);
	}
}

// @retail 0x2ba9ab
void actions_list_edit_game_variant(long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(2);
	}
	else
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller, 5, 4, (long)variant_editing_screen_load);
		parameters.load(&parameters);
	}
}

/* The space check uses the same size for every variant. Keyboard mode 6 saves the edited variant
   with the name the player enters. */
// @retail 0x2ba9f4
void actions_list_copy_game_variant(long controller)
{
	long blocks = saved_game_file_type_size_in_blocks(1);

	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(2);
	}
	else if (saved_game_storage_has_free_blocks(blocks))
	{
		virtual_keyboard_open_for_variant(controller, 6, saved_game_file_type_from_variant(&g_window_manager.edited_variant), (word *)g_window_manager.edited_variant.name, 0x20);
	}
	else
	{
		dialog_choice_show(3, 0x4f, 4, 1 << controller, dialog_callback_dashboard_memory_for_game_variant, dialog_callback_accept, 0);
	}
}

// @retail 0x2baa60
void actions_list_delete_game_variant(c_actions_list *list, long controller)
{
	if (saved_game_file_is_builtin(g_window_manager.edited_variant_file_index))
	{
		ui_play_sound(2);
	}
	else
	{
		dialog_choice_show_default(3, list->v12(), 1 << controller, dialog_callback_delete_game_variant, 0xb);
	}
}

// The screen starts its exit animation even if the chosen action fails or the item is missing.
// @retail 0x2ba7e3
void c_actions_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		switch ((short)*item)
		{
		case 0:
			switch (mode)
			{
			case 0:
				actions_list_edit_profile((*controller)->controller_index);
				break;
			case 1:
				actions_list_edit_game_variant((*controller)->controller_index);
				break;
			}
			break;
		case 1:
			switch (mode)
			{
			case 0:
				actions_list_copy_profile((*controller)->controller_index);
				break;
			case 1:
				actions_list_copy_game_variant((*controller)->controller_index);
				break;
			}
			break;
		case 2:
			switch (mode)
			{
			case 0:
				actions_list_delete_profile((*controller)->controller_index);
				break;
			case 1:
				actions_list_delete_game_variant(this, (*controller)->controller_index);
				break;
			}
			break;
		}
	}
	get_screen()->start_animation(3);
}

// @retail 0x2b48c2
c_mp_controller_settings_game_list::c_mp_controller_settings_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_controller_settings_game_list::handle_item)
{
	data = user_interface_data_new("mp controller settings game list", 6, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	list_item_add(this, 2);
	list_item_add(this, 3);
	list_item_add(this, 4);
	list_item_add(this, 5);
	delegate_register(&item_handlers, &handler);
}

// The pause menu labels the six controller settings in the order used to open their screens.
// @retail 0x2b49e6
void c_mp_controller_settings_game_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[6];

	table[0].item = 0;
	table[0].string_handle = 0x130003dd;
	table[1].item = 1;
	table[1].string_handle = 0xf0003de;
	table[2].item = 2;
	table[2].string_handle = 0x100003df;
	table[3].item = 3;
	table[3].string_handle = 0xb0003e0;
	table[4].item = 4;
	table[4].string_handle = 0xb0003e1;
	table[5].item = 5;
	table[5].string_handle = 0x90003e2;
	list_item_set_table_text(this, item, table, 0, 6);
}

// @retail 0x2b4b43
c_handicap_settings_edit_list::c_handicap_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_handicap_settings_edit_list::handle_item)
{
	data = user_interface_data_new("handicap settings edit list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// The row index selects the label for the handicap value sent to the session.
// @retail 0x2b4bf0
void c_handicap_settings_edit_list::v20(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case 0:
			string_handle = 0xa0003d9;
			break;
		case 1:
			string_handle = 0xa0003da;
			break;
		case 2:
			string_handle = 0xa0003db;
			break;
		case 3:
			string_handle = 0xa0003dc;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

struct s_player_slot_handicap_view
{
	byte unknown000[0x200];
	long handicap;
	byte unknown204[0xc70 - 0x204];
};

void player_slot_send_session_record(long index);

/* Handicaps run from 0 to 3. The menu sends the updated player record to the session before closing. */
// @retail 0x2b4c45
void c_handicap_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	switch ((short)*item)
	{
	case 0:
		((s_player_slot_handicap_view *)g_player_slots)[(*controller)->controller_index].handicap = 0;
		break;
	case 1:
		((s_player_slot_handicap_view *)g_player_slots)[(*controller)->controller_index].handicap = 1;
		break;
	case 2:
		((s_player_slot_handicap_view *)g_player_slots)[(*controller)->controller_index].handicap = 2;
		break;
	case 3:
		((s_player_slot_handicap_view *)g_player_slots)[(*controller)->controller_index].handicap = 3;
		break;
	}
	player_slot_send_session_record((*controller)->controller_index);
	window_manager_go_back(v11(), v12());
}

/* The pause menu opens the controller setting in the player's current window.
   Each of these screens saves the choice to the profile immediately. */
// @retail 0x2b4a4d
void c_mp_controller_settings_game_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];
		s_screen_parameters parameters;

		long window;
		long channel;

		parameters.field_c = 0;
		window = v12();
		channel = v11();
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, channel, window, 0);
		switch (datum->item)
		{
		case 0:
			parameters.load = thumbstick_settings_screen_load_in_game;
			break;
		case 1:
			parameters.load = button_settings_screen_load_in_game;
			break;
		case 2:
			parameters.load = look_sensitivity_settings_screen_load_in_game;
			break;
		case 3:
			parameters.load = invert_look_settings_screen_load_in_game;
			break;
		case 4:
			parameters.load = auto_level_settings_screen_load_in_game;
			break;
		case 5:
			parameters.load = vibration_settings_screen_load_in_game;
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

// @retail 0x2b49c8 deleting c_mp_controller_settings_game_list
// @retail 0x2324e3 destructor c_mp_controller_settings_game_list

// @retail 0x2b74c3
c_variant_editing_options_list::c_variant_editing_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_variant_editing_options_list::handle_item)
{
	data = user_interface_data_new("variant editing options list", 6, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		((s_list_item_datum *)data->data)[record_pool_allocate(data) & 0xffff].item = (short)i;
	}
	delegate_register(&item_handlers, &handler);
}

// The six category labels stay the same even when the game type changes which settings they open.
// @retail 0x2b7581
void c_variant_editing_options_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[6];

	table[0].item = 0;
	table[0].string_handle = 0xd000434;
	table[1].item = 1;
	table[1].string_handle = 0xe000430;
	table[2].item = 2;
	table[2].string_handle = 0xc000435;
	table[3].item = 3;
	table[3].string_handle = 0x1100042e;
	table[4].item = 4;
	table[4].string_handle = 0xf000433;
	table[5].item = 5;
	table[5].string_handle = 0x11000436;
	list_item_set_table_text(this, item, table, 0, 6);
}

void __stdcall variant_category_screen_open(long type, long a, long b, word user_flags);

/* Options 0, 2 and 3 need a category for the variant's game type. Without a matching category,
   the menu stays open. The other three options use the same categories for all game types. */
// @retail 0x2b75e8
void c_variant_editing_options_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		long type = NONE;

		switch (datum->item)
		{
		case 0:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case 1:
				type = 0;
				break;
			case 2:
				type = 1;
				break;
			case 3:
				type = 2;
				break;
			case 4:
				type = 3;
				break;
			case 7:
				type = 6;
				break;
			case 8:
				type = 7;
				break;
			case 9:
				type = 8;
				break;
			default:
				break;
			}
			break;
		case 1:
			type = 9;
			break;
		case 2:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case 1:
				type = 0x1f;
				break;
			case 2:
				type = 0x20;
				break;
			case 3:
				type = 0x21;
				break;
			case 4:
				type = 0x22;
				break;
			case 7:
				type = 0x25;
				break;
			case 8:
				type = 0x26;
				break;
			case 9:
				type = 0x27;
				break;
			default:
				break;
			}
			break;
		case 3:
			switch (g_window_manager.edited_variant.engine_type)
			{
			case 1:
				type = 0xd;
				break;
			case 2:
				type = 0xe;
				break;
			case 3:
				type = 0xf;
				break;
			case 4:
				type = 0x10;
				break;
			case 7:
				type = 0x13;
				break;
			case 8:
				type = 0x14;
				break;
			case 9:
				type = 0x15;
				break;
			default:
				break;
			}
			break;
		case 4:
			type = 0xb;
			break;
		case 5:
			type = 0xc;
			break;
		default:
			break;
		}
		if (type != NONE)
			variant_category_screen_open(type, 5, 4, 1 << (*controller)->controller_index);
	}
}

// @retail 0x2b7563 deleting c_variant_editing_options_list

// @retail 0x2b7900
c_player_profile_edit_list::c_player_profile_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_player_profile_edit_list::handle_item)
{
	data = user_interface_data_new("player profile edit list", 6, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// The profile editor uses the row index to label each of its six settings screens.
// @retail 0x2b7990
void c_player_profile_edit_list::v20(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case 0:
			string_handle = 0x130002ef;
			break;
		case 1:
			string_handle = 0x130002f0;
			break;
		case 2:
			string_handle = 0xc000302;
			break;
		case 3:
			string_handle = 0xd000301;
			break;
		case 4:
			string_handle = 0x120002f2;
			break;
		case 5:
			string_handle = 0x120002f1;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

c_ui_screen *window_manager_open_channel_5_screen(short user_flags, long load);

/* Controller and multiplayer settings open on channel 5. Voice and subtitle options keep
   the current window on channel 3. The online visibility option always uses the shared window. */
// @retail 0x2b79f9
void c_player_profile_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	if (record_pool_lookup(data, *item))
	{
		s_screen_parameters parameters;
		long window;

		switch ((short)*item)
		{
		case 0:
			window_manager_open_channel_5_screen(1 << (*controller)->controller_index, (long)controller_settings_screen_load);
			break;
		case 1:
			window_manager_open_channel_5_screen(1 << (*controller)->controller_index, (long)multiplayer_settings_screen_load);
			break;
		case 2:
			parameters.field_c = 0;
			window = v12();
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, window, (long)voice_through_tv_screen_load);
			parameters.load(&parameters);
			break;
		case 3:
			parameters.field_c = 0;
			window = v12();
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, window, (long)voice_mask_screen_load);
			parameters.load(&parameters);
			break;
		case 4:
			parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_appear_offline_screen_load);
			parameters.load(&parameters);
			break;
		case 5:
			parameters.field_c = 0;
			window = v12();
			screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, window, (long)subtitle_setting_screen_load);
			parameters.load(&parameters);
			break;
		}
	}
}

bool session_network_is_xbox_live(void);

// The option to invite friends to the game appears only in an online session.
// @retail 0x2b298d
c_friends_options_list::c_friends_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	name(0),
	entries(0),
	entry_count(0),
	source(0),
	handler(this, (list_item_method)&c_friends_options_list::handle_item)
{
	bool online = session_network_is_xbox_live();

	data = user_interface_data_new("friends options list", 6, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	if (online)
	{
		list_item_add(this, 2);
	}
	list_item_add(this, 3);
	list_item_add(this, 4);
	list_item_add(this, 5);
	delegate_register(&item_handlers, &handler);
}

// The option number keeps each label with its action when the menu omits game invitations.
// @retail 0x2b2ad9
void c_friends_options_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[6];

	table[0].item = 0;
	table[0].string_handle = 0x1600029e;
	table[1].item = 1;
	table[1].string_handle = 0x180002a0;
	table[2].item = 2;
	table[2].string_handle = 0x170002a1;
	table[3].item = 3;
	table[3].string_handle = 0xc000302;
	table[4].item = 4;
	table[4].string_handle = 0xd000301;
	table[5].item = 5;
	table[5].string_handle = 0x120002f2;
	list_item_set_table_text(this, item, table, 0, 6);
}

// @retail 0x2b2abb deleting c_friends_options_list

bool player_slot_is_guest(long index);
bool player_slot_can_use_voice(long index);

// Guests see only controller settings. For other players, voice permission adds both voice
// options and an online sign-in adds the option to appear offline.
// @retail 0x2b4f5c
c_mp_player_settings_game_list::c_mp_player_settings_game_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_player_settings_game_list::handle_item)
{
	data = user_interface_data_new("mp player settings game list", 4, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	if (!player_slot_is_guest(get_controller_index()))
	{
		if (player_slot_can_use_voice(get_controller_index()))
		{
			list_item_add(this, 1);
			list_item_add(this, 2);
		}
		if (online_is_logged_on())
		{
			list_item_add(this, 3);
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b508c
void c_mp_player_settings_game_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[4];

	table[0].item = 0;
	table[0].string_handle = 0x130002ef;
	table[1].item = 1;
	table[1].string_handle = 0xc000302;
	table[2].item = 2;
	table[2].string_handle = 0xd000301;
	table[3].item = 3;
	table[3].string_handle = 0x120002f2;
	list_item_set_table_text(this, item, table, 0, 4);
}

void player_slot_refresh_clan(long index);

/* The rank comes from the clan membership record returned by player_slot_get_online_status. */
struct s_clan_membership
{
	byte unknown00[0x1c];
	long rank;
	byte unknown20[0x94 - 0x20];
};

// Rank 1 or higher lets the player invite someone by name or message the clan.
// A game invitation also requires an online session. The menu always offers to leave the clan.
// @retail 0x2b233d
c_clan_options_list::c_clan_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	name(0),
	entries(0),
	entry_count(0),
	source(0),
	handler(this, (list_item_method)&c_clan_options_list::handle_item)
{
	long controller = get_controller_index();
	bool online = session_network_is_xbox_live();
	s_clan_membership membership;

	data = user_interface_data_new("clan options list", 4, 4);
	record_pool_activate(data);
	if (player_slot_get_online_status(controller, (s_player_slot_blockb82 *)&membership))
	{
		// Written this way to match the original's code.
		bool member = membership.rank >= 1;
		bool ranked = membership.rank >= 1;

		bool online_member = online && membership.rank >= 1;
		if (member)
		{
			list_item_add(this, 0);
		}
		if (ranked)
		{
			list_item_add(this, 1);
		}
		if (online_member)
		{
			list_item_add(this, 2);
		}
	}
	list_item_add(this, 3);
	delegate_register(&item_handlers, &handler);
	player_slot_refresh_clan(get_controller_index());
}

// @retail 0x2b24b2
void c_clan_options_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[4];

	table[0].item = 0;
	table[0].string_handle = 0x180002a2;
	table[1].item = 1;
	table[1].string_handle = 0x1a0002a3;
	table[2].item = 2;
	table[2].string_handle = 0x190002a4;
	table[3].item = 3;
	table[3].string_handle = 0xa0002a5;
	list_item_set_table_text(this, item, table, 0, 4);
}

// @retail 0x2b2494 deleting c_clan_options_list

// The last field, type, holds the clan's member count at offset 0x69e.
#pragma pack(push, 2)
struct s_player_identity
{
	unsigned __int64 id;
	byte data[0x69e - 8];
	dword type;
};
#pragma pack(pop)

bool player_slot_get_identity(long index, s_player_identity *identity);
bool online_squad_can_form(long controller_index);
class c_online_task_screen;
struct _XUID;
bool clan_user_is_only_leader(long index, _XUID const *xuid);
bool session_party_has_xuid(_XUID const *xuid);
void player_slot_get_online_user(long player, dword *out);
long online_team_member_remove(long controller_index, _XUID const *team, _XUID const *member);
long online_team_delete(_XUID const *team, long controller_index);
void online_task_screen_open(long controller_index, long task_index, long callback, long value, long context);
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type3(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type4(s_screen_parameters *parameters);

/* Both the friends and clan lists copy the full 12-byte recipient record into the message. */
#pragma pack(push, 4)
struct s_message_recipient
{
	unsigned __int64 xuid;
	long unknown8;
};

struct s_online_member
{
	byte unknown00[4];
	s_message_recipient recipient;
	byte unknown10[0x10];
	dword flags;
};
#pragma pack(pop)

/* The message screen uses the caller's recipient array. The opener selects the title
   for a message to friends (1) or clan members (2). */
struct s_message_send_screen_view
{
	byte unknown000[0xa24];
	s_message_recipient *recipients;
	long recipient_count;
	byte unknowna2c[0xa50 - 0xa2c];
	long opener;
};

/* The game deletes the clan when its last member leaves. */
// @retail 0x2b278e
bool __stdcall dialog_callback_leave_clan(long controller_index)
{
	dword user[0x1c];
	s_player_identity identity;

	player_slot_get_online_user(controller_index, user);
	if (player_slot_get_identity(controller_index, &identity))
	{
		long task_index;

		if (identity.type > 1)
		{
			task_index = online_team_member_remove(controller_index, (_XUID const *)&identity, (_XUID const *)user);
		}
		else
		{
			task_index = online_team_delete((_XUID const *)&identity, controller_index);
		}
		if (task_index != NONE)
		{
			online_task_screen_open(controller_index, task_index, (long)online_task_screen_end_clan_change, 0, 0);
		}
	}
	return true;
}

/* Option 0 invites a player by name. Options 1 and 2 send messages and game invitations.
   Option 3 asks to leave the clan. A sole leader can leave only as the last member. */
// @retail 0x2b24ff
void c_clan_options_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{

		switch (datum->item)
		{
		case 0:
			if (name)
			{
				name[0] = 0;
				virtual_keyboard_open((*controller)->controller_index, 0xd, name, 0x10);
			}
			break;
		case 2:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.field_c = 0;
			if (source && source->actual_count > 0)
			{
				if (!online_squad_can_form((*controller)->controller_index))
				{
					break;
				}
				count = 0;
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				while (count < entry_count)
				{
					s_online_member *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_online_member *)iterator.item;

					// Bits 10 and 11 mark pending clan invitations.
					// Game invites go only to online members outside the squad.
					if (member->recipient.xuid && !session_party_has_xuid((_XUID const *)&member->recipient.xuid) && !(member->flags & 0xc00) && (member->flags & 1))
					{
						s_message_recipient *recipient = &((s_message_recipient *)entries)[count];
						++count;
						*recipient = member->recipient;
					}
				}
				if (count > 0)
				{
					s_message_send_screen_view *screen;

					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_message_send_screen_load_type3);
					screen = (s_message_send_screen_view *)parameters.load(&parameters);
					if (screen)
					{
						s_message_recipient *recipients = (s_message_recipient *)entries;

						screen->opener = 2;
						screen->recipients = recipients;
						screen->recipient_count = count;
					}
					break;
				}
			}
			ui_play_sound(2);
			break;
		}
		case 1:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.field_c = 0;
			if (source && source->actual_count > 0)
			{
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				while (count < entry_count)
				{
					s_online_member *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_online_member *)iterator.item;

					if (member->recipient.xuid && !(member->flags & 0xc00))
					{
						s_message_recipient *recipient = &((s_message_recipient *)entries)[count];
						++count;
						*recipient = member->recipient;
					}
				}
				if (count > 0)
				{
					s_message_send_screen_view *screen;

					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_message_send_screen_load_type4);
					screen = (s_message_send_screen_view *)parameters.load(&parameters);
					if (screen)
					{
						s_message_recipient *recipients = (s_message_recipient *)entries;

						screen->opener = 2;
						screen->recipients = recipients;
						screen->recipient_count = count;
					}
					break;
				}
			}
			ui_play_sound(2);
			break;
		}
		case 3:
		{
			long controller_index = (*controller)->controller_index;
			s_player_identity identity;

			if (player_slot_get_identity(controller_index, &identity))
			{
				bool member = clan_user_is_only_leader(controller_index, (_XUID const *)&identity);

				if (identity.type != 1 && member)
				{
					dialog_ok_show(v11(), 0x96, v12(), 1 << (*controller)->controller_index, 0, 0);
				}
				else
				{
					dialog_choice_show_default(v11(), v12(), 1 << (*controller)->controller_index, dialog_callback_leave_clan, 0x7a);
				}
			}
			break;
		}
		}
	}
	get_screen()->start_animation(3);
}

struct s_name_request;
void __stdcall window_manager_set_target_player(s_name_request *request, long flag);

// The friends menu accepts a gamertag for a new friend request and offers group messages,
// game invitations, voice settings and the option to appear offline.
// @retail 0x2b2b40
void c_friends_options_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		switch (datum->item)
		{
		case 0:
			if (name)
			{
				window_manager_set_target_player(0, 1);
				name[0] = 0;
				virtual_keyboard_open((*controller)->controller_index, 0xc, name, 0x10);
			}
			break;
		case 2:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.field_c = 0;
			if (source && source->actual_count > 0)
			{
				if (!online_squad_can_form((*controller)->controller_index))
				{
					break;
				}
				iterator.iterator.data = source;
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				while (count < entry_count)
				{
					s_online_member *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_online_member *)iterator.item;
					// Both group actions skip open friend requests (bits 4 and 5).
					// Game invites go only to online friends outside the squad.
					if (member->recipient.xuid && !session_party_has_xuid((_XUID const *)&member->recipient.xuid) && !(member->flags & 0x30) && (member->flags & 1))
					{
						s_message_recipient *recipient = &((s_message_recipient *)entries)[count];
						++count;
						*recipient = member->recipient;
					}
				}
				if (count > 0)
				{
					s_message_send_screen_view *screen;

					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_message_send_screen_load_type3);
					screen = (s_message_send_screen_view *)parameters.load(&parameters);
					if (screen)
					{
						s_message_recipient *recipients = (s_message_recipient *)entries;

						screen->opener = 1;
						screen->recipients = recipients;
						screen->recipient_count = count;
					}
				}
				else
				{
					ui_play_sound(2);
				}
			}
			else
			{
				ui_play_sound(2);
			}
			break;
		}
		case 1:
		{
			s_screen_parameters parameters;
			s_list_item_iterator iterator;
			long count;
			parameters.field_c = 0;
			if (source && source->actual_count > 0)
			{
				iterator.iterator.index = NONE;
				iterator.iterator.datum_index = NONE;
				count = 0;
				iterator.iterator.data = source;
				while (count < entry_count)
				{
					s_online_member *member;

					if (!list_item_iterator_next(&iterator))
					{
						break;
					}
					member = (s_online_member *)iterator.item;
					if (member->recipient.xuid && !(member->flags & 0x30))
					{
						s_message_recipient *recipient = &((s_message_recipient *)entries)[count];
						++count;
						*recipient = member->recipient;
					}
				}
				if (count > 0)
				{
					s_message_send_screen_view *screen;

					screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_message_send_screen_load_type4);
					screen = (s_message_send_screen_view *)parameters.load(&parameters);
					if (screen)
					{
						s_message_recipient *recipients = (s_message_recipient *)entries;

						screen->opener = 1;
						screen->recipients = recipients;
						screen->recipient_count = count;
					}
				}
			}
			else
			{
				ui_play_sound(2);
			}
			break;
		}
		case 3:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&screen_parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)voice_through_tv_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		case 4:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&screen_parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)voice_mask_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		case 5:
		{
			s_screen_parameters screen_parameters;

			screen_parameters.field_c = 0;
			screen_parameters_initialize((s_message *)&screen_parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)xbox_live_appear_offline_screen_load);
			screen_parameters.load(&screen_parameters);
			break;
		}
		}
	}
	get_screen()->start_animation(3);
}

struct s_network_session_interface_view
{
	byte unknown00[0x48];
	dword flags;
};

byte *network_session_interface_get_data_4db0(void);
word game_engine_get_selectable_teams(void);

// Bit 0 enables the teams allowed by the game rules. Bit 5 adds a separate choice
// to play without a team, represented by -1.
// @retail 0x2b4ce1
c_mp_change_teams_list::c_mp_change_teams_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_mp_change_teams_list::handle_item)
{
	s_network_session_interface_view *session = (s_network_session_interface_view *)network_session_interface_get_data_4db0();

	data = user_interface_data_new("mp change teams list", 9, 4);
	record_pool_activate(data);
	if (session->flags & 1)
	{
		dword teams = game_engine_get_selectable_teams();
		for (long team = 0; team < 8; team++)
		{
			if (teams & (1 << team))
			{
				long datum = record_pool_allocate(data);
				if (datum != NONE)
				{
					((s_list_item_datum *)data->data)[datum & 0xffff].item = (short)team;
				}
			}
		}
	}
	if (TEST_FIELD_BIT((session->flags >> 5) & 1))
	{
		long datum = record_pool_allocate(data);
		if (datum != NONE)
		{
			((s_list_item_datum *)data->data)[datum & 0xffff].item = NONE;
		}
	}
	delegate_register(&item_handlers, &handler);
}

// Each row uses its team number for the label, with a separate label for no team (-1).
// @retail 0x2b4dcd
void c_mp_change_teams_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[9];

	table[0].item = 0;
	table[0].string_handle = 0x30001be;
	table[1].item = 1;
	table[1].string_handle = 0x40001bf;
	table[2].item = 2;
	table[2].string_handle = 0x50001c0;
	table[3].item = 3;
	table[3].string_handle = 0x60001c1;
	table[4].item = 4;
	table[4].string_handle = 0x60001c2;
	table[5].item = 5;
	table[5].string_handle = 0x60001c3;
	table[6].item = 6;
	table[6].string_handle = 0x50001c4;
	table[7].item = 7;
	table[7].string_handle = 0x40001c5;
	table[8].item = NONE;
	table[8].string_handle = 0x90001c6;
	list_item_set_table_text(this, item, table, 0, 9);
}

long session_party_find_controller_player(long value);
byte *session_party_get_player_properties(long player_index);

struct s_player_slot_team_view
{
	byte unknown000[0x1fc];
	long team;
	byte unknown200[0xc70 - 0x200];
};

/* The menu compares the choice with the player's team in the session.
   It sends a new player record only if the team changes. */
// @retail 0x2b4e5a
void c_mp_change_teams_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];
		long player_index = session_party_find_controller_player((*controller)->controller_index);

		if (player_index != NONE)
		{
			byte *player = session_party_get_player_properties(player_index);
			short team = (char)player[0x7c];

			if (team != datum->item)
			{
				((s_player_slot_team_view *)g_player_slots)[(*controller)->controller_index].team = datum->item;
				player_slot_send_session_record((*controller)->controller_index);
			}
		}
	}
	get_screen()->start_animation(3);
}

// @retail 0x2b1d6e
void c_profile_variant_menu::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		switch ((short)widget_item(widget)->datum_index)
		{
		case 0:
			text->widget_text_set_from_screen(0x17000196);
			break;
		case 1:
			text->widget_text_set_from_screen(0x10000197);
			break;
		}
	}
}

// @retail 0x2b52e4
void c_squad_privacy_setting_list::v20(c_ui_widget *widget, long index)
{
	s_list_item_text table[3];

	table[0].item = 0;
	table[0].string_handle = 0x4000201;
	table[1].item = 1;
	table[1].string_handle = 0xf000202;
	table[2].item = 2;
	table[2].string_handle = 0x6000203;
	list_item_set_table_text(this, widget, table, 0, 3);
}

/* The choice number goes to the callback. The string handle supplies the visible label. */
struct s_multiple_choice_item
{
	short salt;
	short item;
	long string_handle;
};

// @retail 0x2b8ccf
void c_multiple_choice_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(((s_multiple_choice_item *)data->data)[widget_item(widget)->datum_index & 0xffff].string_handle);
	}
}

// @retail 0x2b1613
void c_campaign_options_list::v20(c_ui_widget *widget, long index)
{
	s_list_item_text table[5];

	table[0].item = 0;
	table[0].string_handle = 0x14000425;
	table[1].item = 1;
	table[1].string_handle = 0x15000426;
	table[2].item = 2;
	table[2].string_handle = 0x15000427;
	table[3].item = 3;
	table[3].string_handle = 0x4000424;
	table[4].item = 4;
	table[4].string_handle = 0x4000423;
	list_item_set_table_text(this, widget, table, 0, 5);
}

byte *session_party_get_player_properties(long player_index);

struct s_squad_leader_datum
{
	short salt;
	short unknown02;
	long player_index;
};

/* The name disappears if the candidate leaves the squad while the menu is open. */
// @retail 0x2b83db
void c_potential_squad_leader_player_list::v20(c_ui_widget *widget, long index)
{
	c_ui_widget *text = widget->find_child(6, 0, false);

	if (text && widget_item(widget)->datum_index != NONE)
	{
		s_squad_leader_datum *datum = &((s_squad_leader_datum *)data->data)[widget_item(widget)->datum_index & 0xffff];

		if (session_party_has_player(datum->player_index))
		{
			word *name = (word *)session_party_get_player_properties(datum->player_index);

			text->widget_get_text_buffer()->set_text(name);
		}
		else
		{
			text->widget_get_text_buffer()->set_text((word *)L"");
		}
	}
}

void online_message_open_composer(long controller_index, long type);
void live_feedback_open_for_player(long controller_index);
void online_player_send_game_invite(long controller_index);
void online_friend_request_accept(long controller_index);
void online_friend_request_decline(long controller_index);
void online_friend_request_cancel(long controller_index);
void online_friend_prompt_removal(long controller_index);
void __stdcall clan_member_change_rank(long controller, long privilege);
void __stdcall online_friend_join_selected(long user_index);
long session_party_find_xuid(_XUID const *xuid);
bool session_party_transfer_leadership(long player_index);
bool session_party_boot_player(long player_index);
void online_mutelist_add(long controller_index, const _XUID *xuid);
void online_mutelist_remove(long controller_index, const _XUID *xuid);

/* A user record (type 1) and a friend record (type 2) both start with the player's ID. */
struct s_player_selection_xuid
{
	dword data[3];
};

struct s_player_selection
{
	long type;
	union
	{
		s_player_selection_xuid user_xuid;
		s_player_selection_xuid friend_xuid;
	};
	byte unknown10[0x78 - 0x10];
};

static inline _XUID const *player_selection_get_xuid(s_player_selection *selection)
{
	_XUID const *result = 0;

	switch (selection->type)
	{
	case 1:
		result = (_XUID const *)&selection->user_xuid;
		break;
	case 2:
		result = (_XUID const *)&selection->friend_xuid;
		break;
	}
	return result;
}

/* The menu copies 12 bytes from the selected record into a 16-byte buffer and zeros the rest. */
struct s_player_xuid_16
{
	unsigned __int64 id;
	dword flags;
	dword unknown0c;
};

struct s_player_selected_screen_view
{
	byte unknown0000[0x10e8];
	long mode;
};

// A rank of -1 requests removal from the clan.
// @retail 0x2b5f9b
bool __stdcall dialog_callback_remove_clan_member(long controller_index)
{
	clan_member_change_rank(controller_index, NONE);
	return true;
}

// @retail 0x2b5eeb
bool __stdcall dialog_callback_join_selected_player(long controller_index)
{
	online_friend_join_selected(controller_index);
	return true;
}

// @retail 0x2b5ecb
void y_menu_player_show_message(c_ui_widget *list, s_controller_reference **controller)
{
	xbox_live_message_display_screen_open(1 << (*controller)->controller_index, ((s_player_selected_screen_view *)list->parent)->mode);
}

// Joining another player during a campaign requires confirmation before leaving the game.
// @retail 0x2b5ef9
void y_menu_player_join_game(s_controller_reference **controller)
{
	if (g_current_game_options->state == 1)
	{
		dialog_choice_show(1, 9, 4, 1 << (*controller)->controller_index, dialog_callback_join_selected_player, 0, 0);
	}
	else
	{
		online_friend_join_selected((*controller)->controller_index);
	}
}

// Action 6 requests a transfer of squad leadership to the selected player. The menu closes
// even if the player has already left.
// @retail 0x2b5f2e
void y_menu_player_kick(bool *close)
{
	s_player_selection selection;

	_XUID const *xuid;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	xuid = player_selection_get_xuid(&selection);
	if (xuid && session_party_has_xuid(xuid))
	{
		session_party_transfer_leadership(session_party_find_xuid(xuid));
	}
	*close = true;
}

// @retail 0x2b5f6a
void y_menu_player_open_feedback(s_controller_reference **controller, bool *close)
{
	live_feedback_open_for_player((*controller)->controller_index);
	*close = false;
}

// The invitation opens in the message editor only if the squad can accept players.
// @retail 0x2b5f7e
void y_menu_player_send_squad_invite(s_controller_reference **controller)
{
	if (online_squad_can_form((*controller)->controller_index))
	{
		online_message_open_composer((*controller)->controller_index, 3);
	}
}

// @retail 0x2b5fab
void y_menu_player_remove_from_clan(s_controller_reference **controller)
{
	dialog_choice_show(3, 0x2f, 4, 1 << (*controller)->controller_index, dialog_callback_remove_clan_member, 0, 0);
}

// The menu mutes the selected user or friend on the controller that chose the action.
// @retail 0x2b5fcb
void __stdcall y_menu_player_mute(s_controller_reference **controller, bool *close)
{
	s_player_selection selection;
	s_player_xuid_16 xuid = { 0 };

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	switch (selection.type)
	{
	case 1:
		*(s_player_selection_xuid *)&xuid = selection.user_xuid;
		break;
	case 2:
		*(s_player_selection_xuid *)&xuid = selection.friend_xuid;
		break;
	default:
		__assume(0);
	}
	online_mutelist_add((*controller)->controller_index, (_XUID const *)&xuid);
	*close = true;
}

// Both record types store the ID at the same offset, so either can be read through user_xuid.
// @retail 0x2b6021
void __stdcall y_menu_player_unmute(s_controller_reference **controller, bool *close)
{
	s_player_selection selection;
	s_player_xuid_16 xuid = { 0 };

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	*(s_player_selection_xuid *)&xuid = selection.user_xuid;
	online_mutelist_remove((*controller)->controller_index, (_XUID const *)&xuid);
	*close = true;
}

// Action 16 asks to remove the player's machine from the session after confirmation.
// A failed request plays the error sound. Nothing happens if the player has already left.
// @retail 0x2b609b
bool __stdcall dialog_callback_ban_selected_player(long controller_index)
{
	s_player_selection selection;

	_XUID const *xuid;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	xuid = player_selection_get_xuid(&selection);
	if (xuid && session_party_has_xuid(xuid) && !session_party_boot_player(session_party_find_xuid(xuid)))
	{
		ui_play_sound(2);
	}
	return true;
}

// @retail 0x2b60e3
void y_menu_player_ban(s_controller_reference **controller)
{
	dialog_choice_show(3, 0x97, 4, 1 << (*controller)->controller_index, dialog_callback_ban_selected_player, 0, 0);
}

// @retail 0x2b54f4
c_y_menu_player_selected_list::c_y_menu_player_selected_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_y_menu_player_selected_list::handle_item),
	mode(0),
	has_built_actions(false)
{
	data = user_interface_data_new("Y-menu player selected list", 0x14, 4);
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

/* The action numbers come from y_menu_player_update_actions. The player menu stays open
   under the feedback dialog. The other actions start its exit animation. */
// @retail 0x2b5d3b
void c_y_menu_player_selected_list::handle_item(s_controller_reference **controller, long *item)
{
	bool close = true;

	if (*item != NONE)
	{
		s_list_item_datum *datum = &((s_list_item_datum *)data->data)[*item & 0xffff];

		switch (datum->item)
		{
		case 0:
			y_menu_player_show_message(this, controller);
			break;
		case 1:
			online_friend_request_accept((*controller)->controller_index);
			break;
		case 2:
			online_friend_request_decline((*controller)->controller_index);
			break;
		case 3:
			online_message_open_composer((*controller)->controller_index, 4);
			break;
		case 4:
			y_menu_player_join_game(controller);
			break;
		case 5:
			y_menu_player_join_game(controller);
			break;
		case 6:
			y_menu_player_kick(&close);
			break;
		case 7:
			y_menu_player_open_feedback(controller, &close);
			break;
		case 8:
			y_menu_player_send_squad_invite(controller);
			break;
		case 9:
			online_player_send_game_invite((*controller)->controller_index);
			break;
		case 10:
			online_message_open_composer((*controller)->controller_index, 1);
			break;
		case 11:
			online_friend_request_cancel((*controller)->controller_index);
			break;
		case 12:
			online_message_open_composer((*controller)->controller_index, 2);
			break;
		case 13:
			clan_member_privileges_screen_open(controller);
			break;
		case 14:
			y_menu_player_mute(controller, &close);
			break;
		case 15:
			y_menu_player_unmute(controller, &close);
			break;
		case 16:
			y_menu_player_ban(controller);
			break;
		case 17:
			online_friend_prompt_removal((*controller)->controller_index);
			break;
		case 18:
			y_menu_player_remove_from_clan(controller);
			break;
		// A rank of -1 also cancels an outstanding clan invitation.
		case 19:
			clan_member_change_rank((*controller)->controller_index, NONE);
			break;
		default:
			__assume(0);
		}
	}
	if (close)
	{
		get_screen()->start_animation(3);
	}
}

void qos_release(long handle);
long online_get_nat_type(void);
void session_record_connection_probe(const byte *data, long value);

extern long g_online_logon_qos_probe;

/* The session uses the sign-in probe to update its bandwidth estimate and record the NAT type.
   The probe is released even when it has no result. */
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

/* The focused record holds the option number after its salt. A missing record gives -1. */
// @retail 0x2b18b7
short list_options_focused_option(c_ui_item_list *list)
{
	long datum_index = list->get_focused_datum();
	short *datum = (short *)record_pool_lookup(list->data, datum_index);
	short result;

	if (datum)
	{
		result = datum[1];
	}
	else
	{
		result = NONE;
	}
	return result;
}

/* The description follows the focused option. Both campaign sign-in entries use the same description. */
// @retail 0x2b18d5
void c_campaign_options_dialog::v3()
{
	short item = list_options_focused_option(&list);
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 2, false);
	long string_handle;

	switch (item)
	{
	case 0:
		string_handle = 0x10000779;
		break;
	case 1:
		string_handle = 0x1100077a;
		break;
	case 2:
		string_handle = 0x900077b;
		break;
	case 3:
		string_handle = 0x900077c;
		break;
	case 4:
		string_handle = 0x900077b;
		break;
	default:
		string_handle = NONE;
		break;
	}
	if (text && string_handle != NONE)
	{
		text->widget_text_set_from_screen(string_handle);
	}
	c_ui_widget::v3();
}

// @retail 0x2b19bd destructor c_profile_select_list

struct s_model_widget_names_view
{
    byte unknown00[12];
    long count;
    char (*names)[32];
};
struct s_object_slot_view
{
    short salt;
    byte flags;
    byte type;
    long unused;
    byte *object;
};
struct s_scenario_name_table;
short scenario_find_object_name(char const *name, s_scenario_name_table *table);
long object_from_scenario_name(short index);
bool unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set);
bool object_change_color_store(long object_index, long index, point3f const *point);

// The preview finds each biped by its scenario name and copies the player's emblem to it.
// @retail 0x2b102f
void model_widget_set_emblem(c_ui_model_view *widget, dword const *value)
{
    s_scenario_name_table *table = (s_scenario_name_table *)g_scenario;
    for (long i = 0; i < ((s_model_widget_names_view *)widget->definition)->count; ++i)
    {
        char const *name = ((s_model_widget_names_view *)widget->definition)->names[i];
        if (name[0])
        {
            short index = scenario_find_object_name(name, table);
            if (index != NONE)
            {
                long object_index = object_from_scenario_name(index);
                if (object_index != NONE)
                {
                    s_object_slot_view *header = &((s_object_slot_view *)g_object_headers->data)[object_index & 0xffff];
                    if (header->type == 0)
                        *(dword *)(header->object + 0x24) = *value;
                }
            }
        }
    }
}

// Only bipeds (object type 0) in the preview take the requested animation mode.
// @retail 0x2b0eeb
void model_widget_play_animation(c_ui_model_view *widget, long mode)
{
    s_model_widget_names_view *definition = (s_model_widget_names_view *)widget->definition;
    if (definition && definition->count > 0)
    {
        s_scenario_name_table *table = (s_scenario_name_table *)g_scenario;
        for (long i = 0; i < definition->count; ++i)
        {
            char const *name = definition->names[i];
            if (name[0])
            {
                short index = scenario_find_object_name(name, table);
                if (index != NONE)
                {
                    long object_index = object_from_scenario_name(index);
                    if (object_index != NONE && ((s_object_slot_view *)g_object_headers->data)[object_index & 0xffff].type == 0)
                        unit_animation_set_mode(object_index, 0.0f, 2, mode, 0x7000101);
                }
            }
            /* Written this way to match the original's code. */
            definition = (s_model_widget_names_view *)widget->definition;
        }
    }
}

// Each named biped that has this color slot takes the new tint as both its base and current color.
// @retail 0x2b0f76
void model_widget_set_tint_color(c_ui_model_view *widget, long index, point3f const *point)
{
    for (long i = 0; i < ((s_model_widget_names_view *)widget->definition)->count; ++i)
    {
        char const *name = ((s_model_widget_names_view *)widget->definition)->names[i];
        if (name[0])
        {
            short named_index = scenario_find_object_name(name, (s_scenario_name_table *)g_scenario);
            if (named_index != NONE)
            {
                long object_index = object_from_scenario_name(named_index);
                if (object_index != NONE && ((s_object_slot_view *)g_object_headers->data)[object_index & 0xffff].type == 0)
                {
                    object_change_color_store(object_index, index, point);
                    long tag = *(long *)((s_object_slot_view *)g_object_headers->data)[object_index & 0xffff].object;
                    *(dword *)(g_tag_instances[tag & 0xffff].bytes + 0x1c) |= 1;
                }
            }
        }
    }
}

#include "online_tasks.h"
long qos_service_lookup();
bool qos_is_complete(long handle);
void dialog_show_online_logon_error(long error, bool keep);

// Sign-in starts the connection probe on success. The caller waits while this returns true and
// completion is false. A finished probe sets completion and releases its handle.
// @retail 0x2bb04e
bool online_logon_update_qos_probe(long task_index, bool *completion)
{
    bool result = false;
    *completion = false;
    if (g_online_logon_qos_probe != NONE)
    {
        result = true;
        bool found = qos_is_complete(g_online_logon_qos_probe);
        // Written this way to match the original's code.
        bool const &kept = found;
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
                if (status != 0)
                {
                    if (status == 1)
                    {
                        g_online_logon_qos_probe = qos_service_lookup();
                        result = true;
                    }
                    else if (type == 1)
                        dialog_show_online_logon_error(status, true);
                }
                else if (!(task->flags & 4) && (type == 0 || type == 1))
                    result = true;
            }
        }
    }
    if (!result || *completion)
        online_logon_finish_qos_probe();
    return result;
}

bool session_lobby_is_starting();
long session_party_machine_count();
bool session_lobby_interrupt_countdown(long controller, long value);
void __stdcall online_friend_join_game(XONLINE_FRIEND *friend_, long controller_index, long mode);

// A successful transfer interrupts the lobby countdown. When joining a friend, the game tries
// the first remote player if the chosen successor cannot take over. It still tries to join the friend
// if both transfers fail.
// @retail 0x2b8497
void c_potential_squad_leader_player_list::handle_item(s_controller_reference **controller, long *item)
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
        if (session_lobby_is_starting())
        {
            session_party_machine_count();
            session_lobby_interrupt_countdown((*controller)->controller_index, 10);
        }
    }
finish:
    if (should_join_friend)
    {
        s_feedback_target selection;
        window_manager_get_target_player((s_window_manager_target_player *)&selection);
        online_friend_join_game((XONLINE_FRIEND *)((byte *)&selection + 4), (*controller)->controller_index, 4);
    }
animate:
    get_screen()->start_animation(3);
}

real g_campaign_loading_initial_progress;
real g_campaign_loading_bar_fraction;
dword g_campaign_loading_update_time;
void screen_transition_start(long index);

struct s_main_menu_music;
real main_menu_music_silence_fraction(s_main_menu_music const *music);
dword main_menu_music_silence_time();
real __stdcall map_load_get_progress(byte *map_name, long mode, long type);

// The remaining map load accounts for 70 percent of the bar. The wait after the menu music stops
// accounts for 30 percent. That interval, in milliseconds, also limits how fast the bar advances.
// @retail 0x2c52e7
void __stdcall campaign_loading_update_progress(char const *map_name)
{
	real progress = map_load_get_progress((byte *)map_name, 0, 0);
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
	// If at most 0.1 percent remains at the first sample, the map's share of the bar starts full.
	if (0.0f > g_campaign_loading_initial_progress)
		g_campaign_loading_initial_progress = progress;
	if (!(0.001f >= 1.0f - g_campaign_loading_initial_progress))
	{
		if (g_campaign_loading_initial_progress > progress) progress = g_campaign_loading_initial_progress;
		else if (progress > 1.0f) progress = 1.0f;
		progress = (progress - g_campaign_loading_initial_progress) / (1.0f - g_campaign_loading_initial_progress);
		if (0.0f > progress) progress = 0.0f;
		else if (progress > 1.0f) progress = 1.0f;
	}
	else progress = 1.0f;
	real target = main_menu_music_silence_fraction((s_main_menu_music const *)&g_window_manager.main_menu_music) * 0.3f + progress * 0.7f;
	// A lower estimate leaves the bar in place.
	if (target >= g_campaign_loading_bar_fraction)
	{
		g_campaign_loading_bar_fraction += step;
		if (!(target > g_campaign_loading_bar_fraction)) g_campaign_loading_bar_fraction = target;
	}
}

// The loading screen discards its child widgets. The transition reads the bar fraction by address.
// An initial value of -1 tells the first update to measure how much of the map is already loaded.
// @retail 0x2c5224
void c_campaign_options_screen::v18(void *parameters)
{
    volatile long definition_index = ui_definition_get_screen_tag(screen_id);
    s_screen_layout layout = { 0, 1, { { 0, 0, 0, 0 } } };
    build(&layout);
    c_ui_widget::v2();
    delete_children();
    g_campaign_loading_initial_progress = -1.0f;
    g_campaign_loading_bar_fraction = 0.0f;
    g_campaign_loading_update_time = GetTickCount();
    screen_transition_start((long)&g_campaign_loading_bar_fraction);
    c_ui_widget::v1();
}

// The selector keeps six profile records for the six rows it can show at once.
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

// Edit mode lets the player preview the focused profile and open its settings.
// @retail 0x2b1a1c
c_profile_select_screen::c_profile_select_screen(long a, long b, word user_flags) :
    c_screen_with_menu(0xc1, a, b, user_flags, &profile_choices),
    profile_choices(user_flags)
{
    is_new_entry_focused = false;
    profile_choices.is_edit_mode = true;
    memset(&selected, 0, sizeof(selected));
}

// @retail 0x2b1a9e destructor c_profile_select_screen

// The preview starts its animation when the model widget opens.
// @retail 0x2b0b96
void c_ui_model_view::v1()
{
    c_ui_widget::v1();
    model_widget_play_animation(this, 0x20001b3);
}

#include "player_team_colors.h"

// Only the widget matching the player's model is visible. It shows the profile's emblem
// and all four colors without a team override.
// @retail 0x2b10a3
void model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long type)
{
    bool visible = false;
    if (appearance)
        visible = type == ((char const *)appearance)[4];
    widget->is_visible = visible;
    if (visible)
    {
        color3f colors[4];
        player_get_appearance_colors(NONE, false, (s_player_appearance const *)appearance, colors);
        model_widget_set_emblem(widget, (dword const *)((byte const *)appearance + 5));
        model_widget_set_tint_color(widget, 0, (point3f *)&colors[0]);
        model_widget_set_tint_color(widget, 1, (point3f *)&colors[1]);
        model_widget_set_tint_color(widget, 2, (point3f *)&colors[2]);
        model_widget_set_tint_color(widget, 3, (point3f *)&colors[3]);
    }
}

struct s_friend_request { byte data[0x6a2]; };
bool friend_request_get(s_friend_request *request);
bool friends_list_task_running();
bool screen_lower_channel_window_in_use(c_ui_screen *screen);
void friends_lists_get_user(XUID const *xuid, bool *listed_friend, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *details);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
bool network_session_interface_has_user(XUID const *xuid);
bool online_title_is_this_title(DWORD title_id);
bool online_messages_find_from(XUID const *sender, DWORD controller_index, long kind);
bool online_messages_find_flagged_from(XUID const *sender, DWORD controller_index);
bool online_mutelist_contains(long controller_index, XUID const *xuid);
bool session_network_is_xbox_live();
bool network_session_manager_is_leader();
bool session_party_player_is_local(long player_index);
bool session_lobby_can_join_friend();
bool session_party_can_boot_player();

/* The list update calls this separately to match the original's code. */
PRIVATE __declspec(noinline) void y_menu_player_update_actions(c_y_menu_player_selected_list *list);

// The Y menu builds the available actions from the selected player's relationship to the user,
// the two players' session status and the list that opened the menu. Feedback comes last.
// @retail 0x2b55ae
PRIVATE void y_menu_player_update_actions(c_y_menu_player_selected_list *list)
{
    long controller = list->get_controller_index();
    s_player_selection selection;
    dword identity[28];
    s_player_slot_blockb82 local_status;
    window_manager_get_target_player((s_window_manager_target_player *)&selection);
    player_slot_get_online_user(controller, identity);
    player_slot_get_online_status(controller, &local_status);
    XUID const *xuid = player_selection_get_xuid(&selection);
    if (xuid && xuid->qwUserID)
    {
        record_pool_release_all(list->data);
        bool listed_friend, is_player, same_title;
        dword flags;
        DWORD title;
        // Here same_title records whether the player has a session ID.
        // A separate title check chooses between the two join labels.
        friends_lists_get_user(xuid, &listed_friend, &is_player, &flags, &title, &same_title, 0);
        bool from_friends = selection.type == 2;
        bool self = xuid_equal(xuid, (XUID *)identity, false);
        bool online = (bool)(flags & 1);
        bool in_session = network_session_interface_has_user(xuid);
        long player = session_party_find_xuid(xuid);
        bool has_player = session_party_has_xuid(xuid);
        bool joinable = ((flags & 8) != 0 || in_session);
        bool can_join = online && same_title && joinable && !self && !has_player && from_friends;
        bool can_join_title = online_title_is_this_title(title) && can_join;
        long mode = list->mode;
        bool message = online_messages_find_from(xuid, controller, mode);
        bool muted = online_mutelist_contains(controller, xuid);
        bool host = session_network_is_xbox_live();
        bool allow_remove = network_session_manager_is_leader();
        bool protected_player = in_session && player != NONE && session_party_player_is_local(player);
        s_friend_request request;
        bool request_valid = friend_request_get(&request);
        // Bits 4 and 5 mark open friend requests. Bits 10 and 11 mark open clan invitations.
        bool regular_friend = listed_friend && !(flags & 0x30);
        bool regular_player = is_player && !(flags & 0xc00);
        bool allow_join = session_lobby_can_join_friend();
        bool pending = list->mode == 1 && !online_messages_find_flagged_from(xuid, controller) && (flags & 0x10);
        bool invite = (regular_friend || regular_player) && !self;
        bool join_title = can_join_title && !self && allow_join;
        bool join_other = !join_title && can_join && !self && allow_join;
        bool remove_player = allow_remove && has_player && !protected_player;
        bool feedback = !self && (list->mode == 3 || list->mode == 4);
        bool offer = !has_player && !self && ((list->mode == 4 && in_session) || (list->mode != 3 && invite));
        // Bit 8 marks an outgoing game invitation that the selected player has yet to decline.
        bool promote = host && !self && (flags & 0x100);
        bool add_friend = !listed_friend && !self;
        bool cancel_friend = listed_friend && (flags & 0x20) && (list->mode == 1 || list->mode == 3);
        bool remove_friend = listed_friend && !(flags & 0x30) && list->mode == 1;
        long rank = *(long *)(local_status.data + 0x1c);
        bool add_member = request_valid && !is_player && !self && rank >= 1 && list->mode != 4 && list->mode != 2;
        bool pending_member = !add_member && is_player && !self && (flags & 0x800) && list->mode == 2;
        bool change_member = !pending_member && regular_player && rank >= 2 && !self && list->mode == 2;
        bool remove_member = regular_player && rank >= 2 && !self && list->mode == 2;
        bool mute = !muted && !self;
        bool unmute = !mute && muted && !self;
        bool kick = allow_remove && has_player && !protected_player && session_party_can_boot_player();
        if (message) list_item_add(list, 0);
        if (pending) { list_item_add(list, 1); list_item_add(list, 2); }
        if (invite) list_item_add(list, 3);
        if (join_title) list_item_add(list, 4);
        if (join_other) list_item_add(list, 5);
        // Action 6 transfers leadership. Action 16 also requires permission to remove a player.
        if (remove_player) list_item_add(list, 6);
        if (offer) list_item_add(list, 8);
        if (promote) list_item_add(list, 9);
        if (add_friend) list_item_add(list, 10);
        if (cancel_friend) list_item_add(list, 11);
        if (add_member) list_item_add(list, 12);
        if (remove_member) list_item_add(list, 13);
        if (mute) list_item_add(list, 14);
        if (unmute) list_item_add(list, 15);
        if (kick) list_item_add(list, 16);
        if (remove_friend) list_item_add(list, 17);
        if (change_member) list_item_add(list, 18);
        if (pending_member) list_item_add(list, 19);
        if (feedback) list_item_add(list, 7);
        list_assign_initial_records((c_widget *)list);
    }
    list->has_built_actions = true;
}

// The menu builds the list once, when the friends task is running and lower channels
// are clear for this window.
// @retail 0x2b557a
void c_y_menu_player_selected_list::v3()
{
    ((c_widget *)this)->c_widget::v11();
    if (!has_built_actions && !screen_lower_channel_window_in_use(get_screen()) && friends_list_task_running())
        y_menu_player_update_actions(this);
}

// @retail 0x2b1a82 deleting c_profile_select_screen

// @retail 0x2b19dc
c_ui_screen *__stdcall profile_select_screen_load(s_screen_parameters *parameters)
{
    c_profile_select_screen *screen = new c_profile_select_screen(parameters->a, parameters->b, parameters->user_flags);
    screen->is_heap_allocated = true;
    screen->screen_queue_in_window(parameters);
    return screen;
}

struct s_bitmap_view;
struct s_predicted_resource_block;
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority);
bool predicted_resources_request(s_predicted_resource_block const *block, short mode);

// The emblem requests its bitmap and any resources listed by its second tag before drawing.
// @retail 0x2b1179
void c_emblem_widget::v3()
{
    c_ui_widget::v3();
    s_bitmap_element *bitmap = bitmap_tag_get_bitmap(definition->tag_index, *(short *)((byte *)definition + 0xa));
    if (bitmap)
        bitmap_request_texture((s_bitmap_view *)bitmap, 0.0f);
    long tag = *(long *)((byte *)definition + 0x18);
    if (tag != NONE)
        predicted_resources_request((s_predicted_resource_block const *)(g_tag_instances[tag & 0xffff].bytes + 0x2c), 0);
}

bool window_manager_channel_has_dialog(long channel);
word player_slots_signed_in_mask();
bool __stdcall campaign_load_failed_acknowledged(long unused);
bool __stdcall map_request_and_wait(char const *map_name, long mode);
long map_location_progress_get(char const *map_name);
struct s_entry_a;
s_entry_a *window_manager_get_campaign_map();
bool window_manager_main_menu_music_silence_done();
void campaign_start_selected_map();
void __stdcall campaign_loading_update_progress(char const *map_name);
extern real g_campaign_loading_bar_fraction;

// The campaign waits for an open map, a full bar and the end of the silence interval after the music.
// A load failure or a dialog on channel 0, 1 or 3 makes the screen request a return just once.
// @retail 0x2c542b
void c_campaign_options_screen::v3()
{
    c_ui_widget::v3();
    if (!ANIMATION_FLAG(animation, 1))
    {
        if (window_manager_channel_has_dialog(0) ||
            window_manager_channel_has_dialog(1) ||
            window_manager_channel_has_dialog(3))
        {
            if (!has_requested_return)
            {
                window_manager_go_back(v20(), v21());
                has_requested_return = true;
            }
        }
        else if (loading_mode == 0)
        {
            byte *entry = (byte *)window_manager_get_campaign_map();
            char *map_name = 0;
            long progress = 3;
            if (entry)
            {
                map_name = (char *)(entry + 8);
                if (map_name)
                    progress = map_location_progress_get(map_name);
            }
            // State 2 means the map is open. State 3 means the map was copied.
            // The screen treats state 3 and a missing campaign entry as load failures.
            switch (progress)
            {
            case 2:
                if (window_manager_main_menu_music_silence_done() && fabs(g_campaign_loading_bar_fraction - 1.0f) < 0.0001f)
                {
                    campaign_start_selected_map();
                    start_animation(3);
                }
                break;
            case 3:
                if (!has_requested_return)
                {
                    window_manager_go_back(v20(), v21());
                    dialog_ok_show(1, 0x22, 4, player_slots_signed_in_mask(), campaign_load_failed_acknowledged, 0);
                    has_requested_return = true;
                }
                break;
            default:
                map_request_and_wait(map_name, 1);
                break;
            }
            if (map_name)
                campaign_loading_update_progress(map_name);
            // The indicator slides across the screen at a fixed width.
            short width = bounds.right - bounds.left;
            c_ui_widget *bitmap = find_child(8, 1, false);
            if (bitmap)
            {
                s_widget_bounds rectangle;
                bitmap->get_bounds(&rectangle);
                short indicator_span = rectangle.right - rectangle.left;
                rectangle.left = (short)(width * g_campaign_loading_bar_fraction) - width / 2;
                rectangle.right = rectangle.left + indicator_span;
                bitmap->bounds = rectangle;
            }
        }
    }
}

#include "player_team_colors.h"

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

struct s_emblem_draw_state_view
{
    byte unknown00[0x1b4];
    long player_index;
    byte unknown1b8[0x1d0 - 0x1b8];
    short sequence;
};
struct s_widget_quad
{
    real points[8];
};

struct s_shader_player_values
{
    byte unknown00[0x1c];
    real marker_opacity;
    byte unknown20[0x80 - 0x20];
};
extern s_shader_player_values g_interface_draw_inputs;
void shader_state_invalidate();
void new_hud_set_player_colors(s_player_appearance const *appearance);
s_float_rect *widget_project_bounds(c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *frame);
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *coordinates,
    long tag_index, long sequence, long resource_index);

// The emblem uses the widget's appearance and sequence. Its opacity follows the widget animation.
// @retail 0x2b11c9
void c_emblem_widget::v4(long frame)
{
    if (definition && (!(*(dword *)definition & 2) || *(short *)sequence != NONE))
    {
        real scale = animation.scale;
        s_float_rect coordinates;
        coordinates.x0 = coordinates.y0 = 0.0f;
        coordinates.x1 = coordinates.y1 = 1.0f;
        s_float_rect rectangle;
        widget_project_bounds(this, &rectangle, (short_rectangle2d const *)frame);
        shader_state_invalidate();
        s_emblem_draw_state_view *state = (s_emblem_draw_state_view *)g_new_hud_state;
        state->player_index = NONE;
        new_hud_set_player_colors((s_player_appearance const *)appearance);
        s_widget_quad quad;
        quad.points[0] = rectangle.x0;
        quad.points[1] = rectangle.y0;
        quad.points[2] = rectangle.x1;
        quad.points[3] = rectangle.y0;
        quad.points[4] = rectangle.x1;
        quad.points[5] = rectangle.y1;
        quad.points[6] = rectangle.x0;
        quad.points[7] = rectangle.y1;
        state->sequence = *(short *)sequence;
        g_interface_draw_inputs.marker_opacity = scale;
        interface_render_textured_widget(&quad, &coordinates, definition->tag_index,
            *(short *)((byte *)definition + 0xa), *(long *)((byte *)definition + 0x18));
    }
}

#if !GAME_BUILD // The PC build reads the clock in milliseconds from the window manager.
extern dword g_window_manager_time_ms;
#endif

// The bar's width follows a fill fraction from 0 to 1. Other images cycle through the frames
// in their bitmap tag. Frame timing stops below 0.001 frames per second or above 1000,
// where the frame duration rounds down to zero milliseconds.
// @retail 0x2b0328
void c_ui_image::v3()
{
 dword now = g_window_manager_time_ms;
 c_ui_widget::v3();
 if (definition)
 {
  s_bitmap_block *block = definition;
  real rate = *(real *)((byte *)block + 0x24);
  real period;
  if (rate >= 0.001f)
   period = 1000.0f / *(real *)((byte *)block + 0x24);
  else
   period = 0.0f;
  dword frame_duration = (long)period;
  dword elapsed = now - start_time;
  real seconds = (dword)previous_frame_time > 0 ? (real)(dword)(now - previous_frame_time) * 0.001f : 0.0f;
  if ((byte)bitmap_widget_is_progress_bar((s_picture_widget_view *)this))
  {
   real progress = fill_fraction < 0.0f ? 0.0f : fill_fraction > 1.0f ? 1.0f : fill_fraction;
   real width = (real)(*(short *)((byte *)block + 0x28) - block->x) * progress;
   bounds.right = bounds.left + (short)real_to_long(width);
  }
  else if (block->tag_index != NONE)
  {
   if (frame_duration > 0)
   {
    s_bitmap_tag_images_view *tag = (s_bitmap_tag_images_view *)g_tag_instances[block->tag_index & 0xffff].bytes;
    sequence = (elapsed / frame_duration) % tag->count;
   }
   s_bitmap_element *data = bitmap_widget_get_bitmap((s_picture_widget_view *)this);
   bounds.right = bounds.left + data->width;
   bounds.bottom = bounds.top - data->height;
   bitmap_request_texture((s_bitmap_view *)data, 0.0f);
  }
  // Scroll speeds are in image widths and heights per second. Each offset wraps between 0 and 1.
  scroll_offset_x += *(real *)((byte *)definition + 0x10) * seconds;
  scroll_offset_y += *(real *)((byte *)definition + 0x14) * seconds;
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

struct s_model_widget_definition
{
    byte field_0[0xc];
    long object_count;
    char (*objects)[32];
    long extra_count;
    char (*extras)[32];
    real distance[3];
    point3f position;
    real angle;
    s_widget_bounds bounds;
    byte field_40[0xc];
};

struct s_visibility_object_lists;
extern color3f *g_color_rgb_red;
extern color4f *g_color_argb_red;
static s_visibility_object_lists *const model_visibility_lists = (s_visibility_object_lists *)((byte *)g_visibility_camera_query.lists - offsetof(s_bit_vector_pool, lists));
void visibility_object_lists_add(long const *, long, s_visibility_object_lists *, long const *, long, bool);
void object_set_never_fades(long object_index, bool flag);
long light_find_by_scenario_name(short index);
real vector3f_normalize_get_length(vector3f *v);
void __stdcall visible_geometry_collect(bool enabled);
void visible_entries_mark_parts();
void render_scene_in_rectangle(short left, short top, short right, short bottom,
    vector3f const *up, real angle, vector3f const *forward, point3f const *position);

// Only shared window 4 draws model previews. The two lists have room for 32 scenario objects
// and 8 lights. The widget looks up both by name.
// @retail 0x2b0baa
void c_ui_model_view::v4(long frame)
{
    if (*(long *)g_window_manager.render_window_index != 4)
        return;
    long object_indices[32];
    long extra_indices[8];
    long object_count = 0;
    long extra_count = 0;
    for (long i = 0; i < ((s_model_widget_definition *)definition)->object_count; ++i)
    {
        char const *name = ((s_model_widget_definition *)definition)->objects[i];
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
    for (long j = 0; j < ((s_model_widget_definition *)definition)->extra_count; ++j)
    {
        char const *name = ((s_model_widget_definition *)definition)->extras[j];
        if (*name)
        {
            short index = scenario_find_object_name(name, (s_scenario_name_table *)g_scenario);
            if (index != NONE)
            {
                long object_index = light_find_by_scenario_name(index);
                if (object_index != NONE)
                    extra_indices[extra_count++] = object_index;
            }
        }
    }
    if (object_count > 0)
    {
        s_widget_bounds const *screen_rectangle = (s_widget_bounds const *)frame;
        short_rectangle2d const *screen = (short_rectangle2d const *)frame;
        long width = screen_rectangle->right - screen_rectangle->left;
        long height = screen_rectangle->bottom - screen_rectangle->top;
        long left = (width >> 1) + ((s_model_widget_definition const *)definition)->bounds.left;
        long top = (height >> 1) - ((s_model_widget_definition const *)definition)->bounds.top;
        long right = (width >> 1) + ((s_model_widget_definition const *)definition)->bounds.right;
        long bottom = (height >> 1) - ((s_model_widget_definition const *)definition)->bounds.bottom;
        // The field of view ranges from 1 to 359 degrees. The camera takes the half-angle in radians.
        real degrees = 1.0f > ((s_model_widget_definition const *)definition)->angle ? 1.0f :
            (((s_model_widget_definition const *)definition)->angle > 359.0f ? 359.0f : ((s_model_widget_definition const *)definition)->angle);
        real angle = degrees * 0.008726646192371845f;
        bool show_label = (*(bool *)&g_window_manager.debug_display_flags[2]) && has_screen() && v11() != 6;
        short y, x;
        ui_get_split_screen_offset(screen, &x, &y);
        vector3f animation_translation = *(vector3f const *)((byte const *)this + 0x58);
        point3f position;
        position.x = ((s_model_widget_definition const *)definition)->position.x - ((s_model_widget_definition const *)definition)->distance[0] * animation_translation.i;
        position.y = ((s_model_widget_definition const *)definition)->position.y - ((s_model_widget_definition const *)definition)->distance[1] * animation_translation.k;
        position.z = ((s_model_widget_definition const *)definition)->position.z - ((s_model_widget_definition const *)definition)->distance[2] * animation_translation.j;
        vector3f up = { 0.0f, 1.0f, 0.0f };
        vector3f forward = { 0.0f, 0.0f, 1.0f };
        vector3f_normalize_get_length(&up);
        vector3f_normalize_get_length(&forward);
        g_material_records_storage.positions.state = (s_visible_geometry_pass *)model_visibility_lists;
        // The first visibility list holds lights. The second holds the preview objects.
        visibility_object_lists_add(extra_indices, extra_count, model_visibility_lists, object_indices, object_count, false);
        visible_geometry_collect(true);
        visible_entries_mark_parts();
        render_scene_in_rectangle((short)(left + x), (short)(top + y), (short)(right + x),
            (short)(bottom + y), &up, angle, &forward, &position);
        if (show_label)
        {
            c_user_interface_text_buffer_32 text;
            real depth = get_depth();
            real alpha = animation.scale;
            word label[16];
            unicode_string_snprintf(label, 16, (word const *)L"%d", definition_index);
            c_ui_text_base *label_text = &text;
            label_text->setup(label, 0, g_color_rgb_red, 0, NONE, 0, NONE);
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

void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

// The player name, emblem and model preview follow unsaved changes to the profile.
// @retail 0x2c8d7c
void c_multiplayer_settings_screen::v3()
{
	c_ui_widget::v3();
	s_widget_item item;
	memcpy(item.appearance, g_window_manager.profile_edit.settings.colors, sizeof(item.appearance));
	item.display_text = (long)g_window_manager.profile_edit.settings.name;
	item.flags = 3;
	widget_populate_item_groups(&item, this, 1);
	c_ui_model_view *model = (c_ui_model_view *)find_child(7, 0, false);
	// Written this way to match the original's code.
	c_ui_model_view **model_reference = &model;
	model_widget_show_player(*model_reference, (dword const *)g_window_manager.profile_edit.settings.colors, 0);
	model = (c_ui_model_view *)find_child(7, 1, false);
	model_widget_show_player(*model_reference, (dword const *)g_window_manager.profile_edit.settings.colors, 1);
}

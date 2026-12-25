/* Draws the user interface's sprites, outlines and scrolling bitmaps, and projects widgets from their
   depth onto the screen. */

#ifndef UI_DRAWING_AND_RESOURCES_H
#define UI_DRAWING_AND_RESOURCES_H

#include "base_definitions.h"

struct s_bitmap_element;
union point3f;
struct short_rectangle2d;
struct color4f;
struct s_sprite_element;
struct s_float_rect;
struct point2f;

/* Copies a string from the user interface globals' string list; the buffer gets an empty string if there
   is none. */
void __fastcall ui_definition_get_string(long string_handle, word *buffer);

/* Requests the textures of all images of a bitmap tag, so that they are loaded before a screen shows them. */
void __fastcall ui_preload_bitmap_group(long tag_index);

/* The sounds of the menus, in the order of the user interface globals. Nothing plays sound 11. */
enum e_ui_sound
{
	_ui_sound_move_focus = 0,
	_ui_sound_choose,
	_ui_sound_error,
	_ui_sound_open_screen,
	_ui_sound_go_back,
	_ui_sound_skip_start_prompt,
	_ui_sound_keyboard_cursor,
	_ui_sound_keyboard_character,
	_ui_sound_notification,
	_ui_sound_change_tab,
	_ui_sound_countdown,
	_ui_sound_match_ready = 12,
	k_ui_sound_count
};

/* Plays one of the menu sounds (e_ui_sound). */
void __fastcall ui_play_sound(long sound);

/* Gets an image of the cursor bitmap tag, or null if the user interface globals name no such tag. */
s_bitmap_element *__fastcall ui_get_cursor_bitmap(short frame_index, short sequence_index);

/* Projects centered widget coordinates with y increasing upward into window coordinates measured from the
   top left with y increasing downward. */
void __fastcall ui_project_point(point3f *point, short_rectangle2d const *bounds);

/* Starts the campaign map chosen in the menus with the players signed in on this machine, on a split
   screen if there are more than one. */
void __fastcall campaign_start_selected_map(void);

/* Projects the corners of a rectangle at one depth and draws its outline. */
void __fastcall ui_draw_rectangle_outline(
	short_rectangle2d const *rectangle, real depth, short_rectangle2d const *screen, color4f const *color);

/* Draws an image that scrolls around in its rectangle. split, 0 to 1 on each axis, is where the image's
   edges meet: the four parts around that point are drawn one by one, and a part under one pixel wide or
   high is left out. */
void __fastcall ui_draw_scrolling_bitmap(
	s_sprite_element *element, s_float_rect const *from, point2f const *split, dword color, short mode);

#endif

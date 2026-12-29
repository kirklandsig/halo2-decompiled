/* Menu strings, sounds and images, projecting widgets onto a window and starting the selected campaign map. */

#ifndef UI_DRAWING_AND_RESOURCES_H
#define UI_DRAWING_AND_RESOURCES_H

#include "base_definitions.h"

/* Menu sounds in the order of the user interface globals. No caller selects slot 11. */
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

struct s_bitmap_element;
union point3f;
struct short_rectangle2d;
struct color4f;
struct s_sprite_element;
struct s_float_rect;
struct point2f;

/* Copy a localized string from the user interface globals' string list into a 256-word buffer.
   NONE or unavailable text gives an empty string. */
void __fastcall ui_definition_get_string(long string_handle, word *buffer);

/* Request all images in the bitmap tag without asking the cache to wait.
   The cache can still force a wait. Ignore NONE. */
void __fastcall ui_preload_bitmap_group(long tag_index);

/* Plays the menu sound selected by a nonnegative e_ui_sound index. Ignores indices at or above
   k_ui_sound_count and missing sounds. Some sounds group their recordings by language into
   separate pitch ranges. Such a sound plays only if it has a range for the current language. */
void __fastcall ui_play_sound(long sound);

/* Return the cursor image or NULL if the tag or image is missing. Nonnegative sequence indices wrap.
   For sequences of whole images, use a nonnegative frame index. It wraps at the end of the sequence.
   For sprites the frame must be in range. */
s_bitmap_element *__fastcall ui_get_cursor_bitmap(short frame_index, short sequence_index);

/* Projects centered widget coordinates with y increasing upward into window coordinates measured from the
   top left with y increasing downward. Clamping the distance to the eye can also change z. */
void __fastcall ui_project_point(point3f *point, short_rectangle2d const *window_bounds);

/* Requests a change to the campaign map chosen in the menus only if its copy on the hard disk is ready.
   More than one local player makes it a cooperative game. */
void __fastcall campaign_start_selected_map(void);

/* Projects the corners of a rectangle at one depth and draws its outline. */
void __fastcall ui_draw_rectangle_outline(
	short_rectangle2d const *rectangle, real depth, short_rectangle2d const *window_bounds, color4f const *color);

/* Draws an image that scrolls around in the destination rectangle.
   The caller must supply a full s_bitmap_element because the texture flags follow the s_sprite_element prefix.
   Opposite edges meet at split (0 to 1 on each axis). Pieces less than one pixel wide or high are left out.
   color tints the image. Its bytes run from alpha, red and green to blue, most significant first.
   mode is an e_render_blend_mode (render_pass_states.h) and selects how the image blends. */
void __fastcall ui_draw_scrolling_bitmap(
	s_sprite_element *element, s_float_rect const *destination, point2f const *split, dword color, short mode);

#endif

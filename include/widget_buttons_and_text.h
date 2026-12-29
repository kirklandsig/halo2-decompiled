/* Menu buttons and labels take their text, appearance and focus behavior from the screen definition. */

#ifndef WIDGET_BUTTONS_AND_TEXT_H
#define WIDGET_BUTTONS_AND_TEXT_H

#include "base_definitions.h"

/* The subtitles that code asks for by number. The others are named by the definitions of the screens. */
enum
{
	_ui_subtitle_message = 1,
	_ui_subtitle_pause_while_online = 14
};

class c_label_widget_base;
struct s_text_block;
struct color4f;
struct s_widget_bounds;
class c_long_label_widget;
class c_menu_push_button;
class c_ui_widget;

/* Sets up a label from its definition: the string from the screen, the font, color, bounds and animation.
   Requests any missing characters. k_text_block_typed_out_flag starts the typewriter effect in font 1 with
   the cursor at the first character, using the scale from the UI globals when available. */
void __fastcall widget_text_apply_definition(
	c_label_widget_base *widget, short definition_index, s_text_block const *definition);

/* Sets the style of a label and clears its text. The animation index is one-based. flags takes the
   k_text_block_ flags from screen_widgets.h. The function copies an uninitialized layer, so the caller
   must set the layer afterwards, as the title and subtitle builders do. */
void __fastcall widget_text_set_style(
	c_label_widget_base *widget, short animation_index, short font, short flags, color4f const *color,
	s_widget_bounds const *bounds);

/* Shows the subtitle of a type from 0 through 22. Without UI globals the subtitle stays unchanged.
   With them, an out-of-range type or a missing string list clears the text. */
void __fastcall widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type);

/* Sets up a button from its definition in the first pane. Without one, its text becomes empty and white.
   The button passes directions blocked by k_button_blocks_up_and_down_flag or
   k_button_blocks_left_and_right_flag in navigation_block_flags to its parent. */
void __fastcall widget_button_apply_definition(c_menu_push_button *button);

/* Sets the widget's text once the font cache has all characters of the new string. Until then the old text
   stays. An unavailable font skips the check. */
void __fastcall widget_text_set_cached_string(c_ui_widget *widget, word *string);

/* Returns the label's definition from the current pane, or NULL if the pane or entry is missing. */
s_text_block *__fastcall widget_text_get_definition(c_ui_widget *text);

/* Shows one string of a value block, a list of string handles in the screen's definition. A missing entry or
   a handle of NONE leaves the text alone. */
void __fastcall widget_text_show_block_string(long block_index, long string_index, c_label_widget_base *widget);

#endif

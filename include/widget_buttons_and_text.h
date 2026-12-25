/* The push button of the menus (widget type 3): how it is drawn, takes the focus and reacts to a press. */

#ifndef WIDGET_BUTTONS_AND_TEXT_H
#define WIDGET_BUTTONS_AND_TEXT_H

#include "base_definitions.h"

class c_label_widget_base;
struct s_text_block;
struct color4f;
struct s_widget_bounds;
class c_long_label_widget;
class c_menu_push_button;
class c_ui_widget;

/* Applies the screen's text and layout settings. Bit 3 starts the typewriter effect at the first character
   with font 1. The scale comes from typewriter_text_scale when the UI globals are available. */
void __fastcall widget_text_apply_definition(
	c_label_widget_base *widget, short index, s_text_block const *definition);

/* Sets the look and the bounds of a text widget, without a string. value04 is the animation index. The
   layer is left uninitialized and copied to the widget, as in the original. */
void __fastcall widget_text_set_style(
	c_label_widget_base *widget, short animation_index, short font, short flags, color4f const *color,
	s_widget_bounds const *bounds);

/* The subtitles that code asks for by number. The others are named by the definitions of the screens. */
enum
{
	_ui_subtitle_message = 1,
	_ui_subtitle_pause_while_online = 14
};

void __fastcall widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type);

/* Sets the button up as its definition describes it, or with an empty white text if it has none. Bits 0
   and 1 of text_flags each keep one pair of directions from moving the focus off the button. */
void __fastcall widget_button_apply_definition(c_menu_push_button *button);

void __fastcall widget_text_set_cached_string(c_ui_widget *widget, word *string);

/* Looks up the text in the current pane. Buttons always use the first pane. */
s_text_block *__fastcall widget_text_get_definition(c_ui_widget *text);

/* Each value in the block is a handle into the screen's string list. */
void __fastcall widget_text_show_block_string(long block_index, long index, c_label_widget_base *widget);

#endif

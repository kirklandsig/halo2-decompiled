/* Project a widget into a window, fill its item groups and draw its text as glyphs become available. */

#ifndef UI_WIDGETS_H
#define UI_WIDGETS_H

#include "base_definitions.h"

struct s_float_rect;
class c_ui_widget;
struct short_rectangle2d;
struct s_widget_item;
class c_widget;
class c_ui_text_base;

/* Apply the animation offset and depth, then write and return the projected rectangle in window pixels. */
s_float_rect *__fastcall widget_project_bounds(
	c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *window_bounds);

/* Show items[i] in group i for each index below count. Skip missing groups and hide groups from
   count through 15. With count zero, items may be NULL. */
void __fastcall widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* Tells whether the widget is opening or closing. */
bool __fastcall widget_is_transitioning(c_widget *widget);

/* Project the bounds and draw the substituted text at the given opacity once its glyphs are ready.
   The projected clip supplies both the clipping rectangle and the width used to scale the text.
   A NULL clip uses the projected bounds. A nonnegative text->cursor advances one character at a time.
   The user interface globals' typing_delay gives the interval in milliseconds.
   Skip empty text and zero-sized bounds. */
void __fastcall widget_text_draw(
	c_ui_text_base *text, short_rectangle2d const *bounds, short_rectangle2d const *clip, real depth,
	real alpha, short_rectangle2d const *window_bounds);

/* Sets the widget's text to a string of its screen's string list. The widget must have a text buffer, which
   screens and lists do not. NONE, a missing screen or pending glyphs leave the old text. */
void __stdcall widget_text_set_if_ready(c_ui_widget *widget, long string_handle);

#endif

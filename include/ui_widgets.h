/* The base of all user interface widgets: the tree of parents and children, the focus, the bounds and the
   animations. */

#ifndef UI_WIDGETS_H
#define UI_WIDGETS_H

#include "base_definitions.h"

struct s_float_rect;
class c_ui_widget;
struct short_rectangle2d;
struct s_widget_item;
class c_widget;
class c_ui_text_base;

/* Gets where the widget, moved by its animation, shows in a window with the bounds frame. */
s_float_rect *__fastcall widget_project_bounds(
	c_ui_widget *widget, s_float_rect *rect, short_rectangle2d const *frame);

/* Shows count items in the widget's groups, one item in each, and hides the rest of up to 16 groups. */
void __fastcall widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* Tells whether the widget is opening or closing. */
bool __fastcall widget_is_transitioning(c_widget *widget);

/* Draws a text within its bounds, with its substitutions made. */
void __fastcall widget_text_draw(
	c_ui_text_base *text, short_rectangle2d const *bounds, short_rectangle2d const *clip, real depth,
	real alpha, short_rectangle2d const *screen);

/* Shows a string of the screen's string list if the font has all its characters ready. Until then the old
   text stays. */
void __stdcall widget_text_set_if_ready(c_ui_widget *widget, long string_handle);

#endif

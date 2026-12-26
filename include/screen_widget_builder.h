/* The screen builder combines the buttons and lists in a layout with the text and artwork in a screen
   definition. */

#ifndef SCREEN_WIDGET_BUILDER_H
#define SCREEN_WIDGET_BUILDER_H

class c_ui_widget;
struct s_bitmap_block;
class c_ui_screen;

/* Append a heap-allocated image to parent. Return NULL if allocation fails. */
c_ui_widget *__fastcall widget_add_bitmap(c_ui_widget *parent, s_bitmap_block *definition);

/* Dispose of the old pane, including shared images and models. The screen retains the controls, tab bar,
   title and subtitle. */
void __fastcall screen_remove_pane_widgets(c_ui_screen *screen);

/* Add the selected pane's images, emblems, groups, labels and models. If the screen is opening or
   closing, the new widgets start the same transition. Do nothing without a current pane. */
void __stdcall screen_build_pane_widgets(c_ui_screen *screen);

#endif

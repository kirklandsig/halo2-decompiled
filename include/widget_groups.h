/* The widgets that a screen's definition describes besides its buttons and lists: bitmaps, models, emblems
   and groups of widgets laid out on a grid. */

#ifndef WIDGET_GROUPS_H
#define WIDGET_GROUPS_H

class c_ui_widget;
struct s_widget_bounds;
class c_emblem_widget;
struct s_widget_block_24;
struct s_widget_item;
struct s_widget_group_definition;
struct s_widget_point;

/* Gets the box around the widget's children, without the bitmaps and emblems whose definitions leave them
   out. */
void __fastcall widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds);

/* Creates an emblem widget from its definition and adds it to the parent. */
c_emblem_widget *__fastcall widget_add_emblem(c_ui_widget *parent, s_widget_block_24 *definition);

/* The item's appearance supplies the emblem. */
void __fastcall widget_group_apply_item(s_widget_item *item, c_ui_widget *widget);

/* Positions the group's children relative to the given point. */
void __fastcall widget_group_build_children(
	c_ui_widget *widget, s_widget_group_definition *group, s_widget_point *point);

#endif

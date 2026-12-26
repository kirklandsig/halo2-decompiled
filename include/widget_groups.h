/* A menu grid cell or list row can hold a group of labels, bitmaps, emblems and nested grids. */

#ifndef WIDGET_GROUPS_H
#define WIDGET_GROUPS_H

class c_ui_widget;
struct s_widget_bounds;
class c_emblem_widget;
struct s_emblem_block;
struct s_widget_item;
struct s_widget_group_definition;
struct s_widget_point;

/* Measure children except images and emblems excluded by their definitions. With nothing to measure,
   the initial inverted bounds survive. A negative short width or height clears only the top and left. */
void __fastcall widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds);

/* Creates an emblem widget from its definition and adds it to the parent. Returns NULL on allocation failure. */
c_emblem_widget *__fastcall widget_add_emblem(c_ui_widget *parent, s_emblem_block *definition);

/* widget must be a c_widget_group. Skip groups without a tag. Fill text and images by role
   and show the emblem only if the item supplies an appearance. */
void __fastcall widget_group_apply_item(s_widget_item *item, c_ui_widget *widget);

/* Build children relative to point. Images and emblems move up by their height. Nested groups place themselves. */
void __fastcall widget_group_build_children(
	c_ui_widget *widget, s_widget_group_definition *group, s_widget_point *point);

#endif

/* Widget groups: the labels, bitmaps, emblems and nested grids that one cell of a menu grid or one row of a
   list holds. */

#ifndef WIDGET_GROUPS_H
#define WIDGET_GROUPS_H

class c_ui_widget;
struct s_widget_bounds;
class c_emblem_widget;
struct s_emblem_block;
struct s_widget_item;
struct s_widget_group_definition;
struct short_point2d;

/* Gets the box around the widget's children, without the images and emblems that their definitions exclude.
   With nothing to measure, left and bottom stay at 0x7fff and right and top at -0x8000.
   If the width or height is negative as a signed 16-bit value, only top and left are set to zero. */
void __fastcall widget_get_child_bounds(c_ui_widget *widget, s_widget_bounds *bounds);

/* Creates an emblem widget from its definition and adds it to the parent. Returns NULL on allocation failure. */
c_emblem_widget *__fastcall widget_add_emblem(c_ui_widget *parent, s_emblem_block *definition);

/* Shows an item, such as a player, in a group: fills each text and image by its role in the
   group's definition. The emblem appears only if the item supplies an appearance. widget must be a
   c_widget_group. A group without a tag stays unchanged. */
void __fastcall widget_group_apply_item(s_widget_item *item, c_ui_widget *widget);

/* Builds the group's children relative to point. Images and emblems move up by their height. Nested groups
   place themselves. */
void __fastcall widget_group_build_children(
	c_ui_widget *widget, s_widget_group_definition *group, short_point2d *point);

#endif

/* Fills the rows of a menu list with records, lays the rows out, removes them and moves the selection.
   A menu list reuses its item widgets as the player scrolls through the records.
   Functions that take a c_widget expect a menu list. c_widget is a second view of such a list
   (ui_widget_base.h). */

#ifndef LIST_WIDGET_NAVIGATION_H
#define LIST_WIDGET_NAVIGATION_H

class c_widget;
class c_ui_item_list;
class c_ui_widget;

/* Assigns occupied records to rows in pool order and sets extra rows to NONE. Without a data pool the rows keep
   their assignments. */
void __fastcall list_assign_initial_records(c_widget *widget);

/* Moves the focused row up for a negative direction and down otherwise. Without focus nothing moves. At the
   ends, can_wrap_focus lets focus jump between rows. The separate wraps flag lets records cycle while focus
   stays put. Even a blocked move notifies the focus handlers if the selected row has a record. */
void __fastcall list_move_selection(c_widget *widget, char direction);

/* Creates the contents of the rows and stacks them using the height of each row's children.
   Bit zero of s_list_definition::flags allows focus to wrap.
   With remove_extra set, the list drops widgets beyond the defined row count or all widgets if there is
   no definition. */
void __fastcall list_layout_items(c_ui_item_list *list, bool remove_extra);

/* Unlinks every row and clears its widget ID. The row widgets survive. */
void __fastcall list_detach_children(c_ui_item_list *list);

/* Returns true if the item comes before the focused row. With no focused row, every child counts as
   preceding the focus. */
bool __fastcall list_item_is_before_focus(c_ui_item_list *list, c_ui_widget *item);

#endif

/* A menu list reuses its item widgets as the player scrolls through the records. */

#ifndef LIST_WIDGET_NAVIGATION_H
#define LIST_WIDGET_NAVIGATION_H

class c_widget;
class c_ui_item_list;
class c_ui_widget;

/* The rows take occupied records in pool order. Extra rows stay empty. */
void __fastcall list_assign_initial_records(c_widget *widget);

/* A negative direction moves up. Zero or a positive direction moves down. At the ends, can_wrap_focus lets
   focus jump between widgets. The separate wraps flag lets records cycle through the widgets while
   focus stays put. */
void __fastcall list_move_selection(c_widget *widget, char direction);

/* The list stacks rows using the height of each row's children. The low flag bit allows focus to wrap.
   With remove_extra set, the list drops widgets beyond the defined row count or all widgets if there is
   no definition. */
void __fastcall list_layout_items(c_ui_item_list *list, bool remove_extra);

void __fastcall list_detach_children(c_ui_item_list *list);

/* With no focused row, every child counts as preceding the focus. */
bool __fastcall list_item_is_before_focus(c_ui_item_list *list, c_ui_widget *item);

#endif

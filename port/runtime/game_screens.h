/* port/runtime/game_screens.h: where the game's memory says which of its
   screens is in front, whether that screen takes a button yet, and which
   row of its list has the focus, for the scripted gamepad's steps that wait
   for a screen (gamepad_script_screens.h). Offsets in bytes, in the layout of the
   console's build, which the port's clang follows; gamepad_script_test.cpp
   holds each one against the game's own headers. */

#ifndef PORT_RUNTIME_GAME_SCREENS_H
#define PORT_RUNTIME_GAME_SCREENS_H

/* The window manager (include/menus_and_screens/window_channels.h, c_window_manager): the
   script looks for the first window with a screen or one coming, in this
   order for the first controller (src/menus_and_screens/window_manager.cpp,
   window_manager_dispatch_controller_event): the windows that all players
   share, then the first player's own. */
/* Bytes from the start of c_window_manager through the end of keyboard_window. */
#define PORT_GAME_WINDOWS_SIZE 0x648
#define PORT_GAME_WINDOWS(X) \
	X(0x404, priority_dialog_window) X(0x3cc, dialog_windows[4]) X(0x610, keyboard_window) X(0x2b4, submenu_windows[4]) X(0x448, online_menu_window) \
	X(0x194, menu_windows[4]) X(0x2ec, dialog_windows[0]) X(0x1d4, submenu_windows[0]) X(0x94, menu_windows[0])

/* a window (c_channel_window): the screen it shows, the one that comes next,
   and the widget that has the focus */
#define PORT_GAME_WINDOW_SCREEN 0x8
#define PORT_GAME_WINDOW_NEXT 0xc
#define PORT_GAME_WINDOW_FOCUS 0x34

/* a widget (include/menus_and_screens/screen_widgets.h, c_ui_widget), which a screen is too */
#define PORT_GAME_WIDGET_TYPE 0x4
#define PORT_GAME_WIDGET_PARENT 0x10
#define PORT_GAME_WIDGET_CHILD 0x14
#define PORT_GAME_WIDGET_NEXT 0x18
/* a short: the first bit is set while the screen opens, the second while it
   closes, and it takes no button then (channel_window_can_accept_input) */
#define PORT_GAME_WIDGET_MOVES 0x42
#define PORT_GAME_WIDGET_MOVING 3 /* mask of both bits in PORT_GAME_WIDGET_MOVES */
#define PORT_GAME_SCREEN_ID 0x70
/* Values of the type field at PORT_GAME_WIDGET_TYPE for the widgets the focus moves between. */
#define PORT_GAME_TYPE_ITEM 2
#define PORT_GAME_TYPE_BUTTON 3

/* a list (c_ui_item_list) has its rows in a pool of records; a list's item
   (c_ui_list_entry) names the record it shows, its place in the low half */
#define PORT_GAME_LIST_ROWS 0x70
#define PORT_GAME_ITEM_ROW 0x70
/* the pool (include/base/data_array.h, s_record_pool): room for so many records,
   none in use from this one on, and a bit for each that is */
#define PORT_GAME_ROWS_ROOM 0x20
#define PORT_GAME_ROWS_END 0x38
#define PORT_GAME_ROWS_USED 0x48

#endif

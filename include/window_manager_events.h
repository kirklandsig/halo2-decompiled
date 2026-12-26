/* The part of the window manager that reacts to events outside the screens: one handler for each game mode
   opens the pause screen or the online menu. */

#ifndef WINDOW_MANAGER_EVENTS_H
#define WINDOW_MANAGER_EVENTS_H

#include "base_definitions.h"

class c_ui_screen;
struct s_widget_event;

/* Tells whether a channel's window has a screen or one coming. A single window is found at index 4 only. */
bool __fastcall window_manager_channel_window_in_use(long channel, long index);

/* Tells whether any window of a channel has a screen or one coming. Channel 6 is the default window. */
bool __fastcall window_manager_channel_in_use(long channel);

/* Tells whether any window of any channel has a screen or one coming. */
bool __fastcall window_manager_any_window_in_use(void);

/* Tells whether a window of a channel shows a dialog or has one coming. */
bool __fastcall window_manager_channel_has_dialog(long channel);

/* Tells whether a window shows the dialog with this ID or has it coming. */
bool __fastcall window_manager_window_has_dialog(long channel, long index, long dialog_id);

/* Tells whether the shared window for dialogs has one of three dialogs that report a lost or failed
   connection. A pending map change waits until they are closed. */
bool __fastcall window_manager_has_lost_connection_dialog(void);

/* Open a screen for these controllers in the shared window for submenus or for menus. */
c_ui_screen *__fastcall window_manager_open_submenu_screen(word user_flags, long load);
c_ui_screen *__fastcall window_manager_open_menu_screen(short user_flags, long load);

/* Starts the pending join for the first signed in user. It is dropped if nobody is logged on. */
void __fastcall window_manager_send_pending_join(void);

void __fastcall window_manager_reset_all_windows(void);

/* Keeps the dialogs and the menus. All other windows close, including the background. */
void __fastcall window_manager_reset_windows_except_dialogs_and_menus(void);

/* Starts the closing animation of the keyboard. */
void __fastcall window_manager_keyboard_close(void);

/* Tells whether the game is at the main menu: the focused screen is the main menu or the press start screen. */
bool __fastcall window_manager_main_menu_focused(void);

/* Tells whether the main menu has been out of focus for at least 200 milliseconds. */
long __fastcall window_manager_away_from_main_menu(void);

bool __fastcall window_manager_main_menu_music_silence_done(void);

/* Reports a failed logon. While the logon is in progress (0) or connected (1), updates the clan lookups. */
void __fastcall window_manager_update_online(void);

void __fastcall window_manager_handle_event(s_widget_event const *event);

#endif
